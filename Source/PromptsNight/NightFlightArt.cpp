#include "NightFlightArt.h"
#include "NightWildlife.h"
#include "NightMode.h"
#include "NightSurface.h"
#include "NightFighter.h"
#include "NightSound.h"
#include "NightRules.h"
#include "EngineUtils.h"
#include "NightAtlas.h"
#include "NightIsland.h"
#include "ReefGeometry.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"

namespace ShoalArt
{
namespace HighRoost
{
using V=Reef::V;
using C=Reef::C;

constexpr int Stations=8,Quills=5,Links=5;
constexpr int WingBones=Stations+Quills*3;
enum EBone {Trunk,Neck,Nape,Skull,Rump,Rudder,Wing=Rudder+2,Trail=Wing+WingBones*2,Lamp=Trail+Links*2,BoneCount};

// The first eight stand in the order of the island's regions.
enum ESpecies {Swallow,Eagle,Ribbontail,Goose,Kite,Albatross,Flamingo,Crane,Tern,Lamplighter};

// From a tern's shoulder to the end of its hand, cm. The elbow falls near 17 and the wrist at 35.
constexpr double StationAt[Stations]={0.,8.,17.,26.,35.,43.,50.,56.};

// Inner to outer primaries: the root on the hand, how far each splays back, and its length.
struct FQuill{int Station;double Chord,Out,Splay,Length;};
constexpr FQuill Primaries[Quills]={
    {5,-3.6,-2.,52.,15.},{5,-2.9,2.5,38.,22.},{6,-2.,0.,27.,28.5},{6,-.8,3.5,17.,34.},{7,.2,0.,9.,37.}};

/** A wing's pose in degrees. Stroke is arm lift, hand lift against the arm and nose down twist at the tip.
    Plan is shoulder sweep, hand sweep and the spread of the primaries, shut at 0 and full at 1. */
struct FPose{V Stroke,Plan;};

// One wingbeat in eight even keys, drawn on a tern from the top of the stroke. The hand always trails the arm:
// broad and cupped on the way down, folded behind the wrist on the way up, then flicked open at the top.
// The columns are those of a pose.
constexpr double Strokes[8][6]={
    { 42.,  8.,  6., 2.,26.,.6},
    { 24., 10.,  9.,-3.,14.,1.},
    {  2., 14., 10.,-7., 8.,1.},
    {-20.,  9.,  5.,-9., 6.,.95},
    {-29., -4.,  0.,-6.,14.,.65},
    {-12.,-26., -7., 3.,44.,.25},
    { 12.,-36.,-10., 8.,52.,.1},
    { 33.,-24., -5., 7.,40.,.3}};

// Places in a flock: wingspans behind the leader, to its right, and above it.
struct FSeat{double Back,Side,Lift;};
constexpr FSeat Loose[]={{0.,0.,0.},{1.25,.85,-.17},{1.7,-.95,.24},{3.3,1.5,.14},{3.7,-.2,-.32}};
constexpr FSeat Burst[]={{0.,0.,0.},{1.2,1.1,.35},{1.9,-1.25,-.3},{2.9,.45,.7},{3.6,-.95,.3},{4.4,1.2,-.35}};
constexpr FSeat Vee[]={{0.,0.,0.},{.95,.9,-.05},{1.,-.92,-.08},{1.95,1.82,-.1},{2.05,-1.85,-.04}};
constexpr FSeat Echelon[]={{0.,0.,0.},{1.,.95,-.06},{2.05,1.95,-.02}};
constexpr FSeat File[]={{0.,0.,0.},{1.35,.18,-.05},{2.7,-.12,.06},{4.1,.2,-.04},{5.45,-.15,.05}};
constexpr FSeat Trio[]={{0.,0.,0.},{1.9,.7,.2},{3.6,-.55,-.1}};
constexpr FSeat Pair[]={{0.,0.,0.},{21.,.3,.9}}; // on opposite sides of a thermal
constexpr FSeat Wingmen[]={{0.,0.,0.},{4.5,1.4,.5}};
constexpr FSeat Alone[]={{0.,0.,0.}};

// A route is a belt pulled around these circles, in cm about its haunt. Turn is 1 for rising yaw and -1 for
// falling yaw. Extra laps are spent circling in a thermal with the wings held out. In and Out are heights.
struct FOrbit{double X,Y,Radius,Turn;int Laps;double In,Out;};
constexpr FOrbit Eight[]={{-4300.,0.,1900.,1.,1,0.,900.},{4700.,600.,1700.,-1.,0,900.,0.}};
constexpr FOrbit Clover[]={{-5400.,0.,1800.,1.,0,300.,900.},{0.,2850.,1350.,-1.,0,700.,500.},
    {5550.,300.,1875.,1.,0,300.,1000.},{300.,-3450.,1500.,-1.,0,800.,400.}};
constexpr FOrbit Oval[]={{-6000.,0.,3400.,1.,1,200.,1500.},{6200.,900.,3000.,1.,0,1500.,200.}};
constexpr FOrbit Passage[]={{-8200.,0.,2700.,1.,0,100.,500.},{0.,-4600.,3700.,-1.,0,700.,700.},
    {8200.,400.,2500.,1.,0,500.,200.}};
constexpr FOrbit Thermals[]={{-5200.,0.,2300.,1.,2,700.,4300.},{5600.,1800.,2900.,-1.,1,3400.,700.}};
constexpr FOrbit GrandRound[]={{-62000.,18000.,42000.,1.,0,0.,0.},{52000.,-8000.,38000.,1.,0,0.,0.}};

// Every breed is told as a change to the tern. For the wing these are scales: the bones inside and outside the
// wrist, the chord at the shoulder and at the tip, then the length and the splay of the primaries.
struct FWing{double Arm,Hand,Deep,Slim,Quill,Splay;};
// Scales for the trunk, the skull and the girth of the bill. The rest are cm, and degrees for Droop. Plume is the
// length of a crest, for the few that wear one.
struct FBody{double Long,Stout,Neck,Throat,Droop,Head,Bill,Hook,Girth,Plume=0.;};
// Length, half width and fork in cm, and degrees of twist in a hard turn. Then the pair that trails behind, with
// Link cm to each of its links: limp ones are streamers on the outer feathers, stiff ones are legs.
struct FTail{double Length,Fan,Fork,Twist,Link,Broad;bool Limp;};
// Beats a second, how far the wings swing and fold, how sharply they flick up, beats to a bout, seconds between bouts.
struct FBeat{double Rate,Depth,Fold,Snap;int Beats;double Rest;};
// The company it keeps, and how far and how fast it wanders there. Then the route, its scale, cm a second,
// the height and period of its bounding, and the least height it flies at anywhere.
struct FHabit
{
    TConstArrayView<FSeat> Seats;
    double Weave,Sway;
    TConstArrayView<FOrbit> Tour;
    double Roam,Pace,Swell,Period,Sky;
};
struct FDress
{
    uint32 Crown,Cheek,Mask,Nape,Back,Belly,Bill;
    uint32 Cover,Flight,Tip,Lining,Under,Dark; // coverts, flight feathers and wingtip, above and then below
    uint32 Tail,Band,Shank,Wisp;               // the tail and its end, then the root and tip of what trails behind
};
struct FBreed
{
    FWing Wing;
    FBody Body;
    FTail Tail;
    FPose Cruise,Soar;
    FBeat Beat;
    FHabit Habit;
    double Span; // wingtip to wingtip in a cruise glide, cm
    FDress Dress;
    bool Lantern=false;
};

const FBreed Breeds[]={
    // Tea terraces: scythe winged swallows in a tight, bounding burst.
    {{.6,.95,.82,.72,1.1,.7},{.74,.8,4.,4.,0.,.9,3.2,.5,.8},{19.,3.6,11.,10.,5.,1.,true},
        {{8.,-14.,2.},{-10.,44.,.25}},{{7.,-6.,0.},{-5.,26.,.7}},
        {3.1,.92,1.1,0.,5,3.1},{Burst,.6,1.5,Clover,1.,1250.,80.,2.7,0.},170.,
        {0xff8a52,0xffd9a8,0x1b2347,0x2b3f78,0x2f4c8c,0xffe9cc,0x2a2540,
            0x35569a,0x24315f,0x1b2347,0xffe2bd,0x8a7f9e,0x3c3a66,0x24315f,0x2f4c8c,0x24315f,0x1b2347}},
    // Snow peaks: a pair of golden headed eagles on broad, fingered wings.
    {{1.1,.8,1.75,2.2,1.15,1.5},{1.05,1.2,7.,5.2,0.,1.05,7.5,4.,1.55},{23.,8.5,-2.5,10.,2.2,1.,false},
        {{7.,3.,0.},{-5.,10.,1.}},{{9.,5.,0.},{-6.,5.,1.1}},
        {1.35,.75,.8,0.,4,12.},{Pair,.1,.25,Thermals,1.,930.,0.,1.,0.},340.,
        {0xffc878,0xe8b878,0x2a2233,0xf0b860,0x5a4350,0x8a6a64,0xf2b33d,
            0x7d5f5c,0x4a3a4a,0x2a2540,0xc79a7c,0xd9c2b4,0x3b324c,0xf4ead9,0x3b3046,0xe0a040,0xe0a040}},
    // Blossom woods: small round winged birds drawing silk ribbons as long as their wings are wide.
    {{.75,.75,1.2,1.45,.8,1.1},{.8,.88,5.,4.1,0.,.95,4.5,1.,.9,5.5},{17.,3.8,2.,10.,27.,2.7,true},
        {{10.,-7.,0.},{-3.,20.,.95}},{{9.,-2.,0.},{-2.,12.,1.05}},
        {2.4,1.05,.9,0.,4,3.4},{Trio,.35,.7,Clover,.9,800.,75.,3.2,0.},205.,
        {0x17566a,0x1f6f78,0x10263f,0x2f9a98,0xf7c6cf,0xfff1e6,0xffb24d,
            0xf2a3b4,0x2f8f98,0x1b5a6c,0xffe1dc,0xffb9c0,0x4a7d8c,0xfff1e6,0xf2a3b4,0xff8fa0,0xffc45c}},
    // Maple woods: bronze geese passing over in a vee.
    {{.95,.95,1.25,1.25,.9,.9},{1.15,1.32,19.,3.1,2.,.92,6.5,.8,1.25},{13.,5.2,-.5,10.,2.2,1.,false},
        {{6.,-6.,0.},{-2.,20.,.45}},{{6.,-2.,0.},{-2.,14.,.8}},
        {2.2,.72,.7,0.,13,7.9},{Vee,.06,.4,Passage,1.35,1180.,45.,9.,0.},265.,
        {0x3a2c3c,0xffe6c4,0x1f1a30,0x5a3c3c,0x9a6a50,0xffe0b8,0xff9a48,
            0xc08a62,0x5c4350,0x2f2840,0xe8b98c,0xb08a80,0x4c4058,0x3a2f44,0xf7e6cf,0x2f2840,0x2f2840}},
    // Desert mesas: fork tailed kites that steer with a twist of the tail.
    {{1.05,.95,1.35,1.7,1.1,1.35},{1.,1.05,7.,4.7,0.,.98,6.5,3.2,1.2},{27.,6.5,8.,26.,2.2,1.,false},
        {{8.,-7.,0.},{-9.,23.,.95}},{{7.,-3.,0.},{-7.,16.,1.05}},
        {1.5,.75,.9,0.,3,10.},{Pair,.1,.3,Thermals,.95,900.,0.,1.,0.},300.,
        {0xffe3b0,0xffd9a0,0x35263a,0xf2b878,0xb86a40,0xe08a4e,0xf2a83c,
            0xc9793f,0x6a3f42,0x2c2238,0xe8995a,0xf6dcb8,0x3a2b40,0xd9733a,0xe8894a,0xe0a040,0xe0a040}},
    // Golden downs: two albatrosses trading height for speed on the sea wind.
    {{1.75,1.2,.95,.95,.95,.6},{1.15,1.25,8.,4.8,0.,1.1,13.,3.,1.25},{11.,5.,-1.,10.,2.2,1.,false},
        {{6.,-10.,1.},{-7.,19.,.2}},{{5.,-7.,0.},{-6.,15.,.4}},
        {1.05,.5,.5,0.,3,15.},{Wingmen,.12,.3,Eight,2.2,1450.,320.,8.5,0.},370.,
        {0xfff0d0,0xfff6e8,0x3a3d58,0xffe2a8,0xf2efe9,0xfff3e0,0xffa27a,
            0x3f4a70,0x2c3358,0x1d2340,0xfff2dc,0xf0dcc8,0x2a2e50,0xf2efe9,0x2c3358,0xe8b48c,0xe8b48c}},
    // Salt flats: coral flamingos in single file, as long as they are wide.
    {{1.05,1.,1.1,1.25,.85,.9},{.95,.95,50.,1.7,5.,.78,8.5,6.5,1.7},{9.,4.,-1.,10.,14.,1.,false},
        {{6.,-4.,0.},{-1.,13.,.6}},{{6.,-1.,0.},{-1.,9.,.9}},
        {1.9,.68,.65,0.,11,7.8},{File,.07,.5,Passage,1.1,980.,30.,6.,0.},285.,
        {0xffb9b4,0xffd3c8,0x3a2540,0xff9d9a,0xff9088,0xffc4b8,0xff8f96,
            0xff5f6a,0x2a2440,0x2a2440,0xff7f78,0x4a3a58,0x3a3050,0xff9d94,0xffb9a8,0xff7a72,0xff6a66}},
    // Moonlit marsh: white cranes in a slanting line, slow down and quick up.
    {{1.25,1.05,1.5,1.7,1.,1.25},{1.2,1.12,40.,2.2,4.,.82,14.,.6,.9},{15.,5.5,-1.,10.,11.,1.,false},
        {{8.,-4.,0.},{-2.,12.,.95}},{{6.,0.,0.},{-3.,7.,1.05}},
        {1.25,.92,.8,.22,6,9.},{Echelon,.08,.3,Oval,1.,880.,0.,1.,0.},330.,
        {0xe8483c,0x2a2844,0x1d1c34,0xfbf3ea,0xf4efe8,0xfff4e6,0xd9c08a,
            0xfbf6ee,0x23233f,0xf6f0e6,0xfff2e0,0x3c3858,0xf0dccb,0xf4efe8,0xe6e2ea,0x3a3550,0x2a2740}},
    // The whole coast: terns with ink tips and coral streamers.
    {{1.,1.,1.,1.,1.,1.},{1.,1.,7.,4.6,0.,1.,10.,1.6,1.,3.},{21.,4.6,9.,10.,12.5,1.,true},
        {{9.,-11.,1.},{-4.,27.,.75}},{{6.5,-3.,0.},{-2.,13.,1.}},
        {1.72,1.,1.,0.,3,6.6},{Loose,.15,.31,Eight,1.,800.,0.,1.,0.},250.,
        {0xffbf57,0xfff3df,0x1f2547,0xf6d9a8,0xaebbd8,0xffefd6,0xff7038,
            0xaebbd8,0xfff3df,0x1f2547,0xffefd6,0xffcf98,0x5a5480,0xfff3df,0xdde2ea,0xfff3df,0xff7038}},
    // One old crane, high over everything, forever carrying a lit lantern round the island.
    {{1.25,1.05,1.5,1.7,1.,1.25},{1.2,1.12,40.,2.2,4.,.82,14.,.6,.9},{15.,5.5,-1.,10.,11.,1.,false},
        {{8.,-4.,0.},{-2.,12.,.95}},{{6.,0.,0.},{-3.,7.,1.05}},
        {.62,.85,.8,.22,5,14.},{Alone,.05,.12,GrandRound,1.,1050.,120.,19.,15500.},640.,
        {0xffb347,0xf3ecf6,0x4a3d66,0xe6dcf2,0xf4f0fa,0xfff3e4,0xe8b860,
            0xf1ecf8,0xb9a8d6,0x6f5f9a,0xfff0dc,0xd8c6e8,0x8a78b0,0xf4f0fa,0xcbbbe2,0x6a5a86,0x5a4a78},true}};
static_assert(UE_ARRAY_COUNT(Breeds)==Lamplighter+1,"Every species needs its row, in the order of ESpecies");

static C Mix(const C& A,const C& B,double T){return FMath::Lerp(A,B,float(T));}
/** The same tint, darker or lighter. Its glow stays as it was. */
static C Dim(const C& A,double K){return C(float(A.R*K),float(A.G*K),float(A.B*K),A.A);}

static FPose Blend(const FPose& A,const FPose& B,double T)
{
    return {FMath::Lerp(A.Stroke,B.Stroke,T),FMath::Lerp(A.Plan,B.Plan,T)};
}

/** First year plumage: the same markings under a warm wash. */
static C Downy(const C& Tint)
{
    const float Tone=Tint.GetLuminance();
    return Mix(Tint,C(1.02f*Tone+.03f,.74f*Tone+.02f,.46f*Tone+.012f,Tint.A),.55);
}

/** Repeatable noise for choices that change from one bout of flapping to the next. */
static double Lot(int A,int B)
{
    uint32 H=uint32(A)*374761393u+uint32(B)*668265263u;
    H=(H^(H>>13))*1274126177u;
    return double(H^(H>>16))/4294967296.;
}

/** A rigid joint. On a wing X faces the leading edge, Y runs out to the tip and Z leaves the upper surface. */
struct FBone
{
    V At=V::ZeroVector,X=V::ForwardVector,Y=V::RightVector,Z=V::UpVector;
    V Rotate(const V& Offset) const {return X*Offset.X+Y*Offset.Y+Z*Offset.Z;}
    V Point(const V& Offset) const {return At+Rotate(Offset);}
    V Resolve(const V& Direction) const {return V(Direction|X,Direction|Y,Direction|Z);}
};

static FBone Joint(const V& At,const FQuat& Q)
{
    return {At,Q.GetAxisX(),Q.GetAxisY(),Q.GetAxisZ()};
}

/** One instant of one bird. Angles are degrees, and lengths are at the size of the model. */
struct FStance
{
    FPose Wings;
    double Flex=6.;             // upward bow of the primaries under load
    double Lean=0.;             // -1 is a hard left turn and 1 a hard right
    double Fan=6.;              // half angle of the tail
    double Poise=0.;            // how far a long neck lifts the head against the heave of the body
    FRotator Gaze=FRotator::ZeroRotator,Tail=FRotator::ZeroRotator;
    V Wave[2][Links];           // drift of whatever trails from the tail
    V Hang=-V::UpVector;        // the way a lantern swings from the bill

