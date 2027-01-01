#include "NightVideo.h"
#include "NightPilot.h"
#include "HAL/IConsoleManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UnrealClient.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
struct FAtmosphereOption
{
    const TCHAR* Tag;
    const TCHAR* Key;
    bool FNightDisplay::* Flag;
};
constexpr FAtmosphereOption AtmosphereOptions[]={
    {TEXT("video.volume"),TEXT("VolumetricFog"),&FNightDisplay::Volume},
    {TEXT("video.shafts"),TEXT("SunShafts"),&FNightDisplay::Shafts},
    {TEXT("video.lamps"),TEXT("LampLight"),&FNightDisplay::LampGlow},
    {TEXT("video.flecks"),TEXT("AirborneDetail"),&FNightDisplay::Flecks},
    {TEXT("video.trails"),TEXT("SpeedTrails"),&FNightDisplay::SpeedTrails},
    {TEXT("video.biome"),TEXT("BiomeColor"),&FNightDisplay::BiomeColor},
    {TEXT("video.scenery"),TEXT("Scenery"),&FNightDisplay::Scenery},
    {TEXT("video.tracks"),TEXT("DeepTracks"),&FNightDisplay::Tracks},
};
}

const FNightDisplay& FNightVideo::ForController(const APlayerController* Controller)
{
    if(const auto* Pilot=Cast<ANightPilot>(Controller))return Pilot->DisplayOptions.Current;
    static const FNightDisplay Defaults;
    return Defaults;
}

const TCHAR* FNightVideo::ModeName(int Index)
{
    switch(Index)
    {
        case EWindowMode::Fullscreen:return TEXT("Fullscreen");
        case EWindowMode::WindowedFullscreen:return TEXT("Borderless");
        default:return TEXT("Windowed");
    }
}

const TCHAR* FNightVideo::QualityName(int Index)
{
    return Index==2?TEXT("Performance"):Index==1?TEXT("Balanced"):TEXT("Quality");
}

void FNightVideo::ApplyQuality(int Quality)
{
    // Load once per process. Rebuilding a controller on travel must never
    // capture the fast preset as the player's original device settings.
    struct FPass
    {
        const TCHAR* Name;
        const TCHAR* Balanced;
        const TCHAR* Performance;
        FString Original;
        FPass(const TCHAR* N,const TCHAR* B,const TCHAR* P):Name(N),Balanced(B),Performance(P){}
    };
    static FPass Passes[]={
        {TEXT("r.Shadow.CSM.MaxCascades"),TEXT("3"),TEXT("2")},
        {TEXT("r.Shadow.MaxCSMResolution"),TEXT("1536"),TEXT("1024")},
        {TEXT("r.SSR.Quality"),TEXT("1"),TEXT("0")},
        {TEXT("r.BloomQuality"),TEXT("3"),TEXT("3")},
        {TEXT("r.AmbientOcclusionLevels"),TEXT("1"),TEXT("0")},
        {TEXT("r.VolumetricFog"),TEXT("0"),TEXT("0")},
        {TEXT("r.LightFunctionAtlas"),TEXT("0"),TEXT("0")},
        {TEXT("r.Tonemapper.Quality"),TEXT("3"),TEXT("2")},
        {TEXT("r.DepthOfFieldQuality"),nullptr,TEXT("0")},
        {TEXT("r.LensFlareQuality"),nullptr,TEXT("0")},
        {TEXT("r.SkyAtmosphere.FastSkyLUT"),nullptr,TEXT("1")},
        {TEXT("r.Shadow.RadiusThreshold"),nullptr,TEXT("0.07")}
    };
    static int Applied=0;
    if(Applied==Quality)return;
    auto& Vars=IConsoleManager::Get();
    int Changed=0;
    for(auto& Pass:Passes)
    {
        IConsoleVariable* Var=Vars.FindConsoleVariable(Pass.Name);
        if(!Var || Var->TestFlags(ECVF_ReadOnly))
        {
            UE_LOG(LogTemp,Warning,TEXT("Night video unavailable %s"),Pass.Name);
            continue;
        }
        if(Pass.Original.IsEmpty())Pass.Original=Var->GetString();
        const TCHAR* Target=Quality==2?Pass.Performance:Quality==1?Pass.Balanced:nullptr;
        if(!Target && !Applied)continue;
        Var->Set(Target?Target:*Pass.Original,ECVF_SetByGameOverride);
        const float Expected=FCString::Atof(Target?Target:*Pass.Original);
        if(FMath::IsNearlyEqual(Var->GetFloat(),Expected))++Changed;
        else UE_LOG(LogTemp,Warning,TEXT("Night video override %s remains %s"),Pass.Name,*Var->GetString());
    }
    Vars.CallAllConsoleVariableSinks();
    Applied=Quality;
    UE_LOG(LogTemp,Display,TEXT("Night video %s, verified %d settings"),QualityName(Applied),Changed);
}

