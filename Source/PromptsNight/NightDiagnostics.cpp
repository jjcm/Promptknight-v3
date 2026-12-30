#include "NightDiagnostics.h"
#include "NightPacing.h"
#include "NightFighter.h"
#include "NightPilot.h"
#include "NightRules.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include <atomic>

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#else
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#if PLATFORM_MAC
#include "NightMacFault.h"
#endif
#endif

namespace NightDiagnostics
{
namespace
{
    FString Path;
    double Started=0.;
    uint32 Process=0;
    uint64 SessionBytes=0;
    FDelegateHandle ErrorHandle,ShutdownHandle;
    std::atomic_flag Reported=ATOMIC_FLAG_INIT;
    std::atomic_flag FinalReport=ATOMIC_FLAG_INIT;
#if PLATFORM_WINDOWS
    HANDLE Out=INVALID_HANDLE_VALUE;
    bool Active(){return Out!=INVALID_HANDLE_VALUE;}
#else
    int Out=-1;
    bool Active(){return Out>=0;}
#endif

    // The crash delegate can run on a faulting thread. Do not allocate, lock,
    // call UE_LOG or walk the stack here. Leave Unreal's crash handler installed.
    void Append(const char* Bytes,int Size)
    {
        if(!Active() || Size<=0)return;
#if PLATFORM_WINDOWS
        DWORD Written=0;
        ::WriteFile(Out,Bytes,DWORD(Size),&Written,nullptr);
#else
        const auto Written=::write(Out,Bytes,size_t(Size));
        (void)Written;
#endif
    }

    bool Symbol(TCHAR C)
    {
        return (C>='A' && C<='Z') || (C>='a' && C<='z') || (C>='0' && C<='9') || C=='_';
    }

    // Extract native frame addresses and scoped function names only. UE's
    // arbitrary error messages can include sensitive command lines and paths.
    template<int Count>
    void Frames(const TCHAR (&Text)[Count])
    {
        int Rows=0;
        for(int I=0;I<Count && Text[I] && Rows<48;)
        {
            int Start=I;
            while(I<Count && Text[I] && Text[I]!='\n' && Text[I]!='\r')++I;
            const int End=I;
            while(I<Count && (Text[I]=='\n' || Text[I]=='\r'))++I;
            char Row[256];
            int N=0;
            for(int J=Start;J+2<End && N<216;++J)
            {
                if(Text[J]=='0' && (Text[J+1]=='x' || Text[J+1]=='X'))
                {
                    int K=J+2;
                    while(K<End && ((Text[K]>='0' && Text[K]<='9') || (Text[K]>='A' && Text[K]<='F') ||
                          (Text[K]>='a' && Text[K]<='f')))++K;
                    if(K-J>2 && K-J<=18)
                    {
                        for(int L=J;L<K;++L)Row[N++]=char(Text[L]);
                        Row[N++]=' ';
                    }
                    J=K-1;
                }
                else if(J>Start && Text[J]==':' && Text[J+1]==':' && Symbol(Text[J-1]) && Symbol(Text[J+2]))
                {
                    int L=J-1,R=J+2;
                    while(L>Start && Symbol(Text[L-1]))--L;
                    while(R<End && Symbol(Text[R]))++R;
                    if(R<End && (Text[R]=='(' || Text[R]==' ' || Text[R]=='+' || Text[R]=='[') && R-L<=115 && N+R-L<250)
                    {
                        while(L<R)Row[N++]=char(Text[L++]);
                        Row[N++]=' ';
                    }
                    J=R-1;
                }
            }
            if(N)
            {
                Row[N-1]='\n';
                Append(Row,N);
                ++Rows;
            }
        }
    }

    template<int Count>
    bool Has(const TCHAR (&Text)[Count],const char* Literal)
    {
        for(int I=0;I<Count && Text[I];++I)
        {
            int J=0;
            while(Literal[J] && I+J<Count && Text[I+J]==TCHAR(Literal[J]))++J;
            if(!Literal[J])return true;
        }
        return false;
    }

    void Details()
    {
        const char* Types[]={"SIGSEGV","SIGABRT","SIGBUS","SIGILL","SIGFPE","SIGTRAP","EXCEPTION_ACCESS_VIOLATION",
            "EXCEPTION_STACK_OVERFLOW","Assertion failed","Fatal error","GPU Crashed","Out of memory","Out of video memory",
            "DXGI_ERROR_DEVICE_REMOVED","VK_ERROR_DEVICE_LOST","Metal","lws_cancel_service"};
        for(const char* Type:Types)
        {
            if(!Has(GErrorExceptionDescription,Type) && !Has(GErrorHist,Type))continue;
            int N=0;
            while(Type[N])++N;
            Append(Type,N);
            Append("\n",1);
        }
        Frames(GErrorExceptionDescription);
        Frames(GErrorHist);
    }

