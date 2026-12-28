#include "NightPearlKeep.h"
#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"
#include "Templates/Function.h"

// Plan, in local centimetres. The gate and forecourt are at +X, the sea is
// behind. The keep fills X -900..40 and Y -540..540. A bridge at the first
// floor joins it to the moon turret on the -Y side.
//
//   ground  hall, painted screen, stair bay       doors front and back
//   360     map room                              stair, or bridge door
//   720     lantern terrace under the great roof  stair
//
// Two signs repeat on every storey. Coral cloth and a climbing carp lead up.
// Blue cloth and a swell lead out, by the sea door, the bridge or the leap.
//
// Panels, collision, supports, sockets and walks never depend on whether
// this process can draw. Only trim is skipped on a headless server.
namespace ShoalArt
{
namespace PearlArt
{
using Reef::C;
using Reef::V;
using Reef::Dye;
using Reef::FPaint;
using EPart=ENightPart;

constexpr double Upper=360.,Summit=720.;
constexpr double Quarter=UE_DOUBLE_HALF_PI,About=UE_DOUBLE_PI;

// Glaze pools towards the eaves, from deep lagoon to pale seafoam.
const C LagoonGlaze=Dye(0x17788c,0.f),FoamGlaze=Dye(0x7ad9c9,0.f);
const C RoseGlaze=Dye(0xb93a44,0.f),PeachGlaze=Dye(0xff8f68,0.f);
const FPaint Pearl(0xf5efe2,.87),Shell(0xfff2d6,.32,.1,.3),Moon(0xfff0cd,.24,.08,1.55);
const FPaint Ebony(0x37284a,.7),Cedar(0x81504a,.78),Honeyed(0xc48b58,.74),Umber(0x9a6547,.78);
const FPaint Coral(0xec5b47,.5),Gilt(0xffbd4c,.35,.44,.17),Amber(0xffb34f,.33,.1,.6);
const FPaint Ember(0xff6b3c,.42,0,1.05),Candle(0xffc566,.4,0,1.45);
const FPaint Mortar(0x4c6072,.88),Tile(0x5f949b,.66),Grout(0xc6dbd3,.8),Foam(0x55b9ae,.5,.05);
const FPaint Ashlar[]={FPaint(0x8299a5,.85),FPaint(0x73899a,.86),FPaint(0x96abb0,.85)};
const FPaint Tatami(0xa9b680,.88),Hem(0x2c5b69,.7),Flag(0xb4c2ba,.86),FlagDeep(0x93a6a6,.87);
// Wear and lamplight. Most of these are only ever one end of a blend.
const FPaint Rubbed(0xe8c08a,.46),Dusk(0x94603f,.82),Trodden(0xdde5da,.6),Damp(0x86999b,.87);
const FPaint Faded(0xe99a80,.84),Brine(0x1c6d84,.76),Salted(0x74b5b3,.88);
const FPaint Scuffed(0x56303a,.84),Limed(0xe6c59a,.88),Smoked(0xcfb9a6,.9);
const FPaint Lustre(0xf0973a,.36,.46,.14),Madder(0xa63440,.55),Lamplit(0xffb56a,.8,0,.42);

/** A wall seen from outside. X is out, Y runs along it and Z is up. */
struct FFacade
{
    V Foot;
    FQuat Q;
    FFacade(V At,double Turn):Foot(At),Q(V::UpVector,Turn){}
    V operator()(double Out,double Along,double Up) const {return Foot+Q.RotateVector(V(Out,Along,Up));}
};

/** One roof slope. Near and Far are half lengths at the head and the lip,
 *  so ribs open like a scallop and neighbouring slopes share their hip. */
struct FEave
{
    V Head;
    double Turn,Near,Far,Run,Drop,Lift,Sweep;
    double Fall(double U) const {return Drop*U*(1.+Sweep*(1.-U));}
    V At(double Along,double U,double Raise=0.) const
    {
        const double Edge=FMath::Min(1.,FMath::Abs(Along)/FMath::Max(1.,FMath::Lerp(Near,Far,U)));
        const double Tip=Lift*U*U*FMath::Pow(Edge,5.);
        return Head+FQuat(V::UpVector,Turn).RotateVector(V(Run*U,Along,Raise+Tip-Fall(U)));
    }
};

/** A painted carp seen from above, tail first. Ahead and Normal are unit vectors.
 *  On a stair it gives two strips to each riser, and Tread steps it to the next. */
struct FCarp
{
    V Tail,Ahead,Normal;
    double Long,Wide,Sway;
    int Strips=10;
    V Tread=V::ZeroVector;
};

/** A flight laid by FNightBuild::Stairs, cut into the same steps. X runs up it from the foot. */
struct FClimb
{
    FFacade F;
    double Run,Rise;
    int Steps;
    FClimb(V Foot,double Turn,double Length,double Height)
        :F(Foot,Turn),Run(Length),Rise(Height),Steps(FMath::Max(2,FMath::CeilToInt(Height/17.))){}
    FQuat Tilt() const {return F.Q*FQuat(V::RightVector,-FMath::Atan2(Rise,Run));}
    /** Raise is square to the slope. */
    V operator()(double Along,double Side,double Raise) const
    {
        return F(Along,Side,Along*Rise/Run)+Tilt().GetAxisZ()*Raise;
    }
    FCarp Carp(int From,int Risers,double Side,double Wide,double Sway) const
    {
        const double Going=Run/Steps,Lift=Rise/Steps;
        const V Ahead=F.Q.GetAxisX();
        return {F(From*Going-.9,Side,From*Lift+.3),V::UpVector,-Ahead,Risers*Lift,Wide,Sway,2*Risers,Ahead*Going};
    }
};

enum class ETrim : uint8 { Tiles, Lip, Rafters };

/** One ring of something turned: its place along the axis, its distance from it and its paint. */
struct FRing
{
    double Along,Radius;
    FPaint Paint;
};

// Lighter or darker by Gain. The glow lies in the alpha and stays.
static FPaint Toned(FPaint Paint,double Gain)
{
    const float Glow=Paint.Color.A;
    Paint.Color*=float(Gain);
    Paint.Color.A=Glow;
    return Paint;
}

// Joins all rows of corners since First into one skin that is lit as a curve.
// Seen from the side that shows, columns run to the right when the rows run up.
// A closed skin goes on from the end of a row to its start. A row may draw
// together into a point, and a row laid twice changes the paint but not the light.
static void Knit(Reef::FReefMesh& Mesh,int First,int Cols,bool Closed)
{
    auto& P=Mesh.P;
    auto& N=Mesh.N;
    const int Rows=(P.Num()-First)/Cols,Spans=Closed?Cols:Cols-1;
    for(int K=First;K<N.Num();++K)N[K]=V::ZeroVector;
    auto Sew=[&](int A,int D,int E)
    {
        const V Area=(P[E]-P[A])^(P[D]-P[A]);
        if(Area.SizeSquared()<1.e-4)return;
        N[A]+=Area;
        N[D]+=Area;
        N[E]+=Area;
        Mesh.Tri(A,D,E);
    };
    for(int J=1;J<Rows;++J)for(int K=0;K<Spans;++K)
    {
        const int Left=First+(J-1)*Cols+K,Right=First+(J-1)*Cols+(K+1)%Cols;
        Sew(Left,Right+Cols,Left+Cols);
        Sew(Left,Right,Right+Cols);
    }
    for(int J=1;J<Rows;++J)for(int K=0;K<Cols;++K)
    {
        const int Here=First+J*Cols+K,Below=Here-Cols;
        if(!P[Here].Equals(P[Below],.001))continue;
        N[Here]+=N[Below];
        N[Below]=N[Here];
    }
    for(const int Row:{First,First+(Rows-1)*Cols})
    {
        if(!P[Row].Equals(P[Row+1],.001))continue;
        V Sum=V::ZeroVector;
        for(int K=0;K<Cols;++K)Sum+=N[Row+K];
        for(int K=0;K<Cols;++K)N[Row+K]=Sum;
    }
    for(int K=First;K<N.Num();++K)N[K]=N[K].GetSafeNormal(UE_SMALL_NUMBER,V::UpVector);
}
// Square to one link of a line that bends in a plane. Side is square to that plane.
static V Upright(TConstArrayView<V> Line,int Link,const V& Side)
{
    const int K=FMath::Clamp(Link,0,Line.Num()-2);
    return (Line[K+1]-Line[K]).GetSafeNormal()^Side;
}
// The same where two links meet, and long enough to keep the breadth of both.
static V Splice(TConstArrayView<V> Line,int Knot,const V& Side)
{
    const V In=Upright(Line,Knot-1,Side),Next=Upright(Line,Knot,Side);
    return (In+Next)/(1.+(In|Next));
}

struct FMason
{
    FNightBuild B;
    const bool Ornate;
    FRandomStream Kiln;

    // Panels that carry something built by a later storey.
    int GroundFL=0,GroundFR=0,GroundLB=0,GroundLF=0,GroundRB=0,GroundRF=0,GroundBL=0,GroundBR=0;
    int UpperFL=0,UpperFR=0,UpperL=0,UpperRB=0,UpperRF=0,UpperBL=0,UpperBR=0;
    int Mural=0,Pillars[2]={};
    int Floors[5]={},Decks[4]={},Bays[3]={};
    int TurretRight=0,TurretFloor=0,Landing=0;

