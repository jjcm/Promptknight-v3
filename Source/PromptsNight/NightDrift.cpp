#include "NightDrift.h"
#include "NightFighter.h"
#include "NightVideo.h"
#include "Performer.h"
#include "GameFramework/PlayerController.h"
#include "NightAtlas.h"
#include "NightBrooks.h"
#include "NightEcology.h"
#include "NightWind.h"
#include "NightRules.h"
#include "Engine/World.h"
#include "NightIsland.h"
#include "ReefGeometry.h"
#include "Components/DirectionalLightComponent.h"
#include "GameFramework/Actor.h"
#include "Misc/App.h"

namespace ShoalAir
{
namespace DriftArt
{
using V=FVector;
using XY=FVector2D;
using C=FLinearColor;
using Reef::Dye;

// A flight is a pure function of the clock and the square of ground it belongs
// to. There is nothing to integrate and nothing to clean up. A hitch or a turn
// of the head cannot bend a path, and players on a shared clock see the same
// leaf go by.
constexpr double Round=UE_DOUBLE_TWO_PI;
constexpr double Patch=180.;       // side of a square, which holds one flight at a time
constexpr int Ring=30;             // squares across the field that follows the camera
constexpr double Far=2000.;        // everything has faded out by here
constexpr double Stray=500.;       // the most a flight ever leaves its square by
constexpr double Wisp=380.;        // sets the length of a ribbon of dust
constexpr double Pixel=1./1085.;   // of a 1080p picture, in cm for each cm of distance
static_assert((Ring/2-1)*Patch>=Far+Stray,"Squares must join the field out of sight");

// Cut-paper shapes in units of their half length: the heart first, then twelve
// points counter-clockwise around it. None is symmetrical. The last number runs
// from the deep dye of a kind to its pale one.
constexpr int Rim=12,Corners=Rim+1;
struct FDot
{
    double X,Y,Z,Tone;
};
enum class EForm:uint8{Petal,Leaf,Maple,Key,Plume,Star,Spore,Flake};
constexpr FDot Cuts[][Corners]={
    // Petal. Cupped, notched at the tip, deepest where it left the flower.
    {{.12,.02,-.10,.40},{.80,.03,.20,.85},{1.,.26,.30,1.},{.78,.55,.30,1.},{.38,.68,.22,.90},
     {-.08,.58,.12,.70},{-.55,.33,.04,.35},{-1.,.04,.10,0.},{-.60,-.26,.02,.30},{-.12,-.54,.16,.65},
     {.36,-.70,.34,.90},{.76,-.60,.42,1.},{.96,-.28,.34,1.}},
    // Leaf. A pale rib between dark sides, curling up towards the point.
    {{0.,.02,-.08,.90},{1.,.06,.42,.50},{.72,.20,.26,.35},{.38,.31,.16,.20},{0.,.36,.12,.10},
     {-.38,.30,.12,.05},{-.74,.16,.10,.25},{-1.,-.02,.16,.75},{-.70,-.13,.06,.30},{-.34,-.25,.08,.15},
     {.04,-.29,.12,.20},{.42,-.23,.20,.30},{.76,-.10,.30,.45}},
    // Maple. Five lobes and a stalk, golden at the heart and red at the tips.
    {{0.,0.,-.07,.95},{1.,0.,.30,.10},{.374,.191,.03,.60},{.566,.725,.20,.15},{.038,.358,.02,.65},
     {-.289,.593,.26,0.},{-.218,.101,0.,.75},{-.78,-.03,.16,.90},{-.218,-.101,0.,.75},{-.225,-.556,.18,.10},
     {.051,-.366,.03,.60},{.517,-.712,.32,.20},{.386,-.189,.04,.65}},
    // Key. One maple wing. The seed lies on the origin because it spins there.
    {{.60,.05,.10,.80},{1.62,.10,.26,1.},{1.48,.30,.20,1.},{1.14,.40,.12,.95},{.76,.34,.07,.85},
     {.38,.20,.04,.55},{.10,.16,.05,.10},{-.18,.04,.04,0.},{-.16,-.14,.04,0.},{.12,-.17,.07,.05},
     {.52,-.10,.12,.45},{.98,-.10,.20,.70},{1.40,-.04,.25,.85}},
    // Plume. Three barbs over a hanging seed, like a shuttlecock.
    {{0.,0.,-.85,0.},{.587,-.125,.12,.85},{.985,.174,.30,1.},{.509,.318,.10,.90},{.034,.094,-.25,.45},
     {-.152,.468,.14,.85},{-.527,.628,.34,1.},{-.434,.231,.10,.90},{-.098,-.017,-.25,.45},{-.361,-.401,.10,.85},
     {-.308,-.846,.26,1.},{.019,-.540,.14,.90},{.064,-.077,-.25,.45}},
    // Star. Six uneven arms with blue folds between them.
    {{0.,0.,.10,.90},{1.,0.,0.,1.},{.312,.180,-.09,.10},{.404,.759,.06,1.},{-.006,.330,-.09,.10},
     {-.470,.848,0.,1.},{-.320,.185,-.09,.10},{-.820,-.014,-.05,1.},{-.291,-.175,-.09,.10},{-.530,-.848,.04,1.},
     {0.,-.380,-.09,.10},{.464,-.771,0.,1.},{.303,-.175,-.09,.10}},
    // Spore. Long and short arms around a bright heart.
    {{0.,0.,.14,1.},{.998,.070,.22,.20},{.207,.140,0.,.80},{.228,.467,-.10,.25},{-.013,.250,0.,.80},
     {-.474,.789,.16,.15},{-.221,.117,0.,.80},{-.479,-.025,-.14,.25},{-.210,-.136,0.,.80},{-.436,-.855,.20,.15},
     {.004,-.250,0.,.80},{.281,-.507,-.08,.25},{.219,-.121,0.,.80}},
    // Flake. A thin plate of salt with an uneven outline.
    {{0.,0.,.05,.70},{1.,.10,.06,1.},{.74,.40,-.02,.60},{.45,.72,.05,.90},{-.02,.71,-.04,.30},
     {-.50,.66,.04,.60},{-.74,.36,-.03,.10},{-.95,.05,.05,.40},{-.70,-.30,-.03,0.},{-.42,-.62,.06,.35},
     {.05,-.68,-.03,.20},{.50,-.70,.04,.70},{.77,-.31,-.02,.90}}};
static_assert(UE_ARRAY_COUNT(Cuts)==int(EForm::Flake)+1);

struct FModel
{
    V P[Corners],N[Corners];
    float Tone[Corners];
};
static const FModel& Model(EForm Form)
{
    static const TArray<FModel> Models=[]
    {
        TArray<FModel> All;
        for(const auto& Cut:Cuts)
        {
            auto& M=All.AddDefaulted_GetRef();
            for(int J=0;J<Corners;++J)
            {
                M.P[J]=V(Cut[J].X,Cut[J].Y,Cut[J].Z);
                M.N[J]=V::ZeroVector;
                M.Tone[J]=float(Cut[J].Tone);
            }
            for(int J=1;J<=Rim;++J)
            {
                const int Next=1+J%Rim;
                const V Facet=(M.P[J]-M.P[0])^(M.P[Next]-M.P[0]);
                M.N[0]+=Facet;
                M.N[J]+=Facet;
                M.N[Next]+=Facet;
            }
            for(V& Normal:M.N)Normal=Normal.GetSafeNormal(UE_SMALL_NUMBER,V::UpVector);
        }
        return All;
    }();
    return Models[int(Form)];
}

enum class EWay:uint8
{
    Breeze,      // rocked by a gust, off the ground or out of a tree
    Key,         // a winged seed, spinning down
    Sail,        // upright under its own plume
    Skip,        // hops and rolls along the ground
    Rise,        // lighter than air
    Veil         // loose dust, drawn as a ribbon
};
struct FKind
{
    EForm Form;
    EWay Way;
    uint32 Deep[2],Pale[2];           // each fleck settles between the two dyes of a pair
    double Small,Large,Wide,Curl;     // half length in cm, then stretch across and up
    double Reach,Low,High;            // ground covered, and the range of its highest point
    double Swing,Beats;               // half the width of its cradle, and swings per flight
    int Turns;                        // whole rolls, so it lies flat again at the end
    double Drop,Share,Seen;           // odds of starting overhead, part of a cycle in the air, range
    double Rough,Through,Glint;       // finish, sun let through (the opacity of dust), sun thrown back
};
enum EKind:uint8
{
    TeaLeaf,TeaPetal,Snow,Spindrift,Blossom,Bamboo,Maple,Samara,Sand,Husk,Floss,Chaff,Flake,Spore,Honey,NumKinds
};
// Dyes follow the plants, dunes and ground each kind belongs to.
static const FKind Kinds[]={
    {EForm::Leaf,EWay::Breeze,{0x1d6a50,0x3aa66c},{0x8fcb66,0xcbea76},
        4.2,5.8,1.15,1.2, 620.,45.,125., 26.,3.,1, 0.,1.,Far, .42,.9,.2},
    {EForm::Petal,EWay::Breeze,{0xf0dd92,0xf3d58f},{0xfff6dc,0xfffdf2},
        3.1,4.1,.92,1.1, 640.,45.,130., 28.,3.2,1, .3,1.,Far, .46,1.,0.},
    {EForm::Star,EWay::Breeze,{0xa9c6f0,0xc3d8fa},{0xf3f9ff,0xffffff},
        2.1,3.4,1.,1., 520.,0.,0., 13.,2.6,2, 1.,1.,1700., .34,.5,.5},
    {EForm::Star,EWay::Veil,{0xd5e4ff,0xd5e4ff},{0xe8f0ff,0xf4f8ff},
        18.,30.,1.,1., 440.,18.,46., 24.,0.,0, 0.,.6,Far, 0.,.11,0.},
    {EForm::Petal,EWay::Breeze,{0xf76f9f,0xff92bc},{0xffc6d8,0xffe6ec},
        3.7,5.1,1.,1., 600.,50.,130., 30.,3.,1, .55,1.,Far, .46,1.,0.},
    {EForm::Leaf,EWay::Breeze,{0x4c9450,0x8fae52},{0xc5d684,0xf3efc8},
        6.2,8.,.46,.6, 520.,0.,0., 9.,2.,6, 1.,.8,Far, .4,.8,.2},
    {EForm::Maple,EWay::Breeze,{0x9c2a3c,0xc32a35},{0xf4603a,0xf8bd5a},
        5.,7.,1.,1., 640.,50.,145., 30.,3.,1, .4,1.,Far, .44,1.,.15},
    {EForm::Key,EWay::Key,{0x7b3f30,0x93543a},{0xdf9a52,0xf8cd86},
        3.3,4.2,1.,1., 420.,0.,0., 0.,0.,10, 1.,.5,Far, .44,1.,0.},
    {EForm::Star,EWay::Veil,{0xffe2a0,0xffe2a0},{0xffeab0,0xfff3cf},
        20.,34.,1.,1., 460.,24.,62., 30.,0.,0, 0.,.6,Far, 0.,.13,0.},
    {EForm::Leaf,EWay::Skip,{0xa0692f,0xc48a45},{0xefcd86,0xfff0c2},
        4.,5.6,1.5,2.2, 740.,12.,30., 0.,6.,7, 0.,.7,Far, .5,.8,0.},
    {EForm::Plume,EWay::Sail,{0x8a6a34,0xb79a45},{0xfff3c6,0xfffbef},
        3.3,4.7,1.,1., 740.,55.,120., 12.,2.4,0, 0.,.6,Far, .5,1.,0.},
    {EForm::Leaf,EWay::Breeze,{0xb08c3a,0xd0a94a},{0xf3d887,0xfff3c0},
        4.2,6.,.36,.8, 700.,35.,90., 15.,2.6,3, 0.,.75,Far, .44,.8,.1},
    {EForm::Flake,EWay::Breeze,{0x62b7d8,0xa4a8f2},{0xdcf7ff,0xf4edff},
        2.3,3.7,1.,1., 380.,40.,115., 10.,2.,3, 0.,1.,Far, .3,.5,1.},
    {EForm::Spore,EWay::Rise,{0x6fe0cb,0xb39aff},{0xe4fff6,0xefe3ff},
        1.9,2.8,1.,1., 300.,130.,235., 24.,1.6,0, 0.,.9,1800., .5,0.,0.},
    {EForm::Spore,EWay::Rise,{0xffc45e,0xffd27a},{0xfff0c0,0xfff6d8},
        2.2,3.,1.,1., 260.,110.,200., 20.,1.4,0, 0.,.9,1800., .5,0.,0.}};
static_assert(UE_ARRAY_COUNT(Kinds)==int(NumKinds));

// Two kinds to a region, in its order in the atlas, with their odds for one
// square and one cycle in the busiest air. On average the air is half as busy.
struct FPart
{
    EKind Kind;
    double Odds;
};
static const FPart Casts[8][2]={
    {{TeaLeaf,.36},{TeaPetal,.19}},
    {{Snow,.88},{Spindrift,.10}},
    {{Blossom,.46},{Bamboo,.09}},
    {{Maple,.40},{Samara,.16}},
    {{Sand,.14},{Husk,.17}},
    {{Floss,.60},{Chaff,.20}},
    {{Flake,.52},{Flake,0.}},
    {{Spore,.49},{Honey,.07}}};

static uint32 Mix(uint32 H)
{
    H=(H^(H>>16))*0x7feb352du;
    H=(H^(H>>15))*0x846ca68bu;
    return H^(H>>16);
}
// The heading the lawn is combed along, so leaves run with the grass.
static XY Heading(XY P)
{
    const double A=NightNature::Lee(P);
    return XY(FMath::Cos(A),FMath::Sin(A));
}
// How busy the air is, up to 1. Quiet and lively ground run into each other
// over some twenty metres. Gusts travel across both along the mean heading of
// the wind and pass any one spot two or three times a minute.
static double Swell(XY P,double When)
{
    const XY Trade(.909,.417);
    const double Ground=FMath::PerlinNoise2D(P/2100.+XY(17.3,5.9));
    const double Gust=FMath::PerlinNoise2D(XY(((P|Trade)-260.*When)/2600.,(P^Trade)/3800.));
    return (.35+.65*FMath::SmoothStep(-.3,.35,Ground))*(.4+.6*FMath::SmoothStep(-.3,.35,Gust));
}
// Dust only lifts off bare ground: clean snow, or the dry sand that Lawn.ush
// ripples, by the same test.
static double Bare(int Kind,C Paint)
{
    const double Luma=.2126*Paint.R+.7152*Paint.G+.0722*Paint.B;
    if(Kind==Spindrift)return FMath::SmoothStep(.3,.55,Luma);
    const double Ochre=FMath::Min(Paint.R-Paint.G,Paint.G-Paint.B);
    return FMath::SmoothStep(0.,.1,Ochre)*FMath::SmoothStep(.12,.28,Luma);
}

struct FFleck
{
    FIntPoint Cell=FIntPoint(MAX_int32,MAX_int32);
    uint32 Seed=0;
    int Turn=0;
    int Kind=INDEX_NONE;              // none while nothing flies from here
    bool Falls=false;
    double Period=1.,Offset=0.;       // seconds
    XY Mid=XY::ZeroVector,Wind=XY::ZeroVector,Across=XY::ZeroVector;
    double Reach=0.,Bend=0.,Crest=0.,Rush=0.;
    double Size=0.,Wide=1.,Curl=1.;   // a negative width is a mirrored cut
    double Swing=0.,Beats=0.,Phase=0.,Yaw=0.,Spin=0.;
    C Deep=C::Black,Pale=C::Black,Mist=C::Black;
};

// Decides what leaves this square during one turn of its clock, if anything.
static void Plan(FFleck& F)
{
    F.Kind=INDEX_NONE;
    FRandomStream R(int32(Mix(F.Seed^Mix(uint32(F.Turn)+0x51ed270bu))));
    F.Mid.X=(F.Cell.X+R.FRand())*Patch;
    F.Mid.Y=(F.Cell.Y+R.FRand())*Patch;
    // Each fleck draws its own region, so a border is a mixture and not a line.
    const auto Here=NightReach::Climate(F.Mid);
    int Zone=0;
    double Pick=R.FRand();
    while(Zone<7 && Pick>Here.Weight[Zone])Pick-=Here.Weight[Zone++];
    const double Busy=Swell(F.Mid,(F.Turn+.4)*F.Period-F.Offset);
    int Found=INDEX_NONE;
    double Draw=R.FRand();
    for(const FPart& Part:Casts[Zone])
    {
        Draw-=Part.Odds*Busy;
        if(Draw>=0.)continue;
        Found=Part.Kind;
        break;
    }
    if(Found<0)return;
    const FKind& Kind=Kinds[Found];
    const bool Dust=Kind.Way==EWay::Veil;
    if(Dust && R.FRand()>=Bare(Found,Here.Paint))return;

    // The whole track has to be clear of every lot, gentle and above the tide.
    // Testing it here means nothing ever has to vanish at a wall or a cliff.
    // Clearance is drawn in cells of 375 cm with its circles centred on them,
    // so a lot can reach 265 cm past its zero line. The margin covers that.
    F.Wind=Heading(F.Mid);
    F.Reach=Kind.Reach*R.FRandRange(.8,1.15);
    const double Arm=.5*F.Reach+(Dust?.35*Wisp:0.);
    constexpr double Probe=120.;
    double Open=1e6,Lowest=1e6,Slope=0.;
    for(int J=-2;J<=2;++J)
    {
        const XY At=F.Mid+F.Wind*(.5*J*Arm);
        Open=FMath::Min(Open,double(NightReach::Clearance(At)));
        Lowest=FMath::Min(Lowest,ANightIsland::Height(At.X,At.Y));
        const double DX=ANightIsland::Height(At.X+Probe,At.Y)-ANightIsland::Height(At.X-Probe,At.Y);
        const double DY=ANightIsland::Height(At.X,At.Y+Probe)-ANightIsland::Height(At.X,At.Y-Probe);
        Slope=FMath::Max(Slope,FMath::Sqrt(DX*DX+DY*DY)/(2.*Probe));
    }
    const double Safe=FMath::SmoothStep(280.,640.,Open)*FMath::SmoothStep(25.,110.,Lowest)
                     *(1.-FMath::SmoothStep(.42,.72,Slope));
    if(R.FRand()>=Safe)return;

    F.Kind=Found;
    F.Falls=R.FRand()<Kind.Drop;
    // Every flight is slow, quick, then slow. A gust off the ground most of all.
    F.Rush=Kind.Way==EWay::Breeze && !F.Falls?.55:.3;
    F.Bend=R.FRandRange(-44.,44.);
    F.Crest=F.Falls?R.FRandRange(345.,385.):R.FRandRange(Kind.Low,Kind.High);
    F.Swing=Kind.Swing*R.FRandRange(.6,1.1);
    F.Beats=Kind.Beats*R.FRandRange(.8,1.25);
    F.Phase=R.FRandRange(0.,Round);
    F.Yaw=R.FRandRange(0.,Round);
    // It rocks across the wind, give or take fifty degrees.
    const double Slant=R.FRandRange(-.9,.9);
    F.Across=XY(-F.Wind.Y,F.Wind.X)*FMath::Cos(Slant)+F.Wind*FMath::Sin(Slant);
    const double Hand=R.FRand()<.5f?-1.:1.;
    F.Size=R.FRandRange(Kind.Small,Kind.Large);
    F.Wide=Hand*Kind.Wide*R.FRandRange(.86,1.14);
    F.Curl=Kind.Curl*R.FRandRange(.75,1.3);
    // A maple key turns with its thick edge leading.
    F.Spin=Kind.Way==EWay::Key?-Hand*Round*Kind.Turns:R.FRandRange(-2.4,2.4);
    const float Blend=FMath::SmoothStep(.2f,.8f,R.FRand());
    const float Shade=R.FRandRange(.9f,1.08f);
    F.Deep=FMath::Lerp(Dye(Kind.Deep[0]),Dye(Kind.Deep[1]),Blend)*Shade;
    F.Pale=FMath::Lerp(Dye(Kind.Pale[0]),Dye(Kind.Pale[1]),Blend)*Shade;
    F.Mist=FMath::Lerp(Here.Paint,Dye(0xc7bdea),.4f);
}

// The local player's view and the sun.
struct FSight
{
    V Eye=V::ZeroVector,Look=V::ForwardVector,Right=V::RightVector,Up=V::UpVector,ToSun=V::UpVector;
    FQuat Facing=FQuat::Identity;     // turns +Z towards the viewer
    double Presence=0.;

