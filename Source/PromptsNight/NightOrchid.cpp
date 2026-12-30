#include "NightOrchid.h"
#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// The water gardener's house, in local centimetres. The main door is at +X.
// The glasshouse is an octagon centred on (100,0). The bath stands behind it
// and the koi pond fills the -Y side.
//
//   ground  planting hall and bath             front, flank, garden and pond doors
//   340     mezzanine, terrace, viewing room   two stairs and the stone bridge
//   680     gallery under the open petals      inner stair, or down from the sky
//
// Ribs and walls stand on the ground. Walls carry floors, floors carry what is
// built on them, and ribs carry the petals and the crown.
// Panels, collision, supports, sockets and walks never depend on whether this
// process can draw. Only trim is skipped on a headless server.
namespace ShoalArt
{
namespace OrchidArt
{
using V=FVector;
using Q=FQuat;
using Point=FVector2D;
using Glaze=Reef::FPaint;
using Part=ENightPart;

constexpr double Round=UE_DOUBLE_TWO_PI,Quarter=UE_DOUBLE_HALF_PI,Eighth=UE_DOUBLE_PI*.25;
constexpr double Storey=340.,Loft=680.;
// Centre plane of the glasshouse walls, and half a side per unit of apothem.
constexpr double Apothem=600.,Splay=.41421356237309505;
const V Heart(100.,0.,0.);

const Glaze Plum(0x4b2540,.42f),Mauve(0x7a3a5c,.5f),Gilt(0xe9a94a,.34f,.5f,.06f);
const Glaze Rosewood(0x793c38,.56f),Larch(0xb9683f,.55f),Champagne(0xffce7a,.33f,.4f,.06f);
const Glaze Jade(0x1f8f7d,.26f,.08f),Lagoon(0x14606a,.3f,.08f),Celadon(0x8fd8bd,.34f);
const Glaze Rose(0xd8487f,.3f,.04f),Damask(0xb52f63,.32f,.04f),Blush(0xf6a6bf,.32f);
const Glaze Cream(0xf7e6cb,.4f),Plaster(0xf3ddc6,.86f);
const Glaze Aqua(0xa9e2d6,.16f,.05f,.22f),Honey(0xffe6b4,.2f,0.f,.4f),Dawn(0xf7b7c6,.18f,0.f,.25f);
const Glaze Flag(0x8d86a0,.88f),Quoin(0xc7bccb,.88f);
const Glaze Pool(0x0c2c3a,.06f),Shallows(0x1c6470,.12f);
const Glaze Cedar(0xb9785a,.72f),Umber(0x8a5044,.76f);
const Glaze Frond(0x3f9a5a,.6f),Sprout(0x86c25a,.58f);
const Glaze Tendril(0xc93f78,.5f),Petal(0xff8fb8,.5f),Pearl(0xffd0dc,.5f),Throat(0xffc34d,.4f,0.f,.5f);
// Umber without a sheen. The engraver would lay floorboards on any flat patch
// of the glossy one, and potting soil has none.
const Glaze Soil(Umber.Color,.93f);
// Bare fired clay. Glaze would stick to the kiln, so it stops short of the foot of a pot.
const Glaze Biscuit(Cedar.Color,.86f);
// For the garden: irises, the red clay of its gutters and pots, moss that is as dull as soil,
// and water on the move.
const Glaze Violet(0x8f78d8,.5f),Terracotta(0xc4714a,.86f),Moss(0x357048,.95f),Lichen(0x8fb45a,.95f);
const Glaze Brook(0x6fc3c4,.1f,.05f,.18f),Foam(0xe8fff3,.2f,.04f,.24f),Bamboo(0xbcae5a,.52f);

static Glaze Blend(const Glaze& A,const Glaze& B,double T)
{
    const float S=float(FMath::Clamp(T,0.,1.));
    return Glaze(FMath::Lerp(A.Color,B.Color,S),FMath::Lerp(A.Rough,B.Rough,S),FMath::Lerp(A.Metal,B.Metal,S));
}
static Glaze Shade(Glaze Paint,double Light)
{
    const float Glow=Paint.Color.A;
    Paint.Color*=float(Light);
    Paint.Color.A=Glow;
    return Paint;
}
// The same glaze with a hard shine, for the sides of a pot. Underfoot anything this
// smooth would sound like glass, so rims and feet keep a finish that sounds like tile.
static Glaze Glossy(Glaze Paint)
{
    Paint.Rough=FMath::Min(Paint.Rough,.17f);
    return Paint;
}
// Glaze runs thin over a rim and shows what lies below: a paler glaze under the strong
// colours, and brown clay under cream.
static Glaze Worn(const Glaze& Paint,double Share)
{
    const bool Pale=FMath::Min3(Paint.Color.R,Paint.Color.G,Paint.Color.B)>.5f;
    const Glaze& Below=Pale?Cedar:Paint.Color.R>.2f?Cream:Celadon;
    return Glaze(Blend(Paint,Below,Pale?.6*Share:Share).Color,.25f,Paint.Metal);
}
// Long axis along Run, with the remaining face as level as it can be.
static Q Toward(V Run){return FRotationMatrix::MakeFromXZ(Run,V::UpVector).ToQuat();}

/** A range along one axis. */
struct FSpan
{
    double Lo,Hi;
    double Mid() const {return (Lo+Hi)*.5;}
    double Half() const {return (Hi-Lo)*.5;}
};

/** A wall seen from outside. X points out, Y runs along it and Z is up. */
struct FSide
{
    V Foot;
    Q Turn;
    FSide(V Where,double Yaw):Foot(Where),Turn(V::UpVector,Yaw){}
    V At(double X,double Y,double Z) const {return Foot+Turn.RotateVector(V(X,Y,Z));}
    V Out() const {return Turn.GetAxisX();}
    V Along() const {return Turn.GetAxisY();}
};
/** One corner of a sheet: where it is, which way it is lit, and its glaze. */
struct FKnot
{
    V Spot,Out;
    Glaze Coat;
};
/** One ring of a turned piece, measured from its axis and from its foot. */
struct FRim
{
    double Reach,Rise;
    Glaze Coat;
};
/** One round light on a wall: its middle, the radius of its glass, its glaze, and
    how many sides its outline gets, which is an even number. */
struct FLight
{
    double Y,Z,Radius;
    Glaze Paint;
    int Sides;
};
/** One mark along a handle or a spout: its middle, half its breadth along the side of the
    whole, half its depth square to that, and its glaze. */
struct FGirth
{
    V Spot;
    double Wide,Deep;
    Glaze Coat;
};

// Wall K faces K*45 degrees. Rib J stands between walls J and J+1.
static FSide Facet(int K)
{
    const double A=K*Eighth;
    return FSide(Heart+V(cos(A),sin(A),0.)*Apothem,A);
}
static FSide Spine(int J){return FSide(Heart,(J+.5)*Eighth);}

// The bud, as distance from its axis to the middle of a petal and height. It
// swells past the wall line before it closes, so it reads as a flower from
// the footpath and as a rosette from the air.
static Point Bud(double T)
{
    const double S=1.-T;
    return Point(640.,640.)*(S*S*S)+Point(720.,960.)*(3.*S*S*T)+Point(480.,1200.)*(3.*S*T*T)+Point(100.,1340.)*(T*T*T);
}
constexpr double RibReach=1.0823922002923940; // corner of an octagon per unit of apothem

// A point on the petal that F faces. S runs from rib to rib as -1 to 1, and
// Raise is the height above the chord between them. F starts at the axis.
static V BudAt(const FSide& F,double T,double S,double Raise)
{
    const Point P=Bud(T),Run=(Bud(FMath::Min(T+.01,1.))-Bud(FMath::Max(T-.01,0.))).GetSafeNormal();
    return F.At(P.X+Run.Y*Raise,P.X*Splay*S,P.Y-Run.X*Raise);
}

// The bath roof. D is the distance from a ridge at X=-790, 384 at the lip. The
// pitch eases towards the eaves and the two pond corners flick up.
constexpr double Eaves=384.;
static double RoofTop(double D){return 945.-1.16*D+.74*D*D/(2.*Eaves);}
static V RoofAt(int Side,double D,double Y,double Raise=0.)
{
    const double Tail=FMath::Square(FMath::Clamp((-1020.-Y)/130.,0.,1.)*D/Eaves);
    return V(-790.+Side*D,Y,RoofTop(D)+44.*Tail+Raise);
}

// The bridge climbs a quarter of a sine wave, steepest at the toe (30 degrees)
// and level where it meets the viewing room.
static double Arc(double X){return Storey*sin(Quarter*(600.-X)/940.);}

// A smooth closed curve through every mark.
static TArray<Point> Shoreline(const TArray<Point>& Marks,int Steps)
{
    TArray<Point> Curve;
    const int Count=Marks.Num();
    for(int K=0;K<Count;++K)
    {
        const Point A=Marks[(K+Count-1)%Count],B=Marks[K],D=Marks[(K+1)%Count],E=Marks[(K+2)%Count];
        for(int J=0;J<Steps;++J)
        {
            const double T=double(J)/Steps;
            Curve.Add((B*2.+(D-A)*T+(A*2.-B*5.+D*4.-E)*(T*T)+(B*3.-A-D*3.+E)*(T*T*T))*.5);
        }
    }
    return Curve;
}
// An open line through every knot, for stems and bent rods.
static TArray<V> Drawn(const TArray<V>& Knots,int Steps)
{
    TArray<V> Line;
    const int Last=Knots.Num()-1;
    Line.Reserve(Last*Steps+1);
    for(int K=0;K<Last;++K)
    {
        const V A=Knots[FMath::Max(0,K-1)],B=Knots[K],D=Knots[K+1],E=Knots[FMath::Min(Last,K+2)];
        for(int J=0;J<Steps;++J)
        {
            const double T=double(J)/Steps;
            Line.Add((B*2.+(D-A)*T+(A*2.-B*5.+D*4.-E)*(T*T)+(B*3.-A-D*3.+E)*(T*T*T))*.5);
        }
    }
    Line.Add(Knots[Last]);
    return Line;
}
// The same line again in even paces of about Step.
static TArray<V> Paced(const TArray<V>& Line,double Step)
{
    double Long=0.;
    for(int K=1;K<Line.Num();++K)Long+=(Line[K]-Line[K-1]).Size();
    const int Count=FMath::Max(1,FMath::RoundToInt32(Long/Step));
    TArray<V> Even;
    Even.Reserve(Count+1);
    int Leg=1;
    double Past=0.;
    for(int J=0;J<=Count;++J)
    {
        const double Goal=Long*J/Count;
        double Reach=(Line[Leg]-Line[Leg-1]).Size();
        while(Leg+1<Line.Num() && Past+Reach<Goal)
        {
            Past+=Reach;
            ++Leg;
            Reach=(Line[Leg]-Line[Leg-1]).Size();
        }
        Even.Add(FMath::Lerp(Line[Leg-1],Line[Leg],FMath::Clamp((Goal-Past)/FMath::Max(Reach,.001),0.,1.)));
    }
    return Even;
}
// Chance for the garden, from 0 to 1. Which names the thing and Key what is asked about it.
// The answer never changes and nothing is rolled in the kiln, so the glazes of the house
// come out as they always did.
static double Toss(int Which,int Key)
{
    return FMath::Frac(sin(Which*12.9898+Key*78.233+1.7)*43758.5453);
}
static double Toss(int Which,int Key,double Least,double Most)
{
    return FMath::Lerp(Least,Most,Toss(Which,Key));
}

/** A garden bed with the outline of the petals that are inlaid in the hall. U runs from its
    root, at the house, to its tip, and S from hem to hem as -1 to 1. */
struct FPetalBed
{
    Point Root,Tip;
    double Half,Sway;
    static double Full(double U)
    {
        return pow(FMath::Max(0.,sin(UE_DOUBLE_PI*pow(FMath::Clamp(U,0.,1.),1.22))),.72);
    }
    Point At(double U,double S) const
    {
        const Point Run=Tip-Root,Aside=Point(-Run.Y,Run.X).GetSafeNormal();
        return Root+Run*U+Aside*(Sway*sin(UE_DOUBLE_PI*U)+S*Half*Full(U));
    }
};
// How far a leaf swells between its side veins, from 0 to 1. It lies flat along
// the midrib, the veins and the hem, where gilt or a neighbour meets it.
static double Quilt(double U,double S,double Veins)
{
    const double Side=FMath::Abs(S);
    return FMath::Abs(sin(UE_DOUBLE_PI*Veins*(U-.3*Side)))*FMath::Min(1.,4.*Side)*(1.-Side*Side*Side*Side);
}
// Draws the columns of a leaf in towards its midrib, where the detail is.
static double Gather(double S){return S*(.5+.5*S*S);}
// The height of a raised midrib, from 1 on its crest to 0 on the blade.
static double Crease(double S){return FMath::Max(0.,1.-4.*FMath::Abs(S));}
static double Wash(double D,double Spread){return exp(-FMath::Square(D/Spread));}

// The whole lot as one frame, and a span mirrored onto either half of it.
const FSide Lot(V(0.,0.,0.),0.);
static FSpan Flip(double Side,double Near,double Far)
{
    return Side>0.?FSpan{Near,Far}:FSpan{-Far,-Near};
}
// Turns the axis of a lathe from Z to X, so a round lies flat on a wall.
const Q Upright(.5,.5,.5,.5);
// The ends of a skin or a stem that are drawn in to a point: the first, the last or both.
// Such an end is a single corner with a fan round it, so nothing is squeezed shut there and
// light falls on it from one side.
constexpr int ShutFoot=1,ShutTip=2;

// The part of a convex outline on the near side of a line.
static TArray<Point> Cut(const TArray<Point>& Plan,Point Normal,double Limit)
{
    TArray<Point> Kept;
    for(int K=0;K<Plan.Num();++K)
    {
        const Point A=Plan[K],B=Plan[(K+1)%Plan.Num()];
        const double Before=(A|Normal)-Limit,After=(B|Normal)-Limit;
        if(Before<=0.)Kept.Add(A);
        if(Before*After<0.)Kept.Add(A+(B-A)*(Before/(Before-After)));
    }
    return Kept;
}

struct FGardener
{
    FNightBuild Kit;
    const bool Ornate;
    FRandomStream Kiln;

    // Panels that carry something built later. The hall's half floors list the
    // +Y one first. The bath wing counts from its far -Y end.
    int Ribs[8]={},Walls[8]={},Lights[8]={},Lofts[2]={},Balconies[2]={};
    int RearRoom=0,RearWell=0,RearDeck=0,SouthWall=0,PondWall=0,DoorWall=0,GardenWall=0,Column=0;
    int RoomFloors[2]={},Decks[2]={},Gables[2]={},Fronts[2]={},RoomRear=0;
    // The paving of the footpath. All of the garden on the ground is drawn on it as well, so
    // that no panel is added and nothing there can stop a foot or a shot.
    int Forecourt=0;

    FGardener(FNightLandscape& Site,V Origin,double Yaw)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Kiln(72019){}

    // Panels and collision. These run on every machine.
    int Make(Part Kind,std::initializer_list<int> Under,int Strength=0);
    void Solid(int Id,const FSide& F,FSpan X,FSpan Y,FSpan Z,const Glaze& Paint);
    void Body(int Id,const FSide& F,FSpan X,FSpan Y,FSpan Z);
    void Bar(int Id,V From,V To,double Wide,double Deep);
    void Backing(int Id,V A,V B,V D,V E,double Thick,double Sink=0.);
    void Rail(int Id,V From,V To);
    void Banister(int Id,V From,V To,V Aside);

    // Art. All of it does nothing on a headless server.
    void Trim(int Id,const FSide& F,FSpan X,FSpan Y,FSpan Z,const Glaze& Paint);
    void Beam(int Id,V From,V To,double Wide,double Deep,const Glaze& Paint);
    void Spar(int Id,V From,V To,double Wide,double Deep,const Glaze& Paint);
    void Coping(int Id,const FSide& F,FSpan X,FSpan Y,FSpan Z,const Glaze& Paint);
    void Face(int Id,V A,V B,V D,V E,const Glaze& Paint);
    void Turned(int Id,V Foot,double Lo,double Hi,double R0,double R1,const Glaze& Paint,int Steps,Q Pose=Q::Identity);
    void Spun(Reef::FReefMesh& Mesh,V Foot,Q Pose,std::initializer_list<FRim> Outline,int Sides,double Flute=0.);
    void Spun(int Id,V Foot,Q Pose,std::initializer_list<FRim> Outline,int Sides,double Flute=0.);
    void Thrown(int Id,V Foot,std::initializer_list<FRim> Outline,int Sides);
    void Disc(int Id,V Middle,V Normal,double Radius,const Glaze& Paint,int Steps);
    void Ball(int Id,V Middle,V Size,const Glaze& Paint,int Steps,Q Pose=Q::Identity);
    void Roundel(int Id,V Middle,V Way,double Radius,double Eye,const Glaze& Dish,const Glaze& Boss,int Sides);
    void Lotus(int Id,V Foot,double Radius,double Tall,const Glaze& Low,const Glaze& High);
    void Crock(int Id,V Foot,double Narrow,double Wide,double Tall,const Glaze& Paint);
    void Bent(int Id,const TArray<FGirth>& Marks,V Side,int Sides,int Steps=1);
    void Bail(int Id,V Middle,V Across,V Reach,double Gauge,int Sides);
    void Mouth(int Id,V End,V Way,double Radius,const Glaze& Paint,int Sides);
    void WateringCan(int Id,V Foot,V Ahead);
    void Teapot(int Id,V Foot,V Ahead,const Glaze& Paint);
    void TeaBowl(int Id,V Foot,const Glaze& Paint);
    void Clog(int Id,V Foot);
    void Flagstone(int Id,V Foot,double Radius,double Tall,double Spin,const Glaze& Top,const Glaze& Flank);
    void Bow(int Id,const TArray<V>& Path,V Side,double Under,double Over,double Wide,const Glaze& Paint);
    void Moulding(int Id,const TArray<V>& Path,V Side,double Under,double Over,double Wide,const Glaze& Paint);
    void Stem(int Id,const TArray<V>& Path,double R0,double R1,const Glaze& Paint,int Sides=6);
    void Stem(int Id,const TArray<V>& Path,double R0,double R1,const Glaze& Low,const Glaze& High,int Sides,int Shut=0);
    void Fan(int Id,const TArray<Point>& Plan,double Up,const Glaze& Paint);
    void Boards(int Id,const TArray<Point>& Plan,double Top,double Thick,double Angle,const Glaze& Paint);
    void Leaf(int Id,V From,V Tip,V Flat,double Wide,const Glaze& Paint);
    void Blossom(int Id,V Where,V Look,double Size,const Glaze& Paint,double Spin);
    void Vine(int Id,const TArray<V>& Path,double Girth,V Away,double Size,int Every);
    void Lantern(int Id,V Hook,double Cord,double Radius);
    void Tassel(int Id,V Knot,V Across,double Drop,double Wide,const Glaze& Paint,double Give);
    template<class TForm,class TTone> void Sheet(Reef::FReefMesh& Mesh,int Rows,int Cols,TForm Form,TTone Tone,int Shut=0);
    template<class TKnot> void Weave(Reef::FReefMesh& Mesh,int Rows,int Cols,bool Over,TKnot Knot,int Shut=0);
    void Stitch(Reef::FReefMesh& Mesh,int Below,int Here,int Cols,bool Foot,bool Tip,bool Over);
    void Pin(Reef::FReefMesh& Mesh,const FKnot& Each);

    // Pieces of wall. Openings have solid jambs, a sill and a head.
    void Pane(int Id,const FSide& F,double X,FSpan Y,FSpan Foot,FSpan Head,const Glaze& Near,const Glaze& Far);
    void Dado(int Id,const FSide& F,FSpan Y);
    void Braces(int Id,const FSide& F,double Half,double Head,double Size);
    void Fanlight(int Id,const FSide& F,bool Painted);
    void Lancets(int Id,const FSide& F);
    void Portal(int Id,const FSide& F,double Half,double Head);
    void Casement(int Id,const FSide& F,FSpan Z,double Half,double Sill,double Head);
    void Sepal(int Id,const FSide& F);
    void RainChain(int Id,V Tip,double Drop);
    void Wreath(int Id,const FSide& F);
    void Bubbles(int Id,const FSide& F,double Y,double Z);
    void Porthole(int Id,const FSide& F,std::initializer_list<FLight> Cluster);
    void BathWall(int Id,const FSide& F,FSpan Y,double Top);
    void Gable(int Id,const FSide& F);

    // The house, in the order it is built.
    void Paths();
    void RaiseRibs();
    void GroundStorey();
    void Mezzanine();
    void UpperStorey();
    void Gallery();
    void Petals();
    void Crown();
    void Hall();
    void BathWalls();
    void BathFloors();
    void BathRails();
    void ViewingRoom();
    void Roof();
    void BathHouse();
    void Bridge();
    void Koi(int Id,V Where,double Yaw,double Size,const Glaze& Skin,const Glaze& Saddle);
    void Pond();
    void Garden();
    void Routes();

    // The nursery and the planting round the house. All of it is art.
    double Earth(Point P) const;
    V Sown(Point P,double Up) const;
    void Strap(int Id,V Foot,V Way,double Long,double Wide,double Stand,const Glaze& Low,const Glaze& High);
    void Floret(int Id,V Where,V Look,double Size,const Glaze& Paint,double Spin);
    void Orchis(int Id,V Foot,double Grown,int Which,const Glaze& Flower);
    void Iris(int Id,V Foot,double Size,int Which,bool Flower);
    void Hosta(int Id,V Foot,double Size,int Which,const Glaze& Low,const Glaze& High);
    void Hummock(int Id,Point Middle,V Size,double Turn,int Which,const Glaze& Low,const Glaze& High,int Sides=12);
    void Culm(int Id,V From,V To,double Girth,int Joints,const Glaze& Paint);
    void Dipper(int Id,V Foot,V Way,double Rest);
    void Eddies(int Id,V Where,double First,double Gap,int Count);
    void Ripples(int Id,const TArray<V>& Line,double Side,double Tall,int Which);
    void Rill(int Id,const TArray<V>& Marks,V Lip,int Which);
    void Border(const FSide& F,FSpan Y,bool Herbs,int Which);
    void Nursery();
    void Washing();
    void Verges();
};

int FGardener::Make(Part Kind,std::initializer_list<int> Under,int Strength)
{
    const int Id=Kit.Panel(Kind,Strength);
    for(int Support:Under)Kit.RestOn(Id,Support);
    return Id;
}
void FGardener::Solid(int Id,const FSide& F,FSpan X,FSpan Y,FSpan Z,const Glaze& Paint)
{
    Kit.Solid(Id,F.At(X.Mid(),Y.Mid(),Z.Mid()),V(X.Half(),Y.Half(),Z.Half()),Paint,F.Turn);
}
void FGardener::Body(int Id,const FSide& F,FSpan X,FSpan Y,FSpan Z)
{
    Kit.Block(Id,F.At(X.Mid(),Y.Mid(),Z.Mid()),V(X.Half(),Y.Half(),Z.Half()),F.Turn);
}
void FGardener::Bar(int Id,V From,V To,double Wide,double Deep)
{
    Kit.Block(Id,(From+To)*.5,V((To-From).Size()*.5,Wide,Deep),Toward(To-From));
}

// One plate behind a curved skin. A to B is the low edge and D to E the high
// one, going round the rim. A to B runs left to right seen from outside.
void FGardener::Backing(int Id,V A,V B,V D,V E,double Thick,double Sink)
{
    const V Across=(B-A+D-E)*.5,Climb=(E-A+D-B)*.5;
    const Q Pose=FRotationMatrix::MakeFromXZ(Across,Across^Climb).ToQuat();
    Kit.Block(Id,(A+B+D+E)*.25-Pose.GetAxisZ()*(Thick*.5+Sink),V(Across.Size()*.5,Climb.Size()*.5,Thick*.5),Pose);
}

void FGardener::Trim(int Id,const FSide& F,FSpan X,FSpan Y,FSpan Z,const Glaze& Paint)
{
    if(Ornate)Kit.Box(Id,F.At(X.Mid(),Y.Mid(),Z.Mid()),V(X.Half(),Y.Half(),Z.Half()),Paint,F.Turn);
}
void FGardener::Beam(int Id,V From,V To,double Wide,double Deep,const Glaze& Paint)
{
    if(Ornate)Kit.Box(Id,(From+To)*.5,V((To-From).Size()*.5,Wide,Deep),Paint,Toward(To-From));
}
// A beam that people touch or stand next to. Its long edges are eased.
void FGardener::Spar(int Id,V From,V To,double Wide,double Deep,const Glaze& Paint)
{
    Moulding(Id,{From,To},(V::UpVector^(To-From)).GetSafeNormal(),Deep,Deep,Wide,Paint);
}
// The same for a trim that runs along a wall.
void FGardener::Coping(int Id,const FSide& F,FSpan X,FSpan Y,FSpan Z,const Glaze& Paint)
{
    Spar(Id,F.At(X.Mid(),Y.Lo,Z.Mid()),F.At(X.Mid(),Y.Hi,Z.Mid()),X.Half(),Z.Half(),Paint);
}
void FGardener::Face(int Id,V A,V B,V D,V E,const Glaze& Paint)
{
    if(Ornate)Kit.Art(Id).Quad(Kit.At(A),Kit.At(B),Kit.At(D),Kit.At(E),Paint);
}
void FGardener::Turned(int Id,V Foot,double Lo,double Hi,double R0,double R1,const Glaze& Paint,int Steps,Q Pose)
{
    if(Ornate)Kit.Art(Id).Lathe(Kit.At(Foot),Lo,Hi,R0,R1,Paint,Steps,0.,Round,Kit.Turn(Pose));
}
// A turned piece with a curved outline, listed from its foot to its head. The
// rings share their corners, so light bends over a belly or a lip. A ring that
// is listed twice is a hard edge. With a flute every other spoke falls back by
// that share and lies in a little shade. Turned is still the one for stone and
// timber, because the engraver only lays grain around plain pairs of rings.
void FGardener::Spun(Reef::FReefMesh& Mesh,V Foot,Q Pose,std::initializer_list<FRim> Outline,int Sides,double Flute)
{
    const FRim* Rims=Outline.begin();
    const int Count=int(Outline.size());
    const V Origin=Kit.At(Foot);
    const Q World=Kit.Turn(Pose);
    const V Up=World.GetAxisZ();
    auto Broken=[Rims](int J){return Rims[J].Reach==Rims[J+1].Reach && Rims[J].Rise==Rims[J+1].Rise;};
    int Below=0;
    for(int J=0;J<Count;++J)
    {
        // The outline bends on through a ring, unless it ends or breaks there.
        const bool Joined=J>0 && !Broken(J-1);
        const FRim& Here=Rims[J];
        const FRim& Prior=Rims[Joined?J-1:J];
        const FRim& After=Rims[J+1<Count && !Broken(J)?J+1:J];
        const double Upward=After.Rise-Prior.Rise,Inward=Prior.Reach-After.Reach;
        const bool Pole=Here.Reach<=0.;
        const int First=Mesh.P.Num();
        for(int K=0;K<(Pole?1:Sides);++K)
        {
            const double Angle=K*Round/Sides,Fold=K%2?Flute:0.;
            const V Spoke=World.RotateVector(V(cos(Angle),sin(Angle),0.));
            const V Out=Pole?Up*FMath::Sign(Inward):Spoke*Upward+Up*Inward;
            Mesh.Vertex(Origin+Spoke*(Here.Reach*(1.-Fold))+Up*Here.Rise,Out.GetSafeNormal(),Shade(Here.Coat,1.-3.*Fold));
        }
        if(Joined)
        {
            const bool Shut=Prior.Reach<=0.;
            for(int K=0;K<Sides;++K)
            {
                const int Next=(K+1)%Sides;
                if(!Shut)Mesh.Tri(Below+K,Pole?First:First+Next,Below+Next);
                if(!Pole)Mesh.Tri(Shut?Below:Below+K,First+K,First+Next);
            }
        }
        Below=First;
    }
}
void FGardener::Spun(int Id,V Foot,Q Pose,std::initializer_list<FRim> Outline,int Sides,double Flute)
{
    if(Ornate)Spun(Kit.Art(Id),Foot,Pose,Outline,Sides,Flute);
}
void FGardener::Disc(int Id,V Middle,V Normal,double Radius,const Glaze& Paint,int Steps)
{
    Turned(Id,Middle,0.,0.,Radius,0.,Paint,Steps,Q::FindBetweenNormals(V::UpVector,Normal));
}
void FGardener::Ball(int Id,V Middle,V Size,const Glaze& Paint,int Steps,Q Pose)
{
    if(Ornate)Kit.Art(Id).Globe(Kit.At(Middle),Size,Paint,Steps,Kit.Turn(Pose));
}
// A glazed roundel: a soft rim, a shallow dish and a domed eye. Middle lies just
// proud of a wall and Way points out of it. The rim starts below the surface.
void FGardener::Roundel(int Id,V Middle,V Way,double Radius,double Eye,const Glaze& Dish,const Glaze& Boss,int Sides)
{
    Spun(Id,Middle,Q::FindBetweenNormals(V::UpVector,Way),{{Radius,-.8,Shade(Dish,.68)},{.96*Radius,1.5,Shade(Dish,1.14)},
        {.83*Radius,.9,Shade(Dish,.86)},{Eye,.6,Dish},{Eye,.6,Shade(Boss,.72)},{.74*Eye,2.2,Boss},{0.,3.,Shade(Boss,1.12)}},Sides);
}
// A closed lotus bud. Its petals overlap, so every other spoke falls back.
void FGardener::Lotus(int Id,V Foot,double Radius,double Tall,const Glaze& Low,const Glaze& High)
{
    if(!Ornate)return;
    if(Radius>18.)
    {
        // The two newels and the chimney have an inner bud enclosed by
        // overlapping lobes. Their bent tips show above the rest of the cup.
        Spun(Id,Foot,Q::Identity,{{.36*Radius,-1.,Shade(Low,.65)},{.63*Radius,.1*Tall,Low},
            {.8*Radius,.31*Tall,Low},{.79*Radius,.46*Tall,Blend(Low,High,.44)},
            {.61*Radius,.68*Tall,Blend(Low,High,.65)},{.36*Radius,.856*Tall,High},
            {.14*Radius,.956*Tall,Blend(High,Pearl,.45)},{0.,Tall,Pearl}},24,.036);
        for(int N=0;N<5;++N)
        {
            Sheet(Kit.Art(Id),11,6,[&](double U,double W)
            {
                const double S=1.-2.*W,A=UE_DOUBLE_PI*U,Arch=sin(A);
                const double Turn=Round*N/5.+U*.22+.736*S*pow(Arch,.58);
                const double Lift=.74+.045*cos(N*2.);
                const double Reach=.36+.24*U+.555*Arch-.09*S*S*Arch;
                return Foot+V(cos(Turn)*Radius*Reach,sin(Turn)*Radius*Reach,
                    Tall*(.016+U*Lift+.038*Arch*S*S));
            },[&](double U,double W)
            {
                const double S=2.*W-1.;
                return Shade(Blend(Low,High,.12+.8*U+.21*S*S),.81+.18*U+.09*Crease(S)+.08*S);
            },ShutFoot|ShutTip);
        }
        return;
    }
    Spun(Id,Foot,Q::Identity,{{.42*Radius,0.,Shade(Low,.72)},{.86*Radius,.15*Tall,Low},{Radius,.35*Tall,Blend(Low,High,.3)},
        {.82*Radius,.6*Tall,Blend(Low,High,.7)},{.4*Radius,.85*Tall,High},{0.,Tall,Shade(High,1.08)}},Radius>18.?16:12,.045);
}
// A glazed flower pot on a bare clay foot. Its glaze gathers at the bottom and runs thin
// over the rolled lip. Soil fills it to just below that, and the wall goes on under it.
void FGardener::Crock(int Id,V Foot,double Narrow,double Wide,double Tall,const Glaze& Paint)
{
    const int Sides=Wide>16.?18:16;
    const double Line=.08*Tall;
    const Glaze Flank=Glossy(Paint),Edge=Worn(Paint,.45);
    Thrown(Id,Foot,{{.93*Narrow,0.,Shade(Biscuit,.72)},{Narrow,Line,Biscuit},
        {Narrow,Line,Shade(Paint,.66)},{.53*(Narrow+Wide),.42*Tall,Flank},{.965*Wide,.815*Tall,Shade(Flank,.84)},{1.06*Wide,.89*Tall,Paint},
        {1.03*Wide,Tall,Edge},{.95*Wide,.985*Tall,Shade(Edge,1.06)},{.9*Wide,.83*Tall,Shade(Paint,.6)}},Sides);
    Spun(Id,Foot,Q::Identity,{{.93*Wide,.84*Tall,Soil},{0.,.89*Tall,Shade(Soil,1.15)}},Sides);
}

// A handle, a spout or a strap, bent in one plane that Side is square to. Every mark along it
// has a girth of its own, so it can flare where it is joined on and swell where a hand closes
// round it. A mark without any breadth shuts an end. An end that is left open belongs inside
// whatever it is joined to. With more steps it also curves from one mark to the next.
void FGardener::Bent(int Id,const TArray<FGirth>& Marks,V Side,int Sides,int Steps)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const int Final=Marks.Num()-1,Last=Final*Steps;
    const V Flank=Side.GetSafeNormal();
    auto Curve=[](const auto& A,const auto& B,const auto& D,const auto& E,double T)
    {
        return (B*2.+(D-A)*T+(A*2.-B*5.+D*4.-E)*(T*T)+(B*3.-A-D*3.+E)*(T*T*T))*.5;
    };
    auto On=[&](int J)
    {
        const int K=FMath::Min(J/Steps,Final-1);
        const double T=double(J)/Steps-K;
        const FGirth& A=Marks[FMath::Max(0,K-1)];
        const FGirth& B=Marks[K];
        const FGirth& D=Marks[K+1];
        const FGirth& E=Marks[FMath::Min(Final,K+2)];
        return FGirth{Curve(A.Spot,B.Spot,D.Spot,E.Spot,T),FMath::Max(0.,Curve(A.Wide,B.Wide,D.Wide,E.Wide,T)),
            FMath::Max(0.,Curve(A.Deep,B.Deep,D.Deep,E.Deep,T)),Blend(B.Coat,D.Coat,T)};
    };
    int Below=0;
    bool Shut=false;
    for(int J=0;J<=Last;++J)
    {
        const FGirth Here=On(J),Prior=On(FMath::Max(0,J-1)),After=On(FMath::Min(Last,J+1));
        const V Way=After.Spot-Prior.Spot,Run=Way.GetSafeNormal(),Over=(Run^Flank).GetSafeNormal();
        const double Far=FMath::Max(.01,Way.Size()),Spread=(After.Wide-Prior.Wide)/Far,Swell=(After.Deep-Prior.Deep)/Far;
        const bool Pole=Here.Wide<.01;
        const int First=Mesh.P.Num();
        for(int K=0;K<(Pole?1:Sides);++K)
        {
            const double Angle=K*Round/Sides,X=cos(Angle),Y=sin(Angle);
            V Out=J?Run:-Run;
            if(!Pole)
            {
                // Square to the oval, and tipped back by as much as it widens on its way.
                Out=(Flank*(X*Here.Deep)+Over*(Y*Here.Wide)).GetSafeNormal();
                Out-=Run*((Flank*(X*Spread)+Over*(Y*Swell))|Out);
            }
            Pin(Mesh,FKnot{Here.Spot+Flank*(X*Here.Wide)+Over*(Y*Here.Deep),Out,Here.Coat});
        }
        for(int K=0;J>0 && K<Sides;++K)
        {
            const int Next=(K+1)%Sides;
            if(!Shut)Mesh.Tri(Below+K,Pole?First:First+K,Below+Next);
            if(!Pole)Mesh.Tri(First+Next,Shut?Below:Below+Next,First+K);
        }
        Below=First;
        Shut=Pole;
    }
}
// A gilt handle that turns in two beads. Across runs from its middle to one of them and Reach
// to its crown, so it stands or hangs as that points. A lacquered sleeve lies where a hand goes.
void FGardener::Bail(int Id,V Middle,V Across,V Reach,double Gauge,int Sides)
{
    // How far round each mark lies, by shares of the half turn, and how thick it is.
    struct FMark{double Turn,Size;};
    static constexpr FMark Marks[]={{-.035,0.},{0.,2.},{.05,1.},{.15,1.},{.255,1.},{.35,1.},{.363,1.75},{.5,1.95},
        {.637,1.75},{.65,1.},{.745,1.},{.85,1.},{.95,1.},{1.,2.},{1.035,0.}};
    TArray<FGirth> Line;
    for(const FMark& Mark:Marks)
    {
        const double Angle=UE_DOUBLE_PI*Mark.Turn,Thick=Gauge*Mark.Size;
        Line.Add(FGirth{Middle+Across*cos(Angle)+Reach*sin(Angle),Thick,Thick,FMath::Abs(Mark.Turn-.5)<.14?Plum:Gilt});
    }
    Bent(Id,Line,Across^Reach,Sides);
}
// The open end of a spout: a rolled lip and a throat that goes into the dark. End is the middle
// of the opening and Way is where it pours. It starts out of sight within the spout.
void FGardener::Mouth(int Id,V End,V Way,double Radius,const Glaze& Paint,int Sides)
{
    const Glaze Dark=Shade(Paint,.18);
    Spun(Id,End,Q::FindBetweenNormals(V::UpVector,Way.GetSafeNormal()),{{.96*Radius,-.7*Radius,Paint},{1.14*Radius,0.,Paint},
        {1.1*Radius,.3*Radius,Shade(Paint,1.14)},{.8*Radius,.2*Radius,Shade(Paint,.6)},{.72*Radius,-.7*Radius,Dark},{0.,-.9*Radius,Dark}},Sides);
}

// The gardener's own watering can. Ahead is where it pours. A hood over the front of the mouth
// holds the water back when it is tipped, and a stay keeps the long spout from working loose.
// One handle runs from the hood right over to the belly, so it is carried by the top and
// poured by the tail.
void FGardener::WateringCan(int Id,V Foot,V Ahead)
{
    if(!Ornate)return;
    const V Side=V::UpVector^Ahead;
    const Glaze Lit=Shade(Gilt,1.1),Dim=Shade(Gilt,.74);
    auto On=[&](double Fore,double Rise){return Foot+Ahead*Fore+V(0.,0.,Rise);};
    // A rolled foot, a full belly and a bead round the mouth, then down the inside to the water.
    Spun(Id,Foot,Q::Identity,{{13.4,0.,Shade(Gilt,.6)},{14.8,.9,Shade(Gilt,.88)},{14.7,2.5,Gilt},{13.9,3.6,Dim},{15.1,8.4,Gilt},{14.9,13.2,Shade(Gilt,1.06)},
        {13.2,18.8,Gilt},{11.5,22.4,Dim},{12.3,23.4,Gilt},{12.7,24.7,Lit},{11.9,25.7,Lit},{10.9,25.,Dim},{11.3,19.4,Shade(Gilt,.36)}},16);
    Disc(Id,On(0.,21.),V::UpVector,11.3,Pool,16);
    // U climbs from the rim to the brow of the hood, and W goes from one side to the other.
    auto Hood=[&](double U,double W)
    {
        const double A=1.36*(1.-2.*W),Arch=cos(1.155*A),Puff=8.8*U*(1.-U)*Arch;
        return Foot+Ahead*(FMath::Lerp(12.1*cos(A),1.4+cos(A),U)+.7*Puff)+Side*(FMath::Lerp(12.1,11.55,U)*sin(A))
            +V(0.,0.,FMath::Lerp(25.4,25.9+5.*Arch,U)+.72*Puff);
    };
    Sheet(Kit.Art(Id),3,10,Hood,[](double U,double){return Shade(Gilt,.84+.3*U);});
    TArray<V> Brow;
    for(int K=0;K<=8;++K)Brow.Add(Hood(1.,K/8.));
    Stem(Id,Brow,.8,.8,Lit,5);
    // The spout spreads out where it is let into the belly.
    Bent(Id,{{On(10.2,5.6),5.6,5.2,Dim},{On(14.4,7.4),4.3,4.1,Shade(Gilt,.9)},{On(19.4,12.4),2.9,2.9,Gilt},{On(23.4,20.4),2.3,2.3,Gilt},
        {On(26.2,29.),2.,2.,Gilt}},Side,9,2);
    Bent(Id,{{On(22.2,17.8),.7,.7,Dim},{On(17.2,22.),.8,.8,Gilt},{On(12.,23.8),.7,.7,Dim}},Side,5,2);
    // It ends in a pierced head that looks up a little, so that the water comes down softly.
    const V Look=(Ahead*.64+V(0.,0.,.768)).GetSafeNormal(),Head=On(26.6,29.8);
    Spun(Id,Head,Q::FindBetweenNormals(V::UpVector,Look),{{1.9,-1.6,Dim},{2.2,.2,Gilt},{4.2,3.2,Gilt},{5.1,4.8,Shade(Gilt,1.06)},{5.2,5.7,Lit},{4.7,6.2,Gilt},
        {4.7,6.2,Shade(Gilt,.66)},{0.,6.9,Shade(Gilt,.9)}},12);
    for(int K=0;K<7;++K)
    {
        const double Angle=K*Round/6.,Reach=K<6?2.7:0.;
        Disc(Id,Head+(Side*cos(Angle)+(Look^Side)*sin(Angle))*Reach+Look*(7.06-.15*Reach),Look,.5,Shade(Plum,.4),5);
    }
    // The handle is broad at both joints, slim between them and thickest in its sleeve. Its
    // tail lies flat along the belly and runs out in a point.
    Bent(Id,{{On(8.,29.3),2.9,1.7,Dim},{On(9.,30.9),2.3,1.35,Gilt},{On(9.7,33.2),1.6,1.05,Gilt},{On(9.,36.),1.4,.95,Gilt},{On(6.4,38.4),1.4,.95,Lit},
        {On(3.6,39.6),1.4,.95,Lit},{On(2.9,39.8),1.95,1.5,Plum},{On(-1.6,40.5),2.15,1.65,Shade(Plum,1.2)},{On(-6.4,40.),2.15,1.65,Shade(Plum,1.2)},
        {On(-10.9,38.),1.95,1.5,Plum},{On(-11.5,37.6),1.4,.95,Lit},{On(-15.6,33.8),1.4,.95,Lit},{On(-18.7,28.4),1.4,.95,Gilt},{On(-19.9,22.2),1.4,.95,Gilt},
        {On(-19.,16.),1.5,1.,Gilt},{On(-16.7,11.2),1.9,1.05,Gilt},{On(-15.4,8.2),2.5,1.,Gilt},{On(-14.9,5.4),1.6,.7,Dim},{On(-14.5,3.9),0.,0.,Dim}},Side,7);
}
// A round-bellied teapot on a bare clay foot, with a gilt knob on its lid. Ahead is where it
// pours. The spout ends a little higher than the rim, or the pot could never be filled, and the
// handle stands well clear of the lid.
void FGardener::Teapot(int Id,V Foot,V Ahead,const Glaze& Paint)
{
    const V Side=V::UpVector^Ahead,Look=Ahead*.5+V(0.,0.,.866);
    const Glaze Flank=Glossy(Paint),Edge=Worn(Paint,.45),Dark=Shade(Paint,.42);
    auto On=[&](double Fore,double Rise){return Foot+Ahead*Fore+V(0.,0.,Rise);};
    Thrown(Id,Foot,{{7.2,0.,Shade(Biscuit,.72)},{7.5,1.3,Biscuit},
        {7.5,1.3,Shade(Paint,.66)},{11.6,5.,Flank},{14.,11.2,Flank},{13.7,15.6,Shade(Flank,1.06)},{11.4,19.4,Flank},{8.9,21.2,Shade(Flank,.8)},
        {9.2,22.4,Edge},{8.5,22.9,Shade(Edge,1.06)},{7.9,21.4,Dark}},18);
    // The lid sits down inside that rim, with a dark line all round it.
    Spun(Id,Foot,Q::Identity,{{7.2,22.,Dark},{8.3,23.1,Edge},{7.2,24.2,Flank},{4.2,25.6,Shade(Flank,1.08)},{2.2,26.,Shade(Flank,.84)}},16);
    Spun(Id,Foot,Q::Identity,{{2.3,25.6,Shade(Gilt,.7)},{1.4,26.9,Shade(Gilt,.84)},{2.9,28.3,Gilt},{2.7,29.8,Shade(Gilt,1.08)},{0.,30.5,Shade(Gilt,1.12)}},10);
    Bent(Id,{{On(9.6,7.4),5.,4.6,Shade(Flank,.8)},{On(14.2,9.2),3.9,3.7,Flank},{On(18.8,12.8),2.7,2.7,Flank},{On(22.2,18.4),2.,2.1,Flank},
        {On(25.6,24.4),1.75,1.8,Flank}},Side,9,2);
    Mouth(Id,On(25.8,24.8),Look,1.8,Flank,9);
    Bail(Id,On(0.,19.6),Ahead*11.6,V(0.,0.,21.),.8,6);
}
// A tea bowl, poured full, on a saucer of dark lacquer. The glaze has worn off its lip.
void FGardener::TeaBowl(int Id,V Foot,const Glaze& Paint)
{
    const V Seat=Foot+V(0.,0.,.7);
    const Glaze Flank=Glossy(Paint),Edge=Worn(Paint,.45);
    Spun(Id,Foot,Q::Identity,{{4.2,0.,Shade(Plum,.7)},{8.2,1.5,Plum},{8.1,2.1,Shade(Plum,1.5)},{3.2,.7,Shade(Plum,.86)}},14);
    Thrown(Id,Seat,{{3.3,0.,Shade(Biscuit,.72)},{3.5,1.1,Biscuit},
        {3.5,1.1,Shade(Flank,.7)},{5.5,3.2,Flank},{6.5,7.,Flank},{6.7,8.6,Edge},{6.2,8.9,Shade(Edge,1.06)},{5.7,6.,Shade(Paint,.6)}},14);
    Spun(Id,Seat,Q::Identity,{{5.95,6.7,Shade(Throat,.66)},{0.,6.7,Throat}},14);
}
// A wooden clog on two teeth, with a silk thong. Its toe points along X. The top is one flat
// face, so that it still gets its grain.
void FGardener::Clog(int Id,V Foot)
{
    if(!Ornate)return;
    constexpr int Corners=12;
    TArray<Point> Sole;
    for(int K=0;K<Corners;++K)
    {
        const double Angle=(K+.5)*Round/Corners,X=cos(Angle),Y=sin(Angle);
        Sole.Add(Point(Foot.X+11.4*FMath::Sign(X)*pow(FMath::Abs(X),.45),Foot.Y+4.9*FMath::Sign(Y)*pow(FMath::Abs(Y),.6)));
    }
    Fan(Id,Sole,Foot.Z+6.3,Umber);
    for(int K=0;K<Corners;++K)
    {
        const V A(Sole[K],Foot.Z+4.4),B(Sole[(K+1)%Corners],Foot.Z+4.4),Thick(0.,0.,1.9);
        Face(Id,A,B,B+Thick,A+Thick,Shade(Umber,.84));
    }
    for(double X:{-5.4,5.})
        Trim(Id,Lot,{Foot.X+X-1.2,Foot.X+X+1.2},{Foot.Y-4.3,Foot.Y+4.3},{Foot.Z,Foot.Z+4.5},Shade(Umber,.76));
    // Both straps come up out of one hole at the toes and go down beside the heel.
    for(int S:{-1,1})
        Bent(Id,{{Foot+V(6.2,0.,5.8),.7,.5,Shade(Tendril,.7)},{Foot+V(5.2,S*.7,8.8),.8,.5,Tendril},{Foot+V(2.2,S*2.4,9.9),1.1,.5,Shade(Tendril,1.1)},
            {Foot+V(-1.2,S*3.8,8.8),1.1,.5,Tendril},{Foot+V(-3.2,S*4.3,6.),.8,.5,Shade(Tendril,.7)}},V(.424*S,.905,0.),4);
}
// A worn flag, not quite round. The top stays flat and the flank is made of
// plain pairs, so the engraver can still lay stone on both.
void FGardener::Flagstone(int Id,V Foot,double Radius,double Tall,double Spin,const Glaze& Top,const Glaze& Flank)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    constexpr int Sides=16;
    auto Rim=[&](int K)
    {
        const double Angle=Spin+K*Round/Sides;
        return V(cos(Angle),sin(Angle),0.)*(Radius*(1.+.04*sin(3.*Angle+Spin)+.03*sin(5.*Angle-2.*Spin)));
    };
    const V Head=Foot+V(0.,0.,Tall);
    const int Middle=Mesh.P.Num();
    Mesh.Vertex(Kit.At(Head),V::UpVector,Top);
    for(int K=0;K<Sides;++K)Mesh.Vertex(Kit.At(Head+Rim(K)),V::UpVector,Top);
    for(int K=0;K<Sides;++K)Mesh.Tri(Middle,Middle+1+(K+1)%Sides,Middle+1+K);
    if(Tall<=0.)return;
    const int First=Mesh.P.Num();
    for(int K=0;K<=Sides;++K)
    {
        const V Spoke=Rim(K%Sides).GetSafeNormal(),Out=Kit.Heading.RotateVector((Spoke*Tall+V(0.,0.,3.)).GetSafeNormal());
        Mesh.Vertex(Kit.At(Foot+Rim(K%Sides)+Spoke*3.),Out,Flank);
        Mesh.Vertex(Kit.At(Head+Rim(K%Sides)),Out,Flank);
        if(!K)continue;
        const int Here=First+K*2-2;
        Mesh.Tri(Here,Here+3,Here+2);
        Mesh.Tri(Here,Here+1,Here+3);
    }
}

