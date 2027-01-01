#include "NightCartography.h"
#include "NightHunt.h"
#include "NightProfiling.h"
#include "NightDestinations.h"
#include "NightPilot.h"
#include "NightBook.h"
#include "NightFighter.h"
#include "NightBuggy.h"
#include "NightAmbulance.h"
#include "NightToken.h"
#include "NightEvents.h"
#include "EngineUtils.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "TextureResource.h"
#include "Async/Async.h"
#include "Misc/App.h"

namespace Ink::Cartography
{
// The print in progress, and where the finished one left room for the names
// of its regions. Only the game thread looks at this.
struct FPress
{
    TWeakObjectPtr<ANightHUD> Owner;
    TFuture<TSharedPtr<FPrint>> Study,Final;
    TSharedPtr<FPrint> Proof;
    FRealm Realms[8];
};
static FPress Press;

// Canvas triangles have no scissor, so anything able to leave the chart is
// trimmed against its edge here and still joins the single shared batch.
struct FGlass
{
    struct FPin{Point At;C Tone;};
    FUI& Page;
    Point Lo,Hi;

    bool Holds(Point Q,double Pad) const
    {
        return Q.X>=Lo.X+Pad && Q.X<=Hi.X-Pad && Q.Y>=Lo.Y+Pad && Q.Y<=Hi.Y-Pad;
    }
    double Reach(Point O) const
    {
        return Point(FMath::Max(O.X-Lo.X,Hi.X-O.X),FMath::Max(O.Y-Lo.Y,Hi.Y-O.Y)).Size();
    }
    // Enough sides to keep a circle within a third of a pixel.
    int Facets(double Radius) const
    {
        return FMath::Clamp(FMath::CeilToInt32(5.8*FMath::Sqrt(Radius*Page.S)),24,220);
    }
    // Where a course leaves the padded chart, or its end when that is in view.
    Point Toward(Point From,Point To,double Pad) const
    {
        const Point D=To-From;
        double U=1.;
        if(D.X!=0)U=FMath::Min(U,((D.X>0?Hi.X-Pad:Lo.X+Pad)-From.X)/D.X);
        if(D.Y!=0)U=FMath::Min(U,((D.Y>0?Hi.Y-Pad:Lo.Y+Pad)-From.Y)/D.Y);
        return From+D*FMath::Max(U,0.);
    }
    void Patch(const FPin& A,const FPin& B,const FPin& D,const FPin& E) const
    {
        const double X0=FMath::Min(FMath::Min(A.At.X,B.At.X),FMath::Min(D.At.X,E.At.X));
        const double X1=FMath::Max(FMath::Max(A.At.X,B.At.X),FMath::Max(D.At.X,E.At.X));
        const double Y0=FMath::Min(FMath::Min(A.At.Y,B.At.Y),FMath::Min(D.At.Y,E.At.Y));
        const double Y1=FMath::Max(FMath::Max(A.At.Y,B.At.Y),FMath::Max(D.At.Y,E.At.Y));
        if(X1<=Lo.X || X0>=Hi.X || Y1<=Lo.Y || Y0>=Hi.Y)return;
        FPin Pool[2][10]={{A,B,D,E}};
        FPin* From=Pool[0];
        FPin* To=Pool[1];
        int Count=4;
        if(X0<Lo.X || X1>Hi.X || Y0<Lo.Y || Y1>Hi.Y)for(int Edge=0;Edge<4;++Edge)
        {
            auto Depth=[&](const Point& Q){return Edge==0?Q.X-Lo.X:Edge==1?Hi.X-Q.X:Edge==2?Q.Y-Lo.Y:Hi.Y-Q.Y;};
            int Kept=0;
            for(int K=0;K<Count;++K)
            {
                const FPin& P0=From[K];
                const FPin& P1=From[(K+1)%Count];
                const double D0=Depth(P0.At),D1=Depth(P1.At);
                if(D0>=0)To[Kept++]=P0;
                if((D0<0)!=(D1<0))
                {
                    const double U=D0/(D0-D1);
                    To[Kept++]={FMath::Lerp(P0.At,P1.At,U),FMath::Lerp(P0.Tone,P1.Tone,float(U))};
                }
            }
            Count=Kept;
            if(Count<3)return;
            Swap(From,To);
        }
        for(int K=2;K<Count;++K)
            Page.Tri(From[0].At,From[K-1].At,From[K].At,From[0].Tone,From[K-1].Tone,From[K].Tone);
    }
    void Band(Point O,double Inner,double Outer,const C& Near,const C& Far,int Count) const
    {
        Point From(0,-1);
        for(int K=1;K<=Count;++K)
        {
            const double A=K*UE_DOUBLE_TWO_PI/Count;
            const Point To(sin(A),-cos(A));
            Patch({O+From*Inner,Near},{O+From*Outer,Far},{O+To*Outer,Far},{O+To*Inner,Near});
            From=To;
        }
    }
    void Ring(Point O,double Radius,double Weight,const C& Tone) const
    {
        const double Feather=1./Page.S,Inner=FMath::Max(0.,Radius-.5*Weight),Outer=Radius+.5*Weight;
        if(Inner-Feather>Reach(O))return;
        const int Count=Facets(Outer);
        Band(O,FMath::Max(0.,Inner-Feather),Inner,Tint(Tone,0),Tone,Count);
        Band(O,Inner,Outer,Tone,Tone,Count);
        Band(O,Outer,Outer+Feather,Tone,Tint(Tone,0),Count);
    }
    // A soft bed of shade that lifts a pale line off pale ground.
    void Halo(Point O,double Radius,double Width,const C& Tone) const
    {
        if(Radius-Width>Reach(O))return;
        const int Count=Facets(Radius+Width);
        Band(O,FMath::Max(0.,Radius-Width),Radius,Tint(Tone,0),Tone,Count);
        Band(O,Radius,Radius+Width,Tone,Tint(Tone,0),Count);
    }
    void Stroke(Point A,Point B,double Weight,const C& Tone) const
    {
        const Point D=(B-A).GetSafeNormal(),N(-D.Y,D.X);
        const Point Core=N*(.5*Weight),Skirt=N*(.5*Weight+1./Page.S);
        const C None=Tint(Tone,0);
        Patch({A+Core,Tone},{B+Core,Tone},{B-Core,Tone},{A-Core,Tone});
        Patch({A+Core,Tone},{B+Core,Tone},{B+Skirt,None},{A+Skirt,None});
        Patch({A-Core,Tone},{B-Core,Tone},{B-Skirt,None},{A-Skirt,None});
    }
    void Trail(Point A,Point B,double Weight,double Dash,double Gap,double Phase,const C& Tone) const
    {
        const double Length=(B-A).Size(),Pitch=Dash+Gap;
        if(Length<1.)return;
        const Point D=(B-A)/Length;
        for(double U=FMath::Fmod(Phase,Pitch)-Pitch;U<Length;U+=Pitch)
        {
            const double Start=FMath::Max(U,0.),End=FMath::Min(U+Dash,Length);
            if(End>Start+.4)Stroke(A+D*Start,A+D*End,Weight,Tone);
        }
    }
    void Beads(Point O,double Radius,double Weight,int Count,const C& Tone) const
    {
        for(int K=0;K<Count;++K)
        {
            const double A=K*UE_DOUBLE_TWO_PI/Count,B=(K+.5)*UE_DOUBLE_TWO_PI/Count;
            Stroke(O+Point(sin(A),-cos(A))*Radius,O+Point(sin(B),-cos(B))*Radius,Weight,Tone);
        }
    }
};

// A reading glass that slides in when the pointer lingers. It stays out of the
// way of a quick click, and of anyone who has not touched the mouse.
struct FLoupe
{
    static constexpr double Radius=76.;
    Point Last=Point::ZeroVector;
    double Clock=-1.,Pace=0,Still=0,Open=0;
    bool Awake=false;

    double Follow(Point At,double Now,bool Welcome)
    {
        const double Gap=Now-Clock;
        if(Gap<0 || Gap>.3)
        {
            // The chart has only just been opened.
            *this=FLoupe();
            Last=At;
        }
        else if(Gap>0)
        {
            const double Moved=(At-Last).Size();
            Awake=Awake || Moved>1.5;
            Pace=FMath::Lerp(Pace,Moved/Gap,1.-FMath::Exp(-16.*Gap));
            Still=!Welcome || Pace>320.?0.:Pace<70.?Still+Gap:Still;
            Open=FMath::Clamp(Open+(Awake && Still>.24?6.:-9.)*Gap,0.,1.);
            Last=At;
        }
        Clock=Now;
        return Open*Open*(3.-2.*Open);
    }
};
static FLoupe Loupe;
}

UTexture2D* ANightHUD::Atlas()
{
    NIGHT_TIMED_SCOPE(MapAtlas);
    using namespace Ink::Cartography;
    if(!FApp::CanEverRender())return nullptr;
    if(Press.Owner!=this)
    {
        Press=FPress();
        Press.Owner=this;
    }
    if(Press.Proof)
    {
        // Hang one finished sheet a frame. Handing over a texture is the only
        // part of the print that the game thread ever feels.
        FPrint& Proof=*Press.Proof;
        if(Proof.Enamel.Plate)Textures.Add(TEXT("Crests"),Proof.Enamel.Lift());
        else if(Proof.Overview.Plate)Textures.Add(TEXT("Atlas"),Proof.Overview.Lift());
        else
        {
            Textures.Add(TEXT("Detail"),Proof.Detail.Lift());
            Press.Proof.Reset();
        }
    }
    else if(Press.Final.IsReady())
    {
        Press.Proof=Press.Final.Consume();
        for(int K=0;K<8;++K)Press.Realms[K]=Press.Proof->Realms[K];
    }
    else if(!Press.Final.IsValid() && !Textures.Contains(TEXT("Detail")) && Pilot)
    {
        const auto* Match=Pilot->StateOfPlay();
        if(Match && IsValid(Match->Island))
            Press.Final=Async(EAsyncExecution::ThreadPool,[Scenery=FScenery(*Match->Island)](){return Engrave(Scenery);});
    }
    UTexture2D* Page=Textures.FindRef(TEXT("Atlas"));
    if(Page)return Page;
    // An honest sketch to steer by until the print is dry.
    if(Press.Study.IsReady())
    {
        Page=Press.Study.Consume()->Overview.Lift();
        Textures.Add(TEXT("Atlas"),Page);
    }
    else if(!Press.Study.IsValid())Press.Study=Async(EAsyncExecution::ThreadPool,[](){return Sketch();});
    return Page;
}

