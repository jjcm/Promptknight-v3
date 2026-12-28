#include "NightLandscape.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// Two pieces of high country, and a smaller outlier of each.
//
// Tea Terraces has a gorge. Its beds were folded while they were soft, so one
// pale band can be followed over every cliff in it, up through a natural arch
// and down behind the hollow. Maple Vale has an escarpment that people have cut
// into for a century. Ochre beds lie tilted on grey granite, and the granite
// has been split along its own joints.
//
// Every cliff is a crowd of jointed stacks. A stack is drawn around the very
// boxes that stop a fighter, and all the stacks of a site share one set of
// beds. That is what makes a crowd of them read as a single mountain.
//
// The rock is part of the island. It goes to Site.Obstacles without a panel, so
// nothing can break it, and all of its art lies in one paving panel. Whatever
// people have built on it is made of ordinary panels. Panels, colliders,
// supports, chests and walks are laid first and alike on every machine. Nothing
// that depends on a screen comes before the art.
namespace ShoalArt
{
namespace FellArt
{
using V=FVector;
using C=FLinearColor;
using EPart=ENightPart;
using FCoat=Reef::FPaint;
using FMesh=Reef::FReefMesh;

constexpr double Tau=UE_DOUBLE_TWO_PI;
constexpr double Deg=UE_DOUBLE_PI/180.;

// ---- Small tools.

static V Ray(double A,double Z=0.){return V(cos(A),sin(A),Z);}
static V Lift(double Z){return V(0,0,Z);}
static V Arc(V A,V B,V D,double T){return A*((1.-T)*(1.-T))+B*(2.*T*(1.-T))+D*(T*T);}
static double Ease(double Lo,double Hi,double X){return FMath::SmoothStep(Lo,Hi,X);}
static C Hue(uint32 Hex,float Glow=0.f){return Reef::Dye(Hex,Glow);}
static C Blend(C A,C B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
static C Dim(C A,double K){return C(float(A.R*K),float(A.G*K),float(A.B*K),A.A);}
// Yaw first, then a dip that lowers the +X end, then a roll about X.
static FQuat Pose(double Yaw,double Dip=0.,double Roll=0.)
{
    return FQuat(V::UpVector,Yaw)*FQuat(V::RightVector,Dip)*FQuat(V::ForwardVector,Roll);
}
// Turns +X along a run and keeps +Z as upright as that allows.
static FQuat Along(V Run,V Up=V::UpVector){return FRotationMatrix::MakeFromXZ(Run,Up).ToQuat();}
// Two axes across a unit direction, chosen so that X ^ Y = Z.
static void Basis(V Z,V& X,V& Y)
{
    X=((FMath::Abs(Z.Z)>.9?V::ForwardVector:V::UpVector)^Z).GetSafeNormal();
    Y=Z^X;
}
// Noise by index and never by sequence. One detail more or less cannot move the
// others, and no collider ever asks for any.
static double Chance(uint32 Seed,int K)
{
    uint32 H=(uint32(K)*0x9e3779b1u)^Seed;
    H^=H>>15;H*=0x85ebca6bu;
    H^=H>>13;H*=0xc2b2ae35u;
    H^=H>>16;
    return H/4294967296.;
}
static double Chance(uint32 Seed,int K,double Lo,double Hi){return FMath::Lerp(Lo,Hi,Chance(Seed,K));}

// Four pigments, from a damp cleft to a rubbed edge. Alpha is glow in these
// materials, so stone has none.
struct FHue
{
    C Dusk,Body,Lit,Worn;
    FHue(uint32 Shade,uint32 Mid,uint32 Sun,uint32 Edge,float Glow=0.f)
        :Dusk(Hue(Shade)),Body(Hue(Mid,Glow*.5f)),Lit(Hue(Sun,Glow)),Worn(Hue(Edge,Glow)){}
    C At(double T) const
    {
        if(T<.42)return Blend(Dusk,Body,T/.42);
        if(T<.76)return Blend(Body,Lit,(T-.42)/.34);
        return Blend(Lit,Worn,(T-.76)/.24);
    }
};

// ---- Sheets. A welded surface that has not been lit yet.

struct FKnot
{
    V At;
    C Tint;
    float Rough=.9f,Metal=0.f;
    // One bit for each neighbouring stack that swallows this point.
    uint32 Sunk=0;
};
struct FSheet
{
    TArray<FKnot> Knots;
    TArray<int> Faces;

    int Knot(V At,C Tint,double Rough=.9,double Metal=0.,uint32 Sunk=0)
    {
        return Knots.Add({At,Tint,float(Rough),float(Metal),Sunk});
    }
    // The outside is (B-A)^(D-A), so rows climb while columns run from +X to +Y.
    void Tri(int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);}
    // Folded along the shorter diagonal.
    void Quad(int A,int B,int D,int E)
    {
        const double Down=(Knots[A].At-Knots[D].At).SizeSquared(),Up=(Knots[B].At-Knots[E].At).SizeSquared();
        if(Down<=Up){Tri(A,B,D);Tri(A,D,E);}
        else{Tri(A,B,E);Tri(B,D,E);}
    }
};
// One ring of a tube.
struct FRing
{
    V At;
    double R;
};

// ---- Plates. Rock that was unwrapped by whoever cut it.
//
// The engraver lays stone on bedrock from one side, the side that the largest face
// of a part looks to. Whatever turns away from that side is smeared: the cheek of a
// joint, the tread of a ledge, the far side of a bole. A plate says where each of
// its corners lies on the stone, so nothing is left to guess.
struct FSpot
{
    V At,Way;               // where it is, and where along runs there
    FVector2D Lie;          // in cm along the surface and up it
    C Tint;
    float Rough=.9f;
    uint32 Sunk=0;
    // Spots that stand in one place take their light together, whatever their paint.
    int Weld=INDEX_NONE;
};
struct FPlate
{
    TArray<FSpot> Spots;
    TArray<int> Faces;

    int Spot(V At,V Way,FVector2D Lie,C Tint,double Rough=.9,uint32 Sunk=0,int Weld=INDEX_NONE)
    {
        const int Id=Spots.Num();
        Spots.Add({At,Way,Lie,Tint,float(Rough),Sunk,Weld==INDEX_NONE?Id:Weld});
        return Id;
    }
    // The outside is (B-A)^(D-A), as on a sheet.
    void Tri(int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);}
    void Quad(int A,int B,int D,int E)
    {
        const double Down=(Spots[A].At-Spots[D].At).SizeSquared(),Up=(Spots[B].At-Spots[E].At).SizeSquared();
        if(Down<=Up){Tri(A,B,D);Tri(A,D,E);}
        else{Tri(A,B,E);Tri(B,D,E);}
    }
    // Joins two rows that begin and end at the same marks. Whichever has fallen
    // behind takes the next step, and both take it together where they agree.
    void Zip(TConstArrayView<int> Low,TConstArrayView<int> LowMark,TConstArrayView<int> High,TConstArrayView<int> HighMark)
    {
        const int M=Low.Num()-1,N=High.Num()-1;
        for(int I=0,J=0;I<M || J<N;)
        {
            const int A=I<M?LowMark[I+1]:MAX_int32,B=J<N?HighMark[J+1]:MAX_int32;
            if(A==B){Quad(Low[I],Low[I+1],High[J+1],High[J]);++I;++J;}
            else if(A<B){Tri(Low[I],Low[I+1],High[J]);++I;}
            else{Tri(Low[I],High[J+1],High[J]);++J;}
        }
    }
    void Reset(){Spots.Reset();Faces.Reset();}
};

// ---- Stones. What is left of a block between a handful of saw cuts.

struct FCut
{
    V Out;
    double At;
};
struct FNick
{
    V P;
    int Edge;
};
using FLoop=TArray<FNick,TInlineAllocator<24>>;

// Keeps the part of a convex loop behind one cut. Every edge remembers the cut
// that made it, which is how the wear finds the edges of a stone.
static void Trim(FLoop& Loop,const FCut& Saw,int Id)
{
    FLoop Kept;
    const int N=Loop.Num();
    for(int J=0;J<N;++J)
    {
        const FNick A=Loop[J],B=Loop[(J+1)%N];
        const double DA=(Saw.Out|A.P)-Saw.At,DB=(Saw.Out|B.P)-Saw.At;
        if(DA<=0.)Kept.Add(A);
        if((DA<=0.)!=(DB<=0.))Kept.Add({FMath::Lerp(A.P,B.P,DA/(DA-DB)),DA<=0.?Id:A.Edge});
    }
    Loop=MoveTemp(Kept);
}

// A convex stone around a core box in its own frame. A cut is given by its
// direction and its slack, which is how far it stands off the core.
struct FStone
{
    V Heart,Half;
    FQuat Turn;
    TArray<FCut,TInlineAllocator<48>> Saws;

    FStone(V Centre,V Size,FQuat Q=FQuat::Identity):Heart(Centre),Half(Size),Turn(Q){}
    FStone& Cut(V Way,double Slack)
    {
        const V D=Way.GetSafeNormal(),Out=Turn.RotateVector(D);
        Saws.Add({Out,(Out|Heart)+(D.GetAbs()|Half)+Slack});
        return *this;
    }
    // The six sides of the core.
    FStone& Sides(double Slack=0.)
    {
        for(const V& Way:{V(1,0,0),V(-1,0,0),V(0,1,0),V(0,-1,0),V(0,0,1),V(0,0,-1)})Cut(Way,Slack);
        return *this;
    }
    // Counterclockwise from outside. Empty when other cuts took all of it.
    FLoop Side(int K) const
    {
        constexpr double Far=2400.;
        const FCut Own=Saws[K];
        V X,Y;
        Basis(Own.Out,X,Y);
        const V Mid=Heart+Own.Out*(Own.At-(Own.Out|Heart));
        FLoop Loop;
        for(int J=0;J<4;++J)Loop.Add({Mid+X*(J==1 || J==2?Far:-Far)+Y*(J>1?Far:-Far),INDEX_NONE});
        for(int J=0;J<Saws.Num() && Loop.Num()>2;++J)if(J!=K)Trim(Loop,Saws[J],J);
        for(int J=Loop.Num()-1;J>=0 && Loop.Num()>2;--J)
            if((Loop[J].P-Loop[(J+1)%Loop.Num()].P).SizeSquared()<.01)Loop.RemoveAt(J);
        if(Loop.Num()<3)Loop.Reset();
        return Loop;
    }
    // Rubs the edges down with one more cut each. Hardly any facet is as wide at
    // one end as at the other, and a few edges stay keen.
    void Wear(double Width,uint32 Seed)
    {
        const int Count=Saws.Num();
        TArray<FCut> Facets;
        for(int K=0;K<Count;++K)
        {
            const FLoop Loop=Side(K);
            for(int J=0;J<Loop.Num();++J)
            {
                const int Other=Loop[J].Edge;
                if(Other<=K)continue;
                const V A=Loop[J].P,B=Loop[(J+1)%Loop.Num()].P;
                const double Bend=Saws[K].Out|Saws[Other].Out,Long=(B-A).Size();
                if(Bend>.95 || FMath::Max(A.Z,B.Z)<-20. || Long<8.)continue;
                const int Key=K*61+Other;
                const double Luck=Chance(Seed,Key),Broad=Width*(Luck<.2?.4:Luck<.8?1.:2.);
                const double Deep=.5*Broad*FMath::Sqrt((1.-Bend)/(1.+Bend));
                const double Here=FMath::Min(Broad,Deep*(.5+Chance(Seed,Key+7001)));
                const double There=FMath::Min(Broad,Deep*(.5+Chance(Seed,Key+9001)));
                const V Out=((Saws[K].Out+Saws[Other].Out).GetSafeNormal()
                    +(B-A).GetSafeNormal()*((There-Here)/FMath::Max(40.,Long))).GetSafeNormal();
                Facets.Add({Out,(Out|A)-Here});
            }
        }
        Saws.Append(Facets);
    }
};

// ---- The brush. All of its work is in local coordinates.

struct FEasel
{
    FMesh& M;
    const V Origin;
    const FQuat Heading;

    FEasel(FMesh& Mesh,const FNightBuild& Kit):M(Mesh),Origin(Kit.Origin),Heading(Kit.Heading){}

    V World(V P) const {return Origin+Heading.RotateVector(P);}
    int Put(V At,V Normal,C Tint,double Rough=.9,double Metal=0.)
    {
        M.Vertex(World(At),Heading.RotateVector(Normal),FCoat(Tint,float(Rough),float(Metal)));
        return M.P.Num()-1;
    }
    // Reef front faces wind clockwise. Out picks the side that shows.
    void Face(int A,int B,int D,V Out)
    {
        const V Front=(M.P[D]-M.P[A])^(M.P[B]-M.P[A]);
        if(Front.SizeSquared()<1.e-2)return;
        if((Front|Heading.RotateVector(Out))<0.)M.Tri(A,D,B);
        else M.Tri(A,B,D);
    }
    void Box(V At,V Half,FCoat Coat,FQuat Q=FQuat::Identity){M.Box(World(At),Half,Coat,Heading*Q);}
    void Rod(V A,V B,double Radius,FCoat Coat,int Sides=6){M.Rod(World(A),World(B),Radius,Coat,Sides);}

    // Bends sharper than Crease, a cosine, keep a hard edge. Anything gentler
    // shades as one curve. What the soil or another stack hides is never drawn.
    void Lay(const FSheet& Sheet,double Crease)
    {
        const TArray<int>& I=Sheet.Faces;
        const int Count=I.Num()/3;
        TArray<V> Broad,Unit;
        TArray<int> First,Around;
        Broad.Reserve(Count);
        Unit.Reserve(Count);
        First.SetNumZeroed(Sheet.Knots.Num()+1);
        for(int K=0;K<Count;++K)
        {
            const V A=Sheet.Knots[I[3*K]].At;
            const V N=(Sheet.Knots[I[3*K+1]].At-A)^(Sheet.Knots[I[3*K+2]].At-A);
            Broad.Add(N);
            Unit.Add(N.GetSafeNormal(1.e-4));
            for(int J=0;J<3;++J)++First[I[3*K+J]+1];
        }
        for(int K=1;K<First.Num();++K)First[K]+=First[K-1];
        TArray<int> Next=First;
        Around.SetNumZeroed(I.Num());
        for(int K=0;K<I.Num();++K)Around[Next[I[K]]++]=K/3;
        TArray<TArray<int,TInlineAllocator<4>>> Twins;
        Twins.SetNum(Sheet.Knots.Num());
        for(int K=0;K<Count;++K)
        {
            if(Unit[K].IsZero())continue;
            double Top=-1.e6;
            uint32 Sunk=~0u;
            for(int J=0;J<3;++J)
            {
                const FKnot& Knot=Sheet.Knots[I[3*K+J]];
                Top=FMath::Max(Top,Knot.At.Z);
                Sunk&=Knot.Sunk;
            }
            if(Sunk || Top<-14.)continue;
            int Corner[3]={};
            for(int J=0;J<3;++J)
            {
                const int Id=I[3*K+J];
                V Sum=V::ZeroVector;
                for(int F=First[Id];F<First[Id+1];++F)
                    if((Unit[Around[F]]|Unit[K])>=Crease)Sum+=Broad[Around[F]];
                const V Normal=Sum.GetSafeNormal(1.e-6,Unit[K]),Lit=Heading.RotateVector(Normal);
                Corner[J]=INDEX_NONE;
                for(const int Twin:Twins[Id])if((M.N[Twin]|Lit)>.9999)Corner[J]=Twin;
                if(Corner[J]!=INDEX_NONE)continue;
                const FKnot& Knot=Sheet.Knots[Id];
                Corner[J]=Put(Knot.At,Normal,Knot.Tint,Knot.Rough,Knot.Metal);
                Twins[Id].Add(Corner[J]);
            }
            Face(Corner[0],Corner[1],Corner[2],Unit[K]);
        }
    }

    // Lays a plate with corners of its own, lit as Lay would light them, and tells
    // the engraver where each of them lies on the stone. The engraver begins a part
    // at every face whose corners are all new, and lets it reach as far as the
    // highest corner that any face has used so far. So the face that brought the
    // last corner leads. Then the plate is one part from its first corner to its
    // last, and that is how the engraver finds what was said about it. Only faces
    // that are drawn bring corners, so none is left over at either end.
    void Seat(const FPlate& Plate,double Crease)
    {
        const TArray<int>& I=Plate.Faces;
        const int Count=I.Num()/3,Size=Plate.Spots.Num();
        TArray<V> Broad,Unit;
        TArray<int> First,Around;
        Broad.Reserve(Count);
        Unit.Reserve(Count);
        First.SetNumZeroed(Size+1);
        for(int K=0;K<Count;++K)
        {
            const V A=Plate.Spots[I[3*K]].At;
            const V N=(Plate.Spots[I[3*K+1]].At-A)^(Plate.Spots[I[3*K+2]].At-A);
            Broad.Add(N);
            Unit.Add(N.SizeSquared()<1.e-2?V::ZeroVector:N.GetSafeNormal(1.e-4));
            for(int J=0;J<3;++J)++First[Plate.Spots[I[3*K+J]].Weld+1];
        }
        for(int K=1;K<First.Num();++K)First[K]+=First[K-1];
        TArray<int> Next=First;
        Around.SetNumZeroed(I.Num());
        for(int K=0;K<I.Num();++K)Around[Next[Plate.Spots[I[K]].Weld]++]=K/3;
        TArray<TArray<int,TInlineAllocator<2>>> Twins;
        Twins.SetNum(Size);
        TArray<V> Lit;
        TArray<int> Owner,Corner;
        int Lead=0;
        for(int K=0;K<Count;++K)
        {
            if(Unit[K].IsZero())continue;
            double Top=-1.e6;
            uint32 Sunk=~0u;
            for(int J=0;J<3;++J)
            {
                const FSpot& Spot=Plate.Spots[I[3*K+J]];
                Top=FMath::Max(Top,Spot.At.Z);
                Sunk&=Spot.Sunk;
            }
            if(Sunk || Top<-14.)continue;
            for(int J=0;J<3;++J)
            {
                const int Id=I[3*K+J],Weld=Plate.Spots[Id].Weld;
                V Sum=V::ZeroVector;
                for(int F=First[Weld];F<First[Weld+1];++F)
                    if((Unit[Around[F]]|Unit[K])>=Crease)Sum+=Broad[Around[F]];
                const V Normal=Sum.GetSafeNormal(1.e-6,Unit[K]);
                int Found=INDEX_NONE;
                for(const int Twin:Twins[Id])if((Lit[Twin]|Normal)>.9999)Found=Twin;
                if(Found==INDEX_NONE)
                {
                    Found=Lit.Add(Normal);
                    Owner.Add(Id);
                    Twins[Id].Add(Found);
                    Lead=Corner.Num()/3;
                }
                Corner.Add(Found);
            }
        }
        if(Corner.IsEmpty())return;
        Reef::FWrap Wrap;
        Wrap.First=M.P.Num();
        Wrap.At.Reserve(Lit.Num());
        Wrap.Way.Reserve(Lit.Num());
        for(int J=0;J<Lit.Num();++J)
        {
            const FSpot& Spot=Plate.Spots[Owner[J]];
            Put(Spot.At,Lit[J],Spot.Tint,Spot.Rough);
            Wrap.At.Add(Spot.Lie);
            Wrap.Way.Add(Heading.RotateVector(Spot.Way));
        }
        for(int J=0;J<3;++J)Swap(Corner[J],Corner[3*Lead+J]);
        for(int K=0;K<Corner.Num();K+=3)M.Tri(Wrap.First+Corner[K],Wrap.First+Corner[K+2],Wrap.First+Corner[K+1]);
        M.Wraps.Add(MoveTemp(Wrap));
    }

    // A grid stretched over a form. Rows climb while columns run round from +X
    // to +Y. A closed form ends in one point on top.
    template<class TAt,class TInk>
    void Loft(int Rows,int Cols,bool Ring,bool Closed,double Crease,TAt At,TInk Ink)
    {
        FSheet Sheet;
        for(int R=0;R<Rows;++R)
        for(int J=0;J<(Closed && R+1==Rows?1:Cols);++J)
        {
            const V P=At(R,J);
            const FCoat Coat=Ink(R,J,P);
            Sheet.Knot(P,Coat.Color,Coat.Rough,Coat.Metal);
        }
        for(int R=0;R+1<Rows;++R)
        for(int J=0;J<(Ring?Cols:Cols-1);++J)
        {
            const int A=R*Cols+J,B=R*Cols+(J+1)%Cols;
            if(Closed && R+2==Rows)Sheet.Tri(A,B,(R+1)*Cols);
            else Sheet.Quad(A,B,B+Cols,A+Cols);
        }
        Lay(Sheet,Crease);
    }
    // A stem, root, rope or vine. The frame is carried along the curve, so a
    // bend never pinches. Ink is asked for a ring and a side.
    template<class TInk>
    void Tube(TConstArrayView<FRing> Rings,int Sides,double Crease,TInk Ink)
    {
        const int Last=Rings.Num()-1;
        TArray<V,TInlineAllocator<16>> Major,Minor;
        V Axis=V::ForwardVector;
        for(int J=0;J<=Last;++J)
        {
            const V Run=(Rings[FMath::Min(J+1,Last)].At-Rings[FMath::Max(J-1,0)].At).GetSafeNormal();
            if(J==0 && FMath::Abs(Run.X)>.8)Axis=V::RightVector;
            Axis=(Axis-Run*(Axis|Run)).GetSafeNormal();
            Major.Add(Axis);
            Minor.Add(Run^Axis);
        }
        Loft(Last+1,Sides,true,false,Crease,
            [&](int R,int J)
            {
                const double A=Tau*J/Sides;
                return Rings[R].At+(Major[R]*cos(A)+Minor[R]*sin(A))*Rings[R].R;
            },
            [&](int R,int J,V){return Ink(R,J);});
    }

    // Dresses a stone. Broad sides are a little darker at heart, and rubbed
    // edges catch the light. Those are lit from one side of the stone round to
    // the other, while the sides stay flat. Shift moves the whole stone along its
    // pigments.
    void Hew(FStone Stone,const FHue& Ore,double Wear,uint32 Seed,double Shift=0.,double Rough=.9)
    {
        const int Count=Stone.Saws.Num();
        if(Wear>0.)Stone.Wear(Wear,Seed);
        for(int K=0;K<Stone.Saws.Num();++K)
        {
            const V Out=Stone.Saws[K].Out;
            const FLoop Loop=Stone.Side(K);
            const int N=Loop.Num();
            if(N<3)continue;
            V Mid=V::ZeroVector;
            double Top=-1.e6;
            for(const FNick& Nick:Loop)
            {
                Mid+=Nick.P/N;
                Top=FMath::Max(Top,Nick.P.Z);
            }
            if(Top<-8.)continue;
            const bool Rubbed=K>=Count;
            const double Grain=Chance(Seed,K*17+5,-.07,.07)+(Rubbed?.2:0.);
            auto Tone=[&](V P){return Ore.At((.4+.22*Out.Z+Shift+Grain)*(.6+.4*Ease(-20.,60.,P.Z)));};
            const int Base=M.P.Num();
            for(int J=0;J<N;++J)
            {
                V Lit=Out;
                if(Rubbed)for(const int Edge:{Loop[(J+N-1)%N].Edge,Loop[J].Edge})
                    if(Edge>=0 && Edge<Count)Lit+=Stone.Saws[Edge].Out*.7;
                Put(Loop[J].P,Lit.GetSafeNormal(),Tone(Loop[J].P),Rubbed?Rough-.05:Rough);
            }
            if(Rubbed || N==3)
            {
                for(int J=2;J<N;++J)Face(Base,Base+J-1,Base+J,Out);
                continue;
            }
            const int Core=Put(Mid,Out,Dim(Tone(Mid),.88),Rough);
            for(int J=0;J<N;++J)Face(Core,Base+J,Base+(J+1)%N,Out);
        }
    }
};

// ---- Marks of tools.

// Strokes of a pick over a flat face, given by its middle and two half axes.
static void Strokes(FEasel& E,V Mid,V X,V Y,V Out,int Count,const FHue& Ore,uint32 Seed)
{
    for(int J=0;J<Count;++J)
    {
        const int Key=J*6;
        const V P=Mid+X*Chance(Seed,Key,-.84,.84)+Y*Chance(Seed,Key+1,-.8,.76)+Out;
        const V Run=(X.GetSafeNormal()*Chance(Seed,Key+2,-.55,.55)+Y.GetSafeNormal()).GetSafeNormal()*Chance(Seed,Key+3,13.,36.);
        const V Side=(Out^Run).GetSafeNormal()*Chance(Seed,Key+4,1.4,3.4);
        const C Tint=Ore.At(Chance(Seed,Key+5)<.55?.22:.84);
        const int K=E.Put(P-Run,Out,Tint);
        E.Put(P+Side,Out,Tint);
        E.Put(P+Run,Out,Tint);
        E.Put(P-Side,Out,Tint);
        E.Face(K,K+1,K+2,Out);
        E.Face(K,K+2,K+3,Out);
    }
}
// The half rounds that a row of drill holes leaves down a split face. A and B
// are the ends of the edge that they were driven from.
static void Drills(FEasel& E,V A,V B,V Down,V Out,double Gap,double Long,const FHue& Ore,uint32 Seed)
{
    const int Count=FMath::Max(1,FMath::FloorToInt32((B-A).Size()/Gap));
    const V Side=(B-A).GetSafeNormal();
    for(int J=0;J<Count;++J)
    {
        const V Top=FMath::Lerp(A,B,(J+.5)/Count)+Out*1.1,Foot=Top+Down*(Long*Chance(Seed,J,.55,1.));
        const int K=E.M.P.Num();
        for(int R=0;R<2;++R)for(int N=-1;N<2;++N)
            E.Put((R?Foot:Top)+Side*(N*(R?2.8:3.5)),(Out*.6-Side*N).GetSafeNormal(),Ore.At(N==0?.05+.12*R:N<0?.62:.9));
        for(int N=0;N<2;++N)
        {
            E.Face(K+N,K+N+1,K+N+4,Out);
            E.Face(K+N,K+N+4,K+N+3,Out);
        }
    }
}

// ---- Beds. Every stack of a site is cut from the same sequence of them.

struct FBed
{
    double Thick,Out;       // and how far it stands out of the face
    int Ore;
    double Grown;           // how readily something settles on its ledge
};
struct FBeds
{
    TArray<FBed> Pile;      // from the bottom
    TArray<FHue> Ores;
    FHue Cover;             // moss, or fallen leaves
    double Damp;            // how far the cover creeps up from the ground
    double Foot,DipX,DipY;  // where the pile starts, and its rise over the plan
    double Swell,Wave,Bearing,Phase;
    double Fine;            // how far apart the thin seams in a thick bed are
    bool Granite;           // the first of the ores has cracks instead of seams

    // How far the beds are lifted at one place. The folds are steeper on one
    // side than on the other, as if they had been pushed from there.
    double Shift(double X,double Y) const
    {
        const double A=Tau*(X*cos(Bearing*Deg)+Y*sin(Bearing*Deg))/Wave+Phase;
        return Foot+DipX*X+DipY*Y+Swell*(sin(A)+.24*sin(2.*A+.9));
    }
    // The pigment that the beds have at one point, for rock that is not part of
    // a stack.
    const FHue& At(V P) const
    {
        double Top=Shift(P.X,P.Y);
        for(const FBed& Bed:Pile)
        {
            Top+=Bed.Thick;
            if(P.Z<Top)return Ores[Bed.Ore];
        }
        return Ores[Pile.Last().Ore];
    }
};

// ---- Stacks.

struct FStack
{
    double X,Y,Yaw;         // the middle of its foot, and a bearing in degrees
    double Deep,Wide;       // half its size along that bearing and across it
    double Top;
    double Waist,Tuck;      // where it steps back and how far, or 0 for neither
    double LeanX,LeanY;     // how far the crown has moved off the foot
    double Ragged;          // 1 for a broken crown, near 0 for a level one

    V Mid(double Z) const {return V(X+LeanX*Z/Top,Y+LeanY*Z/Top,Z);}
    FQuat Turn() const {return FQuat(V::UpVector,Yaw*Deg);}
    // Slender stacks have shallower joints.
    double Scale() const {return FMath::Clamp(FMath::Min(Deep,Wide)/270.,.34,1.);}
    double Broken() const {return Ragged*FMath::Min(170.,.36*FMath::Min(Deep,Wide));}
    // The level that people stand on, halfway between its tallest and its lowest block.
    double Head() const {return Top-.45*Broken();}
    double Set(double Z) const {return Waist>0. && Z>Waist?Tuck:0.;}
    // Which of its faces looks into the site.
    int Fore() const {return Y>0.?3:1;}
    // Where a point of the foot plan is once the walls have stepped back by In. A
    // needle does that on every side. A broad stack stands in a crowd, and a step
    // behind it or beside it would be a pit. Nobody can climb out of one of those, so
    // it only steps back from the site.
    FVector2D Draw(FVector2D P,double In) const
    {
        if(FMath::Min(Deep,Wide)<200.)return FVector2D(P.X*(1.-In/Deep),P.Y*(1.-In/Wide));
        return FVector2D(P.X,P.Y*(1.-.5*In/Wide)+(Fore()==3?.5:-.5)*In);
    }
    FBox2D Plan(double In) const {return FBox2D(Draw(FVector2D(-Deep,-Wide),In),Draw(FVector2D(Deep,Wide),In));}
    // The art keeps its plan level and slides it over. A box that tilts by just as
    // much has the same sides. From and To cut a column out of it along its own X.
    void Block(FNightBuild& Kit,double Low,double High,double In,double From=-1.,double To=1.) const
    {
        const V Rise=V(LeanX,LeanY,Top).GetSafeNormal();
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Rise)*Turn();
        const FBox2D Base=Plan(In);
        const double Skin=6.*Scale(),Long=Base.GetExtent().X-Skin;
        Kit.Site.Block(Kit.At(Mid(.5*(Low+High))+Q.GetAxisX()*(.5*(From+To)*Long)+Q.GetAxisY()*Base.GetCenter().Y),
            V(.5*(To-From)*Long,Base.GetExtent().Y-Skin,.5*(High-Low)/Rise.Z),Kit.Turn(Q));
    }
};
// One upright edge on the face of a stack. Hand is -1 at the left of its block
// and 1 at the right of it. An open joint has no block and no hand. Nipped is for
// the blocks across a corner, which weather the most.
struct FRib
{
    FVector2D At,Out;
    int Block;
    double Hand;
    bool Nipped=false;
};

struct FMassif
{
    const FBeds& Beds;
    TArray<FStack> Stacks;
    uint32 Seed;
    int Front;              // how many of them are seen from close by

    // A stack can only step back between two beds. It does so on top of the last
    // one that has its middle below the waist, and this is how high that is.
    double Rest(int Id) const
    {
        const FStack& S=Stacks[Id];
        double Top=Beds.Shift(S.X,S.Y);
        for(const FBed& Bed:Beds.Pile)
        {
            if(Top+.5*Bed.Thick>S.Waist)break;
            Top+=Bed.Thick;
        }
        return Top;
    }
    // The same boxes on every machine. A step slopes with its bed and a box cannot,
    // so under a steep one the lower part stands in two or three columns. Each is as
    // high as the bed on the side that looks into the site, where people may land.
    void Raise(FNightBuild& Kit) const
    {
        for(int J=0;J<Stacks.Num();++J)
        {
            const FStack& S=Stacks[J];
            if(S.Waist<=0.){S.Block(Kit,-70.,S.Head(),0.);continue;}
            const int Side=S.Fore();
            const double Hand=Side==3?1.:-1.,Climb=FMath::Abs(Ledge(J,Side,1.).Z-Ledge(J,Side,-1.).Z);
            const int Parts=FMath::Clamp(FMath::CeilToInt32(Climb/155.),1,3);
            double Least=S.Top;
            for(int K=0;K<Parts;++K)
            {
                const double From=2.*K/Parts-1.,To=2.*(K+1)/Parts-1.,Step=Ledge(J,Side,.5*(From+To)*Hand).Z;
                S.Block(Kit,-70.,Step,0.,From,To);
                Least=FMath::Min(Least,Step);
            }
            S.Block(Kit,Least-60.,S.Head(),S.Tuck);
        }
    }

    // The faces of a stack count counterclockwise from its own +X. U runs from -1
    // to 1 along a face, the same way round.
    V Way(int Id,int Side) const {return Stacks[Id].Turn().RotateVector(Ray(Side*UE_DOUBLE_HALF_PI));}
    V Wall(int Id,int Side,double U,double Z,double Out=0.) const
    {
        const FStack& S=Stacks[Id];
        const V Face=Ray(Side*UE_DOUBLE_HALF_PI),Edge=Ray((Side+1)*UE_DOUBLE_HALF_PI);
        const FVector2D P=S.Draw(FVector2D(Face*(Side%2?S.Wide:S.Deep)+Edge*(U*(Side%2?S.Deep:S.Wide))),S.Set(Z));
        return S.Mid(Z)+S.Turn().RotateVector(V(P,0.)+Face*Out);
    }
    // On the step at the waist, which slopes with its bed. In is 0 at the brow and 1
    // against the upper wall. An edge keeps the lift of its foot all the way up.
    V Ledge(int Id,int Side,double U,double In=.5) const
    {
        const FStack& S=Stacks[Id];
        const V Foot=Wall(Id,Side,U,0.);
        V P=Wall(Id,Side,U,S.Waist,-In*S.Tuck);
        P.Z=Rest(Id)+Beds.Shift(Foot.X,Foot.Y)-Beds.Shift(S.X,S.Y);
        return P;
    }
    // On the crown, from its middle at 0 to its rim at 1. Anything that is planted
    // should keep well inside, because the blocks of the rim have all slumped.
    V Crest(int Id,double Bearing,double T) const
    {
        const FStack& S=Stacks[Id];
        const V Peak=S.Mid(S.Head());
        return Peak+(Skin(Id,Bearing,Peak.Z)-Peak)*T-Lift(8.+16.*T*T);
    }

    // A point on the plain face of a stack, on some bearing from its middle.
    V Skin(int Id,double Bearing,double Z,double Out=0.) const
    {
        const FStack& S=Stacks[Id];
        const V D=S.Turn().UnrotateVector(Ray(Bearing*Deg));
        const FBox2D Base=S.Plan(S.Set(Z));
        const double R=1./FMath::Max(D.X/(D.X>0.?Base.Max.X:Base.Min.X),D.Y/(D.Y>0.?Base.Max.Y:Base.Min.Y));
        return S.Mid(Z)+Ray(Bearing*Deg)*(R+Out);
    }
    // The other stacks that hide a point, deep enough for any joint of theirs. On a
    // steep fold one end of a ledge lies more than three metres below its waist.
    uint32 Under(int Self,V P) const
    {
        uint32 Bits=0;
        for(int J=0;J<Stacks.Num();++J)
        {
            const FStack& S=Stacks[J];
            if(J==Self || P.Z>S.Top-1.1*S.Broken()-30.)continue;
            const V Arm=P-S.Mid(P.Z);
            if(Arm.SizeSquared2D()>FMath::Square(S.Deep+S.Wide))continue;
            const FBox2D Core=S.Plan(S.Set(P.Z+360.)).ExpandBy(-122.*S.Scale());
            if(Core.IsInside(FVector2D(S.Turn().UnrotateVector(Arm))))Bits|=1u<<J;
        }
        return Bits;
    }

