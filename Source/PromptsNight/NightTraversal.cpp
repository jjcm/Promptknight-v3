#include "NightTraversal.h"
#include "NightSlide.h"
#include "NightRules.h"
#include "NightTile.h"
#include "NightFighter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "NightEvents.h"
#include "NightChest.h"
#include "Components/BoxComponent.h"

namespace
{
#if !UE_BUILD_SHIPPING
    void TraceStep(UNightMovement& Move,const TCHAR* What,float Stamp,float Dt);
#endif
    class FNightSavedMove final : public FSavedMove_Character
    {
        uint8 Wishes=0;
    public:
        bool SavedWantsDash=false;
        virtual void Clear() override
        {
            FSavedMove_Character::Clear();
            Wishes=0;
            SavedWantsDash=false;
        }
        virtual void SetMoveFor(ACharacter* C,float Dt,const FVector& Input,FNetworkPredictionData_Client_Character& Data) override
        {
            FSavedMove_Character::SetMoveFor(C,Dt,Input,Data);
            const auto* Hero=CastChecked<ANightFighter>(C);
            const auto* Travel=Hero->Travel();
            Wishes=(Hero->Sprinting?FLAG_Custom_0:0) | (Travel->Reach?FLAG_Custom_1:0) |
                   (Hero->Walking?FLAG_Custom_2:0) | (Hero->IsAiming?FLAG_Custom_3:0);
            SavedWantsDash=Travel->WantsDash;
            // Combining winds the capsule back to the first move. Only do so
            // during ordinary movement when no step has changed a timer.
            const auto& M=Travel->Motion;
            if(Hero->Zipline() || Hero->CableJump || Wishes || SavedWantsDash || Travel->bWantsToCrouch ||
               M.Energy<NightRules::StaminaMax || M.Lockout>0 || M.DashTime>0 || M.DashCooldown>0 ||
               M.AirJumps>0 || M.AirDashes>0 || M.DashJumped || M.WasJump || M.WasDash ||
               M.SlideQueued || M.WasLow || M.Pulling() || M.Slide>0 || M.Running)bForceNoCombine=true;
        }
        virtual void PrepMoveFor(ACharacter* C) override
        {
            FSavedMove_Character::PrepMoveFor(C);
            if(auto* Hero=Cast<ANightFighter>(C))Hero->Travel()->WantsDash=SavedWantsDash;
        }
        virtual uint8 GetCompressedFlags() const override
        {
            return FSavedMove_Character::GetCompressedFlags()|Wishes;
        }
    };

    class FNightMoveData final : public FNetworkPredictionData_Client_Character
    {
    public:
        explicit FNightMoveData(const UCharacterMovementComponent& Move):FNetworkPredictionData_Client_Character(Move){}
        virtual FSavedMovePtr AllocateNewMove() override {return FSavedMovePtr(new FNightSavedMove());}
    };
}

bool FNightTraverseState::InDashJumpWindow() const
{
    if(DashTime<=0.f || DashAir || Energy<NightRules::StaminaBar)return false;
    const float Elapsed=NightRules::DashDuration-DashTime;
    return Elapsed>=NightRules::DashJumpWindowStart;
}

void FNightNetworkMoveData::ClientFillNetworkMoveData(const FSavedMove_Character& ClientMove,ENetworkMoveType MoveType)
{
    FCharacterNetworkMoveData::ClientFillNetworkMoveData(ClientMove,MoveType);
    bWantsDash=static_cast<const FNightSavedMove&>(ClientMove).SavedWantsDash;
}
bool FNightNetworkMoveData::Serialize(UCharacterMovementComponent& CharacterMovement,FArchive& Ar,UPackageMap* PackageMap,ENetworkMoveType MoveType)
{
    if(!FCharacterNetworkMoveData::Serialize(CharacterMovement,Ar,PackageMap,MoveType))return false;
    uint8 Extra=bWantsDash?1:0;
    Ar.SerializeBits(&Extra,1);
    if(Ar.IsLoading())bWantsDash=(Extra&1)!=0;
    return !Ar.IsError();
}

