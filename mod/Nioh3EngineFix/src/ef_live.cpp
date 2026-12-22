// ef_live.cpp - see ef_live.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "diag_feed.h"
#include "ef_features.h"
#include "ef_live.h"
#include "ef_runtime.h"
#include "iatshim.h"
#include "../../perf/kicklimit.h"
#include "../../perf/diag_site.h"
#include "../../perf/cbvupload.h"
#include "../../perf/gpuopt.h"
#include "../../perf/lever.h"
#include "../../perf/samelook.h"

using efrt::Log;

namespace eflive {

// fast-testing LiveCtl 'Tuning.<key> = v': [Tuning] values that the installed code reads at use time. PP_Period is the
// PP cave's mask (read on every sweep decision); the same-look values are read per clipmap visit / frame (samelook.cpp).
// Everything else in [Tuning] is consumed at boot (relaunch-required; notes\fast-testing.md has the table).
bool Tuning(const char* key, const char* val, char* reply, size_t n) {
    if (!_stricmp(key, "Look")) {  // 2.0.28: Color Filters owns the look (its page / Nioh3ColorFilters.ini; cf_look.cpp draws it)
        snprintf(reply, n, "Look: the color filter is Color Filters' now (its page or Nioh3ColorFilters.ini [Look])");
        return false;
    }
    if (!_stricmp(key, "IATS")) {  // #914 IATS live A/B (LiveCtl only): 1 = real kernel32 pointers, 0 = the loader's shims
        const bool on = atoi(val) != 0;
        const int k = iatshim::Live(on, &iatshim::RealStore);
        snprintf(reply, n, "IATS = %d (%d of %d slots)", on ? 1 : 0, k, iatshim::g_nrecs);
        Log("LIVE tuning: %s", reply);
        return iatshim::g_nrecs > 0;
    }
    // M5 F2: the levers' own LiveCtl keys, asked in this order (lever.h); the first one that knows the key answers.
    static const lever::TuningFn kLeverTuning[] = {
        &gpuopt::SetVrsTuning,     // #119730 VrsMode / VrsWideExclude (vrs_ceiling.cpp)
        &kicklimit::SetTuning,     // 1.7.58-bk1 KL_Div (kicklimit.cpp)
        &diag::Tuning,             // the profilers' own keys (Probe tool sink)
        &cbvupload::SetTuning,     // 1.7.60-cbu1 CBS / CBN / CBT / CBSTATS (cbvupload.cpp)
        &samelook::SetTuning,
        &effeatures::Tuning,       // the fixes in their own files (ef_features.cpp)
    };
    for (lever::TuningFn f : kLeverTuning)
        if (f(key, val, reply, n)) return true;
    return false;
}

}  // namespace eflive
