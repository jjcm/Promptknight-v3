#include "NightRockFace.h"
#include "NightScarpKit.inl"

// Maple Vale: floodplain sandstone. A few long faults split the wall into
// piers and throw the rust seams up or down between them. The seams swell,
// pinch out and step; inside each pier the odd shorter joint leans off a
// seam and dies in the bed. Weathering has rounded the blocks and softened
// every parting.
namespace ShoalArt
{
namespace Kit
{
namespace MapleRock
{
constexpr double PierPitch=17.,PierJitter=.3;
constexpr double BedPitch=9.6,BedJitter=.24;
enum { Relief,Tone,Rust,Shade,Worn,Lamina,Perch,Count };

struct FRust { double Gap=0.,Open=0.,Tone=1.; int32 Key=0; };

// One iron seam as it crosses a pier.
inline FRust Iron(int32 Pier,int32 Cut,double G,double U,int32 S)
{
    FRust I;
    I.Gap=G; I.Key=KeyOf(Pier,Cut,S+3);
    const double Rank=R01(Cut,S,21);
    if(Rank<.22)return I;
    const FStretch St=Stretch(Cut*31+(Pier&1023),U,24.,.8,.85,5.,S+22,1.5);
    I.Key=KeyOf(Pier,Cut*64+(St.Id&63),S+3);
    if(!St.bLive)return I;
    const int32 Sd=int32(St.H&0xffffU);
    I.Gap=G+.45*Stagger(U/6.5,Sd,.55)+.3*N1(U/10.,Sd+1)+.5*(St.R2-.5);
    I.Open=St.Open*(.55+.55*R01(Cut,S,23))*(.6+.55*St.Lens)*Swell(U,7.,.35,Sd);
    I.Tone=.45+.55*Sm(-.5,.4,N1(U/8.,Sd+2));
    return I;
}

inline void Pierce(const FProbe& P,const FWall& W,double Calm,FSculpt& O,double* R)
{
    const int32 S=W.Salt,Slot=W.Axis*5;
    const double Show=Lies(W,1.,.07)*P.Steep;
    const double ShowB=Lies(W,0.,1.)*(.4+.6*P.Steep);

    // Faults lean and step from bed to bed.
    const double U=Bunch(W.U,70.,S+70)+.07*W.V+1.4*N1(W.V/19.,S+1)+.6*Stagger(W.V/9.,S+2,.55);
    const FRun Pier=Run(U,PierPitch,PierJitter,S+3);

    const double FaultRank=R01(Pier.Near,S,11);
    double FGap=Pier.Gap,FOpen=0.,FTone=1.;
    int32 FKey=KeyOf(Pier.Near,S,1);
    if(FaultRank>.25)
    {
        const FStretch St=Stretch(Pier.Near,W.V,48.,.8,.9,8.,S+12,3.);
        FKey=KeyOf(Pier.Near,St.Id,S+1);
        if(St.bLive)
        {
            const int32 Sd=int32(St.H&0xffffU);
            FGap=Pier.Gap+.06*PickS(St.H,7)*St.Off+.4*N1(W.V/7.,Sd);
            FOpen=St.Open*(.7+.45*R01(Pier.Near,S,13))*Swell(W.V,8.,.32,Sd);
            FTone=.3+.7*St.R2;
        }
    }
    const double FBody=Sat(FOpen);

    // Seams step where a pier has slipped.
    const double Throw=2.2*R11(Pier.Cell,S,14);
    const double Z=W.V+.035*W.U+Throw+1.1*N1(U/23.,S+6)+.06*R11(Pier.Cell,S,71)*(Pier.T-.5)*Pier.Width;
    const FRun Bed=Run(Bunch(Z,40.,S+72),BedPitch,BedJitter,S+7);
    const double EdgeU=Mn(Pier.FromLo,Pier.ToHi);
    FRust Rs=Iron(Pier.Cell,Bed.Near,Bed.Gap,U,S);
    // Seams pinch toward the faults that bound them.
    const double Pinch=Sm(.2,2.4,EdgeU);
    Rs.Open*=Pinch;
    const double Thick=Sat(Rs.Open);

    // At most one inner joint to a storey, leaning off a seam.
    const int32 Pair=Fl(Bed.Cell*.5);
    const bool bThrough=R01(Pier.Cell,Pair,S+31)<.4;
    const int32 Storey=bThrough?Pair+50000:Bed.Cell;
    const uint32 IH=SeedOf(Pier.Cell,Storey,S+32);
    const bool bInner=Unit01(IH)<.45;
    double InnerGap=40.,InnerOpen=0.;
    if(bInner)
    {
        const double Lo=bThrough?CutAt(Pair*2,BedPitch,BedJitter,S+7):Bed.Lo;
        const double Hi=bThrough?CutAt(Pair*2+2,BedPitch,BedJitter,S+7):Bed.Hi;
        const double Zb=Bunch(Z,40.,S+72);
        const double T=(Zb-Lo)/(Hi-Lo);
        const double Where=Pier.Lo+Pier.Width*(.3+.4*Pick(IH,1));
        const double Lean=.22*PickS(IH,2);
        InnerGap=(U-Where-Lean*(Zb-.5*(Lo+Hi))-.35*N1(Zb/6.,int32(IH&0xffffU)))/Rt(1.+Lean*Lean);
        const double Life=.5+.5*Pick(IH,3);
        const double From=Pick(IH,4)<.5?T:1.-T;
        InnerOpen=(.6+.4*Pick(IH,5))*(1.-.7*Calm)*Sm(.3,2.,From*(Hi-Lo))*(1.-Sm(Life*.45,Life*.95,From));
        InnerOpen*=Swell(Zb,5.,.3,int32(IH&0xffffU));
    }

    // Rounded block relief; neighbours differ gently.
    const int32 Block=KeyOf(Pier.Cell,Bed.Cell,S+41);
    const double B1=R11(Block,1),B2=R11(Block,2),B3=R11(Block,3);
    const double EdgeZ=Mn(Bed.FromLo,Bed.ToHi);
    const double Core=Sm(0.,2.2,EdgeZ)*Sm(0.,2.2,EdgeU);
    const double Halves=bInner?(Sm(-1.,1.,InnerGap)-.5)*.14*R11(Block,4)*Sat(InnerOpen):0.;
    const double Cx=Pier.T-.5,Cz=Bed.T-.5;
    const double PierR=Eased(Pier,2.,S,15);
    double Body=.64+.08*PierR+(.11*B1+.16*B2*Cx+.16*B3*Cz)*Core+Halves;
    Body+=.08*(1.-4.*Cz*Cz)-.10*Sm(.6,.95,Bed.T)*Sm(0.,1.,Bed.ToHi)*(.6+.4*B2);
    const double Lam=N1(Z*.55+.8*N1(U/9.,S+8),S+9);
    double H=Body;
    H-=.10*(1.-Roll(EdgeU,1.8))*(.4+.6*FBody);
    H-=.36*FBody*Dell(FGap,1.8);
    H-=.15*Sat(InnerOpen)*Dell(InnerGap,1.2);
    // Iron beds weather back under a rounded lip.
    H-=.20*Thick*Dell(Rs.Gap+.2,1.9);
    H+=.07*Thick*Pulse(Rs.Gap-.8,.7,1.2,2.8);
    H+=.025*Lam*(1.-.6*Calm);

    // A soft recess where a block has crumbled from under a seam.
    double Hollow=0.;
    const FPlot Den=Plot(W.U,W.V,34.,27.,S+51);
    if(PlotR(Den,0)<.3)
    {
        const double HW=3.+1.6*PlotR(Den,1),HH=1.8+.8*PlotR(Den,2);
        const double X=Den.X-(Den.HX-HW-6.)*PlotS(Den,3),Y=Den.Y-(Den.HY-HH-6.)*PlotS(Den,4);
        if(Ab(X)<HW*1.8 && Ab(Y)<HH*1.8)
        {
            Hollow=Scoop(X,Y<0.?Y*1.2:Y,HW,HH,Den.Key&4095);
            H=Lerp(H,.30,Hollow*.75);
        }
    }

    if(O.bSeams)
    {
        const double Hush=1.-.8*Hollow;
        Seam(O,Slot+0,FGap,FOpen*Show,FKey,FTone);
        if(bInner)Seam(O,Slot+1,InnerGap,InnerOpen*Show*Hush,int32(IH&0x3fffffffU),Pick(IH,6));
        for(int32 Par=0;Par<2;++Par)
        {
            double G;
            const int32 Cut=ParityCut(Bed,Par,G);
            FRust Q=Rs;
            if(Cut!=Bed.Near){Q=Iron(Pier.Cell,Cut,G,U,S);Q.Open*=Pinch;}
            Seam(O,Slot+2+Par,Q.Gap,Q.Open*ShowB*Hush,Q.Key,Q.Tone);
        }
        if(O.bFine && FBody>.4)
        {
            const FShoot Sh=Shoot(Pier.Near,FGap,W.V,18.,3.4,.4,0.,S+63);
            Seam(O,Slot+4,Sh,Show*Sat(FBody*1.8-.6)*(1.-.7*Calm)*Hush);
        }
    }

    R[Relief]=H;
    R[Tone]=.5*B1*Core+.5*PierR;
    // Iron bleeds a little way down from some seams.
    const double Bleed=Thick*(1.-Sm(.5,3.6,-Rs.Gap))*Sm(0.,.8,-Rs.Gap)*Sm(0.,.6,N1(U/3.1,Rs.Key&0xffff));
    R[Rust]=Sat(Thick*Dell(Rs.Gap,1.5+1.*Thick)*1.1+.4*Bleed);
    R[Shade]=Mx(Mx(.85*FBody*Dell(FGap,2.4),.5*Sat(InnerOpen)*Dell(InnerGap,1.6)),Mx(Hollow*.6,.3*Thick*Dell(Rs.Gap+.6,1.4)));
    R[Worn]=Sat(.9*Pulse(Rs.Gap-1.,.6,1.2,3.)*Thick+.5*Pulse(-FGap-.8,.6,1.,2.4)*FBody);
    R[Lamina]=Lam;
    R[Perch]=(.4+.6*Thick)*(1.-Sm(.8,3.5,Ab(Bed.Gap-1.2)))*(.5+.55*(1.-Sm(1.5,6.,Mn(EdgeU,Ab(InnerGap)))));
}

inline void Build(const FRockFace& Face,FSculpt& Out)
{
    const FProbe P=Probe(Face,3.365,300);
    const double Mass=N3(P.X,P.Y,P.Z,46.,3.);
    const double Calm=Sm(.05,.5,N3(P.X,P.Y,P.Z,34.,8.));
    FBlend<Count> B;
    for(int32 A=0;A<2;++A)
    {
        const FWall& W=P.Wall[A];
        if(W.Share<=0.)continue;
        double R[Count]={};
        Pierce(P,W,Calm,Out,R);
        B.Add(R,W.Share);
    }
    const double Grain=N3(P.X,P.Y,P.Z,5.,4.);
    Out.Depth=Sat(B[Relief]+.08*Mass+.06*P.Crown+.03*Grain);
    Out.Perch=Sat(B[Perch]);

    const FLinearColor Ochre=Ink(0xC98F4E),Honey=Ink(0xE2AE6C),Amber=Ink(0xBE7A3E),Umber=Ink(0x7A4A2E),IronC=Ink(0xA84A2C);
    FLinearColor C=Mix(Ochre,Amber,Sat(.5+.6*B[Tone]+.4*Mass));
    C=Mix(C,Face.Base,.18);
    C=Mul(C,1.+.05*B[Lamina]+.05*Grain);
    C=Mix(C,Honey,.5*B[Worn]+.25*Sm(.7,.95,Out.Depth));
    C=Mix(C,IronC,.62*Sat(B[Rust]));
    C=Mix(C,Umber,Sat(.6*B[Shade]+.35*(1.-Sm(.1,.45,Out.Depth))));
    Out.Pigment=C;

    FNestLook L;
    L.Shadow=0x5E3420; L.Soil=0x7A5A2C; L.Lip=0xEDBE80; L.Stain=.45; L.Weep=.35; L.Fissure=.9; L.Slant=.15; L.Bed=.7;
    Settle(Face,Out,L);
    Out.Depth=Sat(Out.Depth);
}

inline FSeamStyle Style(int32 Slot)
{
    const uint32 Dark=0x6A3A22,Lit=0xF0C488;
    if(Slot>=NestHollowSlot)return NestStyle(Slot,Dark,Lit,0x7E6A30,.5f);
    if(Slot>=SharedSlot)return FSeamStyle();
    switch(Slot%5)
    {
    case 0: return FissureStyle(Dark,Lit,.95f,.9f,.75f,2.f,true);
    case 1: return JointStyle(0x74422A,Lit,.58f,.75f,.55f,1.5f);
    case 2: case 3:
    {
        // Burnt sienna soaking out into the ochre on both sides.
        FSeamStyle S;
        S.Order=1.f; S.FarGrow=1.15f; S.FarPower=.9f; S.Taper=.4f; S.Fade=.6f; S.Fray=.5f; S.FrayScale=8.f;
        AddStop(S,RimAt(-1.25f));
        AddStop(S,StopAt(-.4f,0x8E3A22,.6f,.82f,-.08f,.5f,.35f));
        AddStop(S,StopAt(.3f,0xB04A2A,.62f,1.f,0.f,.5f,.35f));
        AddStop(S,RimAt(1.05f));
        AddFarStop(S,RimAt(-1.2f));
        AddFarStop(S,StopAt(0.f,0xA04026,.66f,.9f,0.f,.5f,.35f));
        AddFarStop(S,RimAt(1.1f));
        return S;
    }
    case 4: return HairStyle(0x7A4628,.2f,.7f,.5f);
    default: return FSeamStyle();
    }
}
}
}

void MapleSculpt(const FRockFace& Face,FSculpt& Out){Kit::MapleRock::Build(Face,Out);}
FSeamStyle MapleStyle(int32 Slot){return Kit::MapleRock::Style(Slot);}
FCarving MapleFace(const FRockFace& Face)
{
    FSculpt Out;
    MapleSculpt(Face,Out);
    return Kit::Finish(Face,Out);
}
}
