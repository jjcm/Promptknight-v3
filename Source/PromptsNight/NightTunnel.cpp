#include "NightTunnel.h"
#include "NightRemote.h"
#include "NightDiagnostics.h"
#include "Misc/ConfigCacheIni.h"
#include "Modules/ModuleManager.h"
#include "NightRules.h"
#include "WebSocketsModule.h"
#include "IWebSocket.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "IPAddress.h"

FNightTunnel::~FNightTunnel(){Close();}

bool FNightTunnel::Open(int MySlot,int Count,const FString& Match,const FString& Ticket)
{
    using namespace NightRemote;
    ISocketSubsystem* S=ISocketSubsystem::Get();
    if(!S || Socket || MySlot<0 || MySlot>=Count || Count>NightRules::HumanSlots ||
       !Hex(Match,32) || !Hex(Ticket,64))return false;
#if PLATFORM_LINUX
    // StartProcessingWebSocket, Send and Close all call WakeService. In
    // UE 5.9 polling mode that function returns without touching the context.
    bool Poll=false;
    if(!GConfig || !GConfig->GetBool(TEXT("WebSockets.LibWebSockets"),TEXT("bPollService"),Poll,GEngineIni) || !Poll)
    {
        NightDiagnostics::Event("relay missing Linux polling config");
        Error=TEXT("The relay requires Linux polling mode. Check your installation.");
        return false;
    }
#endif
    if(IsEngineExitRequested())return false;
    Slot=MySlot;
    Ended=false;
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
    const int LocalPortNumber=NightRemote::LocalPort();
    const FString Target=LocalPortNumber?
        FString::Printf(TEXT("ws://127.0.0.1:%d/v1/relay"),LocalPortNumber):TEXT("wss://promptknight.fun/v1/relay");
    Socket=FWebSocketsModule::Get().CreateWebSocket(Target);
    Socket->OnConnected().AddSP(this,&FNightTunnel::Connected);
    Socket->OnConnectionError().AddSP(this,&FNightTunnel::ConnectionError);
    Socket->OnClosed().AddSP(this,&FNightTunnel::Closed);
    Socket->OnMessage().AddSP(this,&FNightTunnel::Greeting);
    Socket->OnBinaryMessage().AddSP(this,&FNightTunnel::Data);
    Ticker=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSP(this,&FNightTunnel::Tick));
    ConnectUntil=FPlatformTime::Seconds()+15.;
    NightDiagnostics::Event("relay connecting (slot, seats)",Slot,Count);
    Socket->Connect();
    return true;
}

void FNightTunnel::Close()
{
    if(Ticker.IsValid()){FTSTicker::GetCoreTicker().RemoveTicker(Ticker);Ticker.Reset();}
    Ready=false;
    ConnectUntil=0.;
    if(Socket)
    {
        NightDiagnostics::Event("relay closed (sent, received)",int32(Sent),int32(Received));
        Socket->OnConnected().RemoveAll(this);
        Socket->OnConnectionError().RemoveAll(this);
        Socket->OnClosed().RemoveAll(this);
        Socket->OnMessage().RemoveAll(this);
        Socket->OnBinaryMessage().RemoveAll(this);
        // A closed/failed socket has already left its service. Do not
        // enqueue another close or revive the module during shutdown.
        if(!Ended && FModuleManager::Get().IsModuleLoaded(TEXT("WebSockets")) && !IsEngineExitRequested())
            Socket->Close();
        Ended=true;
        Socket.Reset();
    }
    if(auto* S=ISocketSubsystem::Get())
        for(auto& Route:Routes)if(Route.Socket)
        {
            Route.Socket->Close();
            S->DestroySocket(Route.Socket);
            Route.Socket=nullptr;
        }
    Routes.Reset();
    Introduction.Reset();Frame.Reset();
    Ready=false;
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
    if(!Socket || Ended || !Error.IsEmpty())return;
    NightDiagnostics::Event("relay connected");
    if(!Introduction.IsEmpty())Socket->Send(Introduction);
    Introduction.Reset();
}
void FNightTunnel::Greeting(const FString& Text)
{
    if(!Socket || Ended || !Error.IsEmpty())return;
    if(Text==TEXT("ready") && !Ready)
    {
        Ready=true;
        ConnectUntil=0.;
        NightDiagnostics::Event("relay ready");
        UE_LOG(LogTemp,Display,TEXT("Night relay authorized slot %d of %d"),Slot,Routes.Num());
    }
    else Error=TEXT("Unexpected response from the game relay.");
}
void FNightTunnel::Closed(int Code,const FString& Reason,bool Clean)
{
    Ended=true;
    Ready=false;
    NightDiagnostics::Event("relay disconnected (code, clean)",Code,int32(Clean));
    if(Error.IsEmpty())Error=TEXT("The match connection closed.");
}
void FNightTunnel::ConnectionError(const FString& Reason)
{
    Ended=true;
    Ready=false;
    NightDiagnostics::Event("relay connection error");
    Error=TEXT("Could not connect to the match relay.");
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
            if(Route.Socket->SendTo(Frame.GetData()+1,Frame.Num()-1,Wrote,*Route.Peer))++Received;
        }
    }
    Frame.Reset();
}

bool FNightTunnel::Tick(float Dt)
{
    if(Ended || !Socket || !Error.IsEmpty())return true;
    if(!Ready)
    {
        if(ConnectUntil>0. && FPlatformTime::Seconds()>=ConnectUntil)
        {
            NightDiagnostics::Event("relay handshake timed out");
            Error=TEXT("The relay didn’t respond. Please try joining again.");
        }
        return true;
    }
    if(!Socket->IsConnected())
    {
        Error=TEXT("The match connection closed.");
        return true;
    }
    auto* S=ISocketSubsystem::Get();
    if(!S)return true;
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
            Socket->Send(Buffer,Read+1,true);
            ++Sent;
        }
    }
    return true;
}
