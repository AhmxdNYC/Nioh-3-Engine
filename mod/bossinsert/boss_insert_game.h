// TASK #153750: boss insert, game side. Compiled into Nioh3BossInsert.dll only (TASK #195783).
// [BossInsert] Enable 0 (default) = off. Mission / Chr / X Y Z / Yaw / SettleMs set the insert; BiInsertAt
// sets the same at run time (chr 0 or mission 0 = off). Training's Nioh3Training_InsertAt forwards here (Nioh3BossInsert_InsertAt).
// 2.0.28: works with Training off. The boss is spawned by the Summon tool (summon_abi.h: resources, owner pick, team fix) and its HP
// bar is the Bosses tool's (bar_show / bar_hide); its state comes from the bosses slot. bossinsert.c binds both and ticks this.
// Decision logic: boss_insert.h (BiStep). Trigger map: universal-optimizer docs/dev/boss-insert-spawn.md sec 10.
#include "boss_insert.h"
#include "../common/game_read.h"
#include "../common/ini_read.h"
typedef struct { uint32_t mission, chr; float x, y, z, yaw; } BiCfg;
static int g_cfg_bi = 0, g_cfg_bi_settle = 2000, g_cfg_bi_bar = -1;  // g_cfg_bi_bar: [BossInsert] HpBar (#153784)
static BiCfg g_bi_cfg, g_bi_next;            // g_bi_cfg: game thread only; g_bi_next: handed over by the export
static volatile LONG g_bi_pend;
static BiState g_bi;
static uint32_t g_bi_h; static int g_bi_slot; static DWORD g_bi_lastLog; static int g_bi_lastWhy = -1;  // g_bi_h: the actor handle once it stands
static int g_cfg_bi_gp = 0; static float g_cfg_bi_gp_r = 60.0f;  // TASK #154096: [BossInsert] GateProbe / GateProbeRadius
static int g_bi_gp_ok = -1; static uint64_t g_bi_gp_reg; static BiGp g_bi_gp;  // g_bi_gp_ok: -1 not checked, 0 bytes differ (off), 1 on
static int g_cfg_bi_rp = 0;  // TASK #154173: [BossInsert] RewardProbe
static int g_cfg_bi_cp = 0;  // TASK #155136: [BossInsert] CollProbe
static int g_cfg_bi_wr = 1;  // TASK #155338: [BossInsert] WallRelease (walls the mission switched on go off when the inserted boss dies)
static int g_bi_rp_ok = -1;  // -1 not installed yet, 0 bytes differ (off), 1 hooks on
static volatile uint64_t g_bi_rp_actor;  // inserted boss actor while its handle resolves (game thread writes, hooks compare only)
static uint64_t BiInsertActor(void) { return g_bi_h ? ActorByHandle(g_bi_h) : 0; }  // #154273: pipe 'kill ins' target (game thread)
static void BiLoadIni(const char* ini) {
    const char* S = "BossInsert";
    g_cfg_bi = IniBool(S, "Enable", 0, ini);
    g_cfg_bi_settle = IniClampI(IniInt(S, "SettleMs", 2000, ini), 0, 30000);
    g_bi_cfg.mission = IniU32(S, "Mission", "0", ini);
    g_bi_cfg.chr = IniU32(S, "Chr", "0", ini);
    g_bi_cfg.x = IniF32(S, "X", "0", ini);
    g_bi_cfg.y = IniF32(S, "Y", "0", ini);
    g_bi_cfg.z = IniF32(S, "Z", "0", ini);
    g_bi_cfg.yaw = IniF32(S, "Yaw", "0", ini);
    if (IniBool(S, "TwoBars", 0, ini)) Log("BOSSINSERT: [BossInsert] TwoBars is not used any more (the Bosses tool draws the insert's HP bar)");
    g_cfg_bi_bar = IniClampI(IniInt(S, "HpBar", -1, ini), -1, 1);
    g_cfg_bi_gp = IniBool(S, "GateProbe", 0, ini);
    g_cfg_bi_gp_r = IniClampF(IniF32(S, "GateProbeRadius", "60", ini), 1.0f, 500.0f);
    g_cfg_bi_rp = IniBool(S, "RewardProbe", 0, ini);
    g_cfg_bi_cp = IniBool(S, "CollProbe", 0, ini);
    g_cfg_bi_wr = IniBool(S, "WallRelease", 1, ini);
    if (!g_cfg_bi) g_bi_cfg.mission = g_bi_cfg.chr = 0;
    Log("BOSSINSERT (#153750): [BossInsert] Enable %d, Mission 0x%X, Chr %u, at %.0f %.0f %.0f yaw %.1f, SettleMs %d, HpBar %d, GateProbe %d radius %.0f m, RewardProbe %d, CollProbe %d, WallRelease %d (%s)", g_cfg_bi, g_bi_cfg.mission, g_bi_cfg.chr, g_bi_cfg.x, g_bi_cfg.y, g_bi_cfg.z, g_bi_cfg.yaw, g_cfg_bi_settle, g_cfg_bi_bar, g_cfg_bi_gp, g_cfg_bi_gp_r, g_cfg_bi_rp, g_cfg_bi_cp, g_cfg_bi_wr, ini);
}
static int BiInsertAt(uint32_t mission, float x, float y, float z, float yaw, uint32_t chr) {
    BiCfg c = {mission, chr, x, y, z, yaw};
    if (!mission || !chr) c.mission = c.chr = 0;
    g_bi_next = c; MemoryBarrier();
    InterlockedExchange(&g_bi_pend, 1);
    return c.chr != 0;
}
static void BiDisarm(void) { g_bi_cfg.chr = 0; g_bi_cfg.mission = 0; }
static __attribute__((noinline)) int BiMs(uint32_t* ms28, uint32_t* ms14) {
    uint64_t mm = 0, ms = 0; if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms) return 0;
    return GameRead32(ms + 0x28, ms28) && GameRead32(ms + 0x14, ms14);
}
// #153848: is cell id in the stage's loaded set (stage+0x540 entries, id = [entry] >> 4, same list StageLog/CellStarOf walk)?
// The '*' mark (entry+0xE8) is NOT a readiness signal here: a Boss Match arena cell never gets it (0x1CBC cell 662145 logged
// 'loaded(1)=[662145 ]' in 50 of 50 ARENA lines while the native and fallback fights ran in it), so the insert gate used to wait forever.
// Readiness = the engine's own area-objects predicate G8 (AreaObjPending, StageAreasObjectsReady 3B3A28), the same one ARENA hold uses.
static __attribute__((noinline)) int BiCellLoaded(uint32_t id) {
    uint64_t s = StageMgr(), n = 0; if (!id || !s || !Rd64(s + 0x560, &n)) return 0;
    __try {
        for (uint64_t i = 0; i < n && i < 256; ++i) {
            uint64_t e = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(s + 0x540, i);
            if (e && (*(uint32_t*)e >> 4) == id) return 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 0;
}
// the inserted boss's bosses slot (Summon tool): state, actor handle. 0 = no slot / unknown.
static int BiSlotState(N3BossInfo* out) {
    N3BossInfo bi; memset(&bi, 0, sizeof bi); bi.size = sizeof bi;
    if (!g_bi_slot || !g_bs || !g_bs->slot_info || !g_bs->slot_info(g_bi_slot, &bi)) return 0;
    if (out) *out = bi;
    return bi.state;
}
// the bar: the Bosses tool shows it once the boss stands (spawn flag N3_SP_BAR) and hides it when it dies or is despawned
static int BiBarOurs(void) { return g_bi_slot != 0 && g_bi_bar_on; }
static void BiBarHide(const char* why) { if (g_bi_slot && g_bs && g_bs->bar_hide) g_bs->bar_hide(g_bi_slot); g_bi_bar_on = 0; Log("BOSSINSERT HP bar hide for slot %d (%s)", g_bi_slot, why); }
// dead = the slot reads DEAD (hp+0x48 == 1 or HP 0), or it stood and left the actor table (GONE)
static __attribute__((noinline)) int BiActorDead(void) {
    const int st = BiSlotState(0);
    return st == N3_BS_DEAD || (st == N3_BS_GONE && g_bi_h);
}
static void BiBarApply(int a) {
    int ours = BiBarOurs();
    int g = BiBarStep(a, BiBarOn(g_cfg_bi_bar, g_bi_cfg.chr && g_bi_cfg.mission), g_bi_slot ? (uint32_t)g_bi_slot : 0, ours, ours && a == BI_NONE ? BiActorDead() : 0);
    if (g == BG_SHOW) {
        if (a == BI_KEEP && g_bs && g_bs->bar_show) g_bs->bar_show(g_bi_slot);  // a SPAWN asked with N3_SP_BAR
        g_bi_bar_on = 1; Log("BOSSINSERT HP bar for slot %d (HpBar %d, the Bosses tool's bar)", g_bi_slot, g_cfg_bi_bar);
    } else if (g == BG_HIDE) {
        if (a == BI_NONE) g_bi_bar_on = 0;  // dead or gone: the Bosses tool already hid it
        else BiBarHide(a == BI_CLEAR ? "reload / title" : "given up");
    }
}
// Parts, in this order: gate probe, collision probe, wall release, (probe snapshots here), reward probe; then the insert tick.
#include "boss_insert_gateprobe.h"
#include "boss_insert_collprobe.h"
#include "boss_insert_wall.h"
// Gate snapshots 1 and 2: the current state of every hash seen so far.
static void BiCollProbeSnap(int snap) {
    if (!g_cfg_bi_cp || g_bi_cp_ok != 1) return;  // #155915: WallRelease alone logs no snapshots
    BiCpSeenE l[BI_CP_SEEN]; int n; char tag[24];
    AcquireSRWLockExclusive(&g_bi_cp_lk); n = g_bi_cp_nseen; memcpy(l, g_bi_cp_seen, sizeof l); ReleaseSRWLockExclusive(&g_bi_cp_lk);
    if (BiCpLogOk()) Log("BOSSINSERT COLLPROBE snap %d: %d collision hashes seen", snap, n);
    snprintf(tag, sizeof tag, "snap %d", snap);
    for (int i = 0; i < n; ++i) BiCpPieces(tag, l[i].hash);
}
static void BiGateProbeTick(int a, unsigned now) {
    if (!g_cfg_bi_gp) return;
    if (g_bi_gp_ok < 0 && (a == BI_SPAWN || a == BI_KEEP)) g_bi_gp_ok = BiGpCheck();
    int snap = BiGpStep(&g_bi_gp, g_bi_gp_ok == 1, a, now);
    if (snap) { BiGateProbe(snap); BiCollProbeSnap(snap); }
}
#include "boss_insert_rewardprobe.h"
static void BiRewardProbeTick(int a) {
    if (!g_cfg_bi_rp) return;
    g_bi_rp_actor = g_bi_h ? ActorByHandle(g_bi_h) : 0;  // 0 once the handle is gone: a reused actor address is never taken for ours
    if (g_bi_rp_ok < 0 && (a == BI_SPAWN || a == BI_KEEP)) g_bi_rp_ok = BiRpInstall();
}
static inline __attribute__((always_inline, nodebug)) void BiRearmTick(void) {
    if (InterlockedExchange(&g_bi_pend, 0)) {
        MemoryBarrier(); if (BiBarOurs()) BiBarHide("boss insert re-armed");  // #153784: the old target's bar goes with it
        if (g_bi_slot && g_su && g_su->despawn && BiSlotState(0) == N3_BS_LOADING) g_su->despawn(g_bi_slot, 0);  // a queued spawn of the old target
        g_bi_cfg = g_bi_next;
        uint32_t e = g_bi.epoch + 1; memset(&g_bi, 0, sizeof g_bi); g_bi.epoch = e; g_bi_lastWhy = -1;  // a new target fires at the next ready point
        Log("BOSSINSERT armed by API: mission 0x%X chr %u at %.0f %.0f %.0f yaw %.1f", g_bi_cfg.mission, g_bi_cfg.chr, g_bi_cfg.x, g_bi_cfg.y, g_bi_cfg.z, g_bi_cfg.yaw);
    }
}
static inline __attribute__((always_inline)) void BiSpawnNow(const BiIn* in, const int a) {
    float pp[4] = {0}; int hp = PlayerPos(pp);
    int slot = 0;
    if (g_su && g_su->spawn) {  // the Summon tool: resources, an owner of its own (never one another mod's live boss holds), team fix
        N3SpawnReq r; memset(&r, 0, sizeof r);
        r.size = sizeof r; r.id = g_bi_cfg.chr; r.flags = N3_SP_BY_CHR | N3_SP_AT | (BiBarOn(g_cfg_bi_bar, 1) ? N3_SP_BAR : 0);
        r.pos[0] = g_bi_cfg.x; r.pos[1] = g_bi_cfg.y; r.pos[2] = g_bi_cfg.z; r.pos[3] = 1.0f; r.yaw = g_bi_cfg.yaw;
        snprintf(r.owner, sizeof r.owner, "BossInsert");
        slot = g_su->spawn(&r);
    }
    char why[96] = "";
    if (!slot && g_su && g_su->last_why) g_su->last_why(why, sizeof why);
    BiSpawned(&g_bi, slot > 0 ? (uint32_t)slot : 0); g_bi_slot = slot > 0 ? slot : 0; g_bi_h = 0;
    Log("BOSSINSERT mission 0x%X start %u epoch %u: summon chr %u at %.0f %.0f %.0f yaw %.1f -> slot %d%s%s; player %.0f %.0f %.0f", in->ms28, in->ms14, g_bi.epoch, g_bi_cfg.chr, g_bi_cfg.x, g_bi_cfg.y, g_bi_cfg.z, g_bi_cfg.yaw, slot,
        slot > 0 ? "" : g_su ? " (refused: " : " (refused: the Summon tool is not loaded", slot > 0 ? "" : g_su ? (why[0] ? why : "?") : ")", hp ? pp[0] : 0.0f, hp ? pp[1] : 0.0f, hp ? pp[2] : 0.0f);
    BiGateProbeTick(a, in->now);  // TASK #154096: snapshot 1 right after the insert
    BiRewardProbeTick(a);        // TASK #154173: hooks go in once the boss exists
}
// the slot's actor handle once it stands (probes, wall release, the pipe's 'kill ins')
static void BiSlotTrack(void) {
    N3BossInfo bi;
    const int st = BiSlotState(&bi);
    if ((st == N3_BS_ALIVE || st == N3_BS_DEAD) && bi.handle) g_bi_h = bi.handle;
}
static void BossInsertTick(void) {
    BiCollProbeTick();  // TASK #155136: hooks go in at the first tick (walls may switch before the insert)
    BiRearmTick();
    BiSlotTrack();
    if (!g_bi_cfg.chr || !g_bi_cfg.mission) return;
    BiIn in; memset(&in, 0, sizeof in);
    uint32_t cell = 0; int loaded = 0, blocking = 0, pending = 0;
    uint64_t gm = 0; in.gameMain = GrRd64(Grva(0x4759910), &gm) && gm;
    const uint8_t* gs = in.gameMain ? GameState() : 0;
    if (gs) { in.gs2 = gs[2]; in.gs3 = gs[3]; in.gs4 = gs[4]; } else in.gameMain = 0;
    in.seq = SeqState(); in.stage = StageState(); in.player = PlayerChar() != 0;
    in.msOk = BiMs(&in.ms28, &in.ms14);
    in.now = GetTickCount();
    if (in.msOk && in.ms14) BiWallMission(in.ms14);  // TASK #155338
    if (in.gameMain && in.msOk && in.ms28 == g_bi_cfg.mission && !in.gs2) {
        in.resReady = 1;  // the Summon tool loads the boss's resources itself (its slot reads LOADING until the boss stands)
        cell = MainCellId(); loaded = BiCellLoaded(cell);
        int aoOk = N3AreaObjPending(&blocking, &pending);
        in.cellOk = cell && loaded && aoOk && blocking == 0;  // #153848: no '*' (collision mark) test, see BiCellLoaded
        { const int st = BiSlotState(0); in.prevAlive = st == N3_BS_LOADING || st == N3_BS_ALIVE; }
    }
    // Turned off live: no new insert. A boss that already stands is followed to its end (its arena walls must still open);
    // one that is still loading is dropped.
    if (!lg_on() && g_su && g_su->despawn && BiSlotState(0) == N3_BS_LOADING) { g_su->despawn(g_bi_slot, 0); in.prevAlive = 0; }
    int a = BiStep(&g_bi, &in, BiLiveMission(lg_on(), in.prevAlive, g_bi_cfg.mission), (unsigned)g_cfg_bi_settle);
    if (a != BI_SPAWN) { BiGateProbeTick(a, in.now); BiRewardProbeTick(a); }  // TASK #154096 / #154173 (SPAWN: after CreateDynamic below)
    if (a == BI_NONE) {
        BiWallReleaseTick();  // TASK #155338
        BiBarApply(BI_NONE);
        if (g_bi.why != BI_W_DONE && g_bi.why != BI_W_MISSION && (g_bi.why != g_bi_lastWhy || in.now - g_bi_lastLog >= 1000)) {
            g_bi_lastLog = in.now; g_bi_lastWhy = g_bi.why;
            Log("BOSSINSERT wait (%s): mission 0x%X start %u epoch %u gs %d/%d/%d seq %u stage %d player %d | cell %u loaded %d star %d blocking %d placeable loads %d", BiWhy(g_bi.why), in.ms28, in.ms14, g_bi.epoch, in.gs2, in.gs3, in.gs4, in.seq, in.stage, in.player,
                cell, loaded, cell ? CellStarOf(cell) : 0, blocking, pending);
        }
        return;
    }
    g_bi_lastWhy = -1;
    switch (a) {
    case BI_LOAD:  // not reached (resReady is always 1: the Summon tool loads the resources)
        break;
    case BI_GIVEUP:
        Log("BOSSINSERT chr %u: resources not ready after %u ms, not inserted this load", g_bi_cfg.chr, BI_LOAD_TIMEOUT_MS);
        break;
    case BI_CLEAR:
        Log("BOSSINSERT clear: slot %d actor 0x%X left to the engine's reload (epoch %u, mission 0x%X start %u, GameMain %d)", g_bi_slot, g_bi_h, g_bi.epoch, in.ms28, in.ms14, in.gameMain);
        break;  // g_bi_h stays: BI_KEEP at the next ready point if the reload kept it
    case BI_KEEP:
        Log("BOSSINSERT keep: slot %d actor 0x%X survived the reload, no second insert (epoch %u)", g_bi_slot, g_bi_h, g_bi.epoch);
        break;
    case BI_SPAWN: {
        BiSpawnNow(&in, a);
        break; }
    }
    BiBarApply(a);  // #153784: SPAWN / KEEP show the bar, CLEAR / GIVEUP hide ours
}
