#pragma once

#include "NightAtlas.h"
#include "NightBrooks.h"

// Only one listener is active. All measurements use the same triangle and
// continuous fields as collision and the ground painter, even on a three-way seam.
namespace NightHabitat
{
    struct FMix
    {
        float Gain[8]{};
        float Ocean=0.f,Ripples=0.f;
    };

    inline FMix Sample(const FVector& Ear,float Indoors)
    {
        const FVector2D P(Ear);
        const double Ground=NightReach::Height(Ear.X,Ear.Y);
        const double Fade=1.-FMath::SmoothStep(800.,7300.,Ear.Z-Ground);
        const auto Field=NightReach::Climate(P);
        // Sense open water across dunes and cliff tops. Keep a little surf at a
        // cliff edge, even when the player's feet are far above sea level.
        double Surf=1.-FMath::SmoothStep(15.,165.,Ground);
        // A separate near-shore layer keeps stream sounds out of the
        // high forest. The tidal edge is where the ground meets Z=0.
        double NearBank=1.-FMath::SmoothStep(0.,72.,Ground);
        for(int I=0;I<12;++I)
        {
            const double A=I*(UE_DOUBLE_PI/6.);
            const FVector2D U(FMath::Cos(A),FMath::Sin(A));
            for(int J=1;J<=4;++J)
            {
                const auto Q=P+U*(J*338.);
                const double Wet=1.-FMath::SmoothStep(0.,48.,NightReach::Height(Q.X,Q.Y));
                NearBank=FMath::Max(NearBank,Wet*(1.-FMath::SmoothStep(0.,5.,double(J))));
            }
            for(int J=1;J<=4;++J)
            {
                const FVector2D Q=P+U*(J*2050.);
                const double Near=1.-FMath::SmoothStep(-85.,165.,NightReach::Height(Q.X,Q.Y));
                Surf+=Near*(5.-J)/29.;
            }
        }
        Surf=FMath::SmoothStep(0.,1.,Surf);
        const double Cover=1.-.71*Indoors;
        FMix Result;
        Result.Ocean=float((.008+.067*Surf)*Cover*(.26+.74*Fade));
        const double Low=1.-FMath::SmoothStep(172.,990.,Ear.Z);
        Result.Ripples=float((.043*NearBank*Cover*Low)*(.55+.45*(Field.Weight[2]+Field.Weight[7])));
        const double Water=1.-FMath::SmoothStep(0.,2180.,NightBrooks::BankDistance(P,2180.));
        Result.Ripples=FMath::Max(Result.Ripples,float(.103*Water*Fade*Cover*(1.-.38*Field.Weight[7])));
        const float Total=float(.138*Fade*Cover*(1.-.36*Surf));
        // Equal-power blend. Feather the faint tail to silence before launching
        // another loop for the mesh border's last quantized flecks of color.
        for(int I=0;I<8;++I)
        {
            const float Share=Field.Weight[I];
            Result.Gain[I]=Total*FMath::Sqrt(Share)*FMath::SmoothStep(.002f,.021f,Share);
        }
        return Result;
    }
}
