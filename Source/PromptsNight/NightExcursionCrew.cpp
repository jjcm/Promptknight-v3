#include "NightExcursionCheck.h"

#if !UE_BUILD_SHIPPING
#include "NightChest.h"
#include "NightEvents.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightMountainLines.h"
#include "InputKeyEventArgs.h"
#include "NightPilot.h"
#include "NightRules.h"
#include "NightUse.h"
#include "NightTraversal.h"
#include "Performer.h"
#include "EngineUtils.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

// Drive a real non-host connection through three interacting mechanisms.
// The host only places the pair near each starting point. The guest must
// receive the object, pick its normal E verb and wait for replication.
void NightExcursionCheck::Crew(ANightPilot& Pilot,ANightState& Match,TFunctionRef<void(const TCHAR*)> Capture)
{
    using K=ENightEvent;
    using V=FVector;
    const bool Server=Pilot.IsHost();
    auto* Local=Pilot.Fighter();
    UWorld* World=Pilot.GetWorld();
    static bool Finished=false;
    if(Finished || !Local)return;
    ANightFighter* Remote=nullptr;
    for(TActorIterator<ANightFighter> It(World);It;++It)
        if(*It!=Local && !It->Bot && !It->User.IsEmpty()){Remote=*It;break;}
    // The host stays connected briefly after the guest reports success.
    // A long-distance teleport can temporarily make the other pawn irrelevant.
    static double Start=-1.,RailAt=-1.,Arrived=-1.,Report=-1.;
    static bool DoorSeen=false,Zipped=false,Opened=false;
    static bool PressedShutter=false,PressedLift=false,PressedChest=false,SeenMotion=false;
    static double DoorAt=-1.,LandedAt=-1.,Worst=0.,BestSpeed=0.,WorstChest=0.;
    static int Stage=0,Touches=0,Misses=0;
    static int AfterFrames=0,AfterLost=0,Stalls=0;
    static double WorstAfter=0.,WorstVisible=0.,WorstLocalStep=0.,MaxInterval=0.;
    static double VerbsAt=-1.,Closest=10000.,Leave=-1.;
    static int Stopped=0;
    static bool EndOfRide=false;
    static bool FoundDrop=false,Collected=false;
    static FDelegateHandle CameraHandle;
    const double Time=Pilot.Time();
    auto Fail=[](const TCHAR* What)
    {
        UE_LOG(LogTemp,Error,TEXT("Island crew failed %s"),What);
        FPlatformMisc::RequestExitWithStatus(false,28);
    };
    if(Start<0.)Start=Time;
    if(Report>=0 && Time-Report>(Server?2.6:1.5))
    {
        Finished=true;
        FPlatformMisc::RequestExit(false);
        return;
    }
    if(Time>Start+51.)return Fail(TEXT("took too long"));
    auto* Rider=Server?Remote:Local;
    if(!Rider || (!Server && Match.Phase!=ENightPhase::Battle))return;
    const bool Rejoin=FParse::Param(FCommandLine::Get(),TEXT("NightCrewRejoin"));
    const bool Ravine=FParse::Param(FCommandLine::Get(),TEXT("NightCrewRavine"));
    ANightEvent *Shutter=nullptr,*Cable=nullptr,*Coach=nullptr;
    for(TActorIterator<ANightEvent> It(World);It;++It)
    {
        if(It->Kind==K::Door && It->Number==0)Shutter=*It;
        if(It->Kind==K::Cable && (Ravine?It->Number==NightLines::Stations+8:(!Cable || It->Number<Cable->Number)))Cable=*It;
        if(It->Kind==K::Coach && It->Number==1)Coach=*It;
    }
    if(!Cable || !Coach)return;
    const V From=Ravine?Cable->End:Cable->Origin,To=Ravine?Cable->Origin:Cable->End;
    auto Warp=[&](ANightFighter& F,V Pos,FRotator Face)
    {
        auto* M=F.GetCharacterMovement();
        F.Gliding=false;
        M->StopMovementImmediately();
        M->SetMovementMode(MOVE_Falling);
        F.SetActorLocationAndRotation(Pos,Face,false,nullptr,ETeleportType::TeleportPhysics);
        F.ForceNetUpdate();
    };
    if(Server && !Stage)
    {
        if(!Shutter)return;
        for(auto Bot:World->GetAuthGameMode<ANightMode>()->Fighters)if(Bot && Bot->Bot)
        {
            Bot->SetActorTickEnabled(false);
            Bot->SetActorHiddenInGame(true);
            Bot->SetActorEnableCollision(false);
            Bot->GetCharacterMovement()->DisableMovement();
        }
        Match.Phase=ENightPhase::Battle;
        Match.Started=Match.BattleStart=NightRules::Now(World);
        Match.ForceNetUpdate();
        Warp(*Local,Shutter->WorldPoint(V(77.,-154.,111.)),Shutter->GetActorRotation());
        Warp(*Remote,Shutter->WorldPoint(V(-135.,0.,106.)),Shutter->GetActorRotation());
        Stage=1;
        UE_LOG(LogTemp,Display,TEXT("Island crew ready at garage"));
    }
    const double T=NightRules::Now(World)-Match.BattleStart;
    const V P=Rider->GetActorLocation();
    const V Here=Coach->GetActorTransform().InverseTransformPosition(P);
    if(Shutter && Shutter->Active && !DoorSeen)
    {
        DoorSeen=true;
        DoorAt=Time;
        UE_LOG(LogTemp,Display,TEXT("Island crew saw open door %.3f"),T);
        if(!Server)Pilot.SetControlRotation(Shutter->GetActorRotation());
    }
    if(!Server && DoorSeen && !Stage && Time-DoorAt>.64)
    {
        Stage=1;
        Capture(TEXT("OpenShutter"));
    }
    if(!Server && T>.65 && !DoorSeen && !PressedShutter && Shutter && FNightUse(*Rider).Action==Shutter)
    {
        Pilot.SetControlRotation(Shutter->GetActorRotation());
        Pilot.Interact();
        PressedShutter=true;
    }
    if(Server && Stage==1 && DoorSeen && Time-DoorAt>1.1)
    {
        Warp(*Local,To+FVector(0.,171.,110.),Cable->GetActorRotation());
        Warp(*Rider,From+V(0.,0.,97.),(To-From).Rotation());
        Stage=2;
        UE_LOG(LogTemp,Display,TEXT("Island crew boarding cable %d %.3f"),Cable->Number,T);
    }
    if(!Server && DoorSeen && !PressedLift && !Rider->Zipline() && V::Dist(P,From)<145. &&
       FNightUse(*Rider).Action==Cable)
    {
        Pilot.SetControlRotation((To-From).Rotation());
        Pilot.Interact();
        PressedLift=true;
    }
    if(Rider->Zipline() && !Zipped)
    {
        Zipped=true;
        UE_LOG(LogTemp,Display,TEXT("Island crew saw ride %.3f"),T);
    }
    static bool PressedJump=false,Detached=false;
    static double ReleaseZ=0.,ReleaseTime=0.,HighPoint=0.;
    static bool Holding=false,Caught=false;
    static int StartHP=0;
    if(Ravine && !Server && Rider->Zipline() && !PressedJump && V::Dist2D(P,From)>.30*V::Dist2D(From,To))
    {
        FInputKeyEventArgs Key{};
        Key.Key=EKeys::SpaceBar;Key.Event=IE_Pressed;Key.AmountDepressed=1.f;
        Pilot.InputKey(Key);
        Key.Event=IE_Released;Key.AmountDepressed=0.f;
        Pilot.InputKey(Key);
        PressedJump=true;
    }
    if(Ravine && Zipped && !Rider->Zipline() && !Detached)
    {
        if(!Rider->CableJump || (!Server && !PressedJump))return Fail(TEXT("jump not accepted"));
        Detached=true;
        HighPoint=ReleaseZ=P.Z;
        ReleaseTime=Time;
        StartHP=Rider->Health;
    }
    if(Rejoin && Detached && !Caught)
    {
        HighPoint=FMath::Max(HighPoint,P.Z);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightCatchTrace")))
            UE_LOG(LogTemp,Display,TEXT("Grab track %.3f lift %.1f v %.1f ahead %.0f movement %d seated %d grip %d"),
                    Time-ReleaseTime,P.Z-ReleaseZ,Rider->GetVelocity().Z,V::Dist2D(P,From),
                    int(Rider->GetCharacterMovement()->MovementMode),int(Rider->Zipline()),int(Rider->WantsCable));
        auto Hold=[&](bool Down)
        {
            FInputKeyEventArgs Key{};
            Key.Key=EKeys::E;Key.Event=Down?IE_Pressed:IE_Released;
            Key.AmountDepressed=Down?1.f:0.f;
            Pilot.InputKey(Key);
            Holding=Down;
        };
        if(Rider->Zipline())
        {
            if(!Rider->FromHigh || Rider->Cable!=Cable || Rider->CableJump ||
                V::Dist2D(P,To)<800. || (!Server && !Holding))return Fail(TEXT("rejoin direction"));
            if(!Server)Hold(false);
            Caught=true;
            UE_LOG(LogTemp,Display,TEXT("Island crew rejoined lift %.1f remaining %.1f"),HighPoint-ReleaseZ,V::Dist2D(P,To));
        }
        else if(Time-ReleaseTime>2.65)return Fail(TEXT("missed rejoin"));
        else if(!Server && !Holding && Time-ReleaseTime>.28)Hold(true);
    }
    const double Carry=(P-To)|(To-From).GetSafeNormal2D();
    const bool BackOnFoot=Rider->GetCharacterMovement()->IsMovingOnGround() &&
                          (Ravine && !Rejoin ? (Detached && P.Z<ReleaseZ-1500.) :
                           ((!Rejoin || Caught) && Carry>90. && V::Dist2D(P,To)<300.));
    if(Zipped && !Rider->Zipline() && BackOnFoot && Arrived<0.)
    {
        Arrived=Time;
        if(Ravine && !Rejoin)
        {
            if(Rider->CableJump || !Rider->Standing() || Rider->Health!=StartHP)return Fail(TEXT("jump landing"));
            UE_LOG(LogTemp,Display,TEXT("Island crew dismount fall %.1f hp %d"),(ReleaseZ-P.Z)*.01,Rider->Health);
        }
        else
        {
            if(Rider->CableJump || !Rider->Standing() || (Rejoin && Rider->Health!=StartHP))return Fail(TEXT("station landing"));
            UE_LOG(LogTemp,Display,TEXT("Island crew landed on station %.3f carry %.0f cm"),T,Carry);
        }
        if(!Server)Capture(TEXT("Landing"));
    }
    if(Server && Stage==2 && Arrived>0 && Time-Arrived>1.0 && T>8.)
    {
        const auto Face=Coach->GetActorRotation()+FRotator(0.,180.,0.);
        Warp(*Local,Coach->WorldPoint(V(170.,88.,201.)),Face);
        Warp(*Rider,Coach->WorldPoint(V(-275.,0.,201.)),Face);
        Stage=3;
        UE_LOG(LogTemp,Display,TEXT("Island crew board %.3f"),T);
    }
    if(Arrived>=0 && RailAt<0 && FMath::Abs(Here.X+275.)<90. && FMath::Abs(Here.Y)<84. &&
       Rider->GetCharacterMovement()->IsMovingOnGround())
    {
        // Input sampling is earlier than character movement. Take a second
        // reading after every actor has moved for the displayed frame.
        const TWeakObjectPtr<ANightEvent> Seat(Coach);
        const TWeakObjectPtr<ANightFighter> Watch(Rider);
        CameraHandle=FWorldDelegates::OnWorldPostActorTick.AddLambda([Seat,Watch,World](UWorld* W,ELevelTick,float Delta)
        {
            if(W!=World || !Seat.IsValid() || !Watch.IsValid() || Seat->TravelSpeed<=395.f)return;
            const FTransform Space=Seat->GetActorTransform();
            const V Body=Space.InverseTransformPosition(Watch->GetActorLocation());
            const V Shown=Space.InverseTransformPosition(Watch->Body->GetComponentLocation());
            const double Gap=V::Dist(Body,V(-275.,0.,190.));
            const double Offset=V::Dist2D(Shown,V(-275.,0.,0.));
            static V Previous=Body;
            const double Step=V::Dist(Body,Previous);
            Previous=Body;
            const auto* Base=Cast<UPrimitiveComponent>(Watch->GetMovementBaseObject());
            ++AfterFrames;
            if(!Base || Base->GetOwner()!=Seat.Get())++AfterLost;
            WorstAfter=FMath::Max(WorstAfter,Gap);
            WorstVisible=FMath::Max(WorstVisible,Offset);
            WorstLocalStep=FMath::Max(WorstLocalStep,Step);
            MaxInterval=FMath::Max(MaxInterval,double(Delta));
            if(Step>8. || Delta>.07f || AfterFrames%90==0)
                UE_LOG(LogTemp,Display,TEXT("Island frame delta %.4f gap %.3f shown %.3f x %.2f replays %d step %.3f"),
                       Delta,Gap,Offset,Body.X,Watch->Travel()->CorrectionSequence,Step);
        });
        RailAt=Time;
        LandedAt=T;
        UE_LOG(LogTemp,Display,TEXT("Island crew aboard %.3f local %.2f %.2f %.2f"),T,Here.X,Here.Y,Here.Z);
    }
    if(RailAt>=0 && Time-RailAt>.75 && Coach->TravelSpeed>395.)
    {
        if(!Server)
            Pilot.SetControlRotation(FRotator(-13.,Coach->GetActorRotation().Yaw+180.,0.));
        if(!SeenMotion)
        {
            SeenMotion=true;
            if(!Server)Capture(TEXT("Moving"));
        }
        if(!EndOfRide)
        {
            const double Drift=V::Dist(Here,V(-275.,0.,190.));
            if(Drift>30.)UE_LOG(LogTemp,Display,TEXT("Island early delta %.3f t %.3f gap %.3f x %.2f y %.2f"),
                World->GetDeltaSeconds(),T,Drift,Here.X,Here.Y);
            Worst=FMath::Max(Drift,Worst);
            ++Touches;
            BestSpeed=FMath::Max(BestSpeed,double(Coach->TravelSpeed));
            const auto* Floor=Cast<UPrimitiveComponent>(Rider->GetMovementBaseObject());
            if(!Floor || Floor->GetOwner()!=Coach)++Misses;
            if(!Server && FParse::Param(FCommandLine::Get(),TEXT("NightRailHitch")) && Stalls<2 && T>18.82+2.32*Stalls)
            {
                FPlatformProcess::Sleep(.144f+.043f*Stalls);
                ++Stalls;
            }
            if(Touches%45==0)
                UE_LOG(LogTemp,Display,TEXT("Island crew tick %.3f v %.1f local %.2f %.2f %.2f drift %.2f misses %d"),T,
                    Coach->TravelSpeed,Here.X,Here.Y,Here.Z,Worst,Misses);

            if(T>24.2)
            {
                EndOfRide=true;
                if(CameraHandle.IsValid())FWorldDelegates::OnWorldPostActorTick.Remove(CameraHandle);
            }
        }
        const auto* Prize=Coach->Reward.Get();
        if(Prize)
        {
            const auto Offset=Coach->GetActorTransform().InverseTransformPosition(Prize->GetActorLocation());
            WorstChest=FMath::Max(WorstChest,V::Dist(Offset,V(-435.,0.,103.)));
            if(!Server && !PressedChest && T>26.45 && Coach->TravelSpeed>1510. && FNightUse(*Local).Chest==Prize)
            {
                Pilot.Interact();
                PressedChest=true;
            }
            if(!Opened && !Prize->Closed())
            {
                Opened=true;
                if(!Server)Capture(TEXT("MovingLoot"));
                UE_LOG(LogTemp,Display,TEXT("Island crew moving chest opened %.3f velocity %.1f"),T,Coach->TravelSpeed);
            }
        }
        if(Opened && T>28.0 && !FoundDrop)
        {
            if(auto* Item=FNightUse(*Rider).Item;Item && Item->GetAttachParentActor()==Coach)
            {
                FoundDrop=true;
                UE_LOG(LogTemp,Display,TEXT("Island crew retained moving loot %.3f"),T);
                if(!Server)
                {
                    Capture(TEXT("CarriedLoot"));
                    Pilot.Interact();
                    VerbsAt=Time;
                }
            }
        }
        if(Opened && FoundDrop && !Collected)
        {
            for(const auto& Item:Rider->Gear)if(Item.Equipped)
            {
                UE_LOG(LogTemp,Display,TEXT("Island crew carrying prize at %.3f"),T);
                Collected=true;
                if(!Server)Capture(TEXT("Equipped"));
                break;
            }
            if(!Server && !Collected && Time-VerbsAt>.82 && FNightUse(*Rider).Item)
            {
                Pilot.Interact();
                VerbsAt=Time;
            }
        }
    }
    // The closed chest is 68 cm high and should stop a walk. Once its lid
    // opens the 38 cm base is low enough to step onto. Establish both states
    // using normal client movement and leave the chest under our own power.
    if(EndOfRide && Report<0.)
    {
        static int OnBox=0;
        const V Along=Coach->GetActorForwardVector().GetSafeNormal2D();
        const double Clearance=Here.X+435.;
        if(!Server)
        {
            if(T<26.1)Rider->AddMovementInput(-Along,.7f,true);
            if(T>29.4 && T<31.1 && Clearance>9.)Rider->AddMovementInput(-Along,.28f,true);
            if(T>31.6 && T<33. && Clearance<154.)Rider->AddMovementInput(Along,.43f,true);
        }
        if(T<26.45)Closest=FMath::Min(Closest,Clearance);
        if(T>25.2 && T<26.35 && Clearance>69. && Clearance<99. && FMath::Abs(Here.Y)<24.)++Stopped;
        if(T>30.5 && T<31.6 && FMath::Abs(Clearance)<49. && Here.Z>219. && Here.Z<240.)++OnBox;
        if(T>32.9)Leave=FMath::Max(Leave,Clearance);
        if(OnBox==12 && !Server)Capture(TEXT("StepUp"));
        if(T<34.1)return;
        UE_LOG(LogTemp,Display,TEXT("Island crew walk closest %.3f stopped %d separate %.3f raised %d"),Closest,Stopped,Leave,OnBox);
        if(Closest<65. || Closest>98. || Stopped<12 || OnBox<12 || Leave<146. || Here.Z<178. || Here.Z>210.)
            return Fail(TEXT("walk"));
        UE_LOG(LogTemp,Display,TEXT("Island crew rendered frames %d misses %d drift %.3f shown %.3f step %.3f interval %.4f hitches %d grabbed %d"),
            AfterFrames,AfterLost,WorstAfter,WorstVisible,WorstLocalStep,MaxInterval,Stalls,int(Collected));
        UE_LOG(LogTemp,Display,TEXT("Island crew result door %d cable %d landed %.3f train %.3f chest %d samples %d misses %d speed %.2f drift %.3f loot %.3f"),
            int(DoorSeen),int(Zipped),Arrived<0.?-1.:Arrived-Start,LandedAt,int(Opened),Touches,Misses,BestSpeed,Worst,WorstChest);
        if(!DoorSeen || !Zipped || Arrived<0. || !Opened || Touches<118 || Misses>0 ||
            Worst>30. || WorstAfter>30. || WorstVisible>30. || WorstLocalStep>8. || !Collected || AfterLost || WorstChest>3. || BestSpeed<1900. || (!Server && !(PressedShutter && PressedLift && PressedChest)))
            return Fail(TEXT("visit"));
        Report=Time;
    }
}
#endif
