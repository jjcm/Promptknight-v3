// Where shrubs take root, and the stone perches that seat them in the rock.
// Pockets are chosen from world-fixed lattice cells and the atlas alone, so
// both detail levels and every neighbouring tile agree on each one.
// Included inside namespace NightScarps.

constexpr double NestPitch=2400.;   // cm between lattice cells
constexpr double NestInset=300.;    // keeps pockets of adjoining cells apart
constexpr double NestReach=ShoalArt::Kit::NestSpan*100.;
constexpr double PocketArea=1050.;   // square metres of wall to one pocket
constexpr int PocketsPerCell=3;

struct FFooting
{
    V At,N;
    double Crown;
};

static int FloorCell(double X){return int(FMath::FloorToDouble(X));}

static FFooting FootingCorner(int I,int J)
{
    const double X=I*Cell,Y=J*Cell;
    const double Z=NightReach::Height(X,Y);
    const double W=NightReach::Height(X-Cell,Y),E=NightReach::Height(X+Cell,Y);
    const double S=NightReach::Height(X,Y-Cell),Nn=NightReach::Height(X,Y+Cell);
    return {V(X,Y,Z),V(W-E,S-Nn,2.*Cell).GetSafeNormal(),FMath::Clamp((4.*Z-W-E-S-Nn)/(Cell*2.),-1.,1.)};
}

// The undisplaced scarp surface, on the same triangles FCut refines.
static FFooting Footing(double X,double Y)
{
    const int I=FloorCell(X/Cell),J=FloorCell(Y/Cell);
    const double FX=X/Cell-I,FY=Y/Cell-J;
    FFooting A,B,D;
    double WA,WB,WD;
    if(NightReach::AcrossGrade(NightReach::Grid/2+I,NightReach::Grid/2+J))
    {
        B=FootingCorner(I,J+1); D=FootingCorner(I+1,J);
        if(FX+FY<=1.){A=FootingCorner(I,J);WB=FY;WD=FX;WA=1.-FX-FY;}
        else {A=FootingCorner(I+1,J+1);WB=1.-FX;WD=1.-FY;WA=FX+FY-1.;}
    }
    else
    {
        A=FootingCorner(I,J); D=FootingCorner(I+1,J+1);
        if(FX>=FY){B=FootingCorner(I+1,J);WB=FX-FY;WD=FY;WA=1.-FX;}
        else {B=FootingCorner(I,J+1);WB=FY-FX;WD=FX;WA=1.-FY;}
    }
    return {V(X,Y,A.At.Z*WA+B.At.Z*WB+D.At.Z*WD),(A.N*WA+B.N*WB+D.N*WD).GetSafeNormal(),A.Crown*WA+B.Crown*WB+D.Crown*WD};
}

static bool NearCable(double X,double Y)
{
    for(int K=0;K<NightLines::Count;++K)
    {
        const NightLines::FRoute& R=NightLines::Routes[K];
        const double AX=R.AX,AY=R.AY,DX=R.BX-AX,DY=R.BY-AY;
        const double T=FMath::Clamp(((X-AX)*DX+(Y-AY)*DY)/FMath::Max(DX*DX+DY*DY,1.),0.,1.);
        const double QX=AX+DX*T-X,QY=AY+DY*T-Y;
        const double Keep=R.Deck+900.;
        if(QX*QX+QY*QY<Keep*Keep)return true;
    }
    return false;
}

static bool OffLimits(double X,double Y,double Slack=0.)
{
    const FP P(X,Y);
    // Trail is distance from a centreline in cm. Paved is a unit mask.
    if(NightReach::Trail(P)<float(560.-Slack) || NightReach::Paved(P)>0.f)return true;
    if(NightReach::Clearance(P)<float(500.-Slack))return true;
    return NearCable(X,Y);
}

