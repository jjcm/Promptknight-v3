#include "NightSound.h"
#include "NightEvents.h"
#include "NightFighter.h"
#include "NightRules.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

void UNightSound::Landscape(const ANightState& Match,float Dt,bool Roaming,float Wall)
{
    // A roof moves rain off the ground and onto the canopy. The storm wall
    // keeps its own level and supersedes local snow or blowing sand.
    const float BedGain=EffectsGain*(1.f-.46f*Pressure);
    const float WindGain=(.53f+.47f*Sky.Gust)*(1.f-.79f*Shelter)*(1.f-Wall);
    const float Rain=FMath::Max(Wall,.49f*Sky.Rain*(1.f-.81f*Shelter));
    const float Dark=Roaming?(1.f-Sky.Daylight)*(1.f-.84f*Sky.Cloud())*(1.f-.81f*Shelter):0.f;
    const auto Layer=[&](FName Key,float& Level,float Target)
    {
        const float Aim=Target*BedGain;
        if(Aim>.0008f || Level>0.f)Bed(Key,Level,Aim>.0008f?Aim:0.f,4.65f,Dt);
    };
    Layer("Squall",RainMix,.382f*Rain);
    Layer("CanopyRain",Canopy,.235f*Shelter*FMath::Max(Wall,Sky.Rain));
    Layer("Blizzard",Hush,.276f*Sky.Snow*WindGain);
    Layer("SandWind",Grit,.213f*Sky.Dust*WindGain);
    Layer("Eaves",Ceiling,.089f*Shelter*(1.f-.86f*Rain));
    Layer("Nightfall",Dusk,.102f*Dark*(1.f-.73f*Wall));

    const double Now=GetWorld()->GetTimeSeconds();
    if(!Roaming)
    {
        RollAt=-1.;
        LastFlash=-10.;
    }
    else if(Sky.Lightning>.051f && Now-LastFlash>3.)
    {
        Bolt=Sky.Strike;
        LastFlash=Now;
        RollAt=Now+FVector::Dist(Bolt,Ear)/34300.;
        StormPower=Sky.Thunder;
    }
    if(RollAt>=0. && Now>=RollAt)
    {
        RollAt=-1.;
        const float Reach=float(FVector::Distance(Ear,Bolt));
        const float Gain=BedGain*StormPower*(1.f-.65f*Shelter)*.71f/(1.f+Reach/24400.f);
        const uint32 Stamp=uint32(FMath::RoundToInt(Bolt.X+Bolt.Y*1.57));
        if(Gain>.001f)if(auto* Thunder=Load((Stamp&1u)?"Thunder1":"Thunder0"))
            Remember(UGameplayStatics::SpawnSoundAtLocation(this,Thunder,Bolt,FRotator::ZeroRotator,
                Gain,.892f+.012f*float(Stamp%15u),0.f,Horizon.Get()));
    }

    const auto* Hero=Focus.Get();
    const bool Hurt=Roaming && Hero && Hero->Downed && Hero->Alive();
    if(Hurt || Beat>0.f)
    {
        const float Pain=Hurt?1.f-float(Hero->Health)/Hero->DownPool:0.f;
        Bed("Heartbeat",Beat,Hurt?EffectsGain*(.14f+.084f*Pain):0.f,8.f,Dt);
        if(auto* Track=Loops.FindRef("Heartbeat").Get();IsValid(Track))
            Track->SetPitchMultiplier(1.09f+.55f*Pain);
    }
    const bool Attached=Roaming && Hero && Hero->Standing() && Hero->Zipline();
    if(Attached || Cable>0.f)
    {
        // SlideCable moves the pawn along a curve with character movement
        // disabled. Use the ride timer and direction, never stale velocity.
        const float RideTime=Attached?FMath::Max(0.f,Hero->CableT):0.f;
        const float Spin=FMath::SmoothStep(0.f,.31f,RideTime);
        const float Speed=Attached && Hero->FromHigh?1.13f:.89f;
        Bed("ZipRun",Cable,Attached?BedGain*Speed*(.13f+.175f*Spin):0.f,Attached?12.f:23.f,Dt);
        if(auto* Track=Loops.FindRef("ZipRun").Get();IsValid(Track))
            Track->SetPitchMultiplier(Speed*(.71f+.29f*Spin+.018f*FMath::Sin(RideTime*7.6f)));
    }
    Train(Match,Dt,Roaming);
}

