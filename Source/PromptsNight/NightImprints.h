#pragma once
#include "CoreMinimal.h"

class UWorld;
class AActor;
struct FHitResult;

namespace ShoalArt
{
    // Read the same surface for tracks and for the sound of the contact.
    struct FFooting
    {
        enum EGround : uint8 {Soil,Frost,Leaf,Sand,Salt,Bog,Deck,Tile,Count};
        float Weight[Count]{};
        static const TCHAR* Name(int Index);
    };
    FFooting Underfoot(const FVector& Point,const FHitResult& Support);

    // Where feet have been: a boot, a paw, the points of a crab, the curl of an
    // arm or a coil, pressed for a couple of seconds into whatever is underfoot.
    // The ground decides the rest, from the same weights and paint as the lawn.
    // Cosmetic and local: one mesh component, no collision, no shadows, and
    // nothing at all on a headless machine.
    struct FImprints
    {
        FImprints();
        ~FImprints();
        FImprints(const FImprints&)=delete;
        FImprints& operator=(const FImprints&)=delete;

        // One footfall, on the main thread, as the sole takes weight. Point is
        // the sole bone on the ground in world cm, which on a biped is the ankle
        // and not the middle of the boot. Heading is the way the body faces and
        // Speed is in cm/s. Kind is FNightRig::Kind. Side is -1 left, 1 right.
        //
        // True when the ground or the shallows took it. False leaves the step to
        // the caller: out of range, on anything but open terrain, on bare rock,
        // beside a wall, or from a body that never touches down.
        bool Press(UWorld* World,const AActor& Source,FVector Point,FVector Heading,float Speed,const FString& Kind,int Side,float Scale);

        // Local marks from one rear wheel. Point is the bottom of the tyre.
        void Roll(AActor& Car,bool Right,FVector Point,FVector Axis,float Speed,bool Braking);

        // Dust and powder use the same lightweight, bounded cloud
        // mesh as the tyres. Return the snow fraction for the ice chips.
        float Glide(AActor& Rider,FVector At,FVector Along,FVector Up,float Strength);

        // Every frame, with the length of that frame. Returns at once while the
        // ground is clear.
        void Tick(UWorld* World,float Seconds);

        // Lets go of every print and of the component. Safe to repeat.
        void Clear();
    private:
        struct FState;
        TUniquePtr<FState> State;
    };
}
