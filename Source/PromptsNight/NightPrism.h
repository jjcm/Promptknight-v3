#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // Saltglass refinery and lens works under a pierced prism tower. Origin is
    // the centre of a flat lot at finished ground level. Local +X faces the
    // footpath and the main door. Everything stays within 1730 cm of the centre
    // and no higher than 2600 cm. The layout is identical on servers, clients
    // and headless builds.
    void Prism(FNightLandscape& Site,FVector Origin,double Yaw);
}
