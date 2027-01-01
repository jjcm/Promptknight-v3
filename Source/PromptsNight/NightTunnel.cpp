#include "NightTunnel.h"
#include "NightRemote.h"
#include "NightRules.h"
#include "NightDiagnostics.h"
#if PLATFORM_LINUX
#include "Linux/NightLinuxRelay.h"
#else
#include "Modules/ModuleManager.h"
#include "WebSocketsModule.h"
#include "IWebSocket.h"
#endif
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "IPAddress.h"

namespace
{
    // The service keeps a lost seat for 20s. Leave headroom for its clock,
    // the final round trip, and the game driver's own connection timeout.
    constexpr double ResumeWindow=17.;
}

FNightTunnel::~FNightTunnel(){Close();}

bool FNightTunnel::Open(int MySlot,int Count,const FString& Match,const FString& Ticket)
{
    using namespace NightRemote;
    ISocketSubsystem* S=ISocketSubsystem::Get();
    if(!S || Socket || MySlot<0 || MySlot>=Count || Count>NightRules::HumanSlots ||
       !Hex(Match,32) || !Hex(Ticket,64))return false;
    if(IsEngineExitRequested())return false;
    Slot=MySlot;
    Ended=Stalled=false;
    Sent=Received=CheckSent=CheckReceived=0;
    NextReport=0.;
    Error.Reset();
    Routes.SetNum(Count);
    for(int I=0;I<Count;++I)
    {
        if(I==Slot || (Slot && I))continue;
        auto& Route=Routes[I];
        Route.Socket=S->CreateSocket(NAME_DGram,TEXT("PromptKnight loopback"),FNetworkProtocolTypes::IPv4);
        if(!Route.Socket)return false;
        auto Bind=S->CreateInternetAddr();
        bool Valid=false;
        Bind->SetIp(TEXT("127.0.0.1"),Valid);
        Bind->SetPort(0);
        int Effective=0;
        Route.Socket->SetReceiveBufferSize(1024*1024,Effective);
        Route.Socket->SetSendBufferSize(1024*1024,Effective);
        if(!Valid || !Route.Socket->Bind(*Bind) || !Route.Socket->SetNonBlocking())return false;
        Route.Port=Route.Socket->GetPortNo();
        if(Route.Port<1)return false;
    }
    auto Hello=New();
    Hello->SetStringField(TEXT("match"),Match);
    Hello->SetNumberField(TEXT("slot"),Slot);
    Hello->SetStringField(TEXT("ticket"),Ticket);
    Introduction=Encode(Hello);
    NightDiagnostics::Event("relay connecting (slot, seats)",Slot,Count);
    if(!OpenWire())return false;
    Ticker=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSP(this,&FNightTunnel::Tick));
    return true;
}

bool FNightTunnel::OpenWire()
{
    Ended=false;
    Frame.Reset();
    const double Now=FPlatformTime::Seconds();
    ConnectUntil=Reconnecting()?FMath::Min(Now+4.,RecoverUntil):Now+15.;
    const int LocalPortNumber=NightRemote::LocalPort();
    const FString Target=LocalPortNumber?
        FString::Printf(TEXT("ws://127.0.0.1:%d/v1/relay"),LocalPortNumber):TEXT("wss://promptknight.fun/v1/relay");
#if PLATFORM_LINUX
    Socket=MakeShared<FNightLinuxRelay>();
    Notified=false;
    if(!Socket->Connect(Target,Introduction)){Interrupted(TEXT("Couldn’t start the Linux relay."),true);return Error.IsEmpty();}
#else
    Socket=FWebSocketsModule::Get().CreateWebSocket(Target);
    Socket->OnConnected().AddSP(this,&FNightTunnel::Connected);
    Socket->OnConnectionError().AddSP(this,&FNightTunnel::ConnectionError);
    Socket->OnClosed().AddSP(this,&FNightTunnel::Closed);
    Socket->OnMessage().AddSP(this,&FNightTunnel::Greeting);
    Socket->OnBinaryMessage().AddSP(this,&FNightTunnel::Data);
    Socket->Connect();
#endif
    return true;
}

void FNightTunnel::CloseWire()
{
    Ready=false;
    ConnectUntil=0.;
    if(Socket)
    {
#if PLATFORM_LINUX
        Socket->Close();
#else
        Socket->OnConnected().RemoveAll(this);
        Socket->OnConnectionError().RemoveAll(this);
        Socket->OnClosed().RemoveAll(this);
        Socket->OnMessage().RemoveAll(this);
        Socket->OnBinaryMessage().RemoveAll(this);
        // A closed/failed socket has already left its service. Do not
        // enqueue another close or revive the module during shutdown.
        if(!Ended && FModuleManager::Get().IsModuleLoaded(TEXT("WebSockets")) && !IsEngineExitRequested())
            Socket->Close();
#endif
        Ended=true;
        Socket.Reset();
    }
    Frame.Reset();
}

