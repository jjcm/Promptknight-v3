#pragma once
#include "CoreMinimal.h"
#if !UE_BUILD_SHIPPING
class ANightPilot;
class ANightState;
class ANightFighter;
namespace NightExcursionCheck
{
    void Crew(ANightPilot& Pilot,ANightState& Match,TFunctionRef<void(const TCHAR*)> Capture);
    bool Visit(ANightPilot& Pilot,ANightFighter& Hero,int Frame,TFunctionRef<void(const TCHAR*)> Capture);
    bool Album(ANightPilot& Pilot,ANightFighter& Hero,int Frame,TFunctionRef<void(const TCHAR*)> Capture);
}
#endif
