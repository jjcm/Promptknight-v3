#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // The Nocturne, a crescent jazz pavilion for the Moon Steps marsh. Origin is
    // the centre of a flat lot at finished ground level and local +X faces the
    // footpath. Everything stays within 1730 cm of the origin and below 2780 cm.
    // The layout is identical on servers, clients and headless builds.
    void Nocturne(FNightLandscape& Site,FVector Origin,double Yaw);
}
