#include "NightPilot.h"
#include "ProceduralMeshComponent.h"
#if PLATFORM_LINUX
#include "RHI.h"
#include "HAL/IConsoleManager.h"
#endif
#include "NightChest.h"
#include "NightDiagnostics.h"
#include "NightMode.h"
#include "NightProfiling.h"
#include "Components/PrimitiveComponent.h"
#include "NightFighter.h"
#include "NightBook.h"
#include "Wardrobe.h"
#include "NightOnline.h"
#include "NightStage.h"
#include "NightChecks.h"
#include "NightIsland.h"
#include "NightSupply.h"
#include "NightForge.h"
#include "NightHUD.h"
#include "NightUpdate.h"
#include "Kismet/KismetSystemLibrary.h"
#include "NightFX.h"
#include "NightSound.h"
#include "NightTreasure.h"
#include "NightSquall.h"
#include "Performer.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameUserSettings.h"
#include "GenericPlatform/GenericPlatformApplicationMisc.h"

#if PLATFORM_MAC
#include "Mac/MacApplication.h"
TSharedPtr<FNightCrewActivity> BeginNightCrewActivity();

static bool NeedsCrewTiming(const ANightState* Match)
{
    if(!Match || Match->Roster.Num()<=1)return false;
    switch(Match->Phase)
    {
        case ENightPhase::Room:
            // The host's local controller can be idle while guests transfer.
            // The shared roster tracks missing skins across all connections.
            return Match->Roster.ContainsByPredicate([](const FNightSeat& Seat)
            {
                return !Seat.Arrived && !Seat.Skin.IsEmpty();
            });
        case ENightPhase::Countdown:
        case ENightPhase::Drop:
        case ENightPhase::Battle:
            return true;
        default:
            return false;
    }
}
#endif

ANightPilot::ANightPilot()
{
    bAutoManageActiveCameraTarget=false;
    PrimaryActorTick.bCanEverTick=true;
    bShowMouseCursor=true;
}
bool ANightPilot::IsReview() const
{
    return NightChecks::Enabled() || FParse::Param(FCommandLine::Get(),TEXT("NightReview"));
}
void ANightPilot::BeginPlay()
{
    Super::BeginPlay();
    if(!IsLocalController())return;
#if PLATFORM_LINUX
    // A 135-row quarter-resolution bloom surface on software Vulkan can
    // leak bright bands below the stage. Keep the four wider glow layers.
    // Apply before saving the Quality preset, including in offline reviews.
    if(GRHIAdapterName.Contains(TEXT("llvmpipe")))
    {
        auto* Glow=IConsoleManager::Get().FindConsoleVariable(TEXT("r.BloomQuality"));
        if(Glow && Glow->GetInt()>3)
        {
            Glow->Set(3,ECVF_SetByGameOverride);
            UE_LOG(LogTemp,Display,TEXT("Night software Vulkan bloom %d"),Glow->GetInt());
        }
    }
#endif
    if(IsReview())return;
    Book=GetGameInstance()->GetSubsystem<UNightBook>();
    Forge=GetGameInstance()->GetSubsystem<UNightForge>();
    Patch=GetGameInstance()->GetSubsystem<UNightUpdate>();
    Service=GetGameInstance()->GetSubsystem<UNightOnline>();
    if(Book->Committed()){Book->Forfeit();if(Service)Service->ReportForfeit();}
    if(!Book->Notice.IsEmpty()){Toast(Book->Notice,6);Book->Notice.Reset();}
    DisplayOptions.LoadCounter();
    AliasEdit=Book->Alias;
    JoinIP=Book->LastHost;
    Draft=Book->PendingText;
    if(PlayerCameraManager)
    {
        PlayerCameraManager->ViewPitchMax=72;
        PlayerCameraManager->ViewPitchMin=-82;
    }
    if(FApp::CanEverRender())Stage=GetWorld()->SpawnActor<ANightStage>(FVector(0,0,150000),FRotator::ZeroRotator);
    if(GetNetMode()!=NM_Standalone)Screen=ENightScreen::Room;
    MouseIsFree=false;
    SetCursorMode(true);
    UE_LOG(LogTemp,Display,TEXT("Night session. Role %d"),int(GetNetMode()));
}
void ANightPilot::EndPlay(const EEndPlayReason::Type ReasonForEnd)
{
#if PLATFORM_MAC
    if(IsLocalController() && !MouseIsFree && MacApplication)MacApplication->SetIsRightClickEmulationEnabled(true);
    CrewActivity.Reset();
#endif
    if(Book && !IsReview() && IsLocalController())
    {
        if(Book->Committed()){Book->Forfeit();if(Service)Service->ReportForfeit();}
        Book->Write();
    }
    DisplayOptions.Restore();
    Super::EndPlay(ReasonForEnd);
}
void ANightPilot::PawnLeavingGame()
{
    // Unreal normally destroys the pawn before GameMode::Logout. The island
    // owns its seats until ClearIsland, including the stats of players who left.
    auto* World=GetWorld();
    auto* Host=World && !World->bIsTearingDown?World->GetAuthGameMode<ANightMode>():nullptr;
    auto* Body=Fighter();
    if(Host && IsValid(Host->Match) && Host->Match->OnIsland() && !Host->Match->Practice &&
       IsValid(Body) && Body->Pilot==this && Host->Fighters.Contains(Body))
    {
        NightDiagnostics::Event("departing pawn",Host->Match->Alive,Body->Place);
        if(ActiveRound)Host->Leave(this);
        // The island may have detached the pawn or passed it to another pilot.
        if(GetPawn()!=Body)return;
        if(IsValid(Body) && !Body->Alive())
        {
            Body->Pilot=nullptr;
            UnPossess();
            return;
        }
    }
    Super::PawnLeavingGame();
}
void ANightPilot::ServerWarmed_Implementation(const FString& Ticket)
{
    if(auto* Match=StateOfPlay();Match && HasSeat && Match->Phase==ENightPhase::Countdown && Ticket==Match->Match)
        Warmed=Ticket;
}
void ANightPilot::GetPlayerViewPoint(FVector& Location,FRotator& Rotation) const
{
    Super::GetPlayerViewPoint(Location,Rotation);
    // Seated pawns stop sending walking updates. The server's cached client
    // camera can stay at the door for the whole ride. Keep network relevance
    // on the occupied seat, including passengers, without moving a local lens.
    if(HasAuthority() && !IsLocalController())
        if(const auto* Rider=Fighter();Rider && Rider->Ride)Location=Rider->GetPawnViewLocation();
}

