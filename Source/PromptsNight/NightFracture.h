#pragma once
#include "CoreMinimal.h"

struct FNightRig;

namespace NightFracture
{
    constexpr float Duration=1.48f;
    constexpr float Contact=.48f;
    constexpr float Marks[]={Contact+.113f,Contact+.231f,Contact+.36f};
}

// Render-only remap made by the skin reader. Render triangles have the
// original winding and bone weights. Only the edges of pieces are split.
struct FNightFractureLayout
{
    struct FSlot
    {
        uint32 Source;
        float Plate;
    };
    TArray<FSlot> Slots;
    void Cut(FNightRig& Rig,TArray<uint32>& Indices);
};
