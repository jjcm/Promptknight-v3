#pragma once
#include "CoreMinimal.h"
#include "NightBotProfile.h"

class ANightBuggy;
class ANightMode;

namespace NightBots
{
    // The brain controls buttons; the regular vehicle movement, collision,
    // boost, seating and exit code stays authoritative for every passenger.
    struct FBotTrip
    {
        TWeakObjectPtr<ANightBuggy> Candidate;
        FVector Destination=FVector::ZeroVector;
        float NextCheck=0,WalkUntil=0;
        bool Approach(ANightFighter& Who,ANightMode& Host,const FNightCircle& Zone,ERole Style,
            FVector& Goal,float T,bool Balked,bool Urgent);
        bool Enter(ANightFighter& Who,ANightMode& Host,float T);
        void Update(ANightFighter& Who,ANightMode& Host,ERole Style,const FNightCircle& Zone,
            ANightFighter* Enemy,float T);
        void Cancel(float T,bool Inaccessible=false);
        bool Approaching() const {return Candidate.IsValid();}
#if !UE_BUILD_SHIPPING
        int Boards=0,Exits=0,Attempts=0,Changes=0,Rams=0,Boosts=0;
        float Odometer=0,Top=0;
#endif
    private:
        // Don't immediately loop back to the same inaccessible parked car.
        TWeakObjectPtr<ANightBuggy> Skipped;
        FVector ParkedAt=FVector::ZeroVector;
        float AvoidUntil=0;
        FVector Rest=FVector::ZeroVector;
        uint8 Keys=0;
        float CourseAt=0,Started=0,WaitUntil=0,ReverseTo=0,CheckAt=0,LastGain=0,StoppingAt=0;
        double PreviousArc=0,Closest=MAX_dbl;
        int Backups=0;
        bool Exiting=false,Reversing=false;
        bool Exit(ANightFighter& Who,ANightBuggy& Motor,float T);
        uint8 Drive(ANightFighter& Who,ANightMode& Host,ERole Style,const FNightCircle& Zone,ANightFighter* Enemy,float T);
    };
}
