// Shared carving tools for the eight cliff artists. Everything here is in
// metres, keyed to absolute world position, and free of global state, so any
// tile on any worker reads the same rock.
//
// Seams are read only at rock vertices, about 0.8 m apart up close and 2 m
// apart far off, and interpolated linearly between. So every field built here
// keeps close to one metre of gap per metre, bends over several metres, dies
// out before its cell hands over to the next, and runs the same course at
// both levels of detail.
#ifndef NIGHT_SCARP_KIT_INL
#define NIGHT_SCARP_KIT_INL

#include "NightRockFace.h"

namespace ShoalArt
{
namespace Kit
{
// ---------------------------------------------------------------- scalars
inline double Sat(double X){return X<0.?0.:(X>1.?1.:X);}
inline double Lerp(double A,double B,double T){return A+(B-A)*T;}
inline double Sm(double A,double B,double X)
{
    const double T=Sat((X-A)/(B-A));
    return T*T*(3.-2.*T);
}
inline double Lin(double A,double B,double X){return Sat((X-A)/(B-A));}
inline double Ab(double X){return X<0.?-X:X;}
inline double Mn(double A,double B){return A<B?A:B;}
inline double Mx(double A,double B){return A>B?A:B;}
inline double Cl(double X,double A,double B){return X<A?A:(X>B?B:X);}
inline double Sq(double X){return X*X;}
inline int32 Fl(double X){return int32(FMath::FloorToDouble(X));}
inline double Fr(double X){return X-FMath::FloorToDouble(X);}
inline double Sn(double X){return FMath::Sin(X);}
inline double Cs(double X){return FMath::Cos(X);}
inline double Rt(double X){return FMath::Sqrt(X>0.?X:0.);}
// Rises over [0,In] and dies away by Out.
inline double Pulse(double X,double In,double Hold,double Out){return Sm(0.,In,X)*(1.-Sm(Hold,Out,X));}
inline double SoftMin(double A,double B,double K)
{
    const double H=Sat(.5+.5*(B-A)/K);
    return Lerp(B,A,H)-K*H*(1.-H);
}
// A weathered groove with rounded shoulders, 1 on the line.
inline double Dell(double Dist,double Width){const double T=Sat(1.-Ab(Dist)/Mx(Width,1.e-6));return T*T*(3.-2.*T);}
// Relief of one block face: a tilted plane that rolls off toward its edges.
inline double Roll(double Dist,double Bevel){const double T=Sat(Dist/Bevel);return 1.-(1.-T)*(1.-T);}
inline double Incise(double Dist,double Width){return Sat(1.-Ab(Dist)/Width);}

// ---------------------------------------------------------------- chance
inline uint32 Stir(uint32 H)
{
    H^=H>>16; H*=0x7feb352dU; H^=H>>15; H*=0x846ca68bU; H^=H>>16;
    return H;
}
inline uint32 SeedOf(int32 A,int32 B,int32 C=0)
{
    return Stir((uint32(A)*0x8da6b343U)^(Stir(uint32(B)*0xd8163841U+0x9e3779b9U))^(uint32(C)*0xcb1ab31fU+0x165667b1U));
}
inline double Unit01(uint32 H){return double(H&0xffffffU)/16777216.;}
inline double R01(int32 A,int32 B,int32 C=0){return Unit01(SeedOf(A,B,C));}
inline double R11(int32 A,int32 B,int32 C=0){return Unit01(SeedOf(A,B,C))*2.-1.;}
inline int32 KeyOf(int32 A,int32 B,int32 C=0){return int32(SeedOf(A,B,C)&0x3fffffffU);}
// Several draws from one seed.
inline double Pick(uint32 H,int32 K){return Unit01(Stir(H+uint32(K)*0x9e3779b9U+0x7f4a7c15U));}
inline double PickS(uint32 H,int32 K){return Pick(H,K)*2.-1.;}

// A tiny stream for building one plant or one motif.
struct FDice
{
    uint32 S;
    explicit FDice(uint32 In):S(Stir(In^0x51ed270bU)){}
    double Next(){S=Stir(S+0x9e3779b9U);return Unit01(S);}
    double In(double A,double B){return A+(B-A)*Next();}
    double Pm(double A){return (Next()*2.-1.)*A;}
    bool Odds(double P){return Next()<P;}
};

// ---------------------------------------------------------------- noise
inline double Lat(int32 X,int32 Y){return R11(X,Y,7919);}
// Smooth value noise, -1..1.
inline double N2(double X,double Y)
{
    const int32 I=Fl(X),J=Fl(Y);
    double U=X-I,V=Y-J;
    U=U*U*U*(U*(U*6.-15.)+10.);
    V=V*V*V*(V*(V*6.-15.)+10.);
    return Lerp(Lerp(Lat(I,J),Lat(I+1,J),U),Lerp(Lat(I,J+1),Lat(I+1,J+1),U),V);
}
// Rotated octaves keep the lattice from showing.
inline double Fbm(double X,double Y)
{
    const double A=N2(X,Y);
    const double B=N2(.8*X*2.03-.6*Y*2.03+17.1,.6*X*2.03+.8*Y*2.03-9.2);
    return .68*A+.36*B;
}
// Noise over the island that also drifts with height.
inline double N3(double X,double Y,double Z,double Scale,double Salt=0.)
{
    const double Q=1./Scale;
    return N2(X*Q+Z*Q*.37+Salt*1.731,Y*Q-Z*Q*.61+Salt*.917);
}
inline double N1(double X,int32 Seed)
{
    const int32 I=Fl(X);
    double T=X-I;
    T=T*T*(3.-2.*T);
    return Lerp(R11(I,Seed,101),R11(I+1,Seed,101),T);
}
// Straight runs between random knots, their corners eased so that a field
// bent by them stays smooth under coarse sampling.
inline double Jag(double X,int32 Seed)
{
    const int32 I=Fl(X);
    const double T=X-I;
    return Lerp(R11(I,Seed,202),R11(I+1,Seed,202),Lerp(T,T*T*(3.-2.*T),.5));
}

// ---------------------------------------------------------------- weathering
// Holds one level, then steps over to the next across a soft riser. -1..1.
// Soft is the share of each stride spent stepping.
inline double Stagger(double X,int32 Seed,double Soft=.4)
{
    const int32 I=Fl(X);
    const double F=X-I;
    const uint32 H=SeedOf(I,Seed,811);
    const double Half=.5*Cl(Soft,.1,.9);
    const double At=Half+(1.-2.*Half)*Unit01(H);
    return Lerp(R11(I,Seed,812),R11(I+1,Seed,812),Sm(At-Half,At+Half,F));
}
// The sideways wander of a natural parting, in metres. Stride is the length
// of one beat and Amp the reach; the slope it adds stays well below one.
inline double Wander(double Along,double Stride,double Amp,int32 Seed)
{
    const double A=Mn(Amp,.14*Stride);
    return A*(N1(Along/(Stride*2.3),Seed)+.5*Stagger(Along/Stride+R01(Seed,5)*7.,Seed+1,.55));
}
// Uneven swelling of a seam along its length, about 1.
inline double Swell(double Along,double Stride,double Amt,int32 Seed)
{
    return Mx(.2,1.+Amt*(1.3*N1(Along/Stride,Seed+17)+.6*N1(Along/(Stride*.43)+3.7,Seed+18)));
}
// Crowds and loosens a family of cuts without folding it.
inline double Bunch(double X,double Scale,int32 Seed)
{
    return X+.11*Scale*N1(X/Scale,Seed+29);
}

// ---------------------------------------------------------------- frames
// Two upright drawing planes per region. U runs along the plane, V is height.
// A plane shows on walls that face across it and fades out as walls turn away.
struct FWall
{
    double U=0.,V=0.,Deep=0.,Show=0.,Share=0.;
    double NU=0.,NZ=0.;   // the normal's share along U and along Z
    int32 Axis=0;
    int32 Salt=0;
};
struct FProbe
{
    double X=0.,Y=0.,Z=0.;
    double Crown=0.,Steep=1.,Flat=0.;
    FVector N=FVector::UpVector;
    FWall Wall[2];
};

inline FProbe Probe(const FRockFace& F,double Angle,int32 Salt)
{
    FProbe P;
    P.X=F.P.X; P.Y=F.P.Y; P.Z=F.P.Z; P.N=F.N;
    P.Crown=Cl(F.Crown,-1.,1.);
    P.Steep=1.-Sm(.55,.85,F.N.Z);
    const double C=Cs(Angle),S=Sn(Angle);
    const double A=C*P.X+S*P.Y,B=-S*P.X+C*P.Y;
    const double NA=C*F.N.X+S*F.N.Y,NB=-S*F.N.X+C*F.N.Y;
    const double L=Rt(NA*NA+NB*NB)+1.e-6;
    // Wall 0 is drawn along A, so it faces along B.
    const double F0=Sq(NB/L),F1=Sq(NA/L);
    P.Wall[0].U=A; P.Wall[0].Deep=B; P.Wall[0].V=P.Z; P.Wall[0].Axis=0; P.Wall[0].Salt=Salt; P.Wall[0].NU=NA;
    P.Wall[1].U=B; P.Wall[1].Deep=A; P.Wall[1].V=P.Z; P.Wall[1].Axis=1; P.Wall[1].Salt=Salt+5000; P.Wall[1].NU=NB;
    P.Wall[0].NZ=P.Wall[1].NZ=F.N.Z;
    P.Wall[0].Show=Sm(.36,.66,F0);
    P.Wall[1].Show=Sm(.36,.66,F1);
    const double K0=Sm(.25,.75,F0),K1=Sm(.25,.75,F1),Sum=K0+K1+1.e-9;
    P.Wall[0].Share=K0/Sum; P.Wall[1].Share=K1/Sum;
    return P;
}
// How faithfully a seam whose gap grows along (GU,GV) in the drawing plane
// lies on this bit of wall. Seams that would smear across it fade away.
inline double Lies(const FWall& W,double GU,double GV)
{
    const double L2=GU*GU+GV*GV+1.e-12;
    const double D=GU*W.NU+GV*W.NZ;
    return W.Show*Sm(.5,.72,Rt(1.-D*D/L2));
}
// Eases a seam out before the border where its cell hands over to the next.
inline double Clear(double Dist,double From,double Over=1.6){return Sm(From,From+Over,Dist);}

// ---------------------------------------------------------------- partings
// Irregular cuts across one axis. Cut K sits near K*Pitch; no gap between
// neighbours is under (1-2*Jitter)*Pitch.
inline double CutAt(int32 K,double Pitch,double Jitter,int32 Seed)
{
    return (K+Jitter*R11(K,Seed,303))*Pitch;
}
struct FRun
{
    int32 Cell=0;      // between cut Cell and cut Cell+1
    double Lo=0.,Hi=0.;// positions of those cuts
    double FromLo=0.,ToHi=0.,Width=1.,T=0.;
    int32 Near=0;      // nearest cut
    double Gap=0.;     // signed, positive above the nearest cut
    double Room=0.;    // metres left before the nearest cut changes
};
inline FRun Run(double X,double Pitch,double Jitter,int32 Seed)
{
    FRun R;
    int32 K=Fl(X/Pitch);
    double A=CutAt(K,Pitch,Jitter,Seed);
    if(X<A){--K;A=CutAt(K,Pitch,Jitter,Seed);}
    double B=CutAt(K+1,Pitch,Jitter,Seed);
    if(X>=B){++K;A=B;B=CutAt(K+1,Pitch,Jitter,Seed);}
    R.Cell=K; R.Lo=A; R.Hi=B; R.FromLo=X-A; R.ToHi=B-X; R.Width=B-A; R.T=R.FromLo/R.Width;
    const bool bLow=R.FromLo<R.ToHi;
    R.Near=bLow?K:K+1;
    R.Gap=bLow?R.FromLo:-R.ToHi;
    R.Room=.5*Ab(R.ToHi-R.FromLo);
    return R;
}

// The cut of one parity bounding this run. Splitting a family in two lets
// close cuts keep clear of each other's hand-over.
inline int32 ParityCut(const FRun& R,int32 Parity,double& Gap)
{
    if((R.Cell&1)==Parity){Gap=R.FromLo;return R.Cell;}
    Gap=-R.ToHi;
    return R.Cell+1;
}
// Per-cell value eased into its neighbours' across each cut.
inline double Eased(const FRun& R,double Over,int32 S1,int32 S2)
{
    const double Here=R11(R.Cell,S1,S2);
    const double D=Ab(R.Gap);
    if(D>=Over)return Here;
    const double There=R11(R.Gap>=0.?R.Cell-1:R.Cell+1,S1,S2);
    return Lerp(.5*(Here+There),Here,Sm(0.,Over,D));
}

// How far a cut stands open along its length. Stretches of it heal shut.
inline double Openness(int32 Cut,double Along,double Scale,double Duty,int32 Seed)
{
    const double N=N1(Along/Scale+R01(Cut,Seed,404)*91.,Cut*7+Seed);
    const double Edge=1.-2.*Duty;
    return Sm(Edge-.18,Edge+.22,N);
}

// Separate stretches along a line with quiet rock between. Every cell of
// length Every may hold one stretch; Rest metres stay empty at both ends of
// the cell, so neighbouring stretches never meet inside one triangle.
struct FStretch
{
    double Open=0.;   // eased in from both tips
    double Lens=0.;   // fullest somewhere off centre, thin at the tips
    double T=0.;      // 0..1 along the stretch
    double Off=0.;    // metres from the stretch's middle
    double Half=1.;
    double R=0.,R2=0.;
    int32 Id=0;
    uint32 H=0;
    bool bLive=false;
};
inline FStretch Stretch(int32 Line,double Along,double Every,double Duty,double Odds,double Tip,int32 Seed,double Rest=1.5)
{
    FStretch S;
    const uint32 HL=SeedOf(Line,Seed,707);
    const double X=Along+Unit01(HL)*Every*3.;
    S.Id=Fl(X/Every);
    S.H=Stir(HL^((uint32(S.Id)+0x632be5abU)*0x85ebca6bU));
    S.R=Pick(S.H,1); S.R2=Pick(S.H,2);
    const double Free=Mx(Every-2.*Rest,1.);
    const double Len=Cl(Every*Duty*(.55+.75*Pick(S.H,3)),Mn(Free,2.5),Free);
    const double Mid=(S.Id+.5)*Every+(Free-Len)*.5*PickS(S.H,4);
    S.Off=X-Mid; S.Half=.5*Len;
    S.T=Sat(.5+S.Off/Len);
    S.bLive=Unit01(S.H)<Odds;
    if(!S.bLive)return S;
    const double In=S.Half-Ab(S.Off);
    if(In<=0.)return S;
    // One tip usually runs out longer than the other.
    const double Bias=.6+.8*S.R2;
    const double TA=Mn(Tip*Bias,S.Half),TB=Mn(Tip*(2.-Bias)*.9+.2,S.Half);
    S.Open=Sm(0.,TA,S.Off+S.Half)*Sm(0.,TB,S.Half-S.Off);
    const double Peak=.3+.4*S.R;
    const double Q=S.T<Peak?S.T/Peak:(1.-S.T)/(1.-Peak);
    S.Lens=Sn(1.5707963*Sat(Q));
    return S;
}

// ---------------------------------------------------------------- fractures
// A side shoot leaving a parent crack. Returns signed distance across the
// shoot; Grow swells from the root and dies toward the tip.
struct FShoot
{
    double Gap=64.;
    double Grow=0.;
    int32 Key=0;
};
// Across: signed offset from the parent. Along: position along the parent.
// Only a few cells carry a shoot; the rest cost one hash.
inline FShoot Shoot(int32 Parent,double Across,double Along,double Every,double Reach,double Odds,double Dir,int32 Seed)
{
    FShoot S;
    if(Ab(Across)>Reach+3.)return S;
    const uint32 HP=SeedOf(Parent,Seed,505);
    const double X=Along+Unit01(HP)*Every;
    const int32 K=Fl(X/Every);
    const uint32 H=Stir(HP+(uint32(K)*0x9e3779b9U)+77U);
    if(Unit01(H)>=Odds)return S;
    S.Key=int32(H&0x3fffffffU);
    const double Side=Pick(H,1)<.5?-1.:1.;
    const double Way=Dir!=0.?Dir:(Pick(H,2)<.5?-1.:1.);
    const double Rest=Mn(2.2,Every*.15);
    const double Len=(Every-2.*Rest-1.)*(.6+.4*Pick(H,3));
    const double Slack=Every-2.*Rest-1.-Len;
    const double Local=X-K*Every;
    const double From=Way>0.?Local:Every-Local;
    const double T=From-(Rest+1.+Slack*Pick(H,4));
    const double Far2=Mn(Reach*(.55+.45*Pick(H,5)),Len*.95);
    const double Q=T/Len,Qc=Cl(Q,-.2,1.3);
    // Leaves steeply and bends back toward the lie of its parent.
    const double Curl=.25+.3*Pick(H,6);
    const double K0=Far2/Len/(1.-Curl*.5);
    const double Bend=K0*Len*(Qc-Curl*.5*Qc*Qc);
    const double Slope=K0*(1.-Curl*Qc);
    const double Wob=.18*N1(T/3.5,int32(H&0xffffU))*Sat(Q*3.);
    S.Gap=(Across*Side-Bend-Wob)/Rt(1.+Slope*Slope)*Side;
    S.Grow=Sm(-.6,.9,T)*(1.-Sm(.25,1.,Q))*(1.-Sm(Reach,Reach+2.,Ab(Across)));
    S.Grow*=Sm(Rest*.5,Rest+.6,Mn(Local,Every-Local));
    return S;
}

// The plane that most faces the wall may borrow the shared slots.
inline bool Leads(const FWall& W){return W.Axis==0?W.Share>=.5:W.Share>.5;}
// Shared slots change hands where the planes tie; fade out before that.
inline double LeadShare(const FWall& W){return Sm(.56,.8,W.Share);}

// ---------------------------------------------------------------- cells
struct FPlot
{
    int32 I=0,J=0;
    double X=0.,Y=0.;  // from the plot's centre, metres
    double HX=1.,HY=1.;
    int32 Key=0;
    uint32 Seed=0;
    double Inside() const {return Mn(HX-Ab(X),HY-Ab(Y));}
};
// Staggered plots for one-off features. Each feature keeps inside its plot.
inline FPlot Plot(double U,double V,double CU,double CV,int32 Seed)
{
    FPlot P;
    P.J=Fl(V/CV);
    const double Slide=R01(P.J,Seed,606)*CU;
    P.I=Fl((U+Slide)/CU);
    P.HX=CU*.5; P.HY=CV*.5;
    P.X=U+Slide-(P.I+.5)*CU;
    P.Y=V-(P.J+.5)*CV;
    P.Seed=SeedOf(P.I,P.J,Seed);
    P.Key=int32(P.Seed&0x3fffffffU);
    return P;
}
inline double PlotR(const FPlot& P,int32 K){return Unit01(Stir(P.Seed+uint32(K)*0x9e3779b9U));}
inline double PlotS(const FPlot& P,int32 K){return PlotR(P,K)*2.-1.;}

// Facets: nearest and second site of a jittered lattice.
struct FFacet
{
    int32 I=0,J=0,I2=0,J2=0;
    double Edge=0.;    // metres to the border with the second site
    double X=0.,Y=0.;  // offset from the nearest site
    double X2=0.,Y2=0.;
    double NX=0.,NY=0.;// unit direction from the nearest site to the second
};
inline FFacet Facets(double U,double V,double SU,double SV,double Jitter,int32 Seed)
{
    FFacet F;
    const double GU=U/SU,GV=V/SV;
    const int32 CI=Fl(GU),CJ=Fl(GV);
    double Best=1.e18;
    double PX[9],PY[9];
    int32 BI=0;
    for(int32 K=0;K<9;++K)
    {
        const int32 I=CI+K%3-1,J=CJ+K/3-1;
        const uint32 H=SeedOf(I,J,Seed);
        PX[K]=(I+.5+Jitter*(Unit01(H)-.5))*SU;
        PY[K]=(J+.5+Jitter*(Unit01(Stir(H))-.5))*SV;
        const double D=Sq(U-PX[K])+Sq(V-PY[K]);
        if(D<Best){Best=D;BI=K;}
    }
    F.I=CI+BI%3-1; F.J=CJ+BI/3-1;
    F.X=U-PX[BI]; F.Y=V-PY[BI];
    F.Edge=1.e9;
    for(int32 K=0;K<9;++K)
    {
        if(K==BI)continue;
        double DX=PX[K]-PX[BI],DY=PY[K]-PY[BI];
        const double L=Rt(DX*DX+DY*DY)+1.e-9;
        DX/=L; DY/=L;
        const double E=(.5*(PX[K]+PX[BI])-U)*DX+(.5*(PY[K]+PY[BI])-V)*DY;
        if(E<F.Edge)
        {
            F.Edge=E; F.NX=DX; F.NY=DY;
            F.I2=CI+K%3-1; F.J2=CJ+K/3-1;
            F.X2=U-PX[K]; F.Y2=V-PY[K];
        }
    }
    return F;
}

// ---------------------------------------------------------------- courses
// A wandering course through the rock, given as offset across for each step
// along. Unlike a polyline its field has no creases at the knots.
struct FCourse
{
    double A0=0.,C0=0.;   // start along, start across
    double A1=10.,C1=0.;  // end
    double Bow=0.;        // sideways belly at mid length
    double Wob=.5,Beat=7.;
    int32 Seed=0;
};
struct FStroke
{
    double Gap=64.;
    double T=0.;     // along the course, 0..1 inside
    double In=0.;    // metres inside the nearer end
};
inline double CourseBow(double T)
{
    // Parabolic belly that runs on smoothly a little past either end.
    const double Q=Cl(T-.5,-.75,.75);
    return 1.-4.*Q*Q;
}
inline double CourseAt(const FCourse& C,double A)
{
    const double T=(A-C.A0)/(C.A1-C.A0);
    return Lerp(C.C0,C.C1,T)+C.Bow*CourseBow(T)+(C.Wob>0.?Wander(A,C.Beat,C.Wob,C.Seed)*Sm(0.,.3,T):0.);
}
inline FStroke Follow(const FCourse& C,double Along,double Across)
{
    FStroke S;
    const double Len=C.A1-C.A0;
    const double Here=CourseAt(C,Along);
    const double E=.6;
    const double Slope=(CourseAt(C,Along+E)-Here)/E;
    S.Gap=(Across-Here)/Rt(1.+Slope*Slope);
    S.T=(Along-C.A0)/Len;
    S.In=Mn(S.T,1.-S.T)*Ab(Len);
    return S;
}
// Taper for a course: closes toward the ends over In and Out metres.
inline double Taper(const FStroke& S,double Len,double In,double Out)
{
    const double L=Ab(Len);
    return (In>0.?Sm(0.,In,S.T*L):Sm(-1.,.5,S.T*L))*(Out>0.?Sm(0.,Out,(1.-S.T)*L):1.);
}
inline double Oval(double X,double Y,double RX,double RY)
{
    const double K0=Rt(Sq(X/RX)+Sq(Y/RY));
    const double K1=Rt(Sq(X/(RX*RX))+Sq(Y/(RY*RY)));
    return K1<1.e-9?-Mn(RX,RY):K0*(K0-1.)/K1;
}
// A soft, lopsided scoop: 1 deep inside, 0 outside. For relief and pigment.
inline double Scoop(double X,double Y,double RX,double RY,int32 Seed)
{
    const double W=1.+.22*N1(X/(RX*.9)+Y/(RY*1.3),Seed)+.12*N1(Y/(RY*.7)-X*.2,Seed+1);
    const double Q=Rt(Sq(X/RX)+Sq(Y/RY))/W;
    return 1.-Sm(.25,1.15,Q);
}

// ---------------------------------------------------------------- colour
inline FLinearColor Ink(uint32 Hex){return Reef::Dye(Hex,0.f);}
inline FLinearColor Mix(const FLinearColor& A,const FLinearColor& B,double T)
{
    const float K=float(Sat(T));
    return FLinearColor(A.R+(B.R-A.R)*K,A.G+(B.G-A.G)*K,A.B+(B.B-A.B)*K,0.f);
}
inline FLinearColor Mul(const FLinearColor& A,double T)
{
    const float K=float(T<0.?0.:T);
    return FLinearColor(A.R*K,A.G*K,A.B*K,0.f);
}
inline FLinearColor Ramp(const FLinearColor& A,const FLinearColor& B,const FLinearColor& C,double T)
{
    return T<.5?Mix(A,B,T*2.):Mix(B,C,T*2.-1.);
}

// ---------------------------------------------------------------- seams
inline void Seam(FSculpt& O,int32 Slot,double Gap,double Open,int32 Key,double Tone=1.)
{
    if(!O.bSeams)return;
    FSeam& S=O.Seams[Slot];
    S.Gap=float(Cl(Gap,-90.,90.));
    S.Open=float(Cl(Open,0.,1.8));
    S.Key=Key&0x3fffffff;
    S.Tone=float(Sat(Tone));
}
inline void Seam(FSculpt& O,int32 Slot,const FShoot& S,double Open,double Tone=1.)
{
    if(S.Gap<60.)Seam(O,Slot,S.Gap,S.Grow*Open,S.Key,Tone);
}

inline FSeamBand StopAt(float At,uint32 Hue,float Share,float Gain,float Tilt=0.f,float Faint=1.f,float Hold=1.f,float Sky=0.f)
{
    FSeamBand B;
    B.At=At; B.Ink=Hue; B.Mix=Share; B.Gain=Gain; B.Tilt=Tilt; B.Faint=Faint; B.Hold=Hold; B.Sky=Sky;
    return B;
}
inline FSeamBand RimAt(float At){return StopAt(At,0x808080,0.f,1.f);}
inline void AddStop(FSeamStyle& S,const FSeamBand& B){if(S.Count<6)S.Stops[S.Count++]=B;}
inline void AddFarStop(FSeamStyle& S,const FSeamBand& B){if(S.FarCount<4)S.FarStops[S.FarCount++]=B;}
// Turns a profile over so that what lay below lies above.
inline FSeamStyle Mirror(FSeamStyle S)
{
    auto Flip=[](FSeamBand* B,int32 N)
    {
        for(int32 I=0;I<N/2;++I){const FSeamBand T=B[I];B[I]=B[N-1-I];B[N-1-I]=T;}
        for(int32 I=0;I<N;++I){B[I].At=-B[I].At;B[I].Tilt=-B[I].Tilt;}
    };
    Flip(S.Stops,S.Count); Flip(S.FarStops,S.FarCount);
    return S;
}

// An earthy fissure. Wide is the reach of its shoulders. The cheek on the
// negative side catches daylight; the throat holds muted occlusion in the
// stone's own hue. Deep and Gleam run 0..1. Tone governs the lit cheek.
inline FSeamStyle FissureStyle(uint32 Dark,uint32 Lit,float Wide,float Deep,float Gleam,float Order=2.f,bool bFarGleam=false)
{
    FSeamStyle S;
    S.Order=Order; S.FarGrow=1.3f; S.FarPower=.92f; S.Taper=.5f; S.Fade=.55f; S.Fray=.35f;
    const float Core=1.f-.56f*Deep;
    const float Shine=1.f+.34f*Gleam;
    AddStop(S,RimAt(Gleam>0.f?-Wide:-Wide*.7f));
    if(Gleam>0.f)AddStop(S,StopAt(-Wide*.55f,Lit,.4f*Gleam,Shine,.22f,.3f,.8f,.12f));
    AddStop(S,StopAt(-Wide*.04f,Dark,.6f,Core,-.06f,.8f,.85f));
    AddStop(S,RimAt(Wide*.72f));
    if(bFarGleam && Gleam>0.f)
    {
        AddFarStop(S,RimAt(-Wide*1.05f));
        AddFarStop(S,StopAt(-Wide*.55f,Lit,.4f*Gleam,Shine,.18f,.35f,.8f,.1f));
        AddFarStop(S,StopAt(0.f,Dark,.6f,Core*.97f,0.f,.8f,.85f));
        AddFarStop(S,RimAt(Wide*.7f));
    }
    else
    {
        AddFarStop(S,RimAt(-Wide*.6f));
        AddFarStop(S,StopAt(0.f,Dark,.6f,Core*.95f,.08f,.8f,.85f));
        AddFarStop(S,RimAt(Wide*.7f));
    }
    return S;
}
// Drops the extra inner stop of a fissure, for lesser joints.
inline FSeamStyle JointStyle(uint32 Dark,uint32 Lit,float Wide,float Deep,float Gleam,float Order=1.5f)
{
    FSeamStyle S;
    S.Order=Order; S.FarGrow=1.35f; S.FarPower=.85f; S.FarGate=.15f; S.Taper=.55f; S.Fade=.6f; S.Fray=.4f;
    const float Core=1.f-.52f*Deep;
    AddStop(S,RimAt(Gleam>0.f?-Wide:-Wide*.65f));
    if(Gleam>0.f)AddStop(S,StopAt(-Wide*.52f,Lit,.35f*Gleam,1.f+.22f*Gleam,.18f,.25f,.8f,.1f));
    AddStop(S,StopAt(0.f,Dark,.55f,Core,0.f,.75f,.85f));
    AddStop(S,RimAt(Wide*.7f));
    AddFarStop(S,RimAt(-Wide*.6f));
    AddFarStop(S,StopAt(0.f,Dark,.55f,Core,.05f,.75f,.85f));
    AddFarStop(S,RimAt(Wide*.65f));
    return S;
}
// A hairline for close range only.
inline FSeamStyle HairStyle(uint32 Dark,float Wide,float Deep,float Order=1.f)
{
    FSeamStyle S;
    S.Order=Order; S.Taper=.6f; S.Fade=.7f; S.Fray=.3f;
    AddStop(S,RimAt(-Wide));
    AddStop(S,StopAt(0.f,Dark,.5f,1.f-.5f*Deep,.1f,.7f,.9f));
    AddStop(S,RimAt(Wide*1.1f));
    return S;
}
// An overhang: a lit, chipped nose above the line and soft shade hanging
// beneath. Tone governs the light on the nose.
inline FSeamStyle BrowStyle(uint32 Dark,uint32 Lit,float Nose,float Shade,float Deep,float Gleam,float Order=1.f,bool bFarGleam=true)
{
    FSeamStyle S;
    S.Order=Order; S.FarGrow=1.2f; S.FarPower=.9f; S.Taper=.45f; S.Fade=.6f; S.Fray=.4f; S.FrayScale=8.f;
    const float Core=1.f-.5f*Deep;
    AddStop(S,RimAt(-Shade));
    AddStop(S,StopAt(-Shade*.16f,Dark,.55f,Core,-.12f,.85f,.85f,-.1f));
    AddStop(S,StopAt(Nose*.38f,Lit,.45f*Gleam,1.f+.28f*Gleam,-.1f,.3f,.7f,.3f));
    AddStop(S,RimAt(Nose*1.5f));
    AddFarStop(S,RimAt(-Shade*.95f));
    AddFarStop(S,StopAt(-Shade*.18f,Dark,.55f,Core,-.1f,.85f,.85f,-.08f));
    if(bFarGleam)AddFarStop(S,StopAt(Nose*.45f,Lit,.45f*Gleam,1.f+.26f*Gleam,0.f,.35f,.7f,.25f));
    AddFarStop(S,RimAt(bFarGleam?Nose*1.6f:Shade*.3f));
    return S;
}
// A tread: lit footing under the line, contact shade in the corner above.
inline FSeamStyle TreadStyle(uint32 Dark,uint32 Lit,float Nose,float Shade,float Deep,float Gleam,float Order=1.f,bool bFarGleam=true)
{
    FSeamStyle S;
    S.Order=Order; S.FarGrow=1.2f; S.FarPower=.9f; S.Taper=.45f; S.Fade=.6f; S.Fray=.4f; S.FrayScale=8.f;
    const float Core=1.f-.5f*Deep;
    AddStop(S,RimAt(-Nose*1.6f));
    AddStop(S,StopAt(-Nose*.45f,Lit,.45f*Gleam,1.f+.26f*Gleam,.15f,.3f,.7f,.3f));
    AddStop(S,StopAt(Shade*.18f,Dark,.55f,Core,-.06f,.85f,.85f));
    AddStop(S,RimAt(Shade));
    AddFarStop(S,RimAt(bFarGleam?-Nose*1.7f:-Shade*.35f));
    if(bFarGleam)AddFarStop(S,StopAt(-Nose*.5f,Lit,.45f*Gleam,1.f+.24f*Gleam,.1f,.35f,.7f,.25f));
    AddFarStop(S,StopAt(Shade*.2f,Dark,.55f,Core,0.f,.85f,.85f));
    AddFarStop(S,RimAt(Shade));
    return S;
}
// A soft-edged wash of mineral, sand, moss or snow lying along the line.
// Hold near 0 lets the colour cover; Tone thins it.
inline FSeamStyle WashStyle(uint32 Body,float Below,float Above,float Share,float Gain,float Hold,float Faint,float Order=1.f,bool bFar=true)
{
    FSeamStyle S;
    S.Order=Order; S.FarGrow=1.15f; S.FarPower=.9f; S.Taper=.4f; S.Fade=.6f; S.Fray=.45f; S.FrayScale=8.f;
    AddStop(S,RimAt(-Below));
    AddStop(S,StopAt(-Below*.3f,Body,Share*.8f,Gain,0.f,Faint,Hold));
    AddStop(S,StopAt(Above*.25f,Body,Share,Gain*1.04f,0.f,Faint,Hold,.08f));
    AddStop(S,RimAt(Above));
    if(bFar)
    {
        AddFarStop(S,RimAt(-Below));
        AddFarStop(S,StopAt((Above-Below)*.1f,Body,Share,Gain,0.f,Faint,Hold,.06f));
        AddFarStop(S,RimAt(Above));
    }
    return S;
}

// Mixes per-plane results. Planes with no share still report seams.
template<int32 Count>
struct FBlend
{
    double V[Count];
    double W=0.;
    FBlend(){for(int32 I=0;I<Count;++I)V[I]=0.;}
    void Add(const double* In,double Share){W+=Share;for(int32 I=0;I<Count;++I)V[I]+=In[I]*Share;}
    double operator[](int32 I) const {return W>1.e-6?V[I]/W:0.;}
};

// ---------------------------------------------------------------- nests
struct FNestLook
{
    uint32 Shadow=0x302820,Soil=0x4a4030,Lip=0xd0c8b0;
    double Stain=.5;    // how strongly soil, moss or snow marks the rock about a perch
    double Weep=.4;     // and how far that mark trails down beneath it
    double Fissure=1.;  // strength of the thick seam the perches sit on
    double Slant=.3;    // usual climb of that seam per metre along the wall
    double Bed=1.;      // strength of the wash lying in the seam
};

// No nest touches rock further than this from its root, on any axis.
constexpr double NestSpan=14.;
// Half length of the stone perch under a plant of the given scale.
inline double PerchHalf(double Scale){return 1.2*Scale+.4;}

inline void NestLocal(const FNest& N,double X,double Y,double Z,double& A,double& H,double& O)
{
    const double DX=X-N.At.X,DY=Y-N.At.Y;
    H=Z-N.At.Z;
    A=DX*N.Along.X+DY*N.Along.Y;
    O=DX*N.Out.X+DY*N.Out.Y+H*N.Lean;
}

// Beds every nearby pocket into the rock: a shallow seat behind each perch,
// a swell beneath it, a mark of soil, and one thick seam threading them.
inline void Settle(const FRockFace& F,FSculpt& O,const FNestLook& L)
{
    if(O.NestCount<=0 || !O.Nests)return;
    double Seat=0.,Under=0.,Mark=0.,Hush=0.;
    double FBest=1.e9,FGap=64.,FOpen=0.,FBed=0.;
    int32 FPick=-1;
    for(int32 I=0;I<O.NestCount;++I)
    {
        const FNest& N=O.Nests[I];
        const double Far3=Mx(Mx(Ab(F.P.X-N.At.X),Ab(F.P.Y-N.At.Y)),Ab(F.P.Z-N.At.Z));
        if(Far3>NestSpan)continue;
        double A,H,Off;
        NestLocal(N,F.P.X,F.P.Y,F.P.Z,A,H,Off);
        const double Grip=(1.-Sm(3.5,6.5,Ab(Off)))*(1.-Sm(NestSpan-4.,NestSpan-.5,Far3));
        if(Grip<=0.)continue;
        const int32 Sd=N.Id&4095;
        for(int32 K=0;K<N.Count;++K)
        {
            const FVector& Ft=N.Feet[K];
            const double DX=Ft.X-N.At.X,DY=Ft.Y-N.At.Y;
            const double FA=A-(DX*N.Along.X+DY*N.Along.Y),FH=H-(Ft.Z-N.At.Z);
            const double Half=PerchHalf(N.Scale[K]);
            if(Ab(FA)>Half+4. || FH>6. || FH<-8.)continue;
            const double Rag=.5*N1(FA*.45+K*7.1,Sd);
            const double Q=Rt(Sq(FA/(Half+.6))+Sq((FH-1.-Rag*.5)/2.1));
            Seat=Mx(Seat,(1.-Sm(.3,1.25,Q))*Grip);
            const double Lat1=1.-Sm(Half*.5,Half+1.5,Ab(FA));
            Under=Mx(Under,Lat1*Pulse(-FH+.2,1.,1.8,3.8)*Grip);
            const double Trail1=(1.-Sm(Half*.2,Half*.9,Ab(FA)+Rag))*(1.-Sm(0.,2.+5.*L.Weep,-FH))*Sm(-.5,.8,-FH);
            Mark=Mx(Mark,Mx((1.-Sm(.5,1.5,Q)),Trail1*L.Weep*1.4)*Grip);
            Hush=Mx(Hush,(1.-Sm(.6,1.5,Q))*Grip);
        }
        if(L.Fissure>0. || L.Bed>0.)
        {
            // The seam climbs from the lead perch toward its first companion.
            double Sl=L.Slant*(R01(N.Id,77)<.5?-1.:1.)*(.6+.8*R01(N.Id,78));
            if(N.Count>1)
            {
                const double DX=N.Feet[1].X-N.At.X,DY=N.Feet[1].Y-N.At.Y;
                const double CA=DX*N.Along.X+DY*N.Along.Y,CH=N.Feet[1].Z-N.At.Z;
                if(Ab(CA)>1.)Sl=Cl(CH/CA,-1.1,1.1);
            }
            const double Path=Sl*A-.25+(.5*N1(A/5.,Sd)+.25*N1(A/2.6,Sd+1))*Sm(0.,3.,Ab(A));
            const double Gp=(H-Path)/Rt(1.+Sl*Sl);
            const double GoL=Mn(N.Left+2.5+2.5*R01(N.Id,79),10.),GoR=Mn(N.Right+2.5+2.5*R01(N.Id,80),10.);
            const double Grow=(A<0.?1.-Sm(GoL*.35,GoL,-A):1.-Sm(GoR*.35,GoR,A))*Grip*(1.-Sm(8.,11.,Ab(H)));
            const double Rank=Ab(Gp)+(1.-Grow)*6.;
            if(Rank<FBest)
            {
                FBest=Rank; FGap=Gp; FPick=I;
                FOpen=Grow*L.Fissure*Swell(A,5.,.3,Sd);
                FBed=Grow*L.Bed*(.55+.6*N1(A/3.7,Sd+3)+.4*Hush);
            }
        }
    }
    if(Seat>0. || Under>0. || Mark>0.)
    {
        O.Depth=Lerp(O.Depth,Mn(O.Depth,.30),Seat*.6);
        O.Depth=Lerp(O.Depth,Mx(O.Depth,.78),Under*.6);
        O.Pigment=Mix(O.Pigment,Mul(Mix(O.Pigment,Ink(L.Shadow),.5),.85),Seat*.55);
        O.Pigment=Mix(O.Pigment,Ink(L.Soil),Sat(Mark)*L.Stain);
        O.Pigment=Mix(O.Pigment,Ink(L.Lip),Under*.18);
    }
    if(FPick>=0)
    {
        const double Cut=Sat(FOpen)*Dell(FGap,1.8);
        O.Depth=Sat(O.Depth-.16*Cut);
        if(O.bSeams)
        {
            // Other seams give way about the perches.
            const float Keep=float(1.-.8*Mx(Hush,Sat(FOpen)*Dell(FGap,2.2)));
            for(int32 K=0;K<NestHollowSlot;++K)O.Seams[K].Open*=Keep;
            const int32 Id=O.Nests[FPick].Id;
            if(L.Fissure>0.)Seam(O,NestFissureSlot,FGap,FOpen,Id,.8);
            if(L.Bed>0.)Seam(O,NestHollowSlot,FGap,FBed,Id,1.);
        }
    }
}

// Styles for the two nest slots.
inline FSeamStyle NestStyle(int32 Slot,uint32 Dark,uint32 Lit,uint32 Bed,float BedShare,float BedHold=.35f)
{
    if(Slot==NestFissureSlot)
    {
        FSeamStyle S=FissureStyle(Dark,Lit,.95f,.85f,.7f,2.5f);
        S.Taper=.55f;
        return S;
    }
    // Lies along the lower lip of that seam.
    FSeamStyle S;
    S.Order=2.8f; S.FarGrow=1.2f; S.Taper=.45f; S.Fade=.6f; S.Fray=.6f;
    AddStop(S,RimAt(-2.1f));
    AddStop(S,StopAt(-1.05f,Bed,BedShare,1.05f,.1f,1.f,BedHold,.25f));
    AddStop(S,RimAt(-.5f));
    AddFarStop(S,RimAt(-2.1f));
    AddFarStop(S,StopAt(-1.1f,Bed,BedShare,1.05f,.1f,1.f,BedHold,.2f));
    AddFarStop(S,RimAt(-.45f));
    return S;
}

inline FCarving Finish(const FRockFace& F,const FSculpt& O)
{
    FCarving C;
    C.Depth=Sat(O.Depth);
    C.Pigment=FLinearColor(float(Cl(O.Pigment.R,0.,1.)),float(Cl(O.Pigment.G,0.,1.)),float(Cl(O.Pigment.B,0.,1.)),F.Base.A);
    return C;
}
}
}
#endif
