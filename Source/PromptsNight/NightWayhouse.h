#pragma once
#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // One roadside clearing on a level 800 cm patch, with the ground at z=0.
    // Local +X meets the nearest road. Below head height nothing solid enters
    // |Y|<150 cm, so a lane runs from the road to the back past the loose item.
    // The tea gate crosses that lane with 255 cm of headroom.
    // Second=false is a Lantern tea stop, true is a Koi Gardens fishing camp.
    // Edition%6 picks the trade and Edition/6%4 the dyes. The rest is hashed.
    // Consecutive editions therefore give one region its widest spread.
    void Wayhouse(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second);
}
