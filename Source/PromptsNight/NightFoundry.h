#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // The firework makers' guild and bell foundry of the maple district. A red
    // bottle kiln stands inside a hall that wears one enormous bell. Origin is
    // the centre of a flat lot at finished ground level. Local +X faces the
    // incoming path. The layout is identical on servers, clients and headless.
    void Foundry(FNightLandscape& Site,FVector Origin,double Yaw);
}
