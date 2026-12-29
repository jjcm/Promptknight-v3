#pragma once
#include "NightAnimator.h"

// Lab presets use the production driver. The model and the demonstration
// props share this clock, including when the viewer scrubs backwards.
namespace NightTravelLab
{
    enum ETask : int
    {
        None=-1, Slide=FNightDrive::MalletPractice+FNightDrive::MalletTargets,
        Hammer, Step, Wall, High, Buggy, Recovery
    };
    inline bool Has(int Kind){return Kind>=Slide && Kind<=Recovery;}
    inline bool Pull(int Kind){return Kind>=Step && Kind<=High;}
    inline float Height(int Kind){return Kind==Step?102.f:Kind==High?230.f:162.f;}
    inline constexpr float DownAt=1.f, CrawlAt=3.f, AidAt=4.6f;
    float RevivedAt();
    inline float Duration(int Kind){return Kind==Recovery?RevivedAt()+1.4f:Kind==Buggy?6.f:Has(Kind)?2.4f:12.f;}
    inline float CatchTime(){return .65f;}
    inline float Launch(int Kind){return Kind==Step?29.f:Kind==High?99.f:73.f;}
    inline float Deck(int Kind){return Height(Kind)+Launch(Kind);}
    inline float SlideStart(){return .45f;}
    inline float PullTime(int Kind){return .37f+.00147f*Height(Kind)+.00062f*92.4f;}
    int Kind(FName Name);
    const TCHAR* Key(int Task);
    const TCHAR* Label(int Task);
    struct FScene
    {
        FVector Feet=FVector::ZeroVector;
        double WheelRoll=0.;
        FNightDrive Pose;
    };
    float Mark(int Task,int Beat);
    const TCHAR* Event(int Task,int Beat);
    FScene At(int Kind,float Seconds,int Gun);
}
