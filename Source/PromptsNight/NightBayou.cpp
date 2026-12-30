#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"

// Tide fort of the Moonlit Marsh. Stone feet, ship-timber decks and roofs that
// are hulls turned keel up. Plan in local centimetres, main approach along +X.
//
//                  +Y   lookout [-480,60][880,1420]   terrace [60,900][880,1420]
//        high bridge |  ------------ north ring, |y| 620..880 ------------
//   rear   great     |  veranda                                       gate
//   patio  hall      |  [-940,-660]          court                    walk
//   -2050  -1760     |                                             940..1260
//                    |  ------------ south ring ---------------------------
//                  -Y   boathouse [-560,300][-1480,-880]  quay [300,860]
//
//   0    hall, smokehouse, boathouse, court and the undercroft of every deck
//   360  chart room, sail loft, tally room, and one ring round the whole court
//   720  lantern deck, lookout, and the high bridge between them
//
// Six broad flights climb to the ring or from it. Turquoise lanterns burn at
// the foot of each one. Amber lanterns mark rooms and decks worth holding.
//
// Panels, collision, supports, sockets and walks never depend on whether this
// process can draw. Only trim is skipped on a headless server.
namespace ShoalArt
{
// The site calls this once, on level ground.
void Bayou(FNightLandscape& Site,FVector Origin,double Yaw);

namespace BayouArt
{
using V=FVector;
using V2=FVector2D;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI,Quarter=UE_DOUBLE_HALF_PI;
// Finished walking levels, and the underside of the deck that carries each.
constexpr double RingZ=360.,HighZ=720.,RingUnder=336.,HighUnder=696.;
constexpr double StairRun=560.,StairRise=360.;

// Reclaimed timber and tide-worn stone. Kept a little light, because the marsh
// sun is low and half of these boards face away from it. The engraver goes by
// colour, and any brown darker or greyer than these gets the courses of a wall.
const Paint Timbers[]={Paint(0x8f7567,.84f),Paint(0x836c66,.82f),Paint(0x9f8672,.82f),
    Paint(0x836c6d,.82f),Paint(0xac9380,.84f),Paint(0x857069,.86f)};
const Paint Stones[]={Paint(0x8aa394,.88f),Paint(0x778f84,.88f),Paint(0x9db5a3,.87f),Paint(0x6b837a,.9f),Paint(0x93a88e,.88f)};
const Paint Tar(0x5f4e5a,.8f),Hulk(0x826b65,.82f),Drift(0x98826f,.82f),Bleach(0xc6af92,.8f);
const Paint Mortar(0x62766d,.92f),Wet(0x577269,.72f),Weed(0x719c60,.92f);
const Paint Silt(0x254454,.51f),Wrack(0x307462,.79f),NewGrowth(0xb5cf69,.91f);
const Paint Tide(0x2ba39d,.5f,.06f),TidePale(0x8adcc9,.55f),Verdigris(0x57ad9a,.5f,.3f);
const Paint Rust(0xad6542,.7f,.2f),Brass(0xe5ad55,.34f,.5f,.14f),Bone(0xf1e4c4,.7f),Rope(0xcbab7e,.92f);
// Red paint at the finish of a brick would be laid in courses, on a shield or on a sail.
const Paint Sailcloth(0xe6d7b6,.9f),Dyed(0x3f9099,.88f),Madder(0xc95c43,.84f),RedCanvas(0xc95c43,.92f);
const Paint TideGlow(0x35d8c8,.35f,0.f,.9f),TideHeart(0xa6f7e4,.35f,0.f,1.45f);
const Paint AmberGlow(0xffb04e,.4f,0.f,.9f),AmberHeart(0xffd283,.4f,0.f,1.4f);
const Paint Soffit(0xb09883,.86f,0.f,.16f),SoffitDeep(0x99826f,.86f,0.f,.11f);
// The boards inside a hull bend with it, so they stay plain paint.
const Paint Lining(0xb09883,.86f,0.f,.125f);
// The frame of an amber lantern, and its light at the rim and at the heart.
const Paint LampIron(0x552837,.44f,.49f),LampGold(0xfbd67d,.26f,.58f,1.f);
const Paint LampRim(0xff8b2f,.65f,0.f,2.48f),LampHeart(0xffb44a,.65f,0.f,3.5f);
// The boathouse still flies the colours of the old ferry fleet.
const Paint KeelBlue(0x225460,.53f,.08f,.06f),Oiled(0x9d5639,.56f),
    GoldLeaf(0xffcc72,.34f,.52f,.23f),Copper(0xcb7950,.49f,.34f),SeaGlass(0x4bcbbe,.22f,.09f,.46f);

static V Up(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
static double Soft(double Lo,double Hi,double X){return FMath::SmoothStep(Lo,Hi,X);}
static double Bump(double X,double Wide){return exp(-FMath::Square(X/Wide));}
// The same paint in a hollow, below zero, or where the light and the wear get at it.
static Paint Shade(Paint Tone,double Gain)
{
    const float Glow=Tone.Color.A;
    Tone.Color*=float(1.+Gain);
    Tone.Color.A=Glow;
    return Tone;
}
static Paint Blend(const Paint& A,const Paint& B,double T)
{
    const float Share=float(FMath::Clamp(T,0.,1.));
    return Paint(FMath::Lerp(A.Color,B.Color,Share),FMath::Lerp(A.Rough,B.Rough,Share),FMath::Lerp(A.Metal,B.Metal,Share));
}
// A number from 0 to 1 that belongs to a key, so no ornament can disturb another.
static double Chance(int Key)
{
    uint32 H=uint32(Key)*0x9e3779b1u+0x7f4a7c15u;
    H^=H>>15;H*=0x85ebca6bu;
    H^=H>>13;H*=0xc2b2ae35u;
    H^=H>>16;
    return H/4294967296.;
}
// Repeatable picks. Every machine lays the same boards in the same order.
static const Paint& Timber(int K){return Timbers[(K*7+K/4*3)%6];}
static const Paint& Rubble(int K){return Stones[(K*3+K/5)%5];}
// Index 0 is the -Y side, index 1 the +Y side.
static double Way(int K){return K?1.:-1.;}

// ---- Smooth forms. A sculpted thing is one skin, lit as the curve it stands for.
// How a skin ends. It closes to a point at its foot or its tip, or is a sheet and not a tube.
constexpr int ShutFoot=1,ShutTip=2,Unrolled=4;
// One corner of a skin, and the paint on it there.
struct FKnot
{
    V P;
    Paint Tone;
};
// What the skin of a limb is like at one place: how far it stands off the curve, its
// paint, and how far that corner is pushed on along the curve.
struct FReach
{
    double Full;
    Paint Tone;
    double Push=0.;
};
// One row of a turned piece. It has as many corners as the rest of the piece, or a number of
// its own.
struct FHoop
{
    double R,Z;
    Paint Tone;
    int Corners=0;
};
// How a lantern is held. One that is Far hangs where nobody comes near it. A Set one has its cup
// on the head of a post, and one that is Stood has a foot of its own.
enum class EHold : uint8 {Hung,Far,Set,Stood};
// Corners run counterclockwise, seen from outside.
struct FRind
{
    TArray<FKnot> Knots;
    TArray<int> Faces;
    void Tri(int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);}
    // Folded along the shorter diagonal.
    void Quad(int A,int B,int D,int E)
    {
        if((Knots[A].P-Knots[D].P).SizeSquared()<=(Knots[B].P-Knots[E].P).SizeSquared()){Tri(A,B,D);Tri(A,D,E);}
        else{Tri(A,B,E);Tri(B,D,E);}
    }
};
// A smooth curve through every node, with U from 0 to 1.
static V Curve(TConstArrayView<V> Nodes,double U)
{
    const int Last=Nodes.Num()-1;
    const double Place=FMath::Clamp(U,0.,1.)*Last;
    const int K=FMath::Min(int(Place),Last-1);
    const double T=Place-K;
    const V B=Nodes[K],D=Nodes[K+1],A=K?Nodes[K-1]:B*2.-D,E=K+2<=Last?Nodes[K+2]:D*2.-B;
    return B+((D-A)+((A*2.-B*5.+D*4.-E)+((B-D)*3.+E-A)*T)*T)*(.5*T);
}
// Shares of a length. A Power over one crowds them together toward the tip.
static TArray<double> Evenly(int Rows,double Power=1.)
{
    TArray<double> Marks;
    for(int K=0;K<=Rows;++K)Marks.Add(1.-FMath::Pow(1.-double(K)/Rows,Power));
    return Marks;
}
// The axes that a limb has at one place along its curve. Side ^ Over = Run.
struct FPerch
{
    V At,Side,Over,Run;
};
// They are carried along from the foot, so nothing that is swept along a curve ever twists.
template<class TPath>
static TArray<FPerch,TInlineAllocator<32>> Carry(TPath Path,V Sky,TConstArrayView<double> Marks)
{
    TArray<FPerch,TInlineAllocator<32>> Perches;
    for(double U:Marks)
    {
        const V Run=(Path(U+.004)-Path(U-.004)).GetSafeNormal();
        Sky=(Sky-Run*(Sky|Run)).GetSafeNormal(1.e-8,V::UpVector);
        Perches.Add(FPerch{Path(U),Sky^Run,Sky,Run});
    }
    return Perches;
}

// One face of the fort. X points out, Y runs along the face and Z is up.
struct FBay
{
    V Base;
    FQuat Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    FBay(V In,FQuat Facing):Base(In),Turn(Facing){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
    // The same wall from the room behind it. Y runs the other way.
    FBay Behind(double Deep) const {return FBay(At(V(-Deep,0,0)),Turn*FQuat(V::UpVector,Pi));}
    FBay Moved(double Y,double Z) const {return FBay(At(V(0,Y,Z)),Turn);}
};

// An opening in a wall. A sill at the foot of the wall makes it a doorway.
struct FGap {double From=0.,To=0.,Sill=0.,Head=0.;};

// A boat turned keel up. T runs along it from Aft to Fore, S climbs the planking
// from the gunwale to the keel, and Side is -1 or 1. Base is level with the
// gunwale. Both ends stay square until Bow or Stern tells them to close.
struct FHull
{
    V Base;
    FQuat Q;
    double Aft,Fore,Beam,Tall;
    double Stern=0.,Bow=1.,Full=2.4,Rake=0.,Sweep=0.,Sag=0.,Droop=0.;
    static constexpr double Breadths[9]={1.,1.01,.97,.87,.71,.51,.30,.12,.035};
    static constexpr double Heights[9]={0.,.13,.27,.415,.555,.685,.80,.90,1.};

    FHull(V In,double Yaw,double From,double To,double Breadth,double Height)
        :Base(In),Q(V::UpVector,Yaw),Aft(From),Fore(To),Beam(Breadth),Tall(Height){}

    static double Read(const double (&Table)[9],double S)
    {
        const double Row=FMath::Clamp(S,0.,1.)*8.;
        const int K=FMath::Min(int(Row),7);
        return FMath::Lerp(Table[K],Table[K+1],Row-K);
    }
    // The same table without a corner at any of its places.
    static double Ease(const double (&Table)[9],double S)
    {
        const double Row=FMath::Clamp(S,0.,1.)*8.;
        const int K=FMath::Min(int(Row),7);
        const double T=Row-K,B=Table[K],D=Table[K+1],A=K?Table[K-1]:2.*B-D,E=K<7?Table[K+2]:2.*D-B;
        return B+.5*T*(D-A+T*(2.*A-5.*B+4.*D-E+T*(3.*(B-D)+E-A)));
    }
    V Lines(double T,double Wide,double High,double Side) const
    {
        const double End=T>Bow?(T-Bow)/(1.-Bow):T<Stern?(T-Stern)/Stern:0.;
        const double Pull=End*End;
        const double X=FMath::Lerp(Aft,Fore,T)+(End<0.?-1.:1.)*Rake*Pull*High*(.45+.55*High);
        const double Y=Side*Beam*Wide*(1.-FMath::Pow(FMath::Abs(End),Full));
        const double Z=High*(Tall*(1.+Sweep*Pull)-Sag*sin(Pi*T))-Droop*Pull*(1.-High);
        return Base+Q.RotateVector(V(X,Y,Z));
    }
    // Colliders, and whatever hangs from a hull, go by eight straight strakes a side.
    V Raw(double T,double S,double Side) const {return Lines(T,Read(Breadths,S),Read(Heights,S),Side);}
    V Out(double T,double S,double Side) const
    {
        const V Girth=Raw(T,FMath::Min(1.,S+.04),Side)-Raw(T,FMath::Max(0.,S-.04),Side);
        const V Along=Raw(FMath::Min(1.,T+.02),S,Side)-Raw(FMath::Max(0.,T-.02),S,Side);
        return ((Girth^Along)*Side).GetSafeNormal();
    }
    V At(double T,double S,double Side,double Proud=0.) const {return Raw(T,S,Side)+Out(T,S,Side)*Proud;}
    // Planking follows the faired lines, a few centimetres off those at the most, and Lit is
    // the way they face. On the centre line, where the two sides meet, Side is 0.
    V Fair(double T,double S,double Side) const {return Lines(FMath::Clamp(T,0.,1.),Ease(Breadths,S),Ease(Heights,S),Side);}
    V Lit(double T,double S,double Side) const
    {
        const double U=FMath::Clamp(T,.004,.996),W=FMath::Clamp(S,.01,.985);
        const V Girth=Fair(U,W+.01,Side)-Fair(U,W-.01,Side),Along=Fair(U+.004,W,Side)-Fair(U-.004,W,Side);
        return ((Girth^Along)*Side).GetSafeNormal();
    }
    V On(double T,double S,double Side,double Proud=0.) const {return Fair(T,S,Side)+Lit(T,S,Side)*Proud;}
};
// Where the planks along one stretch of hull are cut. A board ends when it has run for Long
// or has turned by ten degrees, whichever comes first, so there are few on a straight side
// and enough of them round a bow.
struct FCuts
{
    static constexpr int Fine=40;
    double From,To;
    double Cost[Fine+1]={},Run[Fine+1]={};

    FCuts(const FHull& H,double T0,double T1,double Long):From(T0),To(T1)
    {
        V Spot=H.Fair(T0,.12,1.),Face=H.Lit(T0,.12,1.);
        for(int K=1;K<=Fine;++K)
        {
            const double T=FMath::Lerp(T0,T1,double(K)/Fine);
            const V Next=H.Fair(T,.12,1.),Lit=H.Lit(T,.12,1.);
            const double Step=(Next-Spot).Size();
            Run[K]=Run[K-1]+Step;
            Cost[K]=Cost[K-1]+FMath::Max(Step/Long,acos(FMath::Clamp(Lit|Face,-1.,1.))/.175);
            Spot=Next;
            Face=Lit;
        }
    }
    double Whole() const {return Cost[Fine];}
    // The place where this much of it is used up.
    double At(double Goal) const
    {
        int K=0;
        while(K<Fine-1 && Cost[K+1]<Goal)++K;
        return FMath::Lerp(From,To,(K+FMath::Clamp((Goal-Cost[K])/(Cost[K+1]-Cost[K]),0.,1.))/Fine);
    }
    // The distance from the beginning to a place.
    double Gone(double T) const
    {
        const double Place=FMath::Clamp((T-From)/(To-From),0.,1.)*Fine;
        const int K=FMath::Min(int(Place),Fine-1);
        return FMath::Lerp(Run[K],Run[K+1],Place-K);
    }
};

struct FBayou
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads this.
    const bool Ornate;

    FBayou(FNightLandscape& Site,V Origin,double Yaw):Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()){}

    // Panels that carry something built later. Side pairs follow Way().
    int HallFront[2]={},HallSide[2][2]={},HallRear[2]={},HallPost[2]={};
    int HallDeck[2][2]={},ChartFront[2]={},ChartSide[2][2]={},ChartRear[2]={},ChartPost[2]={};
    int LanternDeck[5]={},HullPost[2][3]={},HullSide[2][4]={},Keel=0;
    int VerandaPost[2][3]={},VerandaDeck[3]={},RingPost[2][4]={},Ring[2][4]={};
    int GatePier[2]={},Curtain[2]={},Bastion[2]={},GateDeck[3]={},GateCorner[2]={},GatePost[4]={},GateHull[2][2]={};
    int WatchBase[4]={},WatchDeck[2]={},WatchWall[4]={},WatchHigh[2]={},WatchPost[4]={},WatchHull[2][2]={};
    int TerracePost[6]={},Terrace[4]={},Stilt[6]={},Bridge[3]={};
    int DockNorth[2]={},DockSouth[2]={},DockEnd[2]={},LoftDeck[2]={},LoftNorth[2]={},LoftSouth[2]={},LoftEnd[2]={};
    int DockHull[2][2]={},QuayPost[6]={},Quay[4]={},Mast=0,Winch=0,RearPost[3]={},RearDeck[2]={},Story[2]={};

