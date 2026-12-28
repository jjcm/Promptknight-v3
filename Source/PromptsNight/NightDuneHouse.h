#pragma once
#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // A complete, destructible homestead for a flat lot of radius 1430 cm.
    // Local +X faces the street. Edition picks the handedness, silhouette
    // and glazes, and gives the same building on every machine.
    //   Second=false  Sunwash. Adobe courtyard house with a roof terrace.
    //   Second=true   Windward. Thatched hay barn with a loft and a silo.
    void DuneHouse(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second);
}
