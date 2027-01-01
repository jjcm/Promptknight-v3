#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightDescent.h"
#include "NightSupply.generated.h"
class UProceduralMeshComponent;
class ANightFighter;

// A chest uses the class defaults. A carried gun can be genuinely empty.
USTRUCT()
struct FNightSalvage
{
    GENERATED_BODY()
    UPROPERTY() int16 Loaded=-1;
    UPROPERTY() int16 Reserve=0;
    // A mixed box starts with one finite refill per class. Materialize
    // balances on first use so the rest can be shared with another player.
    UPROPERTY() TArray<int32> Remaining;
    UPROPERTY() int8 AmmoFor=-1;
    UPROPERTY() uint8 Tier=0;
    UPROPERTY() uint8 Variant=0;
    UPROPERTY() int Signature=0;
    bool Recovered() const { return Loaded>=0; }
    int Rounds() const { return Loaded+Reserve; }
};

UCLASS()
class ANightSupply : public AActor
{
    GENERATED_BODY()
public:
    ANightSupply();
    static void DressUtility(UProceduralMeshComponent* Prop,int Kind);
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    void DropTo(FVector Destination);
    void TossFrom(FVector From,float Lift);
    void DelayTossUntil(float Time);
    FVector VisualBase() const {return Load->GetComponentLocation();}
    bool InFlight() const {return Falling;}
#if !UE_BUILD_SHIPPING
    bool CheckDescent();
#endif
    // Host-only. Sharing items while sprinting or facing a wall must
    // leave it for a teammate. Explicit E can still take it back.
    TWeakObjectPtr<ANightFighter> SharedBy;
    float SharedUntil=0.f;
    UFUNCTION() void Assemble();
    UPROPERTY(ReplicatedUsing=Assemble) int32 Kind=0;
    UPROPERTY(ReplicatedUsing=Assemble) FNightSalvage Cargo;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Item;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Beacon;
private:
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Load;
    UPROPERTY(ReplicatedUsing=BeginFall) FNightDescent Descent;
    UFUNCTION() void BeginFall();
    void UpdateFall(float Clock);
    bool Falling=false;
    int Built=-1,BuiltTier=-1,BuiltModel=-1;
    int VisualModel() const;
    float Phase=0;
};
