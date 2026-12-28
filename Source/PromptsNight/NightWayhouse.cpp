#include "NightWayhouse.h"
#include "NightLandscape.h"
#include <initializer_list>

namespace ShoalArt
{
// Twelve working days, six per region. Each has a large hero beside or over the
// lane and smaller trades around it, so silhouettes change before colours do.
// What holds for every piece:
//  - A panel is whatever would fall as one. Its paint and blocks share one id.
//  - Roots sink a few centimetres into the ground. Anything carried rests on its carrier.
//  - Blocks follow the visible mass. Ropes, flags, mats and ground trays have none.
//  - Lamps, hanging baskets and canopies clear 235 cm.
//  - A camp has 1700 triangles to spend. Faces that nobody can see are left out, so that
//    what they would cost can go into the curves.
namespace WayhouseArt
{
using V=FVector;
using Glaze=Reef::FPaint;
using Part=ENightPart;
constexpr double Tau=UE_DOUBLE_TWO_PI,Quarter=UE_DOUBLE_HALF_PI;
constexpr double Wind=.52; // World yaw of the breeze. Every sock and pennant agrees on it.

struct FSpot {double X,Y,Yaw;};
struct FDyes {uint32 Main,Trim,Timber;};
constexpr FDyes TeaDyes[4]={{0xd9573f,0xffe2a8,0x5a3040},{0x3d5c9e,0xf4b85a,0x6d4036},
                            {0x1f8580,0xf58b62,0x4d3350},{0xb54a72,0xf7c765,0x704238}};
constexpr FDyes CarpDyes[4]={{0xe25843,0xffd98c,0x643545},{0x35569c,0xf08a5d,0x5a3040},
                             {0x2a9a86,0xf6b756,0x704238},{0xd85f8c,0x5fc0b4,0x4d3350}};
constexpr uint32 Crop[4]={0x8fbf45,0x3f9461,0xb98a32,0x7c4a2c}; // fresh, steamed, amber, roasted

const Glaze Umber(0x7d4a3a,.8f),Bamboo(0xdcae54,.58f),Reed(0xf3d595,.88f),Rush(0xc08b49,.9f);
const Glaze Paper(0xfff0d0,.85f),Soot(0x35283f,.82f),Rubble(0x7b7188,.9f),Vermilion(0xf2603c,.5f);
const Glaze Copper(0xd17c49,.34f,.55f),Brass(0xffbe50,.36f,.42f,.12f),Pond(0x2fa79b,.1f,.12f,.16f);
const Glaze Candle(0xffbd58,.34f,.04f,1.4f),Flame(0xff7b35,.42f,.04f,.9f);
const Glaze Ember(0xffa049,.38f,.04f,1.15f); // halfway from one of them to the other

static Glaze Leaf(int Stage){return Glaze(Crop[Stage%4],.93f);}
static uint32 Scramble(uint32 X)
{
    X^=X>>16;X*=0x7feb352du;
    X^=X>>15;X*=0x846ca68bu;
    return X^(X>>16);
}
// A number from 0 to 1 that belongs to a key. Plan and Whim keep their own sequences, so no
// leaf that is shaped here can move a prop or repaint one.
static double Speck(int Key){return Scramble(uint32(Key)*2u+0x51ed27u)/4294967296.;}
// Brighter or darker without touching alpha, which carries the light of a lamp.
static Glaze Tint(Glaze Dye,double Gain)
{
    const float Glow=Dye.Color.A;
    Dye.Color*=float(Gain);
    Dye.Color.A=Glow;
    return Dye;
}
// Cloth and oiled paper. At this finish the relief of the walls takes them for neither lime
// nor tile, and leaves them smooth.
static Glaze Oiled(Glaze Dye){Dye.Rough=.77f;return Dye;}

// One ring of a turned piece: radius, height and the paint it wears there. It can have a number
// of corners of its own. They cost one triangle each at an end of the piece and two in between,
// so a rim that shows is made round for little, and a ring that is hidden gets by with a few.
struct FHoop {double R,Z;Glaze Dye;int Count=0;};
// A corner of a soft skin, lit by the faces around it.
struct FKnot {V P;Glaze Dye;};
// A corner that knows which way it faces.
struct FLit {V P,N;Glaze Dye;};
using FKnots=TArray<FKnot,TInlineAllocator<48>>;
using FFaces=TArray<int,TInlineAllocator<192>>;
// How a skin ends: drawn in to a point at its foot or its tip, or open like a sheet.
constexpr int ShutFoot=1,ShutTip=2,Unrolled=4;
// Faces of a squared piece that nobody sees. A beam runs from its tail to its nose.
constexpr int NoNose=1,NoTail=2,NoEnds=3,NoRight=4,NoLeft=8,NoTop=16,NoFoot=32;

// One destructible thing in its own frame. Everything drawn through a stand
// carries its panel id, so art and collision always break together.
struct FStand
{
    FNightBuild& Kit;
    const int Id;
    const V Foot;
    const FQuat Face;

    Reef::FReefMesh& Art() const {return Kit.Art(Id);}
    V On(V L) const {return Foot+Face.RotateVector(L);}
    V World(V L) const {return Kit.At(On(L));}
    FQuat Turn(FQuat Q) const {return Kit.Turn(Face*Q);}

