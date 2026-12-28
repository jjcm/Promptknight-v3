#pragma once
#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // One open roadside camp, 755 cm in radius, on flat ground. Local +X looks
    // to the nearest road and a straight run stays open along that axis.
    // Second=false is the Beacon Hill climbing expedition, true the travelling
    // puppet theatre of the Night Market. Edition picks one of a large family.
    void Sledge(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second);
}
