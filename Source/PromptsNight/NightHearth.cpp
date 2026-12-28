#include "NightHearth.h"
#include "NightLandscape.h"
#include <initializer_list>

// Five stories per region share one kit of props. A prop is one panel, or two
// where a roof or sail stands on something else, and its blocks follow the
// heavy visible part. Placement, decoration and the habits of a household draw
// from separate streams, so a new habit never moves a prop or repaints one.
// Nothing here asks whether this machine renders, so every peer agrees.
namespace ShoalArt
{
namespace HearthArt
{
using V=FVector;
using Paint=Reef::FPaint;
using Part=ENightPart;

constexpr double Tau=UE_DOUBLE_TWO_PI,Quarter=Tau*.25;
// Stooks, pennants and vanes all answer to the same sea wind.
const V Breeze(.912,.41,0.);

const Paint Timber(0x5d303c,.78f),Dark(0x3f2741,.74f),Linen(0xffe8bb,.84f),Clay(0xa8583e,.88f);
const Paint Brass(0xffb653,.36f,.51f,.14f),Ember(0xffa23c,.33f,.08f,1.15f),Pane(0xffb148,.31f,.2f,.45f);
const Paint Willow(0x9c6a45,.9f),Wattle(0x7b4c38,.92f),Straw(0xe8b74e,.86f),Stubble(0xb1772f,.92f);
const Paint Nectar(0xff9a1f,.2f,.05f,.5f),Steel(0xc1d5de,.3f,.4f);

// Striped cloth, painted timber, ceramic and one small accent per camp.
struct FDyes {uint32 Silk,Coat,Glaze,Pop;};
constexpr FDyes Amber[]={
    {0x168a86,0x274c68,0x1fa390,0xd9553b},{0xb93a5e,0x3a3b70,0x2b78ba,0xe8a136},
    {0x4254a8,0x74324f,0xd9633a,0x24a392},{0xd75b36,0x1e5c66,0x7b4390,0x3188bd}};
constexpr FDyes Gold[]={
    {0x2b8fb0,0x2c5470,0x46b0a0,0xe2614a},{0xd8573f,0x1f6463,0x4f86c6,0x2d9c93},
    {0x1f8f7d,0x5f3557,0xe0705a,0x4b74bd},{0x7257a8,0x35466f,0x3aa6a8,0xe0813a}};

static Paint Fired(Paint Dye){Dye.Rough=.22f;return Dye;}
// Wool, felt and heavy cloth. By its faint glow the mason knows it, and lays
// neither plaster nor thatch over it.
static Paint Woven(Paint Dye){Dye.Rough=.94f;Dye.Color.A=.025f;return Dye;}
// Rods and boards smooth enough to show their grain.
static Paint Peeled(Paint Dye){Dye.Rough=.85f;return Dye;}
static V Downwind(const FNightBuild& B){return B.Heading.UnrotateVector(Breeze);}
// The same paint in more or less light. Highlights run warm and shade runs cool. The finish stays.
static Paint Lit(Paint Dye,double Light)
{
    const float K=float(Light),Warm=.2f*(K-1.f);
    Dye.Color=FLinearColor(Dye.Color.R*K*(1.f+Warm),Dye.Color.G*K,Dye.Color.B*K*(1.f-Warm),Dye.Color.A);
    return Dye;
}
// The dark inside of a vessel, too rough for the mason to see timber in it.
static Paint Hollow(){Paint Dye=Lit(Dark,.55);Dye.Rough=.96f;return Dye;}

// A camp has 1700 triangles to spend and Inspect counts them. So whatever stands against a
// wall, on the ground or between its neighbours leaves out the side that never shows, and
// the rest is rounder for it.

// A smooth turned form: pots, domes, sheaves and rolled cloth. Paint runs on
// from ring to ring, and changes at once where a ring is repeated. Light runs on
// through that too, if the form is hollow there or hardly bends. It breaks at an
// edge that turns outward, and Soft rolls it over such an edge, an open rim and
// a closed tip, as on worn or rolled work. Sway bows the axis with the square of
// height, like a stem in the wind. First and Arc leave out a side that nobody
// sees, in turns. Twist turns every ring by that share of a side against the
// last one. At a half, a whole round shows twice its corners for nothing.
struct FRing {double R,Z; Paint Dye;};
static void Throw(FNightBuild& B,int Id,V Foot,std::initializer_list<FRing> Rings,int Sides,
                  V Sway=V::ZeroVector,FQuat Tilt=FQuat::Identity,double First=0.,double Arc=1.,
                  double Soft=0.,double Twist=0.)
{
    auto& M=B.Art(Id);
    const FRing* Ring=Rings.begin();
    const int Last=int(Rings.size())-1;
    const double Tall=FMath::Max(1.,Ring[Last].Z);
    const FQuat Frame=B.Turn(Tilt);
    const V Base=B.At(Foot),Drift=B.Heading.RotateVector(Sway);
    auto Slope=[&](int J)
    {
        if(J<0 || J>=Last)return FVector2D::ZeroVector;
        return FVector2D(Ring[J+1].Z-Ring[J].Z,Ring[J].R-Ring[J+1].R).GetSafeNormal();
    };
    int Below=INDEX_NONE;
    double Phase=0.;
    for(int J=0;J<=Last;++J)
    {
        const FVector2D Into=Slope(J-1),Onto=Slope(J);
        FVector2D Lean=Into+Onto;
        if(Into.IsZero()!=Onto.IsZero())
        {
            // An open rim, or one half of a repeated ring with the band Past the other half.
            const bool Head=Onto.IsZero();
            const FVector2D Past=Slope(Head?J+1:J-2);
            const double Swell=FVector2D::CrossProduct(Lean,Past)*(Head?1.:-1.);
            if(Swell<0. || (Lean|Past)>.82)Lean+=Past;
            else Lean+=FVector2D(-Lean.Y,Lean.X)*(Head?Soft:-Soft);
        }
        if(Soft>0. && Ring[J].R<=0.)Lean=FVector2D(0.,Lean.Y<0.?-1.:1.);
        Lean=Lean.GetSafeNormal();
        if(!Into.IsZero())Phase+=Twist;
        const int K=M.P.Num();
        for(int I=0;I<=Sides;++I)
        {
            const double A=(First+Arc*(I-Phase)/Sides)*Tau;
            const V D(cos(A),sin(A),0.);
            M.Vertex(Base+Frame.RotateVector(D*Ring[J].R+V(0,0,Ring[J].Z))+Drift*FMath::Square(Ring[J].Z/Tall),
                     Frame.RotateVector(D*Lean.X+V(0,0,Lean.Y)),Ring[J].Dye);
            if(!I || !J || Slope(J-1).IsZero())continue;
            if(Ring[J-1].R>0.)M.Tri(Below+I-1,K+I,Below+I);
            if(Ring[J].R>0.)M.Tri(Below+I-1,K+I-1,K+I);
        }
        Below=K;
    }
}
// A flat round end, cut from edge to edge, as a middle in the same plane would
// add nothing. It looks along the +Z of Tilt. Dome leans the light out evenly
// towards the rim, so that the end looks padded. Sides-2 triangles.
static void Disc(FNightBuild& B,int Id,V Heart,double R,Paint Dye,int Sides,FQuat Tilt=FQuat::Identity,double First=0.,
                 double Dome=0.)
{
    auto& M=B.Art(Id);
    const FQuat Frame=B.Turn(Tilt);
    const V At=B.At(Heart),Out=Frame.GetAxisZ();
    const int K=M.P.Num();
    for(int I=0;I<Sides;++I)
    {
        const double A=(First+double(I)/Sides)*Tau;
        const V D=Frame.RotateVector(V(cos(A),sin(A),0.));
        M.Vertex(At+D*R,(Out+D*Dome).GetSafeNormal(),Dye);
        if(I>1)M.Tri(K,K+I,K+I-1);
    }
}
// One straight band of a turned form, creased at both rims. Straw keeps the
// fibres of its thatch on it, and staves their grain.
static void Sleeve(FNightBuild& B,int Id,V Foot,double Lo,double Hi,double R0,double R1,Paint Low,Paint High,int Sides,
                   V Sway=V::ZeroVector,FQuat Tilt=FQuat::Identity,double First=0.,double Arc=1.)
{
    auto& M=B.Art(Id);
    const FQuat Frame=B.Turn(Tilt);
    const V Base=B.At(Foot),Drift=B.Heading.RotateVector(Sway);
    const int K=M.P.Num();
    for(int I=0;I<=Sides;++I)
    {
        const double A=(First+Arc*I/Sides)*Tau;
        const V D(cos(A),sin(A),0.),N=Frame.RotateVector((D*(Hi-Lo)+V(0,0,R0-R1)).GetSafeNormal());
        M.Vertex(Base+Frame.RotateVector(D*R0+V(0,0,Lo))+Drift*FMath::Square(Lo/FMath::Max(1.,Hi)),N,Low);
        M.Vertex(Base+Frame.RotateVector(D*R1+V(0,0,Hi))+Drift,N,High);
        if(!I)continue;
        const int E=K+2*I;
        if(R0>0.)M.Tri(E-2,E+1,E);
        if(R1>0.)M.Tri(E-2,E-1,E+1);
    }
}
// A tapered pole between two points. Its ends are open, so they belong in the
// ground, in a knob or against something else.
static void Pole(FNightBuild& B,int Id,V From,V To,double R0,double R1,Paint Dye,int Sides)
{
    const V Run=To-From;
    B.Art(Id).Lathe(B.At(From),0.,Run.Size(),R0,R1,Dye,Sides,0.,Tau,B.Turn(FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal())));
}

// A turned brass knob closes the head of a pole. It is drawn in at its foot and
// rounds off at the top.
static void Knob(FNightBuild& B,int Id,V Foot,double R,FQuat Tilt=FQuat::Identity)
{
    Throw(B,Id,Foot,{{.76*R,-.2*R,Lit(Brass,.7)},{R,.64*R,Brass},{0,1.6*R,Lit(Brass,1.4)}},6,V::ZeroVector,Tilt,0.,1.,.6,.5);
}
// Wickerwork. Every corner of the last turned form, from vertex First on, is a
// shade lighter or darker than its neighbours, so rods seem to cross each other.
// Staves keep one shade from their foot to their head.
static void Plait(FNightBuild& B,int Id,int First,int Sides,bool Staves=false)
{
    auto& M=B.Art(Id);
    for(int K=First;K<M.P.Num();++K)
    {
        // The last corner of a row lies on its first one and has to match it.
        const int Row=Staves?0:(K-First)/(Sides+1),Column=(K-First)%(Sides+1)%Sides;
        // An odd round has one place left over, and that keeps its own shade.
        const float Light=Sides%2 && Column==Sides-1?1.f:(Row+Column)%2?1.3f:.72f;
        Reef::C& Dye=M.Colors[K];
        Dye=Reef::C(Dye.R*Light,Dye.G*Light,Dye.B*Light,Dye.A);
    }
}
// A soft fold along local Y, through a few places in its section. X is across
// and Z is up. The outside lies to the right of the way it runs.
static void Fold(FNightBuild& B,int Id,V Center,double Half,std::initializer_list<FVector2D> Section,Paint Low,Paint High,FQuat Q=FQuat::Identity)
{
    auto& M=B.Art(Id);
    const FVector2D* At=Section.begin();
    const int Last=int(Section.size())-1,K=M.P.Num();
    for(int J=0;J<=Last;++J)
    {
        const FVector2D Way=At[FMath::Min(J+1,Last)]-At[FMath::Max(J-1,0)];
        const V N=B.Turn(Q).RotateVector(V(Way.Y,0,-Way.X).GetSafeNormal());
        for(int S:{-1,1})M.Vertex(B.At(Center+Q.RotateVector(V(At[J].X,S*Half,At[J].Y))),N,N.Z>.5?High:Low);
        if(!J)continue;
        const int E=K+2*J;
        M.Tri(E-2,E+1,E-1);
        M.Tri(E-2,E,E+1);
    }
}
// A split log along local Y. It lies on the face it was cleft on, under a round
// back of bark, and is pale at both ends. 14 triangles.
static void Billet(FNightBuild& B,int Id,V Center,V Half,Paint Bark,FQuat Q)
{
    const FVector2D Rim[]={{Half.X,-Half.Z},{.9*Half.X,.22*Half.Z},{0,Half.Z},{-.9*Half.X,.22*Half.Z},{-Half.X,-Half.Z}};
    Fold(B,Id,Center,Half.Y,{Rim[0],Rim[1],Rim[2],Rim[3],Rim[4]},Lit(Bark,.8),Lit(Bark,1.25),Q);
    auto& M=B.Art(Id);
    const Paint Cut=Lit(Peeled(Willow),1.6);
    for(int S:{-1,1})
    {
        // The first corner is laid five times. The mason only cuts the rings of
        // a tree into a face of more than eight.
        const int K=M.P.Num();
        for(int J=-4;J<5;++J)
        {
            const FVector2D& At=Rim[FMath::Max(J,0)];
            M.Vertex(B.At(Center+Q.RotateVector(V(At.X,S*Half.Y,At.Y))),B.Turn(Q).RotateVector(V(0,S,0)),Cut);
        }
        for(int J=1;J<4;++J)M.Tri(J==1?K:K+4,K+4+(S>0?J:J+1),K+4+(S>0?J+1:J));
    }
}

// The sides of a box that nobody can see: buried, set into something else or
// flat on the ground. East and West lie along X, North and South along Y.
constexpr int East=1,West=2,North=4,South=8,Above=16,Under=32,Ends=North|South,Lids=Above|Under;
// Squared timber, folded cloth and the like. It is lit as if a plane had left
// every face slightly round. That takes the paper edge off it for nothing, and
// is little enough to keep its grain. Without an underside it stands on
// something, and is darker down there. A pattern without sides stays flat.
static void Slab(FNightBuild& B,int Id,V Center,V Half,Paint Dye,int Hidden,FQuat Q=FQuat::Identity)
{
    auto& M=B.Art(Id);
    const FQuat R=B.Turn(Q);
    const V At=B.At(Center),Axes[]={R.GetAxisX(),R.GetAxisY(),R.GetAxisZ()};
    const double Size[]={Half.X,Half.Y,Half.Z};
    const Paint Damp=Hidden&Under?Lit(Dye,.76):Dye;
    constexpr int Around=East|West|Ends;
    for(int Face=0;Face<6;++Face)
    {
        if(Hidden&(1<<Face))continue;
        const int N=Face/2,U=(N+1)%3,W=(N+2)%3,K=M.P.Num();
        // A narrow face bends across its width alone, and a broad board hardly at all.
        const double Way=Face%2?-1.:1.,Bend=(Hidden&Around)==Around?0.:.26*FMath::Min3(Size[U],Size[W],15.);
        for(int J=0;J<4;++J)
        {
            // It begins at an upper corner, as the mason judges a face by its first one.
            const int C=(J+(Face==3?3:2))%4;
            const double S=C==1 || C==2?Way:-Way,T=C>1?1.:-1.,Rise=N==2?Way:U==2?S:T;
            M.Vertex(At+Axes[N]*(Way*Size[N])+Axes[U]*(S*Size[U])+Axes[W]*(T*Size[W]),
                     (Axes[N]*Way+Axes[U]*(S*Bend/Size[U])+Axes[W]*(T*Bend/Size[W])).GetSafeNormal(),Rise<0.?Damp:Dye);
        }
        M.Tri(K,K+2,K+1);
        M.Tri(K,K+3,K+2);
    }
}
// A board or a stone with its upper edges worn round, so that they catch the
// light. The light rolls over from the side to the top, and the edge is palest
// where hands and feet meet it first. It lies on something and has no underside.
static void Planed(FNightBuild& B,int Id,V Center,V Half,Paint Dye,double Cut,FQuat Q=FQuat::Identity)
{
    auto& M=B.Art(Id);
    const FQuat R=B.Turn(Q);
    const V At=B.At(Center),Up=R.GetAxisZ();
    auto Mark=[&](int K,double In,double Z,V Out,Paint Tone)
    {
        M.Vertex(At+R.RotateVector(V((K%4==0 || K%4==3?1.:-1.)*(Half.X-In),(K%4<2?1.:-1.)*(Half.Y-In),Z)),Out,Tone);
    };
    auto Close=[&]{const int K=M.P.Num()-4;M.Tri(K,K+2,K+1);M.Tri(K,K+3,K+2);};
    const double Brow=Half.Z-Cut;
    const Paint Foot=Lit(Dye,.8),Worn=Lit(Dye,1.35);
    for(int K=0;K<4;++K)
    {
        const V Out=(K%2?R.GetAxisX():R.GetAxisY())*(K==0 || K==3?1.:-1.);
        Mark(K,0,Brow,Out,Dye);Mark(K,0,-Half.Z,Out,Foot);Mark(K+1,0,-Half.Z,Out,Foot);Mark(K+1,0,Brow,Out,Dye);
        Close();
        // From the top down, as a footstep also goes by the first corner.
        Mark(K,Cut,Half.Z,Up,Dye);Mark(K,0,Brow,Out,Worn);Mark(K+1,0,Brow,Out,Worn);Mark(K+1,Cut,Half.Z,Up,Dye);
        Close();
    }
    for(int K=0;K<4;++K)Mark(K,Cut,Half.Z,Up,Dye);
    Close();
}

// A quad in world points that fades from edge AC to edge DE.
static void Fade(Reef::FReefMesh& M,V A,V C,V D,V E,Paint Low,Paint High)
{
    const int K=M.P.Num();
    M.Quad(A,C,D,E,Low);
    M.Colors[K+2]=M.Colors[K+3]=High.Color;
}
// Striped cloth with a little body. Its two faces meet in the hem, so there is
// no slit to see through. Surface(U,T) is a local point. Stripes step along U
// and folds along T. The lining glows a little, as silk does with the sun above.
template<class FSurface>
static void Drape(FNightBuild& B,int Id,int Stripes,int Folds,Paint Odd,Paint Even,bool Lined,const FSurface& Surface)
{
    auto& M=B.Art(Id);
    auto Normal=[&](double U,double T)
    {
        constexpr double Step=.01;
        return ((Surface(U+Step,T)-Surface(U-Step,T))^(Surface(U,T+Step)-Surface(U,T-Step))).GetSafeNormal();
    };
    for(double Face:{1.,-1.})
    {
        const bool Shaded=Normal(.5,.5).Z*Face<0.;
        if(Shaded && !Lined)continue;
        for(int J=0;J<Stripes;++J)for(int K=0;K<Folds;++K)
        {
            Paint Dye=J%2?Even:Odd;
            if(Shaded)Dye.Color.A+=.05f;
            const int N=M.P.Num();
            for(int I=0;I<4;++I)
            {
                const int Across=J+(I==1 || I==2?1:0),Along=K+(I>1?1:0);
                const double U=double(Across)/Stripes,T=double(Along)/Folds;
                const bool Hem=!Lined || !Across || Across==Stripes || !Along || Along==Folds;
                const V Out=Normal(U,T)*Face;
                M.Vertex(B.At(Surface(U,T)+Out*(Hem?0.:1.6)),B.Heading.RotateVector(Out),Dye);
            }
            if(Face>0.){M.Tri(N,N+2,N+1);M.Tri(N,N+3,N+2);}
            else {M.Tri(N,N+1,N+2);M.Tri(N,N+2,N+3);}
        }
    }
}

// A pennant, an ear of straw or a whetted blade. World points. It is a single
// sheet, as the material shows both sides of one. The tip can fade to a dye of
// its own.
static void Dag(Reef::FReefMesh& M,V A,V C,V Tip,Paint Dye,Paint Point)
{
    const V N=((C-A)^(Tip-A)).GetSafeNormal();
    const int K=M.P.Num();
    M.Vertex(A,N,Dye);M.Vertex(C,N,Dye);M.Vertex(Tip,N,Point);
    M.Tri(K,K+2,K+1);
}
static void Dag(Reef::FReefMesh& M,V A,V C,V Tip,Paint Dye){Dag(M,A,C,Tip,Dye,Dye);}
// A lit pane in a splayed timber frame, on the +X side of Center. Half is how
// far it stands out, and half its width and height. The frame is lit as a
// moulding, a little round from the wall to the pane.
static void Casement(FNightBuild& B,int Id,V Center,V Half,FQuat Q)
{
    auto& M=B.Art(Id);
    const V Ahead=B.Turn(Q).GetAxisX();
    auto Rim=[&](int K,double Grow,double Out)
    {
        return B.At(Center+Q.RotateVector(V(Out,(K%4==0 || K%4==3?-1.:1.)*(Half.Y+Grow),(K%4<2?-1.:1.)*(Half.Z+Grow))));
    };
    for(int K=0;K<4;++K)
    {
        const int First=M.P.Num();
        Fade(M,Rim(K,5,0),Rim(K+1,5,0),Rim(K+1,0,Half.X),Rim(K,0,Half.X),Timber,Lit(Timber,1.5));
        const V Out=M.N[First],Climb=(Ahead-Out*(Ahead|Out)).GetSafeNormal()*.34;
        for(int J=0;J<4;++J)M.N[First+J]=(Out+Climb*(J>1?1.:-1.)).GetSafeNormal();
    }
    Fade(M,Rim(0,0,Half.X),Rim(1,0,Half.X),Rim(2,0,Half.X),Rim(3,0,Half.X),Lit(Pane,1.15),Pane);
}
// Squared timber. Hidden counts from the far end: East is To and West is From.
static void Beam(FNightBuild& B,int Id,V From,V To,double Wide,double Deep,Paint Dye,int Hidden=0)
{
    const V Span=To-From;
    Slab(B,Id,(From+To)*.5,V(Span.Size()*.5,Wide,Deep),Dye,Hidden,FRotationMatrix::MakeFromXZ(Span,V::UpVector).ToQuat());
}
// A band that opens out from a root with half as many corners as its lip. Nobody can count
// those where something else stands before them, and it costs a quarter less than a whole
// band. Sides belongs to the lip and is even.
static void Flare(FNightBuild& B,int Id,V Foot,const FRing& Root,const FRing& Lip,int Sides,FQuat Tilt=FQuat::Identity)
{
    auto& M=B.Art(Id);
    const FQuat Frame=B.Turn(Tilt);
    const V Base=B.At(Foot),Lean=V(Lip.Z-Root.Z,0,Root.R-Lip.R).GetSafeNormal();
    auto Mark=[&](const FRing& Ring,V D)
    {
        M.Vertex(Base+Frame.RotateVector(D*Ring.R+V(0,0,Ring.Z)),Frame.RotateVector(D*Lean.X+V(0,0,Lean.Z)),Ring.Dye);
    };
    const int K=M.P.Num();
    for(int I=0;I<=Sides;++I)
    {
        const double A=I*Tau/Sides;
        const V D(cos(A),sin(A),0.);
        Mark(Lip,D);
        if(I%2)continue;
        Mark(Root,D);
        if(!I)continue;
        // The last two sides of the lip stand on one side of the root.
        const int E=K+3*I/2;
        M.Tri(E-2,E-3,E-1);
        M.Tri(E-2,E-1,E+1);
        M.Tri(E+1,E-1,E);
    }
}
// Axle carries +Z to the outside face. The tyre is coned, as on any dished wheel, so a
// line of iron shows round the paint, and the road has polished its outer edge. All the
// edges of the rim are worn round. A spoke is drawn in at the waist and spreads again
// into a broad foot where it is let into the felloe. At the other end a brass collar is
// clamped over the roots of them all, on a nave that reaches back to the axle. The
// felloe has an inside only in its lower part, since the rest of that looks at the
// ground, and a wheel that bears a load hides the two sides it stands on. A loose one
// is off for mending. It is whole, with a back below, where it leans clear of the
// weave, and one pair of its spokes is new wood.
static void Wheel(FNightBuild& B,int Id,V Hub,double Size,FQuat Axle,Paint Rim,int Steps=18,bool Loose=false)
{
    auto& M=B.Art(Id);
    const double Inner=Size*.8,Sole=Size*.967,Root=Size*.12,Far=Inner+2.,Collar=Size*.235;
    const V Down=Axle.UnrotateVector(-V::UpVector);
    const double Lowest=Steps*atan2(Down.Y,Down.X)/Tau;
    const int Treads=Loose?Steps:Steps-2,Lower=Steps*3/5;
    const double First=FMath::RoundToDouble(Lowest-.5*Lower)/Steps,Arc=double(Lower)/Steps;
    Throw(B,Id,Hub,{{Size,-6,Dark},{Sole,4.8,Lit(Steel,.5)}},Treads,V::ZeroVector,Axle,(FMath::RoundToDouble(Lowest)+1.)/Steps,
          double(Treads)/Steps,.5);
    Throw(B,Id,Hub,{{Sole,4.8,Lit(Rim,.76)},{Inner,6.6,Lit(Rim,1.35)}},Steps,V::ZeroVector,Axle,0.,1.,.5);
    Throw(B,Id,Hub,{{Inner,6.6,Dark},{Inner,-6,Lit(Dark,.7)}},Lower,V::ZeroVector,Axle,First,Arc,.5);
    if(Loose)Throw(B,Id,Hub,{{Inner,-6,Rim},{Size,-6,Lit(Rim,.8)}},Lower,V::ZeroVector,Axle,First,Arc,.5);
    for(int J=0;J<6;++J)
    {
        const FQuat Way=Axle*FQuat(V::UpVector,J*Tau/6.);
        auto On=[&](double Out,double Across,double Up){return B.At(Hub+Way.RotateVector(V(Out,Across,Up)));};
        const Paint Wood=Loose && J%3==0?Linen:Rim;
        const double Wide=Size*.095,Slim=Size*.05;
        const V Up=B.Turn(Way).GetAxisZ();
        for(double S:{-1.,1.})
        {
            // One flank, from the waist to the foot and back along the ridge to the root. It
            // is hollow at the waist alone, so a fan from there covers it. The wood is dark
            // where it goes into the felloe and under the collar.
            const V Flank[]={On(FMath::Lerp(Root,Far,.64),S*Slim,-1.2),On(Far,S*Size*.085,-4),On(Far,0,3.6),On(Root,0,6),On(Root,S*Wide,-4)};
            constexpr double Light[]={1.,.72,1.25,1.05,.55},Roll[]={-.15,-.15,.25,.25,-.15};
            const V Out=((Flank[2]-Flank[3])^(Flank[4]-Flank[3])).GetSafeNormal()*S;
            const int K=M.P.Num();
            for(int I=0;I<5;++I)M.Vertex(Flank[I],(Out+Up*Roll[I]).GetSafeNormal(),Lit(Wood,Light[I]));
            for(int I=1;I<4;++I)M.Tri(K,S>0.?K+I:K+I+1,S>0.?K+I+1:K+I);
        }
        // The back is no wider than the waist, or it would show from the front.
        if(Loose)M.Quad(On(Root,Slim,-4),On(Far,Slim,-4),On(Far,-Slim,-4),On(Root,-Slim,-4),Lit(Wood,.6));
    }
    Flare(B,Id,Hub,{Size*.16,Loose?-6.:-11.,Dark},{Collar,7.,Lit(Brass,.65)},10,Axle);
    Throw(B,Id,Hub,{{Collar,7.,Lit(Brass,1.2)},{0,12.8,Lit(Brass,1.1)}},10,V::ZeroVector,Axle,0.,1.,.6);
}
// It hangs at the height of a face, so its rings are turned against each other
// to round off the outline.
static void Lantern(FNightBuild& B,int Id,V Hook,double S)
{
    Pole(B,Id,Hook,Hook-V(0,0,S),1.2,1.2,Dark,3);
    B.Kindle(Id,B.At(Hook-V(0,0,2.1*S)),S);
    Throw(B,Id,Hook-V(0,0,2.1*S),{{0,-1.1*S,Dark},{.56*S,-S,Dark},{.56*S,-S,Lit(Ember,.85)},{S,-.3*S,Ember},{S,.36*S,Ember},{.56*S,S,Lit(Ember,.85)},
                                  {.56*S,S,Dark},{0,1.2*S,Dark}},8,V::ZeroVector,FQuat::Identity,0.,1.,.4,.5);
}
// A dark unglazed foot, a glaze that runs down over the belly, a painted
// collar, and a lip that rolls out and catches the light. The mouth is open down
// to the neck. A jar with its back to a wall lays only Drawn of its Sides, round
// the front along +X, and is dark right up to the rim. With much less than three
// quarters of them it would look cut open from beside it. A whole one has its
// rings turned against each other. Its neck lies in step with the mouth, which
// stays just inside the glaze.
static void Jar(FNightBuild& B,int Id,V Foot,double R,double H,Paint Skin,Paint Collar,int Sides,int Drawn=0)
{
    const double Arc=Drawn?double(Drawn)/Sides:1.,First=Drawn?-.5*Arc:0.;
    Throw(B,Id,Foot,{{.48*R,0,Lit(Clay,.6)},{.9*R,.27*H,Clay},{R,.5*H,Skin},{.78*R,.77*H,Lit(Skin,1.35)},{.78*R,.77*H,Collar},{.42*R,.91*H,Lit(Collar,.85)},
                     {.42*R,.91*H,Skin},{.55*R,H,Lit(Skin,1.4)}},Drawn?Drawn:Sides,V::ZeroVector,FQuat::Identity,First,Arc,1.2,Drawn?0.:.5);
    Disc(B,Id,Foot+V(0,0,Drawn?H:.93*H),(Drawn?.55:.435)*R,Hollow(),Sides,FQuat::Identity,First);
}
// The well is always whole, since it is seen from above.
static void Bowl(FNightBuild& B,int Id,V Foot,double R,Paint Skin,int Sides,int Drawn=0)
{
    const Paint Rim=Lit(Skin,1.4);
    const double Arc=Drawn?double(Drawn)/Sides:1.,First=Drawn?-.5*Arc:0.;
    if(Drawn)Throw(B,Id,Foot,{{.5*R,0,Lit(Clay,.8)},{R,.71*R,Rim}},Drawn,V::ZeroVector,FQuat::Identity,First,Arc,.8);
    else Throw(B,Id,Foot,{{.48*R,0,Clay},{.87*R,.37*R,Skin},{R,.71*R,Rim}},Sides,V::ZeroVector,FQuat::Identity,0.,1.,.9,.5);
    Throw(B,Id,Foot,{{R,.71*R,Dark},{0,.22*R,Lit(Dark,.6)}},Sides,V::ZeroVector,FQuat::Identity,First,1.,.15);
}
// Honey glows through the glass, under a cloth tied over the rim.
static void Honeypot(FNightBuild& B,int Id,V Foot,int Sides,int Drawn=0)
{
    const Paint Low=Lit(Nectar,.6),High=Lit(Nectar,1.15),Tuck=Lit(Linen,.8);
    if(!Drawn)
    {
        Throw(B,Id,Foot,{{9.4,0,Low},{11.4,17,High},{11.4,17,Tuck},{9.4,23.4,Linen},{0,25.4,Linen}},Sides,V::ZeroVector,FQuat::Identity,0.,1.,.5,.5);
        return;
    }
    const double Arc=double(Drawn)/Sides,First=-.5*Arc;
    Throw(B,Id,Foot,{{9.4,0,Low},{11.4,17,High},{11.4,17,Tuck},{9.4,23.4,Linen}},Drawn,V::ZeroVector,FQuat::Identity,First,Arc,.5);
    Disc(B,Id,Foot+V(0,0,23.4),9.4,Linen,Sides,FQuat::Identity,First,.45);
}
// A carpet rolled along local Y, in twelfths of a round. Only Drawn of them are
// laid, from the First one on, as the ground and the other rolls hide the rest.
// The ends show how it was wound: each turn lies off the middle of the last. They
// are soft, so no light breaks hard at their edges.
static void Roll(FNightBuild& B,int Id,V Heart,double R,double Half,Paint Pile,int First,int Drawn)
{
    constexpr int Steps=12;
    const Paint Edge=Lit(Linen,.9),Nap=Lit(Pile,1.15);
    Throw(B,Id,Heart,{{R,-Half,Edge},{R,-.8*Half,Linen},{R,-.8*Half,Nap},{R,.8*Half,Nap},{R,.8*Half,Linen},{R,Half,Edge}},Drawn,V::ZeroVector,
          FQuat(V::ForwardVector,-Quarter),(First+.5)/Steps,double(Drawn)/Steps,.5);
    for(int S:{-1,1})
    {
        const FQuat Out(V::ForwardVector,-S*Quarter);
        const V End=Heart+V(0,S*Half,0);
        Disc(B,Id,End,R,Lit(Pile,.9),Steps,Out,.5/Steps,.5);
        Disc(B,Id,End+V(.1*R,.5*S,-.06*R),.66*R,Linen,8,Out,0.,.45);
        Disc(B,Id,End+V(-.03*R,S,.04*R),.4*R,Nap,6,Out,0.,.45);
    }
}
// Border, field and medallions, each a little prouder than the one before. A
// carpet that hangs shows its pattern on both faces.
static void Rug(FNightBuild& B,int Id,V Center,double Long,double Wide,Paint Field,Paint Border,bool Hung=false,FQuat Q=FQuat::Identity)
{
    const int Back=Hung?0:Under,Flat=East|West|Ends|Back;
    Slab(B,Id,Center,V(Long,Wide,1.1),Border,Back,Q);
    Slab(B,Id,Center,V(Long-10.,Wide-10.,1.8),Field,Flat,Q);
    const double Size=FMath::Min(Long*.47,Wide-14.)*.7071;
    const FQuat Skew=Q*FQuat(V::UpVector,Quarter*.5);
    for(int S:{-1,1})
    {
        const V Eye=Center+Q.RotateVector(V(S*Long*.46,0,0));
        Slab(B,Id,Eye,V(Size,Size,2.5),Border,Flat,Skew);
        Slab(B,Id,Eye,V(Size*.5,Size*.5,3.2),Field,Flat,Skew);
    }
}
// Straw stands on its cut ends, is drawn in by the tie and opens again into
// the ears. The top of it is gold in the sun. Front is the way it looks, in
// radians. The third of a sheaf that leans on the others is left out below.
static void Sheaf(FNightBuild& B,int Id,V Foot,double Tall,double R,V Sway,FQuat Tilt,Paint Tie,double Front)
{
    constexpr int Sides=12,Drawn=8;
    constexpr double Arc=double(Drawn)/Sides;
    const double First=Front/Tau-.5*Arc;
    const Paint Sunlit=Lit(Straw,1.25);
    auto Bend=[&](double Up){return Sway*FMath::Square(Up/Tall);};
    Sleeve(B,Id,Foot,0,.5*Tall,R,.46*R,Stubble,Straw,Drawn,Bend(.5*Tall),Tilt,First,Arc);
    // The tie is a twist of cloth. It has no fibres to keep, so it is lit as a round one.
    Throw(B,Id,Foot,{{.5*R,.5*Tall,Tie},{.5*R,.58*Tall,Lit(Tie,1.3)}},Drawn,Bend(.58*Tall),Tilt,First,Arc,.7);
    Sleeve(B,Id,Foot,.58*Tall,.9*Tall,.46*R,.94*R,Stubble,Sunlit,Drawn,Bend(.9*Tall),Tilt,First,Arc);
    Sleeve(B,Id,Foot,.9*Tall,Tall,.94*R,0,Straw,Stubble,Sides,Bend(Tall),Tilt,First);
    auto Ear=[&](double Out,double A,double Up)
    {
        return B.At(Foot+Tilt.RotateVector(V(Out*cos(A),Out*sin(A),Up))+Bend(Up));
    };
    for(int J=0;J<6;++J)
    {
        const double A=Front+(J-2.5)*.8;
        Dag(B.Art(Id),Ear(.74*R,A-.34,.92*Tall),Ear(.74*R,A+.34,.92*Tall),Ear(1.15*R,A,(J%2?1.13:1.17)*Tall),Straw,Sunlit);
    }
}

enum class EWares : uint8 {Silks,Pots,Spice,Honey};

struct FCamp
{
    FNightLandscape& Site;
    const V Origin;
    const double Yaw,Side;
    const Paint Silk,Coat,Glaze,Pop;
    FRandomStream Plan,Brush,Whim;

