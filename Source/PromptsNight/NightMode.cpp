#include "NightMode.h"
#include "NightWildlife.h"
#include "NightDiagnostics.h"
#include "NightFormation.h"
#include "NightToken.h"
#include "NightProfiling.h"
#if !UE_BUILD_SHIPPING
CSV_DEFINE_CATEGORY(PromptKnight,true);
#endif
#include "NightOnline.h"
#include "NightDestinations.h"
#include "Components/CapsuleComponent.h"
#include "NightStage.h"
#include "NightChecks.h"
#include "NightRules.h"
#include "NightBook.h"
#include "NightIsland.h"
#include "NightEvents.h"
#include "NightFighter.h"
#include "NightBotCrew.h"
#include "NightPilot.h"
#include "NightSupply.h"
#include "NightChest.h"
#include "NightBuggy.h"
#include "NightAmbulance.h"
#include "NightHUD.h"
#include "Wardrobe.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"

#if !UE_BUILD_SHIPPING
#include "EngineUtils.h"
#include "Misc/FileHelper.h"

namespace
{
    // Capture only the host's public spatial layout. No account data, skin
    // prompts or random player IDs. Compare immediate and sliced placement.
    void CheckPlacement(const ANightMode& Host)
    {
        const auto* Args=FCommandLine::Get();
        if(!FParse::Param(Args,TEXT("NightProofFormation")) || !FParse::Param(Args,TEXT("NightSandbox")) ||
           Host.GetNetMode()!=NM_Standalone)return;
        FString Label;
        if(!FParse::Value(Args,TEXT("NightOut="),Label) || !UWardrobe::IsKey(Label))return;
        FString Table=TEXT("actor,index,x,y,z,pitch,yaw,roll,kind,variant,extra\n");
        auto Record=[&](const AActor& Object,const TCHAR* Group,int I,int Kind,int Variant,int Extra)
        {
            const auto P=Object.GetActorLocation();
            const auto R=Object.GetActorRotation();
            Table+=FString::Printf(TEXT("%s,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%d,%d,%d\n"),
                                    Group,I,P.X,P.Y,P.Z,R.Pitch,R.Yaw,R.Roll,Kind,Variant,Extra);
        };
        int N=0;
        for(const auto& C:Host.Chests)Record(*C,TEXT("chest"),N++,C->Socket,C->IsLegendary(),C->Locked);
        N=0;
        for(const auto& B:Host.Motors)Record(*B,TEXT("motor"),N++,B->Seats(),B->Livery,B->Special());
        N=0;
        for(const auto& A:Host.Ambulances)Record(*A,TEXT("clinic"),N++,0,0,0);
        N=0;
        for(const auto& F:Host.Fighters)Record(*F,TEXT("start"),N++,F->Bot,0,0);
        N=0;
        for(TActorIterator<ANightEvent> It(Host.GetWorld());It;++It)
            Record(**It,TEXT("event"),N++,int(It->Kind),It->Number,It->HP);
        const auto Path=FPaths::ProjectSavedDir()/(Label+TEXT("-placement.csv"));
        if(!FFileHelper::SaveStringToFile(Table,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            UE_LOG(LogTemp,Error,TEXT("Could not write match placement"));
    }
}
#endif

ANightMode::ANightMode()
{
    DefaultPawnClass=nullptr;
    GameStateClass=ANightState::StaticClass();
    PlayerControllerClass=ANightPilot::StaticClass();
    HUDClass=ANightHUD::StaticClass();
    PrimaryActorTick.bCanEverTick=true;
}

void ANightMode::BeginPlay()
{
    Super::BeginPlay();
    Match=GetGameState<ANightState>();
    if(NightChecks::Enabled())
    {
        Reviewing=true;
#if !UE_BUILD_SHIPPING && !WITH_EDITOR
        const TCHAR* Command=FCommandLine::Get();
        if(FParse::Param(Command,TEXT("NightSandbox")) && FParse::Param(Command,TEXT("NightDiagnosticFault")) &&
           FParse::Param(Command,TEXT("unattended")) && FParse::Param(Command,TEXT("nullrhi")))
        {
            NightDiagnostics::Event("diagnostic rehearsal");
            UE_LOG(LogTemp,Fatal,TEXT("PromptKnight offline diagnostic rehearsal."));
        }
#endif
        const bool OK=NightChecks::Wardrobe(GetWorld());
        if(OK){UE_LOG(LogTemp,Display,TEXT("Night check completed OK"));}
        else {UE_LOG(LogTemp,Error,TEXT("Night check failed"));}
        FPlatformMisc::RequestExitWithStatus(false,OK?0:7);
        return;
    }
    Reviewing=FParse::Param(FCommandLine::Get(),TEXT("NightReview"));
    if(Reviewing)
    {
        GetWorld()->SpawnActor<ANightStage>();
        return;
    }
    Online=GetNetMode()==NM_ListenServer || GetNetMode()==NM_DedicatedServer;
    Match->Phase=Online?ENightPhase::Room:ENightPhase::Lobby;
    Match->Started=NightRules::Now(GetWorld());
    if(Online && !GetGameInstance()->GetSubsystem<UNightOnline>()->Matched())
    {
        ISocketSubsystem* S=ISocketSubsystem::Get();
        TArray<TSharedPtr<FInternetAddr>> Addresses;
        if(S && S->GetLocalAdapterAddresses(Addresses))
        {
            for(auto& Address:Addresses)
            {
                FString IP=NightRules::CleanIP(Address->ToString(false));
                if(IP.IsEmpty() || IP.StartsWith(TEXT("127.")) || IP.StartsWith(TEXT("169.254.")))continue;
                Match->HostAddress=IP;
                if(IP.StartsWith(TEXT("192.168.")) || IP.StartsWith(TEXT("10.")))break;
            }
        }
    }
#if !UE_BUILD_SHIPPING
    if(FParse::Value(FCommandLine::Get(),TEXT("NightTempo="),Match->Tempo))
        Match->Tempo=FMath::Clamp(Match->Tempo,1.f,24.f);
#endif
    Roster();
}
void ANightMode::PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& Id,FString& ErrorMessage)
{
    Super::PreLogin(Options,Address,Id,ErrorMessage);
    if(!ErrorMessage.IsEmpty())return;
    const auto* Net=GetGameInstance()->GetSubsystem<UNightOnline>();
    if(Net && Net->Matched() && !Net->ValidateAddress(Address))
    {
        ErrorMessage=TEXT("Reserved match. Connect through Multiplayer.");
        return;
    }
    if(Pilots.Num()>=(Net && Net->Matched()?NightRules::PartySize:NightRules::HumanSlots))ErrorMessage=TEXT("The crew is full.");
    else if(Match && Match->Phase!=ENightPhase::Room)ErrorMessage=TEXT("This crew has already launched.");
}
void ANightMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    if(auto* P=Cast<ANightPilot>(NewPlayer))Pilots.AddUnique(P);
}
void ANightMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
    // Possession is delayed until each machine has the exact same visual assets.
}
void ANightMode::Logout(AController* Exiting)
{
    if(auto* P=Cast<ANightPilot>(Exiting))
    {
        if(Match && Match->OnIsland() && P->ActiveRound)Leave(P);
        for(ANightFighter* F:Fighters)
            if(IsValid(F) && F->Pilot==P)
            {
                if(Match && Match->OnIsland() && P->SquadId && !F->Bot)
                    DepartedRows.Add(P->SquadId,ResultLine(*F));
                F->Pilot=nullptr;
            }
        NightDiagnostics::Event("pilot logout",Pilots.Num(),Match?Match->Alive:0);
        Pilots.Remove(P);
        if(Match && Match->Phase==ENightPhase::Countdown)
        {
            ClearIsland();
            Match->Phase=Online?ENightPhase::Room:ENightPhase::Lobby;
            for(ANightPilot* Other:Pilots)Other->IsReady=false;
        }
        // Keep the deployed roster fixed. Team membership and combat
        // identity outlive the original controller.
        Roster();
    }
    Super::Logout(Exiting);
}

