#include "NightPilot.h"
#if !UE_BUILD_SHIPPING
#include "NightBook.h"
#include "NightBuggy.h"
#include "NightChest.h"
#include "NightDestinations.h"
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightMode.h"
#include "NightRules.h"
#include "NightSound.h"
#include "NightTraversal.h"
#include "Wardrobe.h"
#include "InputKeyEventArgs.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

// Developer-only continuous trip from the front door to the summit and back.
// One practice map visit, followed entirely by ordinary mouse and key input.
// Keep the actual layout, trees, chest roll, parked cars and gameplay camera.
void ANightPilot::TestSnowRun()
{
    enum class EPart { Arrival, Door, Chest, Turn, Out, Board, Seat, Rise, Brake, View, Run, Slide, Finish };
    struct FRun
    {
        EPart Part=EPart::Arrival;
        TWeakObjectPtr<ANightBuggy> Buggy;
        TWeakObjectPtr<ANightChest> Chest;
        TArray<FVector> Lane;
        FVector Parking=FVector::ZeroVector,Hill=FVector::ZeroVector,Start=FVector::ZeroVector;
        double At=0.,Time=0.,BrakeAt=12450.,Peak=0.,Begin=0.;
        int Point=0,Frame=0,Every=1,Tail=0;
        bool Active=false;
        FString Dir,Log;
    };
    static FRun R;
    const auto* Cmd=FCommandLine::Get();
    const double Dt=GetWorld()->GetDeltaSeconds();
    auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
    auto* State=StateOfPlay();
    if(R.Tail)
    {
        if(++R.Tail>120)FPlatformMisc::RequestExit(false);
        return;
    }
    auto Write=[&]()
    {
        return !R.Dir.IsEmpty() && FFileHelper::SaveStringToFile(R.Log,*(R.Dir/TEXT("drive.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    };
    auto Fail=[&](const TCHAR* Why)
    {
        UE_LOG(LogTemp,Error,TEXT("Night snow run failed at %d (%.3f). %s"),int(R.Part),R.Time,Why);
        Write();
        TestStep=-1;
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    if(!Host || !State || !State->Practice || !Book->Temporary || GetNetMode()!=NM_Standalone ||
       !FParse::Param(Cmd,TEXT("NightSandbox")))return Fail(TEXT("Requires a standalone sandbox in practice"));
    if(State->Phase==ENightPhase::Countdown || State->Elapsed()<.8f)return;
    auto* Hero=Fighter();
    if(!Hero || !Hero->Alive() || State->Field!=1 || Book->Committed() || Book->Games || !State->Island)
        return Fail(TEXT("Expected one live practice player"));
    auto Next=[&](EPart Part)
    {
        R.Part=Part;
        R.At=R.Time;
        const FVector P=Hero->GetActorLocation();
        UE_LOG(LogTemp,Display,TEXT("Night snow run stage %d at %.3f s, %.1f %.1f %.1f"),int(Part),R.Time,P.X,P.Y,P.Z);
    };
    if(R.Part==EPart::Arrival)
    {
        FString Tag;
        if(!FParse::Value(Cmd,TEXT("NightOut="),Tag) || !UWardrobe::IsKey(Tag))return Fail(TEXT("Output key"));
        R.Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Shots")/Tag);
        IFileManager::Get().MakeDirectory(*R.Dir,true);
        R.Log=TEXT("frame,t,stage,x,y,z,pace,car_x,car_y,car_z,speed,heading,steer,hp,station,grade,slide,flight,seated,open,yaw,pitch,keys,eye_x,eye_y,eye_z\n");
        FParse::Value(Cmd,TEXT("NightSampleEvery="),R.Every);
        FParse::Value(Cmd,TEXT("NightBrakeAt="),R.BrakeAt);
        R.Every=FMath::Max(1,R.Every);
        const auto& Map=State->Island->Architecture;
        constexpr int Walk=207,Room=202;
        if(!Map.Walks.IsValidIndex(Walk))return Fail(TEXT("Missing chalet path"));
        R.Lane=Map.Walks[Walk];
        for(const auto& Box:Host->Chests)if(Box->Socket==Room)R.Chest=Box.Get();
        for(const auto& Car:Host->Motors)
            if(FVector::Dist2D(Car->GetActorLocation(),FVector(-105370.,85152.,0.))<135.)R.Buggy=Car.Get();
        if(!R.Chest.IsValid() || !R.Buggy.IsValid() || R.Lane.Num()<2)return Fail(TEXT("Use seed 17 or 1340"));
        R.Parking=R.Buggy->GetActorLocation();
        double Bearing=-36.07;
        FParse::Value(Cmd,TEXT("NightBearing="),Bearing);
        R.Hill=FRotator(0.,Bearing,0.).Vector();
        for(FVector X:R.Lane)UE_LOG(LogTemp,Display,TEXT("Night snow path %.1f %.1f %.1f"),X.X,X.Y,X.Z);
        Mark=FVector2D(R.Lane[0]);
        HasMark=true;
        if(!Host->Visit(this,NightDestinations::Waypoint))return Fail(TEXT("Practice waypoint"));
        Next(EPart::Door);
        return;
    }
    auto* Car=R.Buggy.Get();
    auto* Box=R.Chest.Get();
    if(!Car || !Box)return Fail(TEXT("Lost the parked buggy or the chest"));
    const FVector Here=Hero->GetActorLocation(),Center=Car->GetActorLocation();
    const double Station=(Center-R.Parking)|R.Hill;
    const double Now=R.Time-R.At;
    if(R.Time>55. || Now>22.)return Fail(TEXT("Timeout"));
    if(Car->HP!=ANightBuggy::MaxHP || Hero->Health!=100)return Fail(TEXT("Impact damage"));
    auto Key=[&](FKey K,bool Down)
    {
        if(HeldKeys.Contains(K)==Down)return;
        FInputKeyEventArgs Value{};
        Value.Key=K;
        Value.Event=Down?IE_Pressed:IE_Released;
        Value.AmountDepressed=Down?1.f:0.f;
        InputKey(Value);
    };
    auto Use=[&](){Key(EKeys::E,true);Key(EKeys::E,false);};
    const auto Look=GetControlRotation().GetNormalized();
    auto Mouse=[&](double Yaw,double Pitch)
    {
        const double Error=FRotator::NormalizeAxis(Yaw-Look.Yaw);
        const double D=FMath::Min(1.,9.*Dt);
        auto Axis=[&](FKey K,double Amount)
        {
            FInputKeyEventArgs Value{};
            Value.Key=K;
            Value.Event=IE_Axis;
            Value.AmountDepressed=float(Amount/(Book->Sensitivity*.125));
            InputKey(Value);
        };
        Axis(EKeys::MouseX,FMath::Clamp(Error*D,-194.*Dt,194.*Dt));
        Axis(EKeys::MouseY,(Pitch-Look.Pitch)*D);
        return FMath::Abs(Error);
    };
    auto Aim=[&](FVector Point,double Pitch){return Mouse((Point-Here).Rotation().Yaw,Pitch);};
    bool Go=false,Sprint=false,Right=false,Left=false,Brake=false,Low=false;
    const double Face=R.Hill.Rotation().Yaw;
    // A single 24 Hz wheel input can put us on the other side of a pine
    // 125 m later. Aim just left of its trunk on the way back, then let
    // the mouse ease back to the fall line. Geometry and slide physics
    // are unchanged. The straight approach remains a collision control.
    double Down=Face+180.;
    if(R.Part>=EPart::View && !FParse::Param(Cmd,TEXT("NightPineImpact")))
    {
        const FVector Pine(-96515.781,78084.828,0.);
        const double Gap=(R.Start-Pine)|(FVector::UpVector^R.Hill);
        const double Ahead=(R.Start-Pine)|R.Hill;
        const double Lead=FMath::Clamp(204.-Gap,0.,250.);
        Down-=FMath::RadiansToDegrees(FMath::Atan2(Lead,FMath::Max(790.,Ahead)))*
            FMath::SmoothStep(-210.,650.,(Here-Pine)|R.Hill);
    }
    const double Grade=Hero->Travel()->CurrentFloor.HitResult.ImpactNormal|Hero->GetVelocity().GetSafeNormal2D();
    if(R.Part==EPart::Door)
    {
        const FVector Target=R.Lane[1];
        Go=Aim(Target,-11.)<20. && Now>3.;
        if(Go)
        {
            R.Point=1;
            Next(EPart::Chest);
        }
    }
    else if(R.Part==EPart::Chest)
    {
        if(Box->CanReach(*Hero))
        {
            Use();
            if(Box->Closed())return Fail(TEXT("Could not open the ground floor chest"));
            Next(EPart::Turn);
        }
        else
        {
            if(FVector::Dist2D(Here,R.Lane[R.Point])<64. && R.Point+1<R.Lane.Num())++R.Point;
            Go=Aim(R.Lane[R.Point],-16.)<45.;
        }
    }
    else if(R.Part==EPart::Turn)
    {
        if(Now<.65)Aim(Box->GetActorLocation(),-21.);
        else
        {
            const double Error=Aim(R.Lane[FMath::Max(0,R.Point-1)],-12.);
            if(Error<25.)
            {
                R.Point=FMath::Max(0,R.Point-1);
                Next(EPart::Out);
            }
        }
    }
    else if(R.Part==EPart::Out)
    {
        if(FVector::Dist2D(Here,R.Lane[R.Point])<58.)
        {
            if(R.Point>0)--R.Point;
            else Next(EPart::Board);
        }
        if(R.Part==EPart::Out)Go=Aim(R.Lane[R.Point],-10.)<55.;
    }
    else if(R.Part==EPart::Board)
    {
        Go=Aim(Center,-15.)<33.;
        if(ANightBuggy::Nearby(*Hero)==Car)
        {
            Go=false;
            Use();
            if(Hero->Ride!=Car)return Fail(TEXT("Boarding"));
            Next(EPart::Seat);
        }
    }
    else if(R.Part==EPart::Seat)
    {
        if(Now>.61)Next(EPart::Rise);
    }
    else if(R.Part==EPart::Rise)
    {
        const double Speed=Car->Speed();
        if(!Car->HasDriver() || (Now>1. && Speed<140.))return Fail(TEXT("Unexpected stop during ascent"));
        if(Station+Speed*Speed/(2.*1870.)>=R.BrakeAt)
        {
            Brake=true;
            Next(EPart::Brake);
        }
        else
        {
            Go=true;
            // Unwind the steering wheel early. Steering recentres at five units per second.
            const double Lead=Car->Turn()*FMath::Abs(Car->Turn())*(101.-34.*Speed/ANightBuggy::Limit)*.1;
            const double Move=FRotator::NormalizeAxis(Face-Car->GetActorRotation().Yaw-Lead);
            Right=Move>1.25;
            Left=Move<-1.25;
        }
    }
    else if(R.Part==EPart::Brake)
    {
        Brake=true;
        if(Now>.45 && FMath::Abs(Car->Speed())<1.f)
        {
            Brake=false;
            Use();
            if(Hero->Ride)return Fail(TEXT("Exit"));
            R.Peak=Here.Z;
            R.Start=Hero->GetActorLocation();
            Next(EPart::View);
        }
    }
    else if(R.Part==EPart::View)
    {
        if(Mouse(Down,-25.)<4. && Now>1.35)Next(EPart::Run);
    }
    else if(R.Part==EPart::Run)
    {
        Mouse(Down,-25.);
        Go=Sprint=true;
        if(FVector::Dist2D(R.Start,Here)>423. && Hero->GetVelocity().Size2D()>420.)
        {
            R.Begin=Here.Z;
            Low=true;
            Next(EPart::Slide);
        }
    }
    else if(R.Part==EPart::Slide)
    {
        Mouse(Down,-24.);
        Go=true;
        if(Hero->SlideProgress()>=0)R.Active=true;
        else if(R.Active)
        {
            if(R.Begin-Here.Z<3000.)return Fail(TEXT("Slide ended early"));
            Go=false;
            Next(EPart::Finish);
        }
        else if(Now>.38)return Fail(TEXT("Did not enter slide"));
    }
    else if(R.Part==EPart::Finish)
    {
        Mouse(Down,-12.);
        if(Now>1.8)
        {
            if(Box->Closed() || R.Peak-R.Parking.Z<3450. || Hero->Ride || !Write())return Fail(TEXT("Output or trip"));
            UE_LOG(LogTemp,Display,TEXT("Night snow run passed. %d frames, %.2f s, %.0f cm net climb, %.0f cm descent"),R.Frame,R.Time,Center.Z-R.Parking.Z,R.Begin-Here.Z);
            TestStep=-1;
            if(FParse::Param(Cmd,TEXT("DeterministicAudio")))
            {
                GetWorld()->GetSubsystem<UNightSound>()->FinishBounce();
                TestStep=2;
                R.Tail=1;
            }
            else FPlatformMisc::RequestExit(false);
            return;
        }
    }
    Key(EKeys::W,Go);
    Key(EKeys::LeftShift,Sprint);
    Key(EKeys::C,Low);
    Key(EKeys::D,Right);
    Key(EKeys::A,Left);
    Key(EKeys::SpaceBar,Brake);
    if(R.Time>=2.)
    {
        FVector Eye;
        FRotator Angles;
        GetPlayerViewPoint(Eye,Angles);
        R.Log.Appendf(TEXT("%d,%.6f,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.4f,%.3f,%d,%.3f,%.5f,%.3f,%d,%d,%d,%.3f,%.3f,%d,%.2f,%.2f,%.2f\n"),
            R.Frame,R.Time,int(R.Part),Here.X,Here.Y,Here.Z,Hero->GetVelocity().Size2D(),Center.X,Center.Y,Center.Z,Car->Speed(),
            Car->GetActorRotation().Yaw,Car->Turn(),Car->HP,Station,Grade,Hero->SlideProgress(),int(Hero->Travel()->IsFalling()),
            int(Hero->Ride!=nullptr),int(!Box->Closed()),Look.Yaw,Look.Pitch,int(Go)+2*Right+4*Left+8*Brake+16*Sprint+32*Low,Eye.X,Eye.Y,Eye.Z);
        if(FApp::CanEverRender() && !FParse::Param(Cmd,TEXT("NightNoFrames")) && R.Frame%R.Every==0)
            FScreenshotRequest::RequestScreenshot(R.Dir/FString::Printf(TEXT("f%06d.png"),R.Frame/R.Every),false,false);
        ++R.Frame;
    }
    R.Time+=Dt;
}

// End-to-end exercise of the public practice shortcuts. There are no test
// teleports or steering corrections. Both arrivals use the map and its keys.
void ANightPilot::TestPassRun()
{
    enum class ELeg { Open,Board,Seat,Drive,Brake,Exit,Map,Crest,Run,Slide,Finish };
    static ELeg Leg=ELeg::Open;
    static int Frame=0,Tail=0,Every=1;
    static double Clock=0.,At=0.,Rise=0.,TapAt=0.;
    static bool Sliding=false;
    static FString Dir,Log;
    if(Tail)
    {
        if(++Tail>120)FPlatformMisc::RequestExit(false);
        return;
    }
    auto Save=[&]()
    {
        return !Dir.IsEmpty() && FFileHelper::SaveStringToFile(Log,*(Dir/TEXT("pass.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    };
    auto Fail=[&](const TCHAR* ReasonText)
    {
        UE_LOG(LogTemp,Error,TEXT("Snowcap course failed on leg %d at %.3f. %s"),int(Leg),Clock,ReasonText);
        Save();
        TestStep=-1;
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    const TCHAR* Cmd=FCommandLine::Get();
    auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
    auto* State=StateOfPlay();
    if(!Mode || !State || !State->Practice || GetNetMode()!=NM_Standalone || !Book->Temporary ||
        !FParse::Param(Cmd,TEXT("NightSandbox")))return Fail(TEXT("Local practice sandbox required"));
    if(State->Phase==ENightPhase::Countdown || State->Elapsed()<.8f)return;
    auto* Hero=Fighter();
    if(!Hero || !Hero->Alive() || Book->Committed() || Book->Games || State->Field!=1 || Hero->Health!=100)
        return Fail(TEXT("Unexpected round or damage"));
    auto Key=[&](FKey K,bool Down)
    {
        if(HeldKeys.Contains(K)==Down)return;
        FInputKeyEventArgs E{};
        E.Key=K;
        E.Event=Down?IE_Pressed:IE_Released;
        E.AmountDepressed=Down?1.f:0.f;
        InputKey(E);
    };
    auto Tap=[&](FKey K){Key(K,true);Key(K,false);};
    auto Next=[&](ELeg Part)
    {
        Leg=Part;
        At=Clock;
        UE_LOG(LogTemp,Display,TEXT("Snowcap course leg %d at %.3f"),int(Leg),Clock);
    };
    const double Now=Clock-At;
    if(Clock>50. || Now>24.)return Fail(TEXT("Timeout"));
    if(Dir.IsEmpty())
    {
        FString Label;
        if(!FParse::Value(Cmd,TEXT("NightOut="),Label) || !UWardrobe::IsKey(Label))return Fail(TEXT("Output"));
        Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Shots")/Label);
        IFileManager::Get().MakeDirectory(*Dir,true);
        FParse::Value(Cmd,TEXT("NightSampleEvery="),Every);
        Every=FMath::Max(1,Every);
        Log=TEXT("frame,t,leg,x,y,z,pace,car_x,car_y,car_z,speed,heading,slide,flight,seated,mark,map,keys,eye_x,eye_y,eye_z\n");
        Tap(EKeys::M);
        if(!InputMap)return Fail(TEXT("Travel map"));
    }
    const auto& Start=NightDestinations::SnowFoot;
    const auto& Top=NightDestinations::SnowCrest;
    const auto Line=(Top-Start).GetSafeNormal();
    auto* Car=Mode->CourseCar.Get();
    const auto Here=Hero->GetActorLocation();
    if(Car && Car->HP!=ANightBuggy::MaxHP)return Fail(TEXT("Bumped the buggy"));
    bool Go=false,Brake=false,Low=false;
    switch(Leg)
    {
        case ELeg::Open:
            if(Now>=1.3)
            {
                Tap(EKeys::Nine);
                if(InputMap || !Mode->CourseCar.IsValid() || !HasMark)return Fail(TEXT("Drive up"));
                Next(ELeg::Board);
            }
            break;
        case ELeg::Board:
            if(Now>=1.55)
            {
                Tap(EKeys::E);
                if(!Car || Hero->Ride!=Car)return Fail(TEXT("Board"));
                Next(ELeg::Seat);
            }
            break;
        case ELeg::Seat:
            if(Now>.85)
            {
                if(TravelTip)return Fail(TEXT("Stale tip in car"));
                Next(ELeg::Drive);
            }
            break;
        case ELeg::Drive:
            if(!Car || !Hero->Ride)return Fail(TEXT("Lost car"));
            if(FMath::Abs((Car->GetActorLocation()-Start)|(FVector::UpVector^Line))>8.)return Fail(TEXT("Car drifted off the fall line"));
            if(((Car->GetActorLocation()-Start)|Line)>12855.){Brake=true;Next(ELeg::Brake);}
            else Go=true;
            break;
        case ELeg::Brake:
            Brake=true;
            if(!Car || !Hero->Ride)return Fail(TEXT("Lost driver"));
            if(Now>.45 && FMath::Abs(Car->Speed())<1.f)
            {
                Brake=false;
                Key(EKeys::SpaceBar,false);
                Rise=Car->GetActorLocation().Z-ANightIsland::Height(Start.X,Start.Y);
                if(Rise<4210. || FVector::Dist2D(Car->GetActorLocation(),Top)>550.)return Fail(TEXT("Finish outside crest"));
                Tap(EKeys::E);
                if(Hero->Ride)return Fail(TEXT("Exit"));
                Next(ELeg::Exit);
            }
            break;
        case ELeg::Exit:
            if(Now>1.){Tap(EKeys::M);if(!InputMap)return Fail(TEXT("Reopen"));Next(ELeg::Map);}
            break;
        case ELeg::Map:
            if(Now>=1.45)
            {
                Tap(EKeys::Zero);
                if(InputMap || Mode->CourseCar.IsValid() || !HasMark)return Fail(TEXT("Slide down"));
                Next(ELeg::Crest);
            }
            break;
        case ELeg::Crest:
            if(Now>=1.1)Next(ELeg::Run);
            break;
        case ELeg::Run:
            Go=true;
            if(FVector::Dist2D(Here,Top)>535. && Hero->GetVelocity().Size2D()>305.)
            {
                TapAt=Here.Z;
                Low=true;
                Next(ELeg::Slide);
            }
            break;
        case ELeg::Slide:
            Go=true;
            if(Hero->SlideProgress()>=0)Sliding=true;
            else if(Sliding)
            {
                if(TapAt-Here.Z<3920. || Now<10.)return Fail(TEXT("Slide ended on grade"));
                Go=false;
                Next(ELeg::Finish);
            }
            else if(Now>.38)return Fail(TEXT("Slide did not start"));
            break;
        case ELeg::Finish:
            if(Now>1.5)
            {
                if(!Save())return Fail(TEXT("Write"));
                UE_LOG(LogTemp,Display,TEXT("Snowcap course passed. %.1f cm climb, %.1f cm descent, %d frames"),Rise,TapAt-Here.Z,Frame);
                TestStep=-1;
                if(FParse::Param(Cmd,TEXT("DeterministicAudio")))
                {
                    GetWorld()->GetSubsystem<UNightSound>()->FinishBounce();
                    TestStep=2;
                    Tail=1;
                }
                else FPlatformMisc::RequestExit(false);
                return;
            }
            break;
    }
    Key(EKeys::W,Go);
    Key(EKeys::SpaceBar,Brake);
    Key(EKeys::C,Low);
    FVector Eye;
    FRotator Look;
    GetPlayerViewPoint(Eye,Look);
    Car=Mode->CourseCar.Get();
    const auto Location=Hero->GetActorLocation();
    const auto Center=Car?Car->GetActorLocation():FVector::ZeroVector;
    Log.Appendf(TEXT("%d,%.6f,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f\n"),
        Frame,Clock,int(Leg),Location.X,Location.Y,Location.Z,Hero->GetVelocity().Size2D(),Center.X,Center.Y,Center.Z,
        Car?Car->Speed():0.,Car?Car->GetActorRotation().Yaw:0.,Hero->SlideProgress(),int(Hero->Travel()->IsFalling()),
        int(Hero->Ride!=nullptr),int(HasMark),int(InputMap),int(Go)+2*Brake+4*Low,Eye.X,Eye.Y,Eye.Z);
    if(FApp::CanEverRender() && !FParse::Param(Cmd,TEXT("NightNoFrames")) && Frame%Every==0)
        FScreenshotRequest::RequestScreenshot(Dir/FString::Printf(TEXT("f%06d.png"),Frame/Every),false,false);
    ++Frame;
    Clock+=GetWorld()->GetDeltaSeconds();
}
#endif
