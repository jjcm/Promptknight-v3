#pragma once
#include "CoreMinimal.h"
#include "NightBotProfile.h"

class ANightEvent;
class ANightMode;
namespace NightBots
{
    bool OpenPassage(ANightFighter& Who,FVector Direction);
    // Short detours from the normal roaming plan. Long approaches use the
    // island network. Platform and doorway steps are in the object's frame.
    struct FVisit
    {
        bool Route(ANightFighter& Who,ANightMode& Host,ERole Style,FRandomStream& Random,
            const FNightCircle& Zone,float T,bool Balked,FVector& Goal);
        void Cancel(float T);
        bool Busy() const {return Objective.IsValid();}
        bool Local=false,Wait=false;
        float GatheringUntil=0;
#if !UE_BUILD_SHIPPING
        bool Contested=false,CableRide=false,Opened=false,OnTrain=false;
        int VisitStep() const {return Busy()?int(Leg):INDEX_NONE;}
#endif
    private:
        enum class ELeg : uint8 { Road, Lift, Unhook, Platform, Enter, Boarded, Exit, Return, Align, Descend };
        ELeg Leg=ELeg::Road;
        TWeakObjectPtr<ANightEvent> Objective,Platform,Car,Previous;
        float Next=0,Until=0,IgnoreUntil=0;
        float StillSince=-1.f;
        FVector LastApproach=FVector::ZeroVector;
        bool Choose(ANightFighter& Who,ANightMode& Host,ERole Style,FRandomStream& Random,
            const FNightCircle& Zone,float T);
        bool Station(ANightFighter& Who,ANightMode& Host,float T,FVector& Goal);
    };
}
