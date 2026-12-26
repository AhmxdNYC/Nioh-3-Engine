// trips_place.h - the Arena Trip tool's place engine (Nioh3Trips.dll). MOVED verbatim from Training (batch C):
//   training_arena.h: g_ar, the cross-world hold settings, XArenaClear, OwnerActivateOne, ArenaNativeDuplicateOf, ArenaLoadEnd, ArenaTick,
//     StartArenaEx / StartArena; training_fightnow.h: FightNowFellPlace, FightNowArenaAt, FightNowPlace; training_boss_mode.h: StageLog,
//     Warp, g_ar_bgm; training_area_load.h: AreaObjPending.
// Training's own pieces the moved code calls (its spawn bookkeeping, fallback dedupe, Practice attach, RUSHTRACE, ...) resolve through
// trips_host.h: the host Training attached, or the tool's default when Training is off. Training reaches this file's objects through
// shared/abi/trips_host_abi.h N3TripsView (training/trips_access.h).
#pragma once
static N3TripArena g_ar;  // was Training's anonymous struct g_ar (same fields, shared/abi/trips_host_abi.h)
static uint32_t g_ar_bgm;
static int g_cfg_bossdist = 900, g_cfg_anchor = 1;  // [ArenaSwap] BossDistance / BossAnchor (were in training_arena.h)
static int g_cfg_ownwait = 0, g_cfg_ownact = 0;     // [ArenaSwap] OwnerWaitMs / OwnerActivate (were in training_boss_mode.h)

#include "../../common/player_put.h"   // N3PlayerPut: one copy (Trips, Combo Trials)
#include "../../common/stage_cells.h"  // N3AreaObjPending (gate G8), MainCellId, CellStarOf: one copy (Training, Boss Insert)
static __attribute__((noinline)) int AreaObjPending(int* blocking, int* pending) { return N3AreaObjPending(blocking, pending); }
#include "trips_ready.h"
static int g_tp_rush_place;  // a Boss Rush boss is being placed
static struct { int on; ArWait w; } g_ar_near;  // Boss Rush: boss and control wait in the dark for what is around the arena's start

