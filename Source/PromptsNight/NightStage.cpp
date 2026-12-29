#include "NightStage.h"
#include "NightBook.h"
#include "NightOnline.h"
#include "NightTravelLab.h"
#include "NightFracture.h"
#include "NightBurst.h"
#include "Components/PoseableMeshComponent.h"
#include "NightGround.h"
#include "NightCabin.h"
#include "ReefGeometry.h"
#include "Performer.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

using namespace Reef;

ANightStage::ANightStage()
{
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>("Origin"));
    Hero=CreateDefaultSubobject<UPerformer>("Featured");
    Hero->SetupAttachment(RootComponent);
}

void ANightStage::BeginPlay()
{
    Super::BeginPlay();
    auto* W=GetWorld();
    APlayerController* PC=W->GetFirstPlayerController();
    if(!PC)return;
    Camera=W->SpawnActor<ACameraActor>();
    PC->bAutoManageActiveCameraTarget=false;
    PC->SetViewTarget(Camera);
    auto* Lens=Camera->GetCameraComponent();
    Lens->SetConstraintAspectRatio(false);
    Lens->bOverrideAspectRatioAxisConstraint=true;
    Lens->AspectRatioAxisConstraint=EAspectRatioAxisConstraint::AspectRatio_MaintainYFOV;
    auto& FX=Lens->PostProcessSettings;
    FX.bOverride_AutoExposureBias=FX.bOverride_MotionBlurAmount=FX.bOverride_BloomIntensity=true;
    FX.AutoExposureBias=-.32f;
    FX.MotionBlurAmount=0.f;
    FX.BloomIntensity=.32;
    FX.bOverride_ColorContrast=FX.bOverride_ColorSaturation=FX.bOverride_VignetteIntensity=true;
    FX.ColorContrast=FVector4(1,1,1,1.035);
    FX.ColorSaturation=FVector4(1.016,1.,1.013,1.083);
    FX.VignetteIntensity=.29f;

    const TCHAR* Cmd=FCommandLine::Get();
    if(FParse::Param(Cmd,TEXT("RenderOffscreen")))
    {
        if(auto* View=W->GetGameViewport())View->SetIgnoreInput(true);
    }
    Reviewing=FParse::Param(Cmd,TEXT("NightReview"));
    Cast=UWardrobe::HouseSkins();
    if(Reviewing)
    {
        FString Name,Shot,Actors;
        FParse::Value(Cmd,TEXT("NightOut="),Name);
        Output=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Review")/(UWardrobe::IsKey(Name)?Name:TEXT("cast")));
        IFileManager::Get().MakeDirectory(*Output,true);
        if(FParse::Value(Cmd,TEXT("NightShot="),Shot))Action=FName(*Shot);
        if(FParse::Value(Cmd,TEXT("NightCast="),Actors))Actors.ParseIntoArray(Cast,TEXT("+"),true);
        FParse::Value(Cmd,TEXT("NightAngle="),Angle);
        FParse::Value(Cmd,TEXT("NightSweep="),Sweep);
        FParse::Value(Cmd,TEXT("NightZoom="),Zoom);
        FParse::Value(Cmd,TEXT("NightPitch="),ReviewPitch);
        FParse::Value(Cmd,TEXT("NightSpeed="),RateScale);
        FString Bone;
        if(FParse::Value(Cmd,TEXT("NightFocus="),Bone)) Focus=FName(*Bone);
        FParse::Value(Cmd,TEXT("NightPhase="),Phase);
        FParse::Value(Cmd,TEXT("NightHz="),Rate);
        FParse::Value(Cmd,TEXT("NightFrames="),Frames);
        FParse::Value(Cmd,TEXT("NightWarmup="),Warmup);
        if(Cast.IsEmpty())Cast.Add(TEXT("sol"));
        Rate=FMath::Clamp(Rate,12,240);
        Frames=FMath::Clamp(Frames,1,72000);
        Warmup=FMath::Clamp(Warmup,4,1000);
    }
    Lighting();
    Build();
    if(!Reviewing && !FParse::Param(Cmd,TEXT("NightFilm")) && !FString(Cmd).Contains(TEXT("-NightExercise=survey")))
    {
        BuildHarbor();
        Cyclorama->SetVisibility(false,true);
    }
    // First drawable frame must already match a returning player's locker.
    // The review stage and clip recorder have their own explicit cast.
    const auto* Book=GetGameInstance()->GetSubsystem<UNightBook>();
    const bool Resume=Book && !Book->Selected.IsEmpty() && !Reviewing && !FParse::Param(Cmd,TEXT("NightFilm"));
    if(!Resume || !Hero->Dress(Book->Selected))Hero->Dress(Cast[0]);
    Look(Angle,4,610,V(0,0,92),35);
    UE_LOG(LogTemp,Display,TEXT("Night stage. %d actors, %d frames to %s"),Cast.Num(),Frames,*Output);
}