UNightMovement::UNightMovement(const FObjectInitializer& Init):Super(Init)
{
    SetNetworkMoveDataContainer(MoveContainer);
    SetMoveResponseDataContainer(Reply);
    // A coach carries the chest before it carries each rider. After a
    // long frame the chest can be *between* the old and new world-space
    // positions of a standing rider. Exclude attachments only for the
    // base delta. Walking into the chest still sweeps against it.
    bBasedMovementIgnoreAttachedActors=true;
}
// Only a jump accepted by CharacterMovement gets the faster arc. Walking
// off a roof, a launch pad and a zipline dismount all use normal gravity.
bool UNightMovement::DoJump(bool Replaying,float Dt)
{
    // Save the supporting actor before entering falling clears CurrentFloor.
    // Using the jump move itself keeps prediction, replay and authority in
    // agreement, and lets the entire crew jump without a shared cooldown.
    auto* Hero=Cast<ANightFighter>(CharacterOwner);
    auto* Pad=Hero?ANightEvent::Springboard(*Hero):nullptr;
    const bool WasGroundDash=Motion.DashTime>0.f && !Motion.DashAir;
    const bool CanDashJump=WasGroundDash && Motion.InDashJumpWindow();
    const FVector SavedDashDir=Motion.DashDir;
    if(!Super::DoJump(Replaying,Dt))return false;
    if(Pad)
    {
        Motion.JumpArc=Motion.SprintJump=Motion.SlideQueued=Motion.DashJumped=false;
        Motion.DashTime=0.f;
        Motion.AirJumps=Motion.AirDashes=0;
        const FVector Direction=Acceleration.IsNearlyZero()?Hero->GetActorForwardVector():Acceleration.GetSafeNormal2D();
        constexpr double Lift=1960.;
        Velocity=Direction*885.+FVector(0,0,Lift);
        // The pad pays for its own ascent. A cliff below it still hurts.
        Hero->CableJump=false;
        Hero->SpringCredit=Lift*Lift/(2.*FMath::Max(1.,double(FMath::Abs(GetGravityZ()))));
        if(!Replaying && Hero->HasAuthority())Pad->JumpFlash();
        return true;
    }
    if(WasGroundDash)
    {
        Motion.DashTime=0.f;
        Motion.DashAir=false;
        Motion.SlideQueued=false;
        if(CanDashJump)
        {
            Motion.Energy=FMath::Max(0.f,Motion.Energy-NightRules::StaminaBar);
            Motion.Recovery=NightRules::Rest;
            Motion.DashJumped=true;
            Motion.SprintJump=true;
            Motion.JumpArc=true;
            const FVector Dir=SavedDashDir.IsNearlyZero()?Hero->GetActorForwardVector().GetSafeNormal2D():SavedDashDir;
            Velocity=Dir*NightRules::DashJumpSpeed+FVector(0,0,NightRules::DashJumpLift);
            return true;
        }
        // Early jump cancel before the sweet spot: normal jump, no extra stamina cost.
        const double Speed2D=Velocity.Size2D();
        if(Speed2D>NightRules::SprintSpeed)
        {
            const FVector Dir=Velocity.GetSafeNormal2D();
            Velocity.X=Dir.X*NightRules::SprintSpeed;
            Velocity.Y=Dir.Y*NightRules::SprintSpeed;
        }
    }
    if(!Motion.JumpArc)
    {
        Motion.SprintJump=Motion.Running && Velocity.Size2D()>NightRules::RunSpeed;
        Motion.SlideQueued=false;
    }
    Motion.JumpArc=true;
    return true;
}
bool UNightMovement::HandlePendingLaunch()
{
    if(!Super::HandlePendingLaunch())return false;
    Motion.JumpArc=Motion.SprintJump=Motion.SlideQueued=Motion.DashJumped=false;
    Motion.DashTime=0.f;
    Motion.AirJumps=Motion.AirDashes=0;
    return true;
}
// Keep a held interact live when running under a low section. The normal
// tap at a post is handled first by the authority, including other uses
// like reviving. Don't race its choice with a predicted ground pickup.
void UNightMovement::PhysWalking(float Dt,int32 Iterations)
{
    auto* Hero=Cast<ANightFighter>(CharacterOwner);
    if(!Hero || !Hero->WantsCable || !Hero->HasAuthority())
    {
        Super::PhysWalking(Dt,Iterations);
        return;
    }
    const FVector From=Hero->GetActorLocation();
    Super::PhysWalking(Dt,Iterations);
    if(IsMovingOnGround())Hero->CatchCable(From);
}
// Test each actual falling move on both sides. A fast fall can cross
// the entire catch zone between two rendered frames or before Landed().
void UNightMovement::PhysFalling(float Dt,int32 Iterations)
{
    auto* Hero=Cast<ANightFighter>(CharacterOwner);
    if(!Hero || !Hero->WantsCable || Hero->Gliding || Hero->HandsBusy() ||
        (!Hero->HasAuthority() && (!Hero->IsLocallyControlled() || Hero->bClientUpdating)))
    {
        Super::PhysFalling(Dt,Iterations);
        return;
    }
    TGuardValue<TOptional<FVector>> Guard(CableFrom,TOptional<FVector>(Hero->GetActorLocation()));
    Super::PhysFalling(Dt,Iterations);
    if(IsFalling())Hero->CatchCable(CableFrom.GetValue());
}
void UNightMovement::ProcessLanded(const FHitResult& Hit,float Remaining,int32 Iterations)
{
    if(CableFrom.IsSet())
        if(auto* Hero=Cast<ANightFighter>(CharacterOwner);Hero && Hero->CatchCable(CableFrom.GetValue()))return;
    Super::ProcessLanded(Hit,Remaining,Iterations);
}
void UNightMovement::OnMovementModeChanged(EMovementMode Previous,uint8 Custom)
{
    if(!IsFalling())
    {
        if(!Motion.JumpArc || !IsMovingOnGround())Motion.SlideQueued=false;
        Motion.JumpArc=false;
        Motion.DashJumped=false;
        Motion.AirJumps=0;
        Motion.AirDashes=0;
        if(Motion.DashAir)Motion.DashTime=0.f;
        Motion.DashAir=false;
    }
    // Mantling onto a shelf can enter walking without a normal Landed hit.
    if(IsMovingOnGround())
        if(auto* Rider=Cast<ANightFighter>(CharacterOwner))Rider->CableJump=false;
    Super::OnMovementModeChanged(Previous,Custom);
}
float UNightMovement::GetGravityZ() const
{
    const float Base=Super::GetGravityZ();
    if(!IsFalling())return Base;
    const auto* Hero=Cast<ANightFighter>(CharacterOwner);
    if(!Hero || Hero->Gliding)return Base;
    if(Motion.DashTime>0.f && Motion.DashAir)return Base*NightRules::DashAirGravityScale;
    const bool Jump=Hero->GetLocalRole()==ROLE_SimulatedProxy?Hero->JumpHint:Motion.JumpArc;
    return Jump?Base*NightRules::JumpPull:Base;
}
float UNightMovement::GetMaxJumpHeight() const
{
    // Route queries ask for the height while the character is still standing.
    const float Gravity=-Super::GetGravityZ()*NightRules::JumpPull;
    return Gravity>UE_KINDA_SMALL_NUMBER?FMath::Square(JumpZVelocity)/(2.f*Gravity):0.f;
}
FNetworkPredictionData_Client* UNightMovement::GetPredictionData_Client() const
{
    if(!ClientPredictionData)const_cast<UNightMovement*>(this)->ClientPredictionData=new FNightMoveData(*this);
    return ClientPredictionData;
}
void UNightMovement::ServerMoveHandleClientError(float Stamp,float Dt,const FVector& Input,const FVector& Location,
        FMovementBaseInterfaceData* Base,FName Bone,uint8 Mode)
{
    Super::ServerMoveHandleClientError(Stamp,Dt,Input,Location,Base,Bone,Mode);
    if(!HasValidData())return;
    const auto& Adjustment=GetPredictionData_Server_Character()->PendingAdjustment;
    if(!Adjustment.bAckGoodMove && Adjustment.TimeStamp==Stamp)
    {
        // An earlier correction can remain pending while later moves run
        // on this server tick. Record the timers and grip at the same
        // timestamp as the authoritative capsule, before those moves.
        Reply.CapturedAt=Stamp;
        Reply.State=Motion;
#if !UE_BUILD_SHIPPING
        TraceStep(*this,TEXT("saved"),Stamp,Dt);
#endif
    }
}
void FNightMoveReply::ServerFillResponseData(const UCharacterMovementComponent& Move,const FClientAdjustment& Adjust)
{
    FCharacterMoveResponseDataContainer::ServerFillResponseData(Move,Adjust);
    if(Adjust.TimeStamp!=CapturedAt)State=CastChecked<UNightMovement>(&Move)->Motion;
    CapturedAt=-1.f;
}
bool FNightMoveReply::Serialize(UCharacterMovementComponent& Move,FArchive& Ar,UPackageMap* Map)
{
    if(!FCharacterMoveResponseDataContainer::Serialize(Move,Ar,Map))return false;
    if(IsCorrection())
    {
        Ar<<State.Energy<<State.Recovery<<State.Lockout<<State.Slide<<State.Duration<<State.DashTime<<State.DashCooldown
          <<State.AirJumps<<State.AirDashes;
        uint16 Bits=uint16(State.Exhausted)|(uint16(State.Running)<<1)|(uint16(State.WasLow)<<2)|(uint16(State.JumpArc)<<3)|
            (uint16(State.SprintJump)<<4)|(uint16(State.SlideQueued)<<5)|(uint16(State.DashAir)<<6)|
            (uint16(State.DashJumped)<<7)|(uint16(State.WasJump)<<8)|(uint16(State.WasDash)<<9);
        Ar.SerializeBits(&Bits,10);
        if(Ar.IsLoading())
        {
            State.Exhausted=(Bits&1)!=0;
            State.Running=(Bits&2)!=0;
            State.WasLow=(Bits&4)!=0;
            State.JumpArc=(Bits&8)!=0;
            State.SprintJump=(Bits&16)!=0;
            State.SlideQueued=(Bits&32)!=0;
            State.DashAir=(Bits&64)!=0;
            State.DashJumped=(Bits&128)!=0;
            State.WasJump=(Bits&256)!=0;
            State.WasDash=(Bits&512)!=0;
        }
        if(State.DashTime>0.f)Ar<<State.DashDir;
        if(State.Slide>0)Ar<<State.Heading;
        if(State.Pulling())Ar<<State.Pull<<State.Start<<State.Lip<<State.Landing;
    }
    return !Ar.IsError();
}
#if !UE_BUILD_SHIPPING
namespace
{
    void TraceStep(UNightMovement& Move,const TCHAR* What,float Stamp,float Dt)
    {
        static const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("NightRelayTrace"));
        if(!Trace || !Move.GetCharacterOwner())return;
        const FVector P=Move.GetCharacterOwner()->GetActorLocation();
        if(P.Z<12700. || P.Z>13250. || P.X< -1300. || P.X>350.)return;
        UE_LOG(LogTemp,Display,TEXT("Relay move %s %d stamp %.5f dt %.5f x %.2f z %.2f mode %d reach %d age %.5f duration %.5f"),
               What,FMath::RoundToInt32(P.Y/2960.),Stamp,Dt,P.X,P.Z-12800.,int(Move.MovementMode),
               int(Move.Reach),Move.Motion.Pull,Move.Motion.Duration);
    }
}
bool UNightMovement::ForcePositionUpdate(float Dt)
{
    const bool Moved=Super::ForcePositionUpdate(Dt);
    if(Moved && HasValidData())TraceStep(*this,TEXT("forced"),GetPredictionData_Server_Character()->CurrentClientTimeStamp,Dt);
    return Moved;
}
#endif
void UNightMovement::MoveAutonomous(float Stamp,float Dt,uint8 Flags,const FVector& Input)
{
    if(const auto* Data=static_cast<const FNightNetworkMoveData*>(GetCurrentNetworkMoveData()))
        WantsDash=Data->bWantsDash;
    Super::MoveAutonomous(Stamp,Dt,Flags,Input);
#if !UE_BUILD_SHIPPING
    if(HasValidData())TraceStep(*this,CharacterOwner->HasAuthority()?TEXT("server"):TEXT("replay"),Stamp,Dt);
#endif
}

