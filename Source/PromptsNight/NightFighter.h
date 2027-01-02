#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "NightTraversal.h"
#include "NightRules.h"
#include "NightWeaponLog.h"
#include "NightRecovery.h"
#include "NightHandling.h"
#include "NightVictory.h"
#include "NightCourse.h"
#include "NightHouseRoute.h"
#include "NightChecks.h"
#include "NightFighter.generated.h"

// The first world contact or the last fighter struck by a pellet.
UENUM()
enum class ENightStrike : uint8 { Air, Dirt, Metal, Panel, Body };

// Group the contacts from one volley in a frame. Index is the pellet's
// original draw from the shot seed, independent of removal/arrival order.
USTRUCT()
struct FNightPelletMark
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize Point=FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantizeNormal Normal=FVector::UpVector;
    UPROPERTY() ENightStrike Material=ENightStrike::Air;
    UPROPERTY() uint8 Index=0;
};

enum class ECableExit : uint8 { Stop, Jump, Arrival };

namespace NightBots { struct FNotes; }
class UPerformer;
class UProceduralMeshComponent;
class ANightPilot;
class ANightSupply;
class ANightChest;
class ANightMode;
class ANightBuggy;
class ANightEvent;

// Damage is authoritative. Cumulative deltas preserve the difference between
// armour and health if several pellets or attacks arrive in one net update.
// Locations follow the victim's transform through interpolation.
USTRUCT()
struct FNightWound
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize10 Offset=FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantizeNormal Normal=FVector::UpVector;
    UPROPERTY() uint16 Blocked=0;
    UPROPERTY() uint16 Lost=0;
    UPROPERTY() uint8 Breaks=0;
    UPROPERTY() bool Direct=false;
    UPROPERTY() bool Shot=false;
};