// A bent timber of constant section. The path lies in the plane square to
// Side, and its upper face looks along Run^Side.
void FGardener::Bow(int Id,const TArray<V>& Path,V Side,double Under,double Over,double Wide,const Glaze& Paint)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const int Base=Mesh.P.Num(),Last=Path.Num()-1;
    const V Flank=Kit.Heading.RotateVector(Side);
    V Ends[2][4];
    for(int J=0;J<=Last;++J)
    {
        const V Run=Kit.Heading.RotateVector((Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal());
        const V Top=Run^Flank,Middle=Kit.At(Path[J]);
        const V Corner[]={Middle+Top*Over-Flank*Wide,Middle+Top*Over+Flank*Wide,
                          Middle-Top*Under+Flank*Wide,Middle-Top*Under-Flank*Wide};
        const V Out[]={Top,Flank,-Top,-Flank};
        for(int K=0;K<4;++K)
        {
            Mesh.Vertex(Corner[K],Out[K],Paint);
            Mesh.Vertex(Corner[(K+1)%4],Out[K],Paint);
            if(!J)Ends[0][K]=Corner[K];
            if(J==Last)Ends[1][K]=Corner[K];
            if(!J)continue;
            const int A=Base+(J-1)*8+K*2;
            Mesh.Tri(A,A+1,A+8);
            Mesh.Tri(A+9,A+8,A+1);
        }
    }
    for(const auto& End:Ends)Mesh.Quad(End[0],End[1],End[2],End[3],Paint);
}

// A bar like that one for timber and gilt, with eased edges. The path and the
// faces lie the same way. Stone keeps to Bow, whose corners come in the plain
// pairs that the engraver needs. Here the list starts within an edge, so that
// it never takes a painted timber for a lathe.
void FGardener::Moulding(int Id,const TArray<V>& Path,V Side,double Under,double Over,double Wide,const Glaze& Paint)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const int Base=Mesh.P.Num(),Last=Path.Num()-1;
    const V Flank=Kit.Heading.RotateVector(Side);
    // Two corners stand at every edge and light turns between them. A slender
    // bar is too fine for that and keeps its edges crisp.
    const double Slim=FMath::Min(2.*Wide,Under+Over);
    const bool Eased=Slim>6.;
    const double Ease=Eased?FMath::Min(2.2,.2*Slim):0.;
    const double Along[]={-Wide,Ease-Wide,Wide-Ease,Wide,Wide,Wide-Ease,Ease-Wide,-Wide};
    const double Rise[]={Over-Ease,Over,Over,Over-Ease,Ease-Under,-Under,-Under,Ease-Under};
    for(int J=0;J<=Last;++J)
    {
        const V Run=Kit.Heading.RotateVector((Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal());
        const V Top=Run^Flank,Middle=Kit.At(Path[J]);
        const V Out[]={-Flank,Top,Top,Flank,Flank,-Top,-Top,-Flank};
        for(int K=0;K<8;++K)
        {
            Mesh.Vertex(Middle+Flank*Along[K]+Top*Rise[K],Out[K],Paint);
            // Even ones are the edges.
            if(!J || (!Eased && K%2==0))continue;
            const int A=Base+(J-1)*8+K,B=Base+(J-1)*8+(K+1)%8;
            Mesh.Tri(A,B,A+8);
            Mesh.Tri(B+8,A+8,B);
        }
    }
    for(int End:{0,Last})
    {
        // The section is listed as it is seen from the foot of the path. On a slender bar
        // both corners of an edge are the same one, and the cap takes only the first.
        const int Cap=Mesh.P.Num(),Flip=End?0:1,Stride=Eased?1:2;
        const V Out=Kit.Heading.RotateVector((End?Path[Last]-Path[Last-1]:Path[0]-Path[1]).GetSafeNormal());
        for(int K=0;K<8;K+=Stride)
        {
            const V Corner=Mesh.P[Base+End*8+K];
            Mesh.Vertex(Corner,Out,Paint);
        }
        for(int K=1;K+1<8/Stride;++K)Mesh.Tri(Cap,Cap+K+Flip,Cap+K+1-Flip);
    }
}

// A round stem along any path. The ring is carried along without twisting.
void FGardener::Stem(int Id,const TArray<V>& Path,double R0,double R1,const Glaze& Paint,int Sides)
{
    Stem(Id,Path,R0,R1,Paint,Paint,Sides);
}
// The same, washed from one glaze at its foot to another at its tip. An end that is shut is
// rounded off in a blunt bud. An open one belongs inside whatever it grows from.
void FGardener::Stem(int Id,const TArray<V>& Path,double R0,double R1,const Glaze& Low,const Glaze& High,int Sides,int Shut)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const int Base=Mesh.P.Num(),Last=Path.Num()-1;
    V Side=V::ZeroVector;
    for(int J=0;J<=Last;++J)
    {
        const V Run=(Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal();
        if(J)Side=(Side-Run*(Side|Run)).GetSafeNormal();
        else Side=(Run^(FMath::Abs(Run.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
        const V Over=Run^Side;
        const double Girth=FMath::Lerp(R0,R1,double(J)/Last);
        const Glaze Paint=Blend(Low,High,double(J)/Last);
        for(int K=0;K<Sides;++K)
        {
            const double Angle=K*Round/Sides;
            const V Out=Side*cos(Angle)+Over*sin(Angle);
            Mesh.Vertex(Kit.At(Path[J]+Out*Girth),Kit.Heading.RotateVector(Out),Paint);
            if(!J)continue;
            const int A=Base+(J-1)*Sides+K,B=Base+(J-1)*Sides+(K+1)%Sides;
            Mesh.Tri(A,A+Sides,B);
            Mesh.Tri(B+Sides,B,A+Sides);
        }
    }
    for(int End:{0,1})
    {
        if(!(Shut&(End?ShutTip:ShutFoot)))continue;
        const V Out=(End?Path[Last]-Path[Last-1]:Path[0]-Path[1]).GetSafeNormal();
        const int Ring=Base+(End?Last*Sides:0),Pole=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Path[End?Last:0]+Out*(End?R1:R0)),Kit.Heading.RotateVector(Out),End?High:Low);
        for(int K=0;K<Sides;++K)
        {
            const int Next=(K+1)%Sides;
            Mesh.Tri(Pole,Ring+(End?Next:K),Ring+(End?K:Next));
        }
    }
}

void FGardener::Fan(int Id,const TArray<Point>& Plan,double Up,const Glaze& Paint)
{
    if(!Ornate || Plan.Num()<3)return;
    auto& Mesh=Kit.Art(Id);
    const int Base=Mesh.P.Num();
    double Area=0.;
    for(int K=0;K<Plan.Num();++K)
    {
        Area+=Plan[K]^Plan[(K+1)%Plan.Num()];
        Mesh.Vertex(Kit.At(V(Plan[K],Up)),V::UpVector,Paint);
    }
    // Wound to match the upward normal, whichever way the outline goes.
    for(int K=2;K<Plan.Num();++K)
        Mesh.Tri(Base,Area>0.?Base+K:Base+K-1,Area>0.?Base+K-1:Base+K);
}

// A boarded slab of any convex outline. Its collision is added separately.
void FGardener::Boards(int Id,const TArray<Point>& Plan,double Top,double Thick,double Angle,const Glaze& Paint)
{
    if(!Ornate)return;
    const Point Step(cos(Angle),sin(Angle));
    double Lo=DBL_MAX,Hi=-DBL_MAX;
    for(int K=0;K<Plan.Num();++K)
    {
        const V A(Plan[K],Top),B(Plan[(K+1)%Plan.Num()],Top),Drop(0.,0.,Thick);
        Face(Id,A-Drop,B-Drop,B,A,Plum);
        Lo=FMath::Min(Lo,Plan[K]|Step);
        Hi=FMath::Max(Hi,Plan[K]|Step);
    }
    Fan(Id,Plan,Top-Thick,Umber);
    const int Count=FMath::Max(1,FMath::RoundToInt32((Hi-Lo)/52.));
    for(int K=0;K<Count;++K)
    {
        const double From=FMath::Lerp(Lo,Hi,double(K)/Count),To=FMath::Lerp(Lo,Hi,(K+1.)/Count);
        Fan(Id,Cut(Cut(Plan,Step,To),-Step,-From),Top,Shade(Paint,K%2?Kiln.FRandRange(.86f,.93f):Kiln.FRandRange(.98f,1.07f)));
    }
}

template<class TForm,class TTone>
void FGardener::Sheet(Reef::FReefMesh& Mesh,int Rows,int Cols,TForm Form,TTone Tone,int Shut)
{
    // A smooth sheet over the unit square, U along the rows and W across.
    constexpr double Tiny=.004;
    auto Look=[&](double U,double W)
    {
        const double U0=FMath::Clamp(U,.02,.98),W0=FMath::Clamp(W,.02,.98);
        const V Rise=Form(U0+Tiny,W0)-Form(U0-Tiny,W0),Run=Form(U0,W0+Tiny)-Form(U0,W0-Tiny);
        return (Rise^Run).GetSafeNormal();
    };
    int Below=0;
    for(int J=0;J<=Rows;++J)
    {
        const double U=double(J)/Rows;
        const bool Pole=(!J && (Shut&ShutFoot)) || (J==Rows && (Shut&ShutTip));
        const int First=Mesh.P.Num();
        if(Pole)
        {
            // A point takes the mean of the light on everything that runs up to it.
            V Mean=V::ZeroVector;
            for(int K=0;K<=Cols;++K)Mean+=Look(U,double(K)/Cols);
            Mesh.Vertex(Kit.At(Form(U,.5)),Kit.Heading.RotateVector(Mean.GetSafeNormal()),Tone(U,.5));
        }
        else for(int K=0;K<=Cols;++K)
        {
            const double W=double(K)/Cols;
            Mesh.Vertex(Kit.At(Form(U,W)),Kit.Heading.RotateVector(Look(U,W)),Tone(U,W));
        }
        if(J)Stitch(Mesh,Below,First,Cols,J==1 && (Shut&ShutFoot),Pole,false);
        Below=First;
    }
}
// A sheet whose recipe lights its own corners. It looks along dRow^dCol, or the
// other way if it is turned over, so that mirrored halves can share a recipe.
// For a shut end it is only asked about column 0.
template<class TKnot>
void FGardener::Weave(Reef::FReefMesh& Mesh,int Rows,int Cols,bool Over,TKnot Knot,int Shut)
{
    if(!Ornate)return;
    int Below=0;
    for(int J=0;J<=Rows;++J)
    {
        const bool Pole=(!J && (Shut&ShutFoot)) || (J==Rows && (Shut&ShutTip));
        const int First=Mesh.P.Num();
        for(int K=0;K<=(Pole?0:Cols);++K)Pin(Mesh,Knot(J,K));
        if(J)Stitch(Mesh,Below,First,Cols,J==1 && (Shut&ShutFoot),Pole,Over);
        Below=First;
    }
}
// Joins a row of a skin to the one before it. Foot and Tip say which of the two is a single
// corner, and then each cell between them is one face instead of two.
void FGardener::Stitch(Reef::FReefMesh& Mesh,int Below,int Here,int Cols,bool Foot,bool Tip,bool Over)
{
    for(int K=0;K<Cols;++K)
    {
        const int A=Foot?Below:Below+K,B=Foot?Below:Below+K+1,D=Tip?Here:Here+K,E=Tip?Here:Here+K+1;
        if(!Tip)Mesh.Tri(A,Over?D:E,Over?E:D);
        if(!Foot)Mesh.Tri(A,Over?E:B,Over?B:E);
    }
}
void FGardener::Pin(Reef::FReefMesh& Mesh,const FKnot& Each)
{
    Mesh.Vertex(Kit.At(Each.Spot),Kit.Heading.RotateVector(Each.Out.GetSafeNormal()),Each.Coat);
}
// A pot off the wheel, listed from its foot like Spun. Glaze rounds every edge, so light
// bends on through all of its rings. A ring that is listed twice only changes the glaze.
// There the upper one has run part of the way to the ring below, and is darker where it
// gathered. Small pots were dipped by hand, so the line only waves. On large ones it ends
// in tongues. No dice are rolled for that, it follows from where the pot stands.
void FGardener::Thrown(int Id,V Foot,std::initializer_list<FRim> Outline,int Sides)
{
    if(!Ornate)return;
    const FRim* Rims=Outline.begin();
    const int Last=int(Outline.size())-1;
    const bool Grand=Sides>24;
    const int Slow=Grand?5:2,Fast=Grand?7:3;
    const double Mark=.37*Foot.X+.61*Foot.Y+.23*Foot.Z;
    auto Twin=[Rims,Last](int J){return J>=0 && J<Last && Rims[J].Reach==Rims[J+1].Reach && Rims[J].Rise==Rims[J+1].Rise;};
    // Both rings of a pair look past each other, so they catch the same light.
    auto Lit=[&](int J)
    {
        const FRim& Prior=Rims[FMath::Max(0,Twin(J-1)?J-2:J-1)];
        const FRim& After=Rims[FMath::Min(Last,Twin(J)?J+2:J+1)];
        return Point(After.Rise-Prior.Rise,Prior.Reach-After.Reach).GetSafeNormal();
    };
    int First=0;
    for(int J=0;J<=Last;++J)
    {
        if(J<Last && !Twin(J))continue;
        Weave(Kit.Art(Id),J-First,Sides,true,[&](int Row,int Col)
        {
            const int Ring=First+Row,Under=Twin(Ring)?Ring-1:Twin(Ring-1)?Ring-2:INDEX_NONE;
            const double Angle=Col*Round/Sides;
            Point Spot(Rims[Ring].Reach,Rims[Ring].Rise),Out=Lit(Ring);
            double Light=1.+.03*sin(3.*Angle+Mark);
            if(Under!=INDEX_NONE)
            {
                const double Wave=.5+.3*sin(Slow*Angle+2.*Mark+Under)+.2*sin(Fast*Angle-3.*Mark+Under);
                const double Share=.75*(Grand?Wave*Wave:Wave);
                Spot+=(Point(Rims[Under].Reach,Rims[Under].Rise)-Spot)*Share;
                Out+=(Lit(Under)-Out)*Share;
                if(Twin(Ring-1))Light-=.3*Share;
            }
            const V Spoke(cos(Angle),sin(Angle),0.);
            return FKnot{Foot+Spoke*Spot.X+V(0.,0.,Spot.Y),Spoke*Out.X+V(0.,0.,Out.Y),Shade(Rims[Ring].Coat,Light)};
        });
        First=J+1;
    }
}

// A leaf with a pale midrib. Both halves swell a little and round off at the
// hem, and one of them lies in the shade of the other. All of it shares its
// corners, so nothing breaks the light. Flat is the side that sees the sky.
void FGardener::Leaf(int Id,V From,V Tip,V Flat,double Wide,const Glaze& Paint)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    // From hem to hem, as shares of the breadth at that point: how far out and
    // how far up, then the tilt of the light and the depth of the tone.
    struct FStrand{double Side,Rise,Tilt,Light;};
    static constexpr FStrand Plain[]={{1.,.2,.34,.97},{.52,.26,-.2,1.04},{0.,.03,0.,1.18},{-.52,.26,.2,.9},{-1.,.2,-.34,.8}};
    // The few large ones are close enough for a rib that stands between grooves.
    static constexpr FStrand Ribbed[]={{1.,.14,.5,.96},{.56,.27,-.06,1.06},{.11,.05,.16,.82},{0.,.13,0.,1.22},
        {-.11,.05,-.16,.74},{-.56,.27,.06,.93},{-1.,.14,-.5,.8}};
    static constexpr FStrand Heel={0.,0.,0.,.9},Apex={0.,0.,0.,1.};
    const bool Grand=Wide>=12.;
    const FStrand* Strands=Grand?Ribbed:Plain;
    const int Rows=Grand?9:4,Cols=Grand?7:5;
    const V Run=Tip-From,Ahead=Run.GetSafeNormal(),Across=(Run^Flat).GetSafeNormal(),Sky=Across^Ahead;
    const double Bend=.9*Wide/FMath::Max(1.,Run.Size());
    const int Base=Mesh.P.Num(),Last=Base+1+(Rows-1)*Cols;
    auto Put=[&](double Along,double Half,const FStrand& Each)
    {
        Mesh.Vertex(Kit.At(From+Run*Along+Across*(Each.Side*Half)+Sky*(Each.Rise*Half+.16*Wide*sin(UE_DOUBLE_PI*Along))),
            Kit.Heading.RotateVector((Sky+Across*Each.Tilt-Ahead*(Bend*cos(UE_DOUBLE_PI*Along))).GetSafeNormal()),
            Shade(Paint,Each.Light*(.86+.2*Along)));
    };
    Put(0.,0.,Heel);
    for(int J=1;J<Rows;++J)
    {
        // Broadest below the middle, with full shoulders and a drawn-out point.
        const double T=double(J)/Rows,U=T*(.86+.14*T),Half=.92*Wide*sin(UE_DOUBLE_PI*pow(U,.8));
        for(int K=0;K<Cols;++K)
        {
            Put(U,Half,Strands[K]);
            if(!K)continue;
            const int Here=Base+1+(J-1)*Cols+K;
            if(J==1)
            {
                Mesh.Tri(Base,Here,Here-1);
                continue;
            }
            Mesh.Tri(Here-Cols-1,Here-Cols,Here);
            Mesh.Tri(Here-Cols-1,Here,Here-1);
        }
    }
    Put(1.,0.,Apex);
    for(int K=1;K<Cols;++K)Mesh.Tri(Last-Cols+K-1,Last-Cols+K,Last);
}
// Five broad petals around a throat of warm glaze, blushing where they meet it.
void FGardener::Blossom(int Id,V Where,V Look,double Size,const Glaze& Paint,double Spin)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const Q Pose=Q::FindBetweenNormals(V::UpVector,Look)*Q(V::UpVector,Spin);
    const Glaze Deep=Blend(Paint,Tendril,.6);
    if(Size>=26.)
    {
        // The large ones get a sheet for each petal, which closes on one corner at
        // its tip. One long row runs out from under the throat, and the others are
        // shared out over the shoulder and the tip, where the outline turns. Near
        // the throat a petal keeps to its own fifth, so that it never crosses the
        // next one. Each has a slight twist of its own.
        auto Ease=[](double U){return .3+.7*U-.3*pow(1.-U,7.);};
        for(int K=0;K<5;++K)
        {
            const double Axis=K*Round/5.,Tone=K%2?1.:.95;
            const V Way(cos(Axis),sin(Axis),0.),Aside(-Way.Y,Way.X,0.);
            Sheet(Mesh,6,4,[&](double U,double W)
            {
                const double T=Ease(U),S=2.*W-1.;
                const double Half=.37*pow(FMath::Max(0.,sin(UE_DOUBLE_PI*(.05+.95*pow(T,1.5)))),.75);
                const double Rise=.06+.42*T-.28*T*T+.1*S*S*sin(UE_DOUBLE_PI*T)+.028*S*T*sin(6.*T+1.9*K);
                return Where+Pose.RotateVector(Way*(.08+.92*T)+Aside*(S*Half)+V(0.,0.,Rise))*Size;
            },[&](double U,double W)
            {
                // The vein down the middle keeps its blush for longer.
                const double T=Ease(U),S=FMath::Abs(2.*W-1.);
                return Shade(Blend(Deep,Paint,1.5*T+.5*S),Tone*(.86+.26*T-.04*S));
            },ShutTip);
        }
        // The throat has a lobe for each petal and a fold between them.
        Spun(Id,Where,Pose,{{.24*Size,.07*Size,Shade(Throat,.66)},{.23*Size,.17*Size,Throat},{.14*Size,.29*Size,Throat},{0.,.34*Size,Shade(Throat,1.1)}},10,.05);
        return;
    }
    // The rest hang all of their petals on one heart, and on the notches between
    // them. Lean tips the light out along the spoke, Roll on around the flower.
    const int Core=Mesh.P.Num();
    auto Put=[&](double Angle,double Reach,double Rise,double Lean,double Roll,const Glaze& Coat)
    {
        const V Way(cos(Angle),sin(Angle),0.),Aside(-Way.Y,Way.X,0.);
        Mesh.Vertex(Kit.At(Where+Pose.RotateVector(Way*Reach+V(0.,0.,Rise))*Size),
            Kit.Heading.RotateVector(Pose.RotateVector((V::UpVector+Way*Lean+Aside*Roll).GetSafeNormal())),Coat);
    };
    Put(0.,0.,.05,0.,0.,Shade(Deep,.7));
    for(int K=0;K<5;++K)
    {
        const double Axis=K*Round/5.,Tone=K%2?1.:.95;
        Put(Axis-.1*Round,.36,.13,-.35,0.,Shade(Deep,.86));
        Put(Axis-.5,.66,.27,-.1,.5,Shade(Paint,.96*Tone));
        Put(Axis-.3,.92,.3,.06,.32,Shade(Paint,1.05*Tone));
        Put(Axis,1.02,.24,.2,0.,Shade(Paint,1.1*Tone));
        Put(Axis+.3,.92,.3,.06,-.32,Shade(Paint,1.05*Tone));
        Put(Axis+.5,.66,.27,-.1,-.5,Shade(Paint,.96*Tone));
        Put(Axis,.58,.17,-.22,0.,Blend(Deep,Paint,.7));
    }
    for(int K=0;K<5;++K)
    {
        // Every petal fans out from its vein, on to the notch of the next one.
        const int Notch=Core+1+7*K,Vein=Notch+6;
        const int Edge[]={Notch,Notch+1,Notch+2,Notch+3,Notch+4,Notch+5,Core+1+7*((K+1)%5),Core};
        for(int J=0;J<8;++J)Mesh.Tri(Vein,Edge[(J+1)%8],Edge[J]);
    }
    const int Eye=Mesh.P.Num();
    Put(0.,0.,.34,0.,0.,Shade(Throat,1.1));
    for(int K=0;K<5;++K)Put((K+.5)*Round/5.,.21,.14,1.4,0.,Shade(Throat,.8));
    for(int K=0;K<5;++K)Mesh.Tri(Eye,Eye+1+(K+1)%5,Eye+1+K);
}
// Leaves on alternate sides, and a blossom at every few steps. The stem bends
// twice as finely as its knots lie, and both of its ends are rounded off.
void FGardener::Vine(int Id,const TArray<V>& Path,double Girth,V Away,double Size,int Every)
{
    if(!Ornate)return;
    Stem(Id,Drawn(Path,2),Girth,Girth*.7,Shade(Tendril,.76),Tendril,6,ShutFoot|ShutTip);
    for(int K=1;K+1<Path.Num();++K)
    {
        const V Run=(Path[K+1]-Path[K-1]).GetSafeNormal(),Across=(Run^Away).GetSafeNormal()*(K%2?1.:-1.);
        const V Seat=Path[K]+Away*(Girth*.8);
        // A leaf next to a blossom lies flatter and passes under its petals.
        const double Lift=K%Every && (K+1)%Every?.25:.08;
        Leaf(Id,Seat,Seat+(Across+Run*.6+Away*Lift)*(Size*1.5),Away,Size*.5,K%4<2?Frond:Sprout);
        if(K%Every==0)Blossom(Id,Seat+Away*(Size*.16)-Across*(Size*.3),Away,Size,K%(2*Every)?Petal:Pearl,K*1.9);
    }
}

