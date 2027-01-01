#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NightFootfall.h"
#include "NightHabitat.h"
#include "NightWeather.h"
#include "NightSound.generated.h"
class ANightPilot;
class UNightBook;
class ANightFighter;
class ANightBuggy;
struct FNightDriveSound;
struct FNightCanopy;
enum class ENightStrike : uint8;
class ANightState;
class UAudioComponent;
class USoundWave;
struct FStreamableHandle;
class USoundAttenuation;

enum class ENightSoundEvent : uint8
{
    ZipStart, ZipStop, LaunchPad, Chute, Repair, Barrel, DoorOpen, DoorClose, Birds, Service, Tool, DropLand
};

UCLASS()
class UNightSound : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    void Mix(const ANightPilot& Pilot,const ANightState& Match,float Dt);
    void Play(FName Key,float Gain=.48f,float Pitch=1.f,bool Music=false);
    void At(const ANightFighter* Source,FName Key,FVector Point,float Gain,float Pitch=1.f);
    void SlideStart(const ANightFighter& Source);
    void Footstep(const ANightFighter* Source,FName Voice,FVector Point,float Gain,float Pitch,uint32 Step,bool Walking);
    // Both feet at once, on whatever Hit is made of. Call it from Landed, while
    // the movement component still has the speed of the fall.
    void Landing(const ANightFighter* Source,const FHitResult& Hit);
    void Impact(FVector Point,ENightStrike Contact,int Seed);
    void Shot(const ANightFighter* Source,int Kind,int Variant,FVector Point,FVector Impact,ENightStrike Contact,int Seed,
              FVector LaunchAxis=FVector::ZeroVector);
    void Blend(float Seconds);
    void Event(ENightSoundEvent Kind,FVector Point);
    void Drive(ANightBuggy& Car,FNightDriveSound& DriveMix,TArray<TObjectPtr<UAudioComponent>>& Voices,
               float Dt,double Dist,uint8 Pedals,float Slip);
    void Tune(ANightBuggy& Car);
    virtual void Deinitialize() override;

#if !UE_BUILD_SHIPPING
    bool ReportSilent() const
    {
        return Active && ReportMuted && !Focus.IsValid() && !CameraEar && EffectsGain==0.f &&
            !Broadcast && !Melody && !Birdsong && FieldVoices.IsEmpty() && Reports.IsEmpty() && Trails.IsEmpty() && Delayed.IsEmpty();
    }
    bool ListeningToField() const {return Active && !ReportMuted && Focus.IsValid() && EffectsGain>0.f;}
    bool PlayingRadio(int Expected=INDEX_NONE) const;
    bool PlayingScore() const;
    void FinishBounce();
    void AudioProof(ANightFighter& Hero);
#endif
private:
    TSharedPtr<FStreamableHandle> Warmup;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<USoundWave>> Sounds;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Close;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Far;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Stride;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Street;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Horizon;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<UAudioComponent>> Loops;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> Blender;
    double LastBlend=-10.;
    float BlendClock=-1.f;
    UPROPERTY(Transient) TWeakObjectPtr<ANightFighter> Focus;
    FVector Ear=FVector::ZeroVector;
    NightFootfall::FProbe Feet;
    uint32 Arrivals=0;
    uint32 EventsHeard=0;
    // Reports travel from the last muzzle position. A separate, much smaller
    // list follows only rounds that could cross our local listening position.
    struct FReport
    {
        FVector Source,Axis;
        double Launched;
        int32 Seed;
        int Kind,Variant;
        float Pitch;
        bool Rival=false;
    };
    struct FDelayed
    {
        FVector Point;
        double Due;
        FName Cue;
        float Level,Pitch;
    };
    struct FSight
    {
        FVector From=FVector::ZeroVector,To=FVector::ZeroVector;
        double Time=-1.;
        bool Covered=false;
    };
    TArray<FReport> Reports,Trails;
    TArray<FDelayed> Delayed;
    FSight Checks[8];
    int ProbeIndex=0,ProbeBudget=0;
    FVector Mirror=FVector::ZeroVector;
    float MirrorGain=0.f,FieldLevel=0.f;
    double LastEcho=-1.,NextCase=0.,NextPass=0.;
    void Arrive(const FReport& Report,bool Own);
    void OwnShot(const FReport& Report,const ANightFighter& Fighter,float Level);
    bool Passing(const FReport& Report,const FVector* End=nullptr);
    bool Muffled(FVector From,FVector To);
    void Advance(float Dt,bool Listen,bool Moved);
    FVector Pan(FVector Offset) const;
    NightHabitat::FMix Habitat;
    FNightSky Sky;
    float Shelter=0.f,Canopy=0.f,Grit=0.f,Hush=0.f,Dusk=0.f,Ceiling=0.f,Beat=0.f,Cable=0.f;
    double LastFlash=-10.,RollAt=-1.,NextTrain=0.,HornAt=0.;
    FVector Bolt=FVector::ZeroVector,EngineAt=FVector::ZeroVector;
    float RailSpeed=-1.f,RailLevel=0.f,StormPower=0.f;
    bool NearTrack=false;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> Railway;
    void Landscape(const ANightState& Match,float Dt,bool Roaming,float Weather);
    void Train(const ANightState& Match,float Dt,bool Roaming);
    float Countryside[8]{};
    TWeakObjectPtr<ANightFighter> GlideSource;
    float GlideAge=0.f,ToSample=0.f;
    NightFootfall::FContact SlideFloor;
    float SlideLayers[NightFootfall::Count]={};
    bool Dragging=false;
    float NextSample=0.f;
    TSharedPtr<FNightCanopy> Orchestra;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> Melody;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> Birdsong;
    void Soundscape(const ANightState& Match,bool Field,bool ScoreAllowed,float Windward,float Level,float Duck,float Dt);
    float Pressure=0.f,Danger=0.f;
    float MusicGain=.54f,EffectsGain=.78f,Ocean=0,Stream=0,RainMix=0,Wind=0,Hook=0,Heat=0,Lantern[2]={};
    int32 LastStage=-1,LastCount=-1,LastPlace=0;
    bool HeardFinalShot=false;
    bool Active=false,Out=false,CameraEar=false;
    void Lobby(UNightBook& Book,float Desired,float Dt);
    void Radio(const ANightState& Match,bool Listen,float Gain);
    TArray<TWeakObjectPtr<ANightBuggy>> Radios;
    TWeakObjectPtr<ANightBuggy> Station;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> Broadcast;
    int StationTrack=INDEX_NONE;
    int Overture=INDEX_NONE,Outgoing=INDEX_NONE;
    float Remaining=0.f,Transition=0.f;
    void Bed(FName Key,float& Amount,float Desired,float Rate,float Dt);
    USoundWave* Load(FName Key);
    void Remember(UAudioComponent* Voice);
    TArray<TWeakObjectPtr<UAudioComponent>> FieldVoices;
    float MenuGain=.78f;
    bool ReportMuted=false;
    void Range(FVector Point,FName Key,float Gain,float Pitch,bool LongRange,bool Covered=false);
    void Contact(const ANightFighter* Source,const FString& Wave,FVector Point,float Gain,float Pitch);
#if !UE_BUILD_SHIPPING
    float RecordingSeconds=-1.f,Clock=0.f;
    FString Bounce;
    bool SilentDevice=false;
#endif
};
