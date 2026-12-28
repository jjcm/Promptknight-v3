#pragma once
#include "CoreMinimal.h"

class ANightState;

// The display and the stall detector share a single measure of world
// preparation. Asset streaming starts before the island actor exists.
struct FNightBoarding
{
    static float Land(const ANightState& State);
    static float BeforeIsland(float Streamed,bool Surveyed)
    {
        return .10f*FMath::Clamp(Streamed,0.f,1.f)+(Surveyed?.02f:0.f);
    }
    static float Building(float Complete){return FMath::Lerp(BeforeIsland(1.f,true),1.f,Complete);}

    double Since=0.;
    double Best=-1.;
    uint64 LastFrame=0;
    bool Stalled(double Progress,double Now,uint64 Frame,bool Online)
    {
        if(Progress>Best)
        {
            Best=Progress;
            Since=Now;
            LastFrame=Frame;
        }
        // Async loading and formation consume a finite number of requests
        // each frame. Give them a chance after a long draw or app resume.
        // Fast fixed-step tests still need to respect the real disk clock.
        return Now-Since>(Online?48.:25.) && Frame-LastFrame>=90;
    }
};