    FCamp(FNightLandscape& In,V Foot,double Angle,double Mirror,const FDyes& Dyes,int32 Seed)
        :Site(In),Origin(Foot),Yaw(Angle),Side(Mirror),Silk(Dyes.Silk,.7f),Coat(Dyes.Coat,.64f),
         Glaze(Dyes.Glaze,.66f),Pop(Dyes.Pop,.66f),Plan(Seed),Brush(Seed^0x35c1b),Whim(Seed^0x5bd1e995){}

    // Side mirrors the plan across the lane. Each prop faces its local +X,
    // so -Quarter looks at the lane from +Y and Quarter looks from -Y.
    FNightBuild Spot(double X,double Y,double Turn)
    {
        const double Along=Plan.FRandRange(-9.f,9.f);
        const double Across=Plan.FRandRange(-9.f,9.f);
        const double Skew=Plan.FRandRange(-.05f,.05f);
        const V Foot=FNightBuild(Site,Origin,Yaw).At(V(X+Along,(Y+Across)*Side,0));
        return FNightBuild(Site,Foot,Yaw+(Turn+Skew)*Side);
    }

    // Travelling shop on two tall wheels, with a stand under the heavy end.
    // The parked shafts are tipped up and hold the lamp. Returns the roof.
    int Caravan(FNightBuild B)
    {
        const int Cab=B.Panel(Part::Timber),Roof=B.Panel(Part::Roof);
        B.Block(Cab,V(0,0,112),V(64,142,78));
        B.Block(Cab,V(0,-44,62),V(82,52,68));
        B.Block(Roof,V(0,0,219),V(72,156,30));
        B.RestOn(Roof,Cab);
        Slab(B,Cab,V(0,0,112),V(64,142,78),Coat,Lids);
        Planed(B,Cab,V(0,0,38),V(69,147,6),Timber,2.4);
        Slab(B,Cab,V(0,0,185.5),V(71.5,149,5.5),Brass,Above);
        Slab(B,Cab,V(0,118,14),V(6,6,22),Dark,Lids);
        for(int S:{-1,1})
        {
            const int Inner=S>0?West:East;
            for(int E:{-1,1})Slab(B,Cab,V(65*S,137*E,112),V(5,7,70),Timber,Inner|Lids);
            Casement(B,Cab,V(64*S,64,140),V(4,46,30),FQuat(V::UpVector,S>0?0.:UE_DOUBLE_PI));
            Slab(B,Cab,V(68*S,64,140),V(2.5,3,31),Timber,Inner|Lids);
            Slab(B,Cab,V(68*S,64,173),V(6,52,4),Timber,Inner);
            Wheel(B,Cab,V(74*S,-44,69),70,FQuat(V::RightVector,S*Quarter),Pop,20);
            Beam(B,Cab,V(36*S,-138,48),V(30*S,-186,238),4,3,Timber,West);
        }
        Slab(B,Cab,V(77,68,106),V(14,50,3),Timber,West);
        Jar(B,Cab,V(78,38,108.5),10,28,Fired(Glaze),Linen,7,5);
        Slab(B,Cab,V(77,84,113.5),V(10,16,4.5),Woven(Silk),West|Under);
        Slab(B,Cab,V(76,85,121),V(9,14,3),Woven(Linen),West|Under);
        // Lamp on the shafts at one end, the owner's door and step at the other.
        Slab(B,Cab,V(0,-181,216),V(38,3,3),Brass,0);
        Lantern(B,Cab,V(0,-181,213),15);
        Slab(B,Cab,V(0,143,103),V(27,2,57),Glaze,South|Under);
        Casement(B,Cab,V(0,145,136),V(2.4,16,17),FQuat(V::UpVector,Quarter));
        Planed(B,Cab,V(0,160,36),V(24,15,4),Timber,1.6);

        Slab(B,Roof,V(0,0,189),V(83,157,3),Timber,Above);
        Slab(B,Roof,V(0,0,254),V(3.5,162,3.5),Brass,Under);
        // One round vault of striped silk, with a bent board under either gable.
        constexpr int Bows=10;
        auto Vault=[](double Along,double T,double In)
        {
            const double A=T*UE_DOUBLE_PI;
            return V((84.-In)*cos(A),Along,188.+(64.-In)*sin(A));
        };
        Drape(B,Roof,5,Bows,Silk,Linen,false,[&](double U,double T){return Vault(158.-316.*U,T,0.);});
        auto& M=B.Art(Roof);
        for(int S:{-1,1})
        {
            const V Out=B.Heading.RotateVector(V(0,S,0));
            const int K=M.P.Num();
            M.Vertex(B.At(V(0,150*S,188)),Out,Lit(Linen,.8));
            for(int J=0;J<=Bows;++J)
            {
                M.Vertex(B.At(Vault(150*S,double(J)/Bows,2)),Out,Linen);
                if(J)M.Tri(K,S>0?K+J:K+J+1,S>0?K+J+1:K+J);
            }
            for(int J=0;J<Bows;++J)
            {
                const double T=double(J)/Bows,N=(J+1.)/Bows;
                const V Rim=B.At(Vault(158*S,T,0)),Next=B.At(Vault(158*S,N,0)),Low=B.At(Vault(158*S,T,8)),Far=B.At(Vault(158*S,N,8));
                if(S>0)M.Quad(Rim,Low,Far,Next,Timber);
                else M.Quad(Low,Rim,Next,Far,Timber);
            }
            Throw(B,Roof,V(0,151*S,214),{{19,0,Brass},{0,4.5,Lit(Brass,1.3)}},10,V::ZeroVector,FQuat(V::ForwardVector,-S*Quarter),0.,1.,.6);
        }
        return Roof;
    }

