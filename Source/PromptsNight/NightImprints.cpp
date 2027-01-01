#include "NightImprints.h"
#include "NightFighter.h"
#include "NightBuggy.h"
#include "NightVideo.h"
#include "NightAtlas.h"
#include "NightCourt.h"
#include "NightIsland.h"
#include "NightDrifts.h"
#include "NightRules.h"
#include "NightTile.h"
#include "ReefGeometry.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"

namespace ShoalArt
{
namespace ImprintArt
{
using V=FVector;
using XY=FVector2D;
using C=FLinearColor;
using Reef::Dye;

constexpr double Round=UE_DOUBLE_TWO_PI;
constexpr double Waterline=-2.3;   // the lagoon is drawn at -2 and covers anything lower
constexpr double Skin=-1.2;        // rings ride just above it

// 32 prints, seated in four pages of eight. A page is two sections with fixed
// triangles, so a step rewrites its own page and nothing is ever rebuilt.
constexpr int Slots=32,Seats=8,Leaves=Slots/Seats;
constexpr int PadCount=5,Spokes=12,PadPoints=3*Spokes;          // 58 triangles each
constexpr int HeapCount=3,Stations=6,HeapPoints=3*Stations;     // 20
constexpr int BitCount=10,BitPoints=5;                          // 4
constexpr int StainPoints=PadCount*PadPoints;
constexpr int EarthPoints=HeapCount*HeapPoints+BitCount*BitPoints;
enum ESheet{Stain,Earth,NumSheets};   // shade in the hollows, then whatever stands up around them

enum class EForm:uint8{Boot,Paw,Claw,Arm,Coil,Wing,None};
static EForm FormOf(const FString& Kind)
{
    static const TCHAR* const Names[]={TEXT("biped"),TEXT("quadruped"),TEXT("crawler"),TEXT("radial"),
        TEXT("serpent"),TEXT("hover"),TEXT("ray")};
    for(int J=0;J<int(UE_ARRAY_COUNT(Names));++J)
        if(Kind==Names[J])return EForm(FMath::Min(J,int(EForm::Wing)));
    return EForm::None;
}

struct FStep
{
    V At=V::ZeroVector,Heading=V::ForwardVector;
    double Speed=0.,Scale=1.,Range=0.;
    EForm Form=EForm::None;
    int Side=0;
    bool Own=false,Deep=false;     // by whoever the camera follows
};

// One hollow of a sole in cm, +X to the toes and +Y to the outside of the foot.
// An arc keeps its radius in Fore, its middle in Yaw and its span in Taper.
struct FPad
{
    double X,Y,Fore,Aft,Half;
    double Yaw,Taper,Square;       // turned out, wider in front, squarer than an ellipse above 2
    double Depth;
    bool Arc=false;
};
struct FSole
{
    FPad Pads[PadCount];
    int Body;                      // this many pads are the foot itself, the rest is its tread
    FPad Rim;                      // where the ground is pushed up
    double Facing,Sweep;           // the part of the rim in use
    double Front,Back,Broad;       // reach from the bone
    double Gauge;                  // size of what it moves, next to a boot
    int Loose;
    double Life,Splay;             // seconds, and how far the toes turn out
};
static const FSole Soles[]={
    // Boot. The bone is the ankle, so most of the sole lies ahead of it: a toe
    // cap, a split ball and a heel inside the faint line of the welt.
    {{{5.,.1,15.,14.8,5.2,0.,.14,2.5,.5},
      {14.7,-.4,4.6,3.2,4.5,0.,-.1,2.5,1.},
      {7.,-2.75,3.5,3.9,2.1,-.07,.06,3.,.95},
      {6.4,2.8,3.5,3.9,2.2,.07,.1,3.,.95},
      {-5.2,.1,3.3,4.2,3.7,0.,.05,2.6,1.}},
     1,{5.,.1,15.,14.8,5.4,0.,.14,2.5,1.},0.,Round,20.,9.8,6.,1.,10,2.6,.11},
    // Paw. A broad pad and four teardrops that narrow towards the claws.
    {{{-1.2,0.,2.7,2.7,3.5,0.,-.26,2.3,1.},
      {4.,-1.6,2.1,1.5,1.25,-.07,-.32,2.,.95},
      {4.,1.6,2.1,1.5,1.25,.07,-.32,2.,.95},
      {1.8,-4.,1.9,1.5,1.2,-.28,-.32,2.,.85},
      {1.8,4.,1.9,1.5,1.2,.28,-.32,2.,.85}},
     PadCount,{1.,0.,5.4,5.2,5.3,0.,0.,2.2,1.},0.,Round,6.4,4.2,5.3,.66,7,2.4,.06},
    // Claw. One dent from the point of a leg, with a nick to either side.
    {{{.5,0.,3.8,2.1,1.3,0.,-.55,2.,1.},
      {-1.7,1.8,1.5,1.1,.62,.42,-.3,2.,.7},
      {-1.4,-1.8,1.5,1.1,.62,-.42,-.3,2.,.7}},
     PadCount,{0.,0.,4.2,3.2,2.8,0.,0.,2.,1.},0.,Round,4.3,3.2,2.8,.42,4,1.8,.62},
    // Arm. The curl of a tentacle and four cups inside it, smaller to the tip.
    {{{0.,0.,8.4,0.,2.3,.9,2.5,0.,1.,true},
      {4.89,-.24,1.55,1.55,1.55,0.,0.,2.,.85},
      {4.04,2.77,1.35,1.35,1.35,0.,0.,2.,.8},
      {1.55,4.65,1.15,1.15,1.15,0.,0.,2.,.75},
      {-1.35,4.71,.95,.95,.95,0.,0.,2.,.7}},
     PadCount,{0.,0.,10.6,10.6,10.6,0.,0.,2.,1.},.9,2.2,10.6,5.5,10.6,.8,5,2.6,0.},
    // Coil. One bow of a sidelong track and the finer line of its belly.
    {{{0.,-21.,21.,0.,4.2,UE_DOUBLE_HALF_PI,1.15,0.,1.,true},
      {0.,-21.,17.2,0.,1.2,UE_DOUBLE_HALF_PI,.8,0.,.5,true}},
     PadCount,{0.,-21.,25.5,25.5,25.5,0.,0.,2.,1.},UE_DOUBLE_HALF_PI,1.,12.,12.,5.,.8,6,2.4,0.}};
static_assert(UE_ARRAY_COUNT(Soles)==int(EForm::Wing));

// What six kinds of ground make of a step.
enum EStuff:uint8{Turf,Sand,Snow,Salt,Path,Stone,NumStuff};
struct FTake
{
    double Dark;                   // opacity of the hollow
    double Tread;                  // how much of a pattern it holds
    double Soft;                   // width of its walls in cm
    double Heap;                   // height of the rim a boot leaves
    double Loose;                  // odds of each fragment
    C Ink;                         // colour in the hollow, as a share of the ground's own
};
static const FTake Takes[]={
    {.42,.42,1.7,.3,1.,C(.10f,.11f,.09f)},
    {.34,.72,1.4,1.7,.6,C(.17f,.11f,.09f)},
    {.30,1.,.85,2.1,.6,C(.09f,.16f,.34f)},
    {.27,.8,.65,.8,.6,C(.09f,.18f,.26f)},
    {.28,.9,.95,.55,.5,C(.15f,.11f,.09f)},
    {.10,.45,1.,0.,.3,C(.12f,.11f,.11f)}};
static_assert(UE_ARRAY_COUNT(Takes)==int(NumStuff));

// The ground under one step. The climate has no roads or yards in it, so they are
// laid over it here, and then the same tests as in Lawn.ush sort it into kinds.
struct FGround
{
    double Share[NumStuff]{};      // adds up to one
    double Litter=0.,Petals=0.,Lumen=0.,Damp=0.;
    C Tone=C::White,Soil=C::White;

