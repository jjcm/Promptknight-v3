#pragma once
#include "CoreMinimal.h"
class UWorld;
namespace NightChecks
{
    // Measure the whole island: blocking layout and loot, tile seams, landing,
    // coast, roads, crossing times, sight and cover, and the land under plots.
    // Saved as <NightOut>-metrics, -findings, -courses, -spots, -plots, -solids.
    // Only rows marked pass or fail in the metrics decide the result. Findings
    // are places to go and look at, and info rows are there to be joined with
    // the same table from another build.
    // NightTwin=<label> also compares the solids with those of an earlier run,
    // to hold a headless server and a rendering client to one island.
    bool Landscape(UWorld* World);
}