void FNightTunnel::Close()
{
    if(Ticker.IsValid()){FTSTicker::GetCoreTicker().RemoveTicker(Ticker);Ticker.Reset();}
    if(Socket || RecoverUntil>0.)NightDiagnostics::Event("relay closed (sent, received)",int32(Sent),int32(Received));
    CloseWire();
    RecoverUntil=TryAt=0.;
    Retries=0;
    if(auto* S=ISocketSubsystem::Get())
        for(auto& Route:Routes)if(Route.Socket)
        {
            Route.Socket->Close();
            S->DestroySocket(Route.Socket);
            Route.Socket=nullptr;
        }
    Routes.Reset();
    if(!Introduction.IsEmpty())FMemory::Memzero(Introduction.GetCharArray().GetData(),Introduction.GetCharArray().Num()*sizeof(TCHAR));
    Introduction.Empty();
}

int FNightTunnel::PortOf(int Remote) const
{
    return Routes.IsValidIndex(Remote)?Routes[Remote].Port:0;
}
int FNightTunnel::GuestAt(int Port) const
{
    if(Slot!=0 || Port<=0)return INDEX_NONE;
    return Routes.IndexOfByPredicate([Port](const FRoute& R){return R.Socket && R.Port==Port;});
}

bool FNightTunnel::SetHost(int Port)
{
    if(Slot!=0 || Port<1 || Port>65535)return false;
    auto* S=ISocketSubsystem::Get();
    for(int I=1;I<Routes.Num();++I)
    {
        auto Address=S->CreateInternetAddr();
        bool Valid=false;
        Address->SetIp(TEXT("127.0.0.1"),Valid);
        if(!Valid)return false;
        Address->SetPort(Port);
        Routes[I].Peer=Address;
    }
    return true;
}
void FNightTunnel::Connected()
{
    if(!Socket || Ended || TryAt>0. || !Error.IsEmpty())return;
    NightDiagnostics::Event("relay connected");
#if !PLATFORM_LINUX
    if(!Introduction.IsEmpty())Socket->Send(Introduction);
#endif
}
void FNightTunnel::Greeting(const FString& Text)
{
    if(!Socket || Ended || TryAt>0. || !Error.IsEmpty())return;
    if(Text==TEXT("ready") && !Ready)
    {
        if(Reconnecting())
        {
            NightDiagnostics::Event("relay resumed (attempt, ms)",Retries,FMath::RoundToInt((FPlatformTime::Seconds()-(RecoverUntil-ResumeWindow))*1000.));
            UE_LOG(LogTemp,Display,TEXT("Night relay resumed slot %d on attempt %d"),Slot,Retries);
            RecoverUntil=TryAt=0.;
            Retries=0;
            Stalled=true;
        }
        Ready=true;
        ConnectUntil=0.;
        NextReport=FPlatformTime::Seconds()+5.;
        NightDiagnostics::Event("relay ready");
        UE_LOG(LogTemp,Display,TEXT("Night relay authorized slot %d of %d"),Slot,Routes.Num());
    }
    else Error=TEXT("Unexpected response from the game relay.");
}
void FNightTunnel::Interrupted(const FString& Message,bool Finished)
{
    if(TryAt>0.){Ended|=Finished;return;}
    if(!Socket || Ended || !Error.IsEmpty())return;
    Ended=Finished;
    const bool Established=Ready;
    Ready=false;
    if((!Established && !Reconnecting()) || IsEngineExitRequested())
    {
        Error=Message;
        return;
    }
    const double Now=FPlatformTime::Seconds();
    if(!Reconnecting())
    {
        RecoverUntil=Now+ResumeWindow;
        NightDiagnostics::Event("relay interrupted (slot, received)",Slot,int32(Received));
    }
    // Don't destroy a WebSocket on its own callback stack. The ticker
    // detaches the callbacks and creates a fresh transport on a later frame.
    TryAt=Now+FMath::Min(.2*(1<<FMath::Min(Retries,4)),2.);
}
void FNightTunnel::Closed(int Code,const FString& Reason,bool Clean)
{
    NightDiagnostics::Event("relay disconnected (code, clean)",Code,int32(Clean));
    if(Code==1000 || Code==1008)
    {
        Ended=true;
        Ready=false;
        if(Error.IsEmpty())Error=TEXT("The match connection closed.");
        return;
    }
    Interrupted(TEXT("The match connection closed."),true);
}
void FNightTunnel::ConnectionError(const FString& Reason)
{
    NightDiagnostics::Event("relay connection error");
    Interrupted(TEXT("Could not connect to the match relay."),true);
}
void FNightTunnel::Data(const void* Bytes,SIZE_T Size,bool Last)
{
    if(!Ready || !Error.IsEmpty())return;
    if(Size>2049 || Size+Frame.Num()>2049){Error=TEXT("Invalid game packet.");return;}
    Frame.Append(static_cast<const uint8*>(Bytes),int32(Size));
    if(!Last)return;
    if(Frame.Num()>=2 && Routes.IsValidIndex(Frame[0]))
    {
        auto& Route=Routes[Frame[0]];
        if(Route.Socket && Route.Peer)
        {
            int Wrote=0;
            if(Route.Socket->SendTo(Frame.GetData()+1,Frame.Num()-1,Wrote,*Route.Peer))
            {
                if(!Received)NightDiagnostics::Event("relay first inbound (seat, bytes)",Frame[0],Wrote);
                ++Received;
            }
        }
    }
    Frame.Reset();
}

