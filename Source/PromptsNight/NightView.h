#pragma once
#include "CoreMinimal.h"
struct FNightRig;

/** Computed once from the authored poses. A stationary camera should
 *  never follow the bounce of an elbow, wingtip or tentacle. */
struct FNightFraming
{
    static constexpr int Stops=13;
    float Edge[Stops]={};
    void Bind(const FNightRig& Rig);
    float Reach(float Pitch) const;
};

/** Shared by the playing camera, server-side shot convergence, and rig tests. */
struct FNightView
{
    double Height=0, Raise=0, Arm=0, Offset=0;
    static float Eye(const FNightRig* Rig,float Crouch);
    static FNightView Plan(const FNightRig* Rig,double Pitch,float Ads,float Crouch,bool Gliding=false);
};
