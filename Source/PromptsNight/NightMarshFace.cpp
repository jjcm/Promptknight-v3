#include "NightRockFace.h"
#include "NightScarpKit.inl"

// Moonlit Marsh: stacked flood basalt. A vanished lake soaked the piers and
// ate out their softer courses, leaving low undercuts in broken lengths
// beneath heavy brows. Piers lean and split at uneven widths into heavy,
// calm blocks; cross breaks are few and seldom span a whole pier. Olive moss
// gathers in patches on the treads and damp seepage weeps from the joints.
namespace ShoalArt
{
namespace Kit
{
namespace MarshRock
{
enum { IxH,IxTone,IxShade,IxMoss,IxWet,IxEdge,IxPerch,IxCount };

struct FSplit { double Gap=0.,Open=0.,Tone=1.; int32 Key=0; };
inline FSplit Split(int32 Cut,double G,double V,int32 S)
{
    FSplit J;
    J.Gap=G; J.Key=KeyOf(Cut,0,S+70);
    const double Rank=R01(Cut,S,9);
    if(Rank<.3)return J;
    const bool bMain=Rank>.7;
    const FStretch St=Stretch(Cut,V,bMain?44.:28.,bMain?.82:.62,bMain?.95:.8,bMain?7.:5.,S+10,2.5);
    J.Key=KeyOf(Cut,St.Id,S+70);
    if(!St.bLive)return J;
    const int32 Sd=int32(St.H&0xffffU);
    J.Gap=G+.3*Stagger(V/6.5,Sd,.6)+.04*PickS(St.H,8)*Cl(St.Off,-12.,12.);
    J.Open=St.Open*(bMain?.9+.3*St.R:.55+.3*St.R)*Swell(V,7.,.3,Sd);
    J.Tone=.3+.7*St.R2;
    return J;
}

inline void Stack(const FProbe& P,const FWall& W,double Calm,FSculpt& O,double* R)
{
    const int32 S=W.Salt,Slot=W.Axis*5;
    const double Show=Lies(W,1.,.05)*P.Steep;
    const double ShowL=Lies(W,0.,1.)*(.4+.6*P.Steep);

    // Master courses, sagging gently.
    const double Zc=W.V+.03*W.U+1.3*N1(W.U/30.,S+1)+.4*N1(W.U/10.,S+71);

    // Piers of crowded and generous widths, leaning slowly.
    const double U=Bunch(W.U,36.,S+72)+.05*W.V+1.3*N1(W.V/22.+W.U/50.,S+5)+.35*N1(W.V/7.,S+6);
    const FRun Pier=Run(U,7.6,.32,S+7);
    const int32 PK=KeyOf(Pier.Cell,0,S+8);
    const double PR=R11(PK,1);
    const FSplit J=Split(Pier.Near,Pier.Gap,W.V,S);
    const double POpen=Sat(J.Open);

    // Courses step a little from pier to pier.
    const FRun Course=Run(Zc,15.,.18,S+2);

    // Tall, uneven blocks within the pier.
    const double Local=(Pier.T-.5)*Pier.Width;
    const double Zb=Zc+R01(PK,2)*20.+.16*R11(PK,3)*Local;
    const FRun Blk=Run(Zb,7.5+5.*R01(PK,4),.3,S+11+(PK&1023));
    const double BR=R11(PK,Blk.Cell,5);
    const uint32 BH=SeedOf(PK,Blk.Near,6);
    const double EU=Ab(Pier.Gap),EZ=Mn(Blk.FromLo,Blk.ToHi);
    double BGap=Blk.Gap,BOpen=0.,Mossy=0.;
    if(Unit01(BH)<.55)
    {
        BGap=Blk.Gap+.22*PickS(BH,1)*Local+.2*N1(Local/3.5,int32(BH&0xffffU));
        const double Mode=Pick(BH,2),Reach=.6+.5*Pick(BH,3);
        const double Part=Mode<.35?1.-Sm(Reach*.55,Reach,Pier.T):(Mode<.7?1.-Sm(Reach*.55,Reach,1.-Pier.T):1.);
        BOpen=Part*(.65+.4*Pick(BH,4))*(1.-.6*Calm)*Sm(.2,1.5,EU)*Sm(1.5,3.5,Ab(Course.Gap));
        Mossy=Sm(.3,.7,Pick(BH,5)+.35*N1(W.U/11.,S+12))*(.55+.45*Sm(-.5,.3,N1(Local/2.8,int32(BH&0xfffU))));
    }
    const double BBody=Sat(BOpen);

    // Heavy blocks with worn shoulders.
    const double InB=Sm(0.,2.,EZ),InP=Sm(0.,1.6,EU);
    double H=.60+.14*PR*InP+.10*BR*InB*InP+.08*(Pier.T-.5)*R11(PK,8)*InP;
    H+=.06*Sn(3.14159265*Pier.T);
    H=Lerp(.42,H,.35+.65*Roll(EU,1.2));
    H-=.28*POpen*Dell(J.Gap,1.5);
    H+=.08*BBody*Pulse(-BGap,.6,1.1,2.6);
    H-=.14*BBody*Dell(BGap-.5,1.2);

    // Master course: undercut or mossy tread, in broken lengths.
    const FStretch CS=Stretch(Course.Near,W.U,40.,.7,.85,7.,S+14,3.);
    const int32 CKey=KeyOf(Course.Near,CS.Id,S+3);
    const bool bUnder=Pick(CS.H,7)<.45;
    double CGap=Course.Gap,CRun=0.,Under=0.,CMoss=0.;
    if(CS.bLive)
    {
        const int32 Sd=int32(CS.H&0xffffU);
        CGap=Course.Gap+.4*Stagger(W.U/8.,Sd,.6)+.3*N1(W.U/9.,Sd+1);
        CRun=CS.Open*(.6+.5*CS.Lens)*Swell(W.U,9.,.25,Sd);
        CMoss=Sm(-.35,.35,N1(W.U/7.,Sd+2)+.4*(CS.R-.5));
        const double CB=Sat(CRun);
        if(bUnder)
        {
            const double Tall=(1.3+1.1*CS.R2)*(.5+.5*CS.Lens);
            Under=CB*Sm(-.8,.7,-CGap)*(1.-Sm(Tall*.5,Tall+1.6,-CGap));
            H=Lerp(H,.18,Under*.85);
            H+=.08*CB*Pulse(CGap+.3,.8,1.4,3.);
        }
        else
        {
            H-=.2*CB*Dell(CGap-.6,1.6);
            H+=.1*CB*Pulse(-CGap+.2,.8,1.5,3.4);
        }
    }

    // Seepage below wet joints.
    const double Wet=Sm(.6,.85,N1(W.U/4.3,S+16)*.5+.5+.3*N1(W.U/17.,S+17));
    const double Weep=Wet*(1.-Sm(1.,11.,Course.ToHi))*Sm(0.,1.5,Course.ToHi)*(.6+.4*N1(W.V/4.+W.U*.5,S+18));

    if(O.bSeams)
    {
        const double Hush=(1.-Sat(Under*1.4))*(1.-.7*Sat(CRun)*Dell(CGap,1.8));
        for(int32 Par=0;Par<2;++Par)
        {
            double G;
            const int32 Cut=ParityCut(Pier,Par,G);
            const FSplit Q=Cut==Pier.Near?J:Split(Cut,G,W.V,S);
            Seam(O,Slot+Par*2,Q.Gap,Q.Open*Show*Hush,Q.Key,Q.Tone);
        }
        Seam(O,Slot+1,BGap,BOpen*ShowL*(1.-Under),int32(BH&0x3fffffffU),Mossy);
        Seam(O,Slot+3,CGap,bUnder?CRun*ShowL:0.,CKey,CMoss);
        Seam(O,Slot+4,CGap,bUnder?0.:CRun*ShowL,CKey,CMoss);
        if(O.bFine && Leads(W) && CRun>.3 && !bUnder)
        {
            const FShoot Sh=Shoot(Course.Near,CGap,W.U,16.,3.4,.5,0.,S+30);
            Seam(O,SharedSlot,Sh,Sat(CRun*1.6-.4)*Show*LeadShare(W)*(1.-Calm));
        }
    }

    const double Tread=BBody*Mossy*Pulse(-BGap+.4,.6,1.1,2.4);
    const double CTread=Sat(CRun)*(.35+.65*CMoss)*(bUnder?Pulse(CGap+.2,.6,1.2,2.6):Pulse(-CGap+.4,.7,1.4,3.));
    R[IxH]=H;
    R[IxTone]=.65*PR*InP+.35*BR*InB;
    R[IxShade]=Mx(Mx(.9*Under,.85*POpen*Dell(J.Gap,2.)),Mx(.5*BBody*Dell(BGap-.6,1.5),bUnder?0.:.6*Sat(CRun)*Dell(CGap-.7,2.)));
    R[IxMoss]=Sat(Mx(Tread,CTread)+.25*Weep*Sm(.3,.8,N1(W.U/2.5,S+21)));
    R[IxWet]=Sat(Weep);
    R[IxEdge]=Mx(Pulse(-J.Gap-.6,.6,1.,2.2)*POpen,.6*BBody*Pulse(-BGap,.5,.9,2.));
    R[IxPerch]=Sat(Mx(Mx(BBody,.3)*(1.-Sm(.8,3.,Ab(Blk.Gap-.8))),(bUnder?.7:1.)*Sat(CRun*1.3)*(1.-Sm(1.,4.,Ab(CGap)))));
}

inline void Build(const FRockFace& Face,FSculpt& Out)
{
    const FProbe P=Probe(Face,-.484,800);
    const double Mass=N3(P.X,P.Y,P.Z,40.,17.);
    const double Calm=Sm(.15,.6,N3(P.X,P.Y,P.Z,33.,18.));
    FBlend<IxCount> B;
    for(int32 A=0;A<2;++A)
    {
        if(P.Wall[A].Share<=0.)continue;
        double R[IxCount]={};
        Stack(P,P.Wall[A],Calm,Out,R);
        B.Add(R,P.Wall[A].Share);
    }
    Out.Depth=Sat(B[IxH]+.08*Mass+.06*P.Crown);
    Out.Perch=B[IxPerch];

    const FLinearColor Slate=Ink(0x5E605E),Jade=Ink(0x4F6A60),Peat=Ink(0x30363A),Ash=Ink(0x969A90),Olive=Ink(0x6E7A34),Warm=Ink(0x6A625A);
    FLinearColor C=Ramp(Jade,Slate,Warm,Sat(.5+.6*B[IxTone]+.4*Mass));
    C=Mix(C,Face.Base,.15);
    C=Mix(C,Ash,.38*B[IxEdge]+.2*Sat(P.Crown));
    C=Mul(Mix(C,Ink(0x34403F),.45*B[IxWet]),1.-.15*B[IxWet]);
    C=Mix(C,Peat,Sat(.68*B[IxShade]+.3*(1.-Sm(.1,.45,Out.Depth))));
    C=Mix(C,Olive,Sat(.7*B[IxMoss]+.5*Sm(.5,.75,P.N.Z)));
    Out.Pigment=C;

    FNestLook L;
    L.Shadow=0x2A3032; L.Soil=0x66752E; L.Lip=0x9A9E92; L.Stain=.55; L.Weep=.6; L.Fissure=.95; L.Slant=.15; L.Bed=1.;
    Settle(Face,Out,L);
    Out.Depth=Sat(Out.Depth);
}

// Tone carries moss: bare treads keep only a worn ash rim over soft shade.
inline FSeamStyle MossTread(float Nose,float Shade,float Deep,float Order)
{
    const uint32 Peat=0x2A3032,Olive=0x7E8C3A;
    FSeamStyle S;
    S.Order=Order; S.FarGrow=1.25f; S.FarPower=.9f; S.Taper=.45f; S.Fade=.6f; S.Fray=.5f; S.FrayScale=5.f;
    AddStop(S,RimAt(-Nose*2.f));
    AddStop(S,StopAt(-Nose*.6f,Olive,.7f,1.25f,.1f,.3f,.35f,.3f));
    AddStop(S,StopAt(Shade*.22f,Peat,.55f,1.f-.5f*Deep,-.05f,.85f,.85f));
    AddStop(S,RimAt(Shade));
    AddFarStop(S,RimAt(-Nose*2.1f));
    AddFarStop(S,StopAt(-Nose*.65f,Olive,.7f,1.25f,.1f,.3f,.35f,.25f));
    AddFarStop(S,StopAt(Shade*.28f,Peat,.55f,1.f-.5f*Deep,0.f,.85f,.85f));
    AddFarStop(S,RimAt(Shade*1.05f));
    return S;
}

inline FSeamStyle Style(int32 Slot)
{
    const uint32 Peat=0x2A3032,Ash=0xA4A89A;
    if(Slot>=NestHollowSlot)return NestStyle(Slot,Peat,Ash,0x6E7E32,.65f);
    if(Slot==SharedSlot)return HairStyle(Peat,.2f,.75f,1.2f);
    if(Slot>SharedSlot)return FSeamStyle();
    switch(Slot%5)
    {
    case 0: return FissureStyle(Peat,Ash,.9f,.9f,.7f,2.f,true);
    case 2: return Mirror(FissureStyle(Peat,Ash,.9f,.9f,.7f,2.f));
    case 1: return MossTread(.5f,.8f,.75f,1.f);
    case 3:
    {
        // Undercut: long soft shade under the brow, moss along its top.
        FSeamStyle S=BrowStyle(Peat,0x7E8C3A,.7f,2.6f,1.f,.9f,2.2f,true);
        S.Stops[2].Hold=.4f; S.Stops[2].Mix=.6f; S.Stops[2].Faint=.25f;
        S.FarStops[2].Hold=.4f; S.FarStops[2].Mix=.6f; S.FarStops[2].Faint=.25f;
        return S;
    }
    default: return MossTread(.65f,1.1f,.85f,1.5f);
    }
}
}
}

void MarshSculpt(const FRockFace& Face,FSculpt& Out){Kit::MarshRock::Build(Face,Out);}
FSeamStyle MarshStyle(int32 Slot){return Kit::MarshRock::Style(Slot);}
FCarving MarshFace(const FRockFace& Face)
{
    FSculpt Out;
    MarshSculpt(Face,Out);
    return Kit::Finish(Face,Out);
}
}
