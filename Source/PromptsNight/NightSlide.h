#pragma once
#include "CoreMinimal.h"

// The mover and the renderer share only a six-bit phase. While it is held,
// the renderer can sample a little farther into the take without replaying
// the entry lunge or bringing the character to its feet.
namespace NightSlide
{
    inline constexpr float Remaining=.435f;
    // The steepest terrain triangle is 61.04 degrees. Only active slides
    // descending the heightfield can follow faces beyond the walking limit.
    inline constexpr float MinTerrainZ=.47f;
    inline int Encode(float Progress)
    {
        return 1+FMath::Clamp(FMath::RoundToInt(62.f*Progress),0,62);
    }
    inline float Pose(float Progress,float Age,float Speed)
    {
        const float Held=FMath::SmoothStep(.51f,.87f,Age)*(1.f-FMath::SmoothStep(.625f,.847f,Progress));
        const float Load=FMath::Clamp(Speed/925.f,.35f,1.f);
        const float T=Age-.485f;
        return Progress+Held*Load*(.058f*FMath::Sin(T*4.73f)+.022f*FMath::Sin(T*8.13f));
    }
}
