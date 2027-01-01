#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightDescent.h"
#include "NightChest.generated.h"

class ANightFighter;
class ANightBuggy;
class ANightMode;
class ANightIsland;
struct FNightChestSocket;
namespace ShoalArt { struct FChestArt; }

UCLASS()
class ANightChest : public AActor
{
    GENERATED_BODY()
public:
    ANightChest();
    static constexpr double ArtWakeRange=22000.;
    virtual void Tick(float Seconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Props) const override;
    static ANightChest* SpawnRoom(ANightIsland& Land,int Id,int Seed);
    static void Place(ANightMode& Host,ANightIsland& Land,int Seed);
    static int LakeFor(int Seed);
    static ANightChest* PlaceSunken(ANightMode& Host,int Seed);
    bool Sunken() const {return Waterline>0.f;}
    static TArray<int> Choose(TConstArrayView<FNightChestSocket> Rooms,int Seed);
    static ANightChest* Nearby(const ANightFighter& Fighter);
    bool CanReach(const ANightFighter& Fighter,bool ShowGuarded=false) const;
    bool Open(ANightFighter* Fighter);
    bool Smash(ANightBuggy& Car);
    void PinLanding();
    void Settle(ANightIsland& Land);
    UFUNCTION() void BeginFall();
    FVector FootPosition() const;
    FVector LightPosition() const {return Load->GetComponentLocation()+GetActorForwardVector()*31.+FVector(0.,0.,86.);}
    bool InFlight() const {return Falling;}
#if !UE_BUILD_SHIPPING
    bool CheckDescent();
    bool DrawingCase() const {return Display.IsValid();}
#endif
    static ANightChest* Prize(AActor& Owner,const FTransform& Pose,int Seed);
    UPROPERTY(Replicated) bool Locked=false;
    bool Closed() const {return !Shattered && Opened<0;}
    bool IsLegendary() const {return Legendary;}
#if !UE_BUILD_SHIPPING
    static bool CheckFortune(ANightFighter& Hero);
#endif
    UPROPERTY(ReplicatedUsing=Refresh) float Opened=-1;
    UFUNCTION() void Refresh();
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UBoxComponent> Case;
    int Socket=INDEX_NONE,Footing=INDEX_NONE;
private:
    UPROPERTY(ReplicatedUsing=Refresh) bool Shattered=false;
    bool Spill(ANightFighter* Fighter,ANightBuggy* Car);
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Load;
    UPROPERTY(ReplicatedUsing=BeginFall) FNightDescent Descent;
    void UpdateFall(float Clock,bool Sound);
    bool Falling=false;
    TSharedPtr<ShoalArt::FChestArt> Display;
    UPROPERTY(Replicated) bool Legendary=false;
    UPROPERTY(Replicated) float Waterline=0.f;
    int Salt=0;
    bool Played=false;
};
