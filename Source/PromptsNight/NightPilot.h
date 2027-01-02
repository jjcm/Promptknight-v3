#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "NightRules.h"
#include "NightOuting.h"
#include "NightHandling.h"
#include "NightVideo.h"
#include "NightStream.h"
#include "NightPilot.generated.h"

class ANightStage;
class ANightFighter;
class ANightSupply;
class ANightAmbulance;
class UNightBook;
class UNightForge;
class UNightUpdate;
class UNightOnline;

USTRUCT()
struct FNightChunk
{
    GENERATED_BODY()
    uint32 TransferId=0;
    uint16 Index=0,Count=0;
    uint8 Data[NightStream::Bytes]={};

    bool NetSerialize(FArchive& Ar,UPackageMap*,bool& Success)
    {
        Ar<<TransferId<<Index<<Count;
        Success=Count>0 && Count<=NightStream::Bytes && TransferId>0;
        if(!Success){Ar.SetError();return false;}
        Ar.Serialize(Data,Count);
        Success=!Ar.IsError();
        return Success;
    }
};
template<> struct TStructOpsTypeTraits<FNightChunk> : TStructOpsTypeTraitsBase2<FNightChunk>
{
    enum {WithNetSerializer=true};
};

USTRUCT()
struct FNightFeedback
{
    GENERATED_BODY()
    uint32 TransferId=0;
    NightStream::FReport Report;
    bool NetSerialize(FArchive& Ar,UPackageMap*,bool& Success)
    {
        Ar<<TransferId<<Report.First;
        for(auto& Word:Report.Seen)
        {
            uint64 Bits=Word;
            Ar<<Bits;
            Word=Bits;
        }
        Success=TransferId>0 && !Ar.IsError();
        if(!Success)Ar.SetError();
        return Success;
    }
};
template<> struct TStructOpsTypeTraits<FNightFeedback> : TStructOpsTypeTraitsBase2<FNightFeedback>
{
    enum {WithNetSerializer=true};
};

struct FNightBeacon
{
    FVector2D Spot=FVector2D::ZeroVector;
    bool Chosen=false;
    float RaisedAt=-10.f;
    double Above=0.;
};

struct FNightParcel
{
    FString Key;
    TArray<uint8> Data;
    uint32 Id=0;
    int32 Offset=0,Total=0,Ack=0;
    double Began=0;
};
struct FNightDispatch : FNightParcel
{
    NightStream::FSender Window;
    void Clear(){*this=FNightDispatch{};}
};
struct FNightArrival : FNightParcel
{
    NightStream::FReceiver Window;
    void Clear(){*this=FNightArrival{};}
};

struct FNightUpgradeCard
{
    uint8 Kind,Model,From,Tier;
    bool Found;
    float Seconds=0.f;
    float Duration() const {return 3.f+.65f*(Tier-From);}
};