    // Up close a whole face would be bare. Thin seams run through every thick bed at
    // the same heights all over the site, so a fold can be followed by them as well.
    // Granite has none. It has cracked from the brow, and some of it still shows the
    // holes that it was split along. A face is given from its foot to its brow, and
    // each level of it from left to right. One that is broken on the way up has more
    // than two, and is a flat piece between any of them and the next.
    void Score(FEasel& Easel,TConstArrayView<FKnot> Face,int Row,uint32 Luck) const
    {
        const FBed& Bed=Beds.Pile[Row];
        const FHue& Ore=Beds.Ores[Bed.Ore];
        const int Brow=Face.Num()-2;
        const V Across=Face[1].At-Face[0].At,Climb=Face[Brow].At-Face[0].At,Out=(Across^Climb).GetSafeNormal();
        const double Wide=Across.Size(),Other=Face[Brow+1].At.Z-Face[1].At.Z,Tall=FMath::Min(Climb.Z,Other);
        if(Wide<70. || Tall<70. || Face[Brow].At.Z>1500.)return;
        // How far up the face one of its levels lies, from 0 to 1.
        auto Level=[&](int K){return (Face[K].At.Z-Face[0].At.Z)/Climb.Z;};
        // One point, so far below the brow. The colour of the wall shows through.
        auto Put=[&](double U,double Down,double Tone)
        {
            const double Up=1.-FMath::Clamp(Down/FMath::Lerp(Climb.Z,Other,U),0.,1.);
            int K=0;
            while(K+2<Brow && Up>Level(K+2))K+=2;
            const double T=(Up-Level(K))/(Level(K+2)-Level(K));
            const V P=FMath::Lerp(FMath::Lerp(Face[K].At,Face[K+1].At,U),FMath::Lerp(Face[K+2].At,Face[K+3].At,U),T);
            const C Wall=Blend(Blend(Face[K].Tint,Face[K+1].Tint,U),Blend(Face[K+2].Tint,Face[K+3].Tint,U),T);
            const V Lit=((Face[K+1].At-Face[K].At)^(Face[K+2].At-Face[K].At)).GetSafeNormal();
            return Easel.Put(P+Lit*2.2,Lit,Blend(Wall,Ore.At(Tone),.68));
        };

        const bool Bare=Beds.Granite && Bed.Ore==0;
        const int Count=Bare?0:FMath::Clamp(FMath::RoundToInt32(Bed.Thick/Beds.Fine)-1,0,3);
        for(int J=0;J<Count;++J)
        {
            const int Key=50000+Row*41+J*7;
            const double Down=Bed.Thick*(J+1.+Chance(Seed,Key,-.3,.3))/(Count+1.),Half=Chance(Seed,Key+1,1.3,3.5),Tone=Chance(Seed,Key+2)<.6?.12:.92;
            if(FMath::Max(Face[Brow].At.Z,Face[Brow+1].At.Z)-Down<4.)continue;
            // Some of them die out inside the block, on one side or the other.
            const double Ends=Chance(Luck,J*5);
            const double From=Ends<.2?Chance(Luck,J*5+1,.25,.6):.015,To=Ends>.8?Chance(Luck,J*5+2,.4,.75):.985;
            const double Near=Ends<.2?.3:Half,Far=Ends>.8?.3:Half;
            const int K=Put(From,Down+Near,Tone);
            Put(To,Down+Far,Tone);
            Put(To,Down-Far,Tone);
            Put(From,Down-Near,Tone);
            Easel.Face(K,K+1,K+2,Out);
            Easel.Face(K,K+2,K+3,Out);
        }
        if(Chance(Luck,30)<(Bare?.6:.25))
        {
            const double U=Chance(Luck,31,.2,.8),Slip=Chance(Luck,32,-.15,.15),Half=Chance(Luck,34,1.4,3.4)/Wide;
            // On a broken face it turns where the face does, and stops at the next
            // break below that.
            double Deep=Tall*Chance(Luck,33,.4,.85),Bend=.5*Deep;
            if(Brow>2 && Deep>Tall*(1.-Level(Brow-2)))Bend=Tall*(1.-Level(Brow-2));
            if(Brow>4)Deep=FMath::Min(Deep,Tall*(1.-Level(Brow-4)));
            const int K=Put(U-Half,0.,.04);
            Put(U+Half,0.,.04);
            Put(U+Slip+.7*Half,Bend,.04);
            Put(U+Slip-.7*Half,Bend,.04);
            Put(U+Slip*Chance(Luck,35,-.3,1.3),Deep,.04);
            Easel.Face(K,K+1,K+2,Out);
            Easel.Face(K,K+2,K+3,Out);
            Easel.Face(K+3,K+2,K+4,Out);
        }
        if(Bare && Wide>130. && Chance(Luck,40)<.22)
        {
            // Holes only run down the piece that hangs from the brow.
            const V Fall=Face[Brow-2].At-Face[Brow].At,Lit=(Fall^(Face[Brow-1].At-Face[Brow-2].At)).GetSafeNormal();
            Drills(Easel,FMath::Lerp(Face[Brow].At,Face[Brow+1].At,.07),FMath::Lerp(Face[Brow].At,Face[Brow+1].At,.93),Fall.GetSafeNormal(),Lit,31.,
                FMath::Min3(.5*Tall,190.,.95*Fall.Size()),Ore,Luck+3u);
        }
    }

    // One stack. Its plan is a box with nipped corners, split into blocks by
    // upright joints. A block keeps its own set through every bed, a few are
    // missing altogether, and hard beds stand out over soft ones. Three rows
    // draw each bed: its foot, the brow and a rubbed lip. The brow is left out of
    // the soft ones, where the bed above hides it, and of any that are far up.
    //
    // A pillar that stands alone shows every edge against the sky. One that ran on
    // straight for longer than the pillar is thick would look sawn, so there each
    // block gives way once or twice on its way up, at a height of its own. Returns
    // how many triangles went into those breaks.
    int Paint(FEasel& Easel,int Self,double Bay) const
    {
        const FStack& S=Stacks[Self];
        const uint32 Grain=Seed+uint32(Self)*7919u;
        const double Scale=S.Scale(),Girth=2.*FMath::Min(S.Deep,S.Wide);
        const bool Alone=Self<Front && Girth<400. && S.Ragged>.2;
        int Spent=0;
        const FQuat Turn=S.Turn();
        const int Last=Beds.Pile.Num()-1;

        double Nip[4];
        for(int J=0;J<4;++J)Nip[J]=FMath::Min(183.,FMath::Min(S.Deep,S.Wide)*Chance(Grain,J,.28,.76));
        const FVector2D Corners[]={
            FVector2D(S.Deep,Nip[3]-S.Wide),FVector2D(S.Deep,S.Wide-Nip[0]),FVector2D(S.Deep-Nip[0],S.Wide),FVector2D(Nip[1]-S.Deep,S.Wide),
            FVector2D(-S.Deep,S.Wide-Nip[1]),FVector2D(-S.Deep,Nip[2]-S.Wide),FVector2D(Nip[2]-S.Deep,-S.Wide),FVector2D(S.Deep-Nip[3],-S.Wide)};
        TArray<FRib> Ribs;
        int Blocks=0;
        for(int E=0;E<8;++E)
        {
            const FVector2D A=Corners[E],Run=Corners[(E+1)%8]-A;
            const double Long=Run.Size(),Gap=FMath::Min(8.,.12*Long)/Long;
            const FVector2D Out(Run.Y/Long,-Run.X/Long);
            const int Count=E%2?1:FMath::Clamp(FMath::RoundToInt32(Long/Bay),1,5);
            double From=0.;
            for(int J=0;J<Count;++J)
            {
                const double To=J+1==Count?1.:(J+1.+Chance(Grain,40+E*8+J,-.24,.24))/Count;
                Ribs.Add({A+Run*(From+Gap),Out,Blocks,-1.,E%2>0});
                Ribs.Add({A+Run*(To-Gap),Out,Blocks,1.,E%2>0});
                if(J+1<Count && Chance(Grain,110+E*8+J)<.55)Ribs.Add({A+Run*To,Out,INDEX_NONE,0.});
                ++Blocks;
                From=To;
            }
        }
        // What a step takes off one rib, along its own way out.
        auto Lost=[&](const FRib& Rib,double In){return Rib.Out|(Rib.At-S.Draw(Rib.At,In));};
        // Above a waist the plan is smaller. Far counts from the foot all the same, so
        // what the step has already taken off is given back here.
        auto Place=[&](const FRib& Rib,double Far,double Z,double In=0.)
        {
            const FVector2D P=S.Draw(Rib.At,In)+Rib.Out*(Far+Lost(Rib,In));
            // Undercuts and sloping ribs break the ruler-straight silhouette
            // of the joints. Adjacent rows (including overhanging moss) meet
            // on the same eroded edge. Keep the climb and walk surfaces level.
            const V WallPoint=S.Mid(Z)+Turn.RotateVector(V(P,0.));
            const double CrownWeight=Ease(440.,1750.,Z)*S.Ragged;
            const double Edge=(S.Wide+S.Deep)*.5;
            const double Corner=Ease(.42,.93,FMath::Min(FMath::Abs(Rib.At.X)/S.Deep,FMath::Abs(Rib.At.Y)/S.Wide));
            const double X=WallPoint.X,Y=WallPoint.Y;
            const double Cut=.61*sin(.0041*X-.0023*Y+.0033*Z)+.39*sin(.009*X+.005*Y+.0064*Z);
            const double Weather=.61*sin(.0037*Y+.0047*X-.005*Z)+.39*sin(.013*Y-.0019*X+.009*Z);
            const double Flake=(13.+19.*CrownWeight)*Cut+(12.+18.*Corner)*Weather;
            const double Round=Corner*(.137*Edge+30.*CrownWeight)*(.89-.31*Cut);
            const double Bow=CrownWeight*Ease(.58,1.,Z/S.Top)*Edge*.133;
            const FVector2D Erode=Rib.Out*(Flake*Scale)-P.GetSafeNormal()*(Round+Bow);
            return WallPoint+Turn.RotateVector(V(Erode,0.));
        };

        const int N=Ribs.Num();
        constexpr double Never=1.e9;
        const double Core=Beds.Shift(S.X,S.Y);
        TArray<double> Shift,Crown,Held,Floor;
        for(const FRib& Rib:Ribs)
        {
            const V P=Place(Rib,0.,0.);
            const double Fold=48.*sin(P.X*.0045+P.Y*.0036)+26.*sin(P.X*.0089-P.Y*.0091);
            Shift.Add(Beds.Shift(P.X,P.Y)+Scale*Fold);
            Crown.Add(S.Top-S.Broken()*(Rib.Block==INDEX_NONE?1.1:Chance(Grain,200+Rib.Block)));
            Held.Add(Never);
        }
        double Sum=0.;
        for(const FBed& Bed:Beds.Pile){Floor.Add(Sum);Sum+=Bed.Thick;}

        // How far one bed stands off the plan at one rib.
        auto Step=[&](int Row){return S.Set(Floor[Row]+Core+.5*Beds.Pile[Row].Thick);};
        auto Set=[&](int R,int Row)
        {
            const FRib& Rib=Ribs[R];
            double Far=Beds.Pile[Row].Out;
            if(Rib.Block==INDEX_NONE)Far-=Chance(Grain,300+R,46.,76.);
            else
            {
                const int Key=400+Rib.Block*97;
                Far+=Chance(Grain,Key,-33.,24.)+Chance(Grain,Key+Row*5+1,-23.,23.)+Rib.Hand*Chance(Grain,Key+2,-19.,19.);
                if(Row>0 && Chance(Grain,Key+Row*5+3)<.1)Far-=Chance(Grain,Key+Row*5+4,36.,62.);
            }
            return Far*Scale-Lost(Rib,Step(Row));
        };

        FSheet Rock,Moss;
        int Below=INDEX_NONE;
        auto Stitch=[&](int Low,int High)
        {
            for(int R=0;R<N;++R)Rock.Quad(Low+R,Low+(R+1)%N,High+(R+1)%N,High+R);
        };
        // Breaks the blocks between the foot of a bed and its brow, wherever all of them
        // stand clear for long enough. They only ever lose rock by it, so the outline
        // stays inside the one it had. Both edges of a block give way at the same height,
        // which leaves its face in flat pieces. Returns how many breaks there are.
        auto Shatter=[&](int Row,int Foot,int Brow)
        {
            double Tall=Never;
            for(int R=0;R<N;++R)
            {
                const double High=Rock.Knots[Brow+R].At.Z;
                Tall=FMath::Min(Tall,High<Crown[R]?High-FMath::Max(0.,Rock.Knots[Foot+R].At.Z):0.);
            }
            const int Breaks=FMath::Clamp(FMath::FloorToInt32(Tall/Girth),0,2);
            for(int J=1;J<=Breaks;++J)
            {
                const int First=Rock.Knots.Num();
                for(int R=0;R<N;++R)
                {
                    const FRib& Rib=Ribs[R];
                    const FKnot Low=Rock.Knots[Foot+R],High=Rock.Knots[Brow+R];
                    const int Key=60000+((Rib.Block+1)*40+Row)*8+J*3;
                    const double T=(J+Chance(Grain,Key,-.3,.3))/(Breaks+1.),Slant=1.+.3*Rib.Hand*Chance(Grain,Key+2,-1.,1.);
                    const double Bite=Chance(Grain,Key+1,.02,Rib.Nipped?.16:.1)*Slant;
                    const V P=FMath::Lerp(Low.At,High.At,T)-Turn.RotateVector(V(Rib.Out,0.))*(.5*Girth*Bite);
                    Rock.Knot(P,Dim(Blend(Low.Tint,High.Tint,T),1.12-1.6*Bite),.88,0.,Under(Self,P));
                }
                Stitch(J==1?Foot:First-N,First);
            }
            Spent+=2*N*Breaks;
            return Breaks;
        };
        for(int K=0;K<=Last;++K)
        {
            const FBed& Bed=Beds.Pile[K];
            bool Above=false,Shows=false;
            for(int R=0;R<N;++R)
            {
                Above=Above || Floor[K]+Bed.Thick+Shift[R]>-10.;
                Shows=Shows || Floor[K]+Shift[R]<Crown[R];
            }
            if(!Above)continue;
            if(!Shows)break;
            const double Soft=FMath::Min(15.,.22*Bed.Thick)*FMath::Max(Scale,.6),In=Step(K);
            const FHue& Ore=Beds.Ores[Bed.Ore];
            const bool Full=Bed.Out>=-9. && Floor[K]+Core<1800.;
            int Breaks=0;
            for(int Row=0;Row<3;++Row)
            {
                if(Row==1 && !Full)continue;
                const int First=Rock.Knots.Num();
                for(int R=0;R<N;++R)
                {
                    const bool Open=Ribs[R].Block==INDEX_NONE;
                    const double Far=Set(R,K);
                    const double Z=FMath::Clamp(Floor[K]+Shift[R]+(Row==0?0.:Row==1?Bed.Thick-Soft:Bed.Thick),-40.,Crown[R]);
                    double Off=Row==0?Far-5.*Scale:Row==1?Far:Far-.9*Soft;
                    Off+=20.*Scale*FMath::Square(1.-FMath::Clamp(Z/210.,0.,1.));
                    // A block that has reached its crown stays as it is while
                    // the beds of a taller neighbour go on past it.
                    if(Held[R]<Never)Off=Held[R];
                    else if(Z>=Crown[R])Held[R]=Off;

                    const int Key=2000+(Open?R+500:Ribs[R].Block)*131+K;
                    double Tone=(Row==0?.3:Row==1?.5:.76)+Chance(Grain,Key,-.115,.115)+.057*Z/3200.-(Open?.24:0.);
                    Tone*=.58+.42*Ease(-10.,180.,Z);
                    // Ledges are green, and it runs down a little over the brow.
                    double Lush=0.;
                    if(Row>0 && K<Last)Lush=Bed.Grown*Ease(7.,38.,Far-Set(R,K+1))*(Row==2?.95:.4*Chance(Grain,Key+9000));
                    if(Row==0 && K>0)Lush=Beds.Pile[K-1].Grown*Ease(7.,38.,Set(R,K-1)-Far);
                    Lush=FMath::Max(Lush,Beds.Damp*(1.-Ease(40.,560.,Z))*Chance(Grain,Key+Row*7000+15000,.1,1.));
                    const V P=Place(Ribs[R],Off,Z,In);
                    // Ochre and chlorite stain adjacent beds. A vein can
                    // pinch out altogether instead of reading as a stripe.
                    const double Deposit=.53+.39*sin(P.X*.0037-P.Y*.0026+.0022*Z)+.24*sin(.004*P.Y+.007*P.X-.0063*Z);
                    const int Host=Bed.Ore==0?0:Beds.Granite?2:0;
                    const double Vein=Ease(.04,.82,Deposit);
                    const double Tint=Tone*(.9+.1*Vein);
                    const C Pigment=Blend(Beds.Ores[Host].At(Tint),Ore.At(Tint),.1+.9*Vein);
                    // Weather has polished whatever stands out, and left the clefts rough.
                    Rock.Knot(P,Blend(Pigment,Beds.Cover.At(.24+.6*Tone),Lush*FMath::Clamp(Deposit+.22,.08,.94)),Open?.92:Row==2?.85:Row==1?.88:.9,0.,Under(Self,P));
                }
                if(Row==1 && Alone)Breaks=Shatter(K,Below,First);
                if(Below!=INDEX_NONE)Stitch(Breaks>0 && Row==1?First+Breaks*N:Below,First);
                Below=First;
            }
            // The rows of this bed are its foot, the brow, any breaks between the two and
            // the lip.
            if(Full && Self<Front)for(int R=0;R+1<N;++R)
            {
                if(Ribs[R].Hand>=0.)continue;
                const int Brow=Below-(1+Breaks)*N;
                TArray<FKnot,TInlineAllocator<8>> Face;
                uint32 Sunk=~0u;
                for(int J=0;J<2*(Breaks+2);++J)
                {
                    // From the foot over the breaks to the brow, left and right by turns.
                    const int Up=J/2;
                    const FKnot& Knot=Rock.Knots[(Up==0?Brow-N:Up>Breaks?Brow:Brow+Up*N)+R+J%2];
                    Face.Add(Knot);
                    Sunk&=Knot.Sunk;
                }
                if(!Sunk)Score(Easel,Face,K,Grain+uint32(Ribs[R].Block*61+K)*2654435761u);
            }

            // Where a ledge is wide enough, its cover hangs over the edge in one
            // fold for each block. The hem never comes down level.
            for(int R=0;R+1<N && K<Last;++R)
            {
                if(Ribs[R].Hand>=0.)continue;
                const int Key=30000+Ribs[R].Block*173+K*11;
                const double Rim=Floor[K]+Bed.Thick,Shelf=.5*(Set(R,K)+Set(R+1,K)-Set(R,K+1)-Set(R+1,K+1));
                if(Shelf<11. || Rim+FMath::Min(Shift[R],Shift[R+1])<70. || Chance(Grain,Key)>Bed.Grown ||
                   Rim+FMath::Max(Shift[R],Shift[R+1])>FMath::Min(Crown[R],Crown[R+1])-12.)continue;
                constexpr int Folds=4;
                const int First=Moss.Knots.Num();
                for(int Row=0;Row<3;++Row)for(int J=0;J<Folds;++J)
                {
                    const double T=J/(Folds-1.);
                    const bool End=J==0 || J==Folds-1;
                    const double Drip=FMath::Min(.74*Bed.Thick,Chance(Grain,Key+J+1,34.,124.))*(End?.34:1.);
                    const double Far=FMath::Lerp(Set(R,K),Set(R+1,K),T);
                    const double Z=Rim+FMath::Lerp(Shift[R],Shift[R+1],T);
                    const FRib Rib{Ribs[R].At+(Ribs[R+1].At-Ribs[R].At)*T,Ribs[R].Out,Ribs[R].Block,0.};
                    const V P=Row==0?Place(Rib,Far+6.,Z-Soft-Drip,In):Row==1?Place(Rib,Far+7.,Z-.4*Soft,In):Place(Rib,Far-FMath::Min(Shelf,34.),Z+5.,In);
                    const double Tone=(Row==0?.2:Row==1?.58:.76)+Chance(Grain,Key+J+7,-.07,.07);
                    Moss.Knot(P,Beds.Cover.At(Tone),.94,0.,Under(Self,P));
                }
                for(int Row=0;Row<2;++Row)for(int J=0;J+1<Folds;++J)
                {
                    const int A=First+Row*Folds+J;
                    Moss.Quad(A,A+1,A+1+Folds,A+Folds);
                }
            }
        }

        // The crown closes over in two rings and a tip. Only its rim is broken. All
        // the rest keeps to the level of the box, because people will land on it.
        if(Below==INDEX_NONE)return 0;
        const V Peak=S.Mid(S.Head());
        for(int Ring=0;Ring<2;++Ring)
        {
            const int First=Rock.Knots.Num();
            for(int R=0;R<N;++R)
            {
                const V Rim=Rock.Knots[Below+(Ring?R-N:R)].At;
                V P=FMath::Lerp(Rim,Peak,Ring?.62:.22);
                P.Z=FMath::Lerp(Rim.Z,Peak.Z,Ring?1.:.78)+Chance(Grain,40000+Ring*300+R,-8.,10.)*FMath::Min(1.,S.Ragged+.2);
                const double Tone=Ring?.66:.56;
                Rock.Knot(P,Beds.Cover.At(Tone+Chance(Grain,41000+Ring*300+R,-.09,.09)),.94,0.,Under(Self,P));
            }
            Stitch(Below,First);
            Below=First;
        }
        const int Tip=Rock.Knot(Peak,Beds.Cover.At(.72),.94,0.,Under(Self,Peak));
        for(int R=0;R<N;++R)Rock.Tri(Below+R,Below+(R+1)%N,Tip);
        Easel.Lay(Rock,.875);
        Easel.Lay(Moss,.3);
        return Spent;
    }
    // All of them, with an allowance of triangles. Should the joints stand too close
    // together for it, they are set further apart and the rock is cut once more. The
    // breaks in the pillars come on top of it. A few of those must not move every
    // joint of the site.
    void Dress(FEasel& Easel,double Bay,int Most) const
    {
        FMesh& M=Easel.M;
        const int Points=M.P.Num(),Corners=M.I.Num();
        constexpr int Tries=8;
        for(int Try=1;Try<=Tries;++Try,Bay*=1.12)
        {
            int Spent=0;
            for(int J=0;J<Stacks.Num();++J)Spent+=Paint(Easel,J,J<Front?Bay:1.4*Bay);
            if(M.I.Num()-Corners<=3*(Most+Spent) || Try==Tries)return;
            M.P.SetNum(Points);
            M.N.SetNum(Points);
            M.Colors.SetNum(Points);
            M.UV.SetNum(Points);
            M.I.SetNum(Corners);
        }
    }
};

// ---- Things that grow.

// Three lobes fanned from a dark heel. In a cloth section Near and Far are the
// sway at the heel and at the tip, and on rock they are plain roughness.
static void Leaf(FEasel& E,V Heel,V Run,V Sky,double Wide,C Low,C High,double Near=.88,double Far=.88)
{
    const V Side=(Sky^Run).GetSafeNormal()*Wide,Up=(Run^Side).GetSafeNormal();
    const C Mid=Blend(Low,High,.55);
    const int K=E.Put(Heel,Up,Low,Near);
    if(Wide<21. && Run.SizeSquared()<2100.)
    {
        E.Put(Heel+Run*.46-Side,Up,Mid,Far);
        E.Put(Heel+Run,Up,High,Far);
        E.Put(Heel+Run*.54+Side,Up,Mid,Far);
        E.Face(K,K+1,K+2,Up);
        E.Face(K,K+2,K+3,Up);
        return;
    }
    E.Put(Heel+Run*.5-Side,Up,High,Far);
    E.Put(Heel+Run*.56-Side*.3,Up,Mid,Far);
    E.Put(Heel+Run,Up,High,Far);
    E.Put(Heel+Run*.56+Side*.3,Up,Mid,Far);
    E.Put(Heel+Run*.5+Side,Up,High,Far);
    for(int J=1;J<5;++J)E.Face(K,K+J,K+J+1,Up);
}
// A flat cushion of needles with a ragged rim.
static void Pad(FEasel& E,V At,V Size,double Yaw,const FHue& Needle,uint32 Seed,double Shade)
{
    static constexpr double Reach[]={0.,1.,.64,0.},Rise[]={-.2,0.,.66,1.},Tone[]={.08,.46,.7,.88};
    constexpr int Cols=10;
    const FQuat Q=Pose(Yaw);
    E.Loft(4,Cols,true,true,.35,
        [&](int R,int J)
        {
            const double A=Tau*J/Cols,Rim=R==1?(J%2?.82:1.14):1.;
            const double Far=Reach[R]*Rim*Chance(Seed,R*20+J,.88,1.1),Dip=R==1?Chance(Seed,60+J,-.24,.08):0.;
            return At+Q.RotateVector(V(cos(A)*Far*Size.X,sin(A)*Far*Size.Y,(Rise[R]+Dip)*Size.Z));
        },
        [&](int R,int J,V){return FCoat(Needle.At(Tone[R]+Shade+Chance(Seed,90+R*20+J,-.08,.08)),.88f);});
}
// A mountain pine. The wind bent it once and it has grown level ever since.
static void Pine(FEasel& E,V Foot,double Tall,double Lean,double Yaw,uint32 Seed)
{
    const FHue Needle(0x143c44,0x1f6a50,0x55a04c,0xc2dc70,.012f);
    const C Groove=Hue(0x3a2434),Ridge=Hue(0xa8674c);
    const V Way=Ray(Yaw),Aside=Ray(Yaw+UE_DOUBLE_HALF_PI);
    const V Knee=Foot-Way*(Lean*.22)+Lift(Tall*.5),Head=Foot+Way*Lean+Lift(Tall);
    auto Stem=[&](double T){return Arc(Foot-Lift(34.),Knee,Head,T)+Aside*(Tall*.035*sin(6.*T+Seed%5));};
    auto Bark=[&](int R,int J){return FCoat(Blend(Groove,Ridge,.14+.52*Chance(Seed,300+R*9+J)),.9f);};
    TArray<FRing,TInlineAllocator<8>> Rings;
    for(int J=0;J<=5;++J)Rings.Add({Stem(J/5.),Tall*(J==0?.078:FMath::Lerp(.05,.014,J/5.))});
    E.Tube(Rings,6,.2,Bark);
    // Most limbs reach downwind. Two short ones hold the balance behind.
    struct FLimb{double From,Turn,Reach,Size;};
    static constexpr FLimb Limbs[]={{.46,.35,.5,.3},{.56,-1.5,.3,.2},{.62,-.3,.56,.27},{.72,2.4,.26,.19},{.78,.8,.34,.22},{.86,-.75,.3,.2}};
    for(int J=0;J<UE_ARRAY_COUNT(Limbs);++J)
    {
        const FLimb& Limb=Limbs[J];
        const double Turn=Yaw+Limb.Turn+Chance(Seed,20+J,-.25,.25),Reach=Tall*Limb.Reach*Chance(Seed,30+J,.86,1.16);
        const V Root=Stem(Limb.From),Tip=Root+Ray(Turn)*Reach+Lift(Tall*Chance(Seed,40+J,.0,.07));
        const FRing Arm[]={{Root,Tall*.02},{Arc(Root,Root+Ray(Turn)*(Reach*.5)+Lift(Tall*.09),Tip,.55),Tall*.014},{Tip,Tall*.008}};
        E.Tube(Arm,4,.2,Bark);
        const double Size=Tall*Limb.Size*Chance(Seed,50+J,.9,1.15);
        Pad(E,Tip-Ray(Turn)*(Size*.2),V(Size,Size*.72,Size*.36),Turn,Needle,Seed+J*31u,-.04+.12*Limb.From);
    }
    Pad(E,Head-Lift(Tall*.03),V(Tall*.25,Tall*.19,Tall*.12),Yaw,Needle,Seed+401u,.1);
}

// A billow of maple. Its hem is scalloped, and single leaves stand off its skin.
static void Billow(FEasel& E,V At,V Size,double Yaw,const FHue& Tint,uint32 Seed,double Shade,int Leaves)
{
    static constexpr double Reach[]={0.,.78,1.,.64,0.},Rise[]={-.58,-.4,.1,.76,1.},Tone[]={.12,.26,.5,.7,.84};
    const int Cols=Size.X>160.?8:6;
    const FQuat Q=Pose(Yaw);
    E.Loft(5,Cols,true,true,.3,
        [&](int R,int J)
        {
            const double A=Tau*(J+.5*(R%2))/Cols,Far=Reach[R]*Chance(Seed,R*20+J,.84,1.14);
            const double Hem=R==1?Chance(Seed,70+J,-.22,.1):0.;
            return At+Q.RotateVector(V(cos(A)*Far*Size.X,sin(A)*Far*Size.Y,(Rise[R]+Hem)*Size.Z));
        },
        [&](int R,int J,V){return FCoat(Tint.At(Tone[R]+Shade+Chance(Seed,90+R*20+J,-.09,.09)),.88f);});
    for(int J=0;J<Leaves;++J)
    {
        const double Fall=acos(1.-1.5*(J+Chance(Seed,200+J))/Leaves),A=J*2.39996+Chance(Seed,199)*Tau;
        const V Way(cos(A)*sin(Fall),sin(A)*sin(Fall),cos(Fall)),Sky=Q.RotateVector((Way/Size).GetSafeNormal());
        const V Seat=At+Q.RotateVector(Way*Size*V(1.,1.,Way.Z<0.?.5:1.)*.95);
        const V Down=(V(0,0,-1)+Sky*Sky.Z+Sky*.45).GetSafeNormal();
        const double Long=.26*Size.X*Chance(Seed,230+J,.8,1.25),Light=.42+.3*Way.Z+Shade+Chance(Seed,260+J,-.1,.14);
        Leaf(E,Seat,Down*Long,Sky,Long*.52,Tint.At(Light-.16),Tint.At(Light+.2));
    }
}
// A strand of leaves over an edge. It belongs in a cloth section, where the free
// end moves most.
static void Spray(FEasel& E,V Top,V Out,double Long,int Leaves,const FHue& Tint,double Size,uint32 Seed)
{
    const V Aside=V::UpVector^Out;
    auto Run=[&](double T)
    {
        return Top+Out*(Long*.16*sin(UE_DOUBLE_HALF_PI*FMath::Min(1.,2.4*T)))+Aside*(Long*.05*sin(5.*T+Seed%6))-Lift(Long*T);
    };
    const C Cord=Dim(Tint.Dusk,.8);
    constexpr int Links=4;
    const int First=E.M.P.Num();
    for(int J=0;J<=Links;++J)
    {
        const double T=double(J)/Links;
        for(double S:{-1.,1.})E.Put(Run(T)+Aside*(S*1.6),Out,Cord,.42*T);
        if(J==0)continue;
        const int K=First+2*J-2;
        E.Face(K,K+1,K+3,Out);
        E.Face(K,K+3,K+2,Out);
    }
    for(int J=0;J<Leaves;++J)
    {
        const double T=(J+Chance(Seed,J,.3,1.))/Leaves,Hand=J%2?1.:-1.,Wide=Size*Chance(Seed,40+J,.75,1.2)*(1.-.35*T);
        const V Down=(V(0,0,-1.)+Aside*(Hand*Chance(Seed,80+J,.35,.95))+Out*.3).GetSafeNormal();
        const double Tone=.42+.24*T+Chance(Seed,120+J,-.1,.16);
        Leaf(E,Run(T),Down*Wide,(Out+Lift(.5)).GetSafeNormal(),Wide*.5,Tint.At(Tone-.16),Tint.At(Tone+.14),.42*T,.42*T+.06);
    }
}
// Fronds that arch out of a cleft. Size is the length of the longest.
static void Fern(FEasel& E,V At,double Size,int Fronds,const FHue& Tint,uint32 Seed)
{
    for(int J=0;J<Fronds;++J)
    {
        const double A=Tau*(J+Chance(Seed,J,-.3,.3))/Fronds,Long=Size*Chance(Seed,20+J,.68,1.);
        const V Out=Ray(A),Side=Ray(A+UE_DOUBLE_HALF_PI)*(Long*.17);
        const V Belly=At+Out*(Long*.5)+Lift(Long*Chance(Seed,40+J,.3,.52)),Tip=At+Out*Long+Lift(Long*Chance(Seed,60+J,-.02,.22));
        const C Low=Tint.At(.22),Mid=Tint.At(Chance(Seed,80+J,.46,.68)),High=Tint.At(Chance(Seed,100+J,.72,.95));
        const V Up=(Lift(1.)-Out*.3).GetSafeNormal(),Fore=(Lift(1.)+Out*.5).GetSafeNormal();
        const int K=E.Put(At,Up,Low);
        E.Put(Belly-Side-Lift(Long*.05),Up,High);
        E.Put(Belly,Up,Mid);
        E.Put(Belly+Side-Lift(Long*.05),Up,High);
        E.Put(Tip,Fore,High);
        E.Face(K,K+1,K+2,V::UpVector);
        E.Face(K,K+2,K+3,V::UpVector);
        E.Face(K+1,K+4,K+2,V::UpVector);
        E.Face(K+2,K+4,K+3,V::UpVector);
    }
}
static void Tuft(FEasel& E,V At,double Size,int Blades,const FHue& Tint,uint32 Seed)
{
    for(int J=0;J<Blades;++J)
    {
        const double A=Tau*Chance(Seed,J),Long=Size*Chance(Seed,20+J,.6,1.);
        const V Out=Ray(A),Side=Ray(A+UE_DOUBLE_HALF_PI)*(Size*.05),Foot=At+Out*(Size*.12*Chance(Seed,40+J));
        const V Up=(Out*.4+Lift(1.)).GetSafeNormal();
        const int K=E.Put(Foot-Side,Up,Tint.At(.2));
        E.Put(Foot+Side,Up,Tint.At(.26));
        E.Put(Foot+Out*(Long*Chance(Seed,60+J,.2,.6))+Lift(Long),Up,Tint.At(Chance(Seed,80+J,.6,.95)));
        E.Face(K,K+1,K+2,Up);
    }
}

// ---- Loose rock.