bool ANightMode::CanShare(const FString& Key) const
{
    if(!UNightBook::IsTrialKey(Key))return false;
    if(Public.Contains(Key))return true;
    for(ANightPilot* P:Pilots)if(P->HasSeat && P->Requested==Key)return true;
    return false;
}
void ANightMode::Enroll(ANightPilot* P,const FString& Id,const FString& Alias,const FString& Key,const FString& SkinLabel,bool Keeps)
{
    if(!Match || !Pilots.Contains(P) || Reviewing || (Match->Phase!=ENightPhase::Room && Match->Phase!=ENightPhase::Lobby))return;
    if(Id.Len()!=32 || !UWardrobe::IsKey(Id) || (!Key.IsEmpty() && !UNightBook::IsTrialKey(Key)))return;
    if(P->HasSeat && P->User!=Id)
    {
        if(GetNetMode()!=NM_Standalone || !P->IsLocalController() || Match->Phase!=ENightPhase::Lobby)return;
        P->HasSeat=false;
        P->IsReady=false;
        P->HasAssets.Reset();
        Public.Reset();
        SendPool();
    }
    const bool First=!P->HasSeat;
    for(ANightPilot* Other:Pilots)if(Other!=P && Other->User==Id)
    {
        P->ClientNotice(TEXT("This locker is already in use in this crew."));
        return;
    }
    const bool Changing=First || P->Requested!=Key;
    P->HasSeat=true;
    P->User=Id;
    P->Display=UNightBook::Clean(Alias,18);
    if(P->Display.IsEmpty())P->Display=TEXT("Rookie");
    P->Requested=Key;
    P->OwnsRequested=Keeps;
    P->SkinTitle=Key.IsEmpty()?FString():UWardrobe::IsHouse(Key)?UNightBook::HouseTitle(Key):UNightBook::Clean(SkinLabel,32);
    if(const FString* Known=Public.Find(Key))P->SkinTitle=*Known;
    if(P->SkinTitle.IsEmpty() && !Key.IsEmpty())P->SkinTitle=TEXT("Lucky draw");
    if(Changing)
    {
        P->IsReady=false;
        P->StopReceiving();
    }
    P->HasAssets.Add(Key);
    if(!Key.IsEmpty() && !UWardrobe::IsHouse(Key) && !IFileManager::Get().FileExists(*UWardrobe::PathFor(Key)))
    {
        if(!P->IsLocalController())P->ClientAsk(Key);
        else P->ClientNotice(TEXT("Skin file missing. Choose another trial."));
    }
    if(First)for(const auto& Pair:Public)P->ClientBlend(Pair.Key,Pair.Value);
    Roster();
}
void ANightMode::Synced(ANightPilot* P,const FString& Key)
{
    if(P && CanShare(Key) && !UWardrobe::IsHouse(Key))
    {
        P->HasAssets.Add(Key);
        Roster();
    }
}
void ANightMode::Roster()
{
    if(!Match || Reviewing || (Online && Match->OnIsland()))return;
    Match->Roster.Reset();
    for(ANightPilot* P:Pilots)
    {
        if(!P->HasSeat)continue;
        auto& Row=Match->Roster.AddDefaulted_GetRef();
        Row.User=P->User;
        Row.Alias=P->Display;
        Row.Skin=P->Requested;
        Row.SkinTitle=P->SkinTitle;
        Row.Ready=P->IsReady;
        Row.Team=P->SquadId;
        Row.Observer=P->Observer;
        Row.Host=P->IsLocalController();
        Row.Arrived=!Row.Skin.IsEmpty();
        if(Row.Arrived && !UWardrobe::IsHouse(Row.Skin))
        {
            const bool Cached=IFileManager::Get().FileExists(*UWardrobe::PathFor(Row.Skin));
            Row.Arrived=Cached;
            float Work=0;
            for(ANightPilot* Peer:Pilots)
            {
                if(!Peer->IsLocalController() && !Peer->HasAssets.Contains(Row.Skin))Row.Arrived=false;
                if(Peer==P)continue;
                if(Peer->IsLocalController())
                {
                    if(Cached)Work+=1.f;
                    else if(P->Receiving.Key==Row.Skin && P->Receiving.Total>0)
                        Work+=float(P->Receiving.Offset)/P->Receiving.Total;
                }
                else if(Peer->HasAssets.Contains(Row.Skin))Work+=1.f;
                else if(Peer->Sending.Key==Row.Skin && Peer->Sending.Total>0)
                    Work+=float(Peer->Sending.Ack)/Peer->Sending.Total;
            }
            Row.SyncPercent=Row.Arrived?100:FMath::Clamp(FMath::FloorToInt(Work*100.f/FMath::Max(1,Pilots.Num()-1)),0,99);
        }
    }
    // Use the authenticated reservations, never a client-provided leader
    // flag or the order in which network handshakes happened to finish.
    if(const auto* Net=GetGameInstance()->GetSubsystem<UNightOnline>();Online && Net && Net->Matched())
    {
        TMap<FString,int32> Order;
        for(const auto& Seat:Net->Seats)Order.Add(Seat.Id,Seat.Slot);
        Match->Roster.StableSort([&](const FNightSeat& A,const FNightSeat& B)
        {
            const auto* Left=Order.Find(A.User);
            const auto* Right=Order.Find(B.User);
            return (Left?*Left:MAX_int32)<(Right?*Right:MAX_int32);
        });
    }
    Match->ForceNetUpdate();
}
void ANightMode::Ready(ANightPilot* P,bool On)
{
    if(!P->HasSeat || !Match || Match->Phase!=ENightPhase::Room || (On && P->Requested.IsEmpty()))return;
    P->IsReady=On;
    Roster();
}
void ANightMode::Start(ANightPilot* Host,bool Training)
{
    if(!Host || !Host->IsLocalController() || !Host->HasSeat || !Match || Reviewing)return;
    if(Match->Phase!=ENightPhase::Room && Match->Phase!=ENightPhase::Lobby)return;
    if(Training && (Online || GetNetMode()!=NM_Standalone || Match->Phase!=ENightPhase::Lobby ||
       Pilots.Num()!=1 || Pilots[0]!=Host || !Host->ReadyToStart()))return;
    Roster();
    const auto* Net=GetGameInstance()->GetSubsystem<UNightOnline>();
    const bool Reserved=Net && Net->Matched();
    if(Reserved && (!Online || Net->Slot!=0 || Net->Seats.Num()!=Pilots.Num()))return;
    bool CanGo=Match->Roster.Num()==Pilots.Num();
    for(const auto& P:Match->Roster)if(!(P.Host || P.Ready) || !P.Arrived)CanGo=false;
    if(!CanGo)
    {
        Host->ClientNotice(TEXT("Waiting for every player and skin to be ready."));
        return;
    }
    for(ANightPilot* Member:Pilots)
    {
        Member->Retired=false;
        Member->ClearSignals();
    }
    // Preserve reservation order regardless of connection order. The
    // first player in each squad is its drop captain. Observers trail them.
    if(Reserved)
    {
        TMap<FString,int> Order;
        for(const auto& Seat:Net->Seats)Order.Add(Seat.Id,Seat.Slot);
        Pilots.Sort([&](const ANightPilot& A,const ANightPilot& B)
        {
            return Order.FindRef(A.User)<Order.FindRef(B.User);
        });
    }
    Match->Practice=Training;
    Match->PracticeRain=false;
    Host->IsReady=true;
    Roster();
    Match->LaunchAt=-1.f;
    Boarding=FNightBoarding{};
    Host->PreparedCount=0;
    Match->Phase=ENightPhase::Countdown;
    Match->Seed=FMath::Rand();
#if !UE_BUILD_SHIPPING
    FParse::Value(FCommandLine::Get(),TEXT("NightSeed="),Match->Seed);
    if(Serial>0 && Match->TestingRooms())FParse::Value(FCommandLine::Get(),TEXT("NightSecondSeed="),Match->Seed);
#endif
    Random.Initialize(Match->Seed);
    // Select opponents once. Everyone prepares the exact cast while the
    // countdown is running, and the drop reuses the very same list.
    Heading=Random.FRandRange(-PI,PI);
    const bool Solo=GetNetMode()==NM_Standalone;
    constexpr int Capacity=NightRules::FieldSize;
    RivalOffset=Random.RandHelper(Capacity);
    const auto& Stock=UWardrobe::Starters();
    const int SkinStart=Random.RandHelper(Stock.Num());
    const auto Players=Pilots.FilterByPredicate([](const auto& P){return !P->Observer;});
    Match->Lineup.Reset();
    const int Count=Training?1:Capacity;
    for(int I=0;I<Count;++I)
        Match->Lineup.Add(I<Players.Num()?Players[I]->Requested:Stock[(SkinStart+I)%Stock.Num()]);
    for(int I=0;I<Players.Num();++I)
    {
        ANightPilot& Player=*Players[I];
        Player.RecoveredSkin.Reset();
        Player.RivalSkin.Reset();
        Player.CrownRank=0;
        if(Training)continue;
        FString Rival;
        if(Reserved)
        {
            const auto* Entry=Net->Seats.FindByPredicate([&](const auto& X){return X.Id==Player.User;});
            if(!Entry)continue;
            Player.CrownRank=FNightLegacy::Trim(Entry->Crowns);
            Rival=Entry->Opponent;
        }
        else if(Solo && Host->Book)
        {
            if(const auto* Pick=Host->Book->Find(Player.Requested))Player.CrownRank=Pick->Trim();
            Rival=Host->Book->Opponent();
        }
        if(Rival.IsEmpty() || Rival==Player.Requested || Players.Num()+I>=Count-3)continue;
        if(!UWardrobe::IsHouse(Rival) && !(Net && Net->HasSyncedSkin(Rival)) &&
           !(Solo && Host->Book->Account.IsEmpty() && IFileManager::Get().FileExists(*UWardrobe::PathFor(Rival))))continue;
        Match->Lineup[Players.Num()+I]=Rival;
        Player.RivalSkin=Rival;
    }
    Match->Damage.Clear();
    Match->Harvest.Reset();
    Match->BirdEvents.Reset();
    if(Match->Island)Match->Island->Restore();
    Match->Match=Reserved?Net->MatchId:FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
    Match->Field=Count;
    Match->Alive=Match->Field;
    Formation=MakeShared<FNightFormation>(Match->Seed);
    Match->Started=NightRules::Now(GetWorld());
    Match->BattleStart=Match->Started+12;
    Match->ForceNetUpdate();
    UE_LOG(LogTemp,Display,TEXT("Night launch %d humans on seed %d"),Players.Num(),Match->Seed);
}
ANightSupply* ANightMode::Supply(FVector At,int Index,const FNightSlot* Recovered,int Variant,int Tier)
{
    if(!Match || (!Match->OnIsland() && Match->Phase!=ENightPhase::Countdown))return nullptr;
    const FTransform Where(FQuat::Identity,At+FVector(0,0,3));
    auto* Loot=GetWorld()->SpawnActorDeferred<ANightSupply>(ANightSupply::StaticClass(),Where,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(Loot)
    {
        Loot->Kind=Index;
        Loot->Cargo.Tier=Index<NightRules::Ammo?FMath::Clamp(Tier,0,NightRules::MaxTier):0;
        Loot->Cargo.Variant=Index<NightRules::Ammo?FMath::Clamp(Variant,0,NightRules::Variants-1):0;
        if(Recovered && Index==NightRules::Ammo)
        {
            Loot->Cargo.AmmoFor=Recovered->Type;
            Loot->Cargo.Reserve=Recovered->Spare;
        }
        else if(Recovered)
        {
            Loot->Cargo.Loaded=Recovered->Loaded;
            Loot->Cargo.Reserve=Recovered->Spare;
            Loot->Cargo.Tier=Recovered->Tier;
            Loot->Cargo.Variant=Recovered->Variant;
            Loot->Cargo.Signature=Recovered->Signature;
        }
        Loot->FinishSpawning(Where);
        Items.Add(Loot);
    }
    return Loot;
}
// Spawn in seed order, including all visibility/overlap tests. Spend only
// a small part of this frame on placement since new scene components also
// have deferred work at the end of the same frame. Only the server plans.
void ANightMode::FormUp()
{
    NIGHT_TIMED_SCOPE(FormUp);
    auto& Plan=*Formation;
    const double Until=FPlatformTime::Seconds()+.0035;
#if !UE_BUILD_SHIPPING
    static const bool Immediate=FParse::Param(FCommandLine::Get(),TEXT("NightSingleFormation"));
#else
    constexpr bool Immediate=false;
#endif
    using EStep=FNightFormation::EStep;
    ANightIsland& Land=*Match->Island;
    do
    {
        ++Plan.Completed;
        switch(Plan.Step)
        {
            case EStep::Survey:
            {
                NIGHT_TIMED_SCOPE(PlanStarts);
                Land.Show(true);
                // Gameplay loot stays sealed until a player opens a chest.
                check(Items.IsEmpty());
                Plan.Sockets=ANightChest::Choose(Land.Architecture.Rooms,Match->Seed);
                PlanStarts(Plan,Land);
                Plan.Step=EStep::Chests;
                break;
            }
            case EStep::Chests:
            {
                NIGHT_TIMED_SCOPE(PlaceChests);
                const int Stop=FMath::Min(Plan.NextChest+32,Plan.Sockets.Num());
                while(Plan.NextChest<Stop)
                    if(auto* Chest=ANightChest::SpawnRoom(Land,Plan.Sockets[Plan.NextChest++],Match->Seed))
                        Chests.Add(Chest);
                if(Plan.NextChest==Plan.Sockets.Num())
                {
                    UE_LOG(LogTemp,Display,TEXT("Night stocked %d of %d rooms"),Chests.Num(),Land.Architecture.Rooms.Num());
                    ANightChest::PlaceSunken(*this,Match->Seed);
                    Plan.Step=EStep::Cars;
                }
                break;
            }
            case EStep::Cars:
            {
                NIGHT_TIMED_SCOPE(ParkCars);
                ANightBuggy::ParkCoast(*this,Land,Plan.NextCoast++,Plan.Parking);
                if(Plan.NextCoast==8)Plan.Step=EStep::Clinics;
                break;
            }
            case EStep::Clinics:
            {
                NIGHT_TIMED_SCOPE(ParkClinics);
                if(Match->Practice || ANightAmbulance::ParkNext(*this,Land,Plan))Plan.Step=EStep::Fighters;
                break;
            }
            case EStep::Fighters:
            {
                NIGHT_TIMED_SCOPE(PlaceFighters);
                PlaceFighters(Plan);
                NightBots::Form(*this);
                Plan.Step=EStep::Railway;
                break;
            }
            case EStep::Railway:
            {
                NIGHT_TIMED_SCOPE(PlaceStations);
                if(NightExcursion::Railroad(*this,Plan.NextTrain))Plan.Step=EStep::Convoy;
                break;
            }
            case EStep::Convoy:
            {
                NIGHT_TIMED_SCOPE(PlaceConvoy);
                NightExcursion::Caravan(*this,Plan.Cargo);
                Plan.Step=EStep::Shops;
                break;
            }
            case EStep::Shops:
            {
                NIGHT_TIMED_SCOPE(PlaceShops);
                if(NightExcursion::Towns(*this,Plan))Plan.Step=EStep::Bridges;
                break;
            }
            case EStep::Bridges:
            {
                NIGHT_TIMED_SCOPE(PlaceBridges);
                if(NightExcursion::Bridges(*this,Plan))Plan.Step=EStep::Caves;
                break;
            }
            case EStep::Caves:
            {
                NIGHT_TIMED_SCOPE(PlaceCaves);
                if(NightExcursion::Caverns(*this,Plan))Plan.Step=EStep::Finish;
                break;
            }
            case EStep::Finish:
            {
                NIGHT_TIMED_SCOPE(PlaceDrops);
                // Test landing sites against the final island, including cavern roofs.
                NightExcursion::Airdrops(*this,Plan.Cargo);
                if(Match->Practice)Land.PreparePractice(ReturnFort);
                NightBots::IndexSignals(*this);
#if !UE_BUILD_SHIPPING
                CheckPlacement(*this);
#endif
                Formation.Reset();
                return;
            }
        }
    }while(Immediate || FPlatformTime::Seconds()<Until);
}

void ANightMode::PlanStarts(FNightFormation& Plan,ANightIsland& Land)
{
    auto& Airfields=Plan.Airfields;
    Airfields=NightDestinations::Landings(Match->Seed,Land.Architecture.Rooms,Plan.Sockets);
    auto& Spots=Plan.Spots;
    Spots.Reserve(Match->Field);
    FRandomStream Paths(Match->Seed^0x5ef784c1);
    for(int I=0;I<Match->Field;++I)
    {
        const int Sector=I%Airfields.Num();
        const FVector2D Center=Airfields[Sector];
        const int InGroup=1+(Match->Field-1-Sector)/Airfields.Num();
        const double Wing=2.*PI*(I/Airfields.Num())/InGroup;
        const double Dir=Heading+Wing+Sector*1.914;
        const double R=Paths.FRandRange(3750.f,8600.f);
        FVector Best=FVector::ZeroVector;
        double Score=-1.;
        for(int J=0;J<8;++J)
        {
            const double Turn=Dir+2.399963229728653*J;
            const auto Pin=Center+FVector2D(cos(Turn),sin(Turn))*(J<5?R:.45*R);
            const auto Floor=Land.SafeAt(Pin,155,Paths);
            // SafeAt falls back to the central plaza on a failed search.
            // Never stack outlying coastal or cliff approaches there.
            if(FVector2D::DistSquared(FVector2D(Floor),Center)>FMath::Square(13400.))continue;
            double Near=MAX_dbl;
            for(const auto& Other:Spots)Near=FMath::Min(Near,FVector::DistSquared2D(Floor,Other));
            if(Near>Score){Score=Near;Best=Floor;}
            if(Near>=FMath::Square(11000.))break;
        }
        if(Score<0.)Best=FVector(Center,ANightIsland::Height(Center.X,Center.Y));
        Spots.Add(Best);
    }
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp,Display,TEXT("Night routing %d gliders via %d supply sites"),Spots.Num(),Airfields.Num());
#endif
}

