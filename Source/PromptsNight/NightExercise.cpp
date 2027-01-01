#include "NightPilot.h"
#include "NightUse.h"
#include "NightHunt.h"
#include "NightBounce.h"
#include "NightSurface.h"
#include "NightAtlas.h"
#include "NightProfiling.h"
#include "NightSound.h"
#include "InputKeyEventArgs.h"
#include "NightOnline.h"
#include "NightDestinations.h"
#include "NightHUD.h"
#include "Performer.h"
#include "NightStage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "NightBook.h"
#include "NightForge.h"
#include "NightFighter.h"
#include "NightSupply.h"
#include "NightOrchard.h"
#include "NightChest.h"
#include "NightRules.h"
#include "NightIsland.h"
#include "NightMode.h"
#include "Wardrobe.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "Engine/Texture2D.h"

#if !UE_BUILD_SHIPPING
#include "RenderTimer.h"
#include "InputKeyEventArgs.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/App.h"
#include "HAL/IConsoleManager.h"
#include "NightSurvey.h"
#include "NightBrooks.h"
#include "NightFrames.h"
#include "NightLineup.h"
#include "NightCombatCheck.h"
#include "NightExcursionCheck.h"
#include "NightMountainLines.h"
#include "NightFracture.h"
#include "Components/PoseableMeshComponent.h"
#include "NightStillLife.h"
#include "DynamicRHI.h"
#include "Misc/FileHelper.h"

namespace
{
    // Drag across another disc and compare the real transforms. The four
    // identical models exercise account identity independently of skin ID.
    bool CheckPartyTurns(ANightPilot& P,int Step)
    {
        auto* HUD=Cast<ANightHUD>(P.GetHUD());
        auto* Stage=P.Stage.Get();
        const FNightLineup Group(P);
        if(!HUD || !Stage || !Stage->Grouped || Group.Count!=FMath::Min(4,Step+1) || Group.Finished())return false;
        const double Scale=FMath::Min(HUD->Size.X/1600.,HUD->Size.Y/900.);
        auto At=[&](int I,double Y){return HUD->Size*.5+FVector2D(Group.X(I)-800.,Y-450.)*Scale;};
        const auto Own=At(0,400.);
        if(HUD->Target(Own)!=TEXT("rotate") || HUD->Target(At(0,588.))!=TEXT("rotate"))return false;
        const float Start=P.Orbit;
        const double LocalYaw=Stage->Hero->GetRelativeRotation().Yaw;
        auto Same=[](double A,double B){return FMath::Abs(FMath::FindDeltaAngleDegrees(A,B))<.02;};
        double Before[NightRules::PartySize]={};
        for(int I=1;I<Group.Count;++I)
        {
            if(HUD->Target(At(I,390.))==TEXT("rotate") || HUD->Target(At(I,567.))==TEXT("rotate") ||
               HUD->Target(At(I,624.))!=TEXT("net.person.")+Group.Members[I]->Id)return false;
            const auto* Model=Stage->Guests[I-1].Get();
            if(!Model || Model->bHiddenInGame)return false;
            Before[I]=Model->GetRelativeRotation().Yaw;
            P.MovePointer(At(I,390.));
            P.PointerPress();
            P.MovePointer(Own);
            P.Pointer(false);
            if(P.Orbit!=Start)return false;
        }
        P.MovePointer(Own);
        if(!P.PointerPress() || P.Drag!=TEXT("rotate"))return false;
        const auto End=At(1,400.);
        P.MovePointer(End);
        P.Pointer(false);
        if(!Stage->LineUp(&P) || !Same(P.Orbit,Start+(End.X-Own.X)*.35) ||
           !Same(Stage->Hero->GetRelativeRotation().Yaw,LocalYaw+Start-P.Orbit))return false;
        for(int I=1;I<Group.Count;++I)
            if(!Same(Before[I],Stage->Guests[I-1]->GetRelativeRotation().Yaw))return false;
        P.Orbit=Start;
        auto& Guest=P.Service->Party[1];
        const auto Prior=Guest.Turn;
        const double Clock=FPlatformTime::Seconds()-1.;
        Guest.Turn.Receive(496.,Clock);
        if(Guest.Turn.View(Clock+.1)<=21. || Guest.Turn.View(Clock+.1)>=496. || !Stage->LineUp(&P) ||
           !Same(Before[1]-475.,Stage->Guests[0]->GetRelativeRotation().Yaw))return false;
        if(Step==5)
        {
            P.Service->Party.Swap(1,3);
            if(!Stage->LineUp(&P) || !Same(Before[3]-475.,Stage->Guests[2]->GetRelativeRotation().Yaw))return false;
            P.Service->Party.Swap(1,3);
        }
        Guest.Turn=Prior;
        return Stage->LineUp(&P);
    }

    // Sample all living contestants through the end of a local QA round,
    // including the time our test pilot spends watching after elimination.
    // No user IDs, names, AI inputs or network changes are needed.
    void NightFieldSample(UWorld* World,const ANightState& Match,float Clock)
    {
        const auto* Host=World->GetAuthGameMode<ANightMode>();
        if(!Host || World->GetNetMode()!=NM_Standalone || Match.Practice ||
           (Match.Phase!=ENightPhase::Drop && Match.Phase!=ENightPhase::Battle))return;
        const FNightCircle Zone=Match.Circle();
        const float Now=NightRules::Now(World);
        FString Field;
        Field.Reserve(Host->Fighters.Num()*55);
        for(int I=0;I<Host->Fighters.Num();++I)
        {
            const ANightFighter* Pawn=Host->Fighters[I];
            if(!IsValid(Pawn) || !Pawn->Alive())continue;
            const FVector P=Pawn->GetActorLocation();
            const int Target=Pawn->Quarry.IsValid()?Host->Fighters.IndexOfByKey(Pawn->Quarry.Get()):INDEX_NONE;
            const int Tool=Pawn->Mallet || !Pawn->Gear.IsValidIndex(Pawn->Gun) ||
                !Pawn->Gear[Pawn->Gun].Equipped?INDEX_NONE:Pawn->Gun;
            const int Status=(Pawn->Gliding?1:0) | (Now-Pawn->LastShot<1.f?2:0) |
                (Now-Pawn->HitAt<1.f?4:0) | (Pawn->Sprinting?8:0);
            Field.Appendf(TEXT(" %d,%.0f,%.0f,%.0f,%d,%d,%d,%d,%d,%d"),I,P.X,P.Y,P.Z,
                Pawn->Health,Pawn->Shield,Tool,Status,Target,Pawn->Takedowns);
        }
        UE_LOG(LogTemp,Display,TEXT("Night census %.3f %d %.0f %.0f %.0f %.0f %.0f %.0f%s"),Clock,
            Zone.Stage,Zone.Center.X,Zone.Center.Y,Zone.Radius,Zone.Next.X,Zone.Next.Y,Zone.NextRadius,*Field);
    }

