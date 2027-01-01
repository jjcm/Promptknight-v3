// Rooted cliff growth, one kind for every region, and the stone perches it
// stands on. Built in metres in a plant's own frame: X reaches out from the
// wall, Y runs along it, Z is up, and the origin lies on top of the perch.
// The wall stands Back behind the origin and recedes by Lean per metre up.
#ifndef NIGHT_SCARP_FLORA_INL
#define NIGHT_SCARP_FLORA_INL

#include "NightRockFace.h"
#include "NightScarpKit.inl"

namespace ShoalArt
{
namespace Kit
{
namespace Flora
{
using FV=FVector;
using FC=FLinearColor;

constexpr double Turn=6.283185307;

inline FV Zup(double K=1.){return FV(0.,0.,K);}
inline FV AnyPerp(const FV& T)
{
    const FV Ref=Ab(T.Z)<.9?FV(0.,0.,1.):FV(1.,0.,0.);
    return (T^Ref).GetSafeNormal();
}
inline FV Bez(const FV& A,const FV& B,const FV& C,double T)
{
    const double U=1.-T;
    return A*(U*U)+B*(2.*U*T)+C*(T*T);
}

struct FFloraMesh
{
    TArray<FV> P,N;
    TArray<FC> C;
    TArray<int32> I;

    int32 Vert(const FV& At,const FV& Nr,const FC& Col)
    {
        P.Add(At);
        FV D=Nr.GetSafeNormal();
        if(D.IsNearlyZero())D=FV::UpVector;
        N.Add(D);
        C.Add(FC(float(Cl(Col.R,0.,1.)),float(Cl(Col.G,0.,1.)),float(Cl(Col.B,0.,1.)),0.f));
        return P.Num()-1;
    }
    // Front faces wind so that (D-A)^(B-A) points outward.
    void Tri(int32 A,int32 B,int32 D,const FV& Outward)
    {
        const FV G=(P[D]-P[A])^(P[B]-P[A]);
        if(!(G.SizeSquared()>1.e-9))return;
        if((G|Outward)<0.){I.Add(A);I.Add(D);I.Add(B);}
        else {I.Add(A);I.Add(B);I.Add(D);}
    }
    void Quad(int32 A,int32 B,int32 D,int32 E,const FV& Outward){Tri(A,B,D,Outward);Tri(A,D,E,Outward);}
    // A flat-shaded facet with corners of its own.
    void Facet(const FV& A,const FV& B,const FV& D,const FV& Outward,const FC& CA,const FC& CB,const FC& CD,double Soft=0.)
    {
        FV G=((D-A)^(B-A)).GetSafeNormal();
        if(G.IsNearlyZero())return;
        if((G|Outward)<0.)G=G*-1.;
        const FV Nr=G+Zup(Soft);
        const int32 I0=Vert(A,Nr,CA),I1=Vert(B,Nr,CB),I2=Vert(D,Nr,CD);
        Tri(I0,I1,I2,G);
    }
};

// ------------------------------------------------------------ perches
// A knuckle of the cliff's own stone jutting from a seam. World metres.
struct FPerch
{
    FV At=FV::ZeroVector;       // on the displaced rock
    FV Out=FV(1.,0.,0.),Side=FV(0.,1.,0.);
    double Half=2.,Proj=1.5,Thick=1.6;
    double WallL=0.,WallR=0.;   // how far out the wall lies at either end
    double WallUp=0.,WallDn=0.; // and Thick above and below the middle
    double Skew=0.;             // shifts the fullest part along the wall
    double Tilt=0.;             // climb of the top per metre along
    uint32 Seed=0;