    void Aim(V From,V Ahead,V Sunward)
    {
        Eye=From;
        Look=Ahead;
        Right=(V::UpVector^Look).GetSafeNormal(UE_SMALL_NUMBER,V::RightVector);
        Up=Look^Right;
        Facing=FRotationMatrix::MakeFromXZ(Up,-Look).ToQuat();
        ToSun=Sunward;
    }
    // Nothing between the camera and the player, nothing behind, and a widening
    // empty lane along the line of sight: at ten metres it is over two metres to
    // either side before the first small fleck, and five before a full one. The
    // rest is depth, everything shrinks away over the last third of its range.
    double Clear(V P,double Near,double Last) const
    {
        const V Ray=P-Eye;
        const double Range=Ray.Size(),Depth=Ray|Look;
        if(Range>=Last || Depth<.4*Range)return 0.;
        const double Off=FMath::Sqrt(FMath::Max(0.,Range*Range-Depth*Depth));
        return FMath::SmoothStep(Near,Near+300.,Range)*(1.-FMath::SmoothStep(.66*Last,Last,Range))
              *FMath::SmoothStep(150.+.07*Depth,340.+.17*Depth,Off);
    }
};

// Part of a mesh section with fixed triangles. Slots are filled from the front
// every frame, so the buffers never grow and nothing old is left behind.
struct FBank
{
    int Section,Stride,Slots;
    int Start=0,Used=0,Stale=0;
    int Claim(){return Used<Slots?Start+Stride*Used++:INDEX_NONE;}
};
enum{Flecks,Halos,Veils};
constexpr int Spokes=8;               // of a halo
constexpr int Ribs=7,Strands=4;       // of a veil

#include "NightStreet.inl"

class FAir
{
public:
    FAir()
    {
        Field.SetNum(Ring*Ring);
        const Reef::FPaint Blank(C(0.f,0.f,0.f,0.f),.5f);
        for(FBank& Bank:Banks)
        {
            auto& Sheet=Sheets[Bank.Section];
            Bank.Start=Sheet.P.Num();
            for(int S=0;S<Bank.Slots;++S)
            {
                const int K=Sheet.P.Num();
                for(int J=0;J<Bank.Stride;++J)Sheet.Vertex(V::ZeroVector,V::UpVector,Blank);
                if(&Bank!=&Banks[Veils])
                {
                    const int Points=Bank.Stride-1;
                    for(int J=0;J<Points;++J)Sheet.Tri(K,K+1+(J+1)%Points,K+1+J);
                    continue;
                }
                for(int J=0;J<Ribs-1;++J)for(int I=0;I<Strands-1;++I)
                {
                    const int A=K+J*Strands+I;
                    Sheet.Tri(A,A+Strands,A+Strands+1);
                    Sheet.Tri(A,A+Strands+1,A+1);
                }
            }
        }
    }
    ~FAir(){if(auto* Mesh=Canvas.Get())Mesh->DestroyComponent();}
    UE_NONCOPYABLE(FAir)
    V CrownAt=V::ZeroVector;
    double FlushAt=-25.;

