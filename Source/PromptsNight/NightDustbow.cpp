#include "NightStructure.h"
#include "NightLandscape.h"
#include "NightAtlas.h"
#include "Misc/App.h"

// Two landmarks of living rock, each with a smaller neighbour of another shape.
//
//  Saffron Dunes    The Wrung Arch, two strands of sandstone twisted together over
//                   the mouth of a slot canyon. Then the Breaker, a stone wave with
//                   a table rock beside it.
//  Goldwind Downs   Leviathan, an opalised whale that falls out of a chalk cliff
//                   into the wheat. Then the Listening Stone, an ammonite as tall as
//                   a house that leans on a fin of the same chalk.
//
// Local +X looks down the approach, and the ground is flat at zero. The terrain
// itself carries every chest and walk. Rock is terrain too. Its bodies are blocks
// without a panel, which nothing can break, and all of its art is on one paving.
//
// A bluff is what lies between two edges. Its bodies are cut from the same edges as
// its art, so the two can't drift apart. The weather moves a face by a hand's
// breadth up to head height, and by as much as it likes above that.
//
// Ornate only ever guards art. Bodies, chests and walks never look at it.
namespace ShoalArt
{
void Dustbow(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant);

namespace DustbowArt
{
using V=FVector;
using XY=FVector2D;
using C=FLinearColor;

constexpr double Tau=UE_DOUBLE_TWO_PI;
constexpr double Deg=UE_DOUBLE_PI/180.;
// How far a body stands back from the face that is seen.
constexpr double Shy=6.;
// Art that lies deeper than this inside some other body is never drawn.
constexpr double Sunken=46.;

static V Lift(double Z){return V(0.,0.,Z);}
static V Ray(double A){return V(cos(A),sin(A),0.);}
static C Blend(C A,C B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
static double Ease(double Lo,double Hi,double X){return FMath::SmoothStep(Lo,Hi,X);}
static double Bell(double X,double At,double Wide){return exp(-FMath::Square((X-At)/Wide));}
// Noise by index and never by sequence, so that one stone more or less leaves all
// of the others as they were.
static double Chance(uint32 Key,int K)
{
    uint32 H=(uint32(K)*0x9e3779b1u)^Key;
    H^=H>>15;H*=0x85ebca6bu;
    H^=H>>13;H*=0xc2b2ae35u;
    H^=H>>16;
    return H/4294967296.;
}
// The same along a line, smooth and between -1 and 1.
static double Drift(uint32 Key,double X)
{
    const double Base=floor(X),U=X-Base;
    const int K=int(Base);
    return 2.*FMath::Lerp(Chance(Key,K),Chance(Key,K+1),U*U*(3.-2.*U))-1.;
}

// Four pigments, from the damp foot of a stone to its rubbed edges. Every set begins
// in the same violet dusk as the sky.
struct FOre
{
    C Dusk,Body,Lit,Worn;
    FOre(uint32 Shade,uint32 Mid,uint32 Sun,uint32 Edge,float Glow=0.f)
        :Dusk(Reef::Dye(Shade,Glow*.4f)),Body(Reef::Dye(Mid,Glow*.8f)),Lit(Reef::Dye(Sun,Glow)),Worn(Reef::Dye(Edge,Glow)){}
    C At(double T) const
    {
        if(T<.42)return Blend(Dusk,Body,T/.42);
        if(T<.76)return Blend(Body,Lit,(T-.42)/.34);
        return Blend(Lit,Worn,(T-.76)/.24);
    }
};
// One bed of the rock. Top is the height of its head and Proud how far a hard one
// stands out, or a soft one has worn back.
struct FBed {double Top,Proud;int Ore;double Tone;};
// The Dunes and the Downs each have a palette of their own, so both count from zero.
enum EOre {Vermilion,Rust,Coral,Ochre,Sandy,Cream,
    Chalk=0,Marl,Flint,Turf,Bone,Opal,Agate};
constexpr FBed Dunes[]={
    {70,8,Rust,-.06},{215,-5,Vermilion,0},{262,9,Ochre,.04},{430,-10,Vermilion,.03},{470,15,Cream,.08},
    {700,-3,Coral,0},{742,12,Rust,-.04},{930,-13,Vermilion,.05},{1010,22,Rust,-.02},{1240,-4,Ochre,.02},
    {1275,9,Cream,.08},{1490,-12,Vermilion,.04},{1560,22,Coral,.04},{1800,-3,Vermilion,0},{1846,12,Sandy,.08},
    {2030,-10,Coral,.02},{2110,20,Rust,0},{2330,-4,Vermilion,.06},{2380,14,Cream,.06},{2600,-8,Ochre,0},
    {2700,22,Rust,.02},{2960,-4,Vermilion,.05},{3010,14,Sandy,.08},{3800,-6,Coral,.04}};
// Chalk is laid down in thick quiet beds with a string of flints on each.
constexpr FBed Downs[]={
    {58,8,Marl,-.05},{190,-4,Chalk,0},{206,5,Flint,0},{395,4,Chalk,.03},{412,-5,Flint,.05},
    {640,-6,Marl,.02},{980,8,Chalk,.04},{998,6,Flint,0},{1210,-5,Marl,.04},{1540,9,Chalk,.03},
    {1560,-4,Flint,.06},{1700,4,Chalk,.05},{1716,6,Flint,0},{2050,-7,Marl,.05},{2420,10,Chalk,.05},
    {2440,-4,Flint,.04},{2760,3,Chalk,.06},{2778,5,Flint,.02},{3800,-5,Chalk,.05}};
// No bed lies quite level. The same fold runs through every rock of a site, so a
// stripe carries on from one wall to the next.
static double Fold(bool Pale,XY P)
{
    if(Pale)return 16.*sin(.0012*P.Y+.4)+9.*sin(.0031*P.Y+.002*P.X)-.008*P.Y;
    return 26.*sin(.0017*P.X+.0009*P.Y+.6)+14.*sin(.0031*P.Y-.0011*P.X)+.012*P.X;
}

// A smooth curve through a row of nodes. The first is at zero, and there is one for
// each whole number.
struct FCurve
{
    TArray<V> Nodes;
    V At(double U) const
    {
        const int Last=Nodes.Num()-1;
        const double S=FMath::Clamp(U,0.,double(Last));
        const int K=FMath::Min(int(S),Last-1);
        const double T=S-K;
        const V A=Nodes[FMath::Max(K-1,0)],B=Nodes[K],D=Nodes[K+1],E=Nodes[FMath::Min(K+2,Last)];
        return B+((D-A)+((A*2.-B*5.+D*4.-E)+((B-D)*3.+E-A)*T)*T)*(.5*T);
    }
    // From 0 to 1 over the whole length.
    V Share(double T) const {return At(T*(Nodes.Num()-1));}
    XY Flat(double U) const {return XY(At(U));}
    // For a path in the plan with half of its width in Z. Way is 1 for the edge on
    // the left and -1 for the right.
    XY Bank(double U,double Way) const
    {
        const V Here=At(U);
        const XY Run=(Flat(U+.01)-Flat(U-.01)).GetSafeNormal();
        return XY(Here)+XY(-Run.Y,Run.X)*(Way*Here.Z);
    }
};

// A welded surface. Faces run counterclockwise as seen from outside.
struct FKnot
{
    V At;
    C Tint;
    float Rough;
    bool Sunk;
};
struct FSkin
{
    TArray<FKnot> Knots;
    TArray<int> Faces;

    int Knot(V At,C Tint,double Rough=.9){return Knots.Add({At,Tint,float(Rough),false});}
    void Tri(int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);}
    // Folded along the shorter diagonal.
    void Quad(int A,int B,int D,int E)
    {
        const double Down=(Knots[A].At-Knots[D].At).SizeSquared(),Rise=(Knots[B].At-Knots[E].At).SizeSquared();
        if(Down<=Rise){Tri(A,B,D);Tri(A,D,E);}
        else{Tri(A,B,E);Tri(B,D,E);}
    }
    // Joins rows of knots that are already in place, from First on.
    void Sew(int First,int Rows,int Cols,bool Closed)
    {
        for(int J=0;J+1<Rows;++J)for(int I=0;I+(Closed?0:1)<Cols;++I)
        {
            const int Next=(I+1)%Cols,Row=First+J*Cols;
            Quad(Row+I,Row+Next,Row+Cols+Next,Row+Cols+I);
        }
    }
    // Joins one closed ring to the next, which may have more knots or fewer. Both start at the
    // same bearing, and whichever has fallen behind takes the next step.
    void Splice(int Low,int Below,int High,int Above)
    {
        if(Below==Above)
        {
            for(int I=0;I<Below;++I)Quad(Low+I,Low+(I+1)%Below,High+(I+1)%Above,High+I);
            return;
        }
        for(int I=0,J=0;I<Below || J<Above;)
        {
            const int A=Low+I%Below,B=High+J%Above;
            if(I<Below && (J==Above || (I+1)*Above<=(J+1)*Below))Tri(A,Low+(++I)%Below,B);
            else Tri(A,High+(++J)%Above,B);
        }
    }
    // Closes a ring over its middle. A lid faces the way that the rows climb.
    void Lid(int First,int Cols,V At,C Tint,double Rough=.9,bool Under=false)
    {
        const int Hub=Knot(At,Tint,Rough);
        for(int I=0;I<Cols;++I)
        {
            const int A=First+I,B=First+(I+1)%Cols;
            if(Under)Tri(Hub,B,A);
            else Tri(Hub,A,B);
        }
    }
};
// A limb along a path from 0 to 1. Shape gives its outline in a frame that always
// keeps to Face, and Coat its colour and finish. Both ends are closed, unless Foot or
// Head says that one of them is out of sight. The answer is its first knot.
template<class FPath,class FShape,class FCoat>
static int Limb(FSkin& Skin,int Rows,int Cols,V Face,const FPath& Path,const FShape& Shape,const FCoat& Coat,bool Foot=true,bool Head=true)
{
    const int First=Skin.Knots.Num();
    for(int J=0;J<Rows;++J)
    {
        const double T=double(J)/(Rows-1);
        const V Way=(Path(FMath::Min(1.,T+.01))-Path(FMath::Max(0.,T-.01))).GetSafeNormal();
        const V X=(Face-Way*(Face|Way)).GetSafeNormal(),Y=Way^X,Core=Path(T);
        for(int I=0;I<Cols;++I)
        {
            const XY Out=Shape(T,I);
            const V P=Core+X*Out.X+Y*Out.Y;
            const Reef::FPaint Paint=Coat(T,I,P);
            Skin.Knot(P,Paint.Color,Paint.Rough);
        }
    }
    Skin.Sew(First,Rows,Cols,true);
    const FKnot Root=Skin.Knots[First],Tip=Skin.Knots[First+(Rows-1)*Cols];
    if(Foot)Skin.Lid(First,Cols,Path(0.),Root.Tint,Root.Rough,true);
    if(Head)Skin.Lid(First+(Rows-1)*Cols,Cols,Path(1.),Tip.Tint,Tip.Rough);
    return First;
}

// ---- Rock

// An alcove in one side of a bluff, under a vault.
struct FAlcove
{
    int Side;
    double From,To,Deep,High;
    static constexpr double Jamb=.13;
    double Hollow(double U,double Z) const
    {
        if(U<=From || U>=To || Z>=High)return 0.;
        const double Broad=FMath::Min(1.,FMath::Min(U-From,To-U)/(Jamb*(To-From)));
        return FMath::Sqrt(Broad*(2.-Broad)*(1.-pow(FMath::Max(0.,Z)/High,2.4)));
    }
};
enum class EStone : uint8 {Sand,Wave,Chalk};
// Going from From to To, the rock is on the left of edge 0 and on the right of edge 1.
struct FBluff
{
    TFunction<XY(double)> Edge[2];
    TFunction<double(double)> Top;
    double From=0.,To=1.;
    double Floor=0.;                     // over zero for one that stands on another
    EStone Stone=EStone::Sand;
    int Slot=INDEX_NONE;                 // the side that the wind has polished
    int Nose=3;                          // columns across either end
    double Pace=135.;                    // between columns
    double Mat=44.,Eave=20.;             // the hard crown, or the turf
    uint32 Key=1;
    int Mass=0;
    TArray<double> Cuts[2],Roofs,Joints; // where bodies meet, and where the rock has split
    TArray<FAlcove> Alcoves;
    bool Canyon=false;                   // carved finely and mapped in the round, for the Wrung Arch alone
};
// One upright line on the face of a bluff.
struct FStave
{
    XY At=XY::ZeroVector,Out=XY::ZeroVector;
    double U=0.,Along=0.,Top=0.,Crack=0.,Shift=0.,Base=0.,Rim=0.;
    int Side=2;
};
// A rope of rock. Its section is an ellipse that turns as it goes, and the beds turn
// with it.
struct FBand {double Wide,Proud;int Ore;double Tone;};
struct FStrand
{
    FCurve Path,Size;           // radius in the X of Size
    double Long=1.3,Short=.78;  // the two halves of the section, for each cm of radius
    double Turn0=0.,Turn1=0.;   // bearing of the thin axis at either end
    V Face=V::ForwardVector;
    TConstArrayView<FBand> Bands;
    int Rows=60;
    uint32 Key=1;
    int Mass=0;

    double Girth(double T) const {return Size.Share(T).X;}
    void Frame(double T,V& Thin,V& Broad,V& Way) const
    {
        Way=(Path.Share(FMath::Min(1.,T+.004))-Path.Share(FMath::Max(0.,T-.004))).GetSafeNormal();
        const V X=(Face-Way*(Face|Way)).GetSafeNormal(),Y=Way^X;
        const double A=FMath::Lerp(Turn0,Turn1,T);
        Thin=X*cos(A)+Y*sin(A);
        Broad=Y*cos(A)-X*sin(A);
    }
};
struct FSolid {V At,Half;FQuat Turn;int Mass;};

// ---- One site, in its own coordinates.

struct FScape
{
    FNightBuild Kit;
    const bool Ornate;
    const int Rock;             // the paving that everything fixed is painted on
    TArray<FOre> Ores;
    TArray<FSolid> Solids;
    TArray<TArray<V>> Lanes;
    TArray<V> Nests;
    TArray<FBluff> Bluffs;
    int Masses=0;
    const bool Chalky;          // the Downs, and otherwise the Dunes

    FScape(FNightLandscape& Site,V Origin,double Yaw,bool Pale)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Rock(Kit.Paving(true)),Chalky(Pale)
    {
        // In the order of EOre.
        if(Pale)Ores={{0x7f7fa2,0xd2cfc9,0xf3ecda,0xfffdf0,.02f},{0x6d7193,0xb6bac0,0xddd9cb,0xf8f1dc},
            {0x23283f,0x3d4a63,0x66778a,0xa9b8b8},{0x5f5530,0xb08a2e,0xe4b33c,0xfbe48c},
            {0x24405c,0x4f8791,0x9cc8bd,0xfbf0d2},{0x1d5f7c,0x2fb3b5,0x8ff0d8,0xfff3cf,.07f},
            {0x7c3a2a,0xd97b34,0xffb95c,0xfff0c0,.09f}};
        else Ores={{0x5e2444,0xb8432b,0xe56b3d,0xffb27a},{0x4c2140,0x8e3830,0xc4593a,0xf09a66},
            {0x6c3350,0xcf6248,0xf08e68,0xffceaa},{0x70403f,0xd08a3c,0xf2b65c,0xffe0a2},
            {0x94524a,0xdc9250,0xf5c884,0xffecc0},{0x825a66,0xe6bd92,0xfbe2b6,0xfff7de}};
    }

    // Bodies, chests and walks. All of these run everywhere.
    void Block(V At,V Half,FQuat Turn,int Mass)
    {
        Kit.Site.Block(Kit.At(At),Half,Kit.Turn(Turn));
        Solids.Add({At,Half,Turn,Mass});
    }
    // A body along two square axes. Routes and landings are judged along the Z of a
    // box, so that is always its most upright axis.
    void Beam(V At,V Along,V Side,double Long,double Wide,double Thick,int Mass)
    {
        const V Axis[3]={Along,Side,Along^Side};
        const double Half[3]={Long,Wide,Thick};
        int High=0;
        for(int K=1;K<3;++K)if(FMath::Abs(Axis[K].Z)>FMath::Abs(Axis[High].Z))High=K;
        const int East=(High+1)%3,South=(High+2)%3;
        const double Way=Axis[High].Z<0.?-1.:1.;
        const V X=Axis[East]*Way,Z=Axis[High]*Way;
        Block(At,V(Half[East],Half[South],Half[High]),FRotationMatrix::MakeFromXZ(X,Z).ToQuat(),Mass);
    }
    void Chest(V Foot,double Yaw)
    {
        Kit.Chest(Foot,Yaw);
        Nests.Add(Foot);
    }
    void Walk(const TArray<V>& Feet)
    {
        Kit.Walk(Feet);
        Lanes.Add(Feet);
    }

    // Cut the bodies of a bluff, and keep it to be drawn.
    void Raise(FBluff Bluff)
    {
        Bluff.Mass=++Masses;
        for(int Side=0;Side<2;++Side)
            for(int K=0;K+1<Bluff.Cuts[Side].Num();++K)Slab(Bluff,Side,K);
        for(int K=0;K+1<Bluff.Roofs.Num();++K)Roof(Bluff,Bluff.Roofs[K],Bluff.Roofs[K+1]);
        Bluffs.Add(MoveTemp(Bluff));
    }
    // One stretch of one side. With cuts on both sides each takes half of the rock.
    void Slab(const FBluff& B,int Side,int K)
    {
        const TArray<double>& Cuts=B.Cuts[Side];
        const double U=Cuts[K],W=Cuts[K+1];
        const XY Start=B.Edge[Side](U),End=B.Edge[Side](W),Way=(End-Start).GetSafeNormal();
        const XY In=Side?XY(Way.Y,-Way.X):XY(-Way.Y,Way.X);
        const XY Across=(B.Edge[1-Side](U)+B.Edge[1-Side](W)-Start-End)*.5;
        const double Thick=FMath::Max(60.,Across|In);
        const double Depth=B.Cuts[1-Side].IsEmpty()?Thick-2.*Shy:.5*Thick+30.;
        // Round a hollow bend the boxes would leave a wedge between them. Let them
        // run on into the rock there, but never out of it at a corner.
        auto Spare=[&](int Other)
        {
            if(!Cuts.IsValidIndex(Other) || !Cuts.IsValidIndex(Other+1))return B.Floor>0.?0.:33.;
            const XY Next=(B.Edge[Side](Cuts[Other+1])-B.Edge[Side](Cuts[Other])).GetSafeNormal();
            const double Veer=(Other>K?Way^Next:Next^Way)*(Side?1.:-1.);
            return Veer>0.?Depth*Veer/(1.+FMath::Max(0.,Way|Next))+3.:0.;
        };
        const double Before=Spare(K-1),After=Spare(K+1),Long=(End-Start).Size();
        const double Peak=B.Roofs.IsEmpty()?.5*(B.Top(U)+B.Top(W))+4.:FMath::Min(B.Top(U),B.Top(W))-12.;
        const double Base=B.Floor>0.?B.Floor:-40.;
        auto Put=[&](double Near,double Far,double Lo,double Hi)
        {
            const XY Mid=(Start+End)*.5+Way*(.5*(After-Before))+In*(.5*(Near+Far));
            Block(V(Mid,.5*(Lo+Hi)),V(.5*(Long+Before+After),.5*(Far-Near),.5*(Hi-Lo)),FQuat(V::UpVector,atan2(Way.Y,Way.X)),B.Mass);
        };
        if(B.Stone==EStone::Wave && Side==B.Slot)
        {
            // Hollow at the foot, and over your head at the shoulder. The crest itself
            // belongs to the roof.
            Put(44.,Depth,Base,.66*Peak);
            Put(-.07*Peak,Depth,.66*Peak,Peak);
            return;
        }
        const FAlcove* Nook=B.Alcoves.FindByPredicate([&](const FAlcove& A)
        {
            return A.Side==Side && A.From<.5*(U+W) && A.To>.5*(U+W);
        });
        if(Nook)Put(Nook->Deep+Shy,Shy+Depth,Base,Nook->High);
        Put(Shy,Shy+Depth,Nook?Nook->High:Base,Peak);
    }
    // A sloping top, for a bluff that climbs too fast for level boxes. That of a wave
    // reaches out over its crest.
    void Roof(const FBluff& B,double U,double W)
    {
        const XY Wide=(B.Edge[1](U)-B.Edge[0](U)+B.Edge[1](W)-B.Edge[0](W))*.5;
        const double Lip=B.Stone==EStone::Wave?.08*(B.Top(U)+B.Top(W)):0.;
        const XY Out=Wide.GetSafeNormal()*(-.5*Lip);
        const V Start((B.Edge[0](U)+B.Edge[1](U))*.5+Out,B.Top(U)),End((B.Edge[0](W)+B.Edge[1](W))*.5+Out,B.Top(W));
        const V Way=(End-Start).GetSafeNormal(),Side=V(-Way.Y,Way.X,0.).GetSafeNormal();
        const double Thick=.5*FMath::Abs(End.Z-Start.Z)*XY(Way).Size()+60.;
        Beam((Start+End)*.5-(Way^Side)*Thick,Way,Side,.5*(End-Start).Size()+6.,.5*(Wide.Size()+Lip)-34.,Thick,B.Mass);
    }
    // Part of a strand. The foot of one takes a crossed pair, which leaves no corner
    // for anybody to catch on.
    void Span(const FStrand& S,double T0,double T1,bool Foot=false)
    {
        V Thin,Broad,Way;
        const double Mid=.5*(T0+T1),R=S.Girth(Mid);
        S.Frame(Mid,Thin,Broad,Way);
        const V Start=S.Path.Share(T0),End=S.Path.Share(T1),Along=(End-Start).GetSafeNormal();
        const V Side=(Broad-Along*(Broad|Along)).GetSafeNormal();
        const V Heart=(Start+End)*.25+S.Path.Share(Mid)*.5;     // halfway into the bend
        const double Long=.5*(End-Start).Size()+(Foot?0.:.12*R);
        if(!Foot)Beam(Heart,Along,Side,Long,.88*S.Long*R,.88*S.Short*R,S.Mass);
        else for(const XY Cut:{XY(.91,.54),XY(.62,.87)})
            Beam(Heart,Along,Side,Long,Cut.X*S.Long*R,Cut.Y*S.Short*R,S.Mass);
    }

    // Sets a chest Deep into an alcove, looking out. Its walk has to end where this says.
    V Hide(const FBluff& B,int Nook,double Deep)
    {
        const FAlcove& A=B.Alcoves[Nook];
        const XY Start=B.Edge[A.Side](A.From),End=B.Edge[A.Side](A.To),Way=(End-Start).GetSafeNormal();
        const XY In=A.Side?XY(Way.Y,-Way.X):XY(-Way.Y,Way.X);
        const V Foot((Start+End)*.5+In*Deep,0.),Face(-In.X,-In.Y,0.);
        Chest(Foot,atan2(Face.Y,Face.X));
        return Foot+Face*142.;
    }

    // Where there is room for loose things. Pad is kept from every walk and chest.
    bool Aside(XY P,double Pad) const
    {
        for(const TArray<V>& Lane:Lanes)for(int I=1;I<Lane.Num();++I)
            if(FMath::PointDistToSegmentSquared(V(P,0.),Lane[I-1],Lane[I])<Pad*Pad)return false;
        for(const V& Nest:Nests)if((XY(Nest)-P).SizeSquared()<FMath::Square(Pad+64.))return false;
        return true;
    }
    // And from every body that comes down to the ground.
    bool Clear(XY P,double Pad) const
    {
        for(const FSolid& S:Solids)
        {
            const V D=S.Turn.UnrotateVector(V(P,20.)-S.At).GetAbs()-S.Half;
            if(D.GetMax()<Pad)return false;
        }
        return true;
    }

