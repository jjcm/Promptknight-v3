#include "NightRockFace.h"

// Tea Terraces: one mass of warm gray-green karst limestone, cut by steep
// joints into leaning slabs and stepped by tilted bedding breaks. Some blocks
// have fallen out and left hollows under a brow. Joints open into fissures in
// a few tall belts and recessed joins; elsewhere the slabs simply overlap.
namespace ShoalArt
{
namespace TeaRock
{
struct FRoot
{
    int32 Id;
    double LX,LY;  // lean of this slab's face, -1..1
    double DX,DY;  // offset of the sample from the root, in slab pitches
    double Range;  // squared length of that offset
};

struct FSlab
{
    double Rise=0.;   // face height before the joints are cut
    double Lip=0.;    // worn brow just above a break
    double Shelf=0.;  // weathered ledge just below one
    double Tone=0.;   // mineral tone, -1..1
};

// Face height of one block. About one in five has fallen out, fewer on firm rock.
inline double Level(double Cast,double Firm)
{
    return FMath::Lerp(.2,.71+.15*Cast,Stone::Ease(-.72,-.48,Cast+Firm));
}

inline FSlab Slab(const FRoot& Root,double Z,double Firm)
{
    constexpr double Storey=14.;
    const double Phase=Stone::Hash(Root.Id,-905);
    const double Course=Z/Storey+.3*(Root.LY*Root.DX-Root.LX*Root.DY)+.5*Phase;
    const int32 K=int32(FMath::FloorToInt(Course+.5));
    // Metres above the nearest break. K never changes within 3 m of it, so
    // every profile of S has to close inside 3 m to stay continuous.
    const double S=(Course-K-.28*Stone::Hash(Root.Id,K))*Storey;
    const double Under=Stone::Hash(Root.Id,K+300),Over=Stone::Hash(Root.Id,K+301);
    const double Low=Level(Under,Firm),High=Level(Over,Firm);
    const double Bite=Stone::Ease(-.3,.85,Stone::Hash(Root.Id,K+600));
    const double Cross=Stone::Ease(-.4,.4,S);
    // Undercut: a short brow above the break, a long worn slope below it.
    const double Notch=S>0. ? 1.-Stone::Ease(0.,.7,S) : 1.-Stone::Ease(0.,2.6,-S);
    FSlab Out;
    Out.Rise=(FMath::Lerp(Low,High,Cross)+.08*Phase
        +.55*(Root.LX*Root.DX+Root.LY*Root.DY))*(1.-.7*Bite*Notch);
    Out.Lip=Stone::Unit(.6*Bite+1.2*(High-Low))*Stone::Ease(.1,.7,S)*(1.-Stone::Ease(.8,2.2,S));
    Out.Shelf=Stone::Unit(.6*Bite+1.2*(Low-High))*Stone::Ease(0.,.7,-S)*(1.-Stone::Ease(1.,2.6,-S));
    Out.Tone=FMath::Lerp(Under,Over,Cross);
    return Out;
}
}

FCarving TeaFace(const FRockFace& Face)
{
    constexpr double Pitch=8.5;
    const double X=Face.P.X,Y=Face.P.Y,Z=Face.P.Z;

    // Long swells bend the joint planes and gather slabs into buttresses.
    const double Swell=Stone::Noise(X*.055+Z*.016,Y*.055-Z*.021);
    const double Drift=Stone::Noise(Y*.049-Z*.018+41.7,X*.049+Z*.013+17.9);
    const double U=.88*X+.47*Y+.15*Z+3.4*Swell;
    const double V=.88*Y-.47*X-.2*Z+3.4*Drift;

    // Tall belts where joints have weathered open and more blocks fall out.
    const double Belt=Stone::Noise(U*.085+7.3,V*.085+Z*.012+23.1);
    const double Open=Stone::Ease(0.,.55,Belt-.35*Face.Crown);
    const double Firm=.35*Face.Crown-.2*Belt;

    // The four roots around the sample. A jitter of .18 keeps every other root
    // at least .28 farther than the nearest, in squared pitches, so any profile
    // of that difference has to close by .28 to stay continuous between cells.
    const double QX=U/Pitch,QY=V/Pitch;
    const int32 I=int32(FMath::FloorToInt(QX)),J=int32(FMath::FloorToInt(QY));
    TeaRock::FRoot Roots[4];
    double Near=1.e9,Next=1.e9,Sum=0.;
    for(int32 C=0;C<4;++C)
    {
        const int32 CI=I+(C&1),CJ=J+(C>>1);
        TeaRock::FRoot& Root=Roots[C];
        Root.Id=CI*71+CJ*1013;
        Root.LX=Stone::Hash(CI,CJ); Root.LY=Stone::Hash(CI+4099,CJ);
        Root.DX=QX-CI-.18*Root.LX; Root.DY=QY-CJ-.18*Root.LY;
        Root.Range=Root.DX*Root.DX+Root.DY*Root.DY;
        Next=FMath::Min(Next,FMath::Max(Near,Root.Range));
        Near=FMath::Min(Near,Root.Range);
    }

    // Overlap neighbouring slabs across a bevel of about a metre.
    TeaRock::FSlab Rock;
    for(const TeaRock::FRoot& Root:Roots)
    {
        const double T=Stone::Unit(1.-(Root.Range-Near)/.12),W=T*T;
        if(W<=0.) continue;
        const TeaRock::FSlab One=TeaRock::Slab(Root,Z,Firm);
        Rock.Rise+=W*One.Rise; Rock.Tone+=W*One.Tone;
        Rock.Lip+=W*One.Lip; Rock.Shelf+=W*One.Shelf;
        Sum+=W;
    }
    const double Fit=1./Sum;  // the nearest root always weighs 1

    // Joints run from about .9 m wide where closed to 2.2 m as open fissures.
    const double Gap=Next-Near;
    const double Joint=1.-Stone::Ease(0.,FMath::Lerp(.11,.26,Open),Gap);

    // Broad planes meet in shallow creases. These gather near the belts and
    // leave calm faces between them.
    const double Patch=Stone::Noise(X*.11+Z*.06+2.8,Y*.11-Z*.08+13.5);
    const double Cleave=Stone::Noise(U*.22+Z*.02+3.1,V*.22+Z*.1+8.6);
    const double Crease=(1.-FMath::Min(4.5*FMath::Abs(Cleave),1.))*Stone::Ease(-.6,.5,.7*Belt+.6*Patch);
    const double Dress=FMath::Abs(Stone::Noise(U*.5+Z*.12+5.2,V*.5-Z*.17+9.4));

    double Depth=Rock.Rise*Fit+.08*Swell+.06*Face.Crown-.2*Crease+.09*Dress;
    Depth=Stone::Unit(Depth*(1.-FMath::Lerp(.14,.97,Open)*Joint));

    // Unlit pigment, driven by the same relief: pale worn edges, olive recesses.
    FLinearColor Pigment=Stone::Mix(Stone::Mix(Stone::Ink(0xA9AB9E),Face.Base,.35),
        Stone::Ink(0xBDB49C),.5+.24*Rock.Tone*Fit+.22*Drift+.16*Cleave);
    const double Rim=(1.-Stone::Ease(.1,.27,Gap))*Stone::Ease(-.5,.5,Patch);
    const double Wear=Stone::Ease(.5,.95,Depth)*Stone::Unit(Rim+.7*Rock.Lip*Fit+.3*Stone::Unit(Face.Crown));
    Pigment=Stone::Mix(Pigment,Stone::Ink(0xD6CEB6),.5*Wear);
    const double Damp=1.-Stone::Ease(0.,.34,Depth)+.3*Joint*Joint+.2*Crease*Crease;
    Pigment=Stone::Mix(Pigment,Stone::Ink(0x5C6259),.8*Stone::Unit(Damp));

    // Moss settles on shoulders, ledges and fissures, thicker on one side.
    const double Moss=Stone::Ease(.4,1.05,Stone::Ease(.42,.82,Face.N.Z)+.6*Rock.Shelf*Fit
        +.2*Open*Joint+.42*Patch+.14*Face.N.Y);
    Pigment=Stone::Mix(Pigment,Stone::Ink(0x86A042),.7*Moss);
    return {Depth,Pigment};
}
}
