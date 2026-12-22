// Nioh3Probe.dll - the Probe tool (service "probe", shared/abi/probe_abi.h; spec tools/README-tools.md).
// Hidden tool (Mods\Tools\Probe, Tool=1): no settings, no tab, no [Mods] switch. It holds tables: the feed (counters of the mod
// that owns the hooks), the sink (the profiler callbacks of Nioh3Diagnostics.dll) and the parts (what other mods report). It patches nothing and runs no code of its own.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/start_line.h"
#include "../../shared/abi/probe_abi.h"
#include "probe_calc.h"
#include "../../shared/n3abort.h"

static const Nioh3CoreApi* g_core;
static SRWLOCK g_lock = SRWLOCK_INIT;
static const void* volatile g_feed;
static const void* volatile g_sink;

static int32_t Set(const void* volatile* slot, const void* table, uint32_t need, const char* owner, const char* what) {
    int rc;
    AcquireSRWLockExclusive(&g_lock);
    rc = owner ? PbTake(*slot, table, need) : 0;
    if (rc == 1) InterlockedExchangePointer((void* volatile*)slot, (void*)table);
    ReleaseSRWLockExclusive(&g_lock);
    if (rc != 2 && g_core && g_core->log)
        g_core->log("Probe", rc ? N3_LOG_INFO : N3_LOG_WARN, "PROBE: %s of %s %s", what, owner ? owner : "?",
                    rc ? "set" : "refused (another one is set, or its table is too short)");
    return rc != 0;
}
static int32_t FeedSet(const N3ProbeFeed* f, const char* owner) { return Set(&g_feed, f, (uint32_t)sizeof *f, owner, "feed"); }
static int32_t SinkSet(const N3ProbeSink* s, const char* owner) { return Set(&g_sink, s, (uint32_t)sizeof *s, owner, "sink"); }
static const N3ProbeFeed* Feed(void) { return (const N3ProbeFeed*)g_feed; }
static const N3ProbeSink* Sink(void) { return (const N3ProbeSink*)g_sink; }

static const void* volatile g_part[N3_PROBE_PARTS];  // filled front to back, never emptied
static int32_t PartAdd(const N3ProbePart* p, const char* owner) {
    int i = 0, rc = 0;
    AcquireSRWLockExclusive(&g_lock);
    while (i < N3_PROBE_PARTS && g_part[i] && g_part[i] != (const void*)p) ++i;
    if (owner && i < N3_PROBE_PARTS) rc = PbTake(g_part[i], p, (uint32_t)sizeof *p);
    if (rc == 1) InterlockedExchangePointer((void* volatile*)&g_part[i], (void*)p);
    ReleaseSRWLockExclusive(&g_lock);
    if (rc != 2 && g_core && g_core->log)
        g_core->log("Probe", rc ? N3_LOG_INFO : N3_LOG_WARN, "PROBE: part of %s %s", owner ? owner : "?", rc ? "added" : "refused (no room, or its table is too short)");
    return rc != 0;
}
static const N3ProbePart* Part(int32_t i) { return i >= 0 && i < N3_PROBE_PARTS ? (const N3ProbePart*)g_part[i] : NULL; }

static const N3ProbeApi kApi = {N3_SVC_HDR(N3ProbeApi, N3_PROBE_VERSION), 0, 0, FeedSet, SinkSet, Feed, Sink, PartAdd, Part};

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_CORE(api);
    N3Abort_Install(api, "Probe", NULL);
    g_core = api;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return N3_CANNOT_WORK(api, "this Core.dll is too old for tools (version 4 needed)");
    if (!api->svc_publish(N3_PROBE_SVC, N3_PROBE_VERSION, &kApi, (uint32_t)sizeof kApi, "Probe")) return N3_CANNOT_WORK(api, "another module already holds the probe service");
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r) {
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