void UNightMovement::ClientHandleMoveResponse(const FCharacterMoveResponseDataContainer& Response)
{
    // While the trolley drives the rider, CharacterMovement reports
    // MOVE_None. Late replies from those frames can otherwise freeze a
    // predicted jump and pull the rider back down onto the moving cable.
    if(Response.IsCorrection() && Response.ClientAdjustment.MovementMode==MOVE_None)
    {
        const auto* Hero=Cast<ANightFighter>(CharacterOwner);
        if(Hero && (Hero->Zipline() || (Hero->CableJump && IsFalling())))
        {
            ClientAckGoodMove_Implementation(Response.ClientAdjustment.TimeStamp);
            return;
        }
    }
    Super::ClientHandleMoveResponse(Response);
    if(Response.IsCorrection() && ClientPredictionData && ClientPredictionData->bUpdatePosition &&
       ClientPredictionData->LastAckedMove.IsValid() &&
       ClientPredictionData->LastAckedMove->TimeStamp==Response.ClientAdjustment.TimeStamp)
    {
        Motion=Reply.State;
        ++CorrectionSequence;
#if !UE_BUILD_SHIPPING
        TraceStep(*this,TEXT("correction"),Response.ClientAdjustment.TimeStamp,0.f);
#endif
    }
}
void UNightMovement::UpdateFromCompressedFlags(uint8 Flags)
{
    Super::UpdateFromCompressedFlags(Flags);
    if(auto* Hero=Cast<ANightFighter>(CharacterOwner))
    {
        Hero->IsAiming=(Flags&FSavedMove_Character::FLAG_Custom_3) && !Hero->UsingTool();
        Hero->Walking=Flags&FSavedMove_Character::FLAG_Custom_2;
        Hero->Sprinting=(Flags&FSavedMove_Character::FLAG_Custom_0) && !Hero->IsAiming;
        Reach=Flags&FSavedMove_Character::FLAG_Custom_1;
    }
}
bool UNightMovement::ClientUpdatePositionAfterServerUpdate()
{
    auto* Hero=Cast<ANightFighter>(CharacterOwner);
    if(!Hero)return Super::ClientUpdatePositionAfterServerUpdate();
    TGuardValue<bool> RestoreReach(Reach,Reach);
    TGuardValue<bool> RestoreDash(WantsDash,WantsDash);
    TGuardValue<bool> RestoreSprint(Hero->Sprinting,Hero->Sprinting);
    TGuardValue<bool> RestoreWalk(Hero->Walking,Hero->Walking);
    TGuardValue<bool> RestoreAim(Hero->IsAiming,Hero->IsAiming);
    return Super::ClientUpdatePositionAfterServerUpdate();
}
uint16 UNightMovement::Hint() const
{
    int Progress=0;
    if(Motion.Pulling())Progress=64+FMath::Clamp(FMath::RoundToInt(63.f*Motion.Pull/Motion.Duration),0,63);
    else if(Motion.Slide>0)Progress=NightSlide::Encode(1.f-Motion.Slide/SlideTime);
    const int PackedEnergy=FMath::Clamp(FMath::RoundToInt(Motion.Energy*120.f/NightRules::StaminaMax),0,120);
    return uint16(PackedEnergy | (Motion.Exhausted?128:0) | (Motion.Running?256:0) | (Progress<<9));
}
void UNightMovement::ResetMotion()
{
    Motion={};
    Reach=false;
    WantsDash=false;
    if(auto* Hero=Cast<ANightFighter>(CharacterOwner)){Hero->TravelHint=Hint();Hero->JumpHint=false;}
}

