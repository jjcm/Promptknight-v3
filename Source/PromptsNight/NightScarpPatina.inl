// Close-range weathering shared by all eight climates. Each climate is one
// row of the table below. A motif is a small drawing in its own frame on the
// wall (X along the wall, Y up the slope, metres): a branched fault, a bedded
// parting or a cluster of wind pockets, with the growth that shelters in it.
// NightScarpInlay.inl anchors motifs in the world and presses them onto the
// near rock. Nothing here is read for distant rock.
#ifndef NIGHT_SCARP_PATINA_INL
#define NIGHT_SCARP_PATINA_INL

#include "NightRockFace.h"
#include "NightScarpKit.inl"
#include "NightScarpFlora.inl"

namespace ShoalArt
{
namespace Kit
{
namespace Patina
{
enum EHabit { Cleft,Frost,Jointed,Bedded,Scoured,Plated };
enum EGrowth { Bare,Fern,Blossom,Straw,Gorse,Sedge };

struct FClimateLook
{
    EHabit Habit;
    double Density;                 // motifs relative to the common rate
    double Rake,RakeJitter;         // lie of the main fault, radians above level
    double Length,Breadth;          // metres
    double Kink;                    // how crooked the course runs
    double Forks,ForkTurn,ForkLen;  // branches: usual number, turn in radians, share of length
    double Bough;                   // >0 keeps branches to one flank
    uint32 Dark,Light,Vein,Coat,Stain;
    double DarkGain,LightGain;
    double VeinOdds,CoatOdds,CrustOdds;
    double Pockets;                 // share of motifs given over to pockets
    EGrowth Growth;
    double GrowOdds;
    uint32 Leaf0,Leaf1,Bloom0,Bloom1;
    double StainAmt,Strata,Mottle;  // broad patina in the rock's own vertices
};

inline const FClimateLook& LookFor(int32 Region)
{
    static const FClimateLook Looks[8]={
        // Tea: upright mossy cleft, pale chipped joints stepping off one flank, ferns and sage lichen.
        {Cleft,1.0, 1.45,.25, 3.6,.30, .16, 2.2,1.25,.55, 1.,
         0x2E3A34,0xDCE2DA,0xC4D0B4,0x5E8A2A,0x6E8A48, .34,1.9, .35,.75,.55, 0.,
         Fern,.40, 0x2C5A22,0x86C04A,0,0, .30,.2,.16},
        // Snow: raking frost-wedged fracture with square cross breaks packed white.
        {Frost,1.0, -.95,.2, 3.8,.26, .22, 2.4,1.45,.42, 0.,
         0x1E2440,0xA8B4D4,0xE6EEFA,0x8C9A78,0x8090B8, .36,1.7, .85,.12,0., 0.,
         Bare,0., 0,0,0,0, .22,.1,.16},
        // Bloom: column joint holding a woody root, long slanting break, rosy rims, ivy and blossom.
        {Jointed,1.0, 1.5,.18, 3.6,.28, .14, 1.5,1.15,.75, .5,
         0x2A2034,0xD8A8B8,0x8A6450,0x5C8034,0x9A7088, .34,1.9, .45,.55,0., 0.,
         Blossom,.40, 0x30502A,0x7CA44C,0xD0608A,0xF8C0D0, .28,.15,.16},
        // Maple: eroded bedding parting under an iron bed, upright joints, amber lichen, dry grass.
        {Bedded,1.0, .04,.08, 4.2,.30, .10, 1.8,1.5,.45, 1.,
         0x5A2A16,0xFFD8A0,0xA83A1C,0xD09A28,0xA8482A, .38,1.6, .8,.4,.2, .12,
         Straw,.30, 0x7A3418,0xE09A50,0,0, .42,1.,.12},
        // Dune: wind undercut floored with sand, swept cross beds, clustered pockets.
        {Scoured,.9, 0.,.1, 4.2,.40, .06, 0.,0.,0., 0.,
         0x6A2414,0xFFCC98,0xF6CC90,0x8A3A24,0xB04A28, .40,1.6, .8,0.,0., .6,
         Bare,0., 0,0,0,0, .30,1.,.12},
        // Gold: water-worn fissure, short cross joints, chipped ivory, ochre lichen and yellow flowers.
        {Jointed,1.05, 1.2,.35, 3.8,.32, .18, 2.0,1.35,.5, .3,
         0x6A5238,0xFFF8E8,0xC08038,0xE0A020,0xC89048, .40,1.5, .45,.5,.5, 0.,
         Gorse,.40, 0x4A6424,0xB0B850,0xF0A810,0xFFE050, .40,.5,.12},
        // Mirror: angular recessed seams with cool bevels and teal mineral at the knots.
        {Plated,1.0, .6,.45, 3.8,.30, .26, 2.0,.95,.6, 0.,
         0x1C1640,0xA8B0F0,0x40B0B4,0x3C8C90,0x5860A8, .32,2.0, .7,.25,0., 0.,
         Bare,0., 0,0,0,0, .30,.1,.16},
        // Marsh: wet seeping split, flaking plates, moss cushions, sedge and small caps.
        {Plated,1.0, 1.25,.3, 3.6,.30, .22, 2.0,1.0,.55, .3,
         0x141C20,0xB8B09C,0x58707C,0x7C9030,0x66782E, .32,1.9, .4,.75,.35, 0.,
         Sedge,.40, 0x34421C,0x98A848,0x9A4E22,0xE08A40, .32,.3,.16},
    };
    return Looks[Region<0?0:(Region>7?7:Region)];
}

// Value noise through the volume of the island, -1..1, alike from every side.
inline double Grain3(double X,double Y,double Z,int32 Salt)
{
    const int32 I=Fl(X),J=Fl(Y),K=Fl(Z);
    double U=X-I,V=Y-J,W=Z-K;
    U=U*U*(3.-2.*U); V=V*V*(3.-2.*V); W=W*W*(3.-2.*W);
    const int32 K0=K*7919+Salt,K1=K0+7919;
    const double A=Lerp(Lerp(R11(I,J,K0),R11(I+1,J,K0),U),Lerp(R11(I,J+1,K0),R11(I+1,J+1,K0),U),V);
    const double B=Lerp(Lerp(R11(I,J,K1),R11(I+1,J,K1),U),Lerp(R11(I,J+1,K1),R11(I+1,J+1,K1),U),V);
    return Lerp(A,B,W);
}

// Where weathering gathers. Broad stretches of every wall are left quiet.
inline double Gather(double X,double Y,double Z)
{
    const double A=Grain3(X/11.,Y/11.,Z/11.,31),B=Grain3(X/4.7,Y/4.7,Z/4.7,977);
    return Sm(-.32,.08,.85*A+.45*B);
}

// ---------------------------------------------------------------- drawing
// One corner of a motif. Weights say how much of each treatment lies here;
// whatever remains is untouched stone.
struct FMark
{
    float X=0.f,Y=0.f;
    float Dark=0.f,Light=0.f,Vein=0.f,Coat=0.f;
    float Lift=0.f;     // 0 on the feathered rim, 1 inside
};
struct FFacetMark { int32 A,B,C; float Layer; };

constexpr double MotifReach=3.3;

struct FMotif
{
    TArray<FMark> Marks;
    TArray<FFacetMark> Facets;
    double X0=0.,Y0=0.,X1=0.,Y1=0.;
    double NestX=0.,NestY=0.;   // the most sheltered junction
    bool bNest=false;
    double StainX=0.,StainY=0.,StainRX=1.,StainRY=1.,StainAmt=0.;
    bool bStainCoat=false;
    float Layer=0.f;

