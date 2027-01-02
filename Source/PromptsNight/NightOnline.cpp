#include "NightOnline.h"
#include "Engine/Texture2D.h"
#include "NightRemote.h"
#include "NightPass.h"
#if PLATFORM_LINUX
#include "Linux/NightLinuxPass.h"
#endif
#include "NightDiagnostics.h"
#include "NightBook.h"
#include "NightForge.h"
#include "NightPilot.h"
#include "NightUpdate.h"
#include "NightRules.h"
#include "Wardrobe.h"
#include "HttpModule.h"
#include "Misc/CoreDelegates.h"
#include "Misc/NetworkVersion.h"
#include "Interfaces/IHttpResponse.h"
#include "Interfaces/IHttpRequest.h"
#include "Misc/FileHelper.h"
#include "Engine/World.h"

using namespace NightRemote;

namespace NightNetProtocol
{
    // Keep the pool and the first compatible build together. Bump both
    // when the replicated layout, simulation or world becomes incompatible.
    constexpr int32 Wire = 21;
    constexpr const TCHAR* FirstBuild = TEXT("0.9.0-island.7");
}

FString FNightReply::Error() const
{
    FString Message=UNightBook::Clean(Str(Data,TEXT("error")),140);
    if(!Message.IsEmpty())return Message;
    if(Status==429)return TEXT("Too many requests. Please wait a moment.");
    if(Status==401)return TEXT("Sign in again to reconnect your account.");
    return TEXT("Couldn't reach PromptKnight. Check your connection and try again.");
}

void UNightOnline::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    // The lobby groups clients by Wire. By default Unreal also hashes the
    // marketing version into the connection handshake, so even an art patch
    // can strand an already matched party. Use this wire's first build for
    // that field only. Engine and serializer versions still have to match.
    FNetworkVersion::SetProjectVersion(NightNetProtocol::FirstBuild);
    Collection.InitializeDependency<UNightBook>();
    Book=GetGameInstance()->GetSubsystem<UNightBook>();
    LaunchId=FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
    FCoreDelegates::OnEnginePreExit.AddUObject(this,&UNightOnline::ExitLobby);
}

void UNightOnline::ExitLobby()
{
    if(LobbyExitSent || Auth.IsEmpty() || Matched() || (!InParty() && !Queued && !Requesting))return;
    LobbyExitSent=true;
    // This code also runs when the window is closed. No delegates or
    // pending game ticks are needed. The server has a crash fallback.
    auto Request=FHttpModule::Get().CreateRequest();
    Request->SetURL(NightRemote::Endpoint(Sandbox)+TEXT("/v1/party?game=1&launch=")+LaunchId);
    Request->SetVerb(TEXT("POST"));
    Request->SetHeader(TEXT("Authorization"),TEXT("Bearer ")+Auth);
    Request->SetHeader(TEXT("Content-Type"),TEXT("application/json"));
    Request->SetContentAsString(TEXT("{\"action\":\"exit\"}"));
    Request->SetTimeout(1.25f);
    Request->ProcessRequestUntilComplete();
}

void UNightOnline::Deinitialize()
{
    FCoreDelegates::OnEnginePreExit.RemoveAll(this);
    ExitLobby();
    ++Serial;
    ClearMatch();
    Auth.Reset();
    LinkSecret.Reset();
    Super::Deinitialize();
}

void UNightOnline::Call(const FString& Path,const Json& Body,Done Callback)
{
    if(!Path.StartsWith(TEXT("/v1/")) || Path.Contains(TEXT(".."))){Callback({});return;}
    auto Request=FHttpModule::Get().CreateRequest();
    Request->SetURL(NightRemote::Endpoint(Sandbox)+Path);
    Request->SetVerb(Body?TEXT("POST"):TEXT("GET"));
    Request->SetHeader(TEXT("Accept"),TEXT("application/json"));
    if(!Auth.IsEmpty())Request->SetHeader(TEXT("Authorization"),TEXT("Bearer ")+Auth);
    // NewReservation sets MatchId only after validating the full roster.
    // Older servers ignore the hint and continue sending the complete match.
    if(Matched() && Path.StartsWith(TEXT("/v1/social?")))
        Request->SetHeader(TEXT("X-PK-Known-Match"),MatchId);
    if(Body)
    {
        Request->SetHeader(TEXT("Content-Type"),TEXT("application/json"));
        Request->SetContentAsString(Encode(Body));
    }
    Request->SetTimeout(14.f);
    Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
    const int Generation=Serial;
    auto Pending=MakeShared<Done>(MoveTemp(Callback));
    auto Finish=[this,Generation,Pending](FHttpRequestPtr Sent,FHttpResponsePtr Response,bool OK)
    {
        if(Generation!=Serial || !*Pending)return;
        Done Continuation=MoveTemp(*Pending);
        FNightReply Reply;
        if(Response)
        {
            Reply.Status=Response->GetResponseCode();
            if(OK && Response->GetContent().Num()<=2097152)Reply.Data=Decode(Response->GetContentAsString());
        }
        if(Reply.Status==401 && !Auth.IsEmpty())
        {
            ForgetSignIn();
            Auth.Reset();
            // Keep the signed-in locker intact until the active round is settled.
            AuthExpired=true;
            Online=false;
            if(Matched() && !StartedRound)Failed(TEXT("Your session expired. Sign in again."));
            return;
        }
        Continuation(Reply);
    };
    Request->OnProcessRequestComplete().BindWeakLambda(this,Finish);
    if(!Request->ProcessRequest())Finish(Request,nullptr,false);
}

