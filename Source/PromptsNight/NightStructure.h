#pragma once

#include "ReefGeometry.h"

struct FNightLandscape;

// All lengths are centimetres. All angles are radians. Local +X is forward.
// One panel = one collision/health group, including anything fixed to it.
// Raw Reef geometry must always go through Art(Id) in world space.
enum class ENightPart : uint8 { Timber, Masonry, Glass, Roof, Floor, Stair, Prop };

// A panel may own one extra animated surface. It shares the primary
// section's supports, health, visibility and break/restore handling.
enum class ENightOverlay : uint8 { Breeze, Basin, Spray };

// Dense landmarks keep their original render and damage sections. Footsteps
// and imprints need only triangles whose XY bounds reach the sample.
struct FNightFloorIndex;
struct FNightFaces
{
    const int* Offsets=nullptr;
    int Count=0;
    int operator[](int Face) const {return Offsets?Offsets[Face]:Face*3;}
};

struct FNightPanel
{
    ENightPart Type=ENightPart::Timber;
    ENightOverlay Overlay=ENightOverlay::Breeze;
    int Strength=0;
    bool Paving=false;
    bool Bedrock=false; // uncut crags and scree never carry courses of bricks
    bool Wild=false;
    bool NeedsBoth=false;
    int Remaining=0;
    int Section=INDEX_NONE;
    int ClothSection=INDEX_NONE;
    int FireSection=INDEX_NONE;
    int Instance=INDEX_NONE;
    TWeakObjectPtr<class UInstancedStaticMeshComponent> Group;
    TWeakObjectPtr<UProceduralMeshComponent> Model;
    TArray<int> Dependents;
    TArray<int> Supports;
    TArray<int> Boxes;
    TUniquePtr<Reef::FReefMesh> Paint,Cloth,Flames;
    TSharedPtr<FNightFloorIndex> FloorIndex;
    FNightFaces FacesAt(const FProcMeshSection& Part,FVector At,bool Fabric=false) const;
};

struct FNightChestSocket
{
    FVector Foot;
    FQuat Facing;
    int Floor=INDEX_NONE;
    bool Wayside=false; // Outside a lot, with a walk-in path from the open country.
    FName Wing=NAME_None; // Named house within a compound. Scoped to this lot.
    int Building=INDEX_NONE; // Reserve group anchor. Guaranteed standalone landmarks use their own index.
};

// Optional local spill on the owning panel. Render instances live in a
// small player-side pool, regardless of how many towns are on the island.
struct FNightLantern
{
    int Panel;
    FVector Center;
    float Radius;
    uint32 Dye;
    float Flicker=0.f;
    float Rate=1.f;
};

// A lightweight shelter wired to fail as a unit on an uphill vehicle
// impact. The load-bearing floor and the approach are deliberately separate.
struct FNightPavilion
{
    int Deck;
    FVector2D Toe,Out;
    double Length,BaseZ;
    TArray<int> Members,Ramp;
};

struct FNightArchitecture
{
    struct FVent
    {
        int Panel;
        FVector Mouth;
        float Size;
    };
    TArray<FVent> Vents;
    enum class ETrim:uint8 { Screen, Pennant, Sign, Laundry, Blossom };
    struct FTrim
    {
        ETrim Kind;
        int Panel;
        FVector Pin,Out;
        double Width,Height;
    };
    TArray<FTrim> Trim;
    TMap<FIntPoint,TArray<int>> TrimCells;
    TArray<FNightLantern> Lamps;
    TMap<FIntPoint,TArray<int>> LampCells;
    static FIntPoint LampCell(const FVector& At)
    {
        return FIntPoint(FMath::FloorToInt(At.X/1024.),FMath::FloorToInt(At.Y/1024.));
    }
    TArray<FNightPanel> Panels;
    // Optional disjoint [first, end) vertex ranges of fine paint by
    // panel. Dress transfers only these hints to the drawing components.
    TMap<int,TArray<FIntPoint>> FineDetail;
    TArray<FNightChestSocket> Rooms;
    TArray<FNightPavilion> Pavilions;
    bool InRunUp(FVector2D Point,double Radius) const;
    TArray<TArray<FVector>> Walks;
    // Immutable after Seal. A single chest can be reached by multiple
    // approaches. These only identify entrances, never mark a floor safe.
    TArray<TArray<int,TInlineAllocator<2>>> Entrances;
    static int Strength(ENightPart Type);
    void Seal();
    TSharedPtr<struct FNightWallQueue> WallQueue;
#if !UE_BUILD_SHIPPING
    int VerifiedPanels=0,WallErrors=0;
#endif
    bool Dress(USceneComponent* Root,int& Start,bool Blocking);
    bool Standing(int Id) const;
    void Strike(int Id,int Amount,TArray<int>& Changes);
    bool IsLive(int Id) const {return Panels.IsValidIndex(Id) && Panels[Id].Remaining>0;}
};