FString FNightVideo::SizeLabel() const
{
    return FString::Printf(TEXT("%d × %d"),Draft.Size.X,Draft.Size.Y);
}

void FNightVideo::LoadCounter()
{
    const FNightDisplay Defaults;
    for(const auto& Option:AtmosphereOptions)
    {
        auto& Value=Current.*Option.Flag;
        Value=Defaults.*Option.Flag;
        if(GConfig)GConfig->GetBool(TEXT("PromptsNight.Video"),Option.Key,Value,GGameUserSettingsIni);
    }
    Current.Counter=false;
    Current.Quality=0;
    if(GConfig)GConfig->GetInt(TEXT("PromptsNight.Video"),TEXT("QualityPreset"),Current.Quality,GGameUserSettingsIni);
    if(GConfig)GConfig->GetBool(TEXT("PromptsNight.Video"),TEXT("ShowFrameRate"),Current.Counter,GGameUserSettingsIni);
#if !UE_BUILD_SHIPPING
    const TCHAR* Cmd=FCommandLine::Get();
    if(FParse::Param(Cmd,TEXT("NightSandbox")))
    {
        if(FParse::Param(Cmd,TEXT("NightFps")))Current.Counter=true;
        for(const auto& Option:AtmosphereOptions)Current.*Option.Flag=Defaults.*Option.Flag;
        Current.Quality=0;
        FParse::Value(Cmd,TEXT("NightQuality="),Current.Quality);
    }
#endif
    Current.Quality=FMath::Clamp(Current.Quality,0,2);
    ApplyQuality(Current.Quality);
}

int FNightVideo::SampleRate(uint64 Frame,double Now)
{
    // One wall-clock sample per engine frame. The game can redraw its
    // canvas twice during a resize and can pause simulation in a menu.
    if(SampleStart<0. || Now<LastTime || Now-LastTime>1. || Frame<LastFrame)
    {
        SampleStart=LastTime=Now;
        SampleFirst=LastFrame=Frame;
        Rate=0;
    }
    else if(LastFrame!=Frame)
    {
        LastTime=Now;
        LastFrame=Frame;
        if(Now-SampleStart>=.5)
        {
            Rate=FMath::Clamp(FMath::RoundToInt32(double(Frame-SampleFirst)/(Now-SampleStart)),1,999);
            SampleFirst=Frame;
            SampleStart=Now;
        }
    }
    return Rate;
}

void FNightVideo::Open(UWorld* World)
{
    Restore();
    auto* Settings=GEngine->GetGameUserSettings();
    auto* Client=World?World->GetGameViewport():nullptr;
    FViewport* View=Client?Client->Viewport:nullptr;
    Current.Mode=int(View?View->GetWindowMode():Settings->GetFullscreenMode());
    Current.Size=View?View->GetSizeXY():Settings->GetScreenResolution();
    Desktop=Settings->GetDesktopResolution();
    if(Desktop.X<=0 || Desktop.Y<=0)Desktop=FIntPoint(1920,1080);
    if(Current.Size.X<=0 || Current.Size.Y<=0 || Current.Mode==EWindowMode::WindowedFullscreen)
        Current.Size=Desktop;
    Current.Sync=Settings->IsVSyncEnabled();
    Current.Rate=FMath::RoundToInt(Settings->GetFrameRateLimit());
    float Normalized,Percent,Minimum,Maximum;
    Settings->GetResolutionScaleInformationEx(Normalized,Percent,Minimum,Maximum);
    Current.Scale=Percent>0?FMath::RoundToInt(Percent):100;
#if !UE_BUILD_SHIPPING
    // Offscreen review must never resize or save over the player's display.
    Test=FParse::Param(FCommandLine::Get(),TEXT("NightSandbox"));
#endif
    Draft=Current;
    Enumerate(true);
}

void FNightVideo::Enumerate(bool Preserve)
{
    Sizes.Reset();
    if(Draft.Mode==EWindowMode::WindowedFullscreen)
    {
        Sizes.Add(Desktop);
        Draft.Size=Desktop;
        return;
    }
    TArray<FIntPoint> Choices;
    const bool Window=Draft.Mode==EWindowMode::Windowed;
    if(Window)
    {
        UKismetSystemLibrary::GetConvenientWindowedResolutions(Choices);
        for(FIntPoint Size:{FIntPoint(960,540),FIntPoint(1280,720),FIntPoint(1440,810),
            FIntPoint(1600,900),FIntPoint(1920,1080),FIntPoint(2560,1440)})Choices.AddUnique(Size);
    }
    else
    {
        UKismetSystemLibrary::GetSupportedFullscreenResolutions(Choices);
        Choices.AddUnique(Desktop);
    }
    for(const auto& Size:Choices)
    {
        if(Size.X<800 || Size.Y<500 || Size.Y>Size.X)continue;
        if(Window && (Size.X>Desktop.X || Size.Y+52>Desktop.Y))continue;
        Sizes.AddUnique(Size);
    }
    if(Draft.Mode==Current.Mode)Sizes.AddUnique(Current.Size);
    if(Sizes.IsEmpty())Sizes.Add(FIntPoint(FMath::Min(960,Desktop.X),FMath::Min(540,Desktop.Y)));
    Sizes.Sort([](const FIntPoint& A,const FIntPoint& B){return A.X==B.X?A.Y<B.Y:A.X<B.X;});
    if(Preserve && Sizes.Contains(Draft.Size))return;
    Draft.Size=Draft.Mode==Current.Mode?Current.Size:Window?Sizes.Last():Desktop;
    if(Window && Draft.Mode!=Current.Mode && Sizes.Contains(FIntPoint(1600,900)))Draft.Size=FIntPoint(1600,900);
}

