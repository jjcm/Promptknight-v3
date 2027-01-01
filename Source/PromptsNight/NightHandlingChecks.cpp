#include "NightCombatCheck.h"
#if !UE_BUILD_SHIPPING
#include "NightBook.h"
#include "NightFighter.h"
#include "NightPilot.h"
#include "Performer.h"
#include "InputKeyEventArgs.h"
#include "Camera/CameraTypes.h"

namespace
{
using namespace NightRules;

bool CheckHandling()
{
    double WorstDelay=0.,WorstDrift=0.;
    int Cases=0;
    for(int Kind=0;Kind<Ammo;++Kind)for(int Model=0;Model<Variants;++Model)
    {
        const auto& Base=Gun(Kind,Model);
        for(int Rank=0;Rank<=MaxTier;++Rank)
        {
            const auto Stats=RankedGun(Kind,Rank,Model);
            const double Magnification=tan(Base.Lens*PI/360.)/tan(Stats.Lens*PI/360.);
            const double Gain=NightHandling::OpticGain(Base,Stats,Stats.Lens);
            if(FMath::Abs(Gain*Magnification-1.)>.00001 || NightHandling::OpticGain(Base,Stats,83.)!=1.)
                return false;
            for(int Hz:{24,30,48,60,90,120,144,240})
            {
                ++Cases;
                const float Dt=1.f/Hz;
                // Release partway, re-enter, then reverse from full zoom.
                float Zoom=0.f;
                for(int Step=0;Step<Hz;++Step)
                {
                    const bool Down=Step<Hz/12 || (Step>=Hz/8 && Step<Hz/2);
                    const float Before=NightHandling::AimFov(83.f,Stats.Lens,NightHandling::LensTime(Zoom,Kind==Sniper || Stats.Optic));
                    const float Shade=NightHandling::ScopeShade(Zoom);
                    Zoom=NightHandling::AdvanceZoom(Zoom,Down,Dt);
                    const float NextShade=NightHandling::ScopeShade(Zoom);
                    if(Down?NextShade<Shade:NextShade>Shade)return false;
                    if((Zoom==0.f && NextShade!=0.f) || (Zoom>=NightHandling::ScopeThreshold && NextShade!=1.f))return false;
                    const float Fov=NightHandling::AimFov(83.f,Stats.Lens,NightHandling::LensTime(Zoom,Kind==Sniper || Stats.Optic));
                    if(Down?Fov>Before+.0001f:Fov<Before-.0001f)return false;
                    if(Kind==Sniper && Zoom>NightHandling::ScopeThreshold &&
                        tan(Stats.Lens*PI/360.)/tan(Fov*PI/360.)<.95)return false;
                    if(Step==Hz/2-1 && Fov!=Stats.Lens)return false;
                }
                if(Zoom!=0.f)return false;
                // Instrument the firing clock in isolation with unlimited
                // ammunition and on-time presses, including after a pause.
                float Due=NightHandling::NextDeadline(16.f,10.f,Stats.Interval,Dt);
                if(Due!=16.f+Stats.Interval)return false;
                for(int I=1;I<=12;++I)
                {
                    const float T=16.f+FMath::CeilToInt((Due-16.f)*Hz)*Dt;
                    const double Error=T-(16.+I*double(Stats.Interval));
                    WorstDelay=FMath::Max(WorstDelay,Error/Dt);
                    if(Error<-.00005 || Error>Dt+.00005)return false;
                    Due=NightHandling::NextDeadline(T,Due,Stats.Interval,Dt);
                }
                // Keep Riptide's vertical kick across the Epic trigger upgrade.
                // Sample the actual rounded deadlines, including short frames.
                if(Kind==Shotgun && Model==2)
                {
                    FNightRecoil Pattern;
                    Due=0.f;
                    for(int I=0;I<Stats.Magazine;++I)
                    {
                        const float T=FMath::CeilToInt(Due*Hz)*Dt;
                        Pattern.Impulse(Kind,Model,Stats.Kick,T);
                        FNightRecoil Single;
                        Single.Impulse(Kind,Model,Stats.Kick,T);
                        if(!Pattern.Pending.Equals(Single.Pending,.00001))
                        {
                            UE_LOG(LogTemp,Error,TEXT("Riptide changed kick at tier %d, shot %d, %d Hz."),Rank,I+1,Hz);
                            return false;
                        }
                        Pattern.Advance(Dt,FVector2D::ZeroVector);
                        Due=NightHandling::NextDeadline(T,Due,Stats.Interval,Dt);
                    }
                }
                // Counter the first visible kick before peak or after peak.
                // Then hold still. Neither the hand nor the pitch stop can
                // leave a hidden spring which pulls the view off target.
                for(int Test=0;Test<4;++Test)
                {
                    FNightRecoil Spring;
                    Spring.Impulse(Kind,Model,Stats.Kick,0.f);
                    const double Start=Test==3?71.91:0.;
                    FRotator Aim(Start,0.,0.);
                    double Peak=0.;
                    for(int J=0;J<2*Hz;++J)
                    {
                        const bool Correct=Test==1?J==1:Test==2 && J==Hz/8;
                        Spring.Turn(Aim,Dt,{0.,Correct?-Aim.Pitch:0.},-82.,72.);
                        Peak=FMath::Max(Peak,Aim.Pitch);
                        if(Correct && !Spring.Offset.IsNearlyZero(.00001))return false;
                        if(Aim.Yaw!=0. || Aim.Pitch>72.)return false;
                        if((Test==1 && J>=1) || (Test==2 && J>=Hz/8))
                            WorstDrift=FMath::Max(WorstDrift,FMath::Abs(Aim.Pitch));
                    }
                    if(Test==0 && (Peak<.465*Stats.Kick || Peak>.515*Stats.Kick))return false;
                    if(FMath::Abs(Aim.Pitch-Start)>.00001 || WorstDrift>.00001)return false;
                }
                FNightRecoil Burst;
                Burst.Impulse(Kind,Model,Stats.Kick,0.f);
                const auto Residual=Burst.Advance(.13,FVector2D::ZeroVector);
                Burst.Impulse(Kind,Model,Stats.Kick,.13f);
                const auto Second=Residual+Burst.Advance(Dt,-Residual);
                if(Second.Y<=0.)return false;
            }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Handling %d clock, lens and kick checks at 24–240 Hz. Worst lateness %.4f frames, corrected drift %.8f degrees."),
        Cases,WorstDelay,WorstDrift);
    return true;
}

// Check both raw mouse axes on the actual player controller. Run once
// without the extra magnification, then again with the Legendary scope.
struct FScopeProbe
{
    double Travel[3]{},Roll=0.,LargestChange=0.;
    FRotator FreeAim;
    FRotator Start;
    bool Invert=false,Shake=false;
    float Sensitivity=1.f;

    bool Run(ANightPilot& Pilot,ANightFighter& Hero,int Frame,int Hz,TFunctionRef<void(const TCHAR*)> Capture)
    {
        const bool Long=Frame>=2*Hz;
        const int Step=Frame%(2*Hz);
        auto& Book=*Pilot.Book;
        auto& Slot=Hero.Gear[Sniper];
        auto Fail=[&](const TCHAR* Why)
        {
            UE_LOG(LogTemp,Error,TEXT("Scope input failed at %d. %s"),Frame,Why);
            FPlatformMisc::RequestExitWithStatus(false,21);
            return false;
        };
        if(!Frame)
        {
            *this=FScopeProbe{};
            Invert=Book.Invert;
            Shake=Book.Shake;
            Sensitivity=Book.Sensitivity;
            Slot.Equipped=true;
            Slot.Loaded=Gun(Sniper).Magazine;
            Pilot.SetGun(Sniper);
        }
        if(!Step)
        {
            Slot.Tier=Long?MaxTier:MaxTier-1;
            Book.Shake=!Long;
        }
        // Allow the .49 s swap and zoom transition to complete
        // before comparing fully seated scopes at the different tick rates.
        auto ShiftKey=[&](bool Down)
        {
            FInputKeyEventArgs Input{};
            Input.Key=Long?EKeys::RightShift:EKeys::LeftShift;
            Input.Event=Down?IE_Pressed:IE_Released;
            Input.AmountDepressed=Down?1.f:0.f;
            Pilot.InputKey(Input);
        };
        if(Step==3*Hz/4)
        {
            FreeAim=Hero.Sight();
            if(Long)Capture(TEXT("FreeScope"));
        }
        if(Step==9*Hz/10)
        {
            if(!Pilot.ScopeSway.Active || Hero.Sight().Equals(FreeAim,.001))return Fail(TEXT("missing sway"));
            // Compare against a half-second of breathing through the real
            // controller. At high refresh many individual steps are <.001°.
            if(!Long)
            {
                const auto Original=Hero.Sight();
                const auto Breath=Pilot.ScopeSway;
                double Worst=0.;
                for(int Rate:{30,60,120,240})
                {
                    Pilot.SetControlRotation(Original);
                    Pilot.ScopeSway={};
                    for(int I=0;I<Rate/2;++I)Pilot.FieldControls(1.f/Rate);
                    const auto Observed=(Hero.Sight()-Original).GetNormalized();
                    const double Error=FMath::Max(FMath::Abs(Observed.Pitch-.08*FMath::Sqrt(.5)),FMath::Abs(Observed.Yaw-.035));
                    Worst=FMath::Max(Worst,Error);
                    if(Error>.0011)
                    {
                        UE_LOG(LogTemp,Error,TEXT("Scope sway drift %.6f degrees at %d Hz"),Error,Rate);
                        return Fail(TEXT("sway lost between frames"));
                    }
                }
                Pilot.SetControlRotation(Original);
                Pilot.ScopeSway=Breath;
                UE_LOG(LogTemp,Display,TEXT("Scope sway passed 30–240 Hz. Largest error %.6f degrees."),Worst);
            }
            ShiftKey(true);
        }
        const int RestFrames=Hz+Hz/4;
        if(Step<RestFrames)return false;
        if(Hero.Gun!=Sniper || Hero.LocalZoom<.999f || FMath::Abs(Hero.CameraFov-Hero.WeaponStats().Lens)>.01f)
        {
            UE_LOG(LogTemp,Error,TEXT("Model %d zoom %.6f FOV %.6f expected %.6f"),
                Hero.Gun,Hero.LocalZoom,Hero.CameraFov,Hero.WeaponStats().Lens);
            return Fail(TEXT("scope did not settle"));
        }
        if(Pilot.ScopeSway.Steady<1.f || Hero.Sprinting)return Fail(TEXT("Shift did not steady sight"));
        const int Sample=Step-RestFrames;
        if(!Sample && Long)Capture(TEXT("FocusedScope"));
        if(Sample<=6)
        {
            const auto Look=Hero.Sight();
            if(Sample>0 && !(Sample%2) && !Look.Equals(Start,.0001))return Fail(TEXT("inverted return"));
            if(Sample<6)
            {
                const int Index=Sample/2;
                static constexpr float Gains[]={.15f,1.f,4.f};
                Book.Sensitivity=Gains[Index];
                Book.Invert=Sample%2!=0;
                if(!Book.Invert)Start=Look;
                else
                {
                    const auto Delta=(Look-Start).GetNormalized();
                    if(Delta.Yaw<=0. || FMath::Abs(Delta.Yaw-2.*Delta.Pitch)>.0001)return Fail(TEXT("axis ratio"));
                    const double Shift=tan(Delta.Yaw*PI/180.)/tan(Hero.CameraFov*PI/360.);
                    if(!Long)Travel[Index]=Shift;
                    else LargestChange=FMath::Max(LargestChange,FMath::Abs(Shift/Travel[Index]-1.));
                }
                FInputKeyEventArgs Axis{};
                Axis.Event=IE_Axis;
                Axis.Key=EKeys::MouseX;
                Axis.AmountDepressed=Book.Invert?-10.f:10.f;
                Pilot.InputKey(Axis);
                Axis.Key=EKeys::MouseY;
                Axis.AmountDepressed=5.f;
                Pilot.InputKey(Axis);
            }
            else
            {
                Book.Invert=Invert;
                Book.Sensitivity=Sensitivity;
                Hero.Trigger(true);
                Hero.Trigger(false);
                if(Slot.Loaded!=Gun(Sniper).Magazine-1-int(Long))return Fail(TEXT("shot count"));
            }
        }
        else
        {
            FMinimalViewInfo View;
            Hero.CalcCamera(0.f,View);
            if(!View.Rotation.Vector().Equals(Hero.Sight().Vector(),.000001))return Fail(TEXT("scope axis"));
            if(!View.Location.Equals(Hero.CameraPoint(Hero.Sight(),Hero.LocalZoom),.01))return Fail(TEXT("scope origin"));
            if(Long && View.Rotation.Roll!=0.)return Fail(TEXT("kick disabled"));
            Roll=FMath::Max(Roll,FMath::Abs(View.Rotation.Roll));
            if(Sample==9)Capture(Long?TEXT("LongScope"):TEXT("ScopeKick"));
        }
        if(Step==2*Hz-1)ShiftKey(false);
        if(!Long || Step<2*Hz-1)return false;
        Book.Shake=Shake;
        if(Roll<.01 || LargestChange>.002)return Fail(TEXT("shake or magnification response"));
        UE_LOG(LogTemp,Display,TEXT("Scope input passed. Sensitivity 0.15, 1, 4. Inverted return, kick on and off. Largest projected change %.5f%%."),
            LargestChange*100.);
        return true;
    }
};
}

// Reuse the temporary duel and its real camera. Only aim before each
// sequence. No traces, damage, recoil or hit feedback are injected here.
bool NightCombatCheck::Handling(ANightPilot& Pilot,ANightFighter& Hero,ANightFighter& Enemy,
    int Frame,int Scale,TFunctionRef<void(const TCHAR*)> Capture)
{
    const int Beat=Frame/Scale;
    if(Beat>=163)
    {
        if(!FParse::Param(FCommandLine::Get(),TEXT("NightScopeInput")))return true;
        static FScopeProbe Probe;
        return Probe.Run(Pilot,Hero,Frame-163*Scale,30*Scale,Capture);
    }
    auto Fail=[&](const TCHAR* Why)
    {
        UE_LOG(LogTemp,Error,TEXT("Handling failed at %d. %s"),Frame,Why);
        FPlatformMisc::RequestExitWithStatus(false,21);
        return false;
    };
    auto Key=[&](FKey Button,bool Down)
    {
        FInputKeyEventArgs Args{};
        Args.Key=Button;
        Args.Event=Down?IE_Pressed:IE_Released;
        Args.AmountDepressed=Down?1.f:0.f;
        Pilot.InputKey(Args);
    };
    static float First=0.f;
    static double PeakRoll=0.;
    if(Frame==0)
    {
        if(!Pilot.Book->Temporary || !Pilot.Playing() || !CheckHandling())return Fail(TEXT("clock, lens or recoil"));
        Hero.Gun=Pistol;
        auto& Sidearm=Hero.Gear[Pistol];
        Sidearm.Equipped=true;
        Sidearm.Loaded=Gun(Pistol).Magazine;
        Hero.Gear[Rifle].Tier=2;
        PeakRoll=0.;
        Key(EKeys::RightMouseButton,true);
    }
    if(Beat<23 || (Beat>=77 && Beat<88) || (Beat>=108 && Beat<118))
    {
        const double Rise=32.*FMath::SmoothStep(108.,117.,double(Frame)/Scale);
        const FVector Target=Enemy.Body->CenterMass()+FVector(0.,0.,Rise);
        FRotator Aim=Hero.Sight();
        for(int Step=0;Step<4;++Step)Aim=(Target-Hero.CameraPoint(Aim,Hero.LocalZoom)).Rotation();
        Pilot.SetControlRotation(Aim);
    }
    if(Beat>23 && Beat<54)
    {
        FMinimalViewInfo View;
        Hero.CalcCamera(0.f,View);
        PeakRoll=FMath::Max(PeakRoll,FMath::Abs(View.Rotation.Roll));
        if(!View.Rotation.Vector().Equals(Hero.Sight().Vector(),.000001))return Fail(TEXT("camera deflected from aim"));
    }
    if(Hero.Takedowns && Hero.Holding)Key(EKeys::LeftMouseButton,false);
    if(Frame%Scale)return false;
    switch(Beat)
    {
    case 16:Capture(TEXT("Sight"));break;
    case 23:
        First=Pilot.Time();
        Key(EKeys::LeftMouseButton,true);
        if(Hero.Performance.Shots!=1 || Enemy.Wound.Blocked)return Fail(TEXT("first shot or flight"));
        break;
    case 24:Key(EKeys::LeftMouseButton,false);break;
    case 25:Capture(TEXT("FirstHit"));break;
    case 28:
        Key(EKeys::LeftMouseButton,true);
        if(Hero.Performance.Shots!=1)return Fail(TEXT("second shot fired early"));
        break;
    case 31:
        if(Hero.Performance.Shots!=2 || Pilot.ShotTime-First<Gun(Pistol).Interval-.0001f ||
           Pilot.ShotTime-First>Gun(Pistol).Interval+1.f/(30*Scale)+.0001f)
            return Fail(TEXT("held early second press"));
        UE_LOG(LogTemp,Display,TEXT("Handling Saltpop at %d Hz. Pressed at 167 ms, fired at %.2f ms."),
            30*Scale,1000.f*(Pilot.ShotTime-First));
        Capture(TEXT("SecondHit"));
        break;
    case 40:
        Key(EKeys::LeftMouseButton,false);
        if(Hero.Performance.Shots!=2)return Fail(TEXT("semi-auto repeated"));
        break;
    case 42:Key(EKeys::LeftMouseButton,true);break;
    case 43:Key(EKeys::LeftMouseButton,false);break;
    case 47:Key(EKeys::LeftMouseButton,true);break;
    case 48:Key(EKeys::LeftMouseButton,false);break;
    case 56:
        if(Hero.Performance.Shots!=3 || Hero.Gear[Pistol].Loaded!=Gun(Pistol).Magazine-3)
            return Fail(TEXT("released press fired"));
        if(Pilot.Book->Shake && PeakRoll<.01)return Fail(TEXT("missing kick"));
        Pilot.SetGun(Rifle);
        break;
    case 84:Capture(TEXT("Prism"));break;
    case 88:Key(EKeys::LeftMouseButton,true);break;
    case 90:Capture(TEXT("ShieldBreak"));break;
    case 96:Capture(TEXT("BurstHit"));break;
    case 98:Key(EKeys::LeftMouseButton,false);break;
    case 110:
        if(Hero.Performance.Shots!=6 || !Enemy.Wound.Breaks || !Enemy.Wound.Lost)
            return Fail(TEXT("three-shot burst or shield transition"));
        Capture(TEXT("Settled"));
        break;
    case 118:Key(EKeys::LeftMouseButton,true);break;
    case 126:Capture(TEXT("Finish"));break;
    case 133:Key(EKeys::LeftMouseButton,false);break;
    case 153:
        if(Enemy.Alive() || Hero.Takedowns!=1 || Hero.Performance.Damage!=175 || Enemy.Wound.Breaks!=1 ||
            Enemy.Wound.Lost!=100 || Hero.Gear[Rifle].Loaded!=12-(Hero.Performance.Shots-3))
            return Fail(TEXT("finish, damage or ammunition"));
        Capture(TEXT("After"));
        UE_LOG(LogTemp,Display,TEXT("Handling duel passed. %d shots, %d hits, %d damage. Peak camera roll %.4f degrees."),
            Hero.Performance.Shots,Hero.Performance.Hits,Hero.Performance.Damage,PeakRoll);
        break;
    }
    return false;
}
#endif
