#include "NightSound.h"
#include "NightProfiling.h"
#include "Algo/AllOf.h"
#include "NightSquall.h"
#include "NightWind.h"
#include "NightCanopy.h"
#include "Sound/SoundWaveProcedural.h"
#include "NightEvents.h"
#include "NightPilot.h"
#include "Camera/CameraActor.h"
#include "NightFighter.h"
#include "NightBuggy.h"
#include "NightRadio.h"
#include "Performer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NightIsland.h"
#include "NightBook.h"
#include "NightRules.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundAttenuation.h"
#if !UE_BUILD_SHIPPING
#include "AudioMixerBlueprintLibrary.h"
#endif

USoundWave* UNightSound::Load(FName Key)
{
    if(auto* Known=Sounds.Find(Key))return Known->Get();
    const FString Id=Key.ToString();
    auto* Sample=LoadObject<USoundWave>(nullptr,*FString::Printf(TEXT("/Game/Sound/%s.%s"),*Id,*Id));
    Sounds.Add(Key,Sample);
    return Sample;
}

void UNightSound::Bed(FName Key,float& Amount,float Desired,float Rate,float Dt)
{
    auto& Voice=Loops.FindOrAdd(Key);
    if(ReportMuted){Desired=0.f;Rate=64.f;}
    Amount=FMath::Lerp(Amount,Desired,1.f-FMath::Exp(-Rate*Dt));
    if(Amount<.00035f && Desired<=0.f)
    {
        if(IsValid(Voice))Voice->Stop();
        Voice=nullptr;
        Amount=0;
        return;
    }
    if(IsValid(Voice) && Voice->IsPlaying())Voice->SetVolumeMultiplier(Amount);
    else if(auto* Track=Load(Key))
        Voice=UGameplayStatics::SpawnSound2D(this,Track,FMath::Max(.0005f,Amount));
}

void UNightSound::Lobby(UNightBook& Book,float Desired,float Dt)
{
    // The two single-play voices overlap at the end of a track. The cursor
    // survives travel, so even short matches rotate through all three.
    static const FName Set[]={TEXT("HarborLights"),TEXT("Sailcloth"),TEXT("LanternCircuit")};
    constexpr int Tracks=UE_ARRAY_COUNT(Set);
    constexpr float Overlap=3.f;
    // The mixer may cull a new voice before its first gain ramp at -80 dB.
    constexpr float MinimumGain=.002f;
    auto CloseTrack=[&](int& Index)
    {
        if(Index==INDEX_NONE)return;
        auto& Voice=Loops.FindOrAdd(Set[Index]);
        if(IsValid(Voice))Voice->Stop();
        Voice=nullptr;
        Index=INDEX_NONE;
    };
    auto Level=[&](int Index,float Value)
    {
        if(Index!=INDEX_NONE)
            if(auto* Voice=Loops.FindRef(Set[Index]).Get();IsValid(Voice))
                Voice->SetVolumeMultiplier(FMath::Max(MinimumGain,Value));
    };
    Hook=FMath::Lerp(Hook,Desired,1.f-FMath::Exp(-(Desired>Hook?2.8f:7.f)*Dt));
    if(Desired<=0.f && Hook<.00035f)
    {
        CloseTrack(Outgoing);
        CloseTrack(Overture);
        Remaining=Transition=Hook=0.f;
        return;
    }
    Remaining-=Dt;
    if(Outgoing!=INDEX_NONE)
    {
        Transition=FMath::Max(0.f,Transition-Dt);
        if(Transition<=0.f)CloseTrack(Outgoing);
    }
    if(Overture!=INDEX_NONE)
    {
        auto* Voice=Loops.FindRef(Set[Overture]).Get();
        if(!IsValid(Voice) || !Voice->IsPlaying())CloseTrack(Overture);
    }
    if(Desired>0.f && (Overture==INDEX_NONE || Remaining<=Overlap))
    {
        if(Book.NextOverture==INDEX_NONE)
        {
            Book.NextOverture=int(FPlatformTime::Cycles64()%Tracks);
#if !UE_BUILD_SHIPPING
            if(SilentDevice)Book.NextOverture=0;
#endif
        }
        for(int Try=0;Try<Tracks;++Try)
        {
            const int I=(Book.NextOverture+Try)%Tracks;
            if(I==Overture || I==Outgoing)continue;
            USoundWave* Track=Load(Set[I]);
            if(!Track || Track->GetDuration()<2.f*Overlap)continue;
            auto* Voice=UGameplayStatics::SpawnSound2D(this,Track,MinimumGain);
            if(!IsValid(Voice))continue;
            CloseTrack(Outgoing);
            Outgoing=Overture;
            Transition=Outgoing==INDEX_NONE?0.f:FMath::Clamp(Remaining,.01f,Overlap);
            Overture=I;
            Book.NextOverture=(I+1)%Tracks;
            Loops.Add(Set[I],Voice);
            Remaining=Track->GetDuration();
#if !UE_BUILD_SHIPPING
            if(SilentDevice && Book.Temporary && FParse::Param(FCommandLine::Get(),TEXT("NightLobbyRotation")))
                Remaining=7.f;
            UE_LOG(LogTemp,Display,TEXT("Lobby music %s window %.2f overlap %.2f"),*Set[I].ToString(),Remaining,Transition);
#endif
            break;
        }
    }
    const float Angle=(.5f*PI)*FMath::Clamp(Transition/Overlap,0.f,1.f);
    Level(Outgoing,Hook*FMath::Sin(Angle));
    Level(Overture,Hook*FMath::Cos(Angle));
}

void UNightSound::Tune(ANightBuggy& Car)
{
    Radios.AddUnique(&Car);
}

