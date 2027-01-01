#include "NightPilot.h"
#if !UE_BUILD_SHIPPING
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightMode.h"
#include "NightChest.h"
#include "NightSupply.h"
#include "NightSound.h"
#include "Components/BoxComponent.h"
#include "NightBuggy.h"
#include "NightCabin.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

namespace
{
    struct FRunUp
    {
        FVector Toe,Forward;
        int Room=INDEX_NONE;
        double Lane=0.;
    };

    // Find long sloping roofs which meet the ground below a walkable loft.
    // Use the collision boxes, the same in a rendered or headless match.
    TArray<FRunUp> WalkCourse(const ANightIsland& Land)
    {
        TArray<FRunUp> Result;
        for(const auto& B:Land.Obstacles)
        {
            if(!Land.Architecture.IsLive(B.Panel) || Land.Architecture.Panels[B.Panel].Type!=ENightPart::Roof ||
               B.Extent.Y<200. || B.Extent.X<90. || B.Extent.Z>40.)continue;
            FVector Axis=B.Rotation.GetAxisX();
            if(Axis.Z<0.)Axis=-Axis;
            if(Axis.Z<.15 || Axis.Z>.68)continue;
            const FVector Toe=B.Center+B.Rotation.GetAxisZ()*B.Extent.Z-Axis*B.Extent.X;
            if(FMath::Abs(Toe.Z-ANightIsland::Height(Toe.X,Toe.Y))>38.)continue;
            const FVector Along=Axis.GetSafeNormal2D();
            for(int I=0;I<Land.Architecture.Rooms.Num();++I)
            {
                const auto& Bed=Land.Architecture.Rooms[I];
                const auto D=Bed.Foot-Toe;
                const double Across=D|(FVector::UpVector^Along);
                if(Bed.Floor>=0 && D.Z>190. && D.Z<500. && (D|Along)>450. && (D|Along)<1300. && FMath::Abs(Across)<420.)
                {
                    Result.Add({Toe,Along,I,Across});
                    break;
                }
            }
        }
        return Result;
    }
}