void ANightStage::Lighting()
{
    auto* Key=Make<UDirectionalLightComponent>(RootComponent);
    Key->SetWorldRotation(FRotator(-41,162,0));
    Key->SetIntensity(5.2f);
    Key->SetLightColor(C(1,.847,.715));
    Key->SetDynamicShadowDistanceMovableLight(18000);
    Key->SetDynamicShadowCascades(4);
    Key->SetLightSourceAngle(2.1f);
    auto* Sky=Make<USkyLightComponent>(RootComponent);
    Sky->SourceType=SLS_SpecifiedCubemap;
    Sky->SetCubemap(LoadObject<UTextureCube>(nullptr,TEXT("/Game/Sky.Sky")));
    Sky->SetIntensity(.79);
    auto Panel=[this](V At,C Hue,float Power,float Width,float Height)
    {
        auto* L=Make<URectLightComponent>(RootComponent);
        L->SetRelativeLocation(At);
        L->SetRelativeRotation((V(0,0,92)-At).Rotation());
        L->SetSourceWidth(Width); L->SetSourceHeight(Height);
        L->SetLightColor(Hue);
        L->SetIntensityUnits(ELightUnits::Lumens);
        L->SetIntensity(Power*.036f);
        L->SetAttenuationRadius(720);
        L->SetCastShadows(false);
    };
    Panel(V(-152,86,202),C(.42,.8,1),760,74,195);
    Panel(V(147,205,117),C(.87,.77,1),282,150,210);
    Panel(V(-104,-198,135),C(1,.38,.239),411,81,150);
}