    // Art. Nothing from here on runs on a headless peer.
    // The painted ground at one spot, for whatever has to fade into it.
    C Soil(XY P) const
    {
        C Dirt=NightReach::Climate(XY(Kit.At(V(P,0.)))).Paint;
        Dirt.A=0.f;
        return Dirt;
    }
    void Bury(FSkin& Skin,int Mass) const
    {
        for(FKnot& Knot:Skin.Knots)
            Knot.Sunk=Solids.ContainsByPredicate([&](const FSolid& S)
            {
                return S.Mass!=Mass && (S.Half-S.Turn.UnrotateVector(Knot.At-S.At).GetAbs()).GetMin()>Sunken;
            });
    }
    // Bends sharper than Crease, a cosine, keep a hard edge. Everything gentler is
    // shaded as one curve. What lies in the ground or in other rock is left out.
    // A face only takes the light of faces that lean much like itself, so two neighbours
    // on a tight curve can differ, and that suits broken rock. Where it is Flowing, all
    // that hang together round a knot agree on one light and no seam shows.
    void Lay(const FSkin& Skin,double Crease,bool Flowing=false)
    {
        Reef::FReefMesh& Mesh=Kit.Art(Rock);
        const FQuat Turn=Kit.Turn();
        const TArray<int>& Faces=Skin.Faces;
        const int Count=Faces.Num()/3,Size=Skin.Knots.Num();
        TArray<V> Broad,Unit;
        Broad.Reserve(Count);Unit.Reserve(Count);
        TArray<int> First,Around;
        First.SetNumZeroed(Size+1);
        for(int K=0;K<Count;++K)
        {
            const V A=Skin.Knots[Faces[3*K]].At;
            const V N=(Skin.Knots[Faces[3*K+1]].At-A)^(Skin.Knots[Faces[3*K+2]].At-A);
            Broad.Add(N);
            Unit.Add(N.GetSafeNormal(1.e-4));
            for(int J=0;J<3;++J)++First[Faces[3*K+J]+1];
        }
        for(int K=1;K<=Size;++K)First[K]+=First[K-1];
        TArray<int> Next=First;
        Around.SetNumZeroed(Faces.Num());
        for(int K=0;K<Faces.Num();++K)Around[Next[Faces[K]]++]=K/3;
        TArray<TArray<int,TInlineAllocator<4>>> Twins;
        Twins.SetNum(Size);
        // Whether two faces that meet at a knot share an edge there as well.
        auto Hinged=[&](int A,int B,int Id)
        {
            for(int I=0;I<3;++I)for(int J=0;J<3;++J)
                if(Faces[3*A+I]!=Id && Faces[3*A+I]==Faces[3*B+J])return true;
            return false;
        };
        TArray<int,TInlineAllocator<24>> Patch;
        // Only while Draped. Faces that look the same way and lie near each other make a
        // piece, and its stone is laid flat from the side that they look to.
        struct FSheaf {TArray<FChip> Chips;TArray<int> Faces;TMap<int,int> Seen;};
        TMap<uint32,FSheaf> Sheaves;
        for(int K=0;K<Count;++K)
        {
            if(Unit[K].IsZero())continue;
            double Highest=-1.e9;
            bool Hidden=true;
            for(int J=0;J<3;++J)
            {
                const FKnot& Knot=Skin.Knots[Faces[3*K+J]];
                Highest=FMath::Max(Highest,Knot.At.Z);
                Hidden=Hidden && Knot.Sunk;
            }
            if(Hidden || Highest<-1.5)continue;
            int Corner[3]={};
            V Shown[3];
            for(int J=0;J<3;++J)
            {
                const int Id=Faces[3*K+J];
                V Sum=V::ZeroVector;
                if(Flowing)
                {
                    Patch.Reset();
                    Patch.Add(K);
                    for(int P=0;P<Patch.Num();++P)
                    {
                        Sum+=Broad[Patch[P]];
                        for(int F=First[Id];F<First[Id+1];++F)
                        {
                            const int Other=Around[F];
                            if((Unit[Other]|Unit[Patch[P]])>=Crease && !Patch.Contains(Other) && Hinged(Other,Patch[P],Id))Patch.Add(Other);
                        }
                    }
                }
                else for(int F=First[Id];F<First[Id+1];++F)
                    if((Unit[Around[F]]|Unit[K])>=Crease)Sum+=Broad[Around[F]];
                Shown[J]=Sum.GetSafeNormal(1.e-6,Unit[K]);
                if(Draped)continue;
                const V Normal=Turn.RotateVector(Shown[J]);
                int Found=INDEX_NONE;
                for(const int Twin:Twins[Id])if((Mesh.N[Twin]|Normal)>.9999)Found=Twin;
                if(Found==INDEX_NONE)
                {
                    const FKnot& Knot=Skin.Knots[Id];
                    Found=Mesh.P.Num();
                    Mesh.Vertex(Kit.At(Knot.At),Normal,Reef::FPaint(Knot.Tint,Knot.Rough));
                    Twins[Id].Add(Found);
                }
                Corner[J]=Found;
            }
            if(Draped)
            {
                // Along is level on anything upright and goes round it the way a wall does.
                // On a floor it runs east, and under a ceiling too.
                const V Facing=Unit[K].GetAbs();
                const int Axis=Facing.Z>=Facing.X && Facing.Z>=Facing.Y?2:Facing.X>=Facing.Y?0:1;
                const bool Back=Unit[K][Axis]<0.;
                const V Way=Axis==0?V(0.,Back?-1.:1.,0.):Axis==1?V(Back?1.:-1.,0.,0.):V::ForwardVector;
                V Front=V::ZeroVector;
                Front[Axis]=Back?-1.:1.;
                const V Rise=Front^Way;
                const V Middle=(Skin.Knots[Faces[3*K]].At+Skin.Knots[Faces[3*K+1]].At+Skin.Knots[Faces[3*K+2]].At)/3.;
                const int East=int(floor((Middle|Way)/420.))&1023,North=int(floor((Middle|Rise)/420.))&1023;
                FSheaf& Sheaf=Sheaves.FindOrAdd(uint32(2*Axis+(Back?1:0))+8u*uint32(East)+8192u*uint32(North));
                for(int J=0;J<3;++J)
                {
                    const int Id=Faces[3*K+J];
                    const int* Found=Sheaf.Seen.Find(Id);
                    if(!Found || (Sheaf.Chips[*Found].Normal|Shown[J])<=.9999)
                    {
                        const FKnot& Knot=Skin.Knots[Id];
                        Found=&Sheaf.Seen.Add(Id,Sheaf.Chips.Num());
                        Sheaf.Chips.Add({Knot.At,Shown[J],Way,XY(Knot.At|Way,Knot.At|Rise),Knot.Tint,Knot.Rough,false});
                    }
                    Sheaf.Faces.Add(*Found);
                }
                continue;
            }
            // Reef faces run clockwise.
            Mesh.Tri(Corner[0],Corner[2],Corner[1]);
        }
        for(const TPair<uint32,FSheaf>& Sheaf:Sheaves)Mount(Sheaf.Value.Chips,Sheaf.Value.Faces);
    }
    const FOre& Ore(int K) const {return Ores[K];}

    // How far the weather has moved a face at one height, outwards if positive.
    double Weather(const FBluff& B,const FStave& S,double Z,double Proud) const
    {
        const double Phase=.37*double(B.Key%17u),Free=Ease(190.,780.,Z);
        const double Tall=FMath::Clamp(Z/FMath::Max(1.,S.Top),0.,1.);
        const bool Polished=S.Side==B.Slot;
        const double Flow=sin(.0088*S.Along+Phase+.9*sin(.0021*Z+2.*Phase)+.0016*Z);
        const double Rill=sin(.0213*S.Along-.0037*Z+3.1*Phase);
        double Out=0.;
        if(B.Stone==EStone::Chalk)
        {
            // Rounded buttresses with sharp gullies between, over a notch that the
            // sea once cut.
            const double Pier=FMath::Abs(sin(.0061*S.Along+Phase+.3*sin(.0012*Z+Phase)))-.64;
            const double Flute=FMath::Abs(sin(.0187*S.Along+2.1*Phase+.5*sin(.0021*Z)))-.64;
            Out=Pier*(16.+92.*Free)+Flute*(6.+26.*Free)+S.Shift*(8.+34.*Free)-S.Crack*(22.+44.*Free)
                +Proud*(.5+.9*Free)-22.*Bell(Z,118.,78.)-46.*Tall;
        }
        else if(Polished && B.Stone==EStone::Wave)
        {
            const double Curl=.2*S.Top;
            Out=Curl*(1.06*Ease(.5,1.,Tall)-.66*sin(UE_DOUBLE_PI*FMath::Min(1.,Tall/.74)))+7.*Flow+3.*Rill+.45*Proud;
        }
        else
        {
            // Water and sand have smoothed the slot, and its sides lean together over
            // the path. Everywhere else the rock has come away in blocks.
            if(Polished)Out=Flow*(8.+38.*Free)+Rill*(3.+12.*Free)+40.*Free-S.Crack*(14.+26.*Free);
            else Out=Flow*(6.+20.*Free)+Rill*(3.+9.*Free)+S.Shift*(10.+46.*Free)-S.Crack*(30.+46.*Free)-26.*Tall;
            Out+=Proud*(.36+.84*Free)-15.*Bell(Z,104.,62.);
        }
        for(const FAlcove& A:B.Alcoves)
        {
            if(A.Side!=S.Side)continue;
            const double Hollow=A.Hollow(S.U,Z);
            Out=Out*(1.-.6*Hollow)-A.Deep*Hollow;
        }
        return Out;
    }
    // Where the columns stand. Splits and alcoves say where they need theirs, and the
    // rest are spread evenly between.
    static TArray<double> Stations(const FBluff& B)
    {
        double Long=0.;
        XY Last[2]={B.Edge[0](B.From),B.Edge[1](B.From)};
        for(int K=1;K<=40;++K)for(int Side=0;Side<2;++Side)
        {
            const XY Next=B.Edge[Side](FMath::Lerp(B.From,B.To,K/40.));
            Long+=.5*(Next-Last[Side]).Size();
            Last[Side]=Next;
        }
        const double Unit=(B.To-B.From)/FMath::Max(1.,Long);
        TArray<double> Fixed;
        for(const double J:B.Joints)for(const double Off:{-13.,0.,13.})Fixed.Add(J+Off*Unit);
        for(const FAlcove& A:B.Alcoves)
        {
            const double Jamb=FAlcove::Jamb*(A.To-A.From);
            for(const double At:{A.From,A.From+.4*Jamb,A.From+Jamb,A.To-Jamb,A.To-.4*Jamb,A.To})Fixed.Add(At);
        }
        TArray<double> Marks=Fixed;
        const int Count=FMath::Max(4,int(Long/B.Pace+.5));
        for(int K=0;K<=Count;++K)
        {
            const double At=FMath::Lerp(B.From,B.To,double(K)/Count);
            const double Gap=K==0 || K==Count?1.e-6:.42*B.Pace*Unit;
            if(!Fixed.ContainsByPredicate([&](double Other){return FMath::Abs(Other-At)<Gap;}))Marks.Add(At);
        }
        Marks.Sort();
        return Marks;
    }
    // All the way round, counterclockwise from above: along edge 0, across the far
    // end, back along edge 1 and across the near end.
    static TArray<FStave> Fence(const FBluff& B,const TArray<double>& Marks)
    {
        TArray<FStave> Ring;
        auto Put=[&](XY At,double U,int Side)
        {
            FStave& S=Ring.AddDefaulted_GetRef();
            S.At=At;
            S.U=U;
            S.Side=Side;
            S.Top=B.Top(U);
            int Stack=0;
            for(const double J:B.Joints)
            {
                Stack+=J<U?1:0;
                if(FMath::Abs(U-J)<1.e-9)S.Crack=1.;
            }
            S.Shift=Chance(B.Key*31u+uint32(Side),Stack)-.5;
        };
        auto Turn=[&](double U,int Side)
        {
            const double Back=(Side?.01:-.01)*(B.To-B.From);
            const XY Start=B.Edge[Side](U),End=B.Edge[1-Side](U);
            const XY Way=(Start+End-B.Edge[0](U+Back)-B.Edge[1](U+Back)).GetSafeNormal();
            const double Bulge=FMath::Min(60.,.12*(End-Start).Size());
            for(int K=1;K<=B.Nose;++K)
            {
                const double Share=double(K)/(B.Nose+1);
                Put(FMath::Lerp(Start,End,Share)+Way*(Bulge*FMath::Sqrt(sin(UE_DOUBLE_PI*Share))),U,2);
            }
        };
        for(int I=0;I<Marks.Num();++I)Put(B.Edge[0](Marks[I]),Marks[I],0);
        Turn(B.To,0);
        for(int I=Marks.Num()-1;I>=0;--I)Put(B.Edge[1](Marks[I]),Marks[I],1);
        Turn(B.From,1);
        const int Count=Ring.Num();
        double Run=0.;
        for(int I=0;I<Count;++I)
        {
            const XY Step=Ring[(I+1)%Count].At-Ring[(I+Count-1)%Count].At;
            Ring[I].Out=XY(Step.Y,-Step.X).GetSafeNormal();
            if(I)Run+=(Ring[I].At-Ring[I-1].At).Size();
            Ring[I].Along=Run;
        }
        return Ring;
    }
    // The beds between two heights, cut finely near the ground and coarsely above, where High
    // is the most that one step takes in the red rock.
    struct FLayer {double Z;const FBed* Bed;};
    static TArray<FLayer> Strata(bool Pale,double Foot,double Highest,double High=205.)
    {
        TArray<FLayer> Layers;
        const TConstArrayView<FBed> Beds=Pale?MakeArrayView(Downs):MakeArrayView(Dunes);
        for(const FBed& Bed:Beds)
        {
            if(Bed.Top<=Foot+1.)continue;
            if(Foot>=Highest)break;
            const double Step=Foot<560.?(Pale?100.:78.):(Pale?300.:High);
            const int Parts=FMath::Max(1,int(ceil((Bed.Top-Foot)/Step-.15)));
            for(int K=0;K<=Parts;++K)Layers.Add({FMath::Lerp(Foot,Bed.Top,double(K)/Parts)+(K?0.:3.),&Bed});
            Foot=Bed.Top;
        }
        return Layers;
    }
    void Carve(const FBluff& B)
    {
        if(B.Canyon)
        {
            Chisel(B);
            return;
        }
        const TArray<double> Marks=Stations(B);
        TArray<FStave> Ring=Fence(B,Marks);
        const bool Pale=B.Stone==EStone::Chalk;
        const int Cols=Ring.Num(),Count=Marks.Num(),Across=B.Nose;
        double Highest=0.;
        for(const FStave& S:Ring)Highest=FMath::Max(Highest,S.Top);
        // A wave curls over up there, so it gets another ring.
        const TArray<FLayer> Layers=Strata(Pale,B.Floor>0.?B.Floor:-24.,Highest,B.Stone==EStone::Wave?120.:205.);
        FSkin Skin;
        TArray<bool> Shut;
        Shut.Init(false,Cols);
        for(const FLayer& L:Layers)for(int I=0;I<Cols;++I)
        {
            FStave& S=Ring[I];
            if(Shut[I])
            {
                // Already under the crown. Rows that fold up here are never drawn.
                const FKnot Same=Skin.Knots[Skin.Knots.Num()-Cols];
                Skin.Knots.Add(Same);
                continue;
            }
            const bool Sole=Skin.Knots.Num()<Cols;
            double Z=L.Z+(Sole?0.:Fold(Pale,S.At)*Ease(40.,420.,L.Z));
            if(Z>=S.Top-B.Mat){Z=S.Top-B.Mat;Shut[I]=true;}
            const double Out=Weather(B,S,Z,L.Bed->Proud);
            if(Sole)S.Base=Out;
            S.Rim=Out;
            // Whatever stands out is bleached. Hollows, splits and the damp foot of
            // a wall keep the dusk.
            double Tone=.5+L.Bed->Tone+.08*Z/S.Top+FMath::Clamp(.0021*Out,-.25,.13)-.15*(1.-Ease(-10.,170.,Z))
                -.3*S.Crack+.05*Drift(B.Key^0x51u,.006*S.Along+.0013*Z);
            // Rain leaves long dark streaks down a face.
            if(S.Side!=B.Slot)Tone-=(Pale?.1:.2)*Ease(.2,.85,Drift(B.Key^0x9du,.0083*S.Along))*Ease(260.,760.,Z);
            Skin.Knot(V(S.At+S.Out*Out,Z),Ore(L.Bed->Ore).At(Tone),Pale?.87:.9);
        }
        auto Ground=[&](XY P,double Tone){return Pale?Blend(Ore(Turf).At(Tone+.12),Soil(P),.3):Ore(Sandy).At(Tone);};
        for(int J=0;J<3;++J)for(int I=0;I<Cols;++I)
        {
            const FStave& S=Ring[I];
            const XY P=S.At+S.Out*(S.Rim+(J==0?B.Eave:J==1?.6*B.Eave:-38.));
            const double Z=S.Top+(J==0?2.-B.Mat:J==1?-5.:6.),Tone=(J==0?.4:.72)+.08*Drift(B.Key^0x3fu,.01*S.Along);
            Skin.Knot(V(P,Z),J==2?Ground(P,.6):Ore(Pale?Turf:Rust).At(Tone));
        }
        const int Rows=Layers.Num()+3,Brim=(Rows-1)*Cols,Crown=Skin.Knots.Num();
        Skin.Sew(0,Rows,Cols,true);
        // The top, from edge to edge.
        auto Left=[&](int I){return Brim+I;};
        auto Right=[&](int I){return Brim+2*Count+Across-1-I;};
        auto Mid=[&](int I,int K){return Crown+I*Across+K;};
        for(int I=0;I<Count;++I)for(int K=0;K<Across;++K)
        {
            const double Share=double(K+1)/(Across+1),Swell=Drift(B.Key^0x6bu,.9*I+3.7*K);
            const V P=FMath::Lerp(Skin.Knots[Left(I)].At,Skin.Knots[Right(I)].At,Share)+Lift(28.*Share*(1.-Share)+6.*Swell);
            Skin.Knot(P,Ground(XY(P),.56+.12*Swell));
        }
        for(int I=0;I+1<Count;++I)for(int K=0;K<=Across;++K)
            Skin.Quad(K?Mid(I,K-1):Left(I),K?Mid(I+1,K-1):Left(I+1),K<Across?Mid(I+1,K):Right(I+1),K<Across?Mid(I,K):Right(I));
        const int Far=Brim+Count,Near=Brim+2*Count+Across;
        Skin.Tri(Left(Count-1),Far,Mid(Count-1,0));
        Skin.Tri(Far+Across-1,Right(Count-1),Mid(Count-1,Across-1));
        Skin.Tri(Right(0),Near,Mid(0,Across-1));
        Skin.Tri(Near+Across-1,Left(0),Mid(0,0));
        for(int K=0;K+1<Across;++K)
        {
            Skin.Quad(Far+K,Far+K+1,Mid(Count-1,K+1),Mid(Count-1,K));
            Skin.Quad(Near+K,Near+K+1,Mid(0,Across-2-K),Mid(0,Across-1-K));
        }
        Bury(Skin,B.Mass);
        Lay(Skin,Pale?.86:.8);
        if(B.Floor<=0.)Settle(B,Ring);
        // Grass that hangs over the brink.
        if(Pale)for(int I=0;I<2*Cols;++I)
        {
            const int Rim=(Rows-2)*Cols,Post=I/2;
            const V P=FMath::Lerp(Skin.Knots[Rim+Post].At,Skin.Knots[Rim+(Post+1)%Cols].At,.5*(I%2)+.4*Chance(B.Key,I));
            const V Over(Ring[Post].Out,0.);
            Blade(P-Over*9.,P+Over*(20.+26.*Chance(B.Key^0x2c1u,I))+Lift(24.-44.*Chance(B.Key^0x2c2u,I)),Lift(17.),9.,Ore(Turf).At(.24),Ore(Turf).At(.86),.4);
        }
    }
    // Sand that has blown up against the foot of a wall, and what has fallen off it.
    void Settle(const FBluff& B,const TArray<FStave>& Ring)
    {
        const bool Pale=B.Stone==EStone::Chalk;
        const int Cols=Ring.Num();
        FSkin Apron,Scree;
        for(int J=0;J<3;++J)for(int I=0;I<Cols;++I)
        {
            const FStave& S=Ring[I];
            const double Swell=.5+.5*Drift(B.Key^0x77u,.0057*S.Along),Slack=S.Base<-60.?.26:S.Side==B.Slot?.6:1.;
            const double Wide=Slack*(50.+150.*Swell),High=Slack*(8.+30.*Swell*Swell);
            const XY P=S.At+S.Out*(S.Base+(J==0?Wide:J==1?.4*Wide:-30.));
            Apron.Knot(V(P,J==0?-2.5:J==1?.34*High:High),Blend(Soil(P),Ore(Pale?Marl:Sandy).At(.62),.24*J),.93);
        }
        Apron.Sew(0,3,Cols,true);
        Bury(Apron,B.Mass);
        Lay(Apron,.2);
        for(int I=0;I<Cols;++I)
        {
            const FStave& S=Ring[I];
            if(S.Crack>0. || S.Base<-60. || Chance(B.Key^0x2b1u,I)>.36)continue;
            const bool Path=S.Side==B.Slot;
            const double Size=FMath::Lerp(8.,Path?16.:34.,FMath::Square(Chance(B.Key^0x2b2u,I)));
            const XY P=S.At+S.Out*(S.Base+.5*Size+Chance(B.Key^0x2b3u,I)*(Path?26.:120.));
            if(!Aside(P,60.) || !Clear(P,-.4*Size))continue;
            const FOre& Dye=Ore(Pale?(I%5?Chalk:Flint):(I%3?Vermilion:Cream));
            Cobble(Scree,V(P,0.),V(1.1*Size,.8*Size,.42*Size),Tau*Chance(B.Key,I),B.Key+uint32(I),Dye.At(.34),Dye.At(.74));
        }
        Lay(Scree,.86);
    }

    // ---- The canyon of the Wrung Arch, which is cut knot by knot as its ropes are.

