#pragma once
#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UProceduralMeshComponent;
class USceneComponent;

namespace ShoalArt
{
/** The shell coffer. A jade scallop shuts over a small clinker hull and lets
 *  lantern light out along its veins. Opened, it stands up as a pearl fan
 *  behind an empty cradle and the light is gone.
 *
 *  Cosmetic only. Nothing collides, and nothing is built without a renderer.
 *  Centimetres from the foot, +X towards the player, hinge at the back. */
struct FChestArt
{
    // Nothing moves or glows after this many seconds.
    static constexpr double Finale=1.85;

    void Begin(USceneComponent* Root,bool Gold=false,float Depth=0.f);
    // Seconds since opening, or any negative value while shut. Every frame
    // depends on the arguments alone, so a late joiner can start at the end.
    void Pose(float OpenSeconds,float Clock);
    bool Scatter(double Age);

private:
    enum class EShown : uint8 { Nothing, Shut, Opening, Open };
    void RaiseTray(USceneComponent* Root);
    void Kindle(USceneComponent* Root);

    // Attached to the actor's root, which keeps them alive.
    TWeakObjectPtr<USceneComponent> Origin;
    TWeakObjectPtr<UProceduralMeshComponent> Hull,Lid,Helm,Tray,Motes,Ripple;
    TWeakObjectPtr<UPointLightComponent> Lamp;
    TWeakObjectPtr<UMaterialInstanceDynamic> Amber,Flare;
    bool Legendary=false;
    float Phase=0.f;
    EShown Shown=EShown::Nothing;
};
}
