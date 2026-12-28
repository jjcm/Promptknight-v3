#include "NightSound.h"
#include "Algo/AllOf.h"
#include "NightSquall.h"
#include "NightPilot.h"
#include "Camera/CameraActor.h"
#include "NightFighter.h"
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

void UNightSound::Mix(const ANightPilot& Pilot,const ANightState& Match,float Dt)
{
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
        Far=Attenuation(620.f,NightRules::ShotRange-620.f,650.f);
        // A single gain curve. Applying another manual inverse-distance
        // multiplier here used to bury reports under the island ambience.
        auto& Field=Far->Attenuation;
        Field.bEnableLogFrequencyScaling=true;
        Field.LPFRadiusMin=1300.f;
        Field.LPFRadiusMax=NightRules::ShotRange*.86f;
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
              TEXT("Launch"),TEXT("Metal"),TEXT("Open"),TEXT("Pick"),TEXT("Pulse"),TEXT("Ready"),TEXT("Slide"),
              TEXT("Swap"),TEXT("Tag"),TEXT("Tap"),TEXT("Trophy"),TEXT("UnderFire"),TEXT("Warning"),
              TEXT("CofferNear"),TEXT("Squall"),TEXT("MotorLow"),TEXT("MotorHigh"),TEXT("TyreRush"),TEXT("MotorBreak"),
              TEXT("MotorBump"),TEXT("MotorOn"),TEXT("MotorOff"),TEXT("Handhold"),TEXT("VaultTop"),TEXT("WindBack"),
              TEXT("PowerSlide"),TEXT("PowderGlide"),TEXT("TrailGlide"),TEXT("WoodTick"),TEXT("GlassTick"),TEXT("MasonTick"),TEXT("SoftTick"),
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
                if(Slot<3)Add(FString::Printf(TEXT("%sDrop%d"),NightFootfall::Name(I),Slot));
            }
            if(Slot<3)Add(FString::Printf(TEXT("Weight%d"),Slot));
        }
        Add(TEXT("Brook"));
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
    EffectsGain=FMath::Clamp(Pilot.Book->Volume,0.f,1.f);
    auto* Watching=Pilot.Viewing();
    Focus=Watching;
    // A free spectator camera still has a position in the world. Keep
    // nearby breaks spatial, including a collapse with no instigator.
    const auto* Target=IsValid(Watching)?nullptr:Cast<ACameraActor>(Pilot.GetViewTarget());
    CameraEar=Target && Match.Phase==ENightPhase::Battle;
    if(Watching)Ear=Watching->GetActorLocation();
    else if(CameraEar)Ear=Target->GetActorLocation();
    // A spectator has a live ear before the field HUD opens. This includes
    // a camera following an unpossessed traversal character.
    const bool InPlay=CameraEar || Pilot.Screen==ENightScreen::Field ||
        (IsValid(Watching) && Match.Phase==ENightPhase::Battle);
    const bool Results=Pilot.Screen==ENightScreen::Result && Pilot.Position>0;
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
    Bed("HouseLights",Hook,Main*MusicGain*Listen,Main>Hook?2.3f:5.9f,Dt);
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
    Bed("Aloft",Wind,Flying?.296f*EffectsGain:0.f,4.3f,Dt);
    // Carry the contact underneath the attack on the long downhill
    // hold. A short slide has already left this part of the take.
    const float Phase=InPlay && IsValid(Watching) && Watching->Alive()?Watching->SlideProgress():-1.f;
    if(GlideSource.Get()!=Watching || Phase<0.f)
    {
        GlideSource=Watching;
        GlideAge=0.f;
        ToSample=0.f;
    }
    if(Phase>=0.f)GlideAge+=Dt;
    if((Phase>=0.f && GlideAge>.48f) || SnowDrag>0.f || EarthDrag>0.f)
    {
        const float Speed=Phase<0.f?0.f:float(Watching->GetVelocity().Size2D());
        const float ContactLevel=EffectsGain*FMath::SmoothStep(.48f,.78f,GlideAge)*
            (1.f-FMath::SmoothStep(.675f,.98f,Phase))*FMath::Clamp(Speed/920.f,.31f,1.f);
        if(Phase>=0.f && (ToSample-=Dt)<=0.f)
        {
            const auto* FeetMove=Watching->GetCharacterMovement();
            const auto ContactPatch=Feet.Read(*Watching,FeetMove->GetActorFeetLocation(),FeetMove->CurrentFloor.HitResult);
            Frozen=ContactPatch.First==NightFootfall::Frost?ContactPatch.Primary:ContactPatch.Second==NightFootfall::Frost?ContactPatch.Secondary:0.f;
            ToSample=.121f;
        }
        const float Powder=Phase<0.f?0.f:ContactLevel*Frozen*.285f;
        const float Earth=Phase<0.f?0.f:ContactLevel*FMath::Sqrt(FMath::Max(0.f,1.f-Frozen*Frozen))*.281f;
        auto Scrape=[&](FName Id,float& Level,float Amount)
        {
            if(Level<=0.f && Amount<=.0003f)return;
            Bed(Id,Level,Amount>.0003f?Amount:0.f,Phase>=0.f?13.f:27.f,Dt);
            if(auto* Handle=Loops.Find(Id); Handle && IsValid(Handle->Get()))
                Handle->Get()->SetPitchMultiplier(.746f+.32f*FMath::Clamp(Speed/925.f,0.f,1.f));
        };
        Scrape("PowderGlide",SnowDrag,Powder);
        Scrape("TrailGlide",EarthDrag,Earth);
    }
    const bool Roaming=InPlay && (CameraEar || IsValid(Watching)) && Match.Island && Match.Island->Ready();
    if(!Roaming)
    {
        Habitat={};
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
            auto Shelter=[&](FVector Offset)
            {
                FHitResult Roof;
                return GetWorld()->LineTraceSingleByChannel(Roof,Ear,Ear+Offset,ECC_Visibility,Query) &&
                    Roof.GetActor()==Match.Island.Get() && Roof.ImpactNormal.Z<-.22;
            };
            if(Shelter(FVector(0.,0.,1320.)))++Covered;
            for(int I=0;I<6;++I)
            {
                const double A=I*(PI/3.);
                if(Shelter(FVector(336.*FMath::Cos(A),336.*FMath::Sin(A),1275.)))++Covered;
            }
        }
        Habitat=NightHabitat::Sample(Ear,FMath::SmoothStep(0.f,6.f,float(Covered)));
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
    const float Surf=Stage?.012f:InPlay?Habitat.Ocean:.098f;
    const float Weather=Roaming?GetWorld()->GetSubsystem<UNightSquall>()->RainLevel():0.f;
    Bed("Squall",RainMix,Weather*EffectsGain*.382f,4.65f,Dt);
    Bed("Shoreline",Ocean,Surf*EffectsGain*(1.f-.38f*Weather),2.4f,Dt);
    Bed("Brook",Stream,Habitat.Ripples*EffectsGain*(1.f-.73f*Weather),3.7f,Dt);
    static const FName Air[]={TEXT("Vale0"),TEXT("Vale1"),TEXT("Vale2"),TEXT("Vale3"),
        TEXT("Vale4"),TEXT("Vale5"),TEXT("Vale6"),TEXT("Vale7")};
    for(int I=0;I<UE_ARRAY_COUNT(Air);++I)
    {
        const float Level=Habitat.Gain[I]*EffectsGain*(1.f-.67f*Weather);
        if(Level>.0008f || Countryside[I]>0.f)
            Bed(Air[I],Countryside[I],Level>.0008f?Level:0.f,3.15f,Dt);
    }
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

