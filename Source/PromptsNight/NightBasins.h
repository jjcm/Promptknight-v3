#pragma once

#include "NightAtlas.h"

// Land, collision and the water skin use the same survey. Positions and
// radii are in atlas cells. Elevations are centimetres above the tide.
namespace NightBrooks
{
enum EWater { Snow, Wood, Reed, Downs, RunCount };

struct FBasin
{
    double X,Y,Rx,Ry,Level,Heading;
    FVector2D Center() const {return FVector2D(X,Y)*NightReach::Pitch;}
    double Rim(double Angle) const
    {
        return 1.+.095*FMath::Sin(3.*Angle+Heading)+.059*FMath::Cos(5.*Angle-Heading);
    }
    double Radius(FVector2D D) const
    {
        const FVector2D Q(D.X/Rx,D.Y/Ry);
        return Q.Size()/Rim(FMath::Atan2(Q.Y,Q.X));
    }
};
inline constexpr FBasin Lakes[RunCount]={
    {-418,80,3.65,5.45,210,-2.82}, {-334,-87,4.1,5.9,153,-1.1},
    {-38,407,7.6,5.45,522,1.57}, {353,249,4.8,5.1,480,.74}
};

// Lip spans a single atlas face. Both stepped valleys run towards -Y.
struct FLedge { EWater Kind; int X,Lip,Top,Drop; };
inline constexpr FLedge Ledges[]={{Snow,-350,120,11120,1400},{Snow,-350,114,9040,1380},{Wood,-334,6,7940,945}};

template<class Sample>
void ShapeGround(Sample Ground)
{
    for(const auto& L:Ledges)
    for(int Y=-3;Y<=2;++Y)
    for(int X=-4;X<=4;++X)
    {
        int16& Bed=Ground(L.X+X,L.Lip+Y);
        const double Bench=L.Top-(Y<0?L.Drop:0)+58.*Y+43.*X*X;
        const double Weight=(1.-FMath::SmoothStep(1.,4.5,FMath::Abs(double(X))))*
            (1.-FMath::SmoothStep(1.5,3.,FMath::Abs(Y+.5)));
        Bed=FMath::RoundToInt(FMath::Lerp(double(Bed),Bench,Weight));
    }
    for(int K=0;K<RunCount;++K)
    {
        const auto& Lake=Lakes[K];
        const FVector2D Axis(FMath::Cos(Lake.Heading),FMath::Sin(Lake.Heading));
        const int Limit=FMath::CeilToInt(2.*FMath::Max(Lake.Rx,Lake.Ry));
        for(int Y=-Limit;Y<=Limit;++Y)
        for(int X=-Limit;X<=Limit;++X)
        {
            const FVector2D D(X,Y);
            const double R=Lake.Radius(D);
            if(R>=1.65)continue;
            int16& Bed=Ground(int(Lake.X)+X,int(Lake.Y)+Y);
            const double Lip=FMath::SmoothStep(.60,1.19,R);
            double Bank=Lake.Level-78.+169.*Lip;
            // Keep the high walls of the enclosed basin. The coastal
            // basins have a second notch for a short, widening estuary.
            if(K==Wood)Bank=FMath::Max(Bank,FMath::Lerp(Bank,double(Bed),Lip));
            const double Cut=K==Wood && (D|Axis)>0.?0.:1.-FMath::SmoothStep(1.14,2.65,FMath::Abs(D^Axis));
            const double Thread=Lake.Level-46.-8.*(D|Axis);
            const double Channel=FMath::Lerp(Bank,FMath::Min(Bank,Thread),Cut);
            Bed=FMath::RoundToInt(FMath::Lerp(Channel,double(Bed),FMath::SmoothStep(1.10,1.65,R)));
        }
    }
}
}
