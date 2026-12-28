#include "NightLandscape.h"
#include "Misc/App.h"

// Rainspire, the mesa fortress of Blossom Wood, in local centimetres. The main
// gate looks along +X and the ground is the level lawn at Z=0.
//
//   ground  gate and two guardrooms, the deep court, feast hall (+Y), mask
//           workshop (-Y), the temple aisles and the seed vault
//   360     gate decks, rampart and bastion, two patios, the stone bridge, the
//           temple terrace and the rain shrine
//   720     temple roof, with an open oculus to drop through into the shrine
//
// The +Y flank is whole. The -Y flank was breached long ago. A stair climbs
// through the gap, and the broken wall beside it can be leapt in 90 cm steps.
//
// Walls stand on the ground, slabs lie on walls, and all that is built on a slab
// rests on it or on the wall below. Panels, collision, supports, sockets and
// walks never depend on whether this process can draw. Only trim is skipped on
// a headless server.
namespace ShoalArt
{
void Rainspire(FNightLandscape& Site,FVector Origin,double Yaw);

namespace RainspireArt
{
using V=FVector;
using Q=FQuat;
using Part=ENightPart;
using Stain=Reef::FPaint;
using FMesh=Reef::FReefMesh;

constexpr double FullTurn=UE_DOUBLE_TWO_PI,HalfTurn=UE_DOUBLE_PI,QuarterTurn=UE_DOUBLE_HALF_PI;
// Finished walking levels, the depth of a slab and the clear height of a door.
constexpr double LevelOne=360.,LevelTwo=720.,SlabDeep=26.,DoorTall=262.;
constexpr double SoffitOne=LevelOne-SlabDeep,SoffitTwo=LevelTwo-SlabDeep;
// Walls are buried this far, so that no footing shows on the lawn.
constexpr double Rooted=-40.;

const Stain Plum(0x4a2b4d,.9f),Clay(0xa64b42,.9f),Terra(0xcf6a48,.88f),Apricot(0xefa367,.88f),Cream(0xfbdeaf,.86f);
const Stain MossDeep(0x14664a,.92f),Moss(0x2aa45f,.9f),MossLit(0x93db5e,.88f);
const Stain Gilt(0xffbd42,.32f,.55f,.16f),Amber(0xffb24c,.34f,.06f,.85f),Ember(0xff7a3a,.38f,.05f,.9f);
const Stain Jade(0x17a58d,.34f,.1f),Mint(0x8df0cd,.36f,.04f,.1f),Lagoon(0x0d5660,.42f,.12f);
const Stain Bark(0x6b3d3c,.86f),Umber(0x93503f,.76f),Vinewood(0x2a7547,.74f);
const Stain Petal(0xff6fa8,.56f),Blush(0xffc2da,.56f),Lilac(0xb98af0,.56f),Pollen(0xffcf55,.44f,0.f,.4f);

static Stain Blend(const Stain& A,const Stain& B,double T)
{
    const float U=float(FMath::Clamp(T,0.,1.));
    return Stain(FMath::Lerp(A.Color,B.Color,U),FMath::Lerp(A.Rough,B.Rough,U),FMath::Lerp(A.Metal,B.Metal,U));
}
static Stain Shade(Stain Tone,double Light)
{
    const float Glow=Tone.Color.A;
    Tone.Color*=float(Light);
    Tone.Color.A=Glow;
    return Tone;
}
// Cloth reads its share of each gust from the channel that holds roughness.
static Stain Sway(Stain Tone,double Slack)
{
    Tone.Rough=float(Slack);
    Tone.Metal=0.f;
    return Tone;
}
// Leans a paint towards another colour. Its own finish and glow stay.
static Stain Dyed(Stain Tone,const Stain& Toward,double T)
{
    const float Glow=Tone.Color.A;
    Tone.Color=FMath::Lerp(Tone.Color,Toward.Color,float(T));
    Tone.Color.A=Glow;
    return Tone;
}
static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}

// A point on the smooth way through a few knots, so many spans from the first.
static V Through(const TArray<V>& Knots,double Spans)
{
    const int Last=Knots.Num()-1,K=FMath::Clamp(int(Spans),0,Last-1);
    const double U=Spans-K;
    const V A=Knots[FMath::Max(K-1,0)],B=Knots[K],D=Knots[K+1],E=Knots[FMath::Min(K+2,Last)];
    return B+((D-A)+((A*2.-B*5.+D*4.-E)+((B-D)*3.+E-A)*U)*U)*(.5*U);
}
// Lights all corners from First on, and the triangles from Start on, as one soft body. A
// corner leans with the faces around it and the broad ones count for most.
static void Soften(FMesh& Mesh,int First,int Start)
{
    for(int K=First;K<Mesh.P.Num();++K)Mesh.N[K]=V::ZeroVector;
    for(int T=Start;T<Mesh.I.Num();T+=3)
    {
        const int A=Mesh.I[T],B=Mesh.I[T+1],D=Mesh.I[T+2];
        const V Face=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        for(int Corner:{A,B,D})Mesh.N[Corner]+=Face;
    }
    for(int K=First;K<Mesh.P.Num();++K)Mesh.N[K]=Mesh.N[K].GetSafeNormal(1.e-12,V::UpVector);
}
// A small leaf has six folds between seven corners: the heel, then left, rib and right, then
// left and right again further on, and the tip.
constexpr int Folds[6][3]={{0,1,2},{0,2,3},{1,4,2},{2,5,3},{2,4,6},{2,6,5}};
// A larger leaf has ten folds between ten corners: the heel, three up the left edge, three up
// the right, two on the rib and the tip.
constexpr int Pleats[10][3]={{0,1,7},{1,2,7},{2,8,7},{2,3,8},{3,9,8},{0,7,4},{4,7,5},{5,7,8},{5,8,6},{6,8,9}};
/** One corner of a leaf that stands on a stalk: how far along it lies, how far to the right and
 *  how high, as shares of the length and of half the breadth, and the light on it. */
struct FCorner
{
    double Along,Side,Rise,Light;
};
// Where the stalk springs from the stem, the left side of its far end and three places up the
// left edge, the same on the right, the tip, and two places on the rib. The left edge fills out
// a little before the right one, so that a leaf does not look stamped.
constexpr FCorner Stalked[]={
    {0.,0.,0.,.6},{.17,-.085,.14,.74},{.27,-.6,.3,.85},{.42,-.95,.44,.92},{.65,-.87,.38,1.},
    {.17,.085,.14,.8},{.28,.48,.27,.94},{.47,.9,.42,1.02},{.72,.8,.36,1.08},
    {1.,0.,-.12,1.14},{.46,0.,.2,1.04},{.74,0.,.16,1.1}};
// Its folds. A small one has a single place on the rib, which does for both.
constexpr int Blades[12][3]={{0,1,5},{1,10,5},{1,2,10},{2,3,10},{3,11,10},{3,4,11},{4,9,11},{5,10,6},{6,10,7},{7,10,11},{7,11,8},{8,11,9}};

/** One ring of a turned form: radius, height up the axis and paint. The same ring written
 *  twice is a seam, where the colour and the light may break. */
struct FRing
{
    double R,Z;
    Stain Tone;
};
/** One line along a frond, at a share of its breadth from the rib. Rise is its height, as a
 *  share of the same breadth. Light and Pale are how it is painted, and Swell is how far the
 *  blade puffs up there between two veins. */
struct FStrand
{
    double Out,Rise,Light,Pale,Swell;
};
// A carved feather in the plane of a face. Bow lifts its middle out of the wall,
// Bend sweeps it sideways and the two stains run from the quill up to the tip.
struct FQuill
{
    V Root,Tip;
    double Wide,Bow,Bend;
    Stain Low,High;
    bool Spotted=false;
};
// Half of a blade, from the crest of its rib out to the edge. A great frond has a round rib
// between two grooves and rolls its edge right under. Lesser ones make do with fewer lines.
// The second line is the flank of the rib. Without it the broad lobes would outweigh the
// rib and light it flat.
constexpr FStrand Broadleaf[]={
    {0.,.062,1.16,.26,0.},{.04,.036,1.03,.12,0.},{.1,-.004,.84,0.,.2},{.36,.014,.98,0.,1.},
    {.7,-.06,1.03,.05,.9},{.93,-.19,1.1,.14,.4},{1.,-.3,.98,.1,0.},{.955,-.385,.74,0.,0.}};
constexpr FStrand Narrowleaf[]={
    {0.,.055,1.16,.25,0.},{.045,.031,1.02,.12,0.},{.11,-.004,.86,0.,.2},{.44,.01,.99,0.,1.},{.82,-.11,1.06,.08,.7},{1.,-.29,.98,.1,0.}};
constexpr FStrand Budleaf[]={{0.,.05,1.16,.24,0.},{.09,0.,.9,.02,.2},{.56,.025,1.,0.,1.},{1.,-.25,.95,.07,0.}};

/** A range along one axis. */
struct FSpan
{
    double Lo,Hi;
    double Mid() const {return (Lo+Hi)*.5;}
    double Half() const {return (Hi-Lo)*.5;}
};
// A span on the +Y half of the plan, or its mirror image on the other.
static FSpan Flip(double Side,double Near,double Far)
{
    return Side>0.?FSpan{Near,Far}:FSpan{-Far,-Near};
}
/** An opening in a wall, along its length and from sill to head. */
struct FGap
{
    double Lo,Hi,Sill,Head;
};
static FGap Doorway(FSpan Y,double Floor=0.){return {Y.Lo,Y.Hi,Floor>0.?Floor:Rooted,Floor+DoorTall};}

/** One face of the building. X points out, Y runs along it and Z is up. */
struct FFace
{
    V Foot;
    Q Turn;
    FFace(V In,double Angle):Foot(In),Turn(V::UpVector,Angle){}
    V At(double X,double Y,double Z) const {return Foot+Turn.RotateVector(V(X,Y,Z));}
    V Out() const {return Turn.GetAxisX();}
    V Along() const {return Turn.GetAxisY();}
    FFace Shift(double X,double Y=0.,double Z=0.,double Angle=0.) const
    {
        FFace Moved=*this;
        Moved.Foot=At(X,Y,Z);
        Moved.Turn=Turn*Q(V::UpVector,Angle);
        return Moved;
    }
};
const FFace Lot(V(0.,0.,0.),0.);
// Lays the axis of a lathe along the outward X of a face.
const Q Upright(.5,.5,.5,.5);

// The mesa's painted beds run level around the whole fortress. One storey of
// them repeats every 360 cm, and they pale from plum and clay to cream.
struct FBed
{
    double Top,Proud;
    uint32 Low,Middle,High;
};
constexpr FBed Beds[]={
    {26.,6.,0x4a2b4d,0x2c6f52,0xe99a72},
    {104.,0.,0xa64b42,0xd06b4c,0xf0b088},
    {126.,3.,0xe79c63,0xfad9a3,0xffe6bf},
    {214.,0.,0xc55f44,0xe38a5b,0xf2a99a},
    {236.,4.,0xf7d39b,0x1ea38c,0xfff0d2},
    {318.,0.,0xd97850,0xf0a56c,0xe9a2b4},
    {360.,6.,0xf1ab6c,0xfde3b4,0xffe9c9}};

/** A level cut through a crag, with half its depth and half its breadth. */
struct FCut
{
    double Z,X,Y,Deep,Wide;
    V Heart() const {return V(X,Y,Z);}
};
static FCut Between(const FCut& A,const FCut& B,double U)
{
    return {FMath::Lerp(A.Z,B.Z,U),FMath::Lerp(A.X,B.X,U),FMath::Lerp(A.Y,B.Y,U),
            FMath::Lerp(A.Deep,B.Deep,U),FMath::Lerp(A.Wide,B.Wide,U)};
}

struct FKeeper
{
    FNightBuild Kit;
    const bool Ornate;

    // Panels that carry something built later. Index 0 is the -Y side.
    int FrontMid[2]={},FrontEnd[2]={},SideFront[2]={},SideMid[2]={},SideRear[2]={},Rear[2]={},RearEnd[2]={};
    int VaultFront[2]={},VaultSide[2][2]={},VaultPost[2]={};
    int Terrace[2]={},TerraceEnd[2]={},SideDeck[2][2]={},ShrineFloor[2][2]={},ShrineAisle[2]={};
    int ShrineFront[2]={},ShrineSide[2][2]={},ShrineRear[2]={},ShrinePost[2][2]={},ShrineHead=0;
    int RoofFront[2]={},RoofSide[2]={},RoofRear[2]={},RoofMid=0,Landing[2]={};
    int WingInner[2][3]={},WingOuter[2][3]={},WingEnd[2]={},WingRear[2]={},WingPost[2][3]={},Patio[2][4]={};
    int Pier[2]={},BridgeSide[2]={},BridgeMid=0;
    int GateFront[2]={},GateInner[2]={},GateDeck[2]={},GateSpan=0;
    int Curtain[2]={},Bastion[2]={},Sally[3]={},Tusk[2][5]={};

    FKeeper(FNightLandscape& Site,V Origin,double Yaw):Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()){}

    // Panels and collision. These run on every machine.
    int Make(Part Kind,std::initializer_list<int> Under,int Strength=0);
    void Body(int Id,const FFace& F,FSpan X,FSpan Y,FSpan Z);
    void Strata(int Id,const FFace& F,FSpan X,FSpan Y,FSpan Z,bool Hewn=false);
    void Wall(int Id,FSpan X,FSpan Y,FSpan Z,std::initializer_list<FGap> Gaps={},bool Hewn=false);
    int Slab(FSpan X,FSpan Y,double Top,std::initializer_list<int> Under);
    int Parapet(const FFace& F,double Half,std::initializer_list<double> Merlons,std::initializer_list<int> Under);
    int Flight(V Start,double Yaw,double Run,double Rise,double Width);
    void Pillar(int Id,V Foot,double Half,double Tall);
    void Vault(int Id,const FFace& F,FSpan X,double Half,double Spring,int Count,double Ease=0.);
    void Mound(int Id,FSpan X,FSpan Y,FSpan Z);
    void Crag(int Id,const FCut& Low,const FCut& High,bool Sharp,int Seed);
    void Tree(int Id,V Foot,double Yaw,double Size,int Seed);
    int Trough(const FFace& F,double Long,double Deep,std::initializer_list<int> Under);
    int Table(const FFace& F,double Long,double Deep,double Tall,std::initializer_list<int> Under);
    int Basin(const FFace& F,double Long,double Deep,double Tall,std::initializer_list<int> Under);
    void Shelf(int Id,const FFace& F,double Half,double Deep,double Tall,bool Pigment);
    void Crate(int Id,const FFace& F,double Long,double Deep,FSpan Z);

    // Art. All of it does nothing on a headless server.
    void Flags(int Id,FSpan X,FSpan Y,double Top);
    void Cushion(FMesh& Mesh,V Where,double Radius,const Stain& Low,const Stain& High,double Twist);
    void Roots(int Id,const FFace& F,FSpan Y,double Top,int Count);
    void Bud(int Id,V Heart,double Size);
    void Urn(int Id,V Foot,double Radius,double Tall,const Stain& Low,const Stain& High);
    void Trim(int Id,const FFace& F,FSpan X,FSpan Y,FSpan Z,const Stain& Tone,double Ease=0.);
    void Tint(int Id,const FFace& F,FSpan X,FSpan Y,FSpan Z,const Stain& Low,const Stain& High,double Ease=0.);
    void Worn(int Id,V Middle,V Half,Q Pose,double Ease,const Stain& Tone,bool Let=false);
    void Layers(int Id,const FFace& F,FSpan X,FSpan Y,FSpan Z,bool ProudX,bool ProudY,bool Hewn=false);
    void Ashlar(int Id,const FFace& F,double Half,FSpan Z,const Stain& Tone);
    void Turned(int Id,V Foot,double Lo,double Hi,double R0,double R1,const Stain& Tone,int Steps,Q Pose=Q::Identity);
    void Disc(int Id,const FFace& F,double Y,double Z,double Lo,double Hi,double R0,double R1,const Stain& Tone,int Steps);
    void Quad(FMesh& Mesh,V A,V B,V D,V E,const Stain& Tone);
    template<class TForm,class TTone> void Mould(FMesh& Mesh,int Rows,int Cols,bool Closed,TForm Form,TTone Tone);
    void Spin(FMesh& Mesh,V Foot,Q Pose,double Size,int Steps,std::initializer_list<FRing> Rings,double Dent=0.);
    void Polish(FMesh& Mesh,V Foot,Q Pose,double Size,int Steps,std::initializer_list<FRing> Rings,bool Dressed=false);
    void Gem(int Id,const FFace& F,double Y,double Z,double Radius,double Proud,const Stain& Tone);
    void Ripple(int Id,const FFace& F,double Y,double Z,double Radius,double Relief,const Stain& Tone,double Proud=0.);
    void Stem(FMesh& Mesh,const TArray<V>& Path,double R0,double R1,const Stain& Tone,int Sides=6,int Cuts=2,double Slack=-1.,double Flute=0.,double Joint=0.);
    void Leaf(FMesh& Mesh,V From,V Tip,V Flat,double Wide,const Stain& Tone,double Blunt=0.);
    void Sprig(FMesh& Mesh,V From,V Tip,V Flat,double Wide,const Stain& Tone);
    void Frond(FMesh& Mesh,V From,V Tip,V Flat,double Wide,double Arch,const Stain& Heel,const Stain& Point,double Curl=.16);
    void Blossom(FMesh& Mesh,V Where,V Look,double Size,const Stain& Tone,double Twist);
    void Flower(FMesh& Mesh,V Seat,V Where,V Look,double Size,const Stain& Tone,double Twist);
    void Creeper(int Id,const TArray<V>& Path,V Away,double Girth,double Size,int Every,int Curl=0,const V* Core=nullptr);
    void Hang(int Id,V Knot,double Drop,double Size,int Seed,V Heel=V::ZeroVector);
    void Drape(int Id,const FFace& F,FSpan Y,double Top,double Reach,int Seed);
    void Bolster(int Id,const FFace& F,double Half,double Deep,FSpan Z,const Stain& Low,const Stain& High,int Seed);
    void Cap(int Id,FSpan X,FSpan Y,double Top,double Reach,int Seed);
    void Sun(int Id,const FFace& F,double Y,double Z,double Radius,double Reach,int Rays,double Proud=4.);
    void Portal(int Near,int Far,int Head,const FFace& F,double Half,bool Crest);
    void Window(int Id,const FFace& F,double Half,double Sill,double Head);
    void Eye(int Id,const FFace& F,double Y,double Z,double Radius);
    void Drip(int Id,V Heel,double Long,double Radius,bool Tear=false);
    void Carve(int Id,const FFace& F,FSpan Y,FSpan Z,double Deep,double Swell,double Ease,double Taper,const Stain& Low,const Stain& High,int Split=0,double Lead=0.);
    void Moulding(int Id,const FFace& F,double Half,double Bow,double Size,std::initializer_list<FVector2D> Section,const Stain& Low,const Stain& High);
    void Guardian(int Id,const FFace& F,double Size,bool Plumed=false);
    void Frieze(int Id,const FFace& F,FSpan Y,double Z);
    void Arch(int Id,const FFace& F,FSpan X,double Half,double Spring,double Crown,int Count,double Ease=0.);
    void Lantern(int Id,V Hook,double Cord,double Radius);
    void Pinion(FMesh& Mesh,const FFace& F,const FQuill& Feather);
    void Sunbird(int Id,const FFace& F,double Hand);
    void Sunstone(int Id,const FFace& F,double Radius,double Proud,const Stain& Heart);
    void Mantle(int Id,const FFace& F);
    void GateArch(const FFace& F);
    void GateCeiling();

    // The fortress, in the order it is built.
    void TempleGround();
    void TempleFloors();
    void ShrineWalls();
    void TempleRoof();
    void TempleFace();
    void Flights();
    void Wing(int K);
    void Bridge();
    void Gate();
    void Rampart();
    void Breach();
    void Skyline();
    void Court();
    void Rooms();
    void Planting();
    void Routes();
    void Build();
};

int FKeeper::Make(Part Kind,std::initializer_list<int> Under,int Strength)
{
    const int Id=Kit.Panel(Kind,Strength);
    for(int Support:Under)Kit.RestOn(Id,Support);
    return Id;
}
void FKeeper::Body(int Id,const FFace& F,FSpan X,FSpan Y,FSpan Z)
{
    Kit.Block(Id,F.At(X.Mid(),Y.Mid(),Z.Mid()),V(X.Half(),Y.Half(),Z.Half()),F.Turn);
}
// Cut stone and timber keep their arrises sharp unless they are given some Ease. Metal and
// glaze are always worn a little round, which is what catches the light on them. A worn piece
// that starts within a centimetre behind the face it is fixed to is let into the wall there.
void FKeeper::Trim(int Id,const FFace& F,FSpan X,FSpan Y,FSpan Z,const Stain& Tone,double Ease)
{
    if(!Ornate)return;
    const V Middle=F.At(X.Mid(),Y.Mid(),Z.Mid()),Half(X.Half(),Y.Half(),Z.Half());
    if(Ease<=0. && Tone.Rough<.6f)Ease=1.5;
    if(Ease>0.)Worn(Id,Middle,Half,F.Turn,FMath::Min(Ease,.75*Half.GetMin()),Tone,X.Lo<0. && X.Lo>-1.1);
    else Kit.Box(Id,Middle,Half,Tone,F.Turn);
}
// A box with its edges and corners taken off. Every corner of a face keeps the light of that
// face, so the broad sides stay flat and only the narrow arris between them turns. It has
// no more vertices than a plain box. One that is let into a wall has no back, and its sides run
// straight down into the stone.
void FKeeper::Worn(int Id,V Middle,V Half,Q Pose,double Ease,const Stain& Tone,bool Let)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const V Core=Half-V(Ease);
    // Corner K has a bit for each axis, and one vertex on each of the three faces it joins.
    int Slots[24];
    for(int K=0;K<8;++K)
    {
        const V Way(K&1?1.:-1.,K&2?1.:-1.,K&4?1.:-1.);
        const bool Buried=Let && Way.X<0.;
        for(int Axis=0;Axis<3;++Axis)
        {
            Slots[3*K+Axis]=Buried && Axis==0?INDEX_NONE:Mesh.P.Num();
            if(Buried && Axis==0)continue;
            V Spot=Way*Core,Out=V::ZeroVector;
            if(Buried)Spot.X=-Half.X;
            Spot[Axis]=Way[Axis]*Half[Axis];
            Out[Axis]=Way[Axis];
            Mesh.Vertex(Kit.At(Middle+Pose.RotateVector(Spot)),Kit.Heading.RotateVector(Pose.RotateVector(Out)),Tone);
        }
    }
    // The normals tell which side is out. Whatever would touch the missing back is left out too.
    auto Face=[&](int One,int Two,int Three)
    {
        const int A=Slots[One],B=Slots[Two],D=Slots[Three];
        if(A<0 || B<0 || D<0)return;
        const V Front=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        const bool Back=(Front|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))<0.;
        Mesh.Tri(A,Back?D:B,Back?B:D);
    };
    auto Cell=[&](int A,int B,int D,int E){Face(A,B,D);Face(A,D,E);};
    for(int Axis=0;Axis<3;++Axis)
    {
        const int Next=(Axis+1)%3,Last=(Axis+2)%3,T=1<<Axis,U=1<<Next,W=1<<Last;
        for(int End:{0,T})Cell(3*End+Axis,3*(End|U)+Axis,3*(End|U|W)+Axis,3*(End|W)+Axis);
        // The four arrises along this axis join the faces of the other two.
        for(int Edge:{0,U,W,U|W})Cell(3*Edge+Next,3*(Edge|T)+Next,3*(Edge|T)+Last,3*Edge+Last);
    }
    for(int K=0;K<8;++K)Face(3*K,3*K+1,3*K+2);
}
// A box washed from one colour at its foot to another at its head.
void FKeeper::Tint(int Id,const FFace& F,FSpan X,FSpan Y,FSpan Z,const Stain& Low,const Stain& High,double Ease)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const int First=Mesh.P.Num();
    Trim(Id,F,X,Y,Z,Low,Ease);
    double Bottom=DBL_MAX,Top=-DBL_MAX;
    for(int K=First;K<Mesh.P.Num();++K)
    {
        Bottom=FMath::Min(Bottom,double(Mesh.P[K].Z));
        Top=FMath::Max(Top,double(Mesh.P[K].Z));
    }
    const double Tall=FMath::Max(1.,Top-Bottom);
    for(int K=First;K<Mesh.P.Num();++K)
        Mesh.Colors[K]=FMath::Lerp(Low.Color,High.Color,float((Mesh.P[K].Z-Bottom)/Tall));
}
// The beds stand proud across a wall and never along it, so that neighbours in
// one plane still meet flush.
void FKeeper::Layers(int Id,const FFace& F,FSpan X,FSpan Y,FSpan Z,bool ProudX,bool ProudY,bool Hewn)
{
    if(!Ornate)return;
    const double Foot=F.Foot.Z+Z.Lo,Head=F.Foot.Z+Z.Hi;
    for(int Storey=0;Storey<5;++Storey)for(int K=0;K<UE_ARRAY_COUNT(Beds);++K)
    {
        const FBed& Bed=Beds[K];
        const double Seam=K?Storey*LevelOne+Beds[K-1].Top:Storey?Storey*LevelOne:Rooted*2.;
        const double Lo=FMath::Max(Foot,Seam),Hi=FMath::Min(Head,Storey*LevelOne+Bed.Top);
        if(Hi-Lo<2.)continue;
        const Stain Tone(Storey==0?Bed.Low:Storey==1?Bed.Middle:Bed.High,.88f);
        const double GrowX=ProudX?Bed.Proud:0.,GrowY=ProudY?Bed.Proud:0.;
        if(Hewn && ProudX!=ProudY && Hi-Lo>=9.)
        {
            // Recess the bed on the two dressed faces. This leaves the old
            // ledges, window reveals and every collision surface intact.
            const double DX=GrowX-(ProudX?1.65:0.),DY=GrowY-(ProudY?1.65:0.);
            const FSpan Height{Lo-F.Foot.Z,Hi-F.Foot.Z};
            Tint(Id,F,{X.Lo-DX,X.Hi+DX},{Y.Lo-DY,Y.Hi+DY},Height,Shade(Tone,.55),Shade(Tone,.79));
            for(double S:{-1.,1.})
            {
                const FFace Side=ProudX?F.Shift(X.Mid()+S*(X.Half()+GrowX),Y.Mid(),0.,S>0.?0.:HalfTurn)
                                       :F.Shift(X.Mid(),Y.Mid()+S*(Y.Half()+GrowY),0.,S*QuarterTurn);
                Ashlar(Id,Side,ProudX?Y.Half():X.Half(),Height,Tone);
            }
            continue;
        }
        Tint(Id,F,{X.Lo-GrowX,X.Hi+GrowX},{Y.Lo-GrowY,Y.Hi+GrowY},{Lo-F.Foot.Z,Hi-F.Foot.Z},Shade(Tone,.82),Shade(Tone,1.06));
    }
}
void FKeeper::Strata(int Id,const FFace& F,FSpan X,FSpan Y,FSpan Z,bool Hewn)
{
    Body(Id,F,X,Y,Z);
    Layers(Id,F,X,Y,Z,X.Half()<1.3*Y.Half(),Y.Half()<1.3*X.Half(),Hewn);
}
// A wall in the frame of the lot, with its openings left out. They are measured
// along whichever side is longer, and listed in order.
void FKeeper::Wall(int Id,FSpan X,FSpan Y,FSpan Z,std::initializer_list<FGap> Gaps,bool Hewn)
{
    const bool Long=X.Half()>Y.Half();
    const FSpan Whole=Long?X:Y;
    auto Piece=[&](double Lo,double Hi,FSpan Tall)
    {
        if(Hi-Lo<1. || Tall.Hi-Tall.Lo<1.)return;
        const FSpan Wide=Long?FSpan{Lo,Hi}:X,Deep=Long?Y:FSpan{Lo,Hi};
        Body(Id,Lot,Wide,Deep,Tall);
        Layers(Id,Lot,Wide,Deep,Tall,!Long,Long,Hewn);
    };
    double From=Whole.Lo;
    for(const FGap& Gap:Gaps)
    {
        Piece(From,Gap.Lo,Z);
        Piece(Gap.Lo,Gap.Hi,{Z.Lo,Gap.Sill});
        Piece(Gap.Lo,Gap.Hi,{Gap.Head,Z.Hi});
        From=Gap.Hi;
    }
    Piece(From,Whole.Hi,Z);
}
// A stone deck, laid from wall to wall.
int FKeeper::Slab(FSpan X,FSpan Y,double Top,std::initializer_list<int> Under)
{
    const int Id=Make(Part::Floor,Under);
    Body(Id,Lot,X,Y,{Top-SlabDeep,Top});
    Tint(Id,Lot,X,Y,{Top-SlabDeep,Top-.6},Shade(Apricot,.78),Cream);
    Flags(Id,X,Y,Top);
    return Id;
}
// Solid masonry with a paved top.
void FKeeper::Mound(int Id,FSpan X,FSpan Y,FSpan Z)
{
    Body(Id,Lot,X,Y,Z);
    Layers(Id,Lot,X,Y,{Z.Lo,Z.Hi-.6},true,true);
    Flags(Id,X,Y,Z.Hi);
}
// Worn flags in a bed of moss. The moss has taken some of them back.
void FKeeper::Flags(int Id,FSpan X,FSpan Y,double Top)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    auto Flag=[&](FSpan U,FSpan W,double Up,const Stain& Tone)
    {
        Quad(Mesh,V(U.Lo,W.Lo,Up),V(U.Hi,W.Lo,Up),V(U.Hi,W.Hi,Up),V(U.Lo,W.Hi,Up),Tone);
    };
    Flag(X,Y,Top,MossDeep);
    FRandomStream Mason(int(X.Mid()*7.+Y.Mid()*13.+Top));
    const int Rows=FMath::Max(1,FMath::RoundToInt32(X.Half()/47.)),Lanes=FMath::Max(1,FMath::RoundToInt32(Y.Half()/47.));
    for(int J=0;J<Rows;++J)for(int K=0;K<Lanes;++K)
    {
        const float Luck=Mason.FRand(),Wear=Mason.FRand();
        if(Luck<.08f)continue;
        const FSpan U{FMath::Lerp(X.Lo,X.Hi,double(J)/Rows)+2.4,FMath::Lerp(X.Lo,X.Hi,(J+1.)/Rows)-2.4};
        const FSpan W{FMath::Lerp(Y.Lo,Y.Hi,double(K)/Lanes)+2.4,FMath::Lerp(Y.Lo,Y.Hi,(K+1.)/Lanes)-2.4};
        Flag(U,W,Top+.6,Luck<.2f?Blend(Moss,Apricot,.3+.3*Wear):Shade(Blend(Apricot,Cream,Wear),.84+.16*Luck));
    }
}
// Breastwork 92 cm tall. It hides a crouched body, and a standing aim at 136 cm
// clears it. The merlons cover a standing one. F is on the walk, on the centre
// line of the wall, and looks out over the edge.
int FKeeper::Parapet(const FFace& F,double Half,std::initializer_list<double> Merlons,std::initializer_list<int> Under)
{
    const int Id=Make(Part::Masonry,Under,180);
    Body(Id,F,{-14.,14.},{-Half,Half},{0.,92.});
    for(double Y:Merlons)Body(Id,F,{-14.,14.},{Y-42.,Y+42.},{92.,150.});
    if(!Ornate)return Id;
    const int Seed=int(F.Foot.X*3.+F.Foot.Y*5.+F.Foot.Z);
    Tint(Id,F,{-16.,16.},{-Half,Half},{0.,15.},Plum,Clay);
    Tint(Id,F,{-14.,14.},{-Half,Half},{15.,72.},Shade(Terra,.9),Apricot);
    Trim(Id,F,{-17.,17.},{-Half,Half},{72.,82.},Cream);
    // The stone is square and the moss on it is soft. A length laps over its end a little, to
    // meet the one on the next wall.
    Bolster(Id,F,Half+3.,18.,{82.,94.},Moss,MossLit,Seed);
    Drape(Id,F.Shift(15.),{-Half,Half},88.,34.,Seed);
    for(double Y:Merlons)
    {
        Tint(Id,F,{-14.,14.},{Y-42.,Y+42.},{88.,134.},Terra,Apricot);
        Trim(Id,F,{-17.,17.},{Y-45.,Y+45.},{130.,138.},Cream);
        Bolster(Id,F.Shift(0.,Y),47.,18.,{138.,152.},Moss,MossLit,Seed+int(Y));
        Drape(Id,F.Shift(15.),{Y-46.,Y+46.},143.,22.,Seed+int(Y));
        for(double Side:{0.,HalfTurn})Gem(Id,F.Shift(Side>0.?-14.:14.,Y,0.,Side),0.,112.,15.,.3,Jade);
    }
    return Id;
}
// Moss treads with a pale nosing, so that every way up shows from afar.
int FKeeper::Flight(V Start,double Yaw,double Run,double Rise,double Width)
{
    const int Id=Kit.Stairs(Start,Yaw,Run,Rise,Width,Moss,Clay);
    if(!Ornate)return Id;
    const FFace F(Start,Yaw);
    const int Count=FMath::Max(2,FMath::CeilToInt32(Rise/17.));
    for(int K=0;K<Count;++K)
    {
        const double At=Run*K/Count,Top=Rise*(K+1.)/Count;
        Trim(Id,F,{At-1.2,At+6.5},{-Width*.5-.6,Width*.5+.6},{Top-5.,Top+.7},K%2?Cream:Apricot);
    }
    return Id;
}
// A square pier with a painted neck and a stepped head.
void FKeeper::Pillar(int Id,V Foot,double Half,double Tall)
{
    const FFace F(Foot,0.);
    Body(Id,F,{-Half,Half},{-Half,Half},{Foot.Z>0.?0.:Rooted,Tall});
    if(!Ornate)return;
    auto Tier=[&](double Grow,double Lo,double Hi,const Stain& Low,const Stain& High)
    {
        Tint(Id,F,{-Half-Grow,Half+Grow},{-Half-Grow,Half+Grow},{Lo,Hi},Low,High);
    };
    Tier(7.,Foot.Z>0.?0.:Rooted,24.,Plum,Clay);
    Tier(0.,24.,Tall-88.,Terra,Apricot);
    Tier(3.,96.,104.,Gilt,Gilt);
    Tier(1.6,104.,128.,Lagoon,Jade);
    Tier(3.,128.,134.,Gilt,Gilt);
    Tier(2.,Tall-88.,Tall-50.,Lagoon,Jade);
    Tier(6.,Tall-50.,Tall-40.,Gilt,Gilt);
    Tier(9.,Tall-40.,Tall-20.,Apricot,Cream);
    Tier(16.,Tall-20.,Tall-.5,Cream,Cream);
}

