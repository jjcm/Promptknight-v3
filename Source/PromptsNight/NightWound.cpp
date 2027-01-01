#include "NightFighter.h"
#include "NightFX.h"
#include "NightSound.h"
#include "Performer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

void ANightFighter::OnRep_Wound(const FNightWound& Previous)
{
    if(GetNetMode()==NM_DedicatedServer || !FApp::CanEverRender())return;
    // On the host, a lethal hit is notified just before Death decides
    // if it was the winning shot. Let that call finish. A guest already
    // has the final hold from the same replication update.
    if((HasAuthority() && Health<=0 && Wound.Direct) || (FinalHold>0.f && DownTime()<FinalHold))
    {
        if(!PendingImpact.IsSet())PendingImpact=Previous;
        return;
    }
    ShowWound(Previous);
}
void ANightFighter::ShowWound(const FNightWound& Previous)
{
    // Wrap on purpose. A long match with a lot of healing shouldn't
    // change a small shield hit into a bonfire at the rollover.
    const int Blocked=uint16(Wound.Blocked-Previous.Blocked);
    const int Lost=uint16(Wound.Lost-Previous.Lost);
    const bool Broken=Previous.Breaks!=Wound.Breaks;
    if(!Blocked && !Lost)return;
    auto* World=GetWorld();
    const float Clock=World->GetTimeSeconds();
    if(Blocked)
    {
        WardEcho=FMath::Clamp(FMath::Max(Shield+Blocked,Clock-WardFlash<.28f?WardEcho:0),0,100);
        WardFlash=Clock;
        if(Broken)ShatterFlash=Clock;
    }
    if(Lost)
    {
        HealthEcho=FMath::Clamp(FMath::Max(Health+Lost,Clock-HealthFlash<.28f?HealthEcho:0),0,100);
        HealthFlash=Clock;
    }
    // Fighters are always relevant, even on the far side of the island.
    // Keep their state, but don't pay for distant particles or skin passes.
    const auto* PC=World->GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager || !Body)return;
    const FVector Contact=GetActorTransform().TransformPositionNoScale(Wound.Offset);
    if(FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(),Contact)>FMath::Square(30000.))return;
    const FVector Axis=GetActorTransform().TransformVectorNoScale(Wound.Normal);
    auto* Sound=World->GetSubsystem<UNightSound>();
    const float Shift=1.f+.016f*int((Wound.Blocked+Wound.Lost)%7)-.048f;
    if(Blocked || (Lost && Wound.Direct))
    {
        SurfaceHeat=Lost?(Blocked?.66f:1.f):0.f;
        SurfaceFlash=Clock;
        WardOrigin=Wound.Offset;
        WardAge=0.f;
        Glowing=true;
        UpdateWard();
        if(Blocked && Sound)Sound->At(this,Broken?"WardCrack":"WardTap",Contact,Broken?.76f:.421f,Shift);
    }
    if(Lost && Sound)Sound->At(this,"HealthHit",Contact,Wound.Direct?.38f:.19f,Shift);
    if(auto* FX=World->GetSubsystem<UNightFX>())
        FX->Combat.Impact(*Body,Contact,Axis,Blocked,Lost,Broken,Wound.Direct,Wound.Shot);
}

void ANightFighter::UpdateWard()
{
    const bool Cracked=ShatterFlash==SurfaceFlash;
    // Show the expanding front even if streaming stalls the first frame.
    // Clamp only the visual clock. Discard stale pulses after a long pause.
    const float Elapsed=GetWorld()->GetTimeSeconds()-SurfaceFlash;
    WardAge=FMath::Min(WardAge+.083f,Elapsed);
    const float Age=WardAge/(SurfaceHeat>.95f?.20f:Cracked?.43f:.33f);
    Glowing=Alive() && Age<1.f && Elapsed<.9f;
    Body->Ward(GetActorTransform().TransformPositionNoScale(WardOrigin),Glowing?Age:1.f,Cracked,
               GetActorTransform().TransformVectorNoScale(Wound.Normal),SurfaceHeat);
}
