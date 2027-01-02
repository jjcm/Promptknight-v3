#include "NightPilot.h"
#include "NightOnline.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightBuggy.h"
#include "NightBook.h"
#include "NightIsland.h"
#include "NightSound.h"
#include "Engine/World.h"

// Team information travels only on the intended players' owner channels.
// No public GameState array contains tactical positions or drop selections.
ANightFighter* ANightPilot::BoardingPawn() const {return Arrival.Get();}

void ANightPilot::ClearSignals()
{
    Signals.Reset();
    HasMark=HasDrop=false;
    Mark=SelectedDrop=FVector2D::ZeroVector;
    PreviousSignal=-10.;
    LastPingCue=-10.f;
}

void ANightPilot::Signal(FVector2D Spot,bool Remove,double Above)
{
    auto* State=StateOfPlay();
    if(!State || !Book || !IsLocalController())return;
    const bool MapOpen=State->Phase==ENightPhase::Countdown;
    if(MapOpen && (State->Practice || !State->CanChooseDrop(Book->PlayerId) ||
                   State->LaunchAt<=0 || State->UntilLaunch()<=0))return;
    if(!MapOpen && (Position>0 || ScreeningOpponent() || (!SquadWatching && (Watching || !Fighter()))))return;
    if(Spot.ContainsNaN() || !NightRules::CanMark(Spot))return;
    ServerSignal(State->RoundStamp(),FVector(Spot,MapOpen?0.:FMath::Clamp(Above,0.,10000.)),MapOpen,Remove);
}

void ANightPilot::PingSight()
{
    // Trace from the viewed teammate's camera but send the eliminated
    // player's own seat and colour. Post-match spectators have no live seat.
    if((Service && Service->Observing()) || ScreeningOpponent())return;
    ANightFighter* Self=SquadWatching?Viewing():Fighter();
    if(!Self || !Self->Alive() || (!SquadWatching && !Playing()))return;
    FVector Start;
    FRotator Rotation;
    GetPlayerViewPoint(Start,Rotation);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NightPing),false,Self);
    if(Self->Ride)Params.AddIgnoredActor(Self->Ride);
    const FVector Ray=Rotation.Vector();
    FHitResult Contact;
    const bool Found=GetWorld()->LineTraceSingleByChannel(Contact,Start,Start+Ray*NightRules::MapWidth,
                                                         ECC_Visibility,Params);
    FVector2D At=Found?FVector2D(Contact.ImpactPoint):
        FVector2D(Start)+FVector2D(Ray).GetSafeNormal()*42500.;
    double Above=0.;
    if(!NightRules::CanMark(At))At=At.GetSafeNormal()*(NightRules::ChartLimit-2.);
    else if(Found)Above=Contact.ImpactPoint.Z-FMath::Max(0.,ANightIsland::Height(At.X,At.Y));
    Signal(At,false,Above);
}

void ANightPilot::ServerSignal_Implementation(uint32 Stamp,FVector_NetQuantize Spot,bool MapOpen,bool Remove)
{
    auto* State=StateOfPlay();
    auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
    if(Observer || !HasSeat || !State || !Mode || State->RoundStamp()!=Stamp || !State->FindSeat(PlayingFor.IsEmpty()?User:PlayingFor) ||
       Spot.ContainsNaN() || Spot.Z<0. || Spot.Z>(MapOpen?0.:10000.) || !NightRules::CanMark(FVector2D(Spot)))return;
    const double Now=GetWorld()->GetTimeSeconds();
    if(Now-PreviousSignal<.09)return;
    if(MapOpen)
    {
        if(State->Phase!=ENightPhase::Countdown || State->Practice || State->LaunchAt<=0 ||
           State->UntilLaunch()<=0 || !State->CanChooseDrop(User))return;
        PreviousSignal=Now;
        Mode->SetDrop(*this,FVector2D(Spot),Remove);
    }
    else if((State->Phase==ENightPhase::Battle || State->Phase==ENightPhase::Drop) &&
        ActiveRound && Fighter() && (Fighter()->Alive() ||
            (SquadId!=0 && Fighter()->Place>0 && !Fighter()->ScoreIssued)))
    {
        PreviousSignal=Now;
        Mode->BroadcastSignal(*this,FVector2D(Spot),Remove,true,Spot.Z);
    }
}

