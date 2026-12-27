static void SetFlag(uint32_t id, uint8_t val) {
    uint64_t mm = 0; GrRd64(Grva(0x47514D0), &mm);
    ((void (*)(uint64_t, uint32_t, uint8_t, uint8_t))GrFn(0x70275C))(mm, id, val, 0);
    Log("FLAG SetMissionFlag(%u, %u) called (mgr %p)", id, val, (void*)mm);
}
// ---- gadget door/fog control (bridge 4718). Gadget::SetDoorControl{Normal=0,AbsoluteClose=3,AbsoluteOpen=4,...} (VM wrappers 60C7E4 / 60A45C / A52C0C, same template): build a message {vtbl 38F5468, placement id +8, mode +0x10}
// with 60C924(out, &id, &mode) -> shared pair, post it to the placement registry [c0+0x48] with 60BE48(reg, &pair), then release the pair. The registry routes it to the gadget with that placement id (no live actor wrapper needed on our side).
static int DoorCtl(uint32_t id, uint32_t mode) {
    uint64_t cm = CharMgr(), c0 = 0; if (!cm || !Rd64(cm, &c0) || !c0) { Log("DOOR: no character manager"); return 0; }
    uint64_t reg = 0; Rd64(c0 + 0x48, &reg); if (!reg) { Log("DOOR: no registry"); return 0; }
    uint64_t out[2] = {0, 0}; uint32_t m = mode;
    uint64_t* r = ((uint64_t* (*)(uint64_t*, uint32_t*, uint32_t*))GrFn(0x60C924))(out, &id, &m);
    uint64_t tmp[2] = {r[0], r[1]}; r[0] = r[1] = 0;
    ((void (*)(uint64_t, uint64_t*))GrFn(0x60BE48))(reg, tmp);
    uint64_t obj = tmp[1];
    if (obj && InterlockedDecrement((volatile LONG*)(obj + 8)) == 0) {
        void** vt = *(void***)obj; ((void (*)(uint64_t))vt[0])(obj);
        if (InterlockedDecrement((volatile LONG*)(obj + 0xC)) == 0) ((void (*)(uint64_t))vt[1])(obj);
    }
    Log("DOOR SetDoorControl(%u, mode %u) posted to registry %p", id, mode, (void*)reg);
    return 1;
}
static struct { int active, spawned, released, cross, xHeld, lsend, noBoss; uint32_t chr, placement; int world; float p[4], yaw, b[4], byaw; DWORD t0, tReady, tSpawn, lastLog, tOwn, lastAct; int lastState, lastCell, nact, actIdx; } g_ar;
// ally #618/pc 05:48: cross-world swaps spawned the boss and released the player while the arena cells were still streaming and the game's own load cover
// (GAMESTATE[2]) was up: ~11 s live fight on a black scene (Shingen, Ally). [Fade] AreaWaitCrossMs (default 15000, 0 = off): for CROSS-world arenas only, hold the
// player at the arena and the boss unspawned until no cell is blocking and GAMESTATE[2] is 0, at most this long after 'ready'; the fade-in then waits for the
// same condition within the same window. Same-world swaps are unchanged ([Fade] AreaWaitMs).
static int g_cfg_fade_areawait_x = 15000, g_cfg_coverrel = -1;  // [ArenaSwap] CoverReleaseMs (pc2 #8619, default -1 = off): cross-world arena only, N ms after 'ready' clear GAMESTATE[2] (the game's load/control cover) by hand
static int AreaObjPending(int* blocking, int* pending); static const uint8_t* GameState(void); static void AreaObjDetail(const char* why);
// user #9133: with CoverReleaseMs 0 the player had control 0.5 s after the click but the screen stayed black ~30-40 s (pc 19:54/19:57: black ends exactly when
// the mission sequencer leaves its load states, seq 15 -> 16/17, 19:55:30.2 / 19:57:47.2), and the boss (spawned at +0.3 s) attacked in the black.
// [ArenaSwap] BossGraceAfterCoverMs (default 1500, -1 = off): every arena-swap boss spawns with its AI off (668D74) and gets it back (66982C) only
// BossGraceAfterCoverMs after the screen is really visible = GAMESTATE[2] 0, mission seq state not 1..15 (the native load cover) and our fade overlay clear.
// BossHoldMaxMs (default 60000) caps the hold.
static int g_cfg_bossgrace = 1500, g_cfg_bosshold_max = 60000;
// #9182 (notes/black-source-9182.md): the black after a cross-world Fight now is the game's own loading-screen widget, closed only when the mission
// sequencer reaches state 0xB (223BE08 -> UiLoadingScreenEnd 3B1B6C, void(void)). [ArenaSwap] LoadingScreenEndMs (default -1 = off): cross-world arena
// only, N ms after 'ready' call UiLoadingScreenEnd once per swap on the game thread (GAMESTATE[2] is left alone; CoverReleaseMs is independent).
static int g_cfg_lsend = -1;
static void FadeWant(int on, const char* why);
static void EntryLs(int on, const char* why);
static void EntryCoverEnd(const char* why);
static void EntryCoverFight(void);
static int EntryCoverProtect(void);
static void BhStart(uint32_t handle);
// pc 2026-10-16 (fnowvis3): on pc the arena 'ready' waited 9.3 s for sequencer state 5 (1912 open-world placeable loads); with
// CrossWorldAreaObjSkipMs > 0 the game lifts its load cover while placeables still stream, so the hold/fade only wait for GAMESTATE[2] = 0.
// user #8236/#8248 (pc2: Shingen arena cells 193960/439542/633740 are only requested at stage state 4->5, the old world is waited on in sequencer state 4):
// [ArenaSwap] CrossWorldForceCells = 1: (a) sequencer state 4's StageAreasObjectsReady for the OLD world passes at once, (b) the stream centre is put on the
// arena point at the click and again when the stage holds the target world, (c) the arena cells are admitted then directly (3A0534 with defer = 1, the
// pending-list bypass) instead of waiting for state 5. 0 (default) = off.
static int XArenaClear(int* b, int* p) { const uint8_t* gs = GameState(); *b = *p = 0; AreaObjPending(b, p); return (g_cfg_xaoskip > 0 || !*b) && !(gs && gs[2]); }
static int OwnerActivateOne(void) {  // next registered placement with an enemy record and no live actor -> ActivatePlacement; 1 = one was tried
    uint64_t cm = 0, c0 = 0; GrRd64(Grva(0x45B9E40), &cm); if (!cm) return 0; Rd64(cm, &c0); if (!c0) return 0;
    uint64_t* reg = *(uint64_t**)(c0 + 0x48); uint64_t arr = reg[0], cnt = reg[1];
    for (; (uint64_t)g_ar.actIdx < cnt; ++g_ar.actIdx) {
        uint64_t i = g_ar.actIdx; uint32_t id = *(uint32_t*)(arr + i * 16); uint64_t w = *(uint64_t*)(arr + i * 16 + 8), live = 0, rec = 0;
        if (id <= 1 || id >= 0x10000000 || !w || id == g_arena_placement) continue;
        Rd64(w, &live); Rd64(w + 0x18, &rec);
        if (live || !rec) continue;
        ++g_ar.actIdx; ++g_ar.nact;
        uint8_t r = ((uint8_t (*)(uint32_t, uint32_t, uint8_t, uint32_t))GrFn(0x1180740))(id, 0, 0, 0);
        Log("ARENA owner-activate #%d: ActivatePlacement(%u) -> %u", g_ar.nact, id, r); return 1;
    }
    return 0;
}
// Site #8: the arena trigger can create its native placement as well as our
// dynamic boss. Remove ONLY that exact placement, never other roster slots or
// arbitrary actors with the same character/handle (dynamic handles are shared).
static int CurWorld(void);
// that exact native placement (record placement + character) live in `world`: delete it (deferred); 1 = it is (still) there
static int ArenaNativeDuplicateOf(uint32_t placement, uint32_t chr, int world, const char* tag) {
    if (!placement || CurWorld() != world) return 0;
    uint64_t w = FindWrapper(placement), actor = 0, rec = 0;
    if (!w || !Rd64(w, &actor) || !actor || actor == PlayerChar() || InSp(actor) ||
        !Rd64(w + 0x18, &rec) || !rec || *(uint32_t*)rec != placement || *(uint32_t*)(rec + 4) != chr) return 0;
    uint64_t cur[1024]; int n = Actors(cur, 1024), live = 0;
    for (int i = 0; i < n; ++i) if (cur[i] == actor) live = 1;
    if (!live) return 0;
    static uint64_t last; static DWORD at;
    DWORD now = GetTickCount();
    if (actor != last || now - at >= 500) {
        last = actor; at = now;
        ActorDelete(actor);
        Log("%s: native placement %u chr %u actor %p removed (delete, not force-kill)", tag, placement, chr, (void*)actor);
    }
    return 1; // deletion is deferred; do not create the dynamic boss until gone
}
static int ArenaNativeDuplicate(void) { return ArenaNativeDuplicateOf(g_ar.placement, g_ar.chr, g_ar.world, "ARENA dedupe"); }
static int FallbackDedupe(void);
static inline __attribute__((always_inline, nodebug)) void ArenaLoadEnd(const DWORD now, const DWORD dt) {
    g_ar.lsend = 1;  // once per swap (g_ar is zeroed per swap); only while this cross-world swap is active
    ((void (*)(void))GrFn(0x3B1B6C))();
    // notes/loadscreen-state-study.md: the widget closes but the game's black fader [4758BA0] stays faded out until seq 0x12 (223ACF5
    // BlackFadeIn(0, 30.0f, 0.0f)). Issue the same fade-in now and drop our own overlay; seq 0x12 re-issues both later (no-ops).
    ((void (*)(uint32_t, float, float))GrFn(0x345508))(0, 30.0f, 0.0f);
    FadeWant(0, "lsend");
    EntryLs(0, "lsend");
    Log("LSEND +%lu ms: UiLoadingScreenEnd + BlackFadeIn(0, 30, 0) + overlay off, %lu ms after ready (LoadingScreenEndMs %d)", dt, now - g_ar.tReady, g_cfg_lsend);
}
static inline __attribute__((always_inline)) void ArenaSpawn(float* b, const uint32_t owner, const DWORD now, const DWORD dt) {
    g_nsnap = Actors(g_snap, 1024);
    uint32_t r = CreateBoss(g_ar.chr, b, g_ar.byaw, owner, "ARENA");
    g_watch = r != 0; g_watch_id = r; g_watch_t0 = now; g_ar.spawned = 1; g_ar.tSpawn = now;
    g_watch_chr = g_ar.chr; g_watch_slot = -1; g_watch_session = r && g_tr.active;  // ally #89: arena boss = Boss A (WatchTick); g_watch_chr was stale here
    Log("ARENA +%lu ms CreateDynamic(%u owner %u) at %.0f %.0f %.0f yaw %.1f -> 0x%X", dt, g_ar.chr, owner, b[0], b[1], b[2], g_ar.byaw, r);
    { float pp[4] = {0}; PlayerPos(pp); const float dx = b[0] - pp[0], dy = b[1] - pp[1], dz = b[2] - pp[2];
      RushTrace(RT_SPAWNED, "boss chr %u -> 0x%X at %.0f %.0f %.0f yaw %.1f, player at %.0f %.0f %.0f, distance %.1f m", g_ar.chr, r, b[0], b[1], b[2], g_ar.byaw, pp[0], pp[1], pp[2], sqrtf(dx * dx + dy * dy + dz * dz) / 100.0f); }
    if (r && g_autogauge) FakeGaugeRequest(r, owner);
    if (r && g_cfg_bossmode) BossModeBegin(r, g_cfg_notify);
    if (r && g_cfg_bgm && g_ar_bgm) BgmStart(g_ar_bgm);
    if (r) BhStart(r);  // #9133 boss AI held until the screen is visible + BossGraceAfterCoverMs
}
static void NativeFieldTick(void);  // native_field.h (human 2026-12-23)
static void ArenaTick(void) {
    int duplicate = 0, holding = 0;
    // noBoss 2 = native field route: the game's own placement is the fight, never deleted here
    if ((g_ar.active && g_ar.noBoss != 2) || (g_tr.active && g_tr.arena)) duplicate = FallbackDedupe();
    NativeFieldTick();
    if (!g_ar.active) return;
    DWORD now = GetTickCount(), dt = now - g_ar.t0;
    uint64_t s = StageMgr(); int st = StageState(), cell = s ? *(int32_t*)(s + 0x504) : -2;
    if (st != g_ar.lastState || cell != g_ar.lastCell) { Log("ARENA +%lu ms stage state %d -> %d, cell %d -> %d", dt, g_ar.lastState, st, g_ar.lastCell, cell); g_ar.lastState = st; g_ar.lastCell = cell; }
    if (g_cfg_lsend >= 0 && g_ar.cross && g_ar.tReady && !g_ar.lsend && now - g_ar.tReady >= (DWORD)g_cfg_lsend) {
        ArenaLoadEnd(now, dt);
    }
    float pos[4] = {0}; PlayerPos(pos);
    if (!g_ar.released) {
        Warp(g_ar.p[0], g_ar.p[1], g_ar.p[2], g_ar.yaw, 0);  // hold until the cells around the arena are in
        uint64_t e = g_ar.noBoss ? 0 : ResEntry(g_ar.chr); int res = g_ar.noBoss || (e && *(uint8_t*)(e + 0x2c8));  // Boss Rush travel: no boss to load
        if (st == 5 && res && dt >= 300) {
            if (!g_ar.tReady) { g_ar.tReady = now; Log("ARENA +%lu ms ready: stage state 5 and boss resources loaded", dt); StageLog("ARENA stage"); }
            if (!g_ar.spawned && g_ar.cross && g_cfg_fade_areawait_x > 0) {  // cross-world: boss + control wait for the arena cells and the game's load cover
                int cb, cp; const uint8_t* gs = GameState();
                if (g_cfg_coverrel >= 0 && gs && gs[2] && now - g_ar.tReady >= (DWORD)g_cfg_coverrel) { ((volatile uint8_t*)gs)[2] = 0; static int once; if (once++ < 3) Log("COVER +%lu ms: GAMESTATE[2] cleared by hand %lu ms after ready (CoverReleaseMs %d)", dt, now - g_ar.tReady, g_cfg_coverrel); }
                int clear = XArenaClear(&cb, &cp);
                if (!clear && now - g_ar.tReady < (DWORD)g_cfg_fade_areawait_x) {
                    { static DWORD tDet; if (!g_ar.xHeld || now - tDet >= 1000) { tDet = now; AreaObjDetail("ARENA hold"); } }
                    if (!g_ar.xHeld) { g_ar.xHeld = 1; Log("ARENA +%lu ms cross-world: holding boss spawn + control until the arena cells are in (%d cells blocking, %d placeable loads, GAMESTATE[2] %u; AreaWaitCrossMs %d)", dt, cb, cp, gs ? gs[2] : 0xFF, g_cfg_fade_areawait_x); RushTrace(RT_HOLD, "cross-world hold: %d cells blocking, %d placeable loads, GAMESTATE[2] %u", cb, cp, gs ? gs[2] : 0xFF); }
                    holding = 1;  // 2.0.16-test2 23:06:39.972: the no-boss release below ran in this same tick (rush_flow_calc.h RushArenaRelease)
                    goto owner_wait;
                }
                if (g_ar.xHeld == 1) { g_ar.xHeld = 2; Log("ARENA +%lu ms cross-world hold over after %lu ms: %s (%d cells blocking, %d placeable loads, GAMESTATE[2] %u)", dt, now - g_ar.tReady, clear ? "arena cells in" : "TIMEOUT", cb, cp, gs ? gs[2] : 0xFF); RushTrace(RT_HOLD, "cross-world hold over after %lu ms: %s", now - g_ar.tReady, clear ? "arena cells in" : "TIMEOUT"); }
                else if (!g_ar.xHeld) { g_ar.xHeld = 2; Log("ARENA +%lu ms cross-world: arena already clear at ready, no hold", dt); }
            }
            if (!g_ar.spawned && !g_ar.noBoss) {
                if (duplicate) goto owner_wait;
                __attribute__((aligned(16))) float b[4] = {g_ar.b[0], g_ar.b[1], g_ar.b[2], 1.0f};
                uint32_t owner = PickOwner();
                if (owner <= 1 && (g_cfg_ownwait > 0 || g_cfg_ownact)) {
                    DWORD wait = g_cfg_ownwait > 0 ? (DWORD)g_cfg_ownwait : 4000;
                    if (!g_ar.tOwn) { g_ar.tOwn = now; Log("ARENA +%lu ms no live owner yet: waiting up to %lu ms (OwnerActivate %d)", dt, wait, g_cfg_ownact); }
                    if (g_cfg_ownact && g_ar.nact < 12 && now - g_ar.lastAct >= 250) { g_ar.lastAct = now; OwnerActivateOne(); }
                    if (now - g_ar.tOwn < wait) goto owner_wait;
                    Log("ARENA owner wait over after %lu ms", now - g_ar.tOwn);
                } else if (owner > 1 && g_ar.tOwn) Log("ARENA owner %u found %lu ms after the wait began", owner, now - g_ar.tOwn);
                if (owner <= 1) { Log("ARENA WARNING no live registered actor to own the boss: owner = player (%s)", g_cfg_teamfix ? "TeamFix 1: boss created on the enemy team" : "TeamFix 0: the boss will be passive"); DumpOwnerState("arena-no-owner"); g_dump_pending = 1; g_dump_owner = owner; }
                ArenaSpawn(b, owner, now, dt);
            }
            owner_wait:
            if (RushArenaRelease(g_ar.noBoss, duplicate, holding, g_ar.spawned, now - g_ar.tSpawn)) {
                g_ar.released = 1;
                if (g_ar.noBoss) Log("ARENA +%lu ms CONTROL: player released at %.0f %.0f %.0f, no boss (%s)", dt, pos[0], pos[1], pos[2], g_ar.noBoss == 2 ? "native field route: the game's own boss" : "Boss Rush arena travel");
                else Log("ARENA +%lu ms CONTROL: player released at %.0f %.0f %.0f (command -> control %.2f s)", dt, pos[0], pos[1], pos[2], dt / 1000.0);
                RushTrace(RT_RELEASED, "control released, player %.0f %.0f %.0f%s", pos[0], pos[1], pos[2], g_ar.noBoss ? " (no boss)" : "");
            }
        } else if (dt > 30000) { Log("ARENA +%lu ms timeout: state %d res %d - releasing", dt, st, res); g_ar.released = 1; }
    }
    if (now - g_ar.lastLog >= 500) { g_ar.lastLog = now; Log("ARENA +%lu ms player %.0f %.0f %.0f state %d", dt, pos[0], pos[1], pos[2], st); }
    if (g_ar.released && dt > 15000 + (g_ar.tReady ? g_ar.tReady - g_ar.t0 : 0)) { Log("ARENA monitor end"); g_ar.active = 0; }
}

