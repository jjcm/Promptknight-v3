#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightBuggy.generated.h"


class ANightFighter;
class ANightMode;
class ANightIsland;
class UPerformer;
class UBoxComponent;
class UProceduralMeshComponent;
class UAudioComponent;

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
    UPROPERTY() float Stamp=0;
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
    static ANightBuggy* Nearby(const ANightFighter& Fighter);
    enum : uint8 {Gas=1,Back=2,Left=4,Right=8,Brake=16};
    static constexpr int MaxHP=460;
    static constexpr float Limit=2260,Highway=3120;
    static float TractionAt(FVector At);
    bool Airborne() const {return Air;}
    float Traction() const {return Grip;}
    bool Board(ANightFighter& F);
    bool Leave(bool Forced=false);
    bool LeaveRider(ANightFighter& F,bool Forced=false);
    void SetLayout(int Seats);
    int Seats() const {return Capacity;}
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
    void Dent(int Damage);
    static int ImpactDamage(double NormalSpeed,int Capacity=1);
    void DriveView(FRotator Look,FMinimalViewInfo& View);
    FTransform Seat(const ANightFighter* Who=nullptr) const;
    float Speed() const {return Pace;}
    float Turn() const {return Steering;}
    float Bounce() const {return Spring;}
    bool HasDriver() const;
    bool CanUse(const ANightFighter& F) const;
    UPROPERTY(Replicated) int32 HP=MaxHP;
    UPROPERTY(Replicated) int32 Livery=0;
    UPROPERTY(ReplicatedUsing=OnRep_Driver) TObjectPtr<ANightFighter> Driver;
    UPROPERTY(ReplicatedUsing=OnRep_Motor) FNightMotorFrame Motor;
    UFUNCTION() void OnRep_Motor();
    UFUNCTION() void OnRep_Driver();
    UFUNCTION(NetMulticast,Unreliable) void Crash(FVector_NetQuantize Where,bool Total);
#if !UE_BUILD_SHIPPING
    friend struct FNightMotorCourse;
    friend struct FNightRoofReview;
#endif
private:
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
    bool Air=false,Ready=false,DistantWheels=false;
    struct FOrbit
    {
        double LastLook=-1.,Reach=1.,Rise=0.,Shelter=0.;
    } Orbit;
    FVector Hub=FVector::ZeroVector;
    FRotator Angle=FRotator::ZeroRotator;
    FVector Offset=FVector::ZeroVector;
    FRotator Bank=FRotator::ZeroRotator;
    float Steering=0,Pace=0,Fall=0,Spin=0,Spring=0,AtRest=0,UntilHit=0,Quiet=0;
    float Slip=0,Grip=0;
    float Touchdown=0,LandingCooldown=0;
    // Motor.Fall is vertical velocity. The suspension transmits uphill
    // velocity before the last tire releases the crest.
    float Shocks[4]{};
    float Stowed=0,Folded[4]{};
    float LastPedals=0;
    uint8 Pedals=0;
    void Advance(float Dt);
    bool FindExit(FVector& To,bool Forced,const ANightFighter* Who=nullptr) const;
    FTransform SeatAt(int Index) const;
    bool ResolveImpact(const FHitResult& Hit,FVector Direction,float SharedSpeed=0.f);
    float ImpactLock=0;
    bool SampleWheels(FVector Where,double Yaw,double& Height,FRotator& Slope,float* Travel,int& Ground) const;
    void SendFrame();
    void Dress();
    void SetWheelDetail(bool Distant);
    void Present(float Dt);
    void Rev(float Dt,double Range);
};