void ANightPilot::PlayerTick(float Dt)
{
    NIGHT_TIMED_SCOPE(Pilot);
    Super::PlayerTick(Dt);
    if(DisplayOptions.Waiting() && DisplayOptions.Seconds()<=0)
    {
        DisplayOptions.Restore();
        Toast(TEXT("Previous display restored."),2.f);
    }
    if(TravelTip)
    {
        const auto* Hero=Fighter();
        if(!Hero || Hero->Ride || Hero->SlideProgress()>=0 || !InBattle() || Time()>=ToastEnd)
        {
            TravelTip=false;
            ToastEnd=-10.f;
        }
    }
    if(!IsLocalController() || !Book || IsReview())return;
    auto* Match=StateOfPlay();
#if PLATFORM_MAC
    const bool Online=NeedsCrewTiming(Match) && GetNetMode()!=NM_Standalone;
    if(Online && !CrewActivity)CrewActivity=BeginNightCrewActivity();
    else if(!Online && CrewActivity)CrewActivity.Reset();
#endif
    if(!Match)return;
    NightDiagnostics::Observe(*this,*Match);
    if(!Upgrades.IsEmpty())
    {
        if(Screen!=ENightScreen::Field || Watching || SquadWatching)Upgrades.Reset();
        else if(!InputMap && !MiniHeld && !InventoryOpen() && Modal==ENightPopup::None)
        {
            auto& First=Upgrades[0];
            First.Seconds+=Dt;
            if(First.Seconds>=First.Duration())Upgrades.RemoveAt(0,1,EAllowShrinking::No);
        }
    }
    if(Patch)
    {
        const bool HadFailure=Patch->Manual();
        Patch->Pump(Match->Phase==ENightPhase::Lobby && Screen==ENightScreen::Play &&
            GetNetMode()==NM_Standalone && !Service->IsAutomated() && !Service->Locked());
        if(!HadFailure && Patch->Manual() && Match->Phase==ENightPhase::Lobby)
        {
            Toast(Patch->State==TEXT("rollback")?
                TEXT("Update failed. Your previous version is back."):
                TEXT("Couldn’t install automatically. Download a fresh copy from the site."),6.f);
        }
        if(Patch->Installing)
        {
            if(Patch->Closing)
            {
                Book->Write();
                UKismetSystemLibrary::QuitGame(GetWorld(),this,EQuitPreference::Quit,false);
            }
            return;
        }
    }
    UpdateTradeInput();
    UpdateAid();
    UpdateCableGrip();
    Service->Pump(*this);
    if(Screen==ENightScreen::Studio && !CanUseMotionLab())
        Menu(Match->InRoom()?ENightScreen::Room:ENightScreen::Play);
    GetWorld()->GetSubsystem<UNightSquall>()->Mix(*this,*Match,Dt);
    GetWorld()->GetSubsystem<UNightSound>()->Mix(*this,*Match,Dt);
    GetWorld()->GetSubsystem<UNightTreasure>()->Mix(*this,*Match,Dt);
    PageAge+=Dt;
    Decor+=Dt;
    if(!Greeted && (HasAuthority() || PlayerState))
    {
        Handshake();
        LastPlayerKey=Book->Selected;
    }
#if !UE_BUILD_SHIPPING
    static const bool Survey=FString(FCommandLine::Get()).Contains(TEXT("-NightExercise=survey"));
#endif
    if(Match->Phase==ENightPhase::Room || Match->Phase==ENightPhase::Lobby)
    {
        static const bool FilmingLab=FParse::Param(FCommandLine::Get(),TEXT("NightFilm"));
        // Survey cameras never show trial portraits. Avoid preparing the
        // full gallery in the background during a renderer comparison.
#if !UE_BUILD_SHIPPING
        if(!FilmingLab && !Survey)
#else
        if(!FilmingLab)
#endif
        {
            auto* Closet=GetWorld()->GetSubsystem<UWardrobe>();
            TArray<FString> Current;
            if(!ActiveSkin().IsEmpty())Current.Add(ActiveSkin());
            if(Service && Service->InParty())
                for(const auto& Member:Service->Party)
                    if(!Member.Skin.IsEmpty() && Service->HasSyncedSkin(Member.Skin))Current.AddUnique(Member.Skin);
            if(Screen==ENightScreen::Studio)
            {
                FString Key=StudioKey;
                Key.RemoveFromEnd(TEXT("_meshy"));
                if(!Service || !Service->LabItem(Key) || Service->HasSyncedSkin(Key))
                    Current.AddUnique(Key);
                if(UWardrobe::HasPair(Key))Current.AddUnique(Key+TEXT("_meshy"));
            }
            for(const auto& Seat:Match->Roster)
                if(!Seat.Skin.IsEmpty())Current.AddUnique(Seat.Skin);
            for(const auto& Key:UWardrobe::Starters())Current.AddUnique(Key);
            Closet->Prime(Current);
        }
    }
    else if(Match->Phase==ENightPhase::Countdown && !Match->Match.IsEmpty() && LastWarm!=Match->Match &&
            Match->Field==(Match->Practice?1:NightRules::FieldSize) && Match->Lineup.Num()==Match->Field)
    {
        if(WarmingFor!=Match->Match)
        {
            ClearSignals();
            WarmingFor=Match->Match;
            WarmFrames=0;
            Arrival.Reset();
            StageAge=0;
        }
        PreparedCount=GetWorld()->GetSubsystem<UWardrobe>()->Prime(Match->Lineup);
        int InFormation=0;
        for(TActorIterator<ANightFighter> It(GetWorld());It;++It)
        {
            if(It->User==Book->PlayerId)Arrival=*It;
            if(It->InFormation())++InFormation;
        }
        if(InFormation==Match->Field && PreparedCount==Match->Field &&
           (Arrival.IsValid() || (Service && Service->Observing())) && !Match->EventSurfaces &&
           Match->Island && Match->Island->Ready() && Match->Island->Open)
            ++WarmFrames;
        else WarmFrames=0;
        if(WarmFrames>=(FApp::CanEverRender()?7:1))
        {
            LastWarm=Match->Match;
            UE_LOG(LogTemp,Display,TEXT("Night cast ready %d in %.3f s"),PreparedCount,Match->Elapsed());
            ServerWarmed(LastWarm);
        }
    }
    // Hold a ready package during deployment so the assignment cannot
    // race a server reservation for the existing character.
    if(Match->Phase!=ENightPhase::Countdown)Forge->Update(*Book,Dt);
    if(Modal==ENightPopup::Production && !Forge->Busy())Popup(ENightPopup::None);
    Forge->ShowTake(Modal==ENightPopup::Production,Dt);
    if(!Forge->Delivered.IsEmpty())
    {
        GetWorld()->GetSubsystem<UNightSound>()->Play("Ready",.36f);
        Toast(Book->Title(Forge->Delivered)+TEXT(" is ready in your locker."),6.f);
        Forge->Delivered.Empty();
        if(!Book->Committed())Draft.Reset();
    }
    if(NeedLobby && (Match->Phase==ENightPhase::Lobby || Match->Phase==ENightPhase::Room))
    {
        NeedLobby=false;
        Handshake();
        Menu(Match->InRoom()?ENightScreen::Room:ENightScreen::Play);
    }
    if(Match->InRoom() && Screen==ENightScreen::Play)Menu(ENightScreen::Room);
    if(!Match->OnIsland() && Match->Phase!=ENightPhase::Countdown && Greeted && Book->Selected!=LastPlayerKey)
    {
        Handshake();
        LastPlayerKey=Book->Selected;
    }
    if(HostingOnly && Match->Phase==ENightPhase::Results && (!Service || !Service->Matched()))ServerLeave();
    if(Screen==ENightScreen::Field && Match->Phase==ENightPhase::Results && Position>0)
        Menu(ENightScreen::Result);
    if(Screen==ENightScreen::Field || Screen==ENightScreen::Result)
    {
        auto* Current=Fighter();
        if(((Watching && Service && Service->Observing()) ||
            ((Position>1 || SquadWatching) && Current && Current->DownTime()>1.4f)) &&
           (!Spectating.IsValid() || !(Spectating->Alive() || Spectating->Winner)))Watch(1);
        if(Match->Phase==ENightPhase::Results && Position!=1 && !ShowingBurst() && Match->ChampionPawn())
            Spectating=Match->ChampionPawn();
        if(!SquadResults())if(auto* CameraActor=Viewing())LookAt(CameraActor);
        if(CanTravel())FieldControls(Dt);
    }
    if(GetNetMode()!=NM_Standalone)
    {
        SyncIn-=Dt;
        if(SyncIn<0)
        {
            SyncIn=.33f;
            SyncRoster();
        }
        if(!HasAuthority())Transfer(Dt);
    }
    Focus();
#if !UE_BUILD_SHIPPING
    // An offline recording already supplies the exact next frame.
    // Replaying its previous pose once more would tick the props twice.
    static const bool Recording=FParse::Param(FCommandLine::Get(),TEXT("NightFilm"));
    if(!Survey && !Recording && PrintStyle<0)
#endif
        UpdateStage(Dt);
#if !UE_BUILD_SHIPPING
    Exercise(Dt);
#endif
}