    // One corner of rock that knows its own place on the stone. Lie is in cm along the face
    // and up it, and Way is where along runs. Up is always the normal crossed with Way.
    struct FChip {V At,Normal,Way;XY Lie;C Tint;float Rough;bool Sunk;};
    // Rock that goes through Lay is told to the engraver too, from six sides, while this is set.
    bool Draped=false;
    // Folded along the shorter diagonal, and counterclockwise as seen from outside.
    static void Square(const TArray<FChip>& Chips,TArray<int>& Faces,int A,int B,int D,int E)
    {
        const bool Down=(Chips[A].At-Chips[D].At).SizeSquared()<=(Chips[B].At-Chips[E].At).SizeSquared();
        for(const int Id:{A,B,Down?D:E,Down?A:B,D,E})Faces.Add(Id);
    }
    // Lays one piece down with corners of its own, and tells the engraver where each of them
    // lies on the stone, so that it has nothing to guess. What is in the ground or deep in
    // other rock is left out, as Lay leaves it out.
    //
    // The engraver begins a part at every face whose corners are all new, and takes a part to
    // reach from its lowest corner to the highest that any face has used so far. So the face
    // that brought the last corner of a piece goes first. Then the piece is one part, from its
    // first corner to its last, and that is how the engraver finds what was told about it.
    void Mount(const TArray<FChip>& Chips,const TArray<int>& Faces)
    {
        Reef::FReefMesh& Mesh=Kit.Art(Rock);
        const FQuat Turn=Kit.Turn();
        TMap<int,int> Seen;
        TArray<int> Corners;
        Reef::FWrap Wrap;
        Wrap.First=Mesh.P.Num();
        int Newest=0;
        for(int K=0;K+2<Faces.Num();K+=3)
        {
            const FChip& A=Chips[Faces[K]];
            const FChip& B=Chips[Faces[K+1]];
            const FChip& D=Chips[Faces[K+2]];
            if(((B.At-A.At)^(D.At-A.At)).SizeSquared()<1.e-4 || (A.Sunk && B.Sunk && D.Sunk) || FMath::Max3(A.At.Z,B.At.Z,D.At.Z)<-1.5)continue;
            for(int J=0;J<3;++J)
            {
                const int Id=Faces[K+J];
                if(const int* Found=Seen.Find(Id))
                {
                    Corners.Add(*Found);
                    continue;
                }
                const FChip& Chip=Chips[Id];
                const int Fresh=Mesh.P.Num();
                Mesh.Vertex(Kit.At(Chip.At),Turn.RotateVector(Chip.Normal),Reef::FPaint(Chip.Tint,Chip.Rough));
                Wrap.At.Add(Chip.Lie);
                Wrap.Way.Add(Turn.RotateVector(Chip.Way));
                Seen.Add(Id,Fresh);
                Newest=Corners.Num()/3;
                Corners.Add(Fresh);
            }
        }
        if(Corners.IsEmpty())return;
        if(Newest)for(int J=0;J<3;++J)Swap(Corners[J],Corners[3*Newest+J]);
        // Reef faces run clockwise.
        for(int K=0;K<Corners.Num();K+=3)Mesh.Tri(Corners[K],Corners[K+2],Corners[K+1]);
        Mesh.Wraps.Add(MoveTemp(Wrap));
    }

    // A wall or a tower of the canyon. It stands on the same edges as Carve would have used,
    // under the same weather, alcoves and crown, so every body, chest and walk is where it
    // was. But it has about twice the columns and twice the rows, and none of them is level
    // with the next:
    //
    //  A bed is worn round. A hard one has a nose with a tread on it and a soffit under it,
    //  a soft one is scooped, and both meet in the groove between them. How far a bed stands
    //  out changes along the wall, and so does how round it is. Here and there a nose has
    //  lost a bite, or the wind has made a pocket in a soft bed.
    //  A split wanders on its way up, opens and closes, and the rock beside it leans after it.
    //  The crown is a slab with a round brow that has been gnawed at.
    //
    // The stone is unwrapped rather than thrown at the wall from one side. Each bed between
    // two cuts is a piece. Along it the stone is as long as the rock itself, row by row, and up
    // it as long as the profile, column by column, so a tread, a soffit and the side of an
    // alcove get as much of it as a plain face. Pieces agree where they meet on open rock.
    // Where they cannot, in the groove between two beds or at the edge of an alcove, there is
    // a corner in the rock anyway.
    void Chisel(const FBluff& B)
    {
        FBluff Fine=B;
        Fine.Pace=.52*B.Pace;
        Fine.Nose=2*B.Nose+1;
        const TArray<double> Marks=Stations(Fine);
        TArray<FStave> Ring=Fence(Fine,Marks);
        const int Cols=Ring.Num(),Count=Marks.Num(),Across=Fine.Nose,Wide=Cols+1;
        const double Phase=.37*double(B.Key%17u);
        auto Round=[](double X){return FMath::Sqrt(FMath::Max(0.,X*(2.-X)));};

        // Which columns a split pulls after it and how hard, and which are its lips. The
        // stone is counted from the first split, where nobody can tell that it begins again.
        TArray<double> Pull;
        TArray<int> Split,Lip;
        Pull.Init(0.,Cols);
        Split.Init(INDEX_NONE,Cols);
        Lip.Init(0,Cols);
        int Seam=0;
        for(int I=Cols-1;I>=0;--I)
        {
            if(Ring[I].Crack<=0.)continue;
            Seam=I;
            for(int Off=-3;Off<=3;++Off)
            {
                const int K=(I+Off+Cols)%Cols,Far=FMath::Abs(Off);
                const double Share=Far==0?1.:Far==1?.8:Far==2?.45:.15;
                if(Ring[K].Side!=Ring[I].Side || Share<=Pull[K])continue;
                Pull[K]=Share;
                Split[K]=I;
                Lip[K]=Far==1?Off:0;
            }
        }
        // The mouth of an alcove is a corner, and what is inside it is one room.
        auto Mouth=[&](const FStave& S)
        {
            for(const FAlcove& A:B.Alcoves)
                if(A.Side==S.Side && (FMath::Abs(S.U-A.From)<1.e-9 || FMath::Abs(S.U-A.To)<1.e-9))return true;
            return false;
        };
        auto Indoors=[&](const FStave& S)
        {
            for(const FAlcove& A:B.Alcoves)if(A.Side==S.Side && S.U>A.From && S.U<A.To)return true;
            return false;
        };

        // The beds, and the rows that each of them takes. A row is a share of the bevel at
        // the foot of its bed, of what lies between, or of the bevel at its head.
        struct FRung {int Seat,Kind;double X;};
        struct FSeat {const FBed* Bed;double Foot,Top,Under,Over;int First,Last;};
        TArray<FSeat> Seats;
        TArray<FRung> Rungs;
        double Highest=0.;
        for(const FStave& S:Ring)Highest=FMath::Max(Highest,S.Top);
        double Foot=B.Floor>0.?B.Floor:-24.;
        for(const FBed& Bed:Dunes)
        {
            if(Bed.Top<=Foot+1.)continue;
            if(Foot>=Highest-B.Mat+80.)break;
            const int Id=Seats.Num();
            const double Thick=Bed.Top-Foot;
            const bool Hard=Bed.Proud>0.,Slight=Thick<56.;
            FSeat Seat{&Bed,Foot,Bed.Top,0.,0.,Rungs.Num(),0};
            Seat.Under=Hard?FMath::Clamp(.2*Thick,5.,15.):FMath::Clamp(.16*Thick,6.,22.);
            Seat.Over=Hard?FMath::Clamp(.32*Thick,9.,36.):Seat.Under;
            Rungs.Add({Id,0,0.});
            if(Hard && !Slight)Rungs.Add({Id,0,.3});
            Rungs.Add({Id,0,1.});
            const double Pace=FMath::Lerp(62.,105.,Ease(500.,1500.,Foot));
            const int Between=FMath::Max(Hard?0:1,int((Thick-Seat.Under-Seat.Over)/Pace+.5)-1);
            for(int K=1;K<=Between;++K)Rungs.Add({Id,1,double(K)/(Between+1)});
            Rungs.Add({Id,2,1.});
            if(Hard)Rungs.Add({Id,2,.42});
            if(Hard && !Slight)Rungs.Add({Id,2,.12});
            Rungs.Add({Id,2,0.});
            Seat.Last=Rungs.Num()-1;
            Seats.Add(Seat);
            Foot=Bed.Top;
        }
        if(Seats.IsEmpty())return;
        // Where a bed ends on one column. The fold is the one that Carve has, so a stripe
        // still carries on from wall to wall, and each bed wavers a little by itself. The
        // crown cuts off whatever would go through it.
        auto Head=[&](const FStave& S,int K)
        {
            const double Crown=S.Top-B.Mat,Z=Seats[K].Top;
            if(K+1==Seats.Num())return Crown;
            const double Waver=6.*Drift(0x7e1u+uint32(K),.0041*S.At.X+.0027*S.At.Y);
            return FMath::Min(Crown,Z+(Fold(false,S.At)+Waver)*Ease(40.,420.,Z));
        };

        // Seven rows of crown that belong to the wall, and two that lie on top of it.
        constexpr double Brow[7][2]={{0.,0.},{.62,.04},{.93,.13},{1.,.34},{.96,.62},{.74,.86},{.36,.97}};
        const int Wall=Rungs.Num(),High=Wall+9;
        TArray<FChip> Chips;
        TArray<double> Proud,Dark,Swell;
        Chips.SetNumZeroed(High*Wide);
        Proud.SetNumZeroed(High*Wide);
        Dark.SetNumZeroed(High*Wide);
        Swell.SetNumZeroed(Seats.Num());
        for(int N=0;N<Cols;++N)
        {
            const int I=(Seam+N)%Cols;
            FStave& S=Ring[I];
            // Weather is asked about sound rock. The split is cut afterwards.
            FStave Sound=S;
            Sound.Crack=0.;
            const XY Run(-S.Out.Y,S.Out.X);
            const bool Polished=S.Side==B.Slot;
            const double Crown=S.Top-B.Mat;
            for(int K=0;K<Seats.Num();++K)
                Swell[K]=Seats[K].Bed->Proud*(Polished?.8:1.25)*(1.+.4*Drift(B.Key^(0x2e1u+17u*uint32(K)),.0031*S.Along));
            // The groove where two beds meet is as deep as the softer of them, and a little
            // deeper between two of a kind.
            auto Groove=[&](int Lower,int Upper)
            {
                return FMath::Min(Swell[Lower],Swell[Upper])-((Swell[Lower]>0.)==(Swell[Upper]>0.)?3.:0.);
            };
            double Low=Seats[0].Foot;
            for(int K=0;K<Seats.Num();++K)
            {
                const FSeat& Seat=Seats[K];
                const double Top=FMath::Max(Low,Head(S,K)),Thick=Top-Low;
                const bool Hard=Swell[K]>0.,Capped=K+1==Seats.Num() || Top>=Crown-.01;
                const double Below=K?Groove(K-1,K):Swell[K],Above=Capped?Swell[K]-4.:Groove(K,K+1);
                const int Lot=37*I+K;
                double Under=Seat.Under,Over=Seat.Over*(.8+.35*Drift(B.Key^(0x3a1u+13u*uint32(K)),.009*S.Along));
                const double Squeeze=FMath::Min(1.,Thick/(Under+Over));
                Under*=Squeeze;
                Over*=Squeeze;
                const double Bite=Hard && Chance(B.Key^0x4c1u,Lot)<(Polished?.06:.17)?.35+.5*Chance(B.Key^0x4c2u,Lot):0.;
                const double Pocket=!Hard && Chance(B.Key^0x4c3u,Lot)<(Polished?.05:.13)?5.+9.*Chance(B.Key^0x4c4u,Lot):0.;
                for(int J=Seat.First;J<=Seat.Last;++J)
                {
                    const FRung& Rung=Rungs[J];
                    const int Id=J*Wide+N;
                    if(Thick<=.01 && J>0)
                    {
                        // Under the crown already. These rows fold up and are never drawn.
                        Chips[Id].At=Chips[Id-Wide].At;
                        Proud[Id]=Proud[Id-Wide];
                        Dark[Id]=Dark[Id-Wide];
                        continue;
                    }
                    double H=0.,F=Swell[K];
                    if(Rung.Kind==0)
                    {
                        H=Rung.X*Under;
                        F+=(Below-Swell[K])*(1.-Round(Rung.X));
                    }
                    else if(Rung.Kind==2)
                    {
                        H=Thick-Rung.X*Over;
                        F+=(Above-Swell[K])*(1.-Round(Rung.X));
                        F-=Bite*(Swell[K]-Above)*(Rung.X<1.?.8*Round(Rung.X):.3);
                    }
                    else
                    {
                        const double Arc=sin(UE_DOUBLE_PI*Rung.X);
                        H=Under+Rung.X*(Thick-Under-Over);
                        F+=Hard?.12*Swell[K]*Arc:-(2.+.3*FMath::Abs(Swell[K])+Pocket)*Arc;
                    }
                    const double Z=Low+H,Free=Ease(190.,780.,Z);
                    // A grain that no two knots share. It runs two ways, so neither shows.
                    F+=.9*Drift(B.Key^0x55u,.021*S.Along+.017*Z)+.9*Drift(B.Key^0x56u,.019*S.Along-.023*Z);
                    double Nook=0.;
                    for(const FAlcove& A:B.Alcoves)if(A.Side==S.Side)Nook=FMath::Max(Nook,A.Hollow(S.U,Z));
                    // Flutes that only show overhead, and never in an alcove.
                    double Out=Weather(B,Sound,Z,F)+(1.-Nook)*Free*(5.*sin(.037*S.Along+.0061*Z+Phase)+4.*Drift(B.Key^0x61u,.0113*S.Along+.004*Z));
                    XY Shove=XY::ZeroVector;
                    if(Split[I]!=INDEX_NONE)
                    {
                        const uint32 Own=B.Key^(0x8c1u+29u*uint32(Split[I]));
                        const double Open=.2+.8*Ease(-.55,.6,Drift(Own,.0052*Z+1.7));
                        const double Stray=Ease(40.,260.,Z)*(30.*Drift(Own^0x11u,.0043*Z)+11.*Drift(Own^0x23u,.0131*Z));
                        const double Gape=Pull[I]>=1.?1.:Lip[I]?.2:0.;
                        Shove=Run*(Pull[I]*Stray+9.*Lip[I]*Open);
                        Out-=(Polished?10.+20.*Free:16.+40.*Free)*Open*Gape;
                        Dark[Id]=Open*Gape;
                    }
                    if(J==0)S.Base=Out;
                    S.Rim=Out;
                    Chips[Id].At=V(S.At+S.Out*Out+Shove,Z);
                    Proud[Id]=F;
                }
                Low=Top;
            }
            // The crown stands out over the wall by about what Carve gave it. Its brow is
            // round, wider in one place than the next, and a piece is missing here and there.
            const V Edge=Chips[(Wall-1)*Wide+N].At;
            const double Gnaw=Chance(B.Key^0x4c5u,I)<.15?.3+.45*Chance(B.Key^0x4c6u,I):0.;
            const double Eave=(4.+B.Eave*(.975+.275*Drift(B.Key^0x3fu,.013*S.Along)))*(1.-Gnaw);
            for(int J=0;J<9;++J)
            {
                const double Out=J<7?Brow[J][0]*Eave:J==7?-13.:-38.;
                const double Z=J<7?FMath::Lerp(Edge.Z,S.Top,Brow[J][1]):S.Top+(J==7?3.5:6.);
                Chips[(Wall+J)*Wide+N].At=V(XY(Edge)+S.Out*Out,Z);
            }
        }

        // Light. A bed is one curve from its foot to its head, and takes none from the bed
        // beyond the groove. So is the crown, with the ground that lies on it.
        auto At=[&](int J,int N)->const V& {return Chips[J*Wide+N].At;};
        const C Sand=Ore(Sandy).At(.6);
        for(int J=0;J<High;++J)
        {
            const int Lo=J<Wall?Seats[Rungs[J].Seat].First:Wall,Hi=J<Wall?Seats[Rungs[J].Seat].Last:High-1;
            const int South=FMath::Max(J-1,Lo),North=FMath::Min(J+1,Hi);
            for(int N=0;N<Cols;++N)
            {
                const FStave& S=Ring[(Seam+N)%Cols];
                FChip& Chip=Chips[J*Wide+N];
                const int West=(N+Cols-1)%Cols,East=(N+1)%Cols;
                const V Along=At(J,East)-At(J,West);
                Chip.Way=Along.GetSafeNormal(1.e-6,V(-S.Out.Y,S.Out.X,0.));
                Chip.Normal=(Along^(At(North,N)-At(South,N))).GetSafeNormal(1.e-6,V(S.Out,0.));
                Chip.Sunk=Solids.ContainsByPredicate([&](const FSolid& Solid)
                {
                    return Solid.Mass!=B.Mass && (Solid.Half-Solid.Turn.UnrotateVector(Chip.At-Solid.At).GetAbs()).GetMin()>Sunken;
                });
                const double Z=Chip.At.Z,Lean=Chip.Normal.Z;
                if(J>=Wall)
                {
                    const double Tone=.38+.34*FMath::Clamp((Z-S.Top+B.Mat)/B.Mat,0.,1.)+.08*Drift(B.Key^0x3fu,.01*S.Along)+(Lean>0.?.08:.2)*Lean;
                    Chip.Tint=Blend(Ore(Rust).At(Tone),Sand,J<Wall+6?0.:J==Wall+6?.25:J==Wall+7?.7:1.);
                    Chip.Rough=.9f;
                    continue;
                }
                const FBed& Bed=*Seats[Rungs[J].Seat].Bed;
                const int Id=J*Wide+N;
                // Rain leaves long dark streaks down whatever does not look at the sky.
                const double Streak=S.Side==B.Slot?0.:Ease(.2,.85,Drift(B.Key^0x9du,.0083*S.Along))*Ease(260.,760.,Z)*(1.-Ease(.15,.6,Lean));
                // Whatever stands out is bleached, and so is a tread. Hollows, soffits,
                // splits and the damp foot of a wall keep the dusk.
                const double Tone=.5+Bed.Tone+.08*Z/S.Top+FMath::Clamp(.0055*Proud[Id],-.14,.13)+(Lean>0.?.1:.2)*Lean
                    -.15*(1.-Ease(-10.,170.,Z))-.3*Dark[Id]+.05*Drift(B.Key^0x51u,.006*S.Along+.0013*Z)
                    +.03*Drift(B.Key^0x52u,.031*S.Along+.023*Z)-.2*Streak;
                // Sand lies on every ledge, and less of it the higher the ledge is.
                const double Dusted=.55*Ease(.62,.94,Lean)*(1.-.65*Ease(500.,1500.,Z));
                Chip.Tint=Blend(Ore(Bed.Ore).At(Tone),Ore(Sandy).At(.7),Dusted);
                Chip.Rough=float(FMath::Clamp(.9-.035*Streak+.02*Dark[Id],.83,.925));
            }
            // The stone begins again where it started, so that column is there twice.
            Chips[J*Wide+Cols]=Chips[J*Wide];
        }

        // How far along the foot of the wall each column is, which is what pieces agree on.
        // A piece starts at every split, at the mouth of an alcove, and otherwise before it
        // is five prints long, except indoors.
        TArray<double> Mile;
        TArray<int> Cuts;
        Mile.Add(613.*double(B.Key%23u));
        Cuts.Add(0);
        double Since=0.;
        for(int N=1;N<=Cols;++N)
        {
            const FStave& S=Ring[(Seam+N)%Cols];
            const double Step=(S.At-Ring[(Seam+N-1)%Cols].At).Size();
            Mile.Add(Mile.Last()+Step);
            Since+=Step;
            if(N<Cols && (S.Crack>0. || Mouth(S) || (Since>=330. && !Indoors(S))))
            {
                Cuts.Add(N);
                Since=0.;
            }
        }
        Cuts.Add(Cols);
        // What a column of each bed is longer by than it is tall, on plain rock. Pieces count
        // on that much, so that the stone above a bed starts where the stone below it ended.
        TArray<double> Spare,Slack;
        Slack.Add(0.);
        for(const FSeat& Seat:Seats)
        {
            double Sum=0.;
            int Plain=0;
            for(int N=0;N<Cols;++N)
            {
                double Long=0.;
                for(int J=Seat.First+1;J<=Seat.Last;++J)Long+=V::Dist(At(J,N),At(J-1,N));
                const double Extra=Long-(At(Seat.Last,N).Z-At(Seat.First,N).Z);
                if(Long<=1. || Extra>=120.)continue;
                Sum+=Extra;
                ++Plain;
            }
            Spare.Add(Plain?Sum/Plain:0.);
            Slack.Add(Slack.Last()+Spare.Last());
        }

        TArray<FChip> Piece;
        TArray<int> Faces;
        auto Corner=[&](int N)
        {
            const FStave& S=Ring[(Seam+N)%Cols];
            return S.Crack>0. || Mouth(S);
        };
        // Rows Lo to Hi between two cuts. From and To are what the stone has gained on the
        // height at the foot of the piece and at its head.
        auto Patch=[&](int Lo,int Hi,int West,int East,double From,double To,double Usual)
        {
            const int Span=East-West+1;
            Piece.Reset();
            for(int J=Lo;J<=Hi;++J)for(int N=West;N<=East;++N)Piece.Add(Chips[J*Wide+N]);
            auto Own=[&](int J,int N)->FChip& {return Piece[(J-Lo)*Span+N-West];};
            // Along. A row that is nearly as long as the foot of the wall is fitted to it,
            // and meets its neighbours. One that is much longer, in an alcove, keeps its own
            // length. It overruns where the piece ends in a corner, a split or the mouth of
            // an alcove, and by the same at both ends if both are corners or neither is.
            const double Fair=Mile[East]-Mile[West];
            const bool Start=Corner(West),End=Corner(East);
            for(int J=Lo;J<=Hi;++J)
            {
                double Sum=0.;
                for(int N=West+1;N<=East;++N)Sum+=V::Dist(Own(J,N).At,Own(J,N-1).At);
                const bool Fits=Sum>.85*Fair && Sum<1.22*Fair;
                const double Rate=Fits?Fair/Sum:1.;
                double Along=Mile[West]+(Fits?0.:Start==End?.5*(Fair-Sum):Start?Fair-Sum:0.);
                for(int N=West;N<=East;++N)
                {
                    if(N>West)Along+=Rate*V::Dist(Own(J,N).At,Own(J,N-1).At);
                    Own(J,N).Lie.X=Along;
                }
            }
            // Up. A column is counted from its foot. One that has the roof of an alcove in
            // it is counted down from its head, so that the wall over the alcove agrees
            // with the wall beside it.
            for(int N=West;N<=East;++N)
            {
                double Sum=0.;
                for(int J=Lo+1;J<=Hi;++J)Sum+=V::Dist(Own(J,N).At,Own(J-1,N).At);
                if(Sum-(Own(Hi,N).At.Z-Own(Lo,N).At.Z)>Usual+60.)
                {
                    double Up=Own(Hi,N).At.Z+To;
                    for(int J=Hi;J>=Lo;--J)
                    {
                        if(J<Hi)Up-=V::Dist(Own(J,N).At,Own(J+1,N).At);
                        Own(J,N).Lie.Y=Up;
                    }
                    continue;
                }
                double Up=Own(Lo,N).At.Z+From;
                for(int J=Lo;J<=Hi;++J)
                {
                    if(J>Lo)Up+=V::Dist(Own(J,N).At,Own(J-1,N).At);
                    Own(J,N).Lie.Y=Up;
                }
            }
            Faces.Reset();
            for(int J=0;J<Hi-Lo;++J)for(int N=0;N+1<Span;++N)
                Square(Piece,Faces,J*Span+N,J*Span+N+1,(J+1)*Span+N+1,(J+1)*Span+N);
            Mount(Piece,Faces);
        };
        for(int K=0;K+1<Cuts.Num();++K)
        {
            for(int Id=0;Id<Seats.Num();++Id)
                Patch(Seats[Id].First,Seats[Id].Last,Cuts[K],Cuts[K+1],Slack[Id],Slack[Id+1],Spare[Id]);
            Patch(Wall,Wall+6,Cuts[K],Cuts[K+1],Slack.Last(),Slack.Last(),0.);
        }

        // The top, from edge to edge. It is seen from above and so is its stone, which
        // begins on the brow, where the rock is one colour.
        TArray<FChip> Top;
        for(int J=Wall+6;J<High;++J)for(int N=0;N<Wide;++N)Top.Add(Chips[J*Wide+N]);
        auto Brim=[&](int I){return 2*Wide+(I-Seam+Cols)%Cols;};
        auto Left=[&](int I){return Brim(I);};
        auto Right=[&](int I){return Brim(2*Count+Across-1-I);};
        const int Crest=Top.Num();
        auto Mid=[&](int I,int K){return Crest+I*Across+K;};
        for(int I=0;I<Count;++I)for(int K=0;K<Across;++K)
        {
            const double Share=double(K+1)/(Across+1),Heave=Drift(B.Key^0x6bu,.47*I+1.9*K);
            const V P=FMath::Lerp(Top[Left(I)].At,Top[Right(I)].At,Share)+Lift(28.*Share*(1.-Share)+6.*Heave);
            const double Tone=.56+.12*Heave+.05*Drift(B.Key^0x6cu,.011*P.X+.017*P.Y);
            Top.Add({P,V::UpVector,V::ForwardVector,XY::ZeroVector,Ore(Sandy).At(Tone),.9f,false});
        }
        for(int I=0;I<Count;++I)for(int K=0;K<Across;++K)
        {
            const V& West=Top[K?Mid(I,K-1):Left(I)].At;
            const V& East=Top[K+1<Across?Mid(I,K+1):Right(I)].At;
            const V Lie=(Top[Mid(FMath::Min(I+1,Count-1),K)].At-Top[Mid(FMath::Max(I-1,0),K)].At)^(East-West);
            Top[Mid(I,K)].Normal=(Lie.Z<0.?-Lie:Lie).GetSafeNormal(1.e-6,V::UpVector);
        }
        for(FChip& Chip:Top)
        {
            Chip.Lie=XY(Chip.At);
            Chip.Way=V::ForwardVector;
            Chip.Sunk=Chip.Sunk || Solids.ContainsByPredicate([&](const FSolid& Solid)
            {
                return Solid.Mass!=B.Mass && (Solid.Half-Solid.Turn.UnrotateVector(Chip.At-Solid.At).GetAbs()).GetMin()>Sunken;
            });
        }
        for(int K=0;K+1<Cuts.Num();++K)
        {
            Faces.Reset();
            for(int J=0;J<2;++J)for(int N=Cuts[K];N<Cuts[K+1];++N)
                Square(Top,Faces,J*Wide+N,J*Wide+N+1,(J+1)*Wide+N+1,(J+1)*Wide+N);
            Mount(Top,Faces);
        }
        // In strips of five columns, and each of those in two halves.
        const int Half=(Across+1)/2;
        for(int I=0;I+1<Count;I+=5)for(const int Side:{0,1})
        {
            Faces.Reset();
            for(int M=I;M<FMath::Min(I+5,Count-1);++M)for(int K=Side?Half:0;K<(Side?Across+1:Half);++K)
                Square(Top,Faces,K?Mid(M,K-1):Left(M),K?Mid(M+1,K-1):Left(M+1),K<Across?Mid(M+1,K):Right(M+1),K<Across?Mid(M,K):Right(M));
            Mount(Top,Faces);
        }
        // Both ends, round the nose.
        const int Far=Count,Near=2*Count+Across;
        Faces.Reset();
        for(const int Id:{Left(Count-1),Brim(Far),Mid(Count-1,0),Brim(Far+Across-1),Right(Count-1),Mid(Count-1,Across-1)})Faces.Add(Id);
        for(int K=0;K+1<Across;++K)Square(Top,Faces,Brim(Far+K),Brim(Far+K+1),Mid(Count-1,K+1),Mid(Count-1,K));
        Mount(Top,Faces);
        Faces.Reset();
        for(const int Id:{Right(0),Brim(Near),Mid(0,Across-1),Brim(Near+Across-1),Left(0),Mid(0,0)})Faces.Add(Id);
        for(int K=0;K+1<Across;++K)Square(Top,Faces,Brim(Near+K),Brim(Near+K+1),Mid(0,Across-2-K),Mid(0,Across-1-K));
        Mount(Top,Faces);

        if(B.Floor<=0.)Settle(B,Ring);
    }

