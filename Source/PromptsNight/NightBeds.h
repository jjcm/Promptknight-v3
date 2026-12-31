#pragma once
#include "NightAtlas.h"
#include "ReefGeometry.h"

// Bed and relief sample the same mix in the atlas, including painted seams.
namespace NightBeds
{
inline FLinearColor Stone(FVector2D At)
{
    using Reef::Dye;
    static const FLinearColor Rock[]={Dye(0x739389),Dye(0x8EAAD1),Dye(0x8E7E86),Dye(0xB98659),
                                     Dye(0xCF865B),Dye(0xCCB597),Dye(0x776D8F),Dye(0x486F62)};
    const auto Climate=NightReach::Climate(At);
    static_assert(UE_ARRAY_COUNT(Climate.Weight)==UE_ARRAY_COUNT(Rock));
    FLinearColor Tint=FLinearColor::Black;
    for(int I=0;I<UE_ARRAY_COUNT(Rock);++I)Tint+=Rock[I]*Climate.Weight[I];
    Tint.A=0.f;
    return Tint;
}
}
