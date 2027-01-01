#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightMotorPrediction.h"
#include "NightRebound.h"
#include "NightSoundDrive.h"
#include "NightBuggy.generated.h"


class ANightFighter;
struct FNightBodywork;
class ANightMode;
class ANightIsland;
class UPerformer;
class UBoxComponent;
class UProceduralMeshComponent;
class UAudioComponent;

// The driver needs the decision on the next movement update even if the
// packet that announced it was lost. Keep it atomic with the timestamp.
// Otherwise field deltas can deliver newer positions with the previous call.
USTRUCT()
struct FNightMotorSample
{
    GENERATED_BODY()
    UPROPERTY() float Stamp=0;
    // One-based pavilion index, positive for through and negative for stop.
    UPROPERTY() int16 Ramp=0;
    UPROPERTY() bool Launched=false;

    bool NetSerialize(FArchive& Ar,UPackageMap*,bool& Success)
    {
        Ar<<Stamp;
        uint8 Active=Ramp!=0;
        Ar.SerializeBits(&Active,1);
        if(Active)
        {
            Ar<<Ramp;
            uint8 Lift=Launched;
            Ar.SerializeBits(&Lift,1);
            Launched=Lift!=0;
        }
        else
        {
            Ramp=0;
            Launched=false;
        }
        Success=!Ar.IsError();
        return Success;
    }
};
template<> struct TStructOpsTypeTraits<FNightMotorSample> : TStructOpsTypeTraitsBase2<FNightMotorSample>
{
    enum {WithNetSerializer=true};
};

USTRUCT()
struct FNightMotorFrame
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize10 Hub=FVector::ZeroVector;
    UPROPERTY() FRotator Angle=FRotator::ZeroRotator;
    UPROPERTY() int16 Speed=0;
    UPROPERTY() int16 Fall=0;
    UPROPERTY() int16 Slip=0; // hundredths of a degree, direction of travel relative to chassis
    UPROPERTY() int8 Steer=0;
    UPROPERTY() uint8 Keys=0;
    UPROPERTY() bool Air=false;
    UPROPERTY() uint16 Charge=65535;
    UPROPERTY() uint8 Cool=0;
    UPROPERTY() bool Exhausted=false;
    UPROPERTY() bool Firing=false;
    // Angular velocity in tenths of a degree/second, recovery window in ms.
    UPROPERTY() int16 PitchRate=0;
    UPROPERTY() int16 RollRate=0;
    UPROPERTY() int16 YawRate=0;
    UPROPERTY() int16 NoseLift=0;
    UPROPERTY() int16 Heel=0;
    UPROPERTY() uint16 Drift=0;
    UPROPERTY() FNightMotorSample Sample;
    UPROPERTY() uint16 Ticket=0;
    UPROPERTY() uint16 Through=0;
};

