#include "NightFelling.h"
#include "NightEcology.h"
#include "NightIsland.h"
#include "NightStructure.h"
#include "NightWildwood.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ScopeLock.h"

namespace ShoalArt
{
namespace FellingArt
{
using V=FVector;
using XY=FVector2D;
using C=FLinearColor;
using FRing=FWildPole::FRing;
using Reef::Dye;
using Reef::FPaint;

constexpr double Tau=UE_DOUBLE_TWO_PI;
constexpr double Weight=980.*1.31;     // debris falls as fast as the fighters
constexpr double AirDrag=.5;           // and timber hardly notices the air
constexpr double CrackSpeed=3800.;     // the break runs up a tall tree in a fifth of a second
constexpr double SeaLevel=-2.;
constexpr double BarkTile=90.,LeafTile=170.;     // as NightWildwood.cpp wraps its maps
constexpr double Cooling=.7;           // by then no fresh wood glows any more
constexpr int Most=8;                  // trees coming down at one time
constexpr int Disc=17;                 // corners of a puff of dust

static C Blend(const C& A,const C& B,double T){return FMath::Lerp(A,B,float(T));}
// Two axes across a unit direction.
static void Basis(V Z,V& X,V& Y)
{
    X=((FMath::Abs(Z.Z)>.9?V::ForwardVector:V::UpVector)^Z).GetSafeNormal();
    Y=Z^X;
}
// Gold straight off the break, as everywhere on the island, cooling into the wood.
static C Heated(const C& Base,double Heat)
{
    C Out=FMath::Lerp(Base,Dye(0xffcf74),float(.8*Heat));
    Out.A=FMath::Min(1.f,Base.A+float(.42*Heat));
    return Out;
}

// The plan of a species is grown once, by whoever asks for it first.
static const FWildBones& Study(int Region,int Choice)
{
    static FCriticalSection Guard;
    static TUniquePtr<FWildBones> Plans[8][4];
    FScopeLock Lock(&Guard);
    auto& Own=Plans[Region][Choice];
    if(!Own)
    {
        Own=MakeUnique<FWildBones>();
        WildBones(*Own,Region,Choice);
    }
    return *Own;
}

// A tree that broke: how it was drawn and where it was hit.
struct FBlow
{
    V Foot=V::ZeroVector,Stretch=V::OneVector;   // breadth twice, then height
    V Hit=V::ZeroVector,Out=V::ZeroVector;
    double Yaw=0.,Gap=0.;                        // Gap is the distance to the viewer
    int Panel=INDEX_NONE,Region=0,Choice=0,Seed=0;
    TWeakObjectPtr<UMaterialInterface> Suit;
};

// The suit of the distant mesh is the same cloth without the breeze. Pieces in
// the air have a motion of their own.
static UMaterialInterface* Cloth(const UStaticMesh& Tree)
{
    UMaterialInterface* Calm=Tree.GetMaterial(1);
    return Calm?Calm:Tree.GetMaterial(0);
}

// Reads the species off the mesh that stands there. Where two climates meet it
// need not be the one the archive planted.
static bool Recognise(const FNightPanel& Panel,FBlow& Blow)
{
    const auto* Group=Panel.Group.Get();
    if(!Group || !Panel.Wild || Panel.Type!=ENightPart::Timber)return false;
    const UStaticMesh* Mesh=Group->GetStaticMesh();
    if(!Mesh)return false;
    const FString Label=Mesh->GetName();
    if(Label.Len()!=13 || !Label.StartsWith(TEXT("SM_Canopy_")))return false;
    Blow.Region=int(Label[10])-int(TEXT('0'));
    Blow.Choice=int(Label[12])-int(TEXT('0'));
    if(Blow.Choice<0 || Blow.Choice>=WildCount(Blow.Region))return false;
    Blow.Suit=Cloth(*Mesh);
    return true;
}

// The local player's view. Slope is half the picture width at unit depth.
struct FLens
{
    V Eye,Ahead,Right,Up;
    double Slope=1.,Cone=1.,Skew=1.;

    bool Open(const USceneComponent* Host)
    {
        const auto* Isle=Host?Cast<ANightIsland>(Host->GetOwner()):nullptr;
        if(!Isle || !Isle->Open)return false;
        const auto* World=Host->GetWorld();
        const auto* PC=World?World->GetFirstPlayerController():nullptr;
        if(!PC || !PC->PlayerCameraManager)return false;
        const auto& Camera=*PC->PlayerCameraManager;
        const FRotationMatrix Axes(Camera.GetCameraRotation());
        Eye=Camera.GetCameraLocation();
        Ahead=Axes.GetUnitAxis(EAxis::X);
        Right=Axes.GetUnitAxis(EAxis::Y);
        Up=Axes.GetUnitAxis(EAxis::Z);
        Slope=FMath::Tan(FMath::DegreesToRadians(.5*FMath::Clamp(double(Camera.GetFOVAngle()),5.,160.)));
        // Wide enough for the corners of a 21:9 picture.
        Cone=1.45*Slope;
        Skew=FMath::Sqrt(1.+Cone*Cone);
        return true;
    }
    bool Sees(V Spot,double Radius) const
    {
        const V Ray=Spot-Eye;
        const double Depth=Ray|Ahead;
        if(Depth<-Radius)return false;
        return Ray.SizeSquared()-Depth*Depth<=FMath::Square(FMath::Max(0.,Depth)*Cone+Radius*Skew);
    }
};

// The terrain under one tree as a plane through its foot, down to the water.
struct FGround
{
    V Up=V::UpVector;
    double Sea=-1.e9;
    double Under(V P) const {return FMath::Max(Sea,-(P.X*Up.X+P.Y*Up.Y)/FMath::Max(.5,Up.Z));}
};

// A rigid piece of the tree. Its whole flight is solved as the tree breaks and
// then read from its age alone, so no hitch or slow frame can bend the arc.
struct FPart
{
    int First=0,Count=0;                   // its corners in the kit
    V At=V::ZeroVector,Velocity=V::ZeroVector;   // of its middle, from the foot of the tree
    V Axis=V::RightVector,Grain=V::UpVector;
    // Radians about both. Wood has made them by the time it lands. For a leaf
    // they are rates, and the first dies away with its speed.
    double Turn=0.,Roll=0.;
    double Land=0.,Rebound=0.;
    V Drift=V::ZeroVector;                 // the pace a leaf settles down to
    double Drag=0.;                        // zero for wood
    double Sway=0.,Pace=1.,Phase=0.;
    double Fuse=0.,Life=1.,Fade=.34;       // seconds. It rests in the tree until the fuse is up.
    double Radius=0.,Heat=0.;