static int g_cfg_enable = 1, g_cfg_preload = 1, g_cfg_preload_max = 3, g_cfg_hook = 0, g_cfg_ambient = 0, g_cfg_bossdist = 900, g_cfg_anchor = 1;
// The arena's building block: warp the player to the arena pose and hold until the stage is in, then spawn the boss (ArenaTick).
// noBoss (Boss Rush arena travel): the same warp / hold / settle, no boss and no boss resources; the arena's own native placement
// (placement / chr) is deleted if the trigger makes it, and control waits until it is gone.
static int StartArenaEx(uint32_t chr, const float* p, const float* b, float byaw, uint32_t placement, int noBoss) {
    BgmStop("new swap");
    for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i]) Despawn(i);  // one swapped-in boss at a time
    memset(&g_ar, 0, sizeof g_ar); g_ar.noBoss = noBoss;
    g_ar.placement = g_arena_placement = placement; g_ar.world = CurWorld();
    g_ar.chr = chr; memcpy(g_ar.p, p, 3 * sizeof(float)); g_ar.yaw = p[3]; memcpy(g_ar.b, b, 3 * sizeof(float)); g_ar.byaw = byaw;
    g_ar.t0 = GetTickCount(); g_ar.lastState = -9; g_ar.lastCell = -9; g_ar.cross = g_xw_busy;
    StageLog("ARENA before");
    uint64_t e = noBoss ? 0 : ResEntry(chr);
    if (!noBoss && (!e || !*(uint8_t*)(e + 0x2c8))) { ResRequest(chr); PoolAdd(chr); }
    int r = Warp(g_ar.p[0], g_ar.p[1], g_ar.p[2], g_ar.yaw, 1);
    Log("ARENA start chr %u player -> %.0f %.0f %.0f yaw %.1f boss -> %.0f %.0f %.0f: warp %d (+%lu ms), resources %s", chr, g_ar.p[0], g_ar.p[1], g_ar.p[2], g_ar.yaw, g_ar.b[0], g_ar.b[1], g_ar.b[2], r, GetTickCount() - g_ar.t0,
        noBoss ? "none (no boss)" : e && *(uint8_t*)(e + 0x2c8) ? "preloaded" : "loading");
    { const float dx = g_ar.b[0] - g_ar.p[0], dy = g_ar.b[1] - g_ar.p[1], dz = g_ar.b[2] - g_ar.p[2];
      RushTrace(RT_PLACED, "%s: player pose %.0f %.0f %.0f yaw %.1f, boss pose %.0f %.0f %.0f (%.1f m apart), world 0x%02X, cross-world %d, warp %d", noBoss ? "arena only (no boss)" : "arena + boss",
                g_ar.p[0], g_ar.p[1], g_ar.p[2], g_ar.yaw, g_ar.b[0], g_ar.b[1], g_ar.b[2], sqrtf(dx * dx + dy * dy + dz * dz) / 100.0f, g_ar.world, g_ar.cross, r); }
    g_ar.active = r == 1;
    return r == 1;
}
static int StartArena(uint32_t chr, const float* p, const float* b, float byaw, uint32_t placement) { return StartArenaEx(chr, p, b, byaw, placement, 0); }