    FGround(XY At,double Floor,double Upright)
    {
        const auto Here=NightReach::Climate(At);
        const float* W=Here.Weight;
        double Worn=1.-FMath::SmoothStep(164.,474.,double(NightReach::Trail(At)));
        if(NightReach::Clearance(At)<600.f)Worn=FMath::Max(Worn,NightCourt::Yard(At));
        const C Pigment=Dye(0xddac76)*FMath::Max(0.f,1.f-W[1]-W[6]-W[7])+Dye(0xaf9ea4)*W[1]
                       +Dye(0xa6bec2)*W[6]+Dye(0xbd93a1)*W[7];
        const C Hue=FMath::Lerp(Here.Paint,Pigment,float(.91*Worn));

        const double Cold=FMath::SmoothStep(-.10,.16,double(Hue.B-.8f*Hue.R));
        const double Pale=FMath::SmoothStep(.22,.42,double(FMath::Min3(Hue.R,Hue.G,Hue.B)));
        // Snow on a shaded bank may read darker than the level snow
        // above it. Keep the cold covering through the incline instead
        // of switching both the skid and footfall to rock at the lip.
        const double Frost=FMath::SmoothStep(.22,.92,double(W[1]))*FMath::SmoothStep(.24,.84,Cold);
        const double Bare=(1.-FMath::SmoothStep(.787,.981,Upright))*(1.-.94*Frost);
        const double Plants=W[0]+W[2]+.84*W[3]+W[5]+.64*W[7]+.26*W[1]+.038*W[4]+.124*W[6];
        Share[Path]=FMath::SmoothStep(.25,.7,Worn);
        double Rest=1.-Share[Path];
        Share[Stone]=Rest*FMath::SmoothStep(.22,.68,Bare);
        Rest-=Share[Stone];
        const double Green=Rest*(1.-Cold*Pale)*FMath::SmoothStep(.16,.58,Plants);
        Rest-=Green;
        // What is cold and bare is snow on the mountain and crust on the flats.
        const double Icy=Rest*Cold;
        const double Powder=FMath::Min(1.,1.5*W[1]),Crust=FMath::Min(1.,1.5*W[6]);
        const double Both=FMath::Max(1.,Powder+Crust);
        Share[Snow]=Icy*Powder/Both;
        Share[Salt]=Icy*Crust/Both;
        // Beaches are painted over the lawn.
        const double Shore=1.-FMath::SmoothStep(55.,415.,Floor);
        Share[Sand]=Rest-Icy+Green*Shore;
        Share[Turf]=Green*(1.-Shore)+Icy-Share[Snow]-Share[Salt];

        // Windblown patches reach grass well below the snow line. Keep
        // tread, footsteps and wheel spray on the same powder as Lawn.
        const double Bank=NightDrifts::Depth(At.X,At.Y);
        const double Cover=FMath::SmoothStep(2.,9.,Bank);
        if(Cover>0.)
        {
            for(double& Weight:Share)Weight*=1.-Cover;
            Share[Snow]+=Cover;
        }
        const double Soft=Share[Turf]+.6*Share[Path];
        Litter=W[3]*Soft;
        Petals=W[2]*Soft;
        Lumen=W[7]*Soft;
        Damp=1.-FMath::SmoothStep(5.,40.,Floor);
        const float Shade=float(FMath::Clamp(.969+.53*(Upright-.93),.68,1.)),Wet=float(Damp);
        Tone=C(Hue.R*Shade*(1.f-.30f*Wet),Hue.G*Shade*(1.f-.24f*Wet),Hue.B*Shade*(1.f-.14f*Wet));
        if(Cover>0.)
        {
            const C PowderHue=FMath::Lerp(C(.23f,.39f,.61f),C(.85f,.92f,1.f),float(FMath::SmoothStep(6.,22.,Bank)));
            Tone=FMath::Lerp(Tone,PowderHue*Shade,float(Cover));
        }
        Soil=Pigment*(.3f*Shade);
    }
    FTake Take() const
    {
        FTake Sum{0.,0.,0.,0.,0.,C(0.f,0.f,0.f,0.f)};
        for(int J=0;J<NumStuff;++J)
        {
            const FTake& Each=Takes[J];
            const double W=Share[J];
            Sum.Dark+=W*Each.Dark;
            Sum.Tread+=W*Each.Tread;
            Sum.Soft+=W*Each.Soft;
            Sum.Heap+=W*Each.Heap;
            Sum.Loose+=W*Each.Loose;
            Sum.Ink+=Each.Ink*float(W);
        }
        return Sum;
    }
};

// A point on the edge of a pad, by the angle around its middle.
static XY Around(const FPad& Pad,double Angle)
{
    const double X=FMath::Cos(Angle),Y=FMath::Sin(Angle);
    const double K=FMath::Pow(FMath::Pow(FMath::Abs(X),Pad.Square)+FMath::Pow(FMath::Abs(Y),Pad.Square),-1./Pad.Square);
    const XY Q(X*K*(X>0.?Pad.Fore:Pad.Aft),Y*K*Pad.Half*(1.+Pad.Taper*X*K));
    const double Cos=FMath::Cos(Pad.Yaw),Sin=FMath::Sin(Pad.Yaw);
    return XY(Pad.X+Cos*Q.X-Sin*Q.Y,Pad.Y+Sin*Q.X+Cos*Q.Y);
}

// Twelve points around a pad, from the front tip to the back one and home along
// the other side. Pairs of them close any shape, a crescent included, where a fan
// around one middle point would spill out of the curve.
struct FOutline
{
    XY Edge[Spokes],Core[Spokes],Out[Spokes];

    explicit FOutline(const FPad& Pad)
    {
        constexpr int Far=Spokes/2;
        const XY Mid(Pad.X,Pad.Y),Axis(FMath::Cos(Pad.Yaw),FMath::Sin(Pad.Yaw));
        for(int J=0;J<Spokes;++J)
        {
            if(!Pad.Arc)
            {
                Edge[J]=Around(Pad,Round*J/Spokes);
                Core[J]=Mid+Axis*(.55*((Edge[J]-Mid)|Axis));
                continue;
            }
            const double T=double(J<=Far?J:Spokes-J)/Far;
            const double Belly=Pad.Half*FMath::Pow(FMath::Max(0.,FMath::Sin(UE_DOUBLE_PI*T)),.6);
            const double A=Pad.Yaw+Pad.Taper*(T-.5),B=Pad.Yaw+.8*Pad.Taper*(T-.5);
            Edge[J]=Mid+XY(FMath::Cos(A),FMath::Sin(A))*(Pad.Fore+(J<Far?Belly:-Belly));
            Core[J]=Mid+XY(FMath::Cos(B),FMath::Sin(B))*Pad.Fore;
        }
        for(int J=0;J<Spokes;++J)
        {
            const XY Along=Edge[(J+1)%Spokes]-Edge[(J+Spokes-1)%Spokes];
            Out[J]=XY(Along.Y,-Along.X).GetSafeNormal();
        }
    }
};

// One sole set down on the terrain. A left foot is a mirrored right one.
struct FStance
{
    V Foot=V::ZeroVector,Up=V::UpVector,Ahead=V::ForwardVector,Across=V::RightVector;
    double Cos=1.,Sin=0.,Hand=1.,Scale=1.,Lift=.6;

    V Lean(XY Sole) const
    {
        return Ahead*(Cos*Sole.X-Sin*Sole.Y)+Across*(Hand*(Sin*Sole.X+Cos*Sole.Y));
    }
    // Every point finds its own height, so a print bends with the ground.
    V Rest(XY Sole,double Above) const
    {
        const V Arm=Lean(Sole);
        const double X=Foot.X+Arm.X,Y=Foot.Y+Arm.Y;
        return V(X,Y,ANightIsland::Height(X,Y)+Above);
    }
    // The way back, for a level direction in the world.
    XY Local(XY Plan) const
    {
        const V Arm(Plan.X,Plan.Y,0.);
        const double A=Arm|Ahead,B=Hand*(Arm|Across);
        return XY(Cos*A+Sin*B,Cos*B-Sin*A);
    }
};

struct FMark
{
    float Dark=0.f,Gleam=0.f;
    float Grain=0.f;               // how long this point holds out while the rest dissolves
};
struct FHeap
{
    double High=0.;                // none at zero
    V Lay[HeapPoints];             // outer foot, crest and inner foot of each station, on the terrain
    V Slope[Stations];
    double Swell[Stations];
};
struct FBit
{
    bool Rooted=false;             // hinged where it stands, or thrown
    V At=V::ZeroVector;
    XY Slide=XY::ZeroVector;
    double Long=0.,Wide=0.,Thick=0.;   // none at zero
    double Yaw=0.,Spin=0.,Hop=0.,Air=.1;
    double Low=0.,High=0.,Wait=0.; // lean off the ground, the one it goes back to, and when
    double Grain=0.;
};
struct FPrint
{
    uint32 Serial=0;               // order of arrival, none while the seat is free
    int Slot=0;
    bool Own=false,Water=false,Raised=false;
    double Age=0.,Life=0.,Last=1.; // seconds, the last of them spent leaving
    double Reach=0.,Force=1.,Glow=1.;
    // Each sheet lies still between these two ages and costs nothing meanwhile.
    double Still[NumSheets]={.09,.12},Wake[NumSheets]={1e9,1e9};
    double Drawn[NumSheets]={-1.,-1.};
    FStance Pose;
    C Ink[PadCount],Shine=C::White;
    FMark Marks[StainPoints];
    FHeap Heaps[HeapCount];
    FBit Bits[BitCount];

