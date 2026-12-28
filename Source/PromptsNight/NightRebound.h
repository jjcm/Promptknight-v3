#pragma once

#include "CoreMinimal.h"

// Angular response about the centre of the sprung chassis. The ground
// solver still has its own reference plane for tire traces and throttle.
// This extra rotation travels with the hull, seat sockets and passengers.
struct FNightRebound
{
    FRotator Deflection=FRotator::ZeroRotator;
    FRotator Rate=FRotator::ZeroRotator;
    float Slide=0.f;
    bool Moving() const {return Slide>0.f || Rate.Pitch!=0. || Rate.Roll!=0. || Rate.Yaw!=0. || !Deflection.IsNearlyZero(.01);}

    void Strike(FVector LocalPoint,FVector Normal,FVector Half,double Speed)
    {
        // Inverse inertia of a cuboid per unit mass. The higher the
        // contact lies on one corner, the more it lifts that corner.
        FVector Arm=LocalPoint.BoundToBox(-Half,Half);
        if(FMath::Abs(Normal.Z)<.38)
        {
            // A broad, square wall face can return an arbitrary corner
            // of the bumper. Use the centre of pressure for that case.
            Arm.Y*=FMath::Clamp(FMath::Abs(Normal.Y)*2.6,.0,1.);
            // The low outer rail takes a scrape below the mass
            // centre. The support polygon need not be a single point.
            Arm.Z=FMath::Lerp(Arm.Z,-42.,.93);
        }
        // Tires and dampers absorb a moderate one-wheel landing.
        // A very hard strike bottoms them out and can turn the car over.
        const double Transfer=1.-.73*FMath::Abs(Normal.Z)*(1.-FMath::SmoothStep(1210.,2000.,Speed));
        const FVector Moment=FVector::CrossProduct(Arm,Normal)*(Speed*Transfer);
        const FVector Square=Half*Half;
        const auto Degrees=[](double Rads){return FMath::RadiansToDegrees(Rads);};
        Rate.Yaw=FMath::Clamp(Rate.Yaw+Degrees(.63*Moment.Z/(Square.X+Square.Y)),-159.,159.);
        Rate.Pitch=FMath::Clamp(Rate.Pitch-Degrees(1.32*Moment.Y/(Square.X+Square.Z)),-285.,285.);
        Rate.Roll=FMath::Clamp(Rate.Roll-Degrees(1.13*Moment.X/(Square.Y+Square.Z)),-640.,640.);
        Slide=FMath::Max(Slide,float(FMath::Clamp((Speed-160.)*.00021,.08,.56)));
    }

    double Step(double Dt,bool Airborne)
    {
        const double Travel=Rate.Yaw*Dt;
        Rate.Yaw*=FMath::Exp(-Dt*(Airborne?1.7:6.1));
        if(FMath::Abs(Rate.Yaw)<.25)Rate.Yaw=0.;
        auto Spring=[&](double& Position,double& Speed,double Limit)
        {
            // Free rotation in flight, damped suspension on contact.
            // Substep to retain the same rebound at low rendering rates.
            const double K=Airborne?12.:191.;
            const double Drag=Airborne?1.7:15.;
            for(double Time=Dt;Time>.000001;)
            {
                const double D=FMath::Min(Time,1./180.);
                Speed-=(Position*K+Speed*Drag)*D;
                Position+=Speed*D;
                if(FMath::Abs(Position)>Limit)
                {
                    Position=FMath::Sign(Position)*Limit;
                    Speed*=-.32;
                }
                Time-=D;
            }
            if(FMath::Abs(Position)<.035 && FMath::Abs(Speed)<.42)Speed=Position=0.;
        };
        Spring(Deflection.Pitch,Rate.Pitch,41.);
        Spring(Deflection.Roll,Rate.Roll,142.);
        Slide=FMath::Max(0.f,Slide-float(Dt));
        return Travel;
    }

    FTransform Pose(FVector Hub,FRotator Plane,FVector Axes,FVector Center) const
    {
        if(Deflection.IsZero())return FTransform(Plane,Hub);
        const FQuat Turn=Deflection.Quaternion();
        const FVector Up=Turn.UnrotateVector(FVector::UpVector);
        // Pivot over the lowest axle or, past vertical, over the roll bar.
        // The suspension absorbs the first 8 cm of travel.
        const double Bottom=FMath::Abs(Up.X)*Axes.X+FMath::Abs(Up.Y)*Axes.Y+
            FMath::Abs(Up.Z)*(Up.Z<0.?143.:Center.Z);
        const double Lift=FMath::Max(0.,Bottom-Center.Z-8.);
        const FQuat Base=Plane.Quaternion();
        return FTransform(Base*Turn,Hub+Base.RotateVector(Center+FVector(0.,0.,Lift)-Turn.RotateVector(Center)));
    }
};
