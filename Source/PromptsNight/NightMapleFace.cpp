#include "NightRockFace.h"

// Maple Vale: long piers of jointed sandstone crossed by dipping rust seams.
// Relief and pigment are read from the same fixed world fields, in metres.
namespace ShoalArt
{
namespace MapleRock
{
// An uneven run of blocks between jittered knots, none narrower than .32 of
// the pitch. Each plane sets off from the far side of the last edge, so
// neighbours overlap either way; a bevel after the knot keeps it continuous.
struct FCourse
{
    double Near,Far;  // metres past the lower knot, metres short of the upper
    double Low,High;  // character of those knots, -1..1
    double Level;     // tilted plane of this block, -1..1
    int32 Id;
};

inline FCourse Course(double Along,double Pitch,int32 Seed)
{
    const double S=Along/Pitch;
    const int32 K=int32(FMath::FloorToInt(S+.5));
    const double Knot=K+.34*Stone::Hash(K,Seed);
    const int32 Id=S<Knot?K-1:K;
    const double A=Id==K?Knot:Id+.34*Stone::Hash(Id,Seed);
    const double B=Id==K?Id+1+.34*Stone::Hash(Id+1,Seed):Knot;
    FCourse Out;
    Out.Near=(S-A)*Pitch; Out.Far=(B-S)*Pitch;
    Out.Low=Stone::Hash(Id,Seed+57); Out.High=Stone::Hash(Id+1,Seed+57);
    const double Plane=FMath::Lerp(-.8*Out.Low,Out.High,(S-A)/(B-A));
    Out.Level=FMath::Lerp(Out.Low,Plane,Stone::Unit(Out.Near/.9));
    Out.Id=Id;
    return Out;
}

struct FStrike
{
    double Plane=0.;  // offset of piers, slabs and blocks, about -1..1
    double Cleft=0.;  // open master joint, 0..1
    double Crack=0.;  // short parting held inside one slab, 0..1
    double Flute=0.;  // water-worn channel to swell, -1..1
};

// A master joint: splayed shoulders falling into a crisp throat.
inline double Cleave(double Distance,double Rank)
{
    const double Open=Stone::Ease(-.6,.7,Rank);
    return Open*(.28*Stone::Unit(1.-Distance/3.6)+.72*Stone::Unit(1.-Distance/(.55+.5*Open)));
}

inline double Parting(double Distance,double Rank)
{
    return Stone::Ease(-.2,.8,Rank)*Stone::Unit(1.-Distance/.75);
}

// One family of vertical joints. Piers run the full height of the cliff; slabs
// are dealt afresh for each pair of beds, so Held must reach 0 between pairs.
inline FStrike Strike(double U,double Rise,double Held,int32 Pair,int32 Seed)
{
    const FCourse Pier=Course(U,16.5,Seed);
    const FCourse Slab=Course(U,6.3,Seed+200+Pair*3);
    const FCourse Block=Course(Rise+Slab.Low*(5.+.3*Slab.Near),7.6,Seed+900+Pair*31+Slab.Id);
    const double Inside=Held*Stone::Unit(FMath::Min(Slab.Near,Slab.Far)/.9);
    FStrike Out;
    Out.Flute=Stone::Noise(U*.31,Rise*.12);
    Out.Plane=.34*Pier.Level+.66*Held*Slab.Level+.15*Inside*Block.Level;
    Out.Cleft=FMath::Max(Cleave(Pier.Near,Pier.Low),Cleave(Pier.Far,Pier.High))*Stone::Unit(.84+.32*Out.Flute);
    Out.Crack=Inside*FMath::Max(Parting(Block.Near,Block.Low),Parting(Block.Far,Block.High));
    return Out;
}

// Joints keep their full depth on diagonal walls, where both families meet.
inline void Merge(FStrike& Wall,const FStrike& Part,double Weight)
{
    Wall.Plane+=Part.Plane*Weight;
    Wall.Flute+=Part.Flute*Weight;
    Wall.Cleft=FMath::Max(Wall.Cleft,Part.Cleft*FMath::Min(1.,2.*Weight));
    Wall.Crack=FMath::Max(Wall.Crack,Part.Crack*Weight);
}
}

FCarving MapleFace(const FRockFace& Face)
{
    const double X=Face.P.X,Y=Face.P.Y,Z=Face.P.Z;
    const double Swell=Stone::Noise(X*.023+Z*.007,Y*.023-Z*.006);
    const double Wave=Stone::Noise(X*.11+Z*.047+19.3,Y*.11-Z*.039-7.1);

    // Beds dip gently across the vale and sag with its largest masses.
    const double Rise=Z+X*.045-Y*.03+Swell*1.8+Wave*.45;
    const double Vein=Stone::Noise(Rise*.37,X*.017+Y*.013);
    const MapleRock::FCourse Bed=MapleRock::Course(Rise,12.,11);
    const double Thick=Bed.Near+Bed.Far;
    const double Lower=Stone::Ease(-.6,.35,Bed.Low),Upper=Stone::Ease(-.6,.35,Bed.High);

    // Soft iron seams undercut the harder bed above. Where the mass recedes,
    // the same notch reaches down the wall as a broad, shallow alcove.
    const double Hollow=Stone::Ease(.05,.7,-Swell);
    const double Brow=Lower*(1.-Stone::Ease(.1,1.,Bed.Near));
    const double Notch=FMath::Max(Brow,Upper*Stone::Unit(1.-Bed.Far/FMath::Min(2.4+6.2*Hollow,Thick)));
    const double Seam=FMath::Max(Brow,Upper*(1.-Stone::Ease(.7,2.2+1.1*Upper,Bed.Far)));

    // Two fixed joint families; the wall's aspect only weights them.
    const double A=Face.N.X*.956+Face.N.Y*.292,B=Face.N.Y*.956-Face.N.X*.292;
    const double Turn=Stone::Ease(-.3,.3,(B*B-A*A)/(A*A+B*B+.01));
    const double Held=Stone::Unit(((Bed.Id&1)!=0?Bed.Far:Bed.Near)/1.2);
    const double Drift=Swell*2.6+Wave*.6+Bed.Level*.7;
    MapleRock::FStrike Wall;
    if(Turn>0.) MapleRock::Merge(Wall,MapleRock::Strike(X*.956+Y*.292+Drift,Rise,Held,Bed.Id>>1,101),Turn);
    if(Turn<1.) MapleRock::Merge(Wall,MapleRock::Strike(Y*.956-X*.292+Drift,Rise,Held,Bed.Id>>1,401),1.-Turn);

    // Steep stone carries the open joints; gentler stone wears into benches.
    const double Steep=1.-Stone::Ease(.6,.94,Face.N.Z),Edge=FMath::Clamp(Face.Crown,-1.,1.);
    const double Cleft=Wall.Cleft*Steep,Crack=Wall.Crack*(.4+.6*Steep);
    const double Mass=.62+(.27+.17*Steep)*Wall.Plane-(.21-.08*Steep)*Bed.Level
        +.07*Swell+.055*Wall.Flute-(.08-.035*Steep)*Vein+.1*Edge;
    FCarving Out;
    Out.Depth=Stone::Unit(Mass)*(1.-.92*Cleft)*(1.-(.46+.14*Hollow)*Notch)*(1.-.24*Crack);

    // Linear albedo from the guide. Value follows exposure, never a light.
    const FLinearColor Honey(.644f,.361f,.150f);  // D2A26C worn shoulders
    const FLinearColor Ochre(.546f,.283f,.078f);  // C3914F golden stone
    const FLinearColor Umber(.209f,.082f,.038f);  // 7E5137 joints and recesses
    const FLinearColor Iron(.402f,.078f,.026f);   // AA4F2D rust seams
    const double Worn=.42*Stone::Ease(.58,.98,Out.Depth)+.2*Stone::Unit(Edge);
    const double Recess=.7*(1.-Stone::Ease(.04,.6,Out.Depth));
    const double Wash=Upper*Stone::Unit(1.-Bed.Far/FMath::Min(8.,Thick))
        *FMath::Max(.5*Stone::Ease(.1,.75,Vein),.3*Stone::Ease(.15,.8,-Wall.Flute));
    FLinearColor Tint=Stone::Mix(Face.Base,Ochre,.28+.26*Swell);
    Tint=Stone::Mix(Tint,Vein>0.?Umber:Honey,.17*FMath::Abs(Vein));
    Tint=Stone::Mix(Tint,Honey,Worn);
    Tint=Stone::Mix(Tint,Umber,FMath::Max(Recess,.32*Crack));
    Out.Pigment=Stone::Mix(Tint,Iron,FMath::Max(Seam,Wash)*(.74+.12*Wave)*(1.-.55*Cleft));
    return Out;
}
}