    FStance()
    {
        for(auto& Side:Wave)for(V& Drift:Side)Drift=V::ZeroVector;
    }
};

static void SpreadWing(const FBreed& Breed,const FStance& Stance,double Hand,FBone* Bone)
{
    const FWing& Shape=Breed.Wing;
    const auto Reach=[&Shape](int J)
    {
        return FMath::Min(StationAt[J],35.)*Shape.Arm+FMath::Max(StationAt[J]-35.,0.)*Shape.Hand;
    };
    // The wing on the inside of a turn draws in a little.
    const double Inside=FMath::Max(0.,Hand*Stance.Lean);
    const double Arm=Stance.Wings.Stroke.X-2.5*Inside,Tip=Arm+Stance.Wings.Stroke.Y;
    const double Fold=Stance.Wings.Plan.Y+8.*Inside,Crank=.34*Fold;
    for(int J=0;J<Stations;++J)
    {
        // A raised upper arm, a forearm reaching ahead and a hand swept back draw the seabird's M.
        const double Elbow=FMath::SmoothStep(9.,23.,StationAt[J]),Wrist=FMath::SmoothStep(27.,43.,StationAt[J]);
        const double Lift=FMath::DegreesToRadians(FMath::Lerp(FMath::Lerp(Arm+6.,Arm-2.,Elbow),Tip,Wrist));
        const double Sweep=FMath::DegreesToRadians(
            FMath::Lerp(Stance.Wings.Plan.X+FMath::Lerp(.9*Crank,-Crank,Elbow),Fold,Wrist));
        const double Twist=FMath::DegreesToRadians(FMath::Lerp(-3.,Stance.Wings.Stroke.Z,StationAt[J]/StationAt[Stations-1]));
        const double SinS=sin(Sweep),CosS=cos(Sweep),SinL=sin(Lift),CosL=cos(Lift);
        const V Chord(CosS,Hand*SinS,0.),Top(SinS*SinL,-Hand*CosS*SinL,CosL);
        FBone& Here=Bone[J];
        Here.X=Chord*cos(Twist)-Top*sin(Twist);
        Here.Y=V(-SinS*CosL,Hand*CosS*CosL,SinL);
        Here.Z=Top*cos(Twist)+Chord*sin(Twist);
        // A deep wing is set further back, so its leading edge still meets the breast.
        if(J)Here.At=Bone[J-1].At+(Bone[J-1].Y+Here.Y)*(.5*(Reach(J)-Reach(J-1)));
        else Here.At=V(2.*Breed.Body.Long-3.*(Shape.Deep-1.),3.2*Breed.Body.Stout*Hand,3.2*Breed.Body.Stout);
    }

    // Each primary is a chain of three joints that bows further toward its tip.
    static constexpr double Bend[]={.3,1.,1.9},Part[]={0.,.46,.38};
    const double Open=(.34+.66*Stance.Wings.Plan.Z)*Shape.Splay;
    for(int J=0;J<Quills;++J)
    {
        const FQuill& Quill=Primaries[J];
        const FBone& Root=Bone[Quill.Station];
        const double Splay=FMath::DegreesToRadians(7.+(Quill.Splay-7.)*Open);
        const V Out=Root.Y*cos(Splay)-Root.X*sin(Splay),Lead=Root.X*cos(Splay)+Root.Y*sin(Splay);
        FBone* Node=Bone+Stations+J*3;
        V At=Root.Point(V(Quill.Chord*Shape.Slim,Quill.Out,-.15-.1*(Quills-1-J)));
        for(int K=0;K<3;++K)
        {
            const double Bow=FMath::DegreesToRadians(Stance.Flex*Shape.Splay*(.7+.12*J)*Bend[K]);
            Node[K].X=Lead;
            Node[K].Y=Out*cos(Bow)+Root.Z*sin(Bow);
            Node[K].Z=Root.Z*cos(Bow)-Out*sin(Bow);
            if(K)At+=(Node[K-1].Y+Node[K].Y)*(.5*Quill.Length*Shape.Quill*Part[K]);
            Node[K].At=At;
        }
    }
}

static void Articulate(const FBreed& Breed,const FStance& Stance,FBone* Bones)
{
    const FBody& Body=Breed.Body;
    const FTail& Tail=Breed.Tail;
    // A short neck turns with the head. A long one leaves most of the turning to it.
    const double Supple=FMath::Min(1.,14./Body.Neck);
    const V Vertebra(.5*Body.Neck,0.,.75+.5*Stance.Poise);
    Bones[Trunk]=FBone();
    Bones[Neck]=Joint(V(12.5*Body.Long,0.,.5*Body.Stout),
        (Stance.Gaze*(.35*Supple)+FRotator(-Body.Droop,0.,0.)).Quaternion());
    Bones[Nape]=Joint(Bones[Neck].Point(Vertebra),(Stance.Gaze*(.7*Supple)+FRotator(-.2*Body.Droop,0.,0.)).Quaternion());
    Bones[Skull]=Joint(Bones[Nape].Point(Vertebra),Stance.Gaze.Quaternion());
    Bones[Rump]=Joint(V(-21.5*Body.Long,0.,.9*Body.Stout),Stance.Tail.Quaternion());

    const FBone& Root=Bones[Rump];
    const double Fan=FMath::DegreesToRadians(Stance.Fan);
    for(int Side=0;Side<2;++Side)
    {
        const double Hand=Side?-1.:1.;
        SpreadWing(Breed,Stance,Hand,Bones+Wing+Side*WingBones);

        FBone& Blade=Bones[Rudder+Side];
        Blade.At=Root.At;
        Blade.X=Root.X*cos(Fan)-Root.Y*(Hand*sin(Fan));
        Blade.Y=Root.Y*cos(Fan)+Root.X*(Hand*sin(Fan));
        Blade.Z=Root.Z;

        // A streamer leaves along its tail feather, then gives in to the airflow. Legs stay straight.
        const V Along=Tail.Limp?Blade.X:Root.X;
        V At=Tail.Limp?Blade.Point(V(-.83*Tail.Length,.83*Tail.Fan*Hand,0.)):Root.Point(V(0.,1.7*Hand,-1.6));
        for(int J=0;J<Links;++J)
        {
            const double Give=Tail.Limp?.8*J/(Links-1):0.;
            FBone& Link=Bones[Trail+Side*Links+J];
            Link.X=(Along*(1.-Give)+V(Give,0.,0.)).GetSafeNormal();
            Link.Y=(V::UpVector^Link.X).GetSafeNormal();
            Link.Z=Link.X^Link.Y;
            Link.At=At+Stance.Wave[Side][J];
            At-=Link.X*Tail.Link;
        }
    }

    FBone& Cord=Bones[Lamp]; // from the tip of the bill
    Cord.At=Bones[Skull].Point(V(10.*Body.Head+Body.Bill,0.,-.05*Body.Head-Body.Hook));
    Cord.Z=-Stance.Hang;
    Cord.Y=(Cord.Z^V::ForwardVector).GetSafeNormal();
    Cord.X=Cord.Y^Cord.Z;
}

struct FKnot{V At,Normal;int Bone;};
struct FModel
{
    TArray<FKnot> Knots;
    TArray<int> Faces;
    TArray<C> Tints;
    TArray<FVector2D> Finish;
    double Width=1.; // wingtip to wingtip on the resting skeleton
};

/** Models one bird on its resting skeleton, a cruise glide. Every vertex follows a single joint. */
struct FSculptor
{
    const FBreed& Breed;
    C Ground;              // tint of the light thrown up from below
    V Flame=V::ZeroVector; // heart of the lantern
    FModel Model;
    FBone Rest[BoneCount];
    TArray<V> P,N;

