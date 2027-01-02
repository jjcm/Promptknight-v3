#pragma once
#include "CoreMinimal.h"
#include "NightLegacy.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NightOnline.generated.h"

class ANightPilot;
class ANightState;
class UNightBook;
class FJsonObject;
class UTexture2D;
class FNightTunnel;
struct FNightWeaponLog;
enum class ENightAssetIssue : uint8;

struct FNightSkinRetry
{
    double At=0.;
    int Attempts=0;
    FString Notice;
};

// Angles remain unwrapped during a drag so even a full revolution between
// packets moves in the right direction. Use the local clock for smoothing.
struct FNightPartyTurn
{
    double From=21.,To=21.,Start=0.,Duration=.2;
    double View(double Now) const
    {
        return FMath::Lerp(From,To,FMath::Clamp((Now-Start)/Duration,0.,1.));
    }
    void Receive(double Angle,double Now)
    {
        if(Angle==To)return;
        From=View(Now);
        Duration=FMath::Clamp(Now-Start,.115,.245);
        To=Angle;
        Start=Now;
    }
};

struct FNightAccountMember
{
    FString Id,Name,Relation,Skin;
    bool Online=false,Ready=false,Invited=false;
    int Crowns=0;
    int64 InviteExpiry=0;
    double ToastUntil=0.;
    FNightPartyTurn Turn{};
    int Squad=0;
    bool Observer=false,Busy=false,Available=false,AutoSub=false;
    FString Role;
    // Viewer-specific grants for this member, never inferred from squad or seat.
    bool CanPromote=false,CanDemote=false,CanKick=false,CanMove=false;
};

struct FNightReservation
{
    FString Id,Name,Skin,Proof;
    FString Opponent;
    int Crowns=0;
    // Side retains the match-wide squad even for a solo player. Team is
    // the combat team and stays zero for singleton players and observers.
    int32 Slot=0,Team=0,Party=0,Side=0;
    bool Observer=false,AutoSub=false;
};

struct FNightJob
{
    FString Id,Title,Prompt,Stage,Message,Ownership,Digest,Portrait,Lane;
    double Progress=0;
    int32 Position=0,Seconds=0;
    FString Preview,Art,Phase;
    bool Reference=false,Imperfect=false;
    bool Active() const {return Stage==TEXT("queued") || Stage==TEXT("running") || Stage==TEXT("working");}
};

struct FNightReply
{
    int Status=0;
    TSharedPtr<FJsonObject> Data;
    bool Good() const {return Status>=200 && Status<300 && Data.IsValid();}
    FString Error() const;
};

// Lives across map travel, while the host and the guests replace their
// controllers. HTTP callbacks run on the game thread and are scoped to a login.
UCLASS()
class UNightOnline : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    void Pump(ANightPilot& Local);
    void RestartForUpdate();
    bool Updating() const {return UpdateDeadline>0.;}
    void Link(bool Browser=true);
    void SignOut();
    void PartyAction(FString Action,FString Username={},bool Ready=false,int Destination=0);
    void FriendAction(FString Action,FString Username);
    void Create(const FString& Prompt);
    void OpenStudio(const FString& Prompt={});
    void RefreshLab();
    void AppendLab(TArray<FString>& List) const;
    const FNightJob* LabItem(const FString& Key) const { return MayUseLab()?LabCatalog.Find(Key):nullptr; }
    UTexture2D* LabPortrait(const FString& Key);
    bool LabLoading() const {return LoadingLab;}
    bool LabFailed(const FString& Key) const
    {
        const auto* Retry=RetryAssets.Find(Key);
        return Retry && Retry->At>FPlatformTime::Seconds();
    }
    FString SkinNotice() const;
    void DrawSkin();
    void CancelSkin(const FString& Id);
    void Refresh();
    bool Handle(const FString& Tag);
    void Report(const FString& Match,const FString& User,const FString& Skin,int Rank,int Eliminations,bool PartyRound,const FString& Recovered=FString(),
                const FNightWeaponLog* Weapons=nullptr,int BotCount=0,const FNightWeaponLog* Bots=nullptr);
    void ReportForfeit();
    void EndSession(bool Travel);
    bool Saving() const {return Publishing || !PendingScores.IsEmpty();}
    bool Returning() const {return PendingExit;}
    FString SeatProof() const;
    bool ValidateAddress(const FString& Address) const;
    const FNightReservation* Authorize(ANightPilot& Pilot,const FString& User,const FString& Skin,const FString& Proof) const;
    const FNightAccountMember* Self() const;
    bool MayUseLab() const {return LabAllowed && SignedIn() && !Auth.IsEmpty() && !AuthExpired && !IdentityPending;}
    bool SignedIn() const {return !Account.IsEmpty();}
    bool Linked() const {return !LinkCode.IsEmpty();}
    int FriendNotices() const;
    bool CanJoinInvite() const;
    bool CanInvite() const;
    bool InParty() const {return Party.Num()>1;}
    bool PartyHost() const {return SignedIn() && Account==Leader;}
    bool Matched() const {return !MatchId.IsEmpty();}
    bool Locked() const {return Matched() || Queued || Requesting || (Self() && Self()->Ready);}
    bool LocalGame() const;
    bool CanPlay(bool StartAnyway=false) const;
    bool SkinReady() const;
    void LogInBrowser();
    int LinkRemaining() const;
    int QueueTime() const;
    const FNightJob* CurrentJob() const;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Sketch;
    FString QueueLabel() const;
    TArray<FString> WaitingTrials;
    bool IsTrial(const FString& Key) const {return OwnTrial && BlenderPick==Key;}
    bool HasSyncedSkin(const FString& Key) const;
    bool HasReservation(const FString& User) const;
    FString Account,Username,Leader,Status,LinkCode,MatchId,Progress,LastError;
    FString FriendName,FriendSearch,LastSearch,FriendOptions,PartyContact,SendingInvite,JoiningInvite;
    bool ContactInList=false;
    bool CanSplit=false,SquadsOpen=false;
    // Lobby consent expires when the service freezes this party's reservation.
    bool CanVolunteer=false,CanSetScreening=false,Screening=false,MatchScreening=false;
    bool QueueAllowed=false,CanForceStart=false,InviteAllowed=false,CanArrange=false,CanAssignSelf=false,CanSetPolicy=false,Managed=false;
    FString PendingKick,MovingMember;
    int PartyPage=0,SquadPage=0;
    FString PlayingFor;
    bool Observing() const {return PlayingFor.IsEmpty() && Seats.IsValidIndex(Slot) && Seats[Slot].Observer;}
    TArray<FNightAccountMember> Friends,Party,Invites;
    TArray<FNightReservation> Seats;
    TArray<FNightJob> Jobs;
    int FriendOffset=0,Panel=0,Slot=INDEX_NONE;
    bool StatsReady=false;
    int Games=0,Wins=0,Tags=0,QueueCount=0,FreeSeconds=0;
    bool Queued=false,Online=false,Waiting=false,Requesting=false,WorkerReady=false,CanPay=false,TestPayments=true;
    bool Submitting=false,RefreshPending=false,ReadyToHost=false,PromptAfterLink=false;
    bool IsAutomated() const {return Sandbox;}
    bool ResumingRelay() const;
    bool HostAway=false;
    bool WaitingForHost() const {return Matched() && Slot!=0 && !ReadyToHost;}
    FString TestName;
