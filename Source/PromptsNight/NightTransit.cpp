#include "NightTransit.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"

UNightTransit* UNightTransit::For(UWorld* World)
{
    if(!World || World->WorldType!=EWorldType::Game || IsEngineExitRequested() ||
       !FApp::CanEverRender() || IsRunningCommandlet())return nullptr;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightColdTravel")))return nullptr;
#endif
    auto* Game=World->GetGameInstance();
    return Game?Game->GetSubsystem<UNightTransit>():nullptr;
}

void UNightTransit::Deinitialize()
{
    Environment.Reset();
    Rigs.Reset();
    Skins.Reset();
    Super::Deinitialize();
}
