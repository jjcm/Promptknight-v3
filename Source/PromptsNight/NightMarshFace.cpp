#include "NightRockFace.h"

// Moonlit Marsh: charcoal jade basalt standing in tall, leaning piers. Uneven
// courses break the piers into blocks, and old waterlines have worn long, low
// hollows back beneath the stronger beds.
namespace ShoalArt
{
namespace MarshRock
{
// The nearest plane of one irregular family of fractures. Everything it shapes
// settles within a fifth of the span, so one plane hands over to the next in the
// middle of a slab without a break. That needs Span >= 6.25 * Bevel.
struct FSplit
{
    double Step=0.;  // how proud the slab stands, about -1..1
    double Rise=0.;  // climbs through a slab, falls back across its joint
    double Drop=0.;  // positive where the slab beyond the joint is set back
    double Lip=0.;   // worn bevel between unequal slabs
    double Seam=0.;  // open joint, tucked against the foot of the prouder slab
    double Away=0.;  // signed metres beyond the plane
    int32 Slab=0;    // stable identity, changes only on the plane itself
};

static FSplit Fracture(double Along,double Span,double Bevel,int32 Seed)
{
    const double T=Along/Span;
    const int32 I=int32(FMath::FloorToInt(T+.5));
    const double U=T-double(I),Key=Stone::Hash(I,Seed);
    const double L=Stone::Hash(I-1,Seed+5),R=Stone::Hash(I,Seed+5);
    const double Before=.82*L+(.5-FMath::Abs(L))*(U+.5);
    const double After=.82*R+(.5-FMath::Abs(R))*(U-.5);

    FSplit Out;
    Out.Away=(U-.3*Key)*Span;
    Out.Slab=Out.Away<0. ? I-1 : I;
    const double Turn=Stone::Ease(-Bevel,Bevel,Out.Away);
    Out.Step=FMath::Lerp(Before,After,Turn);
    Out.Rise=U+.5-Turn;
    Out.Drop=Before-After;
    Out.Lip=4.*Turn*(1.-Turn)*Stone::Unit(FMath::Abs(Out.Drop));
    const double Tuck=Out.Away-.4*Bevel*FMath::Clamp(Out.Drop,-1.,1.);
    Out.Seam=Stone::Ease(.1,.7,FMath::Abs(Key))*Stone::Ease(.85*Bevel,0.,FMath::Abs(Tuck));
    return Out;
}

// A joint lying along the wall would smear into a blot, so its family lets go.
static double Grip(const FVector& Wall,double U,double V)
{
    return Stone::Ease(.03,.45,1.-FMath::Square(U*Wall.X+V*Wall.Y));
}
}

FCarving MarshFace(const FRockFace& Face)
{
    using MarshRock::FSplit;
    using MarshRock::Fracture;
    using MarshRock::Grip;
    const double X=Face.P.X,Y=Face.P.Y,Z=Face.P.Z;

    // Slow bends, so the long planes never read as ruled lines.
    const double Bow=Stone::Noise(X/41.+Z/97.,Y/41.-Z/113.);
    const double Mass=Stone::Noise(X/23.-Z/52.+7.3,Y/23.+Z/44.-3.1);

    // Piers run the height of the wall, courses are faulted across them, and ribs
    // jog from course to course: staggered blocks out of unbroken coordinates.
    const FSplit Pier=Fracture(.945*X+.326*Y+.12*Z+2.6*Bow,14.5,1.05,11);
    const double Bed=Z+.055*X-.041*Y+1.7*Bow+.7*Pier.Step;
    const FSplit Course=Fracture(Bed,6.4,.8,43);
    const FSplit Rib=Fracture(.982*Y-.191*X-.18*Z-2.2*Bow+1.1*Course.Step,9.5,.9,79);
    const double PierGrip=Grip(Face.N,.945,.326),RibGrip=Grip(Face.N,-.191,.982);

    // Old waterlines cut deepest right under the next course and shelve out below.
    // Weak courses also part into thinner leaves.
    const double Line=Stone::Noise(X/37.+Y/31.+.6*Mass+2.9,Bed/9.2);
    const double Worn=Stone::Ease(.14,.68,.36*Course.Rise-.4*Course.Step-.15*Mass-Line);
    const double Weak=Stone::Ease(.15,.8,-Course.Step);
    const FSplit Leaf=Fracture(Bed+.5*Mass,3.4,.54,131);

    // Raking cracks belong to one block and close before they reach its edges.
    // About a third of the blocks have none and stay as broad, quiet faces.
    const double Lean=.32*Stone::Hash(Pier.Slab,Course.Slab+613);
    const FSplit Crack=Fracture(.49*Y-.85*X+Lean*Z+1.9*Mass,5.4,.64,197+17*Course.Slab+149*Pier.Slab);
    const double Broken=Grip(Face.N,-.866,.5)*Stone::Ease(-.35,.3,Stone::Hash(Course.Slab,Pier.Slab))
        *Stone::Ease(.15,1.25,FMath::Abs(Course.Away))*Stone::Ease(.15,2.4,FMath::Abs(Pier.Away));

    // Surface wear: tall spalled plates, weep lines, and the scallops water leaves.
    const double Flake=1.7*Stone::Noise(.25*X+.07*Z-5.2,.25*Y-.09*Z+1.7);
    const double Sheet=double(FMath::FloorToInt(Flake));
    const double Riser=Stone::Ease(.2,.8,Flake-Sheet);
    const double Streak=Stone::Noise(.37*X+.11*Y+19.4,.36*Y-.1*X+.05*Z-8.6);
    const double Weep=Stone::Ease(.02,.42,Course.Rise)*Stone::Ease(.08,.6,Streak)*Stone::Ease(-.2,.4,-Line);
    const double Chip=Stone::Noise(.58*X+.17*Y+.28*Z-31.7,.6*Y-.39*Z+12.9);
    const double Scallop=.32-FMath::Abs(Chip);
    const double Soak=Stone::Ease(.1,.9,-Face.Crown);

    // Moss only where it could hold: real ramps, and courses whose top steps back.
    const double Shelf=Stone::Ease(-1.2,-.3,Course.Away)*Stone::Ease(.5,0.,Course.Away)
        *Stone::Ease(.1,.8,Course.Drop);
    const double Moss=Stone::Ease(-.35,.4,Mass+.6*Chip)
        *FMath::Max(.88*Stone::Ease(.44,.78,Face.N.Z),.6*Shelf);

    // Water softens the upright joints but leaves the brow above a hollow hard.
    const double Upright=(1.-.5*Worn)*FMath::Max(
        PierGrip*Pier.Seam*Stone::Unit(1.05+.45*Course.Step),
        RibGrip*Rib.Seam*Stone::Unit(.9-.4*Course.Step));
    const double Open=FMath::Max(Upright,Course.Seam*Stone::Unit(.75+.5*Mass+.4*Pier.Step));
    const double Fine=(1.-Open)*FMath::Max(Broken*Crack.Seam,Weak*Leaf.Seam);
    const double Proud=.58+.27*PierGrip*Pier.Step+.21*RibGrip*Rib.Step
        +.17*Course.Step+.12*Course.Rise+.15*Mass+.08*Face.Crown
        +.085*(Sheet+Riser)+.1*Broken*Crack.Step+.07*Weak*Leaf.Step;
    const double Carved=Stone::Ease(-.04,1.08,Proud)*(1.-.5*Worn)*(1.-.22*Soak)
        *(1.-.8*Open)*(1.-.34*Fine);
    const double Depth=Stone::Unit(Carved+.05*Moss
        +(1.-.7*Open)*((.09+.09*Worn)*Scallop-.09*Weep));

    // Pigment follows the relief: jade in the strong beds, pale worn lips, and dark,
    // cool stone wherever water sits or a joint opens.
    const double Lip=FMath::Max3(PierGrip*Pier.Lip,RibGrip*Rib.Lip,Course.Lip);
    const double Edge=(1.-Open)*Stone::Unit(Lip+.4*Broken*Crack.Lip+.8*Riser*(1.-Riser));
    const double Dark=FMath::Max(.6*Open+.3*Fine,.55*Stone::Unit(.9*Worn+.5*Weep+.7*Soak));
    const FLinearColor Olive=Stone::Ink(0x7B7850);
    FLinearColor Rock=Stone::Mix(Stone::Ink(0x5D5F5C),Face.Base,.18+.1*Course.Step-.08*Mass);
    Rock=Stone::Mix(Rock,Olive,.16*Stone::Ease(-.1,.8,Mass+.4*Rib.Step)+.22*Shelf);
    Rock=Stone::Mix(Rock,Stone::Ink(0x8E938A),.32*Edge);
    Rock=Rock*float(.87+.22*Depth+.05*Streak+.1*Scallop);
    Rock=Stone::Mix(Rock,Stone::Ink(0x2F383A),Dark);
    Rock=Stone::Mix(Rock,Stone::Ink(0x5A7333),Moss);
    Rock.A=Face.Base.A;
    return {Depth,Rock};
}
}