    int32 Add(double X,double Y,double Dark=0.,double Light=0.,double Vein=0.,double Coat=0.,double Lift=1.)
    {
        FMark M;
        M.X=float(X); M.Y=float(Y);
        M.Dark=float(Sat(Dark)); M.Light=float(Sat(Light)); M.Vein=float(Sat(Vein)); M.Coat=float(Sat(Coat));
        M.Lift=float(Lift);
        if(Marks.Num()==0){X0=X1=X;Y0=Y1=Y;}
        X0=Mn(X0,X); X1=Mx(X1,X); Y0=Mn(Y0,Y); Y1=Mx(Y1,Y);
        Marks.Add(M);
        return Marks.Num()-1;
    }
    void Tri(int32 A,int32 B,int32 C){Facets.Add({A,B,C,Layer});}
    void Quad(int32 A,int32 B,int32 C,int32 D){Tri(A,B,C);Tri(A,C,D);}
};

constexpr int32 MaxKnots=12;
struct FKnot
{
    double X=0.,Y=0.;
    double W=1.;        // breadth here, relative
    double P=1.;        // strength here
    double Chip=1.;     // breadth and strength of the lit lip
    double Vein=0.,Coat=0.;
};
struct FPath
{
    FKnot K[MaxKnots];
    int32 N=0;
};

// How a course is shaded across. The lit lip lies on the upper flank unless
// bHollow, when shade hangs from above and light rests on the floor.
struct FStrokeLook
{
    double Breadth=.3;
    double Under=1.,Over=.8;    // reach of the shaded and lit flanks
    double Dark=1.,Light=1.;
    double Gap=0.;              // share of breadth spent turning from shade to light; 0 is a crisp arris
    bool bHollow=false;
    bool bVeinLit=false;        // deposit rides the lit lip instead of the throat
    bool bFilled=false;         // deposit fills both flanks alike
    bool bChipsOnly=false;      // lesser work: the lit lip shows only where chipped fresh
    double Flip=1.;             // flank chosen for upright courses
};

inline void Stroke(FMotif& M,const FPath& Path,const FStrokeLook& L)
{
    if(Path.N<2)return;
    // One flank for the whole course: the one that faces up the wall.
    const double CX=Path.K[Path.N-1].X-Path.K[0].X,CY=Path.K[Path.N-1].Y-Path.K[0].Y;
    const double CL=Rt(CX*CX+CY*CY)+1.e-9;
    double Hand=(-CY/CL)*.35*L.Flip+(CX/CL)>=0.?1.:-1.;
    if(L.bHollow)Hand=-Hand;
    int32 Prev[4]={0,0,0,0};
    for(int32 I=0;I<Path.N;++I)
    {
        const FKnot& K=Path.K[I];
        const FKnot& A=Path.K[I>0?I-1:I];
        const FKnot& B=Path.K[I+1<Path.N?I+1:I];
        double TX=B.X-A.X,TY=B.Y-A.Y;
        const double TL=Rt(TX*TX+TY*TY)+1.e-9;
        TX/=TL; TY/=TL;
        const double NX=-TY*Hand,NY=TX*Hand;
        const double W=L.Breadth*K.W;
        const double Lo=W*L.Under,Hi=W*L.Over*(.45+.75*K.Chip),G=.5*W*L.Gap;
        const double P=K.P;
        const double V0=L.bFilled?K.Vein:(L.bVeinLit?K.Vein*.25:K.Vein),V1=(L.bFilled || L.bVeinLit)?K.Vein:K.Vein*.2;
        int32 Now[4];
        Now[0]=M.Add(K.X-NX*Lo,K.Y-NY*Lo,0.,0.,0.,0.,0.);
        Now[1]=M.Add(K.X-NX*G,K.Y-NY*G,L.Dark*P,0.,V0*P,K.Coat*P);
        const double Gleam=L.bChipsOnly?(K.Chip>1.1?1.:0.):Sat(.25+.85*K.Chip);
        Now[2]=M.Add(K.X+NX*G,K.Y+NY*G,0.,L.Light*P*Gleam,V1*P,K.Coat*.45*P);
        Now[3]=M.Add(K.X+NX*Hi,K.Y+NY*Hi,0.,0.,0.,0.,0.);
        if(I>0)
        {
            M.Quad(Prev[0],Prev[1],Now[1],Now[0]);
            if(L.Gap>0.)M.Quad(Prev[1],Prev[2],Now[2],Now[1]);
            const FKnot& K0=Path.K[I-1];
            if(!L.bChipsOnly || Mx(K0.Chip,K.Chip)>1.1 || Mx(Mx(K0.Vein,K.Vein),Mx(K0.Coat,K.Coat))>.1)
                M.Quad(Prev[2],Prev[3],Now[3],Now[2]);
        }
        for(int32 J=0;J<4;++J)Prev[J]=Now[J];
    }
    M.Layer+=1.f;
}

// A wandering course from (X,Y). bRooted keeps full strength at the start.
inline FPath Meander(FDice& D,double X,double Y,double Ang,double Len,double Kink,int32 Segs,bool bRooted,double Curl=0.)
{
    FPath P;
    P.N=(Segs<2?2:(Segs>MaxKnots-1?MaxKnots-1:Segs))+1;
    const double Step=Len/(P.N-1);
    double Head=Ang,Drift=0.;
    const double Peak=D.In(.3,.6);
    for(int32 I=0;I<P.N;++I)
    {
        const double T=double(I)/(P.N-1);
        FKnot& K=P.K[I];
        K.X=X; K.Y=Y;
        const double Lin1=T<Peak?T/Peak:(1.-T)/(1.-Peak);
        const double Body=bRooted?1.-Sm(.2,1.,T)*.85:Rt(Lin1);
        const bool bTip=I==P.N-1 || (I==0 && !bRooted);
        K.W=(.3+.7*Body)*D.In(.8,1.2);
        K.P=bTip?0.:(.6+.4*Body);
        // Broken chips: sound stretches of lip between bitten notches.
        const double Roll1=D.Next();
        K.Chip=Roll1<.25?D.In(.05,.3):(Roll1>.75?D.In(1.2,1.6):D.In(.7,1.05));
        Drift=Drift*.5+D.Pm(Kink*1.6)+(D.Odds(.2)?D.Pm(Kink*2.2):0.);
        Head=Ang+Curl*T+Drift;
        const double S=Step*D.In(.75,1.25);
        X+=Cs(Head)*S; Y+=Sn(Head)*S;
    }
    return P;
}

inline double HeadingAt(const FPath& P,int32 I)
{
    const FKnot& A=P.K[I>0?I-1:0];
    const FKnot& B=P.K[I+1<P.N?I+1:P.N-1];
    return FMath::Atan2(B.Y-A.Y,B.X-A.X);
}

// Lays a deposit along part of a course.
inline void Deposit(FPath& P,FDice& D,double Amt,bool bCoat,double From=-1.)
{
    const double Mid=From>=0.?From:D.In(.25,.75),Half=D.In(.2,.4);
    for(int32 I=0;I<P.N;++I)
    {
        const double T=double(I)/(P.N-1);
        const double V=Amt*(1.-Sm(Half*.5,Half,Ab(T-Mid)));
        if(bCoat)P.K[I].Coat=Mx(P.K[I].Coat,V); else P.K[I].Vein=Mx(P.K[I].Vein,V);
    }
}

// A shallow round hollow: shade under its roof, light along its sill.
inline void Pocket(FMotif& M,FDice& D,double X,double Y,double R,double Flat,double Amt)
{
    constexpr int32 Sides=8;
    const int32 Heart=M.Add(X+D.Pm(.08)*R,Y+.12*R*Flat,.8*Amt,0.);
    int32 In[Sides],Out[Sides];
    const double Spin=D.In(0.,.7),Tilt=D.Pm(.15);
    for(int32 I=0;I<Sides;++I)
    {
        const double An=Spin+6.2831853*I/Sides;
        const double Ca=Cs(An),Sa=Sn(An),Rag=D.In(.92,1.08);
        const double EX=Ca*R*Rag,EY=Sa*R*Rag*Flat+Tilt*Ca*R;
        const double Up=Sat(.5+.8*Sa);
        In[I]=M.Add(X+EX*.68,Y+EY*.68+.06*R*Flat,Amt*Up,Amt*(1.-Up)*.9);
        Out[I]=M.Add(X+EX*1.12,Y+EY*1.12,0.,0.,0.,0.,0.);
    }
    for(int32 I=0;I<Sides;++I)
    {
        const int32 J=(I+1)%Sides;
        M.Tri(Heart,In[I],In[J]);
        M.Quad(In[I],Out[I],Out[J],In[J]);
    }
    M.Layer+=1.f;
}

// A lobed crust of lichen or a soft bloom of mineral. An inner triangle
// holds the body of the colour out toward the lobes.
inline void Crust(FMotif& M,FDice& D,double X,double Y,double R,double Flat,double Amt,bool bCoat)
{
    constexpr int32 Sides=9;
    int32 In[3],Out[Sides];
    const double Spin=D.In(0.,3.);
    for(int32 I=0;I<3;++I)
    {
        const double An=Spin+6.2831853*(I*3+1)/Sides;
        In[I]=M.Add(X+Cs(An)*R*.5,Y+Sn(An)*R*.5*Flat,0.,.1*Amt,bCoat?0.:Amt,bCoat?Amt:0.);
    }
    for(int32 I=0;I<Sides;++I)
    {
        const double An=Spin+6.2831853*(I+D.Pm(.2))/Sides;
        const double Rag=(I%3==1?1.15:.82)*D.In(.88,1.12);
        Out[I]=M.Add(X+Cs(An)*R*Rag,Y+Sn(An)*R*Rag*Flat,0.,0.,0.,0.,0.);
    }
    M.Tri(In[0],In[1],In[2]);
    for(int32 I=0;I<3;++I)
    {
        const int32 A=In[I],B=In[(I+1)%3],O=I*3;
        M.Tri(A,Out[O],Out[O+1]);
        M.Tri(A,Out[O+1],Out[O+2]);
        M.Tri(A,Out[O+2],B);
        M.Tri(B,Out[O+2],Out[(O+3)%Sides]);
    }
    M.Layer+=1.f;
}

inline int32 SegsFor(double Len){const int32 S=int32(Len/.55+.5);return S<3?3:(S>8?8:S);}

inline void PocketCluster(FMotif& M,FDice& D,double X,double Y,double R,int32 Count)
{
    double PX[6],PY[6],PR[6];
    int32 Got=0;
    for(int32 I=0;I<Count && I<6;++I)
    {
        double Rr=I==0?R:R*D.In(.45,.85),CX=X,CY=Y;
        bool bFit=I==0;
        for(int32 Try=0;Try<8 && !bFit;++Try)
        {
            const int32 By=int32(D.Next()*Got*.999);
            const double An=D.In(0.,6.2831853),Apart=(PR[By]+Rr)*1.3;
            CX=PX[By]+Cs(An)*Apart*1.1; CY=PY[By]+Sn(An)*Apart*.85;
            bFit=Ab(CX-X)<R*4. && Ab(CY-Y)<R*2.4;
            for(int32 J=0;J<Got && bFit;++J)
                if(Sq((CX-PX[J])/((PR[J]+Rr)*1.22))+Sq((CY-PY[J])/((PR[J]+Rr)*1.08))<1.)bFit=false;
        }
        if(!bFit)continue;
        PX[Got]=CX; PY[Got]=CY; PR[Got]=Rr; ++Got;
        Pocket(M,D,CX,CY,Rr,D.In(.72,.88),I==0?1.:D.In(.75,1.));
    }
}

// Shelter runs 0 (exposed rib) to 1 (damp recess).
inline void Compose(FMotif& M,const FClimateLook& L,uint32 Seed,double Shelter)
{
    FDice D(Seed);
    const double Way=(D.Odds(.5) || L.Habit==Frost)?1.:-1.;
    const double Len=L.Length*D.In(.75,1.2);
    const double Ang0=L.Rake+D.Pm(L.RakeJitter);
    const double Ang=Way>0.?Ang0:3.14159265-Ang0;
    const bool bPockets=D.Odds(L.Pockets);
    const bool bVein=D.Odds(L.VeinOdds);
    const bool bCoat=D.Odds(Sat(L.CoatOdds*(.55+.9*Shelter)));
    const bool bCrust=D.Odds(L.CrustOdds);
    FStrokeLook Main;
    Main.Breadth=L.Breadth*(L.Habit==Scoured?.9:.75)*D.In(.85,1.2); Main.Flip=Way;

    if(L.Habit==Scoured)
    {
        // Undercut: lit brow over a hanging shade, sand along the floor below.
        const double Y=bPockets?1.5:D.In(.3,.8);
        FPath Brow=Meander(D,-Cs(Ang)*Len*.5,Y-Sn(Ang)*Len*.5,Ang,Len,L.Kink,6,false,-.12*Way);
        FStrokeLook U=Main; U.Under=1.5; U.Over=.7; U.Gap=.2;
        if(!bPockets || D.Odds(.6))Stroke(M,Brow,U);
        if(bVein && !bPockets)
        {
            FPath Floor=Brow;
            for(int32 I=0;I<Floor.N;++I){Floor.K[I].Y-=Main.Breadth*1.75;Floor.K[I].Vein=1.;Floor.K[I].Chip=.8;}
            FStrokeLook F=Main; F.Breadth*=.6; F.Dark=.2; F.Light=.4; F.bFilled=true; F.Under=.8; F.Over=.8;
            Stroke(M,Floor,F);
        }
        if(bPockets)PocketCluster(M,D,D.Pm(.6),-.4,D.In(.26,.36),3+int32(D.Next()*1.99));
        else
        {
            // Two swept laminae dipping away beneath.
            for(int32 I=0;I<2;++I)
            {
                // Laminae run back beneath the brow, steep at first, flattening out.
                const double Dip=Ang+3.14159265+Way*(.38+.08*I);
                const FKnot& From=Brow.K[3+2*I];
                FPath Lam=Meander(D,From.X,From.Y-Main.Breadth*(bVein?2.5:1.6),Dip,Len*.45,.04,4,false,-Way*.4);
                FStrokeLook S=Main; S.Breadth*=.55; S.Dark=.65; S.Light=.6;
                Stroke(M,Lam,S);
            }
        }
        return;
    }

    if(bPockets)
    {
        PocketCluster(M,D,0.,0.,D.In(.2,.3),3);
        return;
    }

    // Main fault through the heart of the motif.
    const double Bend=D.Pm(.35);
    FPath Trunk=Meander(D,-Cs(Ang)*Len*.5,-Sn(Ang)*Len*.5,Ang-Bend*.5,Len,L.Kink,SegsFor(Len),false,Bend);
    FStrokeLook Look=Main;
    switch(L.Habit)
    {
    case Frost: Look.bHollow=true; Look.bVeinLit=true; Look.Under=.9; Look.Over=.7; break;
    case Bedded: Look.Under=1.2; Look.Over=.9; break;
    case Plated: Look.Under=1.1; Look.Over=1.; break;
    case Jointed: Look.Under=1.15; Look.Over=.9; break;
    default: Look.Under=1.1; Look.Over=.85; break;
    }

    // Branches.
    const int32 Forks=int32(L.Forks*D.In(.55,1.25)+.5);
    FPath Arms[4];
    int32 ArmAt[4];
    int32 ArmN=0;
    double Flank=D.Odds(.5)?1.:-1.;
    if(L.Habit==Bedded)Flank=Cs(Ang)>0.?1.:-1.;   // joints climb from the parting
    for(int32 I=0;I<Forks && I<4;++I)
    {
        const double T=(I+D.In(.25,.75))/Forks;
        const int32 Edge=Trunk.N>5?2:1;
        int32 At=Edge+int32(T*(Trunk.N-2*Edge));
        if(At>Trunk.N-1-Edge)At=Trunk.N-1-Edge;
        bool bTaken=false;
        for(int32 J=0;J<ArmN;++J)if(ArmAt[J]==At)bTaken=true;
        if(bTaken)continue;
        if(L.Habit!=Bedded && !D.Odds(.5+.5*L.Bough))Flank=-Flank;
        const double Turn=Flank*(L.ForkTurn+D.Pm(.25));
        const double ALen=Mn(Len*L.ForkLen*D.In(.6,1.15),2.2);
        const FKnot& K=Trunk.K[At];
        Arms[ArmN]=Meander(D,K.X,K.Y,HeadingAt(Trunk,At)+Turn,ALen,L.Kink,SegsFor(ALen),true,-Flank*D.In(0.,.4));
        ArmAt[ArmN++]=At;
    }

    // The junction nearest the middle shelters whatever lives here.
    int32 Hub=Trunk.N/2;
    for(int32 I=0;I<ArmN;++I)if(I==0 || Ab(ArmAt[I]-Trunk.N/2)<Ab(Hub-Trunk.N/2))Hub=ArmAt[I];
    const double HubT=double(Hub)/(Trunk.N-1);
    M.NestX=Trunk.K[Hub].X; M.NestY=Trunk.K[Hub].Y; M.bNest=true;
    Trunk.K[Hub].W*=1.3;

    if(bVein)
    {
        if(L.Habit==Frost){for(int32 I=0;I<Trunk.N;++I)Trunk.K[I].Vein=D.Odds(.8)?1.:.3;}
        else if(L.Growth==Blossom){for(int32 I=0;I<Trunk.N;++I)Trunk.K[I].Vein=1.;Look.Gap=.35;Look.bVeinLit=true;}
        else if(L.Habit!=Bedded)Deposit(Trunk,D,1.,false,L.Habit==Plated?HubT:-1.);
    }
    if(bCoat)Deposit(Trunk,D,1.,true,HubT);

    // A broad soft stain about the fault, carried by the rock's own vertices:
    // iron soaking the bed above a parting, damp about a cleft.
    if(L.Habit==Bedded && bVein)
    {
        M.StainAmt=1.; M.StainY=.8; M.StainRX=Mn(Len*.6,2.8); M.StainRY=1.2;
    }
    else if(L.Growth==Gorse && bVein)
    {
        M.StainAmt=.8; M.StainX=M.NestX*.6; M.StainY=M.NestY*.6-.4; M.StainRX=1.5; M.StainRY=1.8;
    }
    else if(bCoat && (L.Growth==Fern || L.Growth==Sedge))
    {
        M.StainAmt=.6; M.bStainCoat=true; M.StainX=M.NestX*.6; M.StainY=M.NestY*.6; M.StainRX=1.3; M.StainRY=1.5;
    }
    if(bCrust)
    {
        const double Off=HeadingAt(Trunk,Hub)-Flank*1.5708;
        const double R=D.In(.2,.32);
        const double CX=M.NestX+Cs(Off)*(.45+R)+D.Pm(.2),CY=M.NestY+Sn(Off)*(.45+R)+D.Pm(.2);
        const bool bMossy=L.Growth!=Fern;
        Crust(M,D,CX,CY,R,.85,.9,bMossy);
        if(D.Odds(.6))Crust(M,D,CX+Cs(Off+1.3)*R*2.3,CY+Sn(Off+1.3)*R*2.3,R*.6,.85,.8,bMossy);
    }

    for(int32 I=0;I<ArmN;++I)
    {
        FPath& A=Arms[I];
        FStrokeLook S=Look; S.Breadth*=.75; S.Gap=0.; S.Dark*=.9; S.bChipsOnly=L.Habit!=Cleft;
        if(L.Habit==Frost && bVein)for(int32 J=0;J<A.N;++J)A.K[J].Vein=1.-.6*J/A.N;
        else if(L.Habit==Plated && bVein)A.K[0].Vein=A.K[1].Vein=.8;
        if(L.Growth==Blossom){S.bVeinLit=false;S.Breadth*=1.15;}
        if(bCoat && ArmAt[I]==Hub){A.K[0].Coat=.9;A.K[1].Coat=.6;}
        // Step off the trunk's spine so the two do not fight.
        const double H0=HeadingAt(A,0);
        A.K[0].X+=Cs(H0)*Main.Breadth*.25; A.K[0].Y+=Sn(H0)*Main.Breadth*.25;
        Stroke(M,A,S);
        // Now and then an arm forks again, locking a block between.
        if(I==0 && A.N>=4 && L.Habit!=Bedded && D.Odds(L.Habit==Plated || L.Habit==Jointed?.7:.35))
        {
            const int32 J=A.N/2;
            const double Tw=(D.Odds(.5)?1.:-1.)*D.In(.7,1.2);
            FPath Twig=Meander(D,A.K[J].X,A.K[J].Y,HeadingAt(A,J)+Tw,D.In(.6,1.1),L.Kink,3,true);
            FStrokeLook S2=S; S2.Breadth*=.75; S2.bChipsOnly=true;
            Stroke(M,Twig,S2);
        }
    }
    Stroke(M,Trunk,Look);
}

// Keeps a motif inside its allotted reach.
inline void Bound(FMotif& M)
{
    double Far2=0.;
    for(const FMark& K:M.Marks)Far2=Mx(Far2,Sq(K.X)+Sq(K.Y));
    Far2=Rt(Far2);
    if(Far2<=MotifReach)return;
    const double S=MotifReach/Far2;
    for(FMark& K:M.Marks){K.X=float(K.X*S);K.Y=float(K.Y*S);}
    M.X0*=S; M.X1*=S; M.Y0*=S; M.Y1*=S; M.NestX*=S; M.NestY*=S;
    M.StainX*=S; M.StainY*=S; M.StainRX*=S; M.StainRY*=S;
}

// ---------------------------------------------------------------- growth
// A broad, soft leaf that arches out of the crevice and nods over. Closed
// above and below, with normals shared so that it shades round.
inline void Frond(Flora::FFloraMesh& G,const FVector& Root,const FVector& Ctrl,const FVector& Tip,const FVector& Across,
                  const FVector& Face,double Wide,const FLinearColor& C0,const FLinearColor& C1)
{
    using namespace Flora;
    constexpr int32 Segs=3;
    static const double Full[Segs+1]={.3,1.,.8,.12};
    int32 Lf[Segs+1],Md[Segs+1],Rg[Segs+1];
    FVector Ups[Segs+1];
    double Hand=0.;
    for(int32 I=0;I<=Segs;++I)
    {
        const double T=double(I)/Segs;
        const FVector P=Bez(Root,Ctrl,Tip,T);
        const FVector Tn=(Bez(Root,Ctrl,Tip,Mn(1.,T+.1))-Bez(Root,Ctrl,Tip,Mx(0.,T-.1))).GetSafeNormal();
        FVector Sd=(Across-Tn*(Across|Tn)).GetSafeNormal();
        if(Sd.IsNearlyZero())Sd=AnyPerp(Tn);
        FVector Up=(Tn^Sd).GetSafeNormal();
        if(I==0)Hand=(Up|Face)>=0.?1.:-1.;
        Up=Up*Hand;
        Ups[I]=Up;
        const double W=Wide*Full[I];
        const FLinearColor Col=Mix(C0,C1,T);
        Lf[I]=G.Vert(P-Sd*W,Up-Sd*.7+Zup(.3),Mul(Col,.88));
        Rg[I]=G.Vert(P+Sd*W,Up+Sd*.7+Zup(.3),Mul(Col,.88));
        Md[I]=G.Vert(P+Up*(W*.4+.006),Up+Zup(.4),Mul(Col,1.08));
    }
    for(int32 I=0;I<Segs;++I)
    {
        const FVector Up=Ups[I]+Ups[I+1];
        G.Quad(Lf[I],Md[I],Md[I+1],Lf[I+1],Up);
        G.Quad(Md[I],Rg[I],Rg[I+1],Md[I+1],Up);
        G.Quad(Lf[I],Rg[I],Rg[I+1],Lf[I+1],Up*-1.);
    }
}

inline void Cushion(Flora::FFloraMesh& G,const FVector& At,const FVector& Out,const FVector& Along,const FVector& Up,
                    double RX,double RY,double RZ,const FLinearColor& C0,const FLinearColor& C1,uint32 Seed,int32 Lobes=7)
{
    Flora::FClump O;
    O.C=At; O.Ax=Out; O.Ay=Along; O.Az=Up;
    O.Rx=RX; O.Ry=RY; O.Rz=RZ; O.Under=.9; O.Jag=.22; O.Droop=.1; O.Lobes=Lobes; O.Seed=Seed;
    O.Low=C0; O.Mid=Mix(C0,C1,.5); O.High=C1;
    Flora::Clump(G,O,At-Up*RZ,true);
}

// Small growth rooted at At on rock facing N. World metres.
inline void Sprouting(Flora::FFloraMesh& G,const FClimateLook& L,const FVector& At,const FVector& N,uint32 Seed)
{
    if(L.Growth==Bare)return;
    FDice D(Seed^0x51ab3c7dU);
    const FVector Z(0.,0.,1.);
    FVector Out=FVector(N.X,N.Y,0.).GetSafeNormal();
    if(Out.IsNearlyZero())return;
    const FVector Along(-Out.Y,Out.X,0.);
    const FVector Tilt=(N+Z*.8).GetSafeNormal();
    const FLinearColor C0=Mul(Ink(L.Leaf0),.89),C1=Mul(Ink(L.Leaf1),.89);
    const FLinearColor B0=Mul(Ink(L.Bloom0),.89),B1=Mul(Ink(L.Bloom1),.89);
    const double S=D.In(.85,1.2);
    const FVector Root=At-N*.12;
    // How far the wall stands out per metre of descent.
    const double Batter=Cl(N.Z/Mx(Rt(1.-N.Z*N.Z),.3),0.,1.2);

    auto Fan=[&](int32 Count,double Len,double Wide,double Rise,double Nod)
    {
        for(int32 I=0;I<Count;++I)
        {
            const double F=Count>1?(I+.5)/Count*2.-1.:0.;
            const double An=F*1.4+D.Pm(.18);
            const FVector Rad=(Out*(Cs(An)*.8+.15)+Along*Sn(An)).GetSafeNormal();
            const double Ln=Len*S*D.In(.75,1.15)*(1.-.3*Ab(F));
            const FVector R0=Root+Along*(F*.06*S);
            const FVector Ctrl=At+Rad*(Ln*.35)+Z*(Ln*Rise);
            const FVector Tip=At+Rad*(Ln*.85)+Z*(Ln*(Rise-Nod)*D.In(.7,1.1));
            Frond(G,R0,Ctrl,Tip,(Rad^Z).GetSafeNormal(),Tilt,Wide*S,C0,Mix(C1,C0,D.In(0.,.3)));
        }
    };
    auto Heads=[&](int32 Count,double Tall,double R)
    {
        for(int32 I=0;I<Count;++I)
        {
            const FVector H=At+Along*((I-(Count-1)*.5)*R*2.4*S+D.Pm(.04))+Out*(D.In(.1,.2)*S)+Z*(Tall*S*D.In(.75,1.15));
            const FVector Pts[3]={Root,(Root+H)*.5+Out*.05,H};
            Flora::Limb(G,Pts,3,.018*S,.014*S,C0,Mix(C0,C1,.5),3);
            Cushion(G,H,Out,Along,Tilt,R*S,R*S,R*.6*S,B0,B1,Seed+uint32(I)*7u,6);
        }
    };
    switch(L.Growth)
    {
    case Fern:
        Cushion(G,At-N*.03,Out,Along,Tilt,.16*S,.26*S,.1*S,C0,Mix(C0,C1,.5),Seed);
        Fan(5,.55,.09,.95,.75);
        break;
    case Blossom:
        Cushion(G,At-N*.02,Out,Along,Tilt,.15*S,.28*S,.11*S,C0,C1,Seed);
        Fan(3,.36,.08,.7,.6);
        for(int32 I=0;I<2;++I)
        {
            // Ivy trailing down against the wall.
            const double Drop=D.In(.45,.7)*S,Off=(I-.5)*.22*S;
            const FVector R0=At+Along*Off+Out*.06;
            const FVector Tip=At+Along*(Off*1.6)-Z*Drop+Out*(Drop*Batter+.03);
            Frond(G,R0,(R0+Tip)*.5+Out*.1,Tip,Along,N,.07*S,C1,C0);
        }
        Heads(2,.24,.085);
        break;
    case Straw:
        Fan(5,.5,.05,1.15,.55);
        break;
    case Gorse:
        Cushion(G,At-N*.03,Out,Along,Tilt,.13*S,.22*S,.09*S,C0,Mix(C0,C1,.6),Seed);
        Fan(4,.42,.055,1.05,.6);
        Heads(2,.36,.07);
        break;
    case Sedge:
        Cushion(G,At-N*.03,Out,Along,Tilt,.18*S,.32*S,.11*S,C0,Mix(C0,C1,.7),Seed);
        Cushion(G,At-N*.03+Along*(.3*S)-Z*.06,Out,Along,Tilt,.11*S,.16*S,.08*S,C0,Mix(C0,C1,.6),Seed+3u,6);
        Fan(4,.55,.05,1.2,.6);
        for(int32 I=0;I<2;++I)
        {
            const FVector Cap=At+Out*(.17*S)+Along*((I?.02:-.14)*S)+Z*((I?.13:.2)*S);
            const FVector Pts[2]={Root+Along*((I?.02:-.14)*S*.5),Cap};
            Flora::Limb(G,Pts,2,.025*S,.02*S,Mul(Ink(0xB8A888),.89),Mul(Ink(0xD8C8A8),.89),4);
            Cushion(G,Cap,Out,Along,Z,(I?.065:.085)*S,(I?.065:.085)*S,.05*S,B0,B1,Seed+uint32(I)+11u,7);
        }
        break;
    default: break;
    }
}
}
}
}
#endif
