// Nioh3Present.dll - the Present tool (service "present", shared/abi/present_abi.h; spec tools/README-tools.md).
// Hidden tool (Mods\Tools\Present, Tool=1): no settings, no tab, no [Mods] switch. It holds the Present filters modules add (today
// Nioh3FramePacing.dll's VrrPresent / present-mode log) and the game's present thread id, and the hook site (EngineFix's overlay in
// 2.0.28) dispatches into it. So the user never calls the module that hooks DXGI, and the hook can move into this tool later
// without any user changing. It patches nothing.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/present_abi.h"
#include "present_calc.h"

static const Nioh3CoreApi* g_core;
static SRWLOCK g_lock = SRWLOCK_INIT;
static PrTable g_tab;
static int32_t g_run[PR_FILTERS], g_runN;  // handles in run order (rebuilt on add, under the lock)
static struct { N3PrFilterFn fn; N3PrRefusedFn refused; void* ctx; volatile long* gate; char owner[24]; volatile LONG off; } g_f[PR_FILTERS];
static char g_site[24];
static volatile LONG g_siteSet;
static volatile LONG g_tid;
static __declspec(thread) int32_t t_rewrote;  // handle of the filter that rewrote this thread's current call (0 = none)

static void Log(int lvl, const char* fmt, const char* a, const char* b) {
    if (g_core && g_core->log) g_core->log("Present", lvl, fmt, a ? a : "?", b ? b : "");
}

static int32_t PrFilterAdd(int32_t order, N3PrFilterFn fn, N3PrRefusedFn refused, void* ctx, volatile long* gate, const char* owner) {
    if (!fn) return 0;
    AcquireSRWLockExclusive(&g_lock);
    const int32_t h = PrAdd(&g_tab, order);
    if (h) {
        g_f[h - 1].fn = fn;
        g_f[h - 1].refused = refused;
        g_f[h - 1].ctx = ctx;
        g_f[h - 1].gate = gate;
        snprintf(g_f[h - 1].owner, sizeof g_f[h - 1].owner, "%s", owner ? owner : "?");
        g_runN = PrRunOrder(&g_tab, g_run);
    }
    ReleaseSRWLockExclusive(&g_lock);
    Log(h ? N3_LOG_INFO : N3_LOG_WARN, h ? "PRESENT: filter of %s added%s" : "PRESENT: filter of %s refused (table full)%s", owner, "");
    return h;
}
static int32_t PrWanted(void) { return g_tab.n > 0; }
static uint32_t PrTid(void) { return (uint32_t)g_tid; }
static const char* PrSite(void) { return g_siteSet ? g_site : NULL; }

static int32_t PrSiteAttach(const char* owner) {
    if (!owner) return 0;
    if (InterlockedCompareExchange(&g_siteSet, 2, 0) == 0) {  // 2 = being written, 1 = set
        snprintf(g_site, sizeof g_site, "%s", owner);
        InterlockedExchange(&g_siteSet, 1);
        Log(N3_LOG_INFO, "PRESENT: hook site %s attached%s", owner, "");
        return 1;
    }
    while (g_siteSet == 2) Sleep(0);
    if (!strcmp(g_site, owner)) return 1;
    Log(N3_LOG_WARN, "PRESENT: hook site %s refused, %s is attached", owner, g_site);
    return 0;
}

static int32_t PrFilter(void* sc, uint32_t* sync, uint32_t* flags, const void* caller, int32_t role) {
    int32_t any = 0;
    t_rewrote = 0;
    if (!sync || !flags || !g_runN) return 0;
    AcquireSRWLockShared(&g_lock);
    for (int32_t i = 0; i < g_runN; ++i) {
        const int32_t k = g_run[i] - 1;
        if (g_f[k].off || (g_f[k].gate && !*g_f[k].gate)) continue;
        int32_t r = 0;
        __try { r = g_f[k].fn(g_f[k].ctx, sc, sync, flags, caller, role); }
        __except (EXCEPTION_EXECUTE_HANDLER) { g_f[k].off = 1; r = 0; }
        if (g_f[k].off) Log(N3_LOG_ERROR, "PRESENT: filter of %s faulted: off for this session%s", g_f[k].owner, "");
        if (r) { any = 1; t_rewrote = k + 1; }
    }
    ReleaseSRWLockShared(&g_lock);
    return any;
}
static void PrRefused(void* sc, int32_t hr) {
    const int32_t h = t_rewrote;
    t_rewrote = 0;
    if (h <= 0 || h > PR_FILTERS || !g_f[h - 1].refused || g_f[h - 1].off) return;
    __try { g_f[h - 1].refused(g_f[h - 1].ctx, sc, hr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_f[h - 1].off = 1; }
}
static void PrNoteTid(uint32_t tid) { InterlockedExchange(&g_tid, (LONG)tid); }

static const N3PresentApi g_api = {N3_SVC_HDR(N3PresentApi, N3_PRESENT_VERSION), 0u, 0u, PrFilterAdd, PrWanted, PrTid, PrSite,
                                   PrSiteAttach, PrFilter, PrRefused, PrNoteTid};

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return 0;
    const int ok = api->svc_publish(N3_PRESENT_SVC, N3_PRESENT_VERSION, &g_api, (uint32_t)sizeof g_api, "Present");
    Log(ok ? N3_LOG_INFO : N3_LOG_WARN, "published %s (%s)", N3_PRESENT_SVC, ok ? "ok" : "REFUSED");
    return ok ? 7 : 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
