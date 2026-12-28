#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NightFootfall.h"
#include "NightHabitat.h"
#include "NightSound.generated.h"
class ANightPilot;
class ANightFighter;
enum class ENightStrike : uint8;
class ANightState;
class UAudioComponent;
class USoundWave;
struct FStreamableHandle;
class USoundAttenuation;

UCLASS()
class UNightSound : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    void Mix(const ANightPilot& Pilot,const ANightState& Match,float Dt);
    void Play(FName Key,float Gain=.48f,float Pitch=1.f,bool Music=false);
    void At(const ANightFighter* Source,FName Key,FVector Point,float Gain,float Pitch=1.f);
    void Footstep(const ANightFighter* Source,FName Voice,FVector Point,float Gain,float Pitch,uint32 Step);
    // Both feet at once, on whatever Hit is made of. Call it from Landed, while
    // the movement component still has the speed of the fall.
    void Landing(const ANightFighter* Source,const FHitResult& Hit);
    void Impact(FVector Point,ENightStrike Contact,int Seed);
    void Shot(const ANightFighter* Source,int Kind,int Variant,FVector Point,FVector Impact,ENightStrike Contact,int Seed);
    virtual void Deinitialize() override;

#if !UE_BUILD_SHIPPING
    void FinishBounce();
#endif
private:
    TSharedPtr<FStreamableHandle> Warmup;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<USoundWave>> Sounds;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Close;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Far;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Stride;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<UAudioComponent>> Loops;
    UPROPERTY(Transient) TWeakObjectPtr<ANightFighter> Focus;
    FVector Ear=FVector::ZeroVector;
    NightFootfall::FProbe Feet;
    uint32 Arrivals=0;
    NightHabitat::FMix Habitat;
    float Countryside[8]{};
    TWeakObjectPtr<ANightFighter> GlideSource;
    float GlideAge=0.f,ToSample=0.f,Frozen=0.f,SnowDrag=0.f,EarthDrag=0.f;
    float NextSample=0.f;
    float MusicGain=.54f,EffectsGain=.78f,Ocean=0,Stream=0,RainMix=0,Wind=0,Hook=0,Heat=0,Lantern[2]={};
    int32 LastStage=-1,LastCount=-1,LastPlace=0;
    bool Active=false,Out=false,CameraEar=false;
    void Bed(FName Key,float& Amount,float Desired,float Rate,float Dt);
    USoundWave* Load(FName Key);
    void Range(FVector Point,FName Key,float Gain,float Pitch,bool LongRange);
    void Contact(const ANightFighter* Source,const FString& Wave,FVector Point,float Gain,float Pitch);
#if !UE_BUILD_SHIPPING
    float RecordingSeconds=-1.f,Clock=0.f;
    FString Bounce;
    bool SilentDevice=false;
#endif
};
