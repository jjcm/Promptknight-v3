#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // Lantern Plaza's open-air puppet theatre. Origin is the centre of a flat lot of
    // radius 1880 at finished ground level, and local +X faces the incoming path.
    // Everything stays within 1730 of the centre and below 2000. The layout is
    // identical on servers, clients and headless builds.
    void Playhouse(FNightLandscape& Site,FVector Origin,double Yaw);
}
