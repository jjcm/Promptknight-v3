#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightEvents.generated.h"

class ANightFighter;
struct FNightFormation;
class ANightMode;
class ANightChest;
class ANightState;
class ANightIsland;
class UBoxComponent;
class UProceduralMeshComponent;
class UNightFacade;
namespace Reef {struct FReefMesh;}

UENUM()
enum class ENightEvent : uint8
{
    Coach, Caravan, Airdrop, Station, Garage, Barrel, Bridge, Cable, Pad, Cavern, Door, Window
};

namespace NightEvents
{
    void Clear(UWorld* World);
    // Lay one 130 m sector. The island stays closed until all are in.
    bool Rails(ANightIsland& Island,int& Next);
    bool Locomotive(UWorld* World,FVector& Position,float& SpeedCm);
    FTransform TrainPose(int32 Seed,double T,int Index,float* Speed=nullptr);
    void Chart(TArray<FVector2D>& Path,TArray<FVector2D>& Stops);
    FVector CableSpot(FVector A,FVector B,double Fraction,bool Mountain);
}

UCLASS()
class ANightEvent final : public AActor
{
    GENERATED_BODY()
public:
    ANightEvent();
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void Tick(float Dt) override;
    static ANightEvent* Spawn(ANightMode& Host,ENightEvent Kind,const FTransform& Where,int Number=0,
                              FVector End=FVector::ZeroVector,float Start=0);
    static ANightEvent* Nearby(const ANightFighter& Fighter);
    static ANightEvent* Springboard(const ANightFighter& Fighter);
    bool Use(ANightFighter& Fighter);
    bool Allows(const ANightFighter& Fighter) const;
    bool MountainCable() const;
    FVector CablePoint(double Fraction) const;
    FString Verb() const;
    FString Hint() const;
    void Strike(ANightFighter* Author,int Damage,FVector Point,FVector Normal);
    bool Breakable() const;
    bool VisibleOnChart() const;
    UPROPERTY(Replicated) ENightEvent Kind=ENightEvent::Coach;
    UPROPERTY(Replicated) FVector Origin=FVector::ZeroVector;
    UPROPERTY(Replicated) FVector End=FVector::ZeroVector;
    UPROPERTY(Replicated) int32 Number=0;
    UPROPERTY(Replicated) float Start=0;
    UPROPERTY(ReplicatedUsing=Changed) int32 HP=0;
    UPROPERTY(ReplicatedUsing=Changed) float Switched=-1.f;
    UPROPERTY(ReplicatedUsing=Changed) bool Active=false;
    UPROPERTY(Replicated) TObjectPtr<ANightChest> Reward;
    UFUNCTION() void Changed();
    float TravelSpeed=0.f;
    bool Mobile() const {return Kind==ENightEvent::Caravan || Kind==ENightEvent::Coach;}
    UBoxComponent* MovingDeck() const {return Mobile() && !Solids.IsEmpty()?Solids[0].Get():nullptr;}
    bool Wrecked() const {return Breakable() && HP<=0;}
    bool LocalArt() const {return FApp::CanEverRender() && GetNetMode()!=NM_DedicatedServer;}
    FVector WorldPoint(FVector Local) const {return GetActorTransform().TransformPosition(Local);}
    UBoxComponent* Block(FVector Center,FVector Half,FQuat Turn=FQuat::Identity,USceneComponent* Parent=nullptr);
    UProceduralMeshComponent* Draw(const Reef::FReefMesh& Mesh,const TCHAR* Finish=TEXT("Enamel"),USceneComponent* Parent=nullptr);
    void Relief(Reef::FReefMesh& Mesh);
    UNightFacade* NewReliefMesh();
    void Stow(ANightMode& Host,FVector Pad,bool Attach=true);
    void Fit();
    void Coach();
    void Station();
    void Cargo(float Dt,float Clock);
    void Outpost();
    void Streets();
    void Cave();
    void SetDoor(float Dt);
    void Service(float Dt);
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Pivot;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Flag;
private:
    UPROPERTY(Transient) TArray<TObjectPtr<UBoxComponent>> Solids;
    double EffectTime=0,LastTick=-1,MotorClock=-1;
    float GuardClock=0,DoorAngle=0;
    bool Assembled=false,Arrived=false;
    friend class UNightMovement;
    UFUNCTION(NetMulticast,Unreliable) void JumpFlash();
    void Move(float Dt,float Clock);
    bool WasActive=false,Broken=false;
    void Blast(ANightFighter* Author);
    UFUNCTION(NetMulticast,Unreliable) void Shatter(FVector_NetQuantize Location,FVector_NetQuantizeNormal Normal);
};

namespace NightExcursion
{
    bool Railroad(ANightMode& Host,int& Next);
    void Caravan(ANightMode& Host,FRandomStream& Random);
    void Airdrops(ANightMode& Host,FRandomStream& Random);
    bool Towns(ANightMode& Host,FNightFormation& Plan);
    bool Bridges(ANightMode& Host,FNightFormation& Plan);
    bool Caverns(ANightMode& Host,FNightFormation& Plan);
    FVector Convoy(double Distance,FVector& Aim);
}
