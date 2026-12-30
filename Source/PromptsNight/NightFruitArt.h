#pragma once
#include "ReefGeometry.h"

namespace NightFruitArt
{
    // Region index is from NightReach. 0 = permanent plant, 1 = health fruit,
    // 2 = shield fruit. All three use the same local root at the soil line.
    void Build(Reef::FReefMesh& Mesh,int Region,int Part);
}
