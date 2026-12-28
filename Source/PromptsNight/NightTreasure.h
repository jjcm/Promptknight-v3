#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NightTreasure.generated.h"

class ANightPilot;
class ANightState;
class ANightChest;
class UAudioComponent;
class UPointLightComponent;
class USoundWave;

// A few local lights and one directional voice are enough for the entire
// island. They track the viewer, including the fighter being spectated.
UCLASS()
class UNightTreasure : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    void Mix(ANightPilot& Pilot,const ANightState& Match,float Dt);
    virtual void Deinitialize() override;
private:
    struct FPool
    {
        TWeakObjectPtr<ANightChest> Target;
        TWeakObjectPtr<UPointLightComponent> Glow;
        float Amount=0.f;
        bool Clear=false,Gold=false;
    };
    FPool Lamps[3];
    TWeakObjectPtr<ANightChest> Voice;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> Choir;
    UPROPERTY(Transient) TObjectPtr<USoundWave> Vowel;
    float UntilScan=0.f,Level=0.f;
    bool Occluded=false,Checked=false;
};
