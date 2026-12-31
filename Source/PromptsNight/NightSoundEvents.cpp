#include "NightSound.h"
#include "NightFighter.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundAttenuation.h"
#include "Kismet/GameplayStatics.h"

void UNightSound::Event(ENightSoundEvent Kind,FVector Point)
{
    if(!Active || EffectsGain<=.0005f || (!CameraEar && !Focus.IsValid()))return;
    struct FCall { FName Key; float Gain,Range; };
    static const FCall Calls[]={
        {"ZipStart",.51f,3910.f},{"ZipStop",.49f,3610.f},{"LaunchPad",.67f,7650.f},
        {"Chute",.49f,8840.f},{"Repair",.55f,3100.f},{"Barrel",.76f,23700.f},
        {"DoorOpen",.49f,2280.f},{"DoorClose",.49f,2380.f},{"Birds",.38f,3570.f},
        {"Service",.43f,2860.f},{"Tool",.43f,3260.f},{"DropLand",.62f,7410.f}};
    static_assert(UE_ARRAY_COUNT(Calls)==int(ENightSoundEvent::DropLand)+1);
    if(int(Kind)>=UE_ARRAY_COUNT(Calls))return;
    const FCall& Cue=Calls[uint8(Kind)];
    const float Dist=float((Point-Ear).Size());
    if(Dist>Cue.Range)return;
    const bool Covered=Muffled(Ear,Point);
    FRandomStream Rng(int32(++EventsHeard*24973u));
    const float Pitch=Rng.FRandRange(.937f,1.062f);
    if(Cue.Range<=2380.f)
    {
        Range(Point,Cue.Key,Cue.Gain,Pitch,false,Covered);
        return;
    }
    // A remote supply crate can be located by sound, but only in its area.
    const float Fade=1.f-FMath::SmoothStep(.45f*Cue.Range,Cue.Range,Dist);
    const float Gain=Cue.Gain*Fade*(Covered?.63f:1.f)/(1.f+Dist/(Cue.Range*.41f));
    if(Gain>.001f)if(auto* Sound=Load(Cue.Key))
    {
        auto* Voice=UGameplayStatics::SpawnSoundAtLocation(this,Sound,Point,FRotator::ZeroRotator,
            EffectsGain*Gain,Pitch,0.f,Cue.Range>9600.f?Far.Get():Street.Get());
        Remember(Voice);
        if(Voice && Covered)
        {
            Voice->SetLowPassFilterFrequency(1290.f);
            Voice->SetLowPassFilterEnabled(true);
        }
    }
}
