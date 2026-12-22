// meter_link.h - Training's side of the meters and the Frames tool (tools batch B). Included once from training_debug.h, where
// dps_access.h / fm_access.h / sm_access.h used to be (deleted with mod/meterhost). Training hosts no meter and feeds no meter
// (user rules 3 / 12 / 13): the Style, DPS and Frame meters bind the Frames / Combat tools and Core's tick themselves.
//  - the timing trainers (Beyond Infinity, Ki Pulse) read the Frames tool's player row in their own feeds (orders 50 / 60), asking
//    for the player row only while one of them is on (S25: the crouch cancel trainer is Soul Cores', it binds the tool itself);
//  - Training publishes Fight Context keys (shared/fight_ctx_keys.h): its freezes (the meters stop their clocks) and its human bosses;
//  - the old Training exports (Nioh3Training_Style* / Dps*, the Frame Meter ids of PracticeStatGet / Set, SmWeaponSlot)
//    forward by name to the meter DLLs for Boss Rematch's pages and the player log. A missing meter DLL = -1 / 0 (rows hide).
//    (No Score* forwarders: Best scores are the Style Meter's own page.StyleMeter; no built caller.)
#ifndef N3_METER_LINK_H
#define N3_METER_LINK_H
#include "../common/tool_bind.h"
#include "../common/frame_probe.h"
#include "../shared/abi/frames_abi.h"
#include "../shared/sm_abi.h"
#include "../shared/fight_ctx_keys.h"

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
static void AbHumanPublish(void (*set)(const char* key, int64_t v));  // autobind_game.h
static void TrBifFeed(void* c, double g) { (void)c; (void)g; BifFeed(); }
static void TrKptFeed(void* c, double g) { (void)c; (void)g; KptFeed(); }
static void TrFramesBind(void) {  // pump (game thread); a tool that publishes later is picked up on a later try
    static DWORD last; const DWORD now = GetTickCount();
    if (g_tr_fr || now - last < 1000) return;
    last = now;
    const N3FramesApi* f = (const N3FramesApi*)N3ToolGet(N3_FRAMES_SVC, N3_FRAMES_VERSION, N3_FRAMES_DLL);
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
// is not stock, as Fight Context keys (shared/fight_ctx_keys.h training.kifloor.*), 20 Hz, written on change only.
static void TrKiFloorPublish(void (*set)(const char* key, int64_t v)) {
    static DWORD last; static int pubN = -1; static uint64_t pubK[N3CTX_KF_MAX]; static int64_t pubV[N3CTX_KF_MAX];
    const DWORD now = GetTickCount();
    if (now - last < 50) return;
    last = now;
    uint64_t k[N3CTX_KF_MAX]; int64_t v[N3CTX_KF_MAX]; int n = 0;
    if (g_kf_hooked == 1) {
        float stock = 0.0f; int haveStock = 0;
        for (int s = 0; s < N3T_SLOTS && n < N3CTX_KF_MAX; ++s) {
            const uint64_t K = g_kf_K[s];
            if (!K) continue;
            if (!haveStock) { stock = KfStock(); haveStock = 1; }
            const float eff = KfEffective(K, stock);
            if (eff == stock) continue;
            k[n] = K; v[n] = (int64_t)(eff * 1000.0f + (eff < 0.0f ? -0.5f : 0.5f)); ++n;
        }
    }
    char key[48];
    for (int i = 0; i < n; ++i) {
        if (i < pubN && pubK[i] == k[i] && pubV[i] == v[i]) continue;
        N3CtxKfKey(key, 'v', i); set(key, v[i]);
        N3CtxKfKey(key, 'k', i); set(key, (int64_t)k[i]);
        pubK[i] = k[i]; pubV[i] = v[i];
    }
    if (n != pubN) { set(N3CTX_KF_N, n); pubN = n; }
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
    const Nioh3CoreApi* c = N3ToolCore();
    if (c && c->ctx_set) {  // Training's freezes for the meters' clocks (Fight Context, no Training export needed)
        static int fz = -1, st = -1;
        const int f = (g_menu_frozen || g_dbg_frozen) ? 1 : 0, s = g_fz_over ? 1 : 0;
        if (f != fz) { fz = f; c->ctx_set(N3CTX_TR_FROZEN, f); }
        if (s != st) { st = s; c->ctx_set(N3CTX_TR_STEP, s); }
        AbHumanPublish(c->ctx_set);  // human bosses (automatic binding) for the meters' zero-Ki / juggle / Ki-row rules
        TrKiFloorPublish(c->ctx_set);  // Practice KiFloorDepth: the real Ki floor of each Training boss (the negative Ki meter's scale)
    }
}

#endif
