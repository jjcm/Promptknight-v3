#include "NightPilot.h"

#if !UE_BUILD_SHIPPING
#include "NightRules.h"
#include "NightFrames.h"
#include "NightMode.h"
#include "NightBuggy.h"
#include "NightIsland.h"
#include "NightFighter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Performer.h"
#include "UnrealClient.h"

// A disposable test track above the island. Every process creates identical
// static collision. Only the server places the cars and the starting grid.
// All controls below go through the ordinary player controller and movement
// component, including delayed moves and unreliable steering packets.
namespace NightRelay
{
    constexpr double Deck=12800.;
    constexpr double First=-2450.;
    constexpr double Lip=241.;
    constexpr double Row=2960.;
    constexpr double LongStart=-5180.,Foot=-970.,Runway=1130.,ClimbLength=1080.;
    constexpr double Descent=22.;
    bool Hilly()
    {
        static const bool Enabled=FParse::Param(FCommandLine::Get(),TEXT("NightRelayHills"));
        return Enabled;
    }
    bool Trace()
    {
        static const bool Enabled=FParse::Param(FCommandLine::Get(),TEXT("NightRelayTrace"));
        return Enabled;
    }
    double Ascent(int32 Seed){return 16.+4.*FMath::Abs(Seed%5);}
    double Rise(double Degrees){return FMath::Tan(FMath::DegreesToRadians(Degrees));}
    struct FRun
    {
        TWeakObjectPtr<ANightFighter> Owner;
        FVector From{};
        float Slide=0,Pull=0,Speed=0,Reverse=0,Peak=0,Out=0;
        int Boards=0,Leaves=0,Energy=100;
        bool In=false,OnTop=false;
        double StartSlide=0,EndSlide=0,PeakRoad=0,Slow=MAX_dbl;
        int Missing=0,OnRamp=0;
        bool HadSlide=false;
        double LastX=0.;
        int Health=ANightBuggy::MaxHP;
        void Observe(ANightFighter& F,float Dt)
        {
            const FVector At=F.GetActorLocation();
            if(At.Z<Deck-100 || !F.Alive())return;
            if(Trace() && (Owner.IsValid() || !F.HasAuthority()) && At.X>-690. && At.X<280. && !F.Ride && !OnTop)
            {
                const UNightMovement* Move=F.Travel();
                const auto& M=Move->Motion;
                UE_LOG(LogTemp,Display,TEXT("Relay step %s %d dt %.5f x %.2f z %.2f vx %.1f vz %.1f mode %d reach %d age %.5f duration %.5f"),
                    F.HasAuthority()?TEXT("authority"):TEXT("owner"),int32(FMath::RoundToInt(At.Y/Row)),
                    Dt,At.X,At.Z-Deck,F.GetVelocity().X,F.GetVelocity().Z,int(Move->MovementMode),int(Move->Reach),
                    M.Pull,M.Duration);
                if(!F.HasAuthority() && M.Pulling())
                    UE_LOG(LogTemp,Display,TEXT("Relay view %d body %.3f shown %.3f time %.6f pose %.6f x %.3f"),
                        FMath::RoundToInt32(At.Y/Row),At.Z-Deck,F.GetMesh()->GetComponentLocation().Z-F.GetBaseTranslationOffset().Z-Deck,
                        M.Pull/M.Duration,F.PullPose(),F.GetMesh()->GetComponentLocation().X);
            }
            const bool Sliding=F.SlideProgress()>=0;
            if(Trace() && (Owner.IsValid() || !F.HasAuthority()) && (Sliding!=HadSlide ||
                (Hilly() && At.X>Foot-150. && At.X<Foot+563.)))
            {
                UE_LOG(LogTemp,Display,TEXT("Relay coast %s %d x %.2f prev %.2f dt %.5f timer %.5f active %d"),
                    F.HasAuthority()?TEXT("authority"):TEXT("owner"),FMath::RoundToInt32(At.Y/Row),At.X,LastX,
                    Dt,F.Travel()->Motion.Slide,int(Sliding));
            }
            HadSlide=Sliding;
            LastX=At.X;
            if(Sliding)Slide+=Dt;
            if(Hilly() && At.X>LongStart+850. && At.X<Foot-85.)
            {
                if(F.SlideProgress()<0)++Missing;
                else
                {
                    if(StartSlide==0)StartSlide=At.X;
                    EndSlide=At.X;
                }
            }
            if(F.PullProgress()>=0)Pull+=Dt;
            if(F.GetCharacterMovement()->IsMovingOnGround() && !F.Ride && At.X>20 && At.Z>Deck+Lip)OnTop=true;
            if(F.Bursting())Peak=FMath::Max(Peak,float(F.GetVelocity().Size2D()));
            Energy=FMath::Min(Energy,F.Stamina());
            if(IsValid(F.Ride))
            {
                if(!In)++Boards;
                In=true;
                if(Hilly() && Boards==1)
                {
                    const FVector Hub=F.Ride->GetActorLocation();
                    PeakRoad=FMath::Max(PeakRoad,Hub.Z-Deck-Lip);
                    Health=FMath::Min(Health,F.Ride->HP);
                    if(Hub.X>Runway+120. && Hub.X<Runway+ClimbLength-120.)
                    {
                        ++OnRamp;
                        Slow=FMath::Min(Slow,double(F.Ride->Speed()));
                    }
                }
                Speed=FMath::Max(Speed,F.Ride->Speed());
                Reverse=FMath::Min(Reverse,F.Ride->Speed());
            }
            else
            {
                if(In)++Leaves;
                In=false;
                if(Leaves>=2)Out+=Dt;
            }
        }
        void Publish(const TCHAR* Role,int Lane)
        {
            if(Hilly())
            {
                UE_LOG(LogTemp,Display,TEXT("Relay grade %s lane %d downhill %.0f interrupted %d uphill %.0f samples %d speed %.0f hp %d"),
                    Role,Lane,EndSlide-StartSlide,Missing,PeakRoad,OnRamp,OnRamp?Slow:0.,Health);
            }
            bool Good=Slide>=.34f && Pull>=.21f && OnTop && Energy<89 && Peak>595 && Speed>1200 && Reverse<-180 &&
                Boards==2 && Leaves==2 && Out>.12f;
            UE_LOG(LogTemp,Display,TEXT("Relay %s %s lane %d slide %.3f climb %.3f deck %d stamina %d sprint %.0f drive %.0f reverse %.0f entries %d exits %d"),
                Role,Good?TEXT("PASS"):TEXT("FAIL"),Lane,Slide,Pull,int(OnTop),Energy,Peak,Speed,Reverse,Boards,Leaves);
        }
    };
    struct FTrack
    {
        FString Round;
        TWeakObjectPtr<UWorld> World;
        TArray<TWeakObjectPtr<AActor>> Parts;
        TArray<TWeakObjectPtr<UBoxComponent>> Decks;
        TArray<FRun> Grid;
        FRun Local;
        float Clock=0,Press=0,Wait=0;
        int Stage=0,Lane=-1;
        uint16 FirstRide=0;
        bool Started=false,Jumped=false,Finished=false,Sent=false;
        int Delays=0;
        int Capacity=0,Full=0,Initial=-1,After=-1,Peers=0;
        uint16 Claim=0;
        float Cruise=0,Second=0;
        bool Pooled=false,Replayed=false,Detached=false,Wreck=false,Checked=false;
        int NextView=0,Views=0,People=0,WrongCount=0,WrongSeat=0,Unready=0,Hidden=0,Outside=0;
        double Slip=0.;
        bool ViewLogged=false;
        int SeatShots=0;
        bool ReloadAttempt=false;
        int EmptyAfterFire=0,AfterReload=0,AtExit=0;
        bool EquippedSeat=false;
        int GateViews=0,GateDropped=0,GateHidden=0,GatePhoto=0;
        bool GateReady=false,GateSeen=false,GateReported=false,Rolling=false;
        int GateFrames=0;
        double GateFirst=-1.,GateSpeed=0.,GateAdvance=0.,GatePress=0.;
    };
    static FTrack& Track()
    {
        static FTrack R;
        return R;
    }
    static FString RecordView(int Seed,const TCHAR* Label)
    {
        FString Folder;
        if(!FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Folder) || !UWardrobe::IsKey(Folder) ||
           !FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")))return {};
        const FString Path=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Shots")/Folder);
        IFileManager::Get().MakeDirectory(*Path,true);
        const FString Key=FString::Printf(TEXT("Ride%d%s"),Seed,Label);
        FScreenshotRequest::RequestScreenshot(Path/(Key+TEXT(".png")),false,false);
        return Key;
    }
    // The optional raw stream follows each client's own world clock. Log
    // the marks against that same clock so the four views can be compared
    // without assuming a fixed frame rate or simultaneous replication.
    static bool Film(FTrack& R,int Seed,double T,const TCHAR* Mark,bool Standing,const ANightBuggy* Car)
    {
        static const bool Enabled=FParse::Param(FCommandLine::Get(),TEXT("NightRideFilm")) &&
            FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"));
        if(!Enabled || T<1.44 || R.GateReported)return false;
        if(T>=7.45)
        {
            if(R.Rolling){NightFrames::Finish();R.Rolling=false;}
            return false;
        }
        if(!R.Rolling)
        {
            FString Tag;
            if(!FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Tag) || !UWardrobe::IsKey(Tag))return false;
            const FString Dest=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Plates")/Tag/FString::FromInt(Seed));
            if(!NightFrames::Start(Dest))return false;
            R.Rolling=true;
        }
        UE_LOG(LogTemp,Display,TEXT("Night drive still %d %d %.6f %d %d %.1f %.2f %s"),Seed,R.GateFrames++,T,
            int(Standing),IsValid(Car)?Car->Riders():0,IsValid(Car)?double(Car->Speed()):0.,R.GateAdvance,Mark);
        FScreenshotRequest::RequestScreenshot(false);
        return true;
    }
    // Read the rendered clients after movement and seat updates. Looking at
    // the pawns in PlayerTick would compare the last frame with a fresh RPC.
    // Use real control rotations, camera and HUD in every screenshot.
    void ReviewCar(ANightPilot& Pilot,ANightState& State)
    {
        FTrack& R=Track();
        if(R.Round!=State.Match || R.World.Get()!=Pilot.GetWorld() || R.ViewLogged ||
           State.Phase!=ENightPhase::Battle || !Pilot.PlayerCameraManager)return;
        const double T=State.Elapsed()-(Hilly()?23.:16.);
        auto* Own=Pilot.Fighter();
        if(!Own || T<1.5 || T>=10.)return;
        auto* Car=Own->Ride.Get();
        const bool Before=T>=2.1 && T<=4.4,After=T>=6.1 && T<=8.0;
        if(Before || After)
        {
            ++R.Views;
            const int Need=Before?R.Capacity:R.Initial==0?0:R.Capacity-1;
            const int Count=IsValid(Car)?Car->Riders():0;
            if(R.Capacity<2 || R.Initial<0 || Count!=Need)++R.WrongCount;
            if(IsValid(Car))
            {
                int Width=0,Height=0;
                Pilot.GetViewportSize(Width,Height);
                const auto* Lens=Pilot.PlayerCameraManager.Get();
                if(Own->HidesWearer(Lens->GetCameraLocation(),Lens->GetCameraRotation()))++R.Hidden;
                for(int J=0;J<Car->Seats();++J)
                {
                    auto* Rider=Car->Rider(J);
                    if(!IsValid(Rider))continue;
                    ++R.People;
                    const auto Seat=Car->Seat(Rider);
                    R.Slip=FMath::Max(R.Slip,FVector::Distance(Seat.GetLocation(),Rider->GetActorLocation()));
                    if(Rider->Ride!=Car || Car->Place(Rider)!=J)++R.WrongSeat;
                    if(!Rider->Body || !Rider->Body->Rig || Rider->Body->Skeleton().IsEmpty() ||
                       !Rider->Body->IsVisible() || Rider->IsHidden()){++R.Unready;continue;}
                    FVector2D At;
                    // Passengers have an independent sights camera. It may
                    // face away from the cabin and its other occupants.
                    if(Own->Passenger() && !Own->UsingTool() && Own!=Rider)continue;
                    if(Own->Passenger() && !Own->UsingTool())
                    {
                        // The body can be inside the viewport while its head
                        // still obscures the sights. Check the animated skin.
                        const auto Eye=Lens->GetCameraLocation();
                        const auto Look=Lens->GetCameraRotation();
                        for(double Yaw:{-1.2,0.,1.2})
                        {
                            FNightContact Surface;
                            Surface.Distance=620.;
                            if(Own->Body->TraceBody(Eye,(Look+FRotator(0.,Yaw,0.)).Vector(),Surface)){++R.Hidden;break;}
                        }
                    }
                    if(!Pilot.ProjectWorldLocationToScreen(Rider->Body->CenterMass(),At) ||
                       At.X<0 || At.X>=Width || At.Y<0 || At.Y>=Height)++R.Outside;
                }
            }
        }
        const double When[]={2.32,3.45,6.22,7.37,8.77,9.29};
        const TCHAR* Labels[]={TEXT("Full"),TEXT("Rolling"),TEXT("Change"),TEXT("Away"),TEXT("Burst"),TEXT("Exit")};
        if(R.NextView<UE_ARRAY_COUNT(When) && T>=When[R.NextView])
        {
            const FString Key=RecordView(int(State.Seed),Labels[R.NextView]);
            UE_LOG(LogTemp,Display,TEXT("Night rider photo %s t %.3f lane %d seat %d riders %d speed %.1f"),
                *Key,T,R.Lane,IsValid(Car)?Car->Place(Own):-1,IsValid(Car)?Car->Riders():0,
                IsValid(Car)?Car->Speed():0.);
            ++R.NextView;
        }
        if(T>=9.58)
        {
            R.ViewLogged=true;
            UE_LOG(LogTemp,Display,TEXT("Night rider view %d lane %d frames %d samples %d occupancy %d seats %d rigs %d hidden %d outside %d slip %.6f"),
                int(State.Seed),R.Lane,R.Views,R.People,R.WrongCount,R.WrongSeat,R.Unready,R.Hidden,R.Outside,R.Slip);
        }
    }

    // PlayerTick runs before correction replay. This hook runs at the start
    // of the fighter's tick, after CharacterMovement, so we observe the
    // motion actually used for the camera, IK and skin.
    void ObservePose(ANightFighter& Fighter,float Dt)
    {
        FTrack& R=Track();
        if(R.Sent || R.Finished || R.World.Get()!=Fighter.GetWorld() || Fighter.Bot)return;
        if(Fighter.IsLocallyControlled())R.Local.Observe(Fighter,Dt);
        if(Fighter.HasAuthority())
            for(FRun& Run:R.Grid)if(Run.Owner.Get()==&Fighter){Run.Observe(Fighter,Dt);break;}
    }
    static void Box(ANightIsland& Island,FTrack& R,FVector Center,FVector Half,FRotator Tilt=FRotator::ZeroRotator)
    {
        // Ordinary map geometry is static, rebuilt on each machine and
        // owned by the island. Replicating a base relative to a standalone
        // local actor would make client position corrections unresolvable.
        auto* Shape=NewObject<UBoxComponent>(&Island);
        Shape->SetMobility(EComponentMobility::Static);
        Shape->SetBoxExtent(Half);
        Shape->SetWorldLocationAndRotation(Center,Tilt);
        Shape->SetCollisionProfileName(TEXT("BlockAll"));
        Shape->SetGenerateOverlapEvents(false);
        Shape->RegisterComponent();
        R.Decks.Add(Shape);
    }
}

