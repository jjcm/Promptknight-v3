#pragma once

#include "CoreMinimal.h"
#include "NightRules.h"

// Capsule aim stays authoritative. This is the displacement of the local
// controls from the player's intended aim, in degrees (yaw, pitch).
struct FNightRecoil
{
    FVector2D Offset=FVector2D::ZeroVector,Velocity=FVector2D::ZeroVector;
    float Last=-10.f;
    int Cycle=0,Model=-1;
    double Frequency=19.;

    void Impulse(int Gun,int Variant,float Power,float Time)
    {
        const int Next=Gun*NightRules::Variants+Variant;
        if(Model!=Next || Time<Last || Time-Last>.36f)Cycle=0;
        Model=Next;
        Last=Time;
        static constexpr double Response[]={18.8,21.8,19.2,15.1,13.7};
        Frequency=Response[FMath::Clamp(Gun,0,4)];
        // Repeating drift can be learned and counter-steered. Keep the first
        // shot almost vertical. An impulse of e*w peaks at one degree.
        static constexpr double Walk[]={.037,.16,.24,.32,.09,-.14,-.31,-.25,-.11,.07};
        const double Side=Walk[Cycle%UE_ARRAY_COUNT(Walk)]*(Variant==1?-1.:1.);
        const double Arc=FMath::Min(Cycle,4)*.029+.51;
        Velocity+=FVector2D(Side*.76,Arc)*Power*2.718281828*Frequency;
        Cycle=(Cycle+1)%UE_ARRAY_COUNT(Walk);
    }
    FVector2D Advance(double Dt,FVector2D Hand)
    {
        // Only return the uncorrected part of a kick. Don't fight a player
        // pulling down on the mouse. Integrate a critically damped spring
        // exactly, including frames longer than the time to peak.
        for(int Axis=0;Axis<2;++Axis)
        {
            double& X=Offset[Axis];
            if(X*Hand[Axis]<0.)
            {
                const double Catch=FMath::Min(1.,FMath::Abs(Hand[Axis]/X));
                if(Velocity[Axis]*X<0.)Velocity[Axis]*=1.-Catch;
                X*=1.-Catch;
            }
        }
        const double Fade=FMath::Exp(-Frequency*Dt);
        const FVector2D Old=Offset;
        const FVector2D Slope=Velocity+Offset*Frequency;
        Offset=(Offset+Slope*Dt)*Fade;
        Velocity=(Velocity-Slope*(Dt*Frequency))*Fade;
        if(Offset.IsNearlyZero(.00002) && Velocity.IsNearlyZero(.0004))
            Offset=Velocity=FVector2D::ZeroVector;
        return Hand+Offset-Old;
    }
};

struct FNightBloom
{
    float Heat=0,At=-20;
    int Model=-1;
    float Current(int Gun,int Variant,float T) const
    {
        if(Model!=Gun*NightRules::Variants+Variant || T<At)return 0;
        return FMath::Max(0.f,Heat-(T-At)*(Gun==NightRules::SMG?2.75f:2.f));
    }
    void Spent(int Gun,int Variant,float T)
    {
        const float Cost=Gun==NightRules::SMG?.336f:Gun==NightRules::Rifle?.41f:.36f;
        Heat=FMath::Min(1.f,Current(Gun,Variant,T)+Cost);
        At=T;
        Model=Gun*NightRules::Variants+Variant;
    }
};
