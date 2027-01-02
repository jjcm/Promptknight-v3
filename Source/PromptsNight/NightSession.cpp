#include "NightOnline.h"
#include "NightRemote.h"
#include "NightDiagnostics.h"
#include "NightTunnel.h"
#include "NightPilot.h"
#include "NightMode.h"
#include "NightBook.h"
#include "NightRules.h"
#include "Wardrobe.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Misc/CommandLine.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"

using namespace NightRemote;

bool UNightOnline::HasReservation(const FString& User) const
{
    return Seats.ContainsByPredicate([&](const FNightReservation& X){return X.Id==User;});
}
FString UNightOnline::SeatProof() const
{
    return Seats.IsValidIndex(Slot)?Seats[Slot].Proof:FString();
}
bool UNightOnline::ValidateAddress(const FString& Address) const
{
    return !Matched() || (Tunnel && Tunnel->Ready && Slot==0 &&
        (Address==TEXT("127.0.0.1") || Address==TEXT("::ffff:127.0.0.1")));
}
const FNightReservation* UNightOnline::Authorize(ANightPilot& Player,const FString& User,
    const FString& Skin,const FString& Proof) const
{
    if(Slot!=0 || !Matched() || !Tunnel || !Tunnel->Ready)return nullptr;
    int Index=0;
    if(!Player.IsLocalController())
    {
        auto* Connection=Player.GetNetConnection();
        const auto Address=Connection?Connection->GetRemoteAddr():nullptr;
        if(!Address || !ValidateAddress(Address->ToString(false)))return nullptr;
        Index=Tunnel->GuestAt(Address->GetPort());
    }
    if(!Seats.IsValidIndex(Index))return nullptr;
    const auto& Entry=Seats[Index];
    if(Entry.Id!=User || Entry.Skin!=Skin || !Hex(Proof,32) || !Entry.Proof.Equals(Proof,ESearchCase::CaseSensitive))return nullptr;
    return &Entry;
}

