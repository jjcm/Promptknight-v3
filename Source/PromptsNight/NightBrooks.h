#pragma once

#include "NightBasins.h"

// Surveyed downhill spines, in atlas cells relative to the island centre.
// Radius is a half width in cm. Only the last few metres cross the tide.
namespace NightBrooks
{
using XY=FVector2D;
struct FBank { double X,Y,Radius; };
inline constexpr FBank Melt[]={
    {-352,127,87},{-350,122,141},{-350,116,181},{-350,110,163},{-355,104,233},
    {-361,98,271},{-367,96,206},{-373,94,306},{-379,94.98,230},{-385,96,325},
    {-391,96,367},{-397,96,396},{-403,92,322},{-409,86,406},{-415,81,313},
    {-420,79.3,348},{-424,78,1430},{-429,77,2480}};
inline constexpr FBank Gorge[]={
    {-332,11,99},{-334,5,156},{-333,-1,193},{-335,-7,271},{-341,-13,192},
    {-347,-19,280},{-350,-25,336},{-350,-31,298},{-352,-37,363},{-353,-43,410},
    {-352.8,-49,381},{-353,-55,474},{-354,-61,544},{-351,-67,491},{-345,-73,420},
    {-339,-79,497},{-336,-83,370},{-334,-87,320}};
inline constexpr FBank Fen[]={
    {-27,370,106},{-33,372,156},{-37,378,284},{-36,384,463},{-36,390,332},
    {-38,396,573},{-38,402,409},{-38,408,310},{-38,414,838},{-38,420,1270},{-38,424,2130},{-38,428,2540}};
inline constexpr FBank Grass[]={
    {328,224,114},{322,227,196},{319,231,247},{323,236,229},{329,242,293},
    {335,245,445},{341,244,378},{347,244,425},{353,249,374},{359,255,1060},{362,258,2050},{365,261,2560}};
struct FPool { XY At; double X,Y,Level; };
inline const FPool Pools[]={{{-80960,134695},1320,940,754},{{-79720,142750},1510,1110,420}};

struct FRow
{
    XY P,Tangent;
    double Width;
    // Signed curvature over a reach. Positive turns towards the positive
    // transverse axis (-Ty, Tx). One side deposits while the other scours.
    double Bend=0.;
    double Pool=0.,Level=0.,Grade=0.,Fall=0.,Foam=0.,Curtain=0.;
    double Rapids() const {return FMath::SmoothStep(.115,.48,Grade)*(1.-Pool);}
    double Pace() const {return FMath::Lerp(1.+1.8*Rapids()+Grade*.81,.24,Pool);}
    double Surface(double Bed,double Lift,double Lane) const
    {
        const double Tongue=Fall*(1.-FMath::SmoothStep(.68,1.,FMath::Abs(Lane)));
        // A submerged channel meets a level sheet. Never drag a stream
        // underground to reach that level on the upstream side of a rim.
        const double Free=Bed+Lift+Tongue;
        return FMath::Max(Free,FMath::Lerp(Free,Level,Pool));
    }
    double Bar(double Side)const{return FMath::Max(0.,Bend*Side);}
    double Shelf(double Side)const
    {
        const double Inside=Bar(Side),Outside=Bar(-Side);
        return FMath::Min(330.,Width*(.58*Inside+.23*Outside));
    }
    double Bank(double Side)const
    {
        const double Wobble=.061*FMath::Sin(.002*P.X+.003*P.Y+Side*1.7)+.021*FMath::Cos(.005*P.X-.004*P.Y+Side);
        return Width*(1.+Wobble-.36*Bar(Side)+.05*Bar(-Side));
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
        // Follow the mean upstream and downstream bearings, not the
        // oscillations of a single pair of samples. Taper into the sea.
        for(int I=1;I+1<Rows.Num();++I)
        {
            auto& Here=Rows[I];
            const int Span=FMath::Min3(24,I,Rows.Num()-1-I);
            const XY In=(Here.P-Rows[I-Span].P).GetSafeNormal();
            const XY Out=(Rows[I+Span].P-Here.P).GetSafeNormal();
            const double Turn=In^Out;
            const double Deposit=FMath::SmoothStep(.09,.55,FMath::Abs(Turn));
            Here.Bend=FMath::Sign(Turn)*Deposit*FMath::SmoothStep(0.,14.,double(Span));
        }
        const auto& Lake=Lakes[Kind];
        double Length=0.;
        for(int I=0;I<Rows.Num();++I)
        {
            auto& Row=Rows[I];
            const XY A=Rows[FMath::Max(0,I-1)].P,B=Rows[FMath::Min(I+1,Rows.Num()-1)].P;
            if(I)Length+=(Row.P-A).Size();
            Row.Grade=FMath::Max(0.,(NightReach::Height(A.X,A.Y)-NightReach::Height(B.X,B.Y))/(B-A).Size());
            const double R=Lake.Radius((Row.P-Lake.Center())/NightReach::Pitch);
            Row.Pool=1.-FMath::SmoothStep(1.,1.44,R);
            Row.Level=Lake.Level-3.+6.*FMath::SmoothStep(.78,1.12,R);
            Row.Bend*=1.-Row.Pool;
            for(const auto& L:Ledges)
            {
                if(L.Kind!=Kind)continue;
                const double T=L.Lip-Row.P.Y/NightReach::Pitch;
                // Free water clears the face on a parabola before it
                // rejoins the bed. A short turbulent apron spreads below.
                Row.Curtain=FMath::Max(Row.Curtain,1.-FMath::SmoothStep(.48,.80,FMath::Abs(T-.5)));
                if(T>0. && T<1.)Row.Fall=L.Drop*T*(1.-T);
                const double Apron=FMath::SmoothStep(.92,1.07,T)*(1.-FMath::SmoothStep(1.12,1.98,T));
                Row.Foam=FMath::Max(Row.Foam,Apron);
            }
            const double Pulse=.15*FMath::Sin(Length*.0031)+.095*FMath::Sin(Length*.0077+.4);
            const double Throat=1.+Pulse-.17*Row.Rapids()+.49*Row.Foam+.21*Row.Curtain;
            Row.Width*=FMath::Lerp(Throat,1.,FMath::Max(Row.Pool,FMath::SmoothStep(440.,980.,Row.Width)));
        }
        double Margin=0.;
        for(int I=0;I<Rows.Num()-1;I+=64)
        {
            FBox2D BoundsOfReach(ForceInit);
            double Width=0.;
            for(int J=I;J<=FMath::Min(I+64,Rows.Num()-1);++J)
            {
                BoundsOfReach+=Rows[J].P;
                Width=FMath::Max(Width,Rows[J].Width);
            }
            const double Pad=Width*1.17+35.;
            Bounds.Add(BoundsOfReach.ExpandBy(Pad));
            Margin=FMath::Max(Margin,Pad);
        }
        Box=Box.ExpandBy(Margin);
    }
};
inline const FRun* Runs()
{
    static const FRun Paths[]={{Snow,Melt},{Wood,Gorge},{Reed,Fen},{Downs,Grass}};
    return Paths;
}
inline double Rim(double T){return 1.+.115*FMath::Cos(3.*T)+.07*FMath::Sin(7.*T)+.03*FMath::Cos(17.*T);}

// Signed distance to wet ground for foliage, footfalls and the listener.
inline double BankDistance(XY P,double Reach=0.,bool IncludeShelves=false)
{
    if(IncludeShelves)Reach+=330.;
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
    for(int K=0;K<RunCount;++K)
    {
        const auto& Lake=Lakes[K];
        const XY Offset=P-Lake.Center();
        if(Offset.SizeSquared()<FMath::Square(2.*FMath::Max(Lake.Rx,Lake.Ry)*NightReach::Pitch+Reach))
        {
            // Only count the flat sheet where the actual ground is wet.
            const double Radius=Lake.Radius(Offset/NightReach::Pitch);
            const double Gap=(Radius-1.23)*FMath::Min(Lake.Rx,Lake.Ry)*NightReach::Pitch;
            Best=FMath::Min(Best,FMath::Max(Gap,(NightReach::Height(P.X,P.Y)-Lake.Level)*3.));
        }
        const auto& Run=Runs()[K];
        if(!Run.Box.ExpandBy(Reach).IsInside(P))continue;
        for(int Block=0;Block<Run.Bounds.Num();++Block)
        if(Run.Bounds[Block].ExpandBy(Reach).IsInside(P))
        for(int J=Block*64+1;J<=Block*64+64 && J<Run.Rows.Num();++J)
        {
            const FRow& A=Run.Rows[J-1];
            const FRow& B=Run.Rows[J];
            if((A.P-P).SizeSquared()>FMath::Square(FMath::Max(A.Width,B.Width)*1.17+110.+Reach))continue;
            const XY D=B.P-A.P;
            const double T=FMath::Clamp(((P-A.P)|D)/D.SizeSquared(),0.,1.);
            const XY Delta=P-(A.P+D*T);
            const double Side=(D^Delta)>0.?1.:-1.;
            const double Width=FMath::Lerp(A.Bank(Side),B.Bank(Side),T);
            const double Extra=IncludeShelves?FMath::Lerp(A.Shelf(Side),B.Shelf(Side),T):0.;
            Best=FMath::Min(Best,Delta.Size()-Width-Extra);
        }
    }
    return Best;
}
}
