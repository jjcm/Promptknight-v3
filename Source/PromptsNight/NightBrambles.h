#pragma once
#include "ReefGeometry.h"

// Low screening shrubs for the eight painted regions of the Shoals. They fill
// the step between ankle-high flowers and the canopy.
// Pure geometry: no UObjects, assets, world queries or shared state, so any
// thread may call these. The same arguments always append the same triangles.
//
// Regions run in ENightRegion order. In each of them variant 0 spreads low and
// wide, 1 stands upright and 2 is a sparse statement with small companions.
// Any other number appends nothing.
//
// The ground is at zero and stems run 35 cm below it. A shrub has no trunk and
// needs no collider: its foliage parts, and daylight shows between the stems.
// Vertices are packed like those of WildTree. UV0 is roughness and metal, and
// vertex alpha is glow.
namespace ShoalArt
{
    // Between 420 and 600 triangles, for the first 45 metres.
    void WildShrub(Reef::FReefMesh& M,int Region,int Variant);
    // The same plant from the same stems in 65 to 105 triangles.
    void WildShrubFar(Reef::FReefMesh& M,int Region,int Variant);
}