void UNightOnline::NewReservation(const Json& Match)
{
    auto Id=Str(Match,TEXT("id"));
    auto Key=Str(Match,TEXT("ticket"));
    int Index=int(Num(Match,TEXT("slot"),-1.));
    if(!Hex(Id,32) || !Hex(Key,64) || Index<0 || Index>=NightRules::PartySize)return;
    if(Num(Match,TEXT("field"))!=NightRules::FieldSize)return;
    TSet<FString> Ids;
    TMap<int,int> TeamSizes,TeamParties;
    int Players=0,Observers=0;
    TArray<FNightReservation> Roster;
    for(const auto& V:Rows(Match,TEXT("seats")))
    {
        FNightReservation Entry;
        Entry.Id=Str(V,TEXT("id"));
        Entry.Name=UNightBook::Clean(Str(V,TEXT("username")),18);
        Entry.Slot=int(Num(V,TEXT("slot"),-1.));
        Entry.Side=int(Num(V,TEXT("team")));
        Entry.AutoSub=Flag(V,TEXT("autoSub"));
        Entry.Party=int(Num(V,TEXT("party")));
        Entry.Observer=Flag(V,TEXT("observer"));
        Entry.Skin=Str(V,TEXT("skin"));
        Entry.Proof=Str(V,TEXT("proof"));
        if(Entry.Slot!=Roster.Num() || Entry.Slot>=NightRules::PartySize ||
            Entry.Party<1 || Entry.Party>NightRules::HumanSlots ||
            Entry.Side<1 || Entry.Side>NightRules::HumanSlots || !Hex(Entry.Id,32) || Entry.Name.IsEmpty() ||
            !UNightBook::IsTrialKey(Entry.Skin) || ((!Index || Index==Entry.Slot) && !Hex(Entry.Proof,32)))return;
        if(Ids.Contains(Entry.Id))return;
        if(Entry.Observer)
        {
            if(TeamParties.FindRef(Entry.Side)!=Entry.Party || ++Observers>NightRules::ObserverSlots)return;
        }
        else
        {
            if(Observers || Entry.AutoSub || ++Players>NightRules::HumanSlots ||
               ++TeamSizes.FindOrAdd(Entry.Side)>NightRules::SquadSize ||
               TeamParties.FindOrAdd(Entry.Side,Entry.Party)!=Entry.Party)return;
        }
        Ids.Add(Entry.Id);
        if(!UWardrobe::IsHouse(Entry.Skin))
        {
            FNightJob Costume=Inventory.FindRef(Entry.Skin);
            Costume.Id=Entry.Skin;
            Costume.Title=UNightBook::Clean(Str(V,TEXT("title")),32);
            Costume.Digest=Str(V,TEXT("digest"));Costume.Portrait=Str(V,TEXT("portrait"));
            if(Costume.Stage.IsEmpty() && Costume.Ownership.IsEmpty())Costume.Stage=TEXT("rival");
            if(!Hex(Costume.Digest,64) || !Hex(Costume.Portrait,64) || Costume.Title.IsEmpty())return;
            Remember(Costume);
        }
        Entry.Crowns=int(FMath::Clamp(Num(V,TEXT("crowns")),0.,1.e9));
        Entry.Opponent=ReadOpponent(Object(V,TEXT("return")));
        Roster.Add(MoveTemp(Entry));
    }
    if(!Roster.IsValidIndex(Index) || Roster[Index].Id!=Account)return;
    // A singleton playing against other parties is its own side.
    for(auto& Member:Roster)
    {
        if(!Member.Observer && TeamSizes.FindRef(Member.Side)>1)Member.Team=Member.Side;
    }
    MatchId=Id;
    MatchScreening=Flag(Match,TEXT("screening"));
    Slot=Index;
    Seats=MoveTemp(Roster);
    SquadsOpen=false;
    Ticket=Key;
    ReservedSkin=Seats[Slot].Skin;
    if(!Book->CanWear(ReservedSkin))
    {
        Failed(TEXT("The reserved skin is no longer available."));
        return;
    }
    Book->Select(ReservedSkin);
    if(Pilot.IsValid())
    {
        Pilot->Menu(ENightScreen::Network);
        Pilot->RosterChanged();
    }
    ReadyToHost=Flag(Match,TEXT("hosting"));
    // The reservation grants extra setup time to large, uncached casts.
    FormationSeconds=FMath::Clamp(int(Num(Match,TEXT("setupSeconds"),102.)),102,502);
    MatchedAt=FPlatformTime::Seconds();
    LastSkinCount=LastCrewCount=-1;
    // Random, per-room log reference. Never log a match id or its credentials.
    const int Trace=int(FMath::Clamp(Num(Match,TEXT("trace")),0.,999999999.));
    if(Trace)NightDiagnostics::Event("match trace",Trace);
    NightDiagnostics::Event("match reserved (slot, seats)",Slot,Seats.Num());
    Progress=TEXT("Checking player skins");
    Queued=false;
    NextSocial=0.;
    UE_LOG(LogTemp,Display,TEXT("Night reserved slot %d, humans %d, party %d"),Slot,Seats.Num(),Party.Num());
}

