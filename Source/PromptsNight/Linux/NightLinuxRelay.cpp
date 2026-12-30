#include "NightLinuxRelay.h"
#include "../NightDiagnostics.h"
#include "../NightRemote.h"
#include "Interfaces/ISslCertificateManager.h"
#include "SslModule.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Http.h"
#include "Misc/ScopeExit.h"

THIRD_PARTY_INCLUDES_START
#include <curl/curl.h>
// The OpenSSL 1.1 opaque UI type conflicts with Unreal's UI namespace.
#define UI PKOpenSSLUI
#include <openssl/ssl.h>
#undef UI
#include <poll.h>
THIRD_PARTY_INCLUDES_END

namespace
{
    constexpr int MaxPacket=2049,MaxBuffered=8192;
    enum ERelayStep { Setup=1,Upgrade,Write,Read,Authorize,Backpressure,Closed };
    int Verify(int Ok,X509_STORE_CTX* Context)
    {
        if(Ok!=1)return 0;
        auto* Session=static_cast<SSL*>(X509_STORE_CTX_get_ex_data(Context,SSL_get_ex_data_X509_STORE_CTX_idx()));
        if(!Session)return 0;
        const auto* Manager=static_cast<const ISslCertificateManager*>(SSL_CTX_get_app_data(SSL_get_SSL_CTX(Session)));
        return Manager && Manager->VerifySslCertificates(Context,TEXT("promptknight.fun"))?1:0;
    }
    CURLcode Trust(CURL*,void* Context,void* Owner)
    {
        // Same trust roots and certificate policy as Unreal HTTP. curl also
        // verifies the endpoint hostname before a ticket can leave the client.
        auto* Ssl=static_cast<SSL_CTX*>(Context);
        if(!Ssl || !Owner)return CURLE_SSL_CERTPROBLEM;
        static_cast<ISslCertificateManager*>(Owner)->AddCertificatesToSslContext(Ssl);
        SSL_CTX_set_app_data(Ssl,Owner);
        SSL_CTX_set_verify(Ssl,SSL_VERIFY_PEER,Verify);
        return CURLE_OK;
    }
}

FNightLinuxRelay::~FNightLinuxRelay(){Close();}
bool FNightLinuxRelay::Connect(const FString& Target,const FString& Hello)
{
    if(Worker || Hello.IsEmpty() || Hello.Len()>MaxPacket)return false;
    // The development service can run only in a disposable loopback profile.
    const int Local=NightRemote::LocalPort();
    if(Target!=TEXT("wss://promptknight.fun/v1/relay") &&
       (!Local || Target!=FString::Printf(TEXT("ws://127.0.0.1:%d/v1/relay"),Local)))return false;
    Certificates=&FSslModule::Get().GetCertificateManager();
    Proxy=Local?FString():FPlatformHttp::GetConfiguredProxyAddress();
    Url=Target;
    const FTCHARToUTF8 Bytes(*Hello);
    Introduction.Append(reinterpret_cast<const uint8*>(Bytes.Get()),Bytes.Length());
    Worker.Reset(FRunnableThread::Create(this,TEXT("NightLinuxRelay"),512*1024,TPri_Normal));
    NightDiagnostics::Event("Linux relay curl (version, explicit proxy)",LIBCURL_VERSION_NUM,int(!Proxy.IsEmpty()));
    return Worker.IsValid();
}
void FNightLinuxRelay::Close()
{
    Stop();
    if(Worker)
    {
        Worker->WaitForCompletion();
        Worker.Reset();
    }
    if(Introduction.Num())FMemory::Memzero(Introduction.GetData(),Introduction.Num());
    Introduction.Empty();
    Incoming.Empty();
    Outgoing.Empty();
}
bool FNightLinuxRelay::Send(const uint8* Bytes,int32 Size)
{
    if(!Ready.Load() || Size<2 || Size>MaxPacket || OutCount.Load()>=MaxBuffered)return false;
    TArray<uint8> Packet;
    Packet.Append(Bytes,Size);
    ++OutCount;
    Outgoing.Enqueue(MoveTemp(Packet));
    return true;
}
bool FNightLinuxRelay::Receive(TArray<uint8>& Bytes)
{
    if(!Incoming.Dequeue(Bytes))return false;
    --InCount;
    return true;
}

