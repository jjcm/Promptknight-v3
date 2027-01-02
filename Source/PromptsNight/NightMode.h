#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "NightBoarding.h"
#include "NightRules.h"
#include "NightMode.generated.h"

struct FNightSlot;
class ANightState;
class ANightFighter;
class ANightPilot;
class ANightIsland;
class ANightSupply;
class ANightChest;
class ANightBuggy;
class ANightAmbulance;
class ANightEvent;
struct FNightBallistics;
struct FNightWildlife;
struct FNightFormation;

UCLASS()
class ANightMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ANightMode();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void Logout(AController* Exiting) override;
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
    virtual void PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& UniqueId,FString& ErrorMessage) override;
    void Enroll(ANightPilot* Pilot,const FString& User,const FString& Alias,const FString& Skin,const FString& SkinLabel,bool Keeps);
    void Synced(ANightPilot* Pilot,const FString& Key);
    void Ready(ANightPilot* Pilot,bool Ready);
    void Start(ANightPilot* Pilot,bool Training=false);
    bool Visit(ANightPilot* Pilot,int Destination);
    void Weather(ANightPilot* Pilot,bool Rain);
    bool Leave(ANightPilot* Pilot); // True when the fighter stays on the island.
    bool CanOffer(const ANightPilot& Pilot) const;
    bool Substitute(ANightPilot& Pilot,const FString& Seat);
    bool Retire(ANightPilot* Pilot,const FString& Ticket);
    bool ReturnPlayer(ANightFighter& Patient,ANightFighter& Medic,FVector At,FRotator Face);
    void Death(ANightFighter* Victim,ANightFighter* Attacker,int Cause,int ShotModel=INDEX_NONE);
    void AdvanceRounds(double Time);
    TSharedPtr<FNightWildlife> Wildlife;
    int InFlight()const;
#if !UE_BUILD_SHIPPING
    ANightSupply* TestParcel(FVector At,int Kind){return Supply(At,Kind);}
#endif
    void ClearIsland();
    void Drop();
    void BroadcastSignal(ANightPilot& Source,FVector2D Point,bool Remove,bool Chosen,double Above=0.);
    void SetDrop(ANightPilot& Source,FVector2D Point,bool Reset);
    void End();
    void ResetField();
    TSharedPtr<struct FNightHunt> Encounters;
    void AdvanceHunts(float Dt);
    void Roster();
    void SendPool();
    bool CanShare(const FString& Key) const;
    UPROPERTY(Transient) TObjectPtr<ANightState> Match;
    UPROPERTY(Transient) TArray<TObjectPtr<ANightPilot>> Pilots;
    UPROPERTY(Transient) TArray<TObjectPtr<ANightFighter>> Fighters;
    UPROPERTY(Transient) TArray<TObjectPtr<ANightSupply>> Items;
    UPROPERTY(Transient) TArray<TObjectPtr<ANightChest>> Chests;
    UPROPERTY(Transient) TArray<TObjectPtr<ANightBuggy>> Motors;
    // A small per-match directory of potential public objectives. A drop
    // must still become visible to be eligible for a bot's plan.
    TArray<TWeakObjectPtr<ANightEvent>> BotSignals;
    UPROPERTY(Transient) TArray<TObjectPtr<ANightAmbulance>> Ambulances;
    TWeakObjectPtr<ANightBuggy> CourseCar;
    TMap<FString,FString> Public;
    bool Online=false;
private:
    struct FVacancy
    {
        TWeakObjectPtr<ANightFighter> Body;
        uint8 Side=0,Team=0;
        float Until=0;
        bool Owned=false;
        FString Title,Rival,Recovered;
        FRotator Look=FRotator::ZeroRotator;
    };
    TMap<FString,FVacancy> Vacancies;
    bool Offer(ANightPilot& Departing,ANightFighter& Body);
    void RefreshOffers();
    void CheckOffers();
    // A match can outlive a teammate's pawn and its live lobby seat.
    TMultiMap<uint8,FNightRoundLine> DepartedRows;
    static FNightRoundLine ResultLine(const ANightFighter& Member);
    TSharedPtr<FNightBallistics> Rounds;
    void Eliminate(ANightFighter* Victim,ANightFighter* Attacker,int Cause,int ShotModel);
    int ReturnFort=1;
    friend class ANightChest;
    friend class ANightFighter;
    ANightSupply* Supply(FVector Spot,int Index,const FNightSlot* Recovered=nullptr,int Variant=0,int Tier=0);
    FVector SpreadLoot(FVector Floor,FVector Hand,const FCollisionQueryParams& Query) const;
    void Scatter(ANightFighter& Player);
    void Settle(ANightFighter* Player,int Place,const FString& By);
    bool Reviewing=false;
    float DamageIn=0,FinishIn=0,ProgressIn=0;
    TArray<float> TideDebt;
    FNightBoarding Boarding;
    TSharedPtr<FNightFormation> Formation;
    void FormUp();
    void PlanStarts(FNightFormation& Plan,ANightIsland& Land);
    void PlaceFighters(FNightFormation& Plan);
    int32 Serial=0,RivalOffset=0;
    double Heading=0.;
    FRandomStream Random;
};