bool UNightOnline::LocalGame() const
{
    auto* P=Pilot.Get();
    auto* State=P?P->StateOfPlay():nullptr;
    return P && State && P->GetNetMode()==NM_Standalone && State->Phase==ENightPhase::Lobby && !Book->Committed();
}
void UNightOnline::Error(const FString& Why,bool Toast)
{
    LastError=UNightBook::Clean(Why,150);
    if(Toast && Pilot.IsValid())Pilot->Toast(LastError,4.4f);
}

void UNightOnline::RestartForUpdate()
{
    if(Updating() || !Pilot.IsValid() || !Pilot->Patch || !Pilot->Patch->Available())return;
    if(!LocalGame() || Matched() || Departing)
    {
        Error(TEXT("Finish your match before restarting."));
        return;
    }
    // Wait for any action already in flight (including accepting an invite)
    // before deciding whether this session needs to leave a party.
    UpdateDeadline=FPlatformTime::Seconds()+30.;
}

void UNightOnline::ContinueUpdate(ANightPilot& Local,double Now)
{
    if(!LocalGame() || Matched() || Departing || !Local.Patch || !Local.Patch->Available())
    {
        UpdateDeadline=0.;
        Error(TEXT("Restart cancelled. Try again from the lobby."));
        return;
    }
    if(Now>=UpdateDeadline)
    {
        UpdateDeadline=0.;
        Error(TEXT("Couldn’t finish syncing. Check your connection and try restarting again."));
        return;
    }
    if(Saving() || Requesting || IdentityPending || !Local.Patch->MayInstall())return;
    if(InParty() || Queued || (Self() && Self()->Ready))
    {
        if(Auth.IsEmpty() || !SignedIn())
        {
            UpdateDeadline=0.;
            Error(TEXT("Couldn’t confirm leaving the party. Sign in again."));
            return;
        }
        PartyAction(TEXT("leave"));
        return;
    }
    UpdateDeadline=0.;
    Local.Book->Write();
    Local.Patch->Upgrade();
}