uint32 FNightLinuxRelay::Fail(int Stage,int Code,int Http)
{
    Reason=Stage;Detail=Code;Response=Http;
    Failed.Store(true);
    return 1;
}
FString FNightLinuxRelay::CheckError() const
{
    const bool HasFailure=Failed.Load();
    if(!Reported && (HasFailure || Connected.Load()))
    {
        Reported=true;
        NightDiagnostics::Event("Linux relay elapsed ms (DNS, TCP)",DnsMs,TcpMs);
        NightDiagnostics::Event("Linux relay elapsed ms (TLS, upgrade)",TlsMs,UpgradeMs);
        NightDiagnostics::Event("Linux relay HTTP status",UpgradeStatus);
    }
    if(!HasFailure)return {};
    NightDiagnostics::Event("Linux relay failed (stage, curl)",Reason,Detail);
    if(Reason==Backpressure)return TEXT("Relay traffic backed up. Please rejoin.");
    if(Reason==Authorize)return TEXT("The relay did not accept the reservation.");
    if(Reason==Closed)return TEXT("The match connection closed.");
    if(Detail==CURLE_COULDNT_RESOLVE_HOST)return TEXT("Couldn’t find the relay. Check DNS and reconnect.");
    if(Detail==CURLE_COULDNT_RESOLVE_PROXY)return TEXT("Couldn’t reach your network proxy.");
    if(Detail==CURLE_PEER_FAILED_VERIFICATION || Detail==CURLE_SSL_CONNECT_ERROR || Detail==CURLE_SSL_CACERT_BADFILE)
        return TEXT("The secure connection to the relay failed. Check the system clock and network.");
    if(Detail==CURLE_OPERATION_TIMEDOUT)return TEXT("Timed out connecting to the relay. Check your connection.");
    if(Response>101)return FString::Printf(TEXT("The network declined the relay connection (HTTP %d)."),Response);
    return FString::Printf(TEXT("Relay connection failed (%d/%d). Please reconnect."),Reason,Detail);
}
uint32 FNightLinuxRelay::Run()
{
    CURL* Client=curl_easy_init();
    if(!Client)return Fail(Setup,CURLE_FAILED_INIT);
    ON_SCOPE_EXIT{curl_easy_cleanup(Client);};
    CURLM* Multi=curl_multi_init();
    if(!Multi)return Fail(Setup,CURLE_FAILED_INIT);
    ON_SCOPE_EXIT{curl_multi_cleanup(Multi);};
    CURLcode SetupCode=CURLE_OK;
    auto Set=[&](CURLoption Option,auto Value)
    {
        if(SetupCode==CURLE_OK)SetupCode=curl_easy_setopt(Client,Option,Value);
    };
    Set(CURLOPT_URL,TCHAR_TO_UTF8(*Url));
    Set(CURLOPT_NOSIGNAL,1L);
    Set(CURLOPT_CONNECT_ONLY,2L);
    Set(CURLOPT_HTTP_VERSION,long(CURL_HTTP_VERSION_1_1));
    Set(CURLOPT_TCP_NODELAY,1L);
    Set(CURLOPT_CONNECTTIMEOUT_MS,11000L);
    Set(CURLOPT_TIMEOUT_MS,12000L);
    Set(CURLOPT_FOLLOWLOCATION,0L);
    Set(CURLOPT_SSL_VERIFYHOST,2L);
    Set(CURLOPT_SSL_VERIFYPEER,1L);
    Set(CURLOPT_CAINFO,static_cast<const char*>(nullptr));
    Set(CURLOPT_SSL_CTX_FUNCTION,&Trust);
    Set(CURLOPT_SSL_CTX_DATA,Certificates);
    // Never proxy local fixture traffic. For the real relay honor the game's
    // proxy preference or let curl use its normal environment settings.
    if(Url.StartsWith(TEXT("ws://")) || !Proxy.IsEmpty())Set(CURLOPT_PROXY,TCHAR_TO_UTF8(*Proxy));
    if(SetupCode!=CURLE_OK)return Fail(Setup,SetupCode);
    if(curl_multi_add_handle(Multi,Client)!=CURLM_OK)return Fail(Setup,CURLE_FAILED_INIT);
    ON_SCOPE_EXIT{curl_multi_remove_handle(Multi,Client);};
    // Retain the connect-only handle in the multi for the socket lifetime.
    while(!Stopping.Load())
    {
        int Running=0;
        if(curl_multi_perform(Multi,&Running)!=CURLM_OK)return Fail(Upgrade,CURLE_FAILED_INIT);
        if(!Running)
        {
            int Remaining=0;
            const auto* Message=curl_multi_info_read(Multi,&Remaining);
            long Status=0;
            curl_easy_getinfo(Client,CURLINFO_RESPONSE_CODE,&Status);
            const auto Millis=[&](CURLINFO Key)
            {
                curl_off_t Time=0;
                curl_easy_getinfo(Client,Key,&Time);
                return int((Time+500)/1000);
            };
            DnsMs=Millis(CURLINFO_NAMELOOKUP_TIME_T);
            TcpMs=Millis(CURLINFO_CONNECT_TIME_T);
            TlsMs=Millis(CURLINFO_APPCONNECT_TIME_T);
            UpgradeMs=Millis(CURLINFO_TOTAL_TIME_T);
            UpgradeStatus=int(Status);
            if(!Message || Message->msg!=CURLMSG_DONE || Message->data.result!=CURLE_OK || Status!=101)
                return Fail(Upgrade,Message && Message->msg==CURLMSG_DONE?Message->data.result:CURLE_WEIRD_SERVER_REPLY,int(Status));
            break;
        }
        if(curl_multi_poll(Multi,nullptr,0,25,nullptr)!=CURLM_OK)return Fail(Upgrade,CURLE_RECV_ERROR);
    }
    if(Stopping.Load())return 0;
    curl_socket_t FD=CURL_SOCKET_BAD;
    if(curl_easy_getinfo(Client,CURLINFO_ACTIVESOCKET,&FD)!=CURLE_OK || FD==CURL_SOCKET_BAD)return Fail(Upgrade,CURLE_COULDNT_CONNECT);
    Connected.Store(true);
    bool SendingHello=true;
    TArray<uint8> Pending=MoveTemp(Introduction),Frame;
    ON_SCOPE_EXIT{if(SendingHello && Pending.Num())FMemory::Memzero(Pending.GetData(),Pending.Num());};
    int Offset=0;
    // Bound each burst in both directions. Pings and pongs belong to curl.
    while(!Stopping.Load())
    {
        bool Blocked=false;
        for(int I=0;I<128;++I)
        {
            if(Pending.IsEmpty())
            {
                if(!Outgoing.Dequeue(Pending))break;
                --OutCount;
            }
            size_t N=0;
            const auto R=curl_ws_send(Client,Pending.GetData()+Offset,Pending.Num()-Offset,&N,0,
                                      SendingHello?CURLWS_TEXT:CURLWS_BINARY);
            if(R==CURLE_AGAIN){Blocked=true;break;}
            if(R!=CURLE_OK || N>size_t(Pending.Num()-Offset))return Fail(Write,R);
            Offset+=int(N);
            if(Offset<Pending.Num()){Blocked=true;break;}
            if(SendingHello)FMemory::Memzero(Pending.GetData(),Pending.Num());
            SendingHello=false;
            Pending.Reset();
            Offset=0;
        }
        bool Drained=false;
        for(int I=0;I<256;++I)
        {
            uint8 Temp[MaxPacket];
            size_t Size=0;
            const curl_ws_frame* Part=nullptr;
            const auto R=curl_ws_recv(Client,Temp,sizeof(Temp),&Size,&Part);
            if(R==CURLE_AGAIN){Drained=true;break;}
            if(R!=CURLE_OK || !Part)return Fail(Read,R);
            if(Part->flags&CURLWS_CLOSE)return Fail(Closed,0);
            if(Part->flags&(CURLWS_PING|CURLWS_PONG))continue;
            if(Frame.Num()+Size>MaxPacket || Part->bytesleft>MaxPacket)return Fail(Read,CURLE_TOO_LARGE);
            const bool Hello=!Ready.Load();
            if(!(Part->flags&(Hello?CURLWS_TEXT:CURLWS_BINARY)))return Fail(Authorize,0);
            Frame.Append(Temp,int(Size));
            if(Part->bytesleft || (Part->flags&CURLWS_CONT))continue;
            if(Hello)
            {
                if(Frame.Num()!=5 || FMemory::Memcmp(Frame.GetData(),"ready",5))return Fail(Authorize,0);
                Ready.Store(true);
                Frame.Reset();
            }
            else
            {
                if(Frame.Num()<2)return Fail(Read,CURLE_WEIRD_SERVER_REPLY);
                if(InCount.Load()>=MaxBuffered)return Fail(Backpressure,0);
                ++InCount;
                Incoming.Enqueue(MoveTemp(Frame));
            }
        }
        if(!Drained || (!Blocked && OutCount.Load()>0))continue;
        pollfd Watch{FD,short(POLLIN|(Blocked?POLLOUT:0)),0};
        const int Result=poll(&Watch,1,2);
        if(Result<0 && errno!=EINTR)return Fail(Read,CURLE_RECV_ERROR);
        if(Result>0 && (Watch.revents&(POLLERR|POLLHUP|POLLNVAL)) && !(Watch.revents&POLLIN))return Fail(Closed,0);
    }
    return 0;
}
