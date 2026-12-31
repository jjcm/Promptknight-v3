#pragma once
#include "CoreMinimal.h"
class ANightIsland;
struct FNightScarps;
void NightUpdateScarps(TSharedPtr<FNightScarps>& Faces,ANightIsland& Island,FVector Camera,bool Stream);

#if !UE_BUILD_SHIPPING
bool NightCheckScarps();
#endif
