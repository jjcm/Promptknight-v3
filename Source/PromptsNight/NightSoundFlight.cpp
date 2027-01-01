#include "NightSound.h"
#include "NightBuggy.h"
#include "NightFighter.h"
#include "NightRules.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    constexpr double SpeedOfSound=34300.; // cm/s
    constexpr float GunLevel[]={.78f,.56f,.64f,.81f,.90f};
    static_assert(UE_ARRAY_COUNT(GunLevel)==NightRules::Ammo);

    FName CaseWave(int Floor,int Kind,int Seed)
    {
        using namespace NightFootfall;
        const TCHAR* Material=TEXT("Earth");
        switch(Floor)
        {
            case Stone: case Pave: case Tile: case Steel: case Glass: case Steps: Material=TEXT("Stone");break;
            case Deck: case Stair: Material=TEXT("Timber");break;
            case Surf: case Wade: case Bog: Material=TEXT("Wet");break;
            default:break;
        }
        if(Kind==NightRules::Shotgun && Floor!=Surf && Floor!=Wade && Floor!=Bog)Material=TEXT("Hull");
        return FName(*FString::Printf(TEXT("Case%s%d"),Material,Seed&1));
    }
}

FVector UNightSound::Pan(FVector Offset) const
{
    // The camera can be several metres behind the pawn. Keep a sound at
    // the ear on its correct side instead of collapsing it into the centre.
    const auto* Camera=UGameplayStatics::GetPlayerCameraManager(this,0);
    return (Camera?Camera->GetCameraLocation():Ear)+Offset.GetSafeNormal()*190.;
}

bool UNightSound::Muffled(FVector From,FVector To)
{
    const double Distance=FVector::DistSquared(From,To);
    if(Distance<260.*260. || Distance>22000.*22000.)return false;
    const double Time=GetWorld()->GetTimeSeconds();
    for(const FSight& Previous:Checks)
        if(Time-Previous.Time<.113 && FVector::DistSquared(Previous.From,From)<76.*76. &&
           FVector::DistSquared(Previous.To,To)<145.*145.)return Previous.Covered;
    // The budget is per listener, not per opponent. A crowded drop must not
    // stall the game thread. Missing a probe simply keeps the direct sound.
    if(ProbeBudget<=0)return false;
    --ProbeBudget;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NightAcousticCover),false,Focus.Get());
    if(Focus.IsValid() && Focus->Ride)Query.AddIgnoredActor(Focus->Ride.Get());
    FHitResult Hit;
    const bool Blocked=GetWorld()->LineTraceSingleByChannel(Hit,From,To,ECC_Visibility,Query) &&
        !Cast<ANightFighter>(Hit.GetActor()) && Hit.Distance<FMath::Sqrt(Distance)-48.;
    Checks[ProbeIndex]={From,To,Time,Blocked};
    ProbeIndex=(ProbeIndex+1)%UE_ARRAY_COUNT(Checks);
    return Blocked;
}

void UNightSound::OwnShot(const FReport& Report,const ANightFighter& Fighter,float Level)
{
    const double Now=Report.Launched;
    Pressure=1.f;
    // The room samples contain only reflections. Their first attack starts
    // after the muzzle and their attenuation follows the actual roof probes.
    if(Shelter>.08f)
        Play(FName(*FString::Printf(TEXT("Room%d"),Report.Kind)),.53f*Level*Shelter,Report.Pitch);
    else if(Now-LastEcho>.39)
    {
        // Look for one useful reflecting surface only when we fire outdoors.
        // Sample from torso height so floor hits do not masquerade as cliffs.
        MirrorGain=0.f;
        LastEcho=Now;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NightShotEcho),false,&Fighter);
        if(Fighter.Ride)Query.AddIgnoredActor(Fighter.Ride.Get());
        for(int I=0;I<6;++I)
        {
            const double A=I*(PI/3.);
            const FVector Aim(FMath::Cos(A),FMath::Sin(A),.062);
            FHitResult Hit;
            if(!GetWorld()->LineTraceSingleByChannel(Hit,Ear,Ear+Aim*6430.,ECC_Visibility,Query) ||
               Hit.Distance<790.f || Cast<ANightFighter>(Hit.GetActor()))continue;
            const float Facing=float(-(Hit.ImpactNormal|Aim));
            const float Score=FMath::SmoothStep(.32f,.94f,Facing)*(1.f-FMath::SmoothStep(1420.f,6430.f,Hit.Distance));
            if(Score>MirrorGain){MirrorGain=Score;Mirror=Hit.ImpactPoint;}
        }
    }
    if(Shelter<=.08f && MirrorGain>.08f && Delayed.Num()<22)
    {
        const double Dt=2.*FVector::Distance(Mirror,Ear)/SpeedOfSound;
        Delayed.Add({Ear+(Mirror-Ear).GetSafeNormal()*615.,Now+Dt,
            FName(*FString::Printf(TEXT("Return%d"),Report.Kind)),.391f*Level*MirrorGain,Report.Pitch});
    }
    // Cases keep falling after the last trigger pull, even when the player
    // walks on. Read the same painted floor as footfalls only on ejection.
    if(Now<NextCase || Fighter.Ride || Fighter.Gliding || Delayed.Num()>=24)return;
    const auto* Move=Fighter.GetCharacterMovement();
    if(!Move || !Move->CurrentFloor.IsWalkableFloor())return;
    FRandomStream Draw(Report.Seed);
    NextCase=Now+.091;
    const FVector Ground=Move->GetActorFeetLocation();
    const auto Surface=Feet.Read(Fighter,Ground,Move->CurrentFloor.HitResult);
    const float Height=FMath::Clamp(float(Report.Source.Z-Ground.Z),30.f,220.f);
    const double Up=Draw.FRandRange(51.f,128.f);
    const double Fall=(Up+FMath::Sqrt(Up*Up+1960.*Height))/980.;
    const FVector Spot=Ground+Fighter.GetActorRightVector()*Draw.FRandRange(40.f,116.f);
    const float Pitch=Draw.FRandRange(.90f,1.12f);
    Delayed.Add({Spot,Now+Fall,CaseWave(Surface.First,Report.Kind,Report.Seed),Surface.Hard?.157f:.086f,Pitch});
}