    FSculptor(const FBreed& Kind,const C& Glow):Breed(Kind),Ground(Glow) {}

    // Alpha is the enamel's glow, so every tint sets it. Undersides keep a little, as if sun came through.
    static C Topside(uint32 Hex){return Reef::Dye(Hex,.004f);}
    C Underside(uint32 Hex,float Shine=.07f) const
    {
        const C Tint=Reef::Dye(Hex,Shine);
        return Mix(Tint,Tint*Ground,.3);
    }

    int Add(int Bone,const V& At,const C& Tint,double Rough=.64)
    {
        P.Add(Rest[Bone].Point(At));
        N.Add(V::ZeroVector);
        Model.Tints.Add(Tint);
        Model.Finish.Emplace(Rough,0.);
        return Model.Knots.Add({At,V::ZeroVector,Bone});
    }
    /** Winds the triangle clockwise as seen from outside, so mirrored wings need no special case. */
    void Face(int A,int B,int D,const V& Outward)
    {
        V Area=(P[B]-P[A])^(P[D]-P[A]);
        const bool Front=(Area|Outward)>0.;
        if(!Front)Area=-Area;
        Model.Faces.Add(A);
        Model.Faces.Add(Front?D:B);
        Model.Faces.Add(Front?B:D);
        N[A]+=Area;
        N[B]+=Area;
        N[D]+=Area;
    }
    void Patch(int A,int B,int D,int E,const V& Outward)
    {
        Face(A,B,D,Outward);
        Face(A,D,E,Outward);
    }

    /** Hoops count from the rump to the brow. Up runs from -1 at the keel to 1 along the spine. */
    C Coat(int Hoop,double Up) const
    {
        const FDress& Dress=Breed.Dress;
        if(Hoop>7)return Topside(Hoop==9 && FMath::Abs(Up)<.1?Dress.Mask:Up>.5?Dress.Crown:Dress.Cheek);
        if(Hoop>4)return Mix(Topside(Dress.Cheek),Topside(Dress.Nape),FMath::SmoothStep(-.2,.8,Up));
        const C Mantle=Hoop?Topside(Dress.Back):Mix(Topside(Dress.Back),Topside(Dress.Tail),.7);
        return Mix(Underside(Dress.Belly),Mantle,FMath::SmoothStep(-.35,.75,Up));
    }

    void AddBody()
    {
        const FBody& Body=Breed.Body;
        const double L=Body.Long,S=Body.Stout,H=Body.Head,T=Body.Throat,Collar=FMath::Lerp(6.*S,T,.45);
        const double Sag=.035*FMath::Max(0.,Body.Neck-12.); // a long neck hangs a little between its joints
        const struct{int Bone;double X,Z,Wide,Tall;} Hoops[]={
            {Trunk,-22.*L,.9*S,1.9*S,1.3*S},{Trunk,-14.*L,.5*S,4.2*S,3.4*S},{Trunk,-5.*L,0.,6.3*S,5.6*S},
            {Trunk,4.*L,-.3*S,7.*S,6.6*S},{Trunk,11.5*L,0.,6.*S,6.*S},
            {Neck,.3*Body.Neck,-.4*Sag,Collar,Collar},{Nape,.1*Body.Neck,-Sag,T,T},{Skull,0.,0.,T,T},
            {Skull,2.*H,.4*H,4.35*H,4.4*H},{Skull,6.1*H,.7*H,3.8*H,3.7*H},{Skull,9.7*H,.2*H,2.3*H,2.1*H}};
        constexpr int Around=8;
        const int Stern=Add(Trunk,V(-26.5*L,0.,S),Topside(Breed.Dress.Tail));
        int Last=INDEX_NONE;
        for(int J=0;J<UE_ARRAY_COUNT(Hoops);++J)
        {
            const auto& Hoop=Hoops[J];
            const int First=Model.Knots.Num();
            for(int K=0;K<Around;++K)
            {
                const double A=UE_DOUBLE_TWO_PI*K/Around;
                Add(Hoop.Bone,V(Hoop.X,Hoop.Wide*cos(A),Hoop.Z+Hoop.Tall*sin(A)),Coat(J,sin(A)));
            }
            for(int K=0;K<Around;++K)
            {
                const int Next=(K+1)%Around;
                const double A=UE_DOUBLE_TWO_PI*(K+.5)/Around;
                const V Out=Rest[Hoop.Bone].Rotate(V(0.,cos(A),sin(A)));
                if(Last<0)Face(Stern,First+K,First+Next,Out);
                else Patch(Last+K,Last+Next,First+Next,First+K,Out);
            }
            Last=First;
        }
        const int Brow=Add(Skull,V(11.5*H,0.,.1*H),Topside(Breed.Dress.Cheek));
        for(int K=0;K<Around;++K)
        {
            const double A=UE_DOUBLE_TWO_PI*(K+.5)/Around;
            Face(Last+K,Last+(K+1)%Around,Brow,Rest[Skull].Rotate(V(0.,cos(A),sin(A))));
        }
    }

    /** A ridge along the top, a dark line down either side where the bill opens, and a flat underside. One with a hook
        runs almost straight to begin with and then turns down. The lantern hangs from its point. */
    void AddBill()
    {
        constexpr int Around=5;
        static constexpr double Section[Around][2]={{0.,1.},{1.,.1},{.62,-.9},{-.62,-.9},{-1.,.1}};
        static constexpr double Ink[Around]={1.06,.7,.86,.86,.7};
        // How far along each row stands, then its half width and half height. The first is let deep into the face, so
        // that even a heavy bill shows no gap behind the chin.
        static constexpr double Rows[][3]={{0.,1.55,1.25},{.42,1.02,.92},{.78,.54,.52}};
        const FBody& Body=Breed.Body;
        const double Base=10.*Body.Head,Drop=-.05*Body.Head,Girth=Body.Girth*Body.Head;
        const C Horn=Topside(Breed.Dress.Bill),Point=Mix(Horn,Topside(Breed.Dress.Mask),.4);
        const int First=Model.Knots.Num();
        for(const auto& Row:Rows)
        {
            const double X=Row[0]>0.?Base+Row[0]*Body.Bill:7.6*Body.Head;
            for(int K=0;K<Around;++K)
                Add(Skull,V(X,Row[1]*Girth*Section[K][0],
                    Drop-Body.Hook*FMath::Pow(Row[0],2.3)+Row[2]*Girth*Section[K][1]),
                    Dim(Mix(Horn,Point,Row[0]*Row[0]),Ink[K]),.34);
        }
        const int Tip=Add(Skull,V(Base+Body.Bill,0.,Drop-Body.Hook),Point,.34);
        for(int K=0;K<Around;++K)
        {
            const int Next=(K+1)%Around;
            const V Out=Rest[Skull].Rotate(V(0.,Section[K][0]+Section[Next][0],Section[K][1]+Section[Next][1]));
            for(int Row=First;Row<First+2*Around;Row+=Around)
                Patch(Row+K,Row+Next,Row+Around+Next,Row+Around+K,Out);
            Face(First+2*Around+K,First+2*Around+Next,Tip,Out);
        }
    }

    /** A glossy eye let into either side of the skull, in the mask. It takes the colour of the bill. */
    void AddEyes()
    {
        constexpr int Around=5;
        const double H=Breed.Body.Head;
        const C Iris=Mix(Topside(Breed.Dress.Bill),Topside(Breed.Dress.Mask),.3),Pupil=Topside(0x100d18);
        for(const double Hand:{1.,-1.})
        {
            // Every skull is the same but for its size, and this is how the cheek lies at that spot.
            const V Heart=V(6.5,3.33*Hand,1.35)*H,Out(.36,.855*Hand,.37);
            const V Fore(.921,-.388*Hand,0.),Rise(-.144,-.341*Hand,.927);
            const int First=Model.Knots.Num();
            for(int K=0;K<Around;++K)
            {
                const double A=UE_DOUBLE_TWO_PI*K/Around;
                Add(Skull,Heart+(Fore*cos(A)+Rise*sin(A))*(.9*H)-Out*(.15*H),Iris,.2);
            }
            const int Lens=Add(Skull,Heart+Out*(.45*H),Pupil,.06);
            for(int K=0;K<Around;++K)Face(First+K,First+(K+1)%Around,Lens,Rest[Skull].Rotate(Out));
        }
    }

    /** A crest sweeps back and up from the crown. */
    void AddCrest()
    {
        const double Long=Breed.Body.Plume,H=Breed.Body.Head;
        if(Long<=0.)return;
        const C Root=Topside(Breed.Dress.Crown),End=Mix(Root,Topside(Breed.Dress.Nape),.5);
        const double Rows[2][4]={ // x, z, half width, half height
            {3.6*H,3.9*H,1.7*H,H},{3.6*H-.55*Long,4.5*H+.3*Long,1.1*H,.55*H}};
        const int First=Model.Knots.Num();
        for(const auto& Row:Rows)
            for(int K=0;K<4;++K)
            {
                const double A=UE_DOUBLE_HALF_PI*K;
                Add(Skull,V(Row[0],Row[2]*cos(A),Row[1]+Row[3]*sin(A)),K==3?Dim(Root,.7):Root);
            }
        const int Tip=Add(Skull,V(3.6*H-1.15*Long,0.,4.4*H+.52*Long),End);
        for(int K=0;K<4;++K)
        {
            const int Next=(K+1)%4;
            const double A=UE_DOUBLE_HALF_PI*(K+.5);
            const V Out=Rest[Skull].Rotate(V(0.,cos(A),sin(A)));
            Patch(First+K,First+Next,First+4+Next,First+4+K,Out);
            Face(First+4+K,First+4+Next,Tip,Out);
        }
    }

