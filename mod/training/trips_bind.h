// trips_bind.h - how Training finds the Arena Trip tool: Core's "trips" service, its host_api() table (shared/abi/trips_host_abi.h).
// Never the tool's DLL. NULL = the tool is off, missing or older than host_api, or Core is not loaded yet; the callers keep Training's
// own path (no in-place swap, no cross-world switch) and ask again later. Test: Nioh3Training/tests/trips_bind_test.c.
#pragma once
#include "../common/tool_bind.h"
#include "../shared/abi/trips_abi.h"
#include "../shared/abi/trips_host_abi.h"

static const N3TripsHostApi* TripsHostOf(const N3TripsApi* t) {
    const N3TripsHostApi* h = N3_SVC_HAS(t, N3TripsApi, host_api) && t->host_api ? t->host_api() : 0;
    if (!h || h->size < offsetof(N3TripsHostApi, xw_cell_stats) + sizeof h->xw_cell_stats) return 0;
    return h->view && h->attach && h->xw_state && h->xw_attach && h->xw_load_ini && h->xw_cellcap_set && h->xw_cell_stats ? h : 0;
}
static const N3TripsHostApi* TripsHostApi(void) {
    // tool_bind.h looks for Core once: never before Core is loaded (an ASI loader can run Training's DllMain first)
    if (!GetModuleHandleW(L"Core.dll")) return 0;
    return TripsHostOf((const N3TripsApi*)N3ToolGet(N3_TRIPS_SVC, 4, NULL));
}
