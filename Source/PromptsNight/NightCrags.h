#pragma once
#include "ReefGeometry.h"

// Cover stones for the eight painted regions of the Shoals, two to a region.
// Pure geometry: no UObjects, assets, world queries or shared state, so any
// thread may call these. The same arguments always append the same triangles.
//
// A stone lies on the origin with the ground at zero and its foot at -50 cm.
// It fills one solid box centred at (0,0,26) with half extents (100,85,71).
// Peaks stop near 124 cm. From the knee up the mass keeps within about 130 cm
// along X and 115 along Y. Only its foot and loose pieces reach 150 and 126.
// Use M_Lacquer: vertex alpha is glow, UV0 is roughness and metal.
namespace ShoalArt
{
    // Regions run in ENightRegion order. Anything else appends nothing.
    void Crag(Reef::FReefMesh& Out,int Region,int Variant);
    // The same stone from the same cuts in 120 to 270 triangles.
    void CragFar(Reef::FReefMesh& Out,int Region,int Variant);
}
