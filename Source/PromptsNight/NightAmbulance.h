#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightAmbulance.generated.h"

struct FNightFormation;
class ANightMode;
class ANightFighter;
class ANightIsland;
class ANightPilot;
class UProceduralMeshComponent;

// A parked medical station. Only the channel owner, patient and timestamps
// need to cross the network. Each client draws its own beacon and timer.
UCLASS()
class ANightAmbulance : public AActor
{
    GENERATED_BODY()
public:
    ANightAmbulance();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    static constexpr float HoldTime=10.f,Recharge=60.f;
    static bool ParkNext(ANightMode& Mode,const ANightIsland& Island,FNightFormation& Plan);
    static ANightAmbulance* Nearby(const ANightFighter& F);
    static ANightFighter* PatientFor(const ANightFighter& F);
    bool Reachable(const ANightFighter& F) const;
    bool Start(ANightFighter& F,uint16 Ticket);
    void Stop(bool Success);
    void Pulse(ANightFighter& F,uint16 Ticket,bool Commit);
    float Wait() const;
    static float Charge(float SecondsLeft){return FMath::Clamp(1.f-SecondsLeft/Recharge,0.f,1.f);}
    float Progress() const;
    bool Active() const {return Since>=0;}
    UPROPERTY(Replicated) TObjectPtr<ANightFighter> Medic;
    UPROPERTY(Replicated) TObjectPtr<ANightFighter> Patient;
    UPROPERTY(Replicated) float Since=-1;
    UPROPERTY(Replicated) float Available=0;
    uint16 Serial=0;
private:
    void Build();
    void UpdateLights(float Time);
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Pillar;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Flare;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Lamps;
    bool Confirmed=false,Called=false;
    float Contact=-1,LastAlarm=-60;
};
