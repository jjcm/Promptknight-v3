#pragma once

#include "CoreMinimal.h"
#include "NightRules.h"

namespace NightHandling
{
    constexpr float PressWindow=.075f;
    constexpr float ScopeThreshold=.85f;
    // Keep the full shoulder clearance solution while the rig is visible.
    // Start moving through it only once the local wearer is hidden.
    constexpr float HideAt=.32f;
    inline double Align(float Progress)
    {
        return FMath::SmoothStep(double(HideAt),.80,double(Progress));
    }

    // Travel first, then finish the optical zoom while already on axis.
    inline float LensTime(float Progress,bool Glass)
    {
        return Glass?Progress*FMath::Lerp(.26f,1.f,FMath::SmoothStep(.46f,.86f,Progress)):Progress;
    }

    inline float ScopeShade(float Progress)
    {
        return FMath::SmoothStep(.10f,.70f,Progress);
    }

    inline float AdvanceZoom(float Progress,bool Aiming,float Dt)
    {
        // Reversing aim retraces the same 140 ms path from the current frame.
        return FMath::FInterpConstantTo(Progress,Aiming?1.f:0.f,Dt,1.f/.14f);
    }

    inline float AimFov(float Wide,float Lens,float Progress)
    {
        if(Progress<=0.f)return Wide;
        if(Progress>=1.f)return Lens;
        // Ease optical magnification, not degrees. A second camera filter
        // would leave a wide view behind the scope crosshair.
        const double T=Progress;
        const double Ease=T*T*T*(10.+T*(6.*T-15.));
        const double Scale=FMath::Lerp(1./FMath::Tan(Wide*PI/360.),1./FMath::Tan(Lens*PI/360.),Ease);
        return float(FMath::Atan(1./Scale)*360./PI);
    }

    inline float NextDeadline(float Now,float Due,float Interval,float Dt)
    {
        // A shot due between ticks keeps the fractional frame. Never bank
        // the time a gun spent idle, or catch up a volley after a hitch.
        const float Late=Now-Due;
        const float Limit=FMath::Min3(Dt+.00015f,.05f,Interval*.75f);
        return (Due>0.f && Late>=0.f && Late<=Limit?Due:Now)+Interval;
    }

    inline double OpticGain(const FNightGun& Base,const FNightGun& Equipped,double Fov)
    {
        // Keep the same screen travel per mouse count when a part adds
        // magnification. Follow the actual lens through the zoom transition.
        if(!Equipped.Optic || Fov>=Base.Lens || Fov<=1.)return 1.;
        return FMath::Tan(FMath::Max(double(Equipped.Lens),Fov)*PI/360.)/
               FMath::Tan(Base.Lens*PI/360.);
    }
}

// Capsule aim stays authoritative. This is the displacement of the local
// controls from the player's intended aim, in degrees (yaw, pitch).
struct FNightRecoil
{
    FVector2D Offset=FVector2D::ZeroVector,Velocity=FVector2D::ZeroVector;
    FVector2D Pending=FVector2D::ZeroVector;
    float Last=-10.f;
    int Cycle=0,Model=-1;
    double Frequency=19.;

