#include "NightWildlife.h"
#include "NightMode.h"
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightSurface.h"
#include "NightAtlas.h"
#include "NightFX.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"

ANightCritter::ANightCritter()
{
    bReplicates=true;
    SetReplicateMovement(false);
    SetNetUpdateFrequency(12.f);
    SetMinNetUpdateFrequency(2.f);
    SetNetCullDistanceSquared(FMath::Square(8400.f));
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Ground")));
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostPhysics;
}
void ANightCritter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ANightCritter,Patch,COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ANightCritter,Breed,COND_InitialOnly);
    DOREPLIFETIME(ANightCritter,Pose);
}

void ANightCritter::Publish()
{
    SetActorLocation(Animal.Position);
    Pose.Feet=Animal.Position;
    Pose.Yaw=FRotator::CompressAxisToByte(Animal.Heading.Rotation().Yaw);
    Pose.Stride=uint8(FMath::Clamp(FMath::RoundToInt(Animal.Stride*.33333f),0,255));
    Pose.Phase=FRotator::CompressAxisToByte(FMath::RadiansToDegrees(Animal.Footfall));
}
void ANightCritter::ReceivePose()
{
    SetActorLocation(Pose.Feet);
    if(!Placed)
    {
        Placed=true;
        Animal.Position=Pose.Feet;
        Animal.Heading=FRotator(0.,FRotator::DecompressAxisFromByte(Pose.Yaw),0.).Vector();
        Animal.Footfall=FMath::DegreesToRadians(FRotator::DecompressAxisFromByte(Pose.Phase));
        Animal.Stride=Pose.Stride*3.f;
    }
}
void ANightCritter::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if(Patch==INDEX_NONE || !FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)return;
    if(!HasAuthority())
    {
        if(!Placed)ReceivePose();
        Animal.Patch=Patch;
        Animal.Region=Breed&7;
        Animal.Hare=(Breed&8)!=0;
        Animal.Life+=Seconds;
        Animal.Clock+=Seconds;
        const float Alpha=1.f-FMath::Exp(-27.f*Seconds);
        Animal.Position=FMath::Lerp(Animal.Position,FVector(Pose.Feet),Alpha);
        const double Angle=FRotator::DecompressAxisFromByte(Pose.Yaw);
        const double Delta=FMath::FindDeltaAngleDegrees(Animal.Heading.Rotation().Yaw,Angle);
        Animal.Heading=Animal.Heading.RotateAngleAxis(Alpha*Delta,FVector::UpVector);
        Animal.Stride+=(Pose.Stride*3.f-Animal.Stride)*Alpha;
        const double Gait=FMath::DegreesToRadians(double(FRotator::DecompressAxisFromByte(Pose.Phase)));
        Animal.Footfall+=FMath::FindDeltaAngleRadians(double(Animal.Footfall),Gait)*Alpha;
    }
    auto* Local=GetWorld()->GetFirstPlayerController();
    const auto* State=GetWorld()->GetGameState<ANightState>();
    if(!State || !State->OnIsland() || !State->Island || !State->Island->Open || !Local || !Local->PlayerCameraManager)
    {
        if(Animal.Skin.IsValid())Animal.Skin->SetVisibility(false);
        return;
    }
    if(Pose.Fallen)
    {
        if(FallAge==0 && Animal.Skin.IsValid())
            if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())FX->Land(Animal.Position+FVector(0,0,20));
        FallAge+=Seconds;
    }
    Animal.Draw(RootComponent,Local->PlayerCameraManager->GetCameraLocation(),Seconds,FallAge);
}
void ANightCritter::Fall()
{
    if(Pose.Fallen || !HasAuthority())return;
    Publish();
    Pose.Fallen=true;
    ForceNetUpdate();
    SetLifeSpan(1.25f);
}