    double Leaving() const {return FMath::Clamp((Age-Life+Last)/Last,0.,1.);}
    bool Stirs(int Sheet,double When) const
    {
        return When<Still[Sheet] || When>=FMath::Min(Wake[Sheet],Life-Last);
    }
    // Quick at first, then 40 times a second, with one more after it comes to rest.
    bool Due(int Sheet) const
    {
        if(Drawn[Sheet]<0.)return true;
        return (Stirs(Sheet,Age) || Stirs(Sheet,Drawn[Sheet])) && Age-Drawn[Sheet]>=(Age<.75?1./90.:1./40.);
    }
};
struct FPage
{
    Reef::FReefMesh Sheets[NumSheets];
    bool Dirty[NumSheets]={},Shown[NumSheets]={};
};
struct FSlab
{
    FBox2D Area;
    int Panel;
};

// Flagstones, pond skins and plank floors lie on the terrain without collision,
// so no trace can find them. Their triangles can.
static bool Covers(const FNightPanel& Panel,const FProcMeshSection& Part,V At)
{
    const auto& Points=Part.ProcVertexBuffer;
    const auto& Faces=Part.ProcIndexBuffer;
    const auto Near=Panel.FacesAt(Part,At);
    for(int IScan=0;IScan<Near.Count;++IScan)
    {
        const int J=Near[IScan];
        const V A=Points[int(Faces[J])].Position-At;
        const V B=Points[int(Faces[J+1])].Position-At;
        const V D=Points[int(Faces[J+2])].Position-At;
        const double AB=A.X*B.Y-A.Y*B.X,BD=B.X*D.Y-B.Y*D.X,DA=D.X*A.Y-D.Y*A.X,Area=AB+BD+DA;
        if(FMath::Abs(Area)<.01 || FMath::Min3(AB*Area,BD*Area,DA*Area)<0.)continue;
        const double Above=(A.Z*BD+B.Z*DA+D.Z*AB)/Area;
        if(Above>-1. && Above<30.)return true;
    }
    return false;
}

#include "NightTyres.inl"

class FTracks
{
public:
    FTracks()
    {
        const C Clear(0.f,0.f,0.f,0.f);
        for(FPage& Page:Pages)for(int S=0;S<Seats;++S)
        {
            auto& Shade=Page.Sheets[Stain];
            for(int K=0;K<PadCount;++K)
            {
                constexpr int Far=Spokes/2;
                const int A=Shade.P.Num();
                for(int J=0;J<PadPoints;++J)Shade.Vertex(V::ZeroVector,V::UpVector,Clear);
                Shade.Tri(A,A+1,A+Spokes-1);
                for(int J=1;J<Far-1;++J)
                {
                    Shade.Tri(A+J,A+J+1,A+Spokes-J-1);
                    Shade.Tri(A+J,A+Spokes-J-1,A+Spokes-J);
                }
                Shade.Tri(A+Far-1,A+Far,A+Far+1);
                for(int J=0;J<2*Spokes;++J)
                {
                    const int B=J/Spokes*Spokes+(J+1)%Spokes;
                    Shade.Tri(A+J,A+J+Spokes,A+B);
                    Shade.Tri(A+B,A+J+Spokes,A+B+Spokes);
                }
            }
            auto& Solid=Page.Sheets[Earth];
            for(int K=0;K<HeapCount;++K)
            {
                const int A=Solid.P.Num();
                for(int J=0;J<HeapPoints;++J)Solid.Vertex(V::ZeroVector,V::UpVector,Clear);
                for(int J=0;J<Stations-1;++J)for(int I=0;I<2;++I)
                {
                    const int B=A+3*J+I;
                    Solid.Tri(B,B+1,B+3);
                    Solid.Tri(B+1,B+4,B+3);
                }
            }
            for(int K=0;K<BitCount;++K)
            {
                // Root, left, right, tip and a raised heart.
                const int A=Solid.P.Num();
                for(int J=0;J<BitPoints;++J)Solid.Vertex(V::ZeroVector,V::UpVector,Clear);
                Solid.Tri(A+4,A+2,A+3);
                Solid.Tri(A+4,A,A+2);
                Solid.Tri(A+4,A+1,A);
                Solid.Tri(A+4,A+3,A+1);
            }
        }
    }
    ~FTracks(){if(auto* Mesh=Canvas.Get())Mesh->DestroyComponent();}
    UE_NONCOPYABLE(FTracks)

    bool Belongs(const ANightIsland* Isle) const {return Home.Get()==Isle && (Barred || Canvas.IsValid());}

    void Settle(ANightIsland& Isle)
    {
        Home=&Isle;
        auto* Root=Isle.GetRootComponent();
        Barred=!Root || !Reef::Material(TEXT("Glass")) || !Reef::Material(TEXT("Field"));
        if(Barred)return;
        auto* Mesh=Reef::Make<UProceduralMeshComponent>(Root);
        Mesh->SetWorldTransform(FTransform::Identity);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(false);
        Mesh->bUseAsOccluder=false;
        Mesh->SetTranslucentSortPriority(-1);
        for(int J=0;J<Leaves;++J)for(int K=0;K<NumSheets;++K)
        {
            auto& Sheet=Pages[J].Sheets[K];
            Sheet.Section(Mesh,J*NumSheets+K,K==Stain?TEXT("Glass"):TEXT("Field"));
            Mesh->SetMeshSectionVisible(J*NumSheets+K,false);
            // From here on an empty channel means unchanged.
            Sheet.I.Empty();
            Sheet.UV.Empty();
            if(K==Stain)Sheet.N.Empty();
        }
        // A hidden triangle across the map keeps the bounds, and with them the
        // occlusion result, from changing at every step.
        constexpr double Edge=NightReach::Half;
        constexpr int Last=Leaves*NumSheets;
        Reef::FReefMesh Shoal;
        for(V Corner:{V(-Edge,-Edge,-1000.),V(Edge,Edge,20000.),V(-Edge,Edge,-1000.)})
            Shoal.Vertex(Corner,V::UpVector,Reef::FPaint(0xffffff));
        Shoal.Tri(0,1,2);
        Shoal.Section(Mesh,Last,TEXT("Field"));
        Mesh->SetMeshSectionVisible(Last,false);
        Canvas=Mesh;

        TArray<UDirectionalLightComponent*> Lamps;
        Isle.GetComponents(Lamps);
        for(auto* Lamp:Lamps)
            if(const auto* Best=Sun.Get();!Best || Lamp->Intensity>Best->Intensity)Sun=Lamp;

        const auto& Panels=Isle.Architecture.Panels;
        for(int Id=0;Id<Panels.Num();++Id)
        {
            const FNightPanel& Panel=Panels[Id];
            auto* Model=Panel.Paving && Panel.Section!=INDEX_NONE?Panel.Model.Get():nullptr;
            const auto* Part=Model?Model->GetProcMeshSection(Panel.Section):nullptr;
            if(!Part || !Part->SectionLocalBox.IsValid)continue;
            Slabs.Add({FBox2D(XY(Part->SectionLocalBox.Min),XY(Part->SectionLocalBox.Max)),Id});
        }
    }

