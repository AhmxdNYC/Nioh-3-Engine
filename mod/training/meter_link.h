// meter_link.h - Training's side of the meters and the Frames tool (tools batch B). Included once from training_debug.h, where
// dps_access.h / fm_access.h / sm_access.h used to be (deleted with mod/meterhost). Training hosts no meter and feeds no meter
// (user rules 3 / 12 / 13): the Style, DPS and Frame meters bind the Frames / Combat tools and Core's tick themselves.
//  - the timing trainers (Beyond Infinity, Ki Pulse) read the Frames tool's player row in their own feeds (orders 50 / 60), asking
//    for the player row only while one of them is on;
//  - Training tells the Combat tool its human bosses and Ki floors (human_boss_set, ki_floors_set) and the Frames tool its freezes
//    (clock_hold); the meters ask the tools;
//  - the old Training exports (Nioh3Training_Style* / Dps*, the Frame Meter ids of PracticeStatGet / Set, SmWeaponSlot)
//    forward by name to the meter DLLs for Boss Rematch's pages and the player log. A missing meter DLL = -1 / 0 (rows hide).
//    (No Score* forwarders: Best scores are the Style Meter's own page.StyleMeter; no built caller.)
#ifndef N3_METER_LINK_H
#define N3_METER_LINK_H
#include "../common/tool_bind.h"
#include "../common/frame_probe.h"
#include "../shared/abi/frames_abi.h"
#include "../common/pad_poll.h"
#include "../common/tmtm.h"
#include "../shared/abi/combat_abi.h"

#define N3_FRAMES_DLL "Nioh3Frames"
#ifndef FP_PL
#define FP_PL N3FR_PLAYER
#endif
static const N3FramesApi* g_tr_fr;  // the Frames tool, 0 = not (yet) bound: the trainers see no player row and no clock
static FmSlot g_tr_fp_off[N3FR_SLOTS + 1]; static double g_tr_gms_off;
#define g_fp ((FmSlot*)(g_tr_fr ? g_tr_fr->fp : (void*)g_tr_fp_off))
#define g_fp_gms (*(g_tr_fr ? g_tr_fr->gms : (const volatile double*)&g_tr_gms_off))

static void BifFeed(void); static void KptFeed(void);
static volatile LONG g_fz_over;  // practice/practice_freeze_game.h: a frame step is running
static void AbHumanPublish(const N3CombatApi* t);  // autobind_game.h
static void TrBifFeed(void* c, double g) { (void)c; (void)g; BifFeed(); }
static void TrKptFeed(void* c, double g) { (void)c; (void)g; KptFeed(); }
static void TrFramesBind(void) {  // pump (game thread); a tool that publishes later is picked up on a later try
    static DWORD last; const DWORD now = GetTickCount();
    if (g_tr_fr || now - last < 1000) return;
    last = now;
    const N3FramesApi* f = (const N3FramesApi*)N3ToolGet(N3_FRAMES_SVC, 1, N3_FRAMES_DLL);
    if (!f) {
        static int said;
        if (!said++) Log("FRAMES: no 'frames' service (Frames tool missing): the Beyond Infinity / Ki Pulse trainers show nothing");
        return;
    }
    if (f->fp_stride != sizeof(FmSlot)) { static int once; if (!once++) Log("FRAMES: the Frames tool's probe layout differs (%u, needs %u): mixed install, the timing trainers stay empty", f->fp_stride, (unsigned)sizeof(FmSlot)); return; }
    g_tr_fr = f;
    if (f->feed_add) { f->feed_add(50, TrBifFeed, 0, &g_bif_on, "Training"); f->feed_add(60, TrKptFeed, 0, &g_kpt_on, "Training"); }
    Log("FRAMES: bound the Frames tool (Beyond Infinity / Ki Pulse trainers feed from its player row)");
}
// Practice KiFloorDepth (practice_stats_game.h KfEffective): the floor the hook gives the game for each Training boss whose floor
// is not stock, for the Combat tool. 20 Hz, sent on change only.
static void TrKiFloorPublish(const N3CombatApi* t) {
    static DWORD last; static int pubN; static uint64_t pubK[N3T_SLOTS]; static float pubV[N3T_SLOTS];
    const DWORD now = GetTickCount();
    if (now - last < 50) return;
    last = now;
    uint64_t k[N3T_SLOTS] = {0}; float v[N3T_SLOTS] = {0}; int n = 0;
    if (g_kf_hooked == 1) {
        float stock = 0.0f; int haveStock = 0;
        for (int s = 0; s < N3T_SLOTS; ++s) {
            const uint64_t K = g_kf_K[s];
            if (!K) continue;
            if (!haveStock) { stock = KfStock(); haveStock = 1; }
            const float eff = KfEffective(K, stock);
            if (eff == stock) continue;
            k[n] = K; v[n] = eff; ++n;
        }
    }
    if (n == pubN && !memcmp(k, pubK, (size_t)n * sizeof *k) && !memcmp(v, pubV, (size_t)n * sizeof *v)) return;
    t->ki_floors_set(k, v, n);
    memcpy(pubK, k, sizeof pubK); memcpy(pubV, v, sizeof pubV); pubN = n;
}
// The Combat table to tell it these two things: no use of its hooks, so no acquire (Tcb() is for that).
static const N3CombatApi* TrFoeSvc(void) {
    static const N3CombatApi* t; static ULONGLONG tried;
    const ULONGLONG now = GetTickCount64();
    if (!t && (!tried || now - tried >= 1000)) { tried = now; t = (const N3CombatApi*)N3SvcGet(N3ToolCore(), N3_COMBAT_SVC, 9); }
    return t;
}
static void TrMeterLinkTick(void) {  // pump, game thread, every frame
    TrFramesBind();
    if (g_tr_fr && g_tr_fr->need) {  // the player row only while a trainer is on
        const int want = (g_bif_on || g_kpt_on) ? 1 : 0;
        static int had;  // 0 = nothing asked, nothing acquired
        if (want != had) {
            had = want;
            g_tr_fr->need("Training", want ? N3FR_NEED_PLAYER : 0);
            if (want) N3ToolAcquire(N3_FRAMES_SVC, "Training", N3_FRAMES_DLL); else N3ToolRelease(N3_FRAMES_SVC, "Training", N3_FRAMES_DLL);
        }
    }
    if (g_tr_fr && N3_SVC_HAS(g_tr_fr, N3FramesApi, clock_hold) && g_tr_fr->clock_hold) {  // our freezes, for every clock that measures the fight
        static int said;
        const int st = ((g_menu_frozen || g_dbg_frozen) ? N3FR_CLOCK_FROZEN : 0) | (g_fz_over ? N3FR_CLOCK_STEP : 0);
        if (st != said && g_tr_fr->clock_hold("Training", st)) said = st;
    }
    const N3CombatApi* t = TrFoeSvc();
    if (t) {
        AbHumanPublish(t);    // human bosses (automatic binding) for the meters' zero-Ki / juggle / Ki-row rules
        TrKiFloorPublish(t);  // Practice KiFloorDepth: the real Ki floor of each Training boss (the negative Ki meter's scale)
    }
}

#endif
