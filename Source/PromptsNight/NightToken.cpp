#include "NightToken.h"
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightPilot.h"
#include "NightMode.h"
#include "NightBook.h"
#include "ReefGeometry.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

ANightToken::ANightToken()
{
    bReplicates=true;
    SetReplicateMovement(false);
    SetNetUpdateFrequency(6);
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Drop")));
    PrimaryActorTick.bCanEverTick=true;
}

void ANightToken::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ANightToken,Patient);
    DOREPLIFETIME(ANightToken,Path);
}

bool ANightToken::ForSquad(const FString& User) const
{
    auto* State=GetWorld()->GetGameState<ANightState>();
    return State && IsValid(Patient) && State->Squad(User,Patient->User);
}

bool ANightToken::IsNetRelevantFor(const AActor* RealViewer,const AActor*,const FVector&) const
{
    // Use the actual connection. Spectating another player cannot grant access.
    const auto* Viewer=Cast<ANightPilot>(RealViewer);
    const auto* Pawn=Viewer?Viewer->Fighter():nullptr;
    return Pawn && ForSquad(Pawn->User);
}

void ANightToken::Drop(ANightFighter& Fallen)
{
    Patient=&Fallen;
    Land(Fallen.GetActorLocation(),true);
}

void ANightToken::Land(FVector From,bool Toss)
{
    const auto Up=FVector::UpVector;
    FHitResult Hit;
    const FCollisionObjectQueryParams Ground(ECC_WorldStatic);
    const FCollisionQueryParams Ignore(SCENE_QUERY_STAT(RecoveryToken),false,Patient.Get());
    auto Support=[&](FVector At)
    {
        return GetWorld()->LineTraceSingleByObjectType(Hit,At,At-Up*52000.,Ground,Ignore) && !Hit.bStartPenetrating;
    };
    const FVector Spot=Support(From) || Support(From+Up*160.)?Hit.ImpactPoint:
        FVector(From.X,From.Y,ANightIsland::Height(From.X,From.Y));
    const FVector To=Spot+Up*10.;
    if(!Toss && To.Z>=From.Z-9.)return;
    Path.From=From;
    Path.To=To;
    Path.Start=NightRules::Now(GetWorld());
    Path.Launch=Toss?145.f:0.f;
    const double G=FMath::Max(100.,-double(GetWorld()->GetGravityZ()));
    const double Arc=Path.Launch*Path.Launch+2.*G*FMath::Max(0.,From.Z-To.Z);
    Path.Duration=float((Path.Launch+FMath::Sqrt(Arc))/G);
    SetActorLocation(To);
    CheckFloor=Path.Start+Path.Duration+.3f;
    ForceNetUpdate();
}

FVector ANightToken::Position() const
{
    const float Clock=NightRules::Now(GetWorld());
    const double T=Path.Progress(Clock);
    const double Hover=36.+4.*FMath::Sin(Clock*3.6f);
    return Path.At(T)+FVector(0,0,FMath::SmoothStep(.62,1.,T)*Hover);
}

bool ANightToken::CanTake(const ANightFighter& Other) const
{
    if(!HasAuthority() || !IsValid(Patient) || &Other==Patient || Other.Bot || !Other.Standing() ||
       !Other.Armed() || Other.Ride || Other.Zipline() || !IsValid(Other.Pilot) || !Other.Pilot->ActiveRound ||
       FVector::DistSquared(Other.GetActorLocation(),Position())>FMath::Square(179.) ||
       Path.Progress(NightRules::Now(GetWorld()))<1. || !ForSquad(Other.User))return false;
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(CollectToken),false,&Other);
    Sight.AddIgnoredActor(Patient.Get());
    return !GetWorld()->LineTraceTestByChannel(Other.GetActorLocation(),Position(),ECC_Visibility,Sight);
}

void ANightToken::Tick(float Dt)
{
    Super::Tick(Dt);
    if(HasAuthority())
    {
        auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
        if(!Mode || !Mode->Match || Mode->Match->Phase!=ENightPhase::Battle || !IsValid(Patient) ||
           Patient->ScoreIssued || Patient->Place<=1 || Patient->TokenRecovered ||
           !IsValid(Patient->Pilot) || !Patient->Pilot->ActiveRound){Destroy();return;}
        const float Clock=NightRules::Now(GetWorld());
        if(Clock>CheckFloor)
        {
            CheckFloor=Clock+.33f;
            Land(Path.To,false); // A destructible floor may have given way.
        }
        if(Path.Progress(Clock)>=1.)
        {
            for(ANightFighter* Other:Mode->Fighters)
            {
                if(!IsValid(Other) || !CanTake(*Other))continue;
                Patient->TokenRecovered=true;
                Patient->ForceNetUpdate();
                for(ANightFighter* Ally:Mode->Fighters)
                    if(IsValid(Ally) && Ally->Pilot && ForSquad(Ally->User))
                        Ally->Pilot->ClientPickup(Ally==Patient?
                            Other->Alias+TEXT(" recovered your token."):
                            Patient->Alias+TEXT("’s token recovered. Find an ambulance."),false);
                Destroy();
                return;
            }
        }
    }
    if(!FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)return;
    const auto* Local=Cast<ANightPilot>(GetWorld()->GetFirstPlayerController());
    const bool Show=Local && Local->Book && ForSquad(Local->Book->PlayerId);
    if(!Show){if(Medal)Medal->SetVisibility(false);return;}
    if(!Medal)Build();
    Medal->SetVisibility(true);
    Medal->SetWorldLocationAndRotation(Position(),FRotator(0,NightRules::Now(GetWorld())*82.f,0));
}

void ANightToken::Build()
{
    using namespace Reef;
    FReefMesh Coin;
    const FPaint Rim(0xfbc863,.29,.65),Ink(0x182246,.29,.25),Light(0x68fff0,.25,.12,2.5);
    const FQuat Face(V::RightVector,UE_HALF_PI);
    Coin.Drum(V::ZeroVector,21.,4.,Rim,40,Face);
    for(const double Side:{-1.,1.})
    {
        Coin.Drum(V(2.*Side,0,0),18.7,1.6,Ink,40,Face);
        Coin.Box(V(3.*Side,0,0),V(.95,4.,13.),Light);
        for(double Y:{-8.5,8.5})Coin.Box(V(3.*Side,Y,0),V(.95,4.5,4.),Light);
        for(double Y:{-11.,11.})for(double Z:{-11.,11.})
            Coin.Drum(V(3.*Side,Y,Z),1.3,.7,Rim,10,Face);
    }
    Medal=Coin.Render(GetRootComponent(),TEXT("Enamel"),false);
    Medal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Medal->SetCullDistance(20000.f);
}