void UNightSound::Radio(const ANightState& Match,bool Listen,float Gain)
{
    // One source per listener. Prefer our car, then the loudest passing car.
    // A station can replicate before its driver's actor has arrived.
    ANightBuggy* Best=nullptr;
    float Loudest=.002f;
    for(int I=Radios.Num()-1;I>=0;--I)
    {
        auto* Car=Radios[I].Get();
        if(!Car || Car->RadioTime()<0.f)
        {
            Radios.RemoveAtSwap(I);
            continue;
        }
        if(!Listen || Gain<=.001f || !Car->RadioOn())continue;
        const bool Inside=Focus.IsValid() && Focus->Ride==Car;
        const float Amount=NightRadio::Level(Inside,FVector::Dist(Ear,Car->GetActorLocation()));
        if(Amount>Loudest){Loudest=Amount;Best=Car;}
    }
    int Track=INDEX_NONE;
    float Offset=0.f;
    USoundWave* Waves[NightRadio::Count]={};
    if(Best)
    {
        float Lengths[NightRadio::Count]={};
        for(int I=0;I<NightRadio::Count;++I)
        {
            Waves[I]=Load(NightRadio::Songs[I]);
            if(Waves[I])Lengths[I]=Waves[I]->GetDuration();
        }
        const float Start=Best->RadioTime();
        Offset=NightRules::Now(GetWorld())-Start;
        const int First=(uint32(Match.Seed)+uint32(Start))%NightRadio::Count;
        Track=NightRadio::Locate(Lengths,First,Offset);
    }
    const float Volume=Loudest*Gain*.68f;
    if(Best!=Station.Get() || Track!=StationTrack)
    {
        if(IsValid(Broadcast))Broadcast->Stop();
        Broadcast=nullptr;
        Station=Best;
        StationTrack=Track;
        if(Track!=INDEX_NONE)
            Broadcast=UGameplayStatics::SpawnSound2D(this,Waves[Track],Volume,1.f,Offset);
    }
    if(IsValid(Broadcast))
    {
        Broadcast->SetVolumeMultiplier(Volume);
        Broadcast->SetLowPassFilterEnabled(Loudest<1.f);
        if(Loudest<1.f)Broadcast->SetLowPassFilterFrequency(2400.f+Loudest*9800.f);
    }
}

namespace
{
// Keep about 1/8 second queued, capped even after a hitch. Each source owns
// its own queue. A stopped radio takeover cannot leak a stale score tail.
template<class T>
void StreamCanopy(UNightSound* Owner,TObjectPtr<UAudioComponent>& Voice,T& Generator,
                  const NightCanopy::FScene& Scene,float Volume)
{
    if(Volume<=.0005f)
    {
        if(IsValid(Voice))Voice->Stop();
        Voice=nullptr;
        return;
    }
    auto* Wave=IsValid(Voice) && Voice->IsPlaying()?Cast<USoundWaveProcedural>(Voice->Sound):nullptr;
    const bool Fresh=!Wave;
    if(Fresh)
    {
        Wave=NewObject<USoundWaveProcedural>(Owner);
        Wave->SetSampleRate(NightCanopy::Rate);
        Wave->NumChannels=1;
        Wave->Duration=INDEFINITELY_LOOPING_DURATION;
        Wave->bLooping=false;
    }
    constexpr int Block=NightCanopy::Rate/20;
    int Queued=Wave->GetAvailableAudioByteCount()/int(sizeof(int16));
    if(Queued<2*Block)
    {
        int16 Samples[Block];
        for(;Queued<3*Block;Queued+=Block)
        {
            Generator.Fill(Scene,Samples,Block);
            Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples),sizeof(Samples));
        }
    }
    if(Fresh)Voice=UGameplayStatics::SpawnSound2D(Owner,Wave,Volume);
    else Voice->SetVolumeMultiplier(Volume);
}
}

struct FNightCanopy
{
    NightCanopy::FScore Score;
    NightCanopy::FCalls Wildlife;
    int32 Seed=0;
    float Heat=0;
};

void UNightSound::Soundscape(const ANightState& Match,bool Field,bool ScoreAllowed,float Windward,float Level,float Duck,float Dt)
{
    if(!Field)
    {
        if(IsValid(Melody))Melody->Stop();
        if(IsValid(Birdsong))Birdsong->Stop();
        Birdsong=nullptr;Melody=nullptr;
        Orchestra.Reset();
        Danger=0.f;
        return;
    }
    if(!Orchestra || Orchestra->Seed!=Match.Seed)
    {
        Orchestra=MakeShared<FNightCanopy>();
        Orchestra->Seed=Match.Seed;
        Orchestra->Score.Draw.State=uint32(Match.Seed)^0xd10be39b;
        Orchestra->Wildlife.Draw.State=uint32(Match.Seed)^0xbba32981;
    }
    auto& O=*Orchestra;
    O.Heat=FMath::Max(Pressure,O.Heat*FMath::Exp(-.56f*Dt));
    Danger*=FMath::Exp(-.22f*Dt);
    NightCanopy::FScene Scene;
    for(int I=0;I<8;++I)Scene.Region[I]=FMath::Clamp(Habitat.Gain[I]/.138f,0.f,1.f);
    Scene.Surf=FMath::SmoothStep(.012f,.071f,Habitat.Ocean);
    Scene.Light=Sky.Daylight;
    Scene.Breeze=Windward;
    Scene.Speed=Focus.IsValid()?float(FMath::Clamp(NightWind::Travel(*Focus.Get()).Size()/1500.,0.,1.)):0.f;
    Scene.Threat=Danger;
    Scene.Heat=O.Heat;
    const bool RadioActive=Station.IsValid() || (IsValid(Broadcast) && Broadcast->IsPlaying());
    const bool PlayScore=NightCanopy::Accompany(ScoreAllowed,RadioActive,MusicGain);
    if(!PlayScore && Melody)
    {
        const auto Draw=O.Score.Draw;
        O.Score={};
        O.Score.Draw=Draw;
    }
    StreamCanopy(this,Melody,O.Score,Scene,PlayScore?.30f*MusicGain*Duck:0.f);
    StreamCanopy(this,Birdsong,O.Wildlife,Scene,.33f*Level);
#if !UE_BUILD_SHIPPING
    if(SilentDevice && FParse::Param(FCommandLine::Get(),TEXT("NightHear")) &&
       FMath::FloorToInt(Clock+Dt)!=FMath::FloorToInt(Clock))
    {
        UE_LOG(LogTemp,Display,TEXT("Island mix %.2f melody %d birds %d radio %d travel %.2f threat %.2f heat %.2f surf %.2f stream %.3f"),
            Clock,int(IsValid(Melody) && Melody->IsPlaying()),int(IsValid(Birdsong) && Birdsong->IsPlaying()),
            int(RadioActive),Scene.Speed,Scene.Threat,Scene.Heat,Scene.Surf,Habitat.Ripples);
    }
#endif
}