private:
    using Json=TSharedPtr<FJsonObject>;
    using Done=TFunction<void(const FNightReply&)>;
    void ExitLobby();
#if PLATFORM_LINUX
    TSharedPtr<class FNightLinuxPass> Keyring;
#endif
    void ForgetSignIn();
    FString LaunchId;
    bool LobbyExitSent=false;
    void Call(const FString& Path,const Json& Body,Done Callback);
    void Social();
    void TurnPreviews(ANightPilot& Local,double Now);
    bool SendingTurn=false;
    double NextTurn=0.,LastMotion=0.,LastTurnSent=0.;
    int32 SentTurn=0;
    uint32 TurnSequence=0;
    void ContinueUpdate(ANightPilot& Local,double Now);
    double UpdateDeadline=0.;
    void ReceiveSocial(const Json& Data);
    void Stats();
    void Accepted(const Json& User);
    void ChangeIdentity(ANightPilot& Local);
    void Reset(bool Erase);
    void Profiles();
    void PreviewJob();
    FString SketchKey,SketchPending;
    void ReadQueue(const Json& Info);
    void LabPage(const FString& Before);
    TMap<FString,FNightJob> LabCatalog,PendingCatalog;
    UPROPERTY(Transient) TMap<FString,TObjectPtr<UTexture2D>> LabPictures;
    TSet<FString> RequestingPictures;
    TMap<FString,double> PictureRetry;
    TArray<FString> RecentlySeen;
    double NextLab=0.;
    bool LoadingLab=false;
    void Download();
    void Locker();
    void Remember(const FNightJob& Item);
    FString ReadOpponent(const Json& Object);
    void Install(const FNightJob& Item);
    void Retrieve(FNightJob Item,bool Photo,bool Network=false);
    void Received(FNightJob Item,bool Photo,ENightAssetIssue Issue,bool Network,int HttpCode,int Size);
    void InstallResults(ANightPilot& Local);
    void PumpSession(ANightPilot& Local,ANightState& State);
    void NewReservation(const Json& Match);
    void CloseDepartedGuests(const Json& Match);
    void Failed(const FString& Why);
    void ClearMatch();
    void SubmitScores();
    void RestoreScores();
    void SaveScores();
    void Error(const FString& Why,bool Toast=true);
    UPROPERTY(Transient) TObjectPtr<UNightBook> Book;
    TWeakObjectPtr<ANightPilot> Pilot;
    TSharedPtr<FNightTunnel> Tunnel;
    TArray<Json> PendingScores;
    TMap<FString,FNightJob> Inventory;
    TMap<FString,int> Acquired;
    TMap<FString,FNightLegacy> Legacy;
    FString ReturningSkin;
    bool IsRematch=false;
    TSet<FString> Verified,RetiredTrials,ClearedTrials;
    TMap<FString,FNightSkinRetry> RetryAssets;
    FString Auth,LinkSecret,StagedId,StagedName,Ticket,Failure,NewJob,NewPrompt;
    TSet<FString> Downloading;
    FString ReservedSkin,PendingEquip,BlenderPick;
    bool Drawing=false,LockerSync=false,LockerReady=false,OwnTrial=false;
    bool Started=false,Sandbox=false,Probe=false,IdentityPending=false,Opening=false;
    bool Polling=false,Fetching=false,Publishing=false,LaunchIssued=false,Announcing=false,ReadySent=false;
    bool StartedRound=false,Departing=false,TravelIssued=false,InGame=false,SocialLoaded=false;
    bool LabAllowed=false,StagedLab=false;
    bool PendingExit=false,AuthExpired=false,ReturnToParty=false;
    double FlushUntil=0.;
    int LastSkinCount=-1,LastCrewCount=-1;
    int Serial=0,Snapshot=0,FormationSeconds=102;
    double LinkUntil=0.,NextAllow=0.,NextSocial=0.,NextStats=0.,NextAssets=0.,NextProbe=0.,NextSubmit=0.;
    double QueueStart=0.,MatchedAt=0.,TravelAt=0.,LastContact=0.,RetryAfter=0.;
};