void UNightOnline::Pump(ANightPilot& Local)
{
    Pilot=&Local;
    ANightState* State=Local.StateOfPlay();
    if(!Book || !State)return;
    const double Now=FPlatformTime::Seconds();
    if(!Started)
    {
        Started=true;
        Sandbox=Book->Temporary || FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"));
#if !UE_BUILD_SHIPPING
        if(Sandbox && Book->Temporary && FParse::Value(FCommandLine::Get(),TEXT("NightSession="),TestName) && UWardrobe::IsKey(TestName))
        {
            // Test fixture credentials live under the isolated test user dir.
            // Keep all token values out of travel URLs, arguments and logs.
            const FString Path=FPaths::ProjectSavedDir()/TEXT("QA/Online")/(TestName+TEXT(".session"));
            FFileHelper::LoadFileToString(Auth,*Path);
            Auth.TrimStartAndEndInline();
        }
#endif
        if(!Sandbox)
        {
#if PLATFORM_LINUX
            Keyring=MakeShared<FNightLinuxPass>();
            Keyring->Restore();
#else
            Auth=NightPass::Read();
#endif
        }
        if(!Hex(Auth,64))Auth.Reset();
    }
#if PLATFORM_LINUX
    if(Keyring)
    {
        FString Token;
        bool SaveFailed=false;
        if(Keyring->Poll(Token,SaveFailed) && Auth.IsEmpty() && !SignedIn() && !Opening && !Linked() && !IdentityPending)
            Auth=MoveTemp(Token);
        if(SaveFailed && SignedIn())Error(TEXT("Signed in for this session only. Check your desktop keyring."));
    }
#endif
    if(AuthExpired && !Matched() && LocalGame())
    {
        Reset(false);
        Error(TEXT("Your session expired. Sign in again."));
    }
    if(IdentityPending && LocalGame())ChangeIdentity(Local);
    if(ReturnToParty && LocalGame() && !Matched())
    {
        ReturnToParty=false;
        Panel=0;
        Local.Menu(ENightScreen::Network);
    }
    if(!Auth.IsEmpty() && !SignedIn() && !Probe && !IdentityPending && Now>=NextProbe)
    {
        Probe=true;
        NextProbe=Now+18.;
        Call(TEXT("/v1/me"),nullptr,[this](const FNightReply& R)
        {
            Probe=false;
            if(R.Good())Accepted(R.Data);
            else Error(R.Error(),false);
        });
    }
    if(Linked() && Now>LinkUntil)
    {
        LinkCode.Reset();LinkSecret.Reset();
        Error(TEXT("The sign-in code expired. Start again to get a new one."));
    }
    if(Linked() && !Waiting && Now>=NextAllow && LocalGame())
    {
        Waiting=true;
        NextAllow=Now+1.5;
        const FString Expected=LinkCode;
        Json Poll=New();
        Poll->SetStringField(TEXT("secret"),LinkSecret);
        Call(TEXT("/v1/link/poll"),Poll,[this,Expected](const FNightReply& R)
        {
            Waiting=false;
            if(LinkCode!=Expected)return;
            if(!R.Good())
            {
                if(R.Status==404 || R.Status==410){LinkCode.Reset();LinkSecret.Reset();}
                Error(R.Error(),false);
                return;
            }
            if(Flag(R.Data,TEXT("waiting")))return;
            FString Value=Str(R.Data,TEXT("token"));
            if(!Hex(Value,64)){Error(TEXT("The game link was incomplete."));return;}
            Auth=MoveTemp(Value);
            LinkCode.Reset();
            LinkSecret.Reset();
            Accepted(Object(R.Data,TEXT("user")));
            if(!Sandbox && !IdentityPending)Auth.Reset();
#if PLATFORM_LINUX
            if(Keyring && !Auth.IsEmpty())Keyring->Remember(Auth);
#else
            if(!Sandbox && !Auth.IsEmpty() && !NightPass::Store(Auth))
            {
#if PLATFORM_WINDOWS
                Error(TEXT("Signed in for this session only. Windows Credential Manager couldn't save this login."));
#else
                Error(TEXT("Signed in for this session only."));
#endif
            }
#endif
        });
    }
    if(SignedIn() && !Auth.IsEmpty())
    {
        if(!Updating() && Now>=NextSocial && !Polling && !Requesting && !Departing)Social();
        if(InParty() && LocalGame() && !Updating() && !Matched() && !Departing && Online &&
           (Local.Screen==ENightScreen::Play || (Local.Screen==ENightScreen::Network && Panel==0)))
            TurnPreviews(Local,Now);
        if(Now>=NextStats && LocalGame() && !Publishing){Stats();Locker();}
        if(Now>=NextSubmit && !Publishing && !PendingScores.IsEmpty())SubmitScores();
        if(Now>=NextAssets && !Fetching && !Matched() && State->Phase!=ENightPhase::Countdown)Profiles();
        if(Local.Screen==ENightScreen::Studio && MayUseLab() && Now>=NextLab)RefreshLab();
        if(LocalGame() || Matched())Download();
        if(LocalGame())InstallResults(Local);
    }
    if(Matched() || !Failure.IsEmpty())PumpSession(Local,*State);
    if(Updating())ContinueUpdate(Local,Now);
}

void UNightOnline::Accepted(const Json& User)
{
    StagedLab=Flag(User,TEXT("motionLab"));
    StagedId=Str(User,TEXT("id"));
    StagedName=UNightBook::Clean(Str(User,TEXT("username")),18);
    IdentityPending=Hex(StagedId,32) && StagedName.Len()>=3;
    if(!IdentityPending){Auth.Reset();Error(TEXT("Invalid player profile."));}
}
void UNightOnline::ChangeIdentity(ANightPilot& Local)
{
    IdentityPending=false;
    if(!Book->UseAccount(StagedId,StagedName))
    {
        Auth.Reset();
        Error(TEXT("Could not open the account locker. Your previous save is unchanged."));
        return;
    }
    LabAllowed=StagedLab;
    StagedLab=false;
    Account=StagedId;
    Username=StagedName;
    LastError.Reset();
    StagedId.Reset();StagedName.Reset();
    Local.AliasEdit=Book->Alias;
    Local.LockerPage=Local.LockerTab=Local.ProfilePage=0;
    StatsReady=false;
    Local.StudioKey=Book->Selected;
    if(!Local.Forge->Busy())Local.Forge->Error.Reset();
    Local.RosterChanged();
    if(SignedIn())
    {
        RestoreScores();
        if(Book->RestoredForfeit){ReportForfeit();Book->RestoredForfeit=false;}
        Refresh();
        Local.Toast(TEXT("Signed in as ")+Username);
        if(PromptAfterLink){PromptAfterLink=false;Local.Menu(ENightScreen::Play);Local.Popup(ENightPopup::Prompt);}
    }
    else Local.Toast(TEXT("Using your guest locker."));
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp,Display,TEXT("Night account switched, authenticated %d"),int(SignedIn()));
#endif
}

