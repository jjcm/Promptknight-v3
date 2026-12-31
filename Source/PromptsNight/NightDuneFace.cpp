#include "NightRockFace.h"

namespace ShoalArt
{
// Saffron Dunes: one deep pile of wind-laid sandstone. Flutes and joints run the
// full height of a wall, and thick, gently sagging beds cross them unbroken. Each
// bed has worn back by its own amount, so neighbours meet as heavy lips over rusty
// hollows or as sandy treads, while sound buttress fronts stay broad and calm.
namespace DuneRock
{
struct FParting
{
    int32 Bed;    // the bed resting on this bedding plane
    double Rise;  // metres above the plane, negative in the bed below
};

// Nearest of the jittered bedding planes. Beds are 2.2 to 9 m thick, so a profile
// that settles within 1.1 m of its plane stays continuous where planes hand over.
static FParting FindParting(double Level)
{
    constexpr double Thickness=5.6;
    const double T=Level/Thickness;
    const int32 I=int32(FMath::FloorToInt(T));
    const double Sole=I+.3*Stone::Hash(I,211);
    const double Cap=I+1+.3*Stone::Hash(I+1,211);
    const bool bCap=T+T>Sole+Cap;
    return {bCap?I+1:I,(T-(bCap?Cap:Sole))*Thickness};
}

// How much of one bed still stands here: 1 is a sound face, 0 the back of a wind
// scooped hollow. A worn joint of its own splits the face into two offset planes.
static double Standing(int32 Bed,double Hard,double Mass,double U,double V)
{
    using Stone::Ease;
    const double Local=Stone::Noise(U/14.+5.37*Bed,V/14.-3.71*Bed);
    const double Hold=Mass+.48*Local+.28*Hard;
    const double Shell=.55*Ease(-.34,-.22,Hold)+.45*Ease(-1.,.3,Hold);
    const double Split=Stone::Unit(1.-FMath::Abs(Local-.22)/.2);
    return Shell*(.84+.16*Ease(.1,.34,Local))*(1.-.28*Split*Split);
}
}

FCarving DuneFace(const FRockFace& Face)
{
    using Stone::Unit;
    using Stone::Ease;
    using Stone::Hash;
    using Stone::Noise;
    using Stone::Mix;

    // Plan fields use X and Y together, so a wall on any bearing cuts through real
    // flutes and joints. The slow sway keeps their edges from running dead plumb.
    const FVector& P=Face.P;
    const double Crown=FMath::Clamp(Face.Crown,-1.,1.);
    const double Sag=Noise(P.X/61.+3.7,P.Y/61.-8.2);
    const double Sway=1.9*FMath::Sin(.13*P.Z+2.2*Sag);
    const double U=.891*P.X-.454*P.Y+Sway;
    const double V=.454*P.X+.891*P.Y-.7*Sway;
    const double Flute=Noise(U/22.,V/22.);
    const double Joint=Noise((P.X-Sway)/25.+17.3,(P.Y+.6*Sway)/25.-5.9);
    const double Weather=Noise((U+.55*P.Z)/7.5-3.1,(V-.45*P.Z)/7.5+6.4);
    const double Scoop=Ease(-.15,-.85,Flute);
    const double Calm=Ease(-.35,.45,Flute);

    // Bedding sags across the region and drapes over every flute and buttress.
    const double Level=P.Z+3.2*Sag+.9*Flute+.35*Weather;
    const DuneRock::FParting Parting=DuneRock::FindParting(Level);
    const double Rise=Parting.Rise;
    const double HardLower=Hash(Parting.Bed-1,67);
    const double HardUpper=Hash(Parting.Bed,67);

    // Hollows close into a rounded hood just below the bed that roofs them. A proud
    // upper bed overhangs with a firm lip; a worn one steps back as a soft tread.
    const double Mass=.62*Flute+.34*Crown+.12*Weather;
    const double Hood=.12*Ease(-1.1,-.1,Rise);
    const double Lower=DuneRock::Standing(Parting.Bed-1,HardLower,Mass+Hood,U,V);
    const double Upper=DuneRock::Standing(Parting.Bed,HardUpper,Mass,U,V);
    const double Lip=Upper-Lower;
    const double Body=Lower+Lip*(Lip>0.?Ease(-.34,.34,Rise):Ease(-.25,1.05,Rise));

    // Thin strata, through-going joints, tight partings and the undercut below a lip.
    const double Lamina=Noise(Level/2.3,1.2*Flute+1.4*Joint+41.3);
    const double Rib=Ease(-.38,.38,Lamina)-.5;
    const double Slab=Ease(-.08,.08,Joint);
    const double Seam=Body*FMath::Square(Unit(1.-FMath::Abs(Joint)/.11))*(.6+.4*Weather);
    const double Crease=FMath::Square(.5+.5*Hash(Parting.Bed,131))*(1.-.5*Calm)
        *Ease(-.6,0.,Rise)*Ease(.6,0.,Rise);
    const double Notch=Unit(Lip)*Ease(-1.1,-.3,Rise)*Ease(.15,-.25,Rise);
    const double Skirt=Ease(.52,.86,Face.N.Z+.06*Weather);
    const double Carved=.10+.60*Body+.15*Slab+.18*(1.-.4*Calm)*Rib+.09*Crown
        -.12*Scoop-.24*Seam-.13*Notch-.14*Crease;
    const double Depth=Ease(-.05,1.05,FMath::Lerp(Carved,.5,.5*Skirt));

    // Linear pigments from the guide with its warm sunlight taken back out.
    const float Alpha=Face.Base.A;
    const FLinearColor Peach(.745f,.392f,.168f,Alpha);  // E0A872, bleached hard beds
    const FLinearColor Rust(.434f,.076f,.030f,Alpha);   // B04E30, sheltered stone
    const FLinearColor Umber(.270f,.080f,.040f,Alpha);  // 8E5038, joints and partings
    const FLinearColor Sand(.791f,.434f,.068f,Alpha);   // E6B04A, blown skirts

    // Hard beds weather pale and soft ones rusty, using the masks that carved them.
    const double Tone=.8*FMath::Lerp(HardLower,HardUpper,Ease(-.45,.45,Rise))
        +.55*Lamina+.25*(Slab-.5);
    FLinearColor Pigment=Mix(Face.Base,Rust,.12+.5*Ease(-.25,-1.3,Tone));
    Pigment=Mix(Pigment,Peach,.8*Ease(.15,1.25,Tone)+.3*Ease(.25,.95,Crown));
    Pigment=Mix(Pigment,Rust,.8*Unit(Ease(.2,1.,1.-Body)+.35*Scoop
        +.6*Ease(-.15,-.85,Crown)));
    Pigment=Mix(Pigment,Umber,.5*Seam+.55*Crease+.35*Notch);

    // Lips wear to a pale nose, and blown sand settles on treads and easier slopes.
    const double Shelf=FMath::Abs(Lip)*Ease(-.2,.3,Rise)*Ease(1.1,.5,Rise);
    Pigment=Mix(Pigment,Lip>0.?Peach:Sand,.5*Shelf);
    Pigment=Mix(Pigment,Sand,.75*Skirt);
    Pigment*=float(1.+.07*Lamina+.05*Weather);
    Pigment.A=Alpha;
    return {Depth,Pigment};
}
}