void ANightMode::SetDrop(ANightPilot& Source,FVector2D Point,bool Reset)
{
    if(!Match || !Match->CanChooseDrop(Source.User))return;
    if(Reset)Point=Source.DefaultDrop;
    // Markers can be in open water. A deployment needs a dry approach.
    // Search locally first, then pull toward the centre for offshore clicks.
    auto Dry=[](FVector2D At)
    {
        return NightRules::CanMark(At) && ANightIsland::Height(At.X,At.Y)>55.;
    };
    if(!Dry(Point))
    {
        const FVector2D Toward=(-Point).GetSafeNormal();
        bool Found=false;
        for(int Ring=1;Ring<=18 && !Found;++Ring)
            for(int Ray=0;Ray<12;++Ray)
            {
                const auto Option=Point+Toward.GetRotated(30.*Ray)*(Ring*550.);
                if(!Dry(Option))continue;
                Point=Option;
                Found=true;
                break;
            }
        if(!Found)
        {
            for(int K=10;K<=160;++K)
            {
                const auto Option=Point+Toward*(K*1100.);
                if(Dry(Option)){Point=Option;Found=true;break;}
            }
            if(!Found)Point=Source.DefaultDrop;
        }
    }
    // One dry landing center, one owner-only signal per squad. Individual
    // waypoints made after launch continue to belong to their own senders.
    for(ANightPilot* Peer:Pilots)
        if(Peer && Match->Squad(Source.User,Peer->User))
        {
            Peer->HasDrop=!Reset;
            Peer->SelectedDrop=Point;
            if(Reset)Peer->DefaultDrop=Point;
        }
    BroadcastSignal(Source,Point,false,!Reset);
}

void ANightMode::BroadcastSignal(ANightPilot& Source,FVector2D Point,bool Remove,bool Chosen,double Above)
{
    if(!Match)return;
    const auto& Sender=Source.PlayingFor.IsEmpty()?Source.User:Source.PlayingFor;
    for(ANightPilot* Peer:Pilots)
        if(Peer && !Peer->Observer && !Peer->Retired && Match->Squad(Sender,Peer->PlayingFor.IsEmpty()?Peer->User:Peer->PlayingFor))
            Peer->ClientSignal(Match->RoundStamp(),Sender,FVector(Point,Above),Remove,Chosen);
}

void ANightPilot::ClientSignal_Implementation(uint32 Stamp,const FString& Sender,FVector_NetQuantize Spot,bool Remove,bool Chosen)
{
    auto* State=StateOfPlay();
    if(!Book || !State || State->RoundStamp()!=Stamp || !State->Squad(CombatId(),Sender) ||
       Spot.ContainsNaN() || !NightRules::CanMark(FVector2D(Spot)))return;
    if(Remove)Signals.Remove(Sender);
    else Signals.Add(Sender,FNightBeacon{FVector2D(Spot),Chosen,Time(),FMath::Clamp(Spot.Z,0.,10000.)});
    const bool Own=Sender==CombatId();
    if(Own)
    {
        Mark=FVector2D(Spot);
        HasMark=!Remove;
    }
    if(Chosen && !Remove && Time()-LastPingCue>=.26f)
    {
        LastPingCue=Time();
        if(auto* Sound=GetWorld()->GetSubsystem<UNightSound>())
            Sound->Play("Signal",Own?.55f:.64f,Own?1.f:1.07f);
    }
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp,Display,TEXT("Night signal %s %s %s %.0f %.0f"),
        Own?TEXT("own"):TEXT("squad"),Chosen?TEXT("set"):TEXT("default"),Remove?TEXT("clear"):TEXT("pin"),Spot.X,Spot.Y);
#endif
}
