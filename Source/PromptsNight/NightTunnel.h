#pragma once
#include "CoreMinimal.h"
#include "Containers/Ticker.h"

class FInternetAddr;
class FSocket;
class IWebSocket;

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
    void Connected();
    void Greeting(const FString& Text);
    void ConnectionError(const FString& Reason);
    void Closed(int Code,const FString& Reason,bool Clean);
    void Data(const void* Bytes,SIZE_T Size,bool Last);
    bool Tick(float Dt);
    TSharedPtr<IWebSocket> Socket;
    FTSTicker::FDelegateHandle Ticker;
    FString Introduction;
    double ConnectUntil=0.;
    bool Ended=false;
    int Slot=0;
    TArray<FRoute> Routes;
    TArray<uint8> Frame;
};
