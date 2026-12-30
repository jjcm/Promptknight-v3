#pragma once
#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
class ANightPilot;
class ANightFighter;
class ANightState;
namespace NightCombatCheck
{
    void Crew(ANightPilot& Pilot,ANightState& Match,TFunctionRef<void(const TCHAR*)> Capture);
    bool Visit(ANightPilot& Pilot,ANightFighter& Hero,int Frame,TFunctionRef<void(const TCHAR*)> Capture);
    bool Handling(ANightPilot& Pilot,ANightFighter& Hero,ANightFighter& Enemy,int Frame,int Scale,TFunctionRef<void(const TCHAR*)> Capture);
}
#endif
