#include "NightStructure.h"
#include "NightLandscape.h"
#include "NightAtlas.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include <initializer_list>

// Two landmarks, one made by cold and one by salt, each with a smaller
// neighbour of another shape. All of it is land: no part has health. Every
// machine places the same colliders, sockets and walks. Only a machine that
// can draw goes on to build the art, which hangs off a single paving panel.
//
// A formation is written in its own frame, in centimetres with +X toward the
// approach. Angles here are in degrees. The art is turned into the world once,
// at the very end.

namespace ShoalArt
{
namespace IcechuteArt
{
using V=FVector;
using C=FLinearColor;
using Paint=Reef::FPaint;
using FMesh=Reef::FReefMesh;

constexpr double Tau=UE_DOUBLE_TWO_PI,Deg=UE_DOUBLE_PI/180.;

static V Lift(double Z){return V(0.,0.,Z);}
static V Ray(double Yaw,double Z=0.){return V(cos(Yaw*Deg),sin(Yaw*Deg),Z);}
static double Mix(double A,double B,double T){return A+(B-A)*T;}
static C Blend(C A,C B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
// Noise by index, and for ornament only. What can be touched is written out.
static double Chance(uint32 Seed,int K)
{
    uint32 H=(uint32(K)*0x9e3779b1u)^(Seed*0x85ebca6bu+0x51ed27u);
    H^=H>>15;H*=0x85ebca6bu;
    H^=H>>13;H*=0xc2b2ae35u;
    H^=H>>16;
    return H/4294967296.;
}
static double Dice(uint32 Seed,int K,double Lo,double Hi){return Mix(Lo,Hi,Chance(Seed,K));}
static double Ease(double Lo,double Hi,double X){return FMath::SmoothStep(Lo,Hi,X);}
// Smooth noise in space from -1 to 1, with clouds of about this size. Paint that
// has to drift over a whole face asks for this, and never for a number per point.
static double Cloud(V P,double Size,uint32 Seed)
{
    P/=Size;
    const int X=FMath::FloorToInt32(P.X),Y=FMath::FloorToInt32(P.Y),Z=FMath::FloorToInt32(P.Z);
    auto Curve=[](double T){return T*T*(3.-2.*T);};
    const double U=Curve(P.X-X),W=Curve(P.Y-Y),H=Curve(P.Z-Z);
    auto Post=[&](int I,int J)
    {
        const uint32 Key=Seed+uint32(X+I)*73856093u+uint32(Y+J)*19349663u;
        return Mix(Chance(Key,Z),Chance(Key,Z+1),H);
    };
    return 2.*Mix(Mix(Post(0,0),Post(1,0),U),Mix(Post(0,1),Post(1,1),U),W)-1.;
}
// Turned by Yaw, then tipped until its head leans toward +X and +Y. Boxes stay
// close to upright like this, which is how the bots read their headroom.
static FQuat Tip(double Yaw,double X=0.,double Y=0.)
{
    const FQuat Turn(V::UpVector,Yaw*Deg);
    return FQuat::FindBetweenNormals(V::UpVector,V(tan(X*Deg),tan(Y*Deg),1.).GetSafeNormal())*Turn;
}
// A long member. Its +X runs along Yaw and climbs by Rise.
static FQuat Pitch(double Yaw,double Rise,double Roll=0.)
{
    return FQuat(V::UpVector,Yaw*Deg)*FQuat(V::RightVector,-Rise*Deg)*FQuat(V::ForwardVector,Roll*Deg);
}
// Two axes across a unit direction, so that X ^ Y = Z.
static void Basis(V Z,V& X,V& Y)
{
    X=((FMath::Abs(Z.Z)>.9?V::ForwardVector:V::UpVector)^Z).GetSafeNormal();
    Y=Z^X;
}

// Five pigments, from the deep heart of a material to its thinnest edge, with
// the light it holds and its roughness at either end. The lacquer is opaque.
// Ice only looks clear because its thin parts are pale and lit from within.
//
// The facade reads the first point of every part to see what it is made of. It
// lays stone grain on a dull roughness of .805 to .935, so basalt stays inside
// of that from end to end and snow keeps clear of it.
struct FRamp
{
    C Step[5],Core;
    double Clear,Frost;
    FRamp(const uint32 (&Hex)[5],uint32 Heart,double Dim,double Bright,double Smooth,double Dull)
        :Core(Reef::Dye(Heart,0.f)),Clear(Smooth),Frost(Dull)
    {
        for(int K=0;K<5;++K)Step[K]=Reef::Dye(Hex[K],float(Mix(Dim,Bright,K/4.)*.25));
    }
    // Sheen is a polish on top, from none to a mirror. Only what is clear takes it.
    Paint At(double T,double Glow=0.,double Sheen=0.) const
    {
        const double S=FMath::Clamp(T,0.,1.)*4.;
        const int K=FMath::Min(3,int(S));
        C Mixed=Blend(Step[K],Step[K+1],S-K);
        Mixed.A+=float(Glow*.25);
        return Paint(Mixed,float(Mix(Clear,Frost,S*.25)*(Frost<.4?1.-Sheen:1.)));
    }
    // The same with light held deep inside. It has more colour than anything that
    // comes off the surface.
    Paint Lit(double T,double Light,double Sheen=0.) const
    {
        Paint Ink=At(T,Light,Sheen);
        const float Held=Ink.Color.A;
        Ink.Color=Blend(Ink.Color,Core,FMath::Min(.55,1.5*Light));
        Ink.Color.A=Held;
        return Ink;
    }
};
const FRamp Ice({0x113166,0x22639b,0x4ba7c9,0x9fdded,0xf1ffff},0x2cc4e2,.07,.27,.13,.37);
const FRamp Basalt({0x1c2145,0x353e6c,0x546298,0x8493c6,0xc6d2f1},0x546298,0.,0.,.815,.88);
const FRamp Snow({0x7f9ad6,0xb4caf0,0xdfeafc,0xf6fbff,0xffffff},0xbcd6ff,0.,.08,.95,.97);
const FRamp Salt({0x5c5ca6,0x9c95de,0xd2c8f5,0xf7eaf5,0xffffff},0xf3bfdc,.02,.14,.42,.7);
const FRamp Lilac({0x332f80,0x6560cb,0xa29ff0,0xdedaff,0xffffff},0x8f5cf0,.08,.34,.1,.28);
const FRamp Tide({0x12466f,0x2587b0,0x66ccda,0xc3f6ec,0xffffff},0x1fcdc6,.08,.36,.1,.28);
const FRamp Blush({0x6b3678,0xc26a9c,0xf4a9ae,0xffdcc8,0xffffff},0xff7b86,.08,.34,.1,.28);
const FRamp Dusk({0x3b3a86,0x7c6cc0,0xd99ac0,0xffc6a6,0xfff0d8},0xff9ab4,.02,.1,.05,.12);
const FRamp Coral({0x7c2f42,0xd9583f,0xf79061,0xffd2ab,0xffffff},0xff8a50,.02,.1,.3,.4);

// The colours that salt throws, in order, and round again.
static Paint Spectrum(double T,double Pale,double Glow)
{
    static const C Hue[]={Reef::Dye(0xf0727a,0.f),Reef::Dye(0xf6b860,0.f),Reef::Dye(0x8fe0b0,0.f),
        Reef::Dye(0x5cc9e2,0.f),Reef::Dye(0x9b8cf0,0.f),Reef::Dye(0xe58ad0,0.f)};
    const double S=(T-floor(T))*6.;
    const int K=FMath::Min(5,int(S));
    C Mixed=Blend(Blend(Hue[K],Hue[(K+1)%6],S-K),Reef::Dye(0xfff8ff,0.f),Pale);
    Mixed.A=float(Glow*.25);
    return Paint(Mixed,.5f);
}

// One collider, in the frame of its formation.
struct FBody
{
    V At,Half;
    FQuat Turn;
};

// ---- Cut blocks. A stone is what is left between a handful of saw cuts.

struct FSaw
{
    V Out;
    double At;
};
// Edge names the cut on the far side of the edge that starts here. Below zero
// no cut has reached it yet.
struct FNook
{
    V P;
    int Edge;
};
using FLoop=TArray<FNook,TInlineAllocator<24>>;
using FRing=TArray<V,TInlineAllocator<24>>;
using FStops=TArray<double,TInlineAllocator<24>>;

static void Trim(FLoop& Loop,const FSaw& Saw,int Edge)
{
    FLoop Kept;
    const int N=Loop.Num();
    for(int J=0;J<N;++J)
    {
        const FNook A=Loop[J],B=Loop[(J+1)%N];
        const double DA=(Saw.Out|A.P)-Saw.At,DB=(Saw.Out|B.P)-Saw.At;
        if(DA<=0.)Kept.Add(A);
        if((DA<=0.)!=(DB<=0.))Kept.Add({A.P+(B.P-A.P)*(DA/(DA-DB)),DA<=0.?Edge:A.Edge});
    }
    Loop=MoveTemp(Kept);
}

// A convex block around a collider. Each cut is given by its direction and by
// how far it stands off the box. At zero or more it can never open the box, so
// the slack is also how far the art may stray from what stops a player.
struct FHull
{
    FBody Core;
    TArray<FSaw,TInlineAllocator<32>> Saws;

    explicit FHull(const FBody& Body):Core(Body){}
    FHull& Cut(V Way,double Slack)
    {
        const V D=Way.GetSafeNormal(),Out=Core.Turn.RotateVector(D);
        Saws.Add({Out,(Out|Core.At)+(D.GetAbs()|Core.Half)+Slack});
        return *this;
    }
    // By bearing, and by how far the side leans back from upright.
    FHull& Face(double Yaw,double Lean,double Slack)
    {
        return Cut(Ray(Yaw)*cos(Lean*Deg)+Lift(sin(Lean*Deg)),Slack);
    }
    FHull& Ends(double Head,double Foot)
    {
        return Cut(V(0.,0.,1.),Head).Cut(V(0.,0.,-1.),Foot);
    }
    // The outline of one side, counterclockwise from outside. It is empty when
    // the other cuts have left nothing of it.
    FLoop Side(int K,double ShortestSquared=1.) const
    {
        constexpr double Far=9000.;
        const V Out=Saws[K].Out,Mid=Core.At+Out*(Saws[K].At-(Out|Core.At));
        V X,Y;
        Basis(Out,X,Y);
        FLoop Loop;
        Loop.Add({Mid-X*Far-Y*Far,-1});
        Loop.Add({Mid+X*Far-Y*Far,-1});
        Loop.Add({Mid+X*Far+Y*Far,-1});
        Loop.Add({Mid-X*Far+Y*Far,-1});
        for(int J=0;J<Saws.Num() && Loop.Num()>2;++J)if(J!=K)Trim(Loop,Saws[J],J);
        for(int J=Loop.Num()-1;J>=0 && Loop.Num()>2;--J)
            if((Loop[J].P-Loop[(J+1)%Loop.Num()].P).SizeSquared()<ShortestSquared)Loop.RemoveAt(J);
        if(Loop.Num()<3)Loop.Reset();
        return Loop;
    }
};

// An edge this close to the axis of a stone runs along it. Two sides that share an
// edge always agree about it, so they can also agree where it gets its points.
constexpr double Steep=.8;

// Draws an outline in from all of its edges by up to Wide, and says by how much.
static double Inset(const FLoop& Loop,V Out,double Wide,FRing& Inner)
{
    const int N=Loop.Num();
    FRing Way;
    FStops Long;
    double Girth=0.,Twice=0.;
    for(int J=0;J<N;++J)
    {
        const V Edge=Loop[(J+1)%N].P-Loop[J].P;
        const double Size=FMath::Max(.01,Edge.Size());
        Way.Add(Edge/Size);
        Long.Add(Size);
        Girth+=Size;
        Twice+=((Loop[J].P-Loop[0].P)^Edge)|Out;
    }
    // Where each corner goes for a rim of one centimetre.
    Inner.Reset();
    for(int J=0;J<N;++J)
    {
        const V A=Out^Way[(J+N-1)%N],B=Out^Way[J];
        Inner.Add(((A+B)/FMath::Max(.1,1.+(A|B))).GetClampedToMaxSize(4.));
    }
    double Rim=FMath::Min(Wide,.35*FMath::Abs(Twice)/Girth);
    for(int J=0;J<N;++J)
    {
        const double Lost=(Inner[J]-Inner[(J+1)%N])|Way[J];
        if(Lost>0.)Rim=FMath::Min(Rim,.4*Long[J]/Lost);
    }
    for(int J=0;J<N;++J)Inner[J]=Loop[J].P+Inner[J]*Rim;
    return Rim;
}
// Gives an outline the points that its long edges have on the side next to it.
static void Notch(FLoop& Loop,V Axis,const FStops& Stops)
{
    FLoop Done;
    const int N=Loop.Num();
    for(int J=0;J<N;++J)
    {
        const FNook A=Loop[J];
        const V Edge=Loop[(J+1)%N].P-A.P;
        const double From=Axis|A.P,Rise=Axis|Edge;
        Done.Add(A);
        if(FMath::Abs(Rise)<=Steep*Edge.Size())continue;
        for(int K=0;K<Stops.Num();++K)
        {
            const double Gap=Stops[Rise>0.?K:Stops.Num()-1-K]-From;
            if(FMath::Min(Gap/Rise,1.-Gap/Rise)*FMath::Abs(Rise)>6.)Done.Add({A.P+Edge*(Gap/Rise),A.Edge});
        }
    }
    Loop=MoveTemp(Done);
}
// The light on one corner of an outline. Every side that meets there asks for the
// same, and so a worn edge rolls over from one to the next without a line.
static V Roll(const FLoop& Loop,int J,V Out,TConstArrayView<FSaw> Saws)
{
    const int Here=Loop[J].Edge,Before=Loop[(J+Loop.Num()-1)%Loop.Num()].Edge;
    V Sum=Out;
    if(Here>=0)Sum+=Saws[Here].Out;
    if(Before>=0 && Before!=Here)Sum+=Saws[Before].Out;
    return Sum.GetSafeNormal(1.e-4,Out);
}

// How the sides of a block are finished. Tones run along a ramp, zero to one.
struct FCut
{
    double Low=.2,High=.5;      // at the foot and at the head
    double Rim=8.,Edge=.28;     // width of the worn edge, and how much paler it is
    double Heart=0.;            // added where the stone behind a face is thickest
    double Dish=0.;             // how far a face is ground in, by breadth
    double Lane=0.;             // breadth of a cut along the grain, or no such cuts
    double Vary=.1,Glow=0.;     // between one face and the next, and light in all
    double Core=0.;             // more light, held in the heart
    int Veils=0,Beads=0;        // healed cracks and strings of bubbles in one face
};
const FCut Plain{.1,.36,0.,0.,-.03,0.,0.,.1,0.,0.,0,0};
const FCut Prism{.19,.62,9.,.4,-.17,.05,190.,.08,.04,.24,2,0};
const FCut Chunk{.28,.6,8.,.4,-.17,.055,0.,.1,.04,.22,1,1};
const FCut Crust{.46,.74,8.,.24,-.08,.03,0.,.06,0.,.05,0,0};

// ---- Sheets. A welded surface for all that is not flat.

// Lit is zero for a knot that takes its light from the faces around it. A form that
// knows its own curve says so here, and then its light does not hang on where the
// points happened to fall.
struct FKnot
{
    V P;
    Paint Ink;
    V Lit;
};
struct FSheet
{
    TArray<FKnot> Knots;
    TArray<int> Faces;

    int Knot(V P,const Paint& Ink){return Knots.Add({P,Ink,V::ZeroVector});}
    void Tri(int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);}
    // Folded along the shorter diagonal.
    void Quad(int A,int B,int D,int E)
    {
        if(V::DistSquared(Knots[A].P,Knots[D].P)<=V::DistSquared(Knots[B].P,Knots[E].P)){Tri(A,B,D);Tri(A,D,E);}
        else{Tri(A,B,E);Tri(B,D,E);}
    }
    // Rings of one size, laid down in order from knot First.
    void Tube(int First,int Rungs,int Cols)
    {
        for(int R=0;R+1<Rungs;++R)
        for(int J=0;J<Cols;++J)
        {
            const int A=First+R*Cols+J,B=First+R*Cols+(J+1)%Cols;
            Quad(A,B,B+Cols,A+Cols);
        }
    }
    // Follow the two curves through a point, independently of which diagonal
    // its neighbours chose. A short row at the turn of a lip counts in full.
    void Smooth(int First,int Rows,int Cols,int Tip=INDEX_NONE)
    {
        for(int R=0;R<Rows;++R)
        for(int J=0;J<Cols;++J)
        {
            const int Line=First+R*Cols,K=Line+J;
            const V P=Knots[K].P;
            const V Before=Knots[Line+(J+Cols-1)%Cols].P,After=Knots[Line+(J+1)%Cols].P;
            const V Above=R?Knots[K-Cols].P:P,Below=R+1<Rows?Knots[K+Cols].P:Tip!=INDEX_NONE?Knots[Tip].P:P;
            const V Round=(After-P).GetSafeNormal()+(P-Before).GetSafeNormal();
            const V Along=(Below-P).GetSafeNormal()+(P-Above).GetSafeNormal();
            Knots[K].Lit=(Round^Along).GetSafeNormal();
        }
    }
};

// One station of a frozen stream: its middle, half its breadth, half its depth
// and how deeply it is fluted there.
struct FStage
{
    V P;
    double Wide,Deep,Flute;
};
struct FFlow
{
    int Flutes=10,Fine=4;       // ribs around it, and points across one that shows, 4 or 6
    double Hem=0.;              // reach of the longest points where it breaks off
    double Shift=0.,Behind=0.;  // paler as a whole, and light through its back
    bool Backed=false;          // its back lies against the rock, where nobody can see it
    V Side=V(0.,1.,0.);         // the way its breadth runs
};
// How a rank of columns is finished.
struct FRank
{
    double Low=.08,High=.42;    // tone at the foot and at the head
    bool Fine=false;            // worn edges, for columns within reach
    double Fresh=0.;            // depth of the snow on their heads
    double Slant=.4;            // how steeply they have snapped
    double Sink=40.;            // how far they run on below the collider
};

// ---- A formation.

struct FSite
{
    FNightBuild Kit;
    const int Id;
    const bool Ornate,Waterfall;
    bool SaltBridge=false;
    FMesh Skin,Air;

    FSite(FNightLandscape& Land,V Base,double Yaw,bool MainFalls)
        :Kit(Land,Base,Yaw),Id(Kit.Paving(true)),Ornate(FApp::CanEverRender()),Waterfall(MainFalls){}

    // Land that stops a player. It has no panel, so nothing can break it.
    FBody Solid(V At,V Half,FQuat Turn=FQuat::Identity)
    {
        Kit.Site.Block(Kit.At(At),Half,Kit.Turn(Turn));
        return {At,Half,Turn};
    }
    // Hands the art over in the world frame.
    void Finish()
    {
        if(!Ornate)return;
        for(FMesh* Part:{&Skin,&Air})
        {
            for(V& P:Part->P)P=Kit.At(P);
            for(V& N:Part->N)N=Kit.Heading.RotateVector(N);
        }
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightGeometry")))
            UE_LOG(LogTemp,Display,TEXT("Icechute at %s, %d triangles and %d points, %d in the wind"),
                *Kit.Origin.ToCompactString(),Skin.I.Num()/3,Skin.P.Num(),Air.I.Num()/3);
#endif
        Kit.Art(Id)=MoveTemp(Skin);
        if(Air.P.Num())Kit.Ribbon(Id)=MoveTemp(Air);
    }

    static int Put(FMesh& Part,V P,V Normal,const Paint& Ink)
    {
        Part.Vertex(P,Normal,Ink);
        return Part.P.Num()-1;
    }
    // Reef front faces wind clockwise. Out picks the side that shows.
    static void Face(FMesh& Part,int A,int B,int D,V Out)
    {
        const V Front=(Part.P[D]-Part.P[A])^(Part.P[B]-Part.P[A]);
        if(Front.SizeSquared()<1.e-4)return;
        if((Front|Out)<0.)Part.Tri(A,D,B);
        else Part.Tri(A,B,D);
    }
    // A flat convex outline with one tone at each corner.
    void Flat(TConstArrayView<V> P,TConstArrayView<double> Tone,const FRamp& Ink,V Out,double Glow=0.)
    {
        V Sum=V::ZeroVector;
        for(int J=2;J<P.Num();++J)Sum+=(P[J-1]-P[0])^(P[J]-P[0]);
        if(Sum.SizeSquared()<1.e-2)return;
        const V Way=Sum.GetSafeNormal(),Normal=(Way|Out)<0.?-Way:Way;
        const int K=Skin.P.Num();
        for(int J=0;J<P.Num();++J)Put(Skin,P[J],Normal,Ink.At(Tone[J],Glow));
        for(int J=2;J<P.Num();++J)Face(Skin,K,K+J-1,K+J,Normal);
    }

    // Lays a sheet. Bends sharper than Crease, a cosine, keep a hard edge. A
    // closed form finds its own outside. An open one is shown Toward a side. A knot
    // that is lit already keeps its light on every face that looks its way.
    void Lay(const FSheet& Sheet,double Crease,V Toward=V::ZeroVector)
    {
        const TArray<int>& I=Sheet.Faces;
        const int Count=I.Num()/3,Knots=Sheet.Knots.Num();
        if(!Count)return;
        V Heart=V::ZeroVector;
        for(const FKnot& Knot:Sheet.Knots)Heart+=Knot.P;
        Heart/=double(Knots);
        TArray<V> Broad,Unit;
        TArray<int> First,Around;
        First.SetNumZeroed(Knots+1);
        double Sign=0.;
        for(int K=0;K<Count;++K)
        {
            const V A=Sheet.Knots[I[3*K]].P,B=Sheet.Knots[I[3*K+1]].P,D=Sheet.Knots[I[3*K+2]].P;
            const V Normal=(B-A)^(D-A);
            Sign+=Toward.IsZero()?(A-Heart)|Normal:Toward|Normal;
            Broad.Add(Normal);
            for(int J=0;J<3;++J)++First[I[3*K+J]+1];
        }
        const bool Inside=Sign<0.;
        for(V& Normal:Broad)
        {
            if(Inside)Normal=-Normal;
            Unit.Add(Normal.GetSafeNormal(1.e-6));
        }
        for(int K=1;K<First.Num();++K)First[K]+=First[K-1];
        TArray<int> Next=First;
        Around.SetNumZeroed(I.Num());
        for(int K=0;K<I.Num();++K)Around[Next[I[K]]++]=K/3;
        TArray<TArray<int,TInlineAllocator<4>>> Twins;
        Twins.SetNum(Knots);
        for(int K=0;K<Count;++K)
        {
            if(Unit[K].IsZero())continue;
            int Corner[3]={};
            for(int J=0;J<3;++J)
            {
                const int Knot=I[3*K+J];
                V Normal=Sheet.Knots[Knot].Lit;
                if((Normal|Unit[K])<.1)
                {
                    V Sum=V::ZeroVector;
                    for(int F=First[Knot];F<First[Knot+1];++F)
                        if((Unit[Around[F]]|Unit[K])>=Crease)Sum+=Broad[Around[F]];
                    Normal=Sum.GetSafeNormal(1.e-6,Unit[K]);
                }
                Corner[J]=INDEX_NONE;
                for(const int Twin:Twins[Knot])if((Skin.N[Twin]|Normal)>.9998)Corner[J]=Twin;
                if(Corner[J]!=INDEX_NONE)continue;
                Corner[J]=Put(Skin,Sheet.Knots[Knot].P,Normal,Sheet.Knots[Knot].Ink);
                Twins[Knot].Add(Corner[J]);
            }
            Face(Skin,Corner[0],Corner[1],Corner[2],Unit[K]);
        }
    }

    // Four corners in order, folded along the shorter diagonal.
    static void Quad(FMesh& Part,int A,int B,int D,int E,V Out)
    {
        if(V::DistSquared(Part.P[A],Part.P[D])<=V::DistSquared(Part.P[B],Part.P[E]))
        {
            Face(Part,A,B,D,Out);
            Face(Part,A,D,E,Out);
        }
        else
        {
            Face(Part,A,B,E,Out);
            Face(Part,B,D,E,Out);
        }
    }

