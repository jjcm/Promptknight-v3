#pragma once
#include "CoreMinimal.h"

class UProceduralMeshComponent;
namespace NightFiligree
{
    FVector MountSight(UProceduralMeshComponent& Part,int Kind,int Tier);
    void Fit(UProceduralMeshComponent& Part,int Index,int Tier,FVector Tip);
}
