#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // Windward's festival airpost. An open canvas hangar, a flight loft and a
    // landing deck, where a retired balloon hangs in its frame as a lantern.
    // Origin is the centre of a flat lot at finished ground level and local +X
    // faces the footpath. All of it stays within 1730 cm of the centre and
    // under 2780 cm. The layout is identical on servers, clients and headless.
    void Hangar(FNightLandscape& Site,FVector Origin,double Yaw);
}
