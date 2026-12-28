#pragma once
#include "ReefGeometry.h"

namespace ShoalArt
{
    // Sculpted ground cover for the eight climates, numbered as ENightRegion.
    // Variants 0 and 1 carpet a meadow, 2 and 3 are taller accents to place
    // sparingly and 4 is thin filler. Each call appends one deterministic patch
    // around the origin: ground at zero, stalks rooted 12 to 23 cm below it, +X
    // downwind. Patches stream downwind and are lopsided on purpose, so random
    // yaw hides the repeats. Windward is combed and wants a yaw near zero.
    //
    // Plain geometry, safe on any thread. It is made for M_Wind, where UV0.X
    // is the depth that buries the whole patch at range and UV0.Y is how far
    // each vertex sways. Vertex alpha holds glow for lanterns and lures.
    int PatchCount(int Region);
    void WildPatch(Reef::FReefMesh& M,int Region,int Variant);
}
