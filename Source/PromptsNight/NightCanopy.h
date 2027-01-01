#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Pure sample clock. Only newly scheduled notes read the biome, so crossing
// a border never retunes a note already ringing. Independent of world RNG.
namespace NightCanopy
{
constexpr int Rate=24000;
inline bool Accompany(bool Playing,bool Radio,float Music)
{
    return Playing && !Radio && Music>.001f;
}
constexpr double Turn=6.283185307179586;
struct FScene
{
    float Region[8]{};
    float Surf=0,Light=1,Speed=0,Threat=0,Heat=0,Breeze=0;
};
struct FDraw
{
    uint32_t State=1;
    float Next()
    {
        State=1664525u*State+1013904223u;
        return float(State>>8)*(1.f/16777216.f);
    }
};
inline int16_t Sample(float X)
{
    return int16_t(std::clamp(X,-1.f,1.f)*32766.f);
}
struct FNote
{
    double X=0,Y=0,C=1,S=0;
    float Level=0,Decay=0,Gain=0,Rise=0,Colour=0;
    void Start(int Key,float Amp,float Length,float Edge,bool Pad)
    {
        const double Phase=Turn*440.*std::exp2((Key-69)/12.)/Rate;
        X=1.;Y=0.;C=std::cos(Phase);S=std::sin(Phase);
        Gain=0;Level=Amp;Colour=Edge;
        Rise=1.f/(Rate*(Pad?.31f:.023f));
        Decay=std::exp(-1.f/(Rate*Length));
    }
    float Read()
    {
        if(Level<.000025f)return 0;
        const double A=X;
        X=A*C-Y*S;Y=A*S+Y*C;
        Gain=std::min(1.f,Gain+Rise);
        Level*=Decay;
        // Fundamental, a little wood in the attack, soft second harmonic.
        return Gain*Level*float(Y*(1.+Colour*X));
    }
};
struct FScore
{
    FDraw Draw;
    FNote Voices[12];
    int Slot=0,Step=0,Degree=2,Region=0,Rest=0;
    double Until=0.;
    float Speed=0,Threat=0,Heat=0;
    void Strike(int Key,float Gain,float Ring,bool Pad=false)
    {
        Voices[Slot].Start(Key,Gain,Ring,Pad?.15f:.34f+.19f*Speed,Pad);
        Slot=(Slot+1)%12;
    }
    void Pulse(const FScene& Scene)
    {
        // Pick one neighbouring palette for each two-bar phrase.
        const int Beat=Step%16;
        if(!Beat)
        {
            float Weight=0;
            for(float Share:Scene.Region)Weight+=Share*Share;
            float Pick=Draw.Next()*Weight;
            for(int I=0;I<8;++I)
            {
                Pick-=Scene.Region[I]*Scene.Region[I];
                if(Pick<=0.f){Region=I;break;}
            }
            Degree=int(Draw.Next()*4);
            Rest=Step && Draw.Next()<.27f?8:0;
        }
        // Related pentatonic collections, with colder open fifths above
        // the snowline and a low minor register among the reeds.
        constexpr int Roots[]={50,57,55,50,52,55,50,45};
        constexpr int Scale[][5]={{0,2,4,7,9},{0,2,5,7,10},{0,3,5,7,10}};
        const int Root=Roots[Region];
        const auto& Steps=Scale[Region==7?2:Region==1 || Region==4?1:0];
        const float Urgency=std::max(Threat,Heat);
        if(Beat%8==0 && !Rest)
        {
            const int Bass=Root-12+(Beat && Draw.Next()<.4f?7:0);
            Strike(Bass,.118f,1.52f,true);
            Strike(Bass+7,.073f,1.94f,true);
        }
        const float Chance=(Beat%2==0?.58f:.07f)+.32f*Speed-.21f*Urgency;
        if(!Rest && (Beat==0 || Draw.Next()<Chance))
        {
            const int Moves[]={-2,-1,-1,1,1,2,3};
            Degree=std::clamp(Degree+Moves[int(Draw.Next()*7)],0,7);
            if(Beat==14)Degree=Draw.Next()<.5f?0:3;
            const int Key=Root+12+Steps[Degree%5]+12*(Degree/5);
            Strike(Key,.106f+.032f*Draw.Next(),.84f-.39f*Speed-.26f*Heat);
        }
        if(Urgency>.09f && Beat%(Heat>.53f?1:2)==0)
            Strike(Root-12+(Beat%4==2?7:0),.146f*Urgency,.145f);
        if(Rest)--Rest;
        Step=(Step+1)%65536;
        Until+=Rate*(.477-.132*Speed-.063*Urgency);
    }
    void Fill(const FScene& Scene,int16_t* Out,int Count)
    {
        for(int I=0;I<Count;++I)
        {
            Speed+=(Scene.Speed-Speed)*.000051f;
            Threat+=(Scene.Threat-Threat)*.000076f;
            Heat+=(Scene.Heat-Heat)*.000113f;
            if(--Until<=0.)Pulse(Scene);
            float Mix=0;
            for(auto& Note:Voices)Mix+=Note.Read();
            Out[I]=Sample(Mix*(1.f-.56f*Heat));
        }
    }
};

// Sparse paired calls and filtered noise sit over the existing surf and vale
// recordings. No sample assets, timers or world actors per bird.
struct FCalls
{
    FDraw Draw;
    int Wait=Rate*2,Age=0,Kind=0;
    int Cooldown[3]{};
    double Phase=0,Clock=0;
    float Base=0,Level=0,Low=0,High=0,Swell=0,Rustle=0;
    void Begin(const FScene& S)
    {
        const float Shore=Cooldown[0]?0.f:S.Surf;
        const float Peak=Cooldown[1]?0.f:S.Region[1];
        const float Field=Cooldown[2]?0.f:S.Region[5]+.65f*S.Region[2]+.53f*S.Region[7];
        const float Odds=Shore+Peak+Field;
        const float Pick=Draw.Next()*Odds;
        Kind=Pick<Shore?0:Pick<Shore+Peak?1:2;
        Age=0;
        Wait=int((3.5f+2.2f*Draw.Next())*Rate);
        if(Odds<.13f){Wait=Rate*2;Kind=-1;return;}
        Cooldown[Kind]=int((Kind==1?27.f+32.f*Draw.Next():Kind==0?9.f+17.f*Draw.Next():4.f+12.f*Draw.Next())*Rate);
        Base=(.91f+.18f*Draw.Next())*(Kind==0?930.f:Kind==1?1710.f:3360.f);
    }
    void Fill(const FScene& S,int16_t* Out,int Count)
    {
        const float Field=S.Region[5]+.65f*S.Region[2]+.53f*S.Region[7];
        for(int I=0;I<Count;++I)
        {
            for(int& Delay:Cooldown)if(Delay>0)--Delay;
            if(--Wait<=0)Begin(S);
            const float T=float(Age++)/Rate;
            const float White=Draw.Next()*2.f-1.f;
            Low+=.037f*(White-Low);
            High+=.44f*(White-High);
            Clock+=1./Rate;
            const double Roll=std::sin(Clock*.883+.6*std::sin(Clock*.365));
            const float Surf=S.Surf*float(.37+.31*Roll);
            const float Fronds=Field*(.3f+.7f*S.Breeze)*float(.55+.38*std::sin(Clock*1.53+1.6*Roll));
            Swell+=(Surf-Swell)*.0003f;
            Rustle+=(Fronds-Rustle)*.00035f;
            float Mix=Swell*(.43f*Low+.062f*High)+Rustle*(.106f*(High-Low)+.019f*White);
            if(Kind>=0 && Base>0.f && T<2.2f)
            {
                const float Strength=Kind==0?S.Surf:Kind==1?S.Region[1]:Field;
                Level+=(Strength*(.28f+.72f*S.Light)-Level)*.00093f;
                float Pitch=1,Envelope=0;
                if(Kind==0)
                {
                    // A gull's rising yelp and shorter falling answer.
                    const float U=T<.82f?T/.70f:(T-.82f)/.49f;
                    if(U<1.f)
                    {
                        Envelope=std::sin(3.141593f*U)*(T<.82f?.16f:.105f);
                        Pitch=.84f+.43f*std::sin(4.1f*U)+.025f*std::sin(42.f*T);
                    }
                }
                else if(Kind==1)
                {
                    const float U=T/1.83f;
                    if(U<1.f)
                    {
                        Envelope=.116f*std::sin(3.141593f*U)*(.86f+.14f*std::sin(26.f*T));
                        Pitch=1.11f-.49f*U+.14f*std::sin(5.f*U)+.017f*std::sin(52.f*T);
                    }
                }
                else if(T<.99f)
                {
                    const float U=std::fmod(T,.2475f)/.2475f;
                    if(U<.54f)Envelope=.053f*std::sin(5.81776f*U);
                    Pitch=.82f+.42f*U+.11f*std::sin(12.f*T);
                }
                Phase+=Turn*Base*Pitch/Rate;
                if(Phase>Turn)Phase-=Turn;
                Mix+=Level*Envelope*float(std::sin(Phase)+.26*std::sin(2.*Phase)+.076*White);
            }
            Out[I]=Sample(Mix);
        }
    }
};
}
