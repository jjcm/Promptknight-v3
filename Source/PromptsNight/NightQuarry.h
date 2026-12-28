#pragma once
#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // One open roadside camp on a flat 8 m patch. Local +X faces the road.
    // Saltglass receives a nomadic salt quarry. With Second set, Moon Steps
    // receives the field station of a botanist. Edition picks the story, its
    // orientation, dyes and cover. Plain data only, safe on the survey thread.
    void Quarry(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second);
}