struct FHabit
{
    double Density;     // pockets relative to the common rate
    double Size;        // scale of the leading plant
    double Lo,Hi;       // accepted range of normal Z
    double Crest;       // >0 seeks brinks, <0 seeks the foot of walls
    double Climb;       // how steeply companions step from the leader
    double Proj,Thick;  // build of the perch
    double Three;       // odds of a third perch
};
static const FHabit& HabitOf(int Region)
{
    static const FHabit Habits[8]={
        {1.25,2.05,.03,.64, .15,.75,1.0,1.0,.65},  // tea
        {1.05,2.10,.04,.66,-.05,.55,1.05,1.0,.55}, // pine
        {1.00,2.05,.03,.62, .10,.60,1.0,1.05,.6},  // blossom
        {1.05,2.00,.03,.62, .05,.40,1.05,1.1,.55}, // maple
        {1.00,2.10,.05,.66,-.15,.25,1.15,.9,.55},  // sage
        {1.05,2.05,.04,.66, .45,.50,1.0,.95,.6},   // gorse
        {1.10,2.00,.03,.62, .00,.60,1.1,1.0,.6},   // crystal
        {1.05,2.15,.03,.64,-.15,.35,1.1,1.1,.6},   // myrtle
    };
    return Habits[FMath::Clamp(Region,0,7)];
}

// Slides over the heightfield along Out until the ground stands at Goal.
// Returns the signed run in cm.
static bool SeekRun(const V& From,const V& Out,double Goal,double Limit,double& Found)
{
    auto Miss=[&](double R){return NightReach::Height(From.X+Out.X*R,From.Y+Out.Y*R)-Goal;};
    double R0=0.,M0=Miss(0.);
    if(FMath::Abs(M0)<5.){Found=0.;return true;}
    const double Way=M0>0.?1.:-1.;   // too high: go outward and down
    double Step=60.;
    for(int K=0;K<14;++K)
    {
        const double R1=Way*FMath::Min(FMath::Abs(R0)+Step,Limit);
        const double M1=Miss(R1);
        if(M1*Way<=0.)
        {
            double A=R0,B=R1,MA=M0,MB=M1;
            for(int It=0;It<5;++It)
            {
                const double T=FMath::Clamp(MA/(MA-MB+1.e-9),.1,.9);
                const double Rm=A+(B-A)*T,Mm=Miss(Rm);
                if(FMath::Abs(Mm)<4.){Found=Rm;return true;}
                if(Mm*Way>0.){A=Rm;MA=Mm;} else {B=Rm;MB=Mm;}
            }
            Found=A+(B-A)*FMath::Clamp(MA/(MA-MB+1.e-9),0.,1.);
            return true;
        }
        if(FMath::Abs(R1)>=Limit)return false;
        // Lengthen the stride by the grade just seen.
        const double Grade=(M0-M1)*Way/FMath::Max(FMath::Abs(R1-R0),1.);
        Step=FMath::Clamp(Grade>.05?FMath::Abs(M1)/Grade*1.15:Step*1.8,50.,400.);
        R0=R1; M0=M1;
    }
    return false;
}

static bool SeekFoot(const V& From,const V& Out,double Goal,double Limit,FFooting& To)
{
    double Slide=0.;
    if(!SeekRun(From,Out,Goal,Limit,Slide))return false;
    To=Footing(From.X+Out.X*Slide,From.Y+Out.Y*Slide);
    return true;
}

static double PerchAt(const FFooting& G,int Region)
{
    FSculpt S;
    Sculptors[Region]({G.At*.01,G.N,G.Crown,NightBeds::Pigment(Region)},S);
    return S.Perch;
}

// Groves gather and thin across the country and up the walls.
static double GroveAt(double X,double Y,double Z)
{
    using namespace ShoalArt::Kit;
    const double A=N2(X/7000.+Z/9000.+3.7,Y/7000.-Z/11000.-1.9);
    const double B=N2(X/3100.-Z/4300.+17.,Y/3100.+Z/3900.+5.);
    return .35+1.25*Sm(-.45,.4,.75*A+.45*B);
}

struct FCand { V At; double Score; };

