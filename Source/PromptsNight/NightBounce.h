#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightBounce.generated.h"

class ANightFighter;

// The authority owns the swept arc and applies the launch once. Clients only
// interpolate the fruit and display its contact ring.
UCLASS()
class ANightBounce : public AActor
{
    GENERATED_BODY()
public:
    ANightBounce();
    static bool IsFootThrow(double Pitch){return FRotator::NormalizeAxis(Pitch)<=-48.;}
    static bool Toss(ANightFighter& From,const FRotator* Aim=nullptr);
    static void Push(UWorld& World,FVector Center,AActor* Ignore,bool Arrival);
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UPROPERTY(ReplicatedUsing=ShowBurst) bool Spent=false;
    UFUNCTION() void ShowBurst();
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Art;
    void Burst(FVector Where);
    bool FootThrow=false;
    FVector Motion{};
    float Age=0;
};