    void Block(V Mid,V Half,FQuat Q=FQuat::Identity) const {Kit.Block(Id,On(Mid),Half,Face*Q);}
    // A squared piece, lit as if a plane had left every face slightly round. That takes the
    // paper edge off timber for nothing, and is little enough to keep its grain. Without a
    // foot it stands in the ground, or on something, and is darker down there.
    void Box(V Mid,V Half,Glaze Dye,FQuat Q=FQuat::Identity,int Hidden=0) const
    {
        Reef::FReefMesh& M=Art();
        const V Hub=World(Mid);
        const FQuat R=Turn(Q);
        const V Axes[]={R.GetAxisX(),R.GetAxisY(),R.GetAxisZ()};
        const double Size[]={Half.X,Half.Y,Half.Z};
        const Glaze Damp=Tint(Dye,Hidden&NoFoot?.76:1.);
        for(int F=0;F<6;++F)
        {
            if(Hidden>>F&1)continue;
            const int N=F/2,U=(N+1)%3,W=(N+2)%3;
            // A narrow face bends across its width alone, and a broad board hardly at all.
            const double Way=F%2?-1.:1.,Bend=.26*FMath::Min3(Size[U],Size[W],15.);
            const int K=M.P.Num();
            for(int J=0;J<4;++J)
            {
                const double A=J==1 || J==2?Way:-Way,B=J>1?1.:-1.,Rise=N==2?Way:U==2?A:B;
                M.Vertex(Hub+Axes[N]*(Way*Size[N])+Axes[U]*(A*Size[U])+Axes[W]*(B*Size[W]),
                         (Axes[N]*Way+Axes[U]*(A*Bend/Size[U])+Axes[W]*(B*Bend/Size[W])).GetSafeNormal(),Rise<0.?Damp:Dye);
            }
            M.Tri(K,K+2,K+1);
            M.Tri(K,K+3,K+2);
        }
    }
    // A lid or a table top with its upper edges planed off. 18 triangles, without an underside.
    void Lid(V Mid,V Half,double Ease,Glaze Dye,FQuat Q=FQuat::Identity) const
    {
        Reef::FReefMesh& M=Art();
        const V Hub=World(Mid);
        const FQuat R=Turn(Q);
        static const V Ways[]={V(0,-1,0),V(1,0,0),V(0,1,0),V(-1,0,0)};
        auto Mark=[&](int J,int Tier,V Out)
        {
            const double In=Tier>1?Ease:0.,X=J==1 || J==2?1.:-1.,Y=J>1?1.:-1.;
            M.Vertex(Hub+R.RotateVector(V(X*(Half.X-In),Y*(Half.Y-In),Tier==0?-Half.Z:Tier==1?Half.Z-Ease:Half.Z)),
                     R.RotateVector(Out),Tint(Dye,Tier?1.:.8));
        };
        auto Close=[&]{const int K=M.P.Num()-4;M.Tri(K,K+2,K+1);M.Tri(K,K+3,K+2);};
        for(int J=0;J<4;++J)for(int Tier=0;Tier<2;++Tier)
        {
            // A side looks straight out, and the edge above it rolls over to the top.
            const V Over=Tier?V::UpVector:Ways[J];
            Mark(J,Tier,Ways[J]);Mark((J+1)%4,Tier,Ways[J]);Mark((J+1)%4,Tier+1,Over);Mark(J,Tier+1,Over);
            Close();
        }
        for(int J=0;J<4;++J)Mark(J,2,V::UpVector);
        Close();
    }
    // Faces (B-A)x(D-A). Thin cloth is a single sheet and needs a two-sided material.
    void Sheet(V A,V B,V D,V E,Glaze Dye) const {Art().Quad(World(A),World(B),World(D),World(E),Dye);}
    // The same sheet or its mirror image across local Y, still facing outward.
    void Flank(int Side,V A,V B,V D,V E,Glaze Dye) const
    {
        if(Side>0)Sheet(A,B,D,E,Dye);
        else Sheet(B,A,E,D,Dye);
    }
    // Three corners or more, in order round a patch. It turns to face the way they are lit.
    void Fan(TConstArrayView<FLit> Corners) const
    {
        Reef::FReefMesh& M=Art();
        const FQuat R=Kit.Turn(Face);
        const int K=M.P.Num();
        for(const FLit& At:Corners)M.Vertex(World(At.P),R.RotateVector(At.N.GetSafeNormal()),At.Dye);
        const bool Flip=(((M.P[K+1]-M.P[K])^(M.P[K+2]-M.P[K]))|(M.N[K]+M.N[K+1]+M.N[K+2]))<0.;
        for(int J=2;J<Corners.Num();++J)M.Tri(K,K+(Flip?J-1:J),K+(Flip?J:J-1));
    }
    void Patch(std::initializer_list<FLit> Corners) const
    {
        Fan(TConstArrayView<FLit>(Corners.begin(),int(Corners.size())));
    }
    // A sheet in rows and columns whose corners say for themselves how they are lit.
    template<class F> void Veneer(int Rows,int Cols,F Form) const
    {
        Reef::FReefMesh& M=Art();
        const FQuat R=Kit.Turn(Face);
        for(int J=0;J<=Rows;++J)
            for(int K=0;K<=Cols;++K)
            {
                const FLit At=Form(J,K);
                M.Vertex(World(At.P),R.RotateVector(At.N.GetSafeNormal()),At.Dye);
                if(!J || !K)continue;
                const int D=M.P.Num()-1,E=D-1,B=D-Cols-1,A=B-1;
                const bool Flip=(((M.P[D]-M.P[A])^(M.P[E]-M.P[B]))|(M.N[A]+M.N[D]))<0.;
                if(Flip){M.Tri(A,B,D);M.Tri(A,D,E);}
                else {M.Tri(A,D,B);M.Tri(A,E,D);}
            }
    }
    // A soft body from corners and faces that run counterclockwise from outside. A corner
    // counts by its angle and by the breadth of its face, so no diagonal shows.
    void Mould(const FKnots& Knots,const FFaces& Faces) const
    {
        Reef::FReefMesh& M=Art();
        const FQuat R=Kit.Turn(Face);
        const int First=M.P.Num();
        TArray<V,TInlineAllocator<48>> Sum;
        Sum.Init(V::ZeroVector,Knots.Num());
        for(int T=0;T+2<Faces.Num();T+=3)
        {
            const V Tip[]={Knots[Faces[T]].P,Knots[Faces[T+1]].P,Knots[Faces[T+2]].P};
            const V Cross=(Tip[1]-Tip[0])^(Tip[2]-Tip[0]);
            const double Twice=Cross.Size();
            for(int K=0;K<3;++K)
                Sum[Faces[T+K]]+=Cross*atan2(Twice,(Tip[(K+1)%3]-Tip[K])|(Tip[(K+2)%3]-Tip[K]));
        }
        for(int K=0;K<Knots.Num();++K)
            M.Vertex(World(Knots[K].P),R.RotateVector(Sum[K].GetSafeNormal(1.e-12,V::UpVector)),Knots[K].Dye);
        for(int T=0;T+2<Faces.Num();T+=3)M.Tri(First+Faces[T],First+Faces[T+2],First+Faces[T+1]);
    }
    // A skin in rows that climb and columns that go round, counterclockwise from above. It
    // costs 2*Cols triangles a row, or Cols where it closes to a point.
    template<class F> void Loft(int Rows,int Cols,int Shut,F Form) const
    {
        FKnots Knots;
        FFaces Faces;
        TArray<int,TInlineAllocator<12>> Line;
        const bool Open=(Shut&Unrolled)!=0;
        auto Point=[&](int J){return (J==0 && (Shut&ShutFoot)) || (J==Rows && (Shut&ShutTip));};
        for(int J=0;J<=Rows;++J)
        {
            Line.Add(Knots.Num());
            const int Count=Point(J)?1:Open?Cols+1:Cols;
            for(int K=0;K<Count;++K)Knots.Add(Form(J,K));
        }
        auto Tri=[&](int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);};
        for(int J=0;J<Rows;++J)
            for(int K=0;K<Cols;++K)
            {
                const bool Low=Point(J),High=Point(J+1);
                const int Next=Open?K+1:(K+1)%Cols,Over=Line[J+1]+(High?0:Next);
                if(!Low)Tri(Line[J]+K,Line[J]+Next,Over);
                if(!High)Tri(Line[J]+(Low?0:K),Over,Line[J+1]+K);
            }
        Mould(Knots,Faces);
    }
    // Cloth or planking over a grid of points. Every cell has a coat of its own, and the light
    // runs on from one to the next. Faces Cols x Rows. Rolled closes the columns to a tube.
    template<class FPoint,class F> void Quilt(int Cols,int Rows,FPoint At,F Tone,bool Rolled=false) const
    {
        Reef::FReefMesh& M=Art();
        auto Spot=[&](int I,int J){return World(At(Rolled?I:FMath::Clamp(I,0,Cols),FMath::Clamp(J,0,Rows)));};
        for(int I=0;I<Cols;++I)
            for(int J=0;J<Rows;++J)
            {
                const Glaze Dye=Tone(I,J);
                const int K=M.P.Num();
                for(int E=0;E<4;++E)
                {
                    const int X=I+(E==1 || E==2?1:0),Y=J+(E>1?1:0);
                    M.Vertex(Spot(X,Y),((Spot(X+1,Y)-Spot(X-1,Y))^(Spot(X,Y+1)-Spot(X,Y-1))).GetSafeNormal(1.e-8,V::UpVector),Dye);
                }
                M.Tri(K,K+2,K+1);
                M.Tri(K,K+3,K+2);
            }
    }
    // Squared timber between two points. Wide is level, Deep is upright.
    void Beam(V A,V B,double Wide,double Deep,Glaze Dye,int Hidden=0) const
    {
        const V Run=B-A;
        Box((A+B)*.5,V(Run.Size()*.5,Wide,Deep),Dye,
            FQuat(V::UpVector,atan2(Run.Y,Run.X))*FQuat(V::RightVector,-atan2(Run.Z,Run.Size2D())),Hidden);
    }
    // Squared timber steamed into a curve. Side is square to the plane it bends in. Its faces
    // follow the bend, and are rounded too far for the relief to take them for a boarded wall.
    // 8 triangles a length, or 6 where its foot is bedded in something, and 2 for each end
    // that shows.
    void Bent(std::initializer_list<V> Nodes,V Side,double Wide,double Deep,Glaze Dye,int Hidden=NoTail) const
    {
        const V* Node=Nodes.begin();
        const int Rows=int(Nodes.size())-1;
        auto Run=[&](int J){return (Node[FMath::Min(J+1,Rows)]-Node[FMath::Max(J-1,0)]).GetSafeNormal();};
        auto Mark=[&](int J,double A,double B){return Node[J]+Side*(A*Wide)+(Run(J)^Side)*(B*Deep);};
        for(int Q=0;Q<4;++Q)
        {
            if(Q==3 && (Hidden&NoFoot))continue;
            Veneer(Rows,1,[&](int J,int K)
            {
                const double Way=Q%2?-1.:1.,E=K?1.:-1.;
                const V Over=Run(J)^Side;
                return Q<2?FLit{Mark(J,Way,E),Side*Way+Over*(.44*E),Dye}:FLit{Mark(J,E,Way),Over*Way+Side*(.44*E),Dye};
            });
        }
        for(int End:{0,1})
        {
            if(Hidden&(End?NoNose:NoTail))continue;
            const int J=End?Rows:0;
            const V Out=Run(J)*(End?1.:-1.);
            Patch({{Mark(J,-1,-1),Out,Dye},{Mark(J,1,-1),Out,Dye},{Mark(J,1,1),Out,Dye},{Mark(J,-1,1),Out,Dye}});
        }
    }
    // Tapered pole with open ends, a little darker where it starts. Bury them or let them read as
    // cut bamboo.
    void Cane(V A,V B,double R0,double R1,Glaze Dye,int Sides=6) const
    {
        const V Run=B-A;
        Thrown(A,{{R0,0,Tint(Dye,.88)},{R1,Run.Size(),Tint(Dye,1.06)}},Sides,
               FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal()));
    }
    // Bamboo in lengths. Each is darkest where it grows out of a joint and pales up to the next.
    // 2*Sides triangles a length.
    void Culm(V A,V B,double R0,double R1,int Joints,int Sides=6) const
    {
        const V Run=B-A;
        const double Long=Run.Size()/Joints;
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal());
        for(int K=0;K<Joints;++K)
            Thrown(A,{{FMath::Lerp(R0,R1,double(K)/Joints)*1.05,Long*K,Tint(Bamboo,.76)},
                      {FMath::Lerp(R0,R1,double(K+1)/Joints)*.96,Long*(K+1),Tint(Bamboo,1.07)}},Sides,Q);
    }
    // A cord or a chain. It has two narrow faces that never turn edge on together. 4 triangles.
    void Thread(V A,V B,double R,Glaze Dye) const
    {
        const V Run=(B-A).GetSafeNormal(),Side=(Run^(FMath::Abs(Run.X)<.8?V(1,0,0):V(0,1,0))).GetSafeNormal(),Out=Side^Run;
        Veneer(1,2,[&](int J,int K)
        {
            const double W=K-1.;
            return FLit{(J?B:A)+Side*(R*W)+Out*(R*(K==1?.9:-.5)),Side*W+Out*(K==1?1.:.2),Dye};
        });
    }
    // A round bar bent through a few places, thinner or thicker at its far end. Sky is any
    // direction that it never runs along. 2*Sides triangles a length, with open ends.
    void Cord(std::initializer_list<V> Nodes,V Sky,double R0,double R1,int Sides,Glaze Dye) const
    {
        const V* Node=Nodes.begin();
        const int Rows=int(Nodes.size())-1;
        Loft(Rows,Sides,0,[&](int J,int K)
        {
            const V Run=(Node[FMath::Min(J+1,Rows)]-Node[FMath::Max(J-1,0)]).GetSafeNormal(),Over=(Sky-Run*(Sky|Run)).GetSafeNormal();
            const double A=Tau*K/Sides,Girth=FMath::Lerp(R0,R1,double(J)/Rows);
            return FKnot{Node[J]+((Over^Run)*cos(A)+Over*sin(A))*Girth,Tint(Dye,1.+.14*sin(A))};
        });
    }
    // Turned or thrown in one piece, from hoops listed upward for an outer surface. Light runs
    // on over a bend and breaks at an edge sharper than seventy degrees, as at the sawn end of
    // a roll, and paint blends from hoop to hoop. Bulge rolls the light over wherever it breaks
    // or the piece ends, as on a cord or a moulding. Twist turns every hoop by that share of a
    // side against the last one. At a half, an outline shows twice the corners for nothing. Sides
    // is for every hoop that has no count of its own.
    void Spin(V Base,TConstArrayView<FHoop> Hoops,int Sides,FQuat Q,double Bulge,double Twist) const
    {
        Reef::FReefMesh& M=Art();
        const V Hub=World(Base);
        const FQuat R=Turn(Q);
        const int Last=Hoops.Num()-1;
        auto Slope=[&](int J){return FVector2D(Hoops[J+1].Z-Hoops[J].Z,Hoops[J].R-Hoops[J+1].R).GetSafeNormal();};
        auto Corners=[&](int J){return Hoops[J].Count?Hoops[J].Count:Sides;};
        for(int J=0;J<Last;++J)
        {
            const FVector2D Band=Slope(J),Along(-Band.Y,Band.X);
            FVector2D Light[]={Band-Along*Bulge,Band+Along*Bulge};
            // Where it runs on, both bands have to agree, so neither of them bulges there.
            if(J>0 && (Slope(J-1)|Band)>.3)Light[0]=Band+Slope(J-1);
            if(J+1<Last && (Slope(J+1)|Band)>.3)Light[1]=Band+Slope(J+1);
            // A closed end takes the corners of the hoop next to it.
            const int Each[]={Corners(Hoops[J].R>0.?J:J+1),Corners(Hoops[J+1].R>0.?J+1:J)};
            // How far round a corner lies, in turns.
            auto Place=[&](int I,int E){return double(I)/Each[E]-Twist*(J+E)/Sides;};
            auto Mark=[&](int I,int E)
            {
                // The middle of a closed end looks straight along the axis.
                const FHoop& At=Hoops[J+E];
                const double A=Tau*Place(I,E);
                const V D(cos(A),sin(A),0);
                const V N=At.R>0.?D*Light[E].X+V(0,0,Light[E].Y):V(0,0,Band.Y<0.?-1.:1.);
                M.Vertex(Hub+R.RotateVector(D*At.R+V(0,0,At.Z)),R.RotateVector(N.GetSafeNormal()),At.Dye);
            };
            const int K=M.P.Num();
            if(Each[0]==Each[1])
            {
                // Corners go in pairs, by which the relief knows a turned piece.
                for(int I=0;I<=Each[0];++I)
                {
                    Mark(I,0);
                    Mark(I,1);
                    if(!I)continue;
                    const int Here=K+2*I;
                    if(Hoops[J].R>0.)M.Tri(Here-2,Here+1,Here);
                    if(Hoops[J+1].R>0.)M.Tri(Here-2,Here-1,Here+1);
                }
                continue;
            }
            // Two hoops that differ are laced together. Whichever has its next corner sooner goes on.
            for(int E:{0,1})
                for(int I=0;I<=Each[E];++I)Mark(I,E);
            const int Over=K+Each[0]+1;
            for(int Low=0,High=0;Low<Each[0] || High<Each[1];)
            {
                const bool Below=High==Each[1] || (Low<Each[0] && Place(Low+1,0)<=Place(High+1,1));
                M.Tri(K+Low,Over+High,Below?K+Low+1:Over+High+1);
                if(Below)++Low;
                else ++High;
            }
        }
    }
    void Thrown(V Base,std::initializer_list<FHoop> Hoops,int Sides,FQuat Q=FQuat::Identity,double Bulge=0.,
                double Twist=0.) const
    {
        Spin(Base,TConstArrayView<FHoop>(Hoops.begin(),int(Hoops.size())),Sides,Q,Bulge,Twist);
    }
    // The same in one colour. Rings are (radius, height).
    void Turned(V Base,std::initializer_list<FVector2D> Rings,Glaze Dye,int Sides,FQuat Q=FQuat::Identity) const
    {
        TArray<FHoop,TInlineAllocator<8>> Hoops;
        for(const FVector2D& Ring:Rings)Hoops.Add(FHoop{Ring.X,Ring.Y,Dye});
        Spin(Base,Hoops,Sides,Q,0.,0.);
    }
    // A binding round something: one plain band that is lit as if it were round. Low and High
    // are its edges as (radius, height). The edge that a fighter sees from its open side lies
    // close to what it binds, so that no slot shows behind it. That is the upper one below the
    // eye and the lower one above it. Lower is a count of corners for the lower edge alone.
    void Hoop(V Base,FVector2D Low,FVector2D High,Glaze Dye,int Sides,FQuat Q=FQuat::Identity,int Lower=0) const
    {
        Thrown(Base,{{Low.X,Low.Y,Tint(Dye,.84),Lower},{High.X,High.Y,Tint(Dye,1.05)}},Sides,Q,.8);
    }
    // The same rings in basketwork. Every second strand passes in front of its neighbours and
    // is lit as a round one, and a row is darkest where it goes under the next. Sides must be
    // even.
    void Wicker(V Base,std::initializer_list<FVector2D> Rings,int Sides,Glaze Light,Glaze Dark,
                FQuat Q=FQuat::Identity) const
    {
        Reef::FReefMesh& M=Art();
        const FQuat R=Turn(Q);
        const V Hub=World(Base);
        const FVector2D* Ring=Rings.begin();
        const int Last=int(Rings.size())-1;
        auto Slope=[&](int J){return FVector2D(Ring[J+1].Y-Ring[J].Y,Ring[J].X-Ring[J+1].X).GetSafeNormal();};
        for(int Row=0;Row<Last;++Row)
        {
            FVector2D Ends[]={Slope(Row),Slope(Row)};
            if(Row>0)Ends[0]=(Ends[0]+Slope(Row-1)).GetSafeNormal();
            if(Row+1<Last)Ends[1]=(Ends[1]+Slope(Row+1)).GetSafeNormal();
            for(int J=0;J<Sides;++J)
            {
                const bool Behind=(J+Row)%2!=0;
                const double Swell=Behind?-.1:.34;
                const Glaze Coats[]={Tint(Behind?Dark:Light,.8),Tint(Behind?Dark:Light,1.07)};
                const int K=M.P.Num();
                for(int E=0;E<2;++E)
                {
                    const double A=Tau*(J+E)/Sides;
                    const V D(cos(A),sin(A),0);
                    for(int T=0;T<2;++T)
                        M.Vertex(Hub+R.RotateVector(D*Ring[Row+T].X+V(0,0,Ring[Row+T].Y)),
                                 R.RotateVector((D*Ends[T].X+V(0,0,Ends[T].Y+(T?Swell:-Swell))).GetSafeNormal()),Coats[T]);
                }
                M.Tri(K,K+3,K+2);
                M.Tri(K,K+1,K+3);
            }
        }
    }
    // The same rings again as a cooper would close them. Every stave is planed a little round,
    // so the joints between them show.
    void Staves(V Base,std::initializer_list<FVector2D> Rings,int Sides,Glaze Light,Glaze Dark) const
    {
        Reef::FReefMesh& M=Art();
        const FQuat R=Kit.Turn(Face);
        const V Hub=World(Base);
        const FVector2D* Ring=Rings.begin();
        // How much further than its edge a stave turns. Beyond 20 degrees it would lose its grain.
        const double Round=FMath::Min(1.5,.34*Sides/UE_DOUBLE_PI);
        for(int J=0;J<Sides;++J)
            for(int Row=0;Row+1<int(Rings.size());++Row)
            {
                const FVector2D& Low=Ring[Row];
                const FVector2D& High=Ring[Row+1];
                const Glaze Dye=J%2?Dark:Light;
                const int K=M.P.Num();
                for(int E=0;E<2;++E)
                {
                    const double A=Tau*(J+E)/Sides,B=Tau*(J+.5+(E-.5)*Round)/Sides;
                    const V D(cos(A),sin(A),0);
                    const V N=R.RotateVector((V(cos(B),sin(B),0)*(High.Y-Low.Y)+V(0,0,Low.X-High.X)).GetSafeNormal());
                    M.Vertex(Hub+R.RotateVector(D*Low.X+V(0,0,Low.Y)),N,Tint(Dye,Row?1.:.78));
                    M.Vertex(Hub+R.RotateVector(D*High.X+V(0,0,High.Y)),N,Dye);
                }
                M.Tri(K,K+3,K+2);
                M.Tri(K,K+1,K+3);
            }
    }
    // A woven panel facing Across x Up, coloured per cell. Strands go over and under each
    // other, so every second cell bends the other way. Bare is a cell, counted up the columns,
    // that something else covers on both sides.
    template<class F> void Weave(V Corner,V Across,V Up,int Cols,int Rows,F Tone,int Bare=-1) const
    {
        const V DU=Across/double(Cols),DW=Up/double(Rows),Out=(Across^Up).GetSafeNormal();
        const V Lean[]={DU.GetSafeNormal()*.25,DW.GetSafeNormal()*.25};
        for(int I=0;I<Cols;++I)
            for(int J=0;J<Rows;++J)
            {
                if(I*Rows+J==Bare)continue;
                const V A=Corner+DU*double(I)+DW*double(J);
                const Glaze Dye=Tone(I,J);
                const int Way=(I+J)%2;
                auto At=[&](int X,int Y){return FLit{A+DU*double(X)+DW*double(Y),Out+Lean[Way]*((Way?Y:X)*2.-1.),Dye};};
                Patch({At(0,0),At(1,0),At(1,1),At(0,1)});
            }
    }
    // The flat end of a turned piece, with its corners on the corners of that. It is cut from
    // edge to edge, as a middle in the same plane would add nothing. Sides-2 triangles. Dome
    // leans the light out evenly towards the rim, so that the end looks a little rounded. Up to
    // .38 it still counts as flat and keeps its straw.
    void Cap(V Mid,double R,Glaze Dye,int Sides,FQuat Q=FQuat::Identity,bool Down=false,double Dome=0.) const
    {
        const V Out=Q.GetAxisZ()*(Down?-1.:1.);
        TArray<FLit,TInlineAllocator<24>> Rim;
        for(int K=0;K<Sides;++K)
        {
            const V D=Q.RotateVector(V(cos(Tau*K/Sides),sin(Tau*K/Sides),0));
            Rim.Add(FLit{Mid+D*R,Out+D*Dome,Dye});
        }
        Fan(Rim);
    }
    // An eye that bulges a little, with a pupil proud of the white. Light makes both of them
    // rounder than they are. 17 triangles, or 12 with 7 sides for one that flies high up.
    void Eye(V Mid,V Normal,double R,int Sides=10) const
    {
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Normal);
        Thrown(Mid,{{R,0,Tint(Paper,.82)},{0,R*.2,Paper}},Sides,Q,.6);
        Thrown(Mid,{{R*.54,R*.1+.8,Soot},{0,R*.22+1.,Tint(Soot,1.6)}},FMath::Max(5,Sides*7/10),Q,.6);
    }
    // Leaf as it was tipped out: dark round the rim, with an uneven shoulder that is pale where
    // it dries. The shoulder is turned half a side against the rim, so that no ridge runs down
    // from the top. 3*Sides triangles, or Sides for a mound in one row.
    void Heap(V Mid,double R,double Tall,Glaze Dye,int Sides,int Rows=2) const
    {
        const int Key=int(R*5.+Tall*3.+Mid.X+2.*Mid.Y);
        Loft(Rows,Sides,ShutTip,[&](int J,int K)
        {
            if(J==Rows)return FKnot{Mid+V(R*.07,R*-.05,Tall),Tint(Dye,1.14)};
            const double A=Tau*(K-.5*J)/Sides,Odd=Speck(Key+K),Far=R*(J?.5+.2*Odd:1.);
            return FKnot{Mid+V(cos(A)*Far,sin(A)*Far,J?Tall*(.64+.26*Speck(Key+K+31)):0.),Tint(Dye,J?.84+.36*Odd:.62+.2*Odd)};
        });
    }
    // Leaf is spread by hand, thin at the rim and raked in to the middle. A tray is seen by its
    // outline, so the rim is rounder than the leaf that is tucked under its lip. The rim is one
    // band, lit from its side round to its face like the rolled cane it stands for. 36
    // triangles, or 52 with a rim of 20 for the big screens.
    void Tray(V Mid,double R,Glaze Leaves,FQuat Q=FQuat::Identity,int Sides=14) const
    {
        const int Rakes=Sides*3/5;
        Thrown(Mid,{{R,0,Tint(Reed,.7)},{R*.87,6,Tint(Reed,1.05)}},Sides,Q,.9);
        Loft(1,Rakes,ShutTip,[&](int J,int K)
        {
            const double A=Tau*K/Rakes,Far=J?0.:R*.94;
            return FKnot{Mid+Q.RotateVector(V(cos(A)*Far,sin(A)*Far,J?3.+R*.09:1.6)),Tint(Leaves,J?1.1:.68+.36*Speck(K*7+int(R)))};
        });
    }
    // 84 triangles, and 10 more where the rim stands below the eye and shows its outline. A
    // plain mound that leaves room for a hat saves 16. The hem leans in over the leaf and closes
    // on it, although the two have a different number of corners.
    void Basket(V Mid,double R,double H,Glaze Leaves,Glaze Band,int Rows=2) const
    {
        const bool Low=Mid.Z+H<140.;
        Wicker(Mid,{{R*.74,-3},{R*.96,H*.44},{R,H*.88}},10,Reed,Rush);
        Hoop(Mid,{R*1.08,H*.85},{R*.93,H},Band,Low?14:10,FQuat::Identity,Low?16:0);
        Heap(Mid+V(0,0,H*.935),R*(Low?.97:.945),R*.42+H*.015,Leaves,8,Rows);
    }
    // Hangs from Hook on two cords. The lowest point is Drop+H below it. It is walked under, so
    // its bottom is lit as a round one. 54 triangles.
    void Hang(V Hook,double Drop,double R,double H,Glaze Leaves) const
    {
        const V Rim=Hook-V(0,0,Drop);
        for(int K:{-1,1})Thread(Hook,Rim+V(0,K*R*.96,0),1.5,Soot);
        Wicker(Rim,{{R*.62,-H},{R*.98,-H*.42},{R,0}},8,Reed,Rush);
        Cap(Rim-V(0,0,H),R*.62,Tint(Rush,.8),8,FQuat::Identity,true,.38);
        Heap(Rim-V(0,0,2),R*.96,R*.34+2.,Leaves,8,1);
    }
    // Hangs from Hook on a cord. The lowest point is Drop+2.55R below it. The paper is one full
    // curve, brightest about the candle, and its outline bends by 20 degrees at a time. It is
    // looked up at, so the two broadest hoops are turned against each other and round it off
    // from below. Its ends lie inside the caps, where five corners will do. The light of the
    // paper reaches the rim of either cap. 88 triangles, or 60 for a small one, which has no
    // hoops at the shoulders.
    void Lamp(V Hook,double Drop,double R) const
    {
        const V Mid=Hook-V(0,0,Drop+R*1.3);
        Thread(Hook,Mid+V(0,0,R*1.2),1.6,Soot);
        Thrown(Mid,{{0,-R*1.25,Soot},{R*.64,-R*.98,Umber}},7);
        if(R>16.)
            Thrown(Mid,{{R*.56,-R,Flame,5},{R*.85,-R*.655,Ember,7},{R,-R*.24,Candle},{R,R*.24,Candle},{R*.85,R*.655,Ember,7},{R*.56,R,Flame,5}},
                   8,FQuat::Identity,0.,.5);
        else Thrown(Mid,{{R*.56,-R,Flame,5},{R,-R*.36,Candle},{R,R*.36,Candle},{R*.56,R,Flame,5}},8,FQuat::Identity,0.,.5);
        Thrown(Mid,{{R*.66,R*.97,Umber},{0,R*1.28,Soot}},7);
    }
    // A floor cushion, drawn out at its corners and fullest in the middle. 24 triangles.
    void Cushion(V Mid,double Half,double Tall,double Yaw,Glaze Dye) const
    {
        Loft(2,8,ShutTip,[&](int J,int K)
        {
            const bool Corner=K%2!=0;
            const double A=Yaw+Tau*K/8.,Far=Half*(J==2?0.:J?(Corner?.92:.72):(Corner?1.38:.97));
            return FKnot{Mid+V(cos(A)*Far,sin(A)*Far,Tall*(J==2?1.08:J?(Corner?.74:.94):0.)),Tint(Dye,J==2?1.08:J?1.02:.62)};
        });
    }
    // A boss set on its corner and cut to a low point. Out and Up are unit vectors.
    void Stud(V Mid,V Out,V Up,double R,double Proud,Glaze Dye) const
    {
        const V Rim[]={Mid-Up*R,Mid+(Up^Out)*R,Mid+Up*R,Mid-(Up^Out)*R},Peak=Mid+Out*Proud;
        for(int K=0;K<4;++K)
        {
            const V A=Rim[K],B=Rim[(K+1)%4],Lit=(B-A)^(Peak-A);
            Patch({{A,Lit,Dye},{B,Lit,Dye},{Peak,Lit,Dye}});
        }
    }
    // Light cloth on the wind, from its two corners at the pole to the two that fly. 6 triangles.
    void Pennant(V Low,V High,V LowTip,V HighTip,Glaze Dye) const
    {
        const V Side=((High-Low)^(HighTip-High)).GetSafeNormal();
        const double Sway=(HighTip-High).Size()*.07;
        Quilt(3,1,[&](int I,int J)
        {
            const double T=I/3.;
            return FMath::Lerp(J?High:Low,J?HighTip:LowTip,T)+Side*(Sway*sin(T*5.4));
        },[&](int I,int){return Tint(Dye,I==1?.86:1.04);});
    }
    // A carp at the surface. Its back stands clear of the water, with a patch of colour across
    // it, and its tail swings. A blunt head, broad shoulders and a long taper to the root of
    // the tail. Faces Fore x Flat. 20 triangles.
    void Swim(V Mid,V Fore,V Flat,Glaze Body,Glaze Fleck) const
    {
        const V Lift=(Fore^Flat).GetSafeNormal();
        // Place along the fish, half its width, its swing to one side and the height of its back.
        static constexpr double Back[6][4]={{.5,0,.03,.2},{.4,.25,.015,1.7},{.2,.4,0,2.8},
                                            {-.04,.33,.025,2.5},{-.22,.16,.085,1.4},{-.36,0,.17,.2}};
        Loft(5,2,ShutFoot|ShutTip|Unrolled,[&](int J,int K)
        {
            const double* At=Back[J];
            const double W=K-1.;
            const bool Edged=J%5!=0 && K!=1,Marked=J==3?K<2:J==2 && K==1;
            return FKnot{Mid+Fore*At[0]+Flat*(At[2]+At[1]*W)+Lift*(Edged?-1.:At[3]),Marked?Fleck:Tint(Body,Edged?.8:1.05)};
        });
        const V Root=Mid-Fore*.34+Flat*.16-Lift*.6;
        for(int S:{-1,1})
        {
            Patch({{Root,Lift,Body},{Root-Fore*.28+Flat*(.05+.32*S),Lift+Flat.GetSafeNormal()*(.3*S),Tint(Body,1.15)},{Root-Fore*.12+Flat*.04,Lift,Body}});
            const V Hip=Mid+Fore*.12+Flat*(.34*S)-Lift*.8;
            Patch({{Hip,Lift,Body},{Hip-Fore*.12+Flat*(.34*S),Lift,Tint(Body,1.15)},{Hip-Fore*.16+Flat*(.02*S),Lift,Body}});
        }
    }
    // Flat painted carp. Faces Fore x Flat.
    void Carp(V Mid,V Fore,V Flat,Glaze Body,Glaze Fleck) const
    {
        const V Lift=(Fore^Flat).GetSafeNormal()*.7;
        Sheet(Mid+Fore*.5,Mid+Fore*.1+Flat*.5,Mid-Fore*.3,Mid+Fore*.1-Flat*.5,Body);
        Sheet(Mid+Fore*.28+Lift,Mid+Fore*.08+Flat*.28+Lift,Mid-Fore*.1+Lift,Mid+Fore*.04-Flat*.2+Lift,Fleck);
        Sheet(Mid-Fore*.26,Mid-Fore*.54+Flat*.42,Mid-Fore*.42,Mid-Fore*.54-Flat*.42,Body);
    }
    // Two leaves and a bud, the pick that makes fine tea. Each is painted light and
    // dark on either side of its rib. Stem and Flat reach the rim of the crest it
    // sits on, which faces Stem x Flat.
    void Sprig(V Mid,V Stem,V Flat) const
    {
        const V Lift=(Stem^Flat).GetSafeNormal();
        auto Mark=[&](double Across,double Up,double Proud){return Mid+Flat*Across+Stem*Up+Lift*Proud;};
        Sheet(Mark(-.15,-.8,.6),Mark(-.04,-.2,.6),Mark(.04,-.2,.6),Mark(-.08,-.82,.6),Leaf(1));
        // Root, tip and half width, as shares of the crest.
        static constexpr double Shoots[3][5]={{0,-.34,.76,.2,.21},{0,-.2,-.7,.42,.19},{0,-.22,.06,.84,.12}};
        for(int K=0;K<3;++K)
        {
            const double* At=Shoots[K];
            const V Root=Mark(At[0],At[1],.9+.3*K),Tip=Mark(At[2],At[3],.9+.3*K);
            const V Half=(Lift^(Tip-Root)).GetSafeNormal()*(Stem.Size()*At[4]);
            auto Rim=[&](double T,double W){return FMath::Lerp(Root,Tip,T)+Half*W;};
            const int Right=K==1?0:1; // The upper half of a leaf is the light one.
            Sheet(Root,Tip,Rim(.7,.74),Rim(.3,1),Leaf(Right));
            Sheet(Root,Rim(.3,-1),Rim(.7,-.74),Tip,Leaf(1-Right));
        }
    }
    // Carp windsock on a two-line bridle, caught mid-swim: it sags with its
    // own weight and sways a little across the wind.
    void Sock(V Anchor,V Dir,double Len,double Girth,Glaze Back,Glaze Belly) const
    {
        constexpr int Sides=8,Rows=5;
        static constexpr double Along[]={0,.15,.36,.6,.82,1},Fat[]={.66,.95,1,.78,.48,.26};
        const V Mouth=Anchor+Dir*48-V(0,0,6),Side(-Dir.Y,Dir.X,0);
        auto Spine=[&](double T)
        {
            return Mouth+Dir*(Len*T)+Side*(Len*.07*sin(T*5.1))-V(0,0,Len*.13*T*T);
        };
        auto Skin=[&](int I,int J)
        {
            const double A=Tau*J/Sides;
            return Spine(Along[I])+(Side*cos(A)+V(0,0,1.12*sin(A)))*(Girth*Fat[I]);
        };
        // One seamless tube of silk. Only its dyes change from cell to cell.
        Quilt(Sides,Rows,[&](int J,int I){return Skin(I,J);},[&](int J,int I)
        {
            return I==0?Brass:Oiled(J>=4?Belly:(I+J/2)%3==0?Paper:Back);
        },true);
        const V Root=Spine(1.);
        for(int K:{-1,1})
        {
            Sheet(Root+V(0,0,K*Girth*.26),Root+Dir*(Len*.24)+V(0,0,K*Girth*1.05),Root+Dir*(Len*.13),Root,Back);
            const V Hip=Spine(.34)+Side*(K*Girth*.95);
            Sheet(Hip,Hip+Side*(K*Girth*.8)+Dir*(Len*.1)-V(0,0,Girth*.5),
                  Hip+Side*(K*Girth*.5)+Dir*(Len*.2)-V(0,0,Girth*.4),Hip+Dir*(Len*.1),Brass);
            Eye(Spine(.12)+Side*(K*Girth*.92)+V(0,0,Girth*.16),Side*double(K),Girth*.3,7);
            Thread(Mouth+V(0,0,K*Girth*.6),Anchor,1.4,Soot);
        }
    }
};

