#include "NightMode.h"
#include "NightPilot.h"
#include "NightFighter.h"
#include "NightOnline.h"
#include "NightBook.h"
#include "NightRules.h"
#include "NightBuggy.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

// The original combat seat owns the body, trial and score. Neither a
// possession change nor a party edit transfers the account or relay slot.
bool ANightMode::CanOffer(const ANightPilot& From) const
{
    if(!Online || !Match || Match->Practice || !From.ActiveRound || !From.WatchSide ||
       (Match->Phase!=ENightPhase::Drop && Match->Phase!=ENightPhase::Battle))return false;
    return Pilots.ContainsByPredicate([&](const ANightPilot* P)
    {
        return IsValid(P) && P!=&From && P->HasSeat && P->Observer && !P->Retired &&
               P->WatchSide==From.WatchSide && !P->GetPawn() && P->GetNetConnection();
    });
}

bool ANightMode::Offer(ANightPilot& From,ANightFighter& Body)
{
    if(!Body.Alive() || Body.ScoreIssued || Body.Bot || Body.Pilot!=&From || !CanOffer(From))return false;
    FVacancy& Open=Vacancies.Add(Body.User);
    Open.Body=&Body;
    Open.Side=From.WatchSide;
    Open.Team=From.SquadId;
    Open.Until=NightRules::Now(GetWorld())+6.f;
    Open.Owned=From.OwnsRequested;
    Open.Title=From.SkinTitle;
    Open.Rival=From.RivalSkin;
    Open.Recovered=From.RecoveredSkin;
    Open.Look=From.GetControlRotation();
    From.ActiveRound=false;
    From.Retired=true;
    Body.Trigger(false);
    Body.SetControls(false,false,false,false);
    Body.StopRevive();
    if(IsValid(Body.Ride) && Body.Ride->Driver==&Body)Body.Ride->SetPedals(0);
    Body.Pilot=nullptr;
    if(From.GetPawn()==&Body)From.UnPossess();
    Body.ForceNetUpdate();
    // Pilots were sorted by reservation slot before boarding. This gives
    // simultaneous volunteers a stable order even after connection churn.
    for(ANightPilot* P:Pilots)
        if(IsValid(P) && P->Observer && P->AutoSub && Substitute(*P,Body.User))return true;
    RefreshOffers();
    return true;
}

void ANightMode::RefreshOffers()
{
    for(ANightPilot* P:Pilots)
    {
        if(!IsValid(P) || !P->Observer || P->Retired)continue;
        const FVacancy* First=nullptr;
        for(const auto& Pair:Vacancies)
        {
            const auto& Open=Pair.Value;
            if(Open.Side==P->WatchSide && Open.Body.IsValid() && Open.Body->Alive() &&
               (!First || First->Until>Open.Until))First=&Open;
        }
        const FString Id=First?First->Body->User:FString();
        if(P->Vacancy!=Id)
        {
            P->Vacancy=Id;
            P->ClientVacancy(Match->Match,Id,First?First->Body->Alias:FString(),First?First->Until:0.f);
        }
    }
}

void ANightMode::CheckOffers()
{
    if(Vacancies.IsEmpty())return;
    const float Now=NightRules::Now(GetWorld());
    TArray<ANightFighter*,TInlineAllocator<8>> Expired;
    for(const auto& Pair:Vacancies)
    {
        const auto& Open=Pair.Value;
        if(Open.Body.IsValid() && Open.Body->Alive() && (Now>=Open.Until ||
            !Pilots.ContainsByPredicate([&](const ANightPilot* P)
            {return IsValid(P) && P->Observer && !P->Retired && P->WatchSide==Open.Side;})))
            Expired.Add(Open.Body.Get());
    }
    for(auto* F:Expired)
        if(F->Alive() && Vacancies.Contains(F->User))Death(F,nullptr,NightRules::Departure);
}

