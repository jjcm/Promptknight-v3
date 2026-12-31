#pragma once

#include "NightOnline.h"
#include "NightPilot.h"

// The local player leads the lobby. At settlement everyone sees the same
// MVP up front, using the match skins even if the party has since changed.
struct FNightLineup
{
    const FNightAccountMember* Members[NightRules::PartySize]={};
    const FNightRoundLine* Results[NightRules::PartySize]={};
    int Count=0;
    bool Finished() const {return Results[0]!=nullptr;}
    explicit FNightLineup(const ANightPilot& Pilot)
    {
        if(Pilot.SquadResults())
        {
            const auto& Rows=Pilot.ReportRows;
            const int Best=FNightRoundLine::MVP(Rows);
            Results[Count++]=&Rows[Best];
            for(int I=0;I<Rows.Num();++I)
            {
                if(I==Best)continue;
                int Slot=Count++;
                while(Slot>1 && Rows[I].Name.Compare(Results[Slot-1]->Name,ESearchCase::CaseSensitive)<0)
                {
                    Results[Slot]=Results[Slot-1];
                    --Slot;
                }
                Results[Slot]=&Rows[I];
            }
            return;
        }
        const auto* Net=Pilot.Service.Get();
        if(!Net || !Net->InParty() || !Net->Self() || Net->Matched())return;
        if(Pilot.Screen!=ENightScreen::Play && !(Pilot.Screen==ENightScreen::Network && Net->Panel==0))return;
        Members[Count++]=Net->Self();
        for(const auto& Member:Net->Party)
            if(Member.Id!=Net->Account && Count<NightRules::PartySize)Members[Count++]=&Member;
        if(Count<2)Count=0;
    }
    double Width() const {return Count==2?375.:Count==3?285.:215.;}
    double X(int I) const
    {
        static constexpr int Order[3][4]={{0,1,0,0},{1,0,2,0},{1,2,0,3}};
        return 1094.+(Order[Count-2][I]-.5*(Count-1))*Width();
    }
};