    // A small broken stone, a little sunk. Five faces for each side.
    static void Cobble(FSkin& Skin,V Foot,V Half,double Yaw,uint32 Key,C Low,C High,int Sides=6)
    {
        constexpr double Rows[3][2]={{-.25,.86},{.42,1.},{.92,.62}};
        const FQuat Turn(V::UpVector,Yaw);
        const int First=Skin.Knots.Num();
        for(int J=0;J<3;++J)for(int I=0;I<Sides;++I)
        {
            const double A=Tau*(I+.6*(Chance(Key,I)-.5))/Sides;
            const double Reach=Rows[J][1]*(.84+.3*Chance(Key^0x5bu,I+Sides*J)),Tip=J?.14*cos(A-Tau*Chance(Key,41)):0.;
            Skin.Knot(Foot+Turn.RotateVector(V(Half.X*Reach*cos(A),Half.Y*Reach*sin(A),2.*Half.Z*(Rows[J][0]+Tip))),
                Blend(Low,High,.5*J+.2*Chance(Key,90+I)-.1));
        }
        Skin.Sew(First,3,Sides,true);
        Skin.Lid(First+2*Sides,Sides,Foot+Lift(1.96*Half.Z),High);
    }
    // A fallen block. Every side is a plane of its own, and one bed runs through it.
    void Boulder(FSkin& Skin,V Foot,V Half,double Yaw,uint32 Key,int Main,int Vein,double Tone=.5,int Sides=9,bool Belly=false) const
    {
        constexpr double Rows[6][2]={{-.16,.94},{.31,1.},{.36,.9},{.69,.95},{.75,.85},{1.,.66}};
        const FQuat Turn(V::UpVector,Yaw);
        const int First=Skin.Knots.Num();
        for(int J=0;J<6;++J)for(int I=0;I<Sides;++I)
        {
            const double A=Tau*(I+.55*(Chance(Key,I)-.5))/Sides;
            const double Square=pow(pow(FMath::Abs(cos(A)),3.2)+pow(FMath::Abs(sin(A)),3.2),-1./3.2);
            const double Reach=Rows[J][1]*Square*(.86+.2*Chance(Key^0x91u,I))*(.97+.06*Chance(Key^0x33u,I+31*J));
            const double Tip=J>3?.1*cos(A-Tau*Chance(Key,77)):0.;
            Skin.Knot(Foot+Turn.RotateVector(V(Half.X*Reach*cos(A),Half.Y*Reach*sin(A),2.*Half.Z*(Rows[J][0]+Tip))),
                Ore(J==2 || J==3?Vein:Main).At(Tone-.12+.3*Rows[J][0]+.12*(Chance(Key^7u,I)-.5)));
        }
        Skin.Sew(First,6,Sides,true);
        Skin.Lid(First+5*Sides,Sides,Foot+Lift(2.04*Half.Z),Ore(Main).At(Tone+.2));
        if(Belly)Skin.Lid(First,Sides,Foot-Lift(.3*Half.Z),Ore(Main).At(Tone-.22),.9,true);
    }
    struct FBlockfall {V Foot,Half;double Yaw;uint32 Key;int Main,Vein;};
    TArray<FBlockfall> Falls;
    // One that is big enough to hide behind.
    void Drop(V Foot,V Half,double Yaw,uint32 Key,int Main,int Vein)
    {
        Block(Foot+Lift(.96*Half.Z),V(.83*Half.X,.83*Half.Y,.96*Half.Z),FQuat(V::UpVector,Yaw),++Masses);
        Falls.Add({Foot,Half,Yaw,Key,Main,Vein});
    }

    // A stem of soft beds under a hard cap.
    struct FPillar {XY Foot;double Top,Base,Waist,Head;XY Lean;uint32 Key;int Mass;};
    TArray<FPillar> Pillars;
    static constexpr double Neck=.82;
    static double Girth(const FPillar& P,double Z)
    {
        const double T=Z/P.Top;
        if(T>=Neck)return P.Head;
        return FMath::Lerp(P.Base,P.Waist,Ease(0.,.55,T))-.14*P.Waist*Bell(T,.74,.1);
    }
    static XY Core(const FPillar& P,double Z)
    {
        const double T=FMath::Clamp(Z/P.Top,0.,1.);
        return P.Foot+P.Lean*(T*T);
    }
    void Stand(FPillar P)
    {
        P.Mass=++Masses;
        const FQuat Turn(V::UpVector,.7*double(P.Key%5u));
        for(const XY Part:{XY(-.03,.4),XY(.4,Neck),XY(Neck,.985)})
        {
            const double Lo=Part.X*P.Top,Hi=Part.Y*P.Top,Mid=.5*(Lo+Hi),R=.8*Girth(P,Mid);
            Block(V(Core(P,Mid),Mid),V(R,R,.5*(Hi-Lo)),Turn,P.Mass);
        }
        Pillars.Add(P);
    }
    void Spin(const FPillar& P)
    {
        constexpr int Cols=15;
        const bool Pale=Chalky;
        const TArray<FLayer> Layers=Strata(Pale,-24.,Neck*P.Top);
        FSkin Skin;
        auto Ring=[&](double Z,double R,double Proud,const FOre& Dye,double Tone)
        {
            const XY Mid=Core(P,Z);
            for(int I=0;I<Cols;++I)
            {
                const double A=Tau*I/Cols;
                const double Worn=.07*sin(2.*A+.0031*Z+P.Key%7u)+.05*sin(5.*A-.0052*Z)+.05*(Chance(P.Key,I)-.5);
                Skin.Knot(V(Mid+XY(cos(A),sin(A))*(R*(1.+Worn)+Proud),Z),Dye.At(Tone+1.1*Worn-.15*(1.-Ease(-10.,170.,Z))));
            }
        };
        int Rows=0;
        for(const FLayer& L:Layers)
        {
            const double Z=FMath::Min(L.Z,Neck*P.Top);
            Ring(Z,Girth(P,FMath::Min(Z,.999*Neck*P.Top)),.9*L.Bed->Proud,Ore(L.Bed->Ore),.5+L.Bed->Tone+.006*L.Bed->Proud);
            ++Rows;
            if(L.Z>=Neck*P.Top)break;
        }
        // The cap, with its underside in shadow.
        const FOre& Hard=Ore(Pale?Chalk:Rust);
        for(const V Lip:{V(Neck+.004,.93,.18),V(Neck+.03,1.,.42),V(.94,1.03,.66),V(.96,.96,.8),V(.995,.72,.86)})
        {
            Ring(Lip.X*P.Top,Lip.Y*P.Head,0.,Hard,Lip.Z);
            ++Rows;
        }
        Skin.Sew(0,Rows,Cols,true);
        Skin.Lid((Rows-1)*Cols,Cols,V(Core(P,P.Top),P.Top),Hard.At(.8));
        Bury(Skin,P.Mass);
        // The stem is one round surface. Only the ledges between its beds stay sharp.
        Lay(Skin,.6,true);
    }

    TArray<FStrand> Strands;
    // The beds go round with the twist, and each hard one makes a rib.
    void Wring(const FStrand& S)
    {
        struct FRib {double Angle,Proud,Tone;int Ore,Id;};
        TArray<FRib> Ribs;
        double Sum=0.;
        int Id=0;
        for(const FBand& Band:S.Bands)
        {
            constexpr double Lip=.0045;
            const int Parts=Band.Wide>.13?2:1;
            for(int K=0;K<=Parts;++K,++Id)
            {
                // Either edge of a bed is there twice, once for the bed and once for the shaded step
                // to its neighbour. So a bed is round however tight the rope turns, and its edge
                // is sharp all the way.
                const FRib Rib{Tau*FMath::Lerp(Sum+Lip,Sum+Band.Wide-Lip,double(K)/Parts),Band.Proud*(Parts==2 && K==1?1.3:1.),Band.Tone,Band.Ore,Id};
                FRib Step=Rib;
                Step.Tone-=.07;
                if(K==0)Ribs.Add(Step);
                Ribs.Add(Rib);
                if(K==Parts)Ribs.Add(Step);
            }
            Sum+=Band.Wide;
        }
        const int Cols=Ribs.Num();
        const double Phase=double(S.Key%11u);
        FSkin Skin;
        for(int J=0;J<S.Rows;++J)
        {
            const double T=double(J)/(S.Rows-1),R=S.Girth(T);
            V Thin,Broad,Way;
            S.Frame(T,Thin,Broad,Way);
            const V Heart=S.Path.Share(T);
            for(int I=0;I<Cols;++I)
            {
                const FRib& Rib=Ribs[I];
                const double X=cos(Rib.Angle),Y=sin(Rib.Angle);
                const double Oval=1./FMath::Sqrt(FMath::Square(X/S.Short)+FMath::Square(Y/S.Long));
                const double Worn=.05*sin(21.*T+2.*Rib.Angle+Phase)+.04*Drift(S.Key,27.*T+.6*Rib.Id);
                const V Out=Thin*X+Broad*Y,P=Heart+Out*(R*Oval*(1.+Rib.Proud+Worn));
                Skin.Knot(P,Ore(Rib.Ore).At(.52+Rib.Tone+1.1*Rib.Proud+.9*Worn+.13*Out.Z-.14*(1.-Ease(0.,200.,P.Z))));
            }
        }
        Skin.Sew(0,S.Rows,Cols,true);
        for(const int End:{0,1})
        {
            const int Row=End*(S.Rows-1)*Cols;
            Skin.Lid(Row,Cols,S.Path.Share(End),Ore(Ribs[0].Ore).At(.3),.9,!End);
        }
        Bury(Skin,S.Mass);
        Lay(Skin,.1,true);
    }

    // Draws every rock that has been raised.
    void Paint()
    {
        for(const FBluff& B:Bluffs)Carve(B);
        for(const FPillar& P:Pillars)Spin(P);
        for(const FStrand& S:Strands)Wring(S);
        FSkin Rubble;
        for(const FBlockfall& F:Falls)Boulder(Rubble,F.Foot,F.Half,F.Yaw,F.Key,F.Main,F.Vein);
        Lay(Rubble,.86);
        for(const FPillar& P:Pillars)Nestle(P.Foot,XY(P.Base,P.Base),0.,P.Key,130.,30.);
        for(const FBlockfall& F:Falls)Nestle(XY(F.Foot),XY(F.Half)*.93,F.Yaw,F.Key,34.+.5*F.Half.X,.28*F.Half.Z);
    }

    // Soil that has gathered round a foot and runs out just under the ground. It is open in the
    // middle, where the foot stands, unless it is Filled.
    void Nestle(XY Mid,XY Half,double Yaw,uint32 Key,double Wide,double High,bool Filled=false)
    {
        const int Cols=Half.X+Wide>160.?20:14;
        const FQuat Turn(V::UpVector,Yaw);
        FSkin Skin;
        for(int J=0;J<3;++J)for(int I=0;I<Cols;++I)
        {
            const double A=Tau*I/Cols,Swell=.8+.2*sin(2.*A+Key%7u)+.12*sin(3.*A-Key%5u);
            const double Out=J==0?Wide*Swell:J==1?.36*Wide*Swell:0.,Share=J==2?.84:1.;
            const XY P=Mid+XY(Turn.RotateVector(V(cos(A)*(Half.X*Share+Out),sin(A)*(Half.Y*Share+Out),0.)));
            Skin.Knot(V(P,J==0?-2.5:J==1?.36*High*Swell:High*Swell),Blend(Soil(P),Ore(Chalky?Marl:Sandy).At(.62),.24*J),.93);
        }
        Skin.Sew(0,3,Cols,true);
        if(Filled)Skin.Lid(2*Cols,Cols,V(Mid,.8*High),Skin.Knots[2*Cols].Tint,.93);
        Bury(Skin,0);
        Lay(Skin,.2);
    }
    // Five sided crystals that lean out from one root. They light whatever is near.
    void Geode(V Foot,V Way,double Size,uint32 Key,const FOre& Dye,uint32 Hue)
    {
        constexpr int Spars=7,Cols=5;
        const V Side=(V::UpVector^Way).GetSafeNormal(1.e-6,V::RightVector);
        FSkin Skin;
        for(int K=0;K<Spars;++K)
        {
            const double Fan=(K-3)*.36,Long=Size*(1.-.13*FMath::Abs(K-3.))*(.8+.34*Chance(Key,K)),R=.17*Long+1.5;
            const V Axis=(Way*(.35+.5*Chance(Key,K+20))+Side*sin(Fan)*1.3+Lift(cos(Fan))).GetSafeNormal();
            const V X=(Axis^Side).GetSafeNormal(1.e-6,V::ForwardVector),Y=Axis^X,Root=Foot+Side*(Fan*.3*Size);
            const int First=Skin.Knots.Num();
            for(int J=0;J<3;++J)for(int I=0;I<Cols;++I)
            {
                const double A=Tau*(I+.3*Chance(Key,K+40))/Cols,Far=J==0?-.12:J==1?.4:.8,Wide=J==0?.8:J==1?1.:.86;
                Skin.Knot(Root+Axis*(Far*Long)+(X*cos(A)+Y*sin(A))*(R*Wide),Dye.At(.12+.34*J+.1*Chance(Key,I+K)),.24);
            }
            Skin.Sew(First,3,Cols,true);
            Skin.Lid(First+2*Cols,Cols,Root+Axis*Long,Dye.At(.98),.2);
        }
        Lay(Skin,.93);
        Kit.Kindle(Rock,Kit.At(Foot+Way*(.5*Size)+Lift(.8*Size)),28.,Hue);
    }
    // The same at the back of an alcove, beside its chest. Step is what Hide gave.
    void Shine(int Nest,V Step,double Back,double Along,double Size,const FOre& Dye,uint32 Hue)
    {
        const V Foot=Nests[Nest],Face=(Step-Foot)/142.;
        Geode(Foot-Face*Back+(V::UpVector^Face)*Along,Face,Size,uint32(31+Nest),Dye,Hue);
    }

