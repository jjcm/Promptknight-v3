#include "NightPilot.h"
#if !UE_BUILD_SHIPPING
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "NightAtlas.h"
#include "NightPaving.h"
#include "NightBuggy.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightRules.h"
#include "NightSound.h"
#include "Engine/World.h"

namespace
{
using V=FVector;
using XY=FVector2D;

struct FFieldTrip
{
    int Step=0;
    bool Set=false;
    float Mark=-1.f;
    TWeakObjectPtr<ACameraActor> Camera;

    void End(bool Ok,const TCHAR* Why)
    {
        UE_LOG(LogTemp,Display,TEXT("Field trip %s at %d. %s"),Ok?TEXT("passed"):TEXT("failed"),Step,Why);
        Step=-1;
        FPlatformMisc::RequestExitWithStatus(false,Ok?0:1);
    }

    // Use the actual listener, distance falloff, mixer and ambient loops.
    // Each burst should sound a little further away, even from the same bearing.
    void Range(ANightPilot& Pilot,ANightFighter& Hero,TFunctionRef<void(const TCHAR*)> Capture)
    {
        static constexpr int Metres[]={0,6,45,75,126,274,482,565,601};
        if(Step<0)return;
        auto* Audio=Pilot.GetWorld()->GetSubsystem<UNightSound>();
        const float Now=Pilot.Time();
        if(!Step && Mark<0)
        {
            Pilot.SetControlRotation(FRotator(-6.,0.,0.));
            Mark=Now+.61f;
            return;
        }
        if(Now<Mark)return;
        if(Step>=UE_ARRAY_COUNT(Metres))
        {
            if(!Set){Audio->FinishBounce();Set=true;Mark=Now+1.f;return;}
            return End(true,TEXT("Distance, filter and radar"));
        }
        const int D=Metres[Step];
        const V Offset=V(.8,.6,0)*(100.*D);
        if(!Set)
        {
            Pilot.Gunfire.Bursts.Reset();
            const V Source=Hero.GetActorLocation()+Offset;
            if(D)
            {
                FActorSpawnParameters Setup;
                Setup.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                auto* Actor=Pilot.GetWorld()->SpawnActor<ANightFighter>(Source,FRotator::ZeroRotator,Setup);
                if(!Actor)return End(false,TEXT("Distant shooter"));
                Actor->BroadcastShot(NightRules::Rifle,0,0,Source,Source+V(0,900.,0),V::UpVector,327,ENightStrike::Air);
                Actor->Destroy();
            }
            else Audio->Shot(&Hero,NightRules::Rifle,0,Source,Source,ENightStrike::Air,327);
            if(Pilot.Hearing.Get()!=&Hero && D)return End(false,TEXT("Listener"));
            if(Pilot.Gunfire.Bursts.Num()!=int(D>26 && D<=600))return End(false,TEXT("Bearing range"));
            UE_LOG(LogTemp,Display,TEXT("Range shot %d m at %.4f"),D,Now);
            Mark=Now+.17f;
            Set=true;
            return;
        }
        if(D==45 || D==126 || D==274 || D==482 || D==565 || D==601)Capture(*FString::Printf(TEXT("Bearing%03d"),D));
        Mark=Now+1.71f;
        Set=false;
        ++Step;
    }

