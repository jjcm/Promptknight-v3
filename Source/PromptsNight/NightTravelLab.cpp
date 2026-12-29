#include "NightTravelLab.h"
#include "NightTraversal.h"
#include "NightCabin.h"
#include "NightRules.h"
#include "NightFighter.h"

namespace NightTravelLab
{
    constexpr const TCHAR* Keys[]={TEXT("slide"),TEXT("slide_hammer"),TEXT("low_ledge"),TEXT("wall_pull"),TEXT("high_ledge"),TEXT("steer"),TEXT("rescue")};
    constexpr const TCHAR* Names[]={TEXT("Slide with gun"),TEXT("Slide with hammer"),TEXT("Low ledge"),TEXT("Wall climb"),TEXT("High ledge"),TEXT("Drive a buggy"),TEXT("Down & revive")};
    static_assert(UE_ARRAY_COUNT(Keys)==Recovery-Slide+1 && UE_ARRAY_COUNT(Names)==UE_ARRAY_COUNT(Keys));
    const TCHAR* Key(int Task){return Has(Task)?Keys[Task-Slide]:TEXT("");}
    const TCHAR* Label(int Task){return Has(Task)?Names[Task-Slide]:TEXT("");}
    int Kind(FName Name)
    {
        for(int I=Slide;I<=Recovery;++I)if(Name==Key(I))return I;
        return None;
    }

    float RevivedAt(){return AidAt+ANightFighter::ReviveSeconds;}

    float Mark(int Task,int Beat)
    {
        const int I=FMath::Clamp(Beat,0,2);
        if(Pull(Task))return CatchTime()+PullTime(Task)*(I==0?.12f:I==1?.49f:.97f);
        if(Task==Recovery)return I==0?DownAt+.69f:I==1?CrawlAt+.75f:RevivedAt()+.22f;
        if(Task==Buggy)return I==0?1.22f:I==1?3.f:4.78f;
        return SlideStart()+UNightMovement::SlideTime*(I==0?.11f:I==1?.50f:.97f);
    }
    const TCHAR* Event(int Task,int Beat)
    {
        static const TCHAR* NamesByAction[][3]={
            {TEXT("Drop"),TEXT("Slide"),TEXT("Stand")},
            {TEXT("Catch"),TEXT("Pull"),TEXT("Plant")},
            {TEXT("Right"),TEXT("Center"),TEXT("Left")},
            {TEXT("Down"),TEXT("Crawl"),TEXT("Revive")}
        };
        return NamesByAction[Pull(Task)?1:Task==Buggy?2:Task==Recovery?3:0][FMath::Clamp(Beat,0,2)];
    }
    FScene At(int Task,float Seconds,int Gun)
    {
        using P=FVector3f;
        FScene Scene;
        auto& D=Scene.Pose;
        const float T=FMath::Clamp(Seconds,0.f,Duration(Task));
        if(Task==Buggy)
        {
            const float Cycle=UE_TWO_PI*T/Duration(Task);
            Scene.Feet=NightCabin::Hip-FVector(0,0,88);
            Scene.WheelRoll=Cycle*18.;
            D.Seated=true;
            D.Crouching=true;
            D.Wheel=FMath::Sin(Cycle)*.9f+FMath::Sin(2.f*Cycle)*.16f;
            D.Throttle=.5f-.41f*FMath::Cos(Cycle);
            return Scene;
        }
        if(!Has(Task))return Scene;
        D.Gun=FMath::Clamp(Gun,0,4);
        if(Task==Recovery)
        {
            // Play the same state transitions used by a teammate picking
            // the player up. The crawl stays on the disc like a walk cycle.
            D.Knocked=T>=DownAt && T<RevivedAt();
            if(D.Knocked)
            {
                D.Gun=-1;
                D.Crouching=true;
                D.AimPitch=-30.f;
                if(T>CrawlAt && T<AidAt)D.Velocity.X=ANightFighter::CrawlSpeed;
            }
            return Scene;
        }
        D.Mallet=Task==Hammer;
        const float Speed=NightRules::SprintSpeed;
        D.Velocity=P(Speed,0,0);
        if(!Pull(Task))
        {
            const float Age=T-SlideStart();
            if(Age>=0.f && Age<=UNightMovement::SlideTime)
            {
                D.Crouching=true;
                D.Skid=Age/UNightMovement::SlideTime;
                D.Displacement=P::ZeroVector;
                D.Velocity=P::ZeroVector;
            }
            if(Age>UNightMovement::SlideTime)
            {
                const float End=Age-UNightMovement::SlideTime;
                D.Crouching=End<.12f;
                D.Velocity.X=FMath::Lerp(134.f,Speed,FMath::SmoothStep(.08f,.39f,End));
            }
            return Scene;
        }

        // Stand and run on a fixed stage. Move through the same swept
        // path as a player after taking off. Hold the approach and exit
        // on the spot so the camera can orbit the whole action.
        const float Time=T-CatchTime();
        const float Length=PullTime(Task);
        const float Rise=Launch(Task);
        if(Time<0.f)
        {
            const float Air=Rise/440.f;
            const float Jump=FMath::Clamp(1.f+Time/Air,0.f,1.f);
            const double Gap=38.4+FMath::Min(-double(Time)*Speed,142.);
            Scene.Feet=FVector(-Gap,0,Rise*Jump*(1.31f-.31f*Jump));
            D.Wall=float(Gap);
            if(Jump>0.f)
            {
                D.Airborne=true;
                D.Velocity.Z=440.f*(1.31f-.62f*Jump);
            }
            return Scene;
        }
        if(Time<Length)
        {
            FNightTraverseState Route;
            const float Z=Deck(Task);
            Route.Start=FVector(-38.4,0,88.+Rise);
            Route.Lip=FVector(6,0,Z);
            Route.Landing=FVector(54,0,Z+90.3);
            D.Gun=-1;
            D.Climb=Time/Length;
            D.Airborne=true;
            const FVector Body=Route.PositionAt(D.Climb,88.);
            Scene.Feet=Body-FVector(0,0,88.);
            D.Ledge=P(Route.Lip-Scene.Feet);
            D.Velocity=Time<1.f/60.f?P(0,0,282):
                P((Body-Route.PositionAt((Time-1.f/60.f)/Length,88.))*60.);
            return Scene;
        }
        const float Coast=Time-Length;
        Scene.Feet=FVector(54.+79.*(1.-FMath::Exp(-Coast*3.1)),0,Deck(Task)+2.3*FMath::Max(0.,1.-Coast*12.));
        D.Velocity.X=245.f*FMath::Exp(-Coast*3.1f);
        return Scene;
    }
}