// Fills in one pocket around a chosen leader.
static bool MakeNest(const FFooting& Chosen,int Region,uint32 Seed,FNest& Nest)
{
    using namespace ShoalArt::Kit;
    const FHabit& Habit=HabitOf(Region);
    FDice Dice(Seed);
    const V Out=V(Chosen.N.X,Chosen.N.Y,0.).GetSafeNormal();
    if(Out.IsNearlyZero())return false;
    const V Along(-Out.Y,Out.X,0.);

    Nest=FNest();
    Nest.At=Chosen.At*.01; Nest.Normal=Chosen.N; Nest.Out=Out; Nest.Along=Along;
    Nest.Region=Region; Nest.Id=int32(Stir(Seed^0x1234567u)&0x3fffffffu); Nest.Seed=Stir(Seed+99u);
    const double Flat=FMath::Sqrt(FMath::Max(1.-Chosen.N.Z*Chosen.N.Z,.01));
    Nest.Lean=FMath::Clamp(Chosen.N.Z/Flat,0.,1.);
    Nest.Size=Habit.Size*Dice.In(.88,1.15);
    // One prevailing wind over a whole hillside.
    const double Gust=N2(Chosen.At.X/40000.+1.3,Chosen.At.Y/40000.-7.1);
    const V Gale=V(.8*Cs(Gust*3.),.8*Sn(Gust*3.)+.6,0.);
    Nest.Wind=(Gale|Along)>=0.?1.:-1.;

    Nest.Count=1;
    Nest.Feet[0]=Nest.At; Nest.FootN[0]=Chosen.N; Nest.FootCrown[0]=Chosen.Crown; Nest.Scale[0]=Nest.Size;

    auto Fits=[&](const FFooting& G,double Roomy)->bool
    {
        if(G.N.Z>Habit.Hi+.08 || (G.N|Chosen.N)<.72)return false;
        const V D=(G.At-Chosen.At)*.01;
        if(FMath::Abs(D.X)>8.5 || FMath::Abs(D.Y)>8.5 || FMath::Abs(D.Z)>7.5)return false;
        for(int K=0;K<Nest.Count;++K)
        {
            const V E=G.At*.01-Nest.Feet[K];
            const double Need=(PerchHalf(Nest.Scale[K])+Roomy);
            const double Ea=(E|Along)/Need,Ez=E.Z/(Need*.95);
            if(Ea*Ea+Ez*Ez<1.)return false;
        }
        return !OffLimits(G.At.X,G.At.Y,120.) && !OffLimits(G.At.X+Out.X*200.,G.At.Y+Out.Y*200.,160.);
    };

    const int Want=Dice.Odds(Habit.Three)?3:2;
    const double Lead=Dice.Odds(.5)?1.:-1.;
    const double Rise0=Dice.Odds(.5)?1.:-1.;
    double Left=0.,Right=0.,Top=0.;
    for(int K=1;K<Want;++K)
    {
        const double Sc=Nest.Size*(K==1?Dice.In(.68,.84):Dice.In(.52,.68));
        const double Gap=PerchHalf(Nest.Size)+PerchHalf(Sc);
        bool bDone=false;
        for(int Try=0;Try<5 && !bDone;++Try)
        {
            double Way=(K==1?Lead:-Lead);
            if(Try==3 || (K==2 && Try==4))Way=-Way;
            double Up=(K==1?Rise0:-Rise0)*(Try==2?-1.:1.);
            const double Ang=(.25+1.1*Habit.Climb)*Dice.In(.5,1.3);
            const double Dist=Gap*Dice.In(1.08,1.4)*(K==2 && Try==4?1.9:1.);
            const double Da=Way*Dist/FMath::Sqrt(1.+Ang*Ang*.6);
            const double Dz=Up*FMath::Min(Dist*Ang*.75,6.5);
            const V Start=Chosen.At+Along*(Da*100.);
            FFooting G;
            if(!SeekFoot(Start,Out,Chosen.At.Z+Dz*100.,900.,G))continue;
            if(!Fits(G,PerchHalf(Sc)*.95))continue;
            const int M=Nest.Count++;
            Nest.Feet[M]=G.At*.01; Nest.FootN[M]=G.N; Nest.FootCrown[M]=G.Crown; Nest.Scale[M]=Sc;
            const double A=((G.At-Chosen.At)|Along)*.01;
            if(A>0.)Right=FMath::Max(Right,A); else Left=FMath::Max(Left,-A);
            Top=FMath::Max(Top,(G.At.Z-Chosen.At.Z)*.01);
            bDone=true;
        }
    }
    // A perch with no companion seldom stands; the pocket is the unit.
    if(Nest.Count<2 && !Dice.Odds(.3))return false;

    // Accents on small knuckles beside the perches.
    const int Sprigs=2+int(Dice.Next()*2.99);
    for(int K=0;K<Sprigs+2 && Nest.Accents<FMath::Min(Sprigs,int(FNest::MaxAccents));++K)
    {
        const int Host=K%Nest.Count;
        const V H=Nest.Feet[Host]*100.;
        const double Half=PerchHalf(Nest.Scale[Host]);
        const double Way=Dice.Odds(.5)?1.:-1.;
        const double Da=Way*(Half+Dice.In(.6,2.2)),Dz=Dice.In(-2.6,1.8);
        const double Sc=Nest.Size*Dice.In(.42,.62);
        FFooting G;
        if(!SeekFoot(H+Along*(Da*100.),Out,H.Z+Dz*100.,600.,G))continue;
        if(G.N.Z>Habit.Hi+.1 || (G.N|Chosen.N)<.7)continue;
        bool bClash=false;
        for(int J=0;J<Nest.Count;++J)
        {
            const V E=G.At*.01-Nest.Feet[J];
            const double Ea=(E|Along)/(PerchHalf(Nest.Scale[J])+.5),Ez=(E.Z-.6)/(1.2+Nest.Scale[J]);
            if(Ea*Ea+Ez*Ez<1.)bClash=true;
        }
        for(int J=0;J<Nest.Accents;++J)if(V::Dist(G.At*.01,Nest.Sprig[J])<1.8)bClash=true;
        if(bClash || OffLimits(G.At.X,G.At.Y,160.))continue;
        const int M=Nest.Accents++;
        Nest.Sprig[M]=G.At*.01; Nest.SprigN[M]=G.N; Nest.SprigCrown[M]=G.Crown; Nest.SprigScale[M]=Sc;
    }
    Nest.Left=FMath::Min(Left+PerchHalf(Nest.Size),8.);
    Nest.Right=FMath::Min(Right+PerchHalf(Nest.Size),8.);
    Nest.Rise=Top+2.5*Nest.Size;
    return true;
}

