#include "NightPilot.h"
#include "NightFrames.h"

#if !UE_BUILD_SHIPPING
#include "NightStage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "NightBook.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightMountainLines.h"
#include "NightIsland.h"
#include "NightAtlas.h"
#include "NightSound.h"
#include "NightBuggy.h"
#include "NightRoofReview.h"
#include "NightSupply.h"
#include "NightProjection.h"
#include "Performer.h"
#include "GameFramework/HUD.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

// Replay a line from the island survey through character movement, collision,
// environment streaming and the spectator's actual camera and audio listener.
void ANightPilot::TestCrossing(float Dt,const FString& Course)
{
    struct FLane
    {
        FString Key;
        FVector Start,Forward;
        double Distance;
        FString ActorKey;
        float DrivePitch=-12.f;
    };
    struct FTrip
    {
        TArray<FLane> Legs;
        TWeakObjectPtr<ANightBuggy> Vehicle;
        TWeakObjectPtr<ACameraActor> Chase;
        TWeakObjectPtr<ANightSupply> Shield;
        double Pause=-1.;
        bool Crouched=false;
        TWeakObjectPtr<ANightFighter> Hero;
        int Which=0,Frame=0,Tail=0,Obstacle=INDEX_NONE,Previous=0;
        double T=0.,Moved=0.,LastAdvance=0.;
        FString Folder,Records,Skin,Sight;
        TUniquePtr<FNightProjection> Coverage;
        TUniquePtr<FNightRoofReview> Roof;
    };
    static FTrip Trip;
    const auto Cmd=FCommandLine::Get();
    const bool Rendering=FApp::CanEverRender();
    const bool Streaming=FParse::Param(Cmd,TEXT("NightPipe"));
    const bool Sled=FParse::Param(Cmd,TEXT("NightSled"));
    const bool Drive=FParse::Param(Cmd,TEXT("NightAscent"));
    const bool Trail=Drive && FParse::Param(Cmd,TEXT("NightTires"));
    const bool Vault=FParse::Param(Cmd,TEXT("NightVault"));
    const bool Hold=Vault && FParse::Param(Cmd,TEXT("NightRailHold"));
    const bool Fell=FParse::Param(Cmd,TEXT("NightFell"));
    const bool Sound=FParse::Param(Cmd,TEXT("DeterministicAudio"));
    auto Fail=[](const TCHAR* What)
    {
        UE_LOG(LogTemp,Error,TEXT("Night crossing failed. %s"),What);
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    if(Trip.Tail)
    {
        if(++Trip.Tail>110)FPlatformMisc::RequestExit(false);
        return;
    }
    auto* Server=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Server || !Server->Match || (Rendering && (!Stage || !Stage->Camera)))return;
    auto& State=*Server->Match;
    if(Trip.Legs.IsEmpty())
    {
        if(GetNetMode()!=NM_Standalone || FParse::Param(Cmd,TEXT("NightLoft")))return Fail(TEXT("mode"));
        FString Key;
        if(!FParse::Value(Cmd,TEXT("NightOut="),Key) || !UWardrobe::IsKey(Key))return Fail(TEXT("output key"));
        if(!FParse::Value(Cmd,TEXT("NightSkin="),Trip.Skin) || !UWardrobe::IsKey(Trip.Skin))return Fail(TEXT("skin"));
        Trip.Folder=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Shots")/Key);
        IFileManager::Get().MakeDirectory(*Trip.Folder,true);
        if(Stage)Stage->Show(false);
        const bool Show=FParse::Param(Cmd,TEXT("ShowHud"));
        if(auto* H=GetHUD())H->bShowHUD=Show;
        if(Show)Screen=ENightScreen::Field;
        State.Phase=ENightPhase::Battle;
        State.Match=TEXT("Traverse");
        State.Seed=4259;
        State.BattleStart=State.Started=NightRules::Now(GetWorld());
        auto* Site=State.Prepare(true);
        if(!Site || !Site->Ready())return Fail(TEXT("scenery"));
        if(FParse::Param(Cmd,TEXT("NightLifts")))NightLines::Place(*Server);
        if(Sound && Book && Book->Temporary)Book->Music=0;
        TArray<FString> Lines;
        FString Plan=TEXT("travel");
        FParse::Value(Cmd,TEXT("NightTravelPlan="),Plan);
        if(!UWardrobe::IsKey(Plan) ||
           !FFileHelper::LoadFileToStringArray(Lines,*(FPaths::ProjectSavedDir()/TEXT("Views")/(Plan+TEXT(".csv")))))
            return Fail(TEXT("routes"));
        for(const FString& Line:Lines)
        {
            TArray<FString> Inputs;
            Line.ParseIntoArray(Inputs,TEXT(","));
            if((Inputs.Num()!=5 && Inputs.Num()!=6 && !(Drive && Inputs.Num()==7)) || !UWardrobe::IsKey(Inputs[0]))return Fail(TEXT("route format"));
            const FString ActorKey=Inputs.Num()>=6?Inputs[5]:Trip.Skin;
            if(!UWardrobe::IsKey(ActorKey))return Fail(TEXT("route actor"));
            if(Course!=TEXT("all") && Course!=Inputs[0])continue;
            if(Rendering && ActorKey!=Trip.Skin)return Fail(TEXT("route actor mismatch"));
            const double X=FCString::Atod(*Inputs[1]),Y=FCString::Atod(*Inputs[2]);
            const double Yaw=FCString::Atod(*Inputs[3]),D=FCString::Atod(*Inputs[4]);
            if(!(FMath::Abs(X)<NightReach::Half && FMath::Abs(Y)<NightReach::Half &&
                 FMath::Abs(Yaw)<=360 && D>=1000 && D<=60000))return Fail(TEXT("route bounds"));
            float Pitch=-12.f;
            if(Inputs.Num()==7 && (!LexTryParseString(Pitch,*Inputs[6]) || !FMath::IsFinite(Pitch) ||
               Pitch< -49.f || Pitch>16.f))return Fail(TEXT("drive pitch"));
            Trip.Legs.Add(FLane{Inputs[0],FVector(X,Y,ANightIsland::Height(X,Y)),FRotator(0,Yaw,0).Vector(),D,ActorKey,Pitch});
        }
        const bool MeasureOnly=FParse::Param(Cmd,TEXT("NightEaves")) && FParse::Param(Cmd,TEXT("NightNoFrames"));
        if(Trip.Legs.IsEmpty() || (((Rendering && !MeasureOnly) || Sound) && Trip.Legs.Num()!=1))return Fail(TEXT("select one course"));
        if(Streaming)
        {
            if(!Rendering || !Sound || !Book || !Book->Temporary || !FParse::Param(Cmd,TEXT("RenderOffscreen")))
                return Fail(TEXT("offscreen sandbox required"));
            const FString Output=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Plates")/Key);
            if(!NightFrames::Start(Output))return Fail(TEXT("frame pipe"));
        }
    }
    const auto& Lane=Trip.Legs[Trip.Which];
    if(!TestStep)
    {
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto Foot=Lane.Start;
        if(Drive)
        {
            Trip.Vehicle=GetWorld()->SpawnActor<ANightBuggy>(Lane.Start+FVector(0,0,2),Lane.Forward.Rotation(),Spawn);
            if(!Trip.Vehicle.IsValid())return Fail(TEXT("car"));
            int Seats=1;
            FParse::Value(Cmd,TEXT("NightSeats="),Seats);
            if(Seats!=1 && Seats!=2 && Seats!=4)return Fail(TEXT("capacity"));
            Trip.Vehicle->SetLayout(Seats);
            Trip.Vehicle->Livery=4;
            if(FParse::Param(Cmd,TEXT("NightEaves")))
            {
                Trip.Roof=MakeUnique<FNightRoofReview>();
                if(!Trip.Roof->Begin(State.Island->Architecture,Lane.Start,Lane.Start+Lane.Forward*Lane.Distance))
                    return Fail(TEXT("eaves geometry"));
            }
            Foot=Lane.Start-(FVector::UpVector^Lane.Forward)*(Seats==1?192.:225.);
            Foot.Z=ANightIsland::Height(Foot.X,Foot.Y);
        }
        Trip.Crouched=false;
        Trip.Hero=GetWorld()->SpawnActor<ANightFighter>(Foot+FVector(0,0,92),Lane.Forward.Rotation(),Spawn);
        if(!Trip.Hero.IsValid())return Fail(TEXT("spawn"));
        auto& Hero=*Trip.Hero.Get();
        Hero.Enter(TEXT("rambler"),TEXT("Scout"),Lane.ActorKey,false,237);
        Hero.Gliding=false;
        Hero.GetCharacterMovement()->StopMovementImmediately();
        Hero.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Hero.SelectTool(true);
        Trip.Pause=-1.;
        if(Vault)
        {
            if(!FParse::Param(Cmd,TEXT("NightMalletView")))
            {
                Hero.EquipRangePistol();
                int Slot=NightRules::Pistol;
                if(FParse::Value(Cmd,TEXT("NightVaultGun="),Slot))
                {
                    if(Slot<NightRules::Pistol || Slot>NightRules::Sniper)return Fail(TEXT("weapon"));
                    int Model=0;
                    FParse::Value(Cmd,TEXT("NightRailModel="),Model);
                    if(Model<0 || Model>=NightRules::Variants)return Fail(TEXT("weapon model"));
                    Hero.Gun=Slot;
                    Hero.Gear[Slot].Equipped=true;
                    Hero.Gear[Slot].Variant=Model;
                    int Tier=0;
                    FParse::Value(Cmd,TEXT("NightRailTier="),Tier);
                    if(Tier<0 || Tier>4)return Fail(TEXT("weapon tier"));
                    Hero.Gear[Slot].Tier=Tier;
                    const auto Weapon=Hero.WeaponStats();
                    Hero.Gear[Slot].Loaded=Weapon.Magazine;
                    UE_LOG(LogTemp,Display,TEXT("Night rail weapon %s, lens %.2f"),Weapon.Name,Weapon.Lens);
                }
            }
            const FVector Ground=Foot+Lane.Forward*362.;
            Trip.Shield=Server->TestParcel(ANightIsland::At(Ground.X,Ground.Y),NightRules::Armor);
            if(!Trip.Shield.IsValid())return Fail(TEXT("shield"));
        }
        Hero.Pitch=Drive?Lane.DrivePitch:Sled?-21.f:-11.f;
        if(!Drive && !Sled && !Vault && FParse::Value(Cmd,TEXT("NightHikePitch="),Hero.Pitch))
            Hero.Pitch=FMath::Clamp(Hero.Pitch,-65.f,65.f);
        if(Sled)FParse::Value(Cmd,TEXT("NightSlidePitch="),Hero.Pitch);
        if(Drive)FParse::Value(Cmd,TEXT("NightDrivePitch="),Hero.Pitch);
        Spectating=&Hero;
        Trip.Frame=0;
        Trip.T=Trip.Moved=Trip.LastAdvance=0.;
        Trip.Obstacle=INDEX_NONE;
        Trip.Previous=0;
        if(FParse::Param(Cmd,TEXT("NightFrameAudit")))
        {
            Trip.Coverage=MakeUnique<FNightProjection>();
            Trip.Sight=TEXT("frame,lens,guard,climbing,inside,total,head,heads,trunk,trunks,near\n");
            IFileManager::Get().MakeDirectory(*(Trip.Folder/TEXT("Sight")),true);
        }
        Trip.Records=TEXT("frame,seconds,x,y,z,station,cross,speed,fall,hidden,eye_x,eye_y,eye_z,tea,snow,koi,maple,dunes,wind,salt,moon,trail,panel,hp,swings");
        if(Drive || Sled)Trip.Records+=TEXT(",slide,grade,motor,integrity");
        if(Drive)Trip.Records+=TEXT(",angle,yaw,bank,pitch,heading,fov");
        if(Trail)Trip.Records+=TEXT(",airborne,clearance,traction,vz,slip");
        if(Sled && FParse::Param(Cmd,TEXT("NightSlopeAudit")))Trip.Records+=TEXT(",pitch");
        if(Vault)Trip.Records+=TEXT(",shieldGap,pull,pitch");
        if(Trip.Coverage)Trip.Records+=TEXT(",zoom,optic,aligned");
        Trip.Records+=TEXT("\n");
        ++TestStep;
    }
    if(!Trip.Hero.IsValid() || !State.Island)return Fail(TEXT("lifetime"));
    auto& Hero=*Trip.Hero.Get();
    if(GetViewTarget()!=&Hero)SetViewTarget(&Hero);
    const auto* Move=Hero.GetCharacterMovement();
    if(Drive && !Trip.Vehicle.IsValid())return Fail(TEXT("no motor"));
    const FVector Feet=Drive?Trip.Vehicle->GetActorLocation():Move->GetActorFeetLocation();
    State.Island->PlantNear(Feet,Lane.Forward,Dt);
    if((Rendering && (!Hero.Body || !Hero.Body->Rig)) || TestStep<46)
    {
        if(++TestStep>800)Fail(TEXT("wardrobe"));
        return;
    }
    const double Station=FVector::DotProduct(Feet-Lane.Start,Lane.Forward);
    const double Across=FVector::CrossProduct(Lane.Forward,Feet-Lane.Start).Z;
    const bool Tap=Sled && Station>=548. && !Trip.Crouched;
    Trip.Crouched|=Tap;
    Hero.SetControls(false,!Drive && !(Sled && Trip.Crouched) && !FParse::Param(Cmd,TEXT("NightJog")),false,Tap);
    if(Drive && Trip.T>=.336)
    {
        if(!Trip.Vehicle->HasDriver() && !Trip.Vehicle->Board(Hero))return Fail(TEXT("enter"));
        float Cruise=0.f;
        FParse::Value(Cmd,TEXT("NightCruise="),Cruise);
        // Limit speed only by releasing the accelerator. The real motor
        // still calculates road grip, momentum and damage on contact.
        if(Station>=Lane.Distance && Trip.Pause<0.)Trip.Pause=Trip.T;
        Trip.Vehicle->SetPedals(Trip.Pause>=0.?ANightBuggy::Brake:
            (Cruise>0.f && Trip.Vehicle->Speed()>=Cruise?0:ANightBuggy::Gas));
    }
    bool Rest=false;
    if(Hold)
    {
        // Stop short of the panel and repeat the same aim input with
        // the stick at rest. Leave the normal rail traversal unchanged.
        Rest=Station>=216.;
        if(Rest)Trip.LastAdvance=Trip.T;
        Hero.Pitch=-3.f;
        FParse::Value(Cmd,TEXT("NightRailPitch="),Hero.Pitch);
        Hero.IsAiming=(Trip.Frame>=46 && Trip.Frame<93) || (Trip.Frame>=128 && Trip.Frame<157);
    }
    else if(Vault)
    {
        if(Station>=320. && Trip.Pause<0.)Trip.Pause=Trip.T;
        const double Dwell=Trip.Pause>=0.?Trip.T-Trip.Pause:0.;
        Rest=Trip.Pause>=0. && Dwell<1.04;
        if(Rest)Trip.LastAdvance=Trip.T;
        const double Lower=FMath::SmoothStep(75.,354.,Station)*(1.-FMath::SmoothStep(.38,1.1,Dwell));
        Hero.Pitch=-10.-57.*Lower;
        if(FParse::Param(Cmd,TEXT("NightAimOver")))Hero.IsAiming=Station>120. && Station<1130.;
        Hero.Travel()->Reach=Station>=625.;
    }
    if(Sled)Hero.Pitch=Hero.FollowSlide(Hero.Sight(),Dt,FParse::Param(Cmd,TEXT("NightManualSlide")));
    auto Look=Hero.Sight();
    FVector Eye;
    double MotorFov=0.;
    if(Drive)
    {
        // Use the driver's real follow camera. The on-foot shoulder
        // sweep can start inside the occupied car and report a false cut.
        FMinimalViewInfo View;
        Trip.Vehicle->DriveView(Look,View);
        if(Trip.Roof)Trip.Roof->Measure(*Trip.Vehicle,State.Island->Architecture,Trip.Frame,Trip.T,Station,Lane.Forward.Rotation().Yaw);
        Eye=View.Location;
        Look=View.Rotation;
        MotorFov=View.FOV;
    }
    else
    {
        Eye=Hero.CameraPoint(Look,Hero.LocalZoom);
        if(Hero.LocalZoom>0.)MotorFov=NightHandling::AimFov(83.f,Hero.WeaponStats().Lens,NightHandling::LensTime(Hero.LocalZoom,Hero.HasGlass()));
    }
    // Match UpdateHiddenComponents. Its aiming guard reads sight input.
    // The projected driver uses the camera rotation after collision.
    if(Hold && Trip.Frame==72 && FParse::Param(Cmd,TEXT("NightBoreShot")))
    {
        if(!Hero.ReadyToFire())return Fail(TEXT("rail shot unavailable"));
        Hero.Trigger(true);
        Hero.Trigger(false);
    }
    const bool Hidden=Hero.HidesWearer(Eye,Drive?Hero.Sight():Look);
    if(Hidden && Sled && FParse::Param(Cmd,TEXT("NightSightMargin")))
    {
        const FVector Up=FRotationMatrix(Look).GetUnitAxis(EAxis::Z);
        int Margin=0;
        while(Margin<120 && Hero.HidesWearer(Eye+Up*Margin,Look))Margin+=2;
        UE_LOG(LogTemp,Display,TEXT("Night sight margin %s frame %d up %d cm"),*Lane.Key,Trip.Frame,Margin);
    }
    if(Trip.Coverage)
    {
        if(Hero.ThroughGlass())
        {
            const auto Line=Hero.ShotLine(Look);
            const double Gap=((Line.Start-Eye)^Look.Vector()).Size();
            if(!Hidden || Gap>.1 || (Look.Vector()|Line.Axis)<.99999999 ||
               (!Line.Blocked && ((Line.Start-Eye)|Line.Axis)<1.))
                return Fail(TEXT("optical line"));
        }
        if(!Hero.Body || !Hero.Body->Rig || Hero.Body->Skeleton().IsEmpty())return Fail(TEXT("camera subject"));
        Trip.Coverage->Measure(*Hero.Body,Look);
        // Coverage projects only the wearer's mesh, never the scene.
        const double BodyFov=Drive?MotorFov:Hero.WearerFov(Eye,Look,83.f,MotorFov);
        Trip.Coverage->Append(Trip.Sight,Trip.Frame,2,Eye,Hidden,Hero.PullPose()>=0.f,BodyFov);
    }
    const FVector2D P(Feet);
    const auto Climate=NightReach::Climate(P);
    Trip.Records+=FString::Printf(TEXT("%d,%.6f,%.2f,%.2f,%.2f,%.3f,%.3f,%.2f,%d,%d,%.2f,%.2f,%.2f"),
        Trip.Frame,Trip.T,Feet.X,Feet.Y,Feet.Z,Station,Across,Move->Velocity.Size2D(),int(Move->IsFalling()),
        int(Hidden),Eye.X,Eye.Y,Eye.Z);
    for(float W:Climate.Weight)Trip.Records+=FString::Printf(TEXT(",%.7f"),W);
    if(Station>Trip.Moved+4.){Trip.Moved=Station;Trip.LastAdvance=Trip.T;}
    // If the straight line meets destructible cover, use the same melee
    // input as a player. Keep the actual collision and recovery delay.
    const auto& Structures=State.Island->Architecture;
    if(Fell && Trip.T>Trip.LastAdvance+.16 && Trip.Obstacle==INDEX_NONE)
    {
        const int Target=Hero.ToolTarget();
        if(Structures.IsLive(Target))Trip.Obstacle=Target;
    }
    const int Vitality=Structures.IsLive(Trip.Obstacle)?Structures.Panels[Trip.Obstacle].Remaining:0;
    Trip.Records+=FString::Printf(TEXT(",%.5f,%d,%d,%d"),NightReach::Trail(P),Trip.Obstacle,Vitality,int(Hero.Stroke));
    if(Drive || Sled)
    {
        const FVector Normal=Drive?ANightIsland::Normal(Feet.X,Feet.Y):FVector(Move->CurrentFloor.HitResult.ImpactNormal);
        Trip.Records+=FString::Printf(TEXT(",%.4f,%.4f,%.2f,%d"),Hero.SlideProgress(),(Normal|Lane.Forward)/FMath::Max(.5,Normal.Z),
            Drive?Trip.Vehicle->Speed():0.f,Drive?Trip.Vehicle->HP:0);
    }
    if(Drive)
    {
        const FRotator Car=Trip.Vehicle->GetActorRotation();
        Trip.Records+=FString::Printf(TEXT(",%.4f,%.4f,%.4f,%.4f,%.4f,%.3f"),Car.Pitch,Car.Yaw,Car.Roll,
            Look.Pitch,Look.Yaw,MotorFov);
        if(Trail)
        {
            const double Over=Feet.Z-NightReach::Height(Feet.X,Feet.Y);
            Trip.Records+=FString::Printf(TEXT(",%d,%.3f,%.4f,%.3f,%.3f"),
                int(Trip.Vehicle->Airborne()),Over,Trip.Vehicle->Traction(),Trip.Vehicle->Fall,Trip.Vehicle->Slip);
        }
    }
    if(Sled && FParse::Param(Cmd,TEXT("NightSlopeAudit")))Trip.Records+=FString::Printf(TEXT(",%.5f"),Look.Pitch);
    if(Vault)Trip.Records+=FString::Printf(TEXT(",%.4f,%.4f,%.4f"),FVector::Dist2D(Feet,Trip.Shield->GetActorLocation()),Hero.PullPose(),Look.Pitch);
    if(Trip.Coverage)Trip.Records+=FString::Printf(TEXT(",%.6f,%d,%d"),Hero.LocalZoom,int(Hero.HasGlass()),int(Hero.ThroughGlass()));
    Trip.Records+=TEXT("\n");
    if(Vitality!=Trip.Previous)
    {
        UE_LOG(LogTemp,Display,TEXT("Night clearing %s %.3fs panel %d, %d HP after %d swings"),*Lane.Key,Trip.T,
               Trip.Obstacle,Vitality,int(Hero.Stroke));
        Trip.Previous=Vitality;
    }
    if(Vitality>0)
    {
        Hero.Swing();
    }
    else
    {
        if(Trip.Obstacle!=INDEX_NONE)Trip.LastAdvance=Trip.T;
        Trip.Obstacle=INDEX_NONE;
        if(!Drive && !Rest)Hero.AddMovementInput(Lane.Forward,1.f,true);
    }
    // Include the last step out of the slide, even if the analytical
    // grade flattens a little earlier than the collision surface.
    const bool Complete=Hold?(Rest && Trip.Frame>=191):
        Station>=Lane.Distance && (!Sled || Hero.SlideProgress()<0.f || Station>=Lane.Distance+900.);
    float Park=0.f;
    if(Drive && Trip.Pause>=0.)FParse::Value(Cmd,TEXT("NightPark="),Park);
    const bool Aimed=Vault && FParse::Param(Cmd,TEXT("NightAimOver"));
    const double Budget=Aimed?2.2+Lane.Distance/158.:1.+Lane.Distance/280.;
    if((Complete && (!Drive || Trip.T>=Trip.Pause+Park)) || Trip.T>Trip.LastAdvance+(Fell?4.6:.93) || Trip.T>Budget)
    {
        const FString File=Trip.Legs.Num()>1?Lane.Key:TEXT("travel");
        if(!FFileHelper::SaveStringToFile(Trip.Records,*(Trip.Folder/(File+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            return Fail(TEXT("write"));
        if(Trip.Roof && !FFileHelper::SaveStringToFile(Trip.Roof->Table,*(Trip.Folder/(File+TEXT("_roof.csv"))),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return Fail(TEXT("eaves"));
        if(Trip.Coverage && !FFileHelper::SaveStringToFile(Trip.Sight,*(Trip.Folder/TEXT("Sight")/(File+TEXT(".csv"))),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return Fail(TEXT("framing"));
        UE_LOG(LogTemp,Display,TEXT("Night crossing %s %s %.2f of %.2f m, %.2fs, lateral %.2f m, actor %s"),*Lane.Key,
            Complete?TEXT("ran"):TEXT("blocked"),.01*Station,.01*Lane.Distance,Trip.T,.01*Across,*Lane.ActorKey);
        if(++Trip.Which<Trip.Legs.Num())
        {
            if(Drive)
            {
                if(Trip.Vehicle->HasDriver())Trip.Vehicle->Leave(true);
                Trip.Vehicle->Destroy();
            }
            if(Trip.Shield.IsValid())
            {
                Server->Items.Remove(Trip.Shield.Get());
                Trip.Shield->Destroy();
            }
            Hero.Destroy();
            TestStep=0;
            return;
        }
        if(Streaming)NightFrames::Finish();
        const bool ExpectStop=Drive && FParse::Param(Cmd,TEXT("NightExpectStop"));
        if(Trip.Legs.Num()==1 && Complete==ExpectStop)return Fail(ExpectStop?TEXT("unexpected breach"):TEXT("blocked"));
        if(Sound){GetWorld()->GetSubsystem<UNightSound>()->FinishBounce();Trip.Tail=1;}
        else FPlatformMisc::RequestExit(false);
        return;
    }
    if(Drive && Rendering && FParse::Param(Cmd,TEXT("NightSideCar")))
    {
        // A second view of the same inputs. Keep the horizon level and
        // widen for long drops so the car and landing stay together.
        if(!Trip.Chase.IsValid())Trip.Chase=GetWorld()->SpawnActor<ACameraActor>();
        auto* Lens=Trip.Chase->GetCameraComponent();
        Lens->bConstrainAspectRatio=false;
        Lens->FieldOfView=55.f;
        auto& FX=Lens->PostProcessSettings;
        FX.bOverride_AutoExposureBias=FX.bOverride_MotionBlurAmount=FX.bOverride_BloomIntensity=true;
        FX.AutoExposureBias=-.33;
        FX.MotionBlurAmount=.07;
        FX.BloomIntensity=.28f;
        float Side=1.f;
        FParse::Value(Cmd,TEXT("NightSide="),Side);
        const FVector D=Lane.Forward;
        const double Above=FMath::Clamp(Feet.Z-NightReach::Height(Feet.X,Feet.Y),0.,2500.);
        const double Widen=1.+.00087*Above;
        FVector Center=Feet+D*(70.*Widen);
        Center.Z=Feet.Z+89.-.185*Above;
        FVector Boom=Center-((FVector::UpVector^D)*(Side*940.)+D*442.)*Widen;
        Boom.Z=FMath::Max(Center.Z+186.*Widen,NightReach::Height(Boom.X,Boom.Y)+132.);
        Trip.Chase->SetActorLocationAndRotation(Boom,(Center-Boom).Rotation());
        SetViewTarget(Trip.Chase.Get());
    }
    int FirstImage=0,LastImage=MAX_int32;
    FParse::Value(Cmd,TEXT("NightFirstImage="),FirstImage);
    FParse::Value(Cmd,TEXT("NightLastImage="),LastImage);
    if(Rendering && !FParse::Param(Cmd,TEXT("NightNoFrames")) && Trip.Frame>=FirstImage && Trip.Frame<=LastImage)
        FScreenshotRequest::RequestScreenshot(Trip.Folder/FString::Printf(TEXT("f%06d.png"),Trip.Frame),false,false);
    ++Trip.Frame;
    Trip.T+=Dt;
}
#endif
