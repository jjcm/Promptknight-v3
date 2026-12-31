#include "NightSoundDrive.h"
#include "NightSound.h"
#include "NightBuggy.h"
#include "NightFighter.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"

void UNightSound::Drive(ANightBuggy& Car,FNightDriveSound& DriveMix,TArray<TObjectPtr<UAudioComponent>>& Voices,
                        float Dt,double Dist,uint8 Pedals,float Slip)
{
    using FDrive=FNightDriveSound;
    if(!Active)return;
    const bool Running=Car.HasDriver() && Car.HP>0 && Dist<9350. && EffectsGain>.0005f;
    if(!Running && Voices.IsEmpty())return;
    const ANightFighter* Rider=Focus.Get();
    const bool Riding=Rider && Rider->Ride.Get()==&Car;
    const FVector Point=Car.GetActorLocation();
    const double Radial=Riding?0.:((Point-Ear).GetSafeNormal()|Car.GetActorForwardVector())*Car.Speed();
    const float Doppler=float(34300./(34300.+FMath::Clamp(Radial,-4600.,4600.)));
    const int Body=(Car.Seats()==1?0:Car.Seats()==2?2:4)+int(Car.Special());
    if(Body!=DriveMix.Profile)
    {
        // Layout and trim can finish replicating after the first motor frame.
        for(UAudioComponent* Voice:Voices)if(IsValid(Voice))Voice->DestroyComponent();
        Voices.Reset();
        DriveMix=FDrive{};
        DriveMix.Profile=Body;
    }
    DriveMix.Step({Dt,Car.Speed(),Car.Traction(),Slip,Car.Turn(),Pressure,Doppler,Running,
        (Pedals&(ANightBuggy::Gas|ANightBuggy::Back))!=0,(Pedals&ANightBuggy::Brake)!=0,
        Car.Airborne(),Car.Boosting()});
    DriveMix.SoundHorn(Dt,Running && (Pedals&ANightBuggy::Horn),Doppler);
    if(DriveMix.Shifting && Dist<2300.)At(Car.Driver,"GearShift",Point,.226f,.81f+DriveMix.Gear*.061f);
    if(DriveMix.Vent && Dist<2300.)At(Car.Driver,"BoostVent",Point,.193f,.85f);
    DriveMix.KnockIn-=Dt;
    if(Running && Dist<2300. && Car.HP<ANightBuggy::MaxHP*.27f && DriveMix.KnockIn<=0.f)
    {
        At(Car.Driver,"MotorKnock",Point,.29f,.93f+float(Car.HP%11)*.013f);
        DriveMix.KnockIn=1.17f+Car.HP*.008f;
    }

    static const FName Profiles[][2]={
        {"MotorLow","MotorHigh"},{"Motor11Idle","Motor11Drive"},
        {"Motor20Idle","Motor20Drive"},{"Motor21Idle","Motor21Drive"},
        {"Motor40Idle","Motor40Drive"},{"Motor41Idle","Motor41Drive"}};
    static const FName Treads[]={"TyreRush","RoadRush","TyreSkid","BoostWind"};
    static_assert(UE_ARRAY_COUNT(Treads)+2==FDrive::Count);
    if(Voices.IsEmpty())Voices.SetNum(FDrive::Count+1);
    const float Trim=EffectsGain*(Riding?1.f:.83f);
    bool Playing=false;
    for(int I=0;I<=FDrive::Count;++I)
    {
        const bool Horn=I==FDrive::Count;
        auto* Voice=Voices[I].Get();
        const float Level=Trim*(Horn?DriveMix.HornLevel:DriveMix.Level[I]);
        if(Level<.001f)
        {
            if(IsValid(Voice) && Voice->IsPlaying())Voice->Stop();
            continue;
        }
        if(!IsValid(Voice))
        {
            auto* Sample=Load(Horn?FName("CarHorn"):I<2?Profiles[Body][I]:Treads[I-2]);
            if(!Sample)continue;
            Voice=NewObject<UAudioComponent>(&Car,NAME_None,RF_Transient);
            Voice->SetupAttachment(Car.GetRootComponent());
            Voice->bAutoActivate=false;
            Voice->bAutoDestroy=false;
            Voice->bOverrideAttenuation=true;
            auto& Shape=Voice->AttenuationOverrides;
            Shape.bAttenuate=true;
            Shape.bSpatialize=true;
            Shape.AttenuationShapeExtents=FVector(500.);
            Shape.FalloffDistance=8900.f;
            Shape.bAttenuateWithLPF=true;
            Shape.bEnableLogFrequencyScaling=true;
            Shape.LPFRadiusMin=970.f;
            Shape.LPFRadiusMax=7340.f;
            Shape.LPFFrequencyAtMin=17400.f;
            Shape.LPFFrequencyAtMax=920.f;
            Voice->SetSound(Sample);
            Voice->RegisterComponent();
            Voices[I]=Voice;
        }
        Voice->SetVolumeMultiplier(Level);
        Voice->SetPitchMultiplier(Horn?DriveMix.HornPitch:DriveMix.Pitch[I]);
        if(!Voice->IsPlaying())Voice->Play();
        Playing=true;
    }
    if(!Running && !Playing)
    {
        // Present() uses an empty list to skip wheel updates for hidden cars.
        // Drop the components once the fade finishes, even after a seat swap.
        for(UAudioComponent* Voice:Voices)if(IsValid(Voice))Voice->DestroyComponent();
        Voices.Reset();
        DriveMix=FDrive{};
    }
}
