#pragma once
#include "CoreMinimal.h"

// All offsets are in local centimetres. The wheel is raked toward the
// driver, hence a turn moves a hand toward the dashboard as well as up.
namespace NightCabin
{
    inline const FVector Hub(40,0,122);
    inline const FVector Hip(-15,0,92);
    inline const FVector Column=FVector(-.891,0,.454).GetSafeNormal();
    // Keep the crew's hands and feet in rig space. The longer touring
    // chassis adds a second row, with a slightly raised rear footwell.
    inline FVector Chassis(int Seats,int Index)
    {
        const double Side=Index%2?1.:-1.;
        if(Seats==4)return FVector(Index<2?99.:-103.,73.*Side,Index<2?0.:14.);
        return Seats==2?FVector(0.,73.*Side,0.):FVector::ZeroVector;
    }
    // The seat runners sit 5 cm outside the chassis rails. Slide the
    // rear bench 27 cm back to keep the grips clear of long tails,
    // including when passengers join partway through a steering cycle.
    inline FVector Station(int Seats,int Index)
    {
        if(Seats<=1)return FVector::ZeroVector;
        return Chassis(Seats,Index)+FVector(Index<2?0.:-27.,Index%2?5.:-5.,0.);
    }
    inline FVector Axle(int Seats,int Corner)
    {
        const FVector Shift=Chassis(Seats,Corner);
        return FVector(Corner<2?122.:-122.,Corner%2?87.:-87.,40.)+FVector(Shift.X,Shift.Y,0.);
    }
    inline FVector Bounds(int Seats)
    {
        return FVector(183.+FMath::Abs(Chassis(Seats,Seats-1).X),97.+Chassis(Seats,1).Y,50.);
    }
    inline FQuat Turn(float Steering)
    {
        return FQuat(Column,FMath::DegreesToRadians(34.*Steering));
    }
    inline FVector3f Grip(int Hand,float Steering)
    {
        return FVector3f(Hub-Hip+FVector(0,0,88)+Turn(Steering).RotateVector(FVector(0,Hand?-23.:23.,0)));
    }
    // The sewn grips use three straight pieces, each 18 degrees long.
    // Share the same path for the visible leather and contact tests.
    constexpr double Leather=2.3;
    inline FVector Wrap(int Hand,int K)
    {
        const double A=FMath::DegreesToRadians(63.+18.*K);
        return 23.*((FVector::RightVector^Column)*FMath::Cos(A)+
            FVector::RightVector*(Hand?-FMath::Sin(A):FMath::Sin(A)));
    }
    struct FRim
    {
        FVector3f At[4],Axis[3];
        float Length[3];
        FRim(int Hand,float Steering)
        {
            const auto Spin=Turn(Steering);
            for(int K=0;K<4;++K)At[K]=FVector3f(Hub-Hip+FVector(0,0,88)+Spin.RotateVector(Wrap(Hand,K)));
            for(int K=0;K<3;++K)
            {
                Axis[K]=At[K+1]-At[K];
                Length[K]=Axis[K].Size();
                Axis[K]/=Length[K];
            }
        }
        float DistanceSquared(FVector3f Sample) const
        {
            float Best=MAX_flt;
            for(int K=0;K<3;++K)
            {
                const FVector3f Delta=Sample-At[K];
                const float Range=FMath::Clamp(Delta|Axis[K],0.f,Length[K]);
                Best=FMath::Min(Best,(Delta-Axis[K]*Range).SizeSquared());
            }
            return Best;
        }
    };
    inline FRotator Roll(float Steering,float Ratio)
    {
        return FRotator(0.,0.,Steering*Ratio*3.);
    }
}