static void FindNests(int I,int J,TArray<FNest>& Nests)
{
    using namespace ShoalArt::Kit;
    FDice Dice(SeedOf(I,J,9173));
    const double X0=I*NestPitch,Y0=J*NestPitch;

    // Quick refusal of open ground.
    {
        const double H0=NightReach::Height(X0+NestPitch*.5,Y0+NestPitch*.5);
        double Lo=H0,Hi=H0;
        for(int K=0;K<4;++K)
        {
            const double H=NightReach::Height(X0+NestPitch*((K&1)?.85:.15),Y0+NestPitch*((K&2)?.85:.15));
            Lo=FMath::Min(Lo,H); Hi=FMath::Max(Hi,H);
        }
        if(Hi-Lo<350.)return;
    }

    // Survey the cell. Wall is counted by its upright area, so a tall sheer
    // face earns as many pockets as a long ramp of the same extent.
    constexpr int G=7;
    const double Stride=NestPitch/(G-1);
    double Hs[G*G];
    double Lo=1.e12,Hi=-1.e12;
    for(int B=0;B<G;++B)for(int A=0;A<G;++A)
    {
        const double H=NightReach::Height(X0+A*Stride,Y0+B*Stride);
        Hs[B*G+A]=H; Lo=FMath::Min(Lo,H); Hi=FMath::Max(Hi,H);
    }
    if(Hi-Lo<600.)return;

    const auto Climate=NightReach::Climate(FP(X0+NestPitch*.5,Y0+NestPitch*.5));
    const int Region=Climate.Region();
    const FHabit& Habit=HabitOf(Region);

    FCand Cands[G*G];
    int Num=0;
    double Expect=0.;
    for(int B=0;B<G;++B)for(int A=0;A<G;++A)
    {
        const double Jx=Dice.Pm(.45),Jy=Dice.Pm(.45),Luck=Dice.Next();
        const int A0=FMath::Max(A-1,0),A1=FMath::Min(A+1,G-1),B0=FMath::Max(B-1,0),B1=FMath::Min(B+1,G-1);
        const double Gx=(Hs[B*G+A1]-Hs[B*G+A0])/((A1-A0)*Stride),Gy=(Hs[B1*G+A]-Hs[B0*G+A])/((B1-B0)*Stride);
        const double Grade=FMath::Sqrt(Gx*Gx+Gy*Gy);
        const double NZ=1./FMath::Sqrt(1.+Grade*Grade);
        if(NZ>Habit.Hi+.04)continue;
        // Edge samples stand for half a stride.
        const double Share=((A==0 || A==G-1)?.5:1.)*((B==0 || B==G-1)?.5:1.);
        const double Area=Share*Sq(Stride*.01)*FMath::Min(Grade,6.);
        const double X=FMath::Clamp(X0+(A+Jx)*Stride,X0+NestInset,X0+NestPitch-NestInset);
        const double Y=FMath::Clamp(Y0+(B+Jy)*Stride,Y0+NestInset,Y0+NestPitch-NestInset);
        const double Z=Hs[B*G+A];
        const double Grove=GroveAt(X,Y,Z);
        Expect+=Area/PocketArea*Habit.Density*Grove;
        const double High=(Z-Lo)/FMath::Max(Hi-Lo,1.);
        Cands[Num++]={V(X,Y,Z),Luck*.9+.35*(Grove-.9)+Habit.Crest*(High-.5)+.2*(1.-FMath::Abs(NZ-.38)/.38)};
    }
    if(Num==0)return;
    const double Roll0=Dice.Next();
    // Stochastic rounding keeps the expected count on sparse ground.
    int Want=int(FMath::FloorToDouble(Expect+Roll0*.999));
    Want=FMath::Min(Want,PocketsPerCell);
    if(Want<=0)return;

    // Best first.
    for(int A=1;A<Num;++A)
    {
        const FCand C0=Cands[A];
        int B=A-1;
        while(B>=0 && Cands[B].Score<C0.Score){Cands[B+1]=Cands[B];--B;}
        Cands[B+1]=C0;
    }

    V Taken[PocketsPerCell];
    int Got=0,Tries=0;
    bool Used[G*G]={};
    const double Apart=Dice.In(1500.,2300.);
    while(Got<Want && Tries<Want+2)
    {
        ++Tries;
        // Weigh a few candidates against the structure of the rock.
        FFooting Best{V::ZeroVector,V::UpVector,0.};
        double BestScore=-1.e9;
        int Weighed=0,Looked=0;
        for(int K=0;K<Num && Weighed<4 && Looked<10;++K)
        {
            if(Used[K])continue;
            bool bNear=false;
            for(int T=0;T<Got;++T)if(V::Dist(Taken[T],Cands[K].At)<Apart)bNear=true;
            if(bNear){Used[K]=true;continue;}
            Used[K]=true; ++Looked;
            const FFooting F=Footing(Cands[K].At.X,Cands[K].At.Y);
            if(F.N.Z<Habit.Lo*.25 || F.N.Z>Habit.Hi)continue;
            const V Out=V(F.N.X,F.N.Y,0.).GetSafeNormal();
            if(Out.IsNearlyZero())continue;
            const double Up=NightReach::Height(F.At.X-Out.X*500.,F.At.Y-Out.Y*500.)-F.At.Z;
            const double Down=F.At.Z-NightReach::Height(F.At.X+Out.X*500.,F.At.Y+Out.Y*500.);
            if(Up+Down<650. || Up<220. || Down<200.)continue;
            if(OffLimits(F.At.X,F.At.Y) || OffLimits(F.At.X+Out.X*300.,F.At.Y+Out.Y*300.) ||
               OffLimits(F.At.X-Out.X*250.,F.At.Y-Out.Y*250.,100.))continue;
            ++Weighed;
            const double Notch=Sat(-F.Crown*2.5);
            const double Score=Cands[K].Score+.9*PerchAt(F,Region)+.3*Notch;
            if(Score>BestScore){BestScore=Score;Best=F;}
        }
        if(BestScore<-1.e8)break;

        // Settle onto the nearest thick seam just above or below.
        {
            const V Out=V(Best.N.X,Best.N.Y,0.).GetSafeNormal();
            double Hold=PerchAt(Best,Region);
            if(Hold<.6)
            {
                const FFooting From=Best;
                for(int K=0;K<4;++K)
                {
                    const double Dz=(K&1?1.:-1.)*(K<2?130.:260.);
                    FFooting F;
                    if(!SeekFoot(From.At,Out,From.At.Z+Dz,400.,F))continue;
                    if(F.N.Z>Habit.Hi || F.At.X<X0+NestInset*.5 || F.At.X>X0+NestPitch-NestInset*.5 ||
                       F.At.Y<Y0+NestInset*.5 || F.At.Y>Y0+NestPitch-NestInset*.5)continue;
                    const double Here=PerchAt(F,Region)-.04*(1+K/2);
                    if(Here>Hold+.1 && !OffLimits(F.At.X,F.At.Y)){Hold=Here;Best=F;}
                }
            }
        }
        const auto Here=NightReach::Climate(FP(Best.At));
        const int Own=Here.Region();
        if(Here.Weight[Own]<.55f)continue;
        FNest Nest;
        if(!MakeNest(Best,Own,SeedOf(I,J,300+Tries),Nest))continue;
        Taken[Got++]=Best.At;
        Nests.Add(Nest);
    }
}

