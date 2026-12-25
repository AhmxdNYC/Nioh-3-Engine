// combat_bosses.h - the boss list (Combat ABI v3 boss_list): the one source for boss-scoped features (this tool's decide frame,
// Enemy AI's [BossAI] knobs). Built on the Bosses tool ("bosses" service: native boss HUD rows, summoned and registered bosses such as
// Training's), with catalogue names (bosses v2 name()), plus this tool's own fight targets (g_tg). No mod's own list is merged in.
// Game thread: CbBossListTick (Core tick) refreshes it every 250 ms while it is in use (the decide frame is in, or a user asked within
// the last 5 s). Included once by combat.c after combat_rush.h.
#include "../../shared/abi/bosses_abi.h"
#define CB_BL_MAX DC_BOSS_MAX
static N3CbBoss g_bl[CB_BL_MAX];
static volatile LONG g_bl_n, g_bl_asked, g_bl_acq;
static SRWLOCK g_bl_lock = SRWLOCK_INIT;
static const N3BossesApi* CbBossesApi(void) {
    static const N3BossesApi* s_b;
    if (!s_b && NIOH3_CORE_HAS_V4(g_core)) s_b = (const N3BossesApi*)N3SvcGet(g_core, N3_BOSSES_SVC, 1);
    return s_b;
}
static void CbBossName(const N3BossesApi* b, uint32_t chr, char* out, int cap) {
    out[0] = 0;
    if (chr && N3_SVC_HAS(b, N3BossesApi, name)) b->name(chr, 0, out, cap);
    if (!out[0]) snprintf(out, (size_t)cap, chr ? "Boss %X" : "boss", chr);
}
static void CbBossListTick(DWORD now) {
    static DWORD s_t;
    const int want = g_ea_state == 1 || N3CbAskedLately(now, (uint32_t)g_bl_asked, 5000);
    if (!want) { if (g_bl_n) { InterlockedExchange(&g_bl_n, 0); DcPublish("Combat", 0, 0); } return; }
    if (now - s_t < 250) return;
    s_t = now;
    const N3BossesApi* b = CbBossesApi();
    if (b && !InterlockedExchange(&g_bl_acq, 1) && g_core->svc_acquire) {
        g_core->svc_acquire(N3_BOSSES_SVC, "Combat");  // its tick lists the native boss HUD rows
        Log("COMBAT boss list: from the Bosses tool (native HUD, summoned and registered bosses) + this tool's fight targets");
    } else if (!b) {
        static int once;
        if (!once++) Log("COMBAT boss list: Bosses tool not loaded (Mods\\Tools\\Bosses): only this tool's fight targets");
    }
    N3CbBoss l[CB_BL_MAX]; int n = 0;
    if (b && b->slots) {
        N3BossInfo bi[CB_BL_MAX]; memset(bi, 0, sizeof bi);
        for (int i = 0; i < CB_BL_MAX; ++i) bi[i].size = sizeof bi[i];
        const int k = b->slots(bi, CB_BL_MAX);
        for (int i = 0; i < k; ++i) if (bi[i].state == N3_BS_ALIVE) n = N3CbBlAdd(l, n, CB_BL_MAX, bi[i].actor, bi[i].chr);
    }
    const int nt = (int)g_ntg;
    for (int i = 0; i < nt && i < CB_TG_MAX; ++i) n = N3CbBlAdd(l, n, CB_BL_MAX, g_tg[i].a, g_tg[i].chr);
    for (int i = 0; i < n; ++i) CbBossName(b, l[i].chr, l[i].name, (int)sizeof l[i].name);
    AcquireSRWLockExclusive(&g_bl_lock);
    if (n) memcpy(g_bl, l, (size_t)n * sizeof l[0]);
    InterlockedExchange(&g_bl_n, n);
    ReleaseSRWLockExclusive(&g_bl_lock);
    DcPublish("Combat", l, n);  // the decide frame's boss scope reads the same list
}
// API v3
static int CbBossList(N3CbBoss* out, int max) {
    InterlockedExchange(&g_bl_asked, (LONG)(GetTickCount() | 1));
    if (!out || max <= 0) return 0;
    AcquireSRWLockShared(&g_bl_lock);
    int n = (int)g_bl_n; if (n > max) n = max;
    if (n) memcpy(out, g_bl, (size_t)n * sizeof out[0]);
    ReleaseSRWLockShared(&g_bl_lock);
    return n;
}
