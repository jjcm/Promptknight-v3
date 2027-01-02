#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/CharacterMovementReplication.h"
#include "NightTraversal.generated.h"

class ANightFighter;

// Time and distance here are driven by movement steps, including replays. A
// missed move must never give us an extra jump, free sprint or second slide.
struct FNightTraverseState
{
    float Energy=300.f, Recovery=0, Lockout=0;
    bool Exhausted=false, Running=false, WasLow=false, JumpArc=false;
    bool SprintJump=false, SlideQueued=false;
    bool DashAir=false, DashJumped=false, WasJump=false, WasDash=false;
    uint8 AirJumps=0, AirDashes=0;
    float DashTime=0.f, DashCooldown=0.f;
    FVector DashDir=FVector::ZeroVector;
    float Slide=0;
    FVector Heading=FVector::ZeroVector;
    float Pull=0, Duration=0;
    FVector Start=FVector::ZeroVector, Lip=FVector::ZeroVector, Landing=FVector::ZeroVector;
    bool Pulling() const {return Duration>0;}
    bool Dashing() const {return DashTime>0.f;}
    bool InDashJumpWindow() const;
    static constexpr float RiseEnd=.612f;
    float CrossEnd(double Half) const;
    FVector PositionAt(float Phase,double Half) const;
};

// Local presentation only. This state is never predicted or sent.
struct FNightCatchTrack
{
    FVector Step(const FNightTraverseState& Climb,double Half,float Dt,bool Corrected);
    float Phase=-1.f;
    bool Offset=false;
private:
    FVector Grip=FVector::ZeroVector, Anchor=FVector::ZeroVector;
    FVector Target=FVector::ZeroVector, Last=FVector::ZeroVector;
};

// Extra client input beyond FSavedMove_Character's four custom flag bits.
struct FNightNetworkMoveData final : FCharacterNetworkMoveData
{
    bool bWantsDash=false;
    virtual void ClientFillNetworkMoveData(const FSavedMove_Character& ClientMove,ENetworkMoveType MoveType) override;
    virtual bool Serialize(UCharacterMovementComponent& CharacterMovement,FArchive& Ar,UPackageMap* PackageMap,ENetworkMoveType MoveType) override;
};

struct FNightNetworkMoveDataContainer final : FCharacterNetworkMoveDataContainer
{
    FNightNetworkMoveDataContainer()
    {
        NewMoveData=&MoveData[0];
        PendingMoveData=&MoveData[1];
        OldMoveData=&MoveData[2];
    }
private:
    FNightNetworkMoveData MoveData[3];
};

// Standard UE good-move acknowledgements are unchanged. A correction also
// restores the server's constraint and timers before replaying pending moves.
struct FNightMoveReply final : FCharacterMoveResponseDataContainer
{
    FNightTraverseState State;
    float CapturedAt=-1.f;
    virtual void ServerFillResponseData(const UCharacterMovementComponent& Move,const FClientAdjustment& Adjust) override;
    virtual bool Serialize(UCharacterMovementComponent& Move,FArchive& Ar,UPackageMap* Map) override;
};

UCLASS()
class UNightMovement : public UCharacterMovementComponent
{
    GENERATED_BODY()
public:
    explicit UNightMovement(const FObjectInitializer& Init);
    static constexpr uint8 ClimbMode=1;
    static constexpr float SlideTime=.84f;

    FNightTraverseState Motion;
    bool Reach=false;
    bool WantsDash=false;
    uint32 CorrectionSequence=0;

    using Super::DoJump;
    virtual bool DoJump(bool bReplayingMoves,float DeltaTime) override;
    virtual bool HandlePendingLaunch() override;
    virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode,uint8 PreviousCustomMode) override;
    virtual float GetGravityZ() const override;
    virtual float GetMaxJumpHeight() const override;
    virtual float GetMaxSpeed() const override;
    virtual bool IsWalkable(const FHitResult& Hit) const override;
    virtual bool StepUp(const FVector& Down,const FVector& Delta,const FHitResult& Hit,FStepDownResult* Result=nullptr) override;
    virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
    virtual bool ClientUpdatePositionAfterServerUpdate() override;
#if !UE_BUILD_SHIPPING
    virtual bool ForcePositionUpdate(float Dt) override;
#endif
    virtual void MoveAutonomous(float Stamp,float Dt,uint8 Flags,const FVector& Input) override;
    using Super::ServerMoveHandleClientError;
    virtual void ServerMoveHandleClientError(float Stamp,float Dt,const FVector& Input,const FVector& Location,
        FMovementBaseInterfaceData* Base,FName Bone,uint8 Mode) override;
    virtual void ClientHandleMoveResponse(const FCharacterMoveResponseDataContainer& Response) override;
    virtual void UpdateFromCompressedFlags(uint8 Flags) override;
    virtual void UpdateCharacterStateBeforeMovement(float Dt) override;
    virtual void UpdateCharacterStateAfterMovement(float Dt) override;
    virtual void CalcVelocity(float Dt,float Friction,bool Fluid,float Braking) override;
    virtual void PhysCustom(float Dt,int32 Iterations) override;
    virtual void PhysWalking(float Dt,int32 Iterations) override;
    virtual void PhysFalling(float Dt,int32 Iterations) override;
    virtual void ProcessLanded(const FHitResult& Hit,float Remaining,int32 Iterations) override;
    void ResetMotion();
    uint16 Hint() const;
private:
    FNightNetworkMoveDataContainer MoveContainer;
    FNightMoveReply Reply;
    TOptional<FVector> CableFrom;
    void TryLedge(const ANightFighter& Hero);
    bool LipIsSolid() const;
    void EndPull(bool Complete);
};