ANightFighter* ANightPilot::Fighter() const {return Cast<ANightFighter>(GetPawn());}
ANightFighter* ANightPilot::Viewing() const
{
    if(Spectating.IsValid())return Spectating.Get();
    return Fighter();
}
ANightState* ANightPilot::StateOfPlay() const {return GetWorld()?GetWorld()->GetGameState<ANightState>():nullptr;}
float ANightPilot::Time() const {return GetWorld()?GetWorld()->GetTimeSeconds():0.f;}
bool ANightPilot::InBattle() const
{
    return Screen==ENightScreen::Field || Screen==ENightScreen::Result;
}
bool ANightPilot::SquadResults() const
{
    return Screen==ENightScreen::Result && !Watching && !ShowingBurst() &&
           ReportRows.Num()>1 && ReportRows.Num()<=NightRules::SquadSize;
}
bool ANightPilot::CanTravel() const
{
    return InBattle() && Position==0 && Fighter() && Fighter()->Alive() && Modal==ENightPopup::None;
}
bool ANightPilot::InventoryOpen() const
{
    return InventoryHeld && Screen==ENightScreen::Field && !Watching && !InputMap && CanTravel();
}
bool ANightPilot::Playing() const {return !InputMap && !MiniHeld && !InventoryHeld && CanTravel();}
bool ANightPilot::IsHost() const {return HasAuthority() && IsLocalController();}
bool ANightPilot::ReadyToStart() const
{
    if(!Book || !Book->CanWear(Book->Selected) || Book->Committed())return false;
    if(Service && !Service->SkinReady())return false;
    auto* Match=StateOfPlay();
    if(!Match || Match->OnIsland() || Match->Phase==ENightPhase::Countdown)return false;
    if(Match->Phase==ENightPhase::Lobby)return true;
    if(!Match->FindSeat(Book->PlayerId))return false;
    if(IsHost())
    {
        for(auto& Row:Match->Roster)
            if(!Row.Arrived || (!Row.Host && !Row.Ready))return false;
    }
    return true;
}
FString ANightPilot::ActiveSkin() const {return Book?Book->Selected:FString();}
FString ANightPilot::ActorName() const {return Book?Book->SafeName():FString();}
FString ANightPilot::SkinName() const {return !ActiveSkin().IsEmpty()?Book->Title(Book->Selected):TEXT("Draw a skin");}
FString ANightPilot::Status() const
{
    const auto* S=Book?Book->Find(Book->Selected):nullptr;
    if(!S)return TEXT("Finding your draw");
    if(S->Kept())return TEXT("Yours to keep");
    if(S->Imperfect)return TEXT("Imperfect trial");
    if(Book->Rematch==S->Key)return TEXT("Second chance");
    if(Service && Service->SignedIn() && Service->IsTrial(S->Key))return S->Record.Original?TEXT("Your custom trial"):TEXT("Featured trial");
    return S->Right==ENightRight::Trial && !UWardrobe::IsHouse(S->Key)?TEXT("Your custom trial"):TEXT("Random draw");
}