    // Dune yacht: planked hull, two wheels, a prow stand and a lugsail.
    void Sloop(FNightBuild B)
    {
        // The bow turns fastest, so the frames stand closer there.
        struct FRib {double Y,Half,Keel,Rail;};
        static constexpr FRib Ribs[]={{-150,54,52,156},{-66,72,42,142},{28,72,40,140},{112,50,52,154},{150,29.4,69,167.4},{182,4,96,184}};
        constexpr int Bays=5;
        const int Hull=B.Panel(Part::Timber),Rig=B.Panel(Part::Roof);
        B.Block(Hull,V(0,2,94),V(66,146,50));
        B.Block(Hull,V(0,-26,58),V(86,46,64));
        B.Block(Rig,V(18,-18,322),V(10,92,108));
        B.RestOn(Rig,Hull);
        auto& M=B.Art(Hull);
        auto Plank=[&](int J,double H,int S)
        {
            const FRib& R=Ribs[J];
            return B.At(V(S*R.Half*FMath::Min(1.,.5+.8*H),R.Y,FMath::Lerp(R.Keel,R.Rail,H)));
        };
        // The planks run in one sweep from the stern to the stem. The light on
        // them belongs to the hull and not to its frames.
        auto Bilge=[&](int J,double H,int S)
        {
            const V Along=Plank(FMath::Min(J+1,Bays),H,S)-Plank(FMath::Max(J-1,0),H,S);
            const V Up=Plank(J,FMath::Min(1.,H+.25),S)-Plank(J,FMath::Max(0.,H-.25),S);
            return (Along^Up).GetSafeNormal()*S;
        };
        constexpr double Levels[]={0.,.55,.91,1.};
        const Paint Tones[]={Dark,Coat,Brass};
        for(int L=0;L<3;++L)
        {
            const double Lo=Levels[L],Hi=Levels[L+1];
            const Paint Low=Lit(Tones[L],.85),High=Lit(Tones[L],1.3);
            Fade(M,Plank(0,Lo,-1),Plank(0,Lo,1),Plank(0,Hi,1),Plank(0,Hi,-1),Low,High);
            for(int J=0;J<Bays;++J)for(int S:{-1,1})
            {
                const int K=M.P.Num();
                for(int I=0;I<4;++I)
                {
                    const int Rib=J+((I==1 || I==2)==(S>0)?1:0);
                    const double H=I>1?Hi:Lo;
                    M.Vertex(Plank(Rib,H,S),Bilge(Rib,H,S),I>1?High:Low);
                }
                M.Tri(K,K+2,K+1);
                M.Tri(K,K+3,K+2);
            }
        }
        for(int J=0;J<Bays;++J)M.Quad(Plank(J,.84,1),Plank(J+1,.84,1),Plank(J+1,.84,-1),Plank(J,.84,-1),Willow);
        // The squared axle runs right through the hull into both hubs.
        Beam(B,Hull,V(-76,-26,63),V(76,-26,63),4.4,4.4,Dark,East|West|Under);
        for(int S:{-1,1})Wheel(B,Hull,V(81*S,-26,63),64,FQuat(V::RightVector,S*Quarter),Pop);
        Slab(B,Hull,V(0,126,28),V(6,6,36),Dark,Lids);
        // The brass stem closes the bow and carries the lamp spar.
        Beam(B,Hull,V(0,183,90),V(0,186,194),6,5,Brass,West);
        Roll(B,Hull,V(-24,-46,144.5),19,66,Woven(Glaze),4,9);
        Planed(B,Hull,V(27,-70,143),V(22,34,19),Pop,3.6);
        Slab(B,Hull,V(27,-70,143),V(22.8,6,19.8),Brass,Under);
        Beam(B,Hull,V(0,172,172),V(0,218,214),3,3,Timber,West);
        Lantern(B,Hull,V(0,216,212),14);

        Pole(B,Rig,V(0,30,118),V(0,30,466),6.4,5,Timber,6);
        auto Sail=[](double U,double T)
        {
            return V(9.+26.*sin(T*UE_DOUBLE_PI)*(1.-.3*U),84.-14.*U-T*(206.-60.*U),214.+U*(196.+44.*T));
        };
        Drape(B,Rig,5,3,Silk,Linen,true,Sail);
        // The yards taper and the masthead is a turned knob.
        Pole(B,Rig,Sail(0.,-.03),Sail(0.,1.03),4.4,2.8,Timber,5);
        Pole(B,Rig,Sail(1.,-.04),Sail(1.,1.04),4.4,2.8,Brass,5);
        Knob(B,Rig,V(0,30,462),7);
        Dag(B.Art(Rig),B.At(V(0,30,462)),B.At(V(0,30,438)),B.At(V(0,30,447)+Downwind(B)*78.),Pop);
    }

