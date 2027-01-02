#pragma once
#include "CoreMinimal.h"
#include "NightDescent.generated.h"

// The root reserves the landing for the next support query. A common
// timestamp moves the load and its collision on each machine, even when
// this actor becomes relevant to a connection part way through the fall.
USTRUCT()
struct FNightDescent
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize10 From=FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantize10 To=FVector::ZeroVector;
    UPROPERTY() float Start=-1.f;
    UPROPERTY() float Duration=0.f;
    // Optional upward velocity from a defeated player's inventory.
    UPROPERTY() float Launch=0.f;
    UPROPERTY() bool Toss=false;

    bool Plan(FVector Current,FVector Goal,float Now,double Gravity)
    {
        const float Time=float(FMath::Sqrt(2.*FMath::Max(0.,Current.Z-Goal.Z)/FMath::Max(100.,-Gravity)));
        if(Time<=.09f)
        {
            *this=FNightDescent{};
            return false;
        }
        From=Current;
        To=Goal;
        Start=Now;
        Duration=Time;
        Launch=0.f;
        Toss=false;
        return true;
    }
    double Progress(float Now) const
    {
        return Start<0.f || Duration<=0.f?1.:FMath::Clamp((double(Now)-Start)/Duration,0.,1.);
    }
    FVector At(double T) const
    {
        // Slide across to clear other chests and staircases. Maintain a
        // gravity curve vertically, including when the landing is offset.
        // An impulse separates the silhouettes immediately. Ordinary
        // support collapses still accelerate smoothly from rest.
        const double Travel=Toss?T*(2.-T):T*T*(3.-2.*T);
        FVector P=FMath::Lerp(FVector(From),FVector(To),Travel);
        P.Z=FMath::Lerp(From.Z,To.Z,T*T)+Launch*Duration*T*(1.-T);
        return P;
    }
};