void UNightSound::Mix(const ANightPilot& Pilot,const ANightState& Match,float Dt)
{
    NIGHT_TIMED_SCOPE(Sound);
    if(!Pilot.Book || GetWorld()->GetNetMode()==NM_DedicatedServer || !GetWorld()->AllowAudioPlayback())return;
    if(!Active)
    {
        if(!GetWorld()->GetAudioDeviceRaw())return;
        auto Attenuation=[&](float Near,float Span,float Low)
        {
            auto* A=NewObject<USoundAttenuation>(this);
            auto& Setup=A->Attenuation;
            Setup.bAttenuate=true;
            Setup.bSpatialize=true;
            Setup.DistanceAlgorithm=EAttenuationDistanceModel::Linear;
            Setup.AttenuationShape=EAttenuationShape::Sphere;
            Setup.AttenuationShapeExtents=FVector(Near);
            Setup.FalloffDistance=Span;
            Setup.bAttenuateWithLPF=true;
            Setup.LPFRadiusMin=Near+100;
            Setup.LPFRadiusMax=Near+.81f*Span;
            Setup.LPFFrequencyAtMin=18200.f;
            Setup.LPFFrequencyAtMax=Low;
            return A;
        };
        Close=Attenuation(340.f,2040.f,1360.f);
        Street=Attenuation(460.f,9140.f,860.f);
        Horizon=Attenuation(2100.f,91400.f,541.f);
        Street->Attenuation.bEnableLogFrequencyScaling=true;
        Horizon->Attenuation.bEnableLogFrequencyScaling=true;
        Far=Attenuation(620.f,NightRules::ShotRange-620.f,380.f);
        // A single gain curve. Applying another manual inverse-distance
        // multiplier here used to bury reports under the island ambience.
        auto& Field=Far->Attenuation;
        Field.bEnableLogFrequencyScaling=true;
        Field.LPFRadiusMin=1300.f;
        // Roll the crack off well before the audible limit. Keep close
        // shots bright and leave passing rounds on their own short curve.
        Field.LPFRadiusMax=NightRules::ShotRange*.57f;
        Field.LPFFrequencyAtMin=17500.f;
        Field.DistanceAlgorithm=EAttenuationDistanceModel::Custom;
        auto* Curve=Field.CustomAttenuationCurve.GetRichCurve();
        for(const FVector2f Stop : {FVector2f(0,1),FVector2f(.04f,.69f),FVector2f(.18f,.423f),
            FVector2f(.42f,.28f),FVector2f(.80f,.19f),FVector2f(.94f,.134f),FVector2f(1,0)})
            Curve->SetKeyInterpMode(Curve->AddKey(Stop.X,Stop.Y),RCIM_Linear);
        // Steps are gone at the same 24 m as before. They keep more of their
        // treble on the way, which is where one floor differs from another.
        Stride=Attenuation(420.f,1960.f,3400.f);
        Active=true;
        // The front room uses its own music and ambience immediately. Bring
        // in the match cues while the player is choosing a character.
        TArray<FSoftObjectPath> Cues;
        auto Add=[&](const FString& Name)
        {
            Cues.Emplace(FString::Printf(TEXT("/Game/Sound/%s.%s"),*Name,*Name));
        };
        for(const TCHAR* Key:{TEXT("Rush"),TEXT("Anvil"),TEXT("Rubble"),TEXT("Shard"),TEXT("Splinter"),TEXT("Coffer"),
              TEXT("Aloft"),TEXT("Back"),TEXT("Click"),TEXT("Crit"),TEXT("Down"),TEXT("Drink"),
              TEXT("Dust"),TEXT("Focus"),TEXT("Heal"),TEXT("IntoTheMix"),TEXT("Land"),TEXT("LastFerry"),TEXT("LanternA"),TEXT("LanternB"),TEXT("Latch"),
              TEXT("Launch"),TEXT("Metal"),TEXT("Open"),TEXT("Pick"),TEXT("Signal"),TEXT("Pulse"),TEXT("Ready"),TEXT("Slide"),
              TEXT("Swap"),TEXT("Tag"),TEXT("Tap"),TEXT("Trophy"),TEXT("UnderFire"),TEXT("Warning"),
              TEXT("CofferNear"),TEXT("Squall"),TEXT("MotorLow"),TEXT("MotorHigh"),TEXT("TyreRush"),TEXT("MotorBreak"),
              TEXT("MotorBump"),TEXT("MotorOn"),TEXT("MotorOff"),TEXT("Handhold"),TEXT("VaultTop"),TEXT("WindBack"),
              TEXT("WoodTick"),TEXT("GlassTick"),TEXT("MasonTick"),TEXT("SoftTick"),
              TEXT("WardTap"),TEXT("WardCrack"),TEXT("HealthHit"),TEXT("NovaOut"),TEXT("GoldRise"),
              TEXT("FellWood"),TEXT("FellReed"),TEXT("FellSalt"),TEXT("FellCap")})Add(Key);
        for(int Slot=0;Slot<5;++Slot)
        {
            for(const TCHAR* Prefix:{TEXT("Distant"),TEXT("Shot")})Add(FString(Prefix)+FString::FromInt(Slot));
            for(const TCHAR* Tail:{TEXT("B"),TEXT("C")})Add(FString::Printf(TEXT("Shot%d%s"),Slot,Tail));
            for(const TCHAR* Prefix:NightFootfall::Shoes)Add(FString(Prefix)+FString::FromInt(Slot));
            for(int I=0;I<NightFootfall::Count;++I)
            {
                Add(FString::Printf(TEXT("%s%d"),NightFootfall::Name(I),Slot));
                Add(FString::Printf(TEXT("Walk%s%d"),NightFootfall::Name(I),Slot));
                if(Slot<3)Add(FString::Printf(TEXT("%sDrop%d"),NightFootfall::Name(I),Slot));
                if(!Slot)
                {
                    Add(FString::Printf(TEXT("Slide%s"),NightFootfall::Name(I)));
                    Add(FString::Printf(TEXT("Glide%s"),NightFootfall::Name(I)));
                }
            }
            if(Slot<3)Add(FString::Printf(TEXT("Weight%d"),Slot));
        }
        Add(TEXT("Brook"));
        for(const TCHAR* Song:NightRadio::Songs)Add(Song);
#define NIGHT_CUE(Name, Channels, Length) Add(TEXT(#Name));
#include "NightSoundBank.inl"
#undef NIGHT_CUE
        for(int I=0;I<8;++I)Add(FString::Printf(TEXT("Vale%d"),I));
        Warmup=UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Cues));
