#pragma once

#include "CoreMinimal.h"

struct FNightLandscape;

namespace ShoalArt
{
    // Country houses for hamlets and farms. Origin is the finished ground
    // floor, local +X faces the street. Everything solid stays inside an
    // 1100 cm radius on the flat plot. Edition picks a repeatable variation.
    // First:  a tea farm in an old paper mill. Its long roof runs down to
    //         the yard and can be climbed straight into the tea loft.
    // Second: a silk carp maker's fishing house below a scaled, arched roof.
    void TeaHouse(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second);
}