void UNightSound::Arrive(const FReport& Report,bool Own)
{
    const float Distance=Own?0.f:float(FVector::Dist(Ear,Report.Source));
    const float FarMix=FMath::SmoothStep(4500.f,11000.f,Distance);
    const bool Closed=!Own && Muffled(Ear,Report.Source);
    const float Level=GunLevel[Report.Kind];
    if(Own && Focus.IsValid())OwnShot(Report,*Focus.Get(),Level);
    else
    {
        if(Report.Rival)
            Danger=FMath::Max(Danger,(Closed?.38f:1.f)*(1.f-FMath::SmoothStep(900.f,9200.f,Distance)));
        Pressure=FMath::Max(Pressure,.71f*(1.f-FMath::SmoothStep(650.f,3800.f,Distance)));
        FieldLevel=FMath::Min(8.f,FieldLevel+.38f+.62f*(1.f-FarMix));
    }
    // Preserve the first report and avoid a stack of full-level tails in a
    // crowd. The listener's own feedback is never thinned by other players.
    const float Spatial=Level*.93f/FMath::Sqrt(1.f+.27f*FMath::Max(FieldLevel-1.f,0.f));
    if(FarMix<1.f)
    {
        const TCHAR* Tail=Report.Variant==1?TEXT("B"):Report.Variant==2?TEXT("C"):TEXT("");
        const auto Key=FName(*FString::Printf(TEXT("Shot%d%s"),Report.Kind,Tail));
        if(Own)Play(Key,Level,Report.Pitch);
        else Range(Report.Source,Key,Spatial*(1.f-FarMix),Report.Pitch,true,Closed);
    }
    if(FarMix>0.f)
        Range(Report.Source,FName(*FString::Printf(TEXT("Distant%d"),Report.Kind)),Spatial*FarMix,Report.Pitch,true,Closed);
}

void UNightSound::Shot(const ANightFighter* Source,int Kind,int Variant,FVector Point,FVector Impact,
                       ENightStrike Contact,int Seed,FVector LaunchAxis)
{
    if(!Active || (!CameraEar && !Focus.IsValid()) || EffectsGain<.0005f || Kind<0 || Kind>=NightRules::Ammo)return;
    FRandomStream Draw(Seed);
    const FVector Delta=Ear-Point;
    const double Dist=Delta.Size();
    const double Time=GetWorld()->GetTimeSeconds();
    FReport Report{Point,LaunchAxis.GetSafeNormal(),Time,Seed,Kind,Variant,Draw.FRandRange(.966f,1.039f)};
    const bool Own=Source && Source==Focus.Get();
    if(!Own && Source && Focus.IsValid() && Dist<9200.)
        if(const auto* State=GetWorld()->GetGameState<ANightState>())
            Report.Rival=!State->Squad(Source->User,Focus->User);
    if(Own || Dist<520.)Arrive(Report,Own);
    else if(Dist<=NightRules::ShotRange)
    {
        // A report persists after its shooter departs. Limit both queue size
        // and lifetime. Replace a farther shot first if the whole field fires.
        if(Reports.Num()<64)Reports.Add(Report);
        else
        {
            double Max=Dist*Dist;
            int AtIndex=INDEX_NONE;
            for(int I=0;I<Reports.Num();++I)
            {
                const double Farther=FVector::DistSquared(Reports[I].Source,Ear);
                if(Farther>Max){AtIndex=I;Max=Farther;}
            }
            if(AtIndex!=INDEX_NONE)Reports[AtIndex]=Report;
        }
    }
    if(!Own && Dist>240. && Dist<=NightRules::ShotRange && !Report.Axis.IsZero() && Focus.IsValid() &&
       (!Source || !Source->Ride || Source->Ride!=Focus->Ride) && Trails.Num()<18)
    {
        // Broad phase only. Allow for the listener sprinting or driving
        // before the round reaches the transverse plane through the ear.
        const auto Path=NightRules::Flight(Kind,Variant);
        const double Along=Delta|Report.Axis;
        const double Budget=480.+(Focus->Ride?4400.:1120.)*Path.Lifetime();
        if(Along>0. && Along<Path.Range+Budget &&
           FVector::DistSquared(Path.Point(Point,Report.Axis,FMath::Min(Along/Path.Speed,Path.Lifetime())),Ear)<Budget*Budget)
            Trails.Add(Report);
    }
    if(Contact!=ENightStrike::Air)this->Impact(Impact,Contact,Seed);
}

