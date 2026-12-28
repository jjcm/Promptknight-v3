#pragma once
#include "NightGarden.h"
#include "NightSeascape.h"

struct FNightLandscape;

namespace ShoalArt
{
    /** Open-air landmarks and waymarkers along the painted paths. Siting,
        panels and cover are identical with or without a renderer. Call after
        Ecology.Plant, so every tree and rock is already in Obstacles, and
        before the caches are grounded and the obstacles are indexed. */
    void LayTrails(FNightLandscape& Island,Reef::FReefMesh& Craft,FNursery& Garden,FPort& Port);
}
