#pragma once
#include "CoreMinimal.h"

struct FNightRig;
struct FNightFrame;

/** Sparse sample of the actual right sleeve and front plate. Used after
 *  blending, when the torso and aiming layer can face different ways. */
struct FNightStock
{
    TArray<int32> Sites,Arm;
    // Robust support planes of the torso, in chest space. Shared by every
    // instance of this skin, independent of its proportions or clothing.
    TArray<FVector4f> ChestPlanes;
    float SleeveGap(FVector3f Elbow,FVector3f Wrist) const;
    TArray<int32> Joints;
    TArray<int32> Legs,Lower;
    int32 Forearm=INDEX_NONE;
    int32 Sleeve[2]={INDEX_NONE,INDEX_NONE};
    bool IsForearm(int J) const { return J==Forearm || J==Sleeve[0] || J==Sleeve[1]; }
    void Bind(const FNightRig& Rig);
    float Raise(const FNightRig& Rig,TConstArrayView<FVector3f> P,
        TConstArrayView<FQuat4f> Q,const FNightFrame& Pose,int32 Gun) const;
    FVector4f Relief(const FNightRig& Rig,TConstArrayView<FVector3f> P,
        TConstArrayView<FQuat4f> Q,const FNightFrame& Pose,int32 Gun,FVector4f Last,float Step,
        TFunctionRef<void(FVector4f)> Place,float Projection) const;
    float Advance(const FNightRig& Rig,TConstArrayView<FVector3f> P,
        TConstArrayView<FQuat4f> Q,const FNightFrame& Pose,int32 Gun,bool ForearmOnly=false,
        FVector3f Feed=FVector3f::ZeroVector) const;
};
