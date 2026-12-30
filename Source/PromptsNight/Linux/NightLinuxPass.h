#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"

// Calls into Secret Service may involve the desktop. Keep all of them off
// the render and game threads. A fresh slot on each link isolates late replies.
class FNightLinuxPass
{
public:
    void Restore();
    void Remember(const FString& Token);
    void Forget();
    bool Poll(FString& Token,bool& SaveFailed);
    void StopReading(){Loading.Reset();}
private:
    TFuture<FString> Loading;
    TFuture<int> Saving;
    FString Slot;
};