    FMason(FNightLandscape& Site,V Origin,double Yaw)
        :B(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Kiln(61087){}

    void Patch(int Id,V P0,V P1,V P2,V P3,const FPaint& Paint);
    void Wedge(int Id,V P0,V P1,V P2,const FPaint& Paint);
    void Spar(int Id,V From,V To,double Wide,double Tall,const FPaint& Paint);
    void Disc(int Id,V Center,V Normal,double Radius,const FPaint& Paint,int Sides=12);
    void Boss(int Id,V Center,V Normal,double Radius,double Proud,const FPaint& Paint,int Sides);
    void Ring(int Id,V Center,V Normal,double Radius,double Gauge,const FPaint& Paint,int Steps=24);
    void Turned(int Id,V Foot,V Axis,std::initializer_list<FRing> Rings,int Sides);
    void Hewn(int Id,V Foot,const FQuat& Q,std::initializer_list<FRing> Rings,int Sides);
    void Dowel(int Id,V From,V To,FVector2D Radius,const FPaint& Paint,int Sides,bool Tipped=false);
    void Drape(int Id,int Rows,int Cols,V Toward,TFunctionRef<V(int,int)> Where,TFunctionRef<FPaint(int)> Dyed);
    void Petal(int Id,V Root,V Tip,V Edge,FVector2D Half,double Full,const FPaint& Paint);
    void Bent(int Id,TConstArrayView<V> Line,V Side,double Wide,double Tall,const FPaint& Paint);
    void Ridge(int Id,TConstArrayView<V> Line,double Radius,const FPaint& Paint,int Sides,bool Capped=false);
    void Cover(int Id,const V (&Head)[4],const V (&Lap)[4],const FPaint& Paint);
    void Swell(int Id,V Center,V Along,double Radius,V Rise=V::UpVector,int Steps=12);
    void Knob(int Id,V End,V Out,double Radius);
    void Arm(int Id,V Root,V Out,double Long,FVector2D Radius,FVector2D Low,double Head);
    void Lamp(int Id,V Hook,double Cord,double Radius);
    void Banner(int Id,V Foot,double Turn,double Tall,const FPaint& Cloth);

    void Wash(int Id,V P0,V P1,V P2,V P3,const FPaint& Ink0,const FPaint& Ink1,const FPaint& Ink2,const FPaint& Ink3);
    void Fade(int Id,V P0,V P1,V P2,V P3,const FPaint& From,const FPaint& To);
    void Halo(int Id,V Center,double Radius,const FPaint& Ceiling);
    void Runner(int Id,std::initializer_list<V> Way,double Half,const FPaint& Weft,const FPaint& Trod,bool Edged=true);
    void Koi(int Id,const FCarp& Fish,const FPaint& Skin,const FPaint& Mark);
    void Roundel(int Id,V Foot,V Out,double Radius,bool Climbs);
    void Falls(int Id,const FClimb& S,double Half,const FPaint& Board,const FPaint& Bright,const FPaint& Dim);

    void Shingle(int Id,const FEave& E,FVector2D Wall,FVector2D Lip,int Lanes,int Courses,
                 const C& Deep,const C& Pale,ETrim Trim,double Soffit=.3);
    void Bear(int Id,const FEave& E,double From,double To,double U0=0.,double U1=1.);
    void Hip(int Id,const FEave& E,int Side,double U0,double Wide);

    void Window(int Id,const FFacade& F,double Along,double Up);
    void Bay(int Id,const FFacade& F,double Wide,bool Plinth,int Lights);
    void Header(int Id,const FFacade& F,double Wide,double Low,double High);
    void Rail(int Id,V Foot,double Turn,double Wide,double Tall);
    void Slab(int Id,V Low,V High,const FPaint& Paint,int Joists);

    void Paving();
    void Ground();
    void Screen();
    void Porch();
    void MapRoom();
    void Circulation(int Rising,int Climb,int SideDoor,int Guard);
    void Terrace();
    void Skirts();
    void Dormer(int Id,double Y);
    void GreatRoof();
    void Crest(int Id);
    void Leaper(int Id,double Side);
    void Turret();
    void Bridge();
    void Gate();
    void Curtain();
    void Toro(int Id,V Foot);
    void Pond(int Id,V Heart);
    void Keg(int Id,V Foot,const FPaint& Badge);
    void Bower(int Id,V Stem);
    void Court();
    void Pine(V Foot,double Turn,double Size);
    void Garden();
    void Routes();
};

void FMason::Patch(int Id,V P0,V P1,V P2,V P3,const FPaint& Paint)
{
    B.Art(Id).Quad(B.At(P0),B.At(P1),B.At(P2),B.At(P3),Paint);
}
// The enamel material is single-sided, so a thin leaf carries both faces.
void FMason::Wedge(int Id,V P0,V P1,V P2,const FPaint& Paint)
{
    auto& Mesh=B.Art(Id);
    const V A=B.At(P0),D=B.At(P1),E=B.At(P2);
    const V Normal=((D-A)^(E-A)).GetSafeNormal();
    for(int S:{1,-1})
    {
        const int K=Mesh.P.Num();
        for(const V& Corner:{A,D,E})Mesh.Vertex(Corner,Normal*S,Paint);
        Mesh.Tri(K,S>0?K+2:K+1,S>0?K+1:K+2);
    }
}
void FMason::Spar(int Id,V From,V To,double Wide,double Tall,const FPaint& Paint)
{
    const V Along=To-From;
    B.Box(Id,(From+To)*.5,V(Along.Size()*.5,Wide,Tall),Paint,
          FRotationMatrix::MakeFromXZ(Along,V::UpVector).ToQuat());
}
void FMason::Disc(int Id,V Center,V Normal,double Radius,const FPaint& Paint,int Sides)
{
    B.Art(Id).Lathe(B.At(Center),0,0,Radius,0,Paint,Sides,0,UE_DOUBLE_TWO_PI,
                    B.Turn(FQuat::FindBetweenNormals(V::UpVector,Normal)));
}
// The same, polished into a shallow dome. Its rim is lit as if it rolled away and
// its middle stands Proud of it, so it reads as a pearl for the price of a disc.
void FMason::Boss(int Id,V Center,V Normal,double Radius,double Proud,const FPaint& Paint,int Sides)
{
    auto& Mesh=B.Art(Id);
    const int First=Mesh.P.Num();
    const V Hub=B.At(Center),Axis=B.Heading.RotateVector(Normal);
    Mesh.Lathe(Hub,0,Proud,Radius,0,Paint,Sides,0,UE_DOUBLE_TWO_PI,
               B.Turn(FQuat::FindBetweenNormals(V::UpVector,Normal)));
    // A lathe lays its vertices in pairs, here the rim and then the middle.
    for(int K=First;K<Mesh.P.Num();K+=2)
    {
        Mesh.N[K]=(Axis+(Mesh.P[K]-Hub)/Radius).GetSafeNormal();
        Mesh.N[K+1]=Axis;
    }
}
void FMason::Ring(int Id,V Center,V Normal,double Radius,double Gauge,const FPaint& Paint,int Steps)
{
    B.Art(Id).Hoop(B.At(Center),Radius,Gauge,Paint,Steps,5,
                   B.Turn(FQuat::FindBetweenNormals(V::UpVector,Normal)));
}
// Turned in one piece, with light that runs on from ring to ring. The rings go up
// the outside, over the rim and down within it.
void FMason::Turned(int Id,V Foot,V Axis,std::initializer_list<FRing> Rings,int Sides)
{
    auto& Mesh=B.Art(Id);
    const int First=Mesh.P.Num();
    const V Base=B.At(Foot);
    const FQuat Q=B.Turn(FQuat::FindBetweenNormals(V::UpVector,Axis));
    for(const FRing& Each:Rings)for(int K=0;K<Sides;++K)
    {
        const double A=-K*UE_DOUBLE_TWO_PI/Sides;
        Mesh.Vertex(Base+Q.RotateVector(V(cos(A)*Each.Radius,sin(A)*Each.Radius,Each.Along)),V::UpVector,Each.Paint);
    }
    Knit(Mesh,First,Sides,true);
}
// Cut and not turned. Every side stays a flat face with a light of its own, so the mason
// gives it the grain of its stone. Rings go up as they do for Turned, and each of them
// paints the faces above it. A last ring without a radius closes the piece in a point.
void FMason::Hewn(int Id,V Foot,const FQuat& Q,std::initializer_list<FRing> Rings,int Sides)
{
    auto& Mesh=B.Art(Id);
    const FRing* Each=Rings.begin();
    auto Corner=[&](int J,int K)
    {
        const double A=K*UE_DOUBLE_TWO_PI/Sides;
        return B.At(Foot+Q.RotateVector(V(cos(A)*Each[J].Radius,sin(A)*Each[J].Radius,Each[J].Along)));
    };
    for(int J=0;J+1<int(Rings.size());++J)for(int K=0;K<Sides;++K)
    {
        const V P0=Corner(J,K),P1=Corner(J,K+1),P2=Corner(J+1,K+1);
        if(Each[J+1].Radius>0.)
        {
            Mesh.Quad(P0,P1,P2,Corner(J+1,K),Each[J].Paint);
            continue;
        }
        const int First=Mesh.P.Num();
        const V Out=((P1-P0)^(P2-P0)).GetSafeNormal();
        for(const V& At:{P0,P1,P2})Mesh.Vertex(At,Out,Each[J].Paint);
        Mesh.Tri(First,First+2,First+1);
    }
}
// A round bar that may taper. Both ends are left open for the timber or iron they run
// into, unless the far one shows. Then it is Tipped, with a blunt point.
void FMason::Dowel(int Id,V From,V To,FVector2D Radius,const FPaint& Paint,int Sides,bool Tipped)
{
    const V Along=To-From;
    const double Long=Along.Size();
    const FQuat Q=B.Turn(FQuat::FindBetweenNormals(V::UpVector,Along/Long));
    auto& Mesh=B.Art(Id);
    Mesh.Lathe(B.At(From),0,Long,Radius.X,Radius.Y,Paint,Sides,0,UE_DOUBLE_TWO_PI,Q);
    if(Tipped)Mesh.Lathe(B.At(To),0,.6*Radius.Y,Radius.Y,0,Paint,Sides,0,UE_DOUBLE_TWO_PI,Q);
}
// An open skin of Rows by Cols cells over any form, lit as one curve. It shows the
// side that looks along Toward, so a cloth is laid once for each of its faces.
void FMason::Drape(int Id,int Rows,int Cols,V Toward,TFunctionRef<V(int,int)> Where,TFunctionRef<FPaint(int)> Dyed)
{
    auto& Mesh=B.Art(Id);
    const int First=Mesh.P.Num(),Start=Mesh.I.Num();
    for(int J=0;J<=Rows;++J)for(int K=0;K<=Cols;++K)Mesh.Vertex(B.At(Where(J,K)),V::UpVector,Dyed(J));
    Knit(Mesh,First,Cols+1,false);
    V Sum=V::ZeroVector;
    for(int K=First;K<Mesh.N.Num();++K)Sum+=Mesh.N[K];
    if((Sum|B.Heading.RotateVector(Toward))>=0.)return;
    for(int K=First;K<Mesh.N.Num();++K)Mesh.N[K]=-Mesh.N[K];
    for(int K=Start;K+2<Mesh.I.Num();K+=3)Swap(Mesh.I[K+1],Mesh.I[K+2]);
}
// A cast leaf. Half is half its breadth at the root and at the fullest point, which
// lies Full of the way to the tip. Both faces rise to a spine and meet again in the
// outline, so the leaf still has a body when it is seen edge on.
void FMason::Petal(int Id,V Root,V Tip,V Edge,FVector2D Half,double Full,const FPaint& Paint)
{
    const V Way=(Tip-Root).GetSafeNormal();
    const V Across=(Edge-Way*(Edge|Way)).GetSafeNormal(),Face=Way^Across;
    const double Cuts[]={0.,.5*Full,Full,Full+.72*(1.-Full),1.};
    for(int S:{-1,1})Drape(Id,4,2,Face*S,[&](int J,int K)
    {
        const double T=Cuts[J],Past=FMath::Max(0.,T-Full)/(1.-Full);
        const double Wide=T<Full?FMath::Lerp(Half.X,Half.Y,T/Full):Half.Y*FMath::Sqrt(FMath::Max(0.,1.-Past*Past));
        return FMath::Lerp(Root,Tip,T)+Across*((K-1)*Wide)+Face*(K==1?S*.22*Wide:0.);
    },[&](int){return Paint;});
}
// A board cut to a line that bends in one plane, with Side square to that plane. The
// joints are mitred and the long edges stay crisp. Only the light on the two narrow
// faces follows the bend, and a corner of more than 25 degrees still breaks it.
void FMason::Bent(int Id,TConstArrayView<V> Line,V Side,double Wide,double Tall,const FPaint& Paint)
{
    auto& Mesh=B.Art(Id);
    const int Links=Line.Num()-1;
    constexpr int Flank[]={1,1,-1,-1,1},Over[]={-1,1,1,-1,-1};
    auto Corner=[&](int Knot,int Edge)
    {
        return B.At(Line[Knot]+Side*(Flank[Edge]*Wide)+Splice(Line,Knot,Side)*(Over[Edge]*Tall));
    };
    for(int K=0;K<Links;++K)
    {
        const V Rise=Upright(Line,K,Side);
        for(int J=0;J<4;++J)
        {
            const int First=Mesh.P.Num();
            for(int Edge:{J,J+1})for(int Knot:{K,K+1})
            {
                const V Bend=Splice(Line,Knot,Side).GetSafeNormal();
                const V Out=J%2?((Bend|Rise)>.976?Bend:Rise)*(2-J):Side*(1-J);
                Mesh.Vertex(Corner(Knot,Edge),B.Heading.RotateVector(Out),Paint);
            }
            Mesh.Tri(First,First+3,First+2);
            Mesh.Tri(First,First+1,First+3);
        }
    }
    Mesh.Quad(Corner(0,3),Corner(0,2),Corner(0,1),Corner(0,0),Paint);
    Mesh.Quad(Corner(Links,0),Corner(Links,1),Corner(Links,2),Corner(Links,3),Paint);
}
// A roll of ridge tiles along a line in one upright plane. Its lengths are mitred, and
// the two sides that lie on the roof are left out. The mason knows a turned piece by
// pairs of corners that are lit alike to within 2.5 degrees, so the light gives way to
// each bend by a little less than half.
void FMason::Ridge(int Id,TConstArrayView<V> Line,double Radius,const FPaint& Paint,int Sides,bool Capped)
{
    auto& Mesh=B.Art(Id);
    const int Links=Line.Num()-1;
    const V Flank=(V::UpVector^(Line[Links]-Line[0])).GetSafeNormal();
    auto Cap=[&](int Knot,int Link,double Hub,double Rim)
    {
        const FQuat Q=B.Turn(FRotationMatrix::MakeFromXY(Flank,Upright(Line,Link,Flank)).ToQuat());
        Mesh.Lathe(B.At(Line[Knot]),0,0,Hub,Rim,Paint,Sides,-Quarter,UE_DOUBLE_TWO_PI-Quarter,Q);
    };
    if(Capped)Cap(0,0,0,Radius);
    for(int K=0;K<Links;++K)
    {
        const int First=Mesh.P.Num();
        const V Rise=Upright(Line,K,Flank);
        for(int J=1;J<Sides;++J)
        {
            const double A=J*UE_DOUBLE_TWO_PI/Sides-Quarter;
            const V Level=Flank*cos(A);
            for(int Knot:{K,K+1})
            {
                const V Cut=Splice(Line,Knot,Flank);
                Mesh.Vertex(B.At(Line[Knot]+(Level+Cut*sin(A))*Radius),
                            B.Heading.RotateVector(Level+FMath::Lerp(Rise,Cut,.45)*sin(A)).GetSafeNormal(),Paint);
            }
            if(J==1)continue;
            const int Low=First+2*J-4;
            Mesh.Tri(Low,Low+3,Low+2);
            Mesh.Tri(Low,Low+1,Low+3);
        }
    }
    if(Capped)Cap(Links,Links-1,Radius,0);
}
// One length of a cover rib, from its left foot over the top to the right. The three
// faces stay where they are, but each takes the light of its share of a round tile. It
// leans by 17 degrees at most. Beyond 21 the mason would no longer fire the sides.
void FMason::Cover(int Id,const V (&Head)[4],const V (&Lap)[4],const FPaint& Paint)
{
    auto& Mesh=B.Art(Id);
    for(int K=0;K<3;++K)
    {
        const int First=Mesh.P.Num();
        Mesh.Quad(B.At(Head[K]),B.At(Lap[K]),B.At(Lap[K+1]),B.At(Head[K+1]),Paint);
        const V Face=Mesh.N[First],Across=Face^(Mesh.P[First+1]-Mesh.P[First]).GetSafeNormal();
        for(int J=0;J<4;++J)Mesh.N[First+J]=(Face+Across*(J<2?-.3:.3)).GetSafeNormal();
    }
}

// One scale of the wave pattern. A half round facing Along x Rise.
void FMason::Swell(int Id,V Center,V Along,double Radius,V Rise,int Steps)
{
    const FQuat Q=B.Turn(FRotationMatrix::MakeFromXY(Along,Rise).ToQuat());
    const FPaint Bands[]={Foam,Pearl,FPaint(0x1d7f95,.5),Pearl};
    constexpr double Size[]={1.,.8,.58,.34,0.};
    for(int K=0;K<4;++K)
        B.Art(Id).Lathe(B.At(Center),0,0,Radius*Size[K],Radius*Size[K+1],Bands[K],Steps,0,UE_DOUBLE_PI,Q);
}

// The gilt end of a bar of that radius. Its neck sits inside, so the bar can stay open.
void FMason::Knob(int Id,V End,V Out,double Radius)
{
    const double R=Radius;
    Turned(Id,End,Out,{{-.7*R,.95*R,Gilt},{-.4*R,1.5*R,Gilt},{.6*R,1.75*R,Gilt},{1.5*R,1.2*R,Gilt},{2.*R,0,Gilt}},10);
}

// An arm that holds a lantern clear of a post or a wall. The gilt eye for its cord sits
// three centimetres from the end. A bowed brace starts at Low, measured out and up from
// Root, leaves the upright along its face and runs into the arm at Head.
void FMason::Arm(int Id,V Root,V Out,double Long,FVector2D Radius,FVector2D Low,double Head)
{
    const V End=Root+Out*Long;
    const double Slim=Radius.Y;
    Dowel(Id,Root,End,Radius,Ebony,10);
    Turned(Id,End-Out*3.,Out,{{-1.6,Slim+.1,Gilt},{-.9,Slim+1.1,Gilt},{.9,Slim+1.1,Gilt},{1.6,Slim+.1,Gilt}},10);
    Knob(Id,End,Out,Slim);
    // Five links keep every joint under the 25 degrees at which a bent board breaks its light.
    constexpr int Links=5;
    V Line[Links+1];
    for(int K=0;K<=Links;++K)
    {
        const double A=K*Quarter/Links;
        Line[K]=Root+Out*FMath::Lerp(Head,Low.X,cos(A))+V(0,0,FMath::Lerp(Low.Y,-1.6,sin(A)));
    }
    Bent(Id,Line,Out^V::UpVector,1.7,1.5,Ebony);
}

// Paper lanterns hang by a cord from timber on the same panel. The hook sits
// a centimetre inside that timber, so no cord ever starts in mid-air.
void FMason::Lamp(int Id,V Hook,double Cord,double Radius)
{
    if(!Ornate)return;
    const V Heart=Hook-V(0,0,Cord+1.2*Radius);
    B.Kindle(Id,B.At(Heart),Radius);
    const V Up=V::UpVector;
    const double R=Radius;
    // The four small ones under the great eave are never seen from close by.
    const bool Near=R>16.;
    const int Sides=!Near?10:R<20.?14:16,Folds=!Near?4:R<20.?6:7;
    // The paper is folded over hoops, which lie a little closer together towards the ends.
    auto Hoop=[&](int K)
    {
        const double T=2.*K/Folds-1.;
        return T*(1.12-.12*T*T);
    };
    // The flame burns in the middle, so the paper reddens towards both ends. Over the whole
    // lantern that gives off about as much light as three plain bands of the two paints.
    auto Paper=[&](double T,double Puff,float Lit)
    {
        const double Far=FMath::Abs(T);
        const C Dyed=FMath::Lerp(Candle.Color,Ember.Color,float(FMath::SmoothStep(.26,.8,Far)));
        return FRing{T*R,(.915-.315*Far*Far*Far+Puff)*R,FPaint(Dyed*Lit,.41f)};
    };
    // Every fold puffs out and lets most light through halfway between its two hoops.
    for(int K=0;K<Folds;++K)
    {
        const double Low=Hoop(K),High=Hoop(K+1);
        Turned(Id,Heart,Up,{Paper(Low,0.,.9f),Paper(.5*(Low+High),.045,1.1f),Paper(High,0.,.9f)},Sides);
    }
    // Lacquered caps close over the ends of the paper. The lower one is a ring, and the
    // floor inside it catches some of the light.
    const FPaint Lacquer(Ebony.Color,.42f);
    Turned(Id,Heart,Up,{{.975*R,.57*R,Lacquer},{.985*R,.67*R,Lacquer},{1.09*R,.68*R,Lacquer},
        {1.2*R,.5*R,Lacquer},{1.2*R,0,Lacquer}},Sides);
    Turned(Id,Heart,Up,{{-1.1*R,0,Lamplit},{-1.1*R,.46*R,Lamplit},{-1.1*R,.46*R,Lacquer},{-1.2*R,.53*R,Lacquer},
        {-1.11*R,.68*R,Lacquer},{-.985*R,.67*R,Lacquer},{-.975*R,.57*R,Lacquer}},Sides);
    // A gilt neck, the cord, and the ferrule that meets the timber.
    const double Top=Cord+1.2*R;
    Turned(Id,Heart,Up,{{1.18*R,3.2,Gilt},{1.2*R+.8,2.8,Gilt},{1.2*R+1.6,1.1,Gilt},{1.2*R+1.6,1.1,Ebony},
        {Top-2.2,1.1,Ebony},{Top-1.7,2.3,Ebony},{Top-.7,2.5,Ebony}},6);
    // A bead and an ivory tassel. Coral and blue are kept for the cloth that shows the way.
    if(Near)Turned(Id,Heart,Up,{{-1.94*R,0,Smoked},{-1.94*R,.13*R,Pearl},{-1.64*R,.105*R,Pearl},{-1.42*R,.06*R,Smoked},
        {-1.42*R,.06*R,Gilt},{-1.35*R,.095*R,Gilt},{-1.27*R,.03*R,Gilt},{-1.08*R,.03*R,Gilt}},8);
}

// A tall festival banner, caught mid-swell. The pearl is the only device.
void FMason::Banner(int Id,V Foot,double Turn,double Tall,const FPaint& Cloth)
{
    if(!Ornate)return;
    const FFacade F(Foot,Turn);
    const V Up=V::UpVector,Along=F.Q.GetAxisY();
    const double Yard=Tall-14.,Drop=Tall*.62;
    // Both paints share one sheen, because they are one cloth.
    const FPaint Linen(Pearl.Color,.6f),Silk(Cloth.Color,.6f);
    // A shoe on the coping and a turned finial hide both ends of the pole.
    Dowel(Id,Foot,Foot+Up*Tall,{4.4,3.8},Ebony,12);
    Turned(Id,Foot,Up,{{1,9.2,Gilt},{3.4,9.6,Gilt},{6,7.4,Gilt},{10,5.4,Gilt},{15,4.5,Gilt}},12);
    Turned(Id,Foot+Up*Tall,Up,{{-5,3.8,Gilt},{-3.4,6.4,Gilt},{-.6,4.6,Gilt},{2,6.6,Gilt},{6,8,Gilt},
        {10.4,6.8,Gilt},{13.6,3.4,Gilt},{18,0,Gilt}},12);
    // Two turns of rope lash the yard to it.
    Dowel(Id,F(0,-2,Yard),F(0,77,Yard),{2.4,2.2},Ebony,10);
    Knob(Id,F(0,77,Yard),Along,2.2);
    Turned(Id,F(0,0,Yard),Up,{{-4.6,3.7,Pearl},{-2.5,6.2,Pearl},{0,5,Smoked},{2.5,6.2,Pearl},{4.6,3.7,Pearl}},10);

    // Loops hold the cloth to the yard and to the pole, and it sags a little between them.
    // One long ripple grows towards the corner that hangs free.
    constexpr double Inner=4.4,Wide=68.6;
    auto Swing=[](double U,double Side)
    {
        return 10.*FMath::Sqrt(Side)*U*(2.-U)*sin(5.4*U+1.5*Side+.3)+2.*FMath::Square(1.-U)*sin(3.*UE_DOUBLE_PI*Side);
    };
    auto Lie=[&](double U,double Side)
    {
        const double Sag=1.5*FMath::Pow(1.-U,4.)*FMath::Abs(sin(3.*UE_DOUBLE_PI*Side));
        const double Bow=1.3*FMath::Pow(1.-Side,4.)*FMath::Abs(cos(6.*UE_DOUBLE_PI*U));
        return F(Swing(U,Side),Inner+Bow+Wide*Side,Yard-2.6-Sag-Drop*U+5.*Side*Side*U*U*U);
    };
    for(int K=1;K<4;++K)
        Turned(Id,F(0,Inner+Wide*K/3.,Yard),Along,{{-2.3,2.7,Linen},{0,3.2,Linen},{2.3,2.7,Linen}},8);
    for(int K=0;K<6;++K)
        Turned(Id,F(0,0,Yard-2.6-Drop*(K+.5)/6.),Up,{{-2.3,4.4,Linen},{0,5,Linen},{2.3,4.4,Linen}},10);

    auto& Mesh=B.Art(Id);
    constexpr int Rows=14,Cols=6,Around=20;
    // Twelve folds of one cloth. The two rows where the dye changes are laid twice.
    auto Place=[](int J){return (J>11?J-2:J>2?J-1:J)/12.;};
    for(int S:{-1,1})
    {
        const V Out=F.Q.GetAxisX()*S;
        const int First=Mesh.P.Num();
        Drape(Id,Rows,Cols,Out,[&](int J,int K){return Lie(Place(J),double(K)/Cols);},
              [&](int J){return J>2 && J<12?Silk:Linen;});
        // What swells towards the eye catches the light, and the hollows are deeper in colour.
        for(int K=First;K<Mesh.P.Num();++K)
        {
            const int Cell=K-First;
            Mesh.Colors[K]*=float(.95+.012*S*Swing(Place(Cell/(Cols+1)),double(Cell%(Cols+1))/Cols));
        }
        // The pearl is sewn on. It follows the folds with its edge turned under, and it is lit
        // as a dome, like a boss. The columns run to the right for whoever looks at this side.
        const int Rim=Mesh.P.Num();
        const V Hub=B.At(Lie(.3,.5));
        for(const auto& Cut:{FVector2D(21.6,-.5),FVector2D(20.4,.9),FVector2D(12.,1.4),FVector2D(0.,1.7)})
            for(int K=0;K<Around;++K)
            {
                const double A=K*UE_DOUBLE_TWO_PI/Around;
                const V At=Lie(.3-Cut.X*sin(A)/Drop,.5-S*Cut.X*cos(A)/Wide)+Out*Cut.Y;
                Mesh.Vertex(B.At(At),V::UpVector,Shell);
            }
        Knit(Mesh,Rim,Around,true);
        for(int K=Rim;K<Mesh.P.Num();++K)Mesh.N[K]=(Mesh.N[K]+(Mesh.P[K]-Hub)/21.).GetSafeNormal();
    }
}

// Four corners, four paints. The card blends between them, so wear and
// lamplight need neither a texture nor another material.
void FMason::Wash(int Id,V P0,V P1,V P2,V P3,const FPaint& Ink0,const FPaint& Ink1,const FPaint& Ink2,const FPaint& Ink3)
{
    auto& Mesh=B.Art(Id);
    int K=Mesh.P.Num();
    Mesh.Quad(B.At(P0),B.At(P1),B.At(P2),B.At(P3),Ink0);
    for(const FPaint* Ink:{&Ink1,&Ink2,&Ink3})
    {
        ++K;
        Mesh.Colors[K]=Ink->Color;
        Mesh.UV[K]=FVector2D(Ink->Rough,Ink->Metal);
    }
}
// From lies along P0 and P1, To along P2 and P3.
void FMason::Fade(int Id,V P0,V P1,V P2,V P3,const FPaint& From,const FPaint& To)
{
    Wash(Id,P0,P1,P2,P3,From,From,To,To);
}

// The pool of light a lamp throws on the boards above it.
void FMason::Halo(int Id,V Center,double Radius,const FPaint& Ceiling)
{
    if(!Ornate)return;
    auto& Mesh=B.Art(Id);
    const int Start=Mesh.P.Num();
    Disc(Id,Center,-V::UpVector,Radius,Ceiling,14);
    // A disc lays its vertices in pairs, the rim and then the middle.
    for(int K=Start+1;K<Mesh.P.Num();K+=2)Mesh.Colors[K]=Lamplit.Color;
}

// Cloth laid flat from point to point and mitred at each turn. Feet have
// faded it down the middle. A gilt line runs inside each edge.
void FMason::Runner(int Id,std::initializer_list<V> Way,double Half,const FPaint& Weft,const FPaint& Trod,bool Edged)
{
    if(!Ornate)return;
    const V* Point=Way.begin();
    const int Legs=int(Way.size())-1;
    auto Square=[&](int K)
    {
        const V D=(Point[K+1]-Point[K]).GetSafeNormal();
        return V(-D.Y,D.X,0);
    };
    auto Mitre=[&](int K)
    {
        const V In=Square(FMath::Max(K-1,0)),Next=Square(FMath::Min(K,Legs-1));
        return (In+Next)/(1.+(In|Next));
    };
    for(int K=0;K<Legs;++K)
    {
        const V Aft=Mitre(K),Fore=Mitre(K+1);
        auto On=[&](int End,double Side,double Raise=0.)
        {
            return Point[K+End]+(End?Fore:Aft)*Side+V(0,0,Raise);
        };
        Fade(Id,On(0,-Half),On(1,-Half),On(1,0),On(0,0),Weft,Trod);
        Fade(Id,On(0,0),On(1,0),On(1,Half),On(0,Half),Trod,Weft);
        if(!Edged)continue;
        for(int S:{-1,1})
        {
            const double Line=S*(Half-11.);
            Patch(Id,On(0,Line-3,.4),On(1,Line-3,.4),On(1,Line+3,.4),On(0,Line+3,.4),Gilt);
        }
    }
}

// The ridge carp again, as flat paint. Its outline is tabled from tail to
// nose in shares of its width.
void FMason::Koi(int Id,const FCarp& Fish,const FPaint& Skin,const FPaint& Mark)
{
    if(!Ornate)return;
    constexpr double Girth[]={.46,.28,.085,.18,.34,.455,.5,.49,.42,.28,.08};
    constexpr double Fin[]={0.,0.,0.,0.,0.,.36,.24,.08,0.,0.,0.};
    auto Read=[](const double (&Table)[11],double T)
    {
        const int K=FMath::Clamp(int(T*10.),0,9);
        return FMath::Lerp(Table[K],Table[K+1],T*10.-K);
    };
    const V Right=Fish.Normal^Fish.Ahead;
    auto On=[&](int Riser,double T,double Side,double Raise)
    {
        const double Bend=Fish.Sway*sin(5.2*T+.6);
        return Fish.Tail+Fish.Tread*Riser+Fish.Ahead*(T*Fish.Long)+Right*(Bend+Side*Fish.Wide)+Fish.Normal*Raise;
    };
    // Aft and Fore each hold the left and right edge at that end.
    auto Card=[&](int Riser,double T0,double T1,FVector2D Aft,FVector2D Fore,double Raise,const FPaint& Paint)
    {
        Patch(Id,On(Riser,T0,Aft.X,Raise),On(Riser,T1,Fore.X,Raise),On(Riser,T1,Fore.Y,Raise),On(Riser,T0,Aft.Y,Raise),Paint);
    };
    for(int K=0;K<Fish.Strips;++K)
    {
        const double T0=double(K)/Fish.Strips,T1=(K+1.)/Fish.Strips,Mid=.5*(T0+T1);
        const double G0=Read(Girth,T0),G1=Read(Girth,T1),R0=Read(Fin,T0),R1=Read(Fin,T1);
        const FPaint& Dyed=Mid<.2 || (Mid>.44 && Mid<.64)?Mark:Skin;
        // The tail is two lobes until they meet.
        const double Fork0=FMath::Max(0.,.2-2.*T0),Fork1=FMath::Max(0.,.2-2.*T1);
        if(Fork0>0.)
        {
            Card(K/2,T0,T1,{-G0,-Fork0},{-G1,-Fork1},.25,Dyed);
            Card(K/2,T0,T1,{Fork0,G0},{Fork1,G1},.25,Dyed);
        }
        else Card(K/2,T0,T1,{-G0,G0},{-G1,G1},.25,Dyed);
        if(R0+R1<=0.)continue;
        Card(K/2,T0,T1,{-G0-R0,-.8*G0},{-G1-R1,-.8*G1},0,Mark);
        Card(K/2,T0,T1,{.8*G0,G0+R0},{.8*G1,G1+R1},0,Mark);
    }
    constexpr double Eye=.85,Dot=.05;
    const double Set=.5*Read(Girth,Eye),Reach=Dot*Fish.Wide/Fish.Long;
    for(int S:{-1,1})
    {
        const FVector2D Edges(S*Set-Dot,S*Set+Dot);
        Card(int(Eye*Fish.Strips)/2,Eye-Reach,Eye+Reach,Edges,Edges,.5,Ebony);
    }
}

// A turned boss that names a way. Foot is on the timber that carries it.
void FMason::Roundel(int Id,V Foot,V Out,double Radius,bool Climbs)
{
    if(!Ornate)return;
    constexpr double Depth=4.;
    const V Face=Foot+Out*Depth;
    const double Size=Radius/30.;
    B.Art(Id).Lathe(B.At(Face),-Depth,0,Radius,Radius,Ebony,16,0,UE_DOUBLE_TWO_PI,
                    B.Turn(FQuat::FindBetweenNormals(V::UpVector,Out)));
    Disc(Id,Face,Out,Radius,Gilt,16);
    Disc(Id,Face+Out*.4,Out,26.*Size,Climbs?Madder:Brine,16);
    if(Climbs)Koi(Id,{Face+Out*.8-V(0,0,22.*Size),V::UpVector,Out,44.*Size,17.*Size,2.4*Size},Gilt,Lustre);
    else Swell(Id,Face+Out*.9-V(0,0,9.*Size),V::UpVector^Out,21.*Size);
}

// A painted flight. Glaze lightens from the foot of the stair to its head,
// like the roofs, and feet have rubbed the middle of every nosing pale.
void FMason::Falls(int Id,const FClimb& S,double Half,const FPaint& Board,const FPaint& Bright,const FPaint& Dim)
{
    if(!Ornate)return;
    const double Going=S.Run/S.Steps,Lift=S.Rise/S.Steps;
    for(int K=0;K<S.Steps;++K)
    {
        const double Front=K*Going-.5,Back=Front+Going,Low=K*Lift+.3,High=Low+Lift;
        const C Glaze=FMath::Lerp(LagoonGlaze,FoamGlaze,float(K)/(S.Steps-1));
        Fade(Id,S.F(Front,Half,Low),S.F(Front,-Half,Low),S.F(Front,-Half,High),S.F(Front,Half,High),
             FPaint(Glaze*.62f,.5f,.05f),FPaint(Glaze,.42f,.05f));
        // Both halves are cut from the outer corner, so they wear alike.
        Wash(Id,S.F(Front,-Half,High),S.F(Back,-Half,High),S.F(Back,0,High),S.F(Front,0,High),Board,Dim,Dim,Bright);
        Wash(Id,S.F(Front,Half,High),S.F(Front,0,High),S.F(Back,0,High),S.F(Back,Half,High),Board,Bright,Dim,Dim);
    }
}

void FMason::Shingle(int Id,const FEave& E,FVector2D Wall,FVector2D Lip,int Lanes,int Courses,
                     const C& Deep,const C& Pale,ETrim Trim,double Soffit)
{
    if(!Ornate)return;
    auto Along=[&](double T,double U)
    {
        return FMath::Lerp(FMath::Lerp(Wall.X,Wall.Y,T),FMath::Lerp(Lip.X,Lip.Y,T),U);
    };
    auto On=[&](double T,double U,double Raise,double Side=0.){return E.At(Along(T,U)+Side,U,Raise);};
    const V Out=FQuat(V::UpVector,E.Turn).GetAxisX();
    const FPaint Joint(Deep*.55f,.6f),Edge(FMath::Lerp(Deep,Pale,.8f),.45f);
    for(int J=0;J<Lanes;++J)
    {
        const double T0=double(J)/Lanes,T1=(J+1.)/Lanes;
        for(int K=0;K<Courses;++K)
        {
            const double U0=double(K)/Courses,U1=(K+1.)/Courses;
            const C Tone=FMath::Lerp(Deep,Pale,float((K+.5)/Courses))*Kiln.FRandRange(.92f,1.06f);
            Patch(Id,On(T0,U0,2),On(T0,U1,7),On(T1,U1,7),On(T1,U0,2),FPaint(Tone,.47f,.05f));
            if(K+1<Courses)Patch(Id,On(T0,U1,2),On(T1,U1,2),On(T1,U1,7),On(T0,U1,7),Joint);
        }
        if(Trim==ETrim::Tiles)continue;
        Patch(Id,On(T0,1,-4),On(T1,1,-4),On(T1,1,7),On(T0,1,7),Edge);
        Patch(Id,On(T0,1,-17),On(T1,1,-17),On(T1,1,-4),On(T0,1,-4),Ebony);
        Patch(Id,On(T0,Soffit,-17),On(T1,Soffit,-17),On(T1,1,-17),On(T0,1,-17),Pearl);
        if(Trim!=ETrim::Rafters)continue;
        const double Mid=(T0+T1)*.5;
        Spar(Id,On(Mid,Soffit,-22),On(Mid,.955,-22),4.6,5.4,Coral);
    }
    // Cover ribs. Each one ends in a polished pearl on the lip.
    for(int J=0;J<=Lanes;++J)
    {
        const double T=double(J)/Lanes;
        for(int K=0;K<Courses;++K)
        {
            const double U0=double(K)/Courses,U1=(K+1.)/Courses;
            const FPaint Rib(FMath::Lerp(Deep,Pale,float(.22+.78*(K+.5)/Courses)),.4f,.06f);
            const V Head[]={On(T,U0,1,-7.4),On(T,U0,14,-3.4),On(T,U0,14,3.4),On(T,U0,1,7.4)};
            const V Lap[]={On(T,U1,5,-7.4),On(T,U1,17,-3.4),On(T,U1,17,3.4),On(T,U1,5,7.4)};
            Cover(Id,Head,Lap,Rib);
        }
        if(Trim!=ETrim::Tiles)Boss(Id,On(T,1,7)+Out*1.4,Out,10.5,3.2,Shell,12);
    }
}

// The walkable plate under a slope. Its upper face runs along the tile bed at
// the middle of the span, so a plate near a corner picks up the corner's lift.
void FMason::Bear(int Id,const FEave& E,double From,double To,double U0,double U1)
{
    const double Center=.5*(From+To);
    const V Top=E.At(Center,U0),Lip=E.At(Center,U1);
    const FQuat Q=FRotationMatrix::MakeFromXZ(Lip-Top,V::UpVector).ToQuat();
    B.Block(Id,(Top+Lip)*.5-Q.GetAxisZ()*9.,V((Lip-Top).Size()*.5,.5*(To-From),9.),Q);
}

// Closes the corner between two slopes. The plate stops short of the tip.
// Its square end would otherwise poke out past the tiles, and at the front
// left corner that end would catch heads on the open flight below.
void FMason::Hip(int Id,const FEave& E,int Side,double U0,double Wide)
{
    auto Arris=[&](double U,double Raise){return E.At(Side*FMath::Lerp(E.Near,E.Far,U),U,Raise);};
    const V Top=Arris(U0,0.),Along=(Arris(1.,0.)-Top).GetSafeNormal();
    const V Tip=Arris(1.,0.)-Along*(Wide*.75);
    const FQuat Q=FRotationMatrix::MakeFromXZ(Along,V::UpVector).ToQuat();
    B.Block(Id,(Top+Tip)*.5-Q.GetAxisZ()*9.,V((Tip-Top).Size()*.5,Wide,9.),Q);
    if(!Ornate)return;
    // One roll follows the sweep of the corner. The cap at its head has to be laid
    // first. Render batches and the mason both measure from a panel's first vertex.
    constexpr int Links=6;
    V Line[Links+1];
    for(int K=0;K<=Links;++K)Line[K]=Arris(double(K)/Links,12.);
    Ridge(Id,Line,10.,Foam,9,true);
    B.Art(Id).Globe(B.At(Arris(1.,19.)),V(14.),Shell,12);
}

// Plaster bars in front of lamplight, a coral sill and a tiled rain hood.
void FMason::Window(int Id,const FFacade& F,double Along,double Up)
{
    B.Box(Id,F(17,Along,Up),V(4.5,64,47),Ebony,F.Q);
    B.Box(Id,F(21,Along,Up),V(1.4,56,39),Amber,F.Q);
    for(int J=-2;J<=2;++J)B.Box(Id,F(24.5,Along+J*22.,Up),V(3.4,4.4,39.6),Pearl,F.Q);
    B.Box(Id,F(25,Along,Up-50),V(11,72,4.5),Coral,F.Q);
    B.Box(Id,F(31,Along,Up+57),V(19,76,2.6),Foam,F.Q*FQuat(V::RightVector,.34));
    B.Box(Id,F(-17.5,Along,Up),V(3.2,62,45),Ebony,F.Q);
    B.Box(Id,F(-20.6,Along,Up),V(1,55,38),Amber,F.Q);
    for(int J=-1;J<=1;++J)B.Box(Id,F(-22.4,Along+J*28.,Up),V(1.4,2.4,38),Cedar,F.Q);
    B.Box(Id,F(-22.6,Along,Up),V(1.4,55,2.4),Cedar,F.Q);
}

// One breakable bay of wall. The ground storey adds a stone footing with
// its own collision and a low band of diamond tiles. Upper bays are timber
// and lime plaster.
void FMason::Bay(int Id,const FFacade& F,double Wide,bool Plinth,int Lights)
{
    constexpr double Thick=15.,High=340.;
    const double Sunk=Plinth?20.:0.,Sill=Plinth?150.:0.;
    B.Solid(Id,F(0,0,(High-Sunk)*.5),V(Thick,Wide,(High+Sunk)*.5),Pearl,F.Q);
    if(Plinth)B.Solid(Id,F(9,0,22),V(Thick+7,Wide+1.5,44),Mortar,F.Q);
    if(!Ornate)return;
    if(Plinth)
    {
        // Joints never line up from one course to the next.
        const int Stones=FMath::Max(2,FMath::RoundToInt(Wide/46.));
        const double Span=2.*Wide/Stones;
        for(int Row=0;Row<2;++Row)for(int J=0;J<=Stones;++J)
        {
            const double Left=FMath::Max(-Wide,-Wide+Span*(J-.5*Row));
            const double Right=FMath::Min(Wide,-Wide+Span*(J+1.-.5*Row));
            if(Right-Left<9.)continue;
            const int Cut=(J*5+Row*3)%4;
            B.Box(Id,F(31.+Cut*.6,(Left+Right)*.5,16.+33.*Row),
                  V(2.4+Cut*.5,(Right-Left)*.5-1.3,15.2),Ashlar[Cut%3],F.Q);
        }
        B.Box(Id,F(Thick+1.2,0,109),V(1.6,Wide,41),Tile,F.Q);
        const int Diamonds=FMath::Max(1,FMath::FloorToInt(Wide/41.));
        const double Pitch=2.*Wide/Diamonds,Lean=FMath::Atan2(78.,Pitch);
        for(int J=0;J<Diamonds;++J)for(int S:{-1,1})
            B.Box(Id,F(Thick+3.6,-Wide+Pitch*(J+.5),109),
                  V(1.3,.5*FMath::Sqrt(Pitch*Pitch+78.*78.)-2.,2.6),Grout,F.Q*FQuat(V::ForwardVector,S*Lean));
        B.Box(Id,F(Thick+3,0,154),V(5,Wide,5),Ebony,F.Q);
    }
    for(int S:{-1,1})
    {
        B.Box(Id,F(Thick+2.5,S*(Wide-7.),(High+Sill)*.5),V(4.5,7,(High-Sill)*.5-.5),Ebony,F.Q);
        B.Box(Id,F(-Thick-2,S*(Wide-6.),High*.5),V(3.4,6,High*.5-.5),Ebony,F.Q);
    }
    B.Box(Id,F(Thick+3,0,High-9.5),V(5,Wide,9),Ebony,F.Q);
    B.Box(Id,F(-Thick-1.4,0,46),V(1.6,Wide,46),Cedar,F.Q);
    B.Box(Id,F(-Thick-2.4,0,95),V(3.2,Wide,4),Ebony,F.Q);
    B.Box(Id,F(-Thick-2.4,0,High-10.5),V(3.4,Wide,10),Ebony,F.Q);
    // Years of use on the inside. Boots scuff the foot of the panelling,
    // shoulders warm the plaster above it and lamp smoke greys the top.
    auto Veil=[&](double Proud,double Low,double Top,const FPaint& Under,const FPaint& Over)
    {
        const double Reach=Wide-12.,Skin=-Thick-Proud;
        Fade(Id,F(Skin,Reach,Low),F(Skin,-Reach,Low),F(Skin,-Reach,Top),F(Skin,Reach,Top),Under,Over);
    };
    Veil(3.3,.8,91,Scuffed,Cedar);
    Veil(.5,99,206,Limed,Pearl);
    Veil(.5,250,High-20.5,Pearl,Smoked);
    for(int J=0;J<Lights;++J)Window(Id,F,Wide*((2.*J+1.)/Lights-1.),Plinth?240.:205.);
}

void FMason::Header(int Id,const FFacade& F,double Wide,double Low,double High)
{
    B.Solid(Id,F(0,0,(Low+High)*.5),V(15,Wide,(High-Low)*.5),Pearl,F.Q);
    if(!Ornate)return;
    for(int S:{-1,1})
    {
        B.Box(Id,F(S*16.5,0,Low+9.6),V(4,Wide,9),Ebony,F.Q);
        B.Box(Id,F(S*17.5,0,Low+20.4),V(3.4,Wide,2),Gilt,F.Q);
        B.Box(Id,F(S*16.5,0,High-9.5),V(4,Wide,9),Ebony,F.Q);
    }
}

// A solid breastwork, 95 to 100 cm tall. It covers a crouched body up to the
// eyes, and a standing aim at 136 cm clears it.
void FMason::Rail(int Id,V Foot,double Turn,double Wide,double Tall)
{
    const FFacade F(Foot,Turn);
    B.Solid(Id,F(0,0,Tall*.5),V(8,Wide,Tall*.5),Pearl,F.Q);
    if(!Ornate)return;
    B.Box(Id,F(0,0,Tall-4),V(12,Wide+2,5),Coral,F.Q);
    B.Box(Id,F(0,0,Tall-14),V(9.4,Wide+.6,2.2),Gilt,F.Q);
    B.Box(Id,F(0,0,9),V(10.4,Wide+1,8.4),Ebony,F.Q);
    const int Posts=FMath::Max(1,FMath::RoundToInt(Wide/42.));
    for(int J=0;J<=Posts;++J)
        B.Box(Id,F(0,FMath::Lerp(5.-Wide,Wide-5.,double(J)/Posts),Tall*.5),V(10,5,Tall*.5-2),Ebony,F.Q);
}

void FMason::Slab(int Id,V Low,V High,const FPaint& Paint,int Joists)
{
    const V Mid=(Low+High)*.5,Reach=(High-Low)*.5;
    B.Solid(Id,Mid,Reach,Paint);
    if(!Ornate)return;
    for(int J=0;J<Joists;++J)
        B.Box(Id,V(FMath::Lerp(Low.X,High.X,(J+.5)/Joists),Mid.Y,Low.Z-6),V(7,Reach.Y-1,7),Ebony);
    const int Boards=FMath::Max(1,FMath::RoundToInt(Reach.X/29.));
    for(int J=1;J<Boards;++J)
        B.Box(Id,V(FMath::Lerp(Low.X,High.X,double(J)/Boards),Mid.Y,High.Z+.2),V(.9,Reach.Y-1,.4),Cedar);
}

// Flush paving. Its only collider is buried 40 cm down, where it cannot be
// shot, stood on or seen by the footpath survey.
void FMason::Paving()
{
    const int Bed=B.Panel(EPart::Masonry);
    B.Block(Bed,V(-430,0,-60),V(60,60,20));
    if(!Ornate)return;
    B.Box(Bed,V(-430,0,0),V(440,510,1),Umber);
    for(int J=-5;J<=5;++J)B.Box(Bed,V(-430,J*93.,1),V(440,1,.4),Cedar);
    B.Box(Bed,V(-222,0,1.2),V(284,82,.6),Coral);
    // The carpet forks inside the door, where the screen hides both ways on.
    // Coral turns right to the stair. Blue turns left to the sea door.
    Runner(Bed,{V(62,0,1.95),V(-99,0,1.95)},82,Coral,Faded);
    Runner(Bed,{V(-99,0,1.95),V(-181,0,1.95)},82,Coral,Faded,false);
    Runner(Bed,{V(-181,0,1.95),V(-506,0,1.95)},82,Coral,Faded);
    Runner(Bed,{V(-140,-68,1.7),V(-140,-375,1.7),V(-672,-375,1.7),V(-672,-254,1.7)},52,Coral,Faded);
    Runner(Bed,{V(-140,68,1.7),V(-140,330,1.7),V(-540,330,1.7),V(-640,390,1.7),V(-780,390,1.7)},52,Brine,Salted);
    Swell(Bed,V(-868,390,1.9),V(0,-1,0),84,V::ForwardVector);
    // A processional way from gate to porch, laid in alternating twos and threes.
    for(int K=0;K<11;++K)
    {
        const int Count=2+K%2;
        const double Wide=304./Count;
        for(int J=0;J<Count;++J)
            B.Box(Bed,V(116.+K*98.,-152.+Wide*(J+.5),0),V(46.6,Wide*.5-2.4,.9),(K+J)%3?Flag:FlagDeep);
    }
    const FVector2D Steps[]={{664,-232},{640,-330},{606,-425},{578,-522},{560,-622},{540,-716},
        {622,232},{604,336},{588,440},{-1010,390},{-1106,404},{-1202,392},{-1300,372},{-1398,384}};
    // Each stepping stone is a shallow cushion with an outline of its own. All of them lie
    // just above the raked lines of the gravel, which one of them crosses.
    auto& Stones=B.Art(Bed);
    for(int J=0;J<UE_ARRAY_COUNT(Steps);++J)
    {
        constexpr int Sides=13;
        const FPaint& Slate=J%3?Flag:FlagDeep;
        const double Wide=37.+7.*(J*5%3);
        const int First=Stones.P.Num();
        Stones.Vertex(B.At(V(Steps[J],2.4)),V::UpVector,Slate);
        for(int K=0;K<Sides;++K)
        {
            const double A=K*UE_DOUBLE_TWO_PI/Sides,Reach=Wide*(.98+.06*cos(2.*A+J)+.04*cos(3.*A+2.3*J));
            const V Out(cos(A),sin(A),0);
            // The mason still takes it for one flat piece while the rim leans by less than 21 degrees.
            Stones.Vertex(B.At(V(Steps[J],1.5)+Out*Reach),B.Heading.RotateVector(Out*.3+V::UpVector).GetSafeNormal(),Slate);
        }
        for(int K=0;K<Sides;++K)Stones.Tri(First,First+1+(K+1)%Sides,First+1+K);
    }
    // Raked gravel ripples out from the koi basin.
    const V Pool(480,650,.6);
    Disc(Bed,Pool,V::UpVector,262,FPaint(0xd3d8c4,.9),40);
    for(double R:{172.,196.,220.,244.})
        B.Art(Bed).Lathe(B.At(Pool),.4,.4,R+5,R,FPaint(0xa9b8ad,.9),40);
}

void FMason::Ground()
{
    auto Wall=[&](V Foot,double Turn,double Wide,int Lights)
    {
        const int Id=B.Panel(EPart::Masonry);
        Bay(Id,FFacade(Foot,Turn),Wide,true,Lights);
        return Id;
    };
    GroundFL=Wall(V(25,-330,0),0,210,1);
    GroundFR=Wall(V(25,330,0),0,210,1);
    GroundLB=Wall(V(-605,-525,0),-Quarter,265,2);
    GroundLF=Wall(V(-165,-525,0),-Quarter,175,1);
    GroundRB=Wall(V(-680,525,0),Quarter,220,1);
    GroundRF=Wall(V(-85,525,0),Quarter,95,0);
    GroundBL=Wall(V(-885,-337.5,0),About,202.5,1);
    GroundBR=Wall(V(-885,67.5,0),About,202.5,1);
    const int FrontDoor=B.Panel(EPart::Timber);
    Header(FrontDoor,FFacade(V(25,0,0),0),120,250,340);
    B.RestOn(FrontDoor,GroundFL);
    B.RestOn(FrontDoor,GroundFR);
    const int SeaDoor=B.Panel(EPart::Timber);
    Header(SeaDoor,FFacade(V(-885,390,0),About),120,250,340);
    B.RestOn(SeaDoor,GroundBR);
    B.RestOn(SeaDoor,GroundRB);
    // Sail chest filling the dead space behind the stair. The collider is
    // taller than the box because it includes the rolled sails on the lid.
    B.Box(GroundBR,V(-830,35,48),V(38,160,50),Cedar);
    B.Block(GroundBR,V(-830,35,63),V(38,160,67));

    // A paper moon stands in for the middle of the sunny garden wall. It is
    // the weakest panel in the castle, and the quickest third way in.
    const int Glass=B.Panel(EPart::Glass);
    const FFacade F(V(-320,525,0),Quarter);
    B.Solid(Glass,F(0,0,160),V(7,139.5,180),Tile,F.Q);
    if(!Ornate)return;
    // A gilt boss covers the joint where the arm leaves both the lintel and its dark head beam.
    const V Seaward=-V::ForwardVector;
    Turned(SeaDoor,V(-899,390,322),Seaward,{{0,8,Gilt},{7.4,8,Gilt},{9,6.4,Gilt},{10,2.8,Gilt}},12);
    Arm(SeaDoor,V(-896,390,322),Seaward,58,{3.2,2.7},{5.2,-31},30);
    Lamp(SeaDoor,V(-951,390,322),8,19);
    Roundel(SeaDoor,V(-870,390,297),V::ForwardVector,24,false);
    for(int J:{-1,1})
    {
        // A rolled sail, soft at both ends.
        const FPaint& Sail=J>0?Pearl:Coral;
        Turned(GroundBR,V(-830+J*18.,-110,114),V::RightVector,{{0,0,Sail},{0,12.6,Sail},{4,17,Sail},{286,17,Sail},{290,12.6,Sail},{290,0,Sail}},10);
        B.Box(GroundBR,V(-830,35+J*88.,49),V(39.6,7,51),Gilt);
    }
    // Three sculls hang on the one bay without a window, on the way to the sea.
    const FFacade Rack(V(-85,525,0),Quarter);
    const FPaint Blades[]={Coral,Foam,Gilt};
    for(double Z:{150.,238.})B.Box(GroundRF,Rack(-17.5,0,Z),V(2.5,72,4),Ebony,Rack.Q);
    for(int J=0;J<3;++J)
    {
        const double Along=(J-1)*44.,Tip=J==1?300.:292.;
        // The loom thins out and sinks into the back of the blade.
        Dowel(GroundRF,Rack(-22.4,Along,Tip-24.),Rack(-22.4,Along,108),{1.4,2.5},Honeyed,7,true);
        Petal(GroundRF,Rack(-22.4,Along,Tip-62.),Rack(-22.4,Along,Tip+1.),Rack.Q.GetAxisY(),{2.6,9.5},.6,Blades[J]);
    }
    B.Box(Glass,F(0,0,17),V(10,139,17),Ebony,F.Q);
    B.Box(Glass,F(0,0,329),V(10,139,10),Ebony,F.Q);
    for(int S:{-1,1})
    {
        B.Box(Glass,F(0,S*131.,170),V(10,8,170),Ebony,F.Q);
        const V Out=F.Q.GetAxisX()*S;
        Disc(Glass,F(S*8.,0,182),Out,121,FPaint(0xffdf9f,.3,.08,.72),36);
        Ring(Glass,F(S*9.,0,182),Out,123,6.5,Gilt,32);
        for(int J=-2;J<=2;++J)
        {
            const double Reach=FMath::Sqrt(118.*118.-J*J*40.*40.);
            B.Box(Glass,F(S*10.,J*40.,182),V(1.8,2.6,Reach),Ebony,F.Q);
            B.Box(Glass,F(S*10.4,0,182+J*40.),V(1.8,Reach,2.6),Ebony,F.Q);
        }
    }
}

// The gold screen ends the view from the front door and splits the hall into
// two flanks. It and the two pillars carry the middle of the floor above.
void FMason::Screen()
{
    Mural=B.Panel(EPart::Timber);
    B.Solid(Mural,V(-530,0,160),V(12,230,180),Cedar);
    for(int K=0;K<2;++K)
    {
        const double Y=K?190.:-190.;
        const int Id=Pillars[K]=B.Panel(EPart::Timber);
        B.Solid(Id,V(-270,Y,160),V(19,19,180),Coral);
        if(!Ornate)continue;
        B.Box(Id,V(-270,Y,8),V(27,27,9),Ashlar[0]);
        for(double Z:{26.,286.})B.Box(Id,V(-270,Y,Z),V(20.4,20.4,5),Gilt);
        B.Box(Id,V(-270,Y,305),V(62,9,8),Ebony);
        B.Box(Id,V(-270,Y,322),V(9,78,9),Ebony);
        // Knee braces carry the crossed beams.
        for(int S:{-1,1})
        {
            Spar(Id,V(-270+S*14.,Y,249),V(-270+S*56.,Y,300),5.5,5.5,Ebony);
            Spar(Id,V(-270,Y+S*14.,258),V(-270,Y+S*70.,316),5.5,5.5,Ebony);
        }
        // Both ways on are signed where the carpet forks.
        Roundel(Id,V(-251,Y,212),V::ForwardVector,22,K==0);
    }
    if(!Ornate)return;
    const FFacade F(V(-530,0,0),0);
    B.Box(Mural,F(12.4,0,180),V(1.4,216,130),FPaint(0xf2bc60,.46,.32,.13));
    Disc(Mural,F(14.6,66,214),V::ForwardVector,76,Moon,32);
    Ring(Mural,F(14.6,66,214),V::ForwardVector,81,2.6,Coral,32);
    // Three rows of swell, each a little nearer than the one behind it.
    for(int Row=0;Row<3;++Row)
    {
        const int Count=Row==1?4:5;
        for(int J=0;J<Count;++J)
            Swell(Mural,F(15.4+Row*1.3,(J-.5*(Count-1))*86.,104.-Row*26.),V::RightVector,56);
    }
    B.Box(Mural,F(0,0,25),V(20,230,27),Ebony,F.Q);
    B.Box(Mural,F(0,0,53),V(21,230,2.2),Gilt,F.Q);
    B.Box(Mural,F(0,0,323),V(20,230,16.5),Ebony,F.Q);
    B.Box(Mural,F(0,0,305),V(21,230,2),Gilt,F.Q);
    for(int S:{-1,1})
    {
        B.Box(Mural,F(0,S*221.5,180),V(20,9,159),Ebony,F.Q);
        B.Box(Mural,F(-13,S*110.,180),V(1.6,74,96),Amber,F.Q);
        for(int J=-1;J<=1;++J)B.Box(Mural,F(-15,S*110.+J*37.,180),V(1.6,2.6,96),Ebony,F.Q);
        B.Box(Mural,F(-15,S*110.,180),V(1.6,74,2.6),Ebony,F.Q);
    }
}

// A single bowed gable over the front door. Its low middle beam keeps
// 247 cm clear and the crown stays just below the main eave.
void FMason::Porch()
{
    int Posts[2]={};
    for(int K=0;K<2;++K)
    {
        const double Y=K?172.:-172.;
        const int Id=Posts[K]=B.Panel(EPart::Timber);
        B.Solid(Id,V(235,Y,114),V(13,13,134),Coral);
        if(!Ornate)continue;
        B.Box(Id,V(235,Y,9),V(20,20,11),Ashlar[1]);
        B.Box(Id,V(235,Y,28),V(14.4,14.4,4),Gilt);
        B.Box(Id,V(235,Y,232),V(14.4,14.4,4),Gilt);
    }
    const int Roof=B.Panel(EPart::Roof);
    B.RestOn(Roof,Posts[0]);
    B.RestOn(Roof,Posts[1]);
    constexpr double Wide=205.,Back=42.,Front=272.;
    B.Solid(Roof,V(235,0,256),V(9,186,9),Ebony);
    for(int S:{-1,1})
    {
        const FQuat Q(V::ForwardVector,-S*.169);
        B.Block(Roof,V((Back+Front)*.5,S*Wide*.5,298.5)-Q.GetAxisZ()*9.,V((Front-Back)*.5,104,9),Q);
    }
    if(!Ornate)return;
    auto Bow=[](double U)
    {
        return 272.+22.*(1.+cos(U*UE_DOUBLE_PI))+9.*FMath::Pow(FMath::Abs(U),6.);
    };
    constexpr int Steps=14;
    for(int K=0;K<=Steps;++K)
    {
        const double U=2.*K/Steps-1.,Y=U*Wide,Z=Bow(U);
        const C Tone=FMath::Lerp(RoseGlaze,PeachGlaze,float(.12+.8*FMath::Abs(U)));
        // The same cover ribs as on the other roofs, in one length.
        const V Head[]={V(Back,Y-4.8,Z-1),V(Back,Y-3,Z+10.6),V(Back,Y+3,Z+10.6),V(Back,Y+4.8,Z-1)};
        const V Lap[]={V(Front,Y-4.8,Z-1),V(Front,Y-3,Z+10.6),V(Front,Y+3,Z+10.6),V(Front,Y+4.8,Z-1)};
        Cover(Roof,Head,Lap,FPaint(Tone,.42f,.05f));
        Boss(Roof,V(Front+1.4,Y,Z+4),V::ForwardVector,10,3,Shell,12);
        if(K==Steps)break;
        const double Next=2.*(K+1)/Steps-1.,Y1=Next*Wide,Z1=Bow(Next);
        Patch(Roof,V(Back,Y,Z+2),V(Front,Y,Z+2),V(Front,Y1,Z1+2),V(Back,Y1,Z1+2),FPaint(Tone*.86f,.47f,.05f));
        Patch(Roof,V(Back,Y,Z-14),V(Back,Y1,Z1-14),V(Front,Y1,Z1-14),V(Front,Y,Z-14),Pearl);
        // Both bands of the gable bend once more between two ribs.
        auto Band=[&](double Low,double High,const FPaint& Paint)
        {
            Drape(Roof,1,2,V::ForwardVector,[&](int J,int H)
            {
                const double Share=FMath::Lerp(U,Next,.5*H);
                return V(Front,Share*Wide,Bow(Share)+(J?High:Low));
            },[&](int){return Paint;});
        };
        Band(-5,3,Gilt);
        Band(-19,-5,Ebony);
    }
    Boss(Roof,V(Front+3,0,291),V::ForwardVector,19,3,Moon,24);
    Ring(Roof,V(Front+3,0,291),V::ForwardVector,21,3,Gilt,24);
    for(int S:{-1,1})
    {
        B.Box(Roof,V((Back+Front)*.5,S*203.,Bow(1.)-6),V((Front-Back)*.5,3,9),Ebony);
        Lamp(Roof,V(235,S*126.,248),6,17);
    }
}

void FMason::MapRoom()
{
    // Five slabs leave one well along the back wall for both stairs. The
    // upper flight stands directly over the lower one, 338 cm above it.
    auto Floor=[&](int K,V Low,V High,int Joists)
    {
        Floors[K]=B.Panel(EPart::Floor);
        Slab(Floors[K],Low,High,Umber,Joists);
    };
    Floor(0,V(-574,-516,340),V(16,-170,Upper),3);
    Floor(1,V(-574,-170,340),V(16,170,Upper),3);
    Floor(2,V(-574,170,340),V(16,516,Upper),3);
    Floor(3,V(-876,-516,340),V(-574,-250,Upper),2);
    Floor(4,V(-876,250,340),V(-574,516,Upper),2);
    B.Solid(Floors[3],V(-827,0,350),V(49,250,10),Umber);
    for(int Id:{GroundFL,GroundLF,Pillars[0]})B.RestOn(Floors[0],Id);
    for(int Id:{Mural,Pillars[0],Pillars[1]})B.RestOn(Floors[1],Id);
    for(int Id:{GroundFR,GroundRF,Pillars[1]})B.RestOn(Floors[2],Id);
    for(int Id:{GroundBL,GroundLB})B.RestOn(Floors[3],Id);
    for(int Id:{GroundBR,GroundRB})B.RestOn(Floors[4],Id);
    const int Rising=B.Stairs(V(-672,-250,0),Quarter,500,360,190,Honeyed,Ebony);
    const int Climb=B.Stairs(V(-672,-250,Upper),Quarter,500,360,190,Honeyed,Ebony);
    B.RestOn(Climb,Floors[3]);

    auto Wall=[&](V Foot,double Turn,double Wide,int Lights)
    {
        const int Id=B.Panel(EPart::Timber);
        Bay(Id,FFacade(Foot,Turn),Wide,false,Lights);
        return Id;
    };
    auto Breast=[&](int Id,const FFacade& F,double Wide)
    {
        B.Solid(Id,F(0,0,52.5),V(15,Wide,52.5),Pearl,F.Q);
        if(!Ornate)return;
        B.Box(Id,F(0,0,100.5),V(21,Wide+3,5),Coral,F.Q);
        B.Box(Id,F(0,0,92.5),V(17.4,Wide,2.4),Gilt,F.Q);
        B.Box(Id,F(-16,0,44),V(2,Wide,43),Cedar,F.Q);
    };
    UpperFL=Wall(V(-75,-290,Upper),0,140,1);
    UpperFR=Wall(V(-75,290,Upper),0,140,1);
    UpperL=Wall(V(-547.5,-415,Upper),-Quarter,222.5,2);
    UpperRB=Wall(V(-595,415,Upper),Quarter,175,1);
    UpperBL=Wall(V(-785,-215,Upper),About,215,1);
    UpperBR=Wall(V(-785,215,Upper),About,215,1);
    // A side window over the garden, open for a shot along that flank.
    UpperRF=Wall(V(-165,415,Upper),Quarter,75,0);
    const FFacade Flank(V(-330,415,Upper),Quarter);
    Breast(UpperRF,Flank,90);
    Header(UpperRF,Flank,90,240,340);
    B.RestOn(UpperFL,Floors[0]);
    B.RestOn(UpperFR,Floors[2]);
    B.RestOn(UpperRF,Floors[2]);
    for(int K:{0,3})B.RestOn(UpperL,Floors[K]);
    for(int K:{2,4})B.RestOn(UpperRB,Floors[K]);
    B.RestOn(UpperBL,Floors[3]);
    for(int K:{3,4})B.RestOn(UpperBR,Floors[K]);

    // The wide lookout commands the gate, but its sill hides the near court.
    const FFacade View(V(-75,0,Upper),0);
    const int Lookout=B.Panel(EPart::Timber);
    Breast(Lookout,View,150);
    B.RestOn(Lookout,Floors[1]);
    const int Brow=B.Panel(EPart::Timber);
    Header(Brow,View,150,240,340);
    B.RestOn(Brow,UpperFL);
    B.RestOn(Brow,UpperFR);
    const int SideDoor=B.Panel(EPart::Timber);
    Header(SideDoor,FFacade(V(-207.5,-415,Upper),-Quarter),117.5,250,340);
    B.RestOn(SideDoor,UpperFL);
    B.RestOn(SideDoor,UpperL);

    const int Guard=B.Panel(EPart::Timber);
    Rail(Guard,V(-566,0,Upper),0,250,95);
    for(int K:{0,1,2})B.RestOn(Guard,Floors[K]);
    // Room to run on both sides. 161 cm to the stair rail, 174 to the front.
    const int Table=B.Panel(EPart::Prop);
    B.Solid(Table,V(-330,0,Upper+36),V(60,95,36),Cedar);
    B.RestOn(Table,Floors[1]);
    if(!Ornate)return;

    // Top-hung shutters, held open by a stick at each side.
    for(int S:{-1,1})
    {
        const FQuat Q(V::RightVector,.16);
        B.Box(Brow,V(-12,S*75.,593),V(46,71,2.4),Coral,Q);
        B.Box(Brow,V(-12,S*75.,593),V(38,63,3.2),Pearl,Q);
        B.Rod(Brow,V(-57,S*142.,464),V(28,S*142.,588),2.2,Ebony,5);
    }
    B.Box(Floors[1],V(-330,0,Upper),V(222,165,.8),Hem);
    for(int I=0;I<3;++I)for(int J=0;J<4;++J)
        B.Box(Floors[1],V(-478.+I*148.,-123.+J*82.,Upper+.8),V(71.5,38.6,.8),Tatami);
    // Hall lamps hang from the joists of whichever slab is overhead.
    for(int K:{0,2})
    {
        const double Y=K?340.:-340.;
        Lamp(Floors[K],V(-82,Y,328),10,22);
        Lamp(Floors[K],V(-476,Y,328),10,22);
        for(double X:{-82.,-476.})Halo(Floors[K],V(X,Y,339.5),90,Umber);
    }
    Lamp(Floors[3],V(-649,-400,328),8,18);
    Lamp(Floors[4],V(-649,400,328),8,18);
    for(int S:{-1,1})Halo(Floors[S<0?3:4],V(-649,S*400.,339.5),74,Umber);
    Circulation(Rising,Climb,SideDoor,Guard);

    // The table is a chart of the shoals, with this castle at its western end.
    const V Top(-330,0,Upper+72);
    B.Box(Table,Top,V(63,98,3.4),Ebony);
    B.Box(Table,Top+V(0,0,3),V(56,91,1.6),FPaint(0x24a9a6,.18,.12,.1));
    B.Box(Table,Top-V(0,0,60),V(62.5,97.5,5),Gilt);
    // The island and its two hills, each with an outline of its own. Only what shows is
    // there, from just under the water or the grass to the top. The sea is 4.6 cm over Top,
    // and the coast bulges where the little castle stands.
    auto& Chart=B.Art(Table);
    const FPaint Meadow(0x5fae62,.85),Knoll(0x7fc36c,.85),Heath(0xa3d488,.85);
    auto Mound=[&](V Heart,FVector2D Half,std::initializer_list<FRing> Rings,int Sides,double Seed)
    {
        const int Shore=Chart.P.Num();
        for(const FRing& Each:Rings)for(int K=0;K<Sides;++K)
        {
            const double A=-K*UE_DOUBLE_TWO_PI/Sides,Reach=Each.Radius*(1.+.09*cos(2.*A+Seed)+.06*cos(3.*A+2.*Seed));
            Chart.Vertex(B.At(Heart+V(Half.X*Reach*cos(A),Half.Y*Reach*sin(A),Each.Along)),V::UpVector,Each.Paint);
        }
        Knit(Chart,Shore,Sides,true);
    };
    Mound(Top+V(4,4,0),{41,70},{{3.8,1.,Limed},{5.8,.89,Limed},{5.8,.89,Meadow},{8.2,.55,Meadow},{9,0,Knoll}},20,UE_DOUBLE_PI);
    Mound(Top+V(13,-22,0),{17,21},{{5.2,1.06,Meadow},{11.6,.76,Knoll},{14.3,.4,Knoll},{15,0,Heath}},12,2.1);
    Mound(Top+V(-12,30,0),{15,19},{{4,1.04,Meadow},{9.4,.76,Knoll},{11.5,.4,Knoll},{12,0,Heath}},12,4.4);
    for(int K=0;K<3;++K)
    {
        const V Tier=Top+V(6,-54,8.+K*6.5);
        B.Box(Table,Tier,V(8.-K*2.2,9.-K*2.4,3),Pearl);
        B.Box(Table,Tier+V(0,0,3.4),V(10.-K*2.2,11.-K*2.4,.9),Foam);
    }
    const FVector2D Towns[]={{-22,-12},{20,8},{-26,44},{14,52},{-4,8}};
    for(const FVector2D& Town:Towns)
    {
        B.Rod(Table,Top+V(Town,4.4),Top+V(Town,25),.7,Ebony,5);
        Wedge(Table,Top+V(Town,25),Top+V(Town,17),Top+V(Town.X,Town.Y+11.,21),Coral);
    }
}

// Paint, cloth and joinery that make both inner stairs read as one climb.
// Every piece is fixed to a panel that already stands, and falls with it.
void FMason::Circulation(int Rising,int Climb,int SideDoor,int Guard)
{
    if(!Ornate)return;
    const FClimb First(V(-672,-250,0),Quarter,500,360),Second(V(-672,-250,Upper),Quarter,500,360);
    const FPaint Shaded(0xb98a63,.8,0,.1),Lit(0xdcb68a,.8,0,.16);
    for(int K=0;K<2;++K)
    {
        const int Id=K?Climb:Rising;
        const FClimb& S=K?Second:First;
        Falls(Id,S,86,Honeyed,Rubbed,Dusk);
        // Closed strings cover the sawtooth where the treads end.
        for(int Side:{-1,1})
        {
            Spar(Id,S(4,Side*91.5,3),S(494,Side*91.5,3),5.75,13,Ebony);
            Spar(Id,S(4,Side*91.5,16.8),S(494,Side*91.5,16.8),3,1,Gilt);
        }
        // Each underside is a ceiling to someone, so it is boarded and ribbed.
        Fade(Id,S(10,-85,-18.6),S(10,85,-18.6),S(490,85,-18.6),S(490,-85,-18.6),Shaded,Lit);
        for(int J=0;J<6;++J)B.Box(Id,S(40.+84.*J,0,-20.6),V(5,86,2.6),Ebony,S.Tilt());
    }
    Koi(Rising,First.Carp(6,9,0,50,7),Gilt,Coral);
    // The pearl one keeps to the deep glaze, where it shows.
    Koi(Climb,Second.Carp(3,9,30,44,6),Pearl,Coral);
    Koi(Climb,Second.Carp(10,8,-34,40,-6),Gilt,Coral);

    // Handrails on the back of the screen and up the sea wall.
    auto Grip=[&](int Id,const FClimb& S,double Side,double From,double To)
    {
        const V Waist(0,0,82),Fillet(0,0,86.6);
        Spar(Id,S(From,Side,0)+Waist,S(To,Side,0)+Waist,3.2,4,Ebony);
        Spar(Id,S(From,Side,0)+Fillet,S(To,Side,0)+Fillet,2,.8,Gilt);
    };
    Grip(Mural,First,-122,28,300);
    Grip(UpperBL,Second,93.5,14,250);
    Grip(UpperBR,Second,93.5,250,329);
    // Raked panelling fills the wall between the level dado and that rail.
    auto Dado=[&](int Id,FVector2D P0,FVector2D P1,FVector2D P2,FVector2D P3)
    {
        auto On=[&](FVector2D P){return Second.F(P.X,96,P.Y);};
        Patch(Id,On(P0),On(P1),On(P2),On(P3),Cedar);
    };
    Dado(UpperBL,{250,90},{250,262},{25,100},{25,90});
    Dado(UpperBR,{462,319},{329,319},{250,262},{250,165});

    // A beam closes each side of the screen into a doorway, 303 cm clear. Its
    // back signs the hall for anyone coming off the stair or in from the sea.
    for(int S:{-1,1})
    {
        const int Id=Floors[S<0?0:2];
        B.Box(Id,V(-530,S*370.,323),V(14,140,16.5),Ebony);
        B.Box(Id,V(-530,S*370.,305),V(15,140,2),Gilt);
        Roundel(Id,V(-544,S*264.,321),-V::ForwardVector,18.5,S>0);
    }
    for(int S:{-1,1})Roundel(SideDoor,V(-207.5,-415.+S*15.,Upper+297),V(0,S,0),24,S<0);

    // Cloth round the well to the second stair, and in from the bridge. Each
    // length stops at the edge of the slab that carries it.
    constexpr double Z=Upper+.9;
    auto Lay=[&](int K,std::initializer_list<V> Way){Runner(Floors[K],Way,44,Coral,Faded);};
    Lay(4,{V(-672,252,Z),V(-672,326,Z),V(-574,326,Z)});
    Lay(2,{V(-574,326,Z),V(-478,326,Z),V(-478,172,Z)});
    Lay(0,{V(-478,-172,Z),V(-478,-326,Z),V(-574,-326,Z)});
    Lay(3,{V(-574,-326,Z),V(-672,-326,Z),V(-672,-252,Z)});
    Lay(0,{V(-207,-514,Z),V(-207,-326,Z),V(-434,-326,Z)});
    // Three carp swim along the breastwork towards that stair.
    for(int K=0;K<3;++K)
        Koi(Guard,{V(-557.4,150.5-K*163.3,Upper+(K==1?53.:44.)),V(0,-1,0),V::ForwardVector,56,20,3},Gilt,Coral);
}

void FMason::Terrace()
{
    auto Plate=[&](int K,V Low,V High,int Joists)
    {
        Decks[K]=B.Panel(EPart::Floor);
        Slab(Decks[K],Low,High,Honeyed,Joists);
    };
    Plate(0,V(-574,-450,700),V(-40,0,Summit),3);
    Plate(1,V(-574,0,700),V(-40,450,Summit),3);
    Plate(2,V(-820,-450,700),V(-574,-250,Summit),1);
    Plate(3,V(-820,250,700),V(-574,450,Summit),1);
    B.Solid(Decks[2],V(-799,0,710),V(21,250,10),Honeyed);
    for(int Id:{UpperFL,UpperL})B.RestOn(Decks[0],Id);
    for(int Id:{UpperFR,UpperRF,UpperRB})B.RestOn(Decks[1],Id);
    for(int Id:{UpperBL,UpperL})B.RestOn(Decks[2],Id);
    for(int Id:{UpperBR,UpperRB})B.RestOn(Decks[3],Id);

    auto Column=[&](int Id,V Foot)
    {
        B.Solid(Id,Foot+V(0,0,140),V(17,17,140),Coral);
        if(!Ornate)return;
        for(double Z:{112.,236.})B.Box(Id,Foot+V(0,0,Z),V(18.4,18.4,4),Gilt);
        B.Box(Id,Foot+V(0,0,8),V(21,21,8),Ebony);
    };
    // Two front bays and one long back bay hold up the great roof.
    for(int K=0;K<2;++K)
    {
        const double Side=K?1.:-1.;
        Bays[K]=B.Panel(EPart::Timber);
        Rail(Bays[K],V(-56,Side*213.,Summit),0,213,100);
        Column(Bays[K],V(-76,Side*414.,Summit));
        B.RestOn(Bays[K],Decks[K]);
    }
    Bays[2]=B.Panel(EPart::Timber);
    Rail(Bays[2],V(-804,0,Summit),0,426,100);
    for(int S:{-1,1})Column(Bays[2],V(-784,S*414.,Summit));
    for(int K:{2,3})B.RestOn(Bays[2],Decks[K]);

    const int Westward=B.Panel(EPart::Timber);
    Rail(Westward,V(-430,-434,Summit),-Quarter,335,100);
    for(int K:{0,2})B.RestOn(Westward,Decks[K]);
    // The gap here drops to two lower roofs, a quick way out of the tower.
    const int Leap=B.Panel(EPart::Timber);
    Rail(Leap,V(-582.5,434,Summit),Quarter,182.5,100);
    Rail(Leap,V(-162.5,434,Summit),Quarter,67.5,100);
    for(int K:{1,3})B.RestOn(Leap,Decks[K]);
    const int Guard=B.Panel(EPart::Timber);
    Rail(Guard,V(-566,0,Summit),0,250,95);
    Rail(Guard,V(-684,-258,Summit),Quarter,112,95);
    for(int K:{0,1,2})B.RestOn(Guard,Decks[K]);

    // The festival drum is the only full-height cover on the open deck.
    const int Drum=B.Panel(EPart::Prop);
    B.Solid(Drum,V(-190,222,Summit+17),V(52,46,17),Ebony);
    B.Block(Drum,V(-190,222,Summit+88),V(55,50,55));
    B.RestOn(Drum,Decks[1]);
    if(!Ornate)return;
    const V Heart(-190,222,Summit+88);
    // The staves swell in one curve, and each hoop is rolled over its edge. People stand right
    // behind this one, so it is rounder than most.
    constexpr int Around=28;
    Turned(Drum,Heart,V::ForwardVector,{{-49,51.2,Coral},{-33,55.7,Coral},{-14,58.7,Coral},{14,58.7,Coral},{33,55.7,Coral},{49,51.2,Coral}},Around);
    for(int S:{-1,1})
    {
        const V Out(S,0,0);
        Turned(Drum,Heart+Out*51.,Out,{{-3.4,50,Gilt},{-1.6,53,Gilt},{1.8,53,Gilt},{3.3,48.4,Gilt}},Around);
        Disc(Drum,Heart+Out*54.6,Out,49,Pearl,Around);
        for(int J=0;J<3;++J)
        {
            const double A=J*UE_DOUBLE_TWO_PI/3.+.4;
            Disc(Drum,Heart+Out*55.2+V(0,cos(A),sin(A))*17.,Out,11,Foam,12);
        }
        Spar(Drum,Heart+V(S*40.,-50,-48),Heart+V(S*40.,50,-48),6,8,Gilt);
    }
    // Coral edging where the deck sails past the plaster.
    B.Box(Decks[0],V(-39,-225,709),V(3,225,8),Coral);
    B.Box(Decks[1],V(-39,225,709),V(3,225,8),Coral);
    B.Box(Decks[0],V(-307,-451,709),V(267,3,8),Coral);
    B.Box(Decks[1],V(-307,451,709),V(267,3,8),Coral);
    B.Box(Decks[2],V(-697,-451,709),V(123,3,8),Coral);
    B.Box(Decks[3],V(-697,451,709),V(123,3,8),Coral);
    B.Box(Decks[2],V(-821,-100,709),V(3,350,8),Coral);
    B.Box(Decks[3],V(-821,350,709),V(3,100,8),Coral);
    for(int K=0;K<2;++K)
    {
        const double Y=K?120.:-120.;
        Lamp(Decks[K],V(-330,Y,701),25,23);
        Halo(Decks[K],V(-330,Y,699.5),110,Honeyed);
    }
    // The gap in the seaward rail is a way out, so it wears the swell.
    Swell(Decks[1],V(-315,446,Summit+.9),V(-1,0,0),80,V(0,-1,0),20);
}

// A small gable riding on the lower eave. The slopes sink into the main
// tiles, which gives a clean valley without cutting either surface.
void FMason::Dormer(int Id,double Y)
{
    for(int S:{-1,1})
    {
        const FEave E{V(26,Y,496),S*Quarter,86,86,132,128,0,.25};
        Bear(Id,E,-86,86);
        Shingle(Id,E,{-86,86},{-86,86},3,2,LagoonGlaze,FoamGlaze,ETrim::Tiles);
    }
    if(!Ornate)return;
    const V Verge[]={V(113,Y-134,361),V(113,Y,489),V(113,Y+134,361)};
    const V Fillet[]={V(116,Y-134,367),V(116,Y,495),V(116,Y+134,367)};
    Bent(Id,Verge,V::ForwardVector,3.4,9,Coral);
    Bent(Id,Fillet,V::ForwardVector,2.2,2.6,Gilt);
    // The gable sits right behind its bargeboards, so no open tile shows.
    Wedge(Id,V(107,Y-125,372),V(107,Y+125,372),V(107,Y,484),Pearl);
    Swell(Id,V(108.4,Y,382),V::RightVector,42,V::UpVector,16);
    Boss(Id,V(108.8,Y,446),V::ForwardVector,13,2.4,Moon,16);
    // The wall and the gold boss close the two ends of the ridge.
    const V Comb[]={V(-61,Y,501),V(118,Y,501)};
    Ridge(Id,Comb,9,Foam,9);
    Boss(Id,V(119,Y,501),V::ForwardVector,13,3,Gilt,14);
}

void FMason::Skirts()
{
    // Lower ring, over the ground storey. Each piece carries the dark frieze
    // that closes the gap between the wall head and its soffit.
    const FEave Front{V(-60,0,452),0,430,650,210,97,34,.28};
    const FEave Rear{V(-800,0,452),About,430,650,210,97,34,.28};
    const FEave Left{V(-430,-430,452),-Quarter,370,580,220,97,34,.28};
    const FEave Right{V(-430,430,452),Quarter,370,580,220,97,34,.28};
    // Coral boards finish the two cut ends either side of the bridge.
    auto Board=[&](int Id,double Along)
    {
        if(!Ornate)return;
        V Line[4];
        for(int M=0;M<4;++M)Line[M]=Left.At(Along,M/3.,-5);
        Bent(Id,Line,V::ForwardVector,3,12,Coral);
    };
    // Slopes widen towards the lip. One plate cannot follow that, so a short
    // second plate fills the flare and nobody drops through visible tiles.
    constexpr double Flare=.62;
    for(int K=0;K<2;++K)
    {
        const int S=K?1:-1;
        const int Id=B.Panel(EPart::Roof);
        B.RestOn(Id,K?GroundFR:GroundFL);
        Bear(Id,Front,K?0:-490,K?490:0);
        Bear(Id,Front,K?490:-600,K?600:-490,Flare);
        Hip(Id,Front,S,.4,54);
        B.Solid(Id,V(25,S*270.,366),V(15,270,26),Ebony);
        Shingle(Id,Front,K?FVector2D(0,430):FVector2D(-430,0),K?FVector2D(0,650):FVector2D(-650,0),
                10,3,LagoonGlaze,FoamGlaze,ETrim::Rafters,.46);
        Dormer(Id,S*300.);
        if(K)continue;
        // The left eave opens for the bridge, leaving this corner piece.
        Bear(Id,Left,354,440);
        Bear(Id,Left,440,530,Flare);
        B.Solid(Id,V(-33,-525,366),V(43,15,26),Ebony);
        Shingle(Id,Left,{354,370},{354,580},4,3,LagoonGlaze,FoamGlaze,ETrim::Rafters,.46);
        Board(Id,357);
    }
    const int West=B.Panel(EPart::Roof);
    B.RestOn(West,GroundLB);
    Bear(West,Left,-430,86);
    Bear(West,Left,-530,-430,Flare);
    B.Solid(West,V(-607,-525,366),V(263,15,26),Ebony);
    Shingle(West,Left,{-370,86},{-580,86},10,3,LagoonGlaze,FoamGlaze,ETrim::Rafters,.46);
    Board(West,83);
    const int East=B.Panel(EPart::Roof);
    B.RestOn(East,GroundRB);
    B.RestOn(East,GroundRF);
    Bear(East,Right,-430,430);
    for(int S:{-1,1})Bear(East,Right,S*480-50,S*480+50,Flare);
    B.Solid(East,V(-430,525,366),V(440,15,26),Ebony);
    Shingle(East,Right,{-370,370},{-580,580},17,3,LagoonGlaze,FoamGlaze,ETrim::Rafters,.46);
    const int Seaward=B.Panel(EPart::Roof);
    B.RestOn(Seaward,GroundBL);
    B.RestOn(Seaward,GroundBR);
    Bear(Seaward,Rear,-490,490);
    for(int S:{-1,1})
    {
        Bear(Seaward,Rear,S*545-55,S*545+55,Flare);
        Hip(Seaward,Rear,S,.4,54);
    }
    B.Solid(Seaward,V(-885,0,366),V(15,540,26),Ebony);
    Shingle(Seaward,Rear,{-430,430},{-650,650},19,3,LagoonGlaze,FoamGlaze,ETrim::Rafters,.46);

    // Upper ring, tucked under the terrace. Steeper, shorter and paler.
    const C Shoal=FMath::Lerp(LagoonGlaze,FoamGlaze,.35f);
    for(int K=0;K<4;++K)
    {
        const bool Broad=K%2==0;
        const double Turn=K*Quarter,Near=Broad?430.:370.;
        const V Head=V(-430,0,696)+FQuat(V::UpVector,Turn).RotateVector(V(Broad?370:430,0,0));
        const FEave E{Head,Turn,Near,Near+135,135,70,28,.22};
        const int Id=B.Panel(EPart::Roof);
        const int Under[4][2]={{UpperFL,UpperFR},{UpperRB,UpperRF},{UpperBL,UpperBR},{UpperL,UpperFL}};
        for(int Post:Under[K])B.RestOn(Id,Post);
        Bear(Id,E,-Near-48,Near+48);
        if(Broad)for(int S:{-1,1})Hip(Id,E,S,.4,34);
        Shingle(Id,E,{-Near,Near},{-Near-135,Near+135},Broad?16:14,2,Shoal,FoamGlaze,ETrim::Rafters,.04);
    }
}

// A hipped lower roof with a steep gable riding above it. Both pitches share
// one falling curve, so ribs run unbroken from the ridge to the lip.
void FMason::GreatRoof()
{
    const C Shoal=FMath::Lerp(LagoonGlaze,FoamGlaze,.42f);
    const FPaint Coffer(0x1c5a70,.7);
    int Slope[2]={};
    for(int K=0;K<2;++K)
    {
        const double S=K?-1.:1.,Turn=K?About:0.;
        const int Id=Slope[K]=B.Panel(EPart::Roof);
        if(K)B.RestOn(Id,Bays[2]);
        else for(int J:{0,1})B.RestOn(Id,Bays[J]);
        const FEave High{V(-430,0,1290),Turn,372,372,250,184.6,0,.151};
        const FEave Low{V(-430+S*250.,0,1105.4),Turn,372,560,230,120.4,44,.197};
        Bear(Id,High,-372,372);
        Bear(Id,Low,-425,425);
        for(int J:{-1,1})Hip(Id,Low,J,.3,60);
        B.Solid(Id,V(-430+S*354.,0,984),V(11,397,16),Ebony);
        B.Solid(Id,V(-430+S*186.5,0,1004),V(186.5,433,4),Coffer);
        Shingle(Id,High,{-372,372},{-372,372},14,3,LagoonGlaze,Shoal,ETrim::Tiles);
        Shingle(Id,Low,{-372,372},{-560,560},14,3,Shoal,FoamGlaze,ETrim::Rafters,.36);
        if(!Ornate)continue;
        B.Box(Id,V(-430+S*370.,0,1019),V(3,433,15),Pearl);
        for(int J=-2;J<=2;++J)B.Box(Id,V(-430+S*186.5,J*160.,998),V(186,3,3),Gilt);
        for(int J=0;J<2;++J)B.Box(Id,V(-430+S*(110.+J*150.),0,998),V(3,432,3),Gilt);
        for(int J:{-1,1})
        {
            Lamp(Id,V(-430+S*358.,J*205.,969),4,17);
            const double U=.9;
            Lamp(Id,Low.At(J*FMath::Lerp(Low.Near,Low.Far,U),U,-15),5,15);
        }
    }
    for(int K=0;K<2;++K)
    {
        const double S=K?1.:-1.;
        const int Id=B.Panel(EPart::Roof);
        B.RestOn(Id,Bays[K]);
        B.RestOn(Id,Bays[2]);
        const FEave End{V(-430,S*372.,1105.4),S*Quarter,250,480,188,120.4,44,.197};
        Bear(Id,End,-300,300);
        for(int J:{-1,1})Bear(Id,End,J*350-50,J*350+50,.55);
        B.Solid(Id,V(-430,S*414.,984),V(337,11,16),Ebony);
        B.Block(Id,V(-430,S*336.,1158),V(118,6,56));
        Shingle(Id,End,{-250,250},{-480,480},12,3,Shoal,FoamGlaze,ETrim::Rafters,.3);
        if(!Ornate)continue;
        // The gable field repeats the hall screen. A pearl rises from swell.
        const V Out(0,S,0),Along(-S,0,0);
        Wedge(Id,V(-430+S*240.,S*342.,1098),V(-430-S*240.,S*342.,1098),V(-430,S*342.,1276),Pearl);
        B.Box(Id,V(-430,S*357.,1100),V(250,17,4),Ebony);
        // The frieze steps up behind the middle, where the soffit is higher.
        B.Box(Id,V(-430,S*436.,1019),V(373,3,15),Pearl);
        B.Box(Id,V(-430,S*436.,1040),V(334,3,12),Pearl);
        for(int J:{-1,1})Swell(Id,V(-430+J*98.,S*344.,1105),Along,50,V::UpVector,16);
        Swell(Id,V(-430,S*345.5,1105),Along,66,V::UpVector,16);
        Boss(Id,V(-430,S*344.,1204),Out,25,4,Moon,24);
        Ring(Id,V(-430,S*344.,1204),Out,28,3,Gilt,24);
        // One bargeboard from lip to lip, with a joint at every course of the tiles.
        const FEave Verge{V(-430,0,1290),0,372,372,250,184.6,0,.151};
        V Board[7],Fillet[7];
        for(int M=0;M<7;++M)
        {
            const double U=(M-3)/3.;
            Board[M]=V(-430+250.*U,S*376.,1284-Verge.Fall(FMath::Abs(U)));
            Fillet[M]=Board[M]+Out*4.+V(0,0,12);
        }
        Bent(Id,Board,Out,4,16,Coral);
        Bent(Id,Fillet,Out,2.4,3,Gilt);
        // Boarding under the overhang. The winding flips with the side, so it
        // faces down at both ends of the roof.
        const V Rim=Out*-2.-V(0,0,8),Field=Out*-36.-V(0,0,8);
        const V Lead=S>0?Rim:Field,Trail=S>0?Field:Rim;
        for(int M=0;M<6;++M)Patch(Id,Board[M]+Lead,Board[M+1]+Lead,Board[M+1]+Trail,Board[M]+Trail,Pearl);
    }
    const int Crown=B.Panel(EPart::Roof);
    for(int Id:Slope)B.RestOn(Crown,Id);
    B.Solid(Crown,V(-430,0,1298),V(15,384,22),Ebony);
    B.Block(Crown,V(-430,0,1396),V(30,60,74));
    for(int S:{-1,1})B.Block(Crown,V(-430,S*330.,1384),V(17,42,64));
    if(!Ornate)return;
    B.Box(Crown,V(-430,0,1301),V(17.4,385,6),Pearl);
    const V Comb[]={V(-430,-392,1322),V(-430,392,1322)};
    Ridge(Crown,Comb,11,Foam,12);
    for(int S:{-1,1})
    {
        // A pearl in a gold rim closes each end. The rim has a back as well, since
        // the glider sees it from over the middle of the roof.
        const V Out(0,S,0);
        Turned(Crown,V(-430,S*393.,1304),Out,{{-8,14,Gilt},{-2.4,28.2,Gilt},{-.6,29,Gilt},{.6,18.2,Gilt}},24);
        Boss(Crown,V(-430,S*394.,1304),Out,19,4,Shell,20);
        Leaper(Crown,S);
    }
    Crest(Crown);
}

// The pearl that names the castle, resting in a gold crescent. Broadside to
// the island and thick enough to hold its shape from the air.
void FMason::Crest(int Id)
{
    const V Heart(-430,0,1406),Fore=V::ForwardVector;
    auto& Mesh=B.Art(Id);
    Mesh.Globe(B.At(Heart-V(0,0,2.5)),V(57.),Moon,28);
    // The crescent is one casting between two true circles. On either face a rounded rim of bright
    // gold runs along both edges, and the field between them is sunk and of a deeper gold. All of
    // it is stoutest under the pearl and draws in towards the tips.
    constexpr int Steps=32;
    constexpr double Start=2.45,Stop=6.975;
    // One rim from the flank over its crest to the field: how far in from the edge and how far back
    // from the crest, by shares of its breadth, then how much it looks out of the edge and the face.
    static constexpr double Roll[][4]={{0.,.8,1.,.1},{.22,.2,.72,.7},{.55,0.,.05,1.},{1.,.42,-.5,.86}};
    const FPaint Coats[]={Toned(Gilt,.92),Gilt,Toned(Gilt,1.14),Toned(Lustre,.72)};
    constexpr int Parts=UE_ARRAY_COUNT(Roll),Cols=4*Parts;
    const int First=Mesh.P.Num();
    for(int K=0;K<=Steps;++K)
    {
        const double A=FMath::Lerp(Start,Stop,double(K)/Steps);
        const V Ray(0,cos(A),sin(A)),Outer=Heart+Ray*85.,Inner=Heart+Ray*71.+V(0,0,12);
        const double Wide=V::Distance(Outer,Inner),Rim=2.+.095*Wide,Deep=6.5+.095*Wide;
        const V In=(Inner-Outer)/Wide;
        for(int J=0;J<Cols;++J)
        {
            // Across the front from the outer edge to the inner one, and home across the back.
            const bool Back=J>=Cols/2;
            const int Place=Back?Cols-1-J:J,Part=FMath::Min(Place,2*Parts-1-Place);
            const bool Far=Place>=Parts;
            const double* At=Roll[Part];
            const V Edge=Far?Inner-In*(At[0]*Rim):Outer+In*(At[0]*Rim),Face=Fore*(Back?-1.:1.);
            const V Out=Ray*(Far?-At[2]:At[2])+Face*At[3];
            Mesh.Vertex(B.At(Edge+Face*(Deep-At[1]*Rim)),B.Heading.RotateVector(Out.GetSafeNormal()),Coats[Part]);
        }
        if(!K)continue;
        for(int J=0;J<Cols;++J)
        {
            const int Low=First+(K-1)*Cols+J,Next=First+(K-1)*Cols+(J+1)%Cols;
            Mesh.Tri(Low,Next+Cols,Low+Cols);
            Mesh.Tri(Low,Next,Next+Cols);
        }
    }
    // A gold ball closes each tip.
    for(double A:{Start,Stop})Mesh.Globe(B.At(Heart+V(0,cos(A)*79.,5.+sin(A)*79.)),V(11.),Gilt,12);
    for(int J:{-1,1})
    {
        // Every band of a swell is flat, but it is lit as a roll of its own, and the middle as a pearl.
        // Its bands are lathes, which lay their vertices in pairs, the outer edge and then the inner.
        constexpr int Around=16;
        constexpr double Full=44.,Eased=1.2;
        const double Half=13.+J;
        const V Hub=Heart+V(0,J*72.,-84);
        for(int S:{-1,1})
        {
            const V Middle=Hub+V(S*Half,0,0),Spot=B.At(Middle);
            const int Edge=Mesh.P.Num();
            Swell(Id,Middle,V(0,S,0),Full-Eased,V::UpVector,Around);
            for(int K=Edge;K<Mesh.P.Num();++K)
                Mesh.N[K]=(Mesh.N[K]+(Mesh.P[K]-Spot).GetSafeNormal()*((K-Edge)%2?-.5:.6)).GetSafeNormal();
        }
        // Roofed over from face to face, or a swell would be two sheets from above. The roof rounds
        // off into both of them.
        Drape(Id,3,Around,V::UpVector,[&](int Row,int K)
        {
            const bool Brow=Row%3==0;
            const double A=K*UE_DOUBLE_PI/Around,R=Brow?Full-Eased:Full,X=Brow?Half:Half-Eased;
            return Hub+V(Row<2?-X:X,cos(A)*R,sin(A)*R);
        },[](int){return Foam;});
    }
}

// A gold dolphin-carp standing on its chin at each end of the ridge, tail
// high and turned to face the pearl.
void FMason::Leaper(int Id,double Side)
{
    const V Foot(-430,Side*330.,1320),Abeam=V::ForwardVector;
    auto Spine=[&](double T)
    {
        return Foot+V(0,Side*(-44.+90.*T-22.*sin(T*UE_DOUBLE_PI)),24.+112.*FMath::Pow(T,1.2));
    };
    // Half its girth at every twelfth of the way up. A tooth of the fin takes two of them.
    constexpr double Girth[]={19.,21.9,24.,24.1,23.,21.3,19.,16.5,14.,11.7,9.5,7.7,6.};
    constexpr int Cuts=UE_ARRAY_COUNT(Girth)-1,Bands=Cuts/2,Sides=16;
    auto Stout=[&](double T)
    {
        const double At=FMath::Clamp(T,0.,1.)*Cuts;
        const int K=FMath::Min(int(At),Cuts-1);
        return FMath::Lerp(Girth[K],Girth[K+1],At-K);
    };
    auto& Mesh=B.Art(Id);
    // One ring of skin, square to the way it grows.
    auto Girdle=[&](V At,V Ahead,double Wide,double Deep,const FPaint& Paint,int Around)
    {
        const V Rise=(Ahead^Abeam).GetSafeNormal();
        for(int K=0;K<Around;++K)
        {
            const double A=-K*UE_DOUBLE_TWO_PI/Around;
            Mesh.Vertex(B.At(At+Abeam*(cos(A)*Wide)+Rise*(sin(A)*Deep)),V::UpVector,Paint);
        }
    };
    // A ring of scales. Every second corner is pushed on by Point and the others back, and the next
    // ring has them the other way round, so a scale lies over the gap between two. Proud is how far
    // it stands off the body, by shares of what suits the girth there.
    auto Scales=[&](double T,double Point,int Odd,double Proud,const FPaint& Paint)
    {
        for(int K=0;K<Sides;++K)
        {
            const double Here=T+((K+Odd)%2?Point:-Point),A=-K*UE_DOUBLE_TWO_PI/Sides;
            const V Rise=((Spine(FMath::Min(Here+.06,1.))-Spine(FMath::Max(Here-.06,0.)))^Abeam).GetSafeNormal();
            const double Lean=Stout(Here),Reach=Lean+Proud*(.055*Lean+.15);
            Mesh.Vertex(B.At(Spine(Here)+Abeam*(cos(A)*Reach)+Rise*(sin(A)*Reach)),V::UpVector,Paint);
        }
    };
    // The body is a single skin from the throat, which is closed, to the root of the tail. A row of
    // scales is darkest where it comes out from under the last one, and brightest along its free
    // edge, which stands clear of the next. Here is where each row ends and how long its points are.
    static constexpr double Hems[][2]={{.17,.046},{.34,.037},{.5,.027},{.65,.018},{.79,.012}};
    constexpr int Rows=UE_ARRAY_COUNT(Hems);
    const FPaint Root=Toned(Lustre,.5),Middle(FMath::Lerp(Lustre.Color,Gilt.Color,.5f),.36f,.45f),Free=Toned(Gilt,1.12);
    const V Stand=(Spine(1./Cuts)-Spine(0)).GetSafeNormal(),Leap=(Spine(1)-Spine(1.-1./Cuts)).GetSafeNormal();
    const int Body=Mesh.P.Num();
    Girdle(Spine(0)-Stand*9.5,Stand,0,0,Gilt,Sides);
    Girdle(Spine(0)-Stand*6.5,Stand,13.5,13.5,Gilt,Sides);
    for(int Row=0;Row<=Rows;++Row)
    {
        const bool Opens=Row>0,Ends=Row<Rows;
        const double Low=Opens?Hems[Row-1][0]:0.,High=Ends?Hems[Row][0]:1.;
        Scales(Low,Opens?Hems[Row-1][1]:0.,Row+1,Opens?-.35:0.,Opens?Root:Gilt);
        Scales(.5*(Low+High),0.,0,.35,Middle);
        Scales(High,Ends?Hems[Row][1]:0.,Row,Ends?1.:0.,Ends?Free:Gilt);
    }
    Girdle(Spine(1)+Leap*4.,Leap,0,0,Lustre,Sides);
    Knit(Mesh,Body,Sides,true);

    // The head looks along the ridge, with lips rolled round an open mouth.
    const V Head=Spine(0)-V(0,Side*7.,2),Look(0,-Side,0);
    constexpr double Face[][2]={{-23.,0.},{-16.5,.7},{-6.,.965},{6.,.975},{14.5,.8},{19.8,.58},{22.6,.46},{22.8,.34},{19.5,0.}};
    constexpr int Cheeks=12;
    const int Nape=Mesh.P.Num();
    for(const auto& Cut:Face)
        Girdle(Head+Look*Cut[0],Look,18.*Cut[1],17.*Cut[1],Cut[0]>0. && Cut[1]<=0.?Madder:Gilt,Cheeks);
    Knit(Mesh,Nape,Cheeks,true);
    for(int S:{-1,1})
    {
        Mesh.Globe(B.At(Head+V(S*15.,-Side*6.,9)),V(5.5),Moon,10);
        Petal(Id,Spine(.32)+V(S*14.,0,-2),Spine(.32)+V(S*46.,Side*17.,21),V::UpVector,{8.,9.6},.4,Lustre);
    }

    // The saw-tooth fin up the outside of the back. Every tooth is full below and
    // hollow above, and thickest in the middle of its root.
    constexpr int Teeth=Bands-1,Nicks=5;
    for(int S:{-1,1})Drape(Id,1,Teeth*Nicks,V(S,0,0),[&](int J,int K)
    {
        const int Tooth=FMath::Min(K/Nicks,Teeth-1),Nick=K-Tooth*Nicks;
        const V Back(0,Side,0),From=Spine(double(Tooth)/Bands),To=Spine((Tooth+1.)/Bands);
        const V Low=From+Back*(Girth[2*Tooth]*.8),High=To+Back*(Girth[2*Tooth+2]*.8);
        const double T=double(Nick)/Nicks;
        if(!J)return FMath::Lerp(Low,High,T)+V(S*2.6*sin(T*UE_DOUBLE_PI),0,0);
        const V Tip=(From+To)*.5+Back*(Girth[2*Tooth]+15.)+V(0,0,9);
        const V Under=(Low+Tip)*.5,Over=(Tip+High)*.5;
        const bool Out=Nick<4;
        const double Run=Out?Nick/3.:(Nick-3)/2.;
        const V Start=Out?Low:Tip,Stop=Out?Tip:High;
        const V Bow=Out?Under+(Under-High).GetSafeNormal()*5.:Over+(Low-Over).GetSafeNormal()*4.;
        return FMath::Lerp(FMath::Lerp(Start,Bow,Run),FMath::Lerp(Bow,Stop,Run),Run);
    },[](int){return Coral;});
    // Four blades of tail, spread broadside to the island.
    const V Tail=Spine(1);
    for(int K=0;K<4;++K)
    {
        const double A=.35+K*.62;
        const V Blade(0,Side*cos(A),sin(A)),Edge(0,-Side*sin(A),cos(A));
        Petal(Id,Tail-V(0,0,3),Tail+Blade*(51.+4.*(K%2)),Edge,{1.6,11.},.74,K%2?Lustre:Gilt);
    }
}

// The moon turret. A battered stone base holds an open lookout under a rose
// tent roof, the one warm roof among the seafoam.
void FMason::Turret()
{
    auto Rampart=[&](V Foot,double Turn,double Wide)
    {
        const int Id=B.Panel(EPart::Masonry);
        const FFacade F(Foot,Turn);
        B.Solid(Id,F(0,0,160),V(13,Wide,180),Mortar,F.Q);
        if(!Ornate)return Id;
        // Courses shrink and step back as they climb.
        constexpr double Bed[]={-6.,70.,140.,206.,268.,326.},Proud[]={11.,8.,5.5,3.5,2.};
        const int Stones=FMath::Max(1,FMath::RoundToInt(Wide/40.));
        const double Span=2.*Wide/Stones;
        for(int Row=0;Row<5;++Row)for(int J=0;J<=Stones;++J)
        {
            const double Shift=.5*(Row%2);
            const double Left=FMath::Max(-Wide,-Wide+Span*(J-Shift)),Right=FMath::Min(Wide,-Wide+Span*(J+1.-Shift));
            if(Right-Left<9.)continue;
            B.Box(Id,F(13,(Left+Right)*.5,(Bed[Row]+Bed[Row+1])*.5),
                  V(Proud[Row]+(J*3+Row)%2,(Right-Left)*.5-1.4,(Bed[Row+1]-Bed[Row])*.5-1.4),Ashlar[(J+Row*2)%3],F.Q);
        }
        B.Box(Id,F(1,0,333),V(17,Wide+.6,6.5),Ebony,F.Q);
        B.Box(Id,F(-14,0,163),V(1.6,Wide,162),Pearl,F.Q);
        B.Box(Id,F(-14.6,0,44),V(1.6,Wide,44),Cedar,F.Q);
        B.Box(Id,F(-15.4,0,90),V(3,Wide,4),Ebony,F.Q);
        return Id;
    };
    const int JambA=Rampart(V(-63,-1200,0),0,40);
    const int JambB=Rampart(V(-63,-890,0),0,40);
    const int Back=Rampart(V(-437,-1045,0),About,195);
    const int Outer=Rampart(V(-250,-1227,0),-Quarter,174);
    TurretRight=Rampart(V(-250,-863,0),Quarter,174);
    const int Door=B.Panel(EPart::Timber);
    Header(Door,FFacade(V(-63,-1045,0),0),115,250,340);
    B.RestOn(Door,JambA);
    B.RestOn(Door,JambB);

    TurretFloor=B.Panel(EPart::Floor);
    Slab(TurretFloor,V(-466,-1256,340),V(-34,-850,Upper),Umber,2);
    for(int Id:{Back,Outer,TurretRight})B.RestOn(TurretFloor,Id);
    auto Post=[&](int Id,double X,double Y)
    {
        B.Solid(Id,V(X,Y,Upper+134),V(14,14,134),Coral);
        if(!Ornate)return;
        B.Box(Id,V(X,Y,Upper+7),V(18,18,7),Ebony);
        for(double Z:{112.,228.})B.Box(Id,V(X,Y,Upper+Z),V(15.4,15.4,3.6),Gilt);
    };
    const int Fore=B.Panel(EPart::Timber);
    Rail(Fore,V(-58,-1050,Upper),0,168,98);
    Post(Fore,-66,-1232);
    Post(Fore,-66,-868);
    const int Aft=B.Panel(EPart::Timber);
    Rail(Aft,V(-442,-1050,Upper),0,168,98);
    Rail(Aft,V(-382,-858,Upper),Quarter,38,98);
    Post(Aft,-434,-1232);
    Post(Aft,-434,-868);
    const int Side=B.Panel(EPart::Timber);
    Rail(Side,V(-250,-1242,Upper),-Quarter,170,98);
    for(int Id:{Fore,Aft,Side})B.RestOn(Id,TurretFloor);

    // Two half roofs, each an L of two slopes with its own beams.
    const V Apex(-250,-1045,852);
    int Tent[2]={};
    for(int K=0;K<4;++K)
    {
        const FEave E{Apex,K*Quarter,14,270,270,214,40,.3};
        if(K%2==0)
        {
            const int Id=Tent[K/2]=B.Panel(EPart::Roof);
            B.RestOn(Id,Fore);
            B.RestOn(Id,Aft);
            for(int S:{-1,1})Hip(Id,E,S,.36,44);
            const double S=K?-1.:1.;
            B.Solid(Id,V(-250+S*184.,-1050,617),V(10,168,11),Ebony);
            B.Solid(Id,V(-250,-1050+S*182.,617),V(170,10,11),Ebony);
        }
        const int Id=Tent[K/2];
        Bear(Id,E,-160,160,.42,1.);
        Shingle(Id,E,{-14,14},{-270,270},9,4,RoseGlaze,PeachGlaze,ETrim::Rafters,.64);
    }
    B.Block(Tent[0],V(-250,-1045,790),V(52,52,48));
    B.Solid(Tent[0],V(-250,-1050,632),V(196,196,4),FPaint(0x1c5a70,.7));
    if(!Ornate)return;
    for(int K=0;K<2;++K)
    {
        const double S=K?-1.:1.;
        B.Box(Tent[K],V(-250+S*197.,-1050,656),V(3,200,22),Pearl);
        B.Box(Tent[K],V(-250,-1050+S*197.,656),V(200,3,22),Pearl);
    }
    B.Box(TurretFloor,V(-33,-1053,349),V(3,203,8),Coral);
    B.Box(TurretFloor,V(-467,-1053,349),V(3,203,8),Coral);
    B.Box(TurretFloor,V(-250,-1257,349),V(217,3,8),Coral);
    // The finial stands at eye level from the lantern terrace. A skirt with a rolled
    // hem draws in to a neck and opens into the cup that holds the moon.
    Turned(Tent[0],Apex,V::UpVector,{{-36.5,47.6,Gilt},{-34,50.4,Gilt},{-30.5,46.9,Gilt},{-12,33.2,Gilt},{4,21.8,Gilt},
        {13,16.8,Gilt},{20,19.8,Gilt},{26,25.4,Gilt},{28.6,24.4,Gilt},{27.6,13,Gilt}},20);
    B.Art(Tent[0]).Globe(B.At(Apex+V(0,0,47)),V(25.),Moon,18);
    Turned(Tent[0],Apex,V::UpVector,{{69,7,Gilt},{74.5,3.4,Gilt},{149.5,2.4,Gilt},{152.5,4.3,Gilt},{157,0,Gilt}},8);
    // One long ripple runs down the pennant and dies out at its tip. Its middle fills a
    // little, both edges are deeper in colour, and two ties hold it to the pole.
    const FPaint Hemmed(FMath::Lerp(Coral.Color,Madder.Color,.45f),.5f);
    for(int S:{-1,1})Drape(Tent[0],2,8,V(S,0,0),[&](int J,int K)
    {
        const double T=K/8.,Edge=J-1.;
        const double Fill=2.6*(1.-Edge*Edge)*sin(T*UE_DOUBLE_PI);
        return Apex+V(6.*T+5.*sin(T*UE_DOUBLE_TWO_PI)+Fill,2.+102.*T,129.-T+21.*Edge*(1.-T));
    },[&](int J){return J==1?Coral:Hemmed;});
    for(double Z:{111.,146.})
    {
        const double Pole=FMath::Lerp(3.4,2.4,(Z-74.5)/75.);
        Turned(Tent[0],Apex+V(0,0,Z),V::UpVector,{{-1.8,Pole+.1,Pearl},{0,Pole+.8,Pearl},{1.8,Pole+.1,Pearl}},8);
    }
    Lamp(Tent[0],V(-112,-1196,629),4,17);
    Lamp(TurretFloor,V(-142,-1180,328),7,18);
    // Glass net floats strung along the inner wall. Each hangs straight down from a peg of
    // its own, with a rope round its waist and a knot over its crown.
    for(int J=0;J<5;++J)
    {
        const V Hook(-350+J*50.,-1211,252-9.*(J%2)-14.*(J==2)),Buoy=Hook+V(0,17,-34);
        Dowel(Outer,Hook-V(0,2,0),Hook+V(0,19.5,0),{1.8,1.5},Ebony,8,true);
        Dowel(Outer,Hook+V(0,17,0),Buoy+V(0,0,16),{.8,.8},Smoked,6);
        B.Art(Outer).Globe(B.At(Buoy),V(15.),J%2?Foam:FPaint(0x2f93b4,.2,.15,.12),14);
        Turned(Outer,Buoy,V::UpVector,{{-1.3,14.6,Smoked},{0,16,Smoked},{1.3,14.6,Smoked}},14);
        Turned(Outer,Buoy,V::UpVector,{{12.4,7.8,Smoked},{14,7,Smoked},{16.2,2.8,Smoked},{18.4,.7,Smoked}},8);
    }
}

// The upper bridge, and the open flight that climbs to it from the court.
void FMason::Bridge()
{
    Landing=B.Panel(EPart::Floor);
    Slab(Landing,V(-344,-850,340),V(-76,-516,Upper),Honeyed,2);
    B.RestOn(Landing,GroundLF);
    B.RestOn(Landing,TurretRight);
    const int Rear=B.Panel(EPart::Timber);
    Rail(Rear,V(-336,-640,Upper),0,210,95);
    B.RestOn(Rear,Landing);
    const int Fore=B.Panel(EPart::Timber);
    Rail(Fore,V(-84,-539,Upper),0,109,95);
    B.RestOn(Fore,Landing);

    const int Flight=B.Stairs(V(424,-752,0),About,500,360,176,Flag,Mortar);
    const FQuat Incline=FQuat(V::UpVector,About)*FQuat(V::RightVector,-FMath::Atan2(360.,500.));
    for(int S:{-1,1})
    {
        B.Solid(Flight,V(174,-752+S*95.,180)+Incline.GetAxisZ()*17.,V(308,6,26),Coral,Incline);
        // These posts stand where the flight is already too low to walk under,
        // so the covered lane beneath the bridge stays open at full width.
        B.Solid(Flight,V(150,-752+S*78.,82),V(9,9,88),Ebony);
        B.Solid(Flight,V(438,-752+S*96.,36),V(10,10,44),Ebony);
        if(!Ornate)continue;
        B.Art(Flight).Globe(B.At(V(438,-752+S*96.,91)),V(12.),Gilt,12);
        Spar(Flight,V(430,-752+S*95.,48),V(-74,-752+S*95.,411),7.4,3,Gilt);
    }
    if(!Ornate)return;
    // Tiled risers part the steps from the court. The same carp climbs them,
    // and the same cloth turns in at the door.
    const FClimb Open(V(424,-752,0),About,500,360);
    Falls(Flight,Open,88,Flag,Trodden,Damp);
    Koi(Flight,Open.Carp(5,11,0,60,8),Gilt,Coral);
    constexpr double Z=Upper+.9;
    Runner(Landing,{V(-80,-752,Z),V(-207,-752,Z),V(-207,-518,Z)},44,Coral,Faded);
    // Bowed ribs spring from wall to wall and stay above a runner's head.
    for(double X:{-326.,-94.})
    {
        constexpr int Links=14;
        V Bow[Links+1];
        for(int K=0;K<=Links;++K)
        {
            const double U=double(K)/Links;
            Bow[K]=V(X,FMath::Lerp(-541.,-849.,U),262+240.*U*(1.-U));
        }
        Bent(Landing,Bow,V::ForwardVector,7,9,Coral);
    }
    const V Stand[]={{-336,-742,455},{-84,-642,455}};
    for(int K=0;K<2;++K)
    {
        const int Id=K?Fore:Rear;
        const double Lean=K?1.:-1.;
        // The post stands in a gilt shoe on the rail and ends in a button above its arm.
        Dowel(Id,Stand[K]-V(0,0,1),Stand[K]+V(0,0,139),{5.,4.2},Ebony,12);
        Turned(Id,Stand[K],V::UpVector,{{.6,7.6,Gilt},{2.6,7.8,Gilt},{5,6.4,Gilt},{8.4,5.4,Gilt},{12,5,Gilt}},12);
        Turned(Id,Stand[K],V::UpVector,{{136.6,4.1,Gilt},{137.4,5.6,Gilt},{140.4,5.8,Gilt},{143.6,3.6,Gilt},{145,0,Gilt}},12);
        Arm(Id,Stand[K]+V(0,0,132),V(Lean,0,0),34,{2.9,2.4},{3.4,-23},18);
        Lamp(Id,Stand[K]+V(Lean*31.,0,131),5,18);
    }
}

// Two pillars, a roofed lintel and a pair of leaves standing open.
void FMason::Gate()
{
    const int Roof=B.Panel(EPart::Roof);
    for(int K=0;K<2;++K)
    {
        const double S=K?1.:-1.;
        const int Pillar=B.Panel(EPart::Timber);
        B.Solid(Pillar,V(980,S*186.,139),V(22,22,159),Coral);
        B.RestOn(Roof,Pillar);
        const int Leaf=B.Panel(EPart::Timber);
        B.Solid(Leaf,V(879,S*166.,132),V(77,5,126),Cedar);
        B.RestOn(Leaf,Pillar);
        if(!Ornate)continue;
        B.Box(Pillar,V(980,S*186.,10),V(30,30,14),Ashlar[1]);
        for(double Z:{36.,272.})B.Box(Pillar,V(980,S*186.,Z),V(23.6,23.6,5),Gilt);
        for(double Z:{48.,132.,216.})
        {
            B.Box(Leaf,V(879,S*166.,Z),V(77.6,6.4,6),Ebony);
            Dowel(Leaf,V(949,S*166.,Z),V(972,S*170.,Z),{3.4,3.4},Gilt,9);
        }
        // Half a pearl on each leaf, whole when the gate is shut. Both the pearl and its gold rim
        // lie flat on the board, but they are lit as if they were round.
        auto& Board=B.Art(Leaf);
        for(int J:{-1,1})
        {
            const FQuat Q=B.Turn(FRotationMatrix::MakeFromZX(V(0,J,0),V::UpVector).ToQuat());
            const double From=J>0?0.:UE_DOUBLE_PI;
            const V Hub=B.At(V(802.6,S*166.+J*6.9,132));
            const int First=Board.P.Num();
            Board.Lathe(Hub,0,0,52,0,Shell,14,From,From+UE_DOUBLE_PI,Q);
            const int Rim=Board.P.Num();
            Board.Lathe(B.At(V(802.6,S*166.+J*7.2,132)),0,0,60,52,Gilt,14,From,From+UE_DOUBLE_PI,Q);
            // A lathe lays its vertices in pairs, the outer edge and then the inner one.
            for(int Spot=First;Spot<Board.P.Num();++Spot)
            {
                const double Roll=(Spot-First)%2==0?.9:Spot<Rim?0.:-.9;
                Board.N[Spot]=(Board.N[Spot]+(Board.P[Spot]-Hub).GetSafeNormal()*Roll).GetSafeNormal();
            }
        }
    }
    B.Solid(Roof,V(980,0,318),V(17,268,20),Coral);
    for(int K=0;K<2;++K)
    {
        const FEave E{V(980,0,456),K*About,306,306,128,70,16,.2};
        Bear(Roof,E,-306,306);
        Shingle(Roof,E,{-306,306},{-306,306},9,2,LagoonGlaze,FoamGlaze,ETrim::Rafters,0.);
    }
    if(!Ornate)return;
    B.Box(Roof,V(980,0,357),V(11,248,8),Ebony);
    for(int J=-1;J<=1;++J)B.Box(Roof,V(980,J*204.,392),V(9,9,52),Ebony);
    for(int S:{-1,1})
    {
        const V Out(0,S,0);
        Boss(Roof,V(980,S*268.6,318),Out,15,3,Gilt,14);
        Wedge(Roof,V(980+S*96.,S*286.,389),V(980-S*96.,S*286.,389),V(980,S*286.,446),Pearl);
        const V Verge[]={V(849,S*309.,394),V(980,S*309.,449),V(1111,S*309.,394)};
        Bent(Roof,Verge,Out,3.6,13,Coral);
        Boss(Roof,V(980,S*317.,464),Out,16,4,Gilt,16);
        Lamp(Roof,V(980,S*116.,299),4,20);
    }
    const V Comb[]={V(980,-316,464),V(980,316,464)};
    Ridge(Roof,Comb,11,Foam,12);
    // A bell with a rolled hem sits astride the ridge. It is closed below, because
    // everyone who walks in looks up at it.
    Turned(Roof,V(980,0,470),V::UpVector,{{-3,11,Gilt},{-1.4,23.4,Gilt},{1.2,24.2,Gilt},{9.5,16.2,Gilt},{15.5,16.8,Gilt},{17.6,14.6,Gilt}},16);
    B.Art(Roof).Globe(B.At(V(980,0,503)),V(22.),Moon,18);
}

// Battlements face the island. The stone course is low enough to fire over
// and the plaster merlons hide a standing player.
void FMason::Curtain()
{
    auto Masonwork=[&](int Id,const FFacade& F,double Wide,double Thick)
    {
        const int Stones=FMath::RoundToInt(Wide/43.);
        const double Span=2.*Wide/Stones;
        for(int Face:{-1,1})for(int Row=0;Row<2;++Row)for(int J=0;J<=Stones;++J)
        {
            const double Left=FMath::Max(-Wide,-Wide+Span*(J-.5*Row)),Right=FMath::Min(Wide,-Wide+Span*(J+1.-.5*Row));
            if(Right-Left<9.)continue;
            const int Cut=(J*7+Row*2+Face+1)%4;
            B.Box(Id,F(Face*Thick,(Left+Right)*.5,24.+47.*Row),V(2.6+Cut*.7,(Right-Left)*.5-1.4,22.2),Ashlar[Cut%3],F.Q);
        }
    };
    for(int K=0;K<2;++K)
    {
        const double S=K?1.:-1.;
        const int Base=B.Panel(EPart::Masonry);
        const FFacade F(V(980,S*616.,0),0);
        B.Solid(Base,F(0,0,42),V(24,408,62),Mortar);
        const int Merlons=B.Panel(EPart::Masonry);
        B.RestOn(Merlons,Base);
        for(int J=0;J<4;++J)
        {
            const V Foot(980,S*(284.+216.*J),104);
            B.Solid(Merlons,Foot+V(0,0,48.5),V(17,56,48.5),Pearl);
            if(!Ornate)continue;
            for(int Face:{-1,1})
            {
                const V Out(Face,0,0);
                B.Box(Merlons,Foot+V(Face*12.,0,96),V(17,63,3.4),Foam,FQuat(V::RightVector,Face*.46));
                Disc(Merlons,Foot+Out*17.6+V(0,0,50),Out,17,Gilt,J%2?14:4);
                Disc(Merlons,Foot+Out*18.4+V(0,0,50),Out,12.5,Ebony,J%2?14:4);
            }
            B.Rod(Merlons,Foot+V(0,-65,103),Foot+V(0,65,103),5.4,Foam,8);
        }
        if(Ornate)
        {
            Masonwork(Base,F,408,24);
            B.Box(Base,F(0,0,101),V(29,409,4.4),Flag);
        }
        Banner(Base,V(980,S*1004.,104),K?About:0.,452,K?Coral:Foam);
        // The returns are higher, tiled, and leave both flanks open.
        const double Reach=K?248.:178.;
        const FFacade G(V(956-Reach,S*1006.,0),S*Quarter);
        const int Return=B.Panel(EPart::Masonry);
        B.Solid(Return,G(0,0,92),V(15,Reach,112),Pearl,G.Q);
        B.Block(Return,G(0,0,212),V(31,Reach+4,13),G.Q);
        for(int Face:{-1,1})
        {
            const FEave E{G(0,0,226),S*Quarter+(Face>0?0.:About),Reach+4,Reach+4,42,22,8,.1};
            Shingle(Return,E,{-Reach-4,Reach+4},{-Reach-4,Reach+4},K?8:6,1,LagoonGlaze,FoamGlaze,ETrim::Lip,.2);
            if(!Ornate)continue;
            const V Out=G.Q.GetAxisX()*Face,Side=G.Q.GetAxisY()*Face;
            Disc(Return,G(Face*15.8,0,140),Out,43,Ebony,24);
            Ring(Return,G(Face*16.,0,140),Out,43,3.4,Gilt,24);
            Swell(Return,G(Face*16.6,0,121),Side,33);
            Disc(Return,G(Face*16.8,12*Face,163),Out,8,Moon,12);
        }
        if(!Ornate)continue;
        Masonwork(Return,G,Reach,15);
        B.Rod(Return,G(0,-Reach-7,232),G(0,Reach+7,232),7,Foam,10);
        // Both ends of the little roof are in plain view, so both are closed.
        for(int J:{-1,1})
        {
            B.Box(Return,G(0,J*(Reach+2.),204),V(42,1.8,9),Ebony,G.Q);
            Wedge(Return,G(-42,J*(Reach+3.),212),G(42,J*(Reach+3.),212),G(0,J*(Reach+3.),229),Pearl);
        }
    }
}

// A stone lantern on a stepped foot. The shaft and the pearl are round. All the rest is
// cut to six sides, with a worn bevel along every upper edge, and one lit pane faces the
// gate.
void FMason::Toro(int Id,V Foot)
{
    constexpr double Sixth=UE_DOUBLE_PI/3.,Swing=.5*Sixth;
    const FPaint Warmed(0xd9a777,.85,0,.22),Flame(0xffa64a,.4,0,1.15);
    const V Up=V::UpVector;
    const FQuat Q(Up,Swing);
    auto Ray=[](double A){return V(cos(A),sin(A),0);};
    Hewn(Id,Foot,Q,{{-2,35,Ashlar[1]},{11,35,Ashlar[2]},{15,31,Ashlar[1]},{15,21,Ashlar[1]}},6);
    Hewn(Id,Foot,Q,{{14.6,25,Ashlar[0]},{21.6,25,Ashlar[2]},{26,20,Ashlar[0]},{26,12,Ashlar[0]}},6);
    // The shaft carries one carved ring and opens again under the platform.
    Turned(Id,Foot,Up,{{25,17.4,Ashlar[1]},{28.4,16.8,Ashlar[2]},{32,14,Ashlar[2]},{56.4,12.8,Ashlar[2]},{58,15.2,Ashlar[2]},
        {62,15.2,Ashlar[2]},{63.6,12.6,Ashlar[2]},{88,11.4,Ashlar[2]},{95,15.6,Ashlar[1]}},12);
    Hewn(Id,Foot,Q,{{92.6,13.6,Ashlar[1]},{98.2,28,Ashlar[0]},{102.6,28,Ashlar[2]},{105,25.4,Ashlar[0]}},6);

    // The fire chamber. A post wraps each corner and turns in to the paper on both sides,
    // and the stone below it catches some of the light.
    auto Card=[&](V P0,V P1,const FPaint& From,const FPaint& To)
    {
        constexpr double Low=104.6,High=140.2;
        Fade(Id,P0+Up*Low,P1+Up*Low,P1+Up*High,P0+Up*High,From,To);
    };
    for(int K=0;K<6;++K)
    {
        const double A=Swing+K*Sixth;
        const V Here=Ray(A),Next=Ray(A+Sixth),Shelf=Foot+Up*105.;
        Fade(Id,Shelf+Here*25.4,Shelf+Next*25.4,Shelf+Next*14.,Shelf+Here*14.,Ashlar[0],Warmed);
        Card(Foot+Here*16.6,Foot+Next*16.6,Candle,Flame);
        for(int S:{-1,1})
        {
            const V Out=Ray(A+S*.5*Sixth),Way=Ray(A+S*2.*Sixth);
            const V Arris=Foot+Here*19.4,Edge=Arris+Way*3.4,Pane=Edge-Out*2.6;
            Card(S>0?Arris:Edge,S>0?Edge:Arris,Ashlar[1],Ashlar[1]);
            Card(S>0?Edge:Pane,S>0?Pane:Edge,Warmed,Warmed);
        }
    }

    // The roof is hollow. Each slope has the light of its own curve and ends at the hips,
    // and the eave lifts towards the corners. Twelve marks go round it, first a corner and
    // then the middle of a side.
    auto Rim=[&](int K,double Radius,double Height,double Lift)
    {
        const bool Middle=K%2!=0;
        return Foot+Ray(Swing*(K+1))*(Middle?Radius*cos(Swing):Radius)+Up*(Middle?Height:Height+Lift);
    };
    constexpr double Fall[][3]={{41,141.6,2.6},{30,146.4,1.2},{19,153.4,.4},{9.5,163,0}};
    for(int K=0;K<6;++K)
    {
        const V Out=Ray(Swing*(2*K+2));
        auto Slope=[&](int J,int H){return Rim(2*K+H,Fall[J][0],Fall[J][1],Fall[J][2]);};
        auto Drip=[&](int H){return Rim(2*K+H,40,137.4,2.4);};
        Drape(Id,3,2,Out+Up,Slope,[](int J){return J<2?Ashlar[0]:Ashlar[2];});
        Drape(Id,1,2,Out,[&](int J,int H){return J?Slope(0,H):Drip(H);},[](int J){return J?Ashlar[2]:Ashlar[1];});
        Drape(Id,1,2,-Up,[&](int J,int H){return J?Drip(H):Rim(2*K+H,15,139.8,0);},[&](int J){return J?Ashlar[1]:Warmed;});
    }
    Turned(Id,Foot,Up,{{159.4,10.4,Ashlar[0]},{163.4,11,Ashlar[2]},{165.8,7.6,Ashlar[2]}},12);
    Turned(Id,Foot,Up,{{165.2,8.2,Shell},{170.2,10,Shell},{175.2,9.1,Shell},{179.2,5.7,Shell},{181,0,Shell}},14);
}

// The koi basin. Twelve blocks carry twelve curbstones, and no two neighbours come from the
// same bed. The stone darkens towards the ground and the water.
void FMason::Pond(int Id,V Heart)
{
    constexpr int Blocks=12;
    const FVector2D Curb[]={{137,48},{137,53.4},{134.4,56},{114.4,56},{112,53.8},{112,45}};
    const V Up=V::UpVector;
    auto& Mesh=B.Art(Id);
    auto Block=[&](int K,FVector2D Low,FVector2D High,const FPaint& From,const FPaint& To)
    {
        auto On=[&](int Joint,FVector2D At)
        {
            const double A=Joint*UE_DOUBLE_TWO_PI/Blocks;
            return Heart+V(cos(A)*At.X,sin(A)*At.X,At.Y);
        };
        Fade(Id,On(K,Low),On(K+1,Low),On(K+1,High),On(K,High),From,To);
    };
    for(int K=0;K<Blocks;++K)
    {
        const int Bed=K+K/4;
        const FPaint& Cut=Ashlar[Bed%3];
        Block(K,{139,-3},{131,49},Mortar,Ashlar[(Bed+1)%3]);
        for(int J=0;J<5;++J)Block(K,Curb[J],Curb[J+1],Cut,J<4?Cut:Mortar);
    }
    // A disc lays its vertices in pairs, the rim and then the middle. The water is deeper there.
    const int Water=Mesh.P.Num();
    Disc(Id,Heart+Up*46.,Up,114,FPaint(0x1b9f9f,.1,.2,.07),Blocks);
    for(int K=Water+1;K<Mesh.P.Num();K+=2)Mesh.Colors[K]=Dye(0x17788c,.0175f);

    // Two koi bask with their backs out of the water, marked like the painted carp. The
    // table goes from the stalk of the tail to the nose, with half the breadth and the height.
    constexpr double Back[][3]={{-.03,0,0},{.08,2.9,3.6},{.3,7.3,6.2},{.3,7.3,6.2},{.43,9.7,7.4},{.56,10.9,8},{.56,10.9,8},
        {.72,10.6,7.7},{.86,8.3,6.1},{.96,4.6,3.6},{1,0,0}};
    const FPaint Vermilion(0xec5b47,.3),Milk(0xf5efe2,.3);
    for(int S:{-1,1})
    {
        const FPaint& Skin=S>0?Vermilion:Milk;
        const FPaint& Mark=S>0?Milk:Vermilion;
        const V Fish=Heart+V(S*34.,S*-28.,46);
        const FQuat Course(Up,S>0?.6:3.4);
        auto On=[&](double T,double Side,double Raise)
        {
            return Fish+Course.RotateVector(V(58.*T-27.,Side+2.4*sin(4.2*T-.6),Raise));
        };
        Drape(Id,10,4,Up,[&](int J,int K)
        {
            // Both edges of the saddle wander a little.
            const double A=K*UE_DOUBLE_PI/4.,Wander=J>1 && J<7?(K%2?.025:-.025):0.;
            return On(Back[J][0]+Wander,Back[J][1]*cos(A),Back[J][2]*sin(A)-1.);
        },[&](int J){return J>2 && J<6?Mark:Skin;});
        // The forked tail lies on the water, and so do the fins.
        Drape(Id,2,4,Up,[&](int J,int K)
        {
            constexpr double Sweep[]={.06,-.17,-.24},Spread[]={2.2,7.6,14.};
            const double Side=.5*(K-2),Lobe=FMath::Abs(Side);
            return On(Sweep[J]-(J>1?.18*FMath::Pow(Lobe,.6):0.),Spread[J]*Side,2.-.5*J-.5*Lobe);
        },[&](int){return Mark;});
        Wedge(Id,On(.66,0,6.2),On(.36,0,5.),On(.42,0,9.6),Mark);
        for(int Flank:{-1,1})
        {
            Drape(Id,1,2,Up,[&](int J,int K)
            {
                return On(.6+.07*K-.17*J,Flank*(J?17.+2.*(K%2):9.4),1.-.5*J);
            },[&](int){return Mark;});
            Boss(Id,On(.84,Flank*6.8,2.8),Course.RotateVector(V(.25,Flank*.75,.6).GetSafeNormal()),1.2,.5,Ebony,6);
        }
    }

    // Slit lily pads, a little cupped and paler where the stalk holds them.
    for(int J=0;J<4;++J)
    {
        const double A=J*1.1+2.,Slit=A+1.9*J;
        const int Pad=Mesh.P.Num();
        Mesh.Lathe(B.At(Heart+V(82.*cos(A),82.*sin(A),46.8)),1.7,0,14.+4.*(J%2),0,FPaint(0x3f9566,.6),11,Slit,Slit+5.75,B.Turn());
        for(int K=Pad+1;K<Mesh.P.Num();K+=2)Mesh.Colors[K]=Dye(0x6cbc7e,0.f);
    }
    // One lotus. Every second petal stands a little lower and further out.
    const V Lotus=Heart+V(-52,64,46.4);
    constexpr double Leaf[][4]={{4,0,2,0},{9.4,3.2,4.8,1.1},{13.4,8.2,3.7,.8},{15.4,13.4,0,0}};
    const FPaint Blush[]={FPaint(0xfff3dc,.6,0,.1),FPaint(0xffc0b4,.6,0,.1),FPaint(0xff9d9a,.6,0,.1),FPaint(0xf47c86,.6,0,.1)};
    for(int K=0;K<8;++K)
    {
        const double A=K*UE_DOUBLE_TWO_PI/8.,Low=K%2;
        const V Out(cos(A),sin(A),0),Across(-sin(A),cos(A),0);
        for(int S:{-1,1})Drape(Id,3,2,(Out-Up)*S,[&](int J,int H)
        {
            const double Belly=H==1?Leaf[J][3]:0.;
            return Lotus+Out*(Leaf[J][0]+Belly+1.2*Low)+Across*((H-1)*Leaf[J][2])+Up*(Leaf[J][1]*(1.-.14*Low));
        },[&](int J){return Blush[J];});
    }
    Boss(Id,Lotus+Up*4.2,Up,5.8,2.4,Gilt,8);
}

// A straw-wrapped festival barrel. It swells in one curve from the foot to the shoulder, with two
// hoops rolled into it, and the mat is turned in over the rim. The lid lies below that. The badge
// on either side follows the belly, and its edge is lit as if it rolled away.
void FMason::Keg(int Id,V Foot,const FPaint& Badge)
{
    constexpr int Staves=18;
    constexpr double Lean=UE_DOUBLE_PI/Staves,Size=17.;
    const FPaint Straw(0xe6cf9f,.85),Trampled(0xc4a878,.88),Tucked(Straw.Color*.82f,.85f),Under(Straw.Color*.5f,.88f);
    auto& Mesh=B.Art(Id);
    const int First=Mesh.P.Num();
    Turned(Id,Foot,V::UpVector,{{-1.4,28.8,Trampled},{13.4,31.8,Tucked},{13.4,31.8,Ebony},{16.2,34,Ebony},{19,32.6,Ebony},
        {19,32.6,Tucked},{31,33.6,Straw},{45,33.6,Straw},{57,32.6,Tucked},{57,32.6,Ebony},{59.8,34,Ebony},{62.6,31.8,Ebony},
        {62.6,31.8,Tucked},{73,29.6,Straw},{74.7,28.6,Straw},{75,27.4,Straw},{74.2,26.4,Tucked},{72.2,26,Under}},Staves);
    // No two bundles of straw have quite the same shade.
    for(int K=First;K<Mesh.P.Num();++K)Mesh.Colors[K]*=float(.98+.04*cos(2.7*((K-First)%Staves)+Foot.Y));
    // The lid has seven boards. Each lies between two chords of the rim and reaches these corners.
    static constexpr int Chords[][5]={{-2,-1,0,1,2},{-3,-2,2,3},{-4,-3,3,4},{-5,-4,4,5},{-6,-5,5,6},{-7,-6,6,7},{7,8,9,10,11}};
    const int Twist=FMath::RoundToInt(.1*Foot.Y);
    for(int J=0;J<7;++J)
    {
        const FPaint Board(Cedar.Color*float(.98+.1*cos(2.4*J+Foot.Y)),Cedar.Rough);
        const int Edge=Mesh.P.Num(),Corners=J%6?4:5;
        for(int K=0;K<Corners;++K)
        {
            const double A=2.*Lean*(Chords[J][K]+Twist);
            Mesh.Vertex(B.At(Foot+V(26.2*cos(A),26.2*sin(A),72.5)),V::UpVector,Board);
        }
        for(int K=2;K<Corners;++K)Mesh.Tri(Edge,Edge+K,Edge+K-1);
    }
    // The badge bends where two staves meet, in the middle and at 42.6 degrees, and is a little
    // full, so no straw comes through it.
    static constexpr double Across[]={0.,22.,42.6,58.,74.,90.};
    auto Belly=[](double Z){return 33.6-FMath::Max(0.,FMath::Abs(Z-38.)-7.)/12.;};
    for(int S:{-1,1})
    {
        const int Rim=Mesh.P.Num();
        Drape(Id,2,10,V(S,0,0),[&](int J,int K)
        {
            const double A=(K<5?-1.:1.)*Across[FMath::Abs(K-5)]*UE_DOUBLE_PI/180.,Side=Size*sin(A),Rise=(J-1)*Size*cos(A);
            auto Stave=[&](double Turn){return (Belly(38.+Rise)*cos(Lean)-FMath::Abs(Side)*sin(Turn))/cos(Turn);};
            return Foot+V(S*(FMath::Min(Stave(Lean),Stave(3.*Lean))+(J==1?.3+.6*cos(A):.3)),Side,38.+Rise);
        },[&](int){return Badge;});
        const V Hub=B.At(Foot+V(S*33.6,0,38));
        for(int K=Rim;K<Mesh.P.Num();++K)Mesh.N[K]=(Mesh.N[K]+(Mesh.P[K]-Hub)/(1.6*Size)).GetSafeNormal();
    }
}

// The first ship's anchor, kept where returning crews can touch it. The shank keeps its
// eight flat sides. Both arms are one forged bow, slimmer towards the flukes.
void FMason::Bower(int Id,V Stem)
{
    const FPaint Iron(0x37284a,.5,.24);
    const V Up=V::UpVector,Stock=Stem+Up*143.;
    Hewn(Id,Stem,FQuat::Identity,{{3,9,Iron},{127,7.6,Iron},{131,10.6,Iron},{155,10.6,Iron},{159,7.6,Iron},{176,7.2,Iron},{182,0,Iron}},8);
    Ring(Id,Stem+Up*191.,V::ForwardVector,17,4.4,Gilt,16);
    // Two turns of rope in one skin. Both ends run into the shank.
    Turned(Id,Stem,Up,{{80.6,7,Pearl},{82.4,13.8,Pearl},{86,16.1,Pearl},{89.8,14.6,Pearl},{92,12.8,Smoked},{94.2,14.6,Pearl},
        {98,16.1,Pearl},{101.6,13.8,Pearl},{103.4,7,Pearl}},14);
    constexpr int Links=12;
    auto Bow=[&](int K,double Flank,double Over)
    {
        const double A=FMath::Lerp(3.52,5.905,double(K)/Links),Slim=FMath::Abs(2.*K/Links-1.);
        const double Reach=68.+Over*FMath::Lerp(9.2,6.,Slim);
        return Stem+V(Flank*FMath::Lerp(8.4,5.4,Slim),Reach*cos(A),76.+Reach*sin(A));
    };
    for(int S:{-1,1})
    {
        const V Out(0,S,0);
        Drape(Id,1,Links,V(S,0,0),[&](int J,int K){return Bow(K,S,J?1.:-1.);},[&](int){return Iron;});
        Drape(Id,1,Links,Up*-S,[&](int J,int K){return Bow(K,J?1.:-1.,S);},[&](int){return Iron;});
        // Half of the stock, out of the boss of the shank and into its ball.
        Dowel(Id,Stock+Out*9.,Stock+Out*38.,{7.2,5.8},Coral,10);
        Turned(Id,Stock,Out,{{36.7,5.8,Gilt},{40.2,9.3,Gilt},{45.6,11,Gilt},{51.2,9.7,Gilt},{55.3,5.8,Gilt},{57,0,Gilt}},12);
        // Four-sided flukes carry on along the curve of the arms.
        const FQuat Q=FQuat::FindBetweenNormals(Up,V(0,S*.369,.929).GetSafeNormal());
        Hewn(Id,Bow(S>0?Links:0,0.,0.),Q,{{-15.5,4.4,Gilt},{-11,23,Gilt},{9,16.6,Gilt},{42,0,Gilt}},4);
    }
}

// Waist and head-high cover, placed off the straight line from the gate.
void FMason::Court()
{
    for(int S:{-1,1})
    {
        const int Lantern=B.Panel(EPart::Prop);
        const V Foot(430,S*236.,0);
        B.Block(Lantern,Foot+V(0,0,84),V(24,24,94));
        if(Ornate)Toro(Lantern,Foot);
    }

    const V Pool(480,650,0);
    const int Basin=B.Panel(EPart::Prop,140);
    // Two crossed squares follow the twelve-sided rim to within 20 cm.
    for(int K=0;K<2;++K)B.Block(Basin,Pool+V(0,0,15),V(108,108,36),FQuat(V::UpVector,K*Quarter*.5));
    const V Cask(720,800,0);
    const int Barrels=B.Panel(EPart::Prop);
    B.Block(Barrels,Cask+V(0,0,37),V(33,103,39));
    B.Block(Barrels,Cask+V(0,0,114),V(33,68,38));
    const V Mooring(790,-640,0);
    const int Anchor=B.Panel(EPart::Prop,140);
    // Plinth, shank with ring, arms. Shots pass where the iron is open.
    B.Solid(Anchor,Mooring+V(0,0,14),V(46,72,34),Mortar);
    B.Block(Anchor,Mooring+V(0,0,157),V(9,11,109));
    B.Block(Anchor,Mooring+V(0,0,78),V(10,72,30));
    if(!Ornate)return;
    Pond(Basin,Pool);
    // Festival barrels, three below and two above.
    for(int J=0;J<5;++J)
    {
        const bool Low=J<3;
        Keg(Barrels,Cask+V(0,Low?(J-1)*69.:(J-3.5)*69.,Low?0.:76.),J%2?Foam:Coral);
    }
    B.Box(Anchor,Mooring+V(0,0,50),V(51,77,4),Flag);
    Bower(Anchor,Mooring+V(0,0,54));
}

// A cloud-pruned pine trained into one long lean. Trunk and crown share a
// panel, so a felled tree leaves no foliage in the air. The trunk stops shots
// and the crown does not, like the palms. Its lowest pad clears a runner.
void FMason::Pine(V Foot,double Turn,double Size)
{
    const int Id=B.Panel(EPart::Prop,140);
    const FFacade F(Foot,Turn);
    const V Trunk[]={V(0,0,-14),V(24,6,92),V(2,-10,188),V(48,4,300)};
    constexpr double Girth[]={19.,14.,10.5,6.};
    auto On=[&](V P){return F(P.X*Size,P.Y*Size,P.Z*Size);};
    for(int K=0;K<3;++K)
    {
        const V From=On(Trunk[K]),Reach=On(Trunk[K+1])-From;
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Reach.GetSafeNormal());
        const double Long=Reach.Size(),Wide=Girth[K]*Size;
        B.Block(Id,From+Reach*.5,V(Wide,Wide,Long*.5),Q);
    }
    if(!Ornate)return;
    auto& Mesh=B.Art(Id);
    // One ring of bark, square to the way the wood grows. Lobes make a root of it.
    auto Girdle=[&](V At,V Ahead,double Radius,double Lobes,int Sides,const C& Bark)
    {
        const V Way=Ahead.GetSafeNormal(),Abeam=(V::ForwardVector-Way*Way.X).GetSafeNormal(),Rise=Way^Abeam;
        for(int K=0;K<Sides;++K)
        {
            const double A=-K*UE_DOUBLE_TWO_PI/Sides,Out=Radius*(1.+Lobes*cos(3.*A+.6));
            Mesh.Vertex(B.At(On(At+(Abeam*cos(A)+Rise*sin(A))*Out)),V::UpVector,FPaint(Bark,.9f));
        }
    };
    // The trunk is one skin that spreads at the foot and is eased round both elbows. It
    // reddens as it climbs, stays within its three blocks above the root and ends in a pad.
    auto Along=[&](int Leg,double T){return FMath::Lerp(Trunk[Leg],Trunk[Leg+1],T);};
    auto Elbow=[&](int Leg){return (Along(Leg-1,.84)+Along(Leg,.16)+Trunk[Leg]*2.)*.25;};
    const V Grain[]={Trunk[0],Along(0,.3),Along(0,.84),Elbow(1),Along(1,.16),Along(1,.84),Elbow(2),Along(2,.16),Along(2,1.08)};
    constexpr double Stout[]={25.,17.4,14.8,14.2,13.4,11.,10.4,9.6,5.4};
    constexpr int Knots=UE_ARRAY_COUNT(Stout),Around=9;
    static_assert(int(UE_ARRAY_COUNT(Grain))==Knots);
    const C Old=Dye(0x584049,0.f),Young=Dye(0x86605e,0.f);
    const int Wood=Mesh.P.Num();
    for(int K=0;K<Knots;++K)
        Girdle(Grain[K],Grain[FMath::Min(K+1,Knots-1)]-Grain[FMath::Max(K-1,0)],Stout[K],K>1?.03:K?.07:.17,Around,
               FMath::Lerp(Old,Young,float(K)/(Knots-1)));
    Knit(Mesh,Wood,Around,true);

