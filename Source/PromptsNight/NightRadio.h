#pragma once
#include "CoreMinimal.h"

namespace NightRadio
{
    inline constexpr const TCHAR* Songs[]={
        TEXT("SlopTide"),TEXT("SlopSwitch"),TEXT("SlopSiren"),
        TEXT("SlopQuarry"),TEXT("SlopFoil"),TEXT("SlopLagoon"),
        TEXT("SlopEviction"),TEXT("SlopHologram"),TEXT("SlopRetro")
    };
    inline constexpr int Count=UE_ARRAY_COUNT(Songs);

    // In a seat the stereo stays close. Outside, attenuate rapidly with true
    // distance from the listener, irrespective of the third-person camera arm.
    inline float Level(bool Inside,double Cm)
    {
        if(Inside)return 1.f;
        const float Distance=FMath::Clamp(float(Cm-135.)/865.f,0.f,1.f);
        return .73f*FMath::Square(1.f-Distance);
    }

    // Use the same clock for every listener, even after a mute or a seat swap.
    inline int Locate(const float (&Lengths)[Count],int First,float& Seconds)
    {
        float Period=0.f;
        for(const float Length:Lengths)Period+=Length;
        if(Period<=0.f)return INDEX_NONE;
        Seconds=FMath::Fmod(FMath::Max(Seconds,0.f),Period);
        for(int Step=0;Step<Count;++Step)
        {
            const int Index=(First+Step)%Count;
            if(Seconds<Lengths[Index])return Index;
            Seconds-=Lengths[Index];
        }
        return INDEX_NONE;
    }
}