// No possession, physics or trial reservation until all players have seen
// the complete cast. Keep each fighter's seed and the squad order stable.
void ANightMode::PlaceFighters(FNightFormation& Plan)
{
    static const TCHAR* const Rivals[]={
        TEXT("Taffy"),TEXT("Matcha"),TEXT("Ghost Crab"),TEXT("Skipper"),TEXT("Reverb"),TEXT("Roux"),
        TEXT("Fig"),TEXT("Marble"),TEXT("Lo-Fi"),TEXT("Lucky Calico"),TEXT("Gale"),TEXT("Yuzu"),
        TEXT("Vesper"),TEXT("Sizzle"),TEXT("Wisp"),TEXT("Orchid"),
        TEXT("Parasol"),TEXT("Nimbus"),TEXT("Saffron"),TEXT("Boathook"),TEXT("Juniper"),TEXT("Radish"),
        TEXT("Lark"),TEXT("Obsidian"),TEXT("Marzipan"),TEXT("Kelp"),TEXT("Pinwheel"),TEXT("Sirocco"),
        TEXT("Mimosa"),TEXT("Mistral"),TEXT("Cornet"),TEXT("Scallop"),
        TEXT("Bumble"),TEXT("Teak"),TEXT("Cobbler"),TEXT("Pippin"),TEXT("Mint Chip"),
        TEXT("Ginkgo"),TEXT("Mako"),TEXT("Bo Peep"),TEXT("Snowcap"),TEXT("Truffle"),
        TEXT("Charcoal"),TEXT("Bottlecap"),TEXT("Dumpling"),TEXT("Soda Pop"),TEXT("Basil"),
        TEXT("Fizz"),TEXT("Sea Glass"),TEXT("Cashew"),TEXT("Kite Tail"),TEXT("Cicada"),
        TEXT("Blossom"),TEXT("Bouquet"),TEXT("Nutmeg"),TEXT("Briar"),TEXT("Quince"),
        TEXT("Lupin"),TEXT("Paprika"),TEXT("Ripple"),TEXT("Conch"),TEXT("Rumple"),
        TEXT("Kestrel"),TEXT("Dot Dash"),TEXT("Dapper"),TEXT("Bubble Tea"),TEXT("Cayenne"),
        TEXT("Knots"),TEXT("Weathervane"),TEXT("Larkspur"),TEXT("Wicket"),TEXT("Brio"),
        TEXT("Apricot"),TEXT("Sunbeam"),TEXT("Cold Brew"),TEXT("Chive"),TEXT("Almanac"),
        TEXT("Sorrel"),TEXT("Glowworm"),TEXT("Raven"),TEXT("Drizzle"),TEXT("Praline"),
        TEXT("Starling"),TEXT("Biscotti"),TEXT("Noodle"),TEXT("Hibiscus"),TEXT("Trinket"),
        TEXT("Tulip"),TEXT("Macaron"),TEXT("Waffles"),TEXT("Catkin"),TEXT("Pico"),
        TEXT("Peach Jam"),TEXT("Acorn"),TEXT("Bowtie"),TEXT("Whistler"),TEXT("Twig"),
        TEXT("Lilac"),TEXT("Nectar"),TEXT("Sprout")};
    static_assert(UE_ARRAY_COUNT(Rivals)>=NightRules::SoloSize);
    const int Offset=RivalOffset;
    const auto Players=Pilots.FilterByPredicate([](const auto& P){return !P->Observer;});
    const auto& Airfields=Plan.Airfields;
    auto& Spots=Plan.Spots;
#if !UE_BUILD_SHIPPING
    if(Match->TestingRooms())
    {
        auto* Land=Match->Island.Get();
        const int Room=Match->SelectLoft(*Land);
        if(Land->Architecture.Rooms.IsValidIndex(Room))
            for(int I=0;I<Players.Num();++I)
            {
                const double Angle=2.*PI*I/Players.Num();
                Spots[I]=Land->Architecture.Rooms[Room].Foot+FVector(3650.*cos(Angle),3650.*sin(Angle),0.);
            }
    }
#endif
    for(int I=0;I<Match->Field;++I)
    {
        const FVector Spot=Spots[I]+FVector(0,0,NightRules::DropHeight);
        const FVector Aim(Airfields[I%Airfields.Num()],0.);
        FRotator Orientation(0,(Aim-Spot).Rotation().Yaw,0);
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* F=GetWorld()->SpawnActor<ANightFighter>(Spot,Orientation,Params);
        check(F);
        Fighters.Add(F);
        if(I<Players.Num())
        {
            ANightPilot* P=Players[I];
            P->DefaultDrop=Airfields[I%Airfields.Num()];
            for(int K=0;K<I;++K)
                if(Match->Squad(P->User,Players[K]->User)){P->DefaultDrop=Players[K]->DefaultDrop;break;}
            // Staging can render several frames before the first visit.
            // Practice has no flight, even while preparing the island.
            if(Match->Practice)F->Gliding=false;
            F->Enter(P->User,P->Display,P->Requested,false,Random.RandHelper(MAX_int32),true);
            F->CrownRank=P->CrownRank;
        }
        else
        {
            const FString Id=FString::Printf(TEXT("guest_%d"),I);
            F->Enter(Id,Rivals[(Offset+I)%UE_ARRAY_COUNT(Rivals)],Match->Lineup[I],true,Random.RandHelper(MAX_int32),true);
            const int Challenger=I-Players.Num();
            if(Players.IsValidIndex(Challenger) && Players[Challenger]->RivalSkin==F->Skin)
                F->PursuedBy=Players[Challenger]->User;
        }
    }
}