    V Place(double T) const
    {
        if(Drag>0.)
        {
            const double Slowed=(1.-FMath::Exp(-Drag*T))/Drag;
            const double Swing=Sway*(1.-FMath::Exp(-2.*T))*FMath::Sin(Pace*T+Phase);
            return At+Drift*T+(Velocity-Drift)*Slowed+(Grain^Axis)*Swing;
        }
        // A flight, one low bounce and a short slide.
        const double Air=FMath::Min(T,Land),Rest=T-Air,Carry=FMath::Exp(-AirDrag*Air);
        const double Reach=(1.-Carry)/AirDrag+Carry*(1.-FMath::Exp(-7.*Rest))/14.;
        const double Fall=(Velocity.Z-.5*Weight*Air)*Air;
        const double Hop=FMath::Max(0.,(Rebound-.5*Weight*Rest)*Rest);
        return At+V(Velocity.X*Reach,Velocity.Y*Reach,Fall+Hop);
    }
    FQuat Pose(double T) const
    {
        if(Drag>0.)
        {
            // It tumbles out of the crown, then rocks from side to side as it sinks.
            const double Slowed=(1.-FMath::Exp(-Drag*T))/Drag,Calm=1.-FMath::Exp(-1.6*T);
            return FQuat(Axis,Turn*Slowed+.6*Calm*FMath::Cos(Pace*T+Phase))*FQuat(Grain,Roll*T);
        }
        const double Flown=FMath::Min(1.,T/Land),Rest=T-Land,Hop=2.*Rebound/Weight;
        const double Rock=Rest>0. && Rest<Hop?.16*FMath::Sin(UE_DOUBLE_PI*Rest/Hop):0.;
        return FQuat(Axis,Turn*Flown+Rock)*FQuat(Grain,Roll*Flown);
    }
    // Whole until the last moment. Wood leaves from the ground, not out of the air.
    double Size(double T) const {return 1.-FMath::SmoothStep(Life-Fade,Life,T);}
};

// Dust has no shading of its own, so its colour brings the light along.
struct FDust
{
    V At,Velocity;
    C Hue;                                 // alpha is how thick it gets
    double Size,Fuse,Life,Phase;
};

// One tree on its way down. It has a component to itself, so breaking one never
// rebuilds the buffers of another, and that goes when the last leaf does.
struct FFall
{
    TWeakObjectPtr<UProceduralMeshComponent> Canvas;
    V Foot=V::ZeroVector;
    FGround Ground;
    FWildMesh Kit;                         // corners about the middle of their part, as they grew
    TArray<FPart> Parts;
    TArray<FDust> Dust;
    TArray<V> P,N;                         // the same corners in this frame
    TArray<C> Colors;
    Reef::FReefMesh Haze;
    double Age=0.,End=0.;
    bool Hot=true,Hazy=true,Posed=false;

    void Drop()
    {
        if(auto* Mesh=Canvas.Get())Mesh->DestroyComponent();
        Canvas.Reset();
    }
    void Raise(USceneComponent& Host,UMaterialInterface* Suit,bool Shade)
    {
        auto* Mesh=Reef::Make<UProceduralMeshComponent>(&Host);
        Mesh->SetWorldTransform(FTransform(Foot));
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(Shade);
        Mesh->bUseAsOccluder=false;
        P=Kit.P;
        N=Kit.N;
        Colors=Kit.Colors;
        // Loose wood and leaves do not answer to the wind that bends a tree.
        Kit.Give.Init(XY::ZeroVector,Kit.P.Num());
        Mesh->CreateMeshSection_LinearColor(0,P,Kit.I,N,Kit.UV,Kit.Chart,Kit.Key,Kit.Give,Colors,{},false,false);
        Mesh->SetMaterial(0,Suit?Suit:Reef::Material(TEXT("Lacquer")));

        for(int J=0;J<Dust.Num();++J)
        {
            const int K=Haze.P.Num();
            for(int I=0;I<Disc;++I)Haze.Vertex(V::ZeroVector,V::UpVector,FPaint(C(0.f,0.f,0.f,0.f),.6f));
            for(int I=0;I<8;++I)
            {
                const int A=K+1+I,B=K+1+(I+1)%8;
                Haze.Tri(K,A,B);
                Haze.Tri(A,A+8,B+8);
                Haze.Tri(A,B+8,B);
            }
        }
        if(Dust.Num())Haze.Section(Mesh,1,TEXT("Glass"));

        // Bounds that hold the whole fall from the start. Growing ones would lag
        // behind the occlusion test and blink.
        Reef::FReefMesh Room;
        for(V Corner:{V(-1700,-1700,-900),V(1700,1700,2600),V(-1700,1700,-900)})
            Room.Vertex(Corner,V::UpVector,FPaint(0xffffff));
        Room.Tri(0,1,2);
        Room.Section(Mesh,2,TEXT("Lacquer"));
        Mesh->SetMeshSectionVisible(2,false);
        Canvas=Mesh;
    }

    void Pose(const FLens& Lens)
    {
        auto* Mesh=Canvas.Get();
        // The margin keeps the shadows of what is just out of the picture moving.
        if(!Mesh || (Posed && !Lens.Sees(Foot+V(0,0,450),1500.)))return;
        Posed=true;
        const V Eye=Lens.Eye-Foot;
        for(const FPart& Part:Parts)
        {
            const double T=FMath::Max(0.,Age-Part.Fuse);
            const int Last=Part.First+Part.Count;
            V Spot=Part.Place(T);
            if(Part.Drag>0.)Spot.Z=FMath::Max(Spot.Z,Ground.Under(Spot)+4.);
            // A log that passes the camera shrinks away before it fills the view.
            const double Size=Part.Size(T)*FMath::SmoothStep(70.+.5*Part.Radius,200.+Part.Radius,V::Distance(Spot,Eye));
            if(Size<.02)
            {
                for(int K=Part.First;K<Last;++K)P[K]=Spot;
                continue;
            }
            const FQuat Q=Part.Pose(T);
            const V X=Q.GetAxisX(),Y=Q.GetAxisY(),Z=Q.GetAxisZ();
            for(int K=Part.First;K<Last;++K)
            {
                const V& A=Kit.P[K];
                const V& B=Kit.N[K];
                P[K]=Spot+(X*A.X+Y*A.Y+Z*A.Z)*Size;
                N[K]=X*B.X+Y*B.Y+Z*B.Z;
            }
            if(!Hot)continue;
            const double Heat=Part.Heat*(Age<Part.Fuse?.5:FMath::Exp(-T/.14));
            for(int K=Part.First;K<Last;++K)
                if(Kit.Key[K].X>=double(ECoat::Split))Colors[K]=Heated(Kit.Colors[K],Heat);
        }
        // An empty channel means unchanged.
        const TArray<C> Same;
        Mesh->UpdateMeshSection_LinearColor(0,P,N,{},{},{},{},Hot?Colors:Same,{},false);
        if(Age>Cooling)Hot=false;
        if(Hazy && Dust.Num())Smoke(*Mesh,Lens,Eye);
    }
    void Smoke(UProceduralMeshComponent& Mesh,const FLens& Lens,V Eye)
    {
        // Cosines by eighths of a turn. Six steps ahead gives the sine.
        static constexpr double Eighth[]={1.,.70710678,0.,-.70710678,-1.,-.70710678,0.,.70710678};
        Hazy=false;
        for(int J=0;J<Dust.Num();++J)
        {
            const FDust& Puff=Dust[J];
            const double T=FMath::Max(0.,Age-Puff.Fuse),Left=1.-T/Puff.Life;
            if(Left>0.)Hazy=true;
            const V Spot=Puff.At+Puff.Velocity*((1.-FMath::Exp(-3.*T))/3.),Ray=Spot-Eye;
            const double Range=FMath::Max(1.,Ray.Size()),Depth=FMath::Max(1.,Ray|Lens.Ahead);
            // It rolls up out of nothing, hangs for a moment and thins. Never
            // thick around the reticle, where an opponent may be standing.
            const double Off=FMath::Sqrt(FMath::Max(0.,Range*Range-Depth*Depth))/(Depth*Lens.Slope);
            const double Alpha=Left<=0.?0.:Puff.Hue.A*Left*Left*FMath::Min(1.,T/.04)*
                FMath::SmoothStep(170.,480.,Range)*(.25+.75*FMath::SmoothStep(.08,.4,Off));
            const double Wide=Alpha<.004?0.:Puff.Size*(1.3-.8*FMath::Exp(-T/.15));
            const double Sin=FMath::Sin(Puff.Phase),Cos=FMath::Cos(Puff.Phase);
            const V Long=(Lens.Up*Cos+Lens.Right*Sin)*Wide,Lat=(Lens.Right*Cos-Lens.Up*Sin)*Wide;
            const V Front=Spot-Ray*(FMath::Min(.5*Wide,.3*Range)/Range);
            C Core=Puff.Hue,Body=Core,Rim=Core;
            Core.A=float(Alpha);
            Body.A=.68f*Core.A;
            Rim.A=0.f;
            V* const Spots=&Haze.P[J*Disc];
            C* const Tints=&Haze.Colors[J*Disc];
            Spots[0]=Front;
            Tints[0]=Core;
            for(int K=0;K<8;++K)
            {
                const V Way=Long*Eighth[K]+Lat*Eighth[(K+6)%8];
                Spots[1+K]=Front+Way*.56;
                Tints[1+K]=Body;
                Spots[9+K]=Front+Way*(1.+.11*FMath::Sin(Puff.Phase+2.4*K));
                Tints[9+K]=Rim;
            }
        }
        Mesh.UpdateMeshSection_LinearColor(1,Haze.P,Haze.N,Haze.UV,Haze.Colors,{},false);
        if(!Hazy)Mesh.SetMeshSectionVisible(1,false);
    }
};

// A stem or a limb as it stood, measured from the foot of the tree.
struct FStem
{
    const FWildPole* Pole=nullptr;
    TArray<FRing,TInlineAllocator<14>> Rings;
    TArray<double,TInlineAllocator<14>> Run;     // length from its own foot to each ring
    int Turns=1;                                 // of the bark around it

