#include "NightEvents.h"
#include "NightFighter.h"
#include "NightFX.h"
#include "NightSound.h"
#include "NightRules.h"
#include "ReefGeometry.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"

// The cable and its rider share this curve in either direction. At the
// upper stop the lip begins 116 cm before the anchor, plus up to 38 cm of
// capsule radius. The most oblique approach stretches that run to 245 cm.
// A straight line to the anchor hits the fascia on steeper climbs.
FVector NightEvents::CableSpot(FVector A,FVector B,double Fraction)
{
    const double T=FMath::Clamp(Fraction,0.,1.);
    const double Span=FVector::Dist2D(A,B),Remaining=Span*(1.-T);
    const double Shelf=FMath::Min(285.,Span*.09),Blend=FMath::Min(1900.,Span*.5);
    FVector Spot=FMath::Lerp(A,B,T);
    if(B.Z>A.Z && Span>1. && Remaining<Blend)
    {
        // Hermite blend with the original grade on the outer side and
        // zero grade at the shelf. Endpoints and post heights do not move.
        const double U=FMath::Max(0.,(Remaining-Shelf)/(Blend-Shelf));
        const double Run=U*U*(Blend*(3.-2.*U)+(Blend-Shelf)*(U-1.));
        Spot.Z=B.Z-(B.Z-A.Z)*Run/Span;
    }
    Spot.Z+=48.-4.*T*(1.-T)*FMath::Min(31.,.006*Span);
    return Spot;
}
void ANightFighter::StartCable(ANightEvent& Line,bool FromTop)
{
    if(!HasAuthority() || !Standing() || HandsBusy() || Gliding || !Line.Allows(*this))return;
    Release();
    IsAiming=Sprinting=Walking=false;
    HealAt=SwapAt=ReloadAt=SwingAt=-20;
    StopJumping();
    UnCrouch();
    SpringCredit=0.;
    CableJump=false;
    FromHigh=FromTop;
    CableTime=Now();
    Cable=&Line;
    OnRep_Cable();
    ForceNetUpdate();
}
void ANightFighter::OnRep_Cable()
{
    auto* Move=GetCharacterMovement();
    CableT=-1.f;
    bUseControllerRotationYaw=!Zipline() && !Ride && !Bot;
    if(Zipline())
    {
        Move->StopMovementImmediately();
        Move->DisableMovement();
        SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
        Travel()->Reach=false;
    }
    else if(Alive() && !Ride && Move->MovementMode==MOVE_None)
        Move->SetMovementMode(MOVE_Falling);
    if(GetNetMode()!=NM_DedicatedServer && FApp::CanEverRender())
        GetWorld()->GetSubsystem<UNightSound>()->Event(Zipline()?ENightSoundEvent::ZipStart:ENightSoundEvent::ZipStop,GetActorLocation());
}
void ANightFighter::EndCable(bool JumpOff)
{
    // Predict a local jump as soon as Space is pressed. A passive proxy
    // waits for the authoritative detach, including normal end-of-line.
    if(!Zipline() || (!HasAuthority() && !(JumpOff && IsLocallyControlled())))return;
    FVector Motion(0,0,0);
    if(JumpOff && IsValid(Cable))
        Motion=(Cable->End-Cable->Origin).GetSafeNormal2D()*(FromHigh?-817.:817.)+FVector(0,0,354);
    Cable=nullptr;
    OnRep_Cable();
    if(JumpOff && Standing())
    {
        if(HasAuthority())CableJump=true;
        LaunchCharacter(Motion,true,true);
    }
    ForceNetUpdate();
}
void ANightFighter::SlideCable(float Dt)
{
    if(!IsValid(Cable) || !Standing()){EndCable();return;}
    const FVector A=Cable->Origin,B=Cable->End;
    const FVector Axis=FromHigh?A-B:B-A;
    SetActorRotation(FRotator(0.,Axis.Rotation().Yaw,0.));
    const float Duration=FMath::Max(1.25,float(FVector::Distance(A,B)/(FromHigh?2130.:1670.)));
    const float Phase=FMath::Max(0.f,Now()-CableTime);
    if(CableT<0 || HasAuthority() || FMath::Abs(Phase-CableT)>.3f)CableT=Phase;
    else {CableT+=Dt;CableT+=FMath::Clamp(Phase-CableT,-.17f*Dt,.17f*Dt);}
    const double Frac=FMath::Clamp(CableT/Duration,0.f,1.f);
    const FVector Foot=NightEvents::CableSpot(A,B,FromHigh?1.-Frac:Frac);
    const FVector At=Foot+FVector(0.,0.,GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    // Endpoints were surveyed before placing the cable. A car, a
    // teammate or a later prop must still not let us pass through a wall.
    if(HasAuthority())
    {
        FHitResult Surface;
        SetActorLocation(At,true,&Surface,ETeleportType::None);
        if(Surface.IsValidBlockingHit() && !Cast<ANightFighter>(Surface.GetActor())){EndCable();return;}
    }
    else SetActorLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
    if(Frac>=1.)EndCable();
}
bool ANightEvent::Allows(const ANightFighter& Fighter) const
{
    if(!Fighter.Standing() || Fighter.HandsBusy() || Fighter.Gliding || Wrecked())return false;
    const FVector Eye=Fighter.GetActorLocation();
    FVector Aim;
    if(Kind==ENightEvent::Cable || Kind==ENightEvent::Pad)
    {
        Aim=Kind==ENightEvent::Cable && FVector::DistSquared(Eye,End)<FVector::DistSquared(Eye,Origin)?End:Origin;
        Aim.Z+=90.;
        if(FVector::DistSquared(Eye,Aim)>FMath::Square(235.))return false;
    }
    else if(Kind==ENightEvent::Door)
    {
        const FVector Local=GetActorTransform().InverseTransformPosition(Eye);
        if(FMath::Abs(Local.X)>220. || FMath::Abs(Local.Y)>240. || FMath::Abs(Local.Z-113.)>160.)return false;
        Aim=WorldPoint(FVector(0,FMath::Clamp(Local.Y,-179.,179.),122));
    }
    else return false;
    FCollisionQueryParams Check(SCENE_QUERY_STAT(CableAccess),false,&Fighter);
    Check.AddIgnoredActor(this);
    return !GetWorld()->LineTraceTestByChannel(Eye,Aim,ECC_Visibility,Check);
}
ANightEvent* ANightEvent::Nearby(const ANightFighter& Fighter)
{
    if(Fighter.HandsBusy() || Fighter.Gliding)return nullptr;
    ANightEvent* Best=nullptr;
    double D=MAX_dbl;
    const FVector P=Fighter.GetActorLocation();
    for(TActorIterator<ANightEvent> It(Fighter.GetWorld());It;++It)
    {
        if(It->Kind!=ENightEvent::Cable && It->Kind!=ENightEvent::Pad && It->Kind!=ENightEvent::Door)continue;
        const double To=It->Kind==ENightEvent::Cable?FMath::Min(FVector::DistSquared(It->End,P),FVector::DistSquared(It->Origin,P)):
            FVector::DistSquared(It->Origin,P);
        if(To<FMath::Min(D,440.*440.) && It->Allows(Fighter)){Best=*It;D=To;}
    }
    return Best;
}
FString ANightEvent::Verb() const
{
    if(Kind==ENightEvent::Pad)return TEXT("LAUNCH");
    if(Kind==ENightEvent::Cable)return TEXT("RIDE ZIPLINE");
    return Active?TEXT("CLOSE SHUTTER"):TEXT("OPEN SHUTTER");
}
FString ANightEvent::Hint() const
{
    if(Kind==ENightEvent::Pad)return TEXT("Spring into the air");
    if(Kind==ENightEvent::Cable)return FString::Printf(TEXT("%.0f m  ·  Space to jump"),FVector::Distance(Origin,End)*.01);
    return TEXT("Service bay");
}
void ANightEvent::JumpFlash_Implementation()
{
    if(!LocalArt())return;
    GetWorld()->GetSubsystem<UNightSound>()->Event(ENightSoundEvent::LaunchPad,Origin);
    GetWorld()->GetSubsystem<UNightFX>()->Burst(Origin+FVector(0,0,23),FVector::UpVector,24,0x56f9ff,453,5,.52);
}
bool ANightEvent::Use(ANightFighter& Fighter)
{
    if(!HasAuthority() || !Allows(Fighter))return false;
    const FVector P=Fighter.GetActorLocation();
    if(Kind==ENightEvent::Cable)
    {
        Fighter.StartCable(*this,FVector::DistSquared(P,End)<FVector::DistSquared(P,Origin));
        return Fighter.Zipline();
    }
    const float T=Fighter.Now();
    if(T-Switched<.72f)return false;
    if(Kind==ENightEvent::Pad)
    {
        // The pad pays for its own ascent. A cliff below it still hurts.
        const double Gravity=FMath::Max(1.,double(FMath::Abs(Fighter.GetCharacterMovement()->GetGravityZ())));
        Fighter.CableJump=false;
        Fighter.SpringCredit=1960.*1960./(2.*Gravity);
        Fighter.LaunchCharacter(Fighter.GetActorForwardVector()*885.+FVector(0,0,1960),true,true);
        JumpFlash();
    }
    else
    {
        if(Active && GetWorld()->OverlapAnyTestByObjectType(WorldPoint(FVector(0,0,156)),GetActorQuat(),
            FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects),
            FCollisionShape::MakeBox(FVector(39,226,152)),FCollisionQueryParams(SCENE_QUERY_STAT(BayDoor),false,this)))return false;
        Active=!Active;
    }
    Switched=T;
    Changed();
    ForceNetUpdate();
    return true;
}
