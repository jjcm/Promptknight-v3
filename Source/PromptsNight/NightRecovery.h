#pragma once

// Time is the authoritative match clock in seconds. A hitch can span
// several whole points. Never spend a saved fraction after taking a hit.
struct FNightRecharge
{
    static constexpr int Cap=25;
    static constexpr double Rest=12.,Every=1.;
    double Due=-1.;
    void Pause(){Due=-1.;}
    int Advance(int Shield,double Clock,bool Eligible,int Ceiling=Cap,double Delay=Rest)
    {
        if(!Eligible || Shield>=Ceiling){Pause();return Shield;}
        if(Due<0.)Due=Clock+Delay;
        while(Clock>=Due && Shield<Ceiling){++Shield;Due+=Every;}
        if(Shield>=Ceiling)Pause();
        return Shield;
    }
};
