// Editor-only source baking. Keep the art library in the sibling project at
// full resolution. Only copies in the game's Woodland package are optimized.
#if WITH_EDITOR
#include "CoreMinimal.h"
#include "AssetCompilingManager.h"
#include "Engine/Texture2D.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "TextureSourceDataUtils.h"

static void BakeReefAtlas(const TArray<FString>& Args)
{
    if(!IsRunningCommandlet() || !FParse::Param(FCommandLine::Get(),TEXT("NightBakeTropics")) || Args.Num()!=2)return;
    if(!Args[0].StartsWith(TEXT("/Game/Woodland/")) || Args[0].Contains(TEXT("..")))return;
    auto* Atlas=LoadObject<UTexture2D>(nullptr,*Args[0]);
    int32 Size=FCString::Atoi(*Args[1]);
    if(!Atlas || Size<512 || Size>2048 || !FMath::IsPowerOfTwo(Size))return;
    if(FMath::Max(Atlas->Source.GetSizeX(),Atlas->Source.GetSizeY())<=Size)return;
    Atlas->PreEditChange(nullptr);
    bool Done=UE::TextureUtilitiesCommon::Experimental::DownsizeTextureSourceData(
        Atlas,Size,GetTargetPlatformManagerRef().GetRunningTargetPlatform());
    Atlas->PostEditChange();
    if(Done){UE_LOG(LogTemp,Display,TEXT("Night atlas %s at %d"),*Args[0],Size);}
    else UE_LOG(LogTemp,Error,TEXT("Could not downsample %s"),*Args[0]);
}
static FAutoConsoleCommand GReefBake(TEXT("Night.BakeAtlas"),
    TEXT("Reduce the size of the imported island textures when running Tools/Art/greenery.py."),
    FConsoleCommandWithArgsDelegate::CreateStatic(&BakeReefAtlas));
#endif