    double Long() const {return Run.Last();}
    FRing At(double S) const
    {
        int J=1;
        while(J+1<Rings.Num() && Run[J]<S)++J;
        const double T=FMath::Clamp((S-Run[J-1])/FMath::Max(.01,Run[J]-Run[J-1]),0.,1.);
        return {FMath::Lerp(Rings[J-1].At,Rings[J].At,T),FMath::Lerp(Rings[J-1].R,Rings[J].R,T)};
    }
    V Way(double S) const {return (At(S+7.).At-At(S-7.).At).GetSafeNormal(1.e-6,V::UpVector);}
    // The first place along it that stands this high.
    double Climb(double Z) const
    {
        for(int J=1;J<Rings.Num();++J)
        {
            const double Low=Rings[J-1].At.Z,High=Rings[J].At.Z;
            if(High>=Z)return FMath::Lerp(Run[J-1],Run[J],FMath::Clamp((Z-Low)/FMath::Max(.01,High-Low),0.,1.));
        }
        return Run.Last();
    }
};

// Takes one tree apart. Everything is measured from its foot, along world axes.
struct FCarver
{
    FFall& Tree;
    const FWildBones& Plan;
    const ANightIsland& Isle;
    const FQuat Heading;
    const V Stretch;
    const double Detail,Grow;              // the share of pieces worth making, and how large chips are drawn
    FRandomStream Luck;
    V Drive,Side,Wind;                     // where the blow sends it, across that, and the breeze
    V Crown,Cut;                           // the middle of the foliage and the middle of the break
    FStem Bole;                            // the stoutest stem
    int Soundings=18;                      // traces left for pieces that need a floor

    FCarver(FFall& Fall,const FBlow& Blow,const ANightIsland& Host,double Fine)
        :Tree(Fall),Plan(FellingArt::Study(Blow.Region,Blow.Choice)),Isle(Host),Heading(V::UpVector,Blow.Yaw),
         Stretch(Blow.Stretch),Detail(Fine),Grow(FMath::Min(2.,1./FMath::Sqrt(Fine))),Luck(Blow.Seed)
    {
        // The struck face of the collider knows four directions. A shot at the
        // heart of the trunk also runs from where it struck to the middle, and
        // between them they tell where it came from.
        const V Flat(1,1,0);
        const double A=Roll(0.,Tau);
        const V Through=((Blow.Foot-Blow.Hit)*Flat).GetSafeNormal()-(Blow.Out*Flat).GetSafeNormal()*.6;
        Drive=Through.GetSafeNormal(1.e-3,V(cos(A),sin(A),0.));
        Side=V::UpVector^Drive;
        const double Breeze=NightNature::Lee(XY(Blow.Foot));
        Wind=V(cos(Breeze),sin(Breeze),0.)*75.;
        Crown=Grown(Plan.Middle);
        Cut=V(0,0,FMath::Clamp(Blow.Hit.Z-Blow.Foot.Z,46.,240.));
    }

    double Roll(double Lo,double Hi){return FMath::Lerp(Lo,Hi,double(Luck.FRand()));}
    double Roll(){return Luck.FRand();}
    V Grown(V P) const {return Heading.RotateVector(P*Stretch);}
    C Fresh(){return Plan.Heart*float(Roll(.74,1.08));}
    // Straight out from the trunk.
    V Spread(V P) const
    {
        const V Core=Bole.Rings.Num()?Bole.At(Bole.Climb(P.Z)).At:V(0,0,P.Z);
        return ((P-Core)*V(1,1,0)).GetSafeNormal(25.,Drive);
    }
    double Fuse(V P) const {return .015+V::Distance(P,Cut)/CrackSpeed;}
    // How far up the tree, from the break to the top.
    double Rise(V P) const {return FMath::Clamp((P.Z-Cut.Z)/650.,0.,1.);}

    // ---- Corners.