void ANightStage::FinishDisc(int Slot,int Grade,double Clock)
{
    if(Finishes[Slot]!=Grade)
    {
        if(auto* Old=Engravings[Slot].Get())Old->DestroyComponent();
        Engravings[Slot]=nullptr;
        Finishes[Slot]=Grade;
        if(Grade)
        {
            FReefMesh Rim;
            const uint32 Color=Grade==3?0xffbc39:Grade==2?0xc491fc:0x43eafa;
            const FPaint Metal(Color,.24,.78,.58),Light(Color,.24,.23,3.18),
                White(Grade==3?0xffeb8a:0xeaffff,.22,.27,1.8);
            // Narrow inset arcs sit clear of the brushed metal surface.
            Rim.Lathe(V::ZeroVector,-9,-5,154.6,157.,Metal,128);
            Rim.Lathe(V::ZeroVector,.24,.24,152,147,Metal,160);
            Rim.Lathe(V::ZeroVector,.28,.28,151,150,White,160);
            for(int I=0;I<12;++I)
            {
                const double Bearing=I*PI/6.;
                Rim.Lathe(V::ZeroVector,-7.7,-5.8,156.2,157.7,Light,12,Bearing+.013,Bearing+.47);
                Rim.Lathe(V::ZeroVector,.35,.35,139.,138.,Light,10,Bearing+.083,Bearing+.438);
                const V N(cos(Bearing),sin(Bearing),0.),B(-N.Y,N.X,0.);
                const V Mid=N*137.+V(0,0,.47);
                Rim.Quad(Mid+N*8.,Mid+B*5.,Mid-N*8.,Mid-B*5.,I%2?Light:White);
                if(Grade>1)
                {
                    Rim.Lathe(V::ZeroVector,.27,.27,123,120,Metal,10,Bearing+.045,Bearing+.475);
                    for(double Side:{-1.,1.})
                    {
                        const V Edge=Mid+B*(9.*Side);
                        Rim.Quad(Edge+N*4.,Edge+B*2.,Edge-N*4.,Edge-B*2.,White);
                    }
                }
                if(Grade==3)
                {
                    const V Jewel=Mid+N*21.-V(0,0,4.);
                    Rim.Quad(Jewel+V(0,0,5),Jewel-B*7.,Jewel-V(0,0,6.),Jewel+B*7.,White);
                    // Reverse winding as well so the light is visible from the outside.
                    Rim.Quad(Jewel+V(0,0,5),Jewel+B*7.,Jewel-V(0,0,6.),Jewel-B*7.,White);
                }
            }
            Engravings[Slot]=Rim.Render(Pedestals[Slot],TEXT("Enamel"),false);
        }
    }
    if(Engravings[Slot])Engravings[Slot]->SetRelativeRotation(FRotator(0,Clock*(Grade+1.)*3.4,0));
}
void ANightStage::Build()
{
    for(int I=0;I<4;++I)
    {
        FReefMesh Stage;
        FPaint Ring(I?0xd1a1ff:0x6ceaff,.32,.22,3.32);
        Stage.Lathe(V::ZeroVector,-21,-11,137,151,FPaint(0x243666,.39,.7),144);
        Stage.Lathe(V::ZeroVector,-11,-3,151,156,FPaint(0x121937,.31,.72),144);
        Stage.Lathe(V::ZeroVector,-3,-1,156,156,FPaint(0x6275a0,.25,.63),144);
        Stage.Lathe(V::ZeroVector,-1,0,156,154,FPaint(0xabb9d2,.23,.63),144);
        Stage.Lathe(V::ZeroVector,0,0,154,0,FPaint(0x53618b,.62,.22),192);
        Stage.Lathe(V::ZeroVector,.07,.07,149,148.25,Ring,144);
        Stage.Lathe(V::ZeroVector,-8,-6,153,155,Ring,144);
        Stage.Lathe(V::ZeroVector,.05,.05,116,115.57,FPaint(0x7e9ebe,.48,.45),144);
        for(int J=0;J<120;++J)
            Stage.Lathe(V::ZeroVector,.1,.1,145,J%10==0?137:143,FPaint(0xb9cbee,.39,.48,.14),1,J*PI/60.,(J+.094)*PI/60.);
        for(int J=0;J<8;++J)
        {
            FQuat Spin(V::UpVector,J*PI/4.);
            Stage.Lathe(V::ZeroVector,-10,-2.9,151,156.48,FPaint(0x22325b,.51,.49),10,J*PI/4.+.09,J*PI/4.+.24);
            V D=Spin.RotateVector(V(1,0,0)),G=Spin.RotateVector(V(0,1,0));
            Stage.Quad(D*128-G*3+V(0,0,.115),D*136+V(0,0,.115),D*128+G*3+V(0,0,.115),
                       D*130+V(0,0,.115),FPaint(0xaccce8,.5,.41,.25));
        }
        Pedestals[I]=Stage.Render(RootComponent);
        if(I)Pedestals[I]->SetHiddenInGame(true,true);
    }
    Cyclorama=Make<USceneComponent>(RootComponent);
    FReefMesh Room;
    auto Band=[&](double R0,double H0,double R1,double H1,C From,C To)
    {
        int K=Room.P.Num();
        Room.Lathe(V::ZeroVector,H0,H1,R0,R1,FPaint(0x101941),160);
        for(;K<Room.P.Num();K+=2)
        {
            Room.Colors[K]=From;
            Room.Colors[K+1]=To;
        }
    };
    Band(0,-16,580,-16,Dye(0x4d6092),Dye(0x40547e));
    Band(580,-16,1000,-16,Dye(0x40547e),Dye(0x414f83));
    Band(1000,-16,1499,-16,Dye(0x414f83),Dye(0x4d6092));
    for(int J=0;J<24;++J)
    {
        double A=J*PI/48.,B=(J+1)*PI/48.;
        auto Palette=[](double T){return FMath::Lerp(Dye(0x4d6092),Dye(0x617cb6),float(sin(T)));};
        Band(1499+475*sin(A),459-475*cos(A),1499+475*sin(B),459-475*cos(B),Palette(A),Palette(B));
    }
    Band(1974,459,1974,1400,Dye(0x617cb6),Dye(0x1c2b66));
    Band(1974,1400,1974,2400,Dye(0x1c2b66),Dye(0x111637));
    Band(1974,2400,0,2400,Dye(0x111637),Dye(0x111637));
    Room.Render(Cyclorama,TEXT("Glow"),false);
}

void ANightStage::Look(double Yaw,double Pitch,double Distance,FVector Target,double Fov)
{
    FRotator R(-Pitch,Yaw+180.,0.);
    Camera->GetCameraComponent()->SetFieldOfView(Fov);
    Camera->SetActorLocationAndRotation(GetActorLocation()+Target-R.Vector()*Distance,R);
}

void ANightStage::Tick(float Dt)
{
    Super::Tick(Dt);
    if(!Camera)return;
    if(Reviewing)Review(Dt);

}