// Every nest whose pocket can touch this tile, and the seats grown from them.
struct FSeat
{
    ShoalArt::Kit::Flora::FPerch Perch;
    ShoalArt::Kit::Flora::FRootFrame Frame;
    C Rock=C(0.f,0.f,0.f,0.f);
    float Band=0.f;
    int Region=0;
    bool bAccent=false;
};
static void GatherNests(FIntPoint Tile,TArray<FNest>& Nests)
{
    const double X0=Tile.X*Span-NestReach,Y0=Tile.Y*Span-NestReach;
    const double X1=X0+Span+2.*NestReach,Y1=Y0+Span+2.*NestReach;
    for(int J=FloorCell(Y0/NestPitch);J<=FloorCell(Y1/NestPitch);++J)
        for(int I=FloorCell(X0/NestPitch);I<=FloorCell(X1/NestPitch);++I)
        {
            if(I*NestPitch+NestPitch<X0 || I*NestPitch>X1)continue;
            if(J*NestPitch+NestPitch<Y0 || J*NestPitch>Y1)continue;
            const int Before=Nests.Num();
            FindNests(I,J,Nests);
            for(int K=Nests.Num()-1;K>=Before;--K)
            {
                const V At=Nests[K].At*100.;
                // Keep exactly those whose reach touches the tile.
                if(At.X<X0 || At.X>X1 || At.Y<Y0 || At.Y>Y1)Nests.RemoveAt(K);
            }
        }
}