void NightRampChecks(ANightPilot& Pilot,ANightFighter& Hero,ANightMode& Host,int Frame,TFunctionRef<void(const TCHAR*)> Capture)
{
    auto& Land=*Host.Match->Island.Get();
    const auto* Cmd=FCommandLine::Get();
    auto Fail=[](const TCHAR* Text)
    {
        UE_LOG(LogTemp,Error,TEXT("Ramp failed %s"),Text);
        FPlatformMisc::RequestExitWithStatus(false,21);
    };
    auto Input=[&](FKey Key,bool On)
    {
        FInputKeyEventArgs Args{};
        Args.Key=Key;Args.Event=On?IE_Pressed:IE_Released;
        Args.AmountDepressed=On?1.f:0.f;
        Pilot.InputKey(Args);
    };
    static const bool Audio=FParse::Param(Cmd,TEXT("DeterministicAudio"));
    static int Tail=0;
    if(Tail)
    {
        if(++Tail>100)FPlatformMisc::RequestExit(false);
        return;
    }
    static TArray<FRunUp> Runs;
    static int Index=0,Single=-1,Seats=1,Start=0,Loot=0,Total=0,Clear=0,Won=0,Stock=0;
    static float Run=900.f,Side=0.f,Turn=0.f;
    static ANightBuggy* Car=nullptr;
    static TWeakObjectPtr<ANightChest> Box;
    static TWeakObjectPtr<ACameraActor> SideView;
    static TArray<TWeakObjectPtr<ANightChest>> Guard;
    static bool Film=false,Trace=false,Launch=false,Landed=false;
    static int Call=0,Still=0;
    static const bool Retry=FParse::Param(Cmd,TEXT("NightRampRetry"));
    static const bool Abort=FParse::Param(Cmd,TEXT("NightRampAbort"));
    static const bool TurnAway=FParse::Param(Cmd,TEXT("NightRampTurnAway"));
    enum class EAttempt {Driving,Backing,Retrying,Turning,Braking};
    static EAttempt Attempt=EAttempt::Driving;
    static double Entry,Exit,Max,Rise,Lift,Flight,FirstLoss;
    static int InitialHP=0;
    static int Guards=0,Settled=0;
    static const bool Check=FParse::Param(Cmd,TEXT("NightExpectBreak"));
    static const bool Spent=FParse::Param(Cmd,TEXT("NightRampSpent"));
    static const bool Safe=FParse::Param(Cmd,TEXT("NightExpectIntact"));
    static const bool LootCam=FParse::Param(Cmd,TEXT("NightRampLoot"));
    static const bool Track=LootCam || FParse::Param(Cmd,TEXT("NightRampTrack"));
    const double Hz=FApp::UseFixedTimeStep()?1./FApp::GetFixedDeltaTime():30.;
    if(!Frame)
    {
        Runs=WalkCourse(Land);
        FParse::Value(Cmd,TEXT("NightRampSlot="),Single);
        FParse::Value(Cmd,TEXT("NightSeats="),Seats);
        FParse::Value(Cmd,TEXT("NightRunup="),Run);
        FParse::Value(Cmd,TEXT("NightOffset="),Side);
        FParse::Value(Cmd,TEXT("NightApproach="),Turn);
        Film=FParse::Param(Cmd,TEXT("NightRampFilm"));
        Trace=FParse::Param(Cmd,TEXT("NightRampTrace"));
        if(Single>=0)Index=Single;
        if((Check && Safe) || (Spent && !Check) || int(Retry)+int(Abort)+int(TurnAway)>1)
            return Fail(TEXT("contradictory expectations"));
        if(Single<0 && Runs.Num()!=Land.Architecture.Pavilions.Num())return Fail(TEXT("incomplete course"));
        if(Track)
        {
            SideView=Host.GetWorld()->SpawnActor<ACameraActor>();
            if(!SideView.IsValid())return Fail(TEXT("trackside camera"));
            // Carry over the player's exposure, bloom and colour treatment.
            FMinimalViewInfo View;
            Hero.CalcCamera(0.f,View);
            auto* Lens=SideView->GetCameraComponent();
            Lens->PostProcessSettings=View.PostProcessSettings;
            Lens->bConstrainAspectRatio=false;
            Lens->SetFieldOfView(68.f);
        }
        if(!Runs.IsValidIndex(Index) || (Film && Single<0))return Fail(TEXT("no route"));
        UE_LOG(LogTemp,Display,TEXT("Ramp routes %d seats %d"),Runs.Num(),Seats);
    }
    const auto& Route=Runs[Index];
    const FVector Forward=Route.Forward,Right=FVector::UpVector^Forward;
    const FVector Approach=Forward.RotateAngleAxis(Turn*FMath::Sign(Route.Lane),FVector::UpVector);
    const FVector Base=Route.Toe+Right*Side*FMath::Sign(Route.Lane);
    const auto Look=FRotator(-11.,Approach.Rotation().Yaw,0.);
    const int Age=Frame-Start;
    const int Drive=FMath::RoundToInt(23.*Hz/30.);
    if(!Age)
    {
        FVector Here=Base-Approach*Run;
        Here.Z=ANightIsland::Height(Here.X,Here.Y)+3.;
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=Host.GetWorld()->SpawnActor<ANightBuggy>(Here,Approach.Rotation(),Spawn);
        if(!Car)return Fail(TEXT("spawn"));
        Car->SetLayout(Seats);
        Car->Edition=FParse::Param(Cmd,TEXT("NightSpecialCar"));
        Entry=Exit=Rise=Lift=Flight=0.;Max=-Run;Launch=Landed=false;
        InitialHP=Car->HP;
        Call=0;
        Still=0;
        Attempt=EAttempt::Driving;
        FirstLoss=-1.;
        Loot=Host.Items.Num();
        Box.Reset();
        const auto& Socket=Land.Architecture.Rooms[Route.Room];
        Guard.Reset();
        for(ANightChest* Chest:Host.Chests)if(IsValid(Chest) && Chest->Closed())
        {
            if(Chest->Socket==Route.Room)Box=Chest;
            else if(FVector::DistSquared(Chest->GetActorLocation(),Socket.Foot)<FMath::Square(1100.))
                Guard.Add(Chest);
        }
        if(Box.IsValid())
        {
            ++Stock;
            if(Spent)
            {
                const auto Beside=Box->GetActorLocation()+Box->GetActorForwardVector()*123.+FVector(0,0,91);
                Hero.SetActorLocation(Beside,false,nullptr,ETeleportType::TeleportPhysics);
                if(!Box->Open(&Hero) || Host.Items.Num()!=Loot+2)return Fail(TEXT("open before drive"));
            }
        }
        Hero.SetActorLocation(Here+FVector(0,0,102));
        Hero.GetCharacterMovement()->StopMovementImmediately();
        Hero.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Hero.Health=Hero.Shield=100;
        Pilot.SetControlRotation(Look);
        if(!Car->Board(Hero))return Fail(*FString::Printf(TEXT("board at course %d"),Index));
        if(FParse::Param(Cmd,TEXT("NightRampNoRail")))
        {
            // Break the first rail as a player would. Find it in the shooting
            // lane so that the test is independent of the panel draw order.
            const auto Ray=Route.Toe+Right*145.+FVector(0,0,352.);
            FHitResult Hit;
            if(!Host.GetWorld()->LineTraceSingleByChannel(Hit,Ray,Ray+Forward*820.,ECC_Visibility) ||
               Hit.GetActor()!=&Land)return Fail(TEXT("find railing"));
            const int Rail=Land.Breakable(Hit);
            if(!Land.Architecture.IsLive(Rail) || Land.Architecture.Panels[Rail].Type!=ENightPart::Timber ||
               !Land.Strike(Rail,Land.Architecture.Panels[Rail].Remaining,Hit.ImpactPoint,-Forward) ||
               Land.Architecture.IsLive(Rail) || (Box.IsValid() && !Box->Closed()))
                return Fail(TEXT("break railing"));
        }
        if(Check && !Film && Box.IsValid() && !Spent)
        {
            Box->Locked=true;
            if(Box->Smash(*Car) || !Box->Closed() || Host.Items.Num()!=Loot)return Fail(TEXT("locked case"));
            Box->Locked=false;
        }
    }
    if(Age==Drive)
    {
        Input(EKeys::W,true);
        if(!FParse::Param(Cmd,TEXT("NightCoast")))Input(EKeys::LeftShift,true);
    }
    const FVector D=Car->GetActorLocation()-Route.Toe;
    const double U=D|Forward;
    if(!Call && Car->Motor.Sample.Ramp)
    {
        Call=Car->Motor.Sample.Ramp;
        UE_LOG(LogTemp,Display,TEXT("Ramp call route=%d plan=%d u=%.1f speed=%.1f frame=%d"),
            Index,Call,U,Car->Speed(),Age);
    }
    if(TurnAway && Call>0 && Attempt==EAttempt::Driving)
    {
        Input(EKeys::D,true);
        Attempt=EAttempt::Turning;
    }
    // Wait for steering alone to cancel the call. Only then brake, so
    // the fixture won't keep circling back into the mill.
    if((Abort && Call>0 && Attempt==EAttempt::Driving) ||
       (Attempt==EAttempt::Turning && !Car->Motor.Sample.Ramp && Car->Speed()>0.f && U<0.))
    {
        if(TurnAway)Input(EKeys::D,false);
        Input(EKeys::W,false);
        Input(EKeys::LeftShift,false);
        Input(EKeys::SpaceBar,true);
        Attempt=EAttempt::Braking;
    }
    if(Retry && Attempt==EAttempt::Driving && Call<0 && U>300. && FMath::Abs(Car->Speed())<1.f)
    {
        if(++Still>=Hz*.5)
        {
            if(Car->HP!=InitialHP || (Box.IsValid() && !Box->Closed()))return Fail(TEXT("damaged before retry"));
            Input(EKeys::W,false);
            Input(EKeys::LeftShift,false);
            Input(EKeys::S,true);
            Attempt=EAttempt::Backing;
        }
    }
    if(Attempt==EAttempt::Backing && U< -740.)
    {
        if(Car->Motor.Sample.Ramp)return Fail(TEXT("stale decision in reverse"));
        Input(EKeys::S,false);
        Input(EKeys::W,true);
        Input(EKeys::LeftShift,true);
        Call=0;
        Entry=0.;
        Attempt=EAttempt::Retrying;
    }
    Max=FMath::Max(Max,U);
    if(FirstLoss<0. && Car->HP<InitialHP)
    {
        if(Check && U<1610.)return Fail(TEXT("damage before clearing roof"));
        FirstLoss=FMath::Max(0.,U);
    }
    if(!Entry && U>=-200.)Entry=Car->Speed();
    if(U>0 && U<2600)
    {
        Rise=FMath::Max(Rise,D.Z);
        Lift=FMath::Max(Lift,double(Car->Motor.Fall));
        Launch|=Car->Airborne() && D.Z>305.;
    }
    if(!Exit && U>1610.)Exit=Car->Speed();
    if(Launch && !Landed)
    {
        if(Car->Airborne())Flight+=1./Hz;
        else if(Exit>0.)Landed=true;
    }
    if(SideView.IsValid())
    {
        // Observe through a separate camera. The car still uses the same
        // input and collision. Do not rotate the controller with the lens.
        const double Sign=FMath::Sign(Route.Lane);
        const FVector Eye=Route.Toe+Forward*(1290.+.23*(U-900.))+Right*Sign*1470.+FVector(0,0,760.);
        const FVector Aim=Route.Toe+Forward*FMath::Lerp(U,860.,.37)+FVector(0,0,182.+D.Z*.62);
        if(LootCam)
        {
            const auto Foot=Land.Architecture.Rooms[Route.Room].Foot;
            const auto Perch=Foot-Right*Sign*471.+Forward*154.+FVector(0,0,177.);
            const double Shift=FMath::SmoothStep(560.,2050.,U);
            const double AgeOfSpill=Box.IsValid()?NightRules::Now(Hero.GetWorld())-Box->Opened:0.;
            const double Follow=FMath::SmoothStep(.14,.56,AgeOfSpill)*(1.-FMath::SmoothStep(.75,1.46,AgeOfSpill));
            const auto Focus=Foot-Right*Sign*(220.-213.*Shift)-Forward*(68.-112.*Shift)+FVector(0,0,76.+127.*Follow);
            SideView->SetActorLocationAndRotation(Perch,(Focus-Perch).Rotation());
            SideView->GetCameraComponent()->SetFieldOfView(85.f);
        }
        else SideView->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
        if(Pilot.GetViewTarget()!=SideView.Get())Pilot.SetViewTarget(SideView.Get());
    }
    if(Trace && Age>=Drive && U>-665.)
        UE_LOG(LogTemp,Display,TEXT("Ascent %d f=%d u=%.1f side=%.1f z=%.1f v=%.0f p=%.1f fall=%.0f air=%d hp=%d"),
            Index,Age,U,D|Right,D.Z,Car->Speed(),Car->Motor.Angle.Pitch,double(Car->Motor.Fall),int(Car->Airborne()),Car->HP);
    if(Film)Capture(*FString::Printf(TEXT("road%04d"),Frame));
    const double Limit=Film?155./30.:Retry?12.:7.5;
    if(Age<Drive+FMath::RoundToInt(Limit*Hz) && (Film || !Landed || U<4400.))return;
    Input(EKeys::W,false);
    Input(EKeys::LeftShift,false);
    if(Abort || TurnAway)Input(EKeys::SpaceBar,false);
    const bool Burst=Box.IsValid() && !Box->Closed();
    ++Total;
    const bool Through=Launch && Exit>850. && Car->HP>0;
    if(Through)++Clear;
    if(Landed)++Settled;
    for(const auto& Other:Guard)
    {
        if(!Other.IsValid() || !Other->Closed())return Fail(TEXT("unrelated case opened"));
        ++Guards;
    }
    const auto& Socket=Land.Architecture.Rooms[Route.Room];
    const auto* Loft=Land.Architecture.Pavilions.FindByPredicate([&](const auto& P){return P.Deck==Socket.Floor;});
    if(!Loft || !Land.Architecture.IsLive(Socket.Floor))return Fail(TEXT("support"));
    int Broken=0;
    for(int Id:Loft->Members)if(!Land.Architecture.IsLive(Id))++Broken;
    if(Check && (!Through || !Landed || Broken!=Loft->Members.Num() || (Box.IsValid() && !Burst)))
        return Fail(*FString::Printf(TEXT("course %d fly=%d exit=%.1f landed=%d panels=%d"),Index,int(Launch),Exit,int(Landed),Broken));
    if(Safe && (Burst || Broken==Loft->Members.Num()))return Fail(TEXT("false positive"));
    // A stop at the toe may have a new negative call. Only an armed
    // launch or a real break would mean that the brake was ignored.
    if((Abort || TurnAway) && (Attempt!=EAttempt::Braking || Broken || Burst || Car->Motor.Sample.Ramp>0 ||
       FMath::Abs(Car->Speed())>1.f || Car->HP!=InitialHP))return Fail(TEXT("braking after the call"));
    if(Retry && (Attempt!=EAttempt::Retrying || Call<=0 || !Through || !Landed))
        return Fail(TEXT("reverse and retry"));
    if(FParse::Param(Cmd,TEXT("NightExpectSplit")))
    {
        const bool Over=Through && Landed && Exit*.036>=ANightBuggy::ExitKmh-.01 && Broken==Loft->Members.Num() &&
            (!Box.IsValid() || Burst) && (FirstLoss<0. || FirstLoss>1610.);
        const bool Held=!Broken && !Burst && !Exit && Max>300. && Car->HP==InitialHP &&
            FMath::Abs(Car->Speed())<1.f && !Car->Airborne();
        if(!(Call>0?Over:Call<0 && Held))
            return Fail(*FString::Printf(TEXT("split route=%d call=%d exit=%.1f max=%.1f pace=%.1f hp=%d air=%d panels=%d"),
                Index,Call,Exit,Max,Car->Speed(),Car->HP,int(Car->Airborne()),Broken));
    }
    if(Burst)
    {
        ++Won;
        if(Box->Case->GetCollisionEnabled()!=ECollisionEnabled::NoCollision || Box->Smash(*Car) ||
           Box->Open(&Hero) || Host.Items.Num()!=Loot+2)return Fail(TEXT("case receipt"));
        const auto Hand=Box->GetActorLocation()+FVector(0,0,93);
        for(int I=Loot;I<Loot+2;++I)
        {
            const auto* Drop=Host.Items[I].Get();
            if(!IsValid(Drop) || Drop->InFlight())return Fail(TEXT("missing or airborne item"));
            const auto Target=Drop->GetActorLocation()+FVector(0,0,50);
            if(FMath::Abs(Target.Z-Hand.Z)>68. || FVector::Dist(Hand,Target)>NightRules::CollectRadius ||
               Hero.GetWorld()->LineTraceTestByChannel(Hand,Target,ECC_Visibility))
                return Fail(TEXT("unreachable item"));
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Ramp route=%d room=%d lane=%.0f entry=%.0f exit=%.0f max=%.0f rise=%.0f lift=%.0f fly=%d hp=%d chest=%d items=%d flight=%.2f panels=%d firstLoss=%.0f"),
        Index,Route.Room,Route.Lane,Entry,Exit,Max,Rise,Lift,int(Launch),Car->HP,Box.IsValid()?int(Burst):-1,Host.Items.Num()-Loot,Flight,Broken,FirstLoss);
    if(Single>=0 || ++Index==Runs.Num())
    {
        UE_LOG(LogTemp,Display,TEXT("Ramp result %d runs %d through %d stocked %d broken %d landed %d other chests safe"),Total,Clear,Stock,Won,Settled,Guards);
        if(Audio)
        {
            Hero.GetWorld()->GetSubsystem<UNightSound>()->FinishBounce();
            Tail=1;
        }
        else FPlatformMisc::RequestExit(false);
        return;
    }
    Car->Leave(true);
    Car->Destroy();
    Start=Frame+1;
}

// Exercise a remote driver on a normal listen server. Socket IDs and
// footing are host-only, so identify the chest by the replicated position.
void NightRampCrew(ANightPilot& Pilot,ANightFighter& Hero,ANightIsland& Land,bool Server,
    TFunctionRef<void(const TCHAR*)> Capture)
{
    auto* World=Hero.GetWorld();
    if(!Land.Ready())return;
    auto Fail=[](const TCHAR* Why)
    {
        UE_LOG(LogTemp,Error,TEXT("Ramp crew failed %s"),Why);
        FPlatformMisc::RequestExitWithStatus(false,21);
    };
    static double Began=-1.,Ready=-1.,Done=-1.,Last=0.,Snap=0.;
    static FRunUp Route;
    static TWeakObjectPtr<ANightBuggy> Car;
    static TWeakObjectPtr<ANightChest> Box;
    static bool Held=false,Passed=false,Seen=false;
    static int Call=0;
    static double Stationary=-1.;
    static const bool Boundary=FParse::Param(FCommandLine::Get(),TEXT("NightRampBoundary"));
    static const bool ExpectStop=FParse::Param(FCommandLine::Get(),TEXT("NightRampStop"));
    static const bool Cancel=FParse::Param(FCommandLine::Get(),TEXT("NightRampAbort"));
    static double BrakeDue=-1.;
    const double Now=World->GetTimeSeconds();
    if(Done>=0.)
    {
        if(Now-Done>(Server?4.5:.6))FPlatformMisc::RequestExit(false);
        return;
    }
    if(Began<0.)
    {
        const auto Runs=WalkCourse(Land);
        int Slot=0;
        if(!FParse::Value(FCommandLine::Get(),TEXT("NightRampSlot="),Slot) || !Runs.IsValidIndex(Slot))return Fail(TEXT("choose a stocked ramp"));
        Route=Runs[Slot];
        UE_LOG(LogTemp,Display,TEXT("Ramp crew socket=%d"),Route.Room);
        Began=Now;
        if(Server)
        {
            auto* Host=World->GetAuthGameMode<ANightMode>();
            if(!Host || Host->Pilots.Num()!=2)return Fail(TEXT("need two seats"));
            auto* Remote=Host->Pilots[0]==&Pilot?Host->Pilots[1]->Fighter():Host->Pilots[0]->Fighter();
            if(!Remote)return Fail(TEXT("no guest"));
            float Run=1900.f;
            FParse::Value(FCommandLine::Get(),TEXT("NightRunup="),Run);
            const FVector Here=Route.Toe-Route.Forward*Run;
            const FVector Watch=Route.Toe+(FVector::UpVector^Route.Forward)*1240.;
            const FVector At=ANightIsland::At(Here.X,Here.Y,3.);
            for(ANightFighter* Rider:{Remote,&Hero})
            {
                Rider->Gliding=false;
                Rider->GetCharacterMovement()->StopMovementImmediately();
                Rider->SetActorLocation(Rider==Remote?At+FVector(0,0,99):ANightIsland::At(Watch.X,Watch.Y,102),
                    false,nullptr,ETeleportType::TeleportPhysics);
                Rider->Health=Rider->Shield=100;
                Rider->ForceNetUpdate();
            }
            Car=World->SpawnActor<ANightBuggy>(At,Route.Forward.Rotation());
            if(!Car.IsValid() || !Car->Board(*Remote))return Fail(TEXT("board guest"));
        }
    }
    if(Now-Began>19.)return Fail(TEXT("replication deadline"));
    const auto& Socket=Land.Architecture.Rooms[Route.Room];
    if(!Server)Car=Hero.Ride.Get();
    if(!Car.IsValid())return;
    if(!Box.IsValid())
        for(TActorIterator<ANightChest> It(World);It;++It)
            if(FVector::DistSquared(It->GetActorLocation(),Socket.Foot)<100.){Box=*It;break;}
    if(!Box.IsValid())return;
    const auto* Loft=Land.Architecture.Pavilions.FindByPredicate([&](const auto& P){return P.Deck==Socket.Floor;});
    if(!Loft || !Land.Architecture.IsLive(Socket.Floor))return Fail(TEXT("missing deck"));
    auto Bodies=[&](bool Solid)
    {
        for(int Id:Loft->Members)
            for(int Shape:Land.Architecture.Panels[Id].Boxes)
                if(!Land.CheckBody(Shape,Solid))return false;
        return true;
    };
    if(!Seen)
    {
        if(!Box->Closed() || Box->Case->GetCollisionEnabled()==ECollisionEnabled::NoCollision)return Fail(TEXT("initial chest"));
        // Exercise a rejected prediction before pressing the accelerator.
        // The host makes no edit, so every predicted body must return.
        if(!Server && !FApp::CanEverRender())
        {
            if(!Bodies(true) || !Land.PreviewBurst(*Loft,Loft->Members[0],Socket.Foot,-Route.Forward) ||
               !Bodies(false) || !Box->Closed())return Fail(TEXT("prediction"));
            for(int Id:Loft->Members)if(!Land.Architecture.IsLive(Id))return Fail(TEXT("predicted wear"));
        }
        Seen=true;
        Ready=Now;
        Last=(Car->GetActorLocation()-Route.Toe)|Route.Forward;
    }
    const FVector D=Car->GetActorLocation()-Route.Toe;
    const double U=D|Route.Forward;
    // A long first frame followed by a slow listen host and driver can
    // make the input replay run several metres ahead of the last pose.
    static const bool Stalls=FParse::Param(FCommandLine::Get(),TEXT("NightRampHitch"));
    if(Stalls && (Server || Held) && Now-Ready<3.4)
        FPlatformProcess::Sleep(Server?.105f:.084f);
    auto Input=[&](FKey Key,bool On)
    {
        FInputKeyEventArgs Args{};
        Args.Key=Key;Args.Event=On?IE_Pressed:IE_Released;
        Args.AmountDepressed=On?1.f:0.f;
        Pilot.InputKey(Args);
    };
    if(!Server && !Held)
    {
        // The rejected prediction above deliberately hides collision for
        // 0.75 s. Verify its rollback before applying the driving checks,
        // including the intact rail required throughout a short run.
        if(Now-Ready<=1.4)return;
        if(!Box->Closed() || !Bodies(true))return Fail(TEXT("prediction rollback"));
        if(!FApp::CanEverRender())UE_LOG(LogTemp,Display,TEXT("Ramp crew rollback passed"));
        Pilot.SetControlRotation(FRotator(-10.,Route.Forward.Rotation().Yaw,0.));
        Input(EKeys::W,true);
        if(!Boundary)Input(EKeys::LeftShift,true);
        // The next tick sees the whole stall and the new throttle
        // together, before the host can acknowledge the first input.
        if(Stalls)
        {
            UE_LOG(LogTemp,Display,TEXT("Ramp crew hitch before throttle"));
            FPlatformProcess::Sleep(.335f);
        }
        Held=true;
    }
    if(Boundary && U>-1250. && U<2400.)
        UE_LOG(LogTemp,Display,TEXT("Ramp sample s=%d time=%.4f u=%.2f speed=%.2f dt=%.6f call=%d keys=%d"),
            int(Server),Now,U,Car->Speed(),World->GetDeltaSeconds(),int(Car->Motor.Sample.Ramp),int(Car->Motor.Keys));
    if(!Call && Car->Motor.Sample.Ramp)
    {
        Call=Car->Motor.Sample.Ramp;
        UE_LOG(LogTemp,Display,TEXT("Ramp crew decision time=%.4f call=%d u=%.1f speed=%.1f"),
            Now,Call,U,Car->Speed());
        if((!Boundary && (Call<0)!=ExpectStop) || !Land.Architecture.Pavilions.IsValidIndex(FMath::Abs(Call)-1) ||
            &Land.Architecture.Pavilions[FMath::Abs(Call)-1]!=Loft)return Fail(TEXT("wrong call"));
        if(!Server && Cancel)
        {
            int Delay=0;
            FParse::Value(FCommandLine::Get(),TEXT("NightReactionMs="),Delay);
            BrakeDue=Now+.001*Delay;
        }
    }
    if(Cancel)
    {
        if(BrakeDue>=0. && Now>=BrakeDue)
        {
            Input(EKeys::W,false);
            Input(EKeys::LeftShift,false);
            Input(EKeys::SpaceBar,true);
            UE_LOG(LogTemp,Display,TEXT("Ramp crew brake on call time=%.4f u=%.1f"),Now,U);
            BrakeDue=-1.;
        }
        // Identical resting positions can hide a long backwards correction.
        // Watch the drawn car from the call through its last second at rest.
        Snap=FMath::Max(Snap,Last-U);
        Last=FMath::Max(Last,U);
        if(Car->Motor.Sample.Launched || U>620. || Car->HP!=ANightBuggy::MaxHP || !Box->Closed() || !Bodies(true))
            return Fail(TEXT("brake ignored"));
        if(Call>0 && Car->Motor.Sample.Ramp<=0 && (Car->Motor.Keys&ANightBuggy::Brake) && FMath::Abs(Car->Speed())<1.f)
        {
            if(Stationary<0.)Stationary=Now;
            if(Now-Stationary>1.)
            {
                UE_LOG(LogTemp,Display,TEXT("Ramp crew cancelled server=%d u=%.1f speed=%.1f setback=%.1f"),int(Server),U,Car->Speed(),Snap);
                Done=Now;
            }
        }
        else Stationary=-1.;
        return;
    }
    // Keep the car and map updates independent. A confirmed crossing
    // still needs a clear path while the actual wear record is delayed.
    if(!Server && Held && Now<Land.CheckWearAfter)
    {
        static bool Confirmed=false,Checked=false;
        if(Car->Motor.Sample.Launched && Car->Motor.Sample.Ramp==Call && Call>0)Confirmed=true;
        if(Confirmed && !Bodies(false))return Fail(TEXT("roof returned during launch"));
        if(Confirmed && !Checked && Land.CheckWearAfter-Now<.35)
        {
            for(int Id:Loft->Members)if(!Land.Architecture.IsLive(Id))return Fail(TEXT("early wear"));
            UE_LOG(LogTemp,Display,TEXT("Ramp crew confirmed before wear"));
            Checked=true;
        }
    }
    if(U>0. && U<2400.)Snap=FMath::Max(Snap,Last-U);
    Last=FMath::Max(Last,U);
    if(Boundary && Call && U<460. && Car->Motor.Sample.Ramp!=Call)return Fail(TEXT("call changed on approach"));
    if(Boundary?Call<0:ExpectStop)
    {
        if(!Box->Closed() || !Bodies(true) || U>620. || Car->HP!=ANightBuggy::MaxHP)
            return Fail(*FString::Printf(TEXT("bad stop u=%.1f speed=%.1f closed=%d solid=%d hp=%d"),
                U,Car->Speed(),int(Box->Closed()),int(Bodies(true)),Car->HP));
        if(U<300. || FMath::Abs(Car->Speed())>1.)Stationary=-1.;
        else if(Stationary<0.)Stationary=Now;
        else if(Now-Stationary>1. && Call<0)
        {
            UE_LOG(LogTemp,Display,TEXT("Ramp crew stopped server=%d u=%.1f speed=%.1f setback=%.1f"),
                int(Server),U,Car->Speed(),Snap);
            Done=Now;
        }
        return;
    }
    if(!Passed && U>1600. && Car->Speed()>900. && D.Z>305.)
    {
        if(Call<=0 || Car->Speed()*.036f<ANightBuggy::ExitKmh-.05f)return Fail(TEXT("uncalled or weak exit"));
        Passed=true;
        if(!Server && FApp::CanEverRender())Capture(TEXT("Flight"));
        UE_LOG(LogTemp,Display,TEXT("Ramp crew exit server=%d speed=%.0f setback=%.1f"),int(Server),Car->Speed(),Snap);
    }
    if(!Passed || Box->Closed() || Box->Case->GetCollisionEnabled()!=ECollisionEnabled::NoCollision ||
        Car->Airborne() || U<3600.)return;
    for(int Id:Loft->Members)if(Land.Architecture.IsLive(Id))return;
    if(!Bodies(false))return Fail(TEXT("panels still blocking"));
    int Items=0;
    for(TActorIterator<ANightSupply> It(World);It;++It)
        if(!It->InFlight() && FVector::Dist(It->GetActorLocation(),Socket.Foot)<162.)++Items;
    // In a race the opener sometimes grabs both items. The runner must
    // reconcile every absent parcel by ID and match both peers' counts.
    if(FParse::Param(FCommandLine::Get(),TEXT("NightRampContested"))?Items>=2:Items!=2)return;
    UE_LOG(LogTemp,Display,TEXT("Ramp crew passed server=%d panels=%d drops=%d setback=%.1f"),int(Server),Loft->Members.Num(),Items,Snap);
    Done=Now;
}
#endif
