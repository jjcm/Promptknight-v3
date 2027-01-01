#include "NightRockFace.h"
#include "NightScarpKit.inl"

// Tea Terraces: uplifted seabed limestone dissolved by monsoon rain. Deep
// clefts wander down from above and fork like roots, moss packed in their
// throats. Between them lie tilted slabs crossed here and there by short,
// worn calcite veins, belts of rounded rain flutes, and the odd shallow
// solution scoop.
namespace ShoalArt
{
namespace Kit
{
namespace TeaRock
{
enum { Relief,Tone,Shade,Moss,Flute,Perch,Gleam,Count };

constexpr double CleftPitch=27.,CleftEvery=64.;

// One length of cleft with the root that forks from it.
struct FCleft
{
    double Gap=64.,Open=0.;
    double FGap=64.,FOpen=0.;
    double Knot=0.;
    int32 Key=0;
};

inline FCleft Cleft(int32 Cut,double G,double V,int32 S)
{
    FCleft C;
    const FStretch St=Stretch(Cut,V,CleftEvery,.82,.92,9.,S+10,3.);
    C.Key=KeyOf(Cut,St.Id,S+11);
    C.Gap=C.FGap=G;
    if(!St.bLive)return C;
    const int32 Sd=int32(St.H&0xffffU);
    // Each length leans its own way and steps as it descends.
    const double Lean=.07*PickS(St.H,7);
    const double Shift=Lean*St.Off+Wander(V,9.,1.2,Sd);
    C.Gap=(G-Shift)/Rt(1.+Lean*Lean);
    // Heavier above, thinning as it runs down.
    const double Body=(.55+.6*Sm(.05,.75,St.T))*(.8+.35*St.R);
    C.Open=St.Open*Body*Swell(V,8.,.28,Sd);

    // The fork.
    const double Way=Pick(St.H,8)<.5?-1.:1.;
    const double Split=St.Half*(.05+.5*Pick(St.H,9));
    const double Down=Split-St.Off;                 // metres below the fork
    const double Len=Mn(St.Half+Split-3.,14.+10.*Pick(St.H,10));
    const double Splay=Mn((4.+2.5*Pick(St.H,11))/Mx(Len,6.),.5);
    const double Q=Cl(Down/Mx(Len,6.),-.15,1.2);
    const double Out=Splay*Len*(1.5*Q-.5*Q*Q);
    const double Slope=Splay*(1.5-Q);
    C.FGap=(C.Gap-Way*Out-Way*.5*N1(Down/6.,Sd+3)*Sat(Q*2.))/Rt(1.+Slope*Slope);
    if(Pick(St.H,12)<.8 && Len>6.)
        C.FOpen=Sm(-.5,2.5,Down)*(1.-Sm(.45,1.,Q))*(.75+.3*St.R2)*Swell(V,6.,.25,Sd+5)*St.Open;
    C.Knot=St.Open*Dell(Down-1.,5.)*Dell(C.Gap,4.);
    return C;
}

inline void Carve(const FProbe& P,const FWall& W,double Flutes,double Calm,FSculpt& O,double* R)
{
    const int32 S=W.Salt,Slot=W.Axis*5;
    const double Show=Lies(W,1.,.15)*P.Steep;

    // Broad leaning slabs.
    const double U=W.U-.18*W.V+2.*N1(W.V/23.,S+1);
    const FRun Slab=Run(U,13.,.25,S+2);
    const double R1=R11(Slab.Cell,S,3),R2=R11(Slab.Cell,S,4);
    const double Edge=Ab(Slab.Gap);
    double H=.62+.11*R1+.2*R2*(Slab.T-.5);
    H=Lerp(.46,H,.25+.75*Roll(Edge,2.2));

    // Rain flutes: rounded ribs between soft grooves, gathered in belts.
    const double FU=W.U+.10*W.V+1.4*N1(W.V/15.+W.U*.02,S+5);
    const FRun Rib=Run(FU,3.6,.22,S+6);
    const double Arch=Sn(Rib.T*3.14159265);
    const double Fluted=Flutes*(.55+.45*(.5+.5*Eased(Rib,1.2,S,7)))*(.65+.35*Sm(-.6,.3,N1(W.V/11.+W.U*.05,S+13)));
    H=Lerp(H,.34+.48*Arch*Arch*(2.-Arch)*(.85+.12*Eased(Rib,1.5,S,8)),Fluted);

    // Clefts.
    const double CU=W.U-.10*W.V+3.*N1(W.V/31.,S+14)+1.2*N1(W.V/13.+W.U*.03,S+15);
    const FRun Fam=Run(CU,CleftPitch,.16,S+16);
    const FCleft C=Cleft(Fam.Near,Fam.Gap,W.V,S);
    const double Keep=1.-.55*Flutes;
    const double Room=Clear(Fam.Room,1.,2.5);
    const double GA=C.Open*Keep,GB=C.FOpen*Keep*Room;
    const double Cut=Mx(Sat(GA)*Dell(C.Gap,1.3+1.5*Sat(GA)),Sat(GB)*Dell(C.FGap,1.1+1.1*Sat(GB)));
    const double Throat=Mx(Sat(GA)*Dell(C.Gap,4.2),Sat(GB)*Dell(C.FGap,3.2));
    H=Lerp(H,Mn(H,.16),Cut*.85);
    H-=.08*Throat;
    // A rounded, paler shoulder beside the cleft.
    const double Cheek=Sat(GA)*Pulse(-C.Gap-1.,1.2,2.,4.5);
    H+=.06*Cheek;

    // A lone, shorter joint on some slab edges, well away from clefts.
    double JOpen=0.,JGap=Slab.Gap;
    const FStretch J=Stretch(Slab.Near,W.V,30.,.5,.5,5.,S+9,3.);
    if(J.bLive)
    {
        JGap=Slab.Gap-.5*Wander(W.V,6.,.8,int32(J.H&0xffffU));
        JOpen=J.Open*(.6+.4*J.R)*(1.-Flutes)*(1.-.6*Calm)*Sm(4.,8.,Ab(C.Gap))*Clear(Slab.Room,.8);
    }
    H-=.16*JOpen*Dell(JGap,1.3);

    // Shallow solution scoop, soft all round.
    double Cave=0.;
    const FPlot D=Plot(W.U+11.,W.V+7.,41.,37.,S+20);
    if(PlotR(D,0)<.3)
    {
        const double RX=3.+1.6*PlotR(D,1),RY=2.4+1.2*PlotR(D,2);
        const double X=D.X-(D.HX-RX-6.)*PlotS(D,3),Y=D.Y-(D.HY-RY-6.)*PlotS(D,4);
        if(Ab(X)<RX*1.8 && Ab(Y)<RY*1.8)
        {
            Cave=Scoop(X,Y+.15*X,RX,RY,D.Key&4095)*(1.-Flutes)*Sm(3.,7.,Ab(C.Gap));
            H=Lerp(H,.30+.12*Sat(-Y/RY),Cave*.8);
        }
    }

    if(O.bSeams)
    {
        const double Lit=.35+.65*Sm(-.5,.5,N1(W.V/7.,C.Key&1023));
        Seam(O,Slot+0,C.Gap,1.15*GA*Show,C.Key,Lit);
        Seam(O,Slot+1,C.FGap,1.1*GB*Show,C.Key,Lit);
        Seam(O,Slot+2,JGap,.9*JOpen*Show*(1.-Cave),KeyOf(Slab.Near,J.Id,S+3),J.R2);
        if(O.bFine && GA>.3)
        {
            const FShoot Sh=Shoot(C.Key&0xfffff,C.Gap,W.V,17.,3.6,.4,-1.,S+50);
            Seam(O,Slot+3,Sh,Sat(GA*1.6-.5)*Show*(1.-.7*Calm));
        }
    }

    R[Relief]=H;
    R[Tone]=Eased(Slab,2.,S,3);
    R[Shade]=Mx(Mx(Sat(Cut*.8+.45*Throat),.45*JOpen*Dell(JGap,1.8)),Cave*.6);
    R[Moss]=Sat(Throat*1.25-.15+C.Knot*.5)*(.6+.4*N1(W.V/5.+W.U/6.,S+40));
    R[Flute]=Fluted*(1.-Arch);
    R[Gleam]=Cheek;
    R[Perch]=Sat(Mx(Sat(GA*1.3)*(1.-Sm(1.5,6.,Ab(C.Gap))),.9*Sat(GB*1.3)*(1.-Sm(1.,5.,Ab(C.FGap))))+C.Knot+.35*JOpen*Dell(JGap,4.)+.3*Cave);
}

inline void Build(const FRockFace& Face,FSculpt& Out)
{
    const FProbe P=Probe(Face,1.166,100);
    const double Mass=N3(P.X,P.Y,P.Z,50.,1.);
    const double Flutes=Sm(.12,.42,N2(P.X/38.+P.Z/160.,P.Y/38.-P.Z/190.+5.));
    const double Calm=Sm(.0,.5,N3(P.X,P.Y,P.Z,30.,2.));
    FBlend<Count> B;
    for(int32 A=0;A<2;++A)
    {
        if(P.Wall[A].Share<=0.)continue;
        double R[Count]={};
        Carve(P,P.Wall[A],Flutes,Calm,Out,R);
        B.Add(R,P.Wall[A].Share);
    }

    // Tilted beds. Only some partings hold calcite, in short worn lengths
    // that step and swell.
    const double Run1=P.X*.92-P.Y*.39;
    const double Dip=P.Z+.36*(P.X*.39+P.Y*.92)+1.6*N3(P.X,P.Y,P.Z,25.,6.)+.5*N3(P.X,P.Y,P.Z,9.,7.);
    const FRun Bed=Run(Bunch(Dip,30.,176),7.6,.3,177);
    const double Along=.8*Run1+1.1*(P.X*.39+P.Y*.92);
    const bool bVein=R01(Bed.Near,179)<.62;
    double Vein=0.,Gap=Bed.Gap*.94,VTone=1.;
    int32 VKey=KeyOf(Bed.Near,0,181);
    if(bVein)
    {
        const FStretch St=Stretch(Bed.Near,Along,26.,.62,.7,5.,178,2.5);
        VKey=KeyOf(Bed.Near,St.Id,181);
        if(St.bLive)
        {
            Gap+=.45*(St.R-.5)+.35*Stagger(Along/6.,int32(St.H&0xffffU),.6);
            Vein=St.Open*(.55+.5*St.Lens)*(.7+.4*St.R2)*(1.-Flutes)*(1.-Sat(B[Shade]*1.6))*(1.-.5*Calm)*Clear(Bed.Room,.3,1.);
            VTone=.4+.6*St.Lens;
        }
    }
    // Each bed stands a touch proud at its foot.
    const double Step=(Eased(Bed,1.5,180,0)*.08+.10*(.5-Bed.T)*Sm(0.,1.5,Bed.FromLo)*Sm(0.,1.5,Bed.ToHi))*(1.-Flutes);
    const double Lip=Sm(0.,1.2,Bed.FromLo)*Sm(0.,1.2,Bed.ToHi);

    Out.Depth=Sat(B[Relief]+(Step-.05*(1.-Lip))*(1.-Sat(B[Shade]))+.07*Mass+.06*P.Crown);
    Out.Perch=Sat(B[Perch]+.3*Sat(Vein)*Dell(Bed.Gap,3.));
    if(Out.bSeams)Seam(Out,SharedSlot,Gap,Vein*(.35+.65*P.Steep),VKey,VTone);

    const FLinearColor Grey=Ink(0x98A29E),Cool=Ink(0x87949A),Warm=Ink(0xaaa898),Ivory=Ink(0xD9D2BA),
        Deep=Ink(0x55604F),MossC=Ink(0x6F8F34);
    const double Grain=N3(P.X,P.Y,P.Z,7.,9.);
    FLinearColor C=Ramp(Cool,Grey,Warm,Sat(.5+.45*B[Tone]+.35*Mass+.15*Grain));
    C=Mix(C,Face.Base,.22);
    C=Mul(C,1.-.13*B[Flute]+.04*Grain);
    C=Mix(C,Ivory,.3*Sm(.72,.95,Out.Depth)+.3*B[Gleam]+.22*Sat(Vein)*Dell(Gap,1.6)+.2*Sat(P.Crown));
    C=Mix(C,Deep,.62*Sat(B[Shade]+.3*(1.-Sm(.1,.4,Out.Depth))));
    const double Ledge=Sm(.45,.75,P.N.Z)*Sm(-.2,.4,Grain+Mass);
    C=Mix(C,MossC,Sat(.8*B[Moss]+.6*Ledge));
    Out.Pigment=C;

    FNestLook L;
    L.Shadow=0x3E4A38; L.Soil=0x62852E; L.Lip=0xD9D2BA; L.Stain=.6; L.Weep=.7; L.Fissure=1.; L.Slant=.6; L.Bed=1.;
    Settle(Face,Out,L);
    Out.Depth=Sat(Out.Depth);
}

inline FSeamStyle Style(int32 Slot)
{
    const uint32 Dark=0x3F4A38,Lit=0xD6D0BA,Mossy=0x5F7F2C;
    if(Slot>=NestHollowSlot)return NestStyle(Slot,Dark,Lit,Mossy,.7f);
    if(Slot==SharedSlot)
    {
        // Worn calcite: a chalky breath in the stone, no dark selvage.
        FSeamStyle S=WashStyle(0xE0DAC4,.42f,.5f,.6f,1.12f,.45f,.5f,1.f);
        S.Fray=.55f; S.FarGrow=1.5f; S.FarGate=.1f; S.Taper=.5f;
        return S;
    }
    if(Slot>SharedSlot)return FSeamStyle();
    switch(Slot%5)
    {
    case 0: case 1:
    {
        // Mossy-throated cleft with one weathered, paler cheek.
        const float Wd=Slot%5==0?1.35f:1.05f;
        FSeamStyle S;
        S.Order=Slot%5==0?2.f:1.8f; S.FarGrow=1.25f; S.Taper=.45f; S.Fray=.35f; S.FrayScale=8.f;
        AddStop(S,RimAt(-Wd));
        AddStop(S,StopAt(-Wd*.58f,Lit,.4f,1.2f,.2f,.3f,.75f,.12f));
        AddStop(S,StopAt(-Wd*.05f,0x46582A,.65f,.58f,0.f,.85f,.55f));
        AddStop(S,StopAt(Wd*.4f,Mossy,.5f,.82f,-.15f,.7f,.5f));
        AddStop(S,RimAt(Wd*.95f));
        AddFarStop(S,RimAt(-Wd*.75f));
        AddFarStop(S,StopAt(0.f,0x4A5E2C,.7f,.58f,0.f,.85f,.5f));
        AddFarStop(S,StopAt(Wd*.45f,Mossy,.55f,.85f,-.1f,.7f,.5f));
        AddFarStop(S,RimAt(Wd*1.05f));
        return S;
    }
    case 2: return JointStyle(Dark,Lit,.6f,.7f,.6f,1.4f);
    case 3: return HairStyle(Dark,.2f,.75f);
    default: return FSeamStyle();
    }
}
}
}

void TeaSculpt(const FRockFace& Face,FSculpt& Out){Kit::TeaRock::Build(Face,Out);}
FSeamStyle TeaStyle(int32 Slot){return Kit::TeaRock::Style(Slot);}
FCarving TeaFace(const FRockFace& Face)
{
    FSculpt Out;
    TeaSculpt(Face,Out);
    return Kit::Finish(Face,Out);
}
}
