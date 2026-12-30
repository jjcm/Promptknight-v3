#include "NightCove.h"
#include "NightLandscape.h"
#include "NightAtlas.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include <initializer_list>

// Every scene works in two steps. It first lays down panels, supports and
// blocks from fixed tables and the terrain, which all peers agree on. Only
// then, and only on a machine that renders, does it spend triangles and draw
// from its own decorative stream.
namespace ShoalArt
{
namespace CoveArt
{
using namespace Reef;
using FClimate=NightReach::FClimate;

constexpr double Tau=UE_DOUBLE_TWO_PI;
// Contour of the last wave, above the still water and below the dry sand.
constexpr double Swash=36.;
// Weather vanes, streamers and drifting wrack agree on one sea wind.
const V Downwind(.912,.41,0.);

// The lost lantern ship: vermilion, cream and brass over plum timber.
const FPaint Vermilion(0xd9402f,.52f),Cream(0xffe8c2,.7f),Brass(0xf2b04a,.33f,.5f,.12f);
const FPaint Plum(0x4b2d3f,.76f),Iron(0x3b3654,.48f,.5f);
// Everything the tide has had for a while.
const FPaint Bleached(0xe0cfba,.9f),Drift(0xa8907f,.92f),Umber(0x7a4f45,.86f);
const FPaint Rope(0xdcb984,.92f),Straw(0xe7bd62,.92f),Cane(0xe0b45c,.6f),Node(0xa8733c,.72f);
const FPaint Soot(0x33273f,.84f),Chalk(0xfff6e6,.74f),Beak(0xf59a32,.56f);

static C Tint(uint32 Hex,float Glow=0.f){return Dye(Hex,Glow*.25f);}
static C Mix(C From,C To,double T){return FMath::Lerp(From,To,float(FMath::Clamp(T,0.,1.)));}
static C Shade(C Base,double Gain)
{
    const float K=float(Gain);
    return C(Base.R*K,Base.G*K,Base.B*K,Base.A);
}
// The same finish in more light or less of it.
static FPaint Toned(const FPaint& Coat,double Gain){return FPaint(Shade(Coat.Color,Gain),Coat.Rough,Coat.Metal);}
static V Lift(double Z){return V(0,0,Z);}
static V Ray(double A,double R=1.,double Z=0.){return V(R*cos(A),R*sin(A),Z);}
static V Across(V Along)
{
    return (Along^(FMath::Abs(Along.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
}
// Swing turns about the vertical, a positive Nod dips +X and leans the
// vertical towards it, a positive Bank raises +Y.
static FQuat Swing(double A){return FQuat(V::UpVector,A);}
static FQuat Nod(double A){return FQuat(V::RightVector,A);}
static FQuat Bank(double A){return FQuat(V::ForwardVector,A);}

// One swatch per region in town order, mixed by the painted weights.
static C Blend(const FClimate& Air,const uint32 (&Hex)[8],float Glow=0.f)
{
    C Sum(0.f,0.f,0.f,0.f);
    float Total=0.f;
    for(int I=0;I<8;++I)
    {
        Sum+=Dye(Hex[I],0.f)*Air.Weight[I];
        Total+=Air.Weight[I];
    }
    Sum*=1.f/FMath::Max(Total,.001f);
    Sum.A=Glow*.25f;
    return Sum;
}
// What the sea makes of one spot on the coast.
struct FNature
{
    C Sand,Rock,Crest,Weed,Tip,Shell,Lip,Shallow,Deep,Gem;
    explicit FNature(const FClimate& Air)
        :Sand(Air.Paint.R,Air.Paint.G,Air.Paint.B,0.f)
        ,Rock(Blend(Air,{0x5f7a5c,0x545a86,0x7d5a68,0x7a4a3e,0xa8683e,0x7c7158,0x7fb0c4,0x4b3d78}))
        ,Crest(Blend(Air,{0xa3bf82,0xaebbe0,0xe7b3b4,0xd1805a,0xf0bc72,0xd9c68c,0xe2f6fa,0x9a83d0}))
        ,Weed(Blend(Air,{0x1d5c40,0x274f6e,0x7a2f4e,0x7c3120,0x6f6a24,0x4d6b2a,0x1f7f88,0x3a2b7c}))
        ,Tip(Blend(Air,{0x8fce5c,0x86c7d8,0xf08fa6,0xf08a3a,0xd8c14a,0xc5d25a,0x9ff0e4,0xb47cf0}))
        ,Shell(Blend(Air,{0xf6e8cc,0xdfe6f8,0xffd9dc,0xf7c9a0,0xffe2b0,0xfff0cf,0xe9fbff,0xdccbff}))
        ,Lip(Blend(Air,{0xe39a5b,0x7c94cf,0xe56f8c,0xcf4d33,0xe8873c,0xe3a24b,0x6cc7dc,0x8a5be0}))
        ,Shallow(Blend(Air,{0x7fd6b4,0x9fd4ee,0x8fd8c8,0x8fcfae,0x86e0c6,0x84dcc2,0xb4f3ee,0x9a9cf0},.05f+.12f*Air.Weight[7]))
        ,Deep(Blend(Air,{0x0f7f72,0x2a62a4,0x167f86,0x1b7468,0x0f9088,0x128378,0x2c9fc0,0x40349c},.05f+.2f*Air.Weight[7]))
        ,Gem(Blend(Air,{0xff8a4a,0x5f8dff,0xff5f86,0xff6a2e,0xff9a2e,0xf26a4a,0x38d4e8,0xa05cff},.06f+.7f*Air.Weight[7]+.3f*Air.Weight[6]))
    {}
};

// A pen draws in its own posed space, so a hull can lie on its bilge and
// still be modelled level.
struct FPen
{
    FReefMesh& M;
    V Foot;
    FQuat Turn;
    V At(V P) const {return Foot+Turn.RotateVector(P);}
    FPen Set(V P,FQuat Q=FQuat::Identity) const {return {M,At(P),Turn*Q};}
    void Box(V Center,V Half,FPaint Coat,FQuat Q=FQuat::Identity) const {M.Box(At(Center),Half,Coat,Turn*Q);}
    void Rod(V From,V To,double R,FPaint Coat,int Sides=6) const {M.Rod(At(From),At(To),R,Coat,Sides);}
    void Globe(V Center,V Size,FPaint Coat,int Steps=8,FQuat Q=FQuat::Identity) const {M.Globe(At(Center),Size,Coat,Steps,Turn*Q);}
    void Hoop(V Center,double R,double Gauge,FPaint Coat,int Steps,int Cross,FQuat Q=FQuat::Identity) const
    {
        M.Hoop(At(Center),R,Gauge,Coat,Steps,Cross,Turn*Q);
    }
};

// One skin over a grid of points in pen space. I runs across, J runs along
// and dI x dJ is the seen side. A looped skin closes across. Winding always
// follows the face normals, collapsed corners cost nothing, and a crisp skin
// keeps each facet flat.
template<class FShape,class FCoat>
static void Skin(const FPen& Pen,int Cols,int Rows,bool Loop,const FShape& Shape,const FCoat& Coat,bool Crisp=false)
{
    FReefMesh& M=Pen.M;
    const int Wide=Loop?Cols:Cols+1,First=M.P.Num();
    TArray<V> At,Out;
    At.Reserve(Wide*(Rows+1));
    for(int J=0;J<=Rows;++J)for(int I=0;I<Wide;++I)At.Add(Pen.At(Shape(I,J)));
    if(!Crisp)Out.Init(V::ZeroVector,At.Num());
    // Reef triangles run clockwise around their outward normal.
    auto Facing=[&](int A,int B,int D){return (At[D]-At[A])^(At[B]-At[A]);};
    auto Sew=[&](int A,int B,int D)
    {
        const V N=Facing(A,B,D);
        if(N.SizeSquared()<1.e-8)return;
        Out[A]+=N;Out[B]+=N;Out[D]+=N;
        M.Tri(First+A,First+B,First+D);
    };
    for(int J=0;J<Rows;++J)for(int I=0;I<Cols;++I)
    {
        const int Next=(I+1)%Wide;
        const int A=J*Wide+I,B=J*Wide+Next,D=(J+1)*Wide+Next,E=(J+1)*Wide+I;
        if(!Crisp)
        {
            Sew(A,E,B);
            Sew(B,E,D);
            continue;
        }
        const V Low=Facing(A,E,B),High=Facing(B,E,D),N=(Low+High).GetSafeNormal(1.e-20);
        if(Low.SizeSquared()<=1.e-8 && High.SizeSquared()<=1.e-8)continue;
        const int K=M.P.Num();
        M.Vertex(At[A],N,Coat(I,J));
        M.Vertex(At[B],N,Coat(Next,J));
        M.Vertex(At[D],N,Coat(Next,J+1));
        M.Vertex(At[E],N,Coat(I,J+1));
        if(Low.SizeSquared()>1.e-8)M.Tri(K,K+3,K+1);
        if(High.SizeSquared()>1.e-8)M.Tri(K+1,K+3,K+2);
    }
    if(Crisp)return;
    for(int J=0;J<=Rows;++J)
    {
        // A row that closes on a single point is lit as one point, or every dome would end
        // in a little star of facets.
        V Light=V::ZeroVector;
        bool Shut=true;
        for(int I=0;I<Wide && Shut;++I)
        {
            Shut=At[J*Wide+I].Equals(At[J*Wide]);
            Light+=Out[J*Wide+I];
        }
        for(int I=0;I<Wide;++I)
            M.Vertex(At[J*Wide+I],(Shut?Light:Out[J*Wide+I]).GetSafeNormal(1.e-20,V::UpVector),Coat(I,J));
    }
}
// A skin over points that make no grid, for whatever fans out or runs together. Every three
// corners name one triangle, clockwise as it is seen, and the light runs on across each
// point that they share.
struct FKnot {V At; FPaint Coat;};
static void Weld(const FPen& Pen,TConstArrayView<FKnot> Knots,TConstArrayView<int> Corners)
{
    const int First=Pen.M.P.Num();
    TArray<V,TInlineAllocator<32>> Out;
    Out.Init(V::ZeroVector,Knots.Num());
    for(int T=0;T<Corners.Num();T+=3)
    {
        const int A=Corners[T],B=Corners[T+1],D=Corners[T+2];
        const V N=(Knots[D].At-Knots[A].At)^(Knots[B].At-Knots[A].At);
        Out[A]+=N;Out[B]+=N;Out[D]+=N;
        Pen.M.Tri(First+A,First+B,First+D);
    }
    for(int K=0;K<Knots.Num();++K)
        Pen.M.Vertex(Pen.At(Knots[K].At),Pen.Turn.RotateVector(Out[K].GetSafeNormal(1.e-20,V::UpVector)),Knots[K].Coat);
}

// A turned body about local Z. Dyes blend from ring to ring and a repeated
// ring leaves a crisp edge. Rings that climb show the outside.
struct FRing {double R,Z; FPaint Coat;};
static void Turned(const FPen& Pen,std::initializer_list<FRing> Rings,int Sides,bool Crisp=false)
{
    const FRing* Ring=Rings.begin();
    const int Count=int(Rings.size());
    int From=0;
    for(int To=1;To<=Count;++To)
    {
        if(To<Count && (Ring[To].R!=Ring[To-1].R || Ring[To].Z!=Ring[To-1].Z))continue;
        const FRing* Run=Ring+From;
        if(To-From>1)Skin(Pen,Sides,To-From-1,true,
            [&](int I,int J){return Ray(Tau*I/Sides,Run[J].R,Run[J].Z);},
            [&](int,int J){return Run[J].Coat;},Crisp);
        From=To;
    }
}
// A turned body under a glaze. A repeated ring is a clean line between two dyes, as it
// is above, but the light runs on across it for as long as the wall does. Only where
// the wall turns by more than 45 degrees does it leave an edge. Same count as Turned.
static void Glazed(const FPen& Pen,std::initializer_list<FRing> Rings,int Sides)
{
    const FRing* Ring=Rings.begin();
    const int Count=int(Rings.size()),First=Pen.M.P.Num();
    auto Twin=[&](int K){return K>=0 && K+1<Count && Ring[K].R==Ring[K+1].R && Ring[K].Z==Ring[K+1].Z;};
    // Square out of the wall that starts at a ring, as far out and as far up.
    auto Wall=[&](int K)
    {
        return K<0 || K+1>=Count?FVector2D(0.,0.):FVector2D(Ring[K+1].Z-Ring[K].Z,Ring[K].R-Ring[K+1].R).GetSafeNormal();
    };
    for(int K=0;K<Count;++K)
    {
        const FVector2D Under=Wall(Twin(K-1)?K-2:K-1),Over=Wall(Twin(K)?K+1:K);
        const bool Keen=(Twin(K) || Twin(K-1)) && (Under|Over)<.7;
        FVector2D N=Keen?Twin(K)?Under:Over:(Under+Over).GetSafeNormal();
        if(Ring[K].R<=0.)N=FVector2D(0.,N.Y<0.?-1.:1.);
        for(int I=0;I<Sides;++I)
        {
            const V Out=Ray(Tau*I/Sides);
            Pen.M.Vertex(Pen.At(Out*Ring[K].R+Lift(Ring[K].Z)),Pen.Turn.RotateVector(Out*N.X+Lift(N.Y)),Ring[K].Coat);
        }
    }
    for(int K=0;K+1<Count;++K)for(int I=0;I<Sides && !Twin(K);++I)
    {
        const int A=First+K*Sides+I,B=First+K*Sides+(I+1)%Sides;
        if(Ring[K].R>0.)Pen.M.Tri(A,A+Sides,B);
        if(Ring[K+1].R>0.)Pen.M.Tri(B,A+Sides,B+Sides);
    }
}
// A turned body that keeps eight flat sides. Every arris is worn back by Ease, so the
// light bends round a corner instead of breaking there. A repeated ring leaves a crisp
// edge. 32 triangles from one ring to the next.
static void Eightfold(const FPen& Pen,std::initializer_list<FRing> Rings,double Ease)
{
    const FRing* Ring=Rings.begin();
    Skin(Pen,16,int(Rings.size())-1,true,
        [&](int I,int J)
        {
            // Two columns share a corner, and each has moved back along one of its sides.
            const double A=Tau*(I/2)/8.,R=Ring[J].R;
            return Ray(A,R,Ring[J].Z)+Ray(A+Tau*(I%2?.3125:-.3125),FMath::Min(Ease,.25*R));
        },
        [&](int,int J){return Ring[J].Coat;});
}
// A wire laid round a turned body. It is one flat band between two rings and lit as if it
// were round, which is how the harbour makes the gilt hoops of its lanterns. 2 triangles
// a side.
static void Wire(const FPen& Pen,FVector2D Low,FVector2D High,int Sides,FPaint Coat)
{
    const FVector2D Way=(High-Low).GetSafeNormal();
    const int First=Pen.M.P.Num();
    for(int J=0;J<2;++J)for(int I=0;I<Sides;++I)
    {
        const FVector2D At=J?High:Low,N=FVector2D(Way.Y,-Way.X)*.6+Way*(J?.8:-.8);
        const V Out=Ray(Tau*I/Sides);
        Pen.M.Vertex(Pen.At(Out*At.X+Lift(At.Y)),Pen.Turn.RotateVector(Out*N.X+Lift(N.Y)),Coat);
    }
    for(int I=0;I<Sides;++I)
    {
        const int A=First+I,B=First+(I+1)%Sides;
        Pen.M.Tri(A,A+Sides,B);
        Pen.M.Tri(B,A+Sides,B+Sides);
    }
}

// A limb grown along a path. The path takes 0 to 1, girth and coat take the
// column too. An end closes where its girth is zero. A point the path repeats
// cuts the limb off square, or leaves a crisp edge in its paint.
template<class FPath,class FGirth,class FCoat>
static void Grow(const FPen& Pen,int Rows,int Sides,const FPath& Path,const FGirth& Girth,const FCoat& Coat,bool Crisp=false)
{
    TArray<V> Spine,Side,Rise;
    for(int J=0;J<=Rows;++J)Spine.Add(Path(double(J)/Rows));
    for(int J=0;J<=Rows;++J)
    {
        V Along=Spine[FMath::Min(J+1,Rows)]-Spine[FMath::Max(J-1,0)];
        if(Along.IsNearlyZero())Along=Spine[FMath::Min(J+2,Rows)]-Spine[FMath::Max(J-2,0)];
        Along=Along.GetSafeNormal();
        // Carry the frame along, so a twisting limb never wrings itself.
        Side.Add(J?(Side[J-1]-Along*(Side[J-1]|Along)).GetSafeNormal():Across(Along));
        Rise.Add(Along^Side[J]);
    }
    Skin(Pen,Sides,Rows,true,
        [&](int I,int J){const double A=Tau*I/Sides;return Spine[J]+(Side[J]*cos(A)+Rise[J]*sin(A))*Girth(double(J)/Rows,I);},
        [&](int I,int J){return Coat(double(J)/Rows,I);},Crisp);
}
// The plain round case, the same all the way about.
template<class FPath,class FGirth,class FCoat>
static void Sweep(const FPen& Pen,int Rows,int Sides,const FPath& Path,const FGirth& Girth,const FCoat& Coat,bool Crisp=false)
{
    Grow(Pen,Rows,Sides,Path,[&](double T,int){return Girth(T);},[&](double T,int){return FPaint(Coat(T));},Crisp);
}
// A smooth curve through a few knots.
static V Through(TConstArrayView<V> Knots,double T)
{
    const int Last=Knots.Num()-1;
    const double S=FMath::Clamp(T,0.,1.)*Last;
    const int K=FMath::Min(int(S),Last-1);
    const double U=S-K;
    const V A=Knots[FMath::Max(K-1,0)],B=Knots[K],D=Knots[K+1],E=Knots[FMath::Min(K+2,Last)];
    return B+((D-A)+((A*2.-B*5.+D*4.-E)+((B-D)*3.+E-A)*U)*U)*(.5*U);
}
// A limb with an oval section, for whatever is flatter than a branch. Path and
// Size go by the row, and Size is half the breadth and half the height there. No
// size at all closes an end. The columns run from one side, under and over.
template<class FPath,class FSpan,class FCoat>
static void Oval(const FPen& Pen,int Rows,int Sides,const FPath& Path,const FSpan& Size,const FCoat& Coat)
{
    TArray<V> Spine,Side,Rise;
    for(int J=0;J<=Rows;++J)Spine.Add(Path(J));
    for(int J=0;J<=Rows;++J)
    {
        const V Along=(Spine[FMath::Min(J+1,Rows)]-Spine[FMath::Max(J-1,0)]).GetSafeNormal();
        Side.Add(J?(Side[J-1]-Along*(Side[J-1]|Along)).GetSafeNormal():Across(Along));
        Rise.Add(Along^Side[J]);
    }
    Skin(Pen,Sides,Rows,true,
        [&](int I,int J)
        {
            const double A=Tau*I/Sides;
            const FVector2D Half=Size(J);
            return Spine[J]+Side[J]*(Half.X*cos(A))+Rise[J]*(Half.Y*sin(A));
        },Coat);
}
static void Beam(const FPen& Pen,V From,V To,double Wide,double Deep,FPaint Coat)
{
    const V Span=To-From;
    Pen.Box((From+To)*.5,V(Span.Size()*.5,Wide,Deep),Coat,FRotationMatrix::MakeFromXZ(Span,V::UpVector).ToQuat());
}
// Squared timber, sawn along a path and worn back at the arrises by Ease. All of
// it goes by the row, and a row that the path repeats leaves a crisp edge in the
// paint. Two faces look along Level. Half is half the breadth that way and half
// the depth across it, and Torn is how far the grain has pulled out at each of
// eight arrises. Faces count round from Level, and 4 is the heart that shows at an
// end. Every face is a strip of its own, or the engraver could lay no grain on it.
// 16*Rows triangles and 8 for each end that is Shut, 1 for the first and 2 for the
// last. Without any Ease it is half as many.
template<class FPath,class FHalf,class FTorn,class FCoat>
static void Timber(const FPen& Pen,int Rows,const FPath& Path,V Level,const FHalf& Half,double Ease,const FTorn& Torn,const FCoat& Coat,int Shut=3)
{
    TArray<V> Spine,Rim;
    for(int J=0;J<=Rows;++J)Spine.Add(Path(J));
    for(int J=0;J<=Rows;++J)
    {
        int Back=J,Fore=J;
        while(Back>0 && Spine[Back]==Spine[J])--Back;
        while(Fore<Rows && Spine[Fore]==Spine[J])++Fore;
        const V Along=(Spine[Fore]-Spine[Back]).GetSafeNormal(),Out=(Along^Level).GetSafeNormal(),Side=Out^Along;
        const FVector2D Size=Half(J);
        for(int K=0;K<8;++K)
        {
            // Arrises go in pairs, one on either side of a corner.
            const double A=(Size.X-(K%4<2?0.:Ease))*((K+1)%8<4?1.:-1.),B=(Size.Y-(K%4<2?Ease:0.))*(K>0 && K<5?1.:-1.);
            Rim.Add(Spine[J]+Side*A+Out*B+Along*Torn(J,K));
        }
    }
    // The strips are laid from the far end, which is the dry one. A strip is judged
    // by its first corner.
    for(int K=0;K<8;++K)
    {
        if(K%2 && Ease<=0.)continue;
        Skin(Pen,1,Rows,false,[&](int I,int J){return Rim[8*(Rows-J)+(K+1-I)%8];},
            [&](int,int J){return Coat(Rows-J,(K+1)/2%4);});
    }
    for(int End=0;End<2;++End)
    {
        if(!(Shut&(1<<End)))continue;
        const int Row=End?Rows:0;
        V Heart=V::ZeroVector;
        for(int K=0;K<8;++K)Heart+=Rim[8*Row+K]/8.;
        Skin(Pen,8,1,true,[&](int I,int J){return J?Heart:Rim[8*Row+(End?I:(8-I)%8)];},[&](int,int){return Coat(Row,4);},true);
    }
}
// The torn end of a board, feathered out into four uneven teeth. It carries on from
// a Timber without Ease that was left open, at the same place, face and size, and
// Along leads out of it. 14 triangles.
static void Splinter(const FPen& Pen,V At,V Along,V Level,FVector2D Half,double Reach,double Phase,FPaint Coat,FPaint Heart)
{
    const V Out=(Along^Level).GetSafeNormal(),Side=Out^Along;
    Skin(Pen,8,1,true,
        [&](int I,int J)
        {
            // Across one face of the board and back over the other.
            const int Tooth=I<4?I:7-I;
            const V Root=At+Out*(Half.Y*(Tooth/1.5-1.));
            return J?Root+Along*(Reach*(.25+.75*FMath::Abs(sin(2.3*Tooth+Phase)))):Root+Side*(I<4?Half.X:-Half.X);
        },
        [&](int,int J){return J?Heart:Coat;});
}
static void Cord(const FPen& Pen,V From,V To,double Sag,double R,FPaint Coat,int Rows=6)
{
    Sweep(Pen,Rows,3,[&](double T){return FMath::Lerp(From,To,T)-Lift(4.*Sag*T*(1.-T));},
        [&](double){return R;},[&](double){return Coat;});
}
// One turn of rope drawn tight round a limb. It is half round, because the other half would
// be in the wood. Axis runs along the limb, Level lies across it, and Half is how far out
// the wood comes along Level and square to it. 4*Steps triangles.
static void Bind(const FPen& Pen,V Heart,V Axis,V Level,FVector2D Half,double R,int Steps=14)
{
    const V Rise=Axis^Level;
    Skin(Pen,Steps,2,true,
        [&](int I,int J)
        {
            const double A=Tau*I/Steps;
            const V Out=(Level*(cos(A)/Half.X)+Rise*(sin(A)/Half.Y)).GetSafeNormal();
            return Heart+Level*(Half.X*cos(A))+Rise*(Half.Y*sin(A))+Out*(J==1?1.05*R:-.4*R)+Axis*(.96*R*(J-1));
        },
        [&](int I,int J){return FPaint(Shade(Rope.Color,(J==1?1.08:.7)*((I+J)%2?.9:1.04)),Rope.Rough);});
}
// Sea-worn branch, thick at the root and closed at the tip.
static void Limb(const FPen& Pen,TConstArrayView<V> Knots,double Root,double Tip,FPaint Low,FPaint High,int Rows=8,int Sides=6)
{
    Sweep(Pen,Rows,Sides,[&](double T){return Through(Knots,T);},
        [&](double T){return T>=1.?0.:FMath::Lerp(Root,Tip,T)*(1.+.09*sin(17.*T+Root));},
        [&](double T){return FPaint(Mix(Low.Color,High.Color,T),High.Rough);});
}
// Driftwood, snapped off at both ends. Dark checks wind along the grain and
// lost branches have left their knuckles. Sides*(2*Rows-2) triangles.
static void Snag(const FPen& Pen,TConstArrayView<V> Knots,double Root,double Tip,double Phase,C Low,C High,int Rows=10,int Sides=7)
{
    Grow(Pen,Rows,Sides,[&](double T){return Through(Knots,(T*Rows-1.)/(Rows-2.));},
        [&](double T,int I)
        {
            if(T<=0. || T>=1.)return 0.;
            const double Bulge=FMath::Max(0.,sin(8.*T+Phase)*cos(Tau*I/Sides-2.7*T-Phase));
            return FMath::Lerp(Root,Tip,T)*(1.+.09*sin(2.6*I+Phase)+.07*sin(4.3*I+7.*T)+.24*Bulge*Bulge);
        },
        [&](double T,int I)
        {
            if(T<=0. || T>=1.)return FPaint(Mix(High,Straw.Color,.35),.94f);
            return FPaint(Shade(Mix(Low,High,T),I%2?.7+.1*sin(5.*T+Phase):1.05),.92f);
        });
}

// A point on the tide line and the way inland from it.
struct FMark {FVector2D At,In;};

// The real coast as one closed walk with a mark every few metres. Heights are
// averaged over a small cross, so ripples in the sand cannot turn it back.
struct FCoast
{
    static constexpr double Pace=400.;
    TArray<FMark> Marks;

    // Height over the swash line, with the uphill grade beside it.
    static double Probe(FVector2D P,FVector2D& Grade)
    {
        constexpr double D=480.;
        const double East=NightReach::Height(P.X+D,P.Y),West=NightReach::Height(P.X-D,P.Y);
        const double South=NightReach::Height(P.X,P.Y+D),North=NightReach::Height(P.X,P.Y-D);
        Grade=FVector2D(East-West,South-North)/(2.*D);
        return .25*(East+West+South+North)-Swash;
    }
    static bool Settle(FMark& Mark)
    {
        for(int Try=0;Try<4;++Try)
        {
            FVector2D Grade;
            const double Over=Probe(Mark.At,Grade),Steep=Grade.Size();
            // A level patch has no uphill. Hold the last course across it.
            if(Steep<.004)return !Mark.In.IsZero();
            Mark.In=Grade/Steep;
            const double Back=FMath::Clamp(Over/Steep,-.6*Pace,.6*Pace);
            if(FMath::Abs(Back)<6.)break;
            Mark.At-=Mark.In*Back;
        }
        return true;
    }
    bool Walk(FVector2D Start)
    {
        Marks.Reset();
        FMark Mark{Start,FVector2D::ZeroVector};
        if(!Settle(Mark))return false;
        for(int Step=0;Step<7000;++Step)
        {
            Marks.Add(Mark);
            Mark.At+=FVector2D(-Mark.In.Y,Mark.In.X)*Pace;
            if(!Settle(Mark))return false;
            if(Step>40 && FVector2D::DistSquared(Mark.At,Marks[0].At)<FMath::Square(.75*Pace))
                return Marks.Num()>1200;
        }
        return false;
    }
    FCoast()
    {
        // Wade in from the open sea. A start on some outlying sandbar makes
        // a short loop, and then the next bearing gets its turn.
        for(int Bearing=0;Bearing<12;++Bearing)
        {
            const double A=Bearing*Tau/12.+.1;
            const FVector2D Way(cos(A),sin(A));
            FVector2D Grade;
            double Reach=190000.;
            while(Reach>90000. && Probe(Way*Reach,Grade)<0.)Reach-=Pace;
            if(Reach>90000. && Walk(Way*Reach))return;
        }
        Marks.Reset();
    }
    const FMark& operator[](int I) const {return Marks[(I%Marks.Num()+Marks.Num())%Marks.Num()];}
    int Nearest(FVector2D P) const
    {
        int Best=0;
        for(int I=1;I<Marks.Num();++I)
            if(FVector2D::DistSquared(Marks[I].At,P)<FVector2D::DistSquared(Marks[Best].At,P))Best=I;
        return Best;
    }
};

// Everything solid that already stands on the island, in bins of 20 m.
struct FSnags
{
    static constexpr int Side=192;
    static constexpr double Cell=2.*NightReach::Half/Side;
    const TArray<FNightBlock>& Blocks;
    TArray<int> Head,Next;
    static int Bin(double X){return FMath::Clamp(int((X+NightReach::Half)/Cell),0,Side-1);}
    explicit FSnags(const TArray<FNightBlock>& Standing):Blocks(Standing)
    {
        Head.Init(INDEX_NONE,Side*Side);
        Next.SetNumUninitialized(Standing.Num());
        for(int K=0;K<Standing.Num();++K)
        {
            int& Top=Head[Bin(Standing[K].Center.X)+Side*Bin(Standing[K].Center.Y)];
            Next[K]=Top;
            Top=K;
        }
    }
    // Is a strip of beach free, with Pad to spare on every side?
    bool Free(const FMark& Spot,double Long,double Deep,double Pad) const
    {
        // Bins go by centres, so look far enough to meet the widest boulder.
        const double Reach=FVector2D(Long,Deep).Size()+Pad+900.;
        const FVector2D Way(-Spot.In.Y,Spot.In.X);
        for(int J=Bin(Spot.At.Y-Reach);J<=Bin(Spot.At.Y+Reach);++J)
            for(int I=Bin(Spot.At.X-Reach);I<=Bin(Spot.At.X+Reach);++I)
                for(int K=Head[I+Side*J];K!=INDEX_NONE;K=Next[K])
                {
                    const FVector2D Gap=FVector2D(Blocks[K].Center)-Spot.At;
                    const FVector2D Over(FMath::Max(FMath::Abs(Gap|Spot.In)-Deep,0.),FMath::Max(FMath::Abs(Gap|Way)-Long,0.));
                    if(Over.SizeSquared()<FMath::Square(Pad+Blocks[K].Extent.Size2D()))return false;
                }
        return true;
    }
};

// The surveyor. Long and Deep are half sizes along and across the beach, and
// Level is the height above the sea at the middle of a scene.
struct FSurveyor
{
    struct FClaim {FVector2D At; double Reach;};
    FNightLandscape& Site;
    const FCoast Coast;
    const FSnags Snags;
    TArray<FClaim> Claims;
    explicit FSurveyor(FNightLandscape& In):Site(In),Snags(In.Obstacles){}

    bool Fits(int K,double Level,double Long,double Deep,FMark& Spot) const
    {
        const int Wing=FMath::CeilToInt(Long/FCoast::Pace);
        FVector2D In=FVector2D::ZeroVector;
        for(int J=-Wing;J<=Wing;++J)In+=Coast[K+J].In;
        In.Normalize();
        // A sharp point or a narrow creek has no straight beach to offer.
        if((Coast[K-Wing].In|In)<.87 || (Coast[K+Wing].In|In)<.87)return false;
        Spot={Coast[K].At,In};
        double Climb=0.;
        for(;Climb<1500. && NightReach::Height(Spot.At.X,Spot.At.Y)<Level;Climb+=30.)Spot.At+=In*30.;
        const double Reach=FVector2D(Long,Deep).Size();
        if(Climb>=1500. || Site.RoadDistance(Spot.At)<Reach+760. || NightReach::Clearance(Spot.At)<Reach+700.)return false;
        for(const FClaim& Claim:Claims)
            if(FVector2D::DistSquared(Claim.At,Spot.At)<FMath::Square(Claim.Reach+Reach+2200.))return false;
        for(const V& Cache:Site.Caches)
            if(FVector2D::DistSquared(FVector2D(Cache),Spot.At)<FMath::Square(Reach+1500.))return false;
        // The sand has to be the even slope that the scenes were composed on.
        for(int I=-1;I<=1;++I)for(int J=-2;J<=2;++J)
        {
            const FVector2D P=Spot.At+In*(I*Deep)+FVector2D(-In.Y,In.X)*(.5*J*Long);
            if(FMath::Abs(NightReach::Height(P.X,P.Y)-Level-.08*I*Deep)>40.)return false;
        }
        return Snags.Free(Spot,Long,Deep,230.);
    }
    // The closest good beach within 300 m either way, or none at all.
    bool Find(FVector2D Near,double Level,double Long,double Deep,FMark& Spot)
    {
        const int Home=Coast.Nearest(Near);
        for(int Step=0;Step<=150;++Step)
        {
            if(!Fits(Home+(Step%2?1:-1)*((Step+1)/2),Level,Long,Deep,Spot))continue;
            Claims.Add({Spot.At,FVector2D(Long,Deep).Size()});
            return true;
        }
        return false;
    }
};

// One scene on its own patch of sand. Local +X climbs inland, +Y follows the
// tide line and the origin is on the ground.
struct FPlot
{
    FNightBuild Kit;
    const FClimate Air;
    const FNature Tone;
    FRandomStream Brush;
    const bool Drawn=FApp::CanEverRender();
    FPlot(FNightLandscape& Site,const FMark& Spot,int Seed)
        :Kit(Site,V(Spot.At,NightReach::Height(Spot.At.X,Spot.At.Y)),atan2(Spot.In.Y,Spot.In.X))
        ,Air(NightReach::Climate(Spot.At)),Tone(Air),Brush(Seed){}

    double Sand(double X,double Y) const
    {
        const V P=Kit.At(V(X,Y,0));
        return NightReach::Height(P.X,P.Y)-Kit.Origin.Z;
    }
    V On(double X,double Y,double Above=0.) const {return V(X,Y,Sand(X,Y)+Above);}
    // Lies flat on the slope at a point, turned by Yaw.
    FQuat Lie(double X,double Y,double Yaw=0.) const
    {
        constexpr double D=55.;
        const V N(Sand(X-D,Y)-Sand(X+D,Y),Sand(X,Y-D)-Sand(X,Y+D),2.*D);
        return FQuat::FindBetweenNormals(V::UpVector,N.GetSafeNormal())*Swing(Yaw);
    }
    V Breath() const {return Kit.Heading.UnrotateVector(Downwind);}
    // The way the key light of ANightIsland::Atmosphere falls on this beach.
    V Sunlight() const {return Kit.Heading.UnrotateVector(FRotator(-35,141,0).Vector());}
    double Vary(double Lo,double Hi){return FMath::Lerp(Lo,Hi,double(Brush.FRand()));}

    // The painted ground under one point, for anything that has to fade into it.
    C Ground(double X,double Y) const
    {
        C Dirt=NightReach::Climate(FVector2D(Kit.At(V(X,Y,0)))).Paint;
        Dirt.A=0.f;
        return Dirt;
    }
    // The tide leaves nothing on top of a story. A scene marks its subjects
    // before the wrack is laid, and Room is the way to the nearest of them.
    void Hush(double X,double Y,double R){Quiet.Add(V(X,Y,R));}
    double Room(double X,double Y) const
    {
        double Least=1.e9;
        for(const V& Ring:Quiet)Least=FMath::Min(Least,FVector2D(X-Ring.X,Y-Ring.Y).Size()-Ring.Z);
        return Least;
    }
    TArray<V> Quiet;

    FPen Pen(int Id,V Foot=V::ZeroVector,FQuat Q=FQuat::Identity){return {Kit.Art(Id),Kit.At(Foot),Kit.Turn(Q)};}
    // A panel's cloth is only drawn beside some solid art of its own.
    FPen Silk(int Id,V Foot=V::ZeroVector,FQuat Q=FQuat::Identity){return {Kit.Ribbon(Id),Kit.At(Foot),Kit.Turn(Q)};}
    // A collider along a pole, rib or plank.
    void Brace(int Id,V From,V To,double Wide,double Deep)
    {
        const V Span=To-From;
        Kit.Block(Id,(From+To)*.5,V(Span.Size()*.5,Wide,Deep),FRotationMatrix::MakeFromXZ(Span,V::UpVector).ToQuat());
    }
};

static double Key(std::initializer_list<double> Stops,double T)
{
    const double* Stop=Stops.begin();
    const int Last=int(Stops.size())-1;
    const double S=FMath::Clamp(T,0.,1.)*Last;
    const int K=FMath::Min(int(S),Last-1);
    return FMath::Lerp(Stop[K],Stop[K+1],S-K);
}

// A wave-worn stone, sunk by two fifths. Its corners are uneven and its flat
// crown leans to one side, so no two of them read as the same egg. Size is
// half its width and its height over the sand. Any shinier, and the engraver takes
// the orange rock of the dunes for oiled timber. 49 triangles.
static void Stone(const FPen& Pen,V Size,double Phase,C Low,C High,float Rough=.9f)
{
    constexpr int Sides=7;
    constexpr double Ring[][2]={{.8,-.42},{1.,.03},{.91,.55},{.6,.9},{0.,.95}};
    Skin(Pen,Sides,4,true,
        [&](int I,int J)
        {
            const double A=Tau*(I+.3*sin(4.4*I+Phase)+.36*(J%2))/Sides;
            const double Worn=Ring[J][0]*(1.+.13*sin(2.7*I+Phase)+.08*sin(5.1*I+2.3*J+Phase));
            const double Lean=J==4?0.:J>1?.17*cos(A-1.9*Phase):.1*sin(3.3*I+Phase);
            return V(Size.X*Worn*cos(A),Size.Y*Worn*sin(A),Size.Z*(Ring[J][1]+Lean));
        },
        [&](int I,int J){return FPaint(Shade(Mix(Low,High,J/3.),.93+.07*sin(3.1*I+Phase)),Rough);},true);
}
// A pebble, cheap enough to lie about in numbers. 18 triangles.
static void Pebble(const FPen& Pen,double R,double Phase,C Low,C High,float Rough=.8f)
{
    Skin(Pen,6,2,true,
        [&](int I,int J)
        {
            const double A=Tau*(I+.3*sin(3.7*I+Phase))/6.,Worn=R*(J?J==1?.7:0.:1.+.12*sin(2.3*I+Phase));
            return V(1.15*Worn*cos(A),.82*Worn*sin(A),R*(J?J==1?.4+.07*cos(A-Phase):.46:-.3));
        },
        [&](int,int J){return FPaint(J?High:Low,Rough);},true);
}
static void Crystal(const FPen& Pen,double R,double Tall,C Low,C High)
{
    Turned(Pen,{{.72*R,-.2*Tall,FPaint(Low,.24f)},{R,.2*Tall,FPaint(Mix(Low,High,.4),.18f)},
        {.84*R,.72*Tall,FPaint(High,.13f)},{0.,Tall,FPaint(High,.1f)}},6,true);
}
// A ribbed fan with its hinge at the origin, opening along +X. Every rib ends in a round
// lobe with a groove on either side, and two ears square off the hinge. 5*Ribs triangles.
static void Scallop(const FPen& Pen,double R,C Heart,C Lip,int Ribs=5)
{
    TArray<FKnot,TInlineAllocator<32>> Knots;
    TArray<int,TInlineAllocator<96>> Corners;
    // U runs from 1 on one side of the fan to -1 on the other.
    auto Put=[&](double U,double Far,double Up,C Dyed){Knots.Add({Ray(1.25*U,R*Far,R*Up),FPaint(Dyed,.5f)});};
    const C Ear=Mix(Heart,Lip,.35);
    Put(0.,0.,.1,Heart);
    Put(1.19,.36,.07,Ear);
    for(int K=0;K<Ribs;++K)
    {
        // The ribs rise out of the hinge together, highest in the middle of the shell.
        const double U=1.16-2.32*(K+.5)/Ribs;
        Put(U,.45,.41-.09*U*U,Mix(Heart,Lip,K%2?.62:.15));
    }
    Put(-1.19,.36,.07,Ear);
    for(int I=0;I<=3*Ribs;++I)
    {
        // The rim draws in towards the ears, and every third point of it lies in a groove.
        const double U=1.-I/(1.5*Ribs),Far=1.05-.16*U*U*U*U;
        if(I%3)Put(U,Far,0.,Lip);
        else Put(U,Far-.17/Ribs,-.022,Shade(Lip,.72));
    }
    for(int K=0;K<=Ribs;++K)Corners.Append({0,K+1,K+2});
    for(int K=0;K<Ribs;++K)
    {
        const int Rib=K+2,Groove=Ribs+3+3*K;
        if(K)Corners.Append({Rib-1,Groove,Rib});
        for(int I=Groove;I<Groove+3;++I)Corners.Append({Rib,I,I+1});
    }
    Weld(Pen,Knots,Corners);
}
// The same fan for a shell worth stopping at. Its ribs are round and the lip
// follows them, two ears flank the hinge and every summer has left a band.
// 28*Ribs+8 triangles.
static void Cockle(const FPen& Pen,double R,C Heart,C Lip,int Ribs=8)
{
    constexpr int Rows=4;
    // Three columns carry a rib round from one groove to the next. This is how far the
    // groove and each of them stand out.
    constexpr double Round[]={0.,.78,1.,.78};
    Skin(Pen,4*Ribs,Rows,false,
        [&](int I,int J)
        {
            constexpr double Beside[]={0.,.22,.5,.78};
            const double S=double(J)/Rows,A=(.5-(I/4+Beside[I%4])/Ribs)*2.3,Rib=Round[I%4],Out=R*S*(1.+.06*Rib*S);
            return V(Out*cos(A),Out*sin(A),R*(.1-.13*S+.33*sin(PI*S)+.06*Rib*S*(1.5-S)));
        },
        [&](int I,int J)
        {
            const double S=double(J)/Rows;
            return FPaint(Shade(Mix(Heart,Lip,.1+.9*S*S),(.76+.3*Round[I%4])*(J==2?.88:1.)),.42f);
        });
    Skin(Pen,4,1,false,
        [&](int I,int J)
        {
            const double Aside=1.-.5*I;
            return R*V(J?.19-.05*FMath::Abs(Aside):-.06,(J?.4:.46)*Aside,.1+(I%2?.035:0.));
        },
        [&](int I,int J){return FPaint(Shade(Mix(Heart,Lip,.35+.4*J),I%2?1.04:.9),.42f);});
}
static void Star(const FPen& Pen,double R,C Core,C Edge)
{
    Skin(Pen,10,1,true,
        [&](int I,int J){return J?V(0,0,.25*R):Ray(Tau*I/10.,I%2?.38*R:R,I%2?.04*R:-.02*R);},
        [&](int I,int J){return FPaint(J?Core:I%2?Mix(Core,Edge,.4):Edge,.74f);});
}
// One worth stooping for. Its arms are round, none of them lies quite straight, and a
// pale ridge runs down the back of each. 30 triangles.
static void Starfish(const FPen& Pen,double R,C Core,C Edge)
{
    Skin(Pen,10,2,true,
        [&](int I,int J)
        {
            const double A=Tau*I/10.+(I%2?0.:.12*sin(2.3*I+R));
            if(J==2)return V(0,0,.27*R);
            return J?Ray(A,(I%2?.27:.6)*R,(I%2?.2:.17)*R):Ray(A,(I%2?.4:1.)*R,-.03*R);
        },
        [&](int I,int J)
        {
            if(J==2)return FPaint(Shade(Core,1.1),.74f);
            if(I%2)return FPaint(Shade(Core,J?.86:.7),.74f);
            return FPaint(J?Mix(Core,Edge,.55):Edge,.74f);
        });
}
// A coiled shell on its lip, with the spire along +Z. One strip is wound from the lip to
// the tip and every turn is smaller by Shrink, so a whorl is round from seam to seam and
// creased where it meets the next. Below the lip it closes in a Tail, beside a hollow mouth
// that looks along +Y. Coat takes how far up its whorl a point is and how far along the
// strip. 2*Steps*(Cross*(Turns-1)+1)+2*Cross+2 triangles.
template<class FCoat>
static void Spire(const FPen& Pen,double Wide,double Tall,double Tail,double Shrink,int Turns,int Steps,int Cross,const FCoat& Coat,FPaint Throat)
{
    const double Rest=.8*pow(Shrink,Turns);
    const int Last=Steps*(Turns-1);
    auto Seam=[&](int J)
    {
        const double S=(pow(Shrink,double(J)/Steps)-Rest)/(1.-Rest);
        return FVector2D(Wide*S,Tall*(1.-S));
    };
    // I is 0 in the tail, 1 on the lower seam and Cross+1 on the upper one. The last turn is
    // a plain cone, since nobody could see it bulge.
    auto Wall=[&](int I,int J)
    {
        FVector2D At=Seam(J);
        if(!I && J<Steps)At=FVector2D(0.,-Tail);
        if(I>1 && J>Last)At=FVector2D(0.,Tall);
        else if(I>1)
        {
            const FVector2D Span=Seam(J+Steps)-At;
            const double U=double(I-1)/Cross;
            At+=Span*U+FVector2D(Span.Y,-Span.X)*(.25*sin(PI*U));
        }
        return Ray(-Tau*J/Steps,At.X,At.Y);
    };
    // The first turn has no seam below it, only its own belly.
    auto Dyed=[&](int I,int J)
    {
        return FPaint(Coat(I<2 && J<Steps?.5:FMath::Max(0,I-1)/double(Cross),double(J)/(Steps*Turns)));
    };
    Skin(Pen,Cross+1,Steps*Turns,false,Wall,Dyed);
    // Round the mouth from the tail, up the last whorl and down over the lip.
    auto Rim=[&](int I){return I?Cross+2-I:0;};
    const V Deep(.5*Wide,-.34*Wide,.4*Seam(Steps).Y);
    Skin(Pen,Cross+2,1,true,[&](int I,int J){return J?Deep:Wall(Rim(I),0);},[&](int I,int J){return J?Throat:Dyed(Rim(I),0);});
}
// A whelk on its side, with the spire along +X and its mouth to the sky. 96 triangles, for
// a find no longer than a hand.
static void Whelk(const FPen& Pen,double R,C Skin0,C Skin1)
{
    Spire(Pen.Set(Lift(.8*R),Nod(.25*Tau)*Swing(.25*Tau-.5)),.9*R,1.6*R,.75*R,.55,3,9,2,
        [&](double U,double T){return FPaint(Shade(Mix(Skin1,Skin0,.5+.5*sin(26.*T)),.72+.34*sin(PI*U)),.42f);},FPaint(Shade(Skin1,.45),.42f));
}
// One blade for the breeze. UV0.X carries the sway, none of it at the root.
static void Blade(const FPen& Pen,V Root,double Yaw,double Tall,double Wide,double Spill,C Low,C High,double Flex,int Rows=3)
{
    const V Way=Ray(Yaw),Side=Ray(Yaw+Tau*.25);
    Skin(Pen,1,Rows,false,
        [&](int I,int J)
        {
            const double T=double(J)/Rows,Half=J==Rows?0.:Wide*(.55+1.2*T-1.3*T*T);
            return Root+Way*(Spill*Tall*T*T)+Lift(Tall*T*(1.-.32*T*Spill))+Side*((I?Half:-Half)+.09*Tall*sin(5.*T+Yaw));
        },
        [&](int,int J){const double T=double(J)/Rows;return FPaint(Mix(Low,High,T),float(Flex*T*T));});
}
// Sea grass in a loose clump. A trace of glow stands in for the light that
// comes through a wet leaf, or its far side would turn black.
static void Sprig(FPlot& P,int Id,V Root,double Tall,int Blades,const FNature& N,double Flex)
{
    const FPen Cloth=P.Silk(Id);
    for(int K=0;K<Blades;++K)
    {
        const double A=K*2.39996+Root.Y,High=Tall*P.Vary(.5,1.15),Spill=P.Vary(.3,.95),Dry=P.Vary(0.,.4);
        C Low=Mix(N.Weed,N.Tip,.3),Top=Mix(N.Tip,N.Shell,Dry);
        Low.A=Top.A=.03f;
        Blade(Cloth,Root+Ray(A,.1*Tall),A,High,.07*Tall,Spill,Low,Top,Flex);
    }
}
// A low swell of sand, or with hardly any height a stain on it. The rim takes
// the colour of the ground and dips under it, so no edge shows. 33 triangles.
static void Swell(FPlot& P,int Id,double X,double Y,double Long,double Wide,double Yaw,double Tall,C Heart,float Rough=.92f)
{
    constexpr int Sides=11;
    auto Spot=[&](int I,int J)
    {
        const double A=Tau*I/Sides,Far=J?J==1?.56:0.:1.+.15*sin(2.*A+X)+.1*sin(3.*A+Y);
        const V Off=Swing(Yaw).RotateVector(V(Long*Far*cos(A),Wide*Far*sin(A),0));
        return P.On(X+Off.X,Y+Off.Y,J?J==1?FMath::Lerp(1.2,Tall,.62):Tall:-1.6);
    };
    Skin(P.Pen(Id),Sides,2,true,Spot,
        [&](int I,int J)
        {
            const V Here=Spot(I,J);
            return FPaint(Mix(P.Ground(Here.X,Here.Y),Heart,J?J==1?.8:1.:0.),Rough);
        });
}
// A paper lantern, joined like the ones in the harbour. A turned collar closes either end,
// a gilt hoop covers each crease, and the paper is one skin that glows brightest round its
// belly. It stands on the lower collar. One that is Hung can be seen from below, so there
// that collar is closed as well and has a gilt drop, and a knob takes the cord. 17 triangles
// a side, with one more and 36 besides for a lantern that hangs.
static void Paper(const FPen& Pen,double R,C Glow,bool Hung=false)
{
    const int Sides=FMath::CeilToInt(3.4*sqrt(R));
    const FPaint Collar(Plum.Color,.44f,.45f),Lit(Glow,.5f),Seam(Shade(Glow,.62),.5f);
    C Warm=Mix(Glow,Cream.Color,.3);
    Warm.A=Glow.A;
    Glazed(Pen,{{.46*R,0.,Collar},{.5*R,.12*R,Collar},{.5*R,.12*R,Seam},{.84*R,.4*R,Lit},{R,.93*R,FPaint(Warm,.5f)},{.84*R,1.46*R,Lit},
        {.5*R,1.74*R,Seam},{.5*R,1.74*R,Collar},{.36*R,1.89*R,Collar},{0.,1.93*R,Collar}},Sides);
    Wire(Pen,FVector2D(.824,.348)*R,FVector2D(.882,.434)*R,Sides,Brass);
    Wire(Pen,FVector2D(.882,1.426)*R,FVector2D(.824,1.512)*R,Sides,Brass);
    if(!Hung)return;
    Glazed(Pen,{{0.,-.02*R,Collar},{.46*R,0.,Collar}},Sides);
    Glazed(Pen.Set(V::ZeroVector,Nod(.5*Tau)),{{.06*R,-.04*R,Brass},{.125*R,.28*R,Brass},{0.,.46*R,Brass}},6);
    Glazed(Pen,{{.08*R,1.9*R,Brass},{.13*R,2.*R,Brass},{0.,2.1*R,Brass}},6);
}
// A tea bowl on an unglazed foot, with a painted lip. Its wall swells evenly from one to
// the other, and it is cut as finely as the next whatever its size. 14 triangles a side.
// One that is Nested has another standing in it, shows no more than its rim and takes 8.
static void Cup(const FPen& Pen,double R,FPaint Glaze,FPaint Band,bool Nested=false)
{
    const int Sides=FMath::CeilToInt(3.6*sqrt(R));
    if(Nested)
        Glazed(Pen,{{.73*R,.25*R,Glaze},{.91*R,.46*R,Glaze},{R,.72*R,Glaze},{R,.72*R,Band},{.975*R,.82*R,Band},{.975*R,.82*R,Chalk},{.6*R,.3*R,Chalk}},Sides);
    else Glazed(Pen,{{0.,.05*R,Chalk},{.41*R,0.,Chalk},{.45*R,.12*R,Chalk},{.45*R,.12*R,Glaze},{.73*R,.25*R,Glaze},{.91*R,.46*R,Glaze},{R,.72*R,Glaze},
        {R,.72*R,Band},{.975*R,.82*R,Band},{.975*R,.82*R,Chalk},{.6*R,.3*R,Chalk},{0.,.16*R,Chalk}},Sides);
}

// Gulls look along +X. This one stands at the origin, for a perch at eye level. It is
// one skin from rump to brow, and the dark tips of its folded wings cross over the
// tail. 698 triangles.
static void Perched(const FPen& Pen,double S,C Back)
{
    // Ahead, up, then half its breadth and half its depth.
    constexpr double Hoops[][4]={{-19,15.4,0,0},{-16,15.2,2.6,2.4},{-11,15,5.2,5},{-5,15.4,7.2,7.1},{1,16.4,8.2,8.2},{6,18.6,7.7,8},{9.4,22,6.2,6.6},
        {11,25.4,4.8,5},{11.9,28.6,4.4,4.7},{13.2,31,4.8,4.8},{15.6,32.2,4.2,4.1},{17.9,32,2.4,2.5},{19,31.6,0,0}};
    Oval(Pen,12,10,[&](int J){return V(Hoops[J][0],0,Hoops[J][1])*S;},[&](int J){return FVector2D(Hoops[J][2],Hoops[J][3])*S;},
        [&](int I,int J)
        {
            // The mantle joins the wings across its back.
            if(I>5 && J>1 && J<6)return FPaint(Back,.7f);
            return FPaint(Shade(Chalk.Color,I>0 && I<5?.92:1.),Chalk.Rough);
        });
    Oval(Pen,3,6,
        [&](int J){constexpr double Reach[]={-13,-21,-28,-28.6},Up[]={15.2,14.9,14.2,14.1};return V(Reach[J],0,Up[J])*S;},
        [&](int J){constexpr double Wide[]={3,3.9,4.8,0},Deep[]={1.6,.9,.5,0};return FVector2D(Wide[J],Deep[J])*S;},
        [&](int I,int){return FPaint(Shade(Chalk.Color,I%2?.94:1.),Chalk.Rough);});
    // The bill is deep before its hook, with a dark line where it opens. Ahead,
    // the middle, half its breadth, then how far it stands above and below.
    constexpr double Bill[][5]={{17.2,31.6,1.9,1.7,1.8},{20.2,31.3,1.5,1.5,1.6},{22.8,30.9,1.1,1.3,1.6},{24.7,30.1,.7,1,.8},{25.3,29.1,0,0,0}};
    Skin(Pen,8,4,true,
        [&](int I,int J)
        {
            const double A=Tau*I/8.,Up=sin(A);
            return V(Bill[J][0],Bill[J][2]*cos(A),Bill[J][1]+Bill[J][Up>0.?3:4]*Up)*S;
        },
        [&](int I,int J){return FPaint(Shade(Beak.Color,I%4?1.-.05*J:.72),Beak.Rough);});
    const FPaint Wet(Soot.Color,.25f);
    // Half the breadth of a folded wing and half its depth, from the shoulder to the tip.
    auto Thin=[](double T){return Key({0.,1.6,2.1,2.2,2.,1.6,1.2,.8,0.},T);};
    auto Tall=[](double T){return Key({0.,3.8,5.6,6.2,5.8,4.6,3.2,1.9,0.},T);};
    // Three dark feathers reach over the tail, and three grey ones with pale tips lie on
    // their roots like slates. Where each starts and ends along the wing, how high on it,
    // half its breadth and how far it stands off.
    constexpr double Quills[][6]={{.58,1.,-.6,-.3,1.15,.25},{.56,.94,.5,.7,1.15,.6},{.54,.87,1.6,1.7,1.15,.95},
        {.3,.66,-3.4,-2.3,1.9,.35},{.3,.7,0.,.1,2.1,.8},{.28,.73,3.2,2.2,1.9,1.25}};
    for(double Side:{-1.,1.})
    {
        const V Folded[]={V(8.5,6.2*Side,20.4),V(2,8.1*Side,18.4),V(-8,7.2*Side,17),V(-19,4.2*Side,16.7),V(-31,-1.2*Side,16.9+.7*Side)};
        Oval(Pen,8,7,[&](int J){return Through(Folded,J/8.)*S;},[&](int J){return FVector2D(Thin(J/8.),Tall(J/8.))*S;},
            [&](int I,int J)
            {
                const C Coverts=Shade(Mix(Back,Chalk.Color,sin(Tau*I/7.)>.5?.3:0.),I%2?.95:1.05);
                return FPaint(Mix(Coverts,Soot.Color,(J/8.-.62)/.2),.7f);
            });
        for(int K=0;K<6;++K)Skin(Pen,2,3,false,
            [&](int I,int J)
            {
                // Each grows out of the wing, is broadest halfway and ends in a round tip,
                // with its shaft a little proud of the web.
                constexpr double Stops[]={0.,.55,.9,1.},Full[]={.7,1.,.78,0.};
                const double* Quill=Quills[K];
                const double T=FMath::Lerp(Quill[0],Quill[1],Stops[J]),Up=FMath::Lerp(Quill[2],Quill[3],Stops[J])+Side*(1.-I)*Quill[4]*Full[J];
                const double Bulge=Thin(T)*sqrt(FMath::Max(0.,1.-FMath::Square(Up/FMath::Max(.1,Tall(T)))));
                const double Off=J?Quill[5]*(J==1?.7:1.)+(I==1 && J<3?.22:0.):-.35;
                const V Out=((Through(Folded,T+.02)-Through(Folded,T-.02))^V::UpVector).GetSafeNormal()*Side;
                return (Through(Folded,T)+Out*(Bulge+Off)+Lift(Up))*S;
            },
            [&](int I,int J)
            {
                const C Web=J==3?Chalk.Color:K<3?Soot.Color:J==2?Mix(Back,Chalk.Color,.7):Back;
                return FPaint(Shade(Web,I==1?1.08:.92),.7f);
            });
        Turned(Pen.Set(V(15.9,3.75*Side,33)*S,FQuat::FindBetweenNormals(V::UpVector,V(.3,.92*Side,.25).GetSafeNormal())),
            {{1.05*S,-.3*S,Wet},{.8*S,.5*S,Wet},{0.,.85*S,Wet}},8);
        // Both ends of a leg are out of sight, in the belly and in whatever it stands on.
        Sweep(Pen,1,5,[&](double T){return (T<1.?V(1.2,3.2*Side,-.4):V(-.4,3.*Side,10.5))*S;},[&](double){return .62*S;},[&](double){return Beak;});
        // Three toes with a web between them.
        Skin(Pen,4,1,false,
            [&](int I,int J){return (J?V(I%2?4.6:6.6-.6*FMath::Abs(I-2),3.2*Side+3.1*(1.-.5*I),.7):V(.2,3.2*Side,1.8))*S;},
            [&](int I,int){return FPaint(Shade(Beak.Color,I%2?.84:1.),Beak.Rough);});
    }
}
// The same bird on the wing, for a pair that hangs low over a visitor. It is drawn in
// cloth, and the breeze lifts it a little and works the tips of its wings a little more.
// 165 triangles.
static void Soaring(const FPen& Pen,double S,C Back)
{
    constexpr float Bob=.16f;
    constexpr double Hoops[][4]={{-21,1.2,1.2,1},{-15,.8,3.8,3},{-7,.4,5.6,4.8},{2,.3,5.9,5.3},{9,.9,4.9,4.6},{14,1.9,3.9,4},{18.4,2.2,3.2,3.3},{20.6,1.8,1.3,1.3},{25.5,.6,0,0}};
    Oval(Pen,8,7,[&](int J){return V(Hoops[J][0],0,Hoops[J][1])*S;},[&](int J){return FVector2D(Hoops[J][2],Hoops[J][3])*S;},
        [&](int I,int J){return FPaint(J>6?Beak.Color:I>3 && J>0 && J<5?Back:Shade(Chalk.Color,I>0 && I<4?.92:1.),Bob);});
    Skin(Pen,4,1,false,
        [&](int I,int J){const double Off=.5*I-1.;return (J?V(-29.+2.*FMath::Abs(Off),7.6*Off,.8):V(-18,2.4*Off,1))*S;},
        [&](int I,int){return FPaint(Shade(Chalk.Color,I%2?.94:1.),Bob);});
    for(double Side:{-1.,1.})
    {
        // Front edge, crest and back edge, laid so that both wings show their top.
        constexpr double Stops[]={0,.14,.3,.46,.62,.78,.91,1},Chord[]={15,14.6,13.6,12,9.4,6.2,3,0};
        auto Line=[&](int I){return Side>0.?2-I:I;};
        Skin(Pen,2,7,false,
            [&](int I,int J)
            {
                const int K=Line(I);
                const double T=Stops[J],Deep=Chord[J],Wrist=3.*exp(-FMath::Square((T-.42)/.2));
                return V(9.-6.*T-13.*T*T+Wrist-Deep*(K==1?.36:.5*K),Side*(3.+62.*T),3.+15.*sin(2.4*T)+Deep*(K==1?.1:-.025*K))*S;
            },
            [&](int I,int J)
            {
                const int K=Line(I);
                const double T=Stops[J];
                return FPaint(Mix(Mix(Back,Chalk.Color,K==2?.7:K?0.:.3),Soot.Color,(T-.7)/.16),Bob+.35f*float(T*T));
            });
    }
}
// A hermit crab that moved into the good porcelain. It scuttles along +X, and one of
// its claws is a good deal larger than the other. 218 triangles and its cup.
static void Hermit(const FPen& Pen,double S,FPaint Hide,FPaint Glaze)
{
    const FPaint Pale(Mix(Hide.Color,Chalk.Color,.45),Hide.Rough),Wet(Soot.Color,.25f);
    Cup(Pen.Set(V(-9,0,14)*S,Nod(2.)),9.5*S,Glaze,Brass);
    // Out of the dark of the cup as far as the brow, pale underneath.
    Oval(Pen,4,8,
        [&](int J){constexpr double Ahead[]={-6,-1,4,8,9.4},Up[]={9.5,8,6.6,5.8,5.6};return V(Ahead[J],0,Up[J])*S;},
        [&](int J){constexpr double Wide[]={4.8,6.2,6.2,4.2,0},Deep[]={4.4,4.9,4.4,2.9,0};return FVector2D(Wide[J],Deep[J])*S;},
        [&](int I,int){return I>0 && I<4?Pale:Hide;});
    for(double Side:{-1.,1.})
    {
        // Every leg goes up to its knee before it comes down to a point.
        for(int K=0;K<3;++K)
        {
            const V Step[]={V(3.-3.*K,Side*4.,6.5)*S,V(6.4-6.*K,Side*10.,8.6)*S,V(7.6-7.4*K,Side*14.,-.7)*S};
            Sweep(Pen,2,3,[&](double T){return Step[FMath::RoundToInt(2.*T)];},[&](double T){return T<1.?(1.3-.4*T)*S:0.;},[&](double T){return T<1.?Hide:Pale;});
        }
        const double Big=S*(Side>0.?1.2:.86);
        const V Wrist=V(5.5,Side*4.6,6)*S;
        Oval(Pen,4,5,
            [&](int J){constexpr double Ahead[]={0,3.6,7.4,11,14},Aside[]={0,2.2,2.6,1.2,-.8},Up[]={0,-.6,-1.1,-1.6,-1.8};return Wrist+V(Ahead[J],Side*Aside[J],Up[J])*Big;},
            [&](int J){constexpr double Wide[]={1.3,2.1,2.7,1.6,0},Deep[]={1.3,2.5,3.5,1.7,0};return FVector2D(Wide[J],Deep[J])*Big;},
            [&](int,int J){return J>2?Pale:Hide;});
        Sweep(Pen,1,3,[&](double T){return Wrist+V(7.6+5.6*T,Side*(2.4-2.4*T),1.6-.2*T)*Big;},[&](double T){return T<1.?1.5*Big:0.;},[&](double T){return T<1.?Hide:Pale;});
        Sweep(Pen,1,3,[&](double T){return V(5.4+1.8*T,Side*(2.+.8*T),8.4+5.*T)*S;},[&](double){return .6*S;},[&](double){return Hide;});
        Turned(Pen.Set(V(7.3,Side*2.8,14.2)*S),{{0.,-1.4*S,Wet},{1.4*S,0.,Wet},{0.,1.4*S,Wet}},5);
    }
}

// A tide pool. Deep and Long are half sizes on its own axes.
struct FBasin
{
    double X,Y,Deep,Long,Yaw,Phase;
    // 1 is held by a ring of worn rocks, 0 by a bank of patted sand.
    double Rocky=1.;
    // The water's edge at an angle, or a point some way beyond it.
    FVector2D Edge(double A,double Out=0.) const
    {
        const double Worn=1.+.13*sin(2.*A+Phase)+.07*sin(3.*A+2.3*Phase)+.04*sin(5.*A-Phase);
        const double U=(Deep*Worn+Out)*cos(A),T=(Long*Worn+Out)*sin(A);
        return FVector2D(X+U*cos(Yaw)-T*sin(Yaw),Y+U*sin(Yaw)+T*cos(Yaw));
    }
    // Seven rocks of uneven size lean together round the water. This is 1 on
    // the shoulder of the largest and 0 in every gap where two of them meet.
    double Knob(double A) const
    {
        return FMath::Abs(sin(3.5*A+.8*sin(2.*A+Phase)+Phase))*(.72+.28*sin(3.*A+2.1*Phase));
    }
    // Height of the rim over the water.
    double Lip(double A) const {return 1.3+FMath::Lerp(1.4,9.5*Knob(A),Rocky);}
};
// A point on the rim, where things can sit without sinking into it. Rows run
// from the sunken toe over a bank of blown sand and the crest of the rocks
// down to the water. The foot spreads as far as the beach falls away, so a
// steep one gets a slope to lie on and never a wall.
static V Brink(const FPlot& P,const FBasin& B,double A,double Level,int Row=2,double Proud=1.)
{
    const FVector2D Brim=B.Edge(A);
    const double Knob=B.Rocky*B.Knob(A),Drop=FMath::Max(0.,Level-P.Sand(Brim.X,Brim.Y));
    const double Out[]={30.+14.*Knob+1.3*Drop,18.+14.*Knob+.36*Drop,9.+13.*Knob,1.+4.*Knob,-7.};
    const FVector2D E=B.Edge(A,Out[Row]);
    const double Sand=P.Sand(E.X,E.Y),Crest=Level+Proud*B.Lip(A);
    const double Rise[]={Sand-3.,FMath::Max(Sand+1.4,FMath::Lerp(Sand,Crest,.5)),FMath::Max(Sand+1.8,Crest),
        FMath::Max(Sand+1.6,Crest-.8-2.*Knob),Level-2.5};
    return V(E.X,E.Y,Rise[Row]);
}
// Still water, a finger above the highest sand on its edge. The bed deepens
// in paint and the rocks only stand proud where the beach falls away. Wrack
// keeps off it. Returns the height of the water. 286 triangles at 22 sides.
static double Pool(FPlot& P,int Id,const FBasin& B,const FNature& N,double Proud=1.,int Sides=22)
{
    double Level=P.Sand(B.X,B.Y);
    for(int I=0;I<Sides;++I)
    {
        const FVector2D E=B.Edge(Tau*I/Sides);
        Level=FMath::Max(Level,P.Sand(E.X,E.Y));
    }
    Level+=1.8;
    const V Reach=Ray(B.Yaw+.25*Tau,.55*B.Long);
    for(int K=-1;K<=1;++K)P.Hush(B.X+K*Reach.X,B.Y+K*Reach.Y,.9*B.Deep+64.);
    const FPen Pen=P.Pen(Id);
    const C Wet=Shade(N.Sand,.7);
    const C Water[]={Mix(N.Shallow,Wet,.3),N.Shallow,Mix(N.Shallow,N.Deep,.7),N.Deep};
    Skin(Pen,Sides,3,true,
        [&](int I,int J)
        {
            constexpr double Inset[]={1.03,.8,.44,0.};
            const FVector2D Heart(B.X,B.Y),E=Heart+(B.Edge(Tau*I/Sides)-Heart)*Inset[J];
            return V(E.X,E.Y,Level);
        },
        [&](int,int J){return FPaint(Water[J],.07f,.2f);});

    constexpr int Rows=4;
    TArray<V> Shape,Soft;
    TArray<FPaint> Coat;
    TArray<double> Stony;
    for(int J=0;J<=Rows;++J)for(int I=0;I<Sides;++I)
    {
        const double A=Tau*I/Sides,Knob=B.Knob(A);
        const V Ledge=Brink(P,B,A,Level,J,Proud);
        // Rock shows where the rim stands proud, sand where it does not. The
        // crowns are dry and pale, the gaps between them dark and the toe is
        // the very colour of the beach.
        const double Bare=B.Rocky*FMath::Clamp((Level+Proud*B.Lip(A)-P.Sand(Ledge.X,Ledge.Y))/9.,0.,1.);
        const C Dirt=P.Ground(Ledge.X,Ledge.Y),Gap=Shade(N.Rock,.7);
        const C Loose[]={Dirt,Dirt,Shade(Dirt,1.04),Shade(Dirt,.78),Shade(Dirt,.6)};
        const C Rock[]={Dirt,Mix(Gap,Dirt,.6-.35*Knob),Mix(Gap,N.Crest,1.5*Knob),Mix(Gap,N.Crest,.8*Knob),Shade(N.Rock,.55)};
        Shape.Add(Ledge);
        // Sand is too rough for the engraver to cut, and rock is too rough for timber.
        Coat.Add(FPaint(Mix(Loose[J],Rock[J],Bare),J==4?.3f:J && Bare>.3?.9f:.95f));
        Stony.Add(Bare);
        // The toe of the bank takes the light just as the beach around it does.
        Soft.Add(J?V::ZeroVector:P.Lie(Ledge.X,Ledge.Y).GetAxisZ());
    }
    // Rock keeps every facet that it broke along and sand has none, so the bank runs out
    // of the beach in one soft slope as far as the foot of the stones.
    auto Corner=[&](int I,int J){return I%Sides+Sides*J;};
    auto Facing=[&](int I,int J)
    {
        return (Shape[Corner(I+1,J+1)]-Shape[Corner(I,J)])^(Shape[Corner(I,J+1)]-Shape[Corner(I+1,J)]);
    };
    for(int J=0;J<Rows;++J)for(int I=0;I<Sides;++I)
    {
        const V Out=Facing(I,J);
        if(J)for(int K:{0,1})Soft[Corner(I+K,J)]+=Out;
        for(int K:{0,1})Soft[Corner(I+K,J+1)]+=Out;
    }
    for(int J=0;J<Rows;++J)for(int I=0;I<Sides;++I)
    {
        const V Facet=Facing(I,J).GetSafeNormal();
        const int First=Pen.M.P.Num();
        for(int K:{Corner(I,J),Corner(I+1,J),Corner(I+1,J+1),Corner(I,J+1)})
        {
            const V Light=FMath::Lerp(Soft[K].GetSafeNormal(),Facet,J?Stony[K]:0.).GetSafeNormal();
            Pen.M.Vertex(Pen.At(Shape[K]),Pen.Turn.RotateVector(Light),Coat[K]);
        }
        Pen.M.Tri(First,First+3,First+1);
        Pen.M.Tri(First+1,First+3,First+2);
    }
    return Level;
}
// Dry ground a little way past the foot of the bank.
static FVector2D Past(const FPlot& P,const FBasin& B,double A,double Level,double Gap)
{
    const FVector2D Toe(Brink(P,B,A,Level,0));
    return Toe+(Toe-FVector2D(B.X,B.Y)).GetSafeNormal()*Gap;
}
// A boulder that rolled up against the bank, deep enough to hide its foot.
static void Buttress(FPlot& P,int Id,const FBasin& B,double A,double Level,V Size,const FNature& N)
{
    Stone(P.Pen(Id,Brink(P,B,A,Level,1)-Lift(2.+.3*Size.Z),Swing(A)),Size,A,Mix(N.Rock,N.Sand,.25),N.Crest);
}
// A starfish. It keeps to the landward side, where the bank is low, and leans with it.
static void Basker(FPlot& P,int Id,const FBasin& B,double Aside,double Level,double R,const FNature& N)
{
    const double A=Aside-B.Yaw;
    const V Run=Brink(P,B,A+.1,Level,1)-Brink(P,B,A-.1,Level,1),Climb=Brink(P,B,A,Level,2)-Brink(P,B,A,Level,0);
    const FQuat Lean=FQuat::FindBetweenNormals(V::UpVector,(Run^Climb).GetSafeNormal());
    Starfish(P.Pen(Id,Brink(P,B,A,Level,1)+Lift(.6),Lean*Swing(5.*Aside)),R,N.Gem,N.Shell);
}
// A thin run of water from one pool to the next. It soaks into the sand on
// both sides, so its edge is a damp stain and not the rim of a ribbon.
static void Trickle(FPlot& P,int Id,FVector2D From,FVector2D To,double Wide,const FNature& N)
{
    constexpr int Rows=7;
    const FVector2D Way=(To-From).GetSafeNormal(),Side(Way.Y,-Way.X);
    auto Bed=[&](int I,int J)
    {
        constexpr double Out[]={-1.5,-.55,0.,.55,1.5};
        const double T=double(J)/Rows,Bend=1.1*Wide*sin(Tau*T);
        return From+(To-From)*T+Side*(Bend+Out[I]*Wide*(.5+.24*sin(9.*T+From.Y)));
    };
    Skin(P.Pen(Id),4,Rows,false,
        [&](int I,int J){const FVector2D At=Bed(I,J);return P.On(At.X,At.Y,I==2?2.4:I%4?1.7:-1.4);},
        [&](int I,int J)
        {
            const FVector2D At=Bed(I,J);
            const C Dirt=P.Ground(At.X,At.Y);
            if(I%4==0)return FPaint(Dirt,.9f);
            return FPaint(I==2?Mix(N.Shallow,N.Deep,.3):Mix(N.Shallow,Shade(Dirt,.66),.6),.1f,.15f);
        });
}
// One small find, sunk a little into the sand it lies on.
static void Find(FPlot& P,int Id,double X,double Y,double R,int Kind,const FNature& N)
{
    const FPen Pen=P.Pen(Id,P.On(X,Y,-.05*R),P.Lie(X,Y,P.Vary(0.,Tau)));
    switch(Kind)
    {
    case 0:Scallop(Pen,R,N.Shell,N.Lip);break;
    case 1:Star(Pen,1.15*R,N.Gem,Mix(N.Gem,N.Shell,.35));break;
    case 2:Whelk(Pen,.55*R,N.Shell,N.Lip);break;
    case 3:Pebble(Pen,.8*R,X+Y,N.Rock,N.Crest);break;
    case 5:
    {
        // A chip of lantern glass from the lost ship, ground smooth by now.
        constexpr uint32 Panes[]={0xffa53a,0xd9402f,0x2f9fc0,0x3fb58a};
        const C Pane=Tint(Panes[FMath::Abs(int(X+2.*Y))%4],.3f);
        Turned(Pen,{{.7*R,-.2*R,FPaint(Shade(Pane,.6),.16f)},{.95*R,.14*R,FPaint(Pane,.1f)},
            {.6*R,.42*R,FPaint(Mix(Pane,Chalk.Color,.3),.1f)},{0.,.46*R,FPaint(Mix(Pane,Chalk.Color,.3),.1f)}},6,true);
        break;
    }
    default:Scallop(Pen,.8*R,N.Lip,N.Shell,4);break;
    }
}

// One frond as the backwash left it. It bends through Turn on its way, frills
// along both edges and comes down from Over to the sand. Returns the middle of
// its spine. 14 triangles.
static FVector2D Frond(FPlot& P,int Id,FVector2D Root,double Yaw,double Turn,double Long,double Wide,double Over,C Low,C High)
{
    constexpr int Rows=4;
    auto Spine=[&](double T)
    {
        const double Bow=Yaw+.5*Turn*T;
        return Root+FVector2D(cos(Bow),sin(Bow))*(Long*T*(1.-FMath::Square(Turn*T)/24.));
    };
    Skin(P.Pen(Id),2,Rows,false,
        [&](int I,int J)
        {
            const double T=double(J)/Rows,End=Yaw+Turn*T,Half=J<Rows?Wide*(.46+T*(2.55-3.01*T)):0.;
            const FVector2D At=Spine(T)+FVector2D(-sin(End),cos(End))*((1.-I)*Half);
            return P.On(At.X,At.Y,FMath::Lerp(Over,2.,T)+Half*(I==1?.5:(J+I/2)%2?.42:0.));
        },
        [&](int I,int J)
        {
            const double T=double(J)/Rows;
            return FPaint(Mix(Low,High,I==1?.35+.6*T:.05+.5*T),.66f);
        });
    return Spine(.5);
}
// Growth torn off the reef and combed along the shore by the common wind. It
// is ribbon kelp, forked wrack or eelgrass that the sun has already dried.
static void Tuft(FPlot& P,int Id,double X,double Y,double Size,int Count,const FNature& N)
{
    const double Comb=atan2(P.Breath().Y<0.?-1.:1.,-.5)+P.Vary(-.45,.45),Kind=P.Vary(0.,1.);
    const bool Dry=Kind>.76,Forked=Kind>.46 && !Dry;
    const C Dusk=Mix(N.Weed,Tint(0x2c2231),.5);
    const C Low=Dry?Mix(Umber.Color,N.Weed,.35):Forked?Dusk:N.Weed;
    const C High=Dry?Mix(Straw.Color,N.Shell,.3):Forked?Mix(N.Weed,N.Tip,.35):N.Tip;
    const int Fronds=Dry?Count+2:Forked?FMath::Max(2,Count-1):Count;
    for(int K=0;K<Fronds;++K)
    {
        const double Fan=(K+.5)/Fronds-.5,Yaw=Comb+1.7*Fan+P.Vary(-.2,.2),Turn=(Fan<0.?-1.:1.)*P.Vary(.2,1.5);
        const double Long=Size*P.Vary(.6,1.15),Wide=Long*(Dry?.035:Forked?.06:.085),Over=2.+.35*K;
        const FVector2D Root(X+.08*Size*cos(Yaw),Y+.08*Size*sin(Yaw));
        const FVector2D Middle=Frond(P,Id,Root,Yaw,Turn,Long,Wide,Over,Low,High);
        if(!Forked)continue;
        for(double Side:{-1.,1.})Frond(P,Id,Middle,Yaw+.5*Turn+.65*Side,.5*Side,.42*Long,.8*Wide,Over+.2,Low,High);
    }
    // The strongest ones still hold the pebble they grew on.
    if(Size>52.)Pebble(P.Pen(Id,P.On(X,Y,-.5),P.Lie(X,Y,Comb)),.09*Size,X,Dusk,Mix(N.Rock,N.Crest,.6));
}
// A branch the tide has carried for a while. One end is under already.
static void Stick(FPlot& P,int Id,double X,double Y,double Yaw,double Long,double R)
{
    auto Knot=[&](int K)
    {
        const double S=(K/3.-.5)*Long,Off=.13*Long*sin(2.3*K+X);
        return P.On(X+S*cos(Yaw)-Off*sin(Yaw),Y+S*sin(Yaw)+Off*cos(Yaw),K<3?.45*R:-1.3*R);
    };
    const V Line[]={Knot(0),Knot(1),Knot(2),Knot(3)};
    Snag(P.Pen(Id),Line,R,.55*R,X+Y,Drift.Color,Bleached.Color,6,5);
    Turned(P.Pen(Id,(Line[0]+Line[1]*2.)/3.,Swing(Yaw+.8)*Nod(.95)),{{.6*R,0.,Drift},{.36*R,3.6*R,Bleached},{0.,3.4*R,Straw}},4);
}

// What the last high tide let go of. It thickens towards Focus, so the beach
// itself points at whatever washed up there, and it leaves every subject
// clear. Height is measured from the ground at the middle of the scene.
static void Wrack(FPlot& P,int Id,double From,double To,double Height,double Focus)
{
    const FNature& N=P.Tone;
    const int Rows=FMath::CeilToInt((To-From)/75.);
    TArray<V> Line;
    double X=0.;
    for(int J=0;J<=Rows;++J)
    {
        const double Y=FMath::Lerp(From,To,double(J)/Rows);
        // The beach can be twice as steep as a sand bar, or even reverse
        // across the mouth of the bay. A fixed gradient makes this contour
        // oscillate all the way across the scene. Follow the nearest branch
        // and limit its sideways travel to one row of actual ground.
        const double Previous=X;
        double Best=1.e12;
        auto Test=[&](double Candidate)
        {
            if(FMath::Abs(Candidate)>1400.)return;
            const double Error=FMath::Abs(P.Sand(Candidate,Y)-Height)+
                (J==0?.004:.017)*FMath::Abs(Candidate-Previous);
            if(Error<Best){Best=Error;X=Candidate;}
        };
        if(!J)
        {
            for(int K=-28;K<=28;++K)Test(50.*K);
        }
        else
        {
            for(int K=-5;K<=5;++K)Test(Previous+12.*K);
        }
        for(double Delta=J==0?20.:6.;Delta>.7;Delta*=.5)
        {
            const double Center=X;
            Test(Center-Delta);
            Test(Center+Delta);
        }
        if(J>0)X=FMath::Clamp(X,Previous-64.,Previous+64.);
        // Swept away wherever people walk down to the water.
        const FVector2D World(P.Kit.At(V(X,Y,0)));
        const bool Kept=P.Kit.Site.RoadDistance(World)>470.f && NightReach::Clearance(World)>200.f;
        const double Taper=1.-FMath::SmoothStep(10.,32.,FMath::Abs(P.Sand(X,Y)-Height));
        const double Close=Kept?Taper*(1.-.82*FMath::Min(1.,FMath::Abs(Y-Focus)/(.55*(To-From)))):0.;
#if !UE_BUILD_SHIPPING
        ensureMsgf(!J || FMath::Abs(X-Previous)<=64.01,TEXT("Discontinuous tide line at %.2f"),Y);
#endif
        Line.Add(V(X+26.*sin(Y/163.)+15.*sin(Y/61.),Y,Close*(.55+.45*sin(Y/97.+N.Gem.R*9.))));
    }
    // Every wave on its way out leaves a lobe of froth and drops what it was
    // carrying along that curve. Lobes overlap, skip a stretch and thin out
    // towards the ends, so nothing is ruled straight across a scene.
    auto Course=[&](double Along)
    {
        const double S=FMath::Clamp((Along-From)/(To-From),0.,1.)*Rows;
        const int K=FMath::Min(int(S),Rows-1);
        return FMath::Lerp(Line[K],Line[K+1],S-K);
    };
    const C Froth=Mix(Chalk.Color,N.Shallow,.18);
    double Next=From+P.Vary(0.,110.);
    while(Next<To-150.)
    {
        const double Start=Next,Chord=FMath::Min(P.Vary(150.,330.),To-Start),Bulge=Chord*P.Vary(.1,.19);
        Next+=Chord+P.Vary(-26.,120.);
        const double Much=Course(Start+.5*Chord).Z;
        if(Much<.05 || P.Vary(0.,1.)>.3+1.2*Much)continue;
        auto Lobe=[&](double U)
        {
            const V Knot=Course(Start+Chord*U);
            return FVector2D(Knot.X+Bulge*(4.*U*(1.-U)-.6),Knot.Y);
        };

        // Damp sand behind a thin broken line of froth. All of it fades into
        // the painted ground, and sinks away in front of a subject.
        const int Steps=FMath::CeilToInt(Chord/36.);
        const double Fizz=P.Vary(0.,Tau);
        auto Hem=[&](int I,int J)
        {
            constexpr double Out[]={-58.,-10.,-1.,7.};
            const double U=double(J)/Steps;
            const FVector2D At=Lobe(U);
            return FVector2D(At.X+Out[I]*(.3+.7*sin(PI*U))+(I?4.5*sin(13.*U+Fizz)+2.5*sin(29.*U+Fizz):0.),At.Y);
        };
        auto Show=[&](FVector2D At,int I,int J)
        {
            if(I%3==0 || J==0 || J==Steps)return 0.;
            return FMath::Min(1.,1.7*sin(PI*J/Steps))*FMath::Clamp(P.Room(At.X,At.Y)/45.,0.,1.);
        };
        Skin(P.Pen(Id),3,Steps,false,
            [&](int I,int J)
            {
                const FVector2D At=Hem(I,J);
                return P.On(At.X,At.Y,Show(At,I,J)>.02?I==1?1.3:1.8:-1.6);
            },
            [&](int I,int J)
            {
                const FVector2D At=Hem(I,J);
                const C Dirt=P.Ground(At.X,At.Y);
                const double Full=Show(At,I,J),Lace=FMath::Clamp(.45+.7*sin(5.3*J+Fizz),.08,1.);
                return FPaint(I==1?Mix(Dirt,Shade(Dirt,.68),Full):Mix(Dirt,Froth,.8*Lace*Full),I==1?.5f:.9f);
            });

        const int Tufts=1+int(2.6*Much+P.Vary(0.,.8));
        for(int K=0;K<Tufts;++K)
        {
            const FVector2D At=Lobe((K+P.Vary(.15,.85))/Tufts);
            const double Off=P.Vary(-16.,9.),Size=P.Vary(34.,58.)+30.*Much;
            if(P.Room(At.X+Off,At.Y)>.8*Size)Tuft(P,Id,At.X+Off,At.Y,Size,2+int(3.*Much+P.Vary(0.,1.6)),N);
        }
        if(P.Vary(0.,1.)<.16+.5*Much)
        {
            const FVector2D At=Lobe(P.Vary(.2,.8));
            const double Off=P.Vary(4.,20.),Long=P.Vary(65.,140.);
            if(P.Room(At.X+Off,At.Y)>.6*Long)Stick(P,Id,At.X+Off,At.Y,.25*Tau+P.Vary(-.55,.55),Long,.04*Long);
        }
        for(int K=0;K<2;++K)
        {
            const FVector2D At=Lobe(P.Vary(.06,.94));
            const double Off=P.Vary(-30.,14.),Pick=P.Vary(0.,1.);
            if(P.Vary(0.,1.)<.45+.5*Much && P.Room(At.X+Off,At.Y)>10.)
                Find(P,Id,At.X+Off,At.Y,P.Vary(5.,9.5),Pick<.3?0:Pick<.5?3:Pick<.62?1:Pick<.7?2:Pick<.84?4:5,N);
        }
    }
}
// A swallow-tailed streamer, flying from its hoist in the common breeze.
static void Streamer(FPlot& P,int Id,V Hoist,double Long,double Wide,C Near,C Far,int Rows=9)
{
    const V Way=P.Breath().GetSafeNormal(),Side=Way^V::UpVector;
    Skin(P.Silk(Id),2,Rows,false,
        [&](int I,int J)
        {
            const double T=double(J)/Rows,Notch=(J==Rows && I==1)?.8:1.;
            return Hoist+Way*(Long*T*Notch)+Side*(.07*Long*T*sin(8.5*T+Hoist.Z))+Lift(.5*(I-1.)*Wide*(1.-.35*T)-.15*Long*T*T);
        },
        [&](int,int J){return FPaint(J%3==2?Far:Near,float(.04+.9*J/Rows));});
}
// Cane with proper joints. Three rows make a dark ring with a pale bloom over it, and
// the lengths between two of them stay clean. Both ends are cut open.
// 2*Sides*(3*Joints+1) triangles.
static void Culm(const FPen& Pen,TConstArrayView<V> Line,double R,int Joints,int Sides=7)
{
    const int Rows=3*Joints+1;
    const double Gap=2.2/(Line.Last()-Line[0]).Size();
    // Under, on or over its joint is -1 to 1. The two ends are 2.
    auto Part=[&](int J){return J>0 && J<Rows?(J-1)%3-1:2;};
    auto Share=[&](int J){return J<=0?0.:J>=Rows?1.:((J-1)/3+.55)/Joints+Gap*Part(J);};
    auto Row=[&](double T){return int(FMath::RoundToInt(T*Rows));};
    Sweep(Pen,Rows,Sides,[&](double T){return Through(Line,Share(Row(T)));},
        [&](double T){const int J=Row(T);return R*(1.-.2*Share(J))*(Part(J)?1.:1.17);},
        [&](double T)
        {
            const int K=Part(Row(T));
            return K==0?Node:FPaint(K==1?Mix(Cane.Color,Bleached.Color,.5):Shade(Cane.Color,K<0?.84:1.),Cane.Rough);
        });
}
// Roots that swell out of the trunk itself, wander a little and run away under
// the sand. No two reach equally far.
static void Roots(FPlot& P,int Id,double X,double Y,double Size,int Count,double Phase)
{
    const V Heart=P.On(X,Y);
    for(int K=0;K<Count;++K)
    {
        const double A=Phase+Tau*(K+.22*sin(2.9*K+Phase))/Count,Veer=A+.4*sin(1.7*K+Phase),Far=Size*(1.1+.36*sin(3.*K+Phase));
        const V Line[]={Heart+Lift(.62*Size),Heart+Ray(A,.27*Size,.36*Size),
            P.On(X+.66*Far*cos(.5*(A+Veer)),Y+.66*Far*sin(.5*(A+Veer)),.07*Size),P.On(X+Far*cos(Veer),Y+Far*sin(Veer),-.12*Size)};
        Grow(P.Pen(Id),6,5,[&](double T){return Through(Line,T);},
            [&](double T,int I){return Size*Key({.08,.19,.17,.12,.07,0.},T)*(1.+.1*sin(2.6*I+K));},
            [&](double T,int I){return FPaint(Shade(Mix(Bleached.Color,Drift.Color,.3+.7*T),I%2?.78:1.04),.92f);});
    }
}
// Links laid end to end along a curve, each a quarter turn from the last. A link is
// welded shut, so the light finds no seam in it. 64 triangles each.
static void Chain(const FPen& Pen,TConstArrayView<V> Knots,double Size,FPaint Coat)
{
    // Eight stops round a link, crowded into its two bends. In degrees.
    constexpr double Stops[]={18,60,120,162,198,240,300,342};
    V Last=Knots[0];
    int Count=0;
    for(int K=1;K<=160;++K)
    {
        const V Here=Through(Knots,K/160.);
        if((Here-Last).Size()<1.55*Size)continue;
        const FQuat Q=FRotationMatrix::MakeFromX(Here-Last).ToQuat()*Bank(Count++%2?.21*Tau:.04*Tau);
        const FPen Link=Pen.Set((Here+Last)*.5,Q);
        const int First=Pen.M.P.Num();
        for(int J=0;J<8;++J)for(int I=0;I<4;++I)
        {
            const double A=Tau*Stops[J]/360.,B=Tau*I/4.;
            const V N=V(cos(A)/1.05,sin(A)/.64,0).GetSafeNormal()*cos(B)+Lift(sin(B));
            Pen.M.Vertex(Link.At((V(1.05*cos(A),.64*sin(A),0)+N*.25)*Size),Link.Turn.RotateVector(N),Coat);
        }
        for(int J=0;J<8;++J)for(int I=0;I<4;++I)
        {
            const int Here0=First+4*J,Next0=First+4*((J+1)%8),Up=(I+1)%4;
            Pen.M.Tri(Here0+I,Here0+Up,Next0+I);
            Pen.M.Tri(Next0+I,Here0+Up,Next0+Up);
        }
        Last=Here;
    }
}
// Crystals that lean out from one root.
static void Cluster(FPlot& P,int Id,V Root,double Size,int Count,C Low,C High)
{
    const FPen Pen=P.Pen(Id,Root);
    for(int K=0;K<Count;++K)
    {
        const double A=K*2.39996+Size,Out=K?P.Vary(.35,.95):0.;
        Crystal(Pen.Set(Ray(A,.55*Size*Out,-.08*Size),Swing(A)*Nod(.75*Out)),
            Size*P.Vary(.15,.23),Size*P.Vary(.8,1.25)*(1.-.45*Out),Low,High);
    }
}
// A small luminous mushroom on its own stalk. The hood keeps a clean edge over its
// gills. 49 triangles.
static void Nightcap(const FPen& Pen,double R,const FNature& N)
{
    const FPaint Stalk(N.Shell,.8f),Hood(N.Gem,.5f),Gill(Mix(N.Gem,N.Shell,.55),.7f);
    Turned(Pen,{{.34*R,-.3*R,Stalk},{.23*R,.95*R,Stalk},{.23*R,.95*R,Gill},{R,.84*R,Gill},{R,.84*R,Hood},{.78*R,1.46*R,Hood},{0.,1.78*R,Hood}},7);
}
// A ribbed fin between two root points and two tips.
static void Fin(const FPen& Pen,V RootA,V RootB,V TipA,V TipB,C Low,C High,int Ribs=6,float Rough=.5f)
{
    Skin(Pen,Ribs,2,false,
        [&](int I,int J)
        {
            const double U=double(I)/Ribs,T=.5*J*(I%2?1.:.87);
            const V Side=((TipA-RootA)^(RootB-RootA)).GetSafeNormal();
            return FMath::Lerp(FMath::Lerp(RootA,RootB,U),FMath::Lerp(TipA,TipB,U),T)+Side*(I%2?2.2:-1.2)*J;
        },
        [&](int I,int J){return FPaint(Mix(Low,High,.5*J+(I%2?.1:-.1)),Rough);});
}
// The same fin carved out of a board and finished on both faces. Its ribs stand
// proud of the web between them, reach past its edge and thin out to nothing at the
// tips. Thick is half of what the board measures at the root, and Bow is how far
// the middle curves out of the straight. 4*(Ribs+1)*Rows-2 triangles.
static void Fluke(const FPen& Pen,V RootA,V RootB,V TipA,V TipB,V Bow,double Thick,C Low,C High,int Ribs,int Rows=3)
{
    const V Side=((TipA-RootA)^(RootB-RootA)).GetSafeNormal()*Thick;
    const int Cols=2*Ribs+2;
    Skin(Pen,Cols,Rows,true,
        [&](int I,int J)
        {
            // Over one face from the first root to the second and back over the other.
            const int Rib=I<=Ribs?I:Cols-1-I;
            const double U=double(Rib)/Ribs,S=double(J)/Rows,Fat=(Rib%2?1.:.4)*(1.-S)*(I<=Ribs?-1.:1.);
            return FMath::Lerp(FMath::Lerp(RootA,RootB,U),FMath::Lerp(TipA,TipB,U),S*(Rib%2?1.:.87))+Bow*sin(PI*S)+Side*Fat;
        },
        [&](int I,int J)
        {
            const int Rib=I<=Ribs?I:Cols-1-I;
            return FPaint(Mix(Low,High,double(J)/Rows+(Rib%2?.1:-.12)),.5f);
        });
}

// East. The ship's bell, hung by whoever found it between two storm-bent
// trunks. Its clapper still looks for the swell.
static void ShipsBell(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Frame=Kit.Panel(ENightPart::Timber,220),Gift=Kit.Paving();
    const V West[]={P.On(0,-165,-35),V(-8,-152,92),V(0,-88,212),V(4,-8,290),V(12,64,336)};
    const V East[]={P.On(28,162,-35),V(38,140,96),V(20,80,214),V(8,10,298),V(-8,-46,330)};
    for(int K=0;K<3;++K)
    {
        P.Brace(Frame,West[K],West[K+1],14,14);
        P.Brace(Frame,East[K],East[K+1],14,14);
    }
    Kit.Block(Frame,V(6,0,190),V(36,36,38));
    if(!P.Drawn)return;

    P.Hush(-30,0,215);
    const FPen Wood=P.Pen(Frame);
    Snag(Wood,West,20,9,.6,Drift.Color,Bleached.Color,13,8);
    Snag(Wood,East,18,8,2.3,Drift.Color,Bleached.Color,13,8);
    const V Stub[]={V(-5,-122,150),V(-17,-150,181),V(-22,-163,216)},Twig[]={V(25,100,176),V(42,122,204),V(46,143,224)};
    Snag(Wood,Stub,8,4.5,1.2,Drift.Color,Bleached.Color,5,5);
    Snag(Wood,Twig,7,4,3.1,Drift.Color,Bleached.Color,5,5);
    Roots(P,Frame,0,-165,62,5,.4);
    Roots(P,Frame,28,162,56,5,1.1);
    Swell(P,Gift,-6,-160,82,68,.5,7,Shade(P.Ground(0,-165),1.04));
    Swell(P,Gift,24,166,74,62,2.1,6,Shade(P.Ground(28,162),1.04));
    // The trunks are bound where they cross, twice over and then twice across.
    const V Cross(6,5,300);
    for(double Side:{-1.,1.})
    {
        Bind(Wood,Cross+V(0,4.7*Side,.4),V::RightVector,V::ForwardVector,FVector2D(12.,17.6),2.6);
        Bind(Wood,Cross+V(0,1.2,2.8*Side),V::UpVector,V::ForwardVector,FVector2D(14.,21.5),2.6);
    }
    // The bell hangs in a sling that rides over the crossing, between two of those turns, and
    // under the bar of the loop on its crown. A seizing holds both parts together in between.
    const FQuat Heeled=Nod(.09)*Bank(-.06);
    const V Mouth(6,0,150),Bar=Mouth+Heeled.RotateVector(V(0,0,89)),Up=(Cross-Bar).GetSafeNormal(),Out=(V::RightVector^Up).GetSafeNormal();
    const V Neck=FMath::Lerp(Bar,Cross,.18);
    auto Ride=[&](double A){return Cross+V(13.6*cos(A),0,16.6*sin(A));};
    auto Bight=[&](double A){return Bar+(Out*cos(A)+Up*sin(A))*4.8;};
    const V Sling[]={Neck-Out*2.3+Up,Ride(-.43*Tau),Ride(.5*Tau),Ride(.375*Tau),Ride(.25*Tau),Ride(.125*Tau),Ride(-.02*Tau),Neck+Out*2.3,
        Bight(0.),Bight(-.125*Tau),Bight(-.25*Tau),Bight(-.375*Tau),Bight(-.5*Tau),Neck-Out*2.3-Up};
    Sweep(Wood,13,5,[&](double T){return Sling[FMath::RoundToInt(13.*T)];},[](double){return 2.2;},
        [](double T){return Toned(Rope,FMath::RoundToInt(13.*T)%2?.84:1.05);});
    Skin(Wood.Set(Neck,FRotationMatrix::MakeFromZX(Up,Out).ToQuat()),8,4,true,
        [](int I,int J)
        {
            constexpr double Full[]={.84,1.04,.97,1.04,.84};
            return V(4.9*Full[J]*cos(Tau*I/8.),2.9*Full[J]*sin(Tau*I/8.),2.1*(J-2));
        },
        [](int,int J){return Toned(Rope,J%2?1.04:.74);});

    // The bell is one casting, from the crown inside it down to the lip and up the outside to
    // the crown again. Its band of enamel stands a little proud between two bevels.
    const FPen Bell=P.Pen(Frame,Mouth,Heeled);
    const FPaint Edge=Toned(Brass,1.12),Hollow=Toned(Brass,.86);
    Glazed(Bell,{{0.,63.5,Iron},{21.,59.5,Iron},{27.2,47.,Iron},{41.4,3.8,Iron},{43.4,.4,Toned(Brass,.7)},{45.3,-.5,Brass},{46.8,.9,Edge},{46.6,3.2,Edge},
        {44.6,6.6,Brass},{40.6,12.6,Toned(Brass,.96)},{37.4,19.,Toned(Brass,.92)},{35.2,25.6,Hollow},{35.2,25.6,Edge},{36.4,27.2,Edge},
        {36.4,27.2,Vermilion},{34.3,36.4,Vermilion},{34.3,36.4,Edge},{32.1,37.5,Edge},{32.1,37.5,Hollow},{28.6,56.,Brass},{26.4,63.2,Brass},
        {22.2,68.8,Toned(Brass,1.06)},{15.4,73.1,Brass},{0.,75.8,Hollow}},22);
    // The loop was cast with it, and both of its feet spread where they go into the crown.
    Sweep(Bell,10,6,[](double T){const double A=Tau*(-.172+.844*T);return V(0,8.*cos(A),81.+8.*sin(A));},
        [](double T){return T<=0. || T>=1.?0.:2.6+.7*FMath::Square(2.*T-1.);},[](double){return Brass;});
    // The clapper swings from a boss on the ceiling, and its rope is hitched to the tail.
    const FPen Tongue=Bell.Set(V(0,0,62.5),FQuat::FindBetweenNormals(V::UpVector,V(-3,2,-73).GetSafeNormal()));
    Glazed(Tongue,{{4.8,-1.,Iron},{1.8,3.2,Iron},{2.1,60.5,Iron},{6.3,65.6,Iron},{7.4,71.4,Iron},{6.,76.6,Iron},{2.4,80.,Iron},{2.2,83.,Iron},
        {0.,84.2,Iron}},9);
    const FPaint Tight=Toned(Rope,.74);
    Turned(Bell.Set(V(-3.4,2.3,-19.9),FQuat::FindBetweenNormals(V::UpVector,V(-2.6,1.7,-38.).GetSafeNormal())),
        {{0.,-.6,Rope},{2.6,.8,Rope},{1.3,3.6,Tight},{1.25,29.,Rope},{2.7,31.4,Rope},{1.5,34.,Tight},{2.2,38.2,Rope},{0.,38.6,Rope}},6);
    Streamer(P,Frame,West[4]-Lift(6),255,30,Vermilion.Color,Cream.Color,11);
    Streamer(P,Frame,East[4]-Lift(4),170,20,Cream.Color,Brass.Color,8);

    // A half ring of the best shells, two cups and one night light.
    for(int K=0;K<9;++K)Find(P,Gift,-20.-105.*cos(.33*(K-4)),105.*sin(.33*(K-4)),K%2?9.:12.,K%4==1?1:0,P.Tone);
    Cup(P.Pen(Gift,P.On(-62,-30,-1.)),11,Vermilion,Brass);
    Cup(P.Pen(Gift,P.On(-70,26,-1.),Nod(.1)),9,FPaint(0x2f79bd,.3f),Cream);
    Paper(P.Pen(Gift,P.On(-78,-3,-1.)),13,Tint(0xffc05e,.9f));
    Wrack(P,Gift,-1500,1500,-38,0);
}

// South east. The anchor lies where the cable parted, and the brine has been
// growing its own iron ever since.
static void SaltAnchor(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Forged=Kit.Panel(ENightPart::Masonry),Links=Kit.Paving();
    const V Foot=P.On(0,-190,-14);
    const FQuat Lean=Bank(-1.1)*Swing(.12);
    auto At=[&](V Local){return Foot+Lean.RotateVector(Local);};
    P.Brace(Forged,At(V(0,0,0)),At(V(0,0,236)),11,11);
    P.Brace(Forged,At(V(-80,0,205)),At(V(80,0,205)),10,10);
    P.Brace(Forged,At(V(0,-20,4)),At(V(0,-98,70)),14,12);
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    P.Hush(0,-160,150);
    P.Hush(0,10,135);
    P.Hush(20,170,135);
    P.Hush(60,300,105);
    Swell(P,Links,6,-150,132,88,1.4,9,Shade(P.Ground(0,-170),1.04));
    const FPen Pen=P.Pen(Forged,Foot,Lean);
    // The shank came off the anvil with eight sides. It is closed over the crown, and
    // swells again round the eye that holds the ring.
    Turned(Pen,{{0.,-12.,Iron},{12.,-10.,Iron},{13.5,2.,Iron},{10.6,20.,Iron},{8.2,214.,Iron},{11.,222.,Iron},{11.,238.,Iron},{0.,245.,Iron}},8,true);
    // Both arms are one crescent, forged through the crown from bill to bill.
    const V Bow[]={V(0,-102,76),V(0,-84,36),V(0,-48,9),V(0,0,1),V(0,48,9),V(0,84,36),V(0,102,76)};
    Timber(Pen,12,[&](int J){return Through(Bow,J/12.);},V::ForwardVector,
        [](int J)
        {
            const double Out=FMath::Abs(J/6.-1.);
            return FVector2D(FMath::Lerp(11.,3.4,Out*Out),FMath::Lerp(12.5,3.2,pow(Out,1.5)));
        },2.6,[](int,int){return 0.;},[](int,int){return Iron;});
    for(double Side:{-1.,1.})
    {
        // A palm on the inside of each arm: a plate with a point, two shoulders, a notch
        // in its heel and a ridge down the middle. Aside, then towards the bill.
        constexpr double Rim[][2]={{0,28},{-10,20},{-19.5,7},{-25,-8},{-24,-20},{-14,-29},{0,-24},{14,-29},{24,-20},{25,-8},{19.5,7},{10,20}};
        const V Broad(Side,0,0),Way=V(0,.42*Side,.91).GetSafeNormal(),Face=Broad^Way;
        const V Seat=V(0,93.5*Side,52)+Face*6.;
        Skin(Pen,12,5,true,
            [&](int I,int J)
            {
                // Out from under it, up its edge and in to the ridge.
                constexpr double High[]={-1.8,-1.8,-1.8,1.2,1.2,4.6};
                const double Aside=J && J<5?Rim[I][0]:0.,Along=J==0?-2.:J<5?Rim[I][1]:FMath::Clamp(.72*Rim[I][1],-17.,21.);
                return Seat+Broad*Aside+Way*Along+Face*High[J];
            },
            [&](int,int J){return FPaint(Shade(Iron.Color,J==5?1.25:1.),Iron.Rough,Iron.Metal);});
    }
    Turned(Pen.Set(V(0,0,205),Nod(.25*Tau)),{{0.,-84.,Cream},{6.,-84.,Cream},{7.,-68.,Cream},{7.,-68.,Vermilion},
        {11.,-13.,Vermilion},{12.5,-13.,Iron},{12.5,13.,Iron},{11.,13.,Vermilion},{7.,68.,Vermilion},{7.,68.,Cream},
        {6.,84.,Cream},{0.,84.,Cream}},8,true);
    Pen.Hoop(V(0,0,250),17,3.4,Iron,18,5,Nod(.25*Tau));
    const V Top=At(V(0,0,262));
    const V Cable[]={Top,P.On(Top.X+6,Top.Y+46,5),P.On(46,Top.Y+110,4),P.On(-32,Top.Y+180,4),P.On(30,Top.Y+250,3),P.On(92,Top.Y+296,-12)};
    Chain(P.Pen(Links),Cable,13,Iron);
    const C Low=N.Gem,High=Mix(N.Shell,Tint(0xf4ffff,.5f),.5);
    Cluster(P,Forged,P.On(0,-186,-4),58,8,Low,High);
    Cluster(P,Forged,P.On(16,-108,-4),40,6,Low,High);
    Cluster(P,Forged,At(V(4,0,150)),19,5,Low,High);
    Cluster(P,Links,P.On(-30,Top.Y+178,-3),24,6,Low,High);
    Cluster(P,Links,P.On(80,Top.Y+286,-4),34,6,Low,High);
    Wrack(P,Links,-1300,1500,-34,-60);
}

// South. The great stern lantern went down lit, and rolled ashore the same way.
static void SternLantern(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Lamp=Kit.Panel(ENightPart::Glass,150),Basin=Kit.Paving();
    const V Foot=P.On(-14,-92,30);
    const FQuat Lying=Swing(1.2)*Nod(1.4);
    Kit.Block(Lamp,Foot+Lying.RotateVector(V(0,0,82)),V(46,46,82),Lying);
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const FBasin Water{-8,-4,118,205,.16,1.7};
    const double Level=Pool(P,Basin,Water,N,1.15,26);
    // Lamplight on still water. The painted glow follows the shape of the pool
    // and starts from the dye the water already has there.
    Skin(P.Pen(Basin),26,2,true,
        [&](int I,int J)
        {
            constexpr double Inset[]={.8,.52,0.};
            const FVector2D Middle(Water.X,Water.Y),E=Middle+(Water.Edge(Tau*I/26.)-Middle)*Inset[J];
            return V(E.X,E.Y,Level+.3+.1*J);
        },
        [&](int,int J)
        {
            return FPaint(J?J==1?Mix(N.Shallow,Tint(0xffc766,.3f),.55):Tint(0xffd27a,.75f):N.Shallow,.07f,J==2?.1f:.2f);
        });

    const FPen Pen=P.Pen(Lamp,Foot,Lying);
    const FPaint Pane(0xffa53a,.24f,0.f,1.15f),Heart(0xffd884,.24f,0.f,1.7f),Dusk(0xff8f2e,.24f,0.f,.95f);
    // Glass goes into a bed in the brass, which is always in the shade.
    const FPaint Bed=Toned(Brass,.4),Edge=Toned(Brass,1.1);
    // Under the foot is the iron socket that held it to the rail, bolted on through its flange.
    Glazed(Pen,{{0.,13.,Soot},{8.6,12.4,Soot},{9.,1.4,Iron},{10.4,-.6,Iron},{14.6,-.2,Iron},{17.,3.,Iron}},12);
    for(int K=0;K<4;++K)Turned(Pen.Set(Ray(Tau*(K+.25)/4.,27.),Nod(.5*Tau)),{{2.9,-.3,Iron},{2.7,1.9,Iron},{0.,2.3,Iron}},6,true);
    // Its eight sides are keen, and everything on it keeps to them.
    Eightfold(Pen,{{17.,3.,Bed},{20.,0.,Brass},{37.,0.,Brass},{45.,9.,Brass},{45.,9.,Vermilion},{51.,13.6,Vermilion},{52.2,19.,Vermilion},{50.,25.,Vermilion},
        {50.,25.,Brass},{50.8,26.6,Edge},{46.6,28.6,Edge},{44.2,26.8,Bed}},1.6);
    // A strap goes round the posts at their middle, with a flat for the rivet in each of them.
    Eightfold(Pen,{{46.,65.2,Bed},{51.,66.,Brass},{52.2,67.4,Edge},{52.2,72.6,Edge},{51.,74.,Brass},{46.,74.8,Bed}},3.2);
    // The eave has a rolled edge, and ends on the very line where the roof begins.
    Eightfold(Pen,{{44.2,114.4,Bed},{46.2,112.9,Bed},{61.,115.6,Toned(Brass,.8)},{63.6,117.6,Edge},{63.6,121.,Edge},{63.,122.5,Brass}},1.6);
    const double Flat=cos(PI/8.);
    for(int K=0;K<8;++K)
    {
        // A pane is brightest where the flame stands behind it and dark where it goes into
        // its bed, and it bows out with its post.
        Skin(Pen,2,4,false,
            [&](int I,int J)
            {
                constexpr double Rise[]={26.2,36.,70.5,105.,115.};
                return Ray(Tau*(K+.5*I)/8.,(47.-2.5*FMath::Abs(Rise[J]-70.5)/43.5)*(I==1?Flat:1.),Rise[J]);
            },
            [&](int I,int J){return J%4==0?FPaint(Shade(Dusk.Color,I==1?.5:.35),Dusk.Rough):I==1?J==2?Heart:Pane:J==2?Pane:Dusk;});
        // The post is a glazing bar. It has a face with two worn edges, and its cheeks go
        // back to the glass on either side.
        const FPen Post=Pen.Set(V::ZeroVector,Swing(Tau*K/8.));
        Skin(Post,5,2,false,
            [](int I,int J)
            {
                constexpr double Out[]={-3.2,.3,1.8,1.8,.3,-3.2},Aside[]={-3.3,-3.1,-1.6,1.6,3.1,3.3};
                return V((J==1?48.2:45.6)+Out[I],Aside[I],25.+45.*J);
            },
            [&](int I,int){return I%5==0?Bed:I==1 || I==4?Brass:Edge;});
        Glazed(Post.Set(V(50.9,0,70.),Nod(.25*Tau)),{{2.2,-.2,Toned(Brass,.75)},{0.,1.2,Edge}},8);
    }
    // The roof sweeps up at its corners, and its slopes are hollow. Each has a column down its
    // middle and one beside either hip, so the light also bends over the hips. How far
    // out, how high, how much of a lift.
    constexpr double Slope[][3]={{63.,122.5,0.},{66.5,124.,3.6},{53.,132.5,1.2},{38.5,145.,0.},{26.,157.,0.}};
    Skin(Pen,24,4,true,
        [&](int I,int J)
        {
            const double* At=Slope[J];
            const V Middle=Ray(Tau*(I/3+.5)/8.,At[0]*Flat*(J==1?.955:J && J<4?.97:1.),At[1]),Hip=Ray(Tau*(I/3+I%3/2)/8.,At[0],At[1]+At[2]);
            return I%3==1?Middle:FMath::Lerp(Hip,Middle,1.6/(Middle-Hip).Size());
        },
        [&](int,int J){return Toned(Vermilion,J==0?.62:J==1?1.12:1.08-.07*J);});
    Eightfold(Pen,{{27.4,154.2,Brass},{28.4,158.6,Edge},{18.2,161.4,Toned(Brass,.8)},{18.2,161.4,Cream},{16.6,171.,Cream},{16.6,171.,Brass},{23.2,173.8,Edge},
        {21.,179.2,Brass},{6.,187.,Brass}},1.1);
    Glazed(Pen,{{5.,186.,Brass},{8.4,189.5,Brass},{8.8,194.,Brass},{5.8,199.,Brass},{0.,201.5,Brass}},12);
    // The sea has already moved in. One of its stars lies on a slope of the roof and the
    // other on a side of the base.
    Starfish(Pen.Set(Ray(.39,48.4,134.2),Swing(.39)*Nod(.72)),13,N.Gem,N.Shell);
    Starfish(Pen.Set(Ray(2.75,48.3,19.5),Swing(2.75)*Nod(.25*Tau)),11,N.Gem,N.Shell);
    for(int K=0;K<4;++K)
    {
        const FVector2D E=Water.Edge(.7+1.35*K,-12);
        Sprig(P,Basin,V(E.X,E.Y,Level-3.),38,8,N,.55);
        // One boulder behind, the others against the bank that faces the sea.
        Buttress(P,Basin,Water,K?1.35+.92*K:.3,Level,V(24.+7.*(K%3),19,19.+6.*(K%2)),N);
    }
    Wrack(P,Basin,-1500,1400,-20,0);
}

// South west. The hull itself. Two rows of ribs follow the beach and leave a
// broad lane between them for anyone running along the shore.
static void HullRibs(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    constexpr double Tall[2][6]={{146,238,292,236,0,126},{118,212,266,288,204,90}};
    const int Keel=Kit.Paving();
    const int Row[]={Kit.Panel(ENightPart::Timber,240),Kit.Panel(ENightPart::Timber,240)};
    auto Rib=[&](int Hand,int K,double Up)
    {
        const double S=Hand?1.:-1.,Y=-520.+208.*K,Beamy=206.*(1.-.034*FMath::Square(K-2.4));
        const V Foot=P.On(S*Beamy,Y);
        return Foot+V(S*34.*sin(2.7*Up),12.*S*Up,FMath::Lerp(-34.,Tall[Hand][K],Up));
    };
    for(int Hand=0;Hand<2;++Hand)for(int K=0;K<6;++K)
    {
        if(Tall[Hand][K]<=0.)continue;
        P.Brace(Row[Hand],Rib(Hand,K,.08),Rib(Hand,K,.5),10,10);
        P.Brace(Row[Hand],Rib(Hand,K,.5),Rib(Hand,K,.96),9,9);
    }
    // Two strakes still cling to the seaward side.
    const V Aft=Rib(0,1,.24)-V(15,34,0),Fore=Rib(0,3,.24)+V(-15,40,0);
    P.Brace(Row[0],Aft,Fore,4,30);
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    // Bare wood is a shade shinier than anything the engraver takes for clay.
    const FPaint Torn(Mix(Bleached.Color,Straw.Color,.35),.96f);
    constexpr float Grained=.84f;
    // Half the depth of a rib, and the way out of the ship square to its face.
    auto Moulded=[](double Up){return FMath::Lerp(15.5,10.,Up);};
    auto Abeam=[&](int Hand,int K,double Up)
    {
        const V Grain=(Rib(Hand,K,Up+.02)-Rib(Hand,K,Up-.02)).GetSafeNormal();
        return (V::RightVector^Grain)*(Hand?1.:-1.);
    };
    // The tide mark and both ends of the flaking paint are repeated in the grid.
    constexpr double Rung[]={0.,.13,.27,.27,.41,.55,.55,.71,.87,.87,1.};
    constexpr int Rungs=UE_ARRAY_COUNT(Rung)-1;
    for(int Hand=0;Hand<2;++Hand)for(int K=0;K<6;++K)
    {
        if(Tall[Hand][K]<=0.)continue;
        // Squared timber that broke off across the grain, so its end is pulled
        // out into one long splinter. Flakes of the ship's paint hold on.
        const FPen Pen=P.Pen(Row[Hand]);
        const double Split=sin(3.1*K+2.*Hand);
        Timber(Pen,Rungs,[&](int J){return Rib(Hand,K,Rung[J]);},V::RightVector,
            [&](int J){return FVector2D(FMath::Lerp(12.,8.,Rung[J]),Moulded(Rung[J]))*(1.+.05*sin(7.*Rung[J]+K+2.*Hand));},2.4,
            [&](int J,int A)
            {
                if(J==Rungs)return (13.+5.*Split)*(.12+.88*pow(FMath::Max(0.,cos(Tau*(A-.5)/8.+(Split<0.?PI:0.))),1.4))+1.7*sin(4.1*A+K);
                const int Edge=J==2 || J==3?1:J==5 || J==6?2:J==8 || J==9?3:0;
                return Edge?4.5*sin(2.9*A+5.*K+Edge):0.;
            },
            [&](int J,int Face)
            {
                if(Face==4)return Torn;
                if(J<3)return FPaint(Shade(Mix(Plum.Color,N.Weed,.5),J?1.:.8),Grained);
                const C Worn=Shade(Mix(Umber.Color,Bleached.Color,1.5*(Rung[J]-.3)),.9);
                if(J>5 && J<9 && sin(5.*K+2.3*Face+3.*Hand)>-.3)return FPaint(Mix(Worn,(K%2?Vermilion:Cream).Color,.72),.95f);
                return FPaint(Worn,Grained);
            },2);
        // Short ends of planking are still nailed to the outside.
        for(int J=0;J<2;++J)
        {
            if(sin(7.3*K+4.1*J+5.*Hand)<-.25)continue;
            const double Up=.48+.2*J+.05*sin(4.*K+3.*J);
            const V Out=Abeam(Hand,K,Up),At=Rib(Hand,K,Up)+Out*(Moulded(Up)+1.6)+V(0,9.*sin(3.*K+2.*J),0);
            const V Run=V(0,24.+7.*sin(2.*K+J),2.6*sin(5.*K+J));
            Timber(Pen,1,[&](int End){return At+Run*(End?1.:-1.);},Out,[](int){return FVector2D(2.4,10.);},0.,
                [&](int End,int A){return (End?1.:-1.)*(1.5+7.*FMath::Abs(sin(2.7*((A+1)/2%4)+3.*K+J+End)));},
                [&](int,int Face){return Face==4?Torn:(J+K)%2?Cream:Vermilion;});
        }
        const V Foot=Rib(Hand,K,.1);
        const double A=K*2.3+Hand,R=15.+6.*sin(3.1*K+Hand);
        P.Hush(Foot.X,Foot.Y,46);
        Swell(P,Keel,Foot.X,Foot.Y,46,35,A,7,Shade(P.Ground(Foot.X,Foot.Y),1.04));
        Stone(P.Pen(Keel,P.On(Foot.X+27.*cos(A),Foot.Y+27.*sin(A))),V(R*1.25,R,.8*R),A,N.Rock,N.Crest);
        // In the marsh, small lights climb the timber. They fade out with it.
        const double Marsh=P.Air.Weight[7]+.35*P.Air.Weight[6];
        for(int J=0;J<3 && Marsh>.04;++J)
        {
            const double Hood=(5.4-J)*FMath::Min(1.,1.6*Marsh);
            Nightcap(P.Pen(Row[Hand],Rib(Hand,K,.2+.13*J)+V(Hand?-13.:13.,3.*J-3.,-Hood),Nod(Hand?-.5:.5)),Hood,N);
        }
    }
    // Each strake was bent round the outside of three ribs and has kept the curve.
    // First and Last say where it is whole, counted in ribs from the first of them.
    auto Strake=[&](double Over,double First,double Last,const FPaint& Coat,double Phase)
    {
        constexpr int Rows=6;
        const FVector2D Half(2.6,12.);
        const V Seaward=Abeam(0,2,.24);
        V Nail[3];
        for(int K=0;K<3;++K)
        {
            const V Heel=Rib(0,K+1,0.),Head=Rib(0,K+1,1.);
            const double Up=(FMath::Lerp(Aft.Z,Fore.Z,(Heel.Y-Aft.Y)/(Fore.Y-Aft.Y))+Over-Heel.Z)/(Head.Z-Heel.Z);
            Nail[K]=Rib(0,K+1,Up)+Abeam(0,K+1,Up)*(Moulded(Up)-.6);
        }
        auto Fair=[&](int J)
        {
            const double S=FMath::Lerp(First,Last,double(J)/Rows);
            return Nail[0]*(.5*(S-1.)*(S-2.))-Nail[1]*(S*(S-2.))+Nail[2]*(.5*S*(S-1.));
        };
        const FPen Pen=P.Pen(Row[0]);
        Timber(Pen,Rows,Fair,Seaward,[&](int){return Half;},0.,[](int,int){return 0.;},
            [&](int J,int){return FPaint(Mix(Coat.Color,Bleached.Color,.1+.2*FMath::Abs(sin(2.3*J+Phase))),Coat.Rough);},0);
        const FPaint Faded(Mix(Coat.Color,Bleached.Color,.3),Coat.Rough);
        Splinter(Pen,Fair(0),(Fair(0)-Fair(1)).GetSafeNormal(),Seaward,Half,19.,Phase,Faded,Torn);
        Splinter(Pen,Fair(Rows),(Fair(Rows)-Fair(Rows-1)).GetSafeNormal(),Seaward,Half,24.,Phase+2.,Faded,Torn);
    };
    Strake(15.,-.1,2.1,Vermilion,.4);
    Strake(-15.,-.1,1.88,Cream,1.9);
    // The keel and the floor timbers, down in the sand.
    const FPen Low=P.Pen(Keel);
    const double Run[]={-610,-250,120,470};
    for(int K=0;K<3;++K)
    {
        const V Scarf[]={P.On(0,Run[K],-3),P.On(8.*sin(2.*K),Run[K+1]-14.,-3)};
        const C Wood=(K==1?Drift:Umber).Color;
        Timber(Low,1,[&](int End){return Scarf[End];},V::UpVector,[](int){return FVector2D(8.,15.);},2.2,
            [&](int End,int A){return (End?1.:-1.)*4.*FMath::Abs(sin(1.9*A+2.*K+End));},
            [&](int,int Face){return Face==4?Torn:FPaint(Shade(Wood,Face?.8:1.04),Grained);});
    }
    for(int K=0;K<5;++K)
    {
        const V Floor[]={P.On(-46,-410.+190.*K,-5),P.On(52,-398.+186.*K,-6)};
        Timber(Low,1,[&](int End){return Floor[End];},V::UpVector,[](int){return FVector2D(7.,9.);},0.,
            [&](int End,int A){return (End?1.:-1.)*5.*FMath::Abs(sin(2.1*((A+1)/2%4)+1.3*K+End));},
            [&](int,int Face){return Face==4?Torn:FPaint(Shade(Drift.Color,Face?.8:1.04),Grained);});
    }
    Streamer(P,Row[0],Rib(0,2,.97),150,24,Vermilion.Color,Cream.Color,8);
    Wrack(P,Keel,-1500,1500,-46,0);
}

// West. The figurehead leaps out of the sand as it once leapt from the bow.
// People from the inlet leave it a light for every boat still out.
static void CarpProw(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Body=Kit.Panel(ENightPart::Timber,260),Gift=Kit.Paving();
    P.Brace(Body,V(26,0,52),V(-34,0,216),24,28);
    Kit.Block(Body,V(22,0,34),V(62,56,40));
    if(!P.Drawn)return;

    const V Line[]={V(22,0,6),V(36,0,62),V(18,0,122),V(-18,0,172),V(-46,0,212),V(-62,0,240)};
    const FPen Pen=P.Pen(Body);
    constexpr int Sides=18;
    // Its girth from tail to lip runs in one fair curve through the old measures.
    const V Stout[]={V(8,0,0),V(19,0,0),V(30,0,0),V(35,0,0),V(33,0,0),V(28,0,0),V(23,0,0),V(13,0,0)};
    auto Belly=[&](double T,double A,double Out)
    {
        const V Along=(Through(Line,T+.02)-Through(Line,T-.02)).GetSafeNormal(),Back=(V::RightVector^Along).GetSafeNormal();
        const double Girth=Through(Stout,T).X+Out;
        return Through(Line,T)+Back*(Girth*cos(A))+V(0,.74*Girth*sin(A),0);
    };
    auto Dyed=[](double T,double A)
    {
        const bool Patch=sin(13.*T+.9)+.34*cos(A-.9)+.16*sin(3.*A+5.*T)>.38 || T>.965;
        return (Patch?Vermilion:Cream).Color;
    };
    // Carved scales, course upon course from the tail to the gills. The tips of each
    // one lie over the roots of the last, and in the shade that they throw there.
    constexpr int Courses=13;
    constexpr double Pitch=.0577;
    for(int K=0;K<Courses;++K)Skin(Pen,Sides,1,true,
        [&](int I,int J)
        {
            const bool Tip=(I+K)%2==0;
            return Belly(.02+Pitch*(K+(J?1.5:Tip?-.35:.2)),Tau*I/Sides,J?-.6:Tip?2.:1.1);
        },
        [&](int I,int J)
        {
            const bool Tip=(I+K)%2==0;
            return FPaint(Shade(Dyed(.02+Pitch*(K+.3),Tau*I/Sides),J?.5:Tip?1.06:.88),.46f);
        });
    // The head is smooth. Its gill covers sweep back over the last of the scales, and
    // the lips roll in to a dark throat. How far along, how far out, how far ahead.
    constexpr double Mask[][3]={{.775,-.6,0.},{.765,2.8,0.},{.765,2.8,0.},{.82,2.2,0.},{.9,1.,0.},{.965,-.2,0.},{1.,.8,-.6},{1.,2.,2.8},
        {1.,-1.8,4.8},{1.,-4.4,2.2},{1.,-4.4,2.2},{.96,0.,-6.}};
    constexpr int Brow=UE_ARRAY_COUNT(Mask)-1;
    const V Ahead=(Line[5]-Line[4]).GetSafeNormal();
    Skin(Pen,Sides,Brow,true,
        [&](int I,int J)
        {
            if(J==Brow)return Through(Line,Mask[J][0])+Ahead*Mask[J][2];
            const double A=Tau*I/Sides,Swept=(J<3?.055:J==3?.02:0.)*FMath::Square(sin(A));
            return Belly(Mask[J][0]-Swept,A,Mask[J][1])+Ahead*Mask[J][2];
        },
        [&](int I,int J)
        {
            if(J>Brow-2)return Soot;
            return FPaint(Shade(Dyed(Mask[J][0],Tau*I/Sides),J==0?.5:J==1?.84:1.),.46f);
        });
    // The back of the fish is the side away from its belly, facing inland.
    const C Edge=Brass.Color,Red=Vermilion.Color;
    for(int K=0;K<3;++K)
    {
        const double T=.28+.15*K;
        const V Swept=(Belly(T-.05,0.,14.)-Belly(T+.05,0.,14.)).GetSafeNormal()*4.;
        Fluke(Pen,Belly(T,0.,-4.),Belly(T+.15,0.,-4.),Belly(T-.05,0.,30.-7.*K),Belly(T+.1,0.,34.-9.*K),Swept,1.9,Red,Edge,4,2);
    }
    const FPaint Wet(Soot.Color,.2f);
    for(double Side:{-1.,1.})
    {
        const double A=.25*Tau*Side;
        Fluke(Pen,Belly(.62,A,-3.),Belly(.72,A,-3.),Belly(.4,A,54.)+V(-14,0,0),Belly(.55,A,64.)+V(-24,0,0),V(0,5.*Side,7),2.6,Red,Edge,6);
        Fluke(Pen,Belly(.3,A,-3.),Belly(.4,A,-3.),Belly(.16,A,32.),Belly(.28,A,40.),V(0,3.*Side,4),2.2,Red,Edge,4);
        Fluke(Pen,V(14,2.*Side,30),V(30,2.*Side,40),V(48,66.*Side,62),V(78,54.*Side,94),V(-5,7.*Side,8),2.6,Red,Edge,6);
        // One lacquered eye in a brass socket, let into the cheek.
        const V Seat=Belly(.86,A*.78,1.2),Look=(Seat-Belly(.86,A*.78,-9.)).GetSafeNormal();
        Turned(Pen.Set(Seat,FQuat::FindBetweenNormals(V::UpVector,Look)),{{10.2,-4.,Brass},{9.8,1.2,Brass},{7.2,3.,Brass},{7.2,3.,Wet},{5.,5.2,Wet},{0.,6.4,Wet}},12);
        Pen.Globe(Seat+Look*5.2+V(-2.4,0,2.6),V(1.6,1.3,1.6),Chalk,4);
        // Barbels leave the lip level, droop and turn up again at the end.
        const V Lip=Belly(.95,A*1.2,-3.),Far=Belly(.95,A*1.2,15.)-Lip;
        const V Barb[]={Lip,Lip+Far*.6+V(-4,0,-3),Lip+Far+V(-11,0,-17),Lip+Far*1.1+V(-17,0,-37),Lip+Far*.8+V(-26,0,-50),Lip+Far*.5+V(-38,0,-49)};
        Limb(Pen,Barb,2.8,1.1,Brass,Brass,10,6);
    }
    // Carved surf curls away from the stem on every side. Each wave is broad
    // and flat with grooves cut along it, and its foam starts at a clean line.
    // Most of the cuts are in the curl.
    constexpr double Rung[]={0.,.1,.2,.3,.4,.5,.58,.58,.66,.73,.8,.87,.94,1.};
    auto Notch=[](double T){return int(FMath::RoundToInt(T*13.));};
    for(int K=0;K<5;++K)
    {
        const double A=Tau*(K+.3)/5.,Size=K%2?.84:1.08;
        const V Curl[]={Ray(A,14,-14),Ray(A,58.*Size,8.*Size),Ray(A,86.*Size,44.*Size),Ray(A,70.*Size,76.*Size),Ray(A,45.*Size,66.*Size),Ray(A,52.*Size,46.*Size)};
        Grow(Pen.Set(V(18,0,0)),13,8,[&](double T){return Through(Curl,Rung[Notch(T)]);},
            [&](double T,int I)
            {
                const bool Foam=Notch(T)>6;
                return Size*Key({24.,23.,19.,13.,8.,0.},Rung[Notch(T)])*(1.+.3*cos(.25*Tau*I)+(Foam && I%2?.32:0.));
            },
            [&](double T,int I)
            {
                if(Notch(T)>6)return FPaint(I%2?Chalk.Color:Tint(0xbfe6e2),.6f);
                return FPaint(Mix(Mix(Tint(0x1a4a6e),Tint(0x3fb3b0),1.6*Rung[Notch(T)]),Chalk.Color,I%2?.22:0.),.56f);
            });
    }
    P.Hush(-30,0,190);
    Swell(P,Gift,18,0,122,112,0,7,Shade(P.Ground(18,0),1.03));
    const uint32 Paint[]={0xffb14a,0xff7f5c,0xffd27d,0xf5859c,0xffc05e};
    for(int K=0;K<5;++K)
    {
        const double A=.58*(K-2),X=-34.-112.*cos(A),Y=112.*sin(A);
        Paper(P.Pen(Gift,P.On(X,Y,-1.)),8.+2.5*(K%2),Tint(Paint[K],.85f));
        Find(P,Gift,X+22.,Y+15.,8.,K%2?0:4,P.Tone);
    }
    Wrack(P,Gift,-1500,1500,-40,0);
}

// North west. The helm steers a kelp line now. Whoever dries the harvest here
// bolted it to a rope drum and hauls the whole hedge in with one turn.
static void HelmWinch(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Frame=Kit.Panel(ENightPart::Timber),Poles=Kit.Panel(ENightPart::Timber,130);
    const int Haul=Kit.Tether(Frame,Poles),Yard=Kit.Paving();
    // Local +Y of the winch runs down its line, a little off the shore.
    const FQuat Aim=Swing(-.332);
    const V Winch=P.On(-80,-240),Reach=Aim.GetAxisY();
    const V Foot[]={P.On(18,43,-26),P.On(112,317,-26)};
    const V Head[]={Foot[0]+V(4,-14,262),Foot[1]+V(-3,12,268)};
    Kit.Block(Frame,Winch+Lift(68),V(40,46,68),Aim);
    Kit.Block(Frame,Winch+Aim.RotateVector(V(-60,0,130)),V(8,64,64),Aim);
    for(int K=0;K<2;++K)P.Brace(Poles,Foot[K],Head[K],7,7);
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const FPen Pen=P.Pen(Frame,Winch,Aim);
    // Squared timber, worn round where hands and wet rope have been at it. Its grain is
    // the engraver's, for as long as it is a shade shinier than clay.
    auto Hewn=[](C Wood){return [Wood](int,int Face){return FPaint(Shade(Wood,Face==4?1.25:Face%2?.9:1.),.84f);};};
    auto Sound=[](int,int){return 0.;};
    for(double Side:{-1.,1.})
    {
        for(double Way:{-1.,1.})
        {
            const V Leg[]={V(35.*Side,50.*Way,-14),V(31.*Side,5.*Way,143)};
            Timber(Pen,1,[&](int End){return Leg[End];},V::ForwardVector,[](int){return FVector2D(6.,5.);},1.3,Sound,Hewn(Umber.Color),2);
        }
        const V Rail[]={V(35.*Side,-43,34),V(35.*Side,43,34)};
        Timber(Pen,1,[&](int End){return Rail[End];},V::ForwardVector,[](int){return FVector2D(3.5,5.);},1.1,Sound,Hewn(Drift.Color));
    }
    Pen.Rod(V(-66,0,130),V(50,0,130),5.5,Plum,8);
    Pen.Rod(V(-25,0,130),V(25,0,130),12.5,FPaint(Drift.Color,.84f),10);
    // Five turns of rope lie side by side on the drum, with their strands laid in paint.
    const FPen Drum=Pen.Set(V(0,0,130),Nod(.25*Tau));
    for(int K=-2;K<=2;++K)Skin(Drum,16,2,true,
        [&](int I,int J){return Ray(Tau*I/16.,J==1?18.:K==2*(J-1)?11.8:14.3,8.*K+4.*(J-1));},
        [&](int I,int J){return FPaint(Shade(Rope.Color,(J==1?1.08:.7)*(I%2?.9:1.04)),Rope.Rough);});
    // The rim is bent out of varnished felloes. It is flat towards the land, and its
    // front has worn edges and a brass tyre inside it.
    const FPen Wheel=Pen.Set(V(-60,0,130),Nod(.25*Tau)*Swing(.17));
    const FPaint Felloe(Umber.Color,.5f),Worn(Shade(Umber.Color,1.35),.46f);
    Turned(Wheel,{{66.4,-2.8,Felloe},{66.4,5.4,Felloe},{66.4,5.4,Felloe},{53.8,5.4,Felloe},{53.8,5.4,Felloe},{53.8,-2.8,Felloe},
        {53.8,-2.8,Worn},{56.6,-6.,Worn},{56.6,-6.,Felloe},{63.2,-6.,Felloe},{63.2,-6.,Worn},{66.4,-2.8,Worn}},28);
    Turned(Wheel,{{53.9,2.4,Brass},{48.4,2.4,Brass},{48.4,2.4,Brass},{48.4,-2.4,Brass},{48.4,-2.4,Brass},{53.9,-2.4,Brass}},28);
    Glazed(Wheel,{{0.,-14.5,Brass},{7.,-13.4,Brass},{11.,-10.,Brass},{15.,-9.,Brass},{15.,-9.,Brass},{15.,8.,Brass},{15.,8.,Brass},{0.,9.,Brass}},12);
    for(int K=0;K<8;++K)
    {
        // The spokes were turned on a lathe, each with a grip beyond the rim. The king
        // spoke is capped in brass, as on every honest wheel.
        const FPen Spoke=Wheel.Set(V::ZeroVector,Swing(Tau*K/8.)*Nod(.25*Tau));
        const FPaint& Grip=K?Vermilion:Brass;
        Turned(Spoke,{{2.5,12.,Cream},{3.6,18.,Cream},{2.6,24.,Cream},{3.3,55.5,Cream}},6);
        Turned(Spoke,{{3.2,65.,Grip},{4.9,71.,Grip},{3.3,76.,Grip},{4.7,85.,Grip},{0.,91.5,Grip}},7);
    }

    const FPen Hang=P.Pen(Poles);
    const V Peg=P.On(148,424,4);
    for(int K=0;K<2;++K)
    {
        const V Stand[]={Foot[K],Head[K]};
        Culm(Hang,Stand,6.6,4);
    }
    Cord(P.Pen(Haul),Winch+Lift(144),Head[0]-Lift(6),12,1.9,Rope,8);
    Cord(Hang,Head[0]-Lift(6),Head[1]-Lift(6),16,1.9,Rope,8);
    Cord(Hang,Head[1]-Lift(6),Peg,8,1.9,Rope,6);
    Hang.Rod(Peg-Lift(24),Peg+Lift(9),4,Umber);
    for(int K=0;K<15;++K)
    {
        const double At=(K+.7)/15.,Long=P.Vary(92,150),Wide=P.Vary(7.,12.),Turn=P.Vary(0.,Tau);
        const V Knot=FMath::Lerp(Head[0],Head[1],At)-Lift(6.+64.*At*(1.-At)),Out=P.Breath();
        Skin(P.Silk(Poles),1,7,false,
            [&](int I,int J)
            {
                const double T=J/7.,Half=Wide*(J==7?0.:.34+1.5*T-1.35*T*T);
                return Knot-Lift(Long*T)+Reach*((I?Half:-Half)+5.*sin(7.*T+Turn))+Out*(13.*T*T+4.*sin(9.*T+Turn));
            },
            [&](int I,int J){const double T=J/7.;return FPaint(Mix(N.Weed,N.Tip,.75*T+(I?.12:0.)),float(.04+.62*T));});
    }
    // One basket is full already, and the next haul waits beside it.
    const FPen Basket=P.Pen(Yard,P.On(-8,-128,-3),P.Lie(-8,-128));
    Glazed(Basket,{{22.,0.,Node},{30.,16.,Cane},{33.,33.,Node},{33.,33.,Cane},{34.,37.,Cane},{30.,37.,Cane},
        {30.,37.,FPaint(N.Weed,.5f)},{17.,46.,FPaint(N.Tip,.5f)},{0.,49.,FPaint(N.Weed,.5f)}},11);
    Swell(P,Yard,-66,-88,46,38,.4,11,Mix(N.Weed,N.Tip,.25),.6f);
    for(int K=0;K<9;++K)
    {
        const double A=K*2.39996,Far=9.+2.4*K;
        Frond(P,Yard,FVector2D(-66.+Far*cos(A),-88.+Far*sin(A)),A+.7,K%2?1.3:-1.1,P.Vary(38.,62.),P.Vary(4.,6.),13.-1.1*K,N.Weed,Mix(N.Tip,N.Weed,.1*(K%4)));
    }
    for(int K=0;K<2;++K)Swell(P,Yard,18.+94.*K,43.+274.*K,34,28,K,5,Shade(P.Ground(18.+94.*K,43.+274.*K),1.04));
    P.Hush(-80,-200,165);
    P.Hush(18,43,55);
    Wrack(P,Yard,-1500,1400,-44,-60);
}

// North. A crate for the lantern fair burst on the bar. The silk unrolled all
// the way to the swash, and the crabs were first to the porcelain.
static void BurstCargo(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Crate=Kit.Panel(ENightPart::Prop,120),Bolt=Kit.Paving();
    const V Seat=P.On(152,-64,-3),Vase=P.On(92,-172,-4);
    const FQuat Turn=Swing(.34)*Nod(-.09);
    Kit.Block(Crate,Seat+Turn.RotateVector(V(0,0,38)),V(51,60,39),Turn);
    Kit.Block(Crate,Vase+Lift(33),V(17,17,33));
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const FPaint Cobalt(0x2b62b8,.24f),Celadon(0x84ccb0,.26f),Glaze(0xf7f4ee,.2f);
    // Crate boards are a shade shinier than the ship's old timber, which the engraver takes
    // for clay on a face as broad as these.
    const FPaint Stave(Umber.Color,.84f),Dry(Drift.Color,.84f);
    const FPen Pen=P.Pen(Crate,Seat,Turn);
    Pen.Box(V(0,0,4),V(48,57,4),Stave);
    for(int K=0;K<2;++K)
    {
        const FPaint& Board=K?Dry:Stave;
        Pen.Box(V(47,0,19.+22.*K),V(3,57,9.6),Board);
        for(double Side:{-1.,1.})Pen.Box(V(0,56.*Side,19.+22.*K),V(46,3,9.6),Board);
    }
    // The two boards at the top snapped when the crate landed, across the grain.
    const FPaint Torn(Mix(Bleached.Color,Straw.Color,.35),.96f);
    auto Snapped=[&](V From,V To,V Level,double Reach,double Phase)
    {
        const V Ends[]={From,To};
        const FVector2D Half(3.,9.6);
        Timber(Pen,1,[&](int End){return Ends[End];},Level,[&](int){return Half;},0.,[](int,int){return 0.;},[&](int,int){return Stave;},1);
        Splinter(Pen,To,(To-From).GetSafeNormal(),Level,Half,Reach,Phase,Stave,Torn);
    };
    Snapped(V(47,-56,63),V(47,36,63),V::ForwardVector,15.,.6);
    Snapped(V(47,-56,63),V(-17,-56,63),V::RightVector,18.,2.1);
    for(double Side:{-1.,1.})
    {
        Pen.Box(V(48,57.*Side,37),V(5,5,40),Vermilion);
        Pen.Box(V(-46,57.*Side,Side<0.?31:20),V(5,5,Side<0.?31:20),Vermilion);
    }
    // Packing straw, soft and full of dents, with loose ends all over it.
    const FPen Bed=Pen.Set(V(5,0,14));
    auto Rumple=[](int I,int J){return sin(2.7*I+1.3*J)+.6*sin(4.1*I-1.7*J);};
    Skin(Bed,12,3,true,
        [&](int I,int J)
        {
            constexpr double Out[]={1.,.93,.55,0.},Rise[]={-.2,.46,.86,.93};
            const double A=Tau*I/12.,R=Out[J]*(1.+(J<3?.05*Rumple(I,J):0.));
            return V(43.*R*cos(A),50.*R*sin(A),23.*(Rise[J]+(J%3?.05*Rumple(I,J):0.)));
        },
        [&](int I,int J){return FPaint(Shade(Straw.Color,.62+.13*J+(J<3?.07*Rumple(I,J):0.)),.95f);});
    for(int K=0;K<14;++K)
    {
        const double A=2.39996*K,Far=.42+.5*FMath::Frac(.618*K);
        const V Root=V(43.*Far*cos(A),50.*Far*sin(A),23.*(1.-.85*Far*Far)-3.),Way=(Ray(A+.8*sin(3.*K))+Lift(.75+.4*sin(5.*K))).GetSafeNormal();
        Sweep(Bed,1,3,[&](double T){return Root+Way*((15.+4.*sin(7.*K))*T);},[](double T){return T<1.?.75:0.;},
            [&](double T){return FPaint(Shade(Straw.Color,T<1.?.8:1.12),.95f);});
    }
    for(int K=0;K<9;++K)
    {
        const int Pile=K%3,Row=K/3;
        Cup(Pen.Set(V(-14.+13.*(Pile==1),-27.+27.*Pile,31.+6.4*Row),Nod(.05*(K-4))),12,Pile==1?Celadon:Glaze,Pile==2?Vermilion:Cobalt,Row<2);
    }
    // The vase swells and draws in by even steps, and its neck runs out into a rolled lip.
    Glazed(P.Pen(Crate,Vase,Nod(.05)),{{10.,0.,Glaze},{12.,3.,Glaze},{12.,3.,Cobalt},{17.,15.,Cobalt},{17.,15.,Glaze},{19.5,24.5,Glaze},
        {19.8,33.5,Glaze},{17.,43.,Glaze},{17.,43.,Cobalt},{12.2,50.5,Cobalt},{12.2,50.5,Glaze},{8.9,55.6,Glaze},{8.,59.2,Glaze},
        {9.2,62.8,Glaze},{12.8,65.6,Glaze},{12.8,65.6,Cobalt},{13.,66.8,Cobalt},{11.5,67.3,Cobalt},{6.4,59.,Soot},{0.,51.,Soot}},16);

    const FPen Sand=P.Pen(Bolt);
    // On the ground a grey board has to be shinier still, or it would be cut like rock.
    Beam(Sand,P.On(64,-128,1),P.On(28,-34,2),9.6,3,FPaint(Drift.Color,.82f));
    Beam(Sand,P.On(90,4,1),P.On(172,34,6),9.6,3,Stave);
    Turned(P.Pen(Bolt,P.On(66,52,12),Bank(-.25*Tau)),{{0.,-43.,Umber},{4.5,-43.,Umber},{4.5,-35.,Umber},{4.5,-35.,Cream},
        {13.,-35.,Vermilion},{13.,-35.,Vermilion},{13.,35.,Vermilion},{13.,35.,Vermilion},{4.5,35.,Cream},{4.5,35.,Umber},
        {4.5,43.,Umber},{0.,43.,Umber}},12);
    // Woven bands and a pale selvedge. The grid repeats a line wherever the
    // dye changes, so the colours meet as cleanly as on a loom.
    constexpr double Weft[]={-2.5,-2.02,-2.02,-.7,.7,2.02,2.02,2.5},Beat[]={0.,.24,.48,.7,.7,.84,.84};
    Skin(P.Silk(Bolt),7,28,false,
        [&](int I,int J)
        {
            const double T=(J/7+Beat[J%7])/4.,U=Weft[I];
            const double X=FMath::Lerp(56.,-346.,T)+4.*U*sin(5.*T),Y=52.+13.6*U*(1.+.12*sin(12.*T))-88.*T*T+34.*sin(4.6*T);
            const double Fold=FMath::Max(0.,sin(17.*T+.5*U))*(5.+8.*sin(2.9*T));
            return P.On(X,Y,3.6+Fold+11.*exp(-22.*T));
        },
        [&](int I,int J)
        {
            const FPaint& Silk=I<2 || I>5?Cream:J%7==4 || J%7==5?Brass:Vermilion;
            return FPaint(Shade(Silk.Color,J%2?.92:1.),float(.02+.09*J/28.));
        });
    // Dry sand has blown against the crate. The tide stays off the silk, the
    // cups and everybody who is trying one on.
    Swell(P,Bolt,152,-64,98,90,.34,5,Shade(P.Ground(152,-64),1.04));
    for(int K=0;K<5;++K)P.Hush(-20.-80.*K,56.-7.*K*K,95);
    P.Hush(-190,-116,95);
    P.Hush(-90,212,70);
    const double Lost[][4]={{-46,-104,.9,.2},{-128,-58,1.5,2.4},{8,132,.35,4.},{-214,96,1.35,1.},{-70,146,.1,0.}};
    for(int K=0;K<5;++K)
    {
        const auto& L=Lost[K];
        Cup(P.Pen(Bolt,P.On(L[0],L[1],L[2]>1.?5.:-1.5),Swing(L[3])*Nod(L[2])),12,K%2?Glaze:Celadon,K%2?Cobalt:Vermilion);
    }
    const FPaint Hide(Mix(N.Gem,Tint(0xe0603c),.5),.55f);
    Hermit(P.Pen(Bolt,P.On(-168,-132),P.Lie(-168,-132,2.7)),1.5,Hide,Glaze);
    Hermit(P.Pen(Bolt,P.On(-232,-104),P.Lie(-232,-104,2.9)),1.25,Hide,Celadon);
    Hermit(P.Pen(Bolt,P.On(-96,214),P.Lie(-96,214,-2.2)),1.8,Hide,Cobalt);
    Wrack(P,Bolt,-1500,1500,-40,0);
}

// North east. The mast came in top last and stayed that way. Its sail has
// frayed into ribbons and the crow's nest has finally found some birds. 2351
// triangles, and whatever the tide leaves.
static void TornSail(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Mast=Kit.Panel(ENightPart::Timber,250),Ground=Kit.Paving();
    const V Foot=P.On(34,-205,-44),Top(-12,158,362);
    auto Up=[&](double T){return FMath::Lerp(Foot,Top,T)-Lift(9.*sin(PI*T));};
    const V Perch=Up(.62);
    P.Brace(Mast,Up(0.),Up(.5),13,13);
    P.Brace(Mast,Up(.5),Up(1.),11,11);
    Kit.Block(Mast,Perch+Lift(3),V(28,28,20));
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const FPen Pen=P.Pen(Mast);
    // The mast sags below the nest and runs straight from there to the head. So its paint,
    // the ropes and the splinters all sit square on one axis. Side is level, and Rise looks
    // down from the leaning wood.
    const V Knee=Up(.56),Axis=(Top-Knee).GetSafeNormal(),Side=Across(Axis),Rise=Axis^Side;
    constexpr int Sides=10;
    auto Stem=[&](double T){return T<.56?Up(T):FMath::Lerp(Knee,Top,(T-.56)/.44);};
    auto Girth=[](double T){return FMath::Lerp(16.5,9.,T);};
    auto Rim=[&](double T,int I,double R,double Far)
    {
        const double A=Tau*I/Sides;
        return Stem(T)+(Side*cos(A)+Rise*sin(A))*R+Axis*Far;
    };
    // Weathered below, with the ship's colours in clean bands near the head.
    constexpr double Rung[]={0.,.3,.56,.84,.84,.88,.88,.955,.955,1.};
    auto Notch=[](double T){return int(FMath::RoundToInt(9.*T));};
    Grow(Pen,9,Sides,[&](double T){return Stem(Rung[Notch(T)]);},
        [&](double T,int I)
        {
            const double At=Rung[Notch(T)];
            return Girth(At)*(1.+.06*FMath::Max(0.,1.-At/.84)*sin(2.6*I+3.*At));
        },
        [&](double T,int I)
        {
            const int J=Notch(T);
            if(J>3)return FPaint(J==6 || J==7?Cream:Vermilion);
            return FPaint(Shade(Mix(Drift.Color,Umber.Color,1.6*Rung[J]),I%2?.8:1.05),.86f);
        });
    // It snapped off short. Five splinters still stand round the pale heart of it.
    const FPaint Torn(Mix(Bleached.Color,Straw.Color,.35),.96f),Raw(Umber.Color,.96f);
    Skin(Pen,Sides,2,true,
        [&](int I,int J)
        {
            constexpr double Tall[]={27.,4.,13.,2.5,20.,5.5,15.,3.,24.,4.5};
            return J==2?Top+Axis*1.5:J?Rim(1.,I,I%2?8.7:6.6,Tall[I]):Rim(1.,I,Girth(1.),0.);
        },
        [&](int I,int J){return J==2?Torn:J?I%2?Raw:Torn:Vermilion;},true);
    // One turn of rope, half round because the other half would be in the wood. It bends at
    // the corners of the mast and lies on its sides. Slant is how far it climbs towards one
    // side of the mast, and Proud lets a turn pass over the one below. 40 triangles.
    auto Turn=[&](double T,double Slant,double Toward,double Proud=0.)
    {
        const double R=Girth(T)+Proud;
        Skin(Pen,Sides,2,true,
            [&](int I,int J)
            {
                const double A=Tau*I/Sides-Toward,Steep=Slant*sin(A)/R;
                return Rim(T,I,R+(J==1?2.8:-.8),Slant*cos(A)+2.5*(J-1)*sqrt(1.+Steep*Steep));
            },
            [&](int I,int J){return FPaint(Shade(Rope.Color,(J==1?1.08:.7)*((I+J)%2?.9:1.04)),Rope.Rough);});
    };
    P.Hush(34,-200,115);
    P.Hush(-186,20,42);
    P.Hush(168,92,42);
    Swell(P,Ground,32,-196,98,84,.3,9,Shade(P.Ground(32,-196),1.04));
    for(int K=0;K<6;++K)
    {
        const double A=Tau*K/6.+.4,R=34.+9.*(K%3);
        Stone(P.Pen(Ground,P.On(34.+R*cos(A),-190.+1.2*R*sin(A))),V(23.+6.*(K%2),18,20.+5.*(K%3)),A,N.Rock,N.Crest);
    }

    const V Cross=Up(.84),Way=V(.972,-.18,-.13).GetSafeNormal();
    const V Spar[]={Cross-Way*168.,Cross+Lift(2),Cross+Way*152.};
    Snag(Pen,Spar,5.2,4.6,.8,Umber.Color,Drift.Color,6,6);
    // Each turn of the lashing goes over the yard on one side of the mast and under it on the
    // other, so they cross on both faces of the wood.
    const double Yard=atan2(Way|Rise,Way|Side);
    Turn(.841,4.3,Yard);
    Turn(.841,-11.5,Yard,.5);
    Turn(.841,9.1,Yard,1.);
    constexpr double Drop[]={206,148,226,92,182,214,128};
    for(int K=0;K<7;++K)
    {
        // A short strip needs fewer rows to hang as softly as a long one.
        const int Rows=int(FMath::RoundToInt(Drop[K]/24.));
        const double At=(K+.5)/7.,Flap=2.1*K;
        const V Hem=FMath::Lerp(Spar[0]+Way*8.,Spar[2]-Way*8.,At)-Lift(5);
        Skin(P.Silk(Mast),2,Rows,false,
            [&](int I,int J)
            {
                const double T=double(J)/Rows,Fray=J==Rows?.05*sin(4.*I+K):0.;
                return Hem+Way*((I-1.)*19.*(1.-.45*T)+8.*T*sin(4.*T+Flap))-Lift(Drop[K]*(T+Fray))
                    +P.Breath()*(34.*T*T+8.*T*sin(8.*T+Flap+.7*I));
            },
            [&](int I,int J){return FPaint(Shade((K%2?Cream:Vermilion).Color,I==1?1.:.88),float(.03+.7*J/Rows));});
    }

    // The nest is a tub of cane staves, and it is seated on two turns of rope that follow the
    // joint between its floor and the leaning mast. It is one skin from the floor over the
    // rim and down into the straw, since a visitor looks up at it from below. Salt has
    // rubbed the paint off the rim and taken two bites out of it.
    const FPen Nest=P.Pen(Mast,Perch);
    Turn(.574,5.25,.25*Tau);
    Turn(.565,5.25,.25*Tau);
    auto Bite=[](int I){return FMath::Max(0.,sin(1.7*I+.4))*FMath::Max(0.,sin(.55*I+.9));};
    Skin(Nest,16,9,true,
        [&](int I,int J)
        {
            constexpr double Wall[][2]={{0.,-21.5},{27.,-17.},{27.,-17.},{33.,15.},{33.,15.},{34.2,20.6},{30.4,21.4},{30.4,21.4},{23.5,22.6},{0.,16.2}};
            const double A=Tau*I/16.;
            if(J==8)return Ray(A,Wall[J][0]+2.2*sin(2.7*I),Wall[J][1]+1.3*sin(4.1*I+1.));
            const bool Lip=J>4 && J<8;
            return Ray(A,Wall[J][0]-(J==5?1.2*Bite(I):0.),Wall[J][1]+(Lip?.4*sin(2.7*I)-2.6*Bite(I):0.));
        },
        [&](int I,int J)
        {
            if(J<2)return FPaint(Shade(Umber.Color,J?I%2?.7:.86:.55),Umber.Rough);
            if(J<4)return FPaint(Shade(Cane.Color,(J==2?.74:1.)*(I%2?.84:1.05)),Cane.Rough);
            if(J==4)return Vermilion;
            if(J<7)return FPaint(Mix(Vermilion.Color,Chalk.Color,J==5?.12+.6*Bite(I):.34+.55*Bite(I)),.72f);
            return FPaint(Shade(Mix(Umber.Color,Straw.Color,J==9?.35:I%2?.62:1.),J==7?.72:1.),.95f);
        });
    // A few straws stick out over the rim, away from the mast.
    for(const double A:{2.5,3.6,4.9,5.8,.3})
    {
        const V Straws[]={Ray(A,22.,20.5),Ray(A+.35,39.+3.*sin(5.*A),25.5+2.*sin(3.*A))};
        Sweep(Nest,1,3,[&](double T){return Straws[T<1.?0:1];},[](double T){return T<1.?.8:0.;},[](double T){return T<1.?Umber:Straw;});
    }
    // The lower half of an egg is in the straw.
    const FPaint Egg(0xbfe0dc,.4f);
    constexpr double Clutch[][3]={{-12.,9.,19.},{-5.,13.,18.7},{-4.,5.,16.6}};
    for(const auto& At:Clutch)Turned(Nest.Set(V(At[0],At[1],At[2]),Swing(At[0])*Nod(.15)),{{3.5,0.,Egg},{2.8,2.9,Egg},{0.,4.8,Egg}},9);
    const C Slate=Tint(0x8ba2c2);
    Perched(Nest.Set(V(4,-3,17),Swing(-2.4)),1.2,Slate);
    Soaring(P.Silk(Mast,V(-150,232,346),Swing(2.5)*Bank(.24)),1.25,Slate);
    Soaring(P.Silk(Mast,V(122,-52,402),Swing(-1.1)*Bank(-.2)),1.15,Slate);

    // Both stays are made fast to one turn of rope below the red paint. Each of them leaves
    // it on its own side, and the stake that holds it leans away from the pull.
    const V Pegs[]={P.On(-186,20,3),P.On(168,92,3)},Hitch=Stem(.948);
    Turn(.948,.8,0.);
    for(const V& Peg:Pegs)
    {
        const V Run=Peg-Hitch,Off=(Run-Axis*(Run|Axis)).GetSafeNormal();
        Cord(Pen,Hitch+Off*(Girth(.948)+1.),Peg,20,1.5,Rope,5);
        const V Lean=(V::UpVector+Run.GetSafeNormal2D()*.3).GetSafeNormal();
        Turned(P.Pen(Ground,Peg,FQuat::FindBetweenNormals(V::UpVector,Lean)),{{3.4,-14.,Umber},{4.3,7.,Umber},{0.,9.4,Drift}},5);
    }
    Wrack(P,Ground,-1500,1500,-42,-40);
}

// The lines of a small boat, faired by eye. The stern is at -X and the keel rests
// on Z 0 amidships. T runs from stern to bow and W from rail to rail across the
// keel. Proud is how far a point stands off the outside of the planking.
struct FLines
{
    double Long,Beam,Deep;
    // The share of the half beam, then the height of the keel beside the depth. Seven
    // stations go from the transom to the stem. The entry before them and the one after
    // are where the curves would go on to, and only bend how they arrive at either end.
    V Station[9]={V(.6,.22,0),V(.6,.22,0),V(.91,.05,0),V(1.,0,0),V(1.,0,0),V(.83,.04,0),V(.47,.2,0),V(.03,.72,0),V(.03,.72,0)};
    V At(double T,double W,double Proud=0.) const
    {
        const V Line=Through(Station,(1.+6.*FMath::Clamp(T,0.,1.))/8.);
        const double Rail=Deep*(1.+.34*FMath::Square(2.*T-1.)),A=FMath::Abs(W);
        auto Section=[&](double S){return FVector2D(FMath::Max(.4,Beam*Line.X)*pow(S,.62),FMath::Lerp(Deep*Line.Y,Rail,pow(S,1.9)));};
        const FVector2D Rise=(Section(FMath::Min(1.,A+.02))-Section(FMath::Max(0.,A-.02))).GetSafeNormal();
        const FVector2D Spot=Section(A)+FVector2D(Rise.Y,-Rise.X)*Proud;
        return V((T-.5)*Long+.05*Long*A*(2.*T-1.),(W<0.?-1.:1.)*FMath::Max(0.,Spot.X),Spot.Y);
    }
};
// A clinker hull, the right way up. Like those of the skiff below, her planks are as thick
// as they look, and each shows its edge where it laps over the last. The two at the top
// take the colour of the Strake. She lies on the bilge of -Y, so a plank that is down in
// the sand goes without an edge, and her keel only starts where she begins to rise to
// the bow. 1530 triangles.
static void Clinker(const FPen& Pen,const FLines& H,FPaint Bottom,FPaint Strake,FPaint Trim,FPaint Lining)
{
    constexpr int Stations=14,Planks=6;
    constexpr double Seam[]={0.,.15,.32,.49,.66,.84,1.};
    // How far a lap stands off. It closes in on the transom and is gone at the stem.
    auto Lap=[](double T){return 1.9*FMath::Min3(1.,.45+6.*T,9.*(1.-T));};
    for(double Hand:{-1.,1.})
    {
        for(int K=0;K<Planks;++K)
        {
            const FPaint& Coat=K<4?Bottom:Strake;
            const int Cols=K<(Hand<0.?2:1)?1:2;
            // 0 is the foot of a lap, 1 its edge and 2 the far side of the plank.
            auto Place=[&](int I){return (Hand>0.?I:Cols-I)+2-Cols;};
            Skin(Pen,Cols,Stations,false,
                [&](int I,int J)
                {
                    const double T=double(J)/Stations;
                    const int Edge=Place(I);
                    if(Edge==2)return H.At(T,Hand*Seam[K+1]);
                    return K?H.At(T,Hand*(Seam[K]-.02),Edge?Lap(T):-.4):H.At(T,0.);
                },
                [&](int I,int)
                {
                    const int Edge=Place(I);
                    return FPaint(Shade(Coat.Color,Edge==2?.84:Edge && K?1.06:.6),Coat.Rough);
                });
        }
        // A round gunwale over the edge of the planking and the lining. It thins out into
        // the stem.
        Skin(Pen,5,Stations+1,false,
            [&](int I,int J)
            {
                const double T=FMath::Max(0,J-1)/double(Stations),A=.96*(Hand>0.?I:5-I)-.95,R=J?1.-.62*FMath::Max(0.,T-.85)/.15:0.;
                return H.At(T,Hand)+V(0,Hand*(4.6*R*cos(A)-1.2),3.8*R*sin(A));
            },
            [&](int I,int)
            {
                constexpr double Gain[]={.72,1.,1.06,1.04,.94,.76};
                return FPaint(Shade(Trim.Color,Gain[Hand>0.?I:5-I]),Trim.Rough);
            });
    }
    // The lining is darkest along the keel. Steamed frames stiffen it.
    Skin(Pen,8,12,false,[&](int I,int J){return H.At(.004+.996*J/12.,1.-.25*I,-3.2);},
        [&](int I,int){return FPaint(Shade(Lining.Color,.62+.36*FMath::Abs(1.-.25*I)),Lining.Rough);});
    for(int F=0;F<6;++F)Skin(Pen,2,8,false,
        [&](int I,int J){return H.At(.14+.135*F+.0075*(I-1),.24*(J-4),I==1?-5.2:-3.);},
        [&](int I,int){return FPaint(Shade(Umber.Color,I==1?1.1:.7),Umber.Rough);});
    // The transom is a board of its own over the ends of the planks, a little round outside
    // and crowned at the top. It has an inside too, which closes the end of the lining.
    constexpr double Crown=3.5;
    Skin(Pen,2,Planks,false,
        [&](int I,int J){return (H.At(0.,Seam[J],1.3)-V(I==1?3.6:2.4,0,0))*V(1,1-I,1)+Lift(I==1 && J==Planks?Crown:0.);},
        [&](int I,int J){return FPaint(Shade(Strake.Color,(I==1?1.02:.92)-.02*(Planks-J)),Strake.Rough);});
    Skin(Pen,2*Planks,2,false,
        [&](int I,int J)
        {
            constexpr double Aft[]={2.4,-1.2,-1.6},Proud[]={1.3,1.3,-.3};
            const int K=I-Planks;
            return H.At(0.,(K<0?-1.:1.)*Seam[FMath::Abs(K)],Proud[J])-V(Aft[J],0,0);
        },
        [&](int,int J){return FPaint(Shade(Strake.Color,J?.72:1.04),Strake.Rough);});
    Skin(Pen,2,Planks,false,
        [&](int I,int J){return H.At(.004,Seam[J],-3.2)*V(1,I-1,1)+Lift(I==1 && J==Planks?Crown:0.);},
        [&](int,int J){return FPaint(Shade(Lining.Color,.6+.05*J),Lining.Rough);});
    // The cap runs from gunwale to gunwale and is cut off square at either end.
    const V Corner=H.At(0.,1.);
    auto Rung=[](double T){return int(FMath::RoundToInt(6.*T));};
    Sweep(Pen,6,6,
        [&](double T)
        {
            constexpr double Aside[]={1.04,1.04,.5,0.,-.5,-1.04,-1.04};
            const double Off=Aside[Rung(T)];
            return V(Corner.X-.9,Corner.Y*Off,Corner.Z+Crown*(1.-Off*Off));
        },
        [&](double T){return Rung(T)%6?3.2:0.;},[&](double){return Trim;});
    // Keel and stem are one squared timber. One line is its bed in the planking and the
    // other its shoe, from amidships to a head that stands over the rail.
    const double Keel=-.1*H.Deep;
    const V Flat(1,0,1),Fore=H.At(1.,0.),Knee=H.At(1.,.42)*Flat,Brow=H.At(1.,.78)*Flat,Head=H.At(1.,1.)*Flat+Lift(6);
    const V Bed[]={H.At(.55,0.)+Lift(1),H.At(.7,0.)+Lift(1),H.At(.84,0.)+Lift(1.5),H.At(.93,0.)+Lift(3),Fore+V(-6,0,3),Knee-V(7,0,0),Brow-V(7,0,0),Head-V(5,0,0)};
    const V Shoe[]={H.At(.55,0.)+Lift(Keel),H.At(.7,0.)+V(.4,0,Keel),H.At(.84,0.)+V(1.1,0,Keel),H.At(.93,0.)+V(2.2,0,1.15*Keel),
        Fore+V(-3,0,-5),Knee+V(3.8,0,0),Brow+V(5,0,0),Head+V(5,0,0)};
    constexpr double Step[]={0.,1.,2.,2.5,3.,3.5,4.,4.5,5.,6.,7.,7.};
    constexpr int Steps=UE_ARRAY_COUNT(Step)-1;
    Skin(Pen,5,Steps,false,
        [&](int I,int J)
        {
            // Down one side, round the shoe and up the other. Both ends are closed.
            constexpr double Sheer[]={0.,.8,1.,1.,.8,0.},Half[]={-2.7,-2.7,-1.6,1.6,2.7,2.7};
            const V In=Through(Bed,Step[J]/7.),Out=Through(Shoe,Step[J]/7.);
            if(J==Steps)return FMath::Lerp(In,Out,.5)+Lift(2.4);
            return FMath::Lerp(In,Out,Sheer[I])+V(0,J?Half[I]:0.,0);
        },
        [&](int I,int){return FPaint(Shade(Trim.Color,I%5==0?.66:I==2 || I==3?1.1:.9),Trim.Rough);});
    // A breasthook closes the bow, wide enough to stand a lamp on.
    Skin(Pen,4,2,false,
        [&](int I,int J)
        {
            const double U=1.-.5*I;
            const V Rail=H.At(FMath::Lerp(.9+.022*(1.-U*U),.99,.5*J),1.);
            return V(Rail.X,U*(Rail.Y-1.),Rail.Z-1.6+1.4*(1.-U*U));
        },
        [&](int,int){return FPaint(Umber.Color,.84f);});
}
// A clinker skiff that lies upside down, so all of her is seen from the keel. The planks
// are as thick as they look, and each shows its edge where it laps over the last. Keel,
// skeg and stem are one timber. Fresh is the share of the bottom, from the stern, that
// has its new paint, and on every plank the brush ran dry somewhere else. Forward of
// that, one strake on the side of +Y is still missing. 1164 triangles.
static void Skiff(const FPen& Pen,const FLines& H,FPaint Bottom,FPaint Strake,FPaint Trim,FPaint Bare,double Fresh)
{
    constexpr int Planks=6,Done=6,Rest=8,Open=3;
    constexpr double Seam[]={0.,.15,.32,.49,.66,.84,1.},Ajar=.66,Sunk=-2.4;
    constexpr float Wet=.3f;
    // How far a lap stands off. It closes in on the transom and is gone at the stem.
    auto Lap=[](double T){return 1.9*FMath::Min3(1.,.45+6.*T,9.*(1.-T));};
    for(double Hand:{-1.,1.})for(int K=0;K<Planks;++K)
    {
        const bool Short=K==Open && Hand>0.;
        const int Cols=K?2:1,Rows=Done+1+(Short?2:Rest);
        const double Dry=Fresh+.034*sin(2.3*K+1.6*Hand),Till=Short?Ajar:1.;
        const C Paint=(K<4?Bottom:Strake).Color,Wood=Mix(Bare.Color,Bleached.Color,.1+.35*FMath::Abs(sin(2.1*K+Hand)));
        // 0 is the foot of a lap, 1 its edge and 2 the far side of the plank.
        auto Place=[&](int I){return (Hand>0.?I:Cols-I)+2-Cols;};
        Skin(Pen,Cols,Rows,false,
            [&](int I,int J)
            {
                // The row at the end of the new coat is repeated, so paint ends in a line.
                const int Edge=Place(I);
                const double Brush=Dry+(Edge==2?-.008:.008);
                const double T=J<=Done?Brush*J/Done:FMath::Lerp(Brush,Till,double(J-Done-1)/(Rows-Done-1));
                if(Edge==2)return H.At(T,Hand*Seam[K+1]);
                if(!K)return H.At(T,0.);
                return H.At(T,Hand*(Seam[K]-.02),Edge?Lap(T):K==Open+1 && Hand>0.?Sunk:-.4);
            },
            [&](int I,int J)
            {
                const int Edge=Place(I);
                const double Gain=Edge==2?.84:Edge && K?1.06:.6;
                return J>Done?FPaint(Shade(Wood,Gain),Bare.Rough):FPaint(Shade(Paint,Gain),Wet);
            });
    }
    // The open strake shows the edge of the plank beside it, the dark inside her, three of
    // her frames and the butt of the plank that is to be made longer.
    const double Low=Seam[Open],High=Seam[Open+1]+.01;
    Skin(Pen,2,5,false,
        [&](int I,int J)
        {
            const double T=FMath::Lerp(Ajar-.02,1.,J/5.);
            return I?H.At(T,I==1?Low+.004:High,Sunk):H.At(T,Low-.006,-.15);
        },
        [&](int I,int){return I?FPaint(Shade(Umber.Color,.3),.9f):FPaint(Shade(Bare.Color,.8),Bare.Rough);});
    Skin(Pen,1,1,false,[&](int I,int J){return H.At(Ajar,I?Seam[Open+1]:Low-.02,J?Sunk:I?0.:Lap(Ajar));},
        [&](int,int){return FPaint(Mix(Bleached.Color,Straw.Color,.35),.96f);});
    for(double T:{.73,.82,.91})Skin(Pen,3,1,false,
        [&](int I,int J)
        {
            constexpr double Off[]={.0095,.0075,-.0075,-.0095};
            return H.At(T+Off[I],J?High:Low,I%3?-.5:Sunk);
        },
        [&](int I,int){return FPaint(Shade(Umber.Color,I%3?1.:.6),Umber.Rough);});

    // The keel runs out in a skeg below the transom, and bends up into the stem. One line
    // is its bed in the planking and the other its shoe, from the stern to over the rail.
    const double Keel=-.1*H.Deep,Brush=2.+(Fresh-.5)/.18;
    const V Flat(1,0,1),Heel=H.At(0.,0.),Fore=H.At(1.,0.),Knee=H.At(1.,.42)*Flat,Brow=H.At(1.,.78)*Flat,Crown=H.At(1.,1.)*Flat+Lift(4.5);
    const V Bed[]={Heel+V(-1.5,0,1),H.At(.25,0.)+Lift(1),H.At(.5,0.)+Lift(1),H.At(.68,0.)+Lift(1),H.At(.84,0.)+Lift(1.5),H.At(.93,0.)+Lift(3),
        Fore+V(-6,0,3),Knee-V(7,0,0),Brow-V(7,0,0),Crown-V(5,0,0)};
    const V Shoe[]={V(Heel.X-2.5,0,Keel),V(H.At(.25,0.).X,0,Keel),V(0,0,Keel),H.At(.68,0.)+V(.4,0,Keel),H.At(.84,0.)+V(1.1,0,Keel),H.At(.93,0.)+V(2.2,0,1.15*Keel),
        Fore+V(-3,0,-5),Knee+V(3.8,0,0),Brow+V(5,0,0),Crown+V(5,0,0)};
    const double Step[]={0.,0.,1.,2.,Brush,Brush,3.,3.5,4.,4.5,5.,5.5,6.,6.5,7.,7.5,8.,9.,9.};
    constexpr int Steps=UE_ARRAY_COUNT(Step)-1;
    Skin(Pen,5,Steps,false,
        [&](int I,int J)
        {
            // Down one side, round the shoe and up the other. Both ends are closed.
            constexpr double Sheer[]={0.,.8,1.,1.,.8,0.},Half[]={-2.7,-2.7,-1.6,1.6,2.7,2.7};
            const V In=Through(Bed,Step[J]/9.),Out=Through(Shoe,Step[J]/9.);
            if(J==Steps)return FMath::Lerp(In,Out,.5)+Lift(1.6);
            return FMath::Lerp(In,Out,Sheer[I])+V(0,J?Half[I]:0.,0);
        },
        [&](int I,int J)
        {
            const double Gain=I%5==0?.66:I==2 || I==3?1.1:.9;
            return J<5?FPaint(Shade(Bottom.Color,Gain),Wet):FPaint(Shade(Trim.Color,Gain),Trim.Rough);
        });
    // The transom is a board of its own over the ends of the planks, a little round outside.
    auto Stern=[&](double W,double Aft,double Proud){return H.At(0.,W,Proud)-V(Aft,0,0);};
    Skin(Pen,2,Planks,false,[&](int I,int J){return Stern(Seam[J],I==1?3.6:2.4,1.3)*V(1,1-I,1);},
        [&](int I,int J){return FPaint(Shade(Strake.Color,(I==1?1.02:.92)-.02*J),Wet);});
    Skin(Pen,2*Planks,2,false,
        [&](int I,int J)
        {
            constexpr double Aft[]={2.4,-1.2,-1.6},Proud[]={1.3,1.3,-.3};
            const int K=I-Planks;
            return Stern((K<0?-1.:1.)*Seam[FMath::Abs(K)],Aft[J],Proud[J]);
        },
        [&](int,int J){return FPaint(Shade(Strake.Color,J?.72:1.04),Wet);});
    // A varnished gunwale, round outside, with a shelf where it meets the planking. It is
    // closed behind the transom, and thins out into the stem.
    for(double Hand:{-1.,1.})Skin(Pen,4,13,false,
        [&](int I,int J)
        {
            constexpr double Run[]={0.,0.,.07,.15,.25,.36,.48,.6,.7,.79,.87,.93,.97,1.};
            constexpr double Out[]={-3.,3.1,4.,2.3,-3.6},Up[]={-5.6,-4.6,-1.,2.2,2.2};
            const int K=Hand>0.?I:4-I;
            const double T=Run[J],Slim=J==13?.25:1.-.36*FMath::Max(0.,T-.85)/.15;
            const V Way=(H.At(FMath::Min(1.,T+.01),Hand)-H.At(FMath::Max(0.,T-.01),Hand)).GetSafeNormal2D();
            const V Rail=H.At(T,Hand)-Way*(J?J>1?0.:2.8:3.9);
            return J?Rail+V(-Way.Y,Way.X,0)*(Hand*Out[K]*Slim)+Lift(Up[K]*Slim):Rail-Lift(1.2);
        },
        [&](int I,int)
        {
            const int K=Hand>0.?I:4-I;
            return FPaint(Shade(Trim.Color,K==0?.66:K==1?1.16:K==2?1.:.8),Trim.Rough);
        });
    // Her inside only shows from far down the beach, so it is as plain as it can be.
    Skin(Pen,6,8,false,[&](int I,int J){return H.At(.02+.97*J/8.,1.-I/3.,-3.2);},
        [&](int I,int){return FPaint(Shade(Bare.Color,.45+.2*FMath::Abs(1.-I/3.)),Bare.Rough);});
}
static void Thwarts(const FPen& Pen,const FLines& H,FPaint Coat)
{
    for(double T:{.2,.46,.7})
    {
        const V Rail=H.At(T,.86);
        Timber(Pen,1,[&](int End){return V((T-.5)*H.Long,(End?1.:-1.)*(Rail.Y-1.),Rail.Z-.12*H.Deep);},V::UpVector,
            [](int){return FVector2D(1.7,9.);},.8,[](int,int){return 0.;},[&](int,int Face){return FPaint(Shade(Coat.Color,Face?.8:1.05),Coat.Rough);},0);
    }
}
// An oar from its grip to the neck of the blade, which reaches on for another 45 cm.
// A leather collar keeps it in the rowlock and a button keeps it from sliding out.
// The blade lies flat, with the shaft running out in it as a rib, and turns up a
// little at the end. 210 triangles.
static void Oar(const FPen& Pen,V From,V To,FPaint Shaft,FPaint Tip)
{
    constexpr double Rung[]={0.,0.,.055,.055,.3,.3,.365,.365,.378,.378,1.},Gauge[]={0.,1.8,2.,2.7,2.8,3.2,3.2,4.2,4.2,2.6,1.9};
    auto Cut=[](double T){return int(FMath::RoundToInt(T*10.));};
    Sweep(Pen,10,6,[&](double T){return FMath::Lerp(From,To,Rung[Cut(T)]);},[&](double T){return Gauge[Cut(T)];},
        [&](double T){const int J=Cut(T);return J>4 && J<9?FPaint(Shade(Umber.Color,J>6?.7:1.),.7f):FPaint(Shade(Shaft.Color,J<3?.84:1.),.6f);});
    const V Way=(To-From).GetSafeNormal(),Side=Across(Way),Rise=Side^Way;
    Skin(Pen,8,6,true,
        [&](int I,int J)
        {
            // How far along, half its breadth, half its depth at the rib, how far up.
            constexpr double Spoon[][4]={{-7,1.9,1.9,0},{3,3.2,1.8,.1},{12,5.6,1.6,.3},{24,6.7,1.4,.9},{36,6.8,1.1,2.},{43,6.1,.8,2.9},{45,4.6,0,3.2}};
            const double A=-Tau*I/8.;
            return To+Way*Spoon[J][0]+Side*(Spoon[J][1]*cos(A))+Rise*(Spoon[J][2]*(I%4==2?1.:.6)*sin(A)+Spoon[J][3]);
        },
        [&](int I,int J){return FPaint(Shade(Tip.Color,(I%4==2?1.08:.92)*(J?1.:.8)),Tip.Rough);});
}

// Koi inlet. A bamboo lift net hangs over the shallows, raised for the day
// with the last of the catch still turning in it.
static void LiftNet(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Gantry=Kit.Panel(ENightPart::Timber,150),Yard=Kit.Paving();
    const V Leg[]={P.On(196,-84,-24),P.On(196,84,-24),P.On(48,0,-24)},Apex(120,0,250);
    for(const V& Foot:Leg)P.Brace(Gantry,Foot,Apex,7,7);
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const FPen Pen=P.Pen(Gantry);
    for(const V& Foot:Leg)
    {
        const V Stand[]={Foot,Apex+(Apex-Foot)*.1};
        Culm(Pen,Stand,6.8,5);
    }
    // The yard bows a little between its weight and its net.
    const V Heel(330,0,194),Tip(-190,0,335);
    const V Bowed[]={Heel,FMath::Lerp(Heel,Tip,.2)+Lift(3.5),Apex+Lift(5.),FMath::Lerp(Heel,Tip,.7)+Lift(7.),Tip};
    Culm(Pen,Bowed,6.4,8);
    for(int K=-1;K<=1;++K)Pen.Hoop(Apex+V(3.*K,0,2.*K),12,2.4,Rope,10,4,Bank(.25*Tau+.4*K));
    const V Weight=P.On(322,8,52);
    Cord(Pen,Heel+V(4,0,-4),Weight+Lift(17),0,1.7,Rope,2);
    Stone(P.Pen(Gantry,Weight-Lift(8)),V(21,17,25),1.,N.Rock,N.Crest);

    const V Hub=Tip-Lift(26);
    Cord(Pen,Tip,Hub,0,2.,Rope,1);
    auto Mesh=[&](double U,double W)
    {
        const double Bay=(1.-U*U)*(1.-W*W);
        return V(Hub.X+142.*U,142.*W,214.-88.*Bay-9.*(2.-U*U-W*W));
    };
    for(double U:{-1.,1.})for(double W:{-1.,1.})
    {
        const V Arm[]={Hub,FMath::Lerp(Hub,Mesh(U,W),.55)+Lift(30),Mesh(U,W)};
        Limb(Pen,Arm,3.6,2.2,Node,Cane,8,5);
    }
    const FPen Cloth=P.Silk(Gantry);
    constexpr int Cords=11,Span=12;
    for(int Set=0;Set<2;++Set)for(int K=0;K<Cords;++K)
    {
        const double Row=2.*K/(Cords-1)-1.,Half=K==0 || K==Cords-1?1.5:.85;
        Skin(Cloth,1,Span,false,
            [&](int I,int J)
            {
                const double T=2.*J/Span-1.,Off=(I?Half:-Half)/142.;
                return Set?Mesh(Row+Off,T):Mesh(T,Row+Off);
            },
            [&](int,int J)
            {
                const double T=2.*J/Span-1.;
                return FPaint(Shade(Rope.Color,.8),float(.3*(1.-T*T)*(1.-Row*Row)));
            });
    }
    for(int K=0;K<6;++K)
    {
        const V Spot=Mesh(.36*sin(2.6*K),.38*cos(1.9*K))+Lift(5.+1.8*(K%3));
        const FPen Fish=Cloth.Set(Spot,Swing(1.7*K)*Bank(.4*sin(2.*K)));
        const C Scale=Shade(K%2?Chalk.Color:N.Gem,.95),Trim=K%2?N.Gem:Chalk.Color;
        // One skin from the lips to the root of the tail, still bent with swimming. It is
        // pale below, with a shadow behind the gill.
        constexpr double Reach[]={17,13.4,7.6,.6,-6.4,-12.4,-15.4},Broad[]={0,2,3.9,4.6,3.4,1.5,.7},Deep[]={0,2.9,5.7,6.8,5,2.5,1.9};
        auto Curl=[&](double Away){return (K%2?2.4:-2.4)*(cos(.13*Away)-1.);};
        Oval(Fish,6,7,[&](int J){return V(Reach[J],Curl(Reach[J]),0);},[&](int J){return FVector2D(Broad[J],Deep[J]);},
            [&](int I,int J){return FPaint(Shade(Scale,I>0 && I<4?1.06:J==2?.72:.88),.29f);});
        const double Stern=Curl(-14.4),Wake=Curl(-28.);
        Fin(Fish,V(-14.4,Stern,-1.6),V(-14.4,Stern,1.6),V(-28,Wake,-8),V(-28,Wake,8),Scale,Trim,4,.29f);
        Fin(Fish,V(-6,Curl(-6.),4.4),V(6,Curl(6.),5),V(-11,Curl(-11.),12.5),V(0,0,12),Scale,Trim,2,.29f);
    }

    // The fisher's corner: a creel, a low stool and one warm lamp.
    Turned(P.Pen(Yard,P.On(176,-14,-3),P.Lie(176,-14)),{{17.,0.,Node},{25.,14.,Cane},{24.,24.,Cane},{24.,24.,Node},{15.,34.,Cane},{17.,38.,Node},{12.,38.,Soot},{0.,22.,Soot}},10);
    const FPen Stool=P.Pen(Yard,P.On(232,36,-2),P.Lie(232,36,.4));
    Timber(Stool,1,[](int End){return V(0,End?22:-22,24);},V::UpVector,[](int){return FVector2D(2.4,16.);},1.1,[](int,int){return 0.;},
        [](int,int Face){return FPaint(Shade(Drift.Color,Face?.8:1.04),.84f);});
    for(double Side:{-1.,1.})Stool.Box(V(0,15.*Side,12),V(13,2,12),Umber);
    Paper(P.Pen(Gantry,Apex+V(26,0,-46)),12.5,Tint(0xffbd62,1.f),true);
    Cord(Pen,Apex+V(26,0,-7),Apex+V(26,0,-22),0,1.2,Rope,1);
    // Its cord is made fast to a turn of rope round the yard.
    Bind(Pen,Apex+V(26,0,-2.3),V(-.964,0,.266),V::RightVector,FVector2D(6.4,6.4),1.9,10);
    for(const V& Foot:Leg)Swell(P,Yard,Foot.X,Foot.Y,32,26,.02*Foot.X,5,Shade(P.Ground(Foot.X,Foot.Y),1.04));
    P.Hush(48,0,70);
    P.Hush(190,0,130);
    Wrack(P,Yard,-900,900,-12,0);
}

// Koi inlet, further in. Festival lanterns set out to sea on a wish. The tide
// had other ideas and has parked the whole fleet here, still burning.
static void LanternFleet(FPlot& P)
{
    const int Water=P.Kit.Paving(),Shore=P.Kit.Paving();
    if(!P.Drawn)return;
    const FNature& N=P.Tone;
    const FBasin Basin{-16,-20,104,212,-.12,.6};
    const double Level=Pool(P,Water,Basin,N,.9,26);
    const uint32 Dyes[]={0xff8a5c,0xffc25e,0xf783a0,0xffe0a0,0x7fd9b4,0xff9d49};
    auto Raft=[&](const FPen& Pen,double R,int K,float Sway)
    {
        // The roughness of cloth is its sway, so afloat it rides the breeze.
        const C Glow=Tint(Dyes[K%6],.85f);
        auto Coat=[&](C Dyed,float Rough){return FPaint(Dyed,Sway>0.f?Sway:Rough);};
        const FPaint Lit=Coat(Glow,.5f),Hem=Coat(Shade(Glow,.6),.5f),Cap=Coat(Soot.Color,.8f);
        // Six folded petals keep the flame dry. They lie on the water and turn up at the tips.
        const C Petal=K%3?N.Shell:Mix(N.Shell,N.Lip,.45);
        Skin(Pen,18,2,true,
            [&](int I,int J)
            {
                const double A=Tau*I/18.;
                return J==2?Lift(1.2):J?Ray(A,(I%3?1.36:1.)*R,(I%3?.04:0.)*R+1.2):Ray(A,(I%3?2.05:1.2)*R,(I%3?.5:.12)*R);
            },
            [&](int I,int J){return Coat(Mix(Petal,N.Lip,J==2?.7:I%3?.22*J:.4+.12*J),.7f);});
        Turned(Pen,{{.62*R,2.4,Hem},{.9*R,.7*R+2.4,Lit},{.9*R,1.3*R+2.4,Lit},{.55*R,1.8*R+2.4,Hem},{.55*R,1.8*R+2.4,Cap},{0.,1.95*R+2.4,Cap}},8);
    };
    // Bearing and distance of every berth. They leave the seaward side open,
    // where the flagship lies in front of all their light.
    constexpr double Berth[][2]={{-.85,.68},{-.35,.5},{.3,.56},{.95,.6},{1.35,.74},{2.15,.72},{-1.42,.8},{-2.,.72},{-1.55,.42}};
    for(int K=0;K<9;++K)
    {
        const FVector2D Heart(Basin.X,Basin.Y),Spot=Heart+(Basin.Edge(Berth[K][0])-Heart)*Berth[K][1];
        Raft(P.Silk(Water,V(Spot.X,Spot.Y,Level+1.4),Swing(.8*K)),8.5+2.2*(K%3),K,.075f);
    }
    // Two arms of stragglers follow the swash away from the pool, each one
    // set down near the level where the last one lies.
    double X[]={-40,-40};
    for(int K=0;K<14;++K)
    {
        const int Arm=K%2;
        const double Y=(Arm?1.:-1.)*(276.+32.*(K/2)+9.*sin(4.*K))-20.,Before=X[Arm];
        double Best=1.e9;
        for(int Try=-12;Try<=12;++Try)
        {
            const double Here=Before+6.*Try,Error=FMath::Abs(P.Sand(Here,Y)+6.);
            if(Error<Best){Best=Error;X[Arm]=Here;}
        }
        const double Off=X[Arm]+30.*sin(1.7*K);
        const bool Tipped=K%7==3;
        Raft(P.Pen(Shore,P.On(Off,Y,Tipped?7.:.8),P.Lie(Off,Y,1.3*K)*(Tipped?Nod(1.35):FQuat::Identity)),7.5+1.8*(K%4),K+1,0.f);
        P.Hush(Off,Y,36);
    }
    // The flagship is a letter folded into a boat, and every crease in it is sharp.
    // Its sides part amidships, both ends draw up to a point and the middle of the
    // sheet is left standing as a peak.
    const FPen Boat=P.Silk(Water,V(Basin.X-38,Basin.Y+8,Level-1.5),Swing(1.25));
    const FPaint Sheet(Chalk.Color,.09f),Red(Vermilion.Color,.09f),Ink(Mix(Soot.Color,Chalk.Color,.3),.09f);
    const FPaint Flush(Mix(Sheet.Color,Vermilion.Color,.35),.09f);
    const V Peak(1,0,61);
    for(double Hand:{-1.,1.})
    {
        // The foot and the brim of one side at five stations, out from the middle and up.
        Skin(Boat,4,3,false,
            [&](int I,int J)
            {
                constexpr double Foot[][2]={{0,25.5},{0,0},{6.5,0},{0,0},{0,25.5}},Brim[][2]={{0,25.5},{12.5,21.5},{20,19},{12.5,21.5},{0,25.5}};
                const int K=Hand>0.?4-I:I;
                const double S=J?J<3?.74:1.:0.;
                return V(25.*(K-2),Hand*FMath::Lerp(Foot[K][0],Brim[K][0],S),FMath::Lerp(Foot[K][1],Brim[K][1],S));
            },
            [&](int,int J){return J<2?Sheet:Red;},true);
        auto Base=[&](int I){return I==1?V(0,9.5*Hand,13):V(Hand*(I?-23.:23.),0,10);};
        Skin(Boat,2,1,false,[&](int I,int J){return J?Peak:Base(I);},[&](int,int J){return J?Flush:Sheet;},true);
        // What was written on it still runs across the crease.
        for(int K=0;K<4;++K)Skin(Boat,2,1,false,
            [&](int I,int J)
            {
                const double In=I==1?0.:I && K==3?.55:.2;
                return FMath::Lerp(FMath::Lerp(Base(I),Base(1),In),Peak,.15+.12*K+.013*J)+V(0,.45*Hand,.1);
            },
            [&](int,int){return Ink;},true);
    }
    for(int K=0;K<7;++K)
    {
        const FVector2D E=Past(P,Basin,.9*K+.3,Level,9.+5.*(K%3));
        Find(P,Shore,E.X,E.Y,8.+3.*(K%3),K%3==2?1:K%2?0:3,N);
    }
    Wrack(P,Shore,-1100,1100,8,0);
}

// Pulled up for the afternoon with the oars shipped and the rollers waiting.
static void RowingBoat(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Boat=Kit.Panel(ENightPart::Timber,200),Yard=Kit.Paving();
    const FQuat Heel=P.Lie(24,0,.17)*Bank(.2);
    const V Seat=P.On(24,0,-4);
    Kit.Block(Boat,Seat+Heel.RotateVector(V(-6,0,29)),V(172,52,29),Heel);
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    // Her curves aim past the transom and past the stem, like those of the skiff.
    const FLines H{398,66,50,{V(.07,.51,0),V(.6,.22,0),V(.91,.05,0),V(1.,0,0),V(1.,0,0),V(.83,.04,0),V(.47,.2,0),V(.03,.72,0),V(-.49,1.5,0)}};
    const FPen Pen=P.Pen(Boat,Seat,Heel);
    const FPaint Teal(0x1f8c8a,.5f);
    Clinker(Pen,H,Teal,Cream,Vermilion,Drift);
    Thwarts(Pen,H,FPaint(Umber.Color,.84f));
    // The oars rest on the first and the last thwart, with their blades in the bow.
    Oar(Pen,V(-124,-27,40.2),V(112,-9,37.8),Straw,Vermilion);
    Oar(Pen,V(-130,22,40.3),V(102,11,37.9),Straw,Vermilion);
    // Their rowlocks stand on pads on the gunwale.
    for(double Hand:{-1.,1.})
    {
        const V Pad=H.At(.4,Hand)+V(0,-1.2*Hand,4.4);
        Pen.Box(Pad,V(7,2.8,1.4),Umber);
        Sweep(Pen,6,4,[&](double T){const double A=PI*(.9+1.2*T);return Pad+V(4.*cos(A),0,6.+4.4*sin(A));},
            [&](double T){return T<=0. || T>=1.?0.:1.05;},[&](double){return Iron;});
    }
    // The net lies heaped under the stern seat in soft folds, with its floats on it.
    const FPen Heap=Pen.Set(V(-118,2,13));
    auto Slump=[](int I,int J){return sin(.5*PI*I+1.7*J)+.6*sin(3.*Tau*I/16.-1.3*J);};
    Skin(Heap,16,4,true,
        [&](int I,int J)
        {
            constexpr double Out[]={1.02,1.,.8,.46,0.},Rise[]={-.35,.2,.66,.92,.98};
            const double A=Tau*I/16.,R=Out[J]*(1.+.06*Slump(I,J));
            return V(38.*R*cos(A),36.*R*sin(A),24.*(Rise[J]+(J && J<4?.05*Slump(I,J):0.)));
        },
        [&](int I,int J){return FPaint(Shade(Rope.Color,.5+.09*J+(J<4?.1*Slump(I,J):0.)),.96f);});
    constexpr double Float[][2]={{-27,-7},{-23,10},{23,-12},{27,5},{41,-5}};
    for(int K=0;K<5;++K)
    {
        const double X=Float[K][0],Y=Float[K][1],Top=24.*Key({.98,.95,.9,.78,.6,.2},FVector2D(X/38.,Y/36.).Size());
        const FPaint& Cork=K%2?Cream:Vermilion;
        Turned(Heap.Set(V(X,Y,Top+5.2),Swing(1.7*K)*Nod(.9+.3*K)),{{0.,-7.4,Cork},{5.2,-5.5,Cork},{7.5,0.,Cork},{5.2,5.5,Cork},{0.,7.4,Cork}},9);
    }
    Paper(Pen.Set(V(184,0,63)),10,Tint(0xffc062,1.f));
    // Bow line to a stake, and round logs to run her down again.
    const V Stake=P.On(322,44,30);
    Cord(P.Pen(Yard),Seat+Heel.RotateVector(V(206,0,58)),Stake,24,2.1,Rope,9);
    P.Pen(Yard).Rod(Stake-Lift(56),Stake+Lift(12),5,Umber);
    for(int K=0;K<3;++K)
    {
        const double X=-206.-62.*K,Y=16.*sin(2.*K);
        const V Roller[]={P.On(X,Y-64.,5),P.On(X+4.5*(K-1)+4.*sin(4.*K+1.),Y,5.5),P.On(X+9.*(K-1),Y+64.,5)};
        Snag(P.Pen(Yard),Roller,10,8.4,2.*K,(K%2?Umber:Drift).Color,(K%2?Drift:Bleached).Color,7,8);
        P.Hush(X,Y,92);
    }
    // Sand has settled along the bilge she leans on.
    Swell(P,Yard,14,8,176,72,.17,7,Shade(P.Ground(24,0),1.04));
    P.Hush(-40,0,120);
    P.Hush(90,0,120);
    for(int K=0;K<4;++K)Find(P,Yard,-60.+58.*K,-118.+9.*sin(5.*K),9,K%2?0:3,N);
    Wrack(P,Yard,-1300,1300,-26,0);
}

// An upturned skiff on trestles with half of her new coat on. The painter has
// only gone to fetch more vermilion.
static void BoatMender(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Boat=Kit.Panel(ENightPart::Timber,190),Yard=Kit.Paving();
    const V Seat=P.On(0,0);
    const FQuat Aim=Swing(.25*Tau+.24);
    // The gap under the hull is a real one, so only the feet of the trestles
    // stand in it.
    Kit.Block(Boat,Seat+Lift(87),V(164,50,29),Aim);
    for(double End:{-1.,1.})for(double Side:{-1.,1.})
        Kit.Block(Boat,Seat+Aim.RotateVector(V(104.*End,53.*Side,28)),V(12,8,30),Aim);
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    // Her curves aim past the transom and past the stem, so none of them straightens out on
    // the way there.
    const FLines H{372,60,46,{V(.13,.41,0),V(.56,.2,0),V(.85,.07,0),V(.985,.01,0),V(1.,0,0),V(.86,.05,0),V(.5,.22,0),V(.03,.7,0),V(-.49,1.33,0)}};
    Skiff(P.Pen(Boat,Seat+Lift(116),Aim*Bank(PI)),H,Vermilion,Cream,FPaint(Umber.Color,.55f),Drift,.56);
    // Squared timber, worn round at the arrises. All of it is shiny enough for the engraver
    // to lay a grain on it.
    auto Hewn=[](C Wood,float Rough){return [Wood,Rough](int,int Face){return FPaint(Shade(Wood,Face==4?1.2:Face%2?.88:1.),Rough);};};
    auto Sound=[](int,int){return 0.;};
    const FPen Pen=P.Pen(Boat,Seat,Aim);
    for(double End:{-1.,1.})
    {
        const V Bar[]={V(104.*End,-66,60),V(104.*End,66,60)};
        Timber(Pen,1,[&](int J){return Bar[J];},V::UpVector,[](int){return FVector2D(5.,6.);},1.2,Sound,Hewn(Umber.Color,.84f));
        for(double Side:{-1.,1.})
        {
            for(double Way:{-1.,1.})
            {
                const V Leg[]={V(104.*End+20.*Way,56.*Side,-12),V(104.*End+3.*Way,50.*Side,58)};
                Timber(Pen,1,[&](int J){return Leg[J];},V::RightVector,[](int){return FVector2D(4.,4.);},1.1,Sound,Hewn(Drift.Color,.84f),0);
            }
            // A rail let into each pair of legs keeps them from spreading.
            Pen.Box(V(104.*End,53.3*Side,20),V(12,2,4.2),FPaint(Umber.Color,.84f));
        }
    }
    const FPaint Teal(0x1f8c8a,.3f);
    const FPaint Tins[]={Vermilion,Cream,Teal};
    for(int K=0;K<3;++K)
    {
        const double X=-104.-20.*(K%2),Y=-58.+38.*K;
        const FPen Tin=P.Pen(Yard,P.On(X,Y,-1.5),P.Lie(X,Y));
        const FPaint& Dyed=Tins[K];
        const FPaint Wet(Dyed.Color,.22f);
        Glazed(Tin,{{11.,0.,Iron},{11.,16.4,Iron},{11.,16.4,Dyed},{12.1,17.5,Dyed},{12.,19.4,Dyed},{11.,20.,Dyed},{10.3,17.6,Wet},{0.,17.1,Wet}},14);
        if(K)
        {
            // Its wire handle is let down round one side.
            Sweep(Tin.Set(V::ZeroVector,Swing(2.2*K)),7,3,[](double T){const double A=PI*T;return V(12.6*sin(A),-12.2*cos(A),17.2-8.5*sin(A));},
                [](double){return .5;},[](double){return Iron;});
            continue;
        }
        // The brush still stands in the red.
        Turned(Tin.Set(V(3,2,15),FQuat::FindBetweenNormals(V::UpVector,V(7,5,24).GetSafeNormal())),{{2.5,0.,Brass},{2.3,6.,Brass},
            {2.3,6.,Straw},{1.2,9.,Straw},{1.7,17.,Straw},{1.1,24.,Straw},{0.,25.6,Straw}},7);
    }
    // Sample strokes on an offcut, and the plank that will close her last gap. On the ground
    // pale wood has to be a warm one, or the engraver would cut it like stone.
    const C Pine=Mix(Mix(Bleached.Color,Straw.Color,.5),Umber.Color,.25);
    const FPen Board=P.Pen(Yard,P.On(-158,84,1.2),P.Lie(-158,84,.5));
    Timber(Board,1,[](int J){return V(J?34:-34,0,0);},V::UpVector,[](int){return FVector2D(2.,15.);},.8,Sound,Hewn(Pine,.82f));
    for(int K=0;K<3;++K)Skin(Board,4,3,false,
        [&](int I,int J)
        {
            // Each stroke starts round and full and runs out in a ragged end.
            const double Aside=.5*I-1.,Fray=J==3?2.4*sin(4.3*I+2.*K):J?0.:2.*Aside*Aside;
            return V(-18.+18.*K+5.6*Aside*(J==3?.86:1.),1.5*sin(3.*K)-11.+22.*J/3.+Fray,I%4 && J%3?2.75:2.15);
        },
        [&](int I,int J){return FPaint(Shade(Tins[K].Color,I%2?1.04:J==3?.86:.94),Tins[K].Rough);});
    const V Spare[]={P.On(122,-170,1.8),P.On(116,-74,2.),P.On(110,22,2.),P.On(104,118,1.8)};
    Timber(P.Pen(Yard),3,[&](int J){return Spare[J];},V::UpVector,[](int){return FVector2D(2.2,8.);},.8,Sound,Hewn(Pine,.82f));
    // Drops of vermilion where the brush was carried back and forth.
    for(int K=0;K<9;++K)
    {
        const double X=-52.+17.*sin(2.7*K),Y=-150.+34.*K,R=3.2+2.1*(K%3);
        Skin(P.Pen(Yard,P.On(X,Y,1.7),P.Lie(X,Y,1.9*K)),9,1,true,
            [&](int I,int J){return J?Lift(.5):Ray(Tau*I/9.,R*(1.+.28*sin(2.3*I+K)+.2*sin(4.1*I)));},
            [&](int,int){return Vermilion;});
    }
    P.Hush(-125,5,140);
    P.Hush(0,-90,120);
    P.Hush(0,90,120);
    for(int K=0;K<3;++K)Find(P,Yard,-165.+8.*K,-150.+95.*K,9,K,N);
    Wrack(P,Yard,-1200,1200,-52,0);
}

// A turtle that looks along +X. Five warm plates lie round a small one at the
// crown, over a rim of little ones, and a dark seam sinks between any two. The
// mother can be walked up to and takes 1485 triangles, each of the young 222.
static void Turtle(const FPen& Pen,double S,C Rind,C Plate,C Hide)
{
    const bool Great=S>.5;
    // From under the rim to the crown: how far out and how high, how warm the
    // plate is there, and how much of the arch over neck and limbs it follows.
    // Nothing warm at all is a seam that runs right round, and less than nothing
    // is the shade beneath.
    struct FTier {double Out,Up,Warm,Arch;};
    constexpr FTier Carved[]={{.5,7,-1,.3},{.9,2.4,-1,1},{1.05,3.4,.2,1},{1.08,5.6,.34,1},{1.04,8.2,.4,.95},{.955,10.6,0,.7},{.915,13.2,.62,.45},
        {.79,17.9,.85,.12},{.63,22.2,1,0},{.46,25.6,1,0},{.335,27.2,.86,0},{.3,26.9,0,0},{.255,28.4,.9,0},{0,29.8,1,0}};
    constexpr FTier Plain[]={{.9,2,0,1},{1.07,6,.3,1},{.93,13,.85,.35},{.62,23,1,0},{.26,28.2,.9,0},{0,29.4,.9,0}};
    // Where the columns of one plate stand. The first runs down its seam.
    constexpr double Fine[]={0,.075,.3,.5,.7,.925},Half[]={0,.5};
    const TConstArrayView<FTier> Tiers=Great?TConstArrayView<FTier>(Carved):TConstArrayView<FTier>(Plain);
    const TConstArrayView<double> Beside=Great?TConstArrayView<double>(Fine):TConstArrayView<double>(Half);
    const int Per=Beside.Num();
    // There are two little plates in the rim to every great one.
    auto Seam=[&](int I,int J)
    {
        const double Out=Tiers[J].Out;
        return Tiers[J].Warm==0. || (Out>.32 && (I%Per==0 || (Great && Out>1. && I%Per==3)));
    };
    Skin(Pen,5*Per,Tiers.Num()-1,true,
        [&](int I,int J)
        {
            const FTier& Tier=Tiers[J];
            const double U=Beside[I%Per],A=Tau*(I/Per+U)/5.,Off=FMath::Abs(FMath::UnwindRadians(A));
            auto Near=[Off](double Place,double Wide){return exp(-FMath::Square((Off-Place)/Wide));};
            const double Arch=Tier.Arch*(6.5*Near(0.,.42)+4.5*Near(.86,.3)+2.5*Near(2.55,.3));
            const double Sunk=Tier.Warm>0. && Seam(I,J)?1.:0.,Full=Tier.Out>.4 && Tier.Out<.94 && Tier.Warm>0.?.9*sin(PI*U):0.;
            const double Out=Tier.Out-.022*Sunk;
            return V((34.+3.*cos(A))*cos(A)*Out,27.*sin(A)*(1.+.1*cos(A))*Out,Tier.Up-.8*Sunk+Full+Arch)*S;
        },
        [&](int I,int J)
        {
            const FTier& Tier=Tiers[J];
            if(Tier.Warm<0.)return FPaint(Shade(Rind,.55),.44f);
            if(Seam(I,J))return FPaint(Shade(Rind,Tier.Out>1.?1.25:.9),.44f);
            // A plate is still half rind beside its seam and palest down its middle.
            const bool Edge=Great && Tier.Out>.32 && Tier.Out<1. && (I%Per==1 || I%Per==5);
            return FPaint(Shade(Mix(Rind,Plate,Tier.Warm*(Edge?.55:1.)),(I%Per==Per/2?1.04:.97)+.002*Tier.Up),.44f);
        });

    const C Dark=Mix(Hide,Rind,.55);
    auto Paddle=[&](TConstArrayView<V> Knots,TConstArrayView<double> Wide,TConstArrayView<double> Deep)
    {
        // The rows close in on the tip, which rounds it off.
        const int Rows=Wide.Num()-1,Sides=Great?8:4;
        Oval(Pen,Rows,Sides,[&](int J){return Through(Knots,1.-pow(1.-double(J)/Rows,1.3))*S;},
            [&](int J){return FVector2D(Wide[J],Deep[J])*S;},
            [&](int I,int J)
            {
                // Scales on top, darker toward the tip, over a pale underside.
                const double Top=FMath::Max(0.,-sin(Tau*I/Sides));
                return FPaint(Shade(Mix(Hide,Dark,double(J)/Rows+.35*Top-.1),(I+J)%2?.95:1.05),.5f);
            });
    };
    const FPaint Wet(Soot.Color,.26f);
    for(double Side:{-1.,1.})
    {
        const V Arm[]={V(16,12.*Side,7),V(20,25.*Side,6.6),V(25,38.*Side,4.8),V(23,50.*Side,2.6),V(13,61.*Side,1.4)};
        const V Leg[]={V(-19,9.*Side,6),V(-27,15.*Side,5.6),V(-36,20.5*Side,3.6),V(-45,22.5*Side,1.8),V(-51,20.*Side,1.2)};
        const V Look=V(.26,.84*Side,.48).GetSafeNormal();
        if(!Great)
        {
            Paddle(Arm,{5.4,8.4,6.4,0.},{3.,2.4,1.4,0.});
            Paddle(Leg,{4.4,6.4,4.6,0.},{2.6,2.,1.2,0.});
            Turned(Pen.Set(V(46.5,4.9*Side,16.6)*S,FQuat::FindBetweenNormals(V::UpVector,Look)),{{2.2*S,-.3*S,Wet},{0.,1.5*S,Wet}},5);
            continue;
        }
        Paddle(Arm,{4.8,6.4,8.,8.6,8.,6.4,4.2,0.},{3.2,3.,2.7,2.3,1.9,1.4,.9,0.});
        Paddle(Leg,{4.2,5.6,6.6,6.1,4.3,0.},{2.8,2.6,2.2,1.7,1.1,0.});
        // Only the mother is close enough to look back, from under a heavy lid.
        const FPen Socket=Pen.Set(V(48.4,5.8*Side,16.3)*S,FRotationMatrix::MakeFromZX(Look,V::UpVector).ToQuat());
        Turned(Socket,{{2.4*S,-.6*S,Wet},{2.2*S,.9*S,Wet},{1.3*S,2.*S,Wet},{0.,2.35*S,Wet}},10);
        Skin(Socket,6,2,false,
            [&](int I,int J)
            {
                constexpr double Out[]={3.6,2.95,2.15},Up[]={.1,1.5,1.75};
                const double Turn=I/3.-1.;
                return Ray(1.9*Turn,Out[J],Up[J]*(1.-.5*Turn*Turn))*S;
            },
            [&](int,int J){return FPaint(Shade(Dark,J==2?.8:1.05),.5f);});
    }
    if(!Great)
    {
        Sweep(Pen,4,6,[&](double T){return V(30.+25.*T,0,11.+3.*sin(PI*T))*S;},[&](double T){return S*Key({4.4,6.6,7.6,5.2,0.},T);},
            [&](double){return FPaint(Hide,.6f);});
        return;
    }
    // Neck and head from under the shell to the beak: ahead, half its breadth,
    // its middle, then how far the crown and the jaw stand off that.
    constexpr double Hoops[][5]={{26,4.6,7.6,3.8,3.8},{34,5,8.2,4,4},{40,5.6,9.6,4.6,4.6},{43.6,7,11.9,6.4,5.4},{47.4,7.7,13.3,7.2,5.7},
        {51,6.4,13.1,6.1,4.7},{53.9,4.2,12.1,4.4,3.4},{55.7,1.9,10.9,2.3,1.6},{56.2,0,10.4,0,0}};
    // Degrees round it from the crown. Three in a row on either cheek draw the mouth.
    constexpr double Dial[]={90,122,150,176,192,202,230,270,310,338,348,364,390,418};
    Skin(Pen,14,8,true,
        [&](int I,int J)
        {
            const double* Hoop=Hoops[J];
            const double A=FMath::DegreesToRadians(Dial[I]),Up=sin(A),Full=J>3 && (I==4 || I==10)?.95:1.;
            return V(Hoop[0],Hoop[1]*cos(A)*Full,Hoop[2]+Hoop[Up>0.?3:4]*Up*Full)*S;
        },
        [&](int I,int J)
        {
            // Scales cap the brow, the jaw is pale and the beak is of horn.
            const double Cap=J>1 && J<6?I<2 || I==13?.34:I==2 || I==12?.18:0.:0.;
            const C Bare=Mix(Shade(Mix(Hide,Rind,Cap),I>5 && I<9?1.12:1.),Plate,J>5?.45:0.);
            return FPaint(J>3 && (I==4 || I==10)?Mix(Bare,Rind,.75):Bare,.6f);
        });
    Sweep(Pen,3,5,[&](double T){return V(-27.-12.*T,0,6.4-4.2*T)*S;},[&](double T){return S*Key({3.,2.3,1.3,0.},T);},
        [&](double){return FPaint(Hide,.5f);});
}
// An egg that somebody has left. It is soft and thin, and it tore round the top.
// 90 triangles.
static void Eggshell(const FPen& Pen,double R,double Phase)
{
    constexpr int Sides=9;
    // From the outside of its foot to the torn edge, then back down the inside.
    constexpr double Fall[]={0.,.72,1.35,2.,2.,1.1,0.},Full[]={1.,1.,1.,1.,.92,.9,.88};
    Skin(Pen,Sides,6,true,
        [&](int I,int J)
        {
            const double Torn=J==3 || J==4?.26*sin(2.6*I+Phase)+.2*sin(4.7*I+2.*Phase):0.;
            return Ray(Tau*I/Sides,R*Full[J]*sin(Fall[J]+Torn),-R*Full[J]*cos(Fall[J]+Torn));
        },
        [&](int I,int J){return FPaint(Shade(Chalk.Color,J<4?I%2?.95:1.:J==4?.94:.84),Chalk.Rough);});
}
// Paired scoops that flippers leave in damp sand. Each stroke digs a hollow
// and pushes up a low ridge behind it, and both run out into the beach.
static void Tracks(FPlot& P,int Id,TConstArrayView<V> Way,int Steps,double Half,C Damp)
{
    const FPen Pen=P.Pen(Id);
    for(int K=0;K<Steps;++K)
    {
        const V At=Through(Way,(K+.5)/Steps),On=(Through(Way,(K+.6)/Steps)-Through(Way,(K+.4)/Steps)).GetSafeNormal2D(),Off(-On.Y,On.X,0);
        for(double Side:{-1.,1.})
        {
            auto Line=[&](int I){return Side>0.?3-I:I;};
            auto Scoop=[&](int I,int J)
            {
                constexpr double Cut[]={.36,.12,-.18,-.4};
                return At+Off*(Side*Half*(.48+.38*J))+On*(Half*((J==1?Cut[Line(I)]:0.)-.17*J));
            };
            Skin(Pen,3,2,false,
                [&](int I,int J)
                {
                    const V Spot=Scoop(I,J);
                    return P.On(Spot.X,Spot.Y,J!=1 || Line(I)%3==0?-.8:Line(I)==1?1.:3.2);
                },
                [&](int I,int J)
                {
                    const V Spot=Scoop(I,J);
                    const C Dirt=P.Ground(Spot.X,Spot.Y);
                    return FPaint(J!=1 || Line(I)%3==0?Dirt:Line(I)==1?Shade(Damp,.85):Shade(Dirt,1.1),.88f);
                });
        }
    }
}

// The one night of the year that everybody keeps off the sand. A ribbon
// guards the nest and the young run down their mother's own trail.
static void TurtleNest(FPlot& P)
{
    const int Nest=P.Kit.Paving(),Brood=P.Kit.Paving();
    if(!P.Drawn)return;
    const FNature& N=P.Tone;
    // Jade and amber for the mother, and wet slate for the young. Neither can
    // be lost on a pale beach.
    const C Damp=Shade(N.Sand,.7),Rind=Mix(Tint(0x1b554c),N.Weed,.2),Plate=Mix(Tint(0xd4823a),N.Tip,.15),Hide=Mix(Tint(0x7db09c),N.Crest,.2);
    const C Slate=Tint(0x22303c),Sheen=Tint(0x4d7a78),Fresh=Tint(0x33505a);
    const FQuat Slope=P.Lie(226,24);
    const FPen Pen=P.Pen(Nest,P.On(226,24),Slope);
    const FPaint Crown(Shade(P.Ground(226,24),1.06),.9f);
    // The mound is patted round by hand, and runs out into the beach in whatever
    // colour the beach has there.
    auto Patted=[&](int I,int J)
    {
        constexpr double Out[]={66,57,44,28,13,0},Up[]={-6,3.2,9.2,13,14.7,15};
        const double A=Tau*I/18.;
        return Ray(A,Out[J]*(.95+.045*sin(2.*A+1.)+.03*sin(3.*A)),Up[J]);
    };
    Skin(Pen,18,5,true,Patted,
        [&](int I,int J)
        {
            const V Here=Slope.RotateVector(Patted(I,J));
            return FPaint(Shade(P.Ground(226.+Here.X,24.+Here.Y),1.+.02*FMath::Clamp(J-1,0,3)),.9f);
        });
    // The door. A lip of dug sand stands round it, and it darkens inward.
    Turned(Pen.Set(V(-34,-4,12.2),Nod(-.24)),{{21.,-3.6,Crown},{17.4,1.2,Crown},{14.6,1.4,FPaint(Damp,.9f)},{11.,.6,FPaint(Shade(Damp,.72),.9f)},
        {0.,.4,FPaint(Shade(Damp,.5),.9f)}},14);
    V Last=V::ZeroVector;
    for(int K=0;K<8;++K)
    {
        // The ring stays open towards the sea.
        const double A=.62+(Tau-1.24)*K/7.+PI;
        const V Foot=P.On(226.+82.*cos(A),24.+88.*sin(A),-14),Head=Foot+V(3.*cos(3.*K),3.*sin(2.*K),66);
        P.Pen(Nest).Rod(Foot,Head,2.2,K%2?Cane:Node,5);
        const V Tie=Head-Lift(9);
        if(K)Cord(P.Pen(Nest),Last,Tie,7,1.3,Vermilion,5);
        if(K%2)Skin(P.Silk(Nest,Tie),1,3,false,
            [&](int I,int J){return P.Breath()*(7.*J)+V(0,0,(I?1.:-1.)*(5.-1.5*J)-2.4*J);},
            [&](int,int J){return FPaint((K%4==1?Vermilion:Cream).Color,.02f+.16f*J);});
        Last=Tie;
    }
    // Empty shells on the doorstep.
    for(int K=0;K<5;++K)
        Eggshell(P.Pen(Nest,P.On(146.+9.*sin(4.*K),-6.+15.*K,2.6),Nod(.9*sin(7.*K))),4.3,K);

    const V Climb[]={V(-372,150,0),V(-210,92,0),V(-20,70,0),V(150,34,0)},Home[]={V(140,-4,0),V(10,-66,0),V(-140,-130,0),V(-204,-149,0)};
    Tracks(P,Nest,Climb,19,46,Damp);
    Tracks(P,Nest,Home,13,46,Damp);
    Turtle(P.Pen(Brood,P.On(-246,-158,-1),P.Lie(-246,-158,2.92)),1.32,Rind,Plate,Hide);
    for(int K=0;K<13;++K)
    {
        // They fan out as they go, and the slowest are still at the door.
        const double T=(K+.4)/13.,X=182.-500.*T+13.*sin(5.*K),Y=6.+(8.+170.*T)*sin(2.4*K-1.55);
        Turtle(P.Pen(Brood,P.On(X,Y,-.3),P.Lie(X,Y,PI+.5*sin(3.3*K))),.27,Slate,Sheen,Fresh);
    }
    // The wrack leaves a gate open, from the nest all the way to the water.
    P.Hush(-246,-158,120);
    P.Hush(-60,20,125);
    P.Hush(-190,35,155);
    P.Hush(-330,80,165);
    Wrack(P,Nest,-1200,1200,-36,300);
}

// A sun clock that has been right all summer. The brass sun has an open heart,
// and the light that falls through it lands on the golden shell, because this
// is worked out from the real one.
static void SunClock(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Gnomon=Kit.Panel(ENightPart::Timber,150),Dial=Kit.Paving();
    const V Foot=P.On(0,0),Head=Foot+Lift(178);
    P.Brace(Gnomon,Foot-Lift(20),Head,8,8);
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const V Light=P.Sunlight();
    // The heart of the shell lies a hand and a half over the sand.
    V Hour=Head;
    for(int Try=0;Try<8;++Try)Hour=Head+Light*((Head.Z-18.-P.Sand(Hour.X,Hour.Y))/-Light.Z);
    const double Radius=FVector2D(Hour-Foot).Size(),Noon=atan2(Hour.Y-Foot.Y,Hour.X-Foot.X);
    P.Hush(0,0,Radius+48.);

    // The ring looks into the light and stands on its lower rim. The pole bows
    // a little to meet it and wears a crisp collar of paint.
    const FPen Pen=P.Pen(Gnomon);
    const V Low=(Light*Light.Z-V::UpVector).GetSafeNormal();
    constexpr double Rung[]={0.,.12,.24,.35,.45,.45,.52,.52,.62,.62,.69,.69,.8,.9,1.,1.};
    auto Notch=[](double T){return int(FMath::RoundToInt(15.*T));};
    Grow(Pen,15,8,
        [&](double T){const double S=Rung[Notch(T)];return FMath::Lerp(Foot-Lift(24),Head+Low*23.,S)+V(5,-4,0)*sin(PI*S);},
        [&](double T,int I){return Notch(T)==15?0.:FMath::Lerp(9.5,4.8,Rung[Notch(T)])*(1.+.06*sin(2.6*I));},
        [&](double T,int I)
        {
            const int J=Notch(T);
            if(J==7 || J==8)return Vermilion;
            if(J>4 && J<11)return Cream;
            return FPaint(Shade(Mix(Drift.Color,Bleached.Color,Rung[J]),I%2?.76:1.04),.9f);
        });
    Pen.Globe(Head+Low*23.,V(6.4,6.4,6.4),Brass,10);
    const FPen Sun=Pen.Set(Head,FRotationMatrix::MakeFromXZ(Low,-Light).ToQuat());
    // One turned ring: a rolled rim, a channel of enamel and a bead about the
    // open heart. It is smooth all the way round and crisp where the parts meet.
    Turned(Sun,{{12.,-2.2,Brass},{20.8,-2.2,Brass},{20.8,-2.2,Brass},{23.,-.4,Brass},{22.2,2.2,Brass},{19.2,3.2,Brass},{19.2,3.2,Vermilion},
        {15.2,2.7,Vermilion},{15.2,2.7,Brass},{14.2,3.4,Brass},{12.3,2.4,Brass},{12.,-2.2,Brass}},24);
    // The rays are blades with a ridge down each face, long and short by turns.
    for(int K=0;K<10;++K)
    {
        const double A=Tau*(K+.5)/10.,Long=K%2?13.:23.;
        Skin(Sun.Set(Ray(A,21.5),Swing(A)),4,2,true,
            [&](int I,int J)
            {
                constexpr double Out[]={0.,.42,1.},Full[]={1.,.7,0.};
                return V(Long*Out[J],5.2*Full[J]*cos(.25*Tau*I),2.3*Full[J]*sin(.25*Tau*I));
            },
            [&](int,int J){return J==0?Vermilion:J==1?FPaint(Mix(Vermilion.Color,Brass.Color,.55),.42f,.28f):Brass;},true);
    }
    Swell(P,Dial,-2,3,66,56,.3,7,Shade(P.Ground(0,0),1.04));
    for(int K=0;K<4;++K)
        Stone(P.Pen(Dial,P.On(22.*cos(1.6*K+.4),22.*sin(1.6*K+.4),4)),V(15.+3.*(K%3),13,11.+4.*(K%2)),K*1.7,N.Rock,N.Crest);

    // Somebody rakes the ring under the hour stones every morning.
    constexpr double Tine[]={33.,16.,0.,-16.,-33.};
    auto Rake=[&](int I,int J){return Ray(Tau*I/40.,Radius+Tine[J]+2.5*sin(Tau*I/8.+J));};
    Skin(P.Pen(Dial),40,4,true,
        [&](int I,int J){const V At=Rake(I,J);return P.On(At.X,At.Y,J%4?1.5:-1.5);},
        [&](int I,int J){const V At=Rake(I,J);return FPaint(Shade(P.Ground(At.X,At.Y),J%4?J==2?1.08:.8:1.),.92f);});
    for(int K=0;K<12;++K)
    {
        const double A=Noon+Tau*K/12.,X=Foot.X+Radius*cos(A),Y=Foot.Y+Radius*sin(A);
        if(!K)
        {
            const FPen Slab=P.Pen(Dial,P.On(X,Y),P.Lie(X,Y,A));
            Stone(Slab,V(36,31,8),1.1,N.Rock,N.Crest);
            Cockle(Slab.Set(V(-15,0,5),Nod(-.12)),30,Tint(0xffc24a,.3f),Tint(0xfff0b4,.25f));
            continue;
        }
        const bool Quarter=K%3==0;
        Stone(P.Pen(Dial,P.On(X,Y),Swing(A)),Quarter?V(25,19,31):V(17.+3.*(K%2),15,12.+3.*(K%4)),2.1*K,N.Rock,Quarter?Chalk.Color:N.Crest);
        if(!Quarter)Find(P,Dial,X-31.*cos(A),Y-31.*sin(A),8,K%2?0:4,N);
        // A line of pebbles joins each quarter to the pole.
        for(int J=1;Quarter && J<7;++J)
        {
            const double R=Radius*(.17+.108*J)+3.*sin(2.2*J+K),Off=A+.02*sin(3.1*J+K);
            Pebble(P.Pen(Dial,P.On(Foot.X+R*cos(Off),Foot.Y+R*sin(Off))),7.+1.6*(J%3),J+K,N.Crest,N.Shell);
        }
    }
    Wrack(P,Dial,-1200,1200,-54,0);
}

// What is left of a landing stage. Its tenants face into the wind, as gulls do.
static void GullPosts(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Stage[]={Kit.Panel(ENightPart::Timber),Kit.Panel(ENightPart::Timber)},Shore=Kit.Paving();
    // Along the beach, height, lean forward and lean aside.
    constexpr double Post[7][4]={{-10,206,.03,-.05},{16,188,-.06,.03},{-8,214,.02,.07},{12,172,.08,-.04},{-14,190,-.05,-.09},{10,146,.1,.05},{-6,124,.05,-.13}};
    V Foot[7],Cap[7];
    FQuat Lean[7];
    for(int K=0;K<7;++K)
    {
        Foot[K]=P.On(250.-108.*K,Post[K][0]);
        Lean[K]=Nod(Post[K][2])*Bank(Post[K][3]);
        Cap[K]=Foot[K]+Lean[K].RotateVector(Lift(Post[K][1]));
        P.Brace(Stage[K>3],Foot[K]-Lift(24),Cap[K],13,13);
    }
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const V Wind=P.Breath();
    const double Upwind=atan2(-Wind.Y,-Wind.X);
    const C Slate=Tint(0x8ba2c2);
    for(int K=0;K<7;++K)
    {
        const double H=Post[K][1],R=15.-.4*K;
        const FPen Pen=P.Pen(Stage[K>3],Foot[K],Lean[K]);
        const FPaint Wet(Shade(Mix(Umber.Color,N.Weed,.5),.8),.6f);
        // The tide has worn the posts round. Dark checks run up the grain, like those of the
        // mast in the torn sail, and the birds have whitened the heads.
        const double Climb[]={-40.,24.,58.,H-26.,H-14.,H-14.,H-1.6,H,H+1.},Girth[]={R+1.,R+1.5,R,R-.5,R-1.,R-1.,R-1.4,R-3.4,0.};
        const FPaint Coats[]={Wet,Wet,Umber,Drift,Bleached,Chalk,Chalk,Chalk,Chalk};
        auto Rung=[](double T){return int(FMath::RoundToInt(8.*T));};
        Grow(Pen,8,10,[&](double T){return Lift(Climb[Rung(T)]);},[&](double T,int I){return Girth[Rung(T)]*(1.+.045*sin(2.6*I+1.7*K));},
            [&](double T,int I)
            {
                const FPaint& Coat=Coats[Rung(T)];
                return Toned(Coat,Rung(T)<5?I%2?.8:1.05:I%2?.94:1.);
            });
        for(int J=0;J<3;++J)Bind(Pen,V(0,0,(K<4?H-34.:58.)+4.2*J),V::UpVector,V::ForwardVector,FVector2D(R+.9,R+.9),2.2,12);
        if(K==1 || K==3 || K==4 || K==6)
            Perched(P.Pen(Stage[K>3],Cap[K],Swing(Upwind+.5*sin(2.6*K))),1.2+.08*(K%2),Slate);
        // Every tide banks a little sand and one stone against each foot.
        const double A=2.4*K,Far=R+18.;
        P.Hush(Foot[K].X,Foot[K].Y,44);
        Swell(P,Shore,Foot[K].X-7.*cos(A),Foot[K].Y-7.*sin(A),56,46,A,8,Shade(P.Ground(Foot[K].X,Foot[K].Y),1.04));
        Stone(P.Pen(Shore,P.On(Foot[K].X+Far*cos(A),Foot[K].Y+Far*sin(A))),V(19.+4.*(K%2),15,13.+4.*(K%3)),A,N.Rock,N.Crest);
    }
    for(int K=0;K<3;++K)Cord(P.Pen(Stage[0]),Cap[K]-Lift(30),Cap[K+1]-Lift(30),26,2.3,Rope,9);
    Cord(P.Pen(Stage[1]),Cap[4]-Lift(132),P.On(-262,92,2),12,2.3,Rope,8);
    // A forged arm turns up at its end, so the lantern cannot slip off. A plate covers the hole
    // where it goes into the post.
    const FPen Hook=P.Pen(Stage[0],Cap[0]);
    const V Arm[]={V(0,-9,-19.5),V(0,-20,-19.5),V(0,-29,-17.6),V(0,-35,-14.4),V(0,-39.5,-11),V(0,-39,-5.5)};
    Sweep(Hook,8,6,[&](double T){return Through(Arm,T);},[](double T){return T<1.?2.7-1.1*T:0.;},[](double){return Iron;});
    Glazed(Hook.Set(V(0,-13.2,-19.5),Bank(.25*Tau)),{{4.4,-1.2,Iron},{4.2,1.4,Iron},{2.5,3.2,Iron}},9);
    Cord(Hook,V(0,-34,-15),V(0,-34,-27),0,1.2,Rope,1);
    Paper(Hook.Set(V(0,-34,-53)),13.5,Tint(0xffbd62,1.f),true);
    Soaring(P.Silk(Stage[1],V(-210,-176,318),Swing(Upwind+.12)*Bank(.12)),1.3,Slate);
    Soaring(P.Silk(Stage[1],V(-20,204,392),Swing(Upwind-.2)*Bank(-.16)),1.15,Slate);
    Wrack(P,Shore,-1200,1200,2,0);
}

// Net floats from the deep-water boats, blown in one breath each and none of
// them broken yet.
static void GlassFloats(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    struct FOrb {double X,Y,R; uint32 Hex;};
    constexpr FOrb Orbs[]={{16,-8,41,0x17907f},{-36,66,31,0x2f6fd0},{38,-88,27,0xe8893a},{-62,-38,17,0x7ad0b8},{84,58,19,0x8a5fd6},
        {-96,22,13,0xf0c25a},{-20,138,15,0xe5607f},{-118,96,11,0x3fc0d0},{92,-40,12,0xf5efe0},{-72,-122,14,0x2f6fd0}};
    const int Large=Kit.Panel(ENightPart::Glass,110),Shore=Kit.Paving();
    for(int K=0;K<3;++K)
    {
        const FOrb& Orb=Orbs[K];
        Kit.Block(Large,P.On(Orb.X,Orb.Y,.74*Orb.R),V(.78,.78,.9)*Orb.R);
    }
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const V Sunray=P.Sunlight();
    int Index=0;
    for(const FOrb& Orb:Orbs)
    {
        const bool Big=Index<3;
        // Cut to the same half centimetre whatever its size, so every one of them
        // is as round as the next. The part that lies in the sand is left out.
        const int Sides=FMath::CeilToInt(3.14*sqrt(Orb.R)),Rows=FMath::RoundToInt(.43*Sides);
        const C Deep=Mix(Tint(Orb.Hex,.12f),N.Gem,.22),Pale=Mix(Shade(Deep,1.9),Chalk.Color,.3);
        C Core=Mix(Shade(Deep,2.6),Cream.Color,.35);
        Core.A=.05f;
        const V Seat=P.On(Orb.X,Orb.Y,.78*Orb.R);
        const FQuat Tilt=Swing(1.3*Index)*Nod(.5);
        const V Mouth=Tilt.RotateVector(V::UpVector);
        auto Glass=[&](int I,int J)
        {
            const double B=PI*(.86*J/Rows-.36);
            return Ray(Tau*I/Sides,cos(B),sin(B));
        };
        // The glass pales towards its seal. Sunlight gathers where it leaves the
        // ball again, low on the side that looks away from the sun.
        Skin(P.Pen(Big?Large:Shore,Seat),Sides,Rows,true,[&](int I,int J){return Glass(I,J)*Orb.R;},
            [&](int I,int J)
            {
                const V Out=Glass(I,J);
                const double Near=.5+asin(FMath::Clamp(Out|Mouth,-1.,1.))/PI,Caught=FMath::Square(FMath::Max(0.,Out|Sunray));
                return FPaint(Mix(Mix(Deep,Pale,Near*Near),Core,.8*Caught*Caught),.06f,.1f);
            });
        // The seal where the pipe came off.
        const FPen Pen=P.Pen(Big?Large:Shore,Seat,Tilt);
        Turned(Pen.Set(V(0,0,.96*Orb.R)),{{.25*Orb.R,0.,FPaint(Pale,.2f)},{.19*Orb.R,.095*Orb.R,FPaint(Pale,.2f)},{0.,.12*Orb.R,FPaint(Pale,.2f)}},Big?12:9);
        ++Index;
        if(!Big)continue;

        // The big ones wear their netting. A rope on glass only ever shows its
        // back, so two faces lie close against the ball and nothing is under them.
        auto Lash=[&](int Steps,const auto& Course)
        {
            Skin(Pen,2,Steps,false,
                [&](int I,int J)
                {
                    const double U=double(J)/Steps;
                    const V Out=Course(U),Along=Course(U+.01)-Course(U-.01);
                    return Out*(Orb.R+(I==1?1.9:-.3))+(Along^Out).GetSafeNormal()*(1.7*(I-1.));
                },
                [&](int I,int J){return FPaint(Shade(Rope.Color,(J%2?.9:1.06)*(I==1?1.:.8)),.92f);});
        };
        constexpr double High=.42,Wide=.9075;
        for(int K=0;K<3;++K)Lash(Sides,[&](double U){return Ray(Tau*(K+.5)/6.,cos(Tau*U),sin(Tau*U));});
        for(double S:{-1.,1.})Lash(Sides,[&](double U){return Ray(Tau*U,Wide,S*High);});
        // A becket goes round the seal, and a knot sits on every upper crossing.
        Lash(12,[](double U){return Ray(Tau*U,.3,.954);});
        for(int K=0;K<6;++K)
        {
            const V Out=Ray(Tau*(K+.5)/6.,Wide,High);
            Turned(Pen.Set(Out*(Orb.R+.3),FQuat::FindBetweenNormals(V::UpVector,Out)),{{3.,0.,Rope},{2.2,2.,Rope},{0.,2.8,Rope}},5);
        }
    }
    // Their net. The backwash has dragged it out from under them, soft folds,
    // head rope, corks and all. U runs inland and W along the beach.
    auto Lay=[&](double U,double W,double Above)
    {
        const double Fold=FMath::Max(0.,sin(2.7*U+1.9*W+.8));
        return P.On(-44.+128.*U+15.*sin(2.2*W+.6)-20.*W*W,6.+122.*W*(1.-.16*U)+13.*sin(2.4*U+.4),Above+4.*Fold*Fold);
    };
    for(int K=1;K<=10;++K)for(double Way:{-1.,1.})
    {
        // Twine only ever crosses a net on the slant, from hem to hem.
        const double S=K/2.75-2.,From=FMath::Max(-1.,S-1.),Till=FMath::Min(1.,S+1.);
        const int Rows=FMath::CeilToInt(4.*(Till-From));
        auto Twine=[&](double T){const double U=FMath::Lerp(From,Till,T);return Lay(U,Way*(S-U),1.2);};
        Skin(P.Pen(Shore),2,Rows,false,
            [&](int I,int J)
            {
                const double T=double(J)/Rows;
                const V Side=((Twine(T+.02)-Twine(T-.02))^V::UpVector).GetSafeNormal();
                return Twine(T)+Side*(1.5*(I-1.))+Lift(I==1?1.7:0.);
            },
            [&](int I,int){return FPaint(Shade(Rope.Color,I==1?1.:.78),.92f);});
    }
    // Once round the four sides as S goes from 0 to 4.
    auto Hem=[&](double S)
    {
        return Lay(FMath::Clamp(2.-2.*FMath::Abs(S-1.5),-1.,1.),FMath::Clamp(2.-2.*FMath::Abs(S-2.5),-1.,1.),2.8);
    };
    Sweep(P.Pen(Shore),32,3,[&](double T){return Hem(4.*T);},[&](double){return 2.3;},
        [&](double T){return FPaint(Shade(Rope.Color,FMath::RoundToInt(32.*T)%2?.86:1.05),.92f);});
    for(int K=0;K<9;++K)
    {
        // Turned corks, fuller in the middle and cut off square.
        const V Low=Hem(.24+.43*K),Span=Hem(.33+.43*K)-Low;
        const double Long=Span.Size();
        const FPaint Coat=K%3==1?Vermilion:Cream,Cut(Shade(Coat.Color,.8),Coat.Rough);
        Turned(P.Pen(Shore,Low,FQuat::FindBetweenNormals(V::UpVector,Span/Long)),{{0.,-.3,Cut},{4.3,0.,Cut},{4.3,0.,Coat},{5.3,.5*Long,Coat},
            {4.3,Long,Coat},{4.3,Long,Cut},{0.,Long+.3,Cut}},8);
    }
    for(int K=0;K<3;++K)
        Swell(P,Shore,Orbs[K].X-.2*Orbs[K].R,Orbs[K].Y,1.35*Orbs[K].R,1.2*Orbs[K].R,2.*K,.17*Orbs[K].R,Shade(P.Ground(Orbs[K].X,Orbs[K].Y),1.04));
    for(int K=0;K<4;++K)Find(P,Shore,-214.+9.*K,-165.+98.*K,10,K%2?1:0,N);
    P.Hush(-40,0,190);
    Wrack(P,Shore,-1400,1400,-18,0);
}

// Saltglass. Brine moves down from pan to pan and turns from sky to rose
// before it turns to salt. The rakers keep a hat on a cane to mark their row.
static void SaltPans(FPlot& P)
{
    const int Pans=P.Kit.Paving(),Salt=P.Kit.Paving();
    if(!P.Drawn)return;
    const FNature& N=P.Tone;
    const FPen Pen=P.Pen(Pans);
    const C Crust=Mix(N.Sand,Tint(0xf8fcff),.62);
    const uint32 Brine[]={0xef9fb2,0xf7d9d6,0xb6a6ea,0xa4e3ea,0x64bfdc,0xf4c78e};
    // The brine is level, so each pan stands as high as the highest sand under
    // its rim. The lower row comes first, the upper one drains into it.
    constexpr double Deep=70.,Long=76.;
    constexpr int Sides=16;
    double Level[6];
    auto Middle=[](int K){return FVector2D(K<3?-122.:62.,(K%3-1)*196.+(K<3?-38.:38.));};
    // A square with worn corners, Out beyond the brine.
    auto Rim=[&](int K,double A,double Out)
    {
        auto Worn=[](double S){return S<0.?-pow(-S,.35):pow(S,.35);};
        return Middle(K)+FVector2D((Deep+Out)*Worn(cos(A)),(Long+Out)*Worn(sin(A)));
    };
    for(int K=0;K<6;++K)
    {
        Level[K]=-1.e9;
        for(int I=0;I<Sides;++I)
        {
            const FVector2D E=Rim(K,Tau*I/Sides,0.);
            Level[K]=FMath::Max(Level[K],P.Sand(E.X,E.Y)+3.);
        }
    }
    for(int K=0;K<6;++K)
    {
        const FVector2D Heart=Middle(K);
        const C Hue=Mix(Tint(Brine[K],.05f),N.Shallow,.22);
        Skin(Pen,Sides,3,true,
            [&](int I,int J)
            {
                constexpr double Inset[]={1.04,.82,.45,0.};
                const FVector2D E=Heart+(Rim(K,Tau*I/Sides,0.)-Heart)*Inset[J];
                return V(E.X,E.Y,Level[K]);
            },
            [&](int I,int J)
            {
                const double Dry=J?J==1?.12+.24*(I%3):0.:.85;
                return FPaint(Mix(Shade(Hue,J==3?.9:1.),Chalk.Color,Dry),J?.07f:.5f,J?.15f:0.f);
            });
        // Banks of salt and sand, patted up by hand. They slope away as far as
        // the beach falls, but never into a neighbour.
        auto Heaped=[&](int I,int J)
        {
            const double A=Tau*I/Sides,Pat=sin(2.7*I+1.9*K);
            const FVector2D E=Rim(K,A,0.);
            const double Drop=FMath::Max(0.,Level[K]-P.Sand(E.X,E.Y));
            const bool Shared=(K>2 && cos(A)<-.6) || (K%3<2 && sin(A)>.6) || (K%3>0 && sin(A)<-.6);
            const double Foot=FMath::Min(15.+1.2*Drop,Shared?23.:48.);
            const double Out[]={Foot,.5*(Foot+10.)+1.5*Pat,10.+1.5*Pat,3.+Pat,-5.};
            const FVector2D At=Rim(K,A,Out[J]);
            const double Dirt=P.Sand(At.X,At.Y),Top=Level[K]+4.6+1.1*Pat;
            const double Rise[]={Dirt-2.,FMath::Max(Dirt+1.,FMath::Lerp(Dirt,Top,.56)),Top-1.,Top,Level[K]-2.};
            return V(At.X,At.Y,Rise[J]);
        };
        Skin(Pen,Sides,4,true,Heaped,
            [&](int I,int J)
            {
                const V At=Heaped(I,J);
                constexpr double Salted[]={0.,.6,1.,1.,1.},Gain[]={1.,.93,1.,1.04,.8};
                return FPaint(Shade(Mix(P.Ground(At.X,At.Y),Crust,Salted[J]),Gain[J]*(I%2?.96:1.03)),.9f);
            });
        if(K>2)
        {
            // A cane through the bank with a red paddle to shut it.
            const double Flow=Heart.Y-22.,Lip=Heart.X-Deep;
            const V Tap(Lip+6.,Flow,Level[K]+3.),Spout(Lip-55.,Flow+2.,FMath::Min(Level[K-3]+13.,Level[K]-3.));
            const V Pipe[]={Tap,Spout};
            Culm(Pen,Pipe,4.6,2);
            // It is cut off square where the brine runs out, and is dark inside.
            Turned(Pen.Set(Spout,FQuat::FindBetweenNormals(V::UpVector,(Spout-Tap).GetSafeNormal())),
                {{3.9,-.3,Straw},{2.7,-.3,Straw},{2.5,-6.,Soot},{0.,-6.,Soot}},7);
            Pen.Box(V(Lip-5.,Flow,Level[K]+9.),V(1.6,11,9),Vermilion);
            Pen.Rod(V(Lip-5.,Flow-19.,Level[K]+20.),V(Lip-5.,Flow+19.,Level[K]+20.),1.9,Umber,5);
            for(double Side:{-1.,1.})Pen.Rod(V(Lip-5.,Flow+15.*Side,Level[K]-4.),V(Lip-5.,Flow+15.*Side,Level[K]+24.),1.9,Umber,5);
            Pen.Rod(Spout+Lift(-1.),Spout+V(-6,0,-14),1.7,FPaint(Tint(Brine[K],.05f),.08f,.15f),4);
        }
        // Salt blooms in the corner that dried first.
        const double Bloom=FMath::Min(1.,.3+P.Air.Weight[6]);
        Cluster(P,Salt,V(Heart.X+Deep-17.,Heart.Y+(K%2?1.:-1.)*(Long-18.),Level[K]-2.),21.*Bloom,5,Mix(N.Gem,Hue,.4),Tint(0xf4ffff,.35f));
    }
    // Raked salt slumps while it drains, so no heap keeps a perfect point.
    for(int K=0;K<5;++K)
    {
        const double X=186.+10.*(K%2),Y=-250.+122.*K,S=.86+.1*(K%3);
        Skin(P.Pen(Salt,P.On(X,Y)),9,4,true,
            [&](int I,int J)
            {
                constexpr double Out[]={44.,30.,16.5,6.,0.},Up[]={-9.,8.,28.,42.,45.};
                const double A=Tau*I/9.,R=S*Out[J]*(1.+.11*sin(2.4*I+1.7*K));
                return V(R*cos(A)+.06*S*Up[J]*sin(2.*K),R*sin(A),S*Up[J]);
            },
            [&](int I,int J){return FPaint(J?Shade(Mix(Tint(0xdcf0f8),Tint(0xffffff),J/3.),I%2?.95:1.):P.Ground(X,Y),.66f);},true);
    }
    const V Cane0=P.On(214,-190,-14),Peg=Cane0+V(3,2,136);
    P.Pen(Salt).Rod(Cane0,Peg,2.6,Cane,6);
    Turned(P.Pen(Salt,Peg-Lift(15),Nod(.3)*Bank(.12)),{{28.,0.,Node},{26.,2.,Node},{26.,2.,Straw},{13.5,9.6,Straw},
        {13.5,9.6,Vermilion},{10.5,11.4,Vermilion},{10.5,11.4,Straw},{8.,13.,Straw},{0.,17.,Straw}},12);
    // The rake rests its head on the tallest heap.
    const V Butt=P.On(246,140,2),Teeth=P.On(192,9,33);
    P.Pen(Salt).Rod(Butt,Teeth,2.1,Drift,6);
    P.Pen(Salt).Box(Teeth,V(4,24,5),Umber,Swing(atan2(Butt.Y-Teeth.Y,Butt.X-Teeth.X)));
    for(int K=0;K<4;++K)Find(P,Salt,-264.+6.*K,-230.+150.*K,10,K%2?0:2,N);
}

// Moon Steps. Generations of supper have made a hill of shells. Someone keeps
// it as tidy as a roof, with the best one on top and here and there a pearl.
static void Midden(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Heap=Kit.Panel(ENightPart::Masonry,220),Shore=Kit.Paving();
    Kit.Block(Heap,P.On(0,0,20),V(66,66,35));
    Kit.Block(Heap,P.On(0,0,58),V(38,38,18));
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    constexpr double Tall=80.;
    const FPen Pen=P.Pen(Heap);
    // U runs from the crown to the foot, which is anything but a circle.
    auto Dome=[&](double A,double U)
    {
        const double R=128.*U*(1.04+.05*sin(2.*A+.7)+.03*sin(3.*A));
        return P.On(R*cos(A),R*sin(A),Tall*pow(FMath::Max(0.,1.-U*U),.8));
    };
    const C Crushed=Mix(Mix(N.Shell,Chalk.Color,.3),P.Ground(0,0),.4);
    Skin(Pen,18,5,true,
        [&](int I,int J){constexpr double Ring[]={1.06,.92,.74,.5,.24,0.};return Dome(Tau*I/18.,Ring[J])-Lift(J?0.:5.);},
        [&](int I,int J){return FPaint(Shade(Crushed,(I+J)%2?.62:.8),.88f);});
    // Broken shell, trodden flat around it and lost in the sand.
    Skin(P.Pen(Shore),18,2,true,
        [&](int I,int J){return Dome(Tau*I/18.,J?J==1?1.17:.98:1.33+.1*sin(2.6*I))+Lift(J?J==1?1.8:-3.:-1.5);},
        [&](int I,int J)
        {
            const V Foot=Dome(Tau*I/18.,1.33);
            return FPaint(J?Mix(P.Ground(Foot.X,Foot.Y),Crushed,J==1?.4+.3*(I%2):.9):P.Ground(Foot.X,Foot.Y),.9f);
        });
    // The courses overlap like tiles, every fan over the hinges below it. Where
    // one tile is missing a pearl keeps its place.
    constexpr double Hinge[]={.927,.842,.747,.643,.532,.413,.288,.166};
    constexpr int Tiles[]={23,21,19,16,14,11,8,5};
    int Laid=0;
    for(int J=0;J<8;++J)for(int K=0;K<Tiles[J];++K)
    {
        const double A=Tau*(K+.5*J+P.Vary(-.1,.1))/Tiles[J],U=Hinge[J]+P.Vary(-.012,.012);
        const V Seat=Dome(A,U),Down=Dome(A,U+.06)-Seat,Along=Dome(A+.06,U)-Dome(A-.06,U);
        if(++Laid%15==7)
        {
            // It is set into the heap, so it needs no back.
            Skin(Pen.Set(Seat+Down+Lift(3.5),FRotationMatrix::MakeFromXY(Down,Along).ToQuat()),12,3,true,
                [](int I,int Row){const double B=PI*(Row/4.5-1./6.);return Ray(Tau*I/12.,6.5*cos(B),6.5*sin(B));},
                [](int,int){return FPaint(0xf6ecff,.14f,.1f,.55f);});
            continue;
        }
        const FQuat Lie=FRotationMatrix::MakeFromXY(Down,Along).ToQuat()*Swing(P.Vary(-.16,.16))*Nod(-.28);
        Scallop(Pen.Set(Seat,Lie),P.Vary(20.,24.),Mix(J%2?N.Shell:Mix(N.Shell,N.Lip,.3),Chalk.Color,P.Vary(0.,.6)),Mix(N.Lip,N.Gem,P.Vary(0.,.5)),5);
    }
    // A tall spiral stands on the crown, with colour in its seams. Its mouth looks out to sea.
    const C Ivory=Mix(N.Shell,Chalk.Color,.6);
    Spire(Pen.Set(V(0,0,Tall-7.),Nod(-.1)*Swing(.375*Tau)),15.5,50.,6.,.7,5,12,3,
        [&](double U,double){return FPaint(Mix(Ivory,N.Gem,FMath::Square(1.-sin(PI*U))),.36f);},FPaint(Shade(N.Gem,.55),.36f));
    // A spiral of night lights winds out of the marsh and round the hill.
    const double Marsh=FMath::Min(1.,1.5*P.Air.Weight[7]+.1);
    for(int K=0;K<17;++K)
    {
        const double A=-.9+.34*K,Far=148.+2.6*K;
        Nightcap(P.Pen(Shore,P.On(Far*cos(A),Far*sin(A)),Swing(A)*Nod(.12)),(5.2+.42*K)*Marsh,N);
    }
    const FPen Basket=P.Pen(Shore,P.On(96,-158,-2),P.Lie(96,-158));
    Turned(Basket,{{19.,0.,Node},{27.,15.,Cane},{29.,28.,Node},{29.,28.,Cane},{30.,32.,Cane},{26.,32.,Cane},{26.,31.,Soot},{0.,24.,Soot}},11);
    for(int K=0;K<4;++K)Scallop(Basket.Set(V(9.*cos(1.7*K),9.*sin(1.7*K),27),Swing(1.7*K+PI)*Nod(-.5)),13,N.Shell,N.Lip);
    for(int K=0;K<9;++K)
    {
        const double A=2.39996*K+.5,Far=164.+7.*(K%5);
        Find(P,Shore,Far*cos(A),Far*sin(A),9.+2.*(K%3),K%3==2?4:0,N);
    }
    P.Hush(0,0,205);
    P.Hush(96,-158,62);
    Wrack(P,Shore,-1300,1300,-48,0);
}

// Below Pearl Keep. The old clam the divers never take from. It watches the
// sea, so they leave their basket behind its back and tell it nothing.
static void GiantClam(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Clam=Kit.Panel(ENightPart::Masonry,240),Shore=Kit.Paving();
    const V Seat=P.On(-4,6,25);
    const FQuat Aim=Swing(.5);
    Kit.Block(Clam,Seat+Aim.RotateVector(V(30,0,2)),V(40,64,30),Aim);
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const FBasin Basin{8,0,114,182,.12,2.2};
    const double Level=Pool(P,Shore,Basin,N,1.1,26);
    constexpr double Size=74.;
    constexpr int Folds=7,Cols=6*Folds;
    const C Bark=Mix(N.Rock,N.Crest,.35),Lip=Mix(N.Shell,Chalk.Color,.5),Velvet=Mix(Tint(0x233a9c,.12f),N.Gem,.35),Fringe=Mix(Tint(0x35d0c6,.4f),N.Gem,.3);
    // The fan is thrown into deep folds. Three columns round off every trough and three
    // every crest, each at its own height, so no bend is much sharper than the next. Hand
    // is -1 for the bowl and 1 for the lid, and both ride the same folds, so their lips
    // interlock.
    constexpr double High[]={-1.,-.8,.8,1.,.8,-.8};
    auto Fan=[&](int I,double S,double Hand,double Inset)
    {
        constexpr double Beside[]={0.,.13,.37,.5,.63,.87};
        const double A=((I/6+Beside[I%6])/Folds-.5)*2.7,Wave=High[I%6]*.095*Size*pow(S,2.6);
        return V(Size*S*(cos(A)+.12),1.2*Size*S*sin(A),Hand*(.4*Size*sin(PI*FMath::Min(1.,.94*S))-Inset)+Wave);
    };
    // One face of a valve, row by row. S runs from the hinge to the lip, Inset is
    // how far a row lies inside the shell and Frill swells it in the middle of a fold.
    struct FGrowth {double S,Inset,Frill; C Dyed; float Rough;};
    auto Valve=[&](const FPen& Pen,double Hand,TConstArrayView<FGrowth> Rows)
    {
        // The lid runs the other way about, so that its back is the outside.
        auto Column=[&](int I){return Hand>0.?Cols-I:I;};
        Skin(Pen,Cols,Rows.Num()-1,false,
            [&](int I,int J)
            {
                const FGrowth& Row=Rows[J];
                const int K=Column(I);
                return Fan(K,Row.S,Hand,Row.Inset+Row.Frill*(K%3?-.4:1.));
            },
            [&](int I,int J){return FPaint(Shade(Rows[J].Dyed,.98+.14*High[Column(I)%6]),Rows[J].Rough);});
    };
    // Old growth has left two ledges across the back of the lid.
    const C Aged=Mix(Bark,Lip,.6);
    const FGrowth Back[]={{0.,0.,0.,Bark,.8f},{.2,0.,0.,Bark,.8f},{.45,-1.5,0.,Aged,.76f},{.49,.3,0.,Mix(Bark,Lip,.3),.8f},
        {.74,-1.8,0.,Mix(Aged,Lip,.5),.74f},{.78,.3,0.,Mix(Bark,Lip,.55),.8f},{1.,0.,0.,Lip,.7f}};
    const FGrowth Belly[]={{0.,0.,0.,Bark,.8f},{.4,0.,0.,Mix(Bark,Lip,.3),.8f},{.78,0.,0.,Mix(Bark,Lip,.65),.8f},{1.,0.,0.,Lip,.7f}};
    // Inside, a thick porcelain lip and then the mantle. It lines the lid, and in
    // the bowl it spills over the lip in one bright ruffle and cushions the pearl.
    const FGrowth Lining[]={{1.,0.,0.,Lip,.5f},{.93,6.,0.,Lip,.42f},{.93,6.,0.,Fringe,.3f},{.8,8.5,1.1,Velvet,.24f},{.42,4.,.6,Velvet,.24f},{0.,0.,0.,Velvet,.24f}};
    const FGrowth Mantle[]={{1.,0.,0.,Lip,.5f},{.975,5.,0.,Lip,.42f},{.975,5.,0.,Fringe,.3f},{.92,14.,1.6,Mix(Fringe,Velvet,.35),.28f},
        {.5,12.,.8,Velvet,.24f},{0.,0.,0.,Velvet,.24f}};
    // It opens towards the sea with its lip just clear of the water, however
    // high the pool stands. Turned about the middle of its block, it still fits.
    const double Rise=FMath::Clamp(Level+7.-Seat.Z,0.,14.);
    const FPen Bowl=P.Pen(Clam,Seat+Aim.RotateVector(V(60,0,0))+Lift(Rise),Aim*Swing(PI));
    const FPen Lid=Bowl.Set(V(-2,0,1),Nod(-.82));
    Valve(Bowl,-1.,Belly);
    Valve(Bowl,-1.,Mantle);
    Valve(Lid,1.,Back);
    Valve(Lid,1.,Lining);
    // The pearl. Its underside takes a blush from the mantle and one cheek the
    // blue of the sea. It rests on flesh, so it needs no bottom.
    const C Nacre=Tint(0xfff1e2,.95f),Blush=Tint(0xf8c9d6,.9f),Sea=Tint(0xcfeaf2,.9f);
    Skin(Bowl.Set(V(37,3,-3)),16,6,true,
        [&](int I,int J){const double B=PI*(.86*J/6.-.36);return Ray(Tau*I/16.,13.*cos(B),13.*sin(B));},
        [&](int I,int J)
        {
            const double Under=1.-J/6.,Cheek=FMath::Max(0.,cos(Tau*I/16.-.9))*sin(PI*J/6.);
            return FPaint(Mix(Mix(Nacre,Blush,.8*Under),Sea,.55*Cheek),.1f,.15f);
        });
    for(double A:{.5,1.45,2.5,5.2})
    {
        const FVector2D E=Basin.Edge(A,-15);
        Sprig(P,Shore,V(E.X,E.Y,Level-3.),P.Vary(26.,38.),6,N,.5);
    }
    // Boulders break the seaward bank, away from the line of its gaze.
    constexpr double Lean[]={2.45,4.5,5.3};
    for(int K=0;K<3;++K)Buttress(P,Shore,Basin,Lean[K],Level,V(30.-3.*K,23,26.-4.*K),N);
    for(double Aside:{-.4,1.1})Basker(P,Shore,Basin,Aside,Level,14,N);
    // Basket, weight line and a folded wrap on the dry side of the bank.
    const FVector2D Left=Past(P,Basin,.42,Level,28),Coil=Past(P,Basin,-.2,Level,26),Wrap=Past(P,Basin,.12,Level,20);
    const FPen Creel=P.Pen(Shore,P.On(Left.X,Left.Y,-2),P.Lie(Left.X,Left.Y));
    // Split cane woven over one and under one, below a bound rim.
    Skin(Creel,12,3,true,
        [&](int I,int J)
        {
            constexpr double Out[]={16.,22.4,25.,25.},Up[]={0.,8.,17.,26.};
            return Ray(Tau*I/12.,Out[J]+(J<3 && (I+J)%2?.7:0.),Up[J]);
        },
        [&](int I,int J){return (I+J)%2?Cane:Node;});
    Turned(Creel,{{25.,26.,Vermilion},{26.4,28.6,Vermilion},{24.2,31.,Vermilion},{22.,29.,Vermilion},{22.,29.,Soot},{0.,22.,Soot}},12);
    for(int K=0;K<3;++K)Creel.Globe(V(8.*cos(2.1*K),8.*sin(2.1*K),26),V(6,6,5),FPaint(N.Shell,.4f),8);
    // The line starts as a loose tail on the sand and is coiled up from there.
    constexpr int Steps=54;
    Sweep(P.Pen(Shore,P.On(Coil.X,Coil.Y,2.),P.Lie(Coil.X,Coil.Y)),Steps,3,
        [&](double T)
        {
            const double Loose=FMath::Max(0.,1.-T/.12);
            return Ray(3.8*Tau*T,21.-7.5*T+15.*Loose*Loose,9.*FMath::Max(0.,T-.12)/.88);
        },
        [&](double T){return T<=0. || T>=1.?0.:2.1;},
        [&](double T){return FPaint(Shade(Rope.Color,FMath::RoundToInt(Steps*T)%2?.86:1.05),.92f);});
    // The wrap is folded soft, with its band still round it.
    const FPen Folded=P.Pen(Shore,P.On(Wrap.X,Wrap.Y,5),P.Lie(Wrap.X,Wrap.Y,.3));
    auto Bolster=[&](double A,double Y,double Full)
    {
        const double X=cos(A),Z=sin(A);
        return V(15.*Full*(X<0.?-1.:1.)*pow(FMath::Abs(X),.4),Y,6.*Full*(Z<0.?-1.:1.)*pow(FMath::Abs(Z),.6));
    };
    Skin(Folded,10,3,true,
        [&](int I,int J){return Bolster(Tau*(I+.5)/10.,J<2?22.:-22.,J%3?1.:0.);},
        [&](int I,int J){return FPaint(Shade(Cream.Color,J%3==0?.82:I%2?1.:.93),Cream.Rough);});
    Skin(Folded,10,1,true,[&](int I,int J){return Bolster(Tau*(I+.5)/10.,J?-6.:6.,1.06);},[&](int,int){return Vermilion;});
    P.Hush(185,30,125);
    Wrack(P,Shore,-1300,1300,8,0);
}

// Beacon Hill's own shore. A snow-country kayak dries on two logs beside the
// stones that people balance while they wait for the weather.
static void Kayak(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Boat=Kit.Panel(ENightPart::Timber,130),Cairn=Kit.Panel(ENightPart::Masonry,200),Shore=Kit.Paving();
    const V Seat=P.On(12,-46,18),Pile=P.On(-62,196);
    const FQuat Aim=Swing(.25*Tau-.16);
    Kit.Block(Boat,Seat+Lift(9),V(204,27,28),Aim);
    Kit.Block(Cairn,Pile+Lift(56),V(21,19,58));
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const FPaint Indigo(0x36528f,.5f),Ice(0xe4f1fb,.5f);
    const FPen Pen=P.Pen(Boat,Seat,Aim);
    // Its lines from stern to bow: the share of the half beam, then the height of
    // the keel beside the depth. One fair curve runs through them. The stern is
    // at -X and the keel rests on Z 0 amidships.
    constexpr double Long=446.,Beamy=30.,Deep=25.;
    constexpr int Frames=16;
    const V Lines[]={V(.04,.22,0),V(.56,.05,0),V(.97,0,0),V(.97,0,0),V(.82,.04,0),V(.46,.2,0),V(.03,.72,0)};
    // T runs from stern to bow and W from rail to rail across the keel.
    auto Flank=[&](double T,double W)
    {
        const double A=FMath::Abs(W),Rail=Deep*(1.+.34*FMath::Square(2.*T-1.));
        const V Line=Through(Lines,T);
        return V((T-.5)*Long+.05*Long*A*(2.*T-1.),(W<0.?-1.:1.)*FMath::Max(.4,Beamy*Line.X)*pow(A,.62),
            FMath::Lerp(Deep*Line.Y,Rail,pow(A,1.9)));
    };
    auto Deck=[&](double T,double W,double Above)
    {
        const V Rail=Flank(T,W<0.?-1.:1.);
        return V(Rail.X,FMath::Abs(W)*Rail.Y,Rail.Z+5.5*(1.-W*W)*sin(PI*T)+Above);
    };
    // The seam under the pale strake is repeated, so paint meets paint in a line.
    // Nobody can look inside, so there is no lining.
    constexpr double Lap[]={-1.,-.86,-.66,-.66,-.46,-.24,0.,.24,.46,.66,.66,.86,1.};
    Skin(Pen,12,Frames,false,[&](int I,int J){return Flank(double(J)/Frames,Lap[I]);},
        [&](int I,int)
        {
            const FPaint& Coat=I<3 || I>9?Ice:Indigo;
            return FPaint(Shade(Coat.Color,.8+.2*FMath::Abs(Lap[I])),Coat.Rough);
        });
    Skin(Pen,12,1,false,[&](int I,int J){V End=Flank(0.,-Lap[I]);if(J)End.Z=1.34*Deep;return End;},[&](int,int){return Ice;});
    // The deck runs a little way under the gunwale, or light would show there.
    constexpr double Rung[]={0.,.1,.212,.212,.26,.26,.36,.46,.56,.65,.74,.74,.788,.788,.87,.95,1.};
    Skin(Pen,6,16,false,[&](int I,int J){return Deck(Rung[J],1.03*(1.-I/3.),0.);},
        [&](int I,int J){return J==3 || J==4 || J==11 || J==12?Vermilion:FPaint(Shade(Ice.Color,1.-.1*FMath::Abs(1.-I/3.)),.5f);});
    // A round gunwale closes the seam between the two and ends in the prow.
    for(double Hand:{-1.,1.})Skin(Pen,3,Frames,false,
        [&](int I,int J)
        {
            const double T=double(J)/Frames,A=Hand*(1.1*I-1.65),R=(J?1.9:.5)+1.1*sin(PI*T);
            return Flank(T,Hand)+V(0,Hand*R*cos(A),R*sin(A));
        },
        [&](int,int){return Vermilion;});
    Sweep(Pen,7,6,
        [&](double T){const double S=FMath::Min(1.,T*7./6.);return Flank(1.,S)+V(1.5,0,7.*S+(T>=1.?2.2:0.));},
        [&](double T){return T>=1.?0.:2.5+1.4*FMath::Min(1.,T*7./6.);},
        [&](double){return Vermilion;});
    // An oval cockpit. Its coaming flares to a round lip that a spray skirt can
    // grip, and somebody's blanket lies in it in a soft heap.
    Skin(Pen,18,7,true,
        [&](int I,int J)
        {
            constexpr double Out[]={1.07,1.08,1.15,1.05,.95,.93,.93,0.},Rise[]={3.,8.6,10.2,11.5,10.4,6.9,6.9,6.5};
            return V(-14.+46.*Out[J]*cos(Tau*I/18.),16.5*Out[J]*sin(Tau*I/18.),Deep+Rise[J]);
        },
        [&](int,int J){return J<6?Umber:Soot;});
    auto Fold=[](int I,int J){return sin(.5*PI*I+1.3*J)+.6*sin(5.*Tau*I/12.-J);};
    Skin(Pen.Set(V(-30,0,Deep+5.)),12,4,true,
        [&](int I,int J)
        {
            constexpr double Out[]={1.04,1.,.74,.38,0.},Rise[]={0.,.42,.9,1.02,.9};
            const double A=Tau*I/12.,R=Out[J]*(1.+.08*Fold(I,J));
            return V(19.*R*cos(A),12.*R*sin(A),10.*(Rise[J]+(J && J<4?.07*Fold(I,J):0.)));
        },
        [&](int I,int J){return FPaint(Shade(Vermilion.Color,.74+.06*J+(J<4?.09*Fold(I,J):0.)),.95f);});
    // Lines across the deck hold whatever is laid on it.
    for(double T:{.3,.63,.7})Skin(Pen,1,6,false,
        [&](int I,int J){return Deck(T,J/3.-1.,.6)+V(I?1.2:-1.2,0,0);},
        [&](int,int){return Soot;});
    // The paddle, with two bound grips and thin blades that swell along the rib.
    const V Grip=V(-150,-3,37),Reach=V(96,5,38),Run=(Reach-Grip).GetSafeNormal();
    constexpr double Band[]={0.,.3,.3,.35,.35,.65,.65,.7,.7,1.};
    Sweep(Pen,9,7,[&](double T){return FMath::Lerp(Grip,Reach,Band[FMath::RoundToInt(9.*T)]);},[&](double){return 1.9;},
        [&](double T){const int K=int(FMath::RoundToInt(9.*T));return K==2 || K==3 || K==6 || K==7?Vermilion:Straw;});
    for(double Hand:{-1.,1.})Skin(Pen,6,5,true,
        [&](int I,int J)
        {
            constexpr double Wide[]={1.9,4.8,7.3,7.5,5.4,0.},Thick[]={1.9,1.7,1.3,1.,.7,0.};
            const double A=Hand*Tau*I/6.;
            return (Hand<0.?Grip:Reach)+Run*(Hand*(8.*J-5.))+V(0,Wide[J]*cos(A),Thick[J]*sin(A));
        },
        [&](int I,int J){return FPaint(Shade(Vermilion.Color,(I%3?1.05:.9)*(J?1.:.8)),Vermilion.Rough);});
    for(double Way:{-1.,1.})
    {
        // Two logs keep it off the sand and are half under it by now.
        const V Mid=Seat+Aim.RotateVector(V(124.*Way,0,0));
        const V Roller[]={P.On(Mid.X-62.,Mid.Y+10.,7),P.On(Mid.X-20.,Mid.Y+2.,8),P.On(Mid.X+22.,Mid.Y-3.,8),P.On(Mid.X+62.,Mid.Y-9.,7)};
        Snag(P.Pen(Shore),Roller,13,11,1.4+Way,Drift.Color,Bleached.Color,8,8);
        Swell(P,Shore,Mid.X+3.,Mid.Y,88,38,-.15,6,Shade(P.Ground(Mid.X,Mid.Y),1.04));
    }

    // Each stone sits a little into the one below. No two are of a size, or it
    // would not have taken all afternoon.
    auto Stack=[&](int Id,V Base,double Size,int Count,double Phase)
    {
        for(int K=0;K<Count;++K)
        {
            const double S=Size*(1.-.62*K/Count),Tall=S*(K%2?.5:.66),Girth=S*(1.+(K?.14*sin(2.3*K+Phase):0.));
            const C Top=K%3==1?N.Shell:N.Crest;
            Stone(P.Pen(Id,Base+V(3.*sin(3.*K+Phase),3.*cos(4.*K+Phase),K?.34*Tall:0.),Swing(1.9*K+Phase)),V(Girth,.8*Girth,Tall),Phase+K,Mix(N.Rock,Top,.2),Top);
            Base+=Lift(.92*Tall+(K?.34*Tall:0.));
        }
    };
    Stack(Cairn,Pile,33,6,.3);
    Stack(Shore,P.On(30,232),21,5,1.7);
    Stack(Shore,P.On(-120,140),15,4,2.9);
    Stack(Shore,P.On(-24,268),12,3,.9);
    Swell(P,Shore,Pile.X,Pile.Y,68,58,1.,6,Shade(P.Ground(Pile.X,Pile.Y),1.04));
    Paper(P.Pen(Shore,P.On(-96,84,-1)),12,Tint(0xffc874,.95f));
    for(int K=0;K<4;++K)Find(P,Shore,-150.+8.*K,-190.+76.*K,9,K%2?0:3,N);
    P.Hush(6,-150,95);
    P.Hush(24,40,95);
    P.Hush(-50,200,115);
    P.Hush(-100,95,70);
    Wrack(P,Shore,-1300,1300,-40,0);
}

// Somebody built the whole lantern town out of wet sand, moat and all. The
// tide is still deciding what it thinks of the harbour wall.
static void SandCastle(FPlot& P)
{
    const int Town=P.Kit.Paving(),Toys=P.Kit.Paving();
    if(!P.Drawn)return;
    const FNature& N=P.Tone;
    const FBasin Moat{0,0,134,152,0.,1.1,0.};
    const double Level=Pool(P,Town,Moat,N,1.3,26);
    const FPaint Wet(Shade(N.Sand,.52),.9f),Fresh(Shade(N.Sand,1.07),.95f),Damp(Shade(N.Sand,.76),.92f);
    const FPaint Shell(N.Shell,.52f),Coral(Mix(N.Lip,Vermilion.Color,.46),.55f);
    const FPaint Tile(Mix(N.Deep,Tint(0x204058),.56),.48f),Edge(Mix(Tile.Color,N.Shallow,.44),.46f);
    const FPaint Window(0xffbc51,.4f,0.f,1.3f);
    const FPen Pen=P.Pen(Town,V(0,0,Level));
    Turned(Pen,{{94.,-3.,Wet},{90.,2.,Wet},{85.,6.,Damp},{80.,9.,Fresh},{0.,11.,Damp}},28);

    // Press the sand in a mould with the corners rubbed off. Darken the
    // foot and the shadow under the eaves. Both ends are buried.
    auto Walls=[&](const FPen& Wall,double X,double Y,double H)
    {
        Skin(Wall,8,3,true,
            [&](int I,int J)
            {
                const double U=I<2 || I>=6?1.:-1.,W=I<4?1.:-1.;
                const double Flare=J?0.:1.4;
                const double Z[]={-1.8,1.3,H-2.,H};
                const double Cut=(I+1)%4>=2?1.4:0.;
                return V(U*(X+Flare-Cut),W*(Y+Flare+Cut-1.4),Z[J]);
            },
            [&](int,int J){return J==0?Wet:J==3?Damp:Fresh;});
    };
    // A chip of amber in a pinched arch. Its rim disappears into the sand.
    auto Arch=[&](const FPen& Face,double R,bool Round=false)
    {
        Skin(Face,7,2,true,
            [&](int I,int J)
            {
                constexpr double U[]={-1,1,1,.7,0,-.7,-1},Z[]={-1,-1,.22,.83,1.1,.83,.22};
                const double S=J==0?1.:J==1?.72:0.;
                const double Y=R*S*U[I],Zed=1.28*R*S*Z[I];
                const double Seat=Round?-.05*Y*Y-.084*Zed:0.;
                return V(Seat+(J==0?-.28:J==1?.38:.65),Y,Zed);
            },
            [&](int,int J){return J==0?Umber:J==1?Beak:Window;});
    };
    auto Cottage=[&](V Foot,double Yaw,double Wide,double Long,double Tall)
    {
        const FPen House=Pen.Set(Foot,Swing(Yaw));
        Walls(House,Long,Wide,Tall);
        // Curled half shells make the roofs. The ridge dips between the gables.
        Skin(House,11,4,true,
            [&](int I,int J)
            {
                constexpr double Y[]={-1.2,1.2,1.32,1.37,1.,.18,0.,-.18,-1.,-1.37,-1.32};
                constexpr double Z[]={-.09,-.09,.02,.26,.23,1.,1.07,1.,.23,.26,.02};
                if(!J || J==4)return V(J?Long+2.:-Long-2.,0,Tall+.08*Wide);
                return V((J-2)*(Long+2.),Wide*Y[I],Tall+Wide*Z[I]-(J==2?.9:0.));
            },
            [&](int I,int J)
            {
                if(!J || J==4)return Damp;
                if(I<2)return Wet;
                if(I==2 || I==3 || I==9 || I==10)return Shell;
                return I==6?Shell:Coral;
            });
        for(double Side:{-1.,1.})
            Arch(House.Set(V(0,Side*Wide,.5*Tall),Swing(Side*.25*Tau)),2.25);
        Scallop(House.Set(V(-Long+.1,0,1.1),Nod(-.25*Tau)),.66*Tall,N.Lip,N.Shell,4);
    };
    auto Flag=[&](V Mast,double Tall,C Dyed)
    {
        Pen.Rod(Mast,Mast+Lift(Tall),.55,Drift,3);
        const V Gale=P.Breath();
        Skin(P.Silk(Town,V(0,0,Level)+Mast+Lift(Tall)),2,5,false,
            [&](int I,int J)
            {
                const double T=J/5.,Run=T*15.-(J==5 && I==1?2.35:0.);
                return Gale*Run+Across(Gale)*(1.4*sin(7.*T))+Lift((.5*I-1.)*(6.2-2.*T)-1.2*T);
            },
            [&](int I,int J){return FPaint(Shade(Dyed,I==2?1.2:.92),.01f+.03f*J);});
    };
    for(int K=0;K<7;++K)
    {
        const double A=Tau*(K+.5)/7.+PI,Far=57.+5.*(K%2);
        Cottage(Ray(A,Far,9.),A+PI+.25*sin(3.*K),7.6+1.2*(K%3),10.+1.8*(K%2),10.+2.*(K%3));
    }
    // Four sea-glass roofs. Turn up the corners of each skirt and tuck
    // the next storey into its crown. Separate faces leave a hip ridge.
    double Up=10.;
    for(int K=0;K<4;++K)
    {
        const double W=19.-4.*K,H=11.-1.2*K;
        const FPen Storey=Pen.Set(Lift(Up));
        Walls(Storey,W,W,H);
        for(int KSide=0;KSide<4;++KSide)
        {
            const FPen Face=Storey.Set(V::ZeroVector,Swing(.25*Tau*KSide));
            Arch(Face.Set(V(W,0,.55*H)),.24*H);
            Skin(Face,6,5,false,
                [&](int I,int J)
                {
                    constexpr double Span[]={.86,1.39,1.42,1.13,.70,0.};
                    constexpr double Rise[]={-.6,-1.,.4,1.,4.5,6.5},Curl[]={0.,3.,3.4,1.8,.6,0.};
                    const double U=(I-3)/3.,X=W*Span[J];
                    return V(X,X*U,H+Rise[J]+Curl[J]*U*U*U*U);
                },
                [&](int I,int J)
                {
                    if(J==0 || J==1)return Toned(Tile,.46);
                    if(J==2)return Shell;
                    return I==0 || I==6 || J==5?Edge:Tile;
                });
        }
        Up+=H+4.6;
    }
    Whelk(Pen.Set(V(4.8,0,Up-1.),Nod(-.25*Tau)),6,N.Shell,N.Lip);
    Flag(V(0,0,Up+6.),13,Vermilion.Color);
    for(double Side:{-1.,1.})
    {
        // A ripple in the rim of the bucket leaves scallops on both towers.
        const V Tower(-80,25.*Side,6);
        const FPen Fort=Pen.Set(Tower);
        Skin(Fort,16,8,true,
            [&](int I,int J)
            {
                constexpr double R[]={14.,12.,10.,10.5,13.,13.,11.,8.,0.};
                constexpr double Z[]={-9.,-3.,21.,23.,24.,29.,30.,27.,26.};
                return Ray(Tau*I/16.,R[J],Z[J]+((J==5 || J==6) && I%2?2.:0.));
            },
            [&](int,int J){return J<2 || J==8?Wet:J==3 || J==7?Damp:J==5?Shell:Fresh;});
        for(int K=0;K<4;++K)
            Arch(Fort.Set(V::ZeroVector,Swing(K*.25*Tau)).Set(V(10.5,0,14)),2.8,true);
        Flag(Tower+Lift(25),21,Side<0.?Cream.Color:N.Gem);
        Flag(V(54,54.*Side,6),34,Side<0.?Vermilion.Color:Brass.Color);
    }

    // The last slat bites into the actual lip of the moat. Two bent
    // sticks support the slats all the way back to the island.
    const V Landing=Brink(P,Moat,.5*Tau,Level,2,1.3)-Lift(Level);
    auto Deck=[&](double T){return FMath::Lerp(V(-74,0,8),Landing,T)+Lift(36.*T*(1.-T));};
    for(double Side:{-1.,1.})
    {
        Timber(Pen,8,[&](int J){return Deck(.125*J)+V(0,6.1*Side,-1.5);},V::UpVector,
            [](int){return FVector2D(1.4,1.45);},.38,[](int,int){return 0.;},
            [&](int,int Face){return Face==1 || Face==3?Coral:Umber;});
        for(double T:{.1,.9})
            Turned(Pen.Set(Deck(T)+V(0,6.1*Side,0)),{{1.1,-3.,Umber},{1.1,4.,Coral},{1.5,4.6,Shell},{0.,6.5,Shell}},6);
    }
    for(int K=0;K<11;++K)
    {
        const V A=Deck(K/11.),B=Deck((K+1)/11.);
        const double Width=8.6+.48*sin(3.7*K);
        Timber(Pen,1,[&](int J){return (A+B)*.5+V(0,J?Width:-Width,0);},(V(0,1,0)^(B-A)).GetSafeNormal(),
            [&](int){return FVector2D(.96,.5*(B-A).Size()-.17);},.36,[](int,int){return 0.;},
            [&](int,int Face){return Face==0?Toned(Rope,.9+.12*sin(4.1*K)):Umber;});
    }
    // The best shells went into the harbour wall, hinges up.
    for(int K=0;K<10;++K)
    {
        const double A=2.2+.21*K;
        const V Crest=Brink(P,Moat,A,Level,2,1.3),Down=Brink(P,Moat,A,Level,1,1.3)-Crest;
        Scallop(P.Pen(Toys,Crest+Down*.3-Lift(.6),FRotationMatrix::MakeFromXZ(Down,V::UpVector).ToQuat()),K%2?7.:9.,K%2?N.Lip:N.Shell,K%2?N.Shell:N.Lip,4);
    }

    // Two bands of cream enamel, a rolled lip and a dark red reflection
    // deep in the pail. A wire bail folds over its back.
    const FVector2D Tip=Past(P,Moat,4.12,Level,24);
    const FPen Bucket=P.Pen(Toys,P.On(Tip.X,Tip.Y,8),P.Lie(Tip.X,Tip.Y,2.55)*Nod(1.25));
    const FPaint Lacquer(Vermilion.Color,.35f),Cherry(0x912039,.41f),Lining(0x51223a,.65f);
    Glazed(Bucket,{{0.,0.,Cherry},{10.,0.,Cherry},{11.4,.7,Lacquer},{11.8,2.6,Lacquer},
        {12.,4.,Lacquer},{12.,4.,Cream},{12.3,6.,Cream},{12.3,6.,Lacquer},
        {14.4,20.,Lacquer},{14.4,20.,Cream},{14.7,22.,Cream},{14.7,22.,Lacquer},
        {15.,24.,Lacquer},{15.,24.,Cream},{16.1,24.4,Cream},{16.5,25.8,Cream},{15.5,27.,Cream},
        {14.,26.6,Cream},{13.8,25.5,Cherry},{10.5,4.,Lining},{0.,3.,Soot}},18);
    for(int K=0;K<6;++K)
        Skin(Bucket,10,2,true,
            [&](int I,int J)
            {
                const double R=J==2?0.:(I%2?2.1:5.1)*(J?.72:1.);
                const double A=Tau*I/10.,Z=13.+R*cos(A);
                const double Reach=11.4+.15*Z+(J==0?-.36:J==1?.6:1.2);
                return Ray(Tau*K/6.-R*sin(A)/13.35,Reach,Z);
            },
            [](int,int J){return J?Cream:Brass;});
    for(double Side:{-1.,1.})
        Bucket.Rod(V(0,12.7*Side,21),V(0,17.2*Side,21),1.95,Brass,8);
    Sweep(Bucket,14,5,
        [](double T){return V(-16.*sin(.5*Tau*T),16.*cos(.5*Tau*T),21.-4.*sin(.5*Tau*T));},
        [](double){return .62;},[](double){return Cream;});
    Swell(P,Toys,Tip.X+37.*cos(2.55),Tip.Y+37.*sin(2.55),23,17,2.7,7,Damp.Color);

    // A pressed blade curls around the wooden shaft. Its toes are buried
    // in the bank. The socket and stirrup share the pail's enamel.
    const V Spade=Brink(P,Moat,3.42,Level,1,1.3),Stem(-14,-5,56);
    const FPen Scoop=P.Pen(Toys,Spade,FRotationMatrix::MakeFromZY(Stem,V(5,-14,0)).ToQuat());
    Skin(Scoop,12,4,true,
        [&](int I,int J)
        {
            constexpr double Half[]={6.,8.,7.7,6.7,1.65},High[]={-6.,2.,18.,20.,22.};
            const double U=I<6?I*.4-1.:3.4-.4*I;
            const double Bend=U*U*Half[J]*.26;
            return V(Bend+(I<6?.56:-.56),U*Half[J],High[J]-(J>1?U*U*(J-1):0.));
        },
        [&](int I,int J){return !J || I==0 || I==5?Cherry:J==3?Coral:Lacquer;});
    Turned(Scoop,{{0.,11.,Cherry},{1.2,11.,Cherry},{2.2,20.,Lacquer},{2.3,24.,Lacquer},{2.3,24.,Cream},
        {2.,25.5,Cream},{1.45,25.5,Cream},{1.45,25.5,Cane},{1.28,47.,Straw},{1.28,47.,Lacquer},{1.7,51.,Cherry},{0.,51.,Cherry}},8);
    for(double Side:{-1.,1.})
        Sweep(Scoop,5,6,
            [&](double T){return V(0,Side*5.6*sin(.25*Tau*T),49.+8.*T*T);},
            [](double){return 1.1;},[&](double){return Lacquer;});
    Turned(Scoop.Set(Lift(57.),Bank(-.25*Tau)),{{0.,-7.,Cherry},{1.9,-6.,Lacquer},{1.55,0.,Coral},{1.9,6.,Lacquer},{0.,7.,Cherry}},9);
    for(int K=0;K<6;++K)
    {
        const FVector2D E=Past(P,Moat,1.05*K+.3,Level,17.+9.*(K%2));
        Find(P,Toys,E.X,E.Y,9.+2.*(K%3),K%3==1?1:K%2?4:0,N);
    }
    P.Hush(-140,0,130);
    P.Hush(Tip.X,Tip.Y,66);
    Wrack(P,Toys,-1300,1300,2,0);
}

// Moon Steps. A drowned tree bends like a breaking wave, and everything that
// rings when it is touched has been hung from the crest.
static void ChimeRoot(FPlot& P)
{
    FNightBuild& Kit=P.Kit;
    const int Arch=Kit.Panel(ENightPart::Timber,230),Shore=Kit.Paving();
    const V Line[]={P.On(20,-168,-34),V(34,-158,86),V(16,-104,194),V(2,-6,250),V(-6,96,238),V(-10,160,184),V(-6,176,140)};
    for(int K=0;K<4;++K)P.Brace(Arch,Line[K],Line[K+1],14.-1.6*K,14.-1.6*K);
    if(!P.Drawn)return;

    const FNature& N=P.Tone;
    const FPen Pen=P.Pen(Arch);
    Snag(Pen,Line,23,6,.9,Drift.Color,Bleached.Color,20,8);
    Roots(P,Arch,20,-168,86,7,.3);
    Swell(P,Shore,14,-166,108,92,.4,9,Shade(P.Ground(20,-168),1.04));
    const V Twig[]={Through(Line,.38),V(-34,-60,262),V(-62,-34,292)},Spur[]={Through(Line,.58),V(44,46,274),V(72,74,268)};
    Snag(Pen,Twig,9,4,2.2,Drift.Color,Bleached.Color,7,5);
    Snag(Pen,Spur,8,4,.5,Drift.Color,Bleached.Color,7,5);

    const FPen Air=P.Silk(Arch);
    const C Charms[]={Mix(N.Gem,Tint(0xf8f1ff,.3f),.25),N.Shell,Mix(N.Lip,N.Shell,.3),Tint(0xffc66e,.5f)};
    for(int K=0;K<11;++K)
    {
        const V Knot=Through(Line,.4+.048*K);
        const double Long=52.+44.*FMath::Abs(sin(1.9*K+.6));
        auto Sway=[&](double Down){return float(.02+.34*FMath::Square(Down/100.));};
        Sweep(Air,5,3,[&](double T){return Knot-Lift(Long*T);},[&](double){return .7;},
            [&](double T){return FPaint(Shade(Rope.Color,.8),Sway(Long*T));});
        const int Count=3+K%2;
        for(int J=0;J<Count;++J)
        {
            // Lens, shell disc or a long drop, strung closer towards the end.
            const double Down=Long*sqrt((J+1.)/Count),R=(J+K)%3==1?8.:6.;
            const int Kind=(J+2*K)%4;
            const FPaint Coat(Charms[Kind],Sway(Down));
            const FPen Hook=Air.Set(Knot-Lift(Down),Swing(1.3*K+J)),Disc=Hook.Set(V(0,0,-R),Nod(.25*Tau));
            // Glass is cut, and shell is not. Every part of a charm swings with the same
            // weight, or it would come apart in the breeze.
            if((J+K)%3==2)Turned(Hook,{{0.,-13.,Coat},{3.2,-10.,Coat},{2.4,-3.,Coat},{0.,5.,Coat}},6,true);
            else if(Kind%3==0)Turned(Disc,{{0.,-.26*R,Coat},{R,0.,Coat},{0.,.26*R,Coat}},10,true);
            else Skin(Disc,14,2,true,
                [&](int I,int Row){return Row==1?Ray(Tau*I/14.,.98*R):Lift((Row?.3:-.16)*R);},
                [&](int I,int Row){return FPaint(Shade(Coat.Color,Row==1?I%2?.8:1.06:Row?1.:.9),Coat.Rough);});
        }
    }
    const double Marsh=FMath::Min(1.,1.4*P.Air.Weight[7]+.15);
    for(int K=0;K<15;++K)
    {
        const double A=2.39996*K,Far=34.+13.*sqrt(double(K))*(1.+.2*sin(5.*K)),X=20.+Far*cos(A),Y=-168.+Far*sin(A);
        Nightcap(P.Pen(Shore,P.On(X,Y,9.*FMath::Max(0.,1.-.01*Far)),Swing(A)*Nod(.2)),(6.5+3.*sin(2.7*K))*Marsh,N);
    }
    // Somebody has set out seats, in a half ring around the sound.
    for(int K=0;K<5;++K)
    {
        const double A=2.1+.5*K,X=10.+112.*cos(A),Y=58.+104.*sin(A);
        Stone(P.Pen(Shore,P.On(X,Y),Swing(A)),V(20.+4.*(K%3),17,13.+4.*(K%2)),K*1.3,N.Rock,N.Crest);
        if(K%2)Find(P,Shore,X+34.*cos(A+.5),Y+34.*sin(A+.5),9,K%4==1?5:0,N);
    }
    P.Hush(14,-168,150);
    P.Hush(-40,58,170);
    Wrack(P,Shore,-1300,1300,-56,0);
}

// A twisted ribbon of tide pools. Every pool seeps into the next, and what
// lives in them follows the climate of that very stretch of coast: petals and
// maple leaves, sheets of ice, brine crystals or small lights.
static void PoolRibbon(FPlot& P,int Count,double Long,double Deep,double Twist,double Phase)
{
    const int Id=P.Kit.Paving();
    if(!P.Drawn)return;
    TArray<FBasin> Pools;
    auto Course=[&](double T)
    {
        return FVector2D(.62*Deep*sin(Twist*Tau*T+Phase)+.14*Deep*sin(3.1*Twist*Tau*T),FMath::Lerp(-Long+150.,Long-150.,T));
    };
    for(int K=0;K<Count;++K)
    {
        const double T=double(K)/(Count-1),E=.5/Count;
        const FVector2D At=Course(T),Way=(Course(T+E)-Course(T-E)).GetSafeNormal();
        // Broad pools alternate with small ones, and a sill stays between
        // neighbours however the ribbon bends.
        double Gap=1.e9;
        for(int J:{K-1,K+1})if(J>=0 && J<Count)Gap=FMath::Min(Gap,FVector2D::Distance(At,Course(double(J)/(Count-1))));
        const double Half=FMath::Clamp((Gap-50.)*(K%2?.27:.5),38.,165.)*(.9+.1*sin(2.3*K+Phase));
        // Water stands level. On a steep beach a pool keeps narrow and lies
        // along the shore, so its front never has to rise into a wall.
        const double Fall=FMath::Abs(P.Sand(At.X+70.,At.Y)-P.Sand(At.X-70.,At.Y))/140.;
        const double Room=FMath::Clamp(12./FMath::Max(Fall,.05),36.,108.);
        Pools.Add({At.X,At.Y,FMath::Min(Room,Half*(.76+.14*sin(4.1*K+Phase))),Half,.4*atan2(-Way.X,Way.Y),2.4*K+Phase});
    }
    for(int K=0;K<Count;++K)
    {
        const FBasin& Here=Pools[K];
        const FVector2D Heart(Here.X,Here.Y);
        // Each pool reads its own climate, so a ribbon can cross a border.
        const V World=P.Kit.At(V(Here.X,Here.Y,0));
        const FClimate Air=NightReach::Climate(FVector2D(World));
        const FNature N(Air);
        const double Level=Pool(P,Id,Here,N,1.,21);
        if(K+1<Count)Trickle(P,Id,Here.Edge(.25*Tau,9),Pools[K+1].Edge(-.25*Tau,9),17.+5.*sin(3.*K),N);

        // Two boulders break the seaward front of a broad pool, where the bank
        // stands tallest. A small one leans on a single boulder, now on its
        // left and now on its right, and keeps less company in the water.
        const FPen Pen=P.Pen(Id);
        const int Small=K%2;
        const double Lean[]={PI-.75-.25*sin(2.1*K+Phase),PI+.8+.25*sin(3.3*K)};
        for(int J=0;J<2;++J)
            if(!Small || J==K/2%2)Buttress(P,Id,Here,Lean[J],Level,V(29,21,24)*(.76+.24*sin(5.*Lean[J]+K)),N);
        for(int J=0;J<2-Small;++J)
        {
            const FVector2D E=Here.Edge(.8+3.1*J+K,-13);
            Sprig(P,Id,V(E.X,E.Y,Level-3.),P.Vary(26.,46.),6,N,.5);
        }
        // Anemones crowd into one bay and spread their arms on the water.
        for(int J=0;J<3-Small;++J)
        {
            const FVector2D E=Heart+(Here.Edge(2.2*K+.6+(K%2?.5:.32)*J)-Heart)*(.8-.08*(J%2));
            const double R=(K%2?5.2:6.6)+1.6*((J+K)%3);
            Skin(Pen.Set(V(E.X,E.Y,Level),Swing(J+K)),14,2,true,
                [&](int I,int Ring)
                {
                    if(Ring==2)return V(0,0,.1*R);
                    return Ray(Tau*I/14.,Ring?.42*R:I%2?.66*R:R,Ring?.36*R:I%2?.34*R:.04*R);
                },
                [&](int I,int Ring){return FPaint(Ring==2?Shade(N.Gem,.35):Ring?Mix(N.Gem,N.Shell,.25):I%2?N.Gem:N.Shell,.4f);});
        }
        Basker(P,Id,Here,.8*sin(2.6*K),Level,12.+3.*(K%2),N);
        // The last storm left something in front of every bank.
        const FVector2D Shoal=Past(P,Here,PI+.7*sin(1.9*K+Phase),Level,16);
        if(K%2)Find(P,Id,Shoal.X,Shoal.Y,P.Vary(7.,10.),K%3?0:5,N);
        else Tuft(P,Id,Shoal.X,Shoal.Y,P.Vary(40.,58.),3,N);

        // Whatever the forest behind the beach lets fall floats in the pool.
        const int Leaves=FMath::RoundToInt(11.f*(Air.Weight[2]+Air.Weight[3]+.4f*Air.Weight[0]));
        for(int J=0;J<Leaves;++J)
        {
            const FVector2D E=Heart+(Here.Edge(2.39996*J+K)-Heart)*sqrt((J+.6)/(Leaves+1.));
            Skin(P.Silk(Id,V(E.X,E.Y,Level+1.3),Swing(1.7*J)),6,1,true,
                [&](int I,int Ring){return Ring?V(0,0,.7):Ray(Tau*I/6.,I%2?2.6:5.6);},
                [&](int,int Ring){return FPaint(Ring?N.Shell:N.Tip,.035f);});
        }
        const int Floes=FMath::RoundToInt(5.f*Air.Weight[1]);
        for(int J=0;J<Floes;++J)
        {
            const FVector2D E=Heart+(Here.Edge(1.9*J+.7*K)-Heart)*(.35+.1*J);
            const double R=(17.-2.*J)*FMath::Min(1.,Here.Deep/60.);
            Turned(Pen.Set(V(E.X,E.Y,Level+.2),Swing(2.*J)),{{R,0.,FPaint(N.Shallow,.2f)},{.94*R,1.8,FPaint(Tint(0xf3fbff),.24f)},{0.,1.8,FPaint(Tint(0xdff0ff),.24f)}},5,true);
        }
        if(Air.Weight[6]>.12f)
            Cluster(P,Id,Brink(P,Here,3.9*K+1.,Level)-Lift(4.),38.*FMath::Min(1.f,1.3f*Air.Weight[6]),6,N.Gem,Mix(N.Shell,Tint(0xf4ffff,.4f),.5));
        for(int J=0;J<4 && Air.Weight[7]>.1f;++J)
            Nightcap(Pen.Set(Brink(P,Here,.5*J+2.9*K,Level,1+J%2)-Lift(1.),Swing(K+J)*Nod(.18)),(9.-1.5*J)*FMath::Min(1.f,1.3f*Air.Weight[7]),N);
    }
}

struct FTale
{
    const TCHAR* Name;
    FVector2D Near;
    double Level,Long,Deep;
    void (*Tell)(FPlot&);
};
// Clockwise round the chart from north. The eight relics of the lantern ship
// come first and sit on the compass points, the rest fills the shore between.
static const FTale Tales[]={
    {TEXT("Cargo"),{0,-177375},92,300,350,BurstCargo},
    {TEXT("Sail"),{112500,-112500},95,330,240,TornSail},
    {TEXT("Bell"),{172125,0},95,270,200,ShipsBell},
    {TEXT("Anchor"),{128250,128250},90,355,180,SaltAnchor},
    {TEXT("Lantern"),{0,152250},62,290,200,SternLantern},
    {TEXT("Ribs"),{-125625,125625},90,640,270,HullRibs},
    {TEXT("Carp"),{-157125,0},95,230,210,CarpProw},
    {TEXT("Helm"),{-110250,-110250},100,440,220,HelmWinch},
    {TEXT("Clock"),{51750,-178900},112,290,290,SunClock},
    {TEXT("Turtles"),{79900,-149000},96,260,390,TurtleNest},
    {TEXT("Mender"),{158600,-60750},118,260,200,BoatMender},
    {TEXT("Rowboat"),{153000,-19500},78,230,340,RowingBoat},
    {TEXT("Gulls"),{147400,70500},58,170,420,GullPosts},
    {TEXT("Pans"),{86000,128800},86,345,250,SaltPans},
    {TEXT("Floats"),{24000,145600},72,230,200,GlassFloats},
    {TEXT("Midden"),{-49500,143600},108,230,220,Midden},
    {TEXT("Chimes"),{-90750,151000},110,250,190,ChimeRoot},
    {TEXT("Kayak"),{-145000,93000},92,300,210,Kayak},
    {TEXT("Clam"),{-165750,48000},60,240,230,GiantClam},
    {TEXT("Net"),{-139500,-52500},62,250,340,LiftNet},
    {TEXT("Fleet"),{-133000,-62000},60,480,200,LanternFleet},
    {TEXT("Castle"),{-60750,-142000},66,230,220,SandCastle}};

struct FRibbon {FVector2D Near; int Pools; double Long,Deep,Twist,Phase;};
constexpr double PoolLevel=60.;
static const FRibbon Ribbons[]={
    {{27000,-179000},7,860,250,1.15,.3},{{125000,-91000},6,760,230,.8,2.1},{{170500,40000},8,960,270,1.4,4.4},
    {{132400,100500},6,740,250,1.,5.2},{{59250,153000},7,880,240,.7,1.2},{{-72000,148000},7,840,270,1.3,3.3},
    {{-157500,71000},6,720,230,.9,.9},{{-163900,-49500},7,850,260,1.2,2.7},{{-132000,-105750},6,740,240,1.,3.9},
    {{-84000,-128500},8,940,260,1.35,1.8}};

#if !UE_BUILD_SHIPPING
// One survey row per scene, ready for a shot list. See FNightLook.
static void Report(const FPlot& P,const TCHAR* Name,double Long,double Deep)
{
    const V Eye=P.On(-Deep-230.,-.7*Long-150.,185.);
    const V World=P.Kit.At(Eye);
    const FRotator Aim=(P.Kit.At(V(0,0,75))-World).Rotation();
    UE_LOG(LogTemp,Display,TEXT("%s,%.0f,%.0f,185,%.1f,%.1f,78"),Name,World.X,World.Y,Aim.Pitch,Aim.Yaw);
}
#endif
}

void TidePools(FNightLandscape& Site)
{
    using namespace CoveArt;
    [[maybe_unused]] const double Start=FPlatformTime::Seconds();
    auto& Panels=Site.Architecture.Panels;
    const int FirstPanel=Panels.Num(),FirstBlock=Site.Obstacles.Num();
    FSurveyor Survey(Site);
    if(Survey.Coast.Marks.IsEmpty())
    {
        UE_LOG(LogTemp,Error,TEXT("Shoreline. The tide line does not close, no beach art was placed."));
        return;
    }
    // One growth at most, the forest has just filled both arrays to the brim.
    constexpr int Scenes=UE_ARRAY_COUNT(Tales),Chains=UE_ARRAY_COUNT(Ribbons);
    Panels.Reserve(FirstPanel+4*Scenes+Chains);
    Site.Obstacles.Reserve(FirstBlock+128);

#if !UE_BUILD_SHIPPING
    const bool Listed=FParse::Param(FCommandLine::Get(),TEXT("NightCove"));
#endif
    int Seed=60173;
    [[maybe_unused]] int Placed=0;
    for(const FTale& Tale:Tales)
    {
        FMark Spot;
        Seed+=389;
        if(!Survey.Find(Tale.Near,Tale.Level,Tale.Long,Tale.Deep,Spot))
        {
            UE_LOG(LogTemp,Warning,TEXT("Shoreline. No clear beach for %s."),Tale.Name);
            continue;
        }
        FPlot Plot(Site,Spot,Seed);
        Tale.Tell(Plot);
        ++Placed;
#if !UE_BUILD_SHIPPING
        if(Listed)Report(Plot,Tale.Name,Tale.Long,Tale.Deep);
#endif
    }
    for(const FRibbon& Ribbon:Ribbons)
    {
        FMark Spot;
        Seed+=389;
        if(!Survey.Find(Ribbon.Near,PoolLevel,Ribbon.Long,Ribbon.Deep,Spot))
        {
            UE_LOG(LogTemp,Warning,TEXT("Shoreline. No clear beach for the pools near %s."),*Ribbon.Near.ToString());
            continue;
        }
        FPlot Plot(Site,Spot,Seed);
        PoolRibbon(Plot,Ribbon.Pools,Ribbon.Long,Ribbon.Deep,Ribbon.Twist,Ribbon.Phase);
        ++Placed;
#if !UE_BUILD_SHIPPING
        if(Listed)Report(Plot,*FString::Printf(TEXT("Pools%d"),int(&Ribbon-Ribbons)+1),.45*Ribbon.Long,Ribbon.Deep);
#endif
    }
#if !UE_BUILD_SHIPPING
    int64 Triangles=0,Points=0;
    int Draws=0;
    for(int Id=FirstPanel;Id<Panels.Num();++Id)
        for(const FReefMesh* Mesh:{Panels[Id].Paint.Get(),Panels[Id].Cloth.Get()})
        {
            if(!Mesh || Mesh->P.IsEmpty())continue;
            Triangles+=Mesh->I.Num()/3;
            Points+=Mesh->P.Num();
            ++Draws;
        }
    UE_LOG(LogTemp,Display,TEXT("Shoreline. %d of %d scenes on %.1f km of coast, %d panels, %d blocks, %d draws, %lld triangles, %lld points, %.1f ms."),
        Placed,Scenes+Chains,Survey.Coast.Marks.Num()*FCoast::Pace*1.e-5,
        Panels.Num()-FirstPanel,Site.Obstacles.Num()-FirstBlock,Draws,Triangles,Points,1000.*(FPlatformTime::Seconds()-Start));
#endif
}
}
