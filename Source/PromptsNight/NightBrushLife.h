#pragma once
#include "CoreMinimal.h"
#include "ReefGeometry.h"

class ANightIsland;
namespace ShoalArt
{
struct FBrushLife
{
    // Shared pose geometry for the authoritative hit volumes and local render.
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
        void Settle(FVector Ground,int Cell,int Biome,FRandomStream& R);
        void Advance(ANightIsland& Land,FVector Approach,float Dt,bool Aggressive=false);
        FTransform Transform() const;
        FQuat HeadTurn() const;
        void Draw(USceneComponent* Parent,FVector Camera,float Dt,float Fall);
    };
};
}
