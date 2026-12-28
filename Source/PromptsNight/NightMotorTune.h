#pragma once
#include "CoreMinimal.h"

struct FNightMotorTune
{
    float Cruise=1,Motor=1,Rack=1,Steer=1,Bite=1,Brake=1;
    static FNightMotorTune At(int Seats,bool Edition,float Surface)
    {
        // Only immutable, replicated chassis data and local road samples.
        // The client evaluates this same curve while replaying inputs.
        if(!Edition)return {};
        const float Road=FMath::SmoothStep(.15f,.96f,Surface);
        const auto Mix=[Road](float Track,float Asphalt){return FMath::Lerp(Track,Asphalt,Road);};
        if(Seats==1)
            return {Mix(1.062f,.982f),Mix(1.24f,1.12f),1.19f,1.12f,Mix(1.42f,1.f),1.06f};
        if(Seats==2)
            return {Mix(.93f,1.17f),Mix(.90f,1.21f),1.05f,Mix(.93f,1.02f),Mix(.74f,1.27f),Mix(.84f,1.13f)};
        return {Mix(.98f,.95f),Mix(1.18f,.97f),.91f,.87f,Mix(1.61f,1.13f),1.04f};
    }
};