    // Reef front faces wind clockwise. The normals say which side is out.
    void Face(int A,int B,int D)
    {
        auto& Kit=Tree.Kit;
        const V Front=(Kit.P[D]-Kit.P[A])^(Kit.P[B]-Kit.P[A]);
        if(Front.SizeSquared()<1.e-4)return;
        if((Front|(Kit.N[A]+Kit.N[B]+Kit.N[D]))<0.)Kit.Tri(A,D,B);
        else Kit.Tri(A,B,D);
    }
    // The way a face of three corners looks, away from what lies Inside.
    static V Outward(V A,V B,V D,V Inside,V Grain)
    {
        const V Normal=((B-A)^(D-A)).GetSafeNormal(1.e-6,Grain);
        return (Normal|(A+B+D-Inside*3.))<0.?-Normal:Normal;
    }
    // Rolls the light at one corner of a face toward another way, so that the
    // edge there looks worn and not cut.
    static V Soften(V Facing,V Toward,double Much)
    {
        return FMath::Lerp(Facing,Toward.GetSafeNormal(1.e-6,Facing),Much).GetSafeNormal(1.e-6,Facing);
    }
    // One flat face of torn wood, with the grain of its map along the wood's own.
    void Facet(const V (&Corner)[3],const V (&Light)[3],const C (&Hue)[3],V Facing,V Inside,V Grain,XY Shift,ECoat Coat,double Rough)
    {
        auto& Kit=Tree.Kit;
        const V Across=(Facing^Grain).GetSafeNormal(1.e-6,Side);
        const int K=Kit.P.Num();
        for(int J=0;J<3;++J)
        {
            const V Off=Corner[J]-Inside;
            Kit.Put(Corner[J],Light[J],FPaint(Hue[J],float(Rough)),Coat,XY(Off|Across,Off|Grain)/BarkTile+Shift);
        }
        // Its own plane settles which side is out, whatever the light does.
        const V Front=(Corner[2]-Corner[0])^(Corner[1]-Corner[0]);
        if(Front.SizeSquared()<1.e-4)return;
        if((Front|Facing)<0.)Kit.Tri(K,K+2,K+1);
        else Kit.Tri(K,K+1,K+2);
    }
    // A three-sided sliver that tapers from its root to a point. A twig is lit as
    // if it were round, torn wood keeps most of its edges and a crystal all.
    void Spike(V Root,V Tip,double Girth,const C& Hue,ECoat Coat,double Rough)
    {
        const V Run=(Tip-Root).GetSafeNormal(1.e-6,V::UpVector),Inside=FMath::Lerp(Root,Tip,.2);
        const bool Torn=Coat==ECoat::Split;
        const double Much=Torn?.35:Coat==ECoat::Mass?0.:1.;
        V X,Y,Ring[3],Facing[3];
        double Tone[3],Shift[3];
        Basis(Run,X,Y);
        const double Dial=Roll(0.,Tau);
        for(int J=0;J<3;++J)Ring[J]=Root+(X*cos(Dial+Tau*J/3.)+Y*sin(Dial+Tau*J/3.))*Girth;
        for(int J=0;J<3;++J)
        {
            Tone[J]=Roll(.86,1.1);
            Shift[J]=Roll();
            Facing[J]=Outward(Ring[J],Ring[(J+1)%3],Tip,Inside,Run);
        }
        // Torn wood stands in the shade of the break and pales to its tip.
        const double Mean=(Tone[0]+Tone[1]+Tone[2])/3.,Low=Torn?.86:1.;
        for(int J=0;J<3;++J)
        {
            const int Prior=(J+2)%3,Next=(J+1)%3;
            auto Tinted=[&](double Shared,double Gain){return Hue*float(FMath::Lerp(Tone[J],Shared,Much)*Gain);};
            const V Corner[]={Ring[J],Ring[Next],Tip};
            const V Light[]={Soften(Facing[J],Facing[Prior]+Facing[J],Much),Soften(Facing[J],Facing[J]+Facing[Next],Much),Facing[J]};
            const C Tint[]={Tinted(.5*(Tone[Prior]+Tone[J]),Low),Tinted(.5*(Tone[J]+Tone[Next]),Low),Tinted(Mean,1.)};
            Facet(Corner,Light,Tint,Facing[J],Inside,Run,XY(Shift[J],.37*Shift[J]),Coat,Rough);
        }
    }
    // One leaf, folded a little along its midrib.
    void Kite(V Heel,V Run,V Sky,double Wide,const FWildLeaf& Like)
    {
        auto& Kit=Tree.Kit;
        const V Across=(Sky^Run).GetSafeNormal(1.e-4,Side),Up=(Run^Across).GetSafeNormal(1.e-4,V::UpVector);
        const V Belly=Heel+Run*.46-Up*(.13*Wide);
        const C Middle=Blend(Like.Root,Like.Tip,.55);
        auto Put=[&](V P,V Normal,const C& Hue,double Hand,double Along)
        {
            // Plain paint is mapped by one slanting view, as on the tree.
            const XY Map=Like.Coat==ECoat::Plain?XY(P|V(.81,.52,.27),P|V(-.31,.55,.78))/BarkTile:XY(Hand,Along);
            return Kit.Put(P,Normal.GetSafeNormal(),FPaint(Hue,.82f),Like.Coat,Map);
        };
        const int K=Put(Heel,Up,Like.Root,0.,0.);
        Put(Belly-Across*(.5*Wide),Up-Across*.45,Middle,-1.,.46);
        Put(Heel+Run,Up,Like.Tip,0.,1.);
        Put(Belly+Across*(.5*Wide),Up+Across*.45,Middle,1.,.46);
        Face(K,K+1,K+2);
        Face(K,K+2,K+3);
    }
    // Swords and caps are longer than a fighter. They break up smaller.
    double Length(const FWildLeaf& Like) const {return FMath::Clamp(Like.Run.Size()*Stretch.X,13.,118.);}
    static double Slim(const FWildLeaf& Like){return FMath::Clamp(Like.Wide/FMath::Max(1.,Like.Run.Size()),.08,1.1);}
    // A few leaves fanned from one place, each like one that grew on this tree.
    void Spray(V Heel,V Run,int Count)
    {
        if(Plan.Leaves.IsEmpty())return;
        const V Sky=(V::UpVector-Run*Run.Z).GetSafeNormal(1.e-4,Side);
        for(int J=0;J<Count;++J)
        {
            const FWildLeaf& Like=Plan.Leaves[Luck.RandRange(0,Plan.Leaves.Num()-1)];
            const double Long=FMath::Min(78.,Length(Like))*Roll(.7,1.);
            const double Fan=(J-.5*(Count-1))*.85+Roll(-.2,.2);
            const V Way=(FQuat(Sky,Fan).RotateVector(Run)+Sky*Roll(-.25,.3)).GetSafeNormal();
            Kite(Heel,Way*Long,Sky,Long*Slim(Like),Like);
        }
    }

    // ---- Wood.

    FPart Open() const
    {
        FPart Part;
        Part.First=Tree.Kit.P.Num();
        return Part;
    }
    // Everything drawn since it was opened turns about this middle from now on.
    void Close(FPart& Part,V Middle)
    {
        auto& Kit=Tree.Kit;
        Part.At=Middle;
        Part.Count=Kit.P.Num()-Part.First;
        for(int K=Part.First;K<Kit.P.Num();++K)
        {
            Kit.P[K]-=Middle;
            Part.Radius=FMath::Max(Part.Radius,Kit.P[K].Size());
        }
    }