// A broken stone with no two sides square to each other.
static FStone Rubble(V At,V Size,FQuat Turn,uint32 Seed)
{
    FStone Block(At,Size,Turn);
    // A cut lies somewhere between the egg inside the box, at 0, and the corners of
    // the box, at 1. A stone that only met those corners would bulge far out of its
    // long sides and stand much taller than the collider that it is drawn around.
    auto Saw=[&](V Way,double Loose,double Slip)
    {
        const V D=Way.GetSafeNormal();
        Block.Cut(D,(1.-Loose)*((D*Size).Size()-(D.GetAbs()|Size))+Slip*Size.GetMin());
    };
    for(int J=0;J<8;++J)
        Saw(Ray(Tau*(J+Chance(Seed,J,-.28,.28))/8.,Chance(Seed,10+J,-.08,.3)),.5,Chance(Seed,20+J,-.12,.03));
    // A top that is not quite level, and two broken shoulders below it.
    Saw(V(Chance(Seed,30,-.16,.16),Chance(Seed,31,-.16,.16),1.),0.,0.);
    Saw(V(Chance(Seed,34,.5,1.2),Chance(Seed,35,-.6,.6),1.),.3,Chance(Seed,36,-.1,.04));
    Saw(V(-Chance(Seed,32,.4,1.),Chance(Seed,33,-.6,.6),1.),.3,Chance(Seed,37,-.1,.04));
    Saw(V(0,0,-1),0.,0.);
    return Block;
}
// A stone that stops people. Its box is the core, a little smaller all round.
struct FBoulder
{
    V At,Size;
    double Yaw,Dip;
    void Raise(FNightBuild& Kit) const {Kit.Site.Block(Kit.At(At),Size*.9,Kit.Turn(Pose(Yaw,Dip)));}
    void Paint(FEasel& E,const FHue& Ore,uint32 Seed,double Shift=0.) const
    {
        if(Size.GetMax()<235.)
        {
            E.Hew(Rubble(At,Size,Pose(Yaw,Dip),Seed),Ore,FMath::Clamp(.12*Size.GetMin(),4.,11.),Seed,Shift);
            return;
        }
        // Substantial rocks present one shear face towards the cliff and
        // a series of broken planes to the weather. The high point sits
        // directly over the walkable top of the tilted collision hull.
        const FQuat Q=Pose(Yaw,Dip);
        constexpr int Count=11;
        static constexpr double Reach[]={1.23,1.075,1.01,.905,.65,0.};
        static constexpr double High[]={-1.2,-.42,.15,.63,.86,.9};
        static constexpr double Tone[]={.22,.31,.39,.47,.55,.64};
        const double Fault=Chance(Seed,232,0.,Tau);
        E.Loft(6,Count,true,true,.917,
            [&](int R,int J)
            {
                const double Angle=Tau*(J+Chance(Seed,20+J,-.31,.31)+.11*(R%2))/Count;
                const double T=Chance(Seed,40+J,.92,1.08)+Chance(Seed,60+R*13+J,-.047,.047);
                const double Z=High[R]+(R==5?0.:Chance(Seed,160+R*13+J,-.12,.1)*FMath::Min(1.,370./Size.Z));
                const V Run=Ray(Angle),Cleft=Ray(Fault)*(.094*Z);
                const V Local=(Run*(Reach[R]*T)+Cleft+Lift(Z))*Size;
                const V World=At+Q.RotateVector(Local);
                return R?World:V(World.X,World.Y,-56.);
            },
            [&](int R,int J,V P)
            {
                const double T=Tone[R]+Chance(Seed,250+J,-.07,.09)+Shift;
                const C Rock=Ore.At(T+Chance(Seed,287+R*13+J,-.06,.06));
                const C Streak=Blend(Rock,Hue(0x99af67),.31);
                const double Water=Ease(.14,.78,sin(.009*P.X+.004*P.Y+.003*P.Z));
                return FCoat(Blend(Rock,Streak,Water*Ease(.11,.84,(P.Z-At.Z)/Size.Z)),.9f);
            });
        // Small splinters break the joint at ground level without introducing
        // invisible blockers in front of the climbable faces.
        for(int J=0;J<3;++J)
        {
            const double Angle=Tau*(J+Chance(Seed,360+J))/3.;
            const V Around=Pose(Yaw).RotateVector(Ray(Angle)*Size);
            const V Foot=V(At.X,At.Y,-1.)+Around*1.04;
            const double Span=Chance(Seed,370+J,34.,91.);
            const double H=Chance(Seed,380+J,31.,66.);
            E.Loft(3,5,true,true,.93,
                [&](int I,int L)
                {
                    if(I==2)return Foot+Lift(H)-Around*.125;
                    return Foot+Ray(Angle+Tau*L/5.)*(Span*(I?.67:1.))+Lift(I?H*Chance(Seed,410+J*5+L,.14,.79):-11.);
                },[&](int R,int,V){return FCoat(Ore.At(.2+.21*R),.902f);});
        }
    }
};
// A shard, the small change at the foot of any cliff.
static void Chip(FEasel& E,V At,V Size,double Yaw,const FHue& Ore,uint32 Seed)
{
    static constexpr double Reach[]={1.,.8,0.},Rise[]={-.35,.42,1.},Tone[]={.2,.5,.74};
    constexpr int Cols=5;
    const FQuat Q=Pose(Yaw);
    E.Loft(3,Cols,true,true,.93,
        [&](int R,int J)
        {
            const double A=Tau*(J+Chance(Seed,J,-.25,.25))/Cols,Far=Reach[R]*Chance(Seed,10+R*6+J,.72,1.2);
            const V Slip=R==2?V(.3,-.15,0.):V::ZeroVector;
            return At+Q.RotateVector((Ray(A)*Far+Slip+Lift(Rise[R]+(R==1?Chance(Seed,30+J,-.2,.2):0.)))*Size);
        },
        [&](int R,int J,V){return FCoat(Ore.At(Tone[R]+Chance(Seed,40+R*6+J,-.1,.1)),.9f);});
}
// Scree heaped along the foot of a wall, from A to B and highest at the rock.
static void Talus(FEasel& E,V A,V B,V Out,double Rise,double Reach,const FHue& Ore,const FHue& Cover,uint32 Seed)
{
    if(((B-A)|(V::UpVector^Out))<0.)Swap(A,B);
    constexpr int Cols=9;
    E.Loft(4,Cols,false,false,.86,
        [&](int R,int J)
        {
            const double T=J/(Cols-1.),Full=FMath::Sqrt(sin(UE_DOUBLE_PI*FMath::Clamp(T,.03,.97))),K=R/3.;
            const double Slide=T+(R>0 && R<3?Chance(Seed,60+R*20+J,-.05,.05):0.);
            const double Far=Reach*Full*(1.-K)*Chance(Seed,R*20+J,.76,1.24)-26.*K;
            return FMath::Lerp(A,B,Slide)+Out*Far+Lift(R==0?-4.:Rise*Full*(K*K+Chance(Seed,140+R*20+J,-.14,.16)));
        },
        [&](int R,int J,V)
        {
            const double Tone=.24+.14*R+Chance(Seed,220+R*20+J,-.13,.13);
            return FCoat(Blend(Ore.At(Tone),Cover.At(Tone+.1),Chance(Seed,300+R*20+J)*(R==0?1.:.7)),.93f);
        });
}

// ---- Bridges and ways up.

// Rock that was left hanging when everything under it had come down. The beds go
// straight through it.
struct FArch
{
    V From,Pull,To;         // a curve, and the point that it leans towards
    double Wide,Slim;       // half its width at the feet and at the thinnest part
    double Deep,Thin;       // and half its depth

    V Mid(double T) const {return Arc(From,Pull,To,T);}
    static double Spent(double T){return FMath::Pow(FMath::Max(0.,sin(UE_DOUBLE_PI*T)),.7);}
    void Raise(FNightBuild& Kit) const
    {
        constexpr int Parts=5;
        for(int J=0;J<Parts;++J)
        {
            const V A=Mid(double(J)/Parts),B=Mid((J+1.)/Parts);
            const double K=Spent((J+.5)/Parts);
            Kit.Site.Block(Kit.At((A+B)*.5),
                V(.5*(B-A).Size()+12.,.9*FMath::Lerp(Wide,Slim,K),.92*FMath::Lerp(Deep,Thin,K)),Kit.Turn(Along(B-A)));
        }
    }
    // Across the span and up from it, at one place along the curve.
    void Frame(double T,V& Side,V& Top) const
    {
        const V Run=(Mid(T+.02)-Mid(T-.02)).GetSafeNormal();
        Side=(V::UpVector^Run).GetSafeNormal();
        Top=Run^Side;
    }
    // Somewhere on its lower edge, for whatever hangs there.
    V Eave(double T,double Hand) const
    {
        V Side,Top;
        Frame(T,Side,Top);
        const double K=Spent(T);
        return Mid(T)+Side*(Hand*.94*FMath::Lerp(Wide,Slim,K))-Top*(.3*FMath::Lerp(Deep,Thin,K));
    }
    void Paint(FEasel& E,const FBeds& Beds,uint32 Seed) const
    {
        constexpr int Blocks=7,Cols=12,Rings=4*Blocks-1;
        // Where the joints cross it. None of them is square. Each leans one way or the
        // other, and turns about the walk on top, which stays as it was.
        auto Joint=[&](int K,int J)
        {
            if(K==0 || K==Blocks)return double(K)/Blocks;
            const double A=Tau*J/Cols,Low=1.-sin(A);
            return (K+Chance(Seed,K,-.24,.24))/Blocks
                +Low*(Chance(Seed,2600+K,-.009,.009)+cos(A)*Chance(Seed,2620+K,-.004,.004)+Chance(Seed,2640+K*Cols+J,-.0015,.0015));
        };
        // One long edge of a block, at either end of it or in the open joint after it.
        auto Skin=[&](int Block,int Part,int J)
        {
            const double T=Part==0?Joint(Block,J)+.005:Joint(Block+1,J)-(Part==1?.011:.003);
            const double K=Spent(T),A=Tau*J/Cols,X=cos(A),Y=sin(A);
            V Side,Top;
            Frame(T,Side,Top);
            const int Key=20+Block*40;
            double Swell=Chance(Seed,Key+J,.9,1.07)+Chance(Seed,700+(3*Block+Part)*20+J,-.025,.025);
            if(Part==2)Swell*=.84;
            return Mid(T)+Side*(FMath::Lerp(Wide,Slim,K)*Swell*Chance(Seed,Key+20,.94,1.09)*FMath::Sign(X)*FMath::Pow(FMath::Abs(X),.6))
                +Top*(FMath::Lerp(Deep,Thin,K)*Swell*Chance(Seed,Key+21,.92,1.1)*FMath::Sign(Y)*FMath::Pow(FMath::Abs(Y),.6));
        };
        // One flake has come off every block, somewhere on its sides or its belly. This
        // is 1 in the middle of the scar and 0 beyond it.
        auto Scar=[&](int Block,int J)
        {
            const double Off=FMath::Abs(J-Chance(Seed,42+Block*40,6.,12.));
            return FMath::Square(FMath::Max(0.,1.-FMath::Min(Off,Cols-Off)/2.4));
        };
        // Four rings to a block: its foot, the break that the flake has left, its head
        // and the joint. Both ends of the arch run on into the cliffs, and the first
        // draws in on the way, so it springs from the wall like a corbel.
        E.Loft(Rings,Cols,true,false,.84,
            [&](int R,int J)
            {
                const int Block=R/4,Part=R%4;
                V Side,Top;
                if(R==0 || R==Rings-1)
                {
                    const double End=R?1.:0.;
                    Frame(End,Side,Top);
                    const V Heart=Mid(End);
                    return Heart+(Skin(Block,R?1:0,J)-Heart)*(R?.8:.3)+(Side^Top)*(R?170.:-300.);
                }
                if(Part!=1)return Skin(Block,Part?Part-1:0,J);
                const double T=(Block+.5)/Blocks,K=Spent(T),A=Tau*J/Cols;
                Frame(T,Side,Top);
                const double Along=(Block?.5:.3)+Chance(Seed,2800+Block*20+J,-.12,.12);
                const double Bite=(Chance(Seed,3000+Block*20+J,-.03,.03)-.12*Scar(Block,J))*(1.-Ease(.2,.8,sin(A)));
                return FMath::Lerp(Skin(Block,0,J),Skin(Block,1,J),Along)
                    +(Side*cos(A)+Top*sin(A))*(.5*(FMath::Lerp(Wide,Slim,K)+FMath::Lerp(Deep,Thin,K))*Bite);
            },
            [&](int R,int J,V P)
            {
                const int Block=R/4,Part=R%4,Old=3*Block+(Part==3?2:Part/2);
                V Side,Top;
                Frame((Block+Part/3.)/Blocks,Side,Top);
                // A scar is fresher than the rest. Worn edges shine a little and a cleft
                // never does.
                const double A=Tau*J/Cols,Sky=Side.Z*cos(A)+Top.Z*sin(A);
                const double Tone=.47+.25*Sky+Chance(Seed,1300+Old*20+J,-.08,.08)-(Part==3?.24:0.)+(Part==1?.16*Scar(Block,J):0.);
                return FCoat(Blend(Beds.At(P).At(Tone),Beds.Cover.At(.24+.62*Tone),Ease(.3,.84,Sky)*Chance(Seed,1900+Old*20+J,.7,1.)),Part==3?.92f:Part==1?.9f:.85f);
            });
    }
};

// A way up. The box that carries it runs straight through both of its ends. The
// steps are worn out of the rock, and no two of them are alike.
struct FRamp
{
    V From,To;              // on its surface, along the middle
    double Half,Body;       // half its width, and the depth of rock under it
    double Low;             // where its flanks go to ground

    void Raise(FNightBuild& Kit) const
    {
        const V Run=To-From;
        const FQuat Q=Along(Run);
        Kit.Site.Block(Kit.At((From+To)*.5-Q.GetAxisZ()*(.5*Body)),V(.5*Run.Size(),Half,.5*Body),Kit.Turn(Q));
    }
    void Paint(FEasel& E,const FBeds& Beds,uint32 Seed,double Riser=23.) const
    {
        // From the ground up one flank, over the curb and the tread, and down.
        static constexpr double Over[]={-1.12,-1.07,-1.,-.52,.05,.56,1.,1.07,1.12};
        constexpr int Cols=UE_ARRAY_COUNT(Over);
        const V Run=To-From,Way=Run.GetSafeNormal2D(),Side(Way.Y,-Way.X,0.);
        const int Steps=FMath::Max(2,FMath::RoundToInt32(Run.Z/Riser));
        E.Loft(2*Steps+2,Cols,false,false,.7,
            [&](int R,int J)
            {
                // A step is a pair of rows, one at the foot of its riser and one
                // at the brow. Flanks are blocks that are three steps long.
                const int K=R/2,Key=K*10+J;
                const bool Flank=J<2 || J>6,Curb=J==2 || J==6;
                const double Top=FMath::Min(From.Z+Run.Z*(K+(R%2?.5:-.5))/Steps,To.Z);
                V P=From+Run*(double(K)/Steps);
                P+=Side*(Over[J]*Half+(Flank?Chance(Seed,3000+K/3*10+J,-10.,12.):Chance(Seed,Key,-6.,6.)));
                if(!Flank)P+=Way*Chance(Seed,1000+Key,-9.,9.);
                P.Z=Top+(Curb?Chance(Seed,2000+Key,2.,17.):Chance(Seed,2000+R*10+J,-2.5,2.5));
                if(J==0 || J==8)P.Z=FMath::Min(Low,Top);
                if(J==1 || J==7)P.Z=FMath::Max(Low,FMath::Lerp(Low,Top,Chance(Seed,4000+K/3*10+J,.5,.8)));
                return P;
            },
            [&](int R,int J,V P)
            {
                const bool Flank=J<2 || J>6;
                const double Grain=Chance(Seed,5000+R*10+J,-.08,.08);
                const double Tone=Flank?(J==0 || J==8?.2:.5)+Grain:(R%2?.8:.34)+Grain;
                const double Lush=Flank?.35*Chance(Seed,6000+R*10+J):J==2 || J==6?.9:J==4?.08:.42*Chance(Seed,6000+R*10+J);
                return FCoat(Blend(Beds.At(P).At(Tone),Beds.Cover.At(Tone),Lush),.9f);
            });
    }
};

// ---- Cord and cloth.

static V Slack(V A,V B,double Sag,double T){return FMath::Lerp(A,B,T)-Lift(4.*T*(1.-T)*Sag);}
static void Cord(FEasel& E,V From,V To,double Sag,double Radius,FCoat Coat,int Links=8,int Sides=4)
{
    TArray<FRing,TInlineAllocator<16>> Rings;
    for(int J=0;J<=Links;++J)Rings.Add({Slack(From,To,Sag,double(J)/Links),Radius});
    E.Tube(Rings,Sides,.2,[&](int,int){return Coat;});
}
// Small flags all along a slack cord. This is cloth, so the last slot of a point
// is its sway and not its roughness.
static void Flags(FEasel& E,V From,V To,double Sag,int Count,double Size,TConstArrayView<FHue> Dyes,uint32 Seed)
{
    const V Run=(To-From).GetSafeNormal2D(),Out=V::UpVector^Run;
    for(int J=0;J<Count;++J)
    {
        const V Knot=Slack(From,To,Sag,(J+Chance(Seed,J,.3,.7))/Count);
        const FHue& Dye=Dyes[J%Dyes.Num()];
        const double Long=Size*Chance(Seed,100+J,.8,1.3),Half=.33*Size*Chance(Seed,200+J,.8,1.15);
        const int K=E.M.P.Num();
        for(int R=0;R<3;++R)
        {
            const double T=R/2.;
            for(double S:{-1.,1.})
            {
                const V P=Knot+Run*(S*Half*(1.-.24*T))+Out*(.22*Long*T*sin(2.4*T+J))-Lift(Long*T*(S>0.?1.:.88));
                E.Put(P,(Out+Lift(.4-.6*T)).GetSafeNormal(),Dye.At(.4+.24*T+Chance(Seed,300+J*6+R,-.08,.12)),.6*T);
            }
        }
        for(int R=0;R<2;++R)
        {
            const int N=K+2*R;
            E.Face(N,N+1,N+3,Out);
            E.Face(N,N+3,N+2,Out);
        }
    }
}
// One long strip of silk. It is tied at the knot and turns over as it flies.
static void Silk(FEasel& E,V Knot,V Way,double Long,double Half,const FHue& Dye,uint32 Seed)
{
    constexpr int Folds=7;
    const V Run=Way.GetSafeNormal();
    V X,Y;
    Basis(Run,X,Y);
    const int First=E.M.P.Num();
    for(int J=0;J<=Folds;++J)
    {
        const double T=double(J)/Folds,Roll=Chance(Seed,1)*Tau+T*Chance(Seed,2,1.6,3.4);
        const V Spine=Knot+Run*(Long*T)+X*(Long*.07*T*sin(6.*T+Seed%7))+Y*(Long*.05*T*sin(4.3*T+Seed%5))-Lift(Long*.2*T*T);
        const V Across=X*cos(Roll)+Y*sin(Roll),Out=Run^Across;
        for(double S:{-1.,1.})E.Put(Spine+Across*(S*Half*(1.-.35*T)),Out,Dye.At(.52+.28*sin(9.*T+Seed%4)),.85*T);
        if(J==0)continue;
        const int K=First+2*J-2;
        E.Face(K,K+1,K+3,Out);
        E.Face(K,K+3,K+2,Out);
    }
}
// A folded paper from a sacred rope, three leaves in a zigzag.
static void Paper(FEasel& E,V Knot,V Out,double Size)
{
    const V Side=(V::UpVector^Out).GetSafeNormal()*Size;
    const C White=Hue(0xfff4e2,.03f),Fold=Hue(0xd5c6e0,.02f);
    for(int J=0;J<3;++J)
    {
        const V Top=Knot+Side*(J%2?.34:0.)-Lift(J*Size*.92)+Out*(J*.8);
        const int K=E.Put(Top-Side*.4,Out,J%2?Fold:White,.12*J);
        E.Put(Top+Side*.4,Out,White,.12*J);
        E.Put(Top+Side*.56-Lift(Size*1.1),Out,White,.12*J+.12);
        E.Put(Top-Side*.24-Lift(Size*1.1),Out,Fold,.12*J+.12);
        E.Face(K,K+1,K+2,Out);
        E.Face(K,K+2,K+3,Out);
    }
}

// ---- What people have set down among the tea. All of it breaks.

// A stone lantern beside the way.
static void Toro(FNightBuild& Kit,V Foot,double Yaw,double Size,const FHue& Ore,const FHue& Moss)
{
    const int Id=Kit.Panel(EPart::Prop,120);
    const FQuat Q=Pose(Yaw);
    Kit.Block(Id,Foot+Lift(78.*Size),V(24,24,78)*Size,Q);
    Kit.Kindle(Id,Kit.At(Foot+Lift(110.*Size)),17.*Size,0xffa040);
    if(!FApp::CanEverRender())return;
    FEasel E(Kit.Art(Id),Kit);
    struct FTurn{double Lo,Hi,Low,High,Tone;};
    static constexpr FTurn Body[]={{-8,13,37,33,.42},{13,13,33,12,.7},{13,72,13,10,.5},{72,86,11,30,.24},{86,93,30,30,.62},{93,93,30,18,.72},{126,130,18,44,.2},{130,135,44,42,.66}};
    static constexpr FTurn Cap[]={{135,146,42,23,.56},{146,161,23,8,.8}};
    auto Turned=[&](const FTurn& T,FCoat Coat){E.M.Lathe(E.World(Foot),T.Lo*Size,T.Hi*Size,T.Low*Size,T.High*Size,Coat,6,0.,Tau,E.Heading*Q);};
    for(const FTurn& T:Body)Turned(T,FCoat(Ore.At(T.Tone),.9f));
    for(const FTurn& T:Cap)Turned(T,FCoat(Moss.At(T.Tone),.93f));
    Turned({93,126,18,18,0},FCoat(Hue(0xffc466,.6f),.5f));
    for(int J=0;J<6;++J)
    {
        const V Rib=Foot+Q.RotateVector(Ray(Tau*J/6.)*(19.*Size));
        E.Rod(Rib+Lift(92.*Size),Rib+Lift(127.*Size),2.6*Size,FCoat(Ore.At(.3),.9f),3);
    }
    E.M.Globe(E.World(Foot+Lift(168.*Size)),V(8,8,11)*Size,FCoat(Ore.At(.74),.9f),6);
}

// A wayside shrine. Its plinth carries the walls and the walls carry the roof,
// so it comes down in the order in which it was put up.
struct FShrine
{
    V Foot;
    double Yaw,Size;
    int Frame=INDEX_NONE,Roof=INDEX_NONE;

    V At(double X,double Y,double Z) const {return Foot+Pose(Yaw).RotateVector(V(X,Y,Z)*Size);}
    void Raise(FNightBuild& Kit,V Lee,const FHue& Ore,uint32 Seed)
    {
        const FQuat Q=Pose(Yaw);
        const int Base=Kit.Panel(EPart::Masonry);
        Frame=Kit.Panel(EPart::Timber,190);
        Roof=Kit.Panel(EPart::Roof);
        Kit.RestOn(Frame,Base);
        Kit.RestOn(Roof,Frame);
        Kit.Block(Base,At(0,0,14),V(98,84,22)*Size,Q);
        Kit.Block(Frame,At(-52,0,120),V(6,52,84)*Size,Q);
        for(double S:{-1.,1.})Kit.Block(Frame,At(0,S*46.,120),V(58,5,84)*Size,Q);
        Kit.Block(Roof,At(0,0,240),V(98,88,32)*Size,Q);
        // A small one stands where nobody can walk up to it, and is kept plain.
        const bool Near=Size>.8;
        Kit.WorldWick(Roof,Kit.At(At(94,80,176)),13.*Size,0xff7a2e,8);
        if(Near)Kit.WorldWick(Roof,Kit.At(At(94,-80,176)),13.*Size,0xff7a2e,8);
        if(!FApp::CanEverRender())return;

        const FHue Red(0x5c1430,0xc93a2c,0xf0643a,0xffb56c),Dark(0x271630,0x4b2a3c,0x80504c,0xc29a74),Teal(0x0f3546,0x1c7a84,0x56b8a6,0xd9f4cc);
        const FHue Silks[]={FHue(0x7a1638,0xe03a4e,0xff7a5c,0xffc08a,.02f),FHue(0x8a4a16,0xf0a42c,0xffd25a,0xfff0a8,.02f),FHue(0x5a4a7a,0xe6dcf2,0xfff6ea,0xffffff,.02f),FHue(0x123c6a,0x2c86c4,0x6cc8e2,0xc8f2f0,.02f)};
        const FCoat Gold(0xf5c25a,.34f,.62f,.3f);
        FEasel Stone(Kit.Art(Base),Kit),Wood(Kit.Art(Frame),Kit),Tile(Kit.Art(Roof),Kit);
        FEasel Veil(Kit.Ribbon(Frame),Kit),Flying(Kit.Ribbon(Roof),Kit);

        Stone.Hew(FStone(At(0,0,7),V(104,90,13)*Size,Q).Sides().Cut(V(1,1,0),-13.*Size).Cut(V(-1,1,0),-9.*Size),Ore,5.*Size,Seed);
        Stone.Hew(FStone(At(0,0,28.5),V(88,75,8.5)*Size,Q).Sides().Cut(V(1,-1,0),-8.*Size),Ore,4.*Size,Seed+7u,.1);

        auto Bar=[&](V Mid,V Half,C Tint){Wood.Box(At(Mid.X,Mid.Y,Mid.Z),Half*Size,FCoat(Tint,.8f),Q);};
        for(double S:{-1.,1.})
        {
            Bar(V(52,S*46.,120),V(7,7,84),Red.At(.55));
            Bar(V(-52,S*46.,120),V(7,7,84),Red.At(.4));
            Bar(V(52,S*46.,43),V(9.5,9.5,6),Dark.At(.9));
            Bar(V(-15,S*46.,112),V(31,2.5,74),Dark.At(.52));
            Bar(V(0,S*46.,199),V(72,5.5,6),Red.At(.72));
            if(Near)for(int J=0;J<3;++J)Bar(V(24.+J*8.5,S*46.,118),V(1.5,2,78),Red.At(.62));
            if(Near || S>0.)Tile.Rod(At(94,S*80.,190),At(94,S*80.,212),1.*Size,FCoat(Dark.At(.4),.8f),3);
        }
        Bar(V(-52,0,118),V(2.5,44,80),Dark.At(.4));
        Bar(V(52,0,197),V(6.5,68,7),Red.At(.74));
        Bar(V(52,0,179),V(4,42,3.5),Dark.At(.66));
        Bar(V(-28,0,82),V(21,41,3.5),Dark.At(.8));
        Bar(V(-10,0,59),V(2,41,20),Dark.At(.5));

        // A mirror behind the offerings, bright enough to be seen from below.
        const FQuat Facing=Wood.Heading*Q*FQuat(V::RightVector,UE_DOUBLE_HALF_PI);
        Wood.M.Drum(Wood.World(At(-43,0,128)),23.*Size,5.*Size,Gold,12,Facing);
        Wood.M.Drum(Wood.World(At(-40,0,128)),16.*Size,3.*Size,FCoat(0xffe2a0,.3f,.1f,1.5f),12,Facing);
        if(Near)for(int J=0;J<3;++J)
            Wood.M.Globe(Wood.World(At(-20.+J%2*6.,(J-1)*13.,92)),V(6.5,6.5,6)*Size,FCoat(Blend(Hue(0xf58a54,.03f),Hue(0xffc37a,.03f),J*.5),.7f),6);
        Cord(Wood,At(60,-46,186),At(60,46,186),13.*Size,4.6*Size,FCoat(Hue(0xd8b46e),.9f),6,5);
        if(Near)for(int J=0;J<3;++J)Paper(Veil,Slack(At(64,-46,184),At(64,46,184),13.*Size,.24+.26*J),Q.GetAxisX(),13.*Size);

        // The roof is one square bell, swept up at its corners.
        static constexpr double Reach[]={.5,1.,1.02,.62,.3,.14,0.},Rise[]={205.,209.,219.,239.,272.,300.,306.};
        auto Shell=[&](int R,double A)
        {
            const double X=cos(A),Y=sin(A),Edge=Reach[R]/FMath::Max(FMath::Abs(X),FMath::Abs(Y));
            const double Flare=(R==1 || R==2?25.:R==3?7.:0.)*FMath::Pow(FMath::Abs(sin(2.*A)),3.);
            return At(X*Edge*122.,Y*Edge*112.,Rise[R]+Flare);
        };
        Tile.Loft(7,16,true,true,.5,
            [&](int R,int J){return Shell(R,Tau*J/16.);},
            [&](int R,int J,V)
            {
                if(R<2)return FCoat(Dark.At(R?.62:.24),.85f);
                if(R==2 || R==5)return FCoat(Hue(0xe9b65a),.5f,.4f);
                return FCoat(Teal.At((J%2?.34:.6)+.06*R),.62f,.08f);
            });
        for(int J=0;J<4;++J)
        {
            const double A=Tau*(J+.5)/4.;
            const FRing Hip[]={{Shell(2,A)+Lift(5.*Size),4.6*Size},{Shell(3,A)+Lift(3.*Size),4.4*Size},{Shell(4,A)+Lift(2.*Size),4.*Size},{Shell(5,A),3.6*Size}};
            Tile.Tube(Hip,4,.2,[&](int R,int){return FCoat(Teal.At(R?.72:.96),.6f,.1f);});
        }
        Tile.M.Globe(Tile.World(At(0,0,316)),V(9,9,14)*Size,Gold,8);
        for(double S:{-1.,1.})for(int J=0;J<4;++J)
            Silk(Flying,At(120.-J*4.,S*(110.-J*5.),228),Lee*(.75+.1*J)-Lift(.62),(150.+J*34.)*Size,7.5*Size,Silks[(J+(S>0.?2:0))%4],Seed+uint32(J)*13u+(S>0.?101u:0u));
    }
};

// ---- What the quarrymen left.

// Stone that has been cut to size. Its box is the stone itself.
struct FSawn
{
    V At,Size;
    double Yaw,Dip,Roll;

    FQuat Turn() const {return Pose(Yaw,Dip,Roll);}
    void Raise(FNightBuild& Kit) const {Kit.Site.Block(Kit.At(At),Size,Kit.Turn(Turn()));}
    // Drilled has one bit for each upright face with marks: +X, -X, +Y and -Y.
    void Paint(FEasel& E,const FHue& Ore,uint32 Seed,int Drilled=0,double Shift=0.) const
    {
        const FQuat Q=Turn();
        FStone Stone(At,Size,Q);
        Stone.Sides();
        for(int J=0;J<3;++J)
        {
            const V Way(Chance(Seed,J)<.5?-1.:1.,Chance(Seed,10+J)<.5?-1.:1.,J?1.:Chance(Seed,20,-.6,.6));
            Stone.Cut(Way,-Chance(Seed,30+J,.05,.22)*Size.GetMin());
        }
        E.Hew(Stone,Ore,Size.GetMin()<80.?0.:FMath::Clamp(.06*Size.GetMin(),3.,9.),Seed,Shift);
        const V Rise=Q.GetAxisZ()*Size.Z;
        for(int J=0;J<4;++J)
        {
            const bool Fore=J<2;
            const V Out=(Fore?Q.GetAxisX():Q.GetAxisY())*(J%2?-1.:1.),Side=Fore?Q.GetAxisY()*Size.Y:Q.GetAxisX()*Size.X;
            const V Mid=At+Out*(Fore?Size.X:Size.Y);
            const int Count=FMath::Clamp(FMath::RoundToInt32(Side.Size()*Size.Z/2300.),0,15);
            Strokes(E,Mid,Side,Rise,Out,Count,Ore,Seed+uint32(J)*71u);
            if(Drilled&(1<<J))
                Drills(E,Mid+Rise-Side*.93,Mid+Rise+Side*.93,-Q.GetAxisZ(),Out,27.,FMath::Min(1.5*Size.Z,170.),Ore,Seed+uint32(J)*53u);
        }
    }
};

// The finish of seasoned timber. In browns like these the engraver takes anything from .85
// up for fired clay. A board would come out as stone, and a turned piece without any grain.
constexpr float Oak=.82f;

// A quad between four points that are lit already, on the side that they are lit from.
static void Patch(FEasel& E,int A,int B,int D,int F)
{
    const V Out=E.Heading.UnrotateVector(E.M.N[A]+E.M.N[B]+E.M.N[D]+E.M.N[F]);
    E.Face(A,B,D,Out);
    E.Face(A,D,F,Out);
}
// One ring of something turned or forged: how far out along the axle it lies, how far from
// it, and which way it faces there. That is in degrees, 0 along the axle and 90 straight
// away from it. At minus 90 it looks back at the axle.
struct FBand
{
    double Out,R,Lean;
    FCoat Coat;
};
// Draws such rings about the Z of Q. Each is lit for the curve that it stands for and not
// for the flats beside it, so the light goes round every edge.
static void Forge(FEasel& E,V At,FQuat Q,TConstArrayView<FBand> Bands,int Sides)
{
    int K=E.M.P.Num();
    for(const FBand& Band:Bands)for(int J=0;J<Sides;++J)
    {
        const V Way=Ray(Tau*J/Sides);
        E.Put(At+Q.RotateVector(Way*Band.R+Lift(Band.Out)),Q.RotateVector(Way*sin(Band.Lean*Deg)+Lift(cos(Band.Lean*Deg))),
            Band.Coat.Color,Band.Coat.Rough,Band.Coat.Metal);
    }
    for(int R=1;R<Bands.Num();++R,K+=Sides)
        for(int J=0;J<Sides;++J)Patch(E,K+J,K+(J+1)%Sides,K+Sides+(J+1)%Sides,K+Sides+J);
}
// A rope or a bent iron through some rings, lit as round as it is meant to be. That shows on
// thin ones up close, where a tube takes its light from the facets. A ring without a radius
// closes an end.
static void Cable(FEasel& E,TConstArrayView<FRing> Rings,int Sides,FCoat Coat)
{
    const int Last=Rings.Num()-1,First=E.M.P.Num();
    V Side=V::ZeroVector;
    for(int R=0;R<=Last;++R)
    {
        const FRing& Prior=Rings[FMath::Max(R-1,0)];
        const FRing& Next=Rings[FMath::Min(R+1,Last)];
        const V Span=Next.At-Prior.At,Run=Span.GetSafeNormal();
        if(R==0)Side=FMath::Abs(Run.Z)<.8?V::UpVector:V::ForwardVector;
        Side=(Side-Run*(Side|Run)).GetSafeNormal();
        const V Over=Run^Side,Lean=Run*((Next.R-Prior.R)/Span.Size());
        for(int J=0;J<Sides;++J)
        {
            const double A=Tau*J/Sides;
            const V Out=Side*cos(A)+Over*sin(A);
            E.Put(Rings[R].At+Out*Rings[R].R,(Out-Lean).GetSafeNormal(),Coat.Color,Coat.Rough,Coat.Metal);
        }
        if(R==0)continue;
        const int K=First+(R-1)*Sides;
        for(int J=0;J<Sides;++J)Patch(E,K+J,K+(J+1)%Sides,K+Sides+(J+1)%Sides,K+Sides+J);
    }
}
// The same for a slack rope between two posts. Each of them hides one of its ends.
static void Swag(FEasel& E,V From,V To,double Sag,double Radius,FCoat Coat,int Links,int Sides)
{
    TArray<FRing,TInlineAllocator<16>> Rings;
    for(int J=0;J<=Links;++J)Rings.Add({Slack(From,To,Sag,double(J)/Links),Radius});
    Cable(E,Rings,Sides,Coat);
}
// A pole that is let into something at A. The end at B is sawn off and shows the rings of the
// tree. The grain runs along it.
static void Peg(FEasel& E,V A,V B,double Radius,FCoat Coat,int Sides)
{
    const double Long=(B-A).Size();
    const FQuat Turn=E.Heading*FQuat::FindBetweenNormals(V::UpVector,(B-A)/Long);
    E.M.Lathe(E.World(A),0.,Long,Radius,Radius,Coat,Sides,0.,Tau,Turn);
    E.M.Lathe(E.World(A),Long,Long,Radius,0.,Coat,Sides,0.,Tau,Turn);
}
// A pole that starts at At and runs along the Z of Q. It is thinner at its head, and darker at
// the foot, where the damp gets into it. Neither end is drawn. To the engraver it is one turned
// piece, so the grain runs up it.
static void Spar(FEasel& E,V At,FQuat Q,double Long,double Foot,double Head,C Low,C High,int Sides)
{
    for(int J=0;J<=Sides;++J)
    {
        const V Way=Ray(Tau*(J%Sides)/Sides),Out=Q.RotateVector((Way*Long+Lift(Foot-Head)).GetSafeNormal());
        const int K=E.Put(At+Q.RotateVector(Way*Foot),Out,Low,Oak);
        E.Put(At+Q.RotateVector(Way*Head+Lift(Long)),Out,High,Oak);
        if(J>0)Patch(E,K-2,K,K+1,K-1);
    }
}
// A square post round its own middle, with its edges taken off. The light turns on those and
// the sides stay flat. To the engraver all of them are one turned piece, so the grain runs up
// them and round the corners. The top is sawn at a slant that sheds the rain, given as its
// rise along X and Y. The foot stands in something and is not drawn.
static void Stud(FEasel& E,V Mid,FQuat Q,double Half,double Tall,C Tint,V Slant)
{
    const double Side=Half-1.2;
    const double Plan[][4]={{Half,-Side,1,0},{Half,Side,1,0},{Side,Half,0,1},{-Side,Half,0,1},
        {-Half,Side,-1,0},{-Half,-Side,-1,0},{-Side,-Half,0,-1},{Side,-Half,0,-1}};
    auto Spot=[&](int J,bool Top)
    {
        const V P(Plan[J%8][0],Plan[J%8][1],0.);
        return Mid+Q.RotateVector(P+Lift(Top?Tall+(P|Slant):-Tall));
    };
    for(int J=0;J<=8;++J)
    {
        const V Out=Q.RotateVector(V(Plan[J%8][2],Plan[J%8][3],0.));
        const int K=E.Put(Spot(J,false),Out,Dim(Tint,.72),Oak);
        E.Put(Spot(J,true),Out,Tint,Oak);
        if(J>0)Patch(E,K-2,K,K+1,K-1);
    }
    const V Up=Q.RotateVector((Lift(1.)-Slant).GetSafeNormal());
    const int Core=E.Put(Mid+Q.GetAxisZ()*Tall,Up,Dim(Tint,1.25),Oak);
    for(int J=0;J<8;++J)E.Put(Spot(J,true),Up,Dim(Tint,1.25),Oak);
    for(int J=0;J<8;++J)E.Face(Core,Core+1+J,Core+1+(J+1)%8,Up);
}