void FKeeper::Turned(int Id,V Foot,double Lo,double Hi,double R0,double R1,const Stain& Tone,int Steps,Q Pose)
{
    if(Ornate)Kit.Art(Id).Lathe(Kit.At(Foot),Lo,Hi,R0,R1,Tone,Steps,0.,FullTurn,Kit.Turn(Pose));
}
// Turned about the outward axis of a face, from Lo to Hi in front of it.
void FKeeper::Disc(int Id,const FFace& F,double Y,double Z,double Lo,double Hi,double R0,double R1,const Stain& Tone,int Steps)
{
    if(Ornate)Kit.Art(Id).Lathe(Kit.At(F.At(0.,Y,Z)),Lo,Hi,R0,R1,Tone,Steps,0.,FullTurn,Kit.Turn(F.Turn*Upright));
}
void FKeeper::Quad(FMesh& Mesh,V A,V B,V D,V E,const Stain& Tone)
{
    if(Ornate)Mesh.Quad(Kit.At(A),Kit.At(B),Kit.At(D),Kit.At(E),Tone);
}
// Stretches one soft skin over a grid. Form gives a corner by row and column, and Tone its
// paint. Neighbouring cells share both, so neither the colour nor the light can break between
// them. It looks along column x row: columns run anticlockwise round a body and rows climb
// it. A row that is drawn together into a tip or a pole takes a single corner. The folds
// of an open skin mirror each other about its middle.
//
// A panel is read triangle by triangle when it is struck. Keep a form to a few hundred.
template<class TForm,class TTone>
void FKeeper::Mould(FMesh& Mesh,int Rows,int Cols,bool Closed,TForm Form,TTone Tone)
{
    if(!Ornate)return;
    const int Ring=Closed?Cols:Cols+1,Half=Ring/2,First=Mesh.P.Num(),Start=Mesh.I.Num();
    TArray<FIntPoint,TInlineAllocator<32>> Lines;    // first corner of a row, and its stride
    for(int J=0;J<=Rows;++J)
    {
        const V Heart=Form(J,Half);
        const bool Point=Heart.Equals(Form(J,0),.001) && Heart.Equals(Form(J,Ring-1),.001);
        Lines.Emplace(Mesh.P.Num(),Point?0:1);
        if(Point)Mesh.Vertex(Kit.At(Heart),V::ZeroVector,Tone(J,Half));
        else for(int K=0;K<Ring;++K)Mesh.Vertex(Kit.At(Form(J,K)),V::ZeroVector,Tone(J,K));
    }
    auto Corner=[&](int J,int K){return Lines[J].X+Lines[J].Y*(K%Ring);};
    auto Face=[&](int A,int B,int D){if(A!=B && B!=D && D!=A)Mesh.Tri(A,B,D);};
    for(int J=0;J<Rows;++J)for(int K=0;K<Cols;++K)
    {
        const int A=Corner(J,K),B=Corner(J,K+1),D=Corner(J+1,K+1),E=Corner(J+1,K);
        if(!Closed && 2*K<Cols)
        {
            Face(A,E,B);
            Face(B,E,D);
        }
        else
        {
            Face(A,D,B);
            Face(A,E,D);
        }
    }
    Soften(Mesh,First,Start);
}
// A form turned about the axis of Pose, with its rings listed from the foot up. Dent presses
// in every third step, which parts a pod into round lobes. Three has to go into the steps.
void FKeeper::Spin(FMesh& Mesh,V Foot,Q Pose,double Size,int Steps,std::initializer_list<FRing> Rings,double Dent)
{
    if(!Ornate)return;
    const FRing* Cut=Rings.begin();
    const int Count=int(Rings.size());
    for(int Low=0;Low+1<Count;)
    {
        // Each run between two seams is a skin of its own.
        int High=Low+1;
        while(High+1<Count && (Cut[High].R!=Cut[High+1].R || Cut[High].Z!=Cut[High+1].Z))++High;
        Mould(Mesh,High-Low,Steps,true,[&](int J,int K)
        {
            const FRing& Here=Cut[Low+J];
            const double Angle=K*FullTurn/Steps,R=Here.R*(K%3?1.:1.-Dent);
            return Foot+Pose.RotateVector(V(cos(Angle)*R,sin(Angle)*R,Here.Z)*Size);
        },[&](int J,int){return Cut[Low+J].Tone;});
        Low=High+1;
    }
}
// A turned form in a single skin that is lit by its own outline and not by its facets, so a
// highlight runs round it without a break. It may end in a pole. A ring that is written twice
// parts the colour there, but the light goes on across it. A Dressed form is cut like stone and
// not blown like glass: each ring takes the light of the broader face that meets there, so the
// broad faces stay even and the narrow arrises between them catch the highlight.
void FKeeper::Polish(FMesh& Mesh,V Foot,Q Pose,double Size,int Steps,std::initializer_list<FRing> Rings,bool Dressed)
{
    if(!Ornate)return;
    const FRing* Cut=Rings.begin();
    const int Last=int(Rings.size())-1;
    const Q World=Kit.Turn(Pose);
    // Which way the outline looks from one ring to the next: out from the axle, and along it.
    auto Look=[&](int J)
    {
        if(J<0 || J>=Last)return FVector2D(0.,0.);
        return FVector2D(Cut[J+1].Z-Cut[J].Z,Cut[J].R-Cut[J+1].R).GetSafeNormal();
    };
    // How broad that face is.
    auto Breadth=[&](int J){return J<0 || J>=Last?0.:FVector2D(Cut[J+1].Z-Cut[J].Z,Cut[J].R-Cut[J+1].R).Size();};
    int Below=0;
    for(int J=0;J<=Last;++J)
    {
        const FRing& Here=Cut[J];
        const FVector2D Under=Look(J-1),Over=Look(J);
        FVector2D Lean=((Under.IsZero()?Look(J-2):Under)+(Over.IsZero()?Look(J+1):Over)).GetSafeNormal();
        if(Dressed)Lean=Breadth(J-1)>Breadth(J)?Under:Over;
        const bool Pole=Here.R<=0.;
        const int Above=Mesh.P.Num();
        for(int K=0;K<(Pole?1:Steps);++K)
        {
            const V Out=Compass(K*FullTurn/Steps);
            Mesh.Vertex(Kit.At(Foot+Pose.RotateVector((Out*Here.R+Lift(Here.Z))*Size)),
                        World.RotateVector(Pole?V::UpVector:Out*Lean.X+Lift(Lean.Y)),Here.Tone);
        }
        for(int K=0;!Under.IsZero() && K<Steps;++K)
        {
            const int Next=(K+1)%Steps;
            Mesh.Tri(Below+K,Pole?Above:Above+Next,Below+Next);
            if(!Pole)Mesh.Tri(Below+K,Above+K,Above+Next);
        }
        Below=Above;
    }
}
// A polished stone in a gilt collar on a face. Proud is how far it swells, as a share of its
// radius. The smallest are bare drops.
void FKeeper::Gem(int Id,const FFace& F,double Y,double Z,double Radius,double Proud,const Stain& Tone)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const V Heart=F.At(0.,Y,Z);
    const Q Pose=F.Turn*Upright;
    const Stain Deep=Shade(Tone,.6),Pale=Dyed(Tone,Cream,.3),Dim=Shade(Gilt,.64);
    if(Radius<6.)Spin(Mesh,Heart,Pose,Radius,8,{{1.,0.,Deep},{.8,.7*Proud,Tone},{0.,Proud,Pale}});
    else if(Proud<.5)Spin(Mesh,Heart,Pose,Radius,14,
        {{1.,0.,Dim},{.96,.22,Gilt},{.8,.2,Dim},
         {.8,.2,Deep},{0.,Proud,Pale}});
    else Spin(Mesh,Heart,Pose,Radius,14,
        {{1.,0.,Dim},{1.,.24,Gilt},{.88,.36,Shade(Gilt,1.14)},{.76,.28,Dim},
         {.76,.28,Deep},{.62,.7*Proud,Tone},{.34,.94*Proud,Tone},{0.,Proud,Pale}});
}
// How many steps go round a circle that people can walk up to. Whatever its size, the outline then
// stays within 2 mm of a true round.
static int Rounds(double Radius)
{
    return 2*FMath::RoundToInt32(3.*FMath::Sqrt(Radius));
}
// A rain ring: a gilt lip, a dark pool and the drop that fell in it. The lip is dressed like a
// stone, with a side that is square to the wall, a broad bevel, and a crisp crest over a sheer
// inner edge. The pool runs in under both the lip and the drop, so its own outline is never seen
// and it can do with fewer steps. Most rings are in a frieze high over the head and are cut more
// simply: the bevel rounds over from the side without an arris. Proud lifts a ring off the
// face, where a bed of the wall would come up through its pool.
void FKeeper::Ripple(int Id,const FFace& F,double Y,double Z,double Radius,double Relief,const Stain& Tone,double Proud)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const int First=Mesh.P.Num();
    const double H=Relief,Foot=-(Proud+1.)/Radius;
    const V Heart=F.At(Proud,Y,Z);
    const Q Pose=F.Turn*Upright;
    const Stain Deep=Shade(Lagoon,.72),Dim=Shade(Gilt,.5),Side=Shade(Gilt,.92),Crest=Shade(Gilt,1.16),Wet=Shade(Tone,.66),Pale=Dyed(Tone,Cream,.3);
    if(Z<200.)
    {
        Polish(Mesh,Heart,Pose,Radius,Rounds(Radius),
            {{1.,Foot,Dim},{1.,.115*H,Side},{.97,.168*H,Gilt},{.878,.236*H,Crest},{.846,.208*H,Gilt},{.8,.055*H,Dim}},true);
        Polish(Mesh,Heart,Pose,Radius,Rounds(.25*Radius),{{.86,.105*H,Deep},{.68,.07*H,Lagoon},{.5,.1*H,Deep}});
        Polish(Mesh,Heart,Pose,Radius,Rounds(.56*Radius),{{.585,.05*H,Wet},{.53,.18*H,Tone},{.34,.3*H,Tone},{0.,.345*H,Pale}});
    }
    else
    {
        Polish(Mesh,Heart,Pose,Radius,24,{{1.,Foot,Dim},{1.,.13*H,Side},{.878,.236*H,Crest},{.846,.208*H,Gilt},{.8,.055*H,Dim}},true);
        Polish(Mesh,Heart,Pose,Radius,12,{{.86,.1*H,Deep},{.5,.1*H,Lagoon}});
        // The drop is pale on a dark pool, and shows every corner that it has.
        Polish(Mesh,Heart,Pose,Radius,20,{{.59,.05*H,Wet},{.46,.235*H,Tone},{0.,.335*H,Pale}});
    }
    // The gilder's hand shows a little. The colour is deeper on two or three sides of a ring, and
    // on other sides of the ring next to it.
    const V Middle=Kit.At(Heart),Aside=Kit.Heading.RotateVector(F.Along()),Rise=Kit.Heading.RotateVector(F.Turn.GetAxisZ());
    const double Phase=.07*(Heart.X+Heart.Y)+.05*Heart.Z;
    for(int K=First;K<Mesh.P.Num();++K)
    {
        const V Arm=(Mesh.P[K]-Middle)/Radius;
        const double Across=Arm|Aside,Up=Arm|Rise,A=FMath::Atan2(Up,Across),Far=FMath::Sqrt(Across*Across+Up*Up);
        Mesh.Colors[K]=Shade(Stain(Mesh.Colors[K]),1.+Far*(.05*sin(2.*A+Phase)+.03*sin(3.*A-1.6*Phase))).Color;
    }
}
// A round stem on a smooth way through some knots, with so many cuts to a span. The ring is
// carried along without twisting and closes on a point. Flute furrows a trunk. Joint thickens
// a vine at every knot, where its leaves grow, and less so towards the young end. Give it
// slack if it is cloth and its far end hangs free.
void FKeeper::Stem(FMesh& Mesh,const TArray<V>& Path,double R0,double R1,const Stain& Tone,int Sides,int Cuts,double Slack,double Flute,double Joint)
{
    if(!Ornate || Path.Num()<2)return;
    const int Last=(Path.Num()-1)*Cuts;
    TArray<V,TInlineAllocator<40>> Spine,Run,Side;
    for(int J=0;J<=Last;++J)Spine.Add(Through(Path,double(J)/Cuts));
    for(int J=0;J<=Last;++J)
    {
        Run.Add((Spine[FMath::Min(J+1,Last)]-Spine[FMath::Max(J-1,0)]).GetSafeNormal());
        const V Arm=J?Side[J-1]-Run[J]*(Side[J-1]|Run[J]):Run[J]^(FMath::Abs(Run[J].Z)<.9?V::UpVector:V::ForwardVector);
        Side.Add(Arm.GetSafeNormal());
    }
    auto Out=[&](int J,int K)
    {
        const double Angle=K*FullTurn/Sides;
        return Side[J]*cos(Angle)+(Run[J]^Side[J])*sin(Angle);
    };
    Mould(Mesh,Last+1,Sides,true,[&](int J,int K)
    {
        // One row runs on past the end.
        if(J>Last)return Spine[Last]+Run[Last]*R1;
        const double U=double(J)/Last,Bulk=1.+Flute*sin(3.*K*FullTurn/Sides+.4*J)+Joint*(1.-U)*cos(J*FullTurn/Cuts);
        return Spine[J]+Out(J,K)*(FMath::Lerp(R0,R1,U)*Bulk);
    },[&](int J,int K)
    {
        const int At=FMath::Min(J,Last);
        const double U=double(At)/Last;
        const Stain Coat=Shade(Tone,.94+.14*Out(At,K).Z);
        return Slack<0.?Coat:Sway(Coat,Slack*U*U);
    });
}
// A leaf that grows straight out of the soil or out of a cushion. Its halves fold up from an
// arched midrib and shade into each other. The outline swells early and then tapers, and
// shares its turn between all of its corners, so that no single one stands out. Blunt rounds
// it off into a petal.
//
// Those of a small cushion keep to seven corners. A leaf longer than a hand is seen close to,
// in a trough or in a crown, and has ten.
void FKeeper::Leaf(FMesh& Mesh,V From,V Tip,V Flat,double Wide,const Stain& Tone,double Blunt)
{
    if(!Ornate)return;
    const V Run=Tip-From,Across=(Run^Flat).GetSafeNormal()*Wide,Up=Flat*Wide;
    const int Heel=Mesh.P.Num(),Start=Mesh.I.Num();
    // The left edge fills out a little before the right one, as it does in a living leaf. The
    // head of a spear is forged, and both of its edges are alike.
    const double Lag=Tone.Metal>0.f?0.:.035;
    auto Put=[&](double Along,double Side,double Rise,double Light)
    {
        Mesh.Vertex(Kit.At(From+Run*Along+Across*Side+Up*Rise),V::ZeroVector,Shade(Tone,Light));
    };
    auto Round=[Blunt](double Leafy,double Petalled){return FMath::Lerp(Leafy,Petalled,Blunt);};
    if(Run.SizeSquared()<FMath::Square(26.))
    {
        const double Near=Round(.2,.22),Far=Round(.55,.74);
        Put(0.,0.,0.,.76);
        Put(Near-Lag,-.8,.36,.87);
        Put(Round(.44,.5),0.,.18,1.06);
        Put(Near+Lag,.8,.36,.99);
        Put(Far-Lag,-.94,.42,.97);
        Put(Far+Lag,.94,.42,1.08);
        Put(1.,0.,-.04,1.14);
        for(const auto& Fold:Folds)Mesh.Tri(Heel+Fold[0],Heel+Fold[1],Heel+Fold[2]);
    }
    else
    {
        // A place on the edge: how far along, how broad and how high, and the light on it on
        // the left and on the right.
        struct FPlace
        {
            double Along,Broad,Rise,Left,Right;
        };
        const FPlace Edge[]={{Round(.12,.13),Round(.62,.6),.24,.84,.95},{Round(.36,.46),1.,.42,.9,1.02},{Round(.68,.84),Round(.78,.8),.34,1.,1.1}};
        Put(0.,0.,0.,.76);
        for(const FPlace& Here:Edge)Put(Here.Along-Lag,-Here.Broad,Here.Rise,Here.Left);
        for(const FPlace& Here:Edge)Put(Here.Along+Lag,Here.Broad,Here.Rise,Here.Right);
        Put(Round(.3,.34),0.,.14,1.02);
        Put(Round(.66,.72),0.,.18,1.1);
        Put(1.,0.,-.1,1.14);
        for(const auto& Pleat:Pleats)Mesh.Tri(Heel+Pleat[0],Heel+Pleat[1],Heel+Pleat[2]);
    }
    Soften(Mesh,Heel,Start);
}
// A leaf on a stalk, for whatever climbs or hangs. From is inside the stem. The stalk rises out of
// it in a low arch and opens into the blade, which nods at the tip. All of it is one skin.
void FKeeper::Sprig(FMesh& Mesh,V From,V Tip,V Flat,double Wide,const Stain& Tone)
{
    if(!Ornate)return;
    const V Run=Tip-From,Across=(Run^Flat).GetSafeNormal()*Wide,Up=Flat*Wide;
    const int Heel=Mesh.P.Num(),Start=Mesh.I.Num();
    // A leaf no longer than a hand does without the second place on its rib.
    const int Last=int(UE_ARRAY_COUNT(Stalked))-(Run.SizeSquared()<FMath::Square(26.)?2:1);
    for(int K=0;K<=Last;++K)
    {
        const FCorner& Here=Stalked[K];
        Mesh.Vertex(Kit.At(From+Run*Here.Along+Across*Here.Side+Up*Here.Rise),V::ZeroVector,Shade(Tone,Here.Light));
    }
    for(const auto& Fold:Blades)
    {
        const int A=FMath::Min(Fold[0],Last),B=FMath::Min(Fold[1],Last),D=FMath::Min(Fold[2],Last);
        if(A!=B && B!=D && D!=A)Mesh.Tri(Heel+A,Heel+B,Heel+D);
    }
    Soften(Mesh,Heel,Start);
}
// A blade that swells from a pointed heel, arches towards Flat and runs out in a fine tip. It
// is one skin: a rib down the middle, a soft lobe to either side and edges that roll under.
// The rows sweep forward as veins do and every third one is a vein, so that a change of
// tone follows the leaf and never cuts straight across it. Curl is how far the tip turns up, as
// a share of the breadth.
void FKeeper::Frond(FMesh& Mesh,V From,V Tip,V Flat,double Wide,double Arch,const Stain& Heel,const Stain& Point,double Curl)
{
    if(!Ornate)return;
    const V Run=Tip-From,Across=(Run^Flat).GetSafeNormal(),Up=(Across^Run).GetSafeNormal();
    const double Long=Run.Size();
    const bool Great=Long>165.,Middling=Long>75.;
    const FStrand* Strands=Great?Broadleaf:Middling?Narrowleaf:Budleaf;
    const int Rib=int(Great?UE_ARRAY_COUNT(Broadleaf):Middling?UE_ARRAY_COUNT(Narrowleaf):UE_ARRAY_COUNT(Budleaf))-1;
    const int Rows=Great?15:Long>105.?12:Middling?9:6;
    // How far along the blade a corner lies. Rows crowd together towards both of its ends.
    auto Along=[&](int J,int K)
    {
        const double T=double(J)/Rows,U=.6*T+.2*(1.-cos(HalfTurn*T));
        return U+.13*Strands[FMath::Abs(K-Rib)].Out*sin(HalfTurn*U);
    };
    Mould(Mesh,Rows,2*Rib,false,[&](int J,int K)
    {
        const FStrand& Here=Strands[FMath::Abs(K-Rib)];
        const double U=Along(J,K),Broad=Wide*3.36*pow(U,.73)*pow(FMath::Max(0.,1.-U),1.1);
        const double Swell=.05*Wide*Here.Swell*sin(HalfTurn*U)*(J%3==1?1.:-.35);
        // The arch, the turn of the tip, and then the section of the leaf.
        const double Rise=Arch*4.*U*(1.-U)+Curl*Wide*pow(U,6.)+Here.Rise*Broad*(1.+.35*U)+Swell;
        return From+Run*U+Across*((K<Rib?-1.:1.)*Here.Out*Broad)+Up*Rise;
    },[&](int J,int K)
    {
        const FStrand& Here=Strands[FMath::Abs(K-Rib)];
        const double U=Along(J,K);
        // The half that faces the sky is a little lighter, and the heel lies in shade.
        const double Sky=.1*(K<Rib?-1.:1.)*Here.Out*Across.Z,Vein=(J%3==1?.05:-.012)*Here.Swell;
        return Shade(Blend(Heel,Point,U+Here.Pale),(Here.Light+Sky+Vein)*FMath::Lerp(.7,1.,FMath::SmoothStep(0.,.24,U)));
    });
}
// Five petals that lap each other in a whirl round a soft throat. A great one is double. The
// folds of a petal all meet on its rib, so only the outline decides how round it looks. One
// that is broader than a hand has seven places on it, and the little ones have five.
void FKeeper::Blossom(FMesh& Mesh,V Where,V Look,double Size,const Stain& Tone,double Twist)
{
    if(!Ornate)return;
    // How far round from the middle of the petal, how far out and how high, the light on it and
    // how much it has paled. They go up the left edge, over the tip and down the right one. The
    // left edge lies over the next petal and the right one under the last.
    struct FFrill
    {
        double Turn,Reach,Rise,Light,Pale;
    };
    static constexpr FFrill Round[]={{.68,.52,.32,1.04,0.},{.5,.83,.39,1.03,.14},{.24,1.,.35,1.,.27},{0.,1.05,.25,1.,.3},
        {-.25,.985,.19,.97,.17},{-.47,.8,.14,.9,.05},{-.61,.53,.11,.82,0.}};
    static constexpr FFrill Little[]={{.7,.56,.34,1.04,0.},{.37,.95,.36,1.,.26},{0.,1.03,.25,1.,.3},{-.37,.92,.18,1.,.1},{-.62,.56,.12,.82,0.}};
    const Q Pose=Q::FindBetweenNormals(V::UpVector,Look)*Q(V::UpVector,Twist);
    const bool Double=Size>=20.,Broad=Size>=13.;
    const FFrill* Frills=Broad?Round:Little;
    const int Count=Broad?int(UE_ARRAY_COUNT(Round)):int(UE_ARRAY_COUNT(Little)),Beads=Broad?8:5;
    const int First=Mesh.P.Num(),Start=Mesh.I.Num();
    auto Put=[&](double Angle,double Reach,double Rise,const Stain& Coat)
    {
        Mesh.Vertex(Kit.At(Where+Pose.RotateVector((Compass(Angle)*Reach+Lift(Rise))*Size)),V::ZeroVector,Coat);
    };
    for(int Tier=0;Tier<(Double?2:1);++Tier)
    {
        const double Grow=Tier?.6:1.,Base=.18*Tier;
        for(int K=0;K<5;++K)
        {
            const double A=(K+.5*Tier)*FullTurn/5.;
            const Stain Hue=K%2?Tone:Shade(Tone,.93);
            const int Heel=Mesh.P.Num(),Rib=Heel+Count+1;
            Put(A,.08,.04+Base,Dyed(Shade(Hue,.8),Pollen,.3));
            for(int J=0;J<Count;++J)
            {
                const FFrill& Here=Frills[J];
                Put(A+Here.Turn,Here.Reach*Grow,Here.Rise+Base,Dyed(Shade(Hue,Here.Light),Cream,Here.Pale));
            }
            Put(A,.55*Grow,.17+Base,Shade(Hue,.95));
            for(int J=0;J<=Count;++J)Mesh.Tri(Heel+J,Heel+(J+1)%(Count+1),Rib);
        }
    }
    // On cloth the finish is slack, so the throat has to take it from the petals.
    Stain Throat=Pollen;
    Throat.Rough=Tone.Rough;
    const double High=Double?.5:.36;
    const int Heart=Mesh.P.Num();
    Put(0.,0.,High,Throat);
    for(int K=0;K<Beads;++K)Put((K+.5)*FullTurn/Beads,.25,High-.27,Shade(Throat,.8));
    for(int K=0;K<Beads;++K)Mesh.Tri(Heart,Heart+1+(K+1)%Beads,Heart+1+K);
    Soften(Mesh,First,Start);
}
// A blossom on a stalk that starts at Seat, in the soil or inside a stem. A tall stalk leans back
// on its way up, so that it meets the flower from behind. It ends under the throat.
void FKeeper::Flower(FMesh& Mesh,V Seat,V Where,V Look,double Size,const Stain& Tone,double Twist)
{
    if(!Ornate)return;
    const V Way=Where-Seat;
    const double Tall=Way.Size();
    TArray<V> Path;
    Path.Add(Seat);
    if(Tall>Size)Path.Add(Seat+Way*.5-(Look-Way*((Look|Way)/(Tall*Tall)))*(.2*Tall));
    Path.Add(Where);
    Stem(Mesh,Path,.07*Size,.05*Size,Vinewood,3,1);
    Blossom(Mesh,Where,Look,Size,Tone,Twist);
}
// A clinging stem, thick at the joints. At each of them a leaf stands off on its stalk, to one side
// and then the other, and every few steps a blossom faces it. Away points out from the wall. A
// vine that winds round a post has the post for its Core instead, and every joint looks out
// from there. With a Curl of 1 or -1 the young end winds itself up to one side or the other,
// and the leaves change sides as well, so that a pair of vines can mirror each other.
void FKeeper::Creeper(int Id,const TArray<V>& Path,V Away,double Girth,double Size,int Every,int Curl,const V* Core)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    TArray<V> Vine=Path;
    if(Curl)
    {
        // It lies along the wall. Every step is shorter than the last one and turns further.
        V Heading=Path.Last()-Path[Path.Num()-2];
        Heading=(Heading-Away*(Heading|Away)).GetSafeNormal();
        for(int K=0;K<4;++K)
        {
            Heading=Q(Away,Curl*(.8+.2*K)).RotateVector(Heading);
            Vine.Add(Vine.Last()+Heading*(.55*Size*pow(.7,double(K))));
        }
    }
    Stem(Mesh,Vine,Girth,Girth*(Curl?.2:.34),Vinewood,6,3,-1.,0.,.17);
    const double Hand=Curl>0?-1.:1.;
    for(int K=1;K+1<Path.Num();++K)
    {
        const V Face=Core?(V(Path[K].X-Core->X,Path[K].Y-Core->Y,0.).GetSafeNormal()+Lift(.2)).GetSafeNormal():Away;
        const V Run=(Path[K+1]-Path[K-1]).GetSafeNormal(),Across=(Run^Face).GetSafeNormal()*(K%2?Hand:-Hand);
        const V Seat=Path[K]+Face*(Girth*.8);
        Sprig(Mesh,Path[K]+(Across+Face)*(Girth*.3),Seat+(Across+Run*.6+Face*.25)*(Size*1.5),Face,Size*.54,K%4<2?Moss:MossLit);
        if(K%Every==0)Flower(Mesh,Path[K],Seat+Face*(Size*.14)-Across*(Size*.35),Face,Size,K%(2*Every)?Petal:Blush,K*1.9);
    }
}
// A free strand of leaf and blossom. Its slack grows with the distance from the
// knot, so it swings from there. One that has nothing to hang from grows out of the wall. Its
// Heel is how far from the knot the root is.
void FKeeper::Hang(int Id,V Knot,double Drop,double Size,int Seed,V Heel)
{
    if(!Ornate)return;
    auto& Cloth=Kit.Ribbon(Id);
    if(!Heel.IsZero())Stem(Cloth,{Knot+Heel,Knot},Size*.12,Size*.12,Vinewood,3,1,0.);
    FRandomStream Sap(Seed);
    const double Lean=Sap.FRand()*FullTurn;
    const int Steps=FMath::Max(3,FMath::RoundToInt32(Drop/(Size*1.35)));
    TArray<V> Path;
    for(int J=0;J<=Steps;++J)
    {
        const double U=double(J)/Steps;
        Path.Add(Knot+Compass(Lean+4.*U)*(Size*.4*U)-Lift(Drop*U));
    }
    Stem(Cloth,Path,Size*.12,Size*.05,Vinewood,3,1,.5);
    for(int J=1;J<=Steps;++J)
    {
        const double U=double(J)/Steps,Slack=.5*U*U,Angle=Lean+J*2.4;
        const V Out=Compass(Angle),Flat=(Out+Lift(1.)).GetSafeNormal();
        for(double S:{-1.,1.})
            Sprig(Cloth,Path[J],Path[J]+Out*(S*Size*1.06)-Lift(Size*.76),V(Out.X*S,Out.Y*S,Flat.Z).GetSafeNormal(),Size*.45,Sway((J+int(S))%3?Moss:MossLit,Slack));
        if(J%3==0 || J==Steps)
            Blossom(Cloth,Path[J]+Out*(Size*.3),(Out-Lift(.35)).GetSafeNormal(),Size*(J==Steps?1.1:.85),Sway(J%2?Petal:Blush,Slack),Angle);
    }
}
// Tongues of moss that run over the lip of a wall. They hang together as one soft fringe, thick
// along each tongue and thin where two of them part, and grow out of the wall at the top.
//
// Every wall has some, so they are kept cheap. What is seen of a tongue is its outline. The
// hem has most of the corners and is round. The belly behind it makes do with three to a
// tongue and the root, which is inside the wall, with one.
void FKeeper::Drape(int Id,const FFace& F,FSpan Y,double Top,double Reach,int Seed)
{
    if(!Ornate)return;
    struct FTongue
    {
        double At,Long;
        Stain Tone;
    };
    TArray<FTongue,TInlineAllocator<32>> Tongues;
    FRandomStream Dew(Seed);
    double End=Y.Lo;
    while(End<Y.Hi-4.)
    {
        const double At=End,Next=FMath::Min(Y.Hi,At+Dew.FRandRange(20.f,42.f)),Long=Reach*Dew.FRandRange(.3f,1.f);
        const Stain Tone=Blend(Moss,Dew.FRand()<.45f?MossLit:MossDeep,.7*Dew.FRand());
        Tongues.Add({At,Long,Tone});
        End=Next;
    }
    if(Tongues.IsEmpty())return;

    // A corner of the fringe and its place along the wall.
    struct FKnot
    {
        double At;
        int Corner;
    };
    using FRow=TArray<FKnot,TInlineAllocator<96>>;
    auto& Mesh=Kit.Art(Id);
    const int First=Mesh.P.Num(),Start=Mesh.I.Num();
    FRow Hem,Belly,Root;
    auto Put=[&](FRow& Row,double Out,double At,double Z,const Stain& Coat)
    {
        Row.Add({At,Mesh.P.Num()});
        Mesh.Vertex(Kit.At(F.At(Out,At,Z)),V::ZeroVector,Coat);
    };
    // A place on the hem: its share of the breadth, how far down it is and how thick.
    struct FComb
    {
        double Share,Fall,Swell;
    };
    static constexpr FComb Broad[]={{.08,.6,.35},{.22,.87,.75},{.4,.985,1.},{.6,.985,1.},{.78,.87,.75},{.92,.6,.35}};
    static constexpr FComb Short[]={{.1,.66,.4},{.32,.96,1.},{.68,.96,1.},{.9,.66,.4}};
    const FComb* Combs=Reach>40.?Broad:Short;
    const int Teeth=Reach>40.?int(UE_ARRAY_COUNT(Broad)):int(UE_ARRAY_COUNT(Short)),Count=Tongues.Num();
    for(int K=0;K<=Count;++K)
    {
        // Two neighbours share the line between them.
        const FTongue& Left=Tongues[FMath::Max(K-1,0)];
        const FTongue& Right=Tongues[FMath::Min(K,Count-1)];
        const double At=K<Count?Right.At:End,Cleft=.35*FMath::Min(Left.Long,Right.Long);
        const Stain Dim=Shade(Blend(Left.Tone,Right.Tone,.5),.78);
        Put(Hem,2.3,At,Top-Cleft,Dim);
        Put(Belly,2.5,At,Top-.32*Cleft,Dim);
        Put(Root,-7.,At,Top,Shade(Dim,.86));
        if(K==Count)break;
        // The length also decides how a tongue leans and how full it is at the end, so the
        // stream of numbers stays as it was.
        const double Wide=(K+1<Count?Tongues[K+1].At:End)-At,Stray=.36*sin(7.*Right.Long),Full=.6+.4*sin(11.*Right.Long);
        auto Along=[&](double Share){return At+Wide*(Share+Stray*Share*(1.-Share));};
        for(int J=0;J<Teeth;++J)
        {
            const FComb& Comb=Combs[J];
            Put(Hem,2.3+1.2*Comb.Swell,Along(Comb.Share),Top-Right.Long*FMath::Lerp(Comb.Fall*Comb.Fall,Comb.Fall,Full),
                Shade(Dyed(Right.Tone,MossLit,.4*Comb.Swell),FMath::Lerp(.78,1.06,Comb.Swell)));
        }
        for(double Share:{.28,.72})Put(Belly,5.5,Along(Share),Top-.3*Right.Long,Shade(Right.Tone,1.04));
    }
    // Joins two rows into one skin. It steps along whichever of them has its next corner nearer.
    auto Stitch=[&Mesh](const FRow& Low,const FRow& High)
    {
        for(int I=0,J=0;I+1<Low.Num() || J+1<High.Num();)
        {
            const bool Under=J+1==High.Num() || (I+1<Low.Num() && Low[I+1].At<=High[J+1].At);
            const int A=Low[I].Corner,B=High[J].Corner;
            Mesh.Tri(A,B,Under?Low[++I].Corner:High[++J].Corner);
        }
    };
    Stitch(Hem,Belly);
    Stitch(Belly,Root);
    Soften(Mesh,First,Start);
}
// Moss on top of a wall, as soft as a bolster. It swells and sinks a little on its way, rolls
// over both edges of the stone, and closes round at its ends. F runs along the middle of the
// wall, which lies between Half on either side, and Deep is half of its breadth.
void FKeeper::Bolster(int Id,const FFace& F,double Half,double Deep,FSpan Z,const Stain& Low,const Stain& High,int Seed)
{
    if(!Ornate)return;
    // From one foot over the crown to the other, in shares of the breadth and of the height.
    static constexpr double Roll[7][2]={{-1.,0.},{-1.03,.5},{-.74,.92},{0.,1.04},{.74,.92},{1.03,.5},{1.,0.}};
    const int Spans=FMath::Max(2,FMath::RoundToInt32(Half/29.)),Last=Spans+2;
    const double Bend=FMath::Min(6.5,.3*Half),Tall=Z.Hi-Z.Lo;
    auto Puff=[&](int J){return .6*sin(2.4*J+Seed)+.4*sin(1.1*J+2.*Seed);};
    // The first row and the last are drawn right down to the stone.
    auto Height=[&](int J,int K){return J%Last?Roll[K][1]:0.;};
    Mould(Kit.Art(Id),Last,6,false,[&](int J,int K)
    {
        const double At=J==0?-Half:J==Last?Half:FMath::Lerp(Bend-Half,Half-Bend,(J-1.)/Spans);
        const double Soft=Puff(J),Up=Height(J,K),Out=Roll[K][0]*(J%Last?Deep+.6*Soft:.95*Deep);
        // The foot hangs over the edge in slow waves.
        return F.At(Out,At,Z.Lo+(Up>0.?Up*(Tall+1.3*Soft):-1.4-1.2*Soft));
    },[&](int J,int K)
    {
        const double Up=Height(J,K),Patch=.13*sin(1.7*J+2.3*K+Seed);
        return Shade(Blend(Low,High,1.1*Up-.1+Patch),FMath::Lerp(.84,1.05,Up));
    });
}
// A thick moss coping, with its tongues down both of the long sides.
void FKeeper::Cap(int Id,FSpan X,FSpan Y,double Top,double Reach,int Seed)
{
    if(!Ornate)return;
    const bool Long=X.Half()>Y.Half();
    const double Half=Long?X.Half():Y.Half();
    Bolster(Id,FFace(V(X.Mid(),Y.Mid(),0.),Long?QuarterTurn:0.),Half+5.,(Long?Y.Half():X.Half())+5.,{Top-4.,Top+5.},Moss,MossLit,Seed);
    for(double S:{-1.,1.})
    {
        const FFace F=Long?FFace(V(X.Mid(),Y.Mid()+S*(Y.Half()+3.),0.),S*QuarterTurn)
                          :FFace(V(X.Mid()+S*(X.Half()+3.),Y.Mid(),0.),S>0.?0.:HalfTurn);
        Drape(Id,F,{-Half,Half},Top,Reach,Seed+int(S));
    }
}
// A beaten gold sun. Rings of rain spread from its lit heart, between rolled gilt rims, and its
// rays swell like petals from under the outer one. It stands Proud of the face, clear of
// the beds of a wall, and its rim runs back to meet it. Two great ones close up back to
// back.
void FKeeper::Sun(int Id,const FFace& F,double Y,double Z,double Radius,double Reach,int Rays,double Proud)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const bool Great=Radius>120.,Fine=Radius>=40.;
    const V Heart=F.At(Proud,Y,Z);
    const Q Pose=F.Turn*Upright;
    const double Foot=-(Great?Proud:Proud+1.)/Radius;
    const Stain Deep=Blend(Jade,Lagoon,.6),Dim=Shade(Gilt,.64),Bright=Shade(Gilt,1.14),Glint=Dyed(Amber,Cream,.35);
    if(Fine)Spin(Mesh,Heart,Pose,Radius,Great?56:Proud>20.?44:32,
        {{1.,Foot,Dim},{1.,.046,Gilt},{.968,.09,Bright},{.9,.106,Gilt},{.832,.09,Gilt},{.79,.042,Dim},
         {.79,.042,Deep},{.705,.024,Jade},{.62,.042,Deep},
         {.62,.042,Dim},{.6,.08,Gilt},{.55,.096,Bright},{.5,.08,Gilt},{.48,.046,Dim},
         {.48,.046,Jade},{.41,.034,Mint},{.345,.05,Jade},
         {.345,.05,Dim},{.335,.104,Gilt},{.3,.122,Bright},{.272,.108,Dim},
         {.272,.108,Ember},{.235,.162,Amber},{.14,.2,Amber},{0.,.214,Glint}});
    else Spin(Mesh,Heart,Pose,Radius,Radius>28.?22:Radius>18.?16:12,
        {{1.,Foot,Dim},{.985,.07,Gilt},{.9,.106,Bright},{.79,.05,Dim},
         {.79,.05,Deep},{.62,.045,Jade},
         {.62,.045,Dim},{.55,.094,Bright},{.48,.05,Dim},
         {.48,.05,Jade},{.34,.05,Mint},
         {.34,.05,Dim},{.29,.12,Bright},
         {.29,.12,Ember},{.17,.195,Amber},{0.,.214,Glint}});

    // Along a ray from the rim, its breadth and the height of its ridge.
    struct FFlare{double Along,Broad,Rise;};
    static constexpr FFlare Large[]={{0.,.88,.076},{.27,1.,.1},{.65,.57,.074},{1.,0.,.022}},Small[]={{0.,.95,.08},{.36,.9,.092},{1.,0.,.022}};
    const FFlare* Cut=Fine?Large:Small;
    const int Rows=Fine?3:2,Half=Fine?2:1;
    const double Pitch=FullTurn/Rays,Wide=1.02*Radius*sin(.42*Pitch),Hem=Great?-Proud:FMath::Max(1.,.014*Radius);
    for(int K=0;K<Rays;++K)
    {
        const double A=(K+.5)*Pitch,Tip=K%2?FMath::Lerp(Radius,Reach,.6):Reach;
        Mould(Mesh,Rows,2*Half,false,[&](int J,int I)
        {
            const FFlare& Here=Cut[J];
            const double S=double(I-Half)/Half,R=FMath::Lerp(.93*Radius,Tip,Here.Along),W=S*Wide*Here.Broad;
            const double Ridge=Great && J==Rows?Hem:Here.Rise*Radius,Rise=J<Rows?FMath::Lerp(Ridge,Hem,S*S):Ridge;
            return F.At(Proud+Rise,Y+R*cos(A)+W*sin(A),Z+R*sin(A)-W*cos(A));
        },[&](int J,int I)
        {
            const double S=FMath::Abs(double(I-Half))/Half;
            return Shade(Gilt,(J?1.:.66)*(1.16-.42*S));
        });
    }
}
// The dressing of a door. Each jamb goes with the wall it is cut in. The corbels
// step in at 238 cm, well over any head.
void FKeeper::Portal(int Near,int Far,int Head,const FFace& F,double Half,bool Crest)
{
    if(!Ornate)return;
    for(int S:{-1,1})
    {
        const int Id=S<0?Near:Far;
        Tint(Id,F,{-1.,11.},Flip(S,Half,Half+30.),{0.,38.},Plum,Clay);
        Tint(Id,F,{-1.,7.},Flip(S,Half+3.,Half+26.),{38.,240.},Lagoon,Jade);
        for(double Z:{84.,150.,214.})Trim(Id,F,{-1.,9.},Flip(S,Half+1.,Half+28.),{Z,Z+6.},Gilt);
        Tint(Head,F,{-41.,12.},Flip(S,Half-17.,Half+35.),{240.,DoorTall+1.},Apricot,Cream);
    }
    // These two reach out over both jambs. They keep their backs for when one of those falls.
    Tint(Head,F,{-3.,14.},{-Half-44.,Half+44.},{DoorTall,DoorTall+26.},Apricot,Cream,2.4);
    Trim(Head,F,{-3.,10.},{-Half-38.,Half+38.},{DoorTall+26.,DoorTall+33.},Gilt);
    if(Crest)Sun(Head,F,0.,DoorTall+15.,21.,37.,12,14.);
}
// The dressing of a firing window, on both faces of a 40 cm wall. Its ledge is
// flush with the sill that stops a body.
void FKeeper::Window(int Id,const FFace& F,double Half,double Sill,double Head)
{
    if(!Ornate)return;
    Tint(Id,F,{-48.,8.},{-Half-12.,Half+12.},{Sill-13.,Sill+.6},Apricot,Cream);
    Tint(Id,F,{-46.,6.},{-Half-16.,Half+16.},{Head,Head+16.},Lagoon,Jade);
    Trim(Id,F,{-47.,7.},{-Half-12.,Half+12.},{Head+16.,Head+21.},Gilt);
    for(int S:{-1,1})Tint(Id,F,{-45.,5.},Flip(S,Half,Half+11.),{Sill,Head},Terra,Apricot);
    auto& Mesh=Kit.Art(Id);
    for(int K=0;K<5;++K)
    {
        const V Seat=F.At(8.,(K-2)*Half*.42,Sill-6.);
        Leaf(Mesh,Seat,Seat+F.Out()*17.+F.Along()*(K%2?12.:-12.)-Lift(22.),(F.Out()+Lift(.4)).GetSafeNormal(),8.,K%2?Moss:MossLit);
        if(K%2==0)Flower(Mesh,Seat-F.Out()*3.,Seat+F.Out()*7.,(F.Out()+Lift(.3)).GetSafeNormal(),12.,K?Petal:Blush,K*1.7);
    }
}
// The beds of a wall are up to 4 cm proud. A small eye is raised until its pools clear them.
// The tiny ones are on joinery, which has no beds.
static double Berth(double Radius)
{
    return Radius<15.?0.:FMath::Max(0.,4.4-.082*Radius);
}
// An eye like a raindrop on a pool. The rings are ripples, rounded at the crest and hollow in
// between, and the drop in the middle is a dome. Every part is a skin of its own with as many
// steps as its outline needs. The pools run in under the ripples, and those stand in the pools,
// so the outline of a pool is never seen and it can do with fewer.
void FKeeper::Eye(int Id,const FFace& F,double Y,double Z,double Radius)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const int First=Mesh.P.Num();
    const double Proud=Berth(Radius),Foot=-(Proud+1.)/Radius;
    const V Heart=F.At(Proud,Y,Z);
    const Q Pose=F.Turn*Upright;
    const Stain Dim=Shade(Gilt,.64),Bright=Shade(Gilt,1.14),Deep=Shade(Lagoon,.72),Pool=Blend(Jade,Lagoon,.45);
    const Stain Wash=Shade(Mint,.68),Foam=Shade(Mint,1.08),Glint=Dyed(Ember,Amber,.55);
    auto Steps=[&](double Share){return 2*FMath::RoundToInt32(3.3*FMath::Sqrt(Share*Radius));};
    const int Rim=Steps(1.),Crest=Steps(.61),Still=Steps(.3),Drop=Steps(.25);
    if(Radius>=40.)
    {
        Polish(Mesh,Heart,Pose,Radius,Rim,{{1.,Foot,Dim},{1.,.1,Shade(Gilt,.92)},{.978,.166,Gilt},{.922,.207,Bright},{.853,.207,Gilt},{.797,.166,Gilt},{.775,.075,Dim}});
        Polish(Mesh,Heart,Pose,Radius,Still,{{.82,.112,Deep},{.7,.082,Lagoon},{.56,.104,Deep}});
        Polish(Mesh,Heart,Pose,Radius,Crest,{{.61,.08,Wash},{.589,.146,Mint},{.532,.176,Foam},{.463,.176,Mint},{.406,.146,Mint},{.385,.07,Wash}});
        Polish(Mesh,Heart,Pose,Radius,Still,{{.42,.106,Pool},{.32,.074,Jade},{.22,.094,Pool}});
        Polish(Mesh,Heart,Pose,Radius,Drop,{{.25,.07,Ember},{.236,.17,Amber},{.2,.235,Amber},{.145,.285,Amber},
            {.145,.285,Ember},{.08,.312,Ember},{0.,.322,Glint}});
    }
    else
    {
        Polish(Mesh,Heart,Pose,Radius,Rim,{{1.,Foot,Dim},{.985,.15,Gilt},{.885,.214,Bright},{.745,.08,Dim}});
        Polish(Mesh,Heart,Pose,Radius,Still,{{.82,.104,Deep},{.56,.088,Lagoon}});
        Polish(Mesh,Heart,Pose,Radius,Crest,{{.615,.077,Wash},{.5,.178,Foam},{.365,.075,Wash}});
        Polish(Mesh,Heart,Pose,Radius,Still,{{.42,.0925,Jade},{.22,.08,Pool}});
        Polish(Mesh,Heart,Pose,Radius,Drop,{{.25,.065,Ember},{.2,.23,Amber},{.13,.29,Amber},{.13,.29,Ember},{0.,.322,Glint}});
    }
    // The brow throws a soft shade across the upper half.
    const V Middle=Kit.At(Heart),Rise=Kit.Heading.RotateVector(F.Turn.GetAxisZ());
    for(int K=First;K<Mesh.P.Num();++K)
    {
        const double Up=((Mesh.P[K]-Middle)|Rise)/Radius;
        Mesh.Colors[K]=Shade(Stain(Mesh.Colors[K]),1.04-.24*FMath::SmoothStep(-.1,.95,Up)).Color;
    }
}
// Jade that has run and set, from a full shoulder under the lip to a round point. A tear hangs
// clear of any lip, so its shoulder closes over the top.
void FKeeper::Drip(int Id,V Heel,double Long,double Radius,bool Tear)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const Stain Half=Blend(Mint,Jade,.55),Dark=Blend(Jade,Lagoon,.6);
    if(Tear)Spin(Mesh,Heel,Q::Identity,1.,12,
        {{0.,-Long,Mint},{.21*Radius,-.955*Long,Mint},{.44*Radius,-.8*Long,Mint},{.7*Radius,-.52*Long,Half},
         {.93*Radius,-.2*Long,Jade},{Radius,-.04*Long,Jade},{.86*Radius,.36*Radius,Jade},{.5*Radius,.7*Radius,Half},{0.,.84*Radius,Half}});
    else if(Radius>8.)Spin(Mesh,Heel,Q::Identity,1.,12,
        {{0.,-Long,Mint},{.21*Radius,-.955*Long,Mint},{.44*Radius,-.8*Long,Mint},{.7*Radius,-.52*Long,Half},
         {.93*Radius,-.2*Long,Jade},{Radius,-.05*Long,Jade},{.9*Radius,0.,Dark}});
    else Spin(Mesh,Heel,Q::Identity,1.,8,{{0.,-Long,Mint},{.54*Radius,-.62*Long,Half},{Radius,-.08*Long,Jade},{.9*Radius,0.,Dark}});
}
// A stone carved in relief on a face. Its sides are cut square to the wall and lie flat, its
// arrises are worn round in two steps, and the front swells a little towards the middle. The
// light on the front is laid on by measure and turns evenly from the middle to every edge.
// Averaged over the folds of the front it would show each of them as a ray across the stone.
// The colour runs evenly up it for the same reason. The mason sees a sculpted skin and lays no
// bricks across it. Swell is the height of the middle over the rim, and .1 of the shorter half
// is plenty. Taper is how much of the breadth is left at the head. Lead moves the fullest place
// aside, as a share of half the breadth, so that a broad stone does not look blown up.
//
// A stone on the line where two panels part is laid once for each of them, with the same
// measures and the Split on that side of the middle, -1 or 1. On the cut the light leans to
// neither side, so the halves are lit as one, and each has a flat face there for when the
// other falls.
void FKeeper::Carve(int Id,const FFace& F,FSpan Y,FSpan Z,double Deep,double Swell,double Ease,double Taper,const Stain& Low,const Stain& High,int Split,double Lead)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const int First=Mesh.P.Num();
    const double Wide=Y.Half(),Tall=Z.Half(),Nick=1.4*Ease;
    // Along and up, anticlockwise from the middle of the foot by the +Y side to the middle of
    // the head. Turned half way round, the same path is the other side. Every corner has a
    // small nick, and only half a stone needs the middles as well. Look is the way the side
    // faces at each of those places. The flanks lean back a little where the stone tapers.
    const FVector2D Path[]={{0.,-Tall},{Wide-Nick,-Tall},{Wide,Nick-Tall},{Wide,Tall-Nick},{Wide-Nick,Tall},{0.,Tall}};
    const double Lean=.5*(1.-Taper)*Wide/Tall;
    TArray<FVector2D,TInlineAllocator<8>> Rim,Look;
    for(double S:{1.,-1.})
    {
        if(Split*S<0.)continue;
        for(int N=Split?0:1;N<(Split?6:5);++N)
        {
            Rim.Add(Path[N]*S);
            Look.Add(N==2 || N==3?FVector2D(S,Lean):FVector2D(0.,N<2?-S:S));
        }
    }
    // The first four rows lie in the wall, at the foot of the arris, half way round it and on
    // the front. One more is half the size of those, unless the stone is no broader than a
    // palm, and the last is the middle.
    const int Ring=Rim.Num(),Rows=FMath::Max(Wide,Tall)>8.?5:4;
    auto Spot=[&](int J,int K)
    {
        const double Share=J<4?1.:J==Rows?0.:.5,Inset=J==3?Ease:J==2?.293*Ease:0.;
        const double Out=J==0?-1.:J==1?Deep-Ease:J==2?Deep-.293*Ease:Deep+Swell*(1.-FMath::Pow(Share,1.84));
        const double Up=Rim[K].Y*Share*(1.-Inset/Tall);
        return V(Out,Rim[K].X*Share*(1.-Inset/Wide)*FMath::Lerp(1.,Taper,.5+.5*Up/Tall)+Lead*Wide*(1.-Share),Up);
    };
    auto Place=[&](int J,int K)
    {
        const V At=Spot(J,K);
        return F.At(At.X,Y.Mid()+At.Y,Z.Mid()+At.Z);
    };
    // Dark in the wall, palest on the arris and even across the front. No two stones are quite
    // alike.
    const double Cast=1.03+.03*sin(.21*Y.Lo+.17*Z.Lo);
    Mould(Mesh,Rows,Split?5:Ring,!Split,Place,[&](int J,int K)
    {
        return Shade(Blend(Low,High,.5+.5*Spot(J,K).Z/Tall),Cast*(J==0?.74:J==1?.93:J==2?1.05:1.));
    });
    // The lean of the front grows in step with the distance from its fullest place, to about
    // seven degrees at the rim. That is the one light that no fold can break.
    const Q World=Kit.Turn(F.Turn);
    for(int K=First;K<Mesh.P.Num();++K)
    {
        const int J=(K-First)/Ring,N=(K-First)%Ring;
        const V At=Spot(J,N),Flank=V(0.,Look[N].X,Look[N].Y).GetSafeNormal();
        const V Front=V(1.,.13*(At.Y/Wide-Lead),.13*At.Z/Tall).GetSafeNormal();
        Mesh.N[K]=World.RotateVector(J<2?Flank:J==2?(Front+Flank).GetSafeNormal():Front);
    }
    if(!Split)return;
    // Out along one end of the cut, over the middle and back along the other.
    const V Across=Kit.Heading.RotateVector(F.Along());
    const int Cut=Mesh.P.Num();
    const Stain Raw=Shade(Blend(Low,High,.4),.66);
    for(int J=0;J<=Rows;++J)Mesh.Vertex(Kit.At(Place(J,0)),Across*-Split,Raw);
    for(int J=Rows-1;J>=0;--J)Mesh.Vertex(Kit.At(Place(J,5)),Across*-Split,Raw);
    for(int N=1;N<2*Rows;++N)Mesh.Tri(Cut,Cut+N+1,Cut+N);
}
// A long stone with a rolled face, such as a lip or a cornice. Section lists places out from
// the wall and up it. It starts in the wall, goes over the top and down the front, and
// ends in the wall again. Bow is how much further the middle of the length stands out. The
// ends are flat with a worn edge. All of it is multiplied by Size.
void FKeeper::Moulding(int Id,const FFace& F,double Half,double Bow,double Size,std::initializer_list<FVector2D> Section,const Stain& Low,const Stain& High)
{
    if(!Ornate)return;
    constexpr int Rows=8;
    constexpr double Ease=2.4;
    const FVector2D* Cut=Section.begin();
    const int Last=int(Section.size())-1;
    const double Head=Cut[0].Y,Foot=Cut[Last].Y,Mid=.5*(Head+Foot);
    double Deep=1.;
    for(const FVector2D& Here:Section)Deep=FMath::Max(Deep,Here.X);
    // The first row and the last are the middle of either end, and the ones next to them its rim.
    const double Along[Rows+1]={-Half,-Half,Ease-Half,-.5*Half,0.,.5*Half,Half-Ease,Half,Half};
    Mould(Kit.Art(Id),Rows,Last,false,[&](int J,int K)
    {
        const double Share=Along[J]/Half,Out=FMath::Max(0.,Cut[K].X)/Deep;
        V Spot(Cut[K].X+Bow*(1.-Share*Share)*Out,Along[J],Cut[K].Y);
        if(J%Rows==0)Spot=V(.5*Deep,Along[J],Mid);
        else if(J==1 || J==Rows-1)Spot=V(Cut[K].X-Ease*Out,Along[J],Mid+(Cut[K].Y-Mid)*(1.-2.*Ease/(Head-Foot)));
        return F.At(Spot.X*Size,Spot.Y*Size,Spot.Z*Size);
    },[&](int J,int K)
    {
        const double Out=FMath::Max(0.,Cut[K].X)/Deep;
        return Shade(Blend(Low,High,(Cut[K].Y-Foot)/(Head-Foot)),FMath::Lerp(.8,1.05,Out)+.03*sin(1.9*J+1.3*K));
    });
}
// The rain guardian: ripple eyes, leaf brows, a stepped nose and a mouth that
// runs with jade. F is on the wall, under the middle of the chin.
void FKeeper::Guardian(int Id,const FFace& F,double Size,bool Plumed)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    auto Stone=[&](FSpan Y,FSpan Z,double Deep,double Swell,double Taper,const Stain& Low,const Stain& High)
    {
        Carve(Id,F,{Y.Lo*Size,Y.Hi*Size},{Z.Lo*Size,Z.Hi*Size},Deep*Size,Swell*Size,2.2*Size,Taper,Low,High);
    };
    // The upper lip is a single stone, so nothing parts it under the nose. It rolls out over
    // the mouth and keeps the arris that the jade drips from. The lower one is its answer.
    Moulding(Id,F,112.,2.,Size,{{-1.,160.},{20.,160.},{25.2,157.6},{27.8,152.5},{28.4,146.5},{27.8,141.},{24.8,138.},{-1.,138.}},Apricot,Cream);
    Moulding(Id,F,100.,2.,Size,{{-1.,50.},{16.,50.},{21.4,48.2},{24.,43.4},{24.4,36.5},{22.,29.8},{16.4,26.},{-1.,26.}},Clay,Apricot);
    // The nose climbs in three steps, like the temple stairs. The lower two reach the eyes.
    Stone({-39.,39.},{159.6,190.},32.,1.4,.97,Terra,Apricot);
    Stone({-29.,29.},{190.,224.},26.5,1.5,.97,Terra,Apricot);
    Stone({-19.,19.},{224.,264.},19.,1.7,.88,Terra,Cream);
    for(int S:{-1,1})
    {
        auto Spot=[&](double X,double Y,double Z){return F.At(X*Size,S*Y*Size,Z*Size);};
        auto Tile=[&](FSpan X,FSpan Y,FSpan Z,const Stain& Low,const Stain& High,double Ease=0.)
        {
            Tint(Id,F,{X.Lo*Size,X.Hi*Size},Flip(S,Y.Lo*Size,Y.Hi*Size),{Z.Lo*Size,Z.Hi*Size},Low,High,Ease*Size);
        };
        Tile({-1.,4.},{0.,106.},{50.,138.},Plum,Lagoon);
        Stone(Flip(S,100.,134.),{40.,74.},15.,1.5,1.,Clay,Terra);
        Stone(Flip(S,106.,166.),{74.,164.},13.,2.2,1.,Terra,Apricot);
        Tile({-1.,22.},{112.,140.},{124.,150.},Apricot,Cream,2.6);
        for(double Y:{14.,50.,88.})
        {
            const double Long=(Y>80.?68.:Y>40.?44.:30.)*Size,Radius=(Y>80.?15.:11.)*Size;
            if(!Plumed)Drip(Id,Spot(15.,Y,139.),Long,Radius);
            else
            {
                // The water curls forward as it leaves the lip. The bright
                // underside is reflected up into the jade on the front.
                const V Start=Spot(16.,Y,140.);
                constexpr int Rows=16,Sides=24;
                Mould(Mesh,Rows,Sides,true,[&](int J,int K)
                {
                    const double U=double(J)/Rows,A=FullTurn*K/Sides;
                    const double R=Radius*sqrt(U)*(.83+.21*U-.07*cos(FullTurn*U))*(J==Rows?.66:1.);
                    return Start+V(Long*.091*(1.-U)*(1.-U)+R*cos(A),R*sin(A),Long*(U-1.));
                },[&](int J,int K)
                {
                    const double U=double(J)/Rows,A=FullTurn*K/Sides;
                    const Stain Pool=Blend(Mint,Jade,FMath::SmoothStep(.12,.87,U));
                    return Shade(Pool,(1.06+.16*cos(A+S*.63))*(1.-.53*FMath::SmoothStep(.72,1.,U)));
                });
            }
        }
        // A nostril with a raised wing. Its foot is let into the front of the lowest step, which
        // is 33 cm out there, and its dark floor clears that by half a centimetre.
        const FFace Wing=F.Shift(33.3*Size,S*19.*Size,173.*Size,S*.03);
        const Q Bore=Wing.Turn*Upright;
        Polish(Mesh,Wing.Foot,Bore,7.4*Size,16,{{1.,-.16,Shade(Terra,.72)},{.97,.13,Terra},{.83,.24,Apricot},{.64,.09,Shade(Terra,.6)}});
        Polish(Mesh,Wing.Foot,Bore,7.4*Size,16,{{.64,.09,Plum},{0.,.03,Shade(Plum,.6)}});
        Eye(Id,F,S*88.*Size,226.*Size,62.*Size);
        // The brows ride over the rim of the eye, so they are raised with it. Their tips curl up
        // off the wall.
        const V Out=F.Out(),Over=Out*Berth(62.*Size);
        if(Plumed)
        {
            Pinion(Mesh,F,{V(12.,S*12.,240.),V(17.,S*178.,302.),24.,6.,-S*8.,Lagoon,Jade});
            Pinion(Mesh,F,{V(15.,S*9.,250.),V(22.,S*148.,338.),23.,11.,-S*9.,MossDeep,MossLit});
            Pinion(Mesh,F,{V(17.,S*6.,259.),V(30.,S*82.,357.),19.,15.,-S*8.,Jade,Mint});
            // One quiet catchlight on the domed pupil.
            Polish(Mesh,F.At(18.6,S*88.-3.,231.),F.Turn*Upright,3.4,16,
                {{1.,-.52,Amber},{.97,.11,Pollen},{.75,.25,Cream},{.4,.34,Cream},{0.,.37,Cream}});
            // The two narrow jambs frame the entire face. Their capitals
            // meet the spring of the arch and their feet disappear in turf.
            Stone(Flip(S,246.,274.),{-4.,36.},13.,1.3,.98,Plum,Apricot);
            Stone(Flip(S,251.,272.),{36.,216.},9.,1.2,1.,Lagoon,Jade);
            Stone(Flip(S,246.,274.),{216.,240.},14.,1.4,1.,Terra,Cream);
            Stone(Flip(S,249.,273.),{240.,314.},10.,1.,.98,Clay,Apricot);
            Tile({3.,15.},{245.,274.},{31.,37.},Gilt,Gilt,1.4);
            Tile({3.,15.},{245.,274.},{235.,241.},Gilt,Gilt,1.4);
            Pinion(Mesh,F,{V(8.,S*261.,44.),V(8.,S*261.,204.),7.,2.6,0.,Jade,Mint});
            Gem(Id,F.Shift(10.),S*261.,277.,8.,.72,Mint);
        }
        else
        {
            Frond(Mesh,Spot(12.,26.,250.)+Over,Spot(14.,170.,300.)+Over,Out,25.*Size,9.*Size,MossDeep,Moss,.32);
            Frond(Mesh,Spot(15.,20.,264.)+Over,Spot(20.,142.,338.)+Over,Out,25.*Size,10.*Size,Moss,MossLit,.32);
            Frond(Mesh,Spot(18.,14.,276.)+Over,Spot(16.,84.,362.)+Over,Out,22.*Size,10.*Size,Jade,MossLit,.32);
        }
        // Three drops down the cheek, outside the corner of the mouth and tilted with the stone.
        for(int K=0;K<3;++K)Gem(Id,F.Shift(13.3*Size,S*152.*Size,(96.+26.*K)*Size,S*.11),0.,0.,8.*Size,.7,K%2?Gilt:Mint);
        // Ear suns, with a strand of blossom from each.
        Sun(Id,F,S*200.*Size,172.*Size,32.*Size,50.*Size,12,4.*Size+1.);
        // On a small face the strand is too fine to be worth a cloth of its own.
        if(Size>.65)Hang(Id,Spot(8.,200.,142.),104.*Size,15.*Size,int(F.Foot.Y)+S);
    }
}
// Stepped frets and rain rings along one bed of a wall.
void FKeeper::Frieze(int Id,const FFace& F,FSpan Y,double Z)
{
    if(!Ornate)return;
    const int Count=FMath::Max(1,FMath::RoundToInt32(Y.Half()/38.));
    for(int K=0;K<Count;++K)
    {
        const double At=FMath::Lerp(Y.Lo,Y.Hi,(K+.5)/Count);
        if(K%2)
        {
            Trim(Id,F,{-1.,5.},{At-24.,At+24.},{Z-20.,Z-10.},Cream);
            Trim(Id,F,{-1.,5.},{At-15.,At+15.},{Z-10.,Z+2.},Jade);
            Trim(Id,F,{-1.,5.},{At-6.,At+6.},{Z+2.,Z+16.},Gilt);
            continue;
        }
        // On the temple roof the frieze is chest high, and runs over a bed that stands proud.
        Ripple(Id,F,At,Z-2.,21.,1.,Mint,Z<200.?Berth(21.):0.);
    }
}
// Cut stones under a flat span. Spring is their lowest point, at the piers, and
// it always leaves room for a head. The arrises are sharp unless they are given some Ease.
void FKeeper::Arch(int Id,const FFace& F,FSpan X,double Half,double Spring,double Crown,int Count,double Ease)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const double Rise=Crown-Spring,R=(Half*Half+Rise*Rise)/(2.*Rise),Middle=R+17.;
    const double Swing=asin(FMath::Min(1.,Half/R)),Pitch=2.*Swing/Count;
    const V Centre=Kit.At(F.At(X.Mid(),0.,Crown-R));
    for(int K=0;K<Count;++K)
    {
        const double A=(K+.5)*Pitch-Swing;
        const V Heart=F.At(X.Mid(),sin(A)*Middle,Crown-R+cos(A)*Middle),Block(X.Half(),Middle*Pitch*.5-.8,17.);
        const Q Tilt=F.Turn*Q(V::ForwardVector,-A);
        const int First=Mesh.P.Num();
        // The key stands proud of the others and is gilt.
        if(K==Count/2)Worn(Id,Heart,Block+V(7.,0.,7.),Tilt,2.,Gilt);
        else if(Ease>0.)Worn(Id,Heart,Block,Tilt,Ease,K%2?Apricot:Cream);
        else Kit.Box(Id,Heart,Block,K%2?Apricot:Cream,Tilt);
        // Every joint runs to the middle of the curve. As plain boxes, two neighbours would lie
        // in each other over the opening and gape along the back. The foot is a little dark.
        const V Aside=Kit.Heading.RotateVector(Tilt.GetAxisY()),Outward=Kit.Heading.RotateVector(Tilt.GetAxisZ());
        for(int J=First;J<Mesh.P.Num();++J)
        {
            const V Arm=Mesh.P[J]-Centre;
            const double Far=Arm|Outward;
            Mesh.P[J]+=Aside*((Arm|Aside)*(Far/Middle-1.));
            Mesh.Colors[J]=Shade(Stain(Mesh.Colors[J]),FMath::Lerp(.84,1.04,FMath::Clamp((Far-R)/34.,0.,1.))).Color;
        }
    }
}
// An arch under a slab of the first level. Three boxes follow its curve, and
// plaster closes the gap between the cut stones and the slab.
void FKeeper::Vault(int Id,const FFace& F,FSpan X,double Half,double Spring,int Count,double Ease)
{
    const FSpan Web{X.Lo+5.,X.Hi-5.};
    Body(Id,F,X,{-Half*.66,Half*.66},{304.,SoffitOne});
    for(int S:{-1,1})
    {
        Body(Id,F,X,Flip(S,Half*.66,Half),{Spring+12.,SoffitOne});
        Tint(Id,F,Web,Flip(S,Half*.68,Half),{Spring+39.,SoffitOne},Terra,Apricot);
        Tint(Id,F,Web,Flip(S,Half*.3,Half*.68),{300.,SoffitOne},Terra,Apricot);
    }
    Arch(Id,F,X,Half,Spring,300.,Count,Ease);
}
// A lit seed pod under a jade cap. Every pod hangs from its own panel.
void FKeeper::Lantern(int Id,V Hook,double Cord,double Radius)
{
    if(!Ornate)return;
    const V Heart=Hook-Lift(Cord+Radius*1.4);
    Kit.Rod(Id,Hook+Lift(1.),Heart+Lift(Radius),1.5,Vinewood,5);
    auto& Mesh=Kit.Art(Id);
    const Stain Deep=Shade(Jade,.66);
    Spin(Mesh,Heart,Q::Identity,Radius,18,
        {{0.,-1.42,Ember},{.2,-1.3,Ember},{.6,-.94,Ember},{.88,-.44,Blend(Ember,Amber,.5)},{.96,.02,Amber},{.88,.42,Amber},{.64,.72,Amber}},.09);
    Spin(Mesh,Heart,Q::Identity,Radius,12,
        {{.92,.52,Deep},{.9,.66,Jade},{.6,.9,Jade},{.28,1.08,Jade},{.15,1.24,Deep},{0.,1.3,Deep}});
    for(int K=0;K<4;++K)
    {
        const V Out=Compass(K*QuarterTurn+.4);
        Leaf(Mesh,Heart+Lift(Radius*.95),Heart+Out*(Radius*1.5)+Lift(Radius*.3),(Out+Lift(1.)).GetSafeNormal(),Radius*.4,K%2?Moss:MossLit);
    }
    Kit.Kindle(Id,Kit.At(Heart),Radius,0xffa347);
}