    void OnError()
    {
        if(Reported.test_and_set())return;
        constexpr char Marker[]="\n*** CRASH - Unreal system error ***\n";
        Append(Marker,sizeof(Marker)-1);
        Details();
    }

    void OnFinalError()
    {
        if(FinalReport.test_and_set())return;
        // On Windows the first callback can precede the engine's stack capture.
        if(!Reported.test_and_set())
        {
            constexpr char Marker[]="\n*** CRASH - Unreal shutdown after error ***\n";
            Append(Marker,sizeof(Marker)-1);
            Details();
        }
#if PLATFORM_WINDOWS
        else Details();
#endif
    }

    void Line(const FString& Message)
    {
        if(!Active() || SessionBytes>=512*1024)return;
        const FString Text=FString::Printf(TEXT("%s +%.2fs pid=%u %s\n"),*FDateTime::UtcNow().ToIso8601(),
            FPlatformTime::Seconds()-Started,Process,*Message);
        FTCHARToUTF8 Utf8(*Text);
        Append(Utf8.Get(),Utf8.Length());
        SessionBytes+=Utf8.Length();
    }

    // The controller can tick halfway through a frame. Timestamp the
    // boundary itself, then attribute the interval to the phase observed
    // while that frame ran. Skip idle lobbies and missing controllers.
    FDelegateHandle FrameHandle;
    FNightPacing Window;
    const TCHAR* Playing=nullptr;
    double Boundary=0.;
    bool Observed=false;

    void BeginFrame()
    {
        const double Now=FPlatformTime::Seconds();
        if(Observed && Boundary>0.)Window.Add(Boundary,Now);
        Boundary=Now;
        Observed=false;
    }

