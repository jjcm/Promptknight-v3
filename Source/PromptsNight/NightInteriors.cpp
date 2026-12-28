#include "NightEvents.h"
#include "NightFighter.h"
#include "NightBuggy.h"
#include "NightMode.h"
#include "NightRules.h"
#include "NightIsland.h"
#include "NightFX.h"
#include "NightSound.h"
#include "ReefGeometry.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

using EFixture=ENightEvent;
bool ANightEvent::Breakable()const
{
    return Kind==EFixture::Barrel || Kind==EFixture::Bridge || Kind==EFixture::Door || Kind==EFixture::Window;
}
void ANightEvent::Strike(ANightFighter* Author,int Damage,FVector Point,FVector Normal)
{
    if(!HasAuthority() || !Breakable() || HP<=0 || Damage<=0)return;
    HP=FMath::Max(0,HP-Damage);
    if(!HP)
    {
        Changed();
        Shatter(Point,Normal.GetSafeNormal());
        if(Kind==EFixture::Barrel)Blast(Author);
    }
    ForceNetUpdate();
}
void ANightEvent::Changed()
{
    if(!Assembled)return;
    if(Wrecked())
    {
        if(Broken)return;
        Broken=true;
        for(UBoxComponent* Solid:Solids)Solid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        SetActorHiddenInGame(true);
        SetActorTickEnabled(false);
        return;
    }
    if(Kind==EFixture::Door)
    {
        const float Age=NightRules::Now(GetWorld())-Switched;
        if(Switched<0.f || Age>1.f)DoorAngle=Active?1.f:0.f;
        else if(LocalArt() && WasActive!=Active)
            GetWorld()->GetSubsystem<UNightSound>()->Event(Active?ENightSoundEvent::DoorOpen:ENightSoundEvent::DoorClose,Origin);
        WasActive=Active;
        SetActorTickEnabled(true);
        SetDoor(0.f);
    }
}
void ANightEvent::SetDoor(float Dt)
{
    if(!Pivot || Broken)return;
    // Don't trap a driver who has started to pull into the bay.
    if(!Active && DoorAngle>.01f && HasAuthority() && Dt>0 &&
        GetWorld()->OverlapAnyTestByObjectType(WorldPoint(FVector(0,0,143)),GetActorQuat(),
            FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects),
            FCollisionShape::MakeBox(FVector(41,222,133)),FCollisionQueryParams(SCENE_QUERY_STAT(DoorCheck),false,this)))
    {
        Active=true;
        Switched=NightRules::Now(GetWorld());
        Changed();
        ForceNetUpdate();
        return;
    }
    const float Goal=Active?1.f:0.f;
    DoorAngle=FMath::FInterpConstantTo(DoorAngle,Goal,Dt,1.58f);
    const double Rise=FMath::SmoothStep(0.f,1.f,DoorAngle);
    Pivot->SetRelativeLocation(FVector(0,0,328.*Rise));
    Pivot->SetRelativeScale3D(FVector(1.,1.,1.-.964*Rise));
    if(DoorAngle==Goal)SetActorTickEnabled(false);
}
void ANightEvent::Blast(ANightFighter* Author)
{
    const auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Host)return;
    const FVector Core=Origin+FVector(0,0,69);
    // Sample the first obstruction for each target. Receiving a panel hit
    // doesn't remove that cover until all participants have been tested.
    TMap<int,FHitResult> Scars;
    auto* Island=Host->Match->Island.Get();
    auto Amount=[&](const AActor* Other,FVector P)
    {
        const float D=FVector::Distance(Core,P);
        if(D>675.)return 0.f;
        FCollisionQueryParams Filter(SCENE_QUERY_STAT(BarrelWall),false,this);
        if(Other)Filter.AddIgnoredActor(Other);
        FHitResult Wall;
        if(GetWorld()->LineTraceSingleByChannel(Wall,Core,P,ECC_Visibility,Filter))
        {
            if(Island && Wall.GetActor()==Island && Wall.Distance<=385.)
            {
                const int Id=Island->Breakable(Wall);
                if(Id!=INDEX_NONE)Scars.Add(Id,Wall);
            }
            return 0.f;
        }
        return 1.f-FMath::SmoothStep(67.f,675.f,D);
    };
    for(ANightFighter* Fighter:Host->Fighters)
    {
        if(!IsValid(Fighter) || !Fighter->Alive() || Fighter->Ride)continue;
        const FVector P=Fighter->GetActorLocation();
        const float Loss=Amount(Fighter,P);
        if(Loss<=0.f)continue;
        Fighter->Hurt(Loss*83.f,Fighter==Author?nullptr:Author,NightRules::BarrelElimination,P,(Core-P).GetSafeNormal());
    }
    for(ANightBuggy* Car:Host->Motors)if(IsValid(Car) && Car->HP>0)
    {
        const float Loss=Amount(Car,Car->GetActorLocation()+FVector(0,0,69));
        if(Loss>0)Car->Dent(FMath::RoundToInt(Loss*217.f));
    }
    for(int I=0;I<16;++I)
    {
        const double A=I*UE_DOUBLE_TWO_PI/16;
        Amount(nullptr,Core+FVector(396.*cos(A),396.*sin(A),64.));
    }
    for(const auto& Pair:Scars)Island->Strike(Pair.Key,109,Pair.Value.ImpactPoint,Pair.Value.ImpactNormal);
    for(TActorIterator<ANightEvent> It(GetWorld());It;++It)
    {
        if(*It==this || !It->Breakable() || It->Wrecked())continue;
        const FVector P=It->Origin+FVector(0,0,66);
        const float Loss=Amount(*It,P);
        if(Loss>0.f)It->Strike(Author,FMath::RoundToInt(91.f*Loss),P,(Core-P).GetSafeNormal());
    }
}
void ANightEvent::Shatter_Implementation(FVector_NetQuantize Location,FVector_NetQuantizeNormal Normal)
{
    if(!LocalArt())return;
    auto* FX=GetWorld()->GetSubsystem<UNightFX>();
    if(Kind==EFixture::Barrel)
    {
        GetWorld()->GetSubsystem<UNightSound>()->Event(ENightSoundEvent::Barrel,Origin);
        const auto Core=Origin+FVector(0,0,59);
        FX->Burst(Core,FVector::UpVector,64,0xff7619,668.,11,.78f);
        FX->Burst(Core,FVector::UpVector,27,0xffeb92,448.,23,.39f);
        for(int I=0;I<18;++I)
        {
            const double A=I*2.4;
            FX->Spark(Core,FVector(195.*cos(A),195.*sin(A),219.+(I%5)*97.),Reef::Dye(0x403447,.33),37.,1.58,83.,1.82,-60.);
        }
    }
    else
    {
        const bool Glass=Kind==EFixture::Window,Plank=Kind==EFixture::Bridge;
        GetWorld()->GetSubsystem<UNightSound>()->Impact(Location,Glass?ENightStrike::Metal:ENightStrike::Panel,Number);
        FX->Burst(Location,Normal,Glass?42:23,Glass?0x8fffff:Plank?0xb16a40:0xe54539,439,5,.8);
        if(Plank)for(int I=-4;I<=4;++I)FX->Burst(WorldPoint(FVector(I*End.X*.2,0,0)),FVector::UpVector,8,0xe2aa5b,196,9,.8);
    }
}
void ANightEvent::Service(float Dt)
{
    // Only an occupied, practically stationary car inside the marked bay.
    const ANightBuggy* Serviced=nullptr;
    if(HasAuthority())
    {
        const auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
        if(!Host)return;
        for(ANightBuggy* Car:Host->Motors)
        {
            if(!IsValid(Car) || !Car->HasDriver() || Car->HP<=0 || Car->HP>=ANightBuggy::MaxHP ||
                FMath::Abs(Car->Speed())>81.f || FVector::DistSquared(Car->GetActorLocation(),Origin)>460.*460.)continue;
            const auto P=GetActorTransform().InverseTransformPosition(Car->GetActorLocation());
            if(FMath::Abs(P.X)>347 || FMath::Abs(P.Y)>198 || FMath::Abs(P.Z)>197)continue;
            Serviced=Car;
            Car->HP=FMath::Min(ANightBuggy::MaxHP,Car->HP+FMath::RoundToInt(63.f*FMath::Min(.23f,Dt)));
            Car->ForceNetUpdate();
            break;
        }
        if(Active!=(Serviced!=nullptr))
        {
            Active=Serviced!=nullptr;
            ForceNetUpdate();
        }
    }
    if(!LocalArt())return;
    auto* Audio=GetWorld()->GetSubsystem<UNightSound>();
    if(Active!=WasActive)
    {
        Audio->Event(ENightSoundEvent::Service,Origin);
        WasActive=Active;
        EffectTime=0;
    }
    if(Active && (EffectTime-=Dt)<=0.)
    {
        EffectTime=.42;
        const int Side=(FMath::FloorToInt(NightRules::Now(GetWorld())*2.5)&1)?1:-1;
        const auto At=WorldPoint(FVector(102,Side*133,84));
        GetWorld()->GetSubsystem<UNightFX>()->Burst(At,FVector::UpVector,9,0x5afdf4,228,5,.44f);
        Audio->Event(ENightSoundEvent::Repair,At);
    }
}
