#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"
#include <initializer_list>

// Emberhall, the hill castle of the Tea Terraces. Plan, in local centimetres.
// The approach and the great gate are at +X. Side 0 is -Y and side 1 is +Y.
//
//   X  1300..1760   gatehouse. A guardroom and a store on each side of the passage
//   X  -100..1300   the court, open to the sky, between two galleries at |Y| 1080..1420
//   X  -830..-100   the stone plaza, over an undercroft
//   X -1760..-830   the keep
//
//   ground  gate, court, arcades, undercroft and a kitchen under the keep
//   360     one ring: plaza, both galleries, wing decks and the roofed bridge.
//           The hall and the veranda round it open off the plaza
//   720     the watch deck on the +Y gate tower, and the lookout on the keep
//
// Ways up from the ground are the grand stair in the court, a flight to the -Y gallery
// from the court and one to the +Y gallery from outside, and the kitchen stair. The ways
// in are the gate, the store's end door, both arcades, two doors to the undercroft and
// the kitchen postern. Nothing stands on the line from the gate to the door of the hall.
//
// Every floor names the walls and posts that touch its underside, and stands until the
// last of them goes. Panels, collision, supports, sockets and walks never depend on
// whether this process can draw. Only ornament is skipped on a headless server.
namespace ShoalArt
{
void Emberhall(FNightLandscape& Site,FVector Origin,double Yaw);

namespace EmberhallArt
{
using V=FVector;
using Ink=Reef::FPaint;
using Tint=FLinearColor;
using EPart=ENightPart;

constexpr double Quarter=UE_DOUBLE_HALF_PI,Tau=UE_DOUBLE_TWO_PI;
constexpr double Deck=360.,Watch=720.;   // the two upper levels
constexpr double Storey=340.;            // from a floor to the underside of the next
constexpr double Skin=15.;               // half the thickness of every wall
constexpr double Climb=560.;             // length of every flight, for a rise of Deck

const Ink Vermilion(0xda432c,.5f),Cinnabar(0xa8302b,.56f),Lacquer(0x5c2029,.6f),Soot(0x2b232d,.74f);
const Ink Plaster(0xf5e5c4,.88f),Lime(0xdcc7a2,.9f),Paper(0xffe6b8,.7f,0.f,.42f),Smoke(0xb79d83,.92f);
const Ink Honey(0xcd9058,.78f),Walnut(0x80503c,.82f),Umber(0x5b3a34,.84f),Straw(0xc3b67e,.92f),Hem(0x3d4a3c,.86f);
const Ink Gilt(0xf5ba4c,.34f,.5f,.15f),Bronze(0x54756a,.44f,.5f),Iron(0x3a3a42,.5f,.45f);
const Ink Ember(0xff6a2c,.42f,0.f,1.05f),Candle(0xffc869,.4f,0.f,1.45f),Coal(0xe2401c,.6f,0.f,.8f);
const Ink Mortar(0x55575a,.93f),Coping(0xbcb39b,.86f),Moss(0x71874f,.94f),Soil(0x5c4636,.96f);
const Ink Hedge(0x4f8040,.88f),Sprout(0x8fb554,.86f),Pool(0x2f7f78,.16f,.12f,.08f);
const Ink Stones[]={Ink(0x928f83,.9f),Ink(0x7d7f78,.91f),Ink(0xa6a08e,.89f),Ink(0x89897a,.9f)};
const Ink Maples[]={Ink(0xe5502b,.8f),Ink(0xf1843a,.8f),Ink(0xbf3030,.82f)};
// Glaze runs from near black at the ridge to a jade edge at the lip.
const Tint Jet=Reef::Dye(0x0f1d1d,0.f),Jade=Reef::Dye(0x2d6d5a,0.f),Rime=Reef::Dye(0x6fae92,0.f);

double Way(int K){return K?1.:-1.;}
V Lift(double Z){return V(0,0,Z);}
// X down a beam or a slope, Z as near to upright as that allows.
FQuat Lie(V Along){return FRotationMatrix::MakeFromXZ(Along,V::UpVector).ToQuat();}

/** The line of a wall, a rail or a beam. U is a site coordinate, so an opening is given
 *  where it stands on the plan. O is square to the wall, and positive on its public side. */
struct FRun
{
    bool Lengthwise;       // along X, or else along Y
    double Line,From,To;   // middle of the thickness, and both ends
    double Out,Low;        // 1 or -1, and the level of the foot
    V At(double U,double O,double Z) const
    {
        return Lengthwise?V(U,Line+Out*O,Low+Z):V(Line+Out*O,U,Low+Z);
    }
    V Face() const {return Lengthwise?V(0,Out,0):V(Out,0,0);}
    V Along() const {return Lengthwise?V(1,0,0):V(0,1,0);}
    double Mid() const {return (From+To)*.5;}
};
FRun RunX(double Y,double X0,double X1,double Out,double Low=0.)
{
    return {true,Y,FMath::Min(X0,X1),FMath::Max(X0,X1),Out,Low};
}
FRun RunY(double X,double Y0,double Y1,double Out,double Low=0.)
{
    return {false,X,FMath::Min(Y0,Y1),FMath::Max(Y0,Y1),Out,Low};
}

/** At most one opening to a panel. A door has no sill. */
struct FHole
{
    double From=0.,To=0.,Sill=0.,Head=0.;
    bool Open() const {return To>From;}
};
FHole Gap(double U0,double U1,double Sill,double Head)
{
    return {FMath::Min(U0,U1),FMath::Max(U0,U1),Sill,Head};
}

/** One face of a roof. S is a site coordinate along the head. Each end has its own line
 *  from head to lip, so neighbours that share a corner share the whole hip. */
struct FSlope
{
    V Head,Out,Along;                      // Head is 0 along the head. The others are level
    double NearA,FarA,NearB,FarB;          // both ends, at the head and at the lip
    double Run,Drop;
    double CurlA=0.,CurlB=0.,Sag=.24;      // upsweep of the corners, and bend of the slope
    double Fall(double U) const {return Drop*U*(1.+Sag*(1.-U));}
    double S(double T,double U) const
    {
        return FMath::Lerp(FMath::Lerp(NearA,FarA,U),FMath::Lerp(NearB,FarB,U),T);
    }
    V At(double T,double U,double Raise=0.) const
    {
        const double A=FMath::Max(0.,1.-2.2*T),B=FMath::Max(0.,2.2*T-1.2);
        const double Tip=U*U*(CurlA*A*A*A+CurlB*B*B*B);
        return Head+Out*(Run*U)+Along*S(T,U)+Lift(Raise+Tip-Fall(U));
    }
    // The way the tiles face at one place, with the sag and the upswept corners in it.
    V Facing(double T,double U) const
    {
        const V N=((At(T,U+.02)-At(T,U-.02))^(At(T+.01,U)-At(T-.01,U))).GetSafeNormal();
        return N.Z<0.?-N:N;
    }
};

// Side K of a hipped roof about Crown, between half sizes at its top and at its lip. The
// sides are +X, -X, +Y and -Y, and each shares both hips with its neighbours.
FSlope Slope(int K,V Crown,FVector2D Top,FVector2D Lip,double Drop,double Curl)
{
    const double S=K%2?-1.:1.;
    FSlope E;
    E.Out=K<2?V(S,0,0):V(0,S,0);
    E.Along=K<2?V(0,1,0):V(1,0,0);
    E.Head=K<2?V(Crown.X+S*Top.X,0,Crown.Z):V(0,Crown.Y+S*Top.Y,Crown.Z);
    const double Middle=K<2?Crown.Y:Crown.X,High=K<2?Top.Y:Top.X,Low=K<2?Lip.Y:Lip.X;
    E.NearA=Middle-High;
    E.FarA=Middle-Low;
    E.NearB=Middle+High;
    E.FarB=Middle+Low;
    E.Run=K<2?Lip.X-Top.X:Lip.Y-Top.Y;
    E.Drop=Drop;
    E.CurlA=E.CurlB=Curl;
    return E;
}

// ---- Sculpted forms. A skin is welded where it should look round and cut where it is keen.

// How a skin ends. It closes to a point at its foot or its tip, or is a sheet and not a tube.
constexpr int ShutFoot=1,ShutTip=2,Unrolled=4;
// The side of a batten that nobody sees, because something else lies against it.
constexpr int FootHid=1,HeadHid=2;
// One corner of a skin and the paint on it. Its light is worked out from the faces round it.
struct FKnot
{
    V P;
    Ink Tone;
};
// One corner that already knows which way it faces.
struct FSpot
{
    V P,N;
    Ink Tone;
};
// One row of a turned piece.
struct FHoop
{
    double R,Z;
    Ink Tone;
};
// One corner of the section of a moulding. X is to its right and Y toward its top.
struct FRim
{
    double X,Y;
    Ink Tone;
};
// The same paint in a hollow, below zero, or where the light and the wear get at it.
static Ink Shade(Ink Tone,double Gain)
{
    const float Glow=Tone.Color.A;
    Tone.Color*=float(1.+Gain);
    Tone.Color.A=Glow;
    return Tone;
}
static Ink Blend(const Ink& A,const Ink& B,double T)
{
    const float Share=float(FMath::Clamp(T,0.,1.));
    return Ink(FMath::Lerp(A.Color,B.Color,Share),FMath::Lerp(A.Rough,B.Rough,Share),FMath::Lerp(A.Metal,B.Metal,Share));
}
// The section of a plank with its edges eased. Wide and Tall are half sizes.
static TArray<FRim> Plank(double Wide,double Tall,const Ink& Tone)
{
    const double Cut=.3*FMath::Min(Wide,Tall);
    const Ink High=Shade(Tone,.12),Low=Shade(Tone,-.2);
    return {{Wide,Cut-Tall,Tone},{Wide,Tall-Cut,Tone},{Wide-Cut,Tall,High},{Cut-Wide,Tall,High},
            {-Wide,Tall-Cut,Tone},{-Wide,Cut-Tall,Tone},{Cut-Wide,-Tall,Low},{Wide-Cut,-Tall,Low}};
}
static double Soft(double Lo,double Hi,double X){return FMath::SmoothStep(Lo,Hi,X);}
// A number from 0 to 1 that belongs to a key. The kiln keeps its own sequence, so nothing
// that is added here can change the colour of a stone or a tile somewhere else.
static double Chance(int Key)
{
    uint32 H=uint32(Key)*0x9e3779b1u+0x7f4a7c15u;
    H^=H>>15;H*=0x85ebca6bu;
    H^=H>>13;H*=0xc2b2ae35u;
    H^=H>>16;
    return H/4294967296.;
}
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
// How broad a flame or a petal is on its way from the root to the tip, and where its rows go.
// They crowd together toward the tip.
static double Swell(double U){return 1.12*(.42+2.9*U)*FMath::Pow(FMath::Max(0.,1.-U),1.15);}
static double Stage(int R,int Rows){return 1.-FMath::Pow(1.-double(R)/Rows,1.2);}

enum class EFace : uint8 { Stone, Screen };
enum class ETread : uint8 { Boards, Flags, Mats };

struct FCastle
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads either of these.
    const bool Ornate;
    FRandomStream Kiln;

    // Panels that carry something built later. The first index is the side.
    int GateWall[2]={},FrontWall[2]={},FrontEnd[2]={},CourtPier[2]={},CourtDoor[2]={},CourtEnd[2]={};
    int PassWall[2]={},Partition[2]={},EndWall[2]={},GateArch[2]={};
    int Span=0,Guard[2]={},Wing[2]={},Corner[2]={},Tower[4]={},Lofty=0;
    int Curtain[4]={},Bent[2][3]={},EndArch[2]={},Gallery[2][4]={},Landing[2]={};
    int Heart=0,CourtArch[2]={},CourtWall[2]={},FlankWall[2]={},RearWall[2]={},Stump[2][2]={};
    int PlazaMid[2]={},PlazaIn[2][2]={},PlazaOut[2][2]={};
    int KeepFront=0,KeepDoor[2]={},KeepSide[2][2]={},KeepBack=0,KeepRear[2]={},Pillar[2][2]={};
    int HallFloor=0,HallSide[2]={},HallRear[2]={},HallDoor=0,HallFront[2]={},HallWall[2][2]={},HallBack[2]={},Prop[2]={};
    int TopFloor=0,TopSide[2]={},TopRear[2]={},Truss[4]={};

    FCastle(FNightLandscape& Site,V Origin,double Yaw)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Kiln(40961){}

    // ---- Structure -----------------------------------------------------------------

    // Corners may arrive mirrored, so half sizes are made positive.
    void Mass(int Id,V A,V B,const Ink& Tone){Kit.Solid(Id,(A+B)*.5,((B-A)*.5).GetAbs(),Tone);}
    void Rest(int Id,std::initializer_list<int> On){for(const int Below:On)Kit.RestOn(Id,Below);}

    // ---- Ornament ------------------------------------------------------------------