void ANightPilot::LookAt(ANightFighter* To)
{
    if(!To || GetViewTarget()==To)return;
    SetViewTarget(To);
    if(!FApp::CanEverRender() || !IsLocalController())return;
    // Spectating can jump kilometres with no travel time for prefetch.
    for(TActorIterator<ANightChest> It(GetWorld());It;++It)
        if(It->PrimaryActorTick.TickInterval>0.f &&
            FVector::DistSquared(It->GetActorLocation(),To->GetActorLocation())<FMath::Square(ANightChest::ArtWakeRange))
            It->PrimaryActorTick.UpdateTickIntervalAndCoolDown(0.f);
}
const FString& ANightPilot::CombatId() const
{
    if(!PlayingFor.IsEmpty())return PlayingFor;
    return Book?Book->PlayerId:User;
}

bool ANightPilot::ScreeningOpponent() const
{
    if(!SquadWatching || !Spectating.IsValid())return false;
    const auto* State=StateOfPlay();
    if(Service && Service->Observing())
    {
        const int Side=Service->Seats[Service->Slot].Side;
        return !Service->Seats.ContainsByPredicate([&](const auto& S){return !S.Observer && S.Side==Side && S.Id==Spectating->User;});
    }
    return !State || !Book || !State->Squad(CombatId(),Spectating->User);
}

