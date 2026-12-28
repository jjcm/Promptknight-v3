#pragma once
#include "CoreMinimal.h"

namespace NightSeatPan
{
    // One bucket seat in the middle of the car. The cushion and the back share a section,
    // and this is the right half of it: two and a half soft rolls, then a bolster with a
    // light outer face. Each place has its distance from the middle, how far it stands up,
    // and its tone, because cloth goes dark where it is stitched down. Past the ridge of
    // the bolster the height gives way to a share of the drop to its edge.
    struct FPleat{double Y,Rise,Tone;};
    constexpr FPleat Pleats[]={
        {0,.9,1.08},{2.3,.42,.98},{3.5,-.8,.58},{4.7,.42,.98},{7,.9,1.08},{9.3,.42,.98},{10.5,-.8,.58},{11.7,.42,.98},{14,.9,1.08},{16.3,.42,.98},
        {17.5,-.8,.58},{18.47,1.26,.9},{19.98,2.32,1.02},{21,2.55,1.08},{22.2,2.45,1.06},{23.5,.139,1.06},{24.55,.485,1},{25,1,.86}};
    constexpr int Seam=10,Ridge=14,Edge=UE_ARRAY_COUNT(Pleats)-1,PleatSpan=2*Edge;
    inline double Plump(int Place,double Pleat,double Bolster,double Brink)
    {
        const double Rise=Pleats[Place].Rise;
        if(Place<=Seam)return Rise*Pleat;
        return Place<=Ridge?Rise*Bolster:FMath::Lerp(Pleats[Ridge].Rise*Bolster,Brink,Rise);
    }
    // The cushion runs from the foot of its front over a round nose to the back, and down
    // again. Each row has its place along and up, the way it looks in degrees up from the
    // front, how full its pleats and bolsters are, how far its corners are drawn in, and
    // its tone.
    constexpr double Courses[][7]={{12,67,0,.6,.5,1,.7},{12.8,74.8,0,1,.5,1,.94},{11.97,77.9,30,1,.62,.8,1.02},{9.7,80.17,60,1,.72,.4,1.04},
        {6.6,81,90,1,.8,.1,1.02},{-14,80.3,90,1,1,0,.96},{-30,81.5,90,1,1,0,.55},{-31,67,90,0,0,0,.5}};
    constexpr int Rows=UE_ARRAY_COUNT(Courses)-1,Cols=PleatSpan+2;
    inline FVector Pan(int Row,int Column)
    {
        const double* At=Courses[Row];
        const FPleat& Pleat=Pleats[FMath::Abs(Column)];
        // The foot is a little smaller all round than the pad above it.
        const double Y=Pleat.Y*(At[1]<70.?.97:1.);
        const double Angle=At[2]*UE_DOUBLE_TWO_PI/360.;
        const double Radius=Plump(FMath::Abs(Column),At[3],At[4],-2.5*At[4]);
        return FVector(At[0]+cos(Angle)*Radius-2.6*At[5]*FMath::Pow(Pleat.Y/25.,6.),Column<0?-Y:Y,At[1]+sin(Angle)*Radius);
    }
    // The artwork splits each quilted cell across its shorter diagonal.
    // Store that geometry once. Only the two upper courses and the rolled
    // nose of the seat can make contact with a rear paw.
    inline double Top(double X,double Y)
    {
        struct FTop
        {
            FVector Grid[4][PleatSpan+1];
            FTop()
            {
                for(int R=0;R<4;++R)
                    for(int C=0;C<=PleatSpan;++C)Grid[R][C]=Pan(R+3,C-Edge);
            }
        };
        static const FTop Surface;
        const auto Height=[&](FVector A,FVector B,FVector C)
        {
            const FVector D=B-A,E=C-A;
            const double K=D.X*E.Y-D.Y*E.X;
            const double U=((X-A.X)*E.Y-(Y-A.Y)*E.X)/K;
            const double V=((Y-A.Y)*D.X-(X-A.X)*D.Y)/K;
            return U>=-1.e-6 && V>=-1.e-6 && U+V<=1.000001?A.Z+U*D.Z+V*E.Z:0.;
        };
        int J=0;
        while(J<PleatSpan && Surface.Grid[0][J+1].Y<Y)++J;
        if(J==PleatSpan || Y<-25.)return 0.;
        for(int R=0;R<3;++R)
        {
            const FVector A=Surface.Grid[R][J],B=Surface.Grid[R][J+1];
            const FVector D=Surface.Grid[R+1][J+1],E=Surface.Grid[R+1][J];
            const double H=(D-A).SizeSquared()<=(E-B).SizeSquared()?
                FMath::Max(Height(A,B,D),Height(A,D,E)):FMath::Max(Height(A,B,E),Height(B,D,E));
            if(H>0.)return H;
        }
        return 0.;
    }
}
