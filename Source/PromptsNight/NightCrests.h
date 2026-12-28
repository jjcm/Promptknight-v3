#pragma once
#include "NightCanvas.h"
#include "NightBook.h"

namespace Ink::Crests
{
    // Milestones belong to this exact skin. No progression carries across
    // to another model, and there are no changes to gameplay statistics.
    inline C Tone(int Rank)
    {
        return Rank>=3?Sun:Rank==2?Lilac:Sea;
    }
    inline FString Name(int Rank)
    {
        return Rank>=3?TEXT("Sunfire"):Rank==2?TEXT("Twilight"):TEXT("Tide");
    }
    inline void Medal(FUI& UI,int Rank,double X,double Y,double Scale=1.)
    {
        if(Rank<=0)return;
        const auto Color=Tone(Rank);
        UI.Disk(X,Y,18.4*Scale,Tint(Night,.96));
        UI.Arc(X,Y,17*Scale,Color,0.,1.,1.8*Scale);
        UI.Sign(Crown,X,Y,20.2*Scale,Color);
        if(Rank>=2)
        {
            const double At=.10+UI.T*.19;
            UI.Arc(X,Y,20*Scale,Color,At,At+.29,1.4*Scale);
            UI.Arc(X,Y,20*Scale,Color,At+.5,At+.79,1.4*Scale);
        }
        if(Rank>=3)
        {
            const double Pulse=1.+.14*sin(UI.T*3.);
            UI.Sign(Star,X+13*Scale,Y-12*Scale,12*Scale*Pulse,Paper);
            UI.Sign(Star,X-13*Scale,Y+12*Scale,8*Scale/Pulse,Paper);
        }
    }
}
