#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "NightFacade.generated.h"

struct FNightPanel;

// Preserve every original section for hit decals, footprints and visibility
// checks. Only the draw path groups them, within the same culling bounds.
UCLASS(Transient)
class UNightFacade final : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    // Rows of the surface table shared with M_Masonry. The first one is bare paint.
    static constexpr int Surfaces=14;
    // False when M_Masonry was not built. Houses then keep the paint of M_Lacquer.
    static bool Carved();
    // Works out what every polygon of a panel is made of and lays that surface along
    // it. Call it once the section exists and before the component is registered. It
    // only touches the panel's own section, so panels can be engraved in parallel.
    // Cover gains the square metres of each surface.
    void Engrave(const FNightPanel& Panel,double* Cover=nullptr);
    static void EngraveSection(const FNightPanel& Panel,FProcMeshSection& Slice,double* Cover);
    static FString Census(const double* Cover);
    void RevealSection(int Slot,bool Visible);
    virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
    virtual void SendRenderDynamicData_Concurrent() override;
    uint32 VisibleSections() const;
    // Only batches with fine ornament carry entries, keyed by section.
    TArray<TPair<int,TArray<FIntPoint>>> FineDetail;
private:
    bool Joined=false;
};