    void AddWing(int Side)
    {
        // The trailing edge is notched between these stations, clear of the body and of the primaries.
        constexpr int FirstGap=2,Secondaries=4;
        static constexpr double Lead[Stations]={9.2,9.3,8.9,8.2,7.4,6.,4.5,2.8};
        static constexpr double Rear[Stations]={10.5,11.6,12.,11.3,10.,8.2,6.2,4.};
        static constexpr double Loft[Stations]={2.,1.9,1.6,1.3,1.05,.8,.55,.35};
        const FWing& Shape=Breed.Wing;
        const FDress& Dress=Breed.Dress;
        const int Root=Wing+Side*WingBones;
        double Chord[Stations];
        for(int J=0;J<Stations;++J)Chord[J]=FMath::Lerp(Shape.Deep,Shape.Slim,StationAt[J]/StationAt[Stations-1]);
        const int Skins[]={Model.Knots.Num(),Model.Knots.Num()+Stations*4+Secondaries}; // the first knot of each
        for(const double Skin:{1.,-1.}) // the upper surface, then the lit underside
        {
            const bool Upper=Skin>0.;
            const C Front=Upper?Topside(Dress.Cover):Underside(Dress.Lining);
            const C Back=Upper?Topside(Dress.Flight):Underside(Dress.Under);
            const C End=Upper?Topside(Dress.Tip):Underside(Dress.Dark,.035f);
            const auto Ink=[Upper](double At){return (Upper?1.:.7)*FMath::SmoothStep(33.,58.,At);};
            const int First=Skins[Upper?0:1];
            for(int J=0;J<Stations;++J)
            {
                // Coverts run to the crest and flight feathers on from it. The crest is there twice, once in
                // each colour, so the line between them stays crisp. Coverts are palest along their edge, and
                // the flight feathers lie in their shadow. The innermost of those is tucked into the rump.
                const double Dark=Ink(StationAt[J]),Tip=J>0 && J<=FirstGap+Secondaries-1?1.035:1.;
                const V Crest(.22*Chord[J]*Lead[J],0.,(Upper?1.:-.25)*Loft[J]);
                Add(Root+J,V(Chord[J]*Lead[J],0.,0.),Mix(Front,End,Dark));
                Add(Root+J,Crest,Dim(Mix(Front,End,Dark),Upper?1.1:1.05));
                Add(Root+J,Crest,Dim(Mix(Back,End,Dark),Upper?.8:.9));
                Add(Root+J,V(-Chord[J]*Rear[J]*Tip,J?0.:-1.2*Shape.Deep,-.3*Loft[J]),Mix(Back,End,.9*Dark));
            }
            // The gaps between the tips of the secondaries. Each one goes with the outer of its two joints, as the
            // edge there does when the wing folds, so it never crosses its neighbours.
            for(int J=FirstGap;J<FirstGap+Secondaries;++J)
            {
                constexpr double T=.6;
                const double Back0=Chord[J-1]*Rear[J-1],Back1=Chord[J]*Rear[J];
                Add(Root+J,V(-.84*FMath::Lerp(Back0,Back1,T),(T-1.)*V::Dist(Rest[Root+J-1].At,Rest[Root+J].At),
                    -.3*FMath::Lerp(Loft[J-1],Loft[J],T)),
                    Dim(Mix(Back,End,.9*Ink(FMath::Lerp(StationAt[J-1],StationAt[J],T))),Upper?.66:.8));
            }
            for(int J=1;J<Stations;++J)
            {
                const int A=First+(J-1)*4,Gap=First+Stations*4+J-FirstGap;
                const V Out=Rest[Root+J].Z*Skin;
                Patch(A,A+1,A+5,A+4,Out);
                if(J<FirstGap || J>=FirstGap+Secondaries)
                {
                    Patch(A+2,A+3,A+7,A+6,Out);
                    continue;
                }
                Face(A+2,A+3,Gap,Out);
                Face(A+2,Gap,A+6,Out);
                Face(A+6,Gap,A+7,Out);
            }
            for(int J=0;J<Stations;++J)
            {
                const int A=First+J*4+1;
                const V Shared=N[A]+N[A+1];
                N[A]=N[A+1]=Shared;
            }
        }
        // Light runs on round the leading edge from one skin to the other instead of breaking there.
        for(int J=0;J<Stations;++J)
        {
            V& Above=N[Skins[0]+J*4];
            V& Below=N[Skins[1]+J*4];
            const V Up=Above.GetSafeNormal(),Down=Below.GetSafeNormal(),Round=(Up+Down).GetSafeNormal();
            Above=Round+Up*.6;
            Below=Round+Down*.6;
        }
        // The first station lies inside the body. Its light turns toward the flank, so that where the wing comes out
        // the two read as one skin.
        for(const int First:Skins)
            for(int K=0;K<4;++K)
                N[First+K]=N[First+K].GetSafeNormal()+Rest[Trunk].Y*(Side?-2.:2.);

        // Broad hands end in blunter fingers. The last point of a feather stays where it is, since the reach of the
        // outer one is what sets the size of the whole bird.
        const double Vane=.5+.5*Shape.Slim,Blunt=.055*FMath::Clamp(Shape.Slim-.8,0.,1.);
        for(int J=0;J<Quills;++J)
        {
            const int Bone=Root+Stations+J*3;
            const double Outer=double(J)/(Quills-1),Length=Primaries[J].Length*Shape.Quill;
            for(const double Skin:{1.,-1.})
            {
                const bool Upper=Skin>0.;
                const C Web=Upper?Topside(Dress.Tip):Underside(Dress.Dark,.035f);
                const C Shaft=Mix(Upper?Topside(Dress.Cover):Underside(Dress.Lining),Web,.6+.35*Outer);
                const C Edge=Mix(Web,Shaft,.3); // the broad side of a feather is paler, so each shows against the next
                const int First=Model.Knots.Num();
                Add(Bone,V(1.6*Vane,-1.5,0.),Shaft,.5);
                Add(Bone,V(-2.1*Vane,-1.5,0.),Shaft,.5);
                Add(Bone+1,V(2.8*Vane,0.,0.),Web,.5);
                Add(Bone+1,V(-3.5*Vane,0.,0.),Edge,.5);
                Add(Bone+2,V(2.*Vane,Blunt*Length,0.),Web,.5);
                Add(Bone+2,V(-2.9*Vane,Blunt*Length,0.),Edge,.5);
                Add(Bone+2,V(-.5*Vane,.16*Length,0.),Mix(Web,Shaft,.4),.5);
                const V Out=Rest[Bone+1].Z*Skin;
                Patch(First,First+1,First+3,First+2,Out);
                Patch(First+2,First+3,First+5,First+4,Out);
                Face(First+4,First+5,First+6,Out);
                // The vane is flat, but it is lit as if it curved away from the shaft on either side.
                for(int K=0;K<6;++K)
                    N[First+K]=N[First+K].GetSafeNormal()+Rest[Bone+K/2].X*(K&1?-.3:.34);
            }
        }
    }

    void AddTail(int Side)
    {
        const FTail& Tail=Breed.Tail;
        const FDress& Dress=Breed.Dress;
        const double Hand=Side?-1.:1.,Shim=.05*Hand; // the halves overlap down the middle
        // Forked tails end on the outer feathers. Rounded ones reach furthest in the middle, and overlap by enough
        // to stay whole when they are fanned.
        const double Middle=Tail.Length-Tail.Fork,Inner=Tail.Fan*FMath::Clamp(.1*Tail.Fork-.9,-1.,.1);
        const double Outline[6][2]={{2.,-.9},{2.,1.4+.2*Tail.Fan},
            {-.5*FMath::Min(Tail.Length,Middle),.45*Inner},{-.5*Tail.Length,1.3+.6*Tail.Fan},
            {-Middle,Inner},{-Tail.Length,Tail.Fan}};
        // Three feathers show along the end of each half: how far across a point lies, and how far it is drawn in.
        const double Nick=.5+.07*Tail.Length;
        const double Notches[3][2]={{.27,Nick},{.5,-.35*Nick},{.77,Nick}};
        const int Blade=Rudder+Side;
        for(const double Skin:{1.,-1.})
        {
            const bool Upper=Skin>0.;
            const C Base=Upper?Topside(Dress.Tail):Mix(Underside(Dress.Tail),Underside(Dress.Lining),.5);
            const C End=Upper?Topside(Dress.Band):Mix(Underside(Dress.Band),Underside(Dress.Under),.5);
            const int First=Model.Knots.Num();
            for(int K=0;K<6;++K)Add(Blade,V(Outline[K][0],Outline[K][1]*Hand,Shim),K<4?Base:End);
            for(int K=0;K<3;++K)
                Add(Blade,V(FMath::Lerp(-Middle,-Tail.Length,Notches[K][0])+Notches[K][1],
                    FMath::Lerp(Inner,Tail.Fan,Notches[K][0])*Hand,Shim),K==1?End:Dim(End,Upper?.7:.82));
            const V Out=Rest[Blade].Z*Skin;
            Patch(First,First+1,First+3,First+2,Out);
            Face(First+2,First+4,First+6,Out);
            Face(First+2,First+6,First+3,Out);
            Face(First+6,First+7,First+3,Out);
            Face(First+3,First+7,First+8,Out);
            Face(First+3,First+8,First+5,Out);
            // The outer feather curves away to its edge.
            for(int K=1;K<6;K+=2)N[First+K]=N[First+K].GetSafeNormal()+Rest[Blade].Y*(.35*Hand);
        }

        // Streamers and legs are slim three sided tubes, so they hold their line from every angle. A leg is thicker at
        // the joint and at the foot.
        static constexpr double Ribbon[Links]={1.3,1.15,.9,.65,.4},Leg[Links]={1.25,.9,1.08,.74,1.6};
        const double* Gauge=Tail.Limp?Ribbon:Leg;
        const C Shank=Topside(Dress.Shank),Wisp=Topside(Dress.Wisp);
        const int Chain=Trail+Side*Links,First=Model.Knots.Num();
        for(int J=0;J<Links;++J)
        {
            const C Tint=Mix(Shank,Wisp,double(J)/(Links-1));
            Add(Chain+J,V(0.,Tail.Broad*Gauge[J],-.2*Gauge[J]),Tint);
            Add(Chain+J,V(0.,-Tail.Broad*Gauge[J],-.2*Gauge[J]),Tint);
            Add(Chain+J,V(0.,0.,.5*Gauge[J]),Tint);
        }
        const int Tip=Add(Chain+Links-1,V(-.8*Tail.Link,0.,0.),Wisp);
        for(int J=0;J<Links;++J)
        {
            const int Ring=First+J*3;
            const V Core=(P[Ring]+P[Ring+1]+P[Ring+2])/3.;
            for(int K=0;K<3;++K)
            {
                const int A=Ring+K,B=Ring+(K+1)%3;
                const V Out=(P[A]+P[B])*.5-Core;
                if(J+1<Links)Patch(A,B,B+3,A+3,Out);
                else Face(A,B,Tip,Out);
            }
        }
    }

    /** A paper lantern as big as its bearer's breast, so it still reads from the ground. */
    void AddLantern()
    {
        constexpr int Around=12; // there is only ever one of them
        constexpr double Drop=15.; // length of the cord
        static constexpr double Rings[][3]={ // height, radius, and how brightly it is lit
            {-2.2,4.,0.},{-4.7,11.2,.5},{-14.4,15.5,1.},{-27.,15.5,1.},{-36.7,11.2,.5},{-39.2,4.,0.}};
        const FBone& Cord=Rest[Lamp];
        const C Rim=Reef::Dye(0x9c3b2c,.06f),Paper=Reef::Dye(0xffb650,.8f);
        const int Cap=Add(Lamp,V(0.,0.,-Drop),Rim),Tassel=Add(Lamp,V(0.,0.,-Drop-50.),Rim);
        int Last=INDEX_NONE;
        for(const auto& Ring:Rings)
        {
            const int First=Model.Knots.Num();
            for(int K=0;K<Around;++K)
            {
                const double A=UE_DOUBLE_TWO_PI*K/Around;
                Add(Lamp,V(Ring[1]*cos(A),Ring[1]*sin(A),Ring[0]-Drop),Mix(Rim,Paper,Ring[2]));
            }
            for(int K=0;K<Around;++K)
            {
                const int Next=(K+1)%Around;
                const double A=UE_DOUBLE_TWO_PI*(K+.5)/Around;
                if(Last<0)Face(Cap,First+K,First+Next,Cord.Z);
                else Patch(Last+K,Last+Next,First+Next,First+K,Cord.Rotate(V(cos(A),sin(A),0.)));
            }
            Last=First;
        }
        for(int K=0;K<Around;++K)
        {
            const double A=UE_DOUBLE_TWO_PI*(K+.5)/Around;
            Face(Last+K,Last+(K+1)%Around,Tassel,Cord.Rotate(V(cos(A),sin(A),0.)));
        }

        const int Top=Model.Knots.Num();
        for(const double Height:{0.,-Drop})
            for(int K=0;K<3;++K)
            {
                const double A=UE_DOUBLE_TWO_PI*K/3;
                Add(Lamp,V(.5*cos(A),.5*sin(A),Height),Rim);
            }
        for(int K=0;K<3;++K)
        {
            const int Next=(K+1)%3;
            const double A=UE_DOUBLE_TWO_PI*(K+.5)/3;
            Patch(Top+K,Top+Next,Top+3+Next,Top+3+K,Cord.Rotate(V(cos(A),sin(A),0.)));
        }
        Flame=Cord.Point(V(0.,0.,-Drop-20.7));
    }

    /** Paints the lantern's light on the plumage around it. */
    void Kindle()
    {
        const C Amber=Reef::Dye(0xffa23c,.3f);
        for(int K=0;K<P.Num();++K)
        {
            if(Model.Knots[K].Bone==Lamp)continue;
            const V Toward=Flame-P[K];
            const double Facing=.35+.65*FMath::Max(0.,Toward.GetSafeNormal()|N[K].GetSafeNormal());
            Model.Tints[K]=Mix(Model.Tints[K],Amber,.85*Facing*FMath::Exp(-Toward.Size()/60.));
        }
    }