    // ---- What grows. All of it is on the one layer of the paving that moves, where a
    // corner takes as much of every gust as its last number says: nothing at a root,
    // and about a third of it at a tip.
    V Downwind() const {return Kit.Heading.UnrotateVector(V(.912,.41,0.));}
    int Bud(V At,V Normal,C Tint,double Sway)
    {
        Reef::FReefMesh& Cloth=Kit.Ribbon(Rock);
        Cloth.Vertex(Kit.At(At),Kit.Heading.RotateVector(Normal),Reef::FPaint(Tint,float(Sway)));
        return Cloth.P.Num()-1;
    }
    void Web(int A,int B,int D){Kit.Ribbon(Rock).Tri(A,D,B);}
    // The share of a gust that reaches a stem at one height, if Blade has drawn it.
    static double Give(double T,double Sway){return Sway*(T<.5?.8*T:1.2*T-.2);}
    // Lights one edge of a sheet as if it curled away to that side, or it would look like card.
    // It never leans up or down, because the normal turns about for whoever sees the back.
    static V Furl(V Normal,V Flank){return (Normal+Flank*.6).GetSafeNormal();}
    // A leaf or a stem. Bow is how far the middle stands off a straight line.
    void Blade(V Root,V Tip,V Bow,double Wide,C Low,C High,double Sway=.3)
    {
        const V Run=Tip-Root,Mid=Root+Run*.5+Bow;
        const V Flank=V(-Run.Y,Run.X,0.).GetSafeNormal(1.e-6,V::RightVector),Half=Flank*(.5*Wide);
        const V Rise=((Mid-Root)^Half).GetSafeNormal(),Fall=((Tip-Mid)^Half).GetSafeNormal(),Soft=(Rise+Fall).GetSafeNormal();
        const C Tint=Blend(Low,High,.5);
        const int K=Bud(Root+Half*.6,Furl(Rise,Flank),Low,0.);
        Bud(Root-Half*.6,Furl(Rise,-Flank),Low,0.);
        Bud(Mid+Half,Furl(Soft,Flank),Tint,.4*Sway);
        Bud(Mid-Half,Furl(Soft,-Flank),Tint,.4*Sway);
        Bud(Tip,Fall,High,Sway);
        Web(K,K+1,K+3);
        Web(K,K+3,K+2);
        Web(K+2,K+3,K+4);
    }
    // Petals round a heart, cupped towards Face.
    void Bloom(V Heart,V Face,double Reach,int Petals,double Cup,C Eye,C Low,C High,double Sway,double Phase)
    {
        const V X=(Face^V(.31,.95,.04)).GetSafeNormal(1.e-6,V::ForwardVector),Y=Face^X;
        const double Half=.56*Tau/Petals;
        // All of the petals are lit as one bowl.
        auto Bowl=[&](double Bearing){return (Face-(X*cos(Bearing)+Y*sin(Bearing))*(.8*Cup)).GetSafeNormal();};
        for(int K=0;K<Petals;++K)
        {
            const double A=Phase+Tau*K/Petals;
            auto Rim=[&](double Off,double Far,double Up)
            {
                return Heart+(X*cos(A+Off)+Y*sin(A+Off))*(Far*Reach)+Face*((Up*Cup+.06*(K%2))*Reach);
            };
            const int First=Bud(Heart,Face,Eye,Sway);
            Bud(Rim(-Half,.74,.6),Bowl(A-Half),Low,Sway);
            Bud(Rim(0.,1.-.2*Cup,1.),Bowl(A),High,Sway);
            Bud(Rim(Half,.74,.6),Bowl(A+Half),Low,Sway);
            Web(First,First+1,First+2);
            Web(First,First+2,First+3);
        }
    }
    // A cup of silk on a hairy stem.
    void Poppy(V Foot,double High,uint32 Key,const FOre& Leaf,const FOre& Petal)
    {
        const double Yaw=Tau*Chance(Key,1);
        const V Root=Foot-Lift(2.),Lean=Downwind()*(.14+.12*Chance(Key,2))+Ray(Yaw)*(.15*Chance(Key,3));
        const V Heart=Root+(Lift(1.)+Lean)*High,Face=(Lift(1.)+Lean*1.4+Ray(Yaw)*.4).GetSafeNormal();
        Blade(Root,Heart,Lean*(-.16*High),1.8,Leaf.At(.25),Leaf.At(.7));
        for(int K=0;K<3;++K)
        {
            const V Out=Ray(Yaw+.9+2.2*K)*(High*(.3+.14*Chance(Key,10+K)));
            Blade(Root,Root+Out+Lift(High*(.16+.12*Chance(Key,20+K))),Lift(.13*High),.08*High+1.,Leaf.At(.2),Leaf.At(.78),.16);
        }
        Bloom(Heart,Face,High*(.18+.07*Chance(Key,4)),5,.55,Petal.At(.02),Petal.At(.42),Petal.At(.86),.3,Yaw);
    }
    // Florets that climb a straight stem in a spiral.
    void Spire(V Foot,double High,uint32 Key,const FOre& Leaf,const FOre& Petal)
    {
        const double Yaw=Tau*Chance(Key,1);
        const V Root=Foot-Lift(2.),Tip=Root+(Lift(1.)+Downwind()*(.1+.1*Chance(Key,2)))*High;
        Blade(Root,Tip,V::ZeroVector,2.2,Leaf.At(.2),Petal.At(.45));
        for(int K=0;K<4;++K)
        {
            const V Out=Ray(Yaw+1.7*K)*(High*(.2+.08*Chance(Key,10+K)));
            Blade(Root,Root+Out+Lift(.17*High),Lift(.09*High),.07*High+1.,Leaf.At(.18),Leaf.At(.8),.12);
        }
        constexpr int Florets=21;
        for(int K=0;K<Florets;++K)
        {
            const double T=.36+.62*K/(Florets-1.),R=High*(.135-.1*T),Sway=Give(T,.3);
            const V From=FMath::Lerp(Root,Tip,T),Out=Ray(Yaw+2.39996*K),Flank(-Out.Y,Out.X,0.),Side=Flank*(.6*R);
            const V Normal=Out*.8+Lift(.6);
            const int First=Bud(From-Lift(.3*R),Normal,Petal.At(.12+.3*T),Sway);
            Bud(From+Out*R-Side+Lift(.4*R),Furl(Normal,-Flank),Petal.At(.5+.38*T),Sway);
            Bud(From+Out*R+Side+Lift(.4*R),Furl(Normal,Flank),Petal.At(.44+.38*T),Sway);
            Web(First,First+1,First+2);
        }
    }
    // Thick blue leaves in a rosette, each with a warm point.
    void Agave(V Foot,double Size,uint32 Key,const FOre& Leaf,C Point)
    {
        for(int K=0;K<13;++K)
        {
            const double T=K/12.;
            const V Out=Ray(Tau*Chance(Key,0)+2.39996*K),Root=Foot+Out*(.07*Size)-Lift(3.);
            Blade(Root,Root+Out*(Size*(1.-.66*T))+Lift(Size*(.2+.78*T)),Lift(-.02*Size)+Out*(.13*Size),
                Size*(.25-.09*T),Leaf.At(.1+.25*T),Blend(Leaf.At(.7+.2*T),Point,.5),.04);
        }
    }
    // Leaves on a cord that hangs from a roof.
    void Trail(V From,double Long,uint32 Key,const FOre& Leaf)
    {
        const int Count=FMath::Max(5,int(Long/8.));
        for(int K=0;K<Count;++K)
        {
            const double T=(K+.2)/Count,Size=(11.+6.*Chance(Key,K))*(1.-.45*T),Sway=.55*T*T;
            const V P=From+Downwind()*(.09*Long*T*T)-Lift(Long*T),Out=Ray(Tau*Chance(Key,91)+2.2*K);
            const V Flank(-Out.Y,Out.X,0.),Side=Flank*(.34*Size),Normal=Out*.8+Lift(.6);
            const int First=Bud(P+Side,Furl(Normal,Flank),Leaf.At(.2+.3*T),Sway);
            Bud(P-Side,Furl(Normal,-Flank),Leaf.At(.26+.3*T),Sway);
            Bud(P+Out*(.8*Size)-Lift(Size),Normal,Leaf.At(.62+.3*Chance(Key,K+50)),Sway);
            Web(First,First+1,First+2);
        }
    }
    // Wheat along a line, Wide to either side in the middle and closing at both ends.
    // The stems are broad at the root and bowed by the wind under a heavy ear.
    void Sow(const TArray<XY>& Line,double Wide,double Tall,uint32 Key)
    {
        FCurve Row;
        for(const XY& P:Line)Row.Nodes.Add(V(P,0.));
        const double Last=Row.Nodes.Num()-1.;
        double Long=0.;
        for(int K=0;K<24;++K)Long+=(Row.Share((K+1)/24.)-Row.Share(K/24.)).Size();
        auto Spot=[&](double T,double Across)
        {
            const XY Run=(Row.Flat(T*Last+.02)-Row.Flat(T*Last-.02)).GetSafeNormal();
            return Row.Flat(T*Last)+XY(Run.Y,-Run.X)*Across;
        };
        const C Earth=Soil(Spot(.5,0.));
        const FOre& Straw=Ore(Turf);
        // Trodden straw underneath, so that no bare ground shows through.
        const int Rows=3+int(Long/170.);
        FSkin Thatch;
        for(int J=0;J<Rows;++J)for(int I=0;I<5;++I)
        {
            const double T=double(J)/(Rows-1),Off=.5*(I-2);
            const bool Hem=I%4==0 || J==0 || J==Rows-1;
            const double Reach=Wide*FMath::Sqrt(FMath::Max(0.,sin(UE_DOUBLE_PI*T)))+(I%4?12.:46.);
            const double Up=Hem?-2.5:3.+2.*Chance(Key,900+5*J+I);
            Thatch.Knot(V(Spot(T,Off*Reach),Up),Blend(Earth,Straw.At(.3+.2*Chance(Key,800+5*J+I)),Hem?0.:.72),.93);
        }
        Thatch.Sew(0,Rows,5,false);
        Bury(Thatch,0);
        Lay(Thatch,.2);

        const V Flow=Downwind();
        const int Count=int(Long*Wide*.0028);
        for(int K=0;K<Count;++K)
        {
            const double T=(K+.5)/Count,Turn=K*.6180339887,Across=2.*(Turn-floor(Turn))-1.;
            const double Reach=FMath::Sqrt(sin(UE_DOUBLE_PI*T));
            if(Chance(Key,4*K)>Reach)continue;
            const XY P=Spot(T,Across*Wide*Reach)+XY(Ray(Tau*Chance(Key,4*K+1)))*7.;
            if(!Aside(P,100.) || !Clear(P,7.))continue;
            const double High=Tall*(.82+.3*Chance(Key,4*K+2))*(1.-.2*Across*Across),Shade=.14*(Chance(Key,4*K+3)-.5);
            const V Side=Ray(Tau*Chance(Key^0x5f1u,K)),Root(P,-3.);
            const V Stem=Root+Lift(High)+Flow*(High*(.1+.12*Chance(Key^0x5f2u,K)))+Side*(.05*High);
            const V Tip=Stem+Flow*(.1*High)+Lift(.085*High),Belly=FMath::Lerp(Stem,Tip,.42);
            const V Normal=(Side^(Stem-Root)).GetSafeNormal();
            const int Foot=Bud(Root-Side*2.7,Furl(Normal,-Side),Blend(Earth,Straw.At(.12),.6),0.);
            Bud(Root+Side*2.7,Furl(Normal,Side),Blend(Earth,Straw.At(.12),.6),0.);
            Bud(Stem,Normal,Straw.At(.56+Shade),.34);
            Web(Foot,Foot+1,Foot+2);
            // One ear in three is seen from every side.
            for(int J=0;J<(K%3?1:2);++J)
            {
                const V Flank=J?V(-Side.Y,Side.X,0.):Side,Flat=Flank*(.026*High),Lit=(Flat^(Tip-Stem)).GetSafeNormal();
                const int Ear=Bud(Stem,Lit,Straw.At(.52+Shade),.34);
                Bud(Belly+Flat,Furl(Lit,Flank),Straw.At(.74+Shade),.36);
                Bud(Tip,Lit,Straw.At(.96),.4);
                Bud(Belly-Flat,Furl(Lit,-Flank),Straw.At(.7+Shade),.36);
                Web(Ear,Ear+1,Ear+2);
                Web(Ear,Ear+2,Ear+3);
            }
        }
    }
    // Sets plants along a line that was drawn by hand, and leaves out whichever would
    // stand in a path or in a stone.
    template<class FPlant>
    void Border(const TArray<XY>& Line,int Count,double Wide,uint32 Key,const FPlant& Plant)
    {
        FCurve Row;
        for(const XY& P:Line)Row.Nodes.Add(V(P,0.));
        for(int K=0;K<Count;++K)
        {
            const XY P=XY(Row.Share((K+.5)/Count))+XY(Ray(2.39996*K))*(Wide*(.35+.65*Chance(Key,K)));
            if(Aside(P,96.) && Clear(P,5.))Plant(V(P,0.),Key+uint32(17*K),K);
        }
    }
};

static FCurve Through(std::initializer_list<V> Nodes)
{
    FCurve Line;
    Line.Nodes=Nodes;
    return Line;
}
// For a height or a radius that changes along a curve. It is read from X.
static FCurve Values(std::initializer_list<double> Row)
{
    FCurve Line;
    for(const double X:Row)Line.Nodes.Add(V(X,0.,0.));
    return Line;
}
// A stack of rock with soft corners. Floor is over zero if it stands on a bluff.
static FBluff Butte(XY At,double Yaw,double Long,double Wide,double Floor,double Top,uint32 Key,EStone Stone=EStone::Sand)
{
    FBluff B;
    const XY X(cos(Yaw),sin(Yaw)),Y(-sin(Yaw),cos(Yaw));
    for(int Side=0;Side<2;++Side)
        B.Edge[Side]=[=](double U)
        {
            const double Out=Wide*(.93+.13*sin(UE_DOUBLE_PI*U)+.05*sin(5.3*U+Key%9u+2.*Side));
            return At+X*(Long*(2.*U-1.))+Y*(Side?Out:-Out);
        };
    const double Tilt=34.*(Chance(Key,5)-.5);
    B.Top=[=](double U){return Top+Tilt*(U-.5);};
    B.Floor=Floor;
    B.Stone=Stone;
    B.Nose=2;
    B.Pace=150.;
    B.Mat=40.;
    B.Eave=17.;
    B.Key=Key;
    B.Cuts[0]={0.,1.};
    B.Joints={.27+.12*Chance(Key,1),.66+.12*Chance(Key,2)};
    return B;
}

// ---- Saffron Dunes: the Wrung Arch

// Both coral beds lie round a sharp edge of the section. Each is in two leaves, so that no
// piece of the rope turns further than one print of stone can follow.
constexpr FBand Wrung[]={
    {.17,.06,Vermilion,.02},{.05,-.07,Cream,.12},{.045,.02,Coral,0},{.095,.04,Coral,.03},{.10,-.05,Ochre,.03},
    {.15,.09,Vermilion,-.05},{.05,-.03,Sandy,.1},{.09,.03,Coral,-.02},{.07,.05,Coral,.02},{.07,-.08,Rust,-.1},
    {.11,.05,Ochre,.04}};
constexpr FBand Threaded[]={
    {.26,.05,Coral,0},{.12,-.08,Cream,.1},{.24,.06,Vermilion,0},{.14,-.06,Sandy,.08},{.24,.04,Ochre,.02}};

// The arch is what people cross the dunes to see, so none of it is left to Wring. Here a
// rope is drawn knot by knot. Its hard beds swell like strands and its soft ones are scooped,
// the twist has split it across, and where two ropes lie close each keeps the other in the
// dusk. The path, the girth and the frame are those of the strand, which its bodies share,
// and the surface stays as near to them as Wring kept it.
//
// Left to itself the engraver lays its stone flat, from the side that the largest face of a
// part looks to, and a whole rope under one print would be smeared on every side but one. So
// this lays itself down in pieces, a bed or a step from one split to the next, and tells the
// engraver where every knot of a piece lies on the stone: as far along as the bed has run
// since the split, and as far across as the knot is from the edge of the bed. The stone
// turns with the twist that way, and its grain follows the beds. Pieces only meet in a split
// or at the foot of a step, where nobody can tell that the stone begins again.
struct FRope
{
    struct FCol {double Turn,Along;int Band;};
    // Side is 0 down in a split, -1 and 1 on its lips, and 2 everywhere else.
    struct FRow {double T,Unit;int Joint,Side;double Pull;};
    struct FSpot {V At,Out;double Tone,Rough,Shade;};
    // Lie and Way are what FScape::FChip has. They are only set when a piece is laid.
    struct FKnob {V At,Normal;C Tint;float Rough;bool Sunk;XY Lie=XY::ZeroVector;V Way=V::ZeroVector;};

    FScape& Site;
    const FStrand& S;
    const FStrand& Mate;            // the strand that it is plaited with
    const bool Thick;               // the arch itself, and otherwise the cord
    double Pitch=Tau/66.;           // between knots, round the section
    double Fine=40.,Coarse=66.;     // between rows, at the ground and far overhead
    double Gap=590.;                // between splits
    TArray<V> Springs,Eaves;        // where water comes out, and where something could hang

    // Half of the step between two beds, in turns. Wring has the same.
    static constexpr double Lip=.0045;
    // Where on the thick strand the thin one leaves it and comes back. Canyon has the same.
    static constexpr double Leave=.1,Join=.92;

    FRope(FScape& In,const FStrand& Own,const FStrand& Other,bool Main):Site(In),S(Own),Mate(Other),Thick(Main){}