    // The torn end of a stem: a ragged cup of pale wood with long slivers standing
    // in it. Out points away from the wood that is left. First is where the rim
    // starts among the corners.
    void Tear(const FRing& Ring,V Out,int First,int Sides)
    {
        V X,Y;
        Basis(Out,X,Y);
        // The pit lies off the middle, on a side that its own depth decides.
        const double Sunk=Roll(.1,.6),Lean=Tau*FMath::Frac(97.*Sunk);
        const V Deep=Ring.At-Out*(Ring.R*4.+4.),Pit=Ring.At-Out*(Ring.R*Sunk)+(X*cos(Lean)+Y*sin(Lean))*(.28*Ring.R);
        V Facing[8],Whole=V::ZeroVector;
        C Hue[8],Mean(0.f,0.f,0.f,0.f);
        double Shift=0.;
        for(int I=0;I<Sides;++I)
        {
            // Every face draws a hue and a place on the map, as it always has.
            Hue[I]=Fresh();
            const double Drawn=Roll();
            if(!I)Shift=Drawn;
            Facing[I]=Outward(Tree.Kit.P[First+I],Tree.Kit.P[First+I+1],Pit,Deep,Out);
            Whole+=Facing[I];
            Mean+=Hue[I]*(1.f/Sides);
        }
        // Light, colour and grain run on from one face to the next, so the break is
        // one worn hollow and not a fan of cards. It darkens into the pit.
        const double Level=.37*Shift;
        V Last=V::ZeroVector;
        for(int I=0;I<Sides;++I)
        {
            const int Prior=(I+Sides-1)%Sides,Next=(I+1)%Sides;
            const V Corner[]={Tree.Kit.P[First+I],Tree.Kit.P[First+I+1],Pit};
            const V Across=(Facing[I]^Out).GetSafeNormal(1.e-6,Side);
            if(I)Shift+=((Corner[0]-Deep)|(Last-Across))/BarkTile;
            Last=Across;
            const V Light[]={Soften(Facing[I],Facing[Prior]+Facing[I],.7),Soften(Facing[I],Facing[I]+Facing[Next],.7),Soften(Facing[I],Whole,.7)};
            const C Tint[]={Blend(Hue[Prior],Hue[I],.5),Blend(Hue[I],Hue[Next],.5),Mean*.7f};
            Facet(Corner,Light,Tint,Facing[I],Deep,Out,XY(Shift,Level),ECoat::Split,.92);
        }
        const int Slivers=Detail<.3?0:Ring.R<5.?1:Detail<.6?2:3;
        const double Dial=Roll(0.,Tau);
        for(int J=0;J<Slivers;++J)
        {
            const double A=Dial+Tau*(J+Roll(0.,.5))/Slivers;
            const V Off=X*cos(A)+Y*sin(A),Root=Ring.At+Off*(Ring.R*Roll(.25,.6))-Out*(Ring.R*.5);
            const V Tip=Root+Out*FMath::Min(80.,Ring.R*Roll(1.6,3.4))+Off*(Ring.R*Roll(-.1,.4));
            Spike(Root,Tip,Ring.R*Roll(.2,.34),Fresh(),ECoat::Split,.92);
        }
    }
    // A length of stem in its own bark. Both ends are torn open, unless it runs
    // out in a point.
    void Shaft(const FStem& Stem,double From,double To,int Sides,bool Point)
    {
        auto& Kit=Tree.Kit;
        const FWildPole& Pole=*Stem.Pole;
        int Rungs=2;
        for(const double Knot:Stem.Run)if(Knot>From && Knot<To && Rungs<6)++Rungs;
        const int K=Kit.P.Num(),Wide=Sides+1;
        const double Gap=(To-From)/Rungs;
        // Each break is oblique and leaves the bark in teeth, one long and the
        // next one short.
        double Teeth[2][8]={};
        for(auto& Rim:Teeth)
        {
            const double Slope=Roll(.3,.95),Dial=Roll(0.,Tau);
            for(int I=0;I<Sides;++I)Rim[I]=Slope*cos(Tau*I/Sides+Dial)+(I%2?Roll(.4,1.3):Roll(-.5,.1));
        }
        V Major,Minor;
        Basis(Stem.Way(From),Major,Minor);
        FRing Last=Stem.At(From);
        double Climbed=Roll();
        for(int J=0;J<=Rungs;++J)
        {
            const double S=FMath::Lerp(From,To,double(J)/Rungs);
            const FRing Ring=Stem.At(S);
            // The frame is carried along, so a bend never pinches.
            const V Run=Stem.Way(S);
            Major=(Major-Run*(Major|Run)).GetSafeNormal(1.e-6,Minor);
            Minor=Run^Major;
            if(J)Climbed+=V::Distance(Ring.At,Last.At)/FMath::Clamp(.5*Tau*(Ring.R+Last.R)/Stem.Turns,.28*BarkTile,1.3*BarkTile);
            Last=Ring;
            const bool Tip=Point && J==Rungs,Torn=!J || (J==Rungs && !Point);
            // The bark leans with the taper of the wood and rolls over at a break.
            const double Lean=(Stem.At(S-9.).R-Stem.At(S+9.).R)/18.+(Torn?J?.4:-.4:0.);
            C Seam=Pole.Dark;
            for(int I=0;I<Wide;++I)
            {
                // The last spoke is the first again, where the map closes.
                const int Spoke=I%Sides;
                const double A=Tau*Spoke/Sides;
                const V Out=Major*cos(A)+Minor*sin(A);
                V P=Ring.At+Out*(Tip?0.:Ring.R*(Spoke%2?1.05:.95));
                if(Torn)P+=Run*((J?1.:-1.)*FMath::Max(Ring.R*Teeth[J?1:0][Spoke],-.55*Gap));
                C Hue=Blend(Pole.Dark,Pole.Light,Roll(.16,.46)+(Spoke%2?.24:0.));
                if(I==0)Seam=Hue;
                else if(I==Sides)Hue=Seam;
                Kit.Put(P,Tip?Run:(Out+Run*Lean).GetSafeNormal(),FPaint(Hue,float(Pole.Rough)),Pole.Coat,XY(double(Stem.Turns)*I/Sides,Climbed));
            }
        }
        for(int J=0;J<Rungs;++J)
        for(int I=0;I<Sides;++I)
        {
            const int A=K+J*Wide+I;
            Face(A,A+1,A+1+Wide);
            Face(A,A+1+Wide,A+Wide);
        }
        Tear(Stem.At(From),-Stem.Way(From),K,Sides);
        if(!Point)Tear(Last,Stem.Way(To),K+Rungs*Wide,Sides);
    }

    // The height of whatever a heavy piece will land on, and the way that faces.
    double Sound(V P,double From,V& Up)
    {
        const V Spot=Tree.Foot+P;
        const double Soil=FMath::Max(SeaLevel,ANightIsland::Height(Spot.X,Spot.Y)),Top=Tree.Foot.Z+From;
        Up=Soil>SeaLevel?ANightIsland::Normal(Spot.X,Spot.Y):V::UpVector;
        const UWorld* World=Soundings>0 && Top>Soil+30.?Isle.GetWorld():nullptr;
        if(!World)return Soil-Tree.Foot.Z;
        --Soundings;
        FHitResult Below;
        const bool Found=World->LineTraceSingleByObjectType(Below,V(Spot.X,Spot.Y,Top),V(Spot.X,Spot.Y,Soil+8.),
            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(NightTimber),false));
        if(!Found || Below.bStartPenetrating || Below.ImpactNormal.Z<.6)return Soil-Tree.Foot.Z;
        // A roof or a boulder will hold it. The collider of another trunk would
        // leave it hanging in the air.
        const int Id=Isle.Breakable(Below);
        if(Isle.Architecture.Panels.IsValidIndex(Id))
        {
            const FNightPanel& Panel=Isle.Architecture.Panels[Id];
            if(Panel.Wild && Panel.Type==ENightPart::Timber)return Soil-Tree.Foot.Z;
        }
        Up=Below.ImpactNormal;
        return Below.ImpactPoint.Z-Tree.Foot.Z;
    }
    // Sends a piece of wood on its way. It turns from how it grew to how it will
    // lie, with its tip along Way, and comes down on whatever is there.
    void Throw(FPart& Part,V Grain,V Way,int Spins,double Thick,double Rest,bool Heavy)
    {
        V Up=Tree.Ground.Up;
        double Speed=0.;
        // The first pass finds out how far it gets, the second what lies there.
        for(int Pass=0;Pass<2;++Pass)
        {
            const V Spot=Part.Place(Part.Land);
            const double Bed=(Heavy && Pass?Sound(Spot,Part.At.Z,Up):Tree.Ground.Under(Spot))+Thick;
            Speed=FMath::Sqrt(FMath::Square(Part.Velocity.Z)+2.*Weight*FMath::Max(0.,Part.At.Z-Bed));
            Part.Land=FMath::Max(.08,(Part.Velocity.Z+Speed)/Weight);
        }
        const V Lie=(Way-Up*(Way|Up)).GetSafeNormal(1.e-3,(Drive-Up*(Drive|Up)).GetSafeNormal());
        const V Hinge=Grain^Lie;
        const double Sine=Hinge.Size();
        Part.Grain=Grain;
        Part.Axis=Sine>.02?Hinge/Sine:(Up^Lie).GetSafeNormal(1.e-6,V::UpVector);
        Part.Turn=FMath::Atan2(Sine,Grain|Lie)+Tau*Spins;
        Part.Rebound=(Heavy?.16:.24)*Speed;
        // It lies still for a while once the bounce is over.
        Part.Life=Part.Land+2.*Part.Rebound/Weight+Rest;
        Tree.Parts.Add(Part);
    }
    void Puff(V At,V Velocity,C Hue,double Thick,double Size,double Fused,double Life)
    {
        Hue.A=float(Thick);
        Tree.Dust.Add({At,Velocity,Hue,Size,Fused,Life,Roll(0.,Tau)});
    }
    C Chaff() const {return Blend(Dye(0xfff0cd),Plan.Heart,.4)*.82f;}