    // Cloth from a host to two planted poles. Negative sag arches it, and
    // the pointed hem follows the edge that the customer sees first.
    void Wing(FNightBuild B,int Host,double Near,double Far,double Low,double High,double Wide,double Sag)
    {
        const int Id=B.Panel(Part::Roof);
        const double Run=Far-Near,Rise=High-Low,Post=Far-10.*FMath::Sign(Run);
        B.RestOn(Id,Host);
        B.Block(Id,V((Near+Far)*.5,0,(Low+High)*.5-Sag*.6),V(FMath::Sqrt(Run*Run+Rise*Rise)*.5,Wide,8),
                FQuat(V::RightVector,-atan(Rise/Run)));
        for(int S:{-1,1})
        {
            const V Foot(Post,S*(Wide-9.),-6),Top(Post,S*(Wide-9.),High+9.);
            B.Block(Id,(Foot+Top)*.5,V(6,6,(High+15.)*.5));
            Pole(B,Id,Foot,Top,5.2,4,Timber,6);
            Knob(B,Id,Top,5.6);
        }
        auto Cloth=[&](double U,double T)
        {
            return V(Near+Run*T,Wide*(2.*U-1.),Low+Rise*T-4.*Sag*T*(1.-T));
        };
        Drape(B,Id,7,Sag<0.?5:4,Silk,Linen,true,Cloth);
        Pole(B,Id,Cloth(-.02,1.),Cloth(1.02,1.),2.8,2.8,Timber,4);
        const double Lip=Sag<0.?0.:1.;
        for(int J=0;J<7;++J)
        {
            const Paint Dye=J%2?Linen:Silk;
            Dag(B.Art(Id),B.At(Cloth(J/7.,Lip)),B.At(Cloth((J+1)/7.,Lip)),
                B.At(Cloth((J+.5)/7.,Lip)-V(0,0,20)),Dye,Lit(Dye,1.25));
        }
    }

