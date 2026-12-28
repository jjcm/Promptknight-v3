#pragma once
#include "NightCanvas.h"
#include "NightAtlas.h"
#include "NightIsland.h"
#include "Engine/Texture2D.h"

// The chart room, private to NightMap.cpp. A worker surveys the island once
// and prints the sheets that the corner chart and the open chart are laid
// from. Everything in here is plain data until a finished sheet is lifted.
namespace Ink::Cartography
{
constexpr double Breadth=2.*NightReach::Half;
static_assert(Breadth==double(NightRules::MapWidth),"Waypoints and the chart share one square");

// Both charts in design units, and the ground under one unit where each sheet
// is meant to be read. Pens are cut to these, so linework keeps its weight.
constexpr double OpenWidth=780.,CornerWidth=209.,FootSpan=30000.;
constexpr double OpenScale=Breadth/OpenWidth,FootScale=FootSpan/CornerWidth;

// Enamel pins, four to a row. Ten landmarks, then the compass rose.
constexpr int Pins=10,Rose=10,Columns=4;
constexpr double Bezel=.93;

// Half the room a region's name takes on the open chart, in two spaced rows.
static const Point Lettering(48.,20.);

struct FSheet
{
    TUniquePtr<FTexturePlatformData> Plate;
    UTexture2D* Lift(); // Game thread only.
};

// Open ground for a region's name, and whether that ground is pale.
struct FRealm
{
    Point At=Point::ZeroVector;
    bool Found=false,Bright=false;
};

struct FPrint
{
    FSheet Overview,Detail,Enamel;
    FRealm Realms[8];
};

// Whatever stands on the island, copied while the game thread owns it.
struct FScenery
{
    TArray<FNightBlock> Blocks;
    TArray<ENightPart> Parts;
    TArray<FNightPassage> Doors;
    explicit FScenery(const ANightIsland& Island);
};

// A quick study to steer by, then the finished set. Both are for workers.
TSharedPtr<FPrint> Sketch();
TSharedPtr<FPrint> Engrave(const FScenery& Scenery);
}
