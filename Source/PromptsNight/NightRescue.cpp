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
    LastBleedAt=Now();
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

void ANightFighter::CheckBleedOut()
{
    if(!HasAuthority() || !Downed || !Armed())return;
    // Advance whole intervals on the match clock. A hitch or an interrupted
    // revive must never reset the partial interval. No fake hit FX or damage
    // stats. The original knock gets credit through the normal death path.
    constexpr float SecondsPerHP=2.f;
    const int Loss=FMath::FloorToInt((Now()-LastBleedAt)/SecondsPerHP);
    if(Loss<1)return;
    LastBleedAt+=Loss*SecondsPerHP;
    if(Loss>=Health)
    {
        if(auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())
            Mode->Death(this,KnockSource.Get(),KnockCause,KnockModel);
        return;
    }
    Health-=Loss;
    ForceNetUpdate();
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
       (Patient->RescueCount>=NightRules::SquadSize-1 && Raising!=Patient) || !Standing() || Ride || Zipline() ||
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
    RescueContact=Now();
    Patient->RescueTeam.Add(this);
    Patient->RefreshRescuers();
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
    if(!RescueCount)return 0.f;
    return FMath::Clamp(1.f-(RescueDue-Now())*RescueCount/ReviveSeconds,0.f,1.f);
}

void ANightFighter::RefreshRescuers()
{
    // Settle the work earned at the old rate before changing the deadline.
    // Only the patient owns this clock. A late join never counts backwards.
    const float Left=ReviveSeconds*(1.f-ReviveProgress());
    RescueTeam.RemoveAll([this](const auto& Weak)
    {
        auto* Helper=Weak.Get();
        return !Helper || Helper->Raising!=this || !Helper->RescueTicket;
    });
    RescueCount=static_cast<uint8>(RescueTeam.Num());
    Rescuer=RescueCount?RescueTeam[0].Get():nullptr;
    RescueDue=RescueCount?Now()+Left/RescueCount:-20.f;
    ForceNetUpdate();
}

void ANightFighter::StopRevive()
{
    if(!HasAuthority() || !RescueTicket)return;
    auto* Patient=Raising.Get();
    if(IsValid(Pilot))Pilot->ClientAidDone(RescueTicket);
    Helping=false;
    Raising=nullptr;
    RescueTicket=0;
    RescueConfirmed=false;
    if(IsValid(Patient))Patient->RefreshRescuers();
    ForceNetUpdate();
}

void ANightFighter::StopRescuers()
{
    if(!HasAuthority() || !RescueCount)return;
    const auto Helpers=MoveTemp(RescueTeam);
    RescueCount=0;
    RescueDue=-20.f;
    Rescuer=nullptr;
    for(const auto& Weak:Helpers)
        if(auto* Helper=Weak.Get();Helper && Helper->Raising==this)Helper->StopRevive();
    ForceNetUpdate();
}

void ANightFighter::CheckRevive()
{
    // Once per patient, including when the first helper leaves the world.
    // A pulse only proves contact. E must still be held through the deadline.
    if(!HasAuthority() || !Downed || !RescueCount)return;
    bool Confirmed=false;
    const auto Helpers=RescueTeam;
    for(const auto& Member:Helpers)
    {
        auto* Helper=Member.Get();
        if(!Helper || Helper->Raising!=this || !Helper->RescueTicket)continue;
        auto* OwnerPilot=Helper->Pilot.Get();
        if(!Helper->Helping || !Helper->CanRevive(this) ||
           (!Helper->Bot && (!IsValid(OwnerPilot) || !OwnerPilot->ActiveRound || OwnerPilot->Fighter()!=Helper ||
                             !IsValid(Pilot) || !Pilot->ActiveRound || Now()-Helper->RescueContact>1.45f)) ||
           Now()>RescueDue+3.f)
        {
            Helper->StopRevive();
            continue;
        }
        Confirmed|=Helper->RescueConfirmed;
    }
    if(RescueTeam.ContainsByPredicate([this](const auto& Weak)
       {return !Weak.IsValid() || Weak->Raising!=this || !Weak->RescueTicket;}))RefreshRescuers();
    if(!Confirmed || !RescueCount || Now()<RescueDue || !IsValid(Rescuer))return;
    // Credit exactly one revive to the longest continuously active teammate.
    // All participating clients leave the hold together and get feedback.
    auto* First=Rescuer.Get();
    ++First->Performance.Revives;
    const int SavedCount=RescueCount;
    for(const auto& Weak:RescueTeam)
        if(auto* Helper=Weak.Get();Helper && Helper->Pilot)
            Helper->Pilot->ClientPickup(TEXT("Revived ")+Alias,false);
    StopRescuers();
    Downed=false;
    Health=ReviveHealth;
    Shield=0;
    KnockSource.Reset();
    OnRep_Downed();
    ForceNetUpdate();
    if(auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())
        for(ANightFighter* Other:Mode->Fighters)
            if(IsValid(Other) && Other!=this && Other->Pilot && Mode->Match->Squad(User,Other->User)
               && !Helpers.ContainsByPredicate([Other](const auto& Weak){return Weak.Get()==Other;}))
                Other->Pilot->ClientNotice(Alias+TEXT(" is back on their feet."));
    if(Pilot)Pilot->ClientPickup(SavedCount>1?FString(TEXT("Your squad got you back up.")):
                                 First->Alias+TEXT(" got you back up."),false);
}