// ---- arena table (Nioh3Training_arenas.tsv, tools/gen_arena_table.py): mission, start, world, char, placement, player x y z yaw, boss x y z, kind, id, name
#include "dr_api.h"  // ArenaRow. cells: optional 16th tsv column (comma list) = CrossWorldCellSkip whitelist
// #72056: generated identity roster for native door fights and timeout fallback.
#include "fallback_rosters_gen.h"
#include "native_entry_boxes_gen.h"
#include "native_entry_sequences_gen.h"
#include "native_no_boss_mode_gen.h"
static struct { const FallbackRoster* row; unsigned index; int ended, complete, native; uint32_t handle, killed, owned, seen, woke, hpSeen, struck, barAsked; uint8_t barTries[FALLBACK_ROSTER_MAX], barBusy[FALLBACK_ROSTER_MAX]; DWORD nextAt, barAskAt[FALLBACK_ROSTER_MAX], zeroAt[FALLBACK_ROSTER_MAX]; uint64_t hp0[FALLBACK_ROSTER_MAX]; int pose; float pp[4], bp[3], face; char name[64]; } g_fb;
// Native script phases share a single attempt even when the spawn roster is ambiguous.
static struct { const ArenaRow* row; int armed, started, active, ended, logOpen, releasing; DWORD pendingAt; uint32_t killedAtArm; } g_np;
static int g_wavesOn;
static uint64_t g_wavesToken;
static void WavesFightReset(void) { g_wavesOn = 0; g_wavesToken = 0; }
static void NativePhaseEvent(int phase) {
    if (!g_np.armed || g_np.ended) return;
    if (phase == 1) {
        g_np.started = g_np.active = 1; g_np.pendingAt = 0; g_np.killedAtArm = g_fb.killed;
        if (g_fb.native) g_fb.nextAt = 0; // a new script phase owns the next member
    } else if (phase == 2) {
        g_np.active = 0;
        if (!g_np.pendingAt) g_np.pendingAt = GetTickCount() + 8000;
    }
}
static int FallbackMulti(void) { return g_fb.row && g_fb.row->count > 1; }
static void FallbackTracked(uint32_t handle, uint32_t chr) {
    if (FallbackMulti() && !g_fb.ended && chr == g_fb.row->chr[g_fb.index]) g_fb.handle = handle;
}
static int RosterDefeat(unsigned i, DWORD now) {
    if (!FallbackMulti() || g_fb.ended || i >= g_fb.row->count || (g_fb.killed & (1u << i))) return 0;
    g_fb.killed |= 1u << i;
    g_fb.complete = g_fb.killed == ((1u << g_fb.row->count) - 1u);
    // 2 s, not the 8 s win grace in pendingAt. The next script phase was measured at 1.3 s.
    // Logged multi-boss gaps never had a native member inside the old 8 s. HP 0 still waits its own 4.5 s first.
    g_fb.nextAt = now + 2000;
    Log("ROSTER %s: confirmed chr %u defeated, mask %X/%X%s", g_fb.row->id,
        g_fb.row->chr[i], g_fb.killed, (1u << g_fb.row->count) - 1u, g_fb.complete ? " FINAL" : "; wait for native phase");
    return 1;
}
static int RosterNextIndex(void) {
    for (unsigned i = 0; FallbackMulti() && i < g_fb.row->count; ++i)
        if (!(g_fb.killed & (1u << i))) return (int)i;
    return -1;
}
static int FallbackDedupe(void) {
    if (!FallbackMulti()) return ArenaNativeDuplicate();
    // Reuse all existing world/record/player/tracked/live checks, for this roster only.
    uint32_t placement = g_ar.placement, chr = g_ar.chr; int duplicate = 0;
    for (unsigned i = 0; i < g_fb.row->count; ++i) {
        if (g_fb.native && !(g_fb.owned & (1u << i))) continue; // preserve script-owned future phases
        g_ar.placement = g_fb.row->placement[i]; g_ar.chr = g_fb.row->chr[i];
        duplicate |= ArenaNativeDuplicate();
    }
    g_ar.placement = placement; g_ar.chr = chr;
    return duplicate;
}
// #23451: the table is generated from the game data by tools/auto_arena.py (every boss incl. DLC: one R/D row per mission, then S<chr> rows for every
// further boss character, kind 'field' = an open-field placement with no arena trigger). MAXROWS leaves room for future DLC.
#define MAXROWS 512
static ArenaRow g_rows[MAXROWS]; static int g_nrows;
// user #22984: kind 'summon' rows (tools/gen_summon_rows.py) = summon-only bosses with no arena data, kept apart from g_rows so the Fight now /
// world / preload scans never see them. mission != 0: a catalogue row (menu token R<mission>); mission 0: the per-boss roster (id S<chr>).
static struct { uint32_t mission, chr; char id[16], name[64]; } g_sum[MAXROWS]; static int g_nsum, g_nroster;
// #23436/#23447/#23451/#23479: rows derived in-process from the game's own data files (arena_scan.h, the C port of tools/auto_arena.py, no game
// addresses). [ArenaSwap] AutoArena = 1 (default): after the TSV (= cache + override) every scanned row whose mission (R/D rows) or boss character
// (S rows) the TSV does not have is added, so a game patch / DLC boss gets its arena with no table update; new characters also join the summon
// roster (named 'Boss <chr>' until the TSV names them). 0 = TSV only; inventory safety scanning still runs.
static int g_cfg_autoarena = 1;
#define AS_LOG(...) Log(__VA_ARGS__)
#include "arena/arena_scan.h"
#include "../common/arena_tsv.h"
static void AddSummonRow(uint32_t mission, uint32_t chr, const char* id, const char* name) {
    // Cache + automatic scan may describe the same roster entry. Deliberate A/B
    // summons remain independent; this deduplicates menu data only.
    for (int i = 0; i < g_nsum; ++i) if (g_sum[i].mission == mission && g_sum[i].chr == chr) return;
    if (!chr || g_nsum >= MAXROWS) return;
    g_sum[g_nsum].mission = mission; g_sum[g_nsum].chr = chr;
    snprintf(g_sum[g_nsum].id, sizeof g_sum[0].id, "%s", id);
    snprintf(g_sum[g_nsum].name, sizeof g_sum[0].name, "%s", name);
    ++g_nsum; g_nroster += !mission;
}
static void AsAddRow(const AsRow* s, void* ctx) {
    int* added = (int*)ctx;
    if (!strcmp(s->kind, "summon")) {
        const char* name = 0; char fallback[64];
        for (int i = 0; i < g_nrows && !name; ++i) if (g_rows[i].mission == s->mission) name = g_rows[i].name;
        snprintf(fallback, sizeof fallback, "Boss %u", s->chr);
        AddSummonRow(s->mission, s->chr, s->id, name ? name : fallback);
        return;
    }
    if (!g_cfg_autoarena) return;
    for (int i = 0; i < g_nrows; ++i) {
        if (s->id[0] != 'S' && g_rows[i].id[0] != 'S' && g_rows[i].mission == s->mission) return;  // the TSV has this mission
        if (g_rows[i].chr == s->chr && (s->id[0] == 'S' || !_stricmp(g_rows[i].id, s->id))) return;  // or this boss character
    }
    if (g_nrows >= MAXROWS) return;
    ArenaRow* r = &g_rows[g_nrows++]; memset(r, 0, sizeof *r);
    r->mission = s->mission; r->start = s->start; r->world = s->world; r->chr = s->chr; r->placement = s->placement;
    for (int i = 0; i < 4; ++i) r->p[i] = (float)s->p[i];
    for (int i = 0; i < 3; ++i) r->b[i] = (float)s->b[i];
    for (int i = 0; i < g_nrows - 1 && !r->nwcells; ++i) if (g_rows[i].wlOwn && g_rows[i].world == r->world) { memcpy(r->wcells, g_rows[i].wcells, sizeof r->wcells); r->nwcells = g_rows[i].nwcells; }  // was kCellsB1 for world 0xB1
    snprintf(r->kind, sizeof r->kind, "%s", s->kind); snprintf(r->id, sizeof r->id, "%s", s->id);
    const char* nm = 0; for (int i = 0; i < g_nsum && !nm; ++i) if (g_sum[i].chr == s->chr) nm = g_sum[i].name;
    for (int i = 0; i < g_nrows - 1 && !nm; ++i) if (g_rows[i].chr == s->chr) nm = g_rows[i].name;
    if (nm) snprintf(r->name, sizeof r->name, "%s", nm); else snprintf(r->name, sizeof r->name, "Boss %u", s->chr);
    int inRoster = 0; for (int i = 0; i < g_nsum; ++i) if (g_sum[i].chr == s->chr) inRoster = 1;
    if (r->id[0] == 'S' && !inRoster && g_nsum < MAXROWS) {
        g_sum[g_nsum].mission = 0; g_sum[g_nsum].chr = s->chr; snprintf(g_sum[g_nsum].id, sizeof g_sum[0].id, "%s", r->id); snprintf(g_sum[g_nsum].name, sizeof g_sum[0].name, "%s", r->name); ++g_nsum; ++g_nroster;
    }
    Log("ARENASCAN: added %s %s mission 0x%X world 0x%02X chr %u (%s), not in the TSV", r->kind, r->id, r->mission, r->world, r->chr, r->name);
    ++*added;
}
static void LoadTable(void) {
    char path[MAX_PATH]; TrFilePath(path, "Nioh3Training_arenas.tsv");
    FILE* f = fopen(path, "r"); char line[512];
    if (!f) Log("arena table %s not found", path);
    while (f && fgets(line, sizeof line, f) && g_nrows < MAXROWS) {
        N3ArenaTsvRow t;  // common/arena_tsv.h (shared with Nioh3Jumpscare's roster)
        if (!N3ArenaTsvParse(line, &t)) continue;
        ArenaRow* r = &g_rows[g_nrows];
        r->mission = t.mission; r->start = t.start; r->world = t.world; r->chr = t.chr; r->placement = t.placement;
        for (int i = 0; i < 4; ++i) r->p[i] = t.p[i];
        for (int i = 0; i < 3; ++i) r->b[i] = t.b[i];
        snprintf(r->kind, sizeof r->kind, "%s", t.kind); snprintf(r->id, sizeof r->id, "%s", t.id); snprintf(r->name, sizeof r->name, "%s", t.name);
        r->ncells = 0; r->nwcells = 0; r->wlOwn = 0;  // optional col 17 = wl_cells: whitelist for CrossWorldCellSkip / PlaceableSkip when it differs from col 16 (empty = col 16). Col 16, optional: comma list of arena cell ids (CrossWorldCellSkip whitelist)
        if (t.cells) for (const char* q = t.cells; *q && r->ncells < 32; ) { char* e; unsigned long v = strtoul(q, &e, 0); if (e == q) { ++q; continue; } r->cells[r->ncells++] = (uint32_t)v; q = e; }
        if (t.wcells) for (const char* q = t.wcells; *q && r->nwcells < 32; ) { char* e; unsigned long v = strtoul(q, &e, 0); if (e == q) { ++q; continue; } r->wcells[r->nwcells++] = (uint32_t)v; q = e; }
        r->wlOwn = r->nwcells > 0;  // the row names a whitelist itself: scan-added rows of the same world copy it (AddScanRow)
        if (!r->nwcells) { memcpy(r->wcells, r->cells, sizeof r->wcells); r->nwcells = r->ncells; }
        if (!strcmp(r->kind, "summon")) {
            AddSummonRow(r->mission, r->chr, r->id, r->name);
            continue;
        }
        if (r->mission && r->chr) ++g_nrows;
    }
    if (f) fclose(f);
    { char ini[MAX_PATH]; TrIniPath(ini); g_cfg_autoarena = GetPrivateProfileIntA("ArenaSwap", "AutoArena", 1, ini); }
    if (g_cfg_autoarena) {
        DWORD t0 = GetTickCount(); int added = 0, n = AsScan(g_game_dir[0] ? g_game_dir : g_dir, AsAddRow, &added);
        Log("ARENASCAN (#23451, [ArenaSwap] AutoArena 1): %d rows from the game data, %d not in the TSV added (%lu ms)", n, added, GetTickCount() - t0);
    }
    if (!g_nrows) { Log("arena table empty: Fight now keeps the native load"); return; }

    TrFilePath(path, "Nioh3Training_bgm.tsv");  // mission<TAB>0xHASH
    int nb = 0; if ((f = fopen(path, "r"))) {
        while (fgets(line, sizeof line, f)) {
            if (line[0] == '#' || line[0] == '\n') continue;
            char* t = strchr(line, '\t'); if (!t) continue; *t = 0;
            uint32_t m = (uint32_t)strtoul(line, 0, 0), h = (uint32_t)strtoul(t + 1, 0, 0);
            for (int i = 0; i < g_nrows; ++i) if (g_rows[i].mission == m && h) { g_rows[i].bgm = h; ++nb; }
        }
        fclose(f);
    }
    Log("arena table: %d bosses, %d with a boss BGM id; %d summon-only rows (%d roster)", g_nrows, nb, g_nsum, g_nroster);
}
// #23451: S<chr> rows (a further boss of a mission, or an open-field boss) share their mission id with the mission's own row (or are a region
// mission no add-on ever requests), so a mission lookup only sees R/D rows; an S row is reached by its character through Nioh3Training_FightNowChr,
// which pins it in g_pick for the Fight now that follows (FindRow then returns it for its mission until the next external Fight now).
static ArenaRow* g_pick;
static int FightNowEntry(uint32_t mission);
static ArenaRow* FindRow(uint32_t mission) {
    if (g_pick && g_pick->mission == mission) return g_pick;
    for (int i = 0; i < g_nrows; ++i) if (g_rows[i].mission == mission && g_rows[i].id[0] != 'S') return &g_rows[i];
    return 0;
}
static ArenaRow* FindRowChr(uint32_t chr) {  // the boss's own mission row first, else its S<chr> row
    ArenaRow* s = 0;
    for (int i = 0; chr && i < g_nrows; ++i) if (g_rows[i].chr == chr) { if (g_rows[i].id[0] != 'S') return &g_rows[i]; if (!s) s = &g_rows[i]; }
    return s;
}
// user #22984: summon token of a catalogue mission: the arena row's id, else a summon-only row's id (the menu built 'R%X', which missed
// zero-padded ids like R04DF and every D-route row). 0 = this mission cannot be summoned.
static const char* SummonTok(uint32_t mission) {
    ArenaRow* r = mission ? FindRow(mission) : 0; if (r) return r->id;
    for (int i = 0; mission && i < g_nsum; ++i) if (g_sum[i].mission == mission) return g_sum[i].id;
    return 0;
}
// CurWorld and GameState live in common/game_readers.h (gap 2).

