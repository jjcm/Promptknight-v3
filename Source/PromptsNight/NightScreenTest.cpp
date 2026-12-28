#include "NightPilot.h"
#include "NightTravelLab.h"
#include "NightFrames.h"
#include "NightRangePlate.h"
#include "NightBook.h"
#include "NightStage.h"
#include "NightSound.h"
#include "Engine/World.h"
#include "Performer.h"
#include "UnrealClient.h"
#include "Engine/GameViewportClient.h"
#if !UE_BUILD_SHIPPING && PLATFORM_MAC
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#endif
#include "Misc/FileHelper.h"

#if !UE_BUILD_SHIPPING
#if PLATFORM_MAC
namespace
{
    // Optional raw BGRA stream for long film sessions. The recording driver
    // opens the corresponding FIFO in the local isolated exercise directory.
    struct FStagePipe
    {
        int Descriptor=-1,Images=0;
        FDelegateHandle Sink;
        bool Start(const FString& Destination)
        {
            FString Name=Destination/TEXT("pixels.fifo");
            FTCHARToUTF8 Path(*Name);
            struct stat Info;
            if(lstat(Path.Get(),&Info)!=0 || !S_ISFIFO(Info.st_mode))return false;
            Descriptor=open(Path.Get(),O_WRONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
            if(Descriptor<0)return false;
            if(fcntl(Descriptor,F_SETNOSIGPIPE,1)<0 || fcntl(Descriptor,F_SETFL,0)<0)
            {
                close(Descriptor);
                Descriptor=-1;
                return false;
            }
            Sink=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FStagePipe::Frame);
            return true;
        }
        void Frame(int32 W,int32 H,const TArray<FColor>& Data)
        {
            if(Descriptor<0 || W*H!=Data.Num())
            {
                FPlatformMisc::RequestExitWithStatus(false,10);
                return;
            }
            const uint8* Bytes=reinterpret_cast<const uint8*>(Data.GetData());
            int64 Left=Data.Num()*int64(sizeof(FColor));
            while(Left>0)
            {
                const auto Done=write(Descriptor,Bytes,Left);
                if(Done<0 && errno==EINTR)continue;
                if(Done<=0)
                {
                    UE_LOG(LogTemp,Error,TEXT("Frame pipe closed at %d"),Images);
                    FPlatformMisc::RequestExitWithStatus(false,11);
                    return;
                }
                Left-=Done;Bytes+=Done;
            }
            if(++Images%300==0 || Images==1)
                UE_LOG(LogTemp,Display,TEXT("Night film %d frames, %d x %d"),Images,W,H);
        }
        void End()
        {
            if(Descriptor<0)return;
            UGameViewportClient::OnScreenshotCaptured().Remove(Sink);
            close(Descriptor);
            Descriptor=-1;
            UE_LOG(LogTemp,Display,TEXT("Night film complete %d frames"),Images);
        }
    };
    FStagePipe Movie;
}
#endif
bool NightFrames::Start(const FString& Folder)
{
#if PLATFORM_MAC
    return Movie.Start(Folder);
#else
    return false;
#endif
}
void NightFrames::Finish()
{
#if PLATFORM_MAC
    Movie.End();
#endif
}