// The displaced rock over a footing, as FCut would raise it.
static V Raised(const FFooting& G,const FNest* Nests,int Count,C& Paint,float& Band)
{
    const double Rock=1.-Stone::Ease(.46,.79,G.N.Z);
    const auto Climate=NightReach::Climate(FP(G.At));
    const FCarving Shape=Carve(G.At,G.N,G.Crown,Climate,Nests,Count);
    Paint=Shape.Pigment;
    Band=NightBeds::Band(Climate);
    return G.At+G.N*((9.+51.*Shape.Depth)*Rock-19.*(1.-Rock));
}

// Fits a perch to the lie of the wall about one root.
static void SeatAt(const FNest& Nest,const FFooting& G,double Sc,int Rank,bool bAccent,uint32 Seed,FSeat& Seat)
{
    using namespace ShoalArt::Kit;
    const FHabit& Habit=HabitOf(Nest.Region);
    FDice Dice(Seed);
    V Out=V(G.N.X,G.N.Y,0.).GetSafeNormal();
    if(Out.IsNearlyZero())Out=Nest.Out;
    Out=(Out*1.5+Nest.Out).GetSafeNormal();
    const V Along(-Out.Y,Out.X,0.);
    const V Root=Raised(G,&Nest,1,Seat.Rock,Seat.Band);

    Flora::FPerch& P=Seat.Perch;
    P.At=Root*.01; P.Out=Out; P.Side=Along; P.Seed=Stir(Seed+7u);
    if(bAccent){P.Half=1.05*Sc+.25;P.Proj=.75*Sc+.2;P.Thick=.8*Sc+.25;}
    else
    {
        P.Half=PerchHalf(Sc)*Dice.In(.95,1.12);
        P.Proj=(.72*Sc+.35)*Habit.Proj*Dice.In(.92,1.1);
        P.Thick=(.85*Sc+.4)*Habit.Thick*Dice.In(.9,1.15);
    }
    P.Skew=Dice.Pm(.3);
    P.Tilt=Dice.Pm(.07);

    const double Flat=FMath::Sqrt(FMath::Max(1.-G.N.Z*G.N.Z,.01));
    const double Lean=FMath::Clamp(G.N.Z/Flat,0.,1.1);
    auto Measure=[&](double Y,double Z,double Guess)->double
    {
        const V From=G.At+Along*(Y*100.);
        double Slide=0.;
        const double Limit=(FMath::Abs(Guess)+2.5)*100.;
        if(!SeekRun(From,Out,G.At.Z+Z*100.,Limit,Slide))return Guess;
        return FMath::Clamp(Slide*.01,Guess-1.8,Guess+1.8);
    };
    P.WallUp=Measure(0.,P.Thick,-Lean*P.Thick);
    P.WallDn=Measure(0.,-P.Thick,Lean*P.Thick);
    if(!bAccent)
    {
        P.WallL=FMath::Clamp(Measure(-P.Half,0.,0.),-2.,2.);
        P.WallR=FMath::Clamp(Measure(P.Half,0.,0.),-2.,2.);
    }
    Flora::FRootFrame& F=Seat.Frame;
    const double T=P.StandT(),Y=T*P.Half,Z=P.TopZ(Y);
    const double W=P.WallX(Y,Z),Front=Mx(P.FrontX(Y),W+.3);
    const double X=Lerp(W,Front,bAccent?.5:.55);
    F.At=P.World(X,Y,Z-.04);
    F.Out=Out; F.Side=Along; F.Size=Sc;
    F.Lean=FMath::Clamp(-P.WallUp/P.Thick,0.,1.1);
    F.Back=(X-W)/Sc; F.Lip=(Front-X)/Sc; F.Girth=P.Half/Sc;
    F.Wind=Nest.Wind;
    // Companions drift in hue from their leader.
    const double Cast=Unit01(Stir(Nest.Seed^0x68e31da4u));
    F.Hue=Sat(Cast+(Rank==0?0.:Dice.Pm(.45))+(bAccent?Dice.Pm(.3):0.));
    if(Rank>0 && !bAccent && Ab(F.Hue-Cast)<.15)F.Hue=Cast<.5?Cast+.3:Cast-.3;
    F.Rank=Rank; F.Seed=Stir(Seed*2654435761u+17u);
    Seat.Region=Nest.Region; Seat.bAccent=bAccent;
}

