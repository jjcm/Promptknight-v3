#pragma once
#include "CoreMinimal.h"
#if !UE_BUILD_SHIPPING
struct FNightFrame;
struct FNightRig;

/** Optional live-replay audit against the same rigid surfaces used for the
    offline fits. Includes the effects of pose blending, floor and IK. */
class FNightTouch
{
public:
    bool Begin(const FNightRig& Rig);
    void Observe(TConstArrayView<FVector3f> P,TConstArrayView<FQuat4f> R,const FNightFrame& Pose,
                 int Profile,int Gun,int Weapon,int Hz,int Index,float Free);
    int Label(FName Clip) { Cue=Clip.ToString();return -1; }
    bool Finish(const FString& FileName) const;
private:
    struct FDistance
    {
        int X=0,Y=0,Z=0;
        float Step=0;
        FVector3f Origin,Extent;
        const int8* Data=nullptr;
        float Sample(FVector3f V) const;
        FORCEINLINE float Part(FVector3f V,float Limit) const
        {
            // The two moving shells have a verified positive collar. The
            // distance to the grid already bounds the trilinear answer.
            if(V.X<Origin.X-Limit || V.Y<Origin.Y-Limit || V.Z<Origin.Z-Limit ||
               V.X>Extent.X+Limit || V.Y>Extent.Y+Limit || V.Z>Extent.Z+Limit)return BIG_NUMBER;
            return Sample(V);
        }
    };
    struct FSite
    {
        FVector3f Offset[4];
        uint8 Joint[4],Weight[4];
        float Area=0;
        int Id=0;
    };
    const FNightRig* Mounted=nullptr;
    uint32 Epoch=0;
    TArray<uint32> Seen;
    TArray<FSite> Sites[2];
    TArray<int32> Weights;
    TArray<uint8> Storage;
    FDistance Field[15];
    FVector3f Axes[5][2];
    FString Name,Report,Cue,Detail;
    const FNightRig* Character=nullptr;
    bool Trace=false;
    int Wrist[2]={},Tip[2]={};
    TBitArray<> Hands;
};
#endif
