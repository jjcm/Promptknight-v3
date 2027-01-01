#include "NightBounce.h"
#include "NightWind.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightOrchard.h"
#include "NightSupply.h"
#include "NightPilot.h"
#include "ReefGeometry.h"
#include "NightBuggy.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"

ANightBounce::ANightBounce()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Arc")));
    PrimaryActorTick.bCanEverTick=true;
    bReplicates=true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(30);
}

void ANightBounce::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ANightBounce,Payload);
    DOREPLIFETIME(ANightBounce,Released);
    DOREPLIFETIME(ANightBounce,Spent);
}

namespace
{
    // The preview and authority both advance along the same short chords.
    // The small sweep also catches lips and railings between frames.
    constexpr double Step=1./30.;
    constexpr int MaxSteps=180;
    FVector Travel(FVector Start,FVector Speed,int Index)
    {
        const double T=Index*Step;
        return Start+Speed*T-FVector(0,0,725.*T*T);
    }

    FVector VelocityFor(FRotator Aim)
    {
        Aim.Pitch=FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch),-82.,72.);
        return Aim.Vector()*2350.+FVector(0,0,135);
    }

    bool Segment(const UWorld& World,const AActor* OwnerActor,FVector Start,FVector& End)
    {
        FHitResult Hit;
        if(!World.SweepSingleByChannel(Hit,Start,End,FQuat::Identity,ECC_Visibility,
            FCollisionShape::MakeSphere(9.),FCollisionQueryParams(NAME_None,false,OwnerActor)))return false;
        End=Hit.Location;
        return true;
    }

    bool ShieldItem(int Kind)
    {
        return Kind==NightRules::Armor || FNightFruit::FromKind(Kind).Blue;
    }
}

bool ANightBounce::Preview(const ANightFighter& From,FRotator Look,TArray<FVector>& Path)
{
    Path.Reset();
    const FVector Start=From.AimOrigin(),Speed=VelocityFor(Look);
    Path.Add(Start);
    for(int I=1;I<=MaxSteps;++I)
    {
        FVector End=Travel(Start,Speed,I);
        const bool Hit=Segment(*From.GetWorld(),&From,Path.Last(),End);
        Path.Add(End);
        if(Hit)return true;
    }
    return false;
}

bool ANightBounce::Toss(ANightFighter& From,const FRotator* Aim,int Kind,bool Aimed)
{
    if(!From.HasAuthority() || !(Kind==NightRules::Tonic || Kind==NightRules::Armor || FNightFruit::IsFruit(Kind)))return false;
    const auto Look=Aim?*Aim:From.Sight();
    const FTransform Spawn(FRotator::ZeroRotator,From.AimOrigin());
    auto* Ball=From.GetWorld()->SpawnActorDeferred<ANightBounce>(StaticClass(),Spawn,&From);
    if(!Ball)return false;
    Ball->Payload=Kind;
    Ball->Motion=VelocityFor(Look);
    Ball->FootThrow=Kind==FNightFruit::BounceKind && IsFootThrow(Look.Pitch);
    Ball->Chain=!Aimed && Ball->FootThrow && From.GetCharacterMovement()->IsFalling();
    Ball->FinishSpawning(Spawn);
    From.CastAt=From.Now();
    From.CastKind=Kind;
    From.ForceNetUpdate();
    return true;
}

bool ANightBounce::Crush(ANightBuggy& Car,FVector Point,int Kind)
{
    if(!Car.HasAuthority() || !Car.HasDriver() || !FNightFruit::IsFruit(Kind) || Kind==FNightFruit::BounceKind)return false;
    const FTransform At(FRotator::ZeroRotator,Point);
    auto* Ball=Car.GetWorld()->SpawnActorDeferred<ANightBounce>(StaticClass(),At,&Car);
    if(!Ball)return false;
    Ball->Payload=Kind;
    Ball->Spent=true; // No held model, cast delay or flying projectile.
    Ball->FinishSpawning(At);
    Ball->Burst(Point);
    return true;
}