void UNightMovement::UpdateCharacterStateBeforeMovement(float Dt)
{
    auto* Hero=Cast<ANightFighter>(CharacterOwner);
    if(!Hero || Hero->GetLocalRole()==ROLE_SimulatedProxy || Hero->Gliding || !Hero->Alive() || Hero->Staged)
    {
        Super::UpdateCharacterStateBeforeMovement(Dt);
        return;
    }
    // The knocked state also applies to saved moves submitted before a
    // network correction. Replaying a sprint must never restart a slide.
    if(Hero->Downed)
    {
        Reach=false;
        WantsDash=false;
        Motion.Slide=0.f;
        Motion.DashTime=0.f;
        Motion.DashAir=false;
        Motion.DashJumped=false;
        Motion.Running=false;
        Motion.SlideQueued=false;
        Motion.WasLow=true;
        Motion.WasJump=false;
        Motion.WasDash=false;
        if(Motion.Pulling())EndPull(false);
        bWantsToCrouch=true;
        Super::UpdateCharacterStateBeforeMovement(Dt);
        return;
    }
    Motion.Lockout=FMath::Max(0.f,Motion.Lockout-Dt);
    Motion.DashCooldown=FMath::Max(0.f,Motion.DashCooldown-Dt);
    const bool DashEdge=WantsDash && !Motion.WasDash;
    Motion.WasDash=WantsDash;
    const bool JumpEdge=Hero->bPressedJump && !Motion.WasJump;
    Motion.WasJump=Hero->bPressedJump;
    const bool Low=bWantsToCrouch;
    const bool Enter=Low && !Motion.WasLow;
    Motion.WasLow=Low;
    // Ground & Air Dash: costs 1 full stamina bar. Max 1 air dash per airtime.
    if(DashEdge && Motion.DashTime<=0.f && Motion.DashCooldown<=0.f && Motion.Energy>=NightRules::StaminaBar &&
       !Motion.Pulling() && !Hero->Ride && !Hero->Zipline() &&
       (IsMovingOnGround() || (IsFalling() && Motion.AirDashes==0)))
    {
        Motion.Energy=FMath::Max(0.f,Motion.Energy-NightRules::StaminaBar);
        Motion.Recovery=NightRules::Rest;
        Motion.DashAir=IsFalling();
        if(Motion.DashAir)
        {
            ++Motion.AirDashes;
            if(Velocity.Z<0.f)Velocity.Z=0.f;
        }
        Motion.Slide=0.f;
        Motion.DashTime=NightRules::DashDuration;
        Motion.DashCooldown=NightRules::DashCooldown;
        Motion.DashDir=Acceleration.SizeSquared2D()>1.f?Acceleration.GetSafeNormal2D():Hero->GetActorForwardVector().GetSafeNormal2D();
        if(Motion.DashDir.IsNearlyZero())Motion.DashDir=FVector::ForwardVector;
        const float Peak=Motion.DashAir?NightRules::DashAirSpeed:NightRules::DashGroundSpeed;
        Velocity.X=Motion.DashDir.X*Peak;
        Velocity.Y=Motion.DashDir.Y*Peak;
    }
    // Mid-air Double Jump: costs 1 full stamina bar. Max 1 double jump per airtime.
    if(JumpEdge && IsFalling() && !Motion.Pulling() && Motion.DashTime<=0.f && Motion.AirJumps==0 &&
       Motion.Energy>=NightRules::StaminaBar && !Hero->Ride && !Hero->Zipline())
    {
        Motion.Energy=FMath::Max(0.f,Motion.Energy-NightRules::StaminaBar);
        Motion.Recovery=NightRules::Rest;
        ++Motion.AirJumps;
        Motion.JumpArc=true;
        Motion.SlideQueued=false;
        Velocity.Z=NightRules::DoubleJumpLift;
        if(Acceleration.SizeSquared2D()>1.f)
        {
            const FVector Redirect=Acceleration.GetSafeNormal2D();
            const double AirSpeed=FMath::Max(Velocity.Size2D(),double(NightRules::RunSpeed*1.15f));
            Velocity.X=Redirect.X*AirSpeed;
            Velocity.Y=Redirect.Y*AirSpeed;
        }
    }
    // ADS pauses during an active dash, while hipfire remains available.
    if(Motion.DashTime>0.f)Hero->IsAiming=false;
    if(Motion.Slide>0 && !IsMovingOnGround())Motion.Slide=0;
    const double Speed=Velocity.Size2D();
    // Buffer a fresh tap through an accepted jump only. Consume it once,
    // even when cooldown or another action prevents the landing slide.
    if(Enter && Motion.JumpArc && IsFalling())Motion.SlideQueued=true;
    const bool Landing=Motion.SlideQueued && IsMovingOnGround();
    if(!IsFalling())Motion.SlideQueued=false;
    // Allow chaining Crouch at the tail of a ground dash straight into a Slide.
    if(Enter && Motion.DashTime>0.f && !Motion.DashAir && IsMovingOnGround())Motion.DashTime=0.f;
    if((Enter || Landing) && Motion.Slide<=0 && Motion.DashTime<=0.f && IsMovingOnGround() && Speed>=285 && Motion.Lockout<=0 &&
       Hero->HealAt<0 && Hero->SwingPhase()<0 && !Hero->Walking)
    {
        Motion.Slide=SlideTime;
        Motion.Heading=Velocity.GetSafeNormal2D();
        Motion.Lockout=1.28f;
        // A slide from a jog is always available. Only convert actual
        // momentum above jogging speed into extra distance.
        const double Entry=FMath::Clamp(Speed+155.,477.,853.);
        double Bonus=0.;
        if(Landing && CurrentFloor.IsWalkableFloor())
        {
            const FVector Normal=CurrentFloor.HitResult.ImpactNormal;
            const double Grade=(Motion.Heading|Normal)/FMath::Max(.5,Normal.Z);
            // Don't stack the two bonuses or reward traversing across a bank.
            Bonus=Motion.SprintJump?55.:55.*FMath::SmoothStep(.065,.185,Grade);
        }
        Velocity=Motion.Heading*(Entry+Bonus);
        Motion.Recovery=NightRules::Rest;
    }
    bWantsToCrouch=(Low && !IsFalling()) || Motion.Slide>0;
    Super::UpdateCharacterStateBeforeMovement(Dt);
    bWantsToCrouch=Low;
    if(Motion.Slide>0 && !IsCrouching())Motion.Slide=0;
    if(Reach && !Low && !IsCrouching() && !Motion.Pulling() && Motion.DashTime<=0.f && Motion.Lockout<=0 &&
       (IsFalling() || IsMovingOnGround()) && Hero->SwingPhase()<0 && Hero->HealAt<0 && Hero->ReloadAt<0 && Hero->SwapAt<0)
        TryLedge(*Hero);

    // Walking against a solid wall and holding Shift while still are free.
    const bool Trying=Hero->CanBurst() && !Motion.Exhausted && !Motion.Pulling() && Motion.Slide<=0 && Motion.DashTime<=0.f;
    Motion.Running=Trying && (IsMovingOnGround() || IsFalling()) && Acceleration.SizeSquared2D()>1;
    if(Motion.Running && Speed>NightRules::RunSpeed*.92f)
    {
        Motion.Energy=FMath::Max(0.f,Motion.Energy-(Hero->Relic==2?0.f:Hero->Relic==4?.67f:1.f)*NightRules::Burn*Dt);
        Motion.Recovery=NightRules::Rest;
        if(Motion.Energy<=0)
        {
            Motion.Exhausted=true;
            Motion.Running=false;
        }
    }
    else if(Motion.Recovery>0)Motion.Recovery=FMath::Max(0.f,Motion.Recovery-Dt);
    else if(Motion.Slide<=0 && !Motion.Pulling() && Motion.DashTime<=0.f)
    {
        Motion.Energy=FMath::Min(NightRules::StaminaMax,Motion.Energy+(Hero->Relic==4?1.5f:1.f)*NightRules::Restore*Dt);
        if(Motion.Energy>=NightRules::Rejoin)Motion.Exhausted=false;
    }
}

