#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"

class ISslCertificateManager;

// Keep one owner for the curl handles, including during map travel and teardown.
// The game thread only hands over complete packets. No callbacks into a dying world.
class FNightLinuxRelay final : private FRunnable
{
public:
    ~FNightLinuxRelay();
    bool Connect(const FString& Target,const FString& Hello);
    bool Send(const uint8* Bytes,int32 Size);
    bool Receive(TArray<uint8>& Bytes);
    bool IsConnected() const {return Connected.Load();}
    bool IsReady() const {return Ready.Load();}
    FString CheckError() const;
    void Close();

private:
    virtual uint32 Run() override;
    virtual void Stop() override {Stopping.Store(true);}
    uint32 Fail(int Stage,int Code,int Http=0);

    const ISslCertificateManager* Certificates=nullptr;
    FString Url,Proxy;
    TUniquePtr<FRunnableThread> Worker;
    TArray<uint8> Introduction;
    TQueue<TArray<uint8>> Incoming,Outgoing;
    TAtomic<int32> InCount{0},OutCount{0};
    TAtomic<bool> Connected{false},Ready{false},Stopping{false},Failed{false};
    // Publish connection milestones once, before Connected or Failed.
    int DnsMs=0,TcpMs=0,TlsMs=0,UpgradeMs=0,UpgradeStatus=0;
    mutable bool Reported=false;
    int Reason=0,Detail=0,Response=0;
};