// A tile samples plants across its borders for continuous rock shading.
// Only the tile under the root emits the plant and its stone perch. Both
// materials consume this local list during the same mesh build.
static void SeatNests(FIntPoint Tile,const TArray<FNest>& Nests,TArray<FSeat>& Seats)
{
    for(const FNest& Nest:Nests)
    {
        const V At=Nest.At*100.;
        if(FloorCell(At.X/Span)!=Tile.X || FloorCell(At.Y/Span)!=Tile.Y)continue;
        for(int K=0;K<Nest.Count;++K)
        {
            FSeat Seat;
            SeatAt(Nest,{Nest.Feet[K]*100.,Nest.FootN[K],Nest.FootCrown[K]},Nest.Scale[K],K,false,Nest.Seed+uint32(K)*7919u,Seat);
            Seats.Add(Seat);
        }
        for(int K=0;K<Nest.Accents;++K)
        {
            FSeat Seat;
            SeatAt(Nest,{Nest.Sprig[K]*100.,Nest.SprigN[K],Nest.SprigCrown[K]},Nest.SprigScale[K],3,true,Nest.Seed+uint32(K)*104729u+5u,Seat);
            Seats.Add(Seat);
        }
    }
}

static void EmitGrown(FReefMesh& Mesh,const ShoalArt::Kit::Flora::FFloraMesh& Grown,int From,int FromI,float Rough,float Metal)
{
    const int Base=Mesh.P.Num()-From;
    Mesh.P.Reserve(Mesh.P.Num()+Grown.P.Num()-From);
    for(int K=From;K<Grown.P.Num();++K)
    {
        const C Col=Grown.C[K];
        Mesh.Vertex(Grown.P[K]*100.,Grown.N[K],FPaint(C(Col.R,Col.G,Col.B,0.f),Rough,Metal));
    }
    for(int K=FromI;K+2<Grown.I.Num();K+=3)
    {
        const int A=Base+Grown.I[K],B=Base+Grown.I[K+1],D=Base+Grown.I[K+2];
        if(((Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A])).SizeSquared()<1.e-6)continue;
        Mesh.Tri(A,B,D);
    }
}