    bool Press(const UWorld& World,const ANightIsland& Isle,const FStep& Step)
    {
        if(!Canvas.IsValid())return false;
        const XY Spot(Step.At);
        const double Floor=ANightIsland::Height(Spot.X,Spot.Y);
        const bool Wet=Floor<Waterline,Wing=Step.Form==EForm::Wing;
        if(Floor<-110.)return false;
        const double Run=FMath::SmoothStep(150.,480.,Step.Speed);
        // From afar it is only a hint.
        const double Faint=1.-.6*FMath::SmoothStep(900.,2500.,Step.Range);

        FStance Pose;
        // A flier never touches down. Low and fast over water it leaves a wash.
        if(Wing){if(!Wet || Step.Speed<300. || Step.At.Z>120.)return false;}
        else if(!Stand(World,Step,Floor,Pose))return false;
        if(Wet)
        {
            Pose=FStance();
            Pose.Foot=V(Spot.X,Spot.Y,Skin);
            Pose.Ahead=V(Step.Heading.X,Step.Heading.Y,0.).GetSafeNormal(UE_SMALL_NUMBER,V::ForwardVector);
            Pose.Across=Pose.Up^Pose.Ahead;
            Pose.Scale=Step.Scale;
            FPrint* Rings=Begin(Step,Pose,1.5,6.);
            if(!Rings)return false;
            Rings->Water=true;
            Rings->Force=Faint*(Wing?.5:.6+.4*Run);
            Rings->Still[Stain]=Rings->Life;
            return true;
        }

        const FGround Ground(Spot,Floor,Pose.Up.Z);
        if(Ground.Share[Stone]>.6)return false;
        const FSole& Sole=Soles[int(Step.Form)];
        if(Paved(Isle,Pose.Foot+Pose.Lean(XY(.5*(Sole.Front-Sole.Back),0.)*Pose.Scale)))return false;
        // No extra seats. Fresh contacts can still displace old ones.
        const double Yield=Step.Deep?Ground.Share[Snow]+.74*Ground.Share[Sand]:0.;
        FPrint* Print=Begin(Step,Pose,Sole.Life+3.8*Yield,.5*(Sole.Front+Sole.Back)*Pose.Scale);
        if(!Print)return false;

        Print->Force=(.8+.2*Run)*(1.+.52*Yield);
        FRandomStream R(int32(Print->Serial*0x9e3779b1u));
        const auto* Lamp=Sun.Get();
        const XY Sunward=XY(Lamp?-Lamp->GetForwardVector():V(.637,-.516,.574)).GetSafeNormal();
        const FTake Take=Ground.Take();
        Engrave(*Print,Sole,Ground,Take,Sunward,Run,Faint,R);
        Heave(*Print,Sole,Ground,Take.Heap*Print->Force*Sole.Gauge*Pose.Scale,Sunward,R);
        if(Step.Own || Step.Range<800.)Scatter(*Print,Sole,Ground,Run,R);
        return true;
    }

    float Glide(UWorld& World,V At,V Along,V Up,float Strength)
    {
        auto* Mesh=Canvas.Get();
        if(!Mesh)return -1.f;
        const FGround Ground(XY(At),At.Z,Up.Z);
        if(!Wheels)Wheels=MakeUnique<FTyreTrails>(*Mesh);
        return Wheels->Glide(At,Along,Up,World.GetTimeSeconds(),Ground,Strength);
    }

    void Roll(UWorld& World,const ANightIsland& Isle,AActor& Car,bool Right,V At,V Axis,float Speed,bool Brake)
    {
        auto* Mesh=Canvas.Get();
        if(!Mesh)return;
        const double Floor=ANightIsland::Height(At.X,At.Y);
        if(Floor<3. || FMath::Abs(At.Z-Floor)>18.)return;
        FHitResult Hit;
        const FCollisionObjectQueryParams Fixed(ECC_WorldStatic);
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(NightTyreMark),false,&Car);
        At.Z=Floor;
        if(!World.LineTraceSingleByObjectType(Hit,At+V(0,0,30),At-V(0,0,17),Fixed,Query)
            || !Cast<UNightTile>(Hit.GetComponent()) || FMath::Abs(Hit.ImpactPoint.Z-Floor)>4.
            || Hit.ImpactNormal.Z<.62 || Paved(Isle,At))return;
        const FGround Ground(XY(At),Floor,Hit.ImpactNormal.Z);
        if(!Wheels)Wheels=MakeUnique<FTyreTrails>(*Mesh);
        const auto* PC=World.GetFirstPlayerController();
        const auto* Viewer=PC?Cast<ANightFighter>(PC->GetViewTarget()):nullptr;
        const bool Deep=Viewer && Viewer->Ride.Get()==&Car && FNightVideo::ForController(PC).Tracks;
        Wheels->Roll(Car,Right,At,Axis,Speed,World.GetTimeSeconds(),Ground,Brake,Deep);
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightTreadTrace")))
            UE_LOG(LogTemp,Display,TEXT("Night tyre %d %.1f %.1f %.1f %.1f %.2f %.2f %.2f %.2f"),int(Right),
                At.X,At.Y,At.Z,Speed,Ground.Share[Turf],Ground.Share[Sand],Ground.Share[Snow],Ground.Share[Stone]);
#endif
    }

    void Tick(const UWorld& World,double Seconds)
    {
        auto* Mesh=Canvas.Get();
        if(!Mesh || (!Live && !Wheels))return;
        const auto* PC=World.GetFirstPlayerController();
        if(const auto* Lens=PC?PC->PlayerCameraManager.Get():nullptr)Eye=Lens->GetCameraLocation();
        if(Wheels)Wheels->Tick(*Mesh,World.GetTimeSeconds(),Eye);
        if(!Live)return;
        for(FPrint& Print:Prints)
        {
            if(!Print.Serial)continue;
            Print.Age+=Seconds;
            if(Print.Age>=Print.Life)
            {
                Fold(Print);
                continue;
            }
            for(int K=0;K<NumSheets;++K)
            {
                if((K==Earth && !Print.Raised) || !Print.Due(K))continue;
                if(K==Earth)Mould(Print);
                else if(Print.Water)Spread(Print);
                else Dissolve(Print);
                Print.Drawn[K]=Print.Age;
                Pages[Print.Slot/Seats].Dirty[K]=true;
            }
        }
        Publish(*Mesh);
    }

private:
    TUniquePtr<FTyreTrails> Wheels;
    TWeakObjectPtr<ANightIsland> Home;
    TWeakObjectPtr<UProceduralMeshComponent> Canvas;
    TWeakObjectPtr<UDirectionalLightComponent> Sun;
    bool Barred=false;             // a material is missing, so leave every step to the caller
    TArray<FSlab> Slabs;
    FPage Pages[Leaves];
    FPrint Prints[Slots];
    uint32 Serials=0;
    int Next=0,Live=0;
    V Eye=V::ZeroVector;

    V* Points(const FPrint& Print,int Sheet)
    {
        return Pages[Print.Slot/Seats].Sheets[Sheet].P.GetData()+Print.Slot%Seats*(Sheet==Stain?StainPoints:EarthPoints);
    }
    C* Dyes(const FPrint& Print,int Sheet)
    {
        return Pages[Print.Slot/Seats].Sheets[Sheet].Colors.GetData()+Print.Slot%Seats*(Sheet==Stain?StainPoints:EarthPoints);
    }