    void Step(USceneComponent* Root,V Eye,V Look,double Time,float Dt,bool OnIsland,bool Detail,V Travel)
    {
        FSight View;
        double Sweep=0.;
        if(OnIsland)
        {
            // It settles in over the last metres of a glide. From a tower the
            // ground is only ground.
            const double Rise=Eye.Z-FMath::Max(0.,ANightIsland::Height(Eye.X,Eye.Y));
            if(Detail)View.Presence=1.-FMath::SmoothStep(700.,1300.,Rise);
            // A player at the top of a berry arc can still see the wind below.
            if(Rise<2300. && NightReach::Climate(XY(Eye)).Weight[int(ENightRegion::Windward)]>.01f)
                Sweep=1.-FMath::SmoothStep(1300.,2300.,Rise);
        }
        const double Rush=OnIsland?NightWind::Rush(Travel.Size()):0.;
        const auto* PC=OnIsland?Root->GetWorld()->GetFirstPlayerController():nullptr;
        const bool Trim=OnIsland && FNightVideo::ForController(PC).Scenery &&
            Eye.Z-ANightIsland::Height(Eye.X,Eye.Y)<3200.;
        if((View.Presence>0. || Sweep>0. || Rush>0. || Trim) && Raise(Root))
        {
            View.Aim(Eye,Look,View.Presence>0.?Daylight(*Root->GetOwner(),Dt):V::UpVector);
            Street.Eye=Eye;
            if(Trim)if(const auto* Island=Cast<ANightIsland>(Root->GetOwner()))Street.Visit(View,*Island,Time);
            if(Trim)
            {
                Street.Alarm(CrownAt,Time-FlushAt);
                Street.Current(Time);
                if(PC)Exhale(View,Cast<ANightFighter>(PC->GetViewTarget()),Time);
            }
            if(Sweep>0.)
                if(const auto* Match=Root->GetWorld()->GetGameState<ANightState>())
                    Streamers(View,Match->Seed,Match->BattleSeconds(),Sweep,Detail);
            if(Rush>0.)Slipstream(View,Travel,Rush,Time);
            if(View.Presence>0.)
            {
                if(const auto* Island=Cast<ANightIsland>(Root->GetOwner()))
                    Plumes(View,Island->Architecture,Time);
                Gather(View,Time);
            }
        }
        Street.Publish(Canvas.Get());
        Publish();
    }

private:
    FStreet Street;
    TWeakObjectPtr<UProceduralMeshComponent> Canvas;
    TWeakObjectPtr<UDirectionalLightComponent> Sun;
    float Wait=0.f;
    TArray<FFleck> Field;
    double LastTime=-1.,Distance=0.;
    // Two draws for solid flecks and light. Keep eight extra ribbons for
    // travel, two for warm vents and four low sweeps of chaff. With the
    // odds above, the busiest air over the whole view needs about 80 flecks, 40
    // halos and 12 veils. A flight without a slot is left out for that frame.
    static constexpr int GroundRibbons=12,TrailCount=8,Wakes=4;
    FBank Banks[3]={{0,Corners,90},{1,1+Spokes,48},{1,Ribs*Strands,GroundRibbons+TrailCount+Wakes+2}};
    Reef::FReefMesh Sheets[2];
    bool Shown[2]={};

