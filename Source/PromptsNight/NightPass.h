#pragma once
#include "CoreMinimal.h"

// Only the scoped game token belongs here. Passwords stay in the browser.
namespace NightPass
{
#if PLATFORM_MAC || PLATFORM_WINDOWS
    FString Read();
    bool Store(const FString& Token);
    void Erase();
#else
    inline FString Read(){return {};}
    inline bool Store(const FString&){return false;}
    inline void Erase(){}
#endif
}
