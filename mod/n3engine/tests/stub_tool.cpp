// Stub tool for loader_smoke "tools" (Core v4, tools/README-tools.md): loaded from Mods\Tools\Stubsvc with Tool=1, publishes the
// service "stubsvc" v1 and logs every refs change its watcher sees.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/core_api.h"
#include <string.h>
#include "../../shared/abi/modules_abi.h"

typedef struct StubSvc {
    N3SvcHeader hdr;
    int (*twice)(int v);
} StubSvc;
N3_SVC_ASSERT_HDR(StubSvc);

static const Nioh3CoreApi* g_api;
static int Twice(int v) { return 2 * v; }
static const StubSvc g_tbl = {N3_SVC_HDR(StubSvc, 1), Twice};
static void OnRefs(void*, int refs) {
    if (g_api) g_api->log("StubTool", N3_LOG_INFO, "refs %d", refs);
}

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    if (!NIOH3_CORE_HAS_V4(api)) return -1;
    g_api = api;
    const int p = api->svc_publish("stubsvc", 1, &g_tbl, (uint32_t)sizeof g_tbl, "Stubsvc");
    const int w = api->svc_watch("stubsvc", OnRefs, nullptr, "Stubsvc");
    api->log("StubTool", N3_LOG_INFO, "publish %d watch %d", p, w);
    const N3ModulesApi* m = (const N3ModulesApi*)N3SvcGet(api, N3_MODULES_SVC, 1);
    int usery = 0;
    for (int i = 0; m && i < m->count(); ++i) { const N3ModuleInfo* r = m->get(i, sizeof *r); usery += r && !strcmp(r->name, "Usery") && r->state == N3MOD_WAITING; }
    api->log("StubTool", N3_LOG_INFO, "all modules listed: Usery %d", usery);
    return 5;
}