void ANightMode::Drop()
{
    const auto Players=Pilots.FilterByPredicate([](const auto& P){return !P->Observer;});
    if(Fighters.Num()!=Match->Field || Players.Num()>Fighters.Num())return;
    // Do not attempt to possess a seat removed during the fly-in.
    if(Fighters.ContainsByPredicate([](const auto& Seat){return !IsValid(Seat);}))
    {
        NightDiagnostics::Event("lineup interrupted",Fighters.Num(),Players.Num());
        ClearIsland();
        Match->Phase=Online?ENightPhase::Room:ENightPhase::Lobby;
        for(ANightPilot* P:Pilots)if(IsValid(P))
        {
            P->IsReady=false;
            P->ClientNotice(TEXT("The lineup changed. Please ready up again."));
        }
        Roster();
        return;
    }
    Match->Phase=ENightPhase::Drop;
    for(int I=0;I<Fighters.Num();++I)
    {
        auto* F=Fighters[I].Get();
        double LaunchYaw=F->GetActorRotation().Yaw;
        if(I>=Players.Num())
        {
            // Give each challenger a reasonable chance to meet their lost
            // skin. Once airborne it behaves like every other bot.
            const int K=I-Players.Num();
            if(!F->PursuedBy.IsEmpty() && Players.IsValidIndex(K) && Match->Island)
            {
                const FVector2D Around(Fighters[K]->GetActorLocation());
                FRandomStream Pair(Match->Seed ^ (0x36c5a4+K));
                const double A=Pair.FRandRange(0.f,2.f*PI);
                // A returning rival gets a neighboring lane rather than a
                // guaranteed fight on the squad's first chest.
                const FVector2D Wanted=Around+FVector2D(cos(A),sin(A))*Pair.FRandRange(22400.f,32800.f);
                const FVector Start=Match->Island->SafeAt(Wanted,155,Pair)+FVector(0,0,NightRules::DropHeight);
                if(FVector2D::DistSquared(FVector2D(Start),Wanted)<FMath::Square(4600.) &&
                   !Fighters.ContainsByPredicate([&](const auto& Other)
                   {
                       return Other.Get()!=F && FVector::DistSquared2D(Start,Other->GetActorLocation())<FMath::Square(12000.);
                   }))
                    F->SetActorLocationAndRotation(Start,FRotator(0,A*180./PI+180.,0),false,nullptr,ETeleportType::TeleportPhysics);
            }
            F->LaunchFromSky();
            continue;
        }
        auto* P=Players[I].Get();
        F->Pilot=P;
        P->ActiveRound=true;
        const bool Chosen=!Match->Practice && (P->HasDrop || P->SquadId>0);
        const FVector2D Destination=P->HasDrop?P->SelectedDrop:P->DefaultDrop;
        const FVector Target(Destination,ANightIsland::Height(Destination.X,Destination.Y)+630.);
        if(Chosen)
        {
            // Space gliders around even an identical pin. A hands-off descent
            // stays close to the pin and leaves full steering to the player.
            const double A=I*2.399963229728653;
            const FVector2D Fly=Destination+FVector2D(cos(A),sin(A))*980.;
            const FVector Start(Fly,NightRules::DropHeight+FMath::Max(Target.Z-630.,ANightIsland::Height(Fly.X,Fly.Y)));
            LaunchYaw=(Target-Start).Rotation().Yaw;
            F->SetActorLocationAndRotation(Start,FRotator(0,LaunchYaw,0),false,nullptr,ETeleportType::TeleportPhysics);
        }
        P->Possess(F);
        if(Match->Practice)
        {
            // Start on foot. There is no ticket in the player profile
            // and this world can never resolve a win or a defeat.
            Match->Phase=ENightPhase::Battle;
            Match->Started=Match->BattleStart=NightRules::Now(GetWorld());
            P->ClientDeploy(Match->Match,P->Requested,1);
            if(!Visit(P,ReturnFort))
            {
                ResetField();
                P->ClientNotice(TEXT("Could not find a safe place to start. Please try again."));
                return;
            }
            P->Toast(TEXT("Island practice    •    M   Travel, find a buggy or try the storm"),6.f);
            UE_LOG(LogTemp,Display,TEXT("Night practice opened with %d chests and %d buggies."),Chests.Num(),Motors.Num());
            return;
        }
        // Restart clears velocity, so launch only after possession.
        F->LaunchFromSky();
        // Show the landing district under the wing at the start, including
        // short approaches to a fort directly below the launch lane.
        const FVector Into=Target-F->GetActorLocation();
        const double Pitch=FMath::Clamp(Into.Rotation().Pitch+16.5,-55.,-30.);
        P->SetControlRotation(FRotator(Pitch,LaunchYaw,0));
        if(Chosen)P->ClientSetLocation(F->GetActorLocation(),P->GetControlRotation());
        else P->ClientSetRotation(P->GetControlRotation(),true);
        P->ClientDeploy(Match->Match,P->Requested,Match->Field);
    }
    for(ANightPilot* P:Pilots)
        if(P->Observer)P->ClientDeploy(Match->Match,P->Requested,Match->Field);
    DamageIn=.8f;
    Match->Started=NightRules::Now(GetWorld());
    Match->BattleStart=Match->Started+18;
    Match->ForceNetUpdate();
#if !UE_BUILD_SHIPPING
    int BotCount=0;
    for(auto& F:Fighters)BotCount+=F->Bot;
    UE_LOG(LogTemp,Display,TEXT("Night field has %d players and %d bots"),Players.Num(),BotCount);
    ensure(BotCount+Players.Num()==Fighters.Num());
#endif
    UE_LOG(LogTemp,Display,TEXT("Night drop. %d contestants, %d sealed chests, %d loose pickups."),Fighters.Num(),Chests.Num(),Items.Num());
}

