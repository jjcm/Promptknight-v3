#pragma once
#include "CoreMinimal.h"
#include "NightGripper.h"

struct FNightRig;
struct FNightFrame;
struct FNightTrack;

/** Samples of the fitted skin that carry a mounted prop. Each lobe can
 *  supply a different separating plane, including a folded wing or tail. */
struct FNightHarness
{
    // The pin is a skinned vertex on the lowest point of a foot or
    // belly. The two independent links pass either side of the sight.
    FNightGripper Gripper;
    int Pin[2]={INDEX_NONE,INDEX_NONE};
    // A pincer socket lies in free space between the upper and lower
    // jaws. Its offset and aperture are fitted from the actual mesh.
    struct FJaw
    {
        int Bone=INDEX_NONE;
        FVector3f Offset=FVector3f::ZeroVector;
        float Radius=0;
    };
    FJaw Jaw[2];
    bool Paired() const {return Jaw[0].Bone>=0 && Jaw[1].Bone>=0;}
    struct FArm
    {
        FVector Stud,Foot,Pivot,Bend;
        FArm(int Gun,int Side,FVector PinInGear);
    };
    FVector Contact(const FNightRig& Rig,TConstArrayView<FTransform> Space,int Side) const;
    void FitPins(const FNightRig& Rig);
    void FitSeat(const FNightRig& Rig);
    void FitTracks(FNightRig& Rig) const;
    FVector3f Balance(const FNightRig& Rig,TConstArrayView<FVector3f> P,TConstArrayView<FQuat4f> R,
        const FNightFrame& Frame,int Gun,int Other,float Lerp) const;
    static constexpr int NumParts=6;
    int Base=INDEX_NONE;
    TArray<int> Parts[NumParts];
    TArray<FVector3f> Planes;
    TArray<FVector3f> Carrier[5];
    struct FDrum
    {
        TArray<FVector3f> Hull;
        FVector3f Rail;
        int Model;
    };
    TArray<FDrum> Drums[5];

    void Bind(const FNightRig& Rig);
    FVector3f Extension(const FNightRig& Rig,TConstArrayView<FVector3f> P,
        TConstArrayView<FQuat4f> R,const FNightFrame& Frame,int Gun,int Alternate,float Lerp) const;
    float Foresee(const FNightRig& Rig,const FNightTrack& Track) const;
};
