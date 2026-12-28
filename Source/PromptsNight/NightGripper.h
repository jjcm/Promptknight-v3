#pragma once
#include "CoreMinimal.h"
struct FNightRig;
struct FNightDrive;

// Two retractable grippers fit the character's harness when it has no
// forelimbs. All points are centimetres from the performer's origin.
struct FNightGripper
{
    int Pads[2]={INDEX_NONE,INDEX_NONE};
    bool Fitted() const { return Pads[0]>=0 && Pads[1]>=0 && Pads[0]!=Pads[1]; }
    void Fit(const FNightRig& Rig);
    FVector Pad(const FNightRig& Rig,TConstArrayView<FTransform> Skeleton,int Side) const;
    struct FArm
    {
        FVector Root,Elbow,Wrist,Grip;
        FVector Forward,Right,Up;
        double Amount=0;
    };
    static double Weight(const FNightDrive& Driver);
    static FArm Solve(const FNightDrive& Driver,int Side,FVector Attachment);
};