    // One convex pane, such as the head of a crystal. Its pale rim rolls over into
    // the sides next to it, and from there it is ground in toward the middle like
    // a lens. It is one welded skin. Only the stone itself has edges.
    void Pane(const FLoop& Loop,V Out,TConstArrayView<FSaw> Saws,const FRamp& Ink,const FCut& Cut,double Shade,
        TFunctionRef<double(V)> Tone)
    {
        const int N=Loop.Num(),First=Skin.P.Num();
        FRing Inner;
        const bool Worn=Inset(Loop,Out,Cut.Rim,Inner)>.3,Clear=Cut.Core>0.;
        V Mid=V::ZeroVector;
        double Reach=0.;
        for(const V& P:Inner)Mid+=P/double(N);
        for(const V& P:Inner)Reach+=V::Distance(P,Mid)/N;
        // A side that can be stood on is never sunk below its collider. It is only
        // lit as if it were.
        const bool Stood=Out.Z>.6,Broad=Worn && Clear && Reach>64.;
        const double Sunk=Stood?0.:2.*Cut.Dish*Reach,Bend=(Stood?1.5:4.)*Cut.Dish,Sheen=Clear?.2:0.;
        if(Worn)for(int J=0;J<N;++J)
            Put(Skin,Loop[J].P,Roll(Loop,J,Out,Saws),Ink.At(Tone(Loop[J].P)+Cut.Edge,Cut.Glow,Clear?.55:0.));
        for(int R=0;R<(Broad?2:1);++R)
        for(int J=0;J<N;++J)
        {
            const double In=R?.42:0.,Left=1.-In;
            const V P=Inner[J]+(Mid-Inner[J])*In-Out*(Sunk*(1.-Left*Left));
            const V Normal=(Out+(Mid-Inner[J]).GetSafeNormal()*(Bend*Left)).GetSafeNormal();
            const double Own=R?.6*Cut.Heart:Worn?.45*Cut.Edge:0.;
            Put(Skin,P,Normal,Ink.Lit(Tone(P)+Shade+Own,Cut.Glow+(R?.6*Cut.Core:0.),Sheen));
        }
        const int Hub=Put(Skin,Mid-Out*Sunk,Out,Ink.Lit(Tone(Mid)+Shade+Cut.Heart,Cut.Glow+Cut.Core,Sheen));
        for(int A=First;A+N<Hub;++A)
        {
            const int B=(A-First)%N==N-1?A+1-N:A+1;
            Quad(Skin,A,B,B+N,A+N,Out);
        }
        for(int J=0;J<N;++J)Face(Skin,Hub,Hub-N+J,Hub-N+(J+1)%N,Out);
    }
    // One long side of a crystal, drawn as a single welded skin from its foot to
    // its head. Shallow cuts run along it and never across it. They are worn, so the
    // light rolls from one side of a cut to the other. All that changes on the way up
    // is paint, and that is smooth. Answers false for an outline without two long edges.
    bool Flank(const FLoop& Loop,V Out,TConstArrayView<FSaw> Saws,V Axis,const FStops& Stops,const FRamp& Ink,const FCut& Cut,
        double Shade,uint32 Seed,TFunctionRef<double(V)> Tone)
    {
        const int N=Loop.Num();
        const V Run=(Axis-Out*(Axis|Out)).GetSafeNormal(),Across=Run^Out;

        // Counterclockwise, the right side climbs and the left one comes down again.
        // Whatever is less steep belongs to one of the ends. Left always comes first.
        int Foot[2]={INDEX_NONE,INDEX_NONE},Head[2]={INDEX_NONE,INDEX_NONE};
        double Least=1.e9,Most=-1.e9;
        for(int J=0;J<N;++J)
        {
            const V Here=Loop[J].P;
            const double Before=(Here-Loop[(J+N-1)%N].P).GetSafeNormal()|Axis,After=(Loop[(J+1)%N].P-Here).GetSafeNormal()|Axis;
            if(After>Steep && Before<=Steep)Foot[1]=J;
            if(After<=Steep && Before>Steep)Head[1]=J;
            if(After<-Steep && Before>=-Steep)Head[0]=J;
            if(After>=-Steep && Before<-Steep)Foot[0]=J;
            Least=FMath::Min(Least,Across|Here);
            Most=FMath::Max(Most,Across|Here);
        }
        if(FMath::Min(FMath::Min(Foot[0],Foot[1]),FMath::Min(Head[0],Head[1]))<0)return false;
        const double Wide=Most-Least;
        FRing Inner;
        Inset(Loop,Out,Cut.Rim*FMath::Clamp(.6+Wide/330.,.8,1.9),Inner);

        // The points of a side, from the foot up. Edge is on the stone itself and P
        // just inside of the rim.
        struct FPost
        {
            V Edge,P,Normal;
            double S;
        };
        TArray<FPost,TInlineAllocator<24>> Side[2];
        for(int K=0;K<2;++K)
        for(int A=Foot[K];;)
        {
            const double From=Axis|Loop[A].P;
            Side[K].Add({Loop[A].P,Inner[A],Roll(Loop,A,Out,Saws),From});
            if(A==Head[K])break;
            const int B=(A+(K?1:N-1))%N,Other=Loop[K?A:B].Edge;
            const double Rise=(Axis|Loop[B].P)-From;
            const V Normal=(Other<0?Out:Out+Saws[Other].Out).GetSafeNormal(1.e-4,Out);
            for(const double Stop:Stops)
            {
                const double T=(Stop-From)/Rise;
                if(FMath::Min(T,1.-T)*Rise>6.)Side[K].Add({Loop[A].P+(Loop[B].P-Loop[A].P)*T,Inner[A]+(Inner[B]-Inner[A])*T,Normal,Stop});
            }
            A=B;
        }
        // A row joins what lies level on either side. Where only one of them has a
        // corner the other waits, so no edge gains a point that its neighbour lacks.
        TArray<FIntPoint,TInlineAllocator<32>> Rows;
        FIntPoint Next(0,0);
        for(Rows.Add(Next);;Rows.Add(Next))
        {
            const double L=Next.X+1<Side[0].Num()?Side[0][Next.X+1].S:1.e9,R=Next.Y+1<Side[1].Num()?Side[1][Next.Y+1].S:1.e9;
            if(FMath::Min(L,R)>1.e8)break;
            if(L<=R+1.)++Next.X;
            if(R<=L+1.)++Next.Y;
        }
        const int Last=Rows.Num()-1;

        // Both ends from left to right, with how far across each corner lies. A foot
        // that is buried needs no more than a straight line.
        struct FRail
        {
            TArray<int,TInlineAllocator<12>> Knee;
            TArray<double,TInlineAllocator<12>> F;
            bool Shown=true;
        };
        FRail Rail[2];
        for(int K=0;K<2;++K)
        {
            FRail& Own=Rail[K];
            const int Start=K?Head[0]:Foot[0],Stop=K?Head[1]:Foot[1];
            double High=-1.e9;
            for(int A=Start;;A=(A+(K?N-1:1))%N)
            {
                Own.Knee.Add(A);
                High=FMath::Max(High,Loop[A].P.Z);
                if(A==Stop)break;
            }
            Own.Shown=High>-2.;
            if(!Own.Shown)
            {
                Own.Knee.Reset();
                Own.Knee.Add(Start);
                Own.Knee.Add(Stop);
            }
            const double From=Across|Inner[Start],Span=(Across|Inner[Stop])-From;
            if(Own.Knee.Num()>2 && Span<24.)return false;
            for(const int A:Own.Knee)Own.F.Add(A==Start?0.:A==Stop?1.:((Across|Inner[A])-From)/Span);
        }
        auto Close=[&](int K,double F)
        {
            const FRail& Own=Rail[K];
            if(Own.Knee.Num()<2)return Inner[Own.Knee[0]];
            int J=0;
            while(J+2<Own.F.Num() && Own.F[J+1]<F)++J;
            const V A=Inner[Own.Knee[J]],B=Inner[Own.Knee[J+1]];
            return A+(B-A)*FMath::Clamp((F-Own.F[J])/FMath::Max(1.e-6,Own.F[J+1]-Own.F[J]),0.,1.);
        };
        // A place on one of the rows, before it is cut in.
        auto Level=[&](int R,double F)
        {
            if(R==0 || R==Last)return Close(R?1:0,F);
            const V A=Side[0][Rows[R].X].P,B=Side[1][Rows[R].Y].P;
            return A+(B-A)*F;
        };

        // Where the cuts are, counted across from the left. An odd one is a groove and
        // an even one the ridge between two. A cut moves over to meet the point of a
        // slanted head, and any other corner gets a line without a cut.
        const int Lanes=Cut.Lane<=0. || Wide<110.?1:FMath::Clamp(FMath::RoundToInt32(Wide/Cut.Lane),2,5);
        TArray<double,TInlineAllocator<8>> Mark,Deep;
        for(int J=0;J<=Lanes;++J)Mark.Add((J%Lanes?J+Dice(Seed,J,-.17,.17):double(J))/Lanes);
        struct FRib
        {
            double F;
            int Lane;
            bool Keen;
        };
        TArray<FRib,TInlineAllocator<16>> Ribs;
        uint32 Taken=0;
        for(const FRail& Own:Rail)for(int J=1;Own.Shown && J+1<Own.F.Num();++J)
        {
            const double F=Own.F[J];
            int Best=0;
            for(int M=1;M<Lanes;++M)
                if(!(Taken&(1u<<M)) && FMath::Abs(Mark[M]-F)<.12 && (!Best || FMath::Abs(Mark[M]-F)<FMath::Abs(Mark[Best]-F)))Best=M;
            if(Best)
            {
                Mark[Best]=F;
                Taken|=1u<<Best;
            }
            else Ribs.Add({F,0,false});
        }
        Mark.Sort();
        for(int J=0;J<=Lanes;++J)Ribs.Add({Mark[J],0,J%Lanes!=0});
        auto Spare=[&](double F)
        {
            for(const FRib& Rib:Ribs)if(FMath::Abs(Rib.F-F)<.04)return;
            Ribs.Add({F,0,false});
        };
        // A pale edge fades within an arm's length, however wide the face is.
        constexpr double Halo=42.;
        const double Shoulder=FMath::Min(Halo,.32*Wide/Lanes)/FMath::Max(1.,Wide);
        if(Wide>=110.)
        {
            Spare(Shoulder);
            Spare(1.-Shoulder);
        }
        else if(Wide>38.)Spare(.5);
        Ribs.Sort([](const FRib& A,const FRib& B){return A.F<B.F;});
        for(FRib& Rib:Ribs)for(int M=1;M<Lanes;++M)Rib.Lane+=Mark[M]<Rib.F-1.e-7?1:0;
        for(int J=0;J<=Lanes;++J)
            Deep.Add(J%Lanes?2.*Cut.Dish*Wide*FMath::Min(Mark[J]-Mark[J-1],Mark[J+1]-Mark[J])*Dice(Seed,20+J,.75,1.2)*(J%2?1.:.35):0.);
        // A side that can be stood on keeps to its collider, and is only lit as if it
        // had been cut.
        const bool Stood=Out.Z>.6;
        TArray<V,TInlineAllocator<8>> Lit;
        for(int J=0;J<Lanes;++J)
            Lit.Add(Out+Across*((Stood?.45:1.)*(Deep[J+1]-Deep[J])/FMath::Max(1.,(Mark[J+1]-Mark[J])*Wide)));

        // Every row, and one more just inside each end that can be seen. That one
        // does not reach the sides, or it would show there.
        struct FLine
        {
            int Row;
            bool Within;
        };
        TArray<FLine,TInlineAllocator<32>> Lines;
        for(int R=0;R<=Last;++R)
        {
            if(R==Last)Lines.Add({R,true});
            Lines.Add({R,false});
            if(R==0 && Rail[0].Shown)Lines.Add({R,true});
        }
        // Each cut has two points on every line, one for the light on either side.
        const int Count=Ribs.Num();
        TArray<int,TInlineAllocator<256>> West,East;
        for(const FLine& Line:Lines)
        {
            const double Girth=FMath::Abs(Across|(Level(Line.Row,1.)-Level(Line.Row,0.)));
            const bool End=!Line.Within && (Line.Row==Last || (Line.Row==0 && Rail[0].Shown));
            for(const FRib& Rib:Ribs)
            {
                V P=Level(Line.Row,Rib.F);
                if(Line.Within && Rib.F>0. && Rib.F<1.)
                {
                    const double Gap=(Level(Line.Row?Last-1:1,Rib.F)-P)|Run,Share=Last==1 && Rail[0].Shown?.3:.45;
                    P+=Run*FMath::Clamp(Share*Gap,-Halo,Halo);
                }
                double Off=FMath::Min(Rib.F,1.-Rib.F)*Girth;
                for(int K=0;K<2;++K)if(Rail[K].Shown)Off=FMath::Min(Off,FMath::Abs((Close(K,Rib.F)-P)|Run));
                const double Thick=Ease(0.,FMath::Min(.36*Wide,120.),Off),Pale=1.-Ease(0.,Halo+4.,Off);
                const double T=Tone(P)+Shade+.45*Cut.Edge*Pale+Cut.Heart*Thick+(Rib.Keen && Rib.Lane%2?.13*Thick:0.);
                // The light sits low and deep. It thins out toward the pale head.
                const Paint Coat=Ink.Lit(T,Cut.Glow+Cut.Core*Thick*FMath::Clamp(1.3-1.4*T,.15,1.),.2);
                if(!End && !Stood)
                {
                    const double Part=(Rib.F-Mark[Rib.Lane])/FMath::Max(1.e-6,Mark[Rib.Lane+1]-Mark[Rib.Lane]);
                    P-=Out*Mix(Deep[Rib.Lane],Deep[Rib.Lane+1],Part);
                }
                // No face is quite true. A slow swell keeps its glint on the move.
                const V Swell=Run*(.034*Cloud(P,560.,Seed+5u))+Across*(.03*Cloud(P,470.,Seed+9u));
                // No cut turns the stone by as much as fourteen degrees. That is a hollow and not
                // an edge, so light rolls through it. It has not worn evenly, though: here and
                // there both sides still keep some light of their own, a quarter of it at most.
                const V& Near=Lit[Rib.Lane];
                const V& Far=Lit[Rib.Keen?Rib.Lane+1:Rib.Lane];
                const V Worn=(Near+Far)*.5;
                const double Kept=Rib.Keen && !Stood?.25*Ease(.05,.65,Cloud(P,380.,Seed+13u)):0.;
                West.Add(Put(Skin,P,(Worn+(Near-Worn)*Kept+Swell).GetSafeNormal(),Coat));
                East.Add(Rib.Keen?Put(Skin,P,(Worn+(Far-Worn)*Kept+Swell).GetSafeNormal(),Coat):West.Last());
            }
        }
        for(int R=0;R+1<Lines.Num();++R)
        for(int J=0;J+1<Count;++J)
        {
            const int A=R*Count+J,B=A+Count;
            Quad(Skin,East[A],West[A+1],West[B+1],East[B],Out);
        }

        // The rims, first along both sides and then across the ends. The far edge of an
        // end belongs to the head as well, which has nothing on it but the corners.
        auto Brow=[&](V P,V Normal){return Put(Skin,P,Normal,Ink.At(Tone(P)+Cut.Edge,Cut.Glow,.55));};
        int Base[2];
        for(int K=0;K<2;++K)
        {
            Base[K]=Skin.P.Num();
            for(const FPost& Post:Side[K])Brow(Post.Edge,Post.Normal);
        }
        for(int R=0;R+1<Lines.Num();++R)
        {
            const FIntPoint A=Rows[Lines[R].Row],B=Rows[Lines[R+1].Row];
            const int Low=R*Count,High=Low+Count;
            if(A.X!=B.X)Quad(Skin,Base[0]+A.X,East[Low],East[High],Base[0]+B.X,Out);
            if(A.Y!=B.Y)Quad(Skin,West[Low+Count-1],Base[1]+A.Y,Base[1]+B.Y,West[High+Count-1],Out);
        }
        for(int K=0;K<2;++K)
        {
            const FRail& Own=Rail[K];
            if(!Own.Shown)continue;
            const int Line=(K?Lines.Num()-1:0)*Count;
            int Near=Base[0]+(K?Side[0].Num()-1:0),J=0;
            for(int M=1;M<Own.Knee.Num();++M)
            {
                const int A=Own.Knee[M],From=J;
                const int Far=M+1==Own.Knee.Num()?Base[1]+(K?Side[1].Num()-1:0):Brow(Loop[A].P,Roll(Loop,A,Out,Saws));
                while(J+1<Count && Ribs[J].F<Own.F[M]-1.e-7)++J;
                const int Mid=(From+J)/2;
                for(int I=From;I<J;++I)Face(Skin,I<Mid?Near:Far,East[Line+I],West[Line+I+1],Out);
                Face(Skin,Near,Far,East[Line+Mid],Out);
                Near=Far;
            }
        }
        return true;
    }

    // What has been drawn straight under a point. Anything that is painted over a
    // face starts from the very colour it finds there, and so it has no outline.
    struct FSpot
    {
        V P=V::ZeroVector,Normal=V::UpVector;
        C Dye=C::White;
        double Rough=.5;
    };
    // Looks among the triangles from First to Last, along Out.
    bool Under(int First,int Last,V P,V Out,FSpot& Spot) const
    {
        for(int K=First;K+2<Last;K+=3)
        {
            const int I=Skin.I[K],J=Skin.I[K+1],L=Skin.I[K+2];
            const V A=Skin.P[I],B=Skin.P[J]-A,D=Skin.P[L]-A,Arm=P-A;
            const double Twice=(B^D)|Out;
            if(FMath::Abs(Twice)<1.)continue;
            const double S=((Arm^D)|Out)/Twice,T=((B^Arm)|Out)/Twice,U=1.-S-T;
            if(FMath::Min3(S,T,U)<0.)continue;
            Spot.P=A+B*S+D*T;
            Spot.Normal=(Skin.N[I]*U+Skin.N[J]*S+Skin.N[L]*T).GetSafeNormal(1.e-4,Out);
            Spot.Dye=Skin.Colors[I]*float(U)+Skin.Colors[J]*float(S)+Skin.Colors[L]*float(T);
            Spot.Rough=Skin.UV[I].X*U+Skin.UV[J].X*S+Skin.UV[L].X*T;
            return true;
        }
        return false;
    }
    // One point over such a spot, so far toward another colour.
    int Over(const FSpot& Spot,V Off,const C& Pale,double Much,V Lean=V::ZeroVector)
    {
        return Put(Skin,Spot.P+Off,(Spot.Normal+Lean).GetSafeNormal(1.e-4,Spot.Normal),Paint(Blend(Spot.Dye,Pale,Much),float(Spot.Rough)));
    }
    // A crack that has healed. Light is caught along one curved edge of it, and
    // behind that it fades into the crystal.
    void Veil(int First,int Last,V At,V Along,V Out,double Long,double Broad,const FRamp& Ink,double Bright)
    {
        constexpr int Parts=4;
        const V Side=Out^Along;
        const C Pale=Ink.At(.96,.08).Color;
        FSpot Lead[Parts+1],Rest[Parts+1];
        for(int K=0;K<=Parts;++K)
        {
            const double T=double(K)/Parts,Arch=4.*T*(1.-T);
            const V P=At+Along*((T-.5)*Long)+Side*(.16*Long*Arch);
            if(!Under(First,Last,P,Out,Lead[K]) || !Under(First,Last,P-Side*(Broad*sqrt(Arch)),Out,Rest[K]))return;
        }
        const int Base=Skin.P.Num();
        for(int K=0;K<=Parts;++K)
        {
            const double Arch=double(4*K*(Parts-K))/(Parts*Parts);
            Over(Lead[K],Out*.8,Pale,Bright*(.2+.8*Arch),Side*.16);
            Over(Rest[K],Out*.8,Pale,0.);
        }
        for(int K=0;K<Parts;++K)Quad(Skin,Base+2*K,Base+2*K+1,Base+2*K+3,Base+2*K+2,Out);
    }
    // A step of growth, one long sliver along the grain that stands a little proud.
    // Its foot lies just under the face, so the two never share a plane.
    void Lath(int First,int Last,V At,V Along,V Out,double Long,double Half,double High,const FRamp& Ink)
    {
        constexpr double Stop[]={-.5,-.28,.33,.5},Full[]={0.,1.,.8,0.};
        const V Side=Out^Along;
        const C Pale=Ink.At(.9,.06).Color;
        FSpot Spot[4][3];
        for(int K=0;K<4;++K)for(int J=0;J<3;++J)
            if(!Under(First,Last,At+Along*(Stop[K]*Long)+Side*((J-1)*Half*Full[K]),Out,Spot[K][J]))return;
        const int Base=Skin.P.Num();
        for(int K=0;K<4;++K)
        {
            const V Ridge=Out*(High*Full[K]-.4);
            Over(Spot[K][0],Out*-.4,Pale,0.,Side*-.24);
            Over(Spot[K][1],Ridge,Pale,.42*Full[K],Side*-.24);
            Over(Spot[K][1],Ridge,Pale,.42*Full[K],Side*.24);
            Over(Spot[K][2],Out*-.4,Pale,0.,Side*.24);
        }
        for(int K=Base;K<Base+12;K+=4)for(int J=0;J<4;J+=2)Quad(Skin,K+J,K+J+1,K+J+5,K+J+4,Out);
    }
    // A bubble that the ice closed over. It is domed, so each has its own glint.
    void Bead(const FSpot& Spot,V Out,double R,const FRamp& Ink)
    {
        constexpr int Sides=5;
        V X,Y;
        Basis(Out,X,Y);
        const C Pale=Ink.At(1.,.14).Color;
        const int Hub=Over(Spot,Out*(.8+.25*R),Pale,.78);
        for(int J=0;J<Sides;++J)
        {
            const V Arm=X*cos(Tau*J/Sides)+Y*sin(Tau*J/Sides);
            Over(Spot,Arm*R+Out*(.4+.14*R),Pale,.12,Arm*.9);
        }
        for(int J=0;J<Sides;++J)Face(Skin,Hub,Hub+1+J,Hub+1+(J+1)%Sides,Out);
    }
    // A string of bubbles on its way up. Each one is smaller than the last.
    void Rise(int First,int Last,V At,V Up,V Out,double R,int Count,const FRamp& Ink,uint32 Seed)
    {
        const V Side=Out^Up;
        for(int K=0;K<Count;++K)
        {
            FSpot Spot;
            if(!Under(First,Last,At,Out,Spot))return;
            Bead(Spot,Out,R,Ink);
            At+=Up*(R*Dice(Seed,2*K,2.6,4.6))+Side*(R*Dice(Seed,2*K+1,-1.1,1.1));
            R*=.76;
        }
    }
    // Everything that can be seen inside of one face, drawn from First on.
    void Flaws(int First,const FLoop& Loop,V Out,V Axis,const FRamp& Ink,const FCut& Cut,uint32 Seed)
    {
        const int Last=Skin.I.Num();
        const V Home=Loop[0].P;
        V X,Y=(Axis-Out*(Axis|Out)).GetSafeNormal(.04,V::ZeroVector);
        if(Y.IsZero())Basis(Out,X,Y);
        else X=Y^Out;
        FBox2D Room(ForceInit);
        for(const FNook& Nook:Loop)Room+=FVector2D((Nook.P-Home)|X,(Nook.P-Home)|Y);
        // The part in the soil does not count.
        if(Y.Z>.3)Room.Min.Y=FMath::Max(Room.Min.Y,(24.-Home.Z)/Y.Z);
        const double Wide=Room.Max.X-Room.Min.X,High=Room.Max.Y-Room.Min.Y;
        if(FMath::Min(Wide,High)<58.)return;
        auto Spot=[&](double U,double W){return Home+X*Mix(Room.Min.X,Room.Max.X,U)+Y*Mix(Room.Min.Y,Room.Max.Y,W);};

        const int Veils=FMath::Min(Cut.Veils+int(High/1200.),FMath::RoundToInt32(Wide*High/19000.));
        for(int K=0;K<Veils;++K)
        {
            const uint32 Key=Seed*53u+uint32(K);
            const double Long=FMath::Min3(.6*Wide,.55*High,Dice(Key,0,70.,185.)),Lean=Dice(Key,1,28.,62.)*(Chance(Key,2)<.5?-1.:1.);
            Veil(First,Last,Spot(Dice(Key,3,.28,.72),(K+Dice(Key,4,.25,.75))/Veils),X*cos(Lean*Deg)+Y*sin(Lean*Deg),Out,
                Long,Long*Dice(Key,5,.16,.32),Ink,Dice(Key,6,.26,.5));
        }
        const int Laths=Cut.Lane>0. && Wide>150. && High>280.?1+FMath::Min(2,int(High/950.)):0;
        for(int K=0;K<Laths;++K)
        {
            const uint32 Key=Seed*59u+uint32(K);
            const double Long=FMath::Min(.4*High,Dice(Key,0,190.,620.)),Half=.62*Long/High;
            Lath(First,Last,Spot(K%2?Dice(Key,1,.6,.88):Dice(Key,1,.12,.4),Mix(Half,1.-Half,(K+Dice(Key,2,.1,.9))/Laths)),Y,Out,
                Long,Dice(Key,3,4.,10.),Dice(Key,4,2.2,4.4),Ink);
        }
        const V Up=(V::UpVector-Out*Out.Z).GetSafeNormal(.02,Y);
        for(int K=0;K<Cut.Beads && Chance(Seed,70)<.62;++K)
        {
            const uint32 Key=Seed*61u+uint32(K);
            Rise(First,Last,Spot(Dice(Key,0,.24,.76),Dice(Key,1,.2,.6)),Up,Out,Dice(Key,2,2.8,5.4),3+int(2.6*Chance(Key,3)),Ink,Key);
        }
    }

    // Dresses a block. A crystal is cut along its grain, and that stands upright
    // unless the whole prism has come to lie. What is in the soil is not drawn.
    void Hew(const FHull& Hull,const FRamp& Ink,const FCut& Cut,uint32 Seed)
    {
        if(!Ornate)return;
        if(SaltBridge && Cut.Lane>0.)
        {
            Cleavage(Hull,Ink,Cut,Seed);
            return;
        }
        const FBody& B=Hull.Core;
        const bool Cleft=Cut.Lane>0.;
        const int Long=B.Half.Z>=(Cleft?.3:1.)*FMath::Max(B.Half.X,B.Half.Y)?2:B.Half.X>=B.Half.Y?0:1;
        const V Axis=Long==2?B.Turn.GetAxisZ():Long==0?B.Turn.GetAxisX():B.Turn.GetAxisY();
        const double Tall=2.*B.Half[Long],Foot=(Axis|B.At)-.5*Tall;
        // Where the long edges have a point each. One is at the hip, where the frost
        // that creeps up from the soil gives out. All sides share them, or daylight
        // would show through the seam.
        FStops Stops;
        if(Cleft && Tall>520.)
        {
            const double Soil=Axis.Z>.6?(Axis|B.At)-B.At.Z/Axis.Z:Foot,Hip=FMath::Max(Foot,Soil)+125.,Left=Foot+Tall-Hip;
            const int Count=FMath::Max(1,FMath::CeilToInt32(Left/430.));
            for(int K=0;K<Count;++K)Stops.Add(Hip+Left*(K+(K?Dice(Seed,900+K,-.17,.17):0.))/Count);
        }
        auto Tone=[&](V P)
        {
            const double Frost=Cleft?.17*(1.-Ease(0.,125.,P.Z)):0.;
            return Mix(Cut.Low,Cut.High,FMath::Clamp(((Axis|P)-Foot)/Tall,0.,1.))+.05*Cloud(P,650.,Seed)+Frost;
        };
        for(int K=0;K<Hull.Saws.Num();++K)
        {
            FLoop Loop=Hull.Side(K);
            if(Loop.Num()<3)continue;
            const V Out=Hull.Saws[K].Out;
            double Top=-1.e9;
            V Sum=V::ZeroVector;
            for(int J=0;J<Loop.Num();++J)
            {
                Top=FMath::Max(Top,Loop[J].P.Z);
                if(J>1)Sum+=(Loop[J-1].P-Loop[0].P)^(Loop[J].P-Loop[0].P);
            }
            if((Sum|Out)<8. || Top<2. || (Out.Z<-.6 && Top<24.))continue;
            const double Shade=Dice(Seed,K,-Cut.Vary,Cut.Vary)+.07*Out.Z;
            const uint32 Key=Seed*131u+uint32(K);
            const int First=Skin.I.Num();
            if(!Cleft || !Flank(Loop,Out,Hull.Saws,Axis,Stops,Ink,Cut,Shade,Key,Tone))
            {
                Notch(Loop,Axis,Stops);
                Pane(Loop,Out,Hull.Saws,Ink,Cut,Shade,Tone);
            }
            if(Cut.Veils+Cut.Beads>0 && Out.Z>-.35)Flaws(First,Loop,Out,Axis,Ink,Cut,Key);
        }
    }
    // A sheet that lies on the land. Its corners go round in order. Tilt turns
    // the light on it but not the sheet, so each pane mirrors its own sky.
    void Tile(TConstArrayView<V> P,const FRamp& Ink,const FCut& Cut,V Tilt,TFunctionRef<double(V)> Tone)
    {
        V Sum=V::ZeroVector;
        for(int J=2;J<P.Num();++J)Sum+=(P[J-1]-P[0])^(P[J]-P[0]);
        FLoop Loop;
        for(int J=0;J<P.Num();++J)Loop.Add({P[Sum.Z<0.?P.Num()-1-J:J],0});
        const FSaw Level[]={{V::UpVector,0.}};
        const int First=Skin.N.Num();
        Pane(Loop,V::UpVector,Level,Ink,Cut,0.,Tone);
        const V Normal=Tilt.GetSafeNormal();
        for(int K=First;K<Skin.N.Num();++K)Skin.N[K]=Normal;
    }

    // ---- Ice and snow.

    // A narrow crest catches the sky on one shoulder. Thick ice goes from
    // indigo in the folds to green-blue in the light coming through the wall.
    // Keep the glow in the alpha channel separate from the reflected colour.
    static Paint Glaze(Paint Base,double Depth,double Green,double Glint)
    {
        static const C Deep=Reef::Dye(0x263c85),Shallow=Reef::Dye(0x43decf),Light=Reef::Dye(0xf2ffff);
        const float Held=Base.Color.A;
        Base.Color=Blend(Base.Color,Deep,.5*Depth);
        Base.Color=Blend(Base.Color,Shallow,.24*Green);
        Base.Color=Blend(Base.Color,Light,.68*Glint);
        Base.Color.A=Held+float(.045*Glint);
        Base.Rough*=float(1.-.35*Glint);
        return Base;
    }