void ANightPilot::Watch(int By)
{
    if(Position==0 && !SquadWatching && !(Service && Service->Observing()))return;
    // Only the server's squad result ends the restriction. Missing pawns
    // during replication or an ambulance return never imply a wipe.
    const auto* State=StateOfPlay();
    TSet<FString> Friends,Mates;
    const bool ObserverView=Service && Service->Observing();
    if(Service && Service->Matched() && Service->Seats.IsValidIndex(Service->Slot))
        for(const auto& Seat:Service->Seats)
            if(!Seat.Observer && Seat.Party==Service->Seats[Service->Slot].Party)
            {
                Friends.Add(Seat.Id);
                if(ObserverView && SquadWatching && Seat.Side==Service->Seats[Service->Slot].Side)Mates.Add(Seat.Id);
            }
    const bool Screening=SquadWatching && Service && Service->MatchScreening;
    TArray<ANightFighter*> Live;
    for(TActorIterator<ANightFighter> It(GetWorld());It;++It)
        if(It->Alive() || It->Winner)
        {
            if(SquadWatching)
            {
                if(!State || !Book || It->User==CombatId())continue;
                if(!ObserverView && State->Squad(CombatId(),It->User))Mates.Add(It->User);
                if(!Mates.Contains(It->User) && !(Screening && Friends.Contains(It->User)))continue;
            }
            Live.Add(*It);
        }
    if(Live.IsEmpty()){Spectating.Reset();return;}
    Live.Sort([&](const ANightFighter& A,const ANightFighter& B)
    {
        if(Mates.Contains(A.User)!=Mates.Contains(B.User))return Mates.Contains(A.User);
        if(Friends.Contains(A.User)!=Friends.Contains(B.User))return Friends.Contains(A.User);
        if(A.Bot!=B.Bot)return !A.Bot;
        return A.User<B.User;
    });
    int I=Live.Find(Viewing());
    if(I<0)I=By<0?0:-1;
    Spectating=Live[(I+By+Live.Num())%Live.Num()];
    LookAt(Viewing());
}
void ANightPilot::UpdateStage(float Dt)
{
    if(!Stage)return;
    auto* State=StateOfPlay();
    if(State && State->Phase==ENightPhase::Countdown && Stage->Camera)
    {
        Stage->Show(false);
        if(GetViewTarget()!=Stage->Camera)SetViewTarget(Stage->Camera);
        // Follow the actual spawn corridor, finishing at the first gameplay
        // projection. The staging camera shares no transform with the player.
        StageAge+=FMath::Min(.067f,Dt);
        const double Duration=NightRules::BoardingSeconds(State->Practice);
        const double Travel=State->LaunchAt>0?Duration-State->UntilLaunch():0.;
        const double Ahead=1.-FMath::SmoothStep(.03,Duration-.03,Travel);
        auto* Lens=Stage->Camera->GetCameraComponent();
        if(auto* F=Arrival.Get())
        {
            const FRotator Aim(-19,F->GetActorRotation().Yaw,0);
            const FVector Finish=F->CameraPoint(Aim,0);
            const FVector Offset(-4950.*Ahead,1710.*Ahead,3780.*Ahead);
            const FVector Eye=Finish+FRotator(0,Aim.Yaw,0).RotateVector(Offset);
            const FRotator Face(-19.-14.*Ahead,Aim.Yaw-9.*Ahead,-2.8*FMath::Sin(PI*Ahead));
            Stage->Camera->SetActorLocationAndRotation(Eye,Face);
        }
        else Stage->Camera->SetActorLocationAndRotation(FVector(-8940,-5070,7400),FRotator(-33,24,0));
        Lens->SetFieldOfView(91.-14.*Ahead);
        Lens->PostProcessSettings.AutoExposureBias=-.65;
        return;
    }
    if(StageAge>0 && Stage->Camera)
    {
        Stage->Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias=-.32;
        StageAge=0;
    }
    const bool Hide=InBattle() && State && State->OnIsland() && !SquadResults();
    Stage->Show(!Hide);
    if(!Hide)
    {
        if(Stage->Camera && GetViewTarget()!=Stage->Camera)SetViewTarget(Stage->Camera);
        Stage->Exhibit(this,Dt);
    }
}
void ANightPilot::ClientDeploy_Implementation(const FString& Ticket,const FString& Key,int32 Field)
{
    const auto* State=StateOfPlay();
    if(Service && Service->Observing())
    {
        MatchTicket=Ticket;
        FieldSize=Field;
        Position=0;
        Watching=SquadWatching=true;
        Vacancy.Reset();
        Spectating.Reset();
        Menu(ENightScreen::Field);
        Watch(1);
        return;
    }
    const bool Tour=State && State->Practice && GetNetMode()==NM_Standalone && Field==1;
    if(!Book || (!Tour && !Book->Reserve(Ticket,Key,Field,GetNetMode()!=NM_Standalone)))
    {
        Toast(TEXT("The selected skin could not be entered."),5);
        ServerLeave();
        return;
    }
    MatchTicket=Tour?FString():Ticket;
    LaunchLook=0.;
    FollowDrop=!Tour;
    // Autonomous proxies predict the initial glider descent immediately.
    if(!HasAuthority())
        if(auto* F=Fighter();F && F->Gliding)F->LaunchFromSky();
    GetWorld()->GetSubsystem<UNightSound>()->Play(Tour?"Pick":"Launch",Tour?.32f:.535f);
    ReviewKey=Key;
    FieldSize=Field;
    Position=Eliminations=DamageNumber=ShieldNumber=0;
    LeavingEarly=HostingOnly=false;
    ReportRows.Reset();
    PlayedSeconds=0;
    ShowReport=false;
    HitTarget.Reset();
    Spectating.Reset();
    Watching=SquadWatching=false;
    MiniHeld=InputMap=false;
    LastSpawn=Time();
    PreviousControls=-1;
    // Suggested drops are only for planning. Keep a single explicit
    // captain's pick visible during descent, never one per passenger.
    for(auto It=Signals.CreateIterator();It;++It)
        if(!It.Value().Chosen)It.RemoveCurrent();
    HasMark=Signals.Contains(Book->PlayerId);
    Flash=HitTime=HurtTime=ShotTime=BreakTime=ResultTime=-10;
    Recoil={};
    KillFlag=KnockFlag=CriticalFlag=false;
    Menu(ENightScreen::Field);
    LookAt(Fighter());
    UE_LOG(LogTemp,Display,TEXT("Night deployed with %s (%d in match)"),*Key,Field);
}
bool ANightPilot::CanLeaveEarly() const
{
    auto* State=StateOfPlay();
    return GetNetMode()!=NM_Standalone && InBattle() && (Position>1 || SquadWatching) && !(Service && Service->Observing()) &&
        !MatchTicket.IsEmpty() && State && State->Match==MatchTicket && State->Phase==ENightPhase::Battle;
}
void ANightPilot::RequestRetirement()
{
    if(LeavingEarly || !CanLeaveEarly())return;
    LeavingEarly=true;
    ServerRetire(MatchTicket);
}
void ANightPilot::ClientRetired_Implementation(const FString& Ticket,bool Accepted)
{
    if(!LeavingEarly || MatchTicket!=Ticket)return;
    LeavingEarly=false;
    // The authoritative result arrives first on this same reliable channel.
    if(!Accepted || Position<=1)
    {
        Popup(ENightPopup::None);
        return;
    }
    if(!IsHost()){ExitRoom();return;}
    Watching=SquadWatching=false;
    Spectating.Reset();
    ToastEnd=-10.f;
    HostingOnly=true;
    if(Service && Service->Matched())
    {
        Service->Panel=0;
        Service->PartyAction(TEXT("retire"));
    }
    Menu(ENightScreen::Network);
}
void ANightPilot::ClientSquadWatching_Implementation(const FString& Ticket)
{
    if(!Book || Ticket!=MatchTicket || MatchTicket.IsEmpty() || Position!=0)return;
    SquadWatching=Watching=true;
    MiniHeld=InputMap=false;
    Blur();
    Toast(Service && Service->MatchScreening?TEXT("Screening on. A / D cycles through your party."):
          TEXT("Your squad is still in. Stay to share the result."),5.f);
}
void ANightPilot::ClientResult_Implementation(const FString& Ticket,int32 Place,int32 Field,int32 Takedowns,const FString& Responsible,const TArray<FNightRoundLine>& Rows,int32 Seconds,const FString& Recovered)
{
    if(!Book || MatchTicket.IsEmpty() || Ticket!=MatchTicket || Position!=0)return;
    if(SquadWatching)
    {
        SquadWatching=false;
        Watching=false;
        if(Place==1 && StateOfPlay() && StateOfPlay()->ChampionPawn())Spectating=StateOfPlay()->ChampionPawn();
    }
    Reason=Responsible;
    ReportRows=Rows;
    PlayedSeconds=Seconds;
    ShowReport=false;
    Position=Place;
    ResultTime=Time();
    FieldSize=Field;
    Eliminations=Takedowns;
    BlendStarted=-1;
    if(PlayingFor.IsEmpty())
    {
        RecoveredSkin=Recovered;
        Book->Resolve(Ticket,Place,Field,Takedowns,Recovered);
    }
    if(Service && Service->Matched() && !IsHost())ServerAckResult(Ticket);
    Menu(ENightScreen::Result);
    UE_LOG(LogTemp,Display,TEXT("Night result #%d of %d, %d tags. Wins %d Blender %d."),Place,Field,Takedowns,Book->Wins(),Book->Pool().Num());
}
void ANightPilot::ServerAckResult_Implementation(const FString& Ticket)
{
    if(auto* Match=StateOfPlay();Match && HasSeat && Ticket==Match->Match && !ActiveRound)
        ConfirmedTicket=Ticket;
}
void ANightPilot::ClientResetField_Implementation()
{
    NeedLobby=true;
    PlayingFor.Reset();Vacancy.Reset();
    Spectating.Reset();
    Watching=SquadWatching=LeavingEarly=HostingOnly=false;
    ClearSignals();
    Position=Eliminations=0;
    MatchTicket.Reset();
    if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())FX->Clear();
    Menu(GetNetMode()!=NM_Standalone?ENightScreen::Room:ENightScreen::Play);
}