    // A long splinter out of the wood at one place on a stem, with bark on one of
    // its three sides.
    void Splinter(const FStem& Stem,double S,double Force)
    {
        const FRing Knot=Stem.At(S);
        const V Grain=Stem.Way(S);
        V X,Y,E,F;
        Basis(Grain,X,Y);
        const double A=Roll(0.,Tau);
        const double Girth=FMath::Clamp(Knot.R*Roll(.07,.17),1.1,4.6)*Grow,Long=FMath::Clamp(Knot.R*Roll(1.5,4.4),24.,112.)*Roll(.85,1.15);
        const V Out=X*cos(A)+Y*sin(A),Middle=Knot.At+Out*(Knot.R*Roll(.4,.95))+Grain*Roll(-26.,26.);
        const V Run=(Grain+Luck.VRand()*.2).GetSafeNormal();
        Basis(Run,E,F);
        const V Heel=Middle-Run*(.5*Long),Tip=Middle+Run*(.5*Long),Belly=FMath::Lerp(Heel,Tip,Roll(.25,.45));
        // Its edges are fullest at three different places, so it has no waist. All
        // three stay nearer to the middle than its ends.
        const V Ring[]={Belly+E*Girth-Run*(.08*Long),Belly-E*(.8*Girth)+F*(.55*Girth)+Run*(.05*Long),Belly-E*(.3*Girth)-F*(.6*Girth)+Run*(.13*Long)};
        FPart Part=Open();
        for(int J=0;J<3;++J)
        {
            const int Next=(J+1)%3;
            const C Hue=J?Fresh():Blend(Stem.Pole->Dark,Stem.Pole->Light,Roll(.25,.7));
            const C Tint[]={Hue,Hue,Hue*1.1f};
            for(const V& Point:{Heel,Tip})
            {
                const double Shift=Roll();
                const V Corner[]={Ring[J],Ring[Next],Point},Facing=Outward(Ring[J],Ring[Next],Point,Belly,Run);
                const V Light[]={Soften(Facing,Ring[J]-Belly,.3),Soften(Facing,Ring[Next]-Belly,.3),Facing};
                Facet(Corner,Light,Tint,Facing,Belly,Run,XY(Shift,.37*Shift),J?ECoat::Split:Stem.Pole->Coat,.9);
            }
        }
        Close(Part,Middle);
        // Most follow the blow. One in four springs back at whoever struck it.
        const double Along=Roll()<.24?-Roll(90.,260.):Roll(230.,660.);
        Part.Velocity=(Drive*Along+Side*Roll(-290.,290.)+Out*Roll(20.,160.)+V(0,0,Roll(110.,430.)))*Force;
        Part.Fuse=Fuse(Knot.At);
        Part.Heat=1.;
        Part.Roll=Roll(-7.,7.);
        const double Swerve=Roll(-1.5,1.5);
        Throw(Part,Run,Drive*cos(Swerve)+Side*sin(Swerve),Luck.RandRange(1,2),2.5,Roll(.3,.8),false);
    }

    // A stem breaks where it was hit and again at every weak place above. The
    // higher a log stood the further out it lands, so what is left on the ground
    // still points the way the tree fell.
    void Topple(const FStem& Stem,double Step,bool Alone,int& Room)
    {
        const double Top=Stem.Long(),Soil=Stem.Climb(Tree.Ground.Under(Stem.Rings[0].At)-4.);
        const double Break=FMath::Clamp(Stem.Climb(Cut.Z+Roll(-12.,12.)),Soil,Top);
        TArray<double,TInlineAllocator<12>> Cuts;
        Cuts.Add(Soil);
        if(Break-Soil>34. && Top-Break>34.)Cuts.Add(Break);
        for(double S=Cuts.Last()+Step*Roll(.7,1.15);Top-S>.5*Step;S+=Step*Roll(.85,1.2))Cuts.Add(S);
        Cuts.Add(Top);
        for(int J=1;J<Cuts.Num() && Room>0;++J)
        {
            // Whatever was between the two sides of the break itself is splinters.
            const double From=Cuts[J-1]+(Cuts[J-1]==Break?9.:0.),To=Cuts[J]-(Cuts[J]==Break?9.:0.);
            if(To-From<22.)continue;
            --Room;
            const FRing A=Stem.At(From),B=Stem.At(To);
            const V Middle=Stem.At(.5*(From+To)).At,Grain=(B.At-A.At).GetSafeNormal(1.e-6,V::UpVector);
            const double Girth=FMath::Max(A.R,B.R),High=Rise(Middle);
            FPart Part=Open();
            Shaft(Stem,From,To,Girth>12.?(Detail>.5?7:5):(Detail>.5?5:4),J==Cuts.Num()-1 && B.R<7.);
            Close(Part,Middle);
            const bool Butt=Middle.Z<Cut.Z;
            if(Butt)Part.Velocity=Drive*Roll(80.,170.)+Side*Roll(-110.,110.)+V(0,0,Roll(150.,240.));
            else Part.Velocity=Drive*((150.+480.*High)*Roll(.86,1.16))+Side*Roll(-130.,130.)+V(0,0,Roll(40.,150.));
            if(!Alone)Part.Velocity+=Spread(Middle)*Roll(30.,110.);
            Part.Fuse=Fuse(Middle);
            Part.Heat=1.;
            const double Swerve=Butt?Roll(-1.2,1.2):Roll(-.55,.55);
            Throw(Part,Grain,Drive*cos(Swerve)+Side*sin(Swerve),High>.3 && Roll()<.4?1:0,.85*Girth,Roll(.6,1.),true);
            // Heavy timber raises dust where it comes down.
            if(Girth>9. && Detail>.3)
            {
                const FPart& Log=Tree.Parts.Last();
                const V Spot=Log.Place(Log.Land)-V(0,0,.4*Girth);
                Puff(Spot,V(0,0,45.)+Side*Roll(-60.,60.),Chaff(),.3,Roll(52.,78.),Log.Fuse+Log.Land,Roll(.45,.65));
            }
            if(J>1 && Detail>.45)for(int I=0;I<2;++I)Splinter(Stem,From,.7);
        }
    }

    // A broken branch: torn at the thick end and, where it ends in a point, with
    // twigs and some of its leaves still on it.
    void Bough(const FStem& Limb,double From,double To,bool Leafy)
    {
        const FRing A=Limb.At(From),B=Limb.At(To);
        const V Middle=Limb.At(.5*(From+To)).At,Grain=(B.At-A.At).GetSafeNormal(1.e-6,V::UpVector);
        FPart Part=Open();
        Shaft(Limb,From,To,A.R>9. && Detail>.4?5:4,Leafy);
        // Nothing grows out of the side of a cactus.
        if(Leafy && !Limb.Pole->Turns)
        {
            V X,Y;
            Basis(Grain,X,Y);
            const int Twigs=Detail>.5?3:2;
            const double Dial=Roll(0.,Tau),Span=To-From;
            for(int J=0;J<Twigs;++J)
            {
                const double Hand=Dial+2.4*J;
                const FRing Knot=Limb.At(From+Span*(.38+.5*(J+Roll(0.,.7))/Twigs));
                const V Way=(Grain*Roll(.5,.9)+(X*cos(Hand)+Y*sin(Hand))*Roll(.6,.9)).GetSafeNormal();
                const V Tip=Knot.At+Way*(FMath::Clamp(.27*Span,20.,62.)*Roll(.8,1.2));
                Spike(Knot.At,Tip,FMath::Max(1.3,.4*Knot.R),Blend(Limb.Pole->Dark,Limb.Pole->Light,Roll(.2,.5)),Limb.Pole->Coat,Limb.Pole->Rough);
                Spray(Tip-Way*4.,Way,2);
            }
            Spray(B.At-Grain*6.,Grain,3);
        }
        Close(Part,Middle);
        Part.Velocity=Spread(Middle)*Roll(110.,280.)+Drive*((130.+330.*Rise(Middle))*Roll(.8,1.2))+V(0,0,Roll(60.,240.));
        Part.Fuse=Fuse(Middle);
        Part.Heat=.9;
        Part.Roll=Roll(-2.4,2.4);
        const V Way=FQuat(V::UpVector,Roll(-.7,.7)).RotateVector(Grain*V(1,1,0));
        Throw(Part,Grain,Way,Roll()<.5?1:0,.8*A.R+(Leafy?9.:0.),Roll(.5,.9),true);
    }