    // A frozen stream through its stations. Its ribs are one welded skin, each of them
    // round and pale in front, with a fold between it and the next that is deep and lit
    // from within. It is frosted over wherever it looks up. Where it has broken off,
    // every rib runs out in a drip of its own, and it is hollow underneath.
    void Flow(TConstArrayView<FStage> Stage,const FFlow& Style,uint32 Seed,const FRamp& Ink=Ice)
    {
        if(!Ornate)return;
        // Snow takes the shine off the ice, but the ice still glows a little below it.
        auto Coat=[&](double Tone,double Light,double Sheen,double Snowed)
        {
            Paint Mixed=Ink.Lit(Tone,FMath::Min(.7,Light)*(1.-.8*Snowed),Sheen*(1.-Snowed));
            const float Held=Mixed.Color.A;
            Mixed.Color=Blend(Mixed.Color,Snow.At(.82).Color,.8*Snowed);
            Mixed.Color.A=Held;
            Mixed.Rough=float(Mix(Mixed.Rough,.7,Snowed));
            return Mixed;
        };
        const double End=Stage.Num()-1.;
        auto Curve=[&](double T,auto Pick)
        {
            const int K=FMath::Clamp(int(T),0,Stage.Num()-2);
            const double U=T-K;
            const auto A=Pick(Stage[FMath::Max(0,K-1)]),B=Pick(Stage[K]),D=Pick(Stage[K+1]),
                E=Pick(Stage[FMath::Min(Stage.Num()-1,K+2)]);
            return B+((D-A)*U+(A*2.-B*5.+D*4.-E)*(U*U)+(B*3.-A-D*3.+E)*(U*U*U))*.5;
        };
        // How it lies at one point of its way. Front looks out of the rock.
        struct FLie
        {
            V Mid,Down,Side,Front;
            double Wide,Deep;
        };
        auto Place=[](const FStage& S){return S.P;};
        auto Lie=[&](double T)
        {
            FLie Now;
            Now.Mid=Curve(T,Place);
            // The whole depth of the water has to turn the corner. Following
            // just the centre tangent pinches the inner bend back on itself.
            const double Look=Waterfall?Mix(.66,.04,Ease(End-1.,End,T)):.04;
            Now.Down=(Curve(FMath::Min(End,T+Look),Place)-Curve(FMath::Max(0.,T-Look),Place)).GetSafeNormal(1.e-6,V(0.,0.,-1.));
            if(Waterfall && Now.Mid.Z<86.)
                Now.Down=FMath::Lerp(V(0.,0.,-1.),Now.Down,Ease(0.,86.,Now.Mid.Z)).GetSafeNormal();
            Now.Side=(Style.Side-Now.Down*(Style.Side|Now.Down)).GetSafeNormal();
            Now.Front=Now.Down^Now.Side;
            Now.Wide=FMath::Max(2.,Curve(T,[](const FStage& S){return S.Wide;}));
            Now.Deep=FMath::Max(2.,Curve(T,[](const FStage& S){return S.Deep;}));
            return Now;
        };

        // Rows close up wherever the outline bends and wherever somebody can walk up to
        // it, and spread out on a long drop. What is under the ground needs none. Far
        // counts them on the way down, and Gone is how much of the way lies behind.
        constexpr int Probes=12;
        TArray<double,TInlineAllocator<192>> Far,Gone;
        Far.Add(0.);
        Gone.Add(0.);
        FLie Was=Lie(0.);
        V Ran[2]={V::ZeroVector,V::ZeroVector};
        for(int K=1;K<=Probes*(Stage.Num()-1);++K)
        {
            const FLie Now=Lie(double(K)/Probes);
            const V Step[]={Now.Mid+Now.Front*Now.Deep-Was.Mid-Was.Front*Was.Deep,Now.Mid+Now.Side*Now.Wide-Was.Mid-Was.Side*Was.Wide};
            const double High=Ease(250.,700.,Now.Mid.Z);
            double Long=0.,Bend=0.;
            for(int J=0;J<2;++J)
            {
                const double Size=Step[J].Size();
                const V Run=Step[J].GetSafeNormal();
                Long=FMath::Max(Long,Size);
                if(K>1)Bend=FMath::Max(Bend,Size*V::Distance(Run,Ran[J]));
                Ran[J]=Run;
            }
            const double Span=Waterfall?Mix(32.,56.,High):Mix(90.,190.,High);
            const double Turn=Waterfall?Mix(3.5,8.,High):Mix(9.,36.,High);
            Far.Add(Far.Last()+(Now.Mid.Z<-4.?0.:FMath::Sqrt(FMath::Square(Long/Span)+Bend/Turn)));
            Gone.Add(Gone.Last()+V::Distance(Now.Mid,Was.Mid));
            Was=Now;
        }

        // The points across, from the crest of each rib to that of the next. They lie
        // closest where it turns over into the fold. Fewer go behind the rock.
        struct FRay
        {
            int Rib;
            double U,Full,Past;     // how far across, how full it is there, and how much of it is the next rib
        };
        const int Flutes=Style.Flutes;
        TArray<FRay,TInlineAllocator<160>> Rays;
        TArray<int,TInlineAllocator<20>> Crest;
        for(int K=0;K<Flutes;++K)
        {
            static constexpr double Six[]={0.,.2,.38,.5,.62,.8},Four[]={0.,.26,.5,.74},Two[]={0.,.5};
            static constexpr double Twelve[]={0.,.09,.19,.29,.38,.455,.5,.545,.62,.71,.81,.91};
            static constexpr double Eight[]={0.,.14,.28,.414,.5,.586,.72,.86};
            const double Share=(K+.5)/Flutes;
            const int Points=Share<.6 || Share>.92?Style.Fine*(Waterfall?2:1):
                Waterfall?(Style.Backed?4:6):(Style.Backed?2:4);
            TConstArrayView<double> Spread=Four;
            if(Points==12)Spread=Twelve;
            else if(Points==8)Spread=Eight;
            else if(Points==6)Spread=Six;
            else if(Points==2)Spread=Two;
            Crest.Add(Rays.Num());
            for(const double U:Spread)
            {
                const double Dome=1.-pow(2.*FMath::Min(U,1.-U),2.4);
                const double Full=Waterfall?Dome*Ease(0.,.31,Dome):Dome;
                Rays.Add({K,U,Full,Ease(0.,1.,U)});
            }
        }

        constexpr int Cuts=64;
        const int Cols=Rays.Num(),Rungs=FMath::Max(Stage.Num()+1,FMath::RoundToInt32(Far.Last()));
        FSheet Sheet;
        Sheet.Knots.Reserve((Rungs+1)*Cols+1);
        Sheet.Faces.Reserve(3*(2*Rungs+1)*Cols);
        TArray<V,TInlineAllocator<48>> Mids;
        V Down=V::ZeroVector,Brink=V::ZeroVector;
        for(int R=0,N=0;R<=Rungs;++R)
        {
            const double Goal=Far.Last()*R/Rungs;
            while(N+2<Far.Num() && (R==Rungs || Far[N+1]<Goal))++N;
            const double Part=R==Rungs?1.:FMath::Clamp((Goal-Far[N])/FMath::Max(1.e-6,Far[N+1]-Far[N]),0.,1.);
            const double T=(N+Part)/Probes,Fell=Mix(Gone[N],Gone[N+1],Part);
            const FLie Here=Lie(T);
            const double Wide=Here.Wide,Deep=Here.Deep,Cut=FMath::Max(0.,Curve(T,[](const FStage& S){return S.Flute;}));
            Down=Here.Down;
            Mids.Add(Here.Mid);
            if(!R)Brink=Here.Mid-Down*(.3*FMath::Min(Wide,Deep));
            // How fast it widens on its way. The shoulders of a bell look up as well.
            auto Girth=[](const FStage& S){return .5*(S.Wide+S.Deep);};
            const double Next=FMath::Min(End,T+.04),Last=FMath::Max(0.,T-.04);
            const double Flare=(Curve(Next,Girth)-Curve(Last,Girth))/FMath::Max(.5,V::Distance(Curve(Next,Place),Curve(Last,Place)));
            // Its outline, measured by length. Two slow waves widen some of the ribs at
            // the cost of others. They never cross.
            V Rim[Cuts+1];
            double Arc[Cuts+1]={};
            for(int J=0;J<=Cuts;++J)
            {
                const double A=Tau*J/Cuts,Y=sin(A);
                Rim[J]=Here.Side*(Wide*cos(A))+Here.Front*(Deep*Y*(Y<0.?.8:1.));
                if(J)Arc[J]=Arc[J-1]+V::Distance(Rim[J-1],Rim[J]);
            }
            for(const FRay& Ray:Rays)
            {
                // Whatever two ribs do each in their own way goes over from one to the other.
                const int Beside=(Ray.Rib+1)%Flutes,Near=Ray.U<.5?Ray.Rib:Beside;
                auto Both=[&](auto Of){return Mix(Of(Ray.Rib),Of(Beside),Ray.Past);};
                const double Along=4.*(Ray.Rib+Ray.U),Chute=.25*Tau*Along/Flutes+Seed%11+.18*T;
                const int J=int(Along);
                const double Jitter=Waterfall?.1:.19;
                double Share=(Along+Mix(Dice(Seed,J,-Jitter,Jitter),Dice(Seed,(J+1)%(4*Flutes),-Jitter,Jitter),Along-J)+.34*sin(.93*T+Seed%5))/(4.*Flutes);
                Share+=.027*sin(2.*Chute)+.011*sin(3.*Chute+.18*T+.84);
                if(Waterfall)Share+=.047*Both([&](int L){return sin(Fell*.006+2.1*L+Seed%9);})/Flutes;
                Share=(Share-floor(Share))*Arc[Cuts];
                int K=0;
                while(K<Cuts-1 && Arc[K+1]<Share)++K;
                const double Bit=(Share-Arc[K])/FMath::Max(1.e-6,Arc[K+1]-Arc[K]),A=Tau*(K+Bit)/Cuts;
                const double Depth=sin(A)<0.?.8*Deep:Deep;
                const V Arm=Waterfall?Here.Side*(Wide*cos(A))+Here.Front*(Depth*sin(A)):Rim[K]+(Rim[K+1]-Rim[K])*Bit;
                const V Out=Waterfall?(Here.Side*(Depth*cos(A))+Here.Front*(Wide*sin(A))).GetSafeNormal():
                    (Here.Side*((Arm|Here.Side)*Deep/Wide)+Here.Front*((Arm|Here.Front)*Wide/Deep)).GetSafeNormal(1.e-6,Here.Front);
                // Ribs swell and pinch on their way down, each in its own time. A narrow one
                // is shallow, and where the outline turns on the spot no fold is deeper than
                // there is room for.
                const double Broad=1.+.339*cos(2.*Chute)+.207*cos(3.*Chute+.18*T+.84);
                const double Room=pow(FMath::Square(Wide*sin(A))+FMath::Square(Deep*cos(A)),1.5)/(Wide*Deep);
                double Proud=(1.7*Ray.Full-.7)*Both([&](int L){return Dice(Seed,100+L,.6,1.3)*(.8+.3*sin(.0079*Fell+2.3*L+Seed%7));});
                Proud+=.4*FMath::Square(Ray.Full*FMath::Max(0.,sin(.0105*Fell+1.9*Near)));
                // A second current wells up beside a rib, runs part of the way
                // with it and merges back into it. Its wet side stays polished.
                double Rill=0.,Glint=0.,Pool=0.;
                if(Waterfall)
                {
                    const double Hand=Chance(Seed,420+Near)<.5?-1.:1.,U=Hand*(Ray.U<.5?Ray.U:Ray.U-1.);
                    const double Phase=Tau*Chance(Seed,440+Near),Wave=Fell*Dice(Seed,460+Near,.005,.013)+Phase;
                    const double Wane=.5+.5*sin(Wave);
                    const double Thin=Ease(.02,.76,Wane)*Ray.Full;
                    Rill=Thin*FMath::Square(FMath::Max(0.,1.-FMath::Square((U-.215-.07*cos(Wave))/.17)));
                    const double Shine=1.-Ease(.022,.147,FMath::Abs(U+.104-.06*sin(.012*Fell+Phase)));
                    Glint=Shine*Ease(-.55,.98,sin(.0063*Fell+Phase)+.36*sin(.022*Fell-Phase));
                    Pool=1.-Ease(8.,155.,Here.Mid.Z);
                    Proud=Proud*(.91+Ray.Full*(.38*Wane-.23))+.42*Rill+.12*Ray.Full*sin(.032*Fell+1.4*Phase);
                    Proud+=Pool*Ray.Full*(.31+.23*cos(5.*A+.7*Phase));
                }
                V P=Here.Mid+Arm+Out*FMath::Max(Cut*Proud*FMath::Min(1.,.35+.65*Broad),-.6*Room);
                // Paint runs down the ice in long streaks. It never starts over from one
                // row to the next.
                const double Sky=(Out.Z-Flare*Down.Z)/FMath::Sqrt(1.+Flare*Flare);
                const double Snowed=FMath::Max(Ease(.35,.85,Sky),.5*(1.-Ease(-10.,60.,P.Z)));
                const double Mist=Cloud(V(P.X,P.Y,.45*P.Z),420.,Seed),Wet=Cloud(V(P.X,P.Y,.25*P.Z),165.,Seed+3u);
                double Tone=Mix(.6,.2+.68*pow(Ray.Full,2.3),Both([&](int L){return .66+.2*cos(T*1.64+L);}))+Style.Shift
                    +Both([&](int L){return Dice(Seed,721+L,-.08,.08);})+.11*Mist-.06*T/End+.18*Snowed;
                if(Waterfall)
                {
                    // The light under the ice gathers in broad pools. Shorter
                    // strokes of frost break up the long reflections above it.
                    const double Hoar=Cloud(V(P.X,P.Y,.72*P.Z),78.,Seed+25u);
                    const double DepthTone=(1.-Ray.Full)*(.56-.35*Wet)+.2*(1.-Mist);
                    const double Clear=Ease(-.5,.7,Wet+.4*Mist)*Ease(.1,.73,Ray.Full);
                    const double Frost=FMath::Max(Snowed,Pool*Ease(.15,.85,Ray.Full+.34*Hoar));
                    Tone+=.13*Rill+.072*Hoar-.19*DepthTone+.07*Wet+.08*Pool;
                    const double Light=.095*(1.-Ray.Full)+Style.Behind*Ease(.05,.75,-Out.X)+.06*Clear;
                    if(Style.Hem>0.)
                    {
                        // Ease the arch up over several rows, leaving space
                        // for a hollow between the teeth even on a short bend.
                        const double EndRun=Ease(-.62*Style.Hem,0.,Fell-Gone.Last());
                        const double Hang=Both([&](int L){return Dice(Seed,490+L,-.062,.05);});
                        P+=Down*(.72*Style.Hem*EndRun*(.25*Ray.Full-.14+Hang));
                        Tone+=.09*EndRun;
                    }
                    const Paint UnderIce=Coat(Tone,Light,FMath::Clamp(.35+.34*Wet+.24*Rill,.05,.72),Frost);
                    Sheet.Knot(P,Glaze(UnderIce,DepthTone*(1.-Frost),Clear*(1.-Frost),Glint*(1.-Frost)));
                    continue;
                }
                if(R==Rungs && Style.Hem>0.)
                {
                    P+=Down*(Style.Hem*(.26*Ray.Full-.16));
                    Tone+=.08;
                }
                Sheet.Knot(P,Coat(Tone,.2*pow(1.-Ray.Full,.66)+Style.Behind*Ease(.05,.75,-Out.X),FMath::Clamp(.4+.42*Wet,.05,.75),Snowed));
            }
        }
        // Light runs down each rib without a break and rolls through the fold into the
        // next. It follows the ice from point to point, and no fold is sharp enough to
        // stop it.
        Sheet.Smooth(0,Rungs+1,Cols);
        Sheet.Tube(0,Rungs+1,Cols);
        const int Head=Sheet.Knot(Brink,Coat(.74+Style.Shift,0.,.3,.4));
        if(Waterfall)
        {
            // The source rolls back into the rock. Its exposed shoulders
            // keep the colour of the stream and turn white on top.
            const int Start=Sheet.Knots.Num();
            const V Source=Mids[0],Axis=(Source-Brink).GetSafeNormal();
            for(int R=0;R<3;++R)
            for(int J=0;J<Cols;++J)
            {
                constexpr double Width[]={.46,.83,.965},Fall[]={.92,.64,.29};
                const V Arm=Sheet.Knots[J].P-Source;
                const V P=Source+Arm*Width[R]+(Brink-Source)*Fall[R];
                const double White=Ease(.33,.92,(Arm.GetSafeNormal()*Width[R]-Axis*Fall[R]).Z);
                const Paint Frost=Coat(.53+.29*Rays[J].Full+Style.Shift,.05,.3,White);
                Sheet.Knot(P,Frost);
            }
            const int Last=Start+2*Cols;
            for(int J=0;J<Cols;++J)
            {
                const int Q=(J+1)%Cols;
                Sheet.Tri(Head,Start+Q,Start+J);
                Sheet.Quad(Last+J,Last+Q,Q,J);
            }
            Sheet.Tube(Start,3,Cols);
            Sheet.Smooth(Start,3,Cols);
            Sheet.Knots[Head].Lit=-Axis;
        }
        else for(int J=0;J<Cols;++J)Sheet.Tri(Head,(J+1)%Cols,J);
        if(Style.Hem>0.)
        {
            const V Mid=Mids.Last();
            const int Edge=Rungs*Cols,Lip=Sheet.Knots.Num();
            for(int J=0;J<Cols;++J)
            {
                V Arm=Sheet.Knots[Edge+J].P-Mid;
                Arm-=Down*(Arm|Down);
                Sheet.Knot(Mid+Arm*.55-Down*(.35*Style.Hem),Coat(.24+Style.Shift,Style.Behind,.2,0.));
            }
            const int Core=Sheet.Knot(Mid-Down*(.5*Style.Hem),Coat(.12+Style.Shift,Style.Behind,.2,0.));
            // Back is the near edge of the hollow. That is the edge of the skin itself,
            // unless there is a drip in front of it.
            TArray<int,TInlineAllocator<160>> Back;
            for(int J=0;J<Cols;++J)Back.Add(Edge+J);
            for(int K=0;K<Flutes;++K)
            {
                // All of a rib runs out into its drip, from one fold to the other. Root goes
                // round that, first along the skin and then behind it.
                int Left=Crest[K],Count=1;
                for(;Rays[(Left+Cols-1)%Cols].Full>0.;++Count)Left=(Left+Cols-1)%Cols;
                while(Rays[(Left+Count)%Cols].Full>0.)++Count;
                if(Count<3)continue;
                TArray<int,TInlineAllocator<24>> Root;
                for(int I=0;I<Count;++I)Root.Add(Edge+(Left+I)%Cols);
                for(int I=Count-2;I>0;--I)
                {
                    const int J=(Left+I)%Cols;
                    const V Rib=Sheet.Knots[Edge+J].P,Hollow=Sheet.Knots[Lip+J].P;
                    Back[J]=Sheet.Knot(Rib+(Hollow-Rib)*.3,Coat(.4+Style.Shift,.6*Style.Behind,.3,0.));
                    Root.Add(Back[J]);
                }
                const int Sides=Root.Num();
                V Heart=V::ZeroVector;
                for(const int J:Root)Heart+=Sheet.Knots[J].P/double(Sides);
                const V Span=Sheet.Knots[Root[Count-1]].P-Sheet.Knots[Root[0]].P;
                const V Across=(Span-Down*(Span|Down)).GetSafeNormal(),Fore=Across^Down;
                const double Half=.5*Span.Size(),Long=Style.Hem*Dice(Seed,300+K,.35,1.);
                double Brow=(Sheet.Knots[Edge+Crest[K]].P-Heart)|Down;
                const V Stray(Dice(Seed,340+K,-.06,.06)*Long,Dice(Seed,380+K,-.06,.06)*Long,0.);
                // From this wide, scalloped root the neck gathers into a much
                // smaller round thread. Its last growth hangs almost straight
                // down, even where the shelf above leans out over the pool.
                const bool Snapped=Waterfall && Chance(Seed,510+K)<.24;
                const double Reach=Snapped?Dice(Seed,530+K,.48,.76):1.;
                const double Phase=Tau*Chance(Seed,550+K),Fat=Dice(Seed,570+K,.74,1.14);
                const double Neck=FMath::Min(.88*Half,.43*Long);
                const V Bend=Waterfall?(V(0.,0.,-1.)-Down)*(.46*Long):V::ZeroVector;
                if(Waterfall)for(int I:Root)Brow=FMath::Max(Brow,(Sheet.Knots[I].P-Heart)|Down);
                auto Plumb=[&](double Part){return Heart+Down*Mix(Brow,Long*Reach,Part)+(Stray+Bend)*(Part*Part*Reach);};
                const int Rings=Waterfall?7:2,Start=Sheet.Knots.Num();
                int Above=INDEX_NONE;
                for(int R=0;R<Rings;++R)
                {
                    static constexpr double Steps[]={.065,.16,.31,.56,.77,.92,.982};
                    static constexpr double Radius[]={.72,.54,.39,.265,.148,.071,.042};
                    const double Part=Waterfall?Steps[R]:R?.56:.2;
                    const int Ring=Sheet.Knots.Num();
                    for(int I=0;I<Sides;++I)
                    {
                        const double A=UE_DOUBLE_PI*I/(Count-1);
                        if(!Waterfall)
                        {
                            Sheet.Knot(Plumb(Part)+(Fore*((R?.19:.32)*sin(A))-Across*((R?.21:.5)*cos(A)))*Half,
                                Coat((R?.86:.7)+Style.Shift,R?.18:.14,.6,0.));
                            continue;
                        }
                        const double Flute=cos(3.*A+Phase+.86*Part);
                        const double RadiusAt=Radius[R]+(Snapped?.24*Ease(.35,.86,Part)*(R==6?.72:1.):0.);
                        const double Size=Neck*Fat*RadiusAt*(1.+.09*Flute+.07*sin(2.*A-Phase));
                        V P=Plumb(Part)+(Fore*(Mix(.59,1.,Ease(0.,.48,Part))*sin(A))-Across*cos(A))*Size;
                        if(R<2)P+=(Sheet.Knots[Root[I]].P-P)*(R?.15:.51);
                        if(Snapped)P+=Down*(Size*.35*cos(A+Phase)*Ease(.62,.89,Part));
                        const double Glint=Ease(.52,.995,cos(A-1.03+.25*sin(Phase)))*(.85-.4*Part);
                        const double Pale=.5+.37*Part+.11*Flute+.08*sin(A)+Style.Shift+(Snapped && R==6?.14:0.);
                        Sheet.Knot(P,Glaze(Coat(Pale,.09+.11*Part,.52,0.),.42*(1.-Part),.42,Glint));
                    }
                    for(int I=0;I<Sides;++I)
                    {
                        const int Q=(I+1)%Sides;
                        Sheet.Quad(R?Above+I:Root[I],R?Above+Q:Root[Q],Ring+Q,Ring+I);
                    }
                    Above=Ring;
                }
                const int Tip=Sheet.Knot(Plumb(1.),Coat(Snapped?.43:.97,.22,.5,0.));
                for(int I=0;I<Sides;++I)Sheet.Tri(Above+I,Above+(I+1)%Sides,Tip);
                if(Waterfall)
                {
                    Sheet.Smooth(Start,Rings,Sides,Snapped?INDEX_NONE:Tip);
                    // A smaller runnel beside a broken one follows the edge of
                    // the actual fold. Its root stays embedded as the lip moves.
                    if((Snapped || Chance(Seed,590+K)<.28) && Half>24.)
                    {
                        const int J=Root[Phase<UE_DOUBLE_PI?1:Count-2];
                        Fang(Sheet.Knots[J].P-Fore*4.,Long*Dice(Seed,610+K,.36,.82),FMath::Min(11.,Half*.24),Seed*89u+K,Ink);
                    }
                }
            }
            if(Waterfall && Style.Backed)
            {
                // A second, finer fringe runs across the cantilevered lip.
                // Anchor each one right in the scallop, including at the ends
                // where the river curves far back from its centre.
                constexpr double Drops[]={170.,90.,260.,140.,0.,200.,330.,160.,100.,230.,120.,180.};
                for(int I=0;I<int(UE_ARRAY_COUNT(Drops));++I)
                {
                    if(!Drops[I])continue;
                    const int J=FMath::RoundToInt32((.08+.91*(I+.5)/UE_ARRAY_COUNT(Drops))*Crest[Flutes/2]);
                    const FKnot& N=Sheet.Knots[Edge+J];
                    Fang(N.P-N.Lit*6.,Drops[I],3.5+sqrt(Drops[I]),128u*31u+I,Ink);
                }
            }
            // Between two of them the ice draws back in an arch.
            for(int J=0;J<Cols;++J)
            {
                const int Q=(J+1)%Cols;
                Sheet.Quad(Back[J],Back[Q],Lip+Q,Lip+J);
                Sheet.Tri(Lip+J,Lip+Q,Core);
            }
        }
        Lay(Sheet,-.1);

        // Air that was caught on its way up, wherever somebody can come close to it.
        TArray<int,TInlineAllocator<16>> Low;
        for(int R=0;R<Rungs;++R)
            if(FMath::Min(Mids[R].Z,Mids[R+1].Z)>2. && FMath::Max(Mids[R].Z,Mids[R+1].Z)<390. && Mids[R].Z-Mids[R+1].Z>(Waterfall?17.:50.))Low.Add(R);
        for(int K=0;K<Flutes && Low.Num();K+=Waterfall?1:2)
        {
            // It lies on the full side of a rib, in either triangle next to the crest. The
            // corners of that go from the lowest up.
            const uint32 Key=Seed*67u+uint32(K);
            const int Rib=Waterfall?K:int(Flutes*Chance(Key,1));
            const int Row=Low[int(Low.Num()*Chance(Key,0))],First=6*(Row*Cols+Crest[Rib])+(Chance(Key,2)<.5?3:0);
            const double Size=(Waterfall?Dice(Key,3,.052,.082):Dice(Key,3,.044,.066))*(Mids[Row].Z-Mids[Row+1].Z);
            int Corner[]={Sheet.Faces[First],Sheet.Faces[First+1],Sheet.Faces[First+2]};
            for(const int J:{0,1,0})
                if(Sheet.Knots[Corner[J]].P.Z>Sheet.Knots[Corner[J+1]].P.Z)Swap(Corner[J],Corner[J+1]);
            const FKnot A=Sheet.Knots[Corner[0]],B=Sheet.Knots[Corner[1]],D=Sheet.Knots[Corner[2]];
            const V Way=((B.P-A.P)^(D.P-A.P)).GetSafeNormal();
            FSpot Spot;
            Spot.Normal=(Way|(A.P-Mids[Row]))<0.?-Way:Way;
            for(int J=0;J<4;++J)
            {
                const double U=.2+.05*J,W=.16+.13*J;
                Spot.P=A.P+(B.P-A.P)*U+(D.P-A.P)*W;
                Spot.Dye=A.Ink.Color*float(1.-U-W)+B.Ink.Color*float(U)+D.Ink.Color*float(W);
                Spot.Rough=A.Ink.Rough;
                Bead(Spot,Spot.Normal,Size*(1.-.19*J),Ink);
            }
        }
    }
    // One icicle, or with Way turned up a stub of ice on the floor. It is wide at the
    // root and thins out quickly, and what is as thick as a trunk still has its ribs.
    void Fang(V Root,double Long,double R,uint32 Seed,const FRamp& Ink,V Way=V(0.,0.,-1.),bool FromWall=false)
    {
        if(!Ornate)return;
        if(SaltBridge)
        {
            // The undersides of the salt spans end in blades, with an
            // occasional shorter growth breaking away from the same root.
            Spike(Root,Way,.84*R,Long,Seed,Ink);
            if(Long>105.)
            {
                const V Fork=(Way+Ray(Dice(Seed,83,0.,360.))*.24).GetSafeNormal();
                Spike(Root,Fork,.47*R,Long*.59,Seed+313u,Ink);
            }
            return;
        }
        if(Waterfall)
        {
            // Meltwater runs over the stone before dropping. Roll the section
            // round the bend with it so there is a real join, even in profile.
            static constexpr double Stop[]={-.065,-.016,.066,.18,.34,.55,.76,.91,.978};
            static constexpr double Full[]={.89,1.04,.91,.68,.51,.36,.205,.091,.056};
            const int Cols=R>18.?12:R>10.?10:8,Rows=Long>110. || FromWall?9:6;
            const double Phase=Tau*Chance(Seed,0),Fat=Dice(Seed,3,.73,1.22);
            const bool Stub=Way.Z>0.;
            V X,Y;
            Basis(Way,X,Y);
            const V Stray=(X*Dice(Seed,1,-1.,1.)+Y*Dice(Seed,2,-1.,1.))*(.046*Long);
            FSheet Sheet;
            for(int K=0;K<Rows;++K)
            {
                const int Row=FMath::RoundToInt32(8.*K/(Rows-1));
                const double T=Stop[Row],Part=FMath::Max(T,0.);
                double Girth=Full[Row]*Mix(1.,Fat,Ease(.02,.32,Part));
                if(Stub)Girth+=.29*Ease(.24,.84,Part)*(Row==8?.65:1.);
                V Mid=Root+Way*(Long*T)+Stray*(T*T)+X*(.09*R*sin(7.*T+Phase));
                V Round=Y;
                if(FromWall && Row<3)
                {
                    static constexpr double Trail[]={74.,26.,6.},Slope[]={5.,1.4,.35};
                    Mid-=Y*Trail[Row]+Way*(R*Slope[Row]*.21);
                    Round=((Way+Y*Slope[Row])^X).GetSafeNormal();
                }
                for(int J=0;J<Cols;++J)
                {
                    const double A=Tau*J/Cols+Phase+.27*Part,Lobe=cos(3.*A+Phase+.86*T);
                    const double Radius=R*Girth*(1.+.094*cos(2.*A+Phase)+.065*Lobe+.042*sin(14.*T+Phase));
                    const double Pale=.53+.38*Part+.096*Lobe+.09*cos(A-Phase);
                    const double Glint=Ease(.52,.98,cos(A-1.3-.26*Lobe))*Ease(-.1,.34,T);
                    Sheet.Knot(Mid+(X*cos(A)+Round*sin(A))*Radius,
                        Glaze(Ink.Lit(Pale,.065+.13*Part,.44),.4*(1.-Part),.45,Glint));
                }
            }
            Sheet.Tube(0,Rows,Cols);
            const int Head=Sheet.Knot(Root-Way*(.08*Long)-(FromWall?Y*80.:V::ZeroVector),Ink.At(.45));
            const int Tip=Sheet.Knot(Root+Way*Long+Stray,Ink.At(.98,.18,.36)),Last=(Rows-1)*Cols;
            for(int J=0;J<Cols;++J)
            {
                Sheet.Tri(Head,(J+1)%Cols,J);
                Sheet.Tri(Last+J,Last+(J+1)%Cols,Tip);
            }
            Sheet.Smooth(0,Rows,Cols,Tip);
            Lay(Sheet,-.1);
            return;
        }
        // Whatever stands on a floor or hangs over a door is looked at from close by. The
        // rest is out of reach and only has to be as smooth as it is long.
        const bool Trunk=R>30.,Stub=Way.Z>0.;
        const int Cols=Trunk?20:Stub?10:Root.Z<700.?8:Long>170.?6:5,Rungs=Trunk?6:Stub || Long>170.?4:Long>75.?3:2;
        const double Phase=Tau*Chance(Seed,0),Reach=Rungs>3?.83:.53;
        V X,Y;
        Basis(Way,X,Y);
        const V Stray=(X*Dice(Seed,1,-1.,1.)+Y*Dice(Seed,2,-1.,1.))*(.05*Long);
        FSheet Sheet;
        for(int K=0;K<Rungs;++K)
        for(int J=0;J<Cols;++J)
        {
            // Four points go to a rib, and it is as round as the ribs of a fall. The root
            // flares, and slow waves round the outline keep it from being a cone.
            static constexpr double Ribs[]={.13,.08,-.13,.08};
            const double T=Reach*pow(K/(Rungs-1.),1.25)-.05,A=Phase+Tau*(J+.2*K)/Cols,Rib=Trunk?Ribs[J%4]:0.;
            const double Girth=.78*pow(1.-T,.9)+.3*FMath::Exp(-8.*(T+.05)),Wave=1.+.07*cos(2.*A+Phase)+.045*cos(3.*A+2.7*Phase);
            const double Pale=.42+(T>.18?.72:-.78)*(T-.18),Light=FMath::Min(.02+.43*(T+.05),.105+.09*T);
            Sheet.Knot(Root+Way*(Long*T)+Stray*(T*T)+(X*cos(A)+Y*sin(A))*(R*Girth*(Wave+Rib)),
                Ink.Lit(Pale+Dice(Seed,50+J%8,-.06,.06)+1.6*Rib,Light-.5*FMath::Min(0.,Rib),.35));
        }
        Sheet.Tube(0,Rungs,Cols);
        const int Tip=Sheet.Knot(Root+Way*Long+Stray,Ink.Lit(1.,.2,.35)),Last=(Rungs-1)*Cols;
        for(int J=0;J<Cols;++J)Sheet.Tri(Last+J,Last+(J+1)%Cols,Tip);
        Lay(Sheet,-.1);
    }
    // Icicles along an edge, each with its length written down. A fringe drawn
    // by a formula looks like a comb. Zero leaves a gap.
    void Fringe(V From,V To,std::initializer_list<double> Drops,uint32 Seed,const FRamp& Ink=Ice)
    {
        if(!Ornate)return;
        int K=0;
        for(const double Long:Drops)
        {
            const double U=(K+.5+Dice(Seed,K,-.28,.28))/double(Drops.size());
            if(Long>0.)
                Fang(From+(To-From)*U+V(Dice(Seed,50+K,-9.,9.),Dice(Seed,90+K,-9.,9.),0.),Long,3.5+1.05*sqrt(Long),
                    Seed*31u+uint32(K),Ink,V(0.,0.,-1.),From.Z>700.);
            ++K;
        }
    }
    // Powder in the shade picks up blue from the river. A thin pale rim
    // catches light on the windward side. The soft finish stays on the snow.
    static Paint Powder(double Height,double Lee,double Mottle)
    {
        const double High=Ease(-.29,.96,Height);
        Paint Coat=Snow.At(.21+.67*High+.08*Mottle-.095*Lee*(1.-High));
        const float Held=Coat.Color.A;
        static const C Shade=Reef::Dye(0x6484cf),Sun=Reef::Dye(0xffe9eb);
        Coat.Color=Blend(Coat.Color,Shade,.48*(1.-High)*(.7+.3*Lee));
        Coat.Color=Blend(Coat.Color,Sun,.16*High*Ease(-.6,.85,Mottle-Lee));
        Coat.Color.A=Held;
        return Coat;
    }