    // ---- Tools ----------------------------------------------------------
    void Mass(int Id,V Lo,V Hi,Paint Tone)
    {
        Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Hew(int Id,const FBay& F,V Lo,V Hi,Paint Tone)
    {
        Kit.Solid(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }
    void Dress(int Id,const FBay& F,V Lo,V Hi,Paint Tone,FQuat Lean=FQuat::Identity)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn*Lean);
    }
    void Trim(int Id,V Lo,V Hi,Paint Tone)
    {
        if(Ornate)Kit.Box(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    // Seen from the side that (P1-P0)^(P2-P0) points to.
    void Leaf(int Id,V P0,V P1,V P2,V P3,Paint Tone)
    {
        if(Ornate)Kit.Art(Id).Quad(Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Tone);
    }
    static FQuat Lie(V Span){return FRotationMatrix::MakeFromXZ(Span,V::UpVector).ToQuat();}
    void Spar(int Id,V From,V To,double Wide,double Deep,Paint Tone)
    {
        if(Ornate)Kit.Box(Id,(From+To)*.5,V((To-From).Size()*.5,Wide,Deep),Tone,Lie(To-From));
    }
    void Brace(int Id,V From,V To,double Wide,double Deep)
    {
        Kit.Block(Id,(From+To)*.5,V((To-From).Size()*.5,Wide,Deep),Lie(To-From));
    }
    void Pole(int Id,V From,V To,double R,Paint Tone,int Sides=6)
    {
        if(Ornate)Kit.Rod(Id,From,To,R,Tone,Sides);
    }
    void Turned(int Id,V Foot,double Lo,double Hi,double R0,double R1,Paint Tone,int Steps=8)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(Foot),Lo,Hi,R0,R1,Tone,Steps);
    }
    void Loop(int Id,V Heart,double R,double Gauge,Paint Tone,int Steps=9,FQuat Q=FQuat::Identity)
    {
        if(Ornate)Kit.Art(Id).Hoop(Kit.At(Heart),R,Gauge,Tone,Steps,4,Kit.Turn(Q));
    }
    void Ball(int Id,V Heart,V Half,Paint Tone,int Steps=8,FQuat Q=FQuat::Identity)
    {
        if(Ornate)Kit.Art(Id).Globe(Kit.At(Heart),Half,Tone,Steps,Kit.Turn(Q));
    }
    // Revolved about the outward axis of a face. Angle zero lies along the face.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}
    void Disc(int Id,const FBay& F,V Heart,double Lo,double Hi,double R0,double R1,Paint Tone,int Steps=12)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(F.At(Heart)),Lo,Hi,R0,R1,Tone,Steps,0.,2.*Pi,Kit.Turn(F.Turn*Outward()));
    }

    // ---- Sculpted skins --------------------------------------------------
    // Light runs on over every bend gentler than Crease, a cosine, and breaks at the rest. A
    // corner counts by its angle and by the breadth of its face, so nobody can see which way
    // a quad was folded, and a narrow bevel rolls from one broad face into the next.
    void Weld(int Id,const FRind& Rind,double Crease)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const TArray<int>& Faces=Rind.Faces;
        const int Count=Faces.Num()/3,Total=Rind.Knots.Num();
        TArray<V> Unit;
        TArray<double> Share;
        TArray<int> First,Around;
        Unit.Reserve(Count);
        Share.Reserve(Faces.Num());
        First.SetNumZeroed(Total+1);
        for(int F=0;F<Count;++F)
        {
            const V Tip[]={Rind.Knots[Faces[3*F]].P,Rind.Knots[Faces[3*F+1]].P,Rind.Knots[Faces[3*F+2]].P};
            const V Cross=(Tip[1]-Tip[0])^(Tip[2]-Tip[0]);
            const double Twice=Cross.Size();
            Unit.Add(Cross.GetSafeNormal(1.e-6));
            for(int K=0;K<3;++K)
            {
                Share.Add(Twice*atan2(Twice,(Tip[(K+1)%3]-Tip[K])|(Tip[(K+2)%3]-Tip[K])));
                ++First[Faces[3*F+K]+1];
            }
        }
        for(int K=1;K<=Total;++K)First[K]+=First[K-1];
        TArray<int> Next=First;
        Around.SetNumZeroed(Faces.Num());
        for(int K=0;K<Faces.Num();++K)Around[Next[Faces[K]]++]=K;
        struct FTwin {int Point;V Normal;};
        TArray<TArray<FTwin,TInlineAllocator<2>>> Twins;
        Twins.SetNum(Total);
        for(int F=0;F<Count;++F)
        {
            if(Unit[F].IsZero())continue;
            int Corner[3]={};
            for(int K=0;K<3;++K)
            {
                const int Spot=Faces[3*F+K];
                V Sum=V::ZeroVector;
                for(int G=First[Spot];G<First[Spot+1];++G)
                {
                    const int Other=Around[G];
                    if((Unit[Other/3]|Unit[F])>=Crease)Sum+=Unit[Other/3]*Share[Other];
                }
                const V Normal=Sum.GetSafeNormal(1.e-12,Unit[F]);
                Corner[K]=INDEX_NONE;
                for(const FTwin& Twin:Twins[Spot])if((Twin.Normal|Normal)>.9995)Corner[K]=Twin.Point;
                if(Corner[K]!=INDEX_NONE)continue;
                Corner[K]=Mesh.P.Num();
                Twins[Spot].Add(FTwin{Corner[K],Normal});
                Mesh.Vertex(Kit.At(Rind.Knots[Spot].P),Kit.Heading.RotateVector(Normal),Rind.Knots[Spot].Tone);
            }
            Mesh.Tri(Corner[0],Corner[2],Corner[1]);
        }
    }
    // Rows climb and columns go round, counterclockwise from above. Form answers the knot in
    // row R and column K.
    template<class TForm>
    void Weave(int Id,int Rows,int Cols,int Shut,double Crease,TForm Form)
    {
        if(!Ornate)return;
        FRind Rind;
        TArray<int,TInlineAllocator<48>> Line;
        const bool Rolled=!(Shut&Unrolled);
        auto Pinched=[&](int R){return (R==0 && (Shut&ShutFoot)) || (R==Rows && (Shut&ShutTip));};
        for(int R=0;R<=Rows;++R)
        {
            Line.Add(Rind.Knots.Num());
            for(int K=0;K<(Pinched(R)?1:Rolled?Cols:Cols+1);++K)Rind.Knots.Add(Form(R,K));
        }
        for(int R=0;R<Rows;++R)
        for(int K=0;K<Cols;++K)
        {
            const bool Low=Pinched(R),High=Pinched(R+1);
            const int Next=Rolled?(K+1)%Cols:K+1;
            const int A=Line[R]+(Low?0:K),B=Line[R]+(Low?0:Next),D=Line[R+1]+(High?0:Next),E=Line[R+1]+(High?0:K);
            if(Low && High)continue;
            if(Low)Rind.Tri(A,D,E);
            else if(High)Rind.Tri(A,B,D);
            else Rind.Quad(A,B,D,E);
        }
        Weld(Id,Rind,Crease);
    }
    // A limb along a path, with a ring at each of these shares of its length. Hide answers
    // for the skin at (U,W), where W starts to one side and is toward Sky at a quarter.
    template<class TPath,class THide>
    void Limb(int Id,TPath Path,V Sky,const TArray<double>& Marks,int Cols,int Shut,double Crease,THide Hide)
    {
        if(!Ornate)return;
        const auto Perches=Carry(Path,Sky,Marks);
        const int Last=Marks.Num()-1;
        Weave(Id,Last,Cols,Shut,Crease,[&](int R,int K)
        {
            const double W=double(K)/Cols,A=2.*Pi*W;
            const FPerch& Here=Perches[R];
            const FReach Spot=Hide(Marks[R],W);
            const bool Point=(R==0 && (Shut&ShutFoot)) || (R==Last && (Shut&ShutTip));
            return FKnot{Here.At+(Here.Side*cos(A)+Here.Over*sin(A))*(Point?0.:Spot.Full)+Here.Run*Spot.Push,Spot.Tone};
        });
    }
    // A round cord or a rod that bends. Both of its ends lie in something else.
    template<class TPath>
    void Cord(int Id,TPath Path,int Rows,double R,const Paint& Tone,int Sides=4)
    {
        Limb(Id,Path,V(.31,.17,.94),Evenly(Rows),Sides,0,-1.,[&](double,double W){return FReach{R,Shade(Tone,.09*sin(2.*Pi*W))};});
    }
    // Turned in one piece from its foot up. A radius of nothing closes an end. Where two rows
    // differ in how many corners they have, every side of either one goes to the nearest corner
    // of the other, so there is no crack between them.
    void Spun(int Id,V Foot,const TArray<FHoop>& Rows,int Steps,double Crease=.6,FQuat Q=FQuat::Identity)
    {
        if(!Ornate)return;
        FRind Rind;
        const int Last=Rows.Num()-1;
        int Near=0,Lower=0;
        for(int J=0;J<=Last;++J)
        {
            const FHoop& Row=Rows[J];
            const bool Point=Row.R<.01 && (J==0 || J==Last);
            const int Far=Rind.Knots.Num(),Upper=Point?1:Row.Corners?Row.Corners:Steps;
            for(int K=0;K<Upper;++K)
            {
                const double A=2.*Pi*K/Upper;
                Rind.Knots.Add(FKnot{Foot+Q.RotateVector(V(Row.R*cos(A),Row.R*sin(A),Row.Z)),Row.Tone});
            }
            if(J && Lower==Upper && Upper>1)
                for(int K=0;K<Upper;++K)Rind.Quad(Near+K,Near+(K+1)%Upper,Far+(K+1)%Upper,Far+K);
            else if(J)
                for(int A=Lower>1?0:1,B=Upper>1?0:1;A<Lower || B<Upper;)
                {
                    const bool Low=B==Upper || (A<Lower && (2*A+1)*Upper<(2*B+1)*Lower);
                    if(Low)Rind.Tri(Near+A,Near+(A+1)%Lower,Far+B%Upper);
                    else Rind.Tri(Near+A%Lower,Far+(B+1)%Upper,Far+B);
                    ++(Low?A:B);
                }
            Near=Far;
            Lower=Upper;
        }
        Weld(Id,Rind,Crease);
    }
    // A sawn timber that is bent along a path. Its edges are eased, so they catch the light.
    // Sky is the way its depth points. Wide and Deep are half sizes, as in Spar, and Thin is
    // the share of them that is left at the tip.
    template<class TPath>
    void Baulk(int Id,TPath Path,int Rows,V Sky,double Wide,double Deep,const Paint& Tone,double Thin=1.)
    {
        if(!Ornate)return;
        static constexpr double Light[]={0.,.05,.09,.09,.05,0.,-.12,-.12};
        const TArray<double> Marks=Evenly(Rows);
        const auto Perches=Carry(Path,Sky,Marks);
        FRind Rind;
        for(int R=0;R<=Rows;++R)
        {
            const FPerch& Here=Perches[R];
            const double Share=FMath::Lerp(1.,Thin,double(R)/Rows),X=Wide*Share,Y=Deep*Share,Cut=.24*FMath::Min(X,Y);
            const double Corners[][2]={{X,Cut-Y},{X,Y-Cut},{X-Cut,Y},{Cut-X,Y},{-X,Y-Cut},{-X,Cut-Y},{Cut-X,-Y},{X-Cut,-Y}};
            for(int K=0;K<8;++K)Rind.Knots.Add(FKnot{Here.At+Here.Side*Corners[K][0]+Here.Over*Corners[K][1],Shade(Tone,Light[K])});
        }
        for(int R=0;R<Rows;++R)
        for(int K=0;K<8;++K)
        {
            const int A=8*R+K,B=8*R+(K+1)%8;
            Rind.Quad(A,B,B+8,A+8);
        }
        // One end after the other. The engraver tells faces apart by the order they come in.
        for(int K=1;K<7;++K)Rind.Tri(0,K+1,K);
        for(int K=1;K<7;++K)Rind.Tri(8*Rows,8*Rows+K,8*Rows+K+1);
        Weld(Id,Rind,.6);
    }
    // A thorn, a tooth or a small fin. It bends by Lean on its way to the tip.
    void Fang(int Id,V Root,V Tip,V Lean,double Thick,const Paint& Low,const Paint& High,int Cols=5,int Rows=2)
    {
        if(!Ornate)return;
        const V Knots[]={Root,(Root+Tip)*.5+Lean,Tip};
        Limb(Id,[&](double U){return Curve(Knots,U);},Lean,Evenly(Rows,1.3),Cols,ShutTip,-.2,[&](double U,double)
        {
            return FReach{Thick*(1.-.35*U-.35*U*U),Blend(Low,High,Soft(.1,.8,U))};
        });
    }

    // ---- Lanterns and signs ---------------------------------------------
    // Ribs of a cage. Each lies close to the glass from one end to the other.
    void Cage(int Id,V Heart,const TArray<FHoop>& Glass,int Ribs,double Half,double Proud,const Paint& Tone)
    {
        for(int N=0;N<Ribs && Ornate;++N)
        {
            const V Arm=Compass(2.*Pi*(N+.5)/Ribs),Flank(-Arm.Y,Arm.X,0.);
            Weave(Id,Glass.Num()-1,2,Unrolled,-.2,[&](int J,int K)
            {
                return FKnot{Heart+Arm*(Glass[J].R+(K==1?Proud:-.2))+Flank*((K-1)*Half)+Up(Glass[J].Z),Shade(Tone,K==1?.12:-.14)};
            });
        }
    }
    // A round glass in a cage, brightest at its heart. Turquoise ones are net floats with a
    // brass belt and amber ones are ship's lanterns in iron. The bigger, the rounder.
    void Flame(int Id,V Heart,double R,bool Sea,EHold Hold=EHold::Hung)
    {
        if(!Ornate)return;
        static constexpr double Float[][2]={{.4,-1.1},{.76,-.86},{.95,-.46},{1.,0.},{.88,.48},{.62,.88},{.4,1.08}};
        static constexpr double Barrel[][2]={{.5,-1.14},{.8,-.97},{.95,-.7},{1.01,-.15},{.97,.35},{.86,.76},{.5,1.12}};
        static constexpr double Lit[]={0.,.2,.75,1.,.75,.2,0.};
        // The belly takes the most corners and every rib stands on one of them. A cap takes
        // fewer, and what is slim or lies out of sight in a cap makes do with the fewest.
        const int Belly=R>30.?24:R>12.5 && Hold!=EHold::Far?16:12,Cap=Belly*3/4,Inner=Belly/2,Slim=FMath::Max(6,Belly*3/8);
        const Paint& Rim=Sea?TideGlow:LampRim;
        const Paint& Core=Sea?TideHeart:LampHeart;
        const Paint& Frame0=Sea?Brass:LampIron;
        const Paint& Edge=Sea?Brass:LampGold;
        const Paint& Drop=Sea?Bone:LampGold;
        TArray<FHoop> Glass;
        for(int J=0;J<7;++J)
        {
            const double* Row=Sea?Float[J]:Barrel[J];
            Glass.Add(FHoop{Row[0]*R,Row[1]*R,Blend(Rim,Core,Lit[J]),Row[0]>.85?Belly:Row[0]>.6?Cap:Inner});
        }
        Spun(Id,Heart,Glass,Belly,-1.);
        Cage(Id,Heart,Glass,Belly/4,.065*R,.05*R,Frame0);
        if(Sea)Spun(Id,Heart,{{.885*R,-.55*R,Brass},{1.05*R,-.46*R,Brass},{.935*R,-.36*R,Brass}},Belly,-1.);
        Spun(Id,Heart,{{.36*R,1.02*R,Edge,Inner},{.62*R,1.05*R,Edge},{.56*R,1.17*R,Frame0},{.23*R,1.31*R,Frame0,Slim},{0.,1.4*R,Frame0}},Cap,0.);
        if(Hold==EHold::Set || Hold==EHold::Stood)
            Spun(Id,Heart,{{.1*R,1.34*R,Edge},{.17*R,1.46*R,Edge},{.13*R,1.55*R,Edge},{0.,1.6*R,Edge}},6,-1.);
        // The cup below the glass, and what there is under that.
        TArray<FHoop> Cup;
        if(Hold==EHold::Stood)Cup.Append({{.54*R,-1.9*R,Frame0},{.5*R,-1.78*R,Edge},{.15*R,-1.6*R,Frame0,Slim}});
        else if(Hold!=EHold::Set)Cup.Append({{0.,-1.9*R,Drop},{.11*R,-1.46*R,Drop,Slim}});
        Cup.Append({{.44*R,-1.32*R,Frame0},{.58*R,-1.14*R,Edge},{.36*R,-1.08*R,Edge,Inner}});
        Spun(Id,Heart,Cup,Cap,0.);
        Kit.Kindle(Id,Kit.At(Heart),R,Sea?0x3fe3d2:0xff8b2f);
    }
    // Hook sits inside the timber of the same panel, so no cord starts in the air.
    void Lamp(int Id,V Hook,double Length,double R,bool Sea,EHold Hold=EHold::Hung)
    {
        const V Heart=Hook-Up(Length+1.25*R);
        Cord(Id,[&](double U){return FMath::Lerp(Hook,Heart+Up(1.1*R),U);},1,1.5,Tar,5);
        Flame(Id,Heart,R,Sea,Hold);
    }
    // A carved arm that holds a lantern out from a wall or a post. It climbs out of Root like an
    // eel with two fins on its back, bears the lantern Far out and 8 up, and curls over beyond it
    // round a brass boss. Out is level. The knee under it keeps clear of the glass, and one that
    // is let into the head of a post has none.
    void Bracket(int Id,V Root,V Out,double Far,const Paint& Tone,bool Kneed=true)
    {
        if(!Ornate)return;
        const V Flank=Out^V::UpVector;
        auto Spot=[&](double X,double Z){return Root+Out*X+Up(Z);};
        const V Climb[]={Spot(-1.5,-4.5),Spot(.33*Far,-.8),Spot(.68*Far,6.2),Spot(Far,9.1),Spot(Far+7.45,9.56)};
        auto Path=[&](double U)
        {
            if(U<.5)return Curve(Climb,2.*U);
            // Three quarters of a turn that draws in as it goes.
            const double T=2.*U-1.,A=Pi*(1.5*T-.478),Reach=3.55-1.1*T;
            return Spot(Far+7.2+Reach*cos(A),13.1+Reach*sin(A));
        };
        auto Deep=[](double U){return 4.1-3.6*U;};
        Limb(Id,Path,V::UpVector,{0.,.125,.225,.3125,.3875,.5,.571,.643,.714,.786,.857,.929,1.},6,ShutTip,-.2,[&](double U,double W)
        {
            const double Rise=sin(2.*Pi*W);
            return FReach{(FMath::Abs(Rise)<.1?.75:1.155)*Deep(U),Shade(Tone,.16*Rise)};
        });
        Spun(Id,Spot(Far+7.2,13.1),{{0.,-2.7,Brass},{1.7,-1.9,Brass},{1.7,1.9,Brass},{0.,2.7,Brass}},7,-1.,FQuat::FindBetweenNormals(V::UpVector,Flank));
        for(int K=0;K<2;++K)
        {
            // Both fins sweep back toward the root.
            const double U=(Kneed?.17:.22)+.12*K,Size=1.-.18*K;
            const V At=Path(U),Run=(Path(U+.02)-Path(U-.02)).GetSafeNormal(),Back=Flank^Run;
            const V Fin[]={At+Back*(.7*Deep(U)),At-Run*(.4*Size)+Back*(Deep(U)+2.4*Size),At-Run*(2.4*Size)+Back*(Deep(U)+5.6*Size)};
            Weave(Id,2,4,ShutTip,.1,[&](int J,int N)
            {
                const V Arm=N%2?Flank*((N-2)*(J?.5:1.)):Run*((1-N)*(J?2.:4.)*Size);
                return FKnot{Fin[J]+(J==2?V::ZeroVector:Arm),Shade(K?TidePale:Tide,J==0?-.3:J==1?0.:.18)};
            });
        }
        if(!Kneed)return;
        const V Knee[]={Spot(-1.,-30.),Spot(.17*Far,-23.5),Spot(.36*Far,-11.5),Spot(.5*Far,1.5)};
        Limb(Id,[&](double U){return Curve(Knee,U);},V::UpVector,Evenly(5),5,0,-1.,[&](double U,double W)
        {
            return FReach{2.3+.8*sin(Pi*U),Shade(Tone,.14*sin(2.*Pi*W)-.04)};
        });
    }
    // One on a wall. Its board is cut to a waist, stands out from the proudest stones and is held
    // by a bolt at either end.
    void Sconce(int Id,const FBay& F,double Y,double Z,double R,bool Sea)
    {
        static constexpr double Outline[][2]={{5.,-29.},{3.8,-17.},{5.6,-6.},{4.5,3.},{0.,7.5},{-4.5,3.},{-5.6,-6.},{-3.8,-17.},{-5.,-29.},{0.,-37.5}};
        Weave(Id,2,10,ShutTip,.5,[&](int J,int K)
        {
            if(J==2)return FKnot{F.At(V(6.,Y,Z-14.)),Hulk};
            return FKnot{F.At(V(J?6.:-3.5,Y+Outline[K][0],Z+Outline[K][1])),J?Hulk:Shade(Hulk,-.25)};
        });
        for(double Rise:{3.4,-33.6})Spun(Id,F.At(V(5.8,Y,Z+Rise)),{{1.4,0.,Brass},{0.,1.2,Shade(Brass,.15)}},6,-1.,F.Turn*Outward());
        Bracket(Id,F.At(V(0,Y,Z)),F.Turn.GetAxisX(),2.2*R,Tar);
        Lamp(Id,F.At(V(R*2.2,Y,Z+8)),5,R,Sea);
    }
    // The fort's own sign, a thin moon lying over three wave crests. All of it is cut to a
    // keen ridge, and its edges sink into whatever it is laid on. Lay answers where a place
    // of the sign is: how far across, how far up and how far it stands out.
    template<class TLay>
    void Emblem(int Id,TLay Lay,double R,const Paint& Tone)
    {
        if(!Ornate)return;
        const int Steps=R>14.5?16:10,Rows=R>14.5?5:3;
        const Paint Low=Shade(Tone,-.2);
        Weave(Id,Steps,2,Unrolled,.85,[&](int J,int K)
        {
            const double T=2.*J/Steps-1.,A=1.5*Pi+T*2.2,Thick=.03+.4*(1.-T*T),Far=R*(1.-Thick*(1.-.5*K));
            return FKnot{Lay(Far*cos(A),Far*sin(A),K==1?.22*Thick*R:-1.),K==1?Tone:Low};
        });
        // Every crest leans the same way and curls over at its tip.
        static const V Spine[]={V(-.02,0,0),V(-.06,.14,0),V(.01,.28,0),V(.2,.32,0)};
        for(int N=-1;N<2;++N)
            Weave(Id,Rows,2,Unrolled|ShutTip,.85,[&](int J,int K)
            {
                const double U=double(J)/Rows,Half=(K-1)*.25*FMath::Pow(1.-U,.7);
                const V Here=Curve(Spine,U),Run=(Curve(Spine,U+.02)-Curve(Spine,U-.02)).GetSafeNormal();
                return FKnot{Lay(R*(Here.X+Run.Y*Half+.5*N),R*(Here.Y-Run.X*Half-1.45),J<Rows && K!=1?-1.:.12*R*sin(Pi*FMath::Sqrt(U))),K==1?Tone:Low};
            });
    }
    void Moon(int Id,const FBay& F,V Heart,double R,const Paint& Tone)
    {
        Emblem(Id,[&](double Y,double Z,double Proud){return F.At(Heart+V(Proud,Y,Z));},R,Tone);
    }
    // A webbed fin on three spines. Its seven places go from one end of the root to the other,
    // the spines run to every second tip and the web is cut back in between. Both of its faces
    // are one skin that is thick over the spines and closes along the edge. Every spine bows
    // toward the first place and flicks back at its tip.
    void Web(int Id,const V (&Root)[7],const V (&Tip)[7],V Face,double Thick,int Fold,int Rows)
    {
        if(!Ornate)return;
        const int Last=6*Fold,Cols=2*(Last+1);
        const V Spread=(Root[6]-Root[0]).GetSafeNormal();
        const bool Turn=((Spread^(Tip[3]-Root[3]))|Face)<0.;
        Weave(Id,Rows,Cols,0,.45,[&](int R,int K)
        {
            const bool Front=K<=Last;
            const int Place=(Front?K:Cols-1-K),Lane=Turn?Last-Place:Place;
            const double At=double(Lane)/Last,U=double(R)/Rows,Rib=.5+.5*cos(Pi*(6.*At-1.));
            const double Long=Lane==0 || Lane==Last?.5:FMath::Lerp(.6,1.,Rib*Rib);
            const V Foot=Curve(Root,At),Reach=(Curve(Tip,At)-Foot)*Long;
            const double Half=R==Rows?0.:Thick*(.3+.7*Rib)*(1.-.75*U);
            // It bellies forward a little on its way out.
            const V P=Foot+Reach*U+Face*((Front?Half:-Half)+.09*Reach.Size()*sin(Pi*U))-Spread*(.3*Reach.Size()*U*(1.-U));
            return FKnot{P,Shade(Blend(Tide,TidePale,(.15+.35*Rib)*U+.5*U*U),(Front?0.:-.12)+.16*(Rib-.6)-.3*(1.-Soft(0.,.45,U)))};
        });
    }
    // A wide-eyed marsh guardian, carved from one piece with a pale jaw set under it. It looks
    // out from piers, posts and gables, and its eyes keep to the same two colours as the
    // lanterns. The big ones hang overhead and have the most to them. The small ones are on
    // posts, at the height of a face, so all of their outlines are seen from close by. Neck is
    // how far behind the heart a wall lies, for one that is carved out of it. On a post there
    // is none, and the back of the head is round and sinks into the wood.
    void Guardian(int Id,const FBay& F,V Heart,double Size,Paint Skin,bool Sea,double Neck=0.)
    {
        if(!Ornate)return;
        const bool Fine=Size>.62;
        auto On=[&](double X,double Y,double Z){return F.At(Heart+V(X,Y,Z)*Size);};
        auto Along=[&](double X,double Y,double Z){return F.Turn.RotateVector(V(X,Y,Z)*Size);};
        const Paint Gullet=Shade(Madder,-.74),Pupil=Shade(Tar,-.8);
        // Bearings crowd together over the face. The back of the head has only a few.
        static constexpr double Close[]={0.,7.,14.,22.,31.,42.,55.,70.,88.,110.,140.,180.},Loose[]={0.,10.,21.,33.,47.,66.,92.,133.,180.};
        const int Half=Fine?11:8;
        auto Bearing=[&](int K)
        {
            const int J=K<=Half?K:2*Half-K;
            return (K<=Half?1.:-1.)*(Fine?Close[J]:Loose[J])*Pi/180.;
        };
        // Carved out of a wall, the head and the jaw both run back to it. They draw in behind the
        // cheeks and spread again to meet the stone. Answers how much of that way is behind a
        // bearing, and nothing for one on the face or on a post.
        auto Rooted=[&](int K,double Wide,double& Fore,double& Across)
        {
            const int Behind=Half-FMath::Min(K,2*Half-K);
            if(Neck<=0. || Behind>=(Fine?3:2))return 0.;
            const double Share=Behind==2?.45:1.;
            Fore=-Share*Neck/Size;
            Across=Wide*(Behind==2?.88:double(Behind))*(K>Half?-1.:1.);
            return Share;
        };
        // The height of every ring, how far it reaches to the front and half its width. They
        // climb from the roof of the mouth round the lip, up the muzzle and over the crown.
        static constexpr double Head[][3]={{-20.,0.,0.},{-25.,30.,25.},{-31.,41.5,31.},{-29.5,46.5,34.5},{-24.5,50.5,36.5},{-19.,52.,38.},{-13.,52.,39.},{-7.,49.5,40.},
            {-1.,44.,41.},{5.,37.,42.},{12.,31.,42.5},{20.,29.,41.},{27.5,28.,37.5},{35.,24.5,32.},{42.,18.,24.},{47.,10.,14.},{50.5,0.,0.}};
        static constexpr int HeadFew[]={0,2,3,5,7,9,10,11,13,14,15,16};
        Weave(Id,Fine?16:11,2*Half,ShutFoot|ShutTip,.35,[&](int R,int K)
        {
            const int Row=Fine?R:HeadFew[R];
            const double Z=Head[Row][0],Wide=Head[Row][2];
            if(Row==0)return FKnot{On(4,0,Z),Gullet};
            if(Row==16)return FKnot{On(-4,0,Z),Shade(Skin,.08)};
            const double A=Bearing(K),X=cos(A),Y=sin(A),Side=Wide*FMath::Abs(Y),Front=Soft(-.5,.15,X);
            // Deep sockets under a shelf of brow, a bridge that widens to two nostrils, a full
            // lip with a groove over it and a fold running down to its corner, and a gill
            // behind the cheek.
            const double Socket=Bump(Side-21.,11.)*Bump(Z-11.,10.),Fold=Bump(Side-27.,3.6)*Bump(Z+14.,10.);
            const double Shelf=Bump(Z-24.5-.28*(Side-12.),5.5)*Soft(3.,10.,Side)*(1.-Soft(36.,43.,Side));
            const double Bridge0=Bump(Side,5.)*Soft(-10.,2.,Z)*(1.-Soft(20.,32.,Z)),Wing=Bump(Side-9.,5.)*Bump(Z+6.,5.5);
            const double Lip=Bump(Z+27.5,3.6),Groove=Fine?Bump(Z+19.,2.6)*Soft(5.,13.,Side):0.;
            const double Cheek=Bump(Side-33.,7.)*Bump(Z+9.,9.),Gill=Bump(FMath::Abs(A)-1.54,.08)*Bump(Z,16.);
            // Soft flutes run from the brow back over the crown, and the light runs along them.
            const double Flute=(K%2?.5:-.5)*Front*Soft(16.,30.,Z)*(1.-Soft(40.,49.,Z));
            const double Out=Front*(-6.*Socket+4.5*Shelf+3.5*Bridge0+3.*Wing+3.*Lip-1.2*Groove+3.*Cheek-2.*Fold)-2.6*Gill+Flute;
            // The sides lie in the shade of whatever the head grows out of.
            const double Light=Front*(-.42*Socket+.12*Shelf+.1*Bridge0+.08*Wing+.14*Lip-.12*Groove+.08*Cheek-.34*Fold)-.42*Gill+.12*Flute+.0016*(Z-20.)-.3*(1.-Front);
            double Fore=(X>0.?Head[Row][1]:.71*Wide)*X+Out*X,Across=Wide*Y+Out*Y;
            Rooted(K,Wide,Fore,Across);
            // The upper lip arches over the tusks and turns up at either corner.
            const double Snarl=4.2*Bump(Side-18.,8.5)+7.*Soft(22.,36.,Side);
            const V P=On(Fore,Across,Z+Front*Snarl*(1.-Soft(-24.,-6.,Z)));
            if(Row<3)return FKnot{P,Row==1?Gullet:Shade(Skin,-.4)};
            return FKnot{P,Shade(Blend(Skin,Bleach,.4*Front*(1.-Soft(-29.,-16.,Z))),Light)};
        });
        // The jaw is a scoop from the chin up over its lip and down to the floor of the mouth.
        // It closes against the head behind the cheeks. A throat that goes back to a wall rises
        // on its way, so there is no gap over the people who walk below.
        static constexpr double Chin[][3]={{-53.,0.,0.},{-50.5,17.,17.},{-46.5,28.,25.},{-41.,33.,29.},{-36.5,34.5,30.5},{-34.5,33.,29.5},{-36.,29.,26.},{-44.,0.,0.}};
        static constexpr int ChinFew[]={0,1,3,5,6,7};
        Weave(Id,Fine?7:5,2*Half,ShutFoot|ShutTip,.35,[&](int R,int K)
        {
            const int Row=Fine?R:ChinFew[R];
            if(Row==0 || Row==7)return FKnot{On(11,0,Chin[Row][0]),Row?Gullet:Shade(Bleach,-.3)};
            const double A=Bearing(K),X=cos(A),Y=sin(A),Front=Soft(-.5,.15,X);
            const double Z=Chin[Row][0],Wide=Chin[Row][2],Lift=6.*Front*Soft(15.,30.,Wide*FMath::Abs(Y))+5.*(1.-Front);
            double Fore=10.+(X>0.?Chin[Row][1]:.8*Wide)*X,Across=Wide*Y;
            const double High=FMath::Lerp(Z+Lift*Soft(-51.,-38.,Z),-29.5,.65*Rooted(K,.9*Wide,Fore,Across));
            return FKnot{On(Fore,Across,High),Row==6?Gullet:Shade(Bleach,(Row<3?-.22:Row<4?-.06:.1)-.3*(1.-Front))};
        });

        const V Ahead=F.Turn.GetAxisX(),Above=F.Turn.GetAxisZ();
        // One that hangs over people's heads looks down at whoever walks up to it.
        const double Stoop=FMath::Clamp((Heart.Z-190.)/420.,0.,.3);
        for(double S:{-1.,1.})
        {
            // The eye is a ball that looks a little to its own side. The light of the iris
            // stands inside a dark ring, behind an upright slit.
            const V Gaze=F.Turn.RotateVector(V(1.,.14*S,-.03-Stoop).GetSafeNormal()),Aside=(Above^Gaze).GetSafeNormal(),Rise=Gaze^Aside,Middle=On(22,S*21,11);
            auto Eye=[&](double Deep,double X,double Y,double Proud)
            {
                return Middle+(Gaze*(Deep*(12.+Proud))+(Aside*X+Rise*Y)*(16.+Proud))*Size;
            };
            const Paint& Iris=Sea?TideHeart:AmberHeart;
            // The dark ring is broad enough to be seen from across a room, and the ball goes on
            // until it is inside the cheek.
            static constexpr double Rings[]={112.,84.,60.,39.,36.,30.,27.5,15.,0.},RingsFew[]={112.,72.,39.,36.,30.,27.,0.};
            const int Last=Fine?8:6,Round=Fine?16:14,Dark=Fine?4:3;
            Weave(Id,Last,Round,ShutTip,-.2,[&](int R,int K)
            {
                const double Off=(Fine?Rings[R]:RingsFew[R])*Pi/180.,A=2.*Pi*K/Round;
                const V P=Eye(cos(Off),sin(Off)*cos(A),sin(Off)*sin(A),R>Dark+1?.8:0.);
                if(R==Dark || R==Dark+1)return FKnot{P,Pupil};
                // The lid throws its shade over the upper half.
                const double Under=Soft(0.,.9,sin(A));
                if(R>Dark)return FKnot{P,Shade(Iris,R==Dark+2?-.16-.24*Under:0.)};
                return FKnot{P,Shade(Bone,(R==0?-.6:R==1?-.16:0.)-(R<2?.3:.16)*Under)};
            });
            Weave(Id,4,2,Unrolled|ShutFoot|ShutTip,-.2,[&](int R,int K)
            {
                const double Y=.4*(.5*R-1.),X=R%4?(K-1)*(R==2?.1:.075):0.;
                return FKnot{Eye(FMath::Sqrt(1.-X*X-Y*Y),X,Y,1.5),Pupil};
            });
            // A heavy lid is hooded over it, and a big one has a lower lid as well.
            Limb(Id,[&](double U)
            {
                const double A=Pi*FMath::Lerp(-.06,1.06,U),X=.97*cos(A),Y=.8*sin(A);
                return Eye(FMath::Sqrt(FMath::Max(.04,1.-X*X-Y*Y)),X,Y,.4);
            },Ahead,Evenly(8),Fine?6:5,ShutFoot|ShutTip,-.2,[&](double U,double W)
            {
                return FReach{3.7*Size*FMath::Sqrt(sin(Pi*(.07+.86*U))),Shade(Skin,.1*sin(2.*Pi*W)-.08)};
            });
            if(Fine)Limb(Id,[&](double U)
            {
                const double A=Pi*FMath::Lerp(1.1,1.9,U),X=.95*cos(A),Y=.88*sin(A);
                return Eye(FMath::Sqrt(FMath::Max(.04,1.-X*X-Y*Y)),X,Y,.2);
            },Ahead,Evenly(6),5,ShutFoot|ShutTip,-.2,[&](double U,double W)
            {
                return FReach{2.3*Size*FMath::Sqrt(sin(Pi*(.07+.86*U))),Shade(Skin,.1*sin(2.*Pi*W)-.12)};
            });
            // A scowl that is drawn out to a point above the temple.
            const V Scowl[]={On(33,S*3,17.5),On(35,S*13,22.5),On(32,S*25,31),On(24,S*37,39),On(10,S*48,48)};
            Limb(Id,[&](double U){return Curve(Scowl,U);},Above,Evenly(Fine?10:8,1.15),Fine?7:6,ShutFoot|ShutTip,.3,[&](double U,double W)
            {
                const double Up0=sin(2.*Pi*W);
                return FReach{6.8*Size*FMath::Pow(sin(Pi*(.15+.82*U)),.8)*(.82+.28*Up0*Up0),Shade(Tar,.22*FMath::Max(0.,Up0)-.12+(Fine?.07*cos(9.*Pi*U):0.))};
            });
            const V Ear[7]={On(-4,S*35,-19),On(-4,S*36,-12),On(-4,S*37,-3),On(-4,S*38,6),On(-4,S*37,15),On(-4,S*34,24),On(-4,S*31,30)};
            const V Spike[7]={On(-12,S*52,-36),On(-20,S*70,-30),On(-22,S*67,-12),On(-20,S*66,6),On(-22,S*64,24),On(-20,S*62,42),On(-12,S*47,45)};
            Web(Id,Ear,Spike,Ahead,2.3*Size,2,Fine?4:2);
            // Tusks stand up out of the lower jaw, and the big ones have teeth above as well.
            const Paint Root=Shade(Bone,-.3);
            Fang(Id,On(39,S*12,-36),On(52,S*15,-12),Along(5,S,-2),3.7*Size,Root,Bone,Fine?6:5,Fine?4:3);
            Fang(Id,On(28,S*24,-34),On(39,S*31,-15),Along(4,S*2.5,-2),2.9*Size,Root,Bone,Fine?6:5,Fine?4:3);
            // The rims of the nostrils begin well inside the muzzle.
            const FQuat Flare=FQuat::FindBetweenNormals(V::UpVector,F.Turn.RotateVector(V(.92,.2*S,.33).GetSafeNormal()));
            if(!Fine)
            {
                Spun(Id,On(47,S*8.6,-4),{{4.6*Size,-4.6*Size,Shade(Skin,-.12)},{3.8*Size,1.2*Size,Shade(Skin,.1)},{0.,-.4*Size,Pupil}},7,-.2,Flare);
                continue;
            }
            Spun(Id,On(48.5,S*8.6,-4),{{4.8*Size,-4.6*Size,Shade(Skin,-.12)},{4.3*Size,1.1*Size,Shade(Skin,.1)},{2.7*Size,.9*Size,Shade(Skin,-.5)},{0.,-.8*Size,Pupil}},8,.2,Flare);
            Fang(Id,On(44.5,S*5.2,-28),On(46.5,S*5.4,-39.5),Along(1.5,0,0),2.5*Size,Root,Bone);
            Fang(Id,On(37.5,S*20,-23.5),On(40.5,S*21,-34.5),Along(1.5,S*.6,0),2.2*Size,Root,Bone);
        }
        // The crest of one on a wall stands along the top of the neck, and all of it is in front
        // of the stone. On a post most of it is inside the wood, so a small one is cut plainer.
        const bool Walled=Neck>0.;
        auto Along0=[&](double X,double Z){return On(Walled && X<0.?.62*X:X,0,Z);};
        const V Nape[7]={Along0(22,33),Along0(16,40),Along0(6,44),Along0(-6,45),Along0(-16,Walled?45:41),Along0(-21,Walled?45:34),Along0(-25,Walled?45:26)};
        const V Crest[7]={Along0(14,56),Along0(-4,74),Along0(-13,70),Along0(-24,68),Along0(-34,66),Along0(-44,62),Along0(-44,Walled?54:44)};
        Web(Id,Nape,Crest,F.Turn.GetAxisY(),2.6*Size,(Fine || Walled)?2:1,Fine?4:2);
    }
    // Sailcloth on a turned batten. It hangs in soft folds, has a pale bolt sewn in, a piped
    // hem and a swallow tail, and the sign on it follows the folds. It is part of the wall
    // and not cloth of its own, so it costs no draw and hangs still.
    void Banner(int Id,const FBay& F,double Y,double Top,double Half,double Drop,const Paint& Cloth)
    {
        if(!Ornate)return;
        auto Hang=[&](double T,double Lane,double Proud)
        {
            const double Tail=1.-.16*T*T*(1.-FMath::Abs(Lane));
            const double Fold=5.*T*sin(4.6*T+1.3*Lane)+2.6*FMath::Sqrt(FMath::Max(0.,T))*sin(5.6*Lane+1.7*T+.6);
            return F.At(V(11.+Fold+Proud,Y+Lane*Half*(1.-.12*T),Top-Drop*T*Tail));
        };
        // A colour changes within a finger's breadth, between two rows that lie close together.
        // One and a half folds lie side by side, and it takes eight lanes to bend them. Two of
        // those meet in the very middle, where the tail is cut.
        static constexpr double Falls[]={0.,.1,.2,.3,.4,.5,.596,.604,.7,.796,.804,.9,1.},Lanes[]={-1.,-.87,-.84,-.63,-.42,-.21,0.,.21,.42,.63,.84,.87,1.};
        constexpr int Rows=int(UE_ARRAY_COUNT(Falls))-1,Cols=int(UE_ARRAY_COUNT(Lanes))-1;
        Weave(Id,Rows,Cols,Unrolled,-.2,[&](int R,int K)
        {
            const double T=Falls[Rows-R],Lane=Lanes[K];
            const Paint& Bolt=T>.6 && T<.8?Sailcloth:Cloth;
            return FKnot{Hang(T,Lane,0.),Shade(Bolt,(FMath::Abs(Lane)>.855?-.3:0.)-.12*Soft(.55,1.,T))};
        });
        const double End=Half+8.;
        Spun(Id,F.At(V(8,Y,Top+2)),{{0.,-End-5.,Bleach},{3.4,-End-3.6,Bleach},{4.8,-End,Bleach},{3.2,3.2-End,Drift},{3.9,5.-End,Bleach},
            {3.9,End-5.,Bleach},{3.2,End-3.2,Drift},{4.8,End,Bleach},{3.4,End+3.6,Bleach},{0.,End+5.,Bleach}},8,.5,F.Turn*FQuat::FindBetweenNormals(V::UpVector,V::RightVector));
        Emblem(Id,[&](double Across,double Rise,double Proud)
        {
            const double T=.33-Rise/Drop;
            return Hang(T,Across/(Half*(1.-.12*T)),Proud+.5);
        },Half*.52,Bone);
    }
    // Streams down the island's wind, so every flag on the map agrees. The roughness of cloth
    // is its sway, none at the hoist and most of it at the fly.
    void Pennant(int Id,V Hoist,double Long,double Half,const Paint& Tone)
    {
        if(!Ornate)return;
        const V Lee=Kit.Heading.UnrotateVector(V(.912,.41,0.)),Aside=V::UpVector^Lee;
        auto Fly=[&](double T,double Lane)
        {
            const double Deep=Half*(1.-.55*T)*FMath::Lerp(1.,.15,Soft(.84,1.,T));
            return Hoist+Lee*(Long*T)+Aside*(T*(10.*sin(5.6*T)+2.6*sin(8.*T+1.3*Lane)))+Up(Lane*Deep-T*T*Long*.14);
        };
        auto& Cloth=Kit.Ribbon(Id);
        const int First=Cloth.P.Num();
        static constexpr double Runs[]={0.,.07,.14,.211,.219,.286,.353,.361,.43,.5,.57,.639,.647,.714,.782,.79,.86,.93,1.};
        for(int J=0;J<int(UE_ARRAY_COUNT(Runs));++J)
        for(int K=0;K<3;++K)
        {
            const double T=Runs[J],Lane=K-1.;
            const V Normal=((Fly(T,Lane+.1)-Fly(T,Lane-.1))^(Fly(T+.01,Lane)-Fly(T-.01,Lane))).GetSafeNormal();
            Paint Strip=(T>.215 && T<.357) || (T>.643 && T<.786)?Sailcloth:Tone;
            Strip.Rough=float(T*.9);
            Cloth.Vertex(Kit.At(Fly(T,Lane)),Kit.Heading.RotateVector(Normal),Strip);
            if(!J || K==2)continue;
            const int N=First+3*J-3+K;
            Cloth.Tri(N,N+4,N+1);
            Cloth.Tri(N,N+3,N+4);
        }
    }
    // Rope between two standing things. It is gone as soon as either end is.
    void Festoon(int First,int Second,V From,V To,double Slack,int Lights)
    {
        const int Line=Kit.Tether(First,Second);
        if(!Ornate)return;
        auto Hang=[&](double T){return FMath::Lerp(From,To,T)-Up(4.*Slack*T*(1.-T));};
        Cord(Line,Hang,14,1.7,Rope);
        const V Along=(To-From).GetSafeNormal2D(),Face=V::UpVector^Along;
        for(int K=0;K<Lights;++K)
        {
            Lamp(Line,Hang((K+.5)/Lights),4,K%2?11.:14.,K%2==0,EHold::Far);
            for(double T:{.2,.8})
            {
                // A scrap of cloth, folded over the rope and full in the middle.
                const V Knot=Hang((K+T)/Lights);
                const Paint& Scrap=K%2?Dyed:Madder;
                Weave(Line,3,4,ShutFoot,-.2,[&](int R,int J)
                {
                    const double U=R/3.,Half=R?10.*FMath::Pow(U,.8):0.;
                    return FKnot{Knot+Along*(J%2?0.:(1-J)*Half)+Face*((J%2?(2-J)*1.1*U:0.)+3.*(1.-U)*(1.-U))-Up(28.*(1.-U)),Shade(Scrap,.12*U-.08)};
                });
            }
        }
    }

    // ---- Walls ----------------------------------------------------------
    // A cushion of weed on a ledge at height Z that stands Proud of its face. It swells over
    // the edge and trails down in uneven locks.
    void Moss(int Id,const FBay& F,double Y0,double Y1,double Z,double Proud,double Trail,int Seed)
    {
        constexpr int Cols=5;
        Weave(Id,2,Cols,Unrolled,-.2,[&](int R,int K)
        {
            const double Luck=Chance(Seed*37+K),Swell=K==0 || K==Cols?.15:.65+.5*Luck;
            const double Y=FMath::Lerp(Y0,Y1,(K+(K%Cols?.5*(Luck-.5):0.))/Cols),Drop=Trail*(K==0 || K==Cols?.3:.45+.9*Chance(Seed*41+K));
            if(R==0)return FKnot{F.At(V(Proud-.5,Y,Z-Drop)),Shade(Weed,-.34)};
            if(R==1)return FKnot{F.At(V(Proud+3.1*Swell,Y,Z-.3*Drop)),Shade(Weed,.2*Luck-.04)};
            return FKnot{F.At(V(-.5,Y,Z+2.6)),Shade(Weed,-.1)};
        });
    }
    // Broken courses. The lowest is always wet, and weed climbs a little higher.
    void Courses(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,double Size,int Seed)
    {
        if(!Ornate)return;
        const int Rows=FMath::Max(1,FMath::RoundToInt32((Z1-Z0)/Size));
        const double Tall=(Z1-Z0)/Rows;
        for(int J=0;J<Rows;++J)
        {
            // Three widths of block, so the joints of two rows seldom meet.
            const int Count=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/(Size*(1.5+.27*((J*2+Seed)%3)))));
            const double Long=(Y1-Y0)/Count,Low=Z0+J*Tall;
            for(int K=0;K<Count;++K)
            {
                const int Pick=Seed+J*11+K*5;
                const double Near=Y0+K*Long,Proud=1.4+(Pick%4)*1.2;
                Dress(Id,F,V(-1,Near+1.4,Low+1.4),V(Proud,Near+Long-1.4,Low+Tall-1.4),Low<26.?Wet:Rubble(Pick));
                if(Low<110. && Pick%3==0)Moss(Id,F,Near+4,Near+Long*(.5+.1*(Pick%4))+1,Low+Tall-1.4,Proud,11.,Pick+int(Low));
            }
        }
    }
    // Lapped boards. No two neighbours came from the same ship.
    void Siding(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,int Seed)
    {
        if(!Ornate)return;
        const int Rows=FMath::Max(1,FMath::RoundToInt32((Z1-Z0)/42.));
        const double Tall=(Z1-Z0)/Rows;
        const FQuat Lap(V::RightVector,-.045);
        for(int J=0;J<Rows;++J)
        {
            const int Pick=Seed+J*3;
            const double Low=Z0+J*Tall,Cut=Y0+(Y1-Y0)*(.28+.11*(Pick*7%5));
            const bool Jointed=Y1-Y0>230.;
            Dress(Id,F,V(-1,Y0+.8,Low+.4),V(3.4,(Jointed?Cut:Y1)-.8,Low+Tall+.8),Timber(Pick),Lap);
            if(Jointed)Dress(Id,F,V(-1,Cut+.8,Low+.4),V(3.4,Y1-.8,Low+Tall+.8),Timber(Pick+4),Lap);
        }
    }
    // Stout frame through the wall, and a lid propped up on two cords outside.
    void GunPort(int Id,const FBay& F,const FGap& Gap,double Deep,bool Lid)
    {
        if(!Ornate)return;
        const double Heart=(Gap.From+Gap.To)*.5,Half=(Gap.To-Gap.From)*.5;
        Dress(Id,F,V(-Deep-6,Gap.From-9,Gap.Sill-10),V(9,Gap.To+9,Gap.Sill+.8),Bleach);
        Dress(Id,F,V(-Deep-5,Gap.From-9,Gap.Head-.8),V(8,Gap.To+9,Gap.Head+10),Hulk);
        for(double S:{-1.,1.})
            Dress(Id,F,V(-Deep-5,Heart+S*(Half-.8),Gap.Sill),V(8,Heart+S*(Half+9),Gap.Head),Drift);
        if(!Lid)return;
        constexpr double Open=.52,Reach=27.;
        const V Hinge(6,Heart,Gap.Head+13);
        const FQuat Lean(V::RightVector,-Open);
        Kit.Box(Id,F.At(Hinge+Lean.RotateVector(V(Reach,0,0))),V(Reach,Half-4,2.6),Tide,F.Turn*Lean);
        Kit.Box(Id,F.At(Hinge+Lean.RotateVector(V(Reach,0,-3.4))),V(Reach-7,Half-15,1.),TidePale,F.Turn*Lean);
        for(double S:{-1.,1.})
            Pole(Id,F.At(Hinge+Lean.RotateVector(V(Reach*1.8,S*(Half-14),2))),F.At(V(0,Heart+S*(Half-14),Gap.Head+58)),1.1,Rope,3);
    }
    // Two ribs from a broken hull make a door. They stand clear of the opening.
    void Portal(int Id,const FBay& F,double Half,double Head,bool Grand)
    {
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            Dress(Id,F,V(-3,S*Half,0),V(9,S*(Half+17),Head+3),Drift);
            Dress(Id,F,V(-3,S*(Half-.5),0),V(12,S*(Half+21),24),Hulk);
            Dress(Id,F,V(8,S*(Half+4),Head*.42),V(11,S*(Half+13),Head*.42+34),Tide);
        }
        Dress(Id,F,V(-3,-Half-30,Head+.5),V(12,Half+30,Head+18),Bleach);
        if(!Grand)return;
        // The brow is scarfed from eight lengths, but it is one sweep from end to end.
        constexpr int Ribs=8;
        for(int K=0;K<Ribs;++K)
            Baulk(Id,[&](double U)
            {
                const double Place=2.*(K+U)/Ribs-1.;
                return F.At(V(8,Place*(Half+44),Head+21+30.*(1.-Place*Place)));
            },2,V::UpVector,7,6,K%2?Hulk:Tar);
        Guardian(Id,F,V(14,0,Head+34),.5,Verdigris,false,15);
        for(double S:{-1.,1.})Sconce(Id,F,S*(Half+50),Head-14,14,false);
    }
    // One wall seen from outside, with at most one opening. Everything on it, on
    // both faces, belongs to the panel.
    void Wall(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,double Deep,const FGap& Gap,bool Rock,int Seed)
    {
        const FBay Room=F.Behind(Deep);
        const double Floor=FMath::Max(Z0,0.);
        auto Piece=[&](double A,double B,double Low,double High,int Salt)
        {
            if(B-A<1. || High-Low<1.)return;
            Hew(Id,F,V(-Deep,A,Low),V(0,B,High),Rock?Mortar:Tar);
            const double Foot=FMath::Max(Low,-8.);
            if(Rock)
            {
                Courses(Id,F,A,B,Foot,High,54.,Seed+Salt);
                Courses(Id,Room,-B,-A,Foot,High,80.,Seed+Salt+3);
                return;
            }
            Siding(Id,F,A,B,Foot,High,Seed+Salt);
            Siding(Id,Room,-B,-A,Foot,High,Seed+Salt+5);
        };
        if(Gap.Head<=0.)
        {
            Piece(Y0,Y1,Z0,Z1,0);
            return;
        }
        Piece(Y0,Gap.From,Z0,Z1,0);
        Piece(Gap.To,Y1,Z0,Z1,7);
        Piece(Gap.From,Gap.To,Z0,Gap.Sill,13);
        Piece(Gap.From,Gap.To,Gap.Head,Z1,19);
        if(Gap.Sill>Floor+1.)
        {
            GunPort(Id,F,Gap,Deep,Seed%2==0);
            return;
        }
        const double Heart=(Gap.From+Gap.To)*.5,Half=(Gap.To-Gap.From)*.5;
        Portal(Id,F.Moved(Heart,Floor),Half,Gap.Head-Floor,Seed%2==0);
        Portal(Id,Room.Moved(-Heart,Floor),Half,Gap.Head-Floor,false);
    }
    // A wall whose outer skin lies at X=Face and looks along Facing, 1 or -1.
    void AcrossX(int Id,double Facing,double Face,double Y0,double Y1,double Z0,double Z1,double Deep,const FGap& Gap,bool Rock,int Seed)
    {
        const double A=Facing*Y0,B=Facing*Y1,C=Facing*Gap.From,D=Facing*Gap.To;
        Wall(Id,FBay(V(Face,0,0),Facing>0.?0.:Pi),FMath::Min(A,B),FMath::Max(A,B),Z0,Z1,Deep,
            {FMath::Min(C,D),FMath::Max(C,D),Gap.Sill,Gap.Head},Rock,Seed);
    }
    // The same for a wall at Y=Face. Its own Y axis runs against X on the +Y side.
    void AcrossY(int Id,double Facing,double Face,double X0,double X1,double Z0,double Z1,double Deep,const FGap& Gap,bool Rock,int Seed)
    {
        const double A=-Facing*X0,B=-Facing*X1,C=-Facing*Gap.From,D=-Facing*Gap.To;
        Wall(Id,FBay(V(0,Face,0),Facing*Quarter),FMath::Min(A,B),FMath::Max(A,B),Z0,Z1,Deep,
            {FMath::Min(C,D),FMath::Max(C,D),Gap.Sill,Gap.Head},Rock,Seed);
    }

    // ---- Decks, posts, breastworks and stairs ---------------------------
    void Boards(int Id,V Lo,V Hi,bool Along,int Seed)
    {
        if(!Ornate)return;
        const double Span=Along?Hi.Y-Lo.Y:Hi.X-Lo.X,Long=Along?Hi.X-Lo.X:Hi.Y-Lo.Y;
        const int Count=FMath::Max(3,FMath::RoundToInt32(Span/44.));
        auto Lay=[&](double A,double B,double C,double D,Paint Tone)
        {
            const double Z=Hi.Z+.6;
            if(Along)Leaf(Id,V(Lo.X+C,Lo.Y+A,Z),V(Lo.X+D,Lo.Y+A,Z),V(Lo.X+D,Lo.Y+B,Z),V(Lo.X+C,Lo.Y+B,Z),Tone);
            else Leaf(Id,V(Lo.X+A,Lo.Y+C,Z),V(Lo.X+B,Lo.Y+C,Z),V(Lo.X+B,Lo.Y+D,Z),V(Lo.X+A,Lo.Y+D,Z),Tone);
        };
        for(int K=0;K<Count;++K)
        {
            const double A=Span*K/Count+1.3,B=Span*(K+1)/Count-1.3,Cut=Long*(.3+.1*((Seed+K*3)%5));
            Lay(A,B,1,Cut-1.2,Timber(Seed+K));
            Lay(A,B,Cut+1.2,Long-1,Timber(Seed+K*2+3));
        }
        // The undercroft looks up at pale boards on dark joists.
        const double Under=Lo.Z-.5;
        Leaf(Id,V(Lo.X,Lo.Y,Under),V(Lo.X,Hi.Y,Under),V(Hi.X,Hi.Y,Under),V(Hi.X,Lo.Y,Under),Soffit);
        for(int K=0;K<4;++K)
        {
            const double At=Long*(K+.5)/4.;
            if(Along)Trim(Id,V(Lo.X+At-7,Lo.Y+2,Lo.Z-15),V(Lo.X+At+7,Hi.Y-2,Lo.Z),Hulk);
            else Trim(Id,V(Lo.X+2,Lo.Y+At-7,Lo.Z-15),V(Hi.X-2,Lo.Y+At+7,Lo.Z),Hulk);
        }
    }
    int Decking(V Lo,V Hi,bool Along,int Seed)
    {
        const int Id=Kit.Panel(Part::Floor);
        Mass(Id,Lo,Hi,Hulk);
        Boards(Id,Lo,Hi,Along,Seed);
        return Id;
    }
    // Turns of rope drawn tight round a post, one above the other from the height Z.
    void Lashing(int Id,V Foot,double Z,double R,int Turns,int Steps=12)
    {
        if(!Ornate)return;
        TArray<FHoop> Rows;
        for(int J=0;J<=2*Turns;++J)
            Rows.Add(FHoop{J%2?R+3.6:R+(J%(2*Turns)?.9:-1.),Z+3.2*J,Shade(Rope,J%2?.08:-.36)});
        Spun(Id,Foot,Rows,Steps,-1.);
    }
    // One continuous skin from the buried end to the dry lathe. The dark wash
    // climbs highest in the flutes. A rolled hem of weed hangs over the stain.
    void TideFoot(int Id,V Foot,double Dry,double R,int Seed)
    {
        const int Key=Seed*53+int(Foot.X)+3*int(Foot.Y);
        const double Phase=2.*Pi*Chance(Key+18),Rise=Dry+Foot.Z;
        Weave(Id,7,12,0,-.35,[&](int J,int K)
        {
            const double A=K*Pi/6.,Fleck=Chance(Key+K);
            const double Wave=.5+.32*cos(2.*A+Phase)+.18*sin(3.*A-Phase);
            const double Crest=Dry-Rise*(.09+.12*Wave+.04*Fleck);
            const double Hem=Crest-Rise*(.09+.17*Wave+.15*Chance(Key+34+K));
            // The upper lathe starts at world +X. Share its exact rim, including at the seam.
            const V Out=Kit.Heading.UnrotateVector(Compass(A));
            auto Pin=[&](double Z,double Radius,Paint Hue){return FKnot{Foot+Up(Z)+Out*Radius,Hue};};
            if(J==0)return Pin(0.,R*1.2,Silt);
            if(J==1)return Pin(.16*Rise-Foot.Z,R*1.15,Blend(Silt,Wet,.19+.3*Fleck));
            if(J==2)return Pin(Hem,R*1.11,Blend(Silt,Wrack,.25+.48*Wave));
            if(J==3)return Pin(Hem+1.6,R*1.1+1.6,Shade(Wrack,.28*Fleck));
            if(J==4)return Pin(Crest-1.8,R*1.1+2.2+1.5*Wave,Blend(Weed,NewGrowth,.21+.63*Fleck));
            if(J==5)return Pin(Crest,R*1.09+1.2,Blend(Weed,NewGrowth,.36+.61*Wave));
            if(J==6)return Pin(Crest+1.2,R*1.08,Shade(Wet,-.24));
            return Pin(Dry,R*1.08,Timber(Seed));
        });
    }
    // A round log in a square collider. Driven piles start under the terrain and
    // wear the tide line. Arm asks for two knees below the deck, along that way.
    // A post on the Edge of its deck has only the one that Arm points to.
    int Post(V Foot,double Top,double R,int Seed,V Arm=V::ZeroVector,bool Edge=false)
    {
        const int Id=Kit.Panel(Part::Timber);
        const double Tall=Top-Foot.Z;
        Kit.Block(Id,Foot+Up(Tall*.5),V(R,R,Tall*.5));
        if(!Ornate)return Id;
        const bool Driven=Foot.Z<0.;
        const double Waist=Driven?FMath::Min(Tall*.3,112.):Tall*.14;
        if(Driven)TideFoot(Id,Foot,Waist-1,R,Seed);
        else Turned(Id,Foot,0,Waist,R*1.2,R*1.08,Tar,12);
        Turned(Id,Foot,Waist-1,Tall-20,R*1.08,R*.98,Timber(Seed),12);
        Lashing(Id,Foot,Tall-54,R,3);
        Trim(Id,Foot+V(-R-8,-R-8,Tall-20),Foot+V(R+8,R+8,Tall),Bleach);
        if(Arm.IsNearlyZero())return Id;
        for(double S:{-1.,1.})
        {
            if(Edge && S<0.)continue;
            Spar(Id,Foot+Up(Tall-92),Foot+Arm*(S*78.)+Up(Tall-8),6.5,8,Drift);
        }
        return Id;
    }
    // Breastwork on a deck edge, X outwards. Plain boards to fire over, or a low
    // sill with tall painted shields to stand behind.
    void Bulwark(int Id,const FBay& F,double Half,int Shields,int Seed)
    {
        const double Sill=Shields?58.:94.,Top=144.;
        Hew(Id,F,V(-6,-Half,0),V(6,Half,Sill),Hulk);
        const double Pitch=2.*Half/FMath::Max(1,Shields),Reach=FMath::Min(Pitch*.29,62.);
        for(int K=0;K<Shields;++K)
        {
            const double Y=(K+.5)*Pitch-Half;
            Hew(Id,F,V(-5,Y-Reach,Sill),V(5,Y+Reach,Top),Timber(Seed+K));
            if(!Ornate)continue;
            const FBay Boss=F.Moved(Y,(Sill+Top)*.5+1);
            Dress(Id,Boss,V(-8,-Reach-3,36),V(8,Reach+3,43),Bleach);
            for(double S:{-1.,1.})Dress(Id,Boss,V(-7,S*(Reach-5),-43),V(7,S*(Reach+2),37),Tar);
            // A round shield with a rolled rim.
            const Paint& Field=(Seed+K)%2?Tide:Madder;
            Spun(Id,Boss.At(V(5,0,-4)),{{29.6,-.6,Shade(Field,-.3)},{29.8,1.9,Shade(Field,-.05)},{27.6,3.3,Shade(Field,.12)},{25.4,1.9,Field},
                {0.,2.7,Shade(Field,.05)}},18,.9,Boss.Turn*Outward());
            Moon(Id,Boss,V(8.2,0,0),14,Bone);
        }
        if(!Ornate)return;
        Dress(Id,F,V(-10,-Half,Sill-3),V(10,Half,Sill+3.5),Bleach);
        for(double S:{-1.,1.})
        {
            Dress(Id,F,V(S*5,-Half+2,5),V(S*8.5,Half-2,Sill*.46),Timber(Seed+3));
            Dress(Id,F,V(S*5,-Half+2,Sill*.5),V(S*8,Half-2,Sill-5),Timber(Seed+5));
        }
        const int Studs=FMath::Max(2,FMath::RoundToInt32(Half/62.));
        for(int K=0;K<Studs;++K)
        {
            const double Y=Studs>1?FMath::Lerp(-Half+6.,Half-6.,double(K)/(Studs-1)):0.;
            Dress(Id,F,V(-10,Y-5,-16),V(11,Y+5,Sill-3),Tar);
        }
    }
    // One of the six flights, all of one pitch. Stone cribs fill the low wedge
    // under the first treads. Past them there is standing room again.
    int Flight(V Foot,double Yaw,double Width,int Seed)
    {
        const int Id=Kit.Stairs(Foot,Yaw,StairRun,StairRise,Width,Drift,Hulk);
        const FBay F(Foot,Yaw);
        const FQuat Climb=F.Turn*FQuat(V::RightVector,-FMath::Atan2(StairRise,StairRun));
        const V Middle=F.At(V(StairRun*.5,0,StairRise*.5));
        auto Beside=[&](double S,double Out,double Raise)
        {
            return Middle+F.Turn.GetAxisY()*(S*(Width*.5+Out))+Climb.GetAxisZ()*Raise;
        };
        for(double S:{-1.,1.})Kit.Solid(Id,Beside(S,7,33),V(300,7,43),Timber(Seed),Climb);
        const double Reach=Width*.5-5.;
        Hew(Id,F,V(130,-Reach,-16),V(250,Reach,60),Mortar);
        Hew(Id,F,V(250,-Reach,-16),V(370,Reach,136),Mortar);
        if(!Ornate)return Id;
        for(double S:{-1.,1.})
        {
            Kit.Box(Id,Beside(S,7,78),V(304,10,4),Bleach,Climb);
            Kit.Box(Id,Beside(S,14.5,8),V(298,1.8,15),Timber(Seed+2),Climb);
            Kit.Box(Id,Beside(S,14.5,48),V(298,1.8,17),Timber(Seed+5),Climb);
            for(int K=0;K<4;++K)
            {
                const double X=92+K*125.;
                Dress(Id,F,V(X-6,S*(Width*.5-1),X*StairRise/StairRun-20),V(X+6,S*(Width*.5+17),X*StairRise/StairRun+86),Tar);
            }
            for(int K=0;K<3;++K)
                Dress(Id,F,V(132+K*40,S*Reach,0),V(168+K*40,S*(Reach+3),44+(K%2)*12),Rubble(Seed+K));
            for(int K=0;K<3;++K)
                Dress(Id,F,V(252+K*40,S*Reach,K*4),V(288+K*40,S*(Reach+3),92+(K%2)*36),Rubble(Seed+K+4));
            // The newel stands inside the end of the rail and carries the sign. Its head is turned
            // to a socket, and the cup of the lantern sits on that.
            const V Newel(46,S*(Width*.5+7),0);
            Spun(Id,F.At(Newel),{{8.8,-8.,Tar},{8.6,86.,Tar},{6.7,92.,Shade(Tar,-.2)},{7.4,108.,Tar},{6.9,117.,Tar},{9.6,121.,Bleach,14},
                {10.4,128.,Bleach,14},{8.8,134.,Bleach,14},{5.5,136.4,Bleach,8},{5.2,140.5,Shade(Bleach,-.2),8}},10,.55);
            Flame(Id,F.At(Newel+Up(156)),13,true,EHold::Set);
        }
        return Id;
    }

    // ---- Stores ---------------------------------------------------------
    void Crate(int Id,V Foot,V Half,double Yaw,int Seed)
    {
        const FBay F(Foot,Yaw);
        Hew(Id,F,V(-Half.X,-Half.Y,0),V(Half.X,Half.Y,Half.Z*2.),Timber(Seed));
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            for(double T:{-1.,1.})
                Dress(Id,F,V(S*(Half.X-7),T*(Half.Y-7),0),V(S*(Half.X+2),T*(Half.Y+2),Half.Z*2.),Bleach);
            Dress(Id,F,V(-Half.X-1,S*(Half.Y-1),Half.Z*.8),V(Half.X+1,S*(Half.Y+3),Half.Z*1.2),Tide);
        }
        Dress(Id,F,V(-Half.X-2,-9,Half.Z*2.),V(Half.X+2,9,Half.Z*2.+3),Bleach);
    }
    // Art only. Whoever groups casks gives the group its collider. Eighteen staves swell in one
    // curve from chime to chime. Each has three boards that are jointed below the hoops, and none
    // bends so far that the engraver finds no flat face to lay its grain on. Light follows the
    // curve of the whole cask, but every stave has a shade of its own and one dark edge, which
    // sets it off from the next. Bedded is how far they go on into the ground, and Coiled is for a
    // cask that has a coil of rope on its head.
    void Cask(int Id,V Foot,double R,double Tall,int Seed,double Bedded,bool Coiled)
    {
        if(!Ornate)return;
        constexpr int Staves=18;
        constexpr double Step=2.*Pi/Staves;
        auto& Mesh=Kit.Art(Id);
        const Paint& Oak=Timber(Seed);
        // How far out the wood lies. It runs straight from one bend to the next.
        auto Girth=[&](double T)
        {
            const double Near=FMath::Min(T,1.-T);
            return R*(Near<.215?.84+.5024*Near:.948+.2592*(Near-.215));
        };
        // A corner at some place on the ring. It looks out at the bearing Face, and up by Rise.
        auto Corner=[&](double Place,double Far,double Z,double Face,double Out,double Rise,const Paint& Tone)
        {
            const V Look=(Compass(Face*Step)*Out+Up(Rise)).GetSafeNormal();
            Mesh.Vertex(Kit.At(Foot+Compass(Place*Step)*Far+Up(Z)),Kit.Heading.RotateVector(Look),Tone);
        };
        // The height and the light of every row: two for the lowest board, four for the one round
        // the belly and two for the highest. The lowest is laid from its joint down, because the
        // engraver goes by the first corner of a board, and at the foot the wood is too dark for him.
        static constexpr double Rows[][2]={{.215,0.},{0.,-.26},{.215,0.},{.38,.05},{.62,.06},{.785,0.},{.785,0.},{1.,-.04}};
        for(int K=0;K<Staves;++K)
        {
            const double Own=.2*Chance(Seed*61+K)-.03;
            for(int J=0;J<8;++J)
            {
                const bool Down=J==1;
                const double T=Down?-Bedded/Tall:Rows[J][0],Lean=.64*(2.*T-1.)*R/Tall,Light=Own+Rows[J][1];
                const int Here=Mesh.P.Num();
                Corner(K,Girth(T),Tall*T,K+.2,1.,Lean,Shade(Oak,Light));
                Corner(K+1,Girth(T),Tall*T,K+.8,1.,Lean,Shade(Oak,Light-.17));
                if(J==0 || J==2 || J==6)continue;
                Mesh.Tri(Here-2,Down?Here-1:Here+1,Down?Here+1:Here-1);
                Mesh.Tri(Here-2,Down?Here+1:Here,Down?Here:Here+1);
            }
        }
        // Two hoops lie close together toward either end, and run out into the wood. The upper ones
        // are round outside. The lower ones are at people's ankles, where nobody can look up at
        // them, so they begin at an edge that stands proud and have nothing below it.
        const Paint Worn=Shade(Verdigris,.08),Dull=Shade(Verdigris,-.35);
        for(double T:{.154,.21,.79,.846})
        {
            const FHoop Edge{Girth(T+.025)-.3,Tall*(T+.025),Dull};
            if(T<.5)Spun(Id,Foot,{{Girth(T-.018)+1.2,Tall*(T-.018),Worn},Edge},Staves,-1.);
            else Spun(Id,Foot,{{Girth(T-.025)-.3,Tall*(T-.025),Dull},{Girth(T)+1.1,Tall*T,Worn},Edge},Staves,-1.);
        }
        // At the rim the staves show how thick they are. The cut is pale and lit as if it were worn
        // round, and the wood is dark inside. Below a coil of rope that inner side is never seen.
        const Paint Sawn=Blend(Oak,Bleach,.5),Inner=Shade(Oak,-.45);
        const int Lip=Mesh.P.Num(),Rounds=Coiled?2:3;
        for(int K=0;K<Staves;++K)
        {
            Corner(K,.84*R,Tall,K,.7,.7,Sawn);
            Corner(K,.775*R,Tall,K,-.5,.85,Sawn);
            if(!Coiled)Corner(K,.766*R,Tall-2.8,K,-1.,.1,Inner);
            for(int J=0;J+1<Rounds;++J)
            {
                const int Here=Lip+Rounds*K+J,Next=Lip+Rounds*((K+1)%Staves)+J;
                Mesh.Tri(Here,Next+1,Next);
                Mesh.Tri(Here,Here+1,Next+1);
            }
        }
        // Seven boards are let in below it. Each lies between two chords of the ring, and these are
        // the places on the ring that it reaches.
        static constexpr int Chords[][5]={{-2,-1,0,1,2},{-3,-2,2,3},{-4,-3,3,4},{-5,-4,4,5},{-6,-5,5,6},{-7,-6,6,7},{7,8,9,10,11}};
        for(int J=0;J<7;++J)
        {
            const Paint Board=Shade(Bleach,.22*Chance(Seed*67+J)-.1);
            const int First=Mesh.P.Num(),Count=J%6?4:5;
            for(int K=0;K<Count;++K)Corner(Chords[J][K]+7*Seed,.772*R,Tall-2.6,0.,0.,1.,Board);
            for(int K=2;K<Count;++K)Mesh.Tri(First,First+K,First+K-1);
        }
    }
    // Rope laid down in rounds that draw in as they climb.
    void Coil(int Id,V Foot,double R)
    {
        Limb(Id,[&](double U){return Foot+Compass(6.*Pi*U)*(R*(1.-.38*U))+Up(4.+14.*U);},V::UpVector,Evenly(33),5,ShutFoot|ShutTip,-1.,[&](double U,double W)
        {
            return FReach{4.4,Shade(Rope,.13*cos(2.*Pi*(W+16.5*U))-.02)};
        });
    }
    // A fish, thin through X and deep along Y, from its nose at -Z to a forked tail at +Z.
    void Herring(int Id,V Heart,FQuat Q,double Long,const Paint& Scales)
    {
        static constexpr double Body[][3]={{-.5,0.,0.},{-.44,.42,.5},{-.31,.8,.92},{-.1,1.,1.},{.12,.86,.8},{.32,.46,.42},{.45,.24,.2},{.52,.5,.1},{.68,1.15,0.}};
        Weave(Id,8,8,ShutFoot,-.2,[&](int J,int K)
        {
            const double A=Pi*K/4.,X=cos(A),Y=sin(A);
            // The back and the belly run out into fins, and the tail is notched.
            const double Deep=8.*Body[J][1]*(J==3 || J==4?1.+.3*FMath::Pow(FMath::Abs(Y),6.):1.),High=Long*Body[J][0]-(J==8?.1*Long*(1.-FMath::Abs(Y)):0.);
            const double Light=J>6?.16:.2*Y-(J==2 && K%2?.3:0.)+(J%2?.05:-.05);
            return FKnot{Heart+Q.RotateVector(V(3.8*Body[J][2]*X,Deep*Y,High)),Shade(J>6?Bleach:Scales,Light)};
        });
    }
    void Fish(int Id,V Hook,double Long,const Paint& Scales)
    {
        Pole(Id,Hook,Hook-Up(12),.9,Rope,3);
        Herring(Id,Hook-Up(12+Long*.5),FQuat::Identity,Long,Scales);
    }

    // ---- Hulls ----------------------------------------------------------
    // One board on a curve. It has only four corners, so the engraver still finds a flat face
    // and lays the grain along it, but every corner is lit the way the whole hull turns there.
    // Corners run counterclockwise from outside, two low ones and then two high ones.
    void Bent(int Id,const V (&P)[4],const V (&N)[4],const Paint& Low,const Paint& High)
    {
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num();
        for(int J=0;J<4;++J)Mesh.Vertex(Kit.At(P[J]),Kit.Heading.RotateVector(N[J]),J<2?Low:High);
        Mesh.Tri(K,K+2,K+1);
        Mesh.Tri(K,K+3,K+2);
    }
    // Lapped planks from the gunwale to the keel, and the pale boards inside them. Broad
    // strakes are made of two to four planks, so none is wider than a tree. Each rolls under
    // at its lower lip and lies in the shadow of the next one at its upper edge.
    void Strakes(int Id,const FHull& H,double T0,double T1,double Side,double Long,double Lap,int Seed,bool Ferry=false)
    {
        if(!Ornate)return;
        const FCuts Cuts(H,T0,T1,Long);
        const double Whole=Cuts.Whole(),Middle=.5*(H.Stern+H.Bow);
        const int Count=FMath::Max(1,FMath::CeilToInt32(Whole-.1))*(Ferry?3:1);
        // Near and Far are how proud its two edges stand. Facing is 1 for the outside, -1 for
        // the inside and 0 for the underside of a lip, and Roll turns the light up the girth.
        auto Sheet=[&](double A,double B,double S0,double S1,double Near,double Far,double Facing,double Roll0,double Roll1,const Paint& Low,const Paint& High)
        {
            const bool Flip=(Side>0.)!=(Facing<0.);
            V P[4],N[4];
            for(int J=0;J<4;++J)
            {
                const bool Upper=J>1,Fore=(J==1 || J==2)!=Flip;
                const double T=Fore?B:A,S=Upper?S1:S0;
                const V Face=H.Lit(T,S,Side),Girth=(H.Fair(T,S+.01,Side)-H.Fair(T,S-.01,Side)).GetSafeNormal();
                P[J]=H.Fair(T,S,Side)+Face*(Upper?Far:Near);
                N[J]=(Face*Facing+Girth*(Upper?Roll1:Roll0)).GetSafeNormal();
            }
            Bent(Id,P,N,Low,High);
        };
        int Row=0;
        for(int J=0;J<8;++J)
        {
            const double Wide=(H.Fair(Middle,(J+1)/8.,1.)-H.Fair(Middle,J/8.,1.)).Size();
            const int Split=FMath::Max(1,FMath::CeilToInt32(Wide/50.));
            for(int N=0;N<Split;++N,++Row)
            {
                const double S0=(J+double(N)/Split)/8.,S1=(J+(N+1.)/Split)/8.,Lean=(Lap-1.5)*Split/Wide;
                const double Shift=.3*((2*Row+Seed)%3-1);
                for(int K=0;K<Count;++K)
                {
                    const double A=K?Cuts.At(Whole*(K+Shift)/Count):T0,B=K+1<Count?Cuts.At(Whole*(K+1+Shift)/Count):T1;
                    // A board goes on round a bend in short lengths of one colour. Livery of the
                    // old fleet: a turquoise sheer strake with a bleached line over it.
                    const int Board=int(Cuts.Gone(.5*(A+B))/Long+.5*(Row%2));
                    const double Worn=(Row+Board)%2?.05:-.03;
                    if(Ferry)
                    {
                        // A rolled edge of varnish, a little light on the belly of each
                        // plank, and a dark lip underneath the next. Keep the joins long
                        // even where the light has to bend quickly around the bow.
                        const bool Tender=H.Beam<100.;
                        const Paint& Base=J==0?Tide:J==1?Bone:J==2?KeelBlue:J==3?Tender?Madder:Tide:
                            J==7?Verdigris:Tender?Oiled:Timber(Seed+Row*5+Board*3);
                        const double Light=Worn+.055*sin(31.*A+Row*1.9)+.022*cos(61.*B);
                        const Paint Tone=Shade(Base,Light);
                        const double Lip=FMath::Lerp(S0,S1,.084),Belly=FMath::Lerp(S0,S1,.49);
                        Sheet(A,B,S0,S0,-1.,.76*Lap,0.,-1.,-1.,Tar,Shade(Base,-.48));
                        Sheet(A,B,S0,Lip,.76*Lap,Lap,1.,-.71,Lean-.09,Shade(Tone,-.16),Shade(Tone,.24));
                        Sheet(A,B,Lip,Belly,Lap,.74*Lap+.45,1.,Lean-.09,Lean,Shade(Tone,.24),Tone);
                        Sheet(A,B,Belly,S1,.74*Lap+.45,1.5,1.,Lean,Lean+.16,Tone,Shade(Tone,-.28));
                        continue;
                    }
                    const Paint Tone=J==0?Shade(Tide,Worn):J==1?Shade(Bleach,Worn):J==7?Tar:Timber(Seed+Row*5+Board*3);
                    Sheet(A,B,S0,S1,Lap,1.5,1.,Lean-.2,Lean+.08,Shade(Tone,.08),Shade(Tone,-.18));
                    Sheet(A,B,S0,S0,-1.,Lap,0.,-1.,-1.,Tar,Tar);
                }
            }
            // The lining lies a little deeper than the planks, whose joints are elsewhere.
            const Paint& Pale=J%2?Lining:SoffitDeep;
            for(int K=0;K<Count;++K)
            {
                const double A=K?Cuts.At(Whole*K/Count):T0,B=K+1<Count?Cuts.At(Whole*(K+1)/Count):T1;
                if(!Ferry)Sheet(A,B,J/8.,(J+1)/8.,-2.6,-2.6,-1.,0.,0.,Pale,Pale);
                else
                {
                    Sheet(A,B,J/8.,(J+.5)/8.,-2.6,-2.6,-1.,0.,0.,Shade(Pale,-.18),Pale);
                    Sheet(A,B,(J+.5)/8.,(J+1)/8.,-2.6,-2.6,-1.,0.,0.,Pale,Shade(Pale,-.07));
                }
            }
        }
    }
    // A rib, steamed to the inside of the planks in one piece.
    void Frame(int Id,const FHull& H,double T,double Side,double Wide,double Deep)
    {
        if(!Ornate)return;
        Baulk(Id,[&](double U){return H.On(T,FMath::Clamp(.92*U,0.,1.),Side,-Deep);},6,-H.Lit(T,.02,Side),Wide,Deep,Drift);
    }
    // A flat collider on the curve.
    void Plate(int Id,const FHull& H,double T0,double T1,double S0,double S1,double Side,double Proud,double Thin)
    {
        const V A=H.At(T0,S0,Side,Proud),B=H.At(T1,S0,Side,Proud),C=H.At(T1,S1,Side,Proud),D=H.At(T0,S1,Side,Proud);
        const V Long=(B+C-A-D)*.5,High=(C+D-A-B)*.5,Heart=(A+B+C+D)*.25,Half(Long.Size()*.5,High.Size()*.5,Thin);
        Kit.Block(Id,Heart,Half,FRotationMatrix::MakeFromXY(Long,High).ToQuat());
    }
    // A patch that lies on the planking like a skin, so no lap can ever come through it. Its
    // border is turned down between the planks. Canvas is slack and none too square. Copper
    // and iron are beaten to the curve and held by rivets.
    void Patch(int Id,const FHull& H,double T0,double T1,double S0,double S1,double Side,double Proud,const Paint& Tone,int Seed)
    {
        if(!Ornate)return;
        static constexpr double Marks[]={0.,.05,.35,.65,.95,1.};
        const bool Canvas=Tone.Metal<.1f;
        const double Askew=Canvas?.13:.03;
        auto Spot=[&](double U,double W)
        {
            // Every corner has slipped by a little of its own.
            auto Slip=[&](int Key){return Askew*(FMath::Lerp(FMath::Lerp(Chance(Key),Chance(Key+1),U),FMath::Lerp(Chance(Key+2),Chance(Key+3),U),W)-.5);};
            return V2(FMath::Lerp(T0,T1,U+Slip(Seed*91)),FMath::Lerp(S0,S1,W+Slip(Seed*91+4)));
        };
        Weave(Id,5,5,Unrolled,.4,[&](int R,int K)
        {
            const double U=Marks[Side<0.?K:5-K],W=Marks[R];
            const V2 Place=Spot(U,W);
            const bool Border=R%5==0 || K%5==0;
            const double Slack=Canvas?1.8*sin(Pi*U)*sin(Pi*W)+.8*sin(9.*U+6.*W+Seed):.7*(Chance(Seed*57+R*6+K)-.5);
            return FKnot{H.On(Place.X,Place.Y,Side,Border?.28*Proud:Proud+Slack),Shade(Tone,Border?-.34:.2*(Chance(Seed*73+R*6+K)-.5)+.03*Slack)};
        });
        for(int K=0;K<6 && !Canvas;++K)
        {
            const V2 Place=Spot(K%3==1?.5:K%3?.91:.09,K<3?.09:.91);
            Spun(Id,H.On(Place.X,Place.Y,Side,Proud),{{2.4,-.6,Shade(Tone,-.25)},{0.,1.9,Shade(Tone,.35)}},6,-1.,FQuat::FindBetweenNormals(V::UpVector,H.Lit(Place.X,Place.Y,Side)));
        }
    }
    // A round light let into the planking: a stout brass flange and a domed glass in it.
    void Portlight(int Id,const FHull& H,double T,double S,double Side,double R,bool Sea)
    {
        if(!Ornate)return;
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,H.Lit(T,S,Side));
        const V Heart=H.On(T,S,Side,7.);
        const int Round=R>25.?26:16;
        Spun(Id,Heart,{{1.27*R,-6.,Shade(Brass,-.35)},{1.25*R,.09*R,Brass},{1.1*R,.19*R,Shade(Brass,.12)},{.93*R,.04*R,Shade(Brass,-.3)}},Round,.5,Q);
        Spun(Id,Heart,{{.96*R,.03*R,Shade(Sea?TideGlow:AmberGlow,-.15)},{.62*R,.15*R,Sea?TideGlow:AmberGlow},{0.,.22*R,Sea?TideHeart:AmberHeart}},Round,-1.,Q);
    }
    // Planked end wall. Dir is the way it faces along the hull.
    void Transom(int Id,const FHull& H,double T,double Dir,int Seed)
    {
        constexpr double Cuts[]={0.,.45,.95};
        for(int K=0;K<2;++K)
        {
            const V A=H.Raw(T,Cuts[K],-1),B=H.Raw(T,Cuts[K],1),C=H.Raw(T,Cuts[K+1],1),D=H.Raw(T,Cuts[K+1],-1);
            Kit.Block(Id,(A+B+C+D)*.25,V(6,((B-A).Size()+(C-D).Size())*.25,(C.Z-B.Z)*.5),H.Q);
        }
        if(!Ornate)return;
        const V Ahead=H.Q.GetAxisX()*Dir;
        // No board of a wide wall is one length from side to side, and joints never line up.
        const int Rows=H.Tall>400.?16:8;
        for(int J=0;J<Rows;++J)
        {
            const double S0=double(J)/Rows,S1=(J+1.)/Rows;
            const V Proud=Ahead*(J%2?5.:7.),A=H.Fair(T,S0,-Dir),B=H.Fair(T,S0,Dir),C=H.Fair(T,S1,Dir),D=H.Fair(T,S1,-Dir);
            const double Low=(B-A).Size(),High=(C-D).Size();
            const int Count=FMath::Max(1,FMath::CeilToInt32(High/300.));
            for(int K=0;K<Count;++K)
            {
                // Cuts are upright. They are counted along the shorter, upper edge.
                auto Cut=[&](int N){return N==0?-.5:N==Count?.5:(N+.3*(J%3-1))/Count-.5;};
                const double From=Cut(K),To=Cut(K+1),Share=High/Low;
                const double Left=K?From*Share:-.5,Right=K+1<Count?To*Share:.5;
                Leaf(Id,FMath::Lerp(A,B,.5+Left)+Proud,FMath::Lerp(A,B,.5+Right)+Proud,FMath::Lerp(D,C,.5+To)+Proud,FMath::Lerp(D,C,.5+From)+Proud,Timber(Seed+J*3+K*4));
            }
            Leaf(Id,B-Ahead*5.,A-Ahead*5.,D-Ahead*5.,C-Ahead*5.,J*8/Rows%2?Soffit:SoffitDeep);
        }
        for(double S:{-1.,1.})Scarf(Id,[&](double U){return H.Fair(T,U,S)+Ahead*7.;},8,Ahead,8,8,Drift,Bleach);
    }
    // Timbers scarfed end to end along a path, every other one of a second colour. Each of
    // them bends by as much as its own stretch of the path does.
    template<class TPath>
    void Scarf(int Id,TPath Path,int Count,V Sky,double Wide,double Deep,const Paint& One,const Paint& Two)
    {
        for(int K=0;K<Count && Ornate;++K)
        {
            auto Own=[&](double U){return Path((K+U)/Count);};
            const double Bend=acos(FMath::Clamp((Own(.03)-Own(0.)).GetSafeNormal()|(Own(1.)-Own(.97)).GetSafeNormal(),-1.,1.));
            Baulk(Id,Own,FMath::Clamp(FMath::CeilToInt32(Bend/.13),1,4),Sky,Wide,Deep,K%2?Two:One);
        }
    }
    // The keel along the top, under a cap of bleached board and sheets of copper.
    void Ridge(int Id,const FHull& H,int Count,double R)
    {
        if(!Ornate)return;
        Scarf(Id,[&](double T){return H.Fair(T,1.,0.)+Up(R*.3);},Count,V::UpVector,R,R*1.25,Tar,Hulk);
        for(int K=0;K<Count;++K)
            Baulk(Id,[&](double U){return H.Fair((K+U)/Count,1.,0.)+Up(R*1.7);},2,V::UpVector,R*.6,R*.3,K%3==1?Verdigris:Bleach);
    }
    // Where the two sides close, a post runs from the gunwale up to the keel.
    void Stem(int Id,const FHull& H,double T,double R)
    {
        Scarf(Id,[&](double S){return H.Fair(T,S,0.);},8,H.Q.GetAxisX()*(T>.5?1.:-1.),R,R*1.3,Hulk,Tar);
    }
    // A carved crook grows from the keel and bows over. Returns its tip.
    V Crook(int Id,V Root,V Ahead,double Size,double Girth,bool Firm)
    {
        constexpr int Links=9;
        V Knot[Links+1];
        Knot[0]=Root;
        for(int K=0;K<Links;++K)
        {
            const double A=1.5-K*.42,Reach=Size*(1.-.075*K);
            Knot[K+1]=Knot[K]+Ahead*(cos(A)*Reach)+Up(sin(A)*Reach);
        }
        if(Firm)
        {
            Brace(Id,Knot[0],Knot[3],Girth*.9,Girth);
            Brace(Id,Knot[3],Knot[6],Girth*.8,Girth*.9);
        }
        if(!Ornate)return Knot[Links];
        // One grown timber, oval across and banded dark and light, with a swelling at every
        // band. The nearer and the bigger, the more rings it takes to look round.
        const bool Great=Size>60.;
        Limb(Id,[&](double U){return Curve(Knot,U);},-Ahead,Evenly((Great?4:2)*Links),Great?10:6,ShutTip,-.2,[&](double U,double W)
        {
            const double Link=U*Links,Band=.5+.5*sin(Pi*Link);
            return FReach{Girth*(1.-.062*Link)*(.82+.2*FMath::Abs(sin(2.*Pi*W)))*(1.04-.07*cos(2.*Pi*Link)),Shade(Blend(Hulk,Tar,Soft(.25,.75,Band)),.1*sin(2.*Pi*W))};
        });
        // Dorsal fins stand on the outside of the curl and sweep back toward its root.
        for(int K=0;K<7;++K)
        {
            const double R=Girth*(1.-.07*K),Reach=(Knot[K+1]-Knot[K]).Size();
            const V Along=(Knot[K+1]-Knot[K])/Reach,Flank=Ahead^V::UpVector,Back=Flank^Along;
            const V Spine[]={(Knot[K]+Knot[K+1])*.5+Back*(R*.6),FMath::Lerp(Knot[K],Knot[K+1],.44)+Back*(R*1.55),FMath::Lerp(Knot[K],Knot[K+1],.08)+Back*(R*2.5)};
            const Paint& Web0=K%2?TidePale:Tide;
            Weave(Id,2,4,ShutTip,.1,[&](int J,int N)
            {
                const V Arm=N%2?Flank*((N-2)*(J?.14:.3)*R):Along*((1-N)*(J?.2:.47)*Reach);
                return FKnot{Spine[J]+(J==2?V::ZeroVector:Arm),Shade(Web0,J==0?-.3:J==1?0.:.18)};
            });
        }
        Ball(Id,Knot[Links],V(Girth*.62),Brass,Great?14:10);
        return Knot[Links];
    }
    void Gunwale(int Id,const FHull& H,double T0,double T1,double Side,int Cells,double R)
    {
        Scarf(Id,[&](double U){return H.Fair(FMath::Lerp(T0,T1,U),0.,Side);},Cells,V::UpVector,R*.8,R,Drift,Bleach);
    }
    // The two guardians at the tide gate are ship carvings with eyes of inlaid shell.
    // The recess, gold wire, glass and pupil all turn on the same dish. Even from under
    // the head the black diamond stays on the glass.
    void GateEye(int Id,V Centre,double Size,double S,double Hand,const Paint& Skin)
    {
        if(!Ornate)return;
        constexpr int Facets=44;
        const V Look=V(1.,.245*S,-.264).GetSafeNormal(),Aside=(V::UpVector^Look).GetSafeNormal(),Rise=Look^Aside;
        const Paint Ink(0x1d1425,.32f),Kohl(0x283443,.4f),Pearl(0xfff1ca,.39f),Frost(0xe3fff8,.18f,.03f,1.82f);
        const Paint Lapis(0x1e707a,.28f,.18f,.12f);
        auto Globe=[](double X,double Y){return 14.2-.024*(X*X+Y*Y);};
        auto Rim=[&](double A)
        {
            const double X=cos(A),Y=sin(A);
            return V2(15.35*X,11.6*Y*(1.-.04*X*X)+S*X*(2.54+.31*S*Hand)-.56*X*X);
        };
        Weave(Id,11,Facets,ShutFoot,.35,[&](int R,int K)
        {
            if(!R)return FKnot{Centre-Look*(13.*Size),Kohl};
            static constexpr double Span[]={0.,1.42,1.38,1.32,1.26,1.215,1.167,1.12,1.071,1.053,1.022,1.};
            static constexpr double Lift[]={0.,-16.,-8.,-2.,-.84,-1.,.85,1.6,1.4,1.1,.56,0.};
            const double A=2.*Pi*K/Facets,Top=Soft(-.6,.8,sin(A));
            const V2 Edge=Rim(A);
            const double Hood=R==11?0.:Bump(R-6.,2.5)*Top;
            const double Flare=.19*Soft(.01,.96,S*cos(A))*(1.-Soft(1.,7.,R));
            const V P=Centre+((Aside*Edge.X+Rise*Edge.Y)*(Span[R]+Flare)+Look*(Globe(Edge.X,Edge.Y)+Lift[R]+2.25*Hood))*Size;
            const Paint Lid=Blend(KeelBlue,Skin,Soft(-.5,.8,cos(A*2.-.2))*.2+.62);
            const Paint Tone=R==11?Ink:R==10?Kohl:R==9?Brass:R==8?TidePale:R==5?KeelBlue:Lid;
            return FKnot{P,Shade(Tone,.13*Hood-.3*(1.-Soft(1.,5.,R)))};
        });
        Weave(Id,15,Facets,ShutTip,.33,[&](int R,int K)
        {
            const double A=2.*Pi*K/Facets,X=cos(A),Y=sin(A),Arch=Soft(-.45,.92,Y);
            const V2 Edge=Rim(A),Iris(-1.04*S+9.65*X,-.65+9.65*Y);
            const V2 Pupil(-1.04*S+2.25*X*(1.-.54*Y*Y),-.65+6.85*Y);
            static constexpr double Reach[]={0.,.22,.62,.88,1.,.058,.164,.23,.31,.48,.68,.82,.93,1.,.63,0.};
            const V2 Local=R<=4?FMath::Lerp(Edge,Iris,Reach[R]):R<=13?FMath::Lerp(Iris,Pupil,Reach[R]):
                FMath::Lerp(V2(-1.04*S,-.65),Pupil,Reach[R]);
            const double Ray=.39*cos(17.*A+.85*Y)+.37*sin(12.*A)+.24*cos(6.*A);
            const double Glint=.5+.5*Ray,Shine=.72+.28*Glint;
            const Paint Water=Blend(TideGlow,TideHeart,Shine);
            const Paint Tone=R==0?Shade(Bleach,-.3):R<=3?Shade(Pearl,.06-.31*Arch):
                R<=5?Ink:R==6?Brass:R==7?Lapis:R==8?Blend(Lapis,Water,.26+.36*Glint):
                R<=10?Shade(Water,Ray*.17-.18*Arch):R==11?Frost:R==12?Lapis:Ink;
            const double Proud=Globe(Local.X,Local.Y)+(R==6?.19:R>=8?.24:0.);
            return FKnot{Centre+(Look*Proud+Aside*Local.X+Rise*Local.Y)*Size,Tone};
        });
        // Two small polished facets beside the pupil catch the lantern light.
        for(int J:{0,1})
        {
            const double X=J?-2.6:-4.1,Y=J?4.55:2.65,D=J?.5:1.12;
            const V N=(Look+Aside*(.048*X)+Rise*(.048*Y)).GetSafeNormal();
            const V P=Centre+(Look*(Globe(X,Y)+.11)+Aside*X+Rise*Y)*Size;
            Spun(Id,P,{{D*Size,0.,Frost},{.81*D*Size,.28*D*Size,Frost},{0.,.46*D*Size,Frost}},
                 12,.1,FQuat::FindBetweenNormals(V::UpVector,N));
        }
    }

    // Bent ivory in brass ferrules. The dark heel disappears into the carving, the pale
    // flutes spiral slightly, and only the larger tusks have a second band of wire.
    void GateTusk(int Id,V Root,V Tip,V Lean,double Gauge,bool Large)
    {
        if(!Ornate)return;
        const V Bow[]={Root,(Root+Tip)*.5+Lean,Tip};
        const TArray<double> Marks{0.,.064,.115,.16,.18,.215,.238,.265,.32,.42,.54,.66,.78,.88,.957,1.};
        const Paint Cream(0xffefc9,.48f),Heel(0x92573b,.55f);
        Limb(Id,[&](double U){return Curve(Bow,U);},Lean,Marks,Large?16:12,ShutFoot|ShutTip,.4,[&](double U,double W)
        {
            const double Fold=cos(8.*Pi*W+U),Wire=Bump(U-.158,.038)+(Large?.78*Bump(U-.238,.016):0.);
            const double Thick=Gauge*(1.04-.37*U-.48*U*U)*(1.+.044*Fold+.18*Wire);
            const Paint Ivory=Blend(Bleach,Cream,Soft(.17,.8,U)+.096*Fold);
            const Paint Tone=U<.12?Heel:U<.196?Brass:Large && U>.225 && U<.25?GoldLeaf:Ivory;
            return FReach{Thick,Shade(Tone,.087*Fold+.05*U-.29*Bump(U-.207,.018))};
        });
    }

    // A fin has three long rays with a scallop between each pair. Across a ray the web
    // rolls over to its other face at the rim. The edge belongs to both sides.
    void GateFin(int Id,V Heart,double Size,double S)
    {
        if(!Ornate)return;
        const bool Crown=S==0.;
        constexpr int Rows=36,Half=10;
        const V Face=Crown?-V::RightVector:V::ForwardVector*S;
        Weave(Id,Rows,2*Half,ShutFoot|ShutTip,.39,[&](int R,int K)
        {
            const double T=2.*R/Rows-1.,U=(K<=Half?K:2*Half-K)/double(Half);
            const double Root=FMath::Pow(FMath::Max(0.,1.-FMath::Pow(T,6.)),.58);
            const double Ray=.5+.5*cos(3.*Pi*T),Rib=Ray*Ray;
            const double Arc=FMath::Max(0.,sin(Pi*U)),Plump=FMath::Pow(Arc,.68)*Root;
            const double Full=(1.13+2.32*Rib)*Plump*(K<Half?1.:-1.);
            V P;
            if(Crown)
            {
                const double Long=(17.+12.*Rib-3.*T)*Root*U;
                P=V(4.-17.*T-(.43-.11*T)*Long,0.,41.-7.*FMath::Square(FMath::Min(0.,T))+Long);
            }
            else
            {
                const double Long=(21.+14.*Rib-5.*T)*Root*U;
                P=V(-4.-.425*Long+4.*Arc*Root,S*(34.-3.*T*T+Long),5.+22.*T+.765*T*Long);
            }
            const Paint Web0=Blend(KeelBlue,Tide,Soft(0.,.52,U));
            const Paint Field=Blend(Web0,TidePale,.47*Rib+.32*U+.13*Bump(U-.91,.099));
            const Paint Tone=Blend(Field,GoldLeaf,.78*Rib*Rib*Soft(.44,.9,U));
            return FKnot{Heart+(P+Face*Full)*Size,Shade(Tone,-.16+.21*Arc+.16*Rib-.14*Bump(U-.3,.1))};
        });
    }

    void TideGuardian(int Id,V Heart,double Size,double Hand)
    {
        if(!Ornate)return;
        auto On=[&](double X,double Y,double Z){return Heart+V(X,Y,Z)*Size;};
        const Paint Throat(0x4f2130,.62f),Soot(0x192632,.53f),Ivory(0xecd29f,.48f);
        const Paint Skin=Blend(Verdigris,Tide,Hand>0.?.32:.13);
        const Paint Lacquer=Hand>0.?Paint(0x482b46,.36f):Paint(0x483144,.34f);
        // Keep the original broad nose and raised corners of the mouth. The stern of the
        // carving runs into the pier behind both cheeks. The lantern hook sits in the chin.
        static const V Head[]={V(0,0,-20),V(30,25,-25),V(41.5,31,-31),V(46.5,34.5,-29.5),
            V(50.5,36.5,-24.5),V(52,38,-19),V(52,39,-13),V(49.5,40,-7),V(44,41,-1),
            V(37,42,5),V(31,42.5,12),V(29,41,20),V(28,37.5,27.5),V(24.5,32,35),V(18,24,42),V(10,14,47),V(0,0,50.5)};
        auto Bearing=[](int K,int Count)
        {
            const double A=2.*Pi*K/Count;
            return A-.35*sin(A);
        };
        auto Face=[&](double Row,double A)
        {
            if(Row<=0.)return FKnot{On(4.,0.,-20.),Throat};
            if(Row>=16.)return FKnot{On(-4.,0.,50.5),Shade(Skin,.11)};
            const V H=Curve(Head,Row/16.);
            const double X=cos(A),Y=sin(A),Z=H.Z,Side=H.Y*FMath::Abs(Y),Front=Soft(-.38,.21,X);
            const double Socket=Bump(Side-21.,12.)*Bump(Z-7.,13.),Shelf=Bump(Z-23.-.32*(Side-13.),6.)*Soft(3.,12.,Side);
            const double BrowBone=Bump(Side,5.6)*Soft(-10.,3.,Z)*(1.-Soft(20.,34.,Z)),Wing=Bump(Side-9.,5.)*Bump(Z+6.,5.);
            const double Lip=Bump(Z+27.5,3.9),Gutter=Bump(Z+20.7+.046*Side,2.4)*Soft(2.,11.,Side);
            const double Fold=Bump(Side-28.+.19*(Z+14.),3.8)*Bump(Z+14.,10.);
            const double Cheek=Bump(Side-34.,6.4)*Bump(Z+9.,9.);
            const double Flute=cos(12.*A+.018*Z*Y)*Soft(16.,31.,Z)*(1.-Soft(40.,49.,Z));
            const double Gill=Bump(X-.08+.003*Z,.125)*Bump(Z+1.,19.);
            const double Proud=Front*(-6.8*Socket+4.*Shelf+3.5*BrowBone+3.*Wing+3.*Lip-1.2*Gutter+3.1*Cheek-1.85*Fold+.78*Flute)-3.*Gill;
            const double Back=Soft(.26,.95,-X)*Soft(0.,16.,H.Y);
            const double Fore=FMath::Lerp((X>0.?H.X:.72*H.Y)*X+Proud*X,-32.6+5.*(1.-Soft(1.,4.4,Row)),Back);
            const double Across=H.Y*Y*(1.+.45*Back)+Proud*Y;
            const double Smile=(4.2*Bump(Side-18.,8.5)+7.*Soft(22.,36.,Side))*(1.-Soft(-24.,-6.,Z));
            const V P=On(Fore,Across,Z+Smile*Front);
            const double Light=Front*(-.48*Socket+.15*Shelf+.11*BrowBone+.08*Wing+.15*Lip-.19*Gutter+.16*Cheek-.29*Fold+.09*Flute)-.41*Gill-.31*(1.-Front);
            const double Glaze=.046*sin(.53*Side+.21*Z+Hand)+.026*sin(5.*A-.37*Z);
            const Paint Hue=Blend(Skin,TidePale,.32*Flute+.23*Wing+.18*Cheek);
            const Paint Muzzle=Blend(Hue,Ivory,.35*Front*(1.-Soft(-29.,-16.,Z)));
            return FKnot{P,Blend(Throat,Shade(Muzzle,Light+Glaze+.0016*(Z-19.)),Soft(1.3,2.7,Row))};
        };
        Weave(Id,36,60,ShutFoot|ShutTip,.29,[&](int R,int K){return Face(16.*R/36.,Bearing(K,60));});
        static const V Chin[]={V(0,0,-53),V(17,17,-50.5),V(28,25,-46.5),V(33,29,-41),
            V(34.5,30.5,-36.5),V(33,29.5,-34.5),V(28,25,-36),V(18,15,-40),V(0,0,-44)};
        Weave(Id,18,48,ShutFoot|ShutTip,.42,[&](int R,int K)
        {
            if(!R || R==18)return FKnot{On(11,0,R?-44.:-53.),R?Throat:Shade(Bleach,-.26)};
            const V H=Curve(Chin,R/18.);
            const double A=Bearing(K,48),X=cos(A),Y=sin(A),F=Soft(-.5,.15,X),Back=Soft(.22,.95,-X)*Soft(0.,19.,H.Y);
            const double Lift=6.*F*Soft(15.,30.,H.Y*FMath::Abs(Y))+5.*(1.-F);
            const double Cleft=Bump(H.Y*Y,4.)*Bump(H.Z+44.,5.);
            const double Fore=FMath::Lerp(10.+(X>0.?H.X:.8*H.Y)*X-Cleft,-32.6+3.*Soft(11.,16.,R),Back);
            const double High=FMath::Lerp(H.Z+Lift*Soft(-51.,-38.,H.Z),-29.5,.62*Back);
            const Paint Jaw=Blend(Bleach,Ivory,.78*Soft(1.,11.,R));
            const Paint Tone=R==8?Brass:R==9?Shade(Hulk,-.26):Blend(Jaw,Throat,Soft(13.,15.,R));
            return FKnot{On(Fore,H.Y*Y*(1.+.39*Back),High),Shade(Tone,-.16*Cleft-.32*(1.-F)-.2+.27*Soft(4.,12.,R))};
        });

        // Scrolls follow the actual cheek surface. The gold spine runs out into a curl,
        // like the tips of the waves under the fort's moon.
        auto Scroll=[&](const TArray<V>& Path,double Wide,double Tall,double Gold)
        {
            auto At=[&](double U){const V C=Curve(Path,U);return Face(C.Y,C.X).P;};
            Weave(Id,22,8,ShutFoot|ShutTip,.36,[&](int R,int K)
            {
                const double U=R/22.,A=K*Pi/4.;
                const V C=Curve(Path,U),P=Face(C.Y,C.X).P;
                const V Across=Face(C.Y,C.X+.01).P-Face(C.Y,C.X-.01).P;
                const V Rise=Face(C.Y+.04,C.X).P-Face(C.Y-.04,C.X).P;
                const V Out=(Across^Rise).GetSafeNormal(),Side=(Out^(At(U+.008)-At(U-.008))).GetSafeNormal();
                const double Taper=FMath::Sqrt(FMath::Max(0.,sin(Pi*U)))*Size*C.Z;
                const Paint Edge=Blend(TidePale,GoldLeaf,Gold*Soft(.1,.6,U));
                const Paint Tone=Blend(KeelBlue,Edge,Soft(.22,.98,sin(A)));
                return FKnot{P+Side*(Wide*cos(A)*Taper)+Out*(Tall*(.1+sin(A))*Taper-.31*Size),Tone};
            });
        };
        for(double S:{-1.,1.})
        {
            GateEye(Id,On(24.4,19.5*S,13.5),Size,S,Hand,Skin);
            const V Scowl[]={On(29.6,S*3.,18.8),On(33.1,S*13.,25.1),On(31.,S*25.,32.5+1.4*S*Hand),
                             On(24.,S*37.,39.+1.7*S*Hand),On(10.,S*48.,48.)};
            // Lacquered brows split like swept feathers. A narrow worn line of gold
            // traces the top ridge, leaving the strong dark brows readable at a distance.
            Limb(Id,[&](double U){return Curve(Scowl,U);},V::UpVector,Evenly(22,1.13),20,ShutFoot|ShutTip,.38,[&](double U,double W)
            {
                const double A=2.*Pi*W,Wave=cos(4.*A+1.44*U),High=sin(A);
                const double Full=7.35*Size*FMath::Pow(FMath::Max(0.,sin(Pi*(.09+.91*U))),.72)*(1.19-.58*U);
                const double Flute=Bump(sin(Pi*(W-.25-.19*S)),.126)*Soft(.16,.47,U)*(1.-Soft(.85,1.,U));
                const Paint Tone=Blend(Lacquer,GoldLeaf,.59*Flute);
                return FReach{Full*(.87+.24*High*High+.083*Wave),Shade(Tone,.22*High+.11*Wave-.03)};
            });

            Scroll({V(.21*S,5.47,.63),V(.46*S,5.1,.94),V(.73*S,5.75,1.),V(.93*S,6.84,.98),
                    V(1.1*S,7.35,.87),V(1.24*S,7.18,.54),V(1.293*S,6.54,.44),V(1.226*S,6.04,.47)},2.18,1.87,.8);
            Scroll({V(.86*S,4.8,.44),V(1.03*S,5.34,.88),V(1.25*S,5.25,1.),V(1.41*S,5.96,.43)},1.69,1.84,.29);
            Scroll({V(.77*S,11.4,.45),V(1.03*S,11.58,.85),V(1.23*S,10.84,.96),V(1.36*S,9.64,.55)},2.07,2.1,.57);

            // The nostril is cut down through a raised, windward lip.
            const V N=V(.923,.195*S,.335).GetSafeNormal(),Side=(V::UpVector^N).GetSafeNormal(),Rise=N^Side;
            Weave(Id,11,24,ShutFoot|ShutTip,.36,[&](int R,int K)
            {
                static constexpr double Width[]={0.,7.2,7.,6.53,5.73,4.94,4.21,3.22,2.48,1.88,1.26,0.};
                static constexpr double Deep[]={-8.,-6.,-1.,.45,1.97,3.25,3.87,3.64,3.18,2.43,2.04,1.87};
                const double A=Pi*K/12.,X=cos(A),Y=sin(A),Rim=.91*Width[R]*(1.+.137*Y);
                const V P=On(48.8,8.17*S,-4.45)+((Side*X+Rise*(1.09*Y+.34*S*X))*Rim+N*Deep[R])*Size;
                const Paint Tone=R>=7?Blend(Tide,Soot,Soft(6.,9.,R)):Blend(Skin,TidePale,Soft(2.,6.,R));
                return FKnot{P,Shade(Tone,.14*Y-.18*Bump(R-3.,1.1))};
            });
            GateFin(Id,Heart,Size,S);
            GateTusk(Id,On(37.1,S*11.8,-38.4),On(52,S*15,-12),V(5,S,-2)*Size,3.7*Size,true);
            GateTusk(Id,On(26.9,S*23.4,-36),On(39,S*31,-15),V(4,S*2.5,-2)*Size,2.9*Size,true);
            GateTusk(Id,On(44.5,S*5.2,-28),On(46.5,S*5.4,-39.5),V(1.5,0,0)*Size,2.5*Size,false);
            GateTusk(Id,On(37.5,S*20,-23.5),On(40.5,S*21,-34.5),V(1.5,S*.6,0)*Size,2.2*Size,false);
        }
        GateFin(Id,Heart,Size,0.);
    }

    // On the bottom course, a pad of weed grows out of the joint and fans down
    // the face. Leave some bare stone at one side for a colony of acorn shells.
    void TideLedge(int Id,const FBay& F,double Y0,double Y1,double Z,double Proud,int Key)
    {
        const double Span=Y1-Y0,Hand=Chance(Key+41)<.5?-1.:1.;
        const double Centre=.5*(Y0+Y1)-Hand*.14*Span;
        const double Phase=2.*Pi*Chance(Key+42);
        Weave(Id,4,10,Unrolled,-.2,[&](int J,int K)
        {
            const double T=K/10.,Fleck=Chance(Key+50+K);
            const double Swell=sin(Pi*T),Lobe=.5+.5*cos(5.*Pi*T+Phase);
            const double Drop=6.+Swell*(8.+14.*Lobe+7.*Fleck);
            const double Y=Centre+Span*(T-.5)*.61;
            auto Pin=[&](double Depth,double Fall,Paint Hue)
            {
                const double X=K==0 || K==10?-1.:Proud+Depth;
                return FKnot{F.At(V(X,Y,Z-Fall)),Hue};
            };
            if(J==0)return Pin(-1.6,Drop,Shade(Wrack,-.38));
            if(J==1)return Pin(1.4,Drop-2.,Blend(Wrack,Weed,.42*Fleck));
            if(J==2)return Pin(2.1+1.4*Swell,Drop*.35,Blend(Weed,NewGrowth,.16+.43*Lobe));
            if(J==3)return Pin(1.2,.6-2.2*Swell,Blend(Weed,NewGrowth,.4+.55*Fleck));
            return Pin(-Proud-1.,-2.-2.2*Swell,Wrack);
        });
        if(Chance(Key+62)<.36)return;
        const double Y=.5*(Y0+Y1)+Hand*.24*Span,H=Z-25.-9.*Chance(Key+63);
        const double Size=FMath::Min(6.5,Span*.083);
        for(int J=0;J<3;++J)
        {
            const double R=Size*(J==0?1.:J==1?.69:.48);
            const V Hub=F.At(V(Proud,Y+Hand*Size*(J==0?0.:J==1?1.2:-.82),H+Size*(J==0?0.:J==1?.98:-1.14)));
            Spun(Id,Hub,{{R,-1.8,Wrack},{.81*R,.33*R,J==1?Drift:Rope},{.57*R,.63*R,Bone},
                {.34*R,.61*R,Bleach},{.25*R,.42*R,Silt},{0.,.4*R,Silt}},7,.3,F.Turn*Outward());
        }
    }

    // These blocks are dressed to the same course heights as the curtain wall. A battered
    // shoulder, an eased arris and a chipped corner catch the raking light independently.
    void GateCourses(int Id,const FBay& F,double Y0,double Y1,double Top,int Seed)
    {
        if(!Ornate)return;
        constexpr int Rows=6;
        const double Tall=(Top+8.)/Rows;
        for(int J=0;J<Rows;++J)
        {
            const int Count=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/(54.*(1.5+.27*((J*2+Seed)%3)))));
            const double Long=(Y1-Y0)/Count,Low=-8.+J*Tall;
            auto Joint=[&](int K)
            {
                const double Shift=K>0 && K<Count?.29*(Chance(Seed*211+J*31+K)-.5):0.;
                return Y0+Long*(K+Shift);
            };
            for(int B=0;B<Count;++B)
            {
                const int Pick=Seed+J*11+B*5,Key=Seed*857+J*115+B*23;
                const double Near=Joint(B),Far=Joint(B+1),Proud=2.31+.63*(Pick%4);
                const double Half=.5*(Far-Near)-1.,Height=.5*Tall-1.;
                const V Mid(0.,.5*(Near+Far),Low+.5*Tall);
                const Paint Stone=J==0?Blend(Wet,Wrack,.42):Rubble(Pick);
                Weave(Id,4,16,ShutTip,.49,[&](int R,int K)
                {
                    if(R==4)return FKnot{F.At(Mid+V(Proud+.41,1.2,-2.3)),Shade(Stone,.048*(Chance(Key)-.3))};
                    static constexpr double Inset[]={0.,.12,1.16,2.43};
                    static constexpr double Depth[]={-1.,-1.73,-.34,.14};
                    static constexpr double Gain[]={-.43,-.16,.083,.014};
                    const int Corner=K/4,Step=K%4;
                    const double Chip=3.2+6.8*FMath::Pow(Chance(Key+Corner+2),2.);
                    const double Wear=Chance(Key+K+6),X=Half-Inset[R],Z=Height-Inset[R];
                    double Across=Step==0?0.:Step==1?.24:1.,Down=Step==0?1.:Step==1?.28:0.;
                    if(Corner%2)Swap(Across,Down);
                    double Y=X-Chip*Across,H=Z-Chip*Down;
                    if(Step==3)
                    {
                        Y=Corner%2?X-.96*Wear:X*(Wear-.5)*.45;
                        H=Corner%2?Z*(Wear-.5)*.45:Z-.96*Wear;
                    }
                    const double D=R==0?-1.:Proud+Depth[R]+.53*(Wear-.5);
                    const V Point(D,Corner==0 || Corner==3?Y:-Y,Corner<2?H:-H);
                    const double Stain=.14*(Wear-.5)+.09*Point.Z/Height-(Step==1?.07:0.);
                    const Paint Face=J==0?Blend(Silt,Stone,Soft(-2.,Mid.Z,Mid.Z+Point.Z)):Stone;
                    return FKnot{F.At(Mid+Point),Shade(Face,Gain[R]+Stain)};
                });
                if(J==0)TideLedge(Id,F,Near,Far,Low+Tall-1.,Proud,Key);
                else if(Low<110. && Pick%3==0)
                    Moss(Id,F,Near+4,Near+(Far-Near)*(.5+.1*(Pick%4))+1,Low+Tall-1.4,Proud,11.,Pick+int(Low));
            }
        }
    }

    // One quarter of the paired ship ribs. Each short length of timber has housed
    // ends, a relief stripe on either face and a peened copper pin on the show face.
    void GateRib(int Id,double X,double S)
    {
        if(!Ornate)return;
        const V Side(S,0.,0.),Out(X>1100.?1.:-1.,0.,0.);
        auto Spine=[&](double A)
        {
            return V(X,S*204.*FMath::Pow(FMath::Max(0.,cos(A))+.0001,.7),96.+222.*sin(A));
        };
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Out);
        for(int J=0;J<6;++J)
        {
            const Paint Board=J%2?Drift:Bleach;
            const Paint Line=J%2?Verdigris:Brass;
            const double Wide=13.-J;
            Weave(Id,10,16,ShutFoot|ShutTip,.58,[&](int R,int K)
            {
                static constexpr double Stops[]={.003,.01,.041,.18,.35,.5,.65,.82,.959,.99,.997};
                static constexpr double Across[]={.84,1.,1.,.946,1.04,.946,1.,1.};
                static constexpr double Height[]={-9.,-7.3,-4.9,-3.48,0.,3.48,4.9,7.3};
                const double A=(J+Stops[R])*Pi/12.;
                if(!R || R==10)return FKnot{Spine(A),Shade(Board,-.42)};
                const V Run=(Spine(A+.0002)-Spine(A-.0002)).GetSafeNormal(),Over=Run^Side;
                const int T=K%8;
                const double Face=K<8?1.:-1.,Heel=R==1 || R==9?.88:1.;
                const V P=Spine(A)+(Side*(Wide*Across[T])+Over*Height[T])*(Face*Heel);
                const Paint Tone=T==4?Line:T==3 || T==5?Shade(Board,-.32):Board;
                return FKnot{P,Shade(Tone,Heel<1.?-.26:T==1 || T==7?.09:.035*sin(4.*A))};
            });
            if(J>0)
            {
                const V At=Spine((J+.48)*Pi/12.)+Out*(Wide*.86);
                Spun(Id,At,{{4.85,0.,Tar},{4.47,2.1,Copper},{3.92,2.55,Brass},{2.83,2.31,Rust},{0.,3.22,GoldLeaf}},12,.45,Q);
            }
        }
    }

    // Solid masonry with four dressed faces. Lo and Hi are true corners.
    void Pier(int Id,V Lo,V Hi,int Seed,bool TideGate=false)
    {
        Mass(Id,Lo,Hi,Mortar);
        if(TideGate)
        {
            GateCourses(Id,FBay(V(Hi.X,0,0),0.),Lo.Y,Hi.Y,Hi.Z,Seed);
            GateCourses(Id,FBay(V(Lo.X,0,0),Pi),-Hi.Y,-Lo.Y,Hi.Z,Seed+2);
            GateCourses(Id,FBay(V(0,Hi.Y,0),Quarter),-Hi.X,-Lo.X,Hi.Z,Seed+4);
            GateCourses(Id,FBay(V(0,Lo.Y,0),-Quarter),Lo.X,Hi.X,Hi.Z,Seed+6);
            return;
        }
        Courses(Id,FBay(V(Hi.X,0,0),0.),Lo.Y,Hi.Y,-8,Hi.Z,54,Seed);
        Courses(Id,FBay(V(Lo.X,0,0),Pi),-Hi.Y,-Lo.Y,-8,Hi.Z,54,Seed+2);
        Courses(Id,FBay(V(0,Hi.Y,0),Quarter),-Hi.X,-Lo.X,-8,Hi.Z,54,Seed+4);
        Courses(Id,FBay(V(0,Lo.Y,0),-Quarter),Lo.X,Hi.X,-8,Hi.Z,54,Seed+6);
    }

    // ---- Ground floor ---------------------------------------------------
    // Everything here is founded 40 cm down in the marsh and needs no support.
    void Foundations()
    {
        for(int K:{0,1})
        {
            const double S=Way(K);
            HallFront[K]=Kit.Panel(Part::Masonry);
            AcrossX(HallFront[K],1,-940,S*110,S*620,-40,RingUnder,36,{S*250,S*430,100,205},true,2+K*8);
            HallSide[K][0]=Kit.Panel(Part::Masonry);
            AcrossY(HallSide[K][0],S,S*620,-1368,-976,-40,RingUnder,36,{-1270,-1090,100,205},true,4+K*8);
            // A back door on the +Y side comes out behind the high bridge.
            HallSide[K][1]=Kit.Panel(Part::Masonry);
            AcrossY(HallSide[K][1],S,S*620,-1760,-1368,-40,RingUnder,36,K?FGap{-1660,-1460,-40,262}:FGap{},true,7+K*8);
            HallPost[K]=Post(V(-1350,S*230,-34),RingUnder,24,2+K,V(0,1,0));
            Guardian(HallPost[K],FBay(V(-1330,S*230,0),0.),V(0,0,186),.6,Drift,K==1);
        }
        // The postern opens under the rear patio.
        HallRear[0]=Kit.Panel(Part::Masonry);
        AcrossX(HallRear[0],-1,-1760,-584,-200,-40,RingUnder,36,{-400,-200,-40,262},true,9);
        HallRear[1]=Kit.Panel(Part::Masonry);
        AcrossX(HallRear[1],-1,-1760,-200,584,-40,RingUnder,36,{},true,12);
        const int Lintel=Kit.Panel(Part::Masonry);
        AcrossX(Lintel,1,-940,-110,110,262,RingUnder,36,{},true,5);
        for(int K:{0,1})Kit.RestOn(Lintel,HallFront[K]);
        Portal(Lintel,FBay(V(-940,0,0),0.),110,262,true);
        Portal(Lintel,FBay(V(-976,0,0),Pi),110,262,false);

        // Lookout. South, north, west and east walls, with a door on two sides.
        for(int& Id:WatchBase)Id=Kit.Panel(Part::Masonry);
        AcrossY(WatchBase[0],-1,880,-480,60,-40,RingUnder,36,{-310,-110,-40,262},true,6);
        AcrossY(WatchBase[1],1,1420,-480,60,-40,RingUnder,36,{-300,-120,100,205},true,8);
        AcrossX(WatchBase[2],-1,-480,916,1384,-40,RingUnder,36,{1050,1250,-40,262},true,11);
        AcrossX(WatchBase[3],1,60,916,1384,-40,RingUnder,36,{1060,1240,100,205},true,13);

        // Boathouse. The wide slip door gives on the marsh behind it.
        for(int K:{0,1}){DockNorth[K]=Kit.Panel(Part::Masonry);DockSouth[K]=Kit.Panel(Part::Masonry);DockEnd[K]=Kit.Panel(Part::Masonry);}
        AcrossY(DockNorth[0],1,-880,-560,-230,-40,RingUnder,36,{-480,-310,100,205},true,14);
        AcrossY(DockNorth[1],1,-880,-230,300,-40,RingUnder,36,{-230,-30,-40,262},true,16);
        AcrossY(DockSouth[0],-1,-1480,-560,-60,-40,RingUnder,36,{-400,-220,100,205},true,18);
        AcrossY(DockSouth[1],-1,-1480,-60,300,-40,RingUnder,36,{-60,160,-40,280},true,15);
        AcrossX(DockEnd[0],-1,-560,-1444,-916,-40,RingUnder,36,{-1270,-1090,100,205},true,20);
        AcrossX(DockEnd[1],1,300,-1444,-916,-40,RingUnder,36,{-1270,-1090,100,205},true,17);

        for(int K:{0,1})
        {
            const double S=Way(K);
            // Each gate pier wears one of the fort's two great guardians, high
            // enough to walk under, with a turquoise lantern in its jaw.
            GatePier[K]=Kit.Panel(Part::Masonry,360);
            Pier(GatePier[K],V(980,K?200:-380,-40),V(1260,K?380:-200,RingUnder),22+K*5,true);
            Kit.Block(GatePier[K],V(1308,S*290,294),V(46,58,62));
            TideGuardian(GatePier[K],V(1302,S*290,302),1.38,S);
            Lamp(GatePier[K],V(1338,S*290,244),4,15,true);
            Curtain[K]=Kit.Panel(Part::Masonry);
            AcrossX(Curtain[K],1,1260,S*380,S*700,-40,RingUnder,36,{S*470,S*610,100,205},true,24+K*4);
            const FBay Front(V(1264,0,0),0.);
            Banner(Curtain[K],Front,S*422,318,29,214,Dyed);
            Banner(Curtain[K],Front,S*660,318,29,214,Madder);
            Bastion[K]=Kit.Panel(Part::Masonry);
            Pier(Bastion[K],V(1080,K?700:-880,-40),V(1260,K?880:-700,RingUnder),31+K*5);
            Sconce(Bastion[K],FBay(V(1260,S*790,0),0.),0,250,16,false);
            if(!Ornate)continue;
            // Half a pair of ship's ribs over the passage, kept up out of the lane.
            for(double X:{1238.,1010.})GateRib(GatePier[K],X,S);
        }
    }

    // ---- Piles ----------------------------------------------------------
    void Piles()
    {
        const V AlongX(1,0,0),AlongY(0,1,0);
        for(int K:{0,1})
        {
            const double S=Way(K);
            VerandaPost[K][0]=Post(V(-684,S*230,-34),RingUnder,18,1+K,AlongY);
            VerandaPost[K][1]=Post(V(-684,S*640,-34),RingUnder,18,3+K,AlongX);
            VerandaPost[K][2]=Post(V(-920,S*860,-34),RingUnder,18,5+K,AlongX,true);
            Guardian(VerandaPost[K][0],FBay(V(-668,S*230,0),0.),V(0,0,192),.56,Bleach,K==0);
            for(int J=0;J<4;++J)RingPost[K][J]=Post(V(J<3?-260+J*400:940,S*640,-34),RingUnder,16,7+J+K*3,AlongX);
        }
        const V2 Under[]={{480,898},{480,1150},{480,1402},{880,898},{880,1150},{880,1402}};
        for(int K=0;K<6;++K)TerracePost[K]=Post(V(Under[K].X,Under[K].Y,-34),RingUnder,16,K+2,AlongX*(K<3?1.:-1.),K>2);
        const V2 Jetty[]={{580,-898},{580,-1140},{580,-1382},{842,-898},{842,-1140},{842,-1382}};
        for(int K=0;K<6;++K)QuayPost[K]=Post(V(Jetty[K].X,Jetty[K].Y,-34),RingUnder,17,K+5,AlongX*(K<3?1.:-1.),K>2);
        const double Back[]={-602,-260,82};
        for(int K=0;K<3;++K)RearPost[K]=Post(V(-2032,Back[K],-34),RingUnder,16,K+9,AlongY*(K<2?1.:-1.),K!=1);
        // The high bridge stands on whole masts.
        const V2 Tall[]={{-1042,900},{-838,900},{-1042,1222},{-838,1222},{-650,1018},{-650,1222}};
        for(int K=0;K<6;++K)
        {
            Stilt[K]=Post(V(Tall[K].X,Tall[K].Y,-34),HighUnder,16,K+3,AlongX*(K==1?-1.:1.),K<3);
            if(!Ornate)continue;
            for(double Z:{247.,427.})Lashing(Stilt[K],V(Tall[K].X,Tall[K].Y,0),Z,16.4,4);
        }
        // One ship's mast runs from the marsh up through the quay.
        Mast=Post(V(800,-1000,-40),1010,20,3);
        // Two story posts stand in the court. The rigging ties off on them.
        for(int K:{0,1})
        {
            const V Foot(-548,Way(K)*204,-34);
            Story[K]=Post(Foot,612,20,K+4);
            if(!Ornate)continue;
            const FBay Face(Foot+Up(34)+V(18,0,0),0.);
            Guardian(Story[K],Face,V(2,0,452),.82,K?Verdigris:Drift,true);
            Guardian(Story[K],Face,V(0,0,318),.66,K?Drift:Verdigris,false);
            for(double Z:{120.,214.,540.})Turned(Story[K],Foot+Up(34),Z,Z+26,23.6,22.6,Z>500.?Tide:Bleach);
            Trim(Story[K],V(-557,Foot.Y-86,556),V(-539,Foot.Y+86,572),Drift);
            for(double S:{-1.,1.})Lamp(Story[K],V(-548,Foot.Y+S*74,558),14,15,S>0.);
            for(int J=0;J<5;++J)Trim(Story[K],V(-528,Foot.Y-5,24+J*15),V(-524,Foot.Y+5,32+J*15),J%2?Tide:Madder);
        }
    }

    // ---- First floor ----------------------------------------------------
    void FirstDecks()
    {
        for(int K:{0,1})
        {
            const double Low=K?0.:-620.,High=K?620.:0.;
            for(int J:{0,1})
            {
                const int Id=HallDeck[J][K]=Decking(V(J?-1760:-1350,Low,RingUnder),V(J?-1350:-940,High,RingZ),J==0,3+J*5+K*2);
                Kit.RestOn(Id,HallSide[K][J]);
                Kit.RestOn(Id,J?HallRear[K]:HallFront[K]);
                Kit.RestOn(Id,HallPost[K]);
                Lamp(Id,V(J?-1560:-1130,Way(K)*330,RingUnder-3),8,19,false);
            }
        }
        // Veranda across the front of the hall.
        for(int J=0;J<3;++J)VerandaDeck[J]=Decking(V(-940,J==0?-880:J==1?-300:300,RingUnder),V(-660,J==0?-300:J==1?300:880,RingZ),false,11+J*3);
        for(int K:{0,1})
        {
            Kit.RestOn(VerandaDeck[1],VerandaPost[K][0]);
            Kit.RestOn(VerandaDeck[1],HallFront[K]);
            const int End=VerandaDeck[K*2];
            Kit.RestOn(End,VerandaPost[K][1]);
            Kit.RestOn(End,VerandaPost[K][2]);
            Kit.RestOn(End,HallFront[K]);
            Lamp(VerandaDeck[1],V(-800,Way(K)*170,RingUnder-3),6,14,false);
        }
        // One ring round the court, 260 cm wide on both long sides.
        for(int K:{0,1})for(int J=0;J<4;++J)
        {
            const double X=-660+J*400;
            const int Id=Ring[K][J]=Decking(V(X,K?620:-880,RingUnder),V(X+400,K?880:-620,RingZ),false,17+J*3+K*5);
            Kit.RestOn(Id,RingPost[K][J]);
            Kit.RestOn(Id,J?RingPost[K][J-1]:VerandaPost[K][1]);
            if(J<2)Kit.RestOn(Id,K?WatchBase[0]:DockNorth[J]);
        }
        for(int J=0;J<3;++J)
        {
            GateDeck[J]=Decking(V(940,J==0?-620:J==1?-207:207,RingUnder),V(1260,J==0?-207:J==1?207:620,RingZ),true,23+J*4);
            for(int K:{0,1})if(J!=(K?0:2))Kit.RestOn(GateDeck[J],GatePier[K]);
            if(J!=1)Kit.RestOn(GateDeck[J],Curtain[J/2]);
        }
        for(int K:{0,1})
        {
            GateCorner[K]=Decking(V(940,K?620:-880,RingUnder),V(1260,K?880:-620,RingZ),true,29+K*3);
            Kit.RestOn(GateCorner[K],Bastion[K]);
            Kit.RestOn(GateCorner[K],RingPost[K][3]);
            Kit.RestOn(GateCorner[K],Curtain[K]);
            // The lookout's first floor, the terrace beside it, and the rear patio.
            WatchDeck[K]=Decking(V(-480,K?1150:880,RingUnder),V(60,K?1420:1150,RingZ),true,31+K*5);
            for(int J:{K,2,3})Kit.RestOn(WatchDeck[K],WatchBase[J]);
            Lamp(WatchDeck[K],V(-330,K?1290:1010,RingUnder-3),8,17,false);
            RearDeck[K]=Decking(V(-2050,K?-260:-620,RingUnder),V(-1760,K?100:-260,RingZ),false,37+K*4);
            Kit.RestOn(RearDeck[K],HallRear[K]);
            Kit.RestOn(RearDeck[K],RearPost[1]);
            Kit.RestOn(RearDeck[K],RearPost[K*2]);
            LoftDeck[K]=Decking(V(K?-130:-560,-1480,RingUnder),V(K?300:-130,-880,RingZ),false,41+K*3);
            Kit.RestOn(LoftDeck[K],DockNorth[K]);
            Kit.RestOn(LoftDeck[K],DockSouth[K]);
            Kit.RestOn(LoftDeck[K],DockEnd[K]);
            Lamp(LoftDeck[K],V(K?60:-420,-1010,RingUnder-3),8,18,false);
        }
        for(int K=0;K<4;++K)
        {
            // Near and far rows, inner and outer bays.
            const int Out=K%2,Far=K/2;
            Terrace[K]=Decking(V(Out?480:60,Far?1150:880,RingUnder),V(Out?900:480,Far?1420:1150,RingZ),true,43+K*3);
            Kit.RestOn(Terrace[K],TerracePost[1]);
            Kit.RestOn(Terrace[K],TerracePost[Far*2]);
            if(Out)for(int J:{Far?5:3,4})Kit.RestOn(Terrace[K],TerracePost[J]);
            else Kit.RestOn(Terrace[K],WatchBase[3]);
            Quay[K]=Decking(V(Out?580:300,Far?-1400:-1140,RingUnder),V(Out?860:580,Far?-1140:-880,RingZ),false,47+K*3);
            Kit.RestOn(Quay[K],QuayPost[1]);
            Kit.RestOn(Quay[K],QuayPost[Far*2]);
            if(Out)for(int J:{Far?5:3,4})Kit.RestOn(Quay[K],QuayPost[J]);
            else Kit.RestOn(Quay[K],DockEnd[1]);
        }
    }

    // ---- Flights --------------------------------------------------------
    void Flights()
    {
        // Court to veranda, quay to marsh, terrace to marsh, and up the back.
        Flight(V(-100,490,0),Pi,240,2);
        Flight(V(600,-1960,0),Quarter,220,5);
        Flight(V(1460,1010,0),Pi,220,3);
        Flight(V(-1905,660,0),-Quarter,220,6);
        // Two inner flights start from first floor decks.
        const int Hall=Flight(V(-1600,-300,RingZ),Quarter,220,4),Watch=Flight(V(620,1270,RingZ),Pi,200,1);
        for(int K:{0,1})Kit.RestOn(Hall,HallDeck[1][K]);
        for(int K:{2,3})Kit.RestOn(Watch,Terrace[K]);
    }

    // ---- Chart room -----------------------------------------------------
    void ChartRoom()
    {
        for(int K:{0,1})
        {
            const double S=Way(K);
            ChartFront[K]=Kit.Panel(Part::Timber,190);
            AcrossX(ChartFront[K],1,-942,S*110,S*592,RingZ,HighUnder,28,{S*240,S*420,456,566},false,6+K*8);
            Kit.RestOn(ChartFront[K],HallDeck[0][K]);
            Kit.RestOn(ChartFront[K],HallFront[K]);
            Sconce(ChartFront[K],FBay(V(-942,0,RingZ),0.),S*510,246,15,false);
            for(int J:{0,1})
            {
                const int Id=ChartSide[K][J]=Kit.Panel(Part::Timber,190);
                AcrossY(Id,S,S*620,J?-1760:-1368,J?-1368:-942,RingZ,HighUnder,28,J?FGap{}:FGap{-1270,-1090,456,566},false,8+J*5+K*2);
                Kit.RestOn(Id,HallDeck[J][K]);
                Kit.RestOn(Id,HallSide[K][J]);
            }
            ChartPost[K]=Post(V(-1430,S*200,RingZ),HighUnder,18,5+K,V(0,1,0));
            Kit.RestOn(ChartPost[K],HallDeck[1][K]);
            Guardian(ChartPost[K],FBay(V(-1414,S*200,RingZ),0.),V(0,0,184),.54,Bleach,K==0);
            ChartRear[K]=Kit.Panel(Part::Timber,190);
            // The rear door leads to the patio, the window looks over its stair.
            AcrossX(ChartRear[K],-1,-1760,K?-200:-592,K?592:-200,RingZ,HighUnder,28,
                K?FGap{300,480,456,566}:FGap{-560,-350,RingZ,610},false,K?14:9);
            Kit.RestOn(ChartRear[K],HallDeck[1][K]);
            Kit.RestOn(ChartRear[K],HallRear[K]);
        }
        const int Lintel=Kit.Panel(Part::Timber,190);
        AcrossX(Lintel,1,-942,-110,110,610,HighUnder,28,{},false,3);
        for(int K:{0,1})Kit.RestOn(Lintel,ChartFront[K]);
        Portal(Lintel,FBay(V(-942,0,RingZ),0.),110,250,true);
        Portal(Lintel,FBay(V(-970,0,RingZ),Pi),110,250,false);
    }

    // ---- Lantern deck and the great hull over it ------------------------
    void LanternLevel()
    {
        for(int J=0;J<3;++J)
        {
            const double Y0=J==0?-620:J==1?-207:207,Y1=J==0?-207:J==1?207:620;
            LanternDeck[J]=Decking(V(-1476,Y0,HighUnder),V(-800,Y1,HighZ),true,5+J*4);
            for(int K:{0,1})
            {
                if(J==(K?0:2))continue;
                Kit.RestOn(LanternDeck[J],ChartFront[K]);
                Kit.RestOn(LanternDeck[J],ChartPost[K]);
                if(J!=1)Kit.RestOn(LanternDeck[J],ChartSide[K][0]);
            }
            Lamp(LanternDeck[J],V(-1180,J==1?0:(Y0+Y1)*.5,HighUnder-3),10,18,false);
            // Brackets carry the front of the deck out over the veranda.
            for(double Y:{Y0+50,Y1-50})Spar(LanternDeck[J],V(-942,Y,HighUnder-96),V(-812,Y,HighUnder-6),8,10,Drift);
        }
        for(int K:{0,1})
        {
            LanternDeck[3+K]=Decking(V(-1760,K?260:-620,HighUnder),V(-1476,K?620:-300,HighZ),false,19+K*3);
            Kit.RestOn(LanternDeck[3+K],ChartSide[K][1]);
            Kit.RestOn(LanternDeck[3+K],ChartRear[K]);
        }
        // The wall head beside the stair well is part of the landing.
        Mass(LanternDeck[4],V(-1760,-300,HighUnder),V(-1724,260,HighZ),Hulk);

        auto Rail=[&](int Deck,V Heart,double Angle,double Half,int Shields,int Seed)
        {
            const int Id=Kit.Panel(Part::Timber);
            Bulwark(Id,FBay(Heart,Angle),Half,Shields,Seed);
            Kit.RestOn(Id,LanternDeck[Deck]);
            return Id;
        };
        // The middle of the front stands open. It is a fair leap to the veranda.
        const int Prow=Rail(1,V(-807,-141,HighZ),0.,66,1,2);
        Bulwark(Prow,FBay(V(-807,141,HighZ),0.),66,1,3);
        for(int K:{0,1})
        {
            const double S=Way(K);
            Rail(K*2,V(-807,S*413.5,HighZ),0.,206,2,4+K);
            Rail(3+K,V(-1618,S*613,HighZ),S*Quarter,142,0,8+K);
        }
        Rail(0,V(-1138,-613,HighZ),-Quarter,338,0,6);
        Rail(2,V(-1268,613,HighZ),Quarter,208,2,9);
        Rail(3,V(-1753,-453,HighZ),Pi,153,0,11);
        Rail(4,V(-1753,153,HighZ),Pi,453,0,13);
        // Two sides of the stair well. The landing side is open.
        const int Well=Rail(3,V(-1600,-307,HighZ),Quarter,124,0,14);
        Bulwark(Well,FBay(V(-1469,-25,HighZ),Pi),275,0,15);
        Kit.RestOn(Well,LanternDeck[1]);

        const V2 Masts[]={{-1736,594},{-1270,594},{-826,572}};
        for(int K:{0,1})for(int J=0;J<3;++J)
        {
            const double S=Way(K),X=Masts[J].X,Y=S*Masts[J].Y;
            const int Id=HullPost[K][J]=Post(V(X,Y,HighZ),958,14,J*2+K,V(J==2?-1:1,0,0),J!=1);
            Kit.RestOn(Id,LanternDeck[J==0?3+K:K*2]);
            // One beam runs along the three masts. Each carries it half way to the next.
            const V2 Near=(Masts[FMath::Max(J-1,0)]+Masts[J])*.5,Far=(Masts[J]+Masts[FMath::Min(J+1,2)])*.5;
            Spar(Id,V(Near.X,S*Near.Y,940),V(Far.X,S*Far.Y,940),8,9,Hulk);
            // The gunwale lies on an outrigger, well above any head.
            Trim(Id,V(X-9,S*486,945),V(X+9,S*730,971),Drift);
            Guardian(Id,FBay(V(X,Y,HighZ),J==2?0.:S*Quarter),V(13,0,158),.42,J%2?Verdigris:Bleach,J==2);
            Lamp(Id,V(X,S*504,948),3,12,J==0);
        }
    }

    void GreatHull()
    {
        FHull H(V(0,0,965),0.,-1900,-520,715,540);
        H.Bow=.652;H.Full=2.6;H.Rake=190;H.Sweep=.16;H.Sag=26;H.Droop=36;
        constexpr double Bays[]={0.,.27,.53,.78,1.};
        constexpr double Cuts[]={0.,.36,.66,.97};
        for(int K:{0,1})for(int J=0;J<4;++J)
        {
            const double S=Way(K),T0=Bays[J],T1=Bays[J+1],Span=T1-T0;
            const int Id=HullSide[K][J]=Kit.Panel(Part::Roof,210);
            // The bow hangs from the bay behind it. The rest stand on the masts.
            if(J==3)Kit.RestOn(Id,HullSide[K][2]);
            else Kit.RestOn(Id,HullPost[K][J]);
            if(J==1 || J==2)Kit.RestOn(Id,HullPost[K][J-1]);
            for(int N=0;N<3;++N)Plate(Id,H,T0,T1,Cuts[N],Cuts[N+1],S,-1,6);
            Strakes(Id,H,T0,T1,S,190,6,J*4+K*7);
            Gunwale(Id,H,T0,T1,S,J==3?6:3,11);
            for(double T:{.06,.54})Frame(Id,H,T0+Span*T,S,6,9);
            // Copper, canvas and somebody's painted door keep the rain out.
            if(J<3)
            {
                Patch(Id,H,T0+Span*.14,T0+Span*(.4+.08*K),.27,.52,S,8.6,J%2?Verdigris:Sailcloth,J+K*5);
                Patch(Id,H,T0+Span*.55,T0+Span*.82,.55+.05*K,.79,S,8.6,J==1?Dyed:Rust,J+K*5+20);
                Portlight(Id,H,T0+Span*.7,.31,S,19,J==1);
                Portlight(Id,H,T0+Span*.2,.66,S,13,J!=1);
            }
            else Patch(Id,H,T0+Span*.12,T0+Span*.4,.4,.66,S,8.6,Verdigris,40+K);
        }
        // Eyes on the bow, so the hall looks down its own approach. They scowl like the
        // guardians do, under one heavy brow each.
        if(Ornate)
            for(int K:{0,1})
            {
                const double S=Way(K);
                const int Id=HullSide[K][3];
                const V Gaze=H.Lit(.9,.5,S);
                const Paint Pit=Shade(Tar,-.7);
                Portlight(Id,H,.9,.5,S,34,true);
                Spun(Id,H.On(.9,.5,S,7.),{{18.5,3.5,Pit},{16.4,10.5,Pit},{15.2,11.4,AmberGlow},{8.,16.,AmberHeart},{0.,17.6,AmberHeart}},20,-.2,FQuat::FindBetweenNormals(V::UpVector,Gaze));
                static const V Scowl[]={V(.953,.519,0),V(.928,.546,0),V(.897,.571,0),V(.861,.589,0),V(.822,.596,0)};
                Limb(Id,[&](double U){const V Place=Curve(Scowl,U);return H.On(Place.X,Place.Y,S,9.);},Gaze,Evenly(14,1.15),8,ShutFoot|ShutTip,.3,[&](double U,double W)
                {
                    return FReach{13.*FMath::Pow(sin(Pi*(.14+.83*U)),.8)*(.8+.3*FMath::Abs(sin(2.*Pi*W))),Shade(Tar,.2*FMath::Max(0.,sin(2.*Pi*W))-.08+.06*cos(11.*Pi*U))};
                });
            }

        Keel=Kit.Panel(Part::Timber,200);
        for(int K:{0,1})for(int J:{1,2})Kit.RestOn(Keel,HullSide[K][J]);
        Brace(Keel,H.Raw(0,1,0),H.Raw(.6,1,0),13,20);
        Brace(Keel,H.Raw(.6,1,0),H.Raw(1,1,0),13,20);
        Brace(Keel,H.Raw(1,0,0),H.Raw(1,1,0),12,16);
        Ridge(Keel,H,14,15);
        Stem(Keel,H,1,14);
        Crook(Keel,H.Raw(0,1,0)+V(12,0,4),V(-1,0,0),38,10,false);

        // The beacon. It hangs from the prow and can be seen across the marsh.
        const int Beacon=Kit.Panel(Part::Prop,140);
        Kit.RestOn(Beacon,Keel);
        const V Tip=Crook(Beacon,H.Raw(1,1,0)-V(16,0,8),V(1,0,0),80,16,true);
        Kit.Block(Beacon,Tip-Up(66),V(28,28,44));
        Lamp(Beacon,Tip,14,40,true);
        // A second, wider cage swells round the glass, with a hoop at its waist.
        for(int K=0;K<6;++K)
        {
            const V D=Compass(K*Pi/3.)*47;
            const V Rib[]={Tip-Up(4)+D*.2,Tip-Up(28)+D*.8,Tip-Up(64)+D,Tip-Up(98)+D*.82,Tip-Up(124)+D*.3};
            Cord(Beacon,[&](double U){return Curve(Rib,U);},10,1.8,Brass,5);
        }
        Loop(Beacon,Tip-Up(64),47.5,2.,Brass,24);

        // A great cabin window lights the stern.
        const int Stern=Kit.Panel(Part::Timber,200);
        for(int K:{0,1})Kit.RestOn(Stern,HullSide[K][0]);
        Transom(Stern,H,0,-1,3);
        if(!Ornate)return;
        const FBay Aft(V(-1907,0,965),Pi);
        for(int K=-2;K<3;++K)
        {
            const double Y=K*158.,Low=74,High=178-14*FMath::Abs(K);
            Dress(Stern,Aft,V(-1,Y-52,Low),V(4,Y+52,High),AmberGlow);
            Dress(Stern,Aft,V(-1,Y-62,Low-12),V(11,Y+62,Low),Bleach);
            Dress(Stern,Aft,V(-1,Y-60,High),V(10,Y+60,High+9),Bleach);
            for(double T:{-52.,-18.,18.,52.})Dress(Stern,Aft,V(-1,Y+T-3,Low),V(8,Y+T+3,High),Drift);
        }
        Moon(Stern,Aft,V(1,0,330),64,Bone);
    }

    // ---- Breastworks of the ring ----------------------------------------
    int Guard(int Deck,V Heart,double Angle,double Half,int Shields,int Seed)
    {
        const int Id=Kit.Panel(Part::Timber);
        Bulwark(Id,FBay(Heart,Angle),Half,Shields,Seed);
        Kit.RestOn(Id,Deck);
        return Id;
    }
    void Breastworks()
    {
        // The veranda looks down on the court from behind three shields. There is
        // a gap beside them to drop through.
        const int Brow=Guard(VerandaDeck[1],V(-667,70,RingZ),0.,280,3,3);
        Kit.RestOn(Brow,VerandaDeck[2]);
        Guard(VerandaDeck[0],V(-667,-468,RingZ),0.,138,1,7);
        for(int K:{0,1})
        {
            const double S=Way(K),In=-S*Quarter;
            const int End=Guard(VerandaDeck[K*2],V(-800,S*873,RingZ),S*Quarter,140,1,9+K);
            Bulwark(End,FBay(V(-933,S*743,RingZ),Pi),123,0,11+K);
            // Inner edge of the ring. The second bay is left half open.
            Guard(Ring[K][0],V(-460,S*627,RingZ),In,198,0,2+K);
            Guard(Ring[K][1],V(-135,S*627,RingZ),In,125,1,4+K);
            Guard(Ring[K][2],V(340,S*627,RingZ),In,200,2,6+K);
            Guard(Ring[K][3],V(737,S*627,RingZ),In,197,0,8+K);
            Guard(Ring[K][0],V(K?-573:-613,S*873,RingZ),S*Quarter,K?87:47,0,10+K);
            // Gate walk. Shields face the approach, plain boards face the court.
            Guard(GateDeck[K*2],V(1250,S*413.5,RingZ),0.,206,2,12+K);
            Guard(GateDeck[K*2],V(947,S*471,RingZ),Pi,141,0,14+K);
            const int Corner=Guard(GateCorner[K],V(1250,S*750,RingZ),0.,130,1,16+K);
            Bulwark(Corner,FBay(V(1092,S*873,RingZ),S*Quarter),151,0,18+K);
            // Rear patio, open to its stair at the +Y end.
            Guard(RearDeck[K],V(-2043,K?-87:-440,RingZ),Pi,K?173:180,K?0:1,20+K);
        }
        Guard(GateDeck[1],V(1250,0,RingZ),0.,206,2,5);
        Guard(GateDeck[1],V(947,0,RingZ),Pi,150,2,8);
        Guard(RearDeck[0],V(-1898,-613,RingZ),-Quarter,138,0,3);
        // Quay and terrace.
        Guard(Quay[2],V(388,-1393,RingZ),-Quarter,86,0,5);
        const int Berth=Guard(Quay[3],V(790,-1393,RingZ),-Quarter,64,0,6);
        Bulwark(Berth,FBay(V(853,-1263,RingZ),0.),123,1,7);
        Guard(Quay[1],V(853,-1010,RingZ),0.,128,1,9);
        Guard(Terrace[2],V(270,1413,RingZ),Quarter,210,2,4);
        Guard(Terrace[3],V(690,1413,RingZ),Quarter,208,0,2);
        Guard(Terrace[3],V(893,1277,RingZ),0.,129,1,10);
    }

    // ---- Gate -----------------------------------------------------------
    void Gatehouse()
    {
        for(int K:{0,1})
        {
            // Both leaves are lashed back against the passage walls.
            const double S=Way(K);
            const int Door=Kit.Panel(Part::Timber,180);
            Mass(Door,V(792,S*203,4),V(980,S*215,250),Tar);
            Kit.RestOn(Door,GatePier[K]);
            const FBay Face(V(886,S*203,0),-S*Quarter);
            Siding(Door,Face,-94,94,6,248,4+K*3);
            for(double Z:{44.,196.})Dress(Door,Face,V(0,-94,Z),V(7,94,Z+15),Verdigris);
            Dress(Door,Face,V(1,-104,116),V(6.5,104,130),Bleach,FQuat(V::ForwardVector,S*.62));
            const FBay Rear(V(886,S*215,0),S*Quarter);
            Siding(Door,Rear,-94,94,6,248,5+K*3);
        }
        for(int K=0;K<4;++K)
        {
            const double S=K<2?-1.:1.,X=1100+S*135,Y=K%2?190:-190;
            GatePost[K]=Post(V(X,Y,RingZ),626,12,K+6,V(0,K%2?-1:1,0),true);
            Kit.RestOn(GatePost[K],GateDeck[1]);
            // A beam ties each pair, and the long sides of the roof lie on arms.
            Trim(GatePost[K],V(X-7,Y,604),V(X+7,0,620),Hulk);
            Trim(GatePost[K],V(1100+S*92,Y-7,614),V(1100+S*240,Y+7,634),Drift);
        }
        FHull H(V(1100,0,628),Quarter,-400,400,235,180);
        H.Stern=.3;H.Bow=.7;H.Full=2.2;H.Rake=52;H.Sweep=.4;H.Droop=12;
        for(int K:{0,1})for(int J:{0,1})
        {
            // Side 1 of this hull lies towards the court.
            const double S=Way(K),T0=J*.5;
            const int Id=GateHull[K][J]=Kit.Panel(Part::Roof);
            Kit.RestOn(Id,GatePost[(K?0:2)+J]);
            Plate(Id,H,T0,T0+.5,0,.45,S,-1,5);
            Plate(Id,H,T0,T0+.5,.45,.97,S,-1,5);
            Strakes(Id,H,T0,T0+.5,S,130,4.5,K*5+J*3);
            Gunwale(Id,H,T0,T0+.5,S,5,8);
            for(double T:{.12,.36})Frame(Id,H,J?1.-T:T,S,4.5,6);
            Patch(Id,H,T0+(J?.1:.22),T0+(J?.26:.38),.3,.58,S,6.8,J==K?Verdigris:Sailcloth,60+J+K*2);
            Lamp(Id,H.At(J?.66:.34,.12,S,-4),8,13,false);
        }
        const int Crest=Kit.Panel(Part::Timber);
        for(int K:{0,1})for(int J:{0,1})Kit.RestOn(Crest,GateHull[K][J]);
        Brace(Crest,H.Raw(0,1,0),H.Raw(.5,1,0),9,13);
        Brace(Crest,H.Raw(.5,1,0),H.Raw(1,1,0),9,13);
        Ridge(Crest,H,10,10);
        for(double T:{0.,1.})
        {
            Stem(Crest,H,T,8);
            const V Tip=Crook(Crest,H.Raw(T,1,0),V(0,T>.5?1:-1,0),36,9,false);
            Lamp(Crest,Tip,5,13,false,EHold::Far);
        }
        // The fort's sign stands on the ridge between two pennants.
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            const V Staff=H.Raw(.5+S*.27,1,0);
            Pole(Crest,Staff,Staff+Up(156),3.4,Tar);
            Pennant(Crest,Staff+Up(140),150,13,S<0.?Madder:Dyed);
        }
        const FBay Sign(V(1100,0,820),0.);
        Dress(Crest,Sign,V(-4,-6,-12),V(4,6,30),Tar);
        // Two halves of one casting. They meet at the rim, so the sign is solid from the side.
        Moon(Crest,Sign,V(1,0,86),44,AmberGlow);
        Moon(Crest,FBay(V(1100,0,820),Pi),V(1,0,86),44,AmberGlow);
    }
    // ---- Lookout --------------------------------------------------------
    void Lookout()
    {
        for(int& Id:WatchWall)Id=Kit.Panel(Part::Timber,190);
        AcrossY(WatchWall[0],-1,880,-480,60,RingZ,HighUnder,28,{-310,-110,RingZ,610},false,3);
        AcrossY(WatchWall[1],1,1420,-480,60,RingZ,HighUnder,28,{-300,-120,456,566},false,6);
        AcrossX(WatchWall[2],-1,-480,908,1392,RingZ,HighUnder,28,{1060,1240,456,566},false,8);
        AcrossX(WatchWall[3],1,60,908,1392,RingZ,HighUnder,28,{930,1130,RingZ,610},false,5);
        for(int J=0;J<4;++J)
        {
            Kit.RestOn(WatchWall[J],WatchBase[J]);
            for(int K:{0,1})if(J>1 || J==K)Kit.RestOn(WatchWall[J],WatchDeck[K]);
        }
        for(int K:{0,1})
        {
            WatchHigh[K]=Decking(V(-480,K?1150:880,HighUnder),V(60,K?1420:1150,HighZ),true,7+K*4);
            for(int J:{K,2,3})Kit.RestOn(WatchHigh[K],WatchWall[J]);
            Lamp(WatchHigh[K],V(-210,K?1290:1030,HighUnder-3),10,16,false);
        }
        Guard(WatchHigh[0],V(-210,887,HighZ),-Quarter,270,2,4);
        Guard(WatchHigh[1],V(-210,1413,HighZ),Quarter,270,2,7);
        // The east side opens at the flight, the west side at the high bridge.
        Kit.RestOn(Guard(WatchHigh[0],V(53,1025,HighZ),0.,131,1,9),WatchHigh[1]);
        const int West=Guard(WatchHigh[0],V(-473,947,HighZ),Pi,53,0,11);
        Bulwark(West,FBay(V(-473,1323,HighZ),Pi),83,0,12);
        Kit.RestOn(West,WatchHigh[1]);

        // Clear a full third-person camera at the top of the flight. Keep
        // the awning, knees and hanging light attached to the same posts.
        constexpr double Beam=HighZ+351.;
        for(int K=0;K<4;++K)
        {
            const double S=Way(K%2),X=-210+S*252,Y=K<2?898:1402;
            WatchPost[K]=Post(V(X,Y,HighZ),Beam,13,K+2,V(0,K<2?1:-1,0),true);
            Kit.RestOn(WatchPost[K],WatchHigh[K/2]);
            // Beam and arm, as on the lantern deck. Each post carries half the beam.
            Trim(WatchPost[K],V(X-8,Y,Beam-20),V(X+8,1150,Beam-4),Hulk);
            Trim(WatchPost[K],V(-210+S*196,Y-8,Beam-8),V(-210+S*302,Y+8,Beam+16),Drift);
            Guardian(WatchPost[K],FBay(V(X,Y,HighZ),K<2?-Quarter:Quarter),V(12,0,156),.4,K%2?Bleach:Verdigris,K<2);
            Lamp(WatchPost[K],V(-210+S*206,Y,Beam-5),3,11,K%2==0);
        }
        // Broadside to the approach, with both ends swept up.
        FHull H(V(-210,1150,Beam+9),Quarter,-420,420,345,285);
        H.Stern=.35;H.Bow=.65;H.Full=2.2;H.Rake=64;H.Sweep=.36;H.Droop=16;
        for(int K:{0,1})for(int J:{0,1})
        {
            const double S=Way(K),T0=J*.5;
            const int Id=WatchHull[K][J]=Kit.Panel(Part::Roof,190);
            Kit.RestOn(Id,WatchPost[J*2+(K?0:1)]);
            Plate(Id,H,T0,T0+.5,0,.45,S,-1,6);
            Plate(Id,H,T0,T0+.5,.45,.97,S,-1,6);
            Strakes(Id,H,T0,T0+.5,S,140,5,K*3+J*5+2);
            Gunwale(Id,H,T0,T0+.5,S,5,9);
            for(double T:{.14,.4})Frame(Id,H,J?1.-T:T,S,5,7);
            Patch(Id,H,T0+(J?.08:.24),T0+(J?.24:.42),.28,.54,S,7.4,J==K?Rust:Verdigris,70+J+K*2);
            Portlight(Id,H,J?.66:.34,.34,S,15,true);
        }
        const int Crest=Kit.Panel(Part::Timber);
        for(int K:{0,1})for(int J:{0,1})Kit.RestOn(Crest,WatchHull[K][J]);
        Brace(Crest,H.Raw(0,1,0),H.Raw(.5,1,0),10,14);
        Brace(Crest,H.Raw(.5,1,0),H.Raw(1,1,0),10,14);
        Ridge(Crest,H,10,11);
        for(double T:{0.,1.})
        {
            Stem(Crest,H,T,9);
            const V Tip=Crook(Crest,H.Raw(T,1,0),V(0,T>.5?1:-1,0),44,10,false);
            Lamp(Crest,Tip,6,16,true,EHold::Far);
        }
        const V Staff=H.Raw(.5,1,0);
        Pole(Crest,Staff,Staff+Up(210),4.5,Drift);
        Ball(Crest,Staff+Up(214),V(9.),Brass);
        Pennant(Crest,Staff+Up(184),210,18,Dyed);
    }

    // ---- High bridge ----------------------------------------------------
    // A pole on the line of a rail, with a lantern held out over the walk.
    void Gallows(int Id,V Foot,V Lean,bool Sea)
    {
        Pole(Id,Foot,Foot+Up(246),4.5,Tar,10);
        Bracket(Id,Foot+Up(235),Lean.GetSafeNormal(),46.*Lean.Size(),Drift);
        Lamp(Id,Foot+Up(243)+Lean*46,3,11,Sea);
    }
    void HighBridge()
    {
        Bridge[0]=Decking(V(-1060,620,HighUnder),V(-820,930,HighZ),true,3);
        Bridge[1]=Decking(V(-1060,930,HighUnder),V(-820,1240,HighZ),true,8);
        Bridge[2]=Decking(V(-820,1000,HighUnder),V(-480,1240,HighZ),false,12);
        Kit.RestOn(Bridge[0],LanternDeck[2]);
        for(int K:{0,1})Kit.RestOn(Bridge[0],Stilt[K]);
        for(int K=0;K<4;++K)Kit.RestOn(Bridge[1],Stilt[K]);
        for(int K:{3,4,5})Kit.RestOn(Bridge[2],Stilt[K]);
        for(int K:{0,1})Kit.RestOn(Bridge[2],WatchHigh[K]);

        const int Near=Guard(Bridge[0],V(-1053,775,HighZ),Pi,155,0,2);
        Bulwark(Near,FBay(V(-827,775,HighZ),0.),155,0,3);
        const int Bend=Guard(Bridge[1],V(-1053,1085,HighZ),Pi,155,1,5);
        Bulwark(Bend,FBay(V(-933,1233,HighZ),Quarter),113,0,6);
        Bulwark(Bend,FBay(V(-827,965,HighZ),0.),35,0,7);
        const int Far=Guard(Bridge[2],V(-650,1233,HighZ),Quarter,170,0,8);
        Bulwark(Far,FBay(V(-650,1007,HighZ),-Quarter),170,0,9);
        Gallows(Near,V(-827,896,HighZ),V(-1,0,0),false);
        Gallows(Bend,V(-1053,1226,HighZ),V(.7,-.7,0),false);
        Gallows(Far,V(-650,1007,HighZ),V(0,1,0),false);
    }

    // ---- Boathouse ------------------------------------------------------
    // Canvas over cork. The grab line bows away from the ring between
    // the four bindings, and loops back to the peg at the top.
    void Lifebuoy(int Id,const FBay& F,double R)
    {
        if(!Ornate)return;
        const V Hub=F.At(V(16,0,0));
        const FQuat Out=F.Turn*Outward();
        const V Axis=Out.GetAxisZ();
        auto Rim=[&](double Angle){return Out.RotateVector(Compass(Angle));};
        Weave(Id,16,64,0,-.1,[&](int J,int K)
        {
            const double A=K*Pi/32.,B=J*Pi/8.,Tie=K%16;
            const double Thick=.248*R*(K%16==0?.91:K%16==1 || K%16==15?.98:1.);
            const Paint& Cloth=Tie==0.?Rope:Tie>=4. && Tie<=12.?Madder:Sailcloth;
            return FKnot{Hub+Rim(A)*(R+Thick*cos(B))+Axis*(Thick*.88*sin(B)),
                Shade(Cloth,.09*sin(B)+.12*cos(B)*sin(A)-(K%16?.01:.17))};
        });
        for(int K=0;K<4;++K)
        {
            const double A=K*Quarter;
            Cord(Id,[&](double U)
            {
                const double Loose=sin(Pi*U);
                return Hub+Rim(A+U*Quarter)*(R*(1.18+.26*Loose))+Axis*(3.*Loose)-Up(2.8*Loose);
            },14,1.65,Rope,8);
            const V Here=Hub+Rim(A)*R;
            for(double S:{-1.,1.})
                Cord(Id,[&](double U)
                {
                    const double B=2.*Pi*U;
                    return Here+Rim(A+Quarter)*(S*1.55)+Rim(A)*(.247*R*cos(B))+Axis*(.225*R*sin(B));
                },16,1.24,Tar,6);
        }
        Spun(Id,F.At(V(0,0,R*.69)),{{4.6,-1.,Tar},{4.4,20.,Oiled},{5.6,21.,Brass},{5.1,23.,GoldLeaf},{0.,23.6,Copper}},14,.4,Out);
    }

    // A kedge hung by its eye, with a tapered stock and two broad palms.
    void Kedge(int Id,const FBay& F,double Scale)
    {
        if(!Ornate)return;
        const FQuat Out=F.Turn*Outward();
        auto Point=[&](double Y,double Z){return F.At(V(15.,Scale*Y,Scale*Z));};
        Spun(Id,Point(0,-51.),{{0.,-3.,Brass},{9.,2.,Copper},{8.6,8.,KeelBlue},
            {5.9,12.,Verdigris},{4.1,73.*Scale,KeelBlue},{5.3,76.*Scale,Copper},{5.4,82.*Scale,GoldLeaf},
            {4.2,84.*Scale,KeelBlue},{4.2,96.*Scale,Tide}},16,.4);
        const V Eye=Point(0,52);
        Kit.Art(Id).Hoop(Kit.At(Eye),12.*Scale,3.2,Brass,24,8,Kit.Turn(Out));
        Spun(Id,Eye+Up(5.*Scale),{{4.3,-17.,Tar},{4.1,4.,Hulk},{5.2,6.,Brass},{0.,8.,Copper}},14,.45,Out);
        Baulk(Id,[&](double U){return Point((U-.5)*87.,26.)-Out.GetAxisZ()*5.;},2,V::UpVector,4.,5.5,Oiled,.84);
        for(double S:{-1.,1.})
        {
            const V Arm[]={Point(0,-46.),Point(S*14.,-44.),Point(S*31.,-35.),Point(S*43.,-20.)};
            Limb(Id,[&](double U){return Curve(Arm,U);},F.Turn.GetAxisX(),Evenly(12),10,0,-.1,
                [&](double U,double W){return FReach{7.7-3.6*U,Blend(KeelBlue,Verdigris,.34+.4*sin(W*2.*Pi)+.2*U)};});
            const V Leaf0[]={Point(S*36.,-29.),Point(S*40.,-25.),Point(S*44.,-19.),Point(S*48.,-6.),Point(S*48.,-2.)};
            Weave(Id,4,12,ShutFoot|ShutTip,.4,[&](int J,int K)
            {
                const double A=K*Pi/6.,Wide=J==2?12.4:J==1?10.:J==3?4.:0.;
                const V Side=F.Turn.RotateVector(V(0,1,-.42*S));
                return FKnot{Leaf0[J]+Side*(Wide*cos(A))-F.Turn.GetAxisX()*(.36*Wide*sin(A)),
                    Shade(J<2?Verdigris:J<3?Copper:GoldLeaf,.22*cos(A))};
            });
            const V P=Point(S*37.,26.)-Out.GetAxisZ()*5.;
            Spun(Id,P,{{7.8,-3.,Copper},{8.1,-2.4,GoldLeaf},{8.1,2.4,Brass},{7.6,3.,Copper}},12,.35,
                FQuat::FindBetweenNormals(V::UpVector,F.Turn.GetAxisY()));
        }
    }

    // Two worn bollards set halfway into the ship's timbers either side
    // of the slip. The line coils continuously around the narrow waist.
    void BoatyardDoor(int Id,const FBay& F,double Half,double Head)
    {
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            const V Root=F.At(V(8.,S*(Half+12.),0));
            Spun(Id,Root,{{10.,1.,Tar},{10.,20.,KeelBlue},{11.,24.,Copper},{10.5,27.,Brass},
                {8.,30.,KeelBlue},{7.9,Head*.42,Tide},{7.6,Head*.63,Tide},{7.2,Head-37.,KeelBlue},
                {9.9,Head-33.,Copper},{9.9,Head-27.,GoldLeaf},{8.7,Head-24.,KeelBlue},
                {10.1,Head-12.,Tide},{12.,Head-6.,KeelBlue},{10.8,Head+3.,Tar},{0.,Head+3.,Tar}},20,.48);
            Cord(Id,[&](double U)
            {
                return Root+F.Turn.RotateVector(Compass(6.8*Pi*U+.6*Pi))*8.4+Up(Head*.42+16.5*U);
            },48,2.35,Rope,8);
            for(double Z:{42.,Head-52.})
                Spun(Id,Root+Up(Z),{{3.2,6.,Tar},{3.1,9.,Brass},{0.,10.,GoldLeaf}},10,.5,F.Turn*Outward());
            const V Toe=F.At(V(6.,S*(Half+41.),Head+9.));
            const V Top=F.At(V(10.,S*(Half+12.),Head-25.));
            Baulk(Id,[&](double T)
            {
                return FMath::Lerp(Toe,Top,T)+Up(7.8*sin(Pi*T));
            },6,F.Turn.GetAxisX(),5.8,7.,Oiled);
        }
        Baulk(Id,[&](double U){return F.At(V(12.,(2.*U-1.)*(Half+34.),Head+10.+2.8*sin(2.*Pi*U)));},
            10,V::UpVector,4.,5.2,KeelBlue);
        for(int N=-2;N<=2;++N)
        {
            const double Y=N*Half*.44;
            Spun(Id,F.At(V(14,Y,Head+10.+2.8*sin(Pi+Pi*Y/(Half+34.)))),
                {{3.7,0.,Rust},{3.2,3.,Brass},{0.,4.,GoldLeaf}},12,.4,F.Turn*Outward());
        }
    }

    // The ferry's helm frames the gable light. The spokes are turned right
    // through the felloe, with a brass ferrule where the hand finds them.
    void Helm(int Id,const FBay& Face,bool QuaySide)
    {
        if(!Ornate)return;
        const FQuat Out=Face.Turn*Outward();
        const V Hub=Face.At(V(0,0,122));
        const Paint& Rim=QuaySide?Oiled:KeelBlue;
        const Paint& Lens=QuaySide?AmberGlow:TideGlow;
        Spun(Id,Hub,{{68.,-5.,Tar},{71.,1.,KeelBlue},{70.5,4.,Tide},{67.,7.8,TidePale},
            {63.,7.,KeelBlue},{47.,7.,KeelBlue},{43.,3.,Tar}},64,.42,Out);
        Spun(Id,Hub,{{45.,1.,Shade(Lens,-.38)},{42.,3.,Lens},{31.,5.4,Lens},
            {17.,7.1,QuaySide?AmberHeart:TideHeart},{0.,7.3,QuaySide?LampHeart:TideHeart}},56,-1.,Out);
        Spun(Id,Hub,{{62.,5.,Tar},{64.7,8.,Rust},{65.,12.,Brass},{63.,14.,GoldLeaf},
            {61.,16.,Rim},{58.,17.,Shade(Rim,.23)},{50.,17.,Rim},{48.,16.,Brass},
            {46.7,14.,GoldLeaf},{46.,9.,Rust},{44.,6.,Tar},{43.,1.4,Tar}},64,.42,Out);
        const V Pin=Hub+Out.GetAxisZ()*11.;
        for(int N=0;N<8;++N)
        {
            const double A=(N+.5)*Pi/4.;
            const V Ray=Out.RotateVector(Compass(A));
            const FQuat Spin=FQuat::FindBetweenNormals(V::UpVector,Ray);
            Spun(Id,Pin,{{4.,11.,Tar},{4.5,15.,Brass},{3.6,18.,GoldLeaf},
                {2.35,21.,Rim},{2.7,36.,Rim},{3.9,39.,Copper},{4.6,41.,GoldLeaf},{4.2,44.,Brass},{3.5,49.,Tar}},12,.35,Spin);
            Spun(Id,Pin,{{5.,61.,Tar},{6.1,65.,Brass},{5.95,67.3,GoldLeaf},
                {4.,69.,Tar},{3.9,72.,Rim},{5.5,79.,Rim},{5.1,82.,Shade(Rim,.12)},
                {3.6,84.,GoldLeaf},{0.,84.7,Brass}},14,.35,Spin);
            Spun(Id,Pin+Ray*54.,{{4.4,5.,Rust},{4.5,6.9,Brass},{3.25,8.1,GoldLeaf},{0.,9.,Brass}},12,.2,Out);
        }
        Spun(Id,Hub,{{14.,6.,Tar},{17.1,10.,Rim},{17.,15.,Rim},{15.1,18.,Brass},
            {13.2,18.8,GoldLeaf},{12.3,19.,KeelBlue},{10.,21.,Verdigris},{8.,23.,SeaGlass},
            {3.,24.5,TidePale},{0.,24.8,Bone}},28,.3,Out);

        // The two rails curl like waves on either side of the light.
        for(double S:{-1.,1.})
        {
            const V Rail[]={V(-1,S*77.,92),V(5,S*106.,120),V(4,S*160.,135),
                V(5,S*225.,106),V(5,S*262.,104),V(6,S*276.,115),V(8,S*273.,130),
                V(9,S*260.,131),V(10,S*257.,122)};
            auto Scroll=[&](double T){return Face.At(Curve(Rail,T));};
            Limb(Id,Scroll,Face.Turn.GetAxisX(),Evenly(32),12,ShutTip,.1,[&](double U,double W)
            {
                const double Breadth=11.-7.*U+2.*sin(5.*Pi*U);
                return FReach{Breadth*(1.-.29*FMath::Square(sin(2.*Pi*W))),
                    W>.19 && W<.31?GoldLeaf:Blend(KeelBlue,TidePale,.7*W+.18)};
            });
            for(int N=0;N<4;++N)
            {
                const V Root=Scroll(.125+.0625*N);
                Fang(Id,Root,Root+Face.Turn.RotateVector(V(-4,S*(22.-4.*N),46.-5.*N)),
                    Face.Turn.RotateVector(V(3,S*7.,-1)),8.-.95*N,Verdigris,Bone,9,6);
            }
        }
        Moon(Id,Face,V(0,0,247),26,Bone);
    }
    // A pair of deadlights and a line of cork floats under each section
    // of eaves. The sockets stand clear of the rolled lips of the planks.
    void FerryLights(int Id,const FHull& H,double T0,double S)
    {
        if(!Ornate)return;
        const bool Fore=T0>.25;
        for(int N=0;N<2;++N)
        {
            const double T=T0+(N?.36:.135),Level=.302,R=(N==0)==Fore?28.:24.;
            const V Hub=H.On(T,Level,S,7.1);
            const FQuat Q=FRotationMatrix::MakeFromZX(H.Lit(T,Level,S),H.Q.GetAxisX()).ToQuat();
            Spun(Id,Hub,{{1.47*R,-8.,KeelBlue},{1.46*R,1.2,Tar},{1.4*R,4.4,Verdigris},
                {1.3*R,5.8,Copper},{1.09*R,5.8,Brass},{1.06*R,7.,GoldLeaf},{.94*R,8.,Brass},
                {.90*R,6.,Tar},{.89*R,3.,Tar}},36,.4,Q);
            Spun(Id,Hub,{{.93*R,3.,Copper},{.75*R,6.8,AmberGlow},{.48*R,8.8,AmberHeart},
                {.21*R,10.1,LampRim},{0.,10.5,LampHeart}},32,-1.,Q);
            for(int K=0;K<8;++K)
            {
                const V At=Hub+Q.RotateVector(Compass(K*Pi/4.))*(1.22*R);
                Spun(Id,At,{{2.45,5.3,Rust},{2.2,7.1,Brass},{0.,7.7,GoldLeaf}},8,.42,Q);
            }
            for(double Z:{-1.,1.})
                Cord(Id,[&](double U)
                {
                    return Hub+Q.RotateVector(V((2.*U-1.)*R*.913,Z*.31*R,6.2+5.1*sin(Pi*U)));
                },8,1.4,KeelBlue,7);
        }
        for(int N=0;N<3;++N)
        {
            const double T=T0+.009+(N+.5)*.482/3.,Hang=22.+7.*sin(27.*T+S);
            auto Line=[&](double U)
            {
                const double Sag=U*(1.-U)*4.;
                return H.On(T+(U-.5)*.482/3.,.089,S,12.+5.*Sag)-Up(Hang*Sag);
            };
            Cord(Id,Line,14,2.6,Shade(Rope,-.21),8);
            for(int K=0;K<2;++K)
            {
                const V At=Line(.4+.2*K);
                const FQuat Lie0=FQuat::FindBetweenNormals(V::UpVector,(Line(.42+.2*K)-Line(.38+.2*K)).GetSafeNormal());
                const Paint& Cork=K?Sailcloth:(N==1)==Fore?Madder:Verdigris;
                Spun(Id,At,{{2.,-9.,Tar},{6.,-8.,Copper},{8.,-5.,Cork},{8.6,1.,Cork},{7.7,5.,Cork},
                    {5.,8.,Bone},{2.,9.,Tar}},12,.3,Lie0);
            }
            for(int K=0;K<(N==2?2:1);++K)
            {
                const V At=Line(double(K));
                Spun(Id,At,{{6.1,-14.,Tar},{6.,1.,Oiled},{8.,3.,Brass},{6.8,6.,GoldLeaf},{0.,7.,Copper}},14,.4,
                    FQuat::FindBetweenNormals(V::UpVector,H.Lit(T,.089,S)));
            }
        }
    }

    // A blown-glass float in a knotted sling, hung from the keel high
    // above the cutting room. Its colour comes from the glass itself.
    void LoftFloat(int Id,V Top)
    {
        if(!Ornate)return;
        const V At=Top-Up(185.);
        auto Globe=[&](double W,double T,double R)
        {
            const double A=2.*Pi*W,B=Pi*(T-.5);
            return At+Compass(A)*(R*cos(B))+Up(1.1*R*sin(B));
        };
        Weave(Id,20,36,ShutFoot|ShutTip,-.1,[&](int J,int K)
        {
            const double W=K/36.,T=J/20.;
            const double Light=Bump(T-.51,.31)*(.75+.19*cos(W*6.*Pi+2.*T));
            return FKnot{Globe(W,T,37.),Blend(KeelBlue,TideHeart,Light)};
        });
        for(int D:{-1,1})for(int N=0;N<6;++N)
            Cord(Id,[&](double U)
            {
                return Globe((N+D*U*1.5)/6.,.14+.72*U,37.6);
            },18,1.25,D>0?Rope:Oiled,6);
        for(double D:{-1.,1.})
        {
            const FQuat Axis=D>0.?FQuat::Identity:FQuat(V::ForwardVector,Pi);
            Spun(Id,At,{{18.,34.,KeelBlue},{20.,37.,Copper},{19.5,39.,Brass},{13.,41.,GoldLeaf},
                {12.,44.,Verdigris},{8.3,47.,KeelBlue},{8.,49.,Brass},{4.,50.,GoldLeaf},{0.,50.8,Copper}},24,.42,Axis);
        }
        Spun(Id,At,{{0.,-69.,GoldLeaf},{4.,-64.,Brass},{6.,-59.,Tide},{5.,-57.,SeaGlass},{2.4,-54.,Tar},{2.6,-48.,Brass}},16,.3);
        const V Hook=At+Up(59.);
        Kit.Art(Id).Hoop(Kit.At(Hook),10.,2.5,Brass,24,8,Kit.Turn(Outward()));
        for(double D:{-1.,1.})
        {
            const V Eye=Top+V(D*61.,0,0);
            Spun(Id,Eye,{{0.,-22.,Copper},{6.,-19.,Brass},{7.,-10.,KeelBlue},{10.,-6.,Oiled},{10.,4.,Tar}},14,.4);
            Cord(Id,[&](double T){return FMath::Lerp(Hook+Up(10.),Eye-Up(18.),T)-Up(17.*T*(1.-T));},10,2.3,Rope,8);
        }
    }

    void Boathouse()
    {
        constexpr double Plate0=700.;
        for(int K:{0,1}){LoftNorth[K]=Kit.Panel(Part::Timber,190);LoftSouth[K]=Kit.Panel(Part::Timber,190);LoftEnd[K]=Kit.Panel(Part::Timber,190);}
        AcrossY(LoftNorth[0],1,-880,-560,-230,RingZ,Plate0,28,{-480,-310,456,566},false,12);
        AcrossY(LoftNorth[1],1,-880,-230,300,RingZ,Plate0,28,{-230,-30,RingZ,600},false,15);
        // A loading hatch faces the marsh. Fall or jump, it is one storey down.
        AcrossY(LoftSouth[0],-1,-1480,-560,-60,RingZ,Plate0,28,{-400,-220,456,566},false,10);
        AcrossY(LoftSouth[1],-1,-1480,-60,300,RingZ,Plate0,28,{-60,110,RingZ,590},false,7);
        AcrossX(LoftEnd[0],-1,-560,-1452,-908,RingZ,Plate0,28,{-1270,-1090,456,566},false,14);
        // The gable overhangs the door onto the quay.
        AcrossX(LoftEnd[1],1,300,-1452,-908,RingZ,Plate0,28,{-1290,-1070,RingZ,600},false,17);
        for(double S:{-1.,1.})Sconce(LoftEnd[1],FBay(V(300,-1180,RingZ),0.),S*160,232,13,false);
        const FBay QuayDoor(V(300,-1180,RingZ),0.);
        BoatyardDoor(LoftEnd[1],QuayDoor,110.,240.);
        BoatyardDoor(LoftNorth[1],FBay(V(-130,-880,RingZ),Quarter),100.,240.);
        BoatyardDoor(LoftSouth[1],FBay(V(25,-1480,RingZ),-Quarter),85.,230.);
        BoatyardDoor(DockSouth[1],FBay(V(50,-1480,0),-Quarter),110.,280.);
        Lifebuoy(LoftEnd[1],QuayDoor.Moved(-191.,144.),36.);
        Kedge(LoftEnd[1],QuayDoor.Moved(191.,144.),1.06);
        Lifebuoy(DockSouth[0],FBay(V(-145,-1480,145),-Quarter),39.);
        Kedge(LoftSouth[1],FBay(V(199,-1480,476),-Quarter),1.27);
        Paddles(LoftEnd[0],FBay(V(-532,-1354,397),0.),237.);
        Lifebuoy(LoftEnd[0],FBay(V(-532,-1000,512),0.),46.);
        DryingNet(LoftSouth[1],FBay(V(196,-1452,587),Quarter),130.,125.,8);
        FHull H(V(-130,-1180,610),0.,-520,470,330,330);
        H.Sag=24;
        for(int K:{0,1})
        {
            Kit.RestOn(LoftNorth[K],LoftDeck[K]);
            Kit.RestOn(LoftNorth[K],DockNorth[K]);
            Kit.RestOn(LoftSouth[K],LoftDeck[K]);
            Kit.RestOn(LoftSouth[K],DockSouth[K]);
            Kit.RestOn(LoftEnd[K],LoftDeck[K]);
            Kit.RestOn(LoftEnd[K],DockEnd[K]);
        }
        for(int K:{0,1})for(int J:{0,1})
        {
            const double S=Way(K),T0=J*.5;
            const int Id=DockHull[K][J]=Kit.Panel(Part::Roof,190);
            Kit.RestOn(Id,K?LoftNorth[J]:LoftSouth[J]);
            Kit.RestOn(Id,LoftEnd[J]);
            Plate(Id,H,T0,T0+.5,0,.45,S,-1,6);
            Plate(Id,H,T0,T0+.5,.45,.97,S,-1,6);
            Strakes(Id,H,T0,T0+.5,S,170,5.5,K*5+J*3+1,true);
            Gunwale(Id,H,T0,T0+.5,S,3,9);
            for(double T:{.06,.27,.46})Frame(Id,H,T0+T,S,5.5,8);
            // The two halves of a tie beam part with their own roof panels.
            const double X=H.Fair(T0+.27,.0,S).X;
            const V Heel(X,-1180.+284.*S,649.),Crown(X,-1180.,760.);
            const V Arc[]={Heel,V(X,-1180.+240.*S,702.),V(X,-1180.+161.*S,743.),
                V(X,-1180.+76.*S,757.),Crown};
            Baulk(Id,[&](double U){return Curve(Arc,U);},16,V::UpVector,8.,10.,Oiled,.75);
            for(int N=0;N<3;++N)
            {
                const double U=.29+.25*N;
                Baulk(Id,[&](double T){return Curve(Arc,U+.033*T);},2,V::UpVector,
                    9.4-1.9*U,11.6-2.2*U,N==1?Verdigris:Brass);
                const V Joint=Curve(Arc,U+.016);
                const double Level=N==0?.51:N==1?.67:.84;
                const V Above=H.On(T0+.27,Level,S,-9.);
                Baulk(Id,[&](double T){return FMath::Lerp(Joint,Above,T);},2,V::ForwardVector,4.4,5.6,KeelBlue);
            }
            const double Start=J==K?T0+.07:T0+.26;
            Patch(Id,H,Start,Start+.14,.54,.71,S,8,J==K?Verdigris:Rust,90+J+K*2);
            FerryLights(Id,H,T0,S);
        }
        for(int J:{0,1})
        {
            const int Gable=Kit.Panel(Part::Timber,190);
            for(int K:{0,1})Kit.RestOn(Gable,DockHull[K][J]);
            Kit.RestOn(Gable,LoftEnd[J]);
            Transom(Gable,H,J,J?1:-1,4+J*5);
            const FBay Face(V(J?348:-658,-1180,610),J?0.:Pi);
            Helm(Gable,Face,J!=0);
            if(J)for(double S:{-1.,1.})Sconce(Gable,Face,S*150,78,15,false);
        }
        const int Crest=Kit.Panel(Part::Timber);
        for(int K:{0,1})for(int J:{0,1})Kit.RestOn(Crest,DockHull[K][J]);
        Brace(Crest,H.Raw(0,1,0),H.Raw(.5,1,0),10,14);
        Brace(Crest,H.Raw(.5,1,0),H.Raw(1,1,0),10,14);
        Ridge(Crest,H,10,11);
        LoftFloat(Crest,H.Fair(.46,1.,0.));
        Lamp(Crest,Crook(Crest,H.Raw(1,1,0)-V(10,0,0),V(1,0,0),46,11,false),6,18,false,EHold::Far);
        Crook(Crest,H.Raw(0,1,0)+V(10,0,0),V(-1,0,0),32,9,false);
        // A copper eel turns above the ridge.
        const V Vane=H.Raw(.36,1,0);
        Spun(Crest,Vane,{{12.,8.,Tar},{14.,20.,KeelBlue},{13.,25.,Tide},{8.,28.,GoldLeaf},
            {5.,34.,Copper},{3.,42.,KeelBlue},{3.,77.,KeelBlue},{7.,81.,Brass},{8.,87.,GoldLeaf},
            {4.,93.,Copper},{3.,97.,Tar},{3.,121.,Tar}},20,.42);
        const V Along=Compass(.58),Cross=Compass(.58+Quarter);
        auto Spine=[&](double T)
        {
            return Vane+Along*(198.*T-99.)+Cross*(3.*sin(2.*Pi*T))+Up(116.+14.*sin(2.5*Pi*T-1.12));
        };
        auto High=[](double T){return (5.+14.*Soft(.06,.72,T))*(1.-Soft(.812,1.02,T));};
        Weave(Crest,42,20,ShutFoot|ShutTip,-.25,[&](int J,int K)
        {
            const double T=J/42.,A=K*Pi/10.,Rise=sin(A),H=High(T);
            const double Gleam=.06*sin(29.*T+Rise)+.12*cos(17.*T+2.*Rise);
            const Paint Hue=Rise<-.35?Blend(Copper,GoldLeaf,-Rise):Blend(Verdigris,KeelBlue,Rise*.86);
            return FKnot{Spine(T)+Cross*(.375*H*cos(A))+Up(H*Rise),Shade(Hue,Gleam)};
        });
        // A folded copper sail on the back, with bright edges where it has worn thin.
        Weave(Crest,30,8,ShutFoot|ShutTip,.2,[&](int J,int K)
        {
            const double T=.12+.66*J/30.,A=K*Quarter*.5,Reach=sin(J*Pi/30.);
            const double Tall=Reach*(10.8+3.4*cos(J*Pi/2.5));
            return FKnot{Spine(T)+Up(.74*High(T)+Tall*(1.+sin(A)))+Cross*(2.*Reach*cos(A)),
                sin(A)>.65?GoldLeaf:J%5?Copper:Brass};
        });
        for(double S:{-1.,1.})
        {
            const V Eye=Spine(.856)+Cross*(S*5.)+Up(4.8);
            Spun(Crest,Eye,{{4.5,-2.,Tar},{5.1,1.,Brass},{4.9,2.,GoldLeaf},{3.2,2.5,KeelBlue},
                {1.8,3.,LampIron},{0.,3.4,TideHeart}},16,.3,FQuat::FindBetweenNormals(V::UpVector,Cross*S));
            Fang(Crest,Spine(.048),Spine(0)-Along*(S>0.?40.:32.)+Up(S*27.),
                Up(S*9.)+Along*4.,7.,Copper,GoldLeaf,12,10);
            Fang(Crest,Spine(.74)+Cross*(5.*S),Spine(.58)+Cross*(26.*S)-Up(8.),
                Up(5.)+Cross*(S*6.),5.4,KeelBlue,TidePale,10,8);
            const V Gill=Spine(.79);
            Cord(Crest,[&](double U)
            {
                const double A=(U-.5)*2.;
                return Gill+Cross*(6.9*S*cos(A))+Up(18.*sin(A))-Along*(4.*cos(2.*A));
            },10,1.4,GoldLeaf,7);
        }
    }

    // ---- Quay, mast and derrick -----------------------------------------
    // A patched sail between four corners. Belly is how far the wind fills it. Every patch is
    // a pillow of its own that the seams draw in, and there is a skin for either side. A rope
    // is sewn round the whole of it.
    void Sail(int Id,V P00,V P10,V P11,V P01,V Belly,int Lanes,int Rows)
    {
        if(!Ornate)return;
        auto On=[&](double U,double W)
        {
            return FMath::Lerp(FMath::Lerp(P00,P10,U),FMath::Lerp(P01,P11,U),W)+Belly*(sin(Pi*U)*sin(Pi*(.1+.8*W)));
        };
        const V Lee=Belly.GetSafeNormal();
        for(int I=0;I<Lanes;++I)
        for(int J=0;J<Rows;++J)
        for(double Side:{-1.,1.})
        {
            const Paint& Tone=(I*2+J*3)%7==2?RedCanvas:(I+J*2)%5==3?Dyed:Sailcloth;
            const double Fade=.12*(Chance(I*17+J*5+900)-.5);
            Weave(Id,2,2,Unrolled,-.2,[&](int R,int K)
            {
                const double X=.5*(Side>0.?K:2-K),Y=.5*R,Full=R==1 && K==1?1.:0.;
                return FKnot{On((I+X)/Lanes,(J+Y)/Rows)+Lee*(3.*Full+.5*Side),Shade(Tone,Fade+(Full>0.?.05:-.07))};
            });
        }
        Cord(Id,[&](double U){return On(U,0.);},12,2.2,Rope);
        Cord(Id,[&](double U){return On(U,1.);},12,2.2,Rope);
        Cord(Id,[&](double W){return On(0.,W);},10,2.2,Rope);
        Cord(Id,[&](double W){return On(1.,W);},10,2.2,Rope);
    }
    void Waterfront()
    {
        // The topmast stands on the mast that runs down through the quay.
        const V Step(800,-1000,0);
        const int Topmast=Kit.Panel(Part::Timber,150);
        Kit.RestOn(Topmast,Mast);
        Kit.Block(Topmast,Step+Up(1043),V(38,38,33));
        Kit.Block(Topmast,Step+Up(1405),V(11,11,335));
        const V Low(812,-1340,1290),Peak(812,-630,1560);
        Brace(Topmast,Low,Peak,8,8);
        Turned(Topmast,Step,1008,1076,33,45,Timber(2),20);
        Turned(Topmast,Step,1008,1008,0,33,Soffit,20);
        Turned(Topmast,Step,1074,1074,45,0,Hulk,20);
        for(double Z:{1022.,1064.})
        {
            const double R=Z>1040.?43.2:35.4;
            Spun(Topmast,Step+Up(Z),{{R-1.4,-3.8,Shade(Rope,-.34)},{R+3.2,-.6,Rope},{R+.6,3.4,Shade(Rope,-.3)}},20,-1.);
        }
        Turned(Topmast,Step,1010,1740,12.5,7.5,Drift,12);
        Ball(Topmast,Step+Up(1746),V(11,11,14),Brass,12);
        // The yard is thickest where it is slung and tapers to both of its ends.
        Limb(Topmast,[&](double U){return FMath::Lerp(Low,Peak,U);},V::UpVector,{0.,.012,.2,.4,.6,.8,.988,1.},9,ShutFoot|ShutTip,.4,[&](double U,double W)
        {
            return FReach{8.6-4.2*FMath::Square(2.*U-1.),Shade(Tar,.14*sin(2.*Pi*W))};
        });
        // A sawn chock holds it off the mast. Without one square thing on it, a panel with a
        // flag would be taken for a palm and lose the grain of its timber.
        Trim(Topmast,V(796,-1010,1410),V(815,-990,1427),Bleach);
        const V Clew(842,-1296,1092),Tack(858,-742,1096);
        Sail(Topmast,Clew,Tack,Peak-V(-6,26,14),Low+V(6,26,-8),V(74,0,-10),6,5);
        // Stays to both ends of the yard, and a sheet from either lower corner to the top.
        for(double S:{-1.,1.})
        {
            const V Top0=Step+Up(1700),Foot0=Step+V(22,S*34,1066);
            Cord(Topmast,[&](double U){return FMath::Lerp(Top0,S<0.?Low:Peak,U)-Up(26.*U*(1.-U));},7,1.8,Rope);
            Cord(Topmast,[&](double U){return FMath::Lerp(Foot0,S<0.?Clew:Tack,U)-Up(44.*U*(1.-U));},7,1.5,Rope);
        }
        Pennant(Topmast,Step+Up(1716),260,20,Madder);
        for(double S:{-1.,1.})Moon(Topmast,FBay(V(800+S*10,-1000,0),S>0.?0.:Pi),V(0,0,1622),30,Bone);

        const int Derrick=Kit.Panel(Part::Timber,150);
        Kit.RestOn(Derrick,Mast);
        const V Heel(812,-1018,506),Head(1120,-1540,850);
        Brace(Derrick,Heel,Head,9,9);
        Pole(Derrick,Heel,Head,10,Drift,12);
        Pole(Derrick,Head-V(6,-8,0),V(806,-1010,972),2.2,Rope,4);
        const FQuat Boom=FQuat::FindBetweenNormals(V::UpVector,(Head-Heel).GetSafeNormal());
        for(double T:{.3,.62,.93})
            Spun(Derrick,FMath::Lerp(Heel,Head,T),{{9.4,-6.4,Shade(Rope,-.36)},{13.6,-3.2,Rope},{10.9,0.,Shade(Rope,-.36)},{13.6,3.2,Rope},{9.4,6.4,Shade(Rope,-.36)}},12,-1.,Boom);
        // Cargo left in its sling, high enough to run under.
        Crate(Derrick,V(1120,-1540,234),V(46,40,42),.3,2);
        const V Sling(1120,-1540,430);
        Pole(Derrick,Head,Sling,2.2,Rope,4);
        for(double S:{-1.,1.})for(double T:{-1.,1.})
            Pole(Derrick,Sling,V(1120+cos(.3)*S*45-sin(.3)*T*39,-1540+sin(.3)*S*45+cos(.3)*T*39,317),1.6,Rope,3);

        // The old winch: an oak drum between cheeks, a brass wheel and two cranks.
        Winch=Kit.Panel(Part::Prop,140);
        Kit.Block(Winch,V(430,-1000,RingZ+52),V(90,54,52));
        Kit.RestOn(Winch,Quay[0]);
        const FBay Drum(V(430,-1000,RingZ+62),0.);
        for(double S:{-1.,1.})
        {
            Dress(Winch,Drum,V(S*62,-50,-62),V(S*74,50,-34),Hulk);
            Dress(Winch,Drum,V(S*63,-24,-36),V(S*73,24,42),Timber(3));
            Dress(Winch,Drum,V(S*61,-30,38),V(S*75,30,46),Bleach);
            const double Turn=S*.8;
            const V Crank=Drum.At(V(S*92,34*cos(Turn),34*sin(Turn)));
            Pole(Winch,Drum.At(V(S*70,0,0)),Drum.At(V(S*92,0,0)),4,Brass);
            Pole(Winch,Drum.At(V(S*92,0,0)),Crank,3.6,Brass);
            Pole(Winch,Crank,Crank+V(S*20,0,0),4,Bleach);
        }
        Disc(Winch,Drum,V(-63,0,0),0,126,25,25,Timber(1),18);
        // Five turns of hawser lie side by side on the drum.
        TArray<FHoop> Hawsers;
        for(int J=0;J<=10;++J)Hawsers.Add(FHoop{J%2?34.5:J%10?27.4:24.6,7.5*J,Shade(Rope,J%2?.08:-.38)});
        Spun(Winch,Drum.At(V(-51.5,0,0)),Hawsers,18,-1.,Drum.Turn*Outward());
        Loop(Winch,Drum.At(V(48,0,0)),41,5,Brass,24,Drum.Turn*Outward());
        for(int K=0;K<4;++K)
        {
            const double A=K*Pi/4.;
            Pole(Winch,Drum.At(V(48,-40*cos(A),-40*sin(A))),Drum.At(V(48,40*cos(A),40*sin(A))),2.6,Brass,4);
        }
        const int Hawser=Kit.Tether(Winch,Mast);
        for(double Y:{-1010.,-992.})Pole(Hawser,V(430,Y,RingZ+88),V(790,Y,958),2.4,Rope,4);
    }

    // ---- Court, approach and undercroft ---------------------------------
    // One piece of cover or furniture with one collider.
    int Thing(V Heart,V Half,int Deck=INDEX_NONE,int Strength=0)
    {
        const int Id=Kit.Panel(Part::Prop,Strength);
        Kit.Block(Id,Heart,Half);
        if(Deck!=INDEX_NONE)Kit.RestOn(Id,Deck);
        return Id;
    }
    void Casks(V Foot,int Deck,int Seed)
    {
        // Two standing, one on top. The ground group is bedded a little.
        const double Bed=Deck==INDEX_NONE?6.:0.;
        const int Id=Thing(Foot+Up(38-Bed*.5),V(56,32,38+Bed*.5),Deck);
        Cask(Id,Foot-V(27,0,0),29,74,Seed,Bed,false);
        Cask(Id,Foot+V(29,3,0),28,70,Seed+3,Bed,true);
        Coil(Id,Foot+V(29,3,70),20);
        if(Seed%2)Flame(Id,Foot+V(-27,0,90),10,false,EHold::Stood);
    }
    // A floating leaf with a notch, turned up at its rim, and a flower that lies open on the
    // water with two rounds of petals. Neither is wider than a hand's reach.
    void LilyPad(int Id,V At,double R,double Turn)
    {
        const Paint Leaf0=Blend(Weed,Tide,.4);
        Weave(Id,2,11,Unrolled|ShutTip,-.2,[&](int J,int K)
        {
            if(J==2)return FKnot{At,Shade(Leaf0,-.2)};
            const double A=Turn+2.*Pi*(.04+.92*K/11.);
            return FKnot{At+Compass(A)*(R*(J?.8:K%2?.97:1.03))+Up(J?.4:K%2?1.9:2.8),J?Shade(Leaf0,K%2?-.1:.08):Shade(Leaf0,K%2?.12:.3)};
        });
    }
    void Lily(int Id,V At,double R)
    {
        if(!Ornate)return;
        for(int K=0;K<12;++K)
        {
            const bool Inner=K>6;
            const double A=Inner?2.*Pi*(K-6.6)/5.:2.*Pi*K/7.,Long=Inner?.66*R:R,High=Inner?.62*R:.3*R;
            const V Way0=Compass(A),Flank(-Way0.Y,Way0.X,0.);
            const V Spine[]={At+Way0*(.1*R)+Up(.08*R),At+Way0*(.62*Long)+Up(.42*High),At+Way0*Long+Up(High)};
            Weave(Id,2,4,ShutTip,-.2,[&](int J,int N)
            {
                const double Half=J==2?0.:J?.25*R:.09*R;
                return FKnot{Spine[J]+Flank*(N%2?0.:(1-N)*Half)+(Up(.05*R)-Way0*(.03*R))*(J<2 && N%2?2-N:0),Blend(Shade(Madder,.12),Bone,J?1.:.25)};
            });
        }
        Spun(Id,At+Up(.12*R),{{.15*R,0.,AmberGlow},{.12*R,.16*R,AmberHeart},{0.,.24*R,AmberHeart}},7,-1.);
    }
    void Court()
    {
        // The tide well. The marsh still rises in it, whatever the weather.
        const V Pool(330,-330,0);
        const int Well=Kit.Panel(Part::Masonry);
        for(double A:{0.,Pi*.25})Kit.Block(Well,Pool+Up(17),V(84,84,45),FQuat(V::UpVector,A));
        Turned(Well,Pool,-8,52,101,97,Mortar,24);
        Turned(Well,Pool,61,61,104,82,Bleach,28);
        Turned(Well,Pool,51,61,104,104,Drift,28);
        // The light comes from deep down, so it is brightest in the middle, and faint rings
        // run out from there.
        Spun(Well,Pool,{{83.5,59.4,Shade(TideGlow,-.5)},{70.,60.2,Shade(TideGlow,-.1)},{56.,59.7,TideGlow},{40.,60.3,Blend(TideGlow,TideHeart,.35)},{24.,59.8,Blend(TideGlow,TideHeart,.6)},{0.,60.3,TideHeart}},28,-1.);
        if(Ornate)
        {
            for(int K=0;K<12;++K)
            {
                const FBay Edge(Pool+Compass(K*Pi/6.)*97,K*Pi/6.);
                Dress(Well,Edge,V(-3,-23,-6),V(5,23,20),Wet);
                Dress(Well,Edge.Moved(K%2?9:-9,0),V(-4,-21,22),V(3.5,21,49),Rubble(K+2));
                if(K%3==0)Moss(Well,Edge,-21,17,61.2,6.8,13.,400+K);
            }
            LilyPad(Well,Pool+V(38,44,60.8),19.,.4);
            LilyPad(Well,Pool+V(58,14,61.1),14.,2.7);
            LilyPad(Well,Pool+V(9,64,61.),12.,4.4);
            Lily(Well,Pool+V(29,12,60.6),13.);
        }
        // A crook on a post leans out and holds a lantern over the water.
        const V Stand=Pool+V(-92,0,54);
        Kit.Block(Well,Stand+Up(46),V(9,9,46));
        Spar(Well,Stand-Up(6),Stand+Up(94),8.5,9.5,Hulk);
        Lamp(Well,Crook(Well,Stand+Up(88),V(1,0,0),46,9,true),4,15,false);

        const int Cargo=Kit.Panel(Part::Prop,120);
        Crate(Cargo,V(525,340,-8),V(45,45,48),.08,1);
        Crate(Cargo,V(612,384,-8),V(34,34,32),.4,4);
        Crate(Cargo,V(528,342,88),V(31,31,25),-.2,6);
        const int Stores=Kit.Panel(Part::Prop,120);
        Crate(Stores,V(556,-512,-8),V(42,48,46),-.1,3);
        Crate(Stores,V(548,-420,-8),V(36,32,31),.25,8);

        // Somebody's boat, drawn up and turned over against the rain.
        const int Boat=Kit.Panel(Part::Timber,130);
        Kit.Block(Boat,V(-250,-330,33),V(142,58,41),FQuat(V::UpVector,.5));
        FHull B(V(-250,-330,-4),.5,-172,172,76,86);
        B.Stern=.34;B.Bow=.66;B.Full=2.;B.Rake=16;B.Sweep=.06;
        for(double S:{-1.,1.})
        {
            Strakes(Boat,B,0,1,S,95,2.6,S>0.?3:8);
            Patch(Boat,B,.52,.66,.3,.6,S,4.4,S>0.?Rust:Sailcloth,S>0.?100:101);
        }
        Ridge(Boat,B,6,4.6);
        for(double T:{0.,1.})Stem(Boat,B,T,4);

        const int Rack=Thing(V(330,522,55),V(94,8,63));
        for(double S:{-1.,1.})Pole(Rack,V(330+S*88,522,-6),V(330+S*88,522,122),6,Hulk);
        for(double Z:{30.,112.})Pole(Rack,V(236,522,Z),V(424,522,Z),3.6,Drift);
        for(int K=0;K<5;++K)
        {
            Fish(Rack,V(262+K*34,522,112),46+(K%3)*7,K%2?Verdigris:Bleach);
            Pole(Rack,V(248+K*40,524,30),V(268+K*28,524,110),1.1,Rope,3);
        }

        for(int K:{0,1})
        {
            const double S=Way(K);
            for(int J:{0,1})
            {
                // Sharpened stakes on both sides of the approach, never across it.
                const FBay F(V(J?2040:1760,S*(J?760:470),0),S*(J?.32:.2));
                const int Stakes=Kit.Panel(Part::Timber,150);
                Hew(Stakes,F,V(-11,-112,-24),V(11,112,102),Tar);
                if(!Ornate)continue;
                for(int N=0;N<8;++N)
                {
                    const V Foot=F.At(V((N%2?3:-3),-98+N*28,0));
                    const double Tall=112+(N*5%4)*9;
                    Turned(Stakes,Foot,-8,Tall,15,13,Timber(N+K+J),9);
                    Turned(Stakes,Foot,Tall,Tall+34,13,.4,Bleach,9);
                }
                for(double Z:{34.,82.})Dress(Stakes,F,V(-17,-114,Z),V(-11,114,Z+13),Drift);
                for(double Z:{34.,82.})Dress(Stakes,F,V(11,-114,Z),V(17,114,Z+13),Drift);
            }
            const V Foot(1500,S*252,-30);
            const int Post0=Post(Foot,246,10,3+K);
            Bracket(Post0,V(1500,S*252,231),V(0,-S,0),50.,Drift,false);
            Lamp(Post0,V(1500,S*202,239),3,14,false);
            Guardian(Post0,FBay(Foot+Up(30),0.),V(9,0,150),.36,K?Bleach:Verdigris,true);
        }

        // Low cover under the decks, clear of every marked route.
        const int Mole=Kit.Panel(Part::Masonry);
        Pier(Mole,V(560,1388,-30),V(820,1420,104),6);
        const int Kerb=Kit.Panel(Part::Masonry);
        Pier(Kerb,V(690,-1290,-30),V(722,-1090,98),9);
        Casks(V(410,800,0),INDEX_NONE,3);
        Casks(V(-812,-560,0),INDEX_NONE,6);
        Casks(V(1010,560,0),INDEX_NONE,9);
        Casks(V(-1905,-420,0),INDEX_NONE,4);
    }

    // ---- Rooms ----------------------------------------------------------
    // Blades up on the wall racks. Each blade has its own rake and paint,
    // with a bright central spine and a thin, scooped edge.
    void Paddles(int Id,const FBay& F,double Long)
    {
        if(!Ornate)return;
        for(double Z:{.22*Long,.58*Long})
            Baulk(Id,[&](double U){return F.At(V(4.,(2.*U-1.)*58.,Z));},1,V::UpVector,4.9,5.8,Oiled);
        for(int K=-1;K<=1;++K)
        {
            const double Tall=Long-(K<0?19.:K?11.:0.);
            const V Foot=F.At(V(11.3,32.*K,0));
            const FQuat Turn=F.Turn*FQuat(V::ForwardVector,-K*.064);
            const Paint& Stain=K<0?Madder:K?Tide:KeelBlue;
            Spun(Id,Foot,{{0.,0.,Copper},{5.8,1.1,Oiled},{6.,4.,Bleach},{4.8,7.5,Drift},{3.,9.8,Hulk},
                {2.6,20.,Oiled},{2.9,21.6,Brass},{2.9,24.,GoldLeaf},{2.7,26.,Drift},
                {2.8,Tall*.57,Bleach},{3.1,Tall*.585,Stain},{3.,Tall*.61,Stain}},14,.4,Turn);
            Weave(Id,18,20,ShutTip,.22,[&](int J,int N)
            {
                const double T=J/18.,A=N*Pi/10.,Back=cos(A),Rim=sin(A);
                const double Width=2.62+10.7*Soft(.02,.68,T)-3.6*Soft(.87,1.,T);
                const double Thick=2.52-.75*T+.88*Soft(.58,.97,Back);
                const double Vee=J>6 && J<14?2.8*(1.-FMath::Abs(Rim)):0.;
                const V P(Thick*Back-1.6*T*Rim*Rim,Width*Rim,Tall*(.603+.397*T)+Vee);
                const Paint& Dye=J<=3?Drift:J==8 || J==9?Bone:J==12?GoldLeaf:J>=16?Copper:Stain;
                return FKnot{Foot+Turn.RotateVector(P),Shade(Dye,.12*Back+.11*Rim)};
            });
            for(double Z:{.22*Long,.58*Long})
            {
                const V At=Foot+Turn.GetAxisZ()*Z;
                Cord(Id,[&](double U)
                {
                    const double A=(U-.5)*4.85;
                    return At+F.Turn.RotateVector(V(5.1*cos(A),6.3*sin(A),.8*sin(A)));
                },9,1.44,Brass,7);
            }
        }
    }
    // The nets are hung to dry. Both families of knots follow the same sag
    // as the weighted footrope, drawing together in the bottom corners.
    void DryingNet(int Id,const FBay& F,double Span,double Tall,int Width)
    {
        if(!Ornate)return;
        auto Drape=[&](double U,double T)
        {
            const double Sink=sin(Pi*U),Fold=sin(17.*U+4.*T);
            const double Y=Span*(U-.5)*(1.-.31*T*T)+6.*T*Fold;
            return F.At(V(9.+Sink*(6.+5.*Fold)+T*4.,Y,
                -Tall*(.14*Sink+T*(.68+.18*Sink))+.025*Tall*T*sin(19.*U)));
        };
        constexpr int Height=6;
        for(int D:{-1,1})for(int J=1-Height;J<Width;++J)
        {
            const double Start=FMath::Max(0.,-double(J)/Height),End=FMath::Min(1.,double(Width-J)/Height);
            Cord(Id,[&](double U)
            {
                const double T=FMath::Lerp(Start,End,U),Column=(J+Height*T)/Width;
                return Drape(D>0?Column:1.-Column,T);
            },FMath::RoundToInt32(2.*Height*(End-Start)),.72,D>0?Rope:Bleach,4);
        }
        for(int K:{0,1})
        {
            Cord(Id,[&](double U){return Drape(U,K);},Width*2,1.81,K?Tar:Rope,7);
            Cord(Id,[&](double U){return Drape(K,U);},12,1.54,Oiled,7);
            Spun(Id,Drape(K,0),{{5.1,-11.,Tar},{4.6,4.,Oiled},{6.,6.,Brass},{0.,8.,GoldLeaf}},14,.4,F.Turn*Outward());
        }
        for(int K=0;K<Width;K+=2)
        {
            const double T=(K+1.)/Width;
            const V Along=(Drape(T+.005,0.)-Drape(T-.005,0.)).GetSafeNormal();
            const Paint& Dye=K%6?Madder:SeaGlass;
            Spun(Id,Drape(T,0),{{1.,-8.,Tar},{5.,-7.,Bone},{6.3,-3.6,Dye},{6.5,2.,Dye},
                {5.,6.,Bone},{1.,7.,Tar}},12,.42,FQuat::FindBetweenNormals(V::UpVector,Along));
            Ball(Id,Drape(T,1.),V(2.8,3.3,4.4),Verdigris,8);
        }
    }
    void GroundRooms()
    {
        // Hall. A long table on the +Y side and a stove on the other.
        const int Table=Thing(V(-1180,330,38),V(112,42,43));
        for(double S:{-1.,1.})
        {
            const double Y=330+S*77;
            Kit.Block(Table,V(-1180,Y,20),V(100,14,25));
            Trim(Table,V(-1280,Y-14,37),V(-1080,Y+14,45),Bleach);
            for(double X:{-1262.,-1098.})
            {
                Trim(Table,V(X-7,Y-11,-3),V(X+7,Y+11,38),Hulk);
                Trim(Table,V(X-9,330+S*31-7,-3),V(X+9,330+S*31+7,73),Hulk);
            }
        }
        for(int K=0;K<4;++K)Trim(Table,V(-1292,288+K*21,73),V(-1068,308+K*21,81),Timber(K+2));
        // A dish with a rolled rim, and supper on it.
        Spun(Table,V(-1172,330,81),{{24.,0.,Shade(Tide,-.3)},{31.,2.4,Tide},{33.6,4.9,TidePale},{31.4,5.2,Bone},{24.,2.6,Shade(Bone,-.12)},{0.,2.2,Bone}},24,.4);
        // Turned from upright to level, and laid on its side.
        const FQuat Lying=FRotationMatrix::MakeFromZX(V::ForwardVector,V::UpVector).ToQuat();
        Herring(Table,V(-1175,330,87.4),Lying,46.,Verdigris);
        for(int K=0;K<4;++K)
        {
            const Paint& Cup=K%2?Brass:Rust;
            Spun(Table,V(-1262+K*56,304+(K%2)*52,81),{{5.6,0.,Shade(Cup,-.2)},{6.6,5.,Cup},{7.3,13.,Cup},{6.3,12.6,Shade(Cup,-.2)},{0.,8.,Shade(Cup,-.6)}},12,.4);
        }
        Flame(Table,V(-1226,342,100),10,false,EHold::Stood);

        const int Stove=Thing(V(-1480,-508,50),V(43,43,56),INDEX_NONE,120);
        const V Hob(-1480,-508,0);
        for(double A:{.25,.75,1.25,1.75})Pole(Stove,Hob+Compass(A*Pi)*34-Up(4),Hob+Compass(A*Pi)*28+Up(26),4.5,Rust,5);
        // A pot belly under a copper collar.
        Spun(Stove,Hob,{{26.,19.,Shade(Rust,-.4)},{31.,24.,Shade(Rust,-.2)},{38.6,36.,Rust},{42.2,51.,Rust},{41.,66.,Rust},{35.6,81.,Shade(Rust,-.1)},{35.,84.,Shade(Rust,-.4)},
            {38.2,85.,Verdigris},{38.2,94.5,Verdigris},{36.4,96.4,Shade(Verdigris,.15)},{0.,96.4,Shade(Hulk,-.3)}},22,.6);
        Dress(Stove,FBay(Hob,Quarter),V(37,-16,40),V(43,16,66),AmberHeart);
        for(int K=0;K<4;++K)Dress(Stove,FBay(Hob,Quarter),V(41,-14+K*8,38),V(46,-11+K*8,68),Hulk);
        Spun(Stove,Hob+V(12,8,96),{{10.6,0.,Shade(Brass,-.3)},{13.2,2.6,Brass},{15.2,16.,Brass},{16.4,17.4,Shade(Brass,.15)},{14.,15.6,Shade(Brass,-.3)},{0.,10.,Shade(Tar,-.4)}},16,.4);
        Pole(Stove,Hob+V(-14,-8,94),Hob+V(-14,-8,292),9,Verdigris,12);
        Pole(Stove,Hob+V(-14,-1,288),Hob+V(-14,-74,288),9,Verdigris,12);
        Casks(V(-1042,540,0),INDEX_NONE,7);

        // Smokehouse. Two tiers of fish above a bed of embers.
        const int Smoke=Thing(V(-386,1334,72),V(50,44,78),INDEX_NONE,100);
        for(double X:{-432.,-340.})for(double Y:{1294.,1374.})Pole(Smoke,V(X,Y,-5),V(X,Y,152),4.6,Hulk);
        for(double Z:{92.,148.})for(double Y:{1294.,1334.,1374.})Pole(Smoke,V(-438,Y,Z),V(-334,Y,Z),3,Drift,5);
        for(int K=0;K<9;++K)Fish(Smoke,V(-420+(K%5)*17,1294+(K%3)*40,K<5?148:92),30+K%2*5,K%3?Rust:Brass);
        Trim(Smoke,V(-428,1298,-4),V(-344,1370,14),Mortar);
        for(int K=0;K<5;++K)Ball(Smoke,V(-412+K*13,1318+(K%2)*30,15),V(12,10,5),K%2?AmberGlow:Rust,8);
        Casks(V(-34,964,0),INDEX_NONE,8);

        // Boathouse. A skiff on trestles, and the bench it was built at.
        const int Skiff=Thing(V(212,-1175,52),V(50,162,57),INDEX_NONE,130);
        FHull B(V(212,-1175,46),Quarter,-166,166,49,62);
        B.Bow=.55;B.Full=2.;B.Rake=14;
        for(double S:{-1.,1.})
        {
            Strakes(Skiff,B,0,1,S,85,2.2,S>0.?5:1,true);
            Gunwale(Skiff,B,0,1,S,8,2.1);
            for(double T:{.08,.32,.54,.7,.82})
            {
                const V Place=B.On(T,.31,S,1.8);
                Spun(Skiff,Place,{{2.2,-.8,Copper},{2.1,.68,Brass},{0.,1.26,GoldLeaf}},10,.55,
                    FQuat::FindBetweenNormals(V::UpVector,B.Lit(T,.31,S)));
            }
            for(double Y:{-1275.,-1075.})
            {
                Baulk(Skiff,[&](double U){return V(212.+S*(42.-28.*U),Y,-5.+55.*U);},1,V::RightVector,4.8,5.1,Hulk);
                Spun(Skiff,V(212.+S*34,Y,10.6),{{2.8,5.1,KeelBlue},{2.8,7.,Brass},{0.,7.8,Copper}},10,.5,
                    FQuat::FindBetweenNormals(V::UpVector,-V::RightVector));
            }
        }
        for(double Y:{-1275.,-1075.})
        {
            Baulk(Skiff,[&](double U){return V(163.+98.*U,Y,42.);},1,V::UpVector,7.1,4.9,Drift);
            Baulk(Skiff,[&](double U){return V(174.+76.*U,Y,10.6);},1,V::UpVector,5.6,3.5,Tar);
        }
        Transom(Skiff,B,-1);
        Ridge(Skiff,B,5,3.8);
        Stem(Skiff,B,1,3.6);
        Moon(Skiff,FBay(V(212,-1343,0),-Quarter),V(0,0,76),14,Bone);
        Paddles(DockEnd[0],FBay(V(-524,-1002,111),0.),183.);
        DryingNet(DockNorth[1],FBay(V(118,-916,268),-Quarter),223.,150.,12);
        Kedge(DockSouth[0],FBay(V(-140,-1444,159),Quarter),1.05);
        const int Bench=Thing(V(-490,-1000,41),V(32,68,47));
        Baulk(Bench,[&](double U){return V(-490.,-1068.+136.*U,84.5);},1,V::UpVector,32.,4.5,Bleach);
        for(double Y:{-1056.,-944.})Trim(Bench,V(-516,Y-8,-4),V(-464,Y+8,80),Hulk);
        Trim(Bench,V(-514,-1050,24),V(-466,-950,30),Drift);
        Coil(Bench,V(-489,-1020,30),19.);
        for(int K=0;K<3;++K)
            Baulk(Bench,[&](double U){return V(-508.+(41.-3.*K)*U,-972.+K*2.,34.+8.1*K);},
                1,V::UpVector,15.-K,4.,K==1?Oiled:Timber(K));
        // A caulking mallet, a little shipwright's plane and an open pot of varnish.
        const V Head(-477,-1017,95.4);
        Spun(Bench,Head,{{0.,-10.8,Drift},{5.6,-10.8,Drift},{6.5,-9.8,Tar},{6.5,-8.1,Brass},
            {6.1,-6.8,Oiled},{6.1,6.8,Oiled},{6.5,8.1,Brass},{6.5,9.8,Tar},{5.6,10.8,Bleach},{0.,10.8,Drift}},
            18,.62,FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector));
        const V Grip(-468,-1056,91.5);
        Spun(Bench,Grip,{{0.,0.,Oiled},{2.2,.6,Oiled},{2.6,2.,Tar},{2.4,4.,Rope},{2.3,13.,Rope},
            {2.1,15.,Tar},{1.6,17.,Drift},{1.9,42.,Bleach}},12,.3,FQuat::FindBetweenNormals(V::UpVector,(Head-Grip).GetSafeNormal()));
        Baulk(Bench,[&](double U){return V(-485.,-1002.+33.*U,93.);},1,V::UpVector,7.,4.,Oiled);
        Baulk(Bench,[&](double U){return V(-485.,-989.+7.*U,96.+13.*U);},1,V::UpVector,5.,1.35,Verdigris);
        Ball(Bench,V(-485,-997,100),V(4.2,4.2,5.6),Brass,12);
        const V Handle[]={V(-485,-981,96),V(-485,-977,102),V(-485,-981,110),V(-485,-976,113)};
        Cord(Bench,[&](double U){return Curve(Handle,U);},11,2.74,Tar,10);
        Spun(Bench,V(-502,-1041,89),{{9.5,0.,Tar},{11.,1.4,Copper},{10.6,3.,Brass},{10.5,5.,KeelBlue},
            {10.5,15.,Tide},{11.,16.,Brass},{10.6,18.,GoldLeaf},{9.3,18.,Copper},{9.2,13.,Tar},{0.,12.8,Oiled}},24,.45);
        Pole(Bench,V(-501,-1041,100),V(-493,-1052,123),1.5,Bleach,10);
        Flame(Bench,V(-500,-944,107),10,false,EHold::Stood);
    }
    // The skiff's own square stern, too small to need the planked end wall.
    void Transom(int Id,const FHull& H,double Dir)
    {
        if(!Ornate)return;
        const V Ahead=H.Q.GetAxisX()*(Dir*1.5);
        for(int J=0;J<8;++J)
            Leaf(Id,H.Fair(0,J/8.,-Dir)+Ahead,H.Fair(0,J/8.,Dir)+Ahead,H.Fair(0,(J+1)/8.,Dir)+Ahead,H.Fair(0,(J+1)/8.,-Dir)+Ahead,J/2%2?Drift:Tide);
    }
    void UpperRooms()
    {
        // Chart table. The marsh is drawn on sailcloth, with the fort in gold.
        const int Chart=Thing(V(-1180,330,RingZ+43),V(98,60,43),HallDeck[0][1],110);
        const FBay Top(V(-1180,330,RingZ),0.);
        Dress(Chart,Top,V(-98,-60,78),V(98,60,86),Bleach);
        for(double S:{-1.,1.})for(double T:{-1.,1.})Dress(Chart,Top,V(S*88-7,T*50-7,0),V(S*88+7,T*50+7,78),Hulk);
        Dress(Chart,Top,V(-90,-53,20),V(90,53,27),Drift);
        auto Ink=[&](double X0,double Y0,double X1,double Y1,double Z,Paint Tone)
        {
            Leaf(Chart,Top.At(V(X0,Y0,Z)),Top.At(V(X1,Y0,Z)),Top.At(V(X1,Y1,Z)),Top.At(V(X0,Y1,Z)),Tone);
        };
        Ink(-78,-48,70,46,86.6,Sailcloth);
        Ink(-70,-40,-14,2,87,TidePale);
        Ink(-24,-14,40,34,87.3,Dyed);
        Ink(12,-36,58,-6,87.3,TidePale);
        Ink(-4,2,10,16,87.9,Brass);
        for(int K=0;K<3;++K)Pole(Chart,Top.At(V(78,-44+K*13,91)),Top.At(V(90,-36+K*30,91)),4,K%2?Dyed:Sailcloth);
        Loop(Chart,Top.At(V(-60,34,106)),16,1.6,Brass,22,FQuat(V::ForwardVector,.9));
        Ball(Chart,Top.At(V(-60,34,106)),V(11.),Tide,14);
        Pole(Chart,Top.At(V(-60,34,86)),Top.At(V(-60,34,96)),3,Brass);
        Flame(Chart,Top.At(V(56,34,105)),10,false,EHold::Stood);

        const int Bunk=Thing(V(-1604,549,RingZ+31),V(94,38,31),HallDeck[1][1]);
        Trim(Bunk,V(-1698,511,RingZ),V(-1510,587,RingZ+34),Hulk);
        Baulk(Bunk,[&](double U){return V(-1692+176*U,549,RingZ+42);},1,V::UpVector,34,8,Sailcloth);
        // The blanket is tucked over both sides and turned down at the pillow. Its stripes are
        // woven in, so they follow every wrinkle.
        static constexpr double Runs[]={-1642.,-1640.,-1628.4,-1627.6,-1616.4,-1615.6,-1601.,-1586.4,-1585.6,-1574.4,-1573.6,-1559.,-1544.4,-1543.6,-1532.4,-1531.6,-1514.};
        static constexpr double Tuck[][2]={{36.6,43.},{37.4,49.6},{34.4,54.6},{25.,56.6},{0.,57.4},{-25.,56.6},{-34.4,54.6},{-37.4,49.6},{-36.6,43.}};
        Weave(Bunk,int(UE_ARRAY_COUNT(Runs))-1,8,Unrolled,-.2,[&](int R,int K)
        {
            const double X=Runs[R],High=Tuck[K][1]+1.1*sin(.13*X+1.7*K)*(K>1 && K<7?1.:0.);
            const bool Woven=(X>-1628. && X<-1616.) || (X>-1586. && X<-1574.) || (X>-1544. && X<-1532.);
            return FKnot{V(X,549.+Tuck[K][0]+.8*sin(.21*X),RingZ+(R?High:FMath::Min(High,50.2))),Shade(Woven?Madder:Dyed,K==0 || K==8?-.25:R?.03*(High-55.):-.2)};
        });
        Ball(Bunk,V(-1670,549,RingZ+55),V(17,27,8),Bone,12);
        for(double X:{-1700.,-1512.})Trim(Bunk,V(X-5,509,RingZ),V(X+5,589,RingZ+78),Bleach);

        // Jars of marsh light and salt-stained books.
        const int Shelf=Thing(V(-1480,-574,RingZ+88),V(70,16,88),HallDeck[1][0]);
        for(int K=0;K<4;++K)Trim(Shelf,V(-1550,-590,RingZ+4+K*56),V(-1410,-558,RingZ+10+K*56),Bleach);
        for(double X:{-1546.,-1414.})Trim(Shelf,V(X-5,-590,RingZ),V(X+5,-557,RingZ+180),Hulk);
        Trim(Shelf,V(-1550,-592,RingZ),V(-1410,-588,RingZ+178),Tar);
        for(int K=0;K<21;++K)
        {
            const double X=-1534+(K%7)*17.5,Z=RingZ+10+(K/7)*56;
            if(K%5==1)Spun(Shelf,V(X,-574,Z),{{6.8,0.,Shade(TideGlow,-.2)},{8.3,2.6,TideGlow},{8.4,13.,TideHeart},{5.6,18.6,TideGlow},{5.2,20.2,Shade(TideGlow,-.2)},{6.,21.4,Bleach},{5.4,25.2,Bleach},{0.,25.6,Bleach}},11,.5);
            else Trim(Shelf,V(X-6,-586,Z),V(X+6,-563,Z+27+(K*3)%4*4),K%3==0?Dyed:K%3==1?Madder:Drift);
        }

        // Lantern deck. A long glass at the front and stores to crouch behind.
        const int Glass=Thing(V(-884,-330,HighZ+58),V(24,24,58),LanternDeck[0]);
        for(int K=0;K<3;++K)Pole(Glass,V(-884,-330,HighZ+113)+Compass(K*Pi/1.5)*4,V(-884,-330,HighZ)+Compass(K*Pi/1.5)*30,3.2,Hulk);
        const V Eye(-918,-330,HighZ+108),Lens(-842,-330,HighZ+128);
        Pole(Glass,Eye,FMath::Lerp(Eye,Lens,.6),6.5,Verdigris,14);
        Pole(Glass,FMath::Lerp(Eye,Lens,.5),Lens,8.5,Brass,14);
        const int Load=Kit.Panel(Part::Prop,110);
        Crate(Load,V(-1010,112,HighZ),V(52,42,42),.15,4);
        Kit.RestOn(Load,LanternDeck[1]);
        Coil(Load,V(-1004,110,HighZ+87),26);

        // Tally room and the lookout above it.
        const int Desk=Thing(V(-392,1330,RingZ+41),V(46,54,41),WatchDeck[1]);
        Trim(Desk,V(-438,1276,RingZ+74),V(-346,1384,RingZ+82),Bleach);
        for(double Y:{1288.,1372.})Trim(Desk,V(-432,Y-9,RingZ),V(-352,Y+9,RingZ+74),Hulk);
        for(int K=0;K<4;++K)Trim(Desk,V(-428,1286+K*21,RingZ+82),V(-396-K%2*8,1300+K*21,RingZ+85+K%3*4),K%2?Madder:Sailcloth);
        Flame(Desk,V(-364,1360,RingZ+100),10,false,EHold::Stood);
        const int Signal=Thing(V(-402,1350,HighZ+56),V(27,27,56),WatchHigh[1]);
        const V Pan(-402,1350,HighZ);
        for(int K=0;K<3;++K)Pole(Signal,Pan+Compass(K*Pi/1.5)*25,Pan+Compass(K*Pi/1.5+.5)*17+Up(84),3.4,Hulk);
        Spun(Signal,Pan,{{7.,76.5,Shade(Verdigris,-.35)},{15.,79.,Shade(Verdigris,-.15)},{23.4,89.,Verdigris},{28.2,103.,Verdigris},{29.8,105.6,Shade(Verdigris,.2)},{27.2,104.8,Shade(Verdigris,-.3)},
            {26.,101.6,TideGlow},{13.,103.,TideHeart},{0.,104.4,TideHeart}},18,.4);
        // Tongues of cold fire that lick round each other.
        for(int K=0;K<6;++K)
        {
            const V Root=Pan+Compass(K*Pi*.4)*(K<5?12.:0.)+Up(100);
            Fang(Signal,Root,Root+Compass(K*2.)*4+Up(K<5?28+K%3*9:52),Compass(K*2.+2.4)*4.6,K<5?6.2:8.,TideHeart,TideGlow,5,4);
        }
        if(Ornate)Kit.Kindle(Signal,Kit.At(Pan+Up(122)),20,0x3fe3d2);

        // Sail loft. Rolled canvas by the hatch, a cutting table by the door.
        const int Rolls=Thing(V(196,-1382,RingZ+34),V(66,57,34),LoftDeck[1]);
        for(int K=0;K<5;++K)
        {
            const double Z=RingZ+(K<3?17:46),Y=-1420+(K<3?K*37:18.5+(K-3)*37);
            // Two lashings draw the canvas in.
            const Paint& Bolt=K%3==0?Sailcloth:K%3==1?Dyed:Madder;
            const Paint Low=Shade(Bolt,-.22),Cord0=Shade(Rope,-.1);
            Spun(Rolls,V(132,Y,Z),{{4.,1.,Low},{15.2,-.4,Low},{17.,2.6,Bolt},{16.9,27.,Bolt},{15.1,31.,Cord0},{15.1,34.6,Cord0},{16.9,38.6,Bolt},{16.9,89.4,Bolt},{15.1,93.4,Cord0},{15.1,97.,Cord0},
                {16.9,101.,Bolt},{17.,125.4,Bolt},{15.2,128.4,Low},{4.,127.,Low}},26,.3,FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector));
            Pole(Rolls,V(130,Y,Z),V(262,Y,Z),4,Hulk,14);
            Cord(Rolls,[&](double U)
            {
                const double R=4.+10.8*U,A=5.5*Pi*U+K*1.68;
                return V(132.7-1.4*U,Y+R*cos(A),Z+R*sin(A));
            },48,.77,Shade(Bolt,.29),5);
            for(double X:{164.8,227.2})
                Spun(Rolls,V(X,Y,Z),{{14.8,-2.5,Tar},{16.3,-1.6,Rope},{16.7,-.3,Bleach},{16.3,1.4,Rope},{14.8,2.5,Tar}},
                    22,.2,FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector));
        }
        const int Cutting=Thing(V(170,-978,RingZ+41),V(76,44,41),LoftDeck[1]);
        Baulk(Cutting,[&](double U){return V(94.+152.*U,-978.,RingZ+78.);},1,V::UpVector,44.,4.,Bleach);
        for(double X:{106.,234.})Trim(Cutting,V(X-7,-1016,RingZ),V(X+7,-940,RingZ+74),Hulk);
        // The length on the table hangs over its edge in folds.
        static constexpr double Spill[][2]={{-1026.6,50.},{-1026.8,52.},{-1026.7,54.},{-1026.4,58.},
            {-1026.2,66.},{-1025.9,74.},{-1025.2,78.},{-1024.2,80.7},{-1022.6,82.5},
            {-1019.,83.1},{-1010.,83.2},{-981.,83.1},{-944.,82.9}};
        Weave(Cutting,12,36,Unrolled,-.2,[&](int R,int K)
        {
            const double X=108.+106.*K/36.,Loose=1.-Soft(1.,9.,R);
            const double Fold=sin(.26*X+.14*R)+.53*cos(.42*X-.12*R);
            const double Z=Spill[R][1]+Loose*(2.2*sin(.17*X)+.53*Fold);
            const Paint& Hue=R==1 || K==2 || K==34?Madder:K==4 || K==32?KeelBlue:Sailcloth;
            return FKnot{V(X,Spill[R][0]-(1.4+2.5*Fold)*Loose,RingZ+Z),Shade(Hue,Loose*(.135*Fold-.052))};
        });
        Leaf(Cutting,V(134,-1008,RingZ+83.8),V(178,-1008,RingZ+83.8),V(190,-960,RingZ+83.8),V(140,-968,RingZ+83.8),Dyed);
        // Open shears, two bobbins and the pins in a little red cushion.
        const FBay Shears(V(160,-988,RingZ+85.2),.32);
        for(double S:{-1.,1.})
        {
            const V Ring0=Shears.At(V(-16.,S*5.4,.4*S));
            if(Ornate)Kit.Art(Cutting).Hoop(Kit.At(Ring0),4.5,1.24,Brass,18,7,Kit.Turn());
            Pole(Cutting,Shears.At(V(-12.,S*4.,.4*S)),Shears.At(V(0.,0.,.4*S)),1.16,Copper,10);
            Baulk(Cutting,[&](double U){return Shears.At(V(-2.+26.*U,-S*U*5.,.54*S));},1,V::UpVector,2.4,.51,TidePale,.08);
        }
        Spun(Cutting,Shears.Base,{{2.2,.8,Tar},{2.,1.67,Brass},{0.,2.2,GoldLeaf}},12,.2);
        for(int K:{0,1})
        {
            const V Root(K?123.:116.,K?-953.:-974.,RingZ+83.);
            const Paint& Bobbin=K?Madder:KeelBlue;
            Spun(Cutting,Root,{{6.,0.,Oiled},{6.4,1.,Bleach},{6.,2.,Oiled},{4.8,2.1,Bobbin},
                {5.,5.,Bobbin},{4.7,11.,Bobbin},{4.8,12.,Oiled},{6.3,12.2,Bleach},{6.,14.,Drift},{0.,14.2,Oiled}},18,.56);
            Cord(Cutting,[&](double U){return Root+Compass(8.*Pi*U)*4.88+Up(2.1+9.4*U);},54,.66,Shade(Bobbin,.34),5);
        }
        Ball(Cutting,V(226,-956,RingZ+89),V(8,8,7),Madder,16);
        for(int K=0;K<7;++K)
        {
            const V Base(226,-956,RingZ+91),Tip=Base+Compass(2.4*K)*(4.+K)+Up(8.+2.*(K%3));
            Pole(Cutting,Base,Tip,.31,Brass,5);
            Ball(Cutting,Tip,V(.97),K%2?SeaGlass:GoldLeaf,6);
        }
        Flame(Cutting,V(230,-1002,RingZ+100),10,false,EHold::Stood);

        // Stores left out on the open decks, against a rail or a wall.
        Casks(V(360,-1332,RingZ),Quay[2],5);
        const int Bait=Kit.Panel(Part::Prop,110);
        Crate(Bait,V(392,1010,RingZ),V(62,38,34),0.,5);
        Kit.RestOn(Bait,Terrace[0]);
        // The catch lies side by side across the strap of the lid.
        const FQuat Level=FRotationMatrix::MakeFromZX(V::ForwardVector,V::UpVector).ToQuat();
        for(int K=0;K<4;++K)Herring(Bait,V(353+K*26,1003+K%2*4,RingZ+74.6),FQuat(V::UpVector,Quarter+.13*(K%3-1))*Level,42.,K%2?Verdigris:Bleach);
        const int Sundries=Kit.Panel(Part::Prop,110);
        Crate(Sundries,V(-884,-560,RingZ),V(36,46,36),0.,7);
        Kit.RestOn(Sundries,VerandaDeck[0]);
        Coil(Sundries,V(-884,-566,RingZ+75),24);
    }

    // ---- Rigging and planting -------------------------------------------
    void Rigging()
    {
        // Lantern ropes tie the skyline together and mark who has been here:
        // each falls dark as soon as one of its ends is cut down.
        Festoon(Story[0],Mast,V(-548,-204,600),V(800,-1000,936),62,5);
        Festoon(Story[1],GatePost[1],V(-548,204,600),V(965,190,612),58,5);
        Festoon(HullPost[1][2],WatchPost[1],V(-826,572,944),V(42,898,HighZ+339),50,3);
        Festoon(Mast,GatePost[0],V(800,-1000,900),V(965,-190,612),34,3);
    }
    void Planting()
    {
        if(!Ornate)return;
        int Count=0;
        auto Clump=[&](double X,double Y)
        {
            const int J=Count++;
            const V Spot(X,Y,-3);
            Kit.Site.Canopy.Add(FName(J%3==0?TEXT("Fern"):J%3==1?TEXT("Caltha"):TEXT("Butterbur")),Kit.At(Spot),J*2.4,.9+.16*(J%4));
            Kit.Site.Canopy.Add(FName(J%2?TEXT("Caltha"):TEXT("Fern")),Kit.At(Spot+Compass(J*1.7)*31.),J*1.3,.6+.12*(J%3));
        };
        for(double S:{-1.,1.})
        {
            for(double Y:{404.,650.,846.})Clump(1296,S*Y);
            for(double X:{-1400.,-1140.})Clump(X,S*662);
            Clump(-912,S*300);
            Clump(-912,S*520);
        }
        for(double X:{-420.,-20.})Clump(X,1462);
        for(double X:{-500.,-180.,260.})Clump(X,-1522);
        for(double Y:{-1390.,-960.})Clump(-606,Y);
        for(double Y:{-520.,-120.})Clump(-1794,Y);
        for(double A:{.6,2.6,4.2})Clump(330+146*cos(A),-330+146*sin(A));
        for(double X:{1140.,1010.})Clump(X,-918);
        for(double X:{1330.,1180.})Clump(X,1172);
        Clump(752,-1700);
        Clump(-520,968);
    }

    // ---- Rooms and routes -----------------------------------------------
    // Three chests on the ground and five on the decks. Every walk ends 140 cm in
    // front of its latch, on the centre line of the doors and flights it uses.
    void Sockets()
    {
        const V Gate(3100,0,0),Yard(500,0,0),Dune(2700,1010,0),Shore(600,-2700,0);
        // Hall, straight up the approach.
        Kit.Chest(V(-1640,60,0),0.,INDEX_NONE,TEXT("Great hall"));
        Kit.Walk({Gate,V(-1100,0,0),V(-1500,60,0)});
        // Chart room, by the court flight and the veranda.
        Kit.Chest(V(-1120,-480,RingZ),Quarter,HallDeck[0][0],TEXT("Great hall"));
        Kit.Walk({Gate,Yard,V(20,490,0),V(-100,490,0),V(-660,490,RingZ),V(-800,490,RingZ),
            V(-800,0,RingZ),V(-1120,0,RingZ),V(-1120,-340,RingZ)});
        // Smokehouse, under the ring.
        Kit.Chest(V(-210,1300,0),-Quarter,INDEX_NONE,TEXT("Watchtower"));
        Kit.Walk({Gate,Yard,V(20,500,0),V(20,750,0),V(-210,750,0),V(-210,1160,0)});
        // Lookout, by the two flights on the right flank.
        Kit.Chest(V(-210,970,HighZ),Quarter,WatchHigh[0],TEXT("Watchtower"));
        Kit.Walk({Dune,V(1460,1010,0),V(900,1010,RingZ),V(760,1010,RingZ),V(760,1270,RingZ),V(620,1270,RingZ),
            V(60,1270,HighZ),V(-210,1270,HighZ),V(-210,1110,HighZ)});
        // Lantern deck, up the back of the hall.
        Kit.Chest(V(-1300,-480,HighZ),Quarter,LanternDeck[0],TEXT("Great hall"));
        Kit.Walk({V(-1905,1900,0),V(-1905,660,0),V(-1905,100,RingZ),V(-1905,-455,RingZ),V(-1600,-455,RingZ),V(-1600,-300,RingZ),
            V(-1600,260,HighZ),V(-1600,420,HighZ),V(-1300,420,HighZ),V(-1300,-340,HighZ)});
        // Boathouse, across the court and under the south ring.
        Kit.Chest(V(-300,-1360,0),0.,INDEX_NONE,TEXT("Boathouse"));
        Kit.Walk({Gate,V(740,0,0),V(740,-750,0),V(-130,-750,0),V(-130,-1200,0),V(-160,-1360,0)});
        // Sail loft, by the quay.
        Kit.Chest(V(-420,-1180,RingZ),0.,LoftDeck[0],TEXT("Boathouse"));
        Kit.Walk({Shore,V(600,-1960,0),V(600,-1400,RingZ),V(600,-1180,RingZ),V(300,-1180,RingZ),V(-280,-1180,RingZ)});
        // Gate walk, by the quay and the south ring.
        Kit.Chest(V(1160,440,RingZ),-Quarter,GateDeck[2],TEXT("Gatehouse"));
        Kit.Walk({Shore,V(600,-1960,0),V(600,-1400,RingZ),V(600,-750,RingZ),V(1060,-750,RingZ),V(1060,0,RingZ),V(1160,300,RingZ)});

        // Two more ways round, so the north ring and the high bridge are proven.
        Kit.Walk({Dune,V(1460,1010,0),V(900,1010,RingZ),V(760,1010,RingZ),V(760,1270,RingZ),V(620,1270,RingZ),V(60,1270,HighZ),
            V(-210,1270,HighZ),V(-360,1120,HighZ),V(-940,1120,HighZ),V(-940,420,HighZ),V(-1300,420,HighZ),V(-1300,-340,HighZ)});
        Kit.Walk({Gate,Yard,V(20,490,0),V(-100,490,0),V(-660,490,RingZ),V(-800,490,RingZ),V(-800,750,RingZ),V(1010,750,RingZ),
            V(1010,300,RingZ),V(1160,300,RingZ)});
    }

    // Supports come before whatever stands on them. Every call down to Rigging
    // makes panels, so none of them may be skipped on any machine.
    void Build()
    {
        Foundations();
        Piles();
        FirstDecks();
        Flights();
        ChartRoom();
        LanternLevel();
        GreatHull();
        Breastworks();
        Gatehouse();
        Lookout();
        HighBridge();
        Boathouse();
        Waterfront();
        Court();
        GroundRooms();
        UpperRooms();
        Rigging();
        Planting();
        Sockets();
    }
};
}

void Bayou(FNightLandscape& Site,FVector Origin,double Yaw)
{
    BayouArt::FBayou(Site,Origin,Yaw).Build();
}
}
