#pragma once
#include "NightAtlas.h"

// The taxi approach was added after the island painting was locked. Keep
// its baked curve in one place for the tyres, vegetation and painted ruts.
namespace NightSkyDrive
{
    inline const NightReach::FSite& Hotel()
    {
        static const NightReach::FSite Site=
#include "NightSkyPlot.inl"
        ;
        return Site;
    }
    inline const FIntPoint Way[]={
#include "NightSkyDrive.inl"
    };
    inline FVector2D Point(int I){return FVector2D(Way[I].X,Way[I].Y);}

    inline FTransform Gateway()
    {
        const int Mid=52;
        const FVector2D Down=(Point(Mid+1)-Point(Mid-1)).GetSafeNormal();
        auto Center=Hotel().Origin+FVector(Point(Mid),0.);
        Center.Z=NightReach::Height(Center.X,Center.Y);
        return FTransform(FQuat(FVector::UpVector,FMath::Atan2(Down.Y,Down.X)),Center);
    }

    // Encode lateral offset continuously through zero. Interpolating an
    // unsigned distance on 3.75 m triangles pinches a track at diagonals.
    // The second coordinate fades the ink into the apron and through road.
    inline FVector2D Brush(FVector2D P)
    {
        if(P.X<2400. || P.X>11600. || FMath::Abs(P.Y)>3100.)return FVector2D::ZeroVector;
        double Best=MAX_dbl,Side=0.;
        for(int I=1;I<UE_ARRAY_COUNT(Way);++I)
        {
            const FVector2D A=Point(I-1),D=Point(I)-A,R=P-A;
            const double U=FMath::Clamp((R|D)/D.SizeSquared(),0.,1.);
            const double Sep=(R-D*U).SizeSquared();
            if(Sep>=Best)continue;
            Best=Sep;
            Side=(D^R)/D.Size();
        }
        const double Width=FMath::SmoothStep(2760.,3375.,P.X)*(1.-FMath::SmoothStep(10220.,10950.,P.X));
        return FVector2D(Side,Width*(1.-FMath::SmoothStep(980.,1550.,FMath::Sqrt(Best))));
    }
}
