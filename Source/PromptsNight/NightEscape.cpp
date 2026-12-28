#include "NightChecks.h"
#include "NightAtlas.h"
#include "NightIsland.h"
#include "NightFighter.h"
#include "NightRules.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"

#if !UE_BUILD_SHIPPING
// Does the tide leave everyone time to get out of its way? -NightTideAudit puts that
// to a couple of thousand seeds, instead of the journeys further down.
//
// A stage opens when the map shows the next circle. A runner may then be anywhere on the
// joined footpaths within the present one, and has until the wall stops. The clock starts
// with the fight, so the countdown and the drop come out of nobody's time. Nothing is set
// aside for loot, a fight or a tempo above 1.
namespace NightChecks::Ebb
{
constexpr double Paces[]={NightRules::RunSpeed,NightRules::DistancePace};
// The footpaths are closed below this height.
constexpr double Shore=20.;

// One stage of one seed, faced from the worst place to be.
struct FFlight
{
    int Seed=0;
    float Opens=0;
    FNightCircle Zone;
    FVector2D From=FVector2D::ZeroVector;
    double Gap=0;
    float Hold() const {return Zone.Moving?0.f:Zone.Left;}
    // Time to spare on a straight line. Below zero at a run, the map opens with a red trail.
    double Slack(double Pace) const {return Zone.UntilClosed-Gap/Pace;}
};

struct FTrip
{
    bool Arrived=false;
    double Length=0,Seconds=0;
    int Soaked=0,Health=0;
    float Debt=0.f;
    // Sample on whole seconds from the stage start. Preserve fractional heat,
    // just as the server does. Its live tick phase can differ by one second.
    void Look(const FFlight& F,int Second,FVector At)
    {
        const FNightCircle Wall=NightRules::Tide(F.Opens+Second,F.Seed);
        if(Wall.Contains(At))return;
        ++Soaked;
        Debt+=Wall.Damage;
        Health=FMath::FloorToInt(Debt);
    }
};

// The joined ground nearest to every stretch of waterside.
static TArray<FVector2D> Coast(const FNightChart& Paths)
{
    auto Post=[](int X,int Y){return FVector2D(X*NightReach::Pitch-NightReach::Half,Y*NightReach::Pitch-NightReach::Half);};
    auto Dry=[&](int X,int Y)
    {
        const FVector2D P=Post(X,Y);
        return ANightIsland::Height(P.X,P.Y)>=Shore;
    };
    TArray<FVector2D> Banks;
    for(int Y=1;Y<NightReach::Grid;++Y)for(int X=1;X<NightReach::Grid;++X)
        if(Dry(X,Y) && !(Dry(X-1,Y) && Dry(X+1,Y) && Dry(X,Y-1) && Dry(X,Y+1)))
            Banks.Add(Paths.Destination(Post(X,Y)));
    return Banks;
}

// The joined ground in this circle that is furthest from the next centre. That is by the
// water or on the rim, so those are all it tries. The first rims are well out to sea.
static FVector2D Farthest(const FNightChart& Paths,TConstArrayView<FVector2D> Banks,const FNightCircle& Zone)
{
    FVector2D Best=Zone.Next;
    double Reach=0;
    auto Try=[&](FVector2D P)
    {
        const double Far=(P-Zone.Next).SizeSquared();
        if(Far<=Reach || !Zone.Contains(FVector(P,0),1))return;
        Reach=Far;
        Best=P;
    };
    for(const FVector2D& Bank:Banks)Try(Bank);
    // Work both ways round from the point behind the drift. Each step is nearer than the last.
    const FVector2D Drift=Zone.Next-Zone.Center;
    const double Behind=FMath::Atan2(Drift.Y,Drift.X)+UE_DOUBLE_PI,Step=NightReach::Pitch/Zone.Radius;
    for(int I=0;(I+1)/2*Step<=UE_DOUBLE_PI;++I)
    {
        const double Turn=Behind+(I&1?1:-1)*((I+1)/2)*Step;
        const FVector2D Rim=Zone.Center+FVector2D(FMath::Cos(Turn),FMath::Sin(Turn))*(Zone.Radius-2.);
        if((Rim-Zone.Next).SizeSquared()<=Reach)break;
        if(ANightIsland::Height(Rim.X,Rim.Y)>=Shore)Try(Paths.Destination(Rim));
    }
    return Best;
}

// A steady pace along a way, as far as the edge of the next circle.
static FTrip Walk(const FFlight& F,TConstArrayView<FVector2D> Way,double Pace)
{
    FTrip Trip;
    const double Haven=FMath::Max(1.,double(F.Zone.NextRadius));
    int Second=1;
    for(int I=1;I<Way.Num() && !Trip.Arrived;++I)
    {
        const FVector2D Leg=Way[I]-Way[I-1],To=F.Zone.Next-Way[I-1];
        const double Size=FMath::Max(1.e-3,Leg.Size()),Along=(To|Leg)/Size;
        const double Chord=Haven*Haven-To.SizeSquared()+Along*Along,Side=FMath::Sqrt(FMath::Max(0.,Chord));
        Trip.Arrived=Chord>=0 && Along-Side<=Size && Along+Side>=0;
        const double End=Trip.Length+(Trip.Arrived?FMath::Max(0.,Along-Side):Size);
        for(;Second*Pace<=End;++Second)
            Trip.Look(F,Second,FVector(Way[I-1]+Leg*((Second*Pace-Trip.Length)/Size),0));
        Trip.Length=End;
    }
    Trip.Seconds=Trip.Length/Pace;
    return Trip;
}

// The same journey by a real movement component over the cooked ground, steered the way a
// bot leaves.
static FTrip Drive(ANightIsland& Land,ANightFighter& Runner,const FFlight& F,bool Sprint,double Limit)
{
    constexpr int Hz=30;
    FTrip Trip;
    FNightCourse Course;
    auto* M=Runner.GetCharacterMovement();
    Runner.SetControls(false,Sprint,false,false);
    Runner.SetActorLocation(ANightIsland::At(F.From.X,F.From.Y,92),false,nullptr,ETeleportType::TeleportPhysics);
    M->StopMovementImmediately();
    M->SetMovementMode(MOVE_Walking);
    FVector At=Runner.GetActorLocation();
    int Idle=0;
    for(int Frame=1;Frame<=Limit*Hz && Idle<Hz*3/2 && !Trip.Arrived;++Frame)
    {
        Runner.AddMovementInput(Land.Footpaths.Course(Course,At,FVector(F.Zone.Next,0)),1,true);
        M->TickComponent(1.f/Hz,LEVELTICK_All,&M->PrimaryComponentTick);
        const FVector Here=Runner.GetActorLocation();
        const double Step=FVector::Dist2D(At,Here);
        At=Here;
        Idle=Step*Hz<25.?Idle+1:0;
        Trip.Length+=Step;
        Trip.Seconds=double(Frame)/Hz;
        if(Frame%Hz==0)Trip.Look(F,Frame/Hz,At);
        Trip.Arrived=(FVector2D(At)-F.Zone.Next).Size()<=F.Zone.NextRadius;
    }
    return Trip;
}

static bool Audit(ANightState& State,ANightIsland& Land,ANightFighter& Runner)
{
    struct FStage
    {
        int Late[2]={},Adrift=0,Uneven=0;
        TArray<FFlight> Worst;
        TMap<int,FFlight> Sites;
    };
    constexpr int Kept=12;
    const bool Wide=FParse::Param(FCommandLine::Get(),TEXT("NightTideWide"));
    int Seeds=2048;
    FParse::Value(FCommandLine::Get(),TEXT("NightTideSeeds="),Seeds);
    Seeds=FMath::Max(1000,Seeds);

    // Throughout the drop the clock has to wait at zero, with the water doing no harm.
    State.Phase=ENightPhase::Drop;
    State.BattleStart=NightRules::Now(State.GetWorld())+18;
    const FNightCircle Early=State.Circle(),Opening=NightRules::Tide(0,State.Seed);
    const bool Waits=Early.Damage==0 && !Early.Moving && Early.UntilClosed==Opening.UntilClosed && Early.Radius==Opening.Radius;
    State.Phase=ENightPhase::Battle;
    State.BattleStart=NightRules::Now(State.GetWorld());
    if(!Waits)UE_LOG(LogTemp,Error,TEXT("Tide runs before the fight has started"));

    const TArray<FVector2D> Banks=Coast(Land.Footpaths);
    TArray<FStage> Stages;
    for(int Seed=0;Seed<Seeds;++Seed)
    {
        FFlight F;
        F.Seed=Seed;
        // Open each stage where the last one closed, whatever the timetable says.
        for(int K=0;;++K,F.Opens+=F.Zone.UntilClosed+.001f)
        {
            F.Zone=NightRules::Tide(F.Opens,Seed);
            const FNightCircle& Zone=F.Zone;
            if(Zone.Stage!=K+1)break;
            if(K==Stages.Num())Stages.AddDefaulted();
            FStage& Stage=Stages[K];
            F.From=Farthest(Land.Footpaths,Banks,Zone);
            F.Gap=FMath::Max(0.,(F.From-Zone.Next).Size()-Zone.NextRadius);

            // Someone who only just makes it should be dry all the way. That holds while the
            // circles nest and the wall closes evenly, and leaves only the last moment to test.
            const FVector2D Edge=Zone.Next+(F.From-Zone.Next).GetSafeNormal()*Zone.NextRadius;
            for(const float U:{0.f,.25f,.5f,.75f,1.f})
            {
                const float Moment=F.Opens+FMath::Lerp(F.Hold(),Zone.UntilClosed,U);
                if(NightRules::Tide(Moment,Seed).Contains(FVector(FMath::Lerp(F.From,Edge,double(U)),0),-2))continue;
                if(++Stage.Uneven==1)
                    UE_LOG(LogTemp,Warning,TEXT("Tide stage %d of seed %d overtakes a steady runner part way"),Zone.Stage,Seed);
                break;
            }
            // There has to be ground to stand on in the next circle, until the last shuts.
            if(Zone.NextRadius>0 && (Land.Footpaths.Destination(Zone.Next)-Zone.Next).Size()>Zone.NextRadius && ++Stage.Adrift==1)
                UE_LOG(LogTemp,Warning,TEXT("Tide stage %d of seed %d heads for a circle with no footpath in it"),Zone.Stage,Seed);

            for(int P=0;P<2;++P)Stage.Late[P]+=F.Slack(Paces[P])<0;
            if(Wide && Zone.NextRadius>0)
            {
                // Test more than the farthest tip of one beach. Keep the
                // least slack in each sector and sample inland water edges.
                auto Nominate=[&](FVector2D Place,int Category)
                {
                    if(!Zone.Contains(FVector(Place,0),1))return;
                    const FVector2D Delta=Place-Zone.Center;
                    const int Bin=Category+FMath::Clamp(int((FMath::Atan2(Delta.Y,Delta.X)/UE_DOUBLE_PI+1.)*24.),0,47);
                    FFlight Candidate=F;
                    Candidate.From=Place;
                    Candidate.Gap=(Place-Zone.Next).Size()-Zone.NextRadius;
                    if(Candidate.Gap<100.)return;
                    auto* Old=Stage.Sites.Find(Bin);
                    if(!Old || Candidate.Gap>Old->Gap)Stage.Sites.Add(Bin,Candidate);
                };
                Nominate(F.From,0);
                if(Banks.Num() && K<4)
                {
                    for(int Site=Seed%127;Site<Banks.Num();Site+=127)
                    {
                        const FVector2D Bank=Banks[Site];
                        Nominate(Bank,48);
                        if(Bank.Size()<151000.)Nominate(Bank,96);
                    }
                }
            }
            int Rank=Stage.Worst.Num();
            while(Rank>0 && F.Slack(Paces[0])<Stage.Worst[Rank-1].Slack(Paces[0]))--Rank;
            if(Rank<Kept)
            {
                Stage.Worst.Insert(F,Rank);
                Stage.Worst.SetNum(FMath::Min(Kept,Stage.Worst.Num()));
            }
        }
    }

    if(Wide)for(FStage& Stage:Stages)
    {
        Stage.Sites.KeySort([](int A,int B){return A<B;});
        for(const auto& Pair:Stage.Sites)
        {
            if(!Stage.Worst.ContainsByPredicate([&](const FFlight& Q)
                {return Q.Seed==Pair.Value.Seed && Q.From==Pair.Value.From;}))
                Stage.Worst.Add(Pair.Value);
        }
    }
    // Straight lines and planned ways for the worst seeds of each stage, then a drive.
    FString CSV=TEXT("kind,stage,rank,seed,pace,arrived,metres,seconds,available_s,slack_s,tide_s,health,opens_s,hold_s,drift_m,wall_cm_s,from_x,from_y,next_x,next_y\n");
    auto Row=[&](const TCHAR* Kind,const FFlight& F,int Rank,int P,const FTrip& Trip)
    {
        const FNightCircle& Zone=F.Zone;
        const double Drift=(Zone.Next-Zone.Center).Size();
        // How fast the far side of the wall comes in.
        const double Wall=(Drift+Zone.Radius-Zone.NextRadius)/FMath::Max(.01f,Zone.UntilClosed-F.Hold());
        CSV+=FString::Printf(TEXT("%s,%d,%d,%d,%s,%d,%.2f,%.2f,%.2f,%.2f,%d,%d,%.1f,%.1f,%.2f,%.1f,%.1f,%.1f,%.1f,%.1f\n"),
            Kind,Zone.Stage,Rank+1,F.Seed,P?TEXT("sprint"):TEXT("run"),int(Trip.Arrived),Trip.Length*.01,Trip.Seconds,
            Zone.UntilClosed,Zone.UntilClosed-Trip.Seconds,Trip.Soaked,Trip.Health,F.Opens,F.Hold(),Drift*.01,Wall,
            F.From.X,F.From.Y,Zone.Next.X,Zone.Next.Y);
    };
    int Late[2]={},Adrift=0,Uneven=0,Drives=0,Missed=0;
    for(const FStage& Stage:Stages)
    {
        const FFlight& Lead=Stage.Worst[0];
        UE_LOG(LogTemp,Display,TEXT("Tide stage %d opens at %.0f s and leaves %.0f s to get clear. %d of %d seeds are late at a run, %d at a sprint. Seed %d is worst, with %.1f s to spare at a run and %.1f s at a sprint"),
            Lead.Zone.Stage,Lead.Opens,Lead.Zone.UntilClosed,Stage.Late[0],Seeds,Stage.Late[1],Lead.Seed,Lead.Slack(Paces[0]),Lead.Slack(Paces[1]));
        for(int P=0;P<2;++P)Late[P]+=Stage.Late[P];
        Adrift+=Stage.Adrift;
        Uneven+=Stage.Uneven;
        struct FRoute {int Rank;double Length;};
        TArray<FRoute> Routes;
        for(int Rank=0;Rank<Stage.Worst.Num();++Rank)
        {
            const FFlight& F=Stage.Worst[Rank];
            TArray<FVector2D> Way={F.From,F.Zone.Next};
            for(int P=0;P<2;++P)Row(TEXT("line"),F,Rank,P,Walk(F,Way,Paces[P]));
            // Nowhere is safe once the last wall has shut, so there is no way to plan.
            if(F.Zone.NextRadius<=0)continue;
            if(!Land.Footpaths.Plan(F.From,F.Zone.Next,Way))++Adrift;
            Way.Insert(F.From,0);
            for(int P=0;P<2;++P)
            {
                const FTrip Trip=Walk(F,Way,Paces[P]);
                Row(TEXT("route"),F,Rank,P,Trip);
                if(P==0 && Trip.Length>0)Routes.Add({Rank,Trip.Length});
            }
        }
        Routes.StableSort([](const FRoute& A,const FRoute& B){return A.Length>B.Length;});
        TArray<FVector2D,TInlineAllocator<10>> Tried;
        for(const FRoute& Route:Routes)
        {
            const FFlight& F=Stage.Worst[Route.Rank];
            const double Span=FMath::Clamp(.18*F.Zone.Radius,1000.,24000.);
            if(Tried.ContainsByPredicate([&](FVector2D At){return (F.From-At).SizeSquared()<Span*Span;}))continue;
            Tried.Add(F.From);
            for(int P=0;P<2;++P)
            {
                const FTrip Trip=Drive(Land,Runner,F,P==1,1.25*Route.Length/Paces[P]+7.);
                Row(TEXT("drive"),F,Route.Rank,P,Trip);
                ++Drives;
                if(!Trip.Arrived || Trip.Seconds>F.Zone.UntilClosed || Trip.Health>=100)++Missed;
                UE_LOG(LogTemp,Display,TEXT("Tide drive stage %d seed %d at a %s %s in %.1f of %.1f s over %.0f m. %d s in the water, %d health"),
                    F.Zone.Stage,F.Seed,P?TEXT("sprint"):TEXT("run"),Trip.Arrived?TEXT("arrived"):TEXT("gave up"),
                    Trip.Seconds,F.Zone.UntilClosed,Trip.Length*.01,Trip.Soaked,Trip.Health);
            }
            if(!Wide || Tried.Num()==10)break;
        }
    }
    if(Wide && Stages.Num()>1)
    {
        // This approach to the second circle needed an 822 m detour once
        // the roads and obstacles were in play. Keep it even when other
        // starts rank higher under a different contraction schedule.
        FFlight F;
        F.Seed=1318;
        F.Opens=Stages[1].Worst[0].Opens;
        F.Zone=NightRules::Tide(F.Opens,F.Seed);
        F.From=FVector2D(-40844.8,111017.8);
        F.Gap=FMath::Max(0.,(F.From-F.Zone.Next).Size()-F.Zone.NextRadius);
        if(!F.Zone.Contains(FVector(F.From,0.),-2.))++Adrift;
        for(int P=0;P<2;++P)
        {
            const FTrip Test=Drive(Land,Runner,F,P==1,F.Zone.UntilClosed+45.f);
            Row(TEXT("repeat"),F,0,P,Test);
            ++Drives;
            if(!Test.Arrived || Test.Seconds>F.Zone.UntilClosed || Test.Health>=100)++Missed;
            UE_LOG(LogTemp,Display,TEXT("Tide repeat stage 2 seed 1318 at a %s. Arrived %d in %.2f of %.1f s over %.0f m. Lost %d health"),
                P?TEXT("sprint"):TEXT("run"),Test.Arrived,Test.Seconds,F.Zone.UntilClosed,Test.Length*.01,Test.Health);
        }
    }
    const bool Saved=FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/TEXT("TideAudit.csv")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    // No way is shorter than a straight line, so the drives have to be in time as well.
    const bool Passed=Saved && Waits && Late[0]==0 && Late[1]==0 && Adrift==0 && Uneven==0 && Drives>0 && Missed==0;
    UE_LOG(LogTemp,Display,TEXT("Tide audit %s. %d seeds through %d stages, %d late at a run, %d late at a sprint, %d with nowhere to go, %d with an uneven wall. %d of %d drives missed"),
        Passed?TEXT("passed"):TEXT("failed"),Seeds,Stages.Num(),Late[0],Late[1],Adrift,Uneven,Missed,Drives);
    return Passed;
}
}
#endif