bool UNightSound::Passing(const FReport& Report,const FVector* End)
{
    const double Now=GetWorld()->GetTimeSeconds();
    const auto Path=NightRules::Flight(Report.Kind,Report.Variant);
    const FVector Listener=Ear+FVector(0.,0.,22.);
    const FVector Velocity=Report.Axis*Path.Speed;
    double T=((Listener-Report.Source)|Report.Axis)/Path.Speed;
    // Project onto the tangent of the very same gravity curve as the server.
    for(int I=0;I<2;++I)
    {
        const FVector Tangent=Velocity-FVector(0,0,Path.Gravity*T);
        const FVector Miss=Listener-Path.Point(Report.Source,Report.Axis,T);
        T+=(Miss|Tangent)/Tangent.SizeSquared();
    }
    if(T<=0. || T>Path.Lifetime())return true;
    if(!End && Now<Report.Launched+T)return false;
    const FVector Point=Path.Point(Report.Source,Report.Axis,T);
    const double Dist=FVector::DistSquared(Listener,Point);
    if(Now<NextPass || Dist<34.*34. || Dist>326.*326. || (End && ((*End-Point)|Report.Axis)<=0.))return true;
    // If a landing and launch arrive during the same network frame, the
    // endpoint still has to cross the listener. Cover blocks the near crack.
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NightRoundPass),false,Focus.Get());
    if(Focus.IsValid() && Focus->Ride)Query.AddIgnoredActor(Focus->Ride.Get());
    if(GetWorld()->LineTraceTestByChannel(Listener,Point,ECC_Visibility,Query) ||
       GetWorld()->LineTraceTestByChannel(Point-Report.Axis*222.,Point,ECC_Visibility,Query))return true;
    const bool Fast=Path.Speed>SpeedOfSound;
    const float Loud=(Fast?.44f:.33f)*(1.f-FMath::SmoothStep(42.f,326.f,float(FMath::Sqrt(Dist))));
    if(Loud>.009f)
    {
        const FName Name(*FString::Printf(TEXT("%s%d"),Fast?TEXT("Crack"):TEXT("Whip"),int(uint32(Report.Seed)%3u)));
        Range(Pan(Point-Listener),Name,Loud,Report.Pitch,false);
        Pressure=FMath::Max(Pressure,.89f);
        NextPass=Now+.072;
    }
    return true;
}

void UNightSound::Advance(float Dt,bool Listen,bool Moved)
{
    ProbeBudget=4;
    if(!Listen || Moved || EffectsGain<=.0005f)
    {
        Reports.Reset();Trails.Reset();Delayed.Reset();
        Pressure=FieldLevel=MirrorGain=0.f;
        LastEcho=-1.;
        NextCase=NextPass=0.;
        return;
    }
    const double Now=GetWorld()->GetTimeSeconds();
    Pressure*=FMath::Exp(-Dt*3.73f);
    FieldLevel*=FMath::Exp(-Dt*7.31f);
    Trails.RemoveAll([&](const FReport& R){return !Focus.IsValid() || Passing(R);});
    Reports.RemoveAll([&](const FReport& R)
    {
        const double RangeNow=FVector::Distance(R.Source,Ear);
        if(RangeNow>NightRules::ShotRange || Now-R.Launched>2.05)return true;
        if(Now-R.Launched<RangeNow/SpeedOfSound)return false;
        Arrive(R,false);
        return true;
    });
    Delayed.RemoveAll([&](const FDelayed& D)
    {
        if(D.Due>Now)return false;
        Range(D.Point,D.Cue,D.Level,D.Pitch,false);
        return true;
    });
}
