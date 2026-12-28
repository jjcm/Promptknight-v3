#pragma once
#include "CoreMinimal.h"

/** One standing surface in body space. A probe lives only for the duration
 *  of Drive. The mover and the visible sole have different ground origins. */
struct FNightGround
{
    struct FPatch
    {
        FVector3f Up=FVector3f::UpVector;
        float Z=0;
    };

    /** Account for capsule clearance on flat ground and the rounded bottom
     *  of the capsule on an incline. Origin is the uncorrected mesh base. */
    bool Place(const UWorld* Scene,FVector Origin,FQuat Facing,bool Sliding=false);
    /** Find the supporting triangle under this ankle in the current pose. */
    bool Sample(FVector3f Ankle,FPatch& Contact) const;
    FVector3f Normal() const {return Up;}
    FVector3f Stance(float HalfLength,float HalfWidth) const;
    float Offset() const {return Lift;}
    void UsePlatform(FVector3f Normal=FVector3f::UpVector) {Platform=true;Up=Normal;}
private:
    bool Platform=false,SlidingOnGround=false;
    const UWorld* World=nullptr;
    FVector Center=FVector::ZeroVector;
    FQuat Turn=FQuat::Identity;
    FVector3f Up=FVector3f::UpVector;
    float Lift=0;
    bool Trace(FVector P,float Above,float Below,FPatch& Out) const;
};

struct FNightRig;
struct FNightFrame;

/** Distributed support on a moving belly or tentacle. Each sample remains
 *  attached by all four of its skin weights, including the rolls at bends. */
struct FNightBelly
{
    static constexpr int Zones=41;
    struct FProbe { int Vertex; int Zone; };
    // The armed pair never takes part in the free-arm solver.
    struct FStrand
    {
        int Bones[10]={};
        bool Valid=false;
    };
    struct FSupport
    {
        FVector3f At=FVector3f::ZeroVector;
        FVector3f Up=FVector3f::UpVector;
        float Gap=BIG_NUMBER;
    };
    FStrand Free[8];
    TArray<FProbe> Probes,Wrap[2],Brace,Rims[2];
    TArray<int> Mantle;
    TArray<FVector3f> Sight;
    FVector3f Extend(const FNightRig& Rig,TConstArrayView<FVector3f> P,
        TConstArrayView<FQuat4f> R,const FNightFrame& Frame,int Gun,int Next,float Swap) const;

    void Bind(const FNightRig& Rig);
    float Height(const FNightRig& Rig,const FNightGround& Ground,
                 TConstArrayView<FVector3f> Joints,TConstArrayView<FQuat4f> Rotations,
                 FVector3f Up,FSupport* Contacts=nullptr,bool OmitGrip=false) const;
};
