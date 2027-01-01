#include "NightRockFace.h"
#include "NightScarpKit.inl"

// Blossom Wood: an andesite flow that cracked into columns as it cooled.
// The columns bow and fan out from buried centres in unequal widths. Some
// joints gape in long staggered lengths while their neighbours stay healed.
// Slanted, part-width breaks cross a column here and there, each with a
// chipped lilac rim. A rare joint is sealed with amber.
namespace ShoalArt
{
namespace Kit
{
namespace BloomRock
{
enum { IxH,IxTone,IxShade,IxRim,IxWarm,IxSeal,IxPerch,IxCount };

constexpr double ColPitch=7.4,ColJitter=.3;

struct FJoint { double Gap=0.,Open=0.,Seal=0.,Tone=1.; int32 Key=0; };

inline FJoint Joint(int32 Cut,double G,double V,int32 S)
{
    FJoint J;
    const uint32 H=SeedOf(Cut,S,5);
    const double Rank=Unit01(H);
    J.Gap=G; J.Key=KeyOf(Cut,0,S+60);
    // A third of the joints have healed for good.
    if(Rank<.3)return J;
    const bool bMaster=Rank>.68;
    const FStretch St=Stretch(Cut,V,bMaster?52.:34.,bMaster?.85:.62,bMaster?1.:.8,bMaster?9.:6.,S+7,2.5);
    J.Key=KeyOf(Cut,St.Id,S+60);
    if(!St.bLive)return J;
    const int32 Sd=int32(St.H&0xffffU);
    J.Gap=G+.28*Stagger(V/7.,Sd,.6)+.2*N1(V/11.,Sd+1);
    J.Open=St.Open*(bMaster?.95+.3*St.R:.55+.3*St.R)*Swell(V,8.,.3,Sd);
    J.Tone=.25+.75*Sm(-.4,.5,N1(V/9.,Sd+2));
    if((Cut&1)==0 && Pick(H,3)<.3)
    {
        J.Seal=St.Open*Sm(-.3,.2,N1(V/10.,Sd+4));
        J.Open*=.3;
    }
    return J;
}

inline void Columns(const FProbe& P,const FWall& W,double Calm,FSculpt& O,double* R)
{
    const int32 S=W.Salt,Slot=W.Axis*5;
    const double Show=Lies(W,1.,0.)*P.Steep;
    const double ShowB=Lies(W,.3,1.)*P.Steep;

    // Fans: columns splay away from centres spaced irregularly along the wall.
    const FRun Fan=Run(W.U,70.,.25,S+1);
    const double FanC=W.U-(Fan.Lo+Fan.Width*.5);
    const double FanK=(R01(Fan.Cell,S,2)<.7?1.:-.6)*(.004+.004*R01(Fan.Cell,S,3));
    const double Env=Sn(3.14159265*Fan.T);
    const double BendZ=Cl(N1(W.V/60.,S+4),-1.,1.)*30.;
    const double U=Bunch(W.U,34.,S+61)+FanC*FanK*BendZ*Env*Env+2.2*N1(W.V/21.+W.U/40.,S+8)+.5*N1(W.V/8.+W.U/17.,S+9);
    const FRun Col=Run(U,ColPitch,ColJitter,S+10);

    const FJoint J=Joint(Col.Near,Col.Gap,W.V,S);
    const double Open=Sat(J.Open);
    const double ColR=R11(Col.Cell,S,11),ColL=R11(Col.Cell,S,12);

    // Drums of uneven height; only some of their joints have opened.
    const double Slant=.42*R11(Col.Cell,S,13);
    const double Local=(Col.T-.5)*Col.Width;
    const double Zc=W.V+Slant*Local+R01(Col.Cell,S,14)*40.;
    const double DrumPitch=8.+5.*R01(Col.Cell,S,15);
    const FRun Drum=Run(Zc,DrumPitch,.3,S+16+(Col.Cell&511));
    const double DrumR=R11(Col.Cell,Drum.Cell,S+17),DrumS=R11(Col.Cell,Drum.Cell,S+18);
    const uint32 DH=SeedOf(Col.Cell,Drum.Near,S+19);
    const double Edge=Ab(Col.Gap);
    double DGap=Drum.Gap,DOpen=0.;
    if(Unit01(DH)<.55)
    {
        // Each break has its own tilt and sag and spans part of the column.
        const double Own=.35*PickS(DH,1);
        const double Sag=.5*PickS(DH,2)*(1.-4.*Sq(Col.T-.5));
        DGap=(Drum.Gap+Own*Local*.6+Sag+.18*N1(Local/3.,int32(DH&0xffffU)))/Rt(1.+Sq(Slant+Own*.6));
        const double Mode=Pick(DH,3),Reach=.55+.4*Pick(DH,4);
        double Span1;
        if(Mode<.4)Span1=1.-Sm(Reach*.5,Reach,Col.T);
        else if(Mode<.8)Span1=1.-Sm(Reach*.5,Reach,1.-Col.T);
        else Span1=1.-Sm(.2,.48,Ab(Col.T-.5));
        DOpen=Span1*(.65+.4*Pick(DH,5))*(1.-.6*Calm)*Sm(.15,1.3,Edge);
    }

    // Column section: two faces meeting on a worn arris.
    const double Ridge=.3+.4*R01(Col.Cell,S,20);
    const double Sect=Col.T<Ridge?Lerp(.55,1.,Sm(-.3,1.,Col.T/Ridge)):Lerp(1.,.5,Sm(0.,1.3,(Col.T-Ridge)/(1.-Ridge)));
    const double InDrum=Sm(0.,1.6,Ab(Drum.Gap));
    double H=.32+.40*Sect*(.8+.2*ColL)+.09*ColR+(.07*DrumR+.08*DrumS*(Drum.T-.5))*InDrum;
    H=Lerp(.36,H,.3+.7*Roll(Edge,1.3));
    H-=.26*Open*Dell(J.Gap,1.4);
    // The head of the lower drum stands proud under an open break.
    const double DBody=Sat(DOpen);
    H+=.10*DBody*Pulse(-DGap,.6,1.1,2.8);
    H-=.14*DBody*Dell(DGap-.5,1.2);

    // Soft shell where the face of the flow has weathered back.
    double Spall=0.;
    const FPlot D=Plot(W.U,W.V,37.,31.,S+21);
    if(PlotR(D,0)<.3)
    {
        const double RX=3.+1.4*PlotR(D,1),RY=3.4+1.6*PlotR(D,2);
        const double M=PlotR(D,5)<.5?-1.:1.;
        const double X=(D.X-(D.HX-RX-7.)*PlotS(D,3))*M,Y=D.Y-(D.HY-RY-7.)*PlotS(D,4);
        if(Ab(X)<RX*1.8 && Ab(Y)<RY*1.8)
        {
            Spall=Scoop(X,Y,RX,RY,D.Key&4095)*Sm(-RX*1.2,RX*.6,X+Y*.5);
            H=Lerp(H,.30,Spall*.7);
        }
    }

    if(O.bSeams)
    {
        for(int32 Par=0;Par<2;++Par)
        {
            double G;
            const int32 Cut=ParityCut(Col,Par,G);
            const FJoint Q=Cut==Col.Near?J:Joint(Cut,G,W.V,S);
            // Only even joints ever seal, so the amber slot has one owner.
            if(Par==0)Seam(O,Slot+3,Q.Gap,Q.Seal*Show,Q.Key);
            Seam(O,Slot+Par,Q.Gap,Q.Open*Show*(1.-.6*Spall),Q.Key,Q.Tone);
        }
        Seam(O,Slot+2,DGap,DOpen*ShowB*(1.-Spall),int32(DH&0x3fffffffU),.4+.6*Pick(DH,6));
        if(O.bFine && Open>.5)
        {
            const FShoot Sh=Shoot(Col.Near,J.Gap,W.V,16.,2.6,.35,0.,S+30);
            Seam(O,Slot+4,Sh,Sat(Open*2.-1.)*Show*(1.-Spall)*(1.-Calm)*Clear(Col.Room,0.,.8));
        }
    }

    R[IxH]=H;
    R[IxTone]=.65*Eased(Col,1.,S,11)+.35*DrumR*InDrum;
    R[IxShade]=Mx(.9*Open*Dell(J.Gap,2.),Mx(.5*DBody*Dell(DGap-.6,1.5),Spall*.5));
    R[IxRim]=Sat(DBody*Pulse(-DGap,.5,1.,2.4)+.35*(1.-Sm(0.,.16,Ab(Col.T-Ridge)))+.35*Open*Pulse(-J.Gap-.6,.6,1.,2.2));
    R[IxWarm]=Sm(.2,.9,R11(Fan.Cell,S,24)*.6*Env+DrumS*.5*InDrum+.2);
    R[IxSeal]=J.Seal*Dell(J.Gap,1.4);
    R[IxPerch]=Sat(Mx(DBody,Unit01(DH)<.55?.5:0.)*(1.-Sm(.8,3.5,Ab(Drum.Gap-.8)))*(.55+.45*Sat(J.Open+.3*Sat(1.-Edge/4.)))+.3*Open*Dell(J.Gap,3.));
}

inline void Build(const FRockFace& Face,FSculpt& Out)
{
    const FProbe P=Probe(Face,2.491,400);
    const double Mass=N3(P.X,P.Y,P.Z,44.,7.);
    const double Calm=Sm(.15,.6,N3(P.X,P.Y,P.Z,36.,8.));
    FBlend<IxCount> B;
    for(int32 A=0;A<2;++A)
    {
        if(P.Wall[A].Share<=0.)continue;
        double R[IxCount]={};
        Columns(P,P.Wall[A],Calm,Out,R);
        B.Add(R,P.Wall[A].Share);
    }
    const double Wash=N2(P.X/2.7+P.Z/25.,P.Y/2.7-P.Z/31.);
    Out.Depth=Sat(B[IxH]+.08*Mass+.06*P.Crown+.025*Wash);
    Out.Perch=B[IxPerch];

    const FLinearColor Plum=Ink(0x6E6074),Dusk=Ink(0x463D50),Umber=Ink(0x86706E),Lilac=Ink(0xB0A0B6),Amber=Ink(0xB08448);
    FLinearColor C=Mix(Plum,Face.Base,.25+.2*Mass);
    C=Mul(C,1.+.14*B[IxTone]+.04*Wash);
    C=Mix(C,Umber,.4*B[IxWarm]);
    C=Mix(C,Lilac,.45*B[IxRim]+.2*Sat(P.Crown));
    C=Mix(C,Dusk,Sat(.65*B[IxShade]+.35*(1.-Sm(.15,.45,Out.Depth))));
    C=Mix(C,Amber,.5*B[IxSeal]);
    Out.Pigment=C;

    FNestLook L;
    L.Shadow=0x3A3044; L.Soil=0x5E7034; L.Lip=0xB8A8BC; L.Stain=.45; L.Weep=.35; L.Fissure=.9; L.Slant=.35; L.Bed=.7;
    Settle(Face,Out,L);
    Out.Depth=Sat(Out.Depth);
}

inline FSeamStyle Style(int32 Slot)
{
    const uint32 Dusk=0x3A2E44,Lilac=0xC0AEC4;
    if(Slot>=NestHollowSlot)return NestStyle(Slot,Dusk,Lilac,0x5E7034,.5f);
    if(Slot>=SharedSlot)return FSeamStyle();
    switch(Slot%5)
    {
    case 0: return FissureStyle(Dusk,Lilac,.85f,.9f,.8f,2.f,true);
    case 1: return Mirror(FissureStyle(Dusk,Lilac,.85f,.9f,.8f,2.f));
    case 2: return TreadStyle(Dusk,Lilac,.42f,.75f,.7f,1.f,1.f,true);
    case 3: { FSeamStyle S=WashStyle(0xC8954E,.3f,.34f,.75f,1.15f,.25f,1.f,2.2f); S.FarGrow=1.7f; return S; }
    default: return HairStyle(Dusk,.18f,.75f);
    }
}
}
}

void BloomSculpt(const FRockFace& Face,FSculpt& Out){Kit::BloomRock::Build(Face,Out);}
FSeamStyle BloomStyle(int32 Slot){return Kit::BloomRock::Style(Slot);}
FCarving BloomFace(const FRockFace& Face)
{
    FSculpt Out;
    BloomSculpt(Face,Out);
    return Kit::Finish(Face,Out);
}
}