void UNightOnline::ForgetSignIn()
{
    if(Sandbox)return;
#if PLATFORM_LINUX
    if(Keyring)Keyring->Forget();
#else
    NightPass::Erase();
#endif
}

void UNightOnline::Reset(bool Erase)
{
    ++Serial;
    UpdateDeadline=0.;
    if(Erase)ForgetSignIn();
    Auth.Reset();LinkSecret.Reset();LinkCode.Reset();Leader.Reset();Status.Reset();
    FriendSearch.Reset();LastSearch.Reset();FriendOptions.Reset();PartyContact.Reset();SendingInvite.Reset();JoiningInvite.Reset();
    SendingTurn=false;NextTurn=LastMotion=LastTurnSent=0.;SentTurn=0;
    FriendName.Reset();Party.Reset();Invites.Reset();Friends.Reset();Seats.Reset();
    Games=Wins=Tags=QueueCount=FreeSeconds=Panel=FriendOffset=PartyPage=SquadPage=0;
    CanSplit=SquadsOpen=false;
    CanVolunteer=CanSetScreening=Screening=MatchScreening=false;
    QueueAllowed=CanForceStart=InviteAllowed=CanArrange=CanAssignSelf=CanSetPolicy=Managed=false;
    PendingKick.Reset();MovingMember.Reset();
    StatsReady=false;
    WaitingTrials.Reset();Legacy.Reset();ReturningSkin.Reset();IsRematch=false;
    Sketch=nullptr;SketchKey.Reset();SketchPending.Reset();
    LabCatalog.Reset();PendingCatalog.Reset();LoadingLab=false;NextLab=0.;
    LabPictures.Reset();RequestingPictures.Reset();PictureRetry.Reset();RecentlySeen.Reset();
    RetiredTrials.Reset();ClearedTrials.Reset();
    Jobs.Reset();Inventory.Reset();Acquired.Reset();Verified.Reset();RetryAssets.Reset();PendingScores.Reset();
    BlenderPick.Reset();Downloading.Reset();LockerReady=LockerSync=Drawing=OwnTrial=false;
    NewJob.Reset();NewPrompt.Reset();ReservedSkin.Reset();PendingEquip.Reset();
    LabAllowed=StagedLab=false;
    Account.Reset();Username.Reset();StagedId.Reset();StagedName.Reset();
    ReturnToParty=AuthExpired=Queued=Online=Waiting=Requesting=WorkerReady=CanPay=Submitting=Probe=Opening=false;
    Polling=Fetching=Publishing=SocialLoaded=false;
    IdentityPending=true;
    ClearMatch();
}
void UNightOnline::SignOut()
{
    if(!SignedIn() || !LocalGame() || Locked() || Requesting || Publishing || !Downloading.IsEmpty() || !PendingScores.IsEmpty())
    {
        Error(TEXT("Finish syncing and leave matchmaking before signing out."));
        return;
    }
    ExitLobby();
    // End the game session independently of the browser session.
    Call(TEXT("/v1/logout"),New(),[](const FNightReply&){});
    Reset(true);
    LaunchId=FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
    LobbyExitSent=false;
}
int UNightOnline::LinkRemaining() const {return FMath::Max(0,FMath::CeilToInt32(LinkUntil-FPlatformTime::Seconds()));}
int UNightOnline::QueueTime() const {return Queued?FMath::Max(0,int(FPlatformTime::Seconds()-QueueStart)):0;}
void UNightOnline::LogInBrowser()
{
    if(Hex(LinkCode,10) && !Sandbox)FPlatformProcess::LaunchURL(*(Site+TEXT("/link#")+LinkCode),nullptr,nullptr);
}
void UNightOnline::Link(bool Browser)
{
    if(!LocalGame() || Opening || SignedIn() || IdentityPending)return;
    if(Linked()){if(Browser)LogInBrowser();return;}
#if PLATFORM_LINUX
    if(Keyring)Keyring->StopReading();
#endif
    Opening=true;
    LastError.Reset();
    Call(TEXT("/v1/link/start"),New(),[this,Browser](const FNightReply& R)
    {
        Opening=false;
        if(!R.Good()){Error(R.Error());return;}
        auto Code=Str(R.Data,TEXT("code")),Secret=Str(R.Data,TEXT("secret"));
        if(!Hex(Code,10) || !Hex(Secret,64)){Error(TEXT("Could not create a sign-in code."));return;}
        LinkCode=Code;LinkSecret=Secret;
        LinkUntil=FPlatformTime::Seconds()+FMath::Clamp(Num(R.Data,TEXT("seconds")),1.,300.);
        NextAllow=FPlatformTime::Seconds()+1.;
        if(Browser)LogInBrowser();
    });
}