    void FlushPacing()
    {
        if(!Window.Count)return;
        if(SessionBytes<512*1024)
        {
            auto Upper=[](int Percent)
            {
                const int Bin=Window.PercentileBin(Percent);
                return Bin==FNightPacing::Overflow?FString(TEXT(">250")):FString::Printf(TEXT("%.2f"),Bin*.25);
            };
            Line(FString::Printf(TEXT("pacing %s n=%d from=%.4f to=%.4f ms=%.3f p95=%s p99=%s peak=%.3f at=%.4f over25=%d over50=%d over100=%d"),
                 Playing,Window.Count,Window.First-Started,Window.End-Started,Window.TotalUs*.001,
                 *Upper(95),*Upper(99),Window.PeakUs*.001,Window.PeakAt-Started,Window.Over25,Window.Over50,Window.Over100));
        }
        Window=FNightPacing{};
    }
}

void Start()
{
    if(Active() || IsRunningCommandlet() || GIsEditor)return;
    const FString Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectLogDir());
    IPlatformFile& Files=IPlatformFile::GetPlatformPhysical();
    if(!Files.CreateDirectoryTree(*Dir))return;
    Path=Dir/TEXT("PromptKnight-Crash.log");
    // Append on relaunch, so opening the game to find the log keeps the crash.
    if(Files.FileSize(*Path)>1024*1024)
    {
        const FString Backup=Dir/TEXT("PromptKnight-Crash.previous.log");
        if(!Files.FileExists(*Backup) || Files.DeleteFile(*Backup))Files.MoveFile(*Backup,*Path);
    }
    UPTRINT Base=0;
#if PLATFORM_WINDOWS
    Out=::CreateFileW(*Path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                      nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    Base=reinterpret_cast<UPTRINT>(::GetModuleHandleW(nullptr));
#else
    Out=::open(TCHAR_TO_UTF8(*Path),O_CREAT|O_WRONLY|O_APPEND|O_CLOEXEC|O_NOFOLLOW,0600);
    Dl_info Image{};
    if(dladdr(reinterpret_cast<const void*>(&Start),&Image))Base=reinterpret_cast<UPTRINT>(Image.dli_fbase);
#endif
    if(!Active())return;
    Process=FPlatformProcess::GetCurrentProcessId();
    Started=FPlatformTime::Seconds();
    SessionBytes=0;
    Boundary=0.;
    Observed=false;
    Playing=nullptr;
    Window=FNightPacing{};
    FrameHandle=FCoreDelegates::OnBeginFrame.AddStatic(&BeginFrame);
#if PLATFORM_MAC
    if(!FPlatformMisc::IsDebuggerPresent())NightMacFault::Start(Out);
#endif
    Reported.clear();
    FinalReport.clear();
    ErrorHandle=FCoreDelegates::OnHandleSystemError.AddStatic(&OnError);
    ShutdownHandle=FCoreDelegates::OnShutdownAfterError.AddStatic(&OnFinalError);
    FString Version;
    GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"),TEXT("ProjectVersion"),Version,GGameIni);
    Line(FString::Printf(TEXT("=== PromptKnight %s %hs %s image=0x%llx ==="),*Version,
        FPlatformProperties::IniPlatformName(),UE_BUILD_SHIPPING?TEXT("Shipping"):TEXT("Development"),static_cast<uint64>(Base)));
}

void Event(const char* Label,int A,int B)
{
    if(!Active())return;
    if(A<0 && B<0)Line(FString(ANSI_TO_TCHAR(Label)));
    else if(B<0)Line(FString::Printf(TEXT("%s %d"),ANSI_TO_TCHAR(Label),A));
    else Line(FString::Printf(TEXT("%s %d %d"),ANSI_TO_TCHAR(Label),A,B));
}

void Observe(const ANightPilot& Pilot,const ANightState& Match)
{
    if(!Active())return;
    static double Next=0.;
    static int Previous=-1;
    const int Role=int(Pilot.GetNetMode());
    const auto* F=Pilot.Fighter();
    const int State=!IsValid(F)?0:F->Place?1:F->Downed?2:F->Ride?3:F->Gliding?4:5;
    const int Current=(((int(Match.Phase)*16+int(Pilot.Screen))*16+int(Pilot.Modal))*8+Role)*8+State;
    const double Now=FPlatformTime::Seconds();
    static const TCHAR* Phases[]={TEXT("lobby"),TEXT("room"),TEXT("countdown"),TEXT("drop"),TEXT("battle"),TEXT("results")};
    const TCHAR* ActivePhase=Match.Phase>=ENightPhase::Countdown && Match.Phase<=ENightPhase::Battle?
        Phases[int(Match.Phase)]:nullptr;
    if(Playing!=ActivePhase || Window.TotalUs>=15000000)FlushPacing();
    Playing=ActivePhase;
    Observed=Playing!=nullptr;
    if(Current==Previous && Now<Next)return;
    Previous=Current;
    Next=Now+15.;
    static const TCHAR* Screens[]={TEXT("play"),TEXT("locker"),TEXT("lab"),TEXT("multiplayer"),TEXT("room"),TEXT("field"),TEXT("result"),TEXT("profile")};
    static const TCHAR* States[]={TEXT("none"),TEXT("finished"),TEXT("downed"),TEXT("riding"),TEXT("gliding"),TEXT("on-foot")};
    const TCHAR* Net=Role==NM_Client?TEXT("guest"):Role==NM_ListenServer?TEXT("host"):Role==NM_DedicatedServer?TEXT("server"):TEXT("solo");
    Line(FString::Printf(TEXT("phase=%s screen=%s panel=%d net=%s player=%s alive=%d/%d crew=%d"),
        int(Match.Phase)<UE_ARRAY_COUNT(Phases)?Phases[int(Match.Phase)]:TEXT("?"),
        int(Pilot.Screen)<UE_ARRAY_COUNT(Screens)?Screens[int(Pilot.Screen)]:TEXT("?"),
        int(Pilot.Modal),Net,States[State],int(Match.Alive),int(Match.Field),Match.Roster.Num()));
}

bool Reveal()
{
    if(!Active())return false;
    FPlatformProcess::ExploreFolder(*Path);
    return true;
}

void Stop()
{
    if(!Active())return;
    FCoreDelegates::OnHandleSystemError.Remove(ErrorHandle);
    FCoreDelegates::OnShutdownAfterError.Remove(ShutdownHandle);
    FCoreDelegates::OnBeginFrame.Remove(FrameHandle);
    if(!Reported.test_and_set())
    {
        FlushPacing();
        Line(TEXT("=== clean exit ==="));
    }
#if PLATFORM_WINDOWS
    ::CloseHandle(Out);
    Out=INVALID_HANDLE_VALUE;
#else
#if PLATFORM_MAC
    NightMacFault::Stop();
#endif
    ::close(Out);
    Out=-1;
#endif
}
}