    static int Wrap(int Axis){return (Axis%Ring+Ring)%Ring;}

    bool Raise(USceneComponent* Root)
    {
        if(auto* Old=Canvas.Get())
        {
            if(Old->GetOwner()==Root->GetOwner())return true;
            Old->DestroyComponent();
        }
        auto* Mesh=Reef::Make<UProceduralMeshComponent>(Root);
        Mesh->SetWorldTransform(FTransform::Identity);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(false);
        Mesh->bUseAsOccluder=false;
        Mesh->SetTranslucentSortPriority(1);
        Sheets[0].Section(Mesh,0,TEXT("Lacquer"));
        Sheets[1].Section(Mesh,1,TEXT("Add"));
        // Occlusion results lag behind a mesh that moves with the camera. A
        // hidden triangle across the whole map keeps it out of that test.
        Reef::FReefMesh Shoal;
        const double Edge=NightReach::Half;
        for(V Corner:{V(-Edge,-Edge,-1000.),V(Edge,Edge,20000.),V(-Edge,Edge,-1000.)})
            Shoal.Vertex(Corner,V::UpVector,Reef::FPaint(0xffffff));
        Shoal.Tri(0,1,2);
        Shoal.Section(Mesh,2,TEXT("Lacquer"));
        for(int J=0;J<3;++J)Mesh->SetMeshSectionVisible(J,false);
        Shown[0]=Shown[1]=false;
        Street.Begin(*Mesh);
        Canvas=Mesh;
        return true;
    }

