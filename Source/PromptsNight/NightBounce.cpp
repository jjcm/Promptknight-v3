#include "NightBounce.h"
#include "NightWind.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightFruitArt.h"
#include "NightBuggy.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"

namespace
{
    constexpr double BerryRadius=650.;
}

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
    DOREPLIFETIME(ANightBounce,Spent);
}

bool ANightBounce::Toss(ANightFighter& From,const FRotator* Aim)
{
    if(!From.HasAuthority())return false;
    FActorSpawnParameters Params;
    Params.Owner=&From;
    auto* Ball=From.GetWorld()->SpawnActor<ANightBounce>(From.AimOrigin(),FRotator::ZeroRotator,Params);
    if(!Ball)return false;
    const auto Look=Aim?*Aim:From.Sight();
    Ball->FootThrow=IsFootThrow(Look.Pitch);
    if(Ball->FootThrow && From.GetCharacterMovement()->IsFalling())
    {
        // A downward throw in flight bursts just below the player. Sweep
        // the short path too, so a floor can still stop the wave.
        const FVector End=From.GetActorLocation()-FVector(0,0,120);
        FHitResult Hit;
        const bool Contact=From.GetWorld()->SweepSingleByChannel(Hit,Ball->GetActorLocation(),End,
            FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(9.),FCollisionQueryParams(NAME_None,false,&From));
        Ball->Burst(Contact?Hit.Location:End);
    }
    else
    {
        Ball->Motion=Look.Vector()*2350.+FVector(0,0,135);
        Ball->SetLifeSpan(5.f);
    }
    return true;
}

void ANightBounce::BeginPlay()
{
    Super::BeginPlay();
    if(Spent || !FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)return;
    Reef::FReefMesh Mesh;
    NightFruitArt::Build(Mesh,1,3);
    const FBox Bounds(Mesh.P);
    for(auto& P:Mesh.P)P=(P-Bounds.GetCenter())*(12./FMath::Max(1.,Bounds.GetExtent().GetMax()));
    Art=Mesh.Render(GetRootComponent(),TEXT("Enamel"),false);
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
    Ring.Hoop(FVector::ZeroVector,BerryRadius-12.,12,Reef::FPaint(0xbc69ff,.3f,0,3));
    Ring.Hoop(FVector::ZeroVector,BerryRadius*.82,6,Reef::FPaint(0xf1cfff,.3f,0,2));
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
    const FVector Start=GetActorLocation();
    const FVector Gravity(0,0,-1450);
    const FVector End=Start+(Motion+Gravity*(.5*Dt))*Dt;
    Motion+=Gravity*Dt;
    FHitResult Hit;
    if(!GetWorld()->SweepSingleByChannel(Hit,Start,End,FQuat::Identity,ECC_Visibility,
        FCollisionShape::MakeSphere(9.),FCollisionQueryParams(NAME_None,false,GetOwner())))
    {
        SetActorLocation(End);
        return;
    }
    Burst(Hit.Location);
}

void ANightBounce::Burst(FVector Where)
{
    SetActorLocation(Where);
    Spent=true;
    Push(*GetWorld(),Where,this,false);
    ShowBurst();
    ForceNetUpdate();
    SetLifeSpan(.45f);
}