// A lit seed in a cup of six leaves. They hug it as far as its shoulder, and there their tips
// curl over. It reaches 27 cm down from its heart, so set it that high or a little lower.
void FKeeper::Bud(int Id,V Heart,double Size)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    Spin(Mesh,Heart,Q::Identity,Size,18,
        {{10.,-27.,Shade(Ember,.8)},{18.6,-13.,Ember},{22.8,1.,Blend(Ember,Amber,.6)},{20.6,14.,Amber},{12.6,23.6,Amber},
         {0.,28.,Dyed(Amber,Cream,.35)}},.08);
    for(int K=0;K<6;++K)
    {
        const V Out=Compass(K*FullTurn/6.);
        Frond(Mesh,Heart+Out*(11.*Size)-Lift(24.*Size),Heart+Out*(27.*Size)+Lift(24.*Size),(Out-Lift(.3)).GetSafeNormal(),
              11.6*Size,6.*Size,MossDeep,MossLit,1.1);
    }
    Kit.Kindle(Id,Kit.At(Heart),23.*Size,0xffa347);
}
// Fig roots break out of a wall under its moss and clasp it on their way down to the lawn.
void FKeeper::Roots(int Id,const FFace& F,FSpan Y,double Top,int Count)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    for(int K=0;K<Count;++K)
    {
        const double Side=FMath::Lerp(Y.Lo,Y.Hi,(K+.5)/Count),Wave=K%2?15.:-15.;
        Stem(Mesh,{F.At(-9.,Side,Top),F.At(17.,Side+Wave,Top*.76),F.At(10.,Side-Wave*.6,Top*.5),F.At(17.,Side+Wave*.9,Top*.24),F.At(28.,Side+Wave*1.6,-14.)},
             7.+2.*(K%2),12.,Bark,8,3,-1.,.1);
    }
}
// A dome of overlapping petals round a soft, uneven core. The petals leave the underside
// bare. In the crown of a tree that is just what is seen from below, so it is rounder there.
void FKeeper::Cushion(FMesh& Mesh,V Where,double Radius,const Stain& Low,const Stain& High,double Twist)
{
    if(!Ornate)return;
    constexpr int Petals=15;
    const bool Great=Radius>45.;
    const int Rows=Great?7:6,Steps=Great?14:10;
    Mould(Mesh,Rows,Steps,true,[&](int J,int K)
    {
        const double Lean=HalfTurn*(double(J)/Rows-.5),A=Twist+K*FullTurn/Steps,Flat=cos(Lean);
        const double R=Radius*(.88+.07*sin(3.*A+1.9*J)*Flat);
        return Where+Compass(A)*(R*Flat)+Lift(.73*R*sin(Lean));
    },[&](int J,int)
    {
        const double Sky=double(J)/Rows;
        return Shade(Blend(Low,High,Sky),.78+.26*Sky);
    });
    for(int K=0;K<Petals;++K)
    {
        const double Up=.96-1.36*K/(Petals-1.),Girth=sqrt(1.-Up*Up);
        const V Around=Compass(Twist+K*2.39996),Out=Around*Girth+Lift(Up),Down=Around*Up-Lift(Girth);
        const V Seat=Where+V(Out.X,Out.Y,Out.Z*.74)*(Radius*.84);
        Leaf(Mesh,Seat,Seat+(Down*.86+Out*.3)*(Radius*.72),Out,Radius*.36,Blend(Low,High,.5+.5*Up),.8);
    }
}
// Living rock in the same painted beds as the walls, with its corners cut away.
// Two crossed boxes follow those corners. A sharp crag tapers too hard for that
// and takes its two boxes one above the other.
void FKeeper::Crag(int Id,const FCut& Low,const FCut& High,bool Sharp,int Seed)
{
    const V Rise=High.Heart()-Low.Heart();
    const Q Lean=Q::FindBetweenNormals(V::UpVector,Rise.GetSafeNormal());
    for(int K:{0,1})
    {
        const FCut Cut=Between(Low,High,Sharp?.25+.5*K:.5);
        const double Corner=Sharp?0.:.2*FMath::Min(Cut.Deep,Cut.Wide);
        Kit.Block(Id,Cut.Heart(),V(Cut.Deep-(K?0.:Corner),Cut.Wide-(K?Corner:0.),Rise.Size()*(Sharp?.25:.5)),Lean);
    }
    if(!Ornate)return;

    auto& Mesh=Kit.Art(Id);
    FRandomStream Chisel(Seed);
    V Under[8],Over[8];
    bool Begun=false;
    for(int Storey=0;Storey<5;++Storey)for(int J=0;J<UE_ARRAY_COUNT(Beds);++J)
    {
        const FBed& Bed=Beds[J];
        const double Seam=J?Storey*LevelOne+Beds[J-1].Top:Storey?Storey*LevelOne:Low.Z;
        const double Lo=FMath::Max(Low.Z,Seam),Hi=FMath::Min(High.Z,Storey*LevelOne+Bed.Top);
        if(Hi-Lo<2.)continue;
        double Chips[8];
        for(double& Chip:Chips)Chip=Chisel.FRandRange(.965f,1.035f);
        // Eight corners from +X towards +Y.
        auto Ring=[&](double Z,V (&Out)[8])
        {
            const FCut Cut=Between(Low,High,(Z-Low.Z)/(High.Z-Low.Z));
            const double A=Cut.Deep+Bed.Proud,B=Cut.Wide+Bed.Proud,Bevel=.32*FMath::Min(A,B);
            const double Fore[8]={A,A,A-Bevel,Bevel-A,-A,-A,Bevel-A,A-Bevel};
            const double Side[8]={Bevel-B,B-Bevel,B,B,B-Bevel,Bevel-B,-B,-B};
            for(int K=0;K<8;++K)Out[K]=V(Cut.X+Fore[K]*Chips[K],Cut.Y+Side[K]*Chips[K],Z);
        };
        auto Course=[&](const V (&From)[8],const V (&To)[8],const Stain& Foot,const Stain& Head)
        {
            for(int K=0;K<8;++K)
            {
                const int Next=(K+1)%8,First=Mesh.P.Num();
                Quad(Mesh,From[K],From[Next],To[Next],To[K],Foot);
                Mesh.Colors[First+2]=Head.Color;
                Mesh.Colors[First+3]=Head.Color;
            }
        };
        const Stain Tone(Storey==0?Bed.Low:Storey==1?Bed.Middle:Bed.High,.88f);
        const Stain Dark=Shade(Tone,.8),Light=Shade(Tone,1.06);
        Ring(Lo,Under);
        // A level ledge joins each bed to the one below it.
        if(Begun)Course(Over,Under,Dark,Dark);
        Ring(Hi,Over);
        Course(Under,Over,Dark,Light);
        Begun=true;
    }
    // The rock keeps its cuts. The moss on top of it is a soft hump that laps over the edge.
    Mould(Mesh,3,8,true,[&](int J,int K)
    {
        static constexpr double Hump[4][2]={{1.03,-4.},{1.,3.},{.6,7.5},{0.,9.}};
        return FMath::Lerp(High.Heart(),Over[K%8],Hump[J][0])+Lift(Hump[J][1]);
    },[&](int J,int){return Shade(Blend(Moss,MossLit,.3*J),.84+.07*J);});
    for(int Side=0;Side<4;++Side)
    {
        // The rock spreads towards its foot. The moss leans back with it, so it lies on the stone.
        const bool Fore=Side%2==0;
        const V Way=Compass(Side*QuarterTurn);
        const double Near=Fore?High.Deep:High.Wide,Far=Fore?Low.Deep:Low.Wide;
        const double Spread=FMath::Max(0.,((Low.Heart()-High.Heart())|Way)+Far-Near);
        FFace Face(High.Heart()+Way*(Near+5.),Side*QuarterTurn);
        Face.Turn=Face.Turn*Q(V::RightVector,-FMath::Atan2(Spread,High.Z-Low.Z));
        const double Half=(Fore?High.Wide:High.Deep)*.66;
        Drape(Id,Face,{-Half,Half},1.,FMath::Min(54.,(High.Z-Low.Z)*.3),Seed+Side);
    }
}
// A blossom tree. The trunk stops a body, and the crown is only petals.
void FKeeper::Tree(int Id,V Foot,double Yaw,double Size,int Seed)
{
    const FFace F(Foot,Yaw);
    Body(Id,F,{-15.*Size,15.*Size},{-15.*Size,15.*Size},{0.,208.*Size});
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    FRandomStream Sap(Seed);
    auto Spot=[&](double X,double Y,double Z){return F.At(X*Size,Y*Size,Z*Size);};
    Stem(Mesh,{Spot(0.,0.,-6.),Spot(5.,-3.,44.),Spot(-4.,5.,104.),Spot(5.,3.,160.),Spot(0.,-2.,212.)},17.*Size,10.*Size,Bark,10,3,-1.,.09);
    for(int K=0;K<5;++K)
    {
        const double A=K*FullTurn/5.+.4*Sap.FRand(),Tall=282.+34.*(K%2)+20.*Sap.FRand(),Broad=64.+10.*Sap.FRand();
        auto Limb=[&](double Reach,double Up){return Spot(cos(A)*Reach,sin(A)*Reach,Up);};
        Stem(Mesh,{Limb(8.,26.),Limb(20.,9.),Limb(38.,-3.),Limb(56.,-16.)},8.*Size,2.5*Size,Bark);
        Stem(Mesh,{Limb(2.,176.),Limb(34.,222.),Limb(72.,Tall-34.),Limb(98.,Tall-8.)},8.5*Size,4.*Size,Bark);
        Cushion(Mesh,Limb(104.,Tall),Broad*Size,K%2?Petal:Blend(Petal,Lilac,.4),Blush,A);
        Cushion(Mesh,Limb(46.,Tall+66.),(Broad-6.)*Size,K%2?Blend(Petal,Blush,.4):Petal,K%2?Cream:Blush,A+1.);
        if(K%2==0)Hang(Id,Limb(124.,Tall-18.),84.*Size,13.*Size,Seed+K);
    }
    Cushion(Mesh,Spot(0.,0.,404.),58.*Size,Blend(Petal,Blush,.5),Cream,2.);
}
// A pot-bellied jar with seedlings in its mouth.
void FKeeper::Urn(int Id,V Foot,double Radius,double Tall,const Stain& Low,const Stain& High)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const Stain Dim=Shade(Gilt,.64),Neck=Shade(Low,.78);
    Spin(Mesh,Foot,Q::Identity,1.,Radius>20.?18:10,
        {{.62*Radius,0.,Shade(Low,.72)},{.8*Radius,.07*Tall,Low},{.97*Radius,.27*Tall,Low},{Radius,.43*Tall,Blend(Low,High,.4)},
         {.93*Radius,.6*Tall,High},{.74*Radius,.74*Tall,High},{.58*Radius,.83*Tall,High},{.56*Radius,.9*Tall,Neck},
         {.56*Radius,.9*Tall,Dim},{.68*Radius,.94*Tall,Gilt},{.75*Radius,.985*Tall,Shade(Gilt,1.14)},{.7*Radius,Tall,Gilt},{.62*Radius,.98*Tall,Dim},
         {.62*Radius,.98*Tall,MossDeep},{0.,Tall,Moss}});
    for(int K=0;K<6;++K)
    {
        const V Out=Compass(K*FullTurn/6.+.3),Seat=Foot+Out*(Radius*.3)+Lift(Tall-1.);
        Leaf(Mesh,Seat,Seat+Out*(Radius*.9)+Lift(Radius*(K%2?.6:1.1)),V::UpVector,Radius*.3,K%2?Moss:MossLit);
        if(K%2)Flower(Mesh,Seat-Lift(1.),Seat+Lift(Radius*.8),(Out*.6+Lift(1.)).GetSafeNormal(),Radius*.5,K==3?Lilac:Petal,K*1.1);
    }
}
// A trough of flowers, waist high, to crouch behind.
int FKeeper::Trough(const FFace& F,double Long,double Deep,std::initializer_list<int> Under)
{
    const int Id=Make(Part::Prop,Under,150);
    Body(Id,F,{-Long,Long},{-Deep,Deep},{0.,74.});
    if(!Ornate)return Id;
    Tint(Id,F,{-Long,Long},{-Deep,Deep},{0.,66.},Clay,Apricot);
    Trim(Id,F,{-Long-4.,Long+4.},{-Deep-4.,Deep+4.},{62.,71.},Cream,2.2);
    // The bed is heaped up in the middle and goes down behind the rim.
    Bolster(Id,F.Shift(0.,0.,0.,QuarterTurn),Long-4.,Deep-4.,{70.,76.},MossDeep,Moss,int(F.Foot.X));
    auto& Mesh=Kit.Art(Id);
    const int Count=FMath::Max(2,FMath::RoundToInt32(Long/8.));
    for(int J=0;J<Count;++J)
    {
        const V Seat=F.At(FMath::Lerp(14.-Long,Long-14.,double(J)/(Count-1)),(J*5%4-1.5)*.4*Deep,73.),Out=Compass(J*2.4);
        Leaf(Mesh,Seat,Seat+Out*24.+Lift(30.),V::UpVector,10.,J%2?Moss:MossLit);
        Leaf(Mesh,Seat,Seat-Out*22.+Lift(24.),V::UpVector,9.,J%2?MossLit:Moss);
        Flower(Mesh,Seat,Seat+Lift(28.+5.*(J%3)),(Out*.4+Lift(1.)).GetSafeNormal(),16.,J%3==0?Blush:J%3==1?Petal:Lilac,J);
    }
    return Id;
}
// A broad board on a carved base that fills the space below it.
int FKeeper::Table(const FFace& F,double Long,double Deep,double Tall,std::initializer_list<int> Under)
{
    const int Id=Make(Part::Prop,Under,130);
    const double Floor=F.Foot.Z>0.?0.:Rooted;
    Body(Id,F,{-Long,Long},{-Deep,Deep},{Floor,Tall});
    if(!Ornate)return Id;
    Tint(Id,F,{5.-Long,Long-5.},{5.-Deep,Deep-5.},{Floor,Tall-9.},Bark,Terra);
    Trim(Id,F,{2.-Long,Long-2.},{2.-Deep,Deep-2.},{Floor,9.},Plum);
    Tint(Id,F,{-Long,Long},{-Deep,Deep},{Tall-10.,Tall},Apricot,Cream,2.);
    for(double Side:{0.,HalfTurn})
    {
        const FFace Skin=F.Shift(0.,0.,0.,QuarterTurn+Side).Shift(Deep-5.);
        const int Count=FMath::Max(1,FMath::RoundToInt32(Long/34.));
        for(int K=0;K<Count;++K)Gem(Id,Skin,FMath::Lerp(5.-Long,Long-5.,(K+.5)/Count),Tall*.46,14.,.3,K%2?Jade:Mint);
    }
    return Id;
}
// A pool in a carved rim, with lilies on it.
int FKeeper::Basin(const FFace& F,double Long,double Deep,double Tall,std::initializer_list<int> Under)
{
    const int Id=Make(Part::Prop,Under,180);
    const double Floor=F.Foot.Z>0.?0.:Rooted,Pool=Tall-8.;
    Body(Id,F,{-Long,Long},{-Deep,Deep},{Floor,Tall});
    if(!Ornate)return Id;
    Tint(Id,F,{4.-Long,Long-4.},{4.-Deep,Deep-4.},{Floor,Tall-18.},Plum,Jade);
    Tint(Id,F,{-Long,Long},{-Deep,Deep},{Floor,13.},Plum,Clay);
    for(int S:{-1,1})
    {
        Tint(Id,F,{-Long,Long},Flip(S,Deep-11.,Deep),{Tall-20.,Tall},Apricot,Cream);
        Tint(Id,F,Flip(S,Long-11.,Long),{11.-Deep,Deep-11.},{Tall-20.,Tall},Apricot,Cream);
    }
    auto& Mesh=Kit.Art(Id);
    Quad(Mesh,F.At(10.-Long,10.-Deep,Pool),F.At(Long-10.,10.-Deep,Pool),F.At(Long-10.,Deep-10.,Pool),F.At(10.-Long,Deep-10.,Pool),Jade);
    // Each ripple is a low swell that rises out of the pool and takes its colour.
    const double Free=FMath::Min(Long,Deep)-13.;
    for(int K=0;K<3;++K)
    {
        const double R=Free*(.3+.32*K);
        Spin(Mesh,F.At(0.,0.,Pool),F.Turn,1.,28,{{R+1.7,-.2,Jade},{R,.9,Mint},{R-1.7,-.2,Jade}});
    }
    for(int K=0;K<4;++K)
    {
        // A pad is notched to the middle and turns its rim up out of the water.
        const V Pad=F.At((Long-27.)*(K%2?.8:-.7),(Deep-27.)*(K/2?.85:-.8),Pool+1.2);
        const double Wide=12.-1.5*(K%3),Turn=2.1*K;
        Mould(Mesh,2,14,false,[&](int J,int I)
        {
            const double Reach=J==0?Wide:J==1?.74*Wide:0.;
            return Pad+Compass(Turn+.28+(FullTurn-.56)*I/14.)*Reach+Lift(J==0?1.3:0.);
        },[&](int J,int){return Shade(K%2?Moss:MossLit,J==0?1.12:J==1?.94:.76);});
        if(K%3==0)Blossom(Mesh,Pad+Lift(2.),V::UpVector,11.,K?Blush:Petal,K);
    }
    return Id;
}
// Shelves of jars. F is at the foot of a wall and looks into the room.
void FKeeper::Shelf(int Id,const FFace& F,double Half,double Deep,double Tall,bool Pigment)
{
    Body(Id,F,{0.,Deep},{-Half,Half},{Rooted,Tall});
    if(!Ornate)return;
    Tint(Id,F,{0.,5.},{2.-Half,Half-2.},{-4.,Tall-3.},Bark,Terra);
    for(int S:{-1,1})Tint(Id,F,{0.,Deep},Flip(S,Half-6.,Half),{-4.,Tall},Umber,Apricot);
    Trim(Id,F,{0.,Deep+2.},{-Half-2.,Half+2.},{Tall-7.,Tall},Gilt);
    constexpr int Rows=4;
    const int Count=FMath::Max(2,FMath::RoundToInt32(Half/15.));
    for(int J=0;J<Rows;++J)
    {
        const double Board=8.+(Tall-20.)*J/Rows;
        Trim(Id,F,{0.,Deep-1.},{5.-Half,Half-5.},{Board,Board+5.},Apricot);
        for(int K=0;K<Count;++K)
        {
            const int Kind=(J*5+K*3)%7;
            if(Kind==6)continue;
            const double R=8.5+1.4*(Kind%3);
            const V Seat=F.At(Deep*.56,FMath::Lerp(11.-Half,Half-11.,(K+.5)/Count),Board+5.);
            const Stain& Glaze=Pigment?(Kind%3==0?Petal:Kind%3==1?Lilac:Pollen):(Kind%3==0?Jade:Kind%3==1?Terra:Cream);
            const Stain Lid=Pigment?Shade(Glaze,1.1):Umber;
            Spin(Kit.Art(Id),Seat,Q::Identity,R,8,
                {{.66,0.,Shade(Glaze,.76)},{.95,.5,Glaze},{1.,1.06,Glaze},{.8,1.64,Shade(Glaze,1.08)},{.52,1.94,Shade(Glaze,.8)},
                 {.52,1.94,Shade(Lid,.8)},{.56,2.06,Lid},{0.,2.24,Lid}});
        }
    }
}
// A slatted crate with a gilt ring on each side.
void FKeeper::Crate(int Id,const FFace& F,double Long,double Deep,FSpan Z)
{
    const double Floor=F.Foot.Z>0. || Z.Lo>0.?Z.Lo:Rooted,R=.4*FMath::Min(FMath::Min(Long,Deep),Z.Half());
    Body(Id,F,{-Long,Long},{-Deep,Deep},{Floor,Z.Hi});
    if(!Ornate)return;
    Tint(Id,F,{3.-Long,Long-3.},{3.-Deep,Deep-3.},{Floor,Z.Hi-2.},Umber,Apricot);
    for(double Rail:{Z.Lo,Z.Hi-8.})Trim(Id,F,{-Long,Long},{-Deep,Deep},{Rail,Rail+8.},Bark);
    for(int S:{-1,1})for(int E:{-1,1})Trim(Id,F,Flip(S,Long-8.,Long+.6),Flip(E,Deep-8.,Deep+.6),{Z.Lo,Z.Hi+.6},Umber);
    for(int J=0;J<4;++J)Gem(Id,F.Shift(0.,0.,0.,J*QuarterTurn).Shift((J%2?Deep:Long)-3.),0.,Z.Mid(),R,.3,Jade);
}