#if !UE_BUILD_SHIPPING
        SilentDevice=FParse::Param(FCommandLine::Get(),TEXT("DeterministicAudio"));
        if(SilentDevice && !FParse::Param(FCommandLine::Get(),TEXT("NightClosing")) && FParse::Value(FCommandLine::Get(),TEXT("NightBounce="),Bounce))
        {
            for(const auto& C:Bounce)if(!FChar::IsAlnum(C)){Bounce.Empty();break;}
            if(!Bounce.IsEmpty() && Bounce.Len()<=32)
            {
                RecordingSeconds=8.f;
                FParse::Value(FCommandLine::Get(),TEXT("NightListen="),RecordingSeconds);
                // The island can take almost fifteen minutes to play
                // through at normal speed. Reserve the long mix only in
                // the isolated offscreen match recorder.
                const bool Round=FParse::Param(FCommandLine::Get(),TEXT("NightRoundFilm")) &&
                    FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")) &&
                    FParse::Param(FCommandLine::Get(),TEXT("NightSandbox"));
                RecordingSeconds=FMath::Clamp(RecordingSeconds,1.f,Round?1100.f:150.f);
                UAudioMixerBlueprintLibrary::StartRecordingOutput(GetWorld(),RecordingSeconds+.5f);
                UE_LOG(LogTemp,Display,TEXT("Night mixer recording %s %.2fs"),*Bounce,RecordingSeconds);
            }
        }
#endif
    }
    MusicGain=FMath::Clamp(Pilot.Book->Music,0.f,1.f);
    MenuGain=FMath::Clamp(Pilot.Book->Volume,0.f,1.f);
    const bool Report=Pilot.ReportOpen();
    if(Report && !ReportMuted)
    {
        // Silence even the running tails of offscreen guns, steps and weather.
        // Leave the results sting and navigation on separate controls.
        for(const auto& Weak:FieldVoices)if(auto* Voice=Weak.Get())Voice->FadeOut(.065f,0.f);
        FieldVoices.Reset();
        RailLevel=Pressure=0.f;
        RollAt=-1.;
    }
    ReportMuted=Report;
    EffectsGain=Report?0.f:MenuGain;
    if(Match.Phase!=ENightPhase::Results)HeardFinalShot=false;
    if(!HeardFinalShot && Match.ReplayAge()>=0.f && Pilot.ShowingBurst() && !Pilot.HostingOnly)
    {
        HeardFinalShot=true;
        const float Seek=1.08f-Match.FinalShot.SlowSeconds()+Match.ReplayAge();
        if(EffectsGain>.0005f && Seek<1.16f)if(auto* Cue=Load("LastRound"))
        {
            if(auto* Voice=UGameplayStatics::CreateSound2D(this,Cue,.76f*EffectsGain))
            {
                Remember(Voice);
                Voice->FadeIn(.014f,1.f,FMath::Max(0.f,Seek));
            }
        }
    }
    if(IsValid(Blender) && Blender->IsPlaying())
    {
        if(GetWorld()->GetTimeSeconds()-LastBlend>FMath::Max(.12f,2.5f*Dt))
        {
            Blender->FadeOut(.08f,0.f);
            Blender=nullptr;
        }
        else Blender->SetVolumeMultiplier(.56f*EffectsGain);
    }
    auto* Watching=Pilot.HostingOnly || Report?nullptr:Pilot.Viewing();
    const bool Switched=Focus.Get()!=Watching;
    if(Switched)Danger=0.f;
    Focus=Watching;
    // A free spectator camera still has a position in the world. Keep
    // nearby breaks spatial, including a collapse with no instigator.
    const auto* Target=IsValid(Watching)?nullptr:Cast<ACameraActor>(Pilot.GetViewTarget());
    CameraEar=!Report && !Pilot.HostingOnly && Target && Match.Phase==ENightPhase::Battle;
    if(Watching)Ear=Watching->GetActorLocation();
    else if(CameraEar)Ear=Target->GetActorLocation();
    // A spectator has a live ear before the field HUD opens. This includes
    // a camera following an unpossessed traversal character.
    const bool InPlay=CameraEar || Pilot.Screen==ENightScreen::Field ||
        (IsValid(Watching) && Match.Phase==ENightPhase::Battle);
    const bool Results=Pilot.Screen==ENightScreen::Result && Pilot.Position>0;
    Advance(Dt,InPlay && !Results && (CameraEar || IsValid(Watching)),Switched);
    const bool Stage=Pilot.Screen==ENightScreen::Studio;
    const bool Counting=Match.Phase==ENightPhase::Countdown;
    // Count the listener’s side only in the final few. All fighter pawns
    // are always relevant. A down is still in play, an ambulance can take
    // the match back out of the duel, and a local result ends the cue.
    int Opponents=0;
    if(InPlay && !Results && !Match.Practice && Match.Phase==ENightPhase::Battle &&
       Match.Alive>=2 && Match.Alive<=6 && IsValid(Watching) && Watching->Alive())
    {
        int Friends=1;
        if(!Watching->Bot)for(TActorIterator<ANightFighter> It(GetWorld());It;++It)
            if(*It!=Watching && !It->Bot && It->Alive() && Match.Squad(Watching->User,It->User))++Friends;
        Opponents=Match.Alive-Friends;
    }
    const bool High=Opponents==2;
    const int Take=Opponents==1?(Match.Seed&1):INDEX_NONE;
    const float Listen=Pilot.Modal!=ENightPopup::None?.72f:1.f;
    const float Main=InPlay || Counting || Results?0.f:Stage?.153f:.414f;
    const bool Flying=InPlay && IsValid(Watching) && Watching->Gliding;
    // A dedicated capture of the island should start in silence during loading.