void ANightStage::Review(float Dt)
{
#if WITH_EDITOR
    if(Frame==0&&GShaderCompilingManager)
        GShaderCompilingManager->FinishAllCompilation();
#endif
    if(Index>=Cast.Num())
    {
        if(Frame>Warmup)FPlatformMisc::RequestExit(false);
        ++Frame;
        return;
    }
    if(Frame==0 && !Hero->Dress(Cast[Index]))
    {
        UE_LOG(LogTemp,Error,TEXT("Cannot dress %s"),*Cast[Index]);
        FPlatformMisc::RequestExitWithStatus(false,4);
        return;
    }
    const int FrameIndex=FMath::Max(Frame-Warmup,0);
    const auto& Rig=*Hero->Rig;
    auto* Track=Rig.Find(Action);
    TOptional<V> Lip;
    bool WheelView=false;
    if(Action=="swing")
    {
        if(Frame==0)
        {
            if(!Rig.Swing.Takes.Num())
            {
                UE_LOG(LogTemp,Error,TEXT("No measured swing on %s"),*Rig.Id);
                FPlatformMisc::RequestExitWithStatus(false,6);
                return;
            }
            UE_LOG(LogTemp,Display,TEXT("Mallet %s %d arcs %d joint mask"),*Rig.Id,Rig.Swing.Takes.Num(),Rig.Swing.Mask.Num());
        }
        const auto D=FNightDrive::Rehearsal(Phase+RateScale*FrameIndex/Rate,0,FNightDrive::MalletPractice);
        Hero->Drive(D,Frame<Warmup?0.f:RateScale/Rate);
    }
    else if(Action=="drive")
    {
        int32 Gun=1;
        FParse::Value(FCommandLine::Get(),TEXT("NightGun="),Gun);
        int32 Scenario=0;
        FParse::Value(FCommandLine::Get(),TEXT("NightScenario="),Scenario);
        const float Seconds=Phase+RateScale*FrameIndex/Rate;
        auto D=FNightDrive::Rehearsal(Seconds,Gun,Scenario);
        FNightGround DeckFloor;
        if(NightTravelLab::Pull(Scenario) && FParse::Param(FCommandLine::Get(),TEXT("NightShelf")))
        {
            // Use the interactive fitting room's ledge and path in recorded
            // reviews. Fix the lens to the rim so hand slip stays visible.
            const auto ViewPose=NightTravelLab::At(Scenario,Seconds,Gun);
            Hero->SetRelativeLocation(ViewPose.Feet);
            if(!D.Airborne)
            {
                DeckFloor.UsePlatform();
                D.Ground=&DeckFloor;
            }
            Props(0,Scenario,Seconds,Gun,V::ZeroVector,FRotator::ZeroRotator,false);
            Lip=V(-10.,0.,NightTravelLab::Deck(Scenario)+19.);
        }
        if(Scenario==NightTravelLab::Buggy && FParse::Param(FCommandLine::Get(),TEXT("NightCockpit")))
        {
            WheelView=true;
            const bool Detail=FParse::Param(FCommandLine::Get(),TEXT("NightSteering"));
            const auto Seat=NightTravelLab::At(Scenario,Seconds,Gun);
            D=Seat.Pose;
            Hero->SetRelativeLocation(Seat.Feet);
            Props(0,Scenario,Seconds,Gun,V::ZeroVector,FRotator::ZeroRotator,Detail);
            Lip=Detail?NightCabin::Hub+V(-16.,0.,4.):V(0.,0.,115.);
        }
        Hero->Drive(D,Frame<Warmup?0.f:RateScale/Rate);
        if(Frame>=Warmup)UE_LOG(LogTemp,Display,TEXT("Contact,%s,%d,%.4f,%.5f,%.3f,%.3f,%.3f"),*Rig.Id,FrameIndex,
            Hero->Motion.GripError(),Hero->Motion.Phase(),Hero->Motion.Stride(),Hero->Motion.WeightOnFoot(0),Hero->Motion.WeightOnFoot(1));
    }
    else Hero->Pose(Action,Phase+(Track?RateScale*FrameIndex/double(Rate)/Track->Duration:0.0));
    float Headroom=Rig.SideMount()?Rig.Dimensions.Z+Rig.NaturalLift()+28.f:Rig.IsCrawler()?Rig.Dimensions.Z+27.f:Rig.IsRay()?160.f:Rig.Dimensions.Z*(Rig.IsOctopus()?1.16f:1.f);
    if(Action=="jump")Headroom+=102.f;
    if(Action=="swing")Headroom=FMath::Max(145.f,Headroom*1.17f+16.f);
    if(Action=="glide" || Action=="fall")Headroom+=Rig.FlightRoom();
    float Width=Rig.SideMount()?Rig.Dimensions.GetMax()+47.f:Rig.IsCrawler()?Rig.Dimensions.GetMax()+18.f:Rig.IsHound()?196.f:Rig.Dimensions.Y;
    float Height=FMath::Max(Headroom*(Rig.IsOctopus()?1.57f:1.255f),Width*.814f);
    if(WheelView)Height=256.f;
    double Distance=.5*Height/(tan(35*PI/360.)*9./16.);
    const float Orbit=FMath::SmoothStep(0.f,1.f,FrameIndex/float(FMath::Max(1,Frames-1)));
    FVector Target=Focus.IsNone()?V(0.,0.,Headroom*.51):Hero->Center(Focus)-GetActorLocation();
    if(Action=="swing" && Focus.IsNone())Target.X+=23.f;
    if(Lip.IsSet() && Focus.IsNone())Target=Lip.GetValue();
    Look(Angle+Orbit*Sweep,ReviewPitch,Distance/FMath::Clamp(Zoom,.2f,5.f),Target,35.);
    if(Frame>=Warmup)
    {
        const FString File=FString::Printf(TEXT("%s_%s_%05d.png"),*Rig.Id,*Action.ToString(),FrameIndex);
        FScreenshotRequest::RequestScreenshot(Output/File,false,false);
    }
    if(++Frame>=Frames+Warmup)
    {
        ++Index;
        Frame=0;
    }
}