// The temple's ground floor. Two aisles and a gallery run round the seed vault,
// and the grand stair covers the middle of the front.
void FKeeper::TempleGround()
{
    constexpr FSpan Tall{Rooted,SoffitOne};
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        FrontMid[K]=Make(Part::Masonry,{});
        Wall(FrontMid[K],{-660.,-620.},Flip(S,0.,540.),Tall);
        // The end piece carries the head of the aisle door.
        FrontEnd[K]=Make(Part::Masonry,{});
        Wall(FrontEnd[K],{-660.,-620.},Flip(S,540.,1000.),Tall,{Doorway(Flip(S,540.,740.))});
        SideFront[K]=Make(Part::Masonry,{});
        Wall(SideFront[K],{-1060.,-660.},Flip(S,960.,1000.),Tall,{{-930.,-790.,104.,214.}});
        // Only the -Y aisle has a postern.
        SideMid[K]=Make(Part::Masonry,{});
        if(K)Wall(SideMid[K],{-1500.,-1060.},Flip(S,960.,1000.),Tall);
        else Wall(SideMid[K],{-1500.,-1060.},Flip(S,960.,1000.),Tall,{Doorway({-1390.,-1190.})});
        SideRear[K]=Make(Part::Masonry,{});
        Wall(SideRear[K],{-1900.,-1500.},Flip(S,960.,1000.),Tall,{{-1690.,-1550.,104.,214.}});
        RearEnd[K]=Make(Part::Masonry,{});
        Wall(RearEnd[K],{-1940.,-1900.},Flip(S,560.,1000.),Tall);
        Rear[K]=Make(Part::Masonry,{});
        Wall(Rear[K],{-1940.,-1900.},Flip(S,110.,560.),Tall);
        VaultFront[K]=Make(Part::Masonry,{});
        Wall(VaultFront[K],{-1080.,-1040.},Flip(S,110.,560.),Tall);
        VaultSide[K][0]=Make(Part::Masonry,{});
        Wall(VaultSide[K][0],{-1450.,-1080.},Flip(S,520.,560.),Tall);
        VaultSide[K][1]=Make(Part::Masonry,{});
        if(K)Wall(VaultSide[K][1],{-1900.,-1450.},Flip(S,520.,560.),Tall);
        else Wall(VaultSide[K][1],{-1900.,-1450.},Flip(S,520.,560.),Tall,{Doorway({-1730.,-1530.})});
        VaultPost[K]=Make(Part::Masonry,{});
        Pillar(VaultPost[K],V(-1480.,S*200.,0.),30.,SoffitOne);
    }
    const int RearHead=Make(Part::Masonry,{Rear[0],Rear[1]});
    Wall(RearHead,{-1940.,-1900.},{-110.,110.},{DoorTall,SoffitOne});
    const int VaultHead=Make(Part::Masonry,{VaultFront[0],VaultFront[1]});
    Wall(VaultHead,{-1080.,-1040.},{-110.,110.},{DoorTall,SoffitOne});
    if(!Ornate)return;

    Portal(Rear[1],Rear[0],RearHead,FFace(V(-1940.,0.,0.),HalfTurn),110.,true);
    Portal(Rear[0],Rear[1],RearHead,FFace(V(-1900.,0.,0.),0.),110.,false);
    Portal(VaultFront[0],VaultFront[1],VaultHead,FFace(V(-1040.,0.,0.),0.),110.,true);
    Portal(VaultFront[1],VaultFront[0],VaultHead,FFace(V(-1080.,0.,0.),HalfTurn),110.,false);
    const int Postern=SideMid[0],Hatch=VaultSide[0][1];
    Portal(Postern,Postern,Postern,FFace(V(-1290.,-1000.,0.),-QuarterTurn),100.,true);
    Portal(Postern,Postern,Postern,FFace(V(-1290.,-960.,0.),QuarterTurn),100.,false);
    Portal(Hatch,Hatch,Hatch,FFace(V(-1630.,-560.,0.),-QuarterTurn),100.,false);
    Portal(Hatch,Hatch,Hatch,FFace(V(-1630.,-520.,0.),QuarterTurn),100.,false);
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        const int Inner=FrontMid[K],Outer=FrontEnd[K];
        Portal(K?Inner:Outer,K?Outer:Inner,Outer,FFace(V(-620.,S*640.,0.),0.),100.,true);
        Portal(K?Outer:Inner,K?Inner:Outer,Outer,FFace(V(-660.,S*640.,0.),HalfTurn),100.,false);
        // A small guardian spouts over each basin beside the stair.
        Guardian(Inner,FFace(V(-620.,S*408.,66.),0.),.5);
        const double Look=S*QuarterTurn;
        Window(SideFront[K],FFace(V(-860.,S*1000.,0.),Look),70.,104.,214.);
        Window(SideRear[K],FFace(V(-1620.,S*1000.,0.),Look),70.,104.,214.);
        Frieze(SideFront[K],FFace(V(-860.,S*1000.,0.),Look),{-178.,178.},277.);
        Frieze(SideRear[K],FFace(V(-1700.,S*1000.,0.),Look),{-178.,218.},277.);
        if(K)Frieze(SideMid[K],FFace(V(-1280.,S*1000.,0.),Look),{-200.,200.},277.);
        for(double Y:{270.,460.})Sun(VaultFront[K],FFace(V(-1040.,S*Y,176.),0.),0.,0.,34.,58.,12);
        Frieze(VaultSide[K][0],FFace(V(-1265.,S*560.,0.),Look),{-160.,160.},277.);
        Roots(SideFront[K],FFace(V(-1000.,S*1000.,0.),Look),{-46.,46.},352.,2);
        Roots(SideRear[K],FFace(V(-1830.,S*1000.,0.),Look),{-66.,66.},352.,3);
    }
}