struct FCamp
{
    FNightBuild Kit;
    FRandomStream Plan; // Where things stand. Collision depends on this stream alone.
    FRandomStream Whim; // Patterns and small props.
    const double Hand;  // 1 or -1. Mirrors the whole plan across the lane.
    const FDyes Dyes;
    const Glaze Wood,Cloth,Edge;

    FCamp(FNightLandscape& Site,V Origin,double Yaw,uint32 Seed,const FDyes& Vat)
        :Kit(Site,Origin,Yaw),Plan(int32(Seed)),Whim(int32(Scramble(Seed+0x9e3779b9u))),
         Hand(Plan.FRand()<.5f?-1.:1.),Dyes(Vat),
         Wood(Vat.Timber,.78f),Cloth(Vat.Main,.72f),Edge(Vat.Trim,.74f){}

    // Mirrors position and turn, not the piece itself. Pieces with a lane side use Hand.
    FStand Raise(Part Type,const FSpot& P,int Strength=0)
    {
        return {Kit,Kit.Panel(Type,Strength),V(P.X,P.Y*Hand,0),FQuat(V::UpVector,P.Yaw*Hand)};
    }
    FStand Upon(const FStand& Base,Part Type,int Strength=0)
    {
        const int Top=Kit.Panel(Type,Strength);
        Kit.RestOn(Top,Base.Id);
        return {Kit,Top,Base.Foot,Base.Face};
    }
    FSpot Loose(double X,double Y,double Yaw)
    {
        const double DX=Plan.FRandRange(-14.f,14.f);
        const double DY=Plan.FRandRange(-10.f,10.f);
        const double DA=Plan.FRandRange(-.1f,.1f);
        return {X+DX,Y+DY,Yaw+DA};
    }
    template<int N> void Deal(FSpot (&Pitch)[N])
    {
        for(int K=N-1;K>0;--K)Swap(Pitch[K],Pitch[Plan.RandRange(0,K)]);
    }
    V Breeze(const FStand& S) const
    {
        return S.Face.UnrotateVector(Kit.Heading.UnrotateVector(V(cos(Wind),sin(Wind),0)));
    }

    // Lantern tea.