namespace
{
    // Signed drop in cm per horizontal cm, projected onto the direction
    // of the slide. Crossing a steep hillside should not grant a boost.
    double Descent(const FVector& Heading,const FVector& Normal)
    {
        return (Heading|Normal)/FMath::Max(.5,Normal.Z);
    }
    constexpr double GlideGrade=.185; // about ten and a half degrees
}

bool UNightMovement::StepUp(const FVector& Down,const FVector& Delta,const FHitResult& Hit,FStepDownResult* Result)
{
    if(Super::StepUp(Down,Delta,Hit,Result))return true;
    auto* Chest=Cast<ANightChest>(Hit.GetActor());
    if(!Chest || Chest->Closed() || !IsMovingOnGround())return false;
    auto* Carrier=Cast<ANightEvent>(Chest->GetAttachParentActor());
    if(!Carrier || !Carrier->Mobile() || CharacterOwner->GetMovementBaseObject()!=Carrier->MovingDeck())return false;
    // A movement shorter than the edge tolerance at the lip of a chest
    // can discard the very first walking step every tick on a sloped car.
    // Retry that single shallow contact using the normal swept step solver.
    const double Len=Delta.Size2D();
    if(Len<=UE_KINDA_SMALL_NUMBER || Len>=3. || FMath::Abs(Delta.Z)>Len ||
       Hit.bStartPenetrating || FVector::DotProduct(Delta,Hit.ImpactNormal)>=0.)return false;
    return Super::StepUp(Down,Delta*(3./Len),Hit,Result);
}

bool UNightMovement::IsWalkable(const FHitResult& Hit) const
{
    if(Super::IsWalkable(Hit))return true;
    if(!IsMovingOnGround() || !Hit.IsValidBlockingHit() || Hit.ImpactNormal.Z<NightSlide::MinTerrainZ)return false;

    // The walking cap would send the crouched capsule into falling on a
    // single steep triangle. Keep real drop-offs, walls and ascents intact.
    const bool Remote=CharacterOwner && CharacterOwner->GetLocalRole()==ROLE_SimulatedProxy;
    if(Remote)
    {
        const auto* Hero=Cast<ANightFighter>(CharacterOwner);
        if(!Hero || Hero->SlideProgress()<0.f)return false;
    }
    else if(Motion.Slide<=0.f)return false;
    const FVector Heading=Remote?Velocity.GetSafeNormal2D():Motion.Heading;
    return Descent(Heading,Hit.ImpactNormal)>=GlideGrade && Cast<UNightTile>(Hit.GetComponent())!=nullptr;
}