    // Turns a bearing into the angle that goes round the same oval at an even pace. With
    // both halves upside down it turns that back.
    static double Swing(double Angle,double Wide,double High)
    {
        const double Off=atan2(sin(Angle)/High,cos(Angle)/Wide)-Angle;
        return Angle+atan2(sin(Off),cos(Off));
    }
    // The knots of one ring. They crowd where the section turns tightest, and every bed
    // has its own at both edges.
    TArray<FCol> Columns() const
    {
        TArray<FCol> Cols;
        double Sum=0.;
        for(int B=0;B<S.Bands.Num();++B)
        {
            const double Wide=S.Bands[B].Wide;
            const double Lo=Swing(Tau*(Sum+Lip),S.Short,S.Long),Hi=Swing(Tau*(Sum+Wide-Lip),S.Short,S.Long);
            const int Faces=FMath::Max(2,int((Hi-Lo)/Pitch+.5));
            for(int K=0;K<=Faces;++K)
                Cols.Add({Swing(FMath::Lerp(Lo,Hi,double(K)/Faces),1./S.Short,1./S.Long)/Tau,double(K)/Faces,B});
            Sum+=Wide;
        }
        return Cols;
    }
    // The rings, close together where people stand and further apart overhead. Now and
    // then three of them make a split. Unit is what one cm comes to along the path.
    TArray<FRow> Courses() const
    {
        TArray<FRow> Rows;
        int Joints=0;
        double Since=Gap*(.3+.4*Chance(S.Key^0x4a1u,0));
        for(double T=0.;T<1.;)
        {
            const double Lo=FMath::Max(0.,T-.002),Hi=FMath::Min(1.,T+.002);
            const double Unit=(Hi-Lo)/FMath::Max(1.,(S.Path.Share(Hi)-S.Path.Share(Lo)).Size());
            const double Pace=FMath::Lerp(Fine,Coarse,Ease(250.,1600.,S.Path.Share(T).Z));
            if(Since>=Gap*(.72+.56*Chance(S.Key^0x4a1u,Joints+1)) && T>.03 && T<.97)
            {
                for(const int Side:{-1,0,1})Rows.Add({T+4.5*Unit*Side,Unit,Joints,Side,1.});
                ++Joints;
                Since=0.;
            }
            else Rows.Add({T,Unit,INDEX_NONE,2,0.});
            T+=Pace*Unit;
            Since+=Pace;
        }
        const double End=Rows.Last().Unit;
        Rows.Add({1.,End,INDEX_NONE,2,0.});
        // The rows beside a split lean after it, so that it can run askew.
        for(int J=0;J<Rows.Num();++J)
        {
            if(Rows[J].Side!=2)continue;
            for(const int Far:{2,3})for(const int Way:{-1,1})
            {
                const int K=J+Way*Far;
                if(Rows[J].Joint!=INDEX_NONE || !Rows.IsValidIndex(K) || Rows[K].Side!=0)continue;
                Rows[J].Joint=Rows[K].Joint;
                Rows[J].Pull=Far==2?.6:.25;
            }
        }
        return Rows;
    }
    // One knot of the surface, before the light is on it.
    FSpot Spot(const FRow& Row,const FCol& Col) const
    {
        const FBand& Band=S.Bands[Col.Band];
        const int Lot=16*FMath::Max(0,Row.Joint)+Col.Band;
        // A split steps from bed to bed, and runs askew through every one of them.
        double T=Row.T;
        if(Row.Joint!=INDEX_NONE)T+=Row.Pull*Row.Unit*(26.*(Chance(S.Key^0x6e1u,Lot)-.5)+20.*(Col.Along-.5));
        T=FMath::Clamp(T,0.,1.);
        const double R=S.Girth(T),Phase=double(S.Key%11u);
        V Thin,Broad,Way;
        S.Frame(T,Thin,Broad,Way);
        const V Heart=S.Path.Share(T);
        // The twist is tighter in one place than in the next.
        const double Angle=Tau*(Col.Turn+.009*Drift(S.Key^0x3d1u,5.3*T));
        const double X=cos(Angle),Y=sin(Angle);
        const double Oval=1./FMath::Sqrt(FMath::Square(X/S.Short)+FMath::Square(Y/S.Long));
        const V Out=Thin*X+Broad*Y,Plain=Heart+Out*(R*Oval);

        // A hard bed swells like a strand of rope. A soft one is scooped, and here and
        // there the wind has made a pocket of it.
        const double Arc=FMath::Max(0.,sin(UE_DOUBLE_PI*Col.Along));
        const bool Hard=Band.Proud>0.;
        const double Gain=1.45*(1.+.3*Drift(S.Key^0x2e1u,6.*T+3.7*Col.Band));
        double Bed=Band.Proud*Gain*(Hard?.45+.75*pow(Arc,.7):.7+.5*Arc);
        if(!Hard)Bed-=.045*Arc*Ease(.5,.9,Drift(S.Key^0x71u,15.*T+2.3*Col.Band));
        // What Wring made of the whole rope, and a finer grain over it.
        const double Worn=.05*sin(21.*T+2.*Angle+Phase)+.04*Drift(S.Key,27.*T+24.*Col.Turn)+.014*Drift(S.Key^0x55u,96.*T+61.*Col.Turn);

        double Shade=0.,Cradle=0.;
        if(Thick)
        {
            const double U=(T-Leave)/(Join-Leave);
            if(U>0. && U<1.)
            {
                const V Cord=Mate.Path.Share(U),Off=Cord-Heart;
                const double Girth=Mate.Girth(U),Turned=atan2(Off|Broad,Off|Thin)-Angle;
                // Where the cord once lay the rock is fresh, and hollow like a bed.
                Cradle=exp(-FMath::Square(atan2(sin(Turned),cos(Turned))/.44))*Ease(0.,.07,U)*Ease(0.,.07,1.-U);
                Bed-=Cradle*(.03+.035*Ease(1.,1.7,Off.Size()/R));
                Shade=1.-Ease(0.,1.25*Girth,(Plain-Cord).Size()-1.04*Girth);
            }
        }
        else
        {
            const double Along=FMath::Lerp(Leave,Join,T),Girth=Mate.Girth(Along);
            V Slim,Wide,Run;
            Mate.Frame(Along,Slim,Wide,Run);
            const V Off=Plain-Mate.Path.Share(Along);
            const double Far=Off.Size(),A=Off|Slim,B=Off|Wide;
            const double Skin=Girth*Far/FMath::Max(1.,FMath::Sqrt(FMath::Square(A/Mate.Short)+FMath::Square(B/Mate.Long)));
            Shade=1.-Ease(0.,.95*R,Far-Skin);
            // The side that came off the arch is as fresh as the bed it left there.
            Cradle=.6*Ease(.3,.9,-(Out|Off)/FMath::Max(1.,Far))*(1.-Shade);
        }
        // Floods have cut a notch at the height of a man, as they did in the canyon.
        Bed-=.032*Bell(Plain.Z,104.,62.);
        // Nothing goes much further in than the body behind it, nor much further out where
        // people can touch it.
        double Rise=Bed+Worn;
        const double Most=FMath::Lerp(.1,.16,Ease(150.,600.,Plain.Z));
        if(Rise<-.09)Rise=-.09+.45*(Rise+.09);
        if(Rise>Most)Rise=Most+.4*(Rise-Most);
        // Some splits are a hair wide and some would take a hand.
        double Split=0.;
        if(Row.Side==0)
        {
            const double Open=Chance(S.Key^0x6e2u,Lot);
            Split=Open<.4?1.5:4.+11.*FMath::Square((Open-.4)/.6);
        }
        const V At=Heart+Out*(R*Oval*(1.+Rise)-Split);
        // Whatever stands out is bleached. Hollows, splits, the damp foot and the gap
        // between two strands keep the dusk.
        const double Tone=.52+Band.Tone+1.1*Band.Proud+.6*(Bed-Band.Proud)+.9*Worn+.16*Cradle
            -.14*(1.-Ease(0.,200.,At.Z))-.2*Shade-(Row.Side==0?.16+.012*Split:0.);
        return {At,Out,Tone,.9-.04*Cradle+(Row.Side==0?.02:0.),Shade};
    }
    // Folded along the shorter diagonal, and counterclockwise as seen from outside.
    static void Quad(const TArray<FKnob>& Knobs,TArray<int>& Faces,int A,int B,int D,int E)
    {
        const bool Down=(Knobs[A].At-Knobs[D].At).SizeSquared()<=(Knobs[B].At-Knobs[E].At).SizeSquared();
        for(const int Id:{A,B,Down?D:E,Down?A:B,D,E})Faces.Add(Id);
    }
    // Lays one piece down with corners of its own, wherever its knots say that they lie on
    // the stone. What is in the ground or deep in other rock is left out, as Lay leaves it out.
    void Piece(const TArray<FKnob>& Knobs,const TArray<int>& Faces) const
    {
        TArray<FScape::FChip> Chips;
        TArray<int> Own;
        TMap<int,int> Seen;
        Own.Reserve(Faces.Num());
        for(const int Id:Faces)
        {
            const int* Found=Seen.Find(Id);
            if(!Found)
            {
                const FKnob& Knob=Knobs[Id];
                Found=&Seen.Add(Id,Chips.Num());
                Chips.Add({Knob.At,Knob.Normal,Knob.Way,Knob.Lie,Knob.Tint,Knob.Rough,Knob.Sunk});
            }
            Own.Add(*Found);
        }
        Site.Mount(Chips,Own);
    }
    void Sculpt()
    {
        const TArray<FCol> Cols=Columns();
        const TArray<FRow> Rows=Courses();
        const int Wide=Cols.Num(),High=Rows.Num();
        // Water comes out where the cord has come clear of the arch, at either end, and
        // runs down the arch from there.
        if(Thick)for(const double End:{0.,1.})for(int K=1;K<60;++K)
        {
            const double U=FMath::Abs(End-.006*K),T=FMath::Lerp(Leave,Join,U),R=S.Girth(T);
            V Thin,Broad,Way;
            S.Frame(T,Thin,Broad,Way);
            const V Heart=S.Path.Share(T),Off=Mate.Path.Share(U)-Heart;
            const double Far=Off.Size();
            const double Skin=R*Far/FMath::Max(1.,FMath::Sqrt(FMath::Square((Off|Thin)/S.Short)+FMath::Square((Off|Broad)/S.Long)));
            if(Far<Skin+.4*Mate.Girth(U))continue;
            Springs.Add(Heart+Off*(Skin/Far)-Lift(.8*Mate.Girth(U)));
            break;
        }
        TArray<FSpot> Spots;
        Spots.Reserve(Wide*High);
        for(const FRow& Row:Rows)for(const FCol& Col:Cols)Spots.Add(Spot(Row,Col));
        auto At=[&](int J,int I)->const V& {return Spots[J*Wide+I].At;};
        // The first and the last knot of every bed.
        TArray<int> First,Last;
        for(int I=0;I<Wide;++I)
        {
            if(I==0 || Cols[I].Band!=Cols[I-1].Band)First.Add(I);
            if(I+1==Wide || Cols[I].Band!=Cols[I+1].Band)Last.Add(I);
        }
        const int Beds=First.Num();

        // A bed is round from edge to edge and takes no light from the step beside it.
        const V Wind=Site.Downwind();
        TArray<FKnob> Knobs;
        Knobs.Reserve(Wide*High);
        for(int J=0;J<High;++J)for(int I=0;I<Wide;++I)
        {
            const FSpot& Here=Spots[J*Wide+I];
            const int B=Cols[I].Band,West=FMath::Max(I-1,First[B]),East=FMath::Min(I+1,Last[B]);
            const int South=FMath::Max(J-1,0),North=FMath::Min(J+1,High-1);
            const V Normal=((At(J,East)-At(J,West))^(At(North,I)-At(South,I))).GetSafeNormal(1.e-6,Here.Out);
            const double Z=Here.At.Z;
            // Rain has run down whatever does not look at the sky, and left it dark. So
            // has the spring, for as far as the rock stays under it.
            const double Streak=(1.-Ease(.15,.6,Normal.Z))*Ease(.2,.85,Drift(S.Key^0x9du,.0083*(Here.At.Y+.35*Here.At.X)))*Ease(260.,760.,Z);
            double Wet=0.;
            for(const V& Spring:Springs)
                Wet=FMath::Max(Wet,exp(-FMath::Square(V::Dist2D(Here.At,Spring)/90.))*(1.-Ease(Spring.Z-150.,Spring.Z+20.,Z)));
            // The side that the wind comes from is scoured pale.
            const double Tone=Here.Tone+.13*Normal.Z-.05*(Normal|Wind)-.2*Streak-.18*Wet;
            // Sand lies on every ledge that it can reach from the ground.
            const double Dusted=.6*Ease(.72,.96,Normal.Z)*(1.-Ease(420.,1100.,Z));
            const C Tint=Blend(Site.Ore(S.Bands[B].Ore).At(Tone),Site.Ore(Sandy).At(.7),Dusted);
            Knobs.Add({Here.At,Normal,Tint,float(FMath::Clamp(Here.Rough-.035*Streak-.04*Wet,.83,.925)),false});
            // Near either end the cord leans out over the ground. Whatever hangs from that
            // side hangs clear of it, unless the wind were to blow it back against the rock.
            if(!Thick && Rows[J].Side==2 && Normal.Z<-.18 && (Normal|Wind)>-.3 && Here.Shade<.7 && (Rows[J].T<.3 || Rows[J].T>.75))
                Eaves.Add(Here.At);
        }
        for(FKnob& Knob:Knobs)
            Knob.Sunk=Site.Solids.ContainsByPredicate([&](const FSolid& Solid)
            {
                return Solid.Mass!=S.Mass && (Solid.Half-Solid.Turn.UnrotateVector(Knob.At-Solid.At).GetAbs()).GetMin()>Sunken;
            });

        // The step from the last knot of one bed to the first of the next. Whichever stands
        // prouder has a worn nose, which is lit as one curve with its bed. The corner at the
        // foot of the step stays sharp and dark.
        TArray<FKnob> Steps;
        Steps.Reserve(2*Beds*High);
        for(int B=0;B<Beds;++B)
        {
            const int I0=Last[B],I1=First[(B+1)%Beds];
            for(int J=0;J<High;++J)
            {
                FKnob& Near=Knobs[J*Wide+I0];
                FKnob& Far=Knobs[J*Wide+I1];
                const int South=FMath::Max(J-1,0),North=FMath::Min(J+1,High-1);
                const V Across=Far.At-Near.At,Along=At(North,I0)+At(North,I1)-At(South,I0)-At(South,I1);
                const V Flat=(Across^Along).GetSafeNormal(1.e-6,Near.Normal);
                const bool Rising=(Across|(Near.Normal+Far.Normal))>0.;
                FKnob& Nose=Rising?Far:Near;
                Nose.Normal=(Nose.Normal+Flat).GetSafeNormal(1.e-6,Flat);
                for(const bool Second:{false,true})
                {
                    const FKnob& Edge=Second?Far:Near;
                    const bool Proud=Second==Rising;
                    const FOre& Dye=Site.Ore(S.Bands[Cols[Second?I1:I0].Band].Ore);
                    Steps.Add({Edge.At,Proud?Edge.Normal:Flat,Blend(Edge.Tint,Dye.Dusk,Proud?.16:.36),Edge.Rough,Edge.Sunk});
                }
            }
        }

        // Every bed between two splits is a piece, and so is every step. They meet down
        // in the split, where nobody can tell that the stone begins again.
        TArray<int> Cuts,Faces;
        Cuts.Add(0);
        for(int J=1;J+1<High;++J)if(Rows[J].Side==0)Cuts.Add(J);
        Cuts.Add(High-1);
        // How far the heart of the rope has come at every ring. A piece starts counting there.
        TArray<double> Mile;
        Mile.Add(977.*double(S.Key%13u));
        for(int J=1;J<High;++J)Mile.Add(Mile.Last()+V::Dist(S.Path.Share(Rows[J].T),S.Path.Share(Rows[J-1].T)));
        for(int K=0;K+1<Cuts.Num();++K)
        {
            const int Lo=Cuts[K],Hi=Cuts[K+1];
            for(int B=0;B<Beds;++B)
            {
                // Along the bed the stone is as long as each line of knots, and across it as
                // wide as each ring. Across counts down, so that up stays the normal crossed
                // with along.
                for(int I=First[B];I<=Last[B];++I)
                {
                    double Along=Mile[Lo];
                    for(int J=Lo;J<=Hi;++J)
                    {
                        FKnob& Knob=Knobs[J*Wide+I];
                        if(J>Lo)Along+=V::Dist(Knob.At,At(J-1,I));
                        Knob.Lie.X=Along;
                        Knob.Way=(At(FMath::Min(J+1,Hi),I)-At(FMath::Max(J-1,Lo),I)).GetSafeNormal(1.e-6,V::UpVector);
                    }
                }
                for(int J=Lo;J<=Hi;++J)
                {
                    double Across=-311.*B;
                    for(int I=First[B];I<=Last[B];++I)
                    {
                        if(I>First[B])Across-=V::Dist(At(J,I),At(J,I-1));
                        Knobs[J*Wide+I].Lie.Y=Across;
                    }
                }
                Faces.Reset();
                for(int J=Lo;J<Hi;++J)for(int I=First[B];I<Last[B];++I)
                    Quad(Knobs,Faces,J*Wide+I,J*Wide+I+1,(J+1)*Wide+I+1,(J+1)*Wide+I);
                Piece(Knobs,Faces);
                // A step is two lines of knots. The near one counts along, and the far one
                // lies as far across as the step is deep.
                double Along=Mile[Lo];
                for(int J=Lo;J<=Hi;++J)
                {
                    const int Rung=2*(B*High+J),Next=2*(B*High+FMath::Min(J+1,Hi)),Prior=2*(B*High+FMath::Max(J-1,Lo));
                    if(J>Lo)Along+=V::Dist(Steps[Rung].At,Steps[Rung-2].At);
                    for(const int Side:{0,1})
                    {
                        FKnob& Knob=Steps[Rung+Side];
                        Knob.Lie=XY(Along,Side?-V::Dist(Steps[Rung+1].At,Steps[Rung].At):0.);
                        Knob.Way=(Steps[Next+Side].At-Steps[Prior+Side].At).GetSafeNormal(1.e-6,V::UpVector);
                    }
                }
                Faces.Reset();
                for(int J=Lo;J<Hi;++J)
                {
                    const int Rung=2*(B*High+J);
                    Quad(Steps,Faces,Rung,Rung+1,Rung+3,Rung+2);
                }
                Piece(Steps,Faces);
            }
        }
    }
};

// Plants of the red country.
struct FDesert
{
    const FOre Leaf{0x2c4a50,0x4d7f68,0x8fb47c,0xd3dc9a};
    const FOre Flame{0x7c1f4a,0xe0395a,0xff7a5c,0xffc08a,.02f};
    const FOre Rose{0x5c1f6a,0xc23a92,0xf374b0,0xffc2d8,.02f};
    const FOre Dusky{0x2a2568,0x5348b8,0x8f86ea,0xd6ceff,.02f};
    const FOre Honey{0x9a5a20,0xf0a62c,0xffd052,0xfff0b0,.02f};
    const FOre Amber{0x9a3c22,0xf08a35,0xffc05e,0xfff2c4,.3f};
    void Plant(FScape& Site,V P,uint32 Key,int K) const
    {
        if(K%9==4)Site.Agave(P,44.+22.*Chance(Key,7),Key,Leaf,Reef::Dye(0xff8f6a,0.f));
        else if(K%4==1)Site.Spire(P,60.+28.*Chance(Key,7),Key,Leaf,Dusky);
        else Site.Poppy(P,36.+20.*Chance(Key,7),Key,Leaf,K%5==2?Honey:K%7==3?Rose:Flame);
    }
};

static void Canyon(FScape& Site)
{
    // The bed of an old river, and in Z half of the gap between its walls. You come in
    // from the first node, and the slot is at its narrowest before the seventh.
    const FCurve River=Through({V(1700,60,860),V(1120,40,760),V(520,0,640),V(-60,10,520),V(-620,190,250),
        V(-1130,300,155),V(-1620,110,160),V(-2060,-250,290),V(-2520,-560,185)});
    const FCurve SouthBack=Through({V(470,-1330,0),V(-180,-1800,0),V(-800,-1860,0),V(-1350,-1700,0),
        V(-1820,-1640,0),V(-2230,-1500,0),V(-2640,-1200,0)});
    const FCurve NorthBack=Through({V(430,1330,0),V(-120,1760,0),V(-680,1880,0),V(-1240,1800,0),
        V(-1820,1480,0),V(-2430,860,0),V(-2840,60,0)});
    const FCurve SouthTop=Values({1560,1590,1620,1630,1610,1580,1540}),NorthTop=Values({1290,1310,1340,1350,1330,1300,1270});
    FBluff South,North;
    South.Edge[0]=[River](double U){return River.Bank(U,1.);};
    South.Edge[1]=[SouthBack](double U){return SouthBack.Flat(U-2.);};
    South.Top=[SouthTop](double U){return SouthTop.At(U-2.).X;};
    South.From=2.;
    South.To=8.;
    South.Slot=0;
    South.Nose=4;
    South.Key=3;
    South.Cuts[0]={2.,2.5,3.2,4.1,4.7,5.25,5.8,6.4,7.,7.5,8.};
    South.Cuts[1]={2.,2.6,3.4,4.6,6.,7.2,8.};
    South.Joints={3.72,4.9,6.7};
    South.Alcoves.Add({0,2.5,3.2,320.,430.});
    North.Edge[0]=[NorthBack](double U){return NorthBack.Flat(U-2.);};
    North.Edge[1]=[River](double U){return River.Bank(U,-1.);};
    North.Top=[NorthTop](double U){return NorthTop.At(U-2.).X;};
    North.From=2.;
    North.To=8.;
    North.Slot=1;
    North.Nose=4;
    North.Key=8;
    North.Cuts[0]={2.,2.7,3.4,4.3,5.1,6.,7.,8.};
    North.Cuts[1]={2.,2.9,3.6,5.,5.4,5.9,6.6,7.5,8.};
    North.Joints={2.45,3.95,5.75};
    North.Alcoves.Add({1,2.9,3.6,170.,560.});
    North.Alcoves.Add({1,6.6,7.5,230.,400.});
    North.Alcoves.Add({0,4.3,5.1,300.,400.});

    // One chest in the cool of the great chamber, one past the narrows, and one that is
    // only found by those who walk all the way round.
    const V Cool=Site.Hide(South,0,145.),Deep=Site.Hide(North,1,95.),Rear=Site.Hide(North,2,135.);
    // Every wall and tower of this site is chiselled. Their bodies are cut as before.
    South.Canyon=North.Canyon=true;
    Site.Raise(South);
    Site.Raise(North);
    auto Bed=[&](double U){return V(River.Flat(U),0.);};
    const V Gate(2500,80,0),Under(1300,60,0);
    Site.Walk({Gate,Under,V(450,-60,0),Cool});
    Site.Walk({Gate,Under,Bed(2.),Bed(3.),Bed(3.5),Bed(4.),Bed(4.4),Bed(4.8),Bed(5.2),Bed(5.6),Bed(6.),Bed(6.4),Bed(6.8),Deep});
    Site.Walk({V(-3250,-1080,0),Bed(8.),Bed(7.5),Deep});
    Site.Walk({V(-1270,3150,0),V(-1180,2500,0),Rear});

    // Towers on both sides, set back so that the sky stays open over the slot.
    auto Tower=[&](XY At,double Yaw,double Long,double Wide,double Floor,double Top,uint32 Key)
    {
        FBluff Stack=Butte(At,Yaw,Long,Wide,Floor,Top,Key);
        Stack.Canyon=true;
        Site.Raise(MoveTemp(Stack));
    };
    Tower(XY(-430,-1180),.25,430.,330.,1350.,2380.,21);
    Tower(XY(-1290,-760),-.15,470.,400.,1400.,2720.,34);
    Tower(XY(-1330,-740),.12,270.,230.,2560.,2990.,13);
    Tower(XY(-2010,-1010),.5,330.,260.,1350.,2120.,47);
    Tower(XY(-900,1180),-.2,440.,330.,1150.,2050.,55);
    Tower(XY(-1790,880),.5,330.,280.,1120.,1820.,62);

    // The arch itself. It goes once and a quarter round on its way over.
    FStrand Arch;
    Arch.Path=Through({V(1500,-1170,-80),V(1500,-1150,420),V(1560,-1060,1100),V(1540,-820,1900),V(1330,-380,2650),
        V(980,220,3060),V(660,780,2850),V(520,1170,2200),V(600,1340,1350),V(760,1390,520),V(800,1400,-80)});
    Arch.Size=Values({440,380,315,270,245,232,238,262,300,360,430});
    Arch.Face=V(.965,.263,0.);
    Arch.Turn0=-225.*Deg;
    Arch.Turn1=225.*Deg;
    Arch.Bands=MakeArrayView(Wrung);
    Arch.Rows=80;
    Arch.Key=5;
    Arch.Mass=++Site.Masses;
    // A thinner strand leaves it, crosses over at the crown and comes back.
    constexpr double Stray[]={0.,.6,1.5,2.1,1.9,1.3,.9,1.2,1.8,2.1,1.6,.6,0.};
    FStrand Cord;
    for(int K=0;K<13;++K)
    {
        const double T=FMath::Lerp(.1,.92,K/12.),R=Arch.Girth(T);
        V Thin,Broad,Way;
        Arch.Frame(T,Thin,Broad,Way);
        Cord.Path.Nodes.Add(Arch.Path.Share(T)+Thin*(R*Stray[K]));
        Cord.Size.Nodes.Add(V(R*(.42+.025*FMath::Abs(K-6)),0.,0.));
    }
    Cord.Face=Arch.Face;
    Cord.Turn0=40.*Deg;
    Cord.Turn1=-330.*Deg;
    Cord.Long=1.24;
    Cord.Short=.82;
    Cord.Bands=MakeArrayView(Threaded);
    Cord.Rows=56;
    Cord.Key=9;
    Cord.Mass=++Site.Masses;
    Site.Span(Arch,0.,.1,true);
    constexpr double Knuckles[]={.1,.2,.3,.38,.46,.54,.62,.7,.8,.9};
    for(int K=0;K<9;++K)Site.Span(Arch,Knuckles[K],Knuckles[K+1]);
    Site.Span(Arch,.9,1.,true);
    for(int K=0;K<8;++K)Site.Span(Cord,K/8.,(K+1)/8.);

    Site.Stand({XY(2350,1250),980.,150.,92.,150.,XY(34,-18),5,0});
    Site.Stand({XY(2050,1720),560.,112.,70.,118.,XY(-20,14),11,0});
    Site.Drop(V(2100,-1350,0),V(120,95,75),.4,71,Vermilion,Cream);
    Site.Drop(V(2270,-900,0),V(80,70,52),1.2,72,Coral,Rust);
    Site.Drop(V(620,-1500,0),V(95,80,60),2.1,73,Rust,Ochre);
    Site.Drop(V(1400,2060,0),V(130,100,85),.9,74,Vermilion,Sandy);
    Site.Drop(V(180,1990,0),V(110,85,70),2.6,75,Coral,Cream);
    Site.Drop(V(-3000,-400,0),V(105,90,68),.2,76,Ochre,Rust);
    Site.Drop(V(-1700,-1990,0),V(120,90,70),1.7,77,Vermilion,Cream);
    Site.Drop(V(150,320,0),V(85,70,55),.7,78,Rust,Cream);
    // A trunk that some flood has left across the slot, far over everybody's head.
    const XY LogSouth=River.Bank(5.05,1.),LogNorth=River.Bank(5.4,-1.),Athwart=(LogNorth-LogSouth).GetSafeNormal();
    const V Stump(LogSouth-Athwart*46.,505.),Crown(LogNorth+Athwart*46.,640.),Grain=(Crown-Stump).GetSafeNormal();
    Site.Beam((Stump+Crown)*.5,Grain,V(-Grain.Y,Grain.X,0.).GetSafeNormal(),.5*(Crown-Stump).Size(),21.,21.,++Site.Masses);
    if(!Site.Ornate)return;

    // From here until the driftwood, whatever rock goes through Lay says where its stone lies:
    // the sand at the foot of a wall, scree, the stems, fallen blocks and chips.
    Site.Draped=true;
    Site.Paint();
    // Both strands of the arch are drawn finely, and neither goes to Wring. The cord is
    // slighter and never comes down to where people stand, so it takes fewer knots.
    FRope Rope(Site,Arch,Cord,true),Twine(Site,Cord,Arch,false);
    Rope.Pitch=Tau/84.;
    Rope.Fine=34.;
    Rope.Coarse=56.;
    Twine.Pitch=Tau/26.;
    Twine.Fine=42.;
    Twine.Coarse=62.;
    Twine.Gap=760.;
    Rope.Sculpt();
    Twine.Sculpt();
    // Chips of every bed lie about its feet, none of them big enough to stand in the way.
    FSkin Chips;
    for(const double T:{.02,.98})
    {
        V Thin,Broad,Way;
        Arch.Frame(T,Thin,Broad,Way);
        const double R=Arch.Girth(T);
        Site.Nestle(XY(Arch.Path.Share(T)),XY(Arch.Long*R,Arch.Short*R),atan2(Broad.Y,Broad.X),Arch.Key,210.,46.);
        const XY Length=XY(Broad).GetSafeNormal(),Breadth(-Length.Y,Length.X);
        for(int K=0;K<11;++K)
        {
            const uint32 Key=uint32(T<.5?700:740)+uint32(K);
            const double Bearing=Tau*(K+.7*Chance(Key,1))/11.,Far=30.+190.*Chance(Key,3);
            const double Size=FMath::Lerp(9.,30.,FMath::Square(Chance(Key,2)));
            const XY P=XY(Arch.Path.Share(T))+Length*(cos(Bearing)*(Arch.Long*R+Far))+Breadth*(sin(Bearing)*(Arch.Short*R+Far));
            if(!Site.Aside(P,60.) || !Site.Clear(P,-.4*Size))continue;
            const FOre& Dye=Site.Ore(Wrung[K%int(UE_ARRAY_COUNT(Wrung))].Ore);
            FScape::Cobble(Chips,V(P,0.),V(1.1*Size,.8*Size,.42*Size),Tau*Chance(Key,4),Key,Dye.At(.34),Dye.At(.74));
        }
    }
    Site.Lay(Chips,.86);
    // Wood, crystals and whatever comes after them are laid as they always were.
    Site.Draped=false;
    const FOre Drifted(0x4a3a48,0x8f7d78,0xc9b8a6,0xefe4d0);
    FSkin Wood;
    // Water has worn it smooth and left ridges of hard grain, which wind a little on their way.
    // The trunk goes into the rock at both ends.
    auto Branch=[&](V From,V To,double Thick,double Thin,int Rows,int Cols,uint32 Key,double Twist=0.,bool Trunk=false)
    {
        const V Bend=((To-From)^V::UpVector).GetSafeNormal()*(.05*(To-From).Size());
        Limb(Wood,Rows,Cols,V(.14,.09,.98),[&](double T){return FMath::Lerp(From,To,T)+Bend*sin(UE_DOUBLE_PI*T);},
            [&](double T,int I)
            {
                const double A=Tau*I/Cols+Twist*T,R=FMath::Lerp(Thick,Thin,T)*(.9+.24*Chance(Key,I)+.07*sin(9.*T+2.*I));
                return XY(cos(A),sin(A))*R;
            },
            [&](double T,int I,V){return Reef::FPaint(Drifted.At(.26+.5*Chance(Key,I+30)+.12*sin(14.*T+I)),.92f);},!Trunk,!Trunk);
    };
    Branch(Stump,Crown,27.,19.,9,11,1,1.1,true);
    Branch(FMath::Lerp(Stump,Crown,.3),FMath::Lerp(Stump,Crown,.34)+V(92,40,64),9.,2.5,3,6,2);
    Branch(FMath::Lerp(Stump,Crown,.62),FMath::Lerp(Stump,Crown,.7)+V(-84,-30,78),8.,2.,3,6,3);
    Branch(Stump+Grain*70.+Lift(26.)+V(-60,-20,0),Stump+Grain*250.+Lift(35.)+V(70,20,0),6.,3.,3,5,4);
    Branch(Stump+Grain*110.+Lift(22.)+V(80,20,0),Stump+Grain*230.+Lift(40.)+V(-90,-30,0),5.,2.5,3,5,5);
    Branch(Stump+Grain*180.+Lift(31.)+V(-70,10,-6),Stump+Grain*330.+Lift(34.)+V(64,-6,10),5.,2.,3,5,6);
    // All of it is round. Only a snapped end has an edge.
    Site.Lay(Wood,.15,true);

    // Light that has been waiting in the rock.
    const FDesert Flora{};
    Site.Shine(0,Cool,112.,-158.,86.,Flora.Amber,0xffa04c);
    Site.Shine(1,Deep,86.,148.,66.,Flora.Amber,0xffa04c);
    Site.Shine(2,Rear,104.,-138.,76.,Flora.Amber,0xffa04c);
    const XY Seam=North.Edge[1](5.12),Middle=River.Flat(5.12);
    Site.Geode(V(Seam+(Middle-Seam).GetSafeNormal()*4.,0.),V((Middle-Seam).GetSafeNormal(),0.),36.,57,Flora.Amber,0xff9340);

    // Green things that drink from the roof of the chamber.
    for(int K=0;K<11;++K)
    {
        const double U=FMath::Lerp(2.6,3.1,(K+.4*Chance(77,K))/10.4);
        const XY Mouth=South.Edge[0](U),In=(South.Edge[1](U)-Mouth).GetSafeNormal();
        Site.Trail(V(Mouth+In*(34.+34.*(K%3)),436.),70.+76.*Chance(78,K),uint32(300+K),Flora.Leaf);
    }
    // And more of them under the cord where it leaves the arch, for that is where the
    // water comes out.
    const int Hung=FMath::Min(14,Twine.Eaves.Num());
    for(int K=0;K<Hung;++K)
        Site.Trail(Twine.Eaves[K*Twine.Eaves.Num()/Hung]+Lift(4.),90.+120.*Chance(78,40+K),uint32(340+K),Flora.Leaf);
    auto Wild=[&](V P,uint32 Key,int K){Flora.Plant(Site,P,Key,K);};
    Site.Border({XY(2060,-470),XY(1760,-520),XY(1420,-470),XY(1080,-560)},26,70.,1000,Wild);
    Site.Border({XY(1900,640),XY(1620,690),XY(1370,760),XY(1230,720)},22,70.,1100,Wild);
    Site.Border({XY(650,-730),XY(690,-900),XY(650,-1120)},14,46.,1200,Wild);
    Site.Border({XY(40,585),XY(-90,600),XY(-240,515)},18,44.,1300,Wild);
    Site.Border({XY(430,560),XY(260,530),XY(110,490)},12,38.,1400,Wild);
    Site.Border({XY(440,-570),XY(350,-585),XY(270,-560)},8,30.,1500,Wild);
    Site.Border({XY(-2970,-600),XY(-2860,-440),XY(-2790,-250)},14,58.,1600,Wild);
    Site.Border({XY(-2700,-1190),XY(-2800,-1050),XY(-2900,-1160)},10,50.,1700,Wild);
    Site.Border({XY(-720,2030),XY(-540,2060),XY(-340,1990)},14,52.,1800,Wild);
    Site.Border({XY(-1430,1960),XY(-1580,1880),XY(-1740,1770)},14,52.,1900,Wild);
    Site.Border({XY(2210,1100),XY(2420,1060),XY(2540,1240)},11,44.,2000,Wild);
    // And a few that look down from the rim.
    for(const double U:{2.12,2.34,3.3,4.45,6.1})
    {
        const XY Rim=South.Edge[0](U),In=(South.Edge[1](U)-Rim).GetSafeNormal();
        Site.Agave(V(Rim+In*24.,South.Top(U)+9.),62.+18.*Chance(79,int(10.*U)),uint32(400.+10.*U),Flora.Leaf,Reef::Dye(0xff8f6a,0.f));
    }
}

// ---- Saffron Dunes: the Breaker

static void Breaker(FScape& Site)
{
    // A wave of stone that goes most of the way round whoever stands in front of it.
    const FCurve Inner=Values({800,820,830,830,810,780}),Outer=Values({980,1230,1370,1330,1200,1000});
    const FCurve Crest=Values({640,900,1120,1130,930,660});
    const XY Eye(300,0);
    FBluff Wave;
    Wave.Edge[0]=[=](double U){return Eye+XY(Ray((256.-32.*U)*Deg))*Inner.At(U).X;};
    Wave.Edge[1]=[=](double U){return Eye+XY(Ray((256.-32.*U)*Deg))*Outer.At(U).X;};
    Wave.Top=[=](double U){return Crest.At(U).X;};
    Wave.To=5.;
    Wave.Stone=EStone::Wave;
    Wave.Slot=0;
    Wave.Nose=4;
    Wave.Pace=128.;
    Wave.Mat=32.;
    Wave.Eave=13.;
    Wave.Key=12;
    for(int K=0;K<=10;++K)Wave.Cuts[0].Add(.5*K);
    Wave.Roofs={0.,1.,2.,3.,4.,5.};
    const V Foot(-443,52,0),Face=Ray(-.07),Step=Foot+Face*142.;
    Site.Chest(Foot,-.07);
    Site.Walk({V(2000,100,0),V(1200,60,0),V(300,20,0),Step});
    Site.Raise(Wave);
    Site.Raise(Butte(XY(-860,900),.7,215.,185.,0.,1560.,83));

    // One slab that two stems have kept off the ground.
    Site.Stand({XY(620,-1200),1230.,118.,76.,128.,XY(26,30),19,0});
    Site.Stand({XY(1060,-790),1230.,104.,68.,120.,XY(-22,-26),23,0});
    const V Slab(840,-1000,1190),Broad(430,240,112);
    Site.Block(Slab+Lift(.96*Broad.Z),V(.83*Broad.X,.83*Broad.Y,.96*Broad.Z),FQuat(V::UpVector,.75),++Site.Masses);
    Site.Drop(V(1090,-1150,0),V(88,70,52),.5,91,Vermilion,Cream);
    Site.Drop(V(430,1180,0),V(110,85,68),1.4,92,Rust,Ochre);
    Site.Drop(V(-180,-1190,0),V(92,76,58),2.2,93,Coral,Cream);
    Site.Drop(V(640,520,0),V(74,60,46),.1,94,Vermilion,Sandy);
    if(!Site.Ornate)return;

    Site.Paint();
    FSkin Table;
    Site.Boulder(Table,Slab,Broad,.75,95,Rust,Cream,.52,14,true);
    Site.Lay(Table,.86);

    const FDesert Flora{};
    Site.Geode(V(-487,168,0),V(.978,-.208,0.),70.,96,Flora.Amber,0xffa04c);
    auto Wild=[&](V P,uint32 Key,int K){Flora.Plant(Site,P,Key,K);};
    Site.Border({XY(1500,420),XY(1180,540),XY(900,740)},16,62.,2100,Wild);
    Site.Border({XY(1480,-300),XY(1240,-400),XY(960,-370)},14,58.,2200,Wild);
    Site.Border({XY(20,-610),XY(-190,-480),XY(-330,-270)},12,44.,2300,Wild);
    Site.Border({XY(-330,330),XY(-200,490),XY(20,620)},12,44.,2400,Wild);
    Site.Border({XY(560,-1010),XY(700,-920),XY(840,-840)},10,50.,2500,Wild);
    Site.Border({XY(-1120,-700),XY(-1270,-380),XY(-1290,20)},12,50.,2600,Wild);
}

// ---- What the Downs are made of

struct FDowns
{
    const FOre Leaf{0x46532e,0x7d8a3c,0xb9b44c,0xe8dc86};
    const FOre Flame{0x6a1626,0xd8342c,0xff6a3e,0xffb684,.02f};
    const FOre Sky{0x1e2f74,0x3f62cc,0x7ba0f4,0xcfe0ff,.02f};
    const FOre Iris{0x0f4a66,0x1fa7b8,0x7df5e6,0xffffff,.3f};
    void Plant(FScape& Site,V P,uint32 Key,int K) const
    {
        if(K%3==1)Site.Spire(P,58.+24.*Chance(Key,7),Key,Leaf,Sky);
        else Site.Poppy(P,44.+22.*Chance(Key,7),Key,Leaf,Flame);
    }
};
constexpr FBand Banded[]={
    {.2,.05,Chalk,.03},{.04,.05,Flint,0},{.22,-.02,Marl,.03},{.2,.06,Chalk,.04},{.04,-.03,Flint,.04},{.3,.02,Chalk,.02}};

// The skull from its nape to its snout. How far along, then half of its width, and how
// far it goes up and down from the axis.
constexpr double Shell[][4]={
    {0,120,130,110},{.015,210,205,140},{.05,300,260,170},{.09,372,305,184},{.13,430,330,190},{.17,428,338,182},
    {.21,404,332,172},{.245,380,318,162},{.27,356,306,152},{.3,330,290,140},{.33,306,270,132},{.36,284,252,125},
    {.39,264,234,118},{.42,248,220,112},{.45,234,208,107},{.48,222,199,103},{.54,202,184,95},{.61,177,161,88},
    {.68,156,141,80},{.75,131,119,70},{.82,110,99,60},{.89,80,75,49},{.95,50,48,32},{1,18,20,15}};
static double Fit(double Along,int Col)
{
    int K=1;
    while(K+1<int(UE_ARRAY_COUNT(Shell)) && Shell[K][0]<Along)++K;
    const double T=(Along-Shell[K-1][0])/(Shell[K][0]-Shell[K-1][0]);
    return FMath::Lerp(Shell[K-1][Col],Shell[K][Col],FMath::Clamp(T,0.,1.));
}

// Bone that has turned to stone and, here and there, to opal.
struct FFossil
{
    FScape& Site;
    FSkin Skin;
    explicit FFossil(FScape& In):Site(In){}

