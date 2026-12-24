static void N3CatMergeAuto(uint32_t chr, const AmTable* t, int form) {
    char nm[64] = {0}; Nioh3Training_BossName(chr, nm, (int)sizeof nm);
    const int add = N3CatMergeEx(chr, t->m, t->n, nm, form);
    Log("AUTOMOVES chr %u: move catalogue now from game data (%d moves, %d new rows; next links, hits and unblockable replaced)%s", chr, t->n, add,
        form ? " - new form: its own action file replaced the old one (GitHub #94)" : "");
    if (g_n3cat_dropped) Log("AUTOMOVES catalogue full (%d rows of %d): %ld runtime rows dropped so far; a boss without rows has no move list or Repeat last move (GitHub #126)", (int)g_n3cat_n, N3CAT_CAP, (long)g_n3cat_dropped);
}
// pc2 #23907: the runtime move list of a boss for Nioh3BossRematch (its Boss moves page). abi = sizeof(AmMove) of the caller (-1 if it differs);
// returns the number of moves copied (0 = not read yet / AutoMoves off).
// BossRematch 0814ce4e was built before anim_hash/damage were added, so its record is the 20-byte prefix (through kind).
N3T_API int Nioh3Training_AutoMoves(uint32_t chr, void* out, int cap, int abi) {
    const int full = (int)sizeof(AmMove);
    const int old = (int)offsetof(AmMove, anim_hash);
    static int told;
    if (!told) { told = 1; Log("AUTOMOVES export: caller %d bytes, current record %d, installed Boss Rematch prefix %d", abi, full, old); }
    // human #126342: AmMove grew 124 -> 128 (proj); a 124-byte caller (Boss Rematch before proj) gets the 124-byte prefix (all but proj).
    if (abi != full && abi != AM_ABI_124 && abi != old) return -1;
    const AmTable* t = AmFor(chr); if (!t || !out || cap <= 0) return 0;
    const int n = t->n < cap ? t->n : cap;
    if (abi == full) { memcpy(out, t->m, sizeof(AmMove) * (size_t)n); return n; }
    uint8_t* d = (uint8_t*)out;
    for (int i = 0; i < n; ++i) memcpy(d + (size_t)i * (size_t)abi, &t->m[i], (size_t)abi);
    return n;
}
#include "../shared/gdi_stroke_text.h"  // boss numbers + boss hotkeys panels (AP Info / DPS used to pull it in; TASK #197465)
#include "../boss_numbers/boss_numbers_game.h"  // human 2026-12-03 boss HP / Ki numbers ([Practice] BossNumbers, default 0). Negative Ki meter is Nioh3FrameMeter.dll (TASK #196146).
#include "../practice/practice_freeze.h"
#include "../practice/practice_freeze_game.h"  // user #22589: Practice freeze + frame advance (F9 / F6, Practice hub rows)
#include "boss_ai/boss_hotkeys_game.h"  // human 2026-12-03: boss action keyboard shortcuts (Num 1..5, [Practice] BossKey*)
#include "ew_access.h"  // TASK #197465: Extra weapon slots live in Nioh3ExtraWeapons.dll ([ExtraWeapons] Enabled, default 0)
#include "hazard/hazard_guard_game.h"
#include "field_hold.h"
// #89181: same-world field teleport. The stage can already be state 5 while the destination cell
// has no collision mark, and one Warp lets the player fall through. Re-place every tick until the
// new main cell shows '*', then summon beside the player.
static struct { volatile LONG armed; int on, homeOk; float x, y, z, yaw, home[4]; uint32_t chr, cell0, cell; DWORD t0, tStar, lastLog; } g_fa;
static uint32_t MainCellId(void) {
    uint64_t s = StageMgr(); int32_t c = -1; if (!s) return 0;
    __try { c = *(int32_t*)(s + 0x504); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return c > 0 ? (uint32_t)c : 0;
}
static int CellStarOf(uint32_t id) {
    uint64_t s = StageMgr(), n = 0; if (!id || !s) return 0;
    __try { n = *(uint64_t*)(s + 0x560); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    // StageLog walks sub+0x40 (stage+0x540). The count StageLog prints is sub+0x60 (stage+0x560).
    for (uint64_t i = 0; i < n && i < 256; ++i) {
        uint64_t e = 0;
        __try { e = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(s + 0x540, i); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
        if (!e || (*(uint32_t*)e >> 4) != id) continue;
        __try { return *(uint8_t*)(e + 0xE8) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    }
    return 0;
}
static void FieldArriveStop(const char* why) {
    g_fa.on = 0; g_fa.tStar = 0; InterlockedExchange(&g_field_hold, 0);
    Log("FIELD stop (%s)", why);
}
N3T_API int Nioh3Training_FieldArrive(float x, float y, float z, float yaw, uint32_t chr) {
    if (!chr || g_fa.on || g_fa.armed) return 0;
    g_fa.x = x; g_fa.y = y; g_fa.z = z; g_fa.yaw = yaw; g_fa.chr = chr;
    InterlockedExchange(&g_fa.armed, 1);
    return 1;
}
static void FieldArriveTick(void) {
    if (g_fa.armed && !g_fa.on) {
        InterlockedExchange(&g_fa.armed, 0);
        g_fa.on = 1; g_fa.t0 = GetTickCount(); g_fa.tStar = 0; g_fa.lastLog = 0; g_fa.cell = 0;
        g_fa.homeOk = PlayerPos(g_fa.home); g_fa.cell0 = MainCellId();
        InterlockedExchange(&g_field_hold, 1);
        uint64_t e = ResEntry(g_fa.chr);
        if (!e || !*(uint8_t*)(e + 0x2c8)) { ResRequest(g_fa.chr); PoolAdd(g_fa.chr); }
        int w = Warp(g_fa.x, g_fa.y, g_fa.z, g_fa.yaw, 1);
        Log("FIELD warp %.0f %.0f %.0f yaw %.1f chr %u from cell %u -> %d", g_fa.x, g_fa.y, g_fa.z, g_fa.yaw, g_fa.chr, g_fa.cell0, w);
        StageLog("FIELD warp");
        if (w != 1) { FieldArriveStop("warp failed"); return; }
    }
    if (!g_fa.on) return;
    Warp(g_fa.x, g_fa.y, g_fa.z, g_fa.yaw, 0); // position only: do not restart the stream every frame
    DWORD now = GetTickCount();
    uint32_t cell = MainCellId();
    int star = CellStarOf(cell);
    unsigned starMs = 0;
    if (star == 1 && cell && cell != g_fa.cell0) {
        if (!g_fa.tStar || g_fa.cell != cell) g_fa.tStar = now;
        g_fa.cell = cell; starMs = now - g_fa.tStar;
    } else g_fa.tStar = 0;
    int step = FieldHoldStep(now - g_fa.t0, cell, star, g_fa.cell0, starMs);
    if (!g_fa.lastLog || now - g_fa.lastLog >= 1000) {
        g_fa.lastLog = now;
        Log("FIELD hold +%lu ms cell %u (from %u) star %d", (unsigned long)(now - g_fa.t0), cell, g_fa.cell0, star);
    }
    if (step == FH_HOLD) return;
    if (step == FH_HOME) {
        int hw = g_fa.homeOk ? Warp(g_fa.home[0], g_fa.home[1], g_fa.home[2], g_fa.home[3], 1) : 0;
        Log("FIELD cell %u still without star after %lu ms, home warp %d, summon not sent", cell, (unsigned long)(now - g_fa.t0), hw);
        FieldArriveStop("cell not ready");
        return;
    }
    char tok[32]; snprintf(tok, sizeof tok, "%u", g_fa.chr);
    int slot = SlotFree(); g_sp_slot_next = slot;
    int ok = slot < 0 ? 0 : SummonStart(tok, 400.0f);
    Log("FIELD cell %u star ready after %lu ms, summon %u -> %d", cell, (unsigned long)(now - g_fa.t0), g_fa.chr, ok);
    FieldArriveStop(ok ? "summon queued" : "summon refused");
}
// user #14309: a boss that just took slot s starts with the defaults: Stand still (idle), aggro = saved BossAggro, HP / Ki controls OFF.
static int g_cfg_dummy_inf = 1;  // [Summon] DummyInfiniteVitals (human #122116)
static void SlotNew(int s) {
    if (s < 0 || s >= N3T_SLOTS) return;
    g_slot_native[s] = 0;
    HgNew(s);
    InterlockedExchange(&g_slot_fight[s], 0); InterlockedExchange(&g_slot_rehold[s], 0); InterlockedExchange(&g_slot_aggro[s], EaCfgAggro());
    g_slot_ih[s] = 0; BvInit(); BvDefaults(&g_bv[s]); g_bv_live[s].live = 0;
    // human #122116: Training dummies start with infinite health and Ki (Active bosses > Boss X turns them off). A Boss Match keeps normal vitals.
    if (BvDummyInf(g_cfg_dummy_inf, g_tr.active, g_tr.practice)) { g_bv[s].infHp = 1; g_bv[s].infKi = 1; Log("BOSSVITALS Boss %c: Training dummy starts with infinite health and Ki (#122116)", 'A' + s); }
}
#include "native_slots_game.h"
#include "round_items_game.h"  // user 2026-12-23 items + soul cores back to the fight start on a round reset ([Summon] RoundItems), realm probe
#include "fieldboss_reset_game.h"  // user 2026-12-23 field boss instant reset ([Summon] FieldBossReset, Shift + P)
#include "move_list_panel_game.h"  // user 2026-12-23 Shift + M boss move list panel ([Practice] MoveListPanel, default 0)
typedef uint64_t (*PumpFn)(uint64_t, uint64_t, uint64_t, uint64_t);
static PumpFn o_pump;
// TASK #152716: the boss list for [BossAI] AttackCooldownScope = boss and the AGGRO log name (boss_ai_cd.h). Game thread, every 250 ms while the hook
// is installed. Bosses = what TR already treats as the fight: live Training boss slots (BvActor, the PstIsBossActor check) + every actor on the
// boss HP bar rows and the Boss Match actor (KbCollect, the KIBREAK watch / result card check). Character id: the slot's, the session boss's
// (g_tr.chr), or the bar row's placement in the fight roster / arena; name from the name table (Nioh3Training_BossName), else 'Boss <chr>'.
static uint32_t AcdChrOf(uint64_t a, uint32_t placement) {
    const int s = SlotOf(a); if (s >= 0 && g_slot_chr[s]) return g_slot_chr[s];
    if (g_bm.active && g_tr.chr && (a == g_bm.actor || (placement && placement == g_bm.id))) return g_tr.chr;
    if (placement && g_fb.row) for (unsigned i = 0; i < g_fb.row->count; ++i) if (g_fb.row->placement[i] == placement) return g_fb.row->chr[i];
    if (placement && g_ar.placement == placement) return g_ar.chr;
    return 0;
}
static void AcdAddBoss(AcdBoss* l, int* n, uint64_t a, uint32_t placement, uint64_t me) {
    uint64_t c = 0, ai = 0;
    if (!a || a == me || *n >= ACD_BOSS_MAX || !Rd64(a + 0x3B0, &c) || !c || !Rd64(c + 0x50, &ai) || !ai) return;  // brain = [[actor+0x3B0]+0x50]
    for (int i = 0; i < *n; ++i) if (l[i].actor == a) return;
    AcdBoss* b = &l[(*n)++]; memset(b, 0, sizeof *b);
    b->ai = ai; b->actor = a; b->chr = AcdChrOf(a, placement);
    if (!b->chr || !Nioh3Training_BossName(b->chr, b->name, (int)sizeof b->name) || !b->name[0])
        snprintf(b->name, sizeof b->name, b->chr ? "Boss %X" : "boss on the HP bar", b->chr);
}
// The bosses of the current fight: live Training boss slots + every actor on the boss HP bar rows (game thread).
static int AcdCollect(AcdBoss* l) {
    int n = 0; const uint64_t me = PlayerChar();
    for (int s = 0; s < N3T_SLOTS; ++s) AcdAddBoss(l, &n, BvActor(s), 0, me);
    uint64_t act[KB_MAX]; uint32_t who[KB_MAX] = {0}; const int k = KbCollect(act, KB_MAX, who);
    for (int i = 0; i < k; ++i) AcdAddBoss(l, &n, act[i], who[i], me);
    return n;
}
// TASK #154225 [BossTree] Log = 1: once per boss agent, which tree hashes it holds (boss_tree.h BtLogBoss).
static __attribute__((noinline)) void BtBossTick(void) {
    static DWORD t; const DWORD now = GetTickCount();
    if (!g_bt_log || g_bt_state != 1 || now - t < 1000) return;
    t = now;
    AcdBoss l[ACD_BOSS_MAX]; const int n = AcdCollect(l);
    for (int i = 0; i < n; ++i) BtLogBoss(l[i].ai, l[i].chr, l[i].name);
}
// TASK #154562 (human #154549): Dark Realm (Tokoyami) enter / exit log, every boss, read only (tokoyami_watch.h has the RE).
// TASK #197465: own mod Nioh3TokoyamiWatch.dll ([Summon] TokoyamiLog = 1 default).
#include "darkrealm/darkrealm_game.h"  // human #156969/#156988 Dark Realm toggle (DrTick from PstTick)
#include "tk_access.h"  // TASK #197465: the log itself is Nioh3TokoyamiWatch.dll; Training only names the bosses
static __attribute__((noinline)) void AcdBossTick(void) {
    static DWORD t; static int lastN = -1; static uint64_t lastAi[ACD_BOSS_MAX];
    const DWORD now = GetTickCount();
    if (!EaCdHooksLive() || now - t < 250) return;  // TASK #153400: the decide-frame hook uses the same list
    t = now;
    AcdBoss l[ACD_BOSS_MAX]; const int n = AcdCollect(l);
    AcdPublish(l, n);
    int changed = n != lastN; for (int i = 0; !changed && i < n; ++i) changed = l[i].ai != lastAi[i];
    if (changed) {
        lastN = n; for (int i = 0; i < n; ++i) lastAi[i] = l[i].ai;
        static int nLog; if (++nLog <= 60) {
            char m[400]; int o = snprintf(m, sizeof m, "AGGRO: bosses now %d", n);
            for (int i = 0; i < n && o < (int)sizeof m - 1; ++i) o += snprintf(m + o, sizeof m - (size_t)o, "%s %s (chr %u, ai %p)", i ? "," : ":", l[i].name, l[i].chr, (void*)l[i].ai);
            Log("%s", m);
        }
    }
}
