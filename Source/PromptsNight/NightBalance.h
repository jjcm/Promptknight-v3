#pragma once
#include "CoreMinimal.h"
struct FNightRig;

/** All areas are orthographic, in square centimeters. The body total excludes
 *  the critical region. Both multipliers apply to base damage directly. */
struct FNightBalance
{
    static constexpr float StandardTorso=5500.f;
    static constexpr float StandardHead=790.f;
    static constexpr float StandardCritical=1.57f;
    static constexpr int Poses=24;
    static constexpr int Views=12;
    static constexpr int Grid=176;

    float BodyArea=StandardTorso;
    float HeadArea=StandardHead;
    float Body=1.f;
    float Critical=StandardCritical;

    // Advance when the pose sampler or vertex mask changes. Damage tuning
    // uses the saved areas directly and does not require new measurements.
    static constexpr int AreaRevision=1;
    static FString AreaKey(const TArray<uint8>& Package);
    static bool Precomputed(const FString& Skin,const TArray<uint8>& Package,FNightBalance& Out);
    static FNightBalance Scale(double BodyCm2,double HeadCm2);
    static FNightBalance Measure(const FNightRig& Rig,int Resolution=Grid,int Subviews=1);
    float Damage(bool High) const { return High?Critical:Body; }
};
