#pragma once
#include "CoreMinimal.h"
#include "Containers/Ticker.h"

class FInternetAddr;
class FSocket;
#if PLATFORM_LINUX
class FNightLinuxRelay;
#else
class IWebSocket;
#endif

// UE's normal net driver speaks datagrams only to the loopback sockets.
// On the wire a reservation slot replaces the network address.
class FNightTunnel final : public TSharedFromThis<FNightTunnel>
{
public:
    ~FNightTunnel();
    bool Open(int MySlot,int Count,const FString& Match,const FString& Ticket);
    void Close();
    bool SetHost(int Port);
    int PortOf(int Remote) const;
    int GuestAt(int Port) const;
    bool Reconnecting() const {return RecoverUntil>0. && Error.IsEmpty();}
    bool Ready=false;
    FString Error;
    uint64 Sent=0,Received=0;
private:
    struct FRoute
    {
        FSocket* Socket=nullptr;
        TSharedPtr<FInternetAddr> Peer;
        int Port=0;
    };
    bool OpenWire();
    void CloseWire();
    void Interrupted(const FString& Message,bool Finished);
    void Connected();
    void Greeting(const FString& Text);
    void ConnectionError(const FString& Reason);
    void Closed(int Code,const FString& Reason,bool Clean);
    void Data(const void* Bytes,SIZE_T Size,bool Last);
    bool Tick(float Dt);
#if PLATFORM_LINUX
    TSharedPtr<FNightLinuxRelay> Socket;
    bool Notified=false;
#else
    TSharedPtr<IWebSocket> Socket;
#endif
    FTSTicker::FDelegateHandle Ticker;
    FString Introduction;
    double ConnectUntil=0.,NextReport=0.;
    uint64 CheckSent=0,CheckReceived=0;
    bool Stalled=false;
    // The authenticated socket can be replaced without changing UE's UDP
    // endpoints or the net driver's packet/ack state.
    bool Ended=false;
    double RecoverUntil=0.,TryAt=0.;
    int Retries=0;
    int Slot=0;
    TArray<FRoute> Routes;
    TArray<uint8> Frame;
};
