// Tea Terraces cliff tea. Included by NightScarpFlora.inl inside
// ShoalArt::Kit::Flora, after FBush.
//
// A wild tea tree is planned once in its own frame, in local units (X out
// from the wall, Y along it, Z up). The plan reads only the shared dice and
// the root frame, never the level of detail, so the near and far builds
// stand in the same place with the same outline.
//
// One curved trunk leaves a flared, rooted foot and gives off its boughs at
// staggered heights. Every bough ends inside a broad, low-domed cushion.
// Near, a cushion is a smooth closed heart under many small nested tea
// leaves, laid in loose tiers that run from a whorl on the crown down over
// the shoulder, hang free at the skirt and turn in under the belly. Far,
// the same cushion is one closed, softly lobed body on the same surface.
// Cascades of leaves spill from the lip of the perch along a buried spine.
#ifndef NIGHT_TEA_BOUGHS_INL
#define NIGHT_TEA_BOUGHS_INL

namespace TeaGrove
{
constexpr int32 TgKnots=6;
constexpr int32 TgPads=5;
constexpr int32 TgFalls=2;
constexpr int32 TgRings=16;
constexpr int32 TgAround=12;

enum ETgHabit { TgUpright=0,TgReaching=1,TgSpreading=2,TgHabits=3 };

inline int32 TgMin(int32 Ia,int32 Ib){return Ia<Ib?Ia:Ib;}
inline FV TgUp(double Zz){return FV(0.,0.,Zz);}
inline double TgLen(const FV& Va){return Rt(Va.SizeSquared());}
inline FV TgUnit(const FV& Va,const FV& Else)
{
    const FV Res=Va.GetSafeNormal();
    return Res.IsNearlyZero()?Else:Res;
}
inline FV TgLevel(const FV& Va,const FV& Else){return TgUnit(FV(Va.X,Va.Y,0.),Else);}
inline FV TgCubic(const FV& Pa,const FV& Pb,const FV& Pc,const FV& Pd,double Tm)
{
    const double Um=1.-Tm;
    return Pa*(Um*Um*Um)+Pb*(3.*Um*Um*Tm)+Pc*(3.*Um*Tm*Tm)+Pd*(Tm*Tm*Tm);
}
inline FV TgSpline(const FV* Kn,int32 Num,double Tm)
{
    const int32 Segs=Num-1;
    const double Along=Sat(Tm)*Segs;
    const int32 Ix=TgMin(int32(Along),Segs-1);
    const double W1=Along-Ix,W2=W1*W1,W3=W2*W1;
    const FV Ka=Kn[Ix>0?Ix-1:0],Kb=Kn[Ix],Kc=Kn[Ix+1],Kd=Kn[TgMin(Ix+2,Segs)];
    return (Kb*2.+(Kc-Ka)*W1+(Ka*2.-Kb*5.+Kc*4.-Kd)*W2+(Kb*3.-Ka-Kc*3.+Kd)*W3)*.5;
}

// ------------------------------------------------------------ the cushion's surface
// Section of a cushion from the crown (0) to the leaf tips at the skirt (1),
// in parts of its radius: broad and nearly level on top, full in the
// shoulder, falling plumb at the skirt.
inline double TgProfR(double Qc){return Qc*(2.1-Qc*(.84+.24*Qc));}
inline double TgProfZ(double Qc){return .54+Qc*(.06-Qc*(1.08-.10*Qc));}
inline double TgProfDR(double Qc){return 2.1-Qc*(1.68+.72*Qc);}
inline double TgProfDZ(double Qc){return .06-Qc*(2.16-.30*Qc);}
struct FTgPad
{
    FV Ctr=FV(0.,0.,0.),AxU=FV(1.,0.,0.),AxV=FV(0.,1.,0.);
    FV Hold=FV(0.,0.,0.);
    double HoldT=0.;
    double Unit=.6;         // mean radius
    double Long=1.08,Wide=1.,Rear=.16;
    double Tall=1.;         // height of the section per unit
    double TiltZ=-.05;
    double W2c=0.,W2s=0.,W3c=0.,W3s=0.;
    double Phase=0.;
    double High=.5;         // 0 lowest in the tree, 1 the crown
    double Gauge=.08;
    double Tint=0.;
    int32 Kind=0;           // 0 crown, 1 shoulder, 2 lesser
    uint32 Key=0;
};

// Reach of the outline toward a level direction of the cushion's frame.
inline double TgReach(const FTgPad& Pd,double Cu,double Su)
{
    const double C2=Cu*Cu-Su*Su,S2=2.*Cu*Su;
    const double C3=C2*Cu-S2*Su,S3=S2*Cu+C2*Su;
    const double Wob=Pd.W2c*C2+Pd.W2s*S2+Pd.W3c*C3+Pd.W3s*S3;
    const double Back=Sat(.5-.5*Cu);
    return Pd.Unit*(Pd.Long*Cu*Cu+Pd.Wide*Su*Su)*(1.-Pd.Rear*Back*Back)*(1.+Wob);
}
inline FV TgWay(const FTgPad& Pd,double Cu,double Su){return Pd.AxU*Cu+Pd.AxV*Su;}

// A point of the surface; Lift stands off it along the normal, in units.
inline FV TgAt(const FTgPad& Pd,double Cu,double Su,double Qc,double Lift)
{
    const double Qk=Cl(Qc,0.,1.15);
    const double Qm=Mn(Qk,1.),Ex=Qk-Qm;
    const double Dr=TgProfDR(Qm),Dz=TgProfDZ(Qm);
    const double Dl=Rt(Dr*Dr+Dz*Dz)+1.e-9;
    const double Rd=TgProfR(Qm)+Dr*Ex,Hz=TgProfZ(Qm)+Dz*Ex;
    const double Out1=Mx(Rd*TgReach(Pd,Cu,Su)+(-Dz/Dl)*Lift*Pd.Unit,0.);
    const double Up1=(Hz*Pd.Tall+(Dr/Dl)*Lift+Pd.TiltZ*Cu*Rd)*Pd.Unit;
    return Pd.Ctr+TgWay(Pd,Cu,Su)*Out1+TgUp(Up1);
}
inline FV TgNrm(const FTgPad& Pd,double Cu,double Su,double Qc)
{
    const double Qm=Sat(Qc);
    const double Dr=TgProfDR(Qm),Dz=TgProfDZ(Qm);
    return TgUnit(TgWay(Pd,Cu,Su)*(-Dz)+TgUp(Dr/Pd.Tall),TgUp(1.));
}
// A point under the dome: Rd parts of the radius, Hz parts of height.
inline FV TgUnder(const FTgPad& Pd,double Cu,double Su,double Rd,double Hz)
{
    return Pd.Ctr+TgWay(Pd,Cu,Su)*(Rd*TgReach(Pd,Cu,Su))+TgUp((Hz*Pd.Tall+Pd.TiltZ*Cu*Rd)*Pd.Unit);
}
// Where wood ends, safely inside near heart and far body alike.
inline FV TgGrip(const FTgPad& Pd){return Pd.Ctr+TgUp(.06*Pd.Unit*Pd.Tall);}

// ------------------------------------------------------------ the plan
struct FTgFall
{
    FV Kn[TgKnots];
    double Wide=.3;         // half breadth of the cascade at its head
    bool bLong=true;
    uint32 Key=0;
};

struct FTgPlan
{
    FFloraMesh* Mesh=nullptr;
    const FRootFrame* Frame=nullptr;
    int32 Habit=TgUpright;
    int32 Grade=0;
    bool bDistant=false;
    double Hand=1.;
    double BackRoom=.5,LipRoom=.45,SideRoom=1.4,WallLean=0.;
    double BoleR=.17;
    uint32 Key=0;
    FV Bole[TgKnots];
    FTgPad Pads[TgPads];
    int32 PadNum=0;
    FTgFall Falls[TgFalls];
    int32 FallNum=0;
    FC Tones[6];
    FC BarkLow=FC(0.f,0.f,0.f,0.f),BarkMid=FC(0.f,0.f,0.f,0.f),BarkHigh=FC(0.f,0.f,0.f,0.f);
    bool bMirror=false;     // the root frame turns the other way in the world
};

inline double TgRock(const FTgPlan& Pl,double Zz){return -Pl.BackRoom-Pl.WallLean*Zz;}

// Top of a typical perch abreast of the root.
inline double TgShelf(const FTgPlan& Pl,double Xx)
{
    const double Kc=(Xx+Pl.BackRoom)/Mx(Pl.BackRoom+Pl.LipRoom,.1);
    if(Kc<.45)return Lerp(.08,.03,Sat(Kc/.45));
    if(Kc<.86)return Lerp(.03,-.05,(Kc-.45)/.41);
    return Lerp(-.05,-.18,Sat((Kc-.86)/.18));
}

inline FV TgWorldWay(const FTgPlan& Pl,const FV& Wy){return Pl.Frame->Out*Wy.X+Pl.Frame->Side*Wy.Y+FV(0.,0.,Wy.Z);}
inline int32 TgVert(FTgPlan& Pl,const FV& At,const FV& Nr,const FC& Col)
{
    return Pl.Mesh->Vert(Pl.Frame->World(At.X,At.Y,At.Z),TgWorldWay(Pl,Nr),Col);
}
inline void TgTri(FTgPlan& Pl,int32 Ia,int32 Ib,int32 Ic,const FV& Hint){Pl.Mesh->Tri(Ia,Ib,Ic,TgWorldWay(Pl,Hint));}
inline void TgQuad(FTgPlan& Pl,int32 Ia,int32 Ib,int32 Ic,int32 Id,const FV& Hint)
{
    const FV Wy=TgWorldWay(Pl,Hint);
    Pl.Mesh->Tri(Ia,Ib,Ic,Wy);
    Pl.Mesh->Tri(Ia,Ic,Id,Wy);
}

// Foliage from the deepest shade (0) to the freshest growth (1).
inline FC TgTone(const FTgPlan& Pl,double Tn)
{
    const double X5=Sat(Tn)*5.;
    const int32 I0=TgMin(int32(X5),4);
    return Mix(Pl.Tones[I0],Pl.Tones[I0+1],X5-I0);
}

// A face wound outright: seen from outside in the tree's own frame its
// corners run so that (C-A)^(B-A) points out of the surface.
inline void TgFace(FTgPlan& Pl,int32 Ia,int32 Ib,int32 Ic,bool bFlip)
{
    const TArray<FV>& Ps=Pl.Mesh->P;
    const bool bSwap=bFlip!=Pl.bMirror;
    const int32 I1=bSwap?Ic:Ib,I2=bSwap?Ib:Ic;
    const FV G=(Ps[I2]-Ps[Ia])^(Ps[I1]-Ps[Ia]);
    if(!(G.SizeSquared()>1.e-9))return;
    Pl.Mesh->I.Add(Ia); Pl.Mesh->I.Add(I1); Pl.Mesh->I.Add(I2);
}

// Foliage tone with a lean toward warm (Hu>0) or cool (Hu<0) and a gain.
inline FC TgLeafCol(const FTgPlan& Pl,double Tn,double Hu,double Gain)
{
    const FC C0=TgTone(Pl,Tn);
    return FC(float(C0.R*Gain*(1.+.16*Hu)),float(C0.G*Gain*(1.+.01*Hu)),float(C0.B*Gain*(1.-.22*Hu)),0.f);
}

inline void TgPaint(FTgPlan& Pl,const FBush& Bu)
{
    const FLook& Lk=Bu.L;
    const double Hue=Sat(Bu.F.Hue);
    // Soft, slightly olive tea greens over a narrow range: open shade and
    // no glare. Each tree a little cooler or warmer.
    const FC Deep=Mix(Mix(Ink(0x3E6234),Ink(0x4A6630),Hue),Lk.Deep,.15);
    const FC Mid=Mix(Mix(Ink(0x5F8A3C),Ink(0x72903A),Hue),Lk.Mid,.15);
    const FC Tip=Mix(Mix(Ink(0x93AE52),Ink(0xA6B254),Hue),Lk.Tip,.12);
    Pl.Tones[0]=Mix(Mul(Deep,.80),Ink(0x34483A),.30);
    Pl.Tones[1]=Deep;
    Pl.Tones[2]=Mix(Deep,Mid,.5);
    Pl.Tones[3]=Mid;
    Pl.Tones[4]=Mix(Mid,Tip,.55);
    Pl.Tones[5]=Tip;
    const FC Bark=Mix(Lk.Bark,Mix(Ink(0x7E6A5C),Ink(0x8A7058),Hue),.7);
    Pl.BarkMid=Bark;
    Pl.BarkLow=Mix(Mul(Bark,.5),Ink(0x3A3034),.35);
    Pl.BarkHigh=Mix(Bark,Ink(0xC0AA94),.5);
}

// ------------------------------------------------------------ habits
// Cushions from the crown down; companions leave out the last.
struct FTgSlot { double X,Y,Z,Rad,Hold; };
struct FTgHabit
{
    double Knot[TgKnots][3];    // out, along the hand, up
    double Girth,Tall,Long;
    FTgSlot Slot[TgPads];
};

inline const FTgHabit& TgHabitOf(int32 Habit)
{
    static const FTgHabit Book[TgHabits]={
        // Upright: an easy S carrying tiers to either side.
        {{{0.,0.,-.40},{.03,-.06,.24},{.10,.03,.66},{.14,.16,1.10},{.10,.10,1.62},{.15,.18,2.40}},
         .175,1.16,1.06,
         {{.17,.20,2.50,.80,0.},{.28,1.14,1.94,.68,1.26},{.24,-1.02,1.70,.66,1.02},{.90,.34,1.40,.58,.80},{.56,-1.00,1.00,.50,.54}}},
        // Reaching: leans well off the wall, its lower boughs over the drop.
        {{{0.,0.,-.40},{.05,.03,.24},{.20,-.05,.62},{.40,.05,1.02},{.54,.17,1.50},{.62,.22,2.26}},
         .18,1.12,1.10,
         {{.66,.24,2.36,.78,0.},{.50,1.18,1.84,.66,1.20},{.46,-.90,1.66,.63,.98},{1.16,.50,1.30,.57,.78},{.98,-.74,.94,.49,.56}}},
        // Spreading: lower and broader, cushions stepping out along the wall.
        {{{0.,0.,-.40},{.02,.07,.22},{.10,.12,.60},{.17,-.04,1.00},{.14,-.17,1.44},{.19,-.10,2.16}},
         .185,1.06,1.10,
         {{.21,-.12,2.26,.82,0.},{.32,1.12,1.84,.70,1.14},{.28,-1.20,1.64,.68,.94},{.94,-.22,1.36,.58,.74},{.66,1.16,1.06,.50,.52}}},
    };
    return Book[(Habit<0 || Habit>=TgHabits)?0:Habit];
}

inline void TgAim(FTgPad& Pd,const FV& Wy)
{
    Pd.AxU=TgLevel(Wy,FV(1.,0.,0.));
    Pd.AxV=FV(-Pd.AxU.Y,Pd.AxU.X,0.);
}
// Reach of a cushion toward a level direction of the tree's frame.
inline double TgExtent(const FTgPad& Pd,const FV& Wy)
{
    return 1.04*TgReach(Pd,Wy|Pd.AxU,Wy|Pd.AxV);
}

inline double TgBoleAtZ(const FTgPlan& Pl,double Zz)
{
    double T0=0.,Z0=Pl.Bole[0].Z;
    for(int32 K=1;K<=40;++K)
    {
        const double T1=K/40.,Z1=TgSpline(Pl.Bole,TgKnots,T1).Z;
        if(Z1>=Zz)return Lerp(T0,T1,Sat((Zz-Z0)/Mx(Z1-Z0,1.e-6)));
        T0=T1; Z0=Z1;
    }
    return 1.;
}

// Keeps a cushion out of the rock and off the floor of the perch. A little
// of the skirt may brush the wall, as the older growth did.
inline void TgFence(const FTgPlan& Pl,FTgPad& Pd)
{
    Pd.Ctr.Y=Cl(Pd.Ctr.Y,-1.45,1.45);
    double Astern=0.;
    for(int32 K=-2;K<=2;++K)
    {
        const double An=K*.45;
        const FV Wy(-Cs(An),Sn(An),0.);
        Astern=Mx(Astern,-Wy.X*TgExtent(Pd,Wy));
    }
    const double Low=Pd.Ctr.Z-.30*Pd.Unit*Pd.Tall;
    const double Need=TgRock(Pl,Low)+.04+Astern*.86;
    Pd.Ctr.X=Cl(Pd.Ctr.X,Need,Mx(Need,1.30));
    const double Open=Sm(Pl.LipRoom,Pl.LipRoom+.6,Pd.Ctr.X);
    Pd.Ctr.Z=Mx(Pd.Ctr.Z,Lerp(.42,.10,Open)+.40*Pd.Unit*Pd.Tall);
}

inline void TgSettle(FTgPlan& Pl)
{
    for(int32 Pass=0;Pass<10;++Pass)
    {
        for(int32 I=1;I<Pl.PadNum;++I)
        {
            FTgPad& Pa=Pl.Pads[I];
            // Stand clear of the trunk.
            const FV On=TgSpline(Pl.Bole,TgKnots,TgBoleAtZ(Pl,Pa.Ctr.Z));
            const FV Off(Pa.Ctr.X-On.X,Pa.Ctr.Y-On.Y,0.);
            const double Od=TgLen(Off);
            const FV Ow=TgUnit(Off,Pa.AxU);
            const double Want=.62*TgExtent(Pa,Ow*-1.)+.06;
            if(Od<Want)Pa.Ctr=Pa.Ctr+Ow*((Want-Od)*.8);
            for(int32 J=0;J<I;++J)
            {
                const FTgPad& Pb=Pl.Pads[J];
                const FV Rel(Pa.Ctr.X-Pb.Ctr.X,Pa.Ctr.Y-Pb.Ctr.Y,0.);
                const double Dh=TgLen(Rel),Dz=Pa.Ctr.Z-Pb.Ctr.Z;
                const FV Wy=TgUnit(Rel,Pa.AxU);
                const double Rh=.80*(TgExtent(Pa,Wy*-1.)+TgExtent(Pb,Wy));
                const double Rv=(Dz<0.?.40*Pb.Unit*Pb.Tall+.50*Pa.Unit*Pa.Tall:.40*Pa.Unit*Pa.Tall+.50*Pb.Unit*Pb.Tall);
                const double E2=Sq(Dh/Rh)+Sq(Dz/Rv);
                if(E2>=1.)continue;
                FV Push=Wy;
                if(Push.X<0.)Push=TgLevel(FV(Push.X*.3,Push.Y+(Push.Y<0.?-.25:.25),0.),Wy);
                const double Give=(1.-Rt(E2))*.5;
                Pa.Ctr=Pa.Ctr+Push*(Give*Rh)+TgUp((Dz<0.?-.35:.35)*Give*Rv);
            }
            TgFence(Pl,Pa);
        }
    }
}

inline void TgPlanFall(FTgPlan& Pl,FDice& Lot,int32 Ix,double Y0,double Drop,double Wide,bool bLong)
{
    FTgFall& Fl1=Pl.Falls[Ix];
    const double Lip=Pl.LipRoom;
    const double Sway=Lot.Pm(.16)+.10*Pl.Hand;
    const double Zm=-(.50+(Drop-.50)*.48);
    // Clear of the nose and belly of the perch, then back toward the rock
    // along the course the older vines kept.
    const double X3=Mx(Lip+.17,TgRock(Pl,-.50)+.42);
    const double X4=Mx(Lerp(Lip+.10,TgRock(Pl,Zm)+.40,.55),TgRock(Pl,Zm)+.40);
    const double X5=Mx(TgRock(Pl,-Drop)+.36,X4-.55*(Drop+Zm));
    const double X1=Lip*.60;
    Fl1.Kn[0]=FV(Mx(X1-.30,-Pl.BackRoom*.6),Y0*.80,-.26);
    Fl1.Kn[1]=FV(X1,Y0*.94,TgShelf(Pl,X1)-.01);
    Fl1.Kn[2]=FV(Lip+.11,Y0,-.13);
    Fl1.Kn[3]=FV(X3,Y0+Sway*.35,-.50);
    Fl1.Kn[4]=FV(X4,Y0+Sway*.75,Zm);
    Fl1.Kn[5]=FV(X5,Y0+Sway,-Drop);
    Fl1.Wide=Wide; Fl1.bLong=bLong;
    Fl1.Key=Stir(Pl.Key^uint32(0x51ed27+Ix*7919));
}

inline void TgPlanTree(FTgPlan& Pl,FBush& Bu)
{
    const FRootFrame& Fm=Bu.F;
    FDice& Lot=Bu.Dice;
    Pl.Grade=Fm.Rank<=0?0:(Fm.Rank==1?1:2);
    const double Gust=Fm.Wind<0.?-1.:1.;

    const double Draw=Lot.Next();
    // Steep, open faces lean out more often.
    const double Steep=1.-Sat(Pl.WallLean/.9);
    const double PReach=.24+.16*Steep;
    Pl.Habit=Draw<PReach?int32(TgReaching):(Draw<PReach+.32?int32(TgSpreading):int32(TgUpright));
    Pl.Hand=Lot.Odds(.28)?-Gust:Gust;
    const FTgHabit& Hb=TgHabitOf(Pl.Habit);
    const double Grow1=Lot.In(.95,1.05),Spread=Lot.In(.95,1.06);
    const double Swell1=Pl.Grade==0?1.:1.07;
    Pl.BoleR=Hb.Girth*Lot.In(.94,1.08)*(Pl.Grade==0?1.:.94);

    for(int32 K=0;K<TgKnots;++K)
    {
        const double Loose=K<2?0.:1.;
        const double Jx=Lot.Pm(.035)*Loose,Jy=Lot.Pm(.06)*Loose;
        Pl.Bole[K]=FV(Hb.Knot[K][0]*Spread+Jx,(Hb.Knot[K][1]+Jy)*Spread*Pl.Hand,K==0?Hb.Knot[K][2]:Hb.Knot[K][2]*Grow1);
        if(K>0)Pl.Bole[K].X=Mx(Pl.Bole[K].X,TgRock(Pl,Pl.Bole[K].Z)+Pl.BoleR+.10);
    }

    Pl.PadNum=Pl.Grade==0?5:4;
    for(int32 K=0;K<Pl.PadNum;++K)
    {
        const FTgSlot& Sl=Hb.Slot[K];
        FTgPad& Pd=Pl.Pads[K];
        const double Jx=Lot.Pm(.07),Jy=Lot.Pm(.09),Jz=Lot.Pm(.06),Jr=Lot.In(.93,1.07);
        const double Jh=Lot.Pm(.03),Ph=Lot.In(0.,Turn),Pa2=Lot.In(0.,Turn),Pa3=Lot.In(0.,Turn);
        const double Am=Lot.In(.7,1.2),Cs1=Lot.Pm(.05),Tl=Lot.In(.95,1.06);
        Pd.Ctr=FV(Sl.X*Spread+Jx,(Sl.Y+Jy)*Spread*Pl.Hand,(Sl.Z+Jz)*Grow1);
        Pd.Unit=Sl.Rad*Jr*Swell1;
        Pd.Kind=K==0?0:(K<3?1:2);
        Pd.Tall=Hb.Tall*Tl;
        Pd.Long=K==0?1.04:Hb.Long+.04;
        Pd.Wide=K==0?1.06:.98;
        Pd.Rear=K==0?.10:.20;
        Pd.TiltZ=K==0?-.03:-.07;
        Pd.W2c=.055*Am*Cs(Pa2); Pd.W2s=.055*Am*Sn(Pa2);
        Pd.W3c=.045*Am*Cs(Pa3); Pd.W3s=.045*Am*Sn(Pa3);
        Pd.Phase=Ph;
        Pd.Tint=Cs1;
        Pd.HoldT=Sl.Hold*Grow1+Jh;      // a height until the trunk is final
        Pd.Gauge=(.045+.075*Sl.Rad)*(Pl.Grade==0?1.:.95);
        Pd.Key=Stir(Pl.Key^uint32(0x2c1b3c6d+K*104729));
        const FV From=K==0?FV(0.,0.,0.):TgSpline(Pl.Bole,TgKnots,TgBoleAtZ(Pl,Pd.HoldT));
        TgAim(Pd,K==0?FV(1.,.35*Pl.Hand,0.):Pd.Ctr-From);
        TgFence(Pl,Pd);
    }
    TgSettle(Pl);

    // The trunk ends in the heart of the crown.
    const FV Top=TgGrip(Pl.Pads[0]);
    const FV Moved=Top-Pl.Bole[TgKnots-1];
    Pl.Bole[TgKnots-1]=Top;
    Pl.Bole[TgKnots-2]=Pl.Bole[TgKnots-2]+FV(Moved.X*.5,Moved.Y*.5,0.);
    Pl.Bole[TgKnots-3]=Pl.Bole[TgKnots-3]+FV(Moved.X*.2,Moved.Y*.2,0.);

    double ZLo=1.e9,ZHi=-1.e9;
    for(int32 K=0;K<Pl.PadNum;++K){ZLo=Mn(ZLo,Pl.Pads[K].Ctr.Z);ZHi=Mx(ZHi,Pl.Pads[K].Ctr.Z);}
    // No two boughs leave the trunk together: walk up from the lowest.
    double Below=.30;
    for(int32 K=Pl.PadNum-1;K>=0;--K)
    {
        FTgPad& Pd=Pl.Pads[K];
        Pd.High=Sat((Pd.Ctr.Z-ZLo)/Mx(ZHi-ZLo,.1));
        if(K==0){Pd.HoldT=1.;Pd.Hold=Top;continue;}
        const double Hz=Mx(Mn(Pd.HoldT,Pd.Ctr.Z-.28),Below+.14);
        Below=Hz;
        Pd.HoldT=Cl(TgBoleAtZ(Pl,Hz),.10,.85);
        Pd.Hold=TgSpline(Pl.Bole,TgKnots,Pd.HoldT);
    }

    // Cascades spill either side of the foot, the longer to the hand side.
    const double Off=Mn(.40*Pl.SideRoom,.58)*Lot.In(.85,1.05);
    const double Lead1=Pl.Grade==0?1.:(Pl.Grade==1?.82:.70);
    const double D0=Lot.In(1.8,2.3)*Lead1,D1=Lot.In(1.25,1.5)*Lead1;
    const double Y00=(Off+.06)*Pl.Hand,Y01=-(Off*.85)*Pl.Hand;
    Pl.FallNum=2;
    TgPlanFall(Pl,Lot,0,Y00,Mx(D0,1.35),.27,true);
    TgPlanFall(Pl,Lot,1,Y01,Mx(D1,1.10),.23,false);
}

// ------------------------------------------------------------ wood
struct FTgRun
{
    FV At[TgRings];
    double Rad[TgRings];
    double Lit[TgRings];
    int32 Num=0;
};

inline void TgAdd(FTgRun& Rn,const FV& At,double Rad,double Lit)
{
    if(Rn.Num>=TgRings)return;
    Rn.At[Rn.Num]=At; Rn.Rad[Rn.Num]=Rad; Rn.Lit[Rn.Num]=Lit; ++Rn.Num;
}

// A tapering limb with streaks of bark running its length. Both ends are
// left open, so both must be buried.
inline void TgWood(FTgPlan& Pl,const FTgRun& Rn,int32 Sides,double Flute,uint32 Key)
{
    if(Rn.Num<2)return;
    const int32 First=Pl.Mesh->P.Num();
    FV Tan=TgUnit(Rn.At[1]-Rn.At[0],TgUp(1.));
    FV Na=AnyPerp(Tan);
    const double Tw0=Pick(Key,3)*Turn;
    for(int32 J=0;J<Rn.Num;++J)
    {
        Tan=TgUnit(Rn.At[TgMin(J+1,Rn.Num-1)]-Rn.At[J>0?J-1:0],Tan);
        Na=TgUnit(Na-Tan*(Na|Tan),AnyPerp(Tan));
        const FV Nb=TgUnit(Tan^Na,AnyPerp(Tan));
        for(int32 K=0;K<Sides;++K)
        {
            const double An=Tw0+.05*J+Turn*K/Sides;
            const FV Sp=Na*Cs(An)+Nb*Sn(An);
            const double Streak=Pick(Key,10+K);
            const bool bCrest=(K&1)==0;
            const double Sw=Flute>0.?(bCrest?1.+Flute*(.6+.8*Streak):1.-Flute*.7):1.;
            FC Col=Pl.BarkMid;
            if(!Pl.bDistant)
            {
                const double Grain=Flute>0.?(bCrest?.62+.3*Streak:.18+.2*Streak):.25+.5*Streak;
                const double Sky=Sat(.5+.5*Sp.Z);
                Col=Ramp(Pl.BarkLow,Pl.BarkMid,Pl.BarkHigh,Sat(Grain*.7+.35*Sky-.05+.12*PickS(Key,40+J*16+K)));
            }
            TgVert(Pl,Rn.At[J]+Sp*(Rn.Rad[J]*Sw),Sp+TgUp(.2),Mul(Col,Rn.Lit[J]));
        }
    }
    for(int32 J=0;J+1<Rn.Num;++J)
    {
        const FV Axis=(Rn.At[J]+Rn.At[J+1])*.5;
        const FV AxisW=Pl.Frame->World(Axis.X,Axis.Y,Axis.Z);
        for(int32 K=0;K<Sides;++K)
        {
            const int32 Ia=First+J*Sides+K,Ib=First+J*Sides+(K+1)%Sides;
            const FV Hint=(Pl.Mesh->P[Ia]+Pl.Mesh->P[Ib+Sides])*.5-AxisW;
            Pl.Mesh->Tri(Ia,Ib,Ib+Sides,Hint);
            Pl.Mesh->Tri(Ia,Ib+Sides,Ia+Sides,Hint);
        }
    }
}

inline double TgBoleRad(const FTgPlan& Pl,double Tm)
{
    const double Zz=TgSpline(Pl.Bole,TgKnots,Tm).Z;
    const double Flare=1.+.55*(1.-Sm(-.12,.42,Zz));
    const double Gnarl=1.+.05*Sn(Tm*13.+double(Pl.Key&255u)*.1);
    return Pl.BoleR*Lerp(1.,.36,Sm(.05,1.,Tm)*.6+.4*Tm)*Flare*Gnarl;
}

inline void TgLayBole(FTgPlan& Pl)
{
    FTgRun Rn;
    int32 Segs=10,Sides=12;
    if(Pl.bDistant){Segs=Pl.Grade==0?4:3;Sides=Pl.Grade==0?4:3;}
    else if(Pl.Grade==1){Segs=9;Sides=10;}
    else if(Pl.Grade==2){Segs=8;Sides=10;}
    for(int32 J=0;J<=Segs;++J)
    {
        const double Ev=J/double(Segs);
        const double Tm=Pl.bDistant?Ev:Ev*(.72+.28*Ev);
        const FV At=TgSpline(Pl.Bole,TgKnots,Tm);
        double Rad=TgBoleRad(Pl,Tm);
        if(Pl.bDistant)Rad=J==Segs?Rad:Mx(Rad*1.2,.085);
        const double Lit=Lerp(.78,1.04,Sm(-.1,.8,At.Z))*Lerp(1.,Pl.bDistant?.62:.74,Sm(.78,1.,Tm));
        TgAdd(Rn,At,Rad,Lit);
    }
    TgWood(Pl,Rn,Sides,Pl.bDistant?0.:.09,Pl.Key);
}

inline void TgLayRoots(FTgPlan& Pl)
{
    // Long roots run with the shelf, shorter ones toward the lip.
    static const double Bear[4]={1.62,-1.58,.58,-.66};
    const int32 Count=Pl.Grade==0?4:3;
    const int32 Segs=Pl.Grade==0?4:3,Sides=Pl.Grade==0?6:5;
    const double R0=Pl.BoleR;
    const FV Ankle=TgSpline(Pl.Bole,TgKnots,TgBoleAtZ(Pl,.20));
    const double Swing=PickS(Pl.Key,71)*.25;
    for(int32 K=0;K<Count;++K)
    {
        const double An=Bear[K]+Swing+PickS(Pl.Key,80+K)*.18;
        const FV Wy(Cs(An),Sn(An),0.),Ac(-Wy.Y,Wy.X,0.);
        const double Rx=Mx(Wy.X>0.?Pl.LipRoom*.95:Pl.BackRoom+.15,.10);
        const double Ry=Mn(Pl.SideRoom*.5,.80);
        const double Room=1./Rt(Sq(Wy.X/Rx)+Sq(Wy.Y/Ry));
        const double Far1=Cl(Room*(.80+.2*Pick(Pl.Key,90+K)),R0*1.25,.85);
        const FV Sd=Ac*(PickS(Pl.Key,100+K)*.12*Far1);
        const FV Pa=Ankle+Wy*(R0*.25);
        FV Pb=Wy*Mx(R0*1.5,Far1*.45); Pb.Z=TgShelf(Pl,Pb.X)+R0*.55;
        FV Pc=Wy*Mx(R0*1.6,Far1*.85)+Sd; Pc.Z=TgShelf(Pl,Pc.X)+R0*.30;
        FV Pe=Wy*Far1+Sd; Pe.Z=TgShelf(Pl,Pe.X)-.30;
        FTgRun Rn;
        for(int32 J=0;J<=Segs;++J)
        {
            const double Tm=J/double(Segs);
            TgAdd(Rn,TgCubic(Pa,Pb,Pc,Pe,Tm),R0*Lerp(.58,.16,Tm),Lerp(.95,.72,Tm));
        }
        TgWood(Pl,Rn,Sides,0.,Pl.Key+uint32(K+1)*31u);
    }
}

// The course of a bough: out from the trunk, then up into its cushion.
inline void TgBoughLine(const FTgPad& Pd,FV* Ln)
{
    const FV Pa=Pd.Hold,Pe=TgGrip(Pd);
    const FV Sp=Pe-Pa;
    const double Dh=Rt(Sp.X*Sp.X+Sp.Y*Sp.Y);
    const FV Wy=TgLevel(Sp,Pd.AxU);
    Ln[0]=Pa;
    Ln[1]=Pa+Wy*(Dh*.55)+TgUp(Sp.Z*.10-.04);
    Ln[2]=Pe-Wy*(Dh*.22)-TgUp(Mx(.30,Sp.Z*.55)+.25*Pd.Unit);
    Ln[3]=Pe;
}

inline void TgLayBough(FTgPlan& Pl,const FTgPad& Pd,bool bTwig)
{
    FV Ln[4];
    TgBoughLine(Pd,Ln);
    const double Socket=TgBoleRad(Pl,Pd.HoldT);
    const double G0=Mn(Pd.Gauge,Socket*.70);
    const double G1=Mn(G0*.5,.05*Pd.Unit+.012);
    FTgRun Rn;
    if(Pl.bDistant)
    {
        const double Gf=Mx(G0*1.3,.06);
        TgAdd(Rn,Ln[0],Gf,1.);
        if(Pl.Grade==0)TgAdd(Rn,TgCubic(Ln[0],Ln[1],Ln[2],Ln[3],.55),Mx(G0,.05),1.);
        TgAdd(Rn,Ln[3],Mx(G1,.045),1.);
        TgWood(Pl,Rn,3,0.,Pd.Key);
        return;
    }
    const int32 Segs=Pl.Grade==0?7:6,Sides=Pl.Grade==0?7:6;
    for(int32 J=0;J<=Segs;++J)
    {
        const double Tm=J/double(Segs);
        const double Collar=1.+.30*(1.-Sm(0.,.3,Tm));
        TgAdd(Rn,TgCubic(Ln[0],Ln[1],Ln[2],Ln[3],Tm),Mn(Lerp(G0,G1,Tm)*Collar,Socket*.85),Lerp(1.,.72,Sm(.55,1.,Tm)));
    }
    TgWood(Pl,Rn,Sides,0.,Pd.Key);
    // Lesser forks prop either side of the same heart.
    const double Sg=Pick(Pd.Key,5)<.5?-1.:1.;
    const int32 Forks=bTwig?2:(Pl.Grade==0?1:0);
    for(int32 K=0;K<Forks;++K)
    {
        const double Sk=K==0?Sg:-Sg;
        const FV From=TgCubic(Ln[0],Ln[1],Ln[2],Ln[3],K==0?.50:.64);
        const FV Into=TgUnder(Pd,.28,Sk*.96,K==0?.46:.40,.04);
        const FV Bow=(From+Into)*.5-TgUp(.10*Pd.Unit+.04);
        const int32 Ts=3,Td=5;
        FTgRun Tw;
        for(int32 J=0;J<=Ts;++J)
        {
            const double Tm=J/double(Ts);
            TgAdd(Tw,Bez(From,Bow,Into,Tm),Mn(G0*Lerp(.52,.30,Tm),.032+.02*(1.-Tm)),Lerp(.92,.72,Tm));
        }
        TgWood(Pl,Tw,Td,0.,Pd.Key^(0x9e37u+uint32(K)*77u));
    }
}

// Short limbs leaving the top of the trunk to carry the crown.
inline void TgLayCrownForks(FTgPlan& Pl,const FTgPad& Pd,int32 Count)
{
    for(int32 K=0;K<Count;++K)
    {
        const double T0=TgBoleAtZ(Pl,Pd.Ctr.Z-.50*Pd.Unit-.16-.10*K);
        const FV From=TgSpline(Pl.Bole,TgKnots,T0);
        const double G0=Mn(TgBoleRad(Pl,T0)*.55,.05);
        const double An=((K&1)?-1.25:1.25)+.35*PickS(Pd.Key,60+K);
        const FV Into=TgUnder(Pd,Cs(An),Sn(An),.48,.06);
        const FV Bow=(From+Into)*.5-TgUp(.06)+TgWay(Pd,Cs(An),Sn(An))*(.06*Pd.Unit);
        FTgRun Tw;
        for(int32 J=0;J<=3;++J)
        {
            const double Tm=J/3.;
            TgAdd(Tw,Bez(From,Bow,Into,Tm),G0*Lerp(1.,.5,Tm),Lerp(.95,.72,Tm));
        }
        TgWood(Pl,Tw,5,0.,Pd.Key^(0x51abu+uint32(K)*131u));
    }
}

// ------------------------------------------------------------ one leaf
// Outline of a tea leaf: narrow at the stalk, fullest a little below the
// middle, drawn in smoothly to a soft point. Stations for 2, 3 or 4 bends.
constexpr int32 TgBends=4;
inline double TgLeafT(int32 N,int32 K)
{
    static const double Ts[3][TgBends]={{.34,.70,0.,0.},{.22,.50,.77,0.},{.17,.39,.62,.83}};
    return Ts[N-2][K];
}
inline double TgLeafW(int32 N,int32 K)
{
    static const double Ws[3][TgBends]={{.95,.80,0.,0.},{.80,1.,.66,0.},{.64,1.,.90,.54}};
    return Ws[N-2][K];
}

// A leaf ready to be laid: its stalk, tip and the stations between along
// the midrib P. Sd points to the right edge, Up out of the upper face, Mass
// is the lie of the foliage it belongs to.
struct FTgBlade
{
    int32 N=3;
    FV P[TgBends+2];        // 0 stalk, 1..N stations, N+1 tip
    FV Sd[TgBends+2],Up[TgBends+2],Mass[TgBends+2];
    double Wl[TgBends+2],Wr[TgBends+2];
    double Cup=.10;         // drop of the edges per unit of half breadth
    double Rib=.012;        // rise of the midrib
    double Tone=.5,Grad=.14,Hue=0.,Back=-.10;
    double Own=.30;         // share of the blade's own lie in its shading
    double Veil=.80;        // how far the back is shaded like the mass
    uint32 Key=0;
};

// Fills Sd and Up from the run of the midrib; Up holds a rough facing on
// entry. Roll turns the blade about its midrib.
inline void TgFrameBlade(FTgBlade& Bl,double Roll)
{
    const int32 Last=Bl.N+1;
    const double Cr=Cs(Roll),Sr=Sn(Roll);
    FV Prev=TgUnit(Bl.P[Last]-Bl.P[0],TgUp(-1.));
    for(int32 K=0;K<=Last;++K)
    {
        const FV Run1=TgUnit(Bl.P[TgMin(K+1,Last)]-Bl.P[K>0?K-1:0],Prev);
        Prev=Run1;
        const FV Sd=TgUnit(Run1^Bl.Up[K],K>0?Bl.Sd[K-1]:AnyPerp(Run1));
        const FV Up=TgUnit(Sd^Run1,Bl.Up[K]);
        Bl.Sd[K]=Sd*Cr+Up*Sr;
        Bl.Up[K]=Up*Cr-Sd*Sr;
    }
}

// A closed blade: 4*N triangles above, 2*N beneath, wound by construction
// so that no face can turn against its neighbours. The midrib is split so
// that each half keeps its own faint lean and tone, which draws a soft vein.
inline void TgLayBlade(FTgPlan& Pl,const FTgBlade& Bl)
{
    const int32 N=Bl.N,Last=N+1;
    const FV Along=TgUnit(Bl.P[Last]-Bl.P[0],TgUp(-1.));
    const double Lean1=Pick(Bl.Key,901)<.5?-1.:1.;
    int32 IL[TgBends+2],IR[TgBends+2],CL[TgBends+2],CR[TgBends+2],JL[TgBends+2],JR[TgBends+2];
    for(int32 K=0;K<=Last;++K)
    {
        const double Tm=K==0?0.:(K==Last?1.:TgLeafT(N,K-1));
        const FV Up=Bl.Up[K],Sd=Bl.Sd[K],Ms=Bl.Mass[K];
        const FV Base=TgUnit(Ms*(1.-Bl.Own)+Up*Bl.Own,Up);
        // The back borrows most of its light from the mass about it, so
        // that a glimpsed underside never drops to black.
        const FV Under=TgUnit(Ms*Bl.Veil-Up*(1.-Bl.Veil)+Along*.15+TgUp(.10),Ms);
        const double Tn=Bl.Tone+Bl.Grad*(Sat(Tm*1.25)-.62);
        const double Fleck=1.+.045*PickS(Bl.Key,910+K);
        const FC Bc=TgLeafCol(Pl,Tn+Bl.Back,Bl.Hue-.25,.97);
        if(K==0 || K==Last)
        {
            const FV Nod=Along*(K==0?-.15:.22);
            const int32 It=TgVert(Pl,Bl.P[K],Base+Nod,TgLeafCol(Pl,Tn+(K==0?0.:.02),Bl.Hue+(K==0?0.:.25),1.));
            const int32 Jt=TgVert(Pl,Bl.P[K],Under+Nod*.5,Bc);
            IL[K]=IR[K]=CL[K]=CR[K]=It; JL[K]=JR[K]=Jt;
            continue;
        }
        const double Wl=Bl.Wl[K],Wr=Bl.Wr[K];
        const FV El=Bl.P[K]-Sd*Wl-Up*(Bl.Cup*Wl),Er=Bl.P[K]+Sd*Wr-Up*(Bl.Cup*Wr);
        const double Swell1=Sn(3.14159265*Tm);
        const FV Mid=Bl.P[K]+Up*(Bl.Rib*(.55+.45*Swell1));
        const double Fl1=1.+.05*PickS(Bl.Key,920+K),Fr1=1.+.05*PickS(Bl.Key,930+K);
        const double Hl=Bl.Hue+.18*PickS(Bl.Key,940+K),Hr=Bl.Hue+.18*PickS(Bl.Key,950+K);
        IL[K]=TgVert(Pl,El,Base-Sd*.38,TgLeafCol(Pl,Tn-.035+.02*Lean1,Hl,.95*Fl1));
        IR[K]=TgVert(Pl,Er,Base+Sd*.38,TgLeafCol(Pl,Tn-.035-.02*Lean1,Hr,.95*Fr1));
        const double Vein=.05+.03*Swell1;
        CL[K]=TgVert(Pl,Mid,Base-Sd*.10,TgLeafCol(Pl,Tn+Vein+.02*Lean1,Bl.Hue+.30,1.05*Fleck));
        CR[K]=TgVert(Pl,Mid,Base+Sd*.10,TgLeafCol(Pl,Tn+Vein-.02*Lean1,Bl.Hue+.30,1.05*Fleck));
        JL[K]=TgVert(Pl,El,Under-Sd*.2,Bc);
        JR[K]=TgVert(Pl,Er,Under+Sd*.2,Bc);
    }
    // Upper face.
    TgFace(Pl,IL[0],IL[1],CL[1],false);
    TgFace(Pl,IL[0],CR[1],IR[1],false);
    for(int32 K=1;K<N;++K)
    {
        TgFace(Pl,IL[K],IL[K+1],CL[K+1],false); TgFace(Pl,IL[K],CL[K+1],CL[K],false);
        TgFace(Pl,CR[K],CR[K+1],IR[K+1],false); TgFace(Pl,CR[K],IR[K+1],IR[K],false);
    }
    TgFace(Pl,IL[N],IL[Last],CL[N],false);
    TgFace(Pl,CR[N],IL[Last],IR[N],false);
    // Lower face, wound the other way.
    TgFace(Pl,JL[0],JL[1],JR[1],true);
    for(int32 K=1;K<N;++K)
    {
        TgFace(Pl,JL[K],JL[K+1],JR[K+1],true); TgFace(Pl,JL[K],JR[K+1],JR[K],true);
    }
    TgFace(Pl,JL[N],JL[Last],JR[N],true);
}

// Sets the breadths of a blade. Skew fills one half more than the other.
inline void TgSizeBlade(FTgBlade& Bl,double HalfW,double Skew)
{
    Bl.Wl[0]=Bl.Wr[0]=Bl.Wl[Bl.N+1]=Bl.Wr[Bl.N+1]=0.;
    for(int32 K=1;K<=Bl.N;++K)
    {
        const double W0=HalfW*TgLeafW(Bl.N,K-1);
        Bl.Wl[K]=W0*(1.+Skew); Bl.Wr[K]=W0*(1.-Skew);
    }
}
inline double TgBladeT(const FTgBlade& Bl,int32 K){return K<=0?0.:(K>Bl.N?1.:TgLeafT(Bl.N,K-1));}

// A free blade on a bowed stalk line. Bow lifts its middle and Curl its
// tip along Face, Sway bends it aside; all in parts of its length.
inline void TgFreeBlade(FTgBlade& Bl,const FV& From,const FV& Dir,const FV& Face,double Len,double HalfW,
                        double Bow,double Curl,double Sway,double Roll)
{
    const FV Ax=TgUnit(Dir,TgUp(-1.));
    const FV S0=TgUnit(Ax^Face,AnyPerp(Ax));
    const FV F0=TgUnit(S0^Ax,Face);
    for(int32 K=0;K<=Bl.N+1;++K)
    {
        const double Tm=TgBladeT(Bl,K);
        Bl.P[K]=From+Ax*(Len*Tm)+F0*(Len*(Bow*4.*Tm*(1.-Tm)+Curl*Tm*Tm))+S0*(Len*Sway*Tm*Tm);
        Bl.Up[K]=F0;
        Bl.Mass[K]=TgUnit(F0+TgUp(.6),F0);
    }
    TgSizeBlade(Bl,HalfW,Sway*.5);
    Bl.Rib=HalfW*.10; Bl.Cup=.12;
    TgFrameBlade(Bl,Roll);
}

// Tone of foliage at a place on a cushion.
inline double TgPadTone(const FTgPad& Pd,double Qc)
{
    return .80-.46*Sm(.05,1.15,Qc)+.12*(Pd.High-.6)+Pd.Tint;
}

// A closed body about the cushion's axis: Rows rings between two poles.
struct FTgBody
{
    FV At[4][TgAround];
    FV Nr[4][TgAround];
    FC Col[4][TgAround];
    FV Top=FV(0.,0.,0.),Bot=FV(0.,0.,0.);
    FC TopC=FC(0.f,0.f,0.f,0.f),BotC=FC(0.f,0.f,0.f,0.f);
    int32 Rows=0,Around=0;
};

// Outward hint for a band running from Pa down the section to Pb.
inline FV TgBandHint(const FV& Axis,const FV& Pa,const FV& Pb,const FV& Side1)
{
    const FV Ra(Pa.X-Axis.X,Pa.Y-Axis.Y,0.),Rb(Pb.X-Axis.X,Pb.Y-Axis.Y,0.);
    const double Dr=TgLen(Rb)-TgLen(Ra),Dz=Pb.Z-Pa.Z;
    return TgUnit(Ra+Rb,Side1)*(-Dz)+TgUp(Dr);
}

inline void TgLayBody(FTgPlan& Pl,const FTgBody& Bd)
{
    const int32 Na=Bd.Around;
    const FV Axis=(Bd.Top+Bd.Bot)*.5;
    const int32 ITop=TgVert(Pl,Bd.Top,TgUp(1.),Bd.TopC);
    const int32 First=Pl.Mesh->P.Num();
    for(int32 J=0;J<Bd.Rows;++J)for(int32 K=0;K<Na;++K)TgVert(Pl,Bd.At[J][K],Bd.Nr[J][K],Bd.Col[J][K]);
    const int32 IBot=TgVert(Pl,Bd.Bot,TgUp(-1.),Bd.BotC);
    const int32 Lst=Bd.Rows-1;
    for(int32 K=0;K<Na;++K)
    {
        const int32 K1=(K+1)%Na;
        const FV M0=(Bd.At[0][K]+Bd.At[0][K1])*.5;
        TgTri(Pl,ITop,First+K,First+K1,TgBandHint(Axis,Bd.Top,M0,TgUp(1.)));
        for(int32 J=0;J<Lst;++J)
        {
            const FV Ma=(Bd.At[J][K]+Bd.At[J][K1])*.5,Mb=(Bd.At[J+1][K]+Bd.At[J+1][K1])*.5;
            TgQuad(Pl,First+J*Na+K,First+J*Na+K1,First+(J+1)*Na+K1,First+(J+1)*Na+K,TgBandHint(Axis,Ma,Mb,Bd.Nr[J][K]));
        }
        const FV M1=(Bd.At[Lst][K]+Bd.At[Lst][K1])*.5;
        TgTri(Pl,IBot,First+Lst*Na+K1,First+Lst*Na+K,TgBandHint(Axis,M1,Bd.Bot,TgUp(-1.)));
    }
}

// ------------------------------------------------------------ near cushion
// A section through a near cushion, walked by arc length from the crown.
// Both sections follow the far body's dome; the outer one runs on down to
// carry the hanging skirt, the inner one turns under to close the belly.
constexpr int32 TgMerN=40;
constexpr int32 TgMerSplit=24;      // samples on the shared dome
constexpr double TgSplitQ=.80;
struct FTgMer
{
    double S[TgMerN+1],R[TgMerN+1],Z[TgMerN+1],Nr[TgMerN+1],Nz[TgMerN+1];
};
struct FTgMerAt { double R,Z,Nr,Nz; };

inline void TgMerFinish(FTgMer& Mr)
{
    Mr.S[0]=0.;
    for(int32 K=1;K<=TgMerN;++K)Mr.S[K]=Mr.S[K-1]+Rt(Sq(Mr.R[K]-Mr.R[K-1])+Sq(Mr.Z[K]-Mr.Z[K-1]));
    for(int32 K=0;K<=TgMerN;++K)
    {
        const int32 A=K>0?K-1:0,B=TgMin(K+1,TgMerN);
        const double Dr=Mr.R[B]-Mr.R[A],Dz=Mr.Z[B]-Mr.Z[A],Dl=Rt(Dr*Dr+Dz*Dz)+1.e-12;
        Mr.Nr[K]=-Dz/Dl; Mr.Nz[K]=Dr/Dl;
    }
    Mr.Nr[0]=0.; Mr.Nz[0]=1.;
}

inline void TgMerBuild(FTgMer& Mr,bool bBody)
{
    for(int32 K=0;K<=TgMerSplit;++K)
    {
        const double Qc=TgSplitQ*K/TgMerSplit;
        Mr.R[K]=TgProfR(Qc); Mr.Z[K]=TgProfZ(Qc);
    }
    const double R0=TgProfR(TgSplitQ),Z0=TgProfZ(TgSplitQ);
    const double Dr=TgProfDR(TgSplitQ),Dz=TgProfDZ(TgSplitQ),Dl=Rt(Dr*Dr+Dz*Dz);
    const double Tr=Dr/Dl,Tz=Dz/Dl;
    for(int32 K=1;K<=TgMerN-TgMerSplit;++K)
    {
        const double Tm=K/double(TgMerN-TgMerSplit),Um=1.-Tm;
        double Rr,Zz;
        if(bBody)
        {
            const double R1=R0+Tr*.17,Z1=Z0+Tz*.17,R2=.70,Z2=-.335,R3=0.,Z3=-.30;
            Rr=Um*Um*Um*R0+3.*Um*Um*Tm*R1+3.*Um*Tm*Tm*R2+Tm*Tm*Tm*R3;
            Zz=Um*Um*Um*Z0+3.*Um*Um*Tm*Z1+3.*Um*Tm*Tm*Z2+Tm*Tm*Tm*Z3;
        }
        else
        {
            // Down the old skirt, then easing inward.
            const double Qc=TgSplitQ+.42*Tm,Qm=Mn(Qc,1.),Ex=Mx(Qc-1.,0.);
            Rr=TgProfR(Qm)-.8*Ex*Ex-.30*Ex;
            Zz=TgProfZ(Qm)-1.75*Ex*(1.-.6*Ex);
        }
        Mr.R[TgMerSplit+K]=Rr; Mr.Z[TgMerSplit+K]=Zz;
    }
    TgMerFinish(Mr);
    if(bBody){Mr.Nr[TgMerN]=0.;Mr.Nz[TgMerN]=-1.;}
}

inline FTgMerAt TgMerAt(const FTgMer& Mr,double Sx)
{
    const double Sc=Cl(Sx,0.,Mr.S[TgMerN]);
    int32 Lo=0,Hi=TgMerN;
    while(Hi-Lo>1){const int32 Md=(Lo+Hi)/2;if(Mr.S[Md]<=Sc)Lo=Md;else Hi=Md;}
    const double F1=Sat((Sc-Mr.S[Lo])/Mx(Mr.S[Hi]-Mr.S[Lo],1.e-9));
    FTgMerAt O;
    O.R=Lerp(Mr.R[Lo],Mr.R[Hi],F1); O.Z=Lerp(Mr.Z[Lo],Mr.Z[Hi],F1);
    const double Nr=Lerp(Mr.Nr[Lo],Mr.Nr[Hi],F1),Nz=Lerp(Mr.Nz[Lo],Mr.Nz[Hi],F1),Nl=Rt(Nr*Nr+Nz*Nz)+1.e-12;
    O.Nr=Nr/Nl; O.Nz=Nz/Nl;
    return O;
}

// Everything needed to dress one cushion.
struct FTgMantle
{
    const FTgPad* Pd=nullptr;
    const FTgMer* Outer=nullptr;
    const FTgMer* Body=nullptr;
    double LobeA=0.,LobeB=0.,LobeC=0.;
    double Hand=1.;
    double Swell=.030;      // stands the whole dress off the section
};

// Soft clumps about the cushion, -1..1.
inline double TgClump(const FTgMantle& Mt,double Cu,double Su)
{
    const double C2=Cu*Cu-Su*Su,S2=2.*Cu*Su;
    const double C3=C2*Cu-S2*Su,S3=S2*Cu+C2*Su;
    const double C5=C3*C2-S3*S2,S5=S3*C2+C3*S2;
    return .62*(C3*Cs(Mt.LobeA)+S3*Sn(Mt.LobeA))+.38*(C5*Cs(Mt.LobeB)+S5*Sn(Mt.LobeB));
}

struct FTgOn { FV At,Nr,Mass; };

// A point of a section in the tree's frame with the normal there.
inline FTgOn TgOnAt(const FTgMantle& Mt,const FTgMer& Mr,double Sx,double Cu,double Su)
{
    const FTgPad& Pd=*Mt.Pd;
    const FTgMerAt M=TgMerAt(Mr,Sx);
    const double Reach=TgReach(Pd,Cu,Su),Kh=Reach/Pd.Unit;
    const FV Wy=TgWay(Pd,Cu,Su);
    FTgOn O;
    O.At=Pd.Ctr+Wy*(M.R*Reach)+TgUp((M.Z*Pd.Tall+Pd.TiltZ*Cu*M.R)*Pd.Unit);
    O.Nr=TgUnit(Wy*(M.Nr/Kh)+TgUp(M.Nz/Pd.Tall),TgUp(1.));
    // Shading leans on a rounder proxy so light turns gently over the dome.
    const FV Proxy=TgUnit(Wy*(M.R*Kh)+TgUp((M.Z+.30)*Pd.Tall*1.25),O.Nr);
    O.Mass=TgUnit(O.Nr*.55+Proxy*.45+TgUp(.30),O.Nr);
    return O;
}

// How a blade lies on a section.
struct FTgSeat
{
    double S0=0.,Cu=1.,Su=0.;   // stalk
    double Turn1=0.;            // heading away from straight down the section
    double Len=.5,HalfW=.15,Bend=0.;
    double H0=-.07,H1=.0,H2=.06; // lift at stalk, at a third, at tip
    double Tuck=0.;             // draws the tip back in
    double Roll=0.,Skew=0.;
};

inline double TgSeatLift(const FTgSeat& St,double Tm)
{
    // Quick out of the heart, then an even rise, eased at the very tip.
    const double A=Sat(Tm/.30);
    const double E=1.-(1.-A)*(1.-A);
    const double Rise=St.H0+(St.H1-St.H0)*E+(St.H2-St.H1)*Sat((Tm-.18)/.82);
    return Rise-St.Tuck*Sm(.55,1.,Tm);
}

inline void TgSeatBlade(const FTgMantle& Mt,const FTgMer& Mr,const FTgSeat& St,FTgBlade& Bl)
{
    const double Ct=Cs(St.Turn1),Stt=Sn(St.Turn1);
    const double Unit=Mt.Pd->Unit;
    // Unfolded flat about the crown; far down the skirt the sideways part
    // is stretched back so that headings hold.
    const double Sm1=St.S0+St.Len*.5,Str=Sm1<.6?1.:Cl(Sm1/Mx(TgMerAt(Mr,Sm1).R,.2),1.,1.6);
    for(int32 K=0;K<=Bl.N+1;++K)
    {
        const double Tm=TgBladeT(Bl,K);
        const double U=St.Len*Tm,V=St.Bend*St.Len*Tm*Tm;
        const double Da=U*Ct-V*Stt,Db=U*Stt+V*Ct;
        double X=St.S0+Da,Y=Db*Str;
        const double Sx=Rt(X*X+Y*Y);
        if(Sx<1.e-6){X=1.;Y=0.;} else {X/=Sx;Y/=Sx;}
        const double Cu=St.Cu*X-St.Su*Y,Su=St.Su*X+St.Cu*Y;
        const FTgOn O=TgOnAt(Mt,Mr,Sx,Cu,Su);
        Bl.P[K]=O.At+O.Nr*((TgSeatLift(St,Tm)+Mt.Swell)*Unit);
        Bl.Up[K]=O.Nr;
        Bl.Mass[K]=O.Mass;
    }
    TgSizeBlade(Bl,St.HalfW*Unit,St.Skew);
    Bl.Rib=.011*Unit;
    // Edges dip about as the dome falls away beneath them.
    const FTgMerAt Mid1=TgMerAt(Mr,Sm1);
    // Curvature across the blade: none on a flat top, 1/R on a wall.
    Bl.Cup=Cl(.04+.55*St.HalfW*Mx(Mid1.Nr,0.)/Mx(Mid1.R,.3),.05,.16);
    TgFrameBlade(Bl,St.Roll);
}

constexpr double TgHeartIn=-.040;   // heart beneath the blades
constexpr double TgStalk=-.105;     // stalks end inside the heart

// Tone along the sections; Sx in arc length, the old skirt ends near 1.62.
inline double TgMantleTone(const FTgPad& Pd,double Sx)
{
    return TgPadTone(Pd,Sx/1.62)-.10*Sm(1.55,2.2,Sx);
}

// The closed heart: even, softly mottled foliage that backs every gap.
inline void TgLayHeart(FTgPlan& Pl,const FTgMantle& Mt,int32 Around,int32 Rows)
{
    const FTgPad& Pd=*Mt.Pd;
    const FTgMer& Mr=*Mt.Body;
    const double Whole=Mr.S[TgMerN],In1=(TgHeartIn+Mt.Swell)*Pd.Unit;
    const FTgOn O0=TgOnAt(Mt,Mr,0.,1.,0.),O1=TgOnAt(Mt,Mr,Whole,1.,0.);
    // The crown of the heart swells up to close the eye of the whorl.
    const int32 ITop=TgVert(Pl,O0.At+TgUp(In1+.035*Pd.Unit),TgUp(1.),TgLeafCol(Pl,TgMantleTone(Pd,.1)-.14,0.,1.));
    const int32 First=Pl.Mesh->P.Num();
    for(int32 J=0;J<Rows;++J)
    {
        // Rings spaced to follow the dome and the turn beneath it.
        static const double At4[4]={.36,.86,1.30,1.72},At5[5]={.30,.70,1.08,1.40,1.80},At6[6]={.26,.60,.93,1.24,1.52,1.90};
        const double Sx=Mn(Rows>=6?At6[J]:(Rows==5?At5[J]:At4[J]),Whole-.2);
        for(int32 K=0;K<Around;++K)
        {
            const double An=Pd.Phase+Turn*(K+.5*(J&1))/Around;
            const FTgOn O=TgOnAt(Mt,Mr,Sx,Cs(An),Sn(An));
            const double Var=PickS(Pd.Key,3000+J*32+K);
            TgVert(Pl,O.At+O.Nr*In1,O.Mass,TgLeafCol(Pl,TgMantleTone(Pd,Sx)-.17+.05*Var,.4*Var,1.));
        }
    }
    const int32 IBot=TgVert(Pl,O1.At-TgUp(In1),O1.Mass,TgLeafCol(Pl,TgMantleTone(Pd,Whole)-.17,0.,1.));
    for(int32 K=0;K<Around;++K)
    {
        const int32 K1=(K+1)%Around;
        TgFace(Pl,ITop,First+K1,First+K,false);
        for(int32 J=0;J+1<Rows;++J)
        {
            const int32 A=First+J*Around+K,B=First+J*Around+K1,C=B+Around,D=A+Around;
            if(J&1){TgFace(Pl,A,B,C,false);TgFace(Pl,A,C,D,false);}
            else {TgFace(Pl,A,B,D,false);TgFace(Pl,B,C,D,false);}
        }
        const int32 L0=First+(Rows-1)*Around;
        TgFace(Pl,IBot,L0+K,L0+K1,false);
    }
}

// Colour and character of one blade of a cushion.
inline void TgDressBlade(const FTgMantle& Mt,FTgBlade& Bl,double Sx,double Clump1,uint32 Key)
{
    const double J0=PickS(Key,21),J1=PickS(Key,22),J2=Pick(Key,23);
    Bl.Key=Key;
    Bl.Tone=TgMantleTone(*Mt.Pd,Sx)+.045*Clump1+.065*J0+(J2<.10?.07:(J2>.92?-.06:0.));
    Bl.Hue=.55*J1+.25*Clump1;
    Bl.Grad=.15;
    Bl.Back=-.09;
    Bl.Own=.30;
    Bl.Veil=.80;
}

// One loose tier of blades whose tips reach about STip along the section.
struct FTgTier
{
    double STip=1.,Len=.5,HalfW=.16;
    double Lift=0.,Rise=.065,Tuck=.012;
    double Wander=.22,Rag=.05,Clumps=.05;
    double StalkMax=9.;
    int32 Count=8,Bends=3,Salt=0;
    bool bWhorl=false;
};

inline void TgLayTier(FTgPlan& Pl,const FTgMantle& Mt,const FTgMer& Mr,const FTgTier& Tr)
{
    const FTgPad& Pd=*Mt.Pd;
    const double Step=Turn/Tr.Count;
    const double Spin=Pd.Phase+Tr.Salt*2.39996;
    for(int32 K=0;K<Tr.Count;++K)
    {
        const uint32 Key=Stir(Pd.Key^uint32(Tr.Salt*7919+K*104729+17));
        const double J0=PickS(Key,1),J1=PickS(Key,2),J2=PickS(Key,3),J3=PickS(Key,4),J4=PickS(Key,5),J5=PickS(Key,6);
        double An=Spin+Step*(K+.24*J0);
        // Gather a little here and loosen there.
        if(!Tr.bWhorl)An+=.07*Sn(2.*An+Mt.LobeC)+.035*Sn(3.*An+Mt.LobeA);
        FTgSeat St;
        St.Cu=Cs(An); St.Su=Sn(An);
        const double Cm=Tr.bWhorl?0.:TgClump(Mt,St.Cu,St.Su);
        St.Len=Tr.Len*(1.+.13*J1+.10*Cm);
        St.HalfW=Tr.HalfW*(1.+.10*J2+.05*Cm)*(1.+.4*(St.Len/Tr.Len-1.));
        const double Tip=Mn(Tr.STip+Tr.Rag*J3+Tr.Clumps*Cm+.5*(St.Len-Tr.Len),Tr.STip+.11);
        St.S0=Mn(Tip-St.Len,Tr.StalkMax);
        if(Tr.bWhorl)St.S0=.015+.02*(J3*.5+.5);
        St.Len=Tr.bWhorl?St.Len:Mx(Tip-St.S0,Tr.Len*.7);
        St.Turn1=Tr.bWhorl?.10*Mt.Hand+.10*J4:Tr.Wander*J4+.06*Mt.Hand;
        St.Bend=.07*J5;
        St.Skew=.07*PickS(Key,7);
        St.Roll=Mt.Hand*.07+.05*PickS(Key,8);
        St.H0=TgStalk;
        St.H1=.004+Tr.Lift+.004*J5;
        St.H2=Tr.Lift+Tr.Rise*(1.+.15*J2)+.010*Cm;
        St.Tuck=Tr.Tuck;
        if(Tr.bWhorl)
        {
            // Rooted shallow where they meet, neighbours at unlike heights.
            const double Lay=.009*(((K&1)*2+(K>>1))%4);
            St.H0=-.045; St.H1+=.010+Lay; St.H2+=Lay;
        }
        FTgBlade Bl;
        Bl.N=Tr.Bends;
        TgSeatBlade(Mt,Mr,St,Bl);
        TgDressBlade(Mt,Bl,St.S0+St.Len*.6,Cm,Key);
        TgLayBlade(Pl,Bl);
    }
}

// Fresh growth: a small open rosette standing a little off the crown.
inline void TgLayRosette(FTgPlan& Pl,const FTgMantle& Mt,int32 Count,double Size1,int32 Bends)
{
    const FTgPad& Pd=*Mt.Pd;
    const double Oa=Pd.Phase*1.7;
    const FTgOn O=TgOnAt(Mt,*Mt.Outer,.07,Cs(Oa),Sn(Oa));
    const FV Root=O.At+O.Nr*((Mt.Swell-.03)*Pd.Unit);
    for(int32 K=0;K<Count;++K)
    {
        const uint32 Key=Stir(Pd.Key^uint32(0x7f4a7c+K*6151));
        const double J0=PickS(Key,1),J1=PickS(Key,2),J2=PickS(Key,3);
        // Outer leaves first and flatter, the last two shorter and steeper.
        const bool bInner=K>=Count-2 && Count>3;
        const double An=Oa+(bInner?1.3+2.6*(K-(Count-2))+J0:Turn*(K+.2*J0)/(Count>3?Count-2:Count));
        const FV Wy=TgWay(Pd,Cs(An),Sn(An));
        const double El=(bInner?.62:.30)+.10*J1;
        const double L1=Size1*Pd.Unit*(bInner?.78:1.)*(1.+.12*J2);
        FTgBlade Bl;
        Bl.N=Bends;
        TgFreeBlade(Bl,Root+Wy*(.01*Pd.Unit),Wy+TgUp(El),TgUp(1.)-Wy*.4,L1,L1*.31,.10,-.16,0.05*J0,.10*J1);
        for(int32 I=0;I<=Bl.N+1;++I)Bl.Mass[I]=TgUnit(TgUp(1.)+Wy*(.25+.35*TgBladeT(Bl,I)),TgUp(1.));
        Bl.Key=Key; Bl.Tone=.80+.08*Pd.High+.04*J2+(bInner?.05:0.); Bl.Hue=.35+.3*J0;
        Bl.Grad=.16; Bl.Back=-.10; Bl.Own=.35; Bl.Veil=.8;
        Bl.Rib=.010*Pd.Unit;
        TgLayBlade(Pl,Bl);
    }
}

// Tiers, blades in the whorl on the crown and in each tier below it, blades
// beneath and in the rosette, the heart's cut, and how many of the lowest
// tiers take the finer four-bend blade (below 0: coarser upper tiers).
struct FTgCut { int32 Tiers,Whorl,Per[4],Under,Rosette,Around,Rows,Fine; };

inline const FTgCut& TgCutOf(int32 Grade,int32 Kind)
{
    static const FTgCut Cuts[9]={
        {5,6,{11,16,20,21}, 18,6, 16,6,1},
        {4,6,{12,17,20,0},  15,5, 14,5,0},
        {4,5,{11,16,18,0},  9,4,  12,5,0},
        {4,5,{11,16,18,0},  9,4,  12,5,0},
        {4,5,{10,15,17,0},  7,3,  12,4,0},
        {4,5,{9,14,16,0},   6,3,  10,4,0},
        {4,5,{11,16,18,0},  9,4,  12,4,0},
        {4,5,{10,15,17,0},  8,3,  10,4,0},
        {4,5,{9,14,16,0},   7,3,  10,4,0}};
    return Cuts[TgMin(Grade,2)*3+TgMin(Kind,2)];
}

inline void TgLayPad(FTgPlan& Pl,const FTgPad& Pd,const FTgMer& Outer,const FTgMer& Body,const FTgCut& Ct)
{
    FTgMantle Mt;
    Mt.Pd=&Pd; Mt.Outer=&Outer; Mt.Body=&Body;
    Mt.LobeA=Pick(Pd.Key,31)*Turn; Mt.LobeB=Pick(Pd.Key,32)*Turn; Mt.LobeC=Pick(Pd.Key,33)*Turn;
    Mt.Hand=Pick(Pd.Key,7)<.5?-1.:1.;
    TgLayHeart(Pl,Mt,Ct.Around,Ct.Rows);

    // Each tier laps the next by a little under half a blade; blades are
    // as broad as their spacing asks.
    const int32 Nt=Ct.Tiers;
    const double Lx=Nt>=5?.55:(Nt==4?.65:.80),Hem=1.60,First=.80*Lx;
    const double Stp=(Hem-First)/(Nt-1);
    for(int32 I=Nt-1;I>=0;--I)
    {
        const double F1=I/double(Nt-1);
        const bool bHem=I==Nt-1;
        FTgTier Tr;
        Tr.STip=First+Stp*I; Tr.Len=I==0?First:Lx*Lerp(.94,1.05,F1);
        Tr.Count=I==0?Ct.Whorl:Ct.Per[I-1]; Tr.Salt=I+1;
        Tr.bWhorl=I==0;
        const double Girth=Turn*TgMerAt(Outer,Tr.STip-Tr.Len*.45).R;
        Tr.HalfW=I==0?Tr.Len*(Ct.Whorl>5?.36:.40):Cl(.5*1.25*Girth*(.5*(Pd.Long+Pd.Wide))/Tr.Count,Tr.Len*.27,Tr.Len*.38);
        Tr.Bends=Ct.Fine<0?(bHem?3:2):(I>Nt-1-Ct.Fine?4:3);
        Tr.Wander=bHem?.16:.24;
        Tr.Rag=Tr.Len*(bHem?.08:.07);
        Tr.Clumps=Lerp(.02,.07,F1);
        Tr.Rise=Lerp(.070,.080,F1);
        Tr.Tuck=bHem?.025:.012;
        Tr.Lift=I==0?.006:0.;
        Tr.StalkMax=1.22;
        TgLayTier(Pl,Mt,Outer,Tr);
    }

    if(Ct.Rosette>0)TgLayRosette(Pl,Mt,Ct.Rosette,Nt>=5?.40:.44,Nt>=4?3:2);

    // Beneath: an inner skirt hanging inside the hem and, on the fuller
    // cushions, a second rank lying in under the belly.
    const double Split=Body.S[TgMerSplit];
    const int32 N2=Ct.Under>=14?Ct.Under/3:0,N1=Ct.Under-N2;
    for(int32 K=0;K<Ct.Under;++K)
    {
        const bool bIn=K>=N1;
        const int32 I=bIn?K-N1:K,Num=bIn?N2:N1;
        const uint32 Key=Stir(Pd.Key^uint32(0x3c6ef3+K*40503));
        const double J0=PickS(Key,1),J1=PickS(Key,2),J2=PickS(Key,3);
        const double An=Pd.Phase+(bIn?4.1:1.7)+Turn*(I+.3*J0)/Num,Cu=Cs(An),Su=Sn(An);
        const FV Wy=TgWay(Pd,Cu,Su),Ac(-Wy.Y,Wy.X,0.);
        FTgBlade Bl;
        if(!bIn)
        {
            const FTgOn O=TgOnAt(Mt,Body,Split+.16+.05*J1,Cu,Su);
            const double L1=Pd.Unit*.31*Pd.Tall*(1.+.15*J2);
            const double W1=Cl(Pd.Unit*.6*Turn*.86/Num,L1*.30,L1*.40);
            Bl.N=3;
            const FV Dir=Wy*(-.30+.12*J1)+Ac*(.25*J0)-TgUp(1.);
            TgFreeBlade(Bl,O.At-O.Nr*(.06*Pd.Unit)+TgUp(.03*Pd.Unit),Dir,Wy-TgUp(.3),L1,W1,.08,-.12,.05*J1,.12*J2);
            for(int32 J=0;J<=Bl.N+1;++J)Bl.Mass[J]=TgUnit(Wy+TgUp(.10-.25*TgBladeT(Bl,J)),Wy);
            TgDressBlade(Mt,Bl,1.72,0.,Key);
        }
        else
        {
            // Grows outward from beside the bough and nods below the belly.
            const FTgOn O=TgOnAt(Mt,Body,Split+.78+.06*J1,Cu,Su);
            const double L1=Pd.Unit*.40*(1.+.12*J2);
            Bl.N=2;
            const FV Dir=Wy+Ac*(.3*J0)-TgUp(.42+.10*J1);
            TgFreeBlade(Bl,O.At+TgUp(.07*Pd.Unit),Dir,Wy*.4-TgUp(1.),L1,L1*.36,.10,-.08,.05*J1,.10*J2);
            for(int32 J=0;J<=Bl.N+1;++J)Bl.Mass[J]=TgUnit(Wy*.8-TgUp(.45),Wy);
            TgDressBlade(Mt,Bl,1.95,0.,Key);
        }
        Bl.Rib=.010*Pd.Unit;
        TgLayBlade(Pl,Bl);
    }
}

// ------------------------------------------------------------ far cushion
// The same cushion from afar: one closed body on the same surface, its
// skirt gathered into soft lobes. 2*Around*3 triangles.
inline void TgLayFarPad(FTgPlan& Pl,const FTgPad& Pd,int32 Around)
{
    FTgBody Bd;
    Bd.Around=Around; Bd.Rows=3;
    Bd.Top=Pd.Ctr+TgUp((TgProfZ(0.)*Pd.Tall+.10)*Pd.Unit);
    Bd.TopC=TgTone(Pl,TgPadTone(Pd,.05)+.08);
    Bd.Bot=Pd.Ctr+TgUp(-.27*Pd.Tall*Pd.Unit);
    Bd.BotC=TgTone(Pl,.22);
    for(int32 K=0;K<Around;++K)
    {
        const double An=Pd.Phase+Turn*K/Around,Cu=Cs(An),Su=Sn(An);
        const FV Wy=TgWay(Pd,Cu,Su);
        const double Alt=(K&1)?-1.:1.;
        const double Var=PickS(Pd.Key,500+K);
        const double Q0=.27,Q1=.60+.02*Alt,Q2=.93+.06*Alt+.02*Var;
        Bd.At[0][K]=TgAt(Pd,Cu,Su,Q0,.08);
        Bd.At[1][K]=TgAt(Pd,Cu,Su,Q1,.10+.015*Alt);
        Bd.At[2][K]=TgAt(Pd,Cu,Su,Q2,.09+.05*Alt);
        Bd.Nr[0][K]=TgUnit(TgNrm(Pd,Cu,Su,Q0)+TgUp(.30),TgUp(1.));
        Bd.Nr[1][K]=TgUnit(TgNrm(Pd,Cu,Su,Q1)+TgUp(.25),Wy);
        Bd.Nr[2][K]=TgUnit(Wy+TgUp(.15),Wy);
        Bd.Col[0][K]=TgTone(Pl,TgPadTone(Pd,.30)+.03+.05*Var);
        Bd.Col[1][K]=TgTone(Pl,TgPadTone(Pd,.60)+.01+.07*Var);
        Bd.Col[2][K]=TgTone(Pl,TgPadTone(Pd,.88)+.06*Alt);
    }
    TgLayBody(Pl,Bd);
}

// ------------------------------------------------------------ cascades
// The hanging course of a cascade from the lip down, walked by length.
constexpr int32 TgSteps=16;
struct FTgPath
{
    FV At[TgSteps+1];
    double Len[TgSteps+1];
};
struct FTgStn { FV At,Dn,Ac,Fc; };

inline void TgMakePath(const FTgFall& Fl1,FTgPath& Pa)
{
    for(int32 K=0;K<=TgSteps;++K)
    {
        Pa.At[K]=TgSpline(Fl1.Kn,TgKnots,.33+.67*K/TgSteps);
        Pa.Len[K]=K==0?0.:Pa.Len[K-1]+TgLen(Pa.At[K]-Pa.At[K-1]);
    }
}
// Station at a share of the hanging length; beyond 1 it runs straight on.
inline FTgStn TgStnAt(const FTgPath& Pa,double Sh)
{
    const double Goal=Mx(Sh,0.)*Pa.Len[TgSteps];
    int32 K=0;
    while(K<TgSteps-1 && Pa.Len[K+1]<Goal)++K;
    const double Sg=Mx(Pa.Len[K+1]-Pa.Len[K],1.e-6);
    FTgStn St;
    St.At=Pa.At[K]+(Pa.At[K+1]-Pa.At[K])*((Goal-Pa.Len[K])/Sg);
    const FV A0=Pa.At[K>0?K-1:0],A1=Pa.At[TgMin(K+2,TgSteps)];
    St.Dn=TgUnit(A1-A0,TgUp(-1.));
    St.Ac=TgUnit(FV(0.,1.,0.)-St.Dn*St.Dn.Y,FV(0.,1.,0.));
    St.Fc=TgUnit(St.Dn^St.Ac,FV(1.,0.,0.));
    return St;
}
// Half breadth of the cascade along its length.
inline double TgFallW(const FTgFall& Fl1,double Sh){return Fl1.Wide*Lerp(1.,.30,Sat(Sh))*(1.-.25*Sm(.6,1.,Sh));}
inline FV TgFallRoot(const FTgFall& Fl1){return Fl1.Kn[0]+(Fl1.Kn[1]-Fl1.Kn[0])*.45-TgUp(.06);}

// Tapering four-sided core from a root buried in the perch, over the lip
// and down the course to a point. Lobe swells its edges by turns.
// 8*Segs+4 triangles.
inline void TgFallCore(FTgPlan& Pl,const FTgFall& Fl1,const FTgPath& Pa,int32 Segs,double Girth,double Deep,double Lobe,double End)
{
    const int32 First=Pl.Mesh->P.Num();
    const bool bShow=Lobe>0.;
    for(int32 J=0;J<=Segs;++J)
    {
        const double Sh=J==0?0.:End*(J-1)/double(Segs-1);
        FTgStn St=TgStnAt(Pa,Sh);
        if(J==0)
        {
            St.At=TgFallRoot(Fl1);
            St.Dn=TgUnit(TgStnAt(Pa,0.).At-St.At,FV(1.,0.,0.));
            St.Ac=TgUnit(FV(0.,1.,0.)-St.Dn*St.Dn.Y,FV(0.,1.,0.));
            St.Fc=TgUnit(St.Dn^St.Ac,TgUp(1.));
        }
        const double Wd=TgFallW(Fl1,Sh)*Girth*(J==0?.6:1.),Th=Deep*Lerp(1.,.6,Sh);
        for(int32 K=0;K<4;++K)
        {
            const double Ca=K==0?1.:(K==2?-1.:0.),Sa=K==1?1.:(K==3?-1.:0.);
            const double Sw=(J>0 && Ca!=0.)?1.+(((J+(K==0?1:0))&1)?Lobe:-Lobe):1.;
            const FV Off=St.Ac*(Ca*Wd*Sw)+St.Fc*(Sa*Th);
            const double Tn=bShow?Lerp(.66,.40,Sh)+.10*Sa+(Sw>1.?.06:0.):Lerp(.24,.14,Sh);
            TgVert(Pl,St.At+Off,TgUnit(St.Ac*Ca+St.Fc*Sa+TgUp(.35),St.Fc),TgTone(Pl,Tn));
        }
    }
    const FTgStn Last=TgStnAt(Pa,bShow?1.04:End+.06);
    const int32 IEnd=TgVert(Pl,Last.At,Last.Dn+Last.Fc*.5,TgTone(Pl,bShow?.40:.12));
    for(int32 J=0;J<=Segs;++J)
    {
        const FV C0=(Pl.Mesh->P[First+J*4]+Pl.Mesh->P[First+J*4+1]+Pl.Mesh->P[First+J*4+2]+Pl.Mesh->P[First+J*4+3])*.25;
        for(int32 K=0;K<4;++K)
        {
            const int32 Ia=First+J*4+K,Ib=First+J*4+(K+1)%4;
            const FV Hint=(Pl.Mesh->P[Ia]+Pl.Mesh->P[Ib])*.5-C0;
            if(J<Segs){Pl.Mesh->Tri(Ia,Ib,Ib+4,Hint);Pl.Mesh->Tri(Ia,Ib+4,Ia+4,Hint);}
            else Pl.Mesh->Tri(Ia,Ib,IEnd,Hint);
        }
    }
}

// The same course with its heading eased between samples. Dst is a length
// along it.
inline FTgStn TgGlide(const FTgPath& Pa,double Dst)
{
    FTgStn St;
    const double Dq=Mx(Dst,0.);
    int32 K=0;
    while(K<TgSteps-1 && Pa.Len[K+1]<Dq)++K;
    const double F1=(Dq-Pa.Len[K])/Mx(Pa.Len[K+1]-Pa.Len[K],1.e-6);
    St.At=Pa.At[K]+(Pa.At[K+1]-Pa.At[K])*F1;
    const FV D0=TgUnit(Pa.At[K+1]-Pa.At[K>0?K-1:0],TgUp(-1.));
    const FV D1=TgUnit(Pa.At[TgMin(K+2,TgSteps)]-Pa.At[K],D0);
    St.Dn=TgUnit(D0+(D1-D0)*Sat(F1),D0);
    St.Ac=TgUnit(FV(0.,1.,0.)-St.Dn*St.Dn.Y,FV(0.,1.,0.));
    St.Fc=TgUnit(St.Dn^St.Ac,FV(1.,0.,0.));
    return St;
}

// A loose spray of blades from one buried root. Bearings in radians from
// +X; Hang lets those that reach out over the drop nod down.
inline void TgSpray(FTgPlan& Pl,const FV& Root,int32 Count,double Mid,double Arc,double Len,double Lift,double Hang,double Tn,int32 Bends,uint32 Key)
{
    for(int32 K=0;K<Count;++K)
    {
        const uint32 Ky=Stir(Key^uint32(K*2654435+11));
        const double J0=PickS(Ky,1),J1=PickS(Ky,2),J2=PickS(Ky,3);
        // Two ranks: every other blade shorter and steeper, riding above.
        const bool bHigh=(K&1)!=0;
        const double Fk=Count>1?(K+.5)/Count*2.-1.:0.;
        const double An=Mid+Fk*Arc+.20*J0;
        const FV Wy(Cs(An),Sn(An),0.);
        const double Nod=Hang*Sat(Wy.X*1.2);
        const double Up1=Lift+(bHigh?.38:0.)+.10*J1-Nod;
        const double L1=Len*(1.+.16*J1)*(bHigh?.80:1.);
        FTgBlade Bl;
        Bl.N=Bends;
        TgFreeBlade(Bl,Root+Wy*(Len*.06)+TgUp(bHigh?Len*.05:0.),Wy+TgUp(Up1),TgUp(1.)+Wy*.35,L1,L1*(.31+.03*J2),.14,-.20-.12*Nod,.08*J2,.12*J0);
        for(int32 I=0;I<=Bl.N+1;++I)Bl.Mass[I]=TgUnit(TgUp(1.)+Wy*(.35+.5*TgBladeT(Bl,I)),TgUp(1.));
        Bl.Key=Ky; Bl.Tone=Tn+(bHigh?.07:0.)+.06*J0; Bl.Hue=.5*J2; Bl.Grad=.16; Bl.Own=.35;
        TgLayBlade(Pl,Bl);
    }
}

// Half breadth and depth of the leafy spindle inside a near cascade.
inline double TgSpindleW(const FTgFall& Fl1,double Sh){return .62*TgFallW(Fl1,Sh)+.012;}
inline double TgSpindleD(const FTgFall& Fl1,double Sh){return Lerp(.075,.030,Sat(Sh))*(Fl1.Wide/.27);}

// The spindle runs straight between every Stride-th sample of the course;
// this finds its axis so that stalks stay rooted in it.
inline FV TgSpindleAt(const FTgPath& Pa,int32 Stride,double Dst,FTgStn& St)
{
    St=TgGlide(Pa,Dst);
    int32 K=0;
    while(K+Stride<TgSteps && Pa.Len[K+Stride]<Dst)K+=Stride;
    const int32 K1=TgMin(K+Stride,TgSteps);
    const double F1=Sat((Dst-Pa.Len[K])/Mx(Pa.Len[K1]-Pa.Len[K],1.e-6));
    return Pa.At[K]+(Pa.At[K1]-Pa.At[K])*F1;
}

// 10*Rings+5 triangles; open only at the root buried in the perch.
inline void TgLaySpindle(FTgPlan& Pl,const FTgFall& Fl1,const FTgPath& Pa,int32 Stride,int32 Rings)
{
    constexpr int32 Sides=5;
    const double Whole=Mx(Pa.Len[TgSteps],.1);
    const int32 First=Pl.Mesh->P.Num();
    const FV Root=TgFallRoot(Fl1);
    for(int32 J=-1;J<Rings;++J)
    {
        const int32 Kp=J<0?0:J*Stride;
        FTgStn St=TgGlide(Pa,Pa.Len[Kp]);
        const double Sh=Pa.Len[Kp]/Whole;
        if(J<0)
        {
            St.At=Root;
            St.Dn=TgUnit(Pa.At[0]-Root,FV(1.,0.,0.));
            St.Ac=TgUnit(FV(0.,1.,0.)-St.Dn*St.Dn.Y,FV(0.,1.,0.));
            St.Fc=TgUnit(St.Dn^St.Ac,TgUp(1.));
        }
        const double Wd=TgSpindleW(Fl1,Sh)*(J<0?.6:1.),Th=TgSpindleD(Fl1,Sh);
        for(int32 K=0;K<Sides;++K)
        {
            const double An=Turn*K/Sides;
            const FV Rd=St.Fc*Cs(An)+St.Ac*Sn(An);
            const FV Off=St.Ac*(Sn(An)*Wd)+St.Fc*(Cs(An)*Th);
            TgVert(Pl,St.At+Off,Rd+TgUp(.4),TgLeafCol(Pl,Lerp(.40,.28,Sh)+.05*PickS(Fl1.Key,700+J*8+K),0.,1.));
        }
    }
    const int32 Ke=TgMin(Rings*Stride,TgSteps);
    const FTgStn End=TgGlide(Pa,Mn(Pa.Len[Ke],Pa.Len[(Rings-1)*Stride]+.10));
    const int32 IEnd=TgVert(Pl,End.At,End.Dn+End.Fc,TgLeafCol(Pl,.28,0.,1.));
    for(int32 J=0;J<=Rings;++J)
    {
        FV C0(0.,0.,0.);
        for(int32 K=0;K<Sides;++K)C0=C0+Pl.Mesh->P[First+J*Sides+K];
        C0=C0*(1./Sides);
        for(int32 K=0;K<Sides;++K)
        {
            const int32 Ia=First+J*Sides+K,Ib=First+J*Sides+(K+1)%Sides;
            const FV Hint=(Pl.Mesh->P[Ia]+Pl.Mesh->P[Ib])*.5-C0;
            if(J<Rings){Pl.Mesh->Tri(Ia,Ib,Ib+Sides,Hint);Pl.Mesh->Tri(Ia,Ib+Sides,Ia+Sides,Hint);}
            else Pl.Mesh->Tri(Ia,Ib,IEnd,Hint);
        }
    }
}

// Blades of a cascade, of its head, and their bends: grade by length.
struct FTgFallCut { int32 Blades,Head,Bends; };

inline void TgLayFall(FTgPlan& Pl,const FTgFall& Fl1)
{
    FTgPath Pa;
    TgMakePath(Fl1,Pa);
    const double Whole=Mx(Pa.Len[TgSteps],.1);
    if(Pl.bDistant)
    {
        TgFallCore(Pl,Fl1,Pa,Fl1.bLong?4:3,1.2,.12,.25,.80);
        return;
    }
    static const FTgFallCut Cuts[6]={{28,8,3},{17,6,3},{17,5,3},{12,4,2},{16,5,3},{12,4,2}};
    const FTgFallCut& Ct=Cuts[TgMin(Pl.Grade,2)*2+(Fl1.bLong?0:1)];
    // Blade length follows from how many there are to clothe the course.
    const double Len=Cl(Rt(Whole*Fl1.Wide*2.6/Ct.Blades)*1.6,.28,.46);
    const int32 Stride=2;
    int32 Rings=2;
    while(Rings*Stride<=TgSteps-Stride && Pa.Len[Rings*Stride]<Whole-Len*.70)++Rings;
    const double Reach=Pa.Len[(Rings-1)*Stride];
    TgLaySpindle(Pl,Fl1,Pa,Stride,Rings);

    // Bearings about the spindle, 0 straight out from the rock. The shares
    // crowd toward the head, where the cascade is broad.
    static const double Fan[8]={-.50,.75,.10,-1.30,1.35,-.15,1.90,-1.75};
    const int32 Turn0=int32(Pick(Fl1.Key,3)*8.);
    const double Flip=Pick(Fl1.Key,4)<.5?-1.:1.;
    for(int32 K=0;K<Ct.Blades;++K)
    {
        const uint32 Ky=Stir(Fl1.Key^uint32(K*7919+101));
        const double J0=PickS(Ky,1),J1=PickS(Ky,2),J2=PickS(Ky,3),J3=PickS(Ky,4);
        const bool bLast=K==Ct.Blades-1;
        const double U=(K+.5+.35*J0)/Ct.Blades;
        // Inverse of a density falling off evenly down the course.
        const double Sh=bLast?1.:(1.-Rt(1.-.91*Sat(U)))/.70;
        const double Dst=Sat(Sh)*Reach;
        const double Along=Dst/Whole;
        const double Az=bLast?.15*J1:Flip*((K>>3)&1?-1.:1.)*Fan[(K+Turn0+(K>>3)*3)&7]*(1.-.40*Sm(.5,1.,Along))+.22*J1;
        const double Ca=Cs(Az),Sa=Sn(Az);
        const double Wd=TgSpindleW(Fl1,Along),Th=TgSpindleD(Fl1,Along);
        const double L1=Len*Lerp(1.08,.84,Along)*(1.+.14*J2);
        // Tips spread sideways and stand off the spindle.
        const double Splay=(bLast?.10:.16+.26*(1.-Along))*(1.+.35*J3);
        const double Lean2=Sa*1.1+.22*J0*(1.-Ab(Sa));
        const double Off0=.022+.030*Th/.075,Off1=Off0+.030+.015*J3;
        const double Run1=L1*(1.-.5*Splay*Ab(Sa));
        FTgBlade Bl;
        Bl.N=Ct.Bends;
        for(int32 I=0;I<=Bl.N+1;++I)
        {
            const double Tm=TgBladeT(Bl,I),Di=Dst+Run1*Tm;
            FTgStn St;
            FV Ctr=TgSpindleAt(Pa,Stride,Di,St);
            if(Di>Reach)Ctr=TgGlide(Pa,Di).At;
            const double Wi=TgSpindleW(Fl1,Di/Whole),Ti=TgSpindleD(Fl1,Di/Whole);
            // Stalk inside the spindle, blade just proud of it.
            const double Off=Lerp(Off0*.6,Off1,Tm)+.010*Sn(3.14159265*Tm);
            const double Xs=I==0?Sa*Wi*.55:Sa*(Mx(Wi,Wd*.8)*.85+Off)+Lean2*L1*Splay*Tm*1.2;
            const double Xf=I==0?Ca*Ti*.55:Ca*(Ti+Off)+.012;
            Bl.P[I]=Ctr+St.Ac*Xs+St.Fc*Xf;
            const FV Rd=TgUnit(St.Fc*(Ca+.35)+St.Ac*(Sa*.85),St.Fc);
            Bl.Up[I]=Rd;
            Bl.Mass[I]=TgUnit(Rd+St.Fc*.4+TgUp(.55),St.Fc);
        }
        TgSizeBlade(Bl,L1*(.32+.03*J1),.06*J0);
        Bl.Rib=L1*.028; Bl.Cup=.12;
        TgFrameBlade(Bl,.18*J3+(Sa>0.?.08:-.08));
        Bl.Key=Ky; Bl.Tone=Lerp(.66,.46,Along)+.07*J2-.06*Ab(Sa); Bl.Hue=.5*J3; Bl.Grad=.15; Bl.Own=.35;
        TgLayBlade(Pl,Bl);
    }
    // The head of the cascade, spread over the lip.
    TgSpray(Pl,Pa.At[0]-TgUp(.03),Ct.Head,0.,2.5,Len*1.12,.42,.62,.70,Ct.Bends,Fl1.Key^0x77u);
}

// A low closed mound of foliage seated in the ground.
inline void TgMound(FTgPlan& Pl,const FV& Ctr,double Rad,double Ht,int32 Around,double Tn,uint32 Key)
{
    FTgBody Bd;
    Bd.Around=Around; Bd.Rows=2;
    Bd.Top=Ctr+TgUp(Ht); Bd.TopC=TgTone(Pl,Tn+.12);
    Bd.Bot=Ctr-TgUp(.30); Bd.BotC=TgTone(Pl,.05);
    const double Ph=Pick(Key,1)*Turn;
    for(int32 K=0;K<Around;++K)
    {
        const double An=Ph+Turn*K/Around,Var=PickS(Key,10+K);
        const FV Wy(Cs(An),Sn(An),0.);
        const double R1=Rad*(1.+.10*Var);
        Bd.At[0][K]=Ctr+Wy*(R1*.68)+TgUp(Ht*.80);
        Bd.Nr[0][K]=TgUnit(Wy*.6+TgUp(1.),TgUp(1.));
        Bd.Col[0][K]=TgTone(Pl,Tn+.05*Var);
        Bd.At[1][K]=Ctr+Wy*R1+TgUp(Ht*(.22+.10*Var));
        Bd.Nr[1][K]=TgUnit(Wy+TgUp(.25),Wy);
        Bd.Col[1][K]=TgTone(Pl,Tn-.25+.05*Var);
    }
    TgLayBody(Pl,Bd);
}

// ------------------------------------------------------------ entry
inline void TgBegin(FTgPlan& Pl,FBush& Bu)
{
    const FRootFrame& Fm=Bu.F;
    Pl.Mesh=&Bu.M; Pl.Frame=&Bu.F; Pl.bDistant=Fm.bFar;
    Pl.BackRoom=Cl(Fm.Back,.05,3.);
    Pl.LipRoom=Cl(Fm.Lip,.05,2.5);
    Pl.SideRoom=Cl(Fm.Girth,.5,3.);
    Pl.WallLean=Cl(Fm.Lean,0.,1.5);
    Pl.Key=Stir(Fm.Seed^0x6a09e667u);
    Pl.bMirror=((Fm.Out^Fm.Side)|FV(0.,0.,1.))<0.;
    for(int32 K=0;K<TgKnots;++K)Pl.Bole[K]=FV(0.,0.,0.);
    TgPaint(Pl,Bu);
}

inline void Raise(FBush& Bu)
{
    if(!(Bu.F.Size>1.e-4))return;
    FTgPlan Pl;
    TgBegin(Pl,Bu);
    TgPlanTree(Pl,Bu);
    const FV Hc=Pl.Pads[0].Ctr;
    Bu.Heart=Bu.F.World(Hc.X*.5,Hc.Y*.5,Hc.Z*.6);

    TgLayBole(Pl);
    if(Pl.bDistant)
    {
        for(int32 K=0;K<Pl.PadNum;++K)
        {
            if(K>0)TgLayBough(Pl,Pl.Pads[K],false);
            TgLayFarPad(Pl,Pl.Pads[K],8);
        }
        for(int32 K=0;K<Pl.FallNum;++K)TgLayFall(Pl,Pl.Falls[K]);
        return;
    }
    TgLayRoots(Pl);
    FTgMer Outer,Body;
    TgMerBuild(Outer,false);
    TgMerBuild(Body,true);
    if(Pl.Grade<2)TgLayCrownForks(Pl,Pl.Pads[0],2);
    for(int32 K=0;K<Pl.PadNum;++K)
    {
        const FTgPad& Pd=Pl.Pads[K];
        if(K>0)TgLayBough(Pl,Pd,Pl.Grade==0 && K<3);
        TgLayPad(Pl,Pd,Outer,Body,TgCutOf(Pl.Grade,Pd.Kind));
    }
    for(int32 K=0;K<Pl.FallNum;++K)TgLayFall(Pl,Pl.Falls[K]);
    if(Pl.Grade==0)
    {
        // A low sprig on the lip between the cascades ties them together.
        const double X0=Pl.LipRoom*.72,Y0=.03*Pl.Hand;
        TgSpray(Pl,FV(X0,Y0,TgShelf(Pl,X0)-.06),6,0.,1.9,.32,.70,.55,.62,3,Pl.Key^0x3bu);
    }
}

// Young tea on the small knuckles beside a pocket.
inline void Sapling(FBush& Bu)
{
    if(!(Bu.F.Size>1.e-4))return;
    FTgPlan Pl;
    TgBegin(Pl,Bu);
    Bu.Heart=Bu.F.World(0.,0.,.3);
    const double Sc=Bu.Dice.In(.88,1.12),Ph=Bu.Dice.In(-.3,.3),Tn=.60+Bu.Dice.Pm(.06);
    const FV Ctr(.05,0.,0.);
    if(Pl.bDistant)
    {
        TgMound(Pl,Ctr,.70*Sc,.56*Sc,6,Tn,Pl.Key);
        return;
    }
    // One small cushion of the same leafage, seated in the ground.
    static const FTgCut Ct={3,5,{8,11,0,0},0,3,8,4,-1};
    FTgMer Outer,Body;
    TgMerBuild(Outer,false);
    TgMerBuild(Body,true);
    FTgPad Pd;
    Pd.Unit=.60*Sc; Pd.Tall=1.12; Pd.Long=1.04; Pd.Wide=1.04; Pd.Rear=.18; Pd.TiltZ=-.04;
    Pd.Ctr=Ctr+TgUp(.17*Sc);
    TgAim(Pd,FV(Cs(Ph),Sn(Ph),0.));
    Pd.W2c=.05; Pd.W3s=.05; Pd.Phase=Ph*7.; Pd.High=.6; Pd.Tint=Tn-.62; Pd.Kind=2; Pd.Key=Pl.Key;
    TgLayPad(Pl,Pd,Outer,Body,Ct);
}
}
#endif