#if !UE_BUILD_SHIPPING
    const bool PreviewIsland=SilentDevice && FParse::Param(FCommandLine::Get(),TEXT("NightHear")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightSandbox"));
#else
    constexpr bool PreviewIsland=false;
#endif
    Lobby(*Pilot.Book,PreviewIsland?0.f:Main*MusicGain*Listen,Dt);
    Radio(Match,InPlay && !Results && !Report && !Pilot.HostingOnly && (Watching || CameraEar)
        && (Match.Phase==ENightPhase::Battle || Match.Phase==ENightPhase::Drop),MusicGain*Listen);
    Bed("LastFerry",Heat,High?.31f*MusicGain*Listen:0.f,High?1.8f:5.f,Dt);
    Bed("LanternA",Lantern[0],Take==0?.36f*MusicGain*Listen:0.f,Take==0?3.7f:6.4f,Dt);
    Bed("LanternB",Lantern[1],Take==1?.36f*MusicGain*Listen:0.f,Take==1?3.7f:6.4f,Dt);
#if !UE_BUILD_SHIPPING
    if(SilentDevice && FParse::Param(FCommandLine::Get(),TEXT("NightClosing")) &&
       FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))
    {
        if(High && Bounce.IsEmpty())
        {
            FString File;
            if(FParse::Value(FCommandLine::Get(),TEXT("NightBounce="),File) && !File.IsEmpty() && File.Len()<=32 &&
                Algo::AllOf(File,[](TCHAR Ch){return FChar::IsAlnum(Ch);}))
            {
                Bounce=File;
                Clock=0.f;
                RecordingSeconds=11.6f;
                UAudioMixerBlueprintLibrary::StartRecordingOutput(GetWorld(),14.f);
                UE_LOG(LogTemp,Display,TEXT("Night closing music started"));
            }
        }
        if(RecordingSeconds>0 && (High || Take>=0))
        {
            const FName Cue=High?TEXT("LastFerry"):Take?TEXT("LanternB"):TEXT("LanternA");
            const auto& Voice=Loops.FindRef(Cue);
            const float Level=High?Heat:Lantern[Take];
            static int LastCue=-1;
            if(LastCue!=Opponents && Level>.08f && IsValid(Voice) && Voice->IsPlaying())
            {
                LastCue=Opponents;
                UE_LOG(LogTemp,Display,TEXT("Night closing heard %s after %.3f s at %.3f"),*Cue.ToString(),Clock,Level);
            }
        }
        if(Results && RecordingSeconds>0.f)FinishBounce();
    }
#endif
    // One attack on contact, then crossfade the two materials under the
    // player. A long descent can cross a trail, a meadow and a snow shelf.
    // Release departed materials even if the slide or spectator view ended.
    const float Phase=InPlay && IsValid(Watching) && Watching->Alive()?Watching->SlideProgress():-1.f;
    if(GlideSource.Get()!=Watching || Phase<0.f)
    {
        GlideSource=Watching;
        GlideAge=ToSample=0.f;
    }
    if(Phase>=0.f)GlideAge+=Dt;
    if((Phase>=0.f && GlideAge>.48f) || Dragging)
    {
        const bool Rubbing=Phase>=0.f && GlideAge>.48f;
        const float Speed=Rubbing?float(Watching->GetVelocity().Size2D()):0.f;
        const float ContactLevel=EffectsGain*FMath::SmoothStep(.48f,.78f,GlideAge)*
            (1.f-FMath::SmoothStep(.675f,.98f,Phase))*FMath::Clamp(Speed/920.f,.31f,1.f);
        if(Rubbing && (ToSample-=Dt)<=0.f)
        {
            const auto* Move=Watching->GetCharacterMovement();
            SlideFloor=Feet.Read(*Watching,Move->GetActorFeetLocation(),Move->CurrentFloor.HitResult);
            ToSample=.105f;
        }
        Dragging=false;
        for(int I=0;I<NightFootfall::Count;++I)
        {
            float& Level=SlideLayers[I];
            const float Share=I==SlideFloor.First?SlideFloor.Primary:I==SlideFloor.Second?SlideFloor.Secondary:0.f;
            const float Amount=Rubbing?ContactLevel*Share*.31f:0.f;
            if(Level<=0.f && Amount<=.0003f)continue;
            const FName Id(*FString::Printf(TEXT("Glide%s"),NightFootfall::Name(I)));
            Bed(Id,Level,Amount>.0003f?Amount:0.f,Rubbing?13.f:27.f,Dt);
            Dragging|=Level>0.f;
            if(auto* Handle=Loops.Find(Id);Handle && IsValid(Handle->Get()))
                Handle->Get()->SetPitchMultiplier(.746f+.32f*FMath::Clamp(Speed/925.f,0.f,1.f));
        }
    }
    const bool Roaming=InPlay && (CameraEar || IsValid(Watching)) && Match.Island && Match.Island->Ready();
    if(!Roaming)
    {
        Habitat={};
        Sky={};
        Shelter=0.f;
        NextSample=0.f;
    }
    else if((NextSample-=Dt)<=0.f)
    {
        // Check shelter a few times a second. Knocking the ceiling out opens
        // the room to birdsong without any explicit room state.
        NextSample=.125f;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NightShelter),false,Watching);
        // Sample a narrow cone, so a thin eave or the slit in the observatory
        // dome contributes only its share of the sky. Ignore upright walls.
        int Covered=0;
        if(!Flying)
        {
            auto UnderCover=[&](FVector Offset)
            {
                FHitResult Roof;
                if(!GetWorld()->LineTraceSingleByChannel(Roof,Ear,Ear+Offset,ECC_Visibility,Query) ||
                   Roof.ImpactNormal.Z>=-.22)return false;
                if(Roof.GetActor()==Match.Island.Get())return true;
                if(const auto* Place=Cast<ANightEvent>(Roof.GetActor()))
                    return Place->Kind==ENightEvent::Station || Place->Kind==ENightEvent::Garage ||
                        Place->Kind==ENightEvent::Cavern || Place->Kind==ENightEvent::Bridge;
                return false;
            };
            if(UnderCover(FVector(0.,0.,1320.)))++Covered;
            for(int I=0;I<6;++I)
            {
                const double A=I*(PI/3.);
                if(UnderCover(FVector(336.*FMath::Cos(A),336.*FMath::Sin(A),1275.)))++Covered;
            }
        }
        Shelter=FMath::SmoothStep(0.f,6.f,float(Covered));
        Sky=NightWeather::At(GetWorld(),Ear);
        Habitat=NightHabitat::Sample(Ear,Shelter);
#if !UE_BUILD_SHIPPING
        if(RecordingSeconds>0.f)
        {
            float Energy=0.f;
            for(float Amount:Habitat.Gain)Energy+=Amount*Amount;
            UE_LOG(LogTemp,Display,TEXT("Night pasture %.3f %d %d %.6f %.6f"),Clock,
                NightReach::Climate(FVector2D(Ear)).Region(),Covered,FMath::Sqrt(Energy),Habitat.Ocean);
        }