    // Each pad has a heart, a radius, a height and the fork its limb grows from.
    struct FPad
    {
        V Heart;
        double Radius,Tall;
        V Fork;
    };
    const FPad Pads[]={
        {V(98,46,176),56,38,V(11,-4,150)},{V(-80,-48,214),62,40,V(2,-10,188)},
        {V(6,88,254),50,34,V(11,-7,210)},{V(120,-46,264),50,34,V(22,-4,236)},
        {V(54,4,298),76,48,V(41,2,282)},{V(22,-14,330),46,36,V(44,3,290)}};
    // A pad is one billowing skin, from the hollow of its underside over the rim to the top.
    // Each ring has its radius, its height and how far the needles turn from shade to sun.
    constexpr double Cloud[][3]={{0,.12,0},{.9,0,.05},{1,.14,.27},{.82,.55,.6},{.44,.9,.92},{0,1,1}};
    const C Shade=Dye(0x1b6a68,0.f),Needle=Dye(0x2f9b80,0.f),Sunlit=Dye(0x79cc9a,0.f);
    for(int J=0;J<UE_ARRAY_COUNT(Pads);++J)
    {
        const FPad& Pad=Pads[J];
        // The last two pads sit on the trunk and on each other. The rest are held by limbs
        // that arch out of their fork and end inside the needles.
        if(J<4)
        {
            const V Span=Pad.Heart+V(0,0,.12*Pad.Tall+4.)-Pad.Fork;
            const int Limb=Mesh.P.Num();
            for(int K=0;K<3;++K)
                Girdle(Pad.Fork+Span*(.5*K)+V(0,0,K==1?6.:0.),Span+V(0,0,24.*(1-K)),5.6-1.3*K,0.,6,Young);
            Knit(Mesh,Limb,6,true);
        }
        const int Sides=Pad.Radius>60.?14:12,First=Mesh.P.Num();
        for(const auto& Cut:Cloud)for(int K=0;K<Sides;++K)
        {
            const double A=-K*UE_DOUBLE_TWO_PI/Sides,Billow=.6*cos(3.*A+1.9*J)+.4*cos(2.*A-1.3*J);
            const double Reach=Pad.Radius*Cut[0]*(.95+.09*Billow),Rise=Pad.Tall*(Cut[1]+.07*Cut[0]*(1.+Billow));
            const float Sun=float(FMath::Clamp(Cut[2]+.12*Cut[0]*Billow,0.,1.));
            const C Dyed=Sun<.5f?FMath::Lerp(Shade,Needle,2.f*Sun):FMath::Lerp(Needle,Sunlit,2.f*Sun-1.f);
            Mesh.Vertex(B.At(On(Pad.Heart+V(cos(A)*Reach,sin(A)*Reach,Rise))),V::UpVector,FPaint(Dyed,.8f));
        }
        Knit(Mesh,First,Sides,true);
    }
}

// Everything here roots in open terrain, clear of walls, routes and doorways.
// One pine leans over the koi basin and the other frames the seaward side.
void FMason::Garden()
{
    Pine(V(285,850,0),-.8,1.2);
    Pine(V(-1215,-400,0),3.6,1.3);
    if(!Ornate)return;
    // Low flowers and ferns, all from the island's own instanced species. Like
    // the plants outside the walls, they have no collision.
    auto& Beds=B.Site.Canopy;
    auto Plant=[&](FName Species,double X,double Y,double Yaw,double Scale)
    {
        Beds.Add(Species,B.At(V(X,Y,-3)),Yaw,Scale);
    };
    const FVector2D Drifts[]={{92,-262},{96,-452},{94,304},{98,462},{-60,606},{-520,610},{-690,618},{-812,604},
        {-968,-420},{-974,-196},{-966,120},{-520,-1296},{-250,-1306},{8,-1236},{900,300},{896,520},{902,-330},{898,-890}};
    for(int J=0;J<UE_ARRAY_COUNT(Drifts);++J)
    {
        const FVector2D& At=Drifts[J];
        Plant(J%3==0?"Fern":J%3==1?"Cyclamen":"Caltha",At.X,At.Y,J*2.4,.9+.16*(J%4));
        Plant(J%2?"Caltha":"Butterbur",At.X+17.*cos(J*1.7),At.Y+31.*sin(J*1.7),J*1.3,.62+.12*(J%3));
    }
}

// Five rooms, five sockets. The walks run in the same order and between them
// cross every entrance, both inner stairs, the open flight and the bridge.
void FMason::Routes()
{
    B.Chest(V(-320,440,0),-Quarter,INDEX_NONE,TEXT("Great hall"));
    B.Chest(V(-170,318,Upper),About,Floors[2],TEXT("Great hall"));
    B.Chest(V(-165,-310,Summit),About,Decks[0],TEXT("Great hall"));
    B.Chest(V(-345,-1045,0),0,INDEX_NONE,TEXT("Turret"));
    B.Chest(V(-350,-1130,Upper),0,TurretFloor,TEXT("Turret"));

    // Hall, through the sea door.
    B.Walk({V(-1690,390,0),V(-1000,390,0),V(-840,390,0),V(-600,385,0),V(-450,320,0),V(-320,290,0)});
    // Map room, by the gate, the open flight and the bridge.
    B.Walk({V(1700,0,0),V(740,0,0),V(660,-420,0),V(545,-752,0),V(424,-752,0),V(-76,-752,Upper),
            V(-207,-752,Upper),V(-207,-415,Upper),V(-180,-230,Upper),V(-180,120,Upper),V(-300,230,Upper),
            V(-320,318,Upper)});
    // Terrace, by the front door and both inner stairs.
    B.Walk({V(1700,0,0),V(160,0,0),V(25,0,0),V(-110,0,0),V(-120,-330,0),V(-420,-385,0),V(-560,-385,0),
            V(-672,-380,0),V(-672,-250,0),V(-672,250,Upper),V(-672,330,Upper),V(-474,330,Upper),
            V(-474,-330,Upper),V(-672,-330,Upper),V(-672,-250,Upper),V(-672,250,Summit),V(-672,340,Summit),
            V(-480,330,Summit),V(-430,0,Summit),V(-315,-310,Summit)});
    // Turret store, from the left flank.
    B.Walk({V(600,-1560,0),V(260,-1180,0),V(60,-1045,0),V(-63,-1045,0),V(-205,-1045,0)});
    // Turret lookout, round the open end of the curtain wall.
    B.Walk({V(600,-1560,0),V(480,-1180,0),V(530,-900,0),V(545,-752,0),V(424,-752,0),V(-76,-752,Upper),
            V(-210,-752,Upper),V(-210,-900,Upper),V(-200,-1130,Upper)});
}
}

void PearlKeep(FNightLandscape& Site,FVector Origin,double Yaw)
{
    PearlArt::FMason M(Site,Origin,Yaw);
    M.Paving();
    M.Ground();
    M.Screen();
    M.Porch();
    M.MapRoom();
    M.Terrace();
    M.Skirts();
    M.GreatRoof();
    M.Turret();
    M.Bridge();
    M.Gate();
    M.Curtain();
    M.Court();
    M.Garden();
    M.Routes();
}
}