// Eight stone decks round the shrine at 360 cm, and the breastworks on them.
void FKeeper::TempleFloors()
{
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        Terrace[K]=Slab({-1060.,-620.},Flip(S,0.,560.),LevelOne,{FrontMid[K],VaultFront[K]});
        TerraceEnd[K]=Slab({-1060.,-620.},Flip(S,560.,1000.),LevelOne,{FrontEnd[K],SideFront[K]});
        SideDeck[K][0]=Slab({-1500.,-1060.},Flip(S,560.,1000.),LevelOne,{SideMid[K],VaultSide[K][0]});
        SideDeck[K][1]=Slab({-1940.,-1500.},Flip(S,560.,1000.),LevelOne,{SideRear[K],VaultSide[K][1],RearEnd[K]});
        ShrineFloor[K][0]=Slab({-1500.,-1060.},Flip(S,200.,560.),LevelOne,{VaultFront[K],VaultSide[K][0],VaultPost[K]});
        ShrineFloor[K][1]=Slab({-1940.,-1500.},Flip(S,200.,560.),LevelOne,{Rear[K],VaultSide[K][1],VaultPost[K]});
    }
    ShrineAisle[0]=Slab({-1500.,-1060.},{-200.,200.},LevelOne,{VaultFront[0],VaultFront[1],VaultPost[0],VaultPost[1]});
    ShrineAisle[1]=Slab({-1940.,-1500.},{-200.,200.},LevelOne,{Rear[0],Rear[1],VaultPost[0],VaultPost[1]});
    for(int K:{0,1})
    {
        const double S=K?1.:-1.,Look=S*QuarterTurn;
        Parapet(FFace(V(-634.,S*531.5,LevelOne),0.),256.5,{-180.,0.,180.},{Terrace[K],TerraceEnd[K]});
        // The first length runs on past the corner to meet the patio's own wall.
        Parapet(FFace(V(-826.,S*986.,LevelOne),Look),234.,{-110.,90.},{TerraceEnd[K]});
        Parapet(FFace(V(-1280.,S*986.,LevelOne),Look),220.,{-110.,110.},{SideDeck[K][0]});
        Parapet(FFace(V(-1720.,S*986.,LevelOne),Look),220.,{-110.,110.},{SideDeck[K][1]});
        Parapet(FFace(V(-1926.,S*766.,LevelOne),HalfTurn),206.,{-60.,110.},{SideDeck[K][1]});
    }
    if(!Ornate)return;

    // Ribs under the decks. They leave 319 cm of headroom.
    auto Rib=[&](int Id,double X,FSpan Y)
    {
        Tint(Id,Lot,{X-9.,X+9.},Y,{SoffitOne-15.,SoffitOne+1.},Umber,Apricot);
    };
    for(int K:{0,1})
    {
        const double S=K?1.:-1.,Look=S*QuarterTurn;
        for(double X:{-1010.,-870.,-730.})
        {
            Rib(TerraceEnd[K],X,Flip(S,560.,960.));
            Rib(Terrace[K],X,Flip(S,0.,560.));
        }
        for(double X:{-1430.,-1280.,-1130.})Rib(SideDeck[K][0],X,Flip(S,560.,960.));
        for(double X:{-1850.,-1710.,-1570.})Rib(SideDeck[K][1],X,Flip(S,560.,960.));
        for(double X:{-1370.,-1190.})Rib(ShrineFloor[K][0],X,Flip(S,200.,520.));
        for(double X:{-1790.,-1610.})Rib(ShrineFloor[K][1],X,Flip(S,200.,520.));
        Lantern(SideDeck[K][1],V(-1780.,S*760.,SoffitOne),6.,15.);
        Lantern(SideDeck[K][0],V(-1205.,S*760.,SoffitOne),6.,15.);
        Lantern(Terrace[K],V(-850.,S*330.,SoffitOne),6.,15.);
        Lantern(ShrineFloor[K][1],V(-1700.,S*330.,SoffitOne),6.,15.);

        // Moss and blossom run over every outer edge.
        Drape(TerraceEnd[K],FFace(V(-840.,S*1006.,0.),Look),{-220.,220.},358.,58.,61+K);
        Drape(SideDeck[K][0],FFace(V(-1280.,S*1006.,0.),Look),{-220.,220.},358.,58.,63+K);
        Drape(SideDeck[K][1],FFace(V(-1720.,S*1006.,0.),Look),{-220.,220.},358.,58.,65+K);
        Drape(SideDeck[K][1],FFace(V(-1946.,S*780.,0.),HalfTurn),{-220.,220.},358.,58.,67+K);
        Drape(Terrace[K],FFace(V(-614.,S*418.,0.),0.),{-140.,140.},358.,52.,69+K);
        Drape(TerraceEnd[K],FFace(V(-614.,S*660.,0.),0.),{-98.,98.},358.,44.,71+K);
        for(double X:{-1002.,-1150.,-1428.,-1838.,-1910.})
            Hang(X>-1060.?TerraceEnd[K]:X>-1500.?SideDeck[K][0]:SideDeck[K][1],V(X,S*1014.,350.),118.+.2*FMath::Abs(X+1400.),17.,int(X)+K);
    }
    for(double X:{-1370.,-1190.})Rib(ShrineAisle[0],X,{-200.,200.});
    for(double X:{-1790.,-1610.})Rib(ShrineAisle[1],X,{-200.,200.});
}

// The rain shrine. Its front door is the guardian's mouth, and two side doors
// open under the landings of the roof stairs.
void FKeeper::ShrineWalls()
{
    constexpr FSpan Tall{LevelOne,SoffitTwo};
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        ShrineFront[K]=Make(Part::Masonry,{VaultFront[K],ShrineFloor[K][0],Terrace[K]});
        Wall(ShrineFront[K],{-1080.,-1040.},Flip(S,110.,560.),Tall);
        ShrineSide[K][0]=Make(Part::Masonry,{VaultSide[K][0],ShrineFloor[K][0],SideDeck[K][0]});
        Wall(ShrineSide[K][0],{-1450.,-1080.},Flip(S,520.,560.),Tall);
        ShrineSide[K][1]=Make(Part::Masonry,{VaultSide[K][1],ShrineFloor[K][1],SideDeck[K][1]});
        Wall(ShrineSide[K][1],{-1900.,-1450.},Flip(S,520.,560.),Tall,{Doorway({-1860.,-1670.},LevelOne)});
        ShrineRear[K]=Make(Part::Masonry,{Rear[K],ShrineFloor[K][1],ShrineAisle[1]});
        Wall(ShrineRear[K],{-1940.,-1900.},Flip(S,0.,560.),Tall);
        // Four pillars stand at the corners of the oculus, outside its drop.
        for(int J:{0,1})
        {
            ShrinePost[K][J]=Make(Part::Masonry,{ShrineAisle[J]});
            Pillar(ShrinePost[K][J],V(J?-1560.:-1300.,S*170.,LevelOne),26.,SoffitTwo-LevelOne);
        }
    }
    ShrineHead=Make(Part::Masonry,{ShrineFront[0],ShrineFront[1]});
    Wall(ShrineHead,{-1080.,-1040.},{-110.,110.},{LevelOne+DoorTall,SoffitTwo});
    if(!Ornate)return;

    Portal(ShrineFront[1],ShrineFront[0],ShrineHead,FFace(V(-1080.,0.,LevelOne),HalfTurn),110.,true);
    for(int K:{0,1})
    {
        const double S=K?1.:-1.,Look=S*QuarterTurn;
        const int Id=ShrineSide[K][1];
        Portal(Id,Id,Id,FFace(V(-1765.,S*560.,LevelOne),Look),95.,true);
        Portal(Id,Id,Id,FFace(V(-1765.,S*520.,LevelOne),-Look),95.,false);
        // Painted panels and a gilt rail line the room.
        for(int J:{0,1,2})
        {
            const FFace Panel(V(-1140.-140.*J,S*520.,LevelOne),-Look);
            Tint(ShrineSide[K][0],Panel,{-1.,4.},{-58.,58.},{40.,224.},Lagoon,Jade);
            Trim(ShrineSide[K][0],Panel,{-1.,6.},{-62.,62.},{224.,232.},Gilt);
            Ripple(ShrineSide[K][0],Panel.Shift(4.),0.,150.,40.,.55,J==1?Amber:Mint);
        }
        const FFace Altar(V(-1900.,S*330.,LevelOne),0.);
        Sun(ShrineRear[K],Altar,0.,170.,62.,104.,14);
        for(double Y:{-120.,120.})Hang(ShrineRear[K],Altar.At(9.,Y,300.),150.,15.,int(Y)+K,Lift(8.)-Altar.Out()*13.);
        Frieze(ShrineSide[K][0],FFace(V(-1265.,S*560.,LevelOne),Look),{-170.,170.},277.);
        Frieze(ShrineFront[K],FFace(V(-1080.,S*335.,LevelOne),HalfTurn),{-170.,170.},277.);
    }
}

// The roof is broad and nearly level with the treetops. The oculus is 260 cm
// square, and anyone may fall through it.
void FKeeper::TempleRoof()
{
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        RoofFront[K]=Slab({-1300.,-1040.},Flip(S,0.,560.),LevelTwo,{ShrineFront[K],ShrineSide[K][0],ShrinePost[K][0]});
        RoofSide[K]=Slab({-1560.,-1300.},Flip(S,130.,560.),LevelTwo,{ShrineSide[K][0],ShrineSide[K][1],ShrinePost[K][0],ShrinePost[K][1]});
        RoofRear[K]=Slab({-1940.,-1560.},Flip(S,200.,560.),LevelTwo,{ShrineRear[K],ShrineSide[K][1]});
        const int Post=Make(Part::Masonry,{SideDeck[K][1]});
        Pillar(Post,V(-1682.,S*764.,LevelOne),18.,SoffitTwo-LevelOne);
        Landing[K]=Slab({-1940.,-1660.},Flip(S,560.,785.),LevelTwo,{ShrineSide[K][1],Post});
    }
    RoofMid=Slab({-1940.,-1560.},{-200.,200.},LevelTwo,{ShrineRear[0],ShrineRear[1],ShrinePost[0][1],ShrinePost[1][1]});
    for(int K:{0,1})
    {
        const double S=K?1.:-1.,Look=S*QuarterTurn;
        Parapet(FFace(V(-1054.,S*430.,LevelTwo),0.),130.,{70.*S},{RoofFront[K]});
        Parapet(FFace(V(-1170.,S*546.,LevelTwo),Look),130.,{0.},{RoofFront[K]});
        Parapet(FFace(V(-1480.,S*546.,LevelTwo),Look),180.,{-100.,60.},{RoofSide[K],RoofRear[K]});
        Parapet(FFace(V(-1800.,S*771.,LevelTwo),Look),140.,{-70.},{Landing[K]});
        Parapet(FFace(V(-1926.,S*510.,LevelTwo),HalfTurn),247.,{-150.,20.},{RoofRear[K],Landing[K]});
    }
    Parapet(FFace(V(-1926.,0.,LevelTwo),HalfTurn),263.,{-170.,0.,170.},{RoofMid});
    // Two flower troughs give the open roof some low cover, clear of the way round.
    for(int K:{0,1})
    {
        Trough(FFace(V(-1430.,K?425.:-425.,LevelTwo),0.),74.,34.,{RoofSide[K]});
    }
    if(!Ornate)return;

    // A gilt lip marks the drop. It lies flush, so it never catches a foot.
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        Trim(RoofSide[K],Lot,{-1560.,-1300.},Flip(S,126.,142.),{SoffitTwo-4.,LevelTwo+1.6},Gilt);
        Trim(RoofFront[K],Lot,{-1304.,-1288.},Flip(S,0.,142.),{SoffitTwo-4.,LevelTwo+1.6},Gilt);
        for(double X:{-1520.,-1440.,-1350.})Hang(RoofSide[K],V(X,S*125.,SoffitTwo),58.,11.,int(X)+K);
        Drape(Landing[K],FFace(V(-1800.,S*791.,0.),S*QuarterTurn),{-140.,140.},718.,44.,83+K);
        Drape(RoofFront[K],FFace(V(-1170.,S*566.,0.),S*QuarterTurn),{-130.,130.},718.,48.,85+K);
        Drape(RoofSide[K],FFace(V(-1430.,S*566.,0.),S*QuarterTurn),{-130.,130.},718.,48.,87+K);
        Lantern(RoofFront[K],V(-1180.,S*330.,SoffitTwo),8.,16.);
        Lantern(RoofRear[K],V(-1745.,S*330.,SoffitTwo),8.,16.);
    }
    Trim(RoofMid,Lot,{-1572.,-1556.},{-142.,142.},{SoffitTwo-4.,LevelTwo+1.6},Gilt);
    // The sun of the oculus falls on a mosaic in the shrine floor.
    auto& Mosaic=Kit.Art(ShrineAisle[0]);
    const V Pool=Kit.At(V(-1386.,0.,LevelOne+1.2));
    Mosaic.Lathe(Pool,0.,0.,112.,96.,Gilt,40,0.,FullTurn,Kit.Turn());
    Mosaic.Lathe(Pool,0.,0.,96.,58.,Lagoon,40,0.,FullTurn,Kit.Turn());
    Mosaic.Lathe(Pool,0.,0.,58.,48.,Gilt,40,0.,FullTurn,Kit.Turn());
    Mosaic.Lathe(Pool,0.,0.,48.,0.,Mint,40,0.,FullTurn,Kit.Turn());
}

// The great guardian looks down the approach. The crest over the roof holds its
// eyes, in two halves, and the shrine door below is its mouth.
void FKeeper::TempleFace()
{
    int Crest[2]={};
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        Crest[K]=Make(Part::Masonry,{RoofFront[K],ShrineFront[K]},300);
        Strata(Crest[K],Lot,{-1080.,-1040.},Flip(S,0.,300.),{LevelTwo,880.});
        Strata(Crest[K],Lot,{-1080.,-1040.},Flip(S,0.,210.),{880.,946.});
    }
    if(!Ornate)return;
    const FFace F(V(-1040.,0.,LevelOne),0.);
    const V Out=F.Out();
    // The lip rolls out over the door and keeps the arris that the jade drips from. The lowest
    // step of the nose stands on it and runs on up past the edge of the roof slab, so that
    // nothing parts it from the steps on the crest.
    Moulding(ShrineHead,F.Shift(0.,0.,DoorTall+4.),150.,3.,1.,{{-1.,30.},{17.,30.},{22.6,27.4},{25.4,21.6},{26.2,13.6},{25.6,4.4},{22.8,0.},{-1.,0.}},Apricot,Cream);
    Carve(ShrineHead,F,{-45.,45.},{DoorTall+33.6,359.6},35.,2.4,2.4,.97,Terra,Apricot);
    for(double Y:{-94.,-60.,-24.,24.,60.,94.})
        Drip(ShrineHead,F.At(14.,Y,DoorTall+5.),FMath::Abs(Y)>80.?64.:FMath::Abs(Y)>40.?42.:30.,FMath::Abs(Y)>80.?15.:11.);
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        const int Id=Crest[K],Cheek=ShrineFront[K];
        auto& Mesh=Kit.Art(Id);
        // The crest breaks down the middle, and the upper two steps of the nose with it.
        const int Side=K?1:-1;
        Carve(Id,F,{-35.,35.},{360.,408.},29.5,2.,2.4,.97,Terra,Apricot,Side);
        Carve(Id,F,{-24.,24.},{408.,462.},21.5,2.,2.2,.9,Terra,Cream,Side);
        Eye(Id,F,S*150.,440.,74.);
        Frond(Mesh,F.At(14.,S*36.,480.),F.At(18.,S*322.,560.),Out,40.,16.,MossDeep,Moss,.32);
        Frond(Mesh,F.At(18.,S*26.,500.),F.At(24.,S*262.,630.),Out,40.,16.,Moss,MossLit,.32);
        Frond(Mesh,F.At(22.,S*16.,520.),F.At(20.,S*160.,676.),Out,36.,16.,Jade,MossLit,.32);
        Frond(Mesh,F.At(24.,S*8.,530.),F.At(18.,S*52.,702.),Out,30.,14.,Petal,Blush,.32);
        Cap(Id,{-1080.,-1040.},Flip(S,210.,300.),880.,30.,91+K);
        Cap(Id,{-1080.,-1040.},Flip(S,0.,210.),946.,24.,93+K);
        // Seen from the roof, the back of the crest is a painted wall.
        Frieze(Id,FFace(V(-1080.,S*150.,LevelTwo),HalfTurn),{-140.,140.},106.);
        // Jowls, a tusk beside the door and a sun for each ear.
        // The jowls are at eye level beside the door and are fullest towards the mouth.
        Carve(Cheek,F,Flip(S,154.,262.),{44.,146.},14.,3.3,2.8,1.,Clay,Apricot,0,-.22*S);
        Carve(Cheek,F,Flip(S,168.,296.),{146.,238.},10.,3.,2.6,1.,Terra,Apricot,0,-.2*S);
        // The gems follow the swell of the upper one, and all of their collars are just let in.
        constexpr double Seats[]={11.4,12.3,11.1};
        for(int J=0;J<3;++J)Gem(Cheek,F.Shift(Seats[J]),S*232.,172.+22.*J,8.,.7,J%2?Gilt:Mint);
        // The tusk leans out a little and is shod with gold. The band leans with it.
        auto& Ivory=Kit.Art(Cheek);
        const V Socket=F.At(16.,S*170.,0.);
        const Q Tilt(V::ForwardVector,-.05*S);
        Spin(Ivory,Socket,Tilt,1.,14,
            {{17.6,1.,Shade(Apricot,.7)},{19.4,9.,Apricot},{18.8,34.,Cream},{16.2,76.,Cream},{11.6,112.,Cream},{5.6,139.,Cream},
             {0.,152.,Cream}});
        Spin(Ivory,Socket,Tilt,1.,18,
            {{18.6,14.4,Shade(Gilt,.64)},{20.9,15.8,Gilt},{21.5,18.,Shade(Gilt,1.14)},{20.8,20.2,Gilt},{18.3,21.6,Shade(Gilt,.64)}});
        Sun(Cheek,F,S*436.,208.,62.,100.,14);
        for(double Y:{402.,470.})Hang(Cheek,F.At(9.,S*Y,150.),118.,15.,int(Y)+K);
    }
    // This one clears the heels of the brows, which meet behind it.
    Sun(Crest[1],F.Shift(20.),0.,524.,40.,66.,12,18.);
}

// The grand stair is two flights side by side between stepped cheeks. Two more
// climb from the side terraces to the roof.
void FKeeper::Flights()
{
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        Flight(V(-40.,S*115.,0.),HalfTurn,580.,LevelOne,230.);
        const int Cheek=Make(Part::Masonry,{});
        for(int J=0;J<4;++J)
        {
            const FSpan X{-185.-145.*J,-40.-145.*J},Y=Flip(S,230.,275.);
            const double Top=130.+90.*J;
            Strata(Cheek,Lot,X,Y,{Rooted,Top});
            Cap(Cheek,X,Y,Top,30.,101+J+4*K);
        }
        const FFace Newel(V(-14.,S*252.5,0.),0.);
        Body(Cheek,Newel,{-26.,26.},{-26.,26.},{Rooted,150.});
        Layers(Cheek,Newel,{-26.,26.},{-26.,26.},{Rooted,150.},true,true);
        if(Ornate)
        {
            Trim(Cheek,Newel,{-31.,31.},{-31.,31.},{143.,152.},Gilt);
            Bud(Cheek,Newel.At(0.,0.,176.),1.);
            Eye(Cheek,Newel.Shift(26.),0.,92.,20.);
        }
        const int Climb=Flight(V(-1080.,S*670.,LevelOne),HalfTurn,580.,LevelTwo-LevelOne,210.);
        for(int Under:{SideDeck[K][0],SideDeck[K][1],ShrineSide[K][0]})Kit.RestOn(Climb,Under);
    }
}

