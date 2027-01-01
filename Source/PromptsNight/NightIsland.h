#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NightCourse.h"
#include "NightStructure.h"
#include "NightOrchard.h"
#include "NightBreakFX.h"
#include "NightFlightArt.h"
#include "NightDrift.h"
#include "NightWeather.h"
#include "NightIsland.generated.h"

class ANightState;
class UProceduralMeshComponent;
namespace Reef { struct FReefMesh; }

struct FNightPlace
{
    FVector2D At;
    float Flatten;
    float Floor;
    const TCHAR* Name;
};

struct FNightPassage
{
    FVector Center,Forward,Item;
    double Half;
};

struct FNightBlock
{
    FVector Center, Extent;
    FQuat Rotation;
    int Panel=INDEX_NONE;
    bool Gone=false;
    bool Stops(FVector Spot,float Pad) const;
};

UCLASS()
class ANightIsland : public AActor
{
    GENERATED_BODY()
public:
    ANightIsland();
    virtual void Tick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    void Update(const ANightState& State,float Dt);
    static double Height(double X,double Y);
    // Lowest world Z visible above the terrain on the vertical line through Spot.
    static double TerrainHorizon(FVector Eye,FVector2D Spot);
    static FVector At(double X,double Y,double Above=0);
    static FVector Normal(double X,double Y);
    static const TArray<FNightPlace>& Places();
    static float RoadDistance(FVector2D XY);
    static FString NameAt(FVector Here,int* MapLabel=nullptr);
    bool Room(FVector Floor,float Pad) const;
    double CameraSpace(FVector Subject,FVector Right,double Shoulder,double Back,double& Brush,double& Ledge,double Skid=0.) const;
    FVector SafeAt(FVector2D Target,float Pad,FRandomStream& Random) const;
    FVector Steering(FVector Foot,FVector Want,float Sign) const;
    TSharedPtr<struct FNightLandscape> Draft;
    void Assemble(bool All=false,double Seconds=.0033);
    float Progress() const;
    bool Ready() const {return !Draft && Cooking.IsEmpty() && !Retired;}
    void Show(bool Visible);
    void PlantNear(FVector Camera,FVector Look,float Dt,bool Stream=false);
    void Rustle(FVector Report);
    void PreparePractice(int Fort);
    FNightChart Footpaths;
    FNightArchitecture Architecture;
    TSharedPtr<const struct FNightRoomLoot> RoomLoot;
    FNightOrchard Orchard;
    TArray<FNightBlock> Obstacles;
    int Breakable(const FHitResult& Hit) const;
#if !UE_BUILD_SHIPPING
    bool CheckBody(int Index,bool Solid) const;
    double CheckWearAfter=0.;
#endif
    bool Strike(int Id,int Damage,FVector Point,FVector Normal,TConstArrayView<int> Linked={});
    void Fracture(TConstArrayView<uint16> Panels,FVector Point,FVector Out,int Seed,bool Broken,bool Drive);
    bool PreviewBurst(const FNightPavilion& Loft,int Id,FVector Point,FVector Out);
    void ConfirmBurst(int Index);
    void Restore();
    void ApplyEdits(const ANightState& State);
    TArray<FVector> Caches;
    TArray<FNightPassage> Passages;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Boundary;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Mill;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Landscape;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Daylight;
    FNightLightRig LightRig;
    bool Open=false;
private:
    void Block(int Index);
    void BlockGroup(int Start);
    static constexpr int GroupSize=192;
    // Trailing BodyGroups that have no physics state in the outgoing lobby.
    int Retired=0;
    bool RetiringMap=false;
    TArray<TWeakObjectPtr<class UMeshComponent>> LobbyMeshes;
    void RetireScenery(int Before);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void PostUnregisterAllComponents() override;
    void PrepareTravel(bool Release,bool Finish=false,float Dt=0.f);
    bool LeavingLobby(const ANightState& State) const;
#if !UE_BUILD_SHIPPING
    bool CheckGuestReturn();
#endif
    UPROPERTY() TObjectPtr<class UStaticMesh> UnitSolid;
    TArray<TWeakObjectPtr<class UInstancedStaticMeshComponent>> BodyGroups;
    TMap<const UPrimitiveComponent*,int> FirstByGroup;
    void Reveal(int Id,bool Shown);
    void EndPreview();
    bool BurstConfirmed=false;
    TArray<uint16> PreviewParts;
    double PreviewUntil=0.;
    int BladePanel=INDEX_NONE;
    uint32 RevisionSeen=0;
    FString BuiltFor;
    TMap<const UPrimitiveComponent*,int> PanelByShape;
    TArray<TWeakObjectPtr<class UBoxComponent>> Boxes;
    TArray<int> ChangedPanels;
    TArray<int> Breaches;
    ShoalArt::FBreakFX Rubble;
    ShoalArt::FFlightArt Flocks;
    ShoalAir::FDrift AirborneLeaves;
    double QuietUntil=0.;
    TMap<int,FTransform> Fallen;
    TSharedPtr<struct FNightMeadow> Meadow;
    TOptional<FVector> PracticeGrass;
    struct FSpill
    {
        TWeakObjectPtr<class UPointLightComponent> Light;
        int Index=INDEX_NONE;
        float Blend=0;
    };
    TArray<FSpill> Spill;
    void LightNear(const FVector& Eye,const FVector& Forward,float Dt);
    void Douse(int Panel=INDEX_NONE);
    void Garden(float Dt);
    // Static bins include the widest play query. A strike changes only
    // Gone, so bots and spawn searches need no reindex during a match.
    TMap<FIntPoint,TArray<int>> Nearby;
    void BinScenery();
    bool Obstructed(FVector Floor,float Pad) const;
    void Rechart(bool Full=false);
    UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Cooking;
    UPROPERTY(Transient) TArray<TObjectPtr<class UBodySetup>> PreviousSetup;
    TArray<double> CookingSince;
    void WaitForGround();
    void Surface(const Reef::FReefMesh& M,bool Immediate);
    void Atmosphere();
    void Storm();
    void TraceTide(FVector2D Center,double Radius);
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Spray;
    FVector2D LastCenter=FVector2D::ZeroVector;
    double LastRadius=-1000;
    bool Background();
};
