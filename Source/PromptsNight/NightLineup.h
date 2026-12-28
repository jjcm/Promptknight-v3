#pragma once

#include "NightOnline.h"
#include "NightPilot.h"

// In each lobby the local player owns the front disc. Everyone else uses
// the party's canonical order, even if multiple members wear the same skin.
struct FNightLineup
{
    const FNightAccountMember* Members[4]={};
    int Count=0;
    explicit FNightLineup(const ANightPilot& Pilot)
    {
        const auto* Net=Pilot.Service.Get();
        if(!Net || !Net->InParty() || !Net->Self() || Net->Matched())return;
        if(Pilot.Screen!=ENightScreen::Play && !(Pilot.Screen==ENightScreen::Network && Net->Panel==0))return;
        Members[Count++]=Net->Self();
        for(const auto& Member:Net->Party)
            if(Member.Id!=Net->Account && Count<4)Members[Count++]=&Member;
        if(Count<2)Count=0;
    }
    double Width() const {return Count==2?375.:Count==3?285.:215.;}
    double X(int I) const
    {
        static constexpr int Order[3][4]={{0,1,0,0},{1,0,2,0},{1,2,0,3}};
        return 1094.+(Order[Count-2][I]-.5*(Count-1))*Width();
    }
};