    void Impulse(int Gun,int Variant,float Power,float Time)
    {
        const int Next=Gun*NightRules::Variants+Variant;
        // Riptide's Epic trigger crosses the burst timeout. Keep each blast
        // vertical at every tier without clearing the spring's recovery.
        const bool Riptide=Gun==NightRules::Shotgun && Variant==2;
        if(Riptide || Model!=Next || Time<Last || Time-Last>.36f || !NightRules::Gun(Gun,Variant).Repeating)Cycle=0;
        Model=Next;
        Last=Time;
        // Frequency sets time to peak (1/w), independently of amplitude.
        // Faster actions settle sooner, heavier loads keep their longer shove.
        static constexpr double Response[NightRules::Ammo][NightRules::Variants]={
            {24.,20.,23.},{25.,26.,23.},{23.,21.,22.},{18.,17.,20.},{17.,16.,19.}
        };
        Frequency=Response[FMath::Clamp(Gun,0,NightRules::Ammo-1)][FMath::Clamp(Variant,0,NightRules::Variants-1)];
        // The opening shot is vertical. Sustained fire walks to one side
        // and back on a repeatable path. An impulse of e*w peaks at one degree.
        static constexpr double Walk[]={0.,.16,.24,.32,.09,-.14,-.31,-.25,-.11,.07};
        const double Side=Walk[Cycle%UE_ARRAY_COUNT(Walk)]*(Variant==1?-1.:1.);
        const double Arc=FMath::Min(Cycle,4)*.029+.51;
        Pending+=FVector2D(Side*.76,Arc)*Power*2.718281828*Frequency;
        Cycle=(Cycle+1)%UE_ARRAY_COUNT(Walk);
    }
    void Absorb(int Axis,double Correction)
    {
        double& X=Offset[Axis];
        if(X*Correction>=0.)return;
        // Remove the same fraction of position and speed, even before the
        // peak. Catching a rising kick must not make the sight spring back up.
        const double Left=FMath::Max(0.,1.-FMath::Abs(Correction/X));
        X*=Left;
        Velocity[Axis]*=Left;
    }
    FVector2D Advance(double Dt,FVector2D Hand)
    {
        // Only return the uncorrected part of a kick. Don't fight a player
        // pulling down on the mouse. Integrate a critically damped spring
        // exactly, including frames longer than the time to peak.
        Absorb(0,Hand.X);
        Absorb(1,Hand.Y);
        // Correct only motion already seen. A counter to the last shot
        // cannot erase a fresh impulse delivered on this same frame.
        Velocity+=Pending;
        Pending=FVector2D::ZeroVector;
        const double Fade=FMath::Exp(-Frequency*Dt);
        const FVector2D Old=Offset;
        const FVector2D Slope=Velocity+Offset*Frequency;
        Offset=(Offset+Slope*Dt)*Fade;
        Velocity=(Velocity-Slope*(Dt*Frequency))*Fade;
        if(Offset.IsNearlyZero(.00002) && Velocity.IsNearlyZero(.0004))
            Offset=Velocity=FVector2D::ZeroVector;
        return Hand+Offset-Old;
    }
    void Turn(FRotator& Look,double Dt,FVector2D Hand,double Low,double High)
    {
        const FVector2D Motion=Advance(Dt,Hand);
        Look.Yaw+=Motion.X;
        const double Wanted=FRotator::NormalizeAxis(Look.Pitch)+Motion.Y;
        Look.Pitch=FMath::Clamp(Wanted,Low,High);
        // At a pitch limit only the part of a kick that actually moved the
        // aim can return. Otherwise every shot ratchets the view down.
        Absorb(1,Look.Pitch-Wanted);
    }
};

// Move the actual aim, so the camera, reticle and outgoing movement samples
// agree. Slow the phase to a stop under Shift, keeping the current sightline.
struct FNightScopeSway
{
    double Phase=0.;
    FVector2D Remainder=FVector2D::ZeroVector;
    float Steady=0.f;
    bool Active=false,Held=false,Planted=false;

    void Stop()
    {
        // Keep the phase across quick re-scopes to avoid stacking the same
        // opening motion every time the player presses the aim button.
        Remainder=FVector2D::ZeroVector;
        Steady=0.f;
        Active=Held=Planted=false;
    }
    FVector2D Advance(float Dt,bool Shift,bool Still)
    {
        Active=true;
        Held=Shift;
        Planted=Still;
        const float Previous=Steady;
        Steady=FMath::FInterpConstantTo(Steady,Held && Still?1.f:0.f,Dt,4.f);
        auto Offset=[](double T){return FVector2D(.035*FMath::Sin(2.*T),.08*FMath::Sin(T));};
        const auto Before=Offset(Phase);
        Phase=FMath::Fmod(Phase+Dt*(1.-.5*(Previous+Steady))*UE_DOUBLE_PI*.5,2.*UE_DOUBLE_PI);
        return Offset(Phase)-Before+Remainder;
    }
};

struct FNightBloom
{
    float Heat=0,At=-20;
    int Model=-1;
    float Current(int Gun,int Variant,float T) const
    {
        if(Model!=Gun*NightRules::Variants+Variant || T<At)return 0;
        return FMath::Max(0.f,Heat-(T-At)*(Gun==NightRules::SMG?2.75f:2.f));
    }
    void Spent(int Gun,int Variant,float T)
    {
        const float Cost=Gun==NightRules::SMG?.336f:Gun==NightRules::Rifle?.41f:.36f;
        Heat=FMath::Min(1.f,Current(Gun,Variant,T)+Cost);
        At=T;
        Model=Gun*NightRules::Variants+Variant;
    }
};
