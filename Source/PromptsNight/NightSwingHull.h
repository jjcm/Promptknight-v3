#pragma once
#include "CoreMinimal.h"

struct FNightRig;
struct FNightFrame;

/** Samples from the player's own skin. Built on the import thread and
 *  evaluated in the moving tool frame only while that tool is equipped. */
struct FNightSwingHull
{
    // One bound per influence in each rest-space neighbourhood. The
    // deformed vertex lies in the convex hull of its bone transforms.
    struct FBound
    {
        FVector3f Center;
        float Radius;
        int32 Joint;
    };
    struct FBlock {int32 Start,End,First,Stop;};
    TArray<FBlock> Blocks;
    TArray<FBound> Limits;
    TArray<int32> Sites,HeadSites,BootSites,Coil[2];
    TArray<uint8> Gripping;
    // Distance from pelvis to the underside of a low, torso-weighted body.
    float PelvisDepth=0.f;
    void Bind(const FNightRig& Rig);
    FVector3f Clearance(const FNightRig& Rig,TConstArrayView<FVector3f> P,TConstArrayView<FQuat4f> Q,
        const FNightFrame& Frame,float Extension,FVector3f Normal,FVector3f Last,float Dt,bool Flying,FVector3f Hint) const;
};
