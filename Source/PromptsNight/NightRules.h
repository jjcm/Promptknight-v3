#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "NightPanelNet.h"
#include "NightRules.generated.h"

class ANightIsland;
class ANightEvent;
struct FNightPanel;
class ANightFighter;

UENUM()
enum class ENightPhase : uint8 { Lobby, Room, Countdown, Drop, Battle, Results };

enum class ENightScreen : uint8 { Play, Locker, Studio, Network, Room, Field, Result, Profile };
enum class ENightPopup : uint8 { None, Options, Video, Pause, Depart, Name, Help, Prompt, Choose, Production, Catalog };
enum class ENightEdit : uint8 { None, Prompt, Address, Name, Friend, FriendSearch };

// Only the owner and the other members of their squad receive these rows.
// Send one immutable snapshot with settlement, even if pawns already left view.
USTRUCT()
struct FNightRoundLine
{
    GENERATED_BODY()
    UPROPERTY() FString Name;
    UPROPERTY() FString Skin;
    UPROPERTY() int32 Eliminations=0;
    UPROPERTY() int32 Damage=0;
    UPROPERTY() int32 Taken=0;
    UPROPERTY() int32 Shots=0;
    UPROPERTY() int32 Hits=0;
    UPROPERTY() int32 Knockdowns=0;
    UPROPERTY() int32 Revives=0;
    UPROPERTY() int32 Recalls=0;
    UPROPERTY() int32 Chests=0;

    // Resolve ties identically on every machine, even though each client
    // gets its own line first. Count both on-foot and ambulance rescues.
    int32 Rescues() const {return Revives+Recalls;}
    int64 Score() const {return int64(Damage)+100LL*Eliminations+150LL*Rescues();}
    static int MVP(TConstArrayView<FNightRoundLine> Rows);

    void Include(const FNightRoundLine& Row)
    {
        Eliminations+=Row.Eliminations;
        Damage+=Row.Damage;
        Taken+=Row.Taken;
        Shots+=Row.Shots;
        Hits+=Row.Hits;
        Knockdowns+=Row.Knockdowns;
        Revives+=Row.Revives;
        Recalls+=Row.Recalls;
        Chests+=Row.Chests;
    }
    FString Accuracy() const
    {
        return Shots?FString::Printf(TEXT("%d%%"),FMath::RoundToInt32(100.*Hits/Shots)):TEXT("—");
    }
};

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
    UPROPERTY() int Signature=0;
    // Unassigned positions preserve class-indexed bot and range fixtures.
    UPROPERTY() int32 Position=INDEX_NONE;
    int Key() const {return Position==INDEX_NONE?Type:Position;}
    bool Matches(int Model) const {return Equipped && Variant==Model;}
    int AfterPickup(int Incoming,int Model=0) const;
};

// One sealed trajectory on the results state. The cosmetic replay never
// rewinds a fighter or advances another projectile on the server.
USTRUCT()
struct FNightFinalShot
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize10 Origin=FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantize10 Hit=FVector::ZeroVector;
    UPROPERTY() float Flight=-1.f;
    UPROPERTY() int32 Seed=0;
    float SlowSeconds()const;
    FVector At(double Fraction)const;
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
    const TCHAR *Trait,*Role,*Tip;
    bool Optic=false,Rangefinder=false;
    float Impact(float Zone,float Distance=0.f,bool IsBot=false) const
    {
        // A shell delivers full energy in a room. The choke sets the start
        // of a smooth decline to 8% at three times that distance. Apply it
        // per pellet at contact, including any range upgrade on this gun.
        const float Loss=Pellets>1?.92f*FMath::SmoothStep(Falloff,3.f*Falloff,Distance)
                                  :FMath::Clamp((Distance/Falloff-1.f)*.36f,0.f,.68f);
        return Damage*Zone*(1.f-Loss)*(IsBot?.79f:1.f);
    }
};