void FNightVideo::Pick(const FString& Tag)
{
    if(Waiting())return;
    if(Tag.StartsWith(TEXT("video.mode.")))
    {
        const int Index=FCString::Atoi(*Tag.RightChop(11));
        if(Index!=Draft.Mode && Index>=0 && Index<=2)
        {
            Draft.Mode=Index;
            Enumerate(false);
        }
    }
    for(const auto& Option:AtmosphereOptions)
        if(Tag==Option.Tag)Draft.*Option.Flag=!(Draft.*Option.Flag);
    if(Tag==TEXT("video.sync"))Draft.Sync=!Draft.Sync;
    if(Tag==TEXT("video.counter"))Draft.Counter=!Draft.Counter;
    const int Sign=Tag.EndsWith(TEXT(".next"))?1:-1;
    if(Tag.StartsWith(TEXT("video.size.")) && Sizes.Num()>1)
        Draft.Size=Sizes[(Sizes.IndexOfByKey(Draft.Size)+Sizes.Num()+Sign)%Sizes.Num()];
    auto Change=[Sign](int& Value,TArray<int> Options)
    {
        const int At=Options.IndexOfByKey(Value);
        Value=Options[(At==INDEX_NONE?0:(At+Sign+Options.Num())%Options.Num())];
    };
    if(Tag.StartsWith(TEXT("video.rate.")))Change(Draft.Rate,{30,45,60,75,90,120,144,165,240,0});
    if(Tag.StartsWith(TEXT("video.quality.")))Change(Draft.Quality,{0,1,2});
    if(Tag.StartsWith(TEXT("video.scale.")))Change(Draft.Scale,{60,70,80,90,100});
}

void FNightVideo::Resize(const FNightDisplay& Value)
{
    if(Test)return;
    auto* Settings=GEngine->GetGameUserSettings();
    Settings->SetFullscreenMode(EWindowMode::Type(Value.Mode));
    Settings->SetScreenResolution(Value.Size);
    Settings->ApplyResolutionSettings(false);
}

bool FNightVideo::Try()
{
    if(!Changed() || Waiting())return false;
    if(Current.Mode==Draft.Mode && Current.Size==Draft.Size)
    {
        Keep();
        return true;
    }
    Resize(Draft);
    Deadline=FPlatformTime::Seconds()+15.;
    return false;
}

void FNightVideo::Keep()
{
    if(!Test)
    {
        auto* Settings=GEngine->GetGameUserSettings();
        if(Waiting())Settings->ConfirmVideoMode();
        Settings->SetVSyncEnabled(Draft.Sync);
        Settings->SetFrameRateLimit(Draft.Rate);
        Settings->SetResolutionScaleValueEx(float(Draft.Scale));
        Settings->ApplyNonResolutionSettings();
        if(GConfig && Current.Counter!=Draft.Counter)
            GConfig->SetBool(TEXT("PromptsNight.Video"),TEXT("ShowFrameRate"),Draft.Counter,GGameUserSettingsIni);
        if(GConfig && Current.Quality!=Draft.Quality)
            GConfig->SetInt(TEXT("PromptsNight.Video"),TEXT("QualityPreset"),Draft.Quality,GGameUserSettingsIni);
        if(GConfig)for(const auto& Option:AtmosphereOptions)
            if(Current.*Option.Flag!=Draft.*Option.Flag)
                GConfig->SetBool(TEXT("PromptsNight.Video"),Option.Key,Draft.*Option.Flag,GGameUserSettingsIni);
        Settings->SaveSettings();
    }
    Deadline=0.;
    ApplyQuality(Draft.Quality);
    if(Current.Counter!=Draft.Counter)SampleStart=-1.;
    Current=Draft;
}

void FNightVideo::Restore()
{
    if(Waiting())Resize(Current);
    Deadline=0.;
    Draft=Current;
}

int FNightVideo::Seconds() const
{
    return FMath::Clamp(FMath::CeilToInt(Deadline-FPlatformTime::Seconds()),0,15);
}