// The island's paper lantern: lit paper between two dark caps, a gilt hoop on
// either shoulder and a tassel. The hall lantern has a bent cane skeleton.
void FGardener::Lantern(int Id,V Hook,double Cord,double Radius)
{
    if(!Ornate)return;
    constexpr uint32 Hue=0xffa04a;
    const double R=Radius;
    const V Middle=Hook-V(0.,0.,Cord+1.2*R);
    const Reef::C Red=Reef::Dye(Hue,.62f);
    const Glaze Ember(Red),Amber(FMath::Lerp(Red,Reef::Dye(0xffb840,1.f),.66f)),Crest(FMath::Lerp(Red,Reef::Dye(0xffce6a,1.f),.43f));
    const Glaze Gold(0xfbd67d,.26f,.58f,1.f),Frame(0x552837,.44f,.49f);
    const int Sides=R>30.?36:14;
    Stem(Id,{Hook+V(0.,0.,1.),Middle+V(0.,0.,1.2*R)},1.4,1.4,Plum,5);
    Spun(Id,Middle,Q::Identity,{{.54*R,-1.18*R,Ember},{.88*R,-.92*R,Blend(Ember,Amber,.4)},{.98*R,-.42*R,Amber},{R,0.,Amber},
        {.96*R,.42*R,Crest},{.83*R,.8*R,Blend(Ember,Crest,.4)},{.49*R,1.13*R,Ember}},Sides);
    for(double S:{-1.,1.})
    {
        // Both caps are listed upward, so the lower one starts at its middle.
        if(S>0.)Spun(Id,Middle,Q::Identity,{{.47*R,1.03*R,Shade(Frame,.7)},{.62*R,1.08*R,Frame},{.58*R,1.21*R,Frame},{0.,1.25*R,Frame}},Sides);
        else Spun(Id,Middle,Q::Identity,{{0.,-1.25*R,Frame},{.58*R,-1.21*R,Frame},{.62*R,-1.08*R,Frame},{.47*R,-1.03*R,Shade(Frame,.7)}},Sides);
        Spun(Id,Middle,Q::Identity,{{(S>0.?.81:.87)*R,(.86*S-.045)*R,Gold},{.95*R,.86*S*R,Gold},{(S>0.?.71:.89)*R,(.86*S+.045)*R,Gold}},Sides);
    }
    Spun(Id,Middle,Q::Identity,{{0.,-1.82*R,Gold},{.13*R,-1.74*R,Gold},{.07*R,-1.45*R,Gold},{.1*R,-1.22*R,Gold}},6);
    if(R>30.)
    {
        for(int N=0;N<12;++N)
        {
            const double A=Round*N/12.;
            auto Cane=[&](double Reach,double Up)
            {
                return Middle+V(cos(A)*Reach,sin(A)*Reach,Up)*R;
            };
            // Each end disappears under the turned cap.
            Stem(Id,{Cane(.5,-1.13),Cane(.88,-.92),Cane(.98,-.42),Cane(1.,0.),
                Cane(.96,.42),Cane(.83,.8),Cane(.48,1.12)},1.35,1.15,Blend(Larch,Gold,.19),7);
        }
        Spun(Id,Middle,Q::Identity,{{3.,-59.,Frame},{8.,-61.,Champagne},{15.,-62.,Gilt},{19.,-61.,Rosewood},{21.,-54.,Frame}},24);
    }
    Kit.Kindle(Id,Kit.At(Middle),Radius,Hue);
}
// A strip of cloth, tied along its top edge. Breeze reads its sway from UV.X.
void FGardener::Tassel(int Id,V Knot,V Across,double Drop,double Wide,const Glaze& Paint,double Give)
{
    if(!Ornate)return;
    auto& Cloth=Kit.Ribbon(Id);
    constexpr int Rows=7,Cols=2;
    const int First=Cloth.P.Num();
    const V Fold=Across^V::UpVector;
    Sheet(Cloth,Rows,Cols,[&](double U,double W)
    {
        return Knot+Across*((W-.5)*2.*Wide)+Fold*(Wide*.16*sin(5.*U+3.*W))-V(0.,0.,Drop*U);
    },[&](double U,double){return U>.7?Blend(Paint,Cream,.8):Shade(Paint,.88+.2*U);});
    for(int K=First;K<Cloth.P.Num();++K)Cloth.UV[K].X=Give*FMath::Square(double((K-First)/(Cols+1))/Rows);
}

// A breastwork 95 cm tall. It hides a crouched body and a standing aim at
// 136 cm clears it. The boards are solid, so it is as safe as it looks.
void FGardener::Rail(int Id,V From,V To)
{
    const V Run=To-From;
    const double Half=Run.Size2D()*.5;
    const FSide F((From+To)*.5,atan2(-Run.X,Run.Y));
    Solid(Id,F,{-5.,5.},{-Half,Half},{0.,95.},Cream);
    if(!Ornate)return;
    Coping(Id,F,{-9.,9.},{-Half-1.,Half+1.},{88.,96.},Plum);
    Trim(Id,F,{-6.4,6.4},{-Half,Half},{80.,83.},Gilt);
    Trim(Id,F,{-7.,7.},{-Half,Half},{0.,14.},Plum);
    const int Bays=FMath::Max(1,FMath::RoundToInt32(Half/62.));
    for(int K=0;K<=Bays;++K)
    {
        const double Y=FMath::Lerp(4.-Half,Half-4.,double(K)/Bays);
        Trim(Id,F,{-7.6,7.6},{Y-4.,Y+4.},{1.,90.},Plum);
        if(K==Bays)break;
        const double Middle=Y+(Half-4.)/Bays;
        for(int S:{-1,1})Roundel(Id,F.At(S*5.6,Middle,48.),F.Out()*S,23.,8.,Jade,Gilt,14);
    }
}

// A solid rail up one side of a stair, from 3 cm under the nosings to 95 cm
// over them. From and To are the ends of the flight's centreline. The newels
// step outward, so their inner faces are flush with the rail.
void FGardener::Banister(int Id,V From,V To,V Aside)
{
    const V A=From+Aside,B=To+Aside,Lift(0.,0.,46.),Shift=Aside.GetSafeNormal()*4.;
    const Q Square=Toward(V(To.X-From.X,To.Y-From.Y,0.));
    Bar(Id,A+Lift,B+Lift,4.,40.);
    for(const V& Foot:{A+Shift,B+Shift})Kit.Block(Id,Foot+V(0.,0.,50.),V(8.,8.,50.),Square);
    if(!Ornate)return;
    Beam(Id,A+Lift,B+Lift,4.,40.,Cream);
    Spar(Id,A+V(0.,0.,90.),B+V(0.,0.,90.),8.,4.4,Plum);
    Beam(Id,A+V(0.,0.,78.),B+V(0.,0.,78.),5.4,1.8,Gilt);
    Beam(Id,A+V(0.,0.,8.),B+V(0.,0.,8.),6.4,7.,Plum);
    for(const V& Foot:{A+Shift,B+Shift})
    {
        // A lotus bud in a gilt cup stands on every newel.
        Kit.Box(Id,Foot+V(0.,0.,50.),V(8.,8.,50.),Plum,Square);
        Spun(Id,Foot,Q::Identity,{{8.4,99.5,Shade(Gilt,.78)},{8.8,103.,Gilt},{12.4,109.,Gilt},{13.2,113.,Gilt},{11.,113.6,Shade(Gilt,.8)}},12);
        Lotus(Id,Foot+V(0.,0.,110.),12.,22.,Rose,Blush);
    }
}

// A flat pane on a wall. Foot and Head give the heights at both ends of Y.
// One surface serves both faces, because the lacquer is two-sided.
void FGardener::Pane(int Id,const FSide& F,double X,FSpan Y,FSpan Foot,FSpan Head,const Glaze& Near,const Glaze& Far)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const int K=Mesh.P.Num();
    const V Normal=Kit.Heading.RotateVector(F.Out());
    Mesh.Vertex(Kit.At(F.At(X,Y.Lo,Foot.Lo)),Normal,Near);
    Mesh.Vertex(Kit.At(F.At(X,Y.Hi,Foot.Hi)),Normal,Near);
    Mesh.Vertex(Kit.At(F.At(X,Y.Hi,Head.Hi)),Normal,Far);
    Mesh.Vertex(Kit.At(F.At(X,Y.Lo,Head.Lo)),Normal,Far);
    const bool Ahead=Y.Hi>Y.Lo;
    Mesh.Tri(K,Ahead?K+2:K+1,Ahead?K+1:K+2);
    Mesh.Tri(K,Ahead?K+3:K+2,Ahead?K+2:K+3);
}

// Glazed ripple tiles to hip height on both faces, under a timber sill.
void FGardener::Dado(int Id,const FSide& F,FSpan Y)
{
    if(!Ornate)return;
    Trim(Id,F,{-14.,14.},Y,{1.,85.},Jade);
    Trim(Id,F,{-15.4,15.4},Y,{1.,12.},Lagoon);
    Coping(Id,F,{-17.,17.},Y,{84.,93.},Plum);
    // Each ripple is one moulded tile: a rolled crest that falls back into a
    // trough, and a paler dome rising out of it. There are two hundred of them,
    // so the dome closes on a single corner.
    struct FRipple{double Reach,Relief,Lean;Glaze Coat;};
    const FRipple Tile[]={{.92,-.3,.9,Shade(Lagoon,.8)},{.78,1.5,.1,Shade(Lagoon,1.24)},{.6,.6,-.4,Shade(Lagoon,.86)},
        {.6,.6,.7,Shade(Celadon,.84)},{0.,2.,0.,Shade(Celadon,1.06)}};
    constexpr int Steps=8;
    const int Count=FMath::Max(1,FMath::RoundToInt32(Y.Half()/27.));
    const double Radius=Y.Half()/Count;
    auto& Mesh=Kit.Art(Id);
    for(int J=0;J<Count;++J)for(int S:{-1,1})
    {
        const double Middle=Y.Lo+Radius*(2.*J+1.);
        auto Ripple=[&](const FRipple& Ring,int K)
        {
            const double Angle=UE_DOUBLE_PI*K/Steps,Reach=Ring.Reach*Radius;
            const V Spoke=F.Along()*cos(Angle)+V(0.,0.,sin(Angle));
            return FKnot{F.At(S*(14.+Ring.Relief),Middle,40.)+Spoke*Reach,F.Out()*S+Spoke*Ring.Lean,Ring.Coat};
        };
        Weave(Mesh,2,Steps,S>0,[&](int Row,int Col){return Ripple(Tile[Row],Col);});
        const int Edge=Mesh.P.Num(),Peak=Edge+Steps+1;
        for(int K=0;K<=Steps;++K)Pin(Mesh,Ripple(Tile[3],K));
        Pin(Mesh,Ripple(Tile[4],0));
        for(int K=0;K<Steps;++K)Mesh.Tri(Peak,S>0?Edge+K+1:Edge+K,S>0?Edge+K:Edge+K+1);
    }
}

// Curved knees in the top corners of an opening. In a doorway they start two
// metres or more above the floor, over any player's head. Everybody passes close
// under those, so they bend more finely than the small ones in a window.
void FGardener::Braces(int Id,const FSide& F,double Half,double Head,double Size)
{
    if(!Ornate)return;
    const int Steps=Size>50.?9:7;
    for(int S:{-1,1})
    {
        TArray<V> Path;
        auto Along=[&](int K){return S*(Half-Size+Size*cos(Quarter*K/Steps));};
        auto Rise=[&](int K){return Head-Size+Size*sin(Quarter*K/Steps);};
        for(int K=0;K<=Steps;++K)Path.Add(F.At(0.,Along(K),Rise(K)));
        // One flat pane fills the corner behind the knee. It runs along with it from the
        // jamb and ends in a point, where the knee meets the head of the opening.
        Weave(Kit.Art(Id),Steps,1,S>0,[&](int Row,int Col)
        {
            return FKnot{F.At(0.,Along(Row),Col?Head:Rise(Row)),F.Out(),Row==Steps?Blend(Rose,Damask,.5):Col?Damask:Rose};
        },ShutTip);
        Moulding(Id,Path,F.Out(),4.,4.,12.,Plum);
    }
}

// A closed bay of the ground storey. Water colours stay low, warm light sits
// under the arch and the strong pink is held above eye level, where it never
// competes with a player.
void FGardener::Fanlight(int Id,const FSide& F,bool Painted)
{
    Body(Id,F,{-10.,10.},{-236.,236.},{-20.,Storey});
    if(!Ornate)return;
    Trim(Id,F,{-10.,10.},{-236.,236.},{-20.,Storey-2.},Aqua);
    Dado(Id,F,{-230.,230.});
    constexpr int Steps=20;
    constexpr double Transom=211.;
    auto Arch=[](double Y){return FMath::Max(211.,26.3+FMath::Sqrt(290.*290.-Y*Y));};
    auto Station=[](int K){return -224.+448.*K/Steps;};
    TArray<V> Path;
    for(int K=0;K<=Steps;++K)Path.Add(F.At(0.,Station(K),Arch(Station(K))));
    for(int S:{-1,1})
    {
        // A single sheet of glass to each face, which comes to a point at either foot
        // of the arch. Dawn comes up it by height, so it carries on from one light to
        // the next. Every light is blown a little, and a highlight bends as it crosses.
        Weave(Kit.Art(Id),Steps,1,S<0,[&](int Row,int Col)
        {
            const double Y=Station(Row),Z=Col?Arch(Y):Transom;
            return FKnot{F.At(S*10.6,Y,Z),F.Out()*S+F.Along()*(.1*sin(Round*Y/112.)),Blend(Honey,Dawn,(Z-Transom)/105.)};
        },ShutFoot|ShutTip);
        Weave(Kit.Art(Id),1,Steps,S>0,[&](int Row,int Col)
        {
            const double Y=Station(Col);
            return FKnot{F.At(S*10.6,Y,Row?323.:Arch(Y)),F.Out()*S,Row?Damask:Rose};
        });
    }
    Moulding(Id,Path,F.Out(),5.,5.,15.,Rosewood);
    Coping(Id,F,{-14.,14.},{-230.,230.},{Transom-4.,Transom+4.},Larch);
    for(int J=-1;J<=1;++J)Trim(Id,F,{-13.4,13.4},{J*112.-4.,J*112.+4.},{92.,Arch(J*112.)-2.},Rosewood);
    // The bentwood spokes reach the arch from a single bronze button.
    // The vertical glazing bars stand just proud of them at the crossings.
    for(int S:{-1,1})
    {
        for(int N=0;N<2;++N)
        {
            const double End=S*(N?175.:63.);
            TArray<V> Spoke;
            for(int K=0;K<=12;++K)
            {
                const double U=K/12.;
                Spoke.Add(F.At(0.,End*(.48*U+.52*U*U),FMath::Lerp(Transom,Arch(End),.72*U+.28*sin(Quarter*U))));
            }
            Moulding(Id,Spoke,F.Out(),2.1,2.1,N?11.8:12.6,N?Rosewood:Larch);
        }
        Spun(Id,F.At(0.,0.,Transom),Q::FindBetweenNormals(V::UpVector,F.Out()*S),
            {{17.,9.,Rosewood},{17.,14.,Rosewood},{15.,16.,Gilt},{12.,16.5,Champagne},{11.,15.5,Lagoon},{9.,18.,Jade},{0.,20.,Celadon}},18);
    }
    Trim(Id,F,{-16.,16.},{-238.,238.},{322.,337.},Plum);
    Trim(Id,F,{-13.,13.},{-236.,236.},{318.,322.},Gilt);
    if(!Painted)return;
    // A spray of ceramic orchids climbs the two bays that face the footpath.
    TArray<V> Spray;
    for(int K=0;K<=8;++K)
    {
        const double U=K/8.;
        Spray.Add(F.At(16.,-168.+300.*U*U+26.*sin(3.4*U),96.+146.*pow(U,.72)-34.*U*U));
    }
    // It is rooted in the timber sill.
    TArray<V> Cane=Drawn(Spray,2);
    Cane.Insert(F.At(16.,-169.5,91.),0);
    Stem(Id,Cane,4.6,2.4,Shade(Frond,.74),Frond,7);
    for(int K:{2,3,5})Leaf(Id,Spray[K],Spray[K]+F.At(9.,K%2?-34.:30.,38.)-F.Foot,F.Out(),13.,K%2?Sprout:Frond);
    constexpr double Sizes[]={30.,27.,22.};
    for(int K=0;K<3;++K)Blossom(Id,Spray[4+2*K]+F.Out()*3.,F.Out(),Sizes[K],K%2?Pearl:Petal,.6+K*1.3);
}

// A closed bay of the upper storey, three pointed lights from water to dawn.
void FGardener::Lancets(int Id,const FSide& F)
{
    Solid(Id,F,{-10.,10.},{-236.,236.},{Storey,640.},Aqua);
    if(!Ornate)return;
    constexpr int Steps=14;
    for(int J=-1;J<=1;++J)
    {
        const double Middle=J*152.;
        // Each half of a head is an arc that starts out upright. The steps lie
        // closer together there, where it turns fastest.
        auto Head=[](double U){return 548.+64.*FMath::Sqrt(1.-U*U*.98);};
        for(int S:{-1,1})
        {
            // The panes swell toward the middle, so each one holds a highlight.
            Weave(Kit.Art(Id),2,2,S>0,[&](int Row,int Col)
            {
                const double T=Col-1.;
                return FKnot{F.At(S*10.5,Middle+73.*T,Row==0?354.:Row==1?470.:614.),
                    F.Out()*S+F.Along()*(.12*T)+V(0.,0.,.06*(Row-1.)),Row==0?Aqua:Row==1?Honey:Dawn};
            });
            Weave(Kit.Art(Id),1,Steps,S>0,[&](int Row,int Col)
            {
                const double U=sin(UE_DOUBLE_PI*(double(Col)/Steps-.5));
                return FKnot{F.At(S*11.4,Middle+73.*U,Row?616.:Head(U)),F.Out()*S,Row?Damask:Shade(Damask,1.18)};
            });
        }
        // The two inner reeds spring from the crossbar and meet at the
        // apex. They lie behind the arch so the joints read from either side.
        TArray<V> Arch;
        for(int K=0;K<=Steps;++K)
        {
            const double U=sin(UE_DOUBLE_PI*(double(K)/Steps-.5));
            Arch.Add(F.At(0.,Middle+73.*U,Head(U)));
        }
        Moulding(Id,Arch,F.Out(),3.,3.,14.7,Rosewood);
        for(int S:{-1,1})
        {
            TArray<V> Reed;
            for(int K=0;K<=10;++K)
            {
                const double U=K/10.;
                Reed.Add(F.At(0.,Middle+S*34.*sin(UE_DOUBLE_PI*U),470.+142.*U));
            }
            Moulding(Id,Reed,F.Out(),2.1,2.1,S>0?12.35:11.94,Larch);
        }
    }
    for(int S:{-1,1})
    {
        Trim(Id,F,{-14.,14.},{S*76.-5.,S*76.+5.},{354.,618.},Plum);
        Trim(Id,F,{-14.,14.},{S*231.-5.,S*231.+5.},{354.,618.},Plum);
    }
    Coping(Id,F,{-13.4,13.4},{-230.,230.},{466.,474.},Rosewood);
    Coping(Id,F,{-17.,17.},{-236.,236.},{Storey,355.},Rosewood);
    Trim(Id,F,{-13.,13.},{-236.,236.},{612.,618.},Gilt);
    Trim(Id,F,{-16.,16.},{-238.,238.},{618.,641.},Plum);
}

// A doorway through the ground storey. The floors that meet over the bath
// door finish flush at 340, so painted timber stops just under them.
void FGardener::Portal(int Id,const FSide& F,double Half,double Head)
{
    for(int S:{-1,1})
    {
        const FSpan Jamb=Flip(S,Half,236.);
        Body(Id,F,{-10.,10.},Jamb,{-20.,Storey});
        Trim(Id,F,{-10.,10.},Jamb,{-20.,Storey-2.},Aqua);
        Dado(Id,F,Jamb);
        for(int Side:{-1,1})Pane(Id,F,Side*10.6,Jamb,{211.,211.},{318.,318.},Honey,Dawn);
        Coping(Id,F,{-14.,14.},Jamb,{207.,215.},Rosewood);
        Trim(Id,F,{-17.,17.},Flip(S,Half-1.,Half+11.),{1.,Storey-3.},Rosewood);
        if(Ornate)
        {
            const double Middle=S*.5*(Half+247.),Wide=.5*(225.-Half);
            for(int T:{-1,1})
            {
                TArray<V> Reed;
                for(int J=0;J<=10;++J)
                {
                    const double U=J/10.;
                    Reed.Add(F.At(0.,Middle+T*Wide*cos(UE_DOUBLE_PI*U),211.+108.*U));
                }
                Moulding(Id,Reed,F.Out(),2.3,2.3,T>0?13.2:12.1,Larch);
            }
            for(int T:{-1,1})
                Spun(Id,F.At(0.,Middle,265.),Q::FindBetweenNormals(V::UpVector,F.Out()*T),
                    {{9.,10.,Rosewood},{9.,13.8,Gilt},{6.,15.,Champagne},{4.8,15.,Lagoon},{0.,16.7,Jade}},12);
        }
    }
    Body(Id,F,{-10.,10.},{-Half,Half},{Head,Storey});
    Trim(Id,F,{-10.,10.},{-Half,Half},{Head,Storey-2.},Rose);
    Coping(Id,F,{-15.,15.},{-Half,Half},{Head-1.,Head+8.},Plum);
    Trim(Id,F,{-16.,16.},{-238.,238.},{322.,337.},Plum);
    Trim(Id,F,{-13.,13.},{-236.,236.},{318.,322.},Gilt);
    Braces(Id,F,Half,Head,64.);
}

// An open window. The sill is breast high and there is nothing to break.
void FGardener::Casement(int Id,const FSide& F,FSpan Z,double Half,double Sill,double Head)
{
    Solid(Id,F,{-10.,10.},{-236.,236.},{Z.Lo,Sill},Cream);
    Solid(Id,F,{-10.,10.},{-236.,236.},{Head,Z.Hi},Rose);
    for(int S:{-1,1})Solid(Id,F,{-10.,10.},Flip(S,Half,236.),{Sill,Head},Plum);
    if(!Ornate)return;
    Coping(Id,F,{-19.,19.},{-236.,236.},{Sill-7.,Sill+1.},Plum);
    Coping(Id,F,{-15.,15.},{-Half,Half},{Head-1.,Head+7.},Plum);
    Trim(Id,F,{-13.,13.},{-236.,236.},{Z.Hi-22.,Z.Hi-18.},Gilt);
    Trim(Id,F,{-16.,16.},{-238.,238.},{Z.Hi-18.,Z.Hi-3.},Plum);
    for(int S:{-1,1})Trim(Id,F,{-15.,15.},Flip(S,Half-1.,Half+9.),{Sill,Head},Mauve);
    Braces(Id,F,Half,Head,Head-Sill>180.?64.:44.);
    // Three glazed roundels keep a long sill from reading as bare plaster.
    const double Room=(Sill-FMath::Max(0.,Z.Lo))*.5;
    for(int J=-1;J<=1;++J)for(int S:{-1,1})
        Roundel(Id,F.At(S*10.7,J*146.,Sill-Room-4.),F.Out()*S,29.,17.,J?Jade:Lagoon,Celadon,16);
}

// Eight bent timbers rise from glazed boots, lean out at the shoulder and
// close over the hall. One box follows each post and six follow the curve.
void FGardener::RaiseRibs()
{
    for(int J=0;J<8;++J)
    {
        const int Id=Ribs[J]=Make(Part::Timber,{},230);
        const FSide F=Spine(J);
        auto On=[&](double T){const Point P=Bud(T);return F.At(P.X*RibReach,0.,P.Y);};
        Body(Id,F,{626.,672.},{-16.,16.},{-20.,562.});
        Body(Id,F,{614.,686.},{-36.,36.},{-20.,56.});
        Bar(Id,F.At(650.,0.,552.),F.At(689.,0.,644.),16.,20.);
        for(int K=0;K<5;++K)Bar(Id,On(K*.2),On((K+1)*.2),16.,20.);
        if(!Ornate)continue;
        // The knots lie closer together through the shoulder, where the timber
        // swings out from the post to follow the bud.
        TArray<V> Line={F.At(650.,0.,440.),F.At(651.6,0.,492.),F.At(655.,0.,540.),F.At(661.,0.,571.),F.At(670.,0.,598.),F.At(680.6,0.,618.5)};
        for(int K=0;K<=22;++K)Line.Add(On(K/22.));
        Moulding(Id,Line,-F.Along(),-14.,21.,5.5,Gilt);
        Line.Insert(F.At(650.,0.,-10.),0);
        Moulding(Id,Line,-F.Along(),26.,16.,15.,Rosewood);
        Moulding(Id,Line,-F.Along(),27.8,-24.,7.4,Larch);
        // The boot is a glazed bell with a rolled collar that closes on the post.
        Spun(Id,F.At(650.,0.,0.),F.Turn,{{46.,-8.,Shade(Lagoon,.7)},{45.,10.,Lagoon},{41.,31.,Lagoon},{36.6,46.,Shade(Lagoon,1.16)},
            {36.6,46.,Shade(Celadon,.74)},{40.6,47.,Celadon},{41.,50.,Celadon},{37.4,54.6,Shade(Celadon,1.1)},{29.,57.,Celadon},{12.,57.6,Shade(Celadon,.8)}},18);
        // The four ribs beside the two axial doors also carry the crown.
        if(J%4==1 || J%4==2)continue;
        for(double Z:{292.,556.})Trim(Id,F,{620.,670.},{-19.,19.},{Z,Z+10.},Gilt);
    }
}

void FGardener::GroundStorey()
{
    for(int K=0;K<8;++K)
    {
        const FSide F=Facet(K);
        const bool Door=K==0 || K==3 || K==4;
        const int Id=Walls[K]=Make(Door || K==6?Part::Timber:Part::Glass,{},Door || K==6?200:150);
        if(Door)Portal(Id,F,K==0?120.:K==3?105.:110.,K==0?292.:290.);
        else if(K==6)Casement(Id,F,{-20.,Storey},200.,96.,292.);
        else Fanlight(Id,F,K==1 || K==7);
    }

    // One great leaf shelters the main door. A plate under it takes a landing.
    const FSide Porch=Facet(0);
    Body(Walls[0],Porch,{10.,140.},{-150.,150.},{316.,334.});
    if(!Ornate)return;
    // Its rows crowd toward the tip, where the outline turns. The blade swells
    // between its side veins, and the glaze pools darker along them. Both the swell
    // and the droop die away with the last of its breadth, so that the hems and the
    // midrib meet in one point.
    auto Reach=[](double U){return U*(1.6-.6*U);};
    auto Blade=[&](double U,double W)
    {
        const double T=Reach(U),S=2.*W-1.,Share=FMath::Sqrt(FMath::Max(0.,1.-pow(T,2.6))),Fade=1.-pow(1.-Share,3.);
        return Porch.At(11.+164.*T,192.*Share*S,328.+26.*sin(UE_DOUBLE_PI*T)-34.*T*T+Fade*(2.4*Quilt(T,S,3.5)-18.*S*S*(1.-.4*T)));
    };
    Sheet(Kit.Art(Walls[0]),20,14,Blade,[&](double U,double W)
    {
        const double T=Reach(U),S=2.*W-1.;
        return Shade(Blend(Lagoon,Celadon,.12+.5*T+.34*(1.-FMath::Abs(S))),.88+.22*Quilt(T,S,3.5));
    },ShutTip);
    TArray<V> Rim,Rib;
    for(int K=0;K<=40;++K)Rim.Add(Blade(1.-FMath::Abs(K-20)/20.,K<20?0.:1.));
    for(int K=0;K<=12;++K)Rib.Add(Blade(K/12.,.5));
    Stem(Walls[0],Rim,3.6,3.6,Gilt,6);
    Stem(Walls[0],Rib,6.,2.4,Gilt,7);
    for(int S:{-1,1})
    {
        // Curled brackets spring from the wall beside the doorway and meet the
        // leaf just inside its rim. A lantern hangs from each.
        TArray<V> Knee;
        for(int K=0;K<=10;++K)
        {
            const double Angle=Quarter*K/10.;
            Knee.Add(Porch.At(12.+92.*(1.-cos(Angle)),S*160.,232.+92.*sin(Angle)));
        }
        Moulding(Walls[0],Knee,V::RightVector,5.,5.,5.,Plum);
        Lantern(Walls[0],Porch.At(84.,S*160.,318.),10.,17.);
        Lantern(Walls[3],Facet(3).At(34.,S*150.,318.),12.,15.);
        Beam(Walls[3],Facet(3).At(8.,S*150.,319.),Facet(3).At(46.,S*150.,319.),3.,3.,Plum);
    }
    // A split curtain hangs over the bath door. It ends 34 cm above any head.
    const FSide Inner=Facet(4);
    for(int J=0;J<4;++J)
        Tassel(Walls[4],Inner.At(-15.,-78.+52.*J,291.),Inner.Along(),80.,25.,J%2?Celadon:Rose,.6);
    Kit.Rod(Walls[4],Inner.At(-15.,-112.,292.),Inner.At(-15.,112.,292.),2.4,Gilt,9);
}

void FGardener::Mezzanine()
{
    for(int K=0;K<2;++K)
    {
        const double S=K?-1.:1.;
        const int Stand=Make(Part::Timber,{});
        Solid(Stand,Lot,{-181.,-159.},Flip(S,179.,201.),{-20.,320.},Plum);
        const int Id=Lofts[K]=Make(Part::Floor,{Stand,Walls[K?5:3],Walls[4]});
        Body(Id,Lot,{-490.,-146.},Flip(S,0.,244.),{320.,Storey});
        Body(Id,Lot,{-324.,-146.},Flip(S,244.,410.),{320.,Storey});
        Body(Id,Facet(K?5:3),{-128.,-10.},Flip(S,10.,245.),{320.,Storey});
        // Two rails leave a 171 cm landing between them for the stair.
        const int Guard=Make(Part::Timber,{Id});
        Rail(Guard,V(-157.,0.,Storey),V(-157.,S*222.,Storey));
        Rail(Guard,V(-151.,S*405.,Storey),V(-316.,S*405.,Storey));
        if(!Ornate)continue;
        Boards(Id,{Point(-146.,0.),Point(-146.,S*410.),Point(-324.,S*410.),Point(-490.,S*244.),Point(-490.,0.)},Storey,20.,0.,Cedar);
        Trim(Id,Lot,{-168.,-150.},Flip(S,0.,408.),{303.,321.},Plum);
        Trim(Id,Lot,{-149.,-145.},Flip(S,0.,410.),{322.,332.},Gilt);
        Trim(Stand,Lot,{-187.,-153.},Flip(S,173.,207.),{-6.,20.},Lagoon);
        for(double Z:{26.,232.})Trim(Stand,Lot,{-184.,-156.},Flip(S,176.,204.),{Z,Z+7.},Gilt);
        // Three knees meet the floor. The fourth side is its open edge.
        const V Head(-170.,S*190.,0.);
        for(const V& Way:{V(-1.,0.,0.),V(0.,1.,0.),V(0.,-1.,0.)})
        {
            TArray<V> Knee;
            for(int J=0;J<=8;++J)
            {
                const double Angle=Quarter*J/8.;
                Knee.Add(Head+Way*(10.+66.*(1.-cos(Angle)))+V(0.,0.,246.+70.*sin(Angle)));
            }
            Moulding(Stand,Knee,Way^V::UpVector,5.,5.,6.,Plum);
        }
        Lantern(Id,V(-330.,S*170.,321.),16.,19.);
    }
    const int Climb=Kit.Stairs(V(330.,315.,0.),UE_DOUBLE_PI,476.,Storey,170.,Cedar,Plum);
    for(int S:{-1,1})Banister(Climb,V(330.,315.,0.),V(-146.,315.,Storey),V(0.,S*90.,0.));
}

// A glazed leaf that throws rain off the wall and lifts at its own tip. One
// plate follows the broad part, and the thin tip is only ornament.
void FGardener::Sepal(int Id,const FSide& F)
{
    Backing(Id,F.At(102.,-150.,610.),F.At(102.,150.,610.),F.At(12.,190.,634.),F.At(12.,-190.,634.),14.);
    if(!Ornate)return;
    // The droop and the swell are gone where it runs out, so the rim closes on the midrib.
    auto On=[&](double U,double W)
    {
        const double S=2.*W-1.,Half=234.*(1.-pow(U,2.2)),Fade=1.-pow(U,6.6);
        return F.At(12.+152.*U,Half*S,635.-90.*U+78.*U*U+Fade*(2.2*Quilt(U,S,3.)-9.*S*S*U));
    };
    Sheet(Kit.Art(Id),12,10,On,[](double U,double W)
    {
        const double S=2.*W-1.;
        return Shade(Blend(Lagoon,Celadon,.1+.55*U*U+.3*(1.-FMath::Abs(S))),.88+.22*Quilt(U,S,3.));
    },ShutTip);
    TArray<V> Rim,Rib;
    for(int K=0;K<=24;++K)Rim.Add(On(1.-FMath::Abs(K-12)/12.,K<12?0.:1.));
    for(int K=0;K<=8;++K)Rib.Add(On(K/8.,.5));
    Stem(Id,Rim,3.4,3.4,Gilt,5);
    Stem(Id,Rib,5.,2.,Shade(Celadon,.86),Celadon,6);
}

// Glazed cups on a cord. It is pinned at both ends and swings in the middle.
void FGardener::RainChain(int Id,V Tip,double Drop)
{
    if(!Ornate)return;
    auto& Chain=Kit.Ribbon(Id);
    constexpr int Cups=11;
    const double Top=Kit.At(Tip).Z,Step=Drop/Cups;
    // One cord runs through them all, with a knot for each so that it can swing.
    Weave(Chain,Cups,4,false,[&](int Row,int Col)
    {
        const V Spoke(cos(Col*Quarter),sin(Col*Quarter),0.);
        return FKnot{Tip+Spoke*1.3-V(0.,0.,Row*Step),Spoke,Plum};
    });
    for(int K=0;K<Cups;++K)
    {
        // Every cup is a small bell, open at the top, with a lip that turns in over the dark.
        const Glaze& Cup=K%2?Celadon:Gilt;
        Spun(Chain,Tip-V(0.,0.,(K+.5)*Step),Q::Identity,{{2.8,-9.4,Shade(Cup,.7)},{6.2,-6.4,Shade(Cup,.88)},{8.4,.5,Cup},{10.2,9.,Shade(Cup,1.14)},
            {9.1,7.6,Shade(Cup,.5)}},10);
    }
    for(int K=0;K<Chain.P.Num();++K)
        Chain.UV[K].X=.45*sin(UE_DOUBLE_PI*FMath::Clamp((Top-Chain.P[K].Z)/Drop,0.,1.));
}

