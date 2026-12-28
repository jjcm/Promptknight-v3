#pragma once
#include "Wardrobe.h"

struct FNightComposition
{
    FRotator Angle;
    FVector Eye;
    FNightComposition(const FNightRig& Rig,double Age,double Aspect)
    {
        const double Ease=FMath::SmoothStep(.0,1.86,Age);
        const double Azimuth=158.+11.*FMath::Sin((Age-1.7)*.34)-27.*(1.-Ease);
        const double Pitch=(Rig.IsOctopus() || Rig.IsRay()?-14.:-8.)-4.*(1.-Ease);
        Angle=FRotator(Pitch,Azimuth,0.);
        Eye=Rig.Victory.Compose(Angle,Aspect,Age)*(1.+.095*(1.-Ease));
    }
};