    // The same wind that carries the spindrift scours a long hollow on one
    // side and piles the snow into an overhanging lip on the other.
    void Snowbank(V At,V Size,FQuat Turn,uint32 Seed)
    {
        constexpr double Spread[]={.79,.997,1.025,.997,.91,.76,.54,.31,.13};
        constexpr double Rise[]={-.62,-.19,.036,.26,.51,.73,.89,.965,.994};
        constexpr int Rings=int(UE_ARRAY_COUNT(Spread));
        const int Cols=FMath::Clamp(FMath::RoundToInt32(.1*FMath::Sqrt(Size.X*Size.X+Size.Y*Size.Y)),16,48);
        const V Wind=Turn.UnrotateVector(Kit.Heading.UnrotateVector(V(.912,.41,0.))).GetSafeNormal2D();
        const double One=Tau*Chance(Seed,0),Two=Tau*Chance(Seed,1),Three=Tau*Chance(Seed,2);
        auto Round=[](double X){return X*pow(.024+X*X,-.1);};
        auto Place=[&](V Arm){return At+Turn.RotateVector(Arm*Size);};
        FSheet Sheet;
        for(int R=0;R<Rings;++R)
        for(int J=0;J<Cols;++J)
        {
            const double A=Tau*J/Cols,Wide=Spread[R],High=Rise[R];
            const V Way(cos(A),sin(A),0.);
            const double Lee=Way|Wind,Lobe=.64*sin(3.*A+One)+.36*sin(5.*A+Two);
            const double Windward=Ease(-.05,.85,-Lee),Roll=Ease(-.13,.82,Lee);
            const double Drift=Ease(-.06,.97,High),Bulge=4.*Drift*(1.-Drift);
            const double Wave=.058*cos(2.*A+Three)+.086*Lobe+.023*cos(7.*A+One+.85*High);
            const double Reach=Wide*(.975+Wave+.091*Roll*Bulge-.132*Windward*Drift);
            const double Lifted=High+Bulge*(.089*Lobe+.056*Lee+.037*sin(5.*A+Three+1.4*High));
            const V Arm=V(Round(Way.X)*Reach,Round(Way.Y)*Reach,Lifted)+Wind*(.102*Drift);
            const V P=Place(Arm);
            const double Grain=Cloud(P,106.,Seed)+.56*Cloud(P,56.,Seed+7u);
            const double Rime=.09*Ease(-.15,.14,High)*(1.-Ease(.14,.54,High))*Roll;
            Sheet.Knot(P,Powder(Lifted+Rime,Lee,Grain));
        }
        Sheet.Tube(0,Rings,Cols);
        const int Top=Sheet.Knot(Place(Wind*.102+V::UpVector),Powder(1.,0.,Cloud(At,106.,Seed)));
        const int Last=(Rings-1)*Cols;
        for(int J=0;J<Cols;++J)Sheet.Tri(Last+J,Last+(J+1)%Cols,Top);
        Sheet.Smooth(0,Rings,Cols,Top);
        Sheet.Knots[Top].Lit=Turn.GetAxisZ();
        Lay(Sheet,-.1,Turn.GetAxisZ());
    }

    // Something soft that the wind has laid down, on the level or on a slope. Its
    // hem runs under what it lies on, its brow is full and round, and its crest has
    // blown toward one end.
    void Pillow(V At,V Size,FQuat Turn,uint32 Seed,const FRamp& Ink=Snow)
    {
        if(!Ornate)return;
        if(Waterfall)
        {
            Snowbank(At,Size,Turn,Seed);
            return;
        }
        constexpr double Share[]={1.05,.98,.8,.46},Rise[]={-.3,.22,.7,.95},Pale[]={.4,.5,.74,.88};
        // Nobody comes close to what lies on the high terraces.
        const bool Far=At.Z>900.;
        const int Rings=Far?3:4;
        const int Cols=Far?12:FMath::Clamp(FMath::RoundToInt32(Tau*FMath::Sqrt(.5*(Size.X*Size.X+Size.Y*Size.Y))/72.),14,24);
        const double One=Tau*Chance(Seed,0),Two=Tau*Chance(Seed,1),Three=Tau*Chance(Seed,2);
        auto Square=[](double X){return X<0.?-pow(-X,.78):pow(X,.78);};
        FSheet Sheet;
        for(int R=0;R<Rings;++R)
        for(int J=0;J<Cols;++J)
        {
            // The outline wanders in a few long waves, and never from point to point.
            const int I=Far && R?R+1:R;
            const double A=Tau*J/Cols,Out=Share[I]*(.97+.07*sin(2.*A+One)+.05*sin(3.*A+Two)+.028*sin(5.*A+Three));
            const double High=Rise[I]*(I?1.+(.1*sin(2.*A+Two)+.06*sin(3.*A+Three))*(1.25-Rise[I]):1.);
            const V Arm(Size.X*(Out*Square(cos(A))+.15*FMath::Max(0.,Rise[I])),Size.Y*Out*Square(sin(A)),Size.Z*High);
            const V P=At+Turn.RotateVector(Arm);
            Sheet.Knot(P,Ink.At(Pale[I]+.06*Cloud(P,130.,Seed)));
        }
        Sheet.Tube(0,Rings,Cols);
        const int Crown=Sheet.Knot(At+Turn.RotateVector(V(.15*Size.X,0.,Size.Z)),Ink.At(.92)),Last=(Rings-1)*Cols;
        for(int J=0;J<Cols;++J)Sheet.Tri(Last+J,Last+(J+1)%Cols,Crown);
        Lay(Sheet,0.);
    }
    void Drift(V At,V Size,double Yaw,uint32 Seed,const FRamp& Ink=Snow)
    {
        Pillow(At,Size,FQuat(V::UpVector,Yaw*Deg),Seed,Ink);
    }
    // What has thawed, run down a flat side and frozen again. It wanders a little
    // and ends in a bead.
    void Trickle(V Top,V Foot,V Out,double Half,uint32 Seed)
    {
        constexpr double Down[]={0.,.27,.58,.87,1.},Full[]={1.,.78,.56,.84,.0};
        const V Side=(Out^(Foot-Top)).GetSafeNormal();
        const double Phase=Tau*Chance(Seed,0);
        const int First=Skin.P.Num();
        for(int K=0;K<5;++K)
        {
            const double Broad=Half*Full[K];
            const V Mid=Top+(Foot-Top)*Down[K]+Side*(Half*1.1*sin(4.4*Down[K]+Phase));
            Put(Skin,Mid-Side*Broad-Out*.3,(Out-Side*.9).GetSafeNormal(),Ice.At(.52,0.,.4));
            Put(Skin,Mid+Out*(.5*Broad-.3),Out,Ice.Lit(.84,.12,.6));
            Put(Skin,Mid+Side*Broad-Out*.3,(Out+Side*.9).GetSafeNormal(),Ice.At(.46,0.,.4));
        }
        for(int K=First;K<First+12;K+=3)for(int J=0;J<2;++J)Quad(Skin,K+J,K+J+1,K+J+4,K+J+3,Out);
    }
    // Snow that the wind takes off an edge: one long plume, and a lock of it that comes
    // away on the lee side and curls off by itself. Both are puffed out like a sail and
    // turn over a little on their way, so light rolls across them. Breeze reads the
    // sway of a point from UV0.X, and that is zero where the wisp leaves the stone.
    void Wisp(V Root,double Long,double Rise,double Half,uint32 Seed)
    {
        if(!Ornate)return;
        const V Wind=Kit.Heading.UnrotateVector(V(.912,.41,0.)).GetSafeNormal(),Aside=V::UpVector^Wind;
        const double Phase=Tau*Chance(Seed,0),Lean=Dice(Seed,1,-.9,.9),Hand=Lean<0.?-1.:1.;
        // A strand covers some stretch of the way. By its end it has strayed by Off.
        auto Strand=[&](int Rungs,double From,double To,double Full,double Off)
        {
            auto Path=[&](double T)
            {
                return Root+Wind*(Long*T)+Lift(Rise*sin(2.2*T))+Aside*(.08*Long*T*sin(5.*T+Phase))
                    +(Lift(.6)+Aside*Hand)*(Off*FMath::Square(FMath::Max(0.,T-From)/(To-From)));
            };
            const int First=Air.P.Num();
            for(int R=0;R<=Rungs;++R)
            {
                const double Part=double(R)/Rungs,T=Mix(From,To,Part),Wide=Full*sin(UE_DOUBLE_PI*pow(.02+.96*Part,.6)),Turn=Lean+.8*Hand*T;
                const V Run=(Path(T+.01)-Path(T-.01)).GetSafeNormal(),Tall=Lift(cos(Turn))+Aside*sin(Turn);
                const V Broad=(Tall-Run*(Tall|Run)).GetSafeNormal(),Out=Run^Broad;
                for(int J=0;J<3;++J)
                {
                    const double Side=J-1.;
                    C Dye=Snow.At(Mix(.6,.95,T)+.16*Side).Color;
                    Dye.A=.02f;
                    Put(Air,Path(T)+Broad*(Side*Wide)+Out*(J==1?.42*Wide:0.),(Out+Broad*(1.1*Side)).GetSafeNormal(),Paint(Dye,float(1.7*T)));
                }
            }
            for(int R=0;R<Rungs;++R)for(int J=0;J<2;++J)
            {
                const int K=First+3*R+J;
                Quad(Air,K,K+1,K+4,K+3,Air.N[First+3*R+1]);
            }
        };
        Strand(10,0.,1.,Half,0.);
        Strand(7,.3,.88,.45*Half,3.4*Half);
    }

    // ---- Basalt.

    // One column, from Foot to the broken head at Crown. Back points into the
    // rock behind it. Sides that face that way are drawn for the length Bare
    // below the head and no further.
    void Pipe(V Foot,V Crown,FQuat Turn,double R,const FRank& Style,uint32 Seed,V Back=V::ZeroVector,double Bare=0.)
    {
        if(!Ornate)return;
        const int N=5+int(2.3*Chance(Seed,0));
        const double Phase=Tau*Chance(Seed,1),Long=FMath::Max(1.,V::Distance(Foot,Crown)),Shade=Dice(Seed,4,-.09,.09);
        const V Axis=(Crown-Foot)/Long,X=Turn.GetAxisX(),Y=Turn.GetAxisY();
        const V Slope=(X*Dice(Seed,2,-1.,1.)+Y*Dice(Seed,3,-1.,1.))*Style.Slant;
        V Arm[8],Out[8],Head[8];
        for(int J=0;J<N;++J)
        {
            const double A=Phase+Tau*(J+Dice(Seed,10+J,-.16,.16))/N;
            Arm[J]=(X*cos(A)+Y*sin(A))*(R*Dice(Seed,20+J,.93,1.07));
            Head[J]=Crown+Arm[J]*.97+Axis*(Arm[J]|Slope);
        }
        for(int J=0;J<N;++J)
        {
            const V& Next=Arm[(J+1)%N];
            const V Flank=((Next-Arm[J])^Axis).GetSafeNormal(1.e-6,X);
            Out[J]=(Flank|(Next+Arm[J]))<0.?-Flank:Flank;
        }
        const int Thaw=Style.Fresh>0. && Chance(Seed,40)<.5?int(N*Chance(Seed,41)):INDEX_NONE;
        for(int J=0;J<N;++J)
        {
            const int Q=(J+1)%N;
            const bool Hidden=(Out[J]|Back)>.3;
            if(Hidden && Bare<=0.)continue;
            const double Start=Hidden?FMath::Max(0.,Long-Bare):0.,Tone=Shade+Dice(Seed,30+J,-.1,.1);
            // Two sides give the edge between them the same light and the same tone.
            const V Near=(Out[J]+Out[(J+N-1)%N]).GetSafeNormal(),Far=(Out[J]+Out[Q]).GetSafeNormal();
            const int Rungs=1+int((Long-Start)/640.),Lanes=Style.Fine?4:2,K=Skin.P.Num();
            for(int I=0;I<=Rungs;++I)
            {
                const double Z=Mix(Start,Long,double(I)/Rungs),Climb=Mix(Style.Low,Style.High,Z/Long),T=Climb+Tone,Worn=Climb+Shade+.28;
                const V A=I<Rungs?Foot+Arm[J]+Axis*Z:Head[J],B=I<Rungs?Foot+Arm[Q]+Axis*Z:Head[Q];
                if(!Style.Fine)
                {
                    Put(Skin,A,Out[J],Basalt.At(T));
                    Put(Skin,B,Out[J],Basalt.At(T));
                    continue;
                }
                const V Lip=(B-A)*FMath::Min(.2,7./FMath::Max(1.,V::Distance(A,B)));
                Put(Skin,A,Near,Basalt.At(Worn));
                Put(Skin,A+Lip,Out[J],Basalt.At(T));
                Put(Skin,B-Lip,Out[J],Basalt.At(T));
                Put(Skin,B,Far,Basalt.At(Worn));
            }
            for(int I=0;I<Rungs;++I)
            for(int L=0;L+1<Lanes;++L)
            {
                const int At=K+I*Lanes+L;
                Face(Skin,At,At+1,At+1+Lanes,Out[J]);
                Face(Skin,At,At+1+Lanes,At+Lanes,Out[J]);
            }
            if(J!=Thaw || Hidden)continue;
            // It starts under the snow and keeps to the last stretch of this very side.
            const double Share=Dice(Seed,42,.3,.7);
            const V High=Head[J]+(Head[Q]-Head[J])*Share,Low=Foot+Arm[J]+(Arm[Q]-Arm[J])*Share+Axis*Mix(Start,Long,1.-1./Rungs);
            Trickle(High,High+(Low-High)*Dice(Seed,43,.3,.8),Out[J],R*Dice(Seed,44,.05,.09),Seed*7u+uint32(J));
        }
        if(Style.Fresh<=0.)
        {
            const V Normal=(Axis-Slope).GetSafeNormal();
            const int K=Put(Skin,Crown,Normal,Basalt.At(Style.High+.06+Shade));
            for(int J=0;J<N;++J)Put(Skin,Head[J],Normal,Basalt.At(Style.High+.3+Shade));
            for(int J=0;J<N;++J)Face(Skin,K,K+1+J,K+1+(J+1)%N,Normal);
            return;
        }
        // Where somebody can stand beside it the snow lies thick, with no corners and a
        // full brow that hangs over the edge. Further up it only rounds off the head.
        const bool Reached=Style.Fine || Crown.Z<700.;
        const double Fresh=Style.Fresh*(Reached?1.55:1.2);
        if(Waterfall)
        {
            // Begin on the actual sawn outline. Higher up, round each corner
            // into the next and carry a little extra snow over the lee edge.
            constexpr double Width[]={1.,1.073,1.186,1.134,.87,.44};
            constexpr double Height[]={0.,-.16,.18,.62,.91,1.09};
            constexpr int Rows=int(UE_ARRAY_COUNT(Width));
            const int Steps=Reached?4:2,Cols=Steps*N;
            const V Wind=Kit.Heading.UnrotateVector(V(.912,.41,0.));
            FSheet Snowcap;
            for(int I=0;I<Rows;++I)
            for(int J=0;J<Cols;++J)
            {
                const int K=J/Steps,Q=(K+1)%N;
                const double T=double(J%Steps)/Steps;
                const V Edge=Head[K]+(Head[Q]-Head[K])*T;
                if(!I)
                {
                    Snowcap.Knot(Edge,Powder(-.24,.5,Shade));
                    continue;
                }
                const int Centre=T>.5?Q:K;
                const double Bit=T>.5?T-.5:T+.5;
                const V Left=Head[(Centre+N-1)%N]-Head[Centre],Right=Head[(Centre+1)%N]-Head[Centre];
                const V Curve=Head[Centre]+(Left*FMath::Square(1.-Bit)+Right*FMath::Square(Bit))*.5;
                const V Brow=Edge-Crown+(Curve-Edge)*(I==1?.23:I==2?.67:1.);
                const double Lee=Brow.GetSafeNormal()|Wind,A=Tau*J/Cols;
                const double Wave=.062*sin(2.*A+Phase)+.052*cos(3.*A-Phase)+.085*Lee;
                const double Rim=I==1?.28:I==5?.14:1.;
                const double High=Height[I]+Rim*Wave*(I<3?-1.:.55);
                const V P=Crown+Brow*(Width[I]+Rim*.58*Wave)+Axis*(High*Fresh);
                Snowcap.Knot(P,Powder(High,Lee,Cloud(P,86.,Seed)+Shade));
            }
            const int Top=Snowcap.Knot(Crown+Axis*(1.16*Fresh),Powder(1.,0.,Shade)),Last=(Rows-1)*Cols;
            for(int J=0;J<Cols;++J)Snowcap.Tri(Last+J,Last+(J+1)%Cols,Top);
            Snowcap.Tube(0,Rows,Cols);
            Snowcap.Smooth(0,Rows,Cols,Top);
            Snowcap.Knots[Top].Lit=(Axis-Slope).GetSafeNormal();
            Lay(Snowcap,-.1,Axis);
            return;
        }
        const int Sides=Reached?2*N:N,Rings=Reached?4:2;
        FSheet Cap;
        for(int I=0;I<Rings;++I)
        for(int J=0;J<Sides;++J)
        {
            if(!Reached)
            {
                Cap.Knot(Head[J]+Arm[J]*(I?-.2:.06)+Axis*(I?Fresh:-3.),Snow.At(I?.74+Shade:.36));
                continue;
            }
            constexpr double Reach[]={.96,1.14,1.03,.64},Rise[]={-.4,.12,.68,1.},Pale[]={.36,.54,.78,.9};
            const int K=J/2,Q=(K+1)%N;
            const double A=Tau*J/Sides,Wave=1.+.05*sin(2.*A+Phase)+.035*sin(3.*A+2.*Phase);
            const V Brow=Head[K]+(Head[Q]-Head[K])*(J%2?.76:.24)-Crown;
            const V P=Crown+Brow*(Reach[I]*(I?Wave:1.))+Axis*(Fresh*Rise[I]);
            Cap.Knot(P,Snow.At(Pale[I]+.05*Cloud(P,90.,Seed)));
        }
        Cap.Tube(0,Rings,Sides);
        const int Top=Cap.Knot(Crown+Axis*(1.16*Fresh),Snow.At(.95)),Last=(Rings-1)*Sides;
        for(int J=0;J<Sides;++J)Cap.Tri(Last+J,Last+(J+1)%Sides,Top);
        Lay(Cap,0.);
    }
    // A rank of columns against one side of a collider. Side 0 faces +X in the
    // frame of the body, then come +Y, -X and -Y. Each head is given from the
    // top of the body, in order, so that every skyline is drawn by hand. One
    // more column always turns the corner into the next side.
    void Rank(const FBody& B,int Side,std::initializer_list<double> Heads,const FRank& Style,uint32 Seed)
    {
        if(!Ornate)return;
        constexpr double OX[]={1.,0.,-1.,0.},OY[]={0.,1.,0.,-1.};
        const V Out(OX[Side],OY[Side],0.),Along(-OY[Side],OX[Side],0.),Back=B.Turn.RotateVector(-Out);
        const double Reach=Along.GetAbs()|B.Half,Front=Out.GetAbs()|B.Half,Step=2.*Reach/double(Heads.size());
        auto Stand=[&](double S,double Proud,double Girth,double Head,int Key)
        {
            const V Plan=Along*S+Out*(Front+Proud-.9*Girth);
            Pipe(B.At+B.Turn.RotateVector(Plan-Lift(B.Half.Z+Style.Sink)),B.At+B.Turn.RotateVector(Plan+Lift(B.Half.Z+Head)),
                B.Turn,Girth,Style,Seed*101u+uint32(Key),Back,Head+50.);
        };
        int K=0;
        double Last=0.;
        for(const double Tall:Heads)
        {
            Stand(-Reach+Step*(K+.5+Dice(Seed,40+K,-.1,.1)),Dice(Seed,80+K,2.,24.),.577*Step*Dice(Seed,K,1.02,1.18),Tall,K);
            Last=Tall;
            ++K;
        }
        Stand(Reach-.42*Step,.1*Step,.62*Step,Last-.3*Step,K);
    }
    // The rock behind the ranks. It keeps just inside its collider.
    void Mass(const FBody& B,uint32 Seed)
    {
        if(!Ornate)return;
        FHull Hull(B);
        for(int K=0;K<4;++K)Hull.Face(90.*K,0.,-18.).Face(90.*K+Dice(Seed,K,36.,54.),0.,-46.);
        Hew(Hull.Ends(-4.,0.),Basalt,Plain,Seed);
    }
    // A single great column with a collider of its own.
    FBody Column(V Foot,double R,double Tall,FQuat Turn,const FRank& Style,uint32 Seed)
    {
        const V Up=Turn.GetAxisZ();
        Pipe(Foot-Up*Style.Sink,Foot+Up*Tall,Turn,R,Style,Seed);
        return Solid(Foot+Up*(.5*(Tall-Style.Sink)),V(.78*R,.78*R,.5*(Tall+Style.Sink)),Turn);
    }
    // A loose stone, with no two of its sides square to each other. A long side
    // may turn only a little, or it would stray from the collider at its ends.
    // Level leaves the top flat, for what is meant to be stood on. Ankle high
    // scree is drawn alone. All that stops a player is a Solid as well.
    void Stone(const FBody& B,const FRamp& Ink,const FCut& Cut,uint32 Seed,bool Level=false)
    {
        if(!Ornate)return;
        FHull Hull(B);
        const double Plan=FMath::Min(B.Half.X,B.Half.Y),Least=B.Half.GetMin();
        for(int K=0;K<4;++K)
        {
            const double Other=K%2?B.Half.X:B.Half.Y,Most=FMath::Min(9.,asin(FMath::Min(1.,14./Other))/Deg);
            const double Skew=Dice(Seed,K,-Most,Most);
            Hull.Face(90.*K+Skew,Dice(Seed,10+K,-4.,Level?3.:12.),3.-.5*Other*FMath::Abs(sin(Skew*Deg)));
            Hull.Face(90.*K+Dice(Seed,20+K,30.,60.),Dice(Seed,30+K,-4.,Level?8.:28.),-Plan*Dice(Seed,40+K,.08,Level?.2:.34));
        }
        if(Level)Hull.Ends(0.,0.);
        else
        {
            Hull.Cut(V(Dice(Seed,50,.1,.5),Dice(Seed,51,-.4,.4),1.),-.1*Least);
            Hull.Cut(V(Dice(Seed,52,-.6,-.2),Dice(Seed,53,-.5,.5),1.),-.16*Least).Cut(V(0.,0.,-1.),0.);
        }
        Hew(Hull,Ink,Cut,Seed);
        // On broken ice the snow settles on the flatter half of the roof.
        if(!Level && Cut.Beads>0)Settle(Hull,Hull.Saws[8].Out.Z>Hull.Saws[9].Out.Z?8:9,Seed);
    }
    // A pillow of snow on one side of a block, well inside of its edges.
    void Settle(const FHull& Hull,int Side,uint32 Seed)
    {
        const FLoop Loop=Hull.Side(Side);
        const V Out=Hull.Saws[Side].Out;
        if(Loop.Num()<3 || Out.Z<.72)return;
        V Mid=V::ZeroVector;
        for(const FNook& Nook:Loop)Mid+=Nook.P/double(Loop.Num());
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Out);
        // How far it is from the middle to the nearer edge, along either axis.
        auto Reach=[&](V Way)
        {
            double Near=1.e6;
            for(const FNook& Nook:Loop)
            {
                const FSaw& Saw=Hull.Saws[Nook.Edge];
                const double Lean=FMath::Abs(Saw.Out|Way);
                if(Lean>.05)Near=FMath::Min(Near,(Saw.At-(Saw.Out|Mid))/Lean);
            }
            return .74*Near;
        };
        const double X=Reach(Lie.GetAxisX()),Y=Reach(Lie.GetAxisY()),Least=FMath::Min(X,Y);
        if(Least>30.)Pillow(Mid,V(FMath::Min(X,2.2*Least),FMath::Min(Y,2.2*Least),FMath::Min(24.,.3*Least)),Lie,Seed*17u+3u);
    }

    // ---- The pool.

