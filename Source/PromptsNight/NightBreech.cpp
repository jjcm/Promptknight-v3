#include "NightBurst.h"
#include "NightFighter.h"
#include "NightImprints.h"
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

void FNightBurst::Strike(FVector Point,FVector Normal,ENightStrike Contact,int Seed)
{
    const bool Steel=Contact==ENightStrike::Metal;
    const bool Panel=Contact==ENightStrike::Panel;
    const FVector N=Normal.GetSafeNormal(SMALL_NUMBER,FVector::UpVector);
    uint32 Hue=Steel?0xa5b0be:0xe0ac69;
    if(!Steel && !Panel)
    {
        // Use the same biome weights as footsteps and tracks, including
        // partial snow cover. No additional physics scene query is needed.
        constexpr uint32 Soil[]={0x997959,0xdde6f5,0xab9552,0xe7bc81,0xc7dcd9,0x6d5747,0xbba081,0xa59894};
        static_assert(UE_ARRAY_COUNT(Soil)==ShoalArt::FFooting::Count);
        const auto Mix=ShoalArt::Underfoot(Point,FHitResult{});
        int Dominant=0;
        for(int I=1;I<ShoalArt::FFooting::Count;++I)
            if(Mix.Weight[I]>Mix.Weight[Dominant])Dominant=I;
        Hue=Soil[Dominant];
    }
    FRandomStream Scatter(Seed);
    for(int I=0;I<(Steel?2:6);++I)
    {
        const FVector Speed=Scatter.VRandCone(N,1.31f)*Scatter.FRandRange(51,166)+FVector(0,0,58);
        Emit(EPart::Mist,Point+N*2,Speed,Hue,Scatter.FRandRange(16,32)*(Steel?.51f:1.f),
            Scatter.FRandRange(.29f,.56f),3.3f,98.f,.012f*I);
        if(!Steel)Emit(EPart::Fleck,Point+N*1.68,Speed*1.27,Hue,Scatter.FRandRange(.8f,1.88f),
            .32f,1.1f,863.f);
    }
}
