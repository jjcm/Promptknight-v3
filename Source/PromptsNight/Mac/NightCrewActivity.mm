#include "CoreMinimal.h"
#if PLATFORM_MAC
#import <Foundation/NSProcessInfo.h>

// Coalescing a background Mac's frame waits into 100 ms batches delays
// input, skin receipts and all peers of a covered listen server. Only
// request precise timing while other players rely on this instance.
struct FNightCrewActivity
{
    id<NSObject> Ticket=nil;

    FNightCrewActivity()
    {
        const NSActivityOptions Options=NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical;
        Ticket=[[NSProcessInfo processInfo] beginActivityWithOptions:Options
            reason:@"Playing or loading a multiplayer round of PromptKnight"];
#if !__has_feature(objc_arc)
        [Ticket retain];
#endif
        UE_LOG(LogTemp,Display,TEXT("Night multiplayer timers active %d"),int(Ticket!=nil));
    }

    ~FNightCrewActivity()
    {
        if(!Ticket)return;
        [[NSProcessInfo processInfo] endActivity:Ticket];
#if !__has_feature(objc_arc)
        [Ticket release];
#endif
        UE_LOG(LogTemp,Display,TEXT("Night multiplayer timers released"));
    }
};

TSharedPtr<FNightCrewActivity> BeginNightCrewActivity()
{
    return MakeShared<FNightCrewActivity>();
}
#endif