void ANightPilot::ClientNotice_Implementation(const FString& Line)
{
    Toast(Line);
}
void ANightPilot::ClientPickup_Implementation(const FString& Line,bool Legendary)
{
    GetWorld()->GetSubsystem<UNightSound>()->Play(Legendary?"GoldRise":"Pick",Legendary?.31f:.244f);
    Toast(Line);
}
void ANightPilot::ClientUpgrade_Implementation(uint8 Kind,uint8 Model,uint8 From,uint8 Tier,bool Found)
{
    if(Kind>=NightRules::Ammo || Model>=NightRules::Variants || From>=Tier || Tier>NightRules::MaxTier)return;
    if(!Found && ToastEnd>Time())
    {
        const FString Gun=NightRules::ItemName(Kind,Model);
        if(Message==TEXT("+  ")+Gun || Message==TEXT("Swapped to ")+Gun)ToastEnd=-10.f;
    }
    const bool Gold=Tier==NightRules::MaxTier;
    GetWorld()->GetSubsystem<UNightSound>()->Play(Gold?"GoldRise":"Pick",Gold?.31f:.244f);
    // A stack of loot can yield several tiers in one replication frame. Merge
    // contiguous steps for the same model and retain every unlocked part.
    if(!Found)
    {
        for(int I=Upgrades.Num()-1;I>=0;--I)
        {
            auto& Last=Upgrades[I];
            if(Last.Kind!=Kind)continue;
            if(Last.Model!=Model || Last.Tier!=From)break;
            Last.Tier=Tier;
            Last.Seconds=0.f;
            return;
        }
    }
    if(Upgrades.Num()>=NightRules::Ammo+1)Upgrades.RemoveAt(1,1,EAllowShrinking::No);
    Upgrades.Add(FNightUpgradeCard{Kind,Model,From,Tier,Found});
}
void ANightPilot::ClientHurt_Implementation(FVector_NetQuantize From,float Amount){Hurt(From,Amount);}
void ANightPilot::ClientHit_Implementation(ANightFighter* Target,uint8 Blocked,uint8 Lost,bool Crit,bool Confirmed,bool Broken,bool Knock)
{
    // Rapid fire may cross the shield boundary or jump to the next
    // opponent. Never merge one player's shield with another's health.
    const bool Same=Target && HitTarget.Get()==Target;
    const float Stamp=Time();
    const bool Together=Same && Stamp==HitTime;
    if(!Same)BreakTime=-20.f;
    if(!Same || Stamp-HitTime>=.39f)DamageNumber=ShieldNumber=0;
    HitTarget=Target;
    DamageNumber+=Lost;
    ShieldNumber+=Blocked;
    // Limit ordinary ticks against the last sound, not the last pellet.
    // Keep the decisive cue even when packets arrive on the same frame.
    if(Confirmed || Knock || Broken || (Crit && !(Together && CriticalFlag)) ||
       HitTime<0.f || Stamp-LastTagSound>.045f)
    {
        const float Pitch=Confirmed?1.f:Knock?.82f:Crit?1.f:Broken?1.25f:Blocked?1.11f:.95f;
        GetWorld()->GetSubsystem<UNightSound>()->Play(Confirmed || Knock?"Down":Crit?"Crit":"Tag",
            Confirmed?.342f:Knock?.30f:Crit || Broken?.279f:.216f,Pitch);
        LastTagSound=Stamp;
    }
    HitTime=Stamp;
    if(Broken)BreakTime=HitTime;
    KillFlag=Confirmed;
    KnockFlag=Knock;
    CriticalFlag=Crit || (Together && CriticalFlag);
}
void ANightPilot::Hurt(FVector From,float Damage)
{
    if(!Fighter())return;
    FVector Offset=From-Fighter()->GetActorLocation();
    if(Time()-HurtTime>.15f)
        GetWorld()->GetSubsystem<UNightSound>()->Play("UnderFire",FMath::Clamp(.18f+Damage*.0031f,.18f,.415f));
    HurtTime=Time();
    DamageAngle=Offset.SizeSquared()<10?1000:Offset.Rotation().Yaw;
}
void ANightPilot::ReportShot(ANightFighter* Source,int Kind,int Variant)
{
    auto* Listen=Viewing();
    if(!InBattle() || !Listen || !Source)return;
    if(Hearing.Get()!=Listen)
    {
        Hearing=Listen;
        Gunfire.Bursts.Reset();
    }
    if(Source!=Listen)
    {
        Gunfire.Hear(Source->LastMuzzle-Listen->GetActorLocation(),Time());
        return;
    }
    ShotTime=Time();
    ShotModel=Kind*NightRules::Variants+Variant;
    if(Source!=Fighter())return;
    // The multicast describes the gun that fired. A gear update can arrive
    // on another frame, especially when a guest swaps straight after a shot.
    float Kick=NightRules::Gun(Kind,Variant).Kick*(Source->IsAiming?.53f:1.f);
    if(Source->bIsCrouched && Source->SlideProgress()<0)Kick*=.8f;
    Recoil.Impulse(Kind,Variant,Kick,ShotTime);
}

void ANightPilot::UpdateHiddenComponents(const FVector& Location,TSet<FPrimitiveComponentId>& Hidden)
{
    Super::UpdateHiddenComponents(Location,Hidden);
    ANightFighter* Target=Cast<ANightFighter>(GetViewTarget());
    if(!Target || !Target->Alive())return;
    // Never carry a one-frame near clip through a vault or an unzoom.
    // The arm already checks this frame's actual posed skin.
    if(!Target->HidesWearer(Location,Target->Sight()))return;
    TInlineComponentArray<UPrimitiveComponent*> Parts;
    Target->GetComponents(Parts);
    for(auto* Component:Parts)
        if(Component && Component!=Target->SightGun && Component->IsRegistered())Hidden.Add(Component->GetPrimitiveSceneId());
}
