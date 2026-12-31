// Offline test of the production throttle and mix state. No Unreal runtime needed.
// clang++ -std=c++17 -O2 Tools/Sound/drive_check.cpp -o Saved/drive_check
#include "../../Source/PromptsNight/NightSoundDrive.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using Mix=FNightDriveSound;
static Mix::FFrame Sample(float T,int Hz)
{
    // 1.5 s in the gravel, gain asphalt, launch, brake, then coast.
    const float Speed=T<1.f?0.f:T<3.95f?(T-1.f)*1310.f:
        T<4.57f?3864.5f:std::max(0.f,3864.5f-(T-4.57f)*2390.f);
    const auto Window=[&](float From,float To){return T>=From && T<To;};
    const bool Scrub=Window(4.55f,5.6f);
    const float Grip=T<2.45f?0.f:T<2.84f?.26f:1.f;
    return {1.f/Hz,Speed,Grip,Scrub?14.f:0.f,Scrub?.92f:0.f,
            Window(3.f,3.4f)?.87f:0.f,1.f,T<6.25f,Window(.91f,4.43f),Scrub,Window(3.21f,3.96f),Window(1.23f,4.43f)};
}

static void Check(int Hz,bool Write,int Profile)
{
    Mix Desk;
    Desk.Profile=Profile;
    int Vents=0,Shifts=0;
    float Last=0.f,Peak=0.f;
    for(int I=0;I<8*Hz;++I)
    {
        const float T=float(I)/Hz;
        Desk.Step(Sample(T,Hz));
        Vents+=Desk.Vent;
        Shifts+=Desk.Shifting;
        if(Write)
        {
            std::printf("%d,%.8f,%d,%d,%d",Profile,T,Desk.Gear,int(Desk.Shifting),int(Desk.Vent));
            for(int C=0;C<Mix::Count;++C)std::printf(",%.6f,%.6f",Desk.Level[C],Desk.Pitch[C]);
            std::puts("");
        }
        for(int C=0;C<Mix::Count;++C)
        {
            assert(Desk.Pitch[C]>=.38f && Desk.Pitch[C]<=2.f);
            assert(Desk.Level[C]>=0.f && Desk.Level[C]<.53f);
        }
        if(T>.5f && T<.85f)assert(Desk.Level[Mix::Idle]>.28f && Desk.Level[Mix::Working]==0.f);
        if(T>1.9f && T<2.36f)assert(Desk.Level[Mix::Gravel]>.08f && Desk.Level[Mix::Asphalt]==0.f);
        if(T>2.67f && T<2.82f)assert(Desk.Level[Mix::Gravel]>.14f && Desk.Level[Mix::Asphalt]>.035f);
        if(T>3.04f && T<3.15f)assert(Desk.Level[Mix::Asphalt]>.08f && Desk.Level[Mix::Gravel]<.01f);
        if(T>3.61f && T<3.93f)assert(Desk.Level[Mix::Asphalt]<.001f && Desk.Level[Mix::Skid]==0.f);
        if(T>4.86f && T<5.21f)assert(Desk.Level[Mix::Skid]>.12f);
        if(T>1.92f && T<4.43f)assert(Desk.Level[Mix::Turbo]>.201f);
        if(T>7.1f)for(float V:Desk.Level)assert(V==0.f);
        if(T>0.)assert(std::abs(Last-Desk.Motor)<.61f);
        Last=Desk.Motor;
        Peak=std::max(Desk.Motor,Peak);
    }
    assert(Vents==1 && Shifts>=5 && Shifts<=9 && Peak>2.63f);
    // Short taps are audibly distinct even at low frame rates. Held horns
    // do not accumulate new voices or continue after releasing the wheel.
    Desk.SoundHorn(1.f/Hz,true,1.f);
    assert(Desk.HornLevel>.26f && Desk.HornLevel<=.55f);
    for(int I=0;I<Hz;++I)Desk.SoundHorn(1.f/Hz,true,1.f);
    assert(Desk.HornLevel>.54f && Desk.HornLevel<=.55f);
    const float Note=Desk.HornPitch;
    if(Profile<2)assert(Note>1.1f);
    if(Profile>=4)assert(Note<.9f);
    for(int I=0;I<Hz/4;++I)Desk.SoundHorn(1.f/Hz,false,.94f);
    assert(Desk.HornLevel==0.f && Desk.HornPitch<Note);
    // Check that the transmission sticks above and below a changeover.
    for(int I=0;I<2*Hz;++I)
    {
        auto Frame=Sample(1.f,Hz);
        Frame.Speed=930.f+(I%2?4.f:-4.f);
        Desk.Step(Frame);
        if(I>1)assert(Desk.Gear==1);
    }
    if(Profile==5)std::fprintf(stderr,"%3d Hz  6 profiles  %d shifts  %d vent  %.2f peak motor ratio\n",Hz,Shifts,Vents,Peak);
}
int main(int argc,char** argv)
{
    const bool Write=argc>1 && std::strcmp(argv[1],"--csv")==0;
    for(int Hz:{24,30,60,120,144})for(int I=0;I<6;++I)Check(Hz,Write && Hz==120,I);
}
