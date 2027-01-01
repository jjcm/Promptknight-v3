#pragma once
#include "CoreMinimal.h"

class ANightState;
struct FPostProcessSettings;
class UWorld;
class UDirectionalLightComponent;
class USkyLightComponent;
class UExponentialHeightFogComponent;
class UMaterialInstanceDynamic;

// Weather belongs to a place and the match clock. It consumes no gameplay RNG.
struct FNightSky
{
    float Daylight=1,Gold=0,Mist=0,Rain=0,Thunder=0,Snow=0,Dust=0,Fog=0,Gust=0,Lightning=0,Elevation=35;
    FVector Strike=FVector::ZeroVector;
    float Cloud() const { return FMath::Max3(Rain,Snow,Dust); }
};
namespace NightWeather
{
    constexpr float LobbyIntensity=.79f;
    USkyLightComponent* SharedSkylight(UWorld* World);
    void Grade(FPostProcessSettings& FX,FVector Where,bool Enabled);
    FNightSky At(const UWorld* World,FVector Where);
    FNightSky Sample(int32 Seed,float Seconds,FVector Where);
}

struct FNightLightRig
{
    TWeakObjectPtr<UDirectionalLightComponent> Sun,Fill;
    TWeakObjectPtr<USkyLightComponent> Skylight;
    TWeakObjectPtr<UExponentialHeightFogComponent> Mist;
    TWeakObjectPtr<UMaterialInstanceDynamic> Sky,Water,Basins;
    TArray<TWeakObjectPtr<class UProceduralMeshComponent>> Channels;
    bool Flowing=true;
    void SetCurrent(bool Enabled);
    float Next=0;
    float LanternGain=1.f,Evening=0.f,Wind=0.f;
    void Tick(const ANightState& State,float Dt);
};
