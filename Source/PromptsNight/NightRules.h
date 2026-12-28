#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "NightPanelNet.h"
#include "NightRules.generated.h"

class ANightIsland;
class ANightFighter;

UENUM()
enum class ENightPhase : uint8 { Lobby, Room, Countdown, Drop, Battle, Results };

enum class ENightScreen : uint8 { Play, Locker, Studio, Network, Room, Field, Result };
enum class ENightPopup : uint8 { None, Options, Video, Pause, Depart, Name, Help, Prompt, Choose, Production };
enum class ENightEdit : uint8 { None, Prompt, Address, Name, Friend };

USTRUCT()
struct FNightSeat
{
    GENERATED_BODY()
    UPROPERTY() FString User;
    UPROPERTY() FString Alias;
    UPROPERTY() FString Skin;
    UPROPERTY() FString SkinTitle;
    UPROPERTY() uint8 Team=0;
    UPROPERTY() bool Ready=false;
    UPROPERTY() bool Host=false;
    UPROPERTY() bool Arrived=false;
    UPROPERTY() uint8 SyncPercent=0;
};

USTRUCT()
struct FNightSlot
{
    GENERATED_BODY()
    UPROPERTY() int32 Type=0;
    UPROPERTY() int32 Loaded=0;
    UPROPERTY() int32 Spare=0;
    UPROPERTY() uint8 Tier=0;
    UPROPERTY() bool Equipped=false;
    UPROPERTY() uint8 Variant=0;
    bool Matches(int Model) const {return Equipped && Variant==Model;}
    int AfterPickup(int Incoming,int Model=0) const;
};

USTRUCT()
struct FNightMessage
{
    GENERATED_BODY()
    UPROPERTY() int32 Serial=0;
    UPROPERTY() FString Victim;
    UPROPERTY() FString From;
    UPROPERTY() int32 Cause=0;
    UPROPERTY() uint8 Variant=0;
    UPROPERTY() uint8 Tier=0;
    UPROPERTY() float Time=0;
};

// One fixed world bearing per audible burst. No enemy identifier, range
// readout or tracking after the shot. View yaw is applied by the HUD.
struct FNightBearing
{
    double Yaw=0.;
    float At=-10.f;
    float Strength=0.f;
};
struct FNightGunfire
{
    TArray<FNightBearing,TInlineAllocator<4>> Bursts;
    void Hear(FVector Offset,float Time);
};

struct FNightCircle
{
    FVector2D Center=FVector2D::ZeroVector, Next=FVector2D::ZeroVector;
    float Radius=191500,NextRadius=136000,Left=0,UntilClosed=0,Damage=0,Progress=0;
    int Stage=1;
    bool Moving=false;
    bool Contains(FVector At,float Pad=0) const
    {
        return (FVector2D(At)-Center).Size()<=Radius-Pad;
    }
};

struct FNightGun
{
    const TCHAR* Name;
    const TCHAR* Class;
    uint32 Color;
    int Magazine,Supply,Pellets;
    float Interval, Damage, Reload, Spread, Falloff, Kick, Lens;
    bool Repeating;
    const TCHAR* Trait;
    float Impact(float Zone,float Distance=0.f,bool IsBot=false) const
    {
        const float Loss=FMath::Clamp((Distance/Falloff-1.f)*.36f,0.f,.68f);
        return Damage*Zone*(1.f-Loss)*(IsBot?.79f:1.f);
    }
};

namespace NightRules
{
    constexpr int SoloSize=100, FieldSize=32, HumanSlots=8, Port=7777;
    constexpr float BoardingSeconds(bool Practice){return Practice?2.15f:8.f;}
    constexpr float Arena=167500.f, MapWidth=384000.f, DropHeight=18300.f;
    // Same world radius for the full chart, the initial tide and drowning.
    constexpr float ChartLimit=191500.f,WadeLimit=69.f;
    inline bool CanMark(FVector2D Spot){return Spot.SizeSquared()<=FMath::Square(double(ChartLimit));}
    constexpr float CrouchSpeed=134, WalkSpeed=178, AimSpeed=193, RunSpeed=385, SprintSpeed=695;
    // At full effort Shift gives 4.55 s. Regain half before bursting
    // again. Approx. 5.05 m/s over repeated cycles with acceleration.
    constexpr float Burn=22.f, Rest=1.22f, Restore=22.4f, Rejoin=50.f;
    constexpr float DistancePace=505;
    constexpr float CollectRadius=229, HealSeconds=2.05f, SwapSeconds=.49f;
    constexpr int HammerWallDamage=90;
    // Weapon IDs occupy 0–4. Keep the feed independent of pickup types.
    // 7–10 also appear in field traces recorded before vehicles could strike players.
    enum EElimination : int
    {
        HammerElimination=7,
        StormElimination,
        Departure,
        DeepWater,
        MotorElimination
    };
    static_assert(StormElimination==8 && DeepWater==10 && MotorElimination==11);
    constexpr int Pistol=0, SMG=1, Rifle=2, Shotgun=3, Sniper=4, Ammo=5, Tonic=6, Armor=7;
    // Every gun starts at Common. One duplicate buys one step.
    constexpr int MaxTier=4,Variants=3;
    constexpr float AutoRadius=115.f, TradeSeconds=.58f;
    constexpr float DistantShot=2610.f,ShotRange=60000.f,ShotLife=1.65f;
    const FNightGun& Gun(int Index,int Variant=0);
    FNightGun RankedGun(int Index,int Tier,int Variant=0);
    const TCHAR* Rarity(int Tier);
    uint32 TierColor(int Tier);
    FString WeaponIcon(int Kind,int Tier,int Model=0);
    FString ItemName(int Type,int Variant=0);
    uint32 Color(int Type);
    FString CastName(const FString& Key);
    FString ClassName(const FString& Key);
    FString Clock(float Seconds);
    float Now(const UWorld* World);
    const TCHAR* GunKey(int Index);
    FNightCircle Tide(float Time,int32 Seed);
    FString CleanIP(const FString& Address);
}