    FV World(double X,double Y,double Z) const {return At+Out*X+Side*Y+Zup(Z);}
    double WallX(double Y,double Z) const
    {
        const double T=Cl(Y/Half,-1.2,1.2);
        const double V=Z/Thick;
        return (T<0.?-T*WallL:T*WallR)+(V>0.?V*WallUp:-V*WallDn);
    }
    // Fullness along the length: broad in the body, closing at both ends.
    double Full(double T) const
    {
        const double Q=Cl((T-Skew)/(T<Skew?1.+Skew:1.-Skew),-1.,1.);
        const double E=Sat(1.-Q*Q);
        return Sat(1.3*E*(1.6-.6*E));
    }
    double TopZ(double Y) const
    {
        const double T=Y/Half;
        return Tilt*Y-.3*Thick*(1.-Full(T))+.05*Thick*N1(T*2.1,int32(Seed&2047));
    }
    double FrontX(double Y) const
    {
        const double T=Y/Half,E=Full(T);
        const double Rag=1.+.2*N1(T*2.6+5.,int32((Seed>>8)&2047));
        const double Z=TopZ(Y);
        const double W0=WallX(Y,Z),W1=Mx(W0,WallX(Y,Z-Thick*.4));
        return Lerp(W0-.7,W1+Proj*Rag,E);
    }
    // A spot on the top: T along -1..1, K from the wall (0) to the lip (1).
    FV OnTop(double T,double K) const
    {
        const double Y=T*Half,Z=TopZ(Y);
        return World(Lerp(WallX(Y,Z),FrontX(Y),K),Y,Z);
    }
    double StandT() const {return Skew*.8;}
};

struct FPerchLook
{
    FC Rock=FC(.2f,.2f,.2f,0.f),Lip=FC(.3f,.3f,.3f,0.f),Under=FC(.1f,.1f,.1f,0.f),Soil=FC(.2f,.2f,.1f,0.f);
    double Cover=.7;
    double Drape=.3;   // how far the cover hangs over the lip
};

inline void Ledge(FFloraMesh& M,const FPerch& S,const FPerchLook& L,bool bFar)
{
    // Section through the perch: reach from wall to lip, drop, and cover.
    struct FSec { double K,Drop,Bury,Soil,Lit,Up; };
    static const FSec NearSec[7]={
        {0.,-.10,.9,.8,0.,1.},
        {.45,-.05,0.,1.,0.,1.},
        {.86,.03,0.,.75,.3,.9},
        {1.04,.16,0.,.25,1.,.45},
        {.97,.40,0.,0.,.2,-.1},
        {.62,.72,0.,0.,-.6,-.6},
        {0.,1.08,.9,0.,-1.,-.5}};
    static const FSec FarSec[5]={
        {0.,-.10,.9,.8,0.,1.},
        {.7,-.02,0.,1.,.2,1.},
        {1.05,.2,0.,.3,1.,.4},
        {.75,.62,0.,0.,-.5,-.5},
        {0.,1.08,.9,0.,-1.,-.5}};
    const FSec* Sec=bFar?FarSec:NearSec;
    const int32 Rows=bFar?5:7,Cols=bFar?5:9;
    const int32 Base=M.P.Num();
    const int32 Sd=int32((S.Seed>>4)&4095);
    for(int32 I=0;I<Cols;++I)
    {
        // Stations crowd a little toward the rounded ends.
        const double Lin1=-1.+2.*I/(Cols-1);
        const double T=Lin1*(1.25-.25*Lin1*Lin1);
        const double Y=T*S.Half,E=S.Full(T);
        const double Z0=S.TopZ(Y),F0=S.FrontX(Y),W0=S.WallX(Y,Z0);
        const double Th=S.Thick*(.35+.65*E)*(1.+.25*N1(T*3.1,Sd+1));
        const double Patch=.65+.5*N1(T*3.7,Sd+2);
        const double Hang=L.Drape*Sat(.5+N1(T*4.3,Sd+3));
        for(int32 J=0;J<Rows;++J)
        {
            const FSec& Q=Sec[J];
            const double Chip=(J>0 && J<Rows-1)?.07*S.Proj*R11(I,J,Sd):0.;
            const double Z=Z0-Q.Drop*Th+Chip*.5;
            const double W=S.WallX(Y,Z);
            double X;
            if(Q.Bury>0.)X=Mn(W,W0)-Q.Bury;
            else X=Mx(Lerp(W,F0,Q.K),W+.05)+Chip;
            if(E<=.02)X=Mn(W,W0)-.6;
            const double Along=T*T*T*.8;
            const FV Nr=S.Out*(1.-Ab(Q.Up)*.75)+S.Side*Along+Zup(Q.Up);
            FC Col=Q.Lit>=0.?Mix(L.Rock,L.Lip,Q.Lit*.7):Mix(L.Rock,L.Under,-Q.Lit*.8);
            const double Cv=Sat((Q.Soil+(Q.Drop>.1 && Q.Drop<.5?Hang:0.))*L.Cover*Patch*1.25)*Sm(.1,.5,E);
            Col=Mix(Col,L.Soil,Cv);
            M.Vert(S.World(X,Y,Z),Nr,Col);
        }
    }
    // Wound by the lie of the lattice: along the wall, then over the lip.
    const bool bFlip=((S.Out^S.Side).Z)<0.;
    auto Face3=[&](int32 A,int32 B,int32 D)
    {
        if(!(((M.P[D]-M.P[A])^(M.P[B]-M.P[A])).SizeSquared()>1.e-9))return;
        M.I.Add(A); M.I.Add(bFlip?D:B); M.I.Add(bFlip?B:D);
    };
    for(int32 I=0;I+1<Cols;++I)for(int32 J=0;J+1<Rows;++J)
    {
        const int32 A=Base+I*Rows+J,B=A+Rows,D=B+1,E=A+1;
        Face3(A,B,D); Face3(A,D,E);
    }
}

// ------------------------------------------------------------ frames and looks
struct FRootFrame
{
    FV At=FV::ZeroVector,Out=FV(1.,0.,0.),Side=FV(0.,1.,0.);
    double Lean=0.;    // metres the wall recedes per metre up
    double Back=1.;    // local units from the root back to the wall
    double Lip=.8;     // local units from the root out to the lip
    double Girth=1.4;  // local half length of the perch
    double Size=1.;
    double Wind=1.;    // +1 or -1 along Y
    double Hue=0.;     // 0..1, this plant's own cast
    int32 Rank=0;      // 0 leads the pocket
    bool bFar=false;
    uint32 Seed=0;
    FV World(double X,double Y,double Z) const {return At+(Out*X+Side*Y+FV(0.,0.,Z))*Size;}
    FV Dir(double X,double Y,double Z) const {return Out*X+Side*Y+FV(0.,0.,Z);}
    double Wall(double Z) const {return -Back-Lean*Z;}
};

struct FLook
{
    FC Bark,Deep,Mid,Tip,Accent,Accent2,Mantle;
};

inline FLook LookOf(int32 Region)
{
    FLook L;
    auto Set=[&L](uint32 A,uint32 B,uint32 C,uint32 D,uint32 E,uint32 F,uint32 G)
    {L.Bark=Ink(A);L.Deep=Ink(B);L.Mid=Ink(C);L.Tip=Ink(D);L.Accent=Ink(E);L.Accent2=Ink(F);L.Mantle=Ink(G);};
    switch(Region)
    {
    case 0: Set(0x7A5A40,0x2C6A24,0x4FA82E,0x9AD848,0xC8EC6A,0xF4F0D0,0x5E9A2E);break; // tea
    case 1: Set(0x8A5A40,0x24504A,0x3C8470,0x78B89A,0xF2F6FC,0xC4D4EC,0xDCE4F0);break; // dwarf pine
    case 2: Set(0x7A5A50,0x2E6428,0x4E9436,0x86C04C,0xFF6F9C,0xFFC2D4,0x5A8A36);break; // blossom
    case 3: Set(0x9A8878,0x9A2418,0xE0402A,0xFF7A30,0xFFB030,0xFFD860,0x8A6A30);break; // maple
    case 4: Set(0x9A8C7C,0x4A6E50,0x7FA67A,0xBCD8A4,0xE8C860,0xF0DCA0,0xC8A060);break; // sage
    case 5: Set(0x6E5A38,0x2E5E22,0x4C8A2C,0x86B83C,0xFFC820,0xFFEA70,0x8A9A3A);break; // gorse
    case 6: Set(0x5A6A90,0x148C9C,0x28D0C8,0xA0FFF0,0xFF9CCB,0xE0FFFA,0x6FB8C0);break; // crystal
    default:Set(0x5A4034,0x7A3E1C,0xC8742E,0xF0AE48,0x9CB83A,0xD8D060,0x6E8A30);break; // bog myrtle
    }
    return L;
}

// ------------------------------------------------------------ primitives
// A mass of leaves with a lobed, broken rim. Normals lean to the crown's
// heart and to the sky so that a cluster shades as one bright body.
struct FClump
{
    FV C=FV::ZeroVector;
    FV Ax=FV(1.,0.,0.),Ay=FV(0.,1.,0.),Az=FV(0.,0.,1.);
    double Rx=1.,Ry=1.,Rz=1.;
    double Under=.55;   // depth of the underside
    double Jag=.3;      // how deeply the rim is cut
    double Droop=.2;
    int32 Lobes=8;
    bool bFull=false;   // keeps its shoulders even far off
    uint32 Seed=0;
    FC Low=FC(0.f,0.f,0.f,0.f),Mid=FC(0.f,0.f,0.f,0.f),High=FC(0.f,0.f,0.f,0.f);
};

inline void Clump(FFloraMesh& M,const FClump& L,const FV& Heart,bool bFar)
{
    const int32 N=L.Lobes;
    FDice D(L.Seed);
    const double Spin=D.In(0.,Turn);
    auto Nrm=[&](const FV& P,const FV& Own)->FV
    {
        return Own*.55+(P-Heart).GetSafeNormal()*.45+Zup(.45);
    };
    const FV Off=L.Ax*(L.Rx*D.Pm(.15))+L.Ay*(L.Ry*D.Pm(.15));
    const FV TopP=L.C+L.Az*L.Rz+Off;
    const int32 Top=M.Vert(TopP,Nrm(TopP,L.Az),L.High);
    const double Cut=bFar?L.Jag*.6:L.Jag;
    const double Sag=Mn(L.Droop,L.Under*.6);
    const FV BotP=L.C-L.Az*(L.Rz*Mx(L.Under,Sag+.3));
    const int32 Bot=M.Vert(BotP,Nrm(BotP,L.Az*-1.)*.6+Zup(.1),Mul(L.Low,.8));
    int32 Rim[12],Up[12];
    const int32 Cnt=N>12?12:N;
    const bool bPlain=bFar && !L.bFull;
    for(int32 K=0;K<Cnt;++K)
    {
        const double An=Spin+Turn*(K+D.Pm(.22))/Cnt;
        const bool bLong=(K&1)==0;
        const double Rr=(bLong?1.+Cut*.5:1.-Cut*.75)*(1.+D.Pm(.14));
        const FV Rad=L.Ax*(Cs(An)*L.Rx)+L.Ay*(Sn(An)*L.Ry);
        const FV Flat=(L.Ax*Cs(An)+L.Ay*Sn(An));
        const double Z=(bLong?-Sag:.12)*L.Rz+D.Pm(.1)*L.Rz;
        const FV P=L.C+Rad*Rr+L.Az*Z;
        Rim[K]=M.Vert(P,Nrm(P,Flat+L.Az*.2),Mix(L.Low,L.Mid,bLong?.75+D.In(0.,.25):.35));
        if(!bPlain)
        {
            const double A2=An+Turn*.5/Cnt;
            const FV R2=L.Ax*(Cs(A2)*L.Rx)+L.Ay*(Sn(A2)*L.Ry);
            const FV P2=L.C+Off*.5+R2*(.68+D.Pm(.12))+L.Az*(L.Rz*(.62+D.Pm(.14)));
            Up[K]=M.Vert(P2,Nrm(P2,(L.Ax*Cs(A2)+L.Ay*Sn(A2))*.7+L.Az*.7),Mix(L.Mid,L.High,D.In(.35,.85)));
        }
        else Up[K]=Top;
    }
    for(int32 K=0;K<Cnt;++K)
    {
        const int32 K1=(K+1)%Cnt;
        const FV O1=(M.P[Rim[K]]+M.P[Rim[K1]])*.5-L.C;
        if(bPlain)M.Tri(Top,Rim[K],Rim[K1],O1+L.Az*L.Rz);
        else
        {
            M.Tri(Top,Up[K],Up[K1],O1*.5+L.Az*L.Rz);
            M.Tri(Up[K],Rim[K],Rim[K1],O1+L.Az*(L.Rz*.5));
            M.Tri(Up[K],Rim[K1],Up[K1],O1+L.Az*(L.Rz*.5));
        }
        M.Tri(Bot,Rim[K1],Rim[K],O1-L.Az*L.Rz);
    }
}

// Tapered limb through a list of joints.
inline void Limb(FFloraMesh& M,const FV* Pts,int32 Num,double R0,double R1,const FC& C0,const FC& C1,int32 Sides)
{
    if(Num<2)return;
    const int32 Base=M.P.Num();
    FV T0=(Pts[1]-Pts[0]).GetSafeNormal();
    if(T0.IsNearlyZero())return;
    FV A=AnyPerp(T0);
    for(int32 J=0;J<Num;++J)
    {
        FV T=(Pts[J+1<Num?J+1:J]-Pts[J>0?J-1:J]).GetSafeNormal();
        if(T.IsNearlyZero())T=T0;
        A=(A-T*(A|T)).GetSafeNormal();
        if(A.IsNearlyZero())A=AnyPerp(T);
        const FV B=(T^A).GetSafeNormal();
        const double S=double(J)/(Num-1);
        const double Rad=J==Num-1?R1*.5:Lerp(R0,R1,S);
        for(int32 K=0;K<Sides;++K)
        {
            const double An=Turn*K/Sides+.4;
            const FV D=A*Cs(An)+B*Sn(An);
            M.Vert(Pts[J]+D*Rad,D+Zup(.3),Mul(Mix(C0,C1,S),.8+.3*S));
        }
    }
    for(int32 J=0;J+1<Num;++J)for(int32 K=0;K<Sides;++K)
    {
        const int32 A0=Base+J*Sides+K,B0=Base+J*Sides+(K+1)%Sides;
        const FV Mid=(Pts[J]+Pts[J+1])*.5;
        M.Quad(A0,B0,B0+Sides,A0+Sides,(M.P[A0]+M.P[B0+Sides])*.5-Mid);
    }
}

// A three-sided pointed spray: leaf, needle bunch, petal or thorn.
inline void Spray(FFloraMesh& M,const FV& Root,const FV& Tip,double Rad,const FC& C0,const FC& C1,double Twist=0.,double Flat=1.)
{
    const FV Ax=Tip-Root;
    const FV T=Ax.GetSafeNormal();
    if(T.IsNearlyZero())return;
    const FV A=AnyPerp(T),B=(T^A).GetSafeNormal();
    const FV Belly=Root+Ax*.38;
    const int32 I0=M.Vert(Tip,T+Zup(.6),C1);
    const int32 I1=M.Vert(Root,T*-.5+Zup(.3),C0);
    int32 Ids[3];
    for(int32 K=0;K<3;++K)
    {
        const double An=Twist+Turn/3.*K;
        const FV D=A*Cs(An)+B*(Sn(An)*Flat);
        Ids[K]=M.Vert(Belly+D*Rad,D+Zup(.55)+T*.2,Mix(C0,C1,.5));
    }
    for(int32 K=0;K<3;++K)
    {
        const int32 P=Ids[K],Q=Ids[(K+1)%3];
        const FV O=(M.P[P]+M.P[Q])*.5-Belly;
        M.Tri(P,Q,I0,O);
        M.Tri(Q,P,I1,O);
    }
}

// A curving blade, three-sided so it reads from every quarter.
inline void Blade(FFloraMesh& M,const FV& Root,const FV& Ctrl,const FV& Tip,double Rad,const FC& C0,const FC& C1,int32 Segs,double Twist=0.)
{
    const FV T=(Tip-Root).GetSafeNormal();
    if(T.IsNearlyZero())return;
    const FV A=AnyPerp(T),B=(T^A).GetSafeNormal();
    const int32 Base=M.P.Num();
    FV Ds[3];
    for(int32 K=0;K<3;++K){const double An=Twist+Turn/3.*K;Ds[K]=A*Cs(An)+B*Sn(An);}
    for(int32 J=0;J<Segs;++J)
    {
        const double S=double(J)/Segs;
        const FV P=Bez(Root,Ctrl,Tip,S);
        const double R=Rad*(J==0?.8:1.-.6*S);
        for(int32 K=0;K<3;++K)M.Vert(P+Ds[K]*R,Ds[K]+Zup(.6),Mix(C0,C1,S));
    }
    const int32 End=M.Vert(Tip,T+Zup(.6),C1);
    for(int32 J=0;J<Segs;++J)for(int32 K=0;K<3;++K)
    {
        const int32 P=Base+J*3+K,Q=Base+J*3+(K+1)%3;
        const FV O=Ds[K]+Ds[(K+1)%3];
        if(J+1<Segs)M.Quad(P,Q,Q+3,P+3,O);
        else M.Tri(P,Q,End,O);
    }
}

// A faceted crystal: prism below, point above, each face its own value.
inline void Shard(FFloraMesh& M,const FV& Root,const FV& Tip,double Rad,const FC& C0,const FC& C1,const FC& C2,int32 Sides,double Twist,bool bFar)
{
    const FV Ax=Tip-Root;
    const FV T=Ax.GetSafeNormal();
    if(T.IsNearlyZero())return;
    const FV A=AnyPerp(T),B=(T^A).GetSafeNormal();
    FV Lo[6],Hi[6],Ds[6];
    const int32 N=Sides>6?6:Sides;
    for(int32 K=0;K<N;++K)
    {
        const double An=Twist+Turn*K/N;
        Ds[K]=A*Cs(An)+B*Sn(An);
        Lo[K]=Root+Ds[K]*(Rad*(bFar?1.:.7));
        Hi[K]=Root+Ax*.68+Ds[K]*Rad;
    }
    for(int32 K=0;K<N;++K)
    {
        const int32 K1=(K+1)%N;
        const FV O=Ds[K]+Ds[K1];
        const double V=(K%3==0)?1.15:((K%3==1)?.85:.65);
        const FC Mid=Mul(C1,V),Foot=Mul(C0,V),Head=Mul(C2,Mn(V,1.05));
        if(bFar){M.Facet(Lo[K],Lo[K1],Tip,O,Foot,Mul(C1,V*.9),Head,.25);continue;}
        M.Facet(Lo[K],Lo[K1],Hi[K1],O,Foot,Foot,Mid,.2);
        M.Facet(Lo[K],Hi[K1],Hi[K],O,Foot,Mid,Mid,.2);
        M.Facet(Hi[K],Hi[K1],Tip,O+T*.5,Mid,Mid,Head,.3);
    }
}

// ------------------------------------------------------------ builder
struct FBush
{
    FFloraMesh& M;
    const FRootFrame& F;
    FLook L;
    FDice Dice;   // the build of the plant, the same at both distances
    FDice Fine;   // close detail only
    FV Heart=FV::ZeroVector;