namespace Ink
{
int FUI::SignalIndex(const FString& Sender) const
{
    // Count only party members, in server roster order, so two people see
    // exactly the same identifiers even when strangers join the match.
    int Index=0;
    for(const FNightSeat& Seat:State.Roster)
    {
        if(!State.Squad(Book.PlayerId,Seat.User))continue;
        if(Seat.User==Sender)return Index;
        ++Index;
    }
    return 0;
}

C FUI::SignalColor(const FString& Sender) const
{
    const C Tones[]={Sun,Sea,Hue(0xf997e1),Lime};
    return Tones[SignalIndex(Sender)%4];
}

void FUI::MapPanel(ANightFighter* Who,bool Big)
{
    if(!Who)return;
    using Cartography::Breadth;
    const bool Planning=Big && State.Phase==ENightPhase::Countdown && !State.Practice;
    const double W=Big?Cartography::OpenWidth:Cartography::CornerWidth;
    const double X=Big?(Planning?208.:250.):HudRight()-W-38.,Y=Big?60.:Y0+37.;
    const auto Zone=State.Circle();
    const bool Forecast=Who->Hunt && Who->Relic>=6 && Zone.Stage<7 &&
        !State.Practice && State.Phase==ENightPhase::Battle;
    const auto Early=Forecast?NightRules::Tide(State.BattleSeconds()+Zone.UntilClosed+.01f,State.Seed):Zone;
    const auto* DropCaptain=Planning?State.DropLeader(Book.PlayerId):nullptr;
    const bool CanPick=!Planning || (DropCaptain && DropCaptain->User==Book.PlayerId);
    const auto* Shared=DropCaptain?P.Signals.Find(DropCaptain->User):nullptr;
    const auto PlayerAt=Shared?FVector(Shared->Spot,0.):Who->GetActorLocation();
    const FString AreaName=NightDestinations::At(PlayerAt,&H.MapLabel);
    const Point Stand(PlayerAt);
    const auto& Towns=NightDestinations::Districts();
    const C TideHue=Zone.Moving?Lilac:Sea;
    const bool Pointing=Big && CanPick && Hot(TEXT("mark"));
    auto Metres=[](double Gap){return FString::Printf(TEXT("%.0f m"),FMath::Max(0.,Gap)*.01);};
    // Straight across open ground at an ordinary run.
    auto Jog=[](double Gap){return NightRules::Clock(float(FMath::Max(0.,Gap)/NightRules::RunSpeed));};
    auto Reference=[](Point World)
    {
        auto Cell=[](double U){return FMath::Clamp(FMath::FloorToInt32(U/50000.)+4,0,7);};
        return FString::Chr(TCHAR('A'+Cell(World.Y)))+FString::FromInt(8-Cell(World.X));
    };

    // On foot the corner chart follows the player across three hundred metres,
    // a little beyond the longest useful shot. Under a glider it opens out for
    // choosing a landing. The open chart shows the whole island until the tide
    // has made most of it irrelevant, then leans in around what is left.
    const double Above=PlayerAt.Z-FMath::Max(0.,ANightIsland::Height(Stand.X,Stand.Y));
    double Span=Breadth;
    Point Eye=Stand;
    if(Big && (Planning || State.Practice))Eye=Point::ZeroVector;
    else if(Big)
    {
        const double Reach=FMath::Max(double(Zone.Radius),(Stand-Zone.Center).Size()+2500.);
        Span=FMath::Min(Breadth,FMath::Lerp(FMath::Max(72000.,2.4*Reach),Breadth,FMath::SmoothStep(56000.,120000.,Reach)));
        Eye=Zone.Center;
    }
    else Span=FMath::Lerp(Cartography::FootSpan,110000.,FMath::SmoothStep(1200.,15000.,Above));
    H.ChartView.Place(Map({X,Y}),Map({X+W,Y+W}),Big,Planning,P.MiniHeld,Eye,Span);
    const bool Panning=H.ChartView.CanPan();
    if(CanPick && (Big || P.MiniHeld))Tap(TEXT("mark"),X,Y,W,W);
    else if(Big && Panning)Tap(TEXT("pan"),X,Y,W,W);
    const double Scale=W/Span,Grain=Span/W,Zoom=Span/Breadth;
    auto Chart=[&](Point World)
    {
        return Point(X+.5*W+(World.Y-Eye.Y)*Scale,Y+.5*W-(World.X-Eye.X)*Scale);
    };
    const Cartography::FGlass Glass{*this,Point(X,Y),Point(X+W,Y+W)};
    Tris.Reserve(Big?7000:1700);

    if(Big)
    {
        Rect(L,Y0,R-L,Y1-Y0,Hue(0x090e24,Planning?.93:.83));
        if(Planning)Fade(L,Y0,R-L,Y1-Y0,Hue(0x234378,.44),Tint(Night,0.));
        Box(X-25,Y-25,W+50,W+50,Hue(0x0b1130,.98),13);
        // The neatline alternates every hundred metres.
        const C Tick=Tint(Paper,.5);
        for(int Axis=0;Axis<2;++Axis)
        {
            const double Low=(Axis?Eye.X:Eye.Y)-.5*Span,High=Low+Span;
            for(int K=FMath::FloorToInt32(Low/10000.);K*10000.<High;++K)
            {
                if(K&1)continue;
                const double A=FMath::Max(Low,K*10000.),B=FMath::Min(High,(K+1)*10000.);
                const double U=(Axis?High-B:A-Low)*Scale,Run=(B-A)*Scale;
                for(double Offset:{-10.,W+6.})
                {
                    if(Axis)Rect(X+Offset,Y+U,4,Run,Tick);
                    else Rect(X+U,Y+Offset,Run,4,Tick);
                }
            }
        }
        Box(X-5,Y-5,W+10,W+10,Hue(0xd6a552),3);
        Box(X-3,Y-3,W+6,W+6,Night,2);
    }
    else Box(X-4,Y-4,W+8,W+8,Tint(Night,.9),5);

    // The illustrated sheet for the wide view, the close survey for the near
    // one, and both only while one gives way to the other.
    UTexture2D* Sheet=H.Atlas();
    UTexture2D* Closeup=H.Textures.FindRef(TEXT("Detail"));
    const float Fine=Closeup?float(1.-FMath::SmoothStep(190.,380.,Grain)):0.f;
    const Point UV(.5+Eye.Y/Breadth-.5*Zoom,.5-Eye.X/Breadth-.5*Zoom),Crop(Zoom,Zoom);
    Rect(X,Y,W,W,Hue(0x14517a));
    if(Fine<1.f)Pic(Sheet,X,Y,W,W,C::White,UV,Crop);
    if(Fine>0.f)Pic(Closeup,X,Y,W,W,Tint(C::White,Fine),UV,Crop);

    // Squares of five hundred metres, and of one hundred once there is room to
    // count them. A dark hair beside the pale one holds on snow and sand.
    const double Hair=FMath::Max(1.,FMath::RoundToDouble(S))/S;
    auto Mesh=[&](double Pitch,double Strength)
    {
        if(Strength<=0)return;
        for(int Axis=0;Axis<2;++Axis)
        {
            const double Low=(Axis?Eye.X:Eye.Y)-.5*Span;
            for(int K=FMath::CeilToInt32(Low/Pitch);K*Pitch<Low+Span;++K)
            {
                const double U=(K*Pitch-Low)*Scale;
                const C Shade=Tint(Night,.2*Strength),Light=Tint(Paper,.22*Strength);
                if(!Big)
                {
                    const Point A=Axis?Point(X,Y+W-U):Point(X+U,Y),B=Axis?Point(X+W,Y+W-U):Point(X+U,Y+W);
                    Glass.Stroke(A,B,1.7,Shade);
                    Glass.Stroke(A,B,.7,Light);
                }
                else if(Axis)
                {
                    const double V=(FMath::RoundToDouble(Base.Y+(Y+W-U)*S)-Base.Y)/S;
                    Rect(X,V,W,Hair,Light);
                    Rect(X,V+Hair,W,Hair,Shade);
                }
                else
                {
                    const double V=(FMath::RoundToDouble(Base.X+(X+U)*S)-Base.X)/S;
                    Rect(V,Y,Hair,W,Light);
                    Rect(V+Hair,Y,Hair,W,Shade);
                }
            }
        }
    };
    Mesh(10000.,.6*FMath::SmoothStep(24.,50.,10000.*Scale));
    Mesh(50000.,1.);
    // Tuck the rail line under the weather wash and the town labels.
    struct FTimetable
    {
        TArray<Point> Path,Halts;
        FTimetable(){NightEvents::Chart(Path,Halts);}
    };
    static const FTimetable Rail;
    const int Segments=Rail.Path.Num();
    for(int I=0;I<Segments;++I)
    {
        auto A=Chart(Rail.Path[I]),B=Chart(Rail.Path[(I+1)%Segments]);
        if(!Big && !Glass.Holds(A,-35.) && !Glass.Holds(B,-35.))continue;
        Glass.Stroke(A,B,Big?2.7:3.2,Tint(Night,.65));
        Glass.Stroke(A,FMath::Lerp(A,B,.63),1.3,Tint(Paper,.84));
    }
    for(auto Position:Rail.Halts)
    {
        const auto At=Chart(Position);
        if(!Glass.Holds(At,5.))continue;
        Disk(At.X,At.Y,4.3,Night);
        Disk(At.X,At.Y,2.9,Sun);
    }

    // Safe water keeps its true colours. Everything the tide has taken sinks
    // into violet, deepest at the wall, with slow crests rolling inward.
    const Point Now=Chart(Zone.Center),Goal=Chart(Zone.Next);
    const double Tide=Zone.Radius*Scale,Haven=FMath::Max(Zone.NextRadius*Scale,3.5);
    const double Brink=Glass.Reach(Now);
    const C Violet=Hue(0x6a3fc0);
    if(!Planning && Brink>Tide)
    {
        const int Count=Glass.Facets(Tide+30.),Waves=Big?3:2;
        const double Shelf=Big?130.:50.;
        Glass.Band(Now,Tide,Tide+Shelf,Tint(Violet,Big?.66:.6),Tint(Violet,.47),Count);
        Glass.Band(Now,Tide+Shelf,FMath::Max(Brink*1.03,Tide+Shelf+1.),Tint(Violet,.47),Tint(Violet,.42),Count);
        for(int K=0;K<Waves;++K)
        {
            const double U=1.-FMath::Frac(T*(Zone.Moving?.34:.12)+double(K)/Waves);
            const double Crest=Tide+U*Shelf;
            Glass.Band(Now,Crest,Crest+(Big?17.:8.),Tint(Lilac,.26*sin(UE_DOUBLE_PI*U)),Tint(Lilac,0),Count);
        }
    }

    // Whatever is written first keeps its room on the page.
    TArray<FBox2D,TInlineAllocator<40>> Taken;
    auto Claim=[&](Point Middle,Point Half){Taken.Emplace(Middle-Half,Middle+Half);};

    // Regions are lettered into the ground itself, spaced wide and set in
    // whichever ink the country under them leaves readable.
    const double Voice=Big?FMath::SmoothStep(230.,400.,Grain):0.;
    if(Voice>0)for(int K=0;K<8;++K)
    {
        const auto& Realm=Cartography::Press.Realms[K];
        if(!Realm.Found)continue;
        const bool Drowned=(Realm.At-Zone.Center).Size()>Zone.Radius;
        const C Tone=Drowned?Tint(Soft,.5*Voice):Realm.Bright?Tint(Night,.66*Voice):Tint(Paper,.8*Voice);
        TArray<FString> Words;
        FString(NightReach::Region(K)).ToUpper().ParseIntoArrayWS(Words);
        const Point Q=Chart(Realm.At);
        if(!Glass.Holds(Q,Cartography::Lettering.X))continue;
        if(Voice>.3)Claim(Q,Cartography::Lettering);
        for(int Row=0;Row<Words.Num();++Row)
        {
            FString Spaced;
            for(TCHAR Letter:Words[Row])
            {
                if(!Spaced.IsEmpty())Spaced.AppendChar(TCHAR(' '));
                Spaced.AppendChar(Letter);
            }
            Text(Spaced,Q.X,Q.Y+18.*(Row-.5*(Words.Num()-1)),18,Tone,Tall,Center);
        }
    }

    const C Shade=Tint(Night,.55);
    if(!Planning)
    {
        Glass.Halo(Now,Tide,Big?5.5:3.4,Shade);
        Glass.Ring(Now,Tide,Big?4.:2.5,Lilac);
        Glass.Halo(Goal,Haven,Big?5.:3.2,Shade);
        Glass.Ring(Goal,Haven,Big?3.:1.9,Paper);
        if(Forecast)Glass.Ring(Chart(Early.Next),FMath::Max(3.5,Early.NextRadius*Scale),Big?3.:1.9,Sun);

    }

    // The shortest way into the next safe circle, then the player's own mark.
    const Point Here=Chart(Stand),Flag=Chart(P.Mark);
    const double Away=(Here-Goal).Size();
    const bool Outside=!Planning && Away>Haven;
    const Point Gate=Outside?Goal+(Here-Goal)*(Haven/Away):Here;
    const double Need=(Stand-Zone.Next).Size()-Zone.NextRadius;
    // Will a run get there before the wall does? Tide time follows the tempo
    // of the match, a pair of legs does not.
    const double Wall=Zone.Left+(Zone.Moving?0.f:NightRules::Tide(State.BattleSeconds()+Zone.Left+.01f,State.Seed).Left);
    const double Grace=Wall/FMath::Max(.01f,State.Tempo),Effort=FMath::Max(0.,Need)/NightRules::RunSpeed;
    const C Hurry=Effort>Grace?Red:Effort>.7*Grace?Sun:Paper;
    if(Outside)
    {
        Glass.Stroke(Here,Gate,Big?5.:3.2,Tint(Night,.34));
        Glass.Trail(Here,Gate,Big?2.6:1.6,Big?9.:6.,Big?6.:4.,T*(Big?18.:12.),Hurry);
    }
    const C Mine=SignalColor(DropCaptain?DropCaptain->User:Book.PlayerId);
    if(!Planning && Big && P.HasMark)
    {
        Glass.Stroke(Here,Flag,4.6,Tint(Night,.3));
        Glass.Trail(Here,Flag,2.8,2.8,6.4,0.,Mine);
    }
    if(!Planning && Who->Gliding)
    {
        // The ground a straight glide can still cover, from the present fall.
        const double Pull=FMath::Max(1.,-double(Who->GetCharacterMovement()->GetGravityZ()));
        const double Sink=FMath::Max(0.,-Who->GetVelocity().Z);
        const double Airtime=(FMath::Sqrt(Sink*Sink+2.*Pull*FMath::Max(0.,Above))-Sink)/Pull;
        const double Landing=.9*Who->Speed()*Airtime*Scale;
        if(Landing>9.)
        {
            const int Count=FMath::Clamp(FMath::RoundToInt32(Landing*.7),12,48);
            Glass.Beads(Here,Landing,3.4,Count,Tint(Night,.5));
            Glass.Beads(Here,Landing,1.7,Count,Lime);
        }
    }

    struct FTag{Point At,Crest;FString Name;double Width=0,Drop=0,Size=0;int Subject=0;bool Lit=false,Drowned=false;};
    TArray<FTag,TInlineAllocator<20>> Tags;
    const Point Rule(X+26,Y+W-31);
    double Bar=50000.;
    if(Big)
    {
        Claim(Here,Point(12.,12.));
        for(const auto& PinEntry:P.Signals)Claim(Chart(PinEntry.Value.Spot),Point(14.,23.));
        for(int K=Cartography::Pins;K<Towns.Num();++K)
            Claim(Chart(Towns[K].At),Point(10.5,10.5));
        for(int K=0;K<Towns.Num();++K)
        {
            const auto& Town=Towns[K];
            const Point Q=Chart(Town.At);
            if(!Glass.Holds(Q,6.))continue;
            FTag Tag;
            Tag.Subject=K;
            Tag.At=Tag.Crest=Q;
            Tag.Drowned=(Town.At-Zone.Center).Size()>Zone.Radius;
            if(K>=Cartography::Pins)
            {
                // A fort at close range has its name beyond the playable
                // courtyard. At island scale try four sides of the tower
                // before falling back to just the symbol and the loupe.
                Tag.Name=FString(Town.Name).ToUpper();
                Tag.Width=Measure(Tag.Name,18,Tall).X;
                const Point Half(.5*Tag.Width+7.,12.);
                const double Setback=FMath::Max(11.,Town.Flatten*Scale);
                Tag.Lit=Pointing && (M-Q).Size()<19.;
                const double Stagger=Half.X*.7;
                const Point Choices[]={Point(0,Setback+13.),Point(0,-Setback-13.),
                    Point(Half.X+Setback+3.,0),Point(-Half.X-Setback-3.,0),
                    Point(-Stagger,Setback+13.),Point(Stagger,Setback+13.),
                    Point(-Stagger,-Setback-13.),Point(Stagger,-Setback-13.),
                    Point(-Half.X+2.,Setback+13.),Point(Half.X-2.,Setback+13.),
                    Point(-Half.X+2.,-Setback-13.),Point(Half.X-2.,-Setback-13.)};
                bool Wrote=false;
                for(Point Offset:Choices)
                {
                    const Point Candidate=Q+Offset;
                    if(!Glass.Holds(Candidate-Half,4.) || !Glass.Holds(Candidate+Half,4.))continue;
                    const FBox2D Plot(Candidate-Half,Candidate+Half);
                    if(!Tag.Lit && Taken.ContainsByPredicate([&](const FBox2D& Other){return Other.Intersect(Plot);}))continue;
                    Tag.At=Candidate;
                    Taken.Add(Plot);
                    Cut(Candidate.X-Half.X,Candidate.Y-10.5,2.*Half.X,21.,
                        Tag.Lit?Sun:Tint(Night,Tag.Drowned?.57:.82),5,3);
                    Wrote=true;
                    break;
                }
                if(!Wrote)Tag.Name.Reset();
                Tags.Add(Tag);
                continue;
            }
            Tag.Name=FString(Town.Name).ToUpper();
            Tag.Width=Measure(Tag.Name,20,Tall).X;
            Tag.Size=K>=8?44.:Town.Flatten<1000?33.:38.;
            // Close in, the crest stands north of its town and the name south,
            // which leaves the streets between them in plain view.
            const double Yard=Town.Flatten*Scale,Aside=FMath::SmoothStep(6.,12.,Yard);
            Tag.Crest=Q-Point(0,Aside*(Yard+.5*Tag.Size+5.));
            Tag.Drop=FMath::Lerp(.5*Tag.Size+13.,Yard+19.,Aside);
            if(Q.Y+Tag.Drop>Y+W-20.)Tag.Drop=Tag.Crest.Y-Q.Y-.5*Tag.Size-15.;
            Tag.At.X=FMath::Clamp(Q.X,X+.5*Tag.Width+18.,X+W-.5*Tag.Width-18.);
            Tag.Lit=Pointing && (M-Tag.Crest).Size()<25.;
            Claim(Tag.Crest,Point(.5*Tag.Size+3.,.5*Tag.Size+3.));
            Claim(Tag.At+Point(0,Tag.Drop),Point(.5*Tag.Width+13.,14.));
            Cut(Tag.At.X-.5*Tag.Width-11,Tag.At.Y+Tag.Drop-12.5,Tag.Width+22,25,
                Tag.Lit?Paper:Tint(Night,Tag.Drowned?.6:.86),7,4);
            Tags.Add(Tag);
        }
        for(double Shorter:{25000.,10000.})if(Bar*Scale>150.)Bar=Shorter;
        const double Unit=.2*Bar*Scale;
        Rect(Rule.X-1.5,Rule.Y-1.5,5*Unit+3,9,Tint(Night,.85));
        for(int K=0;K<5;++K)Rect(Rule.X+K*Unit,Rule.Y,Unit,6,K%2?Hue(0x5b6aa8):Paper);
    }

    UTexture2D* Enamel=H.Textures.FindRef(TEXT("Crests"));
    auto Badge=[&](int Subject,Point O,double Size,C Tone)
    {
        // Crests slide under the edge of the chart instead of popping.
        const double D=Size/Cartography::Bezel;
        const Point Corner=O-Point(.5*D,.5*D);
        const Point A(FMath::Max(Corner.X,X),FMath::Max(Corner.Y,Y));
        const Point B(FMath::Min(Corner.X+D,X+W),FMath::Min(Corner.Y+D,Y+W));
        if(A.X>=B.X || A.Y>=B.Y)return;
        const Point Cell(Subject%Cartography::Columns,Subject/Cartography::Columns);
        Pic(Enamel,A.X,A.Y,B.X-A.X,B.Y-A.Y,Tone,(Cell+(A-Corner)/D)/Cartography::Columns,(B-A)/(D*Cartography::Columns));
    };
    auto Castle=[&](Point Q,double Magnification,double Show)
    {
        const double D=Magnification;
        if(!Glass.Holds(Q,10.5*D))return;
        const C Brass=Tint(Sun,Show),Shadow=Tint(Night,Show),Light=Tint(Paper,Show);
        auto Brick=[&](double U,double V,double Wide,double High,C Dye)
        {
            Rect(Q.X+D*U,Q.Y+D*V,D*Wide,D*High,Dye);
        };
        Disk(Q.X,Q.Y,10.5*D,Shadow);
        Brick(-6.,-2.5,12,8.5,Brass);
        for(int I=-1;I<=1;++I)Brick(-1.5+I*4.5,-5.5,3.,3.,Brass);
        Brick(-6.,-2.5,12.,1.,Light);
        Disk(Q.X,Q.Y+2.*D,2.*D,Shadow);
        Brick(-2.,2.,4.,4.,Shadow);
    };
    auto Stud=[&](int Subject,Point Q,double Show)
    {
        if(!Glass.Holds(Q,8.))return;
        const double Radius=Subject<Cartography::Pins?7.:5.;
        Disk(Q.X,Q.Y,Radius,Tint(Night,Show));
        Disk(Q.X,Q.Y,.57*Radius,Tint(Sun,Show));
    };
    if(Big)
    {
        for(const FTag& Tag:Tags)
        {
            const float Show=Tag.Drowned?.6f:1.f;
            if(Tag.Subject>=Cartography::Pins){Castle(Tag.Crest,Tag.Lit?1.25:1.,Show);continue;}
            if(!Enamel){Stud(Tag.Subject,Tag.Crest,Show);continue;}
            const double Size=Tag.Size*(Tag.Lit?1.16:1.);
            Badge(Tag.Subject,Tag.Crest+Point(1.5,3.),Size,C(0,0,0,.42f*Show));
            Badge(Tag.Subject,Tag.Crest,Size,Tint(C::White,Show));
        }
        // The rose keeps to open sea, so it leaves once the chart leans in.
        const double Bloom=FMath::SmoothStep(400.,470.,Grain);
        if(Enamel && Bloom>0)Badge(Cartography::Rose,Point(X+W-72,Y+W-72),108,Tint(C::White,.94*Bloom));
        for(const FTag& Tag:Tags)
        {
            const double Under=Tag.At.Y+Tag.Drop;
            if(Tag.Subject<Cartography::Pins)Text(Tag.Name,Tag.At.X,Under,20,Tag.Lit?Night:Tag.Drowned?Tint(Soft,.8):Paper,Tall,Center);
            else if(!Tag.Name.IsEmpty())Text(Tag.Name,Tag.At.X,Under,18,Tag.Lit?Night:Tint(Sun,Tag.Drowned?.73:1.),Tall,Center);
        }
        for(int Axis=0;Axis<2;++Axis)for(int K=0;K<8;++K)
        {
            // Each letter sits over whatever part of its square is in view.
            const double Low=(Axis?Eye.X:Eye.Y)-.5*Span;
            const double A=FMath::Clamp((K-4)*50000.,Low,Low+Span),B=FMath::Clamp((K-3)*50000.,Low,Low+Span);
            if((B-A)*Scale<18.)continue;
            const double U=(.5*(A+B)-Low)*Scale;
            if(Axis)Text(FString::FromInt(8-K),X-17.5,Y+W-U,16,Soft,Bold,Center);
            else Text(FString::Chr(TCHAR('A'+K)),X+U,Y-17.5,16,Soft,Bold,Center);
        }
        Text(Metres(Bar),Rule.X+Bar*Scale+10,Rule.Y+3,17,Paper,Bold,Left,0,1.5);
        if(Bloom>0)Text(TEXT("N"),X+W-72,Y+W-134,19,Tint(Paper,Bloom),Tall,Center,0,1.5);
    }
    else for(int K=0;K<Towns.Num();++K)
    {
        // Inside a town the crest steps aside for its streets and doors.
        const auto& Town=Towns[K];
        const double Far=FMath::Max(FMath::SmoothStep(5000.,8500.,(Town.At-Stand).Size()),FMath::SmoothStep(1500.,4000.,Above));
        if(Far<=.01)continue;
        const double Show=Far*((Town.At-Zone.Center).Size()>Zone.Radius?.62:1.);
        if(K>=Cartography::Pins)Castle(Chart(Town.At),.84,Show);
        else if(Enamel)Badge(K,Chart(Town.At),23,Tint(C::White,Show));
        else Stud(K,Chart(Town.At),Show);
    }

    // A nearby parking spot is useful on foot. Never track a moving
    // opponent or clutter the island chart with the entire fleet.
    // Hover a seat count to see the matching parked fleet in practice.
    // Live matches only show usable vehicles on the small local map.
    const int Browse=Big && State.Practice?(Hot(TEXT("visit_car"))?1:Hot(TEXT("visit_runner"))?2:
        Hot(TEXT("visit_rover"))?4:0):0;
    if((!Big || Browse) && !Who->Ride && !Who->Gliding)
    {
        for(TActorIterator<ANightBuggy> It(Who->GetWorld());It;++It)
        {
            if(Browse?!It->Parked(Browse):(It->FreeSeat()==INDEX_NONE || It->HP<=0 || FMath::Abs(It->Speed())>30.f))continue;
            const Point Spot=Chart(Point(It->GetActorLocation()));
            if(!Glass.Holds(Spot,12.) || (Spot-Here).SizeSquared()<FMath::Square(15.))continue;
            const double U=Spot.X,V=Spot.Y;
            if(Browse)Disk(U,V,12.+1.15*sin(T*5.),Lime);
            Disk(U,V,10,Tint(Night,.86));
            Box(U-6.4,V-1.7,12.8,4.8,Sea,1.35);
            Line({U-4.,V-1.},{U-2.,V-4.},1.6,Sea);
            Line({U-2.,V-4.},{U+2.,V-4.},1.6,Sea);
            Line({U+2.,V-4.},{U+4.,V-1.},1.6,Sea);
            for(double Axle:{-4.,4.})
            {
                Disk(U+Axle,V+3.,2.35,Night);
                Disk(U+Axle,V+3.,1.43,Paper);
            }
        }
    }
    // Only public signals. No unreleased parachutes, opened prizes,
    // opponents or other private player state leaks onto this chart.
    for(TActorIterator<ANightEvent> It(P.GetWorld());It;++It)
    {
        using K=ENightEvent;
        if(!It->VisibleOnChart() || It->Kind==K::Station)continue;
        const auto Position=Chart(Point(It->GetActorLocation()));
        const bool Train=It->Kind==K::Coach,Drop=It->Kind==K::Airdrop,Convoy=It->Kind==K::Caravan;
        const bool Prize=Drop || Convoy || Train;
        const double Size=Prize?(Big?12.:10.):Big?7.:8.;
        if(!Glass.Holds(Position,Size+1.) || (!Planning && (Position-Here).SizeSquared()<FMath::Square(14.)))continue;
        const double A=Position.X,B=Position.Y;
        if(Prize)Glass.Ring(Position,Size+4.+1.7*sin(T*4.),1.6,Tint(Drop?Sun:Train?Sea:Red,.82));
        Disk(A,B,Size,Tint(Night,.94));
        if(Train)
        {
            Box(A-6.,B-7.,12.,12.,Sea,2.8);
            Box(A-4.,B-5.,8.,4.4,Night,1.);
            for(int SideRail:{-1,1})
            {
                Disk(A+SideRail*3.,B+2.,1.4,Paper);
                Line({A+SideRail*3.,B+5.},{A+SideRail*5.,B+8.},1.4,Sea);
            }
        }
        else if(Drop || Convoy)
        {
            const C Accent=Drop?Sun:Red;
            Box(A-6.,B-1.,12.,8.,Accent,1.6);
            Box(A-6.,B+1.,12.,1.6,Night);
            Box(A-1.1,B-.2,2.2,4.9,Paper);
            if(Drop)
            {
                Disk(A,B-4.,5.,Sun);
                Box(A-5.,B-4.,10.,3.,Night);
            }
            else for(int K0:{-1,1})Line({A+K0*4.,B-3.},{A+K0*6.,B-8.},2.3,Sun);
        }
        else if(It->Kind==K::Garage)
        {
            Line({A-3.8,B+4.},{A+2.,B-1.9},2.6,Sea);
            Disk(A+2.,B-2.,3.2,Sea);
            Disk(A+3.5,B-3.6,2.1,Night);
        }
        else if(It->Kind==K::Cavern)
        {
            const C Ink=Hue(0xcf96ff);
            Tri({A-5.,B+3.},{A,B-5.},{A+5.,B+3.},Ink,Ink,Ink);
            Disk(A,B+2.,1.9,Night);
        }
    }
    // The player goes on last. Nothing on the chart may sit above them.
    const double Yaw=FMath::DegreesToRadians(Who->Sight().Yaw);
    const Point F(sin(Yaw),-cos(Yaw)),Side(-F.Y,F.X);
    constexpr int Rays=8;
    for(int K=0;!Planning && K<Rays;++K)
    {
        auto Ray=[&](int J)
        {
            const double A=1.1*(double(J)/Rays-.5);
            return F*cos(A)+Side*sin(A);
        };
        auto Glow=[](int J){return Tint(Lime,.5*(1.-FMath::Square(2.*J/Rays-1.)));};
        const double Heel=Big?9.:6.,Look=Big?66.:40.;
        const Point A=Ray(K),B=Ray(K+1);
        Glass.Patch({Here+A*Heel,Glow(K)},{Here+B*Heel,Glow(K+1)},{Here+B*Look,Tint(Lime,0)},{Here+A*Look,Tint(Lime,0)});
    }
    // Offset a nearby beacon so the player arrow cannot cover its symbol.
    int ActiveRelays=0;
    for(const auto& Ping:State.RelicSignals)
    {
        const Point At=Chart(FVector2D(Ping));
        if(At.X>X+12 && At.X<X+W-12 && At.Y>Y+12 && At.Y<Y+W-12)
            Sign(Star,At.X,At.Y,23,Red);
    }
    if(Who->Hunt && Zone.Stage>1)
        for(const auto& Post:Who->Hunt->Sites)
        {
            if(!Post->Activated || !Post->Stealth() || Post->Claim>=0)continue;
            ++ActiveRelays;
            const Point Site=Chart(FVector2D(Post->Home));
            if(Site.X<X+16 || Site.X>X+W-16 || Site.Y<Y+16 || Site.Y>Y+W-16)continue;
            Point BadgeAt=Site;
            if((Site-Here).SizeSquared()<36.*36.)
            {
                BadgeAt+=Point(Site.X>X+.5*W?-32.:32.,Site.Y>Y+.5*W?-26.:26.);
                Line(Site,BadgeAt,4,Night);
                Line(Site,BadgeAt,2,Sun);
            }
            Disk(BadgeAt.X,BadgeAt.Y,14,Night);
            Sign(Star,BadgeAt.X,BadgeAt.Y,21,Sun);
            Glass.Ring(BadgeAt,15,2,Sun);
        }
    if(Big)
    {
        const double Beat=FMath::Frac(T*.6);
        Glass.Ring(Here,11.+24.*Beat,2.,Tint(Lime,.7*(1.-Beat)));
    }
    auto Needle=[&](Point O,double D,C Tone)
    {
        const Point Tip=O+F*(D*1.45),Tail=O-F*(D*.5);
        const Point A=O-F*D+Side*(D*.94),B=O-F*D-Side*(D*.94);
        Tri(Tip,A,Tail,Tone,Tone,Tone);
        Tri(Tip,Tail,B,Tone,Tone,Tone);
        Line(Tip,A,.6,Tone);Line(A,Tail,.6,Tone);
        Line(Tail,B,.6,Tone);Line(B,Tip,.6,Tone);
    };
    if(!Planning)
    {
        Needle(Here,Big?12.5:9.2,Night);
        Needle(Here,Big?8.8:6.2,Lime);
    }
    auto Chevron=[&](Point To,C Tone)
    {
        const Point O=Glass.Toward(Here,To,10.),D=(To-Here).GetSafeNormal(),N(-D.Y,D.X);
        for(double Pad:{2.4,0.})
        {
            const C Coat=Pad>0?Night:Tone;
            Tri(O+D*(6.+1.4*Pad),O+N*(4.+Pad)-D*(7.+.5*Pad),O-N*(4.+Pad)-D*(7.+.5*Pad),Coat,Coat,Coat);
        }
    };
    if(!Big && Outside && !Glass.Holds(Gate,4.))Chevron(Gate,Hurry);
    const auto* Known=State.FindSeat(Book.PlayerId);
    for(TActorIterator<ANightAmbulance> Van(P.GetWorld());Van;++Van)
    {
        const auto Spot=Chart(Point(Van->GetActorLocation()));
        const bool Live=Van->Active();
        if(!Glass.Holds(Spot,Live?14.:9.))continue;
        const double Size=Live?11.:Big?7.5:6.;
        const auto Tone=Live?Sun:Van->Wait()>0?Soft:Sea;
        if(Live)Arc(Spot.X,Spot.Y,Size+4.,Tint(Sun,.85),0,Van->Progress(),2.8);
        else if(const float LeftSec=Van->Wait();LeftSec>0.f && Glass.Holds(Spot,Size+6.))
        {
            Arc(Spot.X,Spot.Y,Size+3.7,Tint(Night,.93),0,1.,3.5);
            Arc(Spot.X,Spot.Y,Size+3.7,Sea,0,ANightAmbulance::Charge(LeftSec),2.7);
        }
        Disk(Spot.X,Spot.Y,Size,Night);
        Sign(Heal,Spot.X,Spot.Y,1.52*Size,Tone);
    }
    if(!Planning && Known && Known->Team)
        for(TActorIterator<ANightToken> It(P.GetWorld());It;++It)
        {
            if(!It->ForSquad(Book.PlayerId))continue;
            const auto Dot=Chart(Point(It->Position()));
            const double Size=Big?12.:8.;
            if(!Glass.Holds(Dot,Size+1.))continue;
            Disk(Dot.X,Dot.Y,Size,Sun);
            Disk(Dot.X,Dot.Y,Size*.8,Night);
            Sign(Heal,Dot.X,Dot.Y,Size*1.24,Sea);
            if(Big && Glass.Holds(Dot,38.))
                Text(TEXT("TOKEN"),Dot.X,Dot.Y-22.,16,Sea,Tall,Center,88,2);
        }
    if(!Planning && Known && Known->Team)
        for(TActorIterator<ANightFighter> It(P.GetWorld());It;++It)
        {
            if(*It==Who || It->Bot || !It->Alive() || !State.Squad(Book.PlayerId,It->User))continue;
            const auto Dot=Chart(Point(It->GetActorLocation()));
            if(!Glass.Holds(Dot,7.))continue;
            Disk(Dot.X,Dot.Y,Big?8.:5.5,Night);
            if(It->Downed)Sign(Heal,Dot.X,Dot.Y,Big?13.:9.,Red);
            else Disk(Dot.X,Dot.Y,Big?5.5:3.5,SignalColor(It->User));
        }
    if(!Planning && Who->HasWildlifeTracker())
    {
        const float TimeNow=Who->Now();
        for(const FNightTrackedMark& Mark:Who->TrackedMarks)
        {
            const float Left=Mark.ExpiresAt-TimeNow;
            if(Left<=0.f)continue;
            const Point Dot=Chart(Point(Mark.Location));
            const float Alpha=FMath::Clamp(Left/3.f,.25f,1.f);
            if(!Glass.Holds(Dot,8.))
            {
                if(!Big)Chevron(Dot,Tint(Red,Alpha));
                continue;
            }
            const double Size=Big?7.5:5.5;
            const double Pulse=FMath::Frac(T*1.1);
            Glass.Ring(Dot,Size+2.5+(Big?12.:8.)*Pulse,Big?2.:1.5,Tint(Red,.75f*(1.f-float(Pulse))*Alpha));
            Disk(Dot.X,Dot.Y,Size+2.,Tint(Night,.92f*Alpha));
            Disk(Dot.X,Dot.Y,Size,Tint(Red,Alpha));
            Disk(Dot.X,Dot.Y,Size*.36,Tint(Paper,Alpha));
        }
    }
    // Route the label rather than moving the tip. Adjacent or identical
    // squad drops must still let every player find their own choice.
    const bool Group=Known && Known->Team && State.Roster.ContainsByPredicate(
        [&](const auto& Peer){return Peer.User!=Book.PlayerId && State.Squad(Book.PlayerId,Peer.User);});
    auto SquadBadge=[&](Point At,int N,C Tone)
    {
        Disk(At.X,At.Y,15.,Night);
        Disk(At.X,At.Y,12.5,Tone);
        Text(FString::FromInt(N+1),At.X,At.Y,21,Night,Tall,Center,16.);
    };
    struct FLeader {Point Tip,Label;int N;C Tone;};
    TArray<FLeader,TInlineAllocator<4>> Pins;
    auto PlacePin=[&](const FString& Owner,Point Dot)
    {
        const C Tone=SignalColor(Owner);
        if(!Glass.Holds(Dot,7.)){Chevron(Dot,Tone);return;}
        if(const auto* B=P.Signals.Find(Owner);B && B->Chosen)
        {
            const double Beat=P.Time()-B->RaisedAt;
            if(Beat>=0. && Beat<1.15)for(double Farther:{0.,.28})
            {
                const double Phase=(Beat-Farther)/.87;
                const double Ring=9.+(Big?51.:26.)*Phase;
                if(Phase>=0. && Phase<1. && Glass.Holds(Dot,Ring+3.))
                    Arc(Dot.X,Dot.Y,Ring,Tint(Tone,.96*(1.-Phase)),0.,1.,3.);
            }
        }
        if(Big && Group)
        {
            Pins.Add({Dot,Dot,SignalIndex(Owner),Tone});
            return;
        }
        Disk(Dot.X,Dot.Y,Big?10.:6.,Night);
        Disk(Dot.X,Dot.Y,Big?6.5:4.,Tone);
        if(Big)
        {
            Sign(Pin,Dot.X,Dot.Y-19,41,Night);
            Sign(Pin,Dot.X,Dot.Y-19,36,Tone);
        }
    };
    if(Group)
    {
        for(const auto& Seat:State.Roster)
        {
            if(!State.Squad(Book.PlayerId,Seat.User))continue;
            if(const auto* B=P.Signals.Find(Seat.User); B && (Big || !NightRules::GroundMarker(Stand,B->Spot)))
                PlacePin(Seat.User,Chart(B->Spot));
        }
    }
    else if(P.HasMark && (Big || !NightRules::GroundMarker(Stand,P.Mark)))PlacePin(Book.PlayerId,Flag);
    for(int I=0;I<Pins.Num();++I)
    {
        auto& Marker=Pins[I];
        double Best=DBL_MAX;
        // Prefer a short line above the site, then either side or below.
        for(double Reach:{29.,43.,60.,82.})
            for(int Turn:{0,1,-1,2,-2,3,-3,4,-4,5,-5,6,-6,7,-7,8})
            {
                const double Theta=Turn*UE_DOUBLE_PI/8.;
                const Point Candidate=Marker.Tip+Point(sin(Theta),-cos(Theta))*Reach;
                if(!Glass.Holds(Candidate,16.))continue;
                double Cost=Reach+FMath::Abs(Turn)*3.;
                for(int Other=0;Other<Pins.Num();++Other)
                {
                    if(Other==I)continue;
                    if((Candidate-Pins[Other].Tip).SizeSquared()<24.*24.)Cost+=500.;
                    if(Other>=I)continue;
                    if((Candidate-Pins[Other].Label).SizeSquared()<33.*33.)Cost+=5000.;
                    const Point A=Pins[Other].Label-Marker.Tip,D=Candidate-Marker.Tip;
                    if((A-D*FMath::Clamp((A|D)/D.SizeSquared(),0.,1.)).SizeSquared()<17.*17.)Cost+=900.;
                }
                for(const auto& Tag:Tags)
                {
                    const auto Delta=Candidate-Tag.At;
                    if(!Tag.Name.IsEmpty() && FMath::Abs(Delta.X)<.5*Tag.Width+18. && FMath::Abs(Delta.Y-Tag.Drop)<26.)Cost+=65.;
                }
                if(Cost<Best){Best=Cost;Marker.Label=Candidate;}
            }
        Glass.Stroke(Marker.Tip,Marker.Label,6.,Night);
        Glass.Stroke(Marker.Tip,Marker.Label,3.4,Marker.Tone);
    }
    for(const auto& Marker:Pins)
    {
        Disk(Marker.Tip.X,Marker.Tip.Y,7.,Night);
        Disk(Marker.Tip.X,Marker.Tip.Y,4.5,Marker.Tone);
    }
    for(const auto& Marker:Pins)SquadBadge(Marker.Label,Marker.N,Marker.Tone);

    if(!Big)
    {
        const double Bottom=Y+W+11;
        if(P.MiniHeld)
        {
            Box(X-4,Y-32,W+8,28,Tint(Night,.94),6);
            Text(Metres(Span),X+5,Y-18,16,Sea,Bold,Left,65);
            Text(Panning?TEXT("Drag pan  ·  M3 ping"):TEXT("Scroll zoom  ·  M3 ping"),X+W-5,Y-18,14,Paper,Bold,Right,W-78);
        }
        Cut(X+.5*W-9,Y-4,18,17,Tint(Night,.92),0,4);
        Box(X-3,Bottom+31,W+6,42,Tint(Night,.76),10);
        if(State.Practice)
        {
            Text(TEXT("N"),X+.5*W,Y+4.5,15,Paper,Tall,Center);
            Text(AreaName.ToUpper(),X+W*.5,Bottom+10,21,Paper,Tall,Center,W+18,2);
            Text(TEXT("PRACTICE"),X+10,Bottom+52,21,Lime,Tall,Left,86);
            Text(TEXT("M   TRAVEL"),X+W-10,Bottom+52,21,Paper,Tall,Right,91);
            return;
        }
        Sign(Storm,X+18,Bottom+52,24,TideHue);
        // Leave room for the full solo field between the clock and the crosshair.
        Sign(People,X+101,Bottom+52,22,Sea);
        Sign(Target,X+167,Bottom+52,21,Red);
        Text(TEXT("N"),X+.5*W,Y+4.5,15,Paper,Tall,Center);
        Text(AreaName.ToUpper(),X+W*.5,Bottom+10,21,Paper,Tall,Center,W+18,2);
        Text(NightRules::Clock(Zone.Left),X+36,Bottom+52,20,Paper,Bold,Left,47);
        Text(FString::FromInt(State.Alive),X+117,Bottom+52,20,Paper,Bold,Left,34);
        Text(FString::FromInt(Who->Takedowns),X+182,Bottom+52,20,Paper,Bold,Left,24);
        // The next circle is often off this chart, so say how far there is to
        // run and how long that takes.
        if(Need>0)Text(FString(Zone.NextRadius>0?TEXT("NEXT ZONE   "):TEXT("CENTER   "))+Metres(Need)+TEXT("   ")+Jog(Need),X+W*.5,Bottom+89,19,Hurry,Tall,Center,W+18,2);
        return;
    }

    // The column answers in the order it is asked: where am I, how long is
    // left, how far is it.
    const double CX=Planning?1060.:1096.,CW=Planning?338.:254.,End=CX+CW;
    if(Planning)
    {
        const bool Custom=Shared && Shared->Chosen;
        const double TimeLeft=FMath::Clamp(double(State.UntilLaunch()),0.,8.);
        const C Counter=TimeLeft>2.?Lime:Sun;
        const double Beat=FMath::Frac(TimeLeft);
        Sign(People,CX+13,Y+13,24,Sea);
        Text(FString::Printf(TEXT("%d PLAYERS    /    LANTERN SHOALS"),State.Field),CX+37,Y+13,22,Sea,Tall,Left,CW-38);
        Text(CanPick?TEXT("CHOOSE"):TEXT("SQUAD"),CX-2,Y+85,87,Paper,Tall,Left,CW);
        Text(CanPick?(Group?TEXT("TEAM DROP"):TEXT("YOUR DROP")):TEXT("DROP"),CX-2,Y+159,83,Lime,Tall,Left,CW);
        Box(CX,Y+215,CW,76,Tint(Night,.76),12);
        Sign(Timer,CX+30,Y+252,28,Counter);
        Text(TEXT("LAUNCH IN"),CX+54,Y+252,30,Paper,Tall);
        Text(FString::FromInt(FMath::Max(1,FMath::CeilToInt(TimeLeft))),End-20,Y+251,53.+4.*Beat,Counter,Tall,Right);
        Box(CX,Y+298,CW,5,Tint(Paper,.15),2.);
        if(TimeLeft>.1)Box(CX,Y+298,CW*TimeLeft/8.,5,Counter,2.);
        Text(Custom?(Group?TEXT("PARTY DROP"):TEXT("YOUR PICK")):TEXT("SUGGESTED DROP"),CX,Y+348,23,Soft,Tall);
        Sign(Pin,CX+14,Y+387,29,Mine);
        Text(AreaName.ToUpper(),CX+39,Y+387,34,Paper,Tall,Left,CW-91.);
        Text(Reference(Stand),End,Y+387,28,Mine,Tall,Right);
        Rect(CX,Y+420,CW,Hair,Tint(Paper,.2));
        int Row=0;
        for(const auto& Seat:State.Roster)
        {
            if(!State.Squad(Book.PlayerId,Seat.User))continue;
            const C Tone=SignalColor(Seat.User);
            const double At=Y+453+Row*42.;
            const bool Own=Seat.User==Book.PlayerId;
            SquadBadge(Point(CX+14,At),SignalIndex(Seat.User),Tone);
            Text(Seat.Alias,CX+39,At,21,Paper,Bold,Left,CW-164);
            if(DropCaptain && Seat.User==DropCaptain->User && Group)
            {
                Sign(Crown,End-91,At,21,Sun);
                Text(Own?TEXT("YOU LEAD"):TEXT("LEADER"),End,At,20,Sun,Tall,Right);
            }
            else if(Own)Text(TEXT("YOU"),End,At,20,Tone,Tall,Right);
            ++Row;
        }
        if(CanPick)
        {
            Text(Panning?TEXT("Drag to pan. M3 picks a drop."):(Group?TEXT("Pick a spot for your party."):TEXT("Click the map to choose a spot.")),CX,Y+644,20,Paper,Bold,Left,CW);
            Text(TEXT("Water picks move to dry land."),CX,Y+674,19,Soft,Bold,Left,CW);
            Button(TEXT("drop.reset"),TEXT("USE SUGGESTED DROP"),CX,Y+W-63,CW,63,false,Replay,Custom);
        }
        else if(DropCaptain)
        {
            Text(TEXT("YOUR PARTY LEADER"),CX,Y+647,21,Soft,Tall);
            Text(DropCaptain->Alias,CX,Y+683,26,Sun,Bold,Left,CW);
            Text(TEXT("Picks one spot for the squad."),CX,Y+722,19,Paper,Bold,Left,CW);
        }
    }
    else if(State.Practice)
    {
        Text(TEXT("ISLAND PRACTICE"),CX,Y+36,39,Paper,Tall,Left,CW-52);
        Small(TEXT("back"),Close,End-24,Y+36,47);
        Sign(Player,CX+13,Y+83,26,Lime);
        Text(AreaName,CX+36,Y+83,22,Paper,Bold,Left,172);
        Text(Reference(Stand),End,Y+83,26,Lime,Tall,Right);
        Text(TEXT("TRAVEL TO A FORT"),CX,Y+122,23,Sea,Tall,Left,CW);
        for(int I=0;I<NightDestinations::FortCount;++I)
        {
            const double Row=Y+134.+I*32.;
            const FString Key=FString::Printf(TEXT("fort.%d"),I);
            const bool Hover=Hot(Key);
            Tap(Key,CX,Row,CW,30.);
            Box(CX,Row,CW,30.,Hover?Hue(0x34558d):Tint(Night,.71),5.);
            Text(FString::FromInt(I+1),CX+15,Row+15,21,Lime,Tall,Center);
            Text(NightDestinations::Name(40+I,0),CX+36,Row+15,20,Paper,Bold,Left,CW-58);
            Sign(Arrow,End-18,Row+15,16,Hover?Lime:Soft);
        }
        Text(TEXT("VEHICLES"),CX,Y+413,23,Sea,Tall,Left,126.);
        Button(TEXT("rain"),State.PracticeRain?TEXT("Clear"):TEXT("Storm"),CX+134,Y+393,120,37,false,Storm);
        auto Garage=[&](const TCHAR* Key,int Index,const TCHAR* Model,const TCHAR* Count)
        {
            const double Start=CX+87.*Index;
            const bool Hover=Hot(Key);
            Tap(Key,Start,Y+434,80.,56.);
            Box(Start,Y+434,80.,56.,Hover?Hue(0x34558d):Tint(Night,.78),6.);
            Text(Model,Start+40,Y+451,19,Paper,Bold,Center,74.);
            Text(Count,Start+40,Y+474,18,Hover?Lime:Sea,Tall,Center,72.);
        };
        Garage(TEXT("visit_car"),0,TEXT("Buggy"),TEXT("1 SEAT"));
        Garage(TEXT("visit_runner"),1,TEXT("Runner"),TEXT("2 SEATS"));
        Garage(TEXT("visit_rover"),2,TEXT("Rover"),TEXT("4 SEATS"));
        const auto* Run=State.Island?NightDestinations::NextWall(*State.Island):nullptr;
        const bool RunHover=Run && Hot(TEXT("wall_run"));
        if(Run)Tap(TEXT("wall_run"),CX,Y+496,132.,39.);
        Box(CX,Y+496,132.,39.,RunHover?Hue(0x34558d):Tint(Night,.78),6.);
        Text(TEXT("B"),CX+15,Y+515,22,Run?Lime:Soft,Tall,Center);
        const FString RunTitle=Run?FString::Printf(TEXT("Wall run  %d/4"),Run->Number):FString(TEXT("Wall run"));
        Text(Run?RunTitle:TEXT("Cleared"),CX+28,Y+515,20,Run?Paper:Soft,Bold,Left,97.);
        const bool JumpHover=Hot(TEXT("roof_jump"));
        Tap(TEXT("roof_jump"),CX+139,Y+496,CW-139.,39.);
        Box(CX+139,Y+496,CW-139.,39.,JumpHover?Hue(0x34558d):Tint(Night,.78),6.);
        Text(TEXT("J"),CX+154,Y+515,22,Lime,Tall,Center);
        Text(TEXT("Roof jump"),CX+167,Y+515,20,Paper,Bold,Left,CW-173.);
        if(RunHover)
        {
            const Point A=Chart(Run->Start),B=Chart(Run->Mark());
            Glass.Stroke(A,B,7.,Tint(Night,.8));
            Glass.Stroke(A,B,3.,Lime);
            Disk(A.X,A.Y,13.,Night);
            Disk(A.X,A.Y,9.,Lime);
            Disk(B.X,B.Y,5.,Sun);
        }
        Text(TEXT("SNOWCAP PASS"),CX,Y+555,23,Sea,Tall,Left,CW);
        auto PassButton=[&](const FString& Key,double LeftEdge,double Width,const TCHAR* Digit,const TCHAR* Label)
        {
            const bool Hover=Hot(Key);
            Tap(Key,LeftEdge,Y+574,Width,46.);
            Box(LeftEdge,Y+574,Width,46.,Hover?Hue(0x34558d):Tint(Night,.78),6.);
            Text(Digit,LeftEdge+15,Y+597,22,Lime,Tall,Center);
            Text(Label,LeftEdge+30,Y+597,20,Paper,Bold,Left,Width-37.);
            if(!Hover)return;
            const bool Up=Key==TEXT("pass_up");
            const Point A=Chart(FVector2D(Up?NightDestinations::SnowFoot:NightDestinations::SnowCrest));
            const Point B=Chart(FVector2D(Up?NightDestinations::SnowCrest:NightDestinations::SnowFoot));
            Glass.Stroke(A,B,9.,Tint(Night,.8));
            Glass.Stroke(A,B,4.,Lime);
            Glass.Trail(A,B,4.,4.,5.,T*12.,Paper);
            Disk(A.X,A.Y,9.,Night);
            Disk(A.X,A.Y,6.,Lime);
            Disk(B.X,B.Y,8.,Night);
            Disk(B.X,B.Y,5.,Sun);
        };
        PassButton(TEXT("pass_up"),CX,116.,TEXT("9"),TEXT("Drive up"));
        PassButton(TEXT("pass_down"),CX+123.,CW-123.,TEXT("0"),TEXT("Slide down"));
        const FString Hint=JumpHover?TEXT("BUGGY   ·   W + SHIFT"):RunHover?TEXT("FULL ROVER   ·   HOLD W"):
            P.HasMark?Reference(P.Mark)+TEXT("    ")+Metres((Stand-P.Mark).Size()):
            FString(Panning?TEXT("DRAG TO PAN  ·  M3 TO MARK"):TEXT("CLICK THE MAP TO MARK"));
        Text(Hint,CX,Y+641,21,Sun,Tall,Left,CW);
        Button(TEXT("visit_mark"),TEXT("Travel to mark"),CX,Y+660,CW,44,false,Pin,P.HasMark);
        Button(TEXT("back"),TEXT("ESC   RETURN"),CX,Y+W-64,CW,64,true,Back);
    }
    else
    {
        if(Group)
        {
            const double LeftEdge=X-224.;
            Text(TEXT("SQUAD PINS"),LeftEdge,Y+30.,30,Paper,Tall);
            int Row=0;
            for(const auto& Seat:State.Roster)
            {
                if(!State.Squad(Book.PlayerId,Seat.User))continue;
                const auto* Beacon=P.Signals.Find(Seat.User);
                const double At=Y+90.+Row++*86.;
                const C Tone=SignalColor(Seat.User);
                SquadBadge(Point(LeftEdge+14,At),SignalIndex(Seat.User),Tone);
                Text(Seat.User==Book.PlayerId?TEXT("You"):Seat.Alias,LeftEdge+37,At,21,Paper,Bold,Left,144.);
                Text(Beacon?Reference(Beacon->Spot)+TEXT("   ")+Metres((Beacon->Spot-Stand).Size()):FString(TEXT("No pin")),
                     LeftEdge+37,At+27.,19,Beacon?Tone:Soft,Bold,Left,144.);
            }
        }
        const double Lead=Zone.Radius-(Stand-Zone.Center).Size();
        Rect(CX,Y+118,CW,Hair,Tint(Paper,.26));
        Box(CX-14,Y+176,CW+28,186,Tint(Night,.62),13);
        for(int K=0;K<7;++K)
        {
            // One pip per stage. The current one fills as its wall closes.
            const double U=CX+K*36.9;
            const bool Current=K+1==Zone.Stage;
            Rect(U,Y+225,32.6,6,K+1<Zone.Stage?Lilac:Tint(Paper,Current?.4+.12*sin(T*4.):.17));
            if(Current && Zone.Moving)Rect(U,Y+225,32.6*Zone.Progress,6,Lilac);
        }
        Arc(CX+13,Y+390,10,Paper,0,1,3);
        Arc(CX+13,Y+440,10,Lilac,0,1,3);
        Rect(CX,Y+552,CW,Hair,Tint(Paper,.26));
        Sign(Player,CX+13,Y+146,26,Lime);
        Sign(Storm,CX+13,Y+203,28,TideHue);
        Sign(Pin,CX+13,Y+478,27,Mine);
        Sign(People,CX+13,Y+580,27,Sea);
        Sign(Target,CX+137,Y+580,26,Red);

        Text(TEXT("LANTERN"),CX,Y+27,58,Paper,Tall);
        Text(TEXT("SHOALS"),CX,Y+79,58,Paper,Tall);
        Text(AreaName,CX+36,Y+146,22,Paper,Bold,Left,172);
        Text(Reference(Stand),End,Y+146,26,Lime,Tall,Right);
        Text(TEXT("TIDE"),CX+36,Y+203,30,Paper,Tall);
        Text(FString::Printf(TEXT("Stage %d"),Zone.Stage),End,Y+203,21,TideHue,Bold,Right);
        Text(Zone.Moving?TEXT("Moving now · stops in"):TEXT("Starts moving in"),CX,Y+257,21,Soft);
        Text(NightRules::Clock(Zone.Left),CX,Y+309,64,Paper,Tall);
        Text(Zone.NextRadius>0?TEXT("Next safe zone"):TEXT("Final center"),CX+36,Y+390,20,Paper,Bold,Left,150);
        Text(Need>0?Metres(Need):FString(TEXT("INSIDE")),End,Y+390,25,Need>0?Paper:Lime,Tall,Right);
        if(Need>0)Text(Jog(Need)+TEXT(" at a run"),End,Y+412,17,Effort>.7*Grace?Hurry:Soft,Bold,Right);
        Text(TEXT("Tide"),CX+36,Y+440,20,Lilac);
        Text(Lead>0?Metres(Lead):FString(TEXT("IN IT")),End,Y+440,25,Lead>0?Paper:Red,Tall,Right);
        Text(TEXT("Waypoint"),CX+36,Y+478,20,Mine);
        if(P.HasMark)
        {
            const double Gap=(P.Mark-Stand).Size();
            Text(Metres(Gap),End,Y+478,25,Paper,Tall,Right);
            Text(Reference(P.Mark)+TEXT("   ")+Jog(Gap)+TEXT(" at a run"),End,Y+500,17,Soft,Bold,Right);
        }
        if(Forecast)Text(FString::Printf(TEXT("STEALTH   /   STAGE %d"),Early.Stage),CX,Y+529,22,Sun,Tall,Left,CW);
        else if(ActiveRelays)
        {
            Sign(Star,CX+12,Y+529,20,Sun);
            Text(ActiveRelays==1?TEXT("1 ACTIVE RELAY"):TEXT("2 ACTIVE RELAYS"),CX+36,Y+529,22,Sun,Tall,Left,CW-36);
        }
        else Text(Panning?TEXT("DRAG TO PAN  ·  M3 TO PING"):TEXT("CLICK TO PLACE A WAYPOINT"),CX,Y+529,22,Lime,Tall,Left,CW);
        Text(FString::FromInt(State.Alive),CX+36,Y+580,30,Paper,Tall);
        Text(FString::FromInt(Who->Takedowns),CX+160,Y+580,30,Paper,Tall);
        Small(TEXT("back"),Close,End-24,Y+24,47);
        Button(TEXT("remove_mark"),TEXT("Clear point"),CX,Y+612,CW,50,false,-1,P.HasMark);
        Button(TEXT("back"),TEXT("ESC   RETURN"),CX,Y+W-64,CW,64,true,Back);
    }

    // Read a square, a distance and the lie of the land off the chart before
    // committing to a mark. The glass shows the spot under the pointer at the
    // corner chart's scale, so it has nothing to add once this chart is close.
    const Point Spot(Eye.X+(Y+.5*W-M.Y)*Grain,Eye.Y+(M.X-X-.5*W)*Grain);
    const bool Legal=Pointing && NightRules::CanMark(Spot);
    const FTextureResource* Lens=Closeup?Closeup->GetResource():nullptr;
    const double Seen=Cartography::Loupe.Follow(M,T,Legal && Lens && !H.ChartView.Pinned && Grain>215.);
    if(!Legal)return;
    Tri({M.X-6,Y-12},{M.X+6,Y-12},{M.X,Y-3},Lime,Lime,Lime);
    Tri({X-12,M.Y-6},{X-3,M.Y},{X-12,M.Y+6},Lime,Lime,Lime);
    const double Trek=(Spot-Stand).Size();
    if(Seen<.02 || !Lens)
    {
        const FString Caption=Reference(Spot)+TEXT("   ")+Metres(Trek);
        const double Width=Measure(Caption,18,Bold).X+24;
        const double U=FMath::Min(M.X+18,X+W-Width-8),V=FMath::Max(M.Y-40,Y+8);
        Cut(U,V,Width,29,Tint(Night,.92),5,5);
        Text(Caption,U+12,V+14.5,18,Paper,Bold);
        return;
    }

    constexpr double Unit=Cartography::FootScale;
    constexpr int Slices=72;
    const double Rim=Cartography::FLoupe::Radius*(.86+.14*Seen);
    auto Spoke=[](int K){const double A=K*UE_DOUBLE_TWO_PI/Slices;return Point(sin(A),-cos(A));};
    // Where a place in the world falls, measured from the pointer.
    auto Focus=[&](Point World){return Point(World.Y-Spot.Y,Spot.X-World.X)/Unit;};
    Disk(M.X,M.Y+2.,Rim+6.,Tint(Night,.8*Seen));
    Flush();
    TArray<FCanvasUVTri> Fan;
    Fan.Reserve(Slices);
    for(int K=0;K<Slices;++K)
    {
        auto Sample=[&](Point D){return Point(.5+(Spot.Y+D.X*Unit)/Breadth,.5-(Spot.X-D.Y*Unit)/Breadth);};
        const Point A=Spoke(K)*Rim,B=Spoke(K+1)*Rim;
        FCanvasUVTri& Slice=Fan.AddDefaulted_GetRef();
        Slice.V0_Pos=Map(M);Slice.V1_Pos=Map(M+A);Slice.V2_Pos=Map(M+B);
        Slice.V0_UV=Sample(Point(0,0));Slice.V1_UV=Sample(A);Slice.V2_UV=Sample(B);
        Slice.V0_Color=Slice.V1_Color=Slice.V2_Color=Tint(C::White,Seen);
    }
    FCanvasTriangleItem Disc(Fan,Lens);
    Disc.BlendMode=SE_BLEND_Translucent;
    Canvas.DrawItem(Disc);

    // The tide reaches into the glass as well, ray by ray from the pointer.
    const Point Core=Focus(Zone.Center);
    const double Bank=Zone.Radius/Unit;
    auto Dry=[&](Point D)
    {
        const double Middle=Core|D,Under=Middle*Middle-Core.SizeSquared()+Bank*Bank;
        if(Under<=0)return Point(Rim,Rim);
        const double Half=FMath::Sqrt(Under);
        return Point(FMath::Clamp(Middle-Half,0.,Rim),FMath::Clamp(Middle+Half,0.,Rim));
    };
    for(int K=0;K<Slices;++K)
    {
        const Point A=Spoke(K),B=Spoke(K+1),From=Dry(A),To=Dry(B);
        const C Veil=Tint(Violet,.5*Seen);
        if(From.X>0 || To.X>0)Tri(M,M+A*From.X,M+B*To.X,Veil,Veil,Veil);
        if(From.Y<Rim || To.Y<Rim)Quad(M+A*From.Y,M+A*Rim,M+B*Rim,M+B*To.Y,Veil);
    }
    // Only the part of a circle that crosses the glass is drawn.
    auto Bow=[&](Point O,double Radius,double Weight,C Tone)
    {
        const double D=O.Size();
        if(Radius<=0 || D-Radius>Rim || Radius-D>Rim)return;
        double Half=.5;
        if(D+Radius>Rim)Half=FMath::Acos((D*D+Radius*Radius-Rim*Rim)/(2.*D*Radius))/UE_DOUBLE_TWO_PI;
        const double Bearing=atan2(-O.X,O.Y)/UE_DOUBLE_TWO_PI;
        Arc(M.X+O.X,M.Y+O.Y,Radius,Tint(Night,.5*Seen),Bearing-Half,Bearing+Half,Weight+3.);
        Arc(M.X+O.X,M.Y+O.Y,Radius,Tint(Tone,Seen),Bearing-Half,Bearing+Half,Weight);
    };
    Bow(Core,Bank,3.6,Lilac);
    Bow(Focus(Zone.Next),Zone.NextRadius/Unit,2.8,Paper);
    if(Forecast)Bow(Focus(Early.Next),Early.NextRadius/Unit,2.8,Sun);
    for(double Weight:{2.6,1.1})for(int K=0;K<4;++K)
    {
        const Point D=Spoke(K*Slices/4);
        Line(M+D*5.,M+D*13.,Weight,Tint(Weight>2?Night:Lime,Seen));
    }
    const Point Self=Focus(Stand),Mark=Focus(P.Mark);
    if(P.HasMark && Mark.Size()<Rim-10.)
    {
        Disk(M.X+Mark.X,M.Y+Mark.Y,7,Tint(Night,Seen));
        Disk(M.X+Mark.X,M.Y+Mark.Y,4.5,Tint(Mine,Seen));
    }
    for(const auto& Entry:P.Signals)
    {
        if(Entry.Key==Book.PlayerId)continue;
        const Point Q=Focus(Entry.Value.Spot);
        if(Q.Size()<Rim-8.)
        {
            Disk(M.X+Q.X,M.Y+Q.Y,6.5,Tint(Night,Seen));
            Disk(M.X+Q.X,M.Y+Q.Y,4.,Tint(SignalColor(Entry.Key),Seen));
        }
    }
    if(!Planning && Self.Size()<Rim-14.)
    {
        Needle(M+Self,9.2,Tint(Night,Seen));
        Needle(M+Self,6.2,Tint(Lime,Seen));
    }
    Arc(M.X,M.Y,Rim+1.,Tint(Night,Seen),0,1,8);
    Arc(M.X,M.Y,Rim+1.,Tint(Hue(0xd6a552),Seen),0,1,4);
    Arc(M.X,M.Y,Rim+1.6,Tint(Hue(0xffeab8),.9*Seen),-.2,-.05,1.6);

    const FString Place=NightDestinations::At(FVector(Spot.X,Spot.Y,0)).ToUpper();
    const FString Facts=Reference(Spot)+TEXT("   ")+Metres(Trek)+TEXT("   ")+Jog(Trek);
    const double Width=FMath::Max(Measure(Place,18,Tall).X,Measure(Facts,17,Bold).X)+30;
    const double U=FMath::Clamp(M.X,X+.5*Width+4,X+W-.5*Width-4);
    const double V=M.Y+Rim+59>Y+W?M.Y-Rim-33:M.Y+Rim+33;
    Cut(U-.5*Width,V-22,Width,44,Tint(Night,.93*Seen),6,6);
    Text(Place,U,V-9.5,18,Tint(Paper,Seen),Tall,Center);
    Text(Facts,U,V+10,17,Tint(Lime,Seen),Bold,Center);
}
}