UCLASS()
class ANightFighter : public ACharacter
{
    GENERATED_BODY()
public:
    explicit ANightFighter(const FObjectInitializer& Init);
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void Landed(const FHitResult& Hit) override;
    using ACharacter::SetBase;
    virtual void SetBase(FMovementBaseInterfaceData* Surface,const FName BoneName=NAME_None,bool Notify=true) override;
    virtual void CheckJumpInput(float DeltaTime) override;
    virtual void CalcCamera(float Delta,FMinimalViewInfo& View) override;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> SightGun;
    virtual void EndViewTarget(APlayerController* PC) override;
    void Enter(const FString& PlayerKey,const FString& Name,const FString& Costume,bool IsBot,int Seed,bool Preview=false);
    void LaunchFromSky();
    bool InFormation() const {return Staged && Drawn;}
    bool Alive() const { return Health>0 && Place==0; }
    bool Armed() const;
    bool Standing() const {return Alive() && !Downed;}
    ANightFighter* ReviveTarget() const;
    static constexpr float ReviveSeconds=5.f;
    static constexpr float CrawlSpeed=84.f;
    bool Revive(ANightFighter* Patient,uint16 Ticket=0);
    bool CanRevive(const ANightFighter* Patient) const;
    void RevivePulse(ANightFighter* Patient,uint16 Ticket,bool Confirm);
    void StopRevive();
    void CheckRevive();
    float ReviveProgress() const;
    UPROPERTY(Replicated) TObjectPtr<ANightFighter> Raising;
    UPROPERTY(Replicated) TObjectPtr<ANightFighter> Rescuer;
    UPROPERTY(Replicated) float RescueDue=-20.f;
    UPROPERTY(Replicated) uint8 RescueCount=0;
    TArray<TWeakObjectPtr<ANightFighter>,TInlineAllocator<3>> RescueTeam;
    void RefreshRescuers();
    void StopRescuers();
    float RescueContact=-20.f;
    uint16 RescueTicket=0;
    bool RescueConfirmed=false;
    UFUNCTION() void OnRep_Downed();
    static constexpr int DownPool=100,ReviveHealth=35;
    bool ReadyToFire() const;
    float FiringCone() const;
    bool ShoulderCheck(const FVector& Velocity);
    bool CheckedSlide=false;
    float LastBump=-2.f;
    FNightBloom Bloom;
    UPROPERTY(Replicated) int Guardian=0;
    UPROPERTY(Replicated) int Relic=0;
    UPROPERTY(Replicated) bool Arriving=false;
    UPROPERTY(Replicated) bool PrizeTaken=false;
    UPROPERTY(Replicated) FVector PostHome{};
    UPROPERTY(Replicated) int PostRegion=0;
    UPROPERTY(Replicated) TArray<FVector> OwlContacts;
    float OwlStill=0;
    FVector OwlAnchor{};
    int NearbyPrize() const;
    bool ReceivePrize(ANightFighter& Boss);
#if !UE_BUILD_SHIPPING
    TWeakPtr<struct FNightHunt> RelayOrder;
#endif
    TSharedPtr<struct FNightHunt> Hunt;
    FNightGun Profile(const FNightSlot& Slot) const;
    FNightGun WeaponStats() const
    {
        return Gear.IsValidIndex(Gun)?Profile(Gear[Gun]):NightRules::Gun(Gun);
    }
    bool HasGlass() const;
    float GlassProgress() const {return LocalZoom>0.f && HasGlass()?LocalZoom:0.f;}
    float ScopeProgress() const {return Gun==NightRules::Sniper?GlassProgress():0.f;}
    bool ThroughGlass() const {return GlassProgress()>NightHandling::ScopeThreshold;}
    FVector GlassEye() const;
    double BarrelReach() const;
    FVector ShoulderCamera(FRotator R,float Ads) const;
    struct FShotLine
    {
        FVector Eye,Start,Axis;
        bool Blocked=false;
    };
    FShotLine ShotLine(FRotator Look) const;
#if !UE_BUILD_SHIPPING
    FShotLine TestLaunch{};
    double TestLaunchAt=-1.;
#endif
    bool Scoped() const {return ScopeProgress()>NightHandling::ScopeThreshold;}
    double OpticGain() const
    {
        if(!Gear.IsValidIndex(Gun) || LocalZoom<=0.f || UsingTool())return 1.;
        return NightHandling::OpticGain(NightRules::Gun(Gun,Gear[Gun].Variant),WeaponStats(),CameraFov);
    }
    float Speed() const;
    UNightMovement* Travel() const {return CastChecked<UNightMovement>(GetCharacterMovement());}
    uint16 Pace() const {return GetLocalRole()==ROLE_SimulatedProxy?TravelHint:Travel()->Hint();}
    float StaminaBars() const
    {
        return GetLocalRole()==ROLE_SimulatedProxy?float(TravelHint&127)/40.f:
            FMath::Clamp(Travel()->Motion.Energy/NightRules::StaminaBar,0.f,float(NightRules::StaminaBars));
    }
    int Stamina() const {return FMath::Clamp(FMath::RoundToInt(StaminaBars()*100.f/NightRules::StaminaBars),0,100);}
    bool Dashing() const {return GetLocalRole()!=ROLE_SimulatedProxy && Travel()->Motion.Dashing();}
    bool DashJumping() const {return GetLocalRole()!=ROLE_SimulatedProxy && Travel()->Motion.DashJumped;}
    bool InDashJumpWindow() const {return GetLocalRole()!=ROLE_SimulatedProxy && Travel()->Motion.InDashJumpWindow();}
    bool Winded() const {return (Pace()&128)!=0;}
    bool Bursting() const {return (Pace()&256)!=0;}
    float SlideProgress() const {int Code=Pace()>>9;return Code>0 && Code<64?(Code-1)/62.f:-1.f;}
    float PullProgress() const {int Code=Pace()>>9;return Code>=64?(Code-64)/63.f:-1.f;}
    float PullPose() const {return Catch.Phase>=0.f?Catch.Phase:PullProgress();}
    bool Passenger() const;
    bool Zipline() const {return Cable!=nullptr;}
    void StartCable(ANightEvent& Line,bool FromTop);
    bool CatchCable(const FVector& Previous);
    bool WantsCable=false;
    int32 CableMark() const;
    FVector CableVelocity() const;
    void JumpFromCable(int32 Mark);
    void EndCable(ECableExit Exit=ECableExit::Stop);
    void SlideCable(float Dt);
    UFUNCTION() void OnRep_Cable();
    UPROPERTY(ReplicatedUsing=OnRep_Cable) TObjectPtr<ANightEvent> Cable;
    UPROPERTY(Replicated) float CableTime=-1;
    UPROPERTY(Replicated) bool FromHigh=false;
    float CableT=-1;
    double SpringCredit=0.;
    // The server scores the first landing. Other players can see the safe fall.
    UPROPERTY(ReplicatedUsing=OnRep_CableJump) bool CableJump=false;
    UFUNCTION() void OnRep_CableJump();
    void ProtectLanding();
    bool CanUseGun() const {return !HandsBusy() || Passenger();}
    void WeaponClock();
    bool HandsBusy() const {return Downed || Helping || PullProgress()>=0 || Ride!=nullptr || Zipline();}
    UPROPERTY(ReplicatedUsing=OnRep_Ride) TObjectPtr<ANightBuggy> Ride;
    UPROPERTY(Replicated) uint16 DriveTicket=0;
    UPROPERTY(Replicated) uint16 SeatHeading=0;
    UFUNCTION() void OnRep_Ride();
    TWeakObjectPtr<ANightBuggy> SeatTick;
    UFUNCTION(Client,Reliable) void ClientExitMotor(FVector_NetQuantize10 Where);
    bool CanBurst() const;
    float Now() const;
    float ReloadPhase() const;
    float SwapPhase() const;
    float HealPhase() const;
    float DownTime() const;
    FVector AimOrigin() const;
    ANightFighter* SightTarget(FVector Eye,FVector Axis,int& RangeMetres,bool& Blocked) const;
    FRotator Sight() const;
    double FollowSlide(FRotator Look,float Dt,bool Manual);
    FVector CameraPoint(FRotator R,float Ads) const;
    float WearerFov(FVector Eye,FRotator Look,float Wide,float Scene) const;
    bool HidesWearer(FVector Eye,FRotator Look) const;
    bool ClipsWearer(FVector Eye,FRotator Look) const;
    void SetControls(bool Aim,bool Sprint,bool Walk,bool CrouchKey);
    void Trigger(bool Down);
    void SelectTool(bool Equip);
    void Swing();
    float SwingPhase() const;
    bool HoldingSupply() const {return HeldStack!=INDEX_NONE;}
    bool UsingTool() const {return Mallet || HoldingSupply() || SwingPhase()>=0;}
    int ActiveRow() const;
    void SelectSupply(int Stack);
    void UseHeld(int Expected,int Receipt,const FRotator& Aim,bool Aimed);
    UPROPERTY(Replicated) float CastAt=-20.f;
    UPROPERTY(Replicated) int32 CastKind=INDEX_NONE;
    int ToolTarget() const;
    UFUNCTION(NetMulticast,Unreliable)
    void ToolContact(FVector_NetQuantize Spot,FVector_NetQuantizeNormal Face,bool Player,bool Breakable);
    void Reload();
    void Heal(ANightSupply* Ground=nullptr);
    static constexpr int PerStack=2, NectarLimit=2*PerStack, NectarGain=55, ShellGain=50;
    // QuickToken returns INDEX_NONE, a bottle (0), a shell (1), or a fruit receipt (>=16).
    static constexpr int ShellToken=1;
    // Each family can have one full stack and one overflow stack.
    static constexpr int NectarStack=0, HealthStack=2, ShieldStack=4, BounceStack=6, ShellStack=7, StackCount=9;
    static bool IsShell(int Stack){return Stack>=ShellStack && Stack<StackCount;}
    // Stack ids remain stable when a row is moved.
    static constexpr int ShellLimit=2*PerStack;
    int FruitToken(int Stack,int Offset) const;
    int FruitCount(bool Blue) const;
    int StackSize(int Stack) const;
    void Cycle(int Slot,bool RedirectDraw=false);
    void CycleKey(int Key,bool RedirectDraw=false);
    void MoveWeapon(int Request);
    void SwapRows(int From,int To,int ExpectedFrom,int ExpectedTo);
    int ModelAt(int Row) const;
    const FNightSlot* AtKey(int Key) const;
    const FNightSlot* FindWeapon(int Kind,int Model) const;
    int FreeKey() const;
    // Nonzero for a supply row. Positive counts are bottles or shells, negative are fruit of a single effect.
    int SupplyAt(int Row) const;
    int StackAt(int Row) const;
    void SyncStacks();
    int QuickToken(int Row=INDEX_NONE) const;
    void UseSupply(int Row=INDEX_NONE);
    UPROPERTY(Replicated) TArray<int32> StackRows;
    bool CanPack(bool Blue,bool Bounce=false) const;
    bool NeedsHold(const ANightSupply& Item) const;
    int AmmoRoom(int Kind,bool Automatic) const;
    int BoxRounds(const ANightSupply& Item,int Kind,bool Automatic) const;
    void Pickup(ANightSupply* Item);
    bool CanUseNow(int Kind) const;
    void UseNow(ANightSupply* Item);
    int DropToken(int Row) const;
    void DropHeld(int Selection,bool AmmoOnly,bool Inventory=false);
    void EatFruit(int32 Token,const FRotator* Aim=nullptr);
    void DropSupply(int32 Token);
    int SharedRounds(const ANightSupply& Item) const;
    bool DifferentModel(const ANightSupply& Item) const;
    void RequestTrade(ANightSupply* Item,bool Confirm);
    void Hurt(float Amount,ANightFighter* Source,int Reason,FVector Point=FVector::ZeroVector,
              FVector Normal=FVector::ZeroVector,bool Critical=false,int ShotModel=INDEX_NONE);
    void Release();
    void Fire();
    void PilotBot(float Dt);
    void Animate(float Dt);
    void PresentGlider(float Dt);
    void Finish(int Rank,const FString& WinnerName);
    bool Usable(int Kind) const;
    bool CanTake(const ANightSupply& Item) const;
    ANightSupply* ClosestSupply(float Range=229,bool IncludeUse=false,ANightSupply* Requested=nullptr) const;
    UFUNCTION(NetMulticast,Unreliable)
    void BroadcastLaunch(int32 Kind,uint8 Tier,uint8 Variant,FVector_NetQuantize Start,FVector_NetQuantizeNormal LaunchAxis,int32 Entropy,float Cone,uint8 Pellets);
    UFUNCTION(NetMulticast,Unreliable)
    void BroadcastPelletMarks(int32 Entropy,bool Audible,const TArray<FNightPelletMark>& Marks);
    UFUNCTION(NetMulticast,Unreliable)
    void BroadcastLanding(FVector_NetQuantize End,FVector_NetQuantizeNormal Normal,int32 Entropy,ENightStrike Contact);
    UFUNCTION(NetMulticast,Unreliable)
    void BroadcastShot(int32 Kind,uint8 Tier,uint8 Variant,FVector_NetQuantize Start,FVector_NetQuantize End,FVector_NetQuantizeNormal Normal,int32 Entropy,ENightStrike Contact);

