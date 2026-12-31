#include "NightTreasure.h"
#include "NightChest.h"
#include "NightBook.h"
#include "NightPilot.h"
#include "NightRules.h"
#include "NightIsland.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

void UNightTreasure::Mix(ANightPilot& Pilot,const ANightState& Match,float Dt)
{
    UWorld* World=GetWorld();
    if(!World || World->GetNetMode()==NM_DedicatedServer)return;
    const auto* Viewer=Pilot.GetViewTarget();
    const bool Active=!Pilot.HostingOnly && !Pilot.ReportOpen() && Viewer && Match.OnIsland() && Match.Phase!=ENightPhase::Results;
    const FVector Body=Viewer?Viewer->GetActorLocation():FVector::ZeroVector;
    const double Time=World->GetTimeSeconds();
    const float Delta=FMath::Min(Dt,.09f);
    // Wake within two running strides of an interior doorway. Let a
    // playing phrase trail off over a wider radius on the way back out.
    constexpr double Wake=837.,Hearing=1220.,Sight=1820.;
    UntilScan-=Dt;
    if(!Active)
    {
        Voice.Reset();
        UntilScan=0.f;
        for(auto& Pool:Lamps)Pool.Clear=false;
    }
    else if(UntilScan<=0.f)
    {
        UntilScan=.114f;
        // Hold an audible chest a little longer when two are neck and
        // neck. Follow the actual basket as a damaged floor gives way.
        ANightChest* Next=nullptr;
        double Score=DBL_MAX;
        ANightChest* Bright[3]={};
        double Distance[3]={DBL_MAX,DBL_MAX,DBL_MAX};
        for(TActorIterator<ANightChest> I(World); I; ++I)
        {
            auto* Chest=*I;
            if(!IsValid(Chest) || !Chest->Closed())continue;
            const double D2=FVector::DistSquared(Body,Chest->LightPosition());
            if(D2>FMath::Square(Sight))continue;
            const double D=D2*(Chest==Voice.Get()?.81:1.);
            if(D2<FMath::Square(Chest==Voice.Get()?Hearing:Wake) && D<Score){Next=Chest;Score=D;}
            int J=2;
            if(D2>=Distance[J])continue;
            for(;J>0 && D2<Distance[J-1];--J)
            {
                Distance[J]=Distance[J-1];
                Bright[J]=Bright[J-1];
            }
            Distance[J]=D2;
            Bright[J]=Chest;
        }
        FCollisionQueryParams Q(SCENE_QUERY_STAT(ChestLight),false,Viewer);
        auto Visible=[&](ANightChest* Chest)
        {
            FCollisionQueryParams Line=Q;
            Line.AddIgnoredActor(Chest);
            return !World->LineTraceTestByChannel(Body,Chest->LightPosition(),ECC_Visibility,Line);
        };
        Voice=Next;
        Occluded=Next && !Visible(Next);
        for(auto& Pool:Lamps)
        {
            Pool.Clear=false;
            if(!Pool.Target.IsValid())continue;
            for(auto& Target:Bright)if(Pool.Target.Get()==Target)
            {
                Pool.Clear=Visible(Target);
                Target=nullptr;
                break;
            }
        }
        for(ANightChest* C:Bright)
        {
            if(!C || !Visible(C))continue;
            for(auto& Pool:Lamps)if(!Pool.Clear && Pool.Amount<.014f)
            {
                Pool.Target=C;
                Pool.Clear=true;
                break;
            }
        }
    }
    if(FApp::CanEverRender())for(auto& Pool:Lamps)
    {
        ANightChest* C=Pool.Target.Get();
        float Target=0.f;
        if(Pool.Clear && C && C->Closed())
        {
            const FVector Where=C->LightPosition();
            Target=float(1.-FMath::SmoothStep(1050.,Sight,FVector::Dist(Body,Where)));
            if(Target>.01f && !Pool.Glow.IsValid() && Match.Island)
            {
                // Controllers are hidden in play, which also hides their scene lights.
                auto* Glow=NewObject<UPointLightComponent>(Match.Island.Get(),NAME_None,RF_Transient);
                Glow->SetMobility(EComponentMobility::Movable);
                Glow->SetCastShadows(false);
                Glow->SetLightColor(FLinearColor::FromSRGBColor(FColor(255,180,64)));
                Glow->SetAttenuationRadius(299.f);
                Glow->SetSourceRadius(23.f);
                Glow->SetIntensityUnits(ELightUnits::Lumens);
                Glow->SetIntensity(0.f);
                Glow->SetWorldLocation(Where);
                Glow->RegisterComponent();
                Pool.Gold=false;
                Pool.Glow=Glow;
            }
            if(auto* Glow=Pool.Glow.Get())
            {
                Glow->SetWorldLocation(Where);
                if(Pool.Gold!=C->IsLegendary())
                {
                    Pool.Gold=C->IsLegendary();
                    Glow->SetLightColor(FLinearColor::FromSRGBColor(Pool.Gold?FColor(255,217,80):FColor(255,180,64)));
                    Glow->SetAttenuationRadius(Pool.Gold?372.f:299.f);
                }
            }
        }
        Pool.Amount=FMath::FInterpTo(Pool.Amount,Target,Delta,Target>0?8.f:13.f);
        if(auto* Glow=Pool.Glow.Get())
        {
            const bool Lit=Pool.Amount>.012f;
            if(Glow->IsVisible()!=Lit)Glow->SetVisibility(Lit);
            if(Lit)
            {
                const double Pulse=Time*2.95+Glow->GetComponentLocation().Y*.013;
                Glow->SetIntensity(float(Pool.Amount*(Pool.Gold?1.65:1.)*(125.+20.*FMath::Sin(Pulse)+4.*FMath::Sin(3.*Pulse))));
            }
        }
    }

    #if !UE_BUILD_SHIPPING
    static const bool Logging=FParse::Param(FCommandLine::Get(),TEXT("NightTreasureLog"));
    if(Logging && Voice.IsValid() && UntilScan>.112f)
    {
        const auto* Glow=Lamps[0].Glow.Get();
        UE_LOG(LogTemp,Display,TEXT("Night treasure %.3f d%.0f muted%d volume%.3f playing%d light%.2f render%d"),
            Time,FVector::Dist(Body,Voice->LightPosition()),int(Occluded),Level,
            int(Choir && Choir->IsPlaying()),Lamps[0].Amount,int(Glow && Glow->ShouldRender()));
    }
#endif
    if(!World->AllowAudioPlayback() || !World->GetAudioDeviceRaw() || !Pilot.Book)return;
    auto* Source=Voice.Get();
    float Goal=0.f;
    if(Source && Source->Closed())
    {
        const FVector Where=Source->LightPosition();
        const double D=FVector::Dist(Where,Body);
        Goal=Pilot.Book->Volume*(Occluded?.4f:.53f)*float(1.-FMath::SmoothStep(320.,Hearing,D));
        if(!Checked)
        {
            Checked=true;
            Vowel=LoadObject<USoundWave>(nullptr,TEXT("/Game/Sound/CofferNear.CofferNear"));
        }
        if(Vowel && !Choir)
        {
            Choir=NewObject<UAudioComponent>(&Pilot,NAME_None,RF_Transient);
            Choir->bAutoActivate=false;
            Choir->bAutoDestroy=false;
            Choir->bOverrideAttenuation=true;
            auto& Audio=Choir->AttenuationOverrides;
            Audio.bSpatialize=true;
            Audio.bAttenuate=true;
            Audio.AttenuationShapeExtents=FVector(1950.);
            Audio.FalloffDistance=600.f;
            Choir->SetSound(Vowel);
            Choir->RegisterComponent();
        }
        if(Choir)
        {
            Choir->SetWorldLocation(Where);
            Choir->SetLowPassFilterEnabled(Occluded);
            Choir->SetLowPassFilterFrequency(Occluded?1450.f:19200.f);
        }
    }
    Level=Pilot.ReportOpen() || Pilot.HostingOnly?0.f:FMath::FInterpTo(Level,Goal,Delta,Goal>Level?3.9f:9.5f);
    if(Choir)
    {
        Choir->SetVolumeMultiplier(Level);
        if(Level>.001f && !Choir->IsPlaying())Choir->Play(.19f);
        if(Level<=.001f && Choir->IsPlaying())Choir->Stop();
    }
}

void UNightTreasure::Deinitialize()
{
    if(Choir)Choir->Stop();
    for(auto& Slot:Lamps)if(auto* Glow=Slot.Glow.Get())Glow->DestroyComponent();
    Super::Deinitialize();
}