    // Ten ribs carry the silk down from the crown in one long sweep that flares
    // at the rim. Between them it is cut straight across and sags a little, and
    // then it is drawn up, so the hem is a row of shallow arches. A pointed
    // valance hangs plumb from each of them, and a brass drop weighs down the end
    // of every rib.
    void Parasol(FNightBuild B)
    {
        const int Id=B.Panel(Part::Roof);
        constexpr double Reach=168.,Crown=336.,Brim=268.;
        constexpr int Ribs=10;
        B.Block(Id,V(0,0,166),V(8,8,172));
        B.Block(Id,V(0,0,290),V(118,118,13));
        Pole(B,Id,V(0,0,-6),V(0,0,334),6.6,5,Timber,6);
        // A ballast stone with a worn shoulder, and a turned finial.
        Throw(B,Id,V::ZeroVector,{{26,-5,Lit(Dark,.8)},{22,14.6,Lit(Dark,1.5)},{0,24,Dark}},7,V::ZeroVector,FQuat::Identity,0.,1.,0.,.5);
        Knob(B,Id,V(0,0,333),10);
        // How far the cloth lies below its ribs halfway between two of them. At the hem it is
        // above them.
        auto Sag=[](double Out){return 3.-7.*FMath::SmoothStep(.55,1.,Out);};
        // Out runs from the crown to the rim. Bay is 0 on a rib and 1 halfway to
        // the next one. The steep start and the flat end make the sweep.
        auto Silhouette=[&](double Out,double A,double Bay)
        {
            const double R=Reach*Out*(1.-.05*Bay);
            return V(R*cos(A),R*sin(A),Brim+(Crown-Brim)*FMath::Pow(FMath::Max(0.,1.-Out),1.45)-Bay*Sag(Out));
        };
        // Where one bay is pinned: how far out, on which of its ribs or between them, and how
        // far under the sweep. The lining meets the silk in the hem and hangs well clear of the
        // sag above it. Each triangle has two low corners from left to right and then a high one.
        struct FPin {double Out;int Rib;double Drop;};
        static constexpr FPin Cloth[]={{0,0,0},{.55,-1,0},{.55,0,0},{.55,1,0},{1,-1,0},{1,0,0},{1,1,0}};
        static constexpr FPin Lining[]={{0,0,2.5},{.52,-1,9},{.52,1,9},{1,-1,0},{1,0,0},{1,1,0}};
        static constexpr int Gores[][3]={{1,2,0},{2,3,0},{4,5,2},{4,2,1},{5,6,2},{6,3,2}},Linings[][3]={{1,2,0},{3,4,1},{4,2,1},{4,5,2}};
        auto& M=B.Art(Id);
        for(int J=0;J<Ribs;++J)
        {
            const double A=J*Tau/Ribs,Half=Tau/(2.*Ribs);
            const Paint Dye=J%2?Linen:Silk;
            for(double Face:{1.,-1.})
            {
                const int K=M.P.Num();
                auto Mark=[&](const FPin& Pin)
                {
                    const double Out=Pin.Out,Bay=Out>0.?1.-FMath::Abs(Pin.Rib):0.,Turn=A+Half*(1+Pin.Rib);
                    const V Rise=Silhouette(Out-.04,Turn,Bay)-Silhouette(Out+.04,Turn,Bay);
                    // The cloth is taut on a rib and slack between two, which turns the light. So it
                    // climbs to its ribs from the hollow and falls to them from the arch.
                    const double Pull=2.*Sag(Out)/(Reach*FMath::Max(Out,.1)*sin(Half));
                    const V Round=V(-sin(Turn),cos(Turn),0)+V(.22*cos(Turn),.22*sin(Turn),Pull)*Pin.Rib;
                    Paint Tone=Lit(Dye,Out>0.?(1.12-.3*(1.-Out))*(1.-.1*Bay):.8);
                    if(Face<0.)Tone.Color.A+=.05f;
                    M.Vertex(B.At(Silhouette(Out,Turn,Bay)-V(0,0,Pin.Drop)),B.Heading.RotateVector((Round^Rise).GetSafeNormal()*Face),Tone);
                };
                if(Face>0.)
                {
                    for(const FPin& Pin:Cloth)Mark(Pin);
                    for(const int (&Cell)[3]:Gores)M.Tri(K+Cell[0],K+Cell[2],K+Cell[1]);
                }
                else
                {
                    for(const FPin& Pin:Lining)Mark(Pin);
                    for(const int (&Cell)[3]:Linings)M.Tri(K+Cell[0],K+Cell[1],K+Cell[2]);
                }
            }
            // The valance is sewn on in the shade of the hem and is palest at its point.
            const V Left=B.At(Silhouette(1.,A,0.)),Right=B.At(Silhouette(1.,A+2.*Half,0.)),Middle=B.At(Silhouette(1.,A+Half,1.));
            const V Tip=B.At(V(.95*Reach*cos(A+Half),.95*Reach*sin(A+Half),Brim-20.));
            Dag(M,Left,Middle,Tip,Lit(Dye,.84),Lit(Dye,1.25));
            Dag(M,Middle,Right,Tip,Lit(Dye,.84),Lit(Dye,1.25));
            auto Drop=[&](double Across,double Up){return B.At(V((Reach+1.)*cos(A)-Across*sin(A),(Reach+1.)*sin(A)+Across*cos(A),Brim+Up));};
            Dag(M,Drop(3.2,2.),Drop(-3.2,2.),Drop(0.,-14.),Lit(Brass,.8),Lit(Brass,1.3));
        }
    }

    // A brass balance. The loaded pan really does hang lower.
    void Balance(FNightBuild& B,int Id)
    {
        B.Block(Id,V(0,0,160),V(7,7,72));
        Pole(B,Id,V(0,0,92),V(0,0,234),5.4,3.6,Brass,7);
        Knob(B,Id,V(0,0,233),7.6);
        const V Arms[]={V(0,-84,210),V(0,84,236)};
        Beam(B,Id,Arms[0],Arms[1],3.2,4.5,Brass);
        for(const V& Arm:Arms)
        {
            const V Pan=Arm-V(0,0,78);
            for(int S:{-1,1})Pole(B,Id,Arm,Pan+V(0,27*S,0),1,1,Dark,3);
            Throw(B,Id,Pan,{{0,-9,Lit(Brass,.6)},{20,-6.6,Brass},{29,0,Lit(Brass,1.35)},{29,0,Lit(Brass,1.1)},{0,-5,Lit(Brass,.75)}},10,
                  V::ZeroVector,FQuat::Identity,0.,1.,.6,.5);
        }
        const Paint Spice=Woven(Pop);
        Throw(B,Id,Arms[0]-V(0,0,81),{{24,0,Lit(Spice,.75)},{14,15,Spice},{0,27,Lit(Spice,1.3)}},10,V::ZeroVector,FQuat::Identity,0.,1.,.2,.5);
        Throw(B,Id,Arms[1]-V(0,0,82),{{8.6,0,Dark},{9.2,10.4,Lit(Dark,1.7)},{0,14.6,Lit(Dark,1.3)}},9,V::ZeroVector,FQuat::Identity,0.,1.,.5,.5);
    }

    // Waist-high trading table, closed to the ground so it is honest cover. If it
    // sells honey, Sides is what each of its five pots has, at 5 triangles apiece.
    int Counter(FNightBuild B,EWares Wares,int Sides=8)
    {
        const int Id=B.Panel(Part::Timber);
        B.Block(Id,V(0,0,43),V(32,102,49));
        Slab(B,Id,V(0,0,43),V(32,102,49),Coat,Lids);
        Planed(B,Id,V(0,0,93),V(37,107,3.5),Timber,2);
        if(Wares==EWares::Honey)
        {
            // A comb crest on a linen board, three cells under two. Every cell
            // is a splayed wax rim around a drop of honey.
            const FQuat Out(V::RightVector,Quarter);
            Slab(B,Id,V(33,0,49.5),V(1.6,48,40.5),Linen,West|Lids);
            for(int J=0;J<5;++J)
            {
                const V Cell(34.6,J<3?26*J-26:26*J-91,J<3?34.:56.5);
                Throw(B,Id,Cell,{{14.6,0,Timber},{11.5,2.6,Lit(Timber,1.7)},{11.5,2.6,Nectar},{0,1.2,Lit(Nectar,1.3)}},6,V::ZeroVector,Out,0.,1.,.25);
                Honeypot(B,Id,V(-4,35*J-70,96.5),Sides);
            }
            return Id;
        }
        // Three cloths come down from under the top.
        for(int J=-1;J<=1;++J)Slab(B,Id,V(33,66*J,49),V(1.6,20,41),Woven(J?Silk:Linen),West|Lids);
        if(Wares==EWares::Silks)
        {
            // Folded bolts. The fold itself is round, and it looks at the lane.
            const Paint Bolts[]={Silk,Linen,Pop,Glaze,Linen};
            for(int J=0;J<5;++J)
            {
                const bool Tall=J<3;
                const FQuat Turn(V::UpVector,Brush.FRandRange(-.16f,.16f));
                const V Heart(-4,Tall?-52:20,101+9.2*(Tall?J:J-3));
                const Paint Dye=Woven(Bolts[J]);
                Slab(B,Id,Heart,V(21,27,4.4),Dye,East|Under|(J==2 || J==4?0:Above),Turn);
                Throw(B,Id,Heart+Turn.RotateVector(V(21,0,0)),{{4.4,-27,Dye},{4.4,27,Lit(Dye,1.25)}},3,V::ZeroVector,
                      Turn*FQuat(V::ForwardVector,-Quarter),-.25,.5);
            }
        }
        else if(Wares==EWares::Pots)
        {
            Jar(B,Id,V(-4,-62,96),15,44,Fired(Glaze),Linen,8);
            Jar(B,Id,V(5,-24,96),11,30,Fired(Pop),Linen,7);
            Bowl(B,Id,V(0,46,96.5),21,Fired(Glaze),8);
        }
        else Balance(B,Id);
        return Id;
    }

    // Stacked carpets held by two battens. Spread leaves the front one half
    // unrolled, flat on the ground.
    void Rolls(FNightBuild B,bool Spread)
    {
        const int Id=B.Panel(Part::Prop);
        B.Block(Id,V(0,0,21),V(53,106,27));
        B.Block(Id,V(0,0,67),V(26,104,24.5));
        const Paint Piles[]={Coat,Pop,Silk};
        for(int J=0;J<3;++J)
        {
            // The top roll beds down into the hollow between the lower two. Each
            // shows from where it leaves its neighbour round to the ground.
            const double Slide=Brush.FRandRange(-7.f,7.f);
            Roll(B,Id,J<2?V(J?27:-27,Slide,24):V(0,Slide,65.5),26,106,Woven(Piles[J]),J==0?3:J==1?8:4,J<2?6:9);
        }
        for(int S:{-1,1})Slab(B,Id,V(60*S,0,5),V(7,60,8),Timber,Under|(S>0?West:East));
        if(Spread)Rug(B,Id,V(112,0,.7),84,72,Woven(Pop),Woven(Linen),false,FQuat(V::UpVector,Quarter));
    }

    // Two carpets over a rail: a tall sight break on sled feet.
    void Rack(FNightBuild B)
    {
        const int Id=B.Panel(Part::Timber);
        B.Block(Id,V(0,0,112),V(10,150,118));
        Pole(B,Id,V(0,-160,226),V(0,160,226),5,5,Brass,6);
        for(int S:{-1,1})
        {
            const double Drop=S>0?90.:101.,Half=S>0?58.:64.;
            const Paint Field=Woven(S>0?Silk:Pop),Border=Woven(S>0?Linen:Coat);
            Knob(B,Id,V(0,160*S,226),6.4,FQuat(V::ForwardVector,-S*Quarter));
            Slab(B,Id,V(0,147*S,110),V(6,6,118),Timber,Under);
            Slab(B,Id,V(0,147*S,3),V(38,7,6),Dark,Under);
            // The carpet swells over the rail and ends in a row of tassels.
            Rug(B,Id,V(0,70*S,226.-Drop),Drop,Half,Field,Border,true,FQuat(V::RightVector,-Quarter));
            Fold(B,Id,V(0,70*S,226),Half,{{3.4,-19},{8,-5},{6.4,4.6},{0,8.2},{-6.4,4.6},{-8,-5},{-3.4,-19}},Border,Lit(Border,1.3));
            for(int J=0;J<6;++J)
            {
                const double Y=70.*S-Half+3.,Step=(Half-3.)/3.,Z=227.-2.*Drop;
                Dag(B.Art(Id),B.At(V(0,Y+J*Step,Z)),B.At(V(0,Y+(J+1)*Step,Z)),B.At(V(0,Y+(J+.5)*Step,Z-12.)),Linen,Lit(Linen,.75));
            }
        }
    }