namespace
{
    bool HostLobby(UNightOnline& Service,ANightPilot& Local,ANightState& State)
    {
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightFreshHost")))return false;
#endif
        // A new standalone lobby already has precisely the island we will
        // host. Only use it before its first round. A lobby that has held
        // a solo game, practice or LAN session takes the normal map route.
        auto* World=Local.GetWorld();
        if(!World || World->WorldType!=EWorldType::Game || World->GetNetDriver() ||
           World->GetNetMode()!=NM_Standalone || !Local.IsLocalController() ||
           !Local.HasSeat || Local.ActiveRound || Local.GetPawn() || !Local.Book ||
           Local.Book->Committed() || Local.Book->PlayerId!=Local.User || Local.Book->Selected!=Local.Requested ||
           State.Phase!=ENightPhase::Lobby || State.BattleStart!=0 || State.Practice ||
           State.Field || !State.Match.IsEmpty() || !State.HostAddress.IsEmpty())return false;
        auto* Mode=World->GetAuthGameMode<ANightMode>();
        if(!Mode || Mode->Online || Mode->Match!=&State || Mode->Pilots.Num()!=1 ||
           Mode->Pilots[0]!=&Local || !Mode->Fighters.IsEmpty() ||
           !Service.Authorize(Local,Local.User,Local.Requested,Service.SeatProof()))return false;

        // Use the engine's normal driver and address checks. Only announce
        // a host to the relay on the next tick, after authenticated enrollment.
        auto* Game=World->GetGameInstance();
        const double Begin=FPlatformTime::Seconds();
        if(!Game || !Game->EnableListenServer(true) || World->GetNetMode()!=NM_ListenServer)return false;
        Mode->Online=true;
        Mode->Public.Reset();
        State.PublicPool.Reset();
        State.Roster.Reset();
        State.Phase=ENightPhase::Room;
        State.Started=NightRules::Now(World);
        Local.IsReady=Local.HasSeat=false;
        Local.HasAssets.Reset();
        Local.Menu(ENightScreen::Room);
        Local.RosterChanged();
        if(!Local.HasSeat || !State.FindSeat(Local.User))return false;
        UE_LOG(LogTemp,Display,TEXT("Night hosting prepared lobby in %.2f ms"),(FPlatformTime::Seconds()-Begin)*1000.);
        return true;
    }
}

bool UNightOnline::ResumingRelay() const
{
    return Tunnel && Tunnel->Reconnecting();
}