    FModel Build()
    {
        FStance Glide;
        Glide.Wings=Breed.Cruise;
        Articulate(Breed,Glide,Rest);
        AddBody();
        AddBill();
        AddEyes();
        AddCrest();
        for(int Side=0;Side<2;++Side)
        {
            AddWing(Side);
            AddTail(Side);
        }
        if(Breed.Lantern)
        {
            AddLantern();
            Kindle();
        }
        for(int K=0;K<P.Num();++K)
        {
            FKnot& Knot=Model.Knots[K];
            Knot.Normal=Rest[Knot.Bone].Resolve(N[K].GetSafeNormal());
            Model.Width=FMath::Max(Model.Width,2.*P[K].Y);
        }
        return MoveTemp(Model);
    }
};

/** The home of one flock. Odd numbers fly the mirror image of their route. */
struct FHaunt
{
    FVector2D At=FVector2D::ZeroVector;
    double Yaw=0.,Phase=0.; // the bearing of the route, and how far round it the flock starts, in laps
    int Species=Tern,Number=INDEX_NONE;
    double Flip() const {return Number&1?-1.:1.;}
};

/** Finds a haunt beside every named place, along the coast, and then wherever land is still empty. */
static TArray<FHaunt> Survey()
{
    // Each region belongs to its own breed. One haunt in three out in the country goes to a guest that suits it.
    static constexpr int Guests[]={Kite,Goose,Swallow,Crane,Eagle,Swallow,Tern,Goose};
    TArray<FHaunt> Haunts;
    const auto Claim=[&Haunts](FVector2D At,double Yaw,int Species)
    {
        for(const FHaunt& Other:Haunts)
            if(FVector2D::DistSquared(Other.At,At)<FMath::Square(30000.))return;
        const int Number=Haunts.Num();
        Haunts.Add({At,Yaw,FMath::Frac(.618*Number),Species,Number});
    };
    const auto Native=[](FVector2D At){return NightReach::Climate(At).Region();};

    // Toward the low sun from each town, with the long axis of the route across the view.
    for(const FNightPlace& Place:ANightIsland::Places())
    {
        const double Side=FMath::DegreesToRadians(-39.)+.7*sin(2.4*Haunts.Num());
        const FVector2D At=Place.At+FVector2D(cos(Side),sin(Side))*13000.;
        Claim(At,Side+UE_DOUBLE_HALF_PI,Native(At));
    }

    // Just off the beaches, along the shore.
    const auto Shore=[](double Angle)
    {
        const FVector2D Out(cos(Angle),sin(Angle));
        double Reach=190000.;
        while(Reach>120000. && ANightIsland::Height(Out.X*Reach,Out.Y*Reach)<20.)Reach-=500.;
        return Out*Reach;
    };
    constexpr int Beaches=26;
    for(int J=0;J<Beaches;++J)
    {
        const double Angle=UE_DOUBLE_TWO_PI*J/Beaches;
        const FVector2D Along=(Shore(Angle+.06)-Shore(Angle-.06)).GetSafeNormal();
        Claim(Shore(Angle)+FVector2D(Along.Y,-Along.X)*4600.,atan2(Along.Y,Along.X),Tern);
    }

    for(int Row=-4;Row<=4;++Row)
        for(int Column=-4;Column<=4;++Column)
        {
            const FVector2D At((Column+(Row&1?.5:0.))*40000.,Row*34600.);
            if(ANightIsland::Height(At.X,At.Y)<20.)continue;
            const int Host=Native(At);
            Claim(At,2.4*Haunts.Num(),Haunts.Num()%3==2?Guests[Host]:Host);
        }
    return Haunts;
}

struct FFlow{V At,Velocity;double Soar;};

/** A closed route. Its posts are evenly spaced in time, so the parameter of the spline is simply the clock. */
struct FCourse
{
    struct FPost{V At;double Soar;};
    TArray<FPost> Posts;
    double Step=1.;
    double Swell=0.,Tempo=0.; // an even rise and fall laid over the line, never below it
    double Leave=0.;          // when the route straightens out of its first circle

    double Lap() const {return Posts.Num()*Step;}
    FFlow Read(double Time) const
    {
        const double Along=Time/Step,Whole=FMath::FloorToDouble(Along),T=Along-Whole,S=1.-T;
        const double Place[]={S*S*S/6.,(4.+T*T*(3.*T-6.))/6.,(1.+3.*T*(1.+T*(1.-T)))/6.,T*T*T/6.};
        const double Rate[]={-.5*S*S,.5*T*(3.*T-4.),.5*(1.+T*(2.-3.*T)),.5*T*T};
        const int First=int(Whole)-1+Posts.Num();
        FFlow Flow{V::ZeroVector,V::ZeroVector,0.};
        for(int J=0;J<4;++J)
        {
            const FPost& Post=Posts[(First+J)%Posts.Num()];
            Flow.At+=Post.At*Place[J];
            Flow.Velocity+=Post.At*(Rate[J]/Step);
            Flow.Soar+=Post.Soar*Place[J];
        }
        Flow.At.Z+=Swell*(1.-cos(Tempo*Time));
        Flow.Velocity.Z+=Swell*Tempo*sin(Tempo*Time);
        return Flow;
    }
};

/** The least height a route may hold here: Room above the ground and every lot near it, or above the mastheads
    over open water. */
static double Headroom(const V& At,const TArray<const NightReach::FSite*>& Near,double Room)
{
    const FVector2D Spot(At);
    const double Ground=ANightIsland::Height(At.X,At.Y);
    const bool Built=NightReach::Clearance(Spot)<1300.f; // generous, as it is read between coarse samples
    double Floor=(Built || Ground>-60.)?FMath::Max(Ground,0.)+Room:1900.;
    if(Built)
        for(const NightReach::FSite* Site:Near)
            if(FVector2D::DistSquared(Spot,FVector2D(Site->Origin))<FMath::Square(Site->Radius+900.))
                Floor=FMath::Max(Floor,Site->Origin.Z+Room);
    return Floor;
}

static FCourse Chart(const FHaunt& Haunt,const FBreed& Breed)
{
    const FHabit& Habit=Breed.Habit;
    const double Pace=Habit.Pace,Flip=Haunt.Flip(),CosY=cos(Haunt.Yaw),SinY=sin(Haunt.Yaw);
    TArray<FOrbit> Orbits;
    for(const FOrbit& Local:Habit.Tour)
    {
        const double X=Habit.Roam*Local.X,Y=Habit.Roam*Flip*Local.Y;
        Orbits.Add({Haunt.At.X+X*CosY-Y*SinY,Haunt.At.Y+X*SinY+Y*CosY,Habit.Roam*Local.Radius,
            Flip*Local.Turn,Local.Laps,Local.In,Local.Out});
    }

    // The heading of each straight, tangent to the circle it leaves and to the one it joins.
    const int Count=Orbits.Num();
    TArray<double> Heading;
    for(int J=0;J<Count;++J)
    {
        const FOrbit& From=Orbits[J];
        const FOrbit& To=Orbits[(J+1)%Count];
        const double X=To.X-From.X,Y=To.Y-From.Y,Offset=From.Radius*From.Turn-To.Radius*To.Turn;
        Heading.Add(atan2(Y,X)+atan2(Offset,FMath::Sqrt(FMath::Max(1.,X*X+Y*Y-Offset*Offset))));
    }

    FCourse Course;
    TArray<FCourse::FPost> Trace;
    TArray<double> Due;
    const auto Extend=[&Trace,&Due,Pace](const V& At,double Soar)
    {
        double Arrival=0.;
        if(Trace.Num())
        {
            // Birds trade height for speed.
            const V Leg=At-Trace.Last().At;
            const double Slope=Leg.Z/FMath::Max(Leg.Size2D(),1.);
            Arrival=Due.Last()+FMath::Max(Leg.Size(),.01)/(Pace*FMath::Clamp(1.-1.3*Slope,.86,1.2));
        }
        Trace.Add({At,Soar});
        Due.Add(Arrival);
    };
    for(int J=0;J<Count;++J)
    {
        const FOrbit& Orbit=Orbits[J];
        const double Enter=Heading[(J+Count-1)%Count];
        double Sweep=FMath::Fmod(Orbit.Turn*(Heading[J]-Enter),UE_DOUBLE_TWO_PI);
        if(Sweep<0.)Sweep+=UE_DOUBLE_TWO_PI;
        Sweep+=Orbit.Laps*UE_DOUBLE_TWO_PI;
        const int Steps=FMath::Max(1,FMath::CeilToInt32(Sweep*Orbit.Radius/FMath::Max(70.,.03*Orbit.Radius)));
        for(int K=0;K<=Steps;++K)
        {
            const double T=double(K)/Steps,Angle=Enter+Orbit.Turn*(Sweep*T-UE_DOUBLE_HALF_PI);
            Extend(V(Orbit.X+Orbit.Radius*cos(Angle),Orbit.Y+Orbit.Radius*sin(Angle),FMath::Lerp(Orbit.In,Orbit.Out,T)),
                Orbit.Laps>0?1.:0.);
        }
        if(J==0)Course.Leave=Due.Last();
    }
    const FCourse::FPost Home=Trace[0];
    Extend(Home.At,Home.Soar);

    // Coarse posts let the spline round every tangent into an unhurried roll.
    const double Total=Due.Last();
    const int Marks=FMath::Clamp(FMath::RoundToInt32(Total/.66),8,240);
    TArray<FCourse::FPost>& Line=Course.Posts;
    Course.Step=Total/Marks;
    for(int J=0,K=0;J<Marks;++J)
    {
        const double Time=J*Course.Step;
        while(K+2<Due.Num() && Due[K+1]<=Time)++K;
        const double T=(Time-Due[K])/(Due[K+1]-Due[K]);
        // Soaring fades along a straight, so keep it to the third that touches the thermal.
        const double Soar=FMath::SmoothStep(.65,1.,FMath::Lerp(Trace[K].Soar,Trace[K+1].Soar,T));
        Line.Add({FMath::Lerp(Trace[K].At,Trace[K+1].At,T),Soar});
    }

    // Look beneath each stretch between two posts, out to the width of the flock. Roofs and trees reach 33 m, and
    // no bird or lantern hangs further below its route than the rest of the room.
    const double Room=3500.+2.4*Breed.Span;
    FBox2D Field(ForceInit);
    for(const FCourse::FPost& Post:Line)Field+=FVector2D(Post.At);
    TArray<const NightReach::FSite*> Near;
    for(const NightReach::FSite& Site:NightReach::Lots())
        if(Field.ExpandBy(Site.Radius+1800.).IsInside(FVector2D(Site.Origin)))Near.Add(&Site);
    const int Checks=FMath::Clamp(FMath::CeilToInt32(Pace*Course.Step/240.),4,10);
    TArray<double> Floors;
    double Least=1.e9,Sum=0.;
    for(int J=0;J<Marks;++J)
    {
        double Floor=0.;
        for(int K=0;K<Checks;++K)
        {
            const FFlow Flow=Course.Read((J+double(K)/Checks)*Course.Step);
            const V Beam=V(-Flow.Velocity.Y,Flow.Velocity.X,0.).GetSafeNormal();
            for(const double Side:{-900.,-450.,0.,450.,900.})
                Floor=FMath::Max(Floor,Headroom(Flow.At+Beam*Side,Near,Room));
        }
        Floors.Add(Floor);
        Least=FMath::Min(Least,Floor);
        Sum+=Floor;
    }

    // Each point of the spline is an average of the four posts around it. Lifting those four to the floor of their
    // stretch therefore clears it, and easing the corrections into gentle slopes only ever lifts them more.
    const double Level=.5*(Least+Sum/Marks);
    for(int J=0;J<Marks;++J)
    {
        double& Z=Line[J].At.Z;
        Z=FMath::Max(Level+Z,Habit.Sky);
        for(int K=-2;K<2;++K)Z=FMath::Max(Z,Floors[(J+K+Marks)%Marks]);
    }
    const double Grade=.2*Pace*Course.Step;
    for(int J=0;J<Marks*2;++J)
        Line[J%Marks].At.Z=FMath::Max(Line[J%Marks].At.Z,Line[(J+Marks-1)%Marks].At.Z-Grade);
    for(int J=Marks*2;J-->0;)
        Line[J%Marks].At.Z=FMath::Max(Line[J%Marks].At.Z,Line[(J+1)%Marks].At.Z-Grade);
    Course.Swell=Habit.Swell;
    Course.Tempo=UE_DOUBLE_TWO_PI/Habit.Period;
    return Course;
}

/** Light thrown up by the land under a route, as a tint of even brightness. */
static C Bounce(const FCourse& Course)
{
    constexpr int Picks=12;
    C Sum(0.f,0.f,0.f,0.f);
    for(int J=0;J<Picks;++J)
    {
        const V& At=Course.Posts[J*Course.Posts.Num()/Picks].At;
        Sum+=ANightIsland::Height(At.X,At.Y)>0.?NightReach::Climate(FVector2D(At)).Paint:Reef::Dye(0x4fc3ae,0.f);
    }
    const float Tone=FMath::Max(Sum.GetLuminance(),.01f);
    const auto Share=[Tone](float Channel){return FMath::Clamp(Channel/Tone,.5f,1.8f);};
    return C(Share(Sum.R),Share(Sum.G),Share(Sum.B),1.f);
}

struct FBird
{
    double Lag=0.,Side=0.,Lift=0.; // seconds behind the leader, then cm to its right and above it
    double Size=1.,Rate=1.,Seed=0.;
    int Beats=0,Index=0;
    float Tone=1.f;
    bool Young=false;
};

static TArray<FBird> Gather(const FHaunt& Haunt,const FBreed& Breed,double Width)
{
    const FHabit& Habit=Breed.Habit;
    FRandomStream Dice(0x5ea81d+7919*Haunt.Number);
    TArray<FBird> Birds;
    for(int J=0;J<Habit.Seats.Num();++J)
    {
        const FSeat& Seat=Habit.Seats[J];
        FBird& Bird=Birds.AddDefaulted_GetRef();
        Bird.Lag=Seat.Back*Breed.Span/Habit.Pace;
        Bird.Side=Seat.Side*Breed.Span*Haunt.Flip();
        Bird.Lift=Seat.Lift*Breed.Span;
        Bird.Size=Breed.Span/Width*Dice.FRandRange(.95,1.05);
        Bird.Rate=Breed.Beat.Rate*Dice.FRandRange(.97,1.03);
        Bird.Seed=Dice.FRandRange(0.,UE_DOUBLE_TWO_PI);
        Bird.Tone=float(Dice.FRandRange(.93,1.04));
        Bird.Beats=Breed.Beat.Beats;
        Bird.Index=8*Haunt.Number+J;
        Bird.Young=J>1 && J==Habit.Seats.Num()-1;
        if(Bird.Young)
        {
            // One youngster closes each flock. It is smaller and has to work harder to keep up.
            Bird.Size*=.8;
            Bird.Rate*=1.25;
            Bird.Beats+=2;
        }
    }
    return Birds;
}

struct FBout{double Phase,Work;};

/** A few strokes, then a glide. A bout is a whole number of beats that starts and ends on the rising wing,
    where a gliding bird can join and leave the cycle without a jerk. */
static FBout Bout(const FBird& Bird,const FBeat& Gait,double When)
{
    const double Round=FMath::FloorToDouble(When/Gait.Rest);
    const int Draw=int(Round);
    const double Done=(When-Round*Gait.Rest-.6*Lot(Bird.Index,Draw))*Bird.Rate;
    const double Count=Bird.Beats+int(3.*Lot(Bird.Index+4096,Draw));
    double Phase=.69+FMath::Max(Done,0.);
    Phase-=FMath::FloorToDouble(Phase);
    // Slower through the middle of the downstroke, quicker through the upstroke.
    Phase+=Gait.Snap*(cos(UE_DOUBLE_TWO_PI*Phase)-1.)/UE_DOUBLE_TWO_PI;
    return {Phase,FMath::SmoothStep(0.,.42,Done)*FMath::SmoothStep(0.,.45,Count-Done)};
}

/** Reads the hand drawn keys through a cyclic Catmull-Rom spline, and carries them from the tern to this breed. */
static FPose Beat(double Phase,const FBreed& Breed)
{
    const double Along=Phase*8.;
    const int Key=FMath::FloorToInt32(Along);
    const double T=Along-Key;
    const double Share[]={.5*T*(T*(2.-T)-1.),1.+.5*T*T*(3.*T-5.),.5*T*(1.+T*(4.-3.*T)),.5*T*T*(T-1.)};
    FPose Pose={V::ZeroVector,V::ZeroVector};
    for(int J=0;J<4;++J)
    {
        const double* Row=Strokes[(Key+J+7)&7];
        Pose.Stroke+=V(Row[0],Row[1],Row[2])*Share[J];
        Pose.Plan+=V(Row[3],Row[4],Row[5])*Share[J];
    }
    const FPose& Drawn=Breeds[Tern].Cruise;
    const double Fold=Breed.Beat.Fold;
    Pose.Stroke=Breed.Cruise.Stroke+(Pose.Stroke-Drawn.Stroke)*Breed.Beat.Depth;
    Pose.Plan=Breed.Cruise.Plan+(Pose.Plan-Drawn.Plan)*V(Fold,Fold,1.);
    Pose.Plan.Z=FMath::Clamp(Pose.Plan.Z,.05,1.1);
    return Pose;
}

/** What the local player sees, in the island's space. Until there is a camera every bird is in range. */
struct FWatch
{
    const ANightState* Game=nullptr;
    V Eye=V(0.,0.,-1.e7),Look=V::ForwardVector;
    double Cone=UE_DOUBLE_PI; // half angle, with a margin so a pose is fresh before it enters
    double Zoom=1.e6;         // a scope brings birds nearer, so they keep their size for longer
};

static bool Observe(const USceneComponent& Perch,FWatch& Watch)
{
    const UWorld* World=Perch.GetWorld();
    const APlayerController* Player=World?World->GetFirstPlayerController():nullptr;
    const APlayerCameraManager* Lens=Player?Player->PlayerCameraManager.Get():nullptr;
    if(!Lens)return false;
    const FTransform& Island=Perch.GetComponentTransform();
    Watch.Eye=Island.InverseTransformPositionNoScale(Lens->GetCameraLocation());
    Watch.Look=Island.InverseTransformVectorNoScale(Lens->GetCameraRotation().Vector());
    // Half the diagonal of a wide screen, then the zoom relative to the view on foot.
    const double Slope=tan(FMath::DegreesToRadians(.5*FMath::Clamp(Lens->GetFOVAngle(),5.f,170.f)));
    Watch.Cone=atan(1.17*Slope)+.22;
    Watch.Zoom=FMath::Clamp(.885/Slope,1.,2.2);
    return true;
}

/** How far off a bird is still drawn. Its wings are about seven pixels wide by then, whatever its breed. */
static double Range(const FBreed& Breed,const FWatch& Watch){return 150.*Breed.Span*Watch.Zoom;}

struct FFlock
{
    TWeakObjectPtr<UProceduralMeshComponent> Skin;
    FHaunt Haunt;
    FModel Model;
    FCourse Course;
    TArray<FBird> Birds;
    double Start=0.,Middle=0.; // the opening moment on the route, and the lag at the heart of the flock
    double Spread=0.;          // the furthest a bird can be from there
    double Age=0.,Show=0.;     // seconds since it came to this haunt, and the scale of its last pose
    double Since=0.,Unseen=0.; // seconds since that pose, and since it was last on screen
    double Flushed=8.;
    void Plan(const FHaunt& Place,bool Render);
    bool Asleep=false,Fresh=false;

