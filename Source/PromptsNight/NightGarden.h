#pragma once
#include "ReefGeometry.h"

namespace ShoalArt
{
    // Batch static art after placing it. Cosmetic instances never influence
    // navigation or the random stream that defines tactical cover.
    struct FNursery
    {
        TMap<FName,TArray<FTransform>> Batches;
        void Add(FName Species,Reef::V Base,FQuat Rotation,Reef::V Scale);
        void Add(FName Species,Reef::V Base,double Yaw,double Scale=1.);
        void Graft(FName Species,Reef::V Base,double Yaw,double Scale,double Align=.85);
        void Grove(Reef::V Base,double Spread,FRandomStream& R,bool Large=false);
        void Finish(USceneComponent* Root,bool Stage=false) const;
    };
    void Naturalize(FNursery& Set);
    void PlantMeadow(TArray<Reef::FReefMesh>& Patches);
}