void FGardener::UpperStorey()
{
    for(int K=0;K<8;++K)
    {
        const FSide F=Facet(K);
        const int Id=Lights[K]=Make(K%2?Part::Glass:Part::Timber,{Walls[K],Ribs[(K+7)%8],Ribs[K]},K%2?140:180);
        if(K%2)Lancets(Id,F);
        else if(K!=4)Casement(Id,F,{Storey,640.},214.,435.,594.);
        else
        {
            // The terrace door, with an open light over the sill on each side.
            for(int S:{-1,1})
            {
                Solid(Id,F,{-10.,10.},Flip(S,100.,236.),{Storey,435.},Cream);
                Solid(Id,F,{-10.,10.},Flip(S,100.,113.),{435.,594.},Plum);
                Solid(Id,F,{-10.,10.},Flip(S,223.,236.),{435.,594.},Plum);
                Coping(Id,F,{-19.,19.},Flip(S,113.,236.),{428.,436.},Plum);
                Trim(Id,F,{-16.,16.},Flip(S,99.,110.),{Storey,594.},Plum);
                for(int Side:{-1,1})Roundel(Id,F.At(Side*10.7,S*170.,384.),F.Out()*Side,29.,17.,Jade,Celadon,16);
            }
            Solid(Id,F,{-10.,10.},{-236.,236.},{594.,640.},Rose);
            Coping(Id,F,{-15.,15.},{-236.,236.},{593.,601.},Plum);
            Trim(Id,F,{-16.,16.},{-238.,238.},{622.,637.},Plum);
            Trim(Id,F,{-13.,13.},{-236.,236.},{618.,622.},Gilt);
            Braces(Id,F,100.,594.,48.);
        }
        // A timber plate closes the step from the wall out to the wider petals.
        Trim(Id,F,{-14.,48.},{-250.,250.},{636.,645.},Plum);
        // The bath roof tucks in under the fifth petal, so no eave there.
        if(K!=5)Sepal(Id,F);
        if(K!=1 && K!=7)continue;
        RainChain(Id,F.At(161.,0.,620.),530.);
        const V Foot=F.At(164.,0.,0.);
        const int Jar=Make(Part::Prop,{});
        Kit.Block(Jar,Foot+V(0.,0.,42.),V(44.,44.,52.),F.Turn);
        // Three glazes were poured over it in turn. The jade has run over the blue, and the
        // celadon from the lip has run over the jade.
        const Glaze Blue=Glossy(Lagoon),Green=Glossy(Jade),Pale=Glossy(Celadon),Edge=Worn(Celadon,.5);
        Thrown(Jar,Foot,{{32.,-4.,Shade(Blue,.7)},{38.4,8.,Shade(Blue,.92)},{46.8,23.,Blue},{50.6,35.,Blue},
            {50.6,35.,Green},{51.,44.,Green},{48.,62.,Green},{43.2,74.,Shade(Green,1.1)},
            {43.2,74.,Pale},{39.8,80.4,Pale},{35.4,85.,Shade(Pale,.7)},{39.2,87.2,Shade(Celadon,.86)},{42.8,90.2,Celadon},
            {43.6,93.,Edge},{41.8,94.7,Shade(Edge,1.06)},{39.2,94.,Celadon},{37.2,87.,Shade(Celadon,.56)}},28);
        // The water is darkest over the middle. Its edge is out of sight within the lip and
        // does with half as many sides.
        Spun(Jar,Foot,Q::Identity,{{38.9,88.6,Glaze(Blend(Pool,Celadon,.12).Color,Pool.Rough)},{0.,88.6,Pool}},14);
        Blossom(Jar,Foot+V(12.,-10.,89.4),V::UpVector,16.,Pearl,.4);
        if(!Ornate)continue;
        // What the chain brings down runs out again by a gilt spout under the shoulder. The jet
        // falls 76.5 cm from the middle of the jar, into the dish at the head of a rill. It
        // belongs to the jar and stops when that breaks.
        Bent(Jar,{{F.At(203.,0.,57.),4.8,4.6,Shade(Gilt,.7)},{F.At(213.,0.,60.),3.3,3.3,Shade(Gilt,.9)},{F.At(220.6,0.,63.2),2.4,2.4,Gilt},
            {F.At(227.,0.,66.),2.3,2.3,Gilt}},F.Along(),9,2);
        Mouth(Jar,F.At(227.6,0.,66.2),F.Out()*.93+V(0.,0.,.36),2.4,Gilt,9);
        TArray<V> Jet;
        for(int J=0;J<=9;++J)
        {
            const double Fall=J/9.;
            Jet.Add(F.At(228.+12.5*Fall,0.,66.6+4.9*Fall-62.5*Fall*Fall));
        }
        Stem(Jar,Jet,1.8,1.3,Blend(Brook,Shallows,.3),Blend(Brook,Foam,.55),7);
    }
}

// Two half floors hang off the front walls, 34 cm inside the open petals.
void FGardener::Gallery()
{
    for(int K=0;K<2;++K)
    {
        const double S=K?-1.:1.;
        const FSide Corner=Facet(K?7:1);
        const int Id=Balconies[K]=Make(Part::Floor,{Lights[K?7:1],Lights[0]});
        Body(Id,Lot,{326.,712.},Flip(S,0.,253.),{660.,Loft});
        Body(Id,Lot,{326.,555.},Flip(S,253.,410.),{660.,Loft});
        Body(Id,Corner,{-99.,12.},Flip(-S,32.,253.),{660.,Loft});
        // The inner stair lands at the -Y end, so that rail stops short of it.
        const int Guard=Make(Part::Timber,{Id});
        Rail(Guard,V(337.,0.,Loft),V(337.,S*(K?222.:410.),Loft));
        Rail(Guard,V(332.,S*405.,Loft),V(555.,S*405.,Loft));
        if(!Ornate)continue;
        Boards(Id,{Point(326.,0.),Point(326.,S*410.),Point(555.5,S*410.),Point(712.,S*253.5),Point(712.,0.)},
               Loft,20.,0.,Cedar);
        Trim(Id,Lot,{324.,328.},Flip(S,0.,410.),{662.,672.},Gilt);
        // Curled brackets carry the overhang back into the closed corner bay.
        for(double Y:{-150.,20.})
        {
            TArray<V> Knee;
            for(int J=0;J<=11;++J)
            {
                const double Angle=Quarter*J/11.;
                Knee.Add(Corner.At(-12.-150.*(1.-cos(Angle)),S*Y,506.+150.*sin(Angle)));
            }
            Moulding(Id,Knee,Corner.Along(),7.,7.,7.,Plum);
            Ball(Id,Knee[0],V(11.),Gilt,14);
        }
        Beam(Id,V(690.,S*4.,650.),V(690.,S*240.,650.),14.,10.,Plum);
        Lantern(Id,V(470.,S*196.,661.),30.,21.);
    }
    const int Climb=Kit.Stairs(V(-146.,-315.,Storey),0.,476.,Storey,170.,Cedar,Plum);
    Kit.RestOn(Climb,Lofts[1]);
    Kit.RestOn(Climb,Balconies[1]);
    for(int S:{-1,1})Banister(Climb,V(-146.,-315.,Storey),V(330.,-315.,Loft),V(0.,S*90.,0.));
}

// A looping vine frames an opening. The middle stays clear for a view, a
// shot or a landing.
void FGardener::Wreath(int Id,const FSide& F)
{
    if(!Ornate)return;
    constexpr int Steps=72;
    TArray<V> Path;
    for(int K=0;K<=Steps;++K)
    {
        const double Angle=K*Round/Steps,Curl=9.*Angle,X=cos(Angle),Y=sin(Angle);
        // Between a circle and a square, so it hugs the corners.
        const double Size=pow(pow(FMath::Abs(X),5.)+pow(FMath::Abs(Y),5.),-.2);
        Path.Add(BudAt(F,.315+(.165+.013*cos(Curl))*Size*Y,(.88+.05*cos(Curl))*Size*X,17.+8.*sin(Curl)));
    }
    const V Away=(F.Out()+V(0.,0.,.35)).GetSafeNormal();
    Vine(Id,Path,5.4,Away,21.,6);
    // One more blossom keeps up the rhythm and covers the join of the loop.
    Blossom(Id,Path[0]+Away*7.7,Away,21.,Pearl,0.);
    for(int K=-2;K<=2;++K)Tassel(Id,BudAt(F,.472,K*.36,-3.),F.Along(),38.-5.*FMath::Abs(K),6.,K%2?Celadon:Rose,.5);
}

// Eight petals close the bud. Four are glazed roof, two are painted glass and
// the two on the long axis stand open, so the gallery has sky and a way in.
void FGardener::Petals()
{
    constexpr double Joints[]={0.,.2,.4,.6,.8,.9,1.};
    constexpr double Torn[]={.47,.6,.8,.9,1.};
    auto Puff=[](double T){return 6.+30.*pow(sin(UE_DOUBLE_PI*FMath::Clamp(T,.001,.999)),.8);};
    for(int K=0;K<8;++K)
    {
        const FSide F(Heart,K*Eighth);
        const bool Open=K%4==0,Glass=K%4==2;
        const double Full=Glass?.15:1.;
        const int Id=Make(Glass?Part::Glass:Part::Roof,{Ribs[(K+7)%8],Ribs[K]},Glass?140:0);
        // Each plate splits the swell of the petal, so feet land on the glaze.
        auto Plate=[&](double Low,double High)
        {
            Backing(Id,BudAt(F,Low,-1.,0.),BudAt(F,Low,1.,0.),BudAt(F,High,1.,0.),BudAt(F,High,-1.,0.),
                    16.,-.5*Full*Puff((Low+High)*.5));
        };
        if(Open)
        {
            Plate(0.,.15);
            for(int J=0;J+1<UE_ARRAY_COUNT(Torn);++J)Plate(Torn[J],Torn[J+1]);
        }
        else for(int J=0;J+1<UE_ARRAY_COUNT(Joints);++J)Plate(Joints[J],Joints[J+1]);
        if(!Ornate)continue;

        // An open petal curls up along its lower edge.
        auto Lip=[&](double T){return Open && T>.4?17.*FMath::Square(FMath::Max(0.,1.-(T-.47)/.12)):0.;};
        auto SkinAt=[&](double T,double S)
        {
            const double Swell=Full*Puff(T)*(1.-S*S);
            const double Streak=Glass?0.:.084*Quilt(T,S,4.)+.068*Crease(S);
            return BudAt(F,T,.985*S,Swell*(1.+Streak)+Lip(T));
        };
        auto Skin=[&](double Low,double High,int Rows,int Cols)
        {
            auto Climb=[&](double U){return FMath::Lerp(Low,High,Open && Low>.4?pow(U,1.35):U);};
            Sheet(Kit.Art(Id),Rows,Cols,[&](double U,double W)
            {
                return SkinAt(Climb(U),1.-2.*W);
            },[&](double U,double W)
            {
                const double T=Climb(U),S=2.*W-1.;
                if(Glass)return Shade(Blend(Blend(Aqua,Honey,2.*T),Dawn,2.*T-1.),.96+.04*cos(3.*UE_DOUBLE_PI*S));
                const double Rib=Wash(S,.086),Edge=FMath::Square(S*S);
                const double Bloom=1.55*(T-.41)+.32*Edge+.07*sin(5.*S+3.*T+K);
                const Glaze Field=Blend(Blend(Damask,Rose,2.4*T),Blush,Bloom);
                return Shade(Blend(Field,Pearl,.24*Edge+.085*Rib),.93+.09*Quilt(T,S,4.)+.04*Rib);
            });
        };
        if(Glass)
        {
            Skin(0.,1.,24,12);
            for(double S:{-.34,.34})
            {
                TArray<V> Lead;
                for(int J=0;J<=24;++J)Lead.Add(BudAt(F,J/24.,S,6.));
                Stem(Id,Lead,6.,4.,Rosewood,8);
            }
            for(double T:{.02,.2,.4,.6,.8})Beam(Id,BudAt(F,T,-1.,4.),BudAt(F,T,1.,4.),5.,5.,Rosewood);
            // An arch of bent cane links each pair of mullions.
            for(int J=-1;J<=1;++J)
            {
                TArray<V> Bowed;
                for(int N=0;N<=18;++N)
                {
                    const double A=UE_DOUBLE_PI*N/18.;
                    Bowed.Add(SkinAt(.2+.195*sin(A),.666*J+.329*cos(A)));
                }
                Stem(Id,Bowed,3.2,3.2,Larch,7);
            }
            continue;
        }
        const double Low=Open?.47:0.;
        Skin(Low,1.,Open?23:34,20);
        // The gilded midrib stands above a fan of paired veins. The pairs
        // fade from copper to warm pink and sink into the glaze at the tip.
        TArray<V> Vein;
        const V Finish=F.Out()*.6+V(0.,0.,.8);
        if(!Open)Vein.Add(BudAt(F,0.,0.,-3.));
        for(int J=0;J<=26;++J)
        {
            const double T=FMath::Lerp(Low+(Open?.006:.02),.98,J/26.);
            Vein.Add(SkinAt(T,0.)+Finish*.8);
        }
        Stem(Id,Vein,5.5,2.6,Gilt,9);
        for(int N=0;N<(Open?2:3);++N)for(double S:{-1.,1.})
        {
            const double Root=Low+(Open?.038+.146*N:.082+.185*N);
            const double Climb=(Open?.20:.283)+.012*sin(K+S);
            TArray<V> Sprig;
            for(int J=0;J<=15;++J)
            {
                const double U=J/15.;
                Sprig.Add(SkinAt(Root+Climb*U,S*(.84+.043*sin(K+N))*U*(1.51-.51*U)));
            }
            Stem(Id,Sprig,3.65,.9,Blend(Damask,Gilt,.42),Blend(Blush,Gilt,.26),7,ShutTip);
        }
        if(!Open)continue;
        Ball(Id,Vein[0],V(8.5),Gilt,12);
        // A low sill of the same glaze covers a crouched player on the gallery.
        Skin(0.,.15,3,8);
        Spar(Id,BudAt(F,.15,-1.,3.),BudAt(F,.15,1.,3.),10.,7.,Plum);
        Beam(Id,BudAt(F,.156,-1.,8.),BudAt(F,.156,1.,8.),4.,3.,Gilt);
        Spar(Id,BudAt(F,.47,-1.,0.),BudAt(F,.47,1.,0.),7.,8.,Plum);
        Wreath(Id,F);
    }
}

// The crown locks four ribs together, and a ceramic orchid six metres across
// grows from it. It looks down the footpath and names the place from afar.
void FGardener::Crown()
{
    const int Cap=Make(Part::Roof,{Ribs[0],Ribs[3],Ribs[4],Ribs[7]},220);
    const FSide F(Heart,Eighth*.5);
    Body(Cap,F,{-92.,92.},{-92.,92.},{1318.,1386.});
    const int Flower=Make(Part::Roof,{Cap},150);
    const V Throne(126.,0.,1640.),Look(cos(.31),0.,sin(.31)),Up(-sin(.31),0.,cos(.31)),Side(0.,1.,0.);
    struct FBlade{double Angle,Long,Wide,Back;};
    constexpr FBlade Blades[]={{1.36,300.,148.,0.},{-1.36,300.,148.,0.},{0.,285.,94.,-10.},{2.45,268.,88.,-10.},{-2.45,268.,88.,-10.}};
    for(const FBlade& B:Blades)
    {
        const V Way=Up*cos(B.Angle)+Side*sin(B.Angle);
        Kit.Block(Flower,Throne+Way*(B.Long*.5)+Look*(B.Back-2.),V(B.Long*.42,B.Wide*.62,8.),
                  FRotationMatrix::MakeFromXZ(Way,Look).ToQuat());
    }
    Kit.Block(Flower,Throne,V(34.,34.,34.),Toward(Look));
    Kit.Block(Flower,V(96.,0.,1500.),V(15.,15.,116.));
    if(!Ornate)return;

    // The dome keeps to plain drums, so that tiles can still be laid on it.
    Turned(Cap,Heart,1322.,1322.,0.,126.,Plum,40,F.Turn);
    Spun(Cap,Heart,F.Turn,{{126.,1321.,Shade(Gilt,.72)},{129.,1328.,Gilt},{127.,1336.,Gilt},{118.,1342.,Shade(Gilt,.84)},{113.5,1352.5,Gilt}},40);
    Turned(Cap,Heart,1352.,1374.,112.,82.,Lagoon,40,F.Turn);
    Turned(Cap,Heart,1374.,1392.,82.,24.,Jade,40,F.Turn);
    // An eight-petal ceiling rose joins the warm faces of the timbers.
    // Its leaf tips turn down over the socket of the paper lantern.
    const V Boss=Heart+V(0.,0.,1322.);
    const Q Down(V::RightVector,UE_DOUBLE_PI);
    Spun(Cap,Boss,Down,{{102.,-2.,Plum},{102.,1.,Rosewood},{97.,5.,Larch},{93.,6.8,Gilt},
        {88.,6.,Champagne},{85.,2.4,Rosewood},{82.,-2.,Plum}},48);
    Spun(Cap,Boss,Down,{{32.,-2.,Rosewood},{33.,4.,Larch},{32.,6.,Gilt},{26.,9.,Champagne},
        {19.,11.,Lagoon},{13.,16.,Jade},{9.,16.,Gilt},{7.,18.,Gilt},{0.,18.,Plum}},32,.032);
    Lantern(Cap,V(100.,0.,1323.),150.,46.);
    for(int K=0;K<8;++K)
    {
        const double A=K*Eighth;
        const V Way(cos(A),sin(A),0.),Cross(Way.Y,-Way.X,0.);
        Sheet(Kit.Art(Cap),12,8,[&](double U,double W)
        {
            const double S=2.*W-1.,Wave=sin(UE_DOUBLE_PI*U);
            const double Proud=Wave*(10.*(1.-S*S)+4.*Crease(S))-1.2;
            return Boss+Way*(22.+68.*U)+Cross*(S*20.*Wave)+V(0.,0.,-Proud);
        },[&](double U,double W)
        {
            const double S=2.*W-1.;
            return Blend(Blend(K%2?Rosewood:Lagoon,K%2?Rose:Jade,U),Champagne,.76*Crease(S));
        },ShutFoot|ShutTip);
    }
    for(int K=0;K<4;++K)
    {
        const double Angle=(K*2+1)*Eighth;
        const V Way(cos(Angle),sin(Angle),0.),Cross(-Way.Y,Way.X,0.);
        auto SepalAt=[&](double U,double W)
        {
            const double S=Gather(2.*W-1.),Fade=1.-pow(U,6.);
            const double Flute=9.*S*S+5.*Crease(S)+1.9*Quilt(U,S,4.)+1.8*S*sin(14.*U+K);
            return Heart+V(0.,0.,1386.+72.*U-150.*U*U+Fade*Flute)+Way*(22.+246.*U)+Cross*(S*38.*sin(UE_DOUBLE_PI*(.14+.86*U)));
        };
        Sheet(Kit.Art(Cap),22,14,SepalAt,[](double U,double W)
        {
            const double S=Gather(2.*W-1.);
            return Shade(Blend(Frond,Sprout,.7*U+.15*(1.+S)),.85+.09*S+.14*Quilt(U,S,4.)+.24*Crease(S));
        },ShutTip);
        TArray<V> Midrib;
        for(int J=0;J<=20;++J)Midrib.Add(SepalAt(J/22.,.5));
        Stem(Cap,Midrib,2.6,1.,Celadon,Sprout,7,ShutTip);
    }

    // The stem ends in a calyx, and everything else grows out of that.
    const Q Gaze=Q::FindBetweenNormals(V::UpVector,Look);
    Stem(Flower,Drawn({V(100.,0.,1380.),V(89.,0.,1450.),V(89.,0.,1530.),V(101.,0.,1600.),Throne-Look*15.},4),22.,15.,Shade(Frond,.78),Frond,12);
    Spun(Flower,Throne,Gaze,{{0.,-46.,Shade(Frond,.7)},{14.,-42.,Shade(Frond,.84)},{24.,-32.,Frond},{27.,-17.,Blend(Frond,Sprout,.5)},{23.,-2.,Sprout}},14);
    const Glaze Wine(0x972755,.41f),Coral(0xff7892,.37f),Ivory(0xffedce,.3f);
    const Glaze Rouge(0xe3487b,.33f,.08f),Mulberry(0x851345,.39f,.06f);
    for(const FBlade& B:Blades)
    {
        // Each blade rolls back at the shoulder. The two broad wings cup
        // forward, clear of the sepals. Their hems turn back in shallow waves.
        const bool Wing=B.Back==0.;
        const double Set=Wing?7.:(B.Angle<0.?-29.:-13.),Phase=3.3*B.Angle+.86;
        const int Rows=Wing?44:36,Cols=Wing?34:28;
        const V Way=Up*cos(B.Angle)+Side*sin(B.Angle),Cross=Look^Way;
        auto On=[&](double U,double W)
        {
            const double A=UE_DOUBLE_PI*U,T=.5-.5*cos(A),Arch=sin(A);
            const double S=Gather(2.*W-1.),Edge=S*S;
            const double Ripple=sin(8.*A+Phase+2.1*S)+.48*sin(13.*A-Phase-3.*S);
            const double Width=B.Wide*Arch*(Wing?.62+.99*T-.54*T*T:.98-.21*T);
            const double Across=Width*S*(1.+.036*Edge*Ripple)+7.*Arch*Arch*sin(Phase+2.*T);
            const double Length=14.+(B.Long-4.)*T+Arch*Arch*(5.*S*sin(Phase)+4.8*Edge*Ripple);
            const double Roll=Arch*(Edge*(21.+7.6*Ripple)+8.*S*sin(6.4*T+Phase));
            const double Fold=Arch*(6.4*Wash(S,.105)+1.8*Quilt(T,S,4.));
            const double Lean=Set+(Wing?34.:23.)*Arch*Arch-48.*T*T+Roll+Fold;
            return Throne+Way*Length+Cross*Across+Look*Lean;
        };
        Sheet(Kit.Art(Flower),Rows,Cols,On,[&](double U,double W)
        {
            const double T=.5-.5*cos(UE_DOUBLE_PI*U),S=Gather(2.*W-1.),Edge=FMath::Abs(S);
            const double Stain=.12*sin(13.*S+Phase+2.*T)+.055*cos(25.*S-6.*T);
            const double Tint=1.7*T+.4*Edge*Edge+Stain*sin(UE_DOUBLE_PI*U);
            const Glaze Base=Blend(Wine,Wing?Coral:Rose,2.9*T+.2*Edge);
            const Glaze Silk=Blend(Blend(Base,Blush,Tint-.2),Ivory,Tint-.79);
            const double Flush=Wash(Edge-.84,.16)*(.22+.14*sin(14.*T+Phase));
            return Shade(Blend(Silk,Rouge,Flush),.96+.055*Quilt(T,S,4.)+.07*Wash(S,.09));
        },ShutFoot|ShutTip);

        // The gilt wire visits every knot around the hem, including the
        // single one at the tip. The relief starts underneath the calyx.
        TArray<V> Rim,Rib;
        for(int K=0;K<=2*Rows;++K)Rim.Add(On(1.-FMath::Abs(K-Rows)/double(Rows),K<Rows?0.:1.));
        Stem(Flower,Rim,3.1,3.1,Gilt,8);
        for(int K=0;K<=Rows-4;++K)
            Rib.Add(On(double(K)/Rows,.5)-Look*(K==Rows-4?1.3:.38));
        const Glaze Root=Blend(Rouge,Champagne,.45),Tip=Blend(Pearl,Ivory,.58);
        Stem(Flower,Rib,3.1,.85,Root,Tip,8,ShutTip);
        // Pairs of smaller veins spring from the midrib. They finish in
        // the glaze, just before the rim, each a little ahead of its mate.
        for(int S:{-1,1})for(int N=0;N<(Wing?4:3);++N)
        {
            const double Start=.145+.116*N+.019*sin(Phase+S*1.28);
            const double End=Start+.314+.025*sin(Phase+N);
            TArray<V> Path;
            for(int J=0;J<=15;++J)
            {
                const double T=J/15.,U=FMath::Lerp(Start,End,T*(.68+.32*T));
                const double W=.5+S*.446*sin(1.28*T);
                Path.Add(On(U,W)-Look*(J==15?2.8:.32));
            }
            Stem(Flower,Path,Wing?2.05:1.6,.62,Blend(Rouge,Blush,.42),Tip,6,ShutTip);
        }
    }
    // The slipper flares out of an amber throat. Two scallops turn back
    // toward the column, each with a ruffled edge and a raised nectary.
    const V Way=(Look*.74-Up*.67).GetSafeNormal(),Lift=Way^Side;
    auto Tongue=[&](double U,double W)
    {
        const double S=2.*W-1.,Flare=FMath::SmoothStep(.06,.49,U),Lip=pow(U,4.);
        const double Wave=sin(12.*S+.8)+.43*sin(19.*S-.5);
        const double Width=FMath::Lerp(15.,34.+58.*pow(sin(UE_DOUBLE_PI*(.08+.74*U)),1.4),Flare);
        const double Lobe=7.*Wash(FMath::Abs(S)-.48,.29)-6.*Wash(S,.18);
        const double Length=153.*U+Lip*(Lobe-13.*S*S+1.1*Wave);
        const double Ruffles=6.*Lip*Wave+4.*Flare*S*S*sin(15.*U-S);
        const double Curl=(42.-15.*U)*S*S*(.17+.83*Flare)-27.*U*U+Ruffles;
        const double Keel=7.*Wash(FMath::Abs(S)-.28,.165)*sin(UE_DOUBLE_PI*U);
        return Throne+Look*14.+Way*Length+Side*(S*Width)+Lift*(Curl+Keel);
    };
    constexpr int Rows=32,Cols=40;
    Sheet(Kit.Art(Flower),Rows,Cols,Tongue,[&](double U,double W)
    {
        const double S=FMath::Abs(2.*W-1.),Ridge=Wash(S-.28,.15);
        const double Glow=1.-FMath::SmoothStep(.12,.54,U+.08*S-.21*Ridge);
        const Glaze MouthPaint=Blend(Mulberry,Rouge,.48*S+FMath::SmoothStep(.28,.9,U));
        const Glaze Silk=Blend(MouthPaint,Blush,.28*pow(U,4.)+.1*Ridge);
        return Shade(Blend(Silk,Throat,Glow),.92+.09*Quilt(U,S,3.4)+.2*Ridge);
    });
    TArray<V> Hem;
    for(int K=0;K<=Rows;++K)Hem.Add(Tongue(double(K)/Rows,0.));
    for(int K=1;K<Cols;++K)Hem.Add(Tongue(1.,double(K)/Cols));
    for(int K=Rows;K>=0;--K)Hem.Add(Tongue(double(K)/Rows,1.));
    Stem(Flower,Hem,2.3,2.3,Gilt,8);
    for(int S:{-1,1})
    {
        TArray<V> Crest;
        for(int K=0;K<=18;++K)
        {
            const double U=.045+.74*K/18.;
            Crest.Add(Tongue(U,.5+S*.139));
        }
        Stem(Flower,Crest,4.3,.9,Throat,Blush,9,ShutTip);
        // Tiny drops of ruby glaze follow the sides of the channel. At a
        // curve each one is turned onto the petal's own tangent plane.
        for(int J=0;J<7;++J)
        {
            const double U=(9.+J)/Rows,W=.5+S*(J%2?12.:9.)/Cols;
            const V Run=Tongue(U+.01,W)-Tongue(U-.01,W);
            const V Normal=(Run^(Tongue(U,W+.01)-Tongue(U,W-.01))).GetSafeNormal();
            const double R=1.85+.8*cos(.83*J+S);
            Spun(Flower,Tongue(U,W),Q::FindBetweenNormals(V::UpVector,Normal),
                {{R,-1.2,Wine},{R,.3,Mulberry},{.73*R,.93,Wine},{0.,1.2,Rouge}},10);
        }
    }
    // A rolled cup and the curved porcelain column, with paired pollen sacs.
    const Glaze Warm(0xffb648,.4f,0.f,.85f);
    Spun(Flower,Throne,Gaze,{{0.,-7.,Shade(Warm,.52)},{19.,-4.,Shade(Warm,.6)},{21.,10.,Shade(Warm,.8)},
        {25.,21.,Warm},{34.,30.,Warm},{38.,34.,Champagne},{38.7,37.,Gilt},{37.,39.,Champagne},
        {33.,39.,Warm},{29.,37.,Warm},{22.,31.,Shade(Warm,.68)},{12.,26.,Wine},{0.,25.,Mulberry}},40,.018);
    auto Axis=[&](double Depth,double Height){return Throne+Look*Depth+Up*Height;};
    Bent(Flower,{{Axis(16.,3.),10.,12.,Wine},{Axis(29.,12.),12.,12.,Rose},
        {Axis(44.,18.),14.,12.,Pearl},{Axis(58.,18.),17.,11.,Ivory},
        {Axis(67.,14.),14.,8.,Ivory},{Axis(71.,10.),8.,4.,Pearl},{Axis(72.,7.),0.,0.,Rose}},Side,20,4);
    for(int S:{-1,1})
        Spun(Flower,Axis(64.,7.)+Side*(S*6.),Gaze,
            {{0.,-5.,Shade(Throat,.7)},{5.,-2.,Throat},{5.1,4.,Warm},{3.6,7.,Throat},{0.,8.,Champagne}},14);
    // Two silk streamers show the wind to anyone dropping in.
    for(int S:{-1,1})Tassel(Flower,Throne-Look*24.+Side*(S*32.),Side,232.,9.,S>0?Rose:Celadon,2.1);
}

// Loose cover on the hall floor, set off the line from door to bath.
void FGardener::Hall()
{
    // The oldest plant in the house owns the middle. Its stems arch through
    // the well between the two stairs and never cross a landing.
    const V Tub(90.,-20.,0.);
    const int Planter=Make(Part::Prop,{},170);
    for(int K=0;K<2;++K)Kit.Block(Planter,Tub+V(0.,0.,29.),V(50.,50.,35.),Q(V::UpVector,K*Eighth));
    Kit.Block(Planter,Tub+V(0.,0.,158.),V(10.,10.,98.));
    // The potting bench is a cupboard, solid from floor to top.
    const FSide Wall=Facet(7);
    const int Bench=Make(Part::Prop,{});
    Solid(Bench,Wall,{-74.,-18.},{-106.,106.},{-6.,84.},Umber);
    Solid(Bench,Wall,{-82.,-18.},{-113.,113.},{84.,92.},Cedar);
    // Glaze jars fill the space under the first flight.
    const int Rack=Make(Part::Prop,{});
    Body(Rack,Lot,{-10.,110.},{252.,378.},{-6.,117.});
    if(!Ornate)return;

    // A round tub of blue glaze on a timber foot. The paler glaze of its rolled lip has
    // run down over the blue.
    const Glaze Blue=Glossy(Lagoon),Pale=Glossy(Celadon),Edge=Worn(Celadon,.5);
    Spun(Planter,Tub,Q::Identity,{{57.,-4.,Shade(Plum,.76)},{57.6,8.,Plum},{55.6,12.,Shade(Plum,1.2)},{52.,12.6,Plum}},32);
    Thrown(Planter,Tub,{{52.4,12.,Shade(Blue,.62)},{56.6,26.,Blue},{61.4,45.,Shade(Blue,1.1)},
        {61.4,45.,Pale},{62.8,51.4,Shade(Pale,.74)},{67.2,53.8,Shade(Celadon,.9)},{68.6,58.6,Celadon},
        {67.6,63.2,Edge},{64.4,65.6,Shade(Edge,1.06)},{59.4,65.,Celadon},{56.6,59.4,Shade(Celadon,.6)}},32);
    Spun(Planter,Tub,Q::Identity,{{58.6,60.4,Shade(Soil,.8)},{32.,63.6,Soil},{0.,65.4,Shade(Soil,1.15)}},16);
    Stem(Planter,Drawn({Tub+V(0.,0.,56.),Tub+V(3.,-2.,130.),Tub+V(-3.,3.,200.),Tub+V(0.,0.,262.)},4),13.,8.,Shade(Umber,.78),Umber,9);
    Spun(Planter,Tub+V(0.,0.,262.),Q::Identity,{{8.4,-2.,Umber},{6.6,3.6,Shade(Umber,1.1)},{0.,5.6,Shade(Umber,1.2)}},9);
    struct FSpray{double Angle,Reach,Tall;};
    constexpr FSpray Sprays[]={{.55,205.,640.},{2.45,196.,520.},{3.95,176.,700.},{5.5,170.,450.}};
    for(const FSpray& Spray:Sprays)
    {
        const V Way(cos(Spray.Angle),sin(Spray.Angle),0.),Cross(-Way.Y,Way.X,0.);
        TArray<V> Path;
        for(int K=0;K<=12;++K)
        {
            const double U=K/12.;
            Path.Add(Tub+Way*(6.+Spray.Reach*pow(U,1.7))+V(0.,0.,120.+Spray.Tall*sin(2.05*U)));
        }
        Stem(Planter,Drawn(Path,2),6.4,2.4,Shade(Frond,.76),Frond,7);
        // The blossoms hang in two ranks on stalks of their own. Each looks out
        // to its side, so the stem never runs through a petal and no blossom
        // cuts into the next. The last one looks straight ahead.
        for(int K=7;K<=12;++K)
        {
            const double Size=46.-3.4*(K-7),Rank=K%2?1.:-1.;
            V Facing=Way*.86-V(0.,0.,.5),Seat=Path[K];
            if(K<12)
            {
                const V Run=(Path[K+1]-Path[K-1]).GetSafeNormal();
                Facing=Way*.5+Cross*(Rank*.72)-V(0.,0.,.1*(K-6));
                Facing-=Run*(.3*(Facing|Run));
                Seat+=Cross*(Rank*.6*Size)-V(0.,0.,6.);
                Stem(Planter,Drawn({Path[K],Path[K]+Cross*(Rank*.32*Size)+V(0.,0.,3.),Seat},2),2.2,1.8,Frond,5);
            }
            Facing=Facing.GetSafeNormal();
            Blossom(Planter,Seat+Facing*1.5,Facing,Size,K%2?Petal:Pearl,K*.9);
            // Half of the hall sees them from behind, so a calyx closes the back on its stalk.
            Spun(Planter,Seat+Facing*1.5,Q::FindBetweenNormals(V::UpVector,Facing),{{0.,-.04*Size,Shade(Frond,.8)},{.13*Size,.08*Size,Frond}},6);
        }
    }
    for(int K=0;K<6;++K)
    {
        // Strap leaves, narrow at the foot so that they clear each other there.
        const double Angle=K*Round/6.+.3,Rise=96.+14.*(K%3);
        const V Way(cos(Angle),sin(Angle),0.),Cross(-Way.Y,Way.X,0.);
        Sheet(Kit.Art(Planter),10,6,[&](double U,double W)
        {
            const double S=Gather(2.*W-1.),Half=15.*pow(FMath::Max(0.,sin(UE_DOUBLE_PI*(.05+.95*pow(U,.85)))),.8),Fade=1.-pow(U,6.);
            return Tub+Way*(12.+50.*U)+Cross*(S*Half)+V(0.,0.,60.+Rise*sin(1.9*U)+Fade*(5.*S*S+1.6*Crease(S)));
        },[&](double U,double W)
        {
            const double S=Gather(2.*W-1.);
            return Shade(Blend(Frond,Sprout,.3*(K%2)+.6*U),(S<0.?.9:1.)*(.8+.2*U)+.2*Crease(S));
        },ShutTip);
    }

    for(int J=-1;J<=1;++J)
    {
        Trim(Bench,Wall,{-77.,-73.},{J*69.-30.,J*69.+30.},{9.,77.},Cedar);
        Ball(Bench,Wall.At(-79.,J*69.+22.,46.),V(4.),Gilt,10);
        const V Pot=Wall.At(-44.,J*62.-14.,92.);
        Crock(Bench,Pot,10.,15.,21.,J?Rose:Jade);
        for(int K=0;K<3;++K)
        {
            const double Angle=K*Round/3.+J;
            Leaf(Bench,Pot+V(0.,0.,17.),Pot+V(17.*cos(Angle),17.*sin(Angle),47.),V::UpVector,7.,K?Frond:Sprout);
        }
        if(!J)continue;
        Stem(Bench,{Pot+V(0.,0.,17.),Pot+V(1.6,-1.,36.),Pot+V(0.,0.,52.)},1.2,.8,Frond,4);
        Blossom(Bench,Pot+V(0.,0.,52.),V::UpVector,13.,Petal,J);
    }
    // The watering can was set down a little askew, and its spout clears the last plant.
    WateringCan(Bench,Wall.At(-52.,90.,92.),Wall.Along()*-cos(.22)-Wall.Out()*sin(.22));

    for(double Z:{3.,58.,114.})Trim(Rack,Lot,{-12.,112.},{250.,380.},{Z-3.,Z+3.},Cedar);
    Trim(Rack,Lot,{-8.,108.},{313.,317.},{1.,114.},Umber);
    for(double X:{-8.,108.})for(double Y:{254.,376.})Trim(Rack,Lot,{X-4.,X+4.},{Y-4.,Y+4.},{-4.,118.},Plum);
    const Glaze Wares[]={Jade,Rose,Celadon,Lagoon,Blush,Cream};
    for(int Row=0;Row<2;++Row)for(int J=0;J<3;++J)for(int S:{-1,1})
    {
        const V Foot(16.+34.*J,315.+S*32.,6.+55.*Row);
        const Glaze& Ware=Wares[(Row*2+J+(S>0?3:0))%6];
        const double Wide=14.-1.5*((J+Row)%2);
        // Each was dipped again by the neck, in a paler mix of the same glaze. A gilt
        // collar and a dark stopper close it.
        const Glaze Coat=Glossy(Ware),Dip=Glossy(Worn(Ware,.24));
        Thrown(Rack,Foot,{{8.,0.,Shade(Coat,.6)},{.83*Wide,6.6,Shade(Coat,.86)},{Wide,16.,Coat},{.975*Wide,25.,Coat},
            {.975*Wide,25.,Dip},{.76*Wide,31.8,Shade(Dip,1.1)},{6.1,37.,Shade(Dip,.88)}},14);
        Spun(Rack,Foot,Q::Identity,{{6.2,36.6,Shade(Gilt,.76)},{8.1,38.8,Gilt},{8.2,41.4,Gilt},{6.8,42.4,Shade(Gilt,1.1)},
            {6.8,42.4,Plum},{0.,43.,Shade(Plum,1.2)}},14);
    }
}