    const FBreed& Kind() const {return Breeds[Haunt.Species];}
};

static double SinceEvent(const ANightState* State,int Id)
{
    if(State)
        for(const auto& Pulse:State->BirdEvents)
            if(Pulse.Id==Id)return FMath::Max(0.,double(NightRules::Now(State->GetWorld())-Pulse.At));
    return -1.;
}

struct FWingContact
{
    FTransform Frame;
    V Chest,Head,Arm[2],Spread[2];
    double Skull=0.;
    bool Trace(V From,V Axis,FNightContact& Hit) const
    {
        bool Found=NightFauna::Ellipsoid(From,Axis,Frame,V::ZeroVector,Chest,Hit);
        Found|=NightFauna::Ellipsoid(From,Axis,Frame,Head,V(Skull),Hit);
        for(int K=0;K<2;K++)
        {
            const V Across=Frame.TransformVectorNoScale(Spread[K]);
            const FTransform Shape(FRotationMatrix::MakeFromXY(Frame.GetRotation().GetAxisX(),Across).ToQuat(),
                Frame.TransformPositionNoScale(Arm[K]+.5*Spread[K]));
            Found|=NightFauna::Ellipsoid(From,Axis,Shape,V::ZeroVector,{Chest.Y*1.32,Across.Size()*.56,Chest.Y*.42},Hit);
        }
        return Found;
    }
};

/** Render and hit tests sample the same articulated flight in server time. */
static void Fly(const FFlock& Flock,const FBird& Bird,double Time,const FWatch& Watch,const FTransform& Anchor,V* P,V* N,FWingContact* Contact=nullptr)
{
    const FBreed& Breed=Flock.Kind();
    const FBeat& Gait=Breed.Beat;
    const FHabit& Habit=Breed.Habit;

    // Each bird follows the leader's line a little later, so banks and wingbeats ripple down the flock. It also
    // wanders about its own place, and its heading and bank answer to that as well.
    const double When=Time-Bird.Lag;
    const FFlow Flow=Flock.Course.Read(When);
    const V Beam=V(-Flow.Velocity.Y,Flow.Velocity.X,0.).GetSafeNormal();
    const double Swing=Habit.Sway*Time+Bird.Seed,Bob=1.37*Swing+Bird.Seed;
    const double Wander=Habit.Weave*Breed.Span,Climb=.55*Wander;
    const V Drift=Flow.Velocity+Beam*(Wander*Habit.Sway*cos(Swing))+V(0.,0.,1.37*Climb*Habit.Sway*cos(Bob));
    const double Speed=FMath::Max(Drift.Size(),1.);
    const V Nose=Drift/Speed;

    // Averaging the pull over two thirds of a second eases the bird into every bank. It leans a third further
    // than a level turn needs, which is what makes the wing read from the ground. Bounding flight comes close to
    // weightless, so only half of that lift is felt: a bird over the top must not roll on its back.
    constexpr double Window=.32;
    V Pull=(Flock.Course.Read(When+Window).Velocity-Flock.Course.Read(When-Window).Velocity)/(2.*Window)
        -Beam*(Wander*Habit.Sway*Habit.Sway*sin(Swing));
    Pull=((Pull-Nose*(Pull|Nose))*1.35).GetClampedToMaxSize(1120.);
    const V Load(Pull.X,Pull.Y,FMath::Max(981.+.5*Pull.Z,600.));

    FStance Stance;
    Stance.Lean=FMath::Clamp((Pull|Beam)/760.,-1.,1.);
    const double Hard=FMath::Abs(Stance.Lean);
    const FBout Pulse=Bout(Bird,Gait,When);
    const double Turn=UE_DOUBLE_TWO_PI*Pulse.Phase;
    // Nobody flaps in a thermal or on the way down.
    const double Work=Pulse.Work*(1.-Flow.Soar)*FMath::SmoothStep(-.09,-.01,Nose.Z);
    const double Dash=FMath::SmoothStep(.05,.17,-Nose.Z)*(1.-Flow.Soar);
    const double Calm=FMath::Sqrt(250./Breed.Span)*Time; // big birds take their time

    // Broad and level to soar, cranked to cruise, drawn in and pointed on a fast slope.
    const FPose& Cruise=Breed.Cruise;
    const FPose Swift={Cruise.Stroke+V(-5.,-1.,1.)*Gait.Fold,
        V(Cruise.Plan.X-8.*Gait.Fold,Cruise.Plan.Y+13.*Gait.Fold,.33*Cruise.Plan.Z)};
    FPose Glide=Blend(Blend(Cruise,Breed.Soar,Flow.Soar),Swift,Dash);
    Glide.Stroke+=V(1.5*sin(1.3*Calm+Bird.Seed),1.8*sin(1.1*Calm+2.3*Bird.Seed),0.);
    Glide.Plan.Y+=2.5*sin(.83*Calm+1.7*Bird.Seed);
    Stance.Wings=Blend(Glide,Beat(Pulse.Phase,Breed),Work);
    Stance.Flex=(5.+2.5*Flow.Soar)*Load.Size()/981.+9.*Work*Gait.Depth*sin(Turn-.35);
    Stance.Fan=4.+13.*Flow.Soar+5.*Hard+3.*Work;
    Stance.Tail=FRotator(2.-5.*Work*sin(Turn-1.2),0.,Breed.Tail.Twist*(Stance.Lean+.3*sin(1.7*Calm+Bird.Seed)));

    const double Rock=Bird.Young?7.*sin(1.9*Calm+Bird.Seed):2.5*sin(.9*Calm+Bird.Seed);
    FQuat Body=FRotationMatrix::MakeFromXZ(Nose,Load).ToQuat()
        *FRotator(3.5+1.5*Flow.Soar+2.*Work*sin(Turn+.6),0.,Rock*(1.-.6*Hard)).Quaternion();

    // The head stays closer to level than the body, and now and then it looks about.
    const double Bank=FMath::RadiansToDegrees(asin(FMath::Clamp(-Body.GetAxisY().Z,-1.,1.)));
    const double Glance=FMath::SmoothStep(.7,.92,sin(.53*Calm+3.*Bird.Seed));
    Stance.Gaze=FRotator(-3.5-9.*Glance,9.*Stance.Lean+(Bird.Index&1?26.:-26.)*Glance,-.65*Bank);

    // The body hangs lowest halfway down the stroke, where the wings carry the most, and rides up from there. Slow
    // wings heave it further. A long neck soaks that up, so the head glides on as if along a rail.
    const double Heave=FMath::Min(30.,12.4/FMath::Square(Bird.Rate))*Gait.Depth*Work;
    Stance.Poise=Heave*sin(Turn)/Bird.Size*FMath::Min(1.,Breed.Body.Neck/30.);

    // What trails behind passes through the air the tail left a moment ago, with a light flutter on top.
    const FTail& Tail=Breed.Tail;
    const V Curve=Body.UnrotateVector(Pull);
    const double Slack=Tail.Limp?1.:.2,Flutter=10.5*FMath::Sqrt(12.5/Tail.Link)*Time+Bird.Seed;
    for(int Side=0;Side<2;++Side)
        for(int J=1;J<Links;++J)
        {
            const double Give=double(J)/(Links-1),Ago=Tail.Link*Bird.Size*J/Speed;
            const double Past=Turn-UE_DOUBLE_TWO_PI*Bird.Rate*Ago;
            const double Lift=2.*Heave/Bird.Size*(sin(Turn)-sin(Past))+.12*Tail.Link*sin(Flutter-1.3*J+1.9*Side)-2.*Give;
            Stance.Wave[Side][J]=(Curve*(.5*Ago*Ago/Bird.Size)+V(0.,0.,Give*Lift))*Slack;
        }

    // A lantern hangs along the pull it feels, blown back by the wind of flight and never quite still.
    if(Breed.Lantern)
        Stance.Hang=(Body.UnrotateVector(-Load.GetSafeNormal())
            +V(.06*sin(2.7*Time)-.34,.07*sin(2.3*Time+1.),0.)).GetSafeNormal();

    // A turning flock tips with its leader.
    const V Abreast=FMath::Lerp(Beam,(Load^Nose).GetSafeNormal(),.6);
    V At=Flow.At+Abreast*(Bird.Side+Wander*sin(Swing))+V(0.,0.,Bird.Lift+Climb*sin(Bob))-Body.GetAxisZ()*(Heave*sin(Turn));

    if(Flock.Flushed<6.)
    {
        const double Fraction=FMath::Clamp((Flock.Flushed-.09*FMath::Abs(sin(Bird.Seed*3.)))/6.,0.,1.);
        const double Lift=FMath::Square(sin(Fraction*PI));
        At+=(V(0,0,426.+72.*sin(Bird.Seed))+Beam*(284.*sin(1.3*Bird.Seed)))*Lift;
    }
    // A passing spectator must never displace a target. The fall belongs
    // to the same individual across camera cuts and streamed-out flocks.
    const double Fallen=SinceEvent(Watch.Game,Bird.Index);
    if(Fallen>=1.12)
    {
        if(P)for(int K=0;K<Flock.Model.Knots.Num();++K){P[K]=V::ZeroVector;N[K]=V::UpVector;}
        return;
    }
    if(Fallen>=0.)
    {
        At.Z-=490.*Fallen*Fallen;
        Body=Body*FRotator(-63.*Fallen,0.,(Bird.Index&1?1.:-1.)*203.*Fallen).Quaternion();
        Stance.Wings.Stroke=V(-57.,18.,24.);
    }
    FBone Bones[BoneCount];
    Articulate(Breed,Stance,Bones);
    if(Contact)
    {
        Contact->Frame=FTransform(Body,At);
        Contact->Chest=V(20.*Breed.Body.Long,7.5*Breed.Body.Stout,7.*Breed.Body.Stout)*Bird.Size;
        Contact->Head=Bones[Skull].Point(V(3.,0.,0.))*Bird.Size;
        Contact->Skull=5.4*Breed.Body.Head*Bird.Size;
        for(int K=0;K<2;++K)
        {
            auto* Arm=Bones+Wing+K*WingBones;
            Contact->Arm[K]=Arm[0].At*Bird.Size;
            Contact->Spread[K]=(Arm[Stations-1].At-Arm[0].At)*(Bird.Size*1.36);
        }
        return;
    }
    const double Distance=V::Dist(At,Watch.Eye);
    const FBone Frame=Joint(Anchor.InverseTransformPositionNoScale(At),Anchor.InverseTransformRotation(Body));
    // Distant birds dwindle to nothing before the cull distance takes the flock away.
    const double Far=Range(Breed,Watch),Size=Bird.Size*Flock.Show*(1.-FMath::SmoothStep(.77,1.12,Fallen))*(1.-FMath::SmoothStep(.86*Far,Far,Distance));
    for(FBone& Bone:Bones)
        Bone={Frame.Point(Bone.At*Size),Frame.Rotate(Bone.X),Frame.Rotate(Bone.Y),Frame.Rotate(Bone.Z)};
    for(int K=0;K<Flock.Model.Knots.Num();++K)
    {
        const FKnot& Knot=Flock.Model.Knots[K];
        const FBone& Bone=Bones[Knot.Bone];
        P[K]=Bone.At+Bone.Rotate(Knot.At)*Size;
        N[K]=Bone.Rotate(Knot.Normal);
    }
}

void FFlock::Plan(const FHaunt& Place,bool Render)
{
    Haunt=Place;
    const auto& Breed=Kind();
    Course=Chart(Haunt,Breed);
    // Width is fixed by the breed's resting skeleton. Build at most one
    // temporary model per species in headless play, never a scene component.
    static double Width[UE_ARRAY_COUNT(Breeds)]{};
    auto& Span=Width[Haunt.Species];
    if(Render)
    {
        Model=FSculptor(Breed,Bounce(Course)).Build();
        Span=Model.Width;
    }
    else if(!Span)Span=FSculptor(Breed,Bounce(Course)).Build().Width;
    Birds=Gather(Haunt,Breed,Span);
    Middle=Spread=0.;
    for(const FBird& Bird:Birds)Middle+=Bird.Lag/Birds.Num();
    for(const FBird& Bird:Birds)
        Spread=FMath::Max(Spread,1.2*Breed.Habit.Pace*FMath::Abs(Bird.Lag-Middle)
            +FMath::Abs(Bird.Side)+(1.5+Breed.Habit.Weave)*Breed.Span);
    Start=Course.Lap()*(1.+Haunt.Phase)+Course.Leave+Middle;
}

/** Every haunt always has its birds, whose place depends only on the clock. The few flocks nearest the camera are
    given a mesh, and it passes from haunt to haunt as the camera travels. */
struct FSky
{
    static constexpr int Regulars=4;
    FFlock Flocks[Regulars+1]; // the lamplighter, then the regulars
    TArray<FHaunt> Haunts;
    TWeakObjectPtr<USceneComponent> Perch;
    TArray<V> P,N; // shared by whichever flock is being posed
    V Eye=V::ZeroVector;
    double Clock=0.,Notice=0.,Chirp=-30.;
    bool Met=false; // whether there has been a camera yet