UCLASS()
class ANightPilot : public APlayerController
{
    GENERATED_BODY()
public:
    ANightPilot();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void PawnLeavingGame() override;
    virtual void PlayerTick(float Delta) override;
    virtual void GetPlayerViewPoint(FVector& Location,FRotator& Rotation) const override;
    virtual void UpdateHiddenComponents(const FVector& Location,TSet<FPrimitiveComponentId>& Hidden) override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    bool Text(TCHAR Ch);
    void Blur();
    virtual void FlushPressedKeys() override;
    void RosterChanged();
    bool CanUseMotionLab() const;
    TArray<FString> LabCast() const;
    FString LabTitle(const FString& Id) const;
    static constexpr int CatalogSize=15;
    int CatalogPage=0;
    void Menu(ENightScreen Screen);
    void Popup(ENightPopup Type);
    void Edit(ENightEdit Field);
    void Invoke(FString Tag);
    void Prompt();
    void Toast(const FString& Message,float Duration=3.4f);
    void Hurt(FVector From,float Damage);
    void Step(int By);
    void Ready();
    void Connect(bool Hosting);
    void ExitRoom();
    bool CanLeaveEarly() const;
    void RequestRetirement();
    void Watch(int Step);
    bool ScreeningOpponent() const;
    void LookAt(ANightFighter* Target);
    ANightFighter* Fighter() const;
    ANightFighter* Viewing() const;
    ANightState* StateOfPlay() const;
    void SyncRoster();
    void Handshake();
    ANightFighter* BoardingPawn() const;
    void ClearSignals();
    void Signal(FVector2D Spot,bool Remove=false,double Above=0.);
    void PingSight();
    UFUNCTION(Server,Reliable) void ServerSignal(uint32 Stamp,FVector_NetQuantize Spot,bool MapOpen,bool Remove);
    UFUNCTION(Client,Reliable) void ClientSignal(uint32 Stamp,const FString& Sender,FVector_NetQuantize Spot,bool Remove,bool Chosen);
    TMap<FString,FNightBeacon> Signals;
    FVector2D DefaultDrop=FVector2D::ZeroVector,SelectedDrop=FVector2D::ZeroVector;
    bool HasDrop=false;
    double PreviousSignal=-10.;
    uint8 SquadId=0;
    // An observer keeps their own transport and locker identity for the
    // whole match. Only the identity used for combat can change.
    bool Observer=false,AutoSub=false;
    uint8 WatchSide=0;
    FString PlayingFor;
    const FString& CombatId() const;
    FString Vacancy,VacantName;
    float VacancyUntil=0.f;
    UFUNCTION(Client,Reliable) void ClientSquadOut(const FString& Ticket);
    UFUNCTION(Client,Reliable) void ClientVacancy(const FString& Ticket,const FString& Seat,const FString& Alias,float Until);
    UFUNCTION(Server,Reliable) void ServerSubstitute(const FString& Ticket,const FString& Seat);
    UFUNCTION(Client,Reliable) void ClientSubstitute(const FString& Ticket,const FString& Seat);
    UFUNCTION(Server,Reliable) void ServerDepart(const FString& Ticket);
    UFUNCTION(Client,Reliable) void ClientDepart(const FString& Ticket,bool HandedOff);
    FNightScopeSway ScopeSway;
    void FieldControls(float Dt);
    void Focus();
    void MovePointer(FVector2D At);
    void Exercise(float Dt);
    void TestWorkshop(float Dt);
    void TestGrove(float Dt,const FString& Cast);
    void TestVisit(float Dt,int Walk);
    void TestOuting(float Dt);
    void TestSnowRun();
    void TestPassRun();
    bool ExerciseRelay(ANightState& State,float Dt);
    void TestPractice(TFunctionRef<void(const TCHAR*)> Capture);
    void TestCrossing(float Dt,const FString& Course);
    void SailTrial(float Delta);
    void FilmStage();
    bool FilmRound();
    void UpdateStage(float Dt);
    void ReportShot(ANightFighter* Source,int Kind,int Variant);
    void SetGun(int Slot);
    void Navigation(const FKey& K);
    bool IsReview() const;
    bool InBattle() const;
    // The follow camera can stay alive behind the report. Only Watch returns its sound.
    bool ReportOpen() const {return Screen==ENightScreen::Result && !ShowingBurst();}
    bool CanTravel() const;
    bool InventoryOpen() const;
    bool Playing() const;
    bool ReadyToStart() const;
    bool IsHost() const;
    FString SkinName() const;
    FString ActiveSkin() const;
    FString ActorName() const;
    FString Status() const;
    float Time() const;
    FString& InputText();
    void Scrub(float Fraction);
    bool Pointer(bool Pressed);
    bool PointerPress(bool MarkOnly=false);
    void PartyMenuAt(FVector2D Point);
    virtual EMouseCursor::Type GetMouseCursor() const override;
    void SetCursorMode(bool Free);
    void Interact();
    void UpdateTradeInput();
    void UpdateCableGrip();
    void UpdateAid();
    void ReleaseAid(bool LetGo=false);
    TWeakObjectPtr<AActor> AidSubject;
    uint16 AidTicket=0;
    float AidPressed=-20.f,AidPulse=-20.f;
    bool AidCommitted=false;
    UFUNCTION(Server,Reliable) void ServerAid(AActor* Subject,uint16 Ticket,uint8 Action);
    UFUNCTION(Server,Unreliable) void ServerAidPulse(AActor* Subject,uint16 Ticket);
    UFUNCTION(Client,Reliable) void ClientAidDone(uint16 Ticket);
    UFUNCTION(Client,Reliable) void ClientReturned(const FString& Ticket,ANightFighter* Body);
    void StopTrade(bool Release=false);
    float TradeProgress(const ANightSupply* Item) const;
    TWeakObjectPtr<ANightSupply> Trading;
    float TradePressed=-1.f;
    void Transfer(float Dt);
    bool AcceptSkin(const FString& Key,uint32 TransferId,int32 Total);
    void Receive(const FNightChunk& Bytes);
    bool InstallSkin();
    void StopReceiving();