#endif
    }
    // The harbour backdrop is silent. Fade out the world loop on return,
    // even if the field camera survives the transition for a frame.
    const bool Coast=Roaming && (Match.Phase==ENightPhase::Drop || Match.Phase==ENightPhase::Battle);
    const float Surf=Coast?Habitat.Ocean:0.f;
    const float Wall=Roaming?GetWorld()->GetSubsystem<UNightSquall>()->RainLevel():0.f;
    const float Weather=FMath::Max(Wall,.78f*Sky.Cloud());
    const float Atmosphere=EffectsGain*(1.f-.46f*Pressure);
    // Use a quiet swell of the existing wind loop as each band sweeps
    // the grass. Keep the glider mix intact and duck it under gunfire.
    const float Breeze=Coast && !Flying?float(NightWind::At(*GetWorld(),FVector2D(Ear)).Strength):0.f;
    // Cars, cables and gliders already have a dedicated rush. Let sprints,
    // slides and berry launches swell the same outdoor bed without stacking it.
    const float Pass=Coast && !Flying && IsValid(Watching) && !Watching->Ride && !Watching->Zipline()?
        float(NightWind::Rush(NightWind::Travel(*Watching).Size())):0.f;
    const float Airflow=FMath::Max(.112f*Breeze,.165f*Pass);
    Bed("Aloft",Wind,Flying?.296f*EffectsGain:Airflow*Atmosphere*(1.f-Shelter)*(1.f-Weather),4.3f,Dt);
    Landscape(Match,Dt,Roaming,Wall);
    Bed("Shoreline",Ocean,Surf*Atmosphere*(1.f-.38f*Weather),Coast?2.4f:36.f,Dt);
#if !UE_BUILD_SHIPPING
    if(RecordingSeconds>0.f && Clock<1.f && Clock+Dt>=1.f)
        UE_LOG(LogTemp,Display,TEXT("Night mix at one second coast=%d shoreline=%.6f voice=%d music=%.6f"),
               int(Coast),Ocean,int(IsValid(Loops.FindRef(FName("Shoreline")).Get())),Hook);
#endif
    Bed("Brook",Stream,Habitat.Ripples*Atmosphere*(1.f-.73f*Weather),3.7f,Dt);
    static const FName Air[]={TEXT("Vale0"),TEXT("Vale1"),TEXT("Vale2"),TEXT("Vale3"),
        TEXT("Vale4"),TEXT("Vale5"),TEXT("Vale6"),TEXT("Vale7")};
    for(int I=0;I<UE_ARRAY_COUNT(Air);++I)
    {
        const float Level=Habitat.Gain[I]*Atmosphere*(1.f-.67f*Weather)*(.39f+.61f*Sky.Daylight);
        if(Level>.0008f || Countryside[I]>0.f)
            Bed(Air[I],Countryside[I],Level>.0008f?Level:0.f,3.15f,Dt);
    }
    Soundscape(Match,Coast && !Report && !Results,!High && Take==INDEX_NONE && Heat<.001f &&
        Lantern[0]+Lantern[1]+Hook<.002f,Breeze,Atmosphere*(1.f-.77f*Weather),Listen,Dt);
    if(Results && !Pilot.ShowingBurst() && LastPlace!=Pilot.Position)
    {
        LastPlace=Pilot.Position;
        Play(Pilot.Position==1?"Trophy":"IntoTheMix",.782f,1.f,true);
    }
    if(Pilot.Position==0)LastPlace=0;
    if(InPlay && IsValid(Watching))
    {
        const auto Circle=Match.Circle();
        bool Outside=!Circle.Contains(Watching->GetActorLocation()) && Match.Phase==ENightPhase::Battle;
        if(!Out && Outside)Play("Warning",.235f);
        const int PhaseKey=2*Circle.Stage+int(Circle.Moving);
        if(LastStage>=0 && LastStage!=PhaseKey)Play("Pulse",.223f);
        LastStage=PhaseKey;
        Out=Outside;
    }
    else {LastStage=-1; Out=false;}
    if(Counting && Match.Elapsed()>=0)
    {
        int Count=FMath::FloorToInt(Match.Elapsed());
        if(Count!=LastCount && Count<6)
        {
            Play("Pulse",.26f,1.f+.073f*Count);
            LastCount=Count;
        }
    }
    else LastCount=-1;
#if !UE_BUILD_SHIPPING
    if(RecordingSeconds>0 && (Clock+=Dt)>=RecordingSeconds)FinishBounce();
#endif
}

#if !UE_BUILD_SHIPPING
bool UNightSound::PlayingScore() const
{
    return IsValid(Melody) && Melody->IsPlaying();
}
bool UNightSound::PlayingRadio(int Expected) const
{
    return IsValid(Broadcast) && Broadcast->IsPlaying() && (Expected==INDEX_NONE || Expected==StationTrack);
}
void UNightSound::FinishBounce()
{
    if(RecordingSeconds>0)
    {
        UAudioMixerBlueprintLibrary::StopRecordingOutput(GetWorld(),EAudioRecordingExportType::WavFile,Bounce,FString());
        RecordingSeconds=-1.f;
        UE_LOG(LogTemp,Display,TEXT("Night mixer finished %s at %.3fs"),*Bounce,Clock);
    }
}
#endif

void UNightSound::Remember(UAudioComponent* Voice)
{
    if(!Voice)return;
    if(FieldVoices.Num()>=80)
        FieldVoices.RemoveAllSwap([](const TWeakObjectPtr<UAudioComponent>& V){return !V.IsValid() || !V->IsPlaying();});
    FieldVoices.Add(Voice);
}

void UNightSound::Play(FName Key,float Gain,float Pitch,bool Music)
{
    if(!Music && !Focus.IsValid() && !CameraEar)
    {
        if(Key=="Click")Key="PanelIn";
        else if(Key=="Back")Key="PanelOut";
    }
    const bool Navigation=Key=="PanelIn" || Key=="PanelOut" || Key=="Click" || Key=="Tap" || Key=="Back";
    const float Level=Gain*(Music?MusicGain:Navigation?MenuGain:EffectsGain);
    if(Active && Level>.0005f)if(auto* Sound=Load(Key))
    {
        if(Music || Navigation || (!CameraEar && !Focus.IsValid()))
            UGameplayStatics::PlaySound2D(this,Sound,Level,Pitch);
        else Remember(UGameplayStatics::SpawnSound2D(this,Sound,Level,Pitch));
    }
}

