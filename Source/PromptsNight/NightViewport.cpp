#include "NightViewport.h"
#include "NightPilot.h"
#include "NightIsland.h"
#include "NightRules.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Engine/World.h"
#if PLATFORM_LINUX
#include "UnrealClient.h"
#if !WITH_EDITOR
#include "GenericPlatform/GenericWindow.h"
#include <SDL3/SDL_keyboard.h>
#endif

bool UNightViewport::GetMousePosition(FVector2D& MousePosition) const
{
    if(Super::GetMousePosition(MousePosition))return true;
    // Linux can deliver SDL pointer events without a physical mouse in sysfs.
    // Slate already converted those coordinates to local viewport pixels.
    if(!Viewport || !Viewport->IsForegroundWindow() || !Viewport->IsCursorVisible())return false;
    const auto* Player=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    if(!Player || !Player->ShouldShowMouseCursor())return false;
    FIntPoint Position;
    Viewport->GetMousePos(Position);
    const FIntPoint Size=Viewport->GetSizeXY();
    if(Position.X<0 || Position.Y<0 || Position.X>=Size.X || Position.Y>=Size.Y)return false;
    MousePosition=FVector2D(Position);
    return true;
}
#endif

bool UNightViewport::InputChar(FViewport* V,int32 ControllerId,TCHAR Ch)
{
    if(auto* W=GetWorld())
        if(auto* P=Cast<ANightPilot>(W->GetFirstPlayerController()))
            if(P->Text(Ch))return true;
    return Super::InputChar(V,ControllerId,Ch);
}
void UNightViewport::LostFocus(FViewport* V)
{
    Super::LostFocus(V);
    if(auto* W=GetWorld())
        if(auto* P=Cast<ANightPilot>(W->GetFirstPlayerController()))
            P->Blur();
}

// This is a temporary engine cap. Never write the override into the
// player's saved settings or let an idle lobby slow a live match.
void UNightViewport::UpdateLobbyRate(bool Idle)
{
    constexpr float LobbyRate=15.f;
    if(!GEngine)return;
    const float Rate=GEngine->GetMaxFPS();
    if(ForegroundRate.IsSet())
    {
        if(Rate!=LobbyRate)
            ForegroundRate.Reset(); // a new display setting took precedence
        else if(!Idle)
        {
            GEngine->SetMaxFPS(ForegroundRate.GetValue());
            ForegroundRate.Reset();
        }
    }
    if(Idle && !ForegroundRate.IsSet() && (Rate<=0.f || Rate>LobbyRate))
    {
        ForegroundRate=Rate;
        GEngine->SetMaxFPS(LobbyRate);
    }
}

void UNightViewport::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if(GIsEditor || !GEngine || !FApp::CanEverRender() || !FSlateApplication::IsInitialized())return;
    static const bool Offscreen=FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"));
    bool Hidden=false;
#if !UE_BUILD_SHIPPING
    // Exercise both rate changes without stealing focus from a real window.
    static const bool Probe=Offscreen && FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightIdleProbe"));
    if(Probe)
    {
        static const double Begin=FPlatformTime::Seconds();
        static float End=-1.f;
        static bool Parsed=FParse::Value(FCommandLine::Get(),TEXT("NightRefocus="),End);
        Hidden=!Parsed || FPlatformTime::Seconds()-Begin<End;
    }
    else
#endif
    {
        if(Offscreen)return;
        const auto GameWindow=GetWindow();
        Hidden=GameWindow && (GameWindow->IsWindowMinimized() || !FSlateApplication::Get().IsActive());
#if PLATFORM_LINUX && !WITH_EDITOR
        // On Linux, Alt-Tab can restore SDL keyboard focus without activating
        // Slate until the next mouse click. Use the actual game window here.
        if(GameWindow && !GameWindow->IsWindowMinimized())
        {
            const auto Native=GameWindow->GetNativeWindow();
            if(void* Handle=Native?Native->GetOSWindowHandle():nullptr)
                Hidden=SDL_GetKeyboardFocus()!=Handle;
        }
#endif
    }

    const UWorld* LobbyWorld=GetWorld();
    const auto* State=Hidden && LobbyWorld && LobbyWorld->GetNetMode()==NM_Standalone?LobbyWorld->GetGameState<ANightState>():nullptr;
    // World assembly has a work budget per frame. Wait for the last
    // piece or the first match will take longer to load after a switch.
    const bool Idle=IsValid(State) && State->Phase==ENightPhase::Lobby &&
        IsValid(State->Island) && State->Island->Ready();
#if !UE_BUILD_SHIPPING
    const bool WasLimited=ForegroundRate.IsSet();
#endif
    UpdateLobbyRate(Idle);
#if !UE_BUILD_SHIPPING
    if(Probe && WasLimited!=ForegroundRate.IsSet())
        UE_LOG(LogTemp,Display,TEXT("Night lobby limit %d cap %.2f"),int(ForegroundRate.IsSet()),GEngine->GetMaxFPS());
#endif
}

void UNightViewport::ReceivedFocus(FViewport* V)
{
    UpdateLobbyRate(false);
    Super::ReceivedFocus(V);
}

void UNightViewport::DetachViewportClient()
{
    UpdateLobbyRate(false);
    Super::DetachViewportClient();
}
