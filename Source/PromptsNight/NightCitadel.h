#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // Ochre limestone sea castle with a clock tower. Origin is the centre of a
    // flat platform at finished ground level. Local +X faces the island centre.
    // The layout is identical on servers, clients and headless builds.
    void SunCitadel(FNightLandscape& Site,FVector Origin,double Yaw);
}