// One wing of the court, with a furnished hall below and a patio on its roof.
// Every hall opens to the court, the yard and the woods.
void FKeeper::Wing(int K)
{
    constexpr FSpan Tall{Rooted,SoffitOne};
    constexpr double Joints[]={-620.,-140.,268.,800.},Seams[]={-620.,-265.,90.,445.,800.},Posts[]={-440.,90.,445.};
    const double S=K?1.:-1.,Look=S*QuarterTurn;
    for(int J=0;J<3;++J)
    {
        const FSpan X{Joints[J],Joints[J+1]};
        const FGap Gap=J==0?Doorway({-340.,-140.}):J==1?FGap{10.,150.,104.,214.}:FGap{560.,700.,104.,214.};
        WingInner[K][J]=Make(Part::Masonry,{});
        Wall(WingInner[K][J],X,Flip(S,760.,800.),Tall,{Gap});
        WingOuter[K][J]=Make(Part::Masonry,{});
        Wall(WingOuter[K][J],X,Flip(S,1420.,1460.),Tall,{Gap});
        WingPost[K][J]=Make(Part::Masonry,{});
        Pillar(WingPost[K][J],V(Posts[J],S*1110.,0.),28.,SoffitOne);
    }
    WingEnd[K]=Make(Part::Masonry,{});
    Wall(WingEnd[K],{760.,800.},Flip(S,800.,1420.),Tall,{Doorway(Flip(S,850.,1050.))});
    WingRear[K]=Make(Part::Masonry,{});
    Wall(WingRear[K],{-620.,-580.},Flip(S,1000.,1420.),Tall);

    const int (&Inner)[3]=WingInner[K],(&Outer)[3]=WingOuter[K],(&Post)[3]=WingPost[K];
    const FSpan Y=Flip(S,760.,1460.);
    Patio[K][0]=Slab({Seams[0],Seams[1]},Y,LevelOne,{Inner[0],Outer[0],WingRear[K],Post[0]});
    Patio[K][1]=Slab({Seams[1],Seams[2]},Y,LevelOne,{Inner[1],Outer[1],Post[1]});
    Patio[K][2]=Slab({Seams[2],Seams[3]},Y,LevelOne,{Inner[1],Inner[2],Outer[1],Outer[2],Post[1],Post[2]});
    Patio[K][3]=Slab({Seams[3],Seams[4]},Y,LevelOne,{Inner[2],Outer[2],WingEnd[K],Post[2]});
    const int (&Deck)[4]=Patio[K];

    // The bridge lands between X=500 and 760. The outer wall has one gap to leap
    // from, and the end wall is open where the rampart or the breach stair joins.
    auto Edge=[&](FSpan X,double Out,double Angle,std::initializer_list<double> Merlons,std::initializer_list<int> Under)
    {
        Parapet(FFace(V(X.Mid(),S*Out,LevelOne),Angle),X.Half(),Merlons,Under);
    };
    Edge({-620.,-265.},774.,-Look,{-60.,100.},{Deck[0]});
    Edge({-265.,90.},774.,-Look,{-100.,100.},{Deck[1]});
    Edge({90.,500.},774.,-Look,{-120.,20.,150.},{Deck[2],Deck[3]});
    Edge({-620.,-265.},1446.,Look,{-100.,80.},{Deck[0]});
    Edge({-265.,-70.},1446.,Look,{0.},{Deck[1]});
    Edge({90.,445.},1446.,Look,{-100.,90.},{Deck[2]});
    Edge({445.,800.},1446.,Look,{-90.,100.},{Deck[3]});
    Parapet(FFace(V(786.,S*990.,LevelOne),0.),230.,{-120.,60.},{Deck[3]});
    Parapet(FFace(V(-606.,S*1216.,LevelOne),HalfTurn),216.,{-100.,90.},{Deck[0]});
    if(!Ornate)return;

    // Along runs towards +X on a face that looks to -Y, and back on the other.
    auto Entry=[&](double Out,double Angle,const int (&Side)[3],bool Crest)
    {
        const bool Fore=Angle<0.;
        Portal(Fore?Side[0]:Side[1],Fore?Side[1]:Side[0],Side[0],FFace(V(-240.,S*Out,0.),Angle),100.,Crest);
    };
    Entry(760.,-Look,Inner,true);
    Entry(800.,Look,Inner,false);
    Entry(1460.,Look,Outer,true);
    Entry(1420.,-Look,Outer,false);
    Portal(WingEnd[K],WingEnd[K],WingEnd[K],FFace(V(800.,S*950.,0.),0.),100.,true);
    Portal(WingEnd[K],WingEnd[K],WingEnd[K],FFace(V(760.,S*950.,0.),HalfTurn),100.,false);
    for(int Side:{0,1})
    {
        const int (&Skin)[3]=Side?Outer:Inner;
        const double Out=Side?1460.:760.,Angle=Side?Look:-Look;
        Window(Skin[1],FFace(V(80.,S*Out,0.),Angle),70.,104.,214.);
        Window(Skin[2],FFace(V(630.,S*Out,0.),Angle),70.,104.,214.);
        Frieze(Skin[0],FFace(V(-500.,S*Out,0.),Angle),{-90.,90.},277.);
        Frieze(Skin[1],FFace(V(100.,S*Out,0.),Angle),{-150.,150.},277.);
        Frieze(Skin[2],FFace(V(534.,S*Out,0.),Angle),{-230.,230.},277.);
        // Blossom hangs from a gilded sun beside the door.
        const FFace Shrine(V(-484.,S*Out,0.),Angle);
        Sun(Skin[0],Shrine,0.,176.,50.,82.,12);
        for(double At:{-26.,26.})Hang(Skin[0],Shrine.At(8.,At,132.),104.,14.,int(Out)+int(At)+K);
        for(int J=0;J<4;++J)
        {
            const FFace Lip(V((Seams[J]+Seams[J+1])*.5,S*(Side?1466.:754.),0.),Angle);
            Drape(Deck[J],Lip,{-177.,177.},358.,56.,111+J+4*Side+8*K);
            // The bridge meets the last length of the inner wall. Hang beside it.
            const double Knot=J==3 && !Side?-150.*S:J%2?120.:-120.;
            Hang(Deck[J],Lip.At(6.,Knot,350.),92.+26.*(J%3),16.,121+J+4*Side+8*K);
        }
    }
    Drape(Deck[3],FFace(V(806.,S*1000.,0.),0.),{-238.,220.},358.,52.,131+K);
    Drape(Deck[0],FFace(V(-626.,S*1230.,0.),HalfTurn),{-228.,228.},358.,52.,133+K);
    for(int J=0;J<4;++J)for(double Share:{.27,.73})
    {
        const double X=FMath::Lerp(Seams[J],Seams[J+1],Share);
        Tint(Deck[J],Lot,{X-9.,X+9.},Flip(S,800.,1420.),{SoffitOne-15.,SoffitOne+1.},Umber,Apricot);
    }
    Lantern(Deck[1],V(-150.,S*1250.,SoffitOne),8.,17.);
    Lantern(Deck[1],V(-30.,S*940.,SoffitOne),4.,14.);
    Lantern(Deck[2],V(270.,S*1250.,SoffitOne),8.,17.);
    Lantern(Deck[3],V(610.,S*1110.,SoffitOne),6.,16.);
}

// A stone bridge joins the patios, high over the court. The main way in runs
// between its two piers, and an arbor of blossom marks the middle.
void FKeeper::Bridge()
{
    for(int K:{0,1})
    {
        Pier[K]=Make(Part::Masonry,{},340);
        Strata(Pier[K],Lot,{530.,730.},Flip(K?1.:-1.,255.,335.),{Rooted,SoffitOne});
    }
    BridgeMid=Slab({500.,760.},{-300.,300.},LevelOne,{Pier[0],Pier[1]});
    Vault(BridgeMid,FFace(V(630.,0.,0.),0.),{-128.,128.},255.,234.,11);
    for(int K:{0,1})
    {
        BridgeSide[K]=Slab({500.,760.},Flip(K?1.:-1.,300.,760.),LevelOne,{Pier[K],WingInner[K][2],Patio[K][3]});
        Vault(BridgeSide[K],FFace(V(630.,K?547.5:-547.5,0.),0.),{-128.,128.},212.5,232.,9);
    }
    for(double End:{-1.,1.})
    {
        const double X=630.+116.*End,Angle=End>0.?0.:HalfTurn;
        Parapet(FFace(V(X,0.,LevelOne),Angle),300.,{-220.,0.,220.},{BridgeMid});
        for(int K:{0,1})Parapet(FFace(V(X,K?530.:-530.,LevelOne),Angle),230.,{-90.,90.},{BridgeSide[K]});
    }
    const int Arbor=Make(Part::Timber,{BridgeMid});
    for(double Y:{-105.,105.})
    {
        for(double X:{514.,746.})Body(Arbor,FFace(V(X,Y,LevelOne),0.),{-11.,11.},{-11.,11.},{0.,272.});
        Body(Arbor,FFace(V(630.,Y,LevelOne),0.),{-134.,134.},{-9.,9.},{272.,292.});
    }
    if(!Ornate)return;

    auto& Bower=Kit.Art(Arbor);
    for(double Y:{-105.,105.})
    {
        for(double X:{514.,746.})
        {
            const FFace Post(V(X,Y,LevelOne),0.);
            Tint(Arbor,Post,{-11.,11.},{-11.,11.},{0.,272.},Bark,Umber);
            Trim(Arbor,Post,{-15.,15.},{-15.,15.},{92.,102.},Gilt);
            Trim(Arbor,Post,{-14.,14.},{-14.,14.},{244.,254.},Gilt);
            // The vine comes up through the moss of the parapet, winds once round the post and
            // ends in the lintel.
            const V Core(X,Y,0.);
            Creeper(Arbor,{V(X+6.,Y+9.,426.),V(X-2.,Y+15.5,458.),V(X-14.,Y+2.,492.),V(X-2.,Y-14.5,526.),V(X+14.,Y-2.,560.),V(X+2.,Y+15.,598.),V(X-14.,Y+3.,635.)},
                    V::UpVector,4.,17.,2,0,&Core);
        }
        Tint(Arbor,FFace(V(630.,Y,LevelOne),0.),{-134.,134.},{-9.,9.},{272.,292.},Umber,Apricot);
    }
    for(int J=0;J<5;++J)
    {
        const double Y=-120.+60.*J;
        Tint(Arbor,FFace(V(630.,Y,LevelOne),0.),{-126.,126.},{-5.,5.},{292.,302.},Bark,Umber);
        for(double S:{-1.,1.})
            Frond(Bower,V(630.,Y+S*8.,664.),V(630.+S*172.,Y+S*26.,642.),V::UpVector,34.,30.,J%2?MossDeep:Moss,J%2?MossLit:Mint);
    }
    for(int J=0;J<8;++J)
    {
        // Each lies on the rib of a leaf, a third of the way along, where the arch is highest. The
        // two sides take turns.
        const int Row=J/2+J%2;
        const double S=J%2?1.:-1.;
        Blossom(Bower,V(630.+S*60.4,60.*Row-120.+S*14.3,685.5),(Compass(J*1.7)*.2+Lift(1.)).GetSafeNormal(),24.,J%3==0?Blush:J%3==1?Petal:Lilac,J);
    }
    for(double Y:{-116.,-40.,42.,118.})for(double S:{-1.,1.})
        Hang(Arbor,V(630.+S*125.,Y,664.),58.+.2*FMath::Abs(Y),12.,int(Y)+int(S)*7);

    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        Trim(Pier[K],Lot,{521.,739.},Flip(S,246.,344.),{Rooted,20.},Plum);
        Tint(Pier[K],Lot,{520.,740.},Flip(S,245.,345.),{206.,228.},Apricot,Cream);
        for(double End:{-1.,1.})
        {
            const FFace Skin(V(630.+100.*End,S*295.,0.),End>0.?0.:HalfTurn);
            Eye(Pier[K],Skin,0.,154.,31.);
            Drip(Pier[K],Skin.At(8.,0.,112.),58.,11.,true);
        }
        for(double End:{-1.,1.})
        {
            const FFace Lip(V(630.+136.*End,S*530.,0.),End>0.?0.:HalfTurn);
            Drape(BridgeSide[K],Lip,{-228.,228.},358.,56.,141+K+int(End));
            for(double Y:{-150.,20.,140.})Hang(BridgeSide[K],Lip.At(4.,Y,350.),96.+.3*FMath::Abs(Y),16.,151+int(Y)+K+int(End));
        }
    }
    for(double End:{-1.,1.})
    {
        const FFace Lip(V(630.+136.*End,0.,0.),End>0.?0.:HalfTurn);
        Drape(BridgeMid,Lip,{-298.,298.},358.,58.,145+int(End));
        for(double Y:{-238.,-168.,168.,238.})Hang(BridgeMid,Lip.At(4.,Y,350.),70.+.16*FMath::Abs(Y),15.,161+int(Y)+int(End));
    }
}

// A closed carving, including the view from the deck. Starting on the gilded
// quill, the section crosses a hollow, the bulging vane and the folded hem,
// then runs round the back. The second half returns by the other edge.
void FKeeper::Pinion(FMesh& Mesh,const FFace& F,const FQuill& Feather)
{
    if(!Ornate)return;
    const V Axis=Feather.Tip-Feather.Root,Across=(Axis^V::ForwardVector).GetSafeNormal();
    const bool Tall=Axis.SizeSquared()>FMath::Square(181.);
    struct FBarb{double Side,Rise;};
    static constexpr FBarb Primary[]={
        {0.,.286},{.043,.265},{.071,.198},{.096,.139},{.19,.177},{.41,.18},{.64,.15},
        {.81,.103},{.89,.051},{.927,.047},{.965,.067},{.995,.038},{1.,-.013},
        {.961,-.064},{.8,-.096},{.43,-.14},{.12,-.114},{0.,-.18}};
    static constexpr FBarb Covert[]={
        {0.,.306},{.071,.248},{.117,.15},{.3,.187},{.58,.163},{.84,.078},
        {.918,.052},{.964,.072},{1.,-.018},{.94,-.094},{.5,-.141},{0.,-.172}};
    const FBarb* Edge=Tall?Primary:Covert;
    const int Half=int(Tall?UE_ARRAY_COUNT(Primary):UE_ARRAY_COUNT(Covert))-1;
    const int Rows=Tall?32:Axis.SizeSquared()>FMath::Square(68.)?17:11;
    const int Hand=Axis.Y>0.?1:-1;
    const Stain Root=Dyed(Shade(Feather.Low,.58),Plum,.2),Brass=Dyed(Shade(Gilt,.59),Clay,.22);
    const Stain LeafGold=Dyed(Gilt,Cream,.46);
    // Rows curve towards the point, following the barbs. Each fourth row
    // makes a narrow furrow, with two deeper cuts that reach the outline.
    auto Place=[&](double U,double Side,double Rise)
    {
        const double Arch=4.*U*(1.-U);
        return Feather.Root+Axis*U+Across*(Side+Feather.Bend*Arch*(1.32-.64*U))+
            V(Rise+Feather.Bow*Arch*(1.38-.76*U)+.063*Hand*Side*Arch,0.,0.);
    };
    auto Width=[&](double U)
    {
        return Feather.Wide*pow(FMath::Max(0.,sin(HalfTurn*U)),.78)*(.88+.24*U);
    };
    Mould(Mesh,Rows,2*Half,true,[&](int J,int K)
    {
        if(J==0)return F.At(Feather.Root.X,Feather.Root.Y,Feather.Root.Z);
        if(J==Rows)return F.At(Feather.Tip.X,Feather.Tip.Y,Feather.Tip.Z);
        const int I=FMath::Min(K,2*Half-K);
        const FBarb& Here=Edge[I];
        const double W=Here.Side,T=double(J)/Rows;
        const double U=T+sin(HalfTurn*T)*(.089*W-.032*cos(HalfTurn*T));
        const double Broad=Width(U),S=K<Half?1.:-1.;
        const bool Notched=Tall && (S*Hand>0.?J==12 || J==21:J==16 || J==25);
        const double Side=S*Broad*W*(Notched?1.-.122*FMath::Square(W*W):1.);
        const double Raise=I<(Tall?10:7)?(J%4==0?-.024:.01)*sin(HalfTurn*W):0.;
        const V P=Place(U,Side,Broad*(Here.Rise+Raise));
        return F.At(P.X,P.Y,P.Z);
    },[&](int J,int K)
    {
        const int I=FMath::Min(K,2*Half-K);
        const double T=double(J)/Rows,W=Edge[I].Side;
        const bool Back=I>(Tall?13:9),Hem=I>=(Tall?9:6) && !Back;
        if(J==Rows)return LeafGold;
        if(J==0)return Root;
        if(I<=1 || Hem)
        {
            const double Glint=I==0 || I==(Tall?10:7)?.82:I==1 || I==(Tall?11:8)?.56:.04;
            return Blend(Brass,LeafGold,Glint*(.76+.24*T)+.08*sin(11.*T+I));
        }
        const double Light=FMath::SmoothStep(.04,.98,T);
        const Stain Enamel=Blend(Feather.Low,Feather.High,.04+.82*Light+.13*W);
        const double Sky=(K<Half?1.:-1.)*W*Across.Z;
        const double Barb=J%4==0?-.14:J%4==1?.065:0.;
        const double Groove=I==(Tall?3:2) || I==(Tall?8:5)?.63:1.;
        const Stain Body=Shade(Enamel,(Back?.64+.18*W:Groove*(.98+Barb+.1*Sky))*(.91+.09*cos(18.*T+2.*W)));
        return Blend(Root,Body,FMath::SmoothStep(.025,.44,T));
    });

    if(!Feather.Spotted)return;
    // Peacock eye in cloisonné. Its low skirt disappears into the vane,
    // the gold lip clears the rib and a little counter-coloured stone rises
    // out of the pool. The outline narrows towards the stalk.
    const Stain Iris=Feather.High.Color.R>.55f?Mint:Petal;
    const Stain Ink=Shade(Lagoon,.46);
    const FRing Mark[]={{1.,.058,Ink},{.98,.301,Lagoon},{.928,.323,Brass},{.874,.35,Gilt},
        {.804,.357,LeafGold},{.738,.319,Brass},{.708,.282,Ink},{.56,.281,Lagoon},
        {.47,.313,Ink},{.422,.361,Shade(Iris,.66)},{.35,.395,Iris},{.2,.418,Dyed(Iris,Cream,.2)},
        {0.,.426,Dyed(Iris,Cream,.56)}};
    Mould(Mesh,int(UE_ARRAY_COUNT(Mark))-1,32,true,[&](int J,int K)
    {
        const FRing& Ring=Mark[J];
        const double A=FullTurn*K/32.,H=sin(A)*Ring.R,U=.696+.137*H;
        const double Side=Feather.Wide*.46*cos(A)*Ring.R*(1.+.34*H);
        const V P=Place(U,Side,Feather.Wide*Ring.Z);
        return F.At(P.X,P.Y,P.Z);
    },[&](int J,int K)
    {
        return Shade(Mark[J].Tone,1.+Mark[J].R*(.09*sin(FullTurn*K/32.)+.06*cos(FullTurn*K/16.)));
    });
}

// A sun clasp, also struck into the reverse of the crown. The outer
// setting reaches back through the feathers into its own masonry panel.
void FKeeper::Sunstone(int Id,const FFace& F,double Radius,double Proud,const Stain& Heart)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const Q Pose=F.Turn*Upright;
    const V Seat=F.At(Proud,0.,0.);
    const double Floor=-(Proud+1.)/Radius;
    const int Rim=FMath::Max(40,Rounds(Radius)+12);
    const Stain Bronze=Dyed(Shade(Gilt,.5),Clay,.26),Light=Dyed(Gilt,Cream,.57),Dark=Shade(Lagoon,.56);
    Polish(Mesh,Seat,Pose,Radius,Rim,
        {{.72,Floor,Dark},{.79,Floor*.52,Lagoon},{.935,Floor*.21,Bronze},{.987,.016,Gilt},
         {1.,.075,Bronze},{.997,.101,Gilt},{.962,.14,Light},{.925,.144,Gilt},{.876,.122,Gilt},{.837,.046,Bronze}});
    // The lobes share the valleys between them. The bright edge of the
    // flower folds down under the lip. Its high points form twelve rays.
    constexpr int Steps=96;
    struct FFlute{double R,Out,Rise,Wave;Stain Tone;};
    const FFlute PetalCup[]={
        {.879,.075,0.,0.,Dark},{.806,.092,.022,.019,Lagoon},{.682,.115,.09,.035,Dark},
        {.648,.16,.09,.036,Gilt},{.6,.16,.083,.034,Light},{.574,.124,.076,.029,Lagoon},
        {.46,.1,.042,.009,Jade},{.383,.106,0.,0.,Dark}};
    Mould(Mesh,int(UE_ARRAY_COUNT(PetalCup))-1,Steps,true,[&](int J,int K)
    {
        const FFlute& Lip=PetalCup[J];
        const double A=FullTurn*K/Steps,Lobe=cos(12.*A);
        return Seat+Pose.RotateVector((Compass(A)*(Lip.R+Lip.Rise*Lobe)+Lift(Lip.Out+Lip.Wave*Lobe))*Radius);
    },[&](int J,int K){return Shade(PetalCup[J].Tone,.96+.14*cos(12.*FullTurn*K/Steps));});
    Polish(Mesh,Seat,Pose,Radius,Rim-12,
        {{.438,.08,Bronze},{.43,.16,Gilt},{.402,.199,Light},{.37,.21,Gilt},{.338,.178,Bronze},
         {.338,.178,Shade(Heart,.74)},{.319,.228,Heart},{.27,.274,Heart},{.214,.305,Dyed(Heart,Cream,.12)},
         {.142,.33,Dyed(Heart,Cream,.3)},{.073,.341,Dyed(Heart,Cream,.42)},{0.,.344,Dyed(Heart,Cream,.47)}});
}

// The birds face each other across the gate. Their tails have two ranks,
// so the undersides can curl past the tall blades without showing through.
void FKeeper::Sunbird(int Id,const FFace& F,double Hand)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const Stain Peacock(0x07536a,.36f,.21f),Sea(0x13bdba,.29f,.16f),Sky(0x9cf3e3,.32f,.13f,.08f);
    const Stain Hibiscus(0x9e2d61,.44f,.11f),Coral(0xff776e,.39f,.13f),Ivory(0xffeac1,.41f,.08f);
    const Stain Soot(0x24172e,.24f,.25f),Copper(0xbc5540,.38f,.46f),Light=Dyed(Gilt,Cream,.58);
    const Stain Ocean=Shade(Peacock,.62),Vermilion=Blend(Hibiscus,Coral,.28);
    Moulding(Id,F,71.,1.,1.,{{-1.,50.},{29.,50.},{35.,47.},{38.,41.},{38.,26.},{35.,20.},{29.,18.},{-1.,18.}},Lagoon,Jade);
    struct FPrimary{double Seat,Heel,Reach,Top,Width,Sweep;Stain Low,High;};
    const FPrimary Fan[]={
        {0.,44.,0.,356.,43.,0.,Hibiscus,Coral},
        {17.,41.,94.,321.,37.,7.,Peacock,Sky},
        {31.,36.,170.,264.,39.,5.,Lagoon,Mint},
        {42.,31.,190.,182.,30.,-5.,Vermilion,Blush},
        {48.,26.,211.,106.,31.,3.,Peacock,Sea}};
    for(int J=-4;J<=4;++J)
    {
        const bool Front=J%2==0;
        const double S=J<0?-1.:1.;
        const FPrimary& Blade=Fan[FMath::Abs(J)];
        const V Heel(Front?32.:12.,S*Blade.Seat,Blade.Heel);
        const V Point(Front?37.:14.,J?S*Blade.Reach:-Hand*5.,Blade.Top);
        Pinion(Mesh,F,{Heel,Point,Blade.Width,Front?10.:7.,J?S*Blade.Sweep:Hand*4.,Blade.Low,Blade.High,Front});
    }

    // The chest rises into a narrow throat and then the round crown. Offset
    // the rings, including the last pole, to turn the head in profile.
    struct FNeck{double Z,Out,Along,Wide,Deep;Stain Tone;};
    const FNeck Shape[]={
        {30.,56.,0.,0.,0.,Ocean},{36.,55.,0.,25.,12.,Peacock},{47.,55.,0.,41.,17.,Peacock},
        {61.,56.,0.,49.,20.,Sea},{73.,57.,-1.,47.,20.,Jade},{84.,59.,-4.,40.,20.,Peacock},
        {95.,61.,-7.,31.,20.,Peacock},{103.,63.,-7.,26.,19.,Jade},{111.,65.,-4.,23.,18.,Sea},
        {117.,66.,0.,23.,18.,Sky},{122.,66.,5.,25.,19.,Ivory},{128.,66.,9.,28.,20.,Sea},
        {135.,66.,11.,30.,21.,Peacock},{141.,66.,11.,30.,21.,Ocean},{147.,66.,10.,28.5,20.,Peacock},
        {153.,66.,9.,25.,18.,Jade},{158.,66.,8.,20.,15.,Sea},{162.,66.,7.,13.,10.,Sea},
        {164.,66.,7.,7.,5.,Sky},{164.8,66.,7.,0.,0.,Sky}};
    constexpr int Sides=36;
    Mould(Mesh,int(UE_ARRAY_COUNT(Shape))-1,Sides,true,[&](int J,int K)
    {
        const FNeck& Cut=Shape[J];
        const double A=FullTurn*K/Sides;
        return F.At(Cut.Out+Cut.Deep*cos(A),Hand*Cut.Along+Cut.Wide*sin(A),Cut.Z);
    },[&](int J,int K)
    {
        const FNeck& Cut=Shape[J];
        const double A=FullTurn*K/Sides,Chin=Hand*sin(A),LightSide=.5+.5*cos(A);
        const double Throat=FMath::SmoothStep(.08,.61,Chin)*FMath::SmoothStep(82.,108.,Cut.Z)*(1.-FMath::SmoothStep(121.,135.,Cut.Z));
        return Shade(Blend(Cut.Tone,Ivory,Throat),.57+.49*LightSide);
    });

    // A gently hooked bill. One course of dark lacquer follows the join of
    // the mandibles right round the point on both sides.
    constexpr int BillRows=18,BillCols=20;
    Mould(Mesh,BillRows,BillCols,true,[&](int J,int K)
    {
        const double U=double(J)/BillRows,A=FullTurn*K/BillCols;
        const double Girth=10.8*pow(1.-U,.8);
        return F.At(68.+4.*U+cos(A)*Girth,Hand*(27.+59.*U+6.*sin(HalfTurn*U)),
                    136.+3.*sin(HalfTurn*U)-26.*U*U-Hand*Girth*sin(A));
    },[&](int J,int K)
    {
        const double H=-Hand*sin(FullTurn*K/BillCols),U=double(J)/BillRows;
        const Stain Lip=FMath::Abs(H)<.01?Soot:H>0.?Blend(Gilt,Light,H):Blend(Copper,Gilt,-H);
        return Blend(Lip,Soot,FMath::SmoothStep(.78,1.,U));
    });

    // A swept crest, one stroked cheek, and the eye set into the cheek.
    auto P=[&](double X,double Y,double Z){return V(X,Hand*Y,Z);};
    Pinion(Mesh,F,{P(64.,5.,152.),P(60.,-41.,194.),9.,3.,3.*Hand,Peacock,Sky});
    Pinion(Mesh,F,{P(70.,0.,151.),P(67.,-64.,176.),10.,4.,6.*Hand,Hibiscus,Coral});
    Pinion(Mesh,F,{P(74.,-5.,146.),P(74.,-55.,155.),8.,4.,5.*Hand,Peacock,Sea});
    Pinion(Mesh,F,{P(82.,14.,139.),P(75.,-34.,143.),6.,3.,-4.*Hand,Copper,Light});
    const FFace Socket=F.Shift(85.7,Hand*17.,141.,Hand*.15);
    const Q Look=Socket.Turn*Upright;
    Polish(Mesh,Socket.Foot,Look,9.4,28,
        {{1.,-.65,Ocean},{.97,.1,Copper},{.9,.204,Gilt},{.777,.23,Light},{.686,.172,Copper},
         {.686,.172,Soot},{.634,.296,Soot},{.498,.411,Soot},{.29,.49,Ocean},{0.,.53,Soot}});
    Polish(Mesh,Socket.At(4.,-Hand*2.,2.4),Look,1.53,12,{{1.,-.6,Ivory},{.92,.18,Ivory},{.6,.54,Ivory},{0.,.68,Ivory}});

    // Three short coverts on each wing. The sun is the pin that gathers
    // them all, right down to the long tail feathers behind the breast.
    for(double S:{-1.,1.})
    {
        Pinion(Mesh,F,{V(61.,S*24.,71.),V(63.,S*153.,94.),16.,4.,S*8.,Peacock,Sky});
        Pinion(Mesh,F,{V(69.,S*24.,61.),V(69.,S*136.,64.),15.,4.,S*6.,Lagoon,Sea});
        Pinion(Mesh,F,{V(78.,S*21.,52.),V(76.,S*104.,33.),12.,3.,S*6.,Hibiscus,Coral});
    }
    Sunstone(Id,F.Shift(0.,0.,63.),42.,78.,Amber);
}

// A quieter image for the walk behind the birds: the same clasp struck
// in green, short pinions laid almost flat against the stepped stone, and
// one drop of rain above the sill. Keep all of it inside the existing cover.
void FKeeper::Mantle(int Id,const FFace& F)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const Stain Blue(0x166878,.43f,.15f),Rose(0xbe3a62,.52f),Pale(0xffd292,.39f,.14f);
    Moulding(Id,F,168.,.8,1.,{{-1.,32.},{5.,32.},{7.,31.},{8.4,28.},{8.8,24.},{8.,20.},{5.,18.},{-1.,18.}},Clay,Cream);
    Pinion(Mesh,F,{V(3.,0.,181.),V(4.,0.,270.),17.,3.,0.,Blue,Mint});
    for(double S:{-1.,1.})
    {
        Pinion(Mesh,F,{V(2.,S*19.,179.),V(3.,S*57.,243.),11.,3.,S*4.,Rose,Blush});
        Pinion(Mesh,F,{V(2.,S*40.,162.),V(3.,S*111.,187.),12.,2.,S*7.,Blue,Mint});
        Pinion(Mesh,F,{V(2.,S*41.,146.),V(3.,S*118.,147.),13.,2.,S*6.,Lagoon,Jade});
        Pinion(Mesh,F,{V(2.,S*30.,122.),V(3.,S*108.,91.),12.,3.,S*5.,Rose,Pale});
        Pinion(Mesh,F,{V(-.8,S*28.,52.),V(-.8,S*141.,69.),12.,1.8,S*7.,Blue,Jade});
    }
    Sunstone(Id,F.Shift(0.,0.,150.),60.,6.,Mint);
    Spin(Mesh,F.At(4.,0.,78.),Q::Identity,1.,28,
        {{0.,-39.,Mint},{1.9,-38.2,Mint},{3.2,-36.4,Mint},{5.,-31.6,Mint},{7.2,-24.8,Blend(Mint,Jade,.33)},
         {9.8,-15.6,Blend(Mint,Jade,.65)},{11.6,-7.,Jade},{12.,-2.,Jade},{11.6,2.4,Jade},
         {9.8,5.8,Blend(Mint,Jade,.68)},{7.,8.3,Blend(Mint,Jade,.5)},{3.7,9.6,Mint},{0.,10.,Mint}});
}