void ANightBounce::BeginPlay()
{
    Super::BeginPlay();
    if(Spent || !FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)return;
    Art=NewObject<UProceduralMeshComponent>(this);
    Art->SetupAttachment(GetRootComponent());
    Art->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Art->SetGenerateOverlapEvents(false);
    Art->SetCastShadow(false);
    ANightSupply::DressUtility(Art,Payload);
    Art->SetRelativeLocation(FVector(-5,0,-9));
    Art->SetVisibility(Released);
    Art->RegisterComponent();
}

void ANightBounce::OnRep_Released()
{
    if(Art && !Spent)Art->SetVisibility(true);
}

void ANightBounce::Push(UWorld& World,FVector Center,AActor* Ignore,bool Arrival)
{
    auto* Mode=World.GetAuthGameMode<ANightMode>();
    if(!Mode)return;
    const double Radius=Arrival?1000.:BerryRadius;
    for(ANightFighter* Other:Mode->Fighters)
    {
        if(!IsValid(Other) || Other->Guardian>0 || !Other->Standing() || Other->Ride ||
            Other->Gliding || Other->Staged || Other->Zipline())continue;
        const FVector Offset=Other->GetActorLocation()-Center;
        const double Distance=Offset.Size();
        if(Distance>=Radius || World.LineTraceTestByChannel(Center,Other->GetActorLocation(),
            ECC_Visibility,FCollisionQueryParams(NAME_None,false,Ignore)))continue;
        const double Force=1.-Distance/Radius;
        const FVector Away=Offset.SizeSquared2D()>1.?Offset.GetSafeNormal2D():FVector::ZeroVector;
        auto* Berry=Cast<ANightBounce>(Ignore);
        const bool Self=Berry && Berry->GetOwner()==Other;
        if(Self && Berry->FootThrow && Distance<=310.)
        {
            // A deliberate self-launch follows movement, even when the
            // projectile would land slightly ahead of a sprinting player.
            // Set a new, bounded arc on each click instead of adding impulses.
            const auto* Move=Other->GetCharacterMovement();
            const FVector Heading=NightWind::Steering(*Other);
            const double Pace=FMath::Clamp(Move->Velocity.Size2D()+250.,1820.,2120.);
            const auto Breeze=NightWind::At(World,FVector2D(Other->GetActorLocation()));
            const double Speed=Pace*Breeze.Carry(Heading);
            Other->LaunchCharacter(Heading*Speed+FVector(0,0,1510.),true,true);
#if !UE_BUILD_SHIPPING
            UE_LOG(LogTemp,Display,TEXT("Berry launch base=%.0f carry=%.4f gust=%.4f horizontal=%.1f direction=%.2f wind=%.2f"),
                Pace,Speed/Pace,Breeze.Strength,Speed,Heading.Rotation().Yaw,FVector(Breeze.Along,0.).Rotation().Yaw);
#endif
        }
        else if(Arrival)
            Other->LaunchCharacter((Away*950.+FVector(0,0,430.))*Force,false,false);
        else
        {
            const double Strength=FMath::Sqrt(Force);
            const double Side=1900.*FMath::Min(1.,Offset.Size2D()/120.);
            const FVector Drift=(Other->GetVelocity()*FVector(1,1,0)+Away*(Side*Strength)).GetClampedToMaxSize(2220.);
            const double Lift=FMath::Max(Other->GetVelocity().Z,1430.*Strength);
            Other->LaunchCharacter(Drift+FVector(0,0,Lift),true,true);
        }
        Other->ProtectLanding();
#if !UE_BUILD_SHIPPING
        UE_LOG(LogTemp,Display,TEXT("Wave push arrival=%d cm=%.0f force=%.2f"),int(Arrival),Distance,Force);
#endif
    }
}

void ANightBounce::ShowBurst()
{
    Age=0;
    if(Art)Art->DestroyComponent();
    if(!FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)return;
    Reef::FReefMesh Ring;
    const bool Berry=Payload==FNightFruit::BounceKind;
    const double Radius=Berry?BerryRadius:SplashRadius;
    Ring.Hoop(FVector::ZeroVector,Radius-12.,12,Reef::FPaint(Berry?0xbc69ff:ShieldItem(Payload)?0x54daff:0x83fa65,.3f,0,3));
    Ring.Hoop(FVector::ZeroVector,Radius*.82,6,Reef::FPaint(Berry?0xf1cfff:0xeafff6,.3f,0,2));
    Art=Ring.Render(GetRootComponent(),TEXT("Enamel"),false);
    Art->SetRelativeScale3D(FVector(.08,.08,1));
}

