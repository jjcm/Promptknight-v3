#pragma once

#include "Wardrobe.h"

namespace NightAim
{
// This anchor is evaluated on posed bones. A silhouette's centroid can
// fall in empty air between the neck and the tail of a curved animal.
template<class Sample>
FVector Body(const FNightRig& Rig,Sample At)
{
    if(Rig.IsHuman() || Rig.IsHound() || Rig.IsCrawler())return FMath::Lerp(At("pelvis"),At("chest"),.76);
    if(Rig.IsSerpent())return At("rise2");
    if(Rig.IsHover())return At("chest");
    if(Rig.IsRay())return FMath::Lerp(At("pelvis"),At("head"),.46);
    return FMath::Lerp(At("pelvis"),At("head"),.81);
}
}