bool FNightTunnel::Tick(float Dt)
{
    if(!Error.IsEmpty() || IsEngineExitRequested())return true;
    const double Now=FPlatformTime::Seconds();
    if(Reconnecting())
    {
        if(Now>=RecoverUntil)
        {
            NightDiagnostics::Event("relay resume timed out (slot, attempts)",Slot,Retries);
            Error=TEXT("Couldn’t reconnect to the match in time.");
            CloseWire();
            return true;
        }
        // Never replay the inputs or snapshots from the outage in a burst.
        // UE retransmits its reliable bunches using the same net driver.
        uint8 Drop[2050];
        for(auto& Route:Routes)if(Route.Socket)
        {
            int N=0;
            for(int Budget=0;Budget<160 && Route.Socket->Recv(Drop,sizeof(Drop),N) && N>0;++Budget){}
        }
        if(TryAt>0.)
        {
            CloseWire();
            if(Now<TryAt)return true;
            TryAt=0.;
            ++Retries;
            NightDiagnostics::Event("relay resuming (slot, attempt)",Slot,Retries);
            OpenWire();
            return true;
        }
    }
    if(Ended || !Socket)return true;
#if PLATFORM_LINUX
    if(!Notified && Socket->IsConnected()){Notified=true;Connected();}
    if(!Ready && Socket->IsReady())Greeting(TEXT("ready"));
    if(Ready)
    {
        TArray<uint8> Packet;
        while(Socket->Receive(Packet))Data(Packet.GetData(),Packet.Num(),true);
    }
    const FString Problem=Socket->CheckError();
    if(!Problem.IsEmpty()){Interrupted(Problem,true);return true;}
#endif
    if(!Ready)
    {
        if(ConnectUntil>0. && FPlatformTime::Seconds()>=ConnectUntil)
        {
            NightDiagnostics::Event("relay handshake timed out (connected, seat)",int(Socket->IsConnected()),Slot);
            Interrupted(TEXT("The relay didn’t respond. Please try joining again."),false);
        }
        return true;
    }
    if(!Socket->IsConnected())
    {
        Interrupted(TEXT("The match connection closed."),false);
        return true;
    }
    auto* S=ISocketSubsystem::Get();
    if(!S)return true;
    // The first five seconds separate an idle host from a guest that never
    // sent a UE handshake. Afterwards only record stalls and recovery.
    if(Now>=NextReport)
    {
        const int32 Tx=int32(Sent-CheckSent),Rx=int32(Received-CheckReceived);
        const bool Idle=!Tx || !Rx;
        if(Idle || Stalled || (!CheckSent && !CheckReceived))
            NightDiagnostics::Event(Idle?"relay quiet (sent, received)":"relay flowing (sent, received)",Tx,Rx);
        Stalled=Idle;
        CheckSent=Sent;CheckReceived=Received;
        NextReport=Now+15.;
    }
    auto From=S->CreateInternetAddr();
    uint8 Buffer[2050];
    for(int I=0;I<Routes.Num();++I)
    {
        auto& Route=Routes[I];
        if(!Route.Socket || (!Route.Peer && Slot==0))continue;
        Buffer[0]=uint8(I);
        for(int Budget=0;Budget<160;++Budget)
        {
            int Read=0;
            if(!Route.Socket->RecvFrom(Buffer+1,2049,Read,*From))break;
            if(Read<=0)break;
            if(Read>2048 || From->ToString(false)!=TEXT("127.0.0.1") || From->GetPort()<=0)continue;
            if(!Route.Peer && Slot>0)
            {
                // The client net driver sends the opening handshake from
                // its ephemeral local port. Pin it for the full connection.
                auto Peer=S->CreateInternetAddr();
                bool Valid=false;
                Peer->SetIp(TEXT("127.0.0.1"),Valid);
                if(!Valid)continue;
                Peer->SetPort(From->GetPort());
                Route.Peer=Peer;
            }
            if(!Route.Peer || Route.Peer->GetPort()!=From->GetPort())continue;
#if PLATFORM_LINUX
            if(!Socket->Send(Buffer,Read+1))
            {
                NightDiagnostics::Event("relay send queue full");
                Interrupted(TEXT("Relay traffic backed up. Please rejoin."),false);
                return true;
            }
#else
            Socket->Send(Buffer,Read+1,true);
#endif
            if(!Sent)NightDiagnostics::Event("relay first outbound (seat, bytes)",I,Read);
            ++Sent;
        }
    }
    return true;
}
