#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "NightSquall.generated.h"
class AActor;
class ANightPilot;
class ANightState;
class UMaterialInstanceDynamic;
class UPostProcessComponent;
class UProceduralMeshComponent;
class UTexture2D;
struct FStreamableHandle;

/**
 * The storm outside the tide: rain and its splashes, the air behind the wall, and water on the lens.
 * Its materials place and animate everything, so a frame costs a handful of parameters and a small
 * fixed number of roof traces, and only near the wall or beyond it. It is scenery and nothing else:
 * no collision, replication or shared randomness, and a machine that cannot render builds none of it.
 */
UCLASS()
class UNightSquall : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    /** Call on every rendered frame, in the lobby and results as well, so the storm can load early and clear away. */
    void Mix(const ANightPilot& Pilot,const ANightState& Match,float Dt);
    virtual void Deinitialize() override;
    float RainLevel() const { return Rain; }

private:
    float Rain=0.f;
    struct FCanopy;
    bool Fetch();
    bool Raise();
    void Show(bool Raining,bool Hazy,bool Wet);

    TSharedPtr<FStreamableHandle> Warmup;
    TPimplPtr<FCanopy> Canopy;
    UPROPERTY(Transient) TObjectPtr<AActor> Weather;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Marks;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Mist;
    UPROPERTY(Transient) TObjectPtr<UPostProcessComponent> Glass;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RainStyle;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> AirStyle;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LensStyle;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Roofs;
    FVector LastEye=FVector::ZeroVector,Rush=FVector::ZeroVector;
    double Fallen[2]={};
    float Presence=0.f,Grade=0.f,Sky=0.f,Soaked=0.f,Gale=0.f;
    int Rehearsals=8;
    bool Absent=false,Running=false;
#if !UE_BUILD_SHIPPING
    FVector2D Rehearsed=FVector2D::ZeroVector;
#endif
};
