#pragma once

#include <algorithm>
#include <cmath>

namespace NightReticle
{
    // ProjectionY is the view-to-clip Y scale. Work in canvas units so
    // the arm tips follow a ray at the cone half-angle on any viewport.
    inline double Gap(double ViewHeight,double ProjectionY,double ConeRadians,bool Scoped,bool Scatter)
    {
        const double Radius=.5*ViewHeight*ProjectionY*std::tan(ConeRadians);
        return std::clamp(Radius,Scoped?9.:5.5,Scatter?96.:67.);
    }

    // Keep the fixed graduations outside the open centre of the scope.
    inline bool ShowHash(double Distance,double GapRadius)
    {
        return Distance>=GapRadius+3.;
    }
}