    Reef::FPaint Gloss(V P,double Tone) const
    {
        const double Vein=Ease(.2,.9,.7*Drift(401u,.0046*P.X+.0037*P.Z)+.5*sin(.011*P.Y-.009*P.Z+.004*P.X));
        const double Light=Tone-.16*(1.-Ease(-10.,190.,P.Z));
        return Reef::FPaint(Blend(Site.Ore(Bone).At(Light),Site.Ore(Opal).At(Light+.05),.8*Vein),float(.7-.36*Vein));
    }
    // A bone that is stout at both ends. Flat is its height for each cm of its width.
    void Shaft(V A,V B,double Stout,double Slim,double Flat,int Cols=10)
    {
        // The rings crowd towards the ends, so that each is a round knuckle in two halves.
        auto Far=[](double T){return .5-.5*cos(UE_DOUBLE_PI*T);};
        auto Knuckle=[&](double T){return Ease(.35,.8,FMath::Abs(2.*Far(T)-1.));};
        Limb(Skin,6,Cols,V::UpVector,[&](double T){return FMath::Lerp(A,B,Far(T));},[&](double T,int I)
        {
            const double Turn=Tau*I/Cols,Knob=Knuckle(T),End=FMath::Abs(2.*Far(T)-1.);
            const double R=FMath::Lerp(Slim,.86*Stout,Knob)*(1.-.45*Ease(.82,1.,End))*(1.-.07*Knob*cos(2.*Turn));
            return XY(Flat*cos(Turn),sin(Turn))*R;
        },[&](double T,int I,V P){return Gloss(P,.5+.2*cos(Tau*I/Cols)+.1*Knuckle(T));});
    }
    // Way points to the head.
    void Vertebra(V At,V Way,double R,double Spine,double Wing)
    {
        const V Side=(V::UpVector^Way).GetSafeNormal(),Up=Way^Side;
        Limb(Skin,5,12,Up,[&](double T){return At+Way*(1.6*R*(T-.5));},[&](double T,int I)
        {
            const double Turn=Tau*I/12.;
            return XY(cos(Turn),sin(Turn))*(R*(1.-.23*sin(UE_DOUBLE_PI*T))*(1.+.04*cos(3.*Turn)));
        },[&](double T,int I,V P){return Gloss(P,.52+.16*cos(Tau*I/12.)-.16*sin(UE_DOUBLE_PI*T));});
        // The spine and both wings grow out of it, so nobody sees their roots.
        const V Foot=At+Up*(.6*R),Tip=At+Up*(R+Spine)-Way*(.42*Spine);
        Limb(Skin,4,6,Way,[&](double T){return FMath::Lerp(Foot,Tip,T);},[&](double T,int I)
        {
            const double Turn=Tau*I/6.;
            return XY(.4*cos(Turn),.12*sin(Turn))*(R*(1.-.35*sin(UE_DOUBLE_PI*T)+.12*T));
        },[&](double T,int I,V P){return Gloss(P,.5+.12*cos(Tau*I/3.)+.2*T);},false);
        for(const double Far:{-1.,1.})
        {
            const V Root=At+Side*(Far*.66*R),End=At+Side*(Far*(R+Wing))-Up*(.22*Wing)-Way*(.3*Wing);
            Limb(Skin,3,6,Way,[&](double T){return FMath::Lerp(Root,End,T);},[&](double T,int I)
            {
                const double Turn=Tau*I/6.;
                return XY(.36*cos(Turn),.13*sin(Turn))*(R*(1.-.3*T));
            },[&](double T,int I,V P){return Gloss(P,.5+.12*cos(Tau*I/3.)+.14*T);},false);
        }
    }
    // From one node of its curve to another. Whatever comes down to where people walk is
    // rounder than the rest.
    void Rib(const FCurve& Line,double From,double To)
    {
        constexpr int Slim=8,Round=12;
        constexpr double Knee=4.7;
        const FCurve Broad=Values({42,56,66,66,60,52,42});
        auto Part=[&](double Lo,double Hi,int Rows,int Cols,bool Foot,bool Head)
        {
            return Limb(Skin,Rows,Cols,V::ForwardVector,[&](double T){return Line.At(FMath::Lerp(Lo,Hi,T));},[&](double T,int I)
            {
                const double Turn=Tau*I/Cols,U=FMath::Lerp(Lo,Hi,T);
                return XY(cos(Turn),.56*sin(Turn))*(Broad.At(U).X*(1.+.05*sin(7.*U)));
            },[&](double,int I,V P){return Gloss(P,.55+.15*cos(2.*Tau*I/Cols)+.07*sin(.045*P.Z));},Foot,Head);
        };
        const bool Grounded=To>5.;
        if(From>Knee)
        {
            // Only a stump of it is left.
            Part(From,To,4,Round,true,false);
            return;
        }
        const double End=Grounded?Knee:To;
        const int Rings=FMath::Max(4,int(2.7*(End-From)+1.5)),First=Part(From,End,Rings,Slim,true,!Grounded);
        if(Grounded)Skin.Splice(First+(Rings-1)*Slim,Slim,Part(4.98,To,4,Round,false,false),Round);
    }
    // A groove runs along the top, where the teeth would be if this whale had any. A Chin is
    // worn round at its very end. Without one the bone has snapped there.
    void Jaw(const FCurve& Line,double From,double To,double R0,double R1,int Rows,bool Chin=true)
    {
        constexpr int Cols=13;
        // How many rings there are since the one where the chin begins. It has three.
        auto Late=[&](double T){return Chin?T*(Rows-1)-(Rows-3):-1.;};
        auto Along=[&](double T)
        {
            if(!Chin)return FMath::Lerp(From,To,T);
            const double Ring=Late(T);
            if(Ring<0.)return FMath::Lerp(From,To-.05,1.+Ring/(Rows-3));
            return To-(Ring<1.?FMath::Lerp(.05,.014,Ring):.014*(2.-Ring));
        };
        const int First=Limb(Skin,Rows,Cols,V::UpVector,[&](double T){return Line.At(Along(T));},[&](double T,int I)
        {
            const double Turn=Tau*I/Cols,Ring=Late(T),Worn=Ring>1.?.15*Ring-.08:.07*FMath::Max(0.,Ring);
            const double Lip=I==0?.82:I==1 || I==Cols-1?1.04:1.,Rough=1.+.06*sin(UE_DOUBLE_PI*T)*sin(11.*T+Turn);
            return XY(1.2*cos(Turn),.82*sin(Turn))*(FMath::Lerp(R0,R1,T)*(1.-Worn)*Lip*Rough);
        },[&](double,int I,V P){return Gloss(P,(I?.55:.32)+.2*cos(Tau*I/Cols));},true,!Chin);
        if(!Chin)return;
        const V End=Line.At(To),Way=(End-Line.At(To-.02)).GetSafeNormal();
        const Reef::FPaint Tip=Gloss(End,.68);
        Skin.Lid(First+(Rows-1)*Cols,Cols,End+Way*9.,Tip.Color,Tip.Rough);
    }
    // Agate, ring in ring, wherever a bone has snapped. Way points out of the break.
    void Break(V At,V Way,V Face,double Wide,double Thick,uint32 Key,int Cols=10)
    {
        constexpr double Far[]={1.03,.8,.55,.28};
        const V X=(Face-Way*(Face|Way)).GetSafeNormal(),Y=Way^X;
        const int First=Skin.Knots.Num();
        for(int J=0;J<4;++J)for(int I=0;I<Cols;++I)
        {
            // The outermost ring sits tight on the bone.
            const double A=Tau*I/Cols,R=Far[J]*(J?.95+.1*Chance(Key,I+Cols*J):1.);
            const V P=At+X*(Wide*R*cos(A))+Y*(Thick*R*sin(A))+Way*(J?3.+9.*Chance(Key,I+60+Cols*J):-4.);
            Skin.Knot(P,J==3?Site.Ore(Opal).At(.8):Site.Ore(Agate).At(.2+.3*J),.3);
        }
        Skin.Sew(First,4,Cols,true);
        Skin.Lid(First+3*Cols,Cols,At+Way*9.,Site.Ore(Opal).At(.97),.24);
    }
    void Ball(V At,double R,const FOre& Dye)
    {
        constexpr int Cols=9;
        const int First=Skin.Knots.Num();
        for(int J=0;J<4;++J)for(int I=0;I<Cols;++I)
        {
            const double A=Tau*I/Cols,High=(J-1.5)*36.*Deg;
            Skin.Knot(At+(Ray(A)*cos(High)+Lift(sin(High)))*R,Dye.At(.16+.24*J+.1*sin(2.*A)),.2);
        }
        Skin.Sew(First,4,Cols,true);
        Skin.Lid(First,Cols,At-Lift(R),Dye.At(.1),.2,true);
        Skin.Lid(First+3*Cols,Cols,At+Lift(R),Dye.At(.98),.2);
    }
    void Skull(V Nape,V Snout,const FOre& Iris)
    {
        // Half of a section, from the palate up to the crest. The other half mirrors it.
        constexpr double Lines[]={-90,-60,-36,-20,-4,14,34,56,76,90};
        constexpr int Cols=18,Rows=int(UE_ARRAY_COUNT(Shell));
        const V Long=Snout-Nape,Way=Long.GetSafeNormal(),Side=(V::UpVector^Way).GetSafeNormal(),Up=Way^Side;
        auto Spot=[&](double Along,double X,double Y){return Nape+Long*Along+Side*X+Up*Y;};
        const int First=Skin.Knots.Num();
        for(int J=0;J<Rows;++J)for(int I=0;I<Cols;++I)
        {
            const double S=Shell[J][0],Line=Lines[I<10?I:18-I],Lean=FMath::Max(0.,cos(Line*Deg)),Rise=sin(Line*Deg);
            double X=Shell[J][1]*pow(Lean,.82),Y=Rise>0.?Shell[J][2]*pow(Rise,.92):-Shell[J][3]*pow(-Rise,.8);
            double Tone=.56+.17*Rise+.05*Drift(77u,9.*S+.7*I);
            const double Vault=Ease(.14,.24,S)*(1.-Ease(.86,.97,S)),Socket=Bell(S,.3,.042),Groove=Ease(.3,.4,S);
            if(Line<-80.){Y*=1.-.78*Vault;Tone-=.3*Vault;}
            else if(Line<-50.){Y*=1.-.36*Vault;Tone-=.16*Vault;}
            else if(Line>-30. && Line<0.){X-=86.*Socket;Tone-=.42*Socket;}
            else if(Line>10. && Line<20.){X+=24.*Socket;Tone+=.12*Socket;}
            else if(Line>30. && Line<40.){X-=46.*Bell(S,.12,.05);Tone-=.18*Bell(S,.12,.05);}
            else if(Line>50. && Line<60.){X*=1.-.08*Groove;Y*=1.-.08*Groove;Tone-=.15*Groove;}
            else if(Line>70. && Line<80. && S>.385 && S<.475){Y-=54.;Tone-=.42;}
            else if(Line>85.)Y*=1.+.12*(1.-Ease(.05,.26,S));
            const V P=Spot(S,I<10?X:-X,Y);
            const Reef::FPaint Finish=Gloss(P,Tone);
            Skin.Knot(P,Finish.Color,Finish.Rough);
        }
        Skin.Sew(First,Rows,Cols,true);
        Skin.Lid(First,Cols,Nape,Site.Ore(Bone).At(.2),.7,true);
        Skin.Lid(First+(Rows-1)*Cols,Cols,Snout,Site.Ore(Bone).At(.8),.7);
        for(const double Far:{-1.,1.})
        {
            // The cheek stands clear of the skull, and an opal has filled the eye.
            const FCurve Cheek=Through({Spot(.1,Far*380.,-70.),Spot(.16,Far*474.,-112.),Spot(.225,Far*456.,-104.),Spot(.27,Far*366.,-40.)});
            Limb(Skin,7,6,Up,[&](double T){return Cheek.Share(T);},[&](double T,int I)
            {
                const double Turn=Tau*I/6.;
                return XY(1.25*cos(Turn),.8*sin(Turn))*(34.-9.*T);
            },[&](double,int I,V P){return Gloss(P,.58+.18*cos(Tau*I/6.));});
            Ball(Spot(.3,Far*236.,-26.),47.,Iris);
            Site.Kit.Kindle(Site.Rock,Site.Kit.At(Spot(.3,Far*338.,-60.)),28.,0x5cf0de);
            // What is left of its sieve. Every blade is bowed, with a soft keel along the
            // outside, and comes to a point.
            for(int K=0;K<21;++K)
            {
                const double S=.41+.0205*K,Fall=(138.-4.4*K)*(.8+.3*Chance(88u,K)),Fringe=.44+.32*Chance(89u,K);
                const V Root=Spot(S,Far*.8*Fit(S,1),-.7*Fit(S,3)),Tip=Root-Lift(Fall)-Side*(16.*Far)-Way*14.,Out=Side*Far;
                Limb(Skin,3,3,Out,[&](double T){return FMath::Lerp(Root+Up*11.,Tip,T)+Out*(.08*Fall*sin(UE_DOUBLE_PI*T));},
                    [&](double T,int I)
                    {
                        const double Broad=T>.9?0.:11.*(1.-.36*T);
                        return I==0?XY(.5*Broad,0.):XY(-.12*Broad,I==1?Broad:-Broad);
                    },
                    [&](double T,int I,V){return Reef::FPaint(Site.Ore(Agate).At(FMath::Lerp(I?.06:.2,Fringe,T)),.6f);},false,false);
            }
        }
    }
    // An ammonite that is coiled about Face. Its last whorl is the widest. That one ends
    // on the side of Mouth and opens along Face^Mouth. Ribs says how many go round it, each
    // with a knob on either shoulder. Further in, where the shell is small and high up,
    // there are fewer of them and they have fewer sides.
    void Coil(V At,V Face,V Mouth,double Radius,double Turns,int Ribs,int Cols,const FOre& Gem)
    {
        const V X=(Mouth-Face*(Face|Mouth)).GetSafeNormal(),Y=X^Face;
        const int First=Skin.Knots.Num();
        int Last=INDEX_NONE,Sides=0;
        // The middle of the tube, so many turns in from the mouth.
        auto Core=[&](double T){return At+(X*cos(Tau*T)+Y*sin(Tau*T))*(Radius/1.36*pow(.5,T));};
        // One more ring, sewn to the one before. Rise is 1 on the crest of a rib.
        auto Ring=[&](double T,int Count,double Size,double Rise,const auto& Dye)
        {
            const V Mid=Core(T),Out=(Mid-At).GetSafeNormal();
            const double Tube=.37*(Mid-At).Size()*Size;
            const int Start=Skin.Knots.Num();
            for(int I=0;I<Count;++I)
            {
                const double B=-Tau*I/Count,Knob=Rise*Bell(sin(B),.7,.2),Reach=Tube*(1.+.1*Rise+.05*Knob);
                const V P=Mid+Out*(Reach*sin(B))+Face*(.84*Reach*cos(B));
                const Reef::FPaint Finish=Dye(P,cos(B),Knob);
                Skin.Knot(P,Finish.Color,Finish.Rough);
            }
            if(Last!=INDEX_NONE)Skin.Splice(Last,Sides,Start,Count);
            Last=Start;
            Sides=Count;
        };
        // The mouth comes first. From far down in the throat, where a light has stayed, it goes
        // out over mother of pearl and round a thick lip. Turns, size and tone of every ring.
        constexpr double Lip[6][3]={{.17,.5,.3},{.1,.76,.1},{.045,.86,.36},{-.0015,.906,.84},{-.0044,.976,.96},{-.0035,1.06,1.}};
        for(int K=0;K<6;++K)
        {
            const FOre& Dye=K<2?Gem:Site.Ore(K<4?Opal:Bone);
            Ring(Lip[K][0],Cols,Lip[K][1],0.,[&](V,double,double){return Reef::FPaint(Dye.At(Lip[K][2]),.36f);});
        }
        Skin.Lid(First,Cols,Core(.2),Gem.At(.55),.4,true);

        // Then the outside, a rib at a time. The first of them is the collar of the mouth. The
        // next ones have a flat hollow in between, for whoever stands beside them.
        auto Hoop=[&](double T,int Count,double Rise)
        {
            Ring(T,Count,1.,Rise,[&](V P,double Front,double Knob)
            {
                const Reef::FPaint Finish=Gloss(P,.34+.38*Rise+.14*Front+.08*Knob);
                return Reef::FPaint(Blend(Finish.Color,Site.Ore(Agate).At(.3+.5*Rise),.2+.45*Ease(.3,2.6,T)),Finish.Rough);
            });
        };
        double Turn=0.;
        int Round=Cols;
        while(Turn<Turns-1.e-4)
        {
            const double Pitch=1./(Turn<.9999?Ribs:2*Ribs/3);
            Round=FMath::Max(6,int(Cols*pow(.8,floor(2.*Turn+1.e-4))+.5));
            Hoop(Turn,Round,1.);
            if(Turn<.2499)
            {
                Hoop(Turn+.36*Pitch,Round,.08);
                Hoop(Turn+.64*Pitch,Round,.08);
            }
            else Hoop(Turn+.5*Pitch,Round,0.);
            Turn+=Pitch;
        }
        Hoop(Turns,Round,1.);
        Skin.Lid(Last,Round,At,Site.Ore(Opal).At(.6),.4);
        Ball(At+Face*(.05*Radius),.11*Radius,Gem);
    }
};

// ---- Goldwind Downs: Leviathan

// One pair of ribs. Where it leaves the spine, how far out it goes, how far back its
// feet are swept, and how much is left of it on either side. Six is all of it.
struct FRibs {double X,Span,Sweep,Left,Right;};
constexpr FRibs Cage[]={{-1230,560,110,3.6,6},{-870,680,150,6,6},{-510,780,180,6,6},{-150,830,200,3.6,6},
    {210,800,200,4.3,6},{570,700,180,6,3.4},{900,540,150,6,6}};

static void Leviathan(FScape& Site)
{
    // The cliff bends round the whale like a bay.
    const FCurve Front=Through({V(-700,-2500,0),V(-1060,-1880,0),V(-1330,-1180,0),V(-1450,-420,0),V(-1410,360,0),V(-1200,1080,0),V(-860,1640,0)});
    const FCurve Rear=Through({V(-1050,-2830,0),V(-1800,-2380,0),V(-2330,-1560,0),V(-2560,-560,0),V(-2520,520,0),V(-2180,1420,0),V(-1560,2040,0)});
    const FCurve Crest=Values({1500,2050,2600,3000,3120,2800,2250});
    FBluff Cliff;
    Cliff.Edge[0]=[Front](double U){return Front.Flat(U);};
    Cliff.Edge[1]=[Rear](double U){return Rear.Flat(U);};
    Cliff.Top=[Crest](double U){return Crest.At(U).X;};
    Cliff.To=6.;
    Cliff.Stone=EStone::Chalk;
    Cliff.Nose=4;
    Cliff.Pace=210.;
    Cliff.Mat=30.;
    Cliff.Eave=24.;
    Cliff.Key=6;
    Cliff.Cuts[0]={0.,1.,2.,2.75,3.45,4.2,5.,6.};
    Cliff.Cuts[1]={0.,1.,2.,3.,4.,4.55,5.2,6.};
    Cliff.Roofs={0.,1.,2.,3.,4.,5.,6.};
    Cliff.Joints={.6,1.7,3.85,5.4};
    Cliff.Alcoves.Add({0,2.75,3.45,360.,560.});
    Cliff.Alcoves.Add({1,4.,4.55,270.,400.});
    // One chest in the cliff behind the ribs, one behind the cliff, and one between the
    // jaws, for whoever dares.
    const V Grotto=Site.Hide(Cliff,0,145.),Niche=Site.Hide(Cliff,1,138.),Maw(2018,40,0);
    Site.Chest(V(2160,40,0),UE_DOUBLE_PI);
    Site.Raise(Cliff);
    Site.Walk({V(300,-3200,0),V(-150,-1500,0),V(-150,-600,0),V(-300,-100,0),V(-900,60,0),Grotto});
    Site.Walk({V(1600,2900,0),V(200,2100,0),V(-439,1778,0),V(-1047,2125,0),V(-1655,2472,0),V(-2300,2200,0),
        V(-2900,1500,0),V(-2800,950,0),Niche});
    Site.Walk({V(3300,-1150,0),V(2200,-1180,0),V(1250,-950,0),V(1180,-300,0),V(1500,0,0),Maw});

    // A stack that the cliff still holds by the hand. The way round goes underneath.
    Site.Raise(Butte(XY(-800,2540),150.3*Deg,300.,215.,0.,1650.,29,EStone::Chalk));
    FStrand Lintel;
    Lintel.Path=Through({V(-1339,1614,1000),V(-1190,1875,1160),V(-1047,2125,1230),V(-921,2345,1150),V(-840,2480,980)});
    Lintel.Size=Values({300,250,212,225,270});
    Lintel.Long=1.16;
    Lintel.Short=.86;
    Lintel.Turn1=70.*Deg;
    Lintel.Face=V(-.868,.496,0.);
    Lintel.Bands=MakeArrayView(Banded);
    Lintel.Rows=28;
    Lintel.Key=17;
    Lintel.Mass=++Site.Masses;
    Site.Span(Lintel,.14,.4);
    Site.Span(Lintel,.4,.62);
    Site.Span(Lintel,.62,.86);
    Site.Strands.Add(Lintel);

    // The whale. Its tail is still in the chalk, and its chin is on the ground.
    const int Whale=++Site.Masses;
    const FCurve Spine=Through({V(-1800,340,2140),V(-1300,250,2110),V(-750,130,2010),V(-150,30,1820),V(450,-20,1540),V(980,-30,1220),V(1400,0,960)});
    // A body from one point to another, halfway into the bend that goes through Belly.
    // Broad is half of its size along Face.
    auto Bar=[&](V Start,V End,V Belly,V Face,double Broad,double Thick)
    {
        const V Way=(End-Start).GetSafeNormal(),Side=(Face-Way*(Face|Way)).GetSafeNormal();
        Site.Beam((Start+End)*.25+Belly*.5,Way,Side,.5*(End-Start).Size()+8.,Broad,Thick,Whale);
    };
    auto Along=[&](const FCurve& Line,double From,double To,V Face,double Broad,double Thick)
    {
        Bar(Line.At(From),Line.At(To),Line.At(.5*(From+To)),Face,Broad,Thick);
    };
    constexpr double Links[]={.7,1.6,2.5,3.4,4.3,5.2,6.};
    for(int K=0;K<6;++K)Along(Spine,Links[K],Links[K+1],V::UpVector,88.,88.);
    TArray<FCurve> Bows;                // left and right of every pair in turn
    for(const FRibs& Pair:Cage)
    {
        double Lo=0.,Hi=6.;
        for(int K=0;K<24;++K)
        {
            const double Mid=.5*(Lo+Hi);
            if(Spine.At(Mid).X<Pair.X)Lo=Mid;
            else Hi=Mid;
        }
        const V Root=Spine.At(Lo);
        for(const double Far:{-1.,1.})
        {
            FCurve& Bow=Bows.AddDefaulted_GetRef();
            for(const XY Share:{XY(.07,.985),XY(.36,1.045),XY(.72,.97),XY(.95,.76),XY(1.,.5),XY(.96,.25),XY(.86,-.02)})
                Bow.Nodes.Add(V(Pair.X-Pair.Sweep*(1.-Share.Y),Root.Y+Far*Share.X*Pair.Span,Share.Y*(Root.Z-10.)));
        }
    }
    constexpr int Pairs=int(UE_ARRAY_COUNT(Cage));
    for(int K=0;K<Pairs;++K)
    {
        const V Start=Bows[2*K].At(1.7),End=Bows[2*K+1].At(1.7);
        Bar(Start,End,(Start+End)*.5+Lift(.03*Start.Z),V::ForwardVector,56.,44.);
        for(int Side=0;Side<2;++Side)
        {
            const FCurve& Bow=Bows[2*K+Side];
            const double Rest=Side?Cage[K].Right:Cage[K].Left;
            Along(Bow,1.7,Rest>5.?3.7:Rest,V::ForwardVector,56.,32.);
            // The first on the right ends in the cliff.
            if(Rest>5. && (K || !Side))Along(Bow,3.7,6.,V::ForwardVector,50.,29.);
        }
    }
    Along(Bows[11],5.2,6.,V::ForwardVector,46.,27.);
    const V Nape(1400,0,930),Snout(2960,110,250),Head=Snout-Nape,Nod=Head.GetSafeNormal();
    const V Flank=(V::UpVector^Nod).GetSafeNormal(),Brow=Nod^Flank;
    auto Case=[&](double From,double To,double Broad,double Thick,double Rise)
    {
        Site.Beam(Nape+Head*(.5*(From+To))+Brow*Rise,Nod,Flank,.5*(To-From)*Head.Size(),Broad,Thick,Whale);
    };
    Case(0.,.3,335.,222.,72.);
    Case(.3,.62,205.,132.,44.);
    Case(.62,1.,98.,72.,18.);
    const FCurve Jaw=Through({V(1580,420,520),V(1790,520,350),V(2120,560,150),V(2480,500,85),V(2800,340,75),V(3030,170,70)});
    const FCurve Stub=Through({V(1580,-420,520),V(1760,-520,370),V(1930,-570,240)});
    const FCurve Shard=Through({V(2330,-640,70),V(2600,-520,85),V(2850,-300,75),V(3030,-60,70)});
    Along(Jaw,0.,2.,V::UpVector,102.,70.);
    Along(Jaw,2.,3.5,V::UpVector,88.,60.);
    Along(Jaw,3.5,5.,V::UpVector,72.,50.);
    Along(Stub,0.,2.,V::UpVector,100.,68.);
    Along(Shard,0.,1.5,V::UpVector,80.,54.);
    Along(Shard,1.5,3.,V::UpVector,70.,48.);
    // One flipper lies stretched out in the wheat.
    const V Shoulder(980,760,50),Elbow(1210,1010,30),Wrist(1470,1310,8);
    Bar(Shoulder,Elbow,(Shoulder+Elbow)*.5,V::UpVector,46.,52.);
    Bar(Elbow,Wrist,(Elbow+Wrist)*.5,V::UpVector,30.,72.);
    // And three links of the tail show in the face of the cliff.
    auto Link=[&](int K)
    {
        const double U=4.6+.25*K;
        const XY P=Front.Flat(U);
        return V(P+(Rear.Flat(U)-P).GetSafeNormal()*8.,2240.+62.*K);
    };
    Bar(Link(0),Link(2),Link(1),V::UpVector,62.,62.);

    Site.Drop(V(-1010,-1500,0),V(150,110,90),.5,81,Chalk,Flint);
    Site.Drop(V(-640,-2080,0),V(110,90,70),1.3,82,Chalk,Marl);
    Site.Drop(V(-880,1180,0),V(130,100,80),2.2,83,Marl,Flint);
    Site.Drop(V(420,1720,0),V(100,85,62),.8,84,Chalk,Flint);
    Site.Drop(V(640,-2250,0),V(120,95,74),2.7,85,Chalk,Flint);
    if(!Site.Ornate)return;

    Site.Paint();
    const FDowns Flora{};
    FFossil Fossil(Site);
    for(int K=0;K<17;++K)
    {
        const double U=.2+.355*K,Slim=U/6.;
        Fossil.Vertebra(Spine.At(U),(Spine.At(U+.05)-Spine.At(U-.05)).GetSafeNormal(),106.-20.*Slim,
            FMath::Lerp(290.,165.,Slim),FMath::Lerp(200.,120.,Slim));
    }
    for(int K=0;K<3;++K)Fossil.Vertebra(Link(K),(Link(K-1)-Link(K+1)).GetSafeNormal(),86.-9.*K,150.-20.*K,92.);
    // Those near the ground have more sides, as many as the bone behind them needs.
    constexpr int Near=14;
    auto Snap=[&](const FCurve& Line,double End,double Inside,V Face,double Wide,double Thick,uint32 Key,int Cols=10)
    {
        Fossil.Break(Line.At(End),(Line.At(End)-Line.At(Inside)).GetSafeNormal(),Face,Wide,Thick,Key,Cols);
    };
    for(int K=0;K<Pairs;++K)for(int Side=0;Side<2;++Side)
    {
        const FCurve& Bow=Bows[2*K+Side];
        const double Rest=Side?Cage[K].Right:Cage[K].Left;
        Fossil.Rib(Bow,0.,Rest);
        if(Rest<5.)Snap(Bow,Rest,Rest-.06,V::ForwardVector,62.,35.,uint32(500+K));
        else Site.Nestle(XY(Bow.At(5.93)),XY(54,32),0.,uint32(520+2*K+Side),74.,20.);
    }
    Fossil.Rib(Bows[11],5.2,6.);
    Snap(Bows[11],5.2,5.26,V::ForwardVector,48.5,27.2,510,Near);
    Site.Nestle(XY(Bows[11].At(5.93)),XY(54,32),0.,540,74.,20.);
    Fossil.Skull(Nape,Snout,Flora.Iris);
    Fossil.Jaw(Jaw,0.,5.,96.,58.,18);
    Fossil.Jaw(Stub,0.,2.,96.,80.,8,false);
    Snap(Stub,2.,1.94,V::UpVector,96.,66.,511,Near);
    Fossil.Jaw(Shard,0.,3.,74.,56.,11);
    Snap(Shard,0.,.06,V::UpVector,89.,61.,512,Near);
    Site.Nestle(XY(2765,350),XY(330,66),-.54,541,84.,26.);
    Site.Nestle(XY(2690,-410),XY(420,92),.69,542,84.,26.);
    Fossil.Shaft(Shoulder,Elbow,66.,44.,.8);
    Fossil.Shaft(V(1238,1002,28),V(1500,1272,14),46.,27.,.75);
    Fossil.Shaft(V(1184,1066,26),V(1438,1348,12),42.,24.,.75);
    const XY Tips[]={XY(1910,1690),XY(1770,1850),XY(1570,1930)};
    for(int K=0;K<3;++K)
    {
        const XY Palm=XY(Wrist)+XY(64-38*K,36+22*K);
        for(int J=0;J<3;++J)
        {
            const double T=J/3.+.03;
            Fossil.Shaft(V(FMath::Lerp(Palm,Tips[K],T),7.-3.*J),V(FMath::Lerp(Palm,Tips[K],T+.27),5.-3.*J),29.-5.*J,17.-3.*J,.8,6);
        }
    }
    Site.Nestle((XY(Shoulder)+XY(Elbow))*.5,XY(168,54),.827,543,74.,22.);
    Site.Nestle((XY(Elbow)+XY(Wrist))*.5,XY(196,74),.856,544,74.,18.);
    // Smaller lives in one of the stones that came down.
    Fossil.Coil(V(-917,-1401,100),V(.686,.728,.2).GetSafeNormal(),V(-.73,.69,0.),50.,2.,8,7,Flora.Iris);
    Site.Bury(Fossil.Skin,Whale);
    // Bone has no facets. Only where it has snapped, or tapers to a blade, is there an edge.
    Site.Lay(Fossil.Skin,.25,true);

    const FOre Ember(0x9a3c22,0xf08a35,0xffc05e,0xfff2c4,.3f);
    Site.Shine(0,Grotto,140.,170.,88.,Ember,0xffa04c);
    Site.Shine(1,Niche,84.,-150.,70.,Ember,0xffa04c);
    Site.Sow({XY(1500,-760),XY(1900,-830),XY(2400,-880),XY(2880,-750)},110.,118.,3000);
    Site.Sow({XY(1300,-1380),XY(1750,-1570),XY(2250,-1640),XY(2730,-1500)},150.,124.,3100);
    Site.Sow({XY(2930,520),XY(2640,790),XY(2200,900)},105.,120.,3200);
    Site.Sow({XY(640,980),XY(200,1130),XY(-300,1120),XY(-740,990)},130.,122.,3300);
    Site.Sow({XY(-480,-930),XY(-740,-1250),XY(-860,-1640)},115.,118.,3400);
    Site.Sow({XY(470,-900),XY(560,-1400),XY(700,-1880)},130.,124.,3500);
    auto Wild=[&](V P,uint32 Key,int K){Flora.Plant(Site,P,Key,K);};
    Site.Border({XY(1700,-250),XY(1900,-330),XY(2200,-350)},12,46.,3600,Wild);
    Site.Border({XY(1650,280),XY(1950,340),XY(2350,290)},12,46.,3650,Wild);
    Site.Border({XY(-560,330),XY(-150,430),XY(300,380)},14,60.,3700,Wild);
    Site.Border({XY(520,-330),XY(260,-430),XY(70,-370)},11,46.,3750,Wild);
    Site.Border({XY(-1000,-1010),XY(-1130,-830),XY(-1210,-650)},12,46.,3800,Wild);
    Site.Border({XY(-980,820),XY(-870,1010),XY(-640,1330)},12,50.,3850,Wild);
    Site.Border({XY(-2660,420),XY(-2710,230),XY(-2680,0)},10,44.,3900,Wild);
    Site.Border({XY(2960,-400),XY(3060,-560),XY(2990,-700)},11,48.,3950,Wild);
}

// ---- Goldwind Downs: the Listening Stone

static void Listening(FScape& Site)
{
    // A fin of chalk that is left of some older coast. A shell as tall as a house has
    // come out of it and leans on the wall, with its mouth to the path.
    const FCurve Front=Through({V(-430,-1230,0),V(-640,-780,0),V(-720,-230,0),V(-640,300,0),V(-430,760,0)});
    const FCurve Rear=Through({V(-760,-1330,0),V(-1130,-900,0),V(-1270,-260,0),V(-1180,380,0),V(-850,900,0)});
    const FCurve Crest=Values({760,1180,1520,1430,1080});
    FBluff Fin;
    Fin.Edge[0]=[Front](double U){return Front.Flat(U);};
    Fin.Edge[1]=[Rear](double U){return Rear.Flat(U);};
    Fin.Top=[Crest](double U){return Crest.At(U).X;};
    Fin.To=4.;
    Fin.Stone=EStone::Chalk;
    Fin.Pace=165.;
    Fin.Mat=28.;
    Fin.Eave=20.;
    Fin.Key=22;
    Fin.Cuts[0]={0.,.75,1.5,2.2,3.,4.};
    Fin.Roofs={0.,1.,2.,3.,4.};
    Fin.Joints={.55,3.45};
    Fin.Alcoves.Add({0,2.2,3.,250.,380.});
    const V Step=Site.Hide(Fin,0,114.);
    Site.Walk({V(2000,0,0),V(900,40,0),Step});
    Site.Raise(Fin);

    Site.Raise(Butte(XY(-395,1286),161.6*Deg,166.,144.,0.,900.,37,EStone::Chalk));
    FStrand Lintel;
    Lintel.Path=Through({V(-665,760,640),V(-590,930,716),V(-500,1110,736),V(-425,1270,650)});
    Lintel.Size=Values({132,104,94,122});
    Lintel.Long=1.16;
    Lintel.Short=.86;
    Lintel.Turn1=60.*Deg;
    Lintel.Face=V(-.949,.316,0.);
    Lintel.Bands=MakeArrayView(Banded);
    Lintel.Rows=16;
    Lintel.Key=14;
    Lintel.Mass=++Site.Masses;
    Site.Span(Lintel,.12,.5);
    Site.Span(Lintel,.5,.88);
    Site.Strands.Add(Lintel);

    const int Spiral=++Site.Masses;
    const V Heart(-515,-630,376),Face=V(.9,.06,.43).GetSafeNormal(),Rise=(V::UpVector-Face*Face.Z).GetSafeNormal(),Flank=Rise^Face;
    // The shell stands on its last whorl, so there is more of it below the heart than
    // above. How far up and across each box is from there, then half of its size.
    constexpr double Plates[3][5]={{-66,-15,328,125,80},{0,-50,110,275,66},{-35,-75,265,170,80}};
    for(const auto& Plate:Plates)
        Site.Beam(Heart+Rise*Plate[0]+Flank*Plate[1],Rise,Flank,Plate[2],Plate[3],Plate[4],Spiral);
    Site.Drop(V(-120,-1180,0),V(95,80,60),.4,86,Chalk,Flint);
    Site.Drop(V(-40,1040,0),V(110,90,70),1.6,87,Marl,Flint);
    Site.Drop(V(620,-780,0),V(84,70,50),2.3,88,Chalk,Flint);
    Site.Drop(V(300,640,0),V(90,72,55),.9,89,Chalk,Marl);
    if(!Site.Ornate)return;

    Site.Paint();
    const FDowns Flora{};
    FFossil Fossil(Site);
    // At the ground and open to the path, so that anybody can lean in and listen.
    const V Mouth=Flank*.35-Rise*.94;
    Fossil.Coil(Heart,Face,Mouth,430.,2.75,12,16,Flora.Iris);
    Fossil.Coil(V(250,-310,4),V(.24,-.16,.95).GetSafeNormal(),V(.3,1.,0.),92.,2.,8,9,Flora.Iris);
    Site.Bury(Fossil.Skin,Spiral);
    Site.Lay(Fossil.Skin,.25,true);
    // Soil has drifted some way into the mouth, so this one is filled.
    Site.Nestle(XY(-371,-625),XY(78,150),0.,545,120.,34.,true);
    Site.Nestle(XY(250,-310),XY(60,60),0.,546,60.,12.);
    Site.Kit.Kindle(Site.Rock,Site.Kit.At(Heart+Face*150.),28.,0x5cf0de);
    Site.Kit.Kindle(Site.Rock,Site.Kit.At(Heart+Mouth*316.+(Face^Mouth)*60.),28.,0x5cf0de);
    const FOre Ember(0x9a3c22,0xf08a35,0xffc05e,0xfff2c4,.3f);
    Site.Shine(0,Step,84.,-128.,68.,Ember,0xffa04c);
    Site.Sow({XY(1280,360),XY(840,500),XY(420,430)},105.,118.,4000);
    Site.Sow({XY(1360,-340),XY(980,-500),XY(600,-540)},110.,120.,4100);
    Site.Sow({XY(-1450,-420),XY(-1520,60),XY(-1410,520)},100.,116.,4200);
    auto Wild=[&](V P,uint32 Key,int K){Flora.Plant(Site,P,Key,K);};
    Site.Border({XY(-560,330),XY(-440,560),XY(-250,720)},11,46.,4300,Wild);
    Site.Border({XY(-140,-420),XY(-60,-640),XY(-110,-860)},11,46.,4350,Wild);
    Site.Border({XY(700,240),XY(420,210),XY(120,240)},11,40.,4400,Wild);
}

#if !UE_BUILD_SHIPPING
// What a landmark came to, for whoever has to budget it.
static void Tally(FScape& Site,int Region,int Variant)
{
    double Reach=0.,Skyline=0.,Room=1.e9;
    int Count=0;
    for(const Reef::FReefMesh* Mesh:{&Site.Kit.Art(Site.Rock),&Site.Kit.Ribbon(Site.Rock)})
    {
        Count+=Mesh->I.Num()/3;
        for(const V& P:Mesh->P)
        {
            Reach=FMath::Max(Reach,V::Dist2D(P,Site.Kit.Origin));
            Skyline=FMath::Max(Skyline,P.Z-Site.Kit.Origin.Z);
        }
    }
    // The closest that any body comes to somebody who walks to a chest.
    for(const TArray<V>& Lane:Site.Lanes)for(int I=1;I<Lane.Num();++I)
    {
        const int Steps=1+int((Lane[I]-Lane[I-1]).Size()/25.);
        for(int K=0;K<=Steps;++K)for(const double Up:{20.,110.,200.})
        {
            const V P=FMath::Lerp(Lane[I-1],Lane[I],double(K)/Steps)+Lift(Up);
            for(const FSolid& S:Site.Solids)
            {
                const V Off=S.Turn.UnrotateVector(P-S.At).GetAbs()-S.Half;
                Room=FMath::Min(Room,Off.ComponentMax(V::ZeroVector).Size());
            }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Dustbow %d-%d. %d faces, %d bodies, %d chests, %.0f cm wide and %.0f cm tall. Paths are clear by %.0f cm"),
        Region,Variant,Count,Site.Solids.Num(),Site.Nests.Num(),2.*Reach,Skyline,Room);
}
#endif
}

void Dustbow(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant)
{
    if(Region!=4 && Region!=5)return;
    DustbowArt::FScape Land(Site,Origin,Yaw,Region==5);
    if(Region==4)
    {
        if(Variant)DustbowArt::Breaker(Land);
        else DustbowArt::Canyon(Land);
    }
    else
    {
        if(Variant)DustbowArt::Listening(Land);
        else DustbowArt::Leviathan(Land);
    }
#if !UE_BUILD_SHIPPING
    if(Land.Ornate)DustbowArt::Tally(Land,Region,Variant);
#endif
}
}