void UNightSound::Range(FVector Point,FName Key,float Gain,float Pitch,bool LongRange,bool Covered)
{
    float D=(Point-Ear).Size();
    if(Gain*EffectsGain<.0005f || D>(LongRange?NightRules::ShotRange:2380.f))return;
    if(auto* Sound=Load(Key))
    {
        // A close wall damps the direct attack most. Keep the amount stable
        // across the dry / distant crossfade before the listener's own roof
        // takes over. End the transition before the last line test at 220 m.
        float Block=Covered?1.f:0.f;
        if(LongRange)
        {
            Block*=1.f-.42f*FMath::SmoothStep(1100.f,4050.f,D);
            Block=FMath::Lerp(Block,.52f*Shelter,FMath::SmoothStep(12400.f,21700.f,D));
        }
        const float Trim=(1.f-.37f*Block)*(LongRange?1.f:1.f/(1.f+D/1754.f));
        auto* Voice=UGameplayStatics::SpawnSoundAtLocation(this,Sound,Point,FRotator::ZeroRotator,
            Gain*Trim*EffectsGain,Pitch,0.f,LongRange?Far.Get():Close.Get());
        Remember(Voice);
        if(Voice && Block>.001f)
        {
            Voice->SetLowPassFilterFrequency(1290.f*FMath::Pow(17500.f/1290.f,1.f-Block));
            Voice->SetLowPassFilterEnabled(true);
        }
    }
}

void UNightSound::At(const ANightFighter* Source,FName Key,FVector Point,float Gain,float Pitch)
{
    if(!Active || EffectsGain<=.0005f || (!CameraEar && !Focus.IsValid()))return;
    if(Source && Source->Gun>=0 && Source->Gun<NightRules::Ammo)
    {
        // Keep the animation's contact timing, even during a cancelled reload.
        const TCHAR* Part=Key=="Open"?TEXT("Pull"):Key=="Latch"?TEXT("Seat"):Key=="Slide"?TEXT("Rack"):nullptr;
        if(Part)
        {
            Key=FName(*FString::Printf(TEXT("Ammo%s%d"),Part,Source->Gun));
            Pitch=1.f+(Pitch-1.f)*.32f;
        }
    }
    if(Source && Source==Focus.Get())
    {
        if(Key=="WardCrack" || Key=="WardTap" || Key=="HealthHit")
        {
            Pressure=FMath::Max(Pressure,Key=="WardCrack"?1.f:.77f);
            const FVector Side=Point-Ear;
            if(Side.SizeSquared2D()>36.)
            {
                Range(Pan(Side),Key,Gain,Pitch,false);
                return;
            }
        }
        Play(Key,Gain,Pitch);
    }
    else if(FVector::DistSquared(Point,Ear)<2380.*2380.)
        Range(Point,Key,Gain*.965f,Pitch,false,Muffled(Ear,Point));
}

void UNightSound::SlideStart(const ANightFighter& Source)
{
    if(!Active || EffectsGain<=.0005f || (!CameraEar && !Focus.IsValid()))return;
    const auto* Move=Source.GetCharacterMovement();
    const FVector Point=Move->GetActorFeetLocation();
    if(&Source!=Focus.Get() && FVector::DistSquared(Point,Ear)>2380.*2380.)return;
    const auto Floor=Feet.Read(Source,Point,Move->CurrentFloor.HitResult);
    const float Pitch=FMath::Clamp(.82f+float(Source.GetVelocity().Size2D())*.00027f,.89f,1.12f);
    auto Sound=[&](int Index,float Share)
    {
        const FName Key(*FString::Printf(TEXT("Slide%s"),NightFootfall::Name(Index)));
        At(&Source,Key,Source.GetActorLocation(),.47f*Share,Pitch);
#if !UE_BUILD_SHIPPING
        if(RecordingSeconds>0.f && &Source==Focus.Get())
            UE_LOG(LogTemp,Display,TEXT("Night slide %.6f %s %.6f %.4f"),Clock,*Key.ToString(),Pitch,Share);
#endif
    };
    Sound(Floor.First,Floor.Primary);
    if(Floor.Secondary>=.02f)Sound(Floor.Second,Floor.Secondary);
}

void UNightSound::Footstep(const ANightFighter* Source,FName Voice,FVector Point,float Gain,float Pitch,uint32 Step,bool Walking)
{
    if(!Active || (!CameraEar && !Focus.IsValid()) || EffectsGain<=.0005f || !Source)return;
    const bool Own=Source==Focus.Get();
    if(!Own && FVector::DistSquared(Point,Ear)>2380.*2380.)return;
    // Respond only to an audible contact, never to a roster distance query.
    if(!Own && Focus.IsValid() && Gain>.01f)
        if(const auto* State=GetWorld()->GetGameState<ANightState>();State && !State->Squad(Source->User,Focus->User))
            Danger=FMath::Max(Danger,.76f*(1.f-float(FMath::SmoothStep(400.,2380.,FVector::Dist(Point,Ear)))));
    const auto Ground=Feet.Read(*Source,Point,Source->GetCharacterMovement()->CurrentFloor.HitResult);
    // Five rolls of a foot, never the same one twice running. Every layer of a
    // step shares the roll and the pitch, so heel, ball and toe land once even
    // on mixed ground. That timing is in the waves and owes nothing to the frame.
    const int Take=(Step*3u+Step/5u)%5u;
    FString Sole=FString::Printf(TEXT("%s%d"),NightFootfall::Shoe(Voice,Ground.Hard),Take);
    // The same roll selects a shoe, a surface and a gait. Do not change
    // the size pitch or add a second contact when the surface changes.
    const auto Floor=[&](int Id)
    {
        return FString::Printf(TEXT("%s%s%d"),Walking?TEXT("Walk"):TEXT(""),NightFootfall::Name(Id),Take);
    };
    const FString First=Floor(Ground.First),Second=Floor(Ground.Second);
    // The recorded takes are about 2 dB quieter over an equal time window.
    const float Level=Gain*2.68f*((Step&1u)?1.f:.93f);
    const float ByShoe=Level*(Own?.883f:.70f),ByFloor=Level*(Own?.62f:.80f);
    Contact(Source,Sole,Point,ByShoe,Pitch);
    Contact(Source,First,Point,ByFloor*Ground.Primary,Pitch);
    if(Ground.Secondary>=.02f)Contact(Source,Second,Point,ByFloor*Ground.Secondary,Pitch);
#if !UE_BUILD_SHIPPING
    if(RecordingSeconds>0.f && Own)
        UE_LOG(LogTemp,Display,TEXT("Night footstep %.6f %s %.6f %s %.4f %s %.4f"),Clock,
            *Sole,Pitch,*First,Ground.Primary,*Second,Ground.Secondary);
#endif
}