void UNightSound::Train(const ANightState& Match,float Dt,bool Roaming)
{
    // Confirm the locomotive exists at low cadence. Sample the same physical
    // curve as the four coaches while near the line, without a per-frame scan.
    const double Now=GetWorld()->GetTimeSeconds();
    const bool Field=Roaming && Match.Phase==ENightPhase::Battle && EffectsGain>.0005f;
    if(!Field)
    {
        NearTrack=false;
        NextTrain=0.;
    }
    else if(Now>=NextTrain)
    {
        FVector Position;
        float Speed;
        NearTrack=NightEvents::Locomotive(GetWorld(),Position,Speed) &&
            FVector::DistSquared(Position,Ear)<39000.*39000.;
        NextTrain=Now+(NearTrack?.43:1.18);
    }
    float Goal=0.f,Pitch=1.f;
    if(NearTrack)
    {
        const double RouteTime=FMath::Max(0.,Match.GetServerWorldTimeSeconds()-Match.BattleStart);
        float Speed;
        const FTransform Engine=NightEvents::TrainPose(Match.Seed,RouteTime,0,&Speed);
        const FVector Front=Engine.GetLocation();
        const FVector Rear=NightEvents::TrainPose(Match.Seed,RouteTime,3).GetLocation();
        const FVector Closest=FMath::ClosestPointOnSegment(Ear,Front,Rear);
        const double RangeToTrack=FVector::Dist(Closest,Ear);
        const FVector Tangent=Engine.GetRotation().GetForwardVector();
        const float Approach=float((Ear-Closest).GetSafeNormal()|Tangent)*Speed;
        const float Doppler=34300.f/(34300.f-Approach);
        // Sound a warning on approach and a second one after station dwell.
        const bool Leaving=RailSpeed>=0.f && RailSpeed<180.f && Speed>=180.f;
        const bool Arriving=RailSpeed>1210.f && Speed<=1210.f;
        if((Leaving || Arriving) && Now>=HornAt)
        {
            HornAt=Now+8.;
            if(auto* Horn=Load("RailHorn"))
                Remember(UGameplayStatics::SpawnSoundAtLocation(this,Horn,Front,FRotator::ZeroRotator,
                    EffectsGain*.51f*(1.f-.55f*Shelter),Doppler*(Leaving?1.03f:.96f),0.f,Far.Get()));
        }
        EngineAt=Closest;
        RailSpeed=Speed;
        const float Run=FMath::Clamp(Speed/1930.f,0.f,1.f);
        if(RangeToTrack<9560.)
            Goal=EffectsGain*.38f*(1.f-.38f*Pressure)*(1.f-.59f*Shelter)*FMath::Sqrt(Run);
        Pitch=(.42f+.64f*Run)*Doppler;
    }
    else RailSpeed=-1.f;
    RailLevel=FMath::Lerp(RailLevel,Goal,1.f-FMath::Exp(-9.f*Dt));
    if(RailLevel<.001f)
    {
        if(IsValid(Railway))Railway->Stop();
        Railway=nullptr;
        return;
    }
    if(!IsValid(Railway) || !Railway->IsPlaying())
    {
        if(auto* Roll=Load("RailRoll"))
            Railway=UGameplayStatics::SpawnSoundAtLocation(this,Roll,EngineAt,FRotator::ZeroRotator,
                RailLevel,Pitch,0.f,Street.Get());
    }
    else
    {
        Railway->SetWorldLocation(EngineAt);
        Railway->SetVolumeMultiplier(RailLevel);
        Railway->SetPitchMultiplier(Pitch);
    }
}
