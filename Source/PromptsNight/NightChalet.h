#pragma once
#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // Two anchor houses for hamlets and farms. Origin is finished ground on a
    // pad that stays level to a radius of 1430 cm, Yaw is in radians and local
    // +X faces the street. Plain data only, safe on the survey thread.
    // Second=false  the snow-lantern carver's chalet of Beacon Hill
    // Second=true   the cooperage in the maples by Night Market
    // Edition hands, pitches, furnishes and paints each copy differently.
    void Chalet(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second);
}
