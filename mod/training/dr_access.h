// Training side of the DarkRealm split (step 4c). Included once from training.c, before the
// training headers. Names match the old statics so the call sites keep reading one object.
// Until Nioh3DarkRealm_State is resolved, the names hit zeroed dummies (same-world path).
// C2: the cross-world path moved into the Trips tool (Nioh3Trips.dll, tools/trips/trips_xworld.h); DrPublish binds its Nioh3Trips_Xw*
// exports (same ABI as Nioh3DarkRealm_*).
#ifndef N3_DR_ACCESS_H
#define N3_DR_ACCESS_H
#include "../shared/abi/darkrealm_abi.h"

static DrXw g_xw_dummy;
static DrXw* g_xw_p = &g_xw_dummy;
static DrXr g_xr_dummy;
static DrXr* g_xr_p = &g_xr_dummy;
static DrXs g_xs_dummy;
static DrXs* g_xs_p = &g_xs_dummy;
static DrPs g_ps_dummy;
static DrPs* g_ps_p = &g_ps_dummy;
static const ArenaRow* g_ps_row_dummy;
static const ArenaRow** g_ps_row_p = &g_ps_row_dummy;
static int g_ps_far_dummy;
static int* g_ps_far_p = &g_ps_far_dummy;
static int g_xw_busy_dummy;
static int* g_xw_busy_p = &g_xw_busy_dummy;
static int g_cfg_xearly_dummy;
static int* g_cfg_xearly_p = &g_cfg_xearly_dummy;
static int g_cfg_xcells_dummy;
static int* g_cfg_xcells_p = &g_cfg_xcells_dummy;
static int g_cfg_xaoskip_dummy;
static int* g_cfg_xaoskip_p = &g_cfg_xaoskip_dummy;
static int g_cfg_xforce_dummy;
static int* g_cfg_xforce_p = &g_cfg_xforce_dummy;
static DarkRealmApi* g_dr_p;
static void (*g_dr_loadini)(const char*);
static int (*g_dr_cellcap)(int);
static int (*g_dr_cellstats)(uint64_t*, uint64_t*, uint64_t*, uint64_t*, uint64_t*);
static int g_dr_miss_logged;
static int DrPublish(void);  // training_pump.h. 1 once the Trips tool's cross-world path is resolved (C2; was Nioh3DarkRealm.dll).

#define g_xw (*g_xw_p)
#define g_xr (*g_xr_p)
#define g_xs (*g_xs_p)
#define g_ps (*g_ps_p)
#define g_ps_row (*g_ps_row_p)
#define g_ps_far (*g_ps_far_p)
#define g_xw_busy (*g_xw_busy_p)
#define g_cfg_xearly (*g_cfg_xearly_p)
#define g_cfg_xcells (*g_cfg_xcells_p)
#define g_cfg_xaoskip (*g_cfg_xaoskip_p)
#define g_cfg_xforce (*g_cfg_xforce_p)

static void HomeCapture(int world, const float* pos, const char* why);

static int DrOn(void) { return g_dr_p && g_dr_p->Enabled && g_dr_p->Enabled(); }
static int DrStart(ArenaRow* row, int claimed) { return g_dr_p && g_dr_p->Start ? g_dr_p->Start(row, claimed) : 0; }
static void DrCancel(const char* why) { if (g_dr_p && g_dr_p->Cancel) g_dr_p->Cancel(why); }
static int DrPrewarm(uint32_t mission, const char* tag) { return g_dr_p && g_dr_p->Prewarm ? g_dr_p->Prewarm(mission, tag) : 0; }
static uint32_t DrReturnStart(uint8_t world, const float* pos, uint32_t fallback) {
    return g_dr_p && g_dr_p->ReturnStart ? g_dr_p->ReturnStart(world, pos, fallback) : fallback;
}
static int DrPending(void) { return g_dr_p && g_dr_p->Pending ? g_dr_p->Pending() : 0; }
static void DrStreamClose(const char* why) { if (g_dr_p && g_dr_p->StreamWindowClose) g_dr_p->StreamWindowClose(why); }
static void DrStreamStart(const char* tag, int target) { if (g_dr_p && g_dr_p->StreamStart) g_dr_p->StreamStart(tag, target); }
static int DrEvSnap(uint32_t* ids) { return g_dr_p && g_dr_p->EvSnap ? g_dr_p->EvSnap(ids) : 0; }
static int DrCmd(const char* op, const long long* a, int n) { return g_dr_p && g_dr_p->Command ? g_dr_p->Command(op, a, n) : 0; }
static void DrHome(int world, const float* pos, const char* why) {
    if (g_dr_p && g_dr_p->HomeCapture) g_dr_p->HomeCapture(world, pos, why);
    else HomeCapture(world, pos, why);
}
static int CellCapSet(int n) { return g_dr_cellcap ? g_dr_cellcap(n) : 0; }
static int CellStats(uint64_t* n, uint64_t* ready, uint64_t* loading, uint64_t* relq, uint64_t* m) {
    if (!g_dr_cellstats) { if (n) *n = 0; if (ready) *ready = 0; if (loading) *loading = 0; if (relq) *relq = 0; if (m) *m = 0; return 0; }
    return g_dr_cellstats(n, ready, loading, relq, m);
}

#endif