// Round painted lights with a bevelled timber rim, on both faces of a wall. Lights
// that touch share one bar, the way soap bubbles share a wall, so that no rim cuts
// into another. Most of them hang at eye height and stand dark against pale plaster.
void FGardener::Porthole(int Id,const FSide& F,std::initializer_list<FLight> Cluster)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    // The rim, from its foot in the plaster over the crest to the glass: how far out
    // and how high it stands, which way it leans the light, and its tone.
    struct FStep{double Out,Rise,Lean,Light;};
    constexpr FStep Rim[]={{8.,-.5,4.4,.8},{6.8,4.8,1.3,1.},{3.,6.,-.56,1.2},{0.,1.,-1.67,.7}};
    constexpr int Steps=UE_ARRAY_COUNT(Rim);
    for(const FLight& Each:Cluster)for(int S:{-1,1})
    {
        const V Middle=F.At(S*10.,Each.Y,Each.Z),Way=F.Out()*S;
        auto Put=[&](double Angle,double Reach,double Rise,double Lean,const Glaze& Coat)
        {
            const V Spoke=F.Along()*cos(Angle)+V(0.,0.,sin(Angle));
            Pin(Mesh,FKnot{Middle+Spoke*Reach+Way*Rise,Way+Spoke*Lean,Coat});
        };
        // A shared bar squeezes some faces shut. Those are left out.
        auto Fill=[&](int A,int B,int D)
        {
            const V Area=(Mesh.P[B]-Mesh.P[A])^(Mesh.P[D]-Mesh.P[A]);
            if(Area.SizeSquared()>.01)Mesh.Tri(A,S>0?D:B,S>0?B:D);
        };
        const int First=Mesh.P.Num();
        for(int K=0;K<Each.Sides;++K)
        {
            const double Angle=K*Round/Each.Sides;
            // Two rims stand equally high along the middle of their bar. Each of them
            // stops a hair beyond that line, so nothing shows between them.
            double Room=Rim[0].Out;
            for(const FLight& Other:Cluster)
            {
                const double Dy=Other.Y-Each.Y,Dz=Other.Z-Each.Z,More=Each.Radius-Other.Radius;
                const double Near=Dy*cos(Angle)+Dz*sin(Angle)-More;
                if(Near>1.)Room=FMath::Clamp((Dy*Dy+Dz*Dz-More*More)/(2.*Near)-Each.Radius+.3,Rim[2].Out,Room);
            }
            for(int J=0;J<Steps;++J)
            {
                const FStep& Ring=Rim[J];
                if(Ring.Out<=Room)
                {
                    Put(Angle,Each.Radius+Ring.Out,Ring.Rise,Ring.Lean,Shade(J==2?Larch:Rosewood,Ring.Light));
                    continue;
                }
                // A cut through the crest is lit straight on, which carries the light
                // from one rim to the next. Lower down it only shortens the flank.
                const int Side=Room>Rim[1].Out?0:1;
                const double Share=(Room-Rim[Side+1].Out)/(Rim[Side].Out-Rim[Side+1].Out);
                Put(Angle,Each.Radius+Room,FMath::Lerp(Rim[Side+1].Rise,Rim[Side].Rise,Share),Side?0.:Ring.Lean,Shade(Rosewood,Side?1.1:Ring.Light));
            }
        }
        for(int K=0;K<Each.Sides;++K)for(int J=0;J+1<Steps;++J)
        {
            const int A=First+K*Steps+J,B=First+(K+1)%Each.Sides*Steps+J;
            Fill(A,B+1,A+1);
            Fill(A,B,B+1);
        }
        // Iridescent glass catches a crescent of morning light across
        // one shoulder and a cooler reflection of the water at its foot.
        const int Edge=Mesh.P.Num(),Panes=Each.Sides,Belly=Edge+Panes,Peak=Belly+Panes;
        for(int J=0;J<2;++J)for(int K=0;K<Panes;++K)
        {
            const double A=K*Round/Panes,Light=Wash(A-(S>0?2.23:.91),.48);
            const double Height=2.2+.06*Each.Radius;
            const Glaze Stain=Blend(Each.Paint,Lagoon,.15*(1.-sin(A)));
            const Glaze Glass=J?Blend(Stain,Glaze(0xfffde8,.13f,.04f,.35f),.66*Light):Shade(Stain,.71+.12*sin(A));
            Put(A,J?Each.Radius*.72:Each.Radius+2.2,J?.71*Height:.9,J?.24:.5,Glass);
        }
        Put(0.,0.,2.2+.06*Each.Radius,0.,Shade(Each.Paint,1.06));
        for(int K=0;K<Panes;++K)
        {
            const int Next=(K+1)%Panes;
            Fill(Edge+K,Edge+Next,Belly+Next);
            Fill(Edge+K,Belly+Next,Belly+K);
            Fill(Belly+K,Belly+Next,Peak);
        }
    }
}
// Three lights that rise like bubbles, the mark of the bath.
void FGardener::Bubbles(int Id,const FSide& F,double Y,double Z)
{
    Porthole(Id,F,{{Y-24.,Z-6.,37.,Aqua,28},{Y+38.,Z+22.,23.,Honey,24},{Y+26.,Z-36.,14.,Dawn,20}});
}

// Plaster on a tiled foot, between two posts and under a timber plate.
void FGardener::BathWall(int Id,const FSide& F,FSpan Y,double Top)
{
    Solid(Id,F,{-10.,10.},Y,{-20.,Top},Plaster);
    if(!Ornate)return;
    Dado(Id,F,{Y.Lo+1.,Y.Hi-1.});
    // A narrow glazed transom runs under the eave. Crossing strips of
    // larch and lacquer sit at different depths in front of the light.
    const double Low=Top-57.,High=Top-21.;
    for(int S:{-1,1})Pane(Id,F,S*10.6,{Y.Lo+9.,Y.Hi-9.},{Low,Low},{High,High},Dawn,Honey);
    const int Cells=FMath::Max(2,FMath::RoundToInt32((Y.Hi-Y.Lo-28.)/78.));
    for(int S:{-1,1})
    {
        TArray<V> Trellis;
        for(int J=0;J<=2*Cells;++J)
        {
            const double Along=FMath::Lerp(Y.Lo+11.,Y.Hi-11.,.5*J/Cells);
            Trellis.Add(F.At(0.,Along,(J%2?S:-S)>0?High:Low));
        }
        Moulding(Id,Trellis,F.Out(),1.8,1.8,S>0?12.1:13.2,S>0?Larch:Rosewood);
    }
    Coping(Id,F,{-15.,15.},{Y.Lo+9.,Y.Hi-9.},{Low-5.,Low+2.},Rosewood);
    for(double Edge:{Y.Lo+7.,Y.Hi-7.})
    {
        Trim(Id,F,{-18.,18.},{Edge-7.,Edge+7.},{0.,Top-1.},Rosewood);
        Trim(Id,F,{-18.7,18.7},{Edge-2.7,Edge+2.7},{9.,Top-8.},Larch);
    }
    Coping(Id,F,{-14.,14.},Y,{Top-17.,Top-2.},Rosewood);
    Trim(Id,F,{-13.5,13.5},Y,{Top-22.,Top-17.},Gilt);
    // Two of these walls run on past the terrace floor as its parapet.
    if(Top>Storey)Coping(Id,F,{-17.,17.},Y,{Top-6.,Top+1.},Plum);
}

void FGardener::BathWalls()
{
    // Along runs towards -Y at the back, +X on the south side, +Y by the pond
    // and -X on the garden side.
    const FSide Back(V(-1080.,0.,0.),UE_DOUBLE_PI),South(V(-790.,-1060.,0.),-Quarter);
    const FSide Bank(V(-500.,0.,0.),0.),Yard(V(-790.,260.,0.),Quarter);
    RearRoom=Make(Part::Masonry,{});
    BathWall(RearRoom,Back,{500.,1060.},320.);
    RearWell=Make(Part::Masonry,{});
    BathWall(RearWell,Back,{120.,500.},435.);
    RearDeck=Make(Part::Masonry,{});
    BathWall(RearDeck,Back,{-270.,120.},435.);
    SouthWall=Make(Part::Masonry,{});
    BathWall(SouthWall,South,{-300.,300.},320.);
    PondWall=Make(Part::Masonry,{});
    BathWall(PondWall,Bank,{-1060.,-730.},320.);
    // The pond door leaves the bath under the bridge, 220 cm wide.
    DoorWall=Make(Part::Masonry,{});
    BathWall(DoorWall,Bank,{-510.,-250.},320.);
    Solid(DoorWall,Bank,{-10.,10.},{-730.,-510.},{288.,320.},Plaster);
    // The garden door looks straight down the length of the bath.
    GardenWall=Make(Part::Masonry,{});
    BathWall(GardenWall,Yard,{120.,300.},320.);
    BathWall(GardenWall,Yard,{-300.,-100.},320.);
    Solid(GardenWall,Yard,{-10.,10.},{-100.,120.},{290.,320.},Plaster);
    Column=Make(Part::Timber,{});
    Solid(Column,Lot,{-880.,-856.},{-502.,-478.},{-20.,320.},Plum);
    if(!Ornate)return;

    Bubbles(RearRoom,Back,780.,205.);
    Bubbles(RearWell,Back,210.,262.);
    Bubbles(RearDeck,Back,-110.,205.);
    for(int S:{-1,1})Bubbles(SouthWall,South,S*150.,205.);
    Bubbles(PondWall,Bank,-895.,200.);
    Bubbles(DoorWall,Bank,-380.,205.);
    Porthole(GardenWall,Yard,{{208.,205.,40.,Honey,28}});
    Porthole(GardenWall,Yard,{{-200.,205.,40.,Aqua,28}});
    const FSide PondDoor(V(-500.,-620.,0.),0.),YardDoor(V(-800.,260.,0.),Quarter);
    Trim(DoorWall,PondDoor,{-14.,14.},{-111.,111.},{287.,296.},Plum);
    Trim(GardenWall,YardDoor,{-14.,14.},{-111.,111.},{289.,298.},Plum);
    Braces(DoorWall,PondDoor,110.,288.,62.);
    Braces(GardenWall,YardDoor,110.,290.,64.);
    for(int S:{-1,1})
    {
        Beam(GardenWall,YardDoor.At(8.,S*146.,306.),YardDoor.At(48.,S*146.,306.),3.,3.,Plum);
        Lantern(GardenWall,YardDoor.At(38.,S*146.,305.),6.,15.);
    }
    Trim(Column,Lot,{-886.,-850.},{-508.,-472.},{-6.,18.},Lagoon);
    for(double Z:{24.,286.})Trim(Column,Lot,{-883.,-853.},{-505.,-475.},{Z,Z+7.},Gilt);
}

void FGardener::BathFloors()
{
    auto Slab=[&](std::initializer_list<int> Under,FSpan X,FSpan Y,double Angle,const Glaze& Paint)
    {
        const int Id=Make(Part::Floor,Under);
        Body(Id,Lot,X,Y,{320.,Storey});
        Boards(Id,{Point(X.Lo,Y.Lo),Point(X.Hi,Y.Lo),Point(X.Hi,Y.Hi),Point(X.Lo,Y.Hi)},Storey,20.,Angle,Paint);
        return Id;
    };
    RoomFloors[0]=Slab({RearRoom,SouthWall,PondWall},{-1092.,-490.},{-1072.,-766.},Quarter,Cedar);
    RoomFloors[1]=Slab({RearRoom,DoorWall,Column},{-1092.,-490.},{-766.,-490.},Quarter,Cedar);
    Decks[0]=Slab({DoorWall,Walls[4],Column},{-880.,-490.},{-490.,-90.},0.,Quoin);
    Decks[1]=Slab({GardenWall,Walls[4],RearDeck},{-880.,-490.},{-90.,270.},0.,Quoin);
    // The terrace wraps round the head of the open stair.
    Body(Decks[1],Lot,{-1092.,-880.},{66.,270.},{320.,Storey});
    Boards(Decks[1],{Point(-1092.,66.),Point(-880.,66.),Point(-880.,270.),Point(-1092.,270.)},Storey,20.,0.,Quoin);
    Trim(RoomFloors[0],Lot,{-1070.,-510.},{-782.,-766.},{302.,321.},Plum);
    Trim(Decks[0],Lot,{-878.,-510.},{-106.,-90.},{302.,321.},Plum);
    if(Ornate)
    {
        Lantern(RoomFloors[0],V(-640.,-880.,321.),12.,18.);
        Lantern(Decks[0],V(-620.,-320.,321.),12.,18.);
        Lantern(Decks[1],V(-900.,170.,321.),12.,18.);
    }
    const int Climb=Kit.Stairs(V(-978.,-420.,0.),Quarter,490.,Storey,176.,Quoin,Plum);
    Banister(Climb,V(-978.,-420.,0.),V(-978.,70.,Storey),V(94.,0.,0.));
}

void FGardener::BathRails()
{
    auto Guard=[&](int Floor,V From,V To)
    {
        const int Id=Make(Part::Timber,{Floor});
        Rail(Id,From,To);
        return Id;
    };
    Guard(Decks[0],V(-874.,-480.,Storey),V(-874.,-90.,Storey));
    Guard(Decks[0],V(-500.,-480.,Storey),V(-500.,-268.,Storey));
    Guard(Decks[1],V(-874.,-90.,Storey),V(-874.,62.,Storey));
    const int Airing=Guard(Decks[1],V(-1068.,261.,Storey),V(-500.,261.,Storey));
    // Bath towels air over the garden rail.
    const Glaze Dyes[]={Rose,Celadon,Cream};
    for(int J=0;J<3;++J)
        Tassel(Airing,V(-960.+118.*J,272.,Storey+94.),V::ForwardVector,74.+9.*(J%2),38.,Dyes[J],.7);
    // Two planters hide a crouched player without closing the terrace.
    for(int K=0;K<2;++K)
    {
        const FSpan X{K?-620.:-590.,-514.},Y=K?FSpan{150.,248.}:FSpan{-430.,-300.};
        const int Trough=Make(Part::Prop,{Decks[K]});
        Solid(Trough,Lot,X,Y,{Storey,Storey+50.},Lagoon);
        if(!Ornate)continue;
        Coping(Trough,Lot,{X.Lo-4.,X.Hi+4.},{Y.Lo-4.,Y.Hi+4.},{Storey+46.,Storey+54.},Celadon);
        Trim(Trough,Lot,{X.Lo+5.,X.Hi-5.},{Y.Lo+5.,Y.Hi-5.},{Storey+53.,Storey+56.},Soil);
        for(int J=0;J<7;++J)
        {
            const V Foot(FMath::Lerp(X.Lo+16.,X.Hi-16.,(J*3%7)/6.),FMath::Lerp(Y.Lo+14.,Y.Hi-14.,J/6.),Storey+55.);
            const double Angle=J*2.4,Tall=38.+9.*(J%3);
            const V Lean(12.*cos(Angle),12.*sin(Angle),Tall);
            Stem(Trough,Drawn({Foot,Foot+V(3.*cos(Angle),3.*sin(Angle),.55*Tall),Foot+Lean},2),2.,1.4,Shade(Frond,.8),Frond,5);
            Leaf(Trough,Foot,Foot+V(-26.*cos(Angle),-26.*sin(Angle),30.),V::UpVector,9.,J%2?Frond:Sprout);
            Leaf(Trough,Foot,Foot+V(24.*sin(Angle),-24.*cos(Angle),26.),V::UpVector,9.,J%2?Sprout:Frond);
            Blossom(Trough,Foot+Lean,V(.3*cos(Angle),.3*sin(Angle),1.).GetSafeNormal(),15.,J%3?Petal:Pearl,Angle);
        }
    }
}

// Three plates step up inside each gable and never break through the tiles.
void FGardener::Gable(int Id,const FSide& F)
{
    constexpr double Plate=664.;
    Body(Id,F,{-9.,9.},{-230.,230.},{Plate,706.});
    Body(Id,F,{-9.,9.},{-160.,160.},{706.,762.});
    Body(Id,F,{-9.,9.},{-80.,80.},{762.,836.});
    if(!Ornate)return;
    // One flat sheet of plaster to a face, cut to the sweep of the roof.
    constexpr int Steps=16;
    for(int S:{-1,1})
        Weave(Kit.Art(Id),1,Steps,S>0,[&](int Row,int Col)
        {
            const double Y=-300.+600.*Col/Steps;
            return FKnot{F.At(S*9.,Y,Row?RoofTop(FMath::Abs(Y))-13.:Plate-2.),F.Out()*S,Row?Cream:Plaster};
        });
    Trim(Id,F,{-15.,15.},{-300.,300.},{Plate-13.,Plate+3.},Plum);
    Trim(Id,F,{-12.,12.},{-300.,300.},{Plate+3.,Plate+7.},Gilt);
    // These hang high over everyone, so they get by with fewer sides.
    Porthole(Id,F,{{-124.,714.,20.,Aqua,16},{0.,756.,45.,Honey,24},{124.,714.,20.,Aqua,16}});
}

// The viewing room stands over the bath. Its long side is open to the pond
// and a round doorway meets the bridge.
void FGardener::ViewingRoom()
{
    constexpr double Plate=664.;
    const FSide Back(V(-1080.,-780.,0.),UE_DOUBLE_PI),South(V(-790.,-1060.,0.),-Quarter);
    const FSide North(V(-790.,-500.,0.),Quarter),Front(V(-500.,0.,0.),0.);
    RoomRear=Make(Part::Timber,{RoomFloors[0],RoomFloors[1]},190);
    Solid(RoomRear,Back,{-10.,10.},{-280.,280.},{Storey,Plate},Plaster);

    // South gable, with a broad window down the length of the garden.
    Gables[0]=Make(Part::Timber,{RoomFloors[0]},190);
    Solid(Gables[0],South,{-10.,10.},{-300.,300.},{Storey,435.},Plaster);
    for(int S:{-1,1})Solid(Gables[0],South,{-10.,10.},Flip(S,170.,300.),{435.,590.},Plaster);
    Solid(Gables[0],South,{-10.,10.},{-300.,300.},{590.,Plate},Plaster);
    Gable(Gables[0],South);

    // The partition to the terrace. Its door spans X -800 to -600.
    Gables[1]=Make(Part::Timber,{RoomFloors[1]},190);
    Solid(Gables[1],North,{-10.,10.},{10.,290.},{Storey,Plate},Plaster);
    Solid(Gables[1],North,{-10.,10.},{-290.,-190.},{Storey,Plate},Plaster);
    Solid(Gables[1],North,{-10.,10.},{-190.,10.},{600.,Plate},Plaster);
    Gable(Gables[1],North);

    // The round door, then the long open window over the water.
    Fronts[0]=Make(Part::Timber,{RoomFloors[0]},190);
    Solid(Fronts[0],Front,{-10.,10.},{-1030.,-830.},{612.,Plate},Plaster);
    Solid(Fronts[0],Front,{-10.,10.},{-1070.,-1030.},{Storey,Plate},Plaster);
    Solid(Fronts[0],Front,{-10.,10.},{-830.,-815.},{Storey,Plate},Plaster);
    Fronts[1]=Make(Part::Timber,{RoomFloors[1],RoomFloors[0]},190);
    Solid(Fronts[1],Front,{-10.,10.},{-815.,-500.},{Storey,435.},Cream);
    Solid(Fronts[1],Front,{-10.,10.},{-815.,-500.},{600.,Plate},Plaster);
    Solid(Fronts[1],Front,{-10.,10.},{-815.,-799.},{435.,600.},Plum);
    Solid(Fronts[1],Front,{-10.,10.},{-516.,-500.},{435.,600.},Plum);
    if(!Ornate)return;

    Trim(RoomRear,Back,{-13.,13.},{-280.,280.},{Storey,Storey+15.},Plum);
    Trim(RoomRear,Back,{-14.,14.},{-280.,280.},{Plate-16.,Plate},Plum);
    for(int J=-1;J<=1;++J)Trim(RoomRear,Back,{-14.,14.},{J*274.-6.,J*274.+6.},{Storey,Plate},Plum);
    for(int S:{-1,1})Bubbles(RoomRear,Back,S*137.,515.);

    Coping(Gables[0],South,{-19.,19.},{-176.,176.},{428.,436.},Plum);
    Coping(Gables[0],South,{-15.,15.},{-176.,176.},{589.,597.},Plum);
    Trim(Gables[0],South,{-13.,13.},{-300.,300.},{Storey,Storey+15.},Plum);
    for(int S:{-1,1})
    {
        Trim(Gables[0],South,{-15.,15.},Flip(S,169.,179.),{435.,590.},Plum);
        Trim(Gables[0],South,{-16.,16.},Flip(S,287.,301.),{Storey,Plate},Plum);
        for(int J=-1;J<=1;++J)
        {
            const Glaze& Dish=J?Celadon:Jade;
            Roundel(Gables[0],South.At(S*10.8,J*110.,382.),South.Out()*S,28.,14.,Dish,Dish,16);
        }
    }
    Braces(Gables[0],South,170.,590.,46.);

    const FSide Terrace(V(-700.,-500.,0.),Quarter);
    for(int S:{-1,1})Trim(Gables[1],Terrace,{-16.,16.},Flip(S,99.,110.),{Storey,Plate},Plum);
    Coping(Gables[1],Terrace,{-15.,15.},{-100.,100.},{599.,607.},Plum);
    Trim(Gables[1],North,{-13.,13.},{10.,290.},{Storey,Storey+15.},Plum);
    Braces(Gables[1],Terrace,100.,600.,58.);
    Bubbles(Gables[1],North,160.,500.);

    // The gilt ring is a true circle down to the height of a knee, where it
    // lands on two plinths. Plaster fills the square head down to the arc and
    // dark lacquer fills the slivers beside the opening, so the doorway reads
    // as round and nothing crosses its floor.
    const FSide Moon(V(-500.,-930.,0.),0.);
    constexpr double Hub=484.,Ring=128.,Splayed=.674;
    const Q Pose=Kit.Turn(Moon.Turn*Upright);
    // The panes are stepped by angle, so their edges lie on the ring all round.
    const double Spread=Quarter-Splayed;
    TArray<V> Sweep;
    for(int K=0;K<=64;++K)
    {
        const double Angle=FMath::Lerp(-Splayed,UE_DOUBLE_PI+Splayed,K/64.);
        Sweep.Add(Moon.At(0.,Ring*cos(Angle),Hub+Ring*sin(Angle)));
    }
    Moulding(Fronts[0],Sweep,Moon.Out(),7.,8.,14.,Rosewood);
    for(int S:{-1,1})
    {
        Kit.Art(Fronts[0]).Hoop(Kit.At(Moon.At(S*14.1,0.,Hub)),Ring+4.,3.2,Gilt,64,8,Pose,-Splayed,UE_DOUBLE_PI+Splayed);
        Trim(Fronts[0],Moon,{-15.,15.},Flip(S,98.,114.),{Storey,405.},Rosewood);
        Trim(Fronts[0],Moon,{-16.,16.},Flip(S,98.,115.),{390.,399.},Larch);
        Trim(Fronts[0],Moon,{-16.5,16.5},Flip(S,98.,116.),{387.,391.},Gilt);
        Spun(Fronts[0],Moon.At(0.,0.,629.),Q::FindBetweenNormals(V::UpVector,Moon.Out()*S),
            {{18.,8.,Rosewood},{19.,13.,Larch},{17.,16.,Gilt},{14.,17.,Champagne},{12.,16.,Lagoon},
                {9.,19.,Jade},{5.,20.,Celadon},{0.,21.,Aqua}},24);
        Weave(Kit.Art(Fronts[0]),1,20,S>0,[&](int Row,int Col)
        {
            const double Angle=Spread*(Col/10.-1.);
            return FKnot{Moon.At(S*9.6,Ring*sin(Angle),Row?614.:Hub+Ring*cos(Angle)),Moon.Out()*S,Plaster};
        });
        // Each sliver runs out to a point, level with the middle of the ring.
        for(int T:{-1,1})Weave(Kit.Art(Fronts[0]),8,1,S!=T,[&](int Row,int Col)
        {
            const double Angle=Splayed*(1.-Row/8.);
            return FKnot{Moon.At(S*11.6,T*Ring*cos(Angle),Hub+(Col?Ring:-Ring)*sin(Angle)),Moon.Out()*S,Plum};
        },ShutTip);
    }
    Trim(Fronts[0],Front,{-14.,14.},{-1070.,-815.},{Plate-16.,Plate},Plum);
    Trim(Fronts[0],Front,{-16.,16.},{-1073.,-1067.},{Storey,Plate},Plum);

    // This sill stops just short of the ring.
    Coping(Fronts[1],Front,{-19.,19.},{-803.,-500.},{428.,436.},Plum);
    Coping(Fronts[1],Front,{-15.,15.},{-800.,-515.},{599.,607.},Plum);
    Trim(Fronts[1],Front,{-14.,14.},{-815.,-500.},{Plate-16.,Plate},Plum);
    const FSide View(V(-500.,-657.5,0.),0.);
    Braces(Fronts[1],View,141.5,600.,44.);
    for(int J=-1;J<=1;++J)for(int S:{-1,1})
    {
        const Glaze& Dish=J?Jade:Lagoon;
        Roundel(Fronts[1],View.At(S*10.8,J*96.,384.),View.Out()*S,28.,14.,Dish,Dish,16);
    }
}

void FGardener::Roof()
{
    int Slopes[2][2]={};
    for(int K=0;K<2;++K)for(int J=0;J<2;++J)
    {
        // The pond side comes first, and the glasshouse end before the far one.
        const int S=K?-1:1;
        const double Near=J?-815.:-480.,Far=J?-1150.:-815.;
        const int Id=Slopes[K][J]=Make(Part::Roof,{K?RoomRear:Fronts[1-J],Gables[1-J]});
        auto Plate=[&](double High,double Low,double From,double To)
        {
            const double A=S>0?From:To,B=S>0?To:From;
            Backing(Id,RoofAt(S,Low,A),RoofAt(S,Low,B),RoofAt(S,High,B),RoofAt(S,High,A),18.);
        };
        const double Edge=J?-1040.:Far;
        for(double D:{0.,192.})
        {
            Plate(D,D+192.,Edge,Near);
            if(J)Plate(D,D+192.,Far,Edge);
        }
        if(!Ornate)continue;
        // Swapping the ends turns the tiles up and the boards under them down.
        const double Left=S>0?Far:Near,Right=S>0?Near:Far;
        Sheet(Kit.Art(Id),10,J?8:3,[&](double U,double W){return RoofAt(S,Eaves*U,FMath::Lerp(Left,Right,W));},
              [](double U,double){return Blend(Blend(Lagoon,Jade,1.7*U),Celadon,1.4*(U-.45));});
        Sheet(Kit.Art(Id),6,J?6:1,[&](double U,double W){return RoofAt(S,Eaves*U,FMath::Lerp(Right,Left,W),-15.);},
              [](double,double){return Cedar;});
        constexpr int Rolls=6;
        for(int N=0;N<Rolls;++N)
        {
            // Every roll of tiles ends in a gilt rosette over the eaves.
            const double Y=FMath::Lerp(Near,Far,(N+.5)/Rolls);
            TArray<V> Line;
            for(int M=0;M<=14;++M)Line.Add(RoofAt(S,6.+380.4*M/14.,Y,4.));
            const Glaze& Tile=N%2?Jade:Lagoon;
            Stem(Id,Line,8.,9.,Shade(Tile,.8),Blend(Tile,Celadon,.15),10);
            Roundel(Id,RoofAt(S,Eaves+4.2,Y,3.),V(S,0.,0.),13.,7.5,Gilt,Rose,16);
        }
        // The eaves board bends with the corner in one piece.
        const int Links=J?10:1;
        TArray<V> Fascia;
        for(int N=0;N<=Links;++N)Fascia.Add(RoofAt(S,Eaves-2.,FMath::Lerp(Near,Far,double(N)/Links),-9.));
        Moulding(Id,Fascia,V::ForwardVector,8.,8.,4.,Rosewood);
        for(int N=0;N<3;++N)
        {
            const double Y=FMath::Lerp(Near,Far,(N+.5)/3.);
            Beam(Id,RoofAt(S,16.,Y,-24.),RoofAt(S,200.,Y,-24.),5.,7.,Plum);
            Beam(Id,RoofAt(S,196.,Y,-24.),RoofAt(S,Eaves-4.,Y,-24.),5.,7.,Plum);
        }
        const double End=J?Far:Near;
        TArray<V> Verge;
        for(int M=0;M<=14;++M)Verge.Add(RoofAt(S,2.+384.*M/14.,End));
        Moulding(Id,Verge,V(0.,S,0.),19.,8.,4.,Rosewood);
        Moulding(Id,Verge,V(0.,S,0.),-8.,13.,5.5,Gilt);
    }

    // The ridge is pinned by all four slopes. A fern crozier uncurls at the
    // pond end, where the bridge brings people in.
    const int Ridge=Make(Part::Roof,{Slopes[0][0],Slopes[0][1],Slopes[1][0],Slopes[1][1]},150);
    Solid(Ridge,Lot,{-802.,-778.},{-1148.,-482.},{936.,962.},Plum);
    Kit.Block(Ridge,V(-790.,-1115.,1036.),V(9.,56.,76.));
    if(!Ornate)return;
    Kit.Rod(Ridge,V(-790.,-1153.,965.),V(-790.,-477.,965.),12.,Lagoon,16);
    for(double Y:{-1154.,-476.})Roundel(Ridge,V(-790.,Y,965.),V(0.,Y<-800.?-1.:1.,0.),17.,8.,Gilt,Gilt,16);
    TArray<V> Crozier={V(-790.,-1076.,940.),V(-790.,-1070.,978.),V(-790.,-1060.,1016.)};
    constexpr int Turns=40;
    for(int K=0;K<=Turns;++K)
    {
        const double U=double(K)/Turns,Angle=UE_DOUBLE_PI*(1.-2.7*U),Reach=58.*pow(1.-U,.85)+8.;
        Crozier.Add(V(-790.,-1118.-Reach*cos(Angle),1050.+Reach*sin(Angle)));
    }
    Stem(Ridge,Crozier,13.,6.,Gilt,10);
    Ball(Ridge,V(-790.,-1118.,1050.),V(11.),Rose,14);
    Lantern(Ridge,V(-790.,-780.,937.),118.,30.);
}