void UNightOnline::Refresh()
{
    NextSocial=NextAssets=NextStats=NextSubmit=0.;
}

void UNightOnline::Stats()
{
    NextStats=FPlatformTime::Seconds()+45.;
    Call(TEXT("/v1/stats"),nullptr,[this,Owner=Account](const FNightReply& R)
    {
        if(!R.Good() || Owner!=Account)return;
        StatsReady=true;
        Games=int(Num(R.Data,TEXT("matches")));Wins=int(Num(R.Data,TEXT("wins")));Tags=int(Num(R.Data,TEXT("eliminations")));
    });
}

const FNightAccountMember* UNightOnline::Self() const
{
    return Party.FindByPredicate([this](const FNightAccountMember& Member){return Member.Id==Account;});
}
bool UNightOnline::SkinReady() const
{
    if(!Book || !Book->CanWear(Book->Selected))return false;
    if(!SignedIn())return true;
    return LockerReady && !Saving() && HasSyncedSkin(Book->Selected) &&
        (Book->Selected==BlenderPick || Acquired.FindRef(Book->Selected)>0);
}
bool UNightOnline::CanPlay(bool StartAnyway) const
{
    if(!LocalGame() || !Online || !Self() || Saving() || Auth.IsEmpty() || Matched() || Queued || Requesting || IdentityPending ||
        !Book || Book->Selected.IsEmpty() || !HasSyncedSkin(Book->Selected))return false;
    if(!SkinReady() || (StartAnyway && (!PartyHost() || !CanForceStart)))return false;
    if(PartyHost())
    {
        if(!QueueAllowed || !Party.ContainsByPredicate([](const auto& Member){return !Member.Observer;}))return false;
        for(const auto& Member:Party)
            if(Member.Busy || (Member.Id!=Account && !Member.Ready && !(StartAnyway && Member.Available)))return false;
    }
    return true;
}
void UNightOnline::TurnPreviews(ANightPilot& Local,double Now)
{
    // Keep this separate from ready/queue actions. Coalesce all mouse events
    // into one small sample and never wait for this request to start a match.
    if(SendingTurn || SquadsOpen || Now<LastTurnSent+.21 || !Book || !Self() || Self()->Observer || Self()->Skin.IsEmpty() ||
       Self()->Skin!=Book->Selected || Leader.IsEmpty())return;
    const int OwnSquad=Self()->Squad;
    if(!Party.ContainsByPredicate([&](const auto& V){return V.Id!=Account && V.Squad==OwnSquad;}))return;
    const int32 Angle=FMath::RoundToInt((Local.Orbit-21.f)*10.f);
    if(Angle!=SentTurn)LastMotion=Now;
    else if(Now<NextTurn)return;
    SentTurn=Angle;
    SendingTurn=true;
    LastTurnSent=Now;
    NextTurn=Now+(Now-LastMotion<1.1?.21:.39);
    Json Body=New();
    Body->SetStringField(TEXT("launch"),LaunchId);
    Body->SetStringField(TEXT("leader"),Leader);
    Body->SetStringField(TEXT("skin"),Self()->Skin);
    Body->SetNumberField(TEXT("turn"),Angle);
    Body->SetNumberField(TEXT("sequence"),++TurnSequence);
    Call(TEXT("/v1/party/turn"),Body,[this,AtTable=Leader](const FNightReply& R)
    {
        SendingTurn=false;
        const double Stamp=FPlatformTime::Seconds();
        if(!R.Good())
        {
            LastTurnSent=Stamp+(R.Status==429?5.:1.);
            return;
        }
        if(!InParty() || Matched() || Leader!=AtTable)return;
        for(const auto& View:Rows(R.Data,TEXT("angles")))
        {
            const FString Id=Str(View,TEXT("id"));
            if(Id==Account)continue;
            auto* Member=Party.FindByPredicate([&](const auto& M){return M.Id==Id;});
            if(!Member)continue;
            const double Goal=21.+.1*FMath::Clamp(Num(View,TEXT("turn")),-3600000.,3600000.);
            if(!FMath::IsNearlyEqual(Goal,Member->Turn.To))LastMotion=Stamp;
            Member->Turn.Receive(Goal,Stamp);
        }
    });
}