void UNightMovement::UpdateCharacterStateAfterMovement(float Dt)
{
    Super::UpdateCharacterStateAfterMovement(Dt);
    auto* Hero=Cast<ANightFighter>(CharacterOwner);
    if(!Hero || Hero->GetLocalRole()==ROLE_SimulatedProxy)return;
    if(Motion.Slide>0)
    {
        if(!IsMovingOnGround() || !CurrentFloor.IsWalkableFloor() || Velocity.SizeSquared2D()<155.*155.)
            Motion.Slide=0.f;
        else
        {
            // Pause at the low, loaded part of the slide while the grade
            // pays for the drag. A small flat seam consumes only that part
            // of the run-out. Re-entering the descent restores the hold.
            const bool Downhill=Descent(Motion.Heading,CurrentFloor.HitResult.ImpactNormal)>=GlideGrade;
            const float Hold=SlideTime*NightSlide::Remaining;
            if(Downhill && Motion.Slide<Hold)
                Motion.Slide=FMath::Min(Hold,Motion.Slide+Dt*.69f);
            else Motion.Slide=FMath::Max(Downhill?Hold:0.f,Motion.Slide-Dt);
        }
    }
    if(Motion.DashTime>0.f)
    {
        Motion.DashTime=FMath::Max(0.f,Motion.DashTime-Dt);
        if(Motion.DashTime<=0.f)Motion.DashAir=false;
    }
    if(Motion.Pulling() && (MovementMode!=MOVE_Custom || CustomMovementMode!=ClimbMode))Motion.Duration=0;
    Hero->TravelHint=Hint();
    Hero->JumpHint=Motion.JumpArc;
    if(Motion.Pulling())Hero->GripAt=Motion.Lip;
}

void UNightMovement::CalcVelocity(float Dt,float Friction,bool Fluid,float Braking)
{
    if(Motion.DashTime>0.f)
    {
        const float Alpha=1.f-FMath::Clamp(Motion.DashTime/NightRules::DashDuration,0.f,1.f);
        const float Peak=Motion.DashAir?NightRules::DashAirSpeed:NightRules::DashGroundSpeed;
        const float End=Motion.DashAir?NightRules::DashAirEndSpeed:NightRules::DashGroundEndSpeed;
        const float DashSpeed=FMath::Lerp(Peak,End,Alpha*Alpha);
        Velocity.X=Motion.DashDir.X*DashSpeed;
        Velocity.Y=Motion.DashDir.Y*DashSpeed;
        return;
    }
    if(Motion.Slide<=0 || !IsMovingOnGround() || !CurrentFloor.IsWalkableFloor())
    {
        Super::CalcVelocity(Dt,Friction,Fluid,Braking);
        return;
    }
    const FVector Down=FVector::VectorPlaneProject(FVector::DownVector,CurrentFloor.HitResult.ImpactNormal);
    const FVector Wish=Acceleration.GetSafeNormal2D();
    const double Slope=Motion.Heading|Down;
    const double Grade=Descent(Motion.Heading,CurrentFloor.HitResult.ImpactNormal);
    const double Drag=FMath::Lerp(473.,188.,FMath::SmoothStep(.065,GlideGrade,Grade));
    const double Speed=FMath::Clamp(Velocity.Size2D()+(1270.*Slope-Drag)*Dt,0.,925.);
    // Limited steering preserves momentum. Reversing direction is a brake.
    const double Along=Motion.Heading|Wish;
    const FVector Bend=(Wish-Motion.Heading*Along)*1.26+Down.GetSafeNormal2D()*.21;
    Motion.Heading=(Motion.Heading+Bend*Dt).GetSafeNormal2D();
    Velocity=Motion.Heading*FMath::Max(0.,Speed+FMath::Min(0.,Along)*Dt*785.);
}

