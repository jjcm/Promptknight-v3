#include "NightRockFace.h"
#include "NightScarpKit.inl"

// Saffron Dunes: fossil desert dunes. Thick sets of wind-laid sand swell and
// pinch along the wall, each with its own sweep of cross beds that flatten
// toward the floor of the set. Here and there a hard set weathers into a
// heavy hood over a rusty undercut, or a soft one sags into a sand-drifted
// tread; between those lengths the beds melt into one another. Now and then
// the wind has bored a shallow alcove under a bowed crack.
namespace ShoalArt
{
namespace Kit
{
namespace DuneRock
{
enum { IxH,IxTone,IxShade,IxSand,IxLip,IxLam,IxPerch,IxCount };

struct FBound { double Gap=0.,Open=0.,Tone=1.; bool bHood=true; int32 Key=0; };

inline FBound Bound(int32 Cut,double G,double U,int32 S)
{
    FBound B;
    B.Gap=G; B.Key=KeyOf(Cut,0,S+60);
    const double Rank=R01(Cut,S,6);
    B.bHood=R01(Cut,S,4)<.62;
    if(Rank<.2)return B;
    const FStretch St=Stretch(Cut,U,38.,.66,.85,8.,S+5,3.);
    B.Key=KeyOf(Cut,St.Id,S+60);
    if(!St.bLive)return B;
    // Neighbouring lengths of one boundary may weather differently.
    if(St.R2<.25)B.bHood=!B.bHood;
    const int32 Sd=int32(St.H&0xffffU);
    B.Gap=G+.7*(St.R-.5)*(1.-Sq(Cl(St.Off/St.Half,-1.,1.)))+.45*N1(U/8.,Sd)+.3*Stagger(U/7.,Sd+1,.6);
    B.Open=St.Open*(.45+.75*St.Lens)*(.75+.4*Rank)*Swell(U,9.,.3,Sd);
    B.Tone=.3+.7*Sm(-.5,.4,N1(U/6.5,Sd+2));
    return B;
}

inline void Drift(const FProbe& P,const FWall& W,double Calm,FSculpt& O,double* R)
{
    const int32 S=W.Salt,Slot=W.Axis*5;
    const double Show=Lies(W,0.,1.)*(.4+.6*P.Steep);

    // Sets thicken and thin along the wall.
    const double Sag=2.6*N1(W.U/37.,S+1)+.8*N1(W.U/13.,S+2);
    const double Z=W.V+Sag+2.2*N2(W.U/45.+S,W.V/30.);
    const FRun Set=Run(Z,12.,.2,S+3);

    const FBound Lo=Bound(Set.Cell,Set.FromLo,W.U,S);
    const FBound Hi=Bound(Set.Cell+1,-Set.ToHi,W.U,S);
    const FBound& Nr=Set.FromLo<Set.ToHi?Lo:Hi;
    const double LoB=Sat(Lo.Open),HiB=Sat(Hi.Open);

    // Cross beds inside the set, mostly carried as soft colour.
    const uint32 SH=SeedOf(Set.Cell,S,7);
    const double Dir=Unit01(SH)<.5?-1.:1.;
    const double Dip=.22+.3*Pick(SH,1);
    const double Hn=Set.FromLo;
    const double Sweep=W.U*Dir+Pick(SH,2)*50.;
    const double Curve=N1(Sweep/18.,Set.Cell&0xffff)*2.5;
    // Laminae steepen upward: tangential toes, truncated heads.
    const double Toe=4.*Hn/(Hn+4.);
    const double Phase=.8*Hn+.7*Toe+Dip*Sweep*.8+Curve;
    const double LamPitch=5.+2.5*Pick(SH,3);
    const FRun Lam=Run(Phase,LamPitch,.3,S+11+(Set.Cell&511));
    const double LamTone=Eased(Lam,1.8,Set.Cell,S+12);
    const double LamMask=Sm(.25,.7,Pick(SH,4))*(1.-.7*Calm)*Sm(.5,3.,Set.FromLo)*Sm(.5,2.5,Set.ToHi);

    // Body of the set: swells in the middle, tucks in top and bottom.
    const double Hard=Eased(Set,2.5,S,15);
    const double Belly=Sn(3.14159265*Sat(Set.T));
    double H=.50+.14*Hard+.18*Belly;
    const double Broad=N1(W.U/14.+Set.Cell*7.3,S+16)*Sm(0.,2.,Ab(Set.Gap));
    H+=.13*Broad;
    // Hood above a boundary juts; the rock just under it is scoured back.
    double Scour=0.,Hood=0.,Sift=0.,Brow=0.;
    for(int32 K=0;K<2;++K)
    {
        const FBound& Bd=K?Hi:Lo;
        const double Bd1=K?HiB:LoB;
        if(Bd1<=0.)continue;
        // Fades out before the far side of the set, where this boundary is dropped.
        const double G=Bd.Gap,Hold=Bd1*(1.-Sm(Set.Width*.55,Set.Width*.8,Ab(G)));
        const double Sc=Hold*Sm(-.9,.9,-G)*(1.-Sm(.8,Bd.bHood?4.4:2.6,-G));
        const double Hd=Hold*Pulse(G+.6,1.3,2.2,5.);
        H+=.15*Hd-(Bd.bHood?.30:.15)*Sc;
        Scour=Mx(Scour,Sc*(Bd.bHood?1.:.6));
        Hood=Mx(Hood,Hd);
        Brow=Mx(Brow,Hd*(Bd.bHood?1.:.4));
        Sift=Mx(Sift,(Bd.bHood?.2:.8)*Hold*Pulse(G+1.4,1.,2.,3.8));
    }
    H+=.03*LamTone*LamMask;

    // Wind alcove with a bowed crack over one shoulder.
    double Cave=0.,Floor=0.,Crack=0.,Apron=0.;
    const FPlot D=Plot(W.U,W.V,54.,40.,S+20);
    if(PlotR(D,0)<.5)
    {
        const double M=PlotR(D,1)<.5?-1.:1.;
        const double RX=5.+2.5*PlotR(D,2),RY=3.+1.2*PlotR(D,3);
        const double X=(D.X-(D.HX-RX-11.)*PlotS(D,4))*M,Y=D.Y+2.-(D.HY-RY-12.)*PlotS(D,5);
        if(Ab(X)<RX+10. && Ab(Y)<RY+10.)
        {
            const double YY=Y<0.?Y*1.5:Y;
            Cave=Sat(1.25*Scoop(X,YY,RX,RY,D.Key&4095));
            Floor=Cave*(1.-Sm(-RY*.6,RY*.1,Y));
            const double G=Oval(X,YY,RX,RY);
            Apron=(1.-Cave)*(1.-Sm(0.,3.5,G))*(1.-Sm(-RY*.6,0.,Y));
            H=Lerp(H,.16+.2*Floor,Cave*.9);

            if(PlotR(D,12)<.7)
            {
                FCourse Arc;
                Arc.A0=-RX*.5; Arc.C0=RY+2.6+PlotR(D,9);
                Arc.A1=RX+5.; Arc.C1=-RY*.4-1.5*PlotR(D,8);
                Arc.Bow=2.2; Arc.Wob=.4; Arc.Beat=6.; Arc.Seed=D.Key&4095;
                const FStroke A=Follow(Arc,X,Y);
                const double AG=Taper(A,Arc.A1-Arc.A0,4.,5.);
                Crack=AG*Dell(A.Gap,1.2);
                H-=.16*Crack;
                if(O.bSeams)
                {
                    const double In=Clear(D.Inside(),1.,2.);
                    Seam(O,Slot+3,A.Gap,AG*Show*In,D.Key,.7);
                    if(O.bFine && AG>0.)
                    {
                        const FShoot Sh=Shoot(D.Key&0xffff,A.Gap,X,14.,3.,.6,1.,S+41);
                        Seam(O,Slot+4,Sh,AG*Show*In);
                    }
                }
            }
        }
    }

    if(O.bSeams)
    {
        const double Hush=1.-Sat(Cave*1.6);
        // Hoods and treads ride in separate slots so each keeps its own profile.
        Seam(O,Slot+0,Nr.Gap,Nr.bHood?Nr.Open*Show*Hush:0.,Nr.Key,Nr.Tone);
        Seam(O,Slot+2,Nr.Gap,Nr.bHood?0.:Nr.Open*Show*Hush,Nr.Key,Nr.Tone);
        // Only a few laminae are drawn, in long faint sweeps.
        if(LamMask>.05 && R01(Lam.Near,Set.Cell,S+14)<.5)
        {
            const FStretch St=Stretch(Lam.Near*17+(Set.Cell&255),Sweep,34.,.7,.8,8.,S+17,3.);
            const double Norm=1./Rt(1.+Sq(Dip*.8));
            if(St.bLive)Seam(O,Slot+1,Lam.Gap*Norm,St.Open*(.5+.5*St.Lens)*LamMask*Show*Hush*Clear(Lam.Room,.2,.8),
                             KeyOf(Set.Cell,Lam.Near*16+(St.Id&15),S+2),St.R);
        }
    }

    R[IxH]=H;
    R[IxTone]=.55*Hard+.4*LamTone*LamMask+.3*Broad;
    R[IxShade]=Mx(Mx(.8*Cave*(1.-.7*Floor),Scour*.8),Crack*.5);
    R[IxSand]=Sat(Floor+Apron*.7+Sift);
    R[IxLip]=Mx(Brow,.3*Hood);
    R[IxLam]=LamMask*Sn(Lam.T*6.2831853)*.5;
    R[IxPerch]=Sat(Mx(Floor*1.2+Apron,(Lo.bHood?.55:1.)*Mx(LoB,.25)*(1.-Sm(1.,4.,Ab(Lo.Gap-1.)))));
}

inline void Build(const FRockFace& Face,FSculpt& Out)
{
    const FProbe P=Probe(Face,-1.294,500);
    const double Mass=N3(P.X,P.Y,P.Z,52.,11.);
    const double Calm=Sm(.1,.55,N3(P.X,P.Y,P.Z,35.,12.));
    FBlend<IxCount> B;
    for(int32 A=0;A<2;++A)
    {
        if(P.Wall[A].Share<=0.)continue;
        double R[IxCount]={};
        Drift(P,P.Wall[A],Calm,Out,R);
        B.Add(R,P.Wall[A].Share);
    }
    Out.Depth=Sat(B[IxH]+.10*Mass+.07*P.Crown);
    Out.Perch=B[IxPerch];

    const FLinearColor Burnt=Ink(0xD27A45),Rust=Ink(0xAE4A2A),Apricot=Ink(0xEBA672),Maroon=Ink(0x7E3422),Saffron=Ink(0xEDB46A);
    FLinearColor C=Ramp(Rust,Burnt,Apricot,Sat(.5+.5*B[IxTone]+.25*Mass));
    C=Mix(C,Face.Base,.2);
    C=Mul(C,1.+.09*B[IxLam]);
    C=Mix(C,Apricot,.45*B[IxLip]);
    C=Mix(C,Maroon,Sat(.65*B[IxShade]+.3*(1.-Sm(.1,.4,Out.Depth))));
    C=Mix(C,Saffron,Sat(.6*B[IxSand]+.55*Sm(.5,.8,P.N.Z)));
    Out.Pigment=C;

    FNestLook L;
    L.Shadow=0x7A3420; L.Soil=0xE0A868; L.Lip=0xF0B47A; L.Stain=.5; L.Weep=.3; L.Fissure=.7; L.Slant=.12; L.Bed=1.;
    Settle(Face,Out,L);
    Out.Depth=Sat(Out.Depth);
}

inline FSeamStyle Style(int32 Slot)
{
    const uint32 Maroon=0x7A3020,Lit=0xF4C08C,Saffron=0xEDB878;
    if(Slot>=NestHollowSlot)return NestStyle(Slot,Maroon,Lit,Saffron,.55f,.4f);
    if(Slot>=SharedSlot)return FSeamStyle();
    switch(Slot%5)
    {
    case 0: return BrowStyle(Maroon,Lit,.6f,1.7f,.8f,.75f,1.5f,true);
    case 1:
    {
        // A faint rusty parting in the grain.
        FSeamStyle S=WashStyle(0x9A4228,.55f,.6f,.5f,.84f,.8f,.4f,.5f,true);
        S.FarGrow=1.5f; S.FarGate=.3f; S.FarPower=.7f;
        return S;
    }
    case 2:
    {
        // Sand sifted onto a tread, melting into the rock above and below.
        FSeamStyle S;
        S.Order=1.f; S.FarGrow=1.2f; S.FarPower=.9f; S.Taper=.4f; S.Fade=.65f; S.Fray=.5f; S.FrayScale=8.f;
        AddStop(S,RimAt(-1.5f));
        AddStop(S,StopAt(-.35f,Saffron,.55f,1.12f,.1f,.4f,.45f,.3f));
        AddStop(S,StopAt(.45f,0x8A3A24,.45f,.74f,0.f,.8f,.85f));
        AddStop(S,RimAt(1.5f));
        AddFarStop(S,RimAt(-1.5f));
        AddFarStop(S,StopAt(-.4f,Saffron,.5f,1.1f,.1f,.4f,.45f,.25f));
        AddFarStop(S,StopAt(.5f,0x8A3A24,.45f,.76f,0.f,.8f,.85f));
        AddFarStop(S,RimAt(1.5f));
        return S;
    }
    case 3: return JointStyle(0x6E2A1C,Lit,.5f,.85f,.5f,2.2f);
    default: return HairStyle(Maroon,.2f,.7f,1.2f);
    }
}
}
}

void DuneSculpt(const FRockFace& Face,FSculpt& Out){Kit::DuneRock::Build(Face,Out);}
FSeamStyle DuneStyle(int32 Slot){return Kit::DuneRock::Style(Slot);}
FCarving DuneFace(const FRockFace& Face)
{
    FSculpt Out;
    DuneSculpt(Face,Out);
    return Kit::Finish(Face,Out);
}
}
