#pragma once
#include "CoreMinimal.h"

class USceneComponent;
struct FNightBlock;
enum class ENightPart : uint8;

namespace ShoalArt
{
    // Short-lived breakage for the common building kit. Cosmetic and local:
    // no collision, no shadows, and nothing at all on a headless machine.
    // Hold one by value for the whole island. The first impact creates a
    // single mesh component on Root's actor and every later one shares it.
    // Trees that go down are the exception: NightFelling.h has those.
    struct FBreakFX
    {
        FBreakFX();
        ~FBreakFX();
        FBreakFX(const FBreakFX&)=delete;
        FBreakFX& operator=(const FBreakFX&)=delete;

        // Records an event for the next Tick, where a whole collapse is ranked
        // together and shares one fixed budget. Broken=false chips a standing
        // panel at Hit. Broken=true takes the box apart, so hide the panel in
        // the same frame. Outward is the normal of the struck face, towards
        // the attacker. Pass zero for a part that lost its support: it drops.
        // Hit may then be the failed support. Cracks start at the nearest edge.
        void Impact(USceneComponent* Root,const FNightBlock& Block,ENightPart Kind,
                    FVector Hit,FVector Outward,int Seed,bool Broken,FVector Wake=FVector::ZeroVector);
        // Once a frame, after that frame's impacts, and also while the island
        // is closed so it can let go of its debris. Returns at once when idle.
        void Tick(float Dt);
    private:
        struct FYard;
        TUniquePtr<FYard> Yard;
    };
}