// Local-coordinate construction kit. It has no runtime scene references.
// ALL panel calls, collision, support and sockets run equally on host,
// headless and clients. Only expensive ornamental art may be render-only.
struct FNightBuild
{
    using V=FVector;
    using Ink=Reef::FPaint;
    FNightLandscape& Site;
    const V Origin;
    const FQuat Heading;
    FNightBuild(FNightLandscape& In,V Base,double Yaw)
        :Site(In),Origin(Base),Heading(V::UpVector,Yaw){}
    V At(V Local) const {return Origin+Heading.RotateVector(Local);}
    FQuat Turn(FQuat Local=FQuat::Identity) const {return Heading*Local;}
    int Panel(ENightPart Type,int Strength=0);
    int Paving(bool Bedrock=false);
    Reef::FReefMesh& Art(int Id);
    // Optional world-space detail for a dynamic banner or a paper lantern.
    // The additional draw belongs to the same breakable group.
    Reef::FReefMesh& Ribbon(int Id,ENightOverlay Surface=ENightOverlay::Breeze);
    // One water surface per basin, in place of a ribbon. Half widths
    // follow the local axes. Round pools use a 48-sided rim.
    void PoolSurface(int Id,V Center,FVector2D Half,bool Round=false);
    void Vent(int Id,V LocalMouth,float Size);
    void Hang(int Id,FNightArchitecture::ETrim Kind,V Local,V Facing,double Width=0.,double Height=0.);
    void Kindle(int Id,V WorldCenter,double Radius,uint32 Hue=0xff8629);
    void Coals(int Id,V Bed,double Radius,bool Compact=false);
    // A world-space hearth volume. Spill is zero for a satellite tongue.
    static float FlameVolume(Reef::FReefMesh& Flames,V Bed,double Radius,double Height);
    void Ignite(int Id,V Bed,double Radius,double Height,double Spill=0.,V Source=V::ZeroVector);
    void WorldWick(int Id,V WorldCenter,double Radius,uint32 Hue=0xff6b29,int Sides=12);
    void Block(int Id,V Center,V Half,FQuat R=FQuat::Identity);
    void Box(int Id,V Center,V Half,Ink Paint,FQuat R=FQuat::Identity);
    void Solid(int Id,V Center,V Half,Ink Paint,FQuat R=FQuat::Identity);
    void Rod(int Id,V Start,V End,double Radius,Ink Paint,int Sides=8);
    // Upper panels survive while ANY support is standing. Use roots only
    // for things touching terrain. Multiple calls add alternative supports.
    void RestOn(int Id,int Support);
    void Pavilion(int Deck,V Toe,V Top,TArray<int> Members,TArray<int> Ramp);
    // A cord is cut when either end breaks. It never blocks movement.
    int Tether(int First,int Second);
    // Chest faces local +X, yaw from that direction, base centered on the
    // finished floor. Reserve 110 x 120 cm. Use -1 only for solid terrain.
    void Chest(V Foot,double Yaw,int SupportingFloor=INDEX_NONE,FName Wing=NAME_None);
    // A traversable route of successive foot positions, beginning outside,
    // via doors, landings, stairs and up to a chest approach. For QA.
    void Walk(TArray<V> Feet);
    // Stair runs along local +X turned by Yaw. Start and end are walkable
    // surface points at stair centreline. Add landings and headroom yourself.
    // One rotated block matches the run; treads have no individual colliders.
    int Stairs(V Start,double Yaw,double Run,double Rise,double Width,Ink Treads,Ink Stringer);
};
