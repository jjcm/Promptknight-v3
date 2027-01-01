#pragma once
#include "NightIsland.h"

// The original named towns stay in their original order. Keep the
// additional landing sites separate from terrain and garden generation.
namespace NightDestinations
{
    constexpr int FortCount=8,Waypoint=8,Garage=9,SnowDrive=10,SnowSlide=11,
        Runner=12,Rover=13,WallRun=14,RoofJump=15;
    constexpr int Seats(int Destination)
    {
        return Destination==Garage?1:Destination==Runner?2:Destination==Rover?4:0;
    }
    // Horizontal anchors. Sample the real island height at both ends.
    inline const FVector SnowFoot(-128062.5,79500.,0.);
    inline const FVector SnowCrest(-126300.,93600.,0.);
    // Approach a real timber panel from 39.6 m out. Resolve the active
    // panel at the wall itself so unrelated art changes can renumber it.
    struct FWallRun
    {
        FVector2D Start;
        double Yaw;
        int Number;
        FVector2D Heading() const {return FVector2D(FRotator(0.,Yaw,0.).Vector());}
        FVector2D Mark() const {return Start+Heading()*3960.;}
    };
    const FWallRun* NextWall(const ANightIsland& Land,int* Panel=nullptr);
    const TArray<FNightPlace>& Districts();
    const TCHAR* Name(int Kind,int Edition);
    FString At(FVector Here,int* Label=nullptr);
    FString LootArea(FVector Here);
    TArray<int> Flights(int32 Seed);
    // One runway per seat when the map has enough separated supply sites.
    // Named districts are left intact for geography, capture tools and labels.
    TArray<FVector2D> Landings(int32 Seed,TConstArrayView<FNightChestSocket> Rooms,
                               TConstArrayView<int> Stocked);
#if !UE_BUILD_SHIPPING
    bool Survey();
#endif
}