    // Folded carpets low enough to step onto, laid for tea.
    void Dais(FNightBuild B)
    {
        const int Id=B.Panel(Part::Prop);
        B.Block(Id,V(0,0,13),V(90,82,19));
        Planed(B,Id,V(0,0,8),V(92,84,14),Woven(Coat),3.4);
        Planed(B,Id,V(3,-4,25),V(86,78,4),Woven(Linen),2.2);
        Rug(B,Id,V(0,0,30),84,74,Woven(Pop),Woven(Silk));
        for(int J=0;J<3;++J)
        {
            // Plump cushions, sat in at the middle.
            const double A=.7+J*2.1;
            const Paint Dye=Woven(J==1?Linen:Silk);
            Throw(B,Id,V(60.*cos(A),56.*sin(A),32),{{15,0,Lit(Dye,.6)},{21,6.4,Dye},{17.6,13.6,Lit(Dye,1.25)},{9,16.4,Lit(Dye,1.1)},{0,15,Lit(Dye,.85)}},13,
                  V::ZeroVector,FQuat::Identity,0.,1.,.3,.5);
        }
        Jar(B,Id,V(24,2,32),12,34,Brass,Dark,10);
    }

    // Sides is what the tallest jar has, and a camp gives what it can spare. The
    // other two are smaller and need fewer.
    void Jars(FNightBuild B,int Sides)
    {
        const int Id=B.Panel(Part::Prop);
        B.Block(Id,V(0,-32,50),V(28,28,56));
        B.Block(Id,V(10,36,32),V(23,23,38));
        Jar(B,Id,V(0,-32,-2),35,108,Fired(Glaze),Linen,Sides);
        Jar(B,Id,V(10,36,-2),28,72,Fired(Coat),Brass,Sides-1);
        Jar(B,Id,V(50,0,-2),17,44,Fired(Pop),Linen,Sides-3);
    }

    void Baskets(FNightBuild B,int Sides)
    {
        const int Id=B.Panel(Part::Prop);
        B.Block(Id,V(0,0,21),V(56,92,27));
        static constexpr uint32 Spice[]={0xf1ae26,0xc93c29,0x5557a8,0x8e2e50,0x6d9145};
        const int First=Brush.RandRange(0,4);
        for(int J=0;J<5;++J)
        {
            const Paint Heap(Spice[(First+J)%5],.95f);
            const double Peak=Brush.FRandRange(60.f,76.f);
            // Plaited walls flare into a thick rim, and the spice is poured to a point.
            const V Seat(J%2?30:-30,35*J-70,-3);
            const int Weave=B.Art(Id).P.Num();
            Throw(B,Id,Seat,{{25,0,Lit(Wattle,.8)},{33.4,32,Willow},{35.8,41,Lit(Willow,1.3)}},Sides,V::ZeroVector,FQuat::Identity,0.,1.,.8);
            Plait(B,Id,Weave,Sides);
            Throw(B,Id,Seat,{{35,40.4,Lit(Heap,.75)},{0,Peak,Lit(Heap,1.25)}},Sides);
        }
    }
    void Goods(FNightBuild B,int Sides)
    {
        if(Plan.FRand()<.5f)Jars(B,Sides);
        else Baskets(B,Sides+1);
    }

    // Beehive kiln with a glazed belt, a lit mouth and split logs beside it.
    void Kiln(FNightBuild B)
    {
        const int Id=B.Panel(Part::Masonry);
        B.Block(Id,V(9,0,60),V(74,68,66));
        B.Block(Id,V(4,119,10),V(34,25,17));
        const Paint Tile=Fired(Glaze),Soot=Lit(Wattle,.7);
        // The porch stands before two of the sixteen sides, so the foot and the
        // belt leave them out.
        constexpr int Sides=16,Drawn=14;
        Throw(B,Id,V::ZeroVector,{{82,-6,Lit(Clay,.7)},{84,31,Clay},{84,31,Tile},{82.6,43,Lit(Tile,1.35)}},Drawn,V::ZeroVector,FQuat::Identity,
              .5*(Sides-Drawn)/Sides,double(Drawn)/Sides);
        Throw(B,Id,V::ZeroVector,{{82.6,43,Clay},{70,82,Clay},{43,116,Soot},{17,133,Clay}},Sides,V::ZeroVector,FQuat::Identity,0.,1.,0.,.5);
        Throw(B,Id,V::ZeroVector,{{18.4,128,Clay},{17,170,Lit(Clay,1.15)},{25,178,Lit(Tile,1.3)},{25,178,Dark},{0,173,Lit(Dark,.6)}},9,
              V::ZeroVector,FQuat::Identity,0.,1.,.6,.5);
        // The mouth glows from the back of a clay porch, under a stone lintel.
        Slab(B,Id,V(72,0,38),V(18,40,45),Clay,West|Under);
        const V Mouth[]={B.At(V(91,-25,7)),B.At(V(91,25,7)),B.At(V(91,25,61)),B.At(V(91,-25,61))};
        Fade(B.Art(Id),Mouth[0],Mouth[1],Mouth[2],Mouth[3],Lit(Ember,1.2),Lit(Ember,.6));
        Slab(B,Id,V(90,0,68),V(4,34,6),Dark,West);
        Slab(B,Id,V(100,0,1),V(20,44,6),Dark,West|Under);
        for(int J=0;J<5;++J)
            Billet(B,Id,V(4,102+17*(J%3)+8*(J/3),6+14*(J/3)),V(7.5,34,7),Peeled(J%2?Willow:Wattle),FQuat(V::UpVector,Quarter));
    }

    // Open-fronted stand: a potter's drying shelf or a thatched bee house.
    void Shelter(FNightBuild B,bool Bees)
    {
        const int Frame=B.Panel(Part::Timber),Roof=B.Panel(Part::Roof);
        B.Block(Frame,V(4,0,21),V(34,136,27));
        B.Block(Frame,V(-36,0,111),V(6,142,117));
        Planed(B,Frame,V(4,0,21),V(34,136,27),Timber,3);
        Slab(B,Frame,V(-36,0,111),V(6,142,117),Coat,Lids);
        Slab(B,Frame,V(-12,0,132),V(20,136,3.5),Willow,West|Under);
        for(int S:{-1,1})Slab(B,Frame,V(33,139*S,119),V(5,5,127),Dark,Lids);
        // Everything on the shelves stands close to the back wall. What faces the
        // wall is left out, but no more of it than shows from the open ends.
        for(int J=-1;J<=1;++J)
        {
            const V Seat(4,88*J,48);
            if(!Bees)
            {
                Jar(B,Frame,Seat,22+3*J,66+9*J,Fired(J?Glaze:Pop),Linen,9,7);
                continue;
            }
            // A skep of coiled straw, with the light on its shoulder.
            constexpr double Arc=11./14.;
            Throw(B,Frame,Seat,{{25,0,Lit(Stubble,.8)},{29,15,Straw},{25.6,32,Stubble},{14,46,Lit(Straw,1.3)},{0,52,Stubble}},11,
                  V::ZeroVector,FQuat::Identity,-.5*Arc,Arc,.4);
            Slab(B,Frame,Seat+V(26,0,7),V(4,6,5),Dark,West|Under);
        }
        for(int J=0;J<4;++J)
        {
            const V Seat(-12,66*J-99,135.5);
            if(Bees)Honeypot(B,Frame,Seat,9,7);
            else Bowl(B,Frame,Seat,17,Fired(J%2?Glaze:Coat),9,7);
        }

        const double Pitch=atan(.25);
        B.RestOn(Roof,Frame);
        B.Block(Roof,V(8,0,245),V(70,155,7),FQuat(V::RightVector,-Pitch));
        auto Cloth=[](double U,double T){return V(136.*T-60.,156.*(2.*U-1.),228.+34.*T+28.*T*(1.-T));};
        if(Bees)
        {
            Slab(B,Roof,V(8,0,243),V(69,152,4),Timber,Above,FQuat(V::RightVector,-Pitch));
            // Each course lies flatter than the rafters and laps the one below.
            // Both of its butts are trimmed round.
            const FQuat Lay(V::RightVector,.07-Pitch);
            for(int J=0;J<3;++J)
            {
                const V Bed(46*J-38,0,238.5+11.5*J);
                const Paint Reed=J%2?Stubble:Straw,Butt=Lit(Reed,.8);
                Slab(B,Roof,Bed,V(23,157,6),Reed,East|West|Under,Lay);
                Fold(B,Roof,Bed,157,{{23,-6},{26.8,-1},{23,6}},Butt,Reed,Lay);
                Fold(B,Roof,Bed,157,{{-23,6},{-26.8,-1},{-23,-6}},Butt,Reed,Lay);
            }
            Pole(B,Roof,V(79,-158,267),V(79,158,267),6,6,Willow,6);
        }
        else
        {
            // Rafters bear on the back wall and the posts. The silk is lashed
            // at both ends and lifts a little between them.
            for(int S:{-1,1})Beam(B,Roof,V(-58,142*S,222),V(75,142*S,257),3.5,4,Timber,West);
            Drape(B,Roof,7,2,Silk,Linen,true,Cloth);
            Pole(B,Roof,Cloth(-.01,1.),Cloth(1.01,1.),3,3,Timber,4);
        }
        const int Points=Bees?9:7;
        for(int J=0;J<Points;++J)
        {
            auto Eave=[&](double U){return B.At(Cloth(U/Points,1.)+(Bees?V(4,0,3):V::ZeroVector));};
            const V Tip=(Eave(J)+Eave(J+1))*.5-V(0,0,17);
            const Paint Dye=Bees?Straw:J%2?Linen:Silk;
            Dag(B.Art(Roof),Eave(J),Eave(J+1),Tip,Dye,Lit(Dye,1.25));
        }
    }

    void Stook(FNightBuild B)
    {
        const int Id=B.Panel(Part::Prop);
        const V Lean=Downwind(B);
        B.Block(Id,Lean*12.+V(0,0,64),V(46,46,70));
        const double First=Brush.FRandRange(0.f,2.f);
        for(int J=0;J<3;++J)
        {
            const double A=First+J*Tau/3.;
            const double Tall=Brush.FRandRange(138.f,158.f);
            Sheaf(B,Id,V(31.*cos(A),31.*sin(A),-4),Tall,36,Lean*(Tall*.32),FQuat(V(sin(A),-cos(A),0),.15),Woven(Silk),A);
        }
    }

    // The day's tool goes back on the weave: a rake, a scythe or a fork. Its head
    // leans above the willow, where it reads from the lane and from the air, but
    // stays under 130 and so below a standing shot, which leaves at 136. Lip is
    // how far out the strands of this bay hold the shaft. Paint only, no block.
    void Stow(FNightBuild& B,int Id,double Middle,double Lip)
    {
        const int Tool=Whim.RandRange(0,2);
        const double Lay=Whim.FRand()<.5f?-1.:1.;
        const double Slide=Whim.FRandRange(-5.f,5.f);
        const double Crown=Tool==0?122.:Tool==1?118.:104.;
        const V Foot(24,Middle+Slide-10*Lay,-4),Rise((Lip-24.)/103.8,17*Lay/103.8,1);
        const V Head=Foot+Rise*(Crown-Foot.Z);
        const FQuat Tilt=FQuat::FindBetweenNormals(V::UpVector,Rise.GetSafeNormal());
        Throw(B,Id,Foot,{{2.3,0,Lit(Straw,.7)},{1.9,(Head-Foot).Size(),Lit(Straw,1.2)}},4,V::ZeroVector,Tilt);
        auto& M=B.Art(Id);
        auto On=[&](double X,double Y,double Z){return B.At(Head+Tilt.RotateVector(V(X,Y,Z)));};
        if(Tool==0)
        {
            Slab(B,Id,Head,V(2.4,24,2.8),Coat,0,Tilt);
            for(int Peg:{-18,-6,6,18})Dag(M,On(-1,Peg-2,-1),On(-1,Peg+2,-1),On(-9.5,Peg,-8.5),Dark);
        }
        else if(Tool==1)
        {
            // The flat of the blade looks halfway up. It is dark along the
            // spine and bright where it was whetted.
            Slab(B,Id,Head,V(2.6,2.6,5),Coat,0,Tilt);
            auto Blade=[&](double Out,double Drop){return On(.66*Drop,-Lay*Out,-.75*Drop);};
            const V Heel=Blade(0,3.5),Spine=Blade(27,-6.5),Edge=Blade(25,2.5);
            Dag(M,Blade(0,-4.5),Spine,Heel,Dark,Steel);
            Dag(M,Heel,Edge,Spine,Steel,Dark);
            Dag(M,Edge,Blade(55,12),Spine,Steel,Dark);
        }
        else
        {
            Slab(B,Id,Head,V(2.2,11,2.2),Coat,0,Tilt);
            for(int J=-1;J<=1;++J)Dag(M,On(0,9*J-1.8,0),On(0,9*J+1.8,0),On(-7,11*J,22),Dark,Steel);
        }
    }

