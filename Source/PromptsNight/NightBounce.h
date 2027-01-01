#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightBounce.generated.h"

class ANightFighter;
class ANightBuggy;

// The authority owns the swept arc and applies the launch once. Clients only
// interpolate the fruit and display its contact ring.
UCLASS()
class ANightBounce : public AActor
{
    GENERATED_BODY()
public:
    ANightBounce();
    static bool IsFootThrow(double Pitch){return FRotator::NormalizeAxis(Pitch)<=-48.;}
    static constexpr float Windup=.11f;
    static constexpr double SplashRadius=475.,BerryRadius=650.;
    static bool Toss(ANightFighter& From,const FRotator* Aim,int Kind,bool Aimed=false);
    static bool Preview(const ANightFighter& From,FRotator Look,TArray<FVector>& Path);
    static bool Crush(ANightBuggy& Car,FVector Point,int Kind);
    static void Push(UWorld& World,FVector Center,AActor* Ignore,bool Arrival);
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UPROPERTY(ReplicatedUsing=ShowBurst) bool Spent=false;
    UFUNCTION() void ShowBurst();
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Art;
    void Burst(FVector Where);
    UPROPERTY(Replicated) int32 Payload=INDEX_NONE;
    UPROPERTY(ReplicatedUsing=OnRep_Released) bool Released=false;
    UFUNCTION() void OnRep_Released();
    void Restore(FVector Where);
    bool FootThrow=false,Chain=false;
    int32 Index=0;
    FVector Origin{};
    FVector Motion{};
    float Age=0;
};
