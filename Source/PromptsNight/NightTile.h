#pragma once

#include "ProceduralMeshComponent.h"
#include "NightTile.generated.h"

// In 5.9 the cooked triangle cache expects the collision provider to
// identify its own complex geometry. The generic procedural mesh leaves
// that key empty. Adjacent cells (even previous revisions of the island)
// would otherwise receive exactly the same physics mesh in editor play.
UCLASS(Transient)
class UNightTile : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    FString TerrainKey;
    virtual void GetMeshId(FString& Id) override {Id=TerrainKey;}
};
