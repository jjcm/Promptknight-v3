#include "NightRockFace.h"
#include "NightScarpKit.inl"

// Goldwind Downs: honey-white chalk laid down in a warm sea. Wind has rounded
// it into buttresses and pecked out loose ranks of scaly ledges, long and
// short, high and low, each a worn white brow over a scooped honey hollow.
// Lopsided forks wander down through them and meet in a shaded knot.
namespace ShoalArt
{
namespace Kit
{
namespace GoldRock
{
enum { IxH,IxTone,IxShade,IxScoop,IxBrow,IxPerch,IxCount };

constexpr double RowPitch=6.4,RowJitter=.16;

struct FLens { double Gap=0.,Open=0.,Tone=1.; int32 Key=0; };
inline FLens Lens(double U,double Z,int32 Row,int32 S,double Calm)
{
    FLens L;
    const double Base=CutAt(Row,RowPitch,RowJitter,S+40);
    const uint32 RH=SeedOf(Row,S,41);
    const double Every=13.+9.*Unit01(RH);
    const FStretch St=Stretch(Row,U,Every,.72,.5+.35*Pick(RH,1),3.5,S+43,1.6);
    L.Key=KeyOf(St.Id,Row,S+50);
    L.Gap=Z-Base;
    if(!St.bLive)return L;
    const double Tc=Cl(St.Off/St.Half,-1.25,1.25);
    const double Bow=(Pick(St.H,7)<.75?1.:-.6)*(.3+.6*Pick(St.H,8));
    const double Skew=.11*St.Half*PickS(St.H,9);
    const double Line=Base+.55*PickS(St.H,10)+Bow*(.6-Tc*Tc)+Cl(Skew,-1.,1.)*Tc+.22*N1(U/4.5,int32(St.H&0xffffU));
    L.Gap=Z-Line;
    L.Open=St.Open*(.5+.65*St.Lens)*(.75+.4*St.R2)*(1.-.6*Calm);
    L.Tone=.35+.65*Pick(St.H,11);
    return L;
}

inline void Chalk(const FProbe& P,const FWall& W,double Calm,FSculpt& O,double* R)
{
    const int32 S=W.Salt,Slot=W.Axis*5;
    const double Show=Lies(W,1.,.3)*P.Steep;
    const double ShowL=Lies(W,0.,1.)*(.3+.7*P.Steep);

    // Rounded buttresses.
    const double BU=W.U+2.5*N1(W.V/27.,S+1);
    const FRun Bt=Run(BU,12.,.28,S+2);
    const double Round=Sn(3.14159265*Bt.T);
    double H=.40+.36*Round*(1.5-.5*Round)*(.85+.15*Eased(Bt,3.,S,3))+.06*Eased(Bt,3.,S,4);

    // The great fork.
    double Cut=0.,Knot=0.,NearF=0.;
    const FPlot Q=Plot(W.U,W.V,42.,58.,S+10);
    if(PlotR(Q,0)<.85)
    {
        const double M=PlotR(Q,1)<.5?-1.:1.;
        const double X=Q.X*M,Y=Q.Y;
        const double KX=-3.+3.*PlotS(Q,2),KY=-7.-5.*PlotR(Q,3);
        const double Spread=8.+4.*PlotR(Q,4);
        FCourse A;
        A.A0=-25.; A.A1=25.; A.C0=KX+1.5; A.C1=KX-Spread*.5-1.;
        A.Bow=1.2; A.Wob=1.1; A.Beat=10.; A.Seed=Q.Key&4095;
        // Pass through the knot.
        const double Fix=KX-CourseAt(A,KY);
        A.C0+=Fix; A.C1+=Fix;
        FCourse Bc;
        Bc.A0=KY; Bc.C0=KX; Bc.A1=Mn(24.,KY+24.+10.*PlotR(Q,8)); Bc.C1=Mn(KX+Spread+2.*PlotR(Q,7),15.);
        Bc.Bow=1.6; Bc.Wob=.9; Bc.Beat=9.; Bc.Seed=(Q.Key>>7)&4095;
        const FStroke SA=Follow(A,Y,X),SB=Follow(Bc,Y,X);
        const double In=Clear(Q.Inside(),1.5,3.);
        const double GA=Taper(SA,50.,8.,8.)*Swell(Y,9.,.3,A.Seed)*In*(.75+.25*Sm(-.6,-.1,N1(Y/14.,A.Seed+5)));
        const double GB=Taper(SB,Bc.A1-Bc.A0,0.,10.)*Sm(-.5,2.,Y-KY)*.9*Swell(Y,8.,.3,Bc.Seed)*In;
        Cut=Mx(Sat(GA)*Dell(SA.Gap,1.4+.8*Sat(GA)),Sat(GB)*Dell(SB.Gap,1.6));
        NearF=Mx(Sat(GA)*Dell(SA.Gap,4.),Sat(GB)*Dell(SB.Gap,3.5));
        Knot=1.-Sm(0.,5.5,Rt(Sq(X-KX)+Sq((Y-KY)*.8)));
        H-=.40*Cut+.22*Knot;
        if(O.bSeams)
        {
            const double Tn=.4+.6*Sm(-.5,.5,N1(Y/8.,A.Seed+9));
            Seam(O,Slot+0,SA.Gap*M,GA*Show*(1.+.4*Knot),Q.Key,Tn);
            Seam(O,Slot+1,SB.Gap*M,GB*Show*(1.+.4*Knot),Q.Key,Tn);
            if(GA>.25)
            {
                const FShoot Sh=Shoot(Q.Key&0xfffff,SA.Gap,Y,15.,3.6,.5,1.,S+60);
                Seam(O,Slot+4,Sh,Sat(GA*1.6-.4)*Show*In*(1.-Knot),.6);
            }
        }
    }

    // Ledges.
    const double Z=W.V+.05*W.U+1.6*N1(W.U/25.,S+5)+.5*N1(W.U/9.,S+6);
    const FRun Row=Run(Z,RowPitch,RowJitter,S+40);
    double Scoop1=0.,Brow=0.,Seat=0.;
    for(int32 Par=0;Par<2;++Par)
    {
        double Unused;
        const int32 K=ParityCut(Row,Par,Unused);
        FLens L=Lens(W.U,Z,K,S,Calm);
        L.Open*=1.-.85*Sat(NearF*1.5);
        const double Hold=Sat(L.Open)*(1.-Sm(3.,4.2,Ab(L.Gap)));
        const double Sc=Hold*(1.-Sm(.4,3.,-L.Gap))*Sm(-.6,.6,-L.Gap);
        const double Br=Hold*Pulse(L.Gap+.5,.8,1.3,2.6);
        Scoop1=Mx(Scoop1,Sc); Brow=Mx(Brow,Br);
        Seat=Mx(Seat,Sat(L.Open)*(1.-Sm(.8,3.,Ab(L.Gap-.8))));
        if(O.bSeams)Seam(O,Slot+2+Par,L.Gap,L.Open*ShowL,L.Key,L.Tone);
    }
    H+=.15*Brow-.26*Scoop1;

    R[IxH]=H;
    R[IxTone]=Eased(Bt,3.,S,4);
    R[IxShade]=Sat(Mx(Cut*.85,Mx(Knot*.6,NearF*.4))+.3*(1.-Sm(0.,2.5,Ab(Bt.Gap))));
    R[IxScoop]=Scoop1;
    R[IxBrow]=Brow;
    R[IxPerch]=Sat(Seat*.7+NearF*.6+Knot);
}

inline void Build(const FRockFace& Face,FSculpt& Out)
{
    const FProbe P=Probe(Face,4.102,600);
    const double Mass=N3(P.X,P.Y,P.Z,45.,13.);
    const double Calm=Sm(.15,.6,N3(P.X,P.Y,P.Z,30.,14.));
    FBlend<IxCount> B;
    for(int32 A=0;A<2;++A)
    {
        if(P.Wall[A].Share<=0.)continue;
        double R[IxCount]={};
        Chalk(P,P.Wall[A],Calm,Out,R);
        B.Add(R,P.Wall[A].Share);
    }
    const double Chalky=N3(P.X,P.Y,P.Z,6.,15.);
    Out.Depth=Sat(B[IxH]+.08*Mass+.06*P.Crown+.03*Chalky);
    // Gorse likes the shoulders just under the downs.
    Out.Perch=Sat(B[IxPerch]*.8+.3*Sat(P.Crown+.2));

    const FLinearColor Ivory=Ink(0xDCCBAE),Cream=Ink(0xF0E4CA),Honey=Ink(0xC9A878),Taupe=Ink(0x8C7E6C);
    FLinearColor C=Mix(Ivory,Face.Base,.25);
    C=Mix(C,Ink(0xCDBFA8),Sat(.4+.5*B[IxTone]+.4*Mass)*.6);
    C=Mul(C,1.+.035*Chalky);
    C=Mix(C,Honey,.65*Sat(B[IxScoop]));
    C=Mix(C,Cream,.65*Sat(B[IxBrow])+.25*Sm(.75,.95,Out.Depth));
    C=Mix(C,Taupe,Sat(.72*B[IxShade]+.32*(1.-Sm(.15,.45,Out.Depth))));
    Out.Pigment=C;

    FNestLook L;
    L.Shadow=0x7E6E5A; L.Soil=0x8C8A48; L.Lip=0xF4EAD2; L.Stain=.45; L.Weep=.3; L.Fissure=.85; L.Slant=.3; L.Bed=.7;
    Settle(Face,Out,L);
    Out.Depth=Sat(Out.Depth);
}

inline FSeamStyle Style(int32 Slot)
{
    const uint32 Taupe=0x85745E,Cream=0xFBF3E0,Honey=0xB8925F;
    if(Slot>=NestHollowSlot)return NestStyle(Slot,Taupe,Cream,0x8E8C4A,.5f);
    if(Slot>=SharedSlot)return FSeamStyle();
    switch(Slot%5)
    {
    case 0: return FissureStyle(Taupe,Cream,1.05f,.85f,.8f,2.f,true);
    case 1: return FissureStyle(Taupe,Cream,.9f,.8f,.7f,1.9f);
    case 2: case 3: return BrowStyle(Honey,Cream,.55f,1.6f,.6f,.9f,1.f,true);
    default: { FSeamStyle S=JointStyle(Taupe,Cream,.4f,.65f,0.f,1.6f); S.FarGate=.4f; return S; }
    }
}
}
}

void GoldSculpt(const FRockFace& Face,FSculpt& Out){Kit::GoldRock::Build(Face,Out);}
FSeamStyle GoldStyle(int32 Slot){return Kit::GoldRock::Style(Slot);}
FCarving GoldFace(const FRockFace& Face)
{
    FSculpt Out;
    GoldSculpt(Face,Out);
    return Kit::Finish(Face,Out);
}
}