static void StageLog(const char* tag) {
    uint64_t s = StageMgr(); if (!s) { Log("%s stage mgr null", tag); return; }
    uint64_t sub = s + 0x500; uint64_t n = *(uint64_t*)(sub + 0x60);
    char buf[700]; int k = 0;
    for (uint64_t i = 0; i < n && i < 48 && k < 600; ++i) {
        uint64_t e = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(sub + 0x40, i);
        if (e) k += snprintf(buf + k, sizeof buf - k, "%u%s ", *(uint32_t*)e >> 4, *(uint8_t*)(e + 0xE8) ? "*" : "");
    }
    buf[k] = 0;
    float* c = (float*)(s + 0x10B0);
    Log("%s world=0x%02X cell=%d state=%u loaded(%llu)=[%s] centre=%.0f %.0f %.0f req world=0x%02X start=%u", tag, *(uint8_t*)sub, *(int32_t*)(sub + 4),
        *(uint8_t*)(sub + 0x389), n, buf, c[0], c[1], c[2], *(uint8_t*)(B + Grva(0x45BC428)), *(uint32_t*)(B + Grva(0x45BC42C)));
}
static int Warp(float x, float y, float z, float yaw, int full) {
    uint64_t pl = N3PlayerNow();
    if (!pl) return 0;
    if (N3PlayerRides(pl) == 1) return -1;  // SetPos takes its attached/riding branch then
    N3PlayerPut(pl, x, y, z, yaw);
    RpNoteWarp(GetTickCount());  // GH #158 / #128938: no floor proof from the settle window after a warp
    if (!full) return 1;
    uint64_t cm = 0, c0 = 0, am = 0;  // every global read checked before the writes through it
    if (!GrRd64(Grva(0x45B9E40), &cm) || !cm || !Rd64(cm, &c0) || !c0 || !Rd64(c0 + 0x48, &am) || !am) { Log("WARP: character manager unreadable, stream centre not moved"); return 1; }
    memcpy((void*)(am + 0xD0), (void*)(pl + 0x110), 16);
    ((void (*)(void))GrFn(0xA429B4))();
    ((void (*)(uint64_t))GrFn(0x1C2A3CC))(pl + 0x110);
    uint64_t s = StageMgr(); if (!s) { Log("WARP: stage manager unreadable, stream centre not moved"); return 1; }
    memcpy((void*)(s + 0x10B0), (void*)(pl + 0x110), 16); *(uint8_t*)(s + 0x10C0) = 1;
    ((void (*)(uint64_t, uint64_t))GrFn(0x3A083C))(s + 0x500, s + 0x10B0);  // rdx = centre pointer, as the native SetPos tail (23AB6C1) and 39E58D pass it
    return 1;
}
// ---- every move of this tool: the put, then the camera
// The game's own way of putting the player somewhere (564655) builds a new camera behind him right after it (Camera::Reset). Without that the old one follows
// him at 50 units a frame at most (8B4598), and only jumps when something stands between it and him: 1000 m took it more than 20 s.
// Not reset: a camera that is near him already, one that belongs to an event scene (the reset throws every camera away), and during a load (the game does it
// then). While it is far away PcBusy says so, for PC_MS of game time at most: the covers and the boss wait that long. Warp alone stays as it is: Training
// calls it too, and resets the camera itself. Game thread. Test: tests/trips_move_test.c, trips_ahead_test.c.
enum { PC_NEAR = 3000, PC_MS = 3000, PC_AGAIN = 500, PC_STEP = 100 };  // 30 m; the wait; ms between two resets; the most one tick counts
static struct { int busy, n, res, scene; uint32_t ms, since, tLast; } g_pc;
static int PcBusy(void) { return g_pc.busy; }
static float PcFar(void) {  // from the player to the camera's eye; -1 = not readable, then nobody waits for it
    const uintptr_t g = Grva(0x4751490); uint64_t m = 0; float e[3], at[4];
    if (!g || !GrRd64(g, &m) || m < 0x10000 || !PlayerPos(at)) return -1.0f;
    __try { memcpy(e, (const void*)(m + 0x40), sizeof e); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1.0f; }
    if (e[0] == 0.0f && e[2] == 0.0f) return -1.0f;
    const float x = e[0] - at[0], y = e[1] - at[1], z = e[2] - at[2], d = sqrtf(x * x + y * y + z * z);
    return isfinite(d) ? d : -1.0f;
}
static void PcReset(void) {
    g_pc.since = 0;
    if (N3EventSceneCheck() == 1 && N3EventScene()) { g_pc.scene = 1; return; }
    ++g_pc.n; g_pc.res = N3CameraReset();
}
static void PcEnd(const char* what, float d) {
    g_pc.busy = 0;
    Log("CAMERA %s, %.1f m from the player, after %lu ms, reset %d times (the last: %s)%s", what, d < 0.0f ? -1.0f : d / 100.0f, (unsigned long)g_pc.ms, g_pc.n, !g_pc.n ? "none" : g_pc.res > 0 ? "done" : g_pc.res < 0 ? "other bytes" : "not there", g_pc.scene ? ", an event scene had it" : "");
}
static int PcWarp(float x, float y, float z, float yaw) {
    const int w = Warp(x, y, z, yaw, 1);
    if (w <= 0) return w;
    memset(&g_pc, 0, sizeof g_pc); g_pc.tLast = GetTickCount();
    const float d = PcFar();
    if (d >= 0.0f && d <= PC_NEAR) return w;
    PcReset();
    if (d < 0.0f) PcEnd("not readable", d); else g_pc.busy = 1;
    return w;
}
static void PcTick(void) {  // every tick, before the moves look
    if (!g_pc.busy) return;
    const uint32_t now = GetTickCount(), dt = now - g_pc.tLast; const uint8_t* gs = GameState(); g_pc.tLast = now;
    if (!gs || gs[2] || !PlayerChar()) { PcEnd("left to the game (a load)", -1.0f); return; }
    if (gs[3] || gs[4]) return;  // paused
    const uint32_t s = dt > PC_STEP ? PC_STEP : dt; g_pc.ms += s; g_pc.since += s;
    const float d = PcFar();
    if (d < 0.0f) PcEnd("not readable", d);
    else if (d <= PC_NEAR) PcEnd("with him", d);
    else if (g_pc.ms >= PC_MS) PcEnd("STILL FAR AWAY, time is over", d);
    else if (g_pc.since >= PC_AGAIN) PcReset();
}
// cross-world swaps spawned the boss and released the player while the arena cells were still streaming and the game's own load cover
// (GAMESTATE[2]) was up: ~11 s live fight on a black scene (Shingen, Ally). [Fade] AreaWaitCrossMs (default 15000, 0 = off): for CROSS-world arenas only, hold the
// player at the arena and the boss unspawned until no cell is blocking and GAMESTATE[2] is 0, at most this long after 'ready'; the fade-in then waits for the
// same condition within the same window. Same-world swaps are unchanged ([Fade] AreaWaitMs).
static int g_cfg_fade_areawait_x = 15000, g_cfg_coverrel = -1;  // [ArenaSwap] CoverReleaseMs (default -1 = off): cross-world arena only, N ms after 'ready' clear GAMESTATE[2] (the game's load/control cover) by hand
// #9182 (notes/black-source-9182.md): the black after a cross-world Fight now is the game's own loading-screen widget, closed only when the mission
// sequencer reaches state 0xB (223BE08 -> UiLoadingScreenEnd 3B1B6C, void(void)). [ArenaSwap] LoadingScreenEndMs (default -1 = off): cross-world arena
// only, N ms after 'ready' call UiLoadingScreenEnd once per swap on the game thread (GAMESTATE[2] is left alone; CoverReleaseMs is independent).
static int g_cfg_lsend = -1;
// pc 2026-10-16 (fnowvis3): on pc the arena 'ready' waited 9.3 s for sequencer state 5 (1912 open-world placeable loads); with
// CrossWorldAreaObjSkipMs > 0 the game lifts its load cover while placeables still stream, so the hold/fade only wait for GAMESTATE[2] = 0.
// (Shingen arena cells 193960/439542/633740 are only requested at stage state 4->5, the old world is waited on in sequencer state 4):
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
static void ArenaTick(void) {
    int duplicate = 0, holding = 0;
    if (g_ar.active || SessionArena()) duplicate = FallbackDedupe();  // host: Training's arena session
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
            if (PcBusy() && !g_ar.spawned) { holding = 1; goto owner_wait; }  // the camera is not with him yet
            if (g_ar_near.on && !g_ar.spawned) {
                if (g_ar_near.on == 1) { g_ar_near.on = 2; ArStart(&g_ar_near.w, now); }
                ArNow n; const int r = ArTick(&g_ar_near.w, now, g_ar.p, &n);
                if (!r) { holding = 1; goto owner_wait; }
                g_ar_near.on = 0;
                ArLook("for the Boss run", g_ar.p);
                Log("ARENA READY for the Boss run: on the way %lu ms, %lu ms of them for the surroundings (%s); still missing: %d pieces nearby, %d in all, %d cells not set up", dt, now - g_ar_near.w.t0, ArWord(r), n.near_, n.all, n.unset);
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
                if (owner <= 1) { Log("ARENA WARNING no live registered actor to own the boss: owner = player (%s)", g_cfg_teamfix ? "TeamFix 1: boss created on the enemy team" : "TeamFix 0: the boss will be passive"); OwnerMissing(owner); }
                ArenaSpawn(b, owner, now, dt);
            }
            owner_wait:
            if (RushArenaRelease(g_ar.noBoss, duplicate, holding, g_ar.spawned, now - g_ar.tSpawn)) {
                g_ar.released = 1;
                if (g_ar.noBoss) Log("ARENA +%lu ms CONTROL: player released at %.0f %.0f %.0f, no boss (Boss Rush arena travel)", dt, pos[0], pos[1], pos[2]);
                else Log("ARENA +%lu ms CONTROL: player released at %.0f %.0f %.0f (command -> control %.2f s)", dt, pos[0], pos[1], pos[2], dt / 1000.0);
                RushTrace(RT_RELEASED, "control released, player %.0f %.0f %.0f%s", pos[0], pos[1], pos[2], g_ar.noBoss ? " (no boss)" : "");
            }
        } else if (dt > 30000) { Log("ARENA +%lu ms timeout: state %d res %d - releasing", dt, st, res); g_ar.released = 1; }
    }
    if (now - g_ar.lastLog >= 500) { g_ar.lastLog = now; Log("ARENA +%lu ms player %.0f %.0f %.0f state %d", dt, pos[0], pos[1], pos[2], st); }
    if (g_ar.released && dt > 15000 + (g_ar.tReady ? g_ar.tReady - g_ar.t0 : 0)) { Log("ARENA monitor end"); g_ar.active = 0; }
}
// The arena's building block: warp the player to the arena pose and hold until the stage is in, then spawn the boss (ArenaTick).
// noBoss (Boss Rush arena travel): the same warp / hold / settle, no boss and no boss resources; the arena's own native placement
// (placement / chr) is deleted if the trigger makes it, and control waits until it is gone.
static int StartArenaEx(uint32_t chr, const float* p, const float* b, float byaw, uint32_t placement, int noBoss) {
    DespawnAll("new swap");  // host: BgmStop + one swapped-in boss at a time
    memset(&g_ar, 0, sizeof g_ar); g_ar.noBoss = noBoss; g_ar_near.on = noBoss || g_tp_rush_place;
    g_ar.placement = g_arena_placement = placement; g_ar.world = CurWorld();
    g_ar.chr = chr; memcpy(g_ar.p, p, 3 * sizeof(float)); g_ar.yaw = p[3]; memcpy(g_ar.b, b, 3 * sizeof(float)); g_ar.byaw = byaw;
    g_ar.t0 = GetTickCount(); g_ar.lastState = -9; g_ar.lastCell = -9; g_ar.cross = g_xw_busy;
    StageLog("ARENA before");
    uint64_t e = noBoss ? 0 : ResEntry(chr);
    if (!noBoss && (!e || !*(uint8_t*)(e + 0x2c8))) { ResRequest(chr); PoolAdd(chr); }
    int r = PcWarp(g_ar.p[0], g_ar.p[1], g_ar.p[2], g_ar.yaw);
    Log("ARENA start chr %u player -> %.0f %.0f %.0f yaw %.1f boss -> %.0f %.0f %.0f: warp %d (+%lu ms), resources %s", chr, g_ar.p[0], g_ar.p[1], g_ar.p[2], g_ar.yaw, g_ar.b[0], g_ar.b[1], g_ar.b[2], r, GetTickCount() - g_ar.t0,
        noBoss ? "none (no boss)" : e && *(uint8_t*)(e + 0x2c8) ? "preloaded" : "loading");
    { const float dx = g_ar.b[0] - g_ar.p[0], dy = g_ar.b[1] - g_ar.p[1], dz = g_ar.b[2] - g_ar.p[2];
      RushTrace(RT_PLACED, "%s: player pose %.0f %.0f %.0f yaw %.1f, boss pose %.0f %.0f %.0f (%.1f m apart), world 0x%02X, cross-world %d, warp %d", noBoss ? "arena only (no boss)" : "arena + boss",
                g_ar.p[0], g_ar.p[1], g_ar.p[2], g_ar.yaw, g_ar.b[0], g_ar.b[1], g_ar.b[2], sqrtf(dx * dx + dy * dy + dz * dz) / 100.0f, g_ar.world, g_ar.cross, r); }
    g_ar.active = r == 1;
    return r == 1;
}
static int StartArena(uint32_t chr, const float* p, const float* b, float byaw, uint32_t placement) { return StartArenaEx(chr, p, b, byaw, placement, 0); }