#include "NightPilot.h"
#include "NightLineup.h"
#include "Components/LightComponentBase.h"

void ANightStage::Show(bool Visible)
{
    if(Showing==Visible)return;
    Showing=Visible;
    SetActorHiddenInGame(!Visible);
    TInlineComponentArray<ULightComponentBase*> Lights;
    GetComponents(Lights);
    for(auto* L:Lights)L->SetVisibility(Visible);
}
void ANightStage::Exhibit(ANightPilot* P,float Dt)
{
    Changing=Missing=false;
    if(!P || !Showing || !Camera)return;
    if(LineUp(P))return;
    if(Fitting(P))
    {
        for(auto& Part:Breakaway)if(Part)Part->SetHiddenInGame(true);
        ClearProps();
        return;
    }
    const bool Lab=P->Screen==ENightScreen::Studio && P->CanUseMotionLab();
    const bool Wide=Lab && P->FullStage;
    FString Id=Lab?P->StudioKey:P->ActiveSkin();
    if(Id.IsEmpty())Id=TEXT("sol");
    bool Compare=Lab && P->TwoUp && UWardrobe::HasPair(Id);
    FString Local=Id;
    Local.RemoveFromEnd(TEXT("_meshy"));
    if(Lab && UWardrobe::HasPair(Id))
    {
        if(Compare || P->StudioSource==1)Id=Local;
        else if(P->StudioSource==2)Id=Local+TEXT("_meshy");
    }
    static const bool Capture=FParse::Param(FCommandLine::Get(),TEXT("NightFilm"));
    if(!Capture)
    {
        auto* Closet=GetWorld()->GetSubsystem<UWardrobe>();
        auto Pending=[&](const FString& Key)
        {
            if(Closet->Loaded(Key))return false;
            Missing|=Closet->Rejected(Key) || (!UWardrobe::IsHouse(Key) &&
                !IFileManager::Get().FileExists(*UWardrobe::PathFor(Key)));
            return true;
        };
        if(Lab && P->Service && P->Service->LabItem(Id) && !P->Service->HasSyncedSkin(Id))
        {
            Changing=true;
            Missing=P->Service->LabFailed(Id);
            return;
        }
        if(Pending(Id) || (Compare && Pending(Local+TEXT("_meshy"))))
        {
            Changing=true;
            return;
        }
    }
    if(!Hero->Dress(Id) && !Hero->Rig)return;
    if(Compare)
    {
        if(!Twin)Twin=Make<UPerformer>(RootComponent);
        if(!Twin->Dress(Local+TEXT("_meshy")))Compare=false;
    }
    if(Twin)Twin->SetHiddenInGame(!Compare,true);
    const bool Inspect=P->Zones && Lab;
    Hero->ShowZones(Inspect);
    if(Compare)Twin->ShowZones(Inspect);
    auto& Rig=*Hero->Rig;
    const FName Motion=Lab?FName(*P->StudioClip):FName(TEXT("idle"));
    const auto* Track=Rig.Find(Motion);
    const bool Hammer=Motion=="swing";
    const bool Broken=Motion=="fracture";
    const int Trip=NightTravelLab::Kind(Motion);
    const bool Rehearsal=Trip>=0 || Motion=="drive" || Hammer;
    const double Cycle=Broken?NightFracture::Duration:Rehearsal?NightTravelLab::Duration(Trip):(Track?Track->Duration:3.);
    if(Lab && !P->Frozen)P->StudioTime+=Dt*P->StudioRate;
    const bool Once=Lab && Track && !Track->Loop;
    if(Lab && P->StudioTime>=Cycle)
    {
        if(Once){ P->StudioTime=Cycle; P->Frozen=true; }
        else P->StudioTime=FMath::Fmod(double(P->StudioTime),Cycle);
    }
    const double T=Lab?P->StudioTime:P->Decor;
    const double Cursor=Once?FMath::Min(T/Cycle,1.):FMath::Fmod(T/Cycle,1.);
    const int Profile=Trip>=0?Trip:Hammer?FNightDrive::MalletPractice+P->MalletTarget:Motion=="drive"?P->StudioRoutine:0;
    const bool Landing=Profile==4 || Profile==6;
    const bool Sailing=Landing && T<1.43;
    const bool Flight=Lab && !P->Showreel && ((Motion=="glide" && P->LabGlider) || Sailing) && !Inspect;
    const double Folding=Sailing?FMath::SmoothStep(1.29,1.43,T):0.;
    auto Pose=[&](UPerformer* Actor)
    {
        // Motion Lab has two independent preview performers. Neither reads
        // nor changes the replicated rack, trial ownership or match stats.
        for(auto& Rank:Actor->Ranks)Rank=uint8(Lab && !P->Showreel?P->StudioTier:0);
        if(Rehearsal)Actor->Rehearse(Hammer?0:P->StudioGun,T,Profile);
        else if(Broken)Actor->Pose("idle",.34f);
        else Actor->Pose(Motion,Cursor);
        Actor->ShowGlider(Flight,Landing?T:Cursor*2.*PI/1.25,FVector(109.,168.*sin(2.*PI*Cursor),-264.),Folding);
        Actor->Shade(nullptr,Flight || (Broken && T>=NightFracture::Contact && !Inspect)?180.f:0.f);
    };
    Pose(Hero);
    if(Compare)Pose(Twin);
    int W=0,H=0;
    P->GetViewportSize(W,H);
    const double Ratio=FMath::Clamp(double(FMath::Max(1,W))/FMath::Max(1,H),.6,4.1);
    const double VirtualHeight=FMath::Max(900.,1600./Ratio);
    const double Yaw=Lab?P->Orbit:P->Orbit+3.*sin(P->Decor*.44);
    const double CameraYaw=Lab?Yaw:21.;
    const double Tilt=Lab?FMath::Max(1.f,P->Tilt):FMath::Clamp(double(P->Tilt)-4.3,.5,11.);
    const bool SweepFins=Motion=="sprint" || Motion=="start" || Motion=="stop";
    const double Top=Rig.SideMount()?Rig.Dimensions.Z+Rig.NaturalLift()+28.:Rig.IsCrawler()?Rig.Dimensions.Z+30.:Rig.IsRay()?(Motion=="win"?202.:SweepFins?187.:166.):Rig.Dimensions.Z;
    const bool Hop=Motion=="jump" || (Motion=="drive" && !Landing && Profile!=5 && Profile!=7 && Profile!=12);
    const bool LongGun=Motion=="drive"?(P->StudioGun>=1 || Profile==3):Hero->PropId()>=1;
    double Breadth=Rig.SideMount()?Rig.Dimensions.GetMax()+(LongGun?87.:48.):Rig.IsCrawler()?Rig.Dimensions.GetMax()+46.:Rig.IsOctopus()?326.:Rig.IsRay()?257.:Rig.IsHound()?218.:LongGun?170.:126.;
    double Height=Top;
    if(Broken)
    {
        Height+=27.;
        Breadth+=36.;
    }
    if(Hammer)
    {
        // A backswing goes above the head and the hammer extends in front
        // of the wearer. Keep the framing fixed while the arm changes speed.
        Height=FMath::Max(Height+44.,222.);
        Breadth=FMath::Max(Breadth,321.);
    }
    if(NightTravelLab::Pull(Trip))
    {
        Height=NightTravelLab::Deck(Trip)+FMath::Max(Top,186.)+23.;
        Breadth=FMath::Max(Breadth,542.);
    }
    else if(Trip==NightTravelLab::Buggy)
    {
        Height=FMath::Max(Top+26.,239.);
        Breadth=FMath::Max(Breadth,478.);
    }
    else if(Trip>=0)
    {
        Breadth=FMath::Max(Breadth,Trip==NightTravelLab::Hammer?372.:319.);
        Height=FMath::Max(Top+22.,199.);
    }
    if(Track && Rig.Harness.Base>=0 && !Compare)
    {
        if(Id!=HeightRig || Motion!=HeightMotion)
        {
            ShotHeight=Rig.Harness.Foresee(Rig,*Track);
            HeightRig=Id;
            HeightMotion=Motion;
        }
        Height=FMath::Max(Height,ShotHeight+7.);
    }
    if(Motion=="fall" || Motion=="glide")Height+=Rig.FlightRoom();
    if(Flight || (Landing && !P->Showreel && !Inspect && T<2.04))
    {
        const double Low=Height,Narrow=Breadth;
        Height=Rig.Riser.Height+45.;
        Breadth=FMath::Max(472.,474.*Rig.Riser.Width);
        if(Compare)
        {
            Height=FMath::Max(Height,Twin->Rig->Riser.Height+45.);
            Breadth=FMath::Max(Breadth,474.*Twin->Rig->Riser.Width);
        }
        if(Landing)
        {
            const double Ease=FMath::SmoothStep(1.27,2.04,T);
            Height=FMath::Lerp(Height,Low,Ease);
            Breadth=FMath::Lerp(Breadth,Narrow,Ease);
        }
    }
    else if(Sailing)Height+=Rig.FlightRoom()*(1.-FMath::SmoothStep(.96,1.4,T));
    if(Hop)
    {
        // Only the brief flight interval needs extra room above the performer.
        double Wake=Motion=="jump"?Cursor:T;
        double Lift=Motion=="jump"?sin(PI*Wake):FMath::SmoothStep(7.45,8.21,Wake)*(1.-FMath::SmoothStep(8.59,9.29,Wake));
        // A raised pair of ears or a dorsal mount can travel above
        // the crown as the body rotates in flight. Leave space for the
        // camera keys in the interactive viewer through the full arc.
        const double Margin=!P->Showreel && Lab && (Rig.IsHound() || Rig.IsCrawler())?18.:0.;
        Height+=(102.+Margin)*Lift;
    }
    const double Magnification=FMath::Min(double(P->Dolly),Compare?1.33:3.15)*(Inspect?(Wide?.87:.86):Lab && P->Joints && !P->StudioLens?(Wide?.891:.926):1.);
    const double Area=Wide?(Compare?679.:1210.):Compare?461.:Lab?855.:Rig.IsOctopus()?758.:Rig.IsHound()?769.:(Rig.IsCrawler() || Rig.SideMount())?891.:707.;
    const double HeightFactor=Wide?(Compare?1.55:Rig.IsOctopus()?1.56:1.46):Lab?(Compare?1.92:Rig.IsOctopus()?1.96:1.79):1.68;
    const int Lens=Lab && !Compare?P->StudioLens:0;
    if(Lens)
    {
        double Span;
        FVector Detail=Hero->Study(Lens,Span);
        if(Lens==2 && Trip==NightTravelLab::Buggy)
        {
            // Stay on the wheel. This also works for hovers and long tails
            // whose equipment mount sits well clear of the driving controls.
            Detail=NightCabin::Hub-NightCabin::Hip+FVector(-6.,0,88.);
            Span=Rig.IsHuman()?94.:Rig.IsOctopus()?114.:131.;
        }
        if(Lens==2 && NightTravelLab::Pull(Trip))
        {
            const auto SnapPose=NightTravelLab::At(Trip,T,P->StudioGun);
            const double Progress=(T-NightTravelLab::CatchTime())/NightTravelLab::PullTime(Trip);
            const double Lock=FMath::SmoothStep(-.24,.055,Progress)*(1.-FMath::SmoothStep(.48,.865,Progress));
            // Centre on the lip where all of the support chains converge,
            // rather than following whichever arm happens to be nearest.
            const FVector Lip(-6.-SnapPose.Feet.X,0,NightTravelLab::Deck(Trip)+9.-SnapPose.Feet.Z);
            Detail=FMath::Lerp(Detail,Lip,Lock);
            Span=FMath::Lerp(Span,Rig.IsHuman()?108.:142.,Lock);
        }
        if(Flight && Lens==2 && Rig.Riser.Mount[0]>=0)
        {
            const auto Cable=Rig.Riser.Fly(Rig,Hero->Skeleton(),Cursor*2.*PI/1.25,FVector::ZeroVector);
            const FVector Center=(Cable.Anchor[0]+Cable.Anchor[1])*.5;
            Detail=FMath::Lerp(Center,(Cable.Bridle[0]+Cable.Bridle[1])*.5,.26);
            Span=FMath::Clamp((Cable.Anchor[0]-Cable.Anchor[1]).Size()*2.+41.,83.,143.);
        }
        // On a close-up keep a physical mark for a blink or recoil. A
        // camera welded to the muzzle would erase the entire kick.
        const bool Locked=P->CleanPlate && (Motion=="idle" || P->StudioClip.StartsWith(TEXT("fire_")));
        const bool Snap=Lens!=LastLens || LastRig!=Id || Motion!=LastMotion ||
            (!Locked && (P->Frozen || Dt<=0.));
        // Filter the interactive lens in local space so orbit stays direct.
        Subject=FMath::Lerp(Subject,Detail,Snap?1.:Locked?0.:1.-exp(-12.5*Dt));
        Framing=FMath::Lerp(Framing,Span,Snap?1.:Locked?0.:1.-exp(-8.*Dt));
        LastRig=Id;
        LastMotion=Motion;
    }
    LastLens=Lens;
    const double Space=(Lens?Framing*(Wide?.87:1.):FMath::Max(Height*HeightFactor,Breadth*900./Area))/Magnification;
    const double Fov=Compare?19.:Lab?28.:31.;
    double Distance=.5*Space*(VirtualHeight/900.)/(tan(Fov*PI/360.)*9./16.);
    // A long lens or a wide pair can put the camera behind a fixed cove.
    // Maintain its angular size while keeping the floor under both pedestals.
    double RadiusScale=FMath::Max(1.,Distance/1240.);
    Cyclorama->SetRelativeScale3D(FVector(RadiusScale));
    Cyclorama->SetRelativeLocation(FVector(0,0,16.*(RadiusScale-1.)));
    const double X=Wide?800.+P->FramingBias.X:Lab?(Compare?922.:928.):P->Screen==ENightScreen::Locker?1137.:1075.;
    const double Y=Wide?425.+P->FramingBias.Y:Lab?(Compare?422.:444.):FMath::Clamp(649.-Height*.5*900./Space,379.,445.);
    FVector Target(0,0,(Lens?0.:Height*.5)+(Y-450.-(Inspect?44.:0.))*Space/900.);
    FVector Right=FRotationMatrix(FRotator(0,CameraYaw+180,0)).GetUnitAxis(EAxis::Y);
    if(Hammer && !Lens)Target.X+=22.;
    Target-=Right*((X-800.)*Space/900.);
    const double Gap=Compare?Space*(Wide?372.:266.)/900.:0.;
    Backdrop(Lab,Distance,P->Decor);
    Look(CameraYaw,Tilt,Distance,Target,Fov);
    const FVector CameraPos=Camera->GetActorLocation()-GetActorLocation();
    // Each performer faces the same azimuth relative to the viewer. Without
    // this compensation one model appears in profile before its twin.
    auto Place=[&](UPerformer* Actor,int I,FVector Pos)
    {
        double RelativeYaw=(CameraPos-Pos).Rotation().Yaw-Yaw;
#if !UE_BUILD_SHIPPING
        if(Profile==12)
        {
            // Keep the stage still. Scrubbing the in-place test integrates
            // the same yaw increments as the measured contacts.
            const double Cursor=FMath::Clamp(T*60.,0.,719.999);
            const int Last=FMath::FloorToInt(Cursor);
            for(int N=1;N<=Last+1;++N)
                RelativeYaw+=FNightDrive::Rehearsal(N/60.f,P->StudioGun,Profile).YawSpeed*
                    (N<=Last?1.:Cursor-Last)/60.;
        }
#endif
        const FRotator Facing(0,RelativeYaw,0);
        const FVector Feet=Trip<0?FVector::ZeroVector:NightTravelLab::At(Trip,T,P->StudioGun).Feet;
        Actor->SetRelativeLocationAndRotation(Pos+Facing.RotateVector(Feet),Facing);
        // Freeze a separate skinned component for the shatter. The live
        // performer remains intact for scrubbing, hit zones and joint traces.
        bool Replaced=false;
        if(Broken && T>=NightFracture::Contact && !Inspect)
        {
            if(!Breakaway[I])
            {
                Breakaway[I]=NewObject<UPoseableMeshComponent>(this,NAME_None,RF_Transient);
                Breakaway[I]->SetupAttachment(RootComponent);
            }
            Replaced=FNightBurst::Rehearse(*Actor,Breakaway[I],float(T)-NightFracture::Contact);
        }
        if(Breakaway[I])
        {
            Breakaway[I]->SetHiddenInGame(!Replaced);
            Actor->SetHiddenInGame(Replaced,true);
        }
        Props(I,Trip,T,P->StudioGun,Pos,Facing,Inspect);
        auto* Pad=Pedestals[I].Get();
        FQuat Slope=FQuat::Identity;
        if(Profile==2)
        {
            const FVector N(FNightDrive::Rehearsal(T,P->StudioGun,Profile).Floor);
            Slope=FQuat::FindBetweenNormals(FVector::UpVector,Actor->GetRelativeRotation().RotateVector(N));
        }
        Pad->SetRelativeLocationAndRotation(Pos,Slope);
        // When a tall figure braces on both hands the fingers can land
        // well beyond the usual stance. Keep one size over the whole take.
        const bool Catch=Motion=="down" && Rig.IsHuman();
        const double Radius=FMath::Clamp(FMath::Max(Breadth*.513,Top*(Catch?.786:.592)),94.,173.);
        double Size=Compare?FMath::Min(Radius,Gap*.925):Radius;
        if(NightTravelLab::Pull(Trip))Size=FMath::Min(Compare?Gap*.942:275.,275.);
        if(Trip==NightTravelLab::Buggy)Size=FMath::Min(Compare?Gap*.942:223.,223.);
        Pad->SetRelativeScale3D(FVector(Size/156.,Size/156.,.83));
        const auto* Model=!Lab && P->Book?P->Book->Find(Id):nullptr;
        FinishDisc(I,Model?Model->Trim():0,P->Decor);
    };
    Place(Hero,0,-Right*Gap);
    if(Lens)Look(CameraYaw,Tilt,Distance,Target+Hero->GetRelativeTransform().TransformPosition(Subject),Fov);
    Pedestals[1]->SetHiddenInGame(!Compare,true);
    if(Compare)Place(Twin,1,Right*Gap);
    else
    {
        if(Breakaway[1])Breakaway[1]->SetHiddenInGame(true);
        Props(1,NightTravelLab::None,0,0,FVector::ZeroVector,FRotator::ZeroRotator,false);
    }
}