    // Finds the sole a place on open terrain, or reports that there is none.
    static bool Stand(const UWorld& World,const FStep& Step,double Floor,FStance& Pose)
    {
        const FSole& Sole=Soles[int(Step.Form)];
        const double X=Step.At.X,Y=Step.At.Y;
        constexpr double Probe=9.;
        Pose.Foot=V(X,Y,Floor);
        Pose.Up=V(ANightIsland::Height(X-Probe,Y)-ANightIsland::Height(X+Probe,Y),
                  ANightIsland::Height(X,Y-Probe)-ANightIsland::Height(X,Y+Probe),2.*Probe).GetSafeNormal();
        if(Pose.Up.Z<.62)return false;
        // The caller may give the height of the body for a foot half a stride away.
        if(FMath::Abs(Step.At.Z-Floor)>14.+45.*XY(Pose.Up).Size()/Pose.Up.Z)return false;
        Pose.Ahead=(Step.Heading-Pose.Up*(Step.Heading|Pose.Up)).GetSafeNormal(UE_SMALL_NUMBER,V::ZeroVector);
        if(Pose.Ahead.IsNearlyZero())return false;
        Pose.Across=Pose.Up^Pose.Ahead;
        Pose.Cos=FMath::Cos(Sole.Splay);
        Pose.Sin=FMath::Sin(Sole.Splay);
        Pose.Hand=Step.Side<0?-1.:1.;
        Pose.Scale=Step.Scale;

        // Across a crease the flat pads would cut into the ridge. Raise them a
        // little over a soft one and leave a sharp one alone.
        double Bend=0.;
        for(XY End:{XY(Sole.Front,0.),XY(-Sole.Back,0.),XY(0.,Sole.Broad),XY(0.,-Sole.Broad)})
        {
            const V Arm=Pose.Lean(End*Pose.Scale);
            Bend=FMath::Max(Bend,FMath::Abs(ANightIsland::Height(X+Arm.X,Y+Arm.Y)-Floor-Arm.Z));
        }
        if(Bend>4.)return false;
        Pose.Lift=.6+.4*FMath::Min(Bend,3.);

        // The first solid thing below the body has to be the terrain, and nothing
        // may stand in the print or where its fragments go.
        const FCollisionObjectQueryParams Fixed(ECC_WorldStatic);
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(NightImprint),false);
        FHitResult Hit;
        if(!World.LineTraceSingleByObjectType(Hit,V(X,Y,FMath::Max(Step.At.Z,Floor)+30.),V(X,Y,Floor-15.),Fixed,Query)
           || !Cast<UNightTile>(Hit.GetComponent()) || FMath::Abs(Hit.ImpactPoint.Z-Floor)>4.)return false;
        const V Shin=Pose.Foot+Pose.Up*12.;
        const V Toe=Pose.Lean(XY(Sole.Front*Pose.Scale+4.,0.)),Heel=Pose.Lean(XY(-Sole.Back*Pose.Scale-12.,0.));
        const V Flank=Pose.Lean(XY(0.,Sole.Broad*Pose.Scale+5.));
        return !World.LineTraceSingleByObjectType(Hit,Shin+Heel,Shin+Toe,Fixed,Query)
            && !World.LineTraceSingleByObjectType(Hit,Shin-Flank,Shin+Flank,Fixed,Query);
    }

    bool Paved(const ANightIsland& Isle,V At) const
    {
        if(NightReach::Paved(XY(At))>.55f)return true;
        for(const FSlab& Slab:Slabs)
        {
            if(!Slab.Area.IsInside(XY(At)) || !Isle.Architecture.IsLive(Slab.Panel))continue;
            const FNightPanel& Panel=Isle.Architecture.Panels[Slab.Panel];
            auto* Model=Panel.Model.Get();
            const auto* Part=Model?Model->GetProcMeshSection(Panel.Section):nullptr;
            if(Part && Covers(Panel,*Part,V(At.X,At.Y,ANightIsland::Height(At.X,At.Y))))return true;
        }
        return false;
    }

    FPrint* Begin(const FStep& Step,const FStance& Pose,double Life,double Reach)
    {
        // Seats fill in order, so one walker keeps to one or two pages.
        int Slot=INDEX_NONE;
        for(int J=0;J<Slots && Slot<0;++J)
            if(!Prints[(Next+J)%Slots].Serial)Slot=(Next+J)%Slots;
        if(Slot<0)
        {
            // Full. The oldest goes, but nobody else displaces the player's own.
            for(int J=0;J<Slots;++J)
            {
                const FPrint& Old=Prints[J];
                if(Old.Own && !Step.Own)continue;
                if(Slot<0 || (Old.Own!=Prints[Slot].Own?!Old.Own:Old.Serial<Prints[Slot].Serial))Slot=J;
            }
            if(Slot<0)return nullptr;
            Fold(Prints[Slot]);
        }
        // Two prints on one spot would add up to a blotch. The older one hurries off.
        for(FPrint& Old:Prints)
        {
            if(!Old.Serial || Old.Leaving()>0.)continue;
            if(XY::DistSquared(XY(Old.Pose.Foot),XY(Pose.Foot))>FMath::Square(.5*(Old.Reach+Reach)))continue;
            Old.Last=.5;
            Old.Life=Old.Age+Old.Last;
        }
        FPrint& Print=Prints[Slot];
        Print=FPrint();
        Print.Serial=++Serials;
        Print.Slot=Slot;
        Print.Own=Step.Own;
        Print.Life=Life;
        Print.Last=FMath::Min(1.,.4*Life);
        Print.Reach=Reach;
        Print.Pose=Pose;
        if(!Step.Side)Print.Pose.Hand=(Print.Serial&1)?1.:-1.;
        for(C& Ink:Print.Ink)Ink=C::Black;
        Next=(Slot+1)%Slots;
        ++Live;
        return &Print;
    }

    void Fold(FPrint& Print)
    {
        V* Shade=Points(Print,Stain);
        V* Solid=Points(Print,Earth);
        for(int J=0;J<StainPoints;++J)Shade[J]=V::ZeroVector;
        for(int J=0;J<EarthPoints;++J)Solid[J]=V::ZeroVector;
        FPage& Page=Pages[Print.Slot/Seats];
        Page.Dirty[Stain]=true;
        Page.Dirty[Earth]|=Print.Raised;
        Print.Serial=0;
        --Live;
    }

    // Three lines around every pad: its floor, its wall and the lip where the shade
    // runs out. Only darker than the ground, so it reads as depth and not as paint.
    void Engrave(FPrint& Print,const FSole& Sole,const FGround& Ground,const FTake& Take,XY Sunward,double Run,double Faint,FRandomStream& R)
    {
        const FStance& Pose=Print.Pose;
        V* P=Points(Print,Stain);
        const double Film=.3*Ground.Damp*Faint,Ember=.22*Ground.Lumen*Faint;
        if(Film+Ember>.01)
        {
            // Wet ground shines until the water sinks back. The marsh glows where
            // it is touched, and only for a moment.
            const double Marsh=Ember/(Film+Ember);
            Print.Shine=FMath::Lerp(Dye(0xd8f1ee),Dye(0x5fe6d0),float(Marsh));
            Print.Glow=FMath::Lerp(1.5,.8,Marsh);
            Print.Still[Stain]=Print.Glow;
        }
        for(int K=0;K<PadCount;++K,P+=PadPoints)
        {
            const FPad& Pad=Sole.Pads[K];
            if(Pad.Depth<=0.)
            {
                for(int J=0;J<PadPoints;++J)P[J]=Pose.Foot;
                continue;
            }
            // At a run the weight is on the toes, which tear through to the soil.
            const double T=FMath::SmoothStep(-Sole.Back,Sole.Front,Pad.X);
            const bool Tread=K>=Sole.Body;
            const double Bite=Take.Dark*Print.Force*Faint*Pad.Depth*(1.+Run*FMath::Lerp(-.4,.15,T))*(Tread?Take.Tread:1.);
            const double Torn=.8*Run*Ground.Share[Turf]*FMath::SmoothStep(.4,.9,T)*(Tread || Sole.Body==PadCount?1.:0.);
            Print.Ink[K]=FMath::Lerp(Ground.Tone*Take.Ink,Ground.Soil,float(Torn));

            const double Soft=FMath::Min(Take.Soft,1.1*Pad.Half*Pose.Scale);
            const double First=R.FRandRange(0.,Round),Second=R.FRandRange(0.,Round);
            const FOutline Shape(Pad);
            FMark* Marks=Print.Marks+K*PadPoints;
            for(int J=0;J<Spokes;++J)
            {
                const XY Edge=Shape.Edge[J]*Pose.Scale,Core=Shape.Core[J]*Pose.Scale,Out=Shape.Out[J];
                P[J]=Pose.Rest((Core+Edge)*.5,Pose.Lift);
                P[Spokes+J]=Pose.Rest(Edge-Out*(.35*Soft),Pose.Lift);
                P[2*Spokes+J]=Pose.Rest(Edge+Out*(.65*Soft),Pose.Lift);
                // The wall on the sun's side is the one in shadow. Its opposite is
                // lit, and that is where standing water catches the sky.
                const double Facing=XY(Pose.Lean(Out))|Sunward,A=Round*J/Spokes;
                const double Grain=FMath::Clamp(.5+.33*FMath::Sin(A+First)+.27*FMath::Sin(2.*A+Second),0.,1.);
                Marks[J]=FMark{float(Bite*(.62-.2*Take.Tread)),float(.35*Ember),float(.25*Grain)};
                Marks[Spokes+J]=FMark{float(Bite*(.86+.34*Facing)),
                    float(Ember+Film*FMath::SmoothStep(.1,.9,-Facing)),float(Grain)};
            }
        }
    }