void UNightOnline::PumpSession(ANightPilot& Local,ANightState& State)
{
    const double Now=FPlatformTime::Seconds();
    if(!Failure.IsEmpty())
    {
        const FString Message=Failure;
        Failure.Reset();
        if(Matched())EndSession(Local.GetNetMode()!=NM_Standalone);
        Error(Message);
        return;
    }
    if(!Matched())return;
    if(Local.HostingOnly && Tunnel && !Tunnel->Error.IsEmpty())
    {
        // The relay closes the lease as soon as the last guest departs.
        EndSession(true);
        return;
    }
    if(State.Phase==ENightPhase::Results && StartedRound)
    {
        if(PendingExit || Local.HostingOnly || Observing()){EndSession(true);return;}
        Progress=TEXT("Match complete");
        return;
    }
    if(Tunnel && !Tunnel->Error.IsEmpty()){Failed(Tunnel->Error);return;}
    if(!StartedRound && Now-MatchedAt>FormationSeconds)
    {
        NightDiagnostics::Event("match formation timed out (seconds, crew)",FormationSeconds,State.Roster.Num());
        Failed(TEXT("Match timed out while forming the crew. Please queue again."));
        return;
    }
    if(!Tunnel)
    {
        int Ready=0;
        for(const auto& Member:Seats)
        {
            if(HasSyncedSkin(Member.Skin) &&
               (Member.Opponent.IsEmpty() || HasSyncedSkin(Member.Opponent)))++Ready;
        }
        if(LastSkinCount!=Ready)
        {
            LastSkinCount=Ready;
            NightDiagnostics::Event("player skins verified (ready, seats)",Ready,Seats.Num());
        }
        if(Ready<Seats.Num())
        {
            Progress=FString::Printf(TEXT("Checking player skins    %d / %d"),Ready,Seats.Num());
            return;
        }
        Tunnel=MakeShared<FNightTunnel>();
        if(!Tunnel->Open(Slot,Seats.Num(),MatchId,Ticket))
        {
            NightDiagnostics::Event("local relay initialization failed");
            Failed(Tunnel->Error.IsEmpty()?FString(TEXT("Could not open the local game connection.")):Tunnel->Error);
            return;
        }
        Ticket.Reset();
        Progress=TEXT("Connecting to the relay");
    }
    if(!Tunnel->Ready)return;
    if(!TravelIssued)
    {
        if(Slot!=0 && !ReadyToHost)
        {
            Progress=TEXT("Waiting for the host");
            return;
        }
        TravelIssued=true;
        TravelAt=Now;
        NightDiagnostics::Event("island travel (slot, ms after reservation)",Slot,FMath::RoundToInt((Now-MatchedAt)*1000.));
        Progress=TEXT("Opening Lantern Shoals");
        if(Slot==0)
        {
            if(!HostLobby(*this,Local,State))
                UGameplayStatics::OpenLevel(&Local,FName(TEXT("/Engine/Maps/Entry")),true,TEXT("listen"));
        }
        else
            Local.ClientTravel(FString::Printf(TEXT("127.0.0.1:%d"),Tunnel->PortOf(0)),TRAVEL_Absolute);
        return;
    }
    if(Local.GetNetMode()==NM_Standalone)
    {
        if(InGame || Now-TravelAt>41.)Failed(TEXT("Could not join the island. Rejoin from Multiplayer."));
        return;
    }
    if(!InGame)NightDiagnostics::Event("net driver ready (slot, travel ms)",Slot,FMath::RoundToInt((Now-TravelAt)*1000.));
    InGame=true;
    if(Slot==0 && !Announcing)
    {
        const auto* World=Local.GetWorld();
        auto* Driver=World?World->GetNetDriver():nullptr;
        const auto Address=Driver?Driver->GetLocalAddr():nullptr;
        if(!Address || Address->GetPort()<=0)return;
        if(!Tunnel->SetHost(Address->GetPort())){Failed(TEXT("The host couldn't open the island."));return;}
        Announcing=true;
        NightDiagnostics::Event("host announcing island");
        PartyAction(TEXT("hosting"));
    }
    if(State.Phase==ENightPhase::Room)
    {
        if(LastCrewCount!=State.Roster.Num())
        {
            LastCrewCount=State.Roster.Num();
            NightDiagnostics::Event("island joined (crew, seats)",LastCrewCount,Seats.Num());
        }
        Progress=FString::Printf(TEXT("Joining island    %d / %d"),State.Roster.Num(),Seats.Num());
        if(StartedRound){Failed(TEXT("A player left before launch. Your trial is safe."));return;}
        const auto* Seat=State.FindSeat(Account);
        if(!Seat)return;
        if(Slot!=0 && !Seat->Ready && !ReadySent)
        {
            ReadySent=true;
            Local.ServerReady(true);
        }
        if(Slot==0 && ReadyToHost && !LaunchIssued && State.Roster.Num()==Seats.Num() && Local.ReadyToStart())
        {
            LaunchIssued=true;
            Local.ServerStart();
        }
    }
    else if(State.Phase==ENightPhase::Countdown || State.OnIsland())
    {
        if(!StartedRound)NightDiagnostics::Event("match launched (seats, setup ms)",Seats.Num(),FMath::RoundToInt((Now-MatchedAt)*1000.));
        StartedRound=true;
        Progress=TEXT("Match in progress");
    }
}