// What the gardener left out, plus the fire that heats the water.
void FGardener::BathHouse()
{
    // A deep tiled tub. The water is art and the floor under it is solid, so
    // anyone can hop in and stand knee deep behind the rim.
    const int Tub=Make(Part::Prop,{},180);
    Solid(Tub,Lot,{-700.,-684.},{-470.,-170.},{-10.,66.},Celadon);
    Solid(Tub,Lot,{-556.,-540.},{-470.,-170.},{-10.,66.},Celadon);
    Solid(Tub,Lot,{-684.,-556.},{-470.,-454.},{-10.,66.},Celadon);
    Solid(Tub,Lot,{-684.,-556.},{-186.,-170.},{-10.,66.},Celadon);
    Solid(Tub,Lot,{-684.,-556.},{-454.,-186.},{-10.,20.},Lagoon);
    const int Shelf=Make(Part::Prop,{});
    Solid(Shelf,Lot,{-560.,-512.},{-1040.,-762.},{-6.,86.},Umber);
    const int Bench=Make(Part::Prop,{});
    Solid(Bench,Lot,{-1066.,-1004.},{100.,240.},{-6.,46.},Cedar);
    const int Table=Make(Part::Prop,{RoomFloors[1]});
    Solid(Table,Lot,{-622.,-538.},{-704.,-586.},{Storey,Storey+36.},Umber);
    // Outside, against the back wall. Losing the boiler drops its flue.
    const int Boiler=Make(Part::Prop,{},200);
    Solid(Boiler,Lot,{-1190.,-1092.},{-330.,-210.},{-14.,130.},Flag);
    const int Flue=Make(Part::Prop,{Boiler},120);
    Kit.Block(Flue,V(-1142.,-270.,476.),V(12.,12.,346.));
    const int Logs=Make(Part::Prop,{});
    Body(Logs,Lot,{-1180.,-1094.},{-190.,-20.},{-10.,84.});
    if(!Ornate)return;

    const FSide TubSide(V(-620.,-320.,0.),0.);
    for(int S:{-1,1})
    {
        Coping(Tub,TubSide,Flip(S,60.,84.),{-154.,154.},{60.,69.},Cream);
        Spar(Tub,TubSide.At(-60.,S*142.,64.5),TubSide.At(60.,S*142.,64.5),12.,4.5,Cream);
        for(int J=-2;J<=2;++J)Roundel(Tub,TubSide.At(S*80.7,J*60.,33.),V(S,0.,0.),23.,10.,J%2?Jade:Lagoon,Celadon,14);
    }
    // A fluted cedar foot and a thin line of brass under the coping.
    for(double D:{-1.,1.})
    {
        Coping(Tub,TubSide,Flip(D,78.,82.),{-149.,149.},{1.,8.},Rosewood);
        Coping(Tub,TubSide,Flip(D,78.,81.),{-149.,149.},{56.,61.},Gilt);
    }
    // The spout is a swan's neck that pours over the near end.
    TArray<V> Spout={V(-620.,-477.,-4.)};
    for(int K=0;K<=22;++K)
    {
        const double Angle=FMath::Lerp(UE_DOUBLE_PI,.2,K/22.);
        Spout.Add(V(-620.,-452.5+24.5*cos(Angle),98.+24.5*sin(Angle)));
    }
    const V Flow(0.,sin(.2),-cos(.2));
    Stem(Tub,Spout,6.,5.2,Gilt,18);
    Mouth(Tub,Spout.Last(),Flow,5.3,Gilt,20);
    // A flange holds it to the floor and a collar takes the bend. The tap between them is a
    // ceramic flower with a gilt heart, on the side that people come from.
    const V Riser(-620.,-477.,0.);
    Spun(Tub,Riser,Q::Identity,{{9.6,.5,Shade(Gilt,.66)},{9.8,3.,Gilt},{8.2,4.4,Shade(Gilt,1.08)},{5.8,5.2,Shade(Gilt,.76)}},14);
    Spun(Tub,Riser,Q::Identity,{{5.8,90.4,Shade(Gilt,.76)},{7.2,91.8,Gilt},{7.4,93.8,Shade(Gilt,1.08)},{5.8,95.4,Shade(Gilt,.8)}},12);
    const V Tap=Riser+V(0.,0.,78.);
    const Q Facing=Q::FindBetweenNormals(V::UpVector,V(0.,-1.,0.));
    Spun(Tub,Tap,Facing,{{2.4,4.6,Shade(Gilt,.7)},{2.2,8.2,Gilt},{3.1,8.9,Gilt},{3.,10.,Shade(Gilt,1.1)},{1.5,10.5,Shade(Gilt,.8)}},8);
    Spun(Tub,Tap,Facing,{{1.5,10.2,Shade(Rose,.6)},{5.6,11.2,Rose},{6.1,12.8,Worn(Rose,.3)},{4.2,14.2,Glossy(Rose)},{1.7,14.6,Shade(Rose,.8)}},10,.12);
    Spun(Tub,Tap,Facing,{{1.9,14.2,Shade(Gilt,.7)},{1.6,15.3,Gilt},{0.,15.7,Shade(Gilt,1.1)}},8);
    // Water bends out of the nozzle and narrows before it hits the bath.
    // The glaze catches two winding bands of sky along the stream.
    const Glaze Clear(0x81d9c6,.11f,.09f,.11f),Depth(0x197579,.09f,.08f,.08f),Froth(0xe8fff3,.17f,.04f,.21f);
    const V Start=Spout.Last()-Flow*2.35;
    auto Pour=[&](double U,double W)
    {
        const double A=Round*W,R=3.14-1.06*U+4.6*pow(U,18.)+.18*cos(3.*A+4.*U);
        return Start+V(R*cos(A),12.4*U-4.6*U*U+R*sin(A),-62.5*U);
    };
    Weave(Kit.Art(Tub),18,16,false,[&](int Row,int Col)
    {
        const double U=Row/18.,W=Col/16.,Shine=.5+.5*cos(2.*Round*W+1.6*U);
        const V Out=(Pour(U+.002,W)-Pour(U-.002,W))^(Pour(U,W+.002)-Pour(U,W-.002));
        return FKnot{Pour(U,W),Out,Blend(Blend(Depth,Clear,.31+.69*Shine),Froth,.77*pow(Shine,9.)+.5*pow(U,8.))};
    });
    const double Hit=Start.Y+7.8-TubSide.Foot.Y;
    auto Surface=[&](double X,double Y)
    {
        const double R=Point(X,Y-Hit).Size();
        const double Tide=.16*sin(.15*X+.12*Y)+.14*cos(.21*Y-.095*X);
        return 44.+Tide+.48*cos(.465*R)*exp(-.02*R);
    };
    Sheet(Kit.Art(Tub),26,54,[&](double U,double W)
    {
        const double X=130.*U-65.,Y=270.*W-135.;
        return TubSide.At(X,Y,Surface(X,Y));
    },[&](double U,double W)
    {
        const double X=130.*U-65.,Y=270.*W-135.,R=Point(X,Y-Hit).Size();
        const double Edge=FMath::Min(65.-FMath::Abs(X),135.-FMath::Abs(Y));
        const double Glints=pow(.5+.5*sin(.168*X+.126*Y+sin(.23*Y-.094*X)),6.);
        return Blend(Depth,Clear,.44*FMath::SmoothStep(0.,24.,Edge)+.17*Glints+.28*exp(-.04*R));
    });
    for(int Wave=0;Wave<2;++Wave)
    {
        // A soft crest with a bright edge gives way to the quieter far end.
        auto Eddy=[&](double U,double W)
        {
            const double A=Round*W,R=9.6+11.*Wave+5.*U+1.5*sin(3.*A+1.2*Wave)+.72*sin(5.*A);
            const double X=R*cos(A),Y=Hit+R*sin(A),Rise=(1.36-.36*Wave)*sin(UE_DOUBLE_PI*U);
            return TubSide.At(X,Y,Surface(X,Y)-.37+Rise*(.92+.17*sin(4.*A)));
        };
        Weave(Kit.Art(Tub),5,46,false,[&](int J,int K)
        {
            const double U=J/5.,W=K/46.;
            const V Out=(Eddy(U+.005,W)-Eddy(U-.005,W))^(Eddy(U,W+.005)-Eddy(U,W-.005));
            return FKnot{Eddy(U,W),Out,Blend(Clear,Froth,Wash(U-.43,.17)*(.5+.42*sin(2.*Round*W+Wave)))};
        });
    }
    for(int K=0;K<8;++K)
    {
        const double A=K*2.4,Distance=5.5+K*1.6,X=Distance*cos(A),Y=Hit+Distance*sin(A);
        const double R=1.56+.82*cos(8.*A);
        Spun(Tub,TubSide.At(X,Y,Surface(X,Y)),Q::Identity,{{R,-.5,Clear},{R,.12,Clear},{.72*R,.57*R,Aqua},{0.,.85*R,Froth}},10);
    }
    const FVector2D Drift[]={{-34.,-70.},{22.,-24.},{-12.,46.},{38.,88.}};
    for(int J=0;J<4;++J)
    {
        const Point P=Drift[J];
        Blossom(Tub,TubSide.At(P.X,P.Y,Surface(P.X,P.Y)-1.32),V::UpVector,13.+2.*(J%2),J%2?Pearl:Petal,J*1.7);
    }
    // Glazed jars of bath salts stand together on the dry rim.
    for(int J=0;J<2;++J)
    {
        const V Base=TubSide.At(72.,86.+J*23.,69.);
        const Glaze& Hue=J?Jade:Rose;
        const double H=J?15.:11.;
        Spun(Tub,Base,Q::Identity,{{5.,-.4,Shade(Hue,.72)},{6.,1.,Hue},{7.,4.,Glossy(Hue)},
            {6.4,H-4.,Glossy(Hue)},{5.2,H-1.,Worn(Hue,.32)},{3.4,H,Hue},{3.4,H+2.,Shade(Hue,.8)}},18);
        Spun(Tub,Base,Q::Identity,{{3.,H+1.,Cedar},{4.1,H+1.6,Gilt},{4.4,H+2.7,Champagne},
            {4.,H+3.,Cedar},{4.,H+4.7,Cedar},{3.6,H+5.,Larch},{0.,H+5.,Cedar}},18);
    }

    Trim(Shelf,Lot,{-564.,-512.},{-1044.,-758.},{80.,88.},Cedar);
    // Four pails, glazed in cream and in brown, with a gilt hoop. They are hollow down to a
    // dull bottom, too rough to ring like a tile and too smooth to be carved as wood.
    for(int J=0;J<4;++J)
    {
        const V Foot(-536.,-1004.+70.*J,88.);
        const Glaze& Paint=J%2?Cedar:Cream;
        const Glaze Flank=Glossy(Paint),Edge=Worn(Paint,.45),Dull=Shade(Glaze(Paint.Color,.56f),.42);
        Thrown(Shelf,Foot,{{13.2,0.,Shade(Biscuit,.72)},{14.,1.7,Biscuit},
            {14.,1.7,Shade(Flank,.7)},{16.6,22.8,Flank},{17.8,24.6,Flank},{17.2,26.2,Edge},{15.9,26.,Shade(Edge,.94)},{13.4,3.4,Dull}},18);
        Spun(Shelf,Foot,Q::Identity,{{13.4,3.4,Dull},{0.,3.,Shade(Dull,1.2)}},18);
        Spun(Shelf,Foot,Q::Identity,{{15.4,15.2,Shade(Gilt,.76)},{17.1,16.2,Gilt},{17.5,19.8,Gilt},{16.1,20.8,Shade(Gilt,.8)}},18);
        // The handle has swung down and rests against the front. No two of them stand alike.
        const double Turn=.34*J-.5;
        const V Ahead(-cos(Turn),-sin(Turn),0.),Beside(sin(Turn),-cos(Turn),0.);
        Bail(Shelf,Foot+V(0.,0.,23.2),Beside*18.5,Ahead*17.6-V(0.,0.,9.4),.8,5);
        Trim(Shelf,Lot,{-563.,-559.},{Foot.Y-30.,Foot.Y+30.},{10.,72.},Cedar);
    }
    // A soft roll at every fold, with a narrow doubled border woven in.
    constexpr double Stops[]={0.,.018,.047,.074,.11,.135,.162,.3,.48,.64,.832,.859,.89,.916,.953,.982,1.};
    for(int J=0;J<3;++J)
    {
        const Glaze ClothTone(J==1?Cream.Color:J?Celadon.Color:Rose.Color,.83f);
        const Glaze EdgeTone(J==1?Lagoon.Color:Cream.Color,.85f);
        auto Fold=[&](double U,double W)
        {
            const double A=Round*W,C=cos(A),S=sin(A);
            const double End=FMath::Max(0.,1.-15.*FMath::Min(U,1.-U));
            const double Full=sqrt(FMath::Max(0.,1.-End*End))/pow(pow(C,4.)+pow(S,4.),.25);
            const double Deep=Full*C*(1.-.125*Wash(S,.25));
            return V(-1037.+(19.-J*.4)*Deep+.8*sin(3.*U+J),140.+(U-.5)*(44.-J*6.),
                50.4+8.8*J+4.6*S*Full+.19*cos(9.*U+2.*J));
        };
        Weave(Kit.Art(Bench),16,24,false,[&](int N,int K)
        {
            const double U=Stops[N],W=K/24.;
            const V Out=N==0?V::LeftVector:N==16?V::RightVector:
                (Fold(U+.002,W)-Fold(U-.002,W))^(Fold(U,W+.003)-Fold(U,W-.003));
            const bool Thread=N==3 || N==5 || N==11 || N==13;
            const double Light=.91+.09*sin(Round*W)-.29*Wash(sin(Round*W),.22);
            return FKnot{Fold(U,W),Out,Shade(Blend(ClothTone,EdgeTone,Thread?.68:0.),Light)};
        },ShutFoot|ShutTip);
    }
    // Three smooth river stones on a shallow cedar tray.
    const V Tray(-1037.,199.,46.);
    Spun(Bench,Tray,Q::Identity,{{15.,-.35,Umber},{17.,1.,Cedar},{18.,3.,Larch},
        {17.,4.,Cedar},{15.,2.5,Umber},{0.,2.5,Umber}},20);
    Ball(Bench,Tray+V(0.,0.,5.),V(12.,8.4,3.3),Glaze(0x294458,.38f),14);
    Ball(Bench,Tray+V(-.8,1.,10.),V(7.6,8.,3.5),Glaze(0x567376,.41f),14);
    Ball(Bench,Tray+V(.6,0.,15.),V(5.4,4.6,2.9),Glaze(0x303b54,.34f),12);
    for(int S:{-1,1})Clog(Bench,V(-985.,204.+S*8.,1.5));

    // Tea for two, on a low table with a cushion for each guest.
    const V Cloth(-580.,-645.,Storey+39.);
    Trim(Table,Lot,{-628.,-532.},{-710.,-580.},{Storey+30.,Storey+38.},Cedar);
    Trim(Table,Lot,{-606.,-554.},{-690.,-600.},{Storey+38.,Storey+39.},Celadon);
    Teapot(Table,Cloth,V::RightVector,Rose);
    for(int S:{-1,1})
    {
        TeaBowl(Table,Cloth+V(-S*14.,S*31.,0.),Cream);
        // The silk is drawn in by a gilt button, and gathers in folds round it.
        const Glaze& Silk=S>0?Rose:Celadon;
        const V Seat=Cloth+V(-68.,S*34.,-39.);
        Spun(Table,Seat,Q::Identity,{{20.,1.,Shade(Silk,.6)},{23.4,4.4,Silk},{23.,8.8,Silk},{18.4,12.4,Shade(Silk,1.1)},
            {7.,13.4,Silk},{0.,12.6,Shade(Silk,.8)}},18,.03);
        Spun(Table,Seat,Q::Identity,{{2.6,12.2,Shade(Gilt,.7)},{2.3,13.5,Gilt},{0.,14.,Shade(Gilt,1.1)}},8);
    }

    const FSide Stove(V(-1190.,-270.,0.),UE_DOUBLE_PI);
    Trim(Boiler,Lot,{-1196.,-1090.},{-337.,-203.},{121.,133.},Quoin);
    Trim(Boiler,Lot,{-1195.,-1090.},{-335.,-205.},{-8.,14.},Quoin);
    Trim(Boiler,Stove,{-2.,5.},{-31.,31.},{20.,76.},Plum);
    Trim(Boiler,Stove,{4.,6.5},{-24.,24.},{27.,66.},Glaze(0xff7a34,.5f,0.f,1.4f));
    for(int J=-1;J<=1;++J)Trim(Boiler,Stove,{5.,9.},{J*16.-2.5,J*16.+2.5},{25.,68.},Plum);
    // The flue ends in a lotus bud, safely above both roofs' lower edges.
    const V Pipe(-1142.,-270.,0.);
    Spun(Flue,Pipe,Q::Identity,{{36.,128.,Shade(Gilt,.76)},{37.4,131.,Gilt},{31.,143.,Gilt},{21.,160.,Gilt},{16.,174.,Gilt},{14.,177.,Shade(Gilt,.8)}},16);
    Turned(Flue,Pipe,176.,792.,14.,12.,Lagoon,16);
    for(double Z:{330.,560.})
        Spun(Flue,Pipe+V(0.,0.,Z),Q::Identity,{{12.6,-1.,Shade(Gilt,.76)},{16.4,1.6,Gilt},{17.4,6.,Gilt},{16.4,10.4,Gilt},{12.6,13.,Shade(Gilt,.76)}},16);
    Lotus(Flue,Pipe+V(0.,0.,790.),29.,77.,Rose,Blush);
    Beam(Flue,V(-1088.,-270.,414.),V(-1134.,-270.,414.),4.,4.,Plum);

    // Split logs, bark out. Three rows of seven, laid across the wall.
    for(int Row=0;Row<3;++Row)for(int J=0;J<7-Row%2;++J)
    {
        const V Log(-1137.,-178.+24.4*J+12.2*(Row%2),13.+26.*Row);
        const double Girth=12.4+.8*((J+Row)%2);
        Kit.Rod(Logs,Log-V(43.,0.,0.),Log+V(43.,0.,0.),Girth,(J+Row)%3?Umber:Mauve,9);
        Disc(Logs,Log-V(43.8,0.,0.),V(-1.,0.,0.),Girth*.8,(J*3+Row)%4?Cream:Blush,9);
    }
}

// One stone bridge in three breakable parts. The haunch and the pier stand in
// the pond. The vault between them needs either one, and a player on the
// stepping stones below it has 257 cm of headroom.
void FGardener::Bridge()
{
    constexpr double Line=-930.;
    constexpr double Joints[]={600.,412.,224.,36.,-152.,-340.};
    const int Pier=Make(Part::Masonry,{},320);
    for(int S:{-1,1})Solid(Pier,Lot,{-210.,-146.},S>0?FSpan{-865.,-805.}:FSpan{-1055.,-995.},{-20.,300.},Flag);
    Solid(Pier,Lot,{-210.,-146.},{-995.,-865.},{214.,300.},Flag);
    const int Haunch=Make(Part::Masonry,{},320),Vault=Make(Part::Masonry,{Haunch,Pier},260);
    const int Owner[]={Haunch,Haunch,Vault,Vault,Pier};
    for(int K=0;K<5;++K)
    {
        const V From(Joints[K],Line,Arc(Joints[K])),To(Joints[K+1],Line,Arc(Joints[K+1]));
        const Q Pose=Toward(To-From);
        Kit.Block(Owner[K],(From+To)*.5-Pose.GetAxisZ()*10.,V((To-From).Size()*.5,114.,10.),Pose);
        for(int S:{-1,1})Bar(Owner[K],From+V(0.,S*114.,46.),To+V(0.,S*114.,46.),9.,44.);
        if(!Ornate)continue;
        const V Across(0.,106.,0.),Under(0.,0.,22.);
        for(int J=0;J<4;++J)
        {
            const V A=FMath::Lerp(From,To,J/4.),B=FMath::Lerp(From,To,(J+1)/4.);
            Face(Owner[K],A-Across,A+Across,B+Across,B-Across,Shade((J+K)%2?Quoin:Flag,Kiln.FRandRange(.95f,1.05f)));
        }
        if(K>1)Face(Owner[K],From-Across-Under,From+Across-Under,To+Across-Under,To-Across-Under,Flag);
        // Glazed medallions, one to a bay on all four faces.
        const double X=(Joints[K]+Joints[K+1])*.5;
        for(int S:{-1,1})for(int T:{-1,1})
        {
            const V Seat(X,Line+S*114.+T*9.1,Arc(X)+44.),Way(0.,T,0.);
            Roundel(Owner[K],Seat,Way,27.,17.,Jade,Celadon,18);
            Spun(Owner[K],Seat,Q::FindBetweenNormals(V::UpVector,Way),{{7.4,1.8,Shade(Gilt,.8)},{5.6,4.,Gilt},{0.,4.8,Gilt}},10);
        }
    }
    // Stone fills the haunch in steps that stay just under the deck.
    for(int K=2;K<8;++K)
        Body(Haunch,Lot,{553.-47.*K,600.-47.*K},{-1044.,-816.},{-20.,Arc(600.-47.*K)-24.});
    for(int S:{-1,1})
    {
        Kit.Block(Haunch,V(607.,Line+S*121.,54.),V(15.,15.,64.));
        Kit.Block(Pier,V(-178.,Line+S*130.,430.),V(6.,6.,112.));
    }

    const int Landing=Make(Part::Floor,{PondWall,Pier});
    Body(Landing,Lot,{-490.,-336.},{-1060.,-800.},{320.,Storey});
    Boards(Landing,{Point(-490.,-1060.),Point(-340.,-1060.),Point(-340.,-800.),Point(-490.,-800.)},Storey,20.,0.,Cedar);
    const int Guard=Make(Part::Timber,{Landing});
    for(double Y:{-1055.,-805.})Rail(Guard,V(-488.,Y,Storey),V(-339.,Y,Storey));
    if(!Ornate)return;

    auto Parapet=[&](int Id,double X0,double X1,int Links)
    {
        for(int S:{-1,1})
        {
            TArray<V> Path;
            for(int K=0;K<=Links;++K)
            {
                const double X=FMath::Lerp(X0,X1,double(K)/Links);
                Path.Add(V(X,Line+S*114.,Arc(X)));
            }
            Bow(Id,Path,V(0.,-1.,0.),24.,84.,8.6,Quoin);
            Bow(Id,Path,V(0.,-1.,0.),-84.,94.,12.,Lagoon);
        }
    };
    Parapet(Haunch,600.,224.,6);
    Parapet(Vault,224.,-152.,6);
    Parapet(Pier,-152.,-340.,3);
    for(int K=0;K<4;++K)for(int S:{-1,1})
    {
        const double X0=600.-94.*K,X1=X0-94.,Y=Line+S*121.;
        Face(Haunch,V(X0,Y,-8.),V(X1,Y,-8.),V(X1,Y,Arc(X1)-9.),V(X0,Y,Arc(X0)-9.),Shade(Flag,K%2?.93:1.));
    }
    Face(Haunch,V(224.,-1051.,-8.),V(224.,-809.,-8.),V(224.,-809.,190.),V(224.,-1051.,190.),Flag);
    // Curved shoulders turn the square opening into an arch.
    constexpr int Steps=8;
    for(int End=0;End<2;++End)
    {
        const int Id=End?Pier:Haunch;
        TArray<V> Path;
        for(int K=0;K<=Steps;++K)
        {
            const double Angle=Quarter*K/Steps,Out=66.*(1.-cos(Angle));
            Path.Add(V(End?Out-146.:224.-Out,Line,(End?214.:132.)+66.*sin(Angle)));
        }
        Bow(Id,Path,V(0.,End?-1.:1.,0.),4.,4.,113.,Quoin);
        // One flat sheet of stone to a side, from the arch up to the deck.
        for(int S:{-1,1})Weave(Kit.Art(Id),1,Steps,(S>0)!=(End>0),[&](int Row,int Col)
        {
            const V& Spring=Path[Col];
            return FKnot{V(Spring.X,Line+S*112.,Row?Arc(Spring.X)-10.:Spring.Z),V(0.,S,0.),Flag};
        });
    }
    Trim(Pier,Lot,{-215.,-141.},{-1059.,-801.},{284.,302.},Quoin);
    for(int S:{-1,1})
    {
        Trim(Pier,Lot,{-218.,-138.},{Line+S*95.-37.,Line+S*95.+37.},{-10.,16.},Quoin);
        const V Newel(607.,Line+S*121.,0.);
        // Stone drums, a gilt collar and a lotus bud on each newel. The foot is
        // weathered, so nobody looks down into it.
        Turned(Haunch,Newel,-6.,14.,23.,23.,Flag,16);
        Turned(Haunch,Newel,14.,18.5,23.,15.6,Flag,16);
        Turned(Haunch,Newel,14.,86.,16.,14.,Quoin,16);
        Spun(Haunch,Newel,Q::Identity,{{13.6,84.6,Shade(Gilt,.76)},{18.,86.4,Gilt},{19.4,89.6,Gilt},{18.,92.8,Gilt},{9.,94.4,Shade(Gilt,.8)}},16);
        Lotus(Haunch,Newel+V(0.,0.,92.),21.,50.,Rose,Blush);
        const V Post(-178.,Line+S*130.,0.);
        Kit.Rod(Pier,Post+V(0.,0.,300.),Post+V(0.,0.,542.),6.,Plum,12);
        Ball(Pier,Post+V(0.,0.,546.),V(10.),Gilt,14);
        Stem(Pier,Drawn({Post+V(0.,0.,500.),Post+V(0.,S*14.,526.),Post+V(0.,S*36.,532.)},4),3.,2.4,Gilt,6);
        Lantern(Pier,Post+V(0.,S*35.,531.),12.,19.);
    }
}

// A fat koi that basks with its back out of the water. Only the part above the water is
// there. It is one skin from inside its lips to the tips of its forked tail, and the
// markings are washed into that.
void FGardener::Koi(int Id,V Where,double Yaw,double Size,const Glaze& Skin,const Glaze& Saddle)
{
    if(!Ornate)return;
    const FSide F(Where,Yaw);
    auto& Mesh=Kit.Art(Id);
    // All in lengths of the fish. How far ahead a row lies, half its breadth, its height, how
    // much further ahead its middle is than its ends, and how far it stands off the water. The
    // first is the dark of the mouth and the next two are the lips. The gill covers end between
    // the ninth and the tenth, and the last four spread out into the tail.
    static constexpr double Rows[][5]={
        {.9,0.,0.,0.,0.},{.966,.027,.024,-.045,0.},{.99,.043,.04,-.05,0.},{.962,.063,.054,-.034,0.},{.918,.09,.071,-.012,0.},
        {.845,.14,.104,0.,0.},{.74,.19,.136,0.,0.},{.625,.232,.158,.02,0.},{.54,.255,.167,.045,0.},{.505,.244,.169,.045,0.},
        {.42,.268,.173,.02,0.},{.28,.291,.178,0.,0.},{.1,.3,.178,0.,0.},{-.1,.285,.168,0.,0.},{-.29,.252,.15,0.,0.},
        {-.47,.208,.125,0.,0.},{-.64,.158,.097,0.,0.},{-.79,.112,.072,0.,0.},{-.91,.086,.056,0.,.004},
        {-1.05,.128,.042,.025,.016},{-1.22,.222,.03,.085,.028},{-1.38,.308,.022,.17,.032},{-1.5,.35,.018,.25,.034}};
    constexpr int Last=UE_ARRAY_COUNT(Rows)-1,Cols=8,Eye=6,Gill=9;
    // A fair curve runs through every one of those.
    auto Read=[&](double U,int What)
    {
        const double S=U*Last;
        const int K=FMath::Clamp(int(S),0,Last-1);
        const double T=S-K,A=Rows[FMath::Max(K-1,0)][What],B=Rows[K][What],D=Rows[K+1][What],E=Rows[FMath::Min(K+2,Last)][What];
        return (B*2.+(D-A)*T+(A*2.-B*5.+D*4.-E)*(T*T)+(B*3.-A-D*3.+E)*(T*T*T))*.5;
    };
    // The spine bends as if it were swimming, and the tail swings on with it.
    auto Sway=[](double X){return .07*sin(3.4*(.98-X)/1.86-.5);};
    auto On=[&](double U,double W)
    {
        const double C=cos(UE_DOUBLE_PI*W),X=Read(U,0)+Read(U,3)*(1.-pow(FMath::Abs(C),1.3));
        return F.At(Size*X,Size*(Sway(X)+Read(U,1)*C),Size*(Read(U,2)*sin(UE_DOUBLE_PI*W)+Read(U,4))-.4);
    };
    Sheet(Mesh,Last,Cols,On,[&](double U,double W)
    {
        const double S=U*Last,C=FMath::Abs(cos(UE_DOUBLE_PI*W)),X=Read(U,0),Y=Read(U,1)*cos(UE_DOUBLE_PI*W);
        if(S<2.5)return Shade(Blend(Skin,Blush,S<.5?0.:.45),S<.5?.16:S<1.5?.5:1.06);
        const double Fore=1.-FMath::Square((X-.3)/.38)-FMath::Square(Y/.25),Rear=1.-FMath::Square((X+.42)/.26)-FMath::Square((Y-.03)/.18);
        // The tail has the colour of the saddle, and rays run out through it.
        const double Tail=FMath::Clamp((-.88-X)/.16,0.,1.),Ray=FMath::RoundToInt32(Cols*W)%2?.9:1.08;
        double Light=FMath::Lerp(.8+.24*sin(UE_DOUBLE_PI*W),Ray,Tail);
        // There is a little shade behind the lips, and under the edge of each gill cover.
        if(S<3.5)Light-=.16;
        Light-=.28*C*FMath::Max(0.,1.-FMath::Abs(S-Gill));
        return Shade(Blend(Skin,Saddle,FMath::Max(Tail,.5+3.*FMath::Max(Fore,Rear))),Light);
    },ShutFoot);

    // The fin on its back stands highest near the front and trails away. It bows to one side,
    // and is lit as if it were a little round.
    Weave(Mesh,2,7,true,[&](int Row,int Col)
    {
        const double T=Col/7.,Up=.5*Row,Tall=.125*pow(sin(UE_DOUBLE_PI*(.1+.86*pow(T,.6))),.9);
        return FKnot{On(FMath::Lerp(10.7,14.4,T)/Last,.5)+F.Turn.RotateVector(V(-.07*Up,.03*Up*Up,Row?Tall*Up:-.02)*Size),
            F.Along()*(1.-.2*Up)+F.Out()*(.4-.8*T)+V(0.,0.,.25+.55*Up),
            Shade(Blend(Skin,Saddle,.5),(.78+.34*Up)*(Col%2?.94:1.04))};
    });
    for(int S:{-1,1})
    {
        // The fins at the breast come out from behind the gills and lie on the water. They start
        // inside the skin, and their rays run out to a round hem that dips a little.
        Weave(Mesh,3,4,S<0,[&](int Row,int Col)
        {
            constexpr double Reach[]={0.,.45,.8,1.},Rise[]={.05,.062,.052,.034},Lean[]={-.4,-.05,.2,.55};
            const double T=Col/4.,Turn=2.3*T-.1,U=Reach[Row];
            const double X=FMath::Lerp(FMath::Lerp(.42,.2,T),.01-.135*sin(Turn),U)+.05*(1.-T)*sin(UE_DOUBLE_PI*U);
            const double Y=FMath::Lerp(FMath::Lerp(.235,.25,T),.47+.15*cos(Turn),U);
            return FKnot{F.At(Size*X,Size*(Sway(.36)+S*Y),Size*Rise[Row]-.4),
                V(0.,0.,1.)+F.Turn.RotateVector(V(.3-.6*T-.6*Lean[Row],.8*S*Lean[Row],0.)),Shade(Skin,(.84+.24*U)*(Col%2?.93:1.05))};
        });
        // A round eye in a gilt ring, looking out and up.
        const V Look=F.Turn.RotateVector(V(.3,.7*S,.65).GetSafeNormal());
        Spun(Id,On(double(Eye)/Last,.5-.304*S),Q::FindBetweenNormals(V::UpVector,Look),{{.038*Size,-.014*Size,Shade(Gilt,.7)},{.034*Size,.008*Size,Gilt},
            {.023*Size,.0145*Size,Gilt},{.023*Size,.0145*Size,Pool},{0.,.02*Size,Pool}},7);
    }
}

// The pond is a dark glossy skin on level ground. The engine's own screen
// space reflections do the rest. A low curb hides its edge, and neither has
// a collider, so everybody can wade straight through.
void FGardener::Pond()
{
    const int Id=Kit.Paving();
    if(!Ornate)return;
    const TArray<Point> Shore=Shoreline({Point(420.,-650.),Point(250.,-632.),Point(-146.,-634.),Point(-470.,-330.),
        Point(-470.,-1080.),Point(-430.,-1230.),Point(-300.,-1330.),Point(-100.,-1385.),Point(120.,-1375.),
        Point(340.,-1310.),Point(520.,-1190.),Point(585.,-1060.),Point(545.,-930.),Point(585.,-800.),Point(560.,-700.)},6);
    // Every point of the shore can be seen from here, so rings never fold. They
    // close on a single corner in the middle.
    const Point Eye(-60.,-900.);
    constexpr double Rings[]={1.,.93,.72};
    const Glaze Depth[]={Blend(Shallows,Jade,.4),Shallows,Pool};
    auto& Water=Kit.Art(Id);
    const int Count=Shore.Num();
    TArray<V> Curb;
    for(int J=0;J<3;++J)for(int K=0;K<Count;++K)
    {
        Water.Vertex(Kit.At(V(Eye+(Shore[K]-Eye)*Rings[J],2.)),V::UpVector,Depth[J]);
        if(!J)Curb.Add(V(Shore[K],-2.));
        if(!J)continue;
        const int Next=(K+1)%Count,Outer=(J-1)*Count,Inner=J*Count;
        Water.Tri(Inner+K,Outer+Next,Outer+K);
        Water.Tri(Inner+K,Inner+Next,Outer+Next);
    }
    const int Middle=Water.P.Num();
    Water.Vertex(Kit.At(V(Eye,2.)),V::UpVector,Pool);
    for(int K=0;K<Count;++K)Water.Tri(Middle,2*Count+(K+1)%Count,2*Count+K);
    const V Closing=Curb[0];
    Curb.Add(Closing);
    Stem(Id,Curb,8.,8.,Quoin,7);

    // Stepping stones mark the lane under the bridge and round to the pond door.
    const Point Stones[]={{-20.,-1400.},{-14.,-1312.},{-26.,-1224.},{-16.,-1136.},{-24.,-1048.},{-16.,-960.},{-26.,-872.},
        {-22.,-786.},{-104.,-748.},{-190.,-724.},{-270.,-686.},{-346.,-640.},{-432.,-622.}};
    for(int K=0;K<UE_ARRAY_COUNT(Stones);++K)
    {
        const double Wide=33.+5.*(K*5%3);
        Flagstone(Id,V(Stones[K],0.),Wide,5.,K*.7,K%3?Quoin:Shade(Quoin,.92),Flag);
    }
    const Glaze Snow(0xfff3e2,.3f,.05f,.08f),Flame(0xff7a3c,.3f,.05f,.08f),Ruby(0xd83f45,.3f,.05f,.06f),Slate(0x2b3350,.3f,.08f);
    Koi(Id,V(360.,-722.,2.),2.7,44.,Snow,Ruby);
    Koi(Id,V(236.,-690.,2.),3.5,38.,Flame,Snow);
    Koi(Id,V(210.,-768.,2.),.4,34.,Snow,Slate);
    Koi(Id,V(-214.,-1172.,2.),1.2,46.,Flame,Snow);
    Koi(Id,V(-120.,-1262.,2.),-.2,40.,Snow,Ruby);
    Koi(Id,V(228.,-1168.,2.),2.2,42.,Snow,Flame);
    const FVector Pads[]={{478.,-742.,34.},{430.,-692.,25.},{-392.,-468.,37.},{-316.,-534.,27.},{-416.,-1150.,38.},
        {-340.,-1236.,30.},{-240.,-1306.,26.},{434.,-1184.,38.},{366.,-1246.,28.},{150.,-1322.,32.}};
    for(int K=0;K<UE_ARRAY_COUNT(Pads);++K)
    {
        const V Foot(Pads[K].X,Pads[K].Y,4.);
        const Glaze& Pad=K%3?Frond:Sprout;
        // A notched leaf. Its veins fan out from one corner at the heart to a rim that
        // turns up. The rim is a little uneven, and rounds off on both sides of the notch.
        Weave(Water,3,22,false,[&](int Row,int Col)
        {
            constexpr double Reach[]={0.,.5,.9,1.},Rise[]={0.,.5,.7,2.2},Lean[]={0.,-.04,-.12,-.7},Light[]={.76,.98,1.,1.2};
            const double Angle=K*1.9+FMath::Lerp(.28,Round-.28,Col/22.),Aside=FMath::Min(Col,22-Col);
            const double Edge=1.-.12*FMath::Exp(-.8*Aside*Aside)+.022*sin(5.*Angle+K);
            const V Spoke(cos(Angle),sin(Angle),0.);
            return FKnot{Foot+Spoke*(Reach[Row]*FMath::Lerp(1.,Edge,Row/3.)*Pads[K].Z)+V(0.,0.,Rise[Row]),V::UpVector+Spoke*Lean[Row],
                Shade(Pad,Light[Row]*(!Row?1.:Col%2?1.07:.94))};
        },ShutFoot);
        if(K%2)continue;
        // Two blossoms nest here, and the upper one clears the lower throat.
        Blossom(Id,Foot+V(6.,4.,3.),V::UpVector,22.,K%4?Pearl:Petal,K*.8);
        Blossom(Id,Foot+V(6.,4.,11.),V::UpVector,13.,K%4?Petal:Pearl,K*.8+.6);
    }
}

// Flat paving only. It never moves a foot and never stops a shot.
void FGardener::Paths()
{
    const int Hallway=Kit.Paving();
    if(Ornate)
    {
        const Q Pose=Spine(0).Turn;
        auto Ring=[&](double Outer,double Inner,double Up,const Glaze& Paint)
        {
            Turned(Hallway,Heart,Up,Up,Outer*RibReach,Inner*RibReach,Paint,8,Pose);
        };
        Ring(610.,520.,1.5,Flag);
        Ring(520.,290.,1.5,Quoin);
        Ring(290.,256.,1.5,Celadon);
        Ring(256.,0.,1.5,Shade(Quoin,1.05));
        // A sixteen-petal rosette, read best from the gallery. Every petal comes to a point
        // at both ends. The marks along it lie closest together round the shoulder and the
        // outer tip, where the outline turns.
        static constexpr double Marks[]={0.,.3,.45,.55,.65,.73,.8,.87,.94,1.};
        constexpr int Last=UE_ARRAY_COUNT(Marks)-1;
        for(int K=0;K<16;++K)
        {
            // The inlay stays dead flat, so mosaic can still be laid on it. It is listed from
            // its outer tip, because the tiles take their direction from its long inner end.
            const double Angle=(K+.5)*Round/16.;
            const V Way(cos(Angle),sin(Angle),0.),Cross(-Way.Y,Way.X,0.);
            const Glaze Inlay=K%2?Shade(Blush,.86):Shade(Celadon,.94);
            Weave(Kit.Art(Hallway),Last,1,false,[&](int Row,int Col)
            {
                const double U=Marks[Last-Row],Half=62.*pow(FMath::Max(0.,sin(UE_DOUBLE_PI*pow(U,1.3))),.8);
                return FKnot{Heart+Way*(298.+208.*U)+Cross*((1.-2.*Col)*Half)+V(0.,0.,2.2),V::UpVector,Inlay};
            },ShutFoot|ShutTip);
        }
    }
    const int Approach=Kit.Paving();
    Forecourt=Approach;
    if(Ornate)
    {
        // The footpath arrives in courses of two and three broad flags.
        for(int K=0;K<10;++K)
        {
            const int Count=2+K%2;
            const double Wide=264./Count;
            for(int J=0;J<Count;++J)
                Kit.Box(Approach,V(770.+97.*K,-132.+Wide*(J+.5),.5),V(46.4,Wide*.5-2.2,1.5),
                        Shade((K+J)%3?Quoin:Flag,Kiln.FRandRange(.95f,1.04f)));
        }
        const Point Steps[]={{-800.,366.},{-812.,462.},{-790.,556.},{-804.,652.},{-796.,748.},{-806.,842.},
            {-400.,502.},{-470.,566.},{-532.,638.},{-606.,702.},{-668.,774.},{-742.,838.},
            {690.,-930.},{786.,-938.},{882.,-922.},{978.,-934.}};
        for(int K=0;K<UE_ARRAY_COUNT(Steps);++K)
            Flagstone(Approach,V(Steps[K],2.),41.+4.*(K*5%3),0.,K*.9,K%3?Quoin:Flag,Flag);
    }
    const int Tiles=Kit.Paving();
    if(!Ornate)return;
    auto Lay=[&](FSpan X,FSpan Y,const Glaze& Paint)
    {
        Face(Tiles,V(X.Lo,Y.Lo,1.5),V(X.Hi,Y.Lo,1.5),V(X.Hi,Y.Hi,1.5),V(X.Lo,Y.Hi,1.5),Paint);
    };
    for(int J=0;J<4;++J)for(int K=0;K<10;++K)
    {
        const double X=-1070.+140.*J,Y=-1050.+130.*K;
        Lay({X,X+140.},{Y,Y+130.},(J+K)%2?Shade(Cream,.9):Shade(Celadon,.88));
    }
    // Thresholds under the pond door and the garden door.
    Lay({-510.,-490.},{-730.,-510.},Flag);
    Lay({-910.,-690.},{250.,270.},Flag);
}

