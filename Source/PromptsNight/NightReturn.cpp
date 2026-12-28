#include "NightPilot.h"
#include "NightMode.h"
#include "NightFighter.h"
#include "NightAmbulance.h"
#include "NightBook.h"
#include "NightFX.h"
#include "NightSound.h"
#include "Engine/World.h"

void ANightPilot::ReleaseAid(bool LetGo)
{
    auto* Van=AidVan.Get();
    if(!Van)return;
    if(LetGo && Playing() && Time()-AidPressed>=ANightAmbulance::HoldTime)
    {
        if(!AidCommitted)
        {
            AidCommitted=true;
            ServerAid(Van,AidTicket,2);
        }
        return;
    }
    AidVan.Reset();
    ServerAid(Van,AidTicket,0);
}

void ANightPilot::UpdateAid()
{
    auto* Van=AidVan.Get();
    if(!Van)return;
    if(!Playing() || !Van->Reachable(*Fighter()) || (!AidCommitted && !HeldKeys.Contains(EKeys::E)))
    {
        ReleaseAid();
        return;
    }
    const float Elapsed=Time()-AidPressed;
    if(Elapsed>ANightAmbulance::HoldTime+3.f){ReleaseAid();return;}
    if(!AidCommitted && Elapsed>=ANightAmbulance::HoldTime){ReleaseAid(true);return;}
    if(Time()-AidPulse>.23f)
    {
        AidPulse=Time();
        ServerAidPulse(Van,AidTicket);
    }
}
void ANightPilot::ServerAid_Implementation(ANightAmbulance* Van,uint16 Ticket,uint8 Action)
{
    auto* F=Fighter();
    if(!IsValid(Van) || !F || Van->GetWorld()!=GetWorld()){ClientAidDone(Ticket);return;}
    if(Action==1)
    {
        if(!Van->Start(*F,Ticket))ClientAidDone(Ticket);
        return;
    }
    if(Van->Medic!=F || Van->Serial!=Ticket)return;
    if(Action==0)Van->Stop(false);
    if(Action==2)Van->Pulse(*F,Ticket,true);
}
void ANightPilot::ServerAidPulse_Implementation(ANightAmbulance* Van,uint16 Ticket)
{
    if(IsValid(Van) && Fighter())Van->Pulse(*Fighter(),Ticket,false);
}
void ANightPilot::ClientAidDone_Implementation(uint16 Ticket)
{
    if(Ticket==AidTicket)AidVan.Reset();
}

bool ANightMode::ReturnPlayer(ANightFighter& Patient,ANightFighter& Medic,FVector At,FRotator Face)
{
    auto* P=Patient.Pilot.Get();
    const int Slot=Fighters.IndexOfByKey(&Patient);
    if(!HasAuthority() || Slot==INDEX_NONE || !IsValid(P) || !P->ActiveRound || P->Fighter()!=&Patient ||
       !Medic.Standing() || !Medic.Helping || Patient.ScoreIssued || Patient.Place<=1 || Patient.Bot || Medic.Bot ||
       !Match || Match->Practice || Match->Phase!=ENightPhase::Battle || !Match->Squad(Patient.User,Medic.User))return false;
    FActorSpawnParameters Options;
    Options.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
    auto* NewBody=GetWorld()->SpawnActor<ANightFighter>(At,Face,Options);
    if(!NewBody)return false;
    // Start with a clean animation and movement state. Only the player,
    // outfit and score survive. The prior rack is still loot on the island.
    NewBody->Enter(Patient.User,Patient.Alias,Patient.Skin,false,Patient.RoamSeed,true);
    NewBody->Takedowns=Patient.Takedowns;
    NewBody->Performance=Patient.Performance;
    NewBody->Pilot=P;
    NewBody->Staged=false;
    NewBody->Gliding=false;
    NewBody->Shield=0;
    NewBody->Health=100;
    P->Possess(NewBody);
    if(P->Fighter()!=NewBody){NewBody->Destroy();return false;}
    P->SetControlRotation(Face);
    NewBody->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    NewBody->ForceNetUpdate();
    Fighters[Slot]=NewBody;
    if(TideDebt.IsValidIndex(Slot))TideDebt[Slot]=0;
    ++Match->Alive;
    ++Medic.Performance.Recalls;
    for(ANightFighter* F:Fighters)
        if(F && F->KnockSource==&Patient)F->KnockSource=NewBody;
    Patient.Pilot=nullptr;
    Patient.Destroy();
    Match->ForceNetUpdate();
    P->ClientSetLocation(At,Face);
    P->ClientReturned(Match->Match,NewBody);
    for(ANightFighter* F:Fighters)
        if(IsValid(F) && F->Pilot && F!=NewBody && Match->Squad(Medic.User,F->User))
            F->Pilot->ClientPickup(NewBody->Alias+TEXT(" is back in the match."),false);
    UE_LOG(LogTemp,Display,TEXT("Night ambulance returned a squad member. %d in play"),Match->Alive);
    return true;
}

void ANightPilot::ClientReturned_Implementation(const FString& Ticket,ANightFighter* Body)
{
    if(!Book || Ticket!=MatchTicket || MatchTicket.IsEmpty() || Position!=0)return;
    Spectating.Reset();
    Watching=SquadWatching=InputMap=false;
    HitTarget.Reset();
    KillFlag=KnockFlag=CriticalFlag=false;
    Flash=HitTime=HurtTime=ShotTime=BreakTime=-10;
    PreviousControls=-1;
    Blur();
    Popup(ENightPopup::None);
    Menu(ENightScreen::Field);
    LookAt(Body);
    if(Body)GetWorld()->GetSubsystem<UNightFX>()->Burst(Body->GetActorLocation(),FVector::UpVector,34,0x78ffdf,338,5,.8f);
    GetWorld()->GetSubsystem<UNightSound>()->Play("GoldRise",.56f);
    Toast(TEXT("Back in! Find a chest to rearm."),4.f);
}