    UPROPERTY(VisibleAnywhere) TObjectPtr<UPerformer> Body;
    FVector SailVelocity=FVector::ZeroVector;
    double GliderFold=2.;
    UPROPERTY(Replicated) FString User;
    UPROPERTY(Replicated) FString Alias;
    UPROPERTY(Replicated) FString Skin;
    UPROPERTY(Replicated) bool Bot=false;
    // Bot squads exist only on the authority. Guard posts are visible on
    // clients so they can distinguish the three caravan escorts.
    uint8 BotSquad=0;
    UPROPERTY(Replicated) uint8 GuardPost=0;
    // At most one rival per pilot. Duplicate outfits in a field never
    // qualify a second, unrelated bot for a recovery.
    UPROPERTY(Replicated) FString PursuedBy;
    UPROPERTY(Replicated) uint8 CrownRank=0;
    bool IsGuard() const {return GuardPost!=0;}
    bool SameSide(const ANightFighter& Other,const ANightState& State) const
    {
        if(this==&Other)return true;
        if(Bot || Other.Bot)return Bot && Other.Bot && BotSquad && BotSquad==Other.BotSquad;
        return State.Squad(User,Other.User);
    }
    bool WasGuard=false;
    FVector GuardSpot=FVector::ZeroVector;
    UPROPERTY(Replicated) int32 Health=100;
    UPROPERTY(Replicated) bool Helping=false;
    UPROPERTY(Replicated) bool TokenRecovered=false;
    void Investigate(FVector PlaceOfInterest,float Duration,bool Incoming=false);
    FVector AlertAt=FVector::ZeroVector;
    float AlertUntil=-20.f,FlinchUntil=-20.f;

