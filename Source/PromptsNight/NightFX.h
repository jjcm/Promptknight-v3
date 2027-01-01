#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NightImprints.h"
#include "NightBurst.h"
#include "NightFX.generated.h"

class UProceduralMeshComponent;
class ANightFighter;

struct FNightSpark
{
    FVector At,V;
    FLinearColor Color;
    float Width,Life,Age,Tail,Drag,Gravity;
    bool Star=false;
};

UCLASS()
class UNightFX : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    void Launch(int Gun,int Tier,int Variant,FVector From,FVector Aim,int Seed,float Cone=0.f,int Pellets=1);
    void Impact(FVector At,FVector Normal,int Seed,ENightStrike Contact,bool Pellet=false);
    void Land(FVector P);
    void Step(const AActor& Source,FVector P,FVector Heading,float Speed,const FString& Kind,int Side,float Scale,bool Accent);
    void Roll(AActor& Car,bool Right,FVector Point,FVector Axis,float Speed,bool Braking)
    {
        Imprints.Roll(Car,Right,Point,Axis,Speed,Braking);
    }
    void Slide(AActor& Rider,FVector At,FVector Travel,const FHitResult& Floor,float Strength);
    void Celebrate(FVector At);
    void SafeFall(ANightFighter& Rider);
    void Spark(FVector Point,FVector Velocity,FLinearColor Hue,float Size,float Duration,float Trail,float Drag,float Gravity);
    void Treasure(FVector Point);
    void Burst(FVector Point,FVector Normal,int Count,uint32 Color,float Spread,float Size,float Life);
    void Wreck(UProceduralMeshComponent* Shell,const TArray<TObjectPtr<UProceduralMeshComponent>>& Rims,FVector Motion);
    FNightBurst Combat;
    void Clear();
private:
    struct FPiece
    {
        TWeakObjectPtr<UProceduralMeshComponent> Part;
        FVector Velocity,Axis;
        float Spin,Radius,Life;
    };
    void Debris(float Dt);
    TArray<FPiece> Salvage;
    ShoalArt::FImprints Imprints;
    struct FSafeFall
    {
        TWeakObjectPtr<ANightFighter> Rider;
        float Age=0.f;
    };
    TArray<FSafeFall> Falls;
    TArray<FNightSpark> Sprites;
    UPROPERTY(Transient) TObjectPtr<AActor> Stage;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Glass;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> HeroRound;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> HeroLight;
    bool ReelVisible=false;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Shards;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Light;
    UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> MuzzleLamp;
    FVector FlashAt=FVector::ZeroVector;
    float FlashTime=0.f;
    FRandomStream Style{7761};
};
