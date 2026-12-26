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
// Fight again is the Trips tool's (version 14): it closes the round, fills the player up and starts the next one (training_session.h TrainAgainClose /
// TrainAgainStart). owner NULL: the mod whose fight ended there, else this session. 0 = no tool, or an older one.
static const N3TripsApi* TripsAgainApi(void) {
    if (!GetModuleHandleW(L"Core.dll")) return 0;
    const N3TripsApi* t = (const N3TripsApi*)N3ToolGet(N3_TRIPS_SVC, 14, NULL);
    return N3_SVC_HAS(t, N3TripsApi, fight_first) && t->fight_again && t->fight_first ? t : 0;
}
static int TripsFightAgain(const char* owner, const char* why) { const N3TripsApi* t = TripsAgainApi(); return t && t->fight_again(owner, why); }
static void TripsFightFirst(void) { const N3TripsApi* t = TripsAgainApi(); if (t) t->fight_first("Training"); }
// Game thread. Reset fight: the tool gives back everything the player used up (version 13). 1 = given now; 0 = not now: it does so as soon as he can take it,
// or there is no such tool.
static int TripsRefill(void) {
    if (!GetModuleHandleW(L"Core.dll")) return 0;
    const N3TripsApi* t = (const N3TripsApi*)N3ToolGet(N3_TRIPS_SVC, 13, NULL);
    if (!N3_SVC_HAS(t, N3TripsApi, refill_now) || !t->refill || !t->refill_now) return 0;
    if (t->refill_now("Training")) return 1;
    t->refill("Training", 1);
    return 0;
}
// Game thread. Every refill of the player in Training is the tool's (version 16); this mod only says which parts and why.
static int TripsRefillParts(const char* why, uint32_t parts) {
    if (!GetModuleHandleW(L"Core.dll")) return 0;
    const N3TripsApi* t = (const N3TripsApi*)N3ToolGet(N3_TRIPS_SVC, 16, NULL);
    return N3_SVC_HAS(t, N3TripsApi, refill_parts) && t->refill_parts && t->refill_parts(why, parts);
}
// The Return object (version 14). No tool, or an older one: no object, the game's own way out works
static const N3TripsApi* TripsGateApi(void) {
    if (!GetModuleHandleW(L"Core.dll")) return 0;
    const N3TripsApi* t = (const N3TripsApi*)N3ToolGet(N3_TRIPS_SVC, 14, NULL);
    return N3_SVC_HAS(t, N3TripsApi, gate_used) && t->gate_hold && t->gate_drop && t->gate_used ? t : 0;
}
static int TripsGateHold(const N3GateReq* r) { const N3TripsApi* t = TripsGateApi(); return t ? t->gate_hold(r) : 0; }
static void TripsGateDrop(const char* owner) { const N3TripsApi* t = TripsGateApi(); if (t) t->gate_drop(owner); }
static int TripsGateUsed(const char* owner) { const N3TripsApi* t = TripsGateApi(); return t ? t->gate_used(owner) : 0; }
