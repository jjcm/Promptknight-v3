#include "NightRockFace.h"

// Saffron Dunes: fossil sand. The wind laid these beds at one lean, turned, and cut them again
// at another, and water, salt and sun have been opening the seams ever since. So nothing here
// lies in courses. Every large form is a sweep whose beds run its whole length, draw together at
// the tail and break off at an undercut lip. An outcrop is three of them around a stained hollow.
namespace ShoalArt::DuneRock
{
constexpr double FullTurn=6.283185307179586;

// Dice without a memory. Both passes ask the same question and hear the same answer.
double Dice(uint32 Seed,int Slot)
{
    uint32 Mix=Seed+static_cast<uint32>(Slot)*0x9E3779B9u;
    Mix=(Mix^(Mix>>16))*0x7FEB352Du;
    Mix=(Mix^(Mix>>15))*0x846CA68Bu;
    return static_cast<double>((Mix^(Mix>>16))&0xFFFFFFu)/16777215.;
}
double Swing(uint32 Seed,int Slot) {return Dice(Seed,Slot)*2.-1.;}
double Ramp(double From,double To,double At)
{
    const double Share=FMath::Clamp((At-From)/(To-From),0.,1.);
    return Share*Share*(3.-2.*Share);
}
// Eases a stray coordinate back inside its limit, and never flattens anything against it.
double Soft(double Value,double Limit)
{
    const double Knee=Limit*.9,Over=FMath::Abs(Value)-Knee,Room=Limit-Knee;
    return Over<=0.?Value:(Value<0.?-1.:1.)*(Knee+Over*Room/(Room+Over));
}
FLinearColor Blend(const FLinearColor& From,const FLinearColor& To,double Share)
{
    return From+(To-From)*static_cast<float>(FMath::Clamp(Share,0.,1.));
}

struct FScene
{
    Reef::FReefMesh& Out;
    FVector Sky;        // straight up, as the face sees it
    double Metres;      // altitude of the origin
    double Dust;        // how much pale sand lies on whatever looks at the sky
    bool Far;
};

// Every vertex of stone passes through here for its contact shade, its dust and the hue of the
// belt it stands in. Belts follow true altitude, so neighbouring outcrops agree about them.
int Put(FScene& Scene,const FVector& At,const FVector& Normal,const Reef::FPaint& Paint)
{
    const double Facing=Normal|Scene.Sky,Open=Ramp(-34.,30.,At.Z);
    const double Belt=FMath::Sin((Scene.Metres+(At|Scene.Sky)*.01)*.62);
    Reef::FPaint Worn=Paint;
    Worn.Color=Blend(Worn.Color,Reef::Dye(Belt>0.?0xF3B565:0x7E2638,0.f),.55*Scene.Dust*FMath::Abs(Belt));
    Worn.Color=Blend(Worn.Color,Reef::Dye(0xFAD9A0,0.f),Scene.Dust*Open*Ramp(.42,.97,Facing));
    Worn.Color*=static_cast<float>((.56+.44*Open)*(Facing<0.?1.+.36*Facing:1.+.09*Facing));
    Worn.Color.A=Paint.Color.A;
    Scene.Out.Vertex(At,Normal,Worn);
    return Scene.Out.P.Num()-1;
}

// Corners run counter clockwise as seen from outside the stone.
void Facet(FScene& Scene,const FVector& A,const FVector& B,const FVector& D,
           const Reef::FPaint& PaintA,const Reef::FPaint& PaintB,const Reef::FPaint& PaintD)
{
    const FVector Area=(B-A)^(D-A);
    if(Area.SizeSquared()<.01)return;
    const FVector Normal=Area.GetSafeNormal();
    const int First=Put(Scene,A,Normal,PaintA);
    Put(Scene,B,Normal,PaintB);Put(Scene,D,Normal,PaintD);
    Scene.Out.Tri(First,First+2,First+1);
}
void Panel(FScene& Scene,const FVector& A,const FVector& B,const FVector& D,const FVector& E,
           const Reef::FPaint& Near,const Reef::FPaint& Away)
{
    const FVector Normal=((D-A)^(E-B)).GetSafeNormal();
    const int First=Put(Scene,A,Normal,Near);
    Put(Scene,B,Normal,Near);Put(Scene,D,Normal,Away);Put(Scene,E,Normal,Away);
    Scene.Out.Tri(First,First+2,First+1);Scene.Out.Tri(First,First+3,First+2);
}

struct FSheet
{
    int Runs=0,Bands=0;     // quads along the beds and across them
    TArray<FVector> Points;
    void Size(int Along,int Across) {Runs=Along;Bands=Across;Points.SetNum((Runs+1)*(Bands+1));}
    FVector& At(int Along,int Across) {return Points[Across*(Runs+1)+Along];}
    const FVector& At(int Along,int Across) const {return Points[Across*(Runs+1)+Along];}
    // The very triangle that is drawn at a fractional address, so dressing never floats.
    FVector Rest(double Along,double Across,FVector& Normal) const
    {
        const int Run=FMath::Clamp(static_cast<int>(Along),0,Runs-1);
        const int Band=FMath::Clamp(static_cast<int>(Across),0,Bands-1);
        const double S=FMath::Clamp(Along-Run,0.,1.),T=FMath::Clamp(Across-Band,0.,1.);
        const FVector A=At(Run,Band),B=At(Run,Band+1),D=At(Run+1,Band+1),E=At(Run+1,Band);
        Normal=(T>S?(B-A)^(D-A):(D-A)^(E-A)).GetSafeNormal();
        return T>S?A+(B-A)*T+(D-B)*S:A+(E-A)*S+(D-E)*T;
    }
};

// Smooth where the stone rolls and hard where it breaks. A corner shares its light only with
// the neighbours that lean nearly its own way, and each band keeps its own crisp dye.
template<class FTint>
void Skin(FScene& Scene,const FSheet& Sheet,const FTint& Tint)
{
    TArray<FVector> Leans;
    Leans.Reserve(Sheet.Runs*Sheet.Bands);
    for(int Band=0;Band<Sheet.Bands;++Band)for(int Run=0;Run<Sheet.Runs;++Run)
        Leans.Add(((Sheet.At(Run+1,Band+1)-Sheet.At(Run,Band))^(Sheet.At(Run+1,Band)-Sheet.At(Run,Band+1))).GetSafeNormal());
    for(int Band=0;Band<Sheet.Bands;++Band)for(int Run=0;Run<Sheet.Runs;++Run)
    {
        const FVector Own=Leans[Band*Sheet.Runs+Run];
        int Corner[4];
        for(int Turn=0;Turn<4;++Turn)
        {
            const int Along=Turn>1?1:0,Across=Turn==1||Turn==2?1:0;
            FVector Sum=Own;
            for(int Around=1;Around<4;++Around)
            {
                const int NextRun=Run+((Around&1)!=0?Along*2-1:0),NextBand=Band+((Around&2)!=0?Across*2-1:0);
                if(NextRun<0||NextBand<0||NextRun>=Sheet.Runs||NextBand>=Sheet.Bands)continue;
                const FVector& Other=Leans[NextBand*Sheet.Runs+NextRun];
                if((Other|Own)>.84)Sum+=Other;
            }
            Corner[Turn]=Put(Scene,Sheet.At(Run+Along,Band+Across),Sum.GetSafeNormal(),Tint(Run,Band,Along,Across));
        }
        Scene.Out.Tri(Corner[0],Corner[2],Corner[1]);Scene.Out.Tri(Corner[0],Corner[3],Corner[2]);
    }
}

// Deep, body, warm, pale and thread: five dyes to each family of beds.
constexpr uint32 Families[4][5]={
    {0x6B2022,0xB8402A,0xDC6A32,0xF7CD95,0x8C2A28},
    {0x7A2B1F,0xDB7A2C,0xF0A045,0xFCE5B8,0xB04524},
    {0x5E2030,0xC45A48,0xE18765,0xFAD6B4,0x92364A},
    {0x48192A,0x96323A,0xC04E37,0xEFB680,0x64203A}};

// One cut across a sweep: buried root, a long ribbed back, crest, lip, throat, buried root.
constexpr int Beds=11;
constexpr double BedReach[Beds]={-1.14,-.97,-.74,-.60,-.35,-.21,.08,.36,.56,.41,.58};
constexpr double BedLift[Beds]={0.,.02,.42,.31,.76,.63,1.,.95,.74,.28,0.};
constexpr int BedDye[3][Beds-1]={{0,1,4,2,3,1,2,3,0,4},{0,2,3,1,4,2,1,2,0,4},{4,1,3,1,0,2,3,1,0,0}};
constexpr int FarBeds[5]={0,2,6,8,10},FarBands[4]={1,5,6,8};
constexpr double FarStops[5]={0.,.09,.36,.70,1.};

struct FSweep
{
    FVector2D Track[4];     // cubic path over the wall, cm
    double Half,Rise;       // half breadth and crest, cm
    double Side;            // the hand of travel that is undercut, 1 right and -1 left
    double Blunt;           // share of the length in which the nose climbs out
    double Fault,Slip;      // where a joint crosses the beds, and how far it has let go, cm
    double Drift,Phase;     // how obliquely the beds cross their own body, and where ripples start
    int Family,Dyes,Runs;
};

FVector Bed(const FSweep& Sweep,double U,int Cut)
{
    const double W=1.-U;
    const FVector2D Spine=Sweep.Track[0]*(W*W*W)+Sweep.Track[1]*(3.*W*W*U)
                         +Sweep.Track[2]*(3.*W*U*U)+Sweep.Track[3]*(U*U*U);
    const FVector2D Way=((Sweep.Track[1]-Sweep.Track[0])*(W*W)+(Sweep.Track[2]-Sweep.Track[1])*(2.*W*U)
                        +(Sweep.Track[3]-Sweep.Track[2])*(U*U)).GetSafeNormal();
    const double Body=Ramp(0.,Sweep.Blunt,U)*Ramp(0.,.28,W);
    const double Past=Ramp(Sweep.Fault-.004,Sweep.Fault+.004,U)*Sweep.Slip;
    const double Chip=(Cut==7||Cut==8)?FMath::Sin(U*47.+Sweep.Phase*3.+Cut):0.;
    const double Reach=BedReach[Cut]+Sweep.Drift*(U-.5)*(1.-BedReach[Cut]*BedReach[Cut]);
    const double Broad=Sweep.Half*(.40+.60*Ramp(0.,.55,W))*(.5+.5*Ramp(0.,Sweep.Blunt*1.2,U))
                      *(1.+.10*FMath::Sin(U*14.7+Sweep.Phase+(Reach<0.?0.:2.4)));
    const double Shift=Sweep.Side*((Reach+Chip*.045)*Broad-Past*.7);
    const double Lift=BedLift[Cut]+.055*FMath::Sin(U*11.3+Sweep.Phase+Cut*2.2);
    const double Z=Body*(Sweep.Rise*(.58+.42*Ramp(0.,.6,W))*Lift+Chip*3.-Past)-(1.-Body)*(1.-Body)*66.;
    return FVector(Spine.X+Way.Y*Shift,Spine.Y-Way.X*Shift,Cut>0&&Cut<Beds-1?Z:-86.);
}

void Carve(FScene& Scene,const FSweep& Sweep,FSheet& Sheet)
{
    const int Runs=Scene.Far?4:Sweep.Runs,Bands=Scene.Far?4:Beds-1,Crack=Runs/2;
    double Stops[16];
    for(int Stop=0;Stop<=Runs;++Stop)
    {
        if(Scene.Far)Stops[Stop]=FarStops[Stop];
        else if(Stop<=Crack)Stops[Stop]=(Sweep.Fault-.005)*FMath::Pow(static_cast<double>(Stop)/Crack,1.3);
        else Stops[Stop]=FMath::Lerp(Sweep.Fault+.005,1.,static_cast<double>(Stop-Crack-1)/(Runs-Crack-1));
    }
    // A left handed sweep is the same cut read from its other end, which keeps the winding.
    const auto Turned=[&Sweep](int Place,int Last){return Sweep.Side>0.?Place:Last-Place;};
    Sheet.Size(Runs,Bands);
    for(int Line=0;Line<=Bands;++Line)for(int Stop=0;Stop<=Runs;++Stop)
        Sheet.At(Stop,Line)=Bed(Sweep,Stops[Stop],Scene.Far?FarBeds[Turned(Line,Bands)]:Turned(Line,Bands));
    FLinearColor Dyes[5];
    for(int Pot=0;Pot<5;++Pot)Dyes[Pot]=Reef::Dye(Families[Sweep.Family][Pot],0.f);
    Skin(Scene,Sheet,[&](int Run,int Band,int Along,int Across)
    {
        const int Place=Turned(Band,Bands-1);
        const int Cut=Scene.Far?FarBands[Place]:Place;
        const int Line=Cut+((Sweep.Side>0.)==(Across==1)?1:0);
        const double Swirl=.5+.5*FMath::Sin(Stops[Run+Along]*9.4+Cut*2.3+Sweep.Phase*2.);
        const int Own=BedDye[Sweep.Dyes][Cut];
        FLinearColor Color=Blend(Dyes[Own],Dyes[Own==2?1:2],Cut>7?0.:.46*Swirl);
        // Ridges are rubbed pale, grooves keep their dirt, and the throat keeps the dark.
        if(Cut<8)Color=(Line==7||Line%2==0)?Blend(Color,Dyes[3],.24):Color*.80f;
        else Color=Color*(Line==8?.94f:.55f);
        if(!Scene.Far&&Run==Crack)Color=Color*.55f;
        // Varnish spills over the lip here and there, and shines where it does.
        const double Spill=(Cut==6||Cut==7)?Ramp(.30,.95,FMath::Sin(Stops[Run+Along]*37.+Sweep.Phase)):0.;
        const double Stain=Spill*(Line==6?.22:.78);
        return Reef::FPaint(Blend(Color,Reef::Dye(0x35192B,0.f),Stain),static_cast<float>(.80-.44*Stain));
    });
}

// A spalled plate. Along crossed with Across looks out of the wall. The sign of Hinge names the
// end of Across still held by the wall, and its size drives that end deeper into the stone.
void Plate(FScene& Scene,const FVector& At,const FVector& Along,const FVector& Across,double Thick,
           double Depth,double Hinge,int Sides,int Family,uint32 Seed,bool Plain)
{
    const FVector Front=(Along^Across).GetSafeNormal();
    FVector Back[6],Edge[6],Brow[6];
    for(int Side=0;Side<Sides;++Side)
    {
        const double Angle=FullTurn*(Side+.28*Swing(Seed,Side))/Sides;
        const double Reach=.86+.26*Dice(Seed,Side+10);
        const double Climb=FMath::Cos(Angle)*Reach,Spread=FMath::Sin(Angle)*Reach;
        const double Held=(Spread>0.)==(Hinge>0.)?FMath::Abs(Hinge):1.;
        const FVector Arm=Along*Climb+Across*(Spread*Held*(1.-.34*Climb));
        Edge[Side]=At+Arm+Front*(Thick*.22*Swing(Seed,Side+20));
        Back[Side]=At+Arm*.90-Front*Depth;
        Brow[Side]=At+Arm*(.68+.14*Dice(Seed,Side+30))+Front*(Thick*(.40+.20*Dice(Seed,Side+40)));
    }
    const auto Dyed=[Family](int Pot,float Shade,float Rough) {return Reef::FPaint(Reef::Dye(Families[Family][Pot],0.f)*Shade,Rough);};
    const Reef::FPaint Dark=Dyed(0,.55f,.88f),Wall=Dyed(4,1.f,.82f),Warm=Dyed(2,1.f,.78f),Pale=Dyed(3,1.f,.62f);
    const Reef::FPaint Grain[3]={Dyed(1,1.f,.8f),Dyed(2,1.f,.8f),Dyed(1,.76f,.8f)};
    const FVector* Rim=Plain?Edge:Brow;
    for(int Side=0;Side<Sides;++Side)
    {
        const int Next=(Side+1)%Sides;
        Panel(Scene,Back[Side],Back[Next],Edge[Next],Edge[Side],Dark,Plain?Warm:Wall);
        if(!Plain)Panel(Scene,Edge[Side],Edge[Next],Brow[Next],Brow[Side],Warm,Pale);
        if(Side<2)continue;
        Facet(Scene,Rim[0],Rim[Side-1],Rim[Side],Grain[0],Grain[(Side-1)%3],Grain[Side%3]);
        if(!Plain&&FMath::Abs(Hinge)>1.)Facet(Scene,Back[0],Back[Side],Back[Side-1],Dark,Dark,Dark);
    }
}

// The hollow behind a lip: pleats of stone, each one stained as far down as its water ran. It
// leans back into the wall as it climbs, so that the lip above it keeps a deep shadow.
constexpr double Heights[6]={0.,.12,.34,.58,.82,1.},FarHeights[3]={0.,.58,1.};
constexpr int FarPleats[4]={0,3,7,10};
void Drape(FScene& Scene,const FVector2D& Foot,double Wide,double Tall,double Rise,uint32 Seed)
{
    const int Runs=Scene.Far?2:5,Bands=Scene.Far?3:10;
    const double Sway=Swing(Seed,0);
    FSheet Sheet;Sheet.Size(Runs,Bands);
    for(int Line=0;Line<=Bands;++Line)for(int Stop=0;Stop<=Runs;++Stop)
    {
        const int Pleat=Scene.Far?FarPleats[Line]:Line;
        const double V=Scene.Far?FarHeights[Stop]:Heights[Stop];
        const bool Rim=Pleat==0||Pleat==10;
        const double Aside=Pleat*.2-1.+(Rim?0.:.07*Swing(Seed,Pleat));
        const double Open=.55+.45*FMath::Sin(FullTurn*(.06+.36*V));
        const double Pipe=((Pleat&1)!=0?6.5:-5.)*(.7+.6*Dice(Seed,Pleat+20))*Ramp(.02,.5,V)*FMath::Min(1.,Wide*.012);
        const double Z=Rise*(1.-.45*Aside*Aside)*Ramp(-.35,.6,V)*(1.-.58*Ramp(.5,1.,V))+Pipe;
        Sheet.At(Stop,Line)=FVector(Foot.X+Wide*(Aside*Open+Sway*.30*FMath::Sin(V*3.4)),
            Foot.Y+Tall*(V*(1.-.22*Aside*Aside)+.09*Swing(Seed,Pleat+40)*(1.-V)),Rim||Stop==0||Stop==Runs?-62.:Z);
    }
    Skin(Scene,Sheet,[&](int Run,int Band,int Along,int Across)
    {
        const int Pleat=Scene.Far?FarPleats[Band]:Band;
        const double V=Scene.Far?FarHeights[Run+Along]:Heights[Run+Along];
        const double Kind=Dice(Seed,Pleat+60),End=.02+.62*Dice(Seed,Pleat+80);
        const double Stain=Ramp(End,End+.34,V)*(Kind<.72?.94:.80);
        const FLinearColor Bare=Reef::Dye(Kind<.4?0xC9562E:0xE58B45,0.f)*(((Pleat+Across)&1)!=0?1.08f:.74f);
        const FLinearColor Wash=Reef::Dye(Kind<.42?0x2A1828:(Kind<.72?0x55222F:0xF7DDB2),0.f);
        return Reef::FPaint(Blend(Bare,Wash,Stain)*static_cast<float>(1.-.32*Ramp(.5,.95,V)),static_cast<float>(.82-.46*Stain));
    });
}

// Salt weathering. Cells share their rims, so the walls between them come to a knife edge.
struct FComb {FVector2D Centre;double Cell,Turn,Rise;uint32 Seed;};
constexpr int HexCore[7][2]={{0,0},{1,0},{0,1},{-1,1},{-1,0},{0,-1},{1,-1}};
constexpr int HexOuter[12][2]={{2,0},{1,1},{0,2},{-1,2},{-2,2},{-2,1},{-2,0},{-1,-1},{0,-2},{1,-2},{2,-2},{2,-1}};
constexpr int HexRim[6][2]={{1,1},{0,2},{-1,1},{-1,-1},{0,-2},{1,-1}};
constexpr int HexNext[6][2]={{0,1},{-1,1},{-1,0},{0,-1},{1,-1},{1,0}};
constexpr int FarRim[6][2]={{3,1},{1,5},{-2,4},{-3,-1},{-1,-5},{2,-4}};
FVector Knot(const FComb& Comb,int Column,int Row)
{
    const int Slot=(Column+40)*97+Row+40;
    const double X=(.866*Column+.24*Swing(Comb.Seed,Slot))*Comb.Cell*1.16;
    const double Y=(.5*Row+.24*Swing(Comb.Seed,Slot+7919))*Comb.Cell*.88+X*X*.0022;
    const double S=FMath::Sin(Comb.Turn),C=FMath::Cos(Comb.Turn);
    const double Away=(X*X+Y*Y)/(Comb.Cell*Comb.Cell*9.);
    return FVector(Comb.Centre.X+X*C-Y*S,Comb.Centre.Y+X*S+Y*C,
                   Comb.Rise*FMath::Max(.22,1.-.80*Away)+4.*Swing(Comb.Seed,Slot+15101));
}
void Hive(FScene& Scene,const FComb& Comb)
{
    const Reef::FPaint Lip(0xF6C488,.6f),Wall(0xCB5A31,.8f),Pit(0x6A2022,.85f),Night(0x35121F,.9f);
    const FVector Heart(Comb.Centre.X,Comb.Centre.Y,0.);
    const auto Skirt=[&Heart](const FVector& Top) {return FVector(Heart.X*-.18+Top.X*1.18,Heart.Y*-.18+Top.Y*1.18,-64.);};
    // Seven cells and three strays. From a distance the whole nest closes over into one.
    const int First=static_cast<int>(Dice(Comb.Seed,3)*11.99);
    const auto Cell=[First](int Place) {return Place<7?HexCore[Place]:HexOuter[(First+(Place==9?6:Place-7))%12];};
    const auto Taken=[&Cell](int Q,int R)
    {
        for(int Place=0;Place<10;++Place)if(Cell(Place)[0]==Q&&Cell(Place)[1]==R)return true;
        return false;
    };
    for(int Place=0;Place<(Scene.Far?1:10);++Place)
    {
        const int Q=Cell(Place)[0],R=Cell(Place)[1],Own=(Q+8)*17+R+508;
        FVector Rim[6],Sill[6],Middle=FVector::ZeroVector;
        for(int Side=0;Side<6;++Side)
        {
            Rim[Side]=Scene.Far?Knot(Comb,FarRim[Side][0],FarRim[Side][1])
                               :Knot(Comb,2*Q+R+HexRim[Side][0],3*R+HexRim[Side][1]);
            Middle+=Rim[Side]/6.;
        }
        // The sill slides uphill: a sharp brow above each pocket and a ramp of light below.
        const FVector Sink=Scene.Sky*(Comb.Cell*.11)-FVector(0.,0.,FMath::Min(9.+15.*Dice(Comb.Seed,Own),Middle.Z*.66));
        for(int Side=0;Side<6;++Side)
            Sill[Side]=FMath::Lerp(Rim[Side],Middle,.28+.12*Dice(Comb.Seed,Own*6+Side))+Sink;
        for(int Side=0;Side<6;++Side)
        {
            const int Next=(Side+1)%6;
            if(Scene.Far)Facet(Scene,Middle+FVector(0.,0.,20.),Rim[Side],Rim[Next],Pit,Wall,Wall);
            else Panel(Scene,Rim[Side],Rim[Next],Sill[Next],Sill[Side],Side%2==0?Lip:Wall,Pit);
            if(!Scene.Far&&Side>1)Facet(Scene,Sill[0],Sill[Side-1],Sill[Side],Night,Pit,Night);
            if(Scene.Far||!Taken(Q+HexNext[Side][0],R+HexNext[Side][1]))
                Panel(Scene,Rim[Next],Rim[Side],Skirt(Rim[Side]),Skirt(Rim[Next]),Wall,Pit);
        }
    }
}

// A seam of pale mineral, left standing where the softer sand has gone from around it.
void Seam(FScene& Scene,const FSheet& Sheet,double Run,double Band,double Reach,uint32 Seed)
{
    constexpr int Steps=12;
    FVector Lean[Steps+1],Core[Steps+1],Port[Steps+1],Starboard[Steps+1];
    const FVector Fore=Sheet.Rest(Run+.5,Band,Lean[0])-Sheet.Rest(Run-.5,Band,Lean[0]);
    const FVector Beam=Sheet.Rest(Run,Band+.5,Lean[0])-Sheet.Rest(Run,Band-.5,Lean[0]);
    const double PerRun=FMath::Max(12.,Fore.Size()),PerBand=FMath::Max(12.,Beam.Size());
    const double Spin=Dice(Seed,0)<.5?-1.:1.,Start=FullTurn*Dice(Seed,1);
    for(int Step=0;Step<=Steps;++Step)
    {
        const double Share=static_cast<double>(Step)/Steps;
        const double Angle=Start+Spin*FullTurn*1.35*FMath::Pow(Share,.7);
        const double Wind=Reach*(.10+1.05*Share*Share+.35*Share);
        Core[Step]=Sheet.Rest(Run+FMath::Cos(Angle)*Wind*1.3/PerRun,Band+FMath::Sin(Angle)*Wind*.54/PerBand,Lean[Step]);
    }
    const Reef::FPaint Milk(0xFFF1D6,.38f),Blush(0xF4BD93,.46f);
    for(int Step=0;Step<=Steps;++Step)
    {
        const int Last=FMath::Max(Step-1,0);
        const FVector Way=Core[FMath::Min(Step+1,Steps)]-Core[Last];
        const FVector Side=(Way^Lean[Step]).GetSafeNormal()*(1.1+4.*FMath::Sin(FullTurn*.5*Step/Steps));
        Port[Step]=Core[Step]-Side-Lean[Step]*2.4;
        Starboard[Step]=Core[Step]+Side-Lean[Step]*2.4;
        Core[Step]+=Lean[Step]*3.3;
        if(Step==0)continue;
        Panel(Scene,Port[Last],Core[Last],Core[Step],Port[Step],Milk,Step%3==1?Blush:Milk);
        Panel(Scene,Core[Last],Starboard[Last],Starboard[Step],Core[Step],Step%3==2?Blush:Milk,Milk);
    }
}

// Three sided and closed, so a leaf or a stem is never seen through.
void Spike(FScene& Scene,const FVector& Root,const FVector& Tip,const FVector& Half,const FVector& Keel,
           const Reef::FPaint& Low,const Reef::FPaint& High)
{
    Facet(Scene,Root+Half,Root+Keel,Tip,Low,Low,High);
    Facet(Scene,Root+Keel,Root-Half,Tip,Low,Low,High);
    Facet(Scene,Root-Half,Root+Half,Tip,Low,Low,High);
}
// A pinch of drought green in a seam, and the loudest colour on the whole wall.
constexpr uint32 Petals[3][3]={{0xFFC531,0xD3156E,0xFF4F9E},{0xFFE46B,0x6B35D8,0xAE7BFF},{0xFF7A2E,0xF2418A,0xFFE9F1}};
void Bloom(FScene& Scene,const FVector& Root,const FVector& Normal,double Size,uint32 Seed)
{
    const uint32* Petal=Petals[static_cast<int>(Dice(Seed,0)*2.99)];
    const Reef::FPaint Heart(Petal[0],.5f,0.f,.16f),Fold(Petal[1],.5f,0.f,.10f),Tongue(Petal[2],.42f,0.f,.18f);
    const Reef::FPaint Leaf(0x4F8A63,.6f),Frost(0xB9D8A0,.55f),Sepal(0x5B2B45,.7f);
    FScene Fresh=Scene;Fresh.Dust=0.;
    const FVector Grow=(Normal*.75+Scene.Sky*.65).GetSafeNormal();
    // A unit arm that has swung by Angle about a unit axis.
    const auto Arm=[](const FVector& About,double Angle)
    {
        const FVector Side=(FVector(1.,0.,0.)-About*About.X).GetSafeNormal();
        return Side*FMath::Cos(Angle)+(About^Side)*FMath::Sin(Angle);
    };
    const double Start=FullTurn*Dice(Seed,1);
    for(int Blade=0;Blade<5;++Blade)
    {
        const FVector Way=Arm(Grow,Start+FullTurn*(Blade+.3*Swing(Seed,Blade+4))/5.);
        const FVector Tip=Root+(Way+Grow*.62)*(Size*(.62+.36*Dice(Seed,Blade+10)));
        Spike(Fresh,Root-Grow*(Size*.12),Tip,(Grow^Way)*(Size*.13),(Grow*.24-Way*.05)*Size,Leaf,Frost);
    }
    for(int Flower=0;Flower<2;++Flower)
    {
        const double Wide=Size*(Flower==0?.44:.33);
        const FVector Way=Arm(Grow,Start+FullTurn*(.13+Flower*.46)),Axis=(Grow*.7+Normal*.6+Way*.35).GetSafeNormal();
        const FVector Centre=Root+(Grow*(Flower==0?.92:.66)+Way*.38)*Size,Calyx=Centre-Axis*(Wide*.55);
        Spike(Fresh,Root-Grow*(Size*.1),Calyx,(Grow^Way)*(Size*.035),(Grow*.02-Way*.05)*Size,Leaf,Leaf);
        const auto Lobe=[&](double Share,double Reach,double Lift) {return Centre+(Arm(Axis,FullTurn*(Share+.15*Flower)/5.)*Reach+Axis*Lift)*Wide;};
        for(int Turn=0;Turn<5;++Turn)
        {
            const FVector Tip=Lobe(Turn+.5,1.,.22);
            Facet(Fresh,Centre,Lobe(Turn,.46,.10),Tip,Heart,Fold,Tongue);
            Facet(Fresh,Centre,Tip,Lobe(Turn+1.,.46,.10),Heart,Tongue,Fold);
            Facet(Fresh,Calyx,Lobe(Turn+1.5,1.,.22),Tip,Sepal,Fold,Fold);
        }
    }
}

// Five compositions, each mirrored by the seed: a wave breaking over a stained hollow, a blind
// arch that has lost its right foot, a keel with two folded wings, shutters stepping down between
// long swells, and two fins leaning over a narrows. A stroke is a path in shares of width and
// height, half breadth in shares of the span, crest in cm and undercut hand. The largest leads.
struct FStroke {double At[8],Half,Rise,Side;};
constexpr FStroke Strokes[5][3]={
    {{{-.46,-.52,-.36,.10,.02,-.10,.32,.54},.20,52.,1.},{{-.10,-.51,.14,-.38,.34,-.36,.49,.08},.13,38.,1.},{{-.49,-.02,-.40,.26,-.24,.22,-.06,.54},.12,34.,1.}},
    {{{-.38,-.54,-.52,.42,.30,.72,.36,-.20},.15,53.,1.},{{-.36,-.35,.08,-.49,.22,-.34,.50,-.48},.11,37.,1.},{{.43,-.38,.50,.02,.36,.22,.44,.54},.11,34.,1.}},
    {{{.16,-.54,-.20,-.16,.20,.16,-.08,.55},.17,55.,1.},{{-.49,-.48,-.36,-.04,-.28,.32,-.02,.36},.14,40.,1.},{{.10,-.38,.34,-.30,.30,.06,.47,.42},.13,36.,1.}},
    {{{-.50,-.20,-.16,-.52,.10,-.06,.50,-.36},.16,46.,1.},{{-.49,.22,-.20,.50,.04,.26,.28,.54},.12,40.,1.},{{.30,-.24,.46,.02,.34,.22,.47,.53},.12,37.,1.}},
    {{{-.16,-.54,-.40,-.12,-.02,.14,-.28,.55},.16,54.,1.},{{.30,-.51,.08,-.10,.44,.10,.16,.54},.15,48.,-1.},{{-.48,-.49,-.36,-.26,-.49,.10,-.38,.40},.10,31.,-1.}}};
// The hollow, the honeycomb and the shutters. Turn is in radians, but a hollow keeps height there.
struct FSpot {double X,Y,Size,Turn;};
constexpr FSpot Dressing[5][3]={
    {{.17,-.30,.15,.44},{.03,.36,.036,.5},{.38,.24,.12,.42}},{{-.02,-.34,.19,.62},{-.38,.36,.034,-.4},{.27,-.17,.11,.62}},
    {{.24,.02,.14,.42},{-.21,-.32,.037,.8},{-.33,.35,.12,-.55}},{{-.28,-.17,.14,.48},{.19,.21,.034,-.3},{-.10,.07,.17,.60}},
    {{.01,-.38,.11,.70},{.39,.25,.034,1.1},{.40,-.22,.12,.40}}};
constexpr int Mains[3][2]={{3,0},{0,2},{1,2}};      // iron low on the wall, saffron near the sky

void Raise(FScene& Scene,const FRockFace& Face)
{
    const uint32 Seed=Face.Seed^0x5AFF0D1Cu;
    const int Plan=FMath::Min(4,static_cast<int>(Dice(Seed,1)*5.));
    const double Hand=Dice(Seed,2)<.5?-1.:1.;
    const double Span=FMath::Min(.9*FMath::Sqrt(Face.Width*Face.Height),1.25*FMath::Min(Face.Width,Face.Height));
    const auto Spot=[&](double X,double Y,int Slot) {return FVector2D(Hand*Face.Width*(X+.03*Swing(Seed,Slot)),Face.Height*(Y+.03*Swing(Seed,Slot+1)));};
    const int Main=Mains[FMath::Clamp(static_cast<int>(Face.Level*3.),0,2)][Dice(Seed,3)<.5?0:1];
    FSweep Sweeps[3];FSheet Sheets[3];
    for(int Which=0;Which<3;++Which)
    {
        const FStroke& Stroke=Strokes[Plan][Which];
        FSweep& Sweep=Sweeps[Which];
        const int Slot=100+Which*20;
        for(int Knee=0;Knee<8;Knee+=2)Sweep.Track[Knee/2]=Spot(Stroke.At[Knee],Stroke.At[Knee+1],Slot+Knee);
        Sweep.Half=Span*Stroke.Half*(.92+.16*Dice(Seed,Slot+8));Sweep.Rise=Stroke.Rise*(.94+.12*Dice(Seed,Slot+9));
        Sweep.Side=Stroke.Side*Hand;Sweep.Phase=FullTurn*Dice(Seed,Slot+15);
        Sweep.Blunt=.07+.06*Dice(Seed,Slot+10);Sweep.Fault=.5+.07*Swing(Seed,Slot+11);Sweep.Slip=7.+6.*Dice(Seed,Slot+12);
        Sweep.Drift=(Dice(Seed,Slot+13)<.5?-1.:1.)*(.22+.22*Dice(Seed,Slot+14));
        Sweep.Family=(Main+(Which==2?3:Which))%4;Sweep.Dyes=(Main+Which+static_cast<int>(Seed&1u))%3;
        Sweep.Runs=Which==0?11:10-Which;
        Carve(Scene,Sweep,Sheets[Which]);
    }
    const FSpot &Hollow=Dressing[Plan][0],&Nest=Dressing[Plan][1],&Rack=Dressing[Plan][2];
    Drape(Scene,Spot(Hollow.X,Hollow.Y,20),Span*Hollow.Size,Face.Height*Hollow.Turn,Plan%3==1?26.:34.,Seed+11u);
    Hive(Scene,FComb{Spot(Nest.X,Nest.Y,24),Span*Nest.Size*(1.12-.22*Face.Level),Hand*Nest.Turn,42.,Seed+23u});
    // Shutters: each hinge is buried and each free edge hangs clear of the wall behind it.
    for(int Leaf=0;Leaf<(Plan==3?4:3);++Leaf)
    {
        const double Turn=Hand*(Rack.Turn+.16*Swing(Seed,Leaf+30)),Long=Span*Rack.Size*(1.-.13*Leaf)*(.9+.2*Dice(Seed,Leaf+34));
        const double S=FMath::Sin(Turn),C=FMath::Cos(Turn),Broad=Long*.36,Lift=Turn<0.?1.:-1.;
        const double Hang=FMath::Clamp(Broad*.62,17.,37.);
        const FVector2D Foot=Spot(Rack.X,Rack.Y,40)+FVector2D(-Lift*C+S*.5,Lift*S+C*.5)*(Broad*1.35*(Leaf-1.));
        Plate(Scene,FVector(Foot.X,Foot.Y,11.),FVector(S,C,.08)*Long,FVector(-C*.78*Broad,S*.78*Broad,Lift*Hang),
              15.+4.*Dice(Seed,Leaf+38),14.,-2.1*Lift,6,(Main+Leaf)%3,Seed+static_cast<uint32>(Leaf)*7u+41u,Scene.Far);
    }
    // The foot of the wall collects what fell. The crest is broken into teeth against the sky.
    const bool Crest=Face.Level>=.5;
    for(int Block=0;Block<(Scene.Far?2:3);++Block)
    {
        const double X=(Block-1.)*.29+.09*Swing(Seed,Block+50),Turn=(Crest?.30:1.4)*Swing(Seed,Block+54);
        const double Long=Span*(Crest?.085:.052)*(.8+.5*Dice(Seed,Block+58)),S=FMath::Sin(Turn),C=FMath::Cos(Turn);
        Plate(Scene,FVector(X*Face.Width,Face.Height*(Crest?.43:-.44),Crest?20.:14.),FVector(S,C,Crest?.18:-.10)*Long,
              FVector(-C,S,.35*Swing(Seed,Block+62))*(Long*(Crest?.40:.74)),30.,78.,1.,5,(Main+Block+1)%4,
              Seed+static_cast<uint32>(Block)*5u+71u,Scene.Far);
    }
    if(Scene.Far)return;
    // Chipped plates ride the great lip in loose clusters, with gaps where they have dropped.
    FVector Normal;
    const FSweep& Great=Sweeps[0];const FSheet& Back=Sheets[0];
    const auto Across=[](const FSweep& Sweep,double Cut){return Sweep.Side>0.?Cut:Beds-1-Cut;};
    for(int Chip=0;Chip<6;++Chip)
    {
        const double Run=1.7+Chip*1.25+.42*Swing(Seed,Chip+80);
        const FVector Rim=Back.Rest(Run,Across(Great,7.5),Normal),Cap=Normal;
        const FVector Away=(Rim-Back.Rest(Run,Across(Great,6.4),Normal)).GetSafeNormal();
        const FVector Way=(Back.Rest(Run+.25,Across(Great,7.5),Normal)-Back.Rest(Run-.25,Across(Great,7.5),Normal)).GetSafeNormal();
        const double Long=Great.Half*(.11+.08*Dice(Seed,Chip+86)),Broad=Great.Half*(.07+.07*Dice(Seed,Chip+92));
        Plate(Scene,Rim+Away*4.+Cap*5.5,Away*Long,Way*(Great.Side*Broad),9.,13.,1.,5,(Main+1)%4,
              Seed+static_cast<uint32>(Chip)*3u+101u,true);
    }
    for(int Which=0;Which<2;++Which)
        Seam(Scene,Sheets[Which],Which==0?3.2+Dice(Seed,60):6.3,Across(Sweeps[Which],5.9),Span*(Which==0?.050:.038),
             Seed+static_cast<uint32>(Which)+131u);
    for(int Tuft=0;Tuft<(Crest||Plan==3?3:4);++Tuft)
    {
        const int Which=Tuft%3;
        const double Run=Tuft==3?2.4:Sweeps[Which].Runs*.5+1.2*Swing(Seed,Tuft+70);
        const FVector Root=Sheets[Which].Rest(Run,Across(Sweeps[Which],Tuft==0?5.05:3.05),Normal);
        Bloom(Scene,Root,Normal,17.+8.*Dice(Seed,Tuft+74),Seed+static_cast<uint32>(Tuft)*13u+151u);
    }
}
}

void ShoalArt::DuneFace(Reef::FReefMesh& Out,const FRockFace& Face)
{
    const double Lean=FMath::DegreesToRadians(Face.Slope);
    DuneRock::FScene Scene{Out,FVector(0.,FMath::Sin(Lean),FMath::Cos(Lean)),Face.Altitude,.36-.14*Face.Level,Face.Far};
    const int First=Out.P.Num();
    DuneRock::Raise(Scene,Face);
    // Nothing leaves its plot. Whatever strays is eased back inside it, never flattened against it.
    for(int Vertex=First;Vertex<Out.P.Num();++Vertex)
    {
        FVector& At=Out.P[Vertex];
        At.X=DuneRock::Soft(At.X,Face.Width*.555);
        At.Y=DuneRock::Soft(At.Y,Face.Height*.555);
        At.Z=DuneRock::Soft(At.Z,At.Z>0.?80.:176.);
    }
}
