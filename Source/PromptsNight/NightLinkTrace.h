#pragma once
#if !UE_BUILD_SHIPPING
#include "NightGripper.h"

namespace NightLinkTrace
{
    // Bounds of the complete mechanical arm, including cuffs and fasteners.
    FBox Geometry(const FNightGripper::FArm& Arm,int Side);
}
#endif