// A relay slot is permanently closed after its reconnect grace period.
// Close just that transport and let Unreal run its ordinary pawn departure
// and logout path. A substitute still owns their own observer transport.
void UNightOnline::CloseDepartedGuests(const Json& Match)
{
    const TArray<TSharedPtr<FJsonValue>>* Departed=nullptr;
    if(!Match->TryGetArrayField(TEXT("departed"),Departed) || !Pilot.IsValid())return;
    auto* Mode=Pilot->GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Mode || !Mode->Online || !Mode->Match || Mode->Match->Match!=MatchId || !Mode->Match->OnIsland())return;
    TSet<FString> Gone;
    for(const auto& Item:*Departed)
    {
        double Index=0.;
        if(Item && Item->TryGetNumber(Index) && Index>=1 && Index<Seats.Num() && Index==int(Index))
            Gone.Add(Seats[int(Index)].Id);
    }
    for(ANightPilot* Guest:Mode->Pilots)
    {
        if(!IsValid(Guest) || Guest->IsLocalController() || !Guest->HasSeat || !Gone.Contains(Guest->User))continue;
        auto* Link=Guest->GetNetConnection();
        if(!Link || Link->GetConnectionState()!=USOCK_Open)continue;
        Guest->Retired=true;
        UE_LOG(LogTemp,Display,TEXT("Night relay confirmed guest departure"));
        Link->Close();
    }
}

void UNightOnline::Failed(const FString& Why)
{
    if(Failure.IsEmpty())
    {
        if(Matched())NightDiagnostics::Event("match failed (slot, ms after reservation)",Slot,FMath::RoundToInt((FPlatformTime::Seconds()-MatchedAt)*1000.));
        Failure=Why;
    }
}
void UNightOnline::ClearMatch()
{
    if(Tunnel)
    {
        UE_LOG(LogTemp,Display,TEXT("Night closed relay slot %d, datagrams out %llu in %llu"),Slot,Tunnel->Sent,Tunnel->Received);
        Tunnel->Close();
        Tunnel.Reset();
    }
    ReadyToHost=Announcing=ReadySent=LaunchIssued=StartedRound=TravelIssued=InGame=false;
    MatchedAt=TravelAt=FlushUntil=0.;
    PendingExit=false;
    Slot=INDEX_NONE;
    HostAway=false;
    MatchScreening=false;
    PlayingFor.Reset();MatchId.Reset();Ticket.Reset();Seats.Reset();ReservedSkin.Reset();Progress.Reset();
}
void UNightOnline::EndSession(bool Travel)
{
    if(!Matched())return;
    // Give the last reliable result RPCs time to reach teammates before closing
    // the host transport. A player who disconnected cannot hold the host here.
    auto* Local=Pilot.Get();
    auto* State=Local?Local->StateOfPlay():nullptr;
    if(Travel && StartedRound && Slot==0 && State && State->Phase==ENightPhase::Results)
    {
        const double Now=FPlatformTime::Seconds();
        if(!PendingExit)FlushUntil=Now+3.;
        bool WaitingForPeers=false;
        if(auto* Mode=Local->GetWorld()->GetAuthGameMode<ANightMode>())
            for(ANightPilot* Peer:Mode->Pilots)
                if(Peer && Peer!=Local && Peer->HasSeat && !Peer->Observer && Peer->ConfirmedTicket!=State->Match)
                    WaitingForPeers=true;
        if(Now<FlushUntil && (WaitingForPeers || (Saving() && !Auth.IsEmpty())))
        {
            if(!PendingExit)Local->Toast(TEXT("Saving the crew’s results…"),3.f);
            PendingExit=true;
            return;
        }
    }
    Departing=true;
    if(Pilot.IsValid() && Pilot->IsHost() && Book->Committed())
        if(auto* Mode=Pilot->GetWorld()->GetAuthGameMode<ANightMode>())Mode->Leave(Pilot.Get());
    if(Book->Committed())Book->Forfeit();
    if(SignedIn() && !Auth.IsEmpty())PartyAction(TEXT("finish"));
    ClearMatch();
    ReturnToParty=Travel;
    Departing=false;
    Refresh();
    if(Pilot.IsValid())
    {
        if(Travel)UGameplayStatics::OpenLevel(Pilot.Get(),FName(TEXT("/Engine/Maps/Entry")),true,TEXT(""));
        else Pilot->Menu(ENightScreen::Network);
    }
    if(Auth.IsEmpty())Reset(true);
}