    // Offscreen QA only. Do not take screenshots during a timing run.
    // The timestamps are consecutive wall clock samples. UE thread counters
    // refer to the most recently *completed* frames on each thread.
    int32 NightFrameTimes(const ANightState& Match,bool Last=false)
    {
        static FString Tag;
        static FString Trace=TEXT("wall_ms,phase,active,alive,elapsed,game,render,rhi,gpu,wait\n");
        static double First=0;
        static const bool LongCapture=FParse::Param(FCommandLine::Get(),TEXT("NightLongTiming"));
        static bool Done=false;
        if(Done)return 0;
        const double Now=FPlatformTime::Seconds();
        if(!First)
        {
            if(!FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Tag) || !UWardrobe::IsKey(Tag)){Done=true;return 0;}
            First=Now;
            Trace.Reserve(LongCapture?16<<20:1<<20);
            auto& Vars=IConsoleManager::Get();
            auto* Resolution=Vars.FindConsoleVariable(TEXT("sg.ResolutionQuality"));
            auto* Screen=Vars.FindConsoleVariable(TEXT("r.ScreenPercentage"));
            if(Resolution && Screen)
                UE_LOG(LogTemp,Display,TEXT("Night scale settings group=%.2f render=%.2f"),Resolution->GetFloat(),Screen->GetFloat());
        }
        // A controller sample and a CSV GPU read can straddle a render
        // fence. Use a sequence number for joining the two capture files.
        static int32 Sequence=0;
        ++Sequence;
        CSV_CUSTOM_STAT(PromptKnight,Sample,Sequence,ECsvCustomStatOp::Set);
        const double K=FPlatformTime::GetSecondsPerCycle()*1.e3;
        const double GPU=FApp::CanEverRender() && GDynamicRHI?K*RHIGetGPUFrameCycles():0;
        Trace.Appendf(TEXT("%.4f,%d,%d,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n"),
            (Now-First)*1.e3,int(Match.Phase),Match.Field,Match.Alive,Match.Elapsed(),
            K*GGameThreadTime,K*GRenderThreadTime,K*GRHIThreadTime,GPU,K*GGameThreadWaitTime);
        if(Last || (Match.Phase==ENightPhase::Results && Match.Elapsed()>=1.2f) || Now-First>(LongCapture?1800.:300.))
        {
            Done=true;
            const FString Path=FPaths::ProjectSavedDir()/TEXT("QA/Timing")/(Tag+TEXT(".csv"));
            if(FFileHelper::SaveStringToFile(Trace,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            {
                UE_LOG(LogTemp,Display,TEXT("Night times recorded %s"),*Tag);
            }
            else { UE_LOG(LogTemp,Error,TEXT("Night timing failed")); }
        }
        return Sequence;
    }
}

// Abandon one join partway through and a second after all groups retire.
// A third attempt checks the blocking path used for immediate local play.
bool ANightIsland::CheckGuestReturn()
{
    static int Round=0;
    static bool Restoring=false;
    if(Round>=3)return false;
    static TMap<TWeakObjectPtr<UMeshComponent>,bool> Visible;
    if(!Restoring && !Retired)
    {
        Visible.Reset();
        TInlineComponentArray<UMeshComponent*> Meshes(this);
        for(auto* Mesh:Meshes)
            if(IsValid(Mesh) && Mesh->Mobility==EComponentMobility::Static)
                Visible.Add(Mesh,Mesh->GetVisibleFlag());
    }
    if(Restoring && !Retired)
    {
        int Missing=0;
        for(int I=0;I<Obstacles.Num();++I)
            if(!CheckBody(I,true))++Missing;
        UE_LOG(LogTemp,Display,TEXT("Night retire test round %d of %d boxes, missing %d"),Round,Obstacles.Num(),Missing);
        int Changed=0;
        for(const auto& Pair:Visible)
            if(!Pair.Key.IsValid() || Pair.Key->GetVisibleFlag()!=Pair.Value)++Changed;
        UE_LOG(LogTemp,Display,TEXT("Night retire test %d static meshes, changed %d"),Visible.Num(),Changed);
        if(Missing || Changed || !LobbyMeshes.IsEmpty() || !Ready())
        {
            FPlatformMisc::RequestExitWithStatus(false,1);
            return false;
        }
        if(++Round==3){FPlatformMisc::RequestExit(false);return false;}
        Restoring=false;
    }
    if(Retired==BodyGroups.Num() || (Round==0 && Retired>BodyGroups.Num()/3))Restoring=true;
    if(Restoring && Round==2)Assemble(true);
    return !Restoring;
}

void NightGuestChain(ANightPilot& Pilot,ANightFighter& Hero,float Age,TFunctionRef<void(const TCHAR*)> Capture);
void NightDriveHarvestCrew(ANightPilot&,ANightFighter&,ANightState&,ANightMode*,double&,TFunctionRef<void(const TCHAR*)>);
void NightWaterCrew(ANightPilot&,ANightFighter&,ANightMode*,double&,TFunctionRef<void(const TCHAR*)>);
void NightRampCrew(ANightPilot&,ANightFighter&,ANightIsland&,bool,TFunctionRef<void(const TCHAR*)>);
void NightRampChecks(ANightPilot&,ANightFighter&,ANightMode&,int,TFunctionRef<void(const TCHAR*)>);
void NightUtilityChecks(ANightPilot& Pilot,ANightFighter& Hero,ANightMode& Mode,int Frame,TFunctionRef<void(const TCHAR*)> Capture);
bool NightTestSession(ANightPilot& Pilot,const FString& Name,float Dt);
#include "ReefGeometry.h"
#include "Components/BoxComponent.h"
#include "ProceduralMeshComponent.h"


void ANightPilot::Exercise(float Dt)
{
    static FString Scenario;
    static bool Testing=FParse::Value(FCommandLine::Get(),TEXT("NightExercise="),Scenario);
    if(!Testing)return;
    static const bool Retire=FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightRetireProof"));
    if(Retire)return;
    if(NightTestSession(*this,Scenario,Dt))return;
    if(Scenario==TEXT("cinema")){FilmStage();return;}
    if(Scenario==TEXT("survey") && FParse::Param(FCommandLine::Get(),TEXT("NightTrialRun"))){TestOuting(Dt);return;}
    FString Course;
    if(Scenario==TEXT("survey") && FParse::Value(FCommandLine::Get(),TEXT("NightGrove="),Course))
    {
        TestGrove(Dt,Course);
        return;
    }
    if(Scenario==TEXT("survey") && FParse::Value(FCommandLine::Get(),TEXT("NightTravel="),Course))
    {
        TestCrossing(Dt,Course);
        return;
    }
    int Walk=INDEX_NONE;
    if(Scenario==TEXT("survey") && FParse::Value(FCommandLine::Get(),TEXT("NightVisit="),Walk))
    {
        TestVisit(Dt,Walk);
        return;
    }
    if(Scenario==TEXT("survey") && FParse::Param(FCommandLine::Get(),TEXT("NightBreach")))
    {
        TestWorkshop(Dt);
        return;
    }
    // A client returning to its default map after a network failure must
    // not replay the standalone script or spend a second trial.
    FString DepartAt;
    FParse::Value(FCommandLine::Get(),TEXT("NightBreak="),DepartAt);
    const bool Leaving=FParse::Param(FCommandLine::Get(),TEXT("NightDepart"));
    if(Scenario==TEXT("guest") && GetNetMode()==NM_Standalone)
    {
        if(Leaving && !DepartAt.IsEmpty())
        {
            UE_LOG(LogTemp,Display,TEXT("Night exercise settled guest, left %s"),*DepartAt);
            FPlatformMisc::RequestExit(false);
            return;
        }
        UE_LOG(LogTemp,Error,TEXT("Guest exercise left the network room unexpectedly"));
        FPlatformMisc::RequestExitWithStatus(false,1);
        return;
    }
    TestClock+=Dt;
    float Limit=65;
    FParse::Value(FCommandLine::Get(),TEXT("NightLimit="),Limit);
    ANightState* Match=StateOfPlay();
    if(TestClock>Limit)
    {
        if(Match && FParse::Param(FCommandLine::Get(),TEXT("NightTiming")))NightFrameTimes(*Match,true);
        FPlatformMisc::RequestExit(false);
        return;
    }
    if(!Match || Scenario==TEXT("lobbyrotate"))return;
    auto* F=Fighter();
    static const bool Timing=FParse::Param(FCommandLine::Get(),TEXT("NightTiming"));
    static const bool Filming=FParse::Param(FCommandLine::Get(),TEXT("NightRoundFilm"));
    if(Filming && FilmRound())return;
    const int32 TimingRow=Timing?NightFrameTimes(*Match):0;
    int StageNo=int(Match->Phase);
    if(TestClock>TestFrame)
    {
        ++TestFrame;
        static const bool FieldTrace=FParse::Param(FCommandLine::Get(),TEXT("NightFieldTrace"));
        if(FieldTrace)NightFieldSample(GetWorld(),*Match,TestClock);
        FVector P=F?F->GetActorLocation():FVector(0);
        UE_LOG(LogTemp,Display,TEXT("Night exercise %s %ds phase %d dt %.4f roster %d alive %d position %.0f %.0f %.0f hp %d gliding %d"),
             *Scenario,TestFrame,StageNo,Dt,Match->Roster.Num(),Match->Alive,P.X,P.Y,P.Z,F?F->Health:0,F?int(F->Gliding):0);
    }
    auto Capture=[&](const TCHAR* Label)
    {
        if(Filming)
        {
            UE_LOG(LogTemp,Display,TEXT("Night marker %.5f %s"),TestClock,Label);
            return;
        }
        if(Timing || !FApp::CanEverRender())return;
        FString Folder;
        FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Folder);
        FString Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Shots")/(Folder.IsEmpty()?Scenario:Folder));
        IFileManager::Get().MakeDirectory(*Directory,true);
        FScreenshotRequest::RequestScreenshot(Directory/(FString(Label)+TEXT(".png")),false,false);
    };
    if(Scenario==TEXT("grades") && Book->Temporary && GetNetMode()==NM_Standalone &&
       Service && !Service->SignedIn() && FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))
    {
        if(!Greeted || TestClock<2.f || TestClock<PauseUntil)return;
        PauseUntil=TestClock+.6f;
        const bool Keep=FParse::Param(FCommandLine::Get(),TEXT("NightWin"));
        auto Fail=[]()
        {
            UE_LOG(LogTemp,Error,TEXT("Trial grade exercise failed"));
            FPlatformMisc::RequestExitWithStatus(false,7);
        };
        switch(TestStep++)
        {
            case 0:
                Book->SetAssignment(TEXT("sumi"),true);
                ReviewKey=Book->Selected;
                if(ReviewKey!=TEXT("sumi") || !Book->Find(ReviewKey))return Fail();
                Book->Find(ReviewKey)->Imperfect=true;
                RosterChanged();
                break;
            case 1:Capture(TEXT("Play"));break;
            case 2:Invoke(TEXT("locker"));break;
            case 3:Capture(TEXT("Locker"));break;
            case 4:
                Position=Keep?1:4; FieldSize=100; Eliminations=8; Reason=TEXT("Jade");
                if(!Book->Reserve(TEXT("grade"),ReviewKey,100) ||
                   !Book->Resolve(TEXT("grade"),Position,100,Eliminations) ||
                   Book->Find(ReviewKey)->Retired()==Keep || Book->Find(ReviewKey)->Kept()!=Keep ||
                   Book->Pool().Contains(ReviewKey) || Book->Opponent()==ReviewKey)return Fail();
                Menu(ENightScreen::Result);
                BlendStarted=-1.f; ResultTime=Time()-2.f;
                ReportRows.SetNum(1); ReportRows[0].Damage=943;
                break;
            case 5:Capture(Keep?TEXT("Kept"):TEXT("Deleted"));break;
            default:
                UE_LOG(LogTemp,Display,TEXT("Trial grade exercise passed"));
                FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if(Scenario==TEXT("focus") && Book->Temporary && GetNetMode()==NM_Standalone)
    {
        if(!Greeted || TestClock<2.f || TestClock<PauseUntil)return;
        PauseUntil=TestClock+.55f;
        const bool Reload=FParse::Param(FCommandLine::Get(),TEXT("NightFocusReload"));
        auto Check=[&](float Expected)
        {
            float Saved=-1;
            const bool Present=GConfig->GetFloat(TEXT("Audio"),TEXT("UnfocusedVolumeMultiplier"),Saved,GEngineIni);
            if(!Present || Saved!=Expected || FApp::GetUnfocusedVolumeMultiplier()!=Expected || Modal!=ENightPopup::Options)
            {
                UE_LOG(LogTemp,Error,TEXT("Focus setting failed at step %d. Config %.2f runtime %.2f expected %.2f"),
                    TestStep,Saved,FApp::GetUnfocusedVolumeMultiplier(),Expected);
                FPlatformMisc::RequestExitWithStatus(false,7);
            }
        };
        switch(TestStep++)
        {
            case 0:Invoke(TEXT("options"));break;
            case 1:Check(Reload?0.f:1.f);Capture(TEXT("Initial"));break;
            case 2:Invoke(TEXT("mute.blur"));break;
            case 3:Check(Reload?1.f:0.f);Capture(TEXT("Toggled"));break;
            case 4:
                Invoke(TEXT("close"));
                UE_LOG(LogTemp,Display,TEXT("Focus setting verified. Restart %d, volume %.2f"),int(Reload),FApp::GetUnfocusedVolumeMultiplier());
                FPlatformMisc::RequestExit(false);
                break;
        }
        return;
    }
    if(Scenario==TEXT("catalog") && Book->Temporary && GetNetMode()==NM_Standalone && Service)
    {
        if(!Greeted || TestClock<2.f || TestClock<PauseUntil)return;
        PauseUntil=TestClock+.52f;
        static FString Original;
        // A local fixture can exercise generated art without creating
        // a real account, entering a match, or granting persistent rights.
        FString Sample,Label;
        if(TestStep==0 && !Service->SignedIn() &&
           FParse::Value(FCommandLine::Get(),TEXT("NightLabSample="),Sample) &&
           FParse::Value(FCommandLine::Get(),TEXT("NightLabName="),Label) &&
           UNightBook::IsTrialKey(Sample) && !UWardrobe::IsHouse(Sample) &&
           IFileManager::Get().FileExists(*UWardrobe::PathFor(Sample)))
        {
            if(!Book->Publish(Sample,Label.Replace(TEXT("_"),TEXT(" ")),TEXT("Motion Lab sample")) || Book->Selected!=Sample)
            {
                UE_LOG(LogTemp,Error,TEXT("Generated trial was not equipped."));
                FPlatformMisc::RequestExitWithStatus(false,7);
                return;
            }
            Service->WaitingTrials={TEXT("Harbor fox"),TEXT("Keeper of the lights"),TEXT("River otter"),TEXT("The paper pilot")};
        }
        auto Verify=[&](bool OK)
        {
            if(OK)return;
            UE_LOG(LogTemp,Error,TEXT("Catalog test failed at step %d"),TestStep);
            FPlatformMisc::RequestExitWithStatus(false,7);
        };
        if(TestStep==1 && Stage && Stage->Changing)return;
        switch(TestStep++)
        {
            case 0:
                Original=Book->Selected;
                break;
            case 1:Capture(TEXT("Play"));break;
            case 2:Invoke(TEXT("studio"));break;
            case 3:Capture(TEXT("Controls"));break;
            case 4:Invoke(TEXT("catalog"));break;
            case 5:Verify(Modal==ENightPopup::Catalog && LabCast().Num()>=35);Capture(TEXT("Catalog"));break;
            case 6:Invoke(TEXT("catnext"));break;
            case 7:Verify(CatalogPage==1);Capture(TEXT("Next"));break;
            case 8:Invoke(TEXT("catprev"));Verify(CatalogPage==0);Invoke(TEXT("star.")+LabCast()[1]);break;
            case 9:
                Verify(Modal==ENightPopup::None && StudioKey==LabCast()[1] && Book->Selected==Original);
                Invoke(TEXT("clip.drive"));
                break;
            case 10:Capture(TEXT("Preview"));break;
            case 11:Invoke(TEXT("locker"));break;
            case 12:Capture(TEXT("Waiting"));break;
            case 13:Invoke(TEXT("locker_next"));break;
            case 14:Capture(TEXT("Last"));break;
            case 15:Invoke(TEXT("play"));break;
            case 16:
                Verify(Screen==ENightScreen::Play && Book->Selected==Original);
                UE_LOG(LogTemp,Display,TEXT("Motion Lab catalog passed, lobby unchanged"));
                FPlatformMisc::RequestExit(false);
                break;
        }
        return;
    }
    #include "NightProfileChecks.inl"
    if(Scenario==TEXT("legacy") && Book->Temporary && GetNetMode()==NM_Standalone && Service &&
       !FParse::Value(FCommandLine::Get(),TEXT("NightSession="),DepartAt))
    {
        if(!Greeted || TestClock<1.9f || TestClock<PauseUntil)return;
        PauseUntil=TestClock+.53f;
        auto Expect=[&](bool Good)
        {
            if(Good)return;
            UE_LOG(LogTemp,Error,TEXT("Skin legacy failed at step %d"),TestStep);
            FPlatformMisc::RequestExitWithStatus(false,7);
        };
        switch(TestStep++)
        {
            case 0:
                for(int I=0;I<10;++I)
                {
                    const FString Token=FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
                    Expect(Book->Reserve(Token,TEXT("sol"),100) && Book->Resolve(Token,1,100,4+I));
                }
                RosterChanged();
                break;
            case 1:Capture(TEXT("Sunfire"));break;
            case 2:Invoke(TEXT("locker"));Invoke(TEXT("owned"));break;
            case 3:Capture(TEXT("Keeper"));break;
            case 4:
                Book->SetAssignment(TEXT("sumi"),true);
                ReviewKey=Book->Selected;
                Expect(Book->Reserve(TEXT("lost"),ReviewKey,100) && Book->Resolve(TEXT("lost"),4,100,8));
                Expect(Book->Opponent()==ReviewKey);
                Book->Select(TEXT("sol"));
                Invoke(TEXT("available"));
                break;
            case 5:Capture(TEXT("Lost"));break;
            case 6:
                Menu(ENightScreen::Result);
                Position=4; FieldSize=100; Eliminations=8; Reason=TEXT("Jade");
                BlendStarted=-1.f; ResultTime=Time()-1.f;
                ReportRows.SetNum(1); ReportRows[0].Damage=943;
                break;
            case 7:Capture(TEXT("Vortex"));break;
            case 8:Capture(TEXT("Whirl"));break;
            case 9:Capture(TEXT("Pulse"));break;
            case 10:Capture(TEXT("Spent"));break;
            case 11:
                Position=0;Service->Account=TEXT("rehearsal"); Service->Online=Service->WorkerReady=true;
                Service->Panel=3;Menu(ENightScreen::Network);
                {
                    auto& Job=Service->Jobs.AddDefaulted_GetRef();
                    Job.Id=TEXT("p00000000000000000000000000000000");
                    Job.Stage=TEXT("working"); Job.Phase=TEXT("video"); Job.Art=TEXT("bind");
                    Job.Prompt=TEXT("A little orange octopus with freckles and a sailor cap.");
                    Job.Message=TEXT("Filming Sumi  ·  23 / 51");
                    Job.Progress=.531; Job.Seconds=840;
                    if(auto* HUD=Cast<ANightHUD>(GetHUD()))Service->Sketch=HUD->Icon(TEXT("sumi"));
                }
                break;
            case 12:Capture(TEXT("Fitting"));break;
            case 13:
            {
                auto& Job=Service->Jobs[0];
                Job.Stage=TEXT("queued");Job.Position=2;Job.Seconds=3600;
                Job.Message.Empty();
                Job.Prompt=TEXT("A bright blue fox in an embroidered coat carrying a little golden lantern on a very long road across the mountains in a snowstorm. ");
                Job.Prompt+=FString::ChrN(100,TEXT('W'));
                Job.Progress=0.;
                Service->Sketch=nullptr;
                Menu(ENightScreen::Play);
                break;
            }
            case 14:Capture(TEXT("LongQueue"));break;
            case 15:
                Service->Jobs[0].Message=FString::ChrN(167,TEXT('W'));
                Menu(ENightScreen::Network);
                Service->Panel=3;
                break;
            case 16:Capture(TEXT("LongStatus"));break;
            default:
                UE_LOG(LogTemp,Display,TEXT("Skin legacy completed"));
                FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if(Scenario==TEXT("squadresults") && Book->Temporary && GetNetMode()==NM_Standalone)
    {
        if(!Greeted || TestClock<1. || TestClock<PauseUntil)return;
        auto Fail=[&](const TCHAR* Why)
        {
            UE_LOG(LogTemp,Error,TEXT("Squad results failed: %s"),Why);
            FPlatformMisc::RequestExitWithStatus(false,7);
        };
        // Cycle both outcomes and all party sizes. The local player should
        // only take the gold disc when their performance earned it.
        const int Case=TestStep/4;
        if(Case>=6)
        {
            UE_LOG(LogTemp,Display,TEXT("Night squad results passed 6 lineups, 6 reports"));
            FPlatformMisc::RequestExit(false);
            return;
        }
        const int N=2+Case/2;
        const bool Win=(Case%2)==0;
        const int Best=Win?0:N-1;
        if(TestStep%4==0)
        {
            static const TCHAR* Names[]={TEXT("Gale"),TEXT("CaptainLongName123"),TEXT("Saffron"),TEXT("Iris")};
            static const TCHAR* Skins[]={TEXT("sol"),TEXT("sumi"),TEXT("dash"),TEXT("guest_velvet")};
            ReportRows.Reset();
            for(int I=0;I<N;++I)
            {
                FNightRoundLine& Row=ReportRows.AddDefaulted_GetRef();
                Row.Name=Names[I];
                Row.Skin=Skins[I];
                if(!GetWorld()->GetSubsystem<UWardrobe>()->Load(Row.Skin)){Fail(TEXT("skin unavailable"));return;}
                Row.Damage=543-I*10; Row.Taken=150; Row.Shots=68; Row.Hits=37;
                Row.Eliminations=3; Row.Revives=I==Best; Row.Recalls=I==Best;
                Row.Chests=5;
            }
            if(FNightRoundLine::MVP(ReportRows)!=Best){Fail(TEXT("support credit"));return;}
            auto Tied=ReportRows;
            Tied[1]=Tied[0];Tied[1].Name=TEXT("Aster");Tied.SetNum(2);
            if(FNightRoundLine::MVP(Tied)!=1){Fail(TEXT("tie break"));return;}
            Tied.Swap(0,1);
            if(FNightRoundLine::MVP(Tied)!=0){Fail(TEXT("result depends on local order"));return;}
            Tied.SetNum(1);
            if(FNightRoundLine::MVP(Tied)!=INDEX_NONE){Fail(TEXT("solo MVP"));return;}
            ReviewKey=ReportRows[0].Skin;
            const FString TicketId=FString::Printf(TEXT("squad%d"),Case);
            Position=Win?1:17;FieldSize=100;Eliminations=ReportRows[0].Eliminations;
            Reason=TEXT("Ash");PlayedSeconds=796;BlendStarted=-1;ShowReport=false;
            if(!Book->Reserve(TicketId,ReviewKey,FieldSize) ||
               !Book->Resolve(TicketId,Position,FieldSize,Eliminations)){Fail(TEXT("test result"));return;}
            ResultTime=Time()-2.f;
            Menu(ENightScreen::Result);
        }
        else if(TestStep%4==2)ShowReport=true;
        else
        {
            if(!SquadResults() || (Stage && Stage->Camera && GetViewTarget()!=Stage->Camera))
            {Fail(TEXT("missing result stage"));return;}
            if(Case==4 && !ShowReport && FParse::Param(FCommandLine::Get(),TEXT("NightPodiumSky")) && ScorePhoto<12)
            {
                Capture(*FString::Printf(TEXT("Sky%02d"),ScorePhoto++));
                PauseUntil=TestClock+.096;
                return;
            }
            Capture(*FString::Printf(TEXT("%s%d%s"),Win?TEXT("Win"):TEXT("Loss"),N,ShowReport?TEXT("Stats"):TEXT("Team")));
        }
        PauseUntil=TestClock+(TestStep%4==0?.85:.32);
        ++TestStep;
        return;
    }
    if(Scenario==TEXT("lineup") && Book->Temporary && GetNetMode()==NM_Standalone && Service &&
       !FParse::Value(FCommandLine::Get(),TEXT("NightSession="),DepartAt))
    {
        if(!Greeted || TestClock<1. || TestClock<PauseUntil)return;
        if(TestStep==0)
        {
            Book->Selected=TEXT("sol");
            FocusIndex=0;
            Service->Account=TEXT("rehearsal");
            Service->Leader=Service->Account;
            Service->Online=true;
            Service->Party.Reset();
        }
        if(TestStep>0 && TestStep<=6 && FocusIndex!=TestStep)
        {
            FocusIndex=TestStep;
            if(FParse::Param(FCommandLine::Get(),TEXT("NightTurnParty")))
            {
                if(TestStep==6?Stage->Grouped:!CheckPartyTurns(*this,TestStep))
                {
                    UE_LOG(LogTemp,Error,TEXT("Party rotation failed on lineup %d"),TestStep);
                    FPlatformMisc::RequestExitWithStatus(false,7);
                    return;
                }
                UE_LOG(LogTemp,Display,TEXT("Night party rotation passed lineup %d"),TestStep);
            }
            Capture(*FString::Printf(TEXT("Party%d"),TestStep));
            PauseUntil=TestClock+.30;
            return;
        }
        if(TestStep==6)
        {
            if(Stage->Grouped || Stage->Hero->GetRelativeScale3D()!=FVector::OneVector)
                UE_LOG(LogTemp,Error,TEXT("Lineup did not restore the solo stage"));
            UE_LOG(LogTemp,Display,TEXT("Night lineup completed"));
            TestStep=7;
            PauseUntil=TestClock+.45;
            return;
        }
        if(TestStep>6){FPlatformMisc::RequestExit(false);return;}
        if(TestStep==0)Service->Party.Add({Service->Account,TEXT("Tern"),{},TEXT("sol"),true,false});
        if(TestStep==0)Service->Party.Add({TEXT("first"),TEXT("Lighthouse"),{},TEXT("sumi"),true,true});
        if(TestStep==1)Service->Party.Add({TEXT("second"),TEXT("Coral"),{},TEXT("dash"),true,false});
        if(TestStep==2)Service->Party.Add({TEXT("third"),TEXT("LongerPlayerName18"),{},TEXT("kiko"),true,true});
        if(TestStep==3 || TestStep==5)Menu(ENightScreen::Network);
        if(TestStep==4)
        {
            for(auto& Member:Service->Party)Member.Skin=TEXT("sol");
            Service->Leader=TEXT("third");
        }
        if(TestStep==5){Service->Party.SetNum(1);Menu(ENightScreen::Play);}
        ++TestStep;
        PauseUntil=TestClock+1.35f;
        return;
    }
    if(Scenario==TEXT("host") && Match->Phase==ENightPhase::Room &&
       Match->Roster.Num()!=LastCrewSize && FParse::Param(FCommandLine::Get(),TEXT("NightCrewProof")))
    {
        const int Now=Match->Roster.Num();
        UE_LOG(LogTemp,Display,TEXT("Night crew size %d to %d. %d bots expected."),LastCrewSize,Now,NightRules::FieldSize-Now);
        Capture(*FString::Printf(TEXT("Crew_%d_%d"),LastCrewSize,Now));
        LastCrewSize=Now;
    }
    if(Match->Phase==ENightPhase::Countdown && FParse::Param(FCommandLine::Get(),TEXT("NightPreview")))
    {
        const double Span=NightRules::BoardingSeconds(Match->Practice);
        if(Match->LaunchAt>0 && ScorePhoto<3 && Span-Match->UntilLaunch()>(.12+ScorePhoto*.405)*Span)
        {
            ++ScorePhoto;
            Capture(*FString::Printf(TEXT("Preview%d"),ScorePhoto));
        }
    }
    if(Scenario==TEXT("signals") && Book->Temporary && TestStep>=3)
    {
        auto Require=[&](bool Pass,const TCHAR* Why)
        {
            if(Pass)return true;
            UE_LOG(LogTemp,Error,TEXT("Night signal failed at %d. %s"),ScorePhoto,Why);
            FPlatformMisc::RequestExitWithStatus(false,1);
            return false;
        };
        auto* H=Cast<ANightHUD>(GetHUD());
        auto KeyEvent=[&](FKey Key,EInputEvent Event=IE_Pressed)
        {
            FInputKeyEventArgs Args{};
            Args.Key=Key;
            Args.Event=Event;
            InputKey(Args);
        };
        auto Stroke=[&](FKey Key){KeyEvent(Key);KeyEvent(Key,IE_Released);};
        if(Match->Phase==ENightPhase::Countdown)
        {
            if(Match->LaunchAt<=0)return;
            const float Remain=Match->UntilLaunch();
            if(ScorePhoto==0 && Remain<7.5f)
            {
                if(!Require(Remain>6.9f && PointerFree && HasMark && H && H->Buttons.Num()>0,TEXT("eight-second input window")))return;
                Capture(TEXT("Suggested"));
                ++ScorePhoto;
            }
            if(ScorePhoto==1 && Remain<6.8f)
            {
                const auto* Box=H->Buttons.FindByPredicate([](const auto& Area){return Area.Name==TEXT("mark");});
                if(!Require(Box!=nullptr,TEXT("chart hit target")))return;
                const auto At=NightDestinations::Districts()[3].At;
                const FVector2D UV(.5+At.Y/NightRules::MapWidth,.5-At.X/NightRules::MapWidth);
                LastMouse=Box->Lo+(Box->Hi-Box->Lo)*UV;
                const bool Handled=PointerPress();
                Pointer(false);
                if(!Require(Handled && HasDrop && HasMark && (At-Mark).Size()<105.,TEXT("map coordinate projection")))return;
                Capture(TEXT("Selected"));
                // Three ticks can land in the same rendered frame.
                for(int I=0;I<3;++I)Stroke(EKeys::MouseScrollUp);
                ++ScorePhoto;
            }
            if(ScorePhoto==2 && Remain<6.16f)
            {
                const auto At=NightDestinations::Districts()[3].At;
                const auto& Chart=H->ChartView;
                const FVector2D UV(.5+At.Y/NightRules::MapWidth,.5-At.X/NightRules::MapWidth);
                if(!Require(FMath::Abs(Chart.Span-.5*NightRules::MapWidth)<.1 &&
                            Chart.Spot(UV).Equals(At,.1),TEXT("cursor fixed at 2x planning zoom")))return;
                LastMouse=Chart.Frame.Lo+(Chart.Frame.Hi-Chart.Frame.Lo)*UV;
                const auto Before=PreviousSignal;
                Stroke(EKeys::MiddleMouseButton);
                if(!Require(PreviousSignal>Before && (At-Mark).Size()<105.,TEXT("middle click on zoomed map")))return;
                Capture(TEXT("Zoomed"));
                ++ScorePhoto;
            }
            if(ScorePhoto==3 && Remain<5.4f)
            {
                for(int I=0;I<3;++I)Stroke(EKeys::MouseScrollDown);
                Invoke(TEXT("drop.reset"));
                if(!Require(!HasDrop && HasMark,TEXT("reset to district")))return;
                ++ScorePhoto;
            }
            if(ScorePhoto==4 && Remain<4.7f)
            {
                Signal(FVector2D(190200.,0.));
                if(!Require(HasDrop && ANightIsland::Height(Mark.X,Mark.Y)>0.,TEXT("water moved to dry land")))return;
                ++ScorePhoto;
            }
            if(ScorePhoto==5 && Remain<3.8f)
            {
                Signal(NightDestinations::Districts()[3].At);
                const auto Prior=Mark;
                ServerSignal(Match->RoundStamp()+1,FVector(1600.,1400.,0.),true,false);
                if(!Require((Prior-Mark).IsNearlyZero(),TEXT("reject stale round")))return;
                ++ScorePhoto;
            }
            if(ScorePhoto==6 && Remain<2.6f){Capture(TEXT("Boarding"));++ScorePhoto;}
        }
        else if(Match->Phase==ENightPhase::Drop && F)
        {
            if(ScorePhoto==7 && Match->Elapsed()>.4f)
            {
                const double Radius=(Mark-FVector2D(F->GetActorLocation())).Size();
                if(!Require(!PointerFree && HasMark && FMath::Abs(Radius-980.)<45.,TEXT("deploy beside confirmed pin")))return;
                Capture(TEXT("Launch"));
                // Camera manager caches a frame. Let the new view settle before a sight ping.
                SetControlRotation(FRotator(-30.,44.,0.f));
                ++ScorePhoto;
            }
            if(ScorePhoto==8 && Match->Elapsed()>1.f)
            {
                const auto Before=Mark;
                PingSight();
                if(!Require(HasMark && (Before-Mark).Size()>200.,TEXT("sight marker")))return;
                ++ScorePhoto;
            }
            if(ScorePhoto==9 && Match->Elapsed()>1.28f)
            {
                if(!Require(Signals.Contains(Book->PlayerId) && Time()-LastPingCue<1.f,TEXT("sight ping cue")))return;
                Capture(TEXT("PingFirst"));
                ++ScorePhoto;
            }
            if(ScorePhoto==10 && Match->Elapsed()>1.81f)
            {
                Capture(TEXT("Ping"));
                ++ScorePhoto;
            }
            if(ScorePhoto==11 && Match->Elapsed()>2.1f)
            {
                InputMap=true;Focus();Capture(TEXT("Map"));
                ++ScorePhoto;
            }
            if(ScorePhoto==12 && Match->Elapsed()>2.28f)
            {
                if(!Require(H && H->ChartView.Big && H->ChartView.Visible && H->ChartView.Pinned==0.,
                            TEXT("reset planning zoom after deployment")))return;
                const auto& Frame=H->ChartView.Frame;
                LastMouse=(Frame.Hi+Frame.Lo)*.5;
                for(int J=0;J<6;++J)Stroke(EKeys::MouseScrollUp);
                ScorePhoto=120;
                return;
            }
            if(ScorePhoto==120)
            {
                const auto& Chart=H->ChartView;
                const auto Before=PreviousSignal;
                LastMouse=(Chart.Frame.Hi+Chart.Frame.Lo)*.5;
                const auto Delta=(Chart.Frame.Hi-Chart.Frame.Lo)*FVector2D(.10,.05);
                KeyEvent(EKeys::LeftMouseButton);
                MovePointer(LastMouse+Delta*.4);
                MovePointer(LastMouse+Delta*.6);
                KeyEvent(EKeys::LeftMouseButton,IE_Released);
                if(!Require(PreviousSignal==Before && Chart.PinnedEye.Equals(Chart.Eye+FVector2D(.05,-.10)*Chart.Span,1.),
                            TEXT("drag chart without placing a mark")))return;
                ScorePhoto=13;
                return;
            }
            if(ScorePhoto==13 && Match->Elapsed()>2.57f)
            {
                LastMouse=(H->ChartView.Frame.Lo+H->ChartView.Frame.Hi)*.5;
                const auto Before=PreviousSignal;
                Stroke(EKeys::MiddleMouseButton);
                if(!Require(PreviousSignal>Before && Mark.Equals(H->ChartView.Eye,1.) &&
                            H->ChartView.Pinned>0.,TEXT("full map pin in flight")))return;
                LastMouse=H->ChartView.Frame.Lo-FVector2D(4.,4.);
                const double Span=H->ChartView.Pinned;
                Stroke(EKeys::MouseScrollUp);
                if(!Require(Span==H->ChartView.Pinned,TEXT("ignore wheel beyond chart border")))return;
                LastMouse=(H->ChartView.Frame.Lo+H->ChartView.Frame.Hi)*.5;
                KeyEvent(EKeys::LeftMouseButton);
                Stroke(EKeys::Escape);
                KeyEvent(EKeys::LeftMouseButton,IE_Released);
                if(!Require(!InputMap && !MouseHold && Drag.IsEmpty() && !PointerFree && Playing() &&
                            Modal==ENightPopup::None,TEXT("Esc closes chart during drag")))return;
                ++ScorePhoto;
            }
            if(ScorePhoto==14 && Match->Elapsed()>2.82f)
            {
                Signal(Mark,false,843.);
                if(!Require(Signals.Contains(Book->PlayerId) && Signals[Book->PlayerId].Above==843.,TEXT("roof marker height")))return;
                ++ScorePhoto;
            }
            if(ScorePhoto==15 && Match->Elapsed()>4.98f)
            {
                Capture(TEXT("PingQuiet"));
                ++ScorePhoto;
            }
            if(ScorePhoto==16 && Match->Elapsed()>5.15f)
            {
                if(!Require(H && H->ChartView.Visible && !H->ChartView.Big,TEXT("minimap visible")))return;
                KeyEvent(EKeys::T);
                const int PriorGun=F->Gun;
                LastMouse=(H->ChartView.Frame.Lo+H->ChartView.Frame.Hi)*.5;
                for(int J=0;J<3;++J)Stroke(EKeys::MouseScrollUp);
                if(!Require(MiniHeld && PointerFree && !Playing() && F->Gun==PriorGun,TEXT("hold minimap, no weapon cycling")))return;
                ++ScorePhoto;
            }
            if(ScorePhoto==17 && Match->Elapsed()>5.48f)
            {
                const auto& Chart=H->ChartView;
                if(!Require(Chart.Visible && !Chart.Big && Chart.Steps==3,TEXT("minimap zoom in")))return;
                const FVector2D UV(.61,.57);
                LastMouse=Chart.Frame.Lo+(Chart.Frame.Hi-Chart.Frame.Lo)*UV;
                const auto Before=PreviousSignal;
                Stroke(EKeys::MiddleMouseButton);
                if(!Require(PreviousSignal>Before && Mark.Equals(Chart.Eye+FVector2D(-.07,.11)*Chart.Span,1.),
                            TEXT("minimap world point")))return;
                Capture(TEXT("MiniZoom"));
                KeyEvent(EKeys::LeftMouseButton);
                MovePointer(LastMouse+(Chart.Frame.Hi-Chart.Frame.Lo)*.05);
                KeyEvent(EKeys::LeftMouseButton,IE_Released);
                if(!Require(Chart.PinnedEye.Equals(Chart.Eye+FVector2D(.05,-.05)*Chart.Span,1.),
                            TEXT("mini drag follows cursor")))return;
                ++ScorePhoto;
            }
            if(ScorePhoto==18 && Match->Elapsed()>5.86f)
            {
                const auto& Chart=H->ChartView;
                for(int J=0;J<3;++J)Stroke(EKeys::MouseScrollDown);
                KeyEvent(EKeys::T,IE_Released);
                if(!Require(!MiniHeld && !PointerFree && Playing() && Chart.Steps==0,TEXT("zoom out and release minimap")))return;
                KeyEvent(EKeys::T);
                Stroke(EKeys::Escape);
                KeyEvent(EKeys::T,IE_Released);
                if(!Require(!MiniHeld && !PointerFree && Playing() && Modal==ENightPopup::None,TEXT("Esc closes held minimap")))return;
                Invoke(TEXT("remove_mark"));
                if(!Require(!HasMark && Signals.IsEmpty(),TEXT("clear marker")))return;
                const FVector2D Start(-12000.,57000.);
                if(!Require(NightRules::GroundMarker(Start,Start+FVector2D(-3000.,4000.)) &&
                    !NightRules::GroundMarker(Start,Start+FVector2D(-3000.,4001.)) &&
                    NightRules::GroundMarker(Start,Start),TEXT("50 m ground badge boundary")))return;
                UE_LOG(LogTemp,Display,TEXT("Night signal verified eight-second map, placement, reset, water, deploy, sight ping, clear, cursor zoom, pan, Esc and middle click on both maps"));
                if(!FParse::Param(FCommandLine::Get(),TEXT("NightReportMute")))FPlatformMisc::RequestExit(false);
                else
                {
                    Position=98;
                    ResultTime=Time()-1.f;
                    Watch(1);
                    Menu(ENightScreen::Result);
                }
                ++ScorePhoto;
            }
            auto* Audio=GetWorld()->GetSubsystem<UNightSound>();
            if(ScorePhoto==19 && Match->Elapsed()>6.21f)
            {
                if(!Require(Audio->ReportSilent(),TEXT("match report mutes field mix")))return;
                Invoke(TEXT("spectate"));
                ++ScorePhoto;
            }
            if(ScorePhoto==20 && Match->Elapsed()>7.f)
            {
                if(!Require(Audio->ListeningToField(),TEXT("Watch restores field mix")))return;
                auto Press=[&](FKey Ch)
                {
                    FInputKeyEventArgs Args{};
                    Args.Key=Ch;
                    Args.Event=IE_Pressed;
                    InputKey(Args);
                    Args.Event=IE_Released;
                    InputKey(Args);
                    return Viewing();
                };
                auto* First=Viewing();
                auto* Next=Press(EKeys::D);
                if(!Require(Next && Next!=First && Press(EKeys::A)==First && Press(EKeys::Right)==Next &&
                    Press(EKeys::Left)==First,TEXT("spectator A/D and arrows agree")))return;
                Invoke(TEXT("back"));
                ++ScorePhoto;
            }
            if(ScorePhoto==21 && Match->Elapsed()>7.5f)
            {
                if(!Require(Audio->ReportSilent(),TEXT("back restores quiet report")))return;
                UE_LOG(LogTemp,Display,TEXT("Night report mix and spectator keys passed"));
                ++ScorePhoto;
                FPlatformMisc::RequestExit(false);
            }
        }
        return;
    }
    if(Scenario==TEXT("draws"))
    {
        if(!Greeted || !Book || TestClock<1.7f || TestClock<NextPhoto || TestStep<0)return;
        auto Bad=[&]()
        {
            UE_LOG(LogTemp,Error,TEXT("Draws failed step %d"),TestStep);
            TestStep=-1;
            FPlatformMisc::RequestExitWithStatus(false,7);
        };
        if(!Book->Temporary || !Book->Account.IsEmpty() || GetNetMode()!=NM_Standalone)return Bad();
        NextPhoto=TestClock+.72f;
        // Viewport requests capture the end of this frame, so change the
        // menu on the following tick, after the named frame was rendered.
        static const TCHAR* Labels[]={TEXT("FirstDraw"),TEXT("Trial"),TEXT("Empty"),TEXT("Owned"),TEXT("SecondDraw"),TEXT("Saved")};
        auto Tile=[this]()
        {
            auto* HUD=Cast<ANightHUD>(GetHUD());
            if(!HUD)return false;
            const auto* Draw=HUD->Buttons.FindByPredicate([](const FNightBox& B){return B.Name==TEXT("blend");});
            if(!Draw || Draw->Lo.Y<HUD->Size.Y*.75 || HUD->Target((Draw->Lo+Draw->Hi)*.5)!=Draw->Name)return false;
            int Kept=0;
            for(const auto& B:HUD->Buttons)if(B.Name.StartsWith(TEXT("wear.")))
            {
                if(B.Hi.X>=Draw->Lo.X || !FMath::IsNearlyEqual(B.Lo.Y,Draw->Lo.Y))return false;
                ++Kept;
            }
            if(Kept!=FMath::Min(Book->Available(true).Num(),8))return false;
            Invoke(HUD->Target((Draw->Lo+Draw->Hi)*.5));
            return Book->Selected==Book->Assigned();
        };
        const int Phase=TestStep/2;
        if(TestStep++%2==0 && Phase<int(UE_ARRAY_COUNT(Labels)))
        {
            Capture(Labels[Phase]);
            NextPhoto=TestClock+.13f;
            return;
        }
        switch(Phase)
        {
        case 0:
            ReviewKey=Book->Selected;
            if(Book->Assigned()!=ReviewKey || ReviewKey.IsEmpty() || Book->Available().Num()!=1 || !Tile() || !Tile())return Bad();
            for(const auto& K:UWardrobe::Starters())
            {
                Invoke(TEXT("wear.")+K);
                Step(-1);
                Step(1);
                if(Book->Selected!=ReviewKey)return Bad();
            }
            Invoke(TEXT("locker"));
            break;
        case 1:
            Invoke(TEXT("owned"));
            break;
        case 2:
            Invoke(TEXT("play"));
            Invoke(TEXT("blend"));
            if(Book->Selected!=ReviewKey || !Book->Reserve(TEXT("earned"),ReviewKey,100) ||
               !Book->Resolve(TEXT("earned"),1,100,8) || Book->Selected!=ReviewKey ||
               !Book->Find(ReviewKey)->Kept() || Book->Assigned()==ReviewKey)return Bad();
            RosterChanged();
            break;
        case 3:
            if(!Tile() || !Tile() || ReviewKey==Book->Selected)return Bad();
            break;
        case 4:
            {
                const FString Parked=Book->Selected;
                Invoke(TEXT("wear.")+ReviewKey);
                if(Book->Selected!=ReviewKey)return Bad();
                Invoke(TEXT("blend"));
                if(Book->Selected!=Parked || !Book->Reserve(TEXT("spent"),Parked,100) ||
                   !Book->Resolve(TEXT("spent"),9,100,3) || Book->Selected==Parked || Book->CanWear(Parked))return Bad();
                Invoke(TEXT("wear.")+Parked);
                if(Book->Selected==Parked)return Bad();
                Invoke(TEXT("locker"));
                Invoke(TEXT("owned"));
            }
            break;
        case 5:
            break;
        default:
            UE_LOG(LogTemp,Display,TEXT("Draws passed lobby, all portrait commands, draw lock, kept, parked, spent, history."));
            TestStep=-1;
            FPlatformMisc::RequestExit(false);
            break;
        }
        return;
    }
    if(Scenario==TEXT("practice")){TestPractice(Capture);return;}
    if(Scenario==TEXT("opening") && Greeted && Stage)
    {
        const int Shot=TestStep++;
        for(int I:{0,1,2,3,4,5,7,9,12,16,21,28,36,60})
            if(Shot==I)Capture(*FString::Printf(TEXT("Start%02d"),Shot));
        if(Shot>68)
        {
            bool Good=Book->SawOpening && !Stage->Changing && Stage->Hero->Rig &&
                Stage->Hero->Rig->Id==(Book->Selected.IsEmpty()?TEXT("sol"):Book->Selected);
            UE_LOG(LogTemp,Display,TEXT("Opening view %s first choice %s match %d"),
                Stage->Hero->Rig?*Stage->Hero->Rig->Id:TEXT("missing"),*Book->Selected,int(Good));
            FPlatformMisc::RequestExitWithStatus(false,Good?0:1);
        }
        return;
    }
    if(Scenario==TEXT("poster") && Book->Temporary && Greeted && Stage)
    {
        PrintStyle=TestStep/26;
        Stage->Poster(PrintStyle);
        if(TestStep%26==23)Capture(*FString::Printf(TEXT("Lobby%d"),PrintStyle));
        if(++TestStep>=6*26)FPlatformMisc::RequestExit(false);
        return;
    }
    if(Scenario==TEXT("footage") && Book->Temporary && Greeted)
    {
        FString Name;
        FParse::Value(FCommandLine::Get(),TEXT("NightSample="),Name);
        if(!UWardrobe::IsKey(Name)){FPlatformMisc::RequestExitWithStatus(false,1);return;}
        auto Base=FPaths::ProjectSavedDir()/TEXT("QA/Production")/Name;
        if(!TestStep)
        {
            FFileHelper::LoadFileToString(Book->PendingText,*(Base/TEXT("prompt.txt")));
            Forge->Review(Base);
            Invoke(TEXT("working"));
        }
        const bool WithRig=FParse::Param(FCommandLine::Get(),TEXT("NightFitting"));
        if(!Forge->Take || (WithRig && !Forge->SampleRig))
        {
            if(++TestStep>260)
            {
                UE_LOG(LogTemp,Error,TEXT("Missing footage or decoder timed out"));
                FPlatformMisc::RequestExitWithStatus(false,1);
            }
            return;
        }
        TestStep=FMath::Max(TestStep,1000);
        const int StepNo=TestStep++-1000;
        if(StepNo==8)Capture(TEXT("Side"));
        if(StepNo==27)Capture(TEXT("Next"));
        if(StepNo==36)Invoke(TEXT("viewtake.1"));
        if(StepNo==45)Capture(TEXT("Front"));
        if(StepNo==51)Invoke(TEXT("footage"));
        if(StepNo==54)Capture(TEXT("Stop"));
        if(StepNo==65)Capture(TEXT("Still"));
        if(StepNo==69)Invoke(TEXT("viewtake.0"));
        if(StepNo==75)Capture(TEXT("Model"));
        if(WithRig)
        {
            if(StepNo==79)Invoke(TEXT("inspect3d"));
            if(StepNo==95)Capture(TEXT("Inspect3D"));
            if(StepNo==98)Invoke(TEXT("fit.1"));
            if(StepNo==102)Capture(TEXT("Bones"));
            if(StepNo==104){Forge->Turn=98;Forge->Elevation=22;}
            if(StepNo==113)Capture(TEXT("SideBones"));
            if(StepNo==116)Invoke(TEXT("fit.2"));
            if(StepNo==122)Capture(TEXT("FitZones"));
            if(StepNo==124){Invoke(TEXT("fit.0"));Invoke(TEXT("resetfit"));Invoke(TEXT("spin"));}
            if(StepNo==150)Capture(TEXT("Spin"));
            if(StepNo==155)Invoke(TEXT("back"));
            if(StepNo==164)Capture(TEXT("Return"));
        }
        const int ViewStep=StepNo-(WithRig?173:84);
        if(ViewStep==0)Invoke(TEXT("watchtake"));
        if(ViewStep==3){Forge->Seek(0);Invoke(TEXT("prevframe"));}
        if(ViewStep==7)Capture(TEXT("First"));
        if(ViewStep==11){Forge->Seek(Forge->Frames()-1);Invoke(TEXT("nextframe"));}
        if(ViewStep==15)Capture(TEXT("Last"));
        if(ViewStep==19){Forge->Seek(Forge->Frames()/2-1);Invoke(TEXT("nextframe"));Invoke(TEXT("previewspeed"));}
        if(ViewStep==24)Capture(TEXT("Both"));
        if(ViewStep==33)Capture(TEXT("Held"));
        if(ViewStep==38)
        {
            if(!Forge->Screening || !Forge->TakePaused || Forge->Frame()!=Forge->Frames()/2 || Forge->Playback!=.5f)
            {
                UE_LOG(LogTemp,Error,TEXT("Scrubbing the paired take failed"));
                FPlatformMisc::RequestExitWithStatus(false,1);return;
            }
            Invoke(TEXT("footage"));
        }
        if(ViewStep==59)Capture(TEXT("Slow"));
        if(ViewStep==63){Invoke(TEXT("footage"));Invoke(TEXT("back"));}
        if(ViewStep==70)
        {
            if(!Forge->TakePaused || Forge->Camera!=2 || Forge->Studying || Forge->Screening)
            {
                UE_LOG(LogTemp,Error,TEXT("Take controls failed"));
                FPlatformMisc::RequestExitWithStatus(false,1);
            }
            else
            {
                UE_LOG(LogTemp,Display,TEXT("Production views completed"));
                FPlatformMisc::RequestExit(false);
            }
        }
        return;
    }
    if(Scenario==TEXT("podium"))
    {
        if(!Book->Temporary || !Greeted || !Stage || !Match->Island || !Match->Island->Ready() || Time()<7.)return;
        static TArray<FString> Cast;
        if(Cast.IsEmpty())
        {
            FString All;
            FParse::Value(FCommandLine::Get(),TEXT("NightRoster="),All);
            All.ParseIntoArray(Cast,TEXT("+"),true);
            if(Cast.IsEmpty())Cast={TEXT("sol"),TEXT("sumi"),TEXT("dash"),TEXT("kiko"),TEXT("kite")};
        }
        const int Tick=TestStep++%98;
        const int Index=(TestStep-1)/98;
        if(Index>=Cast.Num()){FPlatformMisc::RequestExit(false);return;}
        const auto& Key=Cast[Index];
        if(!Tick)
        {
            if(F){UnPossess();F->Destroy();}
            Match->Phase=ENightPhase::Results;
            Match->Champion=User;
            Match->ChampionName=ActorName();
            Match->ChampionSkin=ReviewKey=Key;
            if(Book->Find(Key))
            {
                if(!Book->CanWear(Key))Book->SetAssignment(Key,true);
                Book->Select(Key);
                const FString Token=FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
                if(!Book->Reserve(Token,Key,16) || !Book->Resolve(Token,1,16,3) || !Book->Find(Key)->Kept())
                {
                    UE_LOG(LogTemp,Error,TEXT("Night podium could not assign test trial"));
                    FPlatformMisc::RequestExitWithStatus(false,7);
                    return;
                }
            }
            Match->Alive=Position=1;
            Match->Field=FieldSize=NightRules::FieldSize;
            Match->Island->Show(true);
            Eliminations=3;
            Stage->Show(false);
            FRandomStream Seed(9164);
            FVector Feet=Match->Island->SafeAt(FVector2D(5130.,-4990.),290,Seed);
            if(FParse::Param(FCommandLine::Get(),TEXT("NightObstacle")))
                Feet=Match->Island->SafeAt(FVector2D(1900.*(Index%4)-3000,5800.),69,Seed);
            FActorSpawnParameters Args;
            Args.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            const double Altitude=Index%2?190.:0.;
            const FRotator Rotation(0,107.,0);
            F=GetWorld()->SpawnActor<ANightFighter>(Feet+FVector(0,0,89.+Altitude),Rotation,Args);
            F->Enter(User,ActorName(),Key,false,42,false);
            F->EquipRangePistol();
            F->Gliding=false;
            Possess(F);
            SetControlRotation(Rotation);
            Menu(ENightScreen::Result);
            F->Finish(1,TEXT(""));
            LookAt(F);
            UE_LOG(LogTemp,Display,TEXT("Night podium %s from %.2f, drop %.2f"),*Key,Altitude,F->EndDrop);
        }
        const double At=Tick<16?.055:Tick<47?(.055+.054*(Tick-16)):Tick<67?2.23:6.61;
        F->EndAt=F->Now()-float(At);
        if(Tick==40 || Tick==65 || Tick==96)
            Capture(*(Key+(Tick==40?TEXT("_Arc"):Tick==65?TEXT("_Pose"):TEXT("_End"))));
        return;
    }
    if(Scenario==TEXT("making") && Book->Temporary && Greeted)
    {
        const int Tick=TestStep++%19;
        const int Sample=(TestStep-1)/19;
        const TCHAR* Labels[]={TEXT("Prompt"),TEXT("Queue"),TEXT("Concept"),TEXT("Rig"),
                                TEXT("Shooting"),TEXT("Motion"),TEXT("Delivery"),TEXT("Lobby")};
        if(Sample>=UE_ARRAY_COUNT(Labels)){FPlatformMisc::RequestExit(false);return;}
        const FString Base=FPaths::ProjectSavedDir()/TEXT("QA/Making");
        if(!Tick)
        {
            const FString Label=Labels[Sample];
            if(!Sample)Invoke(TEXT("prompt"));
            else
            {
                if(Sample==1)
                {
                    Invoke(TEXT("back"));
                    FFileHelper::LoadFileToString(Book->PendingText,*(Base/TEXT("prompt.txt")));
                }
                Forge->Review(Base/Label);
                if(Sample==1)Invoke(TEXT("working"));
                if(Label==TEXT("Lobby"))Invoke(TEXT("back"));
            }
        }
        if(Tick==15)Capture(Labels[Sample]);
        return;
    }
    if(Scenario==TEXT("survey") && Stage && Stage->Camera)
    {
        static const TArray<FNightLook> List=FNightLook::Survey();
        static TWeakObjectPtr<ANightIsland> SurveyGround;
        static FNightStillLife StillLife;
        static const bool Objects=FParse::Param(FCommandLine::Get(),TEXT("NightStillLife")) &&
            FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) && GetNetMode()==NM_Standalone;
        if(TestStep==0)
        {
            Stage->Show(false);
            if(auto* H=GetHUD())H->bShowHUD=false;
            int Seed=0;
            auto* Game=GetWorld()->GetAuthGameMode<ANightMode>();
            if(Game && Game->Match && FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) &&
               GetNetMode()==NM_Standalone && FParse::Value(FCommandLine::Get(),TEXT("NightStocked="),Seed))
            {
                if(FParse::Param(FCommandLine::Get(),TEXT("NightPlain")))DisplayOptions.Current.Scenery=false;
                auto& Board=*Game->Match;
                Board.Phase=ENightPhase::Battle;
                Board.Match=TEXT("Overlook");
                Board.Seed=Seed;
                Board.BattleStart=Board.Started=NightRules::Now(GetWorld());
                SurveyGround=Board.Prepare(true);
                if(SurveyGround.IsValid())
                {
                    ANightChest::Place(*Game,*SurveyGround.Get(),Seed);
                    ANightChest::PlaceSunken(*Game,Seed);
                }
                if(SurveyGround.IsValid() && FParse::Param(FCommandLine::Get(),TEXT("NightBanks")))
                {
                    for(int K=0;K<NightBrooks::RunCount;++K)
                    {
                        const auto& Run=NightBrooks::Runs()[K];
                        const auto& Lake=NightBrooks::Lakes[K];
                        const FVector2D P=Lake.Center();
                        const double Depth=Lake.Level-ANightIsland::Height(P.X,P.Y);
                        int White=0,Drops=0,Still=0;
                        double Rise=0.,Last=1.e8;
                        bool InFall=false;
                        for(const auto& Row:Run.Rows)
                        {
                            const double Z=Row.Surface(ANightIsland::Height(Row.P.X,Row.P.Y),18.,0.);
                            Rise=FMath::Max(Rise,Z-Last);
                            Last=Z;
                            if(Row.Rapids()>.5)++White;
                            if(Row.Pool>.99 && ANightIsland::Height(Row.P.X,Row.P.Y)<Lake.Level)++Still;
                            if(Row.Fall>0. && !InFall)++Drops;
                            InFall=Row.Fall>0.;
                        }
                        UE_LOG(LogTemp,Display,TEXT("Lake %d depth %.1f cm, still %d, whitewater %d, falls %d, worst uphill step %.1f cm"),
                            K,Depth,Still,White,Drops,Rise);
                        if(Rise>5. || Depth<35. || Still<10 || !White || NightBrooks::BankDistance(P)>=0. ||
                           Drops!=(K==NightBrooks::Snow?2:K==NightBrooks::Wood?1:0))
                            FPlatformMisc::RequestExitWithStatus(false,12);
                    }
                    int Wet=0;
                    for(const auto& Room:SurveyGround->Architecture.Rooms)
                    {
                        const double Gap=NightBrooks::BankDistance(FVector2D(Room.Foot),350.);
                        if(Gap<0.)++Wet;
                        if(Gap<288.)UE_LOG(LogTemp,Display,TEXT("Bank socket %.1f %.1f gap %.1f"),Room.Foot.X,Room.Foot.Y,Gap);
                    }
                    UE_LOG(LogTemp,Display,TEXT("Bank survey %d wet of %d sockets"),Wet,SurveyGround->Architecture.Rooms.Num());
                    int Trees=0,WetTrees=0;
                    double Closest=1.e8;
                    for(const auto& Shape:SurveyGround->Obstacles)
                    {
                        if(!SurveyGround->Architecture.IsLive(Shape.Panel))continue;
                        const auto& Part=SurveyGround->Architecture.Panels[Shape.Panel];
                        if(!Part.Wild || Part.Type!=ENightPart::Timber)continue;
                        ++Trees;
                        const double Gap=NightBrooks::BankDistance(FVector2D(Shape.Center),500.)-Shape.Extent.Size2D();
                        if(Gap<0.)++WetTrees;
                        Closest=FMath::Min(Closest,Gap);
                    }
                    UE_LOG(LogTemp,Display,TEXT("Bank trees %d wet of %d trunks, minimum gap %.1f cm"),WetTrees,Trees,Closest);
                    if(Wet || WetTrees || !Trees)FPlatformMisc::RequestExitWithStatus(false,12);
                }
            }
            else SurveyGround=GetWorld()->SpawnActor<ANightIsland>();
            if(Game && SurveyGround.IsValid() && FParse::Param(FCommandLine::Get(),TEXT("NightLifts")) &&
               FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) && GetNetMode()==NM_Standalone)
                NightLines::Place(*Game);
            if(Objects && SurveyGround.IsValid())StillLife.Begin(*SurveyGround.Get());
        }
        static const bool Flying=FParse::Param(FCommandLine::Get(),TEXT("NightFly"));
        static const bool PanelStudy=FParse::Param(FCommandLine::Get(),TEXT("NightMaskProof"));
        // Drive a real camera rail from a Views sheet. This reuses the
        // motion lab's private frame pipe and never records a live player.
        static const bool Rail=FParse::Param(FCommandLine::Get(),TEXT("NightSurveyFilm"));
        if(Rail && TestStep==0)
        {
            const auto* Cmd=FCommandLine::Get();
            FString Tag;
            if(!Flying || !Book || !Book->Temporary || !FApp::CanEverRender() ||
               Filming || Timing || !FParse::Param(Cmd,TEXT("NightSandbox")) ||
               !FParse::Param(Cmd,TEXT("RenderOffscreen")) || GetNetMode()!=NM_Standalone ||
               !FParse::Param(Cmd,TEXT("NightPipe")) || !FParse::Value(Cmd,TEXT("NightOut="),Tag) ||
               !UWardrobe::IsKey(Tag) ||
               !NightFrames::Start(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Plates")/Tag)))
            {
                FPlatformMisc::RequestExitWithStatus(false,11);
                return;
            }
        }
        static const int PerView=[]()
        {
            int Frames=30;
            FParse::Value(FCommandLine::Get(),TEXT("NightStillFrames="),Frames);
            return FMath::Clamp(Frames,8,90);
        }();
        const int Settle=Flying?1:PerView;
        const int I=FMath::Max(0,TestStep-22)/Settle;
        if(I>=List.Num())
        {
            if(Rail && TestStep==List.Num()*Settle+24)
            {
                NightFrames::Finish();
                if(FParse::Param(FCommandLine::Get(),TEXT("DeterministicAudio")))GetWorld()->GetSubsystem<UNightSound>()->FinishBounce();
            }
            if(++TestStep>List.Num()*Settle+33)
            {
                if(Timing)NightFrameTimes(*Match,true);
                FPlatformMisc::RequestExit(false);
            }
            return;
        }
        const FNightLook& L=List[I];
        if(Objects)StillLife.TurnPassengers(float(I)/FMath::Max(1,List.Num()-1));
        if(TestStep==22 && SurveyGround.IsValid() && FParse::Param(FCommandLine::Get(),TEXT("NightFires")))
            FNightLook::InspectFires(*SurveyGround.Get());
        if(PanelStudy && TestStep>=22 && (TestStep-22)%Settle==0 && SurveyGround.IsValid())
            FNightLook::CompareSections(*SurveyGround.Get(),L.Label);
        static const bool FloorPlan=FParse::Param(FCommandLine::Get(),TEXT("NightFloorPlan")) &&
            FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) && FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"));
        if(FloorPlan && !PanelStudy && !Flying && GetNetMode()==NM_Standalone &&
            TestStep>=22 && (TestStep-22)%Settle==0 && SurveyGround.IsValid())
            FNightLook::FloorPlate(*SurveyGround.Get(),L.Label);
        if(L.Label==TEXT("Foyer"))
        {
            const FRotator Face(0,180.+.48*180./PI,0.);
            FVector Door=ANightIsland::At(1250*.69*cos(.48),1250*.69*sin(.48));
            Stage->Camera->SetActorLocationAndRotation(Door+FVector(0,0,141.)-Face.Vector()*221,Face+FRotator(-6,22,0));
        }
        else Stage->Camera->SetActorLocationAndRotation(Objects?StillLife.Aim(L.Label)+L.Eye:L.Eye,L.Aim);
        if(SurveyGround.IsValid())SurveyGround->PlantNear(Stage->Camera->GetActorLocation(),Stage->Camera->GetActorForwardVector(),Dt);
        auto* Lens=Stage->Camera->GetCameraComponent();
        Lens->SetFieldOfView(L.Lens);
        Lens->PostProcessSettings.AutoExposureBias=-.65f;
        Lens->PostProcessSettings.VignetteIntensity=.28;
        NightWeather::Grade(Lens->PostProcessSettings,Stage->Camera->GetActorLocation(),DisplayOptions.Current.BiomeColor);
        if(TestStep>=22 && (TestStep-22)%Settle==Settle-1)
        {
            if(Objects)StillLife.Study(L.Label);
            if(TimingRow>0)
            {
                const auto* Cap=IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"));
                UE_LOG(LogTemp,Display,TEXT("Night survey timing %s rows %d-%d cap %.2f"),
                    *L.Label,TimingRow-Settle+1,TimingRow,Cap?Cap->GetFloat():-1.f);
            }
            // Keep readbacks off the (timed) render thread. The film pipe
            // still requires its frames and refuses timing mode above.
            if(!Timing || !FParse::Param(FCommandLine::Get(),TEXT("NightNoFrames")))Capture(*L.Label);
        }
        ++TestStep;
        return;
    }
    if(TestStep==0 && TestClock>1.f && Greeted)
    {
        if(Scenario==TEXT("menu") && Book->Temporary && Book->Account.IsEmpty() && GetNetMode()==NM_Standalone &&
           FParse::Param(FCommandLine::Get(),TEXT("NightFullRail")))
        {
            // Exercise the maximum thumbnail row through local trial wins.
            for(int I=0;I<8;++I)
            {
                const FString Draw=Book->Assigned();
                const FString TestId=FString::Printf(TEXT("rail%d"),I);
                if(!Book->Draw() || !Book->Reserve(TestId,Draw,100) || !Book->Resolve(TestId,1,100,8))break;
            }
            UE_LOG(LogTemp,Display,TEXT("Night lobby thumbnails %d"),Book->Available(true).Num());
            RosterChanged();
        }
        FString Wear;
        if(FParse::Value(FCommandLine::Get(),TEXT("NightSkin="),Wear)){Book->Select(Wear);RosterChanged();}
        FString Share;
        if(FParse::Value(FCommandLine::Get(),TEXT("NightShare="),Share) && UNightBook::IsTrialKey(Share) && !UWardrobe::IsHouse(Share))
        {
            Book->Alias=IsHost()?TEXT("Reef"):TEXT("Lagoon");
            FString GuestName;
            if(FParse::Value(FCommandLine::Get(),TEXT("NightAlias="),GuestName))
                Book->Alias=UNightBook::Clean(GuestName,18);
            if(IFileManager::Get().FileExists(*UWardrobe::PathFor(Share)))
            {
                FString Label=TEXT("Guest");
                FParse::Value(FCommandLine::Get(),TEXT("NightShareTitle="),Label);
                Book->Publish(Share,Label.Replace(TEXT("_"),TEXT(" ")),TEXT("Test fixture"));
                Book->Select(Share);
                RosterChanged();
            }
        }
        TestStep++;
    }
    if(TestStep==1 && TestClock>2.)
    {
        Capture(TEXT("Menu"));
        TestStep++;
    }
    if(Scenario==TEXT("shatter") && TestStep>=2 && Book->Temporary && GetNetMode()==NM_Standalone)
    {
        if(!Stage || Stage->Changing)return;
        const int Frame=TestStep++-2;
        auto Verify=[&](const TCHAR* Name,bool Broken)
        {
            auto* Figure=Stage->Breakaway[0].Get();
            const bool Visible=Figure && !Figure->bHiddenInGame;
            if(Broken!=Visible || Stage->Hero->bHiddenInGame!=Broken ||
               (Broken && (!Frozen || Figure->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)) || Book->Committed())
            {
                UE_LOG(LogTemp,Error,TEXT("Fracture preview failed at %s frame %d"),Name,Frame);
                FPlatformMisc::RequestExitWithStatus(false,24);
                return;
            }
            Capture(Name);
        };
        switch(Frame)
        {
            case 0:Invoke(TEXT("studio"));Invoke(TEXT("group.2"));Invoke(TEXT("clip.fracture"));break;
            case 3:Scrub(.12f);break;
            case 12:Verify(TEXT("Before"),false);break;
            case 14:Invoke(TEXT("fracture.0"));break;
            case 23:Verify(TEXT("Cracks"),true);break;
            case 25:Invoke(TEXT("fracture.1"));break;
            case 34:Verify(TEXT("Split"),true);break;
            case 35:Invoke(TEXT("side"));break;
            case 41:Verify(TEXT("Side"),true);break;
            case 43:Invoke(TEXT("fracture.2"));break;
            case 52:Verify(TEXT("Scatter"),true);break;
            case 53:Scrub(.12f);break;
            case 59:Verify(TEXT("Backwards"),false);break;
            case 60:Invoke(TEXT("front"));Invoke(TEXT("fracture.1"));Invoke(TEXT("star.sumi"));break;
            case 71:Verify(TEXT("Octopus"),true);break;
            case 72:Invoke(TEXT("compare"));break;
            case 83:Verify(TEXT("Pair"),true);break;
            case 84:Invoke(TEXT("local"));Invoke(TEXT("zones"));break;
            case 91:Verify(TEXT("Zones"),false);break;
            case 93:Invoke(TEXT("zones"));Invoke(TEXT("star.dash"));Invoke(TEXT("fracture.0"));break;
            case 103:Verify(TEXT("Corgi"),true);break;
            case 104:Invoke(TEXT("home"));break;
            case 119:Verify(TEXT("Lobby"),false);break;
            case 120:UE_LOG(LogTemp,Display,TEXT("Fracture preview passed"));FPlatformMisc::RequestExit(false);break;
        }
        return;
    }
    if(Scenario==TEXT("finishes") && TestStep>=2 && Book->Temporary && GetNetMode()==NM_Standalone)
    {
        const int Frame=TestStep++-2;
        if(Frame==0)
        {
            Invoke(TEXT("studio"));
            Invoke(TEXT("group.1"));
            Invoke(TEXT("gun.2"));
            Invoke(TEXT("side"));
        }
        const int Step=Frame/32;
        if(Frame%32==1 && Step<=4)Invoke(FString::Printf(TEXT("finish.%d"),Step));
        if(Frame%32==25 && Step<=4)
        {
            if(!Stage || !Stage->Hero || Stage->Hero->PropTier()!=Step || StudioTier!=Step)
            {
                UE_LOG(LogTemp,Error,TEXT("Finish preview failed at tier %d"),Step);
                FPlatformMisc::RequestExitWithStatus(false,23);
                return;
            }
            Capture(NightRules::Rarity(Step));
        }
        if(Frame==161)Invoke(TEXT("clip.reload"));
        if(Frame==183)Capture(TEXT("Reload"));
        if(Frame==202)Invoke(TEXT("mallet"));
        if(Frame==222)Capture(TEXT("Mallet"));
        if(Frame>226)FPlatformMisc::RequestExit(false);
        return;
    }
    if(Scenario==TEXT("joints") && TestStep>=2)
    {
        const int Frame=TestStep++-2;
        if(Frame==0)
        {
            Invoke(TEXT("studio"));
            Invoke(TEXT("star.sumi"));
            Invoke(TEXT("group.1"));
            Invoke(TEXT("gun.1"));
            Invoke(TEXT("clip.fire_smg"));
            Invoke(TEXT("side"));
            Navigation(EKeys::J);
            Scrub(.39f);
        }
        if(!Stage || !Stage->Hero || Frame<13)return;
        auto CheckPanel=[&](bool Good)
        {
            if(Good)return;
            UE_LOG(LogTemp,Error,TEXT("Motion Lab gesture %d failed, picked %s pinned %s"),Frame,
                *NearestJoint.ToString(),*PinnedJoint.ToString());
            FPlatformMisc::RequestExitWithStatus(false,9);
        };
        if(Frame<24)
        {
            ProjectWorldLocationToScreen(Stage->Hero->Muzzle(),LastMouse,true);
            if(Frame==17)
            {
                CheckPanel(Joints && !Zones && NearestJoint=="Muzzle" && PointerPress());
                Pointer(false);
                CheckPanel(PinnedJoint=="Muzzle");
            }
        }
        else LastMouse=FVector2D(20.,600.);
        if(Frame==29)
        {
            Capture(TEXT("Muzzle"));
            CheckPanel(PinnedJoint=="Muzzle");
        }
        if(Frame==32)
        {
            const float At=StudioTime;
            Navigation(EKeys::Period);
            CheckPanel(Frozen && StudioTime>At);
        }
        if(Frame==41)
        {
            Invoke(TEXT("clip.carry_smg"));
            Scrub(.67f);
            Invoke(TEXT("front"));
        }
        if(Frame>=49 && Frame<=59)
        {
            ProjectWorldLocationToScreen(Stage->Hero->Center("head"),LastMouse,true);
            if(Frame==56)
            {
                CheckPanel(NearestJoint=="head" && PointerPress());
                Pointer(false);
                CheckPanel(PinnedJoint=="head");
            }
        }
        if(Frame==65)
        {
            ProjectWorldLocationToScreen(Stage->Hero->CenterMass(),LastMouse,true);
            CheckPanel(PointerPress() && Drag==TEXT("rotate"));
            LastMouse.X+=26;
            Pointer(false);
            CheckPanel(PinnedJoint=="head");
        }
        if(Frame==72)
        {
            Navigation(EKeys::B);
            CheckPanel(TwoUp);
        }
        if(Frame==82)
        {
            Capture(TEXT("Both"));
            CheckPanel(PinnedJoint=="head");
        }
        if(Frame==87)Navigation(EKeys::H);
        if(Frame==98)
        {
            CheckPanel(Zones && !Joints && PinnedJoint.IsNone());
            Capture(TEXT("Zones"));
        }
        if(Frame==105)
        {
            Navigation(EKeys::J);
            CheckPanel(!Zones && Joints);
            Navigation(EKeys::F);
        }
        if(Frame==117)Capture(TEXT("Wide"));
        if(Frame==124)
        {
            Invoke(TEXT("play"));
            CheckPanel(!Zones && !Joints && !FullStage && PinnedJoint.IsNone());
            UE_LOG(LogTemp,Display,TEXT("Motion Lab controls passed"));
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if(Scenario==TEXT("probe") && TestStep>=2)
    {
        // Quiet, off-screen replay. Project into a real game viewport and
        // leave enough frames for the turntable pose and camera to settle.
        const int Shot=(TestStep-2)/25;
        const int Frame=(TestStep++-2)%25;
        if(Shot>=5){FPlatformMisc::RequestExit(false);return;}
        if(Frame==0)
        {
            if(!Shot)
            {
                Invoke(TEXT("studio"));
                Invoke(TEXT("zones"));
                Invoke(TEXT("front"));
                Invoke(TEXT("clip.idle"));
                Scrub(.3f);
            }
            if(Shot==1)Invoke(TEXT("probe_next"));
            if(Shot==2){Invoke(TEXT("probe_next"));Invoke(TEXT("compare"));}
            if(Shot==3){Invoke(TEXT("probe_next"));Invoke(TEXT("fullstage"));}
            if(Shot==4){Invoke(TEXT("probe_next"));Invoke(TEXT("side"));}
        }
        UPerformer* Target=Shot>=2 && Stage && Stage->Twin && TwoUp?Stage->Twin.Get():Stage?Stage->Hero.Get():nullptr;
        if(!Target || !Target->Rig || Frame<8)return;
        const auto& Rig=*Target->Rig;
        FVector Aim=Target->CenterMass();
        if(Shot==1 || Shot==3)Aim=Target->Center(TEXT("head"))+FVector(0,0,Rig.Dimensions.Z*(Rig.IsHuman()?.046f:.037f));
        ProjectWorldLocationToScreen(Aim,LastMouse);
        if(Frame==22)
        {
            const TCHAR* Labels[]={TEXT("Body"),TEXT("Head"),TEXT("Compare"),TEXT("FullHead"),TEXT("Side")};
            Capture(Labels[Shot]);
        }
        return;
    }
    if(Scenario==TEXT("forge") && TestStep>=2)
    {
        if(TestClock<2.4f+.86f*(TestStep-2))return;
        switch(TestStep++)
        {
            case 2:
                if(Forge && Book && Book->Pending.IsEmpty() && !Book->Temporary &&
                   FParse::Param(FCommandLine::Get(),TEXT("NightSubmit")) &&
                   !Book->Skins.ContainsByPredicate([](const FNightSkin& Skin){return !UWardrobe::IsHouse(Skin.Key);}))
                {
                    FString Profile,Value;
                    // An explicit development profile with its own request
                    // file. Keep ordinary lockers out of automated tests.
                    if(!FParse::Value(FCommandLine::Get(),TEXT("NightProfile="),Profile) ||
                       !UWardrobe::IsKey(Profile) || !Profile.StartsWith(TEXT("study_")) ||
                       !FFileHelper::LoadFileToString(Value,*(FPaths::ProjectSavedDir()/TEXT("QA/Production")/Profile/TEXT("prompt.txt"))))
                    {
                        FPlatformMisc::RequestExitWithStatus(false,1);
                        return;
                    }
                    Value=UNightBook::Clean(Value,240);
                    Invoke(TEXT("prompt"));
                    for(const TCHAR Letter:Value)Text(Letter);
                    if(Draft!=Value || Draft.Len()<3){FPlatformMisc::RequestExitWithStatus(false,1);return;}
                    SubmitDraft=true;
                }
                break;
            case 3:Capture(TEXT("Idea"));break;
            case 4:
                // A damaged delivery can restore its text for the player to
                // edit. A collection-only run must never resubmit this draft.
                if(SubmitDraft && !Draft.IsEmpty() && FParse::Param(FCommandLine::Get(),TEXT("NightSubmit")))
                {
                    Invoke(TEXT("make"));
                    if(Book->Pending.IsEmpty()){FPlatformMisc::RequestExitWithStatus(false,1);return;}
                    UE_LOG(LogTemp,Display,TEXT("Night submitted %s from the character prompt"),*Book->Pending);
                }
                break;
            case 6:Capture(TEXT("Submitted"));break;
            case 9:
                UE_LOG(LogTemp,Display,TEXT("Night job %s state %s / %s in %s"),*Forge->Key,*Forge->Line,*Forge->Error,*Book->Location());
                Invoke(TEXT("locker"));
                break;
            case 10:Capture(TEXT("Locker"));break;
            case 12:Invoke(TEXT("studio"));break;
            case 14:Capture(TEXT("Lab"));break;
            case 15:
            {
                FString Expected;
                if(FParse::Value(FCommandLine::Get(),TEXT("NightExpectSkin="),Expected))
                {
                    const auto* Found=Book->Find(Expected);
                    const bool Ok=Found && Found->Available() && Book->Selected==Expected &&
                        Book->Pending.IsEmpty() && Forge->Key.IsEmpty() && Forge->Error.IsEmpty();
                    UE_LOG(LogTemp,Display,TEXT("Night delivery %s %s"),*Expected,Ok?TEXT("passed"):TEXT("FAILED"));
                    FPlatformMisc::RequestExitWithStatus(false,Ok?0:1);
                }
                else FPlatformMisc::RequestExit(false);
                break;
            }
            default:break;
        }
        return;
    }
    if(Scenario==TEXT("catwalk") && TestStep>=2)
    {
        const int I=(TestStep-2)/37;
        if(I>=5){FPlatformMisc::RequestExit(false);return;}
        const FString Key=UWardrobe::HouseSkins()[I];
        if((TestStep-2)%37==0)Invoke(TEXT("wear.")+Key);
        if((TestStep-2)%37==34)Capture(*Key);
        TestStep++;
        return;
    }
    if(Scenario==TEXT("ui") && TestStep>=2)
    {
        if(TestClock<2.36f+.54f*(TestStep-2))return;
        switch(TestStep++)
        {
            case 2:Invoke(TEXT("prompt"));break;
            case 3:Capture(TEXT("Prompt"));break;
            case 4:Draft=TEXT("An orange octopus with turquoise eyes, sunset freckles and a sailor cap.");break;
            case 5:Capture(TEXT("Description"));break;
            case 6:Invoke(TEXT("back"));Invoke(TEXT("locker"));break;
            case 7:Capture(TEXT("Locker"));break;
            case 8:Invoke(TEXT("wear.sumi"));Invoke(TEXT("studio"));break;
            case 9:Capture(TEXT("Lab"));break;
            case 10:Invoke(TEXT("compare"));Invoke(TEXT("group.1"));Invoke(TEXT("gun.1"));break;
            case 11:Capture(TEXT("Compare"));break;
            case 12:Invoke(TEXT("star.kiko"));Invoke(TEXT("clip.drive"));Scrub(.321f);break;
            case 13:Capture(TEXT("Drive"));break;
            case 14:Invoke(TEXT("lan"));break;
            case 15:Capture(TEXT("Join"));break;
            case 16:Invoke(TEXT("help"));break;
            case 17:Capture(TEXT("Help"));break;
            case 18:
                Invoke(TEXT("options"));
                if(FParse::Param(FCommandLine::Get(),TEXT("NightManualSlide")))Invoke(TEXT("slopes"));
                break;
            case 19:Capture(TEXT("Options"));break;
            case 20:Invoke(TEXT("rename"));break;
            case 21:Capture(TEXT("Name"));break;
            case 22:Invoke(TEXT("close"));Invoke(TEXT("play"));break;
            case 23:Capture(TEXT("Back"));break;
            case 24:Invoke(TEXT("options"));Invoke(TEXT("video"));break;
            case 25:Capture(TEXT("Display"));break;
            case 26:
                Invoke(TEXT("video.mode.1"));
                Invoke(TEXT("video.rate.next"));
                Invoke(TEXT("video.scale.prev"));
                Invoke(TEXT("video.volume"));
                Invoke(TEXT("video.shafts"));
                Invoke(TEXT("video.lamps"));
                Invoke(TEXT("video.flecks"));
                Invoke(TEXT("video.trails"));
                Invoke(TEXT("video.biome"));
                Invoke(TEXT("video.quality.prev"));
                Invoke(TEXT("video.counter"));
                Invoke(TEXT("video.sync"));
                break;
            case 27:Capture(TEXT("Borderless"));break;
            case 28:
                Invoke(TEXT("video.mode.0"));
                Invoke(TEXT("video.apply"));
                break;
            case 29:Capture(TEXT("Confirm"));break;
            case 30:Invoke(TEXT("video.undo"));break;
            case 31:Capture(TEXT("Reset"));break;
            default:FPlatformMisc::RequestExit(false);
        }
        return;
    }
    static bool SentRetry=false;
    // Drop the last network guest during boarding or after possession.
    // Pause no other process and settle through the regular travel path.
    if(!DepartAt.IsEmpty() && (Scenario==TEXT("host") || Scenario==TEXT("guest")))
    {
        const bool Early=DepartAt==TEXT("board");
        if(Leaving)
        {
            if(TestStep==144)return;
            if((Early && Match->Phase==ENightPhase::Countdown && Match->Elapsed()>.45f) ||
               (!Early && Match->Phase==ENightPhase::Drop && Match->Elapsed()>2.f && Book->Committed()))
            {
                UE_LOG(LogTemp,Display,TEXT("Night leaving %s with reservation %d"),*DepartAt,int(Book->Committed()));
                TestStep=144;
                if(Early)ExitRoom();
                else {Invoke(TEXT("leave"));Invoke(TEXT("quitround"));}
                return;
            }
        }
        else if(Early && !SentRetry && TestStep>=3 && Match->Phase==ENightPhase::Room)
        {
            int Expected=3;
            FParse::Value(FCommandLine::Get(),TEXT("NightCrew="),Expected);
            if(Match->Roster.Num()!=Expected-1)return;
            if(auto* GM=GetWorld()->GetAuthGameMode<ANightMode>(); GM &&
                (!GM->Items.IsEmpty() || !GM->Fighters.IsEmpty() || (GM->Match->Island && GM->Match->Island->Open)))
            {
                UE_LOG(LogTemp,Error,TEXT("Aborted boarding left a live field"));
                FPlatformMisc::RequestExitWithStatus(false,8);
                return;
            }
            if(Book->Committed() || Book->Games>0)
            {
                UE_LOG(LogTemp,Error,TEXT("Charged for an aborted deployment"));
                FPlatformMisc::RequestExitWithStatus(false,8);
                return;
            }
            SentRetry=true;
            UE_LOG(LogTemp,Display,TEXT("Night boarding restored, retrying"));
            TestStep=2;
            return;
        }
    }
    // Keep all clients connected for a second trial. Pick other people's
    // failed trials through the regular Blender. A champion keeps wearing
    // the winning skin to check that a later loss does not revoke it.
    if((Scenario==TEXT("host") || Scenario==TEXT("guest")) && FParse::Param(FCommandLine::Get(),TEXT("NightEncore")))
    {
        if(TestStep==140)
        {
            // Room replication and the reliable player reset arrive on
            // separate actor channels. Press B only once the player's own
            // menu is accepting room input. Results still eats that key.
            if(Match->Phase!=ENightPhase::Room || NeedLobby || TestClock<PauseUntil)return;
            if(Screen!=ENightScreen::Room)
            {
                UE_LOG(LogTemp,Display,TEXT("Night awaiting room controls on page %d"),int(Screen));
                return;
            }
            if(Book->Results.IsEmpty() || Book->Committed()) {FPlatformMisc::RequestExitWithStatus(false,7);return;}
            const auto& Last=Book->Results[0];
            if(Last.Place!=1)
            {
                Invoke(TEXT("blend"));
            }
            const auto* Item=Book->Find(Book->Selected);
            if(!Item || (Last.Place==1?(!Item->Kept() || Last.Skin!=Book->Selected):
                (Book->Assigned()!=Book->Selected || Last.Skin==Book->Selected)))
            {
                UE_LOG(LogTemp,Error,TEXT("Invalid Blender assignment on page %d after #%d with %d draws, right %d, same %d"),
                    int(Screen),int(Last.Place),Book->Pool().Num(),Item?int(Item->Right):-1,int(Last.Skin==Book->Selected));
                FPlatformMisc::RequestExitWithStatus(false,7);
                return;
            }
            UE_LOG(LogTemp,Display,TEXT("Night encore %s %s %d"),*Book->Selected,*Item->Title,int(Item->Right));
            TestTarget.Reset();TestCache.Reset();Outing=FNightOuting{};ScorePhoto=SavedTake=0;
            NextPhoto=SelectIn=0;LastTrigger=-1;CrewPhoto=false;
            TestStep=141;PauseUntil=TestClock+.8;
            return;
        }
        if(TestStep==141)
        {
            const auto* Seat=Match->FindSeat(Book->PlayerId);
            if(!Seat || Seat->Skin!=Book->Selected || Seat->SkinTitle!=Book->Title(Book->Selected) || TestClock<PauseUntil)return;
            Capture(TEXT("Encore"));
            TestStep=2;
            return;
        }
        // The reliable ClientResult can precede the state replication.
        // The host may also return to the room between two guest ticks.
        // A guest waits on its recorded placement, not the host's clock.
        const bool InRecap=Match->Phase==ENightPhase::Results && Position>0;
        const bool Next=IsHost()?(InRecap && Match->Elapsed()>1.4f):
            (InRecap || Match->Phase==ENightPhase::Room);
        if(!EncoreClaimed && Book->Games==1 && Next)
        {
            EncoreClaimed=true;
            TestStep=140;
            PauseUntil=TestClock+.8;
            if(IsHost())Invoke(TEXT("home"));
            return;
        }
    }
    // Switch off while a real upload is in flight. The observer has already
    // requested this skin when it leaves and re-enters the room's manifest.
    if(Scenario==TEXT("guest") && TestStep>0 && TestStep<=2 && FParse::Param(FCommandLine::Get(),TEXT("NightSwapTest")))
    {
        if(PauseUntil==0 && Sending.Total>0 && Sending.Offset>=Sending.Total/3)
        {
            UE_LOG(LogTemp,Display,TEXT("Night change mid-upload %d of %d"),Sending.Offset,Sending.Total);
            Book->Select(TEXT("sol"));
            RosterChanged();
            PauseUntil=TestClock+1.3f;
        }
        if(PauseUntil>=0)
        {
            if(PauseUntil==0 || TestClock<PauseUntil)return;
            FString Share;
            if(FParse::Value(FCommandLine::Get(),TEXT("NightShare="),Share))Book->Select(Share);
            RosterChanged();
            UE_LOG(LogTemp,Display,TEXT("Night resumed original selection"));
            PauseUntil=-1;
        }
    }
    if(Scenario==TEXT("host") && TestStep==2 && FParse::Param(FCommandLine::Get(),TEXT("NightCrewProof")))
    {
        int Count=2;
        FParse::Value(FCommandLine::Get(),TEXT("NightCrew="),Count);
        if(Match->Roster.Num()>=Count)
        {
            const bool Active=Match->Roster.ContainsByPredicate([](const FNightSeat& S){return S.SyncPercent>6 && S.SyncPercent<94;});
            if(Active && !SyncPhoto && !FScreenshotRequest::IsScreenshotRequested()){SyncPhoto=true;Capture(TEXT("Sync"));}
            if(ReadyToStart() && !CrewPhoto)
            {
                CrewPhoto=true;
                Capture(TEXT("Crew"));
                PauseUntil=TestClock+.38f;
            }
            if(TestClock<PauseUntil)return;
        }
    }
    if(TestStep==2 && TestClock>3.f)
    {
        if(Scenario==TEXT("menu")){FPlatformMisc::RequestExit(false);return;}
        if(Scenario==TEXT("sights") && Book->Temporary && GetNetMode()==NM_Standalone &&
           FParse::Param(FCommandLine::Get(),TEXT("NightReclaim")))
        {
            // A previous legitimate loss followed by the normal fresh assignment.
            Book->SetAssignment(TEXT("sumi"),true);
            const FString Previous=FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
            if(!Book->Reserve(Previous,TEXT("sumi"),100) || !Book->Resolve(Previous,17,100,2))
            {
                UE_LOG(LogTemp,Error,TEXT("Reclaim fixture did not settle"));
                FPlatformMisc::RequestExitWithStatus(false,7);
                return;
            }
            Book->SetAssignment(TEXT("sol"),true);
            RosterChanged();
        }
        int Crew=2;
        FParse::Value(FCommandLine::Get(),TEXT("NightCrew="),Crew);
        if(DepartAt==TEXT("board") && !Leaving && Match->Roster.Num()==Crew-1 && SentRetry)Crew--;
        if(Scenario==TEXT("host") && (Match->Roster.Num()<FMath::Clamp(Crew,2,NightRules::HumanSlots) || !ReadyToStart()))return;
        if(Scenario==TEXT("guest") && !Match->FindSeat(Book->PlayerId))return;
        if(IsHost() && Book->Temporary && FParse::Param(FCommandLine::Get(),TEXT("NightCrewHunt")))
        {
            auto* GM=GetWorld()->GetAuthGameMode<ANightMode>();
            for(ANightPilot* P:GM->Pilots)P->SquadId=1;
            GM->Roster();
        }
        Ready();
        TestStep++;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightCrewRamp")) && Book->Temporary &&
       FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) && (Scenario==TEXT("host") || Scenario==TEXT("guest")))
    {
        if(F && Match->Phase==ENightPhase::Battle && Match->Island)
            NightRampCrew(*this,*F,*Match->Island,IsHost(),Capture);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightCrewHunt")) && Book->Temporary &&
        (Scenario==TEXT("host") || Scenario==TEXT("guest")))
    {
        static double FinishAt=0;
        if(FinishAt>0)
        {
            if(FPlatformTime::Seconds()>=FinishAt)FPlatformMisc::RequestExit(false);
            return;
        }
        if(!F || Match->Phase!=ENightPhase::Battle || Match->Roster.Num()!=2)return;
        const bool Server=IsHost();
        auto* GM=GetWorld()->GetAuthGameMode<ANightMode>();
        if(FParse::Param(FCommandLine::Get(),TEXT("NightDriveHarvest")) && FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))
        {
            if(Match->Island && Match->Squad(Match->Roster[0].User,Match->Roster[1].User))
                NightDriveHarvestCrew(*this,*F,*Match,GM,FinishAt,Capture);
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("NightCrewWaters")) && FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))
        {
            if(Match->Squad(Match->Roster[0].User,Match->Roster[1].User))NightWaterCrew(*this,*F,GM,FinishAt,Capture);
            return;
        }
        static const bool Chain=FParse::Param(FCommandLine::Get(),TEXT("NightCrewChain"));
        static float Begin=-1,Launch=-1,Clear=-1,Win=-1;
        static bool Tossed=false,Protected=false,Attacking=false,AskedForPrize=false,Air=false;
        static int Job=6;
        FParse::Value(FCommandLine::Get(),TEXT("NightPost="),Job);
        auto Fail=[](const TCHAR* Why)
        {
            UE_LOG(LogTemp,Error,TEXT("Hunt crew failed %s"),Why);
            FPlatformMisc::RequestExitWithStatus(false,21);
        };
        if(Begin<0)
        {
            if(Match->Guardians.Num()!=3 || Match->DishSites.Num()!=8 || !Match->Squad(Match->Roster[0].User,Match->Roster[1].User))return;
            Begin=Time();
            UE_LOG(LogTemp,Display,TEXT("Hunt crew roster three bosses eight dishes team=%d alive=%d"),int(Match->Roster[0].Team),Match->Alive);
            if(Server)
            {
                // Give the pair a fixed combat loadout. Leave contestants and AI active.
                for(ANightPilot* P:GM->Pilots)
                {
                    auto* Hero=P->Fighter();
                    Hero->Gliding=false;
                    Hero->GetCharacterMovement()->StopMovementImmediately();
                    Hero->GetCharacterMovement()->GravityScale=1.31;
                    Hero->SetActorLocation(ANightIsland::At(7521,264+(Hero==F?245:0),100),false,nullptr,ETeleportType::TeleportPhysics);
                    Hero->Health=100;Hero->Shield=100;
                    Hero->Gun=NightRules::Rifle;Hero->Mallet=false;
                    auto& Gun=Hero->Gear[Hero->Gun];
                    Gun.Equipped=true;Gun.Tier=4;Gun.Loaded=Hero->WeaponStats().Magazine;Gun.Spare=300;
                    if(Chain && Hero!=F)
                    {
                        auto& Sidearm=Hero->Gear[NightRules::Pistol];
                        Sidearm.Equipped=true;Sidearm.Loaded=NightRules::Gun(NightRules::Pistol).Magazine;
                        Hero->Shield=50;
                        if(!GM->TestParcel(ANightIsland::At(7571,264,3),NightRules::Armor))return Fail(TEXT("shell spawn"));
                    }
                    if(Hero!=F)Hero->FruitBag={FNightFruit::BounceFlag+16,FNightFruit::BounceFlag+32,FNightFruit::BounceFlag+48};
                    Hero->SyncStacks();
                    Hero->ForceNetUpdate();
                }
            }
        }
        if(Time()-Begin>65)return Fail(TEXT("deadline"));
        if(Launch<0)
        {
            SetControlRotation(FRotator(-80,0,0));
            if(Chain && !Server)NightGuestChain(*this,*F,Time()-Begin,Capture);
            else if(!Server && !Tossed && F->SupplyAt(4)==-3 && Time()-Begin>1.8f)
            {
                auto Tap=[&](FKey K)
                {
                    FInputKeyEventArgs Args{};
                    Args.Key=K;Args.Event=IE_Pressed;Args.AmountDepressed=1;InputKey(Args);
                    Args.Event=IE_Released;Args.AmountDepressed=0;InputKey(Args);
                };
                Tap(EKeys::Five);
                Tap(EKeys::LeftMouseButton);
                Tossed=true;
                UE_LOG(LogTemp,Display,TEXT("Hunt crew guest threw"));
            }
            if(F->CableJump && !Protected)
            {
                Protected=true;
                UE_LOG(LogTemp,Display,TEXT("Hunt crew launch hp=%d shield=%d"),F->Health,F->Shield);
                Capture(TEXT("Launch"));
            }
            if(!Protected || F->CableJump || !F->GetCharacterMovement()->IsMovingOnGround())return;
            if(Chain)
            {
                auto* Guest=F;
                if(Server)for(ANightPilot* P:GM->Pilots)if(P!=this)Guest=P->Fighter();
                if(!Guest || Guest->CableJump || !Guest->GetCharacterMovement()->IsMovingOnGround())return;
                const double Travel=FVector::Dist2D(Guest->GetActorLocation(),FVector(7521,264,0))*.01;
                if(Guest->HoldingSupply() || Guest->Shells || Guest->FruitBag.Num() || Guest->Performance.Shots ||
                   Travel<60 || Guest->Shield!=100 || Guest->Health!=100)return Fail(TEXT("chain or shell"));
                UE_LOG(LogTemp,Display,TEXT("Hunt crew chain landed metres=%.2f shield=%d"),Travel,Guest->Shield);
            }
            if(F->Health!=100 || F->Shield!=100 || (!Server && !Chain && F->SupplyAt(4)!=-2))return Fail(TEXT("launch damage or count"));
            Launch=Time();
            if(!Server)SetGun(F->Gear[NightRules::Rifle].Key());
            UE_LOG(LogTemp,Display,TEXT("Hunt crew landed hp=%d berries=%d"),F->Health,F->FruitBag.Num());
        }
        if(Server && Clear<0 && Time()-Launch>1.5f)
        {
            if(!GM->Encounters)return Fail(TEXT("no encounter"));
            for(auto& Site:GM->Encounters->Sites)if(Site->Id==Job)
            {
                for(ANightPilot* P:GM->Pilots)
                {
                    auto* Hero=P->Fighter();
                    const FVector Point=Site->Home+FVector(Hero==F?-1450:1350,Hero==F?0:275,0);
                    Hero->SetActorLocation(ANightIsland::At(Point.X,Point.Y,100),false,nullptr,ETeleportType::TeleportPhysics);
                    Hero->GetCharacterMovement()->StopMovementImmediately();
                    Hero->ForceNetUpdate();
                }
                Clear=Time();
            }
            if(Clear<0)return Fail(TEXT("missing draw"));
            if(Job<6)return;
            const float Close=NightRules::Tide(0,Match->Seed).UntilClosed;
            Match->BattleStart=float(Match->GetServerWorldTimeSeconds())-(Close-2.f)/Match->Tempo;
            Match->ForceNetUpdate();
        }
        if(Match->Guardians.Num()!=(Job>=6?5:3))return;
        ANightFighter* B=nullptr;
        for(ANightFighter* A:Match->Guardians)if(IsValid(A) && A->Guardian==Job)B=A;
        if(!B)return;
        if(B->Arriving)
        {
            SetControlRotation((B->GetActorLocation()-F->AimOrigin()).Rotation());
            if(Match->Circle().Stage<2)return;
            if(!Air)
            {
                Air=true;
                UE_LOG(LogTemp,Display,TEXT("Hunt crew descent stage=%d hp=%d"),Match->Circle().Stage,B->Health);
                Capture(TEXT("Approach"));
            }
            return;
        }
        if(Job<6 && (Time()-Launch<1.5f || FVector::Dist2D(B->GetActorLocation(),F->GetActorLocation())>5000))return;
        if(Job>=6 && (!Air || Match->Circle().Stage<2))return Fail(TEXT("arrival"));
        if(B->Alive())
        {
            if(!B->Body->Rig)return;
            const FVector Eye=F->CameraPoint(F->Sight(),F->LocalZoom);
            SetControlRotation((B->Body->CenterMass()-Eye).Rotation());
            if(!Attacking)
            {
                ServerControls(true,false,false,false);
                ServerAttack(true);
                Attacking=true;
                UE_LOG(LogTemp,Display,TEXT("Hunt crew firing hp=%d"),B->Health);
            }
            if(!F->Gear[NightRules::Rifle].Loaded && F->ReloadAt<0)
                ServerAction(NightKeys::Reload,0);
            return;
        }
        if(Attacking)
        {
            ServerAttack(false);
            ServerControls(false,false,false,false);
            Attacking=false;
            UE_LOG(LogTemp,Display,TEXT("Hunt crew down alive=%d"),Match->Alive);
            if(Server)
            {
                for(ANightPilot* P:GM->Pilots)
                {
                    auto* Hero=P->Fighter();
                    UE_LOG(LogTemp,Display,TEXT("Hunt crew contribution shots=%d damage=%d"),Hero->Performance.Shots,Hero->Performance.Damage);
                    if(!Hero->Performance.Damage)return Fail(TEXT("no contribution"));
                }
            }
        }
        if(!Server && !B->PrizeTaken)
        {
            const auto Dir=B->GetActorLocation()-F->GetActorLocation();
            SetControlRotation(Dir.Rotation());
            // Keep a reproducible guest view of both drops, from across
            // the fight and just before the server accepts the shared claim.
            static int PrizeViews=0;
            static double DefeatedAt=0.;
            if(FApp::CanEverRender() && !AskedForPrize)
            {
                if(!PrizeViews){DefeatedAt=Time();PrizeViews=1;}
                if(Time()-DefeatedAt<.42f)return;
                if(PrizeViews==1){Capture(TEXT("RewardWide"));++PrizeViews;}
                if(PrizeViews==2 && Dir.Size2D()<490){Capture(TEXT("RewardNear"));++PrizeViews;}
                if(PrizeViews==3 && F->NearbyPrize()==Job)
                {
                    Capture(TEXT("RewardReach"));
                    ++PrizeViews;
                    return;
                }
            }
            if(Dir.Size2D()>150)F->AddMovementInput(Dir.GetSafeNormal2D(),1,true);
            if(F->NearbyPrize()==Job && !AskedForPrize)
            {
                ServerAction(NightKeys::ClaimPrize,Job);
                ServerAction(NightKeys::ClaimPrize,Job);
                AskedForPrize=true;
            }
            return;
        }
        if(!B->PrizeTaken)return;
        if(Server)
        {
            if(F->Relic || !F->FruitBag.IsEmpty())return Fail(TEXT("wrong recipient"));
            for(ANightPilot* P:GM->Pilots)if(P!=this && P->Fighter()->Relic!=Job)return Fail(TEXT("recipient"));
        }
        else
        {
            if(F->Relic!=Job || F->Gear[B->Gun].Signature!=Job || !F->Hunt || !F->Hunt->Carrier)return;
            // Show the public forecast first, then inspect the guest's own
            // medallion and signature without changing the equipped row.
            if(Win<0)InputMap=true;
            else if(InputMap && Time()-Win>.65f && FApp::CanEverRender())
            {
                InputMap=false;
                FInputKeyEventArgs Tab{};
                Tab.Key=EKeys::Tab;
                Tab.Event=IE_Pressed;
                Tab.AmountDepressed=1.f;
                InputKey(Tab);
                if(!InventoryOpen())return Fail(TEXT("reward inventory"));
                Capture(TEXT("RewardBag"));
            }
        }
        if(Win<0)Win=Time();
        if(Time()-Win>(Job>=6?1.f:11.f))
        {
            if(Match->RelicSignals.IsEmpty()!=(Job>=6))return Fail(TEXT("carrier broadcast"));
            UE_LOG(LogTemp,Display,TEXT("Hunt crew passed %s post=%d relic=%d"),Server?TEXT("host"):TEXT("guest"),Job,F->Relic);
            FinishAt=FPlatformTime::Seconds()+(Server?3.:.5);
        }
        else if(!Server && Time()-Win>.45f && Time()-Win<.49f)Capture(TEXT("Forecast"));
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightCrewEvents")) && Book->Temporary &&
       (Scenario==TEXT("host") || Scenario==TEXT("guest")))
    {
        if(Match->OnIsland() && F)NightExcursionCheck::Crew(*this,*Match,Capture);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightCrewDrops")) && Book->Temporary &&
       (Scenario==TEXT("host") || Scenario==TEXT("guest")))
    {
        if(Match->OnIsland() && F)NightCombatCheck::Crew(*this,*Match,Capture);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightRelay")) &&
       (Scenario==TEXT("host") || Scenario==TEXT("guest")) && ExerciseRelay(*Match,Dt))return;
    const bool Skipper=Scenario==TEXT("skipper") || FParse::Param(FCommandLine::Get(),TEXT("NightSkipper"));
    // Reproduce the relay host's horizontal view without a second client.
    // Use normal map selection and steering, including the abrupt first turn.
    static const bool GlidePass=FParse::Param(FCommandLine::Get(),TEXT("NightGlidePass"));
    if(GlidePass && Skipper && Book->Temporary && GetNetMode()==NM_Standalone)
    {
        if(Match->Phase==ENightPhase::Countdown && Match->LaunchAt>0 && Match->UntilLaunch()<7. && !HasDrop)
        {
            // The map displays a default pin before the pilot has chosen one.
            int32 District=INDEX_NONE;
            if(FParse::Value(FCommandLine::Get(),TEXT("NightGlideDistrict="),District)
               && NightDestinations::Districts().IsValidIndex(District))
                Signal(NightDestinations::Districts()[District].At);
        }
        if(Match->Phase==ENightPhase::Drop && F)
        {
            const float T=Match->Elapsed();
            const int Tick=FMath::RoundToInt(T*60);
            if(Tick>36)
            {
                AimOffset.X=.1;
                SetControlRotation(FRotator(0.,90.,0.));
            }
            static constexpr int Marks[]={32,37,38,39,41,42,50,72,168,300,480,720,900};
            if(ScorePhoto<int(UE_ARRAY_COUNT(Marks)) && Tick>=Marks[ScorePhoto])
            {
                const auto P=F->GetActorLocation();
                UE_LOG(LogTemp,Display,TEXT("Night glide %d %.3f %.1f %.1f %.1f"),ScorePhoto,T,P.X,P.Y,P.Z);
                Capture(*FString::Printf(TEXT("Glide%02d"),ScorePhoto));
                ++ScorePhoto;
            }
            return;
        }
    }
    if(Skipper && Match->OnIsland() && F && TestStep<110)
    {
        static const bool BossRound=FParse::Param(FCommandLine::Get(),TEXT("NightBossRound")) &&
            FParse::Param(FCommandLine::Get(),TEXT("NightSandbox"));
        if(BossRound && Book->Temporary && GetNetMode()==NM_Standalone && Match->Phase==ENightPhase::Battle)
        {
            if(auto* GM=GetWorld()->GetAuthGameMode<ANightMode>();GM && !GM->Fighters.IsEmpty())
                HuntStep(*this,*GM->Fighters[0],*GM,0,Dt,Capture,true);
        }
        if(F->Alive())SailTrial(Dt);
        const float T=Match->Elapsed();
        if(TestStep==3 && T>1.7f){Capture(TEXT("Sky"));TestStep++;}
        else if(TestStep==4 && T>6.6f){Capture(TEXT("Approach"));TestStep++;}
        else if(TestStep==5 && !F->Gliding){Capture(TEXT("Land"));TestStep++;}
        else if(Playing() && F->Armed())
        {
            bool Action=TestTarget.IsValid() || F->ReloadAt>0 || T>5;
            if(KillFlag && Time()-HitTime<.19f && ScorePhoto<F->Takedowns)
            {
                Capture(*FString::Printf(TEXT("Elimination_%02d"),++ScorePhoto));
                NextPhoto=TestClock+1.2f;
            }
            else if(Action && TestClock>NextPhoto && SavedTake<32)
            {
                Capture(*FString::Printf(TEXT("Action_%02d"),++SavedTake));
                NextPhoto=TestClock+(TestTarget.IsValid()?1.33f:4.f);
            }
        }
        if(TestStep<91 && Position>0 && PageAge>.46f){Capture(TEXT("Report"));TestStep=91;}
        if(TestStep==91 && Position>0 && Match->Phase==ENightPhase::Results && T>1.78f)
        {
            Capture(TEXT("Result"));TestStep++;
        }
        if(TestStep==92 && T>3.3f){Capture(TEXT("Winner"));TestStep++;}
        if(TestStep==93 && T>5.45f)
        {
            Capture(TEXT("Crown"));TestStep++;
            const auto* Record=Book->Find(ReviewKey);
            UE_LOG(LogTemp,Display,TEXT("Trial settled %s rank %d score %d saved %d blended %d in progress %d"),
                *ReviewKey,Position,Eliminations,Record && Record->Kept()?1:0,
                Book->Pool().Contains(ReviewKey)?1:0,Book->Committed()?1:0);
        }
        if(TestStep==94 && T>6.3f)
        {
            if(GetNetMode()!=NM_Standalone)
            {
                if(IsHost() && Match->Roster.Num()>1)return;
                UE_LOG(LogTemp,Display,TEXT("Night exercise settled %s, seats %d"),*Scenario,Match->Roster.Num());
                FPlatformMisc::RequestExit(false);
                return;
            }
            TestStep=110;
            PauseUntil=TestClock+.85f;
            Invoke(TEXT("home"));
        }
        return;
    }
    if(Skipper && TestStep>=110)
    {
        if(TestClock<PauseUntil || Match->OnIsland())return;
        PauseUntil=TestClock+.51f;
        switch(TestStep++)
        {
            case 110:Invoke(TEXT("locker"));break;
            case 111:Invoke(TEXT("records"));break;
            case 112:Capture(TEXT("History"));break;
            case 113:Invoke(TEXT("owned"));break;
            case 114:Capture(TEXT("Kept"));break;
            case 115:
                if(!Book->Pool().IsEmpty()){Invoke(TEXT("available"));Invoke(TEXT("blend"));}
                break;
            case 116:Capture(TEXT("After"));break;
            default:FPlatformMisc::RequestExit(false);break;
        }
        return;
    }
    if(Scenario==TEXT("sights") && F && Match->OnIsland() && Book->Temporary && GetNetMode()==NM_Standalone)
    {
        if(TestStep==3)
        {
            auto* GM=GetWorld()->GetAuthGameMode<ANightMode>();
            for(auto Other:GM->Fighters)if(Other!=F)
            {
                Other->SetActorTickEnabled(false);
                Other->SetActorHiddenInGame(true);
                Other->SetActorEnableCollision(false);
                Other->GetCharacterMovement()->DisableMovement();
            }
            for(auto Item:GM->Items)
                if(IsValid(Item) && FVector::Dist2D(Item->GetActorLocation(),FVector(7521,264,0))<340)Item->Destroy();
            if(FParse::Param(FCommandLine::Get(),TEXT("NightRampFilm")) &&
               FParse::Param(FCommandLine::Get(),TEXT("DeterministicAudio")))Book->Music=0;
            F->SetActorLocation(ANightIsland::At(7521,264,100));
            F->Gliding=false;
            F->GetCharacterMovement()->GravityScale=1.31;
            F->GetCharacterMovement()->Velocity=FVector::ZeroVector;
            F->Mallet=false;
            for(auto& S:F->Gear)
            {
                S.Equipped=true;
                S.Loaded=NightRules::Gun(S.Type).Magazine;
                S.Spare=NightRules::Gun(S.Type).Supply;
            }
            Match->Phase=ENightPhase::Battle;
            Match->Started=Match->BattleStart=NightRules::Now(GetWorld());
            if(auto* H=GetHUD())H->bShowHUD=FParse::Param(FCommandLine::Get(),TEXT("ShowHud"));
            TestStep++;
        }
        if(TestStep<4 || Match->Elapsed()<.45f)return;
        if(FParse::Param(FCommandLine::Get(),TEXT("NightAlbum")))
        {
            if(NightExcursionCheck::Album(*this,*F,TestStep++-4,Capture))FPlatformMisc::RequestExit(false);
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("NightExcursion")))
        {
            if(NightExcursionCheck::Visit(*this,*F,TestStep++-4,Capture))FPlatformMisc::RequestExit(false);
            return;
        }
        int HuntId=0;
        if(FParse::Value(FCommandLine::Get(),TEXT("NightBoss="),HuntId) && HuntId>=0 && HuntId<=7 &&
            FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))
        {
            HuntStep(*this,*F,*GetWorld()->GetAuthGameMode<ANightMode>(),HuntId,Dt,Capture);
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("NightRampCheck")) && FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) &&
           GetNetMode()==NM_Standalone)
        {
            NightRampChecks(*this,*F,*GetWorld()->GetAuthGameMode<ANightMode>(),TestStep++-4,Capture);
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("NightUtilityCheck")) && FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))
        {
            // A single optional baseline for the development-only seasonal route.
            if(FParse::Param(FCommandLine::Get(),TEXT("NightSeasons")))
            {
                if(TestStep==4 && FParse::Param(FCommandLine::Get(),TEXT("NightPlain")))
                    DisplayOptions.Current.Tracks=DisplayOptions.Current.Scenery=false;
                if(Timing && (TestStep-4)%142==27)
                    UE_LOG(LogTemp,Display,TEXT("Seasons timing scene %d row %d"),(TestStep-4)/142,TimingRow);
                if(Timing && TestStep-4==4*142-1)NightFrameTimes(*Match,true);
            }
            NightUtilityChecks(*this,*F,*GetWorld()->GetAuthGameMode<ANightMode>(),TestStep++-4,Capture);
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("NightBounceCheck")) &&
            FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))
        {
            const int Frame=TestStep++-4;
            auto Fail=[](const TCHAR* Why)
            {
                UE_LOG(LogTemp,Error,TEXT("Bounce failed %s"),Why);
                FPlatformMisc::RequestExitWithStatus(false,13);
            };
            auto Key=[&](FKey K,EInputEvent Event=IE_Pressed)
            {
                FInputKeyEventArgs Args{};
                Args.Key=K;
                Args.Event=Event;
                Args.AmountDepressed=Event==IE_Released?0.f:1.f;
                InputKey(Args);
            };
            static FVector Start;
            static int Receipt=0,NearHP=0,NearShield=0;
            static TWeakObjectPtr<ANightFighter> Nearby,Outside;
            auto* GM=GetWorld()->GetAuthGameMode<ANightMode>();
            auto* Move=F->GetCharacterMovement();
            if(Frame==0)
            {
                for(auto& S:F->Gear)S.Equipped=S.Type==NightRules::Rifle;
                F->Gun=NightRules::Rifle;
                F->Health=100;F->Shield=100;
                // A bush fills a fresh stack. A second bush stays ripe.
                int Seen=0;
                for(const auto& Root:Match->Island->Orchard.Beds)
                {
                    if(Root.Id<0 || !Root.Bounce)continue;
                    F->SetActorLocation(Root.Reach()+FVector(80,0,10),false,nullptr,ETeleportType::TeleportPhysics);
                    if(FNightFruit::Near(*F).Id!=Root.Id)continue;
                    Key(EKeys::E);Key(EKeys::E,IE_Released);
                    if(FNightFruit::Stow(*F,Root.Id) || Match->Island->Orchard.Ripe(*Match,Root.Id)!=(Seen>0))
                        return Fail(TEXT("plant receipt"));
                    if(++Seen==2)break;
                }
                if(Seen<2 || F->SupplyAt(4)!=-3 || F->FruitBag.Num()!=3 ||
                    F->CanPack(false,true) || !F->CanPack(false))return Fail(TEXT("capacity"));
                const int Second=FNightFruit::Near(*F).Id;
                F->FruitBag.Pop();
                F->SyncStacks();
                Key(EKeys::E);Key(EKeys::E,IE_Released);
                if(F->StackSize(F->BounceStack)!=3 || Match->Island->Orchard.Remaining(*Match,Second)!=2 ||
                    FNightFruit::Stow(*F,Second))return Fail(TEXT("partial bush"));
                F->Health=68;
                if(F->QuickToken()!=INDEX_NONE)return Fail(TEXT("quick use"));
                F->Health=100;
                Receipt=F->FruitToken(F->BounceStack,0);
                Start=ANightIsland::At(7521,264,100);
                F->SetActorLocation(Start,false,nullptr,ETeleportType::TeleportPhysics);
                Move->StopMovementImmediately();
                SetControlRotation(FRotator(-80.,0.,0.));
                Key(EKeys::Tab);
                BagFocus=F->ModelAt(4);
                BagHover=INDEX_NONE;
            }
            if(Frame==13)Capture(TEXT("BerryInventory"));
            if(Frame==15)
            {
                Key(EKeys::Tab,IE_Released);
                for(int I=0;I<2;++I)
                {
                    const FVector P=Start+FVector(0,I?880.:265.,0);
                    auto* Other=GetWorld()->SpawnActor<ANightFighter>(P,FRotator::ZeroRotator);
                    if(!Other)return Fail(TEXT("target spawn"));
                    Other->Enter(I?TEXT("distant"):TEXT("near"),TEXT("Witness"),TEXT("sol"),true,50+I);
                    Other->Guardian=-1;Other->Gliding=false;Other->Health=100;
                    // These actors start on foot. Cancel Enter's sky-drop velocity.
                    Other->GetCharacterMovement()->StopMovementImmediately();
                    Other->GetCharacterMovement()->GravityScale=1.31f;
                    GM->Fighters.Add(Other);
                    (I?Outside:Nearby)=Other;
                }
            }
            if(Frame==31)
            {
                Start=F->GetActorLocation();
                NearHP=Nearby->Health;
                NearShield=Nearby->Shield;
                UE_LOG(LogTemp,Display,TEXT("Bounce before near hp=%d shield=%d self=%d"),Nearby->Health,Nearby->Shield,F->Health);
                Key(EKeys::Five);Key(EKeys::Five,IE_Released);
                if(F->SupplyAt(4)!=-3 || F->ActiveRow()!=4)return Fail(TEXT("equip spent fruit"));
                Key(EKeys::LeftMouseButton);Key(EKeys::LeftMouseButton,IE_Released);
                if(F->SupplyAt(4)!=-2 || F->FruitBag.Contains(Receipt))return Fail(TEXT("click throw"));
            }
            if(Frame==40)Capture(TEXT("BerryWave"));
            if(Frame==38)
            {
                UE_LOG(LogTemp,Display,TEXT("Bounce protection self=%d near=%d far=%d speed=%.1f"),
                    int(F->CableJump),int(Nearby->CableJump),int(Outside->CableJump),Move->Velocity.Z);
                UE_LOG(LogTemp,Display,TEXT("Bounce after near hp=%d shield=%d self=%d"),Nearby->Health,Nearby->Shield,F->Health);
                if(!F->CableJump || !Nearby->CableJump || Outside->CableJump || Nearby->Health!=NearHP ||
                    Nearby->Shield!=NearShield || F->Health!=100 || F->Shield!=100 ||
                    Move->Velocity.Z<200.)return Fail(TEXT("radius or launch"));
                // Continue over a simulated cliff to make the first landing damaging without credit.
                F->SetActorLocation(Start+FVector(0,0,1500),false,nullptr,ETeleportType::TeleportPhysics);
                Move->Velocity=FVector::ZeroVector;
                Move->SetMovementMode(MOVE_Falling);
            }
            if(Frame==129)
            {
                F->EatFruit(Receipt);
                UE_LOG(LogTemp,Display,TEXT("Bounce landing hp=%d protected=%d ground=%d"),F->Health,int(F->CableJump),int(Move->IsMovingOnGround()));
                if(F->Health!=100 || F->CableJump || !Move->IsMovingOnGround() || F->SupplyAt(4)!=-2)
                    return Fail(TEXT("protected landing or stale receipt"));
                F->SetActorLocation(Start+FVector(0,0,1500),false,nullptr,ETeleportType::TeleportPhysics);
                Move->Velocity=FVector::ZeroVector;
                Move->SetMovementMode(MOVE_Falling);
            }
            if(Frame==220)
            {
                if(F->Health>=100 || !Move->IsMovingOnGround())return Fail(TEXT("second landing"));
                // B must leave a ripe purple bush and held inventory untouched.
                bool Direct=false;
                for(const auto& Root:Match->Island->Orchard.Beds)
                {
                    if(Root.Id<0 || !Root.Bounce || Match->Island->Orchard.Remaining(*Match,Root.Id)!=3)continue;
                    F->SetActorLocation(Root.Reach()+FVector(80,0,10),false,nullptr,ETeleportType::TeleportPhysics);
                    if(FNightUse(*F).Fruit.Id!=Root.Id)continue;
                    Key(EKeys::B);Key(EKeys::B,IE_Released);
                    if(F->SupplyAt(4)!=-2 || FNightFruit::Near(*F).Available!=3 || FNightFruit::Eat(*F,Root.Id))return Fail(TEXT("direct throw"));
                    Key(EKeys::E);Key(EKeys::E,IE_Released);
                    if(F->SupplyAt(4)!=-3 || FNightFruit::Near(*F).Available!=2)return Fail(TEXT("two left for teammate"));
                    Direct=true;
                    break;
                }
                if(!Direct)return Fail(TEXT("no direct bush"));
                UE_LOG(LogTemp,Display,TEXT("Bounce passed three berries, protected hp=100 next hp=%d, blocked direct throw and partial top-up"),F->Health);
                FPlatformMisc::RequestExit(false);
            }
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("NightInventoryVisit")))
        {
            const int Frame=TestStep++-4;
            auto Key=[&](FKey K,EInputEvent Event=IE_Pressed)
            {
                FInputKeyEventArgs Args{};
                Args.Key=K;
                Args.Event=Event;
                Args.AmountDepressed=Event==IE_Released?0.f:1.f;
                InputKey(Args);
            };
            auto Fail=[&](const TCHAR* What)
            {
                UE_LOG(LogTemp,Error,TEXT("Inventory failed at %d, %s"),Frame,What);
                FPlatformMisc::RequestExitWithStatus(false,7);
            };
            const bool Keyboard=FParse::Param(FCommandLine::Get(),TEXT("NightInventoryKeys"));
            const bool Manage=Keyboard || FParse::Param(FCommandLine::Get(),TEXT("NightInventoryActions"));
            if(Frame==0)
            {
                if(Manage)
                {
                    F->Health=43;
                    if(F->FreeKey()!=INDEX_NONE || F->CanPack(false))return Fail(TEXT("five weapons"));
                    if(!Keyboard)
                    {
                        for(auto& Slot:F->Gear)Slot.Equipped=Slot.Type==NightRules::Rifle;
                        F->Tonics=3;
                        F->FruitBag={163,180,204};
                        F->SyncStacks();
                        if(F->FreeKey()!=INDEX_NONE || F->SupplyAt(4)!=2 || F->SupplyAt(3)!=1 ||
                           F->SupplyAt(1)!=-2 || F->SupplyAt(0)!=-1)return Fail(TEXT("four stacks"));
                    }
                }
                constexpr int Models[]={1,2,0,1,1};
                for(auto& Slot:F->Gear)
                {
                    Slot.Variant=Models[Slot.Type];
                    Slot.Tier=Slot.Type;
                    const auto Gun=NightRules::RankedGun(Slot.Type,Slot.Tier,Slot.Variant);
                    Slot.Loaded=Gun.Magazine;
                    Slot.Spare=Gun.Supply;
                }
                SetControlRotation(FRotator(-7.,180.,0.));
                F->Gun=NightRules::Rifle;
                Recoil.Impulse(NightRules::Rifle,0,.94f,Time());
                Key(EKeys::Tab);
                if(Recoil.Pending.Y<=0)return Fail(TEXT("cleared recoil"));
                if(BagDetails || !InventoryOpen() || !PointerFree || Playing() || InputMap)return Fail(TEXT("press"));
                Key(EKeys::Tab,IE_Repeat);
                for(const FKey& K:{EKeys::LeftMouseButton,EKeys::RightMouseButton,EKeys::E,EKeys::Z,EKeys::X})
                {
                    Key(K);
                    if(HeldKeys.Contains(K))return Fail(TEXT("key leaked"));
                    Key(K,IE_Released);
                }
                if(!InventoryOpen() || F->Gun!=NightRules::Rifle || !F->Gear[F->Gun].Equipped)
                    return Fail(TEXT("inspection changed equipment"));
            }
            if(Keyboard)
            {
                auto Press=[&](FKey K)
                {
                    Key(K);
                    Key(K,IE_Repeat);
                    Key(K,IE_Released);
                };
                if(Frame<=165 && !InventoryOpen())return Fail(TEXT("closed during keyboard inspection"));
                if(Frame>165 && (!Playing() || InventoryOpen()))return Fail(TEXT("field capture state"));
                if(Frame==1)
                {
                    F->Gear[NightRules::SMG].Equipped=false;
                    Press(EKeys::Three);
                    Press(EKeys::Up);
                    if(BagDetails || BagPreview(*F)!=0 || F->Gun!=NightRules::Rifle)return Fail(TEXT("skip empty"));
                    Press(EKeys::I);
                    if(!BagDetails)return Fail(TEXT("inspect shortcut"));
                    Press(EKeys::Up);
                    if(BagPreview(*F)!=5)return Fail(TEXT("wrap to hammer"));
                    Press(EKeys::Down);
                }
                if(Frame==4)Capture(TEXT("WeaponDetails"));
                if(Frame==6)
                {
                    if(BagPreview(*F)!=0 || F->Gun!=NightRules::Rifle)return Fail(TEXT("sticky preview"));
                    Capture(TEXT("Browse"));
                    Press(EKeys::I);
                    if(BagDetails)return Fail(TEXT("close comparison"));
                    Press(EKeys::Right);
                    if(BagPreview(*F)!=1 || F->AtKey(0) || F->Gun!=NightRules::Rifle)return Fail(TEXT("move to empty"));
                    Press(EKeys::Right);
                    if(BagPreview(*F)!=2 || F->AtKey(1)!=&F->Gear[NightRules::Rifle])return Fail(TEXT("swap"));
                    Press(EKeys::Left);
                    Press(EKeys::Enter);
                    if(F->Gun!=NightRules::Pistol || F->Mallet)return Fail(TEXT("enter equip"));
                }
                if(Frame==26)
                {
                    Press(EKeys::Q);
                    if(F->Gun!=NightRules::Rifle || BagPreview(*F)!=2)return Fail(TEXT("cycle"));
                }
                if(Frame==46)
                {
                    Press(EKeys::Five);
                    if(F->Gun!=NightRules::Sniper || BagPreview(*F)!=4)return Fail(TEXT("draw"));
                }
                if(Frame==66)
                {
                    for(auto& Slot:F->Gear)Slot.Equipped=Slot.Type==NightRules::Sniper;
                    F->Tonics=3;
                    F->FruitBag={163,180,204};
                    F->SyncStacks();
                    if(F->QuickToken()!=180 || F->StackAt(0)!=F->ShieldStack || F->StackAt(1)!=F->HealthStack)return Fail(TEXT("health priority"));
                    F->Health=100;
                    if(F->QuickToken()!=163)return Fail(TEXT("shield priority"));
                    Press(EKeys::G);
                    F->Health=43;
                    if(F->FruitBag.Num()!=2 || F->Shield!=75 || F->FruitBag[0]!=180)return Fail(TEXT("first fruit"));
                }
                if(Frame==80)
                {
                    Press(EKeys::Nine);
                    if(F->FruitBag.Num()!=2)return Fail(TEXT("empty fruit"));
                    Press(EKeys::Two);
                    if(F->HeldStack!=F->HealthStack || F->FruitBag.Num()!=2)return Fail(TEXT("choose without eating"));
                    Press(EKeys::Enter);
                    if(F->FruitBag.Num()!=1 || F->FruitBag[0]!=204 || F->Health!=68)return Fail(TEXT("shifted fruit"));
                }
                if(Frame==96)
                {
                    if(F->QuickToken()!=204)return Fail(TEXT("fruit before Nectar"));
                    Press(EKeys::Right);
                    if(F->SupplyAt(2)!=-1 || F->QuickToken()!=0)return Fail(TEXT("move fruit behind Nectar"));
                    Press(EKeys::H);
                }
                if(Frame==104)Capture(TEXT("Keys"));
                if(Frame==165)
                {
                    if(F->Health!=100 || F->Tonics!=2 || F->SupplyAt(1) || F->SupplyAt(3)!=2 || F->Gun!=NightRules::Sniper)return Fail(TEXT("drink"));
                    Press(EKeys::F);
                    if(!F->Mallet || BagPreview(*F)!=5)return Fail(TEXT("hammer"));
                    Key(EKeys::Tab,IE_Released);
                    if(!Playing() || InventoryOpen())return Fail(TEXT("return to field"));
                    F->FruitBag.Add(163);
                    F->SyncStacks();
                    if(F->QuickToken()!=163 || F->StackAt(1)!=F->ShieldStack)return Fail(TEXT("field shield priority"));
                    Press(EKeys::Two);
                    if(F->Shield!=75 || F->ActiveRow()!=1)return Fail(TEXT("equip shield fruit"));
                    Press(EKeys::LeftMouseButton);
                    if(F->Shield!=100 || F->FruitBag.Num()!=1 || F->QuickToken()!=INDEX_NONE)
                        return Fail(TEXT("field numbered supply"));
                }
                if(Frame==177)Press(EKeys::Five);
                if(Frame==197)Capture(TEXT("FieldAmmo"));
                if(Frame==200)
                {
                    if(F->Mallet || F->Gun!=NightRules::Sniper)return Fail(TEXT("field ammo display"));
                    UE_LOG(LogTemp,Display,TEXT("Keyboard bag passed. Browse, swap, equip, positional quick use, field fruit and release."));
                    FPlatformMisc::RequestExit(false);
                }
                return;
            }
            if(auto* H=Cast<ANightHUD>(GetHUD()))
            {
                const double Scale=FMath::Min(H->Size.X/1600.,H->Size.Y/900.);
                // Hover the actual row or ammo card before testing its contextual controls.
                int Row=Frame<12?2:Frame<24?4:Frame<36?3:Frame<44?0:Frame>=46?2:5;
                if(Manage && Frame<26)Row=1;
                if(Manage && Frame>=34 && Frame<=36)Row=0;
                if(Frame==37)Row=1;
                if(Manage && Frame>=26 && Frame<34)Row=4;
                if(Frame==39)Row=3;
                if(Frame==40)Row=4;
                const bool AmmoHover=Manage && (Frame==42 || Frame==45);
                const double First=FParse::Param(FCommandLine::Get(),TEXT("NightSpecialPreview"))?178.:104.;
                const FVector2D Point=AmmoHover?FVector2D(988.,First+538.):FVector2D(1037.,First+43.+Row*98.);
                LastMouse=H->Size*.5+(Point-FVector2D(800.,450.))*Scale;
            }
            if(Frame==8)Capture(TEXT("Inventory"));
            if(Manage && Frame==14)
            {
                F->Health=98;
                Key(EKeys::I);
                Key(EKeys::I,IE_Released);
            }
            if(Frame==20)Capture(Manage?TEXT("NearFull"):TEXT("Sniper"));
            if(Manage && Frame==26)
            {
                F->Health=43;
                Key(EKeys::I);
                Key(EKeys::I,IE_Released);
            }
            if(Frame==32)Capture(Manage?TEXT("Bottle"):TEXT("Shotgun"));
            if(Manage && Frame>=36)
            {
                // Exercise the hit boxes drawn by the real HUD, including a
                // non-active slot. Give the parcels time to land between clicks.
                if(Frame>36 && TestClock<PauseUntil){--TestStep;return;}
                PauseUntil=TestClock+.85f;
                auto* GM=GetWorld()->GetAuthGameMode<ANightMode>();
                const auto* Hud=Cast<ANightHUD>(GetHUD());
                if(!Hud || !GM || !InventoryOpen())return Fail(TEXT("live HUD required"));
                auto Click=[&](int Action,int Value)
                {
                    const FString Id=FString::Printf(TEXT("bag.%d.%d"),Action,Value);
                    for(const auto& Box:Hud->Buttons)
                    {
                        if(Box.Name!=Id)continue;
                        LastMouse=(Box.Lo+Box.Hi)*.5;
                        Key(EKeys::LeftMouseButton);
                        Key(EKeys::LeftMouseButton,IE_Released);
                        return true;
                    }
                    return false;
                };
                auto* Last=GM->Items.IsEmpty()?nullptr:GM->Items.Last().Get();
                auto& Sidearm=F->Gear[NightRules::Pistol];
                const int Choice=NightRules::Pistol+NightRules::Ammo;
                if(Frame==36)
                {
                    if(!Click(NightKeys::EatFruit,163) || F->Shield!=75 || F->FruitBag.Num()!=2)
                        return Fail(TEXT("eat blue"));
                }
                if(Frame==37)
                {
                    if(F->FreeKey()!=0)return Fail(TEXT("fruit did not release a slot"));
                    Sidearm.Equipped=true;
                    if(F->FreeKey()!=INDEX_NONE || F->CanPack(false))return Fail(TEXT("third fruit needs a slot"));
                    ServerAction(NightKeys::DropSupply,163);
                    if(F->FruitBag.Num()!=2 || !Click(NightKeys::DropSupply,180) || F->FruitBag.Num()!=1)
                        return Fail(TEXT("drop fruit"));
                    Capture(TEXT("SingleFruit"));
                }
                if(Frame==38)
                {
                    if(!IsValid(Last) || Last->Kind!=FNightFruit::FirstKind+4 || Last->InFlight())
                        return Fail(TEXT("landed fruit"));
                    if(F->FreeKey()!=INDEX_NONE || F->CanPack(true) || !F->CanPack(false) || !F->CanTake(*Last))
                        return Fail(TEXT("partial stack must match effect"));
                    F->Pickup(Last);
                    if(F->FruitBag.Num()!=2 || F->FruitBag.Contains(180) ||
                        FNightFruit::FromToken(F->FruitBag.Last()).Kind()!=FNightFruit::FirstKind+4)
                        return Fail(TEXT("recover fruit"));
                }
                if(Frame==39 && (!Click(NightKeys::DropSupply,-4) || F->Tonics!=2))
                    return Fail(TEXT("drop Nectar"));
                if(Frame==40)
                {
                    if(F->FreeKey()!=3 || F->SupplyAt(4)!=2)return Fail(TEXT("overflow bottle"));
                    ServerSwapRows(1,3,F->ModelAt(1),INDEX_NONE);
                    if(F->SupplyAt(3)!=-2 || F->FreeKey()!=1)return Fail(TEXT("move stack to empty slot"));
                    F->Gear[NightRules::SMG].Equipped=true;
                    if(!IsValid(Last) || F->CanTake(*Last) || Last->Kind!=NightRules::Tonic || Last->InFlight() ||
                       !Click(NightKeys::UseRow,4) || F->HealAt<0)return Fail(TEXT("drink"));
                    PauseUntil=TestClock+NightRules::HealSeconds+.3f;
                }
                if(Frame==41)
                {
                    if(F->Health!=98 || F->Tonics!=1 || F->SupplyAt(4)!=1 || F->FreeKey()!=INDEX_NONE ||
                       !IsValid(Last) || !F->CanTake(*Last))return Fail(TEXT("single bottle refill"));
                    F->Pickup(Last);
                    if(F->SupplyAt(4)!=2 || F->Tonics!=2 || F->CanPack(true) || F->CanPack(false))
                        return Fail(TEXT("full pack"));
                    // A Gavel's extended magazine changes the drop from
                    // seven to nine rounds. Keep seven loaded in the gun.
                    Sidearm.Tier=3;
                    if(F->Profile(Sidearm).Magazine!=9)return Fail(TEXT("extended magazine"));
                    Capture(TEXT("SharedSlots"));
                    UE_LOG(LogTemp,Display,TEXT("Shared slots passed Nectar pairs, separate effects, drink, refill and overflow"));
                }
                if(Frame==42)
                {
                    Capture(TEXT("ShareAmmo"));
                    if(!Click(NightKeys::BagAmmo,Choice) || Sidearm.Spare!=19 || Sidearm.Loaded!=7)
                        return Fail(TEXT("spare ammo"));
                }
                if(Frame==43)
                {
                    if(!IsValid(Last) || Last->Kind!=NightRules::Ammo || Last->Cargo.Reserve!=9 ||
                       Last->Cargo.AmmoFor!=NightRules::Pistol || !Click(NightKeys::BagGun,Choice) ||
                       Sidearm.Equipped || F->Gun!=NightRules::Rifle)return Fail(TEXT("unequipped gun"));
                }
                if(Frame==44)
                {
                    if(!IsValid(Last) || Last->Kind!=NightRules::Pistol || Last->Cargo.Loaded!=7 ||
                       Last->Cargo.Reserve!=19 || Last->Cargo.Variant!=1)return Fail(TEXT("gun payload"));
                    Sidearm.Spare=10; // loose rounds without the matching gun
                }
                if(Frame==45)
                {
                    Capture(TEXT("TeamAmmo"));
                    if(!Click(NightKeys::BagAmmo,NightRules::Pistol) || Sidearm.Spare)
                        return Fail(TEXT("unowned ammo"));
                }
                if(Frame==46)
                {
                    if(!IsValid(Last) || Last->Cargo.Reserve!=10 || Last->Cargo.AmmoFor!=NightRules::Pistol)
                        return Fail(TEXT("unowned parcel"));
                }
                // Drive the same scaled hit boxes as a real drag. Span frames so
                // empty rows, button priority and the drop indication are drawn.
                auto PointRow=[&](int Row)
                {
                    const FString Prefix=FString::Printf(TEXT("rack.%d."),Row);
                    for(const auto& Hit:Hud->Buttons)if(Hit.Name.StartsWith(Prefix))
                    {
                        LastMouse=Hit.Lo+(Hit.Hi-Hit.Lo)*FVector2D(.22,.5);
                        return true;
                    }
                    return false;
                };
                const auto Left=EKeys::LeftMouseButton;
                const auto* Active=&F->Gear[NightRules::Rifle];
                if(Frame==47)
                {
                    if(!PointRow(2))return Fail(TEXT("drag source"));
                    Key(Left);
                    if(DragRow!=2 || !PointRow(0))return Fail(TEXT("empty destination"));
                    Capture(TEXT("DragEmpty"));
                }
                if(Frame==48)
                {
                    if(!PointRow(0))return Fail(TEXT("empty hit"));
                    Key(Left,IE_Released);
                    if(F->AtKey(0)!=Active || F->AtKey(2) || F->Gun!=NightRules::Rifle)
                        return Fail(TEXT("drag into empty slot"));
                    auto& Extra=F->OtherModels.AddDefaulted_GetRef();
                    Extra.Type=NightRules::Rifle;
                    Extra.Equipped=true;
                    Extra.Variant=1;
                    Extra.Position=2;
                    Extra.Loaded=9;
                }
                if(Frame==49)
                {
                    if(!PointRow(0))return Fail(TEXT("swap source"));
                    Key(Left);
                    if(!PointRow(2))return Fail(TEXT("swap destination"));
                    Capture(TEXT("DragSwap"));
                }
                if(Frame==50)
                {
                    if(!PointRow(2))return Fail(TEXT("swap hit"));
                    Key(Left,IE_Released);
                    if(F->AtKey(2)!=Active || F->AtKey(0)!=&F->OtherModels[0] ||
                       F->AtKey(1)!=&F->Gear[NightRules::SMG] || F->Gun!=NightRules::Rifle ||
                       Active->Loaded!=24 || Active->Spare!=55 || F->OtherModels[0].Loaded!=9)
                        return Fail(TEXT("same-class drag conservation"));
                    ServerSwapRows(0,2,NightRules::Rifle,NightRules::Rifle+NightRules::Ammo);
                    ServerSwapRows(2,1,NightRules::Rifle,INDEX_NONE);
                    if(F->AtKey(2)!=Active)return Fail(TEXT("stale drag"));
                    Capture(TEXT("TwoRifles"));
                }
                if(Frame==51)
                {
                    if(!PointRow(2))return Fail(TEXT("cancel source"));
                    Key(Left);
                    Key(Left,IE_Released);
                    if(!BagDetails)return Fail(TEXT("click to inspect"));
                    Capture(TEXT("RifleDetails"));
                    Key(Left);
                    LastMouse=FVector2D(1,1);
                    Key(Left,IE_Released);
                    PointRow(2);
                    Key(Left);
                    Key(EKeys::Escape);
                    Key(EKeys::Escape,IE_Released);
                    PointRow(4);
                    Key(Left,IE_Released);
                    if(!InventoryOpen() || DragRow!=INDEX_NONE || F->AtKey(2)!=Active)
                        return Fail(TEXT("drag cancellation"));
                }
                if(Frame==52)
                {
                    if(!PointRow(3))return Fail(TEXT("fruit drag source"));
                    Key(Left);
                    if(DragRow!=3 || !PointRow(2))return Fail(TEXT("fruit drag destination"));
                    Capture(TEXT("DragFruit"));
                }
                if(Frame==53)
                {
                    if(!PointRow(2))return Fail(TEXT("fruit release"));
                    Key(Left,IE_Released);
                    if(F->AtKey(3)!=Active || F->SupplyAt(2)!=-2 || F->QuickToken()!=F->FruitBag[0])
                        return Fail(TEXT("fruit gun swap"));
                }
                if(Frame==54)
                {
                    if(!BagDetails || BagPreview(*F)!=2)return Fail(TEXT("inspect moved supply"));
                    Capture(TEXT("RowDetails"));
                }
                if(Frame==55)
                {
                    if(!PointRow(3))return Fail(TEXT("swap back"));
                    Key(Left);
                    if(!PointRow(2))return Fail(TEXT("back target"));
                    Key(Left,IE_Released);
                    if(F->AtKey(2)!=Active || F->SupplyAt(3)!=-2)return Fail(TEXT("gun fruit swap"));
                    for(const auto& Hit:Hud->Buttons)if(Hit.Name==TEXT("details"))
                    {
                        LastMouse=(Hit.Lo+Hit.Hi)*.5;
                        Key(Left);
                        Key(Left,IE_Released);
                        break;
                    }
                    if(BagDetails)return Fail(TEXT("close details button"));
                    UE_LOG(LogTemp,Display,TEXT("Supply drag and requested details passed empty, weapon and reverse"));
                }
                if(Frame==56)
                {
                    if(!PointRow(2))return Fail(TEXT("tab source"));
                    Key(Left);
                    Key(EKeys::Tab,IE_Released);
                    PointRow(4);
                    Key(Left,IE_Released);
                    if(DragRow!=INDEX_NONE || F->AtKey(2)!=Active || InventoryOpen())
                        return Fail(TEXT("tab release during drag"));
                    UE_LOG(LogTemp,Display,TEXT("Rack drag passed empty, same-class swap, stale inputs, outside, Escape and Tab"));
                    const int Start=GM->Items.Num();
                    GM->Death(F,nullptr,10);
                    int Fruits=0;
                    for(int I=Start;I<GM->Items.Num();++I)if(FNightFruit::IsFruit(GM->Items[I]->Kind))++Fruits;
                    if(Fruits!=2 || !F->FruitBag.IsEmpty() || F->Tonics)return Fail(TEXT("death loot"));
                    int Rifles=0,Reserves=0;
                    for(int I=Start;I<GM->Items.Num();++I)
                    {
                        Rifles+=GM->Items[I]->Kind==NightRules::Rifle;
                        Reserves+=GM->Items[I]->Cargo.AmmoFor==NightRules::Rifle;
                    }
                    if(Rifles!=2 || Reserves!=1 || !F->OtherModels.IsEmpty())return Fail(TEXT("shared reserve on death"));
                    UE_LOG(LogTemp,Display,TEXT("Bag test passed fruit, Nectar, spare rounds, off-hand gun, recovery and elimination"));
                    FPlatformMisc::RequestExit(false);
                }
                return;
            }
            if(Frame==36)
            {
                F->Mallet=true;
                for(auto& S:F->Gear)S.Equipped=false;
            }
            if(Frame==44)Capture(TEXT("Hammer"));
            if(Frame==48)
            {
                Key(EKeys::Tab,IE_Released);
                if(!Playing() || InventoryOpen() || PointerFree || InputMap)return Fail(TEXT("release"));
                Key(EKeys::Tab);
                Key(EKeys::Escape);
                Key(EKeys::Escape,IE_Released);
                Key(EKeys::Tab,IE_Repeat);
                if(!Playing() || InventoryOpen() || PointerFree)return Fail(TEXT("escape"));
                Key(EKeys::Tab,IE_Released);
                Key(EKeys::Tab);
                Key(EKeys::M);
                Key(EKeys::M,IE_Released);
                Key(EKeys::Tab,IE_Released);
                if(!InputMap || InventoryOpen())return Fail(TEXT("map"));
                Key(EKeys::M);
                Key(EKeys::M,IE_Released);
                Key(EKeys::Tab);
                Blur();
                Focus();
                if(!Playing() || InventoryOpen() || PointerFree)return Fail(TEXT("lost focus"));
                auto* GM=GetWorld()->GetAuthGameMode<ANightMode>();
                GM->TestParcel(F->GetActorLocation()-FVector(123.,0.,88.),NightRules::Rifle);
            }
            if(Frame==64)
            {
                if(!F->ClosestSupply())return Fail(TEXT("rifle prompt"));
                Capture(TEXT("Pickup"));
            }
            if(Frame>=72)
            {
                UE_LOG(LogTemp,Display,TEXT("Inventory passed press, repeat, action guards, release, escape, map and focus"));
                FPlatformMisc::RequestExit(false);
            }
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("NightChestRolls")))
        {
            FPlatformMisc::RequestExitWithStatus(false,ANightChest::CheckFortune(*F)?0:7);
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("NightRivals")))
        {
            auto* GM=GetWorld()->GetAuthGameMode<ANightMode>();
            for(auto Other:GM->Fighters)if(Other!=F && Other->Alive())
            {
                if(Other->CheckRival(*F,TestStep++-4))FPlatformMisc::RequestExit(false);
                return;
            }
            FPlatformMisc::RequestExitWithStatus(false,7);
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("NightCombatVisit")) || FParse::Param(FCommandLine::Get(),TEXT("NightFinishes")))
        {
            if(NightCombatCheck::Visit(*this,*F,TestStep++-4,Capture))
            {
                if(Filming)TestStep=93001;
                else FPlatformMisc::RequestExit(false);
            }
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("NightRankVisit")))
        {
            // Fixed spot and camera, ordinary authoritative pickups. Start
            // with an empty rack and fill the reserve before the final one.
            constexpr int Kind=NightRules::Rifle;
            const int Frame=TestStep++-4;
            constexpr int Interval=100;
            const int Level=Frame/Interval;
            if(!Frame)
            {
                for(auto& S:F->Gear)
                {
                    S.Equipped=false;
                    S.Loaded=S.Spare=S.Tier=0;
                }
                SetControlRotation(FRotator(-7.,180.,0.));
                F->Mallet=true;
            }
            if(Level>NightRules::MaxTier)
            {
                FPlatformMisc::RequestExit(false);
                return;
            }
            if(Frame%Interval==5)
            {
                const FVector Here=F->GetActorLocation()+FVector(-65.,0.,-86.);
                auto* Item=GetWorld()->SpawnActor<ANightSupply>(Here,FRotator::ZeroRotator);
                if(Item)Item->Kind=Kind;
                if(!Level)F->Pickup(Item);
                else
                {
                    F->RequestTrade(Item,false);
                    F->RequestTrade(Item,true);
                }
            }
            if(Frame%Interval==55)
            {
                auto* Item=F->ClosestSupply();
                const auto& Bag=F->Gear[Kind];
                if(IsValid(Item) || !Bag.Equipped || Bag.Tier!=Level || F->Gun!=Kind)
                {
                    UE_LOG(LogTemp,Error,TEXT("Rarity pickup failed at tier %d"),Level);
                    FPlatformMisc::RequestExitWithStatus(false,1);
                    return;
                }
                const auto Stats=F->WeaponStats();
                UE_LOG(LogTemp,Display,TEXT("Rarity pickup %s %.3f %.3f %.3f reserve %d"),NightRules::Rarity(Level),Stats.Damage,Stats.Reload,Stats.Spread,Bag.Spare);
            }
            if(Frame%Interval==70)Capture(NightRules::Rarity(Level));
            if(Level==NightRules::MaxTier)
            {
                if(Frame%Interval==76)F->Gear[Kind].Loaded=F->Gear[Kind].Spare=0;
                if(Frame%Interval==91)Capture(TEXT("Empty"));
            }
            return;
        }
        struct FShot { const TCHAR* Name; double Pitch; int Gun; bool Aim,Crouch; };
        const FShot Shots[]={
            {TEXT("Hip"),-6,1,false,false},{TEXT("Aim"),-5,1,true,false},
            {TEXT("Rifle"),-2,2,true,false},{TEXT("Sight"),-4,4,true,false},
            {TEXT("Low"),-32,3,true,true},{TEXT("High"),24,0,true,false},
            {TEXT("Up"),52,1,false,false},{TEXT("Down"),-66,2,true,false}
        };
        constexpr int Frames=27;
        int Frame=TestStep++-4;
        int Hero=Frame/(UE_ARRAY_COUNT(Shots)*Frames);
        int Index=(Frame/Frames)%UE_ARRAY_COUNT(Shots);
        int Count=5;
        FParse::Value(FCommandLine::Get(),TEXT("NightHeroes="),Count);
        TArray<FString> CastList=UWardrobe::HouseSkins();
        FString Spec;
        if(FParse::Value(FCommandLine::Get(),TEXT("NightCast="),Spec))
            Count=Spec.ParseIntoArray(CastList,TEXT("+"),true);
        if(Hero>=Count || !CastList.IsValidIndex(Hero))
        {
            if(Frame%Frames>4)FPlatformMisc::RequestExit(false);
            return;
        }
        Match->BattleStart=NightRules::Now(GetWorld())-43.5f;
        const FShot& Lens=Shots[Index];
        if(Frame%Frames==0)
        {
            F->Skin=CastList[Hero];
            F->Body->Dress(F->Skin);
            F->Gun=Lens.Gun;
            F->LocalZoom=float(Lens.Aim);
            F->CameraFov=Lens.Aim?NightRules::Gun(Lens.Gun).Lens:83;
            SetControlRotation(FRotator(Lens.Pitch,180.,0.));
            HeldKeys.Reset();
            if(Lens.Aim)HeldKeys.Add(EKeys::RightMouseButton);
            if(Lens.Crouch)HeldKeys.Add(EKeys::LeftControl);
        }
        if(Frame%Frames==Frames-1)Capture(*(F->Skin+TEXT("_")+Lens.Name));
        return;
    }
    if(Match->OnIsland() && F)
    {
        if(TestStep==3 && Match->Elapsed()>1.65f){Capture(TEXT("Sky"));TestStep++;}
        if(TestStep==4 && Match->Elapsed()>6.f){Capture(TEXT("Approach"));TestStep++;}
        if(TestStep==5 && !F->Gliding)
        {
            SetControlRotation(FRotator(-6,GetControlRotation().Yaw,0));
            TestStep++;
        }
        if(TestStep==6 && Match->Phase==ENightPhase::Battle && Match->Elapsed()>.57f)
        {
            Capture(TEXT("Land"));
            HeldKeys.Add(EKeys::W);
            TestStep++;
        }
        if(TestStep==7 && Match->Elapsed()>1.46)
        {
            Capture(TEXT("Travel"));
            if(auto* Loot=F->ClosestSupply())ServerAction(0,0);
            HeldKeys.Remove(EKeys::W);
            HeldKeys.Add(EKeys::RightMouseButton);
            TestStep++;
        }
        if(TestStep==8 && Match->Elapsed()>2.47)
        {
            Capture(TEXT("Aim"));
            ServerAttack(true);
            TestStep++;
        }
        if(TestStep==9 && Match->Elapsed()>2.8)
        {
            ServerAttack(false);
            HeldKeys.Reset();
            TestStep++;
        }
        if(TestStep==10 && Match->Elapsed()>3.5)
        {
            InputMap=true;
            Mark=FVector2D(-3200,2400);
            HasMark=true;
            Capture(TEXT("Map"));
            TestStep++;
        }
        if(TestStep==11 && Match->Elapsed()>4.2)
        {
            InputMap=false;
            TestStep++;
        }
        if(TestStep==12 && Match->Elapsed()>6.35)
        {
            Capture(TEXT("Battle"));
            TestStep++;
        }
        if(TestStep<90 && Position>0 && PageAge>.95)
        {
            Capture(TEXT("Result"));
            TestStep=90;
        }
        if(TestStep==90 && PageAge>2.8 && Match->Phase==ENightPhase::Results)
        {
            Capture(TEXT("Crown"));
            TestStep=91;
        }
        if(TestStep==91 && Match->Elapsed()>4.f)
        {
            // Let the remote player acknowledge the result and disconnect.
            // Simultaneous local exits can drop the client back into Entry.
            if(Scenario==TEXT("host") && Match->Roster.Num()>1)return;
            UE_LOG(LogTemp,Display,TEXT("Night exercise settled %s, seats %d"),*Scenario,Match->Roster.Num());
            FPlatformMisc::RequestExit(false);
            return;
        }
    }

}
#endif