void ANightMode::SendPool()
{
    if(!Match)return;
    Match->PublicPool.Reset();
    for(const auto& Pair:Public)Match->PublicPool.Add(Pair.Key);
    Match->ForceNetUpdate();
}

void ANightMode::Death(ANightFighter* V,ANightFighter* Killer,int Cause,int ShotModel)
{
    if(Match->Practice || !V || V->Place>0 || Match->Alive<=1 || Match->Phase==ENightPhase::Results)return;
    Eliminate(V,Killer,Cause,ShotModel);
    // Resolve all remaining knockdowns before deciding a winner or saving
    // the squad result. A disconnect by the last standing member counts.
    if((!V->Bot || V->BotSquad) && !Fighters.ContainsByPredicate([&](const auto& F)
    {
        return IsValid(F) && F->Standing() && V->SameSide(*F,*Match);
    }))
    {
        for(ANightFighter* Mate:Fighters)
            if(IsValid(Mate) && Mate->Alive() && Mate->Downed && V->SameSide(*Mate,*Match))
                Eliminate(Mate,Mate->KnockSource.Get(),Mate->KnockCause,Mate->KnockModel);
    }
    if(Match->Alive<=8)NightBots::Disband(*this);
    bool LastSide=Match->Alive==1;
    if(!LastSide && Match->Alive<=4 && Online)
    {
        ANightFighter* First=nullptr;
        LastSide=true;
        for(ANightFighter* Other:Fighters)if(IsValid(Other) && !Other->Guardian && Other->Alive())
        {
            if(!First)First=Other;
            else if(!First->SameSide(*Other,*Match)){LastSide=false;break;}
        }
    }
    if(Online && !V->Bot)
    {
        // Only the authority knows the last member is really gone. An
        // observer never infers a wipe from missing replicated pawns.
        const auto* Net=GetGameInstance()->GetSubsystem<UNightOnline>();
        const auto* Seat=Net?Net->Seats.FindByPredicate([&](const auto& S){return S.Id==V->User;}):nullptr;
        if(Seat && !Fighters.ContainsByPredicate([&](const auto& F)
            {return IsValid(F) && !F->Bot && F->Alive() && Match->Squad(V->User,F->User);}))
            for(ANightPilot* P:Pilots)
                if(IsValid(P) && P->Observer && P->WatchSide==Seat->Side)P->ClientSquadOut(Match->Match);
    }
    if(LastSide)End();
    Match->ForceNetUpdate();
}