    /** The component carries the flock along its route, so temporal antialiasing sees the true motion. */
    FTransform Stage(const FFlock& Flock) const
    {
        const FFlow Flow=Flock.Course.Read(Clock+Flock.Start-Flock.Middle);
        return FTransform(FRotator(0.,FMath::RadiansToDegrees(atan2(Flow.Velocity.Y,Flow.Velocity.X)),0.),Flow.At);
    }

    void Pose(const FFlock& Flock,const FTransform& Anchor,const FWatch& Watch,TArray<V>& Points,TArray<V>& Normals) const
    {
        const int Each=Flock.Model.Knots.Num(),Count=Flock.Birds.Num();
        Points.SetNumUninitialized(Each*Count,EAllowShrinking::No);
        Normals.SetNumUninitialized(Each*Count,EAllowShrinking::No);
        for(int J=0;J<Count;++J)
            Fly(Flock,Flock.Birds[J],Clock+Flock.Start,Watch,Anchor,Points.GetData()+J*Each,Normals.GetData()+J*Each);
    }

    /** Hands a flock's mesh to another haunt, whose birds appear just where they would have been all along. */
    void Settle(FFlock& Flock,const FHaunt& Haunt,const FWatch& Watch,bool Grown)
    {
        Flock.Flushed=8.;
        Flock.Plan(Haunt,true);
        const FBreed& Breed=Flock.Kind();
        Flock.Age=Grown?10.:0.;
        Flock.Show=Grown?1.:0.;
        Flock.Since=Flock.Unseen=0.;
        Flock.Asleep=false;
        Flock.Fresh=true;

        const FTransform Anchor=Stage(Flock);
        Reef::FReefMesh Mesh;
        Pose(Flock,Anchor,Watch,Mesh.P,Mesh.N);
        for(const FBird& Bird:Flock.Birds)
        {
            const int Base=Mesh.UV.Num();
            const C Shade(Bird.Tone,Bird.Tone,Bird.Tone,1.f);
            Mesh.UV.Append(Flock.Model.Finish);
            for(const C& Tint:Flock.Model.Tints)Mesh.Colors.Add(Bird.Young?Downy(Tint):Tint*Shade);
            for(const int Corner:Flock.Model.Faces)Mesh.I.Add(Base+Corner);
        }
        UProceduralMeshComponent* Skin=Flock.Skin.Get();
        if(Skin)Mesh.Section(Skin,0,TEXT("Enamel"));
        else
        {
            Skin=Mesh.Render(Perch.Get(),TEXT("Enamel"),false);
            Skin->SetReceivesDecals(false);
            Skin->bUseAsOccluder=false;
            Flock.Skin=Skin;
        }
        Skin->SetRelativeLocationAndRotation(Anchor.GetLocation(),Anchor.GetRotation());
        Skin->SetCullDistance(float(330.*Breed.Span+Flock.Spread)); // out to the strongest zoom
    }

    /** Moves the flock with least to do to the nearest empty haunt. A cut moves as many as it needs to, at once. */
    void Migrate(const FWatch& Watch,bool Cut)
    {
        const FVector2D Here(Watch.Eye);
        const auto Away=[&Here](const FHaunt& Haunt){return Haunt.Number<0?1.e9:FVector2D::Distance(Haunt.At,Here);};
        for(int Round=Cut?Regulars:1;Round>0;--Round)
        {
            const FHaunt* Goal=nullptr;
            double Nearest=1.e8;
            for(const FHaunt& Haunt:Haunts)
            {
                const double Distance=Away(Haunt);
                bool Passed=Distance>=Nearest;
                for(int J=1;J<=Regulars && !Passed;++J)Passed=Flocks[J].Haunt.Number==Haunt.Number;
                if(Passed)continue;
                Nearest=Distance;
                Goal=&Haunt;
            }
            FFlock* Mover=nullptr;
            double Farthest=Nearest+4000.;
            for(int J=1;J<=Regulars;++J)
            {
                FFlock& Flock=Flocks[J];
                const double Distance=Away(Flock.Haunt);
                if(Distance<=Farthest || !(Cut || Flock.Asleep || Flock.Unseen>6.))continue;
                Farthest=Distance;
                Mover=&Flock;
            }
            if(!Goal || !Mover)return;
            Settle(*Mover,*Goal,Watch,Cut);
        }
    }

