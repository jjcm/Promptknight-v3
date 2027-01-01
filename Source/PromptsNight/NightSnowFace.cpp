#include "NightRockFace.h"
#include "NightScarpKit.inl"

// Snowcap Ridge: blue-black gneiss folded far below, scoured by ice and
// wedged apart by frost. Master fractures step down the fall of the rock in
// broken lengths; a few steep offshoots leave them and die in the slab.
// Sound slabs stay broad and polished. Snow lodges in drifts on the lips
// that face the sky.
namespace ShoalArt
{
namespace Kit
{
namespace SnowRock
{
enum { IxH,IxTone,IxShade,IxSnow,IxEdge,IxPerch,IxCount };

// Long easy runs broken by shorter, rounded jogs.
inline double Zig(double X,double Stride,int32 Seed)
{
    const double T=X/Stride;
    const int32 I=Fl(T);
    const double F=T-I;
    const double A=R11(I,Seed,71),B=R11(I+1,Seed,71);
    const double Knee=.4+.2*R01(I,Seed,72);
    const double Slow=A+(B-A)*.25*Sm(0.,Knee+.15,F);
    return Lerp(Slow,B,Sm(Knee-.1,1.,F));
}

inline void Cleave(const FProbe& P,const FWall& W,double Calm,FSculpt& O,double* R)
{
    const int32 S=W.Salt,Slot=W.Axis*5;
    const double Show=Lies(W,.62,.78)*P.Steep;
    const double ShowX=Lies(W,1.,-.25)*P.Steep;

    // Master fractures rake down to the right.
    const double Rake=W.U*.62+W.V*.78;
    const double Travel=W.U*.78-W.V*.62;
    const double Q=Bunch(Rake,60.,S+40)+1.5*Zig(Travel,11.,S+1)+1.5*N1(Travel/37.,S+2);
    const FRun M=Run(Q,18.,.24,S+3);

    // Each master opens in lengths of its own, with healed rock between.
    const double MRank=R01(M.Near,S,4);
    const FStretch St=Stretch(M.Near,Travel,46.,.78,MRank<.2?.45:.95,8.,S+5,3.);
    const int32 Sd=int32(St.H&0xffffU);
    double MGap=M.Gap,MOpen=0.,Drift=0.;
    if(St.bLive)
    {
        MGap=M.Gap+.7*(St.R-.5)+.55*Zig(Travel+St.R*20.,7.,Sd);
        MOpen=St.Open*(.7+.45*R01(M.Near,S,6))*(.75+.35*St.Lens)*Swell(Travel,9.,.3,Sd);
        // Snow gathers in separate drifts.
        Drift=Sm(-.25,.35,N1(Travel/7.5,Sd+9)+.3*(St.R2-.5));
    }
    const double MBody=Sat(MOpen);

    // Steep cross fractures, dealt per slab between two masters.
    const int32 SlabSeed=(M.Cell&1023)*13;
    const double Tilt=.25+.3*R11(M.Cell,S,41);
    const double CrossC=Bunch(W.U-Tilt*W.V,40.,S+42+SlabSeed)+.8*Zig(W.V,8.,S+7+(M.Cell&255));
    const FRun X=Run(CrossC,13.,.3,S+8+SlabSeed);
    const uint32 XH=SeedOf(X.Near,M.Cell,S+9);
    double XOpen=0.;
    const double XGap=X.Gap+.35*N1(W.V/6.,int32(XH&0xffffU));
    if(Unit01(XH)<.55)
    {
        XOpen=(1.-.7*Calm)*(.6+.4*Pick(XH,1));
        // They leave one master and stop short inside the slab.
        const double Stop=.35+.4*Pick(XH,2);
        const double From=Pick(XH,3)<.6?1.-M.T:M.T;
        XOpen*=Sm(.5,3.,From*M.Width)*(1.-Sm(Stop*.45,Stop,From));
        XOpen*=Swell(W.V,6.,.3,int32(XH&0xffffU))*Clear(X.Room,.5,1.5);
    }

    // Broad worn planes.
    const FFacet Fc=Facets(W.U*.9+W.V*.35,W.V,10.,13.,.85,S+12);
    const double F1=R11(Fc.I,Fc.J,S+13),G1=R11(Fc.I,Fc.J,S+14),G2=R11(Fc.I,Fc.J,S+15);
    const double H1=R11(Fc.I2,Fc.J2,S+13),K1=R11(Fc.I2,Fc.J2,S+14),K2=R11(Fc.I2,Fc.J2,S+15);
    const double Here=F1*.13+.03*(G1*Fc.X+G2*Fc.Y),There=H1*.13+.03*(K1*Fc.X2+K2*Fc.Y2);
    const double Blend=Sm(0.,1.4,Fc.Edge);
    const double Facet=Lerp(.5*(Here+There),Here,Blend);
    const double Slab=Eased(M,2.,S,16);
    double H=.62+.11*Slab+Facet*(1.-.6*Calm)+.08*(M.T-.5)*Sm(0.,2.5,Ab(M.Gap));
    // The lip below a master stands out; the rock above sits back.
    H+=.10*MBody*Pulse(-MGap,1.,1.8,4.5);
    H-=.40*MBody*Dell(MGap-.3,2.1);
    H-=.18*Sat(XOpen)*Dell(XGap,1.3);

    // Frost-loosened hollows: shallow, soft, holding a little snow.
    double Scar=0.,Sill=0.;
    const FPlot D=Plot(W.U,W.V,37.,33.,S+20);
    if(PlotR(D,0)<.35)
    {
        const double RX=2.6+1.4*PlotR(D,1),RY=3.+1.6*PlotR(D,2);
        const double PX=D.X-(D.HX-RX-7.)*PlotS(D,3),PY=D.Y-(D.HY-RY-7.)*PlotS(D,4);
        if(Ab(PX)<RX*2.2 && Ab(PY)<RY*1.8)
        {
            const double A=PX+.45*PY;
            Scar=Scoop(A,PY,RX*(1.-.25*Cl(PY/RY,-1.,1.)),RY,D.Key&4095)*(1.-.6*Calm);
            H=Lerp(H,.34+.14*Sat(.5+A/(2.*RX)),Scar*.75);
            Sill=Scar*(1.-Sm(-RY*.8,0.,PY));
        }
    }

    if(O.bSeams)
    {
        const int32 MK=KeyOf(M.Near,St.Id,S+1);
        // Gap grows upward across a raking fracture, so the lower lip holds snow.
        Seam(O,Slot+0,MGap,MOpen*Show,MK,Drift);
        Seam(O,Slot+1,XGap,XOpen*ShowX*(1.-Scar),int32(XH&0x3fffffffU),Pick(XH,5));
        if(MBody>.2)
        {
            const FShoot Sh=Shoot(M.Near,MGap,Travel,19.,4.2,.42,0.,S+30);
            Seam(O,Slot+2,Sh,Show*Sat(MBody*1.5-.3)*(1.-.6*Calm),.6);
        }
    }

    R[IxH]=H;
    R[IxTone]=.6*Lerp(.5*(F1+H1),F1,Blend)+.4*Slab;
    R[IxShade]=Mx(Mx(.85*MBody*Dell(MGap-.4,2.8),.5*Sat(XOpen)*Dell(XGap,1.7)),Scar*.55);
    R[IxSnow]=Mx(Sill*.8,.75*MBody*Drift*Pulse(-MGap-.3,.7,1.4,2.8));
    R[IxEdge]=Mx((1.-Sm(0.,1.8,Fc.Edge))*(1.-Calm)*Sat((Here-There)*4.+.3),.6*MBody*Pulse(-MGap-1.,1.,1.6,3.5));
    R[IxPerch]=Sat(MBody*(1.-Sm(1.,4.5,Ab(MGap+.5)))*(.6+.4*(1.-Sm(0.,6.,Ab(X.Gap))))+Sill*.6);
}

inline void Build(const FRockFace& Face,FSculpt& Out)
{
    const FProbe P=Probe(Face,.869,200);
    const double Mass=N3(P.X,P.Y,P.Z,48.,5.);
    const double Calm=Sm(.1,.55,N3(P.X,P.Y,P.Z,32.,6.));
    FBlend<IxCount> B;
    for(int32 A=0;A<2;++A)
    {
        if(P.Wall[A].Share<=0.)continue;
        double R[IxCount]={};
        Cleave(P,P.Wall[A],Calm,Out,R);
        B.Add(R,P.Wall[A].Share);
    }
    const double Scour=N2(P.X/6.+P.Z/30.,P.Y/6.-P.Z/34.);
    Out.Depth=Sat(B[IxH]+.08*Mass+.06*P.Crown+.04*Scour);
    Out.Perch=B[IxPerch];

    const FLinearColor Slate=Ink(0x56607E),Mauve=Ink(0x6C6878),Night=Ink(0x30374F),Pewter=Ink(0x9A9CAC),Rime=Ink(0xD4DCEA);
    FLinearColor C=Mix(Slate,Mauve,Sat(.45+.6*B[IxTone]+.4*Mass));
    C=Mix(C,Face.Base,.10);
    C=Mul(C,1.+.08*Scour);
    C=Mix(C,Pewter,.32*B[IxEdge]+.2*Sm(.75,1.,Out.Depth));
    C=Mix(C,Night,Sat(.62*B[IxShade]+.35*(1.-Sm(.1,.45,Out.Depth))));
    C=Mix(C,Rime,Sat(.55*B[IxSnow]+.5*Sm(.5,.75,P.N.Z+.1*Scour)));
    Out.Pigment=C;

    FNestLook L;
    L.Shadow=0x2A3048; L.Soil=0xC8D2E4; L.Lip=0xDDE4F0; L.Stain=.55; L.Weep=.25; L.Fissure=.9; L.Slant=.6; L.Bed=1.;
    Settle(Face,Out,L);
    Out.Depth=Sat(Out.Depth);
}

inline FSeamStyle Style(int32 Slot)
{
    const uint32 Night=0x262C46,Pewter=0x9AA0B6,Rime=0xE2E8F4;
    if(Slot>=NestHollowSlot)return NestStyle(Slot,Night,Pewter,Rime,.75f,.1f);
    if(Slot>=SharedSlot)return FSeamStyle();
    switch(Slot%5)
    {
    case 0:
    {
        // Raking fracture. Tone lays drifts of snow along the lower lip;
        // between drifts only a worn pewter edge remains.
        FSeamStyle S;
        S.Order=2.f; S.FarGrow=1.25f; S.Taper=.5f; S.Fade=.55f; S.Fray=.4f; S.FrayScale=5.f;
        AddStop(S,RimAt(-1.7f));
        AddStop(S,StopAt(-1.05f,0xB8C4DC,.55f,1.1f,.1f,.12f,.2f,.25f));
        AddStop(S,StopAt(-.55f,Rime,.88f,1.15f,.15f,.18f,.12f,.35f));
        AddStop(S,StopAt(.05f,Night,.6f,.46f,-.05f,.9f,.85f));
        AddStop(S,RimAt(.95f));
        AddFarStop(S,RimAt(-1.6f));
        AddFarStop(S,StopAt(-.7f,Rime,.85f,1.15f,.1f,.18f,.12f,.3f));
        AddFarStop(S,StopAt(.15f,Night,.6f,.46f,0.f,.9f,.85f));
        AddFarStop(S,RimAt(1.f));
        return S;
    }
    case 1: return JointStyle(Night,Pewter,.62f,.8f,.6f,1.5f);
    case 2: { FSeamStyle S=JointStyle(Night,0xB4BCCE,.42f,.7f,.4f,1.2f); S.FarGate=.35f; return S; }
    default: return FSeamStyle();
    }
}
}
}

void SnowSculpt(const FRockFace& Face,FSculpt& Out){Kit::SnowRock::Build(Face,Out);}
FSeamStyle SnowStyle(int32 Slot){return Kit::SnowRock::Style(Slot);}
FCarving SnowFace(const FRockFace& Face)
{
    FSculpt Out;
    SnowSculpt(Face,Out);
    return Kit::Finish(Face,Out);
}
}