// ---- bridge 4942: no-load training session. 'train <R-id|charId> [dist]' summons the boss next to the player in whatever map is loaded (any world: only the
// boss's character resources are loaded, no mission/stage load), keeps the player alive (native Character::SetNoDeath replica on the player's wrapper), and resets the round
// without a load: player beaten (HP at the floor) or 'retry' -> despawn the boss, Player::RecoverFull replica, summon the same boss again (resources stay loaded = instant).
// Boss killed -> victory end state; RespawnOnWinMs > 0 respawns it after that many ms. 'trainstop' ends the session (NoDeath off, boss removed).
// user #14147 (died in a Practice arena with [Summon] PlayerNoDeath 0 in the installed ini: HP 0 = the game's own death -> shrine load, the session
// retry came too late). [Summon] SessionNoDeath 1 (default) = every Training / Boss Match session (g_tr: Practice, Fight now arena, 'train')
// keeps player NoDeath on whatever PlayerNoDeath says, and TrainTick re-applies it when it is off or the player character changed (load);
// a defeat is then always the in-place round reset. 0 = PlayerNoDeath alone decides (old behaviour). Menu summons stay on SummonNoDeath.
static int g_cfg_session_nodeath = 1; static uint64_t g_nd_char; static DWORD g_nd_try;
// user #14150 'Player can't die' ([Summon] PlayerCantDie, default 1, menu toggle Nioh3Training_SetPlayerCantDie): 1 = in a session the player's HP at
// the floor is healed in place (fight goes on); 0 = HP at the floor counts as a death: instant in-arena respawn (the existing round reset: full HP,
// round-1 spot, boss respawned, stance / repeat / aggro kept). Either way native NoDeath stays on (SessionNoDeath), so the game's own death
// flow (game over -> shrine load) never runs inside Training / Boss Match.
static int g_cfg_beat_notice = 0;  // user 2026-12-22 (Rodrigo "appears and disappears"): [Summon] BeatenNotice 1 = say on screen that the round was lost and resets (default 0: new feature)
static int g_cfg_cantdie = 1; static DWORD g_cd_t; static int g_cfg_beat_ms = 0, g_ph_wfail; static volatile LONG g_ph_logs;  // #14267: [Summon] BeatenRespawnMs (0..5000, was a fixed 2000)
static int g_cfg_tr_dist = 300, g_cfg_tr_win = 0, g_cfg_tr_nodeath = 1, g_cfg_fn_summon = 1, g_cfg_fn_arena = 1, g_cfg_body_fade = 1, g_cfg_body_delay = 25000;
// #6774: native kill = the boss death animation plays out in full. The kill-time fade (DeathBlowRequired=0) was f30 (0.5 s) and hid the death animation:
// KillFadeFrames (default 120 = 2 s at 60 fps) still starts at the kill but lets the collapse be seen while the body fades. Delete waits for the fade end.
static int g_cfg_kill_fade_frames = 120;
// user #8827 (play 16:09, KiBreakNoFinisher kill): 'the boss disappeared mid cutscene' - KillFadeNow started the 2 s fade at the kill itself, so the body was
// gone while its death animation was still playing. Every kill path (NOFIN HP-0 window, CutsceneOnKill, BossLoot, DeathBlowRequired=0, HP-0 fallback) now waits
// KillFadeDelayMs (default 5000, capped by BodyFadeDelayMs; 0 = old 'at once') after the kill before the fade starts; delete 6 s after the fade as before.
static int g_cfg_kill_fade_delay = 5000;
// #9543 (user play on 72cfe63c): after the HP-0 window kill the body faded 5 s later (window, then KillFadeDelayMs 5000 stacked on top) - too slow vs the
// mission / the earlier kifade build. A kill issued by the KiBreakNoFinisher HP-0 window path uses [Summon] KiBreakHp0FadeDelayMs (default 1000) instead.
static int g_cfg_nofin_fade = 1000; static volatile uint64_t g_nf_killact; static volatile DWORD g_nf_killt;
static DWORD FadeDeleteMs(void) { DWORD f = (DWORD)(g_cfg_kill_fade_frames > 30 ? g_cfg_kill_fade_frames : 30) * 1000 / 60 + 1000; return f > 6000 ? f : 6000; }
static void KillFadeNow(uint64_t a) {
    // #6746: DeathBlowRequired=0 -> start the body fade at the kill too (not BodyFadeDelayMs after the 4.5 s "HP 0 stable" win detection). Same fade + 6 s delete as below.
    // #7234: every confirmed kill (CutsceneOnKill / finisher / BossLoot / HP-0 fallback too), so the boss always dies + fades like in the mission; the
    // KillFadeFrames (2 s) fade lets the death animation be seen. BodyFadeDelayMs is only the fallback for kills we never saw.
    if (a && g_cfg_body_fade && g_tr.active && !g_tr.tFade && !g_tr.bodyGone && g_nsp > 0 && g_sp_actor[g_nsp - 1] == a) {
        int hp0 = a == g_nf_killact && GetTickCount() - g_nf_killt < 15000;
        int d = hp0 ? g_cfg_nofin_fade : g_cfg_kill_fade_delay; if (d > g_cfg_body_delay) d = g_cfg_body_delay; if (d < 0) d = 0;
        if (d > 0) { if (!g_tr.tFadeAt) { g_tr.tFadeAt = GetTickCount() + (DWORD)d; if (!g_tr.tFadeAt) g_tr.tFadeAt = 1; g_tr.fadeAct = a;
                Log("TRAIN round %d: kill confirmed, body fade in %d ms (death animation plays first; %s, DeathBlowRequired %d CutsceneOnKill %d KiBreakNoFinisher %d)", g_tr.round, d, hp0 ? "HP-0 window kill: KiBreakHp0FadeDelayMs" : "KillFadeDelayMs", g_cfg_deathblow, g_cfg_cutscene, g_cfg_nofin); }
            return; }
        Log("TRAIN round %d: fading out the dead boss body at once (kill confirmed, DeathBlowRequired %d CutsceneOnKill %d)", g_tr.round, g_cfg_deathblow, g_cfg_cutscene);
        if (FadeOutActor(g_nsp - 1, (float)(g_cfg_kill_fade_frames > 0 ? g_cfg_kill_fade_frames : 30))) g_tr.tFade = GetTickCount();
    }
}
// GH #108 / #44: the menu's 'Despawn all bosses' on a boss that died ~2 s earlier crashed the game ~70 ms after the native delete 2BF7E8
// (Nioh3.exe+0xFA65D, a condition check reading a cleared component of the dying actor). The Training round never deletes a dead boss at once: it
// fades the body and deletes it FadeDeleteMs later. Menu / command despawns of a dead (HP 0) boss now do the same; a live boss is still deleted at once.
// The entry is dropped if the actor left the table or its handle changed (load, reuse); the menu slot is freed immediately.
static struct { uint64_t a; uint32_t h0, h1; DWORD due; } g_dd[16];
static int DespawnDeadDefer(int idx) {
    uint64_t a = g_sp_actor[idx], hc = 1, hm = 0; int k;
    if (!ActorHp(a, &hc, &hm) || !hm || hc) return 0;  // alive or unreadable: delete at once as before
    for (k = 0; k < 16 && g_dd[k].a; ++k) {}
    if (k == 16) return 0;
    int faded = FadeOutActor(idx, 30.0f);
    g_dd[k].h0 = *(uint32_t*)a; g_dd[k].h1 = *(uint32_t*)(a + 4); g_dd[k].due = GetTickCount() + FadeDeleteMs(); g_dd[k].a = a;
    Log("DESPAWN #%d %p: boss is dead (HP 0/%llu), %s; native delete in %lu ms (GH #108)", idx, (void*)a, hm, faded ? "fading out" : "no fade", FadeDeleteMs());
    SlotForget(a); g_sp_actor[idx] = 0;
    return 1;
}
static void DeadDelTick(void) {
    const DWORD now = GetTickCount();
    for (int k = 0; k < 16; ++k) {
        if (!g_dd[k].a || (int)(now - g_dd[k].due) < 0) continue;
        if (GameState() && GameState()[2]) { g_dd[k].due = now + 1000; continue; }  // never delete during a load
        uint64_t a = g_dd[k].a; g_dd[k].a = 0;
        if (!ActorInTable(a) || *(uint32_t*)a != g_dd[k].h0 || *(uint32_t*)(a + 4) != g_dd[k].h1) { Log("DESPAWN deferred %p: already gone, nothing to delete", (void*)a); continue; }
        ActorDelete(a);
        Log("DESPAWN deferred %p: native delete 2BF7E8 called (dead boss, GH #108)", (void*)a);
    }
}
static void KillFadeDue(void) {  // TrainTick: start the delayed kill fade (same body only; a retry / new round clears tFadeAt)
    if (!g_tr.tFadeAt || (int)(GetTickCount() - g_tr.tFadeAt) < 0) return;
    g_tr.tFadeAt = 0;
    if (!g_cfg_body_fade || g_tr.tFade || g_tr.bodyGone || g_nsp <= 0 || g_sp_actor[g_nsp - 1] != g_tr.fadeAct) { Log("TRAIN round %d: delayed body fade dropped (body gone / replaced)", g_tr.round); return; }
    Log("TRAIN round %d: fading out the dead boss body (fade delay after the kill elapsed; KillFadeDelayMs %d, KiBreakHp0FadeDelayMs %d)", g_tr.round, g_cfg_kill_fade_delay, g_cfg_nofin_fade);
    if (FadeOutActor(g_nsp - 1, (float)(g_cfg_kill_fade_frames > 0 ? g_cfg_kill_fade_frames : 30))) g_tr.tFade = GetTickCount(); else { g_tr.bodyGone = 1; Despawn(g_nsp - 1); }
}
static uint64_t PlayerWrapper(void) {  // registry row whose live actor is the player
    uint64_t cm = CharMgr(), c0 = 0, me = PlayerChar(); if (!cm || !Rd64(cm, &c0) || !c0 || !me) return 0;
    uint64_t* reg = *(uint64_t**)(c0 + 0x48); uint64_t arr = reg[0], cnt = reg[1];
    for (uint64_t i = 0; i < cnt; ++i) { uint64_t w = *(uint64_t*)(arr + i * 16 + 8), live = 0; if (w && Rd64(w, &live) && live == me) return w; }
    return 0;
}
static int PlayerSetNoDeath(int on) {  // Character::SetNoDeath (VM 239711C): msg = 2386460(&out, &flag), 66BBF4(wrapper, &msg), release
    uint64_t w = PlayerWrapper(); if (!w) { Log("TRAIN NoDeath %d: no player wrapper in the registry", on); return 0; }
    uint8_t flag = on ? 1 : 0; uint64_t out[2] = {0, 0};
    ((uint64_t* (*)(uint64_t*, uint8_t*))GrFn(0x2386460))(out, &flag);
    uint64_t tmp[2] = {out[0], out[1]}; out[0] = out[1] = 0;
    ((void (*)(uint64_t, uint64_t*))GrFn(0x66BBF4))(w, tmp);
    uint64_t obj = tmp[1];
    if (obj && InterlockedDecrement((volatile LONG*)(obj + 8)) == 0) {
        void** vt = *(void***)obj; ((void (*)(uint64_t))vt[0])(obj);
        if (InterlockedDecrement((volatile LONG*)(obj + 0xC)) == 0) ((void (*)(uint64_t))vt[1])(obj);
    }
    g_tr.nodeath = g_tr_nodeath_now = on; g_nd_char = on ? PlayerChar() : 0; Log("TRAIN player NoDeath %d (wrapper %p)", on, (void*)w); return 1;
}
#include "player/death_mode.h"  // user 2026-12-25: [Summon] DeathInBossFight (0 = normal death, default; 1 = reset in the arena)
static int TrNoDeath(void) { return DmNoDeath(g_cfg_tr_nodeath, g_cfg_session_nodeath, g_cfg_death_reset, g_rf.session); }  // user #14147; 2026-12-25: only in reset mode (or Boss Rush)
#include "player/player_hp.h"  // user #14267: Infinite health decision (PhDecide)
// human 2026-12-18 Can't die everywhere (player_hp.h PhEffMode / PhCantDieKeyOk). Online state from the game's own check 85930
// (mov rax,[rip+x]; test rax,rax; jz; cmp dword [rax+34h],1; sete al; ret), same as extra_weapons_game.h EwOnline (1 or 2 = online).
static int g_cfg_cd_all = 1;  // [Practice] CantDieEverywhere
static volatile LONG g_cd_online;  // game thread (InfHpTick) -> damage hooks / key thread; 1 online, 0 offline, -1 unknown
// 1 online / co-op, 0 offline, -1 unknown: common/scene_read.h N3OnlineRead (shared with Nioh3Jumpscare); logs the check once.
static int CdOnlineRead(void) {
    static int logged;
    if (!logged) { logged = 1; Log("CANT DIE EVERYWHERE: online check 85930 %s", N3OnlineCheck() == 1 ? "found" : "bytes differ: treated as online, the key works only in a Training / Boss Match session"); }
    return N3OnlineRead();
}
static int PhSession(void);  // defined after g_bm / g_ar
static int PhMode(void) { return PhEffMode(g_cfg_cantdie, (int)g_cd_online, PhSession()); }  // the mode the damage hooks use