    // Ice that falling ice has shattered. Long cracks run out from the blow,
    // and the short ones across them never meet from pane to pane. Each pane
    // is tipped its own way in the light. Some of them hold the evening sky.
    void Pond(V Heart,double SizeX,double SizeY,uint32 Seed,const FRamp& Ink,const FRamp& Sky)
    {
        if(!Ornate)return;
        constexpr int Spokes=13,Cracks=5;
        constexpr double Reach[]={.13,.34,.56,.79,1.};
        auto Shore=[&](double Yaw){return 1.+.08*sin(3.*Yaw*Deg+Seed)+.05*sin(5.*Yaw*Deg+2.*Seed);};
        auto Spot=[&](double Yaw,double Share,double Z)
        {
            return Heart+V(SizeX*Share*Shore(Yaw)*cos(Yaw*Deg),SizeY*Share*Shore(Yaw)*sin(Yaw*Deg),Z);
        };
        double Crack[Spokes+1];
        for(int J=0;J<Spokes;++J)Crack[J]=360.*(J+Dice(Seed,J,-.3,.3))/Spokes;
        Crack[Spokes]=Crack[0]+360.;
        // The water below, seen only through the cracks.
        const int Hub=Put(Skin,Heart+Lift(1.4),V::UpVector,Ink.At(.02));
        for(int J=0;J<=2*Spokes;++J)Put(Skin,Spot(360.*J/(2.*Spokes),.99,1.4),V::UpVector,Ink.At(.06));
        for(int J=0;J<2*Spokes;++J)Face(Skin,Hub,Hub+1+J,Hub+2+J,V::UpVector);
        const FCut Glass{.5,.5,11.,.3,-.1,0.,0.,0.,0.,0.,0,0};
        for(int J=0;J<Spokes;++J)
        {
            const double Between=.5*(Crack[J]+Crack[J+1]);
            double Left=Reach[0],Right=Reach[0];
            for(int K=1;K<Cracks;++K)
            {
                const int Key=100+J*Cracks+K;
                if(K+1<Cracks && Chance(Seed,Key)<.24)continue;
                const bool Outer=K+1==Cracks;
                const double Far=Reach[K]+(Outer?0.:Dice(Seed,Key+100,-.07,.07));
                const double NextLeft=Far+(Outer?0.:Dice(Seed,Key+200,-.05,.05)),NextRight=Far+(Outer?0.:Dice(Seed,Key+300,-.05,.05));
                const double High=2.4+.9*Chance(Seed,Key+400);
                // Both sides of a crack share its kink, so no two panes overlap.
                V P[]={Spot(Crack[J],Left,High),Spot(Crack[J],NextLeft,High),Spot(Between,.5*(NextLeft+NextRight)+.03,High),
                    Spot(Crack[J+1],NextRight,High),Spot(Crack[J+1],Right,High),Spot(Between,.5*(Left+Right)+.03,High)};
                V Mid=V::ZeroVector;
                for(const V& Q:P)Mid+=Q/6.;
                for(V& Q:P)Q=Mid+(Q-Mid)*.974;
                const bool Mirror=Chance(Seed,Key+500)<.36;
                const double Bias=Dice(Seed,Key+600,-.16,.16);
                const V Tilt(Dice(Seed,Key+700,-.07,.07),Dice(Seed,Key+800,-.07,.07),1.);
                const int First=Skin.I.Num();
                Tile(P,Mirror?Sky:Ink,Glass,Tilt,[&](V At)
                {
                    // Brightest under the falls, and dark toward the far shore.
                    const double Off=V::Dist2D(At,Heart)/SizeX;
                    return Mirror?.2+.5*Off+Bias:.66-.44*Off+Bias;
                });
                // What the bottom breathed out froze in on its way up. It shows wherever
                // the ice is clear.
                if(!Mirror && Chance(Seed,Key+900)<.7)
                    Rise(First,Skin.I.Num(),Mid+(P[1]-Mid)*Dice(Seed,Key+1000,.05,.45),Tilt.GetSafeNormal2D(),V::UpVector,
                        Dice(Seed,Key+1100,5.,9.),4,Ink,Seed*71u+uint32(Key));
                Left=NextLeft;
                Right=NextRight;
            }
        }
    }
    // A carp that the cold caught just under the surface, in the middle of a
    // stroke. It lies in a hollow of clear dark ice that starts from the colour of
    // the pane around it. It stands only a few centimetres proud, but it is lit as
    // full and as round as it was in life. 560 triangles.
    void Koi(V At,double Yaw,double Long)
    {
        if(!Ornate)return;
        const V X=Ray(Yaw),Y=V::UpVector^X;
        const double Hand=sin(3.*Yaw*Deg)<0.?-1.:1.,High=.026*Long;
        // T runs from the nose to the hem of the tail and W out to the left, both in
        // lengths of the fish. The back bends one way and the tail sweeps the other.
        auto Bend=[&](double T){return Hand*(.09*T*T*T-.03*sin(UE_DOUBLE_PI*T));};
        auto Left=[&](double T){return (Y+X*((Bend(T+.01)-Bend(T-.01))*50.)).GetSafeNormal();};
        auto Spot=[&](double T,double W,double Z){return At+X*((.5-T)*Long)+Y*(Bend(T)*Long)+Left(T)*(W*Long)+Lift(Z);};

        // Whatever it lies on was drawn just before it.
        const FVector2D Mid(At),Room(.75*Long,.75*Long);
        const FBox2D Near(Mid-Room,Mid+Room);
        TArray<int> Floor;
        for(int K=FMath::Max(0,Skin.I.Num()-15000);K<Skin.I.Num();K+=3)
        {
            FBox2D Part(ForceInit);
            for(int J=0;J<3;++J)Part+=FVector2D(Skin.P[Skin.I[K+J]]);
            if(Part.Intersect(Near))Floor.Add(K);
        }
        auto Beneath=[&](V P)
        {
            FSpot Best,Found;
            Best.P.Z=-1.e6;
            Best.Dye=Ice.At(.4).Color;
            for(const int K:Floor)
                if(Under(K,K+3,P,V::UpVector,Found) && Found.P.Z<At.Z && Found.P.Z>Best.P.Z)Best=Found;
            return Best;
        };

        // Nose to tail: where, half its breadth, how full it is and its tone. The
        // seventh is the groove behind the gill.
        struct FHoop {double T,Wide,Full,Tone;};
        static constexpr FHoop Hoops[]={{0.,0.,.3,.72},{.02,.032,.5,.68},{.055,.056,.7,.6},{.1,.078,.84,.52},{.155,.096,.93,.47},{.212,.109,.97,.46},
            {.228,.106,.86,.28},{.246,.112,.98,.42},{.31,.121,1.,.36},{.39,.125,1.,.31},{.47,.119,.97,.29},{.55,.103,.9,.3},{.63,.08,.8,.32},
            {.7,.056,.7,.34},{.76,.037,.6,.36},{.8,.028,.52,.36},{.84,.022,.4,.36}};
        static constexpr double Rib[]={-1.,-.9,-.6,-.3,0.,.3,.6,.9,1.};
        constexpr int Rings=UE_ARRAY_COUNT(Hoops),Ribs=UE_ARRAY_COUNT(Rib);
        const int First=Skin.P.Num();
        for(int R=0;R<Rings;++R)
        for(int J=0;J<Ribs;++J)
        {
            const FHoop& Hoop=Hoops[R];
            const double T=Hoop.T,S=Rib[J],Side=FMath::Abs(S);
            const bool Hem=J==0 || J+1==Ribs;
            const V P=Spot(T,S*Hoop.Wide,Hem?-2.2:High*Hoop.Full*sqrt(1.-S*S)-.5);
            const double Snub=1.3*FMath::Max(0.,1.-T/.12)-FMath::Max(0.,T-.6);
            // The groove dies away over the back. Behind it the scales begin.
            double Tone=(R==6?Mix(.42,.24,Side):Hoop.Tone)+.15*S*S;
            if(R>6 && R<15 && Side<.8)Tone+=(R+J)%2?.03:-.03;
            // One white saddle, and a smaller patch before the tail.
            auto Bleach=[&](double Along,double Aside,double Reach)
            {
                Tone=Mix(Tone,.95,1.-Ease(.75,1.2,FVector2D((T-Along)/Reach,(S-Aside*Hand)/.85).Size()));
            };
            Bleach(.36,.15,.13);
            Bleach(.63,-.25,.06);
            Paint Ink=Coral.At(Tone,.1);
            // Its outline melts into the ice.
            if(Hem)Ink.Color=Blend(Beneath(P).Dye,Ink.Color,.3);
            Put(Skin,P,(V::UpVector+Left(T)*(1.25*S)+X*Snub).GetSafeNormal(),Ink);
        }
        for(int R=0;R+1<Rings;++R)
        for(int J=0;J+1<Ribs;++J)
        {
            // At the nose they stand upright, so only their light tells which side is out.
            const int K=First+R*Ribs+J;
            Quad(Skin,K,K+1,K+1+Ribs,K+Ribs,Skin.N[K]+Skin.N[K+1]+Skin.N[K+Ribs]);
        }

        // The hollow, one side at a time. Its rim runs on round ahead of the nose and
        // closes under the root of the tail.
        static constexpr double Ahead[]={90.,60.,40.,24.,12.};
        const C Deep=Ice.At(.02).Color;
        for(const double S:{-1.,1.})
        {
            const int Base=Skin.P.Num();
            for(int R=0;R+1<Rings;++R)
            {
                const FHoop& Hoop=Hoops[R];
                const double A=R<5?Ahead[R]*Deg:0.,Far=.055*Long*FMath::Min(1.,.5*(Rings-2-R));
                const V Edge=Spot(Hoop.T,.97*S*Hoop.Wide,-.3),Rim=Edge+(Left(Hoop.T)*(S*cos(A))+X*sin(A))*Far;
                const FSpot Clear=Beneath(Rim),Dark=Beneath(Edge);
                Put(Skin,Rim,Clear.Normal,Paint(Clear.Dye,float(Clear.Rough)));
                Put(Skin,Edge,Dark.Normal,Paint(Blend(Dark.Dye,Deep,.5),float(Dark.Rough)));
            }
            for(int K=Base;K+3<Skin.P.Num();K+=2)Quad(Skin,K,K+1,K+3,K+2,V::UpVector);
        }

        // A fin of pleated rays. Place takes a share of the way across and out. It
        // thins toward its hem, and there the ice shows through.
        auto Web=[&](int Rays,int Rows,TFunctionRef<FVector2D(double,double)> Place)
        {
            const int Base=Skin.P.Num();
            for(int R=0;R<=Rows;++R)
            for(int K=0;K<=Rays;++K)
            {
                const double Out=double(R)/Rows,Fold=K%2?1.:-1.;
                auto Lies=[&](int Which){const FVector2D Q=Place(double(Which)/Rays,Out);return Spot(Q.X,Q.Y,0.);};
                const V P=Lies(K)+Lift(.12+.5*sin(.8*UE_DOUBLE_PI*Out)+.18*Fold*Out);
                const V Aside=(Lies(FMath::Min(K+1,Rays))-Lies(FMath::Max(K-1,0))).GetSafeNormal();
                Paint Ink=Coral.At(Mix(.36,.86,Out)+.05*Fold,.1);
                if(Out>.5)Ink.Color=Blend(Ink.Color,Beneath(P).Dye,.34*Out);
                Put(Skin,P,(V::UpVector+Aside*(.35*Fold)).GetSafeNormal(),Ink);
            }
            for(int R=0;R<Rows;++R)
            for(int K=0;K<Rays;++K)
            {
                const int A=Base+R*(Rays+1)+K;
                Quad(Skin,A,A+1,A+2+Rays,A+1+Rays,V::UpVector);
            }
        };
        // The tail opens in two lobes from one root.
        Web(10,5,[](double K,double Out)
        {
            const double A=2.*K-1.,Arm=FMath::Abs(A);
            return FVector2D(Mix(.79,.925+.135*pow(Arm,1.4),Out),(A<0.?-1.:1.)*Mix(.018*Arm,.17*pow(Arm,.85),pow(Out,1.3)));
        });
        // The fin along its back, half folded.
        const int Keel=Skin.P.Num();
        for(int R=8;R<14;++R)
        {
            const double T=Hoops[R].T,Top=High*Hoops[R].Full-.5,Crest=.0125*Long*sin(UE_DOUBLE_PI*Mix(.12,1.,(R-8)/5.));
            Put(Skin,Spot(T,-.013,Top-.3),(V::UpVector-Left(T)).GetSafeNormal(),Coral.At(.34,.1));
            Put(Skin,Spot(T,.007*Hand,Top+Crest),V::UpVector,Coral.At(R%2?.78:.86,.1));
            Put(Skin,Spot(T,.013,Top-.3),(V::UpVector+Left(T)).GetSafeNormal(),Coral.At(.34,.1));
        }
        for(int K=Keel;K+5<Skin.P.Num();K+=3)for(int J=0;J<2;++J)Quad(Skin,K+J,K+J+1,K+J+4,K+J+3,V::UpVector);
        for(const double S:{-1.,1.})
        {
            // One broad pair behind the gills and one small pair farther back: where it
            // springs, how far out, its reach, and the angle it opens from.
            auto Paddle=[&](int Rays,int Rows,double Root,double Hip,double Reach,double Open)
            {
                Web(Rays,Rows,[&](double K,double Out)
                {
                    const double A=Mix(Open,90.,K)*Deg,Far=Reach*(.86+.14*sin(UE_DOUBLE_PI*K))*(1.-.25*K)*Out;
                    return FVector2D(Root+.05*K+Far*sin(A)-.02*sin(UE_DOUBLE_PI*Out)*(1.-K),S*(Hip+Far*cos(A)));
                });
            };
            Paddle(6,3,.27,.085,.235,30.);
            Paddle(4,2,.55,.06,.11,42.);
            // A dark eye in a pale ring.
            const V Look=(V::UpVector+Left(.082)*(.9*S)+X*.25).GetSafeNormal(),Eye=Spot(.082,.052*S,.52*High-.5);
            V A,B;
            Basis(Look,A,B);
            const int Hub=Put(Skin,Eye+Look*(.007*Long),Look,Paint(Basalt.At(0.).Color,.3f));
            for(int J=0;J<6;++J)
            {
                const V Arm=A*cos(Tau*J/6.)+B*sin(Tau*J/6.);
                Put(Skin,Eye+Arm*(.0125*Long)+Look*.1,(Look+Arm*.8).GetSafeNormal(),Coral.At(.86,.1));
            }
            for(int J=0;J<6;++J)Face(Skin,Hub,Hub+1+J,Hub+1+(J+1)%6,Look);
            // A barbel trails from the corner of the mouth.
            const V Feeler[]={Spot(.012,.02*S,.1),Spot(-.012,.046*S,.3),Spot(.004,.076*S,.3),Spot(.042,.094*S,.1)};
            const int Base=Skin.P.Num();
            for(int J=0;J<4;++J)
            {
                const V Run=(Feeler[FMath::Min(J+1,3)]-Feeler[FMath::Max(J-1,0)]).GetSafeNormal(),Half=(V::UpVector^Run)*(.0045*Long*(1.-J/3.));
                Put(Skin,Feeler[J]-Half,V::UpVector,Coral.At(.8,.1));
                Put(Skin,Feeler[J]+Half,V::UpVector,Coral.At(.8,.1));
            }
            for(int K=Base;K<Base+6;K+=2)Quad(Skin,K,K+1,K+3,K+2,V::UpVector);
        }
    }
    // A lantern that somebody left, and the one thing here that can break.
    void Lamp(V Foot,uint32 Hue)
    {
        const int Post=Kit.Panel(ENightPart::Prop);
        Kit.Block(Post,Foot+Lift(33.),V(16.,16.,35.));
        if(!Ornate)return;
        const Paint Iron(0x2c2f52,.5f,.3f);
        Kit.Box(Post,Foot+Lift(2.),V(17.,17.,5.),Iron);
        for(int K=0;K<3;++K)Kit.Rod(Post,Foot+Ray(120.*K+20.)*17.+Lift(5.),Foot+Lift(72.),1.5,Iron,5);
        Kit.WorldWick(Post,Kit.At(Foot+Lift(38.)),15.,Hue,8);
    }

    // ---- Salt.

    // Cut a real fillet off each exposed arris. Use the same plane for
    // both neighbours and let a third one trim it at a meeting of cuts.
    // A surface that carries feet only loses the very tip of its edge.
    static void Bevels(FHull& Block,uint32 Seed)
    {
        const FHull Original=Block;
        const double Gauge=FMath::Clamp(.071*Block.Core.Half.GetMin(),6.,15.);
        for(int K=0;K<Original.Saws.Num();++K)
        {
            const FSaw& One=Original.Saws[K];
            const FLoop Loop=Original.Side(K,1.e-8);
            for(int J=0;J<Loop.Num();++J)
            {
                const int Other=Loop[J].Edge;
                if(Other<=K)continue;
                const FSaw& Two=Original.Saws[Other];
                const V A=Loop[J].P,B=Loop[(J+1)%Loop.Num()].P;
                const double Long=V::Distance(A,B),Cos=One.Out|Two.Out;
                if(Long<11. || Cos>.987 || Cos<-.86 || FMath::Max(A.Z,B.Z)<2.)continue;
                const bool Tread=FMath::Max(One.Out.Z,Two.Out.Z)>.62;
                const double Breadth=FMath::Min(.15*Long,FMath::Min(Tread?5.:18.,Gauge*Dice(Seed,31*K+Other,.58,1.42)));
                const V Bisect=(One.Out+Two.Out).GetSafeNormal();
                const double In=Breadth*FMath::Sqrt(.5*(1.-Cos));
                Block.Saws.Add({Bisect,(Bisect|A)-In});
            }
        }
    }

    // A narrow cut catches sky from one side and the colour of the stone
    // from the other. Flat normals hold the break between polished planes.
    void Arris(const FLoop& Loop,V Out,const FRamp& Ink,double Level,uint32 Seed)
    {
        V Mid=V::ZeroVector,Edge=V::ZeroVector;
        const int N=Loop.Num();
        for(int J=0;J<N;++J)
        {
            Mid+=Loop[J].P/double(N);
            const V Side=Loop[(J+1)%N].P-Loop[J].P;
            if(Side.SizeSquared()>Edge.SizeSquared())Edge=Side;
        }
        const V Across=(Out^Edge).GetSafeNormal();
        const double Bias=Dice(Seed,7,-.11,.12)+.09*Out.Z;
        // A few of the edges at the broken pier are taller than the bridge.
        // Keep the silhouette, but let the light roll across the bevel and
        // pick up variations from the foot to the tip. Include every corner
        // of the cut so the narrow face still meets both neighbouring panes.
        if(Edge.SizeSquared()>FMath::Square(560.))
        {
            const V Along=Edge.GetSafeNormal();
            FStops Rows;
            for(const auto& P:Loop)Rows.Add((P.P-Mid)|Along);
            Rows.Sort();
            const double Low=Rows[0],High=Rows.Last();
            const int Count=FMath::CeilToInt32((High-Low)/167.);
            for(int J=1;J<Count;++J)Rows.Add(Mix(Low,High,(J+Dice(Seed,J+30,-.2,.2))/Count));
            Rows.Sort();
            int Prev=INDEX_NONE;
            double Last=-1.e9;
            for(double H:Rows)
            {
                if(H-Last<1.e-6)continue;
                double Left=1.e9,Right=-1.e9;
                for(int J=0;J<N;++J)
                {
                    const V A=Loop[J].P-Mid,B=Loop[(J+1)%N].P-Mid;
                    const double Begin=A|Along,End=B|Along;
                    if(H<FMath::Min(Begin,End)-1.e-7 || H>FMath::Max(Begin,End)+1.e-7)continue;
                    const double U=FMath::Abs(End-Begin)<1.e-8?(A|Across):
                        Mix(A|Across,B|Across,FMath::Clamp((H-Begin)/(End-Begin),0.,1.));
                    Left=FMath::Min(Left,U);
                    Right=FMath::Max(Right,U);
                }
                if(Left>Right)continue;
                const int Start=Skin.P.Num();
                const double Height=(H-Low)/(High-Low);
                const V Center=Mid+Along*H;
                const double Light=Level+Bias+.12*(Height-.5)+.12*Cloud(Center,250.,Seed);
                constexpr double Widths[]={0.,.28,.61,.82,1.};
                constexpr double Values[]={.07,.22,.36,.52,.39};
                for(int K=0;K<UE_ARRAY_COUNT(Widths);++K)
                {
                    const double U=Widths[K];
                    const V P=Center+Across*Mix(Left,Right,U);
                    const V Norm=(Out+Across*((U-.5)*.34)).GetSafeNormal();
                    Put(Skin,P,Norm,Ink.Lit(Light+Values[K],.105,.59));
                    if(Prev>=0 && K)Quad(Skin,Prev+K-1,Prev+K,Start+K,Start+K-1,Out);
                }
                Prev=Start;
                Last=H;
            }
            return;
        }
        const int Hub=Put(Skin,Mid,Out,Ink.At(Level+.34+Bias,.11,.56));
        for(int J=0;J<N;++J)
        {
            const V P=Loop[J].P;
            const double Far=((P-Mid)|Across)>0.?1.:-1.;
            const double T=Level+.25+Bias+.16*Far+.07*Cloud(P,320.,Seed);
            Put(Skin,P,(Out+Across*(Far*.17)).GetSafeNormal(),Ink.Lit(T,.105,.59));
        }
        for(int J=0;J<N;++J)Face(Skin,Hub,Hub+1+J,Hub+1+(J+1)%N,Out);
    }

    // A smaller crystal trapped inside one pane. Cut a skewed octagon
    // out of the actual skin, carry a hair of white light round its lip
    // and step down into the coloured centre. The four outer edges stay
    // exactly where their neighbours left them.
    static void Inclusion(FSheet& Sheet,int At,int Cols,V Out,const FRamp& Ink,uint32 Seed)
    {
        const int A=At,B=A+1,D=B+Cols,E=A+Cols;
        const FKnot Corners[]={Sheet.Knots[A],Sheet.Knots[B],Sheet.Knots[D],Sheet.Knots[E]};
        auto Point=[&](double U,double W)
        {
            const V Left=FMath::Lerp(Corners[0].P,Corners[3].P,W),Right=FMath::Lerp(Corners[1].P,Corners[2].P,W);
            return FMath::Lerp(Left,Right,U);
        };
        const double Long=V::Distance(Point(.5,.1),Point(.5,.9)),Wide=V::Distance(Point(.1,.5),Point(.9,.5));
        const double Deep=Out.Z>.6?.12:FMath::Min(5.,.19*FMath::Min(Long,Wide));
        const double Bias=Dice(Seed,10,-.1,.1),Scale=Dice(Seed,11,.75,1.);
        const int First=Sheet.Knots.Num();
        static constexpr double Shape[][2]={{.16,.3},{.34,.14},{.68,.07},{.8,.16},{.86,.67},{.7,.84},{.29,.92},{.15,.82}};
        for(int K=0;K<3;++K)for(int J=0;J<8;++J)
        {
            const double In=Scale*(K==0?1.:K==1?.88:.69);
            const double W=.5+(Shape[J][1]-.5)*In;
            const double U=.5+(Shape[J][0]-.5)*In+Bias*(2.*W-1.);
            const C Bottom=Blend(Corners[0].Ink.Color,Corners[1].Ink.Color,U);
            const C Top=Blend(Corners[3].Ink.Color,Corners[2].Ink.Color,U);
            const C Body=Blend(Bottom,Top,W);
            const double Pale=J==1 || J==2 || J==3?.78:J==0 || J==4?.42:.18;
            Paint Coat=Ink.Lit(K==1?Pale+.14:Pale*.59,K==1?.13:.17,.55);
            Coat.Color=Blend(Body,Coat.Color,K==0?.09:K==1?.63:.74);
            Sheet.Knot(Point(U,W)+Out*(K==0?0.:K==1?.23*Deep:-.73*Deep),Coat);
        }
        Paint Heart=Ink.Lit(.41,.24,.24);
        Heart.Color=Blend(Heart.Color,Spectrum(Chance(Seed,12),.15,.26).Color,.27);
        const int Gem=Sheet.Knot(Point(.48+Bias,.56)-Out*Deep,Heart);
        const int Rim[]={A,B,D,E};
        for(int J=0;J<8;++J)
        {
            const int K=(J+1)%8,Near=First+J,Far=First+K;
            if(J%2)Sheet.Quad(Rim[J/2],Rim[K/2],Far,Near);
            else Sheet.Tri(Rim[J/2],Far,Near);
            Sheet.Quad(Near,Far,Far+8,Near+8);
            Sheet.Quad(Near+8,Far+8,Far+16,Near+16);
            Sheet.Tri(Near+16,Far+16,Gem);
        }
    }

    // Follow the polished planes with a split in the grain. A dark edge
    // and a lighter one trade places at the kink in each hairline. Stop at
    // the outline instead of laying a line in empty space beyond the face.
    void Seams(int Start,V Home,V X,V Y,V Out,double West,double East,double Low,double High,
               const FRamp& Ink,uint32 Seed)
    {
        const int Last=Skin.I.Num();
        if(Start==Last)return;
        const double Wide=East-West,Tall=High-Low,Hand=Chance(Seed,70)<.5?-1.:1.;
        auto Spot=[&](double U,double W){return Home+X*Mix(West,East,U)+Y*Mix(Low,High,W);};
        if(Tall>400. && Out.Z<.57 && Chance(Seed,71)<.72)
        {
            const double Long=FMath::Min(.42*Tall,490.),U=Hand>0.?.12:.88,W=Dice(Seed,72,.29,.74);
            Lath(Start,Last,Spot(U,W),Y,Out,Long,5.6,3.2,Ink);
            Lath(Start,Last,Spot(U-.038*Hand,W+.08),Y,Out,Long*.51,2.8,1.7,Ink);
        }
        if(Chance(Seed,73)>.71)return;
        const double Size=FMath::Min3(.56*Tall,Wide*1.32,370.),Width=FMath::Clamp(Size*.012,1.25,3.);
        const V Base=Spot(Dice(Seed,74,.37,.61),Dice(Seed,75,.31,.71));
        const V Across=X*(Hand*FMath::Min(.87*Size,.62*Wide)),Up=Y*Size;
        const C Pearl=Ink.At(.98,.18).Color,Shadow=Ink.At(.06,.07).Color;
        static constexpr double Split[][2]={{-.27,-.5},{-.19,-.27},{-.12,-.21},{-.02,.05},{.12,.1},{.19,.39},{.26,.5}};
        static constexpr double Branch[][2]={{-.02,.05},{-.13,.12},{-.16,.28},{-.24,.36}};
        auto Trace=[&](const auto& Marks,int N,double Radius)
        {
            int Prior=INDEX_NONE;
            for(int J=0;J<N;++J)
            {
                // Both traces meet at the same cut, even after the little
                // shifts that give each fracture its own shape.
                const int Key=N==UE_ARRAY_COUNT(Split)?J:(J==0?3:9+J);
                const V P=Base+Across*(Marks[J][0]+Dice(Seed,120+Key,-.036,.036))
                              +Up*(Marks[J][1]+Dice(Seed,150+Key,-.018,.018));
                const double R=Radius*sin(.5*Tau*J/(N-1.));
                FSpot Point[3];
                bool Fits=true;
                for(int Q=0;Q<3;++Q)Fits=Fits && Under(Start,Last,P+X*((Q-1)*R),Out,Point[Q]);
                if(!Fits){Prior=INDEX_NONE;continue;}
                const int Row=Skin.P.Num();
                const double Light=J%3?.57:.29;
                Over(Point[0],Out*.26,Shadow,.17,-X*.1);
                Over(Point[1],Out*(.26+.39*R),Pearl,Light,X*(J%3?.15:-.13));
                Over(Point[2],Out*.26,Pearl,.06,X*.07);
                if(Prior!=INDEX_NONE)for(int Q=0;Q<2;++Q)Quad(Skin,Prior+Q,Prior+Q+1,Row+Q+1,Row+Q,Out);
                Prior=Row;
            }
        };
        Trace(Split,UE_ARRAY_COUNT(Split),Width);
        if(Chance(Seed,76)<.6)Trace(Branch,UE_ARRAY_COUNT(Branch),Width*.61);
    }

    // The interior of a long face is a shallow negative crystal. The
    // reflective planes rejoin the exact sawn outline at zero depth. A
    // narrow split in the colour runs obliquely down the thickest plane.
    void Window(const FLoop& Loop,V Out,V Axis,const FRamp& Ink,const FCut& Cut,
                uint32 Seed,TFunctionRef<double(V)> Tone)
    {
        const int N=Loop.Num();
        const V Middle=Loop[0].P;
        V X,Y=(Axis-Out*(Out|Axis)).GetSafeNormal(.04);
        if(Y.IsZero())Basis(Out,X,Y);
        else X=Y^Out;
        FRing Sides;
        FStops Breaks;
        double Low=1.e9,High=-1.e9,West=1.e9,East=-1.e9;
        for(int J=0;J<N;++J)
        {
            const V P=Loop[J].P-Middle,Side=Loop[(J+1)%N].P-Loop[J].P;
            Sides.Add((Out^Side).GetSafeNormal(1.e-14));
            const double U=X|P,VLevel=Y|P;
            West=FMath::Min(West,U);
            East=FMath::Max(East,U);
            Low=FMath::Min(Low,VLevel);
            High=FMath::Max(High,VLevel);
            Breaks.Add(VLevel);
        }
        const double Wide=East-West,Tall=High-Low,Least=FMath::Min(Wide,Tall);
        if(Least<44.)
        {
            Arris(Loop,Out,Ink,Tone(Middle)-.11,Seed);
            return;
        }
        const bool Walk=Out.Z>.6,Broad=Wide>90. && Tall>175.;
        const int Cuts=Broad && !Walk && Tall>760.?FMath::Clamp(int(Tall/87.)+4,12,50):
            Broad?FMath::Clamp(int(Tall/265.)+4,5,13):3;
        for(int K=1;K<Cuts;++K)
            Breaks.Add(Mix(Low,High,(K+Dice(Seed,40+K,-.24,.24))/Cuts));
        Breaks.Sort();
        const double Lean=Dice(Seed,2,-.14,.14),Drift=Dice(Seed,3,-.09,.09);
        const double Dark=Dice(Seed,4,.16,.3),Fold=FMath::Min(12.,Least*Dice(Seed,6,.025,.053));
        const double Bright=Dice(Seed,8,.055,.17);
        const int Cols=Broad?11:6;
        const int Start=Skin.I.Num();
        FSheet Sheet;
        Sheet.Knots.Reserve(Breaks.Num()*Cols);
        for(int K=0;K<Breaks.Num();++K)
        {
            const double H=Breaks[K],T=(H-Low)/Tall;
            if(K && H-Breaks[K-1]<1.e-6)continue;
            // Intersect the row with every edge. Each original corner is
            // included in the boundary, even on a split chisel tip.
            double Left=1.e9,Right=-1.e9;
            for(int J=0;J<N;++J)
            {
                const V A=Loop[J].P-Middle,B=Loop[(J+1)%N].P-Middle;
                const double From=Y|A,To=Y|B;
                if(H<FMath::Min(From,To)-1.e-7 || H>FMath::Max(From,To)+1.e-7)continue;
                const double U=FMath::Abs(To-From)<1.e-7?(X|A):Mix(X|A,X|B,FMath::Clamp((H-From)/(To-From),0.,1.));
                Left=FMath::Min(Left,U);
                Right=FMath::Max(Right,U);
            }
            if(Left>Right)continue;
            for(int J=0;J<Cols;++J)
            {
                static constexpr double Ribs[]={0.,.054,.145,.32,.48,.513,.546,.73,.86,.957,1.};
                static constexpr double Groove[]={0.,.08,.37,.92,.68,.89,.54,1.,.4,.17,0.};
                const int R=Broad?J:2*J;
                const double U=Ribs[R]+(Drift+Lean*(T-.5))*4.*Ribs[R]*(1.-Ribs[R]);
                const V P=Middle+Y*H+X*Mix(Left,Right,U);
                double Edge=Least;
                for(int M=0;M<N;++M)Edge=FMath::Min(Edge,Sides[M]|(P-Loop[M].P));
                Edge=FMath::Max(0.,Edge);
                const double Heart=Ease(0.,FMath::Min(60.,.28*Least),Edge);
                const double Rim=1.-Ease(0.,FMath::Min(44.,.21*Least),Edge);
                const double Line=(R==4?.64:R==5?1.:0.)*Heart;
                const double Depth=Walk?0.:FMath::Min(.14*Edge,Fold*Groove[R]);
                const double Mist=.057*Cloud(P,285.,Seed);
                const double ToneHere=Tone(P)+.27*Rim-Dark*Heart+.13*(1.-Groove[R])+Line*Bright+Mist;
                Paint Coat=Ink.Lit(ToneHere,Cut.Glow+Heart*(Cut.Core*.74+.07*Line),.26+.32*Rim);
                if(Tall>760. && Broad && !Walk)
                {
                    // Pools of colour left inside the prism by separate growth
                    // periods. Use the position in stone, independent of view.
                    const double Tilt=H-Low+Lean*7.*((P-Middle)|X)+57.*Cloud(P,238.,Seed);
                    const double Vein=FMath::Abs(Tilt-Tall*Dice(Seed,267,.39,.79));
                    const double Haze=FMath::Abs(Tilt-Tall*Dice(Seed,177,.12,.31));
                    const double Tint=(1.-Ease(38.,211.,Vein))*Heart;
                    const double Honey=(1.-Ease(46.,296.,Haze))*Heart;
                    const float Glow=Coat.Color.A;
                    const double Warm=Ease(.07,.45,Groove[R]);
                    Coat.Color=Blend(Coat.Color,Spectrum(.78,.28,.54).Color,Tint*(.12+.17*Warm));
                    Coat.Color=Blend(Coat.Color,Reef::Dye(0xa5f6ff),Honey*(.072+.085*Warm));
                    Coat.Color.A=Glow+float(.023*Tint+.017*Honey);
                }
                if(R==5)Coat.Color=Blend(Coat.Color,Spectrum(.57+.31*T,.17,.32).Color,.19*Heart);
                Sheet.Knot(P-Out*Depth,Coat);
            }
        }
        const int Rows=Sheet.Knots.Num()/Cols;
        int Used=0;
        for(int R=0;R+1<Rows;++R)for(int J=0;J<Cols-1;++J)
        {
            const int K=R*Cols+J;
            const uint32 Key=Seed*109u+uint32(K);
            if(Broad && Used<2 && (J==2 || J==7) && Chance(Key,1)<.23)
            {
                const V A=Sheet.Knots[K].P,B=Sheet.Knots[K+1].P,D=Sheet.Knots[K+Cols+1].P,E=Sheet.Knots[K+Cols].P;
                const double Width=FMath::Min((B-A)|X,(D-E)|X),Rise=(E-A)|Y;
                const double DriftAcross=FMath::Max(FMath::Abs((E-A)|X),FMath::Abs((D-B)|X));
                if(Width>13. && Rise>30. && Rise<12.*Width && DriftAcross<.84*Width && (A+B+D+E).Z>72.)
                {
                    Inclusion(Sheet,K,Cols,Out,Ink,Key);
                    ++Used;
                    continue;
                }
            }
            Sheet.Quad(K,K+1,K+1+Cols,K+Cols);
        }
        Lay(Sheet,.997,Out);
        if(Broad)Seams(Start,Middle,X,Y,Out,West,East,Low,High,Ink,Seed);
        // Small daughter crystals follow seams high on the leaning spires.
        // Root them in the rendered facet. Keep ground, bridge and ledges clear.
        if(Broad && Tall>1170. && Wide>108. && FMath::Abs(Out.Z)<.29 &&
           Y.Z>.88 && Chance(Seed,311)<.63)
        {
            const int Last=Skin.I.Num();
            const double Side=Chance(Seed,312)>.5?1.:-1.;
            const double U=.5+Side*Dice(Seed,313,.06,.23);
            const double H=Dice(Seed,314,.32,.73);
            const V Base=Middle+Y*Mix(Low,High,H)+X*Mix(West,East,U);
            const double Scale=FMath::Min(148.,Wide*.77);
            // The largest blade sits at the heart. A row of smaller
            // satellites fades out above and below it along one fault.
            constexpr double Growth[][3]={{0.,0.,1.},{.19,.24,.54},{-.15,-.02,.63},{-.12,-.31,.39},
                {-.06,.62,.32},{.1,.74,.42},{.19,1.11,.18},{-.18,-.55,.21},{-.29,-1.03,.27}};
            for(int J=0;J<UE_ARRAY_COUNT(Growth);++J)
            {
                const uint32 BudKey=Seed*199u+J;
                const auto& Arm=Growth[J];
                FSpot Bed;
                if(!Under(Start,Last,Base+(X*(Arm[0]*Side)+Y*Arm[1])*Scale,Out,Bed) ||
                   Bed.P.Z<710.)continue;
                const double Length=Scale*Arm[2]*Dice(BudKey,0,.84,1.23);
                const V Way=(Out*Dice(BudKey,1,.21,.5)+Y+X*(1.72*Arm[0]*Side+Dice(BudKey,2,-.14,.14))).GetSafeNormal();
                const FRamp& Hue=(J==1 || J==5)?Blush:J==2?Tide:J%2?Ink:Salt;
                Spike(Bed.P-Out*(.075*Length),Way,Length*Dice(BudKey,3,.114,.185),Length,BudKey,Hue);
            }
        }
    }