namespace NightRules
{
    constexpr int FieldSize=100, SoloSize=FieldSize, HumanSlots=FieldSize, PartySize=4, Port=7777;
    constexpr float BoardingSeconds(bool Practice){return Practice?2.15f:8.f;}
    constexpr float Arena=167500.f, MapWidth=384000.f, DropHeight=18300.f;
    // Same world radius for the full chart, the initial tide and drowning.
    constexpr float ChartLimit=191500.f,WadeLimit=69.f;
    // The map and compass use horizontal centimetres, including during a drop.
    inline bool GroundMarker(FVector2D From,FVector2D Spot)
    {
        return (Spot-From).SizeSquared()<=5000.*5000.;
    }
    inline bool CanMark(FVector2D Spot){return Spot.SizeSquared()<=FMath::Square(double(ChartLimit));}
    constexpr float CrouchSpeed=134, WalkSpeed=178, AimSpeed=193, RunSpeed=385, SprintSpeed=695;
    // Speed up the voluntary jump clock without changing tap height (v²/2g).
    // Hold through the second 30 Hz input sample for consistent ledge clearance.
    constexpr float JumpTempo=1.20f, JumpLift=502.f*JumpTempo, JumpHold=.067f;
    constexpr float JumpPull=JumpTempo*JumpTempo;
    // Three discrete stamina bars (100 units each, 300 total). Sprint drains
    // continuously while Dash, Double Jump and Dash-Jump spend one full bar.
    constexpr int StaminaBars=3;
    constexpr float StaminaBar=100.f, StaminaMax=StaminaBar*StaminaBars;
    constexpr float Burn=22.f/1.5f, Rest=.65f, Restore=22.2f, Rejoin=50.f;
    constexpr float DashDuration=.24f, DashCooldown=.55f;
    constexpr float DashGroundSpeed=1280.f, DashGroundEndSpeed=620.f;
    constexpr float DashAirSpeed=1150.f, DashAirEndSpeed=520.f;
    constexpr float DashAirGravityScale=.15f;
    constexpr float DashJumpWindowStart=.11f;
    constexpr float DashJumpSpeed=1080.f, DashJumpLift=JumpLift*1.12f;
    constexpr float DoubleJumpLift=620.f;
    // Conservative route planning speed allows for turns and inclines.
    constexpr float DistancePace=505;
    constexpr float CollectRadius=229, HealSeconds=2.05f, SwapSeconds=.49f;
    constexpr int HammerWallDamage=90;
    // Convert the downward velocity into an equivalent drop in centimetres.
    // A glancing landing can shed energy along the slope. Running uphill
    // cannot make an ordinary hop lethal or increase a fall beyond flat land.
    inline float LandingLoss(FVector Velocity,FVector Surface,double Gravity,double SpringCredit=0.)
    {
        const double Down=FMath::Max(0.,-Velocity.Z);
        if(Down<1. || Gravity<1.)return 0.f;
        const FVector N=Surface.GetSafeNormal(SMALL_NUMBER,FVector::UpVector);
        const double Speed=FMath::Clamp(-(Velocity|N),0.,Down);
        const double Drop=FMath::Max(0.,Down*Down/(2.*Gravity)-SpringCredit);
        const double Fraction=FMath::Clamp(Speed/Down,0.,FMath::Max(0.,N.Z));
        const double Impact=Drop*(.25+.75*Fraction*Fraction);
        // Ignore the first eight metres. Above that threshold, the same
        // impact costs half of its former damage, including very long falls.
        return Impact<=800.+1.e-3?0.f:float(FMath::Min((Impact-600.)/24.,100.));
    }
    // Weapon IDs occupy 0–4. Keep the feed independent of pickup types.
    // 7–10 also appear in field traces recorded before vehicles could strike players.
    enum EElimination : int
    {
        HammerElimination=7,
        StormElimination,
        Departure,
        DeepWater,
        MotorElimination,
        BarrelElimination,
        FallElimination
    };
    static_assert(StormElimination==8 && DeepWater==10 && MotorElimination==11);
    constexpr int Pistol=0, SMG=1, Rifle=2, Shotgun=3, Sniper=4, Ammo=5, Tonic=6, Armor=7;
    // One duplicate buys one step above the higher of the two tiers.
    constexpr int MaxTier=4,Variants=3;
    constexpr float AutoRadius=115.f, TradeSeconds=.58f;
    constexpr float DistantShot=2610.f,ShotRange=60000.f,ShotLife=1.65f;
    const FNightGun& Gun(int Index,int Variant=0);
    FNightGun RankedGun(int Index,int Tier,int Variant=0);
    // Retain the seed on the lead ray. Subsequent visual IDs stay stable
    // even when a close pellet arrives before a different ray in the fan.
    inline int32 PelletSeed(int32 Seed,int32 Index)
    {
        return int32(uint32(Seed)+0x9e3779b9u*uint32(Index));
    }
    inline FVector FireRay(FRandomStream& Pattern,const FVector& Axis,float Degrees)
    {
        return Degrees>0.f?Pattern.VRandCone(Axis,FMath::DegreesToRadians(Degrees)):Axis;
    }
    constexpr int DamageStep=8;
    enum class EPart : uint8 { None, Magazine, Reload, Spread, Range, Optic, Cycle, Finder };
    struct FUpgrade
    {
        EPart Type;
        int Amount;
        const TCHAR* Name;
        FString Benefit() const;
    };
    FUpgrade Part(int Kind,int Tier,int Model=0);

