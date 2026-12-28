#pragma once
#include "CoreMinimal.h"

class UPerformer;
class UPoseableMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USceneComponent;
enum class ENightStrike : uint8;

// Cosmetic state lives outside the replicated fighter. Particles continue
// in world space when the pawn disappears, an observer switches, or a
// different player picks up the weapon that just fell.
struct FNightBurst
{
    void Impact(UPerformer& Body,FVector Point,FVector Normal,int Buffer,int Loss,bool Broken,bool Direct);
    void Detonate(UPerformer& Body,FVector Velocity,FVector Strike);
    void Smoke(FVector Point,FVector Motion,bool Blast);
    void Eject(UWorld& World,FVector Point,FVector Axis,int Gun,int Model,int Seed);
    void Strike(FVector Point,FVector Normal,ENightStrike Contact,int Seed);
    void Prime(UPerformer& Body);
    static bool Rehearse(UPerformer& Body,UPoseableMeshComponent* Figure,float Age);
    void Shine(const USceneComponent& Gun,FVector Tip,bool Pickup);
    bool Live() const {return Active || !Casings.IsEmpty() || !Waves.IsEmpty() || !Shells.IsEmpty() || !Highlights.IsEmpty() || !Figures.IsEmpty() || !Pending.IsEmpty();}
    void Draw(UWorld* World,float Dt,UProceduralMeshComponent* Surface,UProceduralMeshComponent* Light);
    void Reset();
private:
    enum class EPart : uint8 { Drop, Glass, Fleck, Dart, Star, Pearl, Smoke, Mist };
    struct FPart
    {
        FVector Start,Speed,Spin;
        FLinearColor Hue;
        float Time,Life,Size,Drag,Gravity,Angle,Roll;
        EPart Kind;
    };
    struct FCasing
    {
        FVector At,V,Axis;
        double Angle,Spin,Radius,Half,Floor;
        float Time;
        int Bounces;
        bool Hull;
    };
    TArray<FCasing> Casings;
    struct FWave
    {
        FVector At,Axis;
        float Time,Life,Size;
        bool Blast;
        bool Fractured=false;
    };
    struct FShell
    {
        TWeakObjectPtr<UPerformer> Skin;
        FVector Center,Radius;
        float Time;
        bool Break;
    };
    struct FGlint
    {
        TWeakObjectPtr<const USceneComponent> Gun;
        FVector Tip;
        bool Pickup;
    };
    // Rank deaths that arrived together once we have all fighter ticks.
    // Visibility comes before distance. Never defer gameplay settlement.
    struct FRelease
    {
        TWeakObjectPtr<UPerformer> Body;
        FVector Core,Velocity,Strike;
        double Distance;
        bool Visible;
    };
    TArray<FRelease> Pending;
    void Release(UPerformer& Body,FVector Core,FVector Velocity,FVector Strike,bool Near);
    struct FFigure
    {
        TWeakObjectPtr<AActor> Actor;
        TWeakObjectPtr<UMaterialInstanceDynamic> Coating;
        float Age=0.f;
    };
    TArray<FFigure> Figures;
    bool Primed=false;
    static UMaterialInstanceDynamic* Freeze(UPerformer& Body,UPoseableMeshComponent* Figure,
                                           FVector Core,FVector Carry,FVector Strike);
    bool Fracture(UPerformer& Body,FVector Core,FVector Carry,FVector Strike);
    void Evolve(float Dt,bool Clear=false);
    TArray<FPart> Parts;
    TArray<FWave> Waves;
    TArray<FShell> Shells;
    TArray<FGlint> Highlights;
    FRandomStream Random{72166};
    void Emit(EPart Kind,FVector At,FVector Velocity,uint32 Hue,float Size,float Duration,float Drag,float Gravity,float Delay=0.f);
    bool Active=false;
};
