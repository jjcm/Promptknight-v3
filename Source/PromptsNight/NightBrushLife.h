#pragma once
#include "CoreMinimal.h"
#include "ReefGeometry.h"

class ANightIsland;
namespace ShoalArt
{
struct FBrushLife
{
    // A tiny, local pool. These creatures have no gameplay body, health,
    // loot, networking cost or connection to the character foundry.
    struct FAnimal
    {
        TWeakObjectPtr<UProceduralMeshComponent> Skin;
        FVector Position=FVector::ZeroVector;
        FVector Home=FVector::ZeroVector;
        FVector Heading=FVector::ForwardVector;
        FVector Away=FVector::ForwardVector;
        int Patch=INDEX_NONE,Region=0;
        float Clock=0.f,Fright=0.f,Life=0.f,Footfall=0.f,Anim=0.f,Stride=0.f;
        bool Hare=false;
        void Settle(USceneComponent* Parent,FVector Ground,int Cell,int Biome,FRandomStream& R);
        void Present(ANightIsland& Land,FVector Camera,FVector Approach,float Dt);
    };
    FAnimal Animals[6];
    double Search=0.;
    bool Wander(ANightIsland& Land,FVector Eye,FVector Sound,FVector Threat,float Dt,bool Cut);
    void Clear();
};
}
