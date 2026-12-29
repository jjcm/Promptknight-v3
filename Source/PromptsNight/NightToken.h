#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightDescent.h"
#include "NightToken.generated.h"

class ANightFighter;
class UProceduralMeshComponent;

// A token belongs to one eliminated pawn. The squad retains the recovery
// even when the player who reached it first is knocked out.
UCLASS()
class ANightToken : public AActor
{
    GENERATED_BODY()
public:
    ANightToken();
    void Drop(ANightFighter& Fallen);
    bool ForSquad(const FString& User) const;
    bool CanTake(const ANightFighter& Other) const;
    FVector Position() const;
    virtual void Tick(float Dt) override;
    virtual bool IsNetRelevantFor(const AActor* RealViewer,const AActor* ViewTarget,const FVector& SrcLocation) const override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(Replicated) TObjectPtr<ANightFighter> Patient;
private:
    void Land(FVector From,bool Toss);
    void Build();
    UPROPERTY(Replicated) FNightDescent Path;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Medal;
    float CheckFloor=-1.f;
};
