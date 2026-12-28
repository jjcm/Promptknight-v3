// Read scheduling flags only for the explicit Unreal children of check_crew.
// Build on macOS with clang++ -O2 -std=c++17 -dynamiclib -o Saved/CrewPulse.dylib Tools/Network/pulse.cpp
#include <libproc.h>
#include <mach/task_policy.h>
#include <unistd.h>
#include <cstdint>

extern "C" int CrewPulse(int pid, std::uint64_t* rss, int* priority, int* niceLevel)
{
    proc_taskallinfo info{};
    if(pid<=0 || proc_pidinfo(pid,PROC_PIDTASKALLINFO,0,&info,sizeof(info))!=sizeof(info) ||
        info.pbsd.pbi_ppid!=static_cast<std::uint32_t>(getpid()))return -1;
    *rss=info.ptinfo.pti_resident_size;
    *priority=info.ptinfo.pti_priority;
    *niceLevel=info.pbsd.pbi_nice;
    return (info.pbsd.pbi_flags & PROC_FLAG_SUPPRESSED)!=0;
}