// A grab needs a front face, a walkable top edge and a separate safe place
// to stand. In particular a thin parapet is a handhold, not a landing pad.
void UNightMovement::TryLedge(const ANightFighter& Hero)
{
    if(Velocity.Z < -558. || Acceleration.SizeSquared2D()<1.)return;
    const bool Approach=IsMovingOnGround();
    // Keep the floor limit separate from a thin guard above it. While
    // rising we can already see an overhanging deck and stay just outside
    // its fascia until there is room for the capsule to get on top.
    const double Gravity=-2.*GetGravityZ();
    const double Rising=Velocity.Z>0. && Gravity>1.?FMath::Min(133.,FMath::Square(Velocity.Z)/Gravity):0.;
    const double Maximum=Approach?369.:242.+Rising;
    constexpr double Guard=121.;
    const FVector In=Acceleration.GetSafeNormal2D();
    if((In|Hero.GetActorForwardVector())<.35)return;
    const auto* Capsule=Hero.GetCapsuleComponent();
    const double Half=Capsule->GetScaledCapsuleHalfHeight(),Radius=Capsule->GetScaledCapsuleRadius();
    const FVector Here=UpdatedComponent->GetComponentLocation(),Up=FVector::UpVector,Feet=Here-Up*Half;
    const auto Shape=FCollisionShape::MakeCapsule(Radius-.75,Half-.5);
    UWorld* World=GetWorld();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NightReach),false,&Hero);
    auto Wall=[&](FHitResult& Hit,FVector A,FVector B)
    {
        return World->LineTraceSingleByChannel(Hit,A,B,ECC_Pawn,Params) && Hit.bBlockingHit &&
               !Hit.bStartPenetrating && !Cast<APawn>(Hit.GetActor()) &&
               Hit.GetComponent() && Hit.GetComponent()->GetCollisionObjectType()==ECC_WorldStatic;
    };
    auto Clear=[&](FVector A,FVector B)
    {
        return !World->SweepTestByChannel(A,B,FQuat::Identity,ECC_Pawn,Shape,Params);
    };
    // Check the underside above the player's head for projecting
    // verandas. A chest-high trace may pass straight under one. Probe
    // just ahead of the capsule to avoid snapping to a distant upper
    // floor across a corridor.
    double Fascia=-1.;
    FHitResult Underside;
    const FVector Ahead=Feet+In*(Radius+43.);
    if(Wall(Underside,Ahead+Up*55.,Ahead+Up*(Maximum+1.)) &&
       Underside.ImpactNormal.Z<-.8)Fascia=Underside.ImpactPoint.Z-Feet.Z+5.;
    // Work from high to low so window sills don't mask a balcony above them.
    FVector Previous=FVector(0,0,-1000000);
    for(double H:{Fascia,206.,177.,127.,82.,44.})
    {
        if(H<1.)continue;
        FHitResult Front,Lip;
        const FVector Eye=Feet+H*Up;
        if(!Wall(Front,Eye,Eye+In*91.) || FMath::Abs(Front.ImpactNormal.Z)>.36)continue;
        const FVector Toward=-Front.ImpactNormal.GetSafeNormal2D();
        if((Toward|In)<.5)continue;
        // An early probe may launch the jump. Keep the horizontal momentum
        // until the shoulders are actually within one forearm of the rim.
        const double Distance=(Front.ImpactPoint-Here)|Toward;
        if(!Approach && Distance>Radius+36.)continue;
        const FVector Rim(Front.ImpactPoint.X,Front.ImpactPoint.Y,Feet.Z);
        if(FVector::DistSquared(Previous,Rim)<3.)continue;
        Previous=Rim;
        const FVector Probe=Rim+Toward*6.;
        auto FindRim=[&](double Above)
        {
            if(!Wall(Lip,Probe+Up*Above,Probe+Up*35.) || !IsWalkable(Lip))return false;
            const double ReachHeight=Lip.ImpactPoint.Z-Feet.Z;
            return ReachHeight>=47. && ReachHeight<=Maximum+Guard &&
                   Clear(Here,Here+Up*(ReachHeight+7.));
        };
        // An upper guard may be reachable in isolation yet have no
        // valid landing. If so, also try the rail below it. Run the
        // same full capsule sweeps for both, including the ceiling.
        auto TryLanding=[&]()
        {
            const double Rise=Lip.ImpactPoint.Z-Feet.Z;
            if(Rise<119. && Velocity.Z>190.)return false;
            const FVector Peak=Here+Up*(Rise+7.);
            for(double Depth:{54.,88.,126.,169.,198.})
            {
                // Low double rails can be too narrow to land between.
                if(Depth>126. && Rise>122.)break;
                const FVector Above=Rim+Toward*Depth+Up*(Rise+9.);
                FHitResult Deck;
                if(!Wall(Deck,Above,Above-Up*252.) || !IsWalkable(Deck))continue;
                const double Step=Deck.ImpactPoint.Z-Feet.Z;
                const double Drop=Rise-Step;
                // For a thin freestanding wall we can see the ground on
                // the far side but there is no platform to put a foot on.
                // Keep the full landing sweep, then release into a real
                // ballistic fall at the crest instead of yanking the rig
                // straight down to ground level in the last few frames.
                const bool Release=Drop>Guard;
                if(Step>Maximum+.01 || (Release && (Drop>240. || Rise>242.)))continue;
                const FVector Target=Deck.ImpactPoint+Up*(Half+2.3);
                if(!Release && Target.Z<Here.Z-80.)continue;
                const FVector Cross(Target.X,Target.Y,Peak.Z);
                if(!Clear(Peak,Cross) || !Clear(Cross,Target) ||
                   World->OverlapBlockingTestByChannel(Target,FQuat::Identity,ECC_Pawn,Shape,Params))continue;
                // An open porch has no wall below it to arrest forward
                // motion. Brake at its edge while the jump is still rising.
                // This only happens after verifying both sweeps and the floor.
                if(Approach)
                {
                    Velocity.Z=FMath::Sqrt(Gravity*133.);
                    SetMovementMode(MOVE_Falling);
                    return true;
                }
                if(Distance>Radius+8. && (Rise<=242. || Distance>Radius+36.))continue;
                if(Rise>242.)
                {
                    if(Velocity.Z< -72.)continue;
                    // Brace for the rail only once the actual floor is
                    // within reach. The required speed decreases with height.
                    if(Step<=242. && Rise-Step>=24.)
                        Velocity.Z=FMath::Max(Velocity.Z,FMath::Sqrt(Gravity*(Rise-219.)));
                    Acceleration-=Toward*(Acceleration|Toward);
                    const double Closing=FMath::Max(0.,(Distance-Radius-3.)*18.);
                    Velocity-=Toward*FMath::Max(0.,(Velocity|Toward)-Closing);
                    return true;
                }
                Motion.Start=Here;
                Motion.Lip=Lip.ImpactPoint;
                Motion.Landing=Release?Cross:Target;
                Motion.Pull=0;
                Motion.Duration=FMath::Clamp(.37f+.00147f*float(Rise)+.00062f*float((Cross-Here).Size2D()),.47f,.82f);
                Motion.Recovery=Motion.Duration+.16f;
                Motion.Running=false;
                Velocity=FVector::ZeroVector;
                SetMovementMode(MOVE_Custom,ClimbMode);
                return true;
            }
            return false;
        };
        constexpr double Lower=216.;
        if(FindRim(Maximum+Guard+2.))
        {
            if(TryLanding())return;
            if(Lip.ImpactPoint.Z-Feet.Z<=Lower)continue;
        }
        if(FindRim(Lower) && TryLanding())return;
    }
}

bool UNightMovement::LipIsSolid() const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NightLip),false,CharacterOwner);
    return GetWorld()->LineTraceSingleByChannel(Hit,Motion.Lip+FVector(0,0,4),
            Motion.Lip-FVector(0,0,5),ECC_Pawn,Params) && IsWalkable(Hit) && !Cast<APawn>(Hit.GetActor());
}

void UNightMovement::EndPull(bool Complete)
{
    Motion.Duration=0;
    Motion.Lockout=.23f;
    Velocity=Complete?(Motion.Landing-Motion.Start).GetSafeNormal2D()*179.:FVector::ZeroVector;
    SetMovementMode(Complete?MOVE_Walking:MOVE_Falling);
}

