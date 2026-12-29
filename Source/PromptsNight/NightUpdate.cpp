#include "NightUpdate.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FString UNightUpdate::Executable() const
{
#if UE_BUILD_SHIPPING && (PLATFORM_MAC || PLATFORM_LINUX || PLATFORM_WINDOWS)
    FString Dir=FPaths::GetPath(FPlatformProcess::ExecutablePath());
#if PLATFORM_WINDOWS
    // The stable launcher stays outside Game so a running updater can
    // replace the entire cooked payload after the player exits.
    FPaths::NormalizeDirectoryName(Dir);
    for(int I=0;I<4;++I)Dir=FPaths::GetPath(Dir);
    const FString Program=Dir/TEXT("PromptKnight.exe");
#else
#if PLATFORM_MAC
    Dir=FPaths::GetPath(Dir)/TEXT("Helpers");
#else
    for(int I=0;I<3;++I)Dir=FPaths::GetPath(Dir);
#endif
    const FString Program=Dir/TEXT("PromptKnightUpdate");
#endif
    if(IFileManager::Get().FileExists(*Program))return Program;
#endif
    return {};
}

void UNightUpdate::Confirm()
{
    if(Confirmed)return;
    Confirmed=true;
    FString Nonce;
    if(!FParse::Value(FCommandLine::Get(),TEXT("NightUpdateReceipt="),Nonce) || Nonce.Len()!=32)return;
    for(TCHAR Letter:Nonce)if(!FChar::IsHexDigit(Letter))return;
    const FString Path=Executable();
    if(Path.IsEmpty())return;
    FString Args=TEXT("-confirm ")+Nonce;
#if PLATFORM_WINDOWS
    Args=TEXT("-pk-update ")+Args;
#endif
    auto Ack=FPlatformProcess::CreateProc(*Path,*Args,true,true,true,nullptr,0,nullptr,nullptr);
    if(Ack.IsValid())FPlatformProcess::CloseProc(Ack);
}

bool UNightUpdate::Start(bool Apply)
{
    const FString Path=Executable();
    if(Path.IsEmpty())return false;
    void* Output=nullptr;
    if(!FPlatformProcess::CreatePipe(Pipe,Output))return false;
    FString Args;
    if(Apply)
    {
        Args=FString::Printf(TEXT("-install %u"),FPlatformProcess::GetCurrentProcessId());
        // Keep an explicit rendering override that was necessary to reach
        // this lobby. Never forward the whole command line, a login token,
        // a former receipt or a map URL to the restarted game.
        const TCHAR* Cmd=FCommandLine::Get();
        for(const TCHAR* Mode:{TEXT("windowed"),TEXT("fullscreen"),TEXT("borderless"),
                              TEXT("nosound"),TEXT("nosplash"),TEXT("novsync"),
                              TEXT("sm5"),TEXT("sm6"),TEXT("vulkan"),TEXT("allowcpudevices")})
        {
            if(FParse::Param(Cmd,Mode))Args+=FString::Printf(TEXT(" -keep-%s"),Mode);
        }
#if PLATFORM_WINDOWS
        for(const TCHAR* Mode:{TEXT("dx11"),TEXT("dx12"),TEXT("d3d11"),TEXT("d3d12")})
            if(FParse::Param(Cmd,Mode))Args+=FString::Printf(TEXT(" -keep-%s"),Mode);
#endif
        for(const TCHAR* Axis:{TEXT("resx="),TEXT("resy=")})
        {
            int32 Size=0;
            if(FParse::Value(Cmd,Axis,Size) && Size>=320 && Size<=16384)
                Args+=FString::Printf(TEXT(" -keep-%s%d"),Axis,Size);
        }
    }
#if PLATFORM_WINDOWS
    Args=TEXT("-pk-update ")+Args;
#endif
    Worker=FPlatformProcess::CreateProc(*Path,*Args,true,true,true,nullptr,0,nullptr,Output);
    FPlatformProcess::ClosePipe(nullptr,Output);
    if(!Worker.IsValid()){Close();return false;}
    Delivered=false;
    Installing=Apply;
    State=Apply?TEXT("prepare"):TEXT("check");
    return true;
}

void UNightUpdate::Lines()
{
    if(!Pipe)return;
    Pending+=FPlatformProcess::ReadPipe(Pipe);
    if(Pending.Len()>16384){Pending.Reset();return;}
    FString Line,Rest;
    while(Pending.Split(TEXT("\n"),&Line,&Rest))
    {
        Pending=MoveTemp(Rest);
        TSharedPtr<FJsonObject> Info;
        if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line),Info) || !Info)continue;
        FString Phase,Version;
        if(!Info->TryGetStringField(TEXT("phase"),Phase))continue;
        if(Info->TryGetStringField(TEXT("version"),Version) && !Version.IsEmpty() && Version.Len()<=24)Target=Version;
        double Total=0,Done=0;
        if(Info->TryGetNumberField(TEXT("bytes"),Total) && Info->TryGetNumberField(TEXT("done"),Done) && Total>0)
            Progress=FMath::Clamp(float(Done/Total),0.f,1.f);
        State=Phase;
        Delivered=Available() || Manual() || Phase==TEXT("current") || Phase==TEXT("error") || Phase==TEXT("closing");
        if(Installing && Phase==TEXT("closing"))Closing=true;
    }
}

void UNightUpdate::Pump(bool Idle)
{
#if !UE_BUILD_SHIPPING
    if(!Simulated && FParse::Param(FCommandLine::Get(),TEXT("NightPatchPreview")))
    {
        Simulated=true;
        Target=TEXT("0.7.1");
        State=TEXT("ready");
        if(FParse::Param(FCommandLine::Get(),TEXT("NightPatchRollback")))State=TEXT("rollback");
        if(FParse::Param(FCommandLine::Get(),TEXT("NightPatchFetching"))){State=TEXT("download");Progress=.62f;}
    }
    if(Simulated)return;
#endif
    const double Clock=FPlatformTime::Seconds();
    if(Worker.IsValid())
    {
        Lines();
        if(!Closing && !FPlatformProcess::IsProcRunning(Worker))
        {
            Lines();
            Close();
            if(!Delivered)State=TEXT("error");
            if(Installing && !Closing)
            {
                Installing=false;
                if(!Manual())State=TEXT("manual");
            }
            CheckAt=Clock+(State==TEXT("error")?90.:420.);
        }
        return;
    }
    if(!Idle || Manual() || Available() || Closing || Clock<CheckAt)return;
    if(!Start(false))CheckAt=Clock+86400.;
}

void UNightUpdate::Upgrade()
{
    if(!Available() || Worker.IsValid() || Installing)return;
    if(Simulated){Installing=true;State=TEXT("prepare");return;}
    if(!Start(true))State=TEXT("manual");
}

void UNightUpdate::Close()
{
    if(Pipe){FPlatformProcess::ClosePipe(Pipe,nullptr);Pipe=nullptr;}
    if(Worker.IsValid())FPlatformProcess::CloseProc(Worker);
    Pending.Reset();
}
void UNightUpdate::Deinitialize()
{
    Close();
    Super::Deinitialize();
}
