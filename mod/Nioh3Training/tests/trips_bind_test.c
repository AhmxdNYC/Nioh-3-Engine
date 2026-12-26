// trips_bind_test.c - Training binds the Trips tool through Core's service only (training/trips_bind.h): no Core, no tool, an older tool,
// a table with holes = NULL (Training keeps its own path); a full one = bound. Exit 0 = PASS.
#include <stdio.h>
#include <string.h>
#include "../../training/trips_bind.h"
static int g_n, g_f;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static N3TripsHostApi g_h;
static const N3TripsHostApi* Get(void) { return &g_h; }
static const N3TripsHostApi* GetNull(void) { return 0; }
static const N3TripsView* View(void) { return 0; }
static void Attach(const N3TripsHost* h) { (void)h; }
static DrStateView* State(void) { return 0; }
static void XwAttach(const DrHost* h) { (void)h; }
static void Ini(void) {}
static int Cap(int n) { return n; }
static int Stats(uint64_t* a, uint64_t* b, uint64_t* c, uint64_t* d, uint64_t* e) { (void)a; (void)b; (void)c; (void)d; (void)e; return 0; }

int main(void) {
    CHECK(TripsHostApi() == 0);  // no Core.dll in this process
    CHECK(TripsHostOf(0) == 0);  // no tool
    { N3GateReq r; memset(&r, 0, sizeof r); CHECK(!TripsGateHold(&r) && !TripsGateUsed("Training")); TripsGateDrop("Training"); }  // no tool: no Return object, no crash
    N3TripsApi t; memset(&t, 0, sizeof t);
    t.hdr.size = sizeof t; t.hdr.version = N3_TRIPS_VERSION;
    CHECK(TripsHostOf(&t) == 0);  // no host_api
    t.host_api = GetNull; CHECK(TripsHostOf(&t) == 0);
    const N3TripsHostApi full = {sizeof full, N3_TRIPS_HOST_VERSION, View, Attach, State, XwAttach, Ini, Cap, Stats};
    g_h = full; t.host_api = Get; CHECK(TripsHostOf(&t) == &g_h);
    t.hdr.size = offsetof(N3TripsApi, host_api); CHECK(TripsHostOf(&t) == 0);  // a tool from before host_api: the field is never read
    t.hdr.size = sizeof t;
    g_h.size = offsetof(N3TripsHostApi, xw_cell_stats); CHECK(TripsHostOf(&t) == 0);
    g_h = full; g_h.xw_attach = 0; CHECK(TripsHostOf(&t) == 0);
    g_h = full; g_h.view = 0; CHECK(TripsHostOf(&t) == 0);
    printf("%s trips_bind_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    return g_f != 0;
}
