#pragma once
#include "CoreMinimal.h"
#include "UObject/WeakObjectPtrTemplates.h"

struct FNightBalance;
class ANightFighter;
class ANightIsland;
struct FHitResult;

// What a sole comes down on, by ear. ShoalArt::Underfoot sorts open ground, but
// it only tells the hard half of a building from the wooden half and lays roads
// and lawns together. This reads the paint the foot is standing on, so a copper
// roof, a carpet and a flight of stairs each have a sound of their own.
//
// Cosmetic and local: one short trace and the triangles of one panel for each
// audible step, never per frame. It reads the drawn mesh, which a headless
// machine does not have, so nothing in the game may depend on the answer.
namespace NightFootfall
{
    // The first eight are in the order of ShoalArt::FFooting. tread.py renders a
    // family of waves for each name.
    enum EGround : uint8
    {
        Soil,Frost,Leaf,Sand,Salt,Bog,Deck,Tile,
        Grass,Trail,Surf,Wade,Stone,Pave,Stair,Steps,Steel,Glass,Cloth,Thatch,
        Count
    };
    // Shared by the sole and every terrain layer of a contact.
    float SizePitch(const FNightBalance& Shape);
    const TCHAR* Name(int Ground);
    // The closest of the first eight, for a checkout without the newer waves.
    int Older(int Ground);

    // What touches it. A pair for each kind of foot, the hard floor first, and
    // one for an arm, which has no edge to click.
    inline constexpr const TCHAR* Shoes[]={TEXT("Heel"),TEXT("Sole"),TEXT("Nail"),TEXT("Pad"),
        TEXT("Shell"),TEXT("Prong"),TEXT("Curl")};
    // Voice is the cue the fighter asks for: Boot, Paw, Claw or Splash.
    const TCHAR* Shoe(FName Voice,bool Hard);

    // The two strongest grounds under one step, at equal power.
    struct FContact
    {
        int First=Soil,Second=Frost;
        float Primary=1.f,Secondary=0.f;
        bool Hard=false;               // the heel knocks, or it sinks in
    };

    class FProbe
    {
    public:
        // Sole is the foot in world cm, near the height of the ground. Support is
        // what carries the body. It answers for a foot that hangs over an edge.
        FContact Read(const ANightFighter& Walker,const FVector& Sole,const FHitResult& Support);
    private:
        struct FSlab
        {
            FBox Room;
            int Panel;
        };
        TWeakObjectPtr<ANightIsland> Home;
        TArray<FSlab> Slabs;
        void Settle(ANightIsland& Isle);
    };
}
