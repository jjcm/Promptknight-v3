#include "NightRockFace.h"

// Snowcap Ridge: one mass of blue-black gneiss. Leaning master joints split it into
// broad slabs; sound slabs stand proud, ice-polished and quiet, weak ones sit back
// and are plucked by frost. Relief and pigment are read from the same few fields.
namespace ShoalArt
{
namespace SnowRock
{
struct FJoint
{
    int32 Cell;
    double Local;  // position across the cell, 0..1
    double Away;   // signed distance from the fracture, in half bevels
    double Side;   // 0 before the fracture, 1 beyond it, eased over the bevel
    double Cross;  // 1 where the wall cuts across the fracture, 0 where it runs along it
    double Open;   // 1 at the heart of a fracture wedged apart by ice
};

// One irregularly placed fracture per cell, lengths in metres. Keep HalfBevel under .12
// of Spacing so the fracture settles inside its cell and neighbouring cells agree.
static FJoint Joint(double Metres,double Spacing,double HalfBevel,double Cross,int32 Set)
{
    const double U=Metres/Spacing;
    const int32 Cell=int32(FMath::FloorToInt(U));
    const double Local=U-Cell,Seed=Stone::Hash(Cell,Set);
    const double Away=(Local-.5-.22*Seed)*Spacing/HalfBevel;
    const double Cleft=Stone::Ease(.1,.8,Seed)*(1.-Stone::Ease(0.,2.3,FMath::Abs(Away)));
    return {Cell,Local,Away,Stone::Ease(-1.,1.,Away),Cross,Cross*Cleft};
}

// World-fixed, near-vertical fracture planes. The normal never moves them, it only
// fades their seams on walls running along the planes, where they would smear.
static FJoint Upright(const FRockFace& Face,double X,double Y,double Lean,double Fold,
    double Spacing,double HalfBevel,int32 Set)
{
    const double Facing=X*Face.N.X+Y*Face.N.Y;
    return Joint(X*Face.P.X+Y*Face.P.Y+Lean*Face.P.Z+Fold,Spacing,HalfBevel,
        Stone::Ease(.05,.45,1.-Facing*Facing),Set);
}

// The edges of a step. Drop is the height before the fracture less the height beyond;
// Proud=1 selects the worn shoulder, -1 the foot that it overlaps.
static double Lip(const FJoint& At,double Drop,double Proud)
{
    const double Centre=Drop>0. ? -.7*Proud : .7*Proud;
    return At.Cross*Stone::Ease(.05,.7,FMath::Abs(Drop))*(1.-Stone::Ease(0.,1.6,FMath::Abs(At.Away-Centre)));
}

struct FSlabs
{
    double Relief;          // flat faces with their own set-back and tilt, about -1..1
    double Tone;            // each slab's character, -1 weak to +1 sound
    double Worn,Foot,Open;  // shoulders, overlapped feet and clefts along the joints
};

// Two crossing families cut irregular slabs, blended only across their bevels.
static FSlabs Slabs(const FJoint& A,const FJoint& B,int32 Set)
{
    double Tone[4],Plane[4];
    for(int32 Corner=0;Corner<4;++Corner)
    {
        const int32 I=Corner&1,J=Corner>>1;
        const double T=Stone::Hash(A.Cell+I+Set*19,B.Cell+J-Set*37);
        const double Turn=1.-4.*FMath::Abs(FMath::Abs(T)-.5);
        Tone[Corner]=T;
        Plane[Corner]=.5*T+.9*(Turn*(A.Local-I)+(1.-FMath::Abs(Turn))*(B.Local-J));
    }
    const double Front=FMath::Lerp(Plane[0],Plane[1],A.Side),Back=FMath::Lerp(Plane[2],Plane[3],A.Side);
    const double DropA=FMath::Lerp(Plane[0]-Plane[1],Plane[2]-Plane[3],B.Side),DropB=Front-Back;
    return {FMath::Lerp(Front,Back,B.Side),FMath::BiLerp(Tone[0],Tone[1],Tone[2],Tone[3],A.Side,B.Side),
        FMath::Max(Lip(A,DropA,1.),Lip(B,DropB,1.)),FMath::Max(Lip(A,DropA,-1.),Lip(B,DropB,-1.)),
        FMath::Max(A.Open,B.Open)};
}
}

FCarving SnowFace(const FRockFace& Face)
{
    // Folds bend every fracture family together. Scour and runnels are the wear of ice
    // and meltwater, drawn out down the fall line on a wall of any bearing.
    const FVector& P=Face.P;
    const double FoldA=Stone::Noise(P.X/43.+P.Z/97.,P.Y/43.-P.Z/71.);
    const double FoldB=Stone::Noise(P.Y/37.+P.Z/83.+11.7,P.X/37.-P.Z/109.-5.3);
    const double Patina=Stone::Noise(P.X/17.+P.Z/41.+3.9,P.Y/17.-P.Z/33.+8.1);
    const double Scour=Stone::Noise(P.X/7.3-P.Z/19.+2.6,P.Y/7.3+P.Z/23.+9.4);
    const double Runnel=Stone::Noise(P.X/3.1+P.Z/29.,P.Y/3.1-P.Z/37.);

    // Master joints roughly 9-27 m apart set the long leaning lines of the wall.
    const SnowRock::FSlabs Master=SnowRock::Slabs(
        SnowRock::Upright(Face,.927,.375,.16,4.6*FoldA+.6*Scour,19.,.68,11),
        SnowRock::Upright(Face,-.454,.891,-.11,4.2*FoldB-.6*Scour,15.5,.58,12),13);

    // Gneiss sheets dip gently and slip a little at each master joint. In places they
    // break into ledges: a course leans out to its brow, then the next one steps back.
    const double Sheet=P.Z+.17*P.X-.12*P.Y+3.4*FoldB+.5*Scour+1.1*Master.Tone;
    const double Band=Stone::Noise(Sheet/1.9,(.6*P.X-.8*P.Y)/46.+P.Z/61.);
    const SnowRock::FJoint Course=SnowRock::Joint(Sheet,9.4,.64,1.,31);
    const double Under=Stone::Hash(Course.Cell,32),Over=Stone::Hash(Course.Cell+1,32);
    const double Brow=.5*Under+.6*Course.Local,Tread=.5*Over+.6*(Course.Local-1.);
    const double Bed=FMath::Lerp(Under,Over,Course.Side),Ledge=.25+.75*Stone::Ease(-.5,.5,Patina);

    // Frost plucks 4-11 m facets out of weak slabs, weak sheets and exposed edges. Keep is
    // the sound rock left over each facet; where it runs out, the facet is the surface.
    const SnowRock::FSlabs Pluck=SnowRock::Slabs(
        SnowRock::Upright(Face,.559,.829,.27,.35*Runnel-2.6*FoldB,7.6,.52,47),
        SnowRock::Upright(Face,-.802,.597,-.21,2.3*FoldA-.35*Runnel,6.4,.46,48),49);
    const double Keep=.09+.26*Master.Tone+.16*Bed+.66*Pluck.Relief+.08*Runnel-.1*Stone::Unit(Face.Crown);
    const double Pocket=Stone::Ease(0.,.14,-Keep),Loose=.3+.7*Pocket;
    const double Carve=FMath::Max(-Keep,0.)+FMath::Square(FMath::Max(.06-FMath::Abs(Keep),0.))/.24;

    // Seams cut in and darken; worn shoulders stay proud and pale.
    const double Seam=FMath::Max3(FMath::Max(Master.Open*(.8+.2*Bed),.45*Master.Foot),
        Loose*FMath::Max(.55*Pluck.Open,.35*Pluck.Foot),
        Ledge*FMath::Max(.45*Course.Open,.35*SnowRock::Lip(Course,Brow-Tread,-1.)));
    const double Worn=FMath::Max3(Master.Worn,
        FMath::Max(Loose*Pluck.Worn,.7*(1.-Stone::Ease(0.,.08,FMath::Abs(Keep)))),
        .8*Ledge*SnowRock::Lip(Course,Brow-Tread,1.));
    const double Raised=.66+.44*Master.Relief+.22*Ledge*FMath::Lerp(Brow,Tread,Course.Side)+.07*Pluck.Relief
        +.06*Scour+.06*Runnel+.025*Band+.07*Face.Crown-Carve-.4*Seam;
    const double Depth=Stone::Ease(0.,1.,Raised);

    // Blue-black heart, slate to mauve-grey faces, pale edges with a trace of the Base.
    const FLinearColor Night=Stone::Ink(0x2B3148);
    const FLinearColor Frost=Stone::Mix(Stone::Ink(0x9694A2),Face.Base,.3);
    const double Sound=Stone::Ease(-.8,.9,.7*Master.Tone+.2*Pluck.Tone+.45*Patina+.25*Scour+.2*FoldA);
    FLinearColor Pigment=Stone::Mix(Stone::Ink(0x525A74),Stone::Ink(0x6E6671),Sound);
    Pigment=Stone::Mix(Pigment,Frost,.32*Worn*(.75+.25*Scour)+.1*Stone::Ease(.1,.85,Band)
        +.12*Stone::Ease(.1,.85,Runnel)+.1*Stone::Unit(Face.Crown)+.1*Stone::Ease(.3,.8,Face.N.Z));
    Pigment=Stone::Mix(Pigment,Night,.18*Stone::Ease(.1,.85,-Band)+.28*Stone::Ease(.1,.85,-Runnel)
        +.1*Pocket+.14*Stone::Unit(-Face.Crown));
    Pigment=Stone::Mix(Pigment,Night,FMath::Max(.42*(1.-Stone::Ease(.03,.48,Depth)),.45*Seam));
    Pigment.A=Face.Base.A;
    return {Depth,Pigment};
}
}
