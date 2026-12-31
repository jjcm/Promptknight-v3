#pragma once

#include <algorithm>
#include <cmath>

// The drive controls do not affect the engine model's authority or clutch.
// This local mix follows the same rendered wheel speed on every seat. It is
// deliberately independent of an audio device for offline listening tests.
struct FNightDriveSound
{
    enum ELayer { Idle, Working, Gravel, Asphalt, Skid, Turbo, Count };
    struct FFrame
    {
        float Dt,Speed,Grip,Slip,Steer,Pulse,Doppler;
        bool Running,Gas,Brake,Air,Boost;
    };

    float Level[Count]{},Pitch[Count]{};
    float Motor=.78f,Power=0.f,Whine=0.f,ShiftTime=0.f,KnockIn=0.f;
    int Gear=0,Profile=-1;
    bool Shifting=false,Vent=false,Spooling=false;

    // Separate from the gearbox, so a stationary car can still signal.
    // A single looping voice per car also bounds the mix during rapid taps.
    float HornLevel=0.f,HornPitch=1.f;
    void SoundHorn(float Dt,bool Pressed,float Doppler)
    {
        static constexpr float Tubes[]={1.19f,1.13f,1.f,1.05f,.86f,.79f};
        HornPitch=Tubes[std::clamp(Profile,0,5)]*Doppler;
        const float Target=Pressed?.55f:0.f;
        HornLevel=Target+(HornLevel-Target)*std::exp(-Dt*(Pressed?105.f:34.f));
        if(HornLevel<.001f)HornLevel=0.f;
    }

    void Step(const FFrame& Frame)
    {
        using std::clamp;
        auto Ease=[](float Lo,float Hi,float At)
        {
            const float X=std::clamp((At-Lo)/(Hi-Lo),0.f,1.f);
            return X*X*(3.f-2.f*X);
        };
        const auto Slew=[&](float A,float B,float Rate)
        {
            return B+(A-B)*std::exp(-Rate*Frame.Dt);
        };
        // Never chatter at the boundary between two gears. Skip shifts in
        // mid-air and let the unloaded RPM lift until the wheels touch down.
        static constexpr float Ends[]={930.f,1760.f,2520.f,3280.f,4210.f};
        const float Speed=std::abs(Frame.Speed);
        const int Last=Gear;
        if(!Frame.Running)Gear=0;
        else if(!Frame.Air)
        {
            while(Gear<4 && Speed>Ends[Gear])++Gear;
            while(Gear>0 && Speed<Ends[Gear-1]*.83f)--Gear;
        }
        Shifting=Frame.Running && Last!=Gear && ShiftTime<=0.f && Level[Working]>.08f;
        ShiftTime=Shifting?.18f:std::max(0.f,ShiftTime-Frame.Dt);
        const float Lift=Shifting?1.f:Ease(.01f,.145f,ShiftTime);
        const float Rev=clamp(Speed/Ends[Gear],0.f,1.f);
        const float Grip=Ease(.04f,.96f,Frame.Grip);
        const float Rush=clamp(Speed/3050.f,0.f,1.27f);
        const float Target=Frame.Running && Frame.Gas && !Frame.Brake?1.f:0.f;
        Power=Slew(Power,Target,Target>Power?13.f:8.f);
        Whine=Slew(Whine,Frame.Boost && Frame.Running?1.f:0.f,Frame.Boost?9.f:16.f);
        Vent=Spooling && !Frame.Boost && Frame.Running && Whine>.18f;
        Spooling=Frame.Boost && Frame.Running;
        const float Free=Frame.Air?.44f*Power:0.f;
        Motor=Slew(Motor,clamp(.76f+Rev*1.71f+.23f*Power+Free+.255f*Whine-.162f*Lift,.73f,3.1f),13.f);
        const float Load=Ease(.95f,1.85f,Motor);
        const float GasLevel=(.33f+.069f*Power+.048f*Whine)*(1.f-.24f*Lift);
        const float Bend=Ease(1.5f,10.f,std::abs(Frame.Slip));
        const float Scrub=Frame.Brake?1.f:std::max(Bend,
            std::abs(Frame.Steer)*Ease(.53f,.94f,Rush)*.65f);
        const float Roll=Frame.Air?0.f:clamp(Rush*1.32f,0.f,1.f);
        const float TargetGain[]={
            GasLevel*(1.f-Load), GasLevel*Load, .218f*Roll*std::sqrt(1.f-Grip)*(.86f+.81f*Scrub),
            .192f*Roll*std::sqrt(Grip), .272f*Roll*Scrub*Grip, .29f*Whine};
        // The two engine beds are exactly an octave apart. Pitch matching
        // through the fade prevents the old two-revs-at-once sound.
        // The sport triple has a shorter final drive. The long-gear GT and
        // pickup stay in a lower register. Preserve the octave in both beds.
        static constexpr float Ratios[]={1.f,1.115f,1.f,.91f,.97f,.867f};
        const float Note=Motor*Ratios[clamp(Profile,0,5)];
        const float Tone[]={Note,Note*.5f,.59f+.62f*Rush+.12f*Ease(0.f,.26f,Frame.Grip),.76f+.54f*Rush,
                            .67f+.37f*Rush+.08f*Scrub,.71f+.34f*Rush+.32f*Whine};
        for(int I=0;I<Count;++I)
        {
            const float Aim=Frame.Running?TargetGain[I]*(1.f-.31f*Frame.Pulse):0.f;
            Level[I]=Slew(Level[I],Aim,Frame.Running?23.f:13.f);
            if(Level[I]<.0003f)Level[I]=0.f;
            Pitch[I]=clamp(Tone[I]*Frame.Doppler,.38f,2.f);
        }
    }
};