void ANightBounce::Tick(float Dt)
{
    Super::Tick(Dt);
    Age+=Dt;
    if(Spent)
    {
        const double U=FMath::Min(1.,Age/.38);
        if(Art)
        {
            if(U>=1.)Art->SetVisibility(false);
            else Art->SetRelativeScale3D(FVector(.08+.92*U,.08+.92*U,1.-U));
        }
        return;
    }
    if(!HasAuthority())return;
    if(!Released)
    {
        auto* From=Cast<ANightFighter>(GetOwner());
        if(Age<Windup)return;
        // The inventory receipt has already been spent. If the thrower
        // went down, complete the release at the committed location.
        Origin=IsValid(From) && From->Standing() && !From->HandsBusy() && !From->Gliding?
            From->AimOrigin():GetActorLocation();
        SetActorLocation(Origin);
        Released=true;
        OnRep_Released();
        ForceNetUpdate();
    }
    // A quick downward click keeps the original in-air chain. An aimed
    // throw always flies all the way to its previewed surface.
    if(Chain)
    {
        const double T=FMath::Min(1.,(Age-Windup)/.064);
        FVector End=FMath::Lerp(Origin,Origin-FVector(0,0,165),T);
        if(Segment(*GetWorld(),GetOwner(),GetActorLocation(),End) || T>=1.)Burst(End);
        else SetActorLocation(End);
        return;
    }
    while((Index+1)*Step<=Age-Windup)
    {
        FVector End=Travel(Origin,Motion,++Index);
        if(Segment(*GetWorld(),GetOwner(),GetActorLocation(),End)){Burst(End);return;}
        SetActorLocation(End);
        if(Index>=MaxSteps){Destroy();return;}
    }
}

void ANightBounce::Restore(FVector Where)
{
    auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Mode)return;
    const auto* Car=Cast<ANightBuggy>(GetOwner());
    const bool Blue=ShieldItem(Payload);
    const int Amount=FNightFruit::IsFruit(Payload)?15:25;
    for(ANightFighter* Target:Mode->Fighters)
    {
        if(!IsValid(Target) || !Target->Standing() || Target->Staged || Target->Gliding || Target->Guardian>0)continue;
        int32& Meter=Blue?Target->Shield:Target->Health;
        if(Meter>=100)continue;
        const int Seat=Car?Car->Place(Target):INDEX_NONE;
        const FVector To=Seat==INDEX_NONE?Target->GetActorLocation():Car->RiderPosition(Seat);
        if(FVector::DistSquared(To,Where)>FMath::Square(SplashRadius))continue;
        FCollisionQueryParams Sight(SCENE_QUERY_STAT(SupplySplash),false,Target);
        if(Car)Sight.AddIgnoredActor(Car); // The crushed fruit is inside this hull.
        if(GetWorld()->LineTraceTestByChannel(Where,To,ECC_Visibility,Sight))continue;
        const int Gain=FMath::Min(100-Meter,Amount);
        Meter+=Gain;
        Target->ForceNetUpdate();
        if(Target->Pilot)Target->Pilot->ClientPickup(FString::Printf(TEXT("+%d %s"),Gain,
            Blue?TEXT("shield"):TEXT("health")),false);
    }
}

void ANightBounce::Burst(FVector Where)
{
    SetActorLocation(Where);
    Spent=true;
    if(Payload==FNightFruit::BounceKind)Push(*GetWorld(),Where,this,false);
    else Restore(Where);
#if !UE_BUILD_SHIPPING
    if(!Cast<ANightBuggy>(GetOwner()))
        UE_LOG(LogTemp,Display,TEXT("Supply contact kind=%d age=%.3f %s"),Payload,Age,*Where.ToString());
#endif
    ShowBurst();
    ForceNetUpdate();
    SetLifeSpan(.45f);
}
