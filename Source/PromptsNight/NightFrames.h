#pragma once

#if !UE_BUILD_SHIPPING
// Optional output for the developer-only offscreen exercise player.
namespace NightFrames
{
    bool Start(const FString& Folder);
    void Finish();
}
#endif