    // Reed screen on two back legs. Trays face the sun in the order leaf cures.
    // A low one without trays dries loose leaf in bands.
    void Rack(const FSpot& P,double Wide,double Tall,int Trays)
    {
        const FStand S=Raise(Part::Timber,P,Trays>3?150:110);
        const double Lean=.2;
        const FQuat Tilt(V::RightVector,-Lean);
        const V Toe(Tall*.5*sin(Lean),0,0);
        auto Slope=[&](double Out,double Across,double Up){return Toe+Tilt.RotateVector(V(Out,Across,Up));};
        for(int K:{-1,1})
        {
            S.Culm(Slope(0,K*Wide,-9),Slope(0,K*Wide,Tall+17),7.5,6,Trays>3?2:1);
            // A strut from the ground to the back of the screen, which covers its end.
            const V Head=Slope(-6,K*Wide*.76,Tall*.84),Heel(Head.X-64,Head.Y,-6);
            S.Beam(Head+(Head-Heel).GetSafeNormal()*4.,Heel,4,4,Wood,NoEnds);
        }
        S.Beam(Slope(0,-Wide-15,Tall-4),Slope(0,Wide+15,Tall-4),5,5,Wood);
        S.Beam(Slope(0,-Wide-9,19),Slope(0,Wide+9,19),5,5,Wood,NoFoot);
        const int Stage=Whim.RandRange(0,3);
        // The reeds run into both rails.
        S.Weave(Slope(0,-Wide,24),V(0,2*Wide,0),Tilt.RotateVector(V(0,0,Tall-32)),6,4,[&](int I,int J)
        {
            if(!Trays && J%2)return Leaf(Stage+J/2);
            return (I+J)%2?Rush:Reed;
        });
        static constexpr double Moons[5][3]={{-74,84,64},{66,70,53},{8,177,55},{103,167,39},{-93,196,41}};
        const double Span=Wide/138.,Rise=Tall/268.;
        // The two big screens are what their camp is about, and it has the triangles to spare.
        const int Round=Trays>3?20:14;
        for(int K=0;K<Trays;++K)
            S.Tray(Slope(3,Moons[K][0]*Span*Hand,Moons[K][1]*Rise),Moons[K][2]*FMath::Min(Span,Rise),
                   Leaf(Stage+K),Tilt*FQuat(V::RightVector,Quarter),Round);
        if(Trays>4)
        {
            S.Tray(V(98,-46*Hand,0),52,Leaf(Stage),FQuat::Identity,Round);
            S.Tray(V(104,62*Hand,0),40,Leaf(Stage+1),FQuat::Identity,Round);
        }
        S.Block(Slope(0,0,Tall*.5),V(7,Wide+8,Tall*.5+4),Tilt);
    }
    // Two chests on the ground, one open and heaped, and a small one on top.
    void Chests(const FSpot& P)
    {
        const FStand S=Raise(Part::Prop,P,130);
        const FQuat Skew(V::UpVector,.1),Cant(V::UpVector,-.16);
        S.Box(V(0,-46,33),V(38,42,36),Umber,FQuat::Identity,NoFoot|NoTop);
        S.Lid(V(0,-46,71),V(41,45,4),2.6,Wood);
        S.Box(V(0,-46,34),V(39.4,6,35),Brass,FQuat::Identity,NoFoot|NoTop);
        S.Box(V(2,45,28),V(36,40,31),Cloth,Skew,NoFoot);
        S.Box(V(2,45,28),V(37.3,6,31.3),Brass,Skew,NoFoot);
        // Leaf fills the open chest to its corners and is heaped above them.
        const Glaze Dried=Leaf(Whim.RandRange(0,3));
        S.Loft(2,8,ShutTip,[&](int J,int K)
        {
            if(J==2)return FKnot{V(5,43,79),Tint(Dried,1.14)};
            const double U=cos(Tau*K/8.),W=sin(Tau*K/8.),Odd=Speck(K+3),Far=(J?.5+.18*Odd:1.)/FMath::Max(FMath::Abs(U),FMath::Abs(W));
            return FKnot{V(2,45,J?70+6*Speck(K+21):58)+Skew.RotateVector(V(U*34,W*38,0)*Far),Tint(Dried,J?.84+.36*Odd:.62+.2*Odd)};
        });
        S.Box(V(52,52,32),V(3.5,40,34),Wood,FQuat(V::RightVector,-.32),NoFoot|NoTail); // its lid, leaning against it
        const V Top(-1,-43,101);
        S.Box(Top,V(33,37,26),Edge,Cant,NoFoot|NoTop);
        S.Lid(Top+V(0,0,29),V(36,40,4),2.6,Wood,Cant);
        for(int K:{-1,1})
        {
            const V Out=Cant.RotateVector(V(K,0,0));
            S.Stud(Top+Out*33.2,Out,V::UpVector,15.5,3.4,Cloth);
        }
        S.Block(V(1,-1,33),V(38,88,36));
        S.Block(Top+V(0,0,2),V(34,38,31),Cant);
    }
    // Full pickers' baskets. One wears its owner's hat.
    void Baskets(const FSpot& P)
    {
        const FStand S=Raise(Part::Prop,P,95);
        const int Stage=Whim.RandRange(0,3);
        const V Tall(-12,-40,0),Hat(-12,-40,101);
        const FQuat Tip(V::RightVector,.14);
        S.Basket(Tall,49,97,Leaf(Stage),Wood,1);
        S.Hoop(Tall,{50,56},{48.7,68},Cloth,10);
        S.Thrown(Hat,{{42.6,-1.4,Tint(Reed,.7),20},{16,15,Tint(Reed,1.06)}},11,Tip);
        S.Thrown(Hat,{{16.4,14.6,Tint(Cloth,.8)},{0,25.4,Tint(Cloth,1.12)}},11,Tip);
        S.Basket(V(4,53,0),39,71,Leaf(Stage+1),Cloth);
        S.Tray(V(62,-4,0),34,Leaf(Stage));
        S.Block(V(-12,-40,52),V(43,43,55));
        S.Block(V(4,53,38),V(34,34,41));
    }
    // Low table on a reed mat, 39 cm high so players can step straight over it.
    // Laid for tea, or with a carp half painted for the next kite.
    void Table(const FSpot& P,bool Inked=false)
    {
        const FStand S=Raise(Part::Prop,P);
        S.Weave(V(-90,-104,2),V(180,0,0),V(0,208,0),4,4,[](int I,int J){return (I+J)%2?Rush:Reed;});
        S.Box(V(0,0,35),V(34,60,4),Wood,FQuat::Identity,NoFoot);
        for(int K:{-1,1})
        {
            S.Box(V(0,K*41,14),V(25,5,18),Umber,FQuat::Identity,NoFoot|NoTop|(K>0?NoLeft:NoRight));
            S.Cushion(V(K*62,K*22,1),21,10,.2*K,Cloth);
        }
        if(Inked)
        {
            // The sheet came off a roll, and both of its ends remember that.
            S.Veneer(3,1,[&](int J,int K)
            {
                static constexpr double Ends[4][3]={{-41,46.4,.7},{-31.5,40.4,0},{31.5,40.4,0},{41,46.4,-.7}};
                return FLit{V(K?24:-28,Ends[J][0]-12,Ends[J][1]),V(0,Ends[J][2],1),Tint(Paper,Ends[J][2]==0.?1.:.86)};
            });
            S.Carp(V(-2,-12,41.4),V(0,58,0),V(-44,0,0),Cloth,Soot);
            // Three pots, each full to a wet and shining brim.
            const Glaze Ink(0x35283f,.14f);
            for(int K=0;K<3;++K)
            {
                const V Pot(K==0?14:K==1?-16:-1,K==0?41:K==1?43:51,39);
                const Glaze Clay=K==0?Cloth:K==1?Umber:Edge;
                S.Thrown(Pot,{{5.6,0,Tint(Clay,.7),5},{8,5.6,Clay},{6.6,12,Tint(Clay,1.15),8}},6);
                S.Cap(Pot+V(0,0,10.6),6.5,Ink,8);
            }
            S.Cane(V(29,-34,40.8),V(29,2,40.8),1.3,1.8,Bamboo,4);
            S.Cane(V(-16,43,47),V(-26,49,74),1.2,1.8,Bamboo,4);
        }
        else
        {
            // A round pot with its handle at the side, and three cups already poured. The pot is
            // plain at the foot and under the lid, and so is the foot of a cup below its flare.
            const V Pot(-2,16,39);
            S.Thrown(Pot,{{11.5,0,Tint(Cloth,.7),5},{19.6,9,Cloth},{17,18.4,Tint(Cloth,1.14)},{8,24.4,Cloth,5}},8,FQuat::Identity,0.,.5);
            S.Thrown(Pot,{{9.8,23.6,Tint(Cloth,.78)},{0,28.6,Tint(Cloth,.96)}},8);
            S.Turned(Pot,{{3.4,26.8},{0,33}},Edge,5);
            S.Cane(V(11,16,48.4),V(30,16,63),5,2.4,Cloth,5);
            const V Neck(-2,31,52),Grip(-2,51,58);
            S.Cane(Neck,Grip,2.5,3.3,Cloth,5);
            S.Cap(Grip,3.3,Tint(Cloth,1.14),5,FQuat::FindBetweenNormals(V::UpVector,(Grip-Neck).GetSafeNormal()));
            const Glaze Liquor(0xc98a35,.14f);
            for(int K=0;K<3;++K)
            {
                const V Cup(K==1?-14:12,K*18-44,39);
                S.Thrown(Cup,{{4.4,0,Tint(Paper,.74),4},{7.6,9,Paper}},8,FQuat::Identity,.5);
                S.Cap(Cup+V(0,0,6.6),6.3,Liquor,8);
            }
        }
        S.Block(V(0,0,18),V(34,60,21));
    }
    // An abacus 160 cm tall with the day's count left on it.
    void Tally(const FSpot& P)
    {
        const FStand S=Raise(Part::Timber,P,120);
        S.Box(V(-5,0,94),V(3.5,80,56),Soot,FQuat::Identity,NoRight|NoLeft|NoTop|NoFoot);
        S.Box(V(0,0,155),V(8,101,6),Wood);
        S.Box(V(0,0,40),V(6,80,5),Wood,FQuat::Identity,NoRight|NoLeft);
        S.Box(V(0,28,97),V(5,3.5,53),Brass,FQuat::Identity,NoTop|NoFoot);
        for(int K:{-1,1})
        {
            S.Box(V(0,K*85,76),V(6.5,6.5,83),Wood,FQuat::Identity,NoTop|NoFoot);
            S.Box(V(0,K*85,6),V(35,8,8),Umber,FQuat::Identity,NoFoot);
        }
        const FQuat Strung(V::ForwardVector,-Quarter);
        for(int Row=0;Row<4;++Row)
        {
            const double Z=59+25*Row;
            const int Slid=Whim.RandRange(0,3);
            S.Cane(V(6,-79,Z),V(6,79,Z),1.6,1.6,Brass,3);
            for(int K=0;K<3;++K)
                S.Turned(V(6,-67+21*K+(K>=Slid?37:0),Z),{{0,-10},{11,0},{0,10}},K%2?Edge:Cloth,10,Strung);
            S.Turned(V(6,Whim.RandRange(0,1)?46:64,Z),{{0,-10},{11,0},{0,10}},Brass,10,Strung);
        }
        S.Block(V(-1,0,78),V(8,90,82));
    }
    // Roadside crook, the tall marker of a camp. The braced arm carries a
    // basket on its long end and the lantern on its short one.
    void Crook(const FSpot& P)
    {
        const FStand S=Raise(Part::Timber,P,110);
        S.Box(V(0,0,7),V(25,25,11),Rubble,FQuat(V::UpVector,.3),NoFoot);
        S.Box(V(0,0,158.5),V(8,8,166.5),Wood,FQuat::Identity,NoTop|NoFoot);
        S.Beam(V(-34,0,292),V(92,0,322),5,6,Umber);
        S.Beam(V(5,0,241),V(56,0,307),4,4,Umber,NoEnds);
        S.Hang(V(82,0,314),20,27,50,Leaf(Whim.RandRange(0,3)));
        S.Lamp(V(-28,0,288),6,17);
        // A cap of reed that sweeps out to its hem.
        S.Thrown(V(0,0,323),{{37,-2,Tint(Reed,.72),14},{15,10,Reed},{0,24,Tint(Reed,1.06)}},8);
        S.Block(V(0,0,160),V(10,10,164));
    }
    // Thatch over the lane on two jambs, each able to hold it alone. Their feet
    // leave 318 cm clear and the lantern hangs 255 cm above the ground.
    void Gate(double X)
    {
        const FStand Thatch{Kit,Kit.Panel(Part::Roof),V(X,0,0),FQuat::Identity};
        for(int K:{-1,1})
        {
            // Local +Y points away from the lane on both sides.
            const FStand S{Kit,Kit.Panel(Part::Timber),V(X,K*184,0),FQuat(V::UpVector,K>0?0.:UE_DOUBLE_PI)};
            S.Box(V(0,0,194),V(13,13,202),Wood,FQuat::Identity,NoTop|NoFoot);
            S.Box(V(0,0,10),V(25,25,14),Rubble,FQuat::Identity,NoFoot);
            S.Box(V(0,0,171),V(15,15,5),Brass,FQuat::Identity,NoFoot);
            S.Culm(V(0,148,-8),V(0,148,184),7.5,6,2);
            for(double Z:{22.,168.})S.Box(V(0,80,Z),V(5,68,5),Umber,FQuat::Identity,NoRight|NoLeft|(Z<100.?NoFoot:0));
            S.Weave(V(0,13,27),V(0,132,0),V(0,0,136),3,3,[](int I,int J){return (I+J)%2?Rush:Reed;},4); // the crest fills the middle
            S.Beam(V(0,-6,276),V(0,-62,330),5,6,Umber,NoEnds);
            S.Block(V(0,0,194),V(14,14,200));
            S.Block(V(0,81,84),V(7,68,90));

            // The harvesters' crest is a boss let through the reeds. It keeps inside the
            // block of its screen and shows the same face to the road and to the camp. Its
            // frame is lit as a rolled one, and the paper swells a little inside it.
            const V Crest(0,79,93);
            const FQuat Abreast(V::RightVector,Quarter);
            S.Thrown(Crest,{{28.5,-2.8,Tint(Cloth,.78)},{34,0,Tint(Cloth,1.08)},{28.5,2.8,Tint(Cloth,.78)}},14,Abreast,1.2);
            for(int Side:{-1,1})
            {
                const V Front=Crest+V(Side*2.8,0,0);
                S.Cap(Front,28.5,Paper,14,Abreast,Side<0,.5);
                S.Sprig(Front,V(0,0,28.5),V(0,-28.5*Side,0));
            }
            if(K*Hand>0)
            {
                // A picker's headcloth, thrown over the top rail. Each pleat is a place
                // along the rail and how far it swings out at the longer hem.
                static constexpr double Pleats[4][2]={{109,0},{118.5,2.2},{128.5,.3},{138,1.8}};
                for(int Side:{-1,1})
                {
                    const double Hem=Side==K?126:143; // longer on the road side
                    S.Quilt(3,2,[&](int I,int J)
                    {
                        const double* Pleat=Pleats[Side>0?I:3-I];
                        const double Z=J==0?Hem:J==1?Hem+7:173.6;
                        return V(Side*(5.6+Pleat[1]*(173.6-Z)/47.6),Pleat[0],Z);
                    },[&](int,int J){return Oiled(J?Cloth:Paper);});
                }
                S.Sheet(V(-5.6,109,173.6),V(5.6,109,173.6),V(5.6,138,173.6),V(-5.6,138,173.6),Oiled(Cloth));
            }
            Kit.RestOn(Thatch.Id,S.Id);

            // Two coats of straw to a side. The dark one has a straight eave, and the pale one
            // over it is cut in three sweeps. Both of them roll over at the hem.
            const V Down(K*cos(.55),0,-sin(.55)),Lift(K*sin(.55),0,cos(.55));
            auto Low=[&](double Q,double N,double Y){return V(K*42,Y,386)+Down*Q+Lift*N;};
            auto High=[&](double Q,double N,double Y){return V(K*32,Y,400)+Down*Q+Lift*N;};
            static constexpr double Nose[3][2]={{44,6},{49.4,2.6},{50,-6}},Sweep[7]={28,34.5,28.6,35,29,34.2,28};
            Thatch.Veneer(1,1,[&](int J,int N){return FLit{Low(J?44:-50,6,N?264:-264),Lift,Rush};});
            Thatch.Veneer(2,1,[&](int J,int N)
            {
                return FLit{Low(Nose[J][0],Nose[J][1],N?264:-264),Lift*(2.-J)+Down*double(J),Tint(Rush,J==0?1.:J==1?.94:.72)};
            });
            Thatch.Veneer(1,1,[&](int J,int N){return FLit{Low(J?-50:50,-6,N?264:-264),-Lift,Tint(Rush,.72)};});
            // The relief judges a piece by its first corner, and takes pale reed on a roof for
            // stone tiles. This one is a little yellower, which makes the coat straw like the
            // one below it, and lies out of sight inside the ridge pole.
            TArray<FLit,TInlineAllocator<12>> Coat;
            Coat.Add(FLit{High(-38,6,0),Lift,Glaze(0xf3d566,.88f)});
            Coat.Add(FLit{High(-38,6,-248),Lift,Reed});
            for(int I=0;I<7;++I)Coat.Add(FLit{High(Sweep[I],6,82.7*(I-3)),Lift,Reed});
            Coat.Add(FLit{High(-38,6,248),Lift,Reed});
            Thatch.Fan(Coat);
            Thatch.Veneer(1,6,[&](int J,int I)
            {
                return FLit{High(Sweep[I]+5.5*J,J?-2:6,82.7*(I-3)),J?Down:Lift,Tint(Reed,J?.68:1.)};
            });
            for(int End:{-1,1})
            {
                const V Out(0,End,0);
                const double Y=264*End,Inner=248*End;
                Thatch.Patch({{Low(-50,6,Y),Out,Rush},{Low(-50,-6,Y),Out,Rush},{Low(50,-6,Y),Out,Rush},{Low(49.4,2.6,Y),Out,Rush},{Low(44,6,Y),Out,Rush}});
                Thatch.Patch({{High(-38,6,Inner),Out,Reed},{High(-38,-2,Inner),Out,Reed},{High(33.5,-2,Inner),Out,Reed},{High(28,6,Inner),Out,Reed}});
            }
            Thatch.Thrown(V(0,K*268,421),{{12,-6,Tint(Brass,.8)},{11.4,6,Brass},{0,13.5,Brass}},6,FQuat(V::ForwardVector,-K*Quarter));
        }
        Thatch.Box(V(0,0,338),V(12,228,11),Umber,FQuat::Identity,NoTop);
        // The ridge pole is bedded in straw from below, so only its back is drawn.
        Thatch.Veneer(4,1,[&](int J,int N)
        {
            const double A=UE_DOUBLE_PI*(-.07+.285*J);
            const V Out(cos(A),0,sin(A));
            return FLit{V(0,N?268:-268,421)+Out*10.,Out,Tint(Cloth,.86+.2*Out.Z)};
        });
        Thatch.Lamp(V(0,0,327),10,24);
        static constexpr double Hooks[4][4]={{-108,12,22,44},{-64,27,19,36},{63,16,26,50},{111,9,19,38}};
        const int Stage=Whim.RandRange(0,3);
        for(int K=0;K<4;++K)
            Thatch.Hang(V(0,Hooks[K][0]*Hand,327),Hooks[K][1],Hooks[K][2],Hooks[K][3],Leaf(Stage+K));
        Thatch.Block(V(0,0,371),V(46,256,43));
    }
    // A balance for the day's picking. The full pan outweighs the stones, so the
    // beam dips towards it. Break the post and everything it carries comes down.
    void Steelyard(const FSpot& P)
    {
        const FStand S=Raise(Part::Timber,P,180);
        const V Pin(0,0,304);
        S.Box(V(0,0,8),V(52,52,12),Rubble,FQuat::Identity,NoFoot);
        S.Box(V(0,0,30),V(37,37,10),Umber,FQuat(V::UpVector,Quarter*.5),NoFoot);
        for(int K:{-1,1})
        {
            S.Box(V(0,K*13,182),V(11,4.5,146),Wood,FQuat::Identity,NoTop|NoFoot);
            S.Beam(V(K*44,0,20),V(K*9,0,158),4.5,5,Umber,NoTail);
        }
        // The pin is turned, with a round nose at both ends.
        S.Thrown(Pin,{{0,-27,Tint(Brass,1.15)},{8,-24,Brass},{8,24,Brass},{0,27,Tint(Brass,1.15)}},6,FQuat(V::ForwardVector,-Quarter));
        S.Thrown(V(0,0,326),{{36,-2,Tint(Cloth,.72),14},{15,12,Cloth},{0,28,Tint(Cloth,1.1)}},8);
        S.Block(V(0,0,182),V(14,19,146));
        S.Block(V(0,0,18),V(50,50,22));

        const FStand Arm=Upon(S,Part::Prop,120);
        const double Dip=.19;
        const V D(cos(Dip),0,-sin(Dip)),Near=Pin+D*196,Far=Pin-D*178,Pan(Near.X,0,0);
        Arm.Beam(Pin-D*188,Pin+D*206,6.5,11,Umber);
        for(double U:{-178.,-64.,196.})Arm.Beam(Pin+D*(U-6),Pin+D*(U+6),8,12.5,Brass);
        Arm.Thread(Far,Far-V(0,0,86),2.4,Soot);
        for(int K=0;K<3;++K)
        {
            // Cast weights, round at the waist and polished on top by handling.
            const double A=Tau*K/3.,R=20+8*K,Top=-24-22*K;
            const Glaze Metal=K==1?Brass:Copper;
            Arm.Thread(Near,Pan+V(cos(A)*60.5,sin(A)*60.5,88),1.8,Soot);
            Arm.Thrown(Far,{{R*.93,Top-20,Tint(Metal,.62)},{R,Top-10,Metal},{R*.93,Top,Tint(Metal,1.2)}},10);
            Arm.Cap(Far+V(0,0,Top),R*.93,Tint(Metal,1.1),10);
        }
        Arm.Cap(Far-V(0,0,88),33.5,Tint(Copper,.6),10,FQuat::Identity,true,.6);
        // The pan hangs at the hip, where its rim is looked down on, so that is the roundest
        // part. The hem leans in over the leaf, and the cords are tied inside it. Its bottom is a
        // hand above the ground, where nobody can see that it has none.
        Arm.Wicker(Pan,{{38,24},{56,52},{64,86}},16,Reed,Rush);
        Arm.Hoop(Pan,{69,81},{61,91},Wood,20);
        Arm.Heap(Pan+V(0,0,85),63,34,Leaf(Whim.RandRange(0,1)),12);
        Arm.Block(Pan+V(0,0,70),V(50,50,47));
        Arm.Block(Far-V(0,0,56),V(28,28,33));
        Arm.Block(Pin+D*9,V(197,8,12),FQuat(V::RightVector,Dip));
    }
    // A copper kettle on a chain from a lashed tripod. The hearth stays when the
    // tripod goes. It is 22 cm high, low enough to run across.
    void Kettle(const FSpot& P)
    {
        const FStand Fire=Raise(Part::Masonry,P,200);
        for(int K=0;K<8;++K)
        {
            // Field stones, no two of them quite alike. They are worn round on top, lie end to
            // end round the hearth and are blackest on the side of the fire. 18 triangles.
            const double A=Tau*K/8.,Odd=Speck(K+5);
            const FQuat Lie(V::UpVector,A+.2*(Odd-.5));
            const V Seat(cos(A)*58,sin(A)*58,0),Size(14.6+2*Odd,19.8+2*Speck(K+19),19+2.6*Odd);
            const Glaze Rock=K%3?Rubble:Soot;
            Fire.Loft(2,6,ShutTip,[&](int J,int N)
            {
                if(J==2)return FKnot{Seat+Lie.RotateVector(V(1.5-3*Odd,0,Size.Z)),Tint(Rock,1.14)};
                const double U=cos(Tau*N/6.),W=sin(Tau*N/6.);
                const double Far=(J?.8:1.)*(.94+.1*Speck(K*7+N+60))/FMath::Max(FMath::Abs(U),FMath::Abs(W));
                return FKnot{Seat+Lie.RotateVector(V(U*Size.X*Far,W*Size.Y*Far,J?13+2.6*Speck(K*5+N+9):-3)),
                             Tint(Rock,(J?1.:.62)*(1.+.16*U))};
            });
        }
        Fire.Thrown(V::ZeroVector,{{50,7,Flame},{0,12,Candle}},10);
        for(int K=0;K<4;++K)
        {
            // Every tongue swells over its foot, and leans round the fire as it thins out.
            const double A=Quarter*K+.4,Tall=K%2?38.:55.;
            const V Seat(cos(A)*19,sin(A)*19,8);
            Fire.Loft(2,5,ShutTip,[&](int J,int N)
            {
                if(J==2)return FKnot{Seat+V(-sin(A)*8,cos(A)*8,Tall),Flame};
                const double B=Tau*N/5.,R=J?13.5:10.5;
                return FKnot{Seat+V(cos(B)*R,sin(B)*R,J?Tall*.3:0.),K%2 && J?Flame:Candle};
            });
        }
        Fire.Block(V(0,0,9),V(62,62,13));

        const FStand S=Raise(Part::Timber,P,170);
        const V Knot(0,0,322);
        for(int K=0;K<3;++K)
        {
            const double A=Tau*(K+.5)/3.;
            const V Toe(cos(A)*140,sin(A)*140,-7),Leg=Knot-Toe; // clears the kettle by 4 cm
            S.Cane(Toe,Toe+Leg*1.19,9,6.5,Wood);
            S.Block(Toe+Leg*.5,V(8,8,Leg.Size()*.5),FQuat::FindBetweenNormals(V::UpVector,Leg.GetSafeNormal()));
        }
        S.Hoop(Knot,{15.6,-15},{19.5,15},Cloth,8);
        S.Cane(V(0,0,316),V(0,0,224),2.4,2.4,Soot,4);
        // One iron bail from side to side, and a spout with a swan's neck.
        S.Cord({V(0,-57,142),V(0,-54,174),V(0,-36,208),V(0,0,226),V(0,36,208),V(0,54,174),V(0,57,142)},V(1,0,0),3.4,3.4,4,Soot);
        S.Cord({V(58,0,100),V(82,0,111),V(101,0,133),V(112,0,165)},V(0,1,0),14,6.6,7,Copper);
        // Beaten copper, black from the fire below and bright at the shoulder. The belly is one
        // curve from the foot to the neck, and keeps to the space between the legs. It is roundest
        // at the waist, where a band goes round it, and plain in the soot and under the lid. Only
        // the fire can see that it has no bottom.
        S.Thrown(V::ZeroVector,{{36,70,Tint(Copper,.34),12},{56,78,Tint(Copper,.5),14},{69,95,Tint(Copper,.78)},{72.5,113,Copper,22},
                                {67,133,Tint(Copper,1.12)},{51,149,Tint(Copper,1.16),16},{30,158,Copper,14}},18);
        S.Hoop(V::ZeroVector,{74,107},{72,118},Cloth,22);
        S.Thrown(V::ZeroVector,{{31.5,157,Tint(Copper,.8)},{0,171.5,Tint(Copper,1.2)}},14);
        S.Thrown(V::ZeroVector,{{5.4,168.2,Tint(Brass,.8)},{8.6,176,Brass},{0,184,Tint(Brass,1.1)}},6,FQuat::Identity,0.,.5);
        S.Block(V(0,0,118),V(60,60,50));
    }
    // Baskets airing on a wheel that turns around a braced mast. The wheel hangs
    // from the masthead on six ties and has its own panel.
    void Carousel(const FSpot& P)
    {
        const FStand S=Raise(Part::Timber,P,180);
        const int Stage=Whim.RandRange(0,3);
        for(int K=0;K<4;++K)
        {
            const double A=Quarter*K,B=A+Quarter*.5;
            S.Basket(V(cos(B)*70,sin(B)*70,0),K%2?38:42,K%2?72:86,Leaf(Stage+K),K%2?Cloth:Wood);
            S.Beam(V(cos(A)*78,sin(A)*78,-6),V(cos(A)*9,sin(A)*9,176),4.5,4.5,Umber,NoEnds);
        }
        S.Cane(V(0,0,-8),V(0,0,212),14,12,Wood,8);
        S.Culm(V(0,0,212),V(0,0,428),12,9,3,8);
        S.Hoop(V::ZeroVector,{18,166},{13.4,186},Brass,8);
        S.Turned(V::ZeroVector,{{11,426},{15,438},{0,456}},Brass,8);
        S.Block(V(0,0,45),V(86,86,48));
        S.Block(V(0,0,258),V(13,13,165));

        const FStand Wheel=Upon(S,Part::Prop,110);
        const FQuat Sway(V(.6,.8,0),.07);
        auto Rim=[&](int K)
        {
            const double A=Tau*K/6.;
            return V(0,0,356)+Sway.RotateVector(V(cos(A)*148,sin(A)*148,0));
        };
        for(int K=0;K<6;++K)
        {
            // Each spoke is a little deeper than the last, so that no two faces lie flush where
            // they cross. The rim laps over at its corners and covers the ends of them all.
            if(K<3)Wheel.Beam(Rim(K),Rim(K+3),5,6+.3*K,Umber,NoEnds);
            const V Lap=(Rim(K+1)-Rim(K)).GetSafeNormal()*2.4;
            Wheel.Beam(Rim(K)-Lap,Rim(K+1)+Lap,4,K%2?5.3:5.,Wood,NoEnds);
            Wheel.Thread(V(0,0,426),Rim(K),1.6,Soot);
            const V Hook=Rim(K)-V(0,0,4);
            if(K==2)Wheel.Lamp(Hook,14,20);
            else Wheel.Hang(Hook,10+7*(K*5%3),22+3*(K*7%4),38+5*(K%3),Leaf(Stage+K));
        }
        Wheel.Hoop(V(0,0,356),{15.5,-9},{18.5,9},Brass,8,Sway);
        Wheel.Thrown(V::ZeroVector,{{64,380,Tint(Reed,.72),16},{30,401,Reed},{0,427,Tint(Reed,1.08)}},8);
        Wheel.Block(V(0,0,356),V(112,112,9),Sway);
    }
    // A loaded handcart parked on its own prop. The load balances just ahead of
    // the axle, between wheels and prop, so it cannot tip either way.
    void Cart(const FSpot& P)
    {
        const FStand S=Raise(Part::Timber,P,180);
        const int Stage=Whim.RandRange(0,3);
        S.Box(V(0,0,92),V(116,60,6),Umber,FQuat::Identity,NoFoot);
        S.Box(V(-16,0,78),V(7,78,8),Soot,FQuat::Identity,NoRight|NoLeft|NoTop);
        for(int K:{-1,1})
        {
            S.Box(V(0,K*62,107),V(120,4,13),Wood,FQuat::Identity,NoFoot);
            S.Beam(V(96,K*46,90),V(236,K*32,84),5,5,Wood,NoTail);
            const V Hub(-16,K*80,77),Out(0,K,0);
            const FQuat Axle(V::ForwardVector,-K*Quarter);
            // The inner side lies just inside the tread, where fewer corners will do.
            S.Cap(Hub-Out*5.5,77.3,Umber,16,Axle,true);
            // The tread and the face of the rim. Light rolls from the one over to the other, and
            // the wood is palest along the edge between them, where it is worn. The boards are
            // dished and slip in behind the rim, and two bars cross them that are lit as if they
            // were round.
            S.Thrown(Hub,{{78,-6,Tint(Wood,.8)},{78,7,Tint(Wood,1.3)},{60,7,Wood,20}},24,Axle,.6);
            S.Thrown(Hub,{{63.6,6.5,Tint(Cloth,.78)},{0,4.4,Cloth}},12,Axle);
            S.Thrown(Hub,{{15,4,Tint(Brass,.8),12},{11.4,13.6,Brass},{0,18,Tint(Brass,1.12)}},8,Axle);
            for(const V& Way:{V(1,0,0),V(0,0,1)})
            {
                const V Side=Way^Out;
                S.Veneer(1,1,[&](int J,int N)
                {
                    return FLit{Hub+Out*8.4+Way*(J?61.:-61.)+Side*(N?5.:-5.),Out+Side*(N?.9:-.9),Edge};
                });
            }
            S.Block(V(-16,K*80,66),V(64,8,68));
        }
        S.Beam(V(230,-44,85),V(230,44,85),5,5,Umber);
        S.Beam(V(206,-37,85),V(206,37,85),4,4,Wood,NoEnds);
        S.Beam(V(206,0,84),V(212,0,-6),4.5,4.5,Umber,NoEnds);
        S.Basket(V(-70,-4,98),46,84,Leaf(Stage),Wood);
        S.Basket(V(20,6,98),42,70,Leaf(Stage+1),Cloth);
        S.Box(V(88,-2,120),V(22,46,22),Edge,FQuat::Identity,NoTop|NoFoot);
        S.Lid(V(88,-2,144),V(25,49,3.5),2.2,Wood);
        // A rolled mat, dark at the heart of the roll.
        S.Thrown(V(88,-50,161),{{0,0,Tint(Rush,.55)},{13.5,0,Reed},{13.5,100,Reed},{0,100,Tint(Rush,.55)}},8,FQuat(V::ForwardVector,-Quarter));
        S.Culm(V(-112,52,88),V(-118,54,318),4,3,2,5);
        const V Blow=Breeze(S);
        for(int K=0;K<2;++K)
        {
            const V Top(-118,54,315-44*K),Tip=Top+Blow*(88-20*K);
            S.Pennant(Top-V(0,0,32),Top,Tip-V(0,0,26),Tip-V(0,0,16),Oiled(K?Edge:Cloth));
        }
        S.Block(V(-4,0,138),V(114,58,50));
        S.Block(V(172,0,87),V(62,38,8));
    }

