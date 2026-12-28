// Generated from the Janus WheelCursor and Wheel rules for the Through protocol.
// Standalone C++17. Keep Tools/Network/test_wheel.cpp in sync with this file.
#pragma once

#include <cmath>
#include <cstdint>

namespace NightWheelPolicy
{
    inline constexpr bool Repeat(bool WasDown, bool Down, bool Guest, bool Enabled)
    {
        return !WasDown && Down && Guest && Enabled;
    }
}

// Record control changes on the local physics timeline, including boost.
// Commands and heartbeats still use the game's original clock and held time.
struct FNightWheelHistory
{
    void Reset()
    {
        Ticket=0;
        First=Count=0;
    }

    void Record(std::uint16_t Seat,std::uint8_t Buttons,double Now)
    {
        if(!Seat || !std::isfinite(Now) || Now<0.){Reset();return;}
        if(Seat!=Ticket || (Count && Now<At(Count-1).Start))Reset();
        if(Count && At(Count-1).Keys==Buttons)return;
        if(Count==Capacity)
        {
            First=(First+1)%Capacity;
            --Count;
        }
        Ticket=Seat;
        Buffer[(First+Count)%Capacity]={Now,Buttons};
        ++Count;
    }

    // The caller decodes Through using signed modular milliseconds. Check the
    // entire interval before stepping so a fallback cannot apply a span twice.
    template<class F>
    bool Replay(std::uint16_t Seat,int AgeMs,double Now,F Step) const
    {
        if(!Count || Seat!=Ticket)return false;
        if(!std::isfinite(Now) || Now<0. || (Count && Now<At(Count-1).Start))return false;
        if(AgeMs<0 || AgeMs>HorizonMs)return false;
        const double Cursor=Now-.001*AgeMs;
        if(Cursor<At(0).Start)return false;
        int I=Count-1;
        while(I && At(I).Start>Cursor)--I;
        for(;I<Count;++I)
        {
            const auto& Input=At(I);
            const double Begin=Input.Start>Cursor?Input.Start:Cursor;
            const double End=I+1<Count?At(I+1).Start:Now;
            if(End>Begin+1.e-6)Step(Input.Keys,float(End-Begin));
        }
        return true;
    }

private:
    static constexpr int Capacity=32,HorizonMs=300;
    struct FInput { double Start; std::uint8_t Keys; };
    FInput Buffer[Capacity]{};
    std::uint16_t Ticket=0;
    int First=0,Count=0;
    const FInput& At(int I) const {return Buffer[(First+I)%Capacity];}
};