bool ANightMode::Substitute(ANightPilot& P,const FString& Seat)
{
    const auto* Slot=Vacancies.Find(Seat);
    if(!Online || !Match || (Match->Phase!=ENightPhase::Drop && Match->Phase!=ENightPhase::Battle) ||
       !Slot || !P.HasSeat || !P.Observer || P.Retired || P.ActiveRound || P.GetPawn() ||
       !P.GetNetConnection() || !Pilots.Contains(&P) || !P.WatchSide || P.WatchSide!=Slot->Side ||
       NightRules::Now(GetWorld())>=Slot->Until)return false;
    ANightFighter* Body=Slot->Body.Get();
    if(!Body || Body->Bot || Body->User!=Seat || Body->Pilot || Body->GetController() ||
       !Body->Alive() || Body->ScoreIssued || !Fighters.Contains(Body))return false;
    const auto Velocity=Body->GetVelocity();
    P.Possess(Body);
    if(P.Fighter()!=Body)return false;
    Body->GetCharacterMovement()->Velocity=Velocity;
    Body->Pilot=&P;
    P.ActiveRound=true;
    P.Observer=false;
    P.PlayingFor=Body->User;
    P.SquadId=Slot->Team;
    P.OwnsRequested=Slot->Owned;
    P.SkinTitle=Slot->Title;
    P.RivalSkin=Slot->Rival;
    P.RecoveredSkin=Slot->Recovered;
    P.SetControlRotation(Slot->Look);
    P.ClientSetRotation(Slot->Look,true);
    P.ClientSubstitute(Match->Match,Body->User);
    Vacancies.Remove(Body->User);
    P.Vacancy.Reset();
    Body->ForceNetUpdate();
    RefreshOffers();
    for(ANightPilot* Peer:Pilots)
        if(IsValid(Peer) && Peer!=&P && !Peer->Retired && Peer->WatchSide==P.WatchSide)
            Peer->ClientNotice(P.Display+TEXT(" is playing for ")+Body->Alias);
    UE_LOG(LogTemp,Display,TEXT("Night substitution accepted side %d automatic %d"),P.WatchSide,int(P.AutoSub));
    return true;
}

void ANightPilot::ClientVacancy_Implementation(const FString& Ticket,const FString& Seat,const FString& Alias,float Until)
{
    if(!Service || !Service->Observing() || Ticket!=MatchTicket || !SquadWatching)return;
    Vacancy=Seat;
    VacantName=Alias;
    VacancyUntil=Until;
}

void ANightPilot::ServerSubstitute_Implementation(const FString& Ticket,const FString& Seat)
{
    auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
    if(Mode && Mode->Match && Mode->Match->Match==Ticket && !Seat.IsEmpty() && Vacancy==Seat)
        Mode->Substitute(*this,Seat);
}

void ANightPilot::ClientSubstitute_Implementation(const FString& Ticket,const FString& Seat)
{
    if(!Service || !Service->Observing() || MatchTicket!=Ticket || Ticket.IsEmpty())return;
    const auto& Mine=Service->Seats[Service->Slot];
    const auto* Player=Service->Seats.FindByPredicate([&](const auto& S)
    {return !S.Observer && S.Side==Mine.Side && S.Id==Seat;});
    if(!Player)return;
    PlayingFor=Service->PlayingFor=Seat;
    ReviewKey=Player->Skin;
    Vacancy.Reset();
    Spectating.Reset();
    Watching=SquadWatching=MiniHeld=InputMap=InventoryHeld=false;
    Position=Eliminations=DamageNumber=ShieldNumber=0;
    ReportRows.Reset();
    ShowReport=LeavingEarly=false;
    HitTarget.Reset();
    PreviousControls=-1;
    ClearSignals();
    Blur();
    Popup(ENightPopup::None);
    Menu(ENightScreen::Field);
    LookAt(Fighter());
    Toast(TEXT("Playing for ")+Player->Name,4.f);
}

void ANightPilot::ClientSquadOut_Implementation(const FString& Ticket)
{
    if(!Service || !Service->Observing() || Ticket!=MatchTicket || !SquadWatching)return;
    Vacancy.Reset();
    SquadWatching=false;
    Spectating.Reset();
    Watch(1);
    Toast(TEXT("Squad out  •  A / D to watch other players."),4.f);
}

// Resolve a voluntary departure while the connection still exists. A lost
// connection uses PawnLeavingGame instead. Both converge on Mode::Leave.
void ANightPilot::ServerDepart_Implementation(const FString& Ticket)
{
    auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Mode || !Mode->Online || !Mode->Match || Mode->Match->Match!=Ticket || !HasSeat || Observer)return;
    const bool HandedOff=ActiveRound && Mode->Leave(this);
    ClientDepart(Ticket,HandedOff);
}

void ANightPilot::ClientDepart_Implementation(const FString& Ticket,bool HandedOff)
{
    if(!LeavingEarly || Ticket!=MatchTicket || !Service || !Service->Matched())return;
    LeavingEarly=false;
    if(!IsHost())
    {
        if(HandedOff && PlayingFor.IsEmpty() && Book)Book->ReleaseToHost(Ticket);
        ExitRoom();
        return;
    }
    // The first playing slot still serves the world, even after handing
    // control to an observer. Keep its trial pending until settlement.
    Retired=HostingOnly=true;
    Watching=SquadWatching=false;
    Spectating.Reset();
    Service->Panel=0;
    Service->PartyAction(TEXT("retire"));
    Menu(ENightScreen::Network);
}