    // Koi Gardens fishing.

    // Oiled paper on a bamboo pole in a stone foot. It leans 41 cm at most, which
    // keeps the crown over the 46 cm foot. A grand one has a separate canopy.
    void Parasol(const FSpot& P,double R,bool Grand=false)
    {
        const FStand S=Raise(Part::Timber,P,120);
        const double Tall=258+.54*R;
        const FQuat Lean(V::RightVector,.11);
        auto Up=[&](double Rise){return Lean.RotateVector(V(0,0,Rise));};
        S.Culm(Up(-12),Up(Tall+6),8,6,3);
        // Cord is wound tight round the pole, once at the hip and once overhead. It has the
        // corners of the pole under it.
        S.Hoop(Up(Tall*.3),{8.9,-3.4},{7.7,3.4},Umber,6,Lean);
        S.Hoop(Up(Tall*.6),{7.2,-3.4},{8.5,3.4},Umber,6,Lean);
        // A field stone, worn round by feet.
        S.Thrown(V::ZeroVector,{{46,-4,Tint(Rubble,.7),20},{37,14.5,Tint(Rubble,1.06)},{0,19.5,Rubble}},11);
        S.Block(Up(Tall*.5-17),V(9,9,Tall*.5-11),Lean);
        if(Grand)S.Block(V(0,0,6),V(36,36,11));

        const FStand Top=Grand?Upon(S,Part::Roof,95):S;
        const V Crown=Up(Tall);
        const int Style=Whim.RandRange(0,3);
        auto Dyed=[&](int K,int Ring)
        {
            if(Style==0)return K%2==0;                // petals
            if(Style==1)return Ring==1;               // broad border
            if(Style==2)return ((K+Ring*2)/2)%2==0;   // stepped checks
            return (K<5)!=(Ring==0);                  // half moon
        };
        // Paper drawn tight over twelve ribs, in shares of R out from the pole and down from the
        // crown. A gore turns a little less than the ribs beside it do, so a fold shows along
        // every one of them. Fighters shelter under it and look up, so the ribs show there too.
        auto On=[&](double A,double Far,double Drop)
        {
            return Crown+Lean.RotateVector(V(cos(A)*Far,sin(A)*Far,-Drop)*R);
        };
        auto Lit=[&](double A,double Steep){return Lean.RotateVector(V(cos(A),sin(A),Steep));};
        static constexpr double Gore[2][3]={{.54,.15,2.4},{1,.42,1.55}};
        static constexpr double Bend[3][2]={{.1,.028},{.54,.15},{.985,.411}};
        for(int K=0;K<12;++K)
        {
            const double A=Tau*K/12.,B=A+Tau/12.,Fold=.09;
            const Glaze Inner=Oiled(Dyed(K,0)?Cloth:Paper),Outer=Oiled(Dyed(K,1)?Cloth:Paper),Hem=Oiled(K%2?Edge:Cloth);
            auto Mark=[&](bool Next,int Ring,const Glaze& Dye,double Gain)
            {
                const double* At=Gore[Ring];
                return FLit{On(Next?B:A,At[0],At[1]),Lit(Next?B-Fold:A+Fold,At[2]),Tint(Dye,Gain)};
            };
            Top.Patch({Mark(false,0,Inner,.94),Mark(true,0,Inner,.94),{Crown,Lean.GetAxisZ(),Inner}});
            Top.Patch({Mark(false,1,Outer,.9),Mark(true,1,Outer,.9),Mark(true,0,Outer,1.),Mark(false,0,Outer,1.)});
            Top.Patch({{On(A,1.005,.42+9/R),Lit(A+Fold,.05),Tint(Hem,.84)},{On(B,1.005,.42+9/R),Lit(B-Fold,.05),Tint(Hem,.84)},
                       {On(B,1,.42),Lit(B-Fold,.4),Hem},{On(A,1,.42),Lit(A+Fold,.4),Hem}});
            const V Side(-sin(A),cos(A),0);
            Top.Veneer(2,1,[&](int J,int N)
            {
                return FLit{On(A,Bend[J][0],Bend[J][1]+1.8/R)+Lean.RotateVector(Side)*(N?1.7:-1.7),
                            Lean.RotateVector(Side*(N?.9:-.9))-Lit(A,2.2),Umber};
            });
        }
        for(int K=0;K<6;++K)Top.Thread(Up(Tall-.7*R),On(Tau*(K+.5)/6.,.6,.2),2.2,Umber);
        for(int K=0;K<(Grand?2:1);++K)Top.Lamp(On(Tau/12.+Quarter*2*K,.58,.217),9,15);
        Top.Turned(Crown,{{9,-4},{6,12},{0,28}},Brass,6,Lean);
        Top.Block(Up(Tall-.24*R),V(.72*R,.72*R,12),Lean);
    }
    // Live carp in a coopered tub. The bamboo spout rocks on a pin between two
    // posts and has just tipped its water in. The tub is two metres across and stands below
    // the hip, so nothing in a camp shows its corners sooner. Each camp gives it as many
    // staves as it can pay for, at 5 triangles apiece, and as many corners to its rim, at 3.
    // Staves must be even.
    void Tub(const FSpot& P,int Round=18,int Lip=22)
    {
        const FStand S=Raise(Part::Timber,P,130);
        S.Staves(V::ZeroVector,{{92,-4},{101,58}},Round,Umber,Wood);
        S.Hoop(V::ZeroVector,{96.6,14},{96.5,23},Brass,Round);
        // Hands and elbows have rounded the rim over from its side to the water.
        S.Thrown(V::ZeroVector,{{105,52,Tint(Wood,.8)},{106.5,63.4,Wood,Lip},{93,64,Tint(Wood,1.3),Lip}},Round,FQuat::Identity,.7);
        S.Cap(V(0,0,55),99,Pond,12); // its corners lie under the rim
        const double Phase=Whim.FRandRange(0.f,6.2f);
        for(int K=0;K<3;++K)
        {
            const double A=Phase+Tau*K/3.;
            const V Out(cos(A),sin(A),0),Fore(-sin(A),cos(A),0);
            S.Swim(Out*50+V(0,0,56.5),Fore*64,Out*-26,K==0?Vermilion:K==1?Paper:Brass,K==1?Vermilion:Soot);
        }
        for(int K:{-1,1})S.Box(V(118,K*14,46),V(4.5,4.5,52),Umber,FQuat::Identity,NoFoot);
        S.Cane(V(118,-19,95),V(118,19,95),3,3,Soot,4);
        S.Culm(V(162,0,113),V(72,0,76),9,9,2,8);
        S.Cane(V(73,0,75),V(67,0,55),3.2,4.5,Glaze(0xaef1e6,.1f,.05f,.5f),3);
        S.Block(V(0,0,30),V(84,84,34));
        S.Block(V(118,0,46),V(9,20,50));
    }
    // Lidded fish baskets. A tail sticks out of the last one.
    void Creels(const FSpot& P)
    {
        const FStand S=Raise(Part::Prop,P,95);
        auto Creel=[&](V Base,double R,double H,Glaze Band)
        {
            const int Sides=R>33.?10:8;
            S.Wicker(Base,{{R*.86,-3},{R,H*.5},{R*.9,H}},Sides,Reed,Rush);
            // The lid is looked down on. It laps over the basket and is rounder than that, with a
            // rolled edge and a full shoulder. The small creel stands on the shoulder of the big one.
            S.Thrown(Base,{{R*.99,H-2,Tint(Band,.72),Sides+6},{R*.8,H+8.4,Band},{0,H+13,Tint(Band,1.2)}},Sides+1,FQuat::Identity,.5);
        };
        Creel(V(-8,-36,0),42,70,Wood);
        Creel(V(-5,-34,82),31,44,Cloth);
        Creel(V(6,44,0),35,54,Cloth);
        // The tail is forked, and paler towards its tips.
        S.Veneer(2,2,[&](int J,int K)
        {
            static constexpr double Tail[3][4]={{33,4,45,1.5},{47,5.5,54,2},{62,16,63,-3}};
            const double* At=Tail[J];
            const double W=K-1.;
            return FLit{V(At[0]-(J==2 && K==1?7.:0.),44+At[1]*W,At[2]+(K==1?At[3]:0.)),V(-.55,.4*W,1),Tint(Vermilion,J==0?.8:J==1?1.:1.35)};
        });
        S.Block(V(-7,-35,68),V(35,35,71));
        S.Block(V(6,44,32),V(31,31,35));
    }
    // A patched sail laced to a yard between two braced poles, with the oars
    // leaning on it.
    void Sail(const FSpot& P)
    {
        const FStand S=Raise(Part::Timber,P,105);
        for(int K:{-1,1})
        {
            S.Culm(V(0,K*106,-8),V(0,K*106,212),7.5,6,2);
            S.Beam(V(-58,K*106,-5),V(-3,K*106,132),4,4,Wood,NoEnds);
        }
        // A round spar, turned down towards both of its ends.
        S.Turned(V(0,-130,198),{{0,-1},{4.6,0},{7.2,130},{4.6,260},{0,261}},Wood,6,FQuat(V::ForwardVector,-Quarter));
        auto Luff=[](int I,int J)
        {
            const double T=I/5.,W=J/4.,Full=sin(T*UE_DOUBLE_PI);
            return V(7+17*Full*sin(W*2.7),196*T-98,190-158*W-7*Full*W);
        };
        const int Patch=Whim.RandRange(0,4);
        // The canvas bellies as one piece. Luff counts from the yard down, a quilt from its foot.
        S.Quilt(5,4,[&](int I,int J){return Luff(I,4-J);},[&](int I,int J)
        {
            return Oiled(J==2?Cloth:J==1 && I==Patch?Edge:Paper);
        });
        auto Oar=[&](V Low,V High,Glaze Blade)
        {
            // The blade is broadest above its tip, and thickens where it runs into the loom.
            const V Run=(High-Low).GetSafeNormal(),Side=(V::UpVector^Run).GetSafeNormal(),Out=Run^Side;
            S.Loft(2,4,0,[&](int J,int K)
            {
                static constexpr double Shape[3][3]={{0,7,.9},{.17,9.4,1.6},{.3,3,2.8}};
                const double* At=Shape[J];
                return FKnot{FMath::Lerp(Low,High,At[0])+Side*(cos(Quarter*K)*At[1])+Out*(sin(Quarter*K)*At[2]),Tint(Blade,J?1.:.74)};
            });
            S.Cane(FMath::Lerp(Low,High,.25),High,3.2,2.6,Wood,5);
        };
        Oar(V(57,-77,-2),V(3,-44,220),Cloth);
        Oar(V(52,66,-2),V(6,85,210),Edge);
        S.Block(V(8,0,97),V(11,104,100));
    }
    // Seasoned planks on two sleepers, beside the tar for the seams. The pot has as many
    // staves as its camp can pay for, at 7 triangles apiece.
    void Planks(const FSpot& P,int Round=10)
    {
        const FStand S=Raise(Part::Timber,P,140);
        for(int K:{-1,1})S.Box(V(0,K*86,6),V(40,8,10),Umber,FQuat::Identity,NoFoot|NoTop);
        // Rush is as rough as thatch, and the relief gave boards of that colour straws. A little
        // smoother, they take a grain.
        const Glaze Sawn(Rush.Color,.8f);
        // Sides that face each other across a narrow gap, with a plank over it, are left out.
        static constexpr int Shut[6]={NoNose,NoEnds,NoTail,NoNose,NoTail,0};
        for(int K=0;K<6;++K)
        {
            const int Tier=K<3?0:K<5?1:2;
            const double X=K<3?(K-1)*27.:K<5?K*30.-105.:4.;
            S.Box(V(X,0,21.5+11*Tier),V(12.5,K>2?118:130,5.3),K==5?Cloth:K%2?Bamboo:Sawn,
                  FQuat(V::UpVector,.012*(K%3-1)),NoFoot|Shut[K]);
        }
        const V Pot(74,72,0);
        S.Staves(Pot,{{24,-3},{30,34},{26,68}},Round,Umber,Wood);
        S.Hoop(Pot,{31,28},{30.4,38},Brass,Round);
        S.Cap(Pot+V(0,0,64),26.4,Glaze(0x35283f,.14f),Round); // still wet
        S.Beam(Pot+V(4,0,58),Pot+V(-16,12,106),2.4,2.4,Bamboo,NoTail);
        S.Block(V(0,0,22),V(40,131,26));
        S.Block(Pot+V(0,0,33),V(25,25,37));
    }
    // Two dye jars with a run glaze over raw clay. One still has its paddle in.
    void Jars(const FSpot& P)
    {
        const FStand S=Raise(Part::Prop,P,105);
        const Glaze Clay(0x9a5a44,.86f);
        auto Jar=[&](V Base,double R,double H,int Sides,uint32 Glazed,uint32 Dye)
        {
            const Glaze Coat(Glazed,.24f);
            S.Thrown(Base,{{R*.6,-3,Tint(Clay,.66)},{R*.88,H*.2,Clay},{R*.955,H*.46,Tint(Clay,1.12)}},Sides);
            // The glaze ran before it set. It is pooled and dark where each run stopped, just
            // proud of the clay, and thin and pale at the lip. The shoulder is full, so that the
            // shine slides over it without a break.
            S.Loft(4,Sides,0,[&](int J,int K)
            {
                static constexpr double Wall[5][3]={{0,0,.7},{1,.55,1.1},{.885,.725,1.04},{.57,.86,.9},{.72,1,1.25}};
                const double A=Tau*K/Sides,Run=.27+.15*Speck(K*3+int(R));
                const double Far=J?R*Wall[J][0]:R*(.88+.29*(Run-.2))+.6;
                return FKnot{Base+V(cos(A)*Far,sin(A)*Far,H*(J?Wall[J][1]:Run)),Tint(Coat,Wall[J][2])};
            });
            S.Cap(Base+V(0,0,H*.93),R*.64,Glaze(Dye,.16f),Sides);
        };
        Jar(V(-14,-44,0),44,98,14,Dyes.Main,Dyes.Trim);
        Jar(V(6,50,0),36,74,12,Dyes.Trim,Dyes.Main);
        S.Beam(V(-20,-36,70),V(-52,-70,142),3,3,Bamboo,NoTail);
        S.Block(V(-14,-44,47),V(38,38,51));
        S.Block(V(6,50,35),V(31,31,39));
    }
    // A skiff turned over for tarring. The hull stays up while either trestle
    // stands, and one plank is off on the lane side.
    void Skiff(const FSpot& P)
    {
        auto Trestle=[&](double X)
        {
            const FStand Prop=Raise(Part::Timber,P,110);
            Prop.Box(V(X,0,57),V(9,88,8),Umber,FQuat::Identity,NoFoot);
            for(int I:{-1,1})
                for(int J:{-1,1})Prop.Beam(V(X+J*3,I*66,54),V(X+J*31,I*78,-6),5,5,Wood,NoEnds);
            Prop.Block(V(X,0,30),V(20,84,35));
            return Prop.Id;
        };
        const int Rear=Trestle(-104),Front=Trestle(104);
        const FStand S=Raise(Part::Timber,P,190);
        Kit.RestOn(S.Id,Rear);
        Kit.RestOn(S.Id,Front);

        // T runs stern to bow, Girth from the rail at the bottom to the keel on top.
        auto Skin=[](double T,double Girth,int Side)
        {
            const double Swell=76*pow(FMath::Max(0.,1-T*T),.62);
            const double Low=66-34*T*T*FMath::Abs(T),High=126-24*T*T*T*T;
            return V(T*208,Side*Swell*pow(FMath::Max(0.,cos(Girth*Quarter)),.8),
                     FMath::Lerp(Low,High,pow(sin(Girth*Quarter),.9)));
        };
        static constexpr double Lap[]={0,.13,.42,.72,1};
        // Where the skin is bent, from stern to bow. The bays close up at both ends, where the
        // hull turns in and a wide one would show as a corner.
        constexpr int Bays=10;
        static constexpr double Ribs[Bays+1]={-1,-.9,-.75,-.5,-.25,0,.25,.5,.75,.9,1};
        const int Open=Hand>0?-1:1;
        // The strakes are lapped. The lower edge of each one stands a finger outside the edge
        // that it covers, and the light runs along them but breaks at every lap.
        auto Edged=[&](double T,int J,int Side,bool Upper)
        {
            return Upper?Skin(T,Lap[J+1],Side):Skin(T,Lap[J],Side)+V(0,Side*.9,.436)*(J?1.3:0.);
        };
        for(int Side:{-1,1})
        {
            for(int J=0;J<4;++J)
            {
                auto Run=[&](int From,int Count)
                {
                    // Frames are walked from bow to stern on one side, so both sides face out.
                    S.Quilt(Count,1,[&](int I,int Up){return Edged(Ribs[From+(Side>0?Count-I:I)],J,Side,Up>0);},[&](int I,int)
                    {
                        const int Bay=From+(Side>0?Count-1-I:I);
                        const bool Mended=Side==Open && J==2 && (Bay==3 || Bay==4);
                        return Mended?Bamboo:J==0?Cloth:J==3?Umber:Paper;
                    });
                };
                if(Side!=Open || J!=2)Run(0,Bays);
                else
                {
                    // One plank is off, in the seventh bay.
                    Run(0,6);
                    Run(7,3);
                }
            }
            // A rail closes the edge of the skin, which is a single sheet.
            S.Veneer(Bays,2,[&](int I,int K)
            {
                const V Rail=Skin(Ribs[I],0,Side),Out(0,Side,0);
                if(K==0)return FLit{Rail+Out*1.7+V(0,0,6),Out+V(0,0,.35),Wood};
                if(K==1)return FLit{Rail+Out*3.3-V(0,0,1.6),Out-V(0,0,.8),Tint(Wood,1.25)};
                return FLit{Rail-Out*4.6-V(0,0,1.2),V(0,0,-1),Tint(Wood,.7)};
            });
        }
        const V Inset(0,Open*5,3),Ridge(0,0,3);
        for(double T:{.3,.45})S.Beam(Skin(T,.4,Open)-Inset,Skin(T,.74,Open)-Inset,4,4,Umber,NoEnds);
        // The keel is steamed to the line of the hull. It stands as proud of it where the ends
        // turn down as it does amidships.
        auto Crown=[&](double T){return Skin(T,1,1)+Ridge;};
        S.Bent({Crown(-1),Crown(-.75),Crown(-.4),Crown(.4),Crown(.75),Crown(1)},V(0,1,0),4.5,5,Wood,NoFoot);
        for(int K:{-1,1})
        {
            S.Beam(V(K*209,0,28),V(K*209,0,108),4.5,6,Wood);
            S.Block(V(K*162,0,78),V(40,30,28));
        }
        S.Block(V(0,0,94),V(122,60,33));

        // A spot on the pale strake as it is drawn, flat between frames. Frames count
        // from the stern, and Up climbs from its lower lap to its upper one.
        auto Strake=[&](int Side,double Frame,double Up)
        {
            const int I=FMath::Min(int(Frame),7);
            const double T=I*.25-1,Along=Frame-I;
            return FMath::Lerp(FMath::Lerp(Edged(T,1,Side,false),Edged(T+.25,1,Side,false),Along),
                               FMath::Lerp(Edged(T,1,Side,true),Edged(T+.25,1,Side,true),Along),Up);
        };
        // Carved eyes on both bows, bedded in the planks.
        for(int Side:{-1,1})
        {
            const V Rise=Strake(Side,6.5,1)-Strake(Side,6.5,0),Run=Strake(Side,7,.5)-Strake(Side,6,.5);
            const V Look=((Rise^Run)*double(Side)).GetSafeNormal(),Socket=Strake(Side,6.5,.5);
            S.Turned(Socket,{{11,-2.5},{7.6,1.8}},Cloth,10,FQuat::FindBetweenNormals(V::UpVector,Look));
            S.Eye(Socket+Look*1.8,Look,7.6);
        }
        // The owner's koi, brushed on the lane side and swimming for the bow. Corners are
        // frames and heights on the strake, then the coat. No stroke crosses a frame, so
        // every one lies flush.
        static constexpr double Koi[14][9]=
        {
            {3,.435,3,.5,2.6,.93,2.8,.46,1},{3,.37,3,.435,2.8,.46,2.66,.04,1},            // tail
            {3.46,.64,4,.8,3.84,.97,3.54,.87,0},                                          // fins
            {4.02,.045,4.17,.05,4.3,.32,4.14,.3,0},{3.42,.05,3.54,.06,3.7,.28,3.55,.29,0},
            {3,.37,3.4,.25,3.4,.66,3,.5,1},{3.4,.25,4,.19,4,.82,3.4,.66,1},               // body
            {4,.19,4.3,.25,4.3,.76,4,.82,1},{4.3,.25,4.46,.34,4.46,.66,4.3,.76,1},
            {4.46,.34,4.54,.44,4.54,.55,4.46,.66,1},
            {3.54,.5,3.8,.42,3.97,.6,3.76,.72,2},{3.14,.36,3.28,.34,3.34,.55,3.18,.53,2}, // patches
            {4.16,.32,4.19,.31,4.22,.7,4.19,.71,2},{4.345,.55,4.38,.5,4.415,.55,4.38,.6,3} // gill, eye
        };
        const Glaze* const Coats[]={&Edge,&Cloth,&Paper,&Soot};
        const V Proud(0,Open*.9,.436);
        // Paint takes the light of the hull under it, which runs on from frame to frame.
        auto Hull=[&](double Frame)
        {
            auto Station=[&](int F)
            {
                const V Along=Strake(Open,FMath::Min(F+1,8),.5)-Strake(Open,FMath::Max(F-1,0),.5);
                return ((Strake(Open,F,1)-Strake(Open,F,0))^Along).GetSafeNormal()*double(Open);
            };
            const int I=FMath::Min(int(Frame),7);
            return FMath::Lerp(Station(I),Station(I+1),Frame-I);
        };
        for(const auto& Q:Koi)
        {
            const int Coat=int(Q[8]);
            auto Dab=[&](int K)
            {
                return FLit{Strake(Open,Q[2*K],Q[2*K+1])+Proud*(.8+.3*Coat),Hull(Q[2*K]),*Coats[Coat]};
            };
            S.Patch({Dab(0),Dab(1),Dab(2),Dab(3)});
        }
        // The caulker's mat lies below the missing plank with its lane edge folded back.
        // Two feet of the front trestle pin it down, so it goes when they do. On it are
        // the new plank, marked for the saw, a mallet, an iron and a coil of oakum.
        const FStand Mat{Kit,Front,S.On(V(100,Open*96,0)),S.Face*FQuat(V::UpVector,Open*.05)};
        Mat.Box(V(0,0,.4),V(45.6,28.6,1.2),Rush,FQuat::Identity,NoFoot);
        Mat.Weave(V(-46,-29,2),V(92,0,0),V(0,58,0),4,3,[](int I,int J){return (I+J)%2?Rush:Reed;});
        Mat.Veneer(1,3,[&](int J,int K)
        {
            static constexpr double Roll[4][2]={{-5.5,1.8},{-2.4,4.8},{2.4,4.8},{5.5,1.8}};
            return FLit{V(J?46.6:-46.6,Open*24+Roll[K][0],Roll[K][1]),V(0,Roll[K][0]*.3,1),Tint(Cloth,K%3?1.08:.7)};
        });
        const FStand Board{Kit,Front,Mat.On(V(-15,-Open,0)),Mat.Face*FQuat(V::UpVector,Open*.07)};
        Board.Box(V(0,0,3.7),V(29,7,1.6),Bamboo,FQuat::Identity,NoFoot);
        Board.Sheet(V(-21,-7,5.7),V(-19.6,-7,5.7),V(-19.6,7,5.7),V(-21,7,5.7),Soot);
        // The head of the mallet is turned, and swells at its middle.
        Mat.Thrown(V(20,Open*3-9.5,6.2),{{0,0,Tint(Wood,1.4)},{3.7,0,Tint(Wood,1.2)},{4.5,9.5,Wood},{3.7,19,Tint(Wood,1.2)},{0,19,Tint(Wood,1.4)}},
                   6,FQuat(V::ForwardVector,-Quarter));
        Mat.Cane(V(25.5,Open*3,6.3),V(-13,Open*3,6.9),1.7,1.4,Umber,5);
        Mat.Cane(V(-31,Open*12,3.2),V(-10,Open*13.5,3),2.6,1.1,Soot,4);
        Mat.Turned(V(35.5,Open*5,2),{{9.5,0},{8,4.4},{3,3.2}},Umber,8);
        Mat.Cane(V(43,Open*9,3),V(36,Open*16.5,2.8),1.3,.9,Umber,3);
    }
    // A new boat in frame. The keel lies on three stocks and four shores stop it
    // rolling. Planking has climbed higher on the side away from the lane.
    void Frames(const FSpot& P)
    {
        const FStand S=Raise(Part::Timber,P,200);
        // Stern post, keel and stem are one line of steamed oak, and turn without a corner.
        S.Bent({V(-210,0,152),V(-202.5,0,113),V(-190,0,78),V(-171,0,55),V(-146,0,42),V(128,0,38),V(157,0,47),
                V(182,0,64),V(200,0,88),V(214,0,116),V(226,0,186)},V(0,1,0),7,10,Umber,0);
        // Station 0 is the stern, 1-5 are ribs, 6 is the bow. U climbs from bilge to rail.
        auto Rib=[](int K,int Side,double U,double Out)
        {
            if(K==0)return V(-207,Side*7.5,U<1?134:149);
            if(K==6)return V(215,Side*7.5,U<1?136:151);
            const double T=(K-3)*.38,Swell=76*pow(1-T*T,.6);
            return V(T*196,Side*(Swell*(.78+.22*U)+Out),62+14*T*T+U*(68+8*T*T));
        };
        const int Away=Hand>0?1:-1;
        for(int Side:{-1,1})
        {
            auto Chine=[&](int K){return Rib(K,Side,0,5)-V(0,0,5);};
            // Planking runs from rib to rib without a break in its light. Ribs are walked from
            // bow to stern on one side, so that both sides face out. A plank in two halves to a
            // bay is also bent between the ribs, on a fair curve through all of them.
            auto Plank=[&](int First,int Count,auto Low,auto High,Glaze Dye,int Halves=1)
            {
                auto Spot=[&](auto& Line,int Step)
                {
                    const int K=First+Step/Halves;
                    if(Step%Halves==0)return Line(K);
                    const V Here=Line(K),Next=Line(K+1);
                    const V Before=K>First?Line(K-1):Here*2.-Next,After=K+2<=First+Count?Line(K+2):Next*2.-Here;
                    return (Here+Next)*.5625-(Before+After)*.0625;
                };
                S.Quilt(Count*Halves,1,[&](int I,int Up)
                {
                    const int Step=Side>0?Count*Halves-I:I;
                    return Up?Spot(High,Step):Spot(Low,Step);
                },[&](int,int){return Dye;});
            };
            auto At=[&](double U){return [=](int K){return Rib(K,Side,U,6);};};
            // The top strake and its rail stand at chest height and draw the sweep of the hull.
            Plank(0,6,At(.84),At(1.07),Cloth,2);
            Plank(0,6,At(1.07),[&](int K){return Rib(K,Side,1.07,6)-V(0,Side*7.,0);},Tint(Cloth,1.25),2);
            Plank(1,4,[&](int K){return V(Rib(K,Side,0,0).X,Side*6,40);},Chine,Bamboo);
            Plank(1,4,Chine,At(.4),Reed);
            if(Side==Away)Plank(1,3,At(.42),At(.8),Bamboo);
            for(int K=1;K<6;++K)
            {
                // A rib leaves the keel, turns at the bilge and climbs to the rail.
                const V Bilge=Rib(K,Side,0,0);
                S.Bent({V(Bilge.X,0,44),V(Bilge.X,Bilge.Y*.82,FMath::Lerp(44.,Bilge.Z,.82)+.6),Rib(K,Side,.17,0),Rib(K,Side,1,0)},V(1,0,0),4.5,5,Wood);
            }
            for(int K:{2,4})
            {
                // A shore ends inside the rib that it holds.
                const V Brace=Rib(K,Side,.62,2);
                S.Beam(V(Brace.X*1.2,Side*136,-6),Brace,4,4,Wood,NoEnds);
            }
        }
        for(double X:{-120.,4.,118.})S.Box(V(X,0,13.5),V(13,34,18.5),Rubble,FQuat::Identity,NoFoot);
        const V Charm(226,0,206); // painted eye on the bow post
        const FQuat Athwart(V::ForwardVector,-Quarter);
        S.Thrown(Charm,{{23,-6,Cloth},{23,6,Cloth}},16,Athwart,.6);
        for(int Side:{-1,1})
        {
            S.Cap(Charm+V(0,Side*6,0),23,Cloth,16,Athwart,Side<0,.5);
            S.Eye(Charm+V(0,Side*6.8,0),V(0,Side,0),14);
        }
        S.Block(V(-4,0,72),V(148,58,46));
        S.Block(V(0,0,13),V(130,30,18));
        S.Block(V(214,0,132),V(18,12,78));
    }
    // A carp kite drying on its easel, inked side out. The legs stand in a
    // trough of stones so the wind cannot take it.
    void Kite(const FSpot& P)
    {
        const FStand S=Raise(Part::Prop,P);
        const FQuat Tilt(V::RightVector,-.24);
        auto Slope=[&](double Out,double Across,double Up)
        {
            return V(34,0,0)+Tilt.RotateVector(V(Out,Across,Up));
        };
        S.Box(V(30,0,20),V(18,78,24),Umber,FQuat::Identity,NoFoot);
        S.Box(V(30,0,38),V(19.5,79.5,5),Edge,FQuat::Identity,NoFoot);
        // Spare paper, dark at the heart of the roll.
        S.Thrown(V(41,-60,51),{{0,0,Tint(Paper,.5)},{7,0,Paper},{7,52,Paper},{0,52,Tint(Paper,.5)}},7,FQuat(V::ForwardVector,-Quarter));
        S.Culm(Slope(-8,0,344),V(-122,0,-8),5,5.5,1);
        S.Cane(Slope(-2,-78,262),Slope(-2,78,262),3.4,3.4,Wood,4);
        S.Beam(Slope(-5,-58,84),Slope(-5,58,84),4,4,Wood);
        // Height and half width from tail root to snout. The outline turns by no more than 16
        // degrees at a time, as it is all that is seen of the kite against the light. Across it
        // the paper stands proud along the spine, stays full past the middle of a side and then
        // falls away to its edge.
        static constexpr double Belly[10][2]={{108,17},{142,38},{169,54},{200,68},{233,75.4},
                                              {264,75.4},{298,66.6},{326,50},{343,32.5},{356,13}};
        static constexpr double Swell[3][2]={{0,12},{.55,9.5},{1,2}};
        for(int Side:{-1,1})
        {
            S.Culm(Slope(-4,Side*66,-9),Slope(-4,Side*10,350),5.5,4.5,1);
            S.Quilt(2,9,[&](int I,int J)
            {
                const double* At=Swell[Side>0?I:2-I];
                return Slope(At[1],Side*At[0]*Belly[J][1],Belly[J][0]);
            },[&](int I,int J)
            {
                // Five bands of colour. All but the one at the tail take two rows of paper.
                const int Dyed=(J+1)/2;
                const bool Marked=Dyed==2 || Dyed==(Side>0?3:1),Outer=(I==1)==(Side>0);
                return Tint(Marked?Cloth:Paper,Outer?.93:1.);
            });
            // A fin from its root to its free edge, bowed a little between the two.
            auto Fin=[&](V RootLow,V TipLow,V TipHigh,V RootHigh,Glaze Dye)
            {
                S.Quilt(2,1,[&](int I,int J)
                {
                    const double T=(Side>0?I:2-I)*.5;
                    return FMath::Lerp(J?RootHigh:RootLow,J?TipHigh:TipLow,T)+Tilt.RotateVector(V(I==1?3:0,0,0));
                },[&](int I,int){return Tint(Dye,(I==1)==(Side>0)?1.15:.9);});
            };
            Fin(Slope(8,0,84),Slope(4,Side*54,54),Slope(4,Side*40,92),Slope(11,0,118),Cloth);
            Fin(Slope(2,Side*72,236),Slope(-2,Side*116,196),Slope(-2,Side*112,232),Slope(2,Side*70,280),Edge);
            S.Eye(Slope(10.9,Side*24,318),Tilt.RotateVector(V(5,Side,0).GetSafeNormal()),15);
            // Brushwork: one gill, which follows the swell, and three rows of scales.
            S.Veneer(1,2,[&](int J,int K)
            {
                static constexpr double Gill[3][3]={{12.6,8,286},{10.9,37,273},{7.5,56,262}};
                return FLit{Slope(Gill[K][0],Side*Gill[K][1],Gill[K][2]+7*J),Tilt.RotateVector(V(1,Side*(.1+.12*K),0)),Soot};
            });
            for(double Up:{184.,210.,236.})
                S.Flank(Side,Slope(13.2,0,Up),Slope(11.4,Side*26,Up+12),Slope(11.4,Side*26,Up+17),Slope(13.2,0,Up+5),Soot);
        }
        S.Block(V(30,0,20),V(18,78,24));
        S.Block(Slope(4,0,204),V(8,70,160),Tilt);
    }
    // A train of paper moons on a planted pole. They weigh next to nothing, so
    // the pole can bow towards the lane without pulling its stone foot up.
    void Train(const FSpot& P)
    {
        const FStand S=Raise(Part::Prop,P,90);
        auto Bend=[](double T){return V(230*(1-cos(T*Quarter)),0,452*sin(T*Quarter)-6);};
        S.Thrown(V::ZeroVector,{{48,-4,Tint(Rubble,.7),16},{39,17.5,Tint(Rubble,1.06)},{0,23,Rubble}},8);
        // The pole bends at its joints.
        for(int K=0;K<6;++K)S.Culm(Bend(K/6.),Bend((K+1)/6.),9-K,8-K,1,5);
        for(int K=0;K<3;++K)
        {
            // The braces are let into the stone, inside its round shoulder.
            const double A=Tau*(K+.5)/3.;
            S.Beam(V(cos(A)*34,sin(A)*34,12),V(5,0,92),3.5,3.5,Umber,NoEnds);
        }
        const V Normal(0,.82*Hand,.5724),Across(0,.5724,-.82*Hand);
        const FQuat Tilt=FQuat::FindBetweenNormals(V::UpVector,Normal);
        static constexpr double Knots[6]={.42,.54,.66,.78,.89,1};
        for(int K=0;K<6;++K)
        {
            const double R=K==5?36:37-2*K;
            const Glaze Dye=Oiled(K%2?Edge:Cloth);
            // The dyed border rolls over from its edge into the light of the face. Its edge is what
            // stands out against the sky, so that is the rounder one.
            S.Thrown(Bend(Knots[K]),{{R,-2,Tint(Dye,.78),14},{R*.76,3,Dye}},11,Tilt,.5);
            S.Thrown(Bend(Knots[K]),{{R*.76,3,Tint(Paper,.82)},{0,5.4,Paper}},11,Tilt);
        }
        const V Head=Bend(1),Blow=Breeze(S);
        for(int K:{-1,1})
        {
            S.Eye(Head+Normal*6.5+V(8,0,0)+Across*(K*14),Normal,9);
            const V Tie=Head+Across*(K*30);
            S.Pennant(Tie-V(0,0,4),Tie+V(0,0,4),Tie+Blow*92-V(0,0,24),Tie+Blow*96-V(0,0,14),Oiled(K>0?Cloth:Edge));
        }
        S.Block(V(0,0,8),V(38,38,12));
        S.Block(V(27,0,154),V(15,10,160),FQuat(V::RightVector,.208));
        S.Block(V(143,0,392),V(104,9,34),FQuat(V::RightVector,-.683));
    }
    // Woven eel trap, a bottle taller than a fighter. A laid one shows its mouth, and its neck is
    // stopped. That of a standing one is open to the sky.
    void Trap(const FSpot& P,double R,double H,bool Laid=false)
    {
        const FStand S=Raise(Part::Prop,P,100);
        const FQuat Q=Laid?FQuat(V::RightVector,Quarter):FQuat::Identity;
        const V Base=Laid?V(-H*.5,0,R*.98):V(0,0,-3);
        constexpr int Canes=14;
        S.Wicker(Base,{{R*.86,0},{R,H*.24},{R*.93,H*.52},{R*.52,H*.76},{R*.36,H*.88},{R*.56,H}},Canes,Reed,Rush,Q);
        S.Hoop(Base,{R*1.035,H*.21},{R*1.01,H*.26},Wood,Canes,Q);
        S.Hoop(Base,{R*.395,H*.86},{R*.42,H*.9},Cloth,Canes,Q);
        if(Laid)
        {
            S.Cap(Base+Q.RotateVector(V(0,0,H*.97)),R*.5,Soot,Canes,Q);
            // The way in narrows to a throat that an eel never finds again from inside.
            S.Thrown(Base,{{R*.24,H*.17,Tint(Rush,.45)},{R*.86,0,Rush}},Canes,Q);
            S.Cap(Base+Q.RotateVector(V(0,0,H*.17)),R*.24,Soot,Canes,Q,true);
            S.Block(V(-H*.14,0,R*.82),V(H*.36,R*.82,R*.84));
            return;
        }
        S.Block(V(0,0,H*.32),V(R*.84,R*.84,H*.34));
        S.Block(V(0,0,H*.82),V(R*.42,R*.42,H*.18));
    }
    // Carp socks on a 660 cm mast, the tallest thing in any camp. A barrel of
    // stones and three struts hold it. The lowest sock flies above 300 cm.
    void Mast(const FSpot& P)
    {
        const FStand S=Raise(Part::Timber,P,180);
        const V Blow=Breeze(S),Side(-Blow.Y,Blow.X,0);
        S.Culm(V(0,0,-10),V(0,0,300),12,10,2,8);
        S.Culm(V(0,0,300),V(0,0,628),10,7,3);
        S.Hoop(V(0,0,150),{13,-4},{12.2,4},Umber,8);
        for(double Z:{300.,470.})S.Hoop(V(0,0,Z),{11.6,-4},{13.2,4},Umber,8);
        S.Turned(V(0,0,628),{{10,0},{13,12},{0,34}},Brass,6);
        S.Staves(V::ZeroVector,{{46,-4},{50,42}},14,Umber,Wood);
        S.Hoop(V::ZeroVector,{49.2,12},{48.7,20},Brass,14);
        S.Heap(V(0,0,38),48,10,Rubble,8);
        for(int K=0;K<3;++K)
        {
            const double A=Tau*K/3.;
            S.Beam(V(cos(A)*42,sin(A)*42,34),V(cos(A)*8,sin(A)*8,136),4,4,Umber,NoEnds);
        }
        // A pinwheel on the windward side of the masthead.
        const V Hub=V(0,0,600)-Blow*19;
        S.Thread(V(0,0,600),Hub,2.6,Soot);
        S.Turned(Hub,{{9,0},{0,9}},Brass,6,FQuat::FindBetweenNormals(V::UpVector,-Blow));
        for(int K=0;K<6;++K)
        {
            const double A=Tau*K/6.;
            const V Out=Side*cos(A)+V(0,0,sin(A)),Trail=V(0,0,cos(A))-Side*sin(A);
            // Every blade is folded over, so it takes the light like a cup.
            const V Fore=-Blow-Trail*.6,Aft=Trail*.6-Blow;
            const Glaze Dye=Oiled(K%2?Edge:Cloth);
            S.Patch({{Hub+Out*5,Fore,Tint(Dye,.8)},{Hub+Out*20+Trail*15,Aft,Dye},{Hub+Out*46+Trail*9,Aft,Tint(Dye,1.12)},{Hub+Out*42,Fore,Dye}});
        }
        S.Sock(V(0,0,560),Blow,240,34,Cloth,Paper);
        S.Sock(V(0,0,455),Blow,200,29,Edge,Paper);
        S.Sock(V(0,0,365),Blow,160,24,Umber,Reed);
        S.Block(V(0,0,20),V(40,40,24));
        S.Block(V(0,0,190),V(11,11,150));
    }