    // Up to three low banks where the ground gives way. The tallest is on the far
    // side from the sun, with its inner slope in the light.
    void Heave(FPrint& Print,const FSole& Sole,const FGround& Ground,double Rise,XY Sunward,FRandomStream& R)
    {
        static constexpr double Offset[HeapCount]={0.,2.2,-2.},Span[HeapCount]={1.9,1.2,1.},Share[HeapCount]={1.,.7,.55};
        const FStance& Pose=Print.Pose;
        const bool Whole=Sole.Sweep>=Round;
        const XY Shade=-Pose.Local(Sunward);
        const double Lead=Whole?FMath::Atan2(Shade.Y,Shade.X):Sole.Facing;
        // Fresh sand is warmer than the crust of the dune, and turned snow whiter.
        const float White=.5f*float(Ground.Share[Snow]+Ground.Share[Salt]);
        const C Foot=Ground.Tone*.94f;
        const C Crest=FMath::Lerp(Ground.Tone*C(1.11f,1.05f,.96f),C(.92f,.97f,1.f),White);
        for(int K=0;K<HeapCount;++K)
        {
            FHeap& Heap=Print.Heaps[K];
            const double High=Rise*Share[K];
            if(High<.3)continue;
            Heap.High=High;
            Print.Raised=true;
            const double Mid=Lead+(Whole?Offset[K]:.16*Sole.Sweep*Offset[K]);
            const double Arc=Whole?Span[K]:.24*Sole.Sweep*Span[K];
            C* Tints=Dyes(Print,Earth)+K*HeapPoints;
            for(int J=0;J<Stations;++J)
            {
                // A mirrored foot runs the other way around, which keeps every
                // triangle facing up.
                const double U=double(J)/(Stations-1),A=Mid+Pose.Hand*Arc*(U-.5);
                const XY Edge=Around(Sole.Rim,A)*Pose.Scale;
                const XY Along=Around(Sole.Rim,A+.04)-Around(Sole.Rim,A-.04);
                const XY Out=XY(Along.Y,-Along.X).GetSafeNormal();
                const double Bulge=FMath::Pow(FMath::Max(0.,FMath::Sin(UE_DOUBLE_PI*U)),.7)*R.FRandRange(.78,1.12);
                const double Girth=(.5+.62*High)*(.45+.55*Bulge);
                Heap.Lay[3*J]=Pose.Rest(Edge+Out*(.1+2.1*Girth),0.);
                Heap.Lay[3*J+1]=Pose.Rest(Edge+Out*(.1+Girth),0.);
                Heap.Lay[3*J+2]=Pose.Rest(Edge+Out*.1,0.);
                // Just under the surface at both ends, so a bank runs out to a point.
                Heap.Swell[J]=High*Bulge-.15;
                Heap.Slope[J]=Pose.Lean(Out)*(.8*High*Bulge/Girth);
                Tints[3*J]=Tints[3*J+2]=Foot;
                Tints[3*J+1]=FMath::Lerp(Foot,Crest,float(FMath::Min(1.,Bulge)));
            }
        }
    }

    // Blades pressed flat, crust that tips, crumbs and fallen petals that skid.
    void Scatter(FPrint& Print,const FSole& Sole,const FGround& Ground,double Run,FRandomStream& R)
    {
        enum class EBit:uint8{Blade,Crumb,Plate,Scrap};
        const FStance& Pose=Print.Pose;
        const XY Middle(Sole.Rim.X,Sole.Rim.Y);
        const double Grow=(.6+.4*Sole.Gauge)*FMath::Sqrt(Pose.Scale);
        const int Count=FMath::Min(BitCount,FMath::RoundToInt32(Sole.Loose*(.6+.4*Run)));
        for(int K=0;K<Count;++K)
        {
            // Each draws its own ground, so a border is a mixture and not a line.
            int Stuff=0;
            for(double Pick=R.FRand();Stuff<NumStuff-1 && Pick>=Ground.Share[Stuff];++Stuff)Pick-=Ground.Share[Stuff];
            if(R.FRand()>=Takes[Stuff].Loose)continue;
            EBit Kind=Stuff==Salt?EBit::Plate:EBit::Crumb;
            if(Stuff==Turf || Stuff==Path)
            {
                const double Luck=R.FRand();
                if(Luck<.28*(Ground.Litter+Ground.Petals))Kind=EBit::Scrap;
                else if(Stuff==Turf && Luck<1.-.3*Run)Kind=EBit::Blade;
            }

            const double Angle=Sole.Facing+Sole.Sweep*((K+.5+R.FRandRange(-.35,.35))/Count-.5);
            const XY Edge=Around(Sole.Rim,Angle);
            const V Away=Pose.Lean((Edge-Middle).GetSafeNormal());
            FBit& Bit=Print.Bits[K];
            Bit.Grain=R.FRand();
            Bit.Rooted=Kind==EBit::Blade || Kind==EBit::Plate;
            C Root=Ground.Tone,Tip=Ground.Tone;
            V Comb=Away;
            switch(Kind)
            {
            case EBit::Blade:
                Bit.At=Pose.Rest(Edge*(Pose.Scale*R.FRandRange(.62,1.)),-.1);
                Comb=Away+Pose.Ahead*R.FRandRange(-.7,.5);
                Bit.Long=R.FRandRange(5.2,8.6)*Grow;
                Bit.Wide=Bit.Long*R.FRandRange(.16,.22);
                Bit.Thick=.3;
                Bit.Low=R.FRandRange(.1,.24);
                Bit.High=R.FRandRange(.85,1.15);
                // They spring back in the order the foot left them, heel first.
                Bit.Wait=Print.Life*(.32+.27*FMath::SmoothStep(-Sole.Back,Sole.Front,Edge.X))+.2*R.FRand();
                Root=Ground.Tone*.66f;
                Tip=Ground.Tone*R.FRandRange(1.15f,1.45f);
                break;
            case EBit::Plate:
                Bit.At=Pose.Rest(Edge*(Pose.Scale*R.FRandRange(1.05,1.2)),-.15);
                Comb=Pose.Ahead*R.FRandRange(-.4,.4)-Away;
                Bit.Long=R.FRandRange(2.2,4.)*Grow;
                Bit.Wide=Bit.Long*R.FRandRange(.8,1.1);
                Bit.Thick=.12;
                Bit.Low=R.FRandRange(.14,.36);
                Bit.High=.3*Bit.Low;
                Bit.Wait=Print.Life*R.FRandRange(.42,.6);
                Root=Ground.Tone*.9f;
                Tip=FMath::Lerp(Ground.Tone,C(.9f,.97f,1.f),.6f);
                break;
            case EBit::Scrap:
            {
                const bool Petal=R.FRand()*(Ground.Litter+Ground.Petals)<Ground.Petals;
                const float Mix=R.FRand();
                Bit.Long=R.FRandRange(3.,4.6)*Grow;
                Bit.Wide=Bit.Long*R.FRandRange(.58,.75);
                Bit.Thick=.4;
                Bit.Low=R.FRandRange(.05,.25);
                Bit.Hop=R.FRandRange(3.,5.)+3.*Run;
                Bit.Air=R.FRandRange(.42,.7);
                Root=Petal?Dye(0xff92bc):FMath::Lerp(Dye(0x9c2a3c),Dye(0xc32a35),Mix);
                Tip=Petal?FMath::Lerp(Dye(0xffc6d8),Dye(0xffe6ec),Mix):FMath::Lerp(Dye(0xf4603a),Dye(0xf8bd5a),Mix);
                break;
            }
            case EBit::Crumb:
            {
                C Body=Ground.Tone;
                if(Stuff==Turf)Body=FMath::Lerp(Ground.Soil,Ground.Tone,.1f);
                else if(Stuff==Path)Body=FMath::Lerp(Ground.Soil,Ground.Tone,.45f);
                else if(Stuff==Snow)Body=FMath::Lerp(Ground.Tone,C(.92f,.97f,1.f),.6f);
                else if(Stuff==Stone)Body=Ground.Tone*.8f;
                Bit.Long=R.FRandRange(1.1,2.5)*(.35+.65*Sole.Gauge)*FMath::Sqrt(Pose.Scale);
                Bit.Wide=Bit.Long*R.FRandRange(.7,1.);
                Bit.Thick=Bit.Long*R.FRandRange(.35,.55);
                Bit.Low=R.FRandRange(0.,.25);
                Bit.Hop=R.FRandRange(.6,1.8)+Run*R.FRandRange(.5,3.5);
                Bit.Air=2.*FMath::Sqrt(2.*Bit.Hop/980.);
                Root=Body*R.FRandRange(.72f,.9f);
                Tip=Body*R.FRandRange(1.05f,1.25f);
                break;
            }
            }
            if(Bit.Rooted)
            {
                Bit.Yaw=FMath::Atan2(Comb.Y,Comb.X);
                Print.Wake[Earth]=FMath::Min(Print.Wake[Earth],Bit.Wait);
            }
            else
            {
                // It starts under the sole and is thrown back, further at a run.
                Bit.At=Pose.Rest(Edge*(Pose.Scale*R.FRandRange(.55,.95)),0.);
                Bit.Slide=XY(Away*R.FRandRange(1.,4.)-Pose.Ahead*((1.5+10.*Run)*R.FRandRange(.35,1.)))*Grow;
                Bit.Yaw=R.FRandRange(0.,Round);
                Bit.Spin=R.FRandRange(-5.,5.);
                Print.Still[Earth]=.8;
            }
            Print.Raised=true;
            C* Tints=Dyes(Print,Earth)+HeapCount*HeapPoints+K*BitPoints;
            Tints[0]=Root;
            Tints[1]=Tints[2]=FMath::Lerp(Root,Tip,.5f);
            Tints[3]=Tip;
            Tints[4]=FMath::Lerp(Root,Tip,.7f);
        }
    }

