// ef_stats.cpp - see ef_stats.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <string>

#include "ef_features.h"
#include "ef_runtime.h"
#include "ef_stats.h"
#include "../../loading/ptstart.h"
#include "../../perf/vfxstats.h"
#include "../../perf/asyncslots.h"
#include "../../perf/cbvupload.h"
#include "../../perf/drawprep.h"
#include "../../perf/dsubcount.h"
#include "../../perf/extraperf.h"
#include "../../perf/fgstamp.h"
#include "../../perf/gimerge.h"
#include "../../perf/gpu_uploadheap.h"
#include "../../perf/gpuopt.h"
#include "../../perf/lever.h"
#include "../../perf/meshflags.h"
#include "../../perf/mirrorhooks.h"
#include "../../perf/pso_client.h"
#include "../../perf/psojournal.h"
#include "../../perf/psomemo.h"
#include "../../perf/samelook.h"
#include "../../perf/scenemirror.h"
#include "../../perf/tilestats.h"
#include "../../shared/gamerva.h"

using efrt::Log;

namespace efstats {
namespace {

// ---- gpuopt status: StatusLine() reports rates since its previous call, so only this thread calls it (every 2 s) and
// the mod menu reads the cached copy.
SRWLOCK g_gpuStatusLock = SRWLOCK_INIT;
char g_gpuStatus[256] = "";
void GpuOptRefresh() {
    if (gpuopt::GetState() == gpuopt::State::Off) return;
    char b[256];
    gpuopt::StatusLine(b, sizeof(b));
    AcquireSRWLockExclusive(&g_gpuStatusLock);
    snprintf(g_gpuStatus, sizeof(g_gpuStatus), "%s", b);
    ReleaseSRWLockExclusive(&g_gpuStatusLock);
}

int64_t Qpf() {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f.QuadPart;
}

void AsyncLines(bool slot0On) {  // the live slot table, .bss 0x45C0460
    const uint8_t* const base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const uint8_t* tb = base + Grva(0x45C0460);
    int n = 0; char sl[64] = ""; size_t o = 0;
    for (int i = 0; i < 13; ++i)
        if (tb[12 * i] && *reinterpret_cast<const uint32_t*>(tb + 12 * i + 8) == (uint32_t)i) { ++n; o += snprintf(sl + o, sizeof sl - o, " %d", i); }
    Log("stats/s ASYNC: %d async compute queue(s), slots%s (AS0 %s)", n, n ? sl : " -", slot0On ? "applied" : "off");
    char ab[400];
    asyncslots::StatusLine(ab, sizeof ab, reinterpret_cast<uintptr_t>(base));
    if (ab[0]) Log("stats/s %s", ab);
}

void LeverLines() {  // M5 F2: the levers' 30 s lines, one table (lever.h); each is empty when off
    static const lever::StatusRow kLeverStats[] = {
        {"%s", 1024, [](char* b, unsigned n) { samelook::StatusLine(b, n, 30); }},  // 1.7.49 VSMA / LPVR / SKYR / FOGT / CLDR
        {"%s", 1024, [](char* b, unsigned n) { extraperf::StatusLine(b, n); }},     // 1.7.59 Extra performance levels + counts
        {"stats/s %s", 512, [](char* b, unsigned n) { psomemo::StatusLine(b, n, 30); }},   // 1.7.58 [Patches] PCM
        {"stats/s %s", 256, [](char* b, unsigned n) { cbvupload::StatusLine(b, n); }},     // 1.7.60-cbu1 CBU keys
    };
    for (const lever::StatusRow& r : kLeverStats) {
        char b[1024];  // largest row cap; a bigger cap is clamped (cx-ops #158913 nit)
        r.line(b, r.cap < sizeof b ? r.cap : (unsigned)sizeof b);
        if (b[0]) Log(r.fmt, b);
    }
    vfxstats::LogLine();
}

void Rates() {
    kidswaits::LogTotals();
    loaderwaits::LogLwTotals();
    const std::string rates =
        "stats/s: " + effeatures::Rate(framewaits::kW3) +
        ", " + effeatures::Rate(framewaits::kL1) +
        ", " + effeatures::Rate(framewaits::kF1) +
        ", " + effeatures::Rate(jobwakes::kWK);
    Log("%s", rates.c_str());
    const std::string exp =
        "stats/s exp: " + effeatures::Rate(presentwaits::kW6) +
        " | " + effeatures::Rate(cpucaves::kPP) + " | " + effeatures::Rate(cpucaves::kFPC) + " | " + effeatures::Rate(cpucaves::kM1) +
        " | " + effeatures::Rate(cpucaves::kX1) + " | " + effeatures::Rate(cpucaves::kE1);
    if (effeatures::AnyRowInstalled()) Log("%s", exp.c_str());
}

}  // namespace

const char* GpuOptStatus(char* buf, size_t n) {
    AcquireSRWLockShared(&g_gpuStatusLock);
    snprintf(buf, n, "%s", gpuopt::GetState() == gpuopt::State::Off ? "" : g_gpuStatus[0] ? g_gpuStatus : gpuopt::StateName(gpuopt::GetState()));
    ReleaseSRWLockShared(&g_gpuStatusLock);
    return buf;
}

void Begin() {
    jobwakes::StartWkRate();
    framewaits::StatsBegin();
    latency::StatsBegin();
    presentwaits::StatsBegin();
}

void Second(int sec, const Async& async) {
    if (sec % 2 == 0) GpuOptRefresh();
    if (sec % 30 == 0 && gpuopt::GetState() != gpuopt::State::Off) {
        char b[256];
        Log("stats/s gpuopt: %s", GpuOptStatus(b, sizeof(b)));
    }
    if (sec % 30 == 0 && gimerge::WantsHooks()) gimerge::LogLine();  // 1.7.29 GIProbe / GIMerge
    if (sec % 30 == 0 && psotool::PtclArmed()) {  // Particle visibility / size: GPU particle kernel twins, binds
        char pb[200];
        Log("stats/s particles: %s", psotool::PtclStatus(pb, sizeof pb));
    }
    if (sec % 30 == 0) {  // 1.7.32 DQ / P1E7 (drawprep.cpp); empty when neither is installed
        char b[160];
        drawprep::StatusLine(b, sizeof(b));
        if (b[0]) Log("stats/s %s", b);
        char c[200];
        meshflags::StatusLine(c, sizeof(c));  // C419 (meshflags.cpp); empty when not installed
        if (c[0]) Log("stats/s %s", c);
    }
    jobwakes::LogWakeStats(sec);
    jobwakes::LogWg(sec);
    kidswaits::LogFwp(sec, Qpf());
    loaderwaits::LogSpins(sec);
    if (async.known && sec % 30 == 0) AsyncLines(async.slot0On);
    if (sec % 30 == 0 && ptstart::Applied()) {  // PTS: > 0 = the start race happened and was held off
        static long s_ptsLogged = -1;
        const long w = ptstart::WaitRounds();
        if (w != s_ptsLogged) { Log("PTS: present thread start waits %ld round(s) of 1 ms for its event", w); s_ptsLogged = w; }
    }
    if (sec % 30 == 0) tilestats::LogLine();  // no-op unless TileStats / TileBatch != 0
    if (sec % 30 == 0) gpu_uploadheap::LogStats();
    mirrorhooks::Tick1s();                   // no-op unless [GpuOpt] CbvMirror != 0
    if (sec % 30 == 0) fgstamp::LogLine();   // no-op unless [Profiler] FgStamp != 0
    if (sec % 30 == 0) dsubcount::LogLine();  // no-op unless [Profiler] DrawSubmitCount = 1
    if (sec % 30 == 0) scenemirror::LogLine();   // no-op unless SceneBufMirror / SceneBufProbe != 0
    if (sec % 30 == 0) pj::LogLine();        // no-op unless [Patches] PJ != 0
    if (sec % 30 == 0) LeverLines();
    effeatures::Tick((unsigned)sec);
    if (sec % 30) return;
    Rates();
}

}  // namespace efstats