// Individually dressed stones on the walls of the gatehouse. The corners
// are worn on a radius, while the long faces are almost flat. Alternate
// the lengths and the joints by course. Opposite faces share the cuts.
void FKeeper::Ashlar(int Id,const FFace& F,double Half,FSpan Z,const Stain& Tone)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const double Key=F.Foot.Z+Z.Mid()+.37*Half;
    const int Count=FMath::Max(1,FMath::RoundToInt32(2.*Half/(Z.Half()>18.?106.:144.)));
    const double Sign=F.Along().X+F.Along().Y>0.?1.:-1.;
    auto Joint=[&](int Index)
    {
        if(Index==0)return -Half;
        if(Index==Count)return Half;
        const double Move=.18*sin(Key)+.063*sin(Key+2.3*(Sign>0.?Index:Count-Index));
        return (2.*(Index+Sign*Move)/Count-1.)*Half;
    };
    auto Line=[](double Lo,double Hi,int I)
    {
        const double Offset=I==0 || I==6?.24:I==1 || I==5?1.04:2.64;
        return I<3?Lo+Offset:I>3?Hi-Offset:.5*(Lo+Hi);
    };
    for(int N=0;N<Count;++N)
    {
        const double Left=Joint(N),Right=Joint(N+1),Seed=Key+.41*Sign*(Left+Right)+.037*(F.Foot.X+F.Foot.Y);
        const Stain ClayBed=Dyed(Shade(Tone,.956+.066*sin(Seed)),sin(3.*Seed)>0.?Terra:Cream,.037);
        auto Edge=[](int I){return FMath::Min(I,6-I);};
        Mould(Mesh,6,6,false,[&](int J,int K)
        {
            const int Step=FMath::Min(Edge(J),Edge(K));
            const double Out=Step==0?-2.05:Step==1?-.42:Step==2?-.12:.08;
            const double Chip=Edge(J)<2 && Edge(K)<2?.45+.14*sin(Seed+J+K):0.;
            return F.At(Out,Line(Left,Right,K)+(K<3?Chip:-Chip),Line(Z.Lo,Z.Hi,J)+(J<3?Chip:-Chip));
        },[&](int J,int K)
        {
            const int Step=FMath::Min(Edge(J),Edge(K));
            const double Up=(Line(Z.Lo,Z.Hi,J)-Z.Lo)/(Z.Hi-Z.Lo);
            const double Wash=.82+.24*Up+.03*sin(Seed+1.48*J+.86*K);
            return Shade(ClayBed,Wash*(Step==0?.66:Step==1?1.08:1.));
        });
    }
}

// Follow the intrados drawn by Vault. The bronze filets are let into the
// nine voussoirs. Their ends are buried under the towers. The projecting
// keystone interrupts both bands and carries the smaller sun.
void FKeeper::GateArch(const FFace& F)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(GateSpan);
    constexpr double Rise=62.,Half=170.,Crown=300.,Radius=(Half*Half+Rise*Rise)/(2.*Rise);
    const double Sweep=asin(Half/Radius);
    const Stain Bronze=Dyed(Shade(Gilt,.55),Clay,.3),Bright=Dyed(Gilt,Cream,.41);
    struct FLip{double High,Out;Stain Tone;};
    const FLip Edge[]={{30.,-1.6,Bronze},{30.,1.5,Gilt},{29.,2.6,Bright},{26.5,2.9,Gilt},
        {25.4,2.2,Bronze},{24.5,1.6,Lagoon},{20.5,2.3,Jade},{17.,2.6,Mint},
        {13.5,2.3,Jade},{9.5,1.6,Lagoon},{8.6,2.2,Bronze},{7.5,2.9,Gilt},
        {5.,2.6,Bright},{4.,1.5,Gilt},{4.,-1.6,Bronze}};
    constexpr int Cuts=64;
    Mould(Mesh,Cuts,int(UE_ARRAY_COUNT(Edge))-1,false,[&](int J,int K)
    {
        const double A=Sweep*(2.*J/Cuts-1.),R=Radius+Edge[K].High;
        // Sink both ends as a whole. Flattening this profile at a jamb
        // put both vertices of each turned lip at the identical point.
        const double Bury=(J==0 || J==Cuts)?5.1:0.;
        return F.At(Edge[K].Out-Bury,R*sin(A),Crown-Radius+R*cos(A));
    },[&](int J,int K){return Shade(Edge[K].Tone,.94+.06*cos(.87*J+.35*K));});
    Sunstone(GateSpan,F.Shift(7.,0.,317.),16.,1.8,Amber);
}

// A shallow carved canopy over the passage. The plane of the carving faces
// straight down. Its clasp receives the original cord at the middle.
void FKeeper::GateCeiling()
{
    if(!Ornate)return;
    FFace Soffit(V(1670.,0.,SoffitOne),0.);
    Soffit.Turn=Q(V::RightVector,QuarterTurn);
    auto& Mesh=Kit.Art(GateSpan);
    for(double End:{-1.,1.})
    {
        const FFace Crossbeam=Soffit.Shift(0.,0.,End*122.);
        Moulding(GateSpan,Crossbeam,169.,.75,1.,{{-1.,10.},{5.,10.},{8.,8.},{9.,4.},{9.,-4.},{8.,-8.},{5.,-10.},{-1.,-10.}},Clay,Apricot);
        for(double S:{-1.,1.})
        {
            Pinion(Mesh,Soffit,{V(-.8,S*19.,End*15.),V(-.8,S*135.,End*98.),21.,3.,End*S*10.,Lagoon,Jade});
            Pinion(Mesh,Soffit,{V(-.8,S*14.,End*13.),V(-.8,S*47.,End*92.),12.,2.,-End*S*5.,Clay,Apricot});
        }
    }
    const Stain Bronze=Shade(Gilt,.55);
    Polish(Mesh,Soffit.Foot,Soffit.Turn*Upright,1.,48,
        {{34.,-1.,Bronze},{34.,1.5,Gilt},{32.,3.,Gilt},{29.,3.2,Bronze},
         {28.,2.4,Lagoon},{20.,2.,Jade},{13.,3.6,Lagoon},{11.,4.2,Bronze},
         {9.,5.,Gilt},{6.,5.5,Gilt},{4.,4.8,Bronze},{0.,4.6,Bronze}});
}

// Two towers flank the gate, each the face of a guardian. Its feather crown rises
// over the fighting deck in three steps and gives cover at three heights.
void FKeeper::Gate()
{
    constexpr FSpan Tall{Rooted,SoffitOne};
    int Outer[2]={},Back[2]={},Crown[2]={};
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        GateFront[K]=Make(Part::Masonry,{},360);
        Wall(GateFront[K],{1850.,1890.},Flip(S,170.,720.),Tall,{},true);
        GateInner[K]=Make(Part::Masonry,{});
        Wall(GateInner[K],{1450.,1850.},Flip(S,170.,210.),Tall,{{1600.,1730.,104.,214.}},true);
        Outer[K]=Make(Part::Masonry,{});
        Wall(Outer[K],{1450.,1850.},Flip(S,680.,720.),Tall,{},true);
        Back[K]=Make(Part::Masonry,{});
        Wall(Back[K],{1450.,1490.},Flip(S,210.,680.),Tall,{Doorway(Flip(S,350.,550.))},true);
        GateDeck[K]=Slab({1450.,1890.},Flip(S,170.,720.),LevelOne,{GateFront[K],GateInner[K],Outer[K],Back[K]});
        Crown[K]=Make(Part::Masonry,{GateDeck[K],GateFront[K]},300);
        const FFace Brow(V(1870.,S*445.,LevelOne),0.);
        Strata(Crown[K],Brow,{-20.,20.},{-180.,180.},{0.,110.},true);
        Strata(Crown[K],Brow,{-20.,20.},{-130.,130.},{110.,210.},true);
        Strata(Crown[K],Brow,{-20.,20.},{-76.,76.},{210.,300.},true);
        for(double Y:{217.5,672.5})Parapet(FFace(V(1876.,S*Y,LevelOne),0.),47.5,{},{GateDeck[K]});
        Parapet(FFace(V(1464.,S*445.,LevelOne),HalfTurn),275.,{-170.,20.},{GateDeck[K]});
    }
    // The span is arched on both sides, under a sun that looks down the road.
    GateSpan=Slab({1480.,1860.},{-170.,170.},LevelOne,{GateInner[0],GateInner[1]});
    // Everyone walks in under these two, so their stones are worn.
    Vault(GateSpan,FFace(V(1846.,0.,0.),0.),{-16.,20.},170.,238.,9,1.8);
    Vault(GateSpan,FFace(V(1494.,0.,0.),HalfTurn),{-16.,20.},170.,238.,9,1.8);
    const int Rail=Parapet(FFace(V(1846.,0.,LevelOne),0.),170.,{-112.,112.},{GateSpan});
    Parapet(FFace(V(1494.,0.,LevelOne),HalfTurn),170.,{0.},{GateSpan});
    // The +Y side opens onto the rampart. The other is open above the broken
    // wall, where the last leap lands.
    Parapet(FFace(V(1776.,706.,LevelOne),QuarterTurn),86.,{0.},{GateDeck[1]});
    Parapet(FFace(V(1731.,-706.,LevelOne),-QuarterTurn),131.,{60.},{GateDeck[0]});
    if(!Ornate)return;

    for(int K:{0,1})
    {
        const double S=K?1.:-1.,Look=S*QuarterTurn;
        Guardian(GateFront[K],FFace(V(1890.,S*445.,0.),0.),1.,true);
        const FFace Brow(V(1890.,S*445.,LevelOne),0.);
        Sunbird(Crown[K],Brow,-S);
        // The ledge under the crown is rolled like the lips below it. Its gems are let in a little,
        // as the stone falls away above and below them.
        Moulding(Crown[K],Brow,150.,0.,1.,{{-1.,30.},{18.,30.},{22.4,27.6},{24.,22.5},{24.,10.5},{22.6,5.4},{18.6,2.},{-1.,2.}},Apricot,Cream);
        for(double Y:{-120.,-84.,84.,120.})Gem(Crown[K],Brow.Shift(23.),Y,16.,9.,.7,Jade);
        const FSpan X{1850.,1890.};
        Cap(Crown[K],X,Flip(S,265.,315.),470.,28.,171+K);
        Cap(Crown[K],X,Flip(S,575.,625.),470.,28.,173+K);
        Cap(Crown[K],X,Flip(S,315.,369.),570.,28.,175+K);
        Cap(Crown[K],X,Flip(S,521.,575.),570.,28.,177+K);
        Cap(Crown[K],X,Flip(S,369.,521.),660.,30.,179+K);
        Mantle(Crown[K],FFace(V(1850.,S*445.,LevelOne),HalfTurn));

        Portal(Back[K],Back[K],Back[K],FFace(V(1450.,S*450.,0.),HalfTurn),100.,true);
        Portal(Back[K],Back[K],Back[K],FFace(V(1490.,S*450.,0.),0.),100.,false);
        Window(GateInner[K],FFace(V(1665.,S*170.,0.),-Look),65.,104.,214.);
        Drape(GateDeck[K],FFace(V(1444.,S*445.,0.),HalfTurn),{-272.,272.},358.,52.,181+K);
        Drape(GateDeck[K],FFace(V(1670.,S*726.,0.),Look),{-216.,216.},358.,48.,183+K);
        for(double Y:{232.,300.,600.,672.})Hang(GateDeck[K],V(1440.,S*Y,350.),112.,16.,int(Y)+K);
        for(double Beams:{1560.,1670.,1780.})
            Tint(GateDeck[K],Lot,{Beams-9.,Beams+9.},Flip(S,210.,680.),{SoffitOne-15.,SoffitOne+1.},Umber,Apricot);
        Lantern(GateDeck[K],V(1670.,S*300.,SoffitOne),6.,16.);
        Frieze(Outer[K],FFace(V(1670.,S*720.,0.),Look),{-150.,150.},277.);
    }
    GateArch(FFace(V(1866.,0.,0.),0.));
    GateArch(FFace(V(1474.,0.,0.),HalfTurn));
    GateCeiling();
    // Two lengths of ray turn around the sun. Their tips clear the moss
    // that hangs over the rail, within the old outline of the disk.
    const FFace Dawn(V(1860.,0.,LevelOne+52.),0.);
    for(int J=0;J<14;++J)
    {
        const double A=FullTurn*(J+.5)/14.,Reach=J%2?64.:78.;
        Pinion(Kit.Art(Rail),Dawn,{V(2.,28.*cos(A),28.*sin(A)),V(11.,Reach*cos(A),Reach*sin(A)),
            J%2?8.:10.,3.,3.,J%2?Terra:Clay,J%2?Apricot:Gilt});
    }
    Sunstone(Rail,Dawn,44.,12.,Amber);
    Drape(GateSpan,FFace(V(1864.,0.,0.),0.),{-168.,168.},358.,40.,187);
    for(double Y:{-150.,-122.,122.,150.})Hang(GateSpan,V(1872.,Y,346.),78.,14.,int(Y)+191);
    Lantern(GateSpan,V(1670.,0.,SoffitOne),4.,17.);
}

// The sound flank. A stair climbs from the yard to the bastion. The curtain runs
// from there to the gate, and a side rampart crosses a sally port to the patio.
void FKeeper::Rampart()
{
    constexpr FSpan Full{Rooted,LevelOne},Deep{1220.,1460.};
    for(int K:{0,1})
    {
        Curtain[K]=Make(Part::Masonry,{},360);
        Mound(Curtain[K],{1450.,1690.},{720.+280.*K,1000.+280.*K},Full);
        Bastion[K]=Make(Part::Masonry,{},360);
        Mound(Bastion[K],{1230.+230.*K,1460.+230.*K},{1280.,1660.},Full);
        Sally[2*K]=Make(Part::Masonry,{},320);
        Mound(Sally[2*K],K?FSpan{1120.,1230.}:FSpan{800.,920.},Deep,Full);
    }
    Sally[1]=Make(Part::Masonry,{Sally[0],Sally[2]});
    Mound(Sally[1],{920.,1120.},Deep,{DoorTall,LevelOne});
    Flight(V(1340.,700.,0.),QuarterTurn,580.,LevelOne,220.);

    for(int K:{0,1})Parapet(FFace(V(1676.,860.+280.*K,LevelOne),0.),140.,{-70.,70.},{Curtain[K]});
    const int Prow=Parapet(FFace(V(1676.,1470.,LevelOne),0.),190.,{-95.,95.},{Bastion[1]});
    Parapet(FFace(V(1446.,1646.,LevelOne),QuarterTurn),216.,{-120.,120.},{Bastion[0],Bastion[1]});
    Parapet(FFace(V(1244.,1546.,LevelOne),HalfTurn),86.,{10.},{Bastion[0]});
    Parapet(FFace(V(1015.,1446.,LevelOne),QuarterTurn),215.,{-110.,110.},{Sally[0],Sally[1],Sally[2]});
    Parapet(FFace(V(1015.,1234.,LevelOne),-QuarterTurn),215.,{-110.,110.},{Sally[0],Sally[1],Sally[2]});
    // Some cover from the court. The rest of this edge is open to drop from.
    Parapet(FFace(V(1464.,900.,LevelOne),HalfTurn),100.,{0.},{Curtain[0]});

    // A leaf as wide as a house keeps the rain off the lookout.
    const V Post(1470.,1540.,LevelOne);
    const int Stalk=Make(Part::Timber,{Bastion[0],Bastion[1]},200);
    Body(Stalk,FFace(Post,0.),{-12.,12.},{-12.,12.},{0.,304.});
    const int Parasol=Make(Part::Roof,{Stalk});
    for(double Angle:{0.,.5*QuarterTurn})Body(Parasol,FFace(Post,Angle),{-130.,130.},{-130.,130.},{300.,314.});
    if(!Ornate)return;

    auto& Crown=Kit.Art(Parasol);
    for(int J=0;J<8;++J)
    {
        const V Out=Compass(J*FullTurn/8.+.2);
        Frond(Crown,Post+Out*5.+Lift(316.+3.*(J%2)),Post+Out*214.+Lift(274.-5.*(J%2)),V::UpVector,92.,26.,J%2?MossDeep:Moss,J%2?MossLit:Mint);
        // A strand hangs from every second rib. The others are held by boughs that bend out from
        // the stalk and run in under the leaf.
        if(J%2)Hang(Parasol,Post+Out*192.+Lift(293.),58.,12.,261+J);
        else Stem(Kit.Art(Stalk),{Post+Out*3.+Lift(220.),Post+Out*28.+Lift(252.),Post+Out*62.+Lift(290.),Post+Out*99.+Lift(320.)},5.4,3.,Umber);
    }
    Spin(Crown,Post,Q::Identity,1.,16,
        {{27.,308.,Shade(Gilt,.64)},{26.4,321.,Gilt},{21.,328.,Shade(Gilt,1.14)},{13.,331.,Gilt},{9.,336.,Shade(Gilt,.64)}});
    Blossom(Crown,Post+Lift(330.),V::UpVector,36.,Petal,0.);
    Spin(Kit.Art(Stalk),Post,Q::Identity,1.,14,{{25.,0.,Shade(Plum,.8)},{23.4,8.,Plum},{17.,19.,Plum},{12.4,28.,Shade(Plum,1.15)}});
    Turned(Stalk,Post,24.,304.,12.,9.,Umber,14);
    TArray<V> Climber;
    for(int J=0;J<10;++J)Climber.Add(Post+Compass(HalfTurn+.9*sin(J*1.3))*14.+Lift(14.+27.*J));
    Creeper(Stalk,Climber,V::UpVector,3.4,17.,3,0,&Post);
    Lantern(Parasol,Post+V(-78.,-78.,300.),12.,14.);
    for(double Y:{1375.,1565.})Bud(Prow,V(1676.,Y,LevelOne+176.),.9);

    Portal(Sally[0],Sally[2],Sally[1],FFace(V(1020.,1220.,0.),-QuarterTurn),100.,true);
    Portal(Sally[2],Sally[0],Sally[1],FFace(V(1020.,1460.,0.),QuarterTurn),100.,true);
    for(double X:{936.,1104.})Hang(Sally[1],V(X,1472.,344.),92.,15.,int(X));
    for(int K:{0,1})
    {
        const FFace Skin(V(1690.,860.+280.*K,0.),0.),Flank(V(1345.+230.*K,1660.,0.),QuarterTurn);
        Frieze(Curtain[K],Skin,{-130.,130.},277.);
        Sun(Curtain[K],Skin,0.,162.,58.,96.,14);
        for(double Y:{-32.,32.})Hang(Curtain[K],Skin.At(9.,Y,116.),92.,14.,265+int(Y)+K);
        Drape(Curtain[K],Skin.Shift(6.),{-138.,138.},358.,58.,268+K);
        Frieze(Bastion[K],Flank,{-105.,105.},277.);
        Drape(Bastion[K],Flank.Shift(6.),{-113.,113.},358.,58.,270+K);
        const FSpan X=K?FSpan{1120.,1230.}:FSpan{800.,920.};
        for(double Side:{-1.,1.})
            Drape(Sally[2*K],FFace(V(X.Mid(),Side>0.?1466.:1214.,0.),Side*QuarterTurn),{-X.Half(),X.Half()},358.,50.,273+K);
    }
    // The bastion has a guardian of its own, and roots grip its far corner.
    Guardian(Bastion[1],FFace(V(1690.,1470.,30.),0.),.72);
    Drape(Bastion[1],FFace(V(1696.,1470.,0.),0.),{-188.,188.},358.,50.,275);
    Roots(Bastion[0],FFace(V(1300.,1660.,0.),QuarterTurn),{-60.,60.},352.,3);
}

// The flank that fell. A broad stair climbs the gap. The stumps beside it can be
// leapt, one to the gate deck and the other to a lookout under the old tree.
void FKeeper::Breach()
{
    const int Stub=Make(Part::Masonry,{},320);
    for(int J=0;J<3;++J)Mound(Stub,{1450.,1690.},{-945.+75.*J,-870.+75.*J},{Rooted,90.*(J+1)});
    Flight(V(1400.,-1340.,0.),HalfTurn,600.,LevelOne,220.);

    const int Stump=Make(Part::Masonry,{},320),Ruin=Make(Part::Masonry,{});
    Mound(Stump,{1500.,1690.},{-1660.,-1500.},{Rooted,235.});
    Mound(Ruin,{1330.,1500.},{-1660.,-1520.},{Rooted,150.});
    Mound(Ruin,{1230.,1330.},{-1660.,-1540.},{Rooted,70.});
    const int Elder=Make(Part::Timber,{Ruin},240);
    Tree(Elder,V(1412.,-1632.,150.),.6,1.35,211);
    const int Kerbstone=Make(Part::Masonry,{},200);
    Mound(Kerbstone,{860.,1010.},{-1500.,-1465.},{Rooted,96.});
    Mound(Kerbstone,{1010.,1180.},{-1500.,-1465.},{Rooted,62.});
    Crag(Make(Part::Masonry,{},200),{Rooted,1840.,-960.,74.,66.},{92.,1834.,-956.,50.,44.},false,221);
    Crag(Make(Part::Masonry,{},200),{Rooted,1950.,-1590.,84.,74.},{118.,1944.,-1584.,54.,50.},false,222);

    // The guardian of the lost bastion lies where it fell, and stares at the sky.
    const int Fallen=Make(Part::Masonry,{},300);
    FFace Block(V(1080.,-690.,40.),.9);
    Block.Turn=Block.Turn*Q(V::RightVector,-.7);
    Strata(Fallen,Block,{-62.,62.},{-108.,108.},{-100.,100.});
    if(!Ornate)return;

    const FFace Face=Block.Shift(62.);
    auto& Mesh=Kit.Art(Fallen);
    Tint(Fallen,Face,{-1.,5.},{-64.,64.},{-84.,-42.},Plum,Lagoon);
    Moulding(Fallen,Face,68.,1.,1.,{{-1.,-28.},{9.,-28.},{12.2,-29.6},{13.8,-32.8},{14.2,-36.6},{13.8,-40.},{12.,-42.},{-1.,-42.}},Apricot,Cream);
    Moulding(Fallen,Face,60.,1.,1.,{{-1.,-84.},{9.,-84.},{12.4,-85.2},{14.,-88.},{14.2,-91.4},{12.8,-95.},{9.4,-97.},{-1.,-97.}},Clay,Apricot);
    Carve(Fallen,Face,{-22.,22.},{-28.,-2.},18.6,1.2,1.6,.9,Terra,Apricot);
    Carve(Fallen,Face,{-15.,15.},{-2.,34.},13.,1.4,1.6,.86,Terra,Cream);
    for(double S:{-1.,1.})
    {
        Eye(Fallen,Face,S*56.,22.,34.);
        for(double Rise:{0.,24.})
            Frond(Mesh,Face.At(8.,S*(18.-Rise*.3),44.+Rise*.6),Face.At(12.,S*(104.-Rise),62.+Rise*1.5),Face.Out(),17.,6.,Rise>0.?Moss:MossDeep,Rise>0.?MossLit:Moss);
    }
    // It roots in a crack at the foot, and its tip curls down over the brow.
    Creeper(Fallen,{Face.At(-8.,-104.,-92.),Face.At(9.,-92.,-50.),Face.At(6.,-98.,-6.),Face.At(9.,-88.,36.),Face.At(6.,-70.,74.),Face.At(4.,-30.,96.)},
            Face.Out(),4.5,17.,2,-1);
    Cushion(Mesh,Block.At(-20.,64.,101.),30.,MossDeep,MossLit,.5);
    Cushion(Mesh,Block.At(-30.,20.,102.),24.,Moss,MossLit,1.7);

    // Moss and vines have had longer to work here.
    for(int J=0;J<3;++J)
    {
        const double Top=90.*(J+1),Y=-907.5+75.*J;
        for(double Side:{0.,HalfTurn})Drape(Stub,FFace(V(Side>0.?1444.:1696.,Y,0.),Side),{-36.,36.},Top-1.,46.,291+J);
        Drape(Stub,FFace(V(1570.,Y-43.5,0.),-QuarterTurn),{-118.,118.},Top-1.,38.,294+J);
    }
    Hang(Stub,V(1702.,-770.,262.),104.,16.,297);
    Hang(Stub,V(1702.,-846.,176.),84.,15.,298);
    Roots(Stub,FFace(V(1690.,-760.,0.),0.),{-34.,34.},262.,2);
    Guardian(Stump,FFace(V(1690.,-1580.,24.),0.),.31);
    Drape(Stump,FFace(V(1696.,-1580.,0.),0.),{-78.,78.},234.,44.,301);
    Drape(Stump,FFace(V(1595.,-1494.,0.),QuarterTurn),{-93.,93.},234.,64.,302);
    Drape(Stump,FFace(V(1595.,-1666.,0.),-QuarterTurn),{-93.,93.},234.,64.,303);
    Drape(Ruin,FFace(V(1415.,-1514.,0.),QuarterTurn),{-83.,83.},149.,48.,304);
    Drape(Ruin,FFace(V(1415.,-1666.,0.),-QuarterTurn),{-83.,83.},149.,48.,305);
    Drape(Ruin,FFace(V(1224.,-1600.,0.),HalfTurn),{-58.,58.},69.,34.,306);
    Roots(Ruin,FFace(V(1415.,-1520.,0.),QuarterTurn),{-70.,50.},146.,3);
    Cap(Kerbstone,{860.,1010.},{-1500.,-1465.},96.,30.,307);
    Cap(Kerbstone,{1010.,1180.},{-1500.,-1465.},62.,26.,308);
}

// Two horns of living rock stand behind the temple and hold up the great sun.
// They are the landmark of the whole wood.
void FKeeper::Skyline()
{
    constexpr double Spine=-2055.;
    constexpr double Heights[]={Rooted,360.,720.,1080.,1400.,1700.},Middles[]={420.,430.,455.,480.,470.,425.};
    constexpr double Depths[]={115.,108.,98.,82.,60.,34.},Breadths[]={170.,160.,140.,115.,80.,28.};
    int Shoulder[2]={};
    auto Cut=[&](int K,int J){return FCut{Heights[J],Spine,(K?1.:-1.)*Middles[J],Depths[J],Breadths[J]};};
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        for(int J=0;J<5;++J)
        {
            Tusk[K][J]=Make(Part::Masonry,{},J<2?380:J<4?320:260);
            if(J)Kit.RestOn(Tusk[K][J],Tusk[K][J-1]);
            Crag(Tusk[K][J],Cut(K,J),Cut(K,J+1),J==4,231+J+5*K);
        }
        // A shoulder of the same rock breaks a drop from the terrace.
        Shoulder[K]=Make(Part::Masonry,{},300);
        Crag(Shoulder[K],{Rooted,-2045.,S*960.,105.,150.},{236.,-2036.,S*956.,84.,120.},false,251+K);
    }
    // The bar behind the disk is let into both horns.
    const int Halo=Make(Part::Masonry,{Tusk[0][3],Tusk[1][3]},320);
    const FFace East(V(-2005.,0.,1385.),0.);
    Body(Halo,East,{-28.,28.},{-290.,290.},{-115.,115.});
    Body(Halo,East,{-28.,28.},{-210.,210.},{-210.,210.});
    Body(Halo,East,{-28.,28.},{-115.,115.},{-290.,290.});
    Body(Halo,East,{-36.,-16.},{-406.,406.},{-82.,-60.});
    if(!Ornate)return;

    // Two shells that meet in the middle at the rim and along every ray.
    for(double Side:{0.,HalfTurn})Sun(Halo,East.Shift(0.,0.,0.,Side),0.,0.,300.,385.,22);
    Tint(Halo,East,{-36.,-16.},{-406.,406.},{-82.,-60.},Umber,Apricot);
    constexpr double Drops[]={215.,150.,240.,185.,255.};
    for(int J=-4;J<=4;++J)
    {
        const double Y=66.*J;
        Hang(Halo,East.At(9.,Y,14.-sqrt(90000.-Y*Y)),Drops[FMath::Abs(J)],21.,241+J);
    }
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        for(int J=0;J<5;++J)
        {
            // The temple hides the front of the two lowest pieces.
            const int Id=Tusk[K][J];
            const double Fore=J<2?-1.:1.;
            const FCut Low=Cut(K,J),High=Cut(K,J+1);
            // Every vine roots in the rock. The lowest one starts above the guardian that looks
            // out there, and the one that faces the roof swings wide round the eye. Those two
            // are seen from nearby and have a curled tip.
            const bool Close=J==0 || J==2;
            const double Swing=J==2?.4:.3;
            TArray<V> Climber;
            for(int I=0;I<(J?8:5);++I)
            {
                const FCut Here=Between(Low,High,J?.05+.125*I:.66+.075*I);
                Climber.Add(V(Here.X+Fore*(Here.Deep+(I?8.:-14.)),Here.Y-S*Here.Wide*(Swing-.1+Swing*sin(I*.9+J*2.)),Here.Z));
            }
            Creeper(Id,Climber,V(Fore,0.,.15).GetSafeNormal(),5.,25.,2,!Close?0:K?1:-1);
            if(J<1 || J>3)continue;
            auto& Mesh=Kit.Art(Id);
            Cushion(Mesh,V(High.X+.35*High.Deep,High.Y+S*(High.Wide+3.),High.Z-34.),38.-3.*J,MossDeep,MossLit,J);
            Cushion(Mesh,V(High.X-.4*High.Deep,High.Y+S*(High.Wide+5.),High.Z-78.),31.-2.*J,Petal,Blush,J+1.);
            Cushion(Mesh,V(High.X+Fore*(High.Deep+2.),High.Y+S*High.Wide*.45,High.Z-52.),30.-2.*J,J%2?Moss:Petal,J%2?MossLit:Blush,J+2.);
        }
        // Rain rings face the roof, and a guardian watches the back door.
        Eye(Tusk[K][2],FFace(V(-1967.,S*466.,0.),0.),0.,905.,50.);
        Guardian(Tusk[K][0],FFace(V(-2167.,S*422.,26.),HalfTurn),.52);
        const V Tip(Spine,S*Middles[5],Heights[5]);
        const int Peak=Tusk[K][4];
        const Stain Dim=Shade(Gilt,.64),Bright=Shade(Gilt,1.14);
        Spin(Kit.Art(Peak),Tip,Q::Identity,1.,16,
            {{40.,-8.,Dim},{38.4,3.,Gilt},{30.,11.,Bright},{19.,15.,Gilt},{14.,19.,Dim},{16.,25.,Gilt},{22.,34.,Bright},{20.6,45.,Gilt},
             {13.4,62.,Gilt},{6.4,81.,Bright},{0.,100.,Bright}});
        for(int J=0;J<7;++J)
        {
            const V Out=Compass(J*FullTurn/7.+.3);
            Frond(Kit.Art(Peak),Tip+Out*12.+Lift(4.),Tip+Out*(118.+14.*(J%2))+Lift(J%2?-52.:-14.),V::UpVector,24.,30.,
                  J%2?MossDeep:Moss,J%2?Moss:MossLit);
        }
        auto& Ledge=Kit.Art(Shoulder[K]);
        Cushion(Ledge,V(-2112.,S*1052.,226.),34.,MossDeep,MossLit,1.);
        Cushion(Ledge,V(-2130.,S*1010.,196.),26.,Petal,Blush,2.);
    }
}