    struct FBallistics
    {
        double Speed; // cm/s
        double Range;
        static constexpr double Gravity=980.;
        static constexpr double Step=1./128.;
        double Lifetime()const{return Range/Speed;}
        FVector Point(FVector Start,FVector Unit,double Time) const
        {
            return Start+Unit*(Speed*Time)-FVector(0,0,.5*Gravity*Time*Time);
        }
    };
    FBallistics Flight(int Gun,int Model);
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

USTRUCT()
struct FNightHarvest
{
    GENERATED_BODY()
    UPROPERTY() uint8 Remaining=0;
    UPROPERTY() int32 Id=INDEX_NONE;
    UPROPERTY() float Until=0;
    UPROPERTY() uint32 Round=0;
};

// Only state changes travel over the network. Negative IDs mark a
// startled flock for six seconds. Individual kills last for the round.
USTRUCT()
struct FNightBirdEvent
{
    GENERATED_BODY()
    UPROPERTY() int32 Id=0;
    UPROPERTY() float At=0.f;
};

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
    UPROPERTY(Replicated) TArray<FVector> DishSites;
    UPROPERTY(Replicated) TArray<TObjectPtr<ANightFighter>> Guardians;
    UPROPERTY(Replicated) TArray<FVector> RelicSignals;
    TWeakObjectPtr<ANightIsland> DishIsland;
    TArray<TSharedPtr<struct FNightPrizeDisplay>> PrizeDisplays;
    void ShowHunts(float Dt);
    UPROPERTY(Replicated) TArray<FString> Lineup;
    UPROPERTY(Replicated) TArray<FNightMessage> Feed;
    UPROPERTY(Replicated) FNightFinalShot FinalShot;
    float ReplayAge() const;
    UPROPERTY(Replicated) TArray<FString> PublicPool;
    UPROPERTY(Replicated) FString Match;
    UPROPERTY(Replicated) FNightWearLog Damage;
    UPROPERTY(Replicated) TArray<FNightHarvest> Harvest;
    UPROPERTY(Replicated) TArray<FNightBirdEvent> BirdEvents;
    UFUNCTION(NetMulticast,Unreliable)
    void Harvested(uint32 Round,int32 Bed);
    UFUNCTION(NetMulticast,Unreliable)
    void Splinters(uint32 Round,const TArray<uint16>& Groups,FVector_NetQuantize Point,FVector_NetQuantizeNormal Normal,bool Broken,bool Drive);
    uint32 RoundStamp() const {return FCrc::StrCrc32(*Match);}
    UPROPERTY(Replicated) FString Champion;
    UPROPERTY(Replicated) FString ChampionName;
    UPROPERTY(Replicated) FString ChampionSkin;
    UPROPERTY(Replicated) FString HostAddress;
    UPROPERTY(Replicated) float Started=0;
    void StartBoardingClock();
    virtual void OnRep_ReplicatedWorldTimeSecondsDouble() override;
    // Three recent offsets keep a single late packet out of the clock.
    double ClockOffset[3]{};
    int32 ClockSample=INDEX_NONE;
    UFUNCTION() void OnRep_LaunchAt();
    UPROPERTY(ReplicatedUsing=OnRep_LaunchAt) float LaunchAt=-1.f;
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
    TSharedPtr<struct FNightEventSurfaces> EventSurfaces;
    void QueueSite(ANightEvent& SiteActor);
    void QueueSurface(ANightEvent& SiteActor,FNightPanel&& Panel);
    void MountSurface();
    TSharedPtr<struct FStreamableHandle> Environment;
    FNightSeat* FindSeat(const FString& User);
    // Match reservations put the party captain first, independent of
    // connection order. A solo or LAN player's seat is its own drop leader.
    const FNightSeat* DropLeader(const FString& User) const
    {
        const auto* Own=Roster.FindByPredicate([&](const FNightSeat& Row){return Row.User==User;});
        if(!Own || !Own->Team)return Own;
        return Roster.FindByPredicate([&](const FNightSeat& Row){return Row.Team==Own->Team;});
    }
    bool CanChooseDrop(const FString& User) const
    {
        const auto* Captain=DropLeader(User);
        return Captain && Captain->User==User;
    }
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
