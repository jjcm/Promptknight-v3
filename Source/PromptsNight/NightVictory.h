#pragma once
#include "CoreMinimal.h"

struct FNightRig;
struct FMinimalViewInfo;
class ANightFighter;

// A convex envelope for the complete gesture, plus one for the settled
// idle. Fit the camera once to the action, never chase a waving hand.
struct FNightVictory
{
    struct FOutline
    {
        TArray<FVector3f> Points;
        FVector Compose(FRotator View,double Aspect) const;
    };
    FOutline Action,Idle;
    double Duration=3.;
    static constexpr double Lens=48.;
    void Bind(const FNightRig& Rig);
    FVector Compose(FRotator View,double Aspect,double Elapsed) const;
};

struct FNightFinishView
{
    TWeakObjectPtr<class URectLightComponent> Key,Edge,Fill;
    void Illuminate(const ANightFighter& Fighter,double Age,double Height);
    void Present(const ANightFighter& F,double Elapsed,FVector& Eye,FRotator& Face,float& Field);
};
