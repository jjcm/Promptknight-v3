#pragma once
#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    /** One outdoor roadside camp on a flat patch 8 m in radius. Local +X looks
     *  at the nearest road and a clear lane runs along X through the middle,
     *  where a loose item waits. Second selects the harvest and honey camps of
     *  Windward instead of the Sunwash caravans. Safe on any thread. */
    void Hearth(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second);
}