// A wheel for loads of stone. Its axle is the Z of its own frame, and +Z is the side that
// shows. An iron tyre grips four felloes, and spokes are let into those and into a hub that
// is hooped with iron. Hung on an axle, it is kept there by a washer and a linchpin. One that
// has come off shows its empty bore. Old wheels have lost spokes.
static void Wheel(FEasel& E,V At,double Radius,FQuat Q,const FHue& Wood,uint32 Seed,bool Hung)
{
    const FQuat Turn=E.Heading*Q;
    const FCoat Iron(Hue(0x6b4a55),.6f,.5f),Worn(Dim(Iron.Color,1.35),.45f,.5f),Dull(Dim(Iron.Color,.6),.65f,.5f);
    // The road has rolled the shoulders of the tyre round and rubbed them bright. In front it
    // stands a little proud of the wood, and its edge is sunk into that.
    const FBand Tyre[]={{5.6,Radius-2.9,-50.,Dull},{6.7,Radius-2.1,-20.,Iron},{6.5,Radius-.8,27.,Worn},
        {5.2,Radius+.6,72.,Worn},{-5.2,Radius+.6,112.,Worn},{-6.2,Radius-2.8,168.,Dull}};
    Forge(E,At,Q,Tyre,32);

    // A felloe holds two spokes and meets the next one in an open seam. The first two rows are
    // its face, and the others go over the edge and the belly to the back. To the engraver the
    // face is one part, and the grain follows the longest edge of that. The second row is
    // spaced so that this is the middle one, out of sight under the tyre. Then the grain goes
    // straight from end to end, as in any piece that is sawn out of a plank.
    struct FRow{double Out,R,Lean,Light;};
    static constexpr FRow Rows[]={{6.,-12.,-11.,1.1},{6.,-1.8,0.,.8},{6.,-12.,-11.,1.1},{4.5,-13.6,-66.,.95},{-5.2,-13.6,-130.,.6},{-5.9,-2.4,-178.,.45}};
    constexpr int Cols=10;
    for(int K=0;K<4;++K)
    {
        const double Mid=Tau*(4*K+1)/16.+.2;
        const C Tint=Wood.At(.5+Chance(Seed,20+K,-.05,.06));
        for(int R=0;R<UE_ARRAY_COUNT(Rows);++R)
        {
            const FRow& Row=Rows[R];
            const int First=E.M.P.Num();
            for(int J=0;J<Cols;++J)
            {
                const double Seam=J==0?-1.:J==Cols-1?1.:0.;
                double T=Seam!=0.?Seam:.972*(2.*(J-1)/(Cols-3)-1.);
                if(R==1)T+=.1*T*(1.-T*T);
                const double A=Mid+T*Tau/8.;
                const V Way=Ray(A),Out=Way*sin(Row.Lean*Deg)+Lift(cos(Row.Lean*Deg));
                const V Spot=Way*(Radius+Row.R)+Lift(Row.Out)-Out*(Seam!=0.?.5:0.),Lit=Out+Ray(A+UE_DOUBLE_HALF_PI)*(.25*Seam);
                E.Put(At+Q.RotateVector(Spot),Q.RotateVector(Lit.GetSafeNormal()),Dim(Tint,Row.Light*(Seam!=0.?.5:1.)),Oak);
            }
            if(R==0 || R==2)continue;
            for(int J=1;J<Cols;++J)Patch(E,First-Cols+J-1,First-Cols+J,First+J,First+J-1);
        }
    }

    // A spoke has both of its front edges shaved round. It swells towards the foot and is let
    // into the wood at either end, so neither is closed. Each of its two lengths is a turned
    // piece to the engraver, which runs the grain along it.
    static constexpr double Wide[]={.86,1.,.55,-.55,-1.,-.86,.86},Thick[]={-.85,.42,1.,1.,.42,-.85,-.85};
    static constexpr double LitX[]={.66,.99,.43,-.43,-.99,-.66,.66},LitZ[]={-.75,.13,.9,.9,.13,-.75,-.75};
    static constexpr double Broad[]={3.2,2.35,2.},Deep[]={4.,3.,2.55},Light[]={.62,1.,.85};
    const double Far[]={9.6,19.,Radius-12.6};
    for(int J=0;J<8;++J)
    {
        const bool Lost=Chance(Seed,J)<.14;
        const double A=Tau*J/8.+.2;
        const V Way=Q.RotateVector(Ray(A)),Side=Q.RotateVector(Ray(A+UE_DOUBLE_HALF_PI)),Up=Q.GetAxisZ();
        const C Tint=Wood.At(.42+.06*(J%3));
        auto Edge=[&](int S,int N){return At+Way*Far[S]+Side*(Broad[S]*Wide[N])+Up*(Deep[S]*Thick[N]);};
        auto Facing=[&](int N){return Side*LitX[N]+Up*LitZ[N];};
        for(int S=0;S<(Lost?1:2);++S)for(int N=0;N<7;++N)
        {
            const V Lit=Facing(N).GetSafeNormal();
            const int K=E.Put(Edge(S,N),Lit,Dim(Tint,Light[S]),Oak);
            E.Put(Edge(S+1,N),Lit,Dim(Tint,Light[S+1]),Oak);
            if(N>0)Patch(E,K-2,K-1,K+1,K);
        }
        if(!Lost)continue;
        // It has snapped off above the foot, and the break is still pale.
        const int Stub=E.M.P.Num();
        for(int N=0;N<6;++N)E.Put(Edge(1,N),(Facing(N)+Way).GetSafeNormal(),Wood.At(.8));
        E.Put(At+Way*24.+Side*.8+Up*1.3,Way,Wood.At(.92));
        for(int N=0;N<6;++N)E.Face(Stub+N,Stub+(N+1)%6,Stub+6,Facing(N)+Facing(N+1)+Way);
    }

    // The hub was turned along the grain, so its end shows the rings of the tree.
    E.M.Lathe(E.World(At),-12.6,12.6,11.2,10.8,FCoat(Wood.At(.64),Oak),16,0.,Tau,Turn);
    E.M.Lathe(E.World(At),12.6,12.6,10.8,6.,FCoat(Wood.At(.72),Oak),16,0.,Tau,Turn);
    const FBand Fore[]={{8.2,10.5,150.,Dull},{9.1,12.1,108.,Iron},{11.5,12.,66.,Worn},{12.3,10.5,30.,Iron}};
    Forge(E,At,Q,Fore,16);
    if(Hung)
    {
        // The hoop at the back only shows between the spokes of a wheel that stands. The pin
        // lies on the washer and goes through the end of the axle.
        const FBand Rear[]={{-12.6,10.8,150.,Dull},{-10.2,12.4,90.,Iron},{-7.8,10.8,30.,Dull}};
        const FBand Washer[]={{12.2,7.9,80.,Iron},{13.4,7.3,25.,Worn},{13.5,4.2,0.,Iron}};
        const FBand Arm[]={{13.2,4.6,90.,Dull},{15.9,4.5,72.,Iron},{16.7,3.4,28.,Worn},{16.9,0.,0.,Worn}};
        Forge(E,At,Q,Rear,16);
        Forge(E,At,Q,Washer,12);
        Forge(E,At,Q,Arm,12);
        E.Box(At+Q.RotateVector(Lift(14.4)),V(6.9,1.,.8),Worn,Q*Pose(1.35));
        return;
    }
    const FCoat Dark(Dim(Iron.Color,.15),.9f);
    const FBand Bore[]={{12.2,7.5,80.,Iron},{13.2,6.7,22.,Worn},{13.,5.6,-38.,Iron},{11.6,5.3,-90.,Dull},{-12.6,5.3,-90.,Dark}};
    Forge(E,At,Q,Bore,12);
}
// A stone cart that lost a wheel under its last load. It has come to rest on the
// other wheel, the stub of its axle and the tips of its shafts.
static void Cart(FNightBuild& Kit,V Foot,double Yaw,const FHue& Wood,const FHue& Ore,uint32 Seed)
{
    const int Id=Kit.Panel(EPart::Timber,150),Loose=Kit.Panel(EPart::Prop);
    const FQuat Tilt=Pose(Yaw,.09,.35),Flat=Pose(Yaw+.6,0.,.36);
    auto At=[&](double X,double Y,double Z){return Foot+Lift(31.)+Tilt.RotateVector(V(X,Y,Z));};
    const V Far=Foot+Pose(Yaw).RotateVector(V(-150,-215,24));
    Kit.Block(Id,At(0,0,22),V(120,60,22),Tilt);
    Kit.Block(Id,At(0,75,0),V(50,8,50),Tilt);
    Kit.Block(Loose,Far,V(50,50,9),Flat);
    if(!FApp::CanEverRender())return;

    FEasel E(Kit.Art(Id),Kit),Lost(Kit.Art(Loose),Kit);
    const FCoat Iron(Hue(0x6b4a55),.6f,.5f),Worn(Dim(Iron.Color,1.35),.45f,.5f),Rope(Hue(0xcfa46a),.9f);
    auto Plank=[&](V Mid,V Half,double Tone,FQuat Q=FQuat::Identity){E.Box(At(Mid.X,Mid.Y,Mid.Z),Half,FCoat(Wood.At(Tone),Oak),Tilt*Q);};
    for(int J=0;J<5;++J)Plank(V(J==3?-24.:0.,-47.+J*23.5,12),V(J==3?93:117,10.8,3.2),.44+.09*(J%3),Pose((J-2)*.005));
    for(double X:{-88.,0.,88.})Plank(V(X,0,5),V(7,61,5),.28);
    for(double S:{-1.,1.})
    {
        Plank(V(-98,S*64.,24),V(4,3.4,27),.6);
        Plank(V(98,S*64.,24),V(4,3.4,27),.55);
        const V Elbow=At(196,S*41.,3);
        E.Rod(At(64,S*45.,6),Elbow,5.2,FCoat(Wood.At(.5),Oak),6);
        E.Rod(Elbow,S<0.?At(310,-33,2):At(262,44,8),4.8,FCoat(Wood.At(.56),Oak),6);
    }
    Plank(V(0,61,31),V(116,2.6,15),.66);
    Plank(V(118,0,31),V(2.6,60,15),.58);
    Plank(V(-54,-61,31),V(62,2.6,15),.62);
    Plank(V(50,-67,18),V(43,2.4,12),.7,Pose(-.15,.24,.3));
    // The axle is an iron bar under the middle beam. One end of it is out of sight in the hub
    // of the wheel that is left. The other is bare. Behind its shoulder the arm is a little
    // thinner than the bore of the lost wheel, and still bright from it. It has dug itself
    // into the ground.
    const FQuat Near=Tilt*FQuat(V::ForwardVector,-UE_DOUBLE_HALF_PI),Bare=Tilt*FQuat(V::ForwardVector,UE_DOUBLE_HALF_PI);
    E.M.Lathe(E.World(At(0,0,0)),-61.,66.,5.5,5.5,Iron,6,0.,Tau,E.Heading*Near);
    const FBand Arm[]={{60.8,7.3,98.,Iron},{62.8,7.2,44.,Worn},{63.4,4.9,34.,Iron},{65.6,4.8,88.,Worn},{88.6,4.3,84.,Worn},{90.5,3.2,35.,Worn},{90.9,0.,0.,Worn}};
    Forge(E,At(0,0,0),Bare,Arm,8);
    Wheel(E,At(0,75,0),56.,Near,Wood,Seed,true);
    // One block is still roped down.
    E.Hew(FStone(At(-46,14,39),V(52,36,23),Tilt).Sides().Cut(V(1,1,1),-8.).Cut(V(-1,-1,1),-5.),Ore,4.,Seed+3u,.05);
    for(double X:{-72.,-22.})E.Box(At(X,14,39),V(2.4,37.4,24.2),Rope,Tilt*Pose(.05));

    Wheel(Lost,Far,56.,Flat,Wood,Seed+9u,false);
    const V Prop=Far+Flat.GetAxisY()*45.;
    Lost.Hew(FStone(V(Prop.X,Prop.Y,14),V(23,17,15),Pose(Yaw)).Sides().Cut(V(1,-1,1),-5.),Ore,3.,Seed+21u);
    const V Pick=Foot+Pose(Yaw).RotateVector(V(175,-120,0));
    Lost.Rod(Pick+V(-46,-8,4),Pick+V(48,6,7),2.3,FCoat(Wood.At(.7),.8f),5);
    Lost.Box(Pick+V(46,6,8),V(3.4,29,3),Iron,Pose(.14,0.,.12));
}

// An old maple. Its crown is a few broad shelves of leaves on crooked limbs.
static void Maple(FEasel& E,V Foot,double Tall,double Lean,double Yaw,const FHue& Tint,uint32 Seed)
{
    const C Groove=Hue(0x2f1c30),Ridge=Hue(0x93706a);
    const V Way=Ray(Yaw),Fork=Foot+Way*(Lean*.5)+Lift(Tall*.42);
    auto Bark=[&](int R,int J){return FCoat(Blend(Groove,Ridge,.12+.6*Chance(Seed,300+R*9+J)),.9f);};
    const FRing Trunk[]={{Foot-Lift(30.),Tall*.078},{Arc(Foot,Foot+Lift(Tall*.24)-Way*(Lean*.12),Fork,.45),Tall*.05},{Fork,Tall*.038}};
    E.Tube(Trunk,6,.2,Bark);
    for(int J=0;J<5;++J)
    {
        const double Turn=Yaw+Tau*J/5.+Chance(Seed,J,-.35,.35),Reach=Tall*(J==0?.5:Chance(Seed,10+J,.26,.42)),Rise=Tall*Chance(Seed,20+J,.28,.52);
        const V Tip=Fork+Ray(Turn)*Reach+Lift(Rise);
        const FRing Arm[]={{Fork-Lift(8.),Tall*.026},{Arc(Fork,Fork+Ray(Turn)*(Reach*.25)+Lift(Rise*.75),Tip,.5),Tall*.017},{Tip,Tall*.008}};
        E.Tube(Arm,4,.2,Bark);
        const double Wide=Tall*Chance(Seed,30+J,.2,.3);
        Billow(E,Tip,V(Wide,Wide*.82,Wide*.46),Turn,Tint,Seed+uint32(J)*37u,Chance(Seed,40+J,-.07,.09),9);
    }
    Billow(E,Fork+Way*(Tall*.06)+Lift(Tall*.55),V(Tall*.31,Tall*.26,Tall*.14),Yaw,Tint,Seed+977u,.1,14);
}

// An overlook that has stood out in the weather for too long. Root is the middle
// of its inner edge, on the rock. The outer bay is carried by the inner one or
// by the legs, and by either of them alone. Returns the panel with the mast.
static int Overlook(FNightBuild& Kit,V Root,double Yaw,V Lee,const FHue& Wood,uint32 Seed)
{
    const FQuat Q=Pose(Yaw);
    auto At=[&](double X,double Y,double Z){return Root+Q.RotateVector(V(X,Y,Z));};
    const int Inner=Kit.Panel(EPart::Floor),Outer=Kit.Panel(EPart::Floor),Legs=Kit.Panel(EPart::Timber,200);
    const int Rail=Kit.Panel(EPart::Timber,90),Flank=Kit.Panel(EPart::Timber,90),Scope=Kit.Panel(EPart::Prop);
    Kit.RestOn(Outer,Inner);
    Kit.RestOn(Outer,Legs);
    Kit.RestOn(Rail,Outer);
    Kit.RestOn(Flank,Inner);
    Kit.RestOn(Scope,Outer);
    const double Shank=.5*(Root.Z-8.);
    Kit.Block(Inner,At(100,0,-9),V(104,190,9),Q);
    Kit.Block(Outer,At(318,0,-9),V(114,190,9),Q);
    for(double S:{-1.,1.})
    {
        Kit.Block(Legs,At(396,S*164.,-18.-Shank),V(12,12,Shank),Q);
        Kit.Block(Flank,At(112,S*185.,46),V(88,5,46),Q);
    }
    // The rail has a gap at one corner, where the last post went over.
    Kit.Block(Rail,At(426,32,46),V(5,152,46),Q);
    Kit.Block(Rail,At(326,185,46),V(100,5,46),Q);
    Kit.Block(Rail,At(312,-185,46),V(92,5,46),Q);
    Kit.Block(Scope,At(352,70,62),V(20,20,62),Q);
    Kit.WorldWick(Rail,Kit.At(At(378,185,178)),17.,0xff8a36,10);
    if(!FApp::CanEverRender())return Rail;

    const FCoat Rope(Hue(0xcfa46a),.9f),Cleft(Dim(Rope.Color,.5),.9f),Iron(Hue(0x6b4a55),.6f,.5f),Brass(0xe3ac4a,.34f,.6f,.1f);
    auto Tone=[&](int K){return FCoat(Wood.At(.5+Chance(Seed,K,-.14,.2)),Oak);};
    for(int Bay=0;Bay<2;++Bay)
    {
        FEasel E(Kit.Art(Bay?Outer:Inner),Kit);
        const double X0=Bay?204.:-4.,X1=Bay?432.:204.;
        const int Boards=Bay?9:8;
        for(int J=0;J<Boards;++J)
        {
            // No two boards are the same length, and one has snapped.
            const bool Snapped=Bay==1 && J==6;
            const double X=FMath::Lerp(X0,X1,(J+.5)/Boards),Y=Chance(Seed,20*Bay+J,-7.,7.);
            E.Box(At(X,Snapped?58.:Y,-3.+Chance(Seed,40+20*Bay+J,-.8,.8)),V(.46*(X1-X0)/Boards,Snapped?132.:189.-Chance(Seed,80+20*Bay+J,0.,13.),3),
                Tone(120+20*Bay+J),Q*Pose(Chance(Seed,160+20*Bay+J,-.012,.012)));
        }
        for(double Y:{-158.,0.,158.})E.Box(At(.5*(X0+X1),Y,-13),V(.5*(X1-X0)+4.,7,7),FCoat(Wood.At(.26),Oak),Q);
        if(Bay)E.Box(At(431,0,-13),V(5,195,9),FCoat(Wood.At(.36),Oak),Q);
        else for(double S:{-1.,1.})
        {
            // These two are in plain view from the last ramp.
            E.Rod(At(24,S*118.,-330),At(198,S*156.,-20),9.5,Tone(200),10);
            E.Rod(At(24,S*118.,-150),At(120,S*150.,-20),7.,Tone(201),8);
        }
    }
    FEasel Post(Kit.Art(Legs),Kit),E(Kit.Art(Rail),Kit),Low(Kit.Art(Flank),Kit),Eye(Kit.Art(Scope),Kit),Flying(Kit.Ribbon(Rail),Kit);
    // Long legs in three lengths, spliced with rope, and braced where it helped.
    const double Tall=Root.Z+16.;
    for(double S:{-1.,1.})
    {
        TArray<FRing,TInlineAllocator<8>> Rings;
        for(int J=0;J<=6;++J)
        {
            const double T=J/6.;
            Rings.Add({At(396.+7.*sin(5.*T+S),S*164.+6.*sin(4.*T+2.*S),-18.-Tall*(1.-T)),FMath::Lerp(16.,11.,T)});
        }
        Post.Tube(Rings,10,.2,[&](int R,int J){return FCoat(Wood.At(.3+.05*R+Chance(Seed,400+R*11+J,-.1,.14)),.88f);});
        // Two thick turns of rope to a splice. Both ends of it close on the wood.
        for(int J:{2,4})
        {
            const double Bare=Rings[J].R-1.;
            const FBand Under[]={{-15.,Bare,150.,Cleft},{-7.5,17.4,90.,Rope},{0.,14.6,36.,Cleft}};
            const FBand Over[]={{0.,14.6,144.,Cleft},{7.5,17.4,90.,Rope},{15.,Bare,30.,Cleft}};
            Forge(Post,Rings[J].At,Q,Under,8);
            Forge(Post,Rings[J].At,Q,Over,8);
        }
        Post.Rod(At(24,S*150.,-.42*Root.Z),At(396,S*164.,-.4*Root.Z),7.,Tone(240),6);
    }
    for(int J=0;J<4;++J)
    {
        const double Z0=-30.-J*.235*Root.Z,Z1=Z0-.235*Root.Z;
        Post.Rod(At(396,-174,Z1),At(396,174,Z1+Chance(Seed,250+J,-9.,9.)),6.4,Tone(260+J),6);
        if(J!=2)Post.Rod(At(400,-166,Z0),At(400,166,Z1),4.8,Tone(270+J),5);
        if(J!=0)Post.Rod(At(392,166,Z0),At(392,-166,Z1),4.8,Tone(280+J),5);
    }
    // No two of the posts lean alike, and each was sawn off with a slant of its own.
    auto Stake=[&](FEasel& Easel,double X,double Y,int K)
    {
        Stud(Easel,At(X,Y,47),Q*Pose(0.,Chance(Seed,320+K,-.03,.03),Chance(Seed,340+K,-.03,.03)),5.,51.,
            Tone(300+K).Color,Ray(Tau*Chance(Seed,380+K))*.16);
    };
    for(int J=0;J<4;++J)Stake(E,426,184.-J*100.7,J);
    for(int J=0;J<2;++J)
    {
        Stake(E,230.+J*98.,185,J+4);
        Stake(E,224.+J*92.,-185,J+6);
        for(double S:{-1.,1.})Stake(Low,30.+J*84.,S*185.,J*2+(S>0.?9:8));
    }
    Stake(E,402,-185,14);
    E.Rod(At(426,-122,92),At(426,186,95),4.4,Tone(360),8);
    E.Rod(At(222,185,93),At(428,185,95),4.4,Tone(361),8);
    E.Rod(At(218,-185,94),At(406,-185,90),4.4,Tone(362),8);
    Swag(E,At(426,-118,52),At(426,184,54),10,1.8,Rope,6,5);
    for(double S:{-1.,1.})
    {
        Low.Rod(At(22,S*185.,94),At(202,S*185.,92),4.4,Tone(364),8);
        Swag(Low,At(26,S*185.,52),At(200,S*185.,52),9,1.8,Rope,5,5);
    }
    // The last post leans out over the edge. What is left of its rail hangs from the one
    // before it, and the wood is still pale where it tore.
    const V Gone(38,-32,62),Torn(25,-75,-76);
    Stud(E,At(449,-203,21),Q*FQuat::FindBetweenNormals(V::UpVector,Gone.GetSafeNormal()),5.,.5*Gone.Size(),Tone(366).Color,V::ZeroVector);
    const FQuat Drop=Q*FQuat::FindBetweenNormals(V::UpVector,Torn.GetSafeNormal());
    E.M.Lathe(E.World(At(427,-123,88)),0.,Torn.Size(),3.8,3.8,Tone(367),8,0.,Tau,E.Heading*Drop);
    const int Tear=E.M.P.Num();
    for(int J=0;J<8;++J)E.Put(At(452,-198,12)+Drop.RotateVector(Ray(Tau*J/8.)*3.8),Drop.RotateVector(Ray(Tau*J/8.,.5).GetSafeNormal()),Wood.At(.8));
    E.Put(At(452,-198,12)+Drop.RotateVector(V(1.6,.9,9.)),Drop.GetAxisZ(),Wood.At(.92));
    for(int J=0;J<8;++J)E.Face(Tear+J,Tear+(J+1)%8,Tear+8,Drop.RotateVector(Ray(Tau*(J+.5)/8.,.5)));
    // The mast is lashed to the corner post. A bent iron on it holds the lantern off the rail.
    E.Rod(At(427,186,60),At(430,188,262),6.,Tone(368),8);
    const FBand Tie[]={{-6.,5.2,165.,Cleft},{0.,9.4,90.,Rope},{6.,6.3,25.,Cleft}};
    Forge(E,At(426.7,185.2,62),Q,Tie,9);
    const FRing Arm[]={{At(431,186,214),2.9},{At(396,185.5,218.4),2.5},{At(371,185.1,220.6),2.3},{At(361.5,185,217.6),2.},{At(361,185,211),0.}};
    Cable(E,Arm,5,Iron);
    const FRing Hanger[]={{At(378,185,196),1.2},{At(378,185,219),1.2}};
    Cable(E,Hanger,5,Rope);
    Silk(Flying,At(430,188,252),Lee,210,17,FHue(0x7a1a2c,0xe2462f,0xff8a3c,0xffd27a,.02f),Seed+5u);
    Silk(Flying,At(430,188,214),Lee-Lift(.12),132,11,FHue(0x8a5a1c,0xf4b23a,0xffdb70,0xfff3b8,.02f),Seed+6u);
    // A glass on three legs, turned to the way in. The legs are let into a turned head, and an
    // iron clasp on a stem carries the glass just above that.
    const V Stand=At(352,70,0);
    const FCoat Worn(Dim(Iron.Color,1.35),.45f,.5f),Dull(Dim(Iron.Color,.6),.65f,.5f);
    const FBand Head[]={{100.,3.2,150.,FCoat(Wood.At(.34),Oak)},{103.4,6.2,94.,FCoat(Wood.At(.54),Oak)},{107.2,1.5,32.,FCoat(Wood.At(.66),Oak)}};
    Forge(Eye,Stand,Q,Head,10);
    for(int J=0;J<3;++J)
    {
        const V Toe=Stand+Ray(Yaw+Tau*J/3.)*30.7-Lift(2.5),Shin=Stand+Lift(105.)-Toe;
        Spar(Eye,Toe,FQuat::FindBetweenNormals(V::UpVector,Shin.GetSafeNormal()),Shin.Size(),2.8,2.1,Wood.At(.46),Wood.At(.62),8);
    }
    const FRing Stem[]={{Stand+Lift(106.),1.9},{Stand+Lift(113.),1.9}};
    Cable(Eye,Stem,6,Iron);
    // From the eye to the far end. A ring that is written twice is an edge, where the light starts
    // again. The beads have been rubbed bright, and the grooves beside them have gone dark.
    const V Heart=At(352,69.75,117.85);
    const FQuat Aim=Q*FQuat::FindBetweenNormals(V::UpVector,V(92,19.6,15).GetSafeNormal());
    const FCoat Rubbed(Dim(Brass.Color,1.25),.26f,.6f),Groove(Dim(Brass.Color,.5),.46f,.6f);
    const FCoat Lens(Hue(0xa8e4ee,.14f),.16f,.2f),Pupil(Dim(Iron.Color,.12),.2f,.2f);
    const FBand Ocular[]={{-43.2,0.,180.,Pupil},{-43.2,3.2,180.,Pupil},{-43.2,3.2,180.,Dull},{-42.5,4.7,126.,Worn},{-36.4,4.3,92.,Iron}};
    const FBand Barrel[]={{-36.8,3.9,170.,Groove},{-35.2,6.9,104.,Rubbed},{-33.,6.1,40.,Groove},{-33.,6.1,90.,Brass},{14.4,6.1,90.,Brass},
        {14.4,6.1,150.,Groove},{16.4,8.8,100.,Rubbed},{19.2,8.,42.,Groove},{19.2,8.,90.,Brass},{44.,8.,90.,Brass},
        {44.,8.,145.,Groove},{46.,9.3,96.,Brass},{51.2,8.8,34.,Rubbed},{50.2,6.9,-48.,Groove},{50.2,6.9,22.,Lens},{51.4,0.,0.,Lens}};
    const FBand Clasp[]={{-3.2,6.,150.,Dull},{0.,7.4,90.,Worn},{3.2,6.,30.,Dull}};
    Forge(Eye,Heart,Aim,Ocular,10);
    Forge(Eye,Heart,Aim,Barrel,14);
    Forge(Eye,Heart,Aim,Clasp,14);
    return Rail;
}

// Shear legs with a block still in the sling. The block goes when the legs do.
static void Hoist(FNightBuild& Kit,V Foot,double Yaw,const FHue& Wood,const FHue& Ore,uint32 Seed)
{
    const int Legs=Kit.Panel(EPart::Timber,190),Load=Kit.Panel(EPart::Masonry,150);
    Kit.RestOn(Load,Legs);
    const FQuat Q=Pose(Yaw),Spin=Pose(Yaw+.5,.05,-.04);
    auto At=[&](double X,double Y,double Z){return Foot+Q.RotateVector(V(X,Y,Z));};
    const V Toes[]={At(150,-158,-22),At(150,158,-22),At(-226,8,-22)},Head=At(0,0,618),Hung=At(6,0,178);
    const V Bulk(62,44,36);
    for(const V& Toe:Toes)Kit.Block(Legs,(Head+Toe)*.5,V(.5*(Head-Toe).Size(),9,9),Along(Head-Toe));
    Kit.Block(Load,Hung,Bulk,Spin);
    if(!FApp::CanEverRender())return;

    FEasel E(Kit.Art(Legs),Kit),Stone(Kit.Art(Load),Kit);
    const FCoat Rope(Hue(0xcfa46a),.9f),Cleft(Dim(Rope.Color,.5),.9f);
    const FCoat Iron(Hue(0x6b4a55),.6f,.5f),Worn(Dim(Iron.Color,1.35),.45f,.5f),Dull(Dim(Iron.Color,.6),.65f,.5f);
    auto Oaken=[&](double Tone){return FCoat(Wood.At(Tone),Oak);};
    for(int J=0;J<3;++J)
    {
        const V Run=(Head-Toes[J]).GetSafeNormal(),Out=(V::UpVector^Run).GetSafeNormal();
        TArray<FRing,TInlineAllocator<8>> Rings;
        for(int K=0;K<=5;++K)
        {
            const double T=K/5.;
            Rings.Add({FMath::Lerp(Toes[J],Head+Run*46.,T)+Out*(8.*sin(UE_DOUBLE_PI*T+J)),FMath::Lerp(13.,8.5,T)});
        }
        E.Tube(Rings,6,.2,[&](int R,int N){return FCoat(Wood.At(.34+.04*R+Chance(Seed,J*50+R*7+N,-.1,.14)),.88f);});
    }
    // Three turns of heavy rope hold the legs together. People look up into the lowest one, so
    // that is drawn in underneath.
    for(int J=0;J<3;++J)
    {
        const double R=19.-2.*J;
        const FBand Wrap[]={{-4.6,J?R-4.:9.5,J?145.:168.,Cleft},{0.,R+.3,90.,Rope},{4.6,R-4.,35.,Cleft}};
        Forge(E,Head+Lift(J*9.-12.),Q*Pose(0.,.12*(J-1)),Wrap,10);
    }

    // The windlass lies across two of the legs, in an iron staple on either. A drum is turned on
    // its axle, between two rims that are each one slice of a trunk.
    const V Axle=At(116,0,76);
    const FQuat Lie=Q*FQuat(V::ForwardVector,-UE_DOUBLE_HALF_PI),Turn=E.Heading*Lie;
    E.M.Lathe(E.World(Axle),-140.,140.,6.,6.,Oaken(.5),10,0.,Tau,Turn);
    E.M.Lathe(E.World(Axle),140.,140.,6.,0.,Oaken(.68),10,0.,Tau,Turn);
    E.M.Lathe(E.World(Axle),-40.,36.,8.,8.,Oaken(.56),12,0.,Tau,Turn);
    E.M.Lathe(E.World(Axle),-44.,-44.,5.8,13.,Oaken(.7),12,0.,Tau,Turn);
    E.M.Lathe(E.World(Axle),40.,40.,13.,5.8,Oaken(.7),12,0.,Tau,Turn);
    const FBand Left[]={{-44.,13.,145.,Oaken(.62)},{-41.2,13.8,80.,Oaken(.82)},{-39.6,7.8,18.,Oaken(.32)}};
    const FBand Right[]={{35.6,7.8,162.,Oaken(.32)},{37.2,13.8,100.,Oaken(.82)},{40.,13.,35.,Oaken(.62)}};
    Forge(E,Axle,Lie,Left,12);
    Forge(E,Axle,Lie,Right,12);
    for(double Y:{-122.5,127.})
    {
        const FBand Staple[]={{Y-3.2,5.7,150.,Dull},{Y,8.,90.,Worn},{Y+3.2,5.7,30.,Dull}};
        Forge(E,Axle,Lie,Staple,8);
    }
    // Two iron bars turn it. They go right through the axle, just clear of the legs.
    for(double S:{-1.,1.})
    {
        const FBand Bar[]={{-11.5,0.,180.,Iron},{-10.4,2.4,95.,Iron},{41.,2.5,90.,Worn},{45.4,3.2,70.,Worn},{47.4,0.,0.,Worn}};
        Forge(E,At(116,S*104.,76),Q*FQuat::FindBetweenNormals(V::UpVector,V(S*22.,0.,42.).GetSafeNormal()),Bar,6);
    }
    // Eight turns of rope lie side by side on the drum, and each is lit as half a round. The
    // outer two go down to the wood on their free side.
    constexpr int Turns=8;
    for(int J=0;J<Turns;++J)
    {
        const double Y=20.-5.6*J;
        const FCoat Crown(Dim(Rope.Color,Chance(Seed,520+J,.92,1.06)),.9f);
        const FBand Wrap[]={{Y-2.8,J+1==Turns?7.8:10.7,J+1==Turns?160.:143.,Cleft},{Y,12.7+Chance(Seed,500+J,-.2,.2),90.,Crown},
            {Y+2.8,J==0?7.8:10.7,J==0?20.:37.,Cleft}};
        Forge(E,Axle,Lie,Wrap,12);
    }

    // The line leaves the first of those turns on the side of whoever works it. It runs up, lies
    // over the sheave and ends inside the line that carries the load.
    const V Sheave=Head-Lift(46.);
    auto Over=[&](double A){return Sheave+Q.RotateVector(V(cos(A),0,sin(A)))*13.;};
    TArray<FRing,TInlineAllocator<12>> Line;
    Line.Add({At(126.4,20,78.4),2.});
    for(int J=0;J<=6;++J)Line.Add({Over((13.2+170.5*J/6.)*Deg),2.});
    const V Fall=Line.Last().At;
    Line.Add({Fall-Lift(2.5),0.});
    Cable(E,Line,5,Rope);
    // The sheave turns on a pin in a forged shackle, which hangs from the lashing.
    const FBand Groove[]={{-3.5,14.,50.,Worn},{0.,11.,90.,Dull},{3.5,14.,130.,Worn}};
    Forge(E,Sheave,Lie,Groove,14);
    for(double S:{-1.,1.})
    {
        const FBand Flank[]={{S*3.5,14.,90.-S*60.,Iron},{S*3.1,2.6,90.-S*88.,Dull}};
        const FBand Pin[]={{S*3.,3.,90.,Iron},{S*6.,2.8,90.-S*25.,Iron},{S*6.9,0.,90.-S*90.,Worn}};
        Forge(E,Sheave,Lie,Flank,14);
        Forge(E,Sheave,Lie,Pin,8);
    }
    static constexpr double Bow[][2]={{-5.,0.},{-5.,11.},{-2.8,18.4},{2.8,18.4},{5.,11.},{5.,0.}};
    TArray<FRing,TInlineAllocator<8>> Shackle;
    for(const auto& P:Bow)Shackle.Add({Sheave+Q.RotateVector(V(0,P[0],P[1])),1.3});
    Cable(E,Shackle,5,Iron);
    const FRing Shank[]={{Sheave+Lift(16.4),0.},{Sheave+Lift(18.8),2.2},{Head-Lift(8.),2.2}};
    Cable(E,Shank,5,Iron);

    const V Hook=Hung+Lift(Bulk.Z+62.);
    Stone.Hew(FStone(Hung,Bulk,Spin).Sides().Cut(V(1,1,-1),-9.).Cut(V(-1,1,1),-6.),Ore,4.5,Seed);
    // The line is spliced round the shank of a hook.
    const FRing Splice[]={{Fall,2.},{Hook+Lift(37.),2.},{Hook+Lift(29.),3.3},{Hook+Lift(20.),2.4},{Hook+Lift(18.5),0.}};
    Cable(Stone,Splice,5,Rope);
    static constexpr double Bend[][3]={{0.,22.,1.3},{0.,12.,1.6},{-4.6,6.2,1.9},{-5.3,.6,2.1},{-1.9,-3.4,2.2},{2.8,-2.8,2.1},{5.6,1.2,1.7},{6.6,6.4,0.}};
    TArray<FRing,TInlineAllocator<8>> Claw;
    for(const auto& P:Bend)Claw.Add({Hook+Q.RotateVector(V(P[0],0,P[1])),P[2]});
    Cable(Stone,Claw,5,Iron);
    // Two slings lie side by side in the hook. Each goes down both sides of the block, and its
    // ends are out of sight underneath.
    for(double S:{-1.,1.})
    {
        auto Side=[&](double Y,double Z){return Hung+Spin.RotateVector(V(S*35.,Y,Z));};
        auto Seat=[&](double Y){return Hook+Q.RotateVector(V(S*1.8,Y,.2));};
        const FRing Sling[]={{Side(-40.,-37.9),1.7},{Side(-45.5,-36.5),1.7},{Side(-45.5,36.5),1.7},{Seat(-2.2),1.7},
            {Seat(2.2),1.7},{Side(45.5,36.5),1.7},{Side(45.5,-36.5),1.7},{Side(40.,-37.9),1.7}};
        Cable(Stone,Sling,5,Rope);
    }
}

