// Snowcap Ridge cliff pines. Included by NightScarpFlora.inl inside
// ShoalArt::Kit::Flora, after FBush.
//
// A pine is planned once in its own frame, in local units (X out from the
// wall, Y along it, Z up), which FRootFrame::World turns into metres. The
// plan reads only the plant's shared dice, so near and far builds agree.
//
// The canopy is a handful of overlapping plumes on short boughs. Each plume
// is a shaded heart clothed in layered sprays, every spray a feathered fan
// of slender curved needle tufts combed by the wind, under a thick pillow
// of snow. Heart, sprays and snow all follow one envelope.
#ifndef NIGHT_SNOW_BOUGHS_INL
#define NIGHT_SNOW_BOUGHS_INL

namespace SnowPine
{
constexpr int32 KnotCap=6;
constexpr int32 PadCap=6;
constexpr int32 BoleCap=2;
constexpr int32 RingCap=20;
constexpr int32 SideCap=16;

enum EPineHabit { HabitMantled=0, HabitCombed=1, HabitForked=2, HabitReaching=3, HabitTiered=4, HabitTotal=5 };

inline int32 LesserOf(int32 Ia,int32 Ib){return Ia<Ib?Ia:Ib;}
inline FV Up3(double Pz){return FV(0.,0.,Pz);}
inline FV Safe3(const FV& Vec,const FV& Else)
{
    const FV Res=Vec.GetSafeNormal();
    return Res.IsNearlyZero()?Else:Res;
}
inline FV Flat3(const FV& Vec,const FV& Else){return Safe3(FV(Vec.X,Vec.Y,0.),Else);}
inline double Len3(const FV& Vec){return Rt(Vec.SizeSquared());}
inline FV Bezier3(const FV& Pa,const FV& Pb,const FV& Pc,const FV& Pd,double Tm)
{
    const FV Ab1=Pa+(Pb-Pa)*Tm,Bc1=Pb+(Pc-Pb)*Tm,Cd1=Pc+(Pd-Pc)*Tm;
    const FV Abc=Ab1+(Bc1-Ab1)*Tm,Bcd=Bc1+(Cd1-Bc1)*Tm;
    return Abc+(Bcd-Abc)*Tm;
}
// Control point that carries a quadratic curve through Mid1 halfway.
inline FV Through(const FV& Pa,const FV& Mid1,const FV& Pb){return Mid1*2.-(Pa+Pb)*.5;}

// ------------------------------------------------------------ the plan
struct FBole
{
    FV Knot[KnotCap];
    int32 Num=0;
    double R0=.2,R1=.06;
};

inline FV BoleAt(const FBole& Bo,double Tm)
{
    const int32 Segs=Bo.Num-1;
    const double Along=Cl(Tm,0.,1.)*Segs;
    const int32 Ix=LesserOf(int32(Along),Segs-1);
    const double Wt=Along-Ix,W2=Wt*Wt,W3=W2*Wt;
    const FV Ka=Bo.Knot[Ix>0?Ix-1:0],Kb=Bo.Knot[Ix],Kc=Bo.Knot[Ix+1],Kd=Bo.Knot[LesserOf(Ix+2,Segs)];
    return (Kb*2.+(Kc-Ka)*Wt+(Ka*2.-Kb*5.+Kc*4.-Kd)*W2+(Kb*3.-Ka-Kc*3.+Kd)*W3)*.5;
}
// How far along the bole it has climbed to Height.
inline double BoleClimb(const FBole& Bo,double Height)
{
    double TPrev=0.,ZPrev=Bo.Knot[0].Z;
    for(int32 K=1;K<=32;++K)
    {
        const double TNow=K/32.,ZNow=BoleAt(Bo,TNow).Z;
        if(ZNow>=Height)return Lerp(TPrev,TNow,Sat((Height-ZPrev)/Mx(ZNow-ZPrev,1.e-6)));
        TPrev=TNow; ZPrev=ZNow;
    }
    return 1.;
}

// One plume of foliage. Angles run anticlockwise from AxU, the way the
// plume streams, toward AxV.
struct FBoughPad
{
    FV Ctr=FV(0.,0.,0.),AxU=FV(1.,0.,0.),AxV=FV(0.,1.,0.);
    FV Hold=FV(0.,0.,0.);       // where the bough leaves its bole
    double Len=.6,Wid=.55;
    double Ahead=.15,Rear=.1;   // drawn out toward +U, drawn in toward -U
    double Dome=.2,Fall=.32;
    double Comb=0.;             // how strongly the wind draws it out
    double Shear=0.;
    double Phase=0.;
    double Cover=.6,Load=.14;   // reach and depth of snow
    double Bared=0.;            // snow swept back off the lee side
    double High=.5;             // 0 lowest in the tree, 1 the crown
    double Gauge=.09;           // radius of the bough
    double HoldT=0.;            // and how far along the bole that is
    double Sag=.12;
    int32 BoleIx=0;
    bool bCrown=false;
    uint32 Key=0;
};

inline double PadUnit(const FBoughPad& Pd){return (Pd.Len+Pd.Wid)/1.16;}
inline double PadAlong(const FBoughPad& Pd,double Ca)
{
    return Pd.Len*(1.+Pd.Ahead*(.5+.5*Ca)-Pd.Rear*(.5-.5*Ca));
}
inline FV PadFlat(const FBoughPad& Pd,double Ang,double Rad)
{
    const double Ca=Cs(Ang),Sa=Sn(Ang);
    const double Wob=(1.+.07*Sn(3.*Ang+Pd.Phase)+.05*Sn(2.*Ang+1.7*Pd.Phase))*Rad;
    return Pd.AxU*(PadAlong(Pd,Ca)*Ca*Wob)+Pd.AxV*(Pd.Wid*Sa*Wob);
}
// Reach of the plume toward a level direction.
inline double PadExtent(const FBoughPad& Pd,const FV& Dir)
{
    const double Cu=Dir|Pd.AxU,Cv=Dir|Pd.AxV;
    const double Ra1=Mx(PadAlong(Pd,Cu),.05),Rb1=Mx(Pd.Wid,.05);
    return 1./Rt(Sq(Cu/Ra1)+Sq(Cv/Rb1)+1.e-9);
}
// Wood ends here, inside the heart of the plume.
inline FV PadGrip(const FBoughPad& Pd){return Pd.Ctr+Up3(.02*PadUnit(Pd));}

struct FPinePlan
{
    FFloraMesh* Mesh=nullptr;
    const FRootFrame* Frame=nullptr;
    int32 Habit=HabitMantled;
    int32 Grade=0;              // 0 leads the pocket; 1, 2 keep it company
    bool bDistant=false;
    double Gale=1.;             // the way the wind blows along Y
    double Blow=0.;
    double Grow1=1.;
    double BackRoom=.5,LipRoom=.45,SideRoom=1.4,WallLean=0.;
    double Twist=1.;
    uint32 Key=0;
    FBole Boles[BoleCap];
    int32 BoleNum=1;
    FBoughPad Pads[PadCap];
    int32 PadNum=0;
    FV Crown=FV(0.,0.,0.);
    FC Hush=FC(0.f,0.f,0.f,0.f),Deep=FC(0.f,0.f,0.f,0.f),Mid=FC(0.f,0.f,0.f,0.f),Cool=FC(0.f,0.f,0.f,0.f);
    FC Warm=FC(0.f,0.f,0.f,0.f),Tip=FC(0.f,0.f,0.f,0.f),Glint=FC(0.f,0.f,0.f,0.f);
    FC BarkLow=FC(0.f,0.f,0.f,0.f),BarkMid=FC(0.f,0.f,0.f,0.f),BarkHigh=FC(0.f,0.f,0.f,0.f);
    FC SnowTop=FC(0.f,0.f,0.f,0.f),SnowMid=FC(0.f,0.f,0.f,0.f),SnowLip=FC(0.f,0.f,0.f,0.f),SnowLow=FC(0.f,0.f,0.f,0.f);
};

inline double RockAt(const FPinePlan& Pl,double Pz){return -Pl.BackRoom-Pl.WallLean*Mx(Pz,0.);}

// ------------------------------------------------------------ laying down
inline FV WorldWay(const FPinePlan& Pl,const FV& Way)
{
    return Pl.Frame->Out*Way.X+Pl.Frame->Side*Way.Y+FV(0.,0.,Way.Z);
}
inline int32 Mark(FPinePlan& Pl,const FV& Pos,const FV& Nrm,const FC& Col)
{
    return Pl.Mesh->Vert(Pl.Frame->World(Pos.X,Pos.Y,Pos.Z),WorldWay(Pl,Nrm),Col);
}
// A face whose corners run anticlockwise seen from outside, in the local
// frame. Holds whichever way the world frame is handed.
inline void Wound3(FPinePlan& Pl,int32 Ia,int32 Ib,int32 Ic,const FV& Pa,const FV& Pb,const FV& Pc)
{
    Pl.Mesh->Tri(Ia,Ib,Ic,WorldWay(Pl,(Pb-Pa)^(Pc-Pa)));
}

// ------------------------------------------------------------ habits
struct FArmSpec { double HoldZ,Az,Dist,Rise,Scale; int32 BoleIx; };
struct FHabitSpec
{
    double Knots[6][3];         // out, downwind, up
    double R0;
    double DomeK,FallK,AheadK,CombK,CoverK,LoadK,WideK,CrownK;
    FArmSpec Arms[4];           // most telling first; companions take three
};

inline const FHabitSpec& SpecOf(int32 Habit)
{
    static const FHabitSpec Book[HabitTotal]={
        // Mantled: a stout S under heavy plumes on every quarter.
        {{{0.,0.,-.35},{.03,-.08,.28},{.10,.10,.70},{.10,-.04,1.12},{.12,.14,1.52},{.15,.40,1.90}},
         .22, 1.,1.08,.22,.38,1.04,1.15,1.,1.04,
         {{.78,68.,.90,.12,1.12,0},{1.02,-70.,.84,.16,1.02,0},{1.28,0.,.80,.12,.98,0},{1.46,122.,.80,.08,.90,0}}},
        // Combed: an elbow thrown against the wind, then all streaming off with it.
        {{{0.,0.,-.35},{.04,.16,.26},{.12,.20,.60},{.16,-.04,.96},{.18,.16,1.34},{.22,.66,1.72}},
         .225, .92,.86,.46,.90,.96,1.02,.88,1.04,
         {{.70,80.,1.02,.06,1.10,0},{1.12,52.,.92,.12,1.0,0},{.96,-68.,.70,.12,.84,0},{.82,16.,.86,.0,.90,0}}},
        // Forked: a short bole parting into two leaders.
        {{{0.,0.,-.35},{.03,-.02,.26},{.07,.04,.62},{.10,.26,1.02},{.12,.50,1.44},{.14,.66,1.86}},
         .235, 1.,1.04,.22,.40,1.02,1.12,1.,1.0,
         {{.80,80.,.92,.08,1.08,0},{1.00,-50.,.76,.0,.98,1},{1.22,14.,.78,.10,.94,0},{1.30,-120.,.72,.10,.86,1}}},
        // Reaching: leans off the wall and lets its lowest plume hang out over the drop.
        {{{0.,0.,-.35},{.06,.0,.28},{.24,.10,.64},{.48,.08,1.00},{.62,.20,1.40},{.66,.42,1.80}},
         .22, .98,1.08,.28,.48,1.,1.10,.96,1.02,
         {{.68,18.,.98,-.18,1.10,0},{.98,88.,.88,.12,1.0,0},{1.14,-84.,.82,.14,.96,0},{1.40,135.,.74,.12,.86,0}}},
        // Tiered: taller, plumes winding upward under deep snow.
        {{{0.,0.,-.35},{.02,.06,.30},{.07,-.08,.78},{.10,.10,1.26},{.09,.0,1.72},{.13,.22,2.16}},
         .21, 1.10,1.0,.16,.30,1.06,1.18,1.04,.94,
         {{.80,60.,.88,.08,1.10,0},{1.10,-64.,.84,.12,1.04,0},{1.40,130.,.78,.10,.96,0},{1.66,-6.,.72,.08,.88,0}}},
    };
    return Book[(Habit<0 || Habit>=HabitTotal)?0:Habit];
}

inline void AimPad(FBoughPad& Pd,const FV& Way)
{
    Pd.AxU=Flat3(Way,FV(1.,0.,0.));
    Pd.AxV=FV(-Pd.AxU.Y,Pd.AxU.X,0.);
}

// Holds a plume off the rock, over the shelf and about its own tree.
inline void FencePad(const FPinePlan& Pl,FBoughPad& Pd)
{
    Pd.Ctr.Y=Cl(Pd.Ctr.Y,-1.8,1.8);
    double Astern=0.;
    for(int32 K=0;K<12;++K)Astern=Mx(Astern,-PadFlat(Pd,Turn*K/12.,1.05).X);
    // Beyond the lip a bough is free to hang.
    const double Inner=Mx(Pd.Ctr.X,RockAt(Pl,Pd.Ctr.Z)+.08+Astern)-Astern*.8;
    const double Open=Sm(Pl.LipRoom-.15,Pl.LipRoom+.35,Inner);
    const double Lowest=Pd.Fall*1.15+Lerp(.26,-.28,Open);
    if(Pd.Ctr.Z<Lowest)Pd.Ctr.Z=Lowest;
    const double Need=RockAt(Pl,Pd.Ctr.Z-.6*Pd.Fall)+.06+Astern;
    Pd.Ctr.X=Cl(Pd.Ctr.X,Need,Mx(Need,1.7));
}

// Under 1, two plumes crowd each other. Some lapping is welcome: it knits
// them into one canopy.
inline double PadGap(const FBoughPad& Pa,const FBoughPad& Pb,double& SpanH,double& SpanV)
{
    const bool bAUp=Pa.Ctr.Z>Pb.Ctr.Z;
    const FBoughPad& Upper=bAUp?Pa:Pb;
    const FBoughPad& Lower=bAUp?Pb:Pa;
    const FV Rel(Pa.Ctr.X-Pb.Ctr.X,Pa.Ctr.Y-Pb.Ctr.Y,0.);
    const FV Dir=Safe3(Rel,FV(1.,0.,0.));
    SpanH=(PadExtent(Pa,Dir*-1.)+PadExtent(Pb,Dir))*.80;
    SpanV=(Upper.Fall*.75+Lower.Dome+Lower.Load+.06*PadUnit(Lower))*.92;
    return Rt(Sq(Len3(Rel)/SpanH)+Sq((Pa.Ctr.Z-Pb.Ctr.Z)/SpanV));
}

inline void SettlePad(const FPinePlan& Pl,FBoughPad& Pd,double Z0,int32 Yields)
{
    for(int32 Pass=0;Pass<14;++Pass)
    {
        bool bMoved=false;
        for(int32 J=0;J<Pl.PadNum;++J)
        {
            const FBoughPad& Ot=Pl.Pads[J];
            double SpanH=1.,SpanV=1.;
            const double Gap=PadGap(Pd,Ot,SpanH,SpanV);
            if(Gap>=1.)continue;
            FV Slide=Flat3(Pd.Ctr-Ot.Ctr,Flat3(Pd.Ctr-Pd.Hold,FV(1.,0.,0.)));
            // Give way along the rock sooner than into it.
            if(Slide.X<0.)Slide=Flat3(FV(Slide.X*.25,Slide.Y+(Slide.Y<0.?-.3:.3),0.),FV(0.,1.,0.));
            const double Climb=Cl((Pd.Ctr.Z-Ot.Ctr.Z)/SpanV,-1.,1.);
            const double Stride=(1.-Gap)*.3*(SpanH+SpanV)+.01;
            Pd.Ctr=Pd.Ctr+Safe3(Slide+Up3(.9*Climb),FV(1.,0.,0.))*Stride;
            bMoved=true;
        }
        for(int32 Bx=0;Bx<Pl.BoleNum;++Bx)for(int32 K=3;K<=12;++K)
        {
            const FV On=BoleAt(Pl.Boles[Bx],K/12.);
            if(On.Z<Pd.Ctr.Z-Pd.Fall*.8 || On.Z>Pd.Ctr.Z+Pd.Dome+Pd.Load)continue;
            const FV Rel(Pd.Ctr.X-On.X,Pd.Ctr.Y-On.Y,0.);
            const FV Dir=Safe3(Rel,FV(1.,0.,0.));
            const double Dh=Len3(Rel),Room=PadExtent(Pd,Dir*-1.)*.72+.08;
            if(Dh>=Room)continue;
            Pd.Ctr=Pd.Ctr+Dir*((Room-Dh)*.7+.005);
            bMoved=true;
        }
        // No long bare limbs.
        const FV Arm=Pd.Ctr-Pd.Hold;
        const double Reach1=Len3(Arm),Most=1.30*Pl.Grow1;
        if(Reach1>Most)Pd.Ctr=Pd.Hold+Arm*(Most/Reach1);
        Pd.Ctr.Z=Cl(Pd.Ctr.Z,Z0-.30,Z0+.35);
        FencePad(Pl,Pd);
        if(!bMoved)break;
    }
    for(int32 Pass=0;Pass<Yields;++Pass)
    {
        double Worst=1.;
        for(int32 J=0;J<Pl.PadNum;++J)
        {
            double SpanH=1.,SpanV=1.;
            Worst=Mn(Worst,PadGap(Pd,Pl.Pads[J],SpanH,SpanV));
        }
        if(Worst>=.85)break;
        Pd.Len*=.95; Pd.Wid*=.95; Pd.Fall*=.96; Pd.Dome*=.97; Pd.Load*=.97;
    }
}

inline void DressPad(const FPinePlan& Pl,const FHabitSpec& Hs,FBoughPad& Pd,double Scale,FDice& Lot)
{
    const double Base=.63*Scale*Pl.Grow1*Lot.In(.94,1.06);
    Pd.Len=Base*Lot.In(1.02,1.12);
    Pd.Wid=Base*Hs.WideK*Lot.In(.88,.97);
    Pd.Ahead=Hs.AheadK*Lot.In(.85,1.15);
    Pd.Rear=.06;
    Pd.Dome=Base*.30*Hs.DomeK*Lot.In(.92,1.1);
    Pd.Fall=Base*.50*Hs.FallK*Lot.In(.9,1.1);
    Pd.Comb=Sat(Hs.CombK+.25*Pl.Blow*Lot.In(.6,1.));
    Pd.Shear=-Base*Lot.In(.02,.07);
    Pd.Phase=Lot.In(0.,Turn);
    Pd.Cover=.56*Hs.CoverK*Lot.In(.96,1.04);
    Pd.Load=Base*.24*Hs.LoadK*Lot.In(.92,1.1);
    Pd.Bared=.16*Pd.Comb;
    Pd.Key=Stir(Pl.Key^(uint32(Lot.Next()*16777215.)*2654435761u));
}

inline void PlanPine(FPinePlan& Pl,FBush& Bu)
{
    const FRootFrame& Fm=Bu.F;
    FDice& Lot=Bu.Dice;
    Pl.Mesh=&Bu.M;
    Pl.Frame=&Bu.F;
    Pl.bDistant=Fm.bFar;
    Pl.Grade=Fm.Rank<=0?0:(Fm.Rank==1?1:2);
    Pl.Gale=Fm.Wind<0.?-1.:1.;
    Pl.BackRoom=Mx(Fm.Back,.05);
    Pl.LipRoom=Cl(Fm.Lip,.05,2.);
    Pl.SideRoom=Cl(Fm.Girth,.5,3.);
    Pl.WallLean=Cl(Fm.Lean,0.,1.5);
    Pl.Key=Stir(Fm.Seed^0x2f6b9d41u);

    // A hillside shares one temper, read at its place in world metres, yet
    // every tree keeps a mind of its own. Steep open faces take the wind.
    const double Field=N2(Fm.At.X/150.+Fm.At.Z/260.+5.3,Fm.At.Y/150.-Fm.At.Z/310.-2.9);
    const double Mood=N2(Fm.At.X/110.-8.1,Fm.At.Y/110.+Fm.At.Z/200.+3.7);
    const double Steep=1.-Sat(Pl.WallLean/.9);
    const double Expose=Sat(.45+.8*Field+.3*(Steep-.6)+Lot.Pm(.2));
    const double Draw=Lot.Next(),Draw2=Lot.Next(),Draw3=Lot.Next(),Draw4=Lot.Next();
    if(Draw<.30+.50*Sm(.35,.80,Expose))Pl.Habit=HabitCombed;
    else
    {
        const double Pick4=Draw4<.3?Sat(.5+.9*Mood)*.999:Draw2;
        Pl.Habit=Pick4<.38?int32(HabitMantled):(Pick4<.58?int32(HabitForked):(Pick4<.80?int32(HabitReaching):int32(HabitTiered)));
    }
    Pl.Blow=Pl.Habit==HabitCombed?Mx(Expose,.7):Expose*.8;
    const FHabitSpec& Hs=SpecOf(Pl.Habit);

    Pl.Grow1=Lot.In(.94,1.06);
    const double Tall=Pl.Grow1*Lot.In(.95,1.06),Spread=Pl.Grow1*Lot.In(.94,1.08);
    // In shelter the heavy side may now and then fall the other way.
    const double Hand=(Pl.Habit!=HabitCombed && Draw3<.25)?-Pl.Gale:Pl.Gale;
    Pl.Twist=Lot.Odds(.5)?1.:-1.;
    const FV Downwind(0.,Pl.Gale,0.);

    FBole& Main=Pl.Boles[0];
    Main.Num=6;
    Main.R0=Hs.R0*Pl.Grow1;
    Main.R1=.065*Pl.Grow1;
    const double Sway=Lot.In(.9,1.25);
    for(int32 K=0;K<6;++K)
    {
        const double Jx=Lot.Pm(.04),Jy=Lot.Pm(.06);
        const double Loose=K<2?0.:1.;
        Main.Knot[K]=FV(Hs.Knots[K][0]*Spread+Jx*Loose,(Hs.Knots[K][1]*Sway+Jy*Loose)*Spread*Hand,
                        K==0?-.35:Hs.Knots[K][2]*Tall);
    }
    Pl.BoleNum=1;
    if(Pl.Habit==HabitForked)
    {
        FBole& Other=Pl.Boles[1];
        const FV Fork=Main.Knot[2];
        const double Out1=Lot.In(.12,.24),Wide1=Lot.In(.92,1.08)*Spread*Hand;
        Other.Num=4;
        Other.R0=Main.R0*.64;
        Other.R1=Main.R1;
        Other.Knot[0]=BoleAt(Main,.30);
        Other.Knot[1]=Fork+FV(Out1*.5,-.24*Wide1,.34*Tall);
        Other.Knot[2]=Fork+FV(Out1,-.48*Wide1,.68*Tall);
        Other.Knot[3]=Fork+FV(Out1*1.1,-.60*Wide1,.98*Tall);
        Pl.BoleNum=2;
    }

    // A crown closes every bole.
    Pl.PadNum=0;
    for(int32 Bx=0;Bx<Pl.BoleNum;++Bx)
    {
        FBole& Bo=Pl.Boles[Bx];
        FBoughPad& Pd=Pl.Pads[Pl.PadNum];
        DressPad(Pl,Hs,Pd,Hs.CrownK*(Bx==0?1.:.92),Lot);
        Pd.bCrown=true; Pd.BoleIx=Bx;
        Pd.Rear=.04+.12*Pd.Comb;
        const FV End=Bo.Knot[Bo.Num-1];
        const FV Heading=Flat3(End-Bo.Knot[Bo.Num-3],Downwind);
        AimPad(Pd,Pl.Habit==HabitCombed?Downwind+FV(.25,0.,0.):Heading*.5+Downwind*.6+FV(.5,0.,0.));
        Pd.Hold=End;
        Pd.Ctr=End+Pd.AxU*(.04+.10*Pd.Comb)+Up3(.06*Pl.Grow1);
        FencePad(Pl,Pd);
        if(Bx>0)
        {
            for(int32 Pass=0;Pass<12;++Pass)
            {
                double SpanH=1.,SpanV=1.;
                if(PadGap(Pd,Pl.Pads[0],SpanH,SpanV)>=1.)break;
                Pd.Ctr=Pd.Ctr+Flat3(Pd.Ctr-Pl.Pads[0].Ctr,FV(0.,-Hand,0.))*.06+FV(.01,0.,-.015);
                FencePad(Pl,Pd);
            }
        }
        const FV Moved=PadGrip(Pd)-End;
        Bo.Knot[Bo.Num-1]=End+Moved;
        Bo.Knot[Bo.Num-2]=Bo.Knot[Bo.Num-2]+FV(Moved.X*.45,Moved.Y*.45,0.);
        ++Pl.PadNum;
    }

    const int32 ArmNum=(Pl.Grade==0?5:4)-Pl.PadNum;
    for(int32 K=0;K<ArmNum;++K)
    {
        const FArmSpec& As=Hs.Arms[K];
        FBoughPad& Pd=Pl.Pads[Pl.PadNum];
        DressPad(Pl,Hs,Pd,As.Scale*(Pl.Grade==0?1.:1.06),Lot);
        Pd.BoleIx=As.BoleIx<Pl.BoleNum?As.BoleIx:0;
        const FBole& Bo=Pl.Boles[Pd.BoleIx];
        Pd.HoldT=Cl(BoleClimb(Bo,(As.HoldZ+Lot.Pm(.05))*Tall),.15,.85);
        Pd.Hold=BoleAt(Bo,Pd.HoldT);
        const double Az=(As.Az+Lot.Pm(12.))*(Turn/360.);
        const FV Way(Cs(Az),Sn(Az)*Hand,0.);
        const double Dist=As.Dist*Spread*Lot.In(.93,1.07);
        Pd.Ctr=Pd.Hold+Way*Dist+Up3((As.Rise+Lot.Pm(.05))*Tall);
        Pd.Gauge=(.066+.036*As.Scale)*Pl.Grow1;
        Pd.Sag=Lot.In(.08,.16)*(Pl.Habit==HabitCombed?.6:1.);
        // Plumes stream with the wind. One that grows straight into it
        // keeps a gentler comb along its own bough.
        const double Facing=Way|Downwind;
        const bool bInto=Facing<-.45;
        if(bInto){Pd.Ahead*=.4;Pd.Comb*=.45;Pd.Bared*=.4;Pd.Rear=0.;}
        const FV Drift=bInto?FV(0.,0.,0.):Downwind*(.5+1.1*Pd.Comb);
        AimPad(Pd,Way+Drift);
        FencePad(Pl,Pd);
        const double Z0=Pd.Ctr.Z;
        SettlePad(Pl,Pd,Z0,0);
        AimPad(Pd,Flat3(Pd.Ctr-Pd.Hold,Way)+Drift);
        FencePad(Pl,Pd);
        SettlePad(Pl,Pd,Z0,4);
        ++Pl.PadNum;
    }

    double ZLo=1.e9,ZHi=-1.e9;
    FV Sum(0.,0.,0.);
    for(int32 K=0;K<Pl.PadNum;++K){ZLo=Mn(ZLo,Pl.Pads[K].Ctr.Z);ZHi=Mx(ZHi,Pl.Pads[K].Ctr.Z);Sum=Sum+Pl.Pads[K].Ctr;}
    Pl.Crown=Sum*(1./(Pl.PadNum>0?Pl.PadNum:1))-Up3(.5);
    for(int32 K=0;K<Pl.PadNum;++K)
    {
        FBoughPad& Pd=Pl.Pads[K];
        Pd.High=Sat((Pd.Ctr.Z-ZLo)/Mx(ZHi-ZLo,.1));
        // Boughs below stand in the shelter of those above.
        Pd.Load*=Lerp(.88,1.08,Pd.High);
        Pd.Cover*=Lerp(.96,1.03,Pd.High);
    }

    // Pigments: deep teal within, emerald through the body, fresh mint
    // where the light takes the tips. Each tree cooler or warmer.
    const FLook& Lk=Bu.L;
    const double Cast=Sat(Fm.Hue);
    Pl.Hush=Mix(Ink(0x154650),Ink(0x1E4C44),Cast*.6);
    Pl.Deep=Mix(Lk.Deep,Mix(Ink(0x1F6A66),Ink(0x2F744E),Cast*.7),.8);
    Pl.Mid=Mix(Lk.Mid,Mix(Ink(0x36A07E),Ink(0x58AA62),Cast),.85);
    Pl.Cool=Mix(Pl.Mid,Ink(0x2E949C),.42);
    Pl.Warm=Mix(Pl.Mid,Ink(0x86BC5A),.40);
    Pl.Tip=Mix(Lk.Tip,Mix(Ink(0x86DCB0),Ink(0xB4E08A),Cast),.85);
    Pl.Glint=Mix(Pl.Tip,Ink(0xE0F2B4),.45);
    const double Ember=Lot.Next();
    Pl.BarkMid=Mix(Lk.Bark,Mix(Ink(0x8E5C3E),Ink(0x9C6C4C),Ember),.7);
    Pl.BarkLow=Mix(Mul(Pl.BarkMid,.58),Ink(0x46303A),.3);
    Pl.BarkHigh=Mix(Pl.BarkMid,Ink(0xCC9870),.42);
    Pl.SnowTop=Mix(Lk.Accent,Ink(0xFFFFFF),.8);
    Pl.SnowMid=Mix(Lk.Accent,Lk.Accent2,.2);
    Pl.SnowLip=Mix(Lk.Accent2,Ink(0xB8C8F0),.4);
    Pl.SnowLow=Mix(Lk.Accent2,Ink(0x8C9ED2),.6);
}

// ------------------------------------------------------------ the envelope
// Qn runs over a plume from the top of its dome (0), out across the
// shoulder (about .5) to the ends of the skirt (1) and a little beyond.
constexpr int32 CapCap=8;
struct FPlume
{
    const FBoughPad* Pd=nullptr;
    double Un=1.,Htop=.25,Hdrop=.3,Sweep=0.;
    double Spin=0.;
    int32 Caps=6;
    double CapSpin=0.;
    double CapAmp[CapCap];
};

inline void MakePlume(const FBoughPad& Pd,FPlume& Pm)
{
    Pm.Pd=&Pd;
    Pm.Un=PadUnit(Pd);
    Pm.Htop=Pd.Dome+.05*Pm.Un;
    Pm.Hdrop=Pd.Fall;
    Pm.Sweep=.10*Pd.Comb*Pm.Un;
    Pm.Spin=Pick(Pd.Key,11)*Turn;
    Pm.Caps=6;
    Pm.CapSpin=Pick(Pd.Key,7)*Turn;
    for(int32 K=0;K<CapCap;++K)Pm.CapAmp[K]=.55+.45*Pick(Pd.Key,500+K);
}

// 1 on the streaming lee side of a well combed plume.
inline double LeeOf(const FPlume& Pm,double Ang)
{
    const double Ca=.5+.5*Cs(Ang);
    return Sat(Pm.Pd->Comb*(.12+.88*Ca*(.4+.6*Ca)));
}

// Meridian: Xo outward and Yo downward, both 1 at Qn=1 when calm.
inline void Meridian(double Qn,double Lee,double& Xo,double& Yo)
{
    const double Qc=Cl(Qn,0.,1.),Over=Mx(Qn-1.,0.);
    // Calm: a full dome turning over into a hanging skirt.
    const double Arc=1.85*Qc;
    // Past the widest point the skirt eases outward a touch as it falls.
    const double Past=Mx(Arc-1.2,0.);
    const double Xc=(Arc<1.2?Sn(Arc):.9320+.3624*Past*(1.-.45*Past))+.26*Over;
    const double Yc=(1.-Cs(Arc))/1.2756+1.39*Over;
    // Streaming: carried far out, sinking slowly.
    const double Xs=1.22*Qc-.22*Qc*Qc+.78*Over;
    const double Ys=.30*Qc+.70*Qc*Qc+1.70*Over;
    Xo=Lerp(Xc,Xs,Lee);
    Yo=Lerp(Yc,Ys,Lee);
}

inline double DropOf(const FPlume& Pm,double Lee){return Pm.Hdrop*(1.-.55*Lee);}

// Point of the envelope, stood off by Off along its normal.
inline FV EnvAt(const FPlume& Pm,double Ang,double Qn,double Off,FV& Nrm)
{
    const FBoughPad& Pd=*Pm.Pd;
    const FV Flat=PadFlat(Pd,Ang,1.);
    const double Reach1=Mx(Len3(Flat),.05);
    const FV Way=Flat*(1./Reach1);
    const double Lee=LeeOf(Pm,Ang);
    // The calm skirt ends a little inside the footprint; Xo overshoots 1.
    const double Rw=Reach1*Lerp(.93,1.,Lee);
    const double Tall=Pm.Htop+DropOf(Pm,Lee);
    double Xo=0.,Yo=0.,Xa=0.,Ya=0.,Xb=0.,Yb=0.;
    Meridian(Qn,Lee,Xo,Yo);
    const double Qa=Mx(Qn-.03,0.),Qb=Qn+.03;
    Meridian(Qa,Lee,Xa,Ya);
    Meridian(Qb,Lee,Xb,Yb);
    const double Dr=(Xb-Xa)*Rw,Dz=(Yb-Ya)*Tall;
    Nrm=Safe3(Way*Dz+Up3(Mx(Dr,.15*Dz)),Up3(1.));
    const double Qs=Mn(Qn,1.3);
    return Pd.Ctr+Way*(Rw*Xo)+Pd.AxU*(Pm.Sweep*Qs*Qs)+Up3(Pm.Htop-Tall*Yo+Pd.Shear*Cs(Ang)*Qs)+Nrm*Off;
}
inline FV EnvAt(const FPlume& Pm,double Ang,double Qn,double Off)
{
    FV Nrm(0.,0.,1.);
    return EnvAt(Pm,Ang,Qn,Off,Nrm);
}

// How far a lobe of snow swells at Ang: 0 in a notch, toward 1 on a crest.
inline double CapLobe(const FPlume& Pm,double Ang)
{
    const double Xc=(Ang-Pm.CapSpin)/Turn*Pm.Caps+64.*Pm.Caps;
    const int32 Whole=int32(Xc);
    const double Uc=2.*(Xc-Whole)-1.;
    const double Qd=Sat(1.-Uc*Uc);
    const double Round1=.5+.5*Cs(Uc*3.14159265);
    return Lerp(Round1,Rt(Qd),.5)*Pm.CapAmp[Whole%Pm.Caps];
}
inline double CapMean(const FPlume& Pm,double Ang)
{
    return Pm.Pd->Cover*(1.-Pm.Pd->Bared*Cs(Ang));
}
// Qn at which the snow ends.
inline double CapEdge(const FPlume& Pm,double Ang)
{
    return CapMean(Pm,Ang)*(.84+.36*CapLobe(Pm,Ang));
}
inline double CapDepth(const FPlume& Pm,double Ang)
{
    const FBoughPad& Pd=*Pm.Pd;
    return Pd.Load*(1.+.10*Sn(2.*Ang+Pd.Phase)+.07*Sn(3.*Ang-Pd.Phase))*(1.-.18*Pd.Comb*Cs(Ang));
}

// The heart hugs the envelope beneath the snow and draws in below its
// edge, leaving the skirt to the sprays.
constexpr double HeartEnd=.86;
inline FV HeartAt(const FPlume& Pm,double Ang,double Qn)
{
    const double Mean=CapMean(Pm,Ang);
    const double In1=Sm(Mean*.80,Mean+.22,Qn);
    const FV On=EnvAt(Pm,Ang,Qn,-(.03+.07*In1)*Pm.Un);
    const FV Hub=Pm.Pd->Ctr+Up3(.02*Pm.Un);
    const double Keep=1.-.30*Sm(Mean,HeartEnd+.05,Qn);
    return FV(Hub.X+(On.X-Hub.X)*Keep,Hub.Y+(On.Y-Hub.Y)*Keep,Hub.Z+(On.Z-Hub.Z)*Lerp(1.,.72,In1));
}
inline FV HeartFloor(const FPlume& Pm)
{
    return Pm.Pd->Ctr+Pm.Pd->AxU*(Pm.Sweep*.5)+Up3(-Pm.Hdrop*.55*(1.-.3*Pm.Pd->Comb)-.04*Pm.Un);
}

// ------------------------------------------------------------ wood
struct FWoodRun
{
    FV Pos[RingCap];
    double Rad[RingCap];
    double Lit[RingCap];
    int32 Num=0;
    void Add(const FV& Pos1,double Rad1,double Lit1)
    {
        if(Num>=RingCap)return;
        Pos[Num]=Pos1; Rad[Num]=Rad1; Lit[Num]=Lit1; ++Num;
    }
};

constexpr int32 RootCap=5;
struct FRootSet
{
    FV Way[RootCap];
    double Reach[RootCap];
    double Heft[RootCap];
    int32 Num=0;
};

struct FBarkSpec
{
    int32 Sides=6;
    double Relief=0.;           // depth of the soft spiral ridges
    double Wind1=0.;            // their turn per unit of length
    double Squash=1.;           // vertical flattening of the section
    double Seed=0.;
    const FRootSet* Roots=nullptr;
};

// A smooth limb carrying soft spiral ridges of bark. Both ends stay open,
// so both are always buried.
inline void LayWood(FPinePlan& Pl,const FWoodRun& Wd,const FBarkSpec& Bk)
{
    if(Wd.Num<2)return;
    const int32 Sides=LesserOf(Bk.Sides,SideCap);
    const int32 First=Pl.Mesh->P.Num();
    const double Ridges=Sides>=12?4.:3.;
    FV Tan=Safe3(Wd.Pos[1]-Wd.Pos[0],Up3(1.));
    FV Nax=AnyPerp(Tan);
    if(Bk.Squash<1.)Nax=Safe3(Up3(1.)-Tan*Tan.Z,Nax);
    double Arc=0.;
    for(int32 J=0;J<Wd.Num;++J)
    {
        if(J>0)Arc+=Len3(Wd.Pos[J]-Wd.Pos[J-1]);
        Tan=Safe3(Wd.Pos[LesserOf(J+1,Wd.Num-1)]-Wd.Pos[J>0?J-1:0],Tan);
        Nax=Safe3(Nax-Tan*(Nax|Tan),AnyPerp(Tan));
        const FV Nbx=Safe3(Tan^Nax,AnyPerp(Tan));
        const double Foot=Bk.Roots?1.-Sm(-.05,.55,Wd.Pos[J].Z):0.;
        for(int32 K=0;K<Sides;++K)
        {
            const double Ang=.3+Turn*K/Sides;
            const double Ca=Cs(Ang),Sa=Sn(Ang);
            const FV Spoke=Nax*Ca+Nbx*Sa;
            const FV Off=Nax*(Ca*Bk.Squash)+Nbx*Sa;
            const FV Nrm=Nax*(Ca/Bk.Squash)+Nbx*Sa;
            double Swell1=1.;
            FC Col=Pl.BarkMid;
            if(!Pl.bDistant)
            {
                const double Ph=(Ang-Bk.Wind1*Arc)*Ridges+Bk.Seed;
                const double Ridge=.5+.5*Sn(Ph);
                const double Drift1=.5+.5*Sn(Ang*2.+Arc*3.1+Bk.Seed*1.7);
                Swell1=1.+Bk.Relief*(Ridge*2.-1.)*(.6+.4*Drift1);
                Col=Ramp(Pl.BarkLow,Pl.BarkMid,Pl.BarkHigh,.5+.40*(Ridge-.5)+.24*(Drift1-.5)+.20*Spoke.Z);
                if(Foot>0.)
                {
                    // Buttresses swell out of the bole toward every root.
                    const FV Flat=Flat3(Spoke,FV(1.,0.,0.));
                    double Butt=0.;
                    for(int32 Q=0;Q<Bk.Roots->Num;++Q)
                    {
                        const double Dt=Sat(Flat|Bk.Roots->Way[Q]);
                        Butt=Mx(Butt,Sq(Sq(Dt))*Bk.Roots->Heft[Q]);
                    }
                    Swell1*=1.+.45*Butt*Foot*Foot;
                }
            }
            const double Under=Pl.bDistant?.95:Lerp(.80,1.06,Sat(.6+.6*Spoke.Z));
            Mark(Pl,Wd.Pos[J]+Off*(Wd.Rad[J]*Swell1),Nrm+Up3(.25),Mul(Col,Wd.Lit[J]*Under));
        }
    }
    for(int32 J=0;J+1<Wd.Num;++J)
    {
        const FV Axis=(Wd.Pos[J]+Wd.Pos[J+1])*.5;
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

inline double BoleRad(const FPinePlan& Pl,int32 Bx,double Tm)
{
    const FBole& Bo=Pl.Boles[Bx];
    const double Gnarl=1.+.06*Sn(Tm*11.+double((Pl.Key>>(Bx*8))&255u)*.1);
    if(Bx>0)return Lerp(Bo.R0,Bo.R1,Tm)*Lerp(.75,1.,Sm(0.,.3,Tm))*Gnarl;
    const double Pz=BoleAt(Bo,Tm).Z;
    // A forked pine keeps its girth up to the parting.
    const double Thin=Pl.Habit==HabitForked?.8*Sm(.3,1.,Tm)+.2*Tm:Tm*(.8+.2*Tm);
    const double Flare=1.+.40*(1.-Sm(-.10,.50,Pz));
    return Lerp(Bo.R0,Bo.R1,Thin)*Flare*Gnarl;
}

// Top of the snow on a typical perch, in local units about the root.
inline double ShelfZ(const FPinePlan& Pl,double Px)
{
    const double Kc=(Px+Pl.BackRoom)/Mx(Pl.BackRoom+Pl.LipRoom,.1);
    if(Kc<.45)return Lerp(.08,.03,Sat(Kc/.45));
    if(Kc<.86)return Lerp(.03,-.05,(Kc-.45)/.41);
    return Lerp(-.05,-.18,Sat((Kc-.86)/.18));
}

inline void PlanRoots(const FPinePlan& Pl,FRootSet& Rs)
{
    const double R0=Pl.Boles[0].R0;
    // Long roots run with the shelf; those toward the lip stay short so
    // that none breaks out through the face of the stone.
    static const double Bearings[RootCap]={1.50,-1.55,.85,-.90,2.75};
    const double Swing=PickS(Pl.Key,71)*.18;
    Rs.Num=Pl.Grade==0?5:4;
    for(int32 K=0;K<Rs.Num;++K)
    {
        const double Ang=Bearings[K]+Swing+PickS(Pl.Key,80+K)*.14;
        const FV Way(Cs(Ang),Sn(Ang),0.);
        const double RoomX=Mx(Way.X>0.?Pl.LipRoom*.62:Pl.BackRoom+.1,.08);
        const double RoomY=Mn(Pl.SideRoom*.50,.78);
        const double Room=1./Rt(Sq(Way.X/RoomX)+Sq(Way.Y/RoomY));
        Rs.Way[K]=Way;
        Rs.Reach[K]=Cl(Room*(.82+.18*Pick(Pl.Key,90+K)),R0*1.25,.80);
        Rs.Heft[K]=.82+.18*Pick(Pl.Key,110+K);
    }
}

inline void LayBole(FPinePlan& Pl,int32 Bx,const FRootSet& Rs)
{
    const FBole& Bo=Pl.Boles[Bx];
    FWoodRun Wd;
    FBarkSpec Bk;
    int32 Segs=4;
    Bk.Sides=3;
    if(Pl.bDistant){Segs=Bx>0?2:(Pl.BoleNum>1?3:4);Bk.Sides=(Bx==0 && Pl.Grade==0 && Pl.BoleNum==1)?4:3;}
    else if(Bx>0){Segs=Pl.Grade==0?8:6;Bk.Sides=Pl.Grade==0?10:8;}
    else if(Pl.Grade==0){Segs=14;Bk.Sides=14;}
    else {Segs=Pl.Grade==1?11:10;Bk.Sides=Pl.Grade==1?11:10;}
    const double T0=(Bx==0 && !Pl.bDistant)?BoleClimb(Bo,-.16):0.;
    for(int32 J=0;J<=Segs;++J)
    {
        const double Even=J/double(Segs);
        const double Tm=(Bx==0 && !Pl.bDistant)?Lerp(T0,1.,Even*(.66+.34*Even)):Even;
        const FV Pos=BoleAt(Bo,Tm);
        double Rad1=BoleRad(Pl,Bx,Tm);
        if(Pl.bDistant)Rad1=J==Segs?Rad1:Mx(Rad1*1.2,.08);
        const double Lit1=(Bx==0?Lerp(.86,1.04,Sm(-.1,.9,Pos.Z)):1.)*Lerp(1.,.66,Sm(.78,1.,Tm));
        Wd.Add(Pos,Rad1,Lit1);
    }
    if(!Pl.bDistant)
    {
        Bk.Relief=Bx==0?.07:.05;
        Bk.Wind1=Pl.Twist*(Pl.Habit==HabitCombed?1.3:1.0);
        Bk.Seed=double(Pl.Key&1023u)*.37+Bx;
        if(Bx==0)Bk.Roots=&Rs;
    }
    LayWood(Pl,Wd,Bk);
}

// Rounded roots winding out of the flare and down into the shelf.
inline void LayRoots(FPinePlan& Pl,const FRootSet& Rs)
{
    const int32 Segs=Pl.Grade==0?7:5,Sides=Pl.Grade==0?8:6;
    const FBole& Bo=Pl.Boles[0];
    const double R0=Bo.R0;
    const FV Ankle=BoleAt(Bo,BoleClimb(Bo,.32));
    const FV Sole=BoleAt(Bo,BoleClimb(Bo,.05));
    for(int32 K=0;K<Rs.Num;++K)
    {
        const FV Way=Rs.Way[K],Across(-Way.Y,Way.X,0.);
        const double Reach1=Rs.Reach[K];
        const double Girth=R0*.46*Rs.Heft[K];
        const FV Sidle=Across*((Pick(Pl.Key,100+K)<.5?-1.:1.)*(.14+.12*Pick(Pl.Key,120+K))*Reach1);
        const FV Base(Sole.X,Sole.Y,0.);
        const FV Pa=Ankle+Way*(R0*.25);
        const double Knee=Mn(R0*1.2+Reach1*.12,Reach1*.62);
        FV Pb=Base+Way*Knee-Sidle*.5;
        Pb.Z=ShelfZ(Pl,Pb.X)+Girth*.95;
        FV Pc=Base+Way*Mx(Reach1*.86,Knee+Girth*.4)+Sidle;
        Pc.Z=ShelfZ(Pl,Pc.X)+Girth*.85;
        FV Pe=Base+Way*Reach1+Sidle*.7;
        Pe.Z=ShelfZ(Pl,Pe.X)-.16-Girth*.6;
        FWoodRun Wd;
        for(int32 J=0;J<=Segs;++J)
        {
            const double Tm=J==0?0.:(J==Segs?1.:Lerp(.12,.80,J/double(Segs-1)));
            Wd.Add(Bezier3(Pa,Pb,Pc,Pe,Tm),Girth*Lerp(1.28,.58,Sm(0.,.9,Tm)),Lerp(1.,.86,Tm));
        }
        FBarkSpec Bk;
        Bk.Sides=Sides; Bk.Relief=.04; Bk.Wind1=Pl.Twist*1.2; Bk.Squash=.85; Bk.Seed=K*1.9;
        LayWood(Pl,Wd,Bk);
    }
}

// A short stout limb that climbs out of the bole and curves up into its plume.
inline void LayArm(FPinePlan& Pl,const FBoughPad& Pd)
{
    const double Un=PadUnit(Pd);
    const FV Pe=PadGrip(Pd)-Flat3(Pd.Ctr-Pd.Hold,Pd.AxU)*(.05*Un);
    FWoodRun Wd;
    FBarkSpec Bk;
    if(Pl.bDistant)
    {
        Wd.Add(Pd.Hold,Pd.Gauge*1.4,1.);
        Wd.Add(Pe,Mn(Pd.Gauge*.9,.08*Un),1.);
        Bk.Sides=3;
        LayWood(Pl,Wd,Bk);
        return;
    }
    const FBole& Bo=Pl.Boles[Pd.BoleIx];
    const double Drop=Mn(.22*Pl.Grow1,Mx(Pd.Hold.Z-.30,0.));
    const double T0=Mn(Mx(BoleClimb(Bo,Pd.Hold.Z-Drop),Pd.BoleIx>0?.12:.05),Pd.HoldT);
    const FV Pa=BoleAt(Bo,T0);
    const FV Rise1=Safe3(BoleAt(Bo,Mn(T0+.08,1.))-Pa,Up3(1.));
    const FV Span=Pe-Pa;
    const double Dh=Mx(Rt(Span.X*Span.X+Span.Y*Span.Y),.05);
    const FV Way=Flat3(Span,Pd.AxU);
    const FV Across(-Way.Y,Way.X,0.);
    const double Sgn=Pick(Pd.Key,5)<.5?-1.:1.;
    const FV Sway=Across*(Sgn*(.08+.08*Pick(Pd.Key,6))*Dh);
    const double Socket=BoleRad(Pl,Pd.BoleIx,T0);
    const double Gauge=Mn(Pd.Gauge*1.1,Socket*.76);
    const double Neck=Mn(Gauge*.5,.05*Un);
    const FV Pb=Pa+Rise1*(.16+.10*Dh)+Way*(Dh*.36)+Sway-Up3(Pd.Sag*.4+(Span.Z<0.?-Span.Z*.3:0.));
    const FV Pc=Pe-Way*(Dh*.38)-Sway*.6-Up3(.22*Un+Pd.Sag*.7);
    const int32 Segs=Pl.Grade==0?8:6;
    for(int32 J=0;J<=Segs;++J)
    {
        const double Tm=J/double(Segs);
        const double Collar=1.+.30*(1.-Sm(.05,.40,Tm));
        const double Ease1=1.6*Tm-.6*Tm*Tm;
        double Rad1=Lerp(Gauge,Neck,Sat(Ease1))*Collar*(1.+.05*Sn(Tm*9.+Sgn));
        if(J==0)Rad1=Mn(Rad1,Socket*.8);
        Wd.Add(Bezier3(Pa,Pb,Pc,Pe,Tm),Rad1,Lerp(1.,.62,Sm(.55,.95,Tm)));
    }
    Bk.Sides=Pl.Grade==0?8:6;
    Bk.Relief=.04; Bk.Wind1=Pl.Twist*1.6; Bk.Seed=Sgn*2.+Dh*5.;
    LayWood(Pl,Wd,Bk);
}

// ------------------------------------------------------------ latticework
constexpr int32 LatCap=48;

// One closed ring of a rounded body. Rings run anticlockwise seen from
// above and are joined from the upper to the lower.
struct FRing
{
    FV Pos[LatCap];
    int32 Id[LatCap];
    int32 Num=0;
};

inline void FanDown(FPinePlan& Pl,int32 IPole,const FV& Pole,const FRing& Rg)
{
    for(int32 I=0;I<Rg.Num;++I)
    {
        const int32 I1=(I+1)%Rg.Num;
        Wound3(Pl,IPole,Rg.Id[I],Rg.Id[I1],Pole,Rg.Pos[I],Rg.Pos[I1]);
    }
}
inline void FanUp(FPinePlan& Pl,int32 IPole,const FV& Pole,const FRing& Rg)
{
    for(int32 I=0;I<Rg.Num;++I)
    {
        const int32 I1=(I+1)%Rg.Num;
        Wound3(Pl,IPole,Rg.Id[I1],Rg.Id[I],Pole,Rg.Pos[I1],Rg.Pos[I]);
    }
}
// Joins two rings that begin at the same bearing; their counts may differ.
inline void JoinRings(FPinePlan& Pl,const FRing& Hi,const FRing& Lo)
{
    int32 I=0,J=0;
    while(I<Hi.Num || J<Lo.Num)
    {
        const int32 Ia=I%Hi.Num,Ib=(I+1)%Hi.Num,Ja=J%Lo.Num,Jb=(J+1)%Lo.Num;
        const int32 NextI=(I+1)*Lo.Num,NextJ=(J+1)*Hi.Num;
        if(J>=Lo.Num || (I<Hi.Num && NextI<NextJ))
        {
            Wound3(Pl,Hi.Id[Ia],Lo.Id[Ja],Hi.Id[Ib],Hi.Pos[Ia],Lo.Pos[Ja],Hi.Pos[Ib]);
            ++I;
        }
        else if(I<Hi.Num && NextI==NextJ)
        {
            Wound3(Pl,Hi.Id[Ia],Lo.Id[Ja],Lo.Id[Jb],Hi.Pos[Ia],Lo.Pos[Ja],Lo.Pos[Jb]);
            Wound3(Pl,Hi.Id[Ia],Lo.Id[Jb],Hi.Id[Ib],Hi.Pos[Ia],Lo.Pos[Jb],Hi.Pos[Ib]);
            ++I; ++J;
        }
        else
        {
            Wound3(Pl,Hi.Id[Ia],Lo.Id[Ja],Lo.Id[Jb],Hi.Pos[Ia],Lo.Pos[Ja],Lo.Pos[Jb]);
            ++J;
        }
    }
}
// ------------------------------------------------------------ foliage
inline FC StrokeOf(const FPinePlan& Pl,const FBoughPad& Pd,double Ang,int32 Ix)
{
    const double Wave=.5+.5*Sn(2.*Ang+Pd.Phase*2.3);
    const double Tone=Sat(.55*Wave+.45*Pick(Pd.Key,2000+Ix));
    return Mul(Ramp(Pl.Cool,Pl.Mid,Pl.Warm,Tone),.92+.16*Pick(Pd.Key,3000+Ix));
}
// Painted light over a tint: 0 deep inside, .58 the body colour, 1 and
// over the brightest tips.
inline FC Paint(const FPinePlan& Pl,const FC& Tint,double Lit)
{
    const double V1=Cl(Lit,0.,1.2);
    if(V1<.28)return Mix(Pl.Hush,Mix(Pl.Deep,Tint,.2),V1/.28);
    if(V1<.58)return Mix(Mix(Pl.Deep,Tint,.2),Tint,(V1-.28)/.30);
    const FC Pale=Mix(Tint,Pl.Tip,.75);
    if(V1<.95)return Mix(Tint,Pale,(V1-.58)/.37);
    return Mix(Pale,Pl.Glint,(V1-.95)/.25*.6);
}
inline FV SoftNrm(const FPinePlan& Pl,const FV& Own,const FV& Body,const FV& Pos,double Share)
{
    const FV Whole=Safe3(Pos-Pl.Crown,Up3(1.));
    return Safe3(Own*(1.-Share)+Body*Share+Whole*.15+Up3(.38),Body);
}

// The shaded heart that fills the plume behind its sprays.
inline void LayHeart(FPinePlan& Pl,const FPlume& Pm)
{
    const FBoughPad& Pd=*Pm.Pd;
    const int32 Around=Pl.Grade==0?14:10;
    static const double Lits[4]={.30,.30,.22,.14};
    FRing Rings[4];
    for(int32 J=0;J<4;++J)
    {
        Rings[J].Num=Around;
        for(int32 I=0;I<Around;++I)
        {
            const double Ang=Pm.Spin+Turn*I/Around;
            const double Mean=CapMean(Pm,Ang);
            const double Qn=J==0?Mean*.84-.10:(J==1?Mean+.02:(J==2?Mn(Mean+.20,HeartEnd-.06):HeartEnd));
            FV Nrm(0.,0.,1.);
            EnvAt(Pm,Ang,Qn,0.,Nrm);
            // A ragged rim, so that glimpses of it never read as a bowl.
            const FV Hub=Pd.Ctr+Up3(.02*Pm.Un);
            FV Pos=HeartAt(Pm,Ang,Qn);
            if(J>=2)Pos=Hub+(Pos-Hub)*((I%2)==0?1.04:.93);
            Rings[J].Pos[I]=Pos;
            const FC Tint=StrokeOf(Pl,Pd,Ang,900+I);
            Rings[J].Id[I]=Mark(Pl,Pos,SoftNrm(Pl,Nrm,Nrm,Pos,1.),Paint(Pl,Tint,Lits[J]*((I%2)==0?1.15:.85)));
        }
    }
    for(int32 J=0;J<3;++J)JoinRings(Pl,Rings[J],Rings[J+1]);
    const FV Bot=HeartFloor(Pm);
    FanUp(Pl,Mark(Pl,Bot,Up3(-1.),Paint(Pl,Pl.Mid,.08)),Bot,Rings[3]);
}

// One tuft of needles: a slender curved blade with a ridged back, closed
// beneath. Two stations cost 9 triangles, three cost 15. The root is open
// and lies buried in the heart or under other tufts.
struct FTuft
{
    FV Pa=FV(0.,0.,0.),Pc=FV(0.,0.,0.),Pb=FV(0.,0.,0.);
    FV Face=FV(0.,0.,1.);       // the way its back looks
    double HalfW=.04;
    double Roll1=0.;
    double Lit0=.2,Lit1=.6,Lit2=.95;
    int32 Bends=2;
    FC Tint=FC(0.f,0.f,0.f,0.f);
};

inline void LayTuft(FPinePlan& Pl,const FTuft& Tf)
{
    // The taper is kept to the last third, full-bodied before it.
    static const double At2[2]={0.,.60},Wd2[2]={.62,1.};
    static const double At3[3]={0.,.40,.74},Wd3[3]={.55,1.,.70};
    const int32 Nb=Tf.Bends>=3?3:2;
    const double* Us=Nb==3?At3:At2;
    const double* Ws=Nb==3?Wd3:Wd2;
    const double Cr=Cs(Tf.Roll1),Sr=Sn(Tf.Roll1);
    FV Sec[3][3];
    int32 Id[3][3];
    FV Prev=Tf.Pa;
    for(int32 J=0;J<Nb;++J)
    {
        const double Uf=Us[J];
        const FV Here=J==0?Tf.Pa:Bez(Tf.Pa,Tf.Pc,Tf.Pb,Uf);
        const FV Next=J+1<Nb?Bez(Tf.Pa,Tf.Pc,Tf.Pb,Us[J+1]):Tf.Pb;
        const FV Tan=Safe3(J==0?Next-Here:Next-Prev,FV(1.,0.,0.));
        Prev=Here;
        FV Lat=Safe3(Tf.Face^Tan,AnyPerp(Tan));
        FV Nor=Safe3(Tan^Lat,Up3(1.));
        const FV Lat2=Lat*Cr+Nor*Sr;
        Nor=Nor*Cr-Lat*Sr;
        Lat=Lat2;
        const double Hw=Tf.HalfW*Ws[J],Th=Hw*.62;
        Sec[J][0]=Here-Lat*Hw-Nor*(Th*.35);
        Sec[J][1]=Here+Nor*Th;
        Sec[J][2]=Here+Lat*Hw-Nor*(Th*.35);
        const double Lit=J==0?Tf.Lit0:Lerp(Tf.Lit1,Tf.Lit2,Nb==3?(J-1)*.55:.25);
        Id[J][0]=Mark(Pl,Sec[J][0],SoftNrm(Pl,Nor*.6-Lat*.8,Tf.Face,Sec[J][0],.62),Paint(Pl,Tf.Tint,Lit*.80));
        Id[J][1]=Mark(Pl,Sec[J][1],SoftNrm(Pl,Nor,Tf.Face,Sec[J][1],.55),Paint(Pl,Tf.Tint,Lit*1.08));
        Id[J][2]=Mark(Pl,Sec[J][2],SoftNrm(Pl,Nor*.6+Lat*.8,Tf.Face,Sec[J][2],.62),Paint(Pl,Tf.Tint,Lit*.86));
    }
    const FV TanEnd=Safe3(Tf.Pb-Prev,FV(1.,0.,0.));
    const int32 IEnd=Mark(Pl,Tf.Pb,SoftNrm(Pl,TanEnd,Tf.Face,Tf.Pb,.7),Paint(Pl,Tf.Tint,Tf.Lit2));
    for(int32 K=0;K<3;++K)
    {
        const int32 K1=(K+1)%3;
        for(int32 J=0;J+1<Nb;++J)
        {
            Wound3(Pl,Id[J][K],Id[J+1][K],Id[J+1][K1],Sec[J][K],Sec[J+1][K],Sec[J+1][K1]);
            Wound3(Pl,Id[J][K],Id[J+1][K1],Id[J][K1],Sec[J][K],Sec[J+1][K1],Sec[J][K1]);
        }
        Wound3(Pl,Id[Nb-1][K],IEnd,Id[Nb-1][K1],Sec[Nb-1][K],Tf.Pb,Sec[Nb-1][K1]);
    }
}

inline int32 GreaterOf(int32 Ia,int32 Ib){return Ia>Ib?Ia:Ib;}
inline FV Blend3(const FV& Pa,const FV& Pb,double Tm){return Pa+(Pb-Pa)*Tm;}
inline int32 TrisLaid(const FPinePlan& Pl){return Pl.Mesh->I.Num()/3;}

// ------------------------------------------------------------ the skirt
// Level way out from the heart of a plume at Pos.
inline FV OutFrom(const FPlume& Pm,const FV& Pos,double Ang)
{
    return Flat3(Pos-Pm.Pd->Ctr,Flat3(PadFlat(*Pm.Pd,Ang,1.),Pm.Pd->AxU));
}
// 0 on the mean edge of the snow, 1 at the end of the envelope.
inline double SkirtQ(const FPlume& Pm,double Ang,double Tn)
{
    const double Mean=CapMean(Pm,Ang);
    return Mean+(1.-Mean)*Tn;
}
// The surface the sprays fill: the envelope, spread a little wider and
// carried a little higher below the snow where the air is calm, so that
// boughs reach outward under their load.
inline FV SkirtAt(const FPlume& Pm,double Ang,double Qn,double Off,FV& Nrm)
{
    const FV On=EnvAt(Pm,Ang,Qn,0.,Nrm);
    const double Mean=CapMean(Pm,Ang);
    const double Tn=Cl((Qn-Mean)/Mx(1.-Mean,.2),0.,1.5);
    const double Calm=1.-LeeOf(Pm,Ang);
    const FV Out=OutFrom(Pm,On,Ang);
    const double Spread=.085*Pm.Un*Calm*Tn*(.5+.5*Tn);
    const double Lift=.045*Pm.Un*Calm*Tn*Tn;
    return On+Out*Spread+Up3(Lift)+Nrm*Off;
}

// ------------------------------------------------------------ snow
constexpr double SnowDeep=1.15;

// The lobes of the mantle with their notches eased.
inline double SnowLobe(const FPlume& Pm,double Ang)
{
    const double Tap=Turn/Pm.Caps*.09;
    return .5*CapLobe(Pm,Ang)+.25*(CapLobe(Pm,Ang-Tap)+CapLobe(Pm,Ang+Tap));
}
inline double SnowEdge(const FPlume& Pm,double Ang)
{
    const double Tap=Turn/Pm.Caps*.09;
    const double Edge=.5*CapEdge(Pm,Ang)+.25*(CapEdge(Pm,Ang-Tap)+CapEdge(Pm,Ang+Tap));
    // Snow that the wind combs keeps an easier edge.
    return Lerp(Edge,CapMean(Pm,Ang),.30*Pm.Pd->Comb*Pm.Pd->Comb);
}

// Cross-section of the rolled lip of snow at one bearing.
struct FRim
{
    FV At=FV(0.,0.,0.),Dn=FV(0.,0.,-1.),Nr=FV(1.,0.,0.),Ct=FV(0.,0.,0.);
    FV Lip=FV(0.,0.,0.),Seat=FV(0.,0.,0.);
    double Edge=.5,Lobe=.5,Deep=.15,Rr=.07;
};

inline FV RimAt(const FRim& Rm,double Deg)
{
    const double Th=Deg*(Turn/360.);
    return Rm.Ct+(Rm.Dn*Cs(Th)+Rm.Nr*Sn(Th))*Rm.Rr;
}

inline void MakeRim(const FPlume& Pm,double Ang,FRim& Rm)
{
    const FBoughPad& Pd=*Pm.Pd;
    const double Mean=CapMean(Pm,Ang),Lee=LeeOf(Pm,Ang);
    Rm.Edge=SnowEdge(Pm,Ang);
    Rm.Lobe=SnowLobe(Pm,Ang);
    Rm.Deep=CapDepth(Pm,Ang)*SnowDeep;
    FV Nrm(0.,0.,1.);
    Rm.At=EnvAt(Pm,Ang,Rm.Edge,0.,Nrm);
    Rm.Dn=Safe3(EnvAt(Pm,Ang,Rm.Edge+.03,0.)-EnvAt(Pm,Ang,Rm.Edge-.03,0.),Up3(-1.));
    Rm.Nr=Safe3(Nrm-Rm.Dn*(Nrm|Rm.Dn),Up3(1.));
    Rm.Rr=Rm.Deep*(.38+.14*Rm.Lobe);
    // Full lobes hang lower under their own weight.
    Rm.Ct=Rm.At+Rm.Nr*(.42*Rm.Rr)-Rm.Dn*(.30*Rm.Rr)-Up3(.25*Rm.Rr*Rm.Lobe*(1.-.6*Lee));
    Rm.Lip=RimAt(Rm,-35.);
    // The underside ends well inside the heart, below its open top.
    const FV Hub=Pd.Ctr+Up3(.02*Pm.Un);
    const FV On=HeartAt(Pm,Ang,Mx(Rm.Edge-.12,Mean*.84-.04));
    Rm.Seat=Blend3(Hub,On,.70)-Up3(.02*Pm.Un);
}

// Where sprays slip out beneath the lip, and where their roots hide.
inline FV GateOf(const FRim& Rm){return Rm.Ct+Rm.Dn*(.35*Rm.Rr)-Rm.Nr*(.80*Rm.Rr);}
inline FV DenOf(const FRim& Rm,double Un)
{
    const FV Under=Rm.Seat-Rm.Lip;
    const FV Lx=Rm.Nr^Rm.Dn;
    const FV Inward=Safe3(Lx^Under,Up3(1.));
    return Rm.Lip+Under*.5+Inward*(.05*Un);
}
inline FV SnowApex(const FPlume& Pm)
{
    const FBoughPad& Pd=*Pm.Pd;
    // Piled a little toward the weather side.
    const FV Shift=Pd.AxU*(-(.03+.05*Pd.Comb)*Pm.Un)+Pd.AxV*(.04*Pm.Un*PickS(Pd.Key,4001));
    return Pd.Ctr+Shift+Up3(Pm.Htop+Pd.Load*SnowDeep*1.10);
}

// A thick pillow of snow. The dome swells gently over every lobe, rolls
// through a full round lip and tucks under into the heart.
inline void LayMantle(FPinePlan& Pl,const FPlume& Pm)
{
    const FBoughPad& Pd=*Pm.Pd;
    const bool bLead=Pl.Grade==0;
    // Rings from the crown down: share of the way over the dome (below 1)
    // or degrees round the lip; the last is the seat.
    static const int32 NumA[6]={12,24,36,36,36,18};
    static const double PosA[6]={.40,.76,84.,28.,-32.,0.};
    static const int32 NumB[5]={12,24,24,24,12};
    static const double PosB[5]={.55,88.,26.,-32.,0.};
    const int32 Rows=bLead?6:5;
    const int32* Nums=bLead?NumA:NumB;
    const double* Poss=bLead?PosA:PosB;
    const int32 Domes=bLead?2:1;
    const double Join=(bLead?84.:88.)*(Turn/360.);
    const FV Apex=SnowApex(Pm);
    const double Ph=Pick(Pd.Key,4002)*Turn;

    FRing Rg[6];
    double Puff[6][LatCap];
    for(int32 J=0;J<Rows;++J)
    {
        const int32 Nj=LesserOf(Nums[J],LatCap);
        Rg[J].Num=Nj;
        for(int32 I=0;I<Nj;++I)
        {
            const double Ang=Pm.CapSpin+Turn*I/Nj;
            FRim Rm;
            MakeRim(Pm,Ang,Rm);
            Puff[J][I]=Rm.Lobe;
            if(J<Domes)
            {
                const FV Top=RimAt(Rm,bLead?84.:88.);
                const FV Travel=Rm.Dn*Sn(Join)-Rm.Nr*Cs(Join);
                const FV Span=Top-Apex;
                const FV Hor(Span.X,Span.Y,0.);
                const double Sl=Len3(Span);
                const double Mound=Rm.Deep*(.55*(Rm.Lobe-.45)+.22*Sn(2.*Ang+Ph)+.12*Sn(3.*Ang-Ph));
                const FV B1=Apex+Hor*.52;
                const FV B2=Top-Travel*(.36*Sl)+Up3(Mound+.06*Rm.Deep);
                Rg[J].Pos[I]=Bezier3(Apex,B1,B2,Top,Poss[J]);
            }
            else if(J<Rows-1)Rg[J].Pos[I]=RimAt(Rm,Poss[J]);
            else Rg[J].Pos[I]=Rm.Seat;
        }
    }
    const int32 IApex=Mark(Pl,Apex,Up3(1.),Pl.SnowTop);
    for(int32 J=0;J<Rows;++J)
    {
        FRing& Rc=Rg[J];
        const int32 From=Rows-1-J;      // 0 seat, 1 lower lip, 2 nose, 3 brow
        const FRing& Up1=Rg[J>0?J-1:0];
        const FRing& Dn1=Rg[J+1<Rows?J+1:J];
        for(int32 I=0;I<Rc.Num;++I)
        {
            const FV Before=J>0?Up1.Pos[(I*Up1.Num+Rc.Num/2)/Rc.Num%Up1.Num]:Apex;
            const FV After=Dn1.Pos[(I*Dn1.Num+Rc.Num/2)/Rc.Num%Dn1.Num];
            const FV Round=Rc.Pos[(I+1)%Rc.Num]-Rc.Pos[(I+Rc.Num-1)%Rc.Num];
            const FV Gn=Safe3((After-Before)^Round,Up3(1.));
            const double Pf=Sat(Puff[J][I]*1.15);
            FC Col=Pl.SnowTop;
            FV Nr=Gn+Up3(.45);
            if(From==0){Col=Pl.SnowLow;Nr=Gn-Up3(.2);}
            else if(From==1){Col=Mix(Pl.SnowLow,Pl.SnowLip,.55+.35*Pf);Nr=Gn+Up3(.25);}
            else if(From==2){Col=Mix(Pl.SnowLip,Pl.SnowMid,.55+.40*Pf);Nr=Gn+Up3(.35);}
            else if(From==3)Col=Mix(Pl.SnowMid,Pl.SnowTop,.55+.45*Pf);
            else Col=Mix(Pl.SnowMid,Pl.SnowTop,.80+.20*Pf);
            Rc.Id[I]=Mark(Pl,Rc.Pos[I],Nr,Col);
        }
    }
    FanDown(Pl,IApex,Apex,Rg[0]);
    for(int32 J=0;J+1<Rows;++J)JoinRings(Pl,Rg[J],Rg[J+1]);
}

// ------------------------------------------------------------ sprays
// How far Pos has strayed into another plume of the tree, 0 when clear.
// The snow and the body just beneath it count; lapping skirts do not.
inline double StrayInto(const FPinePlan& Pl,int32 Self,const FV& Pos)
{
    double Worst=0.;
    for(int32 J=0;J<Pl.PadNum;++J)
    {
        if(J==Self)continue;
        const FBoughPad& Ot=Pl.Pads[J];
        const double Un=PadUnit(Ot);
        const FV Rel=Pos-Ot.Ctr;
        const double Top=Ot.Dome+.05*Un+Ot.Load*1.25,Bot=-.55*Ot.Fall;
        if(Rel.Z>Top+.04*Un || Rel.Z<Bot)continue;
        const double Dh=Rt(Rel.X*Rel.X+Rel.Y*Rel.Y);
        if(Dh>Ot.Len*(1.+Ot.Ahead)+.1)continue;
        const FV Dir=Dh>1.e-5?FV(Rel.X/Dh,Rel.Y/Dh,0.):Ot.AxU;
        // The pillow narrows toward its crown.
        const double Over=Sat((Rel.Z-.3*Ot.Dome)/Mx(Top-.3*Ot.Dome,.05));
        const double Ex=PadExtent(Ot,Dir)*(.86-.50*Over*Over);
        const double In1=Sat((Ex-Dh)/(.25*Ex))*Sm(Bot,Bot+.30*Ot.Fall,Rel.Z);
        Worst=Mx(Worst,In1);
    }
    return Worst;
}

// One bough of a plume: a curved spine that carries ranks of tufts.
struct FSprayBough
{
    FV Pa=FV(0.,0.,0.),Pc=FV(0.,0.,0.),Pb=FV(0.,0.,0.);    // spine, from where it shows to its tip
    FV Den=FV(0.,0.,0.);        // hidden hold of the first roots
    FV Face=FV(0.,0.,1.);
    FV Push=FV(0.,0.,0.);       // what the wind adds at a free tip
    double Len=.3;
    double Wide=.15;            // half breadth where fullest
    double Thick=.03;           // half depth of the ranks
    double TuftL=.28,TuftW=.04;
    double Flame=0.;            // 0 an open fan, 1 a drawn plume
    double Arch=.06;            // above 0 tips nod, below 0 they lift
    double Splay=1.;
    double Skew=0.;
    double Gain=1.;
    double Want=1.;
    int32 Tufts=0,Fancy=0;
    uint32 Key=0;
    FC Tint=FC(0.f,0.f,0.f,0.f);
};

inline FV SpineAt(const FSprayBough& Bg,double Sm1)
{
    if(Sm1<=0.)return Bg.Pa;
    if(Sm1>=1.)return Bg.Pb+(Bg.Pb-Bg.Pc)*(2.*(Sm1-1.));
    return Bez(Bg.Pa,Bg.Pc,Bg.Pb,Sm1);
}
inline FV SpineWay(const FSprayBough& Bg,double Sm1)
{
    const double Tc=Cl(Sm1,0.,1.);
    return Safe3((Bg.Pc-Bg.Pa)*(1.-Tc)+(Bg.Pb-Bg.Pc)*Tc,FV(1.,0.,0.));
}
// Half breadth along a bough, as a share of its fullest.
inline double BoughGirth(const FSprayBough& Bg,double Sm1)
{
    const double Fan=.50+.50*Sm(-.1,.75,Sm1);
    const double Quill=(.55+.45*Sm(-.1,.40,Sm1))*(1.-.55*Sm(.55,1.1,Sm1));
    return Lerp(Fan,Quill,Bg.Flame);
}

// Number of ranks along a bough: enough to cover its length, never so
// many that each is thin.
inline int32 RanksOf(const FSprayBough& Bg)
{
    const int32 Nt=Bg.Tufts;
    const double Lt=Cl(Bg.TuftL/Mx(Bg.Len,.05),.30,1.25);
    const int32 Most=LesserOf(Nt>=9?Nt/3:(Nt>=4?2:1),5);
    if(Nt<6 && Lt>.80)return 1;
    const int32 Need=1+int32(Mx(1.-Lt,0.)/(Lt*.50)+.55);
    const int32 Crowd=(Nt+4)/5+(Nt>=9 && Lt<.75?1:0);
    return LesserOf(GreaterOf(GreaterOf(Need,Crowd),Nt>=6?2:1),Most);
}

// Lays the tufts of one bough in lapping ranks. Ranks near the hold lie
// on top and end early; each later rank slips out beneath the one before.
// Returns how many finely bent tufts it used.
inline int32 LayBough(FPinePlan& Pl,const FSprayBough& Bg)
{
    const int32 Nt=Bg.Tufts;
    if(Nt<=0)return 0;
    FDice Lot(Bg.Key);
    const double Lt=Cl(Bg.TuftL/Mx(Bg.Len,.05),.30,1.25);
    const int32 Ranks=RanksOf(Bg);
    // Tufts stretch a little where few ranks must cover a long bough.
    const double Lap=Ranks>1?Cl(Lt,Mn(1./(1.+(Ranks-1)*.60),1.),1.05):1.;
    const double First=Ranks>1?Cl(1.-(Ranks-1)*Lap*.58,Mn(Lap*.80,.78),.78):1.;

    int32 Fancy=Bg.Fancy;
    const double Hand=Lot.Odds(.5)?1.:-1.;
    int32 Left=Nt;
    double Before=0.;
    for(int32 K=0;K<Ranks;++K)
    {
        const int32 Rest=Ranks-K;
        // Fans fill out toward their ends, plumes toward their midst.
        int32 Mk=Left;
        if(Rest>1)
        {
            // Share out what is left; a plume keeps its last rank slim.
            const double Lean1=Bg.Flame<.5?(K==0?.2:.6):(Rest==2?.85:.5);
            Mk=LesserOf(GreaterOf(int32(Left/double(Rest)+Lean1),1),Left-(Rest-1));
        }
        Left-=Mk;
        const double Fr1=Ranks>1?K/double(Ranks-1):1.;
        const double TipC=Lerp(First,1.,Fr1);
        const double Zk=Ranks>1?Bg.Thick*Lerp(.60,-.60,Fr1):0.;
        // A rank spreads no wider than its tufts can clothe.
        const double Girth=Mn(Bg.Wide*BoughGirth(Bg,TipC)*Bg.Splay,Bg.TuftW*(.95*Mk+.10));
        const double Pitch=2.*Girth/Mx(Mk-.35,1.);
        const double Stag=Mk>1?((K&1)?.22:-.22)*Hand/Mk:0.;
        const double Odd=Lot.In(0.,Turn);
        for(int32 J=0;J<Mk;++J)
        {
            const double Ra=Lot.Next(),Rb=Lot.Next(),Rc=Lot.Next(),Rd=Lot.Next(),Re=Lot.Next();
            double Uu=Mk>1?-1.+2.*J/(Mk-1):(Rb-.5)*.5;
            if(Mk==2)Uu*=.62;
            else if(Mk>2)Uu=Uu*(1.-.5/Mk)+Stag;
            Uu+=(Rc-.5)*.5/Mk;
            const double Au=Ab(Uu);

            // Rounded ends to every rank; plumes end in a longer point.
            const double Round1=Lerp(.16,.30,Bg.Flame)*Lap;
            double TipS=TipC-Round1*Au*Au+(Ra-.5)*.16*Lap+(K==Ranks-1?.04*Lap:0.);
            TipS+=Bg.Skew*Uu*.10*Lap;
            const double Long=Lap*(.90+.20*Rd)*(1.-.10*Au);
            double RootS=TipS-Long;
            if(K>0)RootS=Mn(RootS,Before-.38*Lap);
            const bool bHeld=K==0 || RootS<.06;

            // Out of the plane of the bough, so that it has a body from
            // every side.
            const double Vv=Sn(Odd+J*2.4+K*1.1);
            const double Keel=(1.-Au*Au)*.5-.2;
            const double Xt=Uu*Girth*(.92+.16*Re)+Bg.Skew*Bg.Wide*.35*TipS;
            const double Zt=Zk+Bg.Thick*(Keel+Vv*Lerp(.55,1.25,Bg.Flame))*(.4+.6*Fr1+.3);
            const double Xr=Xt*Lerp(.38,.22,Bg.Flame);
            const double Zr=Zk-Bg.Thick*.45;

            const double Sr=Mx(RootS,0.);
            const FV Tr=SpineWay(Bg,Sr),Tt=SpineWay(Bg,TipS);
            const FV Br=Safe3(Bg.Face^Tr,AnyPerp(Tr)),Bt=Safe3(Bg.Face^Tt,AnyPerp(Tt));
            const FV Nr=Tr^Br,Nq=Tt^Bt;

            FTuft Tf;
            if(bHeld)Tf.Pa=Blend3(Bg.Den,Bg.Pa,.35*Re)+Br*(Xr*.7)+Nr*(Zr*.5);
            else Tf.Pa=SpineAt(Bg,Sr)+Br*Xr+Nr*Zr;
            const double Free=Sat(TipS)*(.55+.45*Fr1);
            Tf.Pb=SpineAt(Bg,TipS)+Bt*Xt+Nq*Zt+Bg.Push*(Free*(.75+.5*Rb));

            const FV Chord=Tf.Pb-Tf.Pa;
            const double Tl=Len3(Chord);
            if(Tl<.03)continue;
            const FV Tw=Chord*(1./Tl);
            // Leaves wide and bends back into the stream; nods or lifts.
            const double Sm1=bHeld?.5*TipS+.08:.5*(Sr+TipS);
            FV Mid=SpineAt(Bg,Sm1)+Bt*(Lerp(Xr,Xt,.68))+Nq*(Lerp(Zr,Zt,.6)+Bg.Thick*.25);
            const FV Half=(Tf.Pa+Tf.Pb)*.5;
            Mid=Blend3(Half,Mid,bHeld?.55:.75);
            const bool bFine=Fancy>0 && K>=Ranks-2 && (K==Ranks-1 || Rd<.35) && Tl>Bg.TuftL*.8;
            const double Bow=bFine?1.25:1.;
            Mid=Mid+Bt*(Uu*.07*Tl*Bow)+Nq*(Bg.Arch*(.7+.6*Rc)*Tl*Bow)-Bg.Push*(.22*Free);
            FV Dev=Mid-Half;
            Dev=Dev-Tw*(Dev|Tw);
            const double Dl=Len3(Dev),Cap=(bFine?.13:.085)*Tl;
            if(Dl>Cap)Dev=Dev*(Cap/Dl);
            Tf.Pc=Through(Tf.Pa,Half+Dev,Tf.Pb);

            const double Want=.62*Pitch;
            Tf.HalfW=Cl(Lerp(Bg.TuftW,Want,.5),Bg.TuftW*.80,Bg.TuftW*1.30)*(.90+.20*Re)*Lerp(1.10,1.,Fr1);
            Tf.HalfW=Mn(Tf.HalfW,Tl*.16);
            Tf.HalfW=Mx(Tf.HalfW,Tl*(bHeld?.085:.10));
            Tf.Face=Safe3(Nq+Bt*(Uu*.45)+Up3(.20),Bg.Face);
            Tf.Roll1=-Uu*.40+(Ra-.5)*.55;
            if(bFine){Tf.Bends=3;--Fancy;}

            const double Lit=Bg.Gain*Lerp(1.07,.90,Ranks>1?Fr1:.4)*(1.-.10*Au)*(.90+.20*Rd)*(1.+.05*Vv);
            Tf.Lit0=.16+.16*Lit;
            Tf.Lit1=.70*Lit;
            Tf.Lit2=1.06*Lit+.04;
            Tf.Tint=Rc<.5?Mix(Bg.Tint,Pl.Cool,(.5-Rc)*.6):Mix(Bg.Tint,Pl.Warm,(Rc-.5)*.6);
            LayTuft(Pl,Tf);
        }
        Before=TipC;
    }
    return Bg.Fancy-Fancy;
}

constexpr int32 BoughCap=48;

// What every bough of one plume shares.
struct FGrove
{
    FV Wind=FV(0.,1.,0.);
    double Breeze=.5;           // strength of the wind through the tree
    double Wu=1.,Wv=0.;         // the wind along and across the plume
    double Gust=0.,Gust2=0.,Clump1=0.;
    double Size=1.;             // scale of a tuft
};

// Turn about the plume that carries a bough at Ang into the stream.
inline double DriftAt(const FPlume& Pm,const FGrove& Gv,double Ang)
{
    const double Own=-Sn(Ang)*Pm.Pd->Comb;
    const double Air=(-Sn(Ang)*Gv.Wu+Cs(Ang)*Gv.Wv)*(.25+.55*Gv.Breeze);
    return .62*Own+.50*Air;
}
inline double GustAt(const FGrove& Gv,double Ang)
{
    return .65*Sn(2.*Ang+Gv.Gust)+.35*Sn(3.*Ang+Gv.Gust2);
}

// Keeps a tip off the rock and out of the snow of neighbouring plumes.
inline bool TipClear(const FPinePlan& Pl,int32 Self,const FV& Pos,double Slack)
{
    if(Pos.X<RockAt(Pl,Pos.Z)+.03)return false;
    return StrayInto(Pl,Self,Pos)<=Slack;
}

// Plans one bough. Row 0 springs from under the lip, row 1 reaches out
// beneath it to the ends of the skirt, row 2 clothes the underside.
inline void PlanBough(const FPinePlan& Pl,const FPlume& Pm,const FGrove& Gv,int32 Self,int32 Row,int32 Ix,
                      double Ang,double Pitch,FSprayBough& Bg)
{
    const FBoughPad& Pd=*Pm.Pd;
    const double Un=Pm.Un;
    Bg.Key=Stir(Pd.Key+uint32(Ix)*0x68e31da4u+0x1b873593u);
    FDice Lot(Bg.Key^0x2c1b3c6du);
    const double Ra=Lot.Next(),Rb=Lot.Next(),Rc=Lot.Next(),Rd=Lot.Next(),Re=Lot.Next();

    FRim Rm;
    MakeRim(Pm,Ang,Rm);
    const double Lee=LeeOf(Pm,Ang);
    const double Gust=GustAt(Gv,Ang);
    // A few broad masses round the plume, so that its outline is no ring.
    const double Mass=Sn(3.*Ang+Gv.Clump1)*.6+Sn(5.*Ang+Gv.Gust2)*.4;
    const double Mean=CapMean(Pm,Ang);
    const double EdgeT=(Rm.Edge-Mean)/Mx(1.-Mean,.2);

    // Long and short boughs take turns; the weather side stays clipped.
    const double Alt=(Ix%2==0)?.05:-.05;
    const double Clip=.14*Pd.Comb*Sat(-Cs(Ang));
    double T0=0.,T1=1.,Off0=0.,Off1=0.,Share=1.;
    if(Row==0)
    {
        T0=EdgeT;
        T1=Mx(EdgeT+.45,.66+.14*Ra+.13*Mass+.10*Lee+Alt-Clip);
        Off0=0.; Off1=(.035+.035*Rb)*Un;
        Share=1.;
    }
    else if(Row==1)
    {
        T0=Mx(EdgeT,0.)+.10+.06*Rc;
        T1=1.02+.12*Ra+.14*Mass+.10*Lee+.05*Gust+Alt-Clip;
        Off0=-.07*Un; Off1=(.035*Rb-.01)*Un;
        Share=1.15;
    }
    else
    {
        T0=.30;
        T1=.78+.14*Ra+.06*Mass+.08*Lee-Clip;
        Off0=-.10*Un; Off1=-(.085+.03*Rb)*Un*(1.+.3*Lee);
        Share=.42;
    }
    T1=Cl(T1,T0+.35,Mx(1.32,T0+.35));
    // Ranks of a streaming plume stand further apart.
    const double Stack=1.+.9*Lee;
    if(Row==1){Off0*=Stack;Off1-=.02*Un*Lee;}
    if(Row==0)Off1+=.025*Un*Lee;

    const double Q0=Row==0?Rm.Edge:Mn(SkirtQ(Pm,Ang,T0),.80);
    FV N0(0.,0.,1.),N1(0.,0.,1.),Nm(0.,0.,1.);
    const FV S0=SkirtAt(Pm,Ang,Q0,Row==0?0.:Off0,N0);
    const FV Hub=Pd.Ctr+Up3(.02*Un);
    if(Row==0){Bg.Pa=GateOf(Rm);Bg.Den=DenOf(Rm,Un);}
    else if(Row==1)
    {
        const FV Hold=HeartAt(Pm,Ang,Cl(Q0-.06,Mean*.84,HeartEnd-.04));
        Bg.Den=Blend3(Hub,Hold,.80);
        Bg.Pa=Blend3(Hold,S0,.55);
    }
    else
    {
        const FV Hold=HeartAt(Pm,Ang,HeartEnd-.03);
        const FV Low=Blend3(HeartFloor(Pm),Hold,.62);
        Bg.Den=Blend3(Hub,Low,.72);
        Bg.Pa=Blend3(Low,Hold,.35);
    }

    // Sweep round toward the stream, further for longer boughs.
    const double Q1a=SkirtQ(Pm,Ang,T1);
    const double Far1=Mx(Len3(SkirtAt(Pm,Ang,Q1a,Off1,N1)-Bg.Pa),.1);
    const double Rad=Mx(Rt(Sq(Bg.Pa.X-Pd.Ctr.X)+Sq(Bg.Pa.Y-Pd.Ctr.Y))+.4*Far1,.25);
    const double Turn1=Cl(DriftAt(Pm,Gv,Ang)*(.55+.20*Gust)*Far1/Rad,-.70,.70)+(Rd-.5)*.12;

    // Draw back from rock and from the snow of other plumes.
    double Reach1=1.;
    FV Tip=SkirtAt(Pm,Ang+Turn1,Q1a,Off1,N1);
    const double Slack=Row==2?.45:.20;
    for(int32 Try=0;Try<4 && !TipClear(Pl,Self,Tip,Slack);++Try)
    {
        Reach1-=.14;
        Tip=SkirtAt(Pm,Ang+Turn1*Reach1,Lerp(Q0,Q1a,Reach1),Off1,N1);
    }
    const double Stray=StrayInto(Pl,Self,Tip);
    const double Q1=Lerp(Q0,Q1a,Reach1);
    if(Row==2)
    {
        // Under a long plume the lowest tufts hold to its outer part,
        // their roots tucked up among the boughs overhead.
        const double Span=Len3(Tip-Bg.Pa),Most=.40*Un;
        if(Span>Most)
        {
            Bg.Pa=Blend3(Tip,Bg.Pa,Most/Span);
            Bg.Den=Bg.Pa+(Bg.Pa-Tip)*.25+N1*(.07*Un);
        }
    }

    // The body of the curve. Calm boughs bow outward and nod; streaming
    // ones dip and recover toward a lifted tip.
    const double Am=Ang+Turn1*Reach1*.40,Qm=Lerp(Q0,Q1,.52);
    FV Mid=SkirtAt(Pm,Am,Qm,Lerp(Off0,Off1,.6),Nm);
    const FV Chord=(Bg.Pa+Tip)*.5;
    if(Row==0)Mid=Mid+(Bg.Pa-S0)*.45;
    else Mid=Blend3(Chord,Mid,Row==1?.70:.35);
    const double Flick=(.5+.5*Gust)*(.4+.6*Re);
    const double Bow=Far1*Reach1;
    Mid=Mid+Nm*(Bow*Lerp(.07,-.01,Lee));
    Tip=Tip+Up3(Bow*(.13*Lee*(.3+Flick)-.02*(1.-Lee)));
    Mid=Mid-Up3(Bow*.06*Lee);
    {
        const FV Half=(Bg.Pa+Tip)*.5;
        FV Dev=Mid-Half;
        const double Dl=Len3(Dev),Cap=.16*Mx(Len3(Tip-Bg.Pa),.05);
        if(Dl>Cap)Mid=Half+Dev*(Cap/Dl);
    }
    Bg.Pb=Tip;
    Bg.Pc=Through(Bg.Pa,Mid,Tip);
    Bg.Len=Mx(.5*(Len3(Mid-Bg.Pa)+Len3(Tip-Mid))+.5*Len3(Tip-Bg.Pa),.08);

    // Face of the bough, banked a little this way or that. In the stream
    // some boughs turn their fans on edge to feather the side view.
    const FV Way=Safe3(Tip-Bg.Pa,Rm.Dn);
    FV Face=Safe3(Nm+N1*.5+(Row==2?Up3(.15):Up3(.10)),Nm);
    Face=Safe3(Face-Way*(Face|Way),AnyPerp(Way));
    const FV Side=Safe3(Face^Way,AnyPerp(Way));
    const double Heel=(Ix%3==0)?.80:((Ix%3==1)?-.60:.30);
    const double Bank=((Ix%2==0)?.10:-.10)+.16*(Rc-.5)+Lee*Heel*(.6+.4*Rd)*(Row==0?.6:1.);
    Bg.Face=Safe3(Face*Cs(Bank)+Side*Sn(Bank),Face);

    const double Arc=Pitch*Rad;
    Bg.Flame=Sat(Lee*1.15+.10*Gv.Breeze*Pd.Comb);
    Bg.Wide=Arc*(Row==0?.50:(Row==1?.56:.55))*(.88+.24*Rb);
    Bg.Wide=Cl(Bg.Wide,.07*Un,.24*Un);
    Bg.Splay=(.90+.25*Re)*Lerp(1.08,.92,Bg.Flame);
    Bg.Thick=(Row==2?.022:.030)*Un*(1.+1.1*Lee);
    Bg.TuftL=Gv.Size*Lerp(.29,.36,Lee)*(.92+.16*Rd);
    Bg.TuftW=Gv.Size*(Row==0?.040:(Row==1?.044:.052))*(1.-.06*Lee);
    Bg.Arch=Lerp(.075,-.045,Sat(Lee*1.2))+(Rc-.5)*.05-.03*Gust*Lee;
    Bg.Skew=Cl(Turn1*1.2,-.6,.6);
    Bg.Push=(Gv.Wind*(.030+.050*Gv.Breeze)+Pd.AxU*(.025*Pd.Comb))*(Un*(.75+.5*(.5+.5*Gust))*(Row==2?.6:1.));

    // Light: upper ranks and the crown brightest, the lee tips catch it.
    const FV Out=OutFrom(Pm,Bg.Pa,Ang);
    const double Inward=Pd.bCrown?0.:Sat((Out|Flat3(Pd.Hold-Pd.Ctr,Pd.AxU*-1.))-.2);
    const double RowGain=Row==0?1.06:(Row==1?.96:.76);
    Bg.Gain=RowGain*Lerp(.92,1.05,Pd.High)*(.93+.14*Re)*(1.+.05*Lee)*(1.-.08*Inward)*(1.-.15*Stray);
    Bg.Tint=StrokeOf(Pl,Pd,Ang,Ix);

    // Spend where the eye goes.
    const double Wall=Sm(.1,.9,-Out.X)*(1.-Sm(.3,1.2,Bg.Pa.X-RockAt(Pl,Bg.Pa.Z)));
    Bg.Want=Share*(.55+Bg.Len/(.36*Un))*(.85+.3*Sat(Mass*.5+.5))*(1.+.55*Lee)*(1.-.45*Wall)*(1.-.55*Stray)*(.6+.4*Reach1);
}

// Clothes one plume in boughs within Tris triangles.
inline void LaySprays(FPinePlan& Pl,const FPlume& Pm,int32 Self,int32 Tris)
{
    const FBoughPad& Pd=*Pm.Pd;
    if(Tris<9*12)return;
    const bool bLead=Pl.Grade==0;
    // A share goes to the longer, more finely bent tufts at the ends.
    const int32 Pool=int32(Tris*(bLead?.11:.06))/6;
    const int32 Total=(Tris-Pool*6)/9;

    FGrove Gv;
    Gv.Wind=FV(0.,Pl.Gale,0.);
    Gv.Breeze=Sat(.25+.75*Pl.Blow);
    Gv.Wu=Gv.Wind|Pd.AxU; Gv.Wv=Gv.Wind|Pd.AxV;
    Gv.Gust=Pick(Pd.Key,4101)*Turn;
    Gv.Gust2=Pick(Pd.Key,4102)*Turn;
    Gv.Clump1=Pick(Pd.Key,4103)*Turn;
    // Fewer tufts must each be broader to clothe the same plume.
    const double Girth=(Pd.Len*(1.+.5*(Pd.Ahead-Pd.Rear))+Pd.Wid)*.5;
    Gv.Size=Cl(Girth/.66*Rt(145./double(Total)),.88,1.35);

    const int32 Per=LesserOf(GreaterOf(int32(Total/18.+.5),5),10);
    const int32 Unders=LesserOf(GreaterOf(Per-2,4),8);
    FSprayBough Boughs[BoughCap];
    int32 Num=0;
    double Sum=0.;
    for(int32 Row=0;Row<3;++Row)
    {
        const int32 Cnt=Row==2?Unders:Per;
        const double Pitch=Turn/Cnt;
        for(int32 K=0;K<Cnt && Num<BoughCap;++K)
        {
            const int32 Ix=Row*16+K;
            double Ang=Pm.Spin+Pitch*(K+.5*Row+.22*PickS(Pd.Key,4200+Ix));
            // Gather a few more toward the lee of a combed plume.
            Ang-=.16*Pd.Comb*Sn(Ang);
            PlanBough(Pl,Pm,Gv,Self,Row,Ix,Ang,Pitch,Boughs[Num]);
            Sum+=Boughs[Num].Want;
            ++Num;
        }
    }

    // Deal out the tufts.
    const int32 Least=LesserOf(3,Total/GreaterOf(Num,1));
    const int32 Rest=Total-Least*Num;
    double Cum=0.,CumF=0.,SumF=0.;
    int32 Given=0,GivenF=0;
    for(int32 I=0;I<Num;++I)
    {
        FSprayBough& Bg=Boughs[I];
        Cum+=Bg.Want;
        const int32 Upto=I==Num-1?Rest:LesserOf(int32(Rest*Cum/Mx(Sum,1.e-9)+.5),Rest);
        Bg.Tufts=Least+GreaterOf(Upto-Given,0);
        Given=GreaterOf(Given,Upto);
        if(I<Num-Unders)SumF+=Bg.Want;
    }
    for(int32 I=0;I<Num-Unders;++I)
    {
        FSprayBough& Bg=Boughs[I];
        CumF+=Bg.Want;
        const int32 Upto=LesserOf(int32(Pool*CumF/Mx(SumF,1.e-9)+.5),Pool);
        Bg.Fancy=GreaterOf(Upto-GivenF,0);
        GivenF=GreaterOf(GivenF,Upto);
    }
    // Bend to spare passes on to the next bough.
    int32 Carry=0;
    for(int32 I=0;I<Num;++I)
    {
        FSprayBough& Bg=Boughs[I];
        Bg.Fancy+=Carry;
        Carry=Bg.Fancy-LayBough(Pl,Bg);
    }
}

// ------------------------------------------------------------ from afar
// The same plume in one closed skin: snow above, a ragged skirt of green
// below, sharing the edge between them. Lead 54 triangles, companions 48.
inline void LayFarPlume(FPinePlan& Pl,const FPlume& Pm)
{
    const FBoughPad& Pd=*Pm.Pd;
    const double Un=Pm.Un;
    const int32 Ns=6,Ng=Pl.Grade==0?9:6;
    const double High=Lerp(.92,1.06,Pd.High);
    FRing Sh,Ed,EdG,Mid1,Lo;
    Sh.Num=Ed.Num=EdG.Num=Lo.Num=Ns; Mid1.Num=Ng;
    const FV Apex=SnowApex(Pm);
    const int32 IApex=Mark(Pl,Apex,Up3(1.),Pl.SnowTop);
    // Few sides stand a little proud to make up for their flats.
    const double Proud=(Ng==6?.035:.02)*Un;
    for(int32 I=0;I<Ns;++I)
    {
        const double Ang=Pm.Spin+Turn*I/Ns;
        const double Mean=CapMean(Pm,Ang);
        const double Wave=(I%2)==0?.06:-.06;
        const double Th=CapDepth(Pm,Ang)*SnowDeep;
        FV Nrm(0.,0.,1.);
        FV On=EnvAt(Pm,Ang,Mean*.55,0.,Nrm);
        Sh.Pos[I]=On+Nrm*(Th*.98)+Up3(Th*.10);
        Sh.Id[I]=Mark(Pl,Sh.Pos[I],Nrm+Up3(.5),Pl.SnowTop);
        On=EnvAt(Pm,Ang,Mean+.02+Wave*.5,0.,Nrm);
        Ed.Pos[I]=EdG.Pos[I]=On+Nrm*(Th*.50);
        Ed.Id[I]=Mark(Pl,Ed.Pos[I],Nrm+Up3(.45),Mix(Pl.SnowLip,Pl.SnowMid,.6));
        const FC Tint=StrokeOf(Pl,Pd,Ang,I);
        EdG.Id[I]=Mark(Pl,EdG.Pos[I],SoftNrm(Pl,Nrm,Nrm,On,1.),Paint(Pl,Tint,.56*High));
        const double Lee=LeeOf(Pm,Ang);
        On=SkirtAt(Pm,Ang,SkirtQ(Pm,Ang,.86+Wave*1.6+.08*Lee),-.01*Un,Nrm);
        Lo.Pos[I]=On;
        Lo.Id[I]=Mark(Pl,Lo.Pos[I],SoftNrm(Pl,Nrm,Nrm,On,1.),Paint(Pl,Tint,.60*High));
    }
    for(int32 I=0;I<Ng;++I)
    {
        const double Ang=Pm.Spin+Turn*I/Ng;
        const double Sw=.5+.5*Cs(Turn*3.*I/Ng);
        FV Nrm(0.,0.,1.);
        const FV On=SkirtAt(Pm,Ang,SkirtQ(Pm,Ang,.50+.08*Sw),(.015+.035*Sw)*Un+Proud,Nrm);
        Mid1.Pos[I]=On;
        Mid1.Id[I]=Mark(Pl,Mid1.Pos[I],SoftNrm(Pl,Nrm,Nrm,On,1.),Paint(Pl,StrokeOf(Pl,Pd,Ang,10+I),(.70+.10*Sw)*High));
    }
    const FV Bot=HeartFloor(Pm)-Up3(.03*Un);
    const int32 IBot=Mark(Pl,Bot,Up3(-1.),Paint(Pl,StrokeOf(Pl,Pd,0.,90),.20));
    FanDown(Pl,IApex,Apex,Sh);
    JoinRings(Pl,Sh,Ed);
    JoinRings(Pl,EdG,Mid1);
    JoinRings(Pl,Mid1,Lo);
    FanUp(Pl,IBot,Bot,Lo);
}

// ------------------------------------------------------------ the tree
inline void Raise(FBush& Bu)
{
    if(!(Bu.F.Size>1.e-4))return;
    FPinePlan Pl;
    PlanPine(Pl,Bu);
    const FV Mid1=Pl.Pads[0].Ctr;
    Bu.Heart=Bu.F.World(Mid1.X*.5,Mid1.Y*.5,Mid1.Z*.6);
    const int32 Start=TrisLaid(Pl);
    FRootSet Rs;
    if(!Pl.bDistant)PlanRoots(Pl,Rs);
    for(int32 Bx=0;Bx<Pl.BoleNum;++Bx)LayBole(Pl,Bx,Rs);
    if(!Pl.bDistant)LayRoots(Pl,Rs);

    FPlume Plumes[PadCap];
    double Sizes[PadCap];
    double Left=0.;
    for(int32 K=0;K<Pl.PadNum;++K)
    {
        const FBoughPad& Pd=Pl.Pads[K];
        MakePlume(Pd,Plumes[K]);
        Sizes[K]=Sq(Plumes[K].Un)*(1.+.25*Pd.Ahead)*(Pd.bCrown?1.08:1.);
        Left+=Sizes[K];
        if(!Pd.bCrown)LayArm(Pl,Pd);
        if(Pl.bDistant)LayFarPlume(Pl,Plumes[K]);
        else
        {
            LayHeart(Pl,Plumes[K]);
            LayMantle(Pl,Plumes[K]);
        }
    }
    if(Pl.bDistant)return;
    // Whatever the wood and snow leave goes to the needles.
    const int32 Budget=Pl.Grade==0?10940:6160;
    for(int32 K=0;K<Pl.PadNum;++K)
    {
        const int32 Room=Budget-(TrisLaid(Pl)-Start);
        if(Room<=0)break;
        const int32 Share=K==Pl.PadNum-1?Room:int32(Room*Sizes[K]/Mx(Left,1.e-9));
        Left-=Sizes[K];
        LaySprays(Pl,Plumes[K],K,Share);
    }
}
}
#endif
