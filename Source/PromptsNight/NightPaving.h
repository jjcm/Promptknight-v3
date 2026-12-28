#pragma once
#include "CoreMinimal.h"

class USceneComponent;
class UProceduralMeshComponent;

// The paved roads of Lantern Shoals: the coast circuit through eight towns, and six spokes that
// join it to Lantern Plaza. They lie on the centrelines that archipelago.py paints, which reach
// this side through NightPaving.inl. Every other link and every doorstep path stays dirt.
//
// Nothing here moves the ground, a collider or the painted road field. NightReach::Paved, in
// NightAtlas.h, is the one question that play asks of it. The rest is for whoever draws the island.
namespace NightPaving
{
    // The carriageway in cm, and the band across each edge over which NightReach::Paved falls
    // from one to nothing. Asphalt ends in the middle of that band, 300 cm from the centreline.
    constexpr double Width=600.,Shoulder=60.;

    /** The pavement over one terrain tile, cut along every fold of the ground beneath it. */
    struct FSlab
    {
        TArray<FVector> P,N;
        // Lane is cm to the left of the centreline, then cm along a bay of nine metres.
        // Gate is how much of the centre line shows, then how much of the asphalt near an end.
        TArray<FVector2D> Lane,Gate;
        // Two dice for the bay, how much of the edge line shows, and the shade of the slope.
        TArray<FLinearColor> Tint;
        TArray<int32> I;
        /** Game thread only. It has no collision and casts no shadow. */
        UProceduralMeshComponent* Render(USceneComponent* Root) const;
    };

    /** Plain geometry, tile by tile. It needs the island's survey and touches no world. */
    void Lay(TArray<FSlab>& Slabs);
#if !UE_BUILD_SHIPPING
    bool Audit();
#endif

    /** Distance in cm from the middle of the nearest paved road. Anything beyond Limit comes back as Limit. */
    double Stray(FVector2D P,double Limit);

    // A sample ahead in the better-travelling lane of a nearby road.
    // Returns false when the local pavement leads away from the goal.
    bool Guide(FVector2D Here,FVector2D Goal,double LookAhead,FVector2D& Point);
    // Continuous out-and-back circuit in cm. Join Last() to [0] once.
    TArray<FVector2D> CaravanLoop();
}