    // Woven willow on stakes. Solid to the eye and to a bullet.
    void Hurdle(FNightBuild B,double Half,bool Spare)
    {
        const int Id=B.Panel(Part::Timber);
        B.Block(Id,V(0,0,49),V(8,Half,55));
        // Stakes hewn to a point, and round bundles of rods between them, light on top.
        for(int J=-1;J<=1;++J)
        {
            const V Stake(0,J*(Half-9.),54);
            Slab(B,Id,Stake,V(4.5,5,61),Dark,Lids);
            Throw(B,Id,Stake+V(0,0,61),{{6.7,0,Dark},{0,7,Lit(Dark,1.9)}},4,V::ZeroVector,FQuat(V::UpVector,Quarter*.5));
        }
        auto& M=B.Art(Id);
        for(int J=0;J<5;++J)for(int S:{-1,1})
        {
            const bool Front=(J+(S>0?1:0))%2>0;
            const Paint Withy=Peeled(Front?Willow:Wattle);
            const V Mid(Front?2.6:-2.6,S*Half*.5,13.2+19.3*J);
            const double Long=Half*.5+3.;
            Fold(B,Id,Mid,Long,{{0,-9.5},{3.4,0},{0,9.5},{-3.4,0},{0,-9.5}},Lit(Withy,.85),Lit(Withy,1.5));
            auto Butt=[&](double X,double Z){return B.At(Mid+V(X,S*Long,Z));};
            if(S>0)M.Quad(Butt(0,-9.5),Butt(-3.4,0),Butt(0,9.5),Butt(3.4,0),Linen);
            else M.Quad(Butt(0,-9.5),Butt(3.4,0),Butt(0,9.5),Butt(-3.4,0),Linen);
        }
        // A spare wheel fills the +Y bay, so the tool takes the other. The top
        // strand runs behind the stakes at -Y and in front of them at +Y.
        const int Bay=(Spare || Whim.FRand()<.5f)?-1:1;
        Stow(B,Id,Bay*Half*.5,Bay<0?3.9:7.8);
        if(!Spare)return;
        // The wheel stands on its tyre and leans back onto the weave. A twelfth
        // of a turn moves the mended bar but leaves the outline where it was.
        const V Hub(23.5,Half*.3,47.6);
        B.Block(Id,Hub-V(0,0,2.6),V(13,42,49));
        const double Turned=Whim.RandRange(0,5)*Tau/12.;
        Wheel(B,Id,Hub,50,FQuat(V::RightVector,Quarter-.24)*FQuat(V::UpVector,Turned),Pop,18,true);
    }

    // One tower and its own block. Base rests on the ground or a wagon bed.
    void Hive(FNightBuild& B,int Id,V Base,int Boxes)
    {
        const Paint Tints[]={Linen,Silk,Linen,Pop};
        const double Top=25.5+25*Boxes;
        B.Block(Id,Base+V(0,0,(Top-6.)*.5),V(27,24,(Top+6.)*.5));
        Slab(B,Id,Base+V(0,0,6),V(22,19,12),Dark,Lids);
        for(int J=0;J<Boxes;++J)
            Slab(B,Id,Base+V(0,0,30.5+25*J),V(25,22,12),Tints[J],Under,FQuat(V::UpVector,Brush.FRandRange(-.06f,.06f)));
        // A telescoping lid with planed edges, a dark slit and a porch to land on.
        Planed(B,Id,Base+V(0,0,22+25*Boxes),V(29,26,3.5),Timber,2);
        Slab(B,Id,Base+V(25.9,0,22),V(.3,13,2.5),Dark,West|Ends|Lids);
        Slab(B,Id,Base+V(30,0,16),V(9,14,1.6),Willow,West|Under);
    }
    void Hives(FNightBuild B)
    {
        const int Id=B.Panel(Part::Prop),Tall=Plan.RandRange(3,4);
        for(int J=0;J<2;++J)Hive(B,Id,V(5*J,68*J-35,0),Tall-J);
        // Bees know their door by its sign, so neighbours never share one. The
        // brick that holds a lid down in this wind is the keeper's note: flat is
        // well, on edge wants a look, on end has lost its queen. Four boxes keep
        // theirs flat, so no brick rises into a level shot at 96 or 136.
        constexpr int Signs[]={3,4,6};
        const FQuat Out=B.Turn(FQuat(V::RightVector,Quarter));
        const int First=Whim.RandRange(0,2),Next=First+Whim.RandRange(1,2);
        for(int J=0;J<2;++J)
        {
            const V Base(5*J,68*J-35,0);
            const int Boxes=Tall-J,Note=Boxes<4?Whim.RandRange(0,2):0;
            const double Skew=Whim.FRandRange(-.5f,.5f);
            const V Brick=Note==0?V(10,5.5,3.5):Note==1?V(10,3.5,5.5):V(5.5,3.5,10);
            B.Art(Id).Lathe(B.At(Base+V(25,0,55.5)),1.2,2.8,10,0,Linen,Signs[(J?Next:First)%3],
                            UE_DOUBLE_PI,UE_DOUBLE_PI+Tau,Out);
            Slab(B,Id,Base+V(0,0,25+25*Boxes+Brick.Z),Brick,Clay,Under,FQuat(V::UpVector,Skew));
        }
    }

    // Honey tub under a screw press.
    void Press(FNightBuild B,int Staves)
    {
        const int Id=B.Panel(Part::Prop);
        B.Block(Id,V(0,0,36),V(36,47,42));
        // Swelling staves under two brass hoops that catch the light, and a
        // planed rim round the honey. The hoops close on the staves at the top,
        // where they are looked down on.
        const V Tub(0,0,-6);
        const int First=B.Art(Id).P.Num();
        Throw(B,Id,Tub,{{31,0,Lit(Willow,.75)},{38,42,Willow},{34,84,Lit(Willow,1.25)}},Staves);
        Plait(B,Id,First,Staves,true);
        Throw(B,Id,Tub,{{34.4,84,Lit(Timber,1.7)},{28,84.6,Timber},{28,84.6,Lit(Nectar,.7)},{0,78,Lit(Nectar,1.4)}},Staves,
              V::ZeroVector,FQuat::Identity,0.,1.,.6);
        Throw(B,Id,Tub,{{35.2,16,Lit(Brass,.75)},{35.6,24,Lit(Brass,1.35)}},Staves,V::ZeroVector,FQuat::Identity,0.,1.,.7);
        Throw(B,Id,Tub,{{37.5,60,Brass},{36.1,68,Lit(Brass,1.35)}},Staves,V::ZeroVector,FQuat::Identity,0.,1.,.7);
        for(int S:{-1,1})Slab(B,Id,V(0,44*S,74),V(5,5,82),Timber,Lids);
        Planed(B,Id,V(0,0,150),V(7,54,7),Timber,2.6);
        Slab(B,Id,V(0,0,150),V(7,54,7),Timber,East|West|Ends|Above);
        Throw(B,Id,V::ZeroVector,{{4.4,72,Lit(Brass,.8)},{4.4,186,Brass},{0,190,Lit(Brass,1.4)}},6,V::ZeroVector,FQuat::Identity,0.,1.,.5);
        // The bar through the head of the screw has a brass knob at either end.
        const V Grip(46,14,2);
        Pole(B,Id,V(0,0,183)-Grip,V(0,0,183)+Grip,3,3,Dark,5);
        for(double S:{-1.,1.})
            Knob(B,Id,V(0,0,183)+Grip*(.96*S),4.6,FQuat::FindBetweenNormals(V::UpVector,Grip.GetSafeNormal()*S));
    }
    void Works(FNightBuild B,int Staves)
    {
        if(Plan.FRand()<.5f)Press(B,Staves);
        else Hives(B);
    }

    // Harvest wagon under hay, or a beekeeper moving hives to new flowers.
    void Wain(FNightBuild B,bool Bees)
    {
        const int Id=B.Panel(Part::Timber);
        B.Block(Id,V(0,8,60),V(84,48,66));
        Slab(B,Id,V(0,0,73),V(60,132,7),Peeled(Willow),Under);
        Slab(B,Id,V(0,8,65),V(72,5,5),Dark,East|West|Under);
        for(int S:{-1,1})
        {
            Planed(B,Id,V(62*S,0,90),V(3,136,14),Coat,1.5);
            Wheel(B,Id,V(76*S,8,65),66,FQuat(V::RightVector,S*Quarter),Pop,Bees?18:22);
            for(int E:{-1,1})Beam(B,Id,V(50*E,128*S,78),V(54*E,166*S,158),3.5,3.5,Timber,West);
            Pole(B,Id,V(-54,160*S,146),V(54,160*S,146),3.4,3.4,Timber,5);
            Slab(B,Id,V(0,118*S,30),V(5,5,38),Dark,Lids);
        }
        if(Bees)
        {
            B.Block(Id,V(0,0,85),V(65,136,20));
            for(int J=-1;J<=1;++J)Hive(B,Id,V(0,84*J,86),J?2:3);
            return;
        }
        B.Block(Id,V(0,0,111),V(64,142,51));
        auto& M=B.Art(Id);
        // The load is square where the boards held it and settles into a round
        // crown. It is brown in the shade below and gold where the sun is on it.
        constexpr int Around=14,Rows=5;
        // How high each ring lies and how much of the wagon it fills.
        constexpr double Rings[][2]={{78,.92},{99,.98},{122,1.},{147,.86},{164,.52},{170,0.}};
        auto Swell=[](double X){return FMath::Sign(X)*FMath::Pow(FMath::Abs(X),.72);};
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Around;++I)
        {
            const double A=I*Tau/Around,Lump=1.+.035*sin(3.*A+1.7*J)+.03*cos(5.*A-J);
            const V Rim(64.*Swell(cos(A)),134.*Swell(sin(A)),0.);
            const double* Low=Rings[FMath::Max(J-1,0)];
            const double* Top=Rings[FMath::Min(J+1,Rows)];
            const V Face(Rim.X/4096.,Rim.Y/17956.,0.);
            const V N=J==Rows?V::UpVector:(Face.GetSafeNormal()+V(0,0,Rim.Size()*(Low[1]-Top[1])/(Top[0]-Low[0]))).GetSafeNormal();
            const Paint Dye=Lit(Straw,FMath::Min(1.25,.5+.2*J));
            M.Vertex(B.At(Rim*(Rings[J][1]*Lump)+V(0,0,Rings[J][0])),B.Heading.RotateVector(N),Dye);
            if(!I || !J)continue;
            const int Here=M.P.Num()-1,Below=Here-Around-1;
            M.Tri(Below-1,Here,Below);
            if(J<Rows)M.Tri(Below-1,Here-1,Here);
        }
        const V Lean=Downwind(B);
        for(int J=0;J<10;++J)
        {
            const double A=(J+.5)*Tau/10.;
            const V Root(46.*cos(A),96.*sin(A),J%2?148:156),Wide(-9.*sin(A),9.*cos(A),0);
            Dag(M,B.At(Root-Wide),B.At(Root+Wide),B.At(Root+V(17.*cos(A),22.*sin(A),J%2?13:17)+Lean*13.),Stubble,Lit(Straw,1.3));
        }
        // Somebody left a hat on the hay fork.
        Pole(B,Id,V(14,-40,150),V(24,-52,228),2.2,1.8,Willow,5);
        const Paint Ribbon=Woven(Pop);
        Throw(B,Id,V(24,-52,222),{{0,2,Stubble},{24,0,Stubble},{24,0,Straw},{11,3,Lit(Straw,.8)},{11,3,Ribbon},{10,7.4,Ribbon},{10,7.4,Straw},{7,13,Lit(Straw,1.25)},{0,14.6,Straw}},9,
              V::ZeroVector,FQuat::Identity,0.,1.,.4,.5);
    }