    // Plans, in camp space with the road at +X. The hero stands at +Y before
    // mirroring. Interchangeable pieces are dealt between pitches that fit all of
    // them. The notes give triangles / panels / blocks at their highest.
    void TeaDay(uint32 Trade)
    {
        switch(Trade)
        {
        case 0: // Harvest gate, 1698/7/11
        {
            Gate(Plan.FRandRange(372.f,402.f));
            FSpot Pitch[]={Loose(105,-305,.55),Loose(-265,-325,.5),Loose(95,328,-.6),Loose(-270,322,-.5)};
            Deal(Pitch);
            Rack(Pitch[0],104,188,3);
            Chests(Pitch[1]);
            Baskets(Pitch[2]);
            Table(Pitch[3]);
            break;
        }
        case 1: // Weigh-in, 1696/7/12
        {
            Steelyard({20,435,-.93});
            Crook({440,330,-1.2});
            FSpot Pitch[]={Loose(195,-305,.55),Loose(-190,-325,.5),Loose(-540,-284,.35),Loose(-330,330,-.45)};
            Deal(Pitch);
            Tally(Pitch[0]);
            Chests(Pitch[1]);
            Baskets(Pitch[2]);
            Rack(Pitch[3],104,188,3);
            break;
        }
        case 2: // Sun racks, 1674/6/8
        {
            Rack({150,350,-.45},138,268,5);
            Rack({-215,440,-.2},132,250,4);
            Crook({470,-280,.9});
            FSpot Pitch[]={Loose(195,-305,.3),Loose(-190,-325,.4)};
            Deal(Pitch);
            Baskets(Pitch[0]);
            Chests(Pitch[1]);
            Table(Loose(-515,-282,.15));
            break;
        }
        case 3: // Roasting fire, 1694/7/12
        {
            Kettle({0,395,-.8});
            FSpot Beside[]={Loose(-378,326,-.5),Loose(365,338,-.7)};
            Deal(Beside);
            Table(Beside[0]);
            Rack(Beside[1],104,188,3);
            FSpot Pitch[]={Loose(195,-305,.5),Loose(-190,-325,.45)};
            Deal(Pitch);
            Chests(Pitch[0]);
            Baskets(Pitch[1]);
            Crook({478,-280,.9});
            break;
        }
        case 4: // Airing wheel, 1696/6/8
        {
            Carousel({-5,402,0});
            FSpot Beside[]={Loose(-368,332,-.5),Loose(358,346,-.7)};
            Deal(Beside);
            Table(Beside[0]);
            Chests(Beside[1]);
            Rack(Loose(192,-308,.2),118,118,0);
            Rack(Loose(-192,-328,.55),104,188,3);
            break;
        }
        default: // Carter's halt, 1694/6/11
        {
            Cart({30,338,-.08});
            Rack(Loose(-350,335,-.5),104,188,3);
            Crook({462,300,-1.2});
            FSpot Pitch[]={Loose(195,-305,.4),Loose(-190,-325,.45)};
            Deal(Pitch);
            Chests(Pitch[0]);
            Baskets(Pitch[1]);
            Table(Loose(-515,-282,.1));
            break;
        }
        }
    }
    void FishingDay(uint32 Trade)
    {
        FSpot Pitch[]={Loose(195,-308,.45),Loose(-190,-326,.45)};
        Deal(Pitch);
        const bool Coin=Plan.FRand()<.5f;
        switch(Trade)
        {
        case 0: // Carp seller in the shade, 1679/7/11
        {
            Parasol({-30,395,-.6},Plan.FRandRange(198.f,214.f),true);
            Tub({152,388,.9},24,32);
            Parasol({-262,-446,.9},128);
            Table({-185,-312,.2},true);
            FSpot Beside[]={Loose(-348,338,-.5),Loose(468,318,-.8),Loose(198,-308,.5)};
            Deal(Beside);
            Sail(Beside[0]);
            Creels(Beside[1]);
            break;
        }
        case 1: // Keel-up repair, 1674/7/12
        {
            Skiff({10,348,-.07});
            Parasol(Loose(-398,352,-.4),132);
            Planks(Pitch[0],16);
            Sail(Pitch[1]);
            if(Coin)Jars({420,332,-.6});
            else Creels({420,332,-.6});
            break;
        }
        case 2: // New boat, 1692/5/11
        {
            Frames({-5,368,-.06});
            Parasol(Loose(-414,346,-.4),132);
            Planks(Pitch[0],12);
            Kite(Pitch[1]);
            if(Coin)Jars({442,322,-.6});
            else Creels({442,322,-.6});
            break;
        }
        case 3: // Kite makers, 1695/6/11
        {
            Kite({172,352,-.4});
            Train({-130,446,.3-Quarter});
            Table(Loose(-430,322,-.3),true);
            Parasol({-478,-296,.5},128);
            FSpot Beside[]={Loose(205,-305,.5),Loose(-150,-322,.5)};
            Deal(Beside);
            Jars(Beside[0]);
            Sail(Beside[1]);
            break;
        }
        case 4: // Trap weaver, 1692/7/12
        {
            Trap({75,305,0},64,236);
            Trap({-80,402,.5},58,208);
            Trap({128,458,.15},50,190,true);
            Tub({-362,338,2.6},20,28);
            Creels(Loose(402,334,-.5));
            Sail(Pitch[0]);
            Parasol(Pitch[1],132);
            break;
        }
        default: // Carp mast, 1697/6/10
        {
            Mast({0,402,.3});
            Tub({-312,338,2.6});
            Creels(Loose(304,342,-.5));
            Planks(Pitch[0]);
            Sail(Pitch[1]);
            Table(Loose(-520,-282,.1),true);
            break;
        }
        }
    }
};
}