// Intersect the finite segment in normalized local coordinates. The closest
// wall, hull or posed player limits the end. A tangent or an origin inside
// the volume still counts, but a ray pointing away must never hit.
bool NightFauna::Ellipsoid(FVector From,FVector Axis,const FTransform& Pose,FVector Center,FVector Extent,FNightContact& Hit)
{
    const FVector Start=(Pose.InverseTransformPositionNoScale(From)-Center)/Extent;
    const FVector Ray=Pose.InverseTransformVectorNoScale(Axis)/Extent;
    const double A=Ray.SizeSquared(),B=Start|Ray,C=Start.SizeSquared()-1.;
    const double D=B*B-A*C;
    if(D<0 || A<=0. || (C>0. && B>=0.))return false;
    const double Time=FMath::Max(0.,(-B-FMath::Sqrt(D))/A);
    if(Time>=Hit.Distance)return false;
    Hit.Distance=Time;
    Hit.Normal=Pose.TransformVectorNoScale((Start+Ray*Time)/Extent).GetSafeNormal(UE_SMALL_NUMBER,-Axis);
    Hit.Critical=false;
    Hit.Face=INDEX_NONE;
    return true;
}
bool ANightCritter::Trace(FVector From,FVector Axis,FNightContact& Surface) const
{
    if(Pose.Fallen || Patch==INDEX_NONE || Animal.Life<.22f)return false;
    const FVector Delta=Animal.Position-From;
    const double Along=FMath::Clamp(Delta|Axis,0.,Surface.Distance);
    if((Delta-Axis*Along).SizeSquared()>FMath::Square(118.))return false;
    const FTransform Frame=Animal.Transform();
    const double H=Animal.Hare?18.:29.;
    const FVector Pivot(15,0,H+7);
    const FQuat Look=Animal.HeadTurn();
    const auto Head=[&](FVector P){return Pivot+Look.RotateVector(P-Pivot);};
    bool Hit=NightFauna::Ellipsoid(From,Axis,Frame,{-4,0,H},{Animal.Hare?20.:31.,13,15},Surface);
    Hit|=NightFauna::Ellipsoid(From,Axis,Frame,{13,0,H-4},{13,11,12},Surface);
    Hit|=NightFauna::Ellipsoid(From,Axis,Frame,Head({22,0,H+15}),{15,14,14},Surface);
    Hit|=NightFauna::Ellipsoid(From,Axis,Frame,Head({Animal.Hare?32.:35.,0,H+11}),{Animal.Hare?7.:10.,9,7},Surface);
    return Hit;
}
bool NightFauna::InWay(UWorld* World,FVector From,FVector Axis,double Limit)
{
    FNightContact Contact;
    Contact.Distance=Limit;
    for(TActorIterator<ANightCritter> It(World);It;++It)
        if(It->Trace(From,Axis,Contact))return true;
    return false;
}

void FNightWildlife::Clear()
{
    for(auto& Pair:Residents)if(auto* Who=Pair.Value.Get())Who->Destroy();
    Sky.Reset();
    Residents.Reset();
    Cleared.Reset();
    Visit=Think=Listen=0.f;
}
int FNightWildlife::Trace(FVector From,FVector Axis,FNightContact& Surface) const
{
    int Best=TraceSky(From,Axis,Surface);
    for(const auto& Pair:Residents)
        if(auto* Who=Pair.Value.Get();Who && Who->Trace(From,Axis,Surface))Best=Pair.Key;
    return Best;
}
bool FNightWildlife::Hit(int Id,ANightFighter* Killer)
{
    if(Id<INDEX_NONE)
    {
        const bool Killed=HitBird(-Id-2);
        if(Killed && IsValid(Killer))Killer->RecordWildlifeKill();
        return Killed;
    }
    auto* Entry=Residents.Find(Id);
    if(!Entry || !Entry->IsValid() || Cleared.Contains(Id))return false;
    Cleared.Add(Id);
    Entry->Get()->Fall();
    if(IsValid(Killer))Killer->RecordWildlifeKill();
    return true;
}