// ---- Dressing that the sites share.

// Scree along one face, a few shards that rolled further, and a fern.
struct FFoot
{
    int Id,Side;
    double From,To,Rise,Reach;
};
static void Skirt(FEasel& E,const FMassif& Rock,const FFoot& Foot,const FHue& Plant,uint32 Seed)
{
    const V Out=Rock.Way(Foot.Id,Foot.Side);
    const V A=Rock.Wall(Foot.Id,Foot.Side,Foot.From,0.,3.),B=Rock.Wall(Foot.Id,Foot.Side,Foot.To,0.,3.);
    const FHue& Ore=Rock.Beds.At(A+Lift(40.));
    Talus(E,A,B,Out,Foot.Rise,Foot.Reach,Ore,Rock.Beds.Cover,Seed);
    for(int J=0;J<3;++J)
    {
        const int Key=400+J*4;
        const double T=Chance(Seed,Key,.05,.95),Size=Chance(Seed,Key+1,9.,24.);
        Chip(E,FMath::Lerp(A,B,T)+Out*(Foot.Reach*Chance(Seed,Key+2,.6,1.35)),V(Size*1.3,Size,Size*.8),Tau*Chance(Seed,Key+3),Ore,Seed+uint32(J)*17u+1u);
    }
    Fern(E,FMath::Lerp(A,B,Chance(Seed,420,.15,.85))+Out*Chance(Seed,421,20.,50.),Chance(Seed,422,58.,96.),6,Plant,Seed+77u);
}
// A straw rope around a whole stack, hung with papers. It follows the nipped
// corners, so it lies on the rock all the way round.
static void Girdle(FEasel& E,FEasel& Veil,const FMassif& Rock,int Id,double Z,double Radius,uint32 Seed)
{
    const FStack& S=Rock.Stacks[Id];
    const FQuat Turn=S.Turn();
    auto Lie=[&](double A,double Out)
    {
        const double X=FMath::Abs(cos(A))/(S.Deep+Out),Y=FMath::Abs(sin(A))/(S.Wide+Out);
        const double Up=Z+7.*sin(3.*A+Seed%7);
        return S.Mid(Up)+Turn.RotateVector(Ray(A)*FMath::Pow(X*X*X*X+Y*Y*Y*Y,-.25));
    };
    constexpr int Links=20,Papers=7;
    TArray<FRing,TInlineAllocator<24>> Rings;
    for(int J=0;J<=Links;++J)Rings.Add({Lie(Tau*J/Links,Radius+4.),Radius*(J%2?1.06:.94)});
    E.Tube(Rings,6,.3,[&](int R,int J){return FCoat(Blend(Hue(0x9a6a44),Hue(0xf0d08c),(R+J)%2?.8:.35),.92f);});
    for(int J=0;J<Papers;++J)
    {
        const double A=Tau*(J+Chance(Seed,J,.2,.6))/Papers;
        Paper(Veil,Lie(A,2.*Radius+5.)-Lift(.6*Radius),Turn.RotateVector(Ray(A)),2.6*Radius);
    }
}
// A pole with two long silks. Returns its panel.
static int Mast(FNightBuild& Kit,V Foot,double Tall,V Lee,const FHue& First,const FHue& Second,uint32 Seed)
{
    const int Id=Kit.Panel(EPart::Prop);
    Kit.Block(Id,Foot+Lift(.5*Tall),V(9,9,.5*Tall));
    if(!FApp::CanEverRender())return Id;
    FEasel E(Kit.Art(Id),Kit),Flying(Kit.Ribbon(Id),Kit);
    const FHue Wood(0x321c30,0x7a4a42,0xb98260,0xe9c594),Ore(0x35304c,0x7c8392,0xb9bfb8,0xf0ebd6);
    Spar(E,Foot-Lift(10.),FQuat::Identity,Tall+10.,6.4,4.6,Wood.At(.36),Wood.At(.6),8);
    // A turned collar keeps the lines from sliding down, and a gilt ball sits on the end. Its
    // lowest ring closes on the pole. The sides are few, because one of these masts stands in the
    // gorge, and that site has hardly any triangles left to spend.
    const FBand Collar[]={{-26.4,4.6,158.,FCoat(Wood.At(.14),.8f)},{-23.,8.3,96.,FCoat(Wood.At(.34),.8f)},{-19.6,4.6,30.,FCoat(Wood.At(.24),.8f)}};
    Forge(E,Foot+Lift(Tall),FQuat::Identity,Collar,8);
    const FCoat Gilt(0xf5c25a,.34f,.62f,.3f),Under(Dim(Gilt.Color,.6),.42f,.62f),Crest(Dim(Gilt.Color,1.12),.28f,.62f);
    const FBand Ball[]={{-7.8,4.5,150.,Under},{-3.45,8.3,112.5,Gilt},{2.35,8.7,75.,Gilt},{7.15,5.5,37.5,Crest},{9.,0.,0.,Crest}};
    Forge(E,Foot+Lift(Tall+7.),FQuat::Identity,Ball,8);
    for(int J=0;J<4;++J)Chip(E,Foot+Ray(Tau*(J+Chance(Seed,J,-.2,.2))/4.)*17.,V(19,14,17),J*1.9,Ore,Seed+uint32(J)*5u);
    Silk(Flying,Foot+Lift(Tall-12.),Lee,.62*Tall,20,First,Seed+11u);
    Silk(Flying,Foot+Lift(Tall-66.),Lee-Lift(.15),.42*Tall,13,Second,Seed+12u);
    return Id;
}
// Flags on a cord between two panels. They come down when either of them does.
static void Bunting(FNightBuild& Kit,int First,int Second,V From,V To,double Sag,int Count,double Size,TConstArrayView<FHue> Dyes,uint32 Seed)
{
    const int Id=Kit.Tether(First,Second);
    if(!FApp::CanEverRender())return;
    FEasel E(Kit.Art(Id),Kit),Flying(Kit.Ribbon(Id),Kit);
    Cord(E,From,To,Sag,1.8,FCoat(Hue(0xcfa46a),.9f),12,3);
    Flags(Flying,From,To,Sag,Count,Size,Dyes,Seed);
}
// A pool, and the thread of water that keeps it full. Lip is where the water
// leaves the rock and Out is the way that it falls.
static void Spring(FEasel& E,V Pool,V Size,double Yaw,V Lip,V Out,const FHue& Ore,const FHue& Moss,uint32 Seed)
{
    static constexpr double Reach[]={1.,.6,0.},Rise[]={1.6,2.6,3.2};
    const C Depth[]={Hue(0x17505c,.02f),Hue(0x2a98a0,.05f),Hue(0x9be8da,.11f)};
    const FQuat Q=Pose(Yaw);
    E.Loft(3,14,true,true,0.,
        [&](int R,int J)
        {
            const double A=Tau*J/14.,Far=Reach[R]*(R==0?Chance(Seed,J,.88,1.1):1.);
            return Pool+Q.RotateVector(V(cos(A)*Far*Size.X,sin(A)*Far*Size.Y,Rise[R]));
        },
        [&](int R,int,V){return FCoat(Depth[R],.1f,.22f);});
    for(int J=0;J<14;++J)
    {
        const double A=Tau*(J+Chance(Seed,20+J,-.3,.3))/14.;
        const V Seat=Pool+Q.RotateVector(V(cos(A)*Size.X,sin(A)*Size.Y,0.))*1.05;
        Chip(E,Seat,V(Chance(Seed,40+J,24.,44.),Chance(Seed,60+J,18.,32.),Chance(Seed,80+J,13.,25.)),A,J%3?Ore:Moss,Seed+uint32(J)*11u);
    }
    // Three strands. They leave the lip together and part on the way down.
    static constexpr double Half[]={17.,8.,5.},Slide[]={0.,-36.,30.};
    const V Side=Out^V::UpVector;
    for(int S=0;S<3;++S)
        E.Loft(7,3,false,false,.2,
            [&](int R,int J)
            {
                const double T=R/6.;
                V P=Lip+Out*(5.+48.*FMath::Sqrt(T))+Side*(Slide[S]*(.6+.4*T)+(J-1)*Half[S]*(1.-.3*T)+Chance(Seed,100+S*30+R,-4.,4.));
                P.Z=FMath::Lerp(Lip.Z+5.,3.,T);
                return P;
            },
            [&](int R,int J,V){return FCoat(Blend(Hue(0x79d2d8,.07f),Hue(0xf0fffa,.16f),J==1?.85:.5*Chance(Seed,200+S*30+R*3+J)),.2f,.05f);});
    const V Splash=V(Lip.X,Lip.Y,3.8)+Out*52.;
    for(int J=0;J<2;++J)
        E.M.Lathe(E.World(Splash+Lift(.4*J)),0.,0.,32.+J*34.,28.+J*34.,FCoat(0xd8fff0,.14f,.1f,.5f),14);
}

// ---- Tea Terraces: the folded gorge.

// K is how thick the beds are, which goes with the size of a site.
static FBeds Folds(double K,double Swell,double Wave,double Bearing,double Phase)
{
    static constexpr FBed Pile[]={
        {260,0,0,.4},{150,-16,2,.2},{300,10,0,.9},{90,-20,2,.2},{240,14,1,.9},{330,-4,0,.35},{120,-18,2,.2},{280,12,0,.9},{110,14,1,.9},{360,-6,0,.35},
        {130,-20,2,.2},{260,12,1,.9},{340,-2,0,.35},{100,-18,2,.2},{300,12,0,.9},{150,14,1,.9},{380,-6,0,.35},{120,-16,2,.2},{320,10,0,.9},{420,0,0,.4}};
    FBeds Beds{{},{FHue(0x3b3953,0x7d9a90,0xbcd3b4,0xf2eed0),FHue(0x57445c,0xcab597,0xf0dfba,0xfff8e2),FHue(0x2c2242,0x57496e,0x8a7a98,0xcfc0cc)},
        FHue(0x23503f,0x3f8f48,0x94c94c,0xdcee86),.8,-700.*K,.02,-.015,Swell,Wave,Bearing,Phase,30.+45.*K,false};
    for(const FBed& Bed:Pile)Beds.Pile.Add({Bed.Thick*K,Bed.Out,Bed.Ore,Bed.Grown});
    return Beds;
}
// Two cliffs that nearly touch, and an arch where they once did. The way in runs
// along the foot of both into a hollow, and out again at the back. A stair of
// worn steps climbs behind the southern cliff to a shrine on its bluff.
static void Gorge(FNightBuild& Kit)
{
    constexpr uint32 Seed=0x6ea51u;
    // The north wall from the way in to the way out, then the south wall, the
    // stair and three free columns. The last eight only fill the massif.
    enum EStack{Porch,Shoulder,Prow,Brow,Elbow,Rear,Flank,Heel,Bluff,Weeper,Nape,Jamb,Nook,Landing,Plinth,Perch,Herald,Leaner,Warden};
    const FBeds Beds=Folds(1.,210.,3300.,28.,.45);
    const FMassif Rock{Beds,{
        {2200,480,8,330,300,1650,0,0,0,0,.1},
        {1560,760,-14,420,430,2650,1500,90,20,-60,1},
        {760,1060,10,470,520,3300,2000,120,60,-150,1},
        {-60,1240,-6,480,470,2950,1750,110,-40,-60,1},
        {-900,1010,24,470,460,2350,1250,120,40,-50,1},
        {-1500,540,52,440,400,2700,0,0,-60,-40,1},
        {-2200,330,20,430,380,1900,0,0,-30,-40,1},
        {-2780,160,5,300,330,1150,0,0,-20,-60,1},
        {1080,-1180,6,560,560,900,0,0,0,0,.05},
        {180,-1270,-10,480,500,1500,1135,110,-30,40,1},
        {-640,-1230,30,400,380,1900,0,0,20,60,1},
        {-1350,-1130,12,430,360,1350,0,0,-20,30,1},
        {-2150,-1420,-18,380,330,900,0,0,0,0,.9},
        {1800,-1720,0,230,230,470,0,0,0,0,.05},
        {1800,-1140,0,130,350,470,0,0,0,0,.05},
        {1790,-710,0,210,150,900,0,0,0,0,.05},
        {2780,520,16,155,135,1350,760,30,-70,-90,.9},
        {2950,-640,-24,120,125,1050,0,0,-150,60,.9},
        {-2950,-180,32,125,115,1500,820,24,90,-40,.9},
        {1350,1510,20,485,525,2300,0,0,0,0,1},
        {420,1830,-12,520,430,2750,0,0,0,0,1},
        {-560,1820,12,500,420,2050,0,0,0,0,1},
        {-1480,1400,35,470,430,1650,0,0,0,0,1},
        {2040,1165,-25,380,330,1150,0,0,0,0,1},
        {-2150,960,-15,400,330,1250,0,0,0,0,1},
        {700,-1990,-5,520,380,520,0,0,0,0,.8},
        {-300,-1888,18,480,360,1000,0,0,0,0,1}},Seed,19};
    const FArch Arch{V(640,-800,640),V(660,-420,2150),V(700,640,1330),240,150,230,120};
    const FRamp Stair[]={{V(2780,-1500,0),V(1980,-1700,470),130,543,-20},{V(1800,-1500,470),V(1800,-790,900),130,440,440}};
    const FBoulder Fallen[]={
        {V(1330,235,40),V(118,74,52),.5,.3},{V(-850,330,44),V(125,82,56),-.4,-.25},{V(-640,-600,38),V(96,70,50),.9,.2},{V(470,-640,34),V(84,60,44),-.2,-.3},
        {V(2860,262,46),V(110,84,58),1.1,.22},{V(-2720,-1030,42),V(116,76,54),-.7,.26},{V(-1960,-90,30),V(100,60,36),.35,-.28},
        // The outer face of the fold has shed a fan of broken rock. Keep the
        // inside of the curve open for the trail, the spring and the shrine.
        {V(1900,1700,275),V(411,352,412),-.51,.29},{V(1640,2140,107),V(307,220,200),.34,.2},
        {V(810,2200,491),V(408,353,614),.1,.193},{V(284,2440,191),V(460,245,288),.18,-.22},
        {V(-443,2220,112),V(335,260,176),-.21,.1},{V(-1430,1760,230),V(513,315,371),.57,-.46},
        {V(-2170,1210,87),V(304,278,148),.93,.14},{V(-960,-1700,316),V(283,291,431),.12,-.22},
        {V(-632,-2170,84),V(367,252,150),.39,.23},{V(1040,-1960,108),V(329,311,217),-.71,-.24}};
    const V Root(330,560,0),Lee=Kit.Heading.UnrotateVector(V(.912,.41,0.));

    const int Ground=Kit.Paving(true);
    Rock.Raise(Kit);
    Arch.Raise(Kit);
    for(const FRamp& Way:Stair)Way.Raise(Kit);
    for(const FBoulder& Stone:Fallen)Stone.Raise(Kit);
    Kit.Site.Block(Kit.At(Root+Lift(150.)),V(24,24,190),Kit.Turn());

    // The shrine on the bluff looks out over the way in, and strings of flags run
    // from its roof to a smaller one across the gorge and to a mast by the stair.
    const FHue Silks[]={FHue(0x7a1638,0xe03a4e,0xff7a5c,0xffc08a,.02f),FHue(0x8a4a16,0xf0a42c,0xffd25a,0xfff0a8,.02f),
        FHue(0x5a4a7a,0xe6dcf2,0xfff6ea,0xffffff,.02f),FHue(0x123c6a,0x2c86c4,0x6cc8e2,0xc8f2f0,.02f)};
    const FHue Straw(0x3a2a3c,0x9a8a86,0xd0c2ac,0xf6ecd2);
    FShrine Home{V(1250,-850,896),.3,1.},Far{V(2290,330,1645),-.39,.62};
    Home.Raise(Kit,Lee,Beds.Ores[1],Seed+1u);
    Far.Raise(Kit,Lee,Beds.Ores[1],Seed+2u);
    const V Post(1955,-600,896);
    const int Pole=Mast(Kit,Post,430.,Lee,Silks[0],Silks[1],Seed+3u);
    Bunting(Kit,Home.Roof,Far.Roof,Home.At(0,0,302),Far.At(0,0,302),130.,28,46.,Silks,Seed+4u);
    Bunting(Kit,Home.Roof,Pole,Home.At(40,0,290),Post+Lift(404.),46.,13,34.,Silks,Seed+5u);
    // The first lantern stands where the way to the stair parts from the way into the
    // gorge. Nothing stands on the axis of the plot, where the path is painted.
    Toro(Kit,V(2420,-560,0),.2,1.25,Straw,Beds.Cover);
    Toro(Kit,V(2690,-1300,0),-.3,1.1,Straw,Beds.Cover);
    Toro(Kit,V(1490,-612,896),.5,.9,Straw,Beds.Cover);

    // One chest in the hollow, one in the nook by the way out, one in the lee of
    // the stair. Every walk starts beyond the rock and well inside the plot, because
    // the land is only level that far.
    Kit.Chest(V(-380,470,0),-47.*Deg);
    Kit.Walk({V(3450,-150,0),V(2300,-330,0),V(1150,-110,0),V(0,60,0),V(-284.5,367.6,0)});
    Kit.Chest(V(-2080,-900,0),95.*Deg);
    Kit.Walk({V(-3400,-697,0),V(-2500,-650,0),V(-2085,-600,0),V(-2092.2,-760.5,0)});
    Kit.Chest(V(2100,-1130,0),0.);
    Kit.Walk({V(3330,-1008,0),V(2240,-1130,0)});
    if(!FApp::CanEverRender())return;

    const FHue Ivy(0x1d4a3a,0x2f8a4c,0x86c452,0xdff08a,.01f),Frond(0x1c4f3c,0x3c9a48,0xa2d450,0xeaf79a),Tea(0x17463a,0x2c7a40,0x74b544,0xcfe874),Azalea(0x5a1f4a,0xd4527e,0xf59ab0,0xffdfe0,.02f);
    FEasel E(Kit.Art(Ground),Kit),Green(Kit.Ribbon(Ground),Kit);
    Spring(E,V(75,-640,0),V(196,126,1),-.17,Rock.Ledge(Weeper,1,.41,0.),Rock.Way(Weeper,1),Beds.Ores[0],Beds.Cover,Seed+9u);
    Rock.Dress(E,333.,24100);
    Arch.Paint(E,Beds,Seed+10u);
    for(int J=0;J<2;++J)Stair[J].Paint(E,Beds,Seed+11u+uint32(J),26.);
    for(int J=0;J<UE_ARRAY_COUNT(Fallen);++J)Fallen[J].Paint(E,Beds.Ores[J%2],Seed+20u+uint32(J));

    // Pines on the crests lean out over the gorge.
    struct FTree{int Id;double Bearing,Out,Tall,Lean,Yaw;};
    static constexpr FTree Pines[]={{Bluff,-92,.4,620,170,40},{Bluff,-40,.6,470,130,-20},{Prow,-120,.4,470,150,-110},{Brow,-60,.4,430,130,-60},{Porch,70,.45,390,90,-20}};
    for(int J=0;J<UE_ARRAY_COUNT(Pines);++J)
        Pine(E,Rock.Crest(Pines[J].Id,Pines[J].Bearing,Pines[J].Out),Pines[J].Tall,Pines[J].Lean,Pines[J].Yaw*Deg,Seed+30u+uint32(J));
    Pine(E,Rock.Ledge(Prow,3,-.25),330.,170.,-84.*Deg,Seed+37u);
    Pine(E,Root,640.,150.,-120.*Deg,Seed+38u);

    static constexpr FFoot Feet[]={{Shoulder,3,-.9,.1,42,130},{Prow,3,-.8,.6,46,140},{Brow,3,-.2,.9,40,110},{Elbow,3,-.2,.8,36,88},{Rear,3,-.7,.5,44,120},
        {Porch,3,-.6,.5,34,100},{Bluff,1,-.5,.6,40,120},{Weeper,1,.62,1.,30,90},{Nape,0,-.8,.6,44,130},{Jamb,1,-.8,.5,36,100}};
    for(int J=0;J<UE_ARRAY_COUNT(Feet);++J)Skirt(E,Rock,Feet[J],Frond,Seed+50u+uint32(J)*3u);
    static constexpr double Rooted[][4]={{Porch,3,.75,84},{Shoulder,3,.6,72},{Prow,3,.85,90},{Rear,3,.75,88},{Weeper,1,.92,80},{Bluff,1,.86,76},{Plinth,0,.86,70},{Plinth,0,-.92,82},{Nook,0,.3,78}};
    for(int J=0;J<UE_ARRAY_COUNT(Rooted);++J)
        Fern(E,Rock.Wall(int(Rooted[J][0]),int(Rooted[J][1]),Rooted[J][2],0.,24.),Rooted[J][3],6,Frond,Seed+90u+uint32(J));
    static constexpr double High[][3]={{Prow,3,.5},{Prow,3,-.7},{Shoulder,3,.2},{Brow,3,-.4},{Elbow,3,0},{Weeper,1,.1}};
    for(int J=0;J<UE_ARRAY_COUNT(High);++J)
        Fern(E,Rock.Ledge(int(High[J][0]),int(High[J][1]),High[J][2],.45),92.,5,Frond,Seed+110u+uint32(J));

    // Vines over every ledge near the way through, and under the arch.
    static constexpr double Trails[][4]={{Prow,3,-.85,360},{Prow,3,-.5,520},{Prow,3,.05,300},{Prow,3,.35,440},{Prow,3,.65,620},{Prow,3,.92,380},{Shoulder,3,-.7,340},{Shoulder,3,-.2,460},
        {Shoulder,3,.4,300},{Shoulder,3,.85,420},{Brow,3,-.5,380},{Brow,3,.1,500},{Brow,3,.7,330},{Elbow,3,-.3,300},{Elbow,3,.4,420},{Weeper,1,-.75,340},{Weeper,1,.7,420}};
    for(int J=0;J<UE_ARRAY_COUNT(Trails);++J)
    {
        const int Id=int(Trails[J][0]),Side=int(Trails[J][1]);
        Spray(Green,Rock.Ledge(Id,Side,Trails[J][2],.04)+Lift(4.),Rock.Way(Id,Side),Trails[J][3],9,Ivy,38.,Seed+130u+uint32(J));
    }
    for(int J=0;J<3;++J)
        Spray(Green,Rock.Wall(Bluff,1,-.8+.36*J,899.,-3.),Rock.Way(Bluff,1),Chance(Seed,700+J,240.,400.),8,Ivy,34.,Seed+160u+uint32(J));
    for(int J=0;J<7;++J)
    {
        const double T=.3+.085*J,Hand=J%2?1.:-1.;
        V Side,Top;
        Arch.Frame(T,Side,Top);
        Spray(Green,Arch.Eave(T,Hand),Side*Hand,Chance(Seed,710+J,190.,430.),9,Ivy,36.,Seed+170u+uint32(J));
    }

    // Clipped tea along the back of the bluff, and azaleas where people stop.
    static constexpr double Rows[][3]={{690,-1400,-52},{830,-1550,-30},{1040,-1620,-6},{1270,-1610,14}};
    for(int J=0;J<UE_ARRAY_COUNT(Rows);++J)
        Pad(E,V(Rows[J][0],Rows[J][1],904),V(128,37,48),Rows[J][2]*Deg,Tea,Seed+180u+uint32(J),.04);
    Billow(E,V(1398,-1010,924),V(66,56,44),.4,Azalea,Seed+190u,0.,8);
    Billow(E,V(1090,-1010,920),V(52,46,38),1.4,Azalea,Seed+191u,0.,7);
    Billow(E,V(-170,-600,20),V(72,54,44),.2,Azalea,Seed+192u,0.,8);
    Billow(E,V(1690,-1880,492),V(58,50,42),.9,Azalea,Seed+193u,0.,7);

    // Flat stones mark the way through, set by many hands and never in line.
    static constexpr double Stones[][2]={{1950,-262},{1620,-205},{1330,-150},{1040,-100},{760,-50},{480,-12},{200,28},{-90,30},{-360,-68},{-640,-160},{-930,-255},{-1240,-352},{-1560,-430},{-1900,-520}};
    for(int J=0;J<UE_ARRAY_COUNT(Stones);++J)
    {
        const V At(Stones[J][0]+Chance(Seed,500+J,-16.,16.),Stones[J][1]+Chance(Seed,530+J,-24.,24.),0.);
        Chip(E,At,V(Chance(Seed,560+J,40.,58.),Chance(Seed,590+J,30.,42.),4.6),Chance(Seed,620+J)*Tau,Beds.Ores[J%3?0:1],Seed+200u+uint32(J));
        Tuft(E,At+Ray(Chance(Seed,650+J)*Tau)*Chance(Seed,680+J,60.,110.),Chance(Seed,740+J,22.,38.),6,Frond,Seed+220u+uint32(J));
    }
    Girdle(E,Green,Rock,Herald,430.,9.,Seed+240u);
}
// Two columns that have leant on each other ever since the rock between them went.
// The window under them looks into a small court with low folded beds behind it.
static void Sisters(FNightBuild& Kit)
{
    constexpr uint32 Seed=0x3c9d7u;
    enum EStack{Elder,Younger,Back,West,South,North,Shoulder,Slab};
    const FBeds Beds=Folds(.55,95.,1250.,20.,2.1);
    const FMassif Rock{Beds,{
        {250,420,18,190,170,1650,0,0,60,-330,1},
        {180,-420,-12,170,160,1280,0,0,40,250,1},
        {-620,560,24,330,260,1050,620,60,-20,-20,1},
        {-1040,120,-8,300,280,820,0,0,0,0,.9},
        {-1120,-370,14,300,250,560,0,0,0,0,.8},
        {-380,960,-10,320,240,780,0,0,0,0,1},
        {480,1020,12,240,220,620,0,0,0,0,1},
        {760,-760,30,200,150,300,0,0,0,0,.8}},Seed,8};
    const FBoulder Fallen[]={{V(600,440,34),V(92,64,44),.6,.25},{V(330,-700,32),V(84,60,42),-.5,-.2},{V(-740,-650,30),V(88,58,40),.3,.3},{V(-70,660,28),V(70,52,36),1.2,.2}};
    const V Lee=Kit.Heading.UnrotateVector(V(.912,.41,0.));
    const FHue Straw(0x3a2a3c,0x9a8a86,0xd0c2ac,0xf6ecd2);

    const int Ground=Kit.Paving(true);
    Rock.Raise(Kit);
    for(const FBoulder& Stone:Fallen)Stone.Raise(Kit);
    Toro(Kit,V(650,240,0),.15,1.15,Straw,Beds.Cover);
    // From the way in, the chest stands in the middle of the window.
    Kit.Chest(V(-540,-20,0),0.);
    Kit.Walk({V(2000,0,0),V(900,-10,0),V(250,-5,0),V(-400,-20,0)});
    if(!FApp::CanEverRender())return;

    const FHue Ivy(0x1d4a3a,0x2f8a4c,0x86c452,0xdff08a,.01f),Frond(0x1c4f3c,0x3c9a48,0xa2d450,0xeaf79a),Azalea(0x5a1f4a,0xd4527e,0xf59ab0,0xffdfe0,.02f);
    const FHue Silks[]={FHue(0x7a1638,0xe03a4e,0xff7a5c,0xffc08a,.02f),FHue(0x8a4a16,0xf0a42c,0xffd25a,0xfff0a8,.02f),FHue(0x5a4a7a,0xe6dcf2,0xfff6ea,0xffffff,.02f)};
    FEasel E(Kit.Art(Ground),Kit),Green(Kit.Ribbon(Ground),Kit);
    static constexpr double Stones[][2]={{120,-6},{430,8},{760,-24},{1080,6},{-170,-22},{-330,24}};
    for(int J=0;J<UE_ARRAY_COUNT(Stones);++J)
    {
        const V At(Stones[J][0],Stones[J][1]+Chance(Seed,500+J,-22.,22.),0.);
        Chip(E,At,V(Chance(Seed,520+J,42.,58.),Chance(Seed,540+J,31.,42.),4.6),Chance(Seed,560+J)*Tau,Beds.Ores[J%3?0:1],Seed+uint32(J));
        Tuft(E,At+Ray(Chance(Seed,580+J)*Tau)*Chance(Seed,600+J,60.,100.),Chance(Seed,620+J,22.,36.),6,Frond,Seed+10u+uint32(J));
    }
    Rock.Dress(E,255.,8400);
    for(int J=0;J<UE_ARRAY_COUNT(Fallen);++J)Fallen[J].Paint(E,Beds.Ores[J%2],Seed+20u+uint32(J));

    // The elder wears the rope. Silks have been tied to it by whoever passed.
    Girdle(E,Green,Rock,Elder,520.,9.,Seed+30u);
    for(int J=0;J<5;++J)
    {
        const V Knot=Rock.Wall(Elder,J<3?0:3,J<3?-.6+.55*J:-.1+.6*(J-3),512.,10.);
        Silk(Green,Knot,Lee*(.35+.1*J)+Rock.Way(Elder,J<3?0:3)*.35-Lift(.7),150.+J*26.,7.5,Silks[J%3],Seed+31u+uint32(J));
    }
    Pine(E,Rock.Crest(Back,-20,.4),430.,150.,-25.*Deg,Seed+40u);
    Pine(E,Rock.Crest(West,-50,.45),320.,90.,-60.*Deg,Seed+41u);

    static constexpr FFoot Feet[]={{Elder,0,-.8,.7,34,90},{Younger,2,-.7,.7,32,84},{Back,3,-.6,.6,38,100},{South,0,-.7,.7,34,96},{North,3,.2,.9,32,90}};
    for(int J=0;J<UE_ARRAY_COUNT(Feet);++J)Skirt(E,Rock,Feet[J],Frond,Seed+50u+uint32(J)*3u);
    for(int J=0;J<2;++J)Fern(E,Rock.Ledge(Back,3,-.4+.8*J,.5),78.,5,Frond,Seed+70u+uint32(J));
    for(int J=0;J<6;++J)
        Spray(Green,Rock.Wall(J<4?Younger:Elder,J<4?1:3,-.7+.42*(J%4),J<4?1190.:1370.,-2.),Rock.Way(J<4?Younger:Elder,J<4?1:3),Chance(Seed,700+J,150.,330.),8,Ivy,30.,Seed+80u+uint32(J));
    Billow(E,V(-430,-330,18),V(60,48,40),.3,Azalea,Seed+90u,0.,8);
    Billow(E,Rock.Crest(South,40,.5)+Lift(18.),V(54,46,36),1.2,Azalea,Seed+91u,0.,7);

    // Balanced stones, one for every safe journey.
    double Rise=0.;
    for(int J=0;J<5;++J)
    {
        const double Size=27.-4.6*J;
        Chip(E,V(-392.+2.*(J%2),186.-3.*(J%3),Rise),V(Size,Size*.82,Size*.62),J*1.7,Beds.Ores[J%3],Seed+100u+uint32(J));
        Rise+=Size*.5;
    }
}

// ---- Maple Vale: ochre beds on split granite.