    // Six pitched blades set square to the wind above a ballast tub.
    void Whirligig(FNightBuild B)
    {
        const int Id=B.Panel(Part::Timber);
        B.Block(Id,V(0,0,21),V(33,33,27));
        B.Block(Id,V(0,0,231),V(8,8,185));
        // The tub is coopered like the honey press and heaped with chaff.
        constexpr int Staves=14;
        const V Tub(0,0,-6);
        const int Rods=B.Art(Id).P.Num();
        Throw(B,Id,Tub,{{32,0,Lit(Willow,.75)},{39,50,Lit(Willow,1.2)}},Staves);
        Plait(B,Id,Rods,Staves,true);
        Throw(B,Id,Tub,{{36.6,26,Lit(Brass,.75)},{37.3,34,Lit(Brass,1.35)}},Staves,V::ZeroVector,FQuat::Identity,0.,1.,.7);
        Throw(B,Id,Tub,{{39,49.6,Stubble},{0,60,Lit(Straw,1.25)}},Staves,V::ZeroVector,FQuat::Identity,0.,1.,.3);
        Pole(B,Id,V(0,0,40),V(0,0,424),7.6,5.4,Timber,7);
        // Far enough upwind for the pitched blades to clear the mast.
        const V Lean=Downwind(B),Hub=V(0,0,414)-Lean*34.;
        const FQuat Face=FQuat::FindBetweenNormals(V::UpVector,-Lean);
        auto& M=B.Art(Id);
        Throw(B,Id,Hub,{{0,-13,Lit(Brass,.6)},{13,-13,Lit(Brass,.7)},{13,-13,Lit(Brass,.8)},{13,7,Brass},{8,15,Lit(Brass,1.35)},{0,18,Lit(Brass,1.4)}},8,
              V::ZeroVector,Face,0.,1.,.5,.5);
        const double First=Brush.FRandRange(0.f,1.f);
        for(int J=0;J<6;++J)
        {
            const FQuat Spoke=Face*FQuat(V::UpVector,(J+First)*Tau/6.);
            const Paint Dye=J%2?Linen:Silk;
            Pole(B,Id,Hub+Spoke.RotateVector(V(8,0,0)),Hub+Spoke.RotateVector(V(114,0,0)),2.8,1.6,Timber,4);
            // The sail is set on one side of the spar and twists out flat
            // toward the tip. It is brightest there.
            auto Sail=[&](double Out,double Across)
            {
                const double Pitch=FMath::Lerp(.5,.36,Out);
                return Hub+Spoke.RotateVector(V(FMath::Lerp(36.,111.,Out),2.+Across*FMath::Lerp(27.,40.,Out)*cos(Pitch),1.-Across*FMath::Lerp(27.,40.,Out)*sin(Pitch)));
            };
            const int K=M.P.Num();
            for(int I=0;I<=2;++I)for(int E:{0,1})
            {
                const V Long=Sail(I*.5+.1,E)-Sail(I*.5-.1,E),Wide=Sail(I*.5,1.)-Sail(I*.5,0.);
                M.Vertex(B.At(Sail(I*.5,E)),B.Heading.RotateVector((Long^Wide).GetSafeNormal()),Lit(Dye,.85+.2*I));
                if(!I || !E)continue;
                const int N=K+2*I;
                M.Tri(N-2,N+1,N);
                M.Tri(N-2,N-1,N+1);
            }
        }
        // A pole tail with a swallow vane keeps its face to the weather.
        Pole(B,Id,Hub,Hub+Lean*184.,3.2,2.2,Timber,5);
        for(int S:{-1,1})
            Dag(M,B.At(Hub+Lean*106.),B.At(Hub+Lean*174.),B.At(Hub+Lean*202.+V(0,0,44*S)),Pop,Lit(Pop,1.3));
    }

    // Sheaves astride a drying pole: a wall of straw on two crossed frames.
    void Straddle(FNightBuild B)
    {
        const int Id=B.Panel(Part::Prop);
        B.Block(Id,V(0,0,88),V(25,142,94));
        B.Rod(Id,V(0,-166,168),V(0,166,168),5,Timber,6);
        for(int S:{-1,1})for(int E:{-1,1})
            Beam(B,Id,V(36*E,152*S,-6),V(-5*E,152*S,188),4,4,Timber,West);
        for(int J=0;J<6;++J)
        {
            // Each sheaf hangs from its tie, spreads as it falls and is gold at the head.
            const double Foot=Brush.FRandRange(14.f,34.f);
            const V Hook(0,47*J-117.5,0);
            const Paint Tie=Woven(Silk),Sunlit=Lit(Straw,1.25);
            constexpr int Sides=7;
            Sleeve(B,Id,Hook,Foot,104,29,22,Stubble,Straw,Sides);
            Sleeve(B,Id,Hook,104,151,22,11.6,Straw,Sunlit,Sides);
            Throw(B,Id,Hook,{{13,149,Tie},{13,159,Lit(Tie,1.3)}},Sides,V::ZeroVector,FQuat::Identity,0.,1.,.7);
            Sleeve(B,Id,Hook,157,190,12,0,Straw,Sunlit,Sides);
            for(int I=0;I<3;++I)
            {
                const double A=(I+.17*J)*Tau/3.;
                auto Ear=[&](double Out,double Turn,double Up){return B.At(Hook+V(Out*cos(Turn),Out*sin(Turn),Up));};
                Dag(B.Art(Id),Ear(27.4,A-.3,Foot+16.),Ear(27.4,A+.3,Foot+16.),Ear(32,A,Foot-9.),Straw,Sunlit);
            }
        }
    }

    void Sunwash(int Story)
    {
        switch(Story)
        {
        case 0: // The silk wagon opens a wing of cloth from its ridge.
        {
            const FNightBuild Shop=Spot(-130,452,-Quarter+.3);
            const int Ridge=Caravan(Shop);
            Wing(Shop,Ridge,-6,262,259,312,130,18);
            Counter(Spot(205,290,.12),EWares::Silks);
            Rolls(Spot(175,-350,Quarter-.25),false);
            Goods(Spot(-170,-300,Quarter+.2),10);
            break;
        }
        case 1: // A dune yacht has come in to trade.
            Sloop(Spot(-170,400,-Quarter+.42));
            Parasol(Spot(190,330,0));
            Counter(Spot(282,300,.1),EWares::Pots);
            Rolls(Spot(40,-350,Quarter-.2),true);
            Goods(Spot(-310,-290,Quarter+.3),10);
            break;
        case 2: // Two hung carpets wall a court where tea is poured.
        {
            Rack(Spot(-260,305,-.5));
            Rack(Spot(70,480,-Quarter-.08));
            const FNightBuild Court=Spot(0,318,.2);
            Dais(Court);
            Parasol(Court);
            Rolls(Spot(200,-350,Quarter-.2),true);
            Goods(Spot(-200,-300,Quarter+.4),13);
            break;
        }
        case 3: // The potter's firing day.
            Kiln(Spot(-235,335,-.75));
            Shelter(Spot(120,455,-Quarter+.1),false);
            Goods(Spot(300,250,-Quarter),9);
            Parasol(Spot(-90,-330,0));
            Counter(Spot(-90,-254,Quarter),EWares::Pots);
            Rolls(Spot(250,-345,Quarter-.2),false);
            break;
        default: // Spice is weighed under the big parasol.
            Counter(Spot(-20,262,-Quarter+.2),EWares::Spice);
            Parasol(Spot(-40,420,0));
            Rack(Spot(-330,335,-.35));
            Baskets(Spot(235,240,-Quarter+.15),11);
            Baskets(Spot(150,-250,Quarter-.2),10);
            Rolls(Spot(-200,-345,Quarter+.15),false);
            Jars(Spot(450,-330,Quarter),10);
        }
    }

    void Windward(int Story)
    {
        switch(Story)
        {
        case 0: // Honey stall under an arched awning.
        {
            const FNightBuild Stall=Spot(70,285,-Quarter+.35);
            const int Table=Counter(Stall,EWares::Honey,11);
            FNightBuild Posts=Stall;
            for(int S:{-1,1})Slab(Posts,Table,V(24,98*S,182),V(4.5,4.5,90),Timber,Lids);
            Wing(Stall,Table,54,-178,262,252,122,-30);
            Hives(Spot(-230,300,-Quarter+.5));
            Works(Spot(-110,-300,Quarter-.4),16);
            Hurdle(Spot(190,-250,Quarter-.15),112,true);
            Stook(Spot(-350,-330,0));
            break;
        }
        case 1: // The last load of hay, one wheel still off.
            Wain(Spot(-150,410,-Quarter+.3),false);
            Stook(Spot(205,330,0));
            Stook(Spot(-230,-320,0));
            Hurdle(Spot(120,-265,Quarter-.2),112,true);
            Works(Spot(395,-330,Quarter),14);
            break;
        case 2: // Thatched bee house and a paddock corner.
            Shelter(Spot(-140,425,-Quarter+.25),true);
            Hives(Spot(205,330,-Quarter+.2));
            Press(Spot(-200,-300,Quarter),16);
            Hurdle(Spot(160,-260,Quarter-.15),112,true);
            Hurdle(Spot(302,-385,0),105,false);
            Stook(Spot(150,-430,0));
            break;
        case 3: // A whirligig keeps the birds off drying sheaves.
            Whirligig(Spot(-90,345,0));
            Straddle(Spot(-330,330,-.4));
            Counter(Spot(150,290,-Quarter+.4),EWares::Honey);
            Works(Spot(-210,-290,Quarter+.3),12);
            Stook(Spot(20,-350,0));
            Hurdle(Spot(280,-270,Quarter+.25),112,true);
            break;
        default: // A beekeeper stops to sell on the way to new flowers.
            Wain(Spot(-170,405,-Quarter+.3),true);
            Parasol(Spot(190,335,0));
            Counter(Spot(282,305,.1),EWares::Honey);
            Stook(Spot(-210,-330,0));
            Hurdle(Spot(110,-260,Quarter-.2),118,false);
            Works(Spot(390,-330,Quarter),12);
        }
    }
};

// Development builds measure each finished camp against its plot contract.
static void Inspect(const FNightBuild& B,int Panels,int Blocks,int Edition)
{
#if !UE_BUILD_SHIPPING
    int Tris=0;
    double Reach=0.,Lane=1000.;
    const auto& Parts=B.Site.Architecture.Panels;
    for(int J=Panels;J<Parts.Num();++J)
    {
        Tris+=Parts[J].Paint->I.Num()/3;
        for(const V& P:Parts[J].Paint->P)
        {
            const V Local=B.Heading.UnrotateVector(P-B.Origin);
            Reach=FMath::Max(Reach,Local.Size2D());
            if(Local.Z<240.)Lane=FMath::Min(Lane,FMath::Abs(Local.Y));
        }
    }
    Panels=Parts.Num()-Panels;
    Blocks=B.Site.Obstacles.Num()-Blocks;
    UE_CLOG(Tris>1700 || Panels>7 || Blocks>12 || Reach>755. || Lane<122.5,LogTemp,Warning,
            TEXT("Camp %d at %.0f %.0f breaks its plot. %d triangles, %d panels, %d blocks, reach %.0f, lane %.0f"),
            Edition,B.Origin.X,B.Origin.Y,Tris,Panels,Blocks,Reach,Lane);
#endif
}
}

void Hearth(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second)
{
    constexpr int Stories=5;
    const FNightBuild B(Site,Origin,Yaw);
    const int Number=FMath::Max(Edition,0),Round=Number/Stories;
    // Consecutive editions tell different stories. Each return to a story
    // changes its palette, and all eight palette and hand pairs come up.
    const auto& Dyes=(Second?HearthArt::Gold:HearthArt::Amber)[Round%4];
    const double Mirror=(Round+Round/4)%2?-1.:1.;
    const int32 Seed=int32(uint32(Number)*2654435761u+(Second?97u:0u));
    const int Panels=Site.Architecture.Panels.Num(),Blocks=Site.Obstacles.Num();
    HearthArt::FCamp Camp(Site,Origin,Yaw,Mirror,Dyes,Seed);
    if(Second)Camp.Windward(Number%Stories);
    else Camp.Sunwash(Number%Stories);
    Site.Caches.Add(B.At(FVector::ZeroVector));
    HearthArt::Inspect(B,Panels,Blocks,Edition);
}
}