float FNightTraverseState::CrossEnd(double Half) const
{
    return FMath::Lerp(.923f,.816f,FMath::Clamp(float(Lip.Z+Half+7.-Landing.Z)/120.f,0.f,1.f));
}

FVector FNightTraverseState::PositionAt(float T,double Half) const
{
    const double Top=Lip.Z+Half+7.;
    const FVector Lift(Start.X,Start.Y,Top),Over(Landing.X,Landing.Y,Top);
    const float OverEnd=CrossEnd(Half);
    if(T<RiseEnd)
    {
        // Catch the lip before driving through the arms. Preserve upward
        // momentum for a high catch, then roll the shoulders over it.
        const double H=Lift.Z-Start.Z;
        const double U=FMath::Clamp(double(T/RiseEnd),0.,1.);
        const double Jump=FMath::Clamp((H-153.)/H,0.,.64);
        const double Arc=Jump*(1.-FMath::Pow(1.-FMath::Min(1.,U*2.74),1.9))+
                         (1.-Jump)*FMath::SmoothStep(0.,1.,U);
        return FMath::Lerp(Start,Lift,Arc);
    }
    if(T<OverEnd)return FMath::Lerp(Lift,Over,FMath::SmoothStep(RiseEnd,OverEnd,T));
    return FMath::Lerp(Over,Landing,FMath::SmoothStep(OverEnd,1.f,T));
}

// An owning client's saved-move replay can correct both the height at
// takeoff and the clock. Always follow the verified lift, cross and drop
// segments in sequence. Interpolating a world-space chord can clip a rail.
FVector FNightCatchTrack::Step(const FNightTraverseState& Climb,double Half,float Dt,bool Corrected)
{
    if(!Climb.Pulling())
    {
        *this={};
        return FVector::ZeroVector;
    }
    const float Actual=FMath::Clamp(Climb.Pull/Climb.Duration,0.f,1.f);
    const FVector Capsule=Climb.PositionAt(Actual,Half);
    float Draw=Actual;
    if(Phase>=0.f && (Corrected || Offset) &&
        FVector::DistSquared(Grip,Climb.Lip)<24.*24. &&
        FVector::DistSquared(Target,Climb.Landing)<24.*24. &&
        FVector::DistSquared2D(Anchor,Climb.Start)<24.*24.)
    {
        // Do not play a correction backwards. Bound forward catch-up
        // and converge before landing on the far side of the wall.
        const float Ahead=Phase+1.52f*Dt/Climb.Duration;
        const float Latest=FMath::Lerp(FMath::Min(Actual,Ahead),Actual,FMath::SmoothStep(.82f,.97f,Actual));
        Draw=FMath::Max(Phase,Latest);
        constexpr float Crest=FNightTraverseState::RiseEnd;
        // If the jump itself changed, the same clip time can be lower in
        // world space. Invert the monotone part of the new ascent.
        if(Draw<Crest && Climb.PositionAt(Draw,Half).Z<Last.Z-.05)
        {
            float A=Draw,B=Crest;
            for(int I=0;I<13;++I)
            {
                const float Mid=(A+B)*.5f;
                if(Climb.PositionAt(Mid,Half).Z<Last.Z)A=Mid;
                else B=Mid;
            }
            Draw=B;
        }
        // A teleport or a wholly different catch must win immediately.
        if(FVector::DistSquared(Capsule,Climb.PositionAt(Draw,Half))>100.*100.)Draw=Actual;
    }
    Grip=Climb.Lip;
    Anchor=Climb.Start;
    Target=Climb.Landing;
    Phase=Draw;
    Offset=FMath::Abs(Draw-Actual)>.0001f;
    Last=Offset?Climb.PositionAt(Draw,Half):Capsule;
    return Last-Capsule;
}

void UNightMovement::PhysCustom(float Dt,int32 Iterations)
{
    if(CustomMovementMode!=ClimbMode)
    {
        Super::PhysCustom(Dt,Iterations);
        return;
    }
    if(CharacterOwner->GetLocalRole()==ROLE_SimulatedProxy)return;
    if(!Motion.Pulling()){EndPull(false);return;}
    const double Half=CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const float RiseEnd=FNightTraverseState::RiseEnd;
    const float OverEnd=Motion.CrossEnd(Half);
    const float Age=Motion.Pull/Motion.Duration;
    if(Age<.56f && !LipIsSolid()){EndPull(false);return;}
    const float Goal=FMath::Min(1.f,(Motion.Pull+Dt)/Motion.Duration);
    const FVector Old=UpdatedComponent->GetComponentLocation();
    // Sweep every corner even in a single long server frame. Don't teleport
    // through cover built after takeoff or an opponent occupying the deck.
    for(float T:{RiseEnd,OverEnd,Goal})
    {
        if(T<=Age || T>Goal)continue;
        FHitResult Hit;
        const FVector Step=Motion.PositionAt(T,Half)-UpdatedComponent->GetComponentLocation();
        SafeMoveUpdatedComponent(Step,UpdatedComponent->GetComponentQuat(),true,Hit);
        if(Hit.bStartPenetrating || (Hit.IsValidBlockingHit() && Hit.Time<.995f))
        {
            EndPull(false);
            return;
        }
        if(T==Goal)break;
    }
    Motion.Pull=Goal*Motion.Duration;
    if(Dt>MIN_TICK_TIME)Velocity=(UpdatedComponent->GetComponentLocation()-Old)/Dt;
    if(Goal>=1.f)
    {
        FFindFloorResult Floor;
        FindFloor(UpdatedComponent->GetComponentLocation(),Floor,false);
        const bool OnFloor=Floor.IsWalkableFloor() && Floor.GetDistanceToFloor()<5.;
        const bool OverWall=FMath::Abs(Motion.Landing.Z-Motion.Lip.Z-Half-7.)<.5;
        EndPull(OnFloor);
        if(OverWall && !OnFloor)Velocity=(Motion.Landing-Motion.Start).GetSafeNormal2D()*305.;
    }
}
