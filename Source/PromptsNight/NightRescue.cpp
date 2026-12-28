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
            Other->Pilot->ClientNotice(Alias+TEXT(" is down. Get close and press E to revive."));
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

ANightFighter* ANightFighter::ReviveTarget() const
{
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
        if(*It==this || !It->Downed || !It->Alive() || !SameSide(**It,*State))continue;
        const FVector There=It->GetActorLocation();
        const double Range=FVector::DistSquared(Here,There);
        if(Range>Limit)continue;
        FCollisionQueryParams Sight(SCENE_QUERY_STAT(NightRevive),false,this);
        Sight.AddIgnoredActor(*It);
        if(GetWorld()->LineTraceTestByChannel(Here,There,ECC_Visibility,Sight))continue;
        Best=*It;
        Limit=Range;
    }
    return Best;
}

bool ANightFighter::Revive(ANightFighter* Patient)
{
    if(!HasAuthority() || !IsValid(Patient) || ReviveTarget()!=Patient)return false;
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
    return true;
}

void ANightPilot::ServerRevive_Implementation(ANightFighter* Patient)
{
    if(auto* F=Fighter())F->Revive(Patient);
}