void UNightSound::Play(FName Key,float Gain,float Pitch,bool Music)
{
    const float Level=Gain*(Music?MusicGain:EffectsGain);
    if(Active && Level>.0005f)
        if(auto* Sound=Load(Key))UGameplayStatics::PlaySound2D(this,Sound,Level,Pitch);
}

void UNightSound::Range(FVector Point,FName Key,float Gain,float Pitch,bool LongRange)
{
    float D=(Point-Ear).Size();
    if(D>(LongRange?NightRules::ShotRange:2380.f))return;
    if(auto* Sound=Load(Key))
    {
        const float Trim=LongRange?1.f:1.f/(1.f+D/1754.f);
        UGameplayStatics::SpawnSoundAtLocation(this,Sound,Point,FRotator::ZeroRotator,
            Gain*Trim*EffectsGain,Pitch,0.f,LongRange?Far.Get():Close.Get());
    }
}

void UNightSound::At(const ANightFighter* Source,FName Key,FVector Point,float Gain,float Pitch)
{
    if(!Active || EffectsGain<=.0005f || (!CameraEar && !Focus.IsValid()))return;
    if(Source && Source==Focus.Get())Play(Key,Gain,Pitch);
    else Range(Point,Key,Gain*.965f,Pitch,false);
}

void UNightSound::Footstep(const ANightFighter* Source,FName Voice,FVector Point,float Gain,float Pitch,uint32 Step)
{
    if(!Active || (!CameraEar && !Focus.IsValid()) || EffectsGain<=.0005f || !Source)return;
    const bool Own=Source==Focus.Get();
    if(!Own && FVector::DistSquared(Point,Ear)>2380.*2380.)return;
    const auto Ground=Feet.Read(*Source,Point,Source->GetCharacterMovement()->CurrentFloor.HitResult);
    // Five rolls of a foot, never the same one twice running. Every layer of a
    // step shares the roll and the pitch, so heel, ball and toe land once even
    // on mixed ground. That timing is in the waves and owes nothing to the frame.
    const int Take=(Step*3u+Step/5u)%5u;
    FString Sole=FString::Printf(TEXT("%s%d"),NightFootfall::Shoe(Voice,Ground.Hard),Take);
    // Until the waves of tread.py are imported a step sounds as it used to.
    const bool Current=Load(FName(*Sole))!=nullptr;
    if(!Current)Sole=Voice.ToString();
    auto Floor=[&](int Id)
    {
        const FString Wave=FString::Printf(TEXT("%s%d"),NightFootfall::Name(Id),Take);
        if(Current && Load(FName(*Wave)))return Wave;
        return FString::Printf(TEXT("%s%d"),NightFootfall::Name(NightFootfall::Older(Id)),Take);
    };
    const FString First=Floor(Ground.First),Second=Floor(Ground.Second);
    // The place leads the shoe, and that balance is in the waves. Here an own
    // step has to stay at .883 to .62, which is how route_film.py weighs it. The
    // new soles are far quieter than Boot, so the whole step comes up. Left and
    // right never weigh quite the same.
    const float Level=Gain*(Current?2.1f:1.f)*((Step&1u)?1.f:.93f);
    const float ByShoe=Level*(Own?.883f:Current?.7f:.934f),ByFloor=Level*(Own?.62f:Current?.8f:.47f);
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
        const float Trim=.965f/(1.f+float((Point-Ear).Size())/1754.f);
        UGameplayStatics::SpawnSoundAtLocation(this,Sound,Point,FRotator::ZeroRotator,
            Gain*Trim*EffectsGain,Pitch,0.f,Stride.Get());
    }
}

