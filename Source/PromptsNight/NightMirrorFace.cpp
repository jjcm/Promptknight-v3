#include "NightRockFace.h"

// Mirror Flats limestone: tall folded blocks with heavy caps, standing on thin
// recessed strata and scalloped, salt-rimmed undercuts. Both sides of every
// boundary meet at one shared level, so nothing jumps where a cell changes.
namespace ShoalArt
{
namespace MirrorRock
{
struct FSpan
{
    int32 Index;              // the boundary below this sample
    double Low,High;          // metres from it, and on to the next one
    double LowTone,HighTone;  // each boundary's own character, -1..1
};

// Irregular boundaries on a line, 0.38 to 1.62 times Size apart. Sway (0..1)
// slides each between two resting places of its own, so none run parallel.
inline FSpan Split(double X,double Size,int32 Seed,double Sway)
{
    const auto Tone=[Seed,Sway](int32 Edge)
    {
        return FMath::Lerp(Stone::Hash(Edge,Seed),Stone::Hash(Edge,Seed+1),Sway);
    };
    const double U=X/Size;
    int32 K=int32(FMath::FloorToInt(U));
    double A=Tone(K),B=Tone(K+1);
    if(U<K+.31*A) { --K; B=A; A=Tone(K); }
    else if(U>=K+1.+.31*B) { ++K; A=B; B=Tone(K+1); }
    return {K,(U-K-.31*A)*Size,(K+1.+.31*B-U)*Size,A,B};
}

// Upright blocks along one compass line. Broad planes fold toward each joint,
// which breaks sharply on one side and wears back on the other.
inline double Blocks(double U,int32 Seed,double Sway,const FSpan& Bed,double Shelf)
{
    const FSpan J=Split(U,8.8,Seed,Sway);
    const double Fold=FMath::Max3(0.,1.-J.Low/(2.7+1.6*J.LowTone),1.-J.High/(2.7-1.6*J.HighTone));
    // Inside a bed, a slanting break leaves one slab overlapping the other.
    const double Own=Stone::Hash(J.Index*17+Seed,Bed.Index);
    const double Break=.4*Bed.Low-.6*Bed.High+1.5*(J.LowTone+J.HighTone)+.2*Own*(J.Low-J.High);
    const double Plane=.88-.3*Fold+Shelf*Own*(.07-.17*Stone::Ease(-.35,.35,Break));
    const double Left=Stone::Ease(0.,1.05+.5*J.LowTone,J.Low);
    const double Right=Stone::Ease(0.,1.05-.5*J.HighTone,J.High);
    return FMath::Lerp(.34-.34*J.HighTone,FMath::Lerp(.34-.34*J.LowTone,Plane,Left),Right);
}

// Clefts that run through every bed: a worn funnel around a deeper throat.
inline double Clefts(double U,int32 Seed,double Sway)
{
    const auto Throat=[](double Away)
    {
        return 1.-.5*Stone::Ease(0.,3.,Away)-.5*Stone::Ease(0.,1.,Away);
    };
    const FSpan C=Split(U,21.,Seed,Sway);
    return FMath::Max(Stone::Ease(-.35,.35,C.LowTone)*Throat(C.Low),
                      Stone::Ease(-.35,.35,C.HighTone)*Throat(C.High));
}
}

FCarving MirrorFace(const FRockFace& Face)
{
    // Two compass lines fixed for the whole island, turned off the tile grid. The
    // normal only weighs which joints cross this wall; it moves no coordinate.
    const double A=.891*Face.P.X+.454*Face.P.Y;
    const double B=.891*Face.P.Y-.454*Face.P.X;
    const double NA=FMath::Abs(.891*Face.N.X+.454*Face.N.Y);
    const double NB=FMath::Abs(.891*Face.N.Y-.454*Face.N.X);
    const double Flat=FMath::Max(FMath::Sqrt(NA*NA+NB*NB),.08);
    const double AlongA=Stone::Ease(.4,.85,NB/Flat);
    const double AlongB=Stone::Ease(.4,.85,NA/Flat);

    // Slow fields sag and ripple the beds, kink the joints and stain the stone.
    const double Sag=Stone::Noise(A/43.+2.3,B/43.-6.1);
    const double Ripple=Stone::Noise(A/12.5-4.7,B/12.5+9.4);
    const double Kink=Stone::Noise((Face.P.Z+2.6*Ripple)/8.7,(.6*A+.8*B)/26.-13.2);
    const double Rise=Face.P.Z+.04*A-.025*B+1.8*Sag+.55*Ripple;
    const double Bloom=Stone::Noise((A+.62*B)/5.6,(Rise+1.4*Ripple)/4.3);
    const double Grain=Stone::Noise((A-.7*B)/2.1,Rise/1.6);
    const MirrorRock::FSpan Bed=MirrorRock::Split(Rise,10.4,11,.5+.5*Sag);
    const MirrorRock::FSpan Leaf=MirrorRock::Split(Rise,1.9,37,.5+.5*Ripple);
    const double Own=Stone::Hash(Bed.Index,29);
    const double Shelf=Stone::Ease(0.,.8,Bed.Low)*Stone::Ease(0.,1.1,Bed.High);

    double Cut=0.,Cleft=0.;
    if(AlongA>0.)
    {
        Cut=AlongA*(1.-MirrorRock::Blocks(A,71,.5+.5*Kink,Bed,Shelf));
        Cleft=AlongA*MirrorRock::Clefts(A,53,.5+.22*Kink);
    }
    if(AlongB>0.)
    {
        const double Cross=AlongB*(1.-MirrorRock::Blocks(B,75,.5+.5*Kink,Bed,Shelf));
        Cut+=Cross-Cut*Cross;
        Cleft=FMath::Max(Cleft,AlongB*MirrorRock::Clefts(B,57,.5+.22*Kink));
    }
    const double Cap=1.-Cut*(1.-.4*Stone::Ease(.1,.8,Bloom));  // some joints have healed
    const double Knock=1.-Stone::Ease(.4,.8,Cap);              // corners lost beside joints

    // Each cap overhangs a scalloped hollow; calm stretches and crowned edges stay whole.
    const double Scoop=FMath::Abs(Stone::Noise(A/9.2+5.3*Bed.Index,B/9.2-3.7*Bed.Index));
    const double Thick=Bed.Low+Bed.High;
    const double Over=Bed.Low-FMath::Min(Thick*(.27+.09*Own)+3.*Scoop,Thick-1.8)-.8*Knock;
    const double Lift=Stone::Ease(-.3,.45,Over);
    const double Hollow=(1.-Lift)*Stone::Ease(-2.6,-.35,Over)*Stone::Ease(0.,.9,Bed.Low);
    const double Calm=Stone::Ease(-.05,.6,.75*Kink+.35*Sag+.8*Face.Crown);
    const double Bare=(1.-Lift*Stone::Ease(0.,1.3,Bed.High-.7*Knock))*(1.-Calm);
    const double Rib=Stone::Ease(0.,.5,Leaf.Low)*Stone::Ease(0.,.7,Leaf.High)*(.75+.25*Leaf.LowTone);
    const double Strata=.3+.22*Rib-.14*Knock-Hollow*(.1+.16*Scoop);
    const double Relief=FMath::Lerp(Cap,Strata,Bare)+.04*Face.Crown+.05*Grain+.03*Bloom;
    const double Depth=Stone::Unit(Relief*(1.-.85*Cleft));

    // Pigment follows the same masses: plum and rose blocks, lavender strata, warm
    // worn shoulders, indigo recesses, and salt only where brine would seep.
    const double Rose=Stone::Ease(-.15,.8,.5*Bloom+.45*Sag+.5*Own*Shelf);
    const double Worn=FMath::Max((1.-Bare)*Shelf*(1.-Stone::Ease(.9,3.4,Bed.High)),Stone::Ease(.1,.9,Face.Crown));
    const double Rim=(1.-Calm)*(1.-Stone::Ease(.06,.5,FMath::Abs(Over)));
    const double Vein=Bare*FMath::Max3(0.,Leaf.LowTone*Stone::Unit(1.-Leaf.Low/.6),
                                          Leaf.HighTone*Stone::Unit(1.-Leaf.High/.6));
    const double Salt=(1.-Cleft)*Stone::Ease(-.1,.5,Bloom)*FMath::Max(.42*Rim,.6*Vein);
    FLinearColor Tint=Stone::Mix(Face.Base,Stone::Ink(0x83678D),.75);
    Tint=Stone::Mix(Tint,Stone::Ink(0x9B7196),.7*Rose);
    Tint=Stone::Mix(Tint,Stone::Ink(0x8277A2),Bare*(.4+.55*Rib));
    Tint=Stone::Mix(Tint,Stone::Ink(0x92777F),.55*Worn);
    Tint=Stone::Mix(Tint,Stone::Ink(0xAD966D),.3*Worn*Stone::Ease(.05,.7,.7*Bloom+.5*Grain));
    Tint=Stone::Mix(Tint,Stone::Ink(0x51466D),.42*(1.-Stone::Ease(.06,.5,Depth)));
    Tint=Stone::Mix(Tint,Stone::Ink(0xCDCAE0),Salt);
    Tint*=float(1.+.07*Grain+.25*(1.-Bare)*(Cap-.85));
    Tint.A=Face.Base.A;
    return {Depth,Tint};
}
}