    // The brightest sun on the island. The actor owns thousands of components,
    // so a missing one is only looked for every other second.
    V Daylight(const AActor& Isle,float Dt)
    {
        auto* Lamp=Sun.Get();
        if(!Lamp && (Wait-=Dt)<=0.f)
        {
            Wait=2.f;
            TArray<UDirectionalLightComponent*> Lamps;
            Isle.GetComponents(Lamps);
            for(auto* Each:Lamps)if(!Lamp || Each->Intensity>Lamp->Intensity)Lamp=Each;
            Sun=Lamp;
        }
        return Lamp?-Lamp->GetForwardVector():V(.637,-.516,.574);
    }

    void Exhale(const FSight& View,const ANightFighter* Hero,double Time)
    {
        if(!Hero || !Hero->Standing() || Hero->IsAiming || Hero->LocalZoom>0.f || Hero->Gliding ||
           Hero->OnPodium || Hero->Ride || Hero->Zipline() || !Hero->Body || !Hero->Body->Rig ||
           Hero->GetVelocity().SizeSquared()>FMath::Square(66.))return;
        const auto& Rig=*Hero->Body->Rig;
        const int Bone=Rig.Eyes?Rig.Eyes->Head:Rig.Bone(TEXT("head"));
        if(!Rig.Names.IsValidIndex(Bone))return;
        const V Head=Hero->Body->Center(Rig.Names[Bone]);
        if((Head-View.Eye).SizeSquared()>FMath::Square(940.))return;
        const double Cold=NightReach::Climate(XY(Head)).Weight[int(ENightRegion::Beacon)];
        if(Cold<.25)return;
        const V Front=Hero->Body->GetForwardVector();
        const double Scale=FMath::Clamp(double(Rig.Dimensions.Z)/177.,.6,1.45);
        const V Mouth=Head+(Front*12.-V::UpVector*4.)*Scale;
        const double Cycle=FMath::Fmod(Time,2.78);
        for(int J=0;J<5;++J)
        {
            const double T=Cycle-.075*J;
            if(T<=0. || T>=1.)continue;
            const V P=Mouth+(Front*(7.+T*38.)+V::UpVector*(7.*T+24.*T*T)+
                V(Heading(XY(Mouth)),0.)*(12.*T*T))*Scale;
            const double Fade=Cold*FMath::SmoothStep(0.,.16,T)*(1.-FMath::SmoothStep(.22,1.,T));
            Kindle(P,(3.+14.*T)*Scale,C(.78,.91,1.),.29*Fade,View);
        }
    }

    void Gather(const FSight& View,double Time)
    {
        const XY Centre(View.Eye),Ahead(View.Look);
        const int CX=FMath::FloorToInt32(Centre.X/Patch),CY=FMath::FloorToInt32(Centre.Y/Patch);
        constexpr double Slack=Stray+.71*Patch;
        for(int J=-Ring/2;J<Ring/2;++J)for(int I=-Ring/2;I<Ring/2;++I)
        {
            // Squares behind the camera wait. They miss nothing meanwhile.
            const FIntPoint Cell(CX+I,CY+J);
            const XY Away=XY(Cell.X+.5,Cell.Y+.5)*Patch-Centre;
            if(Away.SizeSquared()>FMath::Square(Far+Slack) || (Away|Ahead)<-Slack)continue;
            auto& F=Field[Wrap(Cell.X)+Ring*Wrap(Cell.Y)];
            if(F.Cell!=Cell)
            {
                F.Cell=Cell;
                F.Seed=Mix(uint32(Cell.X)*0x9e3779b1u^Mix(uint32(Cell.Y)*0x85ebca77u));
                F.Period=8.5+5.*(F.Seed&0xffff)/65536.;
                F.Offset=F.Period*(F.Seed>>16)/65536.;
                F.Turn=MIN_int32;
            }
            const double Beat=(Time+F.Offset)/F.Period;
            const int Turn=FMath::FloorToInt32(Beat);
            if(F.Turn!=Turn)
            {
                F.Turn=Turn;
                Plan(F);
            }
            if(F.Kind<0)continue;
            const double U=(Beat-Turn)/Kinds[F.Kind].Share;
            if(U>=1.)continue;
            if(Kinds[F.Kind].Way==EWay::Veil)Unfurl(F,U,View);
            else Fly(F,U,View);
        }
    }