    void Trim(int Id,V A,V B,const Ink& Tone)
    {
        if(Ornate)Kit.Box(Id,(A+B)*.5,((B-A)*.5).GetAbs(),Tone);
    }
    void Spar(int Id,V A,V B,double Wide,double Tall,const Ink& Tone)
    {
        if(Ornate)Kit.Box(Id,(A+B)*.5,V((B-A).Size()*.5,Wide,Tall),Tone,Lie(B-A));
    }
    void Rod(int Id,V A,V B,double Radius,const Ink& Tone,int Sides=6)
    {
        if(Ornate)Kit.Rod(Id,A,B,Radius,Tone,Sides);
    }
    // Four corners in order round a flat card, seen from the side that Toward points to.
    // The first two take one paint and the last two the other, and it blends between.
    void Fade(int Id,V P0,V P1,V P2,V P3,const Ink& First,const Ink& Then,V Toward)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V A=Kit.At(P0),B=Kit.At(P1),D=Kit.At(P2),E=Kit.At(P3);
        V Normal=((D-A)^(E-B)).GetSafeNormal();
        const bool Flip=(Normal|Kit.Heading.RotateVector(Toward))<0.;
        if(Flip)Normal=-Normal;
        const int K=Mesh.P.Num();
        Mesh.Vertex(A,Normal,First);
        Mesh.Vertex(B,Normal,First);
        Mesh.Vertex(D,Normal,Then);
        Mesh.Vertex(E,Normal,Then);
        if(Flip){Mesh.Tri(K,K+1,K+2);Mesh.Tri(K,K+2,K+3);}
        else {Mesh.Tri(K,K+2,K+1);Mesh.Tri(K,K+3,K+2);}
    }
    void Card(int Id,V P0,V P1,V P2,V P3,const Ink& Tone,V Toward){Fade(Id,P0,P1,P2,P3,Tone,Tone,Toward);}
    // A card on the face of a wall. O is the distance from the middle of the wall.
    void Pane(int Id,const FRun& W,double O,double U0,double U1,double Z0,double Z1,const Ink& Foot,const Ink& Head)
    {
        Fade(Id,W.At(U0,O,Z0),W.At(U1,O,Z0),W.At(U1,O,Z1),W.At(U0,O,Z1),Foot,Head,W.Face()*O);
    }
    // A sheet in rows and columns. Every corner is lit the way it says it faces, and that
    // also settles which side is out. Corners are shared, so a curve costs no more than a
    // flat card did.
    template<class TForm>
    void Veneer(int Id,int Rows,int Cols,TForm Form)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        for(int R=0;R<=Rows;++R)
        for(int K=0;K<=Cols;++K)
        {
            const FSpot Spot=Form(R,K);
            Mesh.Vertex(Kit.At(Spot.P),Kit.Heading.RotateVector(Spot.N.GetSafeNormal()),Spot.Tone);
            if(!R || !K)continue;
            const int D=Mesh.P.Num()-1,E=D-1,B=D-Cols-1,A=B-1;
            const bool Flip=(((Mesh.P[D]-Mesh.P[A])^(Mesh.P[E]-Mesh.P[B]))|(Mesh.N[A]+Mesh.N[D]))<0.;
            if(Flip){Mesh.Tri(A,B,D);Mesh.Tri(A,D,E);}
            else {Mesh.Tri(A,D,B);Mesh.Tri(A,E,D);}
        }
    }
    // A body from corners and faces that run counterclockwise from outside. Light runs on
    // over every bend gentler than Crease, a cosine, and breaks at the rest. A corner counts
    // by its angle and by the breadth of its face, so no diagonal ever shows.
    void Weld(int Id,const TArray<FKnot>& Knots,const TArray<int>& Faces,double Crease)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Count=Faces.Num()/3,Total=Knots.Num();
        TArray<V> Unit;
        TArray<double> Share;
        TArray<int> First,Around;
        Unit.Reserve(Count);
        Share.Reserve(Faces.Num());
        First.SetNumZeroed(Total+1);
        for(int F=0;F<Count;++F)
        {
            const V Tip[]={Knots[Faces[3*F]].P,Knots[Faces[3*F+1]].P,Knots[Faces[3*F+2]].P};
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
            int Ends[3]={};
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
                Ends[K]=INDEX_NONE;
                for(const FTwin& Twin:Twins[Spot])if((Twin.Normal|Normal)>.9995)Ends[K]=Twin.Point;
                if(Ends[K]!=INDEX_NONE)continue;
                Ends[K]=Mesh.P.Num();
                Twins[Spot].Add(FTwin{Ends[K],Normal});
                Mesh.Vertex(Kit.At(Knots[Spot].P),Kit.Heading.RotateVector(Normal),Knots[Spot].Tone);
            }
            Mesh.Tri(Ends[0],Ends[2],Ends[1]);
        }
    }
    // The same in rows that climb and columns that go round, counterclockwise from above.
    // Form answers the knot in row R and column K.
    template<class TForm>
    void Weave(int Id,int Rows,int Cols,int Shut,double Crease,TForm Form)
    {
        if(!Ornate)return;
        TArray<FKnot> Knots;
        TArray<int> Faces;
        TArray<int,TInlineAllocator<32>> Line;
        const bool Rolled=!(Shut&Unrolled);
        auto Pinched=[&](int R){return (R==0 && (Shut&ShutFoot)) || (R==Rows && (Shut&ShutTip));};
        auto Tri=[&](int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);};
        for(int R=0;R<=Rows;++R)
        {
            Line.Add(Knots.Num());
            for(int K=0;K<(Pinched(R)?1:Rolled?Cols:Cols+1);++K)Knots.Add(Form(R,K));
        }
        for(int R=0;R<Rows;++R)
        for(int K=0;K<Cols;++K)
        {
            const bool Low=Pinched(R),High=Pinched(R+1);
            const int Beside=Rolled?(K+1)%Cols:K+1;
            const int A=Line[R]+(Low?0:K),B=Line[R]+(Low?0:Beside),D=Line[R+1]+(High?0:Beside),E=Line[R+1]+(High?0:K);
            if(Low && High)continue;
            if(Low)Tri(A,D,E);
            else if(High)Tri(A,B,D);
            // Folded along the shorter diagonal.
            else if((Knots[A].P-Knots[D].P).SizeSquared()<=(Knots[B].P-Knots[E].P).SizeSquared()){Tri(A,B,D);Tri(A,D,E);}
            else {Tri(A,B,E);Tri(B,D,E);}
        }
        Weld(Id,Knots,Faces,Crease);
    }
    // Turned in one piece from its foot up. A radius of nothing closes an end, and Q tilts it.
    void Cast(int Id,V Foot,const TArray<FHoop>& Rows,int Steps,double Crease=.6,FQuat Q=FQuat::Identity)
    {
        if(!Ornate)return;
        const int Shut=(Rows[0].R<.01?ShutFoot:0)|(Rows.Last().R<.01?ShutTip:0);
        Weave(Id,Rows.Num()-1,Steps,Shut,Crease,[&](int J,int K)
        {
            const double A=Tau*K/Steps;
            return FKnot{Foot+Q.RotateVector(V(Rows[J].R*cos(A),Rows[J].R*sin(A),Rows[J].Z)),Rows[J].Tone};
        });
    }
    // A moulding drawn along a path and closed at both ends. Its section runs from the right,
    // over the side toward Sky, to the left.
    template<class TPath>
    void Mould(int Id,TPath Path,int Rows,V Sky,const TArray<FRim>& Rim,double Crease=.6)
    {
        if(!Ornate)return;
        const int Count=Rim.Num();
        auto Spot=[&](int R,int K)
        {
            const double U=double(R)/Rows;
            const V Run=(Path(U+.004)-Path(U-.004)).GetSafeNormal(),Over=(Sky-Run*(Sky|Run)).GetSafeNormal();
            return FKnot{Path(U)+(Over^Run)*Rim[K].X+Over*Rim[K].Y,Rim[K].Tone};
        };
        Weave(Id,Rows,Count,0,Crease,Spot);
        for(int End=0;End<2;++End)
        {
            TArray<FKnot> Knots;
            TArray<int> Faces;
            for(int K=0;K<Count;++K)Knots.Add(Spot(End*Rows,K));
            // Each end is a fan. Its hub is the place, half way across the section, that sees every
            // side of it best. From anywhere else a side under a ledge would fold over its neighbour.
            const V Run=(Path(End+.004)-Path(End-.004)).GetSafeNormal();
            V Hub=V::ZeroVector;
            double Best=-DBL_MAX;
            for(int K=0;K<Count;++K)
            {
                const V Middle=(Knots[K].P+Knots[(K+Count/2)%Count].P)*.5;
                double Least=DBL_MAX;
                for(int J=0;J<Count;++J)Least=FMath::Min(Least,((Knots[J].P-Middle)^(Knots[(J+1)%Count].P-Middle))|Run);
                if(Least<=Best)continue;
                Best=Least;
                Hub=Middle;
            }
            Knots.Add(FKnot{Hub,Rim[0].Tone});
            for(int K=0;K<Count;++K)
            {
                const int Next=(K+1)%Count;
                Faces.Add(Count);
                Faces.Add(End?K:Next);
                Faces.Add(End?Next:K);
            }
            Weld(Id,Knots,Faces,Crease);
        }
    }
    // A brace that bows up into the corner between a post and its beam. The way below it is
    // never narrower than under a straight one.
    void Knee(int Id,V From,V To,V Corner0,double Wide,double Tall,const Ink& Tone)
    {
        if(!Ornate)return;
        const V Nodes[]={From,FMath::Lerp((From+To)*.5,Corner0,.3),To};
        Mould(Id,[&](double U){return Curve(Nodes,U);},5,V::UpVector,Plank(Wide,Tall,Tone));
    }
    // A squared batten on a face, from A to B along its middle. It is let into the face, stands
    // Proud of it and has its free edges eased. Each flat side keeps its own light and only the
    // narrow edge between two of them turns, so timber still shows its grain. Wide is half of
    // its breadth, which lies along Up. The back is never drawn, and neither is a side or an end
    // that something else covers. Lean is how much further it stands out at A than at B.
    void Batten(int Id,V A,V B,V Out,V Up,double Wide,double Proud,const Ink& Tone,int Hid=0,bool Ends=false,double Lean=0.)
    {
        if(!Ornate)return;
        struct FEdge
        {
            double X,Y;   // out of the face, and up
            V Look;
        };
        const double Ease=FMath::Min(1.2,.3*FMath::Min(Wide,Proud));
        const bool Foot=!(Hid&FootHid),Head=!(Hid&HeadHid);
        TArray<FEdge,TInlineAllocator<8>> Edges;
        if(Foot)
        {
            Edges.Add(FEdge{-1.,-Wide,-Up});
            Edges.Add(FEdge{Proud-Ease,-Wide,-Up});
        }
        Edges.Add(FEdge{Proud,Foot?Ease-Wide:-Wide,Out});
        Edges.Add(FEdge{Proud,Head?Wide-Ease:Wide,Out});
        if(Head)
        {
            Edges.Add(FEdge{Proud-Ease,Wide,Up});
            Edges.Add(FEdge{-1.,Wide,Up});
        }
        auto Place=[&](const FEdge& Edge,int N){return (N?B:A)+Up*Edge.Y+Out*(Edge.X+(N || Edge.X<0.?0.:Lean));};
        Veneer(Id,Edges.Num()-1,1,[&](int R,int N){return FSpot{Place(Edges[R],N),Edges[R].Look,Tone};});
        if(!Ends)return;
        // The outline of an end takes in the corner at the wall of any side that was left out.
        if(!Foot)Edges.Insert(FEdge{-1.,-Wide,Out},0);
        if(!Head)Edges.Add(FEdge{-1.,Wide,Out});
        auto& Mesh=Kit.Art(Id);
        for(int N=0;N<2;++N)
        {
            const V Look=Kit.Heading.RotateVector((N?B-A:A-B).GetSafeNormal());
            const int K=Mesh.P.Num();
            for(const FEdge& Edge:Edges)Mesh.Vertex(Kit.At(Place(Edge,N)),Look,Tone);
            const bool Flip=(((Mesh.P[K+2]-Mesh.P[K])^(Mesh.P[K+1]-Mesh.P[K]))|Look)<0.;
            for(int J=1;J+1<Edges.Num();++J)
            {
                if(Flip)Mesh.Tri(K,K+J+1,K+J);
                else Mesh.Tri(K,K+J,K+J+1);
            }
        }
    }
    // Four of them round a field on the face of a wall, mitred at the corners. The sizes are those
    // of the field.
    void Frame(int Id,const FRun& W,double Side,double U0,double U1,double Z0,double Z1,double Wide,double Proud,const Ink& Tone)
    {
        if(!Ornate)return;
        const double Ease=.3*FMath::Min(.5*Wide,Proud);
        // Away from the field, and out of the wall.
        const double Lines[][2]={{0.,-1.},{0.,Proud-Ease},{Ease,Proud},{Wide-Ease,Proud},{Wide,Proud-Ease},{Wide,-1.}};
        for(int K=0;K<4;++K)
        {
            // The far side first, then the head, the near side and the foot.
            const V Away=K%2?Lift(K==1?1.:-1.):W.Along()*(K?-1.:1.);
            Veneer(Id,5,1,[&](int R,int N)
            {
                const int Turn=(K+N)%4;
                const double Grow=Lines[R][0];
                return FSpot{W.At(Turn<2?U1+Grow:U0-Grow,Side*(Skin+Lines[R][1]),Turn==1 || Turn==2?Z1+Grow:Z0-Grow),
                             R<2?-Away:R<4?W.Face()*Side:Away,Tone};
            });
        }
    }
    // A slab of cut stone with all of its edges eased. Its underside only goes in as far as it
    // can be seen.
    void Capstone(int Id,V A,V B,const Ink& Tone)
    {
        if(!Ornate)return;
        const V Middle=(A+B)*.5,Half=((B-A)*.5).GetAbs();
        // In from the edge, how high, and the way it looks: out and up.
        const double Lines[][4]={{8.,-Half.Z,0.,-1.},{1.,-Half.Z,0.,-1.},{0.,1.-Half.Z,1.,0.},{0.,Half.Z-1.6,1.,0.},{1.6,Half.Z,0.,1.}};
        for(int K=0;K<4;++K)
        {
            const V Out(K%2?0.:K?-1.:1.,K%2?K==1?1.:-1.:0.,0),Aside(-Out.Y,Out.X,0);
            const double Reach=K%2?Half.Y:Half.X,Long=K%2?Half.X:Half.Y;
            Veneer(Id,4,1,[&](int R,int N)
            {
                const double* Row=Lines[R];
                return FSpot{Middle+Out*(Reach-Row[0])+Aside*((N?1.:-1.)*(Long-Row[0]))+Lift(Row[1]),Out*Row[2]+Lift(Row[3]),Tone};
            });
        }
        const V Top(Half.X-1.6,Half.Y-1.6,0),Turn(-Top.X,Top.Y,0),Face=Middle+Lift(Half.Z);
        Card(Id,Face-Top,Face-Turn,Face+Top,Face+Turn,Tone,V::UpVector);
    }
    // A bar of wrought iron that bends in one plane, and Sky is square to that plane. Girth says
    // how thick it is at each place from 0 to 1. Where it comes to nothing at the far end, the
    // iron is drawn out to a point.
    template<class TGirth>
    void Wrought(int Id,TConstArrayView<V> Nodes,int Rows,int Cols,V Sky,TGirth Girth)
    {
        if(!Ornate)return;
        Weave(Id,Rows,Cols,Girth(1.)<.01?ShutTip:0,.2,[&](int R,int K)
        {
            const double U=double(R)/Rows,A=Tau*K/Cols;
            const V Run=(Curve(Nodes,U+.01)-Curve(Nodes,U-.01)).GetSafeNormal(),Over=(Sky-Run*(Sky|Run)).GetSafeNormal();
            const V Arm=(Over^Run)*cos(A)+Over*sin(A);
            return FKnot{Curve(Nodes,U)+Arm*Girth(U),Shade(Iron,.2+.2*Arm.Z)};
        });
    }
    // A forged strap on a face, with its edges hammered down. It draws in on its way from Root and
    // ends in the ember. Wide is half of its breadth.
    void Strap(int Id,V Root,V Tip,V Out,double Wide,double Proud)
    {
        if(!Ornate)return;
        static constexpr double Shape[][2]={{0.,1.},{.36,.92},{.66,.72},{.77,.68},{.86,1.12},{.94,.7},{1.,0.}};
        const V Aside=((Tip-Root)^Out).GetSafeNormal();
        const Ink Beaten=Shade(Iron,.3);
        Weave(Id,6,3,Unrolled|ShutTip,.5,[&](int R,int K)
        {
            const bool Rim=K%3==0;
            const double Broad=Wide*Shape[R][1]-(Rim?0.:1.5);
            return FKnot{FMath::Lerp(Root,Tip,Shape[R][0])+Aside*((K<2?-1.:1.)*FMath::Max(0.,Broad))+Out*(Rim?-.4:Proud),Rim?Iron:Beaten};
        });
    }
    // A tongue of flame, or any other pointed thing that swells and bends on its way from Root
    // to Tip. It is broad across Out and thin along it. Its edges and its heart may differ.
    void Tongue(int Id,V Root,V Tip,V Lean,V Out,double Wide,double Thick,const Ink& Edge,const Ink& Core,int Rows=4)
    {
        if(!Ornate)return;
        const V Nodes[]={Root,(Root+Tip)*.5+Lean,Tip},Across=(Out^(Tip-Root)).GetSafeNormal();
        Weave(Id,Rows,4,ShutTip,-.2,[&](int R,int K)
        {
            const double U=Stage(R,Rows),Full=Swell(U);
            const V Arm=K%2?Out*((2-K)*Thick*Full):Across*((1-K)*Wide*Full);
            return FKnot{Curve(Nodes,U)+Arm,K%2?Blend(Core,Edge,.25+.9*U):Edge};
        });
    }
    // The front of the same thing, in relief on a face. A soft ridge runs up the middle.
    void Petal(int Id,V Root,V Tip,V Lean,V Out,double Wide,double Proud,const Ink& Tone)
    {
        if(!Ornate)return;
        const V Nodes[]={Root,(Root+Tip)*.5+Lean,Tip},Across=((Tip-Root)^Out).GetSafeNormal();
        constexpr int Rows=4;
        const Ink Low=Shade(Tone,-.2),High=Shade(Tone,.14);
        Weave(Id,Rows,2,Unrolled|ShutTip,-.2,[&](int R,int K)
        {
            const double U=Stage(R,Rows),Full=Swell(U);
            return FKnot{Curve(Nodes,U)+Across*((K-1)*Wide*Full)+Out*(K==1?Proud*Full:0.),K==1?High:Low};
        });
    }
    // A pointed leaf, the unit of the ember crest and of the maples on the screens. It swells
    // and draws in along one curve, and is lit as if it were rounded. A broad one has a keel.
    void Kite(int Id,V Foot,V Tip,double Wide,V Out,const Ink& Tone,bool Both=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Side=((Tip-Foot)^Out).GetSafeNormal();
        const bool Keel=Wide>7. && !Both;
        for(const double Face:{1.,-1.})
        {
            if(Face<0. && !Both)break;
            const int K=Mesh.P.Num();
            auto Put=[&](double U,double Across,double Proud,double Lit)
            {
                Mesh.Vertex(Kit.At(FMath::Lerp(Foot,Tip,U)+Side*(Across*Wide)+Out*(Proud*Wide)),
                    Kit.Heading.RotateVector((Out*Face+Side*(.62*Across)).GetSafeNormal()),Shade(Tone,Lit));
            };
            Put(0.,0.,0.,-.12);
            for(const double S:{-1.,1.}){Put(.22,.84*S,0.,-.08);Put(.52,.94*S,0.,-.04);}
            Put(1.,0.,0.,.06);
            // The root, two places up one edge, two up the other, the tip, and then the keel.
            static constexpr int Plain[][3]={{0,1,3},{1,2,4},{1,4,3},{2,5,4}},Ridged[][3]={{0,1,6},{0,6,3},{1,2,7},{1,7,6},{6,7,4},{6,4,3},{2,5,7},{7,5,4}};
            if(Keel){Put(.2,0.,.2,.1);Put(.54,0.,.2,.14);}
            auto Close=[&](const int (&Tri)[3])
            {
                if(Face>0.)Mesh.Tri(K+Tri[0],K+Tri[1],K+Tri[2]);
                else Mesh.Tri(K+Tri[0],K+Tri[2],K+Tri[1]);
            };
            if(Keel)for(const auto& Tri:Ridged)Close(Tri);
            else for(const auto& Tri:Plain)Close(Tri);
        }
    }
    void Ring(int Id,V Center,V Out,double Radius,double Gauge,const Ink& Tone,int Steps=18)
    {
        if(Ornate)Kit.Art(Id).Hoop(Kit.At(Center),Radius,Gauge,Tone,Steps,5,Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Out)));
    }
    void Turned(int Id,V Foot,double Lo,double Hi,double R0,double R1,const Ink& Tone,int Steps=12)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(Foot),Lo,Hi,R0,R1,Tone,Steps);
    }
    void Ball(int Id,V Center,V Size,const Ink& Tone,int Steps=8)
    {
        if(Ornate)Kit.Art(Id).Globe(Kit.At(Center),Size,Tone,Steps,Kit.Turn());
    }

    // Three tongues of fire that are also two leaves and a bud. It marks everything here. A
    // small one is an inlay. A big one is carved, and its bud stands out over the leaves.
    void Flame(int Id,V Foot,V Out,double Size,const Ink& Outer,const Ink& Inner)
    {
        if(!Ornate)return;
        const V Side=V::UpVector^Out;
        const bool Carved=Size>24.;
        for(const double S:{-1.,1.})
        {
            const V Root=Foot+Side*(S*.1*Size),Tip=Foot+Side*(S*.62*Size)+Lift(.78*Size);
            if(Carved)Petal(Id,Root,Tip,Side*(S*.07*Size)-Lift(.04*Size),Out,.2*Size,.075*Size,Outer);
            else Kite(Id,Root,Tip,.2*Size,Out,Outer);
        }
        const V Bud=Foot+Out*(Carved?.088*Size:.9)+Lift(.1*Size);
        if(Carved)
        {
            Petal(Id,Foot+Out*.4,Foot+Out*.4+Lift(1.3*Size),V::ZeroVector,Out,.27*Size,.095*Size,Outer);
            Petal(Id,Bud,Bud+Lift(.76*Size),V::ZeroVector,Out,.13*Size,.055*Size,Inner);
            return;
        }
        Kite(Id,Foot+Out*.4,Foot+Out*.4+Lift(1.3*Size),.27*Size,Out,Outer);
        Kite(Id,Bud,Bud+Lift(.76*Size),.13*Size,Out,Inner);
    }
    // The same sign in the round, for the ends and the tips of the roofs. It has two leaves
    // where it only shows a front and a back, and four where it is seen from all round.
    void Blaze(int Id,V Foot,V Out,double Size,const Ink& Outer,const Ink& Inner,int Leaves=2)
    {
        if(!Ornate)return;
        const V Side=V::UpVector^Out;
        for(int K=0;K<Leaves;++K)
        {
            const double Own=K<2?Size:.8*Size;
            const V Arm=(K<2?Side:Out)*(K%2?1.:-1.);
            Tongue(Id,Foot+Arm*(.06*Own),Foot+Arm*(.62*Own)+Lift(.8*Own),Arm*(.13*Own)-Lift(.07*Own),K<2?Out:Side,.2*Own,.12*Own,Outer,Inner);
        }
        Tongue(Id,Foot,Foot+Lift(1.3*Size),V::ZeroVector,Out,.27*Size,(Leaves>2?.27:.17)*Size,Outer,Inner,5);
    }
    // The ember in a dish of lacquer with a gilt rim.
    void Crest(int Id,V Center,V Out,double Radius)
    {
        if(!Ornate)return;
        const double Rim=1.6+.085*Radius;
        Cast(Id,Center,{{1.09*Radius,-.8,Gilt},{1.09*Radius,.6*Rim,Gilt},{1.02*Radius,Rim,Gilt},{.94*Radius,.86*Rim,Gilt},{.9*Radius,1.7,Gilt},
            {.895*Radius,1.6,Shade(Lacquer,-.35)},{.62*Radius,1.3,Lacquer},{0.,1.3,Lacquer}},Radius>30.?28:18,.4,FQuat::FindBetweenNormals(V::UpVector,Out));
        Flame(Id,Center+Out*2.-Lift(.62*Radius),Out,.92*Radius,Vermilion,Candle);
    }

    // A paper lantern on four hoops of split cane, brightest round the wick. The paper is matt.
    // It is full between the hoops and drawn in where it lies on one, and there a little less
    // light comes through. A slim ring of black lacquer holds either end. The lower one is open,
    // so the glow can be seen from below. Hook lies inside timber of the same panel, so no cord
    // starts in mid-air, and the tassel ends Cord+2.8*Radius below it.
    // A Fine one hangs in the keep. It is turned rounder, its shoulders are dipped in red, a
    // gilt band clasps either ring and a gilt bead holds the tassel. It is lit just the same.
    void Lamp(int Id,V Hook,double Cord,double Radius,bool Fine=false)
    {
        if(!Ornate)return;
        const V Middle=Hook-Lift(Cord+1.15*Radius);
        Kit.Kindle(Id,Kit.At(Middle),Radius);
        const Ink Dim(Ember.Color,.74f),Bright(Candle.Color,.74f),Black(Soot.Color,.4f),Worn=Shade(Black,.3);
        const Ink Dipped(Cinnabar.Color,.74f);
        const int Steps=Fine?26:Radius>12.?18:14;
        // From the belly to either end: how far up, how far out, and whether it lies on cane there.
        static constexpr double Barrel[][3]={{.08,.902,0.},{.2,.859,1.},{.32,.886,0.},{.48,.858,0.},{.6,.785,1.},{.76,.757,0.},{.97,.571,0.}};
        constexpr int Half=int(UE_ARRAY_COUNT(Barrel));
        TArray<FHoop> Rows;
        for(int K=0;K<2*Half;++K)
        {
            const bool Low=K<Half;
            const double* Row=Barrel[Low?Half-1-K:K-Half];
            const Ink Lit=Blend(Dim,Bright,1.-FMath::Pow(Row[0],2.6));
            Rows.Add(FHoop{Row[1]*Radius,(Low?-1.:1.)*Row[0]*Radius,Fine && Row[0]>.7?Blend(Lit,Dipped,.62):Blend(Lit,Umber,.24*Row[2])});
        }
        Cast(Id,Middle,Rows,Steps,-1.);
        // The upper ring carries a lid, and a disc of paper lies in the lower one.
        Cast(Id,Middle,{{.6*Radius,.945*Radius,Black},{.565*Radius,1.045*Radius,Worn},{0.,1.1*Radius,Black}},Steps,-1.);
        Cast(Id,Middle,{{.565*Radius,-1.045*Radius,Worn},{.6*Radius,-.945*Radius,Black}},Steps,-1.);
        Cast(Id,Middle,{{0.,-Radius,Blend(Dim,Bright,.5)},{.567*Radius,-1.035*Radius,Dim}},Steps,-1.);
        // The cord swells into a knot on the lid.
        Cast(Id,Middle,{{1.1+.09*Radius,1.06*Radius,Black},{1.1+.05*Radius,1.15*Radius,Worn},{1.1,1.22*Radius,Soot},{1.1,Cord+1.15*Radius,Soot}},6,-1.);
        Cast(Id,Middle,{{0.,-1.65*Radius,Vermilion},{.135*Radius,-1.61*Radius,Shade(Vermilion,-.2)},{.07*Radius,-1.33*Radius,Vermilion},
            {.1*Radius,-1.23*Radius,Vermilion},{.03*Radius,-.995*Radius,Vermilion}},8,-1.);
        if(!Fine)return;
        // Each band is tucked into its ring at both edges, so no gap shows behind it.
        const Ink Pale=Shade(Gilt,.14);
        Cast(Id,Middle,{{.59*Radius,.948*Radius,Gilt},{.645*Radius,.985*Radius,Pale},{.56*Radius,1.03*Radius,Gilt}},Steps,-1.);
        Cast(Id,Middle,{{.56*Radius,-1.03*Radius,Gilt},{.645*Radius,-.985*Radius,Pale},{.59*Radius,-.948*Radius,Gilt}},Steps,-1.);
        Cast(Id,Middle,{{0.,-1.215*Radius,Gilt},{.085*Radius,-1.195*Radius,Gilt},{.122*Radius,-1.147*Radius,Pale},{.085*Radius,-1.1*Radius,Gilt},
            {0.,-1.08*Radius,Gilt}},10,-1.);
    }
    // What a lamp hangs from beside a door. The arm springs from a plate on the wall, sweeps out
    // and up and turns down into a hook, 30 out from Seat and 7 up. A scroll props it from below.
    void Crook(int Id,V Seat,V Out)
    {
        if(!Ornate)return;
        const V Aside=V::UpVector^Out;
        auto Spot=[&](double X,double Z){return Seat+Out*X+Lift(Z);};
        Batten(Id,Spot(0.,-22.),Spot(0.,20.),Out,Aside,3.8,2.3,Iron,0,true);
        const V Arm[]={Spot(0.,-8.),Spot(9.,10.),Spot(23.,17.),Spot(33.4,11.5),Spot(30.4,4.2)};
        const V Scroll[]={Spot(0.,-17.),Spot(9.,-15.),Spot(12.,-3.),Spot(7.6,8.)};
        Wrought(Id,Arm,12,5,Aside,[](double U){return (2.5-1.3*U)*FMath::Sqrt(FMath::Max(0.,1.-FMath::Pow(U,9.)));});
        Wrought(Id,Scroll,6,5,Aside,[](double U){return 1.7-.5*U;});
    }

    // A tall war banner with a swallow tail. The pole stands at Foot and the cloth hangs
    // from an arm towards Across. The cloth is a ribbon, which reads its sway from UV.X.
    void Banner(int Id,V Foot,V Across,double Tall,double Long,double Wide,const Ink& Cloth)
    {
        if(!Ornate)return;
        // Both ends of the pole are out of sight, in its foot and in the finial.
        Turned(Id,Foot,0,Tall,3.8,3.4,Lacquer,12);
        Kit.Rod(Id,Foot-Across*7.+Lift(Tall-13.),Foot+Across*(Wide+9.)+Lift(Tall-13.),2.2,Soot,8);
        Cast(Id,Foot+Lift(Tall),{{4.6,-3.,Gilt},{4.6,-.6,Gilt},{3.,.6,Gilt},{6.6,4.,Gilt},{6.8,7.4,Gilt},{4.2,11.6,Gilt},{0.,16.,Gilt}},10,.5);
        auto& Mesh=Kit.Ribbon(Id);
        const V Out=Across^V::UpVector;
        // A colour changes within a finger's breadth, between two lines that lie close together.
        static constexpr double Lanes[]={0.,.085,.095,.3,.5,.7,.905,.915,1.},Falls[]={0.,.03,.037,.11,.2,.3,.4,.5,.6,.7,.8,.9,1.};
        constexpr int Rows=int(UE_ARRAY_COUNT(Falls)),Cols=int(UE_ARRAY_COUNT(Lanes));
        // The middle is cut short, which leaves two tails. Folds run down from the arm.
        auto Hang=[&](double T,double Lane,double Proud)
        {
            const double Drop=Long*T*(1.-.2*T*T*T*(1.-FMath::Abs(2.*Lane-1.))),Fold=2.4*FMath::Sqrt(FMath::Max(0.,T))*sin(7.6*Lane+2.*T);
            return Foot+Across*(5.+Wide*Lane)+Out*(7.*T*sin(4.6*T+1.6*Lane)+Fold+Proud)+Lift(Tall-16.-Drop);
        };
        auto Lit=[&](double T,double Lane)
        {
            const V N=((Hang(T,Lane+.03,0.)-Hang(T,Lane-.03,0.))^(Hang(T+.02,Lane,0.)-Hang(T-.02,Lane,0.))).GetSafeNormal();
            return Kit.Heading.RotateVector((N|Out)<0.?-N:N);
        };
        auto Sway=[](double T,double Lane){return float(1.3*T*T+.35*T*Lane);};
        const int Start=Mesh.P.Num();
        for(int I=0;I<Rows;++I)for(int J=0;J<Cols;++J)
        {
            const double T=Falls[I],Lane=Lanes[J];
            const bool Edge=J<2 || J>Cols-3 || I<2;
            Mesh.Vertex(Kit.At(Hang(T,Lane,0.)),Lit(T,Lane),Shade(Edge?Gilt:Cloth,-.16*T+.1*sin(7.6*Lane+2.*T)));
            Mesh.UV.Last().X=Sway(T,Lane);
            if(!I || !J)continue;
            const int K=Start+I*Cols+J;
            Mesh.Tri(K-Cols-1,K-Cols,K);
            Mesh.Tri(K-Cols-1,K,K-1);
        }
        // The crest rides with the cloth, once on each face. Its three leaves swell and draw in
        // like the flame on the walls, from two corners at the root to one at the tip.
        constexpr int Rise=4;
        for(const double S:{-1.,1.})for(int J=-1;J<=1;++J)
        {
            const int K=Mesh.P.Num();
            for(int N=0;N<=2*Rise;++N)
            {
                const double U=Stage(N/2,Rise),T=FMath::Lerp(.42,J?.27:.19,U),Lane=.5+J*FMath::Lerp(.03,.255,U)+(N%2?.088:-.088)*Swell(U);
                Mesh.Vertex(Kit.At(Hang(T,Lane,1.6*S)),Lit(T,Lane)*S,Shade(J?Gilt:Plaster,.1*U-.05));
                Mesh.UV.Last().X=Sway(T,Lane);
            }
            for(int N=0;N<2*Rise-1;++N)
            {
                // Corners alternate from edge to edge, and so does the way round a face.
                const bool Flip=(N%2!=0)!=(S>0.);
                Mesh.Tri(K+N,K+N+(Flip?2:1),K+N+(Flip?1:2));
            }
        }
    }

    // ---- Walls ---------------------------------------------------------------------

    // Coursed stone over one face of a wall. Each block is a card on the dark bed. Batter
    // is how far the foot leans out, where moss climbs the lowest courses.
    void Courses(int Id,const FRun& W,double Side,double U0,double U1,double Z0,double Z1,double Batter)
    {
        if(!Ornate || U1-U0<8. || Z1-Z0<8.)return;
        const int Rows=FMath::Max(1,FMath::RoundToInt32((Z1-Z0)/41.)),Count=FMath::Max(1,FMath::RoundToInt32((U1-U0)/72.));
        const double High=(Z1-Z0)/Rows,Long=(U1-U0)/Count;
        auto Proud=[&](double Z){return Side*(Skin+1.5+Batter*FMath::Square(FMath::Max(0.,1.-Z/Storey)));};
        for(int R=0;R<Rows;++R)for(int K=0;K<=Count;++K)
        {
            const double Low=Z0+High*R,Top=Low+High,Shift=R%2?.5:0.;
            const double A=FMath::Max(U0,U0+Long*(K-Shift)),B=FMath::Min(U1,U0+Long*(K+1.-Shift));
            if(B-A<7.)continue;
            const double Damp=Batter>0.?.6*FMath::Square(FMath::Max(0.,1.-Low/160.)):0.;
            Ink Foot=Stones[(K*5+R*3+Count)%4];
            Foot.Color=FMath::Lerp(Foot.Color,Moss.Color,float(Damp))*Kiln.FRandRange(.88f,1.04f);
            Ink Head=Foot;
            Head.Color=Foot.Color*1.13f;
            Fade(Id,W.At(A+1.3,Proud(Low),Low+1.2),W.At(B-1.3,Proud(Low),Low+1.2),
                 W.At(B-1.3,Proud(Top),Top-1.2),W.At(A+1.3,Proud(Top),Top-1.2),Foot,Head,W.Face()*Side);
        }
    }

    // A shallow arch of cut stones on a wall, over an opening with a level head. Each one is a
    // block of its own. Its face keeps the grain of the rock and rolls over on all sides into
    // the joint, both of its long edges bend with the arch, and no two stand out alike.
    void Voussoirs(int Id,const FRun& W,double O,double Middle,double Reach,double Spring,double Crown,double Tall,bool Inlaid=false)
    {
        if(!Ornate)return;
        const double Rise=Crown-Spring,R=(Reach*Reach+Rise*Rise)/(2.*Rise),Swing=asin(FMath::Min(1.,Reach/R));
        const double Hand=O<0.?-1.:1.;
        const V Face=W.Face()*Hand,Lit=Kit.Heading.RotateVector(Face);
        constexpr int Count=9;
        auto& Mesh=Kit.Art(Id);
        for(int K=0;K<Count;++K)
        {
            const bool Key=K==Count/2;
            const double Far=R+(Key?Tall*1.25:Tall),Proud=O+Hand*(Key?2.4:1.4*Chance(5*K+int(Tall))),Cut=Key?3.2:2.2;
            const Ink Tone=Shade(Key?Gilt:K%2?Coping:Stones[2],Key?0.:.12*Chance(11*K+int(Reach))-.06);
            // Three places along the foot of the stone and three back along its head.
            V Front[6],Aside[6];
            const int Base=Mesh.P.Num();
            for(int J=0;J<6;++J)
            {
                const bool Head=J>2;
                const int Turn=Head?4-J:J-1;
                const double Trimmed=.485-Cut*Count/(2.*R*Swing),A=Swing*((2.*K+1.+2.*Turn*Trimmed)/Count-1.);
                const V Up=W.Along()*sin(A)+Lift(cos(A)),On=W.Along()*cos(A)-Lift(sin(A));
                const double Radius=Head?Far-Cut:R+Cut;
                Front[J]=W.At(Middle+Radius*sin(A),Proud,Crown-R+Radius*cos(A));
                Aside[J]=(Up*(Head?1.:-1.)+On*Turn).GetSafeNormal();
                Mesh.Vertex(Kit.At(Front[J]),Lit,Shade(Tone,Head?.05:-.05));
            }
            const bool Flip=(((Front[1]-Front[0])^(Front[5]-Front[0]))|Face)<0.;
            auto Tri=[&](int A,int B,int D)
            {
                if(Flip)Mesh.Tri(Base+A,Base+B,Base+D);
                else Mesh.Tri(Base+A,Base+D,Base+B);
            };
            Tri(0,1,4);Tri(0,4,5);Tri(1,2,3);Tri(1,3,4);
            for(int J=0;J<6;++J)
            {
                // The joint lies on the full outline of the stone, inside the wall.
                const bool Head=J>2;
                const double A=Swing*((2.*K+1.+.97*(Head?4-J:J-1))/Count-1.),Radius=Head?Far:R;
                Mesh.Vertex(Kit.At(Front[J]),Kit.Heading.RotateVector((Face*.8+Aside[J]*.6).GetSafeNormal()),Tone);
                Mesh.Vertex(Kit.At(W.At(Middle+Radius*sin(A),O-Hand*5.2,Crown-R+Radius*cos(A))),Kit.Heading.RotateVector(Aside[J]),Shade(Tone,-.32));
            }
            for(int J=0;J<6;++J)
            {
                const int Here=6+2*J,Next=6+2*((J+1)%6);
                Tri(Here+1,Next+1,Next);
                Tri(Here+1,Next,Here);
            }
            if(!Inlaid)continue;
            // The jade line narrows as it falls away from the keystone. Each piece is
            // set into one flat face, leaving the bevel and the joint in the clear.
            const Ink Deep(0x123c40,.33f,.28f),Light(0x48afa0,.29f,.24f);
            if(Key)
            {
                const V Seat=W.At(Middle,Proud,Crown+.61*Tall);
                Stud(Id,Seat+Face*1.6,Face,13.,2.6,Deep,20);
                Cast(Id,Seat,{{10.,1.8,Gilt},{8.,3.8,Gilt},{0.,5.6,Candle}},4,.85,
                     FQuat::FindBetweenNormals(V::UpVector,Face));
                continue;
            }
            Veneer(Id,4,4,[&](int J,int N)
            {
                const double Angle=Swing*((2.*K+1.+.43*(J-2))/Count-1.);
                const V Radial=W.Along()*sin(Angle)+Lift(cos(Angle));
                const double Half=8.5-5.*FMath::Square(Angle/Swing),Offset=.5*(N-2);
                const bool Edge=!N || N==4 || !J || J==4;
                const V Seat=W.At(Middle,Proud,Crown-R)+Radial*(R+Tall*.5+Offset*Half);
                const V Along=W.Along()*cos(Angle)-Lift(sin(Angle));
                return FSpot{Seat+Face*(Edge?-.2:1.8),Face+Radial*(.6*Offset)+Along*(.12*(J-2)),Edge?Deep:N==1?Light:Bronze};
            });
        }
    }

    // Dressed stones up one jamb of the great gate, long and short by turns and in the paint of the
    // arch that stands on them. The courses of a wall are only a skin, and nothing closes their
    // ends. These go round the corner a finger proud of the skin on both sides, and a bed of
    // mortar shows in their joints. Edge is the foot of the corner. Fore is the way the wall
    // looks, and Pass is the way into the passage.
    void Quoins(int Id,V Edge,V Fore,V Pass)
    {
        if(!Ornate)return;
        constexpr int Rows=5;
        constexpr double High=Storey/8.;
        // How far the courses stand out at a height, the same on either wall.
        auto Batter=[](double Z){return 1.5+7.5*FMath::Square(1.-Z/Storey);};
        for(int Turn=0;Turn<2;++Turn)
        {
            const V Look=Turn?Pass:Fore,Aside=Turn?Fore:Pass;
            Veneer(Id,4,1,[&](int R,int N)
            {
                const double Z=Rows*High*R/4.,Out=Batter(Z)-.7;
                return FSpot{Edge+Look*Out+Aside*(N?Out:Turn?-34.:-6.)+Lift(Z),Look,Shade(Mortar,-.1)};
            });
        }
        for(int R=0;R<Rows;++R)
        {
            const bool Stretcher=R%2==0;
            const double Damp=.42*FMath::Square(FMath::Max(0.,1.-High*R/160.));
            const Ink Tone=Blend(Shade(Stretcher?Stones[2]:Coping,.1*Chance(31*R+int(Edge.X))-.04),Moss,Damp);
            Veneer(Id,5,1,[&](int J,int N)
            {
                // Out of the passage and round the corner. Each edge of the stone is eased.
                const double Z=High*(R+N)+(N?-1.:1.),Out=Batter(Z)+1.2,Inner=Stretcher?-46.:-36.,Outer=Stretcher?-15.:-26.;
                const double Ahead[]={Inner,Inner+1.5,Out-1.5,Out,Out,Out-1.8},Across[]={Out-1.8,Out,Out,Out-1.5,Outer+1.5,Outer};
                return FSpot{Edge+Fore*Ahead[J]+Pass*Across[J]+Lift(Z),J==0?Pass-Fore:J<3?Pass:J<5?Fore:Fore-Pass,Tone};
            });
        }
    }

    // Cream panels and lit paper in a vermilion frame, inked with lattice. Pieces of wall
    // round an opening are too small for that and stay plain.
    void Dress(int Id,const FRun& W,double Side,double U0,double U1,double Z0,double Z1,bool Full)
    {
        if(!Ornate)return;
        const double O=Side*Skin;
        const V Out=W.Face()*Side;
        // A rail along the wall. One that lies on the floor or under the ceiling hides that side, and
        // it shows its ends where the wall stops. Any other ends inside two stiles.
        auto Bar=[&](double A,double B,double Low,double Top,double Proud,const Ink& Tone,int Hid=0)
        {
            const double Z=(Low+Top)*.5;
            Batten(Id,W.At(A,O,Z),W.At(B,O,Z),Out,V::UpVector,(Top-Low)*.5,Proud,Tone,Hid,Hid!=0);
        };
        auto Stroke=[&](double A,double B,double Low,double Top,double Proud,const Ink& Tone)
        {
            Pane(Id,W,O+Side*Proud,A,B,Low,Top,Tone,Tone);
        };
        if(!Full)
        {
            if(Z0<1.)
            {
                Pane(Id,W,O+Side*.6,U0,U1,Z0+1.,Z1-1.,Umber,Walnut);
                Bar(U0,U1,.5,13.,3.,Lacquer,FootHid);
            }
            else Bar(U0,U1,Z1-20.,Z1-.5,4.,Vermilion,HeadHid);
            return;
        }
        Bar(U0,U1,.5,15.,3.4,Lacquer,FootHid);
        Bar(U0,U1,Z1-20.,Z1-.5,4.4,Vermilion,HeadHid);
        for(const double U:{U0+6.,U1-6.})Batten(Id,W.At(U,O,14.),W.At(U,O,Z1-19.),Out,W.Along(),6.,4.,Vermilion);
        const double A0=U0+12.,A1=U1-12.,Wide=A1-A0;
        if(Wide<40.)return;
        Pane(Id,W,O+Side*.8,A0,A1,15.,96.,Umber,Walnut);
        const int Boards=FMath::Max(1,FMath::RoundToInt32(Wide/34.));
        for(int K=1;K<Boards;++K)
        {
            const double U=FMath::Lerp(A0,A1,double(K)/Boards);
            Stroke(U-1.4,U+1.4,15.,96.,1.7,Umber);
        }
        Bar(A0-1.,A1+1.,96.,103.,3.2,Soot);
        Pane(Id,W,O+Side*.6,A0,A1,103.,190.,Lime,Plaster);
        Pane(Id,W,O+Side*.6,A0,A1,250.,Z1-20.,Plaster,Smoke);
        if(Wide<130.)
        {
            // A stem of ink bamboo on a narrow bay.
            const double Stem=(A0+A1)*.5;
            for(int K=0;K<4;++K)
            {
                const double Z=112.+K*43.;
                Stroke(Stem-1.9+K*.8,Stem+1.9+K*.8,Z,Z+40.,1.4,Soot);
                if(!K)continue;
                for(const double S:{-1.,1.})
                    Kite(Id,W.At(Stem+S*2.,O+Side*1.6,Z),W.At(Stem+S*(24.+4.*K),O+Side*1.6,Z+9.*S-7.),3.6,W.Face()*Side,K%2?Soot:Bronze);
            }
            return;
        }
        const double Middle=(A0+A1)*.5,Half=FMath::Min(Wide*.5-16.,104.);
        const double S0=Middle-Half,S1=Middle+Half;
        Pane(Id,W,O+Side*1.4,S0,S1,126.,262.,Paper,Paper);
        const int Bars=FMath::RoundToInt32(Half/17.);
        for(int K=0;K<=Bars;++K)
        {
            const double U=FMath::Lerp(S0,S1,double(K)/Bars);
            Stroke(U-1.3,U+1.3,126.,262.,2.4,Soot);
        }
        for(const double Z:{160.,194.,228.})Stroke(S0,S1,Z-1.2,Z+1.2,2.8,Soot);
        Frame(Id,W,Side,S0,S1,128.,262.,5.5,4.,Lacquer);
    }

    // The frame of an opening. It stands on the faces of the wall, lines the way through and is
    // never in it.
    void Surround(int Id,const FRun& W,const FHole& Hole,EFace Face)
    {
        if(!Ornate)return;
        const bool Stone=Face==EFace::Stone,Door=Hole.Sill<1.;
        const Ink& Timber=Stone?Lacquer:Vermilion;
        for(const double Side:{1.,-1.})
        {
            const double O=Side*Skin;
            const V Out=W.Face()*Side;
            // The foot of a stone wall comes further out than the frame. The jambs of a door lean
            // out with it, so that they still cover the ends of the courses.
            const double Lean=Stone && Door && Side>0. && W.Low<1.?4.6:0.;
            for(const double U:{Hole.From-6.5,Hole.To+6.5})
                Batten(Id,W.At(U,O,Hole.Sill+.5),W.At(U,O,Hole.Head+2.),Out,W.Along(),6.5,Stone?6.:5.,Timber,0,false,Lean);
            auto Level=[&](double Past,double Low,double Top,double Proud,const Ink& Tone,int Hid)
            {
                const double Z=(Low+Top)*.5;
                Batten(Id,W.At(Hole.From-Past,O,Z),W.At(Hole.To+Past,O,Z),Out,V::UpVector,(Top-Low)*.5,Proud,Tone,Hid,true);
            };
            Level(20.,Hole.Head+.4,Hole.Head+15.,7.,Stone?Cinnabar:Lacquer,HeadHid);
            Level(20.,Hole.Head+15.,Hole.Head+17.6,7.6,Gilt,FootHid);
            if(!Door)Level(18.,Hole.Sill-9.,Hole.Sill-.4,8.,Stone?Coping:Lacquer,0);
            else if(Stone)Voussoirs(Id,W,O+Side*3.4,(Hole.From+Hole.To)*.5,(Hole.To-Hole.From)*.5+8.,Hole.Head+20.,Hole.Head+38.,23.);
        }
        // Boards line the thickness of the wall between the two frames.
        for(const double S:{1.,-1.})
        {
            const double U=S>0.?Hole.From+.35:Hole.To-.35;
            Card(Id,W.At(U,-Skin,Hole.Sill),W.At(U,Skin,Hole.Sill),W.At(U,Skin,Hole.Head),W.At(U,-Skin,Hole.Head),Timber,W.Along()*S);
        }
        Card(Id,W.At(Hole.From,-Skin,Hole.Head-.35),W.At(Hole.To,-Skin,Hole.Head-.35),W.At(Hole.To,Skin,Hole.Head-.35),W.At(Hole.From,Skin,Hole.Head-.35),
             Timber,-V::UpVector);
        if(!Door)return;
        // A short door curtain in five leaves, above the tallest head. Each leaf fills out a
        // little toward its foot, and its corners lift.
        constexpr int Leaves=5;
        const double Wide=(Hole.To-Hole.From)/Leaves;
        for(int K=0;K<Leaves;++K)for(const double Side:{1.,-1.})
        {
            const double U=Hole.From+Wide*K,Drop=K%2?24.:28.;
            Veneer(Id,1,4,[&](int R,int N)
            {
                const double X=.5*N-1.,Full=1.-X*X;
                const Ink Tone=R?Stone?Bronze:Vermilion:Stone?Hem:Cinnabar;
                return FSpot{W.At(U+1.+(Wide-2.)*.25*N,Side*(1.+.5*(K%2)+(R?.3:2.)*Full),Hole.Head-(R?0.:Drop-2.4*X*X)),
                             W.Face()*Side+W.Along()*((R?.25:.6)*X),Shade(Tone,.1*Full-.05)};
            });
        }
    }

    // One breakable length of wall. An opening leaves a pier on each side, a lintel and
    // perhaps a sill. Each of those is solid, and the art is cut to the same pieces.
    int Wall(EPart Kind,const FRun& W,EFace Face,const FHole& Hole=FHole(),double Tall=Storey)
    {
        const int Id=Kit.Panel(Kind);
        const bool Rooted=W.Low<1.;
        auto Piece=[&](double U0,double U1,double Z0,double Z1)
        {
            if(U1-U0<1. || Z1-Z0<1.)return;
            const double Sunk=Rooted && Z0<1.?20.:0.;
            Mass(Id,W.At(U0,-Skin,Z0-Sunk),W.At(U1,Skin,Z1),Face==EFace::Stone?Mortar:Plaster);
            for(const double Side:{1.,-1.})
            {
                if(Face==EFace::Stone)Courses(Id,W,Side,U0,U1,Z0,Z1,Rooted && Side>0.?7.5:0.);
                else Dress(Id,W,Side,U0,U1,Z0,Z1,Z0<1. && Z1>Tall-1.);
            }
        };
        if(Hole.Open())
        {
            Piece(W.From,Hole.From,0.,Tall);
            Piece(Hole.To,W.To,0.,Tall);
            Piece(Hole.From,Hole.To,0.,Hole.Sill);
            Piece(Hole.From,Hole.To,Hole.Head,Tall);
            Surround(Id,W,Hole,Face);
        }
        else Piece(W.From,W.To,0.,Tall);
        if(Face==EFace::Stone)
            Trim(Id,W.At(W.From,-Skin-4.,Tall-15.),W.At(W.To,Skin+5.,Tall-.5),Coping);
        return Id;
    }

    // Closed boards under a broad handrail. They cover a crouched body to the eyes, and a
    // standing aim clears them.
    void Rail(int Id,const FRun& W,double Deep=8.,double Tall=95.,bool GateFace=false)
    {
        Mass(Id,W.At(W.From,-Deep,0.),W.At(W.To,Deep,Tall),Vermilion);
        if(!Ornate)return;
        Batten(Id,W.At(W.From,0.,Tall-7.),W.At(W.To,0.,Tall-7.),V::UpVector,W.Face(),Deep+3.,7.4,Lacquer,0,true);
        Trim(Id,W.At(W.From,-Deep-1.6,.4),W.At(W.To,Deep+1.6,11.),Lacquer);
        const int Bays=FMath::Max(1,FMath::RoundToInt32((W.To-W.From)/108.));
        for(int K=0;K<=Bays;++K)
        {
            const double U=FMath::Lerp(W.From+6.,W.To-6.,double(K)/Bays),Next=FMath::Lerp(W.From+6.,W.To-6.,(K+1.)/Bays);
            Trim(Id,W.At(U-6.,-Deep-2.6,1.),W.At(U+6.,Deep+2.6,Tall+5.),Cinnabar);
            Trim(Id,W.At(U-4.,-4.,Tall+5.),W.At(U+4.,4.,Tall+9.),Gilt);
            if(K==Bays || Next-U<34.)continue;
            for(const double Side:{1.,-1.})
            {
                if(GateFace && Side>0.)continue; // One carving spans all three bays here.
                const double O=Side*(Deep+.8),Middle=(U+Next)*.5;
                Pane(Id,W,O,U+11.,Next-11.,19.,Tall-15.,Lime,Plaster);
                for(const double S:{-1.,1.})
                    Kite(Id,W.At(Middle+S*2.,O+Side*.7,27.),W.At(Middle+S*17.,O+Side*.7,Tall-32.),5.,W.Face()*Side,Soot);
                Kite(Id,W.At(Middle,O+Side*.9,25.),W.At(Middle,O+Side*.9,Tall-20.),6.5,W.Face()*Side,K%2?Cinnabar:Vermilion);
            }
        }
    }
    // Standing shields on a rail. An archer steps out from behind one to shoot.
    void Shields(int Id,const FRun& W,int Count,double Broad,double Tall=95.)
    {
        for(int K=0;K<Count;++K)
        {
            const double U=FMath::Lerp(W.From,W.To,(K+.5)/Count),Top=156.;
            Mass(Id,W.At(U-Broad*.5,-6.,Tall),W.At(U+Broad*.5,6.,Top),Lacquer);
            if(!Ornate)continue;
            Trim(Id,W.At(U-Broad*.5-3.,-8.,Top-7.),W.At(U+Broad*.5+3.,8.,Top+1.),Soot);
            for(const double Side:{1.,-1.})
            {
                Pane(Id,W,Side*6.8,U-Broad*.5+5.,U+Broad*.5-5.,Tall+5.,Top-9.,Cinnabar,Vermilion);
                Flame(Id,W.At(U,Side*7.6,Tall+9.),W.Face()*Side,27.,Gilt,Candle);
            }
        }
    }

    // ---- Floors, posts and flights ---------------------------------------------------

    // A rectangle of floor, 20 thick. An L-shaped panel is two of them.
    void Lay(int Id,double X0,double X1,double Y0,double Y1,double Top,ETread Tread)
    {
        const double A=FMath::Min(Y0,Y1),B=FMath::Max(Y0,Y1);
        const bool Stone=Tread==ETread::Flags;
        Mass(Id,V(X0,A,Top-20.),V(X1,B,Top),Stone?Mortar:Umber);
        if(!Ornate)return;
        const V Up=V::UpVector;
        auto Tile=[&](double U0,double U1,double W0,double W1,double Raise,const Ink& Tone)
        {
            const double Z=Top+Raise;
            Card(Id,V(U0,W0,Z),V(U1,W0,Z),V(U1,W1,Z),V(U0,W1,Z),Tone,Up);
        };
        auto Worn=[&](const Ink& Tone,float Low,float High)
        {
            Ink Mixed=Tone;
            Mixed.Color=Tone.Color*Kiln.FRandRange(Low,High);
            return Mixed;
        };
        if(Tread==ETread::Boards)
        {
            const bool Lengthwise=X1-X0>B-A;
            const double From=Lengthwise?A:X0,To=Lengthwise?B:X1;
            const int Count=FMath::Max(1,FMath::RoundToInt32((To-From)/32.));
            for(int K=0;K<Count;++K)
            {
                const double P=FMath::Lerp(From,To,double(K)/Count)+.8,Q=FMath::Lerp(From,To,(K+1.)/Count)-.8;
                const Ink Board=Worn(K%4==1?Walnut:Honey,.8f,1.02f);
                if(Lengthwise)Tile(X0,X1,P,Q,.4,Board);
                else Tile(P,Q,A,B,.4,Board);
            }
        }
        else
        {
            const double Going=Stone?88.:92.,Broad=Stone?112.:184.;
            const int Rows=FMath::Max(1,FMath::RoundToInt32((X1-X0)/Going)),Count=FMath::Max(1,FMath::RoundToInt32((B-A)/Broad));
            const double Deep=(X1-X0)/Rows,Long=(B-A)/Count;
            for(int R=0;R<Rows;++R)for(int K=0;K<=Count;++K)
            {
                const double Shift=R%2?.5:0.,P=FMath::Max(A,A+Long*(K-Shift)),Q=FMath::Min(B,A+Long*(K+1.-Shift));
                if(Q-P<8.)continue;
                const double Near=X0+Deep*R,Far=Near+Deep;
                Tile(Near+1.3,Far-1.3,P+1.3,Q-1.3,.4,Worn(Stone?((K+R)%3?Coping:Stones[2]):Straw,.88f,1.03f));
                if(Stone)continue;
                for(const double U:{Near+1.3,Far-6.3})Tile(U,U+5.,P+1.3,Q-1.3,.8,Hem);
            }
        }
        // A pale underside keeps the storey below from going black.
        const double Under=Top-20.4;
        Card(Id,V(X0+1.,A+1.,Under),V(X1-1.,A+1.,Under),V(X1-1.,B-1.,Under),V(X0+1.,B-1.,Under),Stone?Lime:Honey,-Up);
        const int Joists=FMath::Max(1,FMath::RoundToInt32((X1-X0)/130.));
        for(int K=0;K<Joists;++K)
        {
            const double X=FMath::Lerp(X0,X1,(K+.5)/Joists);
            Trim(Id,V(X-7.,A+2.,Top-33.),V(X+7.,B-2.,Top-19.5),Stone?Umber:Cinnabar);
        }
    }
    int Floor(double X0,double X1,double Y0,double Y1,double Top,ETread Tread,std::initializer_list<int> On)
    {
        const int Id=Kit.Panel(EPart::Floor);
        Lay(Id,X0,X1,Y0,Y1,Top,Tread);
        Rest(Id,On);
        return Id;
    }

    // Squared timber on a stone shoe, with a gilt collar under its head.
    void Post(int Id,double X,double Y,double Low,double High,double Girth,const Ink& Tone,bool Shod=false)
    {
        Mass(Id,V(X-Girth,Y-Girth,Low<1.?Low-20.:Low),V(X+Girth,Y+Girth,High),Tone);
        if(Shod)Trim(Id,V(X-Girth-6.,Y-Girth-6.,Low-2.),V(X+Girth+6.,Y+Girth+6.,Low+24.),Coping);
        Trim(Id,V(X-Girth-1.6,Y-Girth-1.6,High-47.),V(X+Girth+1.6,Y+Girth+1.6,High-41.),Gilt);
        Trim(Id,V(X-Girth-5.,Y-Girth-5.,High-13.),V(X+Girth+5.,Y+Girth+5.,High-.6),Lacquer);
    }
    // Two or three posts across X under one beam. It carries a roof or a floor.
    int Portal(double Y,std::initializer_list<double> Feet,double Girth,double Low,double Head,double Top,std::initializer_list<int> On)
    {
        const int Id=Kit.Panel(EPart::Timber);
        for(const double X:Feet)Post(Id,X,Y,Low,Head,Girth,Vermilion);
        const double First=*Feet.begin(),Last=*(Feet.end()-1);
        Mass(Id,V(First-Girth-14.,Y-10.,Head),V(Last+Girth+14.,Y+10.,Top),Lacquer);
        if(Ornate)for(const double X:Feet)for(const double S:{-1.,1.})
        {
            if(X+S*50.<First || X+S*50.>Last)continue;
            Knee(Id,V(X+S*(Girth-2.),Y,Head-46.),V(X+S*50.,Y,Head+2.),V(X+S*(Girth-2.),Y,Head+2.),5.,6.,Cinnabar);
        }
        Rest(Id,On);
        return Id;
    }

    // Stone courses on the side of a flight, below a line that climbs with it. Side is the
    // way from the middle of the flight out to that face. Sense is -1 for one that looks in.
    void Fill(int Id,V Foot,V Ahead,V Side,double Above,double Sense=1.)
    {
        if(!Ornate)return;
        constexpr double Grade=Deck/Climb;
        auto Spot=[&](double U,double Z){return Foot+Ahead*U+Side+Lift(Z);};
        for(int R=0;R<10;++R)
        {
            const double Low=R*41.,Top=Low+41.,Near=FMath::Max(0.,(Low-Above)/Grade),Next=FMath::Max(0.,(Top-Above)/Grade);
            if(Next>Climb-24.)break;
            const int Count=FMath::Max(1,FMath::RoundToInt32((Climb-Next)/72.));
            for(int K=0;K<Count;++K)
            {
                const double P=FMath::Lerp(Next,Climb,double(K)/Count),Q=FMath::Lerp(Next,Climb,(K+1.)/Count)-1.3;
                Ink Cut=Stones[(K*5+R*3)%4];
                Cut.Color=FMath::Lerp(Cut.Color,Moss.Color,R?0.f:.35f)*Kiln.FRandRange(.88f,1.06f);
                Card(Id,Spot(K?P+1.3:Near,Low+1.),Spot(Q,Low+1.),Spot(Q,Top-1.),Spot(P+1.3,Top-1.),Cut,Side*Sense);
            }
        }
    }
    // A flight in the open, filled down to the earth with stone. The upper end of the fill
    // reaches 164 on past the head of the stair, inside whatever the stair climbs to.
    int Flight(V Foot,double Turn,double Width)
    {
        const int Id=Kit.Stairs(Foot,Turn,Climb,Deck,Width,Coping,Lacquer);
        const FQuat Level(V::UpVector,Turn),Pitch=Level*FQuat(V::RightVector,-atan2(Deck,Climb));
        const V Ahead=Level.GetAxisX();
        const double Long=FMath::Sqrt(Climb*Climb+Deck*Deck);
        Kit.Solid(Id,Foot+Ahead*(Climb*.5)+Lift(Deck*.5)-Pitch.GetAxisZ()*159.,V(Long*.5,Width*.5-6.,144.),Mortar,Pitch);
        for(const double S:{-1.,1.})Fill(Id,Foot,Ahead,Level.GetAxisY()*(S*(Width*.5-4.4)),-34.);
        return Id;
    }

    // ---- Roofs -----------------------------------------------------------------------

    // The round end of a cover tile, or the head of a nail: a thick rim, and a boss that
    // swells out of it.
    void Stud(int Id,V Center,V Out,double Radius,double Proud,const Ink& Tone,int Sides=8)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Side=(Out^V(.31,.17,.94)).GetSafeNormal(),Over=Out^Side;
        const int K=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Center+Out*Proud),Kit.Heading.RotateVector(Out),Shade(Tone,.12));
        for(int J=0;J<Sides;++J)
        {
            const double A=Tau*J/Sides;
            const V Arm=Side*cos(A)+Over*sin(A);
            Mesh.Vertex(Kit.At(Center+Arm*Radius),Kit.Heading.RotateVector((Arm*.8+Out*.6).GetSafeNormal()),Tone);
            Mesh.Vertex(Kit.At(Center+Arm*(.96*Radius)-Out*(.3*Radius)),Kit.Heading.RotateVector(Arm),Shade(Tone,-.25));
        }
        for(int J=0;J<Sides;++J)
        {
            const int Here=K+1+2*J,Next=K+1+2*((J+1)%Sides);
            Mesh.Tri(K,Next,Here);
            Mesh.Tri(Here+1,Next,Next+1);
            Mesh.Tri(Here+1,Here,Next);
        }
    }

    // Black jade tile with round cover ribs, between two shares of a slope. Soffit is how
    // far down the slope its underside comes into view. The boards and the rafters under it
    // sag and sweep up with the tiles, so they never show through them. Eaves that come close
    // to a fighter are cut finest. The first bit of Fine rounds the ribs and moulds their ends.
    // The second hangs flying rafters, the third gilds the hips of the gate tower's little roof.
    // None of these take anything from the kiln.
    void Tiles(int Id,const FSlope& E,double T0,double T1,int Lanes,int Rows,double Soffit,int Fine=0)
    {
        if(!Ornate)return;
        const double Lip=E.Head.Z-E.Drop;
        const bool Lapped=Lip<1000.;
        const int Round=(Fine&1)?(Lip<700.?8:6):(Lip<700.?4:3),Bends=Rows>3?3:2;
        const int Batch=FMath::RoundToInt32(E.Head.X+2.*E.Head.Y+3.*E.Head.Z+1000.*T0);
        auto Glaze=[&](double U,double Lit){return Ink(FMath::Lerp(Jet,Jade,float(.1+.9*U*U))*float(Lit),.36f,.16f);};
        auto Place=[&](double J){return FMath::Lerp(T0,T1,J/Lanes);};
        for(int J=0;J<Lanes;++J)
        {
            const double Middle=Place(J+.5);
            double Fired[8]={};
            for(int K=0;K<Rows;++K)Fired[K]=Kiln.FRandRange(.84f,1.12f);
            // One pan to a course. It hangs between the ribs, is darkest where the one above
            // lies on it, and rolls over its own lip. The next one is lit as the other side of a
            // trough, so the two must never share an edge. Both stop out of sight, under the rib
            // between them.
            Veneer(Id,2*Rows-1,2,[&](int R,int N)
            {
                const int Low=R%2;
                const double X=.84*(N-1),Side=FMath::Abs(X),T=Place(J+.5+.5*X),U=double(R/2+Low)/Rows;
                return FSpot{E.At(T,U,(Low?7.:2.)-3.6*(1.-Side)),E.Facing(T,U)-E.Along*(.34*X)+E.Out*(Low?.5:-.12),
                             Glaze(U,Fired[R/2]*(Low?1.2:.62)*(1.06-.2*Side))};
            });
            // The lowest course ends in a pale apron that is bowed like the pan above it. Behind
            // the ends of the ribs its light comes back to the middle, where it meets the next one.
            Veneer(Id,1,4,[&](int R,int N)
            {
                const double X=.5*N-1.;
                return FSpot{E.At(Place(J+.25*N),1.,R?-2.6-6.4*(1.-X*X):7.-3.6*(1.-FMath::Abs(X)))+E.Out*(R?1.4:.1),
                             E.Out+E.Along*(N%4?.3*X:0.)+Lift(R?-.15:.8),Shade(Ink(Rime,.4f,.1f),R?-.14:.06)};
            });
            // The plaster is laid in short flat panels, which keep its grain. They are lit as one
            // curve.
            for(int K=0;K<Bends;++K)Veneer(Id,1,1,[&](int R,int N)
            {
                const double Share=double(K+R)/Bends,T=Place(J+N),U=FMath::Lerp(Soffit,1.,Share);
                return FSpot{E.At(T,U,-16.),-E.Facing(T,U),Blend(Lime,Plaster,Share)};
            });
            // A rafter with its lower edges rubbed round.
            Veneer(Id,Bends,3,[&](int R,int N)
            {
                const double U=FMath::Lerp(Soffit,.97,double(R)/Bends),X=N<2?-1.:1.;
                const bool Under=N==1 || N==2;
                return FSpot{E.At(Middle,U,Under?-24.4:-15.)+E.Along*(X*(Under?3.2:4.)),
                             E.Along*(Under?.6*X:X)-(Under?E.Facing(Middle,U):V::ZeroVector),Shade(Cinnabar,Under?.08:-.08)};
            });
            const V Butt0=E.At(Middle,.97,-15.),Butt1=E.At(Middle,.97,-24.4);
            Card(Id,Butt0-E.Along*4.,Butt0+E.Along*4.,Butt1+E.Along*3.2,Butt1-E.Along*3.2,Cinnabar,E.Out);
        }
        // The eaves board runs on from lane to lane and covers the edge of the plaster. Each row
        // is its height, how far it stands out, how much it looks up, and its light. At either end
        // of the slope it is mitred, so it closes the corner with the board of the next one.
        static constexpr double Board[][4]={{-1.5,-.4,.9,.1},{-4.5,.7,.1,.04},{-14.,.7,-.1,-.04},{-16.8,.2,-.9,-.22}};
        Veneer(Id,Lanes,3,[&](int J,int N)
        {
            const double* Row=Board[N];
            const double T=Place(J),Mitre=T<.001?-1.:T>.999?1.:0.;
            return FSpot{E.At(T,1.,Row[0])+(E.Out+E.Along*Mitre)*Row[1],E.Out+Lift(Row[2]),Shade(Vermilion,Row[3])};
        });
        for(int J=0;J<=Lanes;++J)
        {
            // Half round cover tiles. Each is widest at its foot, where it laps the next. Both of
            // their sides go down past the pans, so there is no gap to look in under them.
            const double T=Place(J);
            Veneer(Id,Lapped?2*Rows-1:Rows,Round,[&](int R,int N)
            {
                const bool Foot=Lapped && R%2;
                const double U=double(Lapped?(R+1)/2:R)/Rows,A=UE_DOUBLE_PI*N/Round,Girth=Foot?1.06:Lapped?.9:1.;
                // On the keep no two cover tiles came out of the fire quite alike. That is told by
                // where each lies, and the kiln is not asked.
                const double Baked=(Fine&1)?.94+.12*Chance(Batch+97*J+(Lapped?R/2:R)):1.;
                const Ink Enamel=(Fine&4) && (!J || J==Lanes)
                    ? Shade(Gilt,-.42+.42*sin(A)+.12*U)
                    : Glaze(.3+.7*U,Baked*1.15*(Foot?1.1:Lapped?.76:1.)*(.78+.3*sin(A)));
                return FSpot{E.At(T,U,N%Round?2.+14.5*Girth*sin(A):-1.)-E.Along*(7.4*Girth*cos(A)),
                             E.Facing(T,U)*(.52*sin(A))-E.Along*cos(A)+E.Out*(Foot?.2:0.),
                             Enamel};
            });
            if(Fine&1)Roundel(Id,E.At(T,1.,8.)+E.Out*1.5,E.Out,9.5,3.4,J%2?Gilt:Bronze,Round>6?16:12);
            else Stud(Id,E.At(T,1.,8.)+E.Out*1.5,E.Out,9.5,3.,J%2?Gilt:Bronze,Round>3?10:8);
        }
        if(Fine&2)Flying(Id,E,T0,T1,Lanes,Soffit);
    }

    // The plate under those tiles, through the middle of their sag. It is square, so at a
    // hip it keeps to the shorter edge and leaves the corner to a plate of its own. Panels
    // that meet along a slope share the line between them.
    void Plate(int Id,const FSlope& E,double T0,double T1)
    {
        auto Edge=[&](double T)
        {
            const double High=E.S(T,0.),Low=E.S(T,1.);
            return T<.001?FMath::Max(High,Low):T>.999?FMath::Min(High,Low):(High+Low)*.5;
        };
        const double S0=Edge(T0),S1=Edge(T1),Dip=E.Fall(.5)-.5*E.Drop;
        const V Top=E.Head+E.Along*((S0+S1)*.5),Lip=Top+E.Out*E.Run-Lift(E.Drop);
        const FQuat Q=Lie(Lip-Top);
        Kit.Block(Id,(Top+Lip)*.5+Lift(4.-.5*Dip)-Q.GetAxisZ()*8.,V((Lip-Top).Size()*.5,(S1-S0)*.5,8.),Q);
    }
    int Eave(const FSlope& E,double T0,double T1,int Lanes,int Rows,double Soffit,std::initializer_list<int> On,int Fine=0)
    {
        const int Id=Kit.Panel(EPart::Roof);
        Plate(Id,E,T0,T1);
        Tiles(Id,E,T0,T1,Lanes,Rows,Soffit,Fine);
        Rest(Id,On);
        return Id;
    }
    // Closes the corner between two slopes. The plate stops short of the tip, because its
    // square end would stick out beyond the tiles there.
    void Hip(int Id,const FSlope& E,bool AtB,double Wide,int Fine=0)
    {
        const double T=AtB?1.:0.;
        const V Top=E.At(T,0.),Tip=E.At(T,1.),Down=(Tip-Top).GetSafeNormal(),End=Tip-Down*(Wide*.7);
        const FQuat Q=Lie(Down);
        Kit.Block(Id,(Top+End)*.5-Q.GetAxisZ()*9.,V((End-Top).Size()*.5,Wide,8.),Q);
        if(!Ornate)return;
        // The keep has the same plate under a joint that is thrown finer. Above one it is stepped.
        if(Fine)
        {
            Arris(Id,E,AtB,1.,Fine>1);
            return;
        }
        // Five great cover tiles lap down the joint, and the first begins inside the ridge or the
        // wall above. The last one rears up past the corner and is closed with a gilt face, and
        // the ember stands on its neck.
        const V Away=V(Down.X,Down.Y,0).GetSafeNormal(),Side=V::UpVector^Away;
        auto Spine=[&](double U){return E.At(T,U,11.+12.*Soft(.84,1.08,U));};
        constexpr int Laps=5;
        constexpr double End0=1.075;
        static constexpr double Shape[][2]={{11.,-10.},{9.8,1.5},{6.3,8.},{0.,10.4}};
        const Ink Tone(Jade*.55f,.4f,.15f);
        Weave(Id,2*Laps+1,6,Unrolled,.2,[&](int R,int K)
        {
            const bool Bend=R>=2*Laps,Foot=R%2!=0;
            const double U=Bend?Foot?End0:1.035:R?double((R+1)/2)/Laps:-.04,Girth=Bend?Foot?.92:1.04:Foot?1.08:.93;
            const double* Row=Shape[K<4?K:6-K];
            return FKnot{Spine(U)+Side*((K<4?1.:-1.)*Girth*Row[0])+Lift(Girth*Row[1]),Shade(Tone,(Foot || Bend?.22:-.28)+.02*Row[1])};
        });
        const V Run=(Spine(End0)-Spine(End0-.03)).GetSafeNormal();
        Stud(Id,Spine(End0)+Run*.6,Run,10.4,4.2,Gilt,12);
        Blaze(Id,Spine(1.)+Lift(8.),Side,26.,Gilt,Gilt);
    }
    // A gilt jewel on a collar. Whatever burns on a roof is seated in one.
    void Jewel(int Id,V Center,double Radius,int Steps=14)
    {
        if(!Ornate)return;
        static constexpr double Shape[][2]={{.5,-1.12},{.78,-1.},{.6,-.84},{.9,-.5},{1.,-.05},{.93,.4},{.68,.78},{.34,1.},{0.,1.07}};
        TArray<FHoop> Rows;
        for(const auto& Row:Shape)Rows.Add(FHoop{Row[0]*Radius,Row[1]*Radius,Shade(Gilt,.12*Row[1])});
        Cast(Id,Center,Rows,Steps,.3);
    }
    // The spine of a roof in one moulding: a black foot, a gilt string and a round jade cap.
    // The string and the lower lip of the cap keep their arrises, each struck off in one narrow
    // bevel. From there the light runs on over the cap in one piece. It only breaks in the two
    // corners under the string and under the cap. A flame stands on each end.
    void Ridge(int Id,V A,V B,double Size,bool Flames=true)
    {
        if(!Ornate)return;
        const Ink Black(Jet*1.4f,.4f,.15f),Cap(Jade,.4f,.15f);
        TArray<FRim> Rim;
        // Half of it, from the foot to the crown. The other half is its mirror image.
        const FRim Half[]={{.5,-.7,Black},{.46,.1,Black},{.563,.145,Shade(Gilt,-.12)},{.585,.173,Gilt},{.585,.291,Gilt},{.563,.318,Shade(Gilt,.12)},{.465,.352,Gilt},
            {.455,.364,Black},{.455,.552,Black},{.62,.604,Shade(Cap,-.25)},{.648,.632,Shade(Cap,-.1)},{.657,.7,Cap},{.6,.795,Shade(Cap,.1)},{.455,.888,Shade(Cap,.2)},
            {.25,.948,Shade(Cap,.3)},{0.,.97,Shade(Cap,.35)}};
        constexpr int Last=int(UE_ARRAY_COUNT(Half))-1;
        for(int K=0;K<2*Last+1;++K)
        {
            const FRim& Spot=Half[K<=Last?K:2*Last-K];
            Rim.Add(FRim{(K<=Last?1.:-1.)*Spot.X*Size,Spot.Y*Size,Spot.Tone});
        }
        Mould(Id,[&](double U){return FMath::Lerp(A,B,U);},1,V::UpVector,Rim);
        const V Out=(V::UpVector^(B-A)).GetSafeNormal();
        if(Flames)for(const V& End:{A,B})
        {
            Jewel(Id,End+Lift(Size*1.1),Size*.62,12);
            Blaze(Id,End+Lift(Size*1.55),Out,Size*1.6,Vermilion,Ember);
        }
    }
    // The finial of a tower: a flared foot, two jewels on one stem, and the ember, which
    // burns to all sides.
    void Spire(int Id,V Peak,double Girth,double Size)
    {
        if(!Ornate)return;
        static constexpr double Shape[][2]={{1.5,-.82},{1.44,0.},{1.02,.5},{.6,.62},{.34,.72},{.72,.9},{.96,1.2},{1.,1.55},{.86,1.98},{.5,2.28},{.26,2.44},{.24,2.66},
            {.47,2.8},{.65,3.08},{.64,3.4},{.46,3.74},{.21,3.9},{.2,4.3},{.42,4.44},{.5,4.56},{.32,4.7},{0.,4.74}};
        TArray<FHoop> Rows;
        for(const auto& Row:Shape)Rows.Add(FHoop{Row[0]*Girth,Row[1]*Girth,Shade(Gilt,Row[0]<.4?-.15:.06)});
        Cast(Id,Peak,Rows,14,.3);
        Blaze(Id,Peak+Lift(4.55*Girth),V(1,0,0),Size,Vermilion,Ember,4);
    }

    // ---- The roofs of the keep ---------------------------------------------------------
    //
    // Everything from here to the flight rail is ornament on panels that the keep already has.
    // It adds no panel, no collider, no lamp and no draw from the kiln.

    // The end of a cover tile as the potter moulds it for a great roof: a boss that stands in a
    // hollow, inside a raised rim that rolls over to the back. It closes on one point in the
    // middle, and its last side meets its first.
    void Roundel(int Id,V Center,V Out,double Radius,double Proud,const Ink& Tone,int Sides)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Side=(Out^V(.31,.17,.94)).GetSafeNormal(),Over=Out^Side;
        const int K=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Center+Out*Proud),Kit.Heading.RotateVector(Out),Shade(Tone,.16));
        // Out from the middle and out of the face, in shares of the radius and of the boss. Then
        // how far the light leans outward there, and the light itself.
        static constexpr double Rings[][4]={{.44,.3,.75,-.02},{.6,.16,0.,-.26},{.82,.62,.5,.1}};
        for(int J=0;J<Sides;++J)
        {
            const double A=Tau*J/Sides;
            const V Arm=Side*cos(A)+Over*sin(A);
            for(const auto& Row:Rings)
                Mesh.Vertex(Kit.At(Center+Arm*(Row[0]*Radius)+Out*(Row[1]*Proud)),Kit.Heading.RotateVector((Out+Arm*Row[2]).GetSafeNormal()),Shade(Tone,Row[3]));
            Mesh.Vertex(Kit.At(Center+Arm*(.98*Radius)-Out*(.3*Radius)),Kit.Heading.RotateVector(Arm),Shade(Tone,-.28));
        }
        for(int J=0;J<Sides;++J)
        {
            const int Here=K+1+4*J,Next=K+1+4*((J+1)%Sides);
            Mesh.Tri(K,Next,Here);
            for(int Band=0;Band<3;++Band)
            {
                Mesh.Tri(Here+Band+1,Next+Band,Next+Band+1);
                Mesh.Tri(Here+Band+1,Here+Band,Next+Band);
            }
        }
    }

    // The second tier of an eave. A purlin hangs under the rafters, well out from the wall, and
    // from it two slim flying rafters to a lane run on to the lip, between the old ones. Their
    // ends are capped in gilt. The purlin runs a hand past a corner, so that it laps the one of
    // the next slope, and it is never as low as the eaves board. One that runs along Y hangs a
    // finger higher than one along X, so where two of them cross no faces share a plane. Its
    // underside is Slung(E)-5 under the tiles.
    static double Slung(const FSlope& E){return FMath::Abs(E.Out.X)>.5?-27.:-27.6;}
    void Flying(int Id,const FSlope& E,double T0,double T1,int Lanes,double Soffit)
    {
        if(!Ornate)return;
        const double Share=FMath::Max(.6,Soffit+.2);
        const double Past=5.5/FMath::Max(1.,FMath::Abs(E.S(1.,Share)-E.S(0.,Share)));
        const double From=T0<.001?T0-Past:T0,To=T1>.999?T1+Past:T1;
        Mould(Id,[&](double U){return E.At(FMath::Lerp(From,To,U),Share,Slung(E));},Lanes,V::UpVector,Plank(5.,5.,Lacquer));
        for(int J=0;J<Lanes;++J)for(const double Place:{.25,.75})
        {
            const double T=FMath::Lerp(T0,T1,(J+Place)/Lanes);
            Veneer(Id,2,3,[&](int R,int N)
            {
                const double U=FMath::Lerp(Share,.985,.5*R),X=N<2?-1.:1.;
                const bool Under=N==1 || N==2;
                return FSpot{E.At(T,U,Under?-23.:-12.)+E.Along*(X*(Under?2.3:3.)),
                             E.Along*(Under?.6*X:X)-(Under?E.Facing(T,U):V::ZeroVector),Shade(Vermilion,Under?.1:-.06)};
            });
            // The butt shows under the eaves board, and the other end stands on the purlin.
            for(const double U:{Share,.985})
            {
                const V High=E.At(T,U,-12.),Low=E.At(T,U,-23.);
                Card(Id,High-E.Along*3.,High+E.Along*3.,Low+E.Along*2.3,Low-E.Along*2.3,U>.9?Gilt:Shade(Vermilion,-.2),U>.9?E.Out:-E.Out);
            }
        }
    }

    // The joint between two slopes of the keep, without its plate. The great tiles are thrown
    // round and lap as before. Where it is Stepped a slimmer course lies on the upper part of
    // them. It rises out of the joint below the eave above and stops short behind a boss of its
    // own, as the ridges of a castle step down. The last tile rears up past the corner behind a
    // moulded face, and the ember on its neck is seen from all round. Scale is for a small roof.
    void Arris(int Id,const FSlope& E,bool AtB,double Scale,bool Stepped)
    {
        if(!Ornate)return;
        const double T=AtB?1.:0.;
        const V Top=E.At(T,0.),Tip=E.At(T,1.),Down=(Tip-Top).GetSafeNormal();
        const V Away=V(Down.X,Down.Y,0).GetSafeNormal(),Side=V::UpVector^Away;
        auto Spine=[&](double U){return E.At(T,U,Scale*(11.+12.*Soft(.84,1.08,U)));};
        constexpr int Laps=5;
        constexpr double End0=1.075,Stop=.6;
        // Half of the section of a tile, from its edge to its crown, and the same of the course on it.
        static constexpr double Shape[][2]={{11.,-10.},{10.7,-2.6},{9.6,3.},{7.3,7.2},{4.,9.7},{0.,10.6}};
        static constexpr double Upper[][2]={{6.4,6.6},{5.8,11.6},{3.5,15.},{0.,16.2}};
        const Ink Tone(Jade*.55f,.4f,.15f);
        Weave(Id,2*Laps+1,10,Unrolled,.2,[&](int R,int K)
        {
            const bool Bend=R>=2*Laps,Foot=R%2!=0;
            const double U=Bend?Foot?End0:1.035:R?double((R+1)/2)/Laps:-.04,Girth=Scale*(Bend?Foot?.92:1.04:Foot?1.08:.93);
            const double* Row=Shape[K<6?K:10-K];
            return FKnot{Spine(U)+Side*((K<6?1.:-1.)*Girth*Row[0])+Lift(Girth*Row[1]),Shade(Tone,(Foot || Bend?.22:-.28)+.02*Row[1])};
        });
        const V Run=(Spine(End0)-Spine(End0-.03)).GetSafeNormal();
        Roundel(Id,Spine(End0)+Run*.6,Run,10.6*Scale,4.2*Scale,Gilt,16);
        Pyre(Id,Spine(1.)+Lift(8.*Scale),Side,(Stepped?31.:26.)*Scale,Gilt,Shade(Gilt,.2));
        if(!Stepped)return;
        // Its first row lies inside the tiles below, and from there it swells to its full section.
        Weave(Id,5,6,Unrolled,.2,[&](int R,int K)
        {
            const double U=FMath::Lerp(.13,Stop,R/5.),Full=R?1.:0.;
            const double* Row=Upper[K<4?K:6-K];
            return FKnot{Spine(U)+Side*((K<4?1.:-1.)*Scale*Row[0]*(.6+.4*Full))+Lift(Scale*FMath::Lerp(6.,Row[1],Full)),Shade(Tone,.04*(Row[1]-11.))};
        });
        const V Fall=(Spine(Stop)-Spine(Stop-.03)).GetSafeNormal();
        Roundel(Id,Spine(Stop)+Lift(11.6*Scale)+Fall*.5,Fall,6.6*Scale,2.6*Scale,Gilt,12);
    }

    // A wind bell under the corner of an eave: a bronze bell on a short cord, dark inside, and a
    // gilt leaf on its clapper to catch the wind. Hook lies inside the boards of the corner, and
    // the leaf ends 41 below it at full Size.
    void Chime(int Id,V Hook,double Size)
    {
        if(!Ornate)return;
        const V Head=Hook-Lift(9.*Size),Tail=Head-Lift(21.*Size);
        const Ink Dark=Shade(Bronze,-.3),Lit=Shade(Bronze,.24);
        Rod(Id,Hook,Head-Lift(Size),.45*Size,Soot,5);
        Cast(Id,Head,{{0.,-13.6*Size,Dark},{5.2*Size,-15.2*Size,Dark},{6.4*Size,-17.*Size,Bronze},{7.1*Size,-16.4*Size,Lit},{6.*Size,-12.*Size,Bronze},
            {5.5*Size,-7.4*Size,Lit},{4.5*Size,-4.2*Size,Bronze},{2.*Size,-2.3*Size,Dark},{1.7*Size,-.5*Size,Bronze},{0.,0.,Lit}},14,.3);
        Rod(Id,Head-Lift(12.*Size),Tail,.3*Size,Soot,4);
        Kite(Id,Tail+Lift(.6*Size),Tail-Lift(11.*Size),3.2*Size,V(.6,.8,0),Gilt,true);
    }

    // A hanging lantern of cast bronze under a corner of the great roof: a round hat with a gilt
    // knob, six slim bars about a core of oiled paper, and a foot that ends in a gilt drop. Both
    // the hat and the foot are closed toward the paper. It glows, but it lights nothing, so it is
    // no lamp of the island's. It ends 54 below Hook at full Size.
    void Cresset(int Id,V Hook,double Size)
    {
        if(!Ornate)return;
        const V Head=Hook-Lift(24.*Size);
        const Ink Dark=Shade(Bronze,-.3),Lit=Shade(Bronze,.25),Glow(Candle.Color,.74f);
        Rod(Id,Hook,Head+Lift(9.*Size),.6*Size,Soot,5);
        Cast(Id,Head,{{0.,-1.5*Size,Dark},{13.*Size,-1.9*Size,Dark},{13.8*Size,-.7*Size,Lit},{12.6*Size,.3*Size,Bronze},{6.2*Size,2.7*Size,Lit},
            {2.5*Size,5.2*Size,Bronze},{1.8*Size,7.3*Size,Dark},{2.8*Size,8.7*Size,Gilt},{1.7*Size,10.3*Size,Gilt},{0.,10.9*Size,Gilt}},20,.3);
        Cast(Id,Head,{{7.4*Size,-20.4*Size,Glow},{7.4*Size,-1.6*Size,Glow}},20,-1.);
        for(int K=0;K<6;++K)
        {
            const double A=Tau*K/6.;
            const V Arm(cos(A),sin(A),0);
            Rod(Id,Head+Arm*(8.7*Size)-Lift(20.5*Size),Head+Arm*(8.7*Size)-Lift(1.65*Size),.85*Size,Bronze,4);
        }
        Cast(Id,Head,{{0.,-30.4*Size,Gilt},{2.2*Size,-28.8*Size,Gilt},{1.4*Size,-27.5*Size,Dark},{2.2*Size,-25.6*Size,Bronze},{7.2*Size,-24.*Size,Lit},
            {10.2*Size,-22.4*Size,Bronze},{10.2*Size,-20.7*Size,Lit},{8.6*Size,-20.*Size,Dark},{0.,-19.7*Size,Dark}},20,.3);
    }

    // A tongue of the great flames, round enough to be looked at from close by. It is a lens in
    // section, hot along its middle and cool at both edges, and it closes on one point at the tip.
    void Plume(int Id,V Root,V Tip,V Lean,V Out,double Wide,double Thick,const Ink& Edge,const Ink& Core,int Rows)
    {
        if(!Ornate)return;
        const V Nodes[]={Root,(Root+Tip)*.5+Lean,Tip},Across=(Out^(Tip-Root)).GetSafeNormal();
        Weave(Id,Rows,8,ShutTip,-.2,[&](int R,int K)
        {
            const double U=Stage(R,Rows),Full=Swell(U),A=Tau*K/8.,Keen=cos(A)*cos(A);
            return FKnot{Curve(Nodes,U)+Across*(cos(A)*Wide*Full)+Out*(sin(A)*Thick*Full),Blend(Core,Edge,FMath::Max(Keen,.25+.9*U))};
        });
    }
    // The ember where it is biggest, on the ends of the great ridge and on the finial: four leaves
    // and the bud, all of them rounded.
    void Pyre(int Id,V Foot,V Out,double Size,const Ink& Outer,const Ink& Inner)
    {
        if(!Ornate)return;
        const V Side=V::UpVector^Out;
        for(int K=0;K<4;++K)
        {
            const double Own=K<2?Size:.8*Size;
            const V Arm=(K<2?Side:Out)*(K%2?1.:-1.);
            Plume(Id,Foot+Arm*(.06*Own),Foot+Arm*(.62*Own)+Lift(.8*Own),Arm*(.13*Own)-Lift(.07*Own),K<2?Out:Side,.2*Own,.12*Own,Outer,Inner,7);
        }
        Plume(Id,Foot,Foot+Lift(1.3*Size),V::ZeroVector,Out,.27*Size,.27*Size,Outer,Inner,9);
    }
    // The finial of the keep. It has the flared foot and the jewel of the lesser towers, then five
    // rings that draw in on their way up one stem, as on the mast of a pagoda, a second jewel,
    // and the ember, which burns to all sides. It stands 6.8 times its Girth over the peak.
    void Pinnacle(int Id,V Peak,double Girth,double Size)
    {
        if(!Ornate)return;
        static constexpr double Base[][2]={{1.5,-.82},{1.44,0.},{1.02,.5},{.6,.62},{.34,.72},{.72,.9},{.96,1.2},{1.,1.55},{.86,1.98},{.5,2.28},{.26,2.44},{.22,2.68}};
        static constexpr double Knob[][2]={{.2,5.02},{.44,5.14},{.62,5.42},{.6,5.74},{.42,6.06},{.2,6.2},{.19,6.4},{.36,6.52},{.42,6.64},{.28,6.78},{0.,6.82}};
        TArray<FHoop> Rows;
        auto Turn=[&](double R,double Z){Rows.Add(FHoop{R*Girth,Z*Girth,Shade(Gilt,R<.4?-.15:.06)});};
        for(const auto& Row:Base)Turn(Row[0],Row[1]);
        for(int K=0;K<5;++K)
        {
            // A ring is a flat disc with a rounded rim, and each is a ninth slimmer than the last.
            const double Broad=1.-.11*K,High=2.76+.45*K;
            Turn(.22,High);
            Turn(.66*Broad,High+.05);
            Turn(.78*Broad,High+.15);
            Turn(.66*Broad,High+.25);
            Turn(.22,High+.3);
        }
        for(const auto& Row:Knob)Turn(Row[0],Row[1]);
        Cast(Id,Peak,Rows,24,.3);
        Pyre(Id,Peak+Lift(6.62*Girth),V(1,0,0),Size,Vermilion,Ember);
    }

    // The great ridge. It is the moulding of the lesser roofs, but it rises toward the gable in a
    // slow curve, as the ridge of a keep does, and only its foot stays down in the tiles. Four
    // gilt saddles strap its cap. Both ends close on a point in the middle of the section, and
    // that point sees every side of it.
    void Crestline(int Id,V A,V B,double Size,double Rise)
    {
        if(!Ornate)return;
        const Ink Black(Jet*1.4f,.4f,.15f),Cap(Jade,.4f,.15f);
        const FRim Half[]={{.5,-.7,Black},{.46,.1,Black},{.563,.145,Shade(Gilt,-.12)},{.585,.173,Gilt},{.585,.291,Gilt},{.563,.318,Shade(Gilt,.12)},{.465,.352,Gilt},
            {.455,.364,Black},{.455,.552,Black},{.62,.604,Shade(Cap,-.25)},{.648,.632,Shade(Cap,-.1)},{.657,.7,Cap},{.6,.795,Shade(Cap,.1)},{.455,.888,Shade(Cap,.2)},
            {.25,.948,Shade(Cap,.3)},{0.,.97,Shade(Cap,.35)}};
        constexpr int Last=int(UE_ARRAY_COUNT(Half))-1,Count=2*Last+1,Rows=8;
        const V Run=(B-A).GetSafeNormal(),Aside=V::UpVector^Run;
        // A place on the section at a share of the length. X is to the right and Y is up.
        auto Seat=[&](double U,double X,double Y){return FMath::Lerp(A,B,U)+Aside*X+Lift(Y+(Y>-.6*Size?Rise*FMath::Pow(U,2.2):0.));};
        Weave(Id,Rows+2,Count,ShutFoot|ShutTip,.6,[&](int R,int K)
        {
            const double U=double(FMath::Clamp(R-1,0,Rows))/Rows;
            if(R==0 || R==Rows+2)return FKnot{Seat(U,0.,.5*Size),Black};
            const FRim& Spot=Half[K<=Last?K:2*Last-K];
            return FKnot{Seat(U,(K<=Last?1.:-1.)*Spot.X*Size,Spot.Y*Size),Spot.Tone};
        });
        // A saddle follows the cap a finger outside it, and both of its edges turn down into it.
        const double Long=(B-A).Size();
        for(int N=0;N<4;++N)Veneer(Id,3,10,[&](int R,int K)
        {
            const FRim& Spot=Half[K<6?10+K:20-K];
            const double U=.17+.215*N+(R>1?9./Long:0.),Grow=R%3?1.07:.97;
            const V Arm=Aside*((K<6?1.:-1.)*Spot.X)+Lift(Spot.Y-.74);
            return FSpot{Seat(U,0.,.74*Size)+Arm*(Grow*Size),R==0?-Run:R==3?Run:Arm,Shade(Gilt,R%3?.1:-.2)};
        });
    }

    // A board sawn to an outline. The outline is one half, from the foot up one side to the head,
    // and it is mirrored. Middle lies on the back of the board and sees all of the outline. The
    // face is of one paint and the edge, which is struck off toward it, of another. A board that
    // hangs Free has a back as well.
    void Plaque(int Id,V Middle,V Out,TConstArrayView<FVector2D> Outline,double Size,double Thick,const Ink& Face,const Ink& Edge,bool Free)
    {
        if(!Ornate)return;
        const V Aside=V::UpVector^Out;
        const int Half=Outline.Num(),Count=2*Half-2;
        const double Cut=.34*Thick;
        const Ink Dim=Shade(Edge,-.24),Rear=Shade(Face,-.3);
        TArray<FKnot> Knots;
        TArray<int> Faces;
        // One corner of the outline, counterclockwise from in front. Grow draws it in to the middle.
        auto Mark=[&](int J,double Grow,double Proud,const Ink& Tone)
        {
            const FVector2D& Spot=Outline[J<Half?J:Count-J];
            return FKnot{Middle+Aside*((J<Half?1.:-1.)*Spot.X*Size*Grow)+Lift(Spot.Y*Size*Grow)+Out*Proud,Tone};
        };
        auto Tri=[&](int P,int Q,int W){Faces.Add(P);Faces.Add(Q);Faces.Add(W);};
        // The face is a fan. Round it go the struck edge and then the side, down to the back.
        Knots.Add(FKnot{Middle+Out*Thick,Face});
        for(int J=0;J<Count;++J)Knots.Add(Mark(J,.88,Thick,Face));
        for(int J=0;J<Count;++J)Knots.Add(Mark(J,.88,Thick,Edge));
        for(int J=0;J<Count;++J)Knots.Add(Mark(J,1.,Thick-Cut,Edge));
        for(int J=0;J<Count;++J)Knots.Add(Mark(J,1.,Free?0.:-1.,Dim));
        for(int J=0;J<Count;++J)
        {
            const int Next=(J+1)%Count;
            Tri(0,1+J,1+Next);
            for(int Band=1;Band<3;++Band)
            {
                const int Near=1+Band*Count,Far=Near+Count;
                Tri(Near+J,Far+J,Far+Next);
                Tri(Near+J,Far+Next,Near+Next);
            }
        }
        if(Free)
        {
            const int Hub=Knots.Num();
            Knots.Add(FKnot{Middle,Rear});
            for(int J=0;J<Count;++J)Knots.Add(Mark(J,1.,0.,Rear));
            for(int J=0;J<Count;++J)Tri(Hub,Hub+1+(J+1)%Count,Hub+1+J);
        }
        Weld(Id,Knots,Faces,.75);
    }

    // An arm that reaches out from the head of a post to carry the purlin of an eave: a bowed
    // brace, a level arm with a gilt end, and a block for the purlin to lie on. Axis is the middle
    // of the post, Seat is the underside of the purlin and Girth is half of the post. The foot of
    // the brace is its lowest part, some 58 under the purlin and close against the post.
    void Corbel(int Id,V Axis,V Seat,double Girth)
    {
        if(!Ornate)return;
        const V Out=V(Seat.X-Axis.X,Seat.Y-Axis.Y,0).GetSafeNormal(),Arm(Axis.X,Axis.Y,Seat.Z-9.6);
        const double Reach=(Seat-Arm)|Out;
        Spar(Id,Arm,Arm+Out*(Reach+11.),5.,4.4,Cinnabar);
        Roundel(Id,Arm+Out*(Reach+11.2),Out,3.6,1.6,Gilt,10);
        Trim(Id,Seat+V(-7.4,-7.4,-5.8),Seat+V(7.4,7.4,.9),Lacquer);
        Knee(Id,Arm+Out*(Girth-1.)-Lift(44.),Arm+Out*(Reach-4.)-Lift(3.6),Arm+Out*(Girth-1.)-Lift(3.6),4.4,5.,Vermilion);
    }

    void Shard(int Id,V P0,V P1,V P2,const Ink& Tone,V Toward)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V A=Kit.At(P0),B=Kit.At(P1),D=Kit.At(P2);
        V Normal=((B-A)^(D-A)).GetSafeNormal();
        const bool Flip=(Normal|Kit.Heading.RotateVector(Toward))<0.;
        if(Flip)Normal=-Normal;
        const int K=Mesh.P.Num();
        for(const V& Corner3:{A,B,D})Mesh.Vertex(Corner3,Normal,Tone);
        Mesh.Tri(K,Flip?K+1:K+2,Flip?K+2:K+1);
    }
    // A closed-in flight rail, on one edge of a stair and part of it.
    void Banister(int Id,V Foot,double Turn,double Side)
    {
        const FQuat Level(V::UpVector,Turn),Pitch=Level*FQuat(V::RightVector,-atan2(Deck,Climb));
        const double Long=FMath::Sqrt(Climb*Climb+Deck*Deck)*.5-34.;
        const V Middle=Foot+Level.RotateVector(V(Climb*.5,Side,Deck*.5))+Pitch.GetAxisX()*16.+Pitch.GetAxisZ()*36.;
        Kit.Solid(Id,Middle,V(Long,5.,38.),Vermilion,Pitch);
        if(!Ornate)return;
        const V Reach=Pitch.GetAxisX()*(Long+2.),Seat=Middle+Pitch.GetAxisZ()*34.;
        Batten(Id,Seat-Reach,Seat+Reach,Pitch.GetAxisZ(),Pitch.GetAxisY(),8.,6.,Lacquer,0,true);
        for(int K=0;K<5;++K)
        {
            const V Panel=Middle+Pitch.GetAxisX()*(Long*(-.8+.4*K));
            Kit.Box(Id,Panel,V(Long*.17,5.9,25.),Plaster,Pitch);
            for(const double S:{-1.,1.})
            {
                const V Out=Pitch.GetAxisY()*S;
                Kite(Id,Panel+Out*6.6-Pitch.GetAxisZ()*17.,Panel+Out*6.6+Pitch.GetAxisZ()*18.,6.,Out,K%2?Cinnabar:Soot);
            }
        }
    }

    // ---- Things that stand about ----------------------------------------------------

    // A prop rests on the floor below it, or on the earth.
    int Thing(EPart Kind,int On=INDEX_NONE)
    {
        const int Id=Kit.Panel(Kind);
        if(On!=INDEX_NONE)Kit.RestOn(Id,On);
        return Id;
    }
    void Body(int Id,V A,V B){Kit.Block(Id,(A+B)*.5,((B-A)*.5).GetAbs());}
    void Embers(int Id,V Foot,double Radius,double Rise,int Key)
    {
        if(!Ornate)return;
        constexpr int Rows=3,Cols=13;
        static constexpr double Reach[]={1.,.72,.38,0.},Heap[]={0.,.6,.92,1.};
        Weave(Id,Rows,Cols,ShutTip,.55,[&](int R,int K)
        {
            const int Own=Key+Cols*R+K;
            const double A=Tau*(K+.5*R)/Cols,Lump=R%Rows?Chance(Own)-.5:0.,Burn=Chance(Own+101);
            return FKnot{Foot+V(cos(A),sin(A),0)*(Radius*Reach[R]*(1.+.2*Lump))+Lift(Rise*Heap[R]+.16*Radius*Lump),
                         Burn<.34?Shade(Soot,.5):Blend(Coal,Candle,1.2*Burn-.4)};
        });
    }
    void Fire(int Id,V Foot,double Size)
    {
        if(!Ornate)return;
        Kit.Ignite(Id,Kit.At(Foot),.96*Size,1.68*Size,Size*.8,Kit.At(Foot+Lift(Size*.6)));
    }
    int Brazier(V Foot,int On=INDEX_NONE)
    {
        const int Id=Thing(EPart::Prop,On);
        Body(Id,Foot+V(-24,-24,On==INDEX_NONE?-10.:0.),Foot+V(24,24,86));
        // Each leg bows out from under the bowl, draws in to a flat hoop and ends in a broad foot.
        for(int K=0;K<4;++K)
        {
            const double A=Quarter*(K+.5);
            const V Arm(cos(A),sin(A),0),Nodes[]={Foot+Arm*16.+Lift(63),Foot+Arm*25.6+Lift(45),Foot+Arm*24.9+Lift(21),Foot+Arm*30.5-Lift(1)};
            Wrought(Id,Nodes,5,5,Arm^V::UpVector,[](double U){return 3.2-1.2*Soft(0.,.6,U)+1.9*Soft(.74,1.,U);});
        }
        const Ink Beaten=Shade(Iron,.3);
        Cast(Id,Foot,{{25.,11.8,Iron},{27.7,12.6,Beaten},{27.7,16.2,Beaten},{25.,17.,Iron},{25.,11.8,Iron}},20,.2);
        // One beaten bowl from its foot over the lip, and the bed of coals in it.
        Cast(Id,Foot,{{0.,55.,Iron},{18.,57.6,Iron},{26.,67.,Beaten},{29.6,78.,Beaten},{30.4,84.,Bronze},{31.8,86.4,Bronze},{30.,88.,Bronze},
            {26.4,86.6,Bronze},{25.2,79.,Iron}},20,.2);
        Embers(Id,Foot+Lift(81),25.6,5.,FMath::RoundToInt32(Foot.X+Foot.Y));
        Fire(Id,Foot+Lift(80),33.);
        return Id;
    }
    // The square hearth of the hall. Middle is on the floor. A lacquered kerb with mitred corners
    // holds the ash, which is raked up in a ring round the coals, and five logs burn from their
    // inner ends.
    void Firepit(int Id,V Middle)
    {
        if(!Ornate)return;
        // Out from the middle, how high, and the way it looks: out and up.
        static constexpr double Kerb[][4]={{50.,0.,1.,0.},{50.,31.6,1.,0.},{47.7,34.,0.,1.},{40.3,34.,0.,1.},{38.,31.6,-1.,0.},{38.,22.,-1.,0.}};
        for(int K=0;K<4;++K)
        {
            const V Out(cos(Quarter*K),sin(Quarter*K),0),Aside(-Out.Y,Out.X,0);
            Veneer(Id,5,1,[&](int R,int N)
            {
                const double* Row=Kerb[R];
                return FSpot{Middle+Out*Row[0]+Aside*((N?1.:-1.)*Row[0])+Lift(Row[1]),Out*Row[2]+Lift(Row[3]),Lacquer};
            });
        }
        // The ash is square along the kerb and round at the coals. Each row is its reach, its height,
        // how square it is and its light.
        static constexpr double Ash[][4]={{43.,24.4,1.,-.1},{29.5,25.2,.2,0.},{24.8,27.6,0.,.16},{19.4,25.4,0.,-.34}};
        Weave(Id,3,16,0,-.2,[&](int R,int K)
        {
            const double* Row=Ash[R];
            const double A=Tau*K/16.,X=cos(A),Y=sin(A),Reach=Row[0]*FMath::Lerp(1.,1./FMath::Max(FMath::Abs(X),FMath::Abs(Y)),Row[2]);
            return FKnot{Middle+V(X*Reach,Y*Reach,Row[1]),Shade(Smoke,Row[3])};
        });
        Embers(Id,Middle+Lift(24.4),20.4,6.6,FMath::RoundToInt32(Middle.X));
        for(int K=0;K<5;++K)
        {
            // They lie between the licks of the fire. Bark goes over into char, and char into glow.
            const double A=.96+1.2*K;
            const V Arm(cos(A),sin(A),0),End=Middle+Arm*35.+Lift(28.4),Run=Middle+Arm*9.+Lift(33.4)-End;
            const double Long=Run.Size(),Girth=3.1+.7*Chance(K+17);
            Cast(Id,End,{{0.,0.,Honey},{Girth,0.,Walnut},{.96*Girth,.6*Long,Soot},{.62*Girth,Long,Coal}},6,.3,FQuat::FindBetweenNormals(V::UpVector,Run/Long));
        }
    }
    // The plastered body of the kitchen stove, which looks toward -X. Three arched mouths go right
    // into it. Each has an iron hoop round it, soot above it and the ember burning on coals
    // inside.
    void Range(int Id)
    {
        if(!Ornate)return;
        constexpr double Front=-936.,Back=-846.,Deep=17.,Low=12.6,High=82.4,Side=148.,Bay=98.,Wide=21.,Spring=35.;
        // Marks on the outline of a mouth: a foot, the arch from one spring to the other, a foot.
        constexpr int Arcs=8,Marks=Arcs+2;
        auto Away=[](int J)
        {
            const double A=UE_DOUBLE_PI*(1.-FMath::Clamp((J-1.)/Arcs,0.,1.));
            return V(0,cos(A),sin(A));
        };
        auto Mouth=[&](int K,int J,double Grow,double In)
        {
            const V Way=Away(J)*(Wide+Grow);
            return V(Front+In,Bay*(K-1)+Way.Y,J%Marks?Spring+Way.Z:Low);
        };
        // The face is one flat field that is cut out round the mouths.
        TArray<FKnot> Knots;
        TArray<int> Faces;
        for(int K=0;K<3;++K)
        {
            const int Base=Knots.Num();
            for(const double Y:{K?Bay*(K-1.5):-Side,K<2?Bay*(K-.5):Side})for(const double Z:{Low,High})Knots.Add(FKnot{V(Front,Y,Z),Plaster});
            for(int J=0;J<=Marks;++J)Knots.Add(FKnot{Mouth(K,J,0.,0.),Shade(Plaster,J==0 || J==Marks?-.2:-.45)});
            auto Tri=[&](int A,int B,int D){Faces.Add(Base+A);Faces.Add(Base+D);Faces.Add(Base+B);};
            Tri(0,4,1);
            for(int J=0;J<Marks;++J)
            {
                if(2*J==Marks)Tri(1,4+J,3);
                Tri(2*J<Marks?1:3,4+J,5+J);
            }
            Tri(3,4+Marks,2);
        }
        Weld(Id,Knots,Faces,.5);
        for(const double S:{-1.,1.})
            Card(Id,V(Front,S*Side,Low),V(Back,S*Side,Low),V(Back,S*Side,High),V(Front,S*Side,High),Plaster,V(0,S,0));
        for(int K=0;K<3;++K)
        {
            // The lining is brightest low down at the back, and so is the wall behind the fire.
            const V Middle(Front,Bay*(K-1),0);
            Veneer(Id,Marks,1,[&](int J,int N)
            {
                const V At=Mouth(K,J,0.,N?Deep:0.);
                return FSpot{At,-Away(J),N?Blend(Coal,Soot,(At.Z-Low)/38.):Shade(Soot,.4)};
            });
            Fade(Id,Middle+V(Deep,-Wide,Low),Middle+V(Deep,Wide,Low),Middle+V(Deep,Wide,58),Middle+V(Deep,-Wide,58),Blend(Coal,Ember,.4),Soot,V(-1,0,0));
            Veneer(Id,2,4,[&](int R,int N)
            {
                const double Burn=Chance(50*K+5*R+N);
                return FSpot{Middle+V(.5+.5*R*(Deep-.5),Wide*(.5*N-1.),Low+(R?1.+3.4*Chance(50*K+5*R+N+25):.6)),V(-.25,0,1),
                             Burn<.34?Shade(Soot,.5):Blend(Coal,Candle,1.2*Burn-.4)};
            });
            // Across the hoop: how far out from the edge, how deep, and the way it looks, outward and
            // toward the cook.
            static constexpr double Hoop[][4]={{0.,1.4,-1.,.25},{1.4,-2.6,0.,1.},{5.2,-2.6,0.,1.},{6.8,.6,1.,.35}};
            Veneer(Id,Marks,3,[&](int J,int N)
            {
                const double* Row=Hoop[N];
                return FSpot{Mouth(K,J,Row[0],Row[1]),Away(J)*Row[2]-V(Row[3],0,0),Shade(Iron,N%3?.35:0.)};
            });
            Flame(Id,Middle+V(7,0,14),V(-1,0,0),25,Coal,Candle);
        }
    }
    /** One ring of a carved lotus: how far the middle of a petal reaches, its height, how deep
     *  the crease beside it is cut, as a share of that reach, and how much higher that lies. */
    struct FSepal
    {
        double Reach,Z,Cleft,Arch;
        Ink Tone;
    };
    // Eight broad petals round a shaft. Each has a round outline and turns down on either side
    // into a crease that is keen and dark. Damp is how much moss has settled in there.
    void Whorl(int Id,V Foot,double Damp,const TArray<FSepal>& Rings)
    {
        constexpr int Each=6;
        // From the crease before a petal, across it and most of the way to the next one.
        static constexpr double Across[]={-.5,-.37,-.19,0.,.19,.37},Dip[]={1.,.31,.07,0.,.07,.31};
        Weave(Id,Rings.Num()-1,8*Each,0,.3,[&](int R,int K)
        {
            const FSepal& Row=Rings[R];
            const double Sink=Dip[K%Each],A=Tau*(K/Each+Across[K%Each])/8.,Far=Row.Reach*(1.-Row.Cleft*Sink);
            return FKnot{Foot+V(cos(A),sin(A),0)*Far+Lift(Row.Z+Row.Arch*Sink),Shade(Blend(Row.Tone,Moss,Damp*Sink),.05-.3*Sink)};
        });
    }
    // A stone lantern, as tall as a fighter and just wide enough to hide one. Its drums keep
    // the grain of the rock, and what is between them is carved.
    int Toro(V Foot)
    {
        const int Id=Thing(EPart::Masonry);
        Body(Id,Foot+V(-21,-21,-20),Foot+V(21,21,168));
        if(!Ornate)return Id;
        // One lotus lies round the foot of the shaft and another opens under the light. The
        // shaft hides the innermost ring of both.
        Turned(Id,Foot,0,12,33,30,Stones[1],24);
        Whorl(Id,Foot,.4,{{30.,11.8,0.,0.,Stones[1]},{31.6,13.4,.12,1.,Coping},{31.9,15.6,.13,1.2,Coping},{28.4,19.6,.11,.5,Coping},{20.6,23.,.07,0.,Stones[1]},{14.4,26.8,0.,0.,Stones[1]}});
        Turned(Id,Foot,22,90,15.6,13.2,Stones[0],20);
        Cast(Id,Foot,{{14.2,50.,Stones[1]},{17.2,52.,Coping},{17.8,54.6,Coping},{17.2,57.2,Coping},{14.,59.2,Stones[1]}},20,.3);
        Whorl(Id,Foot,0.,{{12.8,86.,0.,0.,Stones[1]},{21.,93.,.06,0.,Stones[1]},{28.,99.6,.1,-.7,Coping},{30.,103.8,.12,-1.2,Coping},{28.4,106.,.1,-.6,Coping},{24.6,106.6,0.,0.,Coping}});
        Turned(Id,Foot,106.6,106.6,24.8,0,Coping,24);
        // Oiled paper glows behind a window in each side. The stone is cut back round it in a
        // bevel and then square, and a post with its arrises struck off stands at each corner.
        // All of it runs up into the hat, whose underside climbs toward the horns.
        const Ink Cut=Shade(Stones[1],.16);
        Trim(Id,Foot+V(-14.4,-14.4,106),Foot+V(14.4,14.4,137),Ink(Candle.Color,.72f));
        static constexpr double Plan[][2]={{3.6,-2.6},{3.6,2.6},{2.6,3.6},{-2.6,3.6},{-3.6,2.6},{-3.6,-2.6},{-2.6,-3.6},{2.6,-3.6}};
        for(int N=0;N<4;++N)
        {
            const double Turn=Quarter*N;
            const V Out(cos(Turn),sin(Turn),0),Side(-sin(Turn),cos(Turn),0),Stand=Foot+(Out+Side)*16.4;
            Weave(Id,3,16,0,.74,[&](int R,int K)
            {
                // The first row is the outline of the slab, and the others are of the window.
                const double A=Tau*K/16.,X=cos(A),Z=sin(A),Full=FMath::Max(FMath::Abs(X),FMath::Abs(Z)),In=R>1?.8:0.;
                if(!R)return FKnot{Foot+Out*17.6+Side*(13.2*X/Full)+Lift(123.+17.*Z/Full),Stones[1]};
                auto Ease=[](double T){return FMath::Sign(T)*FMath::Pow(FMath::Abs(T),.56);};
                return FKnot{Foot+Out*(R<2?17.6:R<3?16.8:14.2)+Side*((10.9-In)*Ease(X))+Lift(121.5+(12.7-In)*Ease(Z)),
                             R==2?Cut:Shade(Stones[1],R>2?-.25:0.)};
            });
            Weave(Id,1,8,0,.8,[&](int R,int K){return FKnot{Stand+V(Plan[K][0],Plan[K][1],R?142.:106.),Shade(Stones[1],R?.05:-.08)};});
        }
        // The hat is square and sweeps up into four horns, like the roofs behind it. A side runs
        // in seven steps from the rib on one hip to the next. A row is its reach, its height, how
        // far the horns lift it, how square it is and how proud the ribs are.
        static constexpr double Line[]={-1.,-.88,-.6,-.2,.2,.6,.88};
        static constexpr double Hat[][5]={{0.,136.2,0.,0.,0.},{26.8,136.2,4.4,1.,0.},{29.2,137.6,5.4,1.,0.},{30.2,140.,5.9,1.,.3},{29.4,142.9,6.2,1.,.9},
            {24.6,145.2,4.,1.,1.2},{17.6,149.6,1.7,.9,1.1},{12.,155.6,.5,.6,.8},{8.4,162.6,0.,.1,0.}};
        Weave(Id,8,28,ShutFoot,.35,[&](int R,int K)
        {
            const double* Row=Hat[R];
            const double T=Line[K%7],A=Quarter*(K/7);
            const V Arm=V(cos(A),sin(A),0)*(1.-.024*(1.-T*T))+V(-sin(A),cos(A),0)*T,Reach=FMath::Lerp(Arm.GetSafeNormal()*1.08,Arm,Row[3]);
            const Ink Tone=R<2?Shade(Stones[1],-.3):R<5?Coping:Blend(Stones[3],Moss,.12*(R-4));
            return FKnot{Foot+Reach*Row[0]+Lift(Row[1]+Row[2]*FMath::Pow(FMath::Abs(T),2.4)+(K%7?0.:Row[4])),
                         Shade(Tone,K%7==0?.16:K%7==1 || K%7==6?-.1:0.)};
        });
        Cast(Id,Foot,{{8.8,160.6,Stones[1]},{10.2,163.2,Coping},{9.6,165.4,Coping},{6.4,167.,Stones[1]},{6.2,167.8,Stones[1]},{8.8,170.,Coping},{9.4,173.,Coping},
            {8.2,176.4,Coping},{5.2,179.6,Coping},{2.2,181.8,Coping},{0.,183.2,Coping}},16,.3);
        Kit.Kindle(Id,Kit.At(Foot+Lift(122)),17.);
        return Id;
    }
    // A box of cut stone, for a garden bank or a pool. Firm is how far the collider goes on
    // above its rim.
    void Coffer(int Id,double X0,double X1,double Y0,double Y1,double Tall,double Low,double Firm)
    {
        const double A=FMath::Min(Y0,Y1),B=FMath::Max(Y0,Y1),Foot=Low<1.?Low-20.:Low,Top=Low+Tall;
        Body(Id,V(X0,A,Foot),V(X1,B,Top+Firm));
        if(!Ornate)return;
        Trim(Id,V(X0,A,Foot),V(X1,B,Top),Mortar);
        const FRun Sides[]={RunX(B-Skin,X0,X1,1,Low),RunX(A+Skin,X0,X1,-1,Low),RunY(X1-Skin,A,B,1,Low),RunY(X0+Skin,A,B,-1,Low)};
        for(const FRun& W:Sides)Courses(Id,W,1.,W.From,W.To,0.,Tall-7.,Low<1.?2.5:0.);
        for(const double X:{X0,X1-15.})Trim(Id,V(X,A-3.,Top-8.),V(X+15.,B+3.,Top+.6),Coping);
        for(const double Y:{A,B-15.})Trim(Id,V(X0-3.,Y,Top-8.),V(X1+3.,Y+15.,Top+.5),Coping);
    }
    // A clipped tea bush. Soft lobes go dark where they press together and toward the earth,
    // and a few young leaves stand up out of it.
    void Shrub(int Id,V Center,V Size,const Ink& Leaf,int Key)
    {
        if(!Ornate)return;
        constexpr int Tiers=5,Cols=12;
        static constexpr double Climbs[]={-.34,.12,.52,.9,1.24,Quarter};
        const double Phase=Tau*Chance(Key);
        auto Rind=[&](int R,double A)
        {
            const double B=Climbs[R],Lobe=R<Tiers?.5+.5*cos(5.*A+Phase+1.3*R):.5,Full=(.9+.14*Lobe)*(1.+.035*sin(3.*A+2.*R+Phase));
            const V Way(cos(A)*cos(B),sin(A)*cos(B),sin(B));
            return FKnot{Center+Way*Size*Full,Shade(Leaf,-.36+.5*Soft(-.4,1.,Way.Z)+.24*(Lobe-.5))};
        };
        Weave(Id,Tiers,Cols,ShutTip,-.2,[&](int R,int K){return Rind(R,Tau*K/Cols);});
        for(int N=0;N<5;++N)
        {
            const double A=Phase+2.4*N;
            const int R=1+N%3;
            const V Root=Rind(R,A).P,Out=((Root-Center)/(Size*Size)).GetSafeNormal(),Aside=(Out^V::UpVector).GetSafeNormal();
            const V Way=(Out*.55+Lift(.6)+Aside*(Chance(Key+N)-.5)).GetSafeNormal();
            Kite(Id,Root-Out*1.5,Root+Way*(9.+5.*Chance(Key+N+40)),3.3,(Out+Lift(.2)-Way*((Out+Lift(.2))|Way)).GetSafeNormal(),Shade(Blend(Leaf,Sprout,.55),.12));
        }
    }
    // One tier of a garden bank, with a clipped tea hedge along it. The collider ends inside
    // the leaves, so feet sink into them a little.
    void Bed(int Id,double X0,double X1,double Y0,double Y1,double Tall,double Low=0.)
    {
        Coffer(Id,X0,X1,Y0,Y1,Tall,Low,16.);
        if(!Ornate)return;
        const double A=FMath::Min(Y0,Y1),B=FMath::Max(Y0,Y1),Top=Low+Tall;
        Card(Id,V(X0+15.,A+15.,Top+.7),V(X1-15.,A+15.,Top+.7),V(X1-15.,B-15.,Top+.7),V(X0+15.,B-15.,Top+.7),Soil,V::UpVector);
        const double Wide=X1-X0-34.,Long=B-A-34.;
        const int Rows=FMath::Max(1,FMath::RoundToInt32(Wide/62.)),Count=FMath::Max(1,FMath::RoundToInt32(Long/62.));
        for(int R=0;R<Rows;++R)for(int K=0;K<Count;++K)
        {
            const double X=X0+17.+Wide*(R+.5)/Rows,Y=A+17.+Long*(K+.5)/Count;
            const float Lit=Kiln.FRandRange(.82f,1.1f);
            Shrub(Id,V(X,Y,Top+3.),V(Wide*.5/Rows+3.,Long*.5/Count+3.,22.+9.*((K+R)%2)),Ink(((K*3+R)%4?Hedge:Sprout).Color*Lit,.88f),
                FMath::RoundToInt32(.37*X+7.1*Y+Low));
        }
    }
    // Staves, hoops, and a head that is let in below the ends of the staves, with the maker's
    // leaf on it. A broad one has more sides, so that its rim and its hoops are never more than
    // about a quarter of a centimetre away from a true circle.
    void Cask(int Id,V Foot,double Radius,double Tall,bool Earth)
    {
        Body(Id,Foot-V(Radius*.86,Radius*.86,Earth?10.:0.),Foot+V(Radius*.86,Radius*.86,Tall));
        if(!Ornate)return;
        const int Steps=2*FMath::CeilToInt32(2.2*FMath::Sqrt(Radius));
        const double Rim=Radius*.88;
        // The staves bend four times, in shares of the height and of the bulge. They run straight
        // in between, so the grain follows them, and there is a hoop over every bend.
        static constexpr double Bends[][2]={{0.,0.},{.08,.42},{.3,1.},{.7,1.},{.92,.42},{1.,0.}};
        auto Girth=[&](int K){return FMath::Lerp(Rim,Radius,Bends[K][1]);};
        for(int K=0;K<5;++K)Turned(Id,Foot,Tall*Bends[K][0],Tall*Bends[K+1][0],Girth(K),Girth(K+1),Honey,Steps);
        const Ink Worn=Shade(Iron,.35),Sawn=Shade(Honey,.2);
        for(int K=1;K<5;++K)
        {
            // A hoop leans with the staves on both sides of its bend, so it lies close to either.
            auto Band=[&](double Rise,double Proud,const Ink& Tone)
            {
                const int Next=Rise<0.?K-1:K+1;
                const double Share=Rise/(Tall*(Bends[Next][0]-Bends[K][0]));
                return FHoop{FMath::Lerp(Girth(K),Girth(Next),Share)+Proud,Tall*Bends[K][0]+Rise,Tone};
            };
            Cast(Id,Foot,{Band(-3.2,-.5,Iron),Band(-1.8,.95,Worn),Band(1.8,.95,Worn),Band(3.2,-.5,Iron)},Steps,-1.);
        }
        Cast(Id,Foot,{{Rim,Tall-.6,Honey},{Rim-.5,Tall+.2,Sawn},{Rim-2.6,Tall+.2,Sawn},{Rim-3.2,Tall-3.2,Shade(Honey,-.4)}},Steps,.5);
        Turned(Id,Foot,Tall-2.8,Tall-2.8,Rim-3.,0,Walnut,Steps);
        Kite(Id,Foot+V(-Radius*.5,0,Tall-2.2),Foot+V(Radius*.5,0,Tall-2.2),Radius*.24,V::UpVector,Cinnabar);
    }
    void Crate(int Id,V Foot,V Half,double Turn,const Ink& Tone,bool Earth)
    {
        const FQuat Q(V::UpVector,Turn);
        const double Sunk=Earth?6.:0.;
        Kit.Solid(Id,Foot+Lift(Half.Z-Sunk*.5),Half+Lift(Sunk*.5),Tone,Q);
        if(!Ornate)return;
        for(const double S:{-1.,1.})
        {
            Kit.Box(Id,Foot+Lift(Half.Z)+Q.GetAxisY()*(S*(Half.Y-6.)),V(Half.X+1.8,5.,Half.Z+1.2),Lacquer,Q);
            Kit.Box(Id,Foot+Lift(Half.Z)+Q.GetAxisX()*(S*(Half.X-6.)),V(5.,Half.Y+1.5,Half.Z+1.),Lacquer,Q);
            Flame(Id,Foot+Q.GetAxisX()*(S*(Half.X+1.))+Lift(Half.Z*.55),Q.GetAxisX()*S,Half.Z*.62,Gilt,Candle);
        }
    }
    // A maple leaf on one sheet: five points with notches between them, cupped about the stalk.
    void Star(int Id,V Root,V Tip,V Sky,const Ink& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Run=Tip-Root,Side=(Sky^Run).GetSafeNormal()*Run.Size(),Over=(Run^Side).GetSafeNormal();
        // Along the leaf and across it, round from one lower point to the other.
        static constexpr double Outline[][2]={{-.1,-.34},{.16,-.28},{.42,-.62},{.48,-.22},{1.,0.},{.48,.22},{.42,.62},{.16,.28},{-.1,.34}};
        const int K=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Root),Kit.Heading.RotateVector(Over),Shade(Tone,-.2));
        for(int J=0;J<9;++J)
        {
            const double* Mark=Outline[J];
            const bool Point=J%2==0;
            Mesh.Vertex(Kit.At(Root+Run*Mark[0]+Side*Mark[1]-Over*(Point?.09*Run.Size():0.)),
                Kit.Heading.RotateVector((Over+Side.GetSafeNormal()*(.6*Mark[1])).GetSafeNormal()),Shade(Tone,Point?.16:-.06));
            if(J)Mesh.Tri(K,K+J+1,K+J);
        }
    }
    // A floating leaf with a notch, turned up at its rim.
    void LilyPad(int Id,V Middle,double Broad,double Turn,const Ink& Leaf)
    {
        Weave(Id,2,11,Unrolled|ShutTip,-.2,[&](int R,int K)
        {
            if(R==2)return FKnot{Middle,Shade(Leaf,-.2)};
            const double A=Turn+Tau*(.04+.92*K/11.);
            return FKnot{Middle+V(cos(A),sin(A),0)*(Broad*(R?.8:K%2?.97:1.03))+Lift(R?.4:K%2?1.9:2.8),Shade(Leaf,R?K%2?-.1:.08:K%2?.12:.3)};
        });
    }
    // An open flower with two rounds of petals about a gilt heart.
    void Lotus(int Id,V Middle,double Broad)
    {
        if(!Ornate)return;
        const Ink Warm=Blend(Plaster,Cinnabar,.35);
        for(int K=0;K<12;++K)
        {
            const bool Inner=K>6;
            const double A=Inner?Tau*(K-6.6)/5.:Tau*K/7.,Long=(Inner?.66:1.)*Broad;
            const V Way(cos(A),sin(A),0);
            Tongue(Id,Middle+Way*(.1*Broad)+Lift(.08*Broad),Middle+Way*Long+Lift((Inner?.66:.34)*Broad),Way*(.1*Broad)-Lift(.1*Broad),
                (V::UpVector-Way*.35).GetSafeNormal(),.27*Broad,.05*Broad,Plaster,Warm,3);
        }
        Cast(Id,Middle+Lift(.12*Broad),{{.15*Broad,0.,Honey},{.13*Broad,.17*Broad,Gilt},{0.,.24*Broad,Gilt}},8,-1.);
    }
    // A length of bamboo, cut off at both ends, with a ring at every joint.
    void Culm(int Id,V A,V B,double Girth,int Joints)
    {
        if(!Ornate)return;
        const double Long=(B-A).Size();
        const Ink Pale=Shade(Sprout,.3),Dim=Shade(Sprout,-.2);
        TArray<FHoop> Rows;
        Rows.Add(FHoop{0.,0.,Straw});
        Rows.Add(FHoop{Girth,0.,Straw});
        Rows.Add(FHoop{Girth,.2,Sprout});
        for(int K=0;K<Joints;++K)
        {
            const double Z=Long*(K+.6)/Joints;
            Rows.Add(FHoop{.95*Girth,Z-2.,Sprout});
            Rows.Add(FHoop{1.14*Girth,Z-.4,Pale});
            Rows.Add(FHoop{1.06*Girth,Z+.8,Dim});
            Rows.Add(FHoop{.95*Girth,Z+2.4,Sprout});
        }
        Rows.Add(FHoop{Girth,Long-.2,Sprout});
        Rows.Add(FHoop{Girth,Long,Straw});
        Rows.Add(FHoop{0.,Long,Straw});
        Cast(Id,A,Rows,10,.3,FQuat::FindBetweenNormals(V::UpVector,(B-A)/Long));
    }
    // Living wood. It tapers along its nodes to a point, swells at the joints and is roped with
    // bark. A trunk spreads where it takes root.
    void Bough(int Id,TConstArrayView<V> Nodes,double Thick,double Thin,int Rows,int Cols,double Flare,int Key)
    {
        if(!Ornate)return;
        Weave(Id,Rows,Cols,ShutTip,-.2,[&](int R,int K)
        {
            if(R==Rows)return FKnot{Curve(Nodes,1.),Umber};
            // Rows crowd together at the foot, where a trunk changes fastest.
            const double U=FMath::Pow(double(R)/Rows,Flare>0.?1.5:1.),A=Tau*K/Cols;
            const V Run=(Curve(Nodes,U+.01)-Curve(Nodes,U-.01)).GetSafeNormal(),Sky(.936,.309,.169),Over=(Sky-Run*(Sky|Run)).GetSafeNormal();
            const double Cord=cos(3.*A+6.*U+Key),Root=Flare*exp(-13.*U)*(1.+.45*cos(4.*A+Key));
            const double Girth=FMath::Lerp(Thick,Thin,FMath::Pow(U,.8))*(1.+.08*sin(9.*U+Key)+.05*cos(2.*A+5.*U+Key)+.05*Cord+Root);
            return FKnot{Curve(Nodes,U)+((Over^Run)*cos(A)+Over*sin(A))*Girth,Shade(Umber,.16*Cord+.12*U-.1)};
        });
    }
    // One cushion of maple, flat below and heaped above. It is darkest underneath and in the
    // folds, and leaves break up its rim.
    void Crown(int Id,V Center,V Size,const Ink& Leaf,int Key)
    {
        if(!Ornate)return;
        // Four columns to a heap, so that each of them is round and not a wedge.
        constexpr int Tiers=6,Cols=20;
        static constexpr double Reach[]={0.,.6,.95,1.,.8,.46,0.},Rise[]={-.52,-.68,-.32,.14,.58,.88,.98};
        const double Phase=UE_DOUBLE_PI*Chance(Key);
        auto Rind=[&](int R,double W)
        {
            // A wave that is folded at zero swells in five heaps with a crease between them.
            const bool Middle=R==0 || R==Tiers;
            const double A=Tau*W,Heap=Middle?.6:FMath::Abs(sin(2.5*A+Phase+.75*R)),Full=Reach[R]*(.84+.2*Heap);
            return FKnot{Center+V(cos(A)*Size.X*Full,sin(A)*Size.Y*Full,Size.Z*(Rise[R]+(R>2?.16*Heap:0.))),
                         Shade(Leaf,-.36+.5*Soft(-.6,.9,Rise[R])+.3*(Heap-.6))};
        };
        Weave(Id,Tiers,Cols,ShutFoot|ShutTip,-.1,[&](int R,int K){return Rind(R,double(K)/Cols);});
        for(int N=0;N<11;++N)
        {
            const int R=2+N%3;
            const FKnot Seat=Rind(R,.618*N+.1*Chance(Key+N));
            const V Out=((Seat.P-Center)/(Size*Size)).GetSafeNormal(),Aside=(Out^V::UpVector).GetSafeNormal();
            // It lies on the skin, points down and out over the rim, and turns to one side or the other.
            const V Fall=(Out^Aside).GetSafeNormal(),Down=Fall.Z>0.?-Fall:Fall;
            const V Way=(Down+Out*.45+Aside*(1.5*Chance(Key+N+30)-.75)).GetSafeNormal()*((.2+.09*Chance(Key+N+60))*Size.X);
            Star(Id,Seat.P-Out*.6+Way*-.1,Seat.P+Way,Out,Shade(N%3?Leaf:Maples[(Key+N)%3],.06));
        }
    }
    // A flame-coloured maple. The trunk is solid and the leaves are not.
    int Maple(V Foot,double Size,double Turn,int On=INDEX_NONE)
    {
        const int Id=Thing(EPart::Timber,On);
        Body(Id,Foot+V(-12,-12,On==INDEX_NONE?-20.:0.),Foot+V(12,12,190.*Size));
        if(!Ornate)return Id;
        const FQuat Q(V::UpVector,Turn);
        const V Knee=Foot+Q.RotateVector(V(9,3,92))*Size,Fork=Foot+Q.RotateVector(V(-5,10,185))*Size;
        const int Key=FMath::RoundToInt32(100.*Turn);
        const V Trunk[]={Foot-Lift(6),Foot+Q.RotateVector(V(3,1,34))*Size,Knee,Fork-Q.RotateVector(V(-3,-3,42))*Size,Fork+Lift(8.*Size)};
        Bough(Id,Trunk,11.5*Size,7.*Size,11,12,.75,Key);
        for(int K=0;K<5;++K)
        {
            const double A=K*Tau/5.+.4,Reach=(82.+17.*(K%3))*Size;
            const V Tip=Fork+Q.RotateVector(V(cos(A)*Reach,sin(A)*Reach,(62.+23.*(K%2))*Size)),Root=Fork-Lift(9.*Size*K);
            const V Limb[]={Root,Root+(Tip-Root)*.38+Lift((K%2?-7.:5.)*Size),Root+(Tip-Root)*.74+Lift((K%2?3.:-7.)*Size),Tip};
            Bough(Id,Limb,5.6*Size,2.6*Size,6,7,0.,Key+K);
            Crown(Id,Tip+Lift(9.*Size),V(66,60,31)*Size,Maples[K%3],Key+31*K);
            Crown(Id,Tip+Q.RotateVector(V(cos(A+.8)*42.,sin(A+.8)*42.,31.))*Size,V(46,49,25)*Size,Maples[(K+1)%3],Key+31*K+13);
        }
        Crown(Id,Fork+Lift(118.*Size),V(72,76,38)*Size,Maples[1],Key+211);
        Crown(Id,Fork+Lift(150.*Size),V(42,40,24)*Size,Maples[0],Key+223);
        return Id;
    }

    // ---- The gatehouse ---------------------------------------------------------------

    // One pair of flight feathers in low relief. A knot gives the distance from the
    // centre of the gate, height above ground and half-width measured vertically.
    // Both edges sink into the lacquer. Reverse the section on the other wing so
    // the beaten face looks out at the road on both sides.
    void Pinions(int Id,double X,TConstArrayView<V> Knots,double Rise,const Ink& Root,const Ink& Tip)
    {
        const int Rows=4*(Knots.Num()-1);
        for(const double Hand:{-1.,1.})
        {
            Weave(Id,Rows,4,Unrolled|ShutFoot|ShutTip,.35,[&](int R,int K)
            {
                const double U=double(R)/Rows;
                const V Stroke=Curve(Knots,U);
                const double Across=Hand*(1.-.5*K);
                const double Relief=Rise*FMath::Min(1.,Stroke.Z*.24)*(1.-Across*Across);
                const Ink Tone=Blend(Root,Tip,Soft(.04,.84,U));
                const V Point(X-.18+Relief,Hand*Stroke.X,Stroke.Y+Across*Stroke.Z);
                return FKnot{Point,Shade(Tone,.16+.18*Across-.46*Across*Across)};
            });
        }
    }

    // A single winged ember spans the bridge. A deep blue-green field sets the
    // gold apart from the red guard rail. The sun closes over the roots of all
    // six feathers, with the same three tongues as the standards below.
    void WingedEmber(int Id)
    {
        if(!Ornate)return;
        const V Out(1,0,0);
        const Ink Lake(0x103d40,.36f,.16f),Amber(0xf77b25,.34f,.4f,.24f),Gold(0xffda73,.32f,.42f,.28f);
        Batten(Id,V(1760,-162,408),V(1760,162,408),Out,V::UpVector,35.,4.5,Lake,0,true);
        Frame(Id,RunY(1748,-162,162,1),1.,-157.,157.,377.,439.,3.4,3.2,Gilt);
        const V Leading[]={{27,406,0},{53,422,9},{84,426,8},{119,423,6},{153,435,0}};
        const V Middle[]={{26,397,0},{56,405,6},{84,408,6},{112,409,4},{142,418,0}};
        const V Trailing[]={{30,386,0},{52,390,5},{74,394,4},{99,398,0}};
        Pinions(Id,1764.5,Leading,4.8,Amber,Gold);
        Pinions(Id,1764.5,Middle,3.6,Cinnabar,Amber);
        Pinions(Id,1764.5,Trailing,3.,Amber,Gold);
        const V Sun(1764,0,408);
        Cast(Id,Sun,{{42.,-4.,Bronze},{42.,4.,Bronze},{40.,6.6,Gilt},{38.,8.,Gold},{35.,7.6,Gilt},
                     {33.,5.,Lacquer},{29.,5.6,Cinnabar},{18.,6.8,Vermilion},{0.,7.2,Ember}},
             36,.48,FQuat::FindBetweenNormals(V::UpVector,Out));
        Flame(Id,Sun+Out*7.4-Lift(21.),Out,35.,Gold,Candle);
    }

    void Gatehouse()
    {
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            GateWall[K]=Wall(EPart::Masonry,RunY(1745,S*160,S*605,1),EFace::Stone);
            FrontWall[K]=Wall(EPart::Masonry,RunY(1745,S*605,S*1005,1),EFace::Stone,Gap(S*725,S*885,100,250));
            FrontEnd[K]=Wall(EPart::Masonry,RunY(1745,S*1005,S*1420,1),EFace::Stone);
            CourtPier[K]=Wall(EPart::Masonry,RunY(1315,S*160,S*605,-1),EFace::Stone);
            CourtDoor[K]=Wall(EPart::Masonry,RunY(1315,S*605,S*1005,-1),EFace::Stone,Gap(S*715,S*895,0,250));
            CourtEnd[K]=Wall(EPart::Masonry,RunY(1315,S*1005,S*1420,-1),EFace::Stone);
            PassWall[K]=Wall(EPart::Masonry,RunX(S*175,1330,1730,-S),EFace::Stone,Gap(1350,1530,0,250));
            Partition[K]=Wall(EPart::Timber,RunX(S*605,1330,1730,S),EFace::Screen,Gap(1430,1630,0,250));
            EndWall[K]=Wall(EPart::Masonry,RunX(S*1405,1330,1730,S),EFace::Stone,K?Gap(1440,1620,0,250):Gap(1450,1610,100,250));

            const V In(0,-S,0);
            Quoins(GateWall[K],V(1760,S*160,0),V(1,0,0),In);
            Quoins(CourtPier[K],V(1300,S*160,0),V(-1,0,0),In);

            // A leaf of the gate, folded back in the passage. It hangs clear of the ground on three
            // hinges. A strap runs across the boards and is clasped round their edge, and behind
            // that a knuckle turns on a staple in the wall.
            const int Leaf=Kit.Panel(EPart::Timber,220);
            Mass(Leaf,V(1534,S*139,6),V(1686,S*148,268),Walnut);
            Rest(Leaf,{PassWall[K],GateWall[K]});
            const Ink Beaten=Shade(Iron,.3);
            for(const double Z:{42.,140.,238.})
            {
                Strap(Leaf,V(1686,S*139,Z),V(1535,S*139,Z),In,8.,2.5);
                Trim(Leaf,V(1685,S*136.2,Z-8.),V(1688.4,S*149,Z+8.),Iron);
                Cast(Leaf,V(1690,S*151.4,Z),{{0.,-9.6,Iron},{3.2,-8.4,Beaten},{3.2,8.4,Beaten},{0.,9.6,Iron}},10,.4);
                Spar(Leaf,V(1690,S*152,Z),V(1692,S*164,Z),3.,3.4,Iron);
            }
            for(int J=0;J<4;++J)
            {
                const double X=1553.+38.*J;
                Batten(Leaf,V(X,S*139,46),V(X,S*139,234),In,V(1,0,0),1.,1.4,Umber);
                for(const double Z:{42.,140.,238.})Stud(Leaf,V(X,S*136.4,Z),In,4.8,3.4,Gilt,10);
            }
            Stud(Leaf,V(1560,S*138.,121),In,5.4,3.6,Gilt,10);
            Ring(Leaf,V(1560,S*135.5,112),In,9,1.8,Gilt,16);
        }

        // The great arch meets its jambs 205 up and crowns at 318, front and back.
        for(int K=0;K<2;++K)
        {
            const double Near=K?1300.:1690.,Far=Near+70.;
            const int Id=GateArch[K]=Kit.Panel(EPart::Masonry);
            Body(Id,V(Near,-160,312),V(Far,160,Storey));
            for(const double S:{-1.,1.})
            {
                Body(Id,V(Near,S*96,272),V(Far,S*160,312));
                Body(Id,V(Near,S*128,238),V(Far,S*160,272));
            }
            for(int J=0;J<2;++J)Kit.RestOn(Id,K?CourtPier[J]:GateWall[J]);
            if(!Ornate)continue;
            constexpr double Radius=169.8,Middle=148.2,Swing=1.2296;
            constexpr int Blocks=9,Cuts=2*Blocks;
            // The stones of the face go right through under the arch. Each follows the curve and
            // is rounded off at its joints, with a skin of mortar behind them.
            Veneer(Id,Cuts,1,[&](int R,int N)
            {
                const double A=Swing*(2.*R/Cuts-1.);
                return FSpot{V(N?Far:Near,(Radius+1.9)*sin(A),Middle+(Radius+1.9)*cos(A)),V(0,-sin(A),-cos(A)),Mortar};
            });
            static constexpr double Course[][3]={{.015,1.5,-.8},{.07,0.,-.35},{.36,0.,0.},{.64,0.,0.},{.93,0.,.35},{.985,1.5,.8}};
            for(int J=0;J<Blocks;++J)
            {
                const Ink Tone=Shade(Stones[2],J%2?0.:-.16);
                Veneer(Id,5,1,[&](int R,int N)
                {
                    const double* Row=Course[R];
                    const double A=Swing*(2.*(J+Row[0])/Blocks-1.);
                    return FSpot{V(N?Far:Near,(Radius+Row[1])*sin(A),Middle+(Radius+Row[1])*cos(A)),
                                 V(0,Row[2]*cos(A)-sin(A),-Row[2]*sin(A)-cos(A)),Row[1]>0.?Shade(Tone,-.3):Tone};
                });
            }
            for(const double S:{-1.,1.})
            {
                // The wall over it is one field, so its courses run on from side to side.
                const double X=S>0.?Far:Near;
                TArray<FKnot> Knots;
                TArray<int> Faces;
                for(const double Y:{-160.,160.})Knots.Add(FKnot{V(X,Y,Storey),Stones[3]});
                for(int J=0;J<=Cuts;++J)
                {
                    const double A=Swing*(2.*J/Cuts-1.);
                    Knots.Add(FKnot{V(X,Radius*sin(A),Middle+Radius*cos(A)),Shade(Stones[3],-.14)});
                }
                auto Tri=[&](int A,int B,int D){Faces.Add(A);Faces.Add(S>0.?B:D);Faces.Add(S>0.?D:B);};
                Tri(0,2+Blocks,1);
                for(int J=0;J<Cuts;++J)Tri(J<Blocks?0:1,2+J,3+J);
                Weld(Id,Knots,Faces,.5);
            }
            Voussoirs(Id,RunY(K?1315.:1745.,-160,160,K?-1:1),20.,0,160,205,318,31,!K);
        }

        Span=Floor(1300,1760,-175,175,Deck,ETread::Boards,{GateArch[0],GateArch[1],PassWall[0],PassWall[1]});
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            Guard[K]=Floor(1300,1760,S*175,S*605,Deck,ETread::Boards,{GateWall[K],CourtPier[K],PassWall[K],Partition[K]});
            Wing[K]=Floor(1300,1760,S*605,S*1005,Deck,ETread::Boards,{Partition[K],FrontWall[K],CourtDoor[K]});
            Corner[K]=Floor(1300,1760,S*1005,S*1420,Deck,ETread::Boards,{FrontEnd[K],CourtEnd[K],EndWall[K]});
            // Lamps hang from the floor above, clear of the chests and the ways between.
            Lamp(Guard[K],V(1460,S*400,346),24,17);
            Lamp(Wing[K],V(1530,S*790,346),24,17);
            Lamp(Corner[K],V(1530,S*1210,346),24,19);
        }
        Lamp(Span,V(1530,0,346),22,21);
    }

    // The deck over the gate and the drum loft beside it, under one long roof.
    void Bridge()
    {
        const int Middle[]={Span,Guard[0]};
        for(int K=0;K<2;++K)for(const double S:{1.,-1.})
        {
            const int Id=Kit.Panel(EPart::Timber);
            const FRun W=RunY(S>0.?1748.:1312.,K?-605.:-175.,K?-175.:175.,S,Deck);
            const bool Front=!K && S>0.;
            Rail(Id,W,12.,95.,Front);
            Kit.RestOn(Id,Middle[K]);
            if(Front)WingedEmber(Id);
        }
        const int Near=Portal(-175,{1312,1748},14,Deck,588,610,{Span,Guard[0]});
        const int Far=Portal(-593,{1312,1748},14,Deck,588,610,{Guard[0]});
        constexpr double Seam=477./827.;
        for(const double S:{1.,-1.})
        {
            FSlope E={V(1530,0,806),V(S,0,0),V(0,1,0),-652,-652,175,175,300,222};
            E.CurlA=24.;
            const int Outer=Eave(E,0,Seam,10,5,0,{Far,Near});
            const int Inner=Eave(E,Seam,1,7,5,0,{Near,Tower[2]});
            // The body of the bow gable over the gate. It is drawn at the end of this loop.
            if(S>0.)
            {
                Body(Inner,V(1760,-118,604),V(1878,118,632));
                Body(Inner,V(1760,-62,632),V(1878,62,664));
            }
            if(!Ornate)continue;
            // Both halves carry a ridge, so that one still has it when the other is gone. Their
            // ends are a hair apart and never share a plane.
            Ridge(Outer,V(1530+S*4.,-656.-.5*S,812),V(1530+S*4.,-175,812),23.,false);
            Ridge(Inner,V(1530+S*4.,-175,812),V(1530+S*4.,175.+.5*S,812),23.,false);
            // The open end of the roof: a plaster gable, barge boards and a pendant.
            Shard(Outer,V(1530,-600,612),V(1530+S*236.,-600,612),V(1530,-600,784),Plaster,V(0,-1,0));
            Shard(Outer,V(1530,-586,612),V(1530+S*236.,-586,612),V(1530,-586,784),Lime,V(0,1,0));
            // Each barge board is one plank that sags with the tiles.
            Mould(Outer,[&](double U){return E.At(0,U,-10.)-V(0,3,0);},8,V::UpVector,Plank(3.4,12.,Vermilion));
            if(S<0.)continue;
            Crest(Outer,V(1530,-660,768),V(0,-1,0),25.);
            Jewel(Outer,V(1530,-656,838),15.5);
            Blaze(Outer,V(1530,-656,848),V(1,0,0),40.,Vermilion,Ember);
            Spar(Outer,V(1530,-603,612),V(1530,-603,780),3.,5.,Lacquer);
            // Lanterns hang from the ridge, well over the heads of anyone who crosses.
            Lamp(Outer,V(1530,-400,800),70,18);
            Lamp(Inner,V(1530,0,800),70,18);

            // A bow gable breaks the eave over the gate, with the crest behind it. U runs across
            // it from -1 to 1, and Sky is the way its back faces there.
            constexpr int Steps=14,Fine=2*Steps;
            auto Bow=[](double U){return 600.+74.*FMath::Pow(FMath::Max(0.,.5+.5*cos(U*UE_DOUBLE_PI)),1.15)+9.*FMath::Pow(FMath::Abs(U),6.);};
            auto On=[&](double U,double X,double Proud){return V(X,172.*U,Bow(U)+Proud);};
            auto Sky=[&](double U){return V(0,(Bow(U-.01)-Bow(U+.01))/3.44,1.).GetSafeNormal();};
            auto Glaze=[&](double U,double Lit){return Ink(FMath::Lerp(Jet,Jade,float(.25+.6*FMath::Abs(U)))*float(Lit),.36f,.16f);};
            // Four courses of tile on its back, and a plaster belly.
            Veneer(Inner,Fine,7,[&](int R,int N)
            {
                const double U=2.*R/Fine-1.;
                const int Low=N%2;
                return FSpot{On(U,1690.+48.*(N/2+Low),Low?8.:3.),Sky(U)+V(Low?.45:-.1,0,0),Glaze(U,Low?1.14:.66)};
            });
            Veneer(Inner,Fine,1,[&](int R,int N)
            {
                const double U=2.*R/Fine-1.;
                return FSpot{On(U,N?1882.:1760.,-12.),-Sky(U),Plaster};
            });
            // A gilt bead over a red board. Each line of them has its place, how high it lies,
            // and how far it looks out and up.
            static constexpr double Lines[][4]={{1877.,8.6,.3,1.},{1884.,7.,1.,.7},{1885.4,2.,1.,.05},{1884.,-2.7,1.,-.6},
                {1883.6,-3.1,1.,.5},{1884.6,-6.2,1.,.05},{1884.2,-14.,1.,-.1},{1880.,-16.5,.5,-1.}};
            Veneer(Inner,Fine,7,[&](int R,int N)
            {
                const double U=2.*R/Fine-1.;
                const double* Line=Lines[N];
                return FSpot{On(U,Line[0],Line[1]),V(Line[2],0,0)+Sky(U)*Line[3],Shade(N<4?Gilt:Vermilion,N%4==1?.08:N%4==3?-.18:0.)};
            });
            Veneer(Inner,Fine,1,[&](int R,int N)
            {
                const double U=2.*R/Fine-1.;
                return FSpot{V(1866,172.*U,N?FMath::Max(598.5,Bow(U)-12.):598.),V(1,0,0),Lacquer};
            });
            for(int J=0;J<=Steps;++J)
            {
                const double U=2.*J/Steps-1.;
                const V Over=Sky(U),Aside(0,Over.Z,-Over.Y);
                Veneer(Inner,1,3,[&](int R,int N)
                {
                    const double A=UE_DOUBLE_PI*N/3.;
                    return FSpot{On(U,R?1884.:1700.,4.)+Over*(11.6*sin(A))-Aside*(5.8*cos(A)),Over*(.55*sin(A))-Aside*cos(A),Glaze(U,1.2*(.78+.3*sin(A)))};
                });
                Stud(Inner,On(U,1886.2,8.6),V(1,0,0),6.6,2.4,Glaze(U,1.7));
            }
            for(const double Hand:{-1.,1.})Stud(Inner,V(1886.6,Hand*170.,603.),V(1,0,0),11.5,5.,Gilt,14);
            // At the bow the feathers turn down to follow the tiles.
            const V Sweep[]={{26,637,0},{41,632,5.5},{57,622,5},{73,612,4},{96,603,0}};
            const V Flick[]={{17,615,0},{31,617,4},{48,611,4},{66,603,0}};
            Pinions(Inner,1866.,Sweep,3.4,Gilt,Candle);
            Pinions(Inner,1866.,Flick,2.7,Vermilion,Gilt);
            Flame(Inner,V(1868,0,604),V(1,0,0),36.,Gilt,Candle);
            Jewel(Inner,V(1878,0,692),10.5,12);
        }
    }

    // The +Y gate tower: a chamber that the ring passes through, and the watch deck on it.
    void Watchtower()
    {
        Tower[0]=Wall(EPart::Timber,RunY(1745,175,605,1,Deck),EFace::Screen,Gap(290,490,95,235));
        Tower[1]=Wall(EPart::Timber,RunY(1315,175,605,-1,Deck),EFace::Screen,Gap(290,490,95,235));
        Tower[2]=Wall(EPart::Timber,RunX(190,1330,1730,-1,Deck),EFace::Screen,Gap(1420,1640,0,250));
        Tower[3]=Wall(EPart::Timber,RunX(590,1330,1730,1,Deck),EFace::Screen,Gap(1350,1560,0,250));
        for(const int Id:Tower)Kit.RestOn(Id,Guard[1]);
        Lofty=Floor(1300,1760,175,605,Watch,ETread::Boards,{Tower[0],Tower[1],Tower[2],Tower[3]});
        Lamp(Lofty,V(1600,450,708),10,19);

        const V Foot(1620,1165,Deck);
        const int Up=Kit.Stairs(Foot,-Quarter,Climb,Deck,200,Honey,Lacquer);
        Rest(Up,{Corner[1],Lofty});
        Banister(Up,Foot,-Quarter,-95.);

        // The rail is open beside the stair, and at the back for a leap to the lower eave.
        auto Breast=[&](const FRun& W)
        {
            const int Id=Kit.Panel(EPart::Timber);
            Rail(Id,W);
            Kit.RestOn(Id,Lofty);
            return Id;
        };
        const int Front=Breast(RunY(1752,175,605,1,Watch));
        Breast(RunY(1308,175,480,-1,Watch));
        Breast(RunX(183,1316,1744,-1,Watch));
        Breast(RunX(597,1316,1513,1,Watch));
        Crest(Front,V(1764,390,767),V(1,0,0),37.);

        const int Posts[]={Portal(189,{1314,1746},13,Watch,1024,1050,{Lofty}),Portal(591,{1314,1746},13,Watch,1024,1050,{Lofty})};
        Lamp(Posts[0],V(1530,189,1030),16,20);
        for(const double S:{1.,-1.})
        {
            FSlope E={V(S>0.?1760.:1300.,0,706),V(S,0,0),V(0,1,0),175,142,605,640,112,72};
            E.CurlA=E.CurlB=22.;
            const int Id=Eave(E,0,1,10,3,0,{S>0.?Tower[0]:Tower[1],Lofty});
            // Nothing meets this eave at either end, so a board closes each of them.
            for(const double T:{0.,1.})
                Mould(Id,[&](double U){return E.At(T,U,-7.);},4,V::UpVector,Plank(1.8,10.,Vermilion));
            if(S>0.)for(const double T:{.07,.93})Lamp(Id,E.At(T,.72,-13.),7,15);
        }

        const V Crown(1530,390,1196);
        int Sides[4]={};
        for(int K=0;K<4;++K)
        {
            const FSlope E=Slope(K,Crown,FVector2D(100,90),FVector2D(350,335),226,44);
            Sides[K]=Eave(E,0,1,14,5,0,{Posts[0],Posts[1]});
            if(K>1)continue;
            Hip(Sides[K],E,false,32);
            Hip(Sides[K],E,true,32);
        }
        // A lit clerestory with a roof of its own ends in the tallest finial of the gate.
        const int Cap=Kit.Panel(EPart::Roof);
        Mass(Cap,V(1442,312,1172),V(1618,468,1262),Plaster);
        // Three steps follow that roof from its lip to the finial.
        Body(Cap,V(1340,210,1250),V(1720,570,1284));
        Body(Cap,V(1406,276,1284),V(1654,504,1334));
        Body(Cap,V(1468,332,1334),V(1592,448,1392));
        Rest(Cap,{Sides[0],Sides[1],Sides[2],Sides[3]});
        if(!Ornate)return;
        // A board closes the ceiling of the deck, where the four slopes meet the clerestory.
        Trim(Cap,V(1424,294,1167),V(1636,486,1176),Cinnabar);
        for(const double S:{-1.,1.})
        {
            for(const FRun& W:{RunY(1530+S*(88.-Skin),312,468,S,1172),RunX(390+S*(78.-Skin),1442,1618,S,1172)})
            {
                Pane(Cap,W,Skin+1.,W.From+14.,W.To-14.,30.,84.,Paper,Candle);
                for(int J=0;J<=6;++J)
                {
                    const double U=FMath::Lerp(W.From+14.,W.To-14.,J/6.);
                    Pane(Cap,W,Skin+2.,U-1.6,U+1.6,30.,84.,Soot,Soot);
                }
                Trim(Cap,W.At(W.From,Skin,84),W.At(W.To,Skin+5.,91),Vermilion);
                Trim(Cap,W.At(W.From,Skin,20),W.At(W.To,Skin+5.,30),Vermilion);
            }
            for(const double Y:{312.,468.})Trim(Cap,V(1530+S*88.-6.,Y-6.,1172),V(1530+S*88.+6.,Y+6.,1262),Vermilion);
        }
        const V Peak(1530,390,1424);
        for(int K=0;K<4;++K)Tiles(Cap,Slope(K,Peak,FVector2D(10,10),FVector2D(206,196),164,30),0,1,8,4,.3,4);
        Spire(Cap,Peak,17.,36.);
    }

    // Open decks at both ends of the gatehouse, with shields to shoot between.
    void WingDecks()
    {
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            auto Battery=[&](const FRun& W,int Count,double Broad,int On)
            {
                const int Id=Kit.Panel(EPart::Timber);
                Rail(Id,W,12.);
                if(Count)Shields(Id,W,Count,Broad);
                Kit.RestOn(Id,On);
                return Id;
            };
            const int Near=Battery(RunY(1748,S*605,S*1005,1,Deck),2,92,Wing[K]);
            const int Far=Battery(RunY(1748,S*1005,S*1420,1,Deck),2,92,Corner[K]);
            Battery(RunX(S*1408,1300,1736,S,Deck),1,92,Corner[K]);
            Kit.RestOn(Battery(RunY(1312,S*605,S*1080,-1,Deck),0,0,Wing[K]),Corner[K]);
            Banner(Near,V(1748,S*805,Deck+92.),V(0,S,0),392,292,74,K?Cinnabar:Hem);
            Banner(Far,V(1748,S*1405,Deck+92.),V(0,-S,0),470,338,82,Vermilion);
        }
    }

    // Two archer galleries at 360, over arcades. The -Y one has a stone wall behind it with
    // a postern. The +Y one is open on both sides, so the garden runs in under it.
    void Galleries()
    {
        constexpr double Seams[]={1300.,865.,430.,-10.,-450.};
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            for(int J=0;J<3;++J)
            {
                const double X=Seams[J+1];
                const int Id=Bent[K][J]=Kit.Panel(EPart::Timber);
                Post(Id,X,S*1100,0,Storey,20,Cinnabar,true);
                if(K)Post(Id,X,S*1400,0,Storey,20,Cinnabar,true);
                Mass(Id,V(X-14.,S*1120,304),V(X+14.,S*1380,Storey),Lacquer);
                for(const double Y:{1120.,1380.})
                    Knee(Id,V(X,S*Y,256),V(X,S*(Y<1200.?Y+52.:Y-52.),308),V(X,S*Y,308),5.,6.,Vermilion);
                Lamp(Id,V(X,S*1250,306),7,17);
            }
            EndArch[K]=Wall(EPart::Masonry,RunY(-435,S*1080,S*1420,-1),EFace::Stone,Gap(S*1150,S*1350,0,250));
            for(int J=0;J<4;++J)
            {
                Gallery[K][J]=Floor(Seams[J+1],Seams[J],S*1080,S*1420,Deck,ETread::Boards,{J<3?Bent[K][J]:EndArch[K],J?Bent[K][J-1]:CourtEnd[K]});
                if(K)continue;
                Curtain[J]=Wall(EPart::Masonry,RunX(-1405,J<3?Seams[J+1]:-420.,Seams[J],-1),EFace::Stone,J==2?Gap(110,290,0,250):FHole());
                Kit.RestOn(Gallery[K][J],Curtain[J]);
            }

            auto Side=[&](int J,double Y,double X0,double X1,double Out,int Count)
            {
                const int Id=Kit.Panel(EPart::Timber);
                const FRun W=RunX(Y,X0,X1,Out,Deck);
                Rail(Id,W,Count?10.:8.);
                if(Count)Shields(Id,W,Count,96);
                Kit.RestOn(Id,Gallery[K][J]);
                return Id;
            };
            // Outer side. On +Y it is open at the head of the garden stair.
            for(int J=0;J<4;++J)
            {
                const bool Head=K && J==2;
                const int Id=Side(J,S*1410,Seams[J+1],Head?200.:Seams[J],S,Head?1:2);
                if(J==1)Banner(Id,V(Seams[1]-8.,S*1410,Deck+90.),V(-1,0,0),430,316,76,K?Vermilion:Cinnabar);
            }
            // Court side. Past X=60 there is no rail, and it is a short leap down to the court.
            // On -Y it stops on each side of the landing of the court stair.
            Side(0,S*1088,K?865.:1132.,1300,-S,0);
            Side(1,S*1088,430,K?865.:908.,-S,0);
            Side(2,S*1088,60,430,-S,0);
            const int End=Kit.Panel(EPart::Timber);
            Rail(End,RunY(-440,S*1080,S*1420,-1,Deck),10.);
            Kit.RestOn(End,Gallery[K][3]);
        }
    }

    // Three flights in the open. The two on the flanks end on a landing over a stone pier.
    void Flights()
    {
        const int Grand=Flight(V(460,0,0),UE_DOUBLE_PI,420);
        // A carpet leads the eye from the gate up to the hall. The kit cuts 22 treads.
        constexpr int Treads=22;
        for(int K=0;K<Treads;++K)
        {
            const double X0=460.7-Climb*K/Treads,X1=460.-Climb*(K+1)/Treads,Z0=Deck*K/Treads+.6,Z1=Deck*(K+1)/Treads+.6;
            Card(Grand,V(X0,-62,Z0),V(X0,62,Z0),V(X0,62,Z1),V(X0,-62,Z1),Cinnabar,V(1,0,0));
            Card(Grand,V(X0,-62,Z1),V(X0,62,Z1),V(X1,62,Z1),V(X1,-62,Z1),Cinnabar,V::UpVector);
        }
        const FQuat Level(V::UpVector,UE_DOUBLE_PI),Pitch=Level*FQuat(V::RightVector,-atan2(Deck,Climb));
        const double Long=FMath::Sqrt(Climb*Climb+Deck*Deck)*.5;
        for(int K=0;K<2;++K)
        {
            // Sloping cheeks keep the grand stair a little sheltered from both sides.
            const double S=Way(K);
            const int Id=Kit.Panel(EPart::Masonry);
            const V Middle(180,S*225,180);
            Kit.Solid(Id,Middle-Pitch.GetAxisZ()*122.,V(Long,14,181),Mortar,Pitch);
            Mass(Id,V(456,S*207,-20),V(520,S*245,104),Stones[1]);
            if(!Ornate)continue;
            Kit.Box(Id,Middle+Pitch.GetAxisZ()*61.,V(Long,18.,4.),Coping,Pitch);
            for(const double Y:{209.4,240.6})Fill(Id,V(460,0,0),V(-1,0,0),V(0,S*Y,0),64,Y<225.?-1.:1.);
            Capstone(Id,V(451,S*202,98),V(525,S*250,108),Coping);
            Crest(Id,V(521,S*226,66),V(1,0,0),15.);
            Cast(Id,V(488,S*226,107.6),{{11.,0.,Iron},{13.,3.4,Iron},{20.,9.,Shade(Iron,.3)},{24.,16.4,Shade(Iron,.3)},{25.2,20.,Bronze},{23.8,21.6,Bronze},{21.8,20.,Bronze},
                {20.8,14.,Iron}},18,.2);
            Embers(Id,V(488,S*226,124.4),21.5,4.4,K+5);
            Fire(Id,V(488,S*226,124),27.);
        }

        for(int K=0;K<2;++K)
        {
            const double X0=K?200.:910.,X1=K?425.:1130.,Near=K?1420.:-1080.,Far=K?1635.:-860.;
            const V Foot(X0-Climb,K?1530.:-970.,0);
            Banister(Flight(Foot,0,200),Foot,0,95);
            const int Pier=Kit.Panel(EPart::Masonry);
            const double Y0=K?1436.:-1066.,Y1=K?1624.:-874.;
            Mass(Pier,V(X0+11.,Y0,-20),V(X1-12.,Y1,Storey),Mortar);
            Courses(Pier,RunX(Y1-Skin,X0+11.,X1-12.,1),1,X0+11.,X1-12.,0,Storey,4);
            Courses(Pier,RunY(X1-12.-Skin,Y0,Y1,1),1,Y0,Y1,0,Storey,4);
            Landing[K]=Floor(X0,X1,Near,Far,Deck,ETread::Flags,{Pier});
            const int Guarded=Kit.Panel(EPart::Timber);
            Rail(Guarded,RunX(Far-8.,X0,X1,1,Deck));
            Rail(Guarded,RunY(X1-8.,Near,Far-16.,1,Deck));
            Kit.RestOn(Guarded,Landing[K]);
        }
    }

    // ---- The keep and the plaza ------------------------------------------------------

    void KeepBase()
    {
        KeepFront=Wall(EPart::Masonry,RunY(-830,-215,215,1),EFace::Stone);
        KeepBack=Wall(EPart::Masonry,RunY(-1745,-215,215,-1),EFace::Stone);
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            KeepDoor[K]=Wall(EPart::Masonry,RunY(-830,S*215,S*740,1),EFace::Stone,Gap(S*330,S*530,0,250));
            KeepSide[K][0]=Wall(EPart::Masonry,RunX(S*725,-1300,-845,S),EFace::Stone,Gap(-1150,-990,100,250));
            KeepSide[K][1]=Wall(EPart::Masonry,RunX(S*725,-1760,-1300,S),EFace::Stone);
            KeepRear[K]=Wall(EPart::Masonry,RunY(-1745,S*215,S*710,-1),EFace::Stone,K?FHole():Gap(-540,-360,0,250));
            for(int J=0;J<2;++J)
            {
                Pillar[K][J]=Kit.Panel(EPart::Timber,200);
                Post(Pillar[K][J],-1300,S*(J?545:215),0,Storey,20,Cinnabar,true);
            }
        }
    }

    void Terrace()
    {
        // The core behind the grand stair takes the upper end of its fill.
        Heart=Kit.Panel(EPart::Masonry,420);
        Mass(Heart,V(-270,-242,-20),V(-100,242,Storey),Mortar);
        Courses(Heart,RunY(-270+Skin,-242,242,-1),1,-242,242,0,Storey,4);
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            Courses(Heart,RunX(S*(242-Skin),-270,-130,S),1,-270,-130,0,Storey,4);
            CourtArch[K]=Wall(EPart::Masonry,RunY(-115,S*242,S*650,1),EFace::Stone,Gap(S*325,S*535,0,250));
            CourtWall[K]=Wall(EPart::Masonry,RunY(-115,S*650,S*1080,1),EFace::Stone,Gap(S*780,S*950,100,250));
            FlankWall[K]=Wall(EPart::Masonry,RunX(S*1065,-815,-450,S),EFace::Stone,K?Gap(-730,-550,0,250):FHole());
            RearWall[K]=Wall(EPart::Masonry,RunY(-830,S*740,S*1080,-1),EFace::Stone,K?FHole():Gap(-1000,-820,0,250));
            for(int J=0;J<2;++J)
            {
                Stump[K][J]=Kit.Panel(EPart::Masonry);
                Post(Stump[K][J],-465,S*(J?650:215),0,Storey,22,Stones[J],true);
            }
        }
        PlazaMid[0]=Floor(-465,-100,-215,215,Deck,ETread::Flags,{Heart,Stump[0][0],Stump[1][0]});
        PlazaMid[1]=Floor(-830,-465,-215,215,Deck,ETread::Flags,{KeepFront,Stump[0][0],Stump[1][0]});
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            PlazaIn[K][0]=Floor(-465,-100,S*215,S*650,Deck,ETread::Flags,{CourtArch[K],Heart,Stump[K][0],Stump[K][1]});
            PlazaIn[K][1]=Floor(-830,-465,S*215,S*650,Deck,ETread::Flags,{KeepDoor[K],Stump[K][0],Stump[K][1]});
            PlazaOut[K][0]=Floor(-465,-100,S*650,S*1080,Deck,ETread::Flags,{CourtWall[K],FlankWall[K],Stump[K][1]});
            PlazaOut[K][1]=Floor(-830,-465,S*650,S*1080,Deck,ETread::Flags,{FlankWall[K],RearWall[K],Stump[K][1]});
            Lamp(PlazaIn[K][1],V(-660,S*430,346),24,18);
            Lamp(PlazaOut[K][0],V(-290,S*850,346),24,18);

            auto Edge=[&](const FRun& W,int On)
            {
                const int Id=Kit.Panel(EPart::Timber);
                Rail(Id,W);
                Kit.RestOn(Id,On);
                return Id;
            };
            const int Brow=Edge(RunY(-108,S*212,S*650,1,Deck),PlazaIn[K][0]);
            Edge(RunY(-108,S*650,S*960,1,Deck),PlazaOut[K][0]);
            const int Flank=Edge(RunX(S*1072,-830,-450,S,Deck),PlazaOut[K][1]);
            Edge(RunY(-822,S*740,S*1064,-1,Deck),PlazaOut[K][1]);
            Banner(Brow,V(-108,S*224,Deck+90.),V(0,S,0),380,286,72,Vermilion);
            Banner(Flank,V(-812,S*1072,Deck+90.),V(1,0,0),430,316,76,K?Hem:Cinnabar);
        }
    }

    // The hall stands back from the kitchen walls, which leaves a veranda on three sides.
    void Hall()
    {
        HallFloor=Floor(-1340,-830,-215,215,Deck,ETread::Mats,{KeepFront,Pillar[0][0],Pillar[1][0]});
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            HallSide[K]=Floor(-1340,-830,S*215,S*560,Deck,ETread::Mats,{KeepDoor[K],KeepSide[K][0],Pillar[K][0],Pillar[K][1]});
            Lay(HallSide[K],-1340,-830,S*560,S*740,Deck,ETread::Boards);
            // Both flights of the keep share the well that these leave along the back wall.
            HallRear[K]=Floor(-1760,-1340,S*280,S*740,Deck,ETread::Boards,{KeepSide[K][1],KeepRear[K],KeepBack});
            Lay(HallRear[K],-1760,-1540,0,S*280,Deck,ETread::Boards);
        }
        const V Foot(-1440,-280,0);
        Banister(Kit.Stairs(Foot,Quarter,Climb,Deck,190,Honey,Lacquer),Foot,Quarter,-90);

        HallDoor=Wall(EPart::Timber,RunY(-845,-215,215,1,Deck),EFace::Screen,Gap(-110,110,0,250));
        Kit.RestOn(HallDoor,HallFloor);
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            HallFront[K]=Wall(EPart::Timber,RunY(-845,S*215,S*560,1,Deck),EFace::Screen,Gap(S*300,S*480,95,235));
            HallWall[K][0]=Wall(EPart::Timber,RunX(S*545,-1210,-860,S,Deck),EFace::Screen,Gap(-1130,-950,95,235));
            HallWall[K][1]=Wall(EPart::Timber,RunX(S*545,-1570,-1210,S,Deck),EFace::Screen,Gap(-1480,-1300,0,250));
            HallBack[K]=Wall(EPart::Timber,RunY(-1555,0,S*530,-1,Deck),EFace::Screen);
            Kit.RestOn(HallFront[K],HallSide[K]);
            Kit.RestOn(HallWall[K][0],HallSide[K]);
            Rest(HallWall[K][1],{HallRear[K],HallSide[K]});
            Kit.RestOn(HallBack[K],HallRear[K]);
            Prop[K]=Kit.Panel(EPart::Timber,200);
            // Tie both pillars into the open stair rail, leaving room for
            // a broad shoulder on the shared passage beside the tea table.
            Post(Prop[K],-1326,S*215,Deck,Watch-20.,13,Vermilion);
            Rest(Prop[K],{HallFloor,HallSide[K]});
            // A lantern on a bracket of wrought iron at each side of the door.
            Crook(HallDoor,V(-830,S*163,626),V(1,0,0));
            Lamp(HallDoor,V(-800,S*163,633),3,13,true);
        }
        const int Guarded=Kit.Panel(EPart::Timber);
        Rail(Guarded,RunY(-1332,-250,250,1,Deck));
        Rest(Guarded,{HallFloor,HallSide[0],HallSide[1]});

        for(int K=0;K<2;++K)
        {
            // The veranda rail. It is open at one place on +Y and one at the back, for a leap
            // to the low eaves and the garden.
            const double S=Way(K);
            auto Edge=[&](const FRun& W,int On)
            {
                const int Id=Kit.Panel(EPart::Timber);
                Rail(Id,W);
                Kit.RestOn(Id,On);
            };
            Edge(RunX(S*732,-1300,K?-1000.:-830.,S,Deck),HallSide[K]);
            Edge(RunX(S*732,-1760,-1300,S,Deck),HallRear[K]);
            Edge(RunY(-1752,K?130.:0.,S*724,-1,Deck),HallRear[K]);

            // Low eaves all round the ground storey. They are the first of the three tiers of the
            // keep, with round tiles and a second tier of rafters, and a wind bell hangs under
            // each of the two corners at the back.
            FSlope E={V(0,S*740,338),V(0,S,0),V(1,0,0),-1760,-1868,-845,-845,108,64};
            E.CurlA=26.;
            Eave(E,0,.5,10,3,0,{KeepSide[K][1],HallRear[K]},3);
            Eave(E,.5,1,10,3,0,{KeepSide[K][0],HallSide[K]},3);
            FSlope Back={V(-1760,0,338),V(-1,0,0),V(0,1,0),-740,-848,740,848,108,64};
            Back.CurlA=Back.CurlB=26.;
            const int Rear=Eave(Back,K*.5,K*.5+.5,16,3,0,{KeepRear[K],HallRear[K]},3);
            Hip(Rear,Back,K==1,24,1);
            Chime(Rear,Back.At(K,.97,-15.),1.);
        }
    }

    // An open lookout under the great roof.
    void Lookout()
    {
        TopFloor=Floor(-1340,-830,-215,215,Watch,ETread::Boards,{HallDoor,Prop[0],Prop[1]});
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            TopSide[K]=Floor(-1340,-830,S*215,S*560,Watch,ETread::Boards,{HallFront[K],HallWall[K][0],Prop[K]});
            TopRear[K]=Floor(-1570,-1340,S*280,S*560,Watch,ETread::Boards,{HallWall[K][1],HallBack[K]});
            Lay(TopRear[K],-1570,-1540,0,S*280,Watch,ETread::Boards);
            Lamp(TopSide[K],V(-1110,S*390,708),12,19,true);
        }
        const V Foot(-1440,-280,Deck);
        const int Up=Kit.Stairs(Foot,Quarter,Climb,Deck,190,Honey,Lacquer);
        Rest(Up,{HallRear[0],TopRear[1]});
        Banister(Up,Foot,Quarter,-90);

        auto Edge=[&](const FRun& W,std::initializer_list<int> On,double Deep)
        {
            const int Id=Kit.Panel(EPart::Timber);
            Rail(Id,W,Deep);
            Rest(Id,On);
            return Id;
        };
        const int Well=Edge(RunY(-1332,-250,250,1,Watch),{TopFloor,TopSide[0],TopSide[1],TopRear[0]},8);
        Rail(Well,RunX(-288,-1535,-1324,1,Watch));
        Crest(Edge(RunY(-840,-215,215,1,Watch),{TopFloor},10),V(-825.5,0,769),V(1,0,0),38.);
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            // On -Y the front is open for a leap to the eave of the hall and then the plaza.
            const int Front=Edge(RunY(-840,S*215,S*(K?560.:330.),1,Watch),{TopSide[K]},10);
            if(!K)Rail(Front,RunY(-840,-470,-560,1,Watch),10.);
            Edge(RunX(S*550,-1210,-850,S,Watch),{TopSide[K]},10);
            Edge(RunX(S*550,-1570,-1210,S,Watch),{TopRear[K],TopSide[K]},10);
            Edge(RunY(-1560,0,S*540,-1,Watch),{TopRear[K]},10);
        }
        Truss[0]=Portal(-545,{-1555,-1200,-845},12,Watch,1028,1054,{TopSide[0],TopRear[0]});
        Truss[1]=Portal(-215,{-1555,-845},12,Watch,1028,1054,{TopFloor,TopSide[0],TopRear[0]});
        Truss[2]=Portal(215,{-1555,-845},12,Watch,1028,1054,{TopFloor,TopSide[1],TopRear[1]});
        Truss[3]=Portal(545,{-1555,-1200,-845},12,Watch,1028,1054,{TopSide[1],TopRear[1]});
        for(int K=1;K<3;++K)Lamp(Truss[K],V(-1090,K>1?215.:-215.,1034),12,21,true);

        // Deep eaves between the hall and the lookout, over the veranda and the hall door. They
        // are the second tier of the keep. Their four joints are stepped, and a wind bell hangs
        // under each corner, well over the heads of those on the veranda.
        const V Crown(-1200,0,704);
        const FVector2D Top(370,560),Lip(520,716);
        const FSlope Fore=Slope(0,Crown,Top,Lip,96,34),Aft=Slope(1,Crown,Top,Lip,96,34);
        constexpr double Third=1./3.;
        Eave(Fore,Third,2.*Third,10,3,0,{HallDoor,TopFloor},3);
        for(int K=0;K<2;++K)
        {
            const int Front=Eave(Fore,K*2.*Third,K*2.*Third+Third,10,3,0,{HallFront[K],TopSide[K]},3);
            Hip(Front,Fore,K==1,30,2);
            Chime(Front,Fore.At(K,.97,-15.),1.);
            const int Rear=Eave(Aft,K*.5,K*.5+.5,14,3,0,{HallBack[K],TopRear[K]},3);
            Hip(Rear,Aft,K==1,30,2);
            Chime(Rear,Aft.At(K,.97,-15.),1.);
            const FSlope Flank=Slope(K?2:3,Crown,Top,Lip,96,34);
            Eave(Flank,0,.5,10,3,0,{HallWall[K][1],TopRear[K]},3);
            Eave(Flank,.5,1,10,3,0,{HallWall[K][0],TopSide[K]},3);
        }
    }

    // A hipped skirt under a steep gable. The ember lantern on the ridge can be seen from
    // the far end of the valley.
    void GreatRoof()
    {
        const V Crown(-1200,0,1150);
        const FVector2D Top(270,440),Lip(510,700);
        int Quarters[4]={};
        for(int N=0;N<4;++N)
        {
            const int K=N%2,D=N/2;
            const double S=D?-1.:1.,T0=K*.5,Reach=Way(K)*488.;
            const FSlope Skirt=Slope(D,Crown,Top,Lip,175,52);
            const FSlope Steep={V(-1200,0,1404),V(S,0,0),V(0,1,0),-488,-488,488,488,290,250};
            const int Id=Quarters[N]=Eave(Skirt,T0,T0+.5,14,4,0,{Truss[K?3:0],Truss[K?2:1]},3);
            Hip(Id,Skirt,K==1,38,2);
            Plate(Id,Steep,T0,T0+.5);
            Tiles(Id,Steep,T0,T0+.5,10,4,0,1);
            if(!Ornate)continue;
            // A lantern of bronze hangs under each corner of the skirt, outside the rail of the
            // lookout and over the heads of those behind it.
            Cresset(Id,Skirt.At(K,.95,-14.),1.);
            // The barge board is one plank that sags with the tiles, under a gilt string.
            Mould(Id,[&](double U){return Steep.At(K,U,-12.)+V(0,Way(K)*3.,0);},7,V::UpVector,{{3.6,-13.,Vermilion},{3.6,11.6,Vermilion},{3.7,11.8,Gilt},{5.,12.8,Gilt},
                {5.,16.4,Gilt},{3.4,18.,Gilt},{-3.4,18.,Gilt},{-5.,16.4,Gilt},{-5.,12.8,Gilt},{-3.7,11.8,Gilt},{-3.6,11.6,Vermilion},{-3.6,-13.,Vermilion},
                {-2.4,-14.,Shade(Vermilion,-.2)},{2.4,-14.,Shade(Vermilion,-.2)}});
            // A gilt shoe on its foot. It is a little broader than the plank and stops under the string.
            Mould(Id,[&](double U){return Steep.At(K,FMath::Lerp(.935,1.004,U),-13.8)+V(0,Way(K)*3.,0);},1,V::UpVector,Plank(4.8,12.6,Gilt));
            // Four gilt bosses cover the nails on the face of the board.
            for(int J=1;J<5;++J)Roundel(Id,Steep.At(K,.2*J,-12.)+V(0,Way(K)*6.7,0),V(0,Way(K),0),4.4,1.8,Gilt,10);
            if(D)continue;
            // The ridge sweeps up to the gable. The jewel stands a little way in from its end, so the
            // ember burns behind the crest that closes it, and both are seen from the valley.
            Crestline(Id,V(-1200,Way(K)*84.,1414),V(-1200,Reach,1414),34.,16.);
            const V End(-1200,Reach-Way(K)*24.,1464);
            Jewel(Id,End+Lift(8),23.,24);
            Pyre(Id,End+Lift(22),V(1,0,0),56.,Vermilion,Ember);
            Crest(Id,V(-1200,Reach+Way(K),1442),V(0,Way(K),0),31.);
        }
        for(int K=0;K<2;++K)
        {
            // The hip under each gable, and the gable itself in plaster and ink.
            const double S=Way(K);
            const FSlope Skirt=Slope(K?2:3,Crown,Top,Lip,175,52);
            const int Id=Eave(Skirt,0,1,20,4,0,{Truss[K?3:0],Truss[K?2:1]},3);
            Body(Id,V(-1330,S*430,1140),V(-1070,S*446,1282));
            if(!Ornate)continue;
            const V Out(0,S,0);
            auto Face=[&](double X,double Z,double Proud){return V(-1200.+X,S*(446.+Proud),Z);};
            Shard(Id,Face(-272,1140,0),Face(272,1140,0),Face(0,1392,0),Plaster,Out);
            Shard(Id,Face(-272,1130,-14),Face(272,1130,-14),Face(0,1392,-14),Lime,-Out);
            // The lattice stands out from the plaster in squared stuff, and its rails lie over its
            // stiles. No two of their faces share a plane.
            for(int J=-4;J<=4;++J)
            {
                const double X=J*50.,Z=1382.-FMath::Abs(X)*.91;
                Batten(Id,Face(X,1146,0),Face(X,Z,0),Out,V(1,0,0),3.,2.6,Soot,0,true);
            }
            for(const double Z:{1190.,1252.})
            {
                const double X=(1382.-Z)/.91;
                Batten(Id,Face(-X,Z,0),Face(X,Z,0),Out,V::UpVector,3.,3.4,Soot,0,true);
            }
            Crest(Id,V(-1200,S*449,1236),Out,46.);
            Spar(Id,Face(-268,1147,3),Face(268,1147,3),5.,8.,Vermilion);
            // A carved pendant hangs where the barge boards meet. It is a hair proud of them, and
            // it carries a gilt boss. Its lacquer has a little of the glaze of the tiles in it.
            const FVector2D Turnip[]={{0.,-1.},{.16,-.78},{.42,-.62},{.5,-.4},{.36,-.22},{.58,-.08},{.74,.14},{.7,.4},{.5,.58},{.26,.66},{0.,.7}};
            const Ink Rouge(Vermilion.Color,.5f,.16f);
            Plaque(Id,V(-1200,S*489.,1350),Out,Turnip,40.,6.,Rouge,Gilt,true);
            Roundel(Id,V(-1200,S*495.2,1356),Out,7.,2.8,Gilt,12);
        }

        // Arms on the posts of the lookout carry the purlin of the skirt. A post at a corner has
        // one for either slope. Each belongs to the frame that it springs from.
        if(Ornate)for(int D=0;D<4;++D)
        {
            const FSlope Skirt=Slope(D,Crown,Top,Lip,175,52);
            const double Low=FMath::Lerp(Skirt.NearA,Skirt.FarA,.6),High=FMath::Lerp(Skirt.NearB,Skirt.FarB,.6);
            constexpr double Across[]={-545.,-215.,215.,545.},Along[]={-1555.,-1200.,-845.};
            for(int J=0;J<(D<2?4:3);++J)
            {
                const V Axis=D<2?V(D?-1555.:-845.,Across[J],0):V(Along[J],D>2?-545.:545.,0);
                Corbel(D<2?Truss[J]:Truss[D>2?0:3],Axis,Skirt.At(((D<2?Axis.Y:Axis.X)-Low)/(High-Low),.6,Slung(Skirt)-5.),12.);
            }
        }

        const int Core=Kit.Panel(EPart::Timber,220);
        Mass(Core,V(-1292,-92,1300),V(-1108,92,1440),Cinnabar);
        Mass(Core,V(-1262,-62,1440),V(-1138,62,1560),Candle);
        Rest(Core,{Quarters[0],Quarters[1],Quarters[2],Quarters[3]});
        const int Cap=Kit.Panel(EPart::Roof);
        Body(Cap,V(-1366,-166,1546),V(-1034,166,1584));
        Body(Cap,V(-1308,-108,1584),V(-1092,108,1634));
        Body(Cap,V(-1252,-52,1634),V(-1148,52,1692));
        Kit.RestOn(Cap,Core);
        if(!Ornate)return;
        Kit.Kindle(Core,Kit.At(V(-1200,0,1500)),64);
        Trim(Core,V(-1302,-102,1432),V(-1098,102,1446),Lacquer);
        for(const double S:{-1.,1.})
        {
            for(const double Y:{-82.,82.})Trim(Core,V(-1200.+S*82.-7.,Y-7.,1440),V(-1200.+S*82.+7.,Y+7.,1566),Vermilion);
            // A gilt finial stands on each corner post, under the eave of the cap.
            for(const double Y:{-82.,82.})Jewel(Core,V(-1200.+S*82.,Y,1572),6.4,12);
            for(const FRun& W:{RunY(-1200.+S*(62.-Skin),-62,62,S,1440),RunX(S*(62.-Skin),-1262,-1138,S,1440)})
            {
                // A head rail ties the posts together over the paper. It ends inside them.
                Trim(Core,W.At(W.From-26.2,Skin+19.6,116.),W.At(W.To+26.2,Skin+26.2,125.2),Cinnabar);
                for(int J=0;J<=6;++J)
                {
                    const double U=FMath::Lerp(W.From,W.To,J/6.);
                    Pane(Core,W,Skin+1.5,U-2.,U+2.,2.,118.,Soot,Soot);
                }
                for(const double Z:{34.,78.})Pane(Core,W,Skin+2.,W.From,W.To,Z-2.,Z+2.,Soot,Soot);
                Trim(Core,W.At(W.From-22.,Skin+20.,30),W.At(W.To+22.,Skin+25.,36),Vermilion);
                Trim(Core,W.At(W.From-22.,Skin+20.,14),W.At(W.To+22.,Skin+24.,18),Vermilion);
                Flame(Core,W.At(W.Mid(),Skin+31.,-92),W.Face(),54.,Gilt,Candle);
            }
        }
        // Boards close the cage under the cap, so nobody looks up into the roof from below.
        Card(Core,V(-1288,-88,1565),V(-1112,-88,1565),V(-1112,88,1565),V(-1288,88,1565),Cinnabar,-V::UpVector);
        // The cap is the third tier. Its four joints are covered like those below, a small wind
        // bell hangs under each corner, and the finial of the keep stands on its peak.
        const V Peak(-1200,0,1724);
        for(int K=0;K<4;++K)
        {
            const FSlope E=Slope(K,Peak,FVector2D(9,9),FVector2D(178,178),164,34);
            Tiles(Cap,E,0,1,7,4,.3,3);
            if(K>1)continue;
            for(int J=0;J<2;++J)
            {
                Arris(Cap,E,J==1,.86,false);
                Chime(Cap,E.At(J,.97,-15.),.8);
            }
        }
        Pinnacle(Cap,Peak,18.6,44.);
    }

    // A tea pavilion where the -Y gallery meets the plaza.
    void Pavilion()
    {
        const int Posts[]={Portal(-1104,{-420,-40},11,Deck,642,668,{Gallery[0][3]}),Portal(-1396,{-420,-40},11,Deck,642,668,{Gallery[0][3]})};
        const V Crown(-230,-1250,810);
        for(int N=0;N<2;++N)
        {
            const int Id=Kit.Panel(EPart::Roof);
            for(const int K:{N,N+2})
            {
                const FSlope E=Slope(K,Crown,FVector2D(62,16),FVector2D(270,234),190,32);
                Plate(Id,E,0,1);
                Tiles(Id,E,0,1,K<2?9:11,4,0);
                if(K>1)continue;
                Hip(Id,E,false,20);
                Hip(Id,E,true,20);
            }
            Rest(Id,{Posts[0],Posts[1]});
            if(N)continue;
            Ridge(Id,V(-296,-1250,816),V(-164,-1250,816),22.);
            Trim(Id,V(-302,-1274,788),V(-158,-1226,797),Cinnabar);
        }
        Lamp(Posts[0],V(-230,-1104,646),7,18);
        Lamp(Posts[1],V(-140,-1396,646),7,16);
    }

    // ---- Furniture -------------------------------------------------------------------

    // A red carpet with a gilt edge. It is only paint on the floor below it.
    void Runner(int Id,double X0,double X1,double Half,double Z)
    {
        auto Strip=[&](double Y0,double Y1,double Raise,const Ink& Tone)
        {
            Card(Id,V(X0,Y0,Z+Raise),V(X1,Y0,Z+Raise),V(X1,Y1,Z+Raise),V(X0,Y1,Z+Raise),Tone,V::UpVector);
        };
        Strip(-Half,Half,1.3,Cinnabar);
        for(const double S:{-1.,1.})Strip(S*(Half-11.),S*(Half-6.),1.9,Gilt);
    }
    // A glazed crock with a low lid, thrown in one piece. There are many of them on the shelves,
    // so each makes do with five rows, and what that saves goes into a rounder belly.
    void Crock(int Id,V Foot,double Girth,double Tall,const Ink& Glaze)
    {
        Cast(Id,Foot,{{.7*Girth,0.,Shade(Glaze,-.24)},{Girth,.56*Tall,Shade(Glaze,.1)},{.86*Girth,.84*Tall,Glaze},{.56*Girth,Tall,Shade(Glaze,-.2)},
            {.66*Girth,Tall+.4,Soot},{0.,Tall+3.4,Shade(Soot,.3)}},12,.1);
    }
    // A small cup of tea. It has a wall and a soft lip.
    void Cup(int Id,V Foot)
    {
        const Ink Tea(Moss.Color,.22f);
        Cast(Id,Foot,{{2.7,0.,Shade(Plaster,-.24)},{4.1,2.4,Plaster},{4.7,6.,Plaster},{4.2,6.25,Shade(Plaster,.06)},{3.6,4.2,Shade(Plaster,-.3)},
            {3.6,4.2,Tea},{0.,4.2,Tea}},12,-1.);
    }
    // A closed counter or table, with lacquer panels set into its long sides.
    void Counter(int Id,double X0,double X1,double Y0,double Y1,double Low,double Tall,const Ink& Tone)
    {
        Mass(Id,V(X0,Y0,Low<1.?Low-10.:Low),V(X1,Y1,Low+Tall),Tone);
        if(!Ornate)return;
        Trim(Id,V(X0-5.,Y0-5.,Low+Tall-6.),V(X1+5.,Y1+5.,Low+Tall+.5),Honey);
        Trim(Id,V(X0-2.,Y0-2.,Low),V(X1+2.,Y1+2.,Low+7.),Soot);
        const bool Lengthwise=X1-X0>Y1-Y0;
        for(const double S:{-1.,1.})
        {
            const FRun W=Lengthwise?RunX(S>0.?Y1:Y0,X0,X1,S,Low):RunY(S>0.?X1:X0,Y0,Y1,S,Low);
            const int Count=FMath::Max(1,FMath::RoundToInt32((W.To-W.From)/58.));
            for(int K=0;K<Count;++K)
            {
                const double A=FMath::Lerp(W.From,W.To,double(K)/Count)+5.,B=FMath::Lerp(W.From,W.To,(K+1.)/Count)-5.;
                Pane(Id,W,1.,A,B,12.,Tall-11.,K%2?Cinnabar:Umber,K%2?Vermilion:Walnut);
                Kite(Id,W.At((A+B)*.5,1.9,Tall*.27),W.At((A+B)*.5,1.9,Tall*.7),Tall*.09,W.Face(),Gilt);
            }
        }
    }
    // Shelves with their back to a wall, and jars of tea along them.
    void Shelf(int Id,const FRun& W,double Deep,double Tall,int Rows)
    {
        Body(Id,W.At(W.From,-Deep,W.Low<1.?-10.:0.),W.At(W.To,Deep,Tall));
        if(!Ornate)return;
        Trim(Id,W.At(W.From,-Deep,1.),W.At(W.To,3.-Deep,Tall),Umber);
        for(const double U:{W.From,W.To-6.})Trim(Id,W.At(U,-Deep-1.,0.),W.At(U+6.,Deep+1.,Tall+3.),Cinnabar);
        const double High=(Tall-6.)/Rows;
        const int Count=FMath::Max(1,FMath::RoundToInt32((W.To-W.From)/34.));
        for(int R=0;R<=Rows;++R)
        {
            Trim(Id,W.At(W.From,-Deep,High*R),W.At(W.To,Deep,High*R+6.),R==Rows?Lacquer:Walnut);
            for(int K=0;R<Rows && K<Count;++K)
            {
                const V Foot=W.At(FMath::Lerp(W.From+6.,W.To-6.,(K+.5)/Count),1.,High*R+6.);
                const int Sort=(K*3+R*2)%5;
                if(Sort==4)
                {
                    Trim(Id,Foot+V(-11,-11,0),Foot+V(11,11,High*.46),Honey);
                    Trim(Id,Foot+V(-11.8,-4,0),Foot+V(11.8,4,High*.48),Hem);
                    continue;
                }
                Crock(Id,Foot,10.+Sort,High*(.42+.06*Sort),Sort==0?Bronze:Sort==1?Cinnabar:Sort==2?Plaster:Hem);
            }
        }
    }
    // Spears in a stand. The stand is solid, and the shafts above it are not.
    void Spears(int Id,const FRun& W,int Count)
    {
        Body(Id,W.At(W.From,-18.,W.Low<1.?-10.:0.),W.At(W.To,18.,120.));
        if(!Ornate)return;
        Trim(Id,W.At(W.From,-18.,0.),W.At(W.To,18.,16.),Lacquer);
        Trim(Id,W.At(W.From,-18.,16.),W.At(W.To,-13.,114.),Walnut);
        Trim(Id,W.At(W.From,-18.,108.),W.At(W.To,8.,120.),Lacquer);
        for(const double U:{W.From,W.To-9.})Trim(Id,W.At(U,-18.5,0.),W.At(U+9.,18.5,124.),Cinnabar);
        for(int K=0;K<Count;++K)
        {
            const double U=FMath::Lerp(W.From+9.,W.To-9.,(K+.5)/Count);
            const V Neck=W.At(U,6.,204.+9.*(K%3));
            Rod(Id,W.At(U,12.,16.),Neck,2.3,K%2?Honey:Lacquer,6);
            // A tuft of dyed hair under a blade with a ridge on each side.
            Cast(Id,Neck,{{0.,-12.,Shade(Vermilion,-.3)},{5.4,-10.,Shade(Vermilion,-.2)},{5.6,-4.,Vermilion},{2.6,3.5,Vermilion}},7,-.2);
            Tongue(Id,Neck-Lift(1),Neck+Lift(34),V::ZeroVector,W.Face(),4.6,1.7,Iron,Shade(Iron,.7),3);
        }
    }
    // A suit of armour on its own box. Only the horns stand above the collider.
    void Armour(int Id,V Foot,V Out,const Ink& Lace)
    {
        const V Side=V::UpVector^Out,Reach=(Out+Side)*24.;
        Body(Id,Foot-Reach-Lift(Foot.Z<1.?10.:0.),Foot+Reach+Lift(164));
        if(!Ornate)return;
        Trim(Id,Foot-Reach,Foot+Reach+Lift(36),Lacquer);
        Trim(Id,Foot-Reach*1.05+Lift(29),Foot+Reach*1.05+Lift(34),Gilt);
        Flame(Id,Foot+Out*25.6+Lift(6),Out,15.,Gilt,Candle);
        Rod(Id,Foot+Lift(36),Foot+Lift(142),3.,Umber,6);
        // Skirt, cuirass and collar, laced in two colours. The lames of the skirt lap downward.
        const Ink Dark=Shade(Lace,-.3),Bright=Shade(Lace,.16);
        Cast(Id,Foot,{{28.4,53.,Soot},{27.4,57.,Shade(Soot,.4)},{24.4,65.6,Soot},{25.6,65.8,Dark},{24.6,68.4,Bright},{21.8,72.,Lace},{22.6,72.2,Dark},
            {21.4,75.,Bright},{19.2,79.,Lace},{19.6,86.,Bright},{22.4,97.,Lace},{24.2,107.,Bright},{23.4,112.4,Dark},{22.6,112.8,Soot},{15.,119.,Shade(Soot,.4)},{8.,125.,Soot}},16,.3);
        for(const double Z:{84.,98.})
        {
            const double Girth=20.6+.21*(Z-84.);
            Cast(Id,Foot,{{Girth-1.6,Z-2.,Gilt},{Girth+.7,Z,Gilt},{Girth-1.2,Z+2.,Gilt}},16,-1.);
        }
        const V Helm=Foot+Lift(140);
        Ball(Id,Helm+Out*3.-Lift(3),V(10,10,12),Cinnabar,10);
        Cast(Id,Helm,{{21.8,-5.,Dark},{21.6,-3.6,Bright},{18.2,2.6,Lace},{18.8,2.8,Dark},{15.6,8.,Bright},{15.8,8.4,Soot},{14.8,12.6,Shade(Soot,.4)},
            {11.4,17.4,Shade(Soot,.5)},{5.8,20.6,Shade(Soot,.4)},{0.,21.6,Soot}},16,.3);
        for(const double S:{-1.,1.})
        {
            // A shoulder plate in four lames, bent round the arm, and a horn that sweeps up.
            const V Arm=Foot+Side*(S*27.);
            Veneer(Id,4,4,[&](int R,int N)
            {
                const double A=(N-2)*.5,Up=R?88.+7.2*R:86.;
                const Ink Tone=R==0?Soot:Shade(Lace,R%2?-.2:.16);
                return FSpot{Arm+Out*(14.*sin(A))+Side*(S*(10.*cos(A)-5.-.05*(Up-86.)))+Lift(Up),Side*(S*cos(A))+Out*sin(A)+Lift(.25),Tone};
            });
            Tongue(Id,Helm+Out*14.4+Side*(S*2.4)+Lift(5),Helm+Out*13.+Side*(S*25.)+Lift(34),Side*(S*5.)-Lift(6),Out,3.8,1.8,Gilt,Shade(Gilt,.2));
        }
    }
    // The war drum. Its heads show over both rails, to the approach and to the court.
    void Taiko(int Id,V Foot)
    {
        Body(Id,Foot+V(-54,-64,0),Foot+V(54,64,172));
        if(!Ornate)return;
        const V Center=Foot+Lift(108),Fore(1,0,0);
        // The barrel is hollowed from one trunk, and both of its hides are drawn over the edge.
        const Ink Hide=Shade(Plaster,-.12),Edge=Shade(Cinnabar,-.25),Belly=Shade(Cinnabar,.14);
        Cast(Id,Center,{{0.,-50.6,Plaster},{34.,-50.6,Plaster},{48.6,-50.2,Hide},{50.4,-48.,Hide},{51.4,-44.6,Hide},{51.6,-44.,Edge},{57.4,-30.,Cinnabar},{61.4,-13.,Belly},
            {62.,0.,Belly},{61.4,13.,Belly},{57.4,30.,Cinnabar},{51.6,44.,Edge},{51.4,44.6,Hide},{50.4,48.,Hide},{48.6,50.2,Hide},{34.,50.6,Plaster},{0.,50.6,Plaster}},
            28,.2,FQuat::FindBetweenNormals(V::UpVector,Fore));
        for(const double S:{-1.,1.})
        {
            Ring(Id,Center+Fore*(S*48.),Fore,51,3.2,Soot,28);
            Ring(Id,Center+Fore*(S*34.),Fore,56.2,2,Gilt,28);
            for(int K=0;K<14;++K)
            {
                // A row of nails holds each hide.
                const double A=Tau*(K+.5)/14.;
                const V Way(0,cos(A),sin(A));
                Stud(Id,Center+Way*53.6+Fore*(S*40.),(Way+Fore*(S*.4)).GetSafeNormal(),2.4,1.8,Iron,6);
            }
            Flame(Id,Center+Fore*(S*51.6)-Lift(29),Fore*S,46,Vermilion,Candle);
            Trim(Id,Foot+V(-54,S*50.-7.,0),Foot+V(54,S*50.+7.,12),Lacquer);
            Trim(Id,Foot+V(S*40.-6.,-57,12),Foot+V(S*40.+6.,57,22),Lacquer);
            for(const double T:{-1.,1.})Spar(Id,Foot+V(T*44.,S*50.,8),Foot+V(T*-20.,S*50.,88),6.,7.,Walnut);
        }
    }
    // A straw butt at the end of the archers' range, with three arrows left in it.
    void Butt(int Id,V Foot,V Out)
    {
        const V Side=V::UpVector^Out;
        Body(Id,Foot-Out*15.-Side*62.-Lift(10),Foot+Out*15.+Side*62.+Lift(160));
        if(!Ornate)return;
        const V Center=Foot+Lift(98);
        // Straw wound up and bound at its rim. On its face two colours meet within a hair of
        // each other, so the rings are crisp.
        const Ink Bound=Shade(Straw,-.22);
        Cast(Id,Center,{{0.,-14.,Bound},{54.,-14.,Straw},{60.6,-9.,Straw},{59.2,-1.,Bound},{61.,6.,Straw},{57.,13.4,Bound},{56.4,14.,Plaster},{45.3,14.8,Plaster},{45.,14.9,Soot},
            {30.3,15.4,Soot},{30.,15.5,Plaster},{15.3,16.,Plaster},{15.,16.1,Vermilion},{0.,16.4,Vermilion}},26,.2,FQuat::FindBetweenNormals(V::UpVector,Out));
        for(const double S:{-1.,1.})
        {
            Spar(Id,Foot+Side*(S*56.)+Out*8.,Foot+Side*(S*30.)-Out*4.+Lift(150),5.,5.,Walnut);
            Spar(Id,Foot+Side*(S*40.)-Out*28.,Foot+Side*(S*30.)-Out*9.+Lift(120),4.,4.,Umber);
        }
        for(int K=0;K<3;++K)
        {
            const V Tip=Center+Side*(13.*K-19.)+Out*14.+Lift(11.*(K%2)-4.),Nock=Tip+Out*46.+Lift(5.*K-3.);
            Rod(Id,Tip,Nock,1.,Honey,5);
            Kite(Id,Nock-Out*13.,Nock,3.4,Side,Cinnabar,true);
            Kite(Id,Nock-Out*13.,Nock,3.4,V::UpVector,Cinnabar,true);
        }
    }
    // A sheaf of arrows in the head of a cask.
    void Arrows(int Id,V Rim,double Radius,int Count)
    {
        for(int K=0;K<Count;++K)
        {
            const double A=2.4*K,Far=.7*Radius*FMath::Sqrt((K+.5)/Count);
            const V Lean(cos(A),sin(A),0),Foot=Rim+Lean*Far-Lift(8),Nock=Foot+Lean*9.+Lift(38.+5.*(K%3));
            Rod(Id,Foot,Nock,1.1,Honey,5);
            Kite(Id,Nock-Lift(15),Nock+Lift(2),3.6,Lean,K%3?Plaster:Cinnabar,true);
        }
    }

    // Rooms at the foot of the gate. Every route is left open, and so is every place where
    // a chest can land when the floor above it goes.
    void Stores()
    {
        // -Y: the guardroom, then the armoury.
        Spears(Thing(EPart::Timber),RunY(1350,-560,-330,1),9);
        Crate(Thing(EPart::Prop),V(1688,-546,0),V(33,31,34),.12,Honey,true);
        Spears(Thing(EPart::Timber),RunY(1350,-1160,-940,1),8);
        for(int K=0;K<2;++K)Armour(Thing(EPart::Prop),V(1357,-1224.-92.*K,0),V(1,0,0),K?Hem:Cinnabar);
        const int Stack=Thing(EPart::Prop);
        Crate(Stack,V(1682,-1012,0),V(41,39,36),-.08,Walnut,true);
        Crate(Stack,V(1686,-1008,72),V(29,27,25),.3,Honey,false);

        // +Y: a cot and a cabinet for the watch, then the tea store.
        const int Cot=Thing(EPart::Prop);
        Body(Cot,V(1640,240,-10),V(1724,440,43));
        Trim(Cot,V(1640,240,0),V(1724,440,27),Walnut);
        Trim(Cot,V(1644,245,27),V(1720,435,40),Plaster);
        Trim(Cot,V(1642,243,30),V(1722,372,43),Cinnabar);
        Trim(Cot,V(1641,364,31),V(1723,380,43.8),Gilt);
        Cast(Cot,V(1682,418,46),{{0.,-28.,Lime},{4.4,-27.6,Lime},{7.6,-24.,Plaster},{8.4,-9.,Lime},{8.4,9.,Lime},{7.6,24.,Plaster},{4.4,27.6,Lime},{0.,28.,Lime}},12,-.2,
            FQuat::FindBetweenNormals(V::UpVector,V(1,0,0)));
        const int Tansu=Thing(EPart::Timber);
        const FRun Drawers=RunY(1354,330,500,1);
        Mass(Tansu,V(1332,330,-10),V(1376,500,120),Lacquer);
        Trim(Tansu,V(1330,327,114),V(1379,503,121),Soot);
        for(int R=0;R<4;++R)
        {
            const int Count=2+R%2;
            const double Wide=(Drawers.To-Drawers.From-10.)/Count,Z=6.+27.*R;
            for(int K=0;K<Count;++K)
            {
                const double U=Drawers.From+5.+Wide*K;
                Pane(Tansu,Drawers,23,U+1.5,U+Wide-1.5,Z,Z+24.,Cinnabar,Vermilion);
                Ring(Tansu,Drawers.At(U+Wide*.5,24.2,Z+11.),Drawers.Face(),4.2,1.1,Gilt,12);
            }
        }
        for(int K=0;K<2;++K)Shelf(Thing(EPart::Timber),RunY(1353,930.+230.*K,1130.+230.*K,1),19,188,4);
        Cask(Thing(EPart::Prop),V(1682,1020,0),43,94,true);
    }

    // The undercroft below the plaza, and the kitchen beyond it.
    void Cellars()
    {
        Shelf(Thing(EPart::Timber),RunY(-794,-150,150,1),19,186,4);
        Cask(Thing(EPart::Timber),V(-214,716,0),57,148,true);
        Cask(Thing(EPart::Timber),V(-214,1000,0),47,122,true);
        Crate(Thing(EPart::Prop),V(-196,-868,0),V(42,36,38),.24,Honey,true);
        const int Bench=Thing(EPart::Prop);
        Counter(Bench,-660,-430,-1046,-984,0,84,Walnut);
        for(int K=0;K<4;++K)Crock(Bench,V(-632.+47.*K,-1020.+7.*(K%2),84),11.+2.*(K%3),19.+5.*((K*2)%3),K%2?Bronze:Cinnabar);

        // The stove. Its pots are sunk into it, and only the lids stand above the stone.
        const int Stove=Thing(EPart::Masonry);
        Body(Stove,V(-938,-150,-20),V(-846,150,90));
        if(Ornate)
        {
            Range(Stove);
            Trim(Stove,V(-942,-153,82),V(-846,153,90.4),Coping);
            Trim(Stove,V(-939,-151,0),V(-846,151,13),Stones[1]);
            for(int K=-1;K<2;++K)
            {
                const V Pot(-893,98.*K,90);
                const Ink& Lid=K?Walnut:Honey;
                Cast(Stove,Pot,{{37.4,-1.,Iron},{38.,5.,Shade(Iron,.3)},{36.6,8.2,Shade(Iron,.3)},{32.,8.6,Iron}},28,.3);
                Turned(Stove,Pot,8,14,33,8,Lid,28);
                Turned(Stove,Pot,14,14,8,0,Lid,28);
                Trim(Stove,Pot+V(-4,-13,13),Pot+V(4,13,19),Umber);
            }
            Kit.Kindle(Stove,Kit.At(V(-952,0,42)),24);
        }
        const int Board=Thing(EPart::Prop);
        Counter(Board,-1190,-1062,-110,110,0,82,Walnut);
        Trim(Board,V(-1160,-70,82),V(-1108,16,86),Honey);
        Crock(Board,V(-1094,66,82),15,24,Bronze);
        Crock(Board,V(-1150,72,82),11,17,Plaster);
        Shelf(Thing(EPart::Timber),RunY(-1710,330,640,1),18,186,4);
        // Casks fill the low end under the stair, where nobody could stand.
        const int Under=Thing(EPart::Prop);
        for(int K=0;K<2;++K)Cask(Under,V(-1440,-58.+88.*K,0),40,84,true);
        const int Bales=Thing(EPart::Prop);
        Body(Bales,V(-1722,-704,-10),V(-1600,-580,62));
        for(int K=0;K<2;++K)
        {
            // Each is full between its ropes and drawn in under them.
            const V Middle(-1661,-673.+62.*K,31),Fore(1,0,0);
            const Ink Tight=Shade(Straw,-.25);
            Cast(Bales,Middle,{{0.,-60.6,Honey},{25.,-60.4,Honey},{30.4,-56.,Straw},{29.4,-40.,Tight},{31.4,-20.,Straw},{29.4,0.,Tight},{31.4,20.,Straw},{29.4,40.,Tight},
                {30.4,56.,Straw},{25.,60.4,Honey},{0.,60.6,Honey}},24,.2,FQuat::FindBetweenNormals(V::UpVector,Fore));
            for(const double X:{-40.,0.,40.})Ring(Bales,Middle+Fore*X,Fore,29.8,1.7,Umber,24);
        }
    }

    // The loft, the decks and galleries, and both upper storeys of the keep.
    void Chambers()
    {
        Taiko(Thing(EPart::Prop,Guard[0]),V(1420,-505,Deck));
        Brazier(V(1660,290,Watch),Lofty);
        Crate(Thing(EPart::Prop,Corner[0]),V(1590,-1180,Deck),V(44,38,39),.2,Honey,false);
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            Crate(Thing(EPart::Prop,Gallery[K][0]),V(1222,S*1358,Deck),V(38,34,37),S*.1,Walnut,false);
            const int Quiver=Thing(EPart::Prop,Gallery[K][1]);
            Cask(Quiver,V(646,S*1362,Deck),33,82,false);
            Arrows(Quiver,V(646,S*1362,Deck+82.),33,9);
            Armour(Thing(EPart::Prop,HallSide[K]),V(-1150,S*492,Deck),V(0,-S,0),K?Cinnabar:Hem);
        }

        // The hearth of the hall. Its kettle hangs from the lookout floor and goes with that.
        const int Hearth=Thing(EPart::Masonry,HallFloor);
        Body(Hearth,V(-1130,-50,Deck),V(-1030,50,Deck+34.));
        Firepit(Hearth,V(-1080,0,Deck));
        Fire(Hearth,V(-1080,0,Deck+25.),30);
        Rod(TopFloor,V(-1080,0,Watch-18.),V(-1080,0,Deck+106.),1.6,Iron,6);
        // A gilt carp is the latch of the hook. The kettle under it has a lid and a spout.
        Tongue(TopFloor,V(-1080,26,Deck+189.),V(-1080,-20,Deck+190.),V(0,0,2.6),V(1,0,0),8.6,4.6,Gilt,Shade(Gilt,.25),5);
        Tongue(TopFloor,V(-1080,24,Deck+189.),V(-1080,31,Deck+188.),V::ZeroVector,V(1,0,0),4.7,2.6,Gilt,Shade(Gilt,.25),3);
        for(const double S:{-1.,1.})
            Tongue(TopFloor,V(-1080,-13,Deck+190.),V(-1080,-30,Deck+190.+10.*S),V(0,-2,-2.*S),V(1,0,0),3.6,1.4,Gilt,Gilt,3);
        Ring(TopFloor,V(-1080,0,Deck+100.),V(1,0,0),12,1.5,Iron,16);
        const Ink Beaten=Shade(Iron,.3);
        Cast(TopFloor,V(-1080,0,Deck+88.),{{0.,-13.,Iron},{11.,-12.4,Iron},{16.2,-6.,Beaten},{17.2,.5,Beaten},{15.,7.,Beaten},{9.6,11.,Iron},{9.2,11.6,Bronze},{8.6,13.,Bronze},
            {2.4,14.2,Bronze},{1.7,15.,Bronze},{2.6,16.3,Bronze},{0.,17.3,Bronze}},16,.2);
        Tongue(TopFloor,V(-1080,11,Deck+88.),V(-1080,28,Deck+100.),V(0,2.4,-2.4),V(1,0,0),5.,4.2,Iron,Beaten,3);
        const int Table=Thing(EPart::Prop,HallFloor);
        Kit.RestOn(Table,HallSide[0]);
        Counter(Table,-1160,-1000,-235,-145,Deck,42,Lacquer);
        Crock(Table,V(-1096,-196,Deck+42.),10,15,Bronze);
        for(int K=0;K<4;++K)Cup(Table,V(-1140.+38.*K,-172.-34.*(K%2),Deck+42.));
        for(const double X:{-1116.,-1044.})
        {
            Trim(HallFloor,V(X-20.,-126,Deck),V(X+20.,-88,Deck+6.),Vermilion);
            Trim(HallSide[0],V(X-20.,-284,Deck),V(X+20.,-246,Deck+6.),Hem);
        }
        // The carpet from the grand stair runs on through the door.
        Runner(PlazaMid[0],-465,-100,62,Deck);
        Runner(PlazaMid[1],-830,-465,62,Deck);
        Runner(HallFloor,-1012,-830,62,Deck);

        // The lookout keeps a map of the valley, with a flag for every party in it.
        const int Map=Thing(EPart::Prop,TopSide[1]);
        Counter(Map,-1075,-945,330,430,Watch,76,Walnut);
        constexpr double Sheet=Watch+77.;
        Card(Map,V(-1068,337,Sheet),V(-952,337,Sheet),V(-952,423,Sheet),V(-1068,423,Sheet),Plaster,V::UpVector);
        for(int K=0;K<5;++K)
        {
            const double X=-1056.+22.*K,Y=352.+12.*((K*3)%5);
            Card(Map,V(X,Y,Sheet+.7),V(X+15.,Y+4.,Sheet+.7),V(X+13.,Y+10.,Sheet+.7),V(X-2.,Y+7.,Sheet+.7),K%2?Bronze:Smoke,V::UpVector);
            Rod(Map,V(X+4.,Y+3.,Sheet),V(X+4.,Y+3.,Sheet+15.),.8,Soot,4);
            Kite(Map,V(X+4.,Y+3.,Sheet+12.),V(X+15.,Y+3.,Sheet+12.),4,V(0,1,0),K%2?Vermilion:Hem,true);
        }
        Brazier(V(-1500,-480,Watch),TopRear[0]);
    }

    // The court and the plaza. There is cover from knee to eye height, and none of it is on
    // the line from the gate to the hall.
    void Courtyard()
    {
        // -Y: a bank of tea beside the ways to the stairs, and the archers' range below the
        // gallery.
        Bed(Thing(EPart::Masonry),940,1180,-640,-420,58);
        for(int K=0;K<2;++K)Butt(Thing(EPart::Prop),V(1262,-1180.-146.*K,0),V(-1,0,0));

        // +Y: a pool, a maple and a tea stall.
        const int Basin=Thing(EPart::Masonry);
        Coffer(Basin,690,950,440,640,38,0,6);
        for(const double X:{690.,935.})Trim(Basin,V(X,440,38),V(X+15.,640,47),Coping);
        for(const double Y:{440.,625.})Trim(Basin,V(705,Y,38),V(935,Y+15.,46.6),Coping);
        // The water is darkest along the stone and palest over the middle.
        Veneer(Basin,6,6,[&](int R,int N)
        {
            const double X=R/3.-1.,Y=N/3.-1.;
            return FSpot{V(820.+116.*X,540.+86.*Y,40),V::UpVector,Shade(Pool,.55*(1.-X*X)*(1.-Y*Y)-.25)};
        });
        for(int K=0;K<6;++K)
        {
            const double A=2.4*K,Broad=11.+2.*(K%3);
            const V Pad(820.+(40.+11.*K)*cos(A),540.+(28.+7.*K)*sin(A),41);
            LilyPad(Basin,Pad,Broad,1.7*A,K%2?Hedge:Sprout);
            if(K%3==0)Lotus(Basin,Pad+Lift(1.),10.5);
        }
        // A spout of bamboo, and the rings its water makes. Some leaves of the maple float here.
        Culm(Basin,V(943,540,39),V(943,540,109),5,3);
        Culm(Basin,V(951,540,103.5),V(884,540,83.4),3.7,3);
        const Ink Water(Rime,.2f);
        Mould(Basin,[&](double U){return V(886.5-6.*U,540,84.-44.6*U*U);},5,V(0,1,0),{{1.5,0.,Water},{.75,1.3,Water},{-.75,1.3,Water},{-1.5,0.,Water},{-.75,-1.3,Water},{.75,-1.3,Water}},-1.);
        for(const double R:{5.,12.,20.})
            Cast(Basin,V(880,540,0),{{R+1.6,40.1,Shade(Pool,.2)},{R,40.8,Shade(Pool,.9-.03*R)},{R-1.6,40.1,Shade(Pool,.2)}},22,-1.);
        for(int K=0;K<4;++K)
        {
            const V Spot(742.+47.*K,585.-37.*(K%2)+11.*K,41.4),Way(cos(1.9*K+.6),sin(1.9*K+.6),0);
            Star(Basin,Spot,Spot+Way*13.,V::UpVector,Maples[K%3]);
        }
        const int Grove=Thing(EPart::Masonry);
        Bed(Grove,300,520,720,900,50);
        Maple(V(410,810,50),1.1,2.1,Grove);

        // The awning of the stall is solid, and a standing fighter passes below it.
        const int Stall=Thing(EPart::Timber);
        Counter(Stall,950,1130,900,972,0,98,Walnut);
        const V High(1040,1004,270),Low(1040,846,238);
        const FQuat Tilt=Lie(Low-High);
        Kit.Block(Stall,(High+Low)*.5-Tilt.GetAxisZ()*4.,V((Low-High).Size()*.5,112,4),Tilt);
        // Striped canvas. Each stripe is full between its seams, hangs a little between the two
        // poles, and ends in a round scallop.
        const V Over=Tilt.GetAxisZ();
        for(int K=0;K<8;++K)
        {
            const Ink& Cloth=K%2?Plaster:Vermilion;
            for(const double S:{1.,-1.})
            {
                Veneer(Stall,4,2,[&](int R,int N)
                {
                    const double U=R/4.,X=N-1.,Slack=4.*U*(1.-U);
                    return FSpot{FMath::Lerp(High,Low,U)+V(-98.+28.*K+14.*X,0,1.1*(1.-X*X)-2.4*Slack-(S>0.?0.:1.6)),(Over+V(.3*X,(.5-U)*.12,0))*S,Shade(Cloth,N==1?.06:-.1)};
                });
                Veneer(Stall,1,4,[&](int R,int N)
                {
                    const double X=.5*N-1.;
                    return FSpot{Low+V(-98.+28.*K+14.*X,-.8+.4*S,R?0.:-3.-17.*FMath::Sqrt(1.-X*X)),V(.35*X,S,0),Shade(Cloth,R?.02:-.16)};
                });
            }
        }
        for(const V& End:{High,Low})Rod(Stall,End-V(114,0,1),End+V(114,0,-1),2.6,Soot,8);
        for(const double X:{957.,1123.})
        {
            Rod(Stall,V(X,907,98),V(X,907,249),3.2,Lacquer,8);
            Rod(Stall,V(X,965,98),V(X,965,261),3.2,Lacquer,8);
        }
        Lamp(Stall,V(1040,907,249),2,9);
        for(int K=0;K<4;++K)Crock(Stall,V(972.+31.*K,948.-9.*(K%2),98),9.+1.5*(K%3),16.+4.*((K*2)%3),K%2?Bronze:Hem);
        for(int K=0;K<3;++K)Cup(Stall,V(1066.+19.*K,918,98));

        for(int K=0;K<2;++K)
        {
            // On the plaza: a brazier at the head of the stair, a low bank to shoot over and
            // a maple in a stone box.
            const double S=Way(K);
            Brazier(V(-170,S*270,Deck),PlazaIn[K][0]);
            Bed(Thing(EPart::Masonry,PlazaIn[K][1]),-560,-498,S*300,S*540,54,Deck);
            const int Box=Thing(EPart::Masonry,PlazaOut[K][1]);
            Bed(Box,-640,-480,S*750,S*910,42,Deck);
            const int Tree=Maple(V(-560,S*830,Deck+42.),.8,1.9*K+.5,Box);
            // Leaves that have come down on the paving round the box. All of them lie on the
            // floor that the box rests on.
            for(int N=0;N<7;++N)
            {
                const double A=UE_DOUBLE_PI+.4*(N-3),Far=128.+60.*Chance(17*N+K),Turn=Tau*Chance(17*N+K+5);
                const V Spot(-560.+Far*cos(A),S*830.+Far*sin(A),Deck+2.4);
                Star(Tree,Spot,Spot+V(cos(Turn),sin(Turn),0)*(13.+5.*Chance(17*N+K+9)),V::UpVector,Maples[(N+K)%3]);
            }
        }
    }

    // Terraces of tea against the walls, with lanterns and two war banners on the approach.
    void Garden()
    {
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const int Tiers=Thing(EPart::Masonry);
            Bed(Tiers,1845,1930,S*400,S*850,36);
            Bed(Tiers,1760,1845,S*400,S*850,70);
            Bed(Thing(EPart::Masonry),1760,1850,S*985,S*1400,50);
            const int Footing=Thing(EPart::Masonry);
            Mass(Footing,V(1820,S*268.-22.,-20),V(1864,S*268.+22.,48),Stones[0]);
            Capstone(Footing,V(1816,S*268.-26.,42),V(1868,S*268.+26.,50),Coping);
            Banner(Footing,V(1842,S*268.,48),V(0,S,0),610,450,96,Vermilion);
            Toro(V(2120,S*238.,0));
            Toro(V(-1990,K?-250.:-650.,0));
        }
        Bed(Thing(EPart::Masonry),560,1160,1520,1610,44);
        Maple(V(-1290,1130,0),1.25,.7);
        Maple(V(-1310,-1190,0),1.1,3.9);
    }

    // The island's own instanced plants, on open ground beside the stone. They have no
    // collision, and every way in is left clear.
    void Planting()
    {
        if(!Ornate)return;
        const FVector2D Drifts[]={{1968,420},{1974,610},{1962,800},{1892,1010},{1898,1230},{1890,1390},
            {1970,-450},{1976,-640},{1960,-820},{1894,-1040},{1890,-1260},{1896,-1400},{520,1490},{600,1650},{830,1660},
            {1080,1644},{-500,1130},{-800,1150},{-1180,1010},{-1420,1080},{-1240,1270},{-1200,-1060},{-1420,-1130},
            {-1270,-1320},{-900,-1150},{-1930,300},{-1940,560},{-1946,-70},{-1932,-820},{660,420},{980,660},{920,-400},
            {1200,-660},{280,940},{540,700},{820,-1480},{540,-1474},{-160,-1480}};
        int Count=0;
        for(const FVector2D& Spot:Drifts)
        {
            const int J=Count++;
            const V Foot(Spot.X,Spot.Y,-3),Beside=Foot+V(26.*cos(1.7*J),26.*sin(1.7*J),0);
            Kit.Site.Canopy.Add(FName(J%3==0?TEXT("Fern"):J%3==1?TEXT("Cyclamen"):TEXT("Caltha")),Kit.At(Foot),2.4*J,.9+.16*(J%4));
            Kit.Site.Canopy.Add(FName(J%2?TEXT("Caltha"):TEXT("Butterbur")),Kit.At(Beside),1.3*J,.62+.12*(J%3));
        }
    }

    // Eight chests: three on the earth, three at 360 and two at 720. Each walk comes in from
    // open ground, and between them they climb all six stairs.
    void Sockets()
    {
        constexpr double About=UE_DOUBLE_PI;
        // The armoury, by the gate and the guardroom.
        Kit.Chest(V(1530,-1335,0),Quarter,INDEX_NONE,TEXT("Gatehouse"));
        Kit.Walk({V(3100,0,0),V(1880,0,0),V(1440,0,0),V(1440,-175,0),V(1440,-330,0),V(1530,-470,0),V(1530,-605,0),
                  V(1530,-1195,0)});
        // The tea store, by the door at its end.
        Kit.Chest(V(1672,805,0),About,INDEX_NONE,TEXT("Gatehouse"));
        Kit.Walk({V(1530,2700,0),V(1530,1700,0),V(1530,1405,0),V(1532,805,0)});
        // The kitchen, across the court and under the plaza.
        Kit.Chest(V(-1060,-655,0),Quarter,INDEX_NONE,TEXT("Keep"));
        Kit.Walk({V(3100,0,0),V(1880,0,0),V(1180,0,0),V(560,-430,0),V(-115,-430,0),V(-830,-430,0),V(-960,-445,0),
                  V(-1060,-515,0)});
        // The pavilion, by the stair in the court and along the -Y gallery.
        Kit.Chest(V(-300,-1340,Deck),Quarter,Gallery[0][3],TEXT("Pavilion"));
        Kit.Walk({V(3100,0,0),V(1880,0,0),V(1200,0,0),V(440,-690,0),V(210,-830,0),V(210,-970,0),V(350,-970,0),
                  V(910,-970,Deck),V(1020,-970,Deck),V(1020,-1240,Deck),V(-180,-1240,Deck),V(-300,-1200,Deck)});
        // The hall, straight up the grand stair and across the plaza.
        Kit.Chest(V(-1000,480,Deck),-Quarter,HallSide[1],TEXT("Keep"));
        Kit.Walk({V(3100,0,0),V(1880,0,0),V(460,0,0),V(-100,0,Deck),V(-845,0,Deck),V(-950,60,Deck),V(-1000,340,Deck)});
        // The drum loft, by the garden stair, the +Y gallery, the tower and the bridge.
        Kit.Chest(V(1672,-390,Deck),About,Guard[0],TEXT("Gatehouse"));
        Kit.Walk({V(-900,2500,0),V(-700,1700,0),V(-500,1530,0),V(-360,1530,0),V(200,1530,Deck),V(312,1530,Deck),
                  V(312,1240,Deck),V(1180,1240,Deck),V(1430,1180,Deck),V(1430,690,Deck),V(1455,590,Deck),V(1455,470,Deck),
                  V(1530,350,Deck),V(1530,190,Deck),V(1530,-175,Deck),V(1532,-390,Deck)});
        // The lookout, by the postern of the kitchen and both stairs of the keep.
        Kit.Chest(V(-1000,-480,Watch),Quarter,TopSide[0],TEXT("Keep"));
        Kit.Walk({V(-3000,-450,0),V(-1950,-450,0),V(-1745,-450,0),V(-1440,-430,0),V(-1440,-280,0),V(-1440,280,Deck),
                  V(-1440,350,Deck),V(-1225,350,Deck),V(-1225,-350,Deck),V(-1440,-350,Deck),V(-1440,-280,Deck),
                  V(-1440,280,Watch),V(-1440,350,Watch),V(-1230,350,Watch),V(-1060,-60,Watch),V(-1000,-340,Watch)});
        // The watch deck, by the plaza, the +Y gallery and the stair on the open deck.
        Kit.Chest(V(1400,255,Watch),Quarter,Lofty,TEXT("Gatehouse"));
        Kit.Walk({V(3100,0,0),V(1880,0,0),V(460,0,0),V(-100,0,Deck),V(-300,90,Deck),V(-300,1240,Deck),V(1180,1240,Deck),
                  V(1500,1260,Deck),V(1620,1260,Deck),V(1620,1165,Deck),V(1620,605,Watch),V(1620,480,Watch),
                  V(1400,395,Watch)});
    }

    // The order matters only where one part rests on another.
    void Build()
    {
        Gatehouse();
        Watchtower();
        Bridge();
        WingDecks();
        Galleries();
        Flights();
        KeepBase();
        Terrace();
        Hall();
        Lookout();
        GreatRoof();
        Pavilion();
        Stores();
        Cellars();
        Chambers();
        Courtyard();
        Garden();
        Planting();
        Sockets();
    }
};
}

void Emberhall(FNightLandscape& Site,FVector Origin,double Yaw)
{
    EmberhallArt::FCastle(Site,Origin,Yaw).Build();
}
}
