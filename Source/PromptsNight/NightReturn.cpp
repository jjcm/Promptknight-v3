#include "NightPilot.h"
#include "NightMode.h"
#include "NightDiagnostics.h"
#include "NightFighter.h"
#include "NightAmbulance.h"
#include "NightBook.h"
#include "NightFX.h"
#include "NightSound.h"
#include "Engine/World.h"

namespace
{
bool AidReady(AActor* Subject,float Elapsed)
{
    if(auto* Patient=Cast<ANightFighter>(Subject))
    {
        // Multiple helpers may finish before our personal five seconds.
        // Retain the solo fallback for a slow first replication. Only the
        // host can award a revive, at the current shared deadline.
        return Patient->ReviveProgress()>=1.f || Elapsed>=ANightFighter::ReviveSeconds;
    }
    return Elapsed>=ANightAmbulance::HoldTime;
}
}

void ANightPilot::ReleaseAid(bool LetGo)
{
    AActor* Subject=AidSubject.Get();
    if(!Subject)return;
    if(LetGo && Playing() && AidReady(Subject,Time()-AidPressed))
    {
        if(!AidCommitted)
        {
            AidCommitted=true;
            ServerAid(Subject,AidTicket,2);
        }
        return;
    }
    AidSubject.Reset();
    ServerAid(Subject,AidTicket,0);
}

void ANightPilot::UpdateAid()
{
    AActor* Subject=AidSubject.Get();
    if(!Subject)return;
    auto* Van=Cast<ANightAmbulance>(Subject);
    const float Needed=Van?ANightAmbulance::HoldTime:ANightFighter::ReviveSeconds;
    const float Elapsed=Time()-AidPressed;
    auto* F=Fighter();
    if(!Playing() || !F || (!AidCommitted && !HeldKeys.Contains(EKeys::E)) || Elapsed>Needed+3.f ||
       !(Van?Van->Reachable(*F):F->CanRevive(Cast<ANightFighter>(Subject))))
    {
        ReleaseAid();
        return;
    }
    if(!AidCommitted && AidReady(Subject,Elapsed)){ReleaseAid(true);return;}
    if(Time()-AidPulse>.23f)
    {
        AidPulse=Time();
        ServerAidPulse(Subject,AidTicket);
    }
}
void ANightPilot::ServerAid_Implementation(AActor* Subject,uint16 Ticket,uint8 Action)
{
    auto* F=Fighter();
    if(!Ticket || !IsValid(Subject) || !F || Subject->GetWorld()!=GetWorld()){ClientAidDone(Ticket);return;}
    auto* Van=Cast<ANightAmbulance>(Subject);
    auto* Patient=Cast<ANightFighter>(Subject);
    if(Action==1)
    {
        if(!(Van?Van->Start(*F,Ticket):F->Revive(Patient,Ticket)))ClientAidDone(Ticket);
        return;
    }
    if(Van && Van->Medic==F && Van->Serial==Ticket)
    {
        if(Action==0)Van->Stop(false);
        if(Action==2)Van->Pulse(*F,Ticket,true);
    }
    else if(Patient && F->Raising==Patient && F->RescueTicket==Ticket)
    {
        if(Action==0)F->StopRevive();
        if(Action==2)F->RevivePulse(Patient,Ticket,true);
    }
}
void ANightPilot::ServerAidPulse_Implementation(AActor* Subject,uint16 Ticket)
{
    auto* F=Fighter();
    if(!F || !IsValid(Subject))return;
    if(auto* Van=Cast<ANightAmbulance>(Subject))Van->Pulse(*F,Ticket,false);
    else if(auto* Patient=Cast<ANightFighter>(Subject))F->RevivePulse(Patient,Ticket,false);
}
void ANightPilot::ClientAidDone_Implementation(uint16 Ticket)
{
    if(Ticket==AidTicket)AidSubject.Reset();
}

bool ANightMode::ReturnPlayer(ANightFighter& Patient,ANightFighter& Medic,FVector At,FRotator Face)
{
    auto* P=Patient.Pilot.Get();
    const int Slot=Fighters.IndexOfByKey(&Patient);
    if(!HasAuthority() || Slot==INDEX_NONE || !IsValid(P) || !P->ActiveRound || P->Fighter()!=&Patient ||
       !Medic.Standing() || !Medic.Helping || !Patient.TokenRecovered || Patient.ScoreIssued || Patient.Place<=1 || Patient.Bot || Medic.Bot ||
       !Match || Match->Practice || Match->Phase!=ENightPhase::Battle || !Match->Squad(Patient.User,Medic.User))return false;
    FActorSpawnParameters Options;
    Options.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
    auto* NewBody=GetWorld()->SpawnActor<ANightFighter>(At,Face,Options);
    if(!NewBody)return false;
    // Start with a clean animation and movement state. Only the player,
    // outfit and score survive. The prior rack is still loot on the island.
    NewBody->Enter(Patient.User,Patient.Alias,Patient.Skin,false,Patient.RoamSeed,true);
    NewBody->Takedowns=Patient.Takedowns;
    NewBody->Performance=Patient.Performance;
    NewBody->WeaponLog=Patient.WeaponLog;
    NewBody->CopyWildlifeTrackerFrom(Patient);
    NewBody->Pilot=P;
    NewBody->Shield=0;
    NewBody->Health=100;
    P->Possess(NewBody);
    if(P->Fighter()!=NewBody){NewBody->Destroy();return false;}
    P->SetControlRotation(Face);
    NewBody->LaunchFromSky();
    Fighters[Slot]=NewBody;
    if(TideDebt.IsValidIndex(Slot))TideDebt[Slot]=0;
    ++Match->Alive;
    ++Medic.Performance.Recalls;
    for(ANightFighter* F:Fighters)
        if(F && F->KnockSource==&Patient)F->KnockSource=NewBody;
    Patient.Pilot=nullptr;
    Patient.Destroy();
    Match->ForceNetUpdate();
    NightDiagnostics::Event("ambulance redeploy",Slot,Match->Alive);
    P->ClientSetLocation(NewBody->GetActorLocation(),Face);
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
    Toast(TEXT("You’re back! Glide down and find a chest."),4.f);
}
