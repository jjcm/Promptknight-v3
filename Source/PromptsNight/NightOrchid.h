#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // The water gardener's bathhouse of Koi Gardens. A ribbed glasshouse in the
    // shape of an orchid bud, a tiled bath behind it and a stone bridge over the
    // koi pond. Origin is the centre of a flat round lot at finished ground
    // level, and everything stays within 1730 cm of it. Local +X faces the
    // footpath and the main door.
    // The layout is identical on servers, clients and headless builds.
    void Orchid(FNightLandscape& Site,FVector Origin,double Yaw);
}
