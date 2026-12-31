#include "NightRockFace.h"

/**
 * Blossom Wood. A river rolled this indigo slate into folds, opened seams of iron ochre and left
 * lime behind in cream ribbons. The water is gone. Cherry roots follow its channels now, and azalea
 * holds the few ledges that kept their soil. One large fold, two that answer it and two loose stones
 * make an outcrop. The distant pass draws a subset of the same points, so the outline holds.
 */
namespace ShoalArt::BloomRock
{
using V=Reef::V;
using Tint=Reef::C;

constexpr double Circle=6.283185307179586;
constexpr int Stops=11,Courses=14;  // places across and up a fold, the outermost always buried

struct FStop{double Across,Front;};
struct FPickList{int Count;int At[Courses];};
struct FStroke{double X[4],Y[4],Girth,Lift;};
struct FSeat{int Fold;double Climb,Slot,Size;};
struct FPerch{V At;double Half,Deep,Climb,Slot;uint32 Key;int Fold;};

// Across is a share of the half width and Front a share of the lift. A fold melts from one section
// into another on its way up. Stops 3-4 and 7-8 stay close in all of them and carry the ribbons.
constexpr FStop Sections[3][Stops]={
    // a breaking wave, then twin falls beside a carved throat, then a thin blade above a long apron
    {{-1.,0.},{-.87,.16},{-.66,.26},{-.43,.35},{-.36,.47},{-.10,.56},{.17,.80},{.40,1.},{.47,.91},{.80,.62},{1.,0.}},
    {{-1.,0.},{-.86,.58},{-.63,.96},{-.39,.77},{-.32,.87},{-.10,.24},{.15,.15},{.41,.54},{.48,.68},{.81,.74},{1.,0.}},
    {{-1.,0.},{-.90,.66},{-.70,1.},{-.47,.71},{-.40,.81},{-.13,.44},{.15,.34},{.42,.27},{.49,.39},{.83,.24},{1.,0.}}};
// Slate, Ochre, Cream and the Dark flanks, one letter for the band after each stop.
constexpr char BandSets[3][Stops]={"DSOCSSSCSD","DSSCOSSCOD","DOSCSSOCSD"};
// Courses and stops for a large fold, a partner and a loose stone, close first and then distant.
constexpr FPickList RowSets[3][2]={
    {{14,{0,1,2,3,4,5,6,7,8,9,10,11,12,13}},{6,{0,1,4,8,12,13}}},
    {{10,{0,1,2,4,5,7,8,9,12,13}},{5,{0,1,7,12,13}}},
    {{7,{0,1,3,5,8,12,13}},{4,{0,1,12,13}}}};
constexpr FPickList SlotSets[3][2]={
    {{11,{0,1,2,3,4,5,6,7,8,9,10}},{7,{0,2,6,7,8,9,10}}},
    {{9,{0,2,3,4,6,7,8,9,10}},{5,{0,2,6,9,10}}},
    {{7,{0,2,3,4,6,9,10}},{4,{0,2,9,10}}}};
// Five compositions as brush strokes, foot to head, in shares of the half width and height.
constexpr FStroke Strokes[5][3]={
    {{{-.30,2.10,-2.10,.35},{-1.,-.42,.28,1.},.165,50.},  // the long S, its shoulder and its shadow
     {{.90,.55,1.15,.72},{-.95,-.55,-.05,.42},.115,38.},
     {{-.72,-1.10,-.85,-1.},{-.50,-.10,.30,.80},.105,42.}},
    {{{.30,-1.50,-1.30,.20},{-1.,-.50,.50,1.},.150,51.},  // parted water around an island
     {{.40,1.20,1.10,.35},{-.85,-.40,.35,.90},.120,43.},
     {{0.,.35,-.20,.12},{-.50,-.25,.10,.48},.105,33.}},
    {{{-1.,.10,1.55,.45},{-.62,-1.35,-.20,1.},.155,52.},  // a crescent bowl with a lip nested inside
     {{-.80,-.10,.62,.10},{-.12,-.62,-.25,.62},.105,37.},
     {{-.55,-1.15,-.45,-.72},{.02,.35,.60,1.},.100,45.}},
    {{{-.95,-.10,-.35,.85},{-.62,-.60,.55,.85},.150,51.},  // three tongues that lean and never line up
     {{-.15,.55,.35,1.},{-1.,-.95,-.20,.12},.125,41.},
     {{-1.,-.50,-.75,-.15},{.22,.30,.80,1.},.105,39.}},
    {{{.55,-.35,1.35,.40},{-1.,-.35,.25,1.},.195,48.},  // a broad veil beside a needle
     {{-.55,-1.10,-.15,-.70},{-.90,-.25,.15,1.},.085,53.},
     {{-.35,.05,-.35,.02},{-1.,-.72,-.42,-.02},.120,35.}}};
// Ledges sit in the hollows each composition leaves open.
constexpr FSeat Seats[5][3]={
    {{0,.47,8.7,1.},{1,.80,5.0,.86},{0,.80,8.4,.78}},
    {{0,.62,8.7,1.},{2,.78,5.0,.84},{1,.36,1.5,.80}},
    {{0,.31,1.6,1.},{1,.56,1.6,.80},{2,.36,8.6,.84}},
    {{0,.44,1.6,1.},{1,.52,1.6,.88},{2,.56,8.5,.76}},
    {{0,.42,1.5,1.},{1,.62,8.5,.78},{2,.78,4.6,.88}}};

/** Every number has its own address, so both passes read the same one in any order. */
static double Roll(uint32 Key,uint32 Address)
{
    uint32 Mix=Key*0x9E3779B1u+Address*0x85EBCA77u+0x165667B1u;
    Mix^=Mix>>15;Mix*=0x2C1B3C6Du;Mix^=Mix>>12;Mix*=0x297A2D39u;Mix^=Mix>>15;
    return Mix/4294967296.;
}
static double Between(uint32 Key,uint32 Address,double Low,double Top){return Low+(Top-Low)*Roll(Key,Address);}
static int Choose(uint32 Key,uint32 Address,int Count){return FMath::Min(static_cast<int>(Roll(Key,Address)*Count),Count-1);}
static double Soft(double Share){const double Held=FMath::Clamp(Share,0.,1.);return Held*Held*(3.-2.*Held);}
static Tint Ink(uint32 Hex){return Reef::Dye(Hex,0.f);}
static Tint Blend(const Tint& From,const Tint& Into,double Share)
{
    const float Part=static_cast<float>(FMath::Clamp(Share,0.,1.));
    return Tint(From.R+(Into.R-From.R)*Part,From.G+(Into.G-From.G)*Part,From.B+(Into.B-From.B)*Part,0.f);
}
/** Slows toward a limit without reaching it. Order survives, so no triangle collapses. */
static double Ease(double Value,double Limit)
{
    const double Knee=Limit*.92,Room=Limit-Knee,Over=FMath::Abs(Value)-Knee;
    return Over<=0.?Value:(Value<0.?-1.:1.)*(Knee+Room*(1.-FMath::Exp(-Over/Room)));
}

/** The outcrop on the bench: which way is up, what shades what, and the only way to draw. */
struct FBench
{
    Reef::FReefMesh& Mesh;
    const FRockFace& Rock;
    double Level,Gauge,Tilt;
    V Up,Reach;  // against gravity, and level out of the scarp
    FPerch Perch[3];
    int Perches=0;
    FBench(Reef::FReefMesh& Target,const FRockFace& Source):Mesh(Target),Rock(Source),
        Level(FMath::Clamp(Source.Level,0.,1.)),Gauge(FMath::Min(Source.Width,Source.Height*1.1)),
        Tilt(FMath::DegreesToRadians(FMath::Clamp(Source.Slope,40.,89.))),
        Up(0.,FMath::Sin(Tilt),FMath::Cos(Tilt)),Reach(0.,-FMath::Cos(Tilt),FMath::Sin(Tilt)){}
    void Put(const V& Spot,const V& Normal,const Tint& Color,double Rough)
    {
        Mesh.Vertex(V(Ease(Spot.X,Rock.Width*.557),Ease(Spot.Y,Rock.Height*.557),Ease(Spot.Z,Spot.Z>0.?81.:178.)),
            Normal,Reef::FPaint(Color,static_cast<float>(Rough)));
    }
    /** One flat chip facing (B-A)^(D-A). */
    void Chip(const V& A,const V& B,const V& D,const Tint& InkA,const Tint& InkB,const Tint& InkD,double Rough)
    {
        const V Cross=(B-A)^(D-A),Normal=Cross.GetSafeNormal();
        if(Cross.SizeSquared()<.01)return;
        const int First=Mesh.P.Num();
        Put(A,Normal,InkA,Rough);Put(B,Normal,InkB,Rough);Put(D,Normal,InkD,Rough);
        Mesh.Tri(First,First+2,First+1);
    }
    /** Two chips creased along A-D, one ink on A and E and the other on B and D. */
    void Pane(const V& A,const V& B,const V& D,const V& E,const Tint& High,const Tint& Low,double Rough)
    {
        Chip(A,B,D,High,Low,Low,Rough);Chip(A,D,E,High,Low,High,Rough);
    }
    /** Contact shade under the ledges, 1 in the open. */
    double Shelter(const V& Spot) const
    {
        double Light=1.;
        for(int K=0;K<Perches;++K)
        {
            const double Aside=(Spot.X-Perch[K].At.X)/(Perch[K].Half*1.25),Below=(Perch[K].At.Y-Spot.Y)/95.;
            if(Below>0.&&Below<1.&&Aside*Aside<1.)Light*=1.-.5*(1.-Aside*Aside)*(1.-Soft(Below));
        }
        return Light;
    }
    /** Slate, iron or lime first, then the sky, then moss and lichen, then the dark of the seams. */
    Tint Stone(char Band,const V& Spot,const V& Normal,double Climb,double Grain,double Arris) const
    {
        const double Open=Soft((Spot.Z+8.)/52.),Sky=Normal|Up,Take=Band=='C'?.3:1.;  // lime stays clean
        Tint Body=Blend(Blend(Ink(0x34365A),Ink(0x6A6F9B),Open*.62+Grain*.38),Ink(0xAD7040),Soft((Grain-.62)*3.)*.6);
        if(Band=='O')Body=Blend(Ink(0x94552E),Ink(0xDDA35E),Open*.55+Grain*.45);
        if(Band=='C')Body=Blend(Ink(0xD2B888),Ink(0xFAF0D8),Open*.6+Grain*.4);
        if(Band=='D')Body=Blend(Ink(0x25253F),Ink(0x4A4D76),Open);
        Body=Blend(Body,Ink(0xB4BADA),Arris*.42+Soft(Sky*1.2-.1)*.2*Open);
        Body=Blend(Body,Ink(0x1D1C36),Soft(-Sky*1.4)*.55);
        Body=Blend(Body,Ink(0x6C8748),Take*Soft(1.15-Level*1.9-Climb*.7)*Soft(Sky*1.4-.1)*(.25+.45*Grain));
        Body=Blend(Body,Ink(Rock.Altitude>55.?0xCDC58Au:0xA3B78Bu),Take*Soft((Grain-.5)*2.6)*Soft(Sky*2.+.3)*(.12+.3*Level));
        return Blend(Ink(0x17162C),Body,(.3+.7*Open)*Shelter(Spot));
    }
};

/** One sweep of stone along a curved spine, buried on every side. */
struct FFold
{
    uint32 Key=0;
    int Kind=0,Foot=0,Head=0,Dress=0,Tall=0,Broad=0,RowId[Courses]={},SlotId[Stops]={};
    bool Turned=false,Distant=false;
    double Girth=0.,Lift=0.,Depth=0.,Wear=0.,Flare=1.,Crown=1.,Fray=0.,Slant=0.,Bow=0.,Phase=0.;
    double Lip[2]={},Jut[2]={},Step[Courses]={},Lane[Stops]={};
    V Knot[4],Skin[Courses][Stops];

