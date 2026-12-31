#include "NightRockFace.h"

// Blossom Wood: one mass of smoky-violet igneous rock. Two steep fracture sets part the wall into broad
// tilted columns, cross breaks stagger inside each, and dipping beds show where blocks have spalled.
namespace ShoalArt
{
namespace BloomRock
{
// The slab between two irregularly spaced fractures.
struct FSlab
{
    int32 Id;      // low-side fracture, names the slab
    double Level;  // planar face in -1..1, falling further into open fractures
    double Body;   // 0 along a fracture, 1 on the open face
    double Rim;    // worn arris on the standing side of a step
    double Vein;   // warm mineral sealing a closed fracture
};

// Shapes a slab Away metres from one fracture, where its own face Here meets a neighbour's face Past.
// Both sides arrive at the lower face less the same opening: slabs overlap in a step and never tear.
inline void Bevel(FSlab& Slab,double Away,double Here,double Past,double Gate,double Soft)
{
    if (Away>=3.) return;  // every profile below has settled by here
    const double Open=FMath::Abs(Gate);
    const double Drop=FMath::Max(Here-Past,0.)+2.2*Stone::Ease(.3,.95,Open);
    const double Reach=Soft*(.5+.22*Drop);
    const double Run=Stone::Unit((Away-.1)/Reach);
    Slab.Level-=Drop*(1.-Run*Run*(2.2-1.2*Run));  // coved foot, crisp shoulder
    Slab.Body*=Stone::Ease(.1,1.7,Away);
    Slab.Rim+=Stone::Ease(.5,2.2,Drop)*Stone::Ease(.5*Reach,Reach,Away)*Stone::Ease(Reach+1.,Reach+.2,Away);
    Slab.Vein+=Stone::Ease(.42,.24,Open)*Stone::Ease(.6,.15,Away);
}

// Slabs span .44 to 1.56 of Pitch. Keep Pitch above 7 m so the bevels of opposite edges cannot meet.
inline FSlab Split(double Along,double Pitch,int32 Seed)
{
    const double Q=Along/Pitch;
    const int32 Closest=int32(FMath::FloorToInt(Q+.5));
    const int32 Id=(Q<Closest+.28*Stone::Hash(Closest,Seed))?Closest-1:Closest;
    const double GateLow=Stone::Hash(Id,Seed),GateHigh=Stone::Hash(Id+1,Seed);
    const double Low=Q-Id-.28*GateLow,High=Id+1+.28*GateHigh-Q;
    const double FaceLow=Stone::Hash(Id,Seed+1),FaceHigh=Stone::Hash(Id+1,Seed+2);
    FSlab Slab{Id,FMath::Lerp(FaceLow,FaceHigh,Low/(Low+High)),1.,0.,0.};
    Bevel(Slab,Low*Pitch,FaceLow,Stone::Hash(Id,Seed+2),GateLow,1.);
    Bevel(Slab,High*Pitch,FaceHigh,Stone::Hash(Id+1,Seed+1),GateHigh,1.35);
    return Slab;
}
}

FCarving BloomFace(const FRockFace& Face)
{
    // Fracture directions are fixed in the world; the normal only weighs how squarely each cuts this wall.
    constexpr double Cos=.829,Sin=.559;
    const double U=Cos*Face.P.X+Sin*Face.P.Y,V=Cos*Face.P.Y-Sin*Face.P.X,Z=Face.P.Z;
    const double CutU=1.-FMath::Square(FMath::Square(Cos*Face.N.X+Sin*Face.N.Y));
    const double CutV=1.-FMath::Square(FMath::Square(Cos*Face.N.Y-Sin*Face.N.X));

    const double Mass=Stone::Noise(U/36.+Z/47.,V/36.-Z/61.);                         // sound and weak zones
    const double Bend=Stone::Noise(V/23.-Z/41.+3.7,U/23.+Z/33.-8.2);                 // slow flex in every plane
    const double Chip=Stone::Noise(U/4.4+Z/6.3+.9*Bend,V/4.4-Z/5.2-.9*Mass);         // broad conchoidal scoops
    const double Wash=Stone::Noise(U/2.3+Z/19.+.8*Bend,V/2.3-Z/27.-.8*Bend);         // upright flutes, any facing
    const double Bed=Stone::Noise((U-.7*V)/19.+Z/43.,(Z+.19*U-.13*V+1.7*Bend)/1.9);  // long dipping strata

    const double Sway=3.5*Mass+2.2*Bend+.35*Chip;
    const BloomRock::FSlab SetU=BloomRock::Split(U+.11*Z+Sway,15.,17);
    const BloomRock::FSlab SetV=BloomRock::Split(V-.08*Z-Sway,11.5,53);
    const int32 Column=SetU.Id*157+SetV.Id*89;
    const double Dip=.3*Stone::Hash(Column,5);
    const BloomRock::FSlab Tier=BloomRock::Split(Z+Dip*(U+V)+1.1*Bend+.3*Chip,12.,Column+401);
    const double Shell=SetU.Body*SetV.Body;  // cross breaks die into the upright joints that bound them

    const double Blocks=.26*(CutU*SetU.Level+CutV*SetV.Level)+.19*Shell*Tier.Level;
    const double Hollow=Stone::Ease(.1,.75,Mass-.3*Face.Crown-1.3*Blocks);  // weak zones lose their low blocks
    const double Frame=.65+.05*Face.Crown-.2*Hollow+(1.-.35*Hollow)*Blocks;
    const double Bare=Stone::Ease(.58,.2,Frame);
    const double Crack=Stone::Ease(.24,.02,FMath::Abs(Wash))*Stone::Ease(-.15,.35,Bend)*Shell*Tier.Body*(1.-Bare);
    const double Raw=2.6*(Frame-.5+(.05+.17*Bare)*(Stone::Ease(-.3,.3,Bed)-.5)
        +.26*(.36-FMath::Abs(Chip))+.08*Wash-.11*Crack);
    const double Depth=.5+.5*Raw/FMath::Sqrt(1.+Raw*Raw);  // eases into 0 and 1, so no clipped plateaus

    // Linear albedo matched to the guide, sRGB alongside. Literals keep the decode out of every sample.
    const FLinearColor Plum(.1620f,.1248f,.1500f);    // 70636C open faces
    const FLinearColor Dusk(.0762f,.0648f,.0976f);    // 4E4858 recesses
    const FLinearColor Umber(.2051f,.1384f,.1274f);   // 7D6864 warm beds
    const FLinearColor Lilac(.3763f,.3050f,.3712f);   // A596A4 worn edges
    const FLinearColor Lichen(.2086f,.1946f,.0762f);  // 7E7A4E ledge lips
    const FLinearColor Amber(.3813f,.2016f,.0648f);   // A67C48 sealed joints

    // Every tint follows a relief field above, never a light direction.
    const double Wear=.42*Stone::Unit(CutU*SetU.Rim+CutV*SetV.Rim+Shell*Tier.Rim)+.2*Stone::Ease(.2,.9,Face.Crown);
    const double Seal=Stone::Unit(CutU*CutU*SetU.Vein+CutV*CutV*SetV.Vein)*Stone::Ease(-.15,.35,Mass+.7*Chip);
    const double Lip=Stone::Ease(.4,.7,Face.N.Z)*Stone::Ease(.05,.6,Face.Crown)*Stone::Ease(-.2,.5,Wash);
    FLinearColor Rock=Stone::Mix(Plum,Face.Base,.05+.24*Stone::Ease(.5,.92,Depth)+.34*Stone::Ease(.5,.85,Face.N.Z));
    Rock=Stone::Mix(Rock,Umber,(.1+.34*Bare)*Stone::Ease(-.1,.5,Bed));
    Rock=Stone::Mix(Rock,Dusk,.54*Stone::Ease(.42,.1,Depth)+.14*Hollow+.18*Stone::Ease(.1,.7,-Wash)+.16*Crack);
    Rock=Stone::Mix(Rock,Lilac,Wear*Stone::Ease(.32,.66,Depth));
    Rock=Stone::Mix(Rock,Lichen,.24*Lip);
    Rock=Stone::Mix(Rock,Amber,.72*Seal);
    Rock.A=Face.Base.A;
    return {Depth,Rock};
}
}