void ANightMode::Eliminate(ANightFighter* V,ANightFighter* Killer,int Cause,int ShotModel)
{
    FString By=Killer?Killer->Alias:Cause==NightRules::Departure?TEXT("Departure"):
        Cause==NightRules::DeepWater?TEXT("Deep water"):Cause==NightRules::FallElimination?TEXT("A hard landing"):TEXT("The tide");
    if(Killer && Killer!=V)
    {
        ++Killer->Takedowns;
        Killer->WeaponLog.Credit(Cause,ShotModel,!V->Bot);
    }
    if(Killer && Killer->Pilot && V->Bot && !V->PursuedBy.IsEmpty() && V->PursuedBy==Killer->User &&
       Killer->Pilot->RivalSkin==V->Skin && !Killer->ScoreIssued)
    {
        Killer->Pilot->RecoveredSkin=V->Skin;
        Killer->Pilot->ClientNotice(TEXT("Skin recovered! A second chance awaits in your locker."));
    }
    V->Finish(Match->Alive,By);
    // Finish claims the elimination and vacates any seat. Reserve the
    // items once, while the round is still live even on the last KO.
    Scatter(*V);
    --Match->Alive;
    FNightMessage M;
    M.Serial=++Serial;
    M.Time=NightRules::Now(GetWorld());
    M.Victim=V->Alias;
    M.From=By;
    M.Cause=Cause;
    if(ShotModel>=0 && Cause>=0 && Cause<=NightRules::Sniper)
    {
        M.Tier=uint8(ShotModel>>8);
        M.Variant=uint8(ShotModel&255);
    }
    else if(Killer && Cause<=NightRules::Sniper && Killer->Gear.IsValidIndex(Cause))
    {
        M.Tier=Killer->Gear[Cause].Tier;
        M.Variant=Killer->Gear[Cause].Variant;
    }
    if(Match->Feed.Num()>=5)Match->Feed.RemoveAt(0);
    Match->Feed.Add(M);
    UE_LOG(LogTemp,Display,TEXT("Night finish #%d %s by %s (%d)"),V->Place,*M.Victim,*M.From,Cause);
    const auto* Seat=Match->FindSeat(V->User);
    const bool Party=Seat && Seat->Team!=0;
    const bool Supported=Party && Fighters.ContainsByPredicate([&](const auto& Other)
    {
        return IsValid(Other) && Other->Alive() && Match->Squad(Other->User,V->User);
    });
    if(Supported && V->Pilot && Cause!=NightRules::Departure)
    {
        if(auto* Token=GetWorld()->SpawnActor<ANightToken>(V->GetActorLocation(),FRotator::ZeroRotator))Token->Drop(*V);
        V->Pilot->ClientSquadWatching(Match->Match);
        for(ANightFighter* Other:Fighters)
            if(IsValid(Other) && Other!=V && Other->Pilot && Other->Standing() && Match->Squad(Other->User,V->User))
                Other->Pilot->ClientNotice(V->Alias+TEXT(" is out. Collect their token, then find an ambulance."));
    }
    else
    {
        Settle(V,V->Place,By);
        if(Party && !Supported)for(auto& Member:Fighters)
            if(IsValid(Member) && !Member->ScoreIssued && !Member->Alive() && Match->Squad(V->User,Member->User))
                Settle(Member,V->Place,Member->DefeatedBy);
    }
}
FNightRoundLine ANightMode::ResultLine(const ANightFighter& Member)
{
    FNightRoundLine Row=Member.Performance;
    Row.Name=Member.Alias;
    Row.Skin=Member.Skin;
    Row.Eliminations=Member.Takedowns;
    return Row;
}
void ANightMode::Settle(ANightFighter* V,int Place,const FString& By)
{
    if(!V || V->ScoreIssued || Match->Practice)return;
    FVacancy Open;
    if(!V->Pilot && !Vacancies.RemoveAndCopyValue(V->User,Open))return;
    if(!V->Pilot)RefreshOffers();
    V->ScoreIssued=true;
    V->TokenRecovered=false;
    V->ForceNetUpdate();
    ANightPilot* P=V->Pilot;
    const auto& Recovered=P?P->RecoveredSkin:Open.Recovered;
    if(P)P->ActiveRound=false;
    TArray<FNightRoundLine> Rows;
    Rows.Add(ResultLine(*V));
    if(P && P->SquadId)
    {
        for(const ANightFighter* Mate:Fighters)
            if(Mate!=V && IsValid(Mate) && (Mate->Pilot || Vacancies.Contains(Mate->User)) && !Mate->Bot && Match->Squad(V->User,Mate->User))
                Rows.Add(ResultLine(*Mate));
        for(auto It=DepartedRows.CreateConstKeyIterator(P->SquadId);It;++It)Rows.Add(It.Value());
    }
    const int Seconds=FMath::Max(0,FMath::FloorToInt(NightRules::Now(GetWorld())-Match->BattleStart));
    if(P)P->ClientResult(Match->Match,Place,Match->Field,V->Takedowns,By,Rows,Seconds,Recovered);
    else if(Open.Team)DepartedRows.Add(Open.Team,ResultLine(*V));
    if(Online && !Pilots.IsEmpty() && Pilots[0]->HostingOnly && Pilots[0]->User==V->User && Pilots[0]->Book)
        Pilots[0]->Book->Resolve(Match->Match,Place,Match->Field,V->Takedowns,Recovered);
    if(auto* Net=GetGameInstance()->GetSubsystem<UNightOnline>();Net && (!Online || Net->Matched()))
    {
        // Capture bots just once, through the end of the last human's
        // scored round. Solo players can quit without spectating the bots.
        FNightWeaponLog Bots;
        int BotCount=0;
        if(Vacancies.IsEmpty() && !Fighters.ContainsByPredicate([](const auto& F)
            {return IsValid(F) && !F->Bot && F->Pilot && !F->ScoreIssued;}))
        {
            for(const ANightFighter* Other:Fighters)
                if(IsValid(Other) && Other->Bot)
                {
                    ++BotCount;
                    Bots.Merge(Other->WeaponLog);
                }
        }
        Net->Report(Match->Match,V->User,V->Skin,Place,V->Takedowns,Online,Recovered,
                    &V->WeaponLog,BotCount,&Bots);
    }
    if(Place>1 && !(P?P->OwnsRequested:Open.Owned) && !Public.Contains(V->Skin))
    {
        const FString Name=P?P->SkinTitle:Open.Title;
        Public.Add(V->Skin,Name);
        SendPool();
        for(ANightPilot* Other:Pilots)if(Other!=P)Other->ClientBlend(V->Skin,Name);
    }
}
void ANightMode::End()
{
    if(Match->Practice)return;
    if(Match->Phase==ENightPhase::Results)return;
    Match->Phase=ENightPhase::Results;
    Match->Started=NightRules::Now(GetWorld());
#if !UE_BUILD_SHIPPING
    for(const auto& NPC:Fighters)
        if(IsValid(NPC) && NPC->Guardian>0)
            UE_LOG(LogTemp,Display,TEXT("Hunt field %d shots=%d damage=%d taken=%d tags=%d hp=%d"),
                NPC->Guardian,NPC->Performance.Shots,NPC->Performance.Damage,NPC->Performance.Taken,NPC->Takedowns,NPC->Health);
    int Trips=0,Openings=0,Drops=0,Hits=0,Clears=0,Looters=0;
    for(const ANightFighter* Guest:Fighters)
        if(IsValid(Guest) && Guest->Bot)
        {
            Trips+=Guest->RoomAttempts;
            Openings+=Guest->RoomOpens;
            Looters+=Guest->RoomOpens>0;
            Drops+=Guest->RoomItems;
            Hits+=Guest->ReliefHits;
            Clears+=Guest->ReliefClears;
        }
    UE_LOG(LogTemp,Display,TEXT("Night field study. %d expeditions, %d cases opened by %d rivals, %d items collected near latches, %d tool hits, %d obstacles cleared"),
           Trips,Openings,Looters,Drops,Hits,Clears);
#endif
    for(ANightFighter* F:Fighters)
    {
        if(!IsValid(F) || !F->Alive())continue;
        if(F->Guardian)continue;
        if(Match->Champion.IsEmpty())
        {
            Match->Champion=F->User;
            Match->ChampionName=F->Alias;
            Match->ChampionSkin=F->Skin;
        }
        F->Finish(1,F->Alias);
        Settle(F,1,F->Alias);
        UE_LOG(LogTemp,Display,TEXT("Night champion %s with %d tags"),*F->Alias,F->Takedowns);
    }
    for(ANightFighter* F:Fighters)
        if(IsValid(F) && F->Pilot && !F->ScoreIssued && Match->Squad(F->User,Match->Champion))
            Settle(F,1,Match->ChampionName);
    Match->ForceNetUpdate();
}
// The client can be looking at a stale spectator view as the ambulance
// completes. Only a final knockout in this exact round can be surrendered.
bool ANightMode::Retire(ANightPilot* P,const FString& Ticket)
{
    if(!P || !Match || !P->HasSeat || Ticket.IsEmpty() || Ticket!=Match->Match ||
       Match->Practice || Match->Phase!=ENightPhase::Battle || !Pilots.Contains(P))return false;
    auto* F=P->Fighter();
    if(!IsValid(F) || F->Pilot!=P || F->Place<=1 || F->Alive() || !Fighters.Contains(F))return false;
    if(!F->ScoreIssued)Settle(F,F->Place,F->DefeatedBy);
    P->Retired=F->ScoreIssued;
    return P->Retired;
}
bool ANightMode::Leave(ANightPilot* P)
{
    if(!P || !Match)return false;
    if(P->ActiveRound && !Match->Practice)
    {
        for(ANightFighter* F:Fighters)if(IsValid(F) && F->Pilot==P)
        {
            if(F->Alive() && Offer(*P,*F))return true;
            if(F->Alive())Death(F,nullptr,NightRules::Departure);
            else if(!F->ScoreIssued && F->Place>1)Settle(F,F->Place,F->DefeatedBy);
            break;
        }
    }
    if(P->IsLocalController() && (!Online || Match->Phase==ENightPhase::Results))ResetField();
    return false;
}
void ANightMode::ClearIsland()
{
    if(Wildlife){Wildlife->Clear();Wildlife.Reset();}
    Vacancies.Reset();
    DepartedRows.Reset();
    Formation.Reset();
    Encounters.Reset();
    Match->Guardians.Reset();
    Match->DishSites.Reset();
    Match->RelicSignals.Reset();
    Match->EventSurfaces.Reset();
    NightEvents::Clear(GetWorld());
    BotSignals.Reset();
    Rounds.Reset();
    for(ANightFighter* F:Fighters)if(IsValid(F))F->Destroy();
    for(ANightSupply* Item:Items)if(IsValid(Item))Item->Destroy();
    for(ANightChest* Chest:Chests)if(IsValid(Chest))Chest->Destroy();
    for(ANightBuggy* Car:Motors)if(IsValid(Car))Car->Destroy();
    Motors.Reset();
    for(ANightAmbulance* Station:Ambulances)if(IsValid(Station))Station->Destroy();
    Ambulances.Reset();
    CourseCar.Reset();
    Chests.Reset();
    Items.Reset();
    Fighters.Reset();
    TideDebt.Reset();
    Match->Lineup.Reset();
    Match->LaunchAt=-1.f;
    Match->Field=Match->Alive=0;
    Match->Practice=Match->PracticeRain=false;
    Match->Damage.Clear();
    Match->Harvest.Reset();
    Match->BirdEvents.Reset();
    Match->Match.Reset();
    if(Match->Island)Match->Island->Restore();
    if(Match->Island)Match->Island->Show(false);
}
void ANightMode::ResetField()
{
    for(ANightPilot* P:Pilots)
    {
        P->IsReady=false;
        P->ActiveRound=false;
        P->UnPossess();
        P->ClientResetField();
    }
    ClearIsland();
    Match->Phase=Online?ENightPhase::Room:ENightPhase::Lobby;
    Match->Started=NightRules::Now(GetWorld());
    Match->Champion.Reset();
    Match->ChampionName.Reset();
    Match->ChampionSkin.Reset();
    Match->Feed.Reset();
    Match->FinalShot={};
    Roster();
}
void ANightMode::Tick(float Dt)
{
    NIGHT_TIMED_SCOPE(Simulation);
    Super::Tick(Dt);
    if(Reviewing || !Match)return;
    // A retired listen host is transport only. With no guests to watch
    // or play, stop the island without issuing a win to the remaining bots.
    if(Online && Match->Phase==ENightPhase::Battle && !Pilots.IsEmpty() && Pilots[0]->HostingOnly &&
       !Pilots.ContainsByPredicate([](const ANightPilot* Peer){return Peer && !Peer->Retired;}))
    {
        Match->Phase=ENightPhase::Results;
        Match->Started=NightRules::Now(GetWorld());
        Match->ForceNetUpdate();
    }
    for(ANightPilot* P:Pilots)if(!P->IsLocalController())P->Transfer(Dt);
    if(Match->Phase==ENightPhase::Room && (ProgressIn-=Dt)<=0.f)
    {
        ProgressIn=.24f;
        if(Match->Roster.ContainsByPredicate([](const FNightSeat& S){return !S.Arrived && !S.Skin.IsEmpty();}))
            Roster();
    }
    if(Match->Phase==ENightPhase::Countdown)
    {
        if(Match->LaunchAt>0)
        {
            if(Match->UntilLaunch()<=0)Drop();
            return;
        }
        if(Formation && Match->Island && Match->Island->Ready())FormUp();
        bool ReadyNow=!Formation && !Match->EventSurfaces && Fighters.Num()==Match->Field;
        const float TerrainProgress=FNightBoarding::Land(*Match);
        double Progress=TerrainProgress+Fighters.Num();
        // Partial placement counts as forward progress even on slower hosts.
        Progress+=Formation?1.-1./(1.+Formation->Completed):1.;
        for(const auto& F:Fighters)
        {
            if(!IsValid(F))ReadyNow=false;
            else if(F->InFormation())Progress+=1.;
        }
        for(ANightPilot* P:Pilots)
        {
            ReadyNow&=P->Warmed==Match->Match;
            if(P->IsLocalController())Progress+=P->PreparedCount;
            if(P->Warmed==Match->Match)Progress+=1.;
        }
        if(ReadyNow)
        {
            // Start the fly-in on the server clock once every character and
            // all its materials have been drawn. No charge during warmup.
            Match->StartBoardingClock();
            if(!Match->Practice)
                for(ANightPilot* Member:Pilots)
                    if(Match->CanChooseDrop(Member->User))SetDrop(*Member,Member->DefaultDrop,true);
            UE_LOG(LogTemp,Display,TEXT("Night fly-in began with %d ready"),Pilots.Num());
            Match->ForceNetUpdate();
        }
        else if(Boarding.Stalled(Progress,FPlatformTime::Seconds(),GFrameCounter,Online))
        {
            const bool Terrain=!Match->Island || !Match->Island->Ready();
            UE_LOG(LogTemp,Warning,TEXT("Boarding stalled after %.1f s, island %.3f, fighters %d"),FPlatformTime::Seconds()-Boarding.Since,TerrainProgress,Fighters.Num());
            ClearIsland();
            Match->Phase=Online?ENightPhase::Room:ENightPhase::Lobby;
            for(ANightPilot* P:Pilots)
            {
                P->IsReady=false;
                P->ClientNotice(Terrain?TEXT("Island loading stalled. Please retry the launch."):
                    Online?TEXT("A player is still loading. Check the crew and try again."):
                    TEXT("The lineup couldn't load. Choose a skin and retry."));
            }
            Roster();
        }
        return;
    }
    if(Match->Phase==ENightPhase::Drop || Match->Phase==ENightPhase::Battle)
    {
        CheckOffers();
        AdvanceHunts(Dt);
        if(!Wildlife)Wildlife=MakeShared<FNightWildlife>();
        Wildlife->Advance(*this,Dt);
    }
    if(Match->Phase==ENightPhase::Drop)
    {
        bool Landed=true;
        for(ANightFighter* F:Fighters)if(IsValid(F) && F->Alive() && F->Gliding)Landed=false;
        if((Landed && Match->Elapsed()>5.f) || Match->Elapsed()>24.f)
        {
            Match->Phase=ENightPhase::Battle;
            Match->Started=Match->BattleStart=NightRules::Now(GetWorld());
            Match->ForceNetUpdate();
            UE_LOG(LogTemp,Display,TEXT("Night fight started"));
        }
        return;
    }
    if(Match->Phase!=ENightPhase::Battle)return;
    AdvanceRounds(GetWorld()->GetTimeSeconds());
    if(Match->Phase!=ENightPhase::Battle)return;
    if(Match->Practice)
    {
        if(!Pilots.IsEmpty() && !Fighters.IsEmpty() && IsValid(Pilots[0]) && IsValid(Fighters[0]))
        {
            auto* Hero=Fighters[0].Get();
            const FVector Pos=Hero->GetActorLocation();
            if(!Hero->Ride && (Pos.Z< -NightRules::WadeLimit ||
                !NightRules::CanMark(FVector2D(Pos))))
                if(Visit(Pilots[0],ReturnFort))Pilots[0]->Toast(TEXT("Back on dry land."));
        }
        return;
    }
    DamageIn-=Dt;
    if(DamageIn<=0)
    {
        DamageIn+=1.f;
        const auto Circle=Match->Circle();
        // The lineup stays in boarding order until ClearIsland. Keep the
        // fractional part of each player's exposure across ticks and cover.
        TideDebt.SetNumZeroed(Fighters.Num());
        struct FExposure
        {
            ANightFighter* Fighter;
            int Loss,Cause;
            float Survival;
            double Range;
            uint32 Draw;
        };
        TArray<FExposure,TInlineAllocator<16>> Hits;
        for(int I=0;I<Fighters.Num();++I)
        {
            ANightFighter* F=Fighters[I];
            if(!IsValid(F) || !F->Alive() || F->Guardian)continue;
            const FVector P=F->GetActorLocation();
            const double Feet=P.Z-F->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            const bool Drowned=Feet<-NightRules::WadeLimit || !NightRules::CanMark(FVector2D(P));
            if(!Drowned && Circle.Contains(P))continue;
            const float Heat=Drowned?25.f:Circle.Damage;
            if(Heat<=0.f)continue;
            const float Remaining=(F->Health-TideDebt[I])/Heat;
            TideDebt[I]+=Heat;
            const int Loss=FMath::FloorToInt(TideDebt[I]);
            TideDebt[I]-=Loss;
            if(Loss)Hits.Add({F,Loss,Drowned?NightRules::DeepWater:NightRules::StormElimination,Remaining,(FVector2D(P)-Circle.Center).SizeSquared(),
                HashCombineFast(uint32(Match->Seed),GetTypeHash(F->User))});
        }
        // Resolve simultaneous knockouts by time left at the current rate,
        // then distance to shelter. Neither seats nor bots get priority.
        Hits.Sort([](const FExposure& A,const FExposure& B)
        {
            if(A.Survival!=B.Survival)return A.Survival<B.Survival;
            if(A.Range!=B.Range)return A.Range>B.Range;
            return A.Draw<B.Draw;
        });
        for(auto& Hit:Hits)
        {
            if(Match->Alive<=1)break;
            if(IsValid(Hit.Fighter) && Hit.Fighter->Alive())Hit.Fighter->Hurt(Hit.Loss,nullptr,Hit.Cause);
        }
    }
}