void FGardener::Garden()
{
    // Clipped beds beside the footpath give the first cover from the gate.
    for(int S:{-1,1})
    {
        const FSpan X{900.,1140.},Y=Flip(S,200.,290.);
        const int Bed=Make(Part::Prop,{},150);
        Body(Bed,Lot,X,Y,{-10.,110.});
        if(!Ornate)continue;
        Trim(Bed,Lot,X,Y,{-10.,42.},Flag);
        Trim(Bed,Lot,{X.Lo-4.,X.Hi+4.},{Y.Lo-4.,Y.Hi+4.},{36.,46.},Quoin);
        // The hedge is clipped to a box with round shoulders, in one skin that
        // still shows where the shears passed. Its foot hides in the coping, its top
        // is a fan round one corner, and the seam runs up the middle of the side that
        // faces away from the path.
        const double Long=X.Half()-4.,Deep=Y.Half()-4.;
        const V Bole(X.Mid(),Y.Mid(),44.);
        auto Boxy=[](double Share){return FMath::Sign(Share)*pow(FMath::Abs(Share),.36);};
        Sheet(Kit.Art(Bed),7,28,[&](double U,double W)
        {
            const double Climb=Quarter*U,Angle=Round*W-S*Quarter,Tuft=1.+.016*sin(9.*Angle+2.6*U)*sin(5.*U+1.)+.012*sin(13.*Angle-4.*U);
            return Bole+V(Long*Boxy(cos(Climb))*Boxy(cos(Angle))*Tuft,-Deep*Boxy(cos(Climb))*Boxy(sin(Angle))*Tuft,68.*Boxy(sin(Climb)));
        },[](double U,double W)
        {
            return Shade(Blend(Frond,Sprout,1.5*U-.5),.74+.3*U+.07*sin(9.*Round*W+2.6*U));
        },ShutTip);
        for(int K=0;K<9;++K)
        {
            // Each blossom rests on the skin and leans out with it. They are
            // spaced so that no two of them touch.
            const double Out=24.*K-96.,Aside=(K*2%5-2)*15.;
            const double Rest=1.-pow(FMath::Abs(Out)/Long,2./.36)-pow(FMath::Abs(Aside)/Deep,2./.36);
            Blossom(Bed,Bole+V(Out,Aside,68.*pow(FMath::Max(.02,Rest),.18)+.6),V(Out/400.,Aside/90.,1.).GetSafeNormal(),
                    15.+3.*(K%3),K%2?Petal:Pearl,K*1.3);
        }
    }

    // A vine-wrapped arbor frames the flank door. The hoop clears 340 cm.
    const FSide Gate(V(-536.,636.,0.),3.*Eighth);
    const int Arbor=Make(Part::Timber,{},180);
    auto Hoops=[&](double U,double Grow)
    {
        const double Angle=UE_DOUBLE_PI*U;
        return Gate.At(0.,(130.+Grow)*cos(Angle),238.+(142.+Grow)*sin(Angle));
    };
    for(int S:{-1,1})Body(Arbor,Gate,{-12.,12.},{S*130.-10.,S*130.+10.},{-20.,242.});
    for(int K=0;K<6;++K)Bar(Arbor,Hoops(K/6.,0.),Hoops((K+1)/6.,0.),12.,10.);

    // Seedlings for sale on a two-step stand.
    const int Stand=Make(Part::Prop,{});
    Solid(Stand,Lot,{120.,380.},{880.,980.},{-8.,46.},Umber);
    Solid(Stand,Lot,{120.,380.},{930.,980.},{46.,92.},Umber);
    // Two stone lanterns. One marks the turn to the bridge, one the garden door.
    const V Posts[]={V(716.,-756.,0.),V(-1010.,430.,0.)};
    int Beacons[2]={};
    for(int K=0;K<2;++K)
    {
        Beacons[K]=Make(Part::Prop,{},130);
        Kit.Block(Beacons[K],Posts[K]+V(0.,0.,80.),V(20.,20.,90.));
    }
    if(!Ornate)return;

    TArray<V> Frame={Gate.At(0.,130.,-10.),Gate.At(0.,130.,120.)},Creeper;
    for(int K=0;K<=28;++K)Frame.Add(Hoops(K/28.,0.));
    Frame.Add(Gate.At(0.,-130.,120.));
    Frame.Add(Gate.At(0.,-130.,-10.));
    // The path climbs the +Y post first, so X turns the upper face outward.
    Moulding(Arbor,Frame,Gate.Out(),8.,9.,12.,Plum);
    Moulding(Arbor,Frame,Gate.Out(),-9.,14.,5.,Gilt);
    for(int S:{-1,1})Trim(Arbor,Gate,{-19.,19.},{S*130.-17.,S*130.+17.},{-6.,26.},Lagoon);
    for(int K=0;K<=54;++K)
    {
        const double U=K/54.,Curl=U*Round*7.;
        Creeper.Add(Hoops(-.1+1.2*U,15.+7.*cos(Curl))+Gate.Out()*(15.*sin(Curl)));
    }
    Vine(Arbor,Creeper,4.6,V(0.,0.,1.),19.,5);
    Lantern(Arbor,Gate.At(0.,0.,371.),10.,18.);

    Trim(Stand,Lot,{114.,386.},{874.,934.},{42.,49.},Cedar);
    Trim(Stand,Lot,{114.,386.},{926.,985.},{88.,95.},Cedar);
    for(int Row=0;Row<2;++Row)for(int J=0;J<4;++J)
    {
        const V Foot(156.+62.*J+14.*Row,Row?955.:903.,Row?95.:49.);
        const Glaze& Pot=(J+Row)%3==0?Jade:(J+Row)%3==1?Rose:Cream;
        Crock(Stand,Foot,11.,17.,22.,Pot);
        Stem(Stand,Drawn({Foot+V(0.,0.,17.),Foot+V(3.,2.,40.),Foot+V(9.,-5.,58.+6.*(J%2))},3),2.2,1.5,Shade(Frond,.8),Frond,5);
        for(int S:{-1,1})Leaf(Stand,Foot+V(0.,0.,18.),Foot+V(S*24.,S*7.,38.),V::UpVector,8.,S>0?Frond:Sprout);
        Blossom(Stand,Foot+V(9.,-6.,59.+6.*(J%2)),V(.25,-.6,.6).GetSafeNormal(),18.,(J+Row)%2?Petal:Pearl,J*1.1);
    }
    for(int K=0;K<2;++K)
    {
        const int Id=Beacons[K];
        const V& Foot=Posts[K];
        // A broad foot, a waisted shaft and a shallow bowl, all cut in stone.
        Spun(Id,Foot,Q::Identity,{{33.6,-6.,Shade(Flag,.8)},{33.,6.,Flag},{30.6,12.,Shade(Flag,1.08)},{26.,15.6,Flag},{15.6,18.,Shade(Flag,.8)},
            {15.6,18.,Shade(Quoin,.8)},{14.2,32.,Quoin},{12.2,58.,Quoin},{12.,78.,Quoin},{13.4,86.,Shade(Quoin,.86)},
            {21.,89.4,Shade(Quoin,.84)},{27.4,93.,Quoin},{28.6,95.,Shade(Quoin,1.1)},{27.8,96.,Quoin}},20);
        Turned(Id,Foot,96.,96.,28.,0.,Quoin,20);
        for(int J=0;J<4;++J)
        {
            const V Corner(22.*cos(J*Quarter),22.*sin(J*Quarter),0.);
            Stem(Id,{Foot+Corner+V(0.,0.,95.),Foot+Corner+V(0.,0.,143.)},3.,3.,Plum,8);
        }
        // A paper lantern hangs from the roof and fills the cage.
        Lantern(Id,Foot+V(0.,0.,142.),0.,15.);
        Turned(Id,Foot,142.,142.,0.,37.,Lagoon,20);
        Spun(Id,Foot,Q::Identity,{{36.8,141.8,Shade(Lagoon,.7)},{38.6,143.8,Lagoon},{38.,146.4,Shade(Lagoon,1.16)},
            {38.,146.4,Shade(Jade,.8)},{29.,150.4,Jade},{19.,156.4,Jade},{11.8,162.,Jade},{8.8,166.2,Shade(Jade,1.12)},{3.,167.,Shade(Jade,.8)}},20);
        Lotus(Id,Foot+V(0.,0.,164.),8.4,22.,Rose,Blush);
    }

    // Planting comes from the island's own instanced species. It stays off the
    // routes and, like the plants outside, has no collision.
    auto Plant=[&](FName Species,double X,double Y,double Yaw,double Scale)
    {
        Kit.Site.Canopy.Add(Species,Kit.At(V(X,Y,-3.)),Yaw,Scale);
    };
    const Point Clumps[]={{-520.,-1140.},{-470.,-1262.},{-330.,-1378.},{-110.,-1432.},{190.,-1420.},{380.,-1352.},
        {566.,-1232.},{640.,-1120.},{648.,-690.},{470.,-600.},{760.,320.},{770.,-330.},{520.,620.},{300.,760.},
        {-20.,780.},{-210.,700.},{-590.,440.},{-1000.,320.},{-1150.,130.},{-1150.,-420.},{-1160.,-560.},{-1150.,-900.},
        {-1130.,-1110.},{-880.,-1140.},{-640.,-1150.}};
    for(int K=0;K<UE_ARRAY_COUNT(Clumps);++K)
    {
        const Point& Here=Clumps[K];
        const bool Wet=K<10;
        Plant(Wet?(K%2?"Butterbur":"Caltha"):K%3==0?"Fern":K%3==1?"Cyclamen":"Caltha",Here.X,Here.Y,K*2.4,.86+.15*(K%4));
        Plant(Wet?"Caltha":"Cyclamen",Here.X+34.*cos(K*1.7),Here.Y+34.*sin(K*1.7),K*1.3,.62+.11*(K%3));
    }
}

// The ground at a place, in the frame of the house. The lot is level, but nothing that is set
// by this can float or drown where the lawn begins to roll.
double FGardener::Earth(Point P) const
{
    const V Here=Kit.At(V(P,0.));
    return FNightLandscape::Height(Here.X,Here.Y)-Kit.Origin.Z;
}
V FGardener::Sown(Point P,double Up) const
{
    return V(P,Earth(P)+Up);
}