    void Cleavage(const FHull& Hull,const FRamp& Ink,const FCut& Cut,uint32 Seed)
    {
        FHull Block=Hull;
        Bevels(Block,Seed);
        const FBody& Body=Hull.Core;
        const int Long=Body.Half.Z>=.3*FMath::Max(Body.Half.X,Body.Half.Y)?2:Body.Half.X>=Body.Half.Y?0:1;
        const V Axis=Long==2?Body.Turn.GetAxisZ():Long==0?Body.Turn.GetAxisX():Body.Turn.GetAxisY();
        const double Span=2.*Body.Half[Long];
        for(int K=0;K<Block.Saws.Num();++K)
        {
            const FLoop Loop=Block.Side(K,1.e-8);
            if(Loop.Num()<3)continue;
            const V Out=Block.Saws[K].Out;
            double Top=-1.e9;
            V Sum=V::ZeroVector,Mid=V::ZeroVector;
            for(int J=0;J<Loop.Num();++J)
            {
                Top=FMath::Max(Top,Loop[J].P.Z);
                Mid+=Loop[J].P/double(Loop.Num());
                if(J>1)Sum+=(Loop[J-1].P-Loop[0].P)^(Loop[J].P-Loop[0].P);
            }
            if((Sum|Out)<.02 || Top<2. || (Out.Z<-.6 && Top<24.))continue;
            const double Bias=Dice(Seed,K,-Cut.Vary,Cut.Vary)+.07*Out.Z;
            const uint32 Key=Seed*131u+uint32(K);
            auto Tone=[&](V P)
            {
                const double T=FMath::Clamp(.5+((P-Body.At)|Axis)/Span,0.,1.);
                return Mix(Cut.Low,Cut.High,T)+.045*Cloud(P,650.,Seed)+.15*(1.-Ease(0.,125.,P.Z))+Bias;
            };
            if(K<Hull.Saws.Num())Window(Loop,Out,Axis,Ink,Cut,Key,Tone);
            else Arris(Loop,Out,Ink,Tone(Mid),Key);
        }
    }

    // One flat facet of a small crystal, lit from inside. It is thin at the edges
    // and so they are pale, and along its middle it is deep. The corners go round
    // from the foot. A point has the last two of them in one place.
    void Facet(V A,V B,V D,V E,V Out,double Foot,double Head,const FRamp& Ink)
    {
        const V Way=((B-A)^(D-A))+((D-A)^(E-A)),Normal=((Way|Out)<0.?-Way:Way).GetSafeNormal(1.e-6,Out);
        const double Thick=FMath::Min(1.,V::Distance(D,E)/FMath::Max(1.,V::Distance(A,B)));
        const int K=Put(Skin,A,Normal,Ink.At(Foot,0.,.4));
        Put(Skin,(A+B)*.5,Normal,Ink.Lit(Foot-.2,.22,.2));
        Put(Skin,B,Normal,Ink.At(Foot,0.,.4));
        Put(Skin,D,Normal,Ink.At(Head,0.,.4));
        Put(Skin,(D+E)*.5,Normal,Ink.Lit(Head-.15*Thick,.12*Thick,.2));
        Put(Skin,E,Normal,Ink.At(Head,0.,.4));
        Quad(Skin,K,K+1,K+4,K+5,Normal);
        Quad(Skin,K+1,K+2,K+3,K+4,Normal);
    }
    // The sheaf grows in twins. Long bright faces are separated by narrow
    // bevels at every corner. The shoulder and the tip each have their own
    // planes, so even the small crystals keep a distinct coloured core.
    void Shard(V Root,V Way,V Point,const V* Low,const V* High,int N,double Long,uint32 Seed,const FRamp& Ink)
    {
        const int Rows=Long>144.?5:Long>63.?4:3,Files=Long>100.?4:3,Cols=N*Files;
        FSheet Sheet;
        Sheet.Knots.Reserve(Rows*Cols+2);
        auto Corner=[&](int Row,int J)
        {
            if(Row==0)return Low[J];
            if(Row==Rows-1)return FMath::Lerp(High[J],Point,.68);
            if(Row==Rows-2)return High[J];
            const double T=Row==1?Dice(Seed,J+60,.32,.61):Dice(Seed,J+70,.84,.94);
            return FMath::Lerp(Low[J],High[J],T);
        };
        for(int Row=0;Row<Rows;++Row)for(int J=0;J<N;++J)
        {
            const V A=Corner(Row,J),B=Corner(Row,(J+1)%N);
            const double Tint=Dice(Seed,25+J,.14,.36);
            const double Edge=Dice(Seed,40+J,.048,.118),Phase=Dice(Seed,50+J,-.095,.095);
            for(int K=0;K<Files;++K)
            {
                const bool Rim=!K || K==Files-1;
                const double U=!K?Edge:K==Files-1?1.-Edge:Files==3?.5+Phase:K==1?.32+Phase:.71+Phase;
                const double Climb=Row==0?-.11:Row==Rows-1?.6:Row==Rows-2?.35:Row==1?.06:.27;
                const double Pale=Tint+Climb+(Rim?(K?.18:.29):K==1?-.08:.029);
                Paint Coat=Ink.Lit(Pale,Rim?.085:Row==Rows-1?.17:.21,Rim?.65:.27);
                if(Row==Rows-2 && J%3==0 && !Rim)
                    Coat.Color=Blend(Coat.Color,Spectrum(.6+Phase,.45,.25).Color,.24);
                Sheet.Knot(FMath::Lerp(A,B,U),Coat);
            }
        }
        Sheet.Tube(0,Rows,Cols);
        const int Cap=Sheet.Knot(Point,Ink.At(1.,.25,.56));
        const int Foot=Sheet.Knot(Root-Way*(.08*Long),Ink.At(.14));
        const int Last=(Rows-1)*Cols;
        for(int J=0;J<Cols;++J)
        {
            const int Next=(J+1)%Cols;
            Sheet.Tri(Last+J,Last+Next,Cap);
            Sheet.Tri(Next,J,Foot);
        }
        Lay(Sheet,.993);
    }

    // One small crystal: a body, an uneven shoulder and a point off its middle.
    void Spike(V Root,V Way,double R,double Long,uint32 Seed,const FRamp& Ink)
    {
        if(!Ornate)return;
        // Those no longer than a forearm are only ever seen as a sparkle.
        const bool Slight=Long<66.;
        const int N=4+int(2.9*Chance(Seed,0));
        const double Phase=Tau*Chance(Seed,1),Neck=Long*Dice(Seed,2,.58,.84);
        V X,Y,Low[6],High[6],Arm[6];
        Basis(Way,X,Y);
        const V Tip=Root+Way*Long+(X*Dice(Seed,3,-.6,.6)+Y*Dice(Seed,4,-.6,.6))*R;
        for(int J=0;J<N;++J)
        {
            const double A=Phase+Tau*(J+Dice(Seed,5+J,-.15,.15))/N;
            Arm[J]=X*cos(A)+Y*sin(A);
            Low[J]=Root+Arm[J]*(.84*R)-Way*(.08*Long);
            High[J]=Root+Arm[J]*R+Way*(Neck*Dice(Seed,15+J,.9,1.06));
        }
        if(SaltBridge)
        {
            Shard(Root,Way,Tip,Low,High,N,Long,Seed,Ink);
            return;
        }
        for(int J=0;J<N;++J)
        {
            const int Q=(J+1)%N;
            const double T=Dice(Seed,25+J,.14,.36);
            if(!Slight)
            {
                Facet(Low[J],Low[Q],High[Q],High[J],Arm[J]+Arm[Q],T+.14,T+.46,Ink);
                Facet(High[J],High[Q],Tip,Tip,Arm[J]+Arm[Q]+Way*.5,T+.54,1.,Ink);
                continue;
            }
            const V Out=Arm[J]+Arm[Q],Body[]={Low[J],Low[Q],High[Q],High[J]},Point[]={High[J],High[Q],Tip};
            const double Rise[]={T,T,T+.34,T+.34},Peak[]={T+.46,T+.46,1.};
            Flat(Body,Rise,Ink,Out);
            Flat(Point,Peak,Ink,Out+Way*.5);
        }
    }
    // Crystals that share a root and fight for room.
    void Cluster(V Root,V Up,double Size,int Count,uint32 Seed,const FRamp& Ink)
    {
        if(!Ornate)return;
        const V Axis=Up.GetSafeNormal();
        V X,Y;
        Basis(Axis,X,Y);
        for(int K=0;K<Count;++K)
        {
            const double A=Tau*(.382*K+Chance(Seed,0)),Lean=K?Dice(Seed,10*K+1,.3,.95):Dice(Seed,1,0.,.16);
            const double Long=Size*(K?Dice(Seed,10*K+2,.34,.8):1.);
            const V Side=X*cos(A)+Y*sin(A);
            Spike(Root+Side*(K?.1*Size:0.),(Axis+Side*Lean).GetSafeNormal(),Long*Dice(Seed,10*K+3,.12,.2),Long,
                Seed*37u+uint32(K),Ink);
        }
        if(!SaltBridge || Size<80.)return;
        // A few younger points branch from the parent rather than forming
        // another regular circle round the foot. Stay within the original fan.
        const int Offshoots=Size>180.?4:2;
        for(int K=0;K<Offshoots;++K)
        {
            const uint32 Key=Seed*197u+uint32(K);
            const double Turn=Chance(Seed,94)*Tau+K*1.47,Length=Size*Dice(Key,50,.16,.39);
            const V Side=X*cos(Turn)+Y*sin(Turn);
            const V Bud=Root+Axis*(Size*Dice(Key,51,.04,.32))+Side*(Size*.04);
            const V Aim=(Axis+Side*Dice(Key,52,.49,1.52)).GetSafeNormal();
            Spike(Bud,Aim,Length*Dice(Key,53,.16,.25),Length,Key,K==1?Salt:Ink);
        }
    }
    // Splits on the great southern sheaf run almost parallel to the parent
    // columns. Their feet are buried, with only the chisel ends growing
    // free. Leave the tops of the short, climbable prisms bare.
    void TwinSpires(const FBody& Body,uint32 Seed,const FRamp& Ink)
    {
        auto Pair=[&](V Heel,V Direction,double Radius,double Long)
        {
            const V At=Body.At+Body.Turn.RotateVector(Heel*Body.Half);
            const V Aim=Body.Turn.RotateVector(Direction.GetSafeNormal());
            const V Side=(Aim^V::UpVector).GetSafeNormal();
            Spike(At,Aim,Radius,Long,Seed*193u,Ink);
            Spike(At+Side*(Radius*.82),(Aim+Side*.127).GetSafeNormal(),Radius*.63,Long*.73,Seed*193u+1u,
                  Seed==703?Blush:Tide);
        };
        switch(Seed)
        {
        case 701: Pair(V(.89,.4,.34),V(.18,-.04,1.),61.,922.);break;
        case 702: Pair(V(.25,-.89,.39),V(.08,-.19,1.),43.,765.);break;
        case 703: Pair(V(.86,-.23,.2),V(.23,.18,1.),39.,634.);break;
        case 704: Pair(V(-.78,.46,.04),V(-.32,.11,1.),46.,801.);break;
        default: break;
        }
    }

    // A great prism that stands or leans. Its four corners are ground off by
    // different amounts and one slant, facing Slope, cuts its head like a
    // chisel. The slant crosses the top of the box at its middle.
    FBody Shaft(V Foot,V Half,FQuat Turn,double Slope,uint32 Seed,const FRamp& Ink,double Sink=90.)
    {
        const FBody B=Solid(Foot+Turn.GetAxisZ()*(Half.Z-Sink),Half,Turn);
        if(!Ornate)return B;
        FHull Hull(B);
        const double Least=FMath::Min(Half.X,Half.Y),Lean=Dice(Seed,12,44.,56.),Level=cos(Lean*Deg);
        const double Reach=FMath::Abs(cos(Slope*Deg))*Half.X+FMath::Abs(sin(Slope*Deg))*Half.Y;
        for(int K=0;K<4;++K)
            Hull.Face(90.*K,0.,Dice(Seed,K,4.,12.)).Face(90.*K+Dice(Seed,4+K,32.,58.),0.,-Least*Dice(Seed,8+K,.05,.25));
        Hull.Face(Slope,Lean,-.86*Level*Reach).Face(Slope+Dice(Seed,13,140.,220.),Lean+13.,-.3*Level*Least);
        Hew(Hull.Ends(.34*Least,0.),Ink,Prism,Seed);
        if(SaltBridge)TwinSpires(B,Seed,Ink);
        return B;
    }
    // Plates knit across the two fractures under the bridge. Group them
    // into a long cyan fan, a smaller opal one and two broken runs on the
    // other span. None comes up through the running surface.
    void Joint(const FBody& BeamBody,uint32 Seed,const FRamp& Ink)
    {
        if(Seed!=733 && Seed!=734)return;
        const double Side=Seed==733?1.:-1.;
        // Heel in half-spans, then the free blade in local centimetres.
        struct FBlade { V Heel,Blade; double Radius; const FRamp* Dye; };
        const FBlade Blue[]={
            {V(.62,.76,-.42),V(241,62,-43),31.,&Ink},
            {V(.7,.81,-.42),V(177,63,-91),25.,&Lilac},
            {V(.74,.69,-.45),V(109,85,-128),20.,&Ink},
            {V(.64,.83,-.31),V(138,63,-9),15.,&Salt},
            {V(.73,.77,-.25),V(79,81,-36),14.,&Ink},
            {V(.17,-.76,-.49),V(-264,-58,-26),25.,&Ink},
            {V(.15,-.83,-.43),V(-140,-45,-86),18.,&Blush},
            {V(-.54,.86,-.26),V(-169,33,-49),21.,&Ink},
            {V(-.58,.86,-.1),V(-96,41,-48),17.,&Lilac}
        };
        const FBlade Purple[]={
            {V(-.51,.8,-.58),V(-239,51,-70),28.,&Ink},
            {V(-.6,.82,-.46),V(-148,86,-74),23.,&Blush},
            {V(-.63,.73,-.57),V(-102,60,-111),19.,&Ink},
            {V(-.64,.83,-.2),V(-105,54,-24),15.,&Ink},
            {V(.22,.87,-.3),V(178,29,-72),21.,&Ink},
            {V(.3,.82,-.43),V(113,51,-84),17.,&Salt},
            {V(.19,-.84,-.3),V(315,-38,-68),25.,&Ink},
            {V(.36,-.73,-.55),V(147,-72,-87),20.,&Tide}
        };
        const FBlade* Plates=Seed==733?Blue:Purple;
        const int Count=Seed==733?UE_ARRAY_COUNT(Blue):UE_ARRAY_COUNT(Purple);
        for(int J=0;J<Count;++J)
        {
            const FBlade& Plate=Plates[J];
            const V Mirror(1.,Side,1.);
            const V At=BeamBody.At+BeamBody.Turn.RotateVector(BeamBody.Half*Plate.Heel*Mirror);
            const V Along=BeamBody.Turn.RotateVector(Plate.Blade*Mirror);
            Spike(At,Along.GetSafeNormal(),Plate.Radius,Along.Size(),Seed*401u+uint32(J),*Plate.Dye);
        }
    }
    // A great prism that has come to lie between two points of its upper side,
    // which is flat enough to run along.
    FBody Beam(V From,V To,double Wide,double Deep,uint32 Seed,const FRamp& Ink)
    {
        const V Run=To-From;
        const FQuat Turn=Pitch(atan2(Run.Y,Run.X)/Deg,atan2(Run.Z,Run.Size2D())/Deg);
        const FBody B=Solid((From+To)*.5-Turn.GetAxisZ()*Deep,V(.5*Run.Size(),Wide,Deep),Turn);
        if(!Ornate)return B;
        FHull Hull(B);
        Hull.Ends(1.,0.).Cut(V(0.,1.,0.),9.).Cut(V(0.,-1.,0.),12.);
        Hull.Cut(V(0.,1.,-1.),-.3*Deep).Cut(V(0.,-1.,-.7),-.36*Deep).Cut(V(0.,1.,1.4),-9.).Cut(V(0.,-1.,1.7),-7.);
        Hull.Cut(V(1.,.5,-.4),-.3*Wide).Cut(V(1.,-.8,-.2),-.36*Wide).Cut(V(-1.,.7,-.3),-.34*Wide).Cut(V(-1.,-.5,-.5),-.3*Wide);
        Hew(Hull.Cut(V(1.,0.,0.),6.).Cut(V(-1.,0.,0.),6.),Ink,Prism,Seed);
        if(SaltBridge)Joint(B,Seed,Ink);
        return B;
    }
    // A shelf that the tide has built and the pool it holds. Top is the middle
    // of its upper side. Two crossed boxes leave out the corners it has lost.
    void Shelf(V Top,double X,double Y,double Yaw,double Deep,uint32 Seed)
    {
        const V Heart=Top-Lift(Deep);
        const FQuat Turn=Tip(Yaw);
        Solid(Heart,V(X,.78*Y,Deep),Turn);
        Solid(Heart,V(.78*X,Y,Deep),Turn);
        if(!Ornate)return;
        FHull Hull(FBody{Heart,V(X,Y,Deep),Turn});
        for(int K=0;K<4;++K)
            Hull.Face(90.*K,Dice(Seed,K,-14.,-3.),2.).Face(90.*K+Dice(Seed,4+K,39.,51.),Dice(Seed,8+K,-12.,0.),-.15*FMath::Min(X,Y));
        Hull.Ends(0.,0.);
        Bevels(Hull,Seed);
        const V Glance=Ray(Dice(Seed,20,-40.,40.));
        const double Phase=Tau*Chance(Seed,21);

        // The thin beds of salt at successive water lines are slightly
        // tilted together. Cut them right through the side, without stacking
        // another painted plane in front of the first one.
        const V Level=V::UpVector+Glance*.014;
        for(int K=0;K<Hull.Saws.Num();++K)
        {
            if(K==8 || K==9)continue;
            const FLoop Wall=Hull.Side(K,1.e-8);
            if(Wall.Num()<3)continue;
            const V Out=Hull.Saws[K].Out;
            if(K>=10)
            {
                Arris(Wall,Out,Salt,Out.Z>.25?.67:.43,Seed*73u+uint32(K));
                continue;
            }
            const double Datum=(Level|Top)-7.;
            const double Stops[]={-2.*Deep-25.,-.76*Deep,-.43*Deep,-.39*Deep,-.21*Deep,-.13*Deep,30.};
            const double Tones[]={.24,.44,.63,.36,.74,.57};
            for(int J=0;J<6;++J)
            {
                FLoop Bed=Wall;
                Trim(Bed,{-Level,-Datum-Stops[J]},-1);
                Trim(Bed,{Level,Datum+Stops[J+1]},-1);
                if(Bed.Num()<3)continue;
                const int First=Skin.P.Num();
                for(const FNook& Nook:Bed)
                {
                    const double Fade=Ease(-10.,Top.Z,Nook.P.Z);
                    const double T=Tones[J]+.12*Fade+.085*Cloud(Nook.P,95.,Seed);
                    Put(Skin,Nook.P,Out,Salt.Lit(T,.045));
                }
                for(int I=2;I<Bed.Num();++I)Face(Skin,First,First+I-1,First+I,Out);
            }
        }

        // Follow the angular shore with two salt terraces and a narrow
        // wet gutter. Their bases grow in from the same edge as the wall.
        const FLoop Rim=Hull.Side(8,1.e-8);
        FRing Shore;
        for(int J=0;J<Rim.Num();++J)
        {
            const V A=Rim[J].P,B=Rim[(J+1)%Rim.Num()].P;
            const int Parts=FMath::Max(1,FMath::RoundToInt32(V::Distance(A,B)/46.));
            for(int Q=0;Q<Parts;++Q)Shore.Add(FMath::Lerp(A,B,double(Q)/Parts));
        }
        const int Cols=Shore.Num();
        if(Cols<3)return;
        constexpr double Rise[]={0.,3.2,4.1,3.7,2.5,2.9,5.4,6.5,5.8,2.1,1.2,1.2,1.2};
        constexpr double Pale[]={.88,.96,.82,.67,.43,.55,.87,1.,.83,.63,.45,.31,.44};
        constexpr double In[]={0.,.013,.037,.053,.066,.079,.089,.102,.119,.142,.162,.22,.45};
        constexpr int Rows=UE_ARRAY_COUNT(Rise);
        FSheet Lip;
        const double Broad=FMath::Max(X,Y);
        for(int R=0;R<Rows;++R)for(const V& Corner:Shore)
        {
            const V Arm=Corner-Top;
            const double A=atan2(Arm.Y,Arm.X);
            const double Wander=1.+.17*sin(2.*A+Phase)+.1*cos(5.*A+2.*Phase)+.08*Cloud(Corner,100.,Seed);
            const double Height=Rise[R]*(R>0 && R<10?.95+.05*sin(A*3.+Phase):1.);
            const V P=Top+Arm*(1.-In[R]*Wander)+Lift(Height);
            Paint Coat=Salt.Lit(Pale[R]+.065*Cloud(P,95.,Seed),R==7?.13:.04);
            if(R>=10)
            {
                Coat=Dusk.At(.49-.46*((P-Top)|Glance)/Broad);
                const double Shine=R==10?.22:R==11?.47:.13;
                Coat.Color=Blend(Coat.Color,Spectrum(A/Tau+.013*Seed,.4,.19).Color,Shine);
            }
            Lip.Knot(P,Coat);
        }
        Lip.Tube(0,Rows,Cols);
        const int Hub=Lip.Knot(Top+Lift(1.2),Dusk.Lit(.55,.08));
        for(int J=0;J<Cols;++J)Lip.Tri(Hub,Hub-Cols+J,Hub-Cols+(J+1)%Cols);
        Lay(Lip,.968,V::UpVector);
    }
    // A hopper crystal. Its edges have outgrown its faces, and each face is
    // left behind in square steps.
    FBody Hopper(V At,double Half,FQuat Turn,uint32 Seed,const FRamp& Ink,bool Firm=true)
    {
        const FBody B{At,V(Half,Half,Half),Turn};
        if(Firm)Solid(B.At,B.Half,B.Turn);
        if(!Ornate)return B;
        const int Steps=Half>70.?4:3;
        const V Axes[]={Turn.GetAxisX(),Turn.GetAxisY(),Turn.GetAxisZ()};
        for(int Side=0;Side<6;++Side)
        {
            const V Out=Axes[Side/2]*(Side%2?-1.:1.),U=Axes[(Side/2+1)%3],W=Axes[(Side/2+2)%3];
            if(Out.Z<-.6)continue;
            auto Spot=[&](double Share,double Sunk,int Corner)
            {
                return At+Out*(Half*(1.-Sunk))+(U*(Corner==1 || Corner==2?1.:-1.)+W*(Corner>1?1.:-1.))*(Half*Share);
            };
            if(SaltBridge)
            {
                // The bevel around a salt stair gleams against the shadow
                // of the step below it. A last silvered plane closes the well.
                FSheet Well;
                auto Bed=[&](double Width,double Depth,double Pale,double Light)
                {
                    for(int J=0;J<4;++J)
                    {
                        const double Shade=J==1?.06:J==3?-.09:0.;
                        Well.Knot(Spot(Width,Depth,J),Ink.Lit(Pale+Shade,Light,.49));
                    }
                };
                Bed(.972,.028,.82,.075);
                Bed(.916,.002,1.,.13);
                double Width=.916,Depth=.002;
                for(int K=0;K<Steps;++K)
                {
                    const double Next=Width-Dice(Seed,Side*10+K,.13,.21);
                    const double Down=Depth+Dice(Seed,Side*10+5+K,.09,.16),Pale=.92-.17*K;
                    Bed(Next+.055,Depth,Pale,.07);
                    Bed(Next+.024,Depth+.012,Pale+.085,.13);
                    Bed(Next+.018,Down-.025,Pale-.24,.055);
                    Bed(Next,Down,Pale-.32,.09);
                    Width=Next;
                    Depth=Down;
                }
                Bed(.83*Width,Depth+.032,.17,.2);
                Bed(.77*Width,Depth+.035,.36,.22);
                Well.Tube(0,Well.Knots.Num()/4,4);
                const int Hub=Well.Knot(Spot(0.,Depth+.062,0),Ink.Lit(.24,.34,.67));
                for(int J=0;J<4;++J)Well.Tri(Hub,Hub-4+J,Hub-4+(J+1)%4);
                Lay(Well,.98,Out);
                continue;
            }
            // The twelve outer edges are rubbed round. Three sides meet in every corner,
            // and all of them light it alike.
            constexpr double Worn=.024;
            for(int J=0;J<4;++J)
            {
                const int Q=(J+1)%4;
                const V Rub[]={Spot(1.-.6*Worn,.6*Worn,J),Spot(1.-.6*Worn,.6*Worn,Q)};
                const int K=Put(Skin,Rub[0],(Rub[0]-At).GetSafeNormal(),Ink.At(1.,.04,.5));
                Put(Skin,Rub[1],(Rub[1]-At).GetSafeNormal(),Ink.At(1.,.04,.5));
                Put(Skin,Spot(1.-2.*Worn,0.,Q),Out,Ink.At(.94));
                Put(Skin,Spot(1.-2.*Worn,0.,J),Out,Ink.At(.94));
                Quad(Skin,K,K+1,K+2,K+3,Out);
            }
            double Share=1.-2.*Worn,Sunk=0.;
            for(int K=0;K<Steps;++K)
            {
                const double Next=Share-Dice(Seed,Side*10+K,.13,.21),Low=Sunk+Dice(Seed,Side*10+5+K,.09,.16),T=.94-.19*K;
                for(int J=0;J<4;++J)
                {
                    const int Q=(J+1)%4;
                    const V Tread[]={Spot(Share,Sunk,J),Spot(Share,Sunk,Q),Spot(Next,Sunk,Q),Spot(Next,Sunk,J)};
                    const V Riser[]={Spot(Next,Sunk,J),Spot(Next,Sunk,Q),Spot(Next,Low,Q),Spot(Next,Low,J)};
                    const double Fresh[]={T,T,T-.14,T-.14},Drop[]={T-.3,T-.3,T-.44,T-.44};
                    const V Arm=(Riser[0]+Riser[1])*.5-At;
                    Flat(Tread,Fresh,Ink,Out);
                    Flat(Riser,Drop,Ink,Out*(Out|Arm)-Arm);
                }
                Share=Next;
                Sunk=Low;
            }
            const V Floor[]={Spot(Share,Sunk,0),Spot(Share,Sunk,1),Spot(Share,Sunk,2),Spot(Share,Sunk,3)};
            const double Deep[]={.12,.2,.3,.2};
            Flat(Floor,Deep,Ink,Out,.3);
        }
        return B;
    }

    // ---- Light. Salt sorts it by colour and lays it down again in threads.

