#pragma once
#include "CoreMinimal.h"

struct FNightRig;

// Fitted once, from the actual seated character. Never scale a driver.
// Changes to a seat affect the trim, never the collision hull or shot scale.
struct FNightSeatFit
{
    FVector3f Shift=FVector3f::ZeroVector;
    struct FPaw
    {
        int Foot=INDEX_NONE;
        FVector3f Goal=FVector3f::ZeroVector;
    };
    FPaw Rear[2];
    double PadHeight=0.;
    double Runner=0.;
    float Tilt=0;
    // A zero height means the free hip fit is still being measured.
    float Forward=0,Height=0;
    double Recess=0.;
    bool LowBack=false;
    bool Reach=false;
    bool StowGuard=false;
    void Fit(FNightRig& Rig);
    void Place(USceneComponent* Pan,USceneComponent* Back,double Stowed,bool Show=true) const;
};