    // The floor clears first and the wall breaks up, so arcs are the last to go.
    void Dissolve(const FPrint& Print)
    {
        C* Tints=Dyes(Print,Stain);
        const float In=float(FMath::SmoothStep(0.,.07,Print.Age)),Gone=float(Print.Leaving());
        const float Spent=float(Print.Age/Print.Glow);
        for(int J=0;J<StainPoints;++J)
        {
            const FMark& Mark=Print.Marks[J];
            const C& Ink=Print.Ink[J/PadPoints];
            const float A=Mark.Dark*In*(1.f-FMath::SmoothStep(.5f*Mark.Grain,.5f+.5f*Mark.Grain,Gone));
            const float B=Mark.Gleam*In*(1.f-FMath::SmoothStep(.1f+.35f*Mark.Grain,.5f+.5f*Mark.Grain,Spent));
            const float Both=A+B;
            Tints[J]=Both>.0005f?(Ink*A+Print.Shine*B)*(1.f/Both):Ink;
            Tints[J].A=Both;
        }
    }

    // Broken rings that open around a leg in the shallows, most of them ahead.
    void Spread(const FPrint& Print)
    {
        struct FRing{double Angle,Span,Wait,Reach,Bright;};
        static constexpr FRing Ripples[PadCount]={{0.,2.1,0.,1.,1.},{.25,1.5,.16,.72,.75},{2.35,1.5,.05,.85,.6},
            {-2.2,1.7,.1,.8,.55},{-.5,1.,.3,.5,.5}};
        const FStance& Pose=Print.Pose;
        V* P=Points(Print,Stain);
        C* Tints=Dyes(Print,Stain);
        const C Foam=Dye(0xe6fbf4,0.f);
        const double Calm=1.-Print.Leaving();
        const auto Afloat=[&Pose](XY Flat)
        {
            const V Arm=Pose.Lean(Flat);
            return V(Pose.Foot.X+Arm.X,Pose.Foot.Y+Arm.Y,Skin);
        };
        for(int K=0;K<PadCount;++K,P+=PadPoints,Tints+=PadPoints)
        {
            const FRing& Ring=Ripples[K];
            const double U=FMath::Clamp((Print.Age-Ring.Wait)/1.15,0.,1.);
            const double Radius=(8.+Ring.Reach*(36.*U-10.*U*U))*Pose.Scale,Girth=1.4+3.2*U;
            const double Bright=.34*Print.Force*Calm*Ring.Bright*FMath::Pow(1.-U,1.5)*FMath::SmoothStep(0.,.12,U);
            const FOutline Shape(FPad{0.,0.,Radius,0.,Girth,Ring.Angle,Ring.Span,0.,1.,true});
            for(int J=0;J<Spokes;++J)
            {
                P[J]=Afloat((Shape.Core[J]+Shape.Edge[J])*.5);
                P[Spokes+J]=Afloat(Shape.Edge[J]-Shape.Out[J]*(.3*Girth));
                P[2*Spokes+J]=Afloat(Shape.Edge[J]+Shape.Out[J]*(.6*Girth));
                // Both sides of the arc share one ripple of light, gone at the tips.
                const int Pair=FMath::Min(J,Spokes-J);
                const double Glint=(.7+.3*FMath::Sin(1.3*Pair+1.7*K+.9*(Print.Serial%16)))*(Pair%(Spokes/2)?1.:.2);
                Tints[J]=Tints[Spokes+J]=Tints[2*Spokes+J]=Foam;
                Tints[J].A=float(Bright*Glint);
                Tints[Spokes+J].A=float(.6*Bright*Glint);
            }
        }
    }

    void Mould(const FPrint& Print)
    {
        const FStance& Pose=Print.Pose;
        const double Age=Print.Age;
        V* P=Points(Print,Earth);
        V* N=Pages[Print.Slot/Seats].Sheets[Earth].N.GetData()+Print.Slot%Seats*EarthPoints;
        // The feet of a bank stay buried. At the end the crest sinks to join them.
        const V Root(0.,0.,-.5);
        const double Risen=FMath::SmoothStep(0.,.09,Age)*(1.-FMath::SmoothStep(.1,1.,Print.Leaving()));
        for(const FHeap& Heap:Print.Heaps)
        {
            for(int J=0;J<Stations && Heap.High>0.;++J)
            {
                P[3*J]=Heap.Lay[3*J]+Root;
                P[3*J+1]=Heap.Lay[3*J+1]+Root*(1.-Risen)+V(0.,0.,Heap.Swell[J]*Risen);
                P[3*J+2]=Heap.Lay[3*J+2]+Root;
                N[3*J]=(Pose.Up+Heap.Slope[J]*Risen).GetSafeNormal();
                N[3*J+1]=Pose.Up;
                N[3*J+2]=(Pose.Up-Heap.Slope[J]*Risen).GetSafeNormal();
            }
            P+=HeapPoints;
            N+=HeapPoints;
        }
        for(const FBit& Bit:Print.Bits)
        {
            const double End=Print.Life-.5*Print.Last*Bit.Grain;
            const double Size=FMath::SmoothStep(0.,.04,Age)*(1.-FMath::SmoothStep(End-.35,End,Age));
            if(Bit.Long>0.)
            {
                V At=Bit.At;
                double Tilt=Bit.Low,Yaw=Bit.Yaw;
                if(Bit.Rooted)
                {
                    const double Since=FMath::Max(0.,Age-Bit.Wait);
                    Tilt=Bit.High+(Bit.Low-Bit.High)*FMath::Exp(-8.*Since)*FMath::Cos(15.*Since);
                }
                else
                {
                    const double Slid=1.-FMath::Exp(-7.*Age),U=FMath::Min(1.,Age/Bit.Air);
                    At.X+=Bit.Slide.X*Slid;
                    At.Y+=Bit.Slide.Y*Slid;
                    At.Z=ANightIsland::Height(At.X,At.Y)+.1+4.*Bit.Hop*U*(1.-U);
                    Yaw+=Bit.Spin*Slid;
                    Tilt+=.8*FMath::Sin(UE_DOUBLE_PI*U);
                }
                const V Level(FMath::Cos(Yaw),FMath::Sin(Yaw),0.);
                const V Flat=(Level-Pose.Up*(Level|Pose.Up)).GetSafeNormal();
                const V Axis=Flat*FMath::Cos(Tilt)+Pose.Up*FMath::Sin(Tilt);
                V Face=Pose.Up*FMath::Cos(Tilt)-Flat*FMath::Sin(Tilt);
                // Both sides are drawn and the far one is lit from behind, so the
                // near one is always the front.
                if(((Eye-At)|Face)<0.)Face=-Face;
                const V Side=Face^Axis;
                const V Long=Axis*(Bit.Long*Size),Broad=Side*(.5*Bit.Wide*Size);
                P[0]=At;
                P[1]=At+Long*.46-Broad;
                P[2]=At+Long*.46+Broad;
                P[3]=At+Long;
                P[4]=At+Long*.44+Face*(Bit.Thick*Size);
                // Mostly the light of the ground it lies on, with a little of its own.
                const V Lit=Face+Pose.Up*1.1;
                const double Crisp=Bit.Rooted?.35:.8;
                N[0]=(Lit-Axis*Crisp).GetSafeNormal();
                N[1]=(Lit-Side*Crisp).GetSafeNormal();
                N[2]=(Lit+Side*Crisp).GetSafeNormal();
                N[3]=(Lit+Axis*Crisp).GetSafeNormal();
                N[4]=Lit.GetSafeNormal();
            }
            P+=BitPoints;
            N+=BitPoints;
        }
    }