void UNightSound::Landing(const ANightFighter* Source,const FHitResult& Hit)
{
    if(!Active || (!CameraEar && !Focus.IsValid()) || EffectsGain<=.0005f || !Source)return;
    const FVector Point=Hit.ImpactPoint;
    if(Source!=Focus.Get() && FVector::DistSquared(Point,Ear)>2380.*2380.)return;
    const auto Ground=Feet.Read(*Source,Point,Hit);
    const uint32 Turn=++Arrivals;
    const int Take=int(Turn%3u);
    const FString First=FString::Printf(TEXT("%sDrop%d"),NightFootfall::Name(Ground.First),Take);
    if(!Load(FName(*First)))
    {
        At(Source,"Land",Point,.37f);
        return;
    }
    // A jump ends at five metres a second and a drop from the eaves at twelve.
    // Off a kerb it is little more than a step.
    const float Fall=float(FMath::Abs(Source->GetVelocity().Z));
    const float Force=FMath::Lerp(.42f,1.f,FMath::Clamp((Fall-180.f)/1070.f,0.f,1.f));
    FRandomStream Vary(int32(Turn*1097u+uint32(Source->RoamSeed)));
    const float Pitch=Vary.FRandRange(.94f,1.06f)*FMath::Lerp(1.07f,.95f,Force);
    // Four paws or eight arms bring down less at once than two boots.
    const auto* Performer=Source->Body.Get();
    const bool Light=Performer && Performer->Rig && !Performer->Rig->IsHuman();
    Contact(Source,FString::Printf(TEXT("Weight%d"),Take),Point,Force*(Light?.6f:.8f),Pitch*(Light?1.17f:1.f));
    Contact(Source,First,Point,.72f*Force*Ground.Primary,Pitch);
    if(Force>.57f && !Light)
        Contact(Source,TEXT("GearLand"),Point,.27f*Force,Pitch);
    if(Ground.Secondary>.25f)
        Contact(Source,FString::Printf(TEXT("%sDrop%d"),NightFootfall::Name(Ground.Second),Take),Point,.72f*Force*Ground.Secondary,Pitch);
#if !UE_BUILD_SHIPPING
    if(RecordingSeconds>0.f && Source==Focus.Get())
        UE_LOG(LogTemp,Display,TEXT("Night landing %.6f %s %.4f at %.1f cm/s"),Clock,*First,Ground.Primary,Fall);
#endif
}

// One layer of a step. Our own are in the middle of the head. Everyone else's
// come from where they stand.
void UNightSound::Contact(const ANightFighter* Source,const FString& Wave,FVector Point,float Gain,float Pitch)
{
    const FName Key(*Wave);
    if(Source==Focus.Get())
    {
        Play(Key,Gain,Pitch);
        return;
    }
    if(auto* Sound=Load(Key))
    {
        const bool Covered=Muffled(Ear,Point+FVector(0.,0.,42.));
        const float Trim=(Covered?.62f:.965f)/(1.f+float((Point-Ear).Size())/1754.f);
        auto* Voice=UGameplayStatics::SpawnSoundAtLocation(this,Sound,Point,FRotator::ZeroRotator,
            Gain*Trim*EffectsGain,Pitch,0.f,Stride.Get());
        Remember(Voice);
        if(Voice && Covered)
        {
            Voice->SetLowPassFilterFrequency(1940.f);
            Voice->SetLowPassFilterEnabled(true);
        }
    }
}

void UNightSound::Impact(FVector Impact,ENightStrike Contact,int Seed)
{
    if(!Active || (!CameraEar && !Focus.IsValid()) || EffectsGain<.0005f)return;
    const int Index=Trails.IndexOfByPredicate([&](const FReport& R){return R.Seed==Seed;});
    if(Index!=INDEX_NONE)
    {
        if(Contact!=ENightStrike::Body || FVector::DistSquared(Ear,Impact)>200.*200.)
            Passing(Trails[Index],&Impact);
        Trails.RemoveAtSwap(Index,1,EAllowShrinking::No);
    }
    FRandomStream Variations(Seed);
    // Panel damage already plays the surface-specific strike or break
    // for the whole group. Never layer a second ricochet over that sound.
    if(Contact==ENightStrike::Metal || Contact==ENightStrike::Dirt)
        Range(Impact,Contact==ENightStrike::Metal?"Metal":"Dust",.275f,Variations.FRandRange(.86f,1.12f),false);
}

void UNightSound::Blend(float Seconds)
{
    // Start at the picture if the first reveal frame was late. Several Slate
    // paint passes can see exactly the same animation clock.
    if(!Active || Seconds<0.f || Seconds>2.44f)return;
    const double Now=GetWorld()->GetTimeSeconds();
    const bool Reveal=BlendClock<0.f || Seconds+.1f<BlendClock || (Now-LastBlend>.65 && Seconds<.25f);
    LastBlend=Now;
    BlendClock=Seconds;
    if(!Reveal || EffectsGain<=.0005f)return;
    if(IsValid(Blender))Blender->Stop();
    if(auto* Sound=Load(TEXT("BlenderSpin")))
        Blender=UGameplayStatics::SpawnSound2D(this,Sound,.56f*EffectsGain,1.f,Seconds);
}

void UNightSound::Deinitialize()
{
    if(IsValid(Railway))Railway->Stop();
    Railway=nullptr;
    if(IsValid(Blender))Blender->Stop();
    Blender=nullptr;
    for(auto& Pair:Loops)if(IsValid(Pair.Value))Pair.Value->Stop();
    Loops.Reset();
    if(IsValid(Broadcast))Broadcast->Stop();
    Broadcast=nullptr;
    if(IsValid(Melody))Melody->Stop();
    if(IsValid(Birdsong))Birdsong->Stop();
    Birdsong=nullptr;Melody=nullptr;
    Orchestra.Reset();
    Radios.Reset();
    Warmup.Reset();
    Sounds.Reset();
    Active=false;
    Super::Deinitialize();
}
