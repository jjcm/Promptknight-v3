#pragma once
#include "NightAtlas.h"
#include "ReefGeometry.h"

// Bed and relief sample the same mix in the atlas, including painted seams.
namespace NightBeds
{
inline FLinearColor Pigment(int I)
{
    using Reef::Dye;
    static const FLinearColor Rock[]={Dye(0x739389),Dye(0x95939C),Dye(0x8E7E86),Dye(0xB98659),
                                     Dye(0xCF865B),Dye(0xCCB597),Dye(0x776D8F),Dye(0x486F62)};
    static_assert(sizeof(NightReach::FClimate::Weight)==UE_ARRAY_COUNT(Rock)*sizeof(float));
    return Rock[I];
}
// A rib running up a wall looks convex but has no shelf to hold snow.
// Compare uphill and downhill grades separately, including diagonals at
// corners of shelves. Both meshes have exactly these neighbours on hand.
inline double Shelf(const double* P,int Stride)
{
    const double Cell=NightReach::Pitch;
    double Rise=0.,Drop=0.;
    auto Note=[&](int Offset,double Weight)
    {
        const double Delta=(P[Offset]-P[0])*Weight;
        Rise=FMath::Max(Rise,Delta);
        Drop=FMath::Max(Drop,-Delta);
    };
    for(int S:{-1,1})
    {
        Note(S,1.);
        Note(S*Stride,1.);
        Note(S*(Stride+1),.7071);
        Note(S*(Stride-1),.7071);
    }
    const double Wall=FMath::SmoothStep(.38*Cell,2.1*Cell,Rise);
    return FMath::SmoothStep(.82*Cell,1.87*Cell,Drop)*(1.-Wall)-Wall;
}
inline float Band(const NightReach::FClimate& Climate)
{
    // Snow and the warm sandstone regions do not share a border.
    return Climate.Weight[1]-Climate.Weight[3]-Climate.Weight[4];
}
inline FLinearColor Stone(const NightReach::FClimate& Climate)
{
    FLinearColor Tint=FLinearColor::Black;
    for(int I=0;I<UE_ARRAY_COUNT(Climate.Weight);++I)Tint+=Pigment(I)*Climate.Weight[I];
    Tint.A=0.f;
    return Tint;
}
}