    // A net on a floor or a wall, seen from Out. The threads are broad where
    // they meet and thin between, like light at the bottom of a pool.
    void Caustic(V Heart,V Across,V Along,V Out,double Hue,uint32 Seed,double Glow=.9)
    {
        if(!Ornate)return;
        constexpr int Count[]={5,9,14};
        constexpr double Reach[]={.26,.6,.94};
        V Node[3][14];
        for(int R=0;R<3;++R)
        for(int J=0;J<Count[R];++J)
        {
            const double A=Tau*(J+Dice(Seed,R*20+J,-.28,.28))/Count[R],S=Reach[R]*Dice(Seed,80+R*20+J,.84,1.1);
            Node[R][J]=Heart+Across*(S*cos(A))+Along*(S*sin(A));
        }
        auto Thread=[&](V From,V To,double Tint,int Key)
        {
            constexpr int Parts=4;
            const V Run=To-From,Side=(Out^Run).GetSafeNormal(),Bow=Side*(Run.Size()*Dice(Seed,Key,-.8,.8));
            const int First=Skin.P.Num();
            for(int K=0;K<=Parts;++K)
            {
                const double T=double(K)/Parts,Knot=FMath::Square(2.*T-1.),Wide=1.4+5.4*Knot;
                const V Mid=From+Run*T+Bow*(T*(1.-T));
                const Paint Ink=Spectrum(Tint,.2+.5*Knot,Glow*(.5+.5*Knot));
                Put(Skin,Mid-Side*Wide,Out,Ink);
                Put(Skin,Mid+Side*Wide,Out,Ink);
            }
            for(int K=First;K<First+2*Parts;K+=2)
            {
                Face(Skin,K,K+1,K+3,Out);
                Face(Skin,K,K+3,K+2,Out);
            }
        };
        for(int R=0;R<3;++R)
        for(int J=0;J<Count[R];++J)
        {
            const double Tint=Hue+.05*R+.24*J/Count[R];
            if(!R || Chance(Seed,300+R*20+J)>.14)Thread(Node[R][J],Node[R][(J+1)%Count[R]],Tint,400+R*20+J);
            if(R<2)Thread(Node[R][J],Node[R+1][(J*Count[R+1]/Count[R])%Count[R+1]],Tint+.1,500+R*20+J);
        }
    }
    // The same light let out through a door, as a low fan over the ground.
    void Fan(V Apex,double Yaw,double Spread,double Near,double Far,uint32 Seed)
    {
        if(!Ornate)return;
        constexpr int Bands=6;
        constexpr double Pinch[]={.22,0.,.06,.44};
        for(int K=0;K<Bands;++K)
        {
            const double From=Yaw+Spread*(double(K)/Bands-.5),To=From+.84*Spread/Bands,Long=Far*Dice(Seed,K,.7,1.);
            const int First=Skin.P.Num();
            for(int R=0;R<4;++R)
            {
                const double T=R/3.,Reach=Mix(Near,Long,T);
                const Paint Ink=Spectrum(double(K)/Bands,Mix(.1,.6,T),Mix(.8,.1,T));
                for(int J=0;J<3;++J)
                {
                    // It has no edge. The light gives out to both sides and at the far end,
                    // until only the ground is left.
                    const V P=Apex+Ray(Mix(Mix(From,To,Pinch[R]),Mix(To,From,Pinch[R]),.5*J))*Reach;
                    const double Gone=J==1?Ease(.3,1.,T):Mix(.6,1.,T);
                    Put(Skin,P,V::UpVector,Paint(Blend(Ink.Color,Soil(P),Gone),float(Mix(.5,.96,Gone))));
                }
            }
            for(int R=First;R<First+9;R+=3)for(int J=0;J<2;++J)Quad(Skin,R+J,R+J+1,R+J+4,R+J+3,V::UpVector);
        }
    }
    // The painted ground at one spot, for whatever has to fade into it.
    C Soil(V P) const
    {
        C Dirt=NightReach::Climate(FVector2D(Kit.At(P))).Paint;
        Dirt.A=0.f;
        return Dirt;
    }
    // An open pool on the flat. The brine creeps up its shore and leaves a low crust
    // there, which runs out into the ground. What is left in the middle holds the sky.
    void Mirror(V Mid,double Reach,uint32 Seed)
    {
        if(!Ornate)return;
        constexpr int Cols=18;
        constexpr double Share[]={1.1,1.,.93},Climb[]={-3.2,2.6,.2};
        const double One=Tau*Chance(Seed,10),Two=Tau*Chance(Seed,11),Three=Tau*Chance(Seed,12),Bias=Dice(Seed,1,-.14,.14);
        const V Glance=Ray(Dice(Seed,2,-50.,50.)),Tilt=V(Dice(Seed,3,-.03,.03),Dice(Seed,4,-.03,.03),1.).GetSafeNormal();
        auto Edge=[&](int J,double Part,double Z)
        {
            const double A=Tau*J/Cols,Out=Reach*Part*(.95+.09*sin(2.*A+One)+.06*sin(3.*A+Two)+.03*sin(5.*A+Three));
            return Mid+V(Out*cos(A),Out*sin(A),Z);
        };
        FSheet Shore;
        for(int R=0;R<3;++R)
        for(int J=0;J<Cols;++J)
        {
            const V P=Edge(J,Share[R],Climb[R]);
            const Paint Rime=Salt.Lit((R==1?.95:.72)+.05*Cloud(P,80.,Seed),.05);
            Shore.Knot(P,R?Rime:Paint(Blend(Rime.Color,Soil(P),.8),.96f));
        }
        Shore.Tube(0,3,Cols);
        Lay(Shore,0.,V::UpVector);
        // The water meets the inner slope of the crust a little below its brow. It is
        // palest there, where it is shallow.
        const int Hub=Put(Skin,Mid+Lift(1.2),Tilt,Dusk.At(.42+Bias));
        for(int J=0;J<Cols;++J)
        {
            const V P=Edge(J,.965,1.2);
            Put(Skin,P,Tilt,Dusk.At(.6+Bias-.4*((P-Mid)|Glance)/Reach));
        }
        for(int J=0;J<Cols;++J)Face(Skin,Hub,Hub+1+J,Hub+1+(J+1)%Cols,V::UpVector);
    }
};

// ---- Snowcap Ridge. A headwall of basalt has split from crown to foot, and
// the river that came through the split froze as it fell. Two horns lean in
// over it, the west one higher. Behind the ice is a grotto with a door on
// either side of the great pillar, and a slot runs on out of its back.

const FRank Cliff{.05,.4,false,0.,.5,40.},Capped{.08,.44,false,15.,.35,40.},Close{.1,.46,true,0.,.4,40.};
const FRank Crown{.22,.6,true,17.,.5,60.},Tread{.2,.52,true,0.,.05,60.},Hung{.1,.44,false,0.,.55,0.};
const FCut Grit{.22,.52,0.,0.,-.08,0.,0.,.14,0.,0.,0,0};

static void Horns(FSite& S)
{
    // Each tier stands on the one below and leans a little further in.
    const FBody WestFoot=S.Solid(V(-1480,-1420,520),V(760,760,600));
    const FBody WestWaist=S.Solid(V(-1560,-1180,1640),V(600,800,560),Tip(3,1,3));
    const FBody WestNeck=S.Solid(V(-1640,-1120,2580),V(440,560,480),Tip(-6,2,5));
    const FBody EastFoot=S.Solid(V(-1450,1400,450),V(740,740,530));
    const FBody EastWaist=S.Solid(V(-1540,1120,1420),V(560,760,540),Tip(-4,1,-3));
    const FBody EastNeck=S.Solid(V(-1600,960,2300),V(380,460,440),Tip(7,2,-7));
    // The slot, the vault over the grotto, and the stone wedged in the split.
    const FBody SlotWest=S.Solid(V(-1930,-440,340),V(480,222,420));
    const FBody SlotEast=S.Solid(V(-1900,450,330),V(450,214,410));
    const FBody Vault=S.Solid(V(-1180,0,1080),V(470,700,440));
    const FBody RearVault=S.Solid(V(-1960,10,1010),V(380,560,330));
    const FBody Chock=S.Solid(V(-1370,0,1910),V(380,440,440));
    uint32 Seed=11;
    for(const FBody& B:{WestFoot,WestWaist,WestNeck,EastFoot,EastWaist,EastNeck,SlotWest,SlotEast,Vault,RearVault,Chock})
        S.Mass(B,Seed++);

    S.Rank(WestFoot,0,{-330,-150,-60,40,-20,90,30,-40,60,-10},Close,21);
    S.Rank(WestFoot,2,{20,-60,40,-20,-90,60,-30,-160,-300},Cliff,22);
    S.Rank(WestFoot,3,{-420,-280,-90,-160,30,-60,70,-30,-120},Cliff,23);
    S.Rank(WestWaist,0,{-260,-90,20,-40,110,60,-30,140,40,-60,20},Capped,24);
    S.Rank(WestWaist,1,{30,-20,60,-60,20,-40,50,-10},Cliff,25);
    S.Rank(WestWaist,2,{10,-50,70,20,-60,50,-20,-110,-60,-240},Cliff,26);
    S.Rank(WestWaist,3,{-300,-120,-40,60,-70,40,110,-20},Cliff,27);
    S.Rank(WestNeck,0,{-140,60,-30,120,40,180,90,20},Capped,28);
    S.Rank(WestNeck,1,{60,-20,100,30,-50,20},Cliff,29);
    S.Rank(WestNeck,2,{40,120,-30,70,-60,20,-130},Cliff,30);
    S.Rank(WestNeck,3,{-180,-60,80,-20,60,-100},Capped,31);

    S.Rank(EastFoot,0,{-20,50,-60,20,80,-40,10,-130,-90,-300},Close,32);
    S.Rank(EastFoot,1,{-260,-140,20,-60,50,-30,-100,-180,-320},Cliff,33);
    S.Rank(EastFoot,2,{-280,-120,30,-50,60,-20,40,-70,10},Cliff,34);
    S.Rank(EastWaist,0,{40,-30,90,20,-70,60,-20,-160,-60,-280},Capped,35);
    S.Rank(EastWaist,1,{-240,-60,40,-90,30,-140,-60},Cliff,36);
    S.Rank(EastWaist,2,{-200,-40,50,-60,30,70,-20,40,0},Cliff,37);
    S.Rank(EastWaist,3,{-20,40,-50,30,60,-30,20},Cliff,38);
    S.Rank(EastNeck,0,{90,30,130,-40,-120,-60},Capped,39);
    S.Rank(EastNeck,1,{-160,-40,50,-90,-30},Capped,40);
    S.Rank(EastNeck,2,{-120,20,-50,80,30,60},Cliff,41);
    S.Rank(EastNeck,3,{40,-20,70,100,20},Cliff,42);

    S.Rank(SlotWest,1,{20,0,30,10,40,0,20},Close,43);
    S.Rank(SlotWest,2,{-40,30,-20,-90},Cliff,44);
    S.Rank(SlotEast,2,{-60,20,-30,40},Cliff,45);
    S.Rank(SlotEast,3,{10,30,0,20,40,10,20},Close,46);
    S.Rank(RearVault,2,{-90,40,-20,110,60,-50,30,-120},Capped,47);
    S.Rank(Chock,2,{-60,30,80,-30,50,-90},Cliff,48);
    // What of the four walls can be seen from inside the grotto.
    S.Rank({V(-1085,-1420,300),V(365,760,340),FQuat::Identity},1,{0,30,10,40,20,0},Close,49);
    S.Rank({V(-1080,1400,300),V(370,740,340),FQuat::Identity},3,{10,40,0,30,20,10},Close,50);
    S.Rank(SlotWest,0,{10,30,0,20},Close,51);
    S.Rank(SlotEast,0,{20,0,30,10},Close,52);

    // The crowns. These are what the ridge shows from across the island.
    S.Column(V(-1620,-930,2960),185,680,Tip(10,2,6),Crown,61);
    S.Column(V(-1720,-1250,2960),165,520,Tip(40,-2,3),Crown,62);
    S.Column(V(-1440,-1130,2960),140,330,Tip(20,5,6),Crown,63);
    S.Column(V(-1870,-1010,2960),145,270,Tip(5,-5,7),Crown,64);
    S.Column(V(-1530,-1480,2960),125,210,Tip(33,2,-3),Crown,65);
    S.Column(V(-1570,790,2640),165,370,Tip(15,3,-7),Crown,66);
    S.Column(V(-1740,1040,2640),150,240,Tip(-8,-3,-5),Crown,67);
    S.Column(V(-1430,1120,2640),130,150,Tip(28,4,-2),Crown,68);
    S.Column(V(-1640,1310,2640),120,125,Tip(3,-2,3),Crown,69);

    // Snow on every terrace, thickest against the wall behind it.
    S.Drift(V(-1640,-1110,3052),V(410,520,64),0,71);
    S.Drift(V(-1075,-1200,2192),V(150,640,58),0,72);
    S.Drift(V(-1500,-1850,2188),V(520,150,60),0,73);
    S.Drift(V(-850,-1600,1112),V(140,560,62),0,74);
    S.Drift(V(-1500,-2070,1112),V(620,130,56),0,75);
    S.Drift(V(-1590,960,2734),V(350,430,58),0,76);
    S.Drift(V(-1090,900,1952),V(130,420,54),0,77);
    S.Drift(V(-1540,1660,1950),V(470,230,62),0,78);
    S.Drift(V(-840,1950,972),V(150,210,52),0,79);
    S.Drift(V(-1430,2010,972),V(560,150,60),0,80);
    S.Drift(V(-2080,10,1334),V(270,360,56),0,81);
    S.Drift(V(-1640,-250,2346),V(130,190,44),0,82);
}

static void Falls(FSite& S)
{
    // What a player can touch, or land on.
    S.Solid(V(-760,0,1900),V(260,430,480));
    S.Solid(V(-600,0,1480),V(230,500,150));
    S.Solid(V(-480,10,760),V(170,235,820));
    S.Solid(V(-520,-440,1150),V(130,215,620));
    S.Solid(V(-520,440,1150),V(130,215,620));
    S.Solid(V(-560,-800,670),V(150,165,730));
    S.Solid(V(-560,800,670),V(150,165,730));
    S.Solid(V(-640,-1385,350),V(90,160,420));
    S.Solid(V(-560,1500,860),V(160,350,130));
    S.Solid(V(-440,2005,400),V(72,72,460));

    // The river leaves its bed over the wedged stone, curls over the lip and
    // swells where it strikes a ledge. Everything under the ledge hangs or
    // stands from there.
    const FStage River[]={{V(-1700,10,2366),330,34,8},{V(-1330,5,2392),370,52,14},{V(-990,0,2384),405,84,20},{V(-800,0,2270),430,160,28},
        {V(-765,0,2030),450,215,36},{V(-745,0,1760),480,235,40},{V(-690,0,1520),560,285,46},{V(-650,0,1380),540,250,44}};
    S.Flow(River,{15,6,190.,0.,.2,true},101);
    const FStage Pillar[]={{V(-600,0,1560),230,175,30},{V(-530,4,1290),205,155,28},{V(-496,8,940),186,140,26},{V(-484,10,580),190,144,27},
        {V(-480,10,270),218,168,32},{V(-477,10,84),246,208,36},{V(-475,10,10),316,282,32},{V(-474,10,-34),404,366,20}};
    S.Flow(Pillar,{12,6,0.,.04,.6},102);
    const FStage EastVeil[]={{V(-650,440,1560),270,140,24},{V(-590,440,1330),250,116,24},{V(-545,442,1060),232,96,22},{V(-522,440,790),205,66,18}};
    S.Flow(EastVeil,{9,6,250.,.06,.6},103);
    const FStage WestVeil[]={{V(-650,-440,1560),265,140,24},{V(-585,-436,1340),256,120,24},{V(-540,-432,1120),238,98,22},{V(-515,-430,870),214,70,18}};
    S.Flow(WestVeil,{9,6,295.,.03,.6},104);
    const FStage EastLeg[]={{V(-720,610,1530),170,110,20},{V(-640,720,1290),176,118,22},{V(-585,790,960),158,118,22},{V(-566,800,560),146,126,22},
        {V(-560,802,240),164,146,26},{V(-557,803,80),186,170,28},{V(-555,803,8),248,234,25},{V(-554,803,-34),326,312,16}};
    S.Flow(EastLeg,{8,6,0.,.02,.5},105);
    const FStage WestLeg[]={{V(-720,-590,1540),160,104,20},{V(-645,-700,1330),182,122,24},{V(-596,-786,1010),170,124,22},{V(-566,-802,640),150,120,22},
        {V(-558,-804,300),156,138,25},{V(-553,-804,82),184,168,28},{V(-551,-804,8),244,232,25},{V(-550,-804,-34),322,310,16}};
    S.Flow(WestLeg,{8,6,0.,0.,.5},106);
    // Strands that ran on after the rest had set.
    const FStage Late[]={{V(-600,-205,2255),58,34,10},{V(-535,-222,2010),68,40,12},{V(-505,-236,1740),62,36,11},{V(-420,-242,1500),50,28,9}};
    S.Flow(Late,{5,4,170.,.1},107);
    const FStage Later[]={{V(-590,235,2240),50,30,9},{V(-530,248,1960),58,36,11},{V(-470,262,1660),54,34,10},{V(-385,270,1430),48,30,9},{V(-368,272,1170),38,22,7}};
    S.Flow(Later,{5,4,190.,.12},108);

    // A ribbon comes down the west horn by every terrace.
    const FStage Ribbon[]={{V(-1330,-1345,3070),90,26,8},{V(-1215,-1350,3050),104,40,12},{V(-1165,-1352,2860),108,48,14},{V(-1150,-1354,2400),120,52,15},
        {V(-1085,-1356,2235),134,48,14},{V(-965,-1360,2190),140,50,14},{V(-915,-1362,2000),138,56,16},{V(-900,-1366,1480),148,60,17},
        {V(-845,-1370,1185),164,54,16},{V(-725,-1374,1120),170,56,16},{V(-672,-1378,930),164,64,18},{V(-650,-1382,420),176,80,20},
        {V(-628,-1385,92),204,110,24},{V(-618,-1385,8),258,164,21},{V(-612,-1385,-34),334,236,13}};
    S.Flow(Ribbon,{7,4,0.,.05,0.,true},109);
    // The east fall has come down. What is left of it still hangs from the
    // lip, over the hollow it was torn from.
    const FStage Remnant[]={{V(-1120,1470,1975),150,30,10},{V(-990,1475,1950),190,50,14},{V(-930,1480,1740),215,64,18},{V(-905,1486,1380),240,72,20},
        {V(-850,1492,1050),290,70,20},{V(-690,1498,985),345,84,22},{V(-560,1502,900),360,112,24},{V(-520,1504,790),330,92,22}};
    S.Flow(Remnant,{11,6,330.,0.,.5},110);
    const FStage Prop[]={{V(-600,1890,930),90,70,14},{V(-500,1970,700),78,66,14},{V(-446,2004,360),66,62,13},{V(-439,2006,76),90,84,16},
        {V(-436,2006,8),130,124,14},{V(-434,2006,-34),180,174,9}};
    S.Flow(Prop,{6,4,0.,.05,.4},111);

    // Where the fallen one bends outward it makes a shelf, and snow has come to rest
    // on that. Everything else here is too steep to hold any.
    S.Pillow(V(-658,1424,1036),V(104,178,54),FQuat::FindBetweenNormals(V::UpVector,V(.459,0.,.888).GetSafeNormal()),86);

    // Shallow scallops of frozen spray along the toe. Keep the doors and
    // the face of the central flume clear down to the shattered pool.
    S.Drift(V(-204,-155,0),V(83,124,34),-24,87);
    S.Drift(V(-158,-82,0),V(52,86,17),-8,88);
    S.Drift(V(-222,177,0),V(54,87,23),19,89);
    S.Drift(V(-344,-894,0),V(94,157,29),-18,90);
    S.Drift(V(-337,707,0),V(68,101,27),-23,91);
    S.Drift(V(-440,-1512,0),V(116,140,39),-27,92);
    S.Drift(V(-398,-1300,0),V(73,112,18),24,93);
    S.Drift(V(-342,2088,0),V(65,106,20),18,94);

    // Fangs along the lips.
    S.Fringe(V(-712,-2120,1082),V(-708,-1600,1090),{60,140,90,210,120,0,160,80,240,130,70},121);
    S.Fringe(V(-710,-1170,1090),V(-706,-900,1086),{90,200,320,180,120,70},122);
    S.Fringe(V(-952,-1940,2150),V(-944,-1520,2160),{120,70,180,270,90,150},123);
    S.Fringe(V(-940,-1190,2160),V(-930,-700,2160),{140,260,400,210,120,300,170},124);
    S.Fringe(V(-700,985,944),V(-700,1130,944),{130,240,120},125);
    S.Fringe(V(-700,1870,900),V(-702,2110,820),{150,90,210,70},126);
    S.Fringe(V(-968,650,1924),V(-964,1230,1924),{120,240,160,340,210,90,150},127);
    // The fringe on the river itself follows its lower edge in Flow.
    S.Fringe(V(-1190,-1700,3020),V(-1192,-1480,3020),{90,210,140},129);
    S.Fringe(V(-1212,560,2700),V(-1218,1240,2690),{80,160,0,230,120,190,70},130);

    // Spindrift, off the crowns and off the river.
    S.Wisp(V(-1600,-860,3630),780,70,27,141);
    S.Wisp(V(-1650,-960,3646),620,100,18,142);
    S.Wisp(V(-1710,-1230,3480),560,50,22,143);
    S.Wisp(V(-1560,770,3004),640,80,24,144);
    S.Wisp(V(-1600,850,2990),450,30,15,145);
    S.Wisp(V(-1430,1130,2790),420,60,18,146);
    S.Wisp(V(-1040,-180,2444),540,40,20,147);
    S.Wisp(V(-980,210,2440),430,85,14,148);
    S.Wisp(V(-985,-1760,2230),380,45,16,149);
    S.Wisp(V(-1000,1230,1990),400,35,16,150);
}

static void Grotto(FSite& S)
{
    // An organ of broken columns hangs from the vault, long by the walls and
    // short over the middle of the room. X, Y and how far each comes down.
    constexpr double Organ[][3]={{-1395,-560,190},{-1390,-425,120},{-1398,-290,170},{-1392,-150,50},{-1400,0,34},{-1390,150,56},
        {-1396,300,150},{-1388,440,110},{-1394,575,185},{-1240,-585,150},{-1236,-440,76},{-1244,-300,40},{-1238,-140,24},{-1246,20,30},
        {-1234,180,22},{-1242,330,58},{-1238,470,64},{-1244,600,145},{-1080,-595,112},{-1076,-450,38},{-1084,455,44},{-1078,600,104},
        {-920,-600,124},{-916,-455,52},{-924,-20,18},{-918,450,48},{-922,600,96},{-780,-590,175},{-776,-440,92},{-784,-280,60},
        {-778,280,72},{-782,430,104},{-780,590,156}};
    uint32 Seed=300;
    for(const auto& Stub:Organ)
    {
        S.Pipe(V(Stub[0],Stub[1],675.),V(Stub[0],Stub[1],640.-Stub[2]),Tip(11.*Seed),80.,Hung,Seed);
        ++Seed;
    }
    S.Fringe(V(-735,-610,636),V(-735,-250,636),{70,130,50,110,60},341);
    S.Fringe(V(-735,250,636),V(-735,610,636),{90,60,150,40,120},342);
    S.Fringe(V(-2334,-190,672),V(-2330,215,676),{60,120,40,90,150,70,50},343);
    S.Fringe(V(-1700,-206,674),V(-2140,-206,674),{50,120,80,0,140,60},344);

    // The floor is one more sheet of the pool, and the light in it comes
    // through the ice. Stubs grow where the roof drips.
    S.Pond(V(-1060,0,0),325,515,345,Ice,Ice);
    S.Caustic(V(-1060,20,4.6),V(290,0,0),V(0,430,0),V::UpVector,.48,346,.5);
    constexpr double Stubs[][4]={{-1402,572,130,24},{-1366,522,70,15},{-1332,592,92,17},{-1402,-262,84,16},{-802,-598,104,19},{-748,-560,60,13},
        {-764,600,120,22},{-822,592,64,14}};
    for(const auto& Stub:Stubs)S.Fang(V(Stub[0],Stub[1],-3.),Stub[2],Stub[3],Seed++,Ice,V::UpVector);

    auto Glow=[&](V At,double Radius,uint32 Hue){S.Kit.Kindle(S.Id,S.Kit.At(At),Radius,Hue);};
    Glow(V(-1150,330,330),28,0x39e2ff);
    Glow(V(-830,-430,400),26,0x39e2ff);
    Glow(V(-1920,10,360),26,0x58b6ff);
    Glow(V(-560,1480,430),26,0x39e2ff);
    S.Lamp(V(-1385,-612,0),0xff9a48);
    S.Lamp(V(-640,1690,0),0xff9a48);

    // In by the east door or along the slot from behind, to one chest in the
    // corner of the grotto. The other lies under the fall that came down.
    S.Kit.Chest(V(-1290,-430,0),.62);
    S.Kit.Walk({V(3450,0,0),V(1500,330,0),V(250,440,0),V(-480,440,0),V(-850,330,0),V(-1174.4,-347.5,0)});
    S.Kit.Walk({V(-3420,10,0),V(-2600,10,0),V(-1450,10,0),V(-1174.4,-347.5,0)});
    S.Kit.Chest(V(-480,1500,0),0.);
    S.Kit.Walk({V(2600,2250,0),V(900,1700,0),V(-338,1500,0)});
}

// A raft of ice, or any loose block: where it lies, its size, and how it is
// turned and tipped.
struct FRaft
{
    V At,Half;
    double Yaw,X,Y;
};
static void Rubble(FSite& S)
{
    // The plunge pool, shattered by whatever came down last. Rafts of it have
    // ridden up along the shore, and the east side is strewn with the fall.
    S.Pond(V(430,0,0),880,1060,401,Ice,Dusk);
    S.Koi(V(640,-380,4),28,135);
    S.Koi(V(800,-250,4),74,105);
    S.Koi(V(410,-570,4),-20,90);
    const FRaft Rafts[]={{V(1180,-560,50),V(190,130,30),25,14,8},{V(1010,-870,68),V(150,170,28),-20,-16,10},{V(640,-1140,58),V(200,120,32),70,10,-18},
        {V(60,-930,80),V(105,130,95),12,-6,5},{V(1340,-180,44),V(110,150,26),48,-14,5},{V(980,1020,56),V(170,140,30),-35,12,-16},
        {V(420,1110,62),V(130,170,30),10,-15,-8},{V(-250,960,68),V(140,115,90),20,4,-6},{V(-130,2030,84),V(130,150,105),-25,-4,3},
        {V(150,1180,34),V(90,80,55),40,8,3},{V(70,2240,44),V(100,85,60),15,-6,5}};
    uint32 Seed=410;
    for(const FRaft& R:Rafts)S.Stone(S.Solid(R.At,R.Half,Tip(R.Yaw,R.X,R.Y)),Ice,Chunk,Seed++);

    // Broken columns climb out of the pool to a ledge on the west flank, each
    // one a step above the last. X, Y, height and turn.
    constexpr double Stair[][4]={{330,-1900,36,20},{150,-1975,72,47},{-30,-2055,108,8},{-205,-2140,144,33},{-385,-2220,180,14},{-565,-2310,216,52}};
    for(const auto& Step:Stair)S.Column(V(Step[0],Step[1],0.),112.,Step[2],Tip(Step[3]),Tread,Seed++);
    const FBody Ledge=S.Solid(V(-1010,-2430,90),V(330,290,162));
    const FBody Shoulder=S.Solid(V(-1560,-2390,330),V(280,270,410));
    const FBody Buttress=S.Solid(V(-1180,2380,220),V(360,270,300));
    const FBody Toe=S.Solid(V(-700,2420,90),V(220,230,170));
    for(const FBody& B:{Ledge,Shoulder,Buttress,Toe})S.Mass(B,Seed++);
    S.Rank(Ledge,0,{-8,2,-14,0},Tread,431);
    S.Rank(Ledge,3,{0,-12,4,-6},Tread,432);
    S.Rank(Shoulder,0,{-120,40,-30,60},Capped,433);
    S.Rank(Shoulder,2,{60,-40,20,-160},Cliff,434);
    S.Rank(Shoulder,3,{-200,-60,30,-90},Capped,435);
    S.Rank(Buttress,0,{40,-30,-90,-160},Capped,436);
    S.Rank(Buttress,1,{-180,-40,30,-110,-60},Capped,437);
    S.Rank(Buttress,2,{-60,30,-20,-140},Cliff,438);
    S.Rank(Toe,0,{-10,30,-60},Close,439);
    S.Rank(Toe,1,{-70,-20,-110},Close,440);
    S.Rank(Toe,3,{20,-30,10},Close,441);

    // Two groups that stood clear when the rest went, to frame the approach,
    // and one column that did not.
    S.Column(V(1700,-1700,0),135,540,Tip(10,-3,-4),Crown,451);
    S.Column(V(1560,-1890,0),110,320,Tip(25,2,-6),Crown,452);
    S.Column(V(1880,-1830,0),95,190,Tip(41,4,-3),Crown,453);
    S.Column(V(1540,-1560,0),80,90,Tip(3,2,2),Crown,454);
    S.Column(V(1980,1330,0),125,430,Tip(5,-2,4),Crown,455);
    S.Column(V(2130,1180,0),100,250,Tip(31,3,2),Crown,456);
    S.Column(V(1850,1480,0),88,130,Tip(17,-4,5),Crown,457);
    const V Butt(850,-1530,44),Head(1300,-1330,60),Mid=(Butt+Head)*.5,Run=(Head-Butt).GetSafeNormal();
    const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Run);
    S.Solid(Mid,V(.5*V::Distance(Butt,Head),66,66),Pitch(atan2(Run.Y,Run.X)/Deg,asin(Run.Z)/Deg));
    S.Pipe(Mid,Head,Lie,84,Close,458);
    S.Pipe(Mid,Butt,Lie,84,Close,458);

    // Scree, ankle high, and snow in every lee. X, Y, size and turn.
    constexpr double Scree[][4]={{-560,-1120,30,10},{-470,-1660,24,50},{-380,-1250,18,80},{-610,-1760,34,20},{-250,-1820,22,65},{210,-1680,26,35},
        {470,-1820,20,5},{-560,1160,26,75},{-370,1215,18,15},{-300,1830,20,55},{250,1960,24,30},{340,2120,16,70},{1560,-1420,28,45},
        {1840,-1560,20,85},{1700,1260,22,25},{1910,1620,26,60},{2260,1290,18,0},{-2560,-420,24,40},{-2620,420,30,15},{-2480,560,18,70},
        {-2700,-640,22,50}};
    for(const auto& Rock:Scree)
        S.Stone({V(Rock[0],Rock[1],.25*Rock[2]),V(1.25*Rock[2],Rock[2],.75*Rock[2]),Tip(Rock[3])},Basalt,Grit,Seed++);
    S.Drift(V(-600,-1880,0),V(140,320,40),0,471);
    S.Drift(V(-590,1070,0),V(105,105,32),0,472);
    S.Drift(V(1650,-1790,0),V(330,260,38),20,473);
    S.Drift(V(1960,1380,0),V(300,240,34),-15,474);
    S.Drift(V(-2420,-790,0),V(150,300,48),0,475);
    S.Drift(V(-2380,980,0),V(170,360,52),0,476);
    S.Drift(V(-900,-2780,0),V(420,120,44),0,477);
    S.Drift(V(-1000,2720,0),V(460,110,42),0,478);
    S.Drift(V(-1540,-2380,732),V(240,230,46),0,479);
    S.Drift(V(-1210,2400,512),V(320,220,44),0,480);
    S.Drift(V(-710,2430,252),V(180,190,30),0,481);
}

// ---- Snowcap Ridge, the lesser. One crooked horn, its columns bent right
// over like a claw. Water that ran down the claw has frozen into a bell with
// a broken wall, and the way in is where the wall is missing.

