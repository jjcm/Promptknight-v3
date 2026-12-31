#include "NightRockFace.h"

// Goldwind Downs: one thick body of honey-white chalk. Upright joints part it into broad
// wind-rounded buttresses; gently dipping hard beds leave cream lips over scooped hollows.
namespace ShoalArt
{
namespace GoldRock
{
// A point between two neighbouring partings of one irregular family. How far a parting has
// opened belongs to the parting, not the cell, so the rock on both sides meets at one depth.
struct FSpan
{
    double Low,High;        // metres past the lower parting and short of the upper one
    double LowCut,HighCut;  // 0 tight .. 1 gaping
    double Width;           // metres, never below 0.42 of the pitch
    int32 Id;
};

inline FSpan Span(double Metres,double Pitch,int32 Key)
{
    const double U=Metres/Pitch;
    int32 Cell=int32(FMath::FloorToInt(U));
    double A=Stone::Hash(Cell,Key),B=Stone::Hash(Cell+1,Key);
    if(U<Cell+.29*A) { B=A; A=Stone::Hash(--Cell,Key); }
    else if(U>=Cell+1+.29*B) { A=B; B=Stone::Hash(++Cell+1,Key); }
    const double Low=(U-Cell-.29*A)*Pitch,High=(Cell+1+.29*B-U)*Pitch;
    return {Low,High,.5+.5*A,.5+.5*B,Low+High,Cell};
}

// A worn arris: the face breaks into a planar chamfer, then drops into the parting. It is
// whole again after 2.3 widths, inside even the narrowest cell.
inline double Edge(double Distance,double Width)
{
    const double T=Stone::Unit(Distance/Width);
    return .4*Stone::Unit(Distance/(2.3*Width))+.6*T*(.4+.6*T);
}

// Rubbed, paler stone along that chamfer: zero out on the face and down in the joint.
inline double Rub(double Arris)
{
    return Stone::Ease(.62,.8,Arris)*Stone::Ease(0.,.2,1.-Arris);
}

// Leaves a bed parting steeply, rounds over at Rise metres and relaxes to nothing by Fade.
inline double Swing(double Distance,double Rise,double Fade)
{
    const double T=Stone::Unit(Distance/Rise);
    return T*(2.-T)*(1.-Stone::Ease(Rise,Fade,Distance));
}
}

FCarving GoldFace(const FRockFace& Face)
{
    const FVector& P=Face.P;
    const FVector& N=Face.N;

    // 38m masses choose which stretches stay calm and which the weather has opened. A shorter
    // swell bends beds and joints together, so nothing runs ruler straight.
    const double Mass=Stone::Noise(P.X*.026+P.Z*.009+3.7,P.Y*.026-P.Z*.012-8.2);
    const double Swell=Stone::Noise(P.X*.068-P.Z*.031-5.4,P.Y*.068+P.Z*.037+19.6);
    const double Worn=Stone::Unit(.5-.8*Mass-.25*Face.Crown);
    const double Steep=1.-Stone::Ease(.62,.92,N.Z);

    // Hard beds dip across the whole region and wrap every orientation. Each begins at a lip,
    // and the softer rock directly beneath that lip is scooped away.
    const double Level=P.Z+.058*P.X-.034*P.Y+1.4*Swell;
    const double Layer=Stone::Noise(Level*.58,(P.X-P.Y)*.013+41.);
    const GoldRock::FSpan Bed=GoldRock::Span(Level,9.5,409);
    const double Bench=GoldRock::Edge(Bed.Low,.6)*GoldRock::Edge(Bed.High,.6);
    const double Nose=Steep*Stone::Ease(.3,.85,Bed.LowCut+.6*Worn-.2)
        *GoldRock::Swing(Bed.Low,.6,FMath::Min(.9*Bed.Width,5.5));
    const double Hollow=Steep*Stone::Ease(.3,.85,Bed.HighCut+.6*Worn-.2)
        *GoldRock::Swing(Bed.High,.75,FMath::Min(.8*Bed.Width,6.5));

    // Three vertical joint sets, sixty degrees apart. A wall shows only the one or two that truly
    // cut across it, so any orientation gets upright structure from the same fixed planes.
    static constexpr double Sets[3][3]={{.956,.292,.050},{.225,.974,-.043},{-.731,.682,.028}};
    double Cross[3],Power=0.;
    for(int32 K=0;K<3;++K)
    {
        const double Side=N.X*Sets[K][1]-N.Y*Sets[K][0];
        Cross[K]=Steep*Stone::Ease(.25,.75,Side*Side/(N.X*N.X+N.Y*N.Y+.02));
        Power+=Cross[K]*Cross[K];
    }
    const double Even=1./FMath::Sqrt(FMath::Max(1.,Power));

    double Body=0.,Solid=1.,Block=0.,Grain=0.,Rim=0.;
    for(int32 K=0;K<3;++K)
    {
        const double Share=Cross[K]*Even;
        if(Share<=0.) { continue; }
        const int32 Key=17+32*K;
        const double U=P.X*Sets[K][0]+P.Y*Sets[K][1]+P.Z*Sets[K][2]+2.3*Swell+.5*Layer;
        const GoldRock::FSpan Joint=GoldRock::Span(U,7.8,Key);
        const double Left=GoldRock::Edge(Joint.Low,.55+.4*Joint.LowCut);
        const double Right=GoldRock::Edge(Joint.High,.55+.4*Joint.HighCut);
        const double Inside=Share*Left*Right;

        // Joints gape in the hollows and are bridged by the lips; shared walls keep the strongest.
        const double Slack=.6*Worn+.3*Swell+.15*Hollow-.2*Nose-.35-.8*(1.-Share);
        const double LowGap=.18+.82*Stone::Ease(.2,.85,Joint.LowCut+Slack);
        const double HighGap=.18+.82*Stone::Ease(.2,.85,Joint.HighCut+Slack);
        const double Reach=Stone::Ease(0.,.3,Share);
        Solid*=1.-Reach*(LowGap*(1.-Left)+HighGap*(1.-Right));
        Rim+=Reach*(LowGap*GoldRock::Rub(Left)+HighGap*GoldRock::Rub(Right));

        // Each buttress is its own softly folded pair of planes, mostly a prow, sometimes a
        // shallow trough. Faint facets and rain flutes keep it alive up close.
        const double Own=Stone::Hash(Joint.Id,Key+1),Fold=Stone::Hash(Joint.Id,Key+2)-.35;
        const double Off=(Joint.Low-Joint.High)/Joint.Width-.35*Own;
        const double Plane=FMath::Max(.09*Own+.32*Fold*(FMath::Sqrt(Off*Off+.015)-.72),-.13);
        const double Facet=FMath::Abs(Stone::Noise(U*.24+Joint.Id*7.31,Level*.16+K*13.))-.34;
        const double Flute=Stone::Noise(U*.55+Joint.Id*3.77,Level*.085+K*29.);
        Body+=Inside*(Plane+(.1+.1*Worn)*Facet+(.03+.05*Worn)*Flute);
        Block+=Inside*Stone::Hash(Joint.Id,Key+96*Bed.Id+3);
        Grain+=Inside*(Facet+.6*Flute);
    }

    // Proud blocks keep a heavy lip; set-back ones are scooped out beneath the bed above.
    const double Lip=Nose*(1.+.7*Block),Cave=Hollow*(1.-.7*Block);
    const double Rise=.64+.07*Mass+.06*Face.Crown+Body+.14*Stone::Unit(Block)*Bench
        +.13*Lip-.36*Cave+Layer*(.035+.07*Hollow)-.62*(1.-Solid);
    const double Depth=Stone::Ease(-.12,1.08,Rise);

    // Pigment follows the carving: cream on lips, rubbed edges and proud shoulders, a honey wash
    // in the soft rock below a lip, warm gray only where the stone is really recessed.
    const double Recess=1.-Stone::Ease(.1,.66,Depth);
    const double Bleach=.5*Lip+.3*Rim+.3*Stone::Ease(.8,.98,Depth)+.3*Stone::Unit(Face.Crown)+.45*(1.-Steep);
    FLinearColor Tone=Stone::Mix(Face.Base,Stone::Ink(0xDCCDB0),.6);
    Tone=Stone::Mix(Tone,Stone::Ink(0xBFB29D),.35*Worn);
    Tone=Stone::Mix(Tone,Stone::Ink(0xD2B989),.35*Cave-.12*Layer);
    Tone=Stone::Mix(Tone,Stone::Ink(0xE9DBBD),Bleach);
    Tone=Stone::Mix(Tone,Stone::Ink(0x90867B),.78*Recess);
    Tone*=float(1.+.07*Grain+.03*Layer);
    Tone.A=Face.Base.A;
    return {Depth,Tone};
}
}
