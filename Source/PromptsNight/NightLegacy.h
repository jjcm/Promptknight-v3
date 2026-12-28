#pragma once
#include "CoreMinimal.h"

// Per-model counter. None of these fields confer ownership or change damage.
struct FNightLegacy
{
    int Plays=0,Tags=0,Best=0;
    int Games=0,Crowns=0,Eliminations=0,Keepers=0;
    bool Original=false;
    int64 First=0,Last=0;
    bool operator==(const FNightLegacy&) const = default;
    void AddGame(int Place,int Kills,bool FirstWin)
    {
        ++Plays;
        ++Games;
        Tags+=Kills;
        Eliminations+=Kills;
        Last=FDateTime::UtcNow().ToUnixTimestamp();
        if(Best==0 || Place<Best)Best=Place;
        if(Place==1)
        {
            ++Crowns;
            if(FirstWin){++Keepers; First=Last;}
        }
    }
    static int Trim(int Victories)
    {
        return Victories>=10?3:Victories>=3?2:Victories>=1?1:0;
    }
};
