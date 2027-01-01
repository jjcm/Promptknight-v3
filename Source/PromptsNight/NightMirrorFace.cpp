#include "NightRockFace.h"
#include "NightScarpKit.inl"

// Mirror Flats: sea-floor limestone folded on edge beside a salt lake. Tall
// creased plates stand in ranks, split now and then by a long cleft. Loose
// flights of cupped ledges climb across them, each shelf its own length and
// overlapping the next. Brine has gnawed uneven scallops in broken runs,
// their lips touched with a pale rime of salt.
namespace ShoalArt
{
namespace Kit
{
namespace MirrorRock
{
enum { IxH,IxTone,IxRose,IxShade,IxSalt,IxPerch,IxCount };

struct FGash { double Gap=64.,Open=0.,Cup=0.,Tone=1.; int32 Key=0; };

// One flight of overlapping shelves per plot.
inline void Flight(const FWall& W,FGash* Out2,int32 S)
{
    const FPlot Q=Plot(W.U,W.V,50.,38.,S+20);
    Out2[0].Key=Out2[1].Key=Q.Key;
    if(PlotR(Q,0)>.85)return;
    const double M=PlotR(Q,1)<.65?1.:-1.;
    const double X=Q.X*M,Y=Q.Y;
    const int32 N=2+int32(PlotR(Q,2)*2.99);
    const double StepX=7.5+2.*PlotR(Q,3),StepY=4.2+1.6*PlotR(Q,4);
    const double X0=-StepX*(N-1)*.5,Y0=-StepY*(N-1)*.5;
    const double Along=((X-X0)*StepX+(Y-Y0)*StepY)/(StepX*StepX+StepY*StepY);
    const double In=Clear(Q.Inside(),1.5,2.5);
    for(int32 Par=0;Par<2;++Par)
    {
        const double Rel=(Along-Par)/2.;
        int32 K=2*Fl(Rel+.5)+Par;
        // Distance, in steps of the flight, to where this slot changes hands.
        double Hand=(.5-Ab(Rel-Fl(Rel+.5)))*2.;
        if(K<Par){K=Par;Hand=9.;}
        if(K>N-1){while(K>N-1)K-=2;Hand=9.;}
        if((K-2<0 && Rel<(K-Par)/2.) || (K+2>N-1 && Rel>(K-Par)/2.))Hand=9.;
        const double R1=PlotR(Q,10+K),R2=PlotR(Q,20+K),R3=PlotR(Q,30+K),R4=PlotR(Q,40+K);
        const double Scale=(1.15-.3*K/double(N))*(.85+.3*R1);
        const double CX=X0+K*StepX+2.*(R2-.5),CY=Y0+K*StepY+1.4*(R3-.5);
        const double Half=Mn(6.2,(4.2+2.*R2)*Scale);
        const double LX=X-CX,LY=Y-CY;
        const double T=Cl(LX/Half,-1.3,1.3);
        const double Climb=.15+.25*R4;
        const double Line=Climb*LX-(.7+.8*R3)*Scale*(1.-T*T)+.3*N1(LX/4.,(Q.Key+K)&4095);
        FGash& G=Out2[Par];
        G.Gap=(LY-Line)/Rt(1.+Climb*Climb);
        const double Skewd=(LX/Half)+.25*(R1-.5);
        const double Keep=In*Sm(.1,.5,Hand);
        G.Open=(1.-Sm(.35,1.,Ab(Skewd)))*Scale*Keep;
        G.Cup=(1.-Sm(.3,1.,Ab(LX/Half)))*Keep;
        G.Tone=.4+.6*R4;
        G.Key=KeyOf(Q.Key,K,7);
    }
}

inline void Fold(const FProbe& P,const FWall& W,double Calm,double Brine,FSculpt& O,double* R)
{
    const int32 S=W.Salt,Slot=W.Axis*5;
    const double Show=Lies(W,1.,-.12)*P.Steep;
    const double ShowL=Lies(W,-.25,1.)*P.Steep;

    // Creased plates, their tiers melting into one another.
    const double FU=W.U+.22*W.V+1.8*N1(W.V/21.,S+1);
    const FRun Pl=Run(FU,8.,.3,S+2);
    const FRun Tier=Run(W.V-.3*W.U+R01(Pl.Cell,S,3)*30.,13.+7.*R01(Pl.Cell,S,4),.25,S+5+(Pl.Cell&511));
    const int32 Id=KeyOf(Pl.Cell,Tier.Cell,S+6);
    const double InT=Sm(0.,3.,Ab(Tier.Gap)),InP=Sm(0.,1.5,Ab(Pl.Gap));
    const double A1=R11(Id,1)*InT*InP,A2=R11(Id,2)*InT*InP,A3=R01(Pl.Cell,S,61);
    const double Crease=.3+.4*A3;
    const double Fold2=Pl.T<Crease?(Pl.T/Crease):(1.-(Pl.T-Crease)/(1.-Crease));
    const double Soft=Lerp(Fold2,Fold2*Fold2*(3.-2.*Fold2),.6);
    double H=.38+.38*Soft*(.8+.2*R11(Id,4)*InT)+.10*A1+.08*A2*(Tier.T-.5);
    H=Lerp(.36,H,.45+.55*Roll(Ab(Pl.Gap),1.2));

    // Master clefts in long broken lengths.
    const FRun Mc=Run(W.U-.12*W.V+1.8*N1(W.V/18.,S+7)+.6*Stagger(W.V/9.,S+8,.55),27.,.25,S+9);
    double MGap=Mc.Gap,MOpen=0.;
    int32 MKey=KeyOf(Mc.Near,S,1);
    if(R01(Mc.Near,S,10)>.2)
    {
        const FStretch St=Stretch(Mc.Near,W.V,50.,.8,.92,9.,S+11,3.);
        MKey=KeyOf(Mc.Near,St.Id,S+1);
        if(St.bLive)
        {
            MGap=Mc.Gap+.5*N1(W.V/8.,int32(St.H&0xffffU));
            MOpen=St.Open*(.8+.35*St.R)*Swell(W.V,8.,.3,int32(St.H&0xffffU));
        }
    }
    const double MBody=Sat(MOpen);
    H-=.45*MBody*Dell(MGap,2.3);

    // En echelon flight.
    FGash G[2];
    Flight(W,G,S);
    double Ledge=0.,Cup=0.,Seat=0.,Rime=0.;
    for(int32 K=0;K<2;++K)
    {
        const double Op=Sat(G[K].Open);
        if(Op<=0.)continue;
        // Shelf stands out below the line; the wall above is hollowed back.
        Ledge=Mx(Ledge,Op*Pulse(-G[K].Gap+.6,.9,1.8,4.));
        Cup=Mx(Cup,Op*Pulse(G[K].Gap+.4,.9,1.8,4.2));
        Seat=Mx(Seat,G[K].Cup*(1.-Sm(1.,3.5,Ab(G[K].Gap-.5))));
        Rime=Mx(Rime,Op*Pulse(-G[K].Gap+.3,.6,1.,2.2));
    }
    const double Both=Mx(Ledge,Cup);
    H=H*(1.-.5*Both)+.46*Ledge-.2*Cup+.1*Both;

    // Brine scallops of uneven size, in broken runs.
    const double Zw=W.V+2.2*N1(W.U/21.,S+12)+.7*N1(W.U/8.,S+62);
    const FRun Wl=Run(Zw,14.,.25,S+13);
    double ScalGap=Wl.Gap,SOpen=0.,STone=1.;
    int32 SKey=KeyOf(Wl.Near,S,3);
    if(Brine>.02 && R01(Wl.Near,S,63)<.75)
    {
        const FStretch St=Stretch(Wl.Near,W.U,36.,.62,.8,7.,S+16,3.);
        SKey=KeyOf(Wl.Near,St.Id,S+3);
        if(St.bLive)
        {
            const double Bite=4.5+3.*St.R;
            const FRun Sc=Run(Bunch(W.U,20.,S+64)+St.R2*9.,Bite,.3,S+21+(Wl.Near&511));
            const double Arc=Sn(3.14159265*Sc.T);
            const double Deep=(.3+.8*R01(Sc.Cell,Wl.Near,S+22))*Bite/6.;
            ScalGap=Wl.Gap+Deep*Arc*Arc*(1.6-.6*Arc);
            SOpen=Brine*St.Open*(.55+.55*St.Lens)*(1.-Sat(Both*1.3))*(.8+.25*Eased(Sc,1.5,Wl.Near,S+65));
            STone=.3+.7*Arc*(.5+.5*R01(Sc.Cell,Wl.Near,S+66));
        }
    }
    const double SBody=Sat(SOpen);
    const double Gnaw=SBody*Pulse(-ScalGap+.5,.8,1.4,3.2);
    H-=.2*Gnaw;
    H+=.07*SBody*Pulse(ScalGap+.3,.7,1.1,2.4);

    // A few crevices between plates.
    double Cv=0.;
    const double CGap=Pl.Gap;
    int32 CKey=KeyOf(Pl.Near,S,23);
    if(R01(Pl.Near,S,24)<.4)
    {
        const FStretch St=Stretch(Pl.Near,W.V,26.,.6,.7,5.,S+23,2.5);
        CKey=KeyOf(Pl.Near,St.Id,S+23);
        Cv=St.Open*(.6+.4*St.R)*(1.-.6*Calm)*(1.-Sat(1.5*Both))*Sm(2.,5.,Ab(MGap)+(1.-MBody)*5.)*Clear(Pl.Room,.2,.8);
    }
    H-=.12*Cv*Dell(CGap,1.2);

    if(O.bSeams)
    {
        Seam(O,Slot+0,MGap,1.1*MOpen*Show,MKey,.4+.6*Sm(-.5,.5,N1(W.V/8.,MKey&1023)));
        Seam(O,Slot+1,G[0].Gap,G[0].Open*ShowL,G[0].Key,G[0].Tone);
        Seam(O,Slot+2,G[1].Gap,G[1].Open*ShowL,G[1].Key,G[1].Tone);
        Seam(O,Slot+3,ScalGap,SOpen*ShowL,SKey,STone);
        if(Leads(W))Seam(O,SharedSlot,CGap,Cv*Show*LeadShare(W),CKey,.6);
        if(O.bFine && MBody>.3)
        {
            const FShoot Sh=Shoot(Mc.Near,MGap,W.V,17.,4.,.45,0.,S+27);
            Seam(O,Slot+4,Sh,Sat(MBody*1.6-.4)*Show*(1.-Sat(1.5*Both)));
        }
    }

    R[IxH]=H;
    R[IxTone]=A1+.5*Eased(Pl,1.5,S,67);
    R[IxRose]=Sat(Lerp(.65,.15,Sm(Crease-.12,Crease+.12,Pl.T))*InP+.4*A2)*(1.-.5*Calm);
    R[IxShade]=Sat(Mx(.9*MBody*Dell(MGap,3.),Mx(Cup*.8,.65*Gnaw))+.25*Dell(Pl.Gap,1.5)+.3*Cv*Dell(CGap,1.6));
    R[IxSalt]=Sat(Rime+.8*SBody*STone*Dell(ScalGap-.3,1.4));
    R[IxPerch]=Sat(Seat+.35*MBody*Dell(MGap,4.)+.4*SBody*Dell(ScalGap-1.,3.));
}

inline void Build(const FRockFace& Face,FSculpt& Out)
{
    const FProbe P=Probe(Face,.503,700);
    const double Mass=N3(P.X,P.Y,P.Z,47.,21.);
    const double Calm=Sm(.1,.55,N3(P.X,P.Y,P.Z,31.,22.));
    // Brine works hardest in bays and in broad belts.
    const double Brine=Sat(Sm(-.25,.3,N3(P.X,P.Y,P.Z,40.,23.))+.5*Sat(-P.Crown));
    FBlend<IxCount> B;
    for(int32 A=0;A<2;++A)
    {
        if(P.Wall[A].Share<=0.)continue;
        double R[IxCount]={};
        Fold(P,P.Wall[A],Calm,Brine,Out,R);
        B.Add(R,P.Wall[A].Share);
    }
    Out.Depth=Sat(B[IxH]+.08*Mass+.06*P.Crown);
    Out.Perch=B[IxPerch];

    const FLinearColor Violet=Ink(0x6C5A92),Rose=Ink(0x9A7498),Indigo=Ink(0x3A3160),Salt=Ink(0xCFC6E6),Dusk=Ink(0x54487A);
    FLinearColor C=Mix(Dusk,Violet,Sat(.55+.5*B[IxTone]+.3*Mass));
    C=Mix(C,Face.Base,.2);
    C=Mix(C,Rose,.6*B[IxRose]);
    C=Mix(C,Indigo,Sat(.7*B[IxShade]+.32*(1.-Sm(.1,.4,Out.Depth))));
    C=Mix(C,Salt,.42*B[IxSalt]);
    Out.Pigment=C;

    FNestLook L;
    L.Shadow=0x30284E; L.Soil=0x7FA8B4; L.Lip=0xD8D0EE; L.Stain=.35; L.Weep=.3; L.Fissure=.85; L.Slant=.4; L.Bed=.7;
    Settle(Face,Out,L);
    Out.Depth=Sat(Out.Depth);
}

inline FSeamStyle Style(int32 Slot)
{
    const uint32 Indigo=0x30264F,Salt=0xD8D0EE,Rose=0xB08CB0;
    if(Slot>=NestHollowSlot)return NestStyle(Slot,Indigo,Rose,0x86B4BC,.45f,.4f);
    if(Slot==SharedSlot)return JointStyle(Indigo,Rose,.55f,.75f,.6f,1.f);
    if(Slot>SharedSlot)return FSeamStyle();
    switch(Slot%5)
    {
    case 0: return FissureStyle(Indigo,Rose,1.2f,.95f,.75f,1.5f,true);
    case 1: case 2:
    {
        // Cupped shelf: a dusky underside, a salt-rimed nosing and a soft
        // pocket of shade over it.
        FSeamStyle S;
        S.Order=2.f; S.FarGrow=1.2f; S.Taper=.45f; S.Fade=.6f; S.Fray=.4f; S.FrayScale=8.f;
        AddStop(S,RimAt(-2.f));
        AddStop(S,StopAt(-1.15f,0x40366A,.4f,.78f,0.f,.8f,.8f,-.15f));
        AddStop(S,StopAt(-.35f,Salt,.6f,1.3f,.1f,.5f,.4f,.35f));
        AddStop(S,StopAt(.5f,Indigo,.6f,.55f,-.1f,.85f,.8f));
        AddStop(S,RimAt(2.2f));
        AddFarStop(S,RimAt(-1.4f));
        AddFarStop(S,StopAt(-.45f,Salt,.6f,1.3f,.1f,.5f,.4f,.3f));
        AddFarStop(S,StopAt(.6f,Indigo,.6f,.56f,-.1f,.85f,.8f));
        AddFarStop(S,RimAt(2.1f));
        return S;
    }
    case 3:
    {
        FSeamStyle S=BrowStyle(Indigo,Salt,.4f,1.4f,.75f,.8f,1.f,true);
        S.Stops[2].Hold=.5f; S.FarStops[2].Hold=.5f;
        S.Stops[2].Faint=.15f; S.FarStops[2].Faint=.2f;
        return S;
    }
    default: return HairStyle(0x3A3060,.2f,.75f,.5f);
    }
}
}
}

void MirrorSculpt(const FRockFace& Face,FSculpt& Out){Kit::MirrorRock::Build(Face,Out);}
FSeamStyle MirrorStyle(int32 Slot){return Kit::MirrorRock::Style(Slot);}
FCarving MirrorFace(const FRockFace& Face)
{
    FSculpt Out;
    MirrorSculpt(Face,Out);
    return Kit::Finish(Face,Out);
}
}
