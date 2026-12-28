#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"

struct FNightBlock;

// No pawns, pickups or player locations are recorded on this chart.
// A course belongs to one traveller, and only refers to scenery.
struct FNightCourse
{
    TArray<FVector2D> Points;
    FVector2D Goal=FVector2D::ZeroVector;
    FVector2D Leg=FVector2D::ZeroVector;
    int Next=0;
    // One chart cell for each tile of the journey. Points covers the stretch as
    // far as mark Ahead. Ground only ever opens, so a route outlives any breach.
    TArray<int> Route;
    FVector2D End=FVector2D::ZeroVector;
    int Ahead=0,Rest=0;
    uint32 Seen=0;
    void Clear(){Points.Reset();Route.Reset();Next=Ahead=Rest=0;}
};

// Two tiers. The lower has 40 cm cells in tiles of 32 x 32, and only stores the
// tiles that cover, water or a steep bank interrupts. The upper spans the island.
// It joins rooms, the pieces of connected floor within a tile, to their neighbours.
// Baked on the survey thread from the same rotated boxes as runtime
// physics. The frontier and generation stamps are shared scratch space
// for successive searches on the authority's game thread.
class FNightChart
{
    struct FVisit {uint32 Stamp; int Distance,From;};
    struct FCandidate
    {
        int Id,Score,Distance;
        bool operator<(const FCandidate& B) const
        {
            return Score==B.Score?Distance>B.Distance:Score<B.Score;
        }
    };
    // Two bits for each cell, one word for each row. 0 is closed, 1 is a tight
    // fit beside cover, 2 has elbow room and 3 is open ground.
    struct FPatch {uint32 Low[32],High[32];};
    struct FTile
    {
        int Patch=0,First=0,Box=0;
        uint16 Rooms=0,Boxes=0;
    };
    // The open cells along the +X, +Y, -X and -Y borders of a room. It meets a
    // room in the next tile wherever the facing borders overlap.
    struct FFloor
    {
        uint32 Edge[4];
        int Anchor;
        uint16 Area;
        uint8 Toll;
        bool Joined;
    };
    // A compact copy of an obstacle, so that a breach can repair its tiles.
    struct FStone
    {
        FQuat4f Turn;
        FVector3f At,Half;
        bool Gone;
        FBox3f Shade() const;
        FIntRect Plots() const;
        bool Bars(FVector3f From,FVector3f To) const;
    };

    TArray<FTile> Tiles;
    TArray<FPatch> Patches;
    TArray<FFloor> Floors;
    TArray<FStone> Stones;
    // Boxes that bear on walkable ground, listed by tile.
    TArray<int> Nearby;
    // Travel costs to every room from eight headlands.
    TArray<int> Beacons;
    // The last few tiles to be repaired, and how many there have been.
    TArray<int> Scars;
    uint32 Breaches=0;
    TArray<FVisit> Visits;
    TArray<FCandidate> Open;
    uint32 Current=0;

    int Rate(int Id,TConstArrayView<int> Boxes,FPatch& Out,TArray<int>* Used) const;
    static void Divide(int Corner,FPatch& Patch,TArray<FFloor>& Rooms);
    int Bake(int Id,TConstArrayView<int> Boxes,FPatch& Patch,TArray<FFloor>& Rooms,TArray<int>* Used) const;
    void Connect();
    void Light();
    void Rebuild(int Id);
    TConstArrayView<int> Cover(const FTile& T) const;
    template<typename FVisitor> void Links(int Id,FVisitor&& Visit) const;
    int Fare(int A,int B,int From,int To) const;

    int Grade(int Id) const;
    void Fill(int Id,uint32 (&Mask)[32]) const;
    int Home(int Id) const;
    int Nearest(FVector2D At) const;
    int Footing(FVector2D Here) const;
    bool Walled(FVector2D A,FVector2D B) const;
    bool Clear(FVector2D From,FVector2D To,bool Roomy=false) const;
    int Gate(int Here,const TArray<int>& Route,int Mark) const;

    void Begin();
    bool Chain(int From,int To,TArray<int>& Route);
    bool Thread(int From,int To,TConstArrayView<int> Marks,TArray<FVector2D>& Way);
    void Pull(FVector2D Here,TConstArrayView<FVector2D> Way,TArray<FVector2D>& Points) const;
    bool Embark(FNightCourse& Trip,FVector2D Here,FVector2D Target);
    bool Advance(FNightCourse& Trip,FVector2D Here);
    bool Stirred(FNightCourse& Trip,FVector2D Here) const;
public:
    void Survey(const TArray<FNightBlock>& Boxes);
    // Open the ground beneath cover that has just been destroyed. Pass everything
    // that fell together in one call. Indices are those of the surveyed list, and
    // repeats or unknown ones are ignored. A new survey puts it all back.
    void Breach(TConstArrayView<int> DestroyedBoxes);
    FVector2D Destination(FVector2D Goal) const;
    bool Plan(FVector2D From,FVector2D Goal,TArray<FVector2D>& Points);
    FVector Course(FNightCourse& Trip,FVector Foot,FVector Goal);
};
