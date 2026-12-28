#include "NightSound.h"

#if !UE_BUILD_SHIPPING

#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NightFighter.h"
#include "NightRules.h"

// Drive the normal game mixer. A second pass identifies the arrivals in its WAV
// against the source waveforms, including their timing, direction and absence.
void UNightSound::AudioProof(ANightFighter& Hero)
{
    static int Step=0;
    static float Start=-1.f;
    static double LastPass=-1.,Finish=-1.;
    static TWeakObjectPtr<AActor> Baffle;
    const double Now=GetWorld()->GetTimeSeconds();
    const auto Fail=[](const TCHAR* Reason)
    {
        UE_LOG(LogTemp,Error,TEXT("Night audio proof failed at %d: %s"),Step,Reason);
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    if(Finish>=0.)
    {
        if(Now>Finish+.86)
        {
            UE_LOG(LogTemp,Display,TEXT("Night audio proof passed"));
            FPlatformMisc::RequestExitWithStatus(false,0);
        }
        return;
    }
    auto* State=GetWorld()->GetGameState<ANightState>();
    if(!SilentDevice || !FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) ||
        GetWorld()->GetNetMode()!=NM_Standalone || !State || !State->Practice || RecordingSeconds<=0)
        return Fail(TEXT("Use an isolated local practice with the offline mixer"));
    if(Focus.Get()!=&Hero)return;
    if(Start<0.f)Start=Clock;
    const float AtTime=Clock-Start;
    constexpr float Marks[]={.25f,1.5f,2.65f,3.85f,4.14f,5.07f,5.33f,6.34f,7.52f,7.92f,8.26f,
        9.15f,9.88f,10.69f,11.64f,12.37f,13.06f,13.91f,15.69f,16.93f,18.04f,20.66f};
    if(Step>=UE_ARRAY_COUNT(Marks))return;
    if(AtTime>=18.04f && AtTime<20.48f)Blend(AtTime-18.04f);
    if(AtTime<Marks[Step])return;
    UE_LOG(LogTemp,Display,TEXT("Night audio proof cue %d at %.4f"),Step,Clock);
    auto* Camera=UGameplayStatics::GetPlayerCameraManager(this,0);
    const auto Forward=Camera?Camera->GetCameraRotation().Vector().GetSafeNormal2D():FVector::ForwardVector;
    const auto Right=FVector::CrossProduct(FVector::UpVector,Forward);
    const FVector Origin=Ear+FVector(0.,0.,22.);
    const auto Incoming=[&](int Kind,int Side,double Distance,int Seed,bool Cover)
    {
        const auto Path=NightRules::Flight(Kind,0);
        const double T=Distance/Path.Speed;
        const FVector Muzzle=Origin+Forward*Distance+Right*(Side*79.)+FVector(0.,0.,.5*Path.Gravity*T*T);
        Shot(nullptr,Kind,0,Muzzle,Muzzle,ENightStrike::Air,Seed,-Forward);
        // A volley stopped a metre short must never reach the listening plane.
        if(Cover)Impact(Path.Point(Muzzle,-Forward,T-100./Path.Speed),ENightStrike::Panel,Seed);
    };
    const FVector Ahead=Ear+Forward*425.;
    switch(Step++)
    {
        case 0:
            LastPass=NextPass;
            Incoming(NightRules::Rifle,1,16000.,331,false);
            break;
        case 1:
            if(NextPass<=LastPass)return Fail(TEXT("Missing supersonic crack"));
            LastPass=NextPass;
            Incoming(NightRules::Pistol,-1,7800.,217,false);
            break;
        case 2:
            if(NextPass<=LastPass)return Fail(TEXT("Missing subsonic pass"));
            LastPass=NextPass;
            Incoming(NightRules::Rifle,1,16000.,331,true);
            break;
        case 3:
        {
            if(NextPass!=LastPass || !Trails.IsEmpty())return Fail(TEXT("Pass behind cover"));
            auto* Wall=GetWorld()->SpawnActor<AActor>();
            if(!Wall)return Fail(TEXT("Acoustic baffle"));
            Baffle=Wall;
            auto* Box=NewObject<UBoxComponent>(Wall);
            Wall->SetRootComponent(Box);
            Box->SetBoxExtent(FVector(21.,190.,216.));
            Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Box->SetCollisionResponseToAllChannels(ECR_Ignore);
            Box->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
            Box->RegisterComponent();
            Wall->SetActorLocationAndRotation(Ahead,Forward.Rotation());
            break;
        }
        case 4:
            if(!Muffled(Ear,Ear+Forward*760.))return Fail(TEXT("Missing occlusion"));
            Shot(nullptr,NightRules::Rifle,0,Ear+Forward*760.,Ahead,ENightStrike::Air,99);
            break;
        case 5:
            if(auto* Wall=Baffle.Get())Wall->Destroy();
            break;
        case 6:
            if(Muffled(Ear,Ear+Forward*760.))return Fail(TEXT("Stale occlusion"));
            Shot(nullptr,NightRules::Rifle,0,Ear+Forward*760.,Ahead,ENightStrike::Air,99);
            break;
        case 7:Shot(&Hero,NightRules::Rifle,0,Origin,Ahead,ENightStrike::Air,112);break;
        case 8:At(&Hero,"Open",Ear,.36f);break;
        case 9:At(&Hero,"Latch",Ear,.417f);break;
        case 10:At(&Hero,"Slide",Ear,.33f);break;
        case 11:Event(ENightSoundEvent::DoorOpen,Ahead);break;
        case 12:Event(ENightSoundEvent::DoorClose,Ahead);break;
        case 13:Event(ENightSoundEvent::ZipStart,Ahead);break;
        case 14:Event(ENightSoundEvent::ZipStop,Ahead);break;
        case 15:Event(ENightSoundEvent::LaunchPad,Ahead);break;
        case 16:Event(ENightSoundEvent::Chute,Ahead);break;
        case 17:Event(ENightSoundEvent::Barrel,Ahead);break;
        case 18:Event(ENightSoundEvent::Repair,Ahead);break;
        case 19:Event(ENightSoundEvent::Birds,Ahead);break;
        case 20:break; // Blender is driven each frame above.
        case 21:
            FinishBounce();
            Finish=Now;
            break;
    }
}

#endif