UCLASS()
class ANightState : public AGameStateBase
{
    GENERATED_BODY()
public:
    ANightState();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(Replicated) ENightPhase Phase=ENightPhase::Lobby;
    UPROPERTY(Replicated) TArray<FNightSeat> Roster;
    UPROPERTY(Replicated) TArray<FString> Lineup;
    UPROPERTY(Replicated) TArray<FNightMessage> Feed;
    UPROPERTY(Replicated) TArray<FString> PublicPool;
    UPROPERTY(Replicated) FString Match;
    UPROPERTY(Replicated) FNightWearLog Damage;
    UFUNCTION(NetMulticast,Unreliable)
    void Splinters(uint32 Round,const TArray<uint16>& Groups,FVector_NetQuantize Point,FVector_NetQuantizeNormal Normal,bool Broken);
    uint32 RoundStamp() const {return FCrc::StrCrc32(*Match);}
    UPROPERTY(Replicated) FString Champion;
    UPROPERTY(Replicated) FString ChampionName;
    UPROPERTY(Replicated) FString ChampionSkin;
    UPROPERTY(Replicated) FString HostAddress;
    UPROPERTY(Replicated) float Started=0;
    UPROPERTY(Replicated) float LaunchAt=-1.f;
    UPROPERTY(Replicated) float BattleStart=0;
    UPROPERTY(Replicated) int32 Seed=0;
    UPROPERTY(Replicated) int32 Field=0;
    UPROPERTY(Replicated) int32 Alive=0;
    UPROPERTY(Replicated) float Tempo=1.f;
    UPROPERTY(Transient) TObjectPtr<ANightIsland> Island;

    // One player on a standalone world. These settings never travel
    // over the network and never reserve a match in the locker.
    bool Practice=false;
    bool PracticeRain=false;
    FVector2D PracticeShelter=FVector2D::ZeroVector;
    bool OnIsland() const { return Phase==ENightPhase::Drop || Phase==ENightPhase::Battle || Phase==ENightPhase::Results; }
    bool InRoom() const { return Phase==ENightPhase::Room || Phase==ENightPhase::Countdown; }
    float UntilLaunch() const { return LaunchAt-float(GetServerWorldTimeSeconds()); }
    float Elapsed() const { return float(GetServerWorldTimeSeconds())-Started; }
    float BattleSeconds() const { return FMath::Max(0.f,(float(GetServerWorldTimeSeconds())-BattleStart)*Tempo); }
    FNightCircle Circle() const;
    ANightIsland* Prepare(bool Blocking=true);
    TSharedPtr<struct FNightSurvey> Survey;
    TSharedPtr<struct FStreamableHandle> Environment;
    FNightSeat* FindSeat(const FString& User);
    bool Squad(const FString& A,const FString& B) const
    {
        if(A.IsEmpty() || B.IsEmpty())return false;
        if(A==B)return true;
        uint8 Left=0,Right=0;
        for(const FNightSeat& Seat:Roster)
        {
            if(Seat.User==A)Left=Seat.Team;
            if(Seat.User==B)Right=Seat.Team;
        }
        return Left>0 && Left==Right;
    }
    ANightFighter* ChampionPawn() const;
    int ReadyCount() const;
    bool BuildThisFrame(bool Character);
#if !UE_BUILD_SHIPPING
    bool TestingRooms() const;
    int SelectLoft(const ANightIsland& Land) const;
    void ExerciseRooms();
    FString TrialRoom;
    TWeakObjectPtr<class ANightChest> TrialChest;
    int32 TrialSocket=INDEX_NONE,TrialWall=INDEX_NONE,TrialStep=0,TrialReport=0;
    double TrialTick=0.;
#endif
private:
    uint64 StartedFrame=MAX_uint64;
    int CostumesThisFrame=0,StockThisFrame=0;
};
