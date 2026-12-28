#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "NightCourse.h"

class ANightIsland;
struct FNightArchitecture;

// Leads one fighter from wherever it stands to a chest, and out again. The chart finds
// the way to a door, or to any other part of a building's own walk that it can reach.
// From there the walk goes on through doors, up stairs and across landings.
// For the authority's game thread, like the chart. It keeps indices, never pointers.
//
// What it asks of the code that moves the fighter:
// - Feet is the underside of the capsule, as GetActorFeetLocation gives it.
// - Call Step every 75 to 125 ms. On every frame in between, pass the same heading to
//   AddMovementInput(Heading,Speed(),true).
// - Speed is a fraction of the standard run. Slower is always safe. Faster is not, as
//   corners are judged at these speeds:
//     1    open ground, and the only time to sprint
//     .85  around the building
//     .76  indoors, and .72 for the last steps to a walk
//     .64  stairs and easy bends
//     .5   sharp bends, crossing a floor to a walk, and working loose
//     .45  the last metre to a chest
// - Leave out jumps, strafing and Steering while Step returns true. It frees itself.
// - Let go of all input as soon as Step returns false. From the speed it has at a chest,
//   a fighter then stops in about 5 cm.
// - Patience is counted in calls, not seconds. To fight, heal or wait, stop calling. The
//   next call carries on from wherever the feet are by then.
class FNightHouseRoute
{
public:
    // Find the closest sound way to Architecture.Rooms[Room], from outdoors or from any
    // floor of a building. False if the chest's floor has gone, or if no walk to it can
    // be reached. This reads the island's whole list of boxes once, so call it for a
    // chest that has been chosen and not to compare several.
    bool Pick(const ANightIsland& Land,FVector Feet,int Room);
    // Turn back for the street, from the chest or from part of the way there. Without a
    // target it leads out by the closest walk on this floor. If every stair has gone it
    // steps off the edge, which does no harm. False if there is nothing to leave.
    bool Leave(const ANightIsland& Land,FVector Feet);
    // Gives a unit heading with no Z, or zero to stand still. False once the route is
    // over. It has either Arrived, and keeps its target, or been given up and cleared.
    bool Step(ANightIsland& Land,FVector Feet,FVector& OutHeading);
    void Clear();
    int Target() const {return Goal;}
    bool Returning() const {return Outbound;}
    bool Arrived() const {return Done;}
    float Speed() const {return Pace;}
#if !UE_BUILD_SHIPPING
    // Goes to every room from four sides (act 0), on to the next one (act 1) and out again
    // (act 2). Side 3 loses a floor ahead of it on the way in, and on the way out. From side
    // 4 on, it takes the closest way in, then the next closest with that one barred, until
    // each has been used by itself. Then it does the same going out.
    // It models a fighter's acceleration and friction but no collision and no falls. Logs
    // what went wrong, and returns how many faults there were. A way that fails with all of
    // its floors intact is a fault, even if another way then saves the journey.
    // With -NightDetails=41+42, every decision on the way to or from those rooms is logged
    // as well, and for live bots too. Act 1 of room 41 is on its way to 42, so name both.
    static int Rehearse(ANightIsland& Land);
#endif

private:
    enum class ENext : uint8 {Go,Again,Finish};
    // A stretch of a way, in centimetres from where it starts, and the panel that carries
    // it. Earth has no panel, and nor has anything else that can't be broken.
    struct FRung {double From,To; int Panel;};
    // Where a body is in relation to a way. Rise is its height over the floor there.
    struct FFix {FVector Foot; double At,Off,Rise; int Leg;};
    struct FJoin {double At,Cost;};
    // A way in or out along one of the kits' walks, in the order that it is travelled. It
    // never comes back to a place it has been. Turn is the point of the walk at its street
    // end. End is how far to follow it, and Street is how much of it lies outdoors.
    struct FWay
    {
        TArray<FVector,TInlineAllocator<12>> Feet;
        TArray<double,TInlineAllocator<12>> Mile;
        TArray<FRung,TInlineAllocator<16>> Rungs;
        double End=0,Street=0;
        int Walk=INDEX_NONE,Turn=0;
        bool Back=false;
        void Add(FVector Foot);
        FVector Spot(double At) const;
        FFix Fix(FVector Body,int First=1,int Final=MAX_int32) const;
        bool Indoors(double At) const;
        int Key() const {const int Id=Walk*256+Turn;return Back?~Id:Id;}
    };
    using FWays=TArray<FWay,TInlineAllocator<4>>;

    static void Underpin(const ANightIsland& Land,TConstArrayView<int> Boxes,bool Proven,FWay& Line);
    static void Lay(const ANightIsland& Land,TConstArrayView<int> Boxes,int Walk,bool Back,FWays& Lines);
    static double Sound(const FNightArchitecture& A,const FWay& Line);
    static bool Straight(const ANightIsland& Land,TConstArrayView<int> Boxes,FVector From,FVector To);
    bool Meet(const ANightIsland& Land,TConstArrayView<int> Boxes,const FWay& Line,FVector Feet,bool ByChart,FJoin& Join) const;
    bool Plan(const ANightIsland& Land,FVector Feet);
    bool Depart(const ANightIsland& Land,FVector Feet,int Room,bool Out,TConstArrayView<int> Shut={});
    ENext Approach(ANightIsland& Land,FVector Feet,bool Steady,FVector& Heading);
    ENext Follow(const ANightIsland& Land,FVector Feet,bool Steady,FVector& Heading);
    // These log for the rooms in -NightDetails. Rethink is also how a way gets abandoned.
    void Note(const FNightArchitecture& A,const FWay& Line,const FJoin* Join) const;
    ENext Rethink(const TCHAR* Why,FVector Feet) const;

    FWay Way;
    FNightCourse Trail;
    // Ways that have failed on this journey, by Key.
    TArray<int,TInlineAllocator<4>> Barred;
    // The feet at the last call, and where they were when they last got anywhere.
    FVector Last=FVector::ZeroVector,Rested=FVector::ZeroVector;
    // Where the feet are along the way, or where they mean to join it. Best is the mark
    // that counts as progress, and Stride the ground covered from one call to the next.
    double Along=0,Best=0,Stride=30;
    float Pace=1;
    int Goal=INDEX_NONE,Leg=1,Idle=0,Astray=0,Calls=0,Plans=0;
    // On the walk itself, and no longer on the way to it.
    bool Walking=false;
    // Crossing this floor straight to the walk, without the chart.
    bool Direct=false;
    // Following some other walk, as far as a way on to the chest.
    bool Bridge=false;
    // There is no sound way down, so holes don't matter.
    bool Drop=false;
    // The chart's way in was blocked. Join a walk outdoors.
    bool Shy=false;
    bool Outbound=false,Done=false;
};
