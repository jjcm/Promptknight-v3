#pragma once
#include "CoreMinimal.h"

class UWorld;
class ANightFighter;

// Gusts cross the open Downs on the match clock. The client sees the same
// field as the server without replicating a particle or a launch direction.
namespace NightWind
{
    struct FGust
    {
        FVector2D Along=FVector2D::ZeroVector;
        double Strength=0.;

        // Preserve the steering direction. Even a perfect headwind can
        // only cancel the horizontal launch, never throw a player backwards.
        double Carry(FVector Heading) const
        {
            const double Dot=Along|FVector2D(Heading);
            return FMath::Max(0.,1.+Strength*Dot*(Dot>0.?.68:1.18));
        }
    };
    // Local air passing the player. Never feed this back into movement.
    FVector Travel(const ANightFighter& Who);
    inline double Rush(double Speed)
    {
        return .27*FMath::SmoothStep(520.,860.,Speed)+.73*FMath::SmoothStep(860.,2700.,Speed);
    }
    FVector Steering(const ANightFighter& Who);
    FGust Sample(int32 Seed,double Seconds,FVector2D Place);
    FGust At(const UWorld& World,FVector2D Place);
}