    UFUNCTION(Server,Reliable) void ServerEnroll(const FString& Id,const FString& Name,const FString& Key,const FString& SkinLabel,bool Keeps,const FString& Proof);
    UFUNCTION(Server,Reliable) void ServerReady(bool On);
    UFUNCTION(Server,Reliable) void ServerStart();
    UFUNCTION(Server,Reliable) void ServerWarmed(const FString& Ticket);
    UFUNCTION(Server,Reliable) void ServerLeave();
    UFUNCTION(Server,Reliable) void ServerRetire(const FString& Ticket);
    UFUNCTION(Client,Reliable) void ClientRetired(const FString& Ticket,bool Accepted);
    UFUNCTION(Server,Reliable) void ServerAckResult(const FString& Ticket);
    void SendWheel(ANightFighter& Who,uint8 Buttons);
    UFUNCTION(Server,Unreliable) void ServerWheel(uint8 Buttons,uint16 Ticket,uint16 Sequence,uint16 Clock,uint16 Held);
    uint16 DriveSequence=0,ReceivedSequence=0,ReceivedTicket=0;
    uint8 LastPedals=255;
    TOptional<uint16> HornSeat;
    float HornTap=0.f;
    float PedalTimer=0,LookTime=0;
    uint16 AimSerial=0,LastSeatSerial=0,LastSeatTicket=0;
    float AimSample=0;
    void SeatLook(const FRotator& Look,bool Aim,bool Pressed=false);
    UFUNCTION(Server,Unreliable) void ServerSeatLook(uint16 Ticket,uint16 Sequence,uint16 Yaw,uint16 Pitch,bool Aim);
    UFUNCTION(Server,Reliable) void ServerSeatFire(uint16 Ticket,uint16 Sequence,uint16 Yaw,uint16 Pitch,bool Aim);
    UFUNCTION(Server,Reliable) void ServerControls(bool Aim,bool Sprint,bool Walk,bool CrouchKey);
    void ServerAttack(bool Pressed);
    uint16 FireSerial=0,AcceptedFire=0;
    bool ReceivedFire=false;
    UFUNCTION(Server,Reliable) void ServerTrigger(bool Pressed,uint16 Sequence,uint16 Yaw,uint16 Elevation,
        bool Aim,int32 Weapon,int32 Model,int32 Tier);
    UFUNCTION(Server,Reliable) void ServerUseHeld(int32 Stack,int32 Receipt,uint16 Yaw,uint16 Elevation,bool Aimed);
    bool AimingThrow() const;
    UFUNCTION(Server,Reliable) void ServerHandleSupply(ANightSupply* Item,bool Consume);
    // Until the equipped row replicates, wheel ticks start at the last
    // requested slot. Never use this cursor to authorize fire or item use.
    int WheelRow=INDEX_NONE;
    float WheelUntil=-1.f;
    int RequestedStack=INDEX_NONE;
    float RequestedUntil=-1.f;
    UFUNCTION(Server,Reliable) void ServerAction(int32 Action,int32 Value);
    UFUNCTION(Server,Reliable) void ServerTrade(ANightSupply* Item,bool Confirm);
    UFUNCTION(Server,Reliable) void ServerAsk(const FString& Key);
    UFUNCTION(Server,Reliable) void ServerReceived(const FString& Key);
    UFUNCTION(Server,Reliable) void ServerOffer(const FString& Key,uint32 TransferId,int32 Total);
    UFUNCTION(Client,Reliable) void ClientOffer(const FString& Key,uint32 TransferId,int32 Total);
    UFUNCTION(Server,Reliable) void ServerAck(uint32 TransferId,int32 Offset);
    UFUNCTION(Client,Reliable) void ClientAck(uint32 TransferId,int32 Offset);
    UFUNCTION(Server,Unreliable) void ServerPart(const FNightChunk& Bytes);
    UFUNCTION(Client,Unreliable) void ClientPart(const FNightChunk& Bytes);
    UFUNCTION(Server,Unreliable) void ServerReport(const FNightFeedback& Feedback);
    UFUNCTION(Client,Unreliable) void ClientReport(const FNightFeedback& Feedback);
    UFUNCTION(Client,Reliable) void ClientAsk(const FString& Key);
    UFUNCTION(Client,Reliable) void ClientNotice(const FString& Line);
    UFUNCTION(Client,Reliable) void ClientPickup(const FString& Line,bool Legendary);
    UFUNCTION(Client,Reliable) void ClientUpgrade(uint8 Kind,uint8 Model,uint8 From,uint8 Tier,bool Found);
    TArray<FNightUpgradeCard> Upgrades;
    UFUNCTION(Client,Reliable) void ClientDeploy(const FString& Ticket,const FString& Key,int32 Field);
    UFUNCTION(Client,Reliable) void ClientSquadWatching(const FString& Ticket);
    UFUNCTION(Client,Reliable) void ClientResult(const FString& Ticket,int32 Place,int32 Field,int32 Takedowns,const FString& Responsible,const TArray<FNightRoundLine>& Rows,int32 Seconds,const FString& Recovered);
    UFUNCTION(Client,Reliable) void ClientBlend(const FString& Key,const FString& Name);
    UFUNCTION(Client,Unreliable) void ClientHit(ANightFighter* Target,uint8 Blocked,uint8 Lost,bool Critical,bool Down,bool Broken,bool Knock);
    UFUNCTION(Client,Unreliable) void ClientHurt(FVector_NetQuantize From,float Amount);
    UFUNCTION(Client,Reliable) void ClientResetField();