    UPROPERTY(ReplicatedUsing=OnRep_Downed) bool Downed=false;
    TWeakObjectPtr<ANightFighter> KnockSource;
    int KnockCause=NightRules::StormElimination,KnockModel=INDEX_NONE;
    UPROPERTY(Replicated) int32 Shield=50;
    FNightRoundLine Performance;
    FNightWeaponLog WeaponLog;
    UPROPERTY(Replicated) int32 Takedowns=0;
    UPROPERTY(Replicated) int32 Gun=0;
    UPROPERTY(Replicated) bool Mallet=true;
    UPROPERTY(Replicated) float SwingAt=-20.f;
    UPROPERTY(Replicated) uint16 Stroke=0;
    UPROPERTY(Replicated) int32 Place=0;
    UPROPERTY(Replicated) int32 Tonics=0;
    UPROPERTY(Replicated) int32 Shells=0;
    // Keep the previous gun independent of the utility. Dragging a row
    // moves the selection with it. Only the item in hand is public.
    UPROPERTY(Replicated) int32 HeldStack=INDEX_NONE;
    UPROPERTY(Replicated) int32 HeldKind=INDEX_NONE;
    UPROPERTY(Replicated) TArray<int32> FruitBag;
    UPROPERTY(Replicated) bool IsAiming=false;
    UPROPERTY(Replicated) bool Sprinting=false;
    UPROPERTY(Replicated) uint16 TravelHint=100;
    UPROPERTY(Replicated) bool JumpHint=false;
    UPROPERTY(Replicated) FVector_NetQuantize10 GripAt=FVector::ZeroVector;
    UPROPERTY(Replicated) bool Walking=false;
    UPROPERTY(Replicated) bool Staged=false;
    UPROPERTY(Replicated) bool Gliding=true;
    UPROPERTY(Replicated) bool Winner=false;
    UPROPERTY(Replicated) float Pitch=0;
    UPROPERTY(Replicated) float ReloadAt=-20;
    UPROPERTY(Replicated) float SwapAt=-20;
    UPROPERTY(Replicated) float HealAt=-20;
    UPROPERTY(Replicated) float HitAt=-20;
    UPROPERTY(ReplicatedUsing=OnRep_Wound) FNightWound Wound;
    UFUNCTION() void OnRep_Wound(const FNightWound& Previous);
    void ShowWound(const FNightWound& Previous);
    TOptional<FNightWound> PendingImpact;
    float WardFlash=-20,ShatterFlash=-20,HealthFlash=-20;
    int WardEcho=0,HealthEcho=0;
    UPROPERTY(Replicated) float EndAt=-20;
    UPROPERTY(Replicated) float FinalHold=0.f;
    // Gear holds the selected model and the single reserve of each class.
    // Other models keep their magazine, hotkey and tier but no second pool.
    UPROPERTY(Replicated) TArray<FNightSlot> Gear;
    UPROPERTY(Replicated) TArray<FNightSlot> OtherModels;
    UPROPERTY(Transient) TObjectPtr<ANightPilot> Pilot;
    TWeakObjectPtr<ANightFighter> Quarry,Threat;
    float LastShot=-20;
    float LocalZoom=0,CameraFov=0,TravelFov=83,AimLens=0;
    float ReachView=0,RailView=0,SlideView=0,CableView=0;
    bool LandingDip=false;
    FNightFinishView FinishView;
    UPROPERTY(Replicated) float EndDrop=0;
    UPROPERTY(Replicated) FVector_NetQuantize EndVelocity=FVector::ZeroVector;
    float FallApplied=0;
    float FallSeconds() const;
    float FallShift(float Age) const;
    float CelebrationTime() const;
    void Celebrate();
    bool OnPodium=false;
    FVector LastMuzzle=FVector::ZeroVector;
    FRotator BotLook;
    bool Holding=false;
    int32 RoamSeed=0;
#if !UE_BUILD_SHIPPING
    void EquipRangePistol();
    bool CheckRival(ANightFighter& Shooter,int Frame);
    int RoomAttempts=0,RoomOpens=0,RoomItems=0,ReliefHits=0,ReliefClears=0;
#endif
    FString DefeatedBy;
    bool ScoreIssued=false;

private:
    void FrameSight(FMinimalViewInfo& View);
    int SightModel=INDEX_NONE;
    FVector SightPivot=FVector::ZeroVector;
    void AttachCable(ANightEvent& Line,bool Down,double Progress);
    TWeakObjectPtr<ANightEvent> LastCable;
    float CableLeftAt=-1.f,CableSeatAt=0.f;
    // Only the owning client predicts a grip. The replicated cable is
    // the receipt. If it never arrives, resume the interrupted fall.
    TWeakObjectPtr<ANightEvent> PendingCable;
    FVector BeforeGrip=FVector::ZeroVector;
    bool HadJump=false;
    TSharedPtr<NightBots::FNotes> BotNotes;
    NightBots::FNotes& RecallPlans();
#if !UE_BUILD_SHIPPING
    friend bool NightChecks::Construction(UWorld* World);
    friend struct FNightMotorCourse;
#endif
    friend struct FNightFruit;
    int32 FruitSerial=0;
    void PackFruit(int Kind);
    bool CanHandleInventory() const;
    bool PlaceDrop(int Kind,const FNightSlot* Payload);
    void SweepPickups();
    bool TryDown(ANightFighter* Source,int Reason);
    void CheckBleedOut();
    float LastBleedAt=0.f;
    void UpdateTrade();
    bool CanReachSupply(const ANightSupply& Item,float Range) const;
    FNightRecharge Recharge;
    float NextForage=0;
    void Collect(ANightSupply* Item,bool Trade,bool Automatic=false);
    void FinishPickup(ANightSupply* Item,const FString& Notice);
    void RestoreShell();
    mutable TWeakObjectPtr<ANightSupply> FocusedLoot;
    TWeakObjectPtr<ANightSupply> GroundDrink;
    void RemoveWeapon(int Kind,int Model);
    int TradeTarget=INDEX_NONE;
    TWeakObjectPtr<ANightSupply> TradeItem;
    float TradeStart=-10,NextSweep=0;
    bool TradeConfirmed=false;
    void ImpactTool();
    void FindToolPlane(struct FNightDrive& D);
    FVector ToolSpot=FVector::ZeroVector,ToolAxis=FVector::ZeroVector;
    int32 ToolStroke=-1;
    bool PendingBlow=false;
    bool BufferedPress=false;
    bool ReadyBy(float Deadline) const;
    uint16 LastStroke=0;
    float NextShot=0,FootClock=0,TurnPrev=0,AirClock=0,RetryDress=0,DriftYaw=0;
    friend class UWardrobe;
    void PoseEffects(const struct FNightDrive& D,float Dt);
    struct FLensHistory
    {
        double Now=-1.,Dt=0.;
        FVector Previous{},Latest{},Base{},Pivot{},Shown{},Start{};
        double Aim=0.,StartAim=0.,Yaw=0.,StartYaw=0.;
    };
    mutable FLensHistory Lens;
    TOptional<FVector> PreviousPoseLocation;
    void StabilizeCatch(float Dt);
    uint32 SeenCorrection=0;
    FNightCatchTrack Catch;
    float PlanIn=0,ReactAt=0,GoalAge=0,StrafeFor=0,StrafeBias=0,Stuck=0,Effort=0;
    FVector Goal=FVector::ZeroVector,Memory=FVector::ZeroVector,Direction=FVector::ZeroVector,LastSpot=FVector::ZeroVector;
    void ChooseRoom(ANightMode& Host,ANightIsland& Land,const FNightCircle& Zone,bool Evacuate);
    void FollowRoom(ANightIsland& Land,float Dt);
    FNightHouseRoute RoomTrip;
    TWeakObjectPtr<ANightChest> Seek;
    FVector DoorHeading=FVector::ZeroVector;
    float NextRoom=0,DoorWait=0,TakeUntil=0;
    int AvoidRoom=INDEX_NONE;
    bool InsideRoute=false,OutOfRounds=false;
    float BreakUntil=0;
    int Wedge=INDEX_NONE;
    FNightCourse Trail;
    bool Travelling=false;
    TWeakObjectPtr<ANightSupply> Scavenge;
    FRandomStream Strategy;
    uint32 Shots=0;
    float NextAction=0,LastZoom=0,LandAge=20,CrouchAlpha=0,CarryHeight=0;
    double SlideLook=0.;
    bool SlideManual=false;
    float Flicker=0;
    float LastCell=0,LastSlide=0,LastHeal=-1.f;
    float SkidClock=0,SkidAge=0,LastPull=-1,LastSkid=-1;
    bool WasWinded=false;
    bool WasDashing=false,WasDashJumped=false;
    uint8 LastAirJumps=0;
    int LastFullBars=NightRules::StaminaBars;
    bool Drawing=false,WasAiming=false;
    uint16 LoadedFeet=0;
    uint32 ContactSerial=0;
    void UpdateWard();
    float WardAge=0.f,SurfaceFlash=-20.f,SurfaceHeat=0.f;
    bool Glowing=false;
    FVector WardOrigin=FVector::ZeroVector;
    bool Lifting=false,Departed=false;
    bool Drawn=false;
};