// ---- the in-place swap's placement (training_fightnow.h)
static inline __attribute__((always_inline)) int FightNowFellPlace(ArenaRow* r, float* b, const float* safe) {
    // #71861: this row has a warp target with no floor. Fight from the last spot the player stood on; keep the boss on its own floor only if it is within reach of that spot.
    float pp[4]; memcpy(pp, safe, sizeof pp);
    float sx = b[0] - pp[0], sz = b[2] - pp[2], sd = sqrtf(sx * sx + sz * sz);
    if (sd > 0.0f) pp[3] = atan2f(sx, sz) * 57.2957795f;
    int reach = g_cfg_bossdist > 0 && sd <= g_cfg_bossdist * 3.0f && fabsf(b[1] - pp[1]) < 300.0f;
    if (!reach && g_cfg_bossdist > 0) {
        float yr = pp[3] / 57.2957795f;
        b[0] = pp[0] + sinf(yr) * g_cfg_bossdist; b[1] = pp[1] + 20.0f; b[2] = pp[2] + cosf(yr) * g_cfg_bossdist;
    }
    Log("FIGHTNOW %s: floor-safe placement after a fall: player %.0f %.0f %.0f, boss %.0f %.0f %.0f (%s)", r->id, pp[0], pp[1], pp[2], b[0], b[1], b[2], reach ? "boss's own spot" : "boss brought to the player");
    g_ar_bgm = r->bgm;
    int ok = StartArena(r->chr, pp, b, pp[3] + 180.0f, r->placement);
    if (ok && g_cfg_fn_arena) TrainAttachArena(r, pp, b, pp[3] + 180.0f);
    return ok;
}
static inline __attribute__((always_inline)) int FightNowArenaAt(ArenaRow* r, const float* pp, const float* b) {
    g_ar_bgm = r->bgm;
    int ok = StartArena(r->chr, pp, b, pp[3] + 180.0f, r->placement);
    if (ok && g_cfg_fn_arena) TrainAttachArena(r, pp, b, pp[3] + 180.0f);
    return ok;
}
static int FightNowPlace(ArenaRow* r);
// The in-place arena swap's placement: the player at the row's start pose, the boss at its spot (pulled in to BossDistance), then the
// arena session. Fight now's same-world swap and Boss Rush's fight in the run's arena (RushSwapImpl) both place through here.
static int FightNowPlace(ArenaRow* r) {
    float b[3] = {r->b[0], r->b[1], r->b[2]};
    float dx = b[0] - r->p[0], dz = b[2] - r->p[2], d = sqrtf(dx * dx + dz * dz);
    { float safe[4]; if (FellPose(safe)) return FightNowFellPlace(r, b, safe); }  // host: a native fallback that fell
    if (!g_tp_rush_place) RefillNow("Fight now in place");  // a mission load gives it back itself; a run between its bosses does not (trips_rush.h)
    if (g_cfg_anchor && g_cfg_bossdist > 0 && d > g_cfg_bossdist && !strcmp(r->kind, "start")) {
        // a 'start' row's boss is far from the mission start point, usually on another level. Pulling the boss in along the line puts it on the wrong floor or off a ledge (Okita fell 4 m below the player, Nuribotoke stood still: passive).
        // Keep the boss on its own catalogue floor and put the player BossDistance away from it, towards the start point, facing it (verified Ally: Okita and Nuribotoke attack within 10 s).
        float k = g_cfg_bossdist / d, pp[4]; pp[0] = b[0] - dx * k; pp[1] = b[1] + 50.0f; pp[2] = b[2] - dz * k;
        pp[3] = atan2f(dx, dz) * 57.2957795f;
        Log("FIGHTNOW %s: boss anchored at its own position %.0f %.0f %.0f, player placed %d units away at %.0f %.0f %.0f yaw %.1f", r->id, b[0], b[1], b[2], g_cfg_bossdist, pp[0], pp[1], pp[2], pp[3]);
        return FightNowArenaAt(r, pp, b);
    }
    if (g_cfg_bossdist > 0 && d > g_cfg_bossdist) {  // an idle boss only notices the player within ~10 m: pull it in along the same line
        float k = g_cfg_bossdist / d;
        b[0] = r->p[0] + dx * k; b[1] = r->p[1] + (b[1] - r->p[1]) * k; b[2] = r->p[2] + dz * k;
    }
    g_ar_bgm = r->bgm;
    int ok = StartArena(r->chr, r->p, b, r->p[3] + 180.0f, r->placement);
    if (ok && g_cfg_fn_arena) TrainAttachArena(r, r->p, b, r->p[3] + 180.0f);
    return ok;
}