    void Fly(const FFleck& F,double U,const FSight& View)
    {
        const FKind& Kind=Kinds[F.Kind];
        const double Path=U-F.Rush*FMath::Sin(Round*U)/Round;
        const double Left=1.-Path;
        const XY Spot=F.Mid+F.Wind*(F.Reach*(Path-.5))+XY(-F.Wind.Y,F.Wind.X)*(F.Bend*(4.*Path*Left-.5));
        if(XY::DistSquared(Spot,XY(View.Eye))>FMath::Square(Kind.Seen))return;

        const V Wind(F.Wind.X,F.Wind.Y,0.),Across(F.Across.X,F.Across.Y,0.);
        const V Axle=V::UpVector^Wind;     // turning about this tips forward
        const double Theta=Round*F.Beats*U+F.Phase,Sine=FMath::Sin(Theta);
        double Lift=0.,Flex=1.;
        V Sway=V::ZeroVector;
        FQuat Pose(V::UpVector,F.Yaw+F.Spin*U);
        switch(Kind.Way)
        {
        case EWay::Breeze:
        {
            // It slides, lifts, is highest two fifths of the way along and sails
            // back down, or it was let go overhead. Either way it meets the
            // ground at a shallow angle.
            Lift=F.Crest*(F.Falls?FMath::Pow(Left,1.3):28.9*Path*Path*Left*Left*Left);
            // A cradle: level at the bottom of each swing, banked along its own
            // curve at either side, and still once it is among the grass.
            const double Loose=FMath::SmoothStep(4.,60.,Lift);
            Sway=Across*(F.Swing*Loose*Sine)-V(0.,0.,.22*F.Swing*Loose*FMath::Cos(2.*Theta));
            Flex=1.+.22*FMath::Cos(2.*Theta);
            const double Roll=Round*Kind.Turns*Path*Path*(3.-2.*Path);
            Pose=FQuat(Across^V::UpVector,Loose*FMath::Atan(.88*Sine))*Pose*FQuat(V::ForwardVector,Roll);
            break;
        }
        case EWay::Key:
            Lift=F.Crest*Left;
            Pose=FQuat(Axle,.12)*Pose;
            break;
        case EWay::Sail:
            Lift=F.Crest*(.3+.7*FMath::Sin(UE_DOUBLE_PI*Path)*(.8+.2*Sine));
            Sway=Across*(F.Swing*Sine);
            Pose=FQuat(Axle,.3+.16*FMath::Cos(Theta))*Pose;
            break;
        case EWay::Skip:
            Lift=F.Crest*FMath::Abs(FMath::Sin(UE_DOUBLE_PI*F.Beats*Path))*(.7+.3*FMath::Sin(5.*Path+F.Phase));
            Pose=FQuat(Axle,Round*Kind.Turns*Path)*Pose;
            break;
        case EWay::Rise:
            Lift=F.Crest*(.12+.88*Path);
            Sway=Across*(F.Swing*Sine);
            Pose=View.Facing*Pose;
            break;
        default:
            return;
        }
        const V P=V(Spot.X,Spot.Y,ANightIsland::Height(Spot.X,Spot.Y)+.6*F.Size+Lift)+Sway;
        const V Ray=P-View.Eye;
        const double Range=Ray.Size();
        // The ends are hidden in the grass. Lights kindle and fade in the open.
        const bool Lit=Kind.Way==EWay::Rise;
        const double Ends=FMath::SmoothStep(0.,Lit?.2:.06,U)*(1.-FMath::SmoothStep(Lit?.72:.91,1.,U));
        const double Fade=Ends*View.Presence*View.Clear(P,340.,Kind.Seen)*(1.-FMath::SmoothStep(230.,340.,Lift));

        double Glow=0.;
        if(Lit)
        {
            // Marsh lights answer their neighbours, a loose wave across
            // each stand of reeds. A little individual phase breaks lockstep.
            const double Choir=1.84*((F.Turn+Kind.Share*U)*F.Period-F.Offset)+(.004*F.Mid.X-.002*F.Mid.Y);
            const double Pulse=.5+.5*FMath::Sin(Choir+.92*FMath::Sin(F.Phase));
            Glow=.10+.66*Pulse*Pulse;
            // Only the nearer ones carry a halo. It is far wider than its light
            // and fades by strength, not size, so it is laid before the light is
            // measured. After that test it would blink, at up to half strength.
            const double Air=Fade*(1.-FMath::SmoothStep(950.,1500.,Range));
            Kindle(P,5.2*F.Size,F.Deep,(.05+.15*Pulse)*Air,View);
        }
        // Under about two pixels the shape itself would only flicker.
        if(F.Size*Fade<=1.1*Pixel*Range)return;
        if(!Lit)
        {
            // Lit from behind it lets some sun through. That needs the sun and
            // the viewer on opposite sides, so it comes and goes as it rocks.
            const V Sight=Ray/Range,Face=Pose.GetAxisZ();
            const double Behind=(Face|View.ToSun)*(Face|Sight);
            const double Flash=FMath::Abs(Face|(View.ToSun-Sight).GetSafeNormal());
            Glow=.09*Kind.Through*FMath::SmoothStep(0.,.35,Behind)+.2*Kind.Glint*FMath::Pow(Flash,28.);
        }
        Fold(F,P,Pose,F.Size*Fade,F.Curl*Flex,Glow,Range);
    }

    void Fold(const FFleck& F,V P,const FQuat& Pose,double Size,double Curl,double Glow,double Range)
    {
        const int K=Banks[Flecks].Claim();
        if(K<0)return;
        const FKind& Kind=Kinds[F.Kind];
        const FModel& Cut=Model(Kind.Form);
        const V X=Pose.GetAxisX(),Y=Pose.GetAxisY(),Z=Pose.GetAxisZ();
        const V Long=X*Size,Broad=Y*(Size*F.Wide),Tall=Z*(Size*Curl);
        // Stretching a shape tilts its normals the other way. Mirroring turns
        // its triangles over as well, and the material lights the side they
        // face, so there the normals change sides with them.
        const double Hand=F.Wide<0.?-1.:1.;
        const V NX=X*Hand,NY=Y/FMath::Abs(F.Wide),NZ=Z*(Hand/Curl);
        const float Haze=.42f*float(FMath::SmoothStep(600.,1900.,Range));
        const C Root=FMath::Lerp(F.Deep,F.Mist,Haze),Tip=FMath::Lerp(F.Pale,F.Mist,Haze);
        auto& Sheet=Sheets[0];
        for(int J=0;J<Corners;++J)
        {
            const V& Q=Cut.P[J];
            const V& N=Cut.N[J];
            C Tint=FMath::Lerp(Root,Tip,Cut.Tone[J]);
            Tint.A=float(Glow);
            Sheet.P[K+J]=P+Long*Q.X+Broad*Q.Y+Tall*Q.Z;
            Sheet.N[K+J]=(NX*N.X+NY*N.Y+NZ*N.Z).GetSafeNormal();
            Sheet.Colors[K+J]=Tint;
            Sheet.UV[K+J]=XY(Kind.Rough,0.);
        }
    }

    void Kindle(V P,double Radius,C Tint,double Alpha,const FSight& View)
    {
        if(Alpha<.004)return;
        const int K=Banks[Halos].Claim();
        if(K<0)return;
        auto& Sheet=Sheets[1];
        Tint.A=float(Alpha);
        Sheet.P[K]=P;
        Sheet.Colors[K]=Tint;
        Tint.A=0.f;
        for(int J=0;J<Spokes;++J)
        {
            const double A=Round*J/Spokes;
            Sheet.P[K+1+J]=P+View.Right*(Radius*FMath::Cos(A))+View.Up*(Radius*FMath::Sin(A));
            Sheet.Colors[K+1+J]=Tint;
        }
    }