bool ANightPilot::ExerciseRelay(ANightState& State,float Dt)
{
    using namespace NightRelay;
    if(State.Phase!=ENightPhase::Battle || !IsValid(State.Island) || GetNetMode()==NM_Standalone)return false;
    FTrack& R=Track();
    const bool Hills=Hilly();
    const double LaunchX=Hills?LongStart:First;
    const double LaunchZ=Hills?(Foot-LongStart)*Rise(Descent)+3.:0.;
    const float Deadline=Hills?23.f:16.f;
    auto* World=GetWorld();
    const float Time=State.Elapsed();
    if(R.Round!=State.Match || R.World.Get()!=World)
    {
        R=FTrack();
        R.Round=State.Match;
        R.World=World;
        Box(*State.Island,R,FVector(800.,0,Deck-80.),FVector(4700.,Row*9,80.));
        Box(*State.Island,R,FVector(4140.,0,Deck+Lip-135.),FVector(4140.,Row*9,135.));
        if(Hills)
        {
            // All peers build the same real inclined collision. A single
            // crouch tap leads into a level runout and a 241 cm mantle.
            // From a standing start both axles cross the foot and crest.
            const FRotator Down(-Descent,0.,0.),Up(Ascent(State.Seed),0.,0.);
            const FVector Base(Runway,0.,Deck+Lip);
            const FVector End=Base+Up.RotateVector(FVector(ClimbLength,0.,0.));
            Box(*State.Island,R,FVector(Foot,0.,Deck)+Down.RotateVector(FVector(-2600.,0.,-50.)),
                FVector(2600.,Row*9,50.),Down);
            Box(*State.Island,R,Base+Up.RotateVector(FVector(ClimbLength*.5,0.,-56.)),
                FVector(ClimbLength*.5,Row*9,56.),Up);
            Box(*State.Island,R,End+FVector(3000.,0.,-72.),FVector(3000.,Row*9,72.));
            UE_LOG(LogTemp,Display,TEXT("Relay ramps %.0f down %.0f up %.0f rise"),Descent,Up.Pitch,End.Z-Base.Z);
        }
    }
    if(R.Finished)return false;
    auto* Host=World->GetAuthGameMode<ANightMode>();
    if(Host && !R.Started && Time>.38f)
    {
        R.Started=true;
        for(auto& P:Host->Fighters)
        {
            if(!P || P->Bot || !P->Alive())continue;
            const double Y=R.Grid.Num()*Row;
            auto& RowTest=R.Grid.AddDefaulted_GetRef();
            RowTest.Owner=P;
            RowTest.From=P->GetActorLocation();
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Car=World->SpawnActor<ANightBuggy>(FVector(752.,Y,Deck+Lip+3.),FRotator::ZeroRotator,Spawn);
            if(Car)R.Parts.Add(Car);
            P->Travel()->StopMovementImmediately();
            P->SetActorLocationAndRotation(FVector(LaunchX,Y,Deck+92.+LaunchZ),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
            P->Travel()->SetMovementMode(MOVE_Walking);
            P->ForceNetUpdate();
        }
        UE_LOG(LogTemp,Display,TEXT("Relay start %d lanes"),R.Grid.Num());
    }
    if(Time>=Deadline-1.f && !R.Sent)
    {
        R.Sent=true;
        HeldKeys.Reset();
        R.Local.Publish(TEXT("owner"),R.Lane);
        for(int I=0;I<R.Grid.Num();++I)R.Grid[I].Publish(TEXT("authority"),I);
    }
    static const bool Carpool=FParse::Param(FCommandLine::Get(),TEXT("NightCarpool"));
    // Add a second starting grid after the solo handling checks. Leave the
    // human controllers in charge of every enter, exit and throttle RPC.
    if(Carpool && Time>=Deadline && Time<Deadline+10.f)
    {
        const float T=Time-Deadline;
        HeldKeys.Reset();
        if(Host && !R.Pooled)
        {
            R.Pooled=true;
            for(auto& Test:R.Grid)if(auto* F=Test.Owner.Get())
                if(IsValid(F->Ride))F->Ride->LeaveRider(*F,true);
            for(auto& Part:R.Parts)if(Part.IsValid())Part->Destroy();
            R.Parts.Reset();
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            double Floor=Deck+Lip;
            if(Hills)Floor+=ClimbLength*FMath::Sin(FMath::DegreesToRadians(Ascent(State.Seed)));
            for(int K=0;K<R.Grid.Num();++K)
            {
                const int Class=K<4?4:2,Group=K<4?0:K<6?1:2;
                const FVector Origin(3090.,Group*Row,Floor);
                if(K==0 || K==4 || K==6)
                {
                    auto* Car=World->SpawnActor<ANightBuggy>(Origin+FVector(0,0,2),FRotator::ZeroRotator,Spawn);
                    Car->SetLayout(Class);
                    Car->Livery=Group;
                    R.Parts.Add(Car);
                }
                if(auto* F=R.Grid[K].Owner.Get())
                {
                    F->Travel()->StopMovementImmediately();
                    F->Travel()->Reach=false;
                    F->Gun=NightRules::Pistol;
                    auto& Slot=F->Gear[NightRules::Pistol];
                    Slot.Equipped=true;
                    Slot.Loaded=6;
                    Slot.Spare=33;
                    Slot.Variant=0;
                    Slot.Tier=0;
                    F->Mallet=false;
                    const FVector Side(K%4<2?92.:-92.,K%2==0?-237.:237.,92.);
                    F->SetActorLocationAndRotation(Origin+Side,FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
                    F->Travel()->SetMovementMode(MOVE_Walking);
                    F->ForceNetUpdate();
                }
            }
        }
        ANightFighter* Local=Fighter();
        if(!Local || !Local->Alive())return true;
        auto* Motor=Local->Ride.Get();
        static const bool Views=FParse::Param(FCommandLine::Get(),TEXT("NightRideViews"));
        if(Views && IsValid(Motor) && R.Lane>=0)
        {
            // The driver's chase camera plus three independent passenger
            // orbits. Do not change the simulation, seating or car inputs.
            constexpr double Offsets[]={0.,46.,-68.,152.};
            const double Yaw=Motor->GetActorRotation().Yaw+Offsets[R.Lane%4];
            SetControlRotation(FRotator(-11.-(R.Lane%4)*3.,Yaw,0.));
        }
        R.Press-=Dt;
        if(!IsValid(Motor) && T>=.66 && T<2.5f && R.Press<=0.f)
        {
            R.Press=.22f;
            ServerAction(NightKeys::Take,0);
        }
        if(IsValid(Motor) && Motor->Place(Local)!=INDEX_NONE)
        {
            if(T>=1.7f && T<4.45f)
            {
                R.Capacity=Motor->Seats();
                R.Full=FMath::Max(R.Full,Motor->Riders());
                R.Initial=Motor->Place(Local);
                R.Claim=Local->DriveTicket;
                R.Cruise=FMath::Max(R.Cruise,Motor->Speed());
            }
            if((T>2.55f && T<3.64f) || (T>6.33f && T<7.53f))
            {
                if(Motor->Driver==Local)
                {
                    HeldKeys.Add(EKeys::W);
                    if(T>3.02f)HeldKeys.Add(EKeys::LeftShift);
                }
                else HeldKeys.Add(EKeys::S);
            }
            else HeldKeys.Add(EKeys::SpaceBar);
            if(T>=2.79f && T<4.37f)
            {
                if(R.SeatShots==0)
                {
                    SeatLook(GetControlRotation(),false,true);
                    ServerAttack(false);
                    ++R.SeatShots;
                }
                if(T>3.56f)
                {
                    R.EmptyAfterFire=Local->Gear[NightRules::Pistol].Loaded;
                    R.EquippedSeat=Local->Body->PropId()==NightRules::Pistol;
                }
            }
            if(T>4.45f && T<4.75f && !R.ReloadAttempt)
            {
                R.ReloadAttempt=true;
                ServerAction(NightKeys::Reload,0);
            }
            if(T>6.12f && T<6.8f)R.AfterReload=Local->Gear[NightRules::Pistol].Loaded;
            if(T>=6.84f && T<8.25f)
            {
                if(R.SeatShots==1)
                {
                    SeatLook(GetControlRotation(),true,true);
                    ServerAttack(false);
                    ++R.SeatShots;
                }
                if(T>=7.65f)R.AtExit=Local->Gear[NightRules::Pistol].Loaded;
            }
            if(T>=4.8f && T<5.67f && R.Initial==0 && R.Press<=0.f)
            {
                R.Press=.2f;
                ServerAction(NightKeys::ExitRide,R.Claim);
            }
            if(T>=5.85f && T<8.3f && R.Initial>0)
            {
                R.After=Motor->Place(Local);
                R.Peers=Motor->Riders();
                R.Second=FMath::Max(R.Second,Motor->Speed());
                if(R.Initial==1 && R.After==1 && !R.Replayed && Local->DriveTicket==R.Claim && !Motor->HasDriver())
                {
                    R.Replayed=true;
                    // A seated passenger cannot drive the empty wheel.
                    ServerWheel(ANightBuggy::Gas,R.Claim,++DriveSequence,0,0);
                }
            }
        }
        else if(T>5.9f && T<8.1f && R.Initial==0)R.Detached=true;
        if(Host && T>8.43f && !R.Wreck)
        {
            R.Wreck=true;
            for(auto& Part:R.Parts)
                if(auto* Car=Cast<ANightBuggy>(Part.Get()))Car->Dent(ANightBuggy::MaxHP);
        }
        if(T>9.47f && !R.Checked)
        {
            R.Checked=true;
            const bool Free=!Local->Ride && Local->Travel()->IsComponentTickEnabled() &&
                Local->GetCapsuleComponent()->IsCollisionEnabled();
            UE_LOG(LogTemp,Display,TEXT("Carpool guns lane %d seat %d loaded %d reloaded %d after %d shown %d"),
                R.Lane,R.Initial,R.EmptyAfterFire,R.AfterReload,R.AtExit,int(R.EquippedSeat));
            UE_LOG(LogTemp,Display,TEXT("Carpool owner lane %d seats %d full %d first %d after %d peers %d speeds %.0f %.0f stale %d stepped %d free %d"),
                R.Lane,R.Capacity,R.Full,R.Initial,R.After,R.Peers,R.Cruise,R.Second,int(R.Replayed),int(R.Detached),int(Free));
        }
        return true;
    }
    // A real wall at Beacon Hill after the handling rig. Only the starting
    // positions are prescribed. Four owners issue their normal use commands,
    // one supplies throttle, the server vehicle resolves the actual impact,
    // and all peers check the collision group independently.
    static const bool Gate=FParse::Param(FCommandLine::Get(),TEXT("NightRideWall"));
    if(Gate && Time>=Deadline+10.f && Time<Deadline+18.f)
    {
        HeldKeys.Reset();
        const float T=Time-Deadline-10.f;
        constexpr int Panel=111;
        const FRotator Aim(0.,-67.12729,0.);
        const FVector Start=ANightIsland::At(-66410.26,65078.36,2.);
        auto* Land=State.Island.Get();
        auto& Art=Land->Architecture;
        if(!Art.Panels.IsValidIndex(Panel))return true;
        if(Host && !R.GateReady)
        {
            R.GateReady=true;
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Rover=World->SpawnActor<ANightBuggy>(Start,Aim,Spawn);
            if(!Rover)return true;
            Rover->SetLayout(4);
            Rover->Livery=4;
            R.Parts.Add(Rover);
            for(int I=0;I<R.Grid.Num();++I)
                if(auto* F=R.Grid[I].Owner.Get())
                {
                    if(IsValid(F->Ride))F->Ride->LeaveRider(*F,true);
                    F->Travel()->StopMovementImmediately();
                    F->Travel()->Reach=false;
                    FVector To=Start+Aim.RotateVector(FVector(I<2?90.:-90.,I%2==0?-238.:238.,0.));
                    To.Z=ANightIsland::Height(To.X,To.Y)+94.;
                    F->SetActorLocationAndRotation(To,Aim,false,nullptr,ETeleportType::TeleportPhysics);
                    F->Travel()->SetMovementMode(MOVE_Walking);
                    F->ForceNetUpdate();
                }
        }
        auto* Own=Fighter();
        if(!Own || !Own->Alive())return true;
        auto* Rover=Own->Ride.Get();
        if(!IsValid(Rover) && T>.7f && T<2.1f && T>R.GatePress)
        {
            R.GatePress=T+.29f;
            ServerAction(NightKeys::Take,0);
        }
        constexpr double Offset[]={0.,33.,-40.,87.};
        SetControlRotation(FRotator(-10.,Aim.Yaw+(R.Lane>=0?Offset[R.Lane%4]:0.),0.));
        if(IsValid(Rover))
        {
            HeldKeys.Add(Rover->Driver==Own && T>2.35f && T<6.25f?EKeys::W:EKeys::SpaceBar);
            R.GateSpeed=FMath::Max(R.GateSpeed,double(Rover->Speed()));
            R.GateAdvance=FMath::Max(R.GateAdvance,(Rover->GetActorLocation()-Start)|Aim.Vector());
        }
        if(T>1.8 && T<7.4)
        {
            ++R.GateViews;
            if(!IsValid(Rover) || Rover->Riders()!=4 || Rover->Place(Own)<0)++R.GateDropped;
            if(PlayerCameraManager && Own->HidesWearer(PlayerCameraManager->GetCameraLocation(),PlayerCameraManager->GetCameraRotation()))
                ++R.GateHidden;
        }
        const bool Live=Art.IsLive(Panel);
        if(T>1.5f && T<3.f && Live)R.GateSeen=true;
        if(!Live && R.GateFirst<0.)R.GateFirst=T;
        const bool Snap=R.GatePhoto==0?T>2.12f:R.GatePhoto==1?T>4.88f:
            R.GatePhoto==2?(R.GateFirst>0. && T>R.GateFirst+.15f):R.GatePhoto==3 && T>6.85f;
        const TCHAR* Names[]={TEXT("Board"),TEXT("Approach"),TEXT("Breach"),TEXT("Inside")};
        const TCHAR* StillLabel=Snap?Names[R.GatePhoto++]:TEXT("None");
        if(!Film(R,int(State.Seed),T,StillLabel,Live,Rover) && Snap)RecordView(State.Seed,StillLabel);
        if(T>7.48f && !R.GateReported)
        {
            R.GateReported=true;
            const auto& P=Art.Panels[Panel];
            bool Open=!Live && !P.Boxes.IsEmpty();
            for(int Index:P.Boxes)Open&=Land->Obstacles[Index].Gone && Land->CheckBody(Index,false);
            UE_LOG(LogTemp,Display,TEXT("Night ride wall %d lane %d seat %d observed %d open %d first %.4f peak %.2f advance %.2f frames %d dropped %d hidden %d"),
                int(State.Seed),R.Lane,IsValid(Rover)?Rover->Place(Own):-1,int(R.GateSeen),int(Open),R.GateFirst,
                R.GateSpeed,R.GateAdvance,R.GateViews,R.GateDropped,R.GateHidden);
        }
        return true;
    }
    if(Time>=Deadline)
    {
        for(auto& Stats:R.Grid)if(auto* P=Stats.Owner.Get())
        {
            if(IsValid(P->Ride))P->Ride->LeaveRider(*P,true);
            P->Travel()->StopMovementImmediately();
            P->SetActorLocation(Stats.From,false,nullptr,ETeleportType::TeleportPhysics);
            P->Travel()->SetMovementMode(MOVE_Walking);
            P->ForceNetUpdate();
        }
        for(auto& Part:R.Parts)if(Part.IsValid())Part->Destroy();
        for(auto& Part:R.Decks)if(Part.IsValid())Part->DestroyComponent();
        R.Finished=true;
        return false;
    }
    auto* Hero=Fighter();
    if(!Hero || !Hero->Alive() || R.Sent)return true;
    const FVector At=Hero->GetActorLocation();
    if(At.Z<Deck-100.)return true;
    if(R.Lane<0)R.Lane=FMath::RoundToInt(At.Y/Row);
    // Optional QA stall on a remote machine just before catching the
    // ledge. Exercise real server catch-up and replay using wall time.
    if(!HasAuthority() && R.Stage==0 && At.X>=-620. && At.X< -45. && R.Delays<4)
    {
        int Delay=0;
        if(FParse::Value(FCommandLine::Get(),TEXT("NightRelayDelay="),Delay) && Delay>0)
        {
            ++R.Delays;
            UE_LOG(LogTemp,Display,TEXT("Relay delay %d lane %d ms %d"),R.Delays,R.Lane,Delay);
            FPlatformProcess::SleepNoStats(FMath::Clamp(Delay,1,450)*.001f);
        }
    }
    if(Trace() && !HasAuthority() && R.Stage==0 && At.X>-690. && At.X<280.)
    {
        const auto& M=Hero->Travel()->Motion;
        UE_LOG(LogTemp,Display,TEXT("Relay pre owner %d dt %.5f x %.2f z %.2f age %.5f duration %.5f"),
            R.Lane,Dt,At.X,At.Z-Deck,M.Pull,M.Duration);
    }
    R.Clock+=Dt;
    R.Press-=Dt;
    R.Wait+=Dt;
    const int Was=R.Stage;
    HeldKeys.Reset();
    auto Use=[&]()
    {
        if(R.Press>0.f)return;
        // Replay two presses from the same view of the driver seat,
        // including on the host, whose first press runs synchronously.
        const bool Leaving=IsValid(Hero->Ride);
        const int32 Ticket=Hero->DriveTicket;
        if(Leaving && R.Stage==3)R.FirstRide=Hero->DriveTicket;
        Interact();
        ServerAction(Leaving?NightKeys::ExitRide:NightKeys::Take,Leaving?Ticket:0);
        UE_LOG(LogTemp,Display,TEXT("Relay repeat lane %d stage %d exit %d ticket %d"),R.Lane,R.Stage,int(Leaving),Ticket);
        R.Press=.66f;
    };
    if(R.Stage==0)
    {
        SetControlRotation(FRotator(-5.,0.,0.));
        if(R.Clock>.55f)
        {
            HeldKeys.Add(EKeys::W);
            HeldKeys.Add(EKeys::LeftShift);
            if(At.X>=LaunchX+490. && At.X<LaunchX+670.)HeldKeys.Add(EKeys::C);
            if(At.X>=-190. && At.X<120.)
            {
                HeldKeys.Add(EKeys::SpaceBar);
                Hero->Travel()->Reach=true;
                if(!R.Jumped){Hero->Jump();R.Jumped=true;}
            }
            else if(R.Jumped)Hero->StopJumping();
            if(At.X>448. && Hero->Travel()->IsMovingOnGround())++R.Stage;
        }
    }
    else if(R.Stage==1 || R.Stage==4)
    {
        if(IsValid(Hero->Ride))++R.Stage;
        else if(ANightBuggy::Nearby(*Hero))Use();
        else if(R.Stage==1 && At.X<540.)HeldKeys.Add(EKeys::W);
    }
    else if(R.Stage==2 || R.Stage==5)
    {
        const bool FirstTrip=R.Stage==2;
        if(!FirstTrip && R.FirstRide && Hero->DriveTicket!=R.FirstRide && IsValid(Hero->Ride))
        {
            // Deliver a delayed exit from the previous trip while the
            // second one is in progress. The server must ignore it.
            ServerAction(NightKeys::ExitRide,R.FirstRide);
            UE_LOG(LogTemp,Display,TEXT("Relay stale lane %d ticket %d on %d"),R.Lane,int(R.FirstRide),int(Hero->DriveTicket));
            R.FirstRide=0;
        }
        if(R.Wait<(FirstTrip?2.38f:1.18f))
        {
            HeldKeys.Add(FirstTrip?EKeys::W:EKeys::S);
            if(FirstTrip && R.Wait>.82f && R.Wait<1.11f)HeldKeys.Add(EKeys::D);
            static const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("NightDriveTrace"));
            if(Trace && FirstTrip && R.Wait>1.36f && R.Wait<2.08f)HeldKeys.Add(EKeys::LeftShift);
        }
        else
        {
            HeldKeys.Add(EKeys::SpaceBar);
            if(IsValid(Hero->Ride) && FMath::Abs(Hero->Ride->Speed())<72.f)++R.Stage;
        }
    }
    else if(R.Stage==3 || R.Stage==6)
    {
        if(IsValid(Hero->Ride)){HeldKeys.Add(EKeys::SpaceBar);Use();}
        else if(R.Wait>.32f)++R.Stage;
    }
    if(!Hero->Ride && (R.Stage==3 || R.Stage==6))HeldKeys.Remove(EKeys::SpaceBar);
    if(Was!=R.Stage)
    {
        UE_LOG(LogTemp,Display,TEXT("Relay lane %d stage %d at %.3f x%.0f y%.0f z%.0f"),R.Lane,R.Stage,Time,At.X,At.Y,At.Z-Deck);
        R.Wait=0;
    }
    return true;
}
#endif
