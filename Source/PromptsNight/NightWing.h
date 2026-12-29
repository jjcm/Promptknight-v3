#pragma once
#include "CoreMinimal.h"

struct FNightRig;
struct FNightFrame;

/** Fit the end of the authored fall to the floor under the body. */
struct FNightWingRest
{
    int Shoulder[2]={INDEX_NONE,INDEX_NONE};
    float Raise[2]={};
    void Bind(const FNightRig& Rig);
    void Apply(FNightFrame& Frame,float Contact) const;
};

struct FNightWing
{
    FTransform Wing;
    FVector Anchor[2], Bridle[2];
    FVector End(int Side,int Span) const;
};

/** Two fasteners carried by real skin vertices. The span and the keel
 *  height are measured from the individual gliding performance. */
struct FNightRiser
{
    int Mount[2]={INDEX_NONE,INDEX_NONE};
    double Height=276;
    double Width=1;
    double ForkHeight=42.;
    double PackRake=0.;
    double PackReach=32.;
    void Bind(const FNightRig& Rig);
    FNightWing Fly(const FNightRig& Rig,TConstArrayView<FTransform> Pose,double Time,
                   FVector Air,double Fold=0) const;
};