void FNightWildlife::Advance(ANightMode& Mode,float Dt)
{
    auto* Land=Mode.Match->Island.Get();
    if(!Land)return;
    Visit-=Dt;
    Listen-=Dt;
    Think+=Dt;
    if(Think<.025f)return;
    const float Step=FMath::Min(.09f,Think);
    Think=0.f;
    AdvanceSky(Mode,Visit<=0.,Listen<=0.);
    // Use a deterministic patch key, independent of the shared chest RNG.
    // Only survey land near a human. Two players in one clearing see one fox.
    if(Visit<=0.)
    {
        Visit=.36f;
        TSet<int> Wanted;
        for(ANightFighter* Player:Mode.Fighters)
        {
            if(!IsValid(Player) || Player->Bot || !Player->Alive())continue;
            const FVector Eye=Player->GetActorLocation();
            if(Eye.Z-Land->Height(Eye.X,Eye.Y)>2710.)continue;
            const FIntPoint Cell(FMath::FloorToInt(Eye.X/3130.),FMath::FloorToInt(Eye.Y/3130.));
            for(int I=-2;I<=2;++I)for(int J=-2;J<=2;++J)
            {
                const FIntPoint Key=Cell+FIntPoint(I,J);
                if(FMath::Abs(Key.X)>163 || FMath::Abs(Key.Y)>163)continue;
                const int Code=(((Key.X+192)*512+Key.Y+192)*71)^31793;
                if(Cleared.Contains(Code) || Wanted.Contains(Code))continue;
                FRandomStream R(Code);
                if(R.FRand()<.35f)continue;
                const auto XY=FVector2D(Key)+FVector2D(R.FRandRange(.11,.89),R.FRandRange(.11,.89));
                const auto At=Land->At(XY.X*3130.,XY.Y*3130.);
                if(auto* Current=Residents.FindRef(Code).Get())
                {
                    if(FVector::DistSquared(Eye,Current->Animal.Position)<FMath::Square(7500.) ||
                       FVector::DistSquared(Eye,At)<FMath::Square(7300.))Wanted.Add(Code);
                    continue;
                }
                if(FVector::DistSquared(Eye,At)>FMath::Square(6900.) || At.Z<30. ||
                   NightReach::Trail(FVector2D(At))<400 || NightReach::Clearance(FVector2D(At))<175 ||
                   Land->Normal(At.X,At.Y).Z<.78 || !Land->Room(At,62))continue;
                auto* Critter=Mode.GetWorld()->SpawnActor<ANightCritter>(At,FRotator::ZeroRotator);
                if(!Critter)continue;
                Critter->Patch=Code;
                auto& Body=Critter->Animal;
                Body.Settle(At,Code,NightReach::Climate(FVector2D(At)).Region(),R);
                Critter->Breed=uint8(Body.Region|(Body.Hare?8:0));
                Critter->Publish();
                Residents.Emplace(Code,Critter);
                Wanted.Add(Code);
            }
        }
        for(auto It=Residents.CreateIterator();It;++It)
        {
            auto* Critter=It.Value().Get();
            if(Critter && (Wanted.Contains(It.Key()) || Critter->Pose.Fallen))continue;
            if(Critter)Critter->Destroy();
            It.RemoveCurrent();
        }
    }
    const double Now=NightRules::Now(Mode.GetWorld());
    const double AggroRangeSq=FMath::Square(double(NightRules::WildlifeAggroRange));
    const double AttackRangeSq=FMath::Square(double(NightRules::WildlifeAttackRange));
    for(auto& Pair:Residents)
    {
        auto* Who=Pair.Value.Get();
        if(!Who || Who->Pose.Fallen)continue;
        auto& Body=Who->Animal;
        FVector Threat(0,0,-1.e6);
        double Range=FMath::Square(821.);
        ANightFighter* AggroTarget=nullptr;
        double AggroGap=AggroRangeSq;
        for(ANightFighter* Fighter:Mode.Fighters)
        {
            if(!IsValid(Fighter) || !Fighter->Alive())continue;
            const FVector TargetPos=Fighter->GetActorLocation();
            const double Gap=FVector::DistSquared(TargetPos,Body.Position);
            if(Fighter->HasWildlifeTracker() && !Fighter->Ride && !Fighter->Gliding && Gap<=AggroGap)
            {
                AggroGap=Gap;
                AggroTarget=Fighter;
            }
            if(Gap<Range){Range=Gap;Threat=TargetPos;}
            if(Listen<=0. && Now-Fighter->LastShot<=.19 && !Fighter->LastMuzzle.IsNearlyZero() &&
               FVector::DistSquared(Fighter->LastMuzzle,Body.Position)<FMath::Square(3150.))
            {
                Body.Fright=2.8f;
                Body.Away=(Body.Position-Fighter->LastMuzzle).GetSafeNormal2D()
                    .RotateAngleAxis(12*sin(Body.Patch),FVector::UpVector);
            }
        }
        if(AggroTarget)
        {
            const FVector TargetPos=AggroTarget->GetActorLocation();
            Body.Advance(*Land,TargetPos,Step,true);
            if(FVector::DistSquared2D(TargetPos,Body.Position)<=AttackRangeSq &&
               FMath::Abs(TargetPos.Z-Body.Position.Z)<=180. && Now>=Who->NextAttackAt)
            {
                const FVector Contact=Body.Position+FVector(0,0,Body.Hare?24.:34.);
                FCollisionQueryParams Sight(SCENE_QUERY_STAT(NightWildlifeBite),false,AggroTarget);
                Sight.AddIgnoredActor(Who);
                if(!Mode.GetWorld()->LineTraceTestByChannel(Contact,TargetPos,ECC_Visibility,Sight))
                {
                    Who->NextAttackAt=float(Now)+NightRules::WildlifeAttackCooldown;
                    const FVector Normal=(TargetPos-Contact).GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
                    AggroTarget->Hurt(NightRules::WildlifeAttackDamage,nullptr,NightRules::WildlifeElimination,Contact,Normal);
                }
            }
        }
        else Body.Advance(*Land,Threat,Step,false);
        Who->Publish();
    }
    if(Listen<=0.)Listen=.14f;
}
