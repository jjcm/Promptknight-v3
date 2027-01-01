#pragma once

#include "NightAtlas.h"

// Surveyed downhill spines, in atlas cells relative to the island centre.
// Radius is a half width in cm. Only the last few metres cross the tide.
namespace NightBrooks
{
using XY=FVector2D;
struct FBank { double X,Y,Radius; };
enum EWater { Snow, Wood, Reed, Downs };
inline constexpr FBank Melt[]={
    {-352,127,0},{-351,122,116},{-350,116,181},{-350,110,163},{-355,104,233},
    {-361,98,271},{-367,96,206},{-373,94,306},{-379,94.98,230},{-385,96,325},
    {-391,96,367},{-397,96,396},{-403,92,322},{-409,86,406},{-415,81,484},
    {-420,80,481},{-424,78,542},{-429,77,854}};
inline constexpr FBank Gorge[]={
    {-332,11,0},{-334,5,156},{-333,-1,193},{-335,-7,271},{-341,-13,192},
    {-347,-19,280},{-350,-25,336},{-350,-31,298},{-352,-37,363},{-353,-43,410},
    {-352.8,-49,381},{-353,-55,474},{-354,-61,544},{-351,-67,491},{-345,-73,420},
    {-339,-79,497},{-336,-85,712},{-335,-86,708},{-334,-88,852}};
inline constexpr FBank Fen[]={
    {-27,370,0},{-33,372,156},{-37,378,284},{-36,384,463},{-36,390,332},
    {-38,396,573},{-38,402,724},{-38,408,554},{-38,414,838},{-38,420,890},{-38,424,971},{-38,428,1124}};
inline constexpr FBank Grass[]={
    {328,224,0},{322,227,196},{319,231,247},{323,236,229},{329,242,293},
    {335,245,445},{341,244,378},{347,244,425},{354,249,456},{359,255,570},{362,258,737},{365,261,974}};
struct FPool { XY At; double X,Y,Level; };
inline const FPool Pools[]={{{-80960,134695},1320,940,754},{{-79720,142750},1510,1110,420}};

struct FRow
{
    XY P,Tangent;
    double Width;
    double Bank(double Side)const
    {
        const double Wobble=.069*FMath::Sin(.004*P.X+.003*P.Y+Side*1.7)+.029*FMath::Cos(.007*P.X-.009*P.Y+Side);
        return Width*(1.+Wobble);
    }
    XY Across(double Side)const{return P+XY(-Tangent.Y,Tangent.X)*(Side*Bank(Side));}
};
struct FRun
{
    EWater Kind;
    TArray<FRow> Rows;
    TArray<FBox2D> Bounds;
    FBox2D Box{ForceInit};

    template<int N>
    FRun(EWater Type,const FBank (&Beds)[N]):Kind(Type)
    {
        // Rounded bends. The renderer and bank queries share these rows.
        auto Point=[&](int I)
        {
            const auto& B=Beds[FMath::Clamp(I,0,N-1)];
            return XY(B.X,B.Y)*NightReach::Pitch;
        };
        for(int I=0;I<N-1;++I)
        {
            const XY A=Point(I),B=Point(I+1);
            const XY U=(B-Point(I-1))*.5,V=(Point(I+2)-A)*.5;
            int Steps=FMath::CeilToInt((B-A).Size()/65.);
            for(int J=0;J<Steps+(I==N-2);++J)
            {
                const double T=double(J)/Steps;
                const XY P=FMath::CubicInterp(A,U,B,V,T);
                const XY Tangent=FMath::CubicInterpDerivative(A,U,B,V,T).GetSafeNormal();
                const double Width=FMath::Lerp(Beds[I].Radius,Beds[I+1].Radius,T);
                Rows.Add(FRow{P,Tangent,Width});
                Box+=P;
            }
        }
        Box=Box.ExpandBy(1300.);
        for(int I=0;I<Rows.Num()-1;I+=64)
        {
            FBox2D BoundsOfReach(ForceInit);
            double Width=0.;
            for(int J=I;J<=FMath::Min(I+64,Rows.Num()-1);++J)
            {
                BoundsOfReach+=Rows[J].P;
                Width=FMath::Max(Width,Rows[J].Width);
            }
            Bounds.Add(BoundsOfReach.ExpandBy(Width*1.12+35.));
        }
    }
};
inline const FRun* Runs()
{
    static const FRun Paths[]={{Snow,Melt},{Wood,Gorge},{Reed,Fen},{Downs,Grass}};
    return Paths;
}
inline double Rim(double T){return 1.+.115*FMath::Cos(3.*T)+.07*FMath::Sin(7.*T)+.03*FMath::Cos(17.*T);}

// Signed distance to wet ground for foliage, footfalls and the listener.
inline double BankDistance(XY P,double Reach=0.)
{
    double Best=1.e8;
    for(const auto& Pool:Pools)
    {
        const XY D=P-Pool.At;
        if(D.SizeSquared()>FMath::Square(2000.+Reach))continue;
        const XY Q(D.X/Pool.X,D.Y/Pool.Y);
        const double RimGap=(Q.Size()-Rim(FMath::Atan2(Q.Y,Q.X)))*Pool.Y;
        const double Bank=(NightReach::Height(P.X,P.Y)-Pool.Level)*50.;
        Best=FMath::Min(Best,FMath::Max(Bank,RimGap));
    }
    for(int K=0;K<4;++K)
    {
        const auto& Run=Runs()[K];
        if(!Run.Box.ExpandBy(Reach).IsInside(P))continue;
        for(int Block=0;Block<Run.Bounds.Num();++Block)
        if(Run.Bounds[Block].ExpandBy(Reach).IsInside(P))
        for(int J=Block*64+1;J<=Block*64+64 && J<Run.Rows.Num();J+=4)
        {
            const FRow& A=Run.Rows[J-1];
            const FRow& B=Run.Rows[FMath::Min(J+3,Run.Rows.Num()-1)];
            if((A.P-P).SizeSquared()>FMath::Square(2100.+Reach))continue;
            const XY D=B.P-A.P;
            const double T=FMath::Clamp(((P-A.P)|D)/D.SizeSquared(),0.,1.);
            const XY Delta=P-(A.P+D*T);
            const double Side=(D^Delta)>0.?1.:-1.;
            Best=FMath::Min(Best,Delta.Size()-FMath::Lerp(A.Bank(Side),B.Bank(Side),T));
        }
    }
    return Best;
}
}
