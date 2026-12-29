#pragma once
#include "CoreMinimal.h"
#include "NightCourse.h"
#if !UE_BUILD_SHIPPING
#include "NightHouseRoute.h"
class ANightFighter;
class ANightChest;
class ANightSupply;
#endif

class ANightIsland;
struct FNightCircle;

// Used only by the offscreen input driver. Carries a list of camps visited
// during this round and one destination, with no information about rivals.
struct FNightOuting
{
    FNightCourse Trip;
    FVector Camp=FVector::ZeroVector;
    FVector Progress=FVector::ZeroVector;
    TSet<int> Visited;
    int Stage=0,Step=0,LastSample=-1;
    float LeaveAt=-1.f,LastStep=-1.f,NextSwing=0.f;
    bool Walking=false;
#if !UE_BUILD_SHIPPING
    FNightHouseRoute Inside;
    TWeakObjectPtr<ANightChest> Target;
    TSet<int> Passed;
    TSet<TWeakObjectPtr<ANightSupply>> Skipped;
    FVector PickupStart=FVector::ZeroVector;
    float PickupSince=-1.f;
    FVector Heading=FVector::ZeroVector,Gate=FVector::ZeroVector;
    float TimeLimit=-1.f,NextTurn=-1.f,NextPick=-1.f,AtLatch=-1.f,Pace=0;
    bool Routing=false,FirstOpened=false;
    bool Provision(ANightIsland& Land,ANightFighter& Hero,const FNightCircle& Zone,float Now,bool Seek);
#endif
    FVector Destination(ANightIsland& Land,const FNightCircle& Circle,FVector Here,float Now);
};
