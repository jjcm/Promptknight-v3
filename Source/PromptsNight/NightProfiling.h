#pragma once

// Editor profiling only. Each value is the sum of calls on one frame.
// Fighter includes its own bot and animation time. Pilot includes sound.
#if !UE_BUILD_SHIPPING
#include "ProfilingDebugging/CsvProfiler.h"
CSV_DECLARE_CATEGORY_EXTERN(PromptKnight);
#define NIGHT_TIMED_SCOPE(Name) CSV_SCOPED_TIMING_STAT(PromptKnight,Name)
#else
#define NIGHT_TIMED_SCOPE(Name)
#endif
