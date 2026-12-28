#pragma once
#include "NightGarden.h"
#include "NightSeascape.h"
struct FNightLandscape;

namespace ShoalArt
{
struct FMarket
{
    FNightLandscape& Island;
    FNursery& Garden;
    FPort& Port;
    Reef::FReefMesh Carpentry;
    FRandomStream Rng{76965};
    TArray<int> RoofPanels;
    FMarket(FNightLandscape& Level,FNursery& Plants,FPort& Art):Island(Level),Garden(Plants),Port(Art){}

    void Shop(Reef::V Base,double Yaw,double Width,double Depth,double Top,int Tint,bool Cafe,int District);
    void Decorate(int District,Reef::V Square,double Spread,int N,double Angle);
    void Span(Reef::V P,Reef::V Q,double Sag,int Count,bool Flags,int Cable=INDEX_NONE);
    void Finish(USceneComponent* Parent);
};
}