    void Present(FFlock& Flock,const FWatch& Watch,double Dt)
    {
        UProceduralMeshComponent* Skin=Flock.Skin.Get();
        if(!Skin)return;
        const double Alarm=SinceEvent(Watch.Game,-1-Flock.Haunt.Number);
        Flock.Flushed=Watch.Game?(Alarm>=0.?Alarm:8.):Flock.Flushed+Dt;
        Flock.Age+=Dt;
        if(Flock.Fresh)
        {
            // Its mesh was just built in place. The old one may still be on the render thread, with another
            // number of vertices, so it takes no update until the next frame.
            Flock.Fresh=false;
            return;
        }
        const FBreed& Breed=Flock.Kind();
        const FTransform Anchor=Stage(Flock);
        const V Toward=Anchor.GetLocation()-Watch.Eye;
        const double Distance=FMath::Max(Toward.Size(),1.);
        const bool Asleep=Distance>Range(Breed,Watch)+Flock.Spread;
        if(Asleep && Flock.Asleep)return;
        const bool Turned=Asleep!=Flock.Asleep; // the last pose before sleep is the one that hides it
        Flock.Asleep=Asleep;
        Skin->SetRelativeLocationAndRotation(Anchor.GetLocation(),Anchor.GetRotation());

        // Near birds move every frame. Behind the camera, or in frame but hidden by a hill or a roof, a flock
        // only has to be ready, and the pause ends the moment it can be seen.
        const double Edge=Watch.Cone+asin(FMath::Min(1.,Flock.Spread/Distance));
        const bool Ahead=acos(FMath::Clamp((Toward|Watch.Look)/Distance,-1.,1.))<Edge;
        const bool Seen=Ahead && Skin->WasRecentlyRendered(.3f);
        const double Spans=(Distance-Flock.Spread)/(Breed.Span*Watch.Zoom);
        const double Pause=!Ahead?.4:!Seen?.1:Spans<22.?0.:Spans<45.?1./72.:Spans<95.?1./36.:1./24.;
        const double Show=FMath::SmoothStep(0.,1.6,Flock.Age);
        Flock.Unseen=Seen?0.:Flock.Unseen+Dt;
        Flock.Since+=Dt;
        if(!Turned && Flock.Since<Pause && FMath::Abs(Show-Flock.Show)<.15)return;

        Flock.Since=0.;
        Flock.Show=Show;
        Pose(Flock,Anchor,Watch,P,N);
        Skin->UpdateMeshSection_LinearColor(0,P,N,{},{},{},false);
    }

    void Raise(USceneComponent* Landscape)
    {
        Perch=Landscape;
        Haunts=Survey();
        // It opens on the straight south of Lantern Plaza, a little way after its first great turn.
        Settle(Flocks[0],{FVector2D::ZeroVector,0.,.0433,Lamplighter,1000},FWatch(),true);
        Migrate(FWatch(),true);
    }

    void Advance(double Dt)
    {
        Clock+=Dt;
        FWatch Watch;
        const USceneComponent* Root=Perch.Get();
        if(!Root || !Observe(*Root,Watch))return;
        if(const auto* State=Root->GetWorld()->GetGameState<ANightState>();State && State->OnIsland())
        {
            Watch.Game=State;
            Clock=NightRules::Now(Root->GetWorld());
        }
        const bool Cut=!Met || V::DistSquared(Watch.Eye,Eye)>FMath::Square(15000.);
        Met=true;
        Eye=Watch.Eye;
        Migrate(Watch,Cut);
        if(auto* Land=Cast<ANightIsland>(Root->GetOwner()))
        {
            const V Far(0,0,-1.e6);
            V Report=Far;
            if((Notice-=Dt)<=0.)
            {
                Notice=.185;
                const double Now=NightRules::Now(Land->GetWorld());
                for(TActorIterator<ANightFighter> It(Land->GetWorld());It;++It)
                {
                    if(Now-It->LastShot>.22 || It->LastMuzzle.IsNearlyZero())continue;
                    const double To=V::DistSquared(Watch.Eye,It->LastMuzzle);
                    if(To<FMath::Square(4870.) && To<V::DistSquared(Watch.Eye,Report))Report=It->LastMuzzle;
                }
            }
            if(Report!=Far)
            {
                bool Startled=false;
                for(auto& Flock:Flocks)if(!Flock.Kind().Lantern && Flock.Flushed>6. &&
                    V::DistSquared2D(Report,Stage(Flock).GetLocation())<FMath::Square(6870.))
                {
                    Flock.Flushed=0.;
                    Startled=true;
                }
                if(Startled && Clock-Chirp>5.)
                {
                    Chirp=Clock;
                    Land->GetWorld()->GetSubsystem<UNightSound>()->Event(ENightSoundEvent::Birds,Report+V(0,0,706));
                }
            }
        }
        for(FFlock& Flock:Flocks)Present(Flock,Watch,Dt);
    }

    void Release()
    {
        for(FFlock& Flock:Flocks)
            if(UProceduralMeshComponent* Skin=Flock.Skin.Get())Skin->DestroyComponent();
    }
};
}

struct FFlightArt::FAviary:HighRoost::FSky {};

void FFlightArt::Begin(USceneComponent* Landscape)
{
    if(Aviary)Aviary->Release();
    Aviary.Reset();
    if(!FApp::CanEverRender() || !IsValid(Landscape) || !Landscape->GetOwner())return;
    Aviary=MakePimpl<FAviary>();
    Aviary->Raise(Landscape);
}

void FFlightArt::Tick(float SecondsDelta)
{
    // A long hitch slows the birds for a moment instead of making them jump.
    if(Aviary && SecondsDelta>0.f)Aviary->Advance(FMath::Min(double(SecondsDelta),.1));
}
}

namespace ShoalArt::HighRoost
{
struct FRange
{
    struct FMark
    {
        int Id;
        V Center;
        double Padding;
        int Index;
    };
    struct FPass
    {
        FFlock Flock;
        TArray<FMark,TInlineAllocator<8>> Marks;
    };
    TWeakObjectPtr<ANightState> State;
    TArray<FHaunt> Surveyed;
    TMap<int,FPass> Nearby;
    double Clock=0.;

    void Locate(const ANightMode& Host)
    {
        if(Surveyed.IsEmpty())
        {
            Surveyed=Survey();
            Surveyed.Add({FVector2D::ZeroVector,0.,.0433,Lamplighter,1000});
        }
        TSet<int> Wanted;
        Wanted.Add(1000);
        // Use the same four closest haunts as the client. A remote teammate
        // on another coast still gets hit tests in their own location.
        for(const ANightFighter* Player:Host.Fighters)
        {
            if(!IsValid(Player) || Player->Bot || !Player->Alive())continue;
            const FVector2D Here(Player->GetActorLocation());
            TArray<TPair<double,int>,TInlineAllocator<128>> Ranked;
            for(const auto& Haunt:Surveyed)if(Haunt.Number!=1000)
                Ranked.Emplace(FVector2D::DistSquared(Haunt.At,Here),Haunt.Number);
            Ranked.Sort([](const auto& A,const auto& B){return A.Key==B.Key?A.Value<B.Value:A.Key<B.Key;});
            for(int I=0;I<FMath::Min(FSky::Regulars,Ranked.Num());++I)Wanted.Add(Ranked[I].Value);
        }
        for(auto It=Nearby.CreateIterator();It;++It)if(!Wanted.Contains(It.Key()))It.RemoveCurrent();
        for(int Id:Wanted)if(!Nearby.Contains(Id))
        {
            auto& Entry=Nearby.Add(Id);
            Entry.Flock.Plan(Id==1000?Surveyed.Last():Surveyed[Id],false);
        }
    }

    bool Pulse(int Id)
    {
        auto* Game=State.Get();
        if(!Game || SinceEvent(Game,Id)>=0.)return false;
        auto& Event=Game->BirdEvents.AddDefaulted_GetRef();
        Event.Id=Id;
        Event.At=NightRules::Now(Game->GetWorld());
        Game->ForceNetUpdate();
        return true;
    }

    void Advance(ANightMode& Host,bool Scan,bool Listen)
    {
        State=Host.Match.Get();
        Clock=NightRules::Now(Host.GetWorld());
        if(Scan)
        {
            Host.Match->BirdEvents.RemoveAllSwap([this](const auto& Event)
                {return Event.Id<0 && Clock-Event.At>6.;},EAllowShrinking::No);
            Locate(Host);
        }
        for(auto& Entry:Nearby)
        {
            auto& Flock=Entry.Value.Flock;
            const int Alert=-1-Flock.Haunt.Number;
            if(Listen && !Flock.Kind().Lantern && SinceEvent(State.Get(),Alert)<0.)
            {
                const V Heart=Flock.Course.Read(Clock+Flock.Start-Flock.Middle).At;
                for(const ANightFighter* Fighter:Host.Fighters)
                {
                    if(!IsValid(Fighter) || Clock-Fighter->LastShot>.19 || Fighter->LastMuzzle.IsNearlyZero())continue;
                    if(V::DistSquared2D(Fighter->LastMuzzle,Heart)<FMath::Square(6870.)){Pulse(Alert);break;}
                }
            }
            const double Scare=SinceEvent(State.Get(),Alert);
            Flock.Flushed=Scare<0.?8.:Scare;
            auto& Marks=Entry.Value.Marks;
            Marks.Reset();
            for(int J=0;J<Flock.Birds.Num();++J)
            {
                const FBird& Bird=Flock.Birds[J];
                if(SinceEvent(State.Get(),Bird.Index)>=0.)continue;
                const double Pad=FMath::Abs(Bird.Side)+FMath::Abs(Bird.Lift)+
                    Flock.Kind().Span*(1.55+Flock.Kind().Habit.Weave)+(Scare<0.?0.:850.);
                Marks.Add({Bird.Index,Flock.Course.Read(Clock+Flock.Start-Bird.Lag).At,Pad,J});
            }
        }
    }

    FWingContact Body(const FFlock& Flock,const FMark& Mark) const
    {
        FWingContact Out;
        Fly(Flock,Flock.Birds[Mark.Index],Clock+Flock.Start,FWatch{},FTransform::Identity,nullptr,nullptr,&Out);
        return Out;
    }

    int Trace(V From,V Axis,FNightContact& Hit) const
    {
        int Best=INDEX_NONE;
        for(const auto& Entry:Nearby)
        {
            const auto& Flock=Entry.Value.Flock;
            for(const FMark& Mark:Entry.Value.Marks)
            {
                const V Gap=Mark.Center-From;
                const double Along=FMath::Clamp(Gap|Axis,0.,Hit.Distance);
                if((Gap-Axis*Along).SizeSquared()>Mark.Padding*Mark.Padding)continue;
                if(SinceEvent(State.Get(),Mark.Id)>=0.)continue;
                if(Body(Flock,Mark).Trace(From,Axis,Hit))Best=-Mark.Id-2;
            }
        }
        return Best;
    }
};
}

void FNightWildlife::AdvanceSky(ANightMode& Host,bool Survey,bool ListenForShots)
{
    if(!Sky)Sky=MakeShared<ShoalArt::HighRoost::FRange>();
    Sky->Advance(Host,Survey,ListenForShots);
}
int FNightWildlife::TraceSky(FVector From,FVector Axis,FNightContact& Contact) const
{
    return Sky?Sky->Trace(From,Axis,Contact):INDEX_NONE;
}
bool FNightWildlife::HitBird(int Id)
{
    return Sky?Sky->Pulse(Id):false;
}

#if !UE_BUILD_SHIPPING
bool FNightWildlife::CheckSky()
{
    if(!Sky || !Sky->State.IsValid())return false;
    int Count=0;
    for(const auto& Pair:Sky->Nearby)
    {
        const auto& Flock=Pair.Value.Flock;
        for(const auto& Mark:Pair.Value.Marks)
        {
            const auto Body=Sky->Body(Flock,Mark);
            const FVector Axis=Body.Frame.GetUnitAxis(EAxis::X);
            const FVector From=Body.Frame.GetLocation()-Axis*(Body.Chest.X+15.);
            FNightContact Hit;
            Hit.Distance=Body.Chest.X+15.;
            const int Id=TraceSky(From,Axis,Hit);
            if(Id!=-Mark.Id-2 || Hit.Distance<=0.)return false;
            this->Hit(Id);
            Hit.Distance=Body.Chest.X+15.;
            if(TraceSky(From,Axis,Hit)==Id)return false;
            ++Count;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Flight contacts verified %d birds in %d flocks"),Count,Sky->Nearby.Num());
    return Count>1;
}
#endif
