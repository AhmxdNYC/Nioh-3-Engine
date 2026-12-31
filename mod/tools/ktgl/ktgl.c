// Nioh3Ktgl.dll - the Ktgl tool (service "ktgl", shared/abi/ktgl_abi.h; spec tools/README-tools.md).
// Hidden tool (Mods\Tools\Ktgl, Tool=1): no settings, no tab, no [Mods] switch. One process-wide owner of the order in which modules
// wrap the engine's KtglTokenHandlerTable: frame overlap (Nioh3FramePacing.dll) before the replay profiler (Nioh3Diagnostics.dll).
// It patches nothing; each user finds the table itself by byte pattern and claims what it writes.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/start_line.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/ktgl_abi.h"
#include "ktgl_calc.h"
#include "../../shared/n3abort.h"

static const Nioh3CoreApi* g_core;
static volatile LONG g_latest = N3KTGL_WRAP_NONE;

static const char* WrapName(int32_t w) { return w == N3KTGL_WRAP_FO ? "frame overlap" : w == N3KTGL_WRAP_RPF ? "replay profiler" : "?"; }

static int32_t KtStart(int32_t w, const char* owner) {
    for (;;) {
        const LONG cur = g_latest;
        int32_t next = cur;
        if (!KtglStep((int32_t)cur, w, &next)) {
            if (g_core && g_core->log)
                g_core->log("Ktgl", N3_LOG_WARN, "KTGL: %s (%s) refused: %s already wraps the token table (order: frame overlap, then replay profiler)",
                            WrapName(w), owner ? owner : "?", WrapName((int32_t)cur));
            return 0;
        }
        if (InterlockedCompareExchange(&g_latest, (LONG)next, cur) == cur) {
            if (g_core && g_core->log) g_core->log("Ktgl", N3_LOG_INFO, "KTGL: %s (%s) may wrap the token table", WrapName(w), owner ? owner : "?");
            return 1;
        }
    }
}
static int32_t KtStarted(void) { return (int32_t)g_latest; }

static const N3KtglApi g_api = {N3_SVC_HDR(N3KtglApi, N3_KTGL_VERSION), 185u, 0u, KtStart, KtStarted};

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_CORE(api);
    N3Abort_Install(api, "Ktgl", NULL);
    g_core = api;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return N3_CANNOT_WORK(api, "this Core.dll is too old for tools (version 4 needed)");
    const int ok = api->svc_publish(N3_KTGL_SVC, N3_KTGL_VERSION, &g_api, (uint32_t)sizeof g_api, "Ktgl");
    if (api->log) api->log("Ktgl", N3_LOG_INFO, "published %s v%d (%s)", N3_KTGL_SVC, N3_KTGL_VERSION, ok ? "ok" : "REFUSED");
    return ok ? 7 : 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
