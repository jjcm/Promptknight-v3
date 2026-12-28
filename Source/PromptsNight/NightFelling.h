#pragma once
#include "CoreMinimal.h"

class UProceduralMeshComponent;
class USceneComponent;
class UStaticMesh;
struct FNightBlock;

namespace ShoalArt
{
    // What a felled tree turns into: logs and limbs torn from the very stems that
    // stood there, splinters from the break and the leaves of its own crown.
    // Cosmetic and local, with no collision. FBreakFX owns one and offers it
    // every panel that breaks.
    class FFelling
    {
    public:
        FFelling();
        ~FFelling();
        FFelling(const FFelling&)=delete;
        FFelling& operator=(const FFelling&)=delete;

        // Takes the break of a tree. Returns false for anything else, which then
        // belongs to the common effect. Outward is the normal of the struck face,
        // towards the attacker, and the tree goes down the other way.
        bool Take(USceneComponent* Root,const FNightBlock& Block,FVector Hit,FVector Outward,int Seed);
        // Once a frame, after that frame's impacts, and also while the island is
        // closed so it can let go of its debris. Returns at once when idle.
        void Step(float Dt);

        // Grows the plan of a species ahead of its first fall. Any thread may ask.
        static void Study(int Region,int Choice);
        // Draws one speck of torn wood at Spot exactly as debris is drawn, so the
        // first fall finds its shaders compiled. All trees share them. Keep it in
        // front of the camera for a few dozen frames, then destroy it.
        static UProceduralMeshComponent* Rehearse(USceneComponent& Root,const UStaticMesh& Tree,FVector Spot);
    private:
        struct FStand;
        TUniquePtr<FStand> Stand;
    };
}
