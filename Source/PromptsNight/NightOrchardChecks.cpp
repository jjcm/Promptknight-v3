#include "NightOrchard.h"
#if !UE_BUILD_SHIPPING
#include "NightFruitArt.h"
#include "NightAtlas.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "NightIsland.h"
#include "NightPilot.h"
#include "NightMode.h"
#include "NightUse.h"
#include "InputKeyEventArgs.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"

void NightOrchardChecks(ANightPilot& Pilot,ANightMode& Mode,ANightFighter& Hero,TFunctionRef<void(const TCHAR*)> Capture)
{
    static int Step=0,Bed=-1,Jar=-1;
    static int Beds[2]={INDEX_NONE,INDEX_NONE};
    static int32 Green=0,BlueToken=0,SecondGreen=0;
    static float Until=0;
    const float T=Hero.Now();
    if(T<Until || Step<0)return;
    auto& State=*Mode.Match;
    auto& Island=*State.Island;
    auto& Patch=Island.Orchard;
    static const bool Album=FParse::Param(FCommandLine::Get(),TEXT("NightBotany"));
    static TWeakObjectPtr<ACameraActor> View;
    auto Lens=[&](FVector Center,FVector Axis,double Radius)
    {
        if(!Album || !FApp::CanEverRender())return;
        if(!View.IsValid())View=Hero.GetWorld()->SpawnActor<ACameraActor>();
        auto* Camera=View->GetCameraComponent();
        Camera->bConstrainAspectRatio=false;
        Camera->FieldOfView=48.f;
        Camera->PostProcessSettings.bOverride_MotionBlurAmount=true;
        Camera->PostProcessSettings.MotionBlurAmount=0.f;
        FVector Eye=Center+Axis*Radius+FVector(0,0,.18*Radius);
        View->SetActorLocationAndRotation(Eye,(Center-Eye).Rotation());
        Pilot.SetViewTarget(View.Get());
        if(auto* Hud=Pilot.GetHUD())Hud->bShowHUD=false;
        Hero.SetActorHiddenInGame(true);
    };
    auto Fail=[&](const TCHAR* Why)
    {
        UE_LOG(LogTemp,Error,TEXT("Harvest failed step %d bed %d jar %d. %s"),Step,Bed,Jar,Why);
        Step=-1;
        FPlatformMisc::RequestExitWithStatus(false,11);
    };
    auto Touch=[&](FKey Key=EKeys::B)
    {
        FInputKeyEventArgs Args{};
        Args.Key=Key;
        Args.Event=IE_Pressed;
        Args.AmountDepressed=1.f;
        Pilot.InputKey(Args);
        Args.Event=IE_Released;
        Args.AmountDepressed=0.f;
        Pilot.InputKey(Args);
    };
    auto Approach=[&](FVector P,double D)
    {
        for(int I=0;I<8;++I)
        {
            const double A=.25*UE_DOUBLE_PI*I;
            const auto Spot=ANightIsland::At(P.X-cos(A)*D,P.Y-sin(A)*D);
            if(!Island.Room(Spot,57.) || ANightIsland::Normal(Spot.X,Spot.Y).Z<.955)continue;
            const auto Angle=FRotator(0.,FMath::RadiansToDegrees(A),0.);
            Hero.SetActorLocationAndRotation(Spot+FVector(0,0,96),Angle,false,nullptr,ETeleportType::TeleportPhysics);
            Hero.GetCharacterMovement()->StopMovementImmediately();
            Pilot.SetControlRotation(FRotator(-11.,Angle.Yaw-47.,0.));
            return true;
        }
        return false;
    };

    if(!State.Practice || !Island.Ready())return Fail(TEXT("practice island required"));
    const float Interval=FApp::CanEverRender()?.73f:.15f;
    Until=T+Interval;
    if(Step==0)
    {
        FNightRecharge Test;
        if(Test.Advance(0,1.,true) || Test.Advance(0,12.999,true) || Test.Advance(0,13.,true)!=1 ||
           Test.Advance(1,23.4,true)!=11 || Test.Advance(11,47.,true)!=25 ||
           Test.Advance(76,99.,true)!=76 || Test.Advance(4,129.,true)!=4 ||
           Test.Advance(4,142.,false)!=4 || Test.Advance(4,189.,true)!=4)
            return Fail(TEXT("shield recovery timing, interruption or cap"));
        Test.Pause();
        if(Test.Advance(0,200.,true)!=0 || Test.Advance(0,211.9,true)!=0 || Test.Advance(0,212.,true)!=1)
            return Fail(TEXT("damage reset"));
        int Count[8][2]{};
        for(auto& Plant:Patch.Beds)if(Plant.Id!=INDEX_NONE)++Count[Plant.Region][Plant.Blue?1:0];
        for(int Region=0;Region<8;++Region)
        {
            if(!Count[Region][0] || !Count[Region][1])return Fail(TEXT("missing food in biome"));
            for(int Part=0;Part<3;++Part)
            {
                Reef::FReefMesh Mesh;
                NightFruitArt::Build(Mesh,Region,Part);
                if(Mesh.P.Num()<3 || Mesh.P.Num()!=Mesh.N.Num() || Mesh.P.Num()!=Mesh.UV.Num() ||
                   Mesh.P.Num()!=Mesh.Colors.Num() || Mesh.I.IsEmpty() || Mesh.I.Num()%3)return Fail(TEXT("incomplete mesh"));
                for(int I:Mesh.I)if(!Mesh.P.IsValidIndex(I))return Fail(TEXT("bad triangle"));
                for(auto& N:Mesh.N)if(N.ContainsNaN() || !N.IsNormalized())return Fail(TEXT("bad normal"));
                for(auto& P:Mesh.P)if(P.ContainsNaN() || P.Size()>295)return Fail(TEXT("bad geometry bounds"));
                UE_LOG(LogTemp,Display,TEXT("Harvest region %d (%d health, %d shield) part %d triangles %d"),
                    Region,Count[Region][0],Count[Region][1],Part,Mesh.I.Num()/3);
            }
        }
        if(Patch.Pots.Num()<45)return Fail(TEXT("insufficient nectar jars"));
        Hero.Health=55;Hero.Shield=50;
    }
    if(Step<48)
    {
        const int Region=Step/6;
        const bool Blue=(Step/3)%2!=0;
        if(Step%3==0)
        {
            Bed=INDEX_NONE;
            for(const auto& Root:Patch.Beds)
            {
                if(Root.Id<0 || Root.Bounce || Region!=Root.Region || Blue!=Root.Blue)continue;
                const auto P=Root.At.GetLocation();
                if(Album && (P.Z<380. || NightReach::Climate(FVector2D(P)).Weight[Region]<.83f))continue;
                if(!Approach(P,151.))continue;
                if(FNightUse(Hero).Fruit.Id==Root.Id){Bed=Root.Id;break;}
            }
            if(Bed==INDEX_NONE)return Fail(TEXT("no reachable fruit"));
            if(Album)
            {
                const auto& Plant=Patch.Beds[Bed];
                const float Degrees[]={37,-41,-52,41,52,67,-37,38};
                const auto Sight=FRotator(0,Degrees[Region],0).Vector();
                FBox Bounds(ForceInit);
                for(int Part:{0,Blue?2:1})
                {
                    Reef::FReefMesh Mesh;
                    NightFruitArt::Build(Mesh,Region,Part);
                    for(auto& Point:Mesh.P)Bounds+=FVector(Point);
                }
                const double Height=Bounds.Max.Z*Plant.At.GetScale3D().Z;
                Lens(Plant.At.GetLocation()+FVector(0,0,.5*Height),Plant.At.TransformVectorNoScale(Sight),
                     FMath::Max(Height*2.54,318.));
            }
        }
        if(Step%3==1)
        {
            if(FNightUse(Hero).Fruit.Id!=Bed)return Fail(TEXT("different target"));
            const FString Name=FString::Printf(TEXT("Fruit%02d%s"),Region,Blue?TEXT("Blue"):TEXT("Green"));
            Capture(*Name);
        }
        if(Step%3==2)
        {
            if(FNightFruit::Eat(Hero,Bed+1))return Fail(TEXT("forged or stale target accepted"));
            int32& Meter=Blue?Hero.Shield:Hero.Health;
            const int32 Before=Meter;
            Meter=100;
            Touch();
            if(!Patch.Ripe(State,Bed) || Meter!=100)return Fail(TEXT("wasted ripe fruit"));
            Meter=Region==7?97:Before;
            Touch();
            if(Hero.Health!=(Blue?55:Region==7?100:80) || Hero.Shield!=(!Blue?50:Region==7?100:75) ||
                Patch.Ripe(State,Bed) || FNightFruit::Eat(Hero,Bed))return Fail(TEXT("meter, availability or duplicate"));
            if(State.Harvest.IsEmpty() || State.Harvest.Last().Id!=Bed || !FMath::IsNearlyEqual(State.Harvest.Last().Until-T,75.f,.01f))
                return Fail(TEXT("missing regrowth clock"));
            Beds[int(Blue)]=Bed;
            State.Harvest.Last().Until=T+.05f;
            Hero.Health=55;Hero.Shield=50;
        }
    }
    if(Step==48)
    {
        if(!Patch.Ripe(State,Bed) || !State.Harvest.IsEmpty())return Fail(TEXT("fruit did not regrow"));
        for(int Id:Patch.Pots)
        {
            const auto& B=Island.Obstacles[Island.Architecture.Panels[Id].Boxes[0]];
            if(!Approach(B.Center,188.))continue;
            Jar=Id;
            Lens(B.Center,FVector(.8,-.6,0),332.);
            break;
        }
        if(Jar<0)return Fail(TEXT("no jar in reach"));
    }
    if(Step==49)Capture(TEXT("NectarJar"));
    if(Step==50)
    {
        const auto& B=Island.Obstacles[Island.Architecture.Panels[Jar].Boxes[0]];
        FHitResult Hit;
        if(!Hero.GetWorld()->LineTraceSingleByChannel(Hit,Hero.GetActorLocation(),B.Center,ECC_Visibility,
            FCollisionQueryParams(SCENE_QUERY_STAT(TestPot),false,&Hero)) || Island.Breakable(Hit)!=Jar)
            return Fail(TEXT("missing jar collision"));
        if(!Island.Strike(Jar,10,Hit.ImpactPoint,Hit.ImpactNormal) || Hero.Health!=55 ||
            !Island.Strike(Jar,50,Hit.ImpactPoint,Hit.ImpactNormal) || Hero.Health!=90 || !B.Gone ||
            Island.Strike(Jar,50,Hit.ImpactPoint,Hit.ImpactNormal) || Hero.Health!=90)return Fail(TEXT("jar heal once"));
        Until=T+.17f;
    }
    if(Step==51)Capture(TEXT("Splash"));
    // Revisit the last pair after the album. Two harvests of the same green
    // plant must be distinguishable even after a delayed use request.
    if(Step>=52)Until=T+.35f;
    auto& Bag=Hero.FruitBag;
    if(Step>=52 && Step<=55)
    {
        const bool Blue=Step%2!=0;
        Bed=Beds[int(Blue)];
        if(!Patch.Ripe(State,Bed) || !Approach(Patch.Beds[Bed].At.GetLocation(),151.) ||
           FNightUse(Hero).Fruit.Id!=Bed)return Fail(TEXT("no ripe fruit for packing"));
        if(Step==52)
        {
            if(!Bag.IsEmpty())return Fail(TEXT("eating also packed fruit"));
            Hero.Health=Hero.Shield=100;
        }
        if(Step==54)
        {
            Hero.EatFruit(BlueToken);
            if(Bag.Num()!=2 || !Bag.Contains(BlueToken) || Hero.Shield!=100)return Fail(TEXT("wasted stored fruit"));
            Hero.Health=65;
        }
        if(Step==55)Hero.Shield=50;
        const int Health=Hero.Health,Shield=Hero.Shield;
        if(FNightFruit::Stow(Hero,Bed+1))return Fail(TEXT("stale stow target"));
        if(Step<55)Touch(EKeys::E);
        if(Hero.Health!=Health || Hero.Shield!=Shield)return Fail(TEXT("packing restored a meter"));
        if(Step<55)
        {
            if(Bag.Num()!=Step-51 || Bag.Last()<=0 || State.Harvest.IsEmpty() || State.Harvest.Last().Id!=Bed ||
               Patch.Ripe(State,Bed) || FNightFruit::Stow(Hero,Bed))return Fail(TEXT("missing or duplicate stow"));
            const auto Stored=FNightFruit::FromToken(Bag.Last());
            if(Stored.Region!=Patch.Beds[Bed].Region || Stored.Blue!=Blue)return Fail(TEXT("wrong stored fruit"));
            if(Step==52)Green=Bag.Last();
            if(Step==53)BlueToken=Bag.Last();
            if(Step==54)SecondGreen=Bag.Last();
            State.Harvest.Last().Until=T+.05f;
        }
        else
        {
            if(Bag.Num()!=3 || Green==SecondGreen || !Patch.Ripe(State,Bed) || !Hero.CanPack(true))
                return Fail(TEXT("fruit capacity or identity"));
            // Fill both shield stacks before the direct eat. E must
            // leave the plant intact even when B can still benefit us.
            for(int I=0;I<3;++I)Bag.Add((200+I)*FNightFruit::Varieties+1);
            Hero.SyncStacks();
            Touch(EKeys::E);
            if(Hero.CanPack(true) || Bag.Num()!=6 || !Patch.Ripe(State,Bed))
                return Fail(TEXT("overflow picked a plant"));
            Touch();
            if(Hero.Shield!=75 || Hero.Health!=65 || Bag.Num()!=6 || Patch.Ripe(State,Bed))
                return Fail(TEXT("eat from plant with full stacks"));
            Bag.SetNum(3);
            Hero.SyncStacks();
        }
    }
    if(Step==56)
    {
        Hero.EatFruit(SecondGreen);
        if(Hero.Health!=90 || Hero.Shield!=75 || Bag.Num()!=2 || !Bag.Contains(Green) || !Bag.Contains(BlueToken))
            return Fail(TEXT("use exact green fruit"));
    }
    if(Step==57)
    {
        Hero.EatFruit(SecondGreen);
        if(Hero.Health!=90 || Hero.Shield!=75 || Bag.Num()!=2)return Fail(TEXT("stale fruit use"));
        Hero.EatFruit(BlueToken);
        if(Hero.Health!=90 || Hero.Shield!=100 || Bag.Num()!=1 || Bag[0]!=Green)return Fail(TEXT("use stored blue fruit"));
    }
    if(Step==58)
    {
        Hero.EatFruit(Green);
        if(Hero.Health!=100 || Hero.Shield!=100 || !Bag.IsEmpty())return Fail(TEXT("last fruit or health cap"));
        UE_LOG(LogTemp,Display,TEXT("Stored fruit passed. Pack, eat, capacity, full meters, duplicate requests and exact fruit."));
        UE_LOG(LogTemp,Display,TEXT("Harvest verified. 16 fruit, 8 regions, blocked double consumption, regrowth, range, jar damage and shield charge."));
        Step=-1;
        FPlatformMisc::RequestExit(false);
        return;
    }
    ++Step;
}
#endif
