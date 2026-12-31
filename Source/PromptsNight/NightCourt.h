#pragma once

#include "NightAtlas.h"

// Continuous wear, shared by the foliage placer, the sound underfoot
// and persistent impressions in soft ground. Coordinates in metres
// inside the fort and centimetres outside it.
namespace NightCourt
{
    struct FPath
    {
        int Kind;
        double X,Y,ToX,ToY,Width,Bend;
    };
    inline constexpr FPath Paths[]={
        {0,10,0,42,0,4.6,0},
#include "NightApproaches.inl"
    };

    inline double Wear(int Kind,double U,double V)
    {
        double Worn=0.;
        for(const auto& P:Paths)
        {
            if(P.Kind!=0 && P.Kind!=Kind)continue;
            const double X=U-P.X,Y=V-P.Y,DX=P.ToX-P.X,DY=P.ToY-P.Y;
            const double Length2=DX*DX+DY*DY;
            const double T=FMath::Clamp((X*DX+Y*DY)/Length2,0.,1.);
            const double Bow=4.*P.Bend*T*(1.-T)/FMath::Sqrt(Length2);
            const double Off=X-DX*T+DY*Bow,Lateral=Y-DY*T-DX*Bow;
            const double Radius=P.Width*(1.19-.32*T);
            const double A=1.-FMath::SmoothStep(.38,1.38,FMath::Sqrt(Off*Off+Lateral*Lateral)/Radius);
            Worn=FMath::Max(Worn,A*(P.Kind?.87:.97));
        }
        return Worn;
    }

    inline double Yard(FVector2D At)
    {
        double Worn=0.;
        for(const auto& Lot:NightReach::Lots())
        {
            const int Kind=Lot.Kind;
            if(Kind>=50 && Kind<58)continue;
            const bool Camp=Kind>=20 && Kind<28;
            const bool Fort=Kind>=40 && Kind<48;
            const bool Town=(Kind>=8 && Kind<18) || (Kind>=30 && Kind<38) || Fort;
            const bool Shop=Kind>=60 && Kind<68;
            const double Size=Kind==68?3080.:Town?.86*Lot.Radius:Camp?490.:Shop?1150.:840.;
            const FVector2D Arm=At-FVector2D(Lot.Origin);
            if(Arm.SizeSquared()>FMath::Square(1.45*Size))continue;
            const double Cos=FMath::Cos(Lot.Yaw),Sin=FMath::Sin(Lot.Yaw);
            const double U=Arm.X*Cos+Arm.Y*Sin,V=Arm.Y*Cos-Arm.X*Sin;
            const FVector2D Oval(U/(Camp?1.06*Size:Size),V/(Camp?.38*Size:.88*Size));
            const double R=Oval.Size();
            double Value=(Camp?.72:.93)*(1.-FMath::SmoothStep(.56,1.33,R));
            if(Fort)Value=FMath::Max(Value*(1.-.86*FMath::SmoothStep(.42,.92,R)),Wear(Kind,U*.01,V*.01));
            Worn=FMath::Max(Worn,Value);
        }
        return Worn;
    }
}