// The stone of every perch rooted in this tile, in the rock's own finish.
static void LayPerches(FReefMesh& Mesh,const TArray<FSeat>& Seats,bool Distant)
{
    using namespace ShoalArt::Kit;
    // Cover colour, its share, and how far it hangs over the lip.
    static const uint32 Soils[8]={0x5F8A2C,0xE2E8F4,0x5C7A34,0x8A6A34,0xE6AE70,0x8A8C44,0xA8C8D8,0x6A7C30};
    static const double Covers[8]={.85,1.,.7,.6,.8,.75,.55,.85};
    static const double Drapes[8]={.6,.5,.35,.2,.3,.4,.3,.6};
    Flora::FFloraMesh Stone1;
    for(const FSeat& Seat:Seats)
    {
        const int R=FMath::Clamp(Seat.Region,0,7);
        Flora::FPerchLook L;
        // Lift out of the shaded seat toward the region's plain stone.
        const C Plain=Mul(NightBeds::Pigment(R),.89);
        L.Rock=Mul(Mix(Seat.Rock,Plain,.35),1.08);
        L.Lip=Mul(L.Rock,1.3);
        L.Under=Mul(L.Rock,.68);
        L.Soil=Mul(Ink(Soils[R]),.89);
        L.Cover=Covers[R]; L.Drape=Drapes[R];
        const int From=Stone1.P.Num(),FromI=Stone1.I.Num();
        Flora::Ledge(Stone1,Seat.Perch,L,Distant || Seat.bAccent);
        EmitGrown(Mesh,Stone1,From,FromI,.86f,Seat.Band);
    }
}

// Grows the plants of every nest rooted inside this tile.
static void GrowNests(FReefMesh& Mesh,const TArray<FSeat>& Seats,bool Distant)
{
    using namespace ShoalArt::Kit;
    Flora::FFloraMesh Grown;
    int Sprigs=0;
    for(const FSeat& Seat:Seats)
    {
        Flora::FRootFrame F=Seat.Frame;
        F.bFar=Distant;
        if(Seat.bAccent)
        {
            if(Distant && (Sprigs++&1))continue;
            Flora::Sprout(Grown,F,Seat.Region);
        }
        else
        {
            Sprigs=0;
            Flora::Grow(Grown,F,Seat.Region);
        }
    }
    EmitGrown(Mesh,Grown,0,0,.72f,0.f);
}
