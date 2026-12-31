#pragma once

#include "NightIsland.h"
#include "NightStructure.h"
#include "NightGarden.h"
#include "NightEcology.h"
#include "NightSeascape.h"
#include "NightPaving.h"
#include "Async/Future.h"

// Plain geometry for one deterministic island. Building this touches no
// worlds, render resources, actors or UObjects. Unreal components are
// created later on the game thread in a series of short batches.
struct FNightLandscape
{
    TArray<Reef::FReefMesh> Land;
    // Biome tint and steepness are separate from the snow depth and wind data.
    struct FStoneBed { TArray<FVector2D> RedGreen,BlueSlope,Drive; };
    TArray<FStoneBed> StoneBeds;
    TArray<FString> TerrainKeys;
    bool SynchronousTerrain=false;
    Reef::FReefMesh Shops,Street,Blades,SteamerFire;
    ShoalArt::FPort Port;
    ShoalArt::FNursery Canopy;
    FNightEcology Ecology;
    int SpeciesIndex=0,BackgroundIndex=0,NextRail=0;
    Reef::FReefMesh Sea;
    TArray<Reef::FReefMesh> Grass;
    TArray<NightPaving::FSlab> Paving;
    int PavingIndex=0;
    int BladePanel=INDEX_NONE;
    FTransform Rotor=FTransform::Identity;
    TArray<FVector> Caches;
    TArray<FNightPassage> Passages;
    FNightChart Chart;
    FNightArchitecture Architecture;
    FNightOrchard Orchard;
    TArray<FNightBlock> Obstacles;
    int Step=0,TileIndex=0,BlockIndex=0,TuftIndex=0,PanelCursor=0;
    double Peak=0,Total=0;
    double LastStepTime=0;
    TWeakObjectPtr<USceneComponent> ShapeGroup;
    static TSharedPtr<FNightLandscape> Build();
    void Block(FVector Center,FVector Half,FQuat Orientation=FQuat::Identity)
    {
        Obstacles.Add({Center,Half,Orientation});
    }
    static float RoadDistance(FVector2D XY){return ANightIsland::RoadDistance(XY);}
    static const TArray<FNightPlace>& Places(){return ANightIsland::Places();}
    static FVector At(double X,double Y,double Above=0.){return ANightIsland::At(X,Y,Above);}
    static FVector Normal(double X,double Y){return ANightIsland::Normal(X,Y);}
    static double Height(double X,double Y){return ANightIsland::Height(X,Y);}
    bool Room(FVector Floor,float Pad) const;
    FVector SafeAt(FVector2D Target,float Pad,FRandomStream& Random) const;
    void Surface();
    void Populate();
};

struct FNightSurvey
{
    TFuture<TSharedPtr<FNightLandscape>> Pipeline;
    ~FNightSurvey(){if(Pipeline.IsValid())Pipeline.Wait();}
};
