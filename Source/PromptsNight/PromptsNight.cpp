#include "CoreMinimal.h"
#include "NightDiagnostics.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/InputSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/InputThread.h"
#include "Modules/ModuleManager.h"

class FNightModule final : public FDefaultGameModuleImpl
{
public:
    virtual void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        NightDiagnostics::Start();
        const TCHAR* Cmd=FCommandLine::Get();
        if(IsRunningCommandlet() || !FParse::Param(Cmd,TEXT("RenderOffscreen")))return;

        // The review runner has no user input. Keep its invisible Metal surface
        // from switching the desktop pointer into relative mode.
        auto* Input=GetMutableDefault<UInputSettings>();
        Input->bCaptureMouseOnLaunch=false;
        Input->DefaultViewportMouseCaptureMode=EMouseCaptureMode::NoCapture;
        Input->DefaultViewportMouseLockMode=EMouseLockMode::DoNotLock;
        if(FSlateApplication::IsInitialized())
        {
            FInputThread::FScopedSuspend Pause;
            auto& Slate=FSlateApplication::Get();
            auto Platform=Slate.GetPlatformApplication();
            Platform->ShutdownInputProcessing();
            Platform->SetMessageHandler(MakeShared<FGenericApplicationMessageHandler>());
            Platform->InitializeInputProcessing();
            Slate.UsePlatformCursorForCursorUser(false);
        }
        if((FParse::Param(Cmd,TEXT("NightFly")) || FParse::Param(Cmd,TEXT("NightReview")) || FParse::Param(Cmd,TEXT("NightFilm")) || FParse::Param(Cmd,TEXT("NightRoundFilm"))) && !FParse::Param(Cmd,TEXT("NightRealtime")))
        {
            int Hz=60;
            FParse::Value(Cmd,TEXT("NightHz="),Hz);
            FApp::SetFixedDeltaTime(1.0/FMath::Clamp(Hz,12,240));
            FApp::SetUseFixedTimeStep(true);
#if !UE_BUILD_SHIPPING
            // The offline audio renderer samples GetDeltaTime just once,
            // when it opens the device before the first world tick.
            if(FParse::Param(Cmd,TEXT("DeterministicAudio")))FApp::SetDeltaTime(FApp::GetFixedDeltaTime());
#endif
        }
    }
    virtual void ShutdownModule() override
    {
        NightDiagnostics::Stop();
        FDefaultGameModuleImpl::ShutdownModule();
    }
};
IMPLEMENT_PRIMARY_GAME_MODULE(FNightModule,PromptsNight,"PromptsNight");