    // ---- Leaves.

    // A clump of the crown in the leaves it was drawn with. It carries the shape
    // of the tree into the first instants of the burst and thins to nothing.
    void Clump(const FWildMass& Mass)
    {
        auto& Kit=Tree.Kit;
        const V Middle=Grown(Mass.At),Half=(Mass.Size*Stretch*Roll(.7,.84)).ComponentMax(V(4,4,4));
        const FQuat Lay=Heading*Mass.Turn;
        const XY Patch(Roll(),Roll());
        FPart Part=Open();
        const int K=Part.First;
        auto Put=[&](double Dial,double Z)
        {
            const double Flat=FMath::Sqrt(1.-Z*Z);
            const V Way(cos(Dial)*Flat,sin(Dial)*Flat,Z),Off=Way*Half*Roll(.84,1.12);
            const XY Map=Patch+XY(Off.X+.4*Off.Z,Off.Y-.5*Off.Z)/LeafTile;
            Kit.Put(Middle+Lay.RotateVector(Off),Lay.RotateVector((Way/Half).GetSafeNormal()),
                FPaint(Blend(Mass.Shade,Mass.Lit,.5+.5*Z),.84f),ECoat::Mass,Map);
        };
        Put(0.,1.);
        for(int J=0;J<10;++J)Put(Tau*(J%5+(J<5?0.:.5))/5.,J<5?.42:-.46);
        Put(0.,-1.);
        for(int J=0;J<5;++J)
        {
            const int A=K+1+J,B=K+1+(J+1)%5;
            Face(K,A,B);
            Face(A,A+5,B);
            Face(B,A+5,B+5);
            Face(A+5,K+11,B+5);
        }
        // The standing tree lights each billow partly as one with its crown. Do the
        // same, or the light would jump in the instant that these take over.
        for(int J=K;J<K+12;++J)
            Kit.N[J]=(Kit.N[J]*.62+(Kit.P[J]-Crown).GetSafeNormal()*.38+V(0,0,.14)).GetSafeNormal(1.e-6,Kit.N[J]);
        Close(Part,Middle);
        Loose(Part,.75);
        // A mass this size heaves over. It does not spin like a leaf.
        Part.Turn*=.4;
        Part.Fuse=0.;
        Part.Life=Roll(.36,.62);
        Part.Fade=.92*Part.Life;
        Tree.Parts.Add(Part);
    }
    // Sends something leafy out of the crown. The burst carries it out and along
    // with the blow, the air stops it, and it sinks downwind. Heft runs from a
    // petal at zero to a slab of cap at one.
    void Loose(FPart& Part,double Heft)
    {
        const V Out=((Part.At-Crown)*V(1,1,.7)).GetSafeNormal(1.e-2,Drive);
        const double A=Roll(0.,Tau);
        Part.Velocity=Out*Roll(130.,420.)+Drive*Roll(130.,400.)+Luck.VRand()*110.+V(0,0,Roll(10.,230.));
        Part.Drag=FMath::Lerp(3.2,1.3,Heft)*Roll(.85,1.15);
        Part.Drift=Wind*Roll(.5,1.5)-V(0,0,FMath::Lerp(170.,430.,Heft)*Roll(.8,1.25));
        Part.Sway=FMath::Lerp(20.,4.,Heft)*Roll(.5,1.3);
        Part.Pace=FMath::Lerp(4.6,2.4,Heft)*Roll(.8,1.25);
        Part.Phase=Roll(0.,Tau);
        Part.Axis=V(cos(A),sin(A),0.);
        Part.Turn=Roll(-10.,10.);
        Part.Roll=Roll(-1.5,1.5);
        Part.Fuse=FMath::Min(.07,V::Distance(Part.At,Cut)/12000.);
    }
    // Leaves leave from where they really hung, in their own size and colour.
    void Flurry(int Want)
    {
        const int All=Plan.Leaves.Num();
        Want=FMath::Min(All,Want);
        for(int J=0;J<Want;++J)
        {
            const FWildLeaf& Like=Plan.Leaves[J*All/Want];
            // From far away fewer and larger ones make the same cloud.
            const double Long=FMath::Min(118.,Length(Like)*FMath::Min(1.8,Grow));
            const V Heel=Grown(Like.Heel),Run=Heading.RotateVector(Like.Run).GetSafeNormal(1.e-6,V::ForwardVector);
            const V Middle=Heel+Run*(.5*Long);
            const bool Bunch=J%6==0 && Long<72.;
            FPart Part=Open();
            if(Bunch)Spray(Heel,Run,4);
            else Kite(Heel,Run*Long,Heading.RotateVector(Like.Sky),Long*Slim(Like),Like);
            Close(Part,Middle);
            const double Heft=FMath::SmoothStep(42.,112.,Bunch?66.:Long);
            Loose(Part,Heft);
            Part.Life=FMath::Lerp(Roll(1.7,3.2),Roll(1.3,1.9),Heft);
            Part.Fade=.45;
            Tree.Parts.Add(Part);
        }
    }

    void Fell()
    {
        TArray<FStem> Stems,Limbs;
        double Total=0.;
        for(const FWildPole& Pole:Plan.Poles)
        {
            if(Pole.Rings.Num()<2)continue;
            FStem Stem;
            Stem.Pole=&Pole;
            double Passed=0.,Stout=0.;
            for(const FRing& Knot:Pole.Rings)
            {
                const V P=Grown(Knot.At);
                if(Stem.Rings.Num())Passed+=V::Distance(P,Stem.Rings.Last().At);
                Stem.Rings.Add({P,Knot.R*Stretch.X});
                Stem.Run.Add(Passed);
                Stout=FMath::Max(Stout,Knot.R);
            }
            if(Passed<45.)continue;
            Stem.Turns=Pole.Turns?Pole.Turns:FMath::Max(1,FMath::RoundToInt32(.8*Tau*Stout/BarkTile));
            if(Pole.Rings[0].At.Z>60.)Limbs.Add(MoveTemp(Stem));
            else
            {
                Total+=Passed;
                Stems.Add(MoveTemp(Stem));
            }
        }
        Stems.Sort([](const FStem& A,const FStem& B){return A.Rings[0].R>B.Rings[0].R;});
        Limbs.Sort([](const FStem& A,const FStem& B){return A.Long()*A.Rings[0].R>B.Long()*B.Rings[0].R;});
        if(Stems.Num())
        {
            Bole=Stems[0];
            Cut=Bole.At(Bole.Climb(Cut.Z)).At;
        }

        int Room=FMath::RoundToInt32(3.+13.*Detail);
        const double Step=FMath::Clamp(Total/(3.+6.*Detail),178.,310.);
        for(const FStem& Stem:Stems)Topple(Stem,Step,Stems.Num()==1,Room);

        int Boughs=FMath::RoundToInt32(1.+12.*Detail);
        const int Stride=FMath::Max(1,Limbs.Num()/FMath::Max(1,Boughs));
        for(int J=0;J<Limbs.Num() && Boughs>0;J+=Stride)
        {
            // A long limb snaps near its middle and both halves fly.
            const FStem& Limb=Limbs[J];
            const double Long=Limb.Long(),Snap=Long>260. && Boughs>1?Long*Roll(.4,.58):0.;
            if(Snap>0.)
            {
                Bough(Limb,0.,Snap,false);
                --Boughs;
            }
            Bough(Limb,Snap,Long,true);
            --Boughs;
        }

        // A plant with little leaf to lose throws more chips.
        const int Scant=FMath::Max(0,160-Plan.Leaves.Num())/8,Chips=4+FMath::RoundToInt32((24.+Scant)*Detail);
        const int Kinds=FMath::Min(3,Stems.Num());
        for(int J=0;J<Chips && Kinds>0;++J)
        {
            const FStem& Stem=Stems[J%Kinds];
            Splinter(Stem,Stem.Climb(Cut.Z),1.);
        }

        const int Clumps=FMath::Min(Plan.Masses.Num(),FMath::RoundToInt32(2.+12.*Detail));
        for(int J=0;J<Clumps;++J)Clump(Plan.Masses[J]);
        Flurry(FMath::RoundToInt32(10.+146.*Detail));

        for(int J=0;J<4;++J)
        {
            const V Way=(Drive*(J%2?-.5:1.)+Side*Roll(-.9,.9)).GetSafeNormal();
            Puff(Cut+Way*20.,Way*Roll(110.,260.)+V(0,0,Roll(20.,80.)),Chaff(),.36,Roll(34.,58.),0.,Roll(.42,.66));
        }
        // A breath of the crown's own colour hides the instant it comes apart.
        for(int J=0;J<FMath::Min(4,Clumps);++J)
        {
            const FWildMass& Mass=Plan.Masses[J];
            const V Spot=Grown(Mass.At);
            Puff(Spot,Spread(Spot)*170.+Drive*110.,Blend(Mass.Shade,Mass.Lit,.7),.3,Roll(95.,140.),0.,Roll(.34,.46));
        }
        for(const FPart& Part:Tree.Parts)Tree.End=FMath::Max(Tree.End,Part.Fuse+Part.Life);
        for(const FDust& Cloud:Tree.Dust)Tree.End=FMath::Max(Tree.End,Cloud.Fuse+Cloud.Life);
    }
};

// Every tree that is coming down.
class FWoodland
{
public:
    FWoodland()=default;
    ~FWoodland(){Clear();}
    UE_NONCOPYABLE(FWoodland)

