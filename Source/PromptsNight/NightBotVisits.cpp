#include "NightBotVisits.h"
#include "NightBotCrew.h"
#include "NightEvents.h"
#include "NightMode.h"
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightChest.h"
#include "EngineUtils.h"

namespace NightBots
{
bool OpenPassage(ANightFighter& Who,FVector Direction)
{
    FHitResult Result;
    const FVector Eye=Who.GetActorLocation();
    if(!Who.GetWorld()->LineTraceSingleByChannel(Result,Eye,Eye+Direction.GetSafeNormal2D()*218.,ECC_Pawn,
        FCollisionQueryParams(SCENE_QUERY_STAT(RivalDoor),false,&Who)))return false;
    auto* Door=Cast<ANightEvent>(Result.GetActor());
    return Door && Door->Kind==ENightEvent::Door && !Door->Active && Door->Use(Who);
}

void IndexSignals(ANightMode& Host)
{
    Host.BotSignals.Reset();
    for(TActorIterator<ANightEvent> It(Host.GetWorld());It;++It)
    {
        switch(It->Kind)
        {
            case ENightEvent::Station:
            case ENightEvent::Coach:
            case ENightEvent::Cable:
            case ENightEvent::Airdrop:
            case ENightEvent::Caravan:
                Host.BotSignals.Add(*It);
                break;
            default:break;
        }
    }
}

namespace Visits
{
static ANightEvent* Find(const ANightMode& Host,ENightEvent Kind,int Number)
{
    for(const auto& Signal:Host.BotSignals)
        if(ANightEvent* Event=Signal.Get();Event && Event->Kind==Kind && Event->Number==Number)return Event;
    return nullptr;
}
static bool WorthStopping(ANightFighter& Who,ERole Style,FRandomStream& Random)
{
    // No opportunity to snipe an unopened reward far outside one's
    // current neighbourhood. Wounded and recently hit fighters pass.
    if(Who.Health<53 || Who.Health+Who.Shield<82 || Who.Now()-Who.HitAt<4.f)return false;
    const float P=Style==ERole::Collector?.80f:Style==ERole::Daredevil?.61f:
        Style==ERole::Opportunist?.45f:Style==ERole::Hunter?.34f:Style==ERole::Sniper?.18f:.05f;
    return Random.FRand()<P;
}
static bool CanCatchTrain(const ANightMode& Host,const ANightEvent& Stop,double Run)
{
    auto* Engine=Find(Host,ENightEvent::Coach,0);
    if(!Engine || !Engine->VisibleOnChart())return false;
    const auto& State=*Host.Match;
    const double Clock=FMath::Max(0.,double(State.GetServerWorldTimeSeconds()-State.BattleStart));
    // The train follows a public timetable. Allow for walking, riding the
    // lift, and boarding. Don't hike to a platform to wait a whole circuit.
    for(double Delay:{0.,5.,10.,15.})
    {
        float Pace=0;
        const auto Pose=NightEvents::TrainPose(State.Seed,Clock+Run+Delay,1,&Pace);
        if(Pace<100.f && FVector::Dist2D(Pose.GetLocation(),Stop.GetActorLocation())<740.)return true;
    }
    return false;
}
}

void FVisit::Cancel(float T)
{
    if(Busy())
    {
        Previous=Objective;
        Next=T+8.f;
        IgnoreUntil=T+39.f;
    }
    Objective.Reset();
    Platform.Reset();
    Car.Reset();
    GatheringUntil=0;
    StillSince=-1.f;
    Leg=ELeg::Road;
    Wait=Local=false;
}

bool FVisit::Choose(ANightFighter& Who,ANightMode& Host,ERole Style,FRandomStream& Random,
    const FNightCircle& Zone,float T)
{
    if(T<Next || Host.BotSignals.IsEmpty() || Zone.NextRadius<4550.)return false;
    Next=T+Random.FRandRange(3.4f,6.9f);
    if(!Visits::WorthStopping(Who,Style,Random))return false;
    const FVector Here=Who.GetActorLocation();
    const double Radius=Style==ERole::Collector?23300.:Style==ERole::Opportunist?18800.:
        Style==ERole::Daredevil?20100.:11600.;
    double Best=MAX_dbl;
    for(const auto& Entry:Host.BotSignals)
    {
        ANightEvent* Signal=Entry.Get();
        if(!Signal || (Signal==Previous.Get() && T<IgnoreUntil))continue;
        const bool Rail=Signal->Kind==ENightEvent::Cable && !Signal->MountainCable();
        const bool Cart=Signal->Kind==ENightEvent::Caravan;
        const bool Drop=Signal->Kind==ENightEvent::Airdrop;
        if(!Rail && !Cart && !Drop)continue;
        if(!Rail && !Signal->VisibleOnChart())continue;
        if(Drop && (Signal->IsHidden() || Host.Match->BattleSeconds()<Signal->Start))continue;
        if(Cart && (Who.WasGuard || (Style!=ERole::Daredevil && Style!=ERole::Hunter &&
            Style!=ERole::Opportunist && Style!=ERole::Collector)))continue;
        // The visible canopy can drift. Aim below where it is *now*,
        // not directly at a hidden landing coordinate.
        const FVector Mark=Signal->GetActorLocation();
        const double D=FVector::Dist2D(Here,Mark);
        if(D>FMath::Min(Radius,Rail?13000.:Cart?10900.:Radius) || !Zone.Contains(Mark,565.f))continue;
        if((FVector2D(Mark)-Zone.Next).Size()>Zone.NextRadius-350.f &&
            Zone.UntilClosed/FMath::Max(.05f,Host.Match->Tempo)<D/352.+39.)continue;
        const double Price=D*(Cart?1.52:Rail?.88:1.);
        if(Price>=Best)continue;
        ANightEvent* Stop=nullptr;
        ANightEvent* Coach=nullptr;
        if(Rail)
        {
            Stop=Visits::Find(Host,ENightEvent::Station,Signal->Number);
            if(!Stop || !Stop->VisibleOnChart() || !Zone.Contains(Stop->GetActorLocation(),860.f) ||
               !Visits::CanCatchTrain(Host,*Stop,D/546.+4.5))continue;
            Coach=Visits::Find(Host,ENightEvent::Coach,1);
            if(!Coach)continue;
        }
        Objective=Signal;
        Platform=Stop;
        Car=Coach;
        Best=Price;
        Leg=Rail?ELeg::Lift:ELeg::Road;
        Until=T+float(D/357.)+(Rail?33.f:Cart?18.f:25.f);
    }
#if !UE_BUILD_SHIPPING
    Contested|=Busy();
#endif
    return Busy();
}

bool FVisit::Route(ANightFighter& Who,ANightMode& Host,ERole Style,FRandomStream& Random,
    const FNightCircle& Zone,float T,bool Balked,FVector& Goal)
{
    Wait=Local=false;
    if(!Busy() && !Choose(Who,Host,Style,Random,Zone,T))return false;
    auto& Signal=*Objective.Get();
    if(T>Until || !Zone.Contains(Signal.GetActorLocation(),320.f) || (Balked && Leg==ELeg::Road))
    {
        Cancel(T);
        return false;
    }
    if(Signal.Kind==ENightEvent::Cable)
    {
        if(Station(Who,Host,T,Goal))return true;
        Cancel(T);
        return false;
    }
    if(GatheringUntil>0.f && GatheringUntil>T)
    {
        Local=Wait=true;
        return true;
    }
    if(!Signal.VisibleOnChart() || Signal.IsHidden() || (Signal.Reward && !Signal.Reward->Closed()))
    {
        Cancel(T);
        return false;
    }
    const FVector Here=Who.GetActorLocation(),At=Signal.GetActorLocation();
    if(Signal.Reward && Signal.Reward->Open(&Who))
    {
        GatheringUntil=T+1.25f;
        Wait=Local=true;
#if !UE_BUILD_SHIPPING
        Opened=true;
#endif
        return true;
    }
    const double Distance=FVector::Dist2D(At,Here);
    if(Signal.Kind==ENightEvent::Caravan)
    {
        // Approach from the open side. Locked loot stays locked until
        // players or other rivals have defeated or driven off the guards.
        const int Side=((Here-At)|Signal.GetActorRightVector())<0.?-1:1;
        const double Lead=FMath::Clamp((Distance-240.)*.41,0.,1350.);
        Goal=Signal.WorldPoint(FVector(-126.+Lead,Side*(Distance>690.?340.:187.),0.));
        Local=Distance<810.;
    }
    else
    {
        Goal=ANightIsland::At(At.X,At.Y);
        Local=Distance<520.;
        Wait=!Signal.Reward && Distance<365.;
    }
    // A vehicle, barricade or another fighter may have moved into
    // the way. Local steering bypasses the chart's progress checks. Keep
    // an independent clock here. Jumping in place is not headway.
    if(!Local || Wait)StillSince=-1.f;
    else if(StillSince<0.f || FVector::DistSquared2D(Here,LastApproach)>FMath::Square(125.))
    {
        LastApproach=Here;
        StillSince=T;
    }
    else if(T-StillSince>2.9f)
    {
        Cancel(T);
        return false;
    }
    return true;
}

bool FVisit::Station(ANightFighter& Who,ANightMode& Host,float T,FVector& Goal)
{
    auto* Stop=Platform.Get();
    auto* Coach=Car.Get();
    auto& Cable=*Objective.Get();
    if(!Stop || !Coach || !Stop->VisibleOnChart())return false;
    const auto Here=Who.GetActorLocation();
    const auto Feet=Who.GetCharacterMovement()->GetActorFeetLocation();
    const FVector Axis=(Cable.End-Cable.Origin).GetSafeNormal2D();
    if(Leg==ELeg::Lift)
    {
        Goal=Cable.GetActorLocation();
        const auto To=Goal-Here;
        if(To.SizeSquared2D()<FMath::Square(395.) && FMath::Abs(To|Cable.GetActorRightVector())>63.)
            Goal-=Axis*146.;
        else if(Cable.Allows(Who) && FVector::DistSquared(Here,Goal)<FMath::Square(290.) && Cable.Use(Who))
        {
            Leg=ELeg::Unhook;
            Local=Wait=true;
#if !UE_BUILD_SHIPPING
            CableRide=true;
#endif
        }
        return true;
    }
    // An interrupted ride or a fall must never send someone walking on
    // the ground beneath a moving coach.
    const FVector Landing=Stop->GetActorLocation();
    if(Feet.Z<Landing.Z-215.)return false;
    Local=true;
    auto Step=[&](FVector Point,double Within)
    {
        Goal=Point;
        return FVector::DistSquared2D(Point,Here)<Within*Within;
    };
    const bool Aligned=Coach->TravelSpeed<16.f &&
        FVector::DistSquared2D(Coach->GetActorLocation(),Landing)<FMath::Square(650.);
    // Keep the rider on the clear side of the support pole. A direct
    // diagonal between the platform centre and the trolley can put
    // the pole between the standing capsule and the cable.
    const FVector Gate=Cable.End+Axis*151.;
    if(Leg==ELeg::Unhook)
    {
        if(!Step(Gate,69.))return true;
        Leg=ELeg::Platform;
    }
    if(Leg==ELeg::Platform)
    {
        if(!Step(Stop->WorldPoint(FVector(0,-63,0)),88.))return true;
        if(Aligned)
        {
            // Miss this departure instead of boarding just as the train
            // accelerates away from the return cable.
            const auto& State=*Host.Match;
            const double Time=State.GetServerWorldTimeSeconds()-State.BattleStart;
            float Speed=0;
            NightEvents::TrainPose(State.Seed,Time+5.4,1,&Speed);
            Leg=(Coach->Reward && Coach->Reward->Closed() && Speed<12.f)?ELeg::Enter:ELeg::Align;
        }
        else if(Until-T<8.f)Leg=ELeg::Align;
        else Wait=true;
    }
    if(Leg==ELeg::Enter)
    {
        if(!Aligned)Leg=ELeg::Descend;
        else if(Step(Coach->WorldPoint(FVector(0,0,103)),106.))
        {
            Leg=ELeg::Boarded;
#if !UE_BUILD_SHIPPING
            OnTrain=true;
#endif
        }
    }
    if(Leg==ELeg::Boarded)
    {
        auto* Chest=Coach->Reward.Get();
        if(!Chest || !Chest->Closed())Leg=ELeg::Exit;
        else if(Chest->Open(&Who))
        {
            Leg=ELeg::Exit;
            GatheringUntil=T+1.07f;
#if !UE_BUILD_SHIPPING
            Opened=true;
#endif
        }
        else Goal=Chest->GetActorLocation();
    }
    if(Leg==ELeg::Exit)
    {
        if(T<GatheringUntil)Wait=true;
        else if(Step(Coach->WorldPoint(FVector(0,0,103)),80.))
        {
            if(Aligned)Leg=ELeg::Return;
            else Wait=true;
        }
    }
    if(Leg==ELeg::Return)
    {
        if(!Aligned)return false;
        if(Step(Landing,92.))Leg=ELeg::Align;
    }
    if(Leg==ELeg::Align)
    {
        if(Step(Gate,48.))Leg=ELeg::Descend;
    }
    if(Leg==ELeg::Descend)
    {
        if(Step(Cable.End,51.) && Cable.Allows(Who) && Cable.Use(Who))return false;
    }
    return true;
}
}
