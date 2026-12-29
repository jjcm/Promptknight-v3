#include "NightFighter.h"
#include "NightMode.h"
#include "NightPilot.h"
#include "NightBuggy.h"
#include "Engine/World.h"
#include "EngineUtils.h"

bool ANightFighter::TryDown(ANightFighter* Source,int Reason)
{
    auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Mode || !Mode->Match || Downed || Place || Reason==NightRules::Departure || Mode->Match->Practice)return false;
    // Temporary event escorts can split up, so a guard never depends on
    // that short-lived alliance for a revive.
    const auto* Self=Bot?nullptr:Mode->Match->FindSeat(User);
    if(Bot?(!BotSquad || IsGuard()):(!Self || !Self->Team))return false;
    const bool HasHelp=Mode->Fighters.ContainsByPredicate([&](const auto& Other)
    {
        return IsValid(Other) && Other!=this && Other->Standing() && SameSide(*Other,*Mode->Match);
    });
    if(!HasHelp)return false;
    // The incoming hit ends the standing pool. Overkill never leaks into
    // the fresh rescue pool. Keep the loadout until an actual elimination.
    Health=DownPool;
    Shield=0;
    if(Zipline())EndCable();
    Downed=true;
    KnockSource=Source;
    KnockCause=Reason;
    if(IsValid(Ride))Ride->LeaveRider(*this,true);
    HealAt=SwapAt=ReloadAt=SwingAt=-20.f;
    NextShot=Now()+.25f;
    PendingBlow=false;
    TradeItem.Reset();
    TradeConfirmed=false;
    OnRep_Downed();
    if(Pilot)Pilot->ClientNotice(TEXT("Downed. Ping a teammate for help."));
    for(auto Other:Mode->Fighters)
        if(IsValid(Other) && Other!=this && !Other->Bot && Other->Standing() && Other->Pilot &&
           Mode->Match->Squad(Other->User,User))
            Other->Pilot->ClientNotice(Alias+TEXT(" is down. Get close and hold E for 5 seconds."));
    ForceNetUpdate();
    return true;
}

void ANightFighter::OnRep_Downed()
{
    if(!Alive() || GetLocalRole()==ROLE_SimulatedProxy)return;
    auto* Step=Travel();
    if(Downed)
    {
        Release();
        Step->Motion.Running=false;
        Step->Motion.Slide=0.f;
        if(Step->Motion.Pulling())
        {
            Step->Motion.Duration=0.f;
            Step->SetMovementMode(MOVE_Falling);
        }
        Step->bWantsToCrouch=true;
        LocalZoom=0.f;
    }
    else
    {
        Step->bWantsToCrouch=false;
        Step->Motion.WasLow=false;
        UnCrouch();
    }
}

bool ANightFighter::CanRevive(const ANightFighter* Patient) const
{
    if(!IsValid(Patient) || Patient==this || !Patient->Downed || !Patient->Alive() ||
       (Patient->Rescuer && Patient->Rescuer!=this) || !Standing() || Ride || Zipline() ||
       (Helping && Raising!=Patient) || PullProgress()>=0 || !Armed())return false;
    const FVector Here=GetActorLocation(),There=Patient->GetActorLocation();
    if(FVector::DistSquared(Here,There)>FMath::Square(225.))return false;
    const auto* State=GetWorld()->GetGameState<ANightState>();
    if(!State || !SameSide(*Patient,*State))return false;
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(NightRevive),false,this);
    Sight.AddIgnoredActor(Patient);
    return !GetWorld()->LineTraceTestByChannel(Here,There,ECC_Visibility,Sight);
}

