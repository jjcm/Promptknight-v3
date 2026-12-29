#pragma once
// Packaged Macs without CrashReportClient leave faults to macOS. Record the
// instruction and return address before letting macOS produce its native report.
// Never override a handler installed by Unreal, the debugger or other tools.
#include <atomic>
#include <signal.h>
#include <stdint.h>
#include <sys/ucontext.h>
#if defined(__arm64__)
#include <mach/arm/thread_status.h>
#endif
#include <unistd.h>

namespace NightMacFault
{
    static_assert(std::atomic<int>::is_always_lock_free);
    static std::atomic<int> Descriptor{-1};
    struct Entry { int Number; const char* Name; bool Installed; struct sigaction Original{}; };
    static Entry Signals[]={{SIGSEGV,"SIGSEGV",false},{SIGBUS,"SIGBUS",false},{SIGILL,"SIGILL",false},
        {SIGFPE,"SIGFPE",false},{SIGABRT,"SIGABRT",false},{SIGTRAP,"SIGTRAP",false}};
    static struct sigaction Default{};

    // Stack storage only. No string formatting, allocator, locks, or stack walk.
    struct Record
    {
        char Data[196];
        int Count=0;
        void Add(const char* Word)
        {
            while(*Word && Count<int(sizeof(Data)))Data[Count++]=*Word++;
        }
        void Address(const char* Key,uintptr_t Value)
        {
            Add(Key);
            for(int Shift=60;Shift>=0 && Count<int(sizeof(Data));Shift-=4)
                Data[Count++]="0123456789abcdef"[(Value>>Shift)&15];
        }
    };
    static void Capture(int Number,siginfo_t* Info,void* State)
    {
        ::sigaction(Number,&Default,nullptr);
        const int File=Descriptor.load(std::memory_order_relaxed);
        if(File>=0)
        {
            Record Row;
            Row.Add("\n*** CRASH - macOS ");
            for(const auto& S:Signals)if(Number==S.Number)Row.Add(S.Name);
            Row.Add(" ***");
            const auto* Frame=static_cast<const ucontext_t*>(State);
            if(Frame && Frame->uc_mcontext)
            {
                const auto& Reg=Frame->uc_mcontext->__ss;
#if defined(__arm64__)
                Row.Address(" pc=0x",arm_thread_state64_get_pc(Reg));
                Row.Address(" lr=0x",arm_thread_state64_get_lr(Reg));
#elif defined(__x86_64__)
                Row.Address(" pc=0x",Reg.__rip);
#endif
            }
            if(Info && (Number==SIGSEGV || Number==SIGBUS))
                Row.Address(" fault=0x",reinterpret_cast<uintptr_t>(Info->si_addr));
            Row.Add("\n");
            const auto Written=::write(File,Row.Data,size_t(Row.Count));
            (void)Written;
        }
        // A synchronous memory or instruction fault re-executes at the original
        // PC under SIG_DFL. Software signals and traps must be re-delivered.
        if(!Info || Info->si_code<=0 || Number==SIGABRT || Number==SIGTRAP)::raise(Number);
    }
    static void Start(int File)
    {
        Default.sa_handler=SIG_DFL;
        sigemptyset(&Default.sa_mask);
        struct sigaction Action{};
        Action.sa_flags=SA_SIGINFO|SA_ONSTACK;
        Action.sa_sigaction=&Capture;
        sigemptyset(&Action.sa_mask);
        Descriptor.store(File,std::memory_order_relaxed);
        for(auto& S:Signals)
        {
            struct sigaction Old{};
            if(::sigaction(S.Number,nullptr,&Old)==0 && Old.sa_handler==SIG_DFL)
            {
                S.Original=Old;
                S.Installed=::sigaction(S.Number,&Action,nullptr)==0;
            }
        }
    }
    static void Stop()
    {
        Descriptor.store(-1,std::memory_order_relaxed);
        for(auto& S:Signals)
        {
            struct sigaction Current{};
            if(S.Installed && ::sigaction(S.Number,nullptr,&Current)==0 &&
               (Current.sa_flags&SA_SIGINFO) && Current.sa_sigaction==&Capture)
                ::sigaction(S.Number,&S.Original,nullptr);
            S.Installed=false;
        }
    }
}