// The pilot stays in possession of their fighter. The server accepts only
// button state, rechecks seat access and performs its own chassis sweeps.
UCLASS()
class ANightBuggy final : public AActor
{
    GENERATED_BODY()
public:
    ANightBuggy();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    static void Park(ANightMode& Match,const ANightIsland& Island);
    static void ParkCoast(ANightMode& Match,const ANightIsland& Island,int I,FRandomStream& Dice);
    static ANightBuggy* Underfoot(const ANightFighter& Fighter);
    static ANightBuggy* Nearby(const ANightFighter& Fighter);
    enum : uint8 {Gas=1,Back=2,Left=4,Right=8,Brake=16,Boost=32,Horn=64,Controls=Gas|Back|Left|Right|Brake|Boost|Horn};
    static constexpr int MaxHP=460;
    static constexpr int RampKmh=40,ExitKmh=60;
    static constexpr float Limit=2260,Highway=3120,DirtGrip=.26f;
    static float TractionAt(FVector At);
    bool Airborne() const {return Air;}
    static constexpr float BoostDuration=3.2f,RefillTime=6.4f,BoostGain=1.32f;
    float Fuel() const {return Charge;}
    bool Boosting() const {return Burning;}
    bool Resting() const {return Exhausted;}
    float Traction() const {return Grip;}
    bool Board(ANightFighter& F);
    bool Leave(bool Forced=false);
    bool LeaveRider(ANightFighter& F,bool Forced=false);
    void SetLayout(int Seats);
    int Seats() const {return Capacity;}
    bool Special() const {return Edition;}
    int FreeSeat() const;
    int Riders() const;
    int Aboard() const {return Riders()+PracticeSkins.Num();}
    void FillPracticeRover(const FString& DriverSkin,int Target);
    bool Parked(int Layout) const
    {
        return Capacity==Layout && !Aboard() && HP>0 && FMath::Abs(Pace)<30.f;
    }
    int Place(const ANightFighter* F) const;
    ANightFighter* Rider(int Index) const;
    const TCHAR* ModelName() const;
    UFUNCTION() void OnRep_Layout();
    void SetPedals(uint8 Buttons);
    void PredictPedals(uint8 Buttons,uint16 Ticket,uint16& Clock,uint16& Held);
    void QueuePedals(uint8 Buttons,uint16 Ticket,uint16 Clock,uint16 Held);
    void Dent(int Damage);
    static int ImpactDamage(double NormalSpeed,int Capacity=1);
    void DriveView(FRotator Look,FMinimalViewInfo& View);
    FTransform Seat(const ANightFighter* Who=nullptr) const;
    float Speed() const {return Pace;}
    FVector TravelVelocity() const {return FRotator(0.,Angle.Yaw+Slip,0.).Vector()*Pace+FVector(0.,0.,Fall);}
    float Turn() const {return Steering;}
    float Bounce() const {return Spring;}
    bool HasDriver() const;
    // Rider actors follow after the vehicle tick. Use the physics pose
    // for contact during a motor substep, even through a long frame.
    FVector RiderPosition(int Index) const {return SeatAt(Index,Chassis()).GetLocation();}
    bool ToggleRadio(const ANightFighter& F,int Ticket);
    bool RadioOn() const {return RadioAt>=0.f && HP>0 && HasDriver();}
    float RadioTime() const {return RadioAt;}
    bool CanUse(const ANightFighter& F) const;
    UPROPERTY(Replicated) int32 HP=MaxHP;
    UPROPERTY(Replicated) int32 Livery=0;
    UPROPERTY(Replicated) bool Edition=false;
    UPROPERTY(ReplicatedUsing=OnRep_Driver) TObjectPtr<ANightFighter> Driver;
    UPROPERTY(ReplicatedUsing=OnRep_Motor) FNightMotorFrame Motor;
    UFUNCTION() void OnRep_Radio();
    UFUNCTION() void OnRep_Motor();
    UFUNCTION() void OnRep_Driver();
    UFUNCTION(NetMulticast,Unreliable) void Crash(FVector_NetQuantize Where,bool Total);
    UFUNCTION(NetMulticast,Unreliable) void BreakThrough(FVector_NetQuantize Where);
#if !UE_BUILD_SHIPPING
    friend struct FNightMotorCourse;
    friend struct FNightRoofReview;
#endif
private:
    // Replicate the station clock once per toggle so late listeners can tune in.
    UPROPERTY(ReplicatedUsing=OnRep_Radio) float RadioAt=-1.f;
    float StationEpoch=-1.f;
#if !UE_BUILD_SHIPPING
    TOptional<int> FirstBlock;
    TOptional<float> SurfaceOverride;
    double BlockSpeed=0.;
#endif
    UPROPERTY(ReplicatedUsing=OnRep_Layout) int32 Capacity=1;
    UPROPERTY(Replicated) TArray<TObjectPtr<ANightFighter>> Passengers;
    UPROPERTY() TObjectPtr<UBoxComponent> Hull;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Paint;
    UPROPERTY(Transient) TArray<TObjectPtr<UPerformer>> PracticeCrew;
    TArray<FString> PracticeSkins;
    int PracticePanel=INDEX_NONE;
    void ShowPracticeCrew(float Dt,bool Show);
    void PracticeImpact(double Speed,int Damage,int Remaining);
#if !UE_BUILD_SHIPPING
    friend class ANightPilot;
#endif
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Handwheel;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Guard;
    UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Cushions;
    UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> SeatBacks;
    UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Wheels;
    UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Engine;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> RunningLights;
    UPROPERTY(Transient) TObjectPtr<class USpotLightComponent> Beams;
    int Lamps=-1,Crushed=0;
    float LightCheck=0;
    bool Dusk=false;
    void RoadLights(float Dt,double Distance,bool Show);
    void Crumple(double Distance);
    bool Air=false,Ready=false,DistantWheels=false,FreshSeat=false;
    struct FOrbit
    {
        double LastLook=-1.,Reach=1.,Rise=0.,Shelter=0.;
    } Orbit;
    FVector Hub=FVector::ZeroVector;
    FRotator Angle=FRotator::ZeroRotator;
    FVector Offset=FVector::ZeroVector;
    FRotator Bank=FRotator::ZeroRotator;
    FNightDriveSound DriveMix;
    float Steering=0,Pace=0,Fall=0,Spin=0,Spring=0,AtRest=0,UntilHit=0;
    float Slip=0,Grip=0;
    float Charge=1,Cool=0,Plume=0,SmokeTime=0;
    bool Burning=false,Exhausted=false;
    void Reservoir(float Dt,bool Request);
    float Touchdown=0,LandingCooldown=0;
    double BurstTime=-1.;
    // Motor.Fall is vertical velocity. The suspension transmits uphill
    // velocity before the last tire releases the crest.
    float Shocks[4]{};
    float Stowed=0,Folded[4]{};
    FNightSteeringBuffer Inputs;
    FNightSteeringHistory History;
    uint64 LastDriveFrame=0;
    FNightMotorSmoothing Correction;
    FNightRunUp RunUp;
    FNightRampPrediction RampView;
    float ApproachStep(FVector Heading,float Dt);
    float LastPedals=0;
    uint8 Pedals=0;
    void Advance(float Dt);
    bool FindExit(FVector& To,bool Forced,const ANightFighter* Who=nullptr) const;
    FTransform SeatAt(int Index) const;
    FTransform SeatAt(int Index,const FTransform& Body) const;
    int16 Ramp=0,PreviewRamp=0;
    bool Launched=false;
    FVector PreviewAt=FVector::ZeroVector;
    enum class ERoofHit {Miss,Stop,Through};
    // Compare at the same whole cm/s precision as the replicated motor.
    static bool AtRampSpeed(double SpeedCmS)
    {
        return FMath::RoundToInt(SpeedCmS)>=FMath::RoundToInt(RampKmh/.036);
    }
    void ReadRamp(FVector Direction,float Before,float Dt);
    void LaunchRamp();
    ERoofHit MeetRoof(const FHitResult& Hit,FVector Direction,FVector Next);
    bool ResolveImpact(const FHitResult& Hit,FVector Direction,float SharedSpeed=0.f);
    bool PassFighter(ANightFighter& Foot,const FHitResult& Hit,FVector Direction);
    TMap<TWeakObjectPtr<ANightFighter>,double> Bumped;
    float ImpactLock=0;
    FNightRebound Rebound;
    FTransform Chassis() const;
    void Deflect(FVector Velocity,FVector Point,FVector Normal);
    void HitGround(float Compression,FRotator Grade,FVector Corner);
    bool SampleWheels(FVector Where,double Yaw,double& Height,FRotator& Slope,float* Travel,int& Ground,double* Warp=nullptr,FVector* Peak=nullptr) const;
    void SendFrame();
    TSharedPtr<FNightBodywork,ESPMode::ThreadSafe> Panels;
    bool AwaitPanels=false;
    void Dress(double Distance);
    void SetWheelDetail(bool Distant);
    void Present(float Dt);
    void Rev(float Dt,double Range);
};
