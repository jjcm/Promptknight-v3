#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // Timber and copper observatory over a ski watch. Origin is the centre of a
    // flat circular lot, 1880 cm in radius, at finished ground level. Local +X
    // faces the incoming footpath and the main door lies on that axis.
    // The layout is identical on servers, clients and headless builds.
    void Aerie(FNightLandscape& Site,FVector Origin,double Yaw);
}
