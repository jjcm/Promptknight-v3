#include "NightBurst.h"
#include "NightRules.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void FNightBurst::Eject(UWorld& World,FVector Point,FVector Axis,int Gun,int Model,int Seed)
{
    using namespace NightRules;
    using V=FVector;
    const auto* Pilot=World.GetFirstPlayerController();
    if(!Pilot || !Pilot->PlayerCameraManager || Gun<0 || Gun>=Ammo)return;
    const double Range=V::DistSquared(Point,Pilot->PlayerCameraManager->GetCameraLocation());
    if(Range>FMath::Square(8400.))return;
    const bool Hull=Gun==Shotgun;
    const bool Long=Gun==Sniper || Gun==Rifle;
    const bool Big=Gun==Sniper || Hull;
    FRandomStream Shots(Seed);
    for(int I=0;I<(Big?4:2);++I)
    {
        const V Speed=Axis*Shots.FRandRange(68,166)+V::UpVector*58+Shots.VRand()*22.;
        Emit(EPart::Mist,Point+Axis*4.,Speed,0xb7c5cf,Shots.FRandRange(11,18)*(Big?1.4f:1.f),
            Shots.FRandRange(.24f,.45f),6.f,-204.f,I*.024f);
    }
    if(Range>FMath::Square(2280.) || Casings.Num()>=42)return;
    const V Right=(V::UpVector^Axis).GetSafeNormal();
    if(Right.IsNearlyZero())return;
    const V Outlet=Point-Axis*(Long?43.:Hull?37.:19.)+Right*5.;
    const V Toss=Right*Shots.FRandRange(127,203)+V(0,0,Shots.FRandRange(115,168))-Axis*Shots.FRandRange(46,111);
    const V Step=Outlet+V(Toss.X,Toss.Y,0)*.62;
    double Floor=Outlet.Z-520.;
    FHitResult Hit;
    if(World.LineTraceSingleByObjectType(Hit,Step+V(0,0,12),Step-V(0,0,520),
        FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(Brass))))
        Floor=Hit.ImpactPoint.Z+1.1;
    const float Delay=Gun==Sniper?.17f:Hull && Model!=2?.14f:.012f;
    Casings.Add({Outlet,Toss,Shots.VRand(),Shots.FRand()*3.14,Shots.FRandRange(17.f,29.f),
        Hull?1.13:.76,Hull?3.36:Long?2.9:1.57,Floor,-Delay,0,Hull});
}