void UNightOnline::Social()
{
    const int Sequence=++Snapshot;
    Polling=true;
    const double Now=FPlatformTime::Seconds();
    const bool Fast=Queued || Matched() || (InParty() && LocalGame()) || (Self() && Self()->Ready) ||
        (LocalGame() && Pilot.IsValid() && Pilot->Screen==ENightScreen::Network && Panel==1);
    NextSocial=Now+(Fast?1.:LocalGame()?3.8:12.);
    FString Path=TEXT("/v1/social?game=1&history=1&launch=")+LaunchId;
    if(auto* Local=Pilot.Get())
    {
        auto* State=Local->StateOfPlay();
        if(State && State->OnIsland() && Local->IsHost())
        {
            const auto* Phase=State->Phase==ENightPhase::Drop?TEXT("drop"):
                State->Phase==ENightPhase::Battle?TEXT("battle"):TEXT("results");
            const auto* Mode=Matched()?TEXT("party"):State->Practice?TEXT("practice"):
                Local->GetNetMode()==NM_Standalone?TEXT("solo"):TEXT("lan");
            Path+=FString::Printf(TEXT("&phase=%s&mode=%s&field=%d&alive=%d&elapsed=%d"),Phase,Mode,
                int(State->Field),int(State->Alive),FMath::Max(0,int(State->Elapsed())));
        }
        else if(!Matched())
        {
            Path+=FString::Printf(TEXT("&phase=menu&wire=%d"),NightNetProtocol::Wire);
            // A current lobby seat can travel without having clicked Ready.
            // A local match, a pending save or a stale preview cannot.
            if(LocalGame() && !IdentityPending && !Updating() && SkinReady() && Self() && Self()->Skin==Book->Selected)
                Path+=TEXT("&available=1");
        }
    }
    Call(Path,nullptr,[this,Sequence,Expected=MatchId](const FNightReply& R)
    {
        Polling=false;
        if(Sequence!=Snapshot)return;
        if(R.Good())
        {
            ReceiveSocial(R.Data);
            // Only an authenticated in-game poll for this reservation may
            // end recovery early. A slow HTTP reply or an empty web snapshot
            // must not tear down an active match.
            if(StartedRound && Matched() && Expected==MatchId && !Departing &&
               (ResumingRelay() || HostAway) && Str(Object(R.Data,TEXT("user")),TEXT("id"))==Account &&
               !Object(R.Data,TEXT("match")))
            {
                NightDiagnostics::Event("relay reservation ended (slot, host missing)",Slot,int(HostAway));
                Failed(HostAway?TEXT("The host disconnected and couldn’t rejoin."):TEXT("The match has ended."));
            }
        }
        else
        {
            if(Online || Matched())NightDiagnostics::Event("social poll failed (HTTP, matched)",R.Status,int(Matched()));
            Online=false;
            Error(R.Error(),false);
            NextSocial=FPlatformTime::Seconds()+5.;
        }
    });
}
void UNightOnline::ReceiveSocial(const Json& Data)
{
    if(!SignedIn() || Str(Object(Data,TEXT("user")),TEXT("id"))!=Account)return;
    const auto List=[&](const TCHAR* Key)
    {
        TArray<FNightAccountMember> Out;
        for(const auto& V:Rows(Data,Key))
        {
            const FString Id=Str(V,TEXT("id"));
            if(!Hex(Id,32))continue;
            auto& Entry=Out.AddDefaulted_GetRef();
            Entry.Id=Id;
            Entry.Name=UNightBook::Clean(Str(V,TEXT("username")),18);
            Entry.Relation=Str(V,TEXT("relation"));
            Entry.Ready=Flag(V,TEXT("ready"));
            Entry.Squad=int(Num(V,TEXT("squad")));
            Entry.Observer=Flag(V,TEXT("observer"));
            Entry.AutoSub=Flag(V,TEXT("autoSub"));
            Entry.Busy=Flag(V,TEXT("inMatch"));
            Entry.Available=Flag(V,TEXT("available"));
            Entry.Role=Str(V,TEXT("role"));
            Entry.CanPromote=Flag(V,TEXT("canPromote"));
            Entry.CanDemote=Flag(V,TEXT("canDemote"));
            Entry.CanMove=Flag(V,TEXT("canMove"));
            Entry.CanKick=Flag(V,TEXT("canKick"));
            Entry.Crowns=int(FMath::Clamp(Num(V,TEXT("crowns")),0.,1.e9));
            Entry.Online=Flag(V,TEXT("online"));
            Entry.Invited=Flag(V,TEXT("invited"));
            Entry.InviteExpiry=int64(Num(V,TEXT("expires")));
            Entry.Skin=Str(V,TEXT("skin"));
            if(FCString::Strcmp(Key,TEXT("party"))==0 && Entry.Id!=Account && !Entry.Skin.IsEmpty())
            {
                if(!UNightBook::IsTrialKey(Entry.Skin)){Entry.Skin.Reset();continue;}
                if(const auto* Old=Party.FindByPredicate([&](const auto& M){return M.Id==Id && M.Skin==Entry.Skin;}))
                    Entry.Turn=Old->Turn;
                if(UWardrobe::IsHouse(Entry.Skin))continue;
                FNightJob Costume=Inventory.FindRef(Entry.Skin);
                Costume.Id=Entry.Skin;
                Costume.Title=UNightBook::Clean(Str(V,TEXT("title")),32);
                Costume.Digest=Str(V,TEXT("digest"));
                Costume.Portrait=Str(V,TEXT("portrait"));
                if(Costume.Stage.IsEmpty() && Costume.Ownership.IsEmpty())Costume.Stage=TEXT("rival");
                if(!Hex(Costume.Digest,64) || !Hex(Costume.Portrait,64) || Costume.Title.IsEmpty())
                    Entry.Skin.Reset();
                else Remember(Costume);
            }
        }
        return Out;
    };
    Online=true;
    Friends=List(TEXT("friends"));Party=List(TEXT("party"));
    CanSplit=Flag(Data,TEXT("canSplit"));
    const auto Grants=Object(Data,TEXT("permissions"));
    QueueAllowed=Flag(Grants,TEXT("queue"));
    CanForceStart=Flag(Grants,TEXT("forceStart"));
    InviteAllowed=Flag(Grants,TEXT("invite"));
    CanArrange=Flag(Grants,TEXT("arrange"));
    CanAssignSelf=Flag(Grants,TEXT("selfAssign"));
    CanSetPolicy=Flag(Grants,TEXT("policy"));
    CanSetScreening=Flag(Grants,TEXT("screening"));
    CanVolunteer=Flag(Grants,TEXT("autoSub"));
    Screening=Flag(Data,TEXT("screening"));
    Managed=Str(Data,TEXT("teamPolicy"))==TEXT("managed");
    if(!Party.ContainsByPredicate([&](const auto& V){return V.Id==MovingMember && V.CanMove;}))MovingMember.Reset();
    if(!Party.ContainsByPredicate([&](const auto& V){return V.Id==PendingKick && V.CanKick;}))PendingKick.Reset();
    auto Incoming=List(TEXT("invites"));
    // Match by sender + invitation, not array length or server sort order.
    // Repeated polls must not replay a dismissed card. Keep the current
    // one under the mouse if another invitation arrives.
    for(int I=0;I<Invites.Num();++I)
    {
        const auto& Old=Invites[I];
        int J=Incoming.IndexOfByPredicate([&](const auto& V)
            {return V.Id==Old.Id && V.InviteExpiry==Old.InviteExpiry;});
        if(J==INDEX_NONE)continue;
        Incoming[J].ToastUntil=Old.ToastUntil;
        if(Old.ToastUntil>FPlatformTime::Seconds())Incoming.Swap(0,J);
    }
    Invites=MoveTemp(Incoming);
    Leader=Str(Data,TEXT("leader"));
    Queued=Flag(Data,TEXT("queued"));
    LastContact=FPlatformTime::Seconds();
    QueueStart=LastContact-Num(Data,TEXT("queueSeconds"));
    SocialLoaded=true;
    if(const auto Match=Object(Data,TEXT("match")))
    {
        if(!Matched() && !Departing && LocalGame())NewReservation(Match);
        if(Str(Match,TEXT("id"))==MatchId && Flag(Match,TEXT("hosting")))
        {
            ReadyToHost=true;
            if(Slot==0 && StartedRound && !Departing)CloseDepartedGuests(Match);
            const bool HostMissing=Slot>0 && Flag(Match,TEXT("hostAway"));
            if(HostMissing!=HostAway)NightDiagnostics::Event(HostMissing?"match host disconnected":"match host reconnected");
            HostAway=HostMissing;
        }
    }
    else if(Matched() && !Departing && !StartedRound)Failed(TEXT("The match was closed. Rejoin from Multiplayer."));
    if(!Updating() && !Matched() && !Queued && !Requesting && Self() && Book)
    {
        // Publish changes even for a leader who never presses Ready. A
        // preview is always unready and must pass the same locker check.
        const bool Changed=Self()->Skin!=Book->Selected;
        if((Self()->Ready && (Changed || !LocalGame())) ||
           (InParty() && LocalGame() && Changed && SkinReady()))
            PartyAction(TEXT("ready"),{},false);
    }
}
void UNightOnline::PartyAction(FString Action,FString Name,bool Ready,int Destination)
{
    const bool System=Action==TEXT("hosting") || Action==TEXT("finish") || Action==TEXT("retire");
    if(!SignedIn() || (Requesting && !System))return;
    const bool Force=Action==TEXT("force");
    if((Force || Action==TEXT("queue") || (Action==TEXT("ready") && Ready)) && !CanPlay(Force))return;
    const int Sequence=++Snapshot;
    SendingInvite=Action==TEXT("invite")?Name:FString();
    JoiningInvite=Action==TEXT("accept")?Name:FString();
    Requesting=true;
    LastError.Reset();
    auto Body=New();
    Body->SetStringField(TEXT("action"),Action);
    if(Action==TEXT("join"))Body->SetNumberField(TEXT("squad"),FCString::Atoi(*Name));
    else if(Action==TEXT("arrange") || Action==TEXT("policy") || Action==TEXT("screening") || Action==TEXT("autosub"))Body->SetStringField(TEXT("mode"),Name);
    else if(!Name.IsEmpty())Body->SetStringField(TEXT("username"),Name);
    if(Action==TEXT("assign") || Action==TEXT("autosub") || Action==TEXT("bench") || Action==TEXT("observe"))Body->SetNumberField(TEXT("squad"),Destination);
    if(Force || Action==TEXT("queue") || Action==TEXT("ready"))
    {
#if !UE_BUILD_SHIPPING
        FString Pool;
        if(Sandbox && FParse::Value(FCommandLine::Get(),TEXT("NightPool="),Pool) && Hex(Pool,32))
            Body->SetStringField(TEXT("pool"),Pool);
#endif
        Body->SetBoolField(TEXT("ready"),Ready);
        Body->SetStringField(TEXT("skin"),Book->Selected);
    }
    if(System)Body->SetStringField(TEXT("match"),MatchId);
    const FString Expected=MatchId;
    // Older clients use distinct Unreal replication layouts.
    const FString Route=FString::Printf(TEXT("/v1/party?game=1&wire=%d&launch="),NightNetProtocol::Wire);
    Call(Route+LaunchId,Body,[this,Action,Expected,Sequence](const FNightReply& R)
    {
        // Leaving can send finish while hosting or retire is still in flight.
        // Only the latest action may unlock the UI or apply a reservation.
        if(Sequence!=Snapshot)return;
        Requesting=false;
        SendingInvite.Reset();
        JoiningInvite.Reset();
        NextSocial=0.;
        if(Action==TEXT("hosting"))NightDiagnostics::Event("host registration (HTTP, accepted)",R.Status,int(R.Good()));
        if(Action==TEXT("queue") || Action==TEXT("force"))NightDiagnostics::Event("matchmaking request (HTTP, accepted)",R.Status,int(R.Good()));
        if(Action==TEXT("finish") || (Action==TEXT("retire") && Expected!=MatchId))return;
        if(!R.Good())
        {
            if(Action==TEXT("leave"))UpdateDeadline=0.;
            if(Action==TEXT("hosting") && MatchId==Expected)Failed(R.Error());
            else Error(R.Error());
            return;
        }
        if(Action==TEXT("hosting"))ReadyToHost=true;
        ReceiveSocial(R.Data);
        if(Updating() && Action==TEXT("leave") &&
            (Str(Object(R.Data,TEXT("user")),TEXT("id"))!=Account || Party.Num()!=1 ||
             !Self() || !PartyHost() || Locked()))
        {
            UpdateDeadline=0.;
            Error(TEXT("Couldn’t confirm leaving the party. Try restarting again."));
            return;
        }
        if(Action==TEXT("invite") && Pilot.IsValid())Pilot->Toast(TEXT("Party invitation sent."));
        if(Action==TEXT("split"))
        {
            PartyPage=SquadPage=0;
            if(Pilot.IsValid())Pilot->Toast(InParty()?TEXT("Regrouped with friends."):TEXT("New party started. Friends can split off to join you."));
        }
        if(Action==TEXT("accept") && InParty() && LocalGame() && !Matched())
        {
            Panel=0;
            Pilot->Menu(ENightScreen::Network);
        }
    });
}
void UNightOnline::FriendAction(FString Action,FString Name)
{
    Name=UNightBook::Clean(Name,18).TrimStartAndEnd();
    if(!SignedIn() || Requesting || Name.IsEmpty() || Matched())return;
    ++Snapshot;
    Requesting=true;
    LastError.Reset();
    auto Body=New();
    Body->SetStringField(TEXT("action"),Action);
    Body->SetStringField(TEXT("username"),Name);
    Call(TEXT("/v1/friends"),Body,[this,Action](const FNightReply& R)
    {
        Requesting=false;
        NextSocial=0.;
        if(!R.Good()){Error(R.Error());return;}
        if(Action==TEXT("add"))
        {
            FriendName.Reset();
            if(Pilot.IsValid())Pilot->Toast(TEXT("Friend request sent."));
        }
        if(Object(R.Data,TEXT("user")))ReceiveSocial(R.Data);
    });
}