    // Dust has no outline. It is a ribbon of four strands, clear along both
    // edges, that stands across the line of sight. The tail lies on the ground,
    // the head slows down and climbs, and ripples outrun the ribbon itself.
    void Unfurl(const FFleck& F,double U,const FSight& View)
    {
        const FKind& Kind=Kinds[F.Kind];
        const double Sec=U*F.Period*Kind.Share;
        const double Breath=Kind.Through*View.Presence*FMath::Square(FMath::Sin(UE_DOUBLE_PI*U));
        V Spine[Ribs],Sight[Ribs];
        double Girth[Ribs],Alpha[Ribs],Most=0.;
        for(int J=0;J<Ribs;++J)
        {
            const double T=double(J)/(Ribs-1);
            const double Along=F.Reach*(U-.5)+Wisp*(T-.3*T*T*T-.35);
            const double Snake=F.Swing*T*FMath::Sin(4.*T-1.7*Sec+F.Phase);
            const XY Spot=F.Mid+F.Wind*Along+XY(-F.Wind.Y,F.Wind.X)*Snake;
            Girth[J]=F.Size*FMath::Sin(UE_DOUBLE_PI*(.16+.68*T));
            Spine[J]=V(Spot.X,Spot.Y,ANightIsland::Height(Spot.X,Spot.Y)+1.05*Girth[J]+F.Crest*T*T);
            Sight[J]=(Spine[J]-View.Eye).GetSafeNormal();
            // Fine dust is brightest when you look through it at the sun.
            const double Sunward=FMath::Max(0.,Sight[J]|View.ToSun);
            Alpha[J]=Breath*FMath::Sin(UE_DOUBLE_PI*T)*(.7+.3*FMath::Sin(7.*T-2.6*Sec+F.Phase))
                    *(.75+.6*Sunward*Sunward*Sunward)*View.Clear(Spine[J],540.,Kind.Seen);
            Most=FMath::Max(Most,Alpha[J]);
        }
        if(Most>.004)Ribbon(Spine,Sight,Girth,Alpha,F.Pale);
    }

    // Wisps pass the camera in the direction opposite to actual travel.
    // Pick their closest approach in camera space. The visible section is a
    // short world-space arc, so a sideways slide reads differently to a dive.
    void Slipstream(const FSight& View,V Travel,double Rush,double Time)
    {
        const V Direction=Travel.GetSafeNormal();
        const double Rate=.86+1.37*Rush;
        // Integrate distance, so acceleration doesn't skip through a cycle.
        if(LastTime!=Time)
        {
            const double Step=Time-LastTime;
            if(Step>0. && Step<.2)Distance+=Rate*Step;
            LastTime=Time;
        }
        for(int I=0;I<TrailCount;++I)
        {
            const double Phase=Distance+I*.381966;
            const double U=FMath::Frac(Phase);
            const uint32 Pick=Mix(uint32(I)+8*uint32(FMath::FloorToInt(Phase)));
            const double Lane=(I%2?1.:-1.)*(.585+.20*(Pick&255)/255.);
            const double High=.34*((int((Pick>>8)&255)-128)/128.);
            const V Point=View.Eye+(View.Look+Lane*View.Right+High*View.Up)*270.;
            const double Fade=FMath::Square(FMath::Sin(UE_DOUBLE_PI*U))*Rush;
            if(Fade<.03)continue;
            V Spine[Ribs],Sight[Ribs];
            double Girth[Ribs],Alpha[Ribs];
            for(int J=0;J<Ribs;++J)
            {
                const double T=double(J)/(Ribs-1),Tip=FMath::Sin(UE_DOUBLE_PI*T);
                const double Along=(U-.5)*210.+(T-.5)*(46.+84.*Rush);
                Spine[J]=Point-Direction*Along+View.Up*(4.*Tip*FMath::Sin(Phase*5.));
                const V Ray=Spine[J]-View.Eye;
                Sight[J]=Ray.GetSafeNormal();
                const double Edge=FMath::Abs(Ray|View.Right)/FMath::Max(1.,Ray|View.Look);
                Girth[J]=(.7+1.15*Rush)*Tip;
                Alpha[J]=.44*Fade*Tip*FMath::SmoothStep(.37,.60,Edge);
            }
            Ribbon(Spine,Sight,Girth,Alpha,C(.78,.93,1.));
        }
    }

    // Vents belong to breakable panels. No emitters or timers survive a
    // collapse, and wind displacement grows as the warm air rises.
    void Plumes(const FSight& View,const FNightArchitecture& Buildings,double Time)
    {
        for(const auto& Vent:Buildings.Vents)
        {
            const V Base=Vent.Mouth,Delta=Base-View.Eye;
            const double Range=Delta.SizeSquared();
            if(Range>FMath::Square(5700.) || (Delta|View.Look)<90. || !Buildings.IsLive(Vent.Panel))continue;
            const double Fade=1.-FMath::SmoothStep(2850.,5700.,FMath::Sqrt(Range));
            const double Phase=Time*1.6+Base.X*.043+Base.Y*.021;
            const XY Flow=Heading(XY(Base)),Side(-Flow.Y,Flow.X);
            V Spine[Ribs],Sight[Ribs];
            double Girth[Ribs],Alpha[Ribs];
            for(int J=0;J<Ribs;++J)
            {
                const double T=double(J)/(Ribs-1),Wave=Phase-T*7.;
                const XY Drift=Flow*((145.+32.*FMath::Sin(Wave))*T*T)+Side*(27.*T*FMath::Cos(Wave));
                Spine[J]=Base+V(Drift,298.*T)*double(Vent.Size);
                Sight[J]=(Spine[J]-View.Eye).GetSafeNormal();
                Girth[J]=Vent.Size*(6.+48.*T)*(.91+.18*FMath::Cos(Wave+1.));
                Alpha[J]=.33*Fade*(1.-T)*(.78+.22*FMath::Sin(Wave));
            }
            Ribbon(Spine,Sight,Girth,Alpha,C(1.f,.94f,.86f));
        }
    }

