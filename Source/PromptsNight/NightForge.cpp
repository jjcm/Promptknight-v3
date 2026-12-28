#include "NightForge.h"
#include "NightBook.h"
#include "Wardrobe.h"
#include "ImageUtils.h"
#include "Async/Async.h"
#include "ImageCore.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace NightWork
{
    static FString Dir(const FString& Id)
    {
        return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("ForgeRequests")/Id);
    }
    static FString Client()
    {
        return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()/TEXT("Forge/client.py"));
    }
    static FString ReadLine(TSharedPtr<FJsonObject> Obj,const TCHAR* Key,int Limit=128)
    {
        FString S;
        if(Obj && Obj->TryGetStringField(Key,S))return UNightBook::Clean(S,Limit);
        return {};
    }
    static bool Launch(FProcHandle& Proc,const FString& Id)
    {
        if(!UNightForge::Local())return false;
        const FString Script=Client();
        if(!IFileManager::Get().FileExists(*Script))return false;
        const auto Directory=Dir(Id);
        if(!UNightBook::IsTrialKey(Id) || Directory.Contains(TEXT("\"")) || Script.Contains(TEXT("\"")))return false;
        const FString Args=FString::Printf(TEXT("-I \"%s\" \"%s\""),*Script,*Directory);
        FPlatformProcess::CloseProc(Proc);
        Proc=FPlatformProcess::CreateProc(TEXT("/usr/bin/python3"),*Args,true,true,true,nullptr,0,*Directory,nullptr);
        return Proc.IsValid();
    }
}
bool UNightForge::Local()
{
#if WITH_EDITOR && !UE_BUILD_SHIPPING
    return FParse::Param(FCommandLine::Get(),TEXT("NightLocalForge"));
#else
    return false;
#endif
}
void UNightForge::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Collection.InitializeDependency<UNightBook>();
}
void UNightForge::Deinitialize()
{
    // The finite submission client owns its job. Reopen the game to collect it.
    if(Handle.IsValid())FPlatformProcess::CloseProc(Handle);
    Super::Deinitialize();
}
bool UNightForge::Begin(UNightBook& Book,const FString& Text)
{
    if(!Local() || Busy() || Text.IsEmpty() || Book.Committed())return false;
    if(!Error.IsEmpty())Dismiss(Book);
    const FString New=TEXT("p")+FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
    const auto Directory=NightWork::Dir(New);
    IFileManager::Get().MakeDirectory(*Directory,true);
    TSharedPtr<FJsonObject> Job=MakeShared<FJsonObject>();
    Job->SetStringField(TEXT("prompt"),UNightBook::Clean(Text,240));
    Job->SetStringField(TEXT("id"),New);
    FString Body;
    auto Writer=TJsonWriterFactory<>::Create(&Body);
    if(!FJsonSerializer::Serialize(Job.ToSharedRef(),Writer) ||
       !FFileHelper::SaveStringToFile(Body,*(Directory/TEXT("request.json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        Error=TEXT("Could not write the request on this device.");
        return false;
    }
    if(!NightWork::Launch(Handle,New))
    {
        Error=TEXT("Could not start the Sabin client on this Mac.");
        return false;
    }
    Key=Book.Pending=New;
    Book.PendingText=UNightBook::Clean(Text,240);
    Book.Write();
    Error.Reset();
    Line=TEXT("Contacting Sabin");
    Progress=0;
    Done=0;
    Attempt=0;
    LastChange=FPlatformTime::Seconds();
    NextPoll=0;
    return true;
}
void UNightForge::ClearProgress()
{
    Key.Reset();
    Line.Reset();
    Stage.Reset();
    Art.Reset();
    PreviewVersion.Reset();
    Title.Reset();
    Progress=TimeLeft=0;
    SampleStamp.Reset();
    AttemptedStamp.Reset();
    SampleId.Reset();
    SampleFile.Reset();
    SampleRig.Reset();
    SampleMesh=nullptr;
    Studying=false;
    Preview=nullptr;
    Take=nullptr;
    Waiting.Reset();
    Current.Reset();
    Wanted.Reset();
    TakeName.Reset();
    Camera=2;
    TakePaused=Screening=Advance=false;
    TakeRate=12;
    Playback=1.f;
    TakeTime=0;
    NextClipCheck=0;
    Error.Reset();
    Done=Attempt=0;
    NextPoll=0;
}
void UNightForge::Dismiss(UNightBook& Book)
{
    if(Busy())return;
    ClearProgress();
    Book.Pending.Reset();
    Book.PendingText.Reset();
    Book.Write();
}
FString UNightForge::Estimate() const
{
    if(TimeLeft<1.f)return {};
    if(TimeLeft<60.f)return TEXT("Under a minute");
    return FString::Printf(TEXT("About %d min"),FMath::Max(1,FMath::RoundToInt(TimeLeft/60.f)));
}
void UNightForge::ReadProgress(const TSharedPtr<FJsonObject>& Info,const FString& Directory)
{
    Stage=NightWork::ReadLine(Info,TEXT("stage"));
    Art=NightWork::ReadLine(Info,TEXT("art"));
    Title=NightWork::ReadLine(Info,TEXT("title"),32);
    double N;
    if(Info->TryGetNumberField(TEXT("fraction"),N))Progress=FMath::Clamp(float(N),0.f,1.f);
    if(Info->TryGetNumberField(TEXT("films"),N))Done=FMath::Clamp(int(N),0,64);
    TimeLeft=Info->TryGetNumberField(TEXT("seconds"),N)?FMath::Clamp(float(N),0.f,86400.f):0.f;
    auto& Files=IFileManager::Get();
    FString Revision3D=NightWork::ReadLine(Info,TEXT("fitting"),24);
    if(!Revision3D.IsEmpty() && Revision3D.IsNumeric() && Revision3D!=SampleStamp)
    {
        SampleId=Key;
#if !UE_BUILD_SHIPPING
        if(Key==TEXT("review"))SampleId=NightWork::ReadLine(Info,TEXT("id"),64);
#endif
        SampleFile=Directory/TEXT("fitting.pnf");
        SampleStamp=Revision3D;
    }
    FString Token=NightWork::ReadLine(Info,TEXT("slate"),32);
    if(Token.Len()==24 && Info->TryGetNumberField(TEXT("split"),N) && N>=.27 && N<=.69)
    {
        RequestedPath=Directory/TEXT("reel.jpg");
        ShotSplit=float(N);
        ShotLabel=NightWork::ReadLine(Info,TEXT("take"),32).Replace(TEXT("_"),TEXT(" ")).ToUpper();
        Wanted=Token;
    }
    const auto Picture=Directory/TEXT("preview.png");
    const auto Revision=NightWork::ReadLine(Info,TEXT("preview_version"));
    if((!Preview || (!Revision.IsEmpty() && Revision!=PreviewVersion)) && FApp::CanEverRender() &&
       Files.FileExists(*Picture) && Files.FileSize(*Picture)<16000000)
    {
        if(auto* Loaded=FImageUtils::ImportFileAsTexture2D(Picture))
        {
            Preview=Loaded;
            PreviewVersion=Revision;
        }
    }
}
// Decode at most one take at a time, and only when the production panel
// is open. No media file is read on the play thread while fighting.
void UNightForge::ShowTake(bool IsOpen,float Dt)
{
    if(!IsOpen || !Busy() || !FApp::CanEverRender())return;
    if(!SampleStamp.IsEmpty() && SampleStamp!=AttemptedStamp)LoadFitting();
    if(Studying && Orbiting)Turn=FMath::UnwindDegrees(Turn+Dt*24.f);
    if(Studying)return;
    if(Camera>0 && !TakePaused && Take)TakeTime=FMath::Fmod(TakeTime+Dt*(Screening?Playback:1.f),5.f);
    if(Pinned())return;
    if(Wanted.IsEmpty() || Waiting==Wanted || Current==Wanted || FPlatformTime::Seconds()<NextClipCheck)return;
    if(!Waiting.IsEmpty())return;
    const auto File=RequestedPath;
    const auto Ticket=Wanted;
    const auto Name=ShotLabel;
    const auto Split=ShotSplit;
    TWeakObjectPtr<UNightForge> Owner(this);
    auto Decoder=FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::JPEG);
    if(!Decoder.IsValid())return;
    NextClipCheck=FPlatformTime::Seconds()+2.;
    Waiting=Ticket;
    AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask,[File,Ticket,Name,Split,Owner,Decoder]()
    {
        TArray<uint8> Compressed;
        FString Version;
        TSharedPtr<FImage,ESPMode::ThreadSafe> Photo=MakeShared<FImage,ESPMode::ThreadSafe>();
        const int64 Bytes=IFileManager::Get().FileSize(*File);
        const bool Ok=Bytes>100 && Bytes<=5*1024*1024 &&
            FFileHelper::LoadFileToArray(Compressed,*File) &&
            FFileHelper::LoadFileToString(Version,*FPaths::ChangeExtension(File,TEXT("version"))) && Version==Ticket &&
            Decoder->SetCompressed(Compressed.GetData(),Compressed.Num()) &&
            ((Decoder->GetWidth()==3072 && Decoder->GetHeight()==2880) ||
             (Decoder->GetWidth()==7680 && Decoder->GetHeight()==5184)) &&
            FImageUtils::DecompressImage(Compressed.GetData(),Compressed.Num(),*Photo);
        AsyncTask(ENamedThreads::GameThread,[Photo,Ticket,Name,Split,Owner,Ok]()
        {
            UNightForge* J=Owner.Get();
            if(!J || J->Waiting!=Ticket)return;
            J->Waiting.Reset();
            if(!Ok || !J->Busy() || Ticket!=J->Wanted || J->Pinned() || J->Studying)return;
            UTexture2D* Image=FImageUtils::CreateTexture2DFromImage(*Photo);
            if(!Image)return;
            J->Take=Image;
            J->TakeRate=Photo->SizeX==7680 ? 24 : 12;
            J->Advance=false;
            J->TakeName=Name;
            J->SplitAt=Split;
            J->Current=Ticket;
            J->TakeTime=0;
            UE_LOG(LogTemp,Display,TEXT("Night take %s split %.4f at %d fps"),*Name,Split,J->TakeRate);
        });
    });
}
#if !UE_BUILD_SHIPPING
void UNightForge::Review(const FString& Directory)
{
    check(FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")));
    if(!Key.IsEmpty() && Key!=TEXT("review"))return;
    FString Data;
    TSharedPtr<FJsonObject> Info;
    if(!FFileHelper::LoadFileToString(Data,*(Directory/TEXT("status.json"))) ||
       !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data),Info) || !Info)return;
    Key=TEXT("review");
    NextPoll=TNumericLimits<double>::Max();
    Line=NightWork::ReadLine(Info,TEXT("message"));
    ReadProgress(Info,Directory);
}
#endif
void UNightForge::Update(UNightBook& Book,float Dt)
{
    if(!Local() && Key!=TEXT("review"))return;
    if(Key.IsEmpty() && !Book.Pending.IsEmpty())
    {
        Key=Book.Pending;
        LastChange=FPlatformTime::Seconds();
        Line=TEXT("Checking progress on Sabin");
    }
    double Now=FPlatformTime::Seconds();
    if(!Busy() || Now<NextPoll)return;
    NextPoll=Now+1.;
    const auto Directory=NightWork::Dir(Key);
    auto& Files=IFileManager::Get();

    FString Data;
    TSharedPtr<FJsonObject> Info;
    if(FFileHelper::LoadFileToString(Data,*(Directory/TEXT("status.json"))) &&
       FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data),Info) && Info &&
       NightWork::ReadLine(Info,TEXT("id"))==Key)
    {
        FString NewLine=NightWork::ReadLine(Info,TEXT("message"));
        if(!NewLine.IsEmpty() && NewLine!=Line)
        {
            Line=NewLine;
            LastChange=Now;
            UE_LOG(LogTemp,Display,TEXT("Night request: %s"),*Line);
        }
        ReadProgress(Info,Directory);
        double N;
        const FString& Status=Stage;
        if(Status==TEXT("export") || Status==TEXT("fetch"))NextPoll=Now+.20;
        if(Info->TryGetNumberField(TEXT("checked"),N))
        {
            double Age=double(FDateTime::UtcNow().ToUnixTimestamp())-N;
            if(Age>=-60. && Age<=65. && Status!=TEXT("reconnect"))
            {
                // A client started by a previous game session can still own
                // the file lock while a long film is in progress.
                LastChange=Now;
                Attempt=0;
            }
        }
        if(Status==TEXT("failed")){Error=Line;return;}
        if(Status==TEXT("ready"))
        {
            FString File=Directory/TEXT("result.pns");
            bool Importing=false;
            auto Rig=GetWorld()->GetSubsystem<UWardrobe>()->Receive(Key,File,Importing);
            if(Importing)
            {
                Line=TEXT("Measuring the body and critical zones");
                NextPoll=Now+.05;
                return;
            }
            if(!Rig)
            {
                Error=TEXT("The delivered skin failed its integrity check.");
                return;
            }
            if(Book.Publish(Key,UNightBook::Clean(Rig->Title,32),Book.PendingText))
            {
                FString Thumb=Directory/TEXT("portrait.png");
                if(Files.FileSize(*Thumb)>0 && Files.FileSize(*Thumb)<3*1024*1024)
                    Files.Copy(*(UWardrobe::CustomRoot()/(Key+TEXT(".png"))),*Thumb,true,true);
                Delivered=Key;
                ClearProgress();
                return;
            }
            Error=TEXT("Could not add this skin to your locker.");
            return;
        }
    }
    if(Handle.IsValid() && FPlatformProcess::IsProcRunning(Handle))return;
    if((!Handle.IsValid() && Attempt==0) || Now-LastChange>16.)
    {
        if(++Attempt<=3 && NightWork::Launch(Handle,Key))
        {
            LastChange=Now;
            return;
        }
        Error=TEXT("The Sabin client stopped. Reopen the game to reconnect.");
    }
}
