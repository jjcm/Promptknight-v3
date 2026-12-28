#pragma once
#include "Wardrobe.h"

namespace NightSupport
{
    inline bool FoldGuard(const FNightRig& Rig)
    {
        return Rig.Seat.StowGuard || (!Rig.IsHuman() && !Rig.IsHound());
    }
    // A pincer takes priority over a walking leg. Beetles, spiders and
    // other crawlers with no chelae use the first pair of feet instead.
    inline int Forepaw(const FNightRig& Rig,int Side)
    {
        if(Rig.IsHound())return Rig.Bone(Side?"frontL":"frontR");
        if(!Rig.IsCrawler())return INDEX_NONE;
        const int Claw=Rig.Bone(Side?"clawL":"clawR");
        return Claw>0?Claw:Rig.Bone(Side?"pad0L":"pad0R");
    }

    inline int GripBone(const FNightRig& Rig,int Side)
    {
        if(Rig.IsHound() || Rig.IsCrawler())return Forepaw(Rig,Side);
        if(Rig.IsOctopus())return Rig.Bone(FName(*FString::Printf(TEXT("t%d_7"),Rig.Arms[Side])));
        return Rig.Bone(Side?"palmL":"palmR");
    }
    inline float Span(const FNightRig& Rig)
    {
        return FMath::Max(Rig.GripSpan,FMath::Clamp(Rig.Dimensions.Y*.316f,13.f,30.f));
    }
    inline float Padding(const FNightRig& Rig)
    {
        return (Rig.IsHound() || Rig.IsCrawler())?7.5f:Rig.IsOctopus()?5.f:4.5f;
    }
}