// The deep court. Its pools, planters and low walls are cover on the way to the
// stair. Two lit stones stand out on the road.
void FKeeper::Court()
{
    for(int K:{0,1})
    {
        const double S=K?1.:-1.;
        // The small guardians beside the stair pour into these.
        Basin(FFace(V(-555.,S*407.,0.),0.),50.,64.,62.,{});

        const int Planter=Make(Part::Masonry,{});
        const FFace Soil(V(960.,S*430.,0.),0.);
        Body(Planter,Soil,{-78.,78.},{-78.,78.},{Rooted,56.});
        Tree(Planter,Soil.At(0.,0.,56.),K?.4:2.1,.92,281+10*K);

        const int Hedge=Make(Part::Masonry,{},200);
        const FSpan X{210.,430.},Y=Flip(S,582.,618.);
        Strata(Hedge,Lot,X,Y,{Rooted,92.});
        Cap(Hedge,X,Y,92.,34.,311+3*K);

        const int Stele=Make(Part::Masonry,{});
        const FFace Way(V(2350.,S*330.,0.),0.);
        Body(Stele,Way,{-32.,32.},{-32.,32.},{Rooted,206.});
        if(!Ornate)continue;

        Tint(Planter,Soil,{-74.,74.},{-74.,74.},{Rooted,46.},Plum,Terra);
        Tint(Planter,Soil,{-76.,76.},{-76.,76.},{12.,26.},Lagoon,Jade);
        for(int J=0;J<4;++J)
        {
            const FFace Side=Soil.Shift(0.,0.,0.,J*QuarterTurn);
            Tint(Planter,Side,{66.,78.},{-78.,66.},{42.,56.},Apricot,Cream);
            Drape(Planter,Side.Shift(75.),{-74.,74.},55.,26.,317+J+4*K);
        }
        Bolster(Planter,Soil,67.,67.,{46.,55.},MossDeep,Moss,341+K);
        auto& Mesh=Kit.Art(Planter);
        for(int J=0;J<8;++J)
        {
            const V Out=Compass(J*FullTurn/8.+.2),Seat=Soil.At(Out.X*50.,Out.Y*50.,53.);
            Leaf(Mesh,Seat,Seat+Out*16.+Lift(26.),V::UpVector,9.,J%2?Moss:MossLit);
            Flower(Mesh,Seat,Seat+Lift(18.),(Out*.5+Lift(1.)).GetSafeNormal(),13.,J%2?Lilac:Blush,J);
        }

        Tint(Stele,Way,{-38.,38.},{-38.,38.},{Rooted,28.},Plum,Clay);
        Tint(Stele,Way,{-32.,32.},{-32.,32.},{28.,152.},Terra,Apricot);
        Trim(Stele,Way,{-35.,35.},{-35.,35.},{150.,157.},Gilt);
        Tint(Stele,Way,{-31.,31.},{-31.,31.},{157.,192.},Lagoon,Jade);
        Tint(Stele,Way,{-36.,36.},{-36.,36.},{192.,206.},Apricot,Cream);
        for(double Side:{0.,HalfTurn})Eye(Stele,Way.Shift(0.,0.,0.,Side).Shift(32.),0.,96.,24.);
        Bud(Stele,Way.At(0.,0.,232.),1.05);
        // The vine lies against the shaft, climbs over the gilt band and curls forward at the top.
        Creeper(Stele,{Way.At(22.,S*36.,4.),Way.At(12.,S*34.8,44.),Way.At(20.,S*34.6,84.),Way.At(4.,S*34.8,122.),Way.At(-10.,S*37.6,160.),Way.At(-2.,S*38.,196.)},
                V(0.,S,.1).GetSafeNormal(),3.6,16.,2,K?1:-1);
    }
}

// The furniture. Most of it is cover as well. None of it stands in a doorway, at
// a firing window or on a line that the walks prove.
void FKeeper::Rooms()
{
    auto Settle=[&](int Id,const FFace& F,FSpan X,FSpan Y,double Tall)
    {
        const double Floor=F.Foot.Z>0.?0.:Rooted;
        Body(Id,F,X,Y,{Floor,Tall});
        Tint(Id,F,{X.Lo+6.,X.Hi-6.},{Y.Lo+4.,Y.Hi-4.},{Floor,Tall-7.},Bark,Terra);
        Tint(Id,F,X,Y,{Tall-8.,Tall},Apricot,Cream,1.8);
    };
    // The feast hall fills the +Y wing.
    const FFace Board(V(80.,1245.,0.),0.),Hearth(V(-580.,1230.,0.),0.);
    const int Feast=Table(Board,190.,38.,78.,{}),Seats=Make(Part::Prop,{},110),Oven=Make(Part::Prop,{},200);
    Settle(Seats,Board,{-170.,170.},{-87.,-59.},45.);
    Settle(Seats,Board,{-170.,170.},{57.,85.},45.);
    Body(Oven,Hearth,{0.,90.},{-70.,70.},{Rooted,128.});
    Body(Oven,Hearth,{6.,44.},{-19.,19.},{128.,SoffitOne});
    Crate(Make(Part::Prop,{},120),FFace(V(712.,1130.,0.),0.),34.,34.,{0.,68.});

    // The mask workshop fills the other one. A new guardian is half carved.
    const FFace Bench(V(110.,-1245.,0.),0.),Easel(V(250.,-915.,0.),0.),Pile(V(712.,-1180.,0.),0.);
    const int Craft=Table(Bench,170.,38.,86.,{}),Mask=Make(Part::Masonry,{},180);
    const int Vat=Make(Part::Prop,{},120),Logs=Make(Part::Timber,{});
    Body(Mask,Easel,{-22.,22.},{-85.,85.},{Rooted,172.});
    for(double Y:{-1215.,-1330.})Body(Vat,FFace(V(-535.,Y,0.),0.),{-35.,35.},{-35.,35.},{Rooted,70.});
    Body(Logs,Pile,{-36.,36.},{-72.,72.},{Rooted,64.});

    // A pool for quiet thoughts, at the end of the -Y aisle.
    Basin(FFace(V(-1840.,-760.,0.),0.),44.,60.,60.,{});
    // Flowers in troughs give the patios low cover.
    Trough(FFace(V(-80.,860.,LevelOne),0.),90.,32.,{Patio[1][1]});
    Trough(FFace(V(280.,876.,LevelOne),0.),90.,32.,{Patio[1][2]});
    Trough(FFace(V(-172.,-1330.,LevelOne),0.),90.,32.,{Patio[0][1]});
    Trough(FFace(V(200.,-1370.,LevelOne),0.),90.,32.,{Patio[0][2]});

    for(int K:{0,1})
    {
        const double S=K?1.:-1.,Look=S*QuarterTurn;
        Shelf(Make(Part::Prop,{},120),FFace(V(-620.,S*900.,0.),0.),75.,40.,198.,K==0);

        // The seed vault.
        Shelf(Make(Part::Prop,{},120),FFace(V(-1265.,S*520.,0.),-Look),150.,42.,214.,false);
        const FFace Store(V(-1265.,S*300.,0.),0.);
        const int Bin=Make(Part::Prop,{},140);
        Body(Bin,Store,{-110.,110.},{-38.,38.},{Rooted,92.});
        const V Corner(-1850.,S*420.,0.);
        const int Jar=Make(Part::Prop,{});
        Body(Jar,FFace(Corner,0.),{-31.,31.},{-31.,31.},{Rooted,96.});
        Urn(Jar,Corner,36.,96.,K?Terra:Jade,K?Apricot:Mint);

        // Freight in the aisles, and a rain drum on each side of the gallery.
        const FFace Load(V(-1080.,S*905.,0.),0.);
        const int Cargo=Make(Part::Prop,{},140);
        Crate(Cargo,Load,62.,36.,{0.,84.});
        Crate(Cargo,Load.Shift(-16.,S*3.,0.,.2),32.,26.,{84.,140.});
        const V Beat(-740.,S*300.,0.);
        const int Kettle=Make(Part::Prop,{},120);
        Body(Kettle,FFace(Beat,0.),{-40.,40.},{-40.,40.},{Rooted,90.});

        // The guardrooms.
        const FFace Arms(V(1850.,S*620.,0.),HalfTurn);
        const int Rack=Make(Part::Prop,{},110);
        Body(Rack,Arms,{0.,32.},{-48.,48.},{Rooted,150.});
        Crate(Make(Part::Prop,{},120),FFace(V(1800.,S*262.,0.),0.),34.,34.,{0.,74.});

        // The shrine has altars, benches and two vases by its door.
        const FFace Offer(V(-1865.,S*310.,LevelOne),0.);
        const int Altar=Table(Offer,30.,80.,84.,{ShrineFloor[K][1]});
        Settle(Make(Part::Prop,{ShrineFloor[K][0]},110),FFace(V(-1350.,S*490.,LevelOne),0.),{-95.,95.},{-18.,18.},46.);
        const V Threshold(-1125.,S*240.,LevelOne);
        const int Vase=Make(Part::Prop,{ShrineFloor[K][0]});
        Body(Vase,FFace(Threshold,0.),{-24.,24.},{-24.,24.},{0.,88.});
        Urn(Vase,Threshold,27.,88.,Lagoon,Jade);
        if(!Ornate)continue;

        Tint(Bin,Store,{-108.,108.},{-36.,36.},{Rooted,84.},Bark,Terra);
        for(double Rail:{0.,80.})Tint(Bin,Store,{-110.,110.},{-38.,38.},{Rail,Rail+11.},Umber,Apricot);
        for(int J=0;J<3;++J)
        {
            const double X=70.*(J-1);
            Trim(Bin,Store,{X-31.,X+31.},{-34.,34.},{90.,92.},Plum);
            Kit.Art(Bin).Globe(Kit.At(Store.At(X,0.,86.)),V(29.,31.,15.),J==0?Pollen:J==1?Petal:Mint,14);
            for(double Side:{0.,HalfTurn})
            {
                // Along runs back towards -X on the +Y side.
                const FFace Skin=Store.Shift(0.,0.,0.,QuarterTurn+Side).Shift(36.);
                const int Seed=Side>0.?J:2-J;
                Gem(Bin,Skin,X,45.,17.,.3,Seed==0?Pollen:Seed==1?Petal:Mint);
            }
        }

        // The rain drum has a bellied shell, a gilt rim and a skin.
        auto& Drum=Kit.Art(Kettle);
        const Stain Dim=Shade(Gilt,.64);
        Spin(Drum,Beat,Q::Identity,1.,22,
            {{33.4,0.,Shade(Clay,.76)},{38.4,14.,Clay},{42.4,30.,Clay},{43.6,46.,Terra},{41.8,64.,Terra},{37.6,82.,Shade(Terra,1.06)},
             {37.6,82.,Dim},{40.,84.,Gilt},{40.,88.4,Shade(Gilt,1.14)},{37.8,90.6,Gilt},{36.4,89.6,Dim},
             {36.4,89.6,Shade(Cream,.8)},{25.,90.2,Cream},{0.,90.6,Cream}});
        for(double Z:{14.,46.,70.})Drum.Hoop(Kit.At(Beat+Lift(Z)),Z<20.?38.6:Z<50.?43.8:40.6,1.8,Jade,22,5);

        Tint(Rack,Arms,{0.,5.},{-48.,48.},{-4.,150.},Bark,Umber);
        for(double Z:{34.,118.})Tint(Rack,Arms,{4.,30.},{-48.,48.},{Z,Z+9.},Umber,Apricot);
        for(int J=0;J<5;++J)
        {
            const double Y=-36.+18.*J;
            Kit.Rod(Rack,Arms.At(24.,Y,2.),Arms.At(13.,Y,158.),2.1,J%2?Bark:Umber,5);
            Leaf(Kit.Art(Rack),Arms.At(13.,Y,154.),Arms.At(11.,Y,198.),Arms.Out(),7.5,J%2?Jade:Gilt);
        }

        Bud(Altar,Offer.At(0.,0.,109.),.95);
        for(double Y:{-54.,54.})Urn(Altar,Offer.At(0.,Y,84.),11.,27.,Petal,Blush);
    }
    if(!Ornate)return;

    // Dinner is laid.
    auto& Meal=Kit.Art(Feast);
    Trim(Feast,Board,{-187.,187.},{-14.,14.},{76.,79.},Petal);
    for(int J=0;J<7;++J)
    {
        const double X=-156.+52.*J;
        const Stain& Glaze=J%2?Jade:Lagoon;
        for(double Y:{-26.,26.})
            Spin(Meal,Board.At(X,Y,78.),Q::Identity,1.,12,
                {{6.4,0.,Shade(Glaze,.7)},{9.6,.8,Glaze},{11.3,3.,Glaze},{10.8,3.6,Shade(Glaze,1.2)},{7.,1.5,Shade(Glaze,.85)},{0.,1.1,Glaze}});
        const V Dish=Board.At(X,0.,79.);
        if(J%3==1)
        {
            Urn(Feast,Dish,9.,25.,Jade,Mint);
            continue;
        }
        Spin(Meal,Dish,Q::Identity,1.,12,
            {{6.6,0.,Shade(Terra,.7)},{11.,3.,Terra},{14.,7.6,Terra},{13.4,8.4,Shade(Terra,1.15)},{8.,3.6,Shade(Terra,.8)},{0.,2.4,Shade(Terra,.7)}});
        for(int I=0;I<3;++I)Meal.Globe(Kit.At(Dish+Compass(I*2.1)*5.5+Lift(10.)),V(6.),J%2?Pollen:Ember,8);
    }
    // The oven has a glowing mouth, and its flue runs up to the soffit.
    Tint(Oven,Hearth,{0.,90.},{-70.,70.},{Rooted,64.},Plum,Clay);
    Tint(Oven,Hearth,{0.,86.},{-66.,66.},{64.,104.},Terra,Apricot);
    Tint(Oven,Hearth,{0.,90.},{-70.,70.},{104.,112.},Apricot,Cream);
    Tint(Oven,Hearth,{0.,74.},{-54.,54.},{112.,128.},Terra,Apricot);
    Tint(Oven,Hearth,{6.,44.},{-19.,19.},{128.,SoffitOne+1.},Terra,Apricot);
    Trim(Oven,Hearth,{0.,50.},{-24.,24.},{206.,216.},Gilt);
    Trim(Oven,Hearth,{84.,91.},{-24.,24.},{20.,60.},Plum);
    Trim(Oven,Hearth,{84.,92.5},{-19.,19.},{22.,36.},Ember);
    Trim(Oven,Hearth,{84.,92.},{-14.,14.},{36.,47.},Amber);
    Arch(Oven,Hearth.Shift(90.),{-5.,5.},25.,56.,70.,5);
    Kit.Kindle(Oven,Kit.At(Hearth.At(106.,0.,44.)),15.,0xff7a3a);

    // The carver's bench holds pigments, tools and a small study of the mask.
    const FFace Study(Bench.At(-86.,-8.,86.),QuarterTurn);
    Tint(Craft,Study,{-13.,9.},{-32.,32.},{0.,58.},Apricot,Cream);
    for(double Y:{-14.,14.})Eye(Craft,Study.Shift(9.),Y,36.,10.);
    Tint(Craft,Study,{8.,15.},{-5.,5.},{14.,34.},Terra,Apricot);
    Trim(Craft,Study,{8.,11.},{-17.,17.},{6.,11.},Plum);
    for(int J=0;J<5;++J)
    {
        const V Dish=Bench.At(-22.+34.*J,J%2?13.:-9.,86.);
        const Stain& Glaze=J==0?Petal:J==1?Jade:J==2?Pollen:J==3?Lilac:Ember;
        Spin(Kit.Art(Craft),Dish,Q::Identity,1.,14,
            {{7.,0.,Shade(Cream,.76)},{10.6,4.,Cream},{13.,8.6,Cream},{12.4,9.2,Cream},{11.2,7.,Shade(Cream,.8)},
             {11.2,7.,Shade(Glaze,.8)},{0.,7.8,Glaze}});
        Kit.Rod(Craft,Dish+V(-9.,J%2?-22.:20.,1.5),Dish+V(12.,J%2?-26.:25.,1.5),1.3,J%2?Umber:Gilt,5);
    }
    Tint(Mask,Easel,{-22.,22.},{-85.,85.},{-4.,172.},Apricot,Cream);
    Guardian(Mask,Easel.Shift(22.,0.,26.),.33);
    for(double Y:{-78.,78.})Tint(Mask,Easel,{-29.,-21.},{Y-6.,Y+6.},{-4.,196.},Bark,Umber);
    Tint(Mask,Easel,{-29.,-21.},{-92.,92.},{176.,188.},Umber,Apricot);
    for(double Y:{-1215.,-1330.})
    {
        const V Tub(-535.,Y,0.);
        Turned(Vat,Tub,-4.,70.,31.,38.,Umber,20);
        Turned(Vat,Tub,70.,70.,38.,33.,Apricot,20);
        Turned(Vat,Tub,64.,64.,34.,0.,Y<-1300.?Petal:Mint,20);
        for(double Z:{16.,54.})Kit.Art(Vat).Hoop(Kit.At(Tub+Lift(Z)),Z<20.?33.4:37.,1.6,Gilt,20,5);
    }
    for(int J=0;J<3;++J)
    {
        const double X=J==2?0.:J?18.:-18.,Z=J==2?47.:17.;
        Kit.Rod(Logs,Pile.At(X,-72.+4.*J,Z),Pile.At(X,68.+2.*J,Z),16.5,J==1?Umber:Bark,14);
        for(double End:{-1.,1.})
        {
            const FFace Cutaway=Pile.Shift(X,End>0.?68.3+2.*J:-72.3+4.*J,0.,End*QuarterTurn);
            Disc(Logs,Cutaway,0.,Z,.4,.4,14.,0.,Apricot,14);
        }
    }
}

// Undergrowth from the island's own instanced species. It has no collision, and
// it keeps off every route.
void FKeeper::Planting()
{
    if(!Ornate)return;
    auto Sow=[&](double X,double Y,int K)
    {
        // Tall spikes stay outside the walls. Low leaves suit the rooms.
        const bool Outside=FMath::Abs(Y)>1000. || X>1890. || X<-1940.;
        const FName Tall=Outside?(K%4==0?"Willowherb":K%4==2?"Butterbur":"Fern"):(K%3==0?"Butterbur":"Fern");
        const FName Small=K%2?"Cyclamen":"Caltha";
        Kit.Site.Canopy.Add(Tall,Kit.At(V(X,Y,-3.)),K*2.4,.84+.14*(K%4));
        Kit.Site.Canopy.Add(Small,Kit.At(V(X+30.*cos(K*1.7),Y+30.*sin(K*1.7),-3.)),K*1.3,.64+.1*(K%3));
    };
    // These grow on both sides of the plan.
    constexpr double Pairs[][2]={{1948.,215.},{1962.,330.},{1955.,562.},{1970.,692.},{2300.,402.},{2410.,388.},
        {-690.,1080.},{-680.,1380.},{-560.,1530.},{-410.,1528.},{-80.,1530.},{20.,1524.},{170.,1530.},{330.,1525.},{470.,1530.},{700.,1525.},
        {-860.,1062.},{-1060.,1070.},{-1500.,1072.},{-1720.,1066.},{-1880.,1060.},
        {-1990.,700.},{-2230.,240.},{-2225.,612.},{-2205.,860.},{-2190.,1062.},
        {-590.,512.},{-500.,498.},{-590.,300.},{440.,560.},{200.,640.},{860.,350.},{1060.,350.},{1060.,515.},{850.,520.},
        {510.,350.},{750.,250.},{-200.,320.},{-420.,310.},{40.,310.},{-520.,728.},{-80.,700.},{180.,700.},{480.,705.},{700.,700.},
        {860.,700.},{1420.,230.},{1415.,620.},{-690.,925.},{-1870.,930.},{-1870.,590.},{-1010.,500.},{-690.,180.},{-1105.,415.},
        {735.,1395.},{-560.,1010.},{-90.,830.}};
    for(int K=0;K<UE_ARRAY_COUNT(Pairs);++K)for(int S:{0,1})Sow(Pairs[K][0],S?Pairs[K][1]:-Pairs[K][1],2*K+S);
    // The rampart has these, and then the breach.
    constexpr double Singles[][2]={{1760.,800.},{1772.,960.},{1758.,1130.},{1775.,1300.},{1762.,1600.},{1640.,1728.},{1450.,1735.},
        {1270.,1722.},{1185.,1520.},{850.,1525.},{1290.,1180.},{1395.,1120.},{1190.,760.},{870.,1160.},{1180.,1165.},{-1290.,1064.},
        {900.,-1560.},{1050.,-1565.},{1160.,-1556.},{1270.,-1722.},{1420.,-1724.},{1600.,-1722.},{1752.,-1600.},{1740.,-1480.},
        {1762.,-770.},{1745.,-880.},{1930.,-912.},{1885.,-1650.},{2046.,-1560.},{880.,-1130.},{1230.,-1180.},{1000.,-812.},
        {1195.,-590.},{955.,-636.},{1425.,-760.},{-1470.,-1080.}};
    for(int K=0;K<UE_ARRAY_COUNT(Singles);++K)Sow(Singles[K][0],Singles[K][1],K+5);
}

// Ten caches, four of them above the ground. Each is followed at once by a walk
// that ends 142 cm in front of it. The other walks prove the other ways in.
void FKeeper::Routes()
{
    // The guardrooms, through the gate and back in by the yard doors.
    for(double Y:{-450.,450.})
    {
        Kit.Chest(V(1786.,Y,0.),HalfTurn,INDEX_NONE,TEXT("Gatehouse"));
        Kit.Walk({V(3100.,0.,0.),V(1300.,0.,0.),V(1250.,Y,0.),V(1470.,Y,0.),V(1644.,Y,0.)});
    }
    // The feast hall, by its court door.
    Kit.Chest(V(600.,1360.,0.),-QuarterTurn,INDEX_NONE,TEXT("Feast hall"));
    Kit.Walk({V(3100.,0.,0.),V(380.,0.,0.),V(60.,520.,0.),V(-240.,540.,0.),V(-240.,940.,0.),V(600.,940.,0.),V(600.,1218.,0.)});
    // Again, by the sally port under the side rampart.
    Kit.Walk({V(1020.,2000.,0.),V(1020.,1340.,0.),V(1020.,1120.,0.),V(900.,950.,0.),V(780.,950.,0.),V(600.,950.,0.),V(600.,1218.,0.)});
    // The mask workshop, across the breach.
    Kit.Chest(V(600.,-1360.,0.),QuarterTurn,INDEX_NONE,TEXT("Workshop"));
    Kit.Walk({V(2700.,-1500.,0.),V(1650.,-1080.,0.),V(1000.,-950.,0.),V(780.,-950.,0.),V(600.,-950.,0.),V(600.,-1218.,0.)});
    // The +Y aisle of the temple.
    Kit.Chest(V(-1840.,760.,0.),0.,INDEX_NONE,TEXT("Temple"));
    Kit.Walk({V(3100.,0.,0.),V(380.,0.,0.),V(60.,520.,0.),V(-400.,640.,0.),V(-640.,640.,0.),V(-850.,700.,0.),V(-1698.,760.,0.)});
    // The seed vault, by the back door between the horns.
    Kit.Chest(V(-1620.,460.,0.),-QuarterTurn,INDEX_NONE,TEXT("Temple"));
    Kit.Walk({V(-3050.,0.,0.),V(-2300.,0.,0.),V(-1920.,0.,0.),V(-1760.,0.,0.),V(-1620.,318.,0.)});
    // Again, by the postern and the hatch.
    Kit.Walk({V(-1290.,-1800.,0.),V(-1290.,-980.,0.),V(-1290.,-760.,0.),V(-1630.,-740.,0.),V(-1630.,-540.,0.),V(-1630.,-60.,0.),
              V(-1620.,318.,0.)});
    // The rain shrine, up the grand stair and in at the guardian's mouth.
    Kit.Chest(V(-1830.,0.,LevelOne),0.,ShrineAisle[1],TEXT("Temple"));
    Kit.Walk({V(3100.,0.,0.),V(380.,0.,0.),V(120.,-115.,0.),V(-40.,-115.,0.),V(-620.,-115.,LevelOne),V(-900.,0.,LevelOne),
              V(-1060.,0.,LevelOne),V(-1688.,0.,LevelOne)});
    // The roof, by the other grand flight and the +Y roof stair.
    Kit.Chest(V(-1180.,-440.,LevelTwo),QuarterTurn,RoofFront[0],TEXT("Temple"));
    Kit.Walk({V(3100.,0.,0.),V(380.,0.,0.),V(120.,115.,0.),V(-40.,115.,0.),V(-620.,115.,LevelOne),V(-720.,200.,LevelOne),
              V(-830.,480.,LevelOne),V(-880.,670.,LevelOne),V(-1080.,670.,LevelOne),V(-1660.,670.,LevelTwo),V(-1760.,670.,LevelTwo),V(-1760.,440.,LevelTwo),
              V(-1680.,300.,LevelTwo),V(-1680.,-298.,LevelTwo),V(-1180.,-298.,LevelTwo)});
    // Again, from the breach stair and never down to the court.
    Kit.Walk({V(2700.,-1500.,0.),V(1560.,-1340.,0.),V(1400.,-1340.,0.),V(800.,-1340.,LevelOne),V(630.,-1200.,LevelOne),
              V(-460.,-880.,LevelOne),V(-800.,-880.,LevelOne),V(-900.,-670.,LevelOne),V(-1080.,-670.,LevelOne),V(-1660.,-670.,LevelTwo),
              V(-1760.,-670.,LevelTwo),V(-1760.,-440.,LevelTwo),V(-1640.,-298.,LevelTwo),V(-1180.,-298.,LevelTwo)});
    // The +Y patio, by the yard stair, the bastion and the side rampart.
    Kit.Chest(V(-440.,1360.,LevelOne),-QuarterTurn,Patio[1][0],TEXT("Feast hall"));
    Kit.Walk({V(3100.,0.,0.),V(1300.,0.,0.),V(1340.,540.,0.),V(1340.,700.,0.),V(1340.,1280.,LevelOne),V(1340.,1350.,LevelOne),
              V(1200.,1330.,LevelOne),V(780.,1330.,LevelOne),V(-440.,1218.,LevelOne)});
    // Again, from the breach and over the bridge.
    Kit.Walk({V(2700.,-1500.,0.),V(1560.,-1340.,0.),V(1400.,-1340.,0.),V(800.,-1340.,LevelOne),V(630.,-1200.,LevelOne),
              V(630.,-760.,LevelOne),V(630.,760.,LevelOne),V(560.,1000.,LevelOne),V(-440.,1218.,LevelOne)});
    // The -Y gate deck, along the curtain and over the gate.
    Kit.Chest(V(1660.,-630.,LevelOne),QuarterTurn,GateDeck[0],TEXT("Gatehouse"));
    Kit.Walk({V(3100.,0.,0.),V(1300.,0.,0.),V(1340.,540.,0.),V(1340.,700.,0.),V(1340.,1280.,LevelOne),V(1340.,1350.,LevelOne),
              V(1555.,1350.,LevelOne),V(1555.,730.,LevelOne),V(1660.,420.,LevelOne),V(1660.,-488.,LevelOne)});
}

void FKeeper::Build()
{
    TempleGround();
    TempleFloors();
    ShrineWalls();
    TempleRoof();
    TempleFace();
    Flights();
    Wing(0);
    Wing(1);
    Bridge();
    Gate();
    Rampart();
    Breach();
    Skyline();
    Court();
    Rooms();
    Planting();
    Routes();
}
}

void Rainspire(FNightLandscape& Site,FVector Origin,double Yaw)
{
    RainspireArt::FKeeper(Site,Origin,Yaw).Build();
}
}