void Wayhouse(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second)
{
    const uint32 Key=uint32(Edition);
    const WayhouseArt::FDyes& Vat=(Second?WayhouseArt::CarpDyes:WayhouseArt::TeaDyes)[Key/6u%4u];
#if !UE_BUILD_SHIPPING
    const int Panels=Site.Architecture.Panels.Num(),Blocks=Site.Obstacles.Num();
#endif
    WayhouseArt::FCamp Camp(Site,Origin,Yaw,WayhouseArt::Scramble(Key*2u+(Second?1u:0u)),Vat);
    if(Second)Camp.FishingDay(Key%6u);
    else Camp.TeaDay(Key%6u);
    Site.Caches.Add(Camp.Kit.At(FVector::ZeroVector));

#if !UE_BUILD_SHIPPING
    const int Added=Site.Architecture.Panels.Num()-Panels,Solids=Site.Obstacles.Num()-Blocks;
    int Tris=0;
    for(int K=Panels;K<Panels+Added;++K)Tris+=Site.Architecture.Panels[K].Paint->I.Num()/3;
    if(Tris>1700 || Added>7 || Solids>12)
    {
        UE_LOG(LogTemp,Warning,TEXT("Wayhouse %d (%s) is over budget with %d triangles, %d panels, %d blocks"),
               Edition,Second?TEXT("Koi"):TEXT("Lantern"),Tris,Added,Solids);
    }
#endif
}
}
