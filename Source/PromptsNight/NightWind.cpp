#include "NightWind.h"
#include "NightAtlas.h"
#include "NightEcology.h"
#include "NightRules.h"
#include "NightFighter.h"
#include "NightBuggy.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"

FVector NightWind::Travel(const ANightFighter& Who)
{
    if(!Who.Standing() || Who.IsAiming || Who.LocalZoom>0.f || Who.Winner || Who.OnPodium)
        return FVector::ZeroVector;
    if(IsValid(Who.Ride))return Who.Ride->TravelVelocity();
    if(Who.Zipline())return Who.CableVelocity();
    return Who.GetVelocity();
}

FVector NightWind::Steering(const ANightFighter& Who)
{
    const auto* Move=Who.GetCharacterMovement();
    const FVector Wish=Move->GetCurrentAcceleration().GetSafeNormal2D();
    if(!Wish.IsNearlyZero())return Wish;
    return Move->Velocity.Size2D()>90.?Move->Velocity.GetSafeNormal2D():FVector::ZeroVector;
}

NightWind::FGust NightWind::Sample(int32 Seed,double Seconds,FVector2D Place)
{
    const auto Area=NightReach::Climate(Place);
    const double Plains=Area.Weight[int(ENightRegion::Windward)];
    if(Plains<=.05)return {};
    const double Open=FMath::SmoothStep(50.,640.,double(NightReach::Clearance(Place)));
    if(Open<=0.)return {};
    const double Z=NightReach::Height(Place.X,Place.Y);
    const double Field=FMath::SmoothStep(140.,810.,Z)*(1.-FMath::SmoothStep(7400.,10200.,Z));
    const double Phase=((uint32(Seed)*2654435761u)%9967)*.001;
    const FVector2D Trade(.909,.417);
    const double Pulse=FMath::Cos(.00056*((Place|Trade)-720.*Seconds)+.55*FMath::Sin(.00063*(Trade^Place))+Phase);
    const double Amount=Open*Field*FMath::SmoothStep(.05,.95,Plains)*FMath::SmoothStep(-.46,.85,Pulse);
    const double A=NightNature::Lee(Place);
    return {FVector2D(FMath::Cos(A),FMath::Sin(A)),Amount};
}

NightWind::FGust NightWind::At(const UWorld& World,FVector2D Place)
{
    const auto* State=World.GetGameState<ANightState>();
    if(!State || !State->OnIsland())return {};
    return Sample(State->Seed,State->BattleSeconds(),Place);
}