// Capture a real round with its own deterministic game mix. Only a scratch
// profile in an offscreen standalone game can start the recording.
bool ANightPilot::FilmRound()
{
#if PLATFORM_MAC
    static FString Destination;
    static int Tail=0;
    if(Destination.IsEmpty())
    {
        FString Tag;
        const auto* Cmd=FCommandLine::Get();
        if(!FParse::Value(Cmd,TEXT("NightOut="),Tag) || !UWardrobe::IsKey(Tag) || !Book->Temporary ||
           GetNetMode()!=NM_Standalone || !FParse::Param(Cmd,TEXT("RenderOffscreen")) ||
           !FParse::Param(Cmd,TEXT("DeterministicAudio")))
        {
            FPlatformMisc::RequestExitWithStatus(false,12);
            return true;
        }
        Destination=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Plates")/Tag);
        if(!Movie.Start(Destination))
        {
            FPlatformMisc::RequestExitWithStatus(false,13);
            return true;
        }
    }
    const bool Course=TestStep==28 && SavedTake==4 && ScorePhoto==0 && FParse::Param(FCommandLine::Get(),TEXT("NightWallRun"));
    if(Course || TestStep==93001 || (TestStep==94 && StateOfPlay()->Elapsed()>=6.12f) || Tail>0)
    {
        if(++Tail==2)
        {
            Movie.End();
            GetWorld()->GetSubsystem<UNightSound>()->FinishBounce();
        }
        if(Tail>110)FPlatformMisc::RequestExit(false);
        return true;
    }
    FScreenshotRequest::RequestScreenshot(Destination/TEXT("match.png"),false,false);
    return false;
#else
    FPlatformMisc::RequestExitWithStatus(false,14);
    return true;
#endif
}
// Reuse the playable motion lab, including the regular camera, gear, and
// imported skeletal meshes. A saved cue sheet makes the take reproducible
// at a fixed time step independent of GPU load.
void ANightPilot::FilmStage()
{
    if(!Stage || !Book || !StateOfPlay() || !Greeted)return;
    static TArray<FString> Rows;
    static FString Target;
    if(Target.IsEmpty())
    {
        FString Label;
        if(!FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Label) || !UWardrobe::IsKey(Label) ||
           !FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")) || !Book->Temporary)
        {
            FPlatformMisc::RequestExitWithStatus(false,3);
            return;
        }
        Target=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Plates")/Label);
        if(!FFileHelper::LoadFileToStringArray(Rows,*(Target/TEXT("cues.txt"))) || !Rows.Num())
        {
            UE_LOG(LogTemp,Error,TEXT("No stage cues in %s"),*Target);
            FPlatformMisc::RequestExitWithStatus(false,5);
            return;
        }
#if PLATFORM_MAC
        if(FParse::Param(FCommandLine::Get(),TEXT("NightPipe")) && !Movie.Start(Target))
        {
            UE_LOG(LogTemp,Error,TEXT("Cannot open the supplied recording pipe"));
            FPlatformMisc::RequestExitWithStatus(false,8);
            return;
        }
#endif
        Invoke(TEXT("studio"));
    }
    if(TestFrame>=Rows.Num())
    {
#if PLATFORM_MAC
        if(TestStep==4)Movie.End();
#endif
        if(TestStep++>9)FPlatformMisc::RequestExit(false);
        return;
    }
    TArray<FString> V;
    Rows[TestFrame++].ParseIntoArrayWS(V);
    if((V.Num()!=9 && V.Num()!=11) || !UWardrobe::IsKey(V[0]) || !UWardrobe::IsKey(V[1]))
    {
        UE_LOG(LogTemp,Error,TEXT("Invalid stage cue %d"),TestFrame);
        FPlatformMisc::RequestExitWithStatus(false,7);
        return;
    }
    CleanPlate=V[2].Contains(TEXT("clean"));
    FramingBias=V.Num()==11?FVector2D(FCString::Atof(*V[9]),FCString::Atof(*V[10])):FVector2D::ZeroVector;
    StudioKey=V[0];
    StudioClip=V[1];
    FString Format,Routine;
    StudioRoutine=V[2].Split(TEXT("_case"),&Format,&Routine)?
        FMath::Clamp(FCString::Atoi(*Routine),0,12):0;
    MalletTarget=StudioClip==TEXT("swing") && V[2].Split(TEXT("_mark"),&Format,&Routine)?
        FMath::Clamp(FCString::Atoi(*Routine),0,FNightDrive::MalletTargets-1):0;
    TwoUp=V[2].Contains(TEXT("pair"));
    StudioSource=TwoUp || V[2].Contains(TEXT("local"))?1:V[2].Contains(TEXT("meshy"))?2:0;
    FullStage=!V[2].Contains(TEXT("lab"));
    StudioLens=TwoUp?0:V[2].Contains(TEXT("handl"))?4:V[2].Contains(TEXT("handr"))?5:V[2].Contains(TEXT("face"))?1:V[2].Contains(TEXT("grip"))?2:V[2].Contains(TEXT("steps"))?3:0;
    Showreel=FullStage && !V[2].Contains(TEXT("player")) && !V[2].Contains(TEXT("canopy"));
    LabGlider=V[2].Contains(TEXT("canopy"));
    Zones=V[2].Contains(TEXT("zones"));
    Joints=V[2].Contains(TEXT("joints"));
    PinnedJoint=NAME_None;
    if(Joints)
    {
        FString Rest,Name;
        if(V[2].Split(TEXT("pin_"),&Rest,&Name))PinnedJoint=FName(*Name);
    }

    StudioTime=FCString::Atof(*V[3]);
    Orbit=FCString::Atof(*V[4]);
    Tilt=FCString::Atof(*V[5]);
    Dolly=FCString::Atof(*V[6]);
    StudioGun=FMath::Clamp(FCString::Atoi(*V[7]),0,4);
    if(Joints)
    {
        const auto Gun=NightRules::GunKey(StudioGun);
        StudioGroup=StudioClip==TEXT("drive") || StudioClip.EndsWith(Gun) || StudioClip==TEXT("reload")?1:
            StudioClip==TEXT("win") || StudioClip==TEXT("heal") || StudioClip==TEXT("swap") || StudioClip==TEXT("jump")?2:0;
    }
    if(StudioClip==TEXT("glide") || StudioClip==TEXT("fracture"))StudioGroup=2;
    if(StudioClip==TEXT("swing"))StudioGroup=1;
    const int Trip=NightTravelLab::Kind(*StudioClip);
    if(Trip>=0)StudioGroup=3;
    Frozen=true;
    UpdateStage(0);
    const auto* Rig=Stage->Hero?Stage->Hero->Rig.Get():nullptr;
    FString Expected=StudioKey;
    if(UWardrobe::HasPair(StudioKey) && StudioSource>0)
    {
        Expected.RemoveFromEnd(TEXT("_meshy"));
        if(StudioSource==2)Expected+=TEXT("_meshy");
    }
    auto CanPlay=[&](const auto& Subject)
    {
        return Subject && (Trip>=0 || StudioClip==TEXT("drive") || StudioClip==TEXT("fracture") ||
            (StudioClip==TEXT("swing") && !Subject->Swing.Takes.IsEmpty()) ||
            Subject->Find(FName(*StudioClip))!=nullptr);
    };
    if(!CanPlay(Rig) || Rig->Id!=Expected || (TwoUp && (!Stage->Twin || !CanPlay(Stage->Twin->Rig))))
    {
        UE_LOG(LogTemp,Error,TEXT("No motion in %s %s"),*StudioKey,*StudioClip);
        FPlatformMisc::RequestExitWithStatus(false,6);
        return;
    }
    const int Image=FCString::Atoi(*V[8]);
    if(CleanPlate && MalletTarget && !TwoUp)
        FNightRangePlate::Session().Cue(Image,Target,TestFrame==Rows.Num());
    // Match each film frame to the transforms actually sent to the renderer.
    // The endpoints are in model space, before any camera or stage movement.
    if(Image>=0 && V[2].Contains(TEXT("measure")))
    {
        const auto Space=Stage->Hero->Skeleton();
        const auto& Frame=Stage->Hero->CurrentPose();
        if(Space.IsEmpty() || !Rig->IsCrawler())
        {
            UE_LOG(LogTemp,Error,TEXT("Contact measures need a crawler at frame %d"),Image);
            FPlatformMisc::RequestExitWithStatus(false,9);
            return;
        }
        static FString RowsCsv;
        if(RowsCsv.IsEmpty())
            RowsCsv=TEXT("frame,clip,time,equipped,paired,rootX,rootY,rootZ,rightX,rightY,rightZ,leftX,leftY,leftZ,propX,propY,propZ\n");
        RowsCsv+=FString::Printf(TEXT("%d,%s,%.7f,%d,%d"),Image,*StudioClip,StudioTime,Stage->Hero->PropId(),int(Rig->Harness.Paired()));
        auto Point=[&](const FVector& P)
        {
            RowsCsv+=FString::Printf(TEXT(",%.5f,%.5f,%.5f"),P.X,P.Y,P.Z);
        };
        Point(Space[0].GetTranslation());
        for(int Side=0;Side<2;++Side)Point(Rig->Harness.Contact(*Rig,Space,Side));
        Point(FVector(Frame.Prop));
        RowsCsv+=TEXT("\n");
        if(TestFrame==Rows.Num() &&
           !FFileHelper::SaveStringToFile(RowsCsv,*(Target/TEXT("contacts.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        {
            UE_LOG(LogTemp,Error,TEXT("Unable to save studio contact samples"));
            FPlatformMisc::RequestExitWithStatus(false,10);
            return;
        }
    }
    if(Image>=0)FScreenshotRequest::RequestScreenshot(Target/FString::Printf(TEXT("%06d.png"),Image),false,false);
}
#endif
