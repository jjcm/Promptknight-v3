#include "NightChecks.h"
#if !UE_BUILD_SHIPPING
#include "NightFighter.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

bool NightChecks::Traversal(UWorld* World)
{
    constexpr double Z=41800.;
    using V=FVector;
    auto* Arena=World->SpawnActor<AActor>();
    auto Solid=[&](V A,V B,FRotator Angle=FRotator::ZeroRotator)
    {
        auto* Box=NewObject<UBoxComponent>(Arena);
        Box->SetMobility(EComponentMobility::Static);
        Box->SetBoxExtent((B-A)*.5);
        Box->SetWorldLocationAndRotation((B+A)*.5+V(0,0,Z),Angle);
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->SetGenerateOverlapEvents(false);
        Box->RegisterComponent();
        return Box;
    };
    Solid(V(-4200,-900,-100),V(12800,900,0));
    int Total=0,Bad=0;
    for(int Hz:{24,30,60,90,120})
    {
        const float Dt=1.f/Hz;
        ANightFighter* Hero=nullptr;
        UNightMovement* M=nullptr;
        auto Spawn=[&](double X)
        {
            if(Hero)Hero->Destroy();
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Hero=World->SpawnActor<ANightFighter>(V(X,0,Z+90.25),FRotator::ZeroRotator,Params);
            Hero->Enter(TEXT("runner"),TEXT("Courier"),TEXT("sol"),true,7123);
            Hero->Gliding=false;
            M=Hero->Travel();
            M->GravityScale=1.31f;
            M->StopMovementImmediately();
            M->SetMovementMode(MOVE_Walking);
        };
        auto Check=[&](bool OK,const TCHAR* Label)
        {
            ++Total;
            if(OK)return;
            ++Bad;
            UE_LOG(LogTemp,Error,TEXT("Travel %d Hz failed %s x=%.1f z=%.1f velocity=%.1f stamina=%d mode=%d crouch=%d slide=%.2f pull=%.2f"),
                Hz,Label,Hero->GetActorLocation().X,Hero->GetActorLocation().Z-Z,M->Velocity.Size(),Hero->Stamina(),int(M->MovementMode),
                int(Hero->bIsCrouched),Hero->SlideProgress(),Hero->PullProgress());
        };
        auto Step=[&](int Ticks,bool Forward=true)
        {
            for(int I=0;I<Ticks;++I)
            {
                if(Forward)Hero->AddMovementInput(V::ForwardVector,1,true);
                M->TickComponent(Dt,LEVELTICK_All,&M->PrimaryComponentTick);
            }
        };
        for(const bool Hold:{false,true})
        {
            Spawn(-3600);
            Step(3,false);
            const double Floor=Hero->GetActorLocation().Z;
            Hero->Jump();
            double Apex=0.;
            int Frames=0,Top=0;
            do
            {
                Step(1,false);
                ++Frames;
                const double Height=Hero->GetActorLocation().Z-Floor;
                if(Height>Apex){Apex=Height;Top=Frames;}
                if(!Hold || Frames>Hz/2)Hero->StopJumping();
            } while(M->IsFalling() && Frames<Hz*2);
            Check(Frames*Dt>(Hold?.7:.60) && Frames*Dt<(Hold?.84:.71) &&
                  Apex>(Hold?116.:96.) && Apex<(Hold?140.:101.) && Hero->Health==100 &&
                  M->IsMovingOnGround() && !M->Motion.JumpArc && !Hero->JumpHint,
                  Hold?TEXT("held jump timing and clearance"):TEXT("tap jump timing and clearance"));
            UE_LOG(LogTemp,Display,TEXT("Night hop hz=%d hold=%d apex=%.2f rise=%.4f flight=%.4f"),Hz,int(Hold),Apex,Top*Dt,Frames*Dt);
        }
        Spawn(-3600);
        Step(3,false);
        const float WalkGravity=M->GetGravityZ();
        Hero->Jump();
        Step(1,false);
        Hero->StopJumping();
        Check(M->Motion.JumpArc && Hero->JumpHint && M->GetGravityZ()<1.4f*WalkGravity &&
              FMath::IsNearlyEqual(M->GetMaxJumpHeight(),98.f,1.f),TEXT("jump impulse"));
        Hero->LaunchCharacter(V(0.,0.,354.),true,true);
        Step(1,false);
        Check(!M->Motion.JumpArc && !Hero->JumpHint && M->GetGravityZ()==WalkGravity,
              TEXT("external launch takes over"));
        M->SetMovementMode(MOVE_Walking);
        M->SetMovementMode(MOVE_Falling);
        Check(M->GetGravityZ()==WalkGravity,TEXT("walking off a ledge"));
        Spawn(-3600);
        Hero->SetControls(false,true,false,false);
        Step(Hz,false);
        Check(Hero->Stamina()==100 && !Hero->Bursting(),TEXT("idle"));
        // Reproduce the two large corrections seen in the multiplayer
        // uphill course. Exercise both takeoff changes and lateral replay.
        for(bool Across:{false,true})
        {
            FNightTraverseState C;
            C.Start=V(-38.,0.,90.);
            C.Lip=V(0.,0.,241.);
            C.Landing=V(54.,0.,331.3);
            C.Duration=.77831f;
            FNightCatchTrack Show;
            V Prior=C.Start;
            bool Clean=true;
            auto Draw=[&](float T,bool Correction)
            {
                C.Pull=C.Duration*T;
                const float Was=Show.Phase;
                const V Shift=Show.Step(C,88.,Dt,Correction);
                const V Pose=C.PositionAt(T,88.)+Shift;
                Clean&=Show.Phase>=Was && Shift.Size()<100.01 &&
                       Pose.Equals(C.PositionAt(Show.Phase,88.),.1) &&
                       (Show.Phase>=C.CrossEnd(88.) || Pose.Z+.06>=Prior.Z) &&
                       Pose.X+.06>=Prior.X && (Pose.X<-37.99 || Pose.Z>=335.99 || Pose.X>53.99);
                Prior=Pose;
            };
            Draw(Across?.816679f:.479535f,false);
            if(!Across)C.Start.Z-=9.;
            const float Back=Across?.660616f:.238837f;
            Draw(Back,true);
            Clean&=Show.Offset;
            for(float T=Back+Dt/C.Duration;T<1.f;T+=Dt/C.Duration)Draw(T,false);
            Draw(1.f,false);
            Check(Clean && !Show.Offset && Prior.Equals(C.Landing,.05),
                  Across?TEXT("replay stays on the rail"):TEXT("replay stays on the lift"));
            C.Pull=C.Duration*.3f;
            C.Lip.Y+=102.;
            Check(Show.Step(C,88.,Dt,true).IsZero() && FMath::IsNearlyEqual(Show.Phase,.3f),TEXT("new grip clears offset"));
            C.Duration=0.f;
            Check(Show.Step(C,88.,Dt,true).IsZero() && Show.Phase<0 && !Show.Offset,TEXT("broken grip clears offset"));
        }

        Step(Hz);
        Check(Hero->Bursting() && M->Velocity.X>690. && Hero->Stamina()>=84 && Hero->Stamina()<=88,TEXT("full speed"));
        Step(Hz*5+Hz/2);
        Check(Hero->Bursting() && Hero->Stamina()>0 && Hero->Stamina()<8,TEXT("extended burst"));
        Step(Hz*3/4);
        Check(Hero->Winded() && Hero->Stamina()==0 && M->Velocity.X<=386.,TEXT("exhaust"));
        Step(Hz+Hz/4);
        Check(Hero->Winded() && Hero->Stamina()>0 && Hero->Stamina()<50,TEXT("cooldown"));
        Step(Hz*2+Hz/2);
        Check(Hero->Bursting() && Hero->Stamina()>1,TEXT("second wind"));
        Hero->SetControls(false,false,false,false);
        Step(Hz*6,false);
        Check(!Hero->Winded() && Hero->Stamina()==100,TEXT("recovered"));

        for(int Boost=0;Boost<2;++Boost)
        {
            Spawn(-2300);
            Hero->SetControls(false,Boost!=0,false,false);
            Step(Hz);
            const double X=Hero->GetActorLocation().X;
            Hero->SetControls(false,Boost!=0,false,true);
            Step(1);
            const double Start=M->Velocity.X;
            Check(Hero->SlideProgress()>=0 && Hero->bIsCrouched && Start>(Boost?760.:500.),TEXT("enter slide"));
            if(Boost)Hero->SetControls(false,false,false,false);
            Step(Hz/2);
            Check(Hero->SlideProgress()>=0 && Hero->bIsCrouched && M->Velocity.X<Start,TEXT("slide slows"));
            const double Distance=Hero->GetActorLocation().X-X;
            Check(Distance>(Boost?300.:170.),TEXT("carry"));
            Step(Hz);
            Check(Hero->SlideProgress()<0 && bool(Hero->bIsCrouched)==!Boost,TEXT("stand or stay low"));
            UE_LOG(LogTemp,Display,TEXT("Travel %d Hz slide %d entry %.1f half-second %.1f"),Hz,Boost,Start,Distance);
        }
        // A tap starts a slide. It should carry a player all the way
        // down a long grade and recover normally on the run-out.
        for(double Degrees:{6.,14.,21.,32.})
        {
            const FRotator Bank(-Degrees,0.,0.);
            const V End(5000.,0.,0.);
            const double Length=6800.;
            const V Center=End+Bank.RotateVector(V(-Length*.5,0,-50));
            auto* Hill=Solid(Center-V(Length*.5,490,50),Center+V(Length*.5,490,50),Bank);
            const V Top=End+Bank.RotateVector(V(-Length+300.,0,0));
            Spawn(Top.X);
            Hero->SetActorLocation(Top+V(0,0,Z+90.2+38.*(1./cos(FMath::DegreesToRadians(Degrees))-1.)),false,nullptr,ETeleportType::TeleportPhysics);
            Hero->SetControls(false,true,false,false);
            Step(Hz);
            Hero->SetControls(false,false,false,true);
            Step(1);
            Hero->SetControls(false,false,false,false);
            const bool Steep=Degrees>=14.;
            int Samples=0;
            double Slowest=MAX_dbl;
            while(Hero->SlideProgress()>=0 && Samples<Hz*17 && Hero->GetActorLocation().X<End.X-60.)
            {
                Step(1,false);
                if(Hero->SlideProgress()>=0)Slowest=FMath::Min(Slowest,M->Velocity.Size2D());
                ++Samples;
            }
            UE_LOG(LogTemp,Display,TEXT("Slide slope %.0f Hz %d seconds %.2f min %.1f x %.0f end %.0f"),
                Degrees,Hz,Samples*Dt,Slowest,Hero->GetActorLocation().X,End.X);
            if(Steep)Check(Hero->SlideProgress()>=.23f && Hero->SlideProgress()<=.73f && Slowest>295.
                          && Hero->GetActorLocation().X>=End.X-60.,TEXT("continuous descent"));
            else Check(Samples*Dt<1.f,TEXT("shallow grade"));
            Step(Hz,false);
            Check(Hero->SlideProgress()<0 && !Hero->bIsCrouched,TEXT("flat runout"));
            Hill->DestroyComponent();
        }

        // A long run meets a shallow bench before dropping again.
        // Drive the exact same path with a single tap, a second tap,
        // a held crouch and a deliberate brake.
        for(int Mode=0;Mode<4;++Mode)
        {
            constexpr double Degrees=24.;
            const FRotator Bank(-Degrees,0.,0.);
            auto Ramp=[&](V Bottom,double Length)
            {
                const V Center=Bottom+Bank.RotateVector(V(-Length*.5,0,-50));
                auto* Ground=Solid(Center-V(Length*.5,600,50),Center+V(Length*.5,600,50),Bank);
                return TPair<UBoxComponent*,V>(Ground,Bottom+Bank.RotateVector(V(-Length,0,0)));
            };
            const V End(5000.,0.,0.);
            const auto Lower=Ramp(End,12300.);
            const V TopStep=Lower.Value-V(146.,0.,0.);
            auto* Bench=Solid(TopStep-V(0,600,100),Lower.Value+V(0,600,0));
            const auto Higher=Ramp(TopStep,9600.);
            const V Start=Higher.Value+Bank.RotateVector(V(320.,0.,0.));
            Spawn(Start.X);
            Hero->SetActorLocation(Start+V(0,0,Z+94.),false,nullptr,ETeleportType::TeleportPhysics);
            Hero->SetControls(false,true,false,false);
            Step(Hz);
            Hero->SetControls(false,false,false,true);
            Step(1);
            bool Lost=false,Reentered=false;
            int N=0;
            while(N<Hz*29 && Hero->GetActorLocation().X<End.X-79.)
            {
                ++N;
                Hero->SetControls(false,false,false,Mode==2 || (Mode==1 && N==Hz*3));
                if(Mode==3 && N>Hz*2)Hero->AddMovementInput(-V::ForwardVector,1.f,true);
                Step(1,false);
                if(Hero->SlideProgress()<0){Lost=true;break;}
                if(N>Hz && Hero->SlideProgress()<.3f)Reentered=true;
            }
            const double Moved=Hero->GetActorLocation().X-Start.X;
            if(Mode==3)Check(Lost && N*Dt<4.8 && Moved<4650.,TEXT("downhill brake"));
            else
            {
                Check(!Lost && !Reentered && N*Dt>18. && Moved>19100.,TEXT("one slide through bench"));
                Step(Hz,false);
                Check(Hero->SlideProgress()<0 && bool(Hero->bIsCrouched)==(Mode==2),TEXT("recovery after extended slide"));
            }
            UE_LOG(LogTemp,Display,TEXT("Travel long grade %d Hz mode %d time %.3f travel %.1f cm ended %d restarted %d"),
                Hz,Mode,N*Dt,Moved,int(Lost),int(Reentered));
            Bench->DestroyComponent();
            Higher.Key->DestroyComponent();
            Lower.Key->DestroyComponent();
        }
        Spawn(-500);
        Hero->SetControls(false,false,false,true);
        Step(Hz);
        Check(Hero->bIsCrouched && Hero->SlideProgress()<0 && M->Velocity.X<=135,TEXT("ordinary crouch"));

        auto Ledge=[&](int Rise,bool Hold,bool Ceiling,bool Rail,bool Break,bool Want,const TCHAR* Label,bool HeldBefore=false)
        {
            Spawn(-472);
            TArray<UBoxComponent*> Pieces;
            Pieces.Add(Solid(V(0,-280,0),V(1300,280,Rise-(Rail?99:0))));
            if(Rail)Pieces.Add(Solid(V(0,-280,Rise-99),V(17,280,Rise)));
            if(Ceiling)Pieces.Add(Solid(V(-72,-280,Rise+125),V(380,280,Rise+177)));
            while(Hero->GetActorLocation().X<-175 && Hero->GetActorLocation().Z>Z)
            {
                const V Before=Hero->GetActorLocation();
                Step(1);
                if(Hero->GetActorLocation().X<Before.X+.01)break;
            }
            M->Reach=Hold;
            if(!HeldBefore)Hero->Jump();
            bool Grab=false,Finish=false,Abort=false;
            for(int J=0;J<2*Hz;++J)
            {
                Step(1);
                if(Hero->PullProgress()>=0)
                {
                    if(!Grab && Break)Pieces[0]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Grab=true;
                }
                else if(Grab)
                {
                    if(Break && M->IsFalling() && Hero->GetActorLocation().X<0)Abort=true;
                    if(M->IsMovingOnGround() && Hero->GetActorLocation().X>0 &&
                       FMath::Abs(Hero->GetActorLocation().Z-Z-Rise+(Rail?99:0)-90.)<4)Finish=true;
                }
            }
            const V At=Hero->GetActorLocation();
            const bool OnDeck=FMath::Abs(At.Z-Z-Rise+(Rail?99:0)-90.)<4;
            Check(Want?(Grab && Finish && OnDeck):(!Finish && (Break?Grab && Abort && At.Z<Z+94.:!Grab && At.X<0)),Label);
            UE_LOG(LogTemp,Display,TEXT("Travel %d Hz %s held=%d grabbed=%d landed=%d xyz %.1f %.1f %.1f"),Hz,
                Label,int(Hold),int(Grab),int(Finish),At.X,At.Y,At.Z-Z);
            for(auto* P:Pieces)P->DestroyComponent();
        };
        Ledge(231,true,false,false,false,true,TEXT("balcony"));
        Ledge(355,true,false,false,false,true,TEXT("storey"));
        Ledge(255,true,false,true,false,true,TEXT("parapet"));
        Ledge(360,true,false,false,false,true,TEXT("already holding jump"),true);
        Ledge(432,true,false,false,false,false,TEXT("unreachable"));
        Ledge(238,false,false,false,false,false,TEXT("jump alone"));
        Ledge(231,true,true,false,false,false,TEXT("no headroom"));
        Ledge(231,true,false,false,true,false,TEXT("panel destroyed"));
        Hero->Destroy();
    }
    Arena->Destroy();
    UE_LOG(LogTemp,Display,TEXT("Travel checks %d cases at 24-120 Hz, %d failed."),Total,Bad);
    return Bad==0;
}
#endif
