#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // Two hamlet homes on one flat plot. +X faces the street.
    //   Second=false  Saltglass. A glassworker's shop under a breaking-wave
    //                 roof, with a sun deck and a gallery above the kiln.
    //   Second=true   Moon Steps. A mushroom house whose front petal lifts
    //                 over a balcony and porch.
    // Edition picks handedness, glaze, roof line and yard. Doors, stairs and
    // treasure keep the clearances documented beside each plan.
    void TideHouse(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second);
}
