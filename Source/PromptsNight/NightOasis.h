#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // Sunwash's caravanserai: a walled court with a well, a domed hall, a long
    // vaulted loft and a wind tower. Origin is the centre of a flat round lot
    // at finished ground level. Local +X faces the incoming path and the gate.
    // The layout is identical on servers, clients and headless builds.
    void Oasis(FNightLandscape& Site,FVector Origin,double Yaw);
}
