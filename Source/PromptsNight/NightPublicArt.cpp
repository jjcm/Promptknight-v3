#include "CoreMinimal.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "EditorFramework/AssetImportData.h"
#include "Engine/Texture.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace NightPublicArt
{
// A commandlet can export source textures without workstation-specific
// Interchange records. Never rewrite the input package in this process.
static bool SameTexture(UTexture* A, UTexture* B)
{
    if (!A || !B || A == B || A->GetClass() != B->GetClass() ||
        A->SRGB != B->SRGB || A->CompressionSettings != B->CompressionSettings ||
        A->LODGroup != B->LODGroup || !A->Source.IsValid() || !B->Source.IsValid())
        return false;
    FTextureSource& X = A->Source;
    FTextureSource& Y = B->Source;
    if (X.GetSizeX() != Y.GetSizeX() || X.GetSizeY() != Y.GetSizeY() ||
        X.GetNumBlocks() != Y.GetNumBlocks() || X.GetNumLayers() != Y.GetNumLayers() ||
        X.GetNumMips() != Y.GetNumMips() || X.GetNumSlices() != Y.GetNumSlices())
        return false;
    TArray64<uint8> Before, After;
    for (int32 Layer = 0; Layer < X.GetNumLayers(); ++Layer)
    {
        if (X.GetFormat(Layer) != Y.GetFormat(Layer)) return false;
        for (int32 Block = 0; Block < X.GetNumBlocks(); ++Block)
        {
            for (int32 Mip = 0; Mip < X.GetNumMips(); ++Mip)
            {
                Before.Reset();
                After.Reset();
                if (!X.GetMipData(Before, Block, Layer, Mip) ||
                    !Y.GetMipData(After, Block, Layer, Mip) ||
                    Before.IsEmpty() || Before != After) return false;
            }
        }
    }
    return true;
}

static bool ExportOne(const FString& Name, const FString& Dest)
{
    if (!Name.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(Name)) return false;
    const FString Key = Name.RightChop(6);
    const FString Object = TEXT(".") + FPackageName::GetShortName(Name);
    UTexture* Original = LoadObject<UTexture>(nullptr, *(Name + Object));
    if (!Original || !Original->Source.IsValid()) return false;
    FAssetCompilingManager::Get().FinishAllCompilation();
    auto* Package = Original->GetOutermost();
    if (Package->GetName() != Name) return false;
    const FString File = (Dest / Key) + FPackageName::GetAssetPackageExtension();
    if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true)) return false;
    // Only the detached copy is serialized. The editor retains the old reimport
    // recipe until the independently loaded copy has been verified.
    TStrongObjectPtr<UAssetImportData> Import(Original->AssetImportData.Get());
    Original->AssetImportData = NewObject<UAssetImportData>(Original);
    FSavePackageArgs Save;
    Save.TopLevelFlags = RF_Public | RF_Standalone;
    const bool Saved = UPackage::SavePackage(Package, Original, *File, Save);
    Original->AssetImportData = Import.Get();
    if (!Saved) return false;
    const FString CopyName = TEXT("/NightAudit/") + Key + Object;
    UTexture* Copy = LoadObject<UTexture>(nullptr, *CopyName);
    FAssetCompilingManager::Get().FinishAllCompilation();
    return SameTexture(Original, Copy);
}

static void Export()
{
    if (!IsRunningCommandlet() || !FParse::Param(FCommandLine::Get(), TEXT("NightPublicArt"))) return;
    const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("PublicAssets"));
    const FString Mount(TEXT("/NightAudit/"));
    const FString Dest = Root / TEXT("Content/");
    TArray<FString> Items;
    if (!FFileHelper::LoadFileToStringArray(Items, *(Root / TEXT("textures.txt"))) || Items.IsEmpty()) return;
    FPackageName::RegisterMountPoint(Mount, Dest);
    int32 Verified = 0;
    for (const FString& Name : Items)
    {
        if (!ExportOne(Name, Dest))
        {
            UE_LOG(LogTemp, Error, TEXT("Public texture verification failed for %s"), *Name);
            break;
        }
        ++Verified;
    }
    FPackageName::UnRegisterMountPoint(Mount, Dest);
    if (Verified != Items.Num()) return;
    FFileHelper::SaveStringToFile(FString::FromInt(Verified), *(Root / TEXT("verified.txt")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp, Display, TEXT("Verified %d clean texture packages, all source mips and layers."), Verified);
}
static FAutoConsoleCommand ExportCommand(TEXT("Night.PublicArt"), TEXT("Export and verify public texture packages."),
    FConsoleCommandDelegate::CreateStatic(&Export));
}
#endif