// Stakes and two ropes on the open side of a ramp, to the right of whoever
// climbs it.
static void Handrail(FNightBuild& Kit,const FRamp& Way,double Start,double End,const FHue& Wood,uint32 Seed)
{
    const V Run=Way.To-Way.From,Side=(Run^V::UpVector).GetSafeNormal()*(Way.Half-10.);
    const V A=Way.From+Run*Start+Side,B=Way.From+Run*End+Side;
    const int Id=Kit.Panel(EPart::Timber,70);
    Kit.Block(Id,(A+B)*.5+Lift(50.),V(.5*(B-A).Size(),4,46),Along(B-A));
    if(!FApp::CanEverRender())return;
    FEasel E(Kit.Art(Id),Kit);
    const FCoat Rope(Hue(0xcfa46a),.9f);
    const int Stakes=FMath::Max(2,FMath::RoundToInt32((B-A).Size()/150.));
    V Last=A;
    for(int J=0;J<=Stakes;++J)
    {
        const V Foot=FMath::Lerp(A,B,double(J)/Stakes);
        const V Top=Foot+V(Chance(Seed,J,-6.,6.),Chance(Seed,20+J,-6.,6.),Chance(Seed,40+J,92.,110.));
        Peg(E,Foot-Lift(16.),Top,4.6,FCoat(Wood.At(Chance(Seed,60+J,.38,.7)),Oak),8);
        if(J>0)for(double Down:{9.,50.})Swag(E,Last-Lift(Down),Top-Lift(Down),9.,1.9,Rope,3,4);
        Last=Top;
    }
}
// A board that points along its own Y, forwards if Way is 1 and backwards if it is -1. X is its
// thickness. The edges are worn round on both sides, and no two boards were sawn quite alike.
// To the engraver either side is one piece with its edges, so the grain runs along the board.
static void Fingerboard(FEasel& E,V At,FQuat Q,V Half,double Way,C Tint,uint32 Seed)
{
    // Once round the outline from the lower corner of the tail. The tip is the third of these.
    constexpr int Corners=5;
    const FVector2D Plan[Corners]={{Chance(Seed,0,0.,2.)-Half.Y,-Half.Z},{Half.Y-Half.Z*Chance(Seed,1,1.05,1.3),-Half.Z},
        {Half.Y,Half.Z*Chance(Seed,2,-.12,.12)},{Half.Y-Half.Z*Chance(Seed,3,1.05,1.3),Half.Z},{Chance(Seed,4,0.,2.)-Half.Y,Half.Z}};
    FVector2D Out[Corners];
    for(int J=0;J<Corners;++J)
    {
        const FVector2D Edge=Plan[(J+1)%Corners]-Plan[J];
        Out[J]=FVector2D(Edge.Y,-Edge.X).GetSafeNormal();
    }
    auto Put=[&](double X,FVector2D P,V Look,double Light)
    {
        return E.Put(At+Q.RotateVector(V(X,Way*P.X,P.Y)),Q.RotateVector(V(Look.X,Way*Look.Y,Look.Z)),Dim(Tint,Light),Oak);
    };
    for(double S:{1.,-1.})
    {
        const int First=E.M.P.Num();
        for(int Ring=0;Ring<2;++Ring)for(int J=0;J<Corners;++J)
        {
            const FVector2D Bend=(Out[J]+Out[(J+Corners-1)%Corners]).GetSafeNormal();
            if(Ring==0)Put(S*(Half.X-.8),Plan[J],V(.94*S,.34*Bend.X,.34*Bend.Y),1.12);
            else Put(S*Half.X,Plan[J]-Bend*(2.2/(Bend|Out[J])),V(S,0,0),1.);
        }
        for(int J=0;J<Corners;++J)
        {
            const int Next=(J+1)%Corners;
            Patch(E,First+J,First+Next,First+Corners+Next,First+Corners+J);
        }
        for(int J=2;J<Corners;++J)E.Face(First+Corners,First+Corners+J-1,First+Corners+J,Q.GetAxisX()*S);
    }
    // The edge between them, darkest underneath and pale where the tail was sawn off.
    static constexpr double Light[Corners]={.78,1.04,1.04,.98,1.25};
    for(int J=0;J<Corners;++J)
    {
        const V Look(0,Out[J].X,Out[J].Y);
        const FVector2D Here=Plan[J],Next=Plan[(J+1)%Corners];
        const int K=Put(Half.X-.8,Here,Look,Light[J]);
        Put(Half.X-.8,Next,Look,Light[J]);
        Put(.8-Half.X,Next,Look,Light[J]);
        Put(.8-Half.X,Here,Look,Light[J]);
        Patch(E,K,K+1,K+2,K+3);
    }
}
// A finger post with a lamp, for whoever comes after dark.
static void Signpost(FNightBuild& Kit,V Foot,double Yaw,const FHue& Wood,const FHue& Ore,uint32 Seed)
{
    const int Id=Kit.Panel(EPart::Prop);
    const FQuat Q=Pose(Yaw);
    auto At=[&](double X,double Y,double Z){return Foot+Q.RotateVector(V(X,Y,Z));};
    Kit.Block(Id,At(0,0,116),V(10,10,122),Q);
    Kit.WorldWick(Id,Kit.At(At(0,54,178)),14.,0xff8a36,8);
    if(!FApp::CanEverRender())return;
    FEasel E(Kit.Art(Id),Kit);
    // The post leans a little, with one of its corners to the front. Its head is hewn to a low
    // point, which sheds the rain.
    const V Run(3,-4,250.2);
    const double Long=Run.Size();
    const FQuat Lean=Q*FQuat::FindBetweenNormals(V::UpVector,Run/Long);
    auto Up=[&](double Fore,double Rise){return At(0,0,-12)+Lean.RotateVector(V(Fore,0,Rise));};
    Spar(E,Up(0.,0.),Lean,Long,9.,7.6,Wood.At(.32),Wood.At(.5),10);
    const FBand Point[]={{0.,7.6,64.,FCoat(Wood.At(.5),Oak)},{2.5,5.3,36.,FCoat(Wood.At(.66),Oak)},{3.8,0.,0.,FCoat(Wood.At(.72),Oak)}};
    Forge(E,Up(0.,Long),Lean,Point,10);
    // The lantern hangs from a turn of rope round the arm.
    const FCoat Rope(Hue(0xcfa46a),.9f),Cleft(Dim(Rope.Color,.5),.9f);
    Peg(E,At(2,-6,224),At(2,63,229),3.4,FCoat(Wood.At(.6),Oak),8);
    const FRing Hanger[]={{At(0,54,194.6),1.1},{At(0,54,227),1.1}};
    Cable(E,Hanger,5,Rope);
    const FBand Wrap[]={{-2.3,3.,155.,Cleft},{0.,4.7,90.,Rope},{2.3,3.,25.,Cleft}};
    Forge(E,At(2,54,228.35),Q*FQuat::FindBetweenNormals(V::UpVector,V(0,69,5).GetSafeNormal()),Wrap,8);
    // Either board goes right through the post, further on the side that it points to. A peg
    // from the front holds it there.
    Fingerboard(E,At(9,-28,186),Q*Pose(.1,0.,.05),V(2.6,54,11),-1.,Wood.At(.78),Seed+30u);
    Fingerboard(E,At(9,18,154),Q*Pose(-.2,0.,-.07),V(2.6,47,10),1.,Wood.At(.68),Seed+31u);
    const FBand Trenail[]={{-.8,1.7,80.,FCoat(Wood.At(.6),Oak)},{.9,0.,0.,FCoat(Wood.At(.84),Oak)}};
    for(double Rise:{199.2,167.5})
        Forge(E,Up(9.-1.4*Rise/Long,Rise),Lean*FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector),Trenail,6);
    for(int J=0;J<4;++J)Chip(E,Foot+Ray(1.7*J+Chance(Seed,J))*19.,V(21,15,19),J*2.1,Ore,Seed+uint32(J)*5u);
}
// Leaves that have come to lie on the ground.
static void Litter(FEasel& E,V At,double Radius,int Count,const FHue& Tint,uint32 Seed)
{
    for(int J=0;J<Count;++J)
    {
        const double Tone=Chance(Seed,100+J,.4,.8);
        const V Seat=At+Ray(Chance(Seed,J)*Tau)*(Radius*FMath::Sqrt(Chance(Seed,50+J)))+Lift(1.2);
        Leaf(E,Seat,Ray(Chance(Seed,150+J)*Tau,Chance(Seed,200+J,0.,.22))*Chance(Seed,250+J,20.,40.),V::UpVector,Chance(Seed,300+J,10.,18.),Tint.At(Tone-.12),Tint.At(Tone+.12));
    }
}

// Floor is how high the granite stands at the middle of the site. K is how thick
// the beds are, which goes with its size.
static FBeds Layers(double K,double Floor,double DipX,double DipY)
{
    static constexpr FBed Pile[]={
        {1000,0,0,0},{560,4,0,0},{620,-2,0,.5},
        {120,-26,3,.1},{170,12,1,.6},{90,-14,2,.2},{230,14,1,.6},{64,8,5,.2},{110,-22,3,.1},{260,12,4,.55},{80,-12,2,.2},{190,8,1,.4},{130,-24,3,.1},
        {280,16,2,.6},{100,-10,4,.2},{210,12,1,.55},{90,-20,3,.1},{250,10,4,.5},{150,-12,2,.2},{300,12,1,.5},{400,0,2,.3}};
    FBeds Beds{{},{FHue(0x2d2b45,0x6d7390,0xaab0c0,0xe4e2e0),FHue(0x5a2c3c,0xd07a2a,0xf4b04a,0xffe2a0),FHue(0x56304a,0xc4823f,0xeeb965,0xffe6ae),
        FHue(0x35183a,0x74304a,0xa8525f,0xde957f),FHue(0x40203a,0xa34c3a,0xdd8150,0xf8c390),FHue(0x25444e,0x2f8076,0x6cbca0,0xc9edce)},
        FHue(0x6e2a26,0xd2571f,0xf79a2e,0xffd878),.16,Floor-2180.*K,DipX,DipY,28.,2600.,70.,1.2,30.+30.*K,true};
    for(const FBed& Bed:Pile)Beds.Pile.Add({Bed.Thick*K,Bed.Out,Bed.Ore,Bed.Grown});
    return Beds;
}

// ---- Maple Vale from close by.
//
// Dress draws a stack with one flat face to a block and a bed, which serves from
// across a vale. This cuts the same stacks for whoever stands at their foot, on one
// of their ledges or on a crown next door. The plan, the joints, the beds and the
// weather are the ones that Paint has, so the rock still stands around the boxes
// that stop a fighter. But there is more of it:
//
//  An edge is bevelled, by more on one block than on the next, and the open face
//  between two edges has posts of its own. A flake has come off many a face and
//  left a shallow dish.
//  A thick bed is laminated. Each lamina has a tone of its own and leans a little,
//  at the same heights all over the site. Granite has none. It breaks into flat
//  pieces, at heights that every block chooses for itself, and so does a pillar.
//  A brow is round where it is seen from close by.
//  Any two blocks have a joint between them, open or tight.
//  The rim of a crown is gnawed.
//
// How much of this a bed gets depends on who can come near it. From the ground up
// to head height and a little more it gets all of it, and so it does beside a level
// top that carries the ledge. Around a crown or a step, and on a pillar, the open
// face has no posts. Everything else keeps the edges and joints that Paint has.
// Rows of different kinds are joined post by post, so nothing gapes between them.
//
// The stone is unwrapped. A plate is one block of one bed, with the joints beside
// it and the ledge on top of it. Along it the stone is as long as each row, and up
// it as long as each column, so a cheek, a bevel and a tread get as much of it as a
// plain face does. A crown is unwrapped from above.
struct FPost
{
    FVector2D At,Out;       // on the foot plan, and the way out of it there
    int Block=INDEX_NONE;   // or none in a joint, which has a block before it and one after
    int Prior=INDEX_NONE,After=INDEX_NONE;
    double Hand=0.;         // from -1 at the left edge of its block to 1 at the right
    int Rank=0;             // 0 on an edge or in a joint, 1 where the bevel of an edge ends, 2 on the open face
    bool Nipped=false;
    double Slip=0.,Bevel=0.;// how far a joint lies back, and what an edge has lost
};
// One level line round a stack. It only has a place for the posts of its rank.
struct FCourse
{
    enum EKind{Foot,Seam,Brow,Shoulder,Lip,Brim};
    int Bed=0,Kind=Foot,Rank=0,Part=0;
    TArray<V> At;
    TArray<uint32> Sunk;
};
struct FCarver
{
    const FMassif& Rock;
    FEasel& Easel;
    FEasel& Soft;           // what lies loose on the rock goes here, and is never engraved
    double Bay,Pace;        // the most that a block is wide, and that an open face goes without a post
    // Kept for whatever grows on the rock afterwards.
    TArray<TArray<FPost>> Fences;
    TArray<TArray<FCourse>> Skins;
    TArray<TArray<double>> Miles;

    FCarver(const FMassif& Massif,FEasel& Stone,FEasel& Loose,double Block,double Post)
        :Rock(Massif),Easel(Stone),Soft(Loose),Bay(Block),Pace(Post)
    {
        Fences.SetNum(Rock.Stacks.Num());
        Skins.SetNum(Rock.Stacks.Num());
        Miles.SetNum(Rock.Stacks.Num());
    }

    // Whether two stacks stand within Pad of each other on the plan.
    bool Beside(int One,int Two,double Pad) const
    {
        for(int Way=0;Way<2;++Way)
        {
            const FStack& S=Rock.Stacks[Way?Two:One];
            const FStack& T=Rock.Stacks[Way?One:Two];
            const FBox2D Reach=FBox2D(FVector2D(-T.Deep,-T.Wide),FVector2D(T.Deep,T.Wide)).ExpandBy(Pad);
            for(int K=0;K<9;++K)
            {
                const V P=S.Mid(0.)+S.Turn().RotateVector(V((K%3-1)*S.Deep,(K/3-1)*S.Wide,0.));
                if(Reach.IsInside(FVector2D(T.Turn().UnrotateVector(P-T.Mid(0.)))))return true;
            }
        }
        return false;
    }
    // The other stacks that hide a point. A bevel, a dish or a gnawed rim lies deeper
    // than any joint that Paint cuts, so this asks for more rock around it than Under does.
    uint32 Buried(int Self,V P) const
    {
        uint32 Bits=0;
        for(int J=0;J<Rock.Stacks.Num();++J)
        {
            const FStack& S=Rock.Stacks[J];
            if(J==Self || P.Z>S.Top-1.1*S.Broken()-60.)continue;
            const V Arm=P-S.Mid(P.Z);
            if(Arm.SizeSquared2D()>FMath::Square(S.Deep+S.Wide))continue;
            const FBox2D Core=S.Plan(S.Set(P.Z+360.)).ExpandBy(-150.*S.Scale());
            if(Core.IsInside(FVector2D(S.Turn().UnrotateVector(Arm))))Bits|=1u<<J;
        }
        return Bits;
    }

    void Carve(int Self)
    {
        const FBeds& Beds=Rock.Beds;
        const FStack& S=Rock.Stacks[Self];
        const uint32 Grain=Rock.Seed+uint32(Self)*7919u,Site=Rock.Seed;
        const double Scale=S.Scale(),Girth=2.*FMath::Min(S.Deep,S.Wide),Broken=S.Broken();
        const bool Alone=Girth<400. && S.Ragged>.2;
        const FQuat Turn=S.Turn();
        const int Last=Beds.Pile.Num()-1;
        TArray<FPost>& Posts=Fences[Self];
        TArray<FCourse>& Courses=Skins[Self];
        TArray<double>& Mile=Miles[Self];
        Posts.Reset();
        Courses.Reset();
        Mile.Reset();

        // The plan that Paint has, with the same blocks on it for the same width.
        double Nip[4];
        for(int J=0;J<4;++J)Nip[J]=FMath::Min(183.,FMath::Min(S.Deep,S.Wide)*Chance(Grain,J,.28,.76));
        const FVector2D Corners[]={
            FVector2D(S.Deep,Nip[3]-S.Wide),FVector2D(S.Deep,S.Wide-Nip[0]),FVector2D(S.Deep-Nip[0],S.Wide),FVector2D(Nip[1]-S.Deep,S.Wide),
            FVector2D(-S.Deep,S.Wide-Nip[1]),FVector2D(-S.Deep,Nip[2]-S.Wide),FVector2D(Nip[2]-S.Deep,-S.Wide),FVector2D(S.Deep-Nip[3],-S.Wide)};
        // A plate begins in the joint before its block, or on the edge of a block that has none.
        TArray<int> Starts;
        int Blocks=0;
        for(int E=0;E<8;++E)
        {
            const FVector2D A=Corners[E],Run=Corners[(E+1)%8]-A;
            const double Long=Run.Size(),Gap=FMath::Min(8.,.12*Long)/Long;
            const FVector2D Out(Run.Y/Long,-Run.X/Long);
            const int Count=E%2?1:FMath::Clamp(FMath::RoundToInt32(Long/Bay),1,5);
            double From=0.;
            for(int J=0;J<Count;++J)
            {
                const double To=J+1==Count?1.:(J+1.+Chance(Grain,40+E*8+J,-.24,.24))/Count;
                const double Wide=(To-From-2.*Gap)*Long;
                const int Key=7000+Blocks*29;
                // An edge has lost more or less of itself, and a few have stayed keen.
                auto Worn=[&](int Side)
                {
                    const double Luck=Chance(Grain,Key+Side);
                    return Wide<36.?0.:FMath::Min(.22*Wide,FMath::Clamp(.05*Wide,5.,13.)*(Luck<.2?.3:Luck<.8?1.:1.7));
                };
                const double Near=Worn(0),Far=Worn(1);
                const int Inner=FMath::Clamp(FMath::RoundToInt32((Wide-Near-Far)/Pace)-1,0,6);
                auto Add=[&](double Along,int Rank,double Bevel)
                {
                    FPost& Post=Posts.AddDefaulted_GetRef();
                    Post.At=A+Run*(From+Gap+Along/Long);
                    Post.Out=Out;
                    Post.Block=Blocks;
                    Post.Hand=2.*Along/Wide-1.;
                    Post.Rank=Rank;
                    Post.Nipped=E%2>0;
                    Post.Bevel=Bevel;
                };
                if(Posts.IsEmpty() || Posts.Last().Block!=INDEX_NONE)Starts.Add(Posts.Num());
                Add(0.,0,Near);
                if(Near>0.)Add(Near,1,0.);
                for(int K=1;K<=Inner;++K)
                    Add(Near+(Wide-Near-Far)*(K+Chance(Grain,Key+10+K,-.28,.28))/(Inner+1.),2,0.);
                if(Far>0.)Add(Wide-Far,1,0.);
                Add(Wide,0,Far);
                if(J+1<Count)
                {
                    FPost& Joint=Posts.AddDefaulted_GetRef();
                    Joint.At=A+Run*To;
                    Joint.Out=Out;
                    Joint.Prior=Blocks;
                    Joint.After=Blocks+1;
                    Joint.Slip=Chance(Grain,110+E*8+J)<.55?Chance(Grain,300+Blocks,34.,62.):Chance(Grain,300+Blocks,8.,18.);
                    Starts.Add(Posts.Num()-1);
                }
                ++Blocks;
                From=To;
            }
        }
        const int N=Posts.Num(),Plates=Starts.Num();

        // What a step takes off one post, along its own way out.
        auto Shed=[&](const FPost& Post,double In){return Post.Out|(Post.At-S.Draw(Post.At,In));};
        // The weather of Paint, to the letter. Undercuts and sloping joints break the
        // straight outline, corners are rounded, and a ragged crown bows in.
        auto Place=[&](const FPost& Post,double Far,double Z,double In)
        {
            const FVector2D P=S.Draw(Post.At,In)+Post.Out*(Far+Shed(Post,In));
            const V WallPoint=S.Mid(Z)+Turn.RotateVector(V(P,0.));
            const double CrownWeight=Ease(440.,1750.,Z)*S.Ragged;
            const double Edge=(S.Wide+S.Deep)*.5;
            const double Corner=Ease(.42,.93,FMath::Min(FMath::Abs(Post.At.X)/S.Deep,FMath::Abs(Post.At.Y)/S.Wide));
            const double X=WallPoint.X,Y=WallPoint.Y;
            const double Cut=.61*sin(.0041*X-.0023*Y+.0033*Z)+.39*sin(.009*X+.005*Y+.0064*Z);
            const double Weather=.61*sin(.0037*Y+.0047*X-.005*Z)+.39*sin(.013*Y-.0019*X+.009*Z);
            const double Flake=(13.+19.*CrownWeight)*Cut+(12.+18.*Corner)*Weather;
            const double Round=Corner*(.137*Edge+30.*CrownWeight)*(.89-.31*Cut);
            const double Bow=CrownWeight*Ease(.58,1.,Z/S.Top)*Edge*.133;
            const FVector2D Erode=Post.Out*(Flake*Scale)-P.GetSafeNormal()*(Round+Bow);
            return WallPoint+Turn.RotateVector(V(Erode,0.));
        };

        constexpr double Never=1.e9;
        const double Core=Beds.Shift(S.X,S.Y);
        TArray<double> Shift,Crown,Held,Floor;
        auto Height=[&](int Block){return S.Top-Broken*Chance(Grain,200+Block);};
        for(int R=0;R<N;++R)
        {
            const FPost& Post=Posts[R];
            const V P=Place(Post,0.,0.,0.);
            const double Fold=48.*sin(P.X*.0045+P.Y*.0036)+26.*sin(P.X*.0089-P.Y*.0091);
            Shift.Add(Beds.Shift(P.X,P.Y)+Scale*Fold);
            Mile.Add(R?Mile.Last()+V::Dist2D(P,Place(Posts[R-1],0.,0.,0.)):977.*Self);
            double Top=FMath::Min(Height(Post.Prior),Height(Post.After))-.1*Broken;
            if(Post.Block!=INDEX_NONE)
            {
                // The rim of most blocks has lost a bite, somewhere along it.
                const int Key=7300+Post.Block*29;
                const double Gnaw=Chance(Grain,Key)<.62?Chance(Grain,Key+1,.1,.34):0.;
                const double Off=(Post.Hand-Chance(Grain,Key+2,-.8,.8))/Chance(Grain,Key+3,.35,.9);
                Top=Height(Post.Block)-Broken*Gnaw*FMath::Max(0.,1.-Off*Off);
            }
            Crown.Add(FMath::Max(Top,S.Top-1.1*Broken));
            Held.Add(Never);
        }
        double Sum=0.;
        for(const FBed& Bed:Beds.Pile){Floor.Add(Sum);Sum+=Bed.Thick;}

        // How far one bed stands off the plan at one post. A joint lies behind the
        // lower of its two blocks, so it is a cleft in every bed.
        auto Step=[&](int Row){return S.Set(Floor[Row]+Core+.5*Beds.Pile[Row].Thick);};
        auto Raw=[&](int Block,int Row,double Hand)
        {
            const int Key=400+Block*97;
            double Far=Beds.Pile[Row].Out+Chance(Grain,Key,-33.,24.)+Chance(Grain,Key+Row*5+1,-23.,23.)+Hand*Chance(Grain,Key+2,-19.,19.);
            if(Row>0 && Chance(Grain,Key+Row*5+3)<.1)Far-=Chance(Grain,Key+Row*5+4,36.,62.);
            return Far;
        };
        auto Set=[&](int R,int Row)
        {
            const FPost& Post=Posts[R];
            const double Far=Post.Block!=INDEX_NONE?Raw(Post.Block,Row,Post.Hand):FMath::Min(Raw(Post.Prior,Row,1.),Raw(Post.After,Row,-1.))-Post.Slip;
            return Far*Scale-Shed(Post,Step(Row));
        };

        // Where people come close, and how much of the rock they get to see there.
        struct FReach{double Low,High;int Rank;};
        TArray<FReach,TInlineAllocator<24>> Reaches;
        Reaches.Add({-1.e6,560.,2});
        Reaches.Add({S.Head()-420.,1.e6,S.Ragged<.2?2:1});
        if(S.Waist>0.)Reaches.Add({Rock.Rest(Self)-80.,Rock.Rest(Self)+440.,1});
        if(Alone)Reaches.Add({-1.e6,1.e6,1});
        for(int J=0;J<Rock.Stacks.Num();++J)
        {
            const FStack& Other=Rock.Stacks[J];
            if(J==Self || Other.Head()>S.Top-120. || !Beside(Self,J,240.))continue;
            Reaches.Add({Other.Head()-60.,Other.Head()+440.,Other.Ragged<.2?2:1});
        }

        // The courses, bed by bed. A block that has reached its crown stays as it is
        // while the beds of a taller neighbour go on past it.
        struct FSpan{int First,Count,Bed,Rank;};
        TArray<FSpan> Spans;
        for(int K=0;K<=Last;++K)
        {
            const FBed& Bed=Beds.Pile[K];
            bool Above=false,Shows=false;
            double Low=1.e9,High=-1.e9;
            for(int R=0;R<N;++R)
            {
                Above=Above || Floor[K]+Bed.Thick+Shift[R]>-10.;
                Shows=Shows || Floor[K]+Shift[R]<Crown[R];
                Low=FMath::Min(Low,Floor[K]+Shift[R]);
                High=FMath::Max(High,Floor[K]+Bed.Thick+Shift[R]);
            }
            if(!Above)continue;
            if(!Shows)break;
            int Rank=0;
            for(const FReach& Reach:Reaches)if(Low<Reach.High && High>Reach.Low)Rank=FMath::Max(Rank,Reach.Rank);
            const double Give=FMath::Min(15.,.22*Bed.Thick)*FMath::Max(Scale,.6),In=Step(K);
            const bool Hard=Bed.Out>=-9.,Bare=Beds.Granite && Bed.Ore==0,Own=Bare || Alone;
            const bool Browed=Hard && (Rank>0 || Floor[K]+Core<1800.);
            const int Seams=Rank==0?0:!Hard?Rank-1:Rank==1?FMath::Clamp(FMath::RoundToInt32(Bed.Thick/130.)-1,0,2):
                FMath::Clamp(FMath::RoundToInt32(Bed.Thick/(Bare?95.:70.))-1,1,7);
            const double Tall=Browed?Bed.Thick-Give:Bed.Thick;
            // Where one block breaks, and how deep. A lamina is the same everywhere.
            auto Share=[&](int Block,int Part)
            {
                return (Part+Chance(Own?Grain:Site,Own?62000+(Block*40+K)*8+Part:50000+K*41+Part*7,-.3,.3))/(Seams+1.);
            };
            auto Bite=[&](int Block,int Part,bool Nipped)
            {
                const int Key=63000+(Block*40+K)*8+Part;
                if(Alone)return Chance(Grain,Key,.02,Nipped?.16:.1)*.5*Girth;
                return Chance(Grain,Key,3.,24.)*Scale;
            };
            // Granite that was split by hand is flat, and still shows the holes.
            auto Split=[&](int Block){return Bare && Chance(Grain,64000+(Block*40+K)*8+6)<.3;};
            // The dish that a flake has left on the face of one block, or 0.
            auto Dish=[&](const FPost& Post,double T)
            {
                const int Key=64000+(Post.Block*40+K)*8;
                if(Chance(Grain,Key)>.42 || Split(Post.Block))return 0.;
                const double Across=(Post.Hand-Chance(Grain,Key+1,-.6,.6))/Chance(Grain,Key+2,.4,.85);
                const double Up=(T-Chance(Grain,Key+3,.25,.75))/Chance(Grain,Key+4,.3,.6);
                return Chance(Grain,Key+5,5.,14.)*Scale*FMath::Max(0.,1.-Across*Across-Up*Up);
            };
            struct FRung{int Kind,Part;};
            TArray<FRung,TInlineAllocator<12>> Rungs;
            Rungs.Add({FCourse::Foot,0});
            for(int J=1;J<=Seams;++J)Rungs.Add({FCourse::Seam,J});
            if(Browed)Rungs.Add({FCourse::Brow,Seams});
            if(Browed && Rank==2)Rungs.Add({FCourse::Shoulder,Seams});
            Rungs.Add({FCourse::Lip,Seams});
            Spans.Add({Courses.Num(),Rungs.Num(),K,Rank});
            for(const FRung& Rung:Rungs)
            {
                FCourse& Course=Courses.AddDefaulted_GetRef();
                Course.Bed=K;
                Course.Kind=Rung.Kind;
                Course.Rank=Rank;
                Course.Part=Rung.Part;
                Course.At.SetNumZeroed(N);
                Course.Sunk.SetNumZeroed(N);
                for(int R=0;R<N;++R)
                {
                    const FPost& Post=Posts[R];
                    if(Post.Rank>Rank)continue;
                    const bool Joint=Post.Block==INDEX_NONE;
                    double Rise=0.,Off=Set(R,K);
                    if(Rung.Kind==FCourse::Foot)Off-=5.*Scale;
                    else if(Rung.Kind==FCourse::Seam)
                    {
                        const double T=Joint?.5*(Share(Post.Prior,Rung.Part)+Share(Post.After,Rung.Part)):Share(Post.Block,Rung.Part);
                        Rise=Tall*T;
                        if(!Hard)Off-=Chance(Site,51000+K*41+Rung.Part*7,4.,9.)*Scale;
                        else if(!Own)Off+=Chance(Site,51000+K*41+Rung.Part*7,-6.,3.)*Scale;
                        else Off-=Joint?.5*(Bite(Post.Prior,Rung.Part,false)+Bite(Post.After,Rung.Part,false)):Bite(Post.Block,Rung.Part,Post.Nipped);
                        if(Rank==2 && !Joint)
                        {
                            Off-=Dish(Post,T);
                            if(Post.Rank==2 && !Split(Post.Block))Off+=Chance(Grain,65000+R*61+K*7+Rung.Part,-2.5,2.5);
                        }
                    }
                    else if(Rung.Kind==FCourse::Brow)Rise=Tall;
                    else if(Rung.Kind==FCourse::Shoulder){Rise=Bed.Thick-.38*Give;Off-=.3*Give;}
                    else{Rise=Bed.Thick;Off-=.9*Give;}
                    if(Rank>0 && !Joint && Post.Rank==0)
                        Off-=Post.Bevel*Chance(Grain,66000+(Post.Block*40+K)*2+(Post.Hand>0.?1:0),.75,1.25);
                    const double Z=FMath::Clamp(Floor[K]+Shift[R]+Rise,-40.,Crown[R]);
                    Off+=20.*Scale*FMath::Square(1.-FMath::Clamp(Z/210.,0.,1.));
                    if(Held[R]<Never)Off=Held[R];
                    else if(Z>=Crown[R])Held[R]=Off;
                    Course.At[R]=Place(Post,Off,Z,In);
                    Course.Sunk[R]=Buried(Self,Course.At[R]);
                }
            }
        }
        if(Spans.IsEmpty())return;

        // The rim leans in to the level of the box, as it does in Paint. Only this
        // much of a crown is broken, because people will land on the rest.
        const V Peak=S.Mid(S.Head());
        {
            const int Under=Courses.Num()-1;
            FCourse& Brim=Courses.AddDefaulted_GetRef();
            const FCourse& Rim=Courses[Under];
            Brim.Bed=Rim.Bed;
            Brim.Kind=FCourse::Brim;
            Brim.Rank=Rim.Rank;
            Brim.At.SetNumZeroed(N);
            Brim.Sunk.SetNumZeroed(N);
            for(int R=0;R<N;++R)
            {
                if(Posts[R].Rank>Rim.Rank)continue;
                V P=FMath::Lerp(Rim.At[R],Peak,.22);
                P.Z=FMath::Lerp(Rim.At[R].Z,Peak.Z,.78)+Chance(Grain,40000+R,-8.,10.)*FMath::Min(1.,S.Ragged+.2);
                Brim.At[R]=P;
                Brim.Sunk[R]=Buried(Self,P);
            }
        }

        // Paint. A strip is the face of one lamina, the round of a brow, a ledge with
        // the foot of whatever stands on it, or the rim of the crown. Each has corners
        // of its own, so a tone ends where its lamina does. Ochre and chlorite stain
        // the beds next to them, and a vein can pinch out altogether.
        enum EStrip{OnFace,OnBrow,OnLedge,OnCrown};
        auto Ink=[&](int K,int R,int Strip,int Part,bool Upper,V P)
        {
            const FBed& Bed=Beds.Pile[K];
            const FPost& Post=Posts[R];
            const bool Joint=Post.Block==INDEX_NONE,Own=Alone || (Beds.Granite && Bed.Ore==0);
            const int Key=2000+(Joint?R+500:Post.Block)*131+K;
            // What the bed above leaves of this one to stand on. Under an overhang it is dark.
            const double Shelf=K<Last?Set(R,K)-Set(R,K+1):40.,Wide=Ease(7.,38.,Shelf);
            double Tone=Strip==OnFace?(Upper?.5:.33):Strip==OnBrow?(Upper?.78:.6):Strip==OnLedge?(Shelf<0.?.3:.72):Upper?.68:.74;
            Tone+=Chance(Grain,Key,-.115,.115)+.057*P.Z/3200.;
            if(Strip==OnFace)Tone+=Own?Chance(Grain,Key+977*(Part+1),-.09,.09):Chance(Site,52000+K*41+Part*7,-.1,.1);
            if(Joint)Tone-=.24;
            else if(Strip==OnFace)
            {
                // A rubbed edge catches the light. Rain that ran through the leaves on a
                // ledge has left the face under it darker, in streaks.
                if(Post.Rank<2)Tone+=Post.Rank?.07:.04;
                Tone-=.12*Bed.Grown*Wide*Ease(.45,.9,Chance(Grain,9100+R*13));
            }
            Tone*=.58+.42*Ease(-10.,180.,P.Z);
            double Lush=Strip==OnCrown?(Upper?.8:.3)*Chance(Grain,Key+9000,.5,1.):Strip==OnLedge?.95*Bed.Grown*Wide:
                Strip==OnBrow?(Upper?.5:.25*Chance(Grain,Key+9000))*Bed.Grown*Wide:0.;
            Lush=FMath::Max(Lush,Beds.Damp*(1.-Ease(40.,560.,P.Z))*Chance(Grain,Key+15000+Strip*7000,.1,1.));
            const double Deposit=.53+.39*sin(P.X*.0037-P.Y*.0026+.0022*P.Z)+.24*sin(.004*P.Y+.007*P.X-.0063*P.Z);
            const int Host=Bed.Ore==0?0:Beds.Granite?2:0;
            const double Vein=Ease(.04,.82,Deposit),Tint=Tone*(.9+.1*Vein);
            const C Pigment=Blend(Beds.Ores[Host].At(Tint),Beds.Ores[Bed.Ore].At(Tint),.1+.9*Vein);
            return FCoat(Blend(Pigment,Beds.Cover.At(.24+.6*Tone),Lush*FMath::Clamp(Deposit+.22,.08,.94)),Joint?.92f:Strip==OnFace?.9f:.87f);
        };

        // Plates. X is counted along each row from the joint that the plate begins in,
        // and Y up each column from the foot of the bed.
        struct FMark{double X=0.,Y=0.;V Way=V::ZeroVector;bool Here=false;};
        using FRow=TArray<int,TInlineAllocator<32>>;
        FPlate Plate;
        TArray<FMark> Marks;
        FRow Low,LowMark,High,HighMark,Welded;
        for(int Run=0;Run<Plates;++Run)
        {
            const int West=Starts[Run],Cols=(Run+1<Plates?Starts[Run+1]:Starts[0]+N)-West+1;
            const int Block=Posts[West].Block!=INDEX_NONE?Posts[West].Block:Posts[West].After;
            auto Post=[&](int Q){return (West+Q)%N;};
            // The two edges of the block, and where its bevels end if it has any.
            int Edge[2]={INDEX_NONE,INDEX_NONE},Flat[2]={INDEX_NONE,INDEX_NONE};
            for(int Q=0;Q<Cols;++Q)
            {
                const FPost& Each=Posts[Post(Q)];
                if(Each.Block!=Block || Each.Rank>1)continue;
                int* Pair=Each.Rank?Flat:Edge;
                if(Pair[0]==INDEX_NONE)Pair[0]=Q;
                Pair[1]=Q;
            }
            for(const FSpan& Span:Spans)
            {
                const int K=Span.Bed,Lines=Span.Count+1,Top=Lines-1;
                const FBed& Bed=Beds.Pile[K];
                auto Line=[&](int I)->const FCourse&{return Courses[Span.First+I];};
                Marks.Reset();
                Marks.SetNum(Lines*Cols);
                for(int I=0;I<Lines;++I)
                {
                    const FCourse& Course=Line(I);
                    double Along=Mile[West];
                    int Before=INDEX_NONE;
                    for(int Q=0;Q<Cols;++Q)
                    {
                        const int R=Post(Q);
                        if(Posts[R].Rank>Course.Rank)continue;
                        if(Before!=INDEX_NONE)Along+=V::Dist(Course.At[R],Course.At[Post(Before)]);
                        Marks[I*Cols+Q].Here=true;
                        Marks[I*Cols+Q].X=Along;
                        Before=Q;
                    }
                    Before=INDEX_NONE;
                    for(int Q=0;Q<Cols;++Q)
                    {
                        if(!Marks[I*Cols+Q].Here)continue;
                        int Next=Q+1;
                        while(Next<Cols && !Marks[I*Cols+Next].Here)++Next;
                        const FPost& Own=Posts[Post(Q)];
                        Marks[I*Cols+Q].Way=(Course.At[Post(Next<Cols?Next:Q)]-Course.At[Post(Before==INDEX_NONE?Q:Before)])
                            .GetSafeNormal(1.e-6,Turn.RotateVector(V(-Own.Out.Y,Own.Out.X,0.)));
                        Before=Q;
                    }
                }
                for(int Q=0;Q<Cols;++Q)
                {
                    if(!Marks[Q].Here)continue;
                    const int R=Post(Q);
                    double Up=Line(0).At[R].Z;
                    Marks[Q].Y=Up;
                    for(int I=1;I<Lines && Marks[I*Cols+Q].Here;++I)
                    {
                        Up+=V::Dist(Line(I).At[R],Line(I-1).At[R]);
                        Marks[I*Cols+Q].Y=Up;
                    }
                }
                // A post that only the bed above has. It counts from between its neighbours.
                for(int Q=0;Q<Cols;++Q)
                {
                    if(Marks[Q].Here || !Marks[Top*Cols+Q].Here)continue;
                    int A=Q,B=Q;
                    while(!Marks[A].Here)--A;
                    while(!Marks[B].Here)++B;
                    const FMark& From=Marks[Top*Cols+A];
                    const FMark& To=Marks[Top*Cols+B];
                    const double T=(Marks[Top*Cols+Q].X-From.X)/FMath::Max(1.,To.X-From.X);
                    const V Below=FMath::Lerp(Line(Top-1).At[Post(A)],Line(Top-1).At[Post(B)],T);
                    Marks[Top*Cols+Q].Y=FMath::Lerp(Marks[(Top-1)*Cols+A].Y,Marks[(Top-1)*Cols+B].Y,T)+V::Dist(Line(Top).At[Post(Q)],Below);
                }

                Plate.Reset();
                Welded.Reset();
                for(int I=0;I<Top;++I)
                {
                    const FCourse& Under=Line(I);
                    const int Strip=Under.Kind==FCourse::Lip?(&Span==&Spans.Last()?OnCrown:OnLedge):
                        Under.Kind==FCourse::Brow || Under.Kind==FCourse::Shoulder?OnBrow:OnFace;
                    auto Row=[&](int J,bool Upper,FRow& Ids,FRow& Places)
                    {
                        const FCourse& Course=Line(J);
                        Ids.Reset();
                        Places.Reset();
                        for(int Q=0;Q<Cols;++Q)
                        {
                            const FMark& Mark=Marks[J*Cols+Q];
                            if(!Mark.Here)continue;
                            const int R=Post(Q);
                            const FCoat Coat=Ink(K,R,Strip,Under.Part,Upper,Course.At[R]);
                            Ids.Add(Plate.Spot(Course.At[R],Mark.Way,FVector2D(Mark.X,Mark.Y),Coat.Color,Coat.Rough,Course.Sunk[R],
                                !Upper && Welded.IsValidIndex(Q)?Welded[Q]:INDEX_NONE));
                            Places.Add(Q);
                        }
                    };
                    Row(I,false,Low,LowMark);
                    Row(I+1,true,High,HighMark);
                    Welded.Init(INDEX_NONE,Cols);
                    for(int J=0;J<High.Num();++J)Welded[HighMark[J]]=High[J];
                    Plate.Zip(Low,LowMark,High,HighMark);
                }
                Easel.Seat(Plate,.82);

                const double Give=FMath::Min(15.,.22*Bed.Thick)*FMath::Max(Scale,.6);
                const int Brow=Span.Count-(Span.Rank==2?3:2);
                // The half rounds of a row of drill holes, down the piece that hangs from the brow.
                if(Span.Rank==2 && Beds.Granite && Bed.Ore==0 && Flat[0]!=INDEX_NONE && Flat[1]>Flat[0] && Brow>0 && Line(Brow).Kind==FCourse::Brow &&
                   Chance(Grain,64000+(Block*40+K)*8+6)<.3)
                {
                    const int RA=Post(Flat[0]),RB=Post(Flat[1]);
                    const V A=Line(Brow).At[RA],B=Line(Brow).At[RB],Fall=Line(Brow-1).At[RA]-A;
                    const V Lit=(Fall^(Line(Brow-1).At[RB]-Line(Brow-1).At[RA])).GetSafeNormal();
                    if((B-A).Size()>130. && Fall.Size()>40. && A.Z>20. && !(Line(Brow).Sunk[RA]&Line(Brow).Sunk[RB]))
                        Drills(Easel,FMath::Lerp(A,B,.07),FMath::Lerp(A,B,.93),Fall.GetSafeNormal(),Lit,31.,FMath::Min(190.,.9*Fall.Size()),Beds.Ores[0],Grain+uint32(Block*61+K));
                }

                // Leaves drift on a ledge that is wide enough, and hang over its edge in
                // one fold for each block. The hem never comes down level. A few of them
                // have caught there by the stalk and still move.
                if(Span.Rank==0 || K==Last || Edge[0]==INDEX_NONE || Edge[1]==Edge[0])continue;
                const int RA=Post(Edge[0]),RB=Post(Edge[1]),Key=30000+Block*173+K*11;
                const double Rim=Floor[K]+Bed.Thick,Shelf=.5*(Set(RA,K)+Set(RB,K)-Set(RA,K+1)-Set(RB,K+1));
                const FCourse& Lip=Line(Span.Count-1);
                if(Shelf<11. || Rim+FMath::Min(Shift[RA],Shift[RB])<70. || Chance(Grain,Key)>Bed.Grown || (Lip.Sunk[RA]&Lip.Sunk[RB]) ||
                   Rim+FMath::Max(Shift[RA],Shift[RB])>FMath::Min(Crown[RA],Crown[RB])-12.)continue;
                constexpr int Folds=6;
                const V Out=Turn.RotateVector(V(Posts[RA].Out,0.));
                const double Proud=.9*Give+7.+.5*(Posts[RA].Bevel+Posts[RB].Bevel);
                FSheet Drift;
                for(int Row=0;Row<3;++Row)for(int J=0;J<Folds;++J)
                {
                    const bool End=J==0 || J==Folds-1;
                    const double Drip=FMath::Min(.74*Bed.Thick,Chance(Grain,Key+J+1,34.,124.))*(End?.34:1.);
                    const V On=FMath::Lerp(Lip.At[RA],Lip.At[RB],J/(Folds-1.));
                    const V P=Row==0?On+Out*(Proud-1.)-Lift(Give+Drip):Row==1?On+Out*Proud-Lift(.4*Give):On-Out*FMath::Max(4.,FMath::Min(Shelf,34.)-.9*Give)+Lift(5.);
                    const double Tone=(Row==0?.2:Row==1?.58:.76)+Chance(Grain,Key+J+7,-.07,.07);
                    Drift.Knot(P,Beds.Cover.At(Tone),.96,0.,Buried(Self,P));
                    if(Row || End || J%2)continue;
                    const double Long=Chance(Grain,Key+J+13,26.,44.);
                    Leaf(Soft,P+Out*2.,(Lift(-1.)+Out*.25).GetSafeNormal()*Long,Out,.46*Long,Beds.Cover.At(Tone+.2),Beds.Cover.At(Tone+.5),.06,.5);
                }
                for(int Row=0;Row<2;++Row)for(int J=0;J+1<Folds;++J)
                {
                    const int A=Row*Folds+J;
                    Drift.Quad(A,A+1,A+1+Folds,A+Folds);
                }
                Easel.Lay(Drift,.3);
            }
        }

        // The crown, unwrapped from above. It thins out towards the middle: every post
        // on the brim, then the edges and joints, then one corner to a plate and a tip.
        const FCourse& Brim=Courses.Last();
        const FCourse& Rim=Courses[Courses.Num()-2];
        const FHue& Ore=Beds.Ores[Beds.Pile[Brim.Bed].Ore];
        TArray<int> Rings[3],Places[3];
        Plate.Reset();
        for(int Ring=0;Ring<3;++Ring)
        {
            for(int R=0;R<N;++R)
            {
                if(Posts[R].Rank>FMath::Min(Brim.Rank,Ring?1:2) || (Ring==2 && !Starts.Contains(R)))continue;
                V P=Brim.At[R];
                C Tint=Ink(Brim.Bed,R,OnCrown,0,true,P).Color;
                if(Ring)
                {
                    P=FMath::Lerp(Rim.At[R],Peak,Ring==1?.62:.86);
                    P.Z=Peak.Z+Chance(Grain,40300+Ring*300+R,-8.,10.)*FMath::Min(1.,S.Ragged+.2)*(Ring==1?1.:.5);
                    // Leaves lie in drifts on bare rock, thicker in one place than in the next.
                    const double Patch=.5+.5*sin(P.X*.011+P.Y*.007+Self)*sin(P.Y*.013-P.X*.005+1.3),Tone=.68+Chance(Grain,41000+Ring*300+R,-.09,.09);
                    Tint=Blend(Ore.At(Tone),Beds.Cover.At(Tone+.02),FMath::Clamp(.3+.6*Patch,0.,.92));
                }
                Rings[Ring].Add(Plate.Spot(P,V::ForwardVector,FVector2D(P.X,P.Y),Tint,.91,Buried(Self,P)));
                Places[Ring].Add(R);
            }
            // A ring ends where it began.
            const int StartVertex=Rings[Ring][0];
            Rings[Ring].Add(StartVertex);
            Places[Ring].Add(N);
        }
        Plate.Zip(Rings[0],Places[0],Rings[1],Places[1]);
        Plate.Zip(Rings[1],Places[1],Rings[2],Places[2]);
        const double Patch=.5+.5*sin(Peak.X*.011+Peak.Y*.007+Self)*sin(Peak.Y*.013-Peak.X*.005+1.3);
        const int Tip=Plate.Spot(Peak,V::ForwardVector,FVector2D(Peak.X,Peak.Y),Blend(Ore.At(.7),Beds.Cover.At(.72),FMath::Clamp(.3+.6*Patch,0.,.92)),.91,Buried(Self,Peak));
        for(int J=0;J+1<Rings[2].Num();++J)Plate.Tri(Rings[2][J],Rings[2][J+1],Tip);
        Easel.Seat(Plate,.82);
    }
    // All of them.
    void Dress()
    {
        for(int J=0;J<Rock.Stacks.Num();++J)Carve(J);
    }

