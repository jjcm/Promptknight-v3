#include "NightPilot.h"

#if !UE_BUILD_SHIPPING
#include "NightFrames.h"
#include "NightCabin.h"
#include "NightSupport.h"
#include "NightStage.h"
#include "NightBook.h"
#include "NightBuggy.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightAtlas.h"
#include "NightSound.h"
#include "ReefGeometry.h"
#include "Performer.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/HUD.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

// One fixed obstacle, all rigs. Run the actual character, movement task,
// ground queries, camera, seat, collision and animation clock together.
void ANightPilot::TestOuting(float Dt)
{
    using V=FVector;
    using Car=ANightBuggy;
    struct FTrial
    {
        TWeakObjectPtr<ANightFighter> Actor;
        TWeakObjectPtr<Car> Buggy;
        V Base;
        FString Folder,Key,Skin,Trace;
        float T=0,OnTop=0,InCar=0,Exit=0,Skid=0,Climb=0,Peak=0;
        int Frame=0,Tail=0,Every=1,FootRegion=-1;
        bool Jumped=false,Driving=false,Stopped=false,Close=false;
    };
    static FTrial Run;
    const auto Cmd=FCommandLine::Get();
    const bool Render=FApp::CanEverRender();
    const bool Sound=FParse::Param(Cmd,TEXT("DeterministicAudio"));
    const bool Pipe=FParse::Param(Cmd,TEXT("NightPipe"));
    auto Fail=[&](const TCHAR* What)
    {
        UE_LOG(LogTemp,Error,TEXT("Outing error at %.3f s, %s"),Run.T,What);
        if(!Run.Folder.IsEmpty())FFileHelper::SaveStringToFile(Run.Trace,*(Run.Folder/TEXT("failed.csv")));
        if(Pipe)NightFrames::Finish();
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    if(Run.Tail)
    {
        if(++Run.Tail>100)FPlatformMisc::RequestExit(false);
        return;
    }
    auto* World=GetWorld();
    auto* Mode=World->GetAuthGameMode<ANightMode>();
    if(!Mode || !Mode->Match || (Render && (!Stage || !Stage->Camera)))return;
    auto& State=*Mode->Match;
    if(!TestStep)
    {
        if(GetNetMode()!=NM_Standalone || !FParse::Param(Cmd,TEXT("NightSandbox")))return Fail(TEXT("sandbox"));
        if(!FParse::Value(Cmd,TEXT("NightOut="),Run.Key) || !UWardrobe::IsKey(Run.Key))return Fail(TEXT("output key"));
        if(!FParse::Value(Cmd,TEXT("NightSkin="),Run.Skin) || !UWardrobe::IsKey(Run.Skin))return Fail(TEXT("skin"));
        FParse::Value(Cmd,TEXT("NightStride="),Run.Every);
        FParse::Value(Cmd,TEXT("NightFoleyBiome="),Run.FootRegion);
        Run.Every=FMath::Clamp(Run.Every,1,800);
        Run.Close=FParse::Param(Cmd,TEXT("NightClose"));
        Run.Folder=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Shots")/Run.Key);
        IFileManager::Get().MakeDirectory(*Run.Folder,true);
        if(Stage)Stage->Show(false);
        if(auto* H=GetHUD())H->bShowHUD=false;
        State.Phase=ENightPhase::Battle;
        State.Match=TEXT("Outing");
        State.Seed=4259;
        State.BattleStart=State.Started=NightRules::Now(World);
        auto* Site=State.Prepare(true);
        if(!Site || !Site->Ready())return Fail(TEXT("island"));
        if(Sound && Book && Book->Temporary)Book->Music=0;
        if(Pipe)
        {
            if(!Render || Run.Every!=1 || !FParse::Param(Cmd,TEXT("RenderOffscreen")))return Fail(TEXT("offscreen only"));
            if(!NightFrames::Start(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Plates")/Run.Key)))
                return Fail(TEXT("pipe"));
        }
        const auto* Lot=NightReach::Lots().FindByPredicate([](const auto& L){return L.Kind==40;});
        if(!Lot)return Fail(TEXT("clearance"));
        Run.Base=Lot->Origin;
        auto* Platform=World->SpawnActor<AActor>();
        auto* Hull=NewObject<UBoxComponent>(Platform);
        Platform->SetRootComponent(Hull);
        Hull->SetMobility(EComponentMobility::Static);
        Hull->SetBoxExtent(V(570,563,135));
        Hull->SetWorldLocation(Run.Base+V(570,0,106));
        Hull->SetCollisionProfileName(TEXT("BlockAll"));
        Hull->SetGenerateOverlapEvents(false);
        Hull->RegisterComponent();
        if(Render)
        {
            Reef::FReefMesh Deck;
            Deck.Box(V(0,0,-3),V(568,559,126),0x663832);
            for(int I=0;I<30;++I)Deck.Box(V(-551+38*I,0,129),V(18.6,563,6),
                I%4==1?0xE9AC75:I%3==0?0xCA8954:0xCD9767);
            for(int I=0;I<8;++I)
                Deck.Box(V(-567,0,-114+30*I),V(3,559,14.6),I%3==2?0x99543D:0xA35E44);
            for(int I=-2;I<=2;++I)
                Deck.Box(V(-569,250*I,-5),V(2,10,126),0x3C4051);
            Deck.Render(Hull);
        }
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Run.Buggy=World->SpawnActor<Car>(Run.Base+V(-2180,1470,4),FRotator::ZeroRotator,Spawn);
        V Start=Run.Base+V(-2450,0,92);
        if(Run.FootRegion>=0)
        {
            // Find a level 40 m lane inside one biome for side-by-side
            // footstep comparisons. Keep collision, foliage and floor probes.
            int Lane=0;
            FParse::Value(Cmd,TEXT("NightFoleyLane="),Lane);
            FRandomStream Pattern(2781+Run.FootRegion);
            bool Found=false;
            for(int Try=0;Try<20000 && !Found;++Try)
            {
                const FVector2D A(Pattern.FRandRange(-153000,153000),Pattern.FRandRange(-153000,153000));
                const V Origin=ANightIsland::At(A.X,A.Y,0);
                if(Origin.Z<425 || NightReach::Climate(A).Region()!=Run.FootRegion)continue;
                bool Clear=true;
                V Prev=Origin;
                for(int I=0;I<=20 && Clear;++I)
                {
                    const FVector2D Pt=A+FVector2D(200.*I,0.);
                    const V Here=ANightIsland::At(Pt.X,Pt.Y,0);
                    Clear=NightReach::Climate(Pt).Weight[Run.FootRegion]>.93f && NightReach::Clearance(Pt)>925.f &&
                        NightReach::Trail(Pt)>800.f && FMath::Abs(Here.Z-Prev.Z)<16 && FMath::Abs(Here.Z-Origin.Z)<107;
                    for(double Side:{-365.,0.,260.})
                        if(Clear && World->OverlapBlockingTestByChannel(Here+V(0,Side,115),FQuat::Identity,
                            ECC_Visibility,FCollisionShape::MakeSphere(75.f)))Clear=false;
                    Prev=Here;
                }
                if(!Clear)continue;
                if(Lane>0){--Lane;continue;}
                Run.Base=Origin;
                Start=Origin+V(0,0,96);
                Found=true;
            }
            if(!Found)return Fail(TEXT("no clear foley lane"));
        }
        Run.Actor=World->SpawnActor<ANightFighter>(Start,FRotator::ZeroRotator,Spawn);
        if(!Run.Actor.IsValid() || !Run.Buggy.IsValid())return Fail(TEXT("spawn"));
        FParse::Value(Cmd,TEXT("NightPaint="),Run.Buggy->Livery);
        auto& Hero=*Run.Actor.Get();
        Hero.Enter(TEXT("runner"),TEXT("Courier"),Run.Skin,false,237);
        if(!FParse::Param(Cmd,TEXT("NightHammerRide")))Hero.EquipRangePistol();
        Hero.Gliding=false;
        Hero.Travel()->StopMovementImmediately();
        Hero.Travel()->SetMovementMode(MOVE_Walking);
        Spectating=&Hero;
        Run.Trace=TEXT("frame,t,x,y,z,speed,energy,skid,pull,drive,steer,motor,r_depth,r_shift,r_high,l_depth,l_shift,l_high\n");
        ++TestStep;
    }
    if(!Run.Actor.IsValid() || !State.Island || !Run.Buggy.IsValid())return Fail(TEXT("actor lost"));
    auto& Hero=*Run.Actor.Get();
    auto& Motor=*Run.Buggy.Get();
    auto& Move=*Hero.Travel();
    const V Feet=Move.GetActorFeetLocation(),P=Feet-Run.Base;
    State.Island->PlantNear(Feet,V::ForwardVector,Dt);
    if(Render)
    {
        if(GetViewTarget()!=Stage->Camera)SetViewTarget(Stage->Camera);
        V Look=Feet+V(30,0,91);
        V Offset(187,-354,30);
        if(Run.Driving)
        {
            Look=Motor.GetActorLocation()+V(0,0,126);
            Offset=FRotator(0,Motor.GetActorRotation().Yaw-36-23*Run.InCar,0).Vector()*(Run.Close?391.:729.);
            Offset.Z=Run.Close?104.:168.;
            if(Run.Close)Look.Z+=8;
        }
        else
        {
            double Side=FMath::SmoothStep(-1160.,-283.,P.X);
            Offset=FMath::Lerp(Offset,V(-210,-427,59),Side)*(Run.Close?.71:1.);
            Look.Z-=42*FMath::SmoothStep(.57f,.92f,Run.T)*(1.-FMath::SmoothStep(1.54f,1.94f,Run.T));
        }
        if(!Run.Driving && FParse::Param(Cmd,TEXT("NightSide")))
        {
            Offset.X=-7.;
            Offset.Y=Run.Close?-336.:-406.;
            Offset.Z=6.;
            Look.X=Feet.X+10.;
        }
        if(Run.FootRegion>=0)
        {
            const double Low=FMath::SmoothStep(3.48f,3.98f,Run.T)*(1.-FMath::SmoothStep(4.31f,4.69f,Run.T));
            Look=Feet+V(44.,0,90.-Low*29.);
            Offset=V(-162.+268.*Run.T/5.2,-386.,52.-Low*22.);
        }
        Stage->Camera->SetActorLocationAndRotation(Look+Offset,(-Offset).Rotation());
        Stage->Camera->GetCameraComponent()->SetFieldOfView(59.f);
    }
    if((Render && (!Hero.Body || !Hero.Body->Rig)) || TestStep<46)
    {
        if(++TestStep>800)Fail(TEXT("wardrobe"));
        return;
    }
    if(Run.FootRegion>=0)
    {
        Hero.SetControls(false,Run.T>=2.04f,false,Run.T>=3.66f && Run.T<3.99f);
        if(Run.T<4.51f)Hero.AddMovementInput(V::ForwardVector,1,true);
        if(Hero.SlideProgress()>=0)Run.Skid+=Dt;
        if(Run.T>=5.18f)
        {
            if(P.X<2160 || Run.Skid<.52f)return Fail(TEXT("interrupted foley run"));
            if(Pipe)NightFrames::Finish();
            if(!FFileHelper::SaveStringToFile(Run.Trace,*(Run.Folder/TEXT("travel.csv"))))return Fail(TEXT("write"));
            UE_LOG(LogTemp,Display,TEXT("Foley route complete %s frames %d, slide %.3f"),NightReach::Region(Run.FootRegion),Run.Frame,Run.Skid);
            if(Sound){World->GetSubsystem<UNightSound>()->FinishBounce();Run.Tail=1;}
            else FPlatformMisc::RequestExit(false);
            return;
        }
    }
    else if(!Run.Driving)
    {
        Hero.SetControls(false,true,false,Run.T>=.78f && Run.T<1.09f);
        if(P.X<440)Hero.AddMovementInput(V::ForwardVector,1,true);
        if(!Run.Jumped && P.X>=-172){Move.Reach=true;Hero.Jump();Run.Jumped=true;}
        if(Hero.SlideProgress()>=0)Run.Skid+=Dt;
        if(Hero.PullProgress()>=0)Run.Climb+=Dt;
        if(P.Z>232 && P.X>240 && Move.IsMovingOnGround())Run.OnTop+=Dt;
        if(Run.OnTop>.6f)
        {
            if(Run.Skid<.55f || Run.Climb<.16f)return Fail(TEXT("missed action"));
            Hero.Release();
            Move.StopMovementImmediately();
            Move.ResetMotion();
            Hero.SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
            Hero.SetActorLocation(Motor.GetActorLocation()+V(0,-190,91),false,nullptr,ETeleportType::TeleportPhysics);
            Move.SetMovementMode(MOVE_Walking);
            if(!Motor.Board(Hero))return Fail(TEXT("boarding"));
            Run.Driving=true;
        }
        else if(Run.T>7.f)return Fail(TEXT("blocked"));
    }
    else if(!Run.Stopped)
    {
        Run.InCar+=Dt;
        const float T=Run.InCar;
        Motor.SetPedals(T<.33f?0:T<2.56f?(Car::Gas|(T>.87f && T<1.21f?Car::Left:T>1.46f && T<1.85f?Car::Right:0)):Car::Brake);
        Run.Peak=FMath::Max(Run.Peak,Motor.Speed());
        if(T>3.6f && FMath::Abs(Motor.Speed())<60)
        {
            if(!Motor.Leave() || Run.Peak<1190 || Motor.HP!=Car::MaxHP)return Fail(TEXT("drive"));
            Run.Stopped=true;
        }
        else if(T>5.5f)return Fail(TEXT("brakes"));
    }
    else if((Run.Exit+=Dt)>.55f)
    {
        if(!Move.IsMovingOnGround() || Hero.Ride)return Fail(TEXT("exit"));
        if(Pipe)NightFrames::Finish();
        if(!FFileHelper::SaveStringToFile(Run.Trace,*(Run.Folder/TEXT("travel.csv"))))return Fail(TEXT("write"));
        UE_LOG(LogTemp,Display,TEXT("Outing complete %s frames %d skid %.3f pulley %.3f peak %.1f"),*Run.Skin,Run.Frame,Run.Skid,Run.Climb,Run.Peak);
        if(Sound){World->GetSubsystem<UNightSound>()->FinishBounce();Run.Tail=1;}
        else FPlatformMisc::RequestExit(false);
        return;
    }
    V Gap[2]{V::ZeroVector,V::ZeroVector};
    if(Hero.Body && Hero.Body->Rig && (Hero.Ride || Hero.PullProgress()>=0))
    {
        const auto& R=*Hero.Body->Rig;
        for(int K=0;K<2;++K)
        {
            const int Sign=K?-1:1;
            const int Joint=NightSupport::GripBone(R,K);
            if(Joint<0)continue;
            const V Palm=Hero.Body->Center(R.Names[Joint]);
            if(Hero.Ride)
            {
                const V Wheel(NightCabin::Grip(K,Motor.Turn()));
                Gap[K]=Hero.Body->GetComponentTransform().InverseTransformPosition(Palm)-Wheel;
            }
            else Gap[K]=Palm-Move.Motion.Lip-V(0,Sign*NightSupport::Span(R),NightSupport::Padding(R));
        }
    }
    Run.Trace+=FString::Printf(TEXT("%d,%.4f,%.2f,%.2f,%.2f,%.2f,%d,%.3f,%.3f,%d,%.3f,%.1f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n"),
        Run.Frame,Run.T,P.X,P.Y,P.Z,Move.Velocity.Size2D(),Hero.Stamina(),Hero.SlideProgress(),Hero.PullProgress(),
        int(Hero.Ride!=nullptr),Motor.Turn(),Motor.Speed(),Gap[0].X,Gap[0].Y,Gap[0].Z,Gap[1].X,Gap[1].Y,Gap[1].Z);
    if(Render && !(Run.Frame%Run.Every) && !FParse::Param(Cmd,TEXT("NightNoFrames")))
        FScreenshotRequest::RequestScreenshot(Run.Folder/FString::Printf(TEXT("f%06d.png"),Run.Frame),false,false);
    ++Run.Frame;
    Run.T+=Dt;
}
#endif