static int PhDamageEntryInstall(void); // #69771: common pre-death entry, defined after image bounds
static int PlayerHp(uint64_t* cur, uint64_t* max) {  // Character::GetHpRate (323BB4): [[actor+0x3A0]+0x58] / [+0x50]
    uint64_t me = PlayerChar(), h = 0; if (!me || !Rd64(me + 0x3A0, &h) || !h) return 0;
    if (!Rd64(h + 0x58, cur) || !Rd64(h + 0x50, max)) return 0;
    return *max && *max <= 100000000ull && *cur <= *max;  // human 2026-12-18: pointers read as HP (wrong layout) = no player HP, never act on them
}
static void PlayerRecoverFull(void) {  // Player::RecoverFull (VM 23AAB04)
    uint64_t p = ((uint64_t (*)(uint32_t))GrFn(0x20A914))(0);
    if (p) ((void (*)(uint64_t, uint64_t, uint64_t))GrFn(0x54AFBC))(CharMgr(), 0, 0);
    p = ((uint64_t (*)(uint32_t))GrFn(0x20A914))(0);
    if (p) ((void (*)(uint64_t))GrFn(0x204E038))(p);
    uint64_t c = 0, m = 0; PlayerHp(&c, &m);
    // user 2026-12-22: after a lost round RecoverFull left the player at half HP (2057 / 4113 every time since 12-21), so the next round started
    // half dead and the boss reset every few seconds. Top up with the same HP field write Infinite health uses (proven: '(refilled)').
    if (m && c < m) { uint64_t me = PlayerChar(), h = 0, back = 0;
        if (me && Rd64(me + 0x3A0, &h) && h) { __try { *(volatile uint64_t*)(h + 0x58) = m; back = *(volatile uint64_t*)(h + 0x58); } __except (EXCEPTION_EXECUTE_HANDLER) { back = 0; } }
        Log("TRAIN player RecoverFull: HP %llu / %llu -> top-up to full %s", c, m, back == m ? "ok" : "did not stick"); if (back == m) c = m; }
    Log("TRAIN player RecoverFull: HP %llu / %llu", c, m);
}
static int NativeFightRecoverPos(float p[4]);
static volatile LONG g_field_hold; // #89181: open-world teleport is holding the player on the target
// GH #158: native NoDeath on (PlayerNoDeath / SessionNoDeath) must stop a world kill too, not only Infinite health.
#define PH_NODEATH_PROTECT() (g_tr_nodeath_now != 0)
static void TrSafeStart(const char* why);
#define PH_SAFE_START() TrSafeStart("hazard rescue")
#define PH_RECOVER_MODE() PhMode()
#include "player/player_recovery_game.h"
// GH #158: a grounded trail sample counts only while alive, loaded, not held and not in a native hazard.
static int RpSampleOk(void) { uint64_t c = 0, m = 0; const uint8_t* gs = GameState(); uint64_t a = PlayerChar();
    return a && gs && !gs[2] && !g_field_hold && !PlayerNativeHazard(a) && PlayerHp(&c, &m) && c && m; }
// GH #158: a round-1 pose no grounded sample ever matched (a void: report 158 76403 3557 55897 in world 0x96) is replaced
// by the newest place the player stood in this world, so a retry cannot warp him back into the fall. Yaw stays.
static void TrSafeStart(const char* why) {
    if (!g_tr.hasStart) return;
    float o[4]; if (RpPick(g_tr.pp, CurWorld(), o) != 2) return;
    Log("TRAIN %s: round-1 pose %.0f %.0f %.0f has no floor proof (never stood near it); using last grounded pose %.0f %.0f %.0f", why, g_tr.pp[0], g_tr.pp[1], g_tr.pp[2], o[0], o[1], o[2]);
    g_tr.pp[0] = o[0]; g_tr.pp[1] = o[1]; g_tr.pp[2] = o[2];
}