    // Authority records identity and only distributes a player's selected skin.
    FString User,Display,Requested,SkinTitle,Warmed,ConfirmedTicket;
    FString RivalSkin,RecoveredSkin;
    uint8 CrownRank=0;
    int PreparedCount=0;
    float StageAge=0;
    TSet<FString> HasAssets;
    bool OwnsRequested=false,IsReady=false,HasSeat=false,ActiveRound=false;
    bool Retired=false; // Authority accepted the exit, even if UDP has yet to time out.
    TArray<FString> Ship;
    FNightDispatch Sending;
    FNightArrival Receiving;
    uint32 NextTransfer=0;

    UPROPERTY(Transient) TObjectPtr<ANightStage> Stage;
    UPROPERTY(Transient) TObjectPtr<UNightBook> Book;
    UPROPERTY(Transient) TObjectPtr<UNightForge> Forge;
    UPROPERTY(Transient) TObjectPtr<UNightUpdate> Patch;
    UPROPERTY(Transient) TObjectPtr<UNightOnline> Service;
    bool SquadWatching=false,LeavingEarly=false,HostingOnly=false;
    TWeakObjectPtr<ANightFighter> Spectating;
    ENightScreen Screen=ENightScreen::Play;
    ENightScreen BeforeProfile=ENightScreen::Play;
    int ProfilePage=0,RoomPage=0;
    ENightPopup Modal=ENightPopup::None;
    ENightEdit Editing=ENightEdit::None;
    FString Draft,JoinIP,AliasEdit,Message,Reason,MatchTicket,ReviewKey;
    FString StudioKey=TEXT("sol"),StudioClip=TEXT("run");
    int InspectGun=1;
    int StudioGun=1,StudioTier=0,StudioRoutine=0,MalletTarget=0,StudioGroup=0,StudioPage=0,StudioSource=0,StudioLens=0,LockerPage=0,LockerTab=0;
    TArray<FNightRoundLine> ReportRows;
    int32 PlayedSeconds=0;
    bool ShowReport=false;
    int Position=0,Eliminations=0,FieldSize=0,DamageNumber=0,FocusIndex=0,Palette=0;
    bool LabGlider=true;
    bool FullStage=false,Showreel=false,Zones=false,Joints=false;
    FName NearestJoint,PinnedJoint,PressedJoint;
    FVector2D JointStart=FVector2D::ZeroVector;
    bool CleanPlate=false;
    int PrintStyle=-1;
    FVector2D FramingBias=FVector2D::ZeroVector;
    bool MiniHeld=false;
    bool Frozen=false,TwoUp=false,InputMap=false,Watching=false,ControlRMB=false,PointerFree=true;
    bool SquadResults() const;
    bool ShowingBurst() const;
    int ShieldNumber=0;
    TWeakObjectPtr<ANightFighter> HitTarget;
    float BreakTime=-20,ResultTime=-20,BlendStarted=-1;
    bool KillFlag=false,KnockFlag=false,CriticalFlag=false,SelectingAll=false,MouseHold=false;
    float StudioTime=0,StudioRate=1,Orbit=25,Tilt=6,Dolly=1,Decor=0,PageAge=0;
    FNightVideo DisplayOptions;
    FNightGunfire Gunfire;
    TWeakObjectPtr<ANightFighter> Hearing;
    float ToastEnd=-10,Flash=-10,HurtTime=-10,HitTime=-10,DamageAngle=0,ShotTime=-10;
    int ShotModel=INDEX_NONE;
    float LastSpawn=-10,JoinAge=0,GripTime=0,LastBookmark=0;
    // Track the model across replicated position changes, including a
    // swap that is still in flight. Mouse hover resumes on pointer motion.
    static constexpr int HammerFocus=NightRules::Ammo*NightRules::Variants;
    int DragRow=INDEX_NONE, DragWeapon=INDEX_NONE;
    UFUNCTION(Server,Reliable) void ServerSwapRows(int32 From,int32 To,int32 ExpectedFrom,int32 ExpectedTo);
    bool BagDetails=false;
    int BagFocus=INDEX_NONE, BagHover=INDEX_NONE;
    int BagPreview(const ANightFighter& Who) const;
    bool BagKey(FKey Key);
    FVector2D LastMouse=FVector2D::ZeroVector;
    FString Drag,Hovered;
    EMouseCursor::Type RequestedCursor=EMouseCursor::None;
    FVector2D AimOffset=FVector2D::ZeroVector;
    FVector2D Mark=FVector2D::ZeroVector;
    bool HasMark=false,TravelTip=false;
    float LastPingCue=-10.f;
private:
#if PLATFORM_MAC
    TSharedPtr<struct FNightCrewActivity> CrewActivity;
#endif
    bool Greeted=false,Returning=false,MouseIsFree=true,TabMap=false;
    bool InventoryHeld=false;
    int PreviousControls=-1;
    double LaunchLook=0.;
    bool FollowDrop=false;
    float SyncIn=0;
    TMap<FString,double> Want;
    TSet<FString> SentAck;
    TMap<FString,FString> WaitingPool;
    FString LastAddress;
    FString LastPlayerKey,LastWarm,WarmingFor;
    TWeakObjectPtr<ANightFighter> Arrival;
    int WarmFrames=0;
    FNightRecoil Recoil;
    float LastTagSound=-10.f;
    bool NeedLobby=false;
    float ReturnAge=0;
    double LastClick=0;
    TSet<FKey> HeldKeys;
    float TestClock=0;
    int TestFrame=0,TestStep=0;
    FNightOuting Outing;
    float SelectIn=0,LastTrigger=-1,NextPhoto=0,PauseUntil=0;
    int SavedTake=0,ScorePhoto=0,LastCrewSize=0;
    bool SyncPhoto=false,CrewPhoto=false,EncoreClaimed=false,SubmitDraft=false;
    TWeakObjectPtr<ANightFighter> TestTarget;
    TWeakObjectPtr<ANightSupply> TestCache;
};

// Wire values used by both local input and the offscreen match driver.
namespace NightKeys
{
    enum { Take, Reload, Cycle, Restore, Mallet, Swing, ExitRide, LeaveCable, Forage, DropGun, DropAmmo,
           PackFruit, EatFruit, DropSupply, BagGun, BagAmmo, MoveGun, DrawModel, QuickUse, UseRow, ClaimPrize, CableGrip, Radio, SelectSupply };
}