    // The corner of a stack's skin that lies nearest to a point and can be seen, for
    // whatever has to touch the rock.
    V Touch(int Id,V Near) const
    {
        V Best=Near;
        double Least=1.e12;
        for(const FCourse& Course:Skins[Id])for(int R=0;R<Fences[Id].Num();++R)
        {
            if(Fences[Id][R].Rank>Course.Rank || Course.Sunk[R])continue;
            const double Far=V::DistSquared(Course.At[R],Near);
            if(Far<Least){Least=Far;Best=Course.At[R];}
        }
        return Best;
    }
    // The edge or the joint of a stack that comes nearest to a point on its crown.
    int Nearest(int Id,V From,bool Joint) const
    {
        const TArray<FPost>& Posts=Fences[Id];
        int Best=INDEX_NONE;
        if(Skins[Id].IsEmpty())return Best;
        const FCourse& Brim=Skins[Id].Last();
        double Least=1.e12;
        for(int R=0;R<Posts.Num();++R)
        {
            if(Posts[R].Rank>0 || (Posts[R].Block==INDEX_NONE)!=Joint)continue;
            const double Far=V::DistSquared(Brim.At[R],From);
            if(Far<Least){Least=Far;Best=R;}
        }
        return Best;
    }
    // The way down one edge or joint, from the brim of its stack to Low, or to where
    // other rock takes it in. There is a point for every course, and the way out of
    // the stone at each, so whatever follows them lies on every ledge and in every
    // cleft.
    void Trace(int Id,int R,double Low,TArray<V>& Path,TArray<V>& Clear) const
    {
        const TArray<FCourse>& Courses=Skins[Id];
        const FPost& Post=Fences[Id][R];
        const V Side=Rock.Stacks[Id].Turn().RotateVector(V(-Post.Out.Y,Post.Out.X,0.));
        const int First=Path.Num();
        for(int J=Courses.Num()-1;J>=0;--J)
        {
            const V P=Courses[J].At[R];
            if(P.Z<Low || Courses[J].Sunk[R])break;
            if(Path.Num()==First || V::DistSquared(P,Path.Last())>36.)Path.Add(P);
        }
        for(int J=First;J<Path.Num();++J)
            Clear.Add(((Path[FMath::Min(J+1,Path.Num()-1)]-Path[FMath::Max(J-1,First)])^Side).GetSafeNormal(1.e-6,V::UpVector));
    }
};

// A bole, a limb or a root, in bark that goes all the way round it. The frame is
// carried along the curve as in a tube. Ridges stand out and furrows lie back by
// turns. The stone that the engraver gives to bark is as long round the limb as the
// limb is thick, and drawn out along it to twice its length, which is what makes
// furrows of it. A limb that ends in the open is closed by a point.
static void Bough(FEasel& E,TConstArrayView<FRing> Rings,int Sides,const FHue& Bark,uint32 Seed,bool Closed=false)
{
    const int Last=Rings.Num()-1;
    FPlate Plate;
    V Axis=V::ForwardVector;
    double Long=0.;
    for(int R=0;R<=Last;++R)
    {
        const V Run=(Rings[FMath::Min(R+1,Last)].At-Rings[FMath::Max(R-1,0)].At).GetSafeNormal();
        if(R==0 && FMath::Abs(Run.X)>.8)Axis=V::RightVector;
        Axis=(Axis-Run*(Axis|Run)).GetSafeNormal();
        const V Across=Run^Axis;
        if(R>0)Long+=V::Dist(Rings[R].At,Rings[R-1].At);
        const int First=Plate.Spots.Num();
        // The first side is there twice, so the stone ends where it began.
        for(int J=0;J<=Sides;++J)
        {
            const int K=J%Sides;
            const double A=Tau*K/Sides,Ridge=K%2?1.:-1.;
            const V Out=Axis*cos(A)+Across*sin(A);
            const double Swell=1.+.07*Ridge+Chance(Seed,R*23+K,-.05,.05),Tone=.42+.2*Ridge+Chance(Seed,400+R*23+K,-.1,.1)+.1*Out.Z;
            Plate.Spot(Rings[R].At+Out*(Rings[R].R*Swell),Across*cos(A)-Axis*sin(A),FVector2D(Rings[R].R*Tau*J/Sides,.5*Long),Bark.At(Tone),.9,0,
                J==Sides?First:INDEX_NONE);
        }
        if(R==0)continue;
        for(int J=0;J<Sides;++J)Plate.Quad(First-Sides-1+J,First-Sides+J,First+J+1,First+J);
    }
    if(Closed)
    {
        const int First=Plate.Spots.Num()-Sides-1;
        const V Run=(Rings[Last].At-Rings[FMath::Max(Last-1,0)].At).GetSafeNormal();
        const int Tip=Plate.Spot(Rings[Last].At+Run*Rings[Last].R,Axis,FVector2D(.5*Rings[Last].R*Tau,.5*Long+Rings[Last].R),Bark.At(.6),.9);
        for(int J=0;J<Sides;++J)Plate.Tri(First+J,First+J+1,Tip);
    }
    E.Seat(Plate,.5);
}
// A clump of maple leaves, rounder above than below, with a scalloped hem. Now and
// then a facet has turned to the colour of the next tree. Single leaves stand off
// its skin. Leaves are rougher than anything a mason uses, so no stone is laid on
// them.
static void Clump(FEasel& E,V At,V Size,double Yaw,const FHue& Tint,const FHue& Fleck,uint32 Seed,double Shade,int Leaves)
{
    static constexpr double Reach[]={0.,.56,.9,1.,.84,.5,0.},Rise[]={-.52,-.44,-.2,.12,.5,.84,1.},Tone[]={.1,.2,.36,.5,.64,.78,.9};
    const int Cols=Size.X>130.?10:Size.X>70.?8:6;
    const FQuat Q=Pose(Yaw);
    const double Phase=Chance(Seed,7)*Tau;
    E.Loft(7,Cols,true,true,.6,
        [&](int R,int J)
        {
            const double A=Tau*(J+.5*(R%2))/Cols,Lobe=1.+.13*sin(3.*A+Phase)+.07*sin(5.*A-2.*Phase);
            const double Far=Reach[R]*Lobe*Chance(Seed,R*20+J,.86,1.12),Hem=R==1 || R==2?Chance(Seed,70+R*20+J,-.2,.08)*(J%2?1.:.3):0.;
            return At+Q.RotateVector(V(cos(A)*Far*Size.X,sin(A)*Far*Size.Y,(Rise[R]+Hem)*Size.Z));
        },
        [&](int R,int J,V)
        {
            const double Light=Tone[R]+Shade+Chance(Seed,90+R*20+J,-.09,.09);
            return FCoat(Chance(Seed,300+R*20+J)<.2?Fleck.At(Light+.06):Tint.At(Light),.96f);
        });
    for(int J=0;J<Leaves;++J)
    {
        const double Fall=acos(1.-1.5*(J+Chance(Seed,200+J))/Leaves),A=J*2.39996+Chance(Seed,199)*Tau;
        const V Way(cos(A)*sin(Fall),sin(A)*sin(Fall),cos(Fall)),Sky=Q.RotateVector((Way/Size).GetSafeNormal());
        const V Seat=At+Q.RotateVector(Way*Size*V(1.,1.,Way.Z<0.?.5:1.)*.95);
        const V Down=(V(0,0,-1)+Sky*Sky.Z+Sky*.45).GetSafeNormal();
        const double Long=FMath::Min(46.,.26*Size.X)*Chance(Seed,230+J,.8,1.25),Light=.42+.3*Way.Z+Shade+Chance(Seed,260+J,-.1,.14);
        const FHue& Dye=Chance(Seed,290+J)<.25?Fleck:Tint;
        Leaf(E,Seat,Down*Long,Sky,Long*.52,Dye.At(Light-.16),Dye.At(Light+.2),.96,.96);
    }
}
// An old sugar maple. Its bole flares into roots that grip whatever it stands on,
// and leans back before it leans out. Every limb forks once, and carries a clump of
// leaves at either end with a strand hanging under it. A leader goes up through the
// middle, so the top of the crown has something to grow on. A grand one has more of
// everything, for where people walk under it.
static void Sugar(FEasel& E,FEasel& Loose,V Foot,double Tall,double Lean,double Yaw,const FHue& Tint,const FHue& Fleck,uint32 Seed,bool Grand)
{
    const FHue Bark(0x2a182c,0x513443,0x8c6860,0xbe9e8a);
    const V Way=Ray(Yaw),Aside=Ray(Yaw+UE_DOUBLE_HALF_PI),Fork=Foot+Way*(Lean*.5)+Lift(Tall*.42);
    auto Stem=[&](double T){return Arc(Foot,Foot+Lift(Tall*.24)-Way*(Lean*.12),Fork,T)+Aside*(Tall*.022*sin(5.*T)*T);};
    const int Parts=Grand?6:4;
    TArray<FRing,TInlineAllocator<12>> Bole;
    Bole.Add({Foot-Lift(30.),Tall*.092});
    for(int J=0;J<=Parts;++J)
    {
        const double T=double(J)/Parts;
        Bole.Add({Stem(.05+.95*T),Tall*(FMath::Lerp(.056,.037,T)+.02*FMath::Square(1.-T))});
    }
    Bough(E,Bole,Grand?9:7,Bark,Seed);
    const int Roots=Grand?5:3;
    for(int J=0;J<Roots;++J)
    {
        // No further than the level part of a crown, where there is rock under all of it.
        const double A=Yaw+Tau*(J+Chance(Seed,500+J,-.3,.3))/Roots,Reach=Tall*Chance(Seed,510+J,.13,.22);
        const V Out=Ray(A);
        const FRing Root[]={{Foot+Lift(Tall*.13),Tall*.03},{Foot+Out*(Tall*.055)+Lift(Tall*.07),Tall*.034},
            {Foot+Out*(Reach*.55)+Ray(A+UE_DOUBLE_HALF_PI)*(Reach*Chance(Seed,520+J,-.14,.14))+Lift(Tall*.01),Tall*.023},{Foot+Out*Reach-Lift(9.),Tall*.01}};
        Bough(E,Root,5,Bark,Seed+60u+uint32(J));
    }
    const int Limbs=Grand?5:4;
    for(int J=0;J<Limbs;++J)
    {
        const double Turn=Yaw+Tau*J/Limbs+Chance(Seed,J,-.35,.35),Reach=Tall*(J==0?.5:Chance(Seed,10+J,.28,.44)),Rise=Tall*Chance(Seed,20+J,.28,.52);
        const V Tip=Fork+Ray(Turn)*Reach+Lift(Rise),Pull=Fork+Ray(Turn)*(Reach*.25)+Lift(Rise*.75);
        auto Arm=[&](double T){return Arc(Fork,Pull,Tip,T)+Ray(Turn+UE_DOUBLE_HALF_PI)*(Reach*.05*sin(7.*T+J)*T*(1.-T)*4.);};
        TArray<FRing,TInlineAllocator<8>> Rings;
        Rings.Add({Fork-Lift(8.),Tall*.03});
        for(int K=1;K<=4;++K)Rings.Add({Arm(K/4.),Tall*FMath::Lerp(.024,.008,K/4.)});
        Bough(E,Rings,Grand?6:5,Bark,Seed+100u+uint32(J)*7u);
        const double Veer=Turn+(J%2?1.:-1.)*Chance(Seed,610+J,.6,1.1);
        const V Node=Arm(Chance(Seed,600+J,.45,.65)),End=Node+Ray(Veer)*(Reach*.42)+Lift(Rise*.3);
        const FRing Twig[]={{Node,Tall*.014},{FMath::Lerp(Node,End,.5)+Lift(Rise*.06),Tall*.01},{End,Tall*.006}};
        Bough(E,Twig,4,Bark,Seed+130u+uint32(J)*7u);

        const double Wide=Tall*Chance(Seed,30+J,.2,.29);
        const FHue& Main=Chance(Seed,620+J)<.3?Fleck:Tint;
        const uint32 Mark=Seed+uint32(J)*37u;
        Clump(E,Tip,V(Wide,Wide*.84,Wide*.5),Turn,Main,Fleck,Mark,Chance(Seed,40+J,-.07,.09),Grand?12:8);
        Clump(E,End,V(Wide*.7,Wide*.62,Wide*.4),Veer,Tint,Fleck,Mark+11u,Chance(Seed,640+J,-.1,.04),Grand?8:5);
        if(Grand)Clump(E,FMath::Lerp(Tip,End,.5)+Ray(Turn)*(Wide*.2)+Lift(Wide*.3),V(Wide*.66,Wide*.6,Wide*.38),Turn+1.,Main,Tint,Mark+23u,.05,6);
        Spray(Loose,Tip+Ray(Turn)*(Wide*.5)-Lift(Wide*.2),Ray(Turn),Wide*Chance(Seed,650+J,.7,1.3),7,Main,30.,Mark+29u);
    }
    const V Head=Fork+Way*(Tall*.06)+Lift(Tall*.55);
    const FRing Leader[]={{Fork-Lift(6.),Tall*.026},{FMath::Lerp(Fork,Head,.55)+Aside*(Tall*.02),Tall*.016},{Head-Lift(Tall*.04),Tall*.008}};
    Bough(E,Leader,5,Bark,Seed+190u);
    Clump(E,Head,V(Tall*.3,Tall*.26,Tall*.15),Yaw,Tint,Fleck,Seed+977u,.1,Grand?16:10);
    Clump(E,Head+Aside*(Tall*.17)-Lift(Tall*.05),V(Tall*.2,Tall*.18,Tall*.11),Yaw+.8,Fleck,Tint,Seed+978u,.04,Grand?9:6);
    if(Grand)Clump(E,Head-Aside*(Tall*.16)+Way*(Tall*.1)-Lift(Tall*.07),V(Tall*.21,Tall*.17,Tall*.11),Yaw-.6,Tint,Fleck,Seed+979u,.02,9);
}
// A root that has left its tree and gone down the rock for water. It crosses the
// crown to the nearest joint and keeps to that, over every ledge on the way, until
// it is Long or other rock takes it in. Then it goes into the stone.
static void Taproot(FEasel& E,const FCarver& Cut,int Id,V Foot,double Thick,double Long,uint32 Seed)
{
    const FHue Bark(0x2a182c,0x513443,0x8c6860,0xbe9e8a);
    int R=Cut.Nearest(Id,Foot,Chance(Seed,1)<.7);
    if(R==INDEX_NONE)R=Cut.Nearest(Id,Foot,false);
    if(R==INDEX_NONE)return;
    TArray<V> Line,Lean,Path,Clear;
    Cut.Trace(Id,R,FMath::Max(12.,Foot.Z-Long),Line,Lean);
    if(Line.Num()<3)return;
    // A point on a straight run says nothing, unless the run is a long one.
    for(int J=0;J<Line.Num();++J)
    {
        if(J>0 && J+1<Line.Num())
        {
            const V Here=(Line[J]-Path.Last()).GetSafeNormal(),Next=(Line[J+1]-Line[J]).GetSafeNormal();
            if((Here|Next)>=.999 && V::Dist(Line[J],Path.Last())<=90.)continue;
        }
        Path.Add(Line[J]);
        Clear.Add(Lean[J]);
    }
    // It comes up out of the crown, lies two fifths deep in whatever it crosses, and
    // the last of it turns into the rock. So neither end shows, and no part of it hangs clear.
    TArray<FRing> Rings;
    Rings.Add({Foot-Lift(1.5*Thick),.9*Thick});
    Rings.Add({Foot+Lift(.4*Thick),Thick});
    Rings.Add({FMath::Lerp(Foot,Path[0],.5)+Lift(.38*Thick)+Ray(Chance(Seed,2)*Tau)*(.12*V::Dist(Foot,Path[0])),.94*Thick});
    for(int J=0;J<Path.Num();++J)
    {
        const double Girth=Thick*FMath::Lerp(.9,.22,double(J)/(Path.Num()-1))*Chance(Seed,10+J,.9,1.1);
        Rings.Add({Path[J]+Clear[J]*(.4*Girth),Girth});
    }
    const V Run=(Path.Last()-Path[Path.Num()-2]).GetSafeNormal();
    Rings.Add({Path.Last()+Run*(1.2*Thick)-Clear.Last()*(.8*Thick),.14*Thick});
    Bough(E,Rings,5,Bark,Seed);
}
// A way up through Maple Vale, on the box that FRamp raises. The steps keep the
// places that FRamp gives them. But every one has a nosing, worn rounder in the
// middle where people tread, and a piece has broken out of one here and there.
// Three rows draw a step: the foot of its riser, the nosing, and the front of the
// tread.
//
// The stone goes up the flight riser by riser and tread by tread, three steps to a
// plate, and along either flank the way that it goes along any wall.
static void Flight(FEasel& E,const FRamp& Ramp,const FBeds& Beds,uint32 Seed,double Riser)
{
    static constexpr double Over[]={-1.12,-1.07,-1.,-.76,-.5,-.25,0.,.27,.52,.78,1.,1.07,1.12};
    constexpr int Cols=UE_ARRAY_COUNT(Over);
    const V Run=Ramp.To-Ramp.From,Way=Run.GetSafeNormal2D(),Side(Way.Y,-Way.X,0.);
    const int Steps=FMath::Max(2,FMath::RoundToInt32(Run.Z/Riser)),Rows=3*Steps+3;
    struct FNode{V At;C Tint;};
    TArray<FNode> Nodes;
    Nodes.SetNum(Rows*Cols);
    for(int R=0;R<Rows;++R)for(int J=0;J<Cols;++J)
    {
        const int K=R/3,Part=R%3,Key=K*13+J;
        const bool Flank=J<2 || J>Cols-3,Curb=J==2 || J==Cols-3;
        const double Trod=Flank || Curb?0.:1.-FMath::Square(Over[J]/.8);
        const double Top=FMath::Min(Ramp.From.Z+Run.Z*(K+(Part?.5:-.5))/Steps,Ramp.To.Z);
        V P=Ramp.From+Run*(double(K)/Steps);
        P+=Side*(Over[J]*Ramp.Half+(Flank?Chance(Seed,3000+K/3*13+J,-10.,12.):Chance(Seed,Key,-6.,6.)));
        double Up=Top;
        if(!Flank)
        {
            const double Nose=4.+4.*Trod+(!Curb && Chance(Seed,7000+Key)<.13?Chance(Seed,7200+Key,7.,14.):0.);
            P+=Way*(Chance(Seed,1000+Key,-9.,9.)+(Part==2?Nose:0.));
            Up+=Curb?Chance(Seed,2000+Key,2.,17.):Chance(Seed,2000+R*13+J,-2.,2.)-2.5*Trod;
            if(Part==1)Up-=Nose;
        }
        P.Z=Up;
        if(J==0 || J==Cols-1)P.Z=FMath::Min(Ramp.Low,Top);
        if(J==1 || J==Cols-2)P.Z=FMath::Max(Ramp.Low,FMath::Lerp(Ramp.Low,Top,Chance(Seed,4000+K/3*13+J,.5,.8)));
        const double Grain=Chance(Seed,5000+R*13+J,-.08,.08);
        const double Tone=Flank?(J==0 || J==Cols-1?.2:.5)+Grain:(Part==0?.34:Part==1?.68:.8)+Grain;
        const double Lush=Flank?.35*Chance(Seed,6000+R*13+J):Curb?.9:.42*Chance(Seed,6000+R*13+J)*(1.-Trod);
        Nodes[R*Cols+J]={P,Blend(Beds.At(P).At(Tone),Beds.Cover.At(Tone),Lush)};
    }
    // About what one step takes of the stone, so a plate begins near where the last one ended.
    const double Pitch=Run.Size()/Steps+.4*Riser;
    FPlate Plate;
    TArray<FVector2D> Lies;
    for(int First=0;First+1<Rows;First+=9)
    {
        const int End=FMath::Min(First+9,Rows-1);
        for(int Part=0;Part<3;++Part)
        {
            const int West=Part==0?0:Part==1?2:Cols-3,East=Part==0?2:Part==1?Cols-3:Cols-1,Wide=East-West+1;
            auto Node=[&](int R,int J)->const FNode&{return Nodes[R*Cols+J];};
            Lies.Reset();
            Lies.SetNumZeroed((End-First+1)*Wide);
            auto Lie=[&](int R,int J)->FVector2D&{return Lies[(R-First)*Wide+J-West];};
            for(int R=First;R<=End;++R)
            {
                if(Part==1)
                {
                    // Across the treads, and up the flight.
                    for(int J=West;J<=East;++J)
                    {
                        Lie(R,J).X=J==West?0.:Lie(R,J-1).X+V::Dist(Node(R,J).At,Node(R,J-1).At);
                        Lie(R,J).Y=R==First?First/3*Pitch:Lie(R-1,J).Y+V::Dist(Node(R,J).At,Node(R-1,J).At);
                    }
                    continue;
                }
                // Along a flank, and up it from the ground. The left one is seen from the other side.
                for(int N=0;N<Wide;++N)
                {
                    const int J=Part?East-N:West+N,Below=Part?J+1:J-1;
                    Lie(R,J).X=(Part?1.:-1.)*((Node(R,J).At-Ramp.From)|Way);
                    Lie(R,J).Y=N==0?Node(R,J).At.Z:Lie(R,Below).Y+V::Dist(Node(R,J).At,Node(R,Below).At);
                }
            }
            Plate.Reset();
            const V Along=Part==1?Side:Part?Way:-Way;
            for(int R=First;R<=End;++R)for(int J=West;J<=East;++J)Plate.Spot(Node(R,J).At,Along,Lie(R,J),Node(R,J).Tint,.9);
            for(int R=0;R<End-First;++R)for(int J=0;J+1<Wide;++J)
            {
                const int A=R*Wide+J;
                Plate.Quad(A,A+1,A+1+Wide,A+Wide);
            }
            E.Seat(Plate,.7);
        }
    }
}

