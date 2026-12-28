#pragma once
#include "CoreMinimal.h"
#include "Templates/PimplPtr.h"

class USceneComponent;

namespace ShoalArt
{
    /**
     * Birds for the whole island: a breed for each region, terns along the coast, and one old crane that carries a
     * lantern high over all of it. Only the few flocks nearest the camera are drawn. They are scenery and nothing
     * else: no collision, shadows, replication or shared randomness, and a machine that cannot render builds none.
     */
    struct FFlightArt
    {
        /** Raises the flocks around the middle of the island, already in flight. Calling it again starts afresh. */
        void Begin(USceneComponent* Landscape);
        /** Moves the birds on and brings the nearest flocks to the camera, at once if the view has just cut. */
        void Tick(float SecondsDelta);

    private:
        struct FAviary;
        TPimplPtr<FAviary> Aviary;
    };
}