// A strap leaf with a groove down its middle. Way is where it leans. Stand bends it: at 0 it
// arches over until its tip lies down again, at 1 it is a blade.
void FGardener::Strap(int Id,V Foot,V Way,double Long,double Wide,double Stand,const Glaze& Low,const Glaze& High)
{
    if(!Ornate)return;
    // How far along it a row lies, its share of the breadth, and its tone.
    static constexpr double Rows[][3]={{0.,.34,.66},{.3,.86,.9},{.6,1.,1.02},{.84,.58,1.1},{1.,0.,1.16}};
    constexpr int Last=UE_ARRAY_COUNT(Rows)-1;
    const V Aside=V::UpVector^Way;
    const double Reach=FMath::Lerp(.62,.1,Stand),More=FMath::Lerp(.3,.14,Stand),Climb=FMath::Lerp(.7,1.02,Stand);
    auto On=[&](double T)
    {
        return Foot+Way*(Long*T*(Reach+More*T))+V(0.,0.,Long*T*(Climb-Reach*T*T));
    };
    Weave(Kit.Art(Id),Last,2,false,[&](int Row,int Col)
    {
        const double T=Rows[Row][0],S=Row==Last?0.:Col-1.,Half=Wide*Rows[Row][1];
        const V Run=(On(FMath::Min(1.,T+.02))-On(FMath::Max(0.,T-.02))).GetSafeNormal(),Sky=Run^Aside;
        return FKnot{On(T)+Aside*(S*Half)+Sky*(.34*Half*FMath::Abs(S)),Sky-Aside*(.5*S),
            Shade(Blend(Low,High,T),Rows[Row][2]*(S==0.?.84:S>0.?.95:1.08))};
    },ShutTip);
}
// A flower no bigger than a coin: one star of five petals round a gold eye.
void FGardener::Floret(int Id,V Where,V Look,double Size,const Glaze& Paint,double Spin)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const Q Pose=Q::FindBetweenNormals(V::UpVector,Look)*Q(V::UpVector,Spin);
    const Glaze Notch=Shade(Blend(Paint,Tendril,.5),.8);
    const int Eye=Mesh.P.Num();
    Pin(Mesh,FKnot{Where+Look*(.1*Size),Look,Throat});
    for(int K=0;K<10;++K)
    {
        const double Angle=K*Round/10.;
        const V Spoke=Pose.RotateVector(V(cos(Angle),sin(Angle),0.));
        const bool Tip=K%2>0;
        Pin(Mesh,FKnot{Where+Spoke*((Tip?1.:.42)*Size)+Look*((Tip?.3:.06)*Size),Look+Spoke*(Tip?-.3:.5),Tip?Paint:Notch});
    }
    for(int K=0;K<10;++K)Mesh.Tri(Eye,Eye+1+(K+1)%10,Eye+1+K);
}
// An orchid in the open ground. Grown runs from a seedling at 0 through a plant in bud at .6 to
// one in flower at 1. Which picks the habit, so no two stand alike.
void FGardener::Orchis(int Id,V Foot,double Grown,int Which,const Glaze& Flower)
{
    if(!Ornate)return;
    const double Turn=Round*Toss(Which,1);
    const int Leaves=Grown<.4?3:Grown<.7?4:5;
    for(int K=0;K<Leaves;++K)
    {
        const double Angle=Turn+2.4*K+Toss(Which,10+K,-.25,.25);
        Strap(Id,Foot,V(cos(Angle),sin(Angle),0.),(11.+17.*Grown)*Toss(Which,20+K,.8,1.08),2.+2.3*Grown,Toss(Which,30+K,.16,.6),
            Shade(Frond,.66),Blend(Frond,Sprout,Toss(Which,40+K,.25,.85)));
    }
    if(Grown<.5)return;
    // The spray bends over at its tip. Two flowers hang on either side of it, each on a stalk
    // long enough that no petal is run through, and a bud closes the end.
    const double Lean=Turn+1.2+Toss(Which,50,-.5,.5),Tall=(27.+11.*Grown)*Toss(Which,51,.9,1.04);
    const V Way(cos(Lean),sin(Lean),0.),Aside(-Way.Y,Way.X,0.);
    const Glaze Stalk=Blend(Frond,Tendril,.4);
    const TArray<V> Spray=Drawn({Foot-V(0.,0.,1.),Foot+Way*(.05*Tall)+V(0.,0.,.6*Tall),Foot+Way*(.3*Tall)+V(0.,0.,.95*Tall)},2);
    Stem(Id,Spray,.95,.5,Shade(Frond,.78),Stalk,4);
    auto Tight=[&](V Seat,V Look,double Size)
    {
        Spun(Id,Seat,Q::FindBetweenNormals(V::UpVector,Look),{{.11*Size,-.06*Size,Sprout},{.32*Size,.3*Size,Blend(Sprout,Flower,.6)},
            {.27*Size,.62*Size,Flower},{0.,Size,Blend(Flower,Pearl,.4)}},6);
    };
    const bool Open=Grown>.8;
    for(int K=0;K<2;++K)
    {
        const double S=K?-1.:1.;
        const V Node=Spray[3-K],Seat=Node+Aside*(S*(Open?7.4-.6*K:3.2))+Way+V(0.,0.,Open?3.4:2.4);
        const V Look=(Way*.42+Aside*(S*.52)+V(0.,0.,.74)).GetSafeNormal();
        Stem(Id,{Node,Seat},.42,.42,Stalk,3);
        if(Open)Blossom(Id,Seat,Look,K?7.8:9.,Flower,Round*Toss(Which,60+K));
        else Tight(Seat,Look,5.4);
    }
    Tight(Spray.Last(),(Way*.86+V(0.,0.,.5)).GetSafeNormal(),6.4);
}
// Irises stand in fans, two ranks of blades that lean away from each other. A flower has three
// falls with a gold signal on each and three standards.
void FGardener::Iris(int Id,V Foot,double Size,int Which,bool Flower)
{
    if(!Ornate)return;
    const double Turn=Round*Toss(Which,1);
    for(int K=0;K<7;++K)
    {
        const double Rank=K/2,Angle=Turn+(K%2?UE_DOUBLE_PI:0.)+Toss(Which,10+K,-.5,.5);
        const V Way(cos(Angle),sin(Angle),0.);
        Strap(Id,Foot+Way*(.024*Size*(1.+Rank)),Way,Size*Toss(Which,20+K,.7,1.05),.058*Size,1.-.09*Rank-Toss(Which,30+K,0.,.08),
            Shade(Frond,.56),Blend(Frond,Celadon,Toss(Which,40+K,.1,.55)));
    }
    if(!Flower)return;
    const V Way(cos(Turn+1.5),sin(Turn+1.5),0.),Head=Foot+Way*(.08*Size)+V(0.,0.,.9*Size);
    Stem(Id,{Foot,Foot+Way*(.02*Size)+V(0.,0.,.5*Size),Head},1.,.7,Shade(Frond,.74),Frond,4);
    for(int K=0;K<6;++K)
    {
        const double Angle=Turn+K*Round/6.;
        const V Look(cos(Angle),sin(Angle),0.);
        if(K%2)Strap(Id,Head,Look,.17*Size,.048*Size,.86,Shade(Violet,.86),Blend(Violet,Pearl,.5));
        else Strap(Id,Head,Look,.21*Size,.07*Size,.02,Throat,Violet);
    }
}
// A plantain lily. Broad leaves arch out of one crown, the old ones low and the young ones
// upright in the middle. Each has a pale hem, so that from the gate a clump is still made of
// leaves and not of green.
void FGardener::Hosta(int Id,V Foot,double Size,int Which,const Glaze& Low,const Glaze& High)
{
    if(!Ornate)return;
    // How far along it a row lies, its share of the breadth, and its tone. It is a stalk at first.
    static constexpr double Rows[][3]={{0.,.07,.5},{.24,.12,.7},{.4,.8,.88},{.58,1.,1.},{.78,.74,1.06},{.92,.34,1.1},{1.,0.,1.1}};
    constexpr int Last=UE_ARRAY_COUNT(Rows)-1;
    const Glaze Pale=Blend(High,Cream,.6);
    const double Turn=Round*Toss(Which,1);
    for(int K=0;K<7;++K)
    {
        const double Angle=Turn+2.4*K+Toss(Which,10+K,-.2,.2),Stand=FMath::Clamp(.05+.11*K+Toss(Which,20+K,-.05,.08),0.,.85);
        const double Long=Size*(1.06-.075*K)*Toss(Which,30+K,.9,1.06),Wide=.3*Size*(1.-.07*K);
        const double Reach=FMath::Lerp(.62,.2,Stand),Climb=FMath::Lerp(.62,1.,Stand);
        const V Way(cos(Angle),sin(Angle),0.),Aside=V::UpVector^Way;
        auto On=[&](double T)
        {
            return Foot+Way*(Long*T*(Reach+.3*T))+V(0.,0.,Long*T*(Climb-Reach*T*T));
        };
        Weave(Kit.Art(Id),Last,4,false,[&](int Row,int Col)
        {
            const double T=Rows[Row][0],S=Row==Last?0.:.5*Col-1.,Half=Wide*Rows[Row][1];
            const V Run=(On(FMath::Min(1.,T+.02))-On(FMath::Max(0.,T-.02))).GetSafeNormal(),Sky=Run^Aside;
            const Glaze Coat=T>.3 && FMath::Abs(S)>.9?Pale:Blend(Low,High,.15+.9*T);
            return FKnot{On(T)+Aside*(S*Half)+Sky*(.34*Half*S*S),Sky-Aside*(.66*S),Shade(Coat,Rows[Row][2]*(S==0.?.86:S>0.?.95:1.06))};
        },ShutTip);
    }
}
// A low mound that goes into the ground all round: a stone, or a cushion of moss. Size is half
// its length, half its breadth and its height.
void FGardener::Hummock(int Id,Point Middle,V Size,double Turn,int Which,const Glaze& Low,const Glaze& High,int Sides)
{
    if(!Ornate)return;
    static constexpr double Reach[]={1.,.86,.52,0.},Rise[]={-.34,.46,.9,1.},Tilt[]={.4,1.,2.6,1.},Light[]={.6,.86,1.02,1.1};
    const Q Pose(V::UpVector,Turn);
    const V Foot=Sown(Middle,0.);
    Weave(Kit.Art(Id),3,Sides,true,[&](int Row,int Col)
    {
        const double Angle=Col*Round/Sides,Lump=1.+.13*sin(2.*Angle+Which)+.08*sin(3.*Angle-1.7*Which);
        const double Swell=Row==1 || Row==2?1.+.14*sin(2.*Angle+2.3*Row+Which):1.;
        const V Spoke=Pose.RotateVector(V(cos(Angle),sin(Angle),0.));
        const V Flat=Pose.RotateVector(V(cos(Angle)*Size.X,sin(Angle)*Size.Y,0.))*(Reach[Row]*Lump);
        return FKnot{Foot+Flat+V(0.,0.,Size.Z*Rise[Row]*Swell),(Row==3?V::ZeroVector:Spoke)+V(0.,0.,Tilt[Row]),
            Shade(Blend(Low,High,Rise[Row]),Light[Row])};
    },ShutTip);
}
// A cane of bamboo with a ridge at every joint, sawn off square at its far end. The near one is
// open and belongs in the ground or inside whatever it grows from.
void FGardener::Culm(int Id,V From,V To,double Girth,int Joints,const Glaze& Paint)
{
    if(!Ornate)return;
    const V Run=To-From,Way=Run.GetSafeNormal(),Side=(Way^(FMath::Abs(Way.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
    const double Long=Run.Size();
    TArray<FGirth> Marks;
    auto Mark=[&](double Along,double Share,double Light)
    {
        Marks.Add(FGirth{From+Way*Along,Girth*Share,Girth*Share,Shade(Paint,Light)});
    };
    Mark(0.,1.,.86);
    for(int J=1;J<=Joints;++J)
    {
        const double Seat=Long*(J-.4)/(Joints+.2);
        Mark(Seat-.5*Girth,.97,.84);
        Mark(Seat,1.16,1.14);
        Mark(Seat+.5*Girth,.95,.72);
    }
    Mark(Long,.98,1.);
    Bent(Id,Marks,Side,8);
    Spun(Id,To,Q::FindBetweenNormals(V::UpVector,Way),{{.98*Girth,0.,Shade(Paint,1.2)},{.7*Girth,.04*Girth,Shade(Paint,1.1)},
        {.64*Girth,-1.3*Girth,Shade(Paint,.22)},{0.,-1.4*Girth,Shade(Paint,.18)}},8);
}
// A bamboo dipper. Foot is under its cup. The handle runs out along Way, and Rest is how high
// above Foot its end lies.
void FGardener::Dipper(int Id,V Foot,V Way,double Rest)
{
    if(!Ornate)return;
    Spun(Id,Foot,Q::Identity,{{3.8,0.,Shade(Bamboo,.6)},{4.2,.8,Shade(Bamboo,.86)},{4.2,5.4,Bamboo},{4.4,6.2,Shade(Bamboo,1.2)},
        {3.7,6.2,Shade(Bamboo,1.06)},{3.5,3.8,Shade(Bamboo,.4)},{0.,3.8,Pool}},12);
    Culm(Id,Foot+Way*3.8+V(0.,0.,4.6),Foot+Way*47.+V(0.,0.,Rest),.95,3,Bamboo);
}
// Rings that run out from where water lands. Every crest has a pale back and they die down
// with the distance. Where lies on the surface.
void FGardener::Eddies(int Id,V Where,double First,double Gap,int Count)
{
    if(!Ornate)return;
    for(int N=0;N<Count;++N)
        Weave(Kit.Art(Id),2,18,false,[&](int Row,int Col)
        {
            const double Angle=Col*Round/18.,Side=Row-1.;
            const double Far=First+Gap*(N+.2*Side)+.06*First*sin(3.*Angle+2.*N);
            const V Spoke(cos(Angle),sin(Angle),0.);
            return FKnot{Where+Spoke*Far+V(0.,0.,Row==1?.55-.12*N:-.15),V::UpVector+Spoke*(.5*Side),
                Row==1?Blend(Brook,Foam,.7-.25*N):Blend(Shallows,Brook,.5)};
        });
}
// Scalloped tiles set on edge round a bed. Line runs along the hem, and Side is 1 when the
// outside lies to its left. Each was pressed by hand and has sunk a little as it liked. The
// glaze has worn off the crests.
void FGardener::Ripples(int Id,const TArray<V>& Line,double Side,double Tall,int Which)
{
    if(!Ornate)return;
    // From the foot outside, over the crest, to the foot inside.
    static constexpr double Scallop[]={.5,.86,1.,.86,.5},Deep[]={2.5,1.9,-1.9,-2.5},Lean[]={1.,.75,-.75,-1.},Light[]={.58,1.,.96,.58};
    for(int K=1;K<Line.Num();++K)
    {
        const V Leg=Line[K]-Line[K-1],Out=(V::UpVector^Leg.GetSafeNormal2D())*Side,Along=Out^V::UpVector;
        const V Foot=Sown(Point((Line[K].X+Line[K-1].X)*.5,(Line[K].Y+Line[K-1].Y)*.5),0.);
        const double Half=.5*Leg.Size()-.3,High=Tall*Toss(Which,K,.88,1.12),Tip=Toss(Which,K+300,-.9,1.5),Pick=Toss(Which,K+600);
        const Glaze Coat=Shade(Pick<.16?Celadon:Pick<.72?Jade:Lagoon,Toss(Which,K+900,.86,1.1)),Edge=Worn(Coat,.5);
        Weave(Kit.Art(Id),3,4,false,[&](int Row,int Col)
        {
            // It is thickest in the middle, like a cushion.
            const double S=.5*Col-1.,Thick=1.-.62*S*S*S*S;
            const bool Low=Row==0 || Row==3;
            const double Rise=Low?-3.:High*Scallop[Col];
            return FKnot{Foot+Out*(Deep[Row]*Thick+Tip*Rise/High)+Along*(S*Half)+V(0.,0.,Rise),
                Out*Lean[Row]+Along*(.7*S)+V(0.,0.,Low?0.:.7),Shade(Low?Coat:Edge,Light[Row])};
        });
    }
}
// A gutter of clay tiles, let into the ground between two banks of earth. Every tile lies on the
// next one down, so the joints read from a distance and nothing leaks. Marks run downstream from
// where the jet lands, with the water's height above the ground for Z. Lip is where it falls out.
void FGardener::Rill(int Id,const TArray<V>& Marks,V Lip,int Which)
{
    if(!Ornate)return;
    auto& Mesh=Kit.Art(Id);
    const TArray<V> Line=Paced(Drawn(Marks,6),29.);
    const int Last=Line.Num()-1;
    auto Ahead=[&](int K)
    {
        return (Line[FMath::Min(K+1,Last)]-Line[FMath::Max(K-1,0)]).GetSafeNormal2D();
    };
    // By the joint K: so far on, so far to the left, and so far above the water.
    auto On=[&](int K,double Fore,double Off,double Rise)
    {
        const V Run=Ahead(K);
        return Sown(Point(Line[K].X+Run.X*Fore-Run.Y*Off,Line[K].Y+Run.Y*Fore+Run.X*Off),Line[K].Z+Rise);
    };
    for(int S:{-1,1})
    {
        // Moss creeps up the bank and stops where the tiles begin.
        Weave(Mesh,Last-1,2,S>0,[&](int Row,int Col)
        {
            const int K=Row+1,Dice=2*Which+S;
            const V Run=Ahead(K),Out=V(-Run.Y,Run.X,0.)*S;
            const double Up=Line[K].Z,Fore=K==1?-9.:K==Last?-12.:0.;
            const double Off=Col==0?26.5+5.*Toss(Dice,K):Col==1?21.5:16.8,Rise=Col==0?-Up-1.6:Col==1?1.-.25*Up:1.5;
            const Glaze Coat=Col==2?Soil:Blend(Soil,Col?Lichen:Moss,Toss(Dice,K+40,.25,.95));
            return FKnot{On(K,Fore,S*Off,Rise),Out*(Col==0?.9:Col==1?.55:.1)+V::UpVector,Shade(Coat,Col==0?.8:Col==1?1.:.9)};
        });
        // Over the edge of a tile, from the bank to the water.
        static constexpr double Off[]={17.6,16.2,13.4,11.4},Up[]={.3,3.,2.8,-.9},Lean[]={1.,.5,-.5,-1.},Sky[]={.25,1.,1.,.55},Light[]={.7,1.04,1.,.5};
        for(int K=1;K<Last;++K)
        {
            const double Age=Toss(2*Which+S,K+80),Skew=Toss(2*Which+S,K+120,-.5,.5);
            const Glaze Clay=Shade(Blend(Terracotta,Age<.3?Moss:Biscuit,Age<.3?.42:Age),Toss(2*Which+S,K+160,.88,1.12));
            Weave(Mesh,1,3,S>0,[&](int Row,int Col)
            {
                const V Run=Ahead(K+Row),Out=V(-Run.Y,Run.X,0.)*S;
                return FKnot{On(K+Row,Row?1.8:K==1?-9.:0.,S*(Off[Col]+(Row?.4+Skew:0.)),Up[Col]+(Row?.8:0.)),
                    Out*Lean[Col]+V(0.,0.,Sky[Col]),Shade(Clay,Light[Col]*(Row?1.06:.94))};
            });
        }
    }
    // The water. It keeps its level from bank to bank and only its light is troubled. At the end it
    // draws together and slides over the lip.
    const Point End(Line[Last].X,Line[Last].Y),Landing(Lip.X,Lip.Y);
    Weave(Mesh,Last+2,3,false,[&](int Row,int Col)
    {
        static constexpr double Across[]={-12.2,-4.2,4.6,12.2};
        const int K=FMath::Min(Row,Last),Slide=Row-K;
        const V Run=Ahead(K),Cross(-Run.Y,Run.X,0.);
        if(!Slide)
        {
            const bool Bank=Col==0 || Col==3;
            return FKnot{On(K,0.,Across[Col],0.),V::UpVector+Run*Toss(Which+Col,K+200,-.07,.07)+Cross*Toss(Which+Col,K+240,-.05,.05),
                Bank?Shallows:Shade(Blend(Shallows,Pool,.5),Toss(Which+Col,K+280,.86,1.2))};
        }
        const Point Spot=FMath::Lerp(End,Landing,Slide==1?.55:1.);
        const double Rise=Slide==1?FMath::Lerp(Line[Last].Z,Lip.Z,.25):Lip.Z;
        return FKnot{Sown(Spot,Rise)+Cross*(Across[Col]*(Slide==1?.84:.7)),V::UpVector+Run*(Slide==1?.7:.35),
            Blend(Brook,Foam,Slide==1?.25:.6)};
    });
    for(int K=2;K<Last;++K)
    {
        // Here and there it wrinkles below a joint, in a crescent that bows downstream.
        if(Toss(Which,K+320)>.55)continue;
        const V Run=Ahead(K),Cross(-Run.Y,Run.X,0.);
        const double Fore=Toss(Which,K+360,5.,17.),Bend=Toss(Which,K+400,2.6,4.6);
        Weave(Mesh,1,4,false,[&](int Row,int Col)
        {
            const double T=.5*Col-1.,Arch=1.06-T*T;
            return FKnot{On(K,Fore+Bend*Arch+(Row?1.5*Arch:0.),9.6*T,.28),V::UpVector+Run*(Row?.35:-.35)+Cross*(.1*T),Blend(Brook,Foam,.55*Arch)};
        });
    }

    // The dish that takes the jet. Its rim is open towards the first tile.
    const V Way=Ahead(0);
    const double Turn=FMath::Atan2(Way.Y,Way.X),Level=Line[0].Z;
    const Point Eye(Line[0].X,Line[0].Y);
    const Glaze Dish[]={Shade(Lagoon,.62),Lagoon,Worn(Celadon,.5),Shade(Celadon,.56)};
    Weave(Mesh,3,18,true,[&](int Row,int Col)
    {
        static constexpr double Reach[]={31.,27.4,22.8,20.4},Lean[]={1.,.5,-.45,-1.},Sky[]={.4,1.,1.,.5};
        const double Angle=Turn+FMath::Lerp(.68,Round-.68,Col/18.);
        const V Spoke(cos(Angle),sin(Angle),0.);
        return FKnot{Sown(Eye,Row==0?-2.:Level+(Row==1?2.4:Row==2?2.7:-1.2))+Spoke*Reach[Row],Spoke*Lean[Row]+V(0.,0.,Sky[Row]),Dish[Row]};
    });
    Weave(Mesh,2,18,true,[&](int Row,int Col)
    {
        const double Angle=Col*Round/18.,Far=Row==0?21.4:Row==1?6.6:0.;
        const V Spoke(cos(Angle),sin(Angle),0.);
        return FKnot{Sown(Eye,Level+.24)+Spoke*Far,V::UpVector,Row==0?Shallows:Row==1?Brook:Foam};
    },ShutTip);
    Eddies(Id,Sown(Eye,Level+.24),6.4,6.2,2);
}

// Planting along the foot of a wall that F faces: a bank of dark earth behind a broken row of
// cobbles. Broad leaves overhang the stones and blades stand behind them against the glass. By
// the bath it is irises throughout.
void FGardener::Border(const FSide& F,FSpan Y,bool Herbs,int Which)
{
    if(!Ornate)return;
    const int Id=Forecourt;
    const double Long=2.*Y.Half();
    // How far it comes out from the wall. It wanders, and rounds off at both ends.
    auto Front=[&](double W)
    {
        return (53.+6.*sin(5.2*W+Which)+4.*sin(13.*W-2.*Which))*pow(FMath::Max(.02,1.-pow(FMath::Abs(2.*W-1.),6.)),.35);
    };
    auto Set=[&](double U,double W,double Up)
    {
        const V Spot=F.At(FMath::Lerp(11.,Front(W),U),FMath::Lerp(Y.Lo,Y.Hi,W),0.);
        return Sown(Point(Spot.X,Spot.Y),Up-2.6+11.*(1.-U*U*U)*FMath::Min(1.,9.*FMath::Min(W,1.-W)));
    };
    Sheet(Kit.Art(Id),4,FMath::Max(6,FMath::RoundToInt32(Long/18.)),[&](double U,double W){return Set(U,W,0.);},[&](double U,double W)
    {
        return Shade(Blend(Soil,Moss,.7*U*U*U*(.5+.5*sin(17.*W+Which))),.86+.13*sin(23.*W+6.*U+Which));
    });

    const double Yaw=FMath::Atan2(F.Along().Y,F.Along().X);
    int K=0;
    for(double S=10.+Toss(Which,70,0.,9.);S<Long-10.;++K)
    {
        const double Size=Toss(Which,200+K,6.5,13.);
        S+=Size;
        if(S<Long-8. && Toss(Which,260+K)<.84)
        {
            const V Spot=F.At(Front(S/Long)+Toss(Which,320+K,-3.,3.5),Y.Lo+S,0.);
            const bool Green=Toss(Which,380+K)<.34;
            Hummock(Id,Point(Spot.X,Spot.Y),V(Size,Size*Toss(Which,440+K,.62,.86),Size*Toss(Which,500+K,.5,.8)),Yaw+Toss(Which,560+K,-.3,.3),
                50*Which+K,Green?Moss:Shade(Flag,.66),Green?Lichen:K%3?Quoin:Flag,8);
        }
        S+=.9*Size+Toss(Which,620+K,0.,6.);
    }
    K=0;
    for(double S=22.+Toss(Which,71,0.,12.);S<Long-18.;++K)
    {
        const int Seed=90*Which+K;
        if(Herbs)
        {
            Iris(Id,Set(K%2?.34:.68,S/Long,-1.),Toss(Which,700+K,29.,40.),Seed,K%3==1);
            S+=Toss(Which,760+K,16.,31.);
            continue;
        }
        const double Step=Toss(Which,760+K,40.,62.);
        if(K%3==2)Orchis(Id,Set(.64,S/Long,-1.),.95,Seed,(K+Which)%2?Pearl:Petal);
        else Hosta(Id,Set(.7,S/Long,-1.),Toss(Which,820+K,20.,26.),Seed,Shade(Frond,.6),K%2?Blend(Frond,Jade,.4):Blend(Frond,Sprout,.6));
        if(S+.5*Step<Long-24. && Toss(Which,880+K)<.7)
            Iris(Id,Set(.3,(S+.5*Step)/Long,-1.),Toss(Which,940+K,29.,39.),Seed+45,K%4==1);
        S+=Step;
    }
}

// The working garden between the main door and the seedling stand. Four beds in the outline of
// the petals in the hall lie in raked gravel, and each holds orchids of another age: in flower by
// the path, in bud, under glass, and half planted where the gardener was kneeling a moment ago.
// A rill from the rain jar runs between them to the bowl where the cans are filled.
void FGardener::Nursery()
{
    if(!Ornate)return;
    const int Id=Forecourt;
    auto& Mesh=Kit.Art(Id);
    const Point Eye(Heart.X,Heart.Y);
    const Glaze Grit(Blend(Quoin,Cedar,.36).Color,.94f),Dust(Blend(Quoin,Cedar,.7).Color,.94f);
    // A place by its bearing from the middle of the glasshouse, in degrees, and its distance.
    auto Set=[&](double Degrees,double Far)
    {
        const double Angle=FMath::DegreesToRadians(Degrees);
        return Eye+Point(cos(Angle),sin(Angle))*Far;
    };
    // Where the gravel gives way to grass.
    auto Shore=[](double Angle){return 1376.+33.*sin(8.3*Angle+.6)+22.*sin(14.*Angle);};
    // It comes out from under the planting along the glass, and sinks into the ground on its
    // other three sides.
    Sheet(Mesh,6,38,[&](double U,double W)
    {
        const double Angle=FMath::DegreesToRadians(FMath::Lerp(14.,93.,W)+(2.*W-1.)*1.3*sin(9.*U));
        const double Near=(Apothem+46.)/cos(Angle-Eighth*FMath::RoundToDouble(Angle/Eighth));
        const double Hem=FMath::Min(1.,pow(U,14.)+pow(FMath::Abs(2.*W-1.),60.)),Heel=pow(1.-U,14.);
        const double Far=FMath::Lerp(Near,Shore(Angle),U*U*(3.-2.*U));
        return Sown(Eye+Point(cos(Angle),sin(Angle))*Far,1.2-2.6*Hem-(Angle>.5*Eighth?.7:2.6)*Heel);
    },[&](double U,double W)
    {
        const double Patch=.5+.3*sin(7.*W+5.*U)+.2*sin(23.*W-9.*U);
        return Shade(Blend(Grit,Dust,.5*Patch+.4*pow(FMath::Abs(2.*U-1.),3.)),.95+.09*Patch);
    });

    const FPetalBed Beds[]={{Set(25.,915.),Set(25.4,1496.),92.,-10.},{Set(38.6,882.),Set(39.,1516.),88.,12.},
        {Set(60.4,905.),Set(60.,1490.),90.,-14.},{Set(73.2,1078.),Set(72.,1548.),80.,12.}};
    // So far outside the hem of a bed, square to it.
    auto Outside=[](const FPetalBed& Plot,double U,double S,double Off)
    {
        const Point Run=(Plot.At(FMath::Min(1.,U+.01),S)-Plot.At(FMath::Max(0.,U-.01),S)).GetSafeNormal();
        return Plot.At(U,S)+Point(-Run.Y,Run.X)*(S*Off);
    };
    // Soil is heaped along the middle of a bed and ends under its tiles.
    auto Heap=[](double T,double S)
    {
        return 2.2+6.2*FMath::Min(1.,6.*FMath::Min(T,1.-T))*(1.-S*S*S*S);
    };
    auto Seat=[&](const FPetalBed& Plot,double T,double S){return Sown(Plot.At(T,S),Heap(T,S)-1.);};
    const Glaze Marks[]={Rose,Violet,Celadon,Champagne};
    for(int N=0;N<4;++N)
    {
        const FPetalBed& Plot=Beds[N];
        const Point Run=Plot.Tip-Plot.Root;
        for(int S:{-1,1})
        {
            // Marks lie closest together at both points, where the outline turns.
            TArray<V> Hem;
            for(int K=0;K<=40;++K)Hem.Add(V(Plot.At(.0015+.997*(.5-.5*cos(UE_DOUBLE_PI*K/40.)),S),0.));
            Ripples(Id,Paced(Hem,25.),S,10.5,11*N+S+30);
            // Two furrows of the rake follow the bed for as long as it lies in the gravel. They
            // rise out of that and sink back into it.
            const double End=FMath::Min(.9,(1290.-(Plot.Root-Eye).Size())/Run.Size());
            for(int J=0;J<2;++J)Weave(Mesh,18,2,S<0,[&](int Row,int Col)
            {
                const double T=Row/18.,U=FMath::Lerp(.03,End,T),Crest=FMath::Min(1.,5.*FMath::Min(T,1.-T));
                const Point Foot=Plot.At(U,S),Spot=Outside(Plot,U,S,20.+18.*J+5.2*(Col-1.)+1.2*sin(9.*U+N));
                return FKnot{Sown(Spot,Col==1?.7+1.7*Crest:.7),V::UpVector+V((Spot-Foot).GetSafeNormal(),0.)*(.55*(Col-1.)),
                    Col==1?Shade(Grit,1.12):Shade(Dust,.88)};
            });
        }
        const bool Drilled=N>1;
        Sheet(Mesh,18,8,[&](double U,double W)
        {
            const double T=.5-.5*cos(UE_DOUBLE_PI*U),S=2.*W-1.;
            return Sown(Plot.At(T,S),Heap(T,S)+(Drilled?.8*cos(4.*Round*W)*FMath::Min(1.,6.*FMath::Min(T,1.-T)):0.));
        },[&](double U,double W)
        {
            const double Damp=.5+.3*sin(11.*U+N)+.2*sin(9.*W-5.*U+2.*N);
            return Shade(Soil,.74+.24*Damp+(Drilled?.12*cos(4.*Round*W):0.));
        },ShutFoot|ShutTip);
        // A post where the two rows of tiles set out, a bud where they meet again, and a glazed
        // tag on a gilt pin.
        Spun(Id,Sown(Plot.Root,0.),Q::Identity,{{3.6,-2.,Shade(Jade,.6)},{3.6,8.8,Jade},{4.7,10.2,Worn(Jade,.5)},{3.4,12.4,Jade},{0.,13.2,Shade(Jade,1.1)}},10);
        Lotus(Id,Sown(Plot.Tip,-1.),7.6,16.,Rose,Blush);
        const V Look=V(-Run.GetSafeNormal(),0.).RotateAngleAxis(18.*(N%2?1.:-1.),V::UpVector);
        const V Peg=Sown(Plot.Root,0.)+Look*(20.+3.*N),Head=Peg+V(0.,0.,16.5);
        Stem(Id,{Peg-V(0.,0.,3.),Head},.7,.55,Shade(Gilt,.76),Gilt,5);
        for(int S:{-1,1})Roundel(Id,Head+Look*(S*.7),Look*S,5.,2.3,Marks[N],Pearl,12);
    }

    // The first bed is in flower. Its colour runs from deep rose at the house to pearl at the tip.
    static constexpr double Stations[][2]={{.15,0.},{.26,-.46},{.28,.42},{.39,-.62},{.41,.04},{.4,.64},{.52,-.66},{.54,-.04},
        {.53,.62},{.65,-.58},{.67,.08},{.66,.62},{.77,-.4},{.79,.42},{.89,0.}};
    for(int K=0;K<UE_ARRAY_COUNT(Stations);++K)
    {
        const double T=Stations[K][0],S=Stations[K][1];
        Orchis(Id,Seat(Beds[0],T,S),Toss(K,201,.86,1.),100+K,Blend(Blend(Tendril,Petal,2.4*T-.2),Pearl,1.8*T-.8));
        // The second is in bud. Every spray there is tied to a cane.
        if(K%4==3)continue;
        const V Foot=Seat(Beds[1],T,-S);
        Orchis(Id,Foot,Toss(K,202,.6,.76),140+K,K%3?Petal:Tendril);
        const double Angle=Round*Toss(K,203);
        const V Peg=Foot+V(3.4*cos(Angle),3.4*sin(Angle),0.),Head=Peg+V(Toss(K,204,-2.,2.),Toss(K,205,-2.,2.),Toss(K,206,32.,40.));
        Stem(Id,{Peg,Head},.62,.5,Shade(Bamboo,.7),Bamboo,4,ShutTip);
        Spun(Id,FMath::Lerp(Peg,Head,.6),Q::Identity,{{.6,-.9,Shade(Tendril,.7)},{1.5,0.,Tendril},{.6,.9,Shade(Tendril,1.1)}},6);
    }

    // In the third, seedlings stand along the drills. Glass bells keep the weakest warm, and the
    // leaves inside colour the glass. Canes are bent over the far end for a cloth at night.
    static constexpr double Bells[][2]={{.33,-.5},{.46,.5},{.61,-.5}};
    for(int K=0;K<39;++K)
    {
        const double T=.17+.056*(K/3)+Toss(K,210,-.012,.012),S=.5*(K%3-1)+Toss(K,211,-.05,.05);
        bool Taken=Toss(K,212)<.14;
        for(const auto& Bell:Bells)Taken=Taken || (FMath::Abs(T-Bell[0])<.035 && FMath::Abs(S-Bell[1])<.3);
        if(!Taken)Orchis(Id,Seat(Beds[2],T,S),Toss(K,213,.02,.34),180+K,Pearl);
    }
    for(const auto& Bell:Bells)
    {
        const V Foot=Seat(Beds[2],Bell[0],Bell[1])+V(0.,0.,.4);
        Spun(Id,Foot,Q::Identity,{{12.4,-.6,Shade(Aqua,.6)},{13.2,.9,Shade(Aqua,.95)},{12.2,2.2,Blend(Aqua,Frond,.6)},{11.6,8.6,Blend(Aqua,Sprout,.42)},
            {9.8,14.2,Aqua},{6.2,18.2,Shade(Aqua,1.1)},{2.2,20.,Shade(Aqua,.9)},{1.3,21.,Shade(Aqua,.74)},{2.5,23.2,Aqua},
            {1.9,25.,Shade(Aqua,1.12)},{0.,25.6,Shade(Aqua,1.16)}},16);
    }
    TArray<V> Ridge;
    for(int K=0;K<3;++K)
    {
        TArray<V> Hoop;
        for(int J=0;J<=8;++J)
            Hoop.Add(Seat(Beds[2],.7+.075*K,-.86*cos(UE_DOUBLE_PI*J/8.))+V(0.,0.,(25.-2.5*K)*pow(FMath::Max(0.,sin(UE_DOUBLE_PI*J/8.)),.7)));
        Ridge.Add(Hoop[4]+V(0.,0.,1.1));
        Stem(Id,Hoop,.75,.75,Shade(Bamboo,.72),Bamboo,5);
    }
    Stem(Id,Ridge,.7,.6,Shade(Bamboo,.9),Bamboo,5,ShutFoot|ShutTip);

    // The fourth is being planted drill by drill. The first is done, a line is stretched along
    // the second and the trowel stands where the work stopped.
    for(int K=0;K<18;++K)
    {
        const bool Done=K<12;
        const double T=.16+.058*(Done?K:K-12)+Toss(K,220,-.01,.01);
        Orchis(Id,Seat(Beds[3],T,(Done?-.5:0.)+Toss(K,221,-.04,.04)),Toss(K,222,.12,.4),230+K,Pearl);
    }
    TArray<V> Cord;
    for(double T:{.5,.94})
    {
        const V Peg=Seat(Beds[3],T,.03);
        Spun(Id,Peg,Q::Identity,{{.8,-3.,Shade(Larch,.7)},{1.,8.,Larch},{1.7,9.2,Tendril},{1.4,11.2,Shade(Tendril,1.1)},{0.,11.8,Shade(Tendril,1.16)}},7);
        Cord.Add(Peg+V(0.,0.,7.));
    }
    Cord.Insert((Cord[0]+Cord[1])*.5-V(0.,0.,1.2),1);
    Stem(Id,Cord,.34,.34,Cream,4);
    const V Slant=V(-.3,.24,.92).GetSafeNormal(),Dig=Seat(Beds[3],.55,-.12);
    const V Flank=(Slant^V::ForwardVector).GetSafeNormal(),Hollow=Slant^Flank;
    Spun(Id,Dig+Slant*9.,Q::FindBetweenNormals(V::UpVector,Slant),{{.8,-4.,Shade(Gilt,.8)},{.9,1.,Gilt},{1.6,1.4,Gilt},{1.6,3.,Shade(Gilt,1.1)},
        {1.3,3.2,Plum},{1.8,8.,Shade(Plum,1.3)},{1.4,12.4,Plum},{0.,13.6,Shade(Plum,1.4)}},8);
    Weave(Mesh,3,2,false,[&](int Row,int Col)
    {
        static constexpr double Along[]={7.,4.6,0.,-4.},Wide[]={.8,2.9,3.1,1.2};
        const double S=Col-1.;
        return FKnot{Dig+Slant*Along[Row]+Flank*(S*Wide[Row])+Hollow*(.7*S*S),Flank^Slant,Shade(Gilt,Col==1?.86:1.08)};
    });

    // What is needed for that lies along its outer side: a tray of seedlings, a rush mat bound in
    // silk to kneel on, and three pots with the next ones.
    const FSide Tray(Sown(Outside(Beds[3],.12,1.,40.),0.),1.08);
    for(int S:{-1,1})
    {
        Trim(Id,Tray,{-24.,24.},Flip(S,13.,15.),{-.5,7.4},Cedar);
        Trim(Id,Tray,Flip(S,22.,24.),{-13.,13.},{-.5,6.6},Umber);
    }
    Trim(Id,Tray,{-22.,22.},{-13.,13.},{-.5,5.4},Soil);
    for(int K=0;K<10;++K)
        Orchis(Id,Tray.At(-17.+8.5*(K%5)+Toss(K,230,-1.,1.),K<5?-5.8:5.8,5.),Toss(K,231,.0,.14),260+K,Pearl);
    const FSide Mat(Sown(Outside(Beds[3],.34,1.,40.),0.),1.24);
    Weave(Mesh,3,14,true,[&](int Row,int Col)
    {
        const double X=Col==0?-30.4:Col==14?30.4:-30.+60.*(Col-1.)/12.,Y=Row==0?-16.:Row==1?-15.4:Row==2?15.4:16.;
        const bool Low=Row==0 || Row==3 || Col==0 || Col==14;
        const Glaze Rush=Col<2 || Col>12?Tendril:Shade(Glaze(Bamboo.Color,.94f),Col%2?.8:1.);
        return FKnot{Mat.At(X,Y,Low?.2:2.9),V::UpVector+Mat.Along()*(Row==0?-1.:Row==3?1.:0.)+Mat.Out()*(Col==0?-1.:Col==14?1.:.24*(Col%2?1.:-1.)),Rush};
    });
    const double Waiting[][2]={{.5,30.},{.548,46.},{.47,53.}};
    for(int K=0;K<3;++K)
    {
        const V Foot=Sown(Outside(Beds[3],Waiting[K][0],1.,Waiting[K][1]),.7);
        const double Size=1.-.08*K;
        Crock(Id,Foot,7.6*Size,11.4*Size,14.*Size,K==0?Rose:K==1?Celadon:Lagoon);
        Orchis(Id,Foot+V(0.,0.,12.*Size),.3+.1*K,280+K,Pearl);
    }

    // The rill, and the bowl it fills. That is let into the gravel, so that a can is filled by
    // dipping it.
    const Point Dip=Set(49.8,1212.),Can(936.,881.);
    Rill(Id,{V(Set(45.,840.5),9.),V(Set(45.8,905.),8.2),V(Set(47.8,985.),7.3),V(Set(49.8,1070.),6.4),V(Set(50.,1172.),5.7)},
        V(Set(49.95,1186.),2.9),3);
    Spun(Id,Sown(Dip,0.),Q::Identity,{{51.,-2.5,Shade(Lagoon,.6)},{49.4,2.2,Lagoon},{46.6,4.8,Worn(Lagoon,.4)},{43.6,5.2,Worn(Celadon,.5)},
        {41.4,4.2,Celadon},{40.,1.,Shade(Celadon,.5)}},28);
    Weave(Mesh,3,24,true,[&](int Row,int Col)
    {
        static constexpr double Reach[]={40.9,30.,15.,0.};
        const double Angle=Col*Round/24.;
        const V Spoke(cos(Angle),sin(Angle),0.);
        // It is still. The sky lies in it a little askew towards the inlet.
        return FKnot{Sown(Dip,2.7)+Spoke*Reach[Row],V::UpVector+Spoke*(Row==1?.035*sin(3.*Angle+1.):Row==2?-.03*cos(2.*Angle):0.),
            Row==0?Blend(Shallows,Jade,.45):Row==1?Shallows:Row==2?Blend(Shallows,Pool,.6):Pool};
    },ShutTip);
    Eddies(Id,Sown(Set(49.95,1186.),2.7),5.6,6.2,2);
    // Two flowers have drifted to the side where neither the inlet nor the dipper troubles them.
    Blossom(Id,Sown(Dip+Point(17.,-10.),3.),V::UpVector,12.,Pearl,.8);
    Blossom(Id,Sown(Dip+Point(26.,9.5),3.),V::UpVector,8.,Petal,2.1);
    const V Handle(cos(1.05),sin(1.05),0.);
    Dipper(Id,Sown(Dip,1.2)+Handle*24.,Handle,6.4);
    static constexpr double Rocks[][2]={{.14,11.},{.6,8.5},{1.54,12.},{2.02,8.},{2.52,10.5},{3.06,13.}};
    for(int K=0;K<UE_ARRAY_COUNT(Rocks);++K)
    {
        const double Angle=Rocks[K][0],Size=Rocks[K][1];
        Hummock(Id,Dip+Point(cos(Angle),sin(Angle))*(50.+.62*Size),V(Size,.72*Size,.66*Size),Angle+Quarter+Toss(K,240,-.2,.2),300+K,
            K%3==2?Moss:Shade(Flag,.64),K%3==2?Lichen:K%2?Flag:Quoin,9);
    }
    Flagstone(Id,Sown(Can,2.2),23.,0.,.7,Quoin,Flag);
    WateringCan(Id,Sown(Can,2.2),V((Dip-Can).GetSafeNormal(),0.));
    // The other jar feeds the pond. Its rill ends on the curb.
    Rill(Id,{V(694.3,-594.3,9.),V(652.,-606.,8.6),V(598.,-628.,8.2),V(548.,-664.,7.9),V(532.,-682.,7.8)},V(520.,-696.,2.4),8);

    // Clay pots wait beside the stand. They stand in one another, so all but the lowest show
    // only a rolled rim.
    auto Nest=[&](Point Place,double Wide,int Count,double Tilt)
    {
        const Q Pose(V(.8,.6,0.),Tilt);
        const V Foot=Sown(Place,-.4),Up=Pose.GetAxisZ()*Wide;
        Spun(Id,Foot,Pose,{{.6*Wide,0.,Shade(Terracotta,.6)},{.64*Wide,.1*Wide,Shade(Terracotta,.84)},{.92*Wide,1.06*Wide,Terracotta}},14);
        for(int K=0;K<Count;++K)
        {
            const Glaze Clay=Shade(Blend(Terracotta,Biscuit,.35*(K%3)),K%2?.92:1.04);
            Spun(Id,Foot+Up*(1.02+.46*K),Pose,{{.88*Wide,-.06*Wide,Shade(Clay,.6)},{1.02*Wide,0.,Shade(Clay,.86)},{1.04*Wide,.32*Wide,Clay},
                {.98*Wide,.39*Wide,Shade(Clay,1.16)},{.86*Wide,.36*Wide,Shade(Clay,.7)}},14);
        }
        Spun(Id,Foot+Up*(.56+.46*Count),Pose,{{.87*Wide,.36*Wide,Shade(Terracotta,.6)},{.72*Wide,-.3*Wide,Shade(Terracotta,.3)},
            {0.,-.32*Wide,Shade(Terracotta,.22)}},14);
    };
    Nest(Point(64.,916.),11.5,4,.03);
    Nest(Point(33.,944.),9.,3,-.05);
    Nest(Point(44.,900.),7.6,2,.02);

    // Three flags lead over from the footpath, inside the clipped beds.
    static constexpr double Flags[][3]={{838.,182.,30.},{858.,262.,27.},{846.,344.,31.}};
    for(int K=0;K<UE_ARRAY_COUNT(Flags);++K)
        Flagstone(Id,Sown(Point(Flags[K][0],Flags[K][1]),2.1),Flags[K][2],0.,1.7*K+.4,K%2?Flag:Quoin,Flag);
    // Stones have rolled together along the hem of the gravel. Between them plants come in from
    // the lawn.
    static constexpr double Strays[][2]={{16.4,9.},{18.,13.},{31.8,12.},{33.3,8.},{45.2,10.},{46.9,14.},{48.9,8.},{54.8,9.},
        {66.2,13.},{67.8,9.},{79.6,10.},{85.4,14.},{87.5,8.}};
    for(int K=0;K<UE_ARRAY_COUNT(Strays);++K)
    {
        const double Bearing=Strays[K][0],Angle=FMath::DegreesToRadians(Bearing),Size=Strays[K][1];
        Hummock(Id,Set(Bearing,Shore(Angle)-14.+Toss(K,250,-12.,12.)),V(Size,.74*Size,.6*Size),Angle+Quarter+Toss(K,251,-.5,.5),320+K,
            K%3==1?Moss:Shade(Flag,.64),K%3==1?Lichen:Quoin,9);
    }
    struct FGuest{const TCHAR* Species;double Bearing,Far,Scale;};
    static constexpr FGuest Guests[]={{TEXT("Cyclamen"),15.4,1398.,.84},{TEXT("Fern"),32.4,1412.,.8},{TEXT("Cyclamen"),45.8,1424.,.72},{TEXT("Willowherb"),53.2,1436.,.8},
        {TEXT("Cyclamen"),55.8,1398.,.9},{TEXT("Fern"),67.,1440.,.92},{TEXT("Cyclamen"),82.4,1392.,.8},{TEXT("Fern"),88.4,1330.,.7}};
    for(int K=0;K<UE_ARRAY_COUNT(Guests);++K)
        Kit.Site.Canopy.Add(Guests[K].Species,Kit.At(Sown(Set(Guests[K].Bearing,Guests[K].Far),-3.)),2.4*K,Guests[K].Scale);

    // Petals from the wood have blown in and lie together in the lee of the beds.
    static constexpr double Drifts[][3]={{30.6,1326.,8.},{44.4,1118.,7.},{55.4,1034.,6.},{66.4,1218.,8.},{18.4,1236.,5.}};
    int Fallen=0;
    for(const auto& Drift:Drifts)for(int K=0;K<int(Drift[2]);++K,++Fallen)
    {
        const double Angle=Round*Toss(Fallen,260),Far=52.*Toss(Fallen,261),Size=Toss(Fallen,262,3.2,4.8),Turn=Round*Toss(Fallen,263);
        const V Heel=Sown(Set(Drift[0],Drift[1])+Point(cos(Angle),sin(Angle))*Far,1.7);
        const Glaze Coat=Shade(Fallen%3?Petal:Pearl,Toss(Fallen,264,.9,1.08));
        const int First=Mesh.P.Num();
        Pin(Mesh,FKnot{Heel,V::UpVector,Shade(Blend(Coat,Tendril,.5),.9)});
        for(int J=0;J<5;++J)
        {
            // A petal with a notch in its tip, curled up a little at the rim.
            static constexpr double Reach[]={.74,1.02,.88,1.02,.74};
            const double Way=Turn+.36*(J-2);
            Pin(Mesh,FKnot{Heel+V(cos(Way),sin(Way),0.)*(Size*Reach[J])+V(0.,0.,J==2?.2:.7),V::UpVector-V(cos(Way),sin(Way),0.)*.25,Coat});
        }
        for(int J=0;J<4;++J)Mesh.Tri(First,First+J+2,First+J+1);
    }
}

// The bath begins outside its door. A boulder has been hollowed out to wash hands in, bamboo
// brings the water to it, and there is a stone to leave clogs on.
void FGardener::Washing()
{
    if(!Ornate)return;
    const int Id=Forecourt;
    auto& Mesh=Kit.Art(Id);
    const Point Bowl(-952.,508.),Post(-1004.,528.);
    Weave(Mesh,6,18,true,[&](int Row,int Col)
    {
        // From the ground over the shoulder and down into the hollow, which is truly round.
        static constexpr double Reach[]={31.,34.,32.5,27.6,21.,18.8,17.6},Rise[]={-3.,9.,20.,28.,29.6,28.2,23.},Give[]={1.,1.,1.,.7,.15,0.,0.};
        static constexpr double Lean[]={1.,1.,.86,.5,-.1,-.8,-1.},Sky[]={-.1,.1,.5,1.,1.,.6,.2},Light[]={.66,.84,.98,1.1,1.14,.8,.5};
        const double Angle=Col*Round/18.,Lump=.09*sin(2.*Angle+1.1)+.06*sin(3.*Angle-.4)+.03*sin(7.*Angle);
        // Moss has taken the side that the spout keeps wet.
        const double Green=Row<4?FMath::Clamp(.15+.8*sin(Angle-1.2)+.25*sin(5.*Angle),0.,1.)*(Row==3?.45:.8):0.;
        const V Spoke(cos(Angle),sin(Angle),0.);
        return FKnot{Sown(Bowl,Rise[Row]*(Row==2 || Row==3?1.+.05*sin(3.*Angle):1.))+Spoke*(Reach[Row]*(1.+Give[Row]*Lump)),
            Spoke*Lean[Row]+V(0.,0.,Sky[Row]),Shade(Blend(Blend(Flag,Quoin,Row/4.),Moss,Green),Light[Row])};
    });
    const V Surface=Sown(Bowl,26.2);
    Weave(Mesh,2,18,true,[&](int Row,int Col)
    {
        const double Angle=Col*Round/18.;
        const V Spoke(cos(Angle),sin(Angle),0.);
        return FKnot{Surface+Spoke*(Row==0?18.7:Row==1?9.5:0.),V::UpVector+Spoke*(Row==1?.04*sin(2.*Angle):0.),
            Row==0?Shallows:Row==1?Blend(Shallows,Pool,.6):Pool};
    },ShutTip);
    const V Way((Bowl-Post).GetSafeNormal(),0.),Neck=Sown(Post,41.),End=Neck+Way*37.-V(0.,0.,3.2);
    Culm(Id,Sown(Post,-8.),Sown(Post,50.),3.4,3,Bamboo);
    Culm(Id,Neck,End,2.5,2,Shade(Bamboo,1.06));
    Spun(Id,Neck,Q::Identity,{{3.5,-3.8,Shade(Plum,.7)},{4.3,-2.8,Plum},{4.3,2.8,Plum},{3.5,3.8,Shade(Plum,1.3)}},10);
    const V Landing=V(End.X,End.Y,Surface.Z)+Way*3.8;
    Stem(Id,Drawn({End-V(0.,0.,.8),(End+Landing)*.5+Way*.9+V(0.,0.,1.4),Landing},3),1.1,.7,Brook,Blend(Brook,Foam,.6),6);
    Eddies(Id,Landing,3.4,3.6,2);
    // The dipper lies right across, with its handle to the path.
    const V Across=V(.9,.43,0.).GetSafeNormal();
    Dipper(Id,Sown(Bowl,29.4)-Across*24.,Across,1.6);

    Flagstone(Id,Sown(Point(-893.,503.),2.4),29.,0.,1.2,Quoin,Flag);
    static constexpr double Pebbles[][3]={{.62,46.,7.},{1.05,43.,9.5},{1.5,45.,6.5},{2.,42.,8.},{-.72,45.,8.5},{-1.15,43.,6.},{-1.6,45.,10.},{-2.1,44.,7.}};
    for(int K=0;K<UE_ARRAY_COUNT(Pebbles);++K)
    {
        const double Angle=Pebbles[K][0],Size=Pebbles[K][2];
        Hummock(Id,Bowl+Point(cos(Angle),sin(Angle))*Pebbles[K][1],V(Size,.76*Size,.6*Size),Angle+Quarter+Toss(K,280,-.4,.4),400+K,
            Shade(Flag,.62),K%3?Quoin:Flag,8);
    }
    // Cushions of moss fill the bends of the stepping stones.
    static constexpr double Cushions[][3]={{-880.,420.,20.},{-716.,430.,30.},{-886.,640.,28.},{-720.,640.,23.},{-870.,772.,18.},{-560.,392.,26.},{-664.,560.,21.}};
    for(int K=0;K<UE_ARRAY_COUNT(Cushions);++K)
    {
        const double Size=Cushions[K][2];
        Hummock(Id,Point(Cushions[K][0],Cushions[K][1]),V(Size,.74*Size,3.+.14*Size),Round*Toss(K,290),420+K,Shade(Moss,.8),Blend(Moss,Lichen,.5+.4*(K%2)));
    }
    Kit.Site.Canopy.Add("Fern",Kit.At(Sown(Point(-990.,476.),-3.)),1.9,.62);
    Kit.Site.Canopy.Add("Fern",Kit.At(Sown(Point(-934.,572.),-3.)),4.3,.54);

    const V Ledge=Sown(Point(-924.,308.),0.);
    Flagstone(Id,Ledge,25.,8.,.5,Quoin,Flag);
    for(int S:{-1,1})Clog(Id,Ledge+V(1.6*S,6.4*S,8.));
}

// What grows along the walls, beside the footpath and at the edge of the pond.
void FGardener::Verges()
{
    if(!Ornate)return;
    const int Id=Forecourt;
    // The three glass walls that have no door, and the bath on both sides of its own.
    Border(Facet(1),{-196.,196.},false,5);
    Border(Facet(2),{-196.,196.},false,9);
    Border(Facet(7),{-196.,196.},false,14);
    const FSide Yard(V(-790.,260.,0.),Quarter);
    Border(Yard,{150.,284.},true,21);
    Border(Yard,{-236.,-122.},true,26);

    // Thyme has crept up to the flags, one colour to a mat.
    static constexpr double Mats[][3]={{1196.,178.,22.},{1266.,194.,28.},{1398.,176.,20.},{1474.,202.,30.},{1604.,172.,24.},
        {1188.,-184.,24.},{1316.,-172.,20.},{1384.,-200.,29.},{1532.,-178.,25.}};
    for(int K=0;K<UE_ARRAY_COUNT(Mats);++K)
    {
        const int Seed=440+K;
        const Point Middle(Mats[K][0],Mats[K][1]);
        const double Size=Mats[K][2],Turn=Toss(K,300,-.5,.5);
        Hummock(Id,Middle,V(Size,.7*Size,4.4),Turn,Seed,Shade(Moss,.86),Blend(Moss,Lichen,.6));
        const Glaze& Bloom=K%3==0?Violet:K%3==1?Pearl:Blush;
        for(int J=0;J<7;++J)
        {
            // They thin out from the middle and sit on the slope of the mat. Lump is the
            // outline that Hummock gave it, so none of them hangs over a hollow in that.
            const double Angle=Round*Toss(K,301)+2.4*J,Share=.14+.66*FMath::Sqrt(J/7.);
            const double Lump=1.+.13*sin(2.*Angle+Seed)+.08*sin(3.*Angle-1.7*Seed);
            const double X=Size*Share*Lump*cos(Angle),Y=.7*Size*Share*Lump*sin(Angle);
            const double Rise=Share<.52?1.-.19*Share:.9-1.3*(Share-.52);
            const Point Spot=Middle+Point(X*cos(Turn)-Y*sin(Turn),X*sin(Turn)+Y*cos(Turn));
            Floret(Id,Sown(Spot,4.4*Rise+.6),V(.24*cos(Angle+Turn),.24*sin(Angle+Turn),.97).GetSafeNormal(),
                Toss(10*K+J,302,2.6,4.),Bloom,Round*Toss(10*K+J,303));
        }
    }

    // Boulders lean on the curb of the pond where it bends, with irises between them.
    static constexpr double Boulders[][3]={{448.,-1288.,18.},{476.,-1264.,11.},{276.,-1376.,16.},{62.,-1426.,21.},{31.,-1412.,12.},
        {-196.,-1402.,17.},{-226.,-1388.,10.},{612.,-742.,15.}};
    for(int K=0;K<UE_ARRAY_COUNT(Boulders);++K)
    {
        const double Size=Boulders[K][2];
        const bool Green=K%3==1;
        Hummock(Id,Point(Boulders[K][0],Boulders[K][1]),V(Size,.78*Size,.72*Size),Round*Toss(K,310),460+K,Green?Shade(Moss,.8):Shade(Flag,.6),
            Green?Lichen:K%2?Flag:Quoin,11);
    }
    static constexpr double Fans[][3]={{410.,-1324.,43.},{122.,-1414.,38.},{-256.,-1384.,41.},{-390.,-1306.,45.},{606.,-1166.,42.},{582.,-1184.,34.}};
    for(int K=0;K<UE_ARRAY_COUNT(Fans);++K)
        Iris(Id,Sown(Point(Fans[K][0],Fans[K][1]),-1.),Fans[K][2],480+K,K!=1 && K!=5);
}

// Five rooms, five sockets. The first five walks run in the same order. The
// other three prove the back stair, the terrace door and the pond lane.
void FGardener::Routes()
{
    Kit.Chest(V(120.,-515.,0.),Quarter,INDEX_NONE,TEXT("Glasshouse"));
    Kit.Chest(V(-790.,-985.,0.),Quarter,INDEX_NONE,TEXT("Bath house"));
    Kit.Chest(V(-420.,-180.,Storey),0.,Lofts[1],TEXT("Glasshouse"));
    Kit.Chest(V(-1000.,-840.,Storey),0.,RoomFloors[0],TEXT("Bath house"));
    Kit.Chest(V(470.,300.,Loft),-Quarter,Balconies[0],TEXT("Glasshouse"));

    // Planting hall, by the main door.
    Kit.Walk({V(1200.,0.,0.),V(620.,0.,0.),V(420.,-200.,0.),V(120.,-380.,0.)});
    // Bath, by the garden door.
    Kit.Walk({V(-800.,900.,0.),V(-800.,260.,0.),V(-800.,60.,0.),V(-785.,-300.,0.),V(-785.,-600.,0.),V(-790.,-850.,0.)});
    // Mezzanine, through the arbor and up the first flight.
    Kit.Walk({V(-784.,884.,0.),V(-324.,424.,0.),V(-253.6,353.6,0.),V(-253.6,110.,0.),V(60.,110.,0.),V(420.,150.,0.),
              V(430.,315.,0.),V(330.,315.,0.),V(-146.,315.,Storey),V(-237.,315.,Storey),V(-237.,-60.,Storey),
              V(-285.,-180.,Storey)});
    // Viewing room, over the bridge.
    Kit.Walk({V(1000.,-930.,0.),V(600.,-930.,0.),V(412.,-930.,Arc(412.)),V(224.,-930.,Arc(224.)),V(36.,-930.,Arc(36.)),
              V(-152.,-930.,Arc(-152.)),V(-340.,-930.,Storey),V(-560.,-930.,Storey),V(-700.,-880.,Storey),
              V(-865.,-840.,Storey)});
    // Gallery, by the main door and both inner flights.
    Kit.Walk({V(1200.,40.,0.),V(620.,40.,0.),V(430.,180.,0.),V(430.,315.,0.),V(330.,315.,0.),V(-146.,315.,Storey),
              V(-237.,315.,Storey),V(-237.,-315.,Storey),V(-146.,-315.,Storey),V(330.,-315.,Loft),V(440.,-315.,Loft),
              V(470.,-150.,Loft),V(470.,160.,Loft)});
    // Viewing room again, by the bath, its open stair and the terrace.
    Kit.Walk({V(-800.,900.,0.),V(-800.,200.,0.),V(-785.,-100.,0.),V(-785.,-580.,0.),V(-978.,-580.,0.),V(-978.,-420.,0.),
              V(-978.,70.,Storey),V(-978.,165.,Storey),V(-790.,165.,Storey),V(-700.,-300.,Storey),V(-700.,-500.,Storey),
              V(-760.,-640.,Storey),V(-865.,-840.,Storey)});
    // Mezzanine again, across the terrace and in by the upper door.
    Kit.Walk({V(-800.,900.,0.),V(-800.,200.,0.),V(-785.,-100.,0.),V(-785.,-580.,0.),V(-978.,-580.,0.),V(-978.,-420.,0.),
              V(-978.,70.,Storey),V(-978.,165.,Storey),V(-790.,165.,Storey),V(-600.,0.,Storey),V(-500.,0.,Storey),
              V(-330.,0.,Storey),V(-285.,-180.,Storey)});
    // Bath again, under the bridge and in from the pond.
    Kit.Walk({V(-20.,-1480.,0.),V(-20.,-760.,0.),V(-200.,-720.,0.),V(-330.,-640.,0.),V(-500.,-620.,0.),V(-640.,-660.,0.),
              V(-790.,-850.,0.)});
}
}

void Orchid(FNightLandscape& Site,FVector Origin,double Yaw)
{
    OrchidArt::FGardener House(Site,Origin,Yaw);
    House.Paths();
    House.RaiseRibs();
    House.GroundStorey();
    House.Mezzanine();
    House.UpperStorey();
    House.Gallery();
    House.Petals();
    House.Crown();
    House.Hall();
    House.BathWalls();
    House.BathFloors();
    House.BathRails();
    House.ViewingRoom();
    House.Roof();
    House.BathHouse();
    House.Bridge();
    House.Pond();
    House.Garden();
    House.Nursery();
    House.Washing();
    House.Verges();
    House.Routes();
}
}