    void Publish(UProceduralMeshComponent& Mesh)
    {
        bool Busy[Leaves][NumSheets]={};
        for(const FPrint& Print:Prints)
        {
            if(!Print.Serial)continue;
            Busy[Print.Slot/Seats][Stain]=true;
            Busy[Print.Slot/Seats][Earth]|=Print.Raised;
        }
        for(int J=0;J<Leaves;++J)for(int K=0;K<NumSheets;++K)
        {
            FPage& Page=Pages[J];
            const int Section=J*NumSheets+K;
            const bool Seen=Busy[J][K];
            if(Seen && Page.Dirty[K])
            {
                const auto& Sheet=Page.Sheets[K];
                Mesh.UpdateMeshSection_LinearColor(Section,Sheet.P,Sheet.N,Sheet.UV,Sheet.Colors,{},false);
                Page.Dirty[K]=false;
            }
            if(Page.Shown[K]==Seen)continue;
            Page.Shown[K]=Seen;
            Mesh.SetMeshSectionVisible(Section,Seen);
        }
    }
};
}

const TCHAR* FFooting::Name(int Index)
{
    static const TCHAR* Names[]={TEXT("Soil"),TEXT("Frost"),TEXT("Leaf"),TEXT("Sand"),
        TEXT("Salt"),TEXT("Bog"),TEXT("Deck"),TEXT("Tile")};
    static_assert(UE_ARRAY_COUNT(Names)==FFooting::Count);
    return Names[Index];
}

FFooting Underfoot(const FVector& Point,const FHitResult& Support)
{
    FFooting Result;
    if(const auto* Land=Cast<ANightIsland>(Support.GetActor()))
    {
        const int Id=Land->Breakable(Support);
        if(Land->Architecture.IsLive(Id))
        {
            const auto& Panel=Land->Architecture.Panels[Id];
            const bool Stone=Panel.Type==ENightPart::Masonry || Panel.Type==ENightPart::Roof ||
                Panel.Type==ENightPart::Glass || Panel.Paving;
            Result.Weight[Stone?FFooting::Tile:FFooting::Deck]=1.f;
            return Result;
        }
    }
    const double Floor=ANightIsland::Height(Point.X,Point.Y);
    // An unbreakable pier or bridge is still hard ground.
    if(Point.Z>Floor+32.)
    {
        Result.Weight[FFooting::Deck]=1.f;
        return Result;
    }
    const ImprintArt::FGround Ground(FVector2D(Point),Floor,Support.bBlockingHit?Support.ImpactNormal.Z:1.);
    const double Lawn=Ground.Share[ImprintArt::Turf];
    const double Leaves=FMath::Min(Lawn,.89*Ground.Litter+.61*Ground.Petals);
    const double Mud=FMath::Min(Lawn-Leaves,.83*Ground.Lumen);
    const double Wet=FMath::Max(.0,1.-FMath::SmoothStep(2.,96.,Floor));
    const double Dry=1.-Wet;
    Result.Weight[FFooting::Soil]=float(Dry*(Lawn-Leaves-Mud+Ground.Share[ImprintArt::Path]));
    Result.Weight[FFooting::Frost]=float(Dry*Ground.Share[ImprintArt::Snow]);
    Result.Weight[FFooting::Leaf]=float(Dry*Leaves);
    Result.Weight[FFooting::Sand]=float(Dry*Ground.Share[ImprintArt::Sand]);
    Result.Weight[FFooting::Salt]=float(Dry*Ground.Share[ImprintArt::Salt]);
    Result.Weight[FFooting::Bog]=float(Wet+Dry*Mud);
    Result.Weight[FFooting::Tile]=float(Dry*Ground.Share[ImprintArt::Stone]);
    return Result;
}

struct FImprints::FState:ImprintArt::FTracks{};

FImprints::FImprints()=default;
FImprints::~FImprints()=default;

bool FImprints::Press(UWorld* World,const AActor& Source,FVector Point,FVector Heading,float Speed,const FString& Kind,int Side,float Scale)
{
    if(!FApp::CanEverRender() || !IsValid(World) || !World->IsGameWorld() || World->GetNetMode()==NM_DedicatedServer)return false;
    ImprintArt::FStep Step;
    Step.Form=ImprintArt::FormOf(Kind);
    if(Step.Form==ImprintArt::EForm::None || Point.ContainsNaN() || Heading.ContainsNaN()
       || !FMath::IsFinite(Speed) || !FMath::IsFinite(Scale))return false;

    const auto* Game=World->GetGameState<ANightState>();
    ANightIsland* Isle=Game?Game->Island.Get():nullptr;
    const auto* PC=World->GetFirstPlayerController();
    const auto* Lens=PC?PC->PlayerCameraManager.Get():nullptr;
    if(!IsValid(Isle) || !Isle->Open || !Isle->Ready() || !Lens)return false;

    // Anyone but the player in view has to be close and in front of the camera.
    const FVector Away=Point-Lens->GetCameraLocation();
    const AActor* Hero=PC->GetViewTarget();
    Step.Own=Hero==&Source;
    Step.Deep=Step.Own && FNightVideo::ForController(PC).Tracks;
    Step.Range=Away.Size();
    if(Step.Range>(Step.Own?2500.:1250.))return false;
    if(!Step.Own && (Away|Lens->GetCameraRotation().Vector())<-150.)return false;

    Step.At=Point;
    Step.Heading=Heading;
    Step.Speed=FMath::Max(0.f,Speed);
    Step.Scale=FMath::Clamp(double(Scale),.5,1.6);
    Step.Side=Side;
    if(State && !State->Belongs(Isle))State.Reset();
    if(!State)
    {
        State=MakeUnique<FState>();
        State->Settle(*Isle);
    }
    return State->Press(*World,*Isle,Step);
}

float FImprints::Glide(AActor& Rider,FVector At,FVector Along,FVector Up,float Strength)
{
    auto* World=Rider.GetWorld();
    if(!FApp::CanEverRender() || !IsValid(World) || World->GetNetMode()==NM_DedicatedServer || At.Z<0.)return -1.f;
    const auto* PC=World->GetFirstPlayerController();
    const auto* Lens=PC?PC->PlayerCameraManager.Get():nullptr;
    if(!Lens)return -1.f;
    const FVector Delta=At-Lens->GetCameraLocation();
    if(PC->GetViewTarget()!=&Rider && (Delta.SizeSquared()>FMath::Square(1950.) ||
        (Delta|Lens->GetCameraRotation().Vector())< -150.))return -1.f;
    const auto* Game=World->GetGameState<ANightState>();
    auto* Isle=Game?Game->Island.Get():nullptr;
    if(!IsValid(Isle) || !Isle->Open || !Isle->Ready())return -1.f;
    if(State && !State->Belongs(Isle))State.Reset();
    if(!State)
    {
        State=MakeUnique<FState>();
        State->Settle(*Isle);
    }
    return State->Glide(*World,At,Along,Up,Strength);
}

void FImprints::Roll(AActor& Car,bool Right,FVector Point,FVector Axis,float Speed,bool Braking)
{
    auto* World=Car.GetWorld();
    if(!FApp::CanEverRender() || !IsValid(World) || World->GetNetMode()==NM_DedicatedServer)return;
    const auto* Game=World->GetGameState<ANightState>();
    auto* Isle=Game?Game->Island.Get():nullptr;
    if(!IsValid(Isle) || !Isle->Open || !Isle->Ready())return;
    if(State && !State->Belongs(Isle))State.Reset();
    if(!State)
    {
        State=MakeUnique<FState>();
        State->Settle(*Isle);
    }
    State->Roll(*World,*Isle,Car,Right,Point,Axis,Speed,Braking);
}

void FImprints::Tick(UWorld* World,float Seconds)
{
    if(State && IsValid(World) && Seconds>0.f)State->Tick(*World,Seconds);
}

void FImprints::Clear()
{
    State.Reset();
}
}
