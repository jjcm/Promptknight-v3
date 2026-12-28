#pragma once
#include "CoreMinimal.h"

enum class ENightRegion : uint8
{
    Lantern, Beacon, Koi, NightMarket, Sunwash, Windward, Saltglass, Moon
};

// The generator writes one continuous painted island. Every lookup, including
// playable ground, bot routes, tide, chart, grass and the overview material,
// uses the same orientation: world +X runs right and world +Y runs down in
// the stored raster. The tactical chart rotates this to +X up.
namespace NightReach
{
    constexpr double Half=192000.;
    constexpr int Grid=1024;
    constexpr double Pitch=2.*Half/Grid;
    constexpr double Radius=167500.;
    struct FClimate
    {
        float Weight[8]{};
        FLinearColor Paint=FLinearColor::White;
        int Region() const
        {
            int Best=0;
            for(int I=1;I<8;I++)if(Weight[I]>Weight[Best])Best=I;
            return Best;
        }
    };
    struct FSite
    {
        FVector Origin;
        float Radius=0.f;
        double Yaw=0.;
        int Kind=0,Edition=0;
    };
    void Preload();
    uint32 IslandStamp();
    double Height(double X,double Y);
    float Trail(FVector2D P);
    FClimate Climate(FVector2D P);
    // Signed distance in cm to the closest reserved footprint (negative inside).
    float Clearance(FVector2D P);
    const TArray<FSite>& Lots();
    const TCHAR* Region(int Index);
}
