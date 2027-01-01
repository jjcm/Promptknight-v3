#pragma once
#include "CoreMinimal.h"

class USceneComponent;

// This lives beside ShoalArt because NightGarden.cpp has a Flora::FDrift that
// it names without the prefix from inside ShoalArt. A second one declared there
// would make that name ambiguous. ShoalArt::FDrift below still finds this one.
namespace ShoalAir
{
    // What the wind carries near the ground around the local camera: tea leaves,
    // snow crystals, petals, maple keys, sand, grass floss, salt flakes and marsh
    // lights, each chosen from the climate it flies over. Cosmetic and local: no
    // collision, no shadows, and nothing at all on a headless machine.
    struct FDrift
    {
        FDrift();
        ~FDrift();
        FDrift(const FDrift&)=delete;
        FDrift& operator=(const FDrift&)=delete;

        // Once a frame on the main thread, also while the island is closed so
        // that it can hide. Eye and Look are the active camera in world space.
        // Travel is world velocity, independent of camera rotation. One mesh
        // component on the island carries all the local air.
        void Scatter(FVector Crown,double Time);
        void Step(USceneComponent* IslandRoot,FVector Eye,FVector Look,float Clock,float Dt,bool OnIsland,
                  bool Detail=true,FVector Travel=FVector::ZeroVector);
    private:
        struct FState;
        TUniquePtr<FState> State;
    };
}
namespace ShoalArt
{
    using namespace ShoalAir;
}
