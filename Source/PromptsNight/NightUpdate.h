#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NightUpdate.generated.h"

// The release helper owns files and verification. This reader consumes
// bounded status lines and can only request an install from the idle lobby.
UCLASS()
class UNightUpdate final : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Deinitialize() override;
    void Confirm();
    void Pump(bool Idle);
    void Upgrade();
    bool Available()const{return State==TEXT("ready");}
    bool MayInstall()const{return Available() && !Installing && !Worker.IsValid();}
    bool Manual()const{return State==TEXT("manual") || State==TEXT("rollback");}
    bool Downloading()const{return State==TEXT("download") || State==TEXT("verify");}
    bool Installing=false,Closing=false;
    float Progress=0;
    FString State,Target;
private:
    FString Executable() const;
    bool Start(bool Apply);
    void Close();
    void Lines();
    FProcHandle Worker;
    void* Pipe=nullptr;
    double CheckAt=0;
    FString Pending;
    bool Confirmed=false,Simulated=false,Delivered=false;
};
