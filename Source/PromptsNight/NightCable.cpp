#include "NightEvents.h"
#include "NightMountainLines.h"
#include "Performer.h"
#include "NightFighter.h"
#include "NightFX.h"
#include "NightSound.h"
#include "NightRules.h"
#include "NightMode.h"
#include "GameFramework/PlayerState.h"
#include "ReefGeometry.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"

// The cable and its rider share this curve in either direction. At the
// upper stop the lip begins 116 cm before the anchor, plus up to 38 cm of
// capsule radius. The most oblique approach stretches that run to 245 cm.
// A straight line to the anchor hits the fascia on steeper climbs.
FVector NightEvents::CableSpot(FVector A,FVector B,double Fraction,bool Mountain)
{
    const double T=FMath::Clamp(Fraction,0.,1.);
    const double Span=FVector::Dist2D(A,B),Remaining=Span*(1.-T);
    FVector Spot=FMath::Lerp(A,B,T);
    if(Mountain && Span>NightLines::Jib)
    {
        // A taut free span, followed by a short flat transfer over the
        // upper landing. The sheave sits just past the outside railing.
        const double Run=FMath::Min(1.,Span*T/(Span-NightLines::Jib));
        Spot.Z=FMath::Lerp(A.Z,B.Z,Run)+48.-4.*Run*(1.-Run)*FMath::Min(31.,.006*Span);
        return Spot;
    }
    const double Shelf=FMath::Min(285.,Span*.09),Blend=FMath::Min(1900.,Span*.5);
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
bool ANightEvent::MountainCable() const
{
    return Kind==ENightEvent::Cable && Number>=NightLines::Stations;
}
FVector ANightEvent::CablePoint(double Fraction) const
{
    return NightEvents::CableSpot(Origin,End,Fraction,MountainCable());
}
namespace
{
float RideDuration(const ANightEvent& Line,bool Down)
{
    return FMath::Max(1.25f,float(FVector::Distance(Line.Origin,Line.End)/(Down?2130.:1670.)));
}

// The visible cable is 184 cm above CablePoint, the rider's foot path.
// Sweep the matching point on the player through the same curved path.
// A single projection onto the end-to-end chord misses the flat upper jib.
double ClosestGrip(const ANightEvent& Line,const FVector& A,const FVector& B,double& Best)
{
    const FVector Axis=Line.End-Line.Origin;
    const double Span=Axis.Size2D();
    if(Span<1.)return -1.;
    const double Lip=Line.MountainCable()?NightLines::Jib:FMath::Min(285.,Span*.09);
    const double Last=FMath::Clamp(1.-Lip/Span,0.,1.);
    double Found=-1.,From=0.;
    FVector Left=Line.CablePoint(From);
    auto Test=[&](double To)
    {
        const FVector Right=Line.CablePoint(To);
        FVector Feet,Wire;
        FMath::SegmentDistToSegmentSafe(A,B,Left,Right,Feet,Wire);
        const double Dist=FVector::DistSquared(Feet,Wire);
        if(Dist<Best)
        {
            const double D=(Wire-Left)|(Right-Left);
            Found=FMath::Lerp(From,To,FMath::Clamp(D/FMath::Max(1.,FVector::DistSquared(Left,Right)),0.,1.));
            Best=Dist;
        }
        Left=Right;From=To;
    };
    for(int I=1;I<=12;++I)Test(Last*I/12.);
    Test(1.);
    return Found;
}
}

bool ANightFighter::CatchCable(const FVector& Previous)
{
    if(!WantsCable || !Standing() || Gliding || HandsBusy() || Staged || Winner)return false;
    const FVector Here=GetActorLocation();
    const FVector Half(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    const FVector A=Previous-Half,B=Here-Half;
    constexpr double Reach=112.;
    const FBox Path=FBox(A.ComponentMin(B),A.ComponentMax(B)).ExpandBy(Reach+50.);
    double Best=Reach*Reach,Along=0.;
    ANightEvent* Pick=nullptr;
    auto Consider=[&](ANightEvent* Line)
    {
        if(!Line || Line->Kind!=ENightEvent::Cable || Line->Wrecked())return;
        if(Line==LastCable.Get() && Now()-CableLeftAt<.30f)return;
        const FVector Low=Line->Origin.ComponentMin(Line->End),High=Line->Origin.ComponentMax(Line->End);
        if(!Path.Intersect(FBox(Low,High)))return;
        const double T=ClosestGrip(*Line,A,B,Best);
        if(T>=0.){Pick=Line;Along=T;}
    };
    if(const auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())
    {
        // The island indexes every cable once during formation, even with no bots.
        for(const auto& Entry:Mode->BotSignals)Consider(Entry.Get());
    }
    else if(IsLocallyControlled())
    {
        // Only while airborne with E held. Distant events are not always
        // network relevant so resolve against the current replicated set.
        for(TActorIterator<ANightEvent> It(GetWorld());It;++It)Consider(*It);
    }
    if(!Pick)return false;
    const FVector Target=Pick->CablePoint(Along)+Half;
    FCollisionQueryParams Check(SCENE_QUERY_STAT(CableCatch),false,this);
    if(GetWorld()->SweepTestByChannel(Here,Target,FQuat::Identity,ECC_Pawn,GetCapsuleComponent()->GetCollisionShape(),Check))
        return false;
    // A vertical fall pulls downhill, a running jump can carry uphill.
    // Use the actual local pitch, including sag and level terminal spans.
    const FVector Tangent=(Pick->CablePoint(Along+.001)-Pick->CablePoint(Along-.001)).GetSafeNormal();
    const double Speed=GetCharacterMovement()->Velocity|Tangent;
    const bool Down=FMath::Abs(Speed)>1.?Speed<0.:Along>.5;
    if(!HasAuthority())
    {
        BeforeGrip=GetCharacterMovement()->Velocity;
        HadJump=CableJump;
    }
    AttachCable(*Pick,Down,Down?1.-Along:Along);
    if(!HasAuthority())PendingCable=Pick;
    return true;
}
void ANightFighter::StartCable(ANightEvent& Line,bool FromTop)
{
    if(!HasAuthority() || !Standing() || HandsBusy() || Gliding || !Line.Allows(*this))return;
    AttachCable(Line,FromTop,0.);
}
void ANightFighter::AttachCable(ANightEvent& Line,bool Down,double Progress)
{
    Release();
    IsAiming=Sprinting=Walking=false;
    HealAt=SwapAt=ReloadAt=SwingAt=-20;
    StopJumping();
    UnCrouch();
    SpringCredit=0.;
    CableJump=false;
    FromHigh=Down;
    // Backdate the shared ride clock so observers start at the grab point.
    const float Elapsed=float(Progress*RideDuration(Line,Down));
    CableSeatAt=Now();
    CableTime=CableSeatAt-Elapsed;
    Cable=&Line;
    OnRep_Cable();
    if(Progress>0.)CableT=Elapsed;
    ForceNetUpdate();
}
void ANightFighter::OnRep_Cable()
{
    auto* Move=GetCharacterMovement();
    const bool Confirmed=Zipline() && Cable==PendingCable.Get();
    PendingCable.Reset();
    if(!Confirmed)CableT=-1.f;
    if(!Zipline() && Body)Body->ShowTrolley(nullptr);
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
    if(!Confirmed && GetNetMode()!=NM_DedicatedServer && FApp::CanEverRender())
        GetWorld()->GetSubsystem<UNightSound>()->Event(Zipline()?ENightSoundEvent::ZipStart:ENightSoundEvent::ZipStop,GetActorLocation());
}
void ANightFighter::OnRep_CableJump()
{
    if(CableJump && GetNetMode()!=NM_DedicatedServer && FApp::CanEverRender())
        GetWorld()->GetSubsystem<UNightFX>()->SafeFall(*this);
}
FVector ANightFighter::CableVelocity() const
{
    if(!IsValid(Cable) || CableT<0.f)return FVector::ZeroVector;
    const double Duration=RideDuration(*Cable,FromHigh);
    const double T=FMath::Clamp(CableT/Duration,0.,1.);
    const auto Point=[&](double U){return Cable->CablePoint(FromHigh?1.-U:U);};
    const double A=FMath::Max(0.,T-.002),B=FMath::Min(1.,T+.002);
    return (Point(B)-Point(A))/((B-A)*Duration);
}
int32 ANightFighter::CableMark() const
{
    if(!IsValid(Cable))return 0;
    // The identifier also distinguishes two successive trips in opposite
    // directions. The lower bits describe where the rider saw the trolley.
    const int32 Trip=1+2*Cable->Number+int32(FromHigh);
    const float Phase=FMath::Clamp(CableT/RideDuration(*Cable,FromHigh),0.f,1.f);
    return (Trip<<16)|FMath::RoundToInt(Phase*65535.f);
}
void ANightFighter::JumpFromCable(int32 Mark)
{
    if(!HasAuthority() || !IsValid(Cable) || !Standing() || Mark<0 || (Mark>>16)!=(CableMark()>>16))return;
    // During a round trip the trolley can move several metres downhill.
    // Honour only a recently traversed point on this exact cable. Sweep
    // back from the current capsule and never cross a new obstruction.
    if(!IsLocallyControlled() && CableT>0.f)
    {
        const auto* Player=GetPlayerState();
        const float RTT=Player?Player->GetPingInMilliseconds()*.001f:0.f;
        const float Window=FMath::Min(Now()-CableSeatAt,FMath::Clamp(RTT+.12f,.135f,.55f));
        const float Duration=RideDuration(*Cable,FromHigh);
        const float Age=CableT-float(double(Mark&65535)/65535.*Duration);
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightCatchTrace")))
            UE_LOG(LogTemp,Display,TEXT("Cable release age %.4f rtt %.4f window %.4f"),Age,RTT,Window);
#endif
        if(Age>0.f && Window>0.f && Age<=Window+.12f)
        {
            // A marginally late packet gets a bounded correction instead
            // of snapping all the way forward to the server trolley.
            const double T=FMath::Clamp(double(CableT-FMath::Min(Age,Window))/Duration,0.,1.);
            const FVector At=Cable->CablePoint(FromHigh?1.-T:T)+
                FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
            FHitResult Hit;
            SetActorLocation(At,true,&Hit,ETeleportType::None);
        }
    }
    EndCable(ECableExit::Jump);
}
// Share the replicated sparkle and single-landing credit with shockwaves.
void ANightFighter::ProtectLanding()
{
    // A local rider predicts the launch before the server confirms it.
    // Mark that window immediately so a late trolley correction cannot
    // cancel the jump. Only the server can grant the landing in gameplay.
    if(CableJump || (!HasAuthority() && !IsLocallyControlled()))return;
    CableJump=true;
    OnRep_CableJump();
    if(HasAuthority())ForceNetUpdate();
}
void ANightFighter::EndCable(ECableExit Exit)
{
    // Predict both kinds of launch for the rider. A blocked cable, knock
    // or forced detach must never carry the rider through an obstacle.
    if(!Zipline() || (!HasAuthority() && (Exit==ECableExit::Stop || !IsLocallyControlled())))return;
    const bool Launch=Exit!=ECableExit::Stop && Standing() && IsValid(Cable);
    FVector Motion=FVector::ZeroVector;
    if(Launch)
    {
        const FVector Ahead=(FromHigh?Cable->Origin-Cable->End:Cable->End-Cable->Origin).GetSafeNormal2D();
        // Roll off the trolley in the direction of travel, independent of
        // free look. Aim for two metres of carry on the shorter landings.
        Motion=Exit==ECableExit::Jump?Ahead*817.+FVector(0,0,NightRules::JumpLift):
                                       Ahead*(FromHigh?500.:470.)+FVector(0,0,164);
    }
    // Holding E through a jump must leave time to clear this trolley.
    // A second line is immediately catchable.
    LastCable=Cable;
    CableLeftAt=Now();
    Cable=nullptr;
    OnRep_Cable();
    if(Launch)
    {
        ProtectLanding();
        LaunchCharacter(Motion,true,true);
    }
    ForceNetUpdate();
}
void ANightFighter::SlideCable(float Dt)
{
    if(PendingCable.IsValid() && (Now()-CableSeatAt>.65f || !Standing() || Ride))
    {
        LastCable=Cable;
        CableLeftAt=Now();
        Cable=nullptr;
        OnRep_Cable();
        if(Standing() && !Ride)
        {
            CableJump=HadJump;
            GetCharacterMovement()->Velocity=BeforeGrip;
        }
        return;
    }
    if(!IsValid(Cable) || !Standing()){EndCable();return;}
    const FVector A=Cable->Origin,B=Cable->End;
    const FVector Axis=FromHigh?A-B:B-A;
    SetActorRotation(FRotator(0.,Axis.Rotation().Yaw,0.));
    const float Duration=RideDuration(*Cable,FromHigh);
    const float Phase=FMath::Max(0.f,Now()-CableTime);
    const bool Boarding=CableT<0.f;
    if(Boarding || HasAuthority() || FMath::Abs(Phase-CableT)>.3f)CableT=Phase;
    else {CableT+=Dt;CableT+=FMath::Clamp(Phase-CableT,-.17f*Dt,.17f*Dt);}
    const double Frac=FMath::Clamp(CableT/Duration,0.f,1.f);
    const FVector Foot=Cable->CablePoint(FromHigh?1.-Frac:Frac);
    const FVector At=Foot+FVector(0.,0.,GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    // Endpoints were surveyed before placing the cable. A car, a
    // teammate or a later prop must still not let us pass through a wall.
    if(HasAuthority())
    {
        FHitResult Surface;
        // Pull up to the handle before crossing the lip of a deck.
        // Cutting straight from downhill can snag the floor underfoot.
        const FVector Start=GetActorLocation();
        if(Boarding)
            SetActorLocation(FVector(Start.X,Start.Y,FMath::Max(Start.Z+22.,At.Z)),true,&Surface,ETeleportType::None);
        if(!Surface.bBlockingHit)
            SetActorLocation(At,true,&Surface,ETeleportType::None);
        // Players can reach the handle from either side of its post.
        // Retry only the boarding step past that post. Keep sweeping
        // against the deck, terrain, vehicles and any other obstacle.
        UPrimitiveComponent* Post=Surface.GetComponent();
        if(Boarding && Surface.bBlockingHit && Surface.GetActor()==Cable && Post && Post->ComponentHasTag(NightLines::MastTag))
        {
            GetCapsuleComponent()->IgnoreComponentWhenMoving(Post,true);
            SetActorLocation(At,true,&Surface,ETeleportType::None);
            GetCapsuleComponent()->IgnoreComponentWhenMoving(Post,false);
        }
        if(Surface.IsValidBlockingHit() && !Cast<ANightFighter>(Surface.GetActor()))
        {
            // Repeated attempts against an obstruction must not lift the player.
            if(Boarding)SetActorLocation(Start,false,nullptr,ETeleportType::TeleportPhysics);
            EndCable();
            return;
        }
    }
    else SetActorLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
    if(Frac>=1.)EndCable(ECableExit::Arrival);
}
ANightEvent* ANightEvent::Springboard(const ANightFighter& Fighter)
{
    const auto* Movement=Fighter.GetCharacterMovement();
    if(!Movement->IsMovingOnGround() || Fighter.Gliding || Fighter.Ride || !Fighter.Standing())return nullptr;
    const auto& Hit=Movement->CurrentFloor.HitResult;
    auto* Board=Cast<ANightEvent>(Hit.GetActor());
    return Board && Board->Kind==ENightEvent::Pad && Hit.ImpactNormal.Z>.85 &&
        FVector::DistSquared2D(Fighter.GetActorLocation(),Board->Origin)<=FMath::Square(132.)?Board:nullptr;
}

bool ANightEvent::Allows(const ANightFighter& Fighter) const
{
    if(!Fighter.Standing() || Fighter.HandsBusy() || Fighter.Gliding || Wrecked())return false;
    const FVector Eye=Fighter.GetActorLocation();
    FVector Aim;
    if(Kind==ENightEvent::Cable)
    {
        Aim=FVector::DistSquared(Eye,End)<FVector::DistSquared(Eye,Origin)?End:Origin;
        Aim.Z+=90.;
        // Let a rider catch the return trolley from rest, including
        // the extra runout on a downhill landing.
        if(FVector::DistSquared(Eye,Aim)>FMath::Square(275.))return false;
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
        if(It->Kind!=ENightEvent::Cable && It->Kind!=ENightEvent::Door)continue;
        const double To=It->Kind==ENightEvent::Cable?FMath::Min(FVector::DistSquared(It->End,P),FVector::DistSquared(It->Origin,P)):
            FVector::DistSquared(It->Origin,P);
        if(To<FMath::Min(D,440.*440.) && It->Allows(Fighter)){Best=*It;D=To;}
    }
    return Best;
}
FString ANightEvent::Verb() const
{
    if(Kind==ENightEvent::Cable)return TEXT("RIDE ZIPLINE");
    return Active?TEXT("CLOSE SHUTTER"):TEXT("OPEN SHUTTER");
}
FString ANightEvent::Hint() const
{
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
    if(Active && GetWorld()->OverlapAnyTestByObjectType(WorldPoint(FVector(0,0,156)),GetActorQuat(),
        FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects),
        FCollisionShape::MakeBox(FVector(39,226,152)),FCollisionQueryParams(SCENE_QUERY_STAT(BayDoor),false,this)))return false;
    Active=!Active;
    Switched=T;
    Changed();
    ForceNetUpdate();
    return true;
}
