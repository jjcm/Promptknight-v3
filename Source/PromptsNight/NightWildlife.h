#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightBrushLife.h"
#include "NightWildlife.generated.h"

namespace ShoalArt::HighRoost {struct FRange;}
class ANightMode;
class ANightFighter;
struct FNightContact;

// Small short-range replicated poses. No movement component, nav data,
// overlapping shapes or collision responses for the player to bump into.
USTRUCT()
struct FNightWildPose
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize Feet=FVector::ZeroVector;
    UPROPERTY() uint8 Yaw=0;
    UPROPERTY() uint8 Stride=0;
    UPROPERTY() uint8 Phase=0;
    UPROPERTY() bool Fallen=false;
};

UCLASS()
class ANightCritter final : public AActor
{
    GENERATED_BODY()
public:
    ANightCritter();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void Tick(float Seconds) override;
    void Publish();
    void Fall();
    bool Trace(FVector From,FVector Axis,FNightContact& Surface) const;

    UPROPERTY(Replicated) int32 Patch=INDEX_NONE;
    UPROPERTY(Replicated) uint8 Breed=0;
    UPROPERTY(ReplicatedUsing=ReceivePose) FNightWildPose Pose;
    UFUNCTION() void ReceivePose();
    ShoalArt::FBrushLife::FAnimal Animal;
    float NextAttackAt=-20.f;
private:
    float FallAge=0;
    bool Placed=false;
};

// A patch can stream back in after a spectator cut. Once killed it stays
// empty for this round, even when nobody is nearby.
struct FNightWildlife
{
    TMap<int,TWeakObjectPtr<ANightCritter>> Residents;
    TSet<int> Cleared;
    float Visit=0,Think=0,Listen=0;
    void Advance(ANightMode& Mode,float Dt);
    void Clear();
    int Trace(FVector From,FVector Axis,FNightContact& Surface) const;
    bool Hit(int Id,ANightFighter* Killer=nullptr);
    TSharedPtr<ShoalArt::HighRoost::FRange> Sky;
    void AdvanceSky(ANightMode& Host,bool Survey,bool ListenForShots);
    int TraceSky(FVector From,FVector Axis,FNightContact& Contact) const;
    bool HitBird(int Id);
#if !UE_BUILD_SHIPPING
    bool CheckSky();
#endif
};

namespace NightFauna
{
    bool Ellipsoid(FVector From,FVector Axis,const FTransform& Pose,FVector Center,FVector Extent,FNightContact& Hit);
    bool InWay(UWorld* World,FVector From,FVector Axis,double Limit);
}