ANightFighter* ANightFighter::ReviveTarget() const
{
    if(IsValid(Raising))return CanRevive(Raising)?Raising.Get():nullptr;
    if(!Standing() || HandsBusy() || !Armed())return nullptr;
    auto* State=GetWorld()->GetGameState<ANightState>();
    if(!State)return nullptr;
    const auto* Me=Bot?nullptr:State->FindSeat(User);
    if(Bot?(!BotSquad || IsGuard()):(!Me || !Me->Team))return nullptr;
    ANightFighter* Best=nullptr;
    const FVector Here=GetActorLocation();
    double Limit=FMath::Square(225.);
    for(TActorIterator<ANightFighter> It(GetWorld());It;++It)
    {
        if(!It->Downed)continue;
        const double Range=FVector::DistSquared(Here,It->GetActorLocation());
        if(Range>Limit || !CanRevive(*It))continue;
        Best=*It;
        Limit=Range;
    }
    return Best;
}

bool ANightFighter::Revive(ANightFighter* Patient,uint16 Ticket)
{
    if(!HasAuthority() || !IsValid(Patient) || HandsBusy() || RescueTicket || SwingPhase()>=0 ||
       HealAt>=0 || (!Bot && (!Ticket || !IsValid(Pilot) || !Pilot->ActiveRound)) ||
       ReviveTarget()!=Patient)return false;
    Release();
    ReloadAt=SwapAt=-20.f;
    TradeItem.Reset();
    TradeConfirmed=false;
    Helping=true;
    Raising=Patient;
    RescueTicket=Bot?1:Ticket;
    RescueConfirmed=Bot;
    Patient->Rescuer=this;
    Patient->RescueStart=RescueContact=Now();
    Patient->ForceNetUpdate();
    ForceNetUpdate();
    return true;
}

void ANightFighter::RevivePulse(ANightFighter* Patient,uint16 Ticket,bool Confirm)
{
    if(!HasAuthority() || !Ticket || RescueTicket!=Ticket || Raising!=Patient)return;
    RescueContact=Now();
    RescueConfirmed|=Confirm;
}

float ANightFighter::ReviveProgress() const
{
    return Rescuer && RescueStart>=0.f?FMath::Clamp((Now()-RescueStart)/ReviveSeconds,0.f,1.f):0.f;
}

void ANightFighter::StopRevive()
{
    if(!HasAuthority() || !RescueTicket)return;
    if(IsValid(Raising) && Raising->Rescuer==this)
    {
        Raising->Rescuer=nullptr;
        Raising->RescueStart=-20.f;
        Raising->ForceNetUpdate();
    }
    if(IsValid(Pilot))Pilot->ClientAidDone(RescueTicket);
    Helping=false;
    Raising=nullptr;
    RescueTicket=0;
    ForceNetUpdate();
}

void ANightFighter::CheckRevive()
{
    // Only the authority can complete a rescue. A stale commit or a lost
    // release cannot pay out after a disconnect or a change of target.
    auto* Patient=Raising.Get();
    if(!Helping || !CanRevive(Patient) || Patient->Rescuer!=this ||
       (!Bot && (!IsValid(Pilot) || !Pilot->ActiveRound || Pilot->Fighter()!=this ||
                  !IsValid(Patient->Pilot) || !Patient->Pilot->ActiveRound || Now()-RescueContact>1.45f)) ||
       Now()-Patient->RescueStart>ReviveSeconds+3.f)
    {
        StopRevive();
        return;
    }
    if(!RescueConfirmed || Now()-Patient->RescueStart<ReviveSeconds)return;
    StopRevive();
    ++Performance.Revives;
    Patient->Downed=false;
    Patient->Health=ReviveHealth;
    Patient->Shield=0;
    Patient->KnockSource.Reset();
    Patient->OnRep_Downed();
    Patient->ForceNetUpdate();
    if(auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())
        for(ANightFighter* Other:Mode->Fighters)
            if(IsValid(Other) && Other!=this && Other!=Patient && Other->Pilot && Mode->Match->Squad(User,Other->User))
                Other->Pilot->ClientNotice(Patient->Alias+TEXT(" is back on their feet."));
    if(Pilot)Pilot->ClientPickup(TEXT("Revived ")+Patient->Alias,false);
    if(Patient->Pilot)Patient->Pilot->ClientPickup(Alias+TEXT(" got you back up."),false);
}