    void Tour(ANightPilot& Pilot,TFunctionRef<void(const TCHAR*)> Capture)
    {
        if(Step<0)return;
        struct FView
        {
            const TCHAR* Label;
            double X,Y,Bearing,Run,Rise,Fov;
        };
        static constexpr FView Views[]={
            {TEXT("Lantern"),0,0,24,21000,53200,75},
            {TEXT("Stripe"),-16100,22100,144,1420,240,74},
            {TEXT("Tee"),-48200,34700,140,2510,1930,66},
            {TEXT("Cross"),20200,61700,51,2820,3100,66},
            {TEXT("Fork"),39400,-43300,128,3490,3660,65},
            {TEXT("Plaza"),2450,1080,205,1880,980,65},
            {TEXT("Drift"),-96000,57100,113,2820,830,72},
            {TEXT("Dust"),75200,-53500,-26,2410,760,72},
            {TEXT("Hills"),-107900,6000,86,3310,350,66},
            {TEXT("Seam"),48000,15000,-2,1810,460,65},
            {TEXT("Dirt"),27700,31300,42,1850,400,68},
            {TEXT("Bend"),-16100,22100,-31,3740,1440,68}};
        const float Now=Pilot.Time();
        // The controller returns to the fighter before each exercise tick.
        if(Camera.IsValid())Pilot.SetViewTarget(Camera.Get());
        if(Now<Mark)return;
        if(!Camera.IsValid())
        {
            if(!NightPaving::Audit())return End(false,TEXT("Road survey"));
            auto Grip=[](XY P){return ANightBuggy::TractionAt(V(P,NightReach::Height(P.X,P.Y)));};
            const XY P(-16100,22100),D(27700,31300);
            const float Main=Grip(P),Branch=Grip(D),Edge=Grip(XY(-16275,21857));
            UE_LOG(LogTemp,Display,TEXT("Surface anchors central %.3f edge %.3f branch %.3f"),Main,Edge,Branch);
            if(Main<.99f || Branch<.2f || Branch>ANightBuggy::DirtGrip+.001f || Edge<=Branch || Edge>=.99f ||
               ANightBuggy::TractionAt(V(P,300.+NightReach::Height(P.X,P.Y)))!=0.f)
                return End(false,TEXT("Traction lookup"));
            if(!FApp::CanEverRender())return End(true,TEXT("Surface anchors"));
            Camera=Pilot.GetWorld()->SpawnActor<ACameraActor>();
            if(!Camera.IsValid())return End(false,TEXT("Camera"));
            if(auto* HUD=Pilot.GetHUD())HUD->bShowHUD=false;
            auto* Lens=Camera->GetCameraComponent();
            Lens->bConstrainAspectRatio=false;
            auto& FX=Lens->PostProcessSettings;
            FX.bOverride_AutoExposureBias=FX.bOverride_MotionBlurAmount=FX.bOverride_BloomIntensity=true;
            FX.AutoExposureBias=-.65f;
            FX.MotionBlurAmount=0.f;
            FX.BloomIntensity=.28f;
        }
        if(Step>=UE_ARRAY_COUNT(Views))return End(true,TEXT("Ground, shoulders, town ends, snow, desert, dirt"));
        const auto& Shot=Views[Step];
        if(Set)
        {
            Capture(Shot.Label);
            Set=false;
            ++Step;
            Mark=Now+.13f;
            return;
        }
        const V Target(Shot.X,Shot.Y,NightReach::Height(Shot.X,Shot.Y)+22.);
        const V Dir=FRotator(0.,Shot.Bearing,0.).Vector();
        V Eye=Target-Dir*Shot.Run;
        Eye.Z=NightReach::Height(Eye.X,Eye.Y)+Shot.Rise;
        auto* Lens=Camera->GetCameraComponent();
        Lens->FieldOfView=Shot.Fov;
        Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
        Pilot.SetViewTarget(Camera.Get());
        UE_LOG(LogTemp,Display,TEXT("Road view %s trail %.1f coverage %.2f"),Shot.Label,
            NightReach::Trail(XY(Target)),NightReach::Paved(XY(Target)));
        Mark=Now+.84f;
        Set=true;
    }
};
}

void NightFieldTrips(ANightPilot& Pilot,ANightFighter& Hero,TFunctionRef<void(const TCHAR*)> Capture)
{
    static FFieldTrip Trip;
    if(FParse::Param(FCommandLine::Get(),TEXT("NightRange")))Trip.Range(Pilot,Hero,Capture);
    else Trip.Tour(Pilot,Capture);
}
#endif
