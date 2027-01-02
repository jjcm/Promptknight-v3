#include "NightPilot.h"

#if !UE_BUILD_SHIPPING

#include "NightStage.h"
#include "NightSound.h"
#include "NightBook.h"
#include "NightMode.h"
#include "NightFighter.h"
#include "NightBoom.h"
#include "NightProjection.h"
#include "NightChest.h"
#include "NightIsland.h"
#include "NightHouseRoute.h"
#include "NightAtlas.h"
#include "NightSupply.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Performer.h"
#include "UnrealClient.h"
#include "Misc/FileHelper.h"

// An ordinary server-side fighter, real collision, the reference workshop
// and the production chest actor. Only the camera and the inputs are scripted.
void ANightPilot::TestWorkshop(float Dt)
{
    using V=FVector;
    static TWeakObjectPtr<ANightFighter> DemoPlayer;
    static TWeakObjectPtr<ANightChest> Coffer;
    static int West=INDEX_NONE;
    static bool Struck=false,Followed=false,Unlatched=false;
    static float Elapsed=0;
    static int LastHP=0;
    static FString Dir,Record;
    const auto Cmd=FCommandLine::Get();
    const bool Treasure=FParse::Param(Cmd,TEXT("NightCoffer"));
    const bool Deck=FParse::Param(Cmd,TEXT("NightDeck"));
    static bool Third=false;
    float Slope=-65.f;
    FParse::Value(Cmd,TEXT("NightSlope="),Slope);
    const bool Mixing=FParse::Param(Cmd,TEXT("DeterministicAudio"));
    static int Tail=0;
    if(Tail>0)
    {
        if(++Tail>110)FPlatformMisc::RequestExit(false);
        return;
    }
    auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Host || !Host->Match || !Stage || !Stage->Camera)return;
    auto& State=*Host->Match;
    const auto& Datum=NightReach::Lots()[0];
    const FQuat Pose(V::UpVector,Datum.Yaw);
    auto To=[&](V P){return Datum.Origin+Pose.RotateVector(P);};
    auto Local=[&](V P){return Pose.UnrotateVector(P-Datum.Origin);};
    const bool Outward=Deck && FParse::Param(Cmd,TEXT("NightOutward"));
    const FRotator Face(0,FMath::RadiansToDegrees(Datum.Yaw)+(Outward?90.:-90.),0);
    auto Fail=[](const TCHAR* Why)
    {
        UE_LOG(LogTemp,Error,TEXT("Night workshop failed %s"),Why);
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    if(TestStep==0)
    {
        if(!FParse::Param(Cmd,TEXT("NightLoft")) || GetNetMode()!=NM_Standalone)return Fail(TEXT("room"));
        Stage->Show(false);
        if(auto* H=GetHUD())H->bShowHUD=false;
        State.Phase=ENightPhase::Battle;
        State.Match=TEXT("Loft");
        State.Seed=4259;
        State.BattleStart=State.Started=NightRules::Now(GetWorld());
        auto* Site=State.Prepare();
        if(!Site || !Site->Ready() || Site->Architecture.Rooms.Num()!=2)return Fail(TEXT("scenery"));
        auto& Plan=Site->Architecture;
        if(Deck && Treasure)return Fail(TEXT("choose a floor or a chest"));
        West=Deck?Plan.Rooms[1].Floor:Plan.Panels[Plan.Rooms[1].Floor].Supports[1];
        LastHP=Plan.Panels[West].Remaining;
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        FString Wear=TEXT("sol"),Folder=TEXT("loft");
        FParse::Value(Cmd,TEXT("NightSkin="),Wear);
        FParse::Value(Cmd,TEXT("NightOut="),Folder);
        if(!UWardrobe::IsKey(Wear) || !UWardrobe::IsKey(Folder))return Fail(TEXT("label"));
        Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Shots")/Folder);
        IFileManager::Get().MakeDirectory(*Dir,true);
        double Gap=132.;
        FParse::Value(Cmd,TEXT("NightGap="),Gap);
        auto* DemoFighter=GetWorld()->SpawnActor<ANightFighter>(To(Deck?V(302,67,408):Treasure?V(280,-100,92):V(0,Gap-432.,92)),
            Treasure?Pose.Rotator():Face,Spawn);
        if(!DemoFighter)return Fail(TEXT("fighter"));
        DemoFighter->Enter(TEXT("surveyor"),TEXT("Tester"),Wear,false,581);
        DemoFighter->Gliding=false;
        DemoFighter->GetCharacterMovement()->StopMovementImmediately();
        DemoFighter->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        if(Deck)DemoFighter->Pitch=Slope;
        DemoFighter->SelectTool(!Treasure);
        DemoPlayer=DemoFighter;
        if(Mixing && Book && Book->Temporary){Spectating=DemoFighter;Book->Music=0;}
        const int SpawnRoom=Deck?1:0;
        const auto& Socket=Plan.Rooms[SpawnRoom];
        Coffer=GetWorld()->SpawnActor<ANightChest>(Socket.Foot+V(0,0,1),Socket.Facing.Rotator(),Spawn);
        if(!Coffer.IsValid())return Fail(TEXT("chest"));
        Coffer->Socket=SpawnRoom;
        Coffer->Footing=Socket.Floor;
        Host->Chests.Add(Coffer.Get());
        Record=TEXT("frame,t,phase,hit_points,tip_x,tip_y,tip_z,wall_gap_cm,root_y,chest_open,travel_cm,face_gap_cm\n");
        if(Deck)Record=TEXT("frame,t,phase,hit_points,tip_x,tip_y,tip_z,deck_height,root_y,chest_open,travel_cm,face_gap_cm,foot_z,chest_z\n");
        ++TestStep;
    }
    if(!DemoPlayer.IsValid() || !Coffer.IsValid() || !State.Island)return Fail(TEXT("lifetime"));
    auto& Fighter=*DemoPlayer.Get();
    auto* Camera=Stage->Camera.Get();
    if(GetViewTarget()!=Camera)SetViewTarget(Camera);
    V Eye=Treasure?V(-8,-126,167):V(-337,-105,163);
    V Target=Treasure?V(269,-298,64):V(0,-337,118);
    float Lens=Treasure?60.f:56.f;
    if(FParse::Param(Cmd,TEXT("NightProfile"))){Eye=V(-397,-301,117);Target=V(0,-307,99);Lens=65.f;}
    if(FParse::Param(Cmd,TEXT("NightWindow")))
    {
        // Keep the case beyond the far shoulder and leave room above the
        // swing. A corner view shows the framed glass and the character.
        Eye=V(-412,-58,164);
        Target=V(-10,-348,97);
        Lens=60.5f;
    }
    if(Deck)
    {
        // The camera tracks the fall. Gravity moves both actors.
        const float Slide=FMath::SmoothStep(2.792f,3.501f,Elapsed);
        Eye=V(-194.-27.*Slide,28.-54.*Slide,518.-320.*Slide);
        Target=V(302.,-61.-8.*Slide,407.-316.*Slide);
        Lens=67.f+3.f*Slide;
        if(Outward)
        {
            Eye=V(-244.+24.*Slide,-98.+35.*Slide,528.-320.*Slide);
            Target=V(302.,-54.-18.*Slide,391.-309.*Slide);
            Lens=66.f+3.f*Slide;
        }
    }
    Camera->SetActorLocationAndRotation(To(Eye),(To(Target)-To(Eye)).Rotation());
    Camera->GetCameraComponent()->SetFieldOfView(Lens);
    Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias=-.58f;
    State.Island->PlantNear(To(Eye),Camera->GetActorForwardVector(),Dt);
    if(!Fighter.Body || !Fighter.Body->Rig || TestStep<38)
    {
        if(++TestStep>800)Fail(TEXT("costume"));
        return;
    }
    static int Frame=0;
    if(Treasure)
    {
        if(!Unlatched && Elapsed>=.9)
        {
            if(ANightChest::Nearby(Fighter)!=Coffer.Get() || !Coffer->Open(&Fighter))return Fail(TEXT("opening"));
            Unlatched=true;
        }
    }
    else if(!Struck && Elapsed>=.37f)
    {
        if(!Fighter.UsingTool() || Fighter.ToolTarget()!=West)return Fail(TEXT("target"));
        Fighter.Swing();
        Struck=true;
    }
    else if(!Followed && Elapsed>=1.32f)
    {
        Fighter.Swing();
        Followed=true;
    }
    else if(Deck && !Third && Elapsed>=2.27f)
    {
        if(Fighter.ToolTarget()!=West)return Fail(TEXT("loft target"));
        Fighter.Swing();
        Third=true;
    }
    const V Hammer=Local(Fighter.Body->Muzzle());
    const auto& Wall=State.Island->Architecture.Panels[West];
    const double Distance=Deck?Hammer.Z-316.:Hammer.Y+432.;
    const auto& FrameData=Fighter.Body->CurrentPose();
    const FVector3f ToolVector=FrameData.PropRotation.UnrotateVector(Deck?FVector3f::UpVector:FVector3f::ForwardVector);
    const double Radius=(20.8*FMath::Abs(ToolVector.X)+12.25*FMath::Sqrt(double(ToolVector.Y*ToolVector.Y+ToolVector.Z*ToolVector.Z)))*FrameData.PropScale;
    Record+=FString::Printf(TEXT("%d,%.5f,%.4f,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%.3f,%.3f\n"),
        Frame,Elapsed,Fighter.SwingPhase(),Wall.Remaining,Hammer.X,Hammer.Y,Hammer.Z,Distance,
        Local(Fighter.GetActorLocation()).Y,!Coffer->Closed(),FrameData.Mechanism.X,Distance-Radius);
    if(Deck)
    {
        Record.RemoveFromEnd(TEXT("\n"));
        Record+=FString::Printf(TEXT(",%.3f,%.3f\n"),Local(Fighter.AimOrigin()).Z-136.,Local(Coffer->FootPosition()).Z);
    }
    if(Wall.Remaining!=LastHP)
    {
        UE_LOG(LogTemp,Display,TEXT("Night workshop at %.3fs HP %d to %d tool center %.1f cm from panel"),
            Elapsed,LastHP,Wall.Remaining,Distance);
        LastHP=Wall.Remaining;
    }
    if(Elapsed>=(Deck?4.3f:Treasure?3.88f:2.7f))
    {
        FFileHelper::SaveStringToFile(Record,*(Dir/TEXT("impact.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if(Treasure?Coffer->Closed():Wall.Remaining>0)return Fail(TEXT("result"));
        if(Deck && (!Third || Local(Fighter.AimOrigin()).Z>178. || Local(Coffer->FootPosition()).Z>76.))
            return Fail(TEXT("landing"));
        UE_LOG(LogTemp,Display,TEXT("Night workshop passed %d frames"),Frame);
        if(Mixing){GetWorld()->GetSubsystem<UNightSound>()->FinishBounce();Tail=1;}
        else FPlatformMisc::RequestExit(false);
        return;
    }
    if(FApp::CanEverRender() && !FParse::Param(Cmd,TEXT("NightNoFrames")))
        FScreenshotRequest::RequestScreenshot(Dir/FString::Printf(TEXT("f%06d.png"),Frame),false,false);
    Elapsed+=Dt;
    ++Frame;
}

// Standalone replay using a real fighter, a real room and the shipped chase
// camera. Only the goal, loadout and seed are injected. The actor still has
// to physically reach the upper floor and satisfy the chest's interact test.
void ANightPilot::TestVisit(float Dt,int Walk)
{
    struct FVisit
    {
        FNightHouseRoute Guide;
        TWeakObjectPtr<ANightFighter> Hero;
        TWeakObjectPtr<ANightChest> Chest;
        FVector Heading=FVector::ZeroVector;
        int Room=INDEX_NONE,Frame=0,Tail=0,Every=1;
        double T=0.,Next=0.,Opened=-1.,StartZ=0.,High=0.;
        FString Dir,Records,Lenses,Framing;
        FNightProjection Coverage;
        bool Shortcut=false,Caught=false,OnDeck=false,Started=false;
        double Deck=0.;
        int Tour=-1;
        FVector Approach=FVector::ZeroVector;
    };
    static FVisit Run;
    static int Index=0;
    static TArray<FString> Trips;
    const auto Cmd=FCommandLine::Get();
    const bool Sound=FParse::Param(Cmd,TEXT("DeterministicAudio"));
    if(Run.Tail)
    {
        if(++Run.Tail>110)FPlatformMisc::RequestExit(false);
        return;
    }
    auto Fail=[](const TCHAR* What)
    {
        UE_LOG(LogTemp,Error,TEXT("Night visit failed. %s"),What);
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Host || !Host->Match || (FApp::CanEverRender() && (!Stage || !Stage->Camera)))return;
    auto& State=*Host->Match;
    if(TestStep==0)
    {
        if(GetNetMode()!=NM_Standalone || FParse::Param(Cmd,TEXT("NightLoft")))return Fail(TEXT("mode"));
        FString Batch,Guest;
        if(!Index && FParse::Value(Cmd,TEXT("NightItinerary="),Batch))
        {
            if(Sound || FApp::CanEverRender())return Fail(TEXT("itineraries use nullrhi"));
            Batch.ParseIntoArray(Trips,TEXT("+"),true);
        }
        if(!Trips.IsEmpty())
        {
            FString Id;
            if(!Trips[Index].Split(TEXT("."),&Id,&Guest) || !Id.IsNumeric() || !UWardrobe::IsKey(Guest))
                return Fail(TEXT("invalid itinerary"));
            Walk=FCString::Atoi(*Id);
        }
        if(Stage)Stage->Show(false);
        if(auto* H=GetHUD())H->bShowHUD=false;
        State.Phase=ENightPhase::Battle;
        State.Match=TEXT("Excursion");
        State.Seed=4259;
        State.BattleStart=State.Started=NightRules::Now(GetWorld());
        auto* Site=State.Prepare(true);
        if(!Site || !Site->Ready())return Fail(TEXT("scenery"));
        const auto& A=Site->Architecture;
        if(!A.Walks.IsValidIndex(Walk) || A.Walks[Walk].Num()<2)return Fail(TEXT("walk"));
        const auto& Path=A.Walks[Walk];
        double Best=126.;
        for(int J=0;J<A.Rooms.Num();++J)
        {
            const auto& S=A.Rooms[J];
            const double Range=FVector::Distance(S.Foot+S.Facing.GetAxisX()*136.,Path.Last());
            if(Range<Best){Best=Range;Run.Room=J;}
        }
        if(Run.Room==INDEX_NONE)return Fail(TEXT("unserved room"));
        const auto& Socket=A.Rooms[Run.Room];
        FVector Start=Path[0];
        FRotator Yaw=(Path[1]-Start).Rotation();
        FString Plan;
        if(FParse::Value(Cmd,TEXT("NightRunUp="),Plan))
        {
            if(!UWardrobe::IsKey(Plan))return Fail(TEXT("plan name"));
            TArray<FString> Lines,Fields;
            const FString File=FPaths::ProjectSavedDir()/TEXT("Approaches")/(Plan+TEXT(".csv"));
            if(!FFileHelper::LoadFileToStringArray(Lines,*File) || !Lines.IsValidIndex(Index) ||
               Lines[Index].ParseIntoArray(Fields,TEXT(","))!=6 || FCString::Atoi(*Fields[0])!=Walk)
                return Fail(TEXT("run-up does not match walk"));
            Start=FVector(FCString::Atod(*Fields[1]),FCString::Atod(*Fields[2]),FCString::Atod(*Fields[3]));
            Yaw=FRotator(0.,FCString::Atod(*Fields[4]),0.);
            Run.Deck=FCString::Atod(*Fields[5]);
            Run.Approach=Yaw.Vector();
            Run.Tour=Walk;
            Run.Shortcut=true;
        }
        Yaw.Pitch=0.;
        Run.StartZ=Run.High=Start.Z;
        FString Skin=TEXT("sol"),Folder=TEXT("walk");
        FParse::Value(Cmd,TEXT("NightSkin="),Skin);
        FParse::Value(Cmd,TEXT("NightOut="),Folder);
        FParse::Value(Cmd,TEXT("NightSampleEvery="),Run.Every);
        Run.Every=FMath::Max(1,Run.Every);
        if(!UWardrobe::IsKey(Skin) || !UWardrobe::IsKey(Folder))return Fail(TEXT("label"));
        if(!Trips.IsEmpty())
        {
            Skin=Guest;
            Folder+=FString::Printf(TEXT("_%d_%s"),Walk,*Skin);
        }
        Run.Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Shots")/Folder);
        IFileManager::Get().MakeDirectory(*Run.Dir,true);
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Run.Hero=GetWorld()->SpawnActor<ANightFighter>(Start+FVector(0,0,92),Yaw,Spawn);
        if(!Run.Hero.IsValid())return Fail(TEXT("spawn"));
        auto& Hero=*Run.Hero.Get();
        Hero.Enter(TEXT("climber"),TEXT("Scout"),Skin,false,237);
        Hero.Gliding=false;
        Hero.GetCharacterMovement()->StopMovementImmediately();
        Hero.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        if(FParse::Param(Cmd,TEXT("NightVisitArmed")))
        {
            Hero.Gun=NightRules::Shotgun;
            Hero.Gear[Hero.Gun].Equipped=true;
            Hero.Gear[Hero.Gun].Loaded=6;
            Hero.Mallet=false;
        }
        else Hero.SelectTool(true);
        Hero.Pitch=Run.Shortcut?18.f:-8.f;
        if(Sound && Book && Book->Temporary)Book->Music=0;
        Spectating=&Hero;
        Run.Chest=GetWorld()->SpawnActor<ANightChest>(Socket.Foot+FVector(0,0,1),Socket.Facing.Rotator(),Spawn);
        if(!Run.Chest.IsValid())return Fail(TEXT("chest"));
        Run.Chest->Socket=Run.Room;
        Run.Chest->Footing=Socket.Floor;
        Host->Chests.Add(Run.Chest.Get());
        Run.Records=TEXT("frame,seconds,x,y,z,end_cm,yaw,pitch,speed,ascending,open,eye_x,eye_y,eye_z,hidden\n");
        UE_LOG(LogTemp,Display,TEXT("Night visit walk %d to room %d. %.1f cm up, %d waypoints"),Walk,Run.Room,Socket.Foot.Z-Start.Z,Path.Num());
        ++TestStep;
    }
    if(!Run.Hero.IsValid() || !Run.Chest.IsValid() || !State.Island)return Fail(TEXT("lifetime"));
    auto& Hero=*Run.Hero.Get();
    if(GetViewTarget()!=&Hero)SetViewTarget(&Hero);
    auto* Mover=Hero.GetCharacterMovement();
    const FVector Feet=Mover->GetActorFeetLocation();
    State.Island->PlantNear(Feet,Hero.GetActorForwardVector(),Dt);
    if((FApp::CanEverRender() && (!Hero.Body || !Hero.Body->Rig)) || TestStep<46)
    {
        if(++TestStep>800)Fail(TEXT("wardrobe"));
        return;
    }
    if(Run.Shortcut && !Run.OnDeck)
    {
        auto* Move=Hero.Travel();
        const bool Pulling=Hero.PullProgress()>=0;
        if(Pulling)Run.Caught=true;
        if(Run.Caught && !Pulling && Move->IsMovingOnGround())
        {
            if(FMath::Abs(Feet.Z-Run.Deck)>16.)return Fail(TEXT("missed the intended balcony"));
            Run.OnDeck=true;
            Move->Reach=false;
            Run.Heading=FVector::ZeroVector;
            UE_LOG(LogTemp,Display,TEXT("Night run-up %d to balcony %.1f at %.3f s"),Run.Tour,Feet.Z-Run.StartZ,Run.T);
        }
        else
        {
            if(Run.T>4.5)return Fail(TEXT("no balcony"));
            Move->Reach=!Run.Caught;
            Run.Heading=Run.Approach;
        }
    }
    const bool RunUp=Run.Shortcut && !Run.OnDeck;
    if(!RunUp && !Run.Started)
    {
        if(!Run.Guide.Pick(*State.Island,Feet,Run.Room))return Fail(TEXT("no route"));
        Run.Started=true;
    }
    if(Run.OnDeck && Feet.Z<Run.Deck-58.)return Fail(TEXT("lost the balcony"));
    if(!RunUp && Run.T>=Run.Next && Run.Opened<0.)
    {
        Run.Next=Run.T+.085;
        if(!Run.Guide.Step(*State.Island,Feet,Run.Heading))
        {
            if(!Run.Guide.Arrived())return Fail(TEXT("unreachable"));
            Run.Heading=FVector::ZeroVector;
            Run.Opened=Run.T;
        }
    }
    const FVector ToChest=Run.Chest->GetActorLocation()-Feet;
    if(Run.Opened>=0. && Run.T>Run.Opened+.46 && Run.Chest->Closed())
    {
        if(ANightChest::Nearby(Hero)!=Run.Chest.Get() || !Run.Chest->Open(&Hero))return Fail(TEXT("interaction"));
        UE_LOG(LogTemp,Display,TEXT("Night visit opened room %d at %.3f s, %.1f cm away"),Run.Room,Run.T,ToChest.Size());
    }
    const FVector Aim=Run.Opened>=0.?ToChest:Run.Heading;
    FRotator Heading=Hero.GetActorRotation();
    if(!Aim.IsNearlyZero())
    {
        const double Turn=FMath::FindDeltaAngleDegrees(Heading.Yaw,Aim.Rotation().Yaw);
        Heading.Yaw+=FMath::Clamp(Turn*(1.-exp(-9.8*Dt)),-229.*Dt,229.*Dt);
    }
    Hero.SetActorRotation(Heading);
    const double CameraPitch=RunUp?(Run.Caught?-12.:18.):Run.Opened>=0.?-18.:Mover->Velocity.Z>55.?-1.:-8.;
    Hero.Pitch=FMath::FInterpTo(Hero.Pitch,float(CameraPitch),Dt,5.f);
    if(!Run.Heading.IsNearlyZero())Hero.AddMovementInput(Run.Heading,RunUp?1.f:Run.Guide.Speed(),true);
    Run.High=FMath::Max(Run.High,Feet.Z);
    const auto Look=Hero.Sight();
    const FVector Eye=Hero.CameraPoint(Look,0.f);
    if(FParse::Param(Cmd,TEXT("NightLenses")))
    {
        if(!Run.Frame)Run.Lenses=TEXT("frame,lens,x,y,z,hidden,microseconds,tool_side,tool_rise,tool_depth,head_side,head_rise,head_depth\n");
        const auto Plan=FNightView::Plan(Hero.Body->Rig.Get(),Look.Pitch,0.f,0.f);
        // Slot 2 always measures the shipping camera. Keep earlier profiles as controls.
        const bool Inspect=FParse::Param(Cmd,TEXT("NightFrameAudit"));
        if(Inspect)
        {
            if(!Run.Frame)Run.Framing=TEXT("frame,lens,guard,climbing,inside,total,head,heads,trunk,trunks,near\n");
            Run.Coverage.Measure(*Hero.Body,Look);
        }
        const NightBoom::FLimits Variants[]={
            {40,128,49,14,0,667,1.30,119,295,0,false},
            {39,120,39,17,214,667,.92,119,295,108,false}, {},
            {39,120,39,17,214,667,1.30,119,295,0,false},
            {39,120,39,17,233,667,1.43,119,295,0,true,119.,1.43,0.}};
        double Span=0.;
        const FVector Bell=Hero.Body->Muzzle();
        const FVector Head=Hero.Body->GetComponentTransform().TransformPosition(Hero.Body->Study(1,Span));
        for(int Id=0;Id<UE_ARRAY_COUNT(Variants);++Id)
        {
            if(!Inspect && Id>3)continue;
            const double Start=FPlatformTime::Seconds();
            const FVector P=NightBoom::Position(Hero,Look,Plan,Variants[Id]);
            const double Cost=(FPlatformTime::Seconds()-Start)*1.e6;
            const FVector Tool=Look.UnrotateVector(Bell-P),Crown=Look.UnrotateVector(Head-P);
            const bool Hidden=Hero.HidesWearer(P,Look);
            if(Inspect)Run.Coverage.Append(Run.Framing,Run.Frame,Id,P,Hidden,Hero.PullProgress()>=0.);
            Run.Lenses+=FString::Printf(TEXT("%d,%d,%.2f,%.2f,%.2f,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n"),Run.Frame,Id,
                P.X,P.Y,P.Z,int(Hidden),Cost,Tool.Y,Tool.Z,Tool.X,Crown.Y,Crown.Z,Crown.X);
        }
    }
    Run.Records+=FString::Printf(TEXT("%d,%.5f,%.2f,%.2f,%.2f,%.3f,%.2f,%.2f,%.2f,%d,%d,%.2f,%.2f,%.2f,%d\n"),
        Run.Frame,Run.T,Feet.X,Feet.Y,Feet.Z,ToChest.Size(),Look.Yaw,Look.Pitch,Mover->Velocity.Size2D(),
        int(Mover->Velocity.Z>55),int(!Run.Chest->Closed()),Eye.X,Eye.Y,Eye.Z,int(Hero.HidesWearer(Eye,Look)));
    const bool Done=Run.Opened>=0. && Run.T>=Run.Opened+2.35;
    if(Done || Run.T>43.)
    {
        if(!Run.Framing.IsEmpty())FFileHelper::SaveStringToFile(Run.Framing,*(Run.Dir/TEXT("frame.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if(!Run.Lenses.IsEmpty())FFileHelper::SaveStringToFile(Run.Lenses,*(Run.Dir/TEXT("lens.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        FFileHelper::SaveStringToFile(Run.Records,*(Run.Dir/TEXT("walk.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if(!Done || Run.Chest->Closed())return Fail(TEXT("timeout"));
        UE_LOG(LogTemp,Display,TEXT("Night visit passed. %d frames, %.1f cm climb, %.2fs to chest"),Run.Frame,Run.High-Run.StartZ,Run.Opened);
        if(Index+1<Trips.Num())
        {
            Host->Chests.Remove(Run.Chest.Get());
            Run.Chest->Destroy();
            Hero.Destroy();
            Run=FVisit{};
            TestStep=0;
            ++Index;
            return;
        }
        if(Sound){GetWorld()->GetSubsystem<UNightSound>()->FinishBounce();Run.Tail=1;}
        else FPlatformMisc::RequestExit(false);
        return;
    }
    if(FApp::CanEverRender() && !FParse::Param(Cmd,TEXT("NightNoFrames")) && Run.Frame%Run.Every==0)
        FScreenshotRequest::RequestScreenshot(Run.Dir/FString::Printf(TEXT("f%06d.png"),Run.Frame/Run.Every),false,false);
    ++Run.Frame;
    Run.T+=Dt;
}

#endif