    void Record(USceneComponent* Root,const FBlow& Fresh)
    {
        if(!Anchor.IsValid() || Anchor->GetOwner()!=Root->GetOwner())Anchor=Root;
        // One break speaks for every pellet that caused it.
        for(const FBlow& Blow:Blows)if(Blow.Panel==Fresh.Panel)return;
        if(Blows.Num()<64)Blows.Add(Fresh);
    }
    void Step(double Dt)
    {
        if(Blows.IsEmpty() && Falls.IsEmpty())return;
        FLens Lens;
        auto* Host=Anchor.Get();
        if(!Host || !Lens.Open(Host))
        {
            // The island is closed or has no viewer. Let go of everything.
            Clear();
            return;
        }
        for(int J=Falls.Num()-1;J>=0;--J)
        {
            FFall& Fall=Falls[J];
            Fall.Age+=Dt;
            if(Fall.Age<Fall.End && Fall.Canvas.IsValid())continue;
            Fall.Drop();
            Falls.RemoveAt(J);
        }
        if(!Blows.IsEmpty())Resolve(*Host,Lens);
        for(FFall& Fall:Falls)Fall.Pose(Lens);
    }

private:
    TWeakObjectPtr<USceneComponent> Anchor;
    TArray<FBlow> Blows;
    TArray<FFall> Falls;                   // the oldest first

    void Clear()
    {
        for(FFall& Fall:Falls)Fall.Drop();
        Falls.Reset();
        Blows.Reset();
    }
    // The nearest trees first, and a few in any one frame. Whatever still has to
    // wait is part of a whole wood going down at once.
    void Resolve(USceneComponent& Host,const FLens& Lens)
    {
        const auto* Isle=Cast<ANightIsland>(Host.GetOwner());
        if(!Isle)
        {
            Blows.Reset();
            return;
        }
        for(FBlow& Blow:Blows)Blow.Gap=V::Distance(Blow.Foot,Lens.Eye);
        Blows.Sort([](const FBlow& A,const FBlow& B){return A.Gap<B.Gap;});
        if(Blows.Num()>Most)Blows.SetNum(Most);
        const int Count=FMath::Min(3,Blows.Num());
        while(Falls.Num()+Count>Most)
        {
            Falls[0].Drop();
            Falls.RemoveAt(0);
        }
        const double Crowd=FMath::Min(1.,2.2/(Falls.Num()+Blows.Num()));
        for(int J=0;J<Count;++J)
        {
            const FBlow& Blow=Blows[J];
            // Half the width of the picture there, in centimetres. Beyond this a
            // tree is a few pixels tall.
            const double Span=FMath::Max(60.,Blow.Gap*Lens.Slope);
            if(Span>60000.)continue;
            const bool Seen=Lens.Sees(Blow.Foot+V(0,0,450),700.);
            const double Detail=FMath::Max(.14,FMath::Clamp(1.3*FMath::Sqrt(1000./Span),.2,1.)*Crowd*(Seen?1.:.6));
            FFall& Fall=Falls.AddDefaulted_GetRef();
            Fall.Foot=Blow.Foot;
            Fall.Ground.Up=ANightIsland::Normal(Blow.Foot.X,Blow.Foot.Y);
            Fall.Ground.Sea=SeaLevel-Blow.Foot.Z;
            FCarver(Fall,Blow,*Isle,Detail).Fell();
            Fall.Raise(Host,Blow.Suit.Get(),Blow.Gap<7000.);
        }
        Blows.RemoveAt(0,Count);
    }
};
}

struct FFelling::FStand:FellingArt::FWoodland{};

FFelling::FFelling()=default;
FFelling::~FFelling()=default;

bool FFelling::Take(USceneComponent* Root,const FNightBlock& Block,FVector Hit,FVector Outward,int Seed)
{
    const auto* Isle=Root?Cast<ANightIsland>(Root->GetOwner()):nullptr;
    if(!Isle || !Isle->Architecture.Panels.IsValidIndex(Block.Panel))return false;
    FellingArt::FBlow Blow;
    if(!FellingArt::Recognise(Isle->Architecture.Panels[Block.Panel],Blow))return false;
    // The instance has already been put away, so the tree is measured from the
    // solid it shares its foot with. FNightEcology::Plant has the proportions.
    Blow.Stretch=FVector(Block.Extent.X/31.,Block.Extent.X/31.,Block.Extent.Z/NightNature::StemHalf(Blow.Region,Blow.Choice));
    Blow.Foot=Block.Center-FVector(0,0,Block.Extent.Z-NightNature::StemRoot*Blow.Stretch.Z);
    Blow.Yaw=NightNature::TreeYaw(Blow.Region,Blow.Choice,FVector2D(Blow.Foot),2.*FMath::Atan2(Block.Rotation.Z,Block.Rotation.W));
    Blow.Hit=Hit;
    Blow.Out=Outward;
    Blow.Panel=Block.Panel;
    Blow.Seed=int(HashCombineFast(uint32(Seed),7919u*uint32(Block.Panel)));
    if(!Stand)Stand=MakeUnique<FStand>();
    Stand->Record(Root,Blow);
    return true;
}
void FFelling::Step(float Dt)
{
    if(Stand)Stand->Step(Dt);
}
void FFelling::Study(int Region,int Choice)
{
    if(Choice>=0 && Choice<WildCount(Region))FellingArt::Study(Region,Choice);
}
UProceduralMeshComponent* FFelling::Rehearse(USceneComponent& Root,const UStaticMesh& Tree,FVector Spot)
{
    // A tenth of a millimetre across. It is drawn, but no pixel ever shows it.
    FellingArt::FFall Speck;
    Speck.Foot=Spot;
    for(int J=0;J<3;++J)
        Speck.Kit.Put(FVector(J==1?.01:0.,J==2?.01:0.,0.),FVector::UpVector,Reef::FPaint(0xf6b768),ECoat::Split,FVector2D(.1*J,.2*J));
    Speck.Kit.Tri(0,1,2);
    Speck.Raise(Root,FellingArt::Cloth(Tree),true);
    return Speck.Canvas.Get();
}
}