    // Long tapered strokes follow the ground and the local grain. Reuse
    // the dust ribbon budget and leave the player's aim lane clear.
    void Streamers(const FSight& View,int Seed,double Clock,double Sweep,bool Detail)
    {
        constexpr double Spacing=1190.,Range=4150.;
        const XY Eye(View.Eye);
        const int X=FMath::FloorToInt32(Eye.X/Spacing),Y=FMath::FloorToInt32(Eye.Y/Spacing);
        int Dust=0,Gold=0;
        for(int J=Y-4;J<=Y+4;++J)for(int I=X-4;I<=X+4;++I)
        {
            const XY Home=XY(I+.5,J+.5)*Spacing,Delta=Home-Eye;
            if(Delta.SizeSquared()>FMath::Square(Range+740.) || (Delta|XY(View.Look))<-740.)continue;
            const uint32 Pick=Mix(uint32(I)^Mix(uint32(J)));
            const double U=FMath::Frac(Clock*.51+(Pick&65535)/65536.);
            const double Fade=FMath::SmoothStep(0.,.20,U)*(1.-FMath::SmoothStep(.66,1.,U));
            const XY Flow=Heading(Home),Side(-Flow.Y,Flow.X);
            const XY Centre=Home+Flow*(1480.*(U-.5))+Side*((int(Pick>>24)-128)*3.);
            // A faint, low sweep of grass seed marks a breeze between bands.
            // Only the actual launch field produces the high gold strokes.
            const auto Gust=NightWind::Sample(Seed,Clock,Centre);
            const double Power=Gust.Strength*Sweep*Fade;
            if(Detail && Dust<Wakes && Fade>.04 && !Gust.Along.IsNearlyZero())
            {
                const double Lift=Sweep*Fade*(1.-.65*Gust.Strength);
                if(SeedWake(View,Centre,Gust.Along,U,Lift,Pick))++Dust;
            }
            if(Gold>=GroundRibbons || Power<.04)continue;
            const double Z=NightReach::Height(Centre.X,Centre.Y);
            const double Reach=View.Clear(V(Centre,Z+130.),420.,Range);
            if(Reach<.03)continue;
            const double Phase=(Pick>>16)*.0001;
            V Spine[Ribs],Sight[Ribs];
            double Girth[Ribs],Alpha[Ribs];
            for(int R=0;R<Ribs;++R)
            {
                const double T=double(R)/(Ribs-1);
                const double Curl=6.*T-3.*U+Phase;
                const XY P=Centre+Flow*((T-.5)*(580.+340.*Power))+Side*(64.*FMath::Sin(Curl));
                const double Floor=NightReach::Height(P.X,P.Y);
                Spine[R]=V(P,Floor+93.+(Pick%113)+43.*FMath::Cos(Curl)+67.*T*T);
                Sight[R]=(Spine[R]-View.Eye).GetSafeNormal();
                const double Tip=FMath::Sin(UE_DOUBLE_PI*T);
                Girth[R]=(2.+6.*Power)*Tip*(.55+.8*T);
                Alpha[R]=.84*Tip*Power*Reach*(1.-FMath::SmoothStep(180.,400.,FMath::Abs(Floor-Z)));
            }
            Ribbon(Spine,Sight,Girth,Alpha,C(1.,.91,.62));
            ++Gold;
        }
    }

    bool SeedWake(const FSight& View,XY Centre,XY Along,double U,double Lift,uint32 Pick)
    {
        const double Z=NightReach::Height(Centre.X,Centre.Y);
        const double Visible=View.Clear(V(Centre,Z+65.),370.,3100.)*Lift;
        if(Z<85. || Visible<.04)return false;
        const double Plains=NightReach::Climate(Centre).Weight[int(ENightRegion::Windward)];
        const double Air=Visible*Plains*FMath::SmoothStep(250.,710.,double(NightReach::Clearance(Centre)));
        if(Air<.03)return false;
        const XY Side(-Along.Y,Along.X);
        V Spine[Ribs],Sight[Ribs];
        double Girth[Ribs],Alpha[Ribs];
        for(int J=0;J<Ribs;++J)
        {
            const double T=double(J)/(Ribs-1),Tip=FMath::Sin(UE_DOUBLE_PI*T);
            const double Angle=5.*T-Round*U+(Pick%37);
            const XY P=Centre+Along*(440.*(T-.5))+Side*(52.*FMath::Sin(Angle));
            const double Floor=NightReach::Height(P.X,P.Y);
            const double Soft=Air*Tip*(1.-FMath::SmoothStep(70.,155.,FMath::Abs(Floor-Z)));
            Spine[J]=V(P,Floor+56.+22.*FMath::Cos(Angle));
            Sight[J]=(Spine[J]-View.Eye).GetSafeNormal();
            Girth[J]=(11.+12.*T)*Tip;
            Alpha[J]=.29*Soft;
            const V Seed=Spine[J]+V(Side*(38.*FMath::Cos(J*2.4+U)),29.+25.*FMath::Sin(Angle+J));
            Kindle(Seed,8.+J,C(1.,.95,.73),.86*Soft,View);
        }
        Ribbon(Spine,Sight,Girth,Alpha,C(.90,.94,.84));
        return true;
    }

    void Ribbon(const V* Spine,const V* Sight,const double* Girth,const double* Alpha,C Color)
    {
        const int K=Banks[Veils].Claim();
        if(K<0)return;
        static constexpr double Lay[Strands]={-1.,-.3,.35,1.},Body[Strands]={0.,1.,.7,0.};
        auto& Sheet=Sheets[1];
        V Last=V::UpVector;
        for(int J=0;J<Ribs;++J)
        {
            const V Along=(Spine[FMath::Min(J+1,Ribs-1)]-Spine[FMath::Max(J-1,0)]).GetSafeNormal();
            V Rise=Along^Sight[J];
            const double Broadside=Rise.Size();
            Rise=Rise.GetSafeNormal(UE_SMALL_NUMBER,Last);
            if((Rise|Last)<0.)Rise=-Rise;
            Last=Rise;
            // Seen end on there is no ribbon to show.
            const double Strength=Alpha[J]*FMath::SmoothStep(.12,.4,Broadside);
            for(int S=0;S<Strands;++S)
            {
                C Tint=Color;
                Tint.A=float(Strength*Body[S]);
                Sheet.P[K+J*Strands+S]=Spine[J]+Rise*(Girth[J]*Lay[S]);
                Sheet.Colors[K+J*Strands+S]=Tint;
            }
        }
    }

    void Publish()
    {
        bool Busy[2]={};
        for(FBank& Bank:Banks)
        {
            // Fold away whatever the last frame left in the spare slots.
            auto& P=Sheets[Bank.Section].P;
            for(int K=Bank.Used*Bank.Stride;K<Bank.Stale*Bank.Stride;++K)P[Bank.Start+K]=V::ZeroVector;
            if(Bank.Used>0)Busy[Bank.Section]=true;
            Bank.Stale=Bank.Used;
            Bank.Used=0;
        }
        auto* Mesh=Canvas.Get();
        if(!Mesh)return;
        for(int J=0;J<2;++J)
        {
            const auto& Sheet=Sheets[J];
            if(Busy[J])Mesh->UpdateMeshSection_LinearColor(J,Sheet.P,Sheet.N,Sheet.UV,Sheet.Colors,{},false);
            if(Shown[J]==Busy[J])continue;
            Shown[J]=Busy[J];
            Mesh->SetMeshSectionVisible(J,Busy[J]);
        }
    }
};
}

struct FDrift::FState:DriftArt::FAir{};

FDrift::FDrift()=default;
FDrift::~FDrift()=default;
void FDrift::Scatter(FVector Crown,double Time)
{
    if(!State)return;
    State->CrownAt=Crown;
    State->FlushAt=Time;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightSeasons")))
        UE_LOG(LogTemp,Display,TEXT("Seasons flock over %s"),*Crown.ToString());
#endif
}

void FDrift::Step(USceneComponent* IslandRoot,FVector Eye,FVector Look,float Clock,float Dt,bool OnIsland,bool Detail,FVector Travel)
{
    if(!FApp::CanEverRender() || (!State && !OnIsland))return;
    const bool Ready=OnIsland && IsValid(IslandRoot) && IslandRoot->GetOwner() && !(Eye+Look).ContainsNaN();
    if(!State)State=MakeUnique<FState>();
    State->Step(IslandRoot,Eye,Look.GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector),
                Clock,FMath::Max(0.f,Dt),Ready,Detail,Travel);
}
}
