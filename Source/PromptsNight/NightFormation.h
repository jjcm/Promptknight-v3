#pragma once
#include "CoreMinimal.h"

// One authority, one placement order. These cursors live only from Play
// until the field is complete, and never own a world or any spawned actors.
struct FNightFormation
{
    explicit FNightFormation(int32 Seed)
        : Parking(Seed^0x2e7078),Rescue(Seed^0x312fad6),Cargo(Seed^0x521597) {}

    enum class EStep { Survey, Chests, Cars, Clinics, Fighters, Railway, Convoy, Shops, Bridges, Caves, Finish };
    EStep Step=EStep::Survey;
    int Completed=0;
    TArray<FVector2D> Airfields;
    TArray<int> Sockets;
    TArray<FVector> Spots,Shops;
    FRandomStream Parking,Rescue,Cargo;
    int NextChest=0,NextCoast=0,NextLot=0,Clinics[8]={};
    int NextTrain=0,NextShop=0,NextBridge=0,NextCave=0;
    int Shelters=0,Bridges=0,Caves=0;
};