static void Bell(FSite& S)
{
    const FBody Root=S.Solid(V(-980,180,270),V(330,380,350));
    const FBody Shank=S.Solid(V(-940,140,850),V(270,300,330),Tip(6,5,-2));
    const FBody Bend=S.Solid(V(-770,80,1230),V(200,225,290),Tip(0,34,-5));
    const FBody Beak=S.Solid(V(-330,20,1400),V(330,172,122),Pitch(-6,-6));
    const FBody Heel=S.Solid(V(-930,-430,190),V(230,240,280));
    const FBody Spur=S.Solid(V(-820,740,150),V(210,200,230));
    uint32 Seed=601;
    for(const FBody& B:{Root,Shank,Bend,Beak,Heel,Spur})S.Mass(B,Seed++);
    S.Rank(Root,0,{-60,30,-20,50,-90},Close,611);
    S.Rank(Root,1,{-110,20,-50,-160},Capped,612);
    S.Rank(Root,2,{-40,60,-20,30,-130},Cliff,613);
    S.Rank(Root,3,{40,-30,20,10},Cliff,614);
    S.Rank(Shank,0,{-150,-30,-90,-170},Cliff,615);
    S.Rank(Shank,1,{-120,50,-30,-190},Capped,616);
    S.Rank(Shank,2,{-60,90,140,-20},Capped,617);
    S.Rank(Shank,3,{70,130,20,-80},Capped,618);
    S.Rank(Bend,1,{30,-30,50},Cliff,619);
    S.Rank(Bend,2,{-20,60,20},Capped,620);
    S.Rank(Bend,3,{60,20,-40},Cliff,621);
    // The same columns once more, lying along the claw. Seen from above, side
    // 0 of the bundle is underneath and side 2 on top.
    const FBody Bundle{Beak.At,V(122,172,330),Beak.Turn*FQuat(V::RightVector,90.*Deg)};
    S.Rank(Bundle,0,{60,190,20},Cliff,622);
    S.Rank(Bundle,1,{110,-30},Cliff,623);
    S.Rank(Bundle,2,{40,150,90},Cliff,624);
    S.Rank(Bundle,3,{-20,130},Cliff,625);
    S.Rank(Heel,0,{-40,20,-90},Close,626);
    S.Rank(Heel,3,{-150,-60,-120},Capped,627);
    S.Rank(Heel,2,{-30,30,-140},Cliff,628);
    S.Rank(Spur,0,{-70,20,-130},Close,629);
    S.Rank(Spur,1,{-160,-50,-110},Capped,630);
    S.Rank(Spur,2,{-90,10,-40},Cliff,631);
    S.Column(V(-960,190,1150),118,330,Tip(12,-3,3),Crown,632);
    S.Column(V(-1090,20,1150),96,210,Tip(30,-8,-4),Crown,633);
    S.Drift(V(-1090,330,612),V(200,200,44),0,634);
    S.Drift(V(-960,-470,462),V(190,180,40),0,635);
    S.Drift(V(-830,770,372),V(170,150,36),0,636);
    S.Drift(V(-330,20,1524),V(300,130,34),-6,637);

    // The bell. Its crown is two crossed boxes, and its wall is what stands of
    // six pillars: bearing, height, and how thick.
    S.Solid(V(-330,-20,1050),V(290,290,130));
    S.Solid(V(-330,-20,1050),V(290,290,130),Tip(45));
    const FStage Dome[]={{V(-330,-20,1345),150,120,18},{V(-330,-20,1245),225,206,26},{V(-330,-20,1125),338,324,32},{V(-330,-20,1010),402,392,34},
        {V(-330,-20,930),418,410,32}};
    S.Flow(Dome,{16,6,215.,.02,.5},641);
    constexpr double Wall[][3]={{51,950,52},{87,950,46},{124,210,58},{236,950,50},{274,420,48},{311,950,54}};
    Seed=642;
    for(const auto& Post:Wall)
    {
        const V Way=Ray(Post[0]),Foot=V(-330,-20,0)+Way*392.;
        const double R=Post[2],Tall=Post[1];
        S.Solid(Foot+Lift(.5*Tall-30.),V(R,R,.5*Tall+30.),Tip(Post[0]));
        FFlow Style{5,4,0.,.06,.3};
        Style.Side=V::UpVector^Way;
        if(Tall>900.)
        {
            // It has run out of the bell, so its head is lost inside the shoulder and only
            // the foot spreads.
            const FStage Whole[]={{Foot-Way*126.+Lift(1150.),.5*R,.44*R,5},{Foot-Way*38.+Lift(1058.),1.24*R,1.04*R,11},{Foot+Lift(700.),R,.9*R,10},
                {Foot+Lift(310.),1.04*R,.94*R,11},{Foot+Lift(78.),1.44*R,1.34*R,14},{Foot+Lift(8.),1.95*R,1.85*R,13},{Foot-Lift(32.),2.6*R,2.5*R,8}};
            S.Flow(Whole,Style,Seed++);
            continue;
        }
        // Snapped off. The rest still hangs from the crown.
        S.Fang(Foot+Lift(-20.),Tall+40.,1.25*R,Seed++,Ice,V::UpVector);
        S.Fang(Foot-Way*10.+Lift(960.),260.,.9*R,Seed++,Ice);
    }
    S.Fringe(V(-60,-150,1275),V(-40,170,1270),{150,280,390,230,120},651);
    S.Fringe(V(-20,-90,1262),V(150,-20,1236),{190,330,240,110},652);
    S.Fringe(V(-500,195,1290),V(-110,170,1262),{90,160,0,210,120},653);
    S.Fringe(V(-690,-190,612),V(-642,420,604),{80,150,60,190,110,70,130},654);

    S.Pond(V(360,0,0),430,520,655,Ice,Dusk);
    S.Pond(V(-330,-20,0),255,250,656,Ice,Ice);
    S.Koi(V(420,-240,4),-34,96);
    S.Koi(V(560,-150,4),20,78);
    const FRaft Rafts[]={{V(560,-590,48),V(150,110,28),30,13,9},{V(180,-760,60),V(90,110,72),-14,-6,4},{V(420,620,46),V(130,150,28),-22,-12,-9},
        {V(-150,700,34),V(80,70,52),35,5,-7}};
    Seed=661;
    for(const FRaft& R:Rafts)S.Stone(S.Solid(R.At,R.Half,Tip(R.Yaw,R.X,R.Y)),Ice,Chunk,Seed++);
    S.Column(V(900,-860,0),92,250,Tip(12,-4,-5),Crown,671);
    S.Column(V(1050,-980,0),76,130,Tip(33,3,-4),Crown,672);
    S.Column(V(980,820,0),84,170,Tip(24,-3,4),Crown,673);
    constexpr double Scree[][4]={{-560,-560,24,20},{-480,640,20,50},{-600,560,28,75},{820,-720,20,35},{1090,-840,24,10},{880,930,20,60},{-1420,-160,26,25},
        {-1380,560,22,45},{60,860,18,5}};
    for(const auto& Rock:Scree)
        S.Stone({V(Rock[0],Rock[1],.25*Rock[2]),V(1.25*Rock[2],Rock[2],.75*Rock[2]),Tip(Rock[3])},Basalt,Grit,Seed++);
    S.Drift(V(960,-900,0),V(240,190,30),15,681);
    S.Drift(V(960,850,0),V(190,160,28),-20,682);
    S.Drift(V(-1370,150,0),V(110,330,42),0,683);
    S.Drift(V(-900,-740,0),V(240,110,36),0,684);
    S.Wisp(V(-950,200,1474),420,50,18,691);
    S.Wisp(V(-1080,20,1356),340,60,14,692);
    S.Wisp(V(60,0,1416),300,30,13,693);

    S.Kit.Kindle(S.Id,S.Kit.At(V(-330,-20,520)),28,0x39e2ff);
    S.Lamp(V(-588,70,0),0xff9a48);
    S.Kit.Chest(V(-360,-60,0),.05);
    S.Kit.Walk({V(1960,0,0),V(700,-20,0),V(-218.2,-52.9,0)});
}

// ---- Mirror Flats. A sheaf of great prisms leans one way and a broken pier
// stands off from it. Two prisms have fallen across the gap from either side
// and rest on each other, so there is a bridge that nobody built. A third
// lies against the pier and can be climbed. Under them the tide has left its
// shelves. There is a cave in the foot of each side, one cold and one warm.

static void Sheaf(FSite& S)
{
    S.Shaft(V(-640,-1560,0),V(235,215,1870),Tip(14,-2,-5),200,701,Lilac);
    S.Shaft(V(-1010,-1960,0),V(190,180,1330),Tip(38,-9,-14),150,702,Lilac);
    S.Shaft(V(-380,-2190,0),V(165,150,960),Tip(-12,10,-17),300,703,Blush);
    S.Shaft(V(-1240,-1330,0),V(175,185,1120),Tip(22,-15,4),170,704,Tide);
    S.Shaft(V(-960,-1040,0),V(125,130,790),Tip(50,-5,13),60,705,Lilac);
    S.Shaft(V(400,-2300,0),V(130,120,620),Tip(9,12,-10),20,706,Tide);
    S.Shaft(V(720,-2130,0),V(95,90,330),Tip(33,16,-12),40,707,Blush);
    S.Shaft(V(-1500,-1820,0),V(120,125,560),Tip(5,-20,-6),190,708,Blush);
    // Needles that have broken out through the flanks of the great ones. Each
    // root lies inside its host. X, Y, Z, then the way it leans, girth, length.
    constexpr double Needles[][7]={{-560,-1480,700,.12,.2,48,1050},{-820,-1720,1050,-.2,-.1,56,1050},{-560,-1760,1600,.25,-.3,44,880},
        {-1060,-2160,900,.2,-.22,46,760},{-1400,-1330,820,-.1,-.2,42,820},{-250,-2250,560,.3,-.02,38,640},{-760,-1640,2100,-.15,.12,40,900},
        {-1010,-980,420,-.35,.05,44,700}};
    uint32 Seed=711;
    for(const auto& N:Needles)
    {
        S.Spike(V(N[0],N[1],N[2]),V(N[3],N[4],1.).GetSafeNormal(),N[5],N[6],Seed,Seed%3?Lilac:Tide);
        ++Seed;
    }

    // Far off, a few more stand low in the gap under the bridge.
    S.Shaft(V(-2250,-520,0),V(120,110,420),Tip(15,-8,3),30,721,Tide);
    S.Shaft(V(-2400,110,0),V(90,95,250),Tip(-20,5,-9),250,722,Blush);
    S.Shaft(V(-2160,650,0),V(105,100,330),Tip(41,-4,11),120,723,Lilac);
}

static void Crossing(FSite& S)
{
    // The pier on one side and a shoulder of the sheaf on the other. Both are
    // level on top, for they carry the ends of the bridge.
    S.Stone(S.Solid(V(-250,1700,600),V(300,330,690)),Tide,Prism,731,true);
    S.Stone(S.Solid(V(-470,-1120,700),V(210,230,770)),Lilac,Prism,732,true);
    S.Beam(V(-250,1480,1291),V(-330,-60,1500),130,95,733,Tide);
    S.Beam(V(-470,-960,1471),V(-330,240,1492),140,105,734,Lilac);
    S.Beam(V(1875,2160,-77),V(60,1500,1290),150,120,735,Lilac);
    S.Shaft(V(-400,1900,1290),V(120,110,400),Tip(20,-5,9),70,736,Lilac);
    S.Shaft(V(-60,1960,1290),V(95,90,270),Tip(-14,8,7),310,737,Blush);
    S.Shaft(V(-1180,1760,0),V(140,150,820),Tip(30,-12,5),160,738,Tide);
    S.Shaft(V(140,2140,0),V(100,110,420),Tip(11,10,14),80,739,Blush);

    // Long splinters lie along the undersides, and crystals hang where the
    // spray used to reach.
    S.Spike(V(-128,1420,1150),V(-.06,-1.,.13).GetSafeNormal(),34,1240,741,Tide);
    S.Spike(V(-362,1390,1072),V(.05,-1.,.13).GetSafeNormal(),28,980,742,Lilac);
    S.Spike(V(-610,-960,1290),V(.12,1.,.05).GetSafeNormal(),36,1080,743,Lilac);
    S.Spike(V(-330,-930,1262),V(.12,1.,0.).GetSafeNormal(),26,860,744,Blush);
    S.Cluster(V(-282,840,1204),V(.1,0,-1),210,6,745,Tide);
    S.Cluster(V(-338,120,1294),V(-.1,.1,-1),290,7,746,Lilac);
    S.Cluster(V(-405,-470,1284),V(0,-.1,-1),180,6,747,Blush);
    S.Cluster(V(-240,1392,1010),V(.1,-1,-.5),230,6,748,Tide);
    S.Cluster(V(-450,-912,1130),V(0,1,-.4),240,6,749,Lilac);
    S.Fringe(V(-172,1230,1146),V(-226,320,1258),{70,130,40,90,0,160,60,110,50},751,Salt);
    S.Fringe(V(-540,-800,1274),V(-470,60,1290),{60,100,150,50,0,80,130,40},752,Salt);
    // Where they cross, the salt has knit them together.
    S.Cluster(V(-188,92,1440),V(1,.1,.25),150,7,753,Blush);
    S.Cluster(V(-505,60,1420),V(-1,.2,.2),170,7,754,Tide);
}

static void Shelves(FSite& S)
{
    // Each shelf is one step above the last, so the bridge can be walked under
    // and the whole stair is a way up to look out from.
    S.Shelf(V(880,-40,18),210,150,-15,40,761);
    S.Shelf(V(430,-330,30),320,280,12,60,762);
    S.Shelf(V(-140,-500,64),370,250,-8,80,763);
    S.Shelf(V(-560,-110,98),320,240,14,100,764);
    S.Shelf(V(-1060,-430,132),340,300,-10,130,765);
    S.Shelf(V(-1570,-150,166),320,290,8,160,766);
    S.Shelf(V(-1190,330,118),230,190,20,120,767);
    S.Hopper(V(-1690,-300,210),56,Tip(20,8,-6),768,Lilac);
    S.Hopper(V(-1130,-640,160),42,Tip(-24,-9,7),769,Tide);
    S.Hopper(V(560,-520,40),27,Tip(35,7,9),770,Blush,false);
    S.Hopper(V(-1290,440,136),24,Tip(12,-8,-9),771,Tide,false);
    S.Cluster(V(-1760,-20,164),V(-.2,.2,1),190,7,772,Tide);
    S.Cluster(V(-890,-680,130),V(.2,-.3,1),150,6,773,Lilac);
    S.Cluster(V(150,-690,60),V(-.1,-.3,1),120,6,774,Blush);
    S.Cluster(V(-300,70,96),V(.2,.3,1),84,5,775,Lilac);
    S.Cluster(V(660,-130,28),V(.3,.2,1),66,5,776,Tide);

    // Open mirrors on the way in. X, Y and reach.
    constexpr double Mirrors[][3]={{2350,-60,240},{1880,190,200},{1560,-300,225},{2080,-520,190},{1260,690,215},{1680,950,170},{690,770,205},
        {1290,-830,185},{2640,330,160},{2560,-700,150},{-1500,900,210}};
    uint32 Seed=781;
    for(const auto& Pool:Mirrors)S.Mirror(V(Pool[0],Pool[1],2.2),Pool[2],Seed++);

    // Salt crust and broken salt about the feet of everything.
    constexpr double Banks[][6]={{-160,-2420,300,130,42,0},{-1300,-2230,230,190,48,30},{-1700,-1300,190,250,40,0},{820,-1960,150,110,26,20},
        {760,-960,190,110,28,-12},{-40,2170,320,120,36,0},{-1330,1500,130,300,44,0},{420,1380,110,150,26,10},{-2300,-300,260,220,36,0},
        {-2240,560,220,200,34,15},{-1840,250,170,140,28,0},{1720,2330,200,120,24,20}};
    for(const auto& B:Banks)S.Drift(V(B[0],B[1],0.),V(B[2],B[3],B[4]),B[5],Seed++,Salt);
    constexpr double Scree[][4]={{880,-1960,26,10},{700,-930,30,40},{800,-1080,18,70},{-160,1240,22,25},{160,1290,28,60},{-1360,-960,30,15},
        {-1700,560,24,45},{-900,560,18,80},{540,1330,20,35},{1000,-420,16,5},{-2060,-160,26,55},{1500,1760,24,20},{-1120,1160,20,65}};
    for(const auto& Rock:Scree)
        S.Stone({V(Rock[0],Rock[1],.25*Rock[2]),V(1.25*Rock[2],Rock[2],.8*Rock[2]),Tip(Rock[3])},Salt,Crust,Seed++);
}

// The walls of a cave stand in broad fused prisms, and hold more light than most.
const FCut Cave{.2,.58,9.,.36,-.16,.035,235.,.07,.05,.3,2,0};

static void Caves(FSite& S)
{
    const V Under(0,0,-1);
    auto Glow=[&](V At,double Radius,uint32 Hue){S.Kit.Kindle(S.Id,S.Kit.At(At),Radius,Hue);};

    // The cold one lies in the foot of the sheaf and looks down the approach.
    // Walls to either side and behind, and a slab across the top.
    S.Stone(S.Solid(V(180,-2080,250),V(470,180,330)),Lilac,Cave,801,true);
    S.Stone(S.Solid(V(130,-1070,235),V(400,170,315)),Tide,Cave,802,true);
    S.Stone(S.Solid(V(-330,-1560,260),V(90,350,340)),Lilac,Cave,803,true);
    S.Stone(S.Solid(V(120,-1570,640),V(480,480,150),Tip(3)),Lilac,Cave,804,true);
    S.Shaft(V(330,-1900,790),V(80,75,220),Tip(25,12,-9),20,805,Tide);
    S.Cluster(V(500,-1190,776),V(.5,.4,1),300,7,811,Lilac);
    S.Cluster(V(530,-1980,770),V(.6,-.4,1),230,6,812,Blush);
    S.Cluster(V(-60,-1130,780),V(-.1,.5,1),190,6,813,Tide);
    S.Fringe(V(588,-1870,498),V(588,-1270,498),{50,90,150,60,110,70,30,80,130,50},814,Salt);
    S.Cluster(V(560,-1310,500),V(.4,.2,-1),140,6,815,Tide);
    S.Cluster(V(560,-1830,500),V(.4,-.2,-1),165,6,816,Lilac);
    S.Cluster(V(240,-1700,500),Under,150,7,817,Tide);
    S.Cluster(V(60,-1380,500),Under,130,7,818,Blush);
    S.Cluster(V(-160,-1590,500),Under,110,6,819,Lilac);
    S.Cluster(V(-232,-1880,-4),V(.4,.3,1),135,7,820,Tide);
    S.Cluster(V(-232,-1256,-4),V(.4,-.3,1),155,7,821,Lilac);
    S.Cluster(V(300,-1896,-4),V(0,.5,1),90,5,822,Blush);
    S.Cluster(V(500,-1246,-4),V(.2,-.5,1),100,6,823,Tide);
    S.Pond(V(190,-1570,0),380,285,824,Lilac,Dusk);
    S.Caustic(V(190,-1570,4.6),V(360,0,0),V(0,265,0),V::UpVector,.44,825,1.);
    S.Fan(V(700,-1540,3.4),10,66,20,940,826);
    Glow(V(-60,-1420,300),26,0x86e6ff);
    Glow(V(380,-1740,330),26,0xb59cff);

    // The warm one runs right through the back of the pier.
    S.Stone(S.Solid(V(-1080,1650,280),V(110,420,360)),Blush,Cave,831,true);
    S.Stone(S.Solid(V(-800,1650,640),V(390,400,150)),Blush,Cave,832,true);
    S.Cluster(V(-1010,1320,780),V(-.4,-.4,1),250,7,841,Blush);
    S.Cluster(V(-900,2000,780),V(-.1,.6,1),200,6,842,Lilac);
    S.Fringe(V(-960,1262,498),V(-560,1262,498),{60,120,90,40,150,70,110},843,Salt);
    S.Fringe(V(-960,2038,498),V(-560,2038,498),{90,50,130,70,40,100},844,Salt);
    S.Cluster(V(-690,1420,500),Under,120,6,845,Blush);
    S.Cluster(V(-850,1650,500),Under,140,7,846,Lilac);
    S.Cluster(V(-700,1820,500),Under,110,6,847,Blush);
    S.Cluster(V(-962,1330,-4),V(.6,-.2,1),92,6,848,Blush);
    S.Cluster(V(-566,1996,-4),V(-.5,.2,1),110,6,849,Lilac);
    S.Cluster(V(-964,1996,-4),V(.5,.2,1),130,7,850,Blush);
    S.Pond(V(-765,1650,0),176,345,851,Blush,Dusk);
    S.Caustic(V(-765,1640,4.6),V(165,0,0),V(0,320,0),V::UpVector,.98,852,1.);
    S.Fan(V(-765,1200,3.4),-78,64,20,740,853);
    Glow(V(-765,1450,330),26,0xff9b78);
    Glow(V(-765,1960,320),24,0xff8fb0);

    // What the bridge and the fallen prism throw on the flat.
    S.Caustic(V(-330,660,3.4),V(220,0,0),V(0,230,0),V::UpVector,.2,861,.6);
    S.Fan(V(700,1540,3.4),-70,60,30,700,862);

    S.Kit.Chest(V(-90,-1700,0),.37);
    S.Kit.Walk({V(3450,-300,0),V(1700,-900,0),V(900,-1480,0),V(480,-1560,0),V(42.4,-1648.7,0)});
    S.Kit.Chest(V(-765,1900,0),-.5*UE_DOUBLE_PI);
    S.Kit.Walk({V(3450,300,0),V(1200,350,0),V(-300,420,0),V(-765,900,0),V(-765,1758,0)});
}

// ---- Mirror Flats, the lesser. A geode as tall as a house has weathered out
// of the flat and split. One stone of its ring has dropped out, and through
// the hollow there is a yard of hopper crystals with a chest among them.

// One stone of the ring. Turn is its bearing there, from +Y up over the top.
// The box takes whichever pair of axes keeps it nearest to upright. The art is
// cut to a wedge, banded on both faces and lined with crystals.
static void Voussoir(FSite& S,V Ring,double Turn,double Deep,uint32 Seed)
{
    constexpr double Arc=16.,Inner=490.,Outer=790.;
    auto Spoke=[](double Yaw){return V(0.,cos(Yaw*Deg),sin(Yaw*Deg));};
    auto Tangent=[](double Yaw){return V(0.,-sin(Yaw*Deg),cos(Yaw*Deg));};
    const int Quarter=int(floor(Turn/90.+.5));
    const V Out=Spoke(Turn),Along=Tangent(Turn),Front=V::ForwardVector;
    const FBody B=S.Solid(Ring+Out*(.5*(Inner+Outer)),Quarter%2?V(Deep,190.,150.):V(Deep,150.,190.),
        FQuat(V::ForwardVector,(Turn-90.*Quarter)*Deg));
    if(!S.Ornate)return;
    FHull Hull(B);
    auto Plane=[&](V Way,V Through){Hull.Saws.Add({Way,Way|Through});};
    Plane(Out,Ring+Out*(Outer+2.));
    Plane(-Out,Ring+Out*(Inner-2.));
    Plane(Tangent(Turn+Arc),Ring-Tangent(Turn+Arc)*3.);
    Plane(-Tangent(Turn-Arc),Ring+Tangent(Turn-Arc)*3.);
    for(const double Side:{-1.,1.})
    {
        const V Way=(Front*Side+Out*Dice(Seed,Side<0.?0:1,.6,1.5)).GetSafeNormal();
        Plane(Front*Side,B.At+Front*(Side*(Deep+2.)));
        Plane(Way,Ring+Out*Outer+Front*(Side*Deep)-Way*Dice(Seed,Side<0.?2:3,16.,42.));
    }
    // Both faces are sawn flat, for the agate lies just in front of them.
    FCut Rind=Crust;
    Rind.Dish=0.;
    S.Hew(Hull,Salt,Rind,Seed);

    // The agate grew ring after ring and never quite evenly. It follows the hollow
    // and not the stone, so that every band runs on from one stone to the next. It
    // is white at the crust, dark and glowing at the hollow, and each colour steeps a
    // little into the one beside it.
    struct FVein
    {
        double R;
        const FRamp* Ink;
        double Tone,Light;
    };
    const FVein Veins[]={{697.,&Salt,.98,.06},{681.,&Salt,.82,.06},{674.,&Blush,.5,.1},{646.,&Blush,.7,.08},{638.,&Lilac,.62,.08},
        {598.,&Lilac,.36,.14},{590.,&Tide,.58,.1},{548.,&Tide,.3,.17},{540.,&Lilac,.16,.24},{492.,&Lilac,.36,.32}};
    constexpr int Rows=int(UE_ARRAY_COUNT(Veins)),Cols=5;
    for(const double Side:{-1.,1.})
    {
        const int First=S.Skin.P.Num();
        for(int K=0;K<Rows;++K)
        for(int J=0;J<Cols;++J)
        {
            // It keeps clear of the joints, and of the straight cut along the hollow.
            const FVein& Vein=Veins[K];
            const double Off=(Arc-asin(7./Vein.R)/Deg)*(2.*J/(Cols-1)-1.),Yaw=(Turn+Off)*Deg;
            const double Wave=7.*sin(5.*Yaw+Side)+4.*sin(11.*Yaw+2.1*Side)+2.5*sin(17.*Yaw+K);
            const V Way=Spoke(Turn+Off),P=Ring+Way*FMath::Max(Vein.R+Wave,(Inner+3.)/cos(Off*Deg))+Front*(Side*(Deep+3.8));
            S.Put(S.Skin,P,(Front*Side+Way*(.05*sin(2.3*K+4.*Yaw))).GetSafeNormal(),
                Vein.Ink->Lit(Vein.Tone+.05*Cloud(P,150.,Seed),Vein.Light));
        }
        for(int K=0;K+1<Rows;++K)
        for(int J=0;J+1<Cols;++J)
        {
            const int A=First+K*Cols+J;
            FSite::Quad(S.Skin,A,A+1,A+1+Cols,A+Cols,Front*Side);
        }
    }
    // The rind has swollen into lumps, which take the corners out of its outline.
    for(const int K:{-1,1})
        S.Pillow(Ring+Out*(Outer-4.)+Along*(K*Dice(Seed,50+K,86.,150.))+Front*(Deep*Dice(Seed,60+K,-.5,.5)),
            V(Dice(Seed,70+K,62.,98.),Dice(Seed,80+K,54.,82.),Dice(Seed,90+K,15.,23.)),FQuat::FindBetweenNormals(V::UpVector,Out),
            Seed*11u+uint32(K+1),Salt);
    for(int K=-1;K<2;++K)
    {
        const V Root=Ring+Out*(Inner+8.)+Along*(K*92.)+Front*(Deep*Dice(Seed,10+K,-.6,.6));
        S.Cluster(Root,-Out+Along*Dice(Seed,20+K,-.3,.3)+Front*Dice(Seed,30+K,-.4,.4),Dice(Seed,40+K,95.,160.),5,
            Seed*7u+uint32(K+1),K<0?Tide:K?Blush:Lilac);
    }
}
static void Geode(FSite& S)
{
    // Bearing and depth of each stone. The one at 72 is gone. No two of them
    // that touch are equally deep, so their faces never lie in one plane.
    const V Ring(-150,0,430);
    constexpr double Stones[][2]={{-24,165},{8,150},{40,160},{104,148},{136,166},{168,152},{200,162}};
    uint32 Seed=901;
    for(const auto& Stone:Stones)Voussoir(S,Ring,Stone[0],Stone[1],Seed++);
    S.Stone(S.Solid(V(-150,590,10),V(185,200,110)),Salt,Crust,911);
    S.Stone(S.Solid(V(-150,-610,20),V(190,205,120)),Salt,Crust,912);
    // It lies where it rolled, with its lining to the sky.
    S.Stone(S.Solid(V(430,700,90),V(190,150,118),Tip(25,9,-12)),Salt,Crust,913);
    S.Cluster(V(410,690,182),V(.1,-.1,1),190,8,914,Lilac);
    S.Cluster(V(500,760,166),V(.5,.4,1),130,6,915,Tide);
    S.Cluster(V(340,630,176),V(-.5,-.5,1),120,6,916,Blush);
    // Crystals have gone on growing from the break and from the crown.
    S.Cluster(V(-150,385,941),V(0,-.35,1),270,8,921,Blush);
    S.Cluster(V(-150,-13,1175),V(0,1,.35),210,7,922,Lilac);
    S.Cluster(V(-150,-150,1196),V(0,-.15,1),330,9,923,Lilac);
    S.Cluster(V(-130,-450,1076),V(.1,-.7,1),230,7,924,Tide);
    S.Cluster(V(-160,770,520),V(-.1,1,.5),170,6,925,Tide);
    S.Shaft(V(-270,-900,0),V(115,110,470),Tip(15,-5,-12),250,926,Tide);
    S.Shaft(V(-60,930,0),V(95,100,330),Tip(-20,6,15),80,927,Lilac);
    S.Shaft(V(90,-840,0),V(70,75,190),Tip(36,10,-14),330,928,Blush);

    // The yard. The great cube has a smaller one asleep on its shoulder.
    S.Hopper(V(-1290,70,135),165,Tip(20,7,-6),931,Lilac);
    S.Hopper(V(-1330,-10,376),88,Tip(47,13,9),932,Blush);
    S.Hopper(V(-1130,-430,100),125,Tip(-16,-9,7),933,Tide);
    S.Hopper(V(-1085,440,86),105,Tip(38,8,6),934,Blush);
    S.Hopper(V(-800,-560,50),62,Tip(12,-11,-8),935,Lilac);
    S.Hopper(V(-770,590,46),56,Tip(29,9,-10),936,Tide);
    S.Hopper(V(-960,-650,26),34,Tip(51,6,12),937,Blush);
    S.Shaft(V(-1520,280,0),V(95,90,330),Tip(24,-10,6),200,938,Tide);
    S.Shaft(V(-1470,-500,0),V(80,85,250),Tip(-10,-13,-7),140,939,Lilac);
    S.Cluster(V(-1130,190,-4),V(.6,.2,1),110,6,941,Tide);
    S.Cluster(V(-1010,-300,-4),V(.4,.3,1),96,6,942,Lilac);
    S.Cluster(V(-920,560,-4),V(.2,-.5,1),120,6,943,Blush);
    S.Cluster(V(-640,-620,-4),V(.3,.4,1),105,6,944,Tide);

    S.Pond(V(-650,0,0),410,330,951,Tide,Dusk);
    S.Caustic(V(-620,0,4.6),V(330,0,0),V(0,300,0),V::UpVector,.1,952,.8);
    S.Fan(V(80,0,3.4),0,46,30,1080,953);
    constexpr double Banks[][6]={{-150,870,240,120,34,0},{-190,-900,250,130,36,0},{480,760,260,170,30,25},{-1420,60,130,330,40,0},{-1150,-600,220,120,30,10},
        {-1090,650,180,110,28,-15},{120,-900,140,100,24,0}};
    Seed=961;
    for(const auto& B:Banks)S.Drift(V(B[0],B[1],0.),V(B[2],B[3],B[4]),B[5],Seed++,Salt);
    constexpr double Scree[][4]={{250,560,24,15},{620,540,30,40},{700,820,20,70},{180,-560,26,30},{330,-700,18,55},{-430,520,22,10},{-460,-520,20,65},
        {940,-460,24,35},{1080,520,18,5}};
    for(const auto& Rock:Scree)
        S.Stone({V(Rock[0],Rock[1],.25*Rock[2]),V(1.25*Rock[2],Rock[2],.8*Rock[2]),Tip(Rock[3])},Salt,Crust,Seed++);

    S.Kit.Kindle(S.Id,S.Kit.At(V(-880,-260,250)),26,0xb59cff);
    S.Kit.Kindle(S.Id,S.Kit.At(V(-840,270,230)),26,0x86e6ff);
    S.Kit.Chest(V(-900,0,0),0.);
    S.Kit.Walk({V(1960,40,0),V(700,0,0),V(-150,0,0),V(-758,0,0)});
}

static void Raise(FNightLandscape& Land,V Base,double Yaw,bool Salted,bool Lesser)
{
    FSite S(Land,Base,Yaw,!Salted && !Lesser);
    if(Salted && Lesser)Geode(S);
    else if(Salted)
    {
        S.SaltBridge=true;
        Sheaf(S);
        Crossing(S);
        Shelves(S);
        Caves(S);
    }
    else if(Lesser)Bell(S);
    else
    {
        Horns(S);
        Falls(S);
        Grotto(S);
        Rubble(S);
    }
    S.Finish();
}
}

// Region 6 is Mirror Flats. Anything else gets the ice of Snowcap Ridge.
void Icechute(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant)
{
    IcechuteArt::Raise(Site,Origin,Yaw,Region==6,Variant!=0);
}
}
