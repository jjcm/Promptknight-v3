#pragma once
#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    /** Pearl Keep, the castle on the western platform. Origin is level
     *  courtyard ground and local +X, turned by Yaw in radians, looks to the
     *  island centre. Touches plain geometry only, so any thread may call it. */
    void PearlKeep(FNightLandscape& Site,FVector Origin,double Yaw);
}