void UNightSound::Shot(const ANightFighter* Source,int Kind,int Variant,FVector Point,FVector Impact,ENightStrike Contact,int Seed)
{
    if(!Active || (!CameraEar && !Focus.IsValid()) || EffectsGain<.0005f || Kind<0 || Kind>4)return;
    FRandomStream Variations(Seed);
    const float Pitch=Variations.FRandRange(.966f,1.039f);
    const bool Local=Source==Focus.Get();
    constexpr float Gains[]={.78f,.56f,.64f,.81f,.90f};
    static_assert(UE_ARRAY_COUNT(Gains)==NightRules::Ammo);
    const float Blend=Local?0.f:float(FMath::SmoothStep(4500.,11000.,FVector::Dist(Ear,Point)));
    if(Blend<1.f)
    {
        const TCHAR* Suffix=Variant==1?TEXT("B"):Variant==2?TEXT("C"):TEXT("");
        const auto Key=FName(*FString::Printf(TEXT("Shot%d%s"),Kind,Suffix));
        if(Local)Play(Key,Gains[Kind],Pitch);
        else Range(Point,Key,Gains[Kind]*(1.f-Blend)*.93f,Pitch,true);
    }
    if(Blend>0.f)
    {
        const auto Key=FName(*FString::Printf(TEXT("Distant%d"),Kind));
        Range(Point,Key,Gains[Kind]*Blend*.93f,Pitch,true);
    }
    this->Impact(Impact,Contact,Seed);
}

void UNightSound::Impact(FVector Impact,ENightStrike Contact,int Seed)
{
    if(!Active || (!CameraEar && !Focus.IsValid()) || EffectsGain<.0005f)return;
    FRandomStream Variations(Seed);
    // Panel damage already plays the surface-specific strike or break
    // for the whole group. Never layer a second ricochet over that sound.
    if(Contact==ENightStrike::Metal || Contact==ENightStrike::Dirt)
        Range(Impact,Contact==ENightStrike::Metal?"Metal":"Dust",.275f,Variations.FRandRange(.86f,1.12f),false);
}

void UNightSound::Deinitialize()
{
    for(auto& Pair:Loops)if(IsValid(Pair.Value))Pair.Value->Stop();
    Loops.Reset();
    Warmup.Reset();
    Sounds.Reset();
    Active=false;
    Super::Deinitialize();
}
