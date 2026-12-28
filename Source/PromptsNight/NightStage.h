#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightStage.generated.h"

class UPerformer;
class ACameraActor;

UCLASS()
class ANightStage : public AActor
{
    GENERATED_BODY()
public:
    ANightStage();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    void Lighting();
    void BuildHarbor();
    void Poster(int Style);
    UPROPERTY(Transient) TArray<TObjectPtr<UPerformer>> Ensemble;
    void Backdrop(bool Study,double Distance,double Time);
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Harbor;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Firelights[3];
    void Build();
    void Look(double Yaw,double Pitch,double Distance,FVector Target,double Fov);
    void Review(float Dt);
    void Show(bool Visible);
    void Exhibit(class ANightPilot* Pilot,float Dt);
    bool Fitting(class ANightPilot* Pilot);
    UPROPERTY(Transient) TObjectPtr<class UPoseableMeshComponent> Sample;
    UPROPERTY(Transient) TObjectPtr<UPoseableMeshComponent> Breakaway[2];
    UPROPERTY(Transient) TObjectPtr<UPerformer> Hero;
    UPROPERTY(Transient) TObjectPtr<ACameraActor> Camera;
    UPROPERTY(Transient) TObjectPtr<UPerformer> Twin;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Cyclorama;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Pedestals[4];
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Engravings[4];
    uint8 Finishes[4]={};
    void FinishDisc(int Slot,int Grade,double Clock);
    UPROPERTY(Transient) TObjectPtr<UPerformer> Guests[3];
    bool Grouped=false;
    bool LineUp(class ANightPilot* Pilot);
    // Two independent sets keep the same prop under each comparison rig.
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Plinths[6];
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Motors[2];
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Bonnets[2];
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Bars[2];
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Cushions[2];
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Backrests[2];
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Rims[2];
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Tyres[8];
    void Props(int Slot,int Task,float Seconds,int Gun,FVector Origin,FRotator Facing,bool Inspect);
    void ClearProps();
    bool Showing=true;
    bool Changing=false,Missing=false;
    int Frame=0;
    FString Output;
    FName Action="smg";
    float Angle=42.f,Phase=.17f,Sweep=0.f,Zoom=1.f,ReviewPitch=5.f,RateScale=1.f;
    FName Focus;
    int LastLens=0;
    FString LastRig;
    FName LastMotion;
    FVector Subject=FVector::ZeroVector;
    double Framing=0,ShotHeight=0;
    FString HeightRig;
    FName HeightMotion;
    int Rate=60,Frames=1,Warmup=35,Index=0;
    TArray<FString> Cast;
    bool Reviewing=false;
};