    FBush(FFloraMesh& InM,const FRootFrame& InF,int32 Region):M(InM),F(InF),L(LookOf(Region)),Dice(InF.Seed),Fine(InF.Seed^0xa511e9b3U)
    {
        Heart=F.World(0.,0.,.8);
        const double J=Dice.In(.94,1.08);
        L.Mid=Mul(Mix(L.Mid,L.Tip,.2*F.Hue),J);
        L.Tip=Mul(L.Tip,J);
    }
    bool Coarse() const {return F.bFar;}
    bool Lead() const {return F.Rank==0;}
    double R(double A,double B){return Dice.In(A,B);}
    double Q(double A,double B){return Fine.In(A,B);}
    double S(double X) const {return X*F.Size;}
    // A point kept at least Gap clear of the wall.
    FV At(double X,double Y,double Z,double Gap=.2) const {return F.World(Mx(X,F.Wall(Z)+Gap),Y,Z);}
    FV Foot(double X=0.,double Y=0.) const {return F.World(X,Y,-.25);}

    FClump Mass(const FV& C,double Rx,double Ry,double Rz,double Yaw=0.)
    {
        FClump O;
        O.C=C;
        const double Cw=Cs(Yaw),Sw=Sn(Yaw);
        O.Ax=F.Out*Cw+F.Side*Sw; O.Ay=F.Side*Cw-F.Out*Sw; O.Az=Zup();
        const double G=F.bFar?1.12:1.;
        O.Rx=S(Rx)*G; O.Ry=S(Ry)*G; O.Rz=S(Rz)*G;
        O.Seed=Stir(uint32(Dice.Next()*16777215.));
        O.Lobes=F.bFar?6:(Lead()?10:8);
        O.bFull=true;
        O.Low=L.Deep; O.Mid=L.Mid; O.High=L.Tip;
        return O;
    }
    void Put(const FClump& O){Clump(M,O,Heart,F.bFar);}
    void Stem(const FV& A,const FV& Cn,const FV& B,double R0,double R1)
    {
        if(F.bFar)
        {
            if(R0<.07)return;
            const FV Pts[2]={A,B};
            Limb(M,Pts,2,S(Mx(R0,.1))*1.5,S(R1)*1.8,L.Bark,L.Bark,3);
            return;
        }
        if(R0<.1)
        {
            const FV Pts[3]={A,Bez(A,Cn,B,.5),B};
            Limb(M,Pts,3,S(R0),S(R1),Mul(L.Bark,.8),Mul(L.Bark,1.15),3);
            return;
        }
        const FV Pts[4]={A,Bez(A,Cn,B,.36),Bez(A,Cn,B,.7),B};
        Limb(M,Pts,4,S(R0),S(R1),Mul(L.Bark,.8),Mul(L.Bark,1.15),4);
    }
    // Leaf sprays breaking the rim of a mass. The first few survive afar.
    void Fringe(const FClump& O,int32 N,double Len,double Wid,const FC& A,const FC& B,double Lift=.3,int32 Keep=0)
    {
        FDice D(O.Seed^0x3c6ef372U);
        const int32 Cnt=F.bFar?Keep:N;
        const double Spin=D.In(0.,Turn);
        for(int32 K=0;K<Cnt;++K)
        {
            // Favour the open side, away from the wall.
            double An=Spin+Turn*(K+D.Pm(.3))/Cnt;
            FV Rad=(O.Ax*Cs(An)+O.Ay*Sn(An)).GetSafeNormal();
            if((Rad|F.Out)<-.5)Rad=(Rad-F.Out*(1.6*(Rad|F.Out))).GetSafeNormal();
            const double El=D.In(-.1,.7);
            const FV Edge=O.C+(O.Ax*(Cs(An)*O.Rx)+O.Ay*(Sn(An)*O.Ry))*.6;
            FV P0=Edge+O.Az*(O.Rz*El*.8);
            if(((Edge-O.C)|F.Out)<-.5*O.Rx)P0=O.C+Rad*(O.Rx*.6)+O.Az*(O.Rz*El*.8);
            const FV Dir=(Rad+Zup(Lift+El*.6+D.Pm(.25))).GetSafeNormal();
            const double G=F.bFar?1.5:1.;
            const double Ln=S(Len)*D.In(.75,1.3)*(F.bFar?1.25:1.);
            An=D.In(0.,3.);
            Spray(M,P0,P0+Dir*Ln,S(Wid)*G*D.In(.8,1.2),A,B,An,.6);
        }
    }
    // A tussock of arching blades.
    void Tussock(const FV& C,int32 N,double Len,double Wid,double Spread,const FC& A,const FC& B,uint32 Seed)
    {
        FDice D(Seed);
        const int32 Cnt=F.bFar?(N+2)/3:N;
        for(int32 K=0;K<Cnt;++K)
        {
            const double An=Turn*(K+D.Pm(.35))/Cnt;
            FV Rad=F.Out*(Cs(An)*.7+.25)+F.Side*Sn(An);
            Rad=Rad.GetSafeNormal();
            const double Ln=S(Len)*D.In(.65,1.25);
            const double Sp=Spread*D.In(.5,1.2);
            const FV R0=C+Rad*(Ln*.08)-Zup(Ln*.08);
            const FV Cn=C+Rad*(Ln*Sp*.35)+Zup(Ln*.75);
            const FV Tp=C+Rad*(Ln*Sp)+Zup(Ln*(1.-.45*Sp));
            Blade(M,R0,Cn,Tp,S(Wid)*(F.bFar?2.1:1.),A,Mix(B,A,D.In(0.,.3)),F.bFar?1:2,D.In(0.,3.));
        }
    }
};

// ------------------------------------------------------------ species
// Wild tea: upright crooked stems carrying fresh green clusters in tiers,
// with vines trailing from the lip down the wall.
inline void Vines(FBush& B,int32 N,double Len,const FC& A,const FC& Z)
{
    const FRootFrame& F=B.F;
    for(int32 K=0;K<N;++K)
    {
        const double Y=(N>1?(K/double(N-1)-.5):0.)*F.Girth*.8+B.Dice.Pm(.15);
        const double Drop=Mx(Len*B.R(.6,1.15),1.5);
        const double Drift=B.Dice.Pm(.4);
        const uint32 Sd=uint32(B.Dice.Next()*1.e6);
        if(F.bFar && K==1 && N>2)continue;
        // Over the lip, down past the belly of the perch, then back to the wall.
        const double Edge=F.Lip+.22;
        const double Zm=Lerp(-.75,-Drop,.5);
        const FV Pts[5]={
            F.World(F.Lip*.2,Y,.02),
            F.World(Edge,Y+Drift*.15,-.12),
            F.World(Mx(Edge*.9,F.Wall(-.75)+.4),Y+Drift*.4,-.75),
            F.World(Mx(Lerp(Edge*.8,F.Wall(Zm)+.35,.6),F.Wall(Zm)+.35),Y+Drift*.75,Zm),
            F.World(F.Wall(-Drop)+.3,Y+Drift,-Drop)};
        if(F.bFar)
        {
            const FV Few[4]={Pts[1],Pts[2],Pts[3],Pts[4]};
            Limb(B.M,Few,4,B.S(.16),B.S(.08),Mix(A,Z,.4),A,3);
            continue;
        }
        Limb(B.M,Pts,5,B.S(.05),B.S(.035),Mul(A,.8),A,3);
        FDice D(Sd);
        const int32 Leaves=7;
        for(int32 J=0;J<Leaves;++J)
        {
            const double T=.18+.82*(J+D.In(0.,.6))/Leaves;
            const double Fj=Mn(T,1.)*4.;
            const int32 I0=Fj>=3.?3:int32(Fj);
            const FV P=Pts[I0]+(Pts[I0+1]-Pts[I0])*(Fj-I0);
            const double Sg=(J&1)?1.:-1.;
            const double Sz=1.15-.5*T;
            const FV Dir=F.Dir(.45,Sg*.8,-.75).GetSafeNormal();
            Spray(B.M,P-Dir*B.S(.05),P+Dir*B.S(.46*Sz),B.S(.17*Sz),A,Mix(A,Z,.5+.5*D.Next()),D.In(0.,3.),.55);
        }
    }
}

inline void Tea(FBush& B)
{
    const FRootFrame& F=B.F;
    const double Tall=B.R(2.3,2.9),Lean=B.Dice.Pm(.35)+.2*F.Wind;
    B.Heart=B.At(0.,Lean*.5,Tall*.45);
    const FV Fork=B.At(.1,Lean*.4,Tall*.36);
    B.Stem(B.Foot(),B.At(.3,-Lean*.5,Tall*.15),Fork,.15,.10);
    // Crown, two shoulders at unlike heights, and a low skirt.
    struct FTier { double X,Y,Z,R; };
    const double W=F.Wind;
    const FTier Tiers[5]={
        {.05,Lean,Tall*.92,.78},
        {.15,Lean+W*.95,Tall*.68,.66},
        {.05,Lean-W*.85,Tall*.56,.60},
        {.55,Lean+W*.15,Tall*.50,.52},
        {.35,-W*1.05+Lean*.3,Tall*.27,.46}};
    const int32 N=B.Lead()?5:4;
    for(int32 K=0;K<N;++K)
    {
        const FTier& T=Tiers[K];
        const double Rr=T.R*B.R(.88,1.12);
        const FV C=B.At(T.X+B.Dice.Pm(.1),T.Y+B.Dice.Pm(.15),T.Z+B.Dice.Pm(.12),Rr*.6);
        if(K<4)B.Stem(Fork,(Fork+C)*.5-Zup(B.S(.12)),C,K==0?.10:.07,.04);
        FClump O=B.Mass(C,Rr*.85,Rr*1.1,Rr*.78,B.R(0.,3.));
        const double Hi=T.Z/Tall;
        O.Low=Mix(B.L.Deep,B.L.Mid,.3*Hi);
        O.Mid=Mix(B.L.Mid,B.L.Deep,.5*(1.-Hi));
        O.High=Mix(B.L.Mid,Mix(B.L.Tip,B.L.Accent,.4*F.Hue),.35+.65*Hi);
        O.Jag=.38; O.Droop=.3;
        B.Put(O);
        B.Fringe(O,B.Lead()?5:3,.5,.17,O.Mid,O.High,.35,K<3 && B.Lead()?2:0);
        if(!F.bFar && K<2)
        {
            // New growth standing off the top.
            for(int32 J=0;J<3;++J)
            {
                const FV P0=C+Zup(O.Rz*.6)+F.Dir(B.Q(-.2,.3),B.Q(-.4,.4),0.)*F.Size;
                Spray(B.M,P0,P0+F.Dir(.2,B.Q(-.5,.5),1.).GetSafeNormal()*B.S(B.Q(.35,.55)),B.S(.12),B.L.Tip,B.L.Accent,J*2.,.6);
            }
        }
    }
    Vines(B,B.Lead()?3:2,B.Lead()?2.6:1.7,Mix(B.L.Deep,B.L.Mid,.6),B.L.Tip);
}

// Dwarf mountain pine, combed by the wind: a leaning trunk, boughs streaming
// to leeward in flattening tiers, snow along their backs.
inline void Pine(FBush& B)
{
    const FRootFrame& F=B.F;
    const double W=F.Wind,Tall=B.R(2.1,2.7),Sweep=B.R(.9,1.4)*W;
    B.Heart=B.At(0.,Sweep*.5,Tall*.4);
    const FV A=B.Foot(),Cn=B.At(.45,-.25*W,Tall*.45),Top=B.At(.25,Sweep,Tall*.95,.4);
    B.Stem(A,Cn,Top,.17,.06);
    const int32 N=B.Lead()?5:4;
    for(int32 K=0;K<N;++K)
    {
        const double T=K/double(N-1);              // 0 low .. 1 top
        const FV From=Bez(A,Cn,Top,.3+.68*T);
        const bool bBack=K==1;
        const double Reach=(bBack?-.55:Lerp(1.55,.45,T))*B.R(.85,1.15)*W;
        const double Outw=B.R(.1,.5)*(K%2?1.:.4);
        const FV C=From+(F.Out*Outw+F.Side*(Reach*.62)+Zup(.12-.1*(1.-T)))*F.Size;
        const double Len=.5+Ab(Reach)*.48,Rz=Lerp(.30,.36,T)*B.R(.9,1.15);
        if(K<N-1)B.Stem(From,(From+C)*.5-Zup(B.S(.15)),C+F.Side*(Reach*.3*F.Size),.08,.03);
        FClump O=B.Mass(C,.55+.15*(1.-T),Len,Rz,B.Dice.Pm(.25));
        // Pads lift toward their leeward tips.
        O.Ay=(F.Side+Zup(.16*W)).GetSafeNormal();
        O.Az=(O.Ax^O.Ay).GetSafeNormal();
        if(O.Az.Z<0.)O.Az=O.Az*-1.;
        O.Jag=.45; O.Droop=.55; O.Under=.6;
        O.Mid=Mix(B.L.Deep,B.L.Mid,.55+.45*T);
        O.High=Mix(B.L.Mid,B.L.Tip,.4+.6*T);
        B.Put(O);
        // Snow lying on the windward half of the pad.
        const bool bSnow=B.Dice.Odds(.8);
        if(bSnow && K!=1)
        {
            FClump Sn1=O;
            Sn1.C=C+O.Az*(O.Rz*.62)-F.Side*(W*O.Ry*.15);
            Sn1.Rx*=.72; Sn1.Ry*=.7; Sn1.Rz*=.5; Sn1.Under=.3; Sn1.Jag=.35; Sn1.Lobes=F.bFar?6:8;
            Sn1.Low=B.L.Accent2; Sn1.Mid=Mix(B.L.Accent2,B.L.Accent,.6); Sn1.High=B.L.Accent;
            Sn1.Seed^=0x55u; Sn1.bFull=false;
            B.Put(Sn1);
        }
        // Needles streaming off the tip.
        FDice D(O.Seed);
        const int32 Nn=F.bFar?2:5;
        const double Way=bBack?-W:W;
        for(int32 J=0;J<Nn;++J)
        {
            const double Sp=(J/double(Nn-1)-.5);
            const FV P0=C+F.Side*(Way*O.Ry*.55)+F.Out*(Sp*O.Rx*1.1);
            const FV Dir=(F.Side*Way+F.Out*(Sp*.9+.15)+Zup(D.In(-.25,.2))).GetSafeNormal();
            Spray(B.M,P0,P0+Dir*B.S(D.In(.45,.75)),B.S(F.bFar?.2:.14),O.Mid,O.High,D.In(0.,3.),.6);
        }
    }
    // Leader.
    Spray(B.M,Top-Zup(B.S(.2)),Top+(F.Side*(.35*W)+Zup(.6))*F.Size,B.S(.2),B.L.Mid,B.L.Tip,.5);
}

// A head of blossom: a bright lobed knot with petals standing off it.
inline void Posy(FBush& B,const FV& C,double Rr,const FC& Pet,const FC& Pale)
{
    FClump O=B.Mass(C,Rr,Rr*1.1,Rr*.85,B.R(0.,3.));
    O.Low=Mul(Mix(Pet,B.L.Deep,.12),.8); O.Mid=Pet; O.High=Pale;
    O.Jag=.5; O.Droop=.15; O.Under=.7; O.Lobes=B.Coarse()?6:8;
    B.Put(O);
    if(!B.Coarse())B.Fringe(O,3,Rr*.95,Rr*.42,Pet,Pale,.5);
}

// Wild azalea: an open, branching shrub hung with heads of blossom over a
// skirt of leaves.
inline void Azalea(FBush& B)
{
    const FRootFrame& F=B.F;
    const double Tall=B.R(2.0,2.5);
    B.Heart=B.At(0.,0.,Tall*.35);
    const FC Pet=Mix(B.L.Accent,Ink(0xFF5A6E),.6*F.Hue),Pale=Mix(B.L.Accent2,Ink(0xFFE4EC),.5*F.Hue);
    // Leafy skirt.
    for(int32 K=0;K<3;++K)
    {
        const double Y=(K-1)*.8+B.Dice.Pm(.15);
        const FV C=B.At(K==1?.45:.1,Y,(K==1?.5:.7)+B.Dice.Pm(.1),.4);
        FClump O=B.Mass(C,.55,.68,.45,B.R(0.,3.));
        O.Jag=.4; O.High=Mix(B.L.Mid,B.L.Tip,.6);
        if(F.bFar && K==1)continue;
        B.Put(O);
        B.Fringe(O,4,.45,.15,B.L.Mid,B.L.Tip,.3);
    }
    const int32 N=B.Lead()?6:4;
    for(int32 K=0;K<N;++K)
    {
        const double T=(K+.5)/N*2.-1.;
        const int32 Alt=K%2;
        const double Y=T*1.35+B.Dice.Pm(.2)+.15*F.Wind;
        const double Z=Tall*(1.-.38*Ab(T))*(Alt?.78:1.)*B.R(.92,1.08);
        const double X=(Alt?.6:.05)+B.Dice.Pm(.2);
        const FV C=B.At(X,Y,Z,.45);
        const double Rr=B.R(.36,.48)*(K==N/2?1.2:1.);
        B.Stem(B.Foot(0.,Y*.15),B.At(X*.6,Y*.4,Z*.55),C,K%2?.06:.08,.03);
        Posy(B,C,Rr,Mix(Pet,Pale,B.R(0.,.35)),Pale);
        if(!F.bFar && (K&1)==0)
        {
            // A lesser head on a side twig; drawn aside so both distances agree.
            const FV C2=C+F.Dir(.25,(T<0.?-1.:1.)*.5,-.35)*F.Size;
            const uint32 Held=B.Dice.S;
            B.Dice.S=Stir(Held^0x2545f491U);
            Posy(B,C2,Rr*.6,Pet,Pale);
            B.Dice.S=Held;
        }
    }
}

// Amur maple: a vase of pale stems under layered crowns, crimson below and
// amber where the light falls. Each tree keeps its own cast.
inline void Maple(FBush& B)
{
    const FRootFrame& F=B.F;
    const double Tall=B.R(2.5,3.1);
    B.Heart=B.At(.1,0.,Tall*.5);
    const double Cast=F.Hue;
    const FC Low=Mix(B.L.Deep,Ink(0xB85A14),Cast*.8),Mid=Mix(B.L.Mid,B.L.Accent,Cast*.75),High=Mix(B.L.Tip,B.L.Accent2,Cast*.8);
    struct FTier { double X,Y,Z,R; };
    const double W=F.Wind;
    const FTier Tiers[5]={
        {.1,.25*W,1.,.85},
        {.2,1.15*W,.76,.74},
        {.0,-1.05*W,.66,.70},
        {.7,-.1*W,.56,.58},
        {.4,.95*W,.40,.48}};
    const int32 N=B.Lead()?5:4;
    for(int32 K=0;K<N;++K)
    {
        const FTier& T=Tiers[K];
        const double Rr=T.R*B.R(.9,1.12);
        const FV C=B.At(T.X,T.Y+B.Dice.Pm(.15),Tall*T.Z+B.Dice.Pm(.1),Rr*.6);
        if(K<4)B.Stem(B.Foot(0.,T.Y*.12),B.At(T.X*.8+.1,T.Y*.35,Tall*T.Z*.5),C,K<3?.10:.07,.035);
        else B.Stem(B.At(.1,T.Y*.3,Tall*.25),B.At(.3,T.Y*.7,Tall*.3),C,.05,.03);
        FClump O=B.Mass(C,Rr*.9,Rr*1.15,Rr*.62,B.R(-.5,.5));
        O.Low=Low; O.Mid=Mix(Low,Mid,.55+.45*T.Z); O.High=Mix(Mid,High,.3+.7*T.Z*T.Z);
        O.Jag=.5; O.Droop=.5; O.Under=.5;
        B.Put(O);
        B.Fringe(O,B.Lead()?6:4,.55,.2,O.Mid,O.High,.05,B.Lead() && K<3?2:1);
    }
}

// Sagebrush: a wrung silver trunk under an upright fan of soft sage plumes,
// with straw-gold seed spikes and dry grass at its foot.
inline void Sage(FBush& B)
{
    const FRootFrame& F=B.F;
    const double Tall=B.R(1.9,2.4);
    B.Heart=B.At(0.,0.,Tall*.35);
    const FV Knee=B.At(.15,.3*F.Wind,Tall*.3);
    B.Stem(B.Foot(),B.At(.35,-.35*F.Wind,Tall*.12),Knee,.17,.12);
    const int32 N=B.Lead()?5:4;
    for(int32 K=0;K<N;++K)
    {
        const double T=(K/double(N-1))*2.-1.;
        const double Y=T*1.15+.25*F.Wind+B.Dice.Pm(.15);
        const double Z=Tall*(1.-.35*Ab(T))*B.R(.85,1.05);
        const double X=((K&1)?.5:.0)+B.Dice.Pm(.15);
        const FV C=B.At(X,Y,Z*.82,.4);
        B.Stem(Knee,(Knee+C)*.5+F.Side*(B.S(.15)*T),C,.08,.03);
        const double Rr=B.R(.42,.55);
        FClump O=B.Mass(C,Rr*.9,Rr,Rr*1.15,B.R(0.,3.));
        O.Jag=.45; O.Under=.8; O.Droop=.1;
        O.High=Mix(B.L.Mid,B.L.Tip,1.-.5*Ab(T));
        B.Put(O);
        // Upright plumes.
        FDice D(O.Seed^77u);
        const int32 Np=F.bFar?2:5;
        for(int32 J=0;J<Np;++J)
        {
            const double An=Turn*J/Np+D.In(0.,1.);
            const FV Rad=F.Out*(Cs(An)*.6+.2)+F.Side*Sn(An);
            const FV P0=C+Rad*(O.Rx*.5)+Zup(O.Rz*.3);
            const bool bSeed=(J==1) || (F.bFar && J==0 && K==N/2);
            const FV Dir=(Rad*.55+Zup(1.)).GetSafeNormal();
            Spray(B.M,P0,P0+Dir*B.S(D.In(.55,.85)*(bSeed?1.25:1.)),B.S((bSeed?.09:.15)*(F.bFar?1.6:1.)),
                  bSeed?B.L.Mid:O.Mid,bSeed?B.L.Accent:B.L.Tip,An);
        }
    }
    B.Tussock(F.World(0.,-F.Wind*F.Girth*.45,-.08),9,.95,.07,.7,Mul(B.L.Mantle,.7),B.L.Accent2,F.Seed+11u);
    if(B.Lead())B.Tussock(F.World(.05,F.Wind*F.Girth*.5,-.1),7,.7,.07,.7,Mul(B.L.Mantle,.7),B.L.Accent,F.Seed+12u);
}

// Gorse: a stand of spiny upright spires, the tallest in the middle, gilded
// over their upper halves.
inline void Gorse(FBush& B)
{
    const FRootFrame& F=B.F;
    const double Tall=B.R(2.0,2.5);
    B.Heart=B.At(0.,0.,Tall*.3);
    const int32 N=B.Lead()?5:4;
    for(int32 K=0;K<N;++K)
    {
        // Tallest first, then alternating outward.
        const int32 Ring=(K+1)/2;
        const double Sg=(K&1)?1.:-1.;
        const double Y=Sg*Ring*.58*F.Wind+B.Dice.Pm(.1);
        const double X=(K&1)?.35:-.05+.1*Ring;
        const double H=Tall*(1.-.24*Ring)*B.R(.9,1.08);
        const double Rr=.5-.05*Ring;
        const FV Base=B.At(X*.5,Y*.6,0.);
        const FV C=B.At(X,Y,H*.48,Rr*.7);
        const FV Tip=B.At(X+.1,Y*1.2+.15*F.Wind,H,.3);
        B.Stem(B.Foot(0.,Y*.3),Base+Zup(B.S(.2)),C,.08,.04);
        FClump O=B.Mass(C,Rr,Rr*1.05,H*.36,B.R(0.,3.));
        O.Az=((Tip-Base).GetSafeNormal()+Zup()).GetSafeNormal();
        O.Ax=(F.Out-O.Az*(F.Out|O.Az)).GetSafeNormal();
        O.Ay=(O.Az^O.Ax).GetSafeNormal();
        O.Jag=.42; O.Under=.75; O.Droop=.25;
        O.High=Mix(B.L.Tip,B.L.Accent,F.bFar?.55:.2);
        B.Put(O);
        Spray(B.M,C+Zup(O.Rz*.4),Tip+Zup(B.S(.25)),B.S(Rr*.5),B.L.Mid,Mix(B.L.Tip,B.L.Accent,.5),K*1.);
        // Flower clusters on the sunny upper side.
        FDice D(O.Seed^991u);
        const int32 Nf=F.bFar?1:(K==0?4:3);
        for(int32 J=0;J<Nf;++J)
        {
            const double An=D.Pm(1.5);
            const FV Rad=(F.Out*Cs(An)+F.Side*Sn(An)).GetSafeNormal();
            const double Hgt=D.In(.15,.85);
            const FV P=C+Rad*(O.Rx*(F.bFar?.45:.8)*(1.-.4*Hgt))+O.Az*(O.Rz*Hgt);
            const double Fr=(F.bFar?.36:.2+.08*D.Next())*(1.-.1*Ring);
            FClump G=O;
            G.C=P; G.Rx=G.Ry=B.S(Fr); G.Rz=B.S(Fr*1.15); G.Lobes=6; G.Jag=.5; G.Under=.7;
            G.Low=Mul(B.L.Accent,.75); G.Mid=B.L.Accent; G.High=B.L.Accent2; G.Seed=O.Seed+uint32(J)*31u; G.bFull=false;
            Clump(B.M,G,B.Heart,true);
        }
        B.Fringe(O,4,.45,.1,B.L.Deep,B.L.Tip,.6);
    }
    B.Tussock(F.World(.05,F.Wind*F.Girth*.5,-.1),8,.8,.07,.75,B.L.Deep,Mix(B.L.Tip,B.L.Accent,.4),F.Seed+21u);
}

// Crystal bloom of the salt flats: a rosette of turquoise blades around a
// few tall spires, some tipped with the rose of the evening lake.
inline void Crystal(FBush& B)
{
    const FRootFrame& F=B.F;
    const double Tall=B.R(2.3,3.0);
    const FC Mid=Mix(B.L.Mid,Ink(0x30B8F0),.5*F.Hue),Deep=B.L.Deep,Tip=B.L.Tip;
    const int32 Sides=5;
    // Spires.
    const int32 Ns=B.Lead()?4:3;
    for(int32 K=0;K<Ns;++K)
    {
        const double An=K*2.4+B.R(0.,.6);
        const double Splay=K==0?.12:B.R(.3,.5);
        const double H=Tall*(K==0?1.:B.R(.55,.8));
        const FV Rad=F.Out*(Cs(An)*.6+.25)+F.Side*Sn(An);
        const FV R0=F.World(0.,0.,-.2)+Rad*B.S(K==0?0.:.25);
        const FV Dir=(Zup()+Rad*Splay+F.Side*(.1*F.Wind)).GetSafeNormal();
        const FC Head=(K==1 || (K==3 && F.Hue>.4))?B.L.Accent:B.L.Accent2;
        Shard(B.M,R0,R0+Dir*B.S(H),B.S((K==0?.3:.23)*(F.bFar?1.3:1.)),Deep,Mid,Mix(Tip,Head,.7),F.bFar?4:Sides,An,F.bFar && K>0);
        if(K<2)
        {
            // A whorl of glassy petals opens below the point.
            const FV Hub=R0+Dir*B.S(H*.62);
            const int32 Np=F.bFar?3:5;
            for(int32 J=0;J<Np;++J)
            {
                const double A2=An+Turn*J/Np;
                const FV Pet=(Dir*.8+(F.Out*Cs(A2)+F.Side*Sn(A2))*.9).GetSafeNormal();
                Shard(B.M,Hub,Hub+Pet*B.S(K==0?.75:.55),B.S(F.bFar?.17:.12),Mid,K==0?Tip:Mix(Tip,B.L.Accent,.6),K==0?B.L.Accent2:B.L.Accent,3,A2,true);
            }
        }
    }
    // Outer blades, fanning wider and lower.
    const int32 Nb=B.Lead()?9:7;
    FDice D(F.Seed^0x77u);
    for(int32 K=0;K<Nb;++K)
    {
        const double An=Lerp(-2.1,2.1,(K+D.In(.2,.8))/Nb);
        const FV Rad=F.Out*(Cs(An)*.75)+F.Side*Sn(An);
        const double H=D.In(.9,1.6)*(K&1?.8:1.1);
        const FV R0=F.World(0.,0.,-.1)+Rad*B.S(.3);
        const FV Dir=(Zup(.9)+Rad*D.In(.6,1.)).GetSafeNormal();
        const FC Body=Mix(Mid,Tip,D.In(0.,.4));
        if(F.bFar && (K&1))continue;
        Shard(B.M,R0,R0+Dir*B.S(H),B.S(F.bFar?.24:.17),Deep,Body,(K%4==2)?B.L.Accent:Tip,F.bFar?3:4,An,true);
    }
    if(!F.bFar)
    {
        // Buds on slender curved stalks.
        for(int32 K=0;K<(B.Lead()?3:1);++K)
        {
            const double Y=(K-1)*1.1+.3*F.Wind;
            const FV R0=B.Foot(.1,Y*.2),Cn=B.At(.3,Y*.8,Tall*.75),E=B.At(.6,Y*1.25,Tall*B.Q(.6,.8),.5);
            Blade(B.M,R0,Cn,E,B.S(.05),Deep,Mid,3);
            Shard(B.M,E+Zup(B.S(.12)),E+(F.Out*.15-Zup(.45))*F.Size,B.S(.13),Mid,B.L.Accent,B.L.Accent2,4,K,false);
        }
    }
}

// Bog myrtle: copper and bronze clusters on dark stems over olive sedge,
// with bulrushes standing above.
inline void Myrtle(FBush& B)
{
    const FRootFrame& F=B.F;
    const double Tall=B.R(1.8,2.3);
    B.Heart=B.At(0.,0.,Tall*.35);
    const double W=F.Wind;
    struct FTier { double X,Y,Z,R; };
    const FTier Tiers[4]={{.1,-.3*W,.85,.68},{.25,.75*W,.62,.6},{.2,-1.1*W,.45,.5},{.65,.05,.42,.48}};
    const int32 N=B.Lead()?4:3;
    const FC Mid=Mix(B.L.Mid,Ink(0xD8502A),.5*F.Hue);
    for(int32 K=0;K<N;++K)
    {
        const FTier& T=Tiers[K];
        const FV C=B.At(T.X,T.Y+B.Dice.Pm(.15),Tall*T.Z+B.Dice.Pm(.1),.45);
        B.Stem(B.Foot(0.,T.Y*.2),B.At(T.X,T.Y*.5,Tall*T.Z*.5),C,.08,.03);
        FClump O=B.Mass(C,T.R*.9,T.R*1.1,T.R*.85,B.R(0.,3.));
        O.Jag=.45; O.Droop=.3; O.Under=.65;
        if(K==3){O.Low=Mul(B.L.Accent,.45);O.Mid=Mul(B.L.Accent,.8);O.High=B.L.Accent2;}
        else {O.Mid=Mix(B.L.Deep,Mid,.5+.5*T.Z);O.High=Mix(Mid,B.L.Tip,.3+.7*T.Z);}
        B.Put(O);
        B.Fringe(O,5,.45,.15,O.Mid,O.High,.4,1);
    }
    // Rushes.
    const FV Bed=F.World(0.,W*F.Girth*.42,-.1);
    B.Tussock(Bed,9,1.5,.07,.45,Mul(B.L.Accent,.5),B.L.Accent2,F.Seed+31u);
    const int32 Nr=B.Lead()?4:2;
    for(int32 K=0;K<Nr;++K)
    {
        const FV R0=Bed+F.Dir(B.Dice.Pm(.2),B.Dice.Pm(.4),0.)*F.Size;
        const double H=Tall*B.R(.95,1.3);
        const FV E=R0+F.Dir(B.R(0.,.3),B.Dice.Pm(.35)+.2*W,H)*F.Size;
        if(F.bFar && K>1)continue;
        Blade(B.M,R0,(R0+E)*.5,E,B.S(F.bFar?.07:.035),Mul(B.L.Accent,.5),B.L.Accent,F.bFar?1:2);
        const FV Dn=(R0-E).GetSafeNormal();
        Spray(B.M,E+Dn*B.S(.5),E+Dn*B.S(.02),B.S(F.bFar?.13:.09),Ink(0x6A3A20),Ink(0x9A5A30),K*1.);
    }
    if(!F.bFar)Vines(B,1,1.3,Mul(B.L.Accent,.5),B.L.Accent);
}

// ------------------------------------------------------------ accents
// Small fry about the perches: tussocks, sprigs and splinters.
inline void Accent(FBush& B,int32 Region)
{
    const FRootFrame& F=B.F;
    const FV C=F.World(0.,0.,0.);
    B.Heart=C;
    const uint32 Sd=F.Seed;
    switch(Region)
    {
    case 6:
        for(int32 K=0;K<(F.bFar?2:4);++K)
        {
            const double An=K*1.9;
            const FV Dir=(Zup()+F.Out*(.3+.3*Cs(An))+F.Side*(.6*Sn(An))).GetSafeNormal();
            Shard(B.M,C-Zup(B.S(.15)),C+Dir*B.S(K==0?1.3:.8),B.S(.17),B.L.Deep,B.L.Mid,K==1?B.L.Accent:B.L.Tip,4,An,F.bFar || K>0);
        }
        return;
    case 1:
        B.Tussock(C,7,.9,.13,.9,B.L.Deep,B.L.Tip,Sd);
        if(!F.bFar)Spray(B.M,C+Zup(B.S(.35)),C+Zup(B.S(.75))+F.Side*B.S(.3*F.Wind),B.S(.2),B.L.Accent2,B.L.Accent,0.,.5);
        return;
    case 4:
        B.Tussock(C,9,1.2,.08,.7,Mul(B.L.Mantle,.7),B.L.Accent2,Sd);
        return;
    case 7:
        B.Tussock(C,9,1.5,.08,.5,Mul(B.L.Accent,.5),B.L.Accent2,Sd);
        return;
    default: break;
    }
    B.Tussock(C,8,1.05,.11,.85,B.L.Deep,Region==3?B.L.Accent:B.L.Tip,Sd);
    if(Region==2 || Region==5 || Region==3)
    {
        const int32 N=F.bFar?1:3;
        for(int32 K=0;K<N;++K)
        {
            const FV P=C+F.Dir(.15*K,(K-1)*.4,K==0?.95:.7)*F.Size;
            if(!F.bFar)Blade(B.M,C,(C+P)*.5,P,B.S(.04),B.L.Deep,B.L.Mid,1);
            FClump O=B.Mass(P,.26,.28,.22);
            O.Lobes=6; O.Jag=.5; O.Under=.7; O.bFull=false;
            O.Low=Mul(Region==3?B.L.Mid:B.L.Accent,.75); O.Mid=Region==3?B.L.Tip:B.L.Accent; O.High=B.L.Accent2;
            if(F.bFar){O.Rx*=1.5;O.Ry*=1.5;O.Rz*=1.5;}
            Clump(B.M,O,C,true);
        }
    }
}

inline void Grow(FFloraMesh& M,const FRootFrame& F,int32 Region)
{
    FBush B(M,F,Region);
    switch(Region)
    {
    case 0: Tea(B);break;
    case 1: Pine(B);break;
    case 2: Azalea(B);break;
    case 3: Maple(B);break;
    case 4: Sage(B);break;
    case 5: Gorse(B);break;
    case 6: Crystal(B);break;
    default: Myrtle(B);break;
    }
    // A fringe of growth along the lip ties root to stone.
    if(Region!=6 && Region!=4 && B.Lead() && !F.bFar)
    {
        const FC A=Region==1?B.L.Deep:(Region==3?Mul(B.L.Mantle,.8):B.L.Deep);
        const FC Z=Region==1?B.L.Mid:(Region==3?B.L.Accent:B.L.Tip);
        B.Tussock(F.World(F.Lip*.1,-F.Wind*F.Girth*.42,-.08),6,.6,.09,.9,A,Z,F.Seed+41u);
    }
}

inline void Sprout(FFloraMesh& M,const FRootFrame& F,int32 Region)
{
    FBush B(M,F,Region);
    Accent(B,Region);
}
}
}
}
#endif