    /** Both edges of a ribbon weather as one, and so do both sides of a lip, so neither can cross. */
    static uint32 Strand(int Id,int Slot)
    {
        return 200u+static_cast<uint32>((Id==5||Id==9?Id-1:Id)*Stops+(Slot==4||Slot==8?Slot-1:Slot));
    }
    /** Courses 4-5 and 8-9 pair up tightly at the two broken lips. */
    double Course(int Id) const
    {
        constexpr double Even[Courses]={0.,.06,.135,.235,0.,0.,.46,.565,0.,0.,.795,.885,.945,1.};
        if(Id==4||Id==5)return Lip[0]+(Id==4?-.007:.007);
        if(Id==8||Id==9)return Lip[1]+(Id==8?-.007:.007);
        return Even[Id]+(Id%13==0?0.:Between(Key,40+static_cast<uint32>(Id),-.01,.01));
    }
    /** Stone swells up to a lip, snaps, then recovers. Each lip runs out toward one side. */
    double Terrace(int Which,double Climb,double Across) const
    {
        const double Past=Climb-Lip[Which],Fade=.35+.65*Soft(.5+(Which==0?.7:-.7)*Across);
        return Jut[Which]*Fade*(Past<0.?Soft(1.+Past/.2):-.65*Soft(1.-Past/.17));
    }
    V Place(int Id,int Slot) const
    {
        const double Climb=Course(Id),Morph=Soft(Climb*1.3-.15);
        const FStop &Base=Sections[Foot][Slot],&Top=Sections[Head][Slot];
        // ribbons drift from side to side on the way up
        const double Even=FMath::Lerp(Base.Across,Top.Across,Morph);
        const double Across=(Turned?-1.:1.)*(Even+(1.-Even*Even)*.15*FMath::Sin(Climb*4.4+Phase));
        // strands give out at different heights, which breaks the foot and the crown
        const uint32 Mark=Strand(Id,Slot),Line=Strand(0,Slot);
        const double Bent=Climb+(Slant*Across+Bow*(Across*Across-.3))*4.*Climb*(1.-Climb);
        const double Time=FMath::Lerp(Fray*.5*Roll(Key,700+Line),1.-Fray*Roll(Key,800+Line),Bent),Left=1.-Time;
        const V Spine=Knot[0]*(Left*Left*Left)+Knot[1]*(3.*Left*Left*Time)+Knot[2]*(3.*Left*Time*Time)+Knot[3]*(Time*Time*Time);
        const V Way=(Knot[1]-Knot[0])*(Left*Left)+(Knot[2]-Knot[1])*(2.*Left*Time)+(Knot[3]-Knot[2])*(Time*Time);
        const double Lean=.72*FMath::Atan2(-Way.X,Way.Y),Pinch=1.+.09*FMath::Sin(Time*9.+Phase*1.7);
        const double Out=Across*Girth*Pinch*FMath::Lerp(Flare,1.,Soft(Time/.42))*FMath::Lerp(1.,Crown,Soft((Time-.52)/.48));
        double Relief=-Depth*Between(Key,Mark,.84,1.);
        if(Slot>0&&Slot<Stops-1)
            Relief=5.+FMath::Lerp(Base.Front,Top.Front,Morph)*Lift*(.87+.13*FMath::Sin(Climb*6.+Phase*2.3))
                +Terrace(0,Climb,Across)+Terrace(1,Climb,Across)+Between(Key,Mark,-.07,.07)*Lift;
        const double Short=FMath::Max(1.-FMath::Min(Climb,1.-Climb)/.135,0.);
        return V(Spine.X+FMath::Cos(Lean)*Out+Between(Key,Mark+200,-.035,.035)*Wear,
            Spine.Y+FMath::Sin(Lean)*Out+Between(Key,Mark+400,-.05,.05)*Wear,
            -Depth+(Relief+Depth)*(1.-Short*Short*Short));
    }
    void Shape()
    {
        const FPickList &Rows=RowSets[Kind][Distant?1:0],&Slots=SlotSets[Kind][Distant?1:0];
        Tall=Rows.Count;Broad=Slots.Count;
        for(int R=0;R<Tall;++R){RowId[R]=Rows.At[R];Step[R]=Course(RowId[R]);}
        for(int K=0;K<Broad;++K)
        {
            SlotId[K]=Slots.At[Turned?Broad-1-K:K];Lane[K]=Turned?Stops-1-SlotId[K]:SlotId[K];
            for(int R=0;R<Tall;++R)Skin[R][K]=Place(RowId[R],SlotId[K]);
        }
    }
    /** The stone exactly as this pass draws it, so roots and lichen always meet it. */
    V Touch(double Climb,double Slot,V& Normal) const
    {
        const double Line=Turned?Stops-1-Slot:Slot;
        int R=0,K=0;
        while(R<Tall-2&&Climb>Step[R+1])++R;
        while(K<Broad-2&&Line>Lane[K+1])++K;
        const double Rise=FMath::Clamp((Climb-Step[R])/(Step[R+1]-Step[R]),0.,1.);
        const double Over=FMath::Clamp((Line-Lane[K])/(Lane[K+1]-Lane[K]),0.,1.);
        const V &A=Skin[R][K],&B=Skin[R][K+1],&D=Skin[R+1][K+1],&E=Skin[R+1][K];
        const V Cross=Over>Rise?(B-A)^(D-A):(D-A)^(E-A);
        Normal=Cross.GetSafeNormal();
        return Over>Rise?A+(B-A)*Over+(D-B)*Rise:A+(E-A)*Rise+(D-E)*Over;
    }
    void Carve(FBench& Bench) const
    {
        for(int R=0;R+1<Tall;++R)for(int K=0;K+1<Broad;++K)
        {
            // a band merged for distance takes the ink of its stone, never of its ribbon
            const int Middle=(SlotId[K]+SlotId[K+1])/2,Merged=FMath::Abs(SlotId[K+1]-SlotId[K])>1?1:0;
            const char Band=BandSets[Dress][Middle==3||Middle==7?Middle+Merged:Middle];
            const int First=Bench.Mesh.P.Num();
            for(int Corner=0;Corner<4;++Corner)
            {
                const int Row=R+(Corner>1?1:0),Col=K+(Corner==1||Corner==2?1:0),Id=RowId[Row],Slot=SlotId[Col];
                const V& Spot=Skin[Row][Col];
                // arrises stay crisp along the ribbons and lips, the throat rolls smoothly
                const bool Round=Slot==5||Slot==6,Cut=Row==0||Row==Tall-1||(!Distant&&(Id==4||Id==5||Id==8||Id==9));
                const V Along=Cut?Skin[R+1][Col]-Skin[R][Col]:Skin[Row+1][Col]-Skin[Row-1][Col];
                const V Over=Round?Skin[Row][Col+1]-Skin[Row][Col-1]:Skin[Row][K+1]-Skin[Row][K];
                const V Normal=(Over^Along).GetSafeNormal();
                const double Grain=.6*Roll(Key,900+Strand(0,Slot))+.4*Roll(Key,Strand(Id,Slot));
                const double Arris=Slot==2||Slot==7?Soft((Spot.Z-Lift*.72)/(Lift*.3)):0.;
                // the old channel still seeps, so it keeps a little shine
                const double Seep=Round?.28*(1.-Soft(Spot.Z/38.)):0.,Rough=(Band=='C'?.36:Band=='O'?.8:.62)-Seep;
                Bench.Put(Spot,Normal,Bench.Stone(Band,Spot,Normal,Step[Row],Grain,Arris),Rough);
            }
            Bench.Mesh.Tri(First,First+2,First+1);Bench.Mesh.Tri(First,First+3,First+2);
        }
    }
};

/** A root's route over one fold, told in climbs and slots so it bends with the stone. */
struct FTrail
{
    double FromClimb,FromSlot,ToClimb,ToSlot,Kink,Twist,Thick;
    FVector2D Follow(double Time) const
    {
        const double Swing=(FMath::Sin(Time*9.4+Twist)+.4*FMath::Sin(Time*15.+Twist*2.))*FMath::Min(6.4*Time*(1.-Time),1.);
        return FVector2D(FMath::Lerp(FromClimb,ToClimb,Time)+.014*Swing,
            FMath::Clamp(FMath::Lerp(FromSlot,ToSlot,Soft(Time))+Kink*Swing,.9,9.1));
    }
    double Radius(double Time) const{return Thick*(1.-.72*Time)*(1.+.14*FMath::Sin(Time*19.+Twist));}
};

/** Knotted cherry wood pressed onto the stone. Its ends dive under, and a fork starts inside its parent. */
static void Vine(FBench& Bench,const FFold& Fold,const FTrail& Trail,int Links,int Sides,bool Fork)
{
    const bool Shell=Sides<3;  // the distant root is only its outer half, so it lies lower
    V Core[12],Crest[12];      // never more than nine links
    for(int K=0;K<=Links;++K)
    {
        const double Time=static_cast<double>(K)/Links,Radius=Trail.Radius(Time);
        const FVector2D Where=Trail.Follow(Time);
        Core[K]=Fold.Touch(Where.X,Where.Y,Crest[K]);
        Crest[K]=(Crest[K]+V(0.,0.,.7)).GetSafeNormal();
        Core[K]+=Crest[K]*FMath::Lerp(-Radius-3.,Shell?0.:Radius*.5,(Fork?1.:Soft(Time*9.))*Soft((1.-Time)*7.));
    }
    const int First=Bench.Mesh.P.Num();
    for(int K=0;K<=Links;++K)
    {
        const double Time=static_cast<double>(K)/Links,Radius=Trail.Radius(Time);
        const V Way=Core[FMath::Min(K+1,Links)]-Core[FMath::Max(K-1,0)];
        const V Side=(Way^Crest[K]).GetSafeNormal(),Top=(Side^Way).GetSafeNormal();
        for(int J=0;J<=Sides;++J)
        {
            const double Angle=(Shell?.5:1.)*Circle*J/Sides+(Shell?0.:Time*2.2),Ridge=Shell||J%Sides%2==0?1.1:.9;
            const V Normal=Side*FMath::Cos(Angle)+Top*FMath::Sin(Angle),Spot=Core[K]+Normal*(Radius*Ridge);
            Tint Bark=Blend(Ink(0x38202A),Ink(0xA36C57),.36+.38*Normal.Z+.3*(Normal|Bench.Up));
            if(K%3==1)Bark=Blend(Bark,Ink(0xD6A98F),.4);  // the pale bands every cherry wears
            Bench.Put(Spot,Normal,Blend(Ink(0x17162C),Bark,.45+.55*Bench.Shelter(Spot)),.78);
        }
    }
    for(int K=0;K<Links;++K)for(int J=0;J<Sides;++J)
    {
        const int Here=First+K*(Sides+1)+J,Next=Here+Sides+1;
        Bench.Mesh.Tri(Here+1,Next,Here);Bench.Mesh.Tri(Here+1,Next+1,Next);
    }
}

/** A folded kite facing Face. It makes petals on the branch, petals on the ground and leaves. */
static void Kite(FBench& Bench,const V& Root,const V& Tip,const V& Face,double Half,uint32 Deep,uint32 Pale)
{
    const V Side=((Tip-Root)^Face).GetSafeNormal()*Half,Middle=Root+(Tip-Root)*.6+Face*(Half*.3);
    const Tint Throat=Ink(Deep),Edge=Ink(Pale),Body=Blend(Throat,Edge,.62);
    Bench.Chip(Root,Middle+Side,Tip,Throat,Body,Edge,.5);
    Bench.Chip(Root,Tip,Middle-Side,Throat,Edge,Body,.5);
}
static void Flower(FBench& Bench,const V& Heart,const V& Face,double Size,uint32 Key)
{
    const V East=(Face^(FMath::Abs(Face.X)<.9?V(1.,0.,0.):Bench.Up)).GetSafeNormal(),North=Face^East;
    const double Spin=Between(Key,1,0.,Circle);const bool Rich=Roll(Key,2)<.35;
    for(int K=0;K<5;++K)
    {
        const double Angle=Spin+Circle*K/5.,Length=Size*Between(Key,10+static_cast<uint32>(K),.88,1.1);
        const V Tip=Heart+(East*FMath::Cos(Angle)+North*FMath::Sin(Angle))*Length+Face*(Size*.22);
        Kite(Bench,Heart-Face*1.2,Tip,Face,Size*.36,Rich?0xAF1D58u:0xC93C7Cu,Rich?0xF483AFu:0xFFC9DDu);
    }
}

/** A stone nose with earth on it. The back edge and all of its roots end inside the slope. */
static void Shelf(FBench& Bench,const FPerch& Perch)
{
    constexpr int Points=7;const uint32 Key=Perch.Key;
    const double Back=(Perch.At.Z+26.)/Bench.Reach.Z;
    const V Heart=Perch.At-Bench.Reach*Back+Bench.Up*3.;
    V Rim[Points],Turf[Points],Belly[Points],Root[Points];
    for(int K=0;K<Points;++K)
    {
        const uint32 Own=20+static_cast<uint32>(K)*7;
        const double Angle=Circle*.5*K/(Points-1),Jag=Between(Key,Own,.84,1.1);
        const double Outward=K==0||K==Points-1?-Back:Perch.Deep*FMath::Sin(Angle)*Jag;
        Rim[K]=Perch.At+V(-FMath::Cos(Angle)*Perch.Half*Jag,0.,0.)+Bench.Reach*Outward+Bench.Up*Between(Key,Own+1,-3.,1.5);
        Turf[K]=Perch.At+(Rim[K]-Perch.At)*.7+Bench.Up*Between(Key,Own+2,3.,6.5);
        Belly[K]=Perch.At+(Rim[K]-Perch.At)*.82-Bench.Up*Between(Key,Own+3,13.,23.);
        Root[K]=V(FMath::Lerp(Perch.At.X,Belly[K].X,.62),Belly[K].Y-Between(Key,Own+4,18.,36.),Between(Key,Own+5,-92.,-70.));
    }
    const Tint Soil=Ink(0x4B3B38),Moss=Blend(Ink(0x5F8244),Ink(0xA6B662),Bench.Level);
    const Tint Lime=Blend(Ink(0xC08A55),Ink(0xEBD6A9),Roll(Key,5)),Slate=Ink(0x4A4C74),Night=Ink(0x19182E);
    for(int K=0;K+2<Points&&Bench.Rock.Far;K+=2)
    {
        Bench.Chip(Heart,Rim[K],Rim[K+2],Soil,Moss,Moss,.9);
        Bench.Pane(Rim[K],Root[K],Root[K+2],Rim[K+2],Slate,Night,.7);
    }
    for(int K=0;K+1<Points&&!Bench.Rock.Far;++K)
    {
        Bench.Chip(Heart,Turf[K],Turf[K+1],Soil,Moss,Moss,.94);
        Bench.Pane(Turf[K],Rim[K],Rim[K+1],Turf[K+1],Moss,Lime,.86);
        Bench.Pane(Rim[K],Belly[K],Belly[K+1],Rim[K+1],K%2==0?Lime:Slate,Slate,.66);
        Bench.Pane(Belly[K],Root[K],Root[K+1],Belly[K+1],Slate,Night,.7);
        if(K<1||K>3)continue;
        // a fallen petal settles in the plane of the chip that holds it
        const double Drift=Between(Key,80+static_cast<uint32>(K),-1.,1.);
        const V Out=Rim[K]-Turf[K],Across=Rim[K+1]-Turf[K],Normal=(Out^Across).GetSafeNormal();
        const V Spot=Turf[K]+Out*.24+Across*.34+Normal*.9,Way=(Out*Drift+Across*.7).GetSafeNormal();
        Kite(Bench,Spot-Way*4.,Spot+Way*5.,Normal,3.3,0xEE8FB4,0xFFD8E6);
    }
}

/** Azalea in full bloom, leaning out of its ledge for the light and spilling over the lip. */
static void Azalea(FBench& Bench,const FPerch& Perch,int Order)
{
    // aside in half ledges, outward in ledge depths, then raised and radius in half ledges
    constexpr double Cushions[3][4]={{-.40,.25,.30,.56},{.42,.42,.16,.44},{-.02,.88,-.12,.33}};
    constexpr int Sides=5;const bool Distant=Bench.Rock.Far;
    const V Axis=(Bench.Up*.75+Bench.Reach*.66).GetSafeNormal(),East(1.,0.,0.),North=Axis^East;
    const double Hand=Roll(Perch.Key,70)<.5?-1.:1.;
    const int Count=Distant?1:Order==0?3:2;
    for(int L=0;L<Count;++L)
    {
        const uint32 Key=Perch.Key+11u+static_cast<uint32>(L)*97u;
        const double Size=Perch.Half*Cushions[L][3]*Between(Key,1,.9,1.1)*(Distant?1.3:1.);
        const V Heart=Perch.At+East*(Hand*Perch.Half*Cushions[L][0]*(Distant?.3:1.))
            +Bench.Reach*(Perch.Deep*Cushions[L][1])+Bench.Up*(Perch.Half*Cushions[L][2]*(Distant?.5:1.));
        const double Skirt=L==2?.52:.95,Drop=L==2?.8:.36;  // the third one hangs, so it tucks under the lip
        V High[Sides],Low[Sides];
        for(int K=0;K<Sides;++K)
        {
            const uint32 Own=10+static_cast<uint32>(K);
            const double Angle=Circle*(K+.35*Roll(Key,Own))/Sides,Puff=Size*Between(Key,Own+10,.86,1.14);
            const V Ray=East*FMath::Cos(Angle)+North*FMath::Sin(Angle);
            High[K]=Heart+(Axis*.54+Ray*.84)*Puff;
            Low[K]=Heart+(Ray*Skirt-Axis*Drop)*Puff;
            Low[K]-=Bench.Up*FMath::Max(((Low[K]-Perch.At)|Bench.Up)+3.,0.);  // down to the earth
        }
        for(int K=0;K<Sides;++K)
        {
            const int Next=(K+1)%Sides;
            const uint32 Own=40+static_cast<uint32>(K);
            const Tint Bloom=Blend(Ink(0xDD5C96),Ink(0xFFB7D1),Roll(Key,Own)),Leaf=Blend(Ink(0x3A6B42),Ink(0x86AD58),Roll(Key,Own+10));
            const V *Ring=Distant?Low:High;
            Bench.Chip(Heart+Axis*(Size*.94),Ring[K],Ring[Next],Ink(0xF79ABD),Bloom,Leaf,.7);
            if(!Distant)Bench.Pane(High[K],Low[K],Low[Next],High[Next],K%2==0?Bloom:Leaf,Ink(0x213F33),.78);
        }
        const int Blooms=Distant?0:L>0?2:Bench.Level>.5?4:3,Leaves=Distant?0:2;
        for(int K=0;K<Blooms+Leaves;++K)
        {
            const uint32 Bud=Key+400u+static_cast<uint32>(K)*13u;
            const bool Open=K<Blooms;
            const double Angle=(Open?(K-(Blooms-1)*.5)*1.35:(K-Blooms)*1.44-.72)-Circle*.25+Between(Bud,4,-.2,.2);
            const double Polar=Open?Between(Bud,5,.45,.95):1.27;
            const V Ray=Axis*FMath::Cos(Polar)+(East*FMath::Cos(Angle)+North*FMath::Sin(Angle))*FMath::Sin(Polar);
            if(Open){Flower(Bench,Heart+Ray*(Size*.9),Ray,FMath::Clamp(Size*.36,8.,13.),Bud);continue;}
            const V Stem=Heart+Ray*(Size*.72);
            Kite(Bench,Stem,Stem+(Ray-Axis*.25)*(Size*.55),(Axis+Ray*.3).GetSafeNormal(),Size*.15,0x2C5638,0x8DB65C);
        }
    }
}

/** A lichen rosette, its rim tucked into the stone and its heart just proud of it. */
static void Crust(FBench& Bench,const FFold& Fold,uint32 Key)
{
    constexpr int Sides=6;
    const double Climb=Between(Key,1,.14,.88),Slot=Between(Key,2,1.6,8.4),Size=Between(Key,3,7.,14.);
    const double Rise=Size/((Fold.Knot[3]-Fold.Knot[0]).Size()*1.1),Over=(Fold.Turned?-1.:1.)*Size/(Fold.Girth*.2);
    V Lean,Rim[Sides],Heart=Fold.Touch(Climb,Slot,Lean);
    if(Heart.Z<4.)return;
    Heart+=Lean*2.2;
    for(int K=0;K<Sides;++K)
    {
        const double Angle=Circle*K/Sides,Jag=Between(Key,10+static_cast<uint32>(K),.7,1.25);
        Rim[K]=Fold.Touch(Climb+FMath::Sin(Angle)*Jag*Rise,Slot+FMath::Cos(Angle)*Jag*Over,Lean);
        Rim[K]-=Lean*1.1;
    }
    const bool Gold=Roll(Key,4)<.2+.5*Bench.Level;
    const Tint Inner=Ink(Gold?0xE7C267u:0xC4D4A8u),Outer=Ink(Gold?0xB98A3Cu:0x7F9C82u);
    for(int K=0;K<Sides;++K)Bench.Chip(Heart,Rim[K],Rim[(K+1)%Sides],Inner,Outer,Outer,.96);
}

/** Boulders rest around the foot of the large fold, teeth stand around its crown. */
static FStroke Loose(const FStroke& Hero,int Which,double Level,uint32 Key)
{
    const bool Tooth=Level>.66||(Level>.34&&Which==1);
    const double Stem=Hero.X[Tooth?3:0],Hand=Which==1?1.:-1.,Near=Stem+Hand*Between(Key,1,.5,.72);
    // with no room on its own side a stone crosses to the open corner
    const double Stand=FMath::Abs(Near)>1.02?FMath::Clamp(Stem-Hand*Between(Key,2,1.7,1.95),-.95,.95):Near;
    const double Low=Tooth?Between(Key,3,.3,.46):-1.,Top=Tooth?Between(Key,4,.88,1.):Between(Key,4,-.66,-.5);
    const double Tip=Stand*(Tooth?.86:.97)+Between(Key,5,-.1,.1),Bulge=Between(Key,6,-.14,.14);
    return FStroke{{Stand,Stand+Bulge,Tip+Bulge,Tip},{Low,Low+(Top-Low)*.33,Low+(Top-Low)*.67,Top},Tooth?.066:.1,Tooth?50.:39.};
}
static void Sketch(FFold& Fold,const FBench& Bench,const FStroke& Plan,uint32 Key,int Kind,bool Turned)
{
    Fold.Key=Key;Fold.Kind=Kind;Fold.Turned=Turned;Fold.Distant=Bench.Rock.Far;
    Fold.Girth=Plan.Girth*Bench.Gauge*Between(Key,1,.92,1.1);
    Fold.Lift=Plan.Lift*Between(Key,2,.82,.96);Fold.Depth=Between(Key,3,105.,135.);
    Fold.Foot=Choose(Key,4,3);Fold.Head=(Fold.Foot+1+Choose(Key,5,2))%3;Fold.Dress=Choose(Key,6,3);
    // broad worn feet at the talus, frayed crowns against the sky
    Fold.Flare=FMath::Lerp(1.12,.66,Bench.Level)*Between(Key,7,.92,1.08);
    Fold.Crown=FMath::Lerp(.48,.74,Bench.Level)*Between(Key,8,.9,1.1);Fold.Fray=FMath::Lerp(.05,.12,Bench.Level);
    Fold.Slant=Between(Key,9,-.07,.07);Fold.Bow=Between(Key,10,-.05,.06);Fold.Phase=Between(Key,11,0.,Circle);
    // one lip is a shelf that catches light, the other an overhang that throws shade
    Fold.Lip[0]=Between(Key,12,.32,.4);Fold.Lip[1]=Between(Key,13,.64,.73);
    Fold.Jut[0]=(Kind==0?11.:Kind==1?7.5:4.)*Between(Key,14,.8,1.15)*(Roll(Key,15)<.6?1.:-1.);Fold.Jut[1]=Fold.Jut[0]*-.85;
    const double High=Bench.Rock.Height*.53-Fold.Girth*.45;
    const double Wide=FMath::Min(Bench.Rock.Width*.53-Fold.Girth*1.05,High*1.6)*(Turned?-1.:1.);
    for(int K=0;K<4;++K)
    {
        const uint32 Own=20+static_cast<uint32>(K)*2;
        Fold.Knot[K]=V((Plan.X[K]+Between(Key,Own,-.07,.07))*Wide,(Plan.Y[K]+Between(Key,Own+1,-.045,.045))*High,0.);
    }
    Fold.Wear=FMath::Min(Fold.Girth,(Fold.Knot[3]-Fold.Knot[0]).Size()*.28);
    Fold.Shape();
}

static void Compose(Reef::FReefMesh& Out,const FRockFace& Face)
{
    FBench Bench(Out,Face);
    const uint32 Seed=Face.Seed;
    const int Plan=Choose(Seed,1,5);const bool Turned=Roll(Seed,2)<.5;
    FFold Folds[5];
    for(int K=0;K<5;++K)
    {
        const uint32 Key=Seed+101u*static_cast<uint32>(K+1);
        const FStroke Stroke=K<3?Strokes[Plan][K]:Loose(Strokes[Plan][0],K-3,Bench.Level,Key+53u);
        Sketch(Folds[K],Bench,Stroke,Key,K==0?0:K<3?1:2,Turned);
    }
    // ledges are settled before any stone is painted, so their shade lands on it
    Bench.Perches=Roll(Seed,3)<.62?3:2;
    for(int K=0;K<Bench.Perches;++K)
    {
        const FSeat& Seat=Seats[Plan][K];
        const uint32 Key=Seed+1009u+static_cast<uint32>(K)*131u;
        const double Climb=Seat.Climb+Between(Key,1,-.035,.035),Slot=Seat.Slot+Between(Key,2,-.35,.35);
        V Normal,Spot=Folds[Seat.Fold].Touch(Climb,Slot,Normal);
        Spot.Z=FMath::Clamp(Spot.Z-5.,8.,28.);
        const double Half=FMath::Clamp(Bench.Gauge*.074,37.,66.)*Seat.Size*Between(Key,3,.92,1.08);
        Bench.Perch[K]=FPerch{Spot,Half,(Between(Key,4,50.,58.)-Spot.Z)/Bench.Reach.Z,Climb,Slot,Key,Seat.Fold};
    }
    for(const FFold& Fold:Folds)Fold.Carve(Bench);
    for(int K=0;K<Bench.Perches;++K){Shelf(Bench,Bench.Perch[K]);Azalea(Bench,Bench.Perch[K],K);}

    // near the crest the tree stands overhead, lower down its roots leave the first ledge
    const FPerch &Home=Bench.Perch[0],&Other=Bench.Perch[1];
    const bool Overhead=Bench.Level>.6;
    const double Hand=Home.Slot>5.?-1.:1.,Away=Other.Slot>5.?-1.:1.;
    const double Climb=Overhead?.92:Home.Climb,Slot=Overhead?Between(Seed,21,4.,6.5):Home.Slot;
    const FTrail Main{Climb,Slot,FMath::Max(Climb-Between(Seed,22,.38,.46),.05),FMath::Clamp(Slot+Hand*Between(Seed,23,4.4,6.),1.2,8.8),
        .6,Between(Seed,24,0.,Circle),FMath::Clamp(Bench.Gauge*.0115,6.,10.5)};
    Vine(Bench,Folds[Home.Fold],Main,Face.Far?4:9,Face.Far?2:5,false);
    if(Face.Far)return;
    for(int K=0;K<2;++K)
    {
        const uint32 Own=30+static_cast<uint32>(K)*4;
        const double When=K==0?.33:.6;  // how far down the main root each fork leaves
        const FVector2D Start=Main.Follow(When);
        const FTrail Fork{Start.X,Start.Y,FMath::Max(Start.X-Between(Seed,Own,.13,.24),.04),
            FMath::Clamp(Start.Y-Hand*Between(Seed,Own+1,1.5,3.2),1.,9.),.35,Between(Seed,Own+2,0.,Circle),Main.Radius(When)*.62};
        Vine(Bench,Folds[Home.Fold],Fork,4,4,true);
    }
    const FTrail Second{Other.Climb,Other.Slot,FMath::Max(Other.Climb-Between(Seed,40,.26,.36),.06),
        FMath::Clamp(Other.Slot+Away*Between(Seed,41,2.6,4.6),1.4,8.6),.5,Between(Seed,42,0.,Circle),Main.Thick*.72};
    Vine(Bench,Folds[Other.Fold],Second,6,4,false);
    for(int K=0;K<7;++K)Crust(Bench,Folds[K%3],Seed+3001u+static_cast<uint32>(K)*17u);
}
}

void ShoalArt::BloomFace(Reef::FReefMesh& Out,const FRockFace& Face){BloomRock::Compose(Out,Face);}
