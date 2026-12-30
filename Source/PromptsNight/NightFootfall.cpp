#include "NightFootfall.h"
#include "NightAtlas.h"
#include "NightBalance.h"
#include "NightCourt.h"
#include "NightChest.h"
#include "NightFighter.h"
#include "NightImprints.h"
#include "NightIsland.h"
#include "NightTile.h"
#include "Engine/World.h"

namespace NightFootfall
{
using V=FVector;
using XY=FVector2D;

struct FKind
{
    const TCHAR* Stem;
    int Stand;                         // the older family that stands in for it
    bool Hard;
};
static const FKind Grounds[]={
    {TEXT("Soil"),Soil,false},{TEXT("Frost"),Frost,false},{TEXT("Leaf"),Leaf,false},{TEXT("Sand"),Sand,false},
    {TEXT("Salt"),Salt,true},{TEXT("Bog"),Bog,false},{TEXT("Deck"),Deck,true},{TEXT("Tile"),Tile,true},
    {TEXT("Grass"),Soil,false},{TEXT("Trail"),Soil,true},{TEXT("Surf"),Bog,false},{TEXT("Wade"),Bog,false},
    {TEXT("Stone"),Tile,true},{TEXT("Pave"),Tile,true},{TEXT("Stair"),Deck,true},{TEXT("Steps"),Tile,true},
    {TEXT("Steel"),Tile,true},{TEXT("Glass"),Tile,true},{TEXT("Cloth"),Soil,false},{TEXT("Thatch"),Leaf,false}};
static_assert(UE_ARRAY_COUNT(Grounds)==Count);
static_assert(int(Tile)+1==int(ShoalArt::FFooting::Count) && int(Bog)==int(ShoalArt::FFooting::Bog));

float SizePitch(const FNightBalance& Shape)
{
    // The average silhouette includes the head. It stays constant as the
    // character crouches and works for broad, low creatures as well as bipeds.
    constexpr float Standard=FNightBalance::StandardTorso+FNightBalance::StandardHead;
    const float Area=Shape.BodyArea+Shape.HeadArea;
    if(!FMath::IsFinite(Area) || Area<=0.f)return 1.f;
    const float Difference=FMath::Log2(Standard)-FMath::Log2(Area);
    // Ease towards four semitones either way for exceptional custom shapes.
    const float Semitones=4.f*Difference/FMath::Sqrt(.81f+Difference*Difference);
    return FMath::Exp2(Semitones/12.f);
}

const TCHAR* Name(int Ground)
{
    return Grounds[Ground].Stem;
}

int Older(int Ground)
{
    return Grounds[Ground].Stand;
}

const TCHAR* Shoe(FName Voice,bool Hard)
{
    const FString Body=Voice.ToString();
    if(Body.StartsWith(TEXT("Paw")))return Hard?TEXT("Nail"):TEXT("Pad");
    if(Body.StartsWith(TEXT("Claw")))return Hard?TEXT("Shell"):TEXT("Prong");
    if(Body.StartsWith(TEXT("Splash")))return TEXT("Curl");
    return Hard?TEXT("Heel"):TEXT("Sole");
}

// ---- Buildings

constexpr int Marks=3;                 // heel, ball and toe
constexpr double Reach=16.;            // cm around the ball, with all three well inside
// The outermost paint over one mark.
struct FCoat
{
    const FNightPanel* Panel=nullptr;  // none where nothing is drawn
    double Height=0.;
    XY Finish=XY::ZeroVector;          // roughness and metal
    FLinearColor Hue=FLinearColor::White;   // alpha is a quarter of the glow
    bool Fabric=false;
};

static void Look(const FNightPanel& Panel,int Section,bool Fabric,const V (&Foot)[Marks],double Low,double High,FCoat (&Coats)[Marks])
{
    auto* Model=Section==INDEX_NONE?nullptr:Panel.Model.Get();
    const FProcMeshSection* Part=Model?Model->GetProcMeshSection(Section):nullptr;
    if(!Part)return;
    const auto& Points=Part->ProcVertexBuffer;
    const auto& Faces=Part->ProcIndexBuffer;
    const V Ball=Foot[1];
    const auto Near=Panel.FacesAt(*Part,Ball,Fabric);
    for(int IScan=0;IScan<Near.Count;++IScan)
    {
        const int J=Near[IScan];
        const FProcMeshVertex& First=Points[int(Faces[J])];
        const V A=First.Position;
        const V B=Points[int(Faces[J+1])].Position;
        const V D=Points[int(Faces[J+2])].Position;
        // Nearly all of them are somewhere else.
        if(FMath::Min3(A.X,B.X,D.X)>Ball.X+Reach || FMath::Max3(A.X,B.X,D.X)<Ball.X-Reach ||
           FMath::Min3(A.Y,B.Y,D.Y)>Ball.Y+Reach || FMath::Max3(A.Y,B.Y,D.Y)<Ball.Y-Reach)continue;
        if(FMath::Abs(First.Normal.Z)<.3)continue;
        const double Twice=(B.X-A.X)*(D.Y-A.Y)-(B.Y-A.Y)*(D.X-A.X);
        if(FMath::Abs(Twice)<.01)continue;
        for(int I=0;I<Marks;++I)
        {
            const V& P=Foot[I];
            const double ByA=((B.X-P.X)*(D.Y-P.Y)-(B.Y-P.Y)*(D.X-P.X))/Twice;
            const double ByB=((D.X-P.X)*(A.Y-P.Y)-(D.Y-P.Y)*(A.X-P.X))/Twice;
            const double ByD=1.-ByA-ByB;
            if(FMath::Min3(ByA,ByB,ByD)<-1.e-4)continue;
            const double Height=ByA*A.Z+ByB*B.Z+ByD*D.Z;
            FCoat& Coat=Coats[I];
            if(Height<P.Z+Low || Height>P.Z+High || (Coat.Panel && Height<=Coat.Height))continue;
            Coat.Panel=&Panel;
            Coat.Height=Height;
            Coat.Finish=First.UV0;
            Coat.Hue=First.Color.ReinterpretAsLinear();
            Coat.Fabric=Fabric;
        }
    }
}

// Where no paint can be read, as on the instanced logs and boulders.
static int Plain(const FNightPanel& Panel)
{
    switch(Panel.Type)
    {
    case ENightPart::Masonry:return Panel.Paving?Pave:Stone;
    case ENightPart::Roof:return Tile;
    case ENightPart::Glass:return Glass;
    case ENightPart::Stair:return Stair;
    default:return Deck;
    }
}

// The artists share one palette of finishes, so roughness and metal settle most
// of it: metals from .16, pond skins below .14, panes near .2, glazes to .7,
// timber from .72 to .86 and dry stone above that. Colour and the kind of panel
// separate the few that overlap. Market brick and the cedar of the dune houses
// are the very same paint.
static int Judge(const FCoat& Coat)
{
    const FNightPanel& Panel=*Coat.Panel;
    const ENightPart Type=Panel.Type;
    const double Rough=Coat.Finish.X,Metal=Coat.Finish.Y;
    const double R=Coat.Hue.R,G=Coat.Hue.G,B=Coat.Hue.B;
    const double Low=FMath::Min3(R,G,B);
    const bool Steep=Type==ENightPart::Roof,Pane=Type==ENightPart::Glass;

    // Banners and awnings carry wind in the channel that holds roughness.
    if(Coat.Fabric)return Cloth;
    if((Rough<.135 && !Pane) || (Panel.Paving && Rough<.24))return Wade;
    if(Rough<.24 || (Pane && Metal<.3))return Glass;
    // Brass let into a stone floor is still a stone floor.
    if(Metal>.175 || (Metal>.15 && Rough>.42))return Panel.Paving?Pave:Steel;

    // Snow is whiter than chalk and always a little blue.
    if((Rough>.845 && Low>.74 && B>1.055*R) || (Rough>.7 && R>.38 && G>.5 && B>1.5*R))return Frost;
    if((Type==ENightPart::Prop || Type==ENightPart::Timber) && Rough>.565 && G>1.4*R && G>1.4*B)return Leaf;
    // Dyes no stone or timber comes near: carmine, saffron, azure and teal.
    if((Rough>.77 && G<.16*R && B<.3*R) || (Rough>.8 && R>.8 && B<.05*R) ||
       (Rough>.73 && FMath::Max(G,B)>4.5*R && G<1.4*B))return Cloth;
    if(Steep && Rough>.85 && Low>.5 && (Rough>.915 || Coat.Hue.A>.02f))return Cloth;
    // Tatami, then straw, hay and reed.
    if(Rough>.85 && G>1.05*R && B<.6*G)return Thatch;
    if(Rough>(Steep?.845:.935) && G>.4*R && (B<.19*R || (Steep && G>.72*R && B<.35*R)))return Thatch;

    const bool Warm=R>B;
    const bool Mineral=Rough>.865 || (Rough>.69 && !Warm) || (Rough>.835 && R>.8);
    const bool Lumber=Warm && !Mineral && Rough>.7 && R<.8;
    // .65 is the finish of a paint that was given none.
    const bool Glazed=Rough<.7 && FMath::Abs(Rough-.65)>.004;
    switch(Type)
    {
    case ENightPart::Timber:return Deck;
    case ENightPart::Stair:return Mineral?Steps:Stair;
    case ENightPart::Floor:return Mineral?Stone:Rough<.5?Tile:Deck;
    case ENightPart::Prop:return Mineral?Stone:Rough<.55?Tile:Deck;
    case ENightPart::Roof:return Mineral && Warm?Stone:Lumber?Deck:Tile;
    case ENightPart::Masonry:
        if(Panel.Paving)return Glazed?Tile:Lumber?Deck:Rough>.935?Trail:Pave;
        // Trim on a wall is timber. Redder and rougher than that is brick.
        return Glazed?Tile:Lumber && Rough<.785?Deck:Stone;
    default:return Plain(Panel);
    }
}

// ---- Open country

static FContact Whole(int Ground)
{
    FContact Result;
    Result.First=Ground;
    Result.Second=Ground==Soil?Frost:Soil;
    Result.Hard=Grounds[Ground].Hard;
    return Result;
}

static FContact Country(const V& Sole,const FHitResult& Hit)
{
    const XY At(Sole);
    const double Floor=ANightIsland::Height(At.X,At.Y);
    // At the height of the terrain itself. Given the height of the body, a long
    // stride downhill passes for a pier and a meadow knocks like a floorboard.
    const auto Land=ShoalArt::Underfoot(V(At.X,At.Y,Floor),Hit);
    const auto Here=NightReach::Climate(At);
    const float* W=Here.Weight;
    float Weight[Count]{};
    for(int J=0;J<ShoalArt::FFooting::Count;++J)Weight[J]=Land.Weight[J];
    // Bare rock is not a tile.
    Weight[Stone]=Weight[Tile];
    Weight[Tile]=0.f;

    // Everything near sea level is wet. In the marsh that is mud, and anywhere
    // else it is the beach.
    const float Wet=float(1.-FMath::SmoothStep(2.,96.,Floor));
    const float Tide=FMath::Min(Weight[Bog],Wet*(1.f-FMath::SmoothStep(.25f,.7f,W[7])));
    Weight[Surf]=Tide;
    Weight[Bog]-=Tide;

    // Take the road back out of the lawn, by the same field that paints it.
    double Worn=1.-FMath::SmoothStep(164.,474.,double(NightReach::Trail(At)));
    if(NightReach::Clearance(At)<600.f)Worn=FMath::Max(Worn,NightCourt::Yard(At));
    const float Road=FMath::Min(Weight[Soil],(1.f-Wet)*float(FMath::SmoothStep(.25,.7,Worn)));
    Weight[Trail]=Road;
    Weight[Soil]-=Road;

    // What is left is lawn: cropped on the tea terraces, knee high on the downs.
    const float Tall=FMath::Clamp(W[5]+.62f*W[2]+.34f*W[0]+.4f*W[3]+.3f*W[1]+.5f*(W[4]+W[6]+W[7]),0.f,1.f);
    Weight[Grass]=Weight[Soil]*Tall;
    Weight[Soil]-=Weight[Grass];

    const float Asphalt=NightReach::Paved(At);
    if(Asphalt>0.f)
    {
        for(float& Each:Weight)Each*=1.f-Asphalt;
        Weight[Pave]+=Asphalt;
    }

    // The lagoon is drawn at -2 and covers anything lower.
    const float Under=float(FMath::SmoothStep(1.,8.,-2.-Floor));
    for(float& Each:Weight)Each*=1.f-Under;
    Weight[Wade]=Under;

    int A=0,B=1;
    if(Weight[A]<Weight[B])Swap(A,B);
    for(int J=2;J<Count;++J)
    {
        if(Weight[J]>Weight[A]){B=A;A=J;}
        else if(Weight[J]>Weight[B])B=J;
    }
    const float Share=Weight[B]/FMath::Max(Weight[A]+Weight[B],.0001f);
    FContact Result;
    Result.First=A;
    Result.Second=B;
    Result.Secondary=FMath::Sqrt(Share)*FMath::SmoothStep(.008f,.087f,Share);
    Result.Primary=FMath::Sqrt(FMath::Max(0.f,1.f-Result.Secondary*Result.Secondary));
    Result.Hard=Grounds[A].Hard;
    return Result;
}

// ---- One step

// Flags, pond skins and plank floors lie on the terrain without a body, so no
// trace can find them. Their triangles can.
void FProbe::Settle(ANightIsland& Isle)
{
    Home=&Isle;
    Slabs.Reset();
    const auto& Panels=Isle.Architecture.Panels;
    for(int Id=0;Id<Panels.Num();++Id)
    {
        const FNightPanel& Panel=Panels[Id];
        auto* Model=Panel.Paving && Panel.Section!=INDEX_NONE?Panel.Model.Get():nullptr;
        const FProcMeshSection* Part=Model?Model->GetProcMeshSection(Panel.Section):nullptr;
        if(Part && Part->SectionLocalBox.IsValid)
            Slabs.Add(FSlab{Part->SectionLocalBox.ExpandBy(V(Reach,Reach,0.)),Id});
    }
}

FContact FProbe::Read(const ANightFighter& Walker,const FVector& Sole,const FHitResult& Support)
{
    // A chest, a vehicle or a rival can carry a body. None of them is static, so
    // the trace below would go straight through to the ground.
    const AActor* Carrier=Support.bBlockingHit?Support.GetActor():nullptr;
    if(Carrier && !Carrier->IsA<ANightIsland>())
        return Whole(Carrier->IsA<ANightChest>()?Deck:Carrier->IsA<ANightFighter>()?Cloth:Steel);

    // Look under the foot. The floor of the capsule is half a stride away.
    FHitResult Hit;
    const UWorld* World=Walker.GetWorld();
    const FCollisionObjectQueryParams Fixed(ECC_WorldStatic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(NightTread),false,&Walker);
    if(!World || !World->LineTraceSingleByObjectType(Hit,Sole+V(0.,0.,40.),Sole-V(0.,0.,60.),Fixed,Query) ||
       Hit.bStartPenetrating || Hit.ImpactNormal.Z<.3)Hit=Support;

    ANightIsland* Isle=Cast<ANightIsland>(Hit.GetActor());
    if(!Hit.bBlockingHit || !Isle)return Country(Sole,Hit);
    const bool Open=Cast<UNightTile>(Hit.GetComponent())!=nullptr;
    const int Id=Open?INDEX_NONE:Isle->Breakable(Hit);
    // The piers, plinths and the lighthouse that nobody can break are all stone.
    if(!Open && Id==INDEX_NONE)return Whole(Stone);

    const V Base=Hit.ImpactPoint;
    const V Slope=Hit.ImpactNormal;
    const V Ahead=Walker.GetActorForwardVector().GetSafeNormal2D();
    V Foot[Marks];
    for(int J=0;J<Marks;++J)
    {
        const V Arm=Ahead*(10.*J-5.);
        Foot[J]=Base+Arm;
        Foot[J].Z-=(Arm.X*Slope.X+Arm.Y*Slope.Y)/FMath::Max(.3,Slope.Z);
    }

    FCoat Coats[Marks];
    if(!Open)
    {
        // The body of a flight is a ramp through the middle of its treads, and
        // the courses of a roof stand proud of the slab that carries them.
        const FNightPanel& Panel=Isle->Architecture.Panels[Id];
        const bool Flight=Panel.Type==ENightPart::Stair,Steep=Panel.Type==ENightPart::Roof;
        const double Low=Flight?-19.:Steep?-16.:-9.,High=Flight?19.:Steep?34.:13.;
        Look(Panel,Panel.Section,false,Foot,Low,High,Coats);
        Look(Panel,Panel.ClothSection,true,Foot,Low,High,Coats);
    }
    if(Home.Get()!=Isle && Isle->Ready())Settle(*Isle);
    if(Home.Get()==Isle)for(const FSlab& Slab:Slabs)
    {
        if(!Slab.Room.IsInsideXY(Base) || Slab.Room.Min.Z>Base.Z+30. || Slab.Room.Max.Z<Base.Z-3. ||
           !Isle->Architecture.IsLive(Slab.Panel))continue;
        const FNightPanel& Panel=Isle->Architecture.Panels[Slab.Panel];
        Look(Panel,Panel.Section,false,Foot,-3.,Open?30.:9.,Coats);
    }

    // Two marks of three decide, or the ball if all of them differ. A seam or an
    // inlay under part of the sole does not change what it is standing on.
    int Found[Marks];
    int Votes[Count+1]{};
    for(int J=0;J<Marks;++J)
    {
        Found[J]=Coats[J].Panel?Judge(Coats[J]):Open?int(Count):Plain(Isle->Architecture.Panels[Id]);
        ++Votes[Found[J]];
    }
    int Best=Found[1];
    for(int Each:Found)if(Votes[Each]>Votes[Best])Best=Each;
    return Best==Count?Country(Sole,Hit):Whole(Best);
}
}
