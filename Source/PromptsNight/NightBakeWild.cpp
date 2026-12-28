#include "NightEcology.h"
#if WITH_EDITOR
#include "NightWildwood.h"
#include "NightCrags.h"
#include "NightBrambles.h"
#include "NightUnderstory.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSourceData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Materials/MaterialInterface.h"
#include "UObject/SavePackage.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "AssetCompilingManager.h"

namespace NightNature
{
// The material Tools/Art/wildwood.py makes for a tree. The distant one is the
// same without the breeze, so far stands cost no vertex work.
static UMaterialInterface* Suit(int Region,int Choice,bool Distant)
{
    const FString Name=FString::Printf(TEXT("MI_Canopy_%d_%d%s"),Region,Choice,Distant?TEXT("_Far"):TEXT(""));
    return LoadObject<UMaterialInterface>(nullptr,*(Package(Name)+TEXT(".")+Name));
}

// A tree brings three more channels: its place on the maps, the coat and beat
// of each leaf, and how far the wind moves it.
static void Describe(UStaticMesh* Mesh,int Level,const Reef::FReefMesh& M,FName Slot,int Skin=0,const ShoalArt::FWildMesh* Tree=nullptr)
{
    FMeshDescription Draft;
    FStaticMeshAttributes Attr(Draft);
    Attr.Register();
    auto Position=Attr.GetVertexPositions();
    auto Color=Attr.GetVertexInstanceColors();
    auto UV=Attr.GetVertexInstanceUVs();
    auto Normal=Attr.GetVertexInstanceNormals();
    auto Tangent=Attr.GetVertexInstanceTangents();
    auto Sign=Attr.GetVertexInstanceBinormalSigns();
    UV.SetNumChannels(Tree?4:1);
    const int N=M.P.Num();
    check(!Tree || (Tree->Chart.Num()==N && Tree->Key.Num()==N && Tree->Give.Num()==N));
    Draft.ReserveNewVertices(N);
    Draft.ReserveNewVertexInstances(N);
    Draft.ReserveNewTriangles(M.I.Num()/3);
    Draft.ReserveNewPolygons(M.I.Num()/3);
    Draft.ReserveNewEdges(M.I.Num());
    auto Group=Draft.CreatePolygonGroup();
    Attr.GetPolygonGroupMaterialSlotNames()[Group]=Slot;
    TArray<FVertexInstanceID> Corners;
    Corners.Reserve(N);
    for(int K=0;K<N;++K)
    {
        const auto P=Draft.CreateVertex();
        const auto Corner=Draft.CreateVertexInstance(P);
        Corners.Add(Corner);
        Position[P]=FVector3f(M.P[K]);
        // StaticMeshBuilder writes sRGB bytes, the instanced vertex factory
        // feeds them to the shader as UNorm. Match the linear vertex palette
        // that the procedural architecture and animation already use.
        const auto C=FLinearColor::FromSRGBColor(M.Colors[K].ToFColor(false));
        Color[Corner]=FVector4f(C.R,C.G,C.B,C.A);
        UV.Set(Corner,0,FVector2f(M.UV[K]));
        if(Tree)
        {
            UV.Set(Corner,1,FVector2f(Tree->Chart[K]));
            UV.Set(Corner,2,FVector2f(Tree->Key[K]));
            UV.Set(Corner,3,FVector2f(Tree->Give[K]));
        }
        const auto Up=FVector3f(M.N[K]).GetSafeNormal(UE_SMALL_NUMBER,FVector3f::UpVector);
        Normal[Corner]=Up;
        const FVector3f Side=FMath::Abs(Up.X)<.92f?FVector3f::ForwardVector:FVector3f::RightVector;
        Tangent[Corner]=(Side-Up*(Up|Side)).GetSafeNormal();
        Sign[Corner]=1.f;
    }
    for(int J=0;J+2<M.I.Num();J+=3)
    {
        int A=M.I[J],B=M.I[J+1],D=M.I[J+2];
        if(((M.P[B]-M.P[A])^(M.P[D]-M.P[A])).SizeSquared()<.0000001)continue;
        const FVertexInstanceID Tri[]={Corners[A],Corners[B],Corners[D]};
        Draft.CreateTriangle(Group,Tri);
    }
    auto& Source=Mesh->GetSourceModel(Level);
    auto& Options=Source.BuildSettings;
    Options.bGenerateLightmapUVs=false;
    Options.bRecomputeNormals=false;
    Options.bRecomputeTangents=false;
    Options.bUseMikkTSpace=false;
    // Half floats would smear bark that has climbed several repeats.
    Options.bUseFullPrecisionUVs=Tree!=nullptr;
    Source.ReductionSettings.BaseLODModel=Level;
    Source.ReductionSettings.PercentTriangles=1.f;
    const bool Shrub=Mesh->GetName().StartsWith(TEXT("SM_Shrub_"));
    Source.ScreenSize.Default=Level?(Shrub?.042f:.088f):1.f;
    Mesh->CreateMeshDescription(Level,MoveTemp(Draft));
    Mesh->CommitMeshDescription(Level);
    Mesh->GetSectionInfoMap().Set(Level,0,FMeshSectionInfo(Skin));
}

static void Bake(const TArray<FString>& Args)
{
    if(!IsRunningCommandlet() || !FParse::Param(FCommandLine::Get(),TEXT("NightBakeWild")))return;
    FString Catalogue=TEXT("name,tris,coarse,height,radius\n");
    TArray<UStaticMesh*> New;
    for(auto Family:{EFamily::Canopy,EFamily::Groundcover,EFamily::Crag,EFamily::Shrub})
    {
        const bool Tall=Family!=EFamily::Groundcover,Wood=Family==EFamily::Canopy;
        UMaterialInterface* Surface=Reef::Material(Tall?TEXT("Lacquer"):TEXT("Wind"));
        if(!Surface){UE_LOG(LogTemp,Error,TEXT("Missing plant shaders"));return;}
        for(int R=0;R<8;++R)
        {
            const int Count=Family==EFamily::Shrub?3:Family==EFamily::Crag?2:Tall?ShoalArt::WildCount(R):ShoalArt::PatchCount(R);
            for(int Choice=0;Choice<Count;++Choice)
            {
                FString Name=Asset(Family,R,Choice),Key=Package(Name);
                if(Args.Num() && !Args.Contains(Name))continue;
                ShoalArt::FWildMesh Main,Far;
                UMaterialInterface* const Bark=Wood?Suit(R,Choice,false):Surface;
                UMaterialInterface* const FarBark=Wood?Suit(R,Choice,true):Surface;
                if(!Bark || !FarBark)
                {
                    UE_LOG(LogTemp,Error,TEXT("%s has no material yet. Bake with bash Tools/ue.sh grove, which makes one first."),*Name);
                    return;
                }
                if(Family==EFamily::Crag)
                {
                    ShoalArt::Crag(Main,R,Choice);
                    ShoalArt::CragFar(Far,R,Choice);
                }
                else if(Family==EFamily::Shrub)
                {
                    ShoalArt::WildShrub(Main,R,Choice);
                    ShoalArt::WildShrubFar(Far,R,Choice);
                }
                else if(Tall)
                {
                    ShoalArt::WildTree(Main,R,Choice);
                    ShoalArt::WildTreeFar(Far,R,Choice);
                }
                else ShoalArt::WildPatch(Main,R,Choice);
                if(Main.P.IsEmpty() || (Tall && Far.P.IsEmpty())){UE_LOG(LogTemp,Error,TEXT("Empty plant %s"),*Name);return;}
                const FBox Bounds(Main.P);
                Catalogue+=FString::Printf(TEXT("%s,%d,%d,%.2f,%.2f\n"),*Name,Main.I.Num()/3,Far.I.Num()/3,Bounds.Max.Z,Bounds.GetExtent().Size2D());
                auto* Bundle=CreatePackage(*Key);
                Bundle->FullyLoad();
                auto* Mesh=FindObject<UStaticMesh>(Bundle,*Name);
                const bool First=!Mesh;
                if(First)Mesh=NewObject<UStaticMesh>(Bundle,FName(Name),RF_Public|RF_Standalone);
                else Mesh->PreEditChange(nullptr);
                Mesh->SetNumSourceModels(Tall?2:1);
                Mesh->SetAutoComputeLODScreenSize(false);
                Mesh->SetLightMapCoordinateIndex(0);
                Mesh->GetStaticMaterials().Reset();
                const FName Slot=Mesh->AddMaterial(Bark);
                Describe(Mesh,0,Main,Slot,0,Wood?&Main:nullptr);
                if(Wood)
                {
                    const FName FarSlot=Mesh->AddMaterial(FarBark);
                    Describe(Mesh,1,Far,FarSlot,1,&Far);
                }
                else if(Tall)Describe(Mesh,1,Far,Slot);
                if(First)FAssetRegistryModule::AssetCreated(Mesh);
                Mesh->Build(false);
                Mesh->MarkPackageDirty();
                New.Add(Mesh);
            }
        }
    }
    FAssetCompilingManager::Get().FinishAllCompilation();
    for(auto* Mesh:New)
    {
        auto* Bundle=Mesh->GetOutermost();
        const auto Path=FPackageName::LongPackageNameToFilename(Bundle->GetName(),FPackageName::GetAssetPackageExtension());
        FSavePackageArgs Save;
        Save.TopLevelFlags=RF_Public|RF_Standalone;
        Save.SaveFlags=SAVE_NoError;
        if(!UPackage::SavePackage(Bundle,Mesh,*Path,Save))
        {
            UE_LOG(LogTemp,Error,TEXT("Couldn't save %s"),*Path);
            return;
        }
    }
    FFileHelper::SaveStringToFile(Catalogue,*(FPaths::ProjectSavedDir()/(Args.Num()?TEXT("SelectedPlants.csv"):TEXT("Plants.csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("Baked %d island plants."),New.Num());
}
static FAutoConsoleCommand PlantBatch(TEXT("Night.BakeWild"),TEXT("Bake the static mesh and coarse canopy for each native plant."),
    FConsoleCommandWithArgsDelegate::CreateStatic(&Bake));
}
#endif