namespace NightChecks
{
// Drive a real movement component against the cooked terrain and boxes.
// The start is just inside a shop, well off the line between the doors.
// The goal lies beyond each of the four walls, in both directions.
bool Escape(UWorld* World)
{
#if UE_BUILD_SHIPPING
    return false;
#else
    auto* State=World->GetGameState<ANightState>();
    if(!State)return false;
    State->Phase=ENightPhase::Battle;
    auto* Land=State->Prepare();
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Runner=World->SpawnActor<ANightFighter>(FVector(0,0,940),FRotator::ZeroRotator,Params);
    if(!Runner)return false;
    Runner->Enter(TEXT("runner"),TEXT("Courier"),TEXT("sol"),true,432);
    Runner->Gliding=false;
    Runner->SetControls(false,true,false,false);
    auto* M=Runner->GetCharacterMovement();
    M->GravityScale=1.31;
    if(FParse::Param(FCommandLine::Get(),TEXT("NightTideAudit")))
    {
        const bool Passed=Ebb::Audit(*State,*Land,*Runner);
        Runner->Destroy();
        return Passed;
    }
    int Runs=0,Fails=0;
    FRandomStream Rng(836);
    FString CSV=TEXT("kind,shop,side,hz,arrived,seconds,metres,turns,gap_cm,snap_cm,from_x,from_y,to_x,to_y,end_x,end_y,stuck_s,search_ms,peak_ms\n");
    double Longest=0,Slowest=0;
    auto Drive=[&](int Shop,int Side,FVector Start,FVector Goal,int Hz,bool Keys)
    {
        FVector First=ANightIsland::At(Start.X,Start.Y,92);
        Runner->SetActorLocation(First,false,nullptr,ETeleportType::TeleportPhysics);
        M->StopMovementImmediately();
        M->SetMovementMode(MOVE_Walking);
        FVector At=First;
        double Elapsed=0,Length=0,Stall=0,Blocked=0,Search=0,Peak=0;
        FNightCourse Course;
        FRotator Look=FRotator::ZeroRotator;
        const float Dt=1.f/Hz;
        const FVector EndPoint(Land->Footpaths.Destination(FVector2D(Goal)),0.);
        const double Snap=FVector::Dist2D(EndPoint,Goal);
        double Range=FVector::Dist2D(Start,EndPoint);
        const double Limit=Range/330.+7.;
        int Turns=0;
        for(;Elapsed<Limit && Range>63.;Elapsed+=Dt)
        {
            const double Begin=FPlatformTime::Seconds();
            FVector Want=Land->Footpaths.Course(Course,At,Goal);
            double Cost=1000.*(FPlatformTime::Seconds()-Begin);
            Search+=Cost;
            Peak=FMath::Max(Cost,Peak);
            Turns=FMath::Max(Turns,Course.Points.Num());
            if(Keys && !Want.IsNearlyZero())
            {
                Look=FMath::RInterpTo(Look,Want.Rotation(),Dt,10.f);
                FVector Local=Look.UnrotateVector(Want);
                auto Press=[](double X){return FMath::Abs(X)>.38?FMath::Sign(X):0.;};
                Want=Look.RotateVector(FVector(Press(Local.X),Press(Local.Y),0)).GetSafeNormal2D();
            }
            Runner->AddMovementInput(Want,1,true);
            M->TickComponent(Dt,LEVELTICK_All,&M->PrimaryComponentTick);
            const FVector End=Runner->GetActorLocation();
            const double Step=FVector::Dist2D(At,End);
            Stall=Step<25*Dt?Stall+Dt:0.;
            Blocked=FMath::Max(Blocked,Stall);
            At=End;
            Length+=Step;
            Range=FVector::Dist2D(EndPoint,At);
            if(Stall>1.5)break;
        }
        ++Runs;
        Longest=FMath::Max(Longest,Elapsed);
        Slowest=FMath::Max(Slowest,Peak);
        if(Range>63)++Fails;
        CSV+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%.3f,%.3f,%d,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.3f,%.4f,%.5f\n"),
            Keys?TEXT("keys"):TEXT("bot"),Shop,Side,Hz,int(Range<=63.),Elapsed,Length*.01,Turns,Range,Snap,
            Start.X,Start.Y,Goal.X,Goal.Y,At.X,At.Y,Blocked,Search,Peak);
    };
    int Shop=0;
    for(const auto& Door:Land->Passages)
    {
        for(int Side=0;Side<8;++Side)
        {
            FVector Along=Door.Forward.RotateAngleAxis(Side*45.,FVector::UpVector);
            FVector Goal=Land->SafeAt(FVector2D(Door.Center+Along*1640),89,Rng);
            for(int Hz:{30,60})for(bool Keys:{false,true})Drive(Shop,Side,Door.Item,Goal,Hz,Keys);
        }
        ++Shop;
    }
    for(bool Keys:{false,true})for(int Hz:{24,30,60,120})
    {
        Drive(-1,0,FVector(-4263,4161,1190),FVector(0,0,565),Hz,Keys);
        for(int Time:{25,68,109,150,188,208,230})
        {
            const auto Tide=NightRules::Tide(Time,36);
            Drive(-1,Tide.Stage,FVector(-4263,4161,1190),FVector(Tide.Next,0),Hz,Keys);
        }
    }
    // Loot all over the island, including the waterfront and the
    // higher districts. Choose a different moving circle for each.
    for(int I=0;I<Land->Caches.Num();++I)
    {
        auto Zone=NightRules::Tide(178,I+337);
        for(bool Keys:{false,true})
            Drive(-2,I,Land->Caches[I],FVector(Zone.Next,0),I%3==0?24:(I%3==1?30:60),Keys);
    }
    Runner->Destroy();
    const bool Saved=FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/TEXT("Escape.csv")),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("Escape checks %d shops, %d journeys, %d failed, longest %.3f s, slowest update %.3f ms"),
               Shop,Runs,Fails,Longest,Slowest);
    return Saved && Runs>400 && Fails==0;
#endif
}
}
