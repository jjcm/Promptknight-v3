#pragma once

#include "CoreMinimal.h"

// Wall-clock time between engine frames. A cap, loss of focus or sleep
// can all lengthen a frame. These counters do not assign a cause.
struct FNightPacing
{
    // Upper bounds at 0.25 ms intervals. The last bin is above 250 ms.
    static constexpr int Overflow=1001;
    int Bins[Overflow+1]={};
    int Count=0,Over25=0,Over50=0,Over100=0;
    double First=0.,End=0.,PeakAt=0.;
    int64 TotalUs=0,PeakUs=0;

    void Add(double A,double B)
    {
        const double Us=(B-A)*1.e6;
        if(!(Us>=.5) || Us>1.e15)return;
        const int64 Span=int64(Us+.5);
        if(!Count)First=A;
        End=B;
        TotalUs+=Span;
        ++Count;
        Over25+=Span>25000;
        Over50+=Span>50000;
        Over100+=Span>100000;
        ++Bins[FMath::Min<int64>((Span+249)/250,Overflow)];
        if(Span>PeakUs)
        {
            PeakUs=Span;
            PeakAt=B;
        }
    }

    int PercentileBin(int Percent) const
    {
        int Remaining=(Count*Percent+99)/100;
        for(int Index=0;Index<Overflow;++Index)
        {
            Remaining-=Bins[Index];
            if(Remaining<=0)return Index;
        }
        return Overflow;
    }
};