// An escarpment that has been a quarry. The granite was split along its joints,
// and the thin beds on top of it dip towards the south. A ledge climbs the south
// side in three ramps to an overlook, and a cleft beside it leads out at the back.
static void Escarpment(FNightBuild& Kit)
{
    constexpr uint32 Seed=0x51ab3u;
    // The north side, the two jambs of the cleft, the south side, what carries the
    // ledge, four needles and the way out. The last six only fill the massif.
    enum EStack{East,Bastion,Summit,Brow,NorthJamb,SouthJamb,Corner,South,Low,Toe,Step,Bend,Shelf,Footing,Carrier,Buttress,Spire,Finger,Anvil,Stub,WestSouth,WestNorth};
    const FBeds Beds=Layers(1.,900.,-.04,.22);
    const FMassif Rock{Beds,{
        {1300,1480,-14,440,400,2050,0,0,-20,-40,1},
        {560,1560,5,480,470,2750,1350,100,0,-50,1},
        {-330,1500,-7,520,500,3450,1750,120,-40,-90,1},
        {-1080,1120,32,450,440,3150,1500,100,-60,-40,1},
        {-1450,560,4,470,350,2650,0,0,-50,20,1},
        {-1500,-620,0,500,460,2300,0,0,-30,-20,1},
        {-1230,-1330,24,460,440,2050,0,0,-40,-40,1},
        {-330,-1860,-6,500,400,1750,0,0,0,-40,1},
        {560,-1920,8,470,380,1350,0,0,0,-30,1},
        {1380,-1820,-12,420,350,900,0,0,0,0,1},
        {560,-1420,0,230,200,430,0,0,0,0,.05},
        {-660,-1250,0,260,240,800,0,0,0,0,.05},
        {-900,-360,0,200,200,1040,0,0,0,0,.05},
        {175,-1401,-6.7,165,150,424,0,0,0,0,.05},
        {-200,-1357,-6.7,225,150,580,0,0,0,0,.05},
        {-812,-790,12,165,240,790,0,0,0,0,.05},
        {1980,820,20,150,130,2350,1250,34,-130,60,.9},
        {2650,900,-15,120,110,1500,820,24,90,40,.9},
        {2080,-640,35,140,130,1850,980,30,60,-110,.3},
        {2560,-1010,10,100,100,1050,0,0,-60,30,.9},
        {-2330,-620,-14,410,340,1550,0,0,0,0,1},
        {-1965,1080,-12,440,420,2050,0,0,0,0,1},
        {-1180,1900,18,470,420,2500,0,0,0,0,1},
        {-250,2295,8,540,400,2350,0,0,0,0,1},
        {800,2330,-10,500,380,1650,0,0,0,0,1},
        {1850,1900,24,360,330,1250,0,0,0,0,1},
        {-1230,-2000,14,530,440,1450,0,0,0,0,1},
        {-2020,-1420,-20,420,400,1300,0,0,0,0,1}},Seed,22};
    const FRamp Ways[]={{V(1700,-1330,0),V(760,-1400,430),135,480,-20},{V(340,-1420,430),V(-430,-1330,800),135,330,424},{V(-760,-1030,800),V(-860,-560,1040),135,300,780}};
    // A block in two halves with the wedges still in it, a stack ready to go, and
    // three benches at the foot of the ledge. Then the last load of the cart.
    const FSawn Cut[]={
        {V(430,-470,128),V(92,165,132),.42,0,0},{V(624,-383,127),V(92,165,132),.42,.05,0},
        {V(560,760,62),V(118,74,64),.2,0,0},{V(340,830,54),V(96,70,56),-.15,0,0},{V(490,785,173),V(88,58,47),.55,0,0},{V(1180,-820,50),V(110,64,54),1.1,.16,0},
        {V(-142,-1107,108),V(262,95,112),-.1,0,0},{V(255,-1160,64),V(150,88,68),-.1,0,0},{V(-430,-925,158),V(140,118,162),.08,0,0},
        {V(1100,690,28),V(50,36,30),.7,.12,0},{V(985,740,25),V(44,34,27),2.1,0,.1}};
    // The last two are a stone caught in the cleft and the cap of a needle.
    const FBoulder Fallen[]={
        {V(1010,1010,44),V(120,80,56),.3,.26},{V(-230,915,40),V(104,72,50),-.5,-.22},{V(1900,-1010,40),V(108,74,52),.8,.2},{V(2290,-770,36),V(96,66,48),-.3,-.25},
        {V(-2560,-60,38),V(100,70,50),.5,.22},{V(1760,1040,38),V(92,66,46),1.3,-.2},{V(-1480,25,770),V(95,222,78),.12,.1},{V(2140,-750,1902),V(205,172,70),.6,.07},
        // Exposed granite at the foot of the quarry, away from the cut road.
        {V(1260,2130,227),V(362,319,321),-.59,.25},{V(562,2560,114),V(371,279,215),.18,.26},
        {V(-562,2570,298),V(385,311,464),.35,-.22},
        {V(-1500,-1620,151),V(380,227,270),.7,-.42},{V(-700,-2260,338),V(399,337,493),.18,.15},
        {V(87,-2400,121),V(499,282,247),-.42,.23}};
    const FHue Wood(0x2c1a2e,0x6e4640,0xab7a5e,0xe6c69a);
    const V Lee=Kit.Heading.UnrotateVector(V(.912,.41,0.));

    const int Ground=Kit.Paving(true);
    Rock.Raise(Kit);
    for(const FRamp& Way:Ways)Way.Raise(Kit);
    for(const FSawn& Block:Cut)Block.Raise(Kit);
    for(const FBoulder& Stone:Fallen)Stone.Raise(Kit);

    Handrail(Kit,Ways[0],.26,.97,Wood,Seed+1u);
    Handrail(Kit,Ways[1],.04,.96,Wood,Seed+2u);
    Handrail(Kit,Ways[2],.05,.93,Wood,Seed+3u);
    // Signals went by flag from the overlook to a mast among the cut stone.
    const V Deck(-745,-335,1042),Post(250,965,0);
    const int Rail=Overlook(Kit,Deck,.1,Lee,Wood,Seed+4u);
    const FHue Signals[]={FHue(0x7a1a2c,0xe2462f,0xff8a3c,0xffd27a,.02f),FHue(0x5a4a6a,0xeadfe6,0xfff6e6,0xffffff,.02f),FHue(0x8a5a1c,0xf4b23a,0xffdb70,0xfff3b8,.02f),FHue(0x17424e,0x2a8f92,0x74cbbd,0xd2f4e2,.02f)};
    const int Pole=Mast(Kit,Post,470.,Lee,Signals[0],Signals[3],Seed+5u);
    Bunting(Kit,Rail,Pole,Deck+Pose(.1).RotateVector(V(430,188,250)),Post+Lift(446.),95.,24,44.,Signals,Seed+6u);
    Cart(Kit,V(1060,520,0),2.9,Wood,Beds.Ores[0],Seed+7u);
    Signpost(Kit,V(2300,335,0),-.2,Wood,Beds.Ores[0],Seed+8u);

    // One chest in the bay beside the cleft, one behind it, and one between the
    // needles. The second is reached straight through the granite.
    Kit.Chest(V(-640,560,0),-38.*Deg);
    Kit.Walk({V(3450,60,0),V(1500,120,0),V(300,200,0),V(-529.7,473.8,0)});
    Kit.Chest(V(-2140,400,0),-100.*Deg);
    Kit.Walk({V(3450,-120,0),V(1500,0,0),V(200,60,0),V(-640,50,0),V(-1050,38,0),V(-1950,9,0),V(-2020,10,0),V(-2164.3,262.1,0)});
    Kit.Chest(V(2050,1330,0),5.*Deg);
    Kit.Walk({V(3200,1345,0),V(2189.5,1342.2,0)});
    if(!FApp::CanEverRender())return;

    const FHue Flame(0x7a1f22,0xd8451f,0xf98a26,0xffd067,.02f),Gold(0x8a3a1a,0xe6861f,0xfcbc3a,0xffe88c,.02f),Ember(0x5a1630,0xb82a2c,0xee5a30,0xffab5a,.02f),Bracken(0x5a2a22,0xb8632a,0xeaa544,0xffe09a);
    FEasel E(Kit.Art(Ground),Kit),Loose(Kit.Ribbon(Ground),Kit);
    Litter(E,V(-120,120,0),520.,16,Flame,Seed+9u);
    Litter(E,V(-560,330,0),300.,16,Gold,Seed+10u);
    Litter(E,V(1250,-90,0),620.,14,Ember,Seed+11u);
    // Blocks about as wide as a bay of the quarry, and a post to every arm's length of open face.
    FCarver Near(Rock,E,Loose,330.,78.);
    Near.Dress();
    for(int J=0;J<UE_ARRAY_COUNT(Ways);++J)Flight(E,Ways[J],Beds,Seed+12u+uint32(J),26.);

    static constexpr int Marked[]={3,3,10,8,0,4,5,5,5,0,0};
    static_assert(UE_ARRAY_COUNT(Marked)==UE_ARRAY_COUNT(Cut));
    for(int J=0;J<UE_ARRAY_COUNT(Cut);++J)Cut[J].Paint(E,Beds.Ores[J==5?1:J==4?2:0],Seed+20u+uint32(J)*3u,Marked[J]);
    for(int J=0;J<UE_ARRAY_COUNT(Fallen);++J)Fallen[J].Paint(E,Beds.Ores[J<6?J%3==1?4:0:J==7?1:0],Seed+60u+uint32(J));
    // Plug and feathers along the split, and the hammer that never finished it.
    const FCoat Iron(Hue(0x6b4a55),.6f,.5f);
    for(int J=-2;J<=2;++J)E.Box(V(526,-427,263)+Pose(.42).RotateVector(V(0,J*58.,0)),V(5,3.6,13),Iron,Pose(.42+.1*J,.04*J));
    E.Rod(V(318,-292,3),V(352,-352,104),2.6,FCoat(Wood.At(.68),.86f),5);
    E.Box(V(317,-290,8),V(17,7.5,7.5),Iron,Pose(.35,0.,.3));

    // The six old maples of the crests come first. The others are younger and have
    // found a hold on the needles and on the outer crowns. Each has sent a root or
    // two down the nearest joint, as far as Root.
    struct FTree{int Id;double Bearing,Out,Tall,Lean,Yaw,Root;};
    static constexpr FTree Trees[]={{Bastion,-70,.4,520,120,-60,760},{East,-40,.45,430,100,-20,620},{Summit,60,.35,330,60,60,540},{South,80,.4,560,140,90,700},{Low,60,.45,470,130,70,520},{SouthJamb,40,.4,430,120,30,680},
        {Spire,20,.12,250,46,200,900},{Finger,-60,.12,210,40,120,640},{Stub,140,.15,190,36,-40,460},{NorthJamb,-30,.4,400,100,-30,560},{Corner,150,.4,440,110,160,600},{WestNorth,170,.4,380,90,180,480},{WestSouth,-150,.35,360,90,-140,420}};
    constexpr int Old=6;
    for(int J=0;J<UE_ARRAY_COUNT(Trees);++J)
    {
        const FTree& Tree=Trees[J];
        const V Foot=Rock.Crest(Tree.Id,Tree.Bearing,Tree.Out);
        const uint32 Mark=Seed+80u+uint32(J);
        Sugar(E,Loose,Foot,Tree.Tall,Tree.Lean,Tree.Yaw*Deg,J%3==1?Gold:J%3==2?Ember:Flame,J%3==1?Flame:Gold,Mark,J<Old);
        for(int K=0;K<(J<Old+3?2:1);++K)
            Taproot(E,Near,Tree.Id,Foot+Ray(Tree.Yaw*Deg+1.+2.4*K)*(Tree.Tall*.06),Tree.Tall*(K?.022:.03),Tree.Root*(K?.6:1.),Mark*31u+uint32(K));
    }
    // The cap of the anvil carries one as well. Its foot is a hand below the top of
    // the stone, so every root of it stays in the rock however that top slopes.
    Sugar(E,Loose,V(2135,-748,1966),230.,40.,2.2,Ember,Gold,Seed+95u,false);

    // One old maple has come right over the lip north of the cleft. It fills the
    // ledge below and falls again from there. Its bole keeps to a joint on the way down.
    Taproot(E,Near,Brow,Rock.Crest(Brow,-58,.55),30.,1530.,Seed+800u);
    struct FBough{int Id,Side;double U,Z,Out,Size;};
    static constexpr FBough Boughs[]={
        {Brow,3,-.2,3060,0,205},{Brow,3,.45,2960,10,190},{Brow,3,.1,2760,18,170},{Brow,3,.3,2440,14,150},{Brow,3,-.05,2120,10,140},{Brow,3,.25,1840,12,150},
        {Brow,3,0,1560,50,170},{Brow,3,.5,1570,50,160},{Brow,3,-.5,1560,50,140},{Brow,3,.2,1330,8,150},{Brow,3,-.15,1100,6,120},{Brow,3,.35,900,6,110},{Brow,3,.1,710,4,95},
        {Summit,3,-.6,3330,0,200},{Summit,3,-.75,1800,50,170},{Summit,3,-.3,1810,50,150},{Summit,3,-.55,1560,10,130}};
    for(int J=0;J<UE_ARRAY_COUNT(Boughs);++J)
    {
        const FBough& B=Boughs[J];
        const V Out=Rock.Way(B.Id,B.Side),Side=Rock.Way(B.Id,B.Side+1);
        // It grows on the rock that is there, which is seldom where the plain wall is,
        // and sits a third of itself deep in it. A smaller clump leans on its shoulder.
        const V At=Near.Touch(B.Id,Rock.Wall(B.Id,B.Side,B.U,B.Z,B.Out))+Out*(.18*B.Size);
        const FHue& Tint=J%4==2?Ember:J%3==1?Gold:Flame;
        const FHue& Fleck=J%2?Flame:Gold;
        const uint32 Mark=Seed+100u+uint32(J)*7u;
        const double Yaw=FMath::Atan2(Out.Y,Out.X);
        Clump(E,At,V(.62*B.Size,B.Size,.6*B.Size),Yaw,Tint,Fleck,Mark,Chance(Mark,1,-.07,.08),12);
        Clump(E,At+Side*(B.Size*(J%2?.62:-.58))+Out*(.06*B.Size)-Lift(.22*B.Size),V(.44*B.Size,.6*B.Size,.4*B.Size),Yaw+.5,Fleck,Tint,Mark+3u,Chance(Mark,5,-.1,.04),6);
        if(B.Z>2700.)continue;
        for(int K=0;K<2;++K)
            Spray(Loose,At+Out*(.44*B.Size)+Side*(B.Size*(K?-.5:.45))-Lift(.2*B.Size),Out,B.Size*Chance(Mark,2+K,1.2,2.3),9,Tint,36.,Mark+1u+uint32(K));
    }
    // Shorter trails where the ledge and the overlook pass below.
    static constexpr double Trails[][4]={{South,1,-.55,1640},{South,1,.1,1660},{SouthJamb,0,.06,2180},{SouthJamb,0,.57,2170},{NorthJamb,3,.5,2500},{Bastion,3,.2,2600},{East,3,-.2,1930}};
    for(int J=0;J<UE_ARRAY_COUNT(Trails);++J)
    {
        const int Id=int(Trails[J][0]),Side=int(Trails[J][1]);
        const V Out=Rock.Way(Id,Side),At=Near.Touch(Id,Rock.Wall(Id,Side,Trails[J][2],Trails[J][3],2.))+Out*14.;
        Clump(E,At,V(66,104,60),FMath::Atan2(Out.Y,Out.X),J%2?Gold:Flame,J%2?Flame:Ember,Seed+300u+uint32(J),0.,9);
        Spray(Loose,At+Out*40.,Out,Chance(Seed,820+J,200.,380.),9,J%2?Gold:Flame,34.,Seed+320u+uint32(J));
    }

    static constexpr FFoot Feet[]={{Bastion,3,-.5,.6,44,130},{Summit,3,-.2,.9,46,130},{East,3,-.9,.2,40,120},{NorthJamb,0,-.6,.7,36,110},{Buttress,0,-.7,.6,40,110},{Shelf,0,-.6,.8,36,100},
        {Spire,3,-1,1,36,110},{Anvil,1,-1,1,34,100},{Finger,0,-1,1,30,90},{WestNorth,3,-.6,.4,40,110},{WestSouth,1,-.5,.7,40,120}};
    for(int J=0;J<UE_ARRAY_COUNT(Feet);++J)Skirt(E,Rock,Feet[J],Bracken,Seed+400u+uint32(J)*3u);
    for(int J=0;J<2;++J)Fern(E,Rock.Wall(SouthJamb,1,-.5+J,0.,14.),58.,6,Bracken,Seed+440u+uint32(J));
    for(int J=0;J<10;++J)
        Tuft(E,V(Chance(Seed,840+J,-300.,1700.),Chance(Seed,860+J,-640.,-330.)+(J%2?1000.:0.),0.),Chance(Seed,880+J,24.,42.),6,Bracken,Seed+450u+uint32(J));

    // Leaves have blown together on the level tops that carry the ledge.
    for(const int Id:{Step,Bend,Shelf,Footing,Carrier,Buttress})
    {
        const FStack& Top=Rock.Stacks[Id];
        Litter(E,Top.Mid(Top.Head())+Lift(2.),.62*FMath::Min(Top.Deep,Top.Wide),9,Id%2?Gold:Flame,Seed+470u+uint32(Id));
    }

    // Slabs that have come off the beds overhead lie where they fell, all round the
    // foot of the rock. One that leans on the wall may stand knee high. Any other is
    // flat and no thicker than a step, since none of them stops anybody. They keep
    // clear of every walk, chest and body of the site, whatever it is made of.
    const FNightArchitecture& Plan=Kit.Site.Architecture;
    auto Open=[&](V P)
    {
        const V Spot=Kit.At(P);
        for(int J=FMath::Max(0,Plan.Walks.Num()-3);J<Plan.Walks.Num();++J)
            for(int K=1;K<Plan.Walks[J].Num();++K)
                if(FMath::PointDistToSegment(Spot,Plan.Walks[J][K-1],Plan.Walks[J][K])<230.)return false;
        for(int J=FMath::Max(0,Plan.Rooms.Num()-3);J<Plan.Rooms.Num();++J)
            if(V::Dist2D(Spot,Plan.Rooms[J].Foot)<300.)return false;
        for(const FNightBlock& Body:Kit.Site.Obstacles)
        {
            if(V::DistSquared2D(Body.Center,Kit.Origin)>FMath::Square(4200.))continue;
            if((Body.Rotation.UnrotateVector(Spot+Lift(18.)-Body.Center).GetAbs()-Body.Extent).GetMax()<12.)return false;
        }
        return true;
    };
    for(int Id=0;Id<Rock.Stacks.Num();++Id)for(int Side=0;Side<4;++Side)
    {
        const FStack& Above=Rock.Stacks[Id];
        const int Count=FMath::Max(1,FMath::RoundToInt32((Side%2?Above.Deep:Above.Wide)/95.));
        for(int J=0;J<Count;++J)
        {
            const uint32 Mark=Seed+5000u+uint32((Id*4+Side)*16+J)*13u;
            if(Chance(Mark,0)<.25)continue;
            const bool Leaning=Chance(Mark,2)<.45;
            const V P=Rock.Wall(Id,Side,.92*(2.*(J+Chance(Mark,1,.15,.85))/Count-1.),0.,Leaning?Chance(Mark,3,18.,44.):Chance(Mark,3,60.,190.));
            if(P.Size2D()>3150. || !Open(P))continue;
            const double Size=Chance(Mark,4,24.,46.);
            const V Half(Size*Chance(Mark,5,1.,1.5),Size*Chance(Mark,6,.6,.9),Leaning?Size*Chance(Mark,7,.3,.5):Chance(Mark,7,6.,11.));
            // Granite from the foot of the wall, or whatever bed it broke out of higher up.
            const FHue& Ore=Chance(Mark,9)<.4?Beds.Ores[0]:Beds.At(V(P.X,P.Y,Chance(Mark,10,300.,Above.Top)));
            E.Hew(Rubble(V(P.X,P.Y,.7*Half.Z),Half,Pose(Tau*Chance(Mark,11),Leaning?Chance(Mark,8,-.3,.3):Chance(Mark,8,-.08,.08)),Mark),Ore,
                Size>36.?FMath::Clamp(.12*Half.GetMin(),2.,7.):0.,Mark,Chance(Mark,12,-.06,.1));
        }
    }
}
// A whaleback of granite that was split from end to end and then left alone. The
// shear legs still stand over the last block that it gave.
static void Whaleback(FNightBuild& Kit)
{
    constexpr uint32 Seed=0x77e19u;
    enum EStack{Back,Hump,Tail,Half,Knee,Toe,Stop,Needle,Splinter,Thorn};
    const FBeds Beds=Layers(.5,560.,-.1,.18);
    const FMassif Rock{Beds,{
        {-200,860,-14,560,330,1000,0,0,0,0,1},
        {-740,1060,4,350,310,1250,0,0,-30,0,1},
        {420,1060,20,260,240,560,0,0,0,0,1},
        {-690,-32,-14,430,260,780,0,0,0,0,1},
        {-1080,-420,10,340,300,1100,0,0,-30,-20,1},
        {-590,-508,30,260,220,420,0,0,0,0,1},
        {-1400,620,-14,150,230,640,0,0,0,0,1},
        {980,640,22,90,85,1150,600,18,40,30,.9},
        {1200,420,-10,70,70,700,0,0,30,-20,.9},
        {760,960,8,80,75,850,0,0,-60,20,.9}},Seed,10};
    // The clean faces of the split, and three blocks that never left.
    constexpr double Grain=-14.*Deg;
    const FSawn Cut[]={
        {V(-50,491,235),V(172,40,255),Grain,0,0},{V(-399,578,235),V(172,40,236),Grain,0,0},{V(-358,144,195),V(150,40,215),Grain,0,0},{V(-668,222,195),V(158,40,198),Grain,0,0},
        {V(985,-590,50),V(104,66,52),.3,0,0},{V(1010,-330,38),V(80,54,40),-.4,0,.05},{V(330,-640,58),V(110,72,60),1.,0,0}};
    const FBoulder Fallen[]={{V(560,770,34),V(86,60,44),.4,.2},{V(-150,-540,32),V(84,58,42),-.6,.24},{V(1340,640,30),V(74,52,38),.9,-.2}};
    const FHue Wood(0x2c1a2e,0x6e4640,0xab7a5e,0xe6c69a);

    const int Ground=Kit.Paving(true);
    Rock.Raise(Kit);
    for(const FSawn& Block:Cut)Block.Raise(Kit);
    for(const FBoulder& Stone:Fallen)Stone.Raise(Kit);
    Hoist(Kit,V(640,-420,0),.4,Wood,Beds.Ores[0],Seed+1u);
    Signpost(Kit,V(900,335,0),-.15,Wood,Beds.Ores[0],Seed+2u);
    // The chest waits at the far end of the split and looks back down it.
    Kit.Chest(V(-997,515,0),Grain);
    Kit.Walk({V(2000,103,0),V(700,150,0),V(60,251.6,0),V(-861.2,481.1,0)});
    if(!FApp::CanEverRender())return;

    const FHue Flame(0x7a1f22,0xd8451f,0xf98a26,0xffd067,.02f),Gold(0x8a3a1a,0xe6861f,0xfcbc3a,0xffe88c,.02f),Bracken(0x5a2a22,0xb8632a,0xeaa544,0xffe09a);
    FEasel E(Kit.Art(Ground),Kit),Loose(Kit.Ribbon(Ground),Kit);
    Litter(E,V(120,150,0),260.,10,Flame,Seed+3u);
    Litter(E,V(-420,370,0),240.,14,Gold,Seed+4u);
    Rock.Dress(E,396.,4810);
    static constexpr int Marked[]={9,8,5,4,10,2,9};
    static_assert(UE_ARRAY_COUNT(Marked)==UE_ARRAY_COUNT(Cut));
    for(int J=0;J<UE_ARRAY_COUNT(Cut);++J)Cut[J].Paint(E,Beds.Ores[J==5?1:0],Seed+10u+uint32(J)*3u,Marked[J],J<4?.05:0.);
    for(int J=0;J<UE_ARRAY_COUNT(Fallen);++J)Fallen[J].Paint(E,Beds.Ores[J==1?4:0],Seed+40u+uint32(J));

    Maple(E,Rock.Crest(Hump,-60,.4),420.,110.,-60.*Deg,Flame,Seed+50u);
    Maple(E,Rock.Crest(Knee,-40,.4),390.,110.,-40.*Deg,Gold,Seed+51u);
    // Leaves spill from the back of the whale into the split.
    struct FBough{int Id,Side;double U,Z,Out,Size;};
    static constexpr FBough Boughs[]={{Back,3,-.5,935,2,120},{Back,3,.05,945,4,135},{Back,3,.5,920,4,115},{Back,3,-.2,790,8,100},{Back,3,.3,770,8,95},{Half,1,.1,730,2,95}};
    for(int J=0;J<UE_ARRAY_COUNT(Boughs);++J)
    {
        const FBough& B=Boughs[J];
        const V Out=Rock.Way(B.Id,B.Side),Side=Rock.Way(B.Id,B.Side+1),At=Rock.Wall(B.Id,B.Side,B.U,B.Z,B.Out);
        const FHue& Tint=J%2?Gold:Flame;
        const uint32 Mark=Seed+60u+uint32(J)*7u;
        Billow(E,At,V(.62*B.Size,B.Size,.6*B.Size),FMath::Atan2(Out.Y,Out.X),Tint,Mark,Chance(Mark,1,-.07,.08),9);
        for(int K=0;K<2;++K)
            Spray(Loose,At+Out*(.44*B.Size)+Side*(B.Size*(K?-.5:.45))-Lift(.2*B.Size),Out,B.Size*Chance(Mark,2+K,1.2,2.2),8,Tint,32.,Mark+1u+uint32(K));
    }
    static constexpr FFoot Feet[]={{Tail,3,-.7,.7,34,90},{Half,0,-.6,.6,32,84},{Needle,3,-1,1,28,80},{Thorn,3,-1,1,26,76},{Stop,0,-.7,.7,28,70}};
    for(int J=0;J<UE_ARRAY_COUNT(Feet);++J)Skirt(E,Rock,Feet[J],Bracken,Seed+110u+uint32(J)*3u);
    for(int J=0;J<6;++J)
        Tuft(E,V(Chance(Seed,840+J,150.,1500.),Chance(Seed,850+J,-200.,20.),0.),Chance(Seed,860+J,22.,38.),6,Bracken,Seed+130u+uint32(J));
}

// Wind and frost break the outside of each cliff into fans of sharp
// flakes. Locate the *exposed* outline including fallen blocks. Keep the
// entrance, the routes to caches and all collision exactly as built.
static void Apron(FNightBuild& Kit,int FirstPanel,int FirstBlock,int FirstWalk,int FirstRoom,bool Minor,bool Autumn)
{
    if(!FApp::CanEverRender())return;
    auto& Plan=Kit.Site.Architecture;
    int Id=FirstPanel;
    while(Id<Plan.Panels.Num() && !Plan.Panels[Id].Bedrock)++Id;
    if(Id==Plan.Panels.Num())return;
    FEasel E(Kit.Art(Id),Kit);
    const FHue Cold(0x282c3e,0x65706a,0x9d9c8d,0xd4c7b0),Warm(0x342538,0x805e5d,0xb78c6f,0xe1ba89);
    const FHue Leaf=Autumn?FHue(0x6b2835,0xbf4722,0xfb8e31,0xffdd84):FHue(0x163f3a,0x528e34,0x90c749,0xf8db77);
    const uint32 Key=(Autumn?6183u:14623u)+(Minor?331u:0u);
    const int Count=Minor?7:16;
    const double Limit=Minor?1830.:3298.;
    int Made=0;
    TArray<V,TInlineAllocator<16>> Places;
    for(int I=0;I<Count*7 && Made<Count;++I)
    {
        const uint32 Seed=Key+I*421u;
        const double Angle=Tau*FMath::Frac(Chance(Key,1)+I*.61803399+Chance(Seed,7,-.018,.018));
        const V Axis=Ray(Angle),Side=V::UpVector^Axis;
        const V World=Kit.Heading.RotateVector(Axis);
        double Far=0.;
        for(int B=FirstBlock;B<Kit.Site.Obstacles.Num();++B)
        {
            const auto& Rock=Kit.Site.Obstacles[B];
            if(Rock.Panel!=INDEX_NONE)continue;
            const V P=Rock.Rotation.UnrotateVector(Kit.Origin+Lift(9.)-Rock.Center);
            const V D=Rock.Rotation.UnrotateVector(World);
            double A=Far,Z=Limit;
            for(int J=0;J<3;++J)
            {
                if(FMath::Abs(D[J])<1.e-7)
                {
                    if(FMath::Abs(P[J])>Rock.Extent[J])Z=-1.;
                    continue;
                }
                const double Q=-P[J]/D[J],H=Rock.Extent[J]/FMath::Abs(D[J]);
                A=FMath::Max(A,Q-H);
                Z=FMath::Min(Z,Q+H);
            }
            if(Z>A)Far=Z;
        }
        if(Far<200. || Far>Limit-263.)continue;
        const V Root=Axis*(Far+55.),Foot=Kit.At(Root);
        auto OnTrail=[&]()
        {
            for(const V& Taken:Places)if(V::Dist2D(Taken,Root)<245.)return true;
            for(int J=FirstRoom;J<Plan.Rooms.Num();++J)
                if(V::Dist2D(Foot,Plan.Rooms[J].Foot)<328.)return true;
            for(int J=FirstWalk;J<Plan.Walks.Num();++J)
            {
                const auto& Line=Plan.Walks[J];
                for(int K=1;K<Line.Num();++K)
                    if(FMath::PointDistToSegment(Foot,Line[K-1],Line[K])<278.)return true;
            }
            return false;
        };
        if(OnTrail())continue;
        Places.Add(Root);
        ++Made;

        // Low, open-bottomed shards stay below the depth of an ordinary
        // shoe step. Bury their irregular edges on the actual ground.
        for(int J=0;J<3;++J)
        {
            const int N=10+J*20;
            const V Point=Root+Axis*(J*68.-18.)+Side*Chance(Seed,N,-78.,78.);
            const double Size=Chance(Seed,N+1,46.,81.)*(1.-J*.33);
            const double Bearing=Angle+Chance(Seed,N+2,1.,2.1);
            const V Along=Ray(Bearing)*Size,Across=(V::UpVector^Along)*Chance(Seed,N+3,.42,.77);
            const FHue& Tint=(Autumn!=bool(Chance(Seed,N+4)<.21))?Warm:Cold;
            const double L=Chance(Seed,N+5,.36,.61);
            const double Height=FMath::Min(21.,Size*.35);
            const V A=Point-Along*.61+Lift(Height*.81),B=Point+Along*.51+Lift(Height);
            const V C0=Point-Along-Across*.38-Lift(6.);
            const V C1=Point+Along*.76-Across-Lift(7.);
            const V C2=Point+Along+Across*.64-Lift(5.);
            const V C3=Point-Along*.82+Across-Lift(6.);
            auto Face=[&](V U,V W,V T,double Tone)
            {
                V Up=((W-U)^(T-U)).GetSafeNormal();
                if(Up.Z<0.)Up*=-1.;
                const int K=E.Put(U,Up,Tint.At(Tone));
                E.Put(W,Up,Tint.At(Tone-.08));
                E.Put(T,Up,Tint.At(Tone+.06));
                E.Face(K,K+1,K+2,Up);
            };
            Face(A,C0,C1,L);
            Face(A,C1,B,L+.12);
            Face(B,C1,C2,L-.15);
            Face(B,C2,C3,L+.03);
            Face(A,B,C3,L+.16);
            Face(A,C3,C0,L-.22);
        }
        // Two little fans of blades grow where the chips retain water.
        for(int J=0;J<2;++J)
        {
            const V At=Root+Side*((J?1.:-1.)*Chance(Seed,71+J,61.,144.))+Axis*Chance(Seed,76+J,-3.,87.);
            for(int K=0;K<6;++K)
            {
                const int N=90+K*6+J*50;
                const double A=Chance(Seed,N,0.,Tau),Size=Chance(Seed,N+1,18.,47.);
                const V Stem=At+Ray(A)*Chance(Seed,N+2,2.,35.)-Lift(4.);
                const V Way=Ray(A,Chance(Seed,N+3,.74,1.32))*Size;
                const V Cross=Ray(A+Tau*.25)*Chance(Seed,N+4,5.,12.);
                const V Up=(Way^Cross).GetSafeNormal();
                const int V0=E.Put(Stem+Cross,Up,Leaf.At(.26));
                E.Put(Stem-Cross,Up,Leaf.At(.4));
                E.Put(Stem+Way,Up,Leaf.At(Chance(Seed,N+5,.6,.94)));
                E.Face(V0,V0+1,V0+2,Up);
            }
        }
    }
}

#if !UE_BUILD_SHIPPING
// Counts the places that a fighter can fall into and never leave. The audits of the
// island only see one once it is as large as a room, and a gap between two stacks can
// be far smaller. This goes over the rock backwards from the edge of the plot, up any
// fall and down no more than a jump. Whatever it never comes to is a pit.
static int Pits(const FNightBuild& Kit,int Region,int Variant,int FirstBlock)
{
    constexpr double Cell=12.5,Jump=90.,Stature=176.;
    const int Half=FMath::CeilToInt32((Variant?2000.:3500.)/Cell),Row=2*Half+1;
    struct FRock{double Low;const FNightBlock* Block;V Size;};
    TArray<FRock> Rocks;
    for(int J=FirstBlock;J<Kit.Site.Obstacles.Num();++J)
    {
        // What can be broken holds nobody.
        const FNightBlock& Block=Kit.Site.Obstacles[J];
        if(Block.Panel!=INDEX_NONE)continue;
        const FQuat& Q=Block.Rotation;
        const V Size=Q.GetAxisX().GetAbs()*Block.Extent.X+Q.GetAxisY().GetAbs()*Block.Extent.Y+Q.GetAxisZ().GetAbs()*Block.Extent.Z;
        Rocks.Add({Block.Center.Z-Size.Z,&Block,Size});
    }
    Rocks.Sort([](const FRock& A,const FRock& B){return A.Low<B.Low;});

    TArray<float> Solid;
    Solid.SetNumZeroed(Row*Row);
    auto Bound=[&](double At){return FMath::Clamp(Half+FMath::RoundToInt32(At/Cell),0,Row-1);};
    for(const FRock& Rock:Rocks)
    {
        const FNightBlock& Block=*Rock.Block;
        const V Mid=Block.Center-Kit.Origin,Up=Block.Rotation.UnrotateVector(V::UpVector);
        const int X0=Bound(Mid.X-Rock.Size.X),X1=Bound(Mid.X+Rock.Size.X),Y0=Bound(Mid.Y-Rock.Size.Y),Y1=Bound(Mid.Y+Rock.Size.Y);
        for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)
        {
            // Where a plumb line through this cell enters the box, and where it leaves.
            const V Foot=Block.Rotation.UnrotateVector(V((X-Half)*Cell,(Y-Half)*Cell,0.)-Mid);
            double Enter=-1.e6,Leave=1.e6;
            for(int K=0;K<3;++K)
            {
                const double Rise=FMath::Abs(Up[K])<1.e-6?1.e-6:Up[K],A=(-Block.Extent[K]-Foot[K])/Rise,B=(Block.Extent[K]-Foot[K])/Rise;
                Enter=FMath::Max(Enter,FMath::Min(A,B));
                Leave=FMath::Min(Leave,FMath::Max(A,B));
            }
            // With room to stand under it, it is a roof.
            float& Top=Solid[Y*Row+X];
            if(Enter<Leave && Enter<Top+Stature)Top=FMath::Max(Top,float(Leave));
        }
    }
    // A body comes to rest on the highest thing within its radius.
    TArray<float> Floor=Solid;
    for(int Y=3;Y<Row-3;++Y)for(int X=3;X<Row-3;++X)
        for(int DY=-3;DY<4;++DY)for(int DX=-3;DX<4;++DX)
            if(DX*DX+DY*DY<10)Floor[Y*Row+X]=FMath::Max(Floor[Y*Row+X],Solid[(Y+DY)*Row+X+DX]);

    // Lists every cell from which somebody can get to one that is listed already.
    TBitArray<> Free(false,Row*Row);
    TArray<int> Queue;
    auto Spread=[&](double Climb)
    {
        for(int N=0;N<Queue.Num();++N)
        {
            const int Here=Queue[N];
            for(const int Step:{1,-1,Row,-Row})
            {
                const int Other=Here+Step;
                if(!Floor.IsValidIndex(Other) || Free[Other] || Floor[Here]>Floor[Other]+Climb)continue;
                Free[Other]=true;
                Queue.Add(Other);
            }
        }
    };
    for(int J=0;J<Row;++J)
        for(const int Edge:{J,(Row-1)*Row+J,J*Row,J*Row+Row-1})
        {
            if(Free[Edge])continue;
            Free[Edge]=true;
            Queue.Add(Edge);
        }
    Spread(Jump);

    int Count=0;
    for(int J=0;J<Floor.Num();++J)
    {
        if(Free[J])continue;
        Free[J]=true;
        Queue.Reset();
        Queue.Add(J);
        Spread(1.e6);
        // Fewer cells than this are a flaw of the grid and not of the rock.
        if(Queue.Num()<4)continue;
        int Low=J;
        for(const int Id:Queue)if(Floor[Id]<Floor[Low])Low=Id;
        const V Spot=Kit.Heading.UnrotateVector(V((Low%Row-Half)*Cell,(Low/Row-Half)*Cell,0.));
        if(++Count<=12)UE_LOG(LogTemp,Warning,TEXT("Fell %d/%d: no way out of %.0f, %.0f. Its floor is at %.0f, and it takes up %d cells"),Region,Variant,Spot.X,Spot.Y,Floor[Low],Queue.Num());
    }
    return Count;
}
// Measure physical fit separately from the original art budget.
static void Inspect(const FNightBuild& Kit,int Region,int Variant,int FirstPanel,int FirstBlock,int FirstWalk,int FirstRoom)
{
    const FNightArchitecture& Plan=Kit.Site.Architecture;
    const TArray<FNightBlock>& Blocks=Kit.Site.Obstacles;
    double Reach=0.,Height=0.,Lane=1.e4,Space=1.e4;
    int Tris=0;
    auto Measure=[&](V World)
    {
        const V Here=Kit.Heading.UnrotateVector(World-Kit.Origin);
        Reach=FMath::Max(Reach,Here.Size2D());
        Height=FMath::Max(Height,Here.Z);
    };
    for(int J=FirstPanel;J<Plan.Panels.Num();++J)
        for(const FMesh* Mesh:{Plan.Panels[J].Paint.Get(),Plan.Panels[J].Cloth.Get()})
        {
            if(!Mesh)continue;
            Tris+=Mesh->I.Num()/3;
            for(const V& Spot:Mesh->P)Measure(Spot);
        }
    for(int J=FirstBlock;J<Blocks.Num();++J)
        for(int K=0;K<8;++K)
            Measure(Blocks[J].Center+Blocks[J].Rotation.RotateVector(Blocks[J].Extent*V(K&1?1.:-1.,K&2?1.:-1.,K&4?1.:-1.)));
    // How far the nearest box is from one point.
    auto Clear=[&](V Spot)
    {
        double Least=1.e4;
        for(int J=FirstBlock;J<Blocks.Num();++J)
        {
            const V Off=Blocks[J].Rotation.UnrotateVector(Spot-Blocks[J].Center).GetAbs()-Blocks[J].Extent;
            Least=FMath::Min(Least,Off.ComponentMax(V::ZeroVector).Size());
        }
        return Least;
    };
    for(int J=FirstWalk;J<Plan.Walks.Num();++J)
    {
        const TArray<V>& Feet=Plan.Walks[J];
        for(int K=1;K<Feet.Num();++K)
        {
            const int Steps=FMath::Max(1,FMath::CeilToInt32((Feet[K]-Feet[K-1]).Size()/40.));
            for(int N=0;N<=Steps;++N)for(double Up:{30.,110.,190.,250.})
                Lane=FMath::Min(Lane,Clear(FMath::Lerp(Feet[K-1],Feet[K],double(N)/Steps)+Lift(Up)));
        }
    }
    for(int J=FirstRoom;J<Plan.Rooms.Num();++J)Space=FMath::Min(Space,Clear(Plan.Rooms[J].Foot+Lift(44.)));
    const int PanelCount=Plan.Panels.Num()-FirstPanel,BlockCount=Blocks.Num()-FirstBlock,Holes=Pits(Kit,Region,Variant,FirstBlock);
    UE_LOG(LogTemp,Display,TEXT("Fell %d/%d: reach %.0f, height %.0f, lane %.0f, room %.0f, %d panels, %d blocks, %d triangles, %d pits"),
        Region,Variant,Reach,Height,Lane,Space,PanelCount,BlockCount,Tris,Holes);
    const int Budget=Variant?12000:40000;
    if(Tris>Budget)
        UE_LOG(LogTemp,Warning,TEXT("Fell %d/%d exceeds original art budget by %d triangles (+%.1f%%)"),
            Region,Variant,Tris-Budget,100.*(Tris-Budget)/Budget);
    if(Reach>(Variant?1830.:3300.) || BlockCount>(Variant?40:80) || Lane<120. || Space<150. || Holes>0)
        UE_LOG(LogTemp,Warning,TEXT("Fell %d/%d does not fit its plot"),Region,Variant);
}
#endif
}

void Fell(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant);
void Fell(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant)
{
    if((Region!=0 && Region!=3) || Variant<0 || Variant>1)return;
    FNightBuild Kit(Site,Origin,Yaw);
    const FNightArchitecture& Plan=Site.Architecture;
    const int FirstPanel=Plan.Panels.Num(),FirstBlock=Site.Obstacles.Num(),FirstWalk=Plan.Walks.Num(),FirstRoom=Plan.Rooms.Num();
    if(Region==0)
    {
        if(Variant==0)FellArt::Gorge(Kit);
        else FellArt::Sisters(Kit);
    }
    else if(Variant==0)FellArt::Escarpment(Kit);
    else FellArt::Whaleback(Kit);
    FellArt::Apron(Kit,FirstPanel,FirstBlock,FirstWalk,FirstRoom,Variant==1,Region==3);
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightGeometry")))
        FellArt::Inspect(Kit,Region,Variant,FirstPanel,FirstBlock,FirstWalk,FirstRoom);
#endif
}
}
