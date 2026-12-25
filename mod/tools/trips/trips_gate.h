// trips_gate.h - the Return object (trips_abi.h version 14, gate_*): what the player walks up to when a fight in an arena is over. MOVED from
// Training (training_gate.h, gate_zone.h, gate_ground_calc.h; the game's own boxes: trips_gate_box.h, from training_dialogs.h).
// This tool owns the object, where it stands, the button at it and the hiding of the game's buttons. The mod that holds it owns the page.
// The object is the game's own mission clear gadget: a placement record of type 0x353 (851), 0x6C bytes, type at +8. It stands
// until a load takes it away, or an enemy is there (trips_gate_foe.h).
#pragma once
#include "trips_gate_calc.h"
#include "trips_gate_zone.h"
#include "trips_gate_ground.h"
#include "../../common/input_link.h"
#include "../../common/placed_object.h"

static N3TripGateCfg g_tgc = N3_TRIP_GATE_CFG;  // [Return] ReturnGate*; Training writes its own ini's values here while it is attached
static void TgIni(const char* ini) {  // no Training: the same names in the tool's own ini
#define TG_KEY(f, key) g_tgc.f = (int)GetPrivateProfileIntA("Return", key, g_tgc.f, ini)
    TG_KEY(on, "ReturnGate"); TG_KEY(fake, "ReturnGateFakeRecord"); TG_KEY(dist, "ReturnGateDistance"); TG_KEY(touch, "ReturnGateTouchMs");
    TG_KEY(radius, "ReturnGateRadius"); TG_KEY(ground, "ReturnGateGround"); TG_KEY(always, "ReturnGateAlways"); TG_KEY(open_a, "ReturnGateOpenOnA");
    TG_KEY(zone, "ReturnGateZone"); TG_KEY(open_btn, "ReturnGateOpenButtons"); TG_KEY(mask_r, "ReturnGateMaskRadius");
    TG_KEY(mask_btn, "ReturnGateMaskButtons"); TG_KEY(mask_hold, "ReturnGateMaskHoldMs"); TG_KEY(block, "ReturnGateBlockNativePrompt");
    TG_KEY(dialog, "ReturnGateBlockDialog"); TG_KEY(script, "ReturnGateHookScriptBox");
#undef TG_KEY
    { char d[sizeof g_tgc.ids]; snprintf(d, sizeof d, "%s", g_tgc.ids); GetPrivateProfileStringA("Return", "ReturnGateIds", d, g_tgc.ids, sizeof g_tgc.ids, ini); }
    if (g_tgc.mask_hold < 0) g_tgc.mask_hold = 0;
}

static SRWLOCK g_tg_lock = SRWLOCK_INIT;
static TgHolders g_tg_holders;
static struct {  // one holder's object, from its first tick until nobody holds it any more. Game thread writes
    int session, up, tried, left, masked;
    uint32_t id; float pos[4], at[4];
    DWORD tTry, tIn;
    GzState gz; GgLand land;
    char owner[24];
} g_tg;
static struct { int world; uint32_t id; float pos[4]; DWORD away; } g_tg_stand;  // the object placed last, while no load took it away. away: it has to go (since when)
static TgFoe g_tg_foe;
static volatile LONG g_tg_again;                                          // Fight again was asked for (trips_again.h)
static int g_tg_page;                                                     // the page that is open was opened at the object
static struct { int valid; float at[4], from[4]; } g_tg_arena;           // the last arena trip's spots (trips.c TrainAttachArena)
static void TgArenaSpot(const float* pp, const float* bp) {
    if (!pp) return;
    memcpy(g_tg_arena.at, pp, 3 * sizeof(float)); memcpy(g_tg_arena.from, bp ? bp : pp, 3 * sizeof(float)); g_tg_arena.valid = 1;
}
static volatile LONG g_tg_ended;                                          // when the last Boss Rush ended (GetTickCount); 0 = one is under way
static volatile DWORD g_tg_tUse, g_tg_native;                             // the page was asked for / a box of the game opened at the object
static struct { float p[3]; DWORD t; } g_tg_trail[40]; static int g_tg_trailN, g_tg_trailHead;

// What a hold's 3 s are counted on: the tool's own ticks, a long frame as 250 ms. While the game stands still (a hitch, a load) nobody's hold runs out.
static volatile DWORD g_tg_clock;
static void TgClockTick(DWORD now) { static DWORD last; const DWORD d = now - last; last = now; g_tg_clock += d > 250 ? 250 : d; }
static int TgRunning(void) { return g_rh.active || g_rh.want; }
static float TgDist(const float* pos) { float q[4]; return PlayerPos(q) ? TgFlat(q, pos) : -1.0f; }
static int TgNear(const float* pos) { const float d = TgDist(pos); return d >= 0.0f && d < TG_NEAR_U; }
static int TgHolderOf(uint32_t flag, N3GateReq* out) {
    AcquireSRWLockShared(&g_tg_lock);
    const int i = TgFirst(&g_tg_holders, g_tg_clock, flag);
    if (i >= 0) *out = g_tg_holders.h[i].r;
    ReleaseSRWLockShared(&g_tg_lock);
    return i >= 0;
}
static int TgObject(N3GateReq* q) { return g_tg.up && !g_rh.active && TgHolderOf(N3GATE_F_OBJECT, q); }  // the object stands and has an owner
static int TgMission(N3GateReq* q) {  // the end of the running mission is a mod's
    uint32_t mis = 0, mode = 0; uint8_t jr = 0;
    const uint8_t* st = GameState();
    if (!st || st[2] || g_rh.active || !TgHolderOf(N3GATE_F_MISSION, q)) return 0;
    return !q->mission || (MsRead(&mis, &jr, &mode) && mis == q->mission);
}
static int TgFightOn(const N3GateReq* q) { return (q->flags & N3GATE_F_FIGHT) != 0; }  // until the next tick takes it away
// The object still stands and nobody holds it (its mod was switched off, its session was ended): using it takes the player home. The game's own
// 'Proceed: Yes' is made for a mission's end; in the open world it closed the game (#9324). No stored way home = the game's box as always.
static int TgAbandoned(void) {
    N3GateReq q;
    return g_tg_stand.world && !g_tg_stand.away && g_tg_stand.world == CurWorld() && g_home.valid && !TgRunning() && !TgHolderOf(N3GATE_F_OBJECT, &q) &&
        !Session(N3TRIPS_SESSION_RUSH) && TgNear(g_tg_stand.pos);
}
// The next run is fought in the arena where the object still stands (in place: no load took it away): its boxes are dropped, no page
static int TgRushOld(void) { return g_tg_stand.world && Session(N3TRIPS_SESSION_RUSH) && g_tg_stand.world == CurWorld() && TgNear(g_tg_stand.pos); }

// An enemy is there and the game has not taken it out yet (a frame; always, where that is not known): it does nothing
static int TgAwayHere(void) { return g_tg_stand.world && g_tg_stand.away && g_tg_stand.world == CurWorld() && TgNear(g_tg_stand.pos); }

// ---- the page
static int TgMenuOpen(void) { int (*mo)(void) = N3Ef()->menu_open; return mo ? mo() : 0; }
static void TgMenuSay(DWORD now) {  // once: 10 s after the first tick there is still no menu
    static DWORD first; static int said;
    if (said) return;
    if (!first) first = now | 1u;
    if (N3Ef()->menu_open) said = 1;
    else if ((int32_t)(now - first) >= 10000) { said = 1; Log("MENU: no menustate service (the Menu & Overlay tool is missing or old): the Return object opens no page, our buttons there and in a Picture Scroll's loading screen are not hidden from the game"); }
}
static void TgMenuClose(const char* why) { int (*mc)(const char*) = N3Ef()->menu_close; if (mc) mc(why); }
static void TgMask(int mask, int ms) { int (*mb)(int, int) = N3Ef()->mask_buttons; if (mb) mb(mask, ms); }
static void TgTell(const char* owner, int on) { AcquireSRWLockExclusive(&g_tg_lock); TgUsedSet(&g_tg_holders, owner, on, g_tg_clock); ReleaseSRWLockExclusive(&g_tg_lock); }
// 2 = its page comes, 1 / 0 = no page: on the way home / nothing done
static int TgUse(const N3GateReq* q) {
    g_tg_tUse = GetTickCount(); g_tg_page = (q->flags & N3GATE_F_OBJECT) != 0;
    TgTell(q->owner, 1);  // before the menu opens: the mod's page asks at once
    if (q->flags & N3GATE_F_OWN_MENU) return 2;
    const N3MenuStateApi* ms = q->page[0] ? (const N3MenuStateApi*)N3ToolGet(N3_MENUSTATE_SVC, 7, 0) : 0;
    if (ms && N3_SVC_HAS(ms, N3MenuStateApi, open_page) && ms->open_page && ms->open_page(q->page)) return 2;
    TgTell(q->owner, 0); g_tg_page = 0;
    if (q->flags & N3GATE_F_MISSION) { g_tg_tUse = 0; return 0; }  // the game's own box is the way out, by every way in
    Log("GATE: no menu to show the page of %s, returning directly", q->owner);
    return TpReturnHome() > 0;
}
static int TgOpening(DWORD now) { return g_tg_tUse && now - g_tg_tUse < TG_REOPEN_MS; }

// ---- service (any thread)
static int TgResolved(void) { return Grva(0x7D39E8) && Grva(0x20F030); }
static int TgSvcHold(const N3GateReq* r) {
    if (!r || r->size < sizeof *r) return 0;
    const int object = (r->flags & N3GATE_F_OBJECT) != 0;
    if (object && (!g_tgc.on || !TgResolved())) return 0;
    AcquireSRWLockExclusive(&g_tg_lock); const int ok = TgHold(&g_tg_holders, r, g_tg_clock); ReleaseSRWLockExclusive(&g_tg_lock);
    return ok ? N3GATE_HELD | (object && g_tg.up ? N3GATE_UP : 0) : 0;
}
static void TgSvcDrop(const char* owner) { AcquireSRWLockExclusive(&g_tg_lock); TgDrop(&g_tg_holders, owner); ReleaseSRWLockExclusive(&g_tg_lock); }
static int TgSvcUsed(const char* owner) { AcquireSRWLockExclusive(&g_tg_lock); const int ok = TgUsedTake(&g_tg_holders, owner, g_tg_clock); ReleaseSRWLockExclusive(&g_tg_lock); return ok; }

// ---- the object
#include "trips_gate_foe.h"
#include "trips_gate_color.h"
static __attribute__((noinline)) int TgRecType(uint64_t rec) { __try { return rec ? *(int32_t*)(rec + 8) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
static uint64_t TgRecord(uint32_t id) {
    uint64_t set = ((uint64_t (*)(uint32_t))GrFn(0x7D4480))(id); if (!set) return 0;
    return ((uint64_t (*)(uint64_t, uint32_t))GrFn(0x7D41E0))(set, id);
}
// scan the default gadget placement set for any 0x353 record: set G: [[G]+0x488]+0x418 = header (count +4, records +8, 0x6C B each), id map G[3] {+4 empty key, +8..+10 (id, idx) pairs}
static __attribute__((noinline)) uint64_t TgScan(uint32_t* outId) {
    __try {
        uint64_t g = ((uint64_t (*)(uint32_t))GrFn(0x7D4480))(0x7FFFFFF1u); if (!g) return 0;
        uint64_t d0 = *(uint64_t*)g; if (!d0) return 0; uint64_t res = *(uint64_t*)(d0 + 0x488); if (!res || !*(uint32_t*)(res + 0x460)) return 0;
        uint64_t hdr = *(uint64_t*)(res + 0x418); if (!hdr) return 0; uint32_t cnt = *(uint32_t*)(hdr + 4); if (cnt > 100000) return 0;
        uint64_t map = *(uint64_t*)(g + 0x18); if (!map) return 0; uint64_t mb = *(uint64_t*)(map + 8), me = *(uint64_t*)(map + 0x10); int32_t empty = *(int32_t*)(map + 4);
        for (uint32_t i = 0; i < cnt; ++i) {
            uint64_t rec = hdr + 8 + (uint64_t)i * 0x6C; if (*(int32_t*)(rec + 8) != 0x353) continue;
            for (uint64_t e = mb; e < me; e += 8) if (*(int32_t*)e != empty && *(uint32_t*)(e + 4) == i) { *outId = *(uint32_t*)e; Log("GATE: default gadget set has clear gadget record #%u id %u", i, *outId); return rec; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("GATE: scan faulted"); }
    return 0;
}
// The floor at the object comes from where the player actually stood: no native raycast is known. 0.5 s samples, the last 20 s.
static void TgTrailTick(DWORD now) {
    static DWORD last; static float prev[4]; float p[4];
    if (now - last < 500) return;
    last = now;
    if (!g_home.valid) { g_tg_trailN = 0; return; }  // no trip = no object
    if (!PlayerPos(p)) return;
    if (g_tg_trailN && TgFlat(p, prev) > 2500.0f) g_tg_trailN = 0;  // warp / world change: the old trail is not connected
    memcpy(prev, p, sizeof prev);
    enum { N = sizeof g_tg_trail / sizeof g_tg_trail[0] };
    memcpy(g_tg_trail[g_tg_trailHead].p, p, 3 * sizeof(float)); g_tg_trail[g_tg_trailHead].t = now;
    g_tg_trailHead = (g_tg_trailHead + 1) % N; if (g_tg_trailN < N) ++g_tg_trailN;
}
static float TgGroundY(float x, float z, float y0, const float* pose, const char** src) {
    GgSample s[41]; int n = 0; const DWORD now = GetTickCount(); float pp[4];
    for (int i = 0; i < g_tg_trailN; ++i) s[n++] = (GgSample){g_tg_trail[i].p[0], g_tg_trail[i].p[1], g_tg_trail[i].p[2], now - g_tg_trail[i].t};
    if (PlayerPos(pp)) s[n++] = (GgSample){pp[0], pp[1], pp[2], 0};
    return GgFloor(s, n, x, z, y0, pose, src);
}
// where the holder wants it: 1 = at / from filled, 0 = nothing known (then where the player stands)
static int TgSpot(const N3GateReq* q, float at[4], float from[4]) {
    memset(at, 0, 4 * sizeof(float)); memset(from, 0, 4 * sizeof(float));
    if (q->flags & N3GATE_F_AT) { memcpy(at, q->at, 4 * sizeof(float)); memcpy(from, q->from, 4 * sizeof(float)); return 1; }
    if (!(q->flags & N3GATE_F_LAST_ARENA)) return 0;
    if (TH(GateSpot) && g_th.GateSpot(at, from)) return 1;
    if (!g_tg_arena.valid) return 0;
    memcpy(at, g_tg_arena.at, 4 * sizeof(float)); memcpy(from, g_tg_arena.from, 4 * sizeof(float));
    return 1;
}
static __attribute__((noinline)) int TgSpawn(const N3GateReq* q, const float* pose, const float* from, const char* why) {
    float pp[4] = {0}; if (!PlayerPos(pp)) return 0;
    float base[3] = {pp[0], pp[1], pp[2]}, dx = 1.0f, dz = 0.0f;
    if (pose) { memcpy(base, pose, sizeof base); const float vx = pose[0] - from[0], vz = pose[2] - from[2], l = sqrtf(vx * vx + vz * vz); if (l > 1.0f) { dx = vx / l; dz = vz / l; } }
    __attribute__((aligned(16))) float pos[4] = {base[0] + dx * g_tgc.dist, base[1], base[2] + dz * g_tgc.dist, 1.0f};
    if (g_tg_stand.world && g_tg_stand.world == CurWorld() && TgFlat(pos, g_tg_stand.pos) < 150.0f) {  // it stands there already
        g_tg_stand.away = 0;
        g_tg.up = 1; g_tg.id = g_tg_stand.id; memcpy(g_tg.pos, g_tg_stand.pos, sizeof g_tg.pos); g_tg.left = 0; g_tg.tIn = 0;
        Log("GATE (%s): the clear gadget id %u that stands at %.0f %.0f %.0f is %s's now", why, g_tg.id, g_tg.pos[0], g_tg.pos[1], g_tg.pos[2], q->owner);
        return 1;
    }
    if (g_tgc.ground) { const char* src = "?"; const float gy = TgGroundY(pos[0], pos[2], base[1], pose, &src);
        Log("GATE ground (#9543): y %.0f -> %.0f (%s; %d trail samples, player now y %.0f)", base[1], gy, src, g_tg_trailN, pp[1]); pos[1] = gy; }
    __attribute__((aligned(16))) float mat[16]; memcpy(mat, ((const float* (*)(void))GrFn(0x20F030))(), sizeof mat);
    uint32_t mis = 0, mode = 0; uint8_t jr = 0; MsRead(&mis, &jr, &mode);
    uint64_t rec = 0, busy = 0; uint32_t id = 0, busyId = 0; float real[4]; char ids[64]; snprintf(ids, sizeof ids, "%s", g_tgc.ids);
    const int records = Grva(0x7D4480) && Grva(0x7D41E0);
    char* ctx = 0;
    for (char* s = strtok_r(ids, ", ", &ctx); records && s && !rec; s = strtok_r(0, ", ", &ctx)) {
        const uint32_t c = (uint32_t)strtoul(s, 0, 0); uint64_t r = 0;
        __try { r = TgRecord(c); } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
        const int t = TgRecType(r); Log("GATE: candidate id %u -> record %p type 0x%X", c, (void*)r, t);
        if (t != 0x353) continue;
        if (PlacedAt(0x353, c, real) && TgFlat(real, pos) > TG_OTHER_ARENA_U) { if (!busy) { busy = r; busyId = c; } }  // stands in another arena: the next id
        else { rec = r; id = c; }
    }
    if (!rec) { rec = busy; id = busyId; }
    if (!rec && records) rec = TgScan(&id);
    static uint8_t fake[0x100];
    if (!rec && g_tgc.fake) {  // no clear gadget record loaded here: synthesize one (type 0x353, all else zero; ReturnGateFakeRecord = 0 turns it off)
        memset(fake, 0, sizeof fake); *(int32_t*)(fake + 8) = 0x353; id = 0x7FFF0353u; rec = (uint64_t)fake;
        Log("GATE: no clear gadget record in the loaded placement sets, using a synthesized 0x353 record (id 0x%X)", id);
    }
    if (!rec) { Log("GATE (%s): no clear gadget record, nothing spawned", why); return 0; }
    TbPlace(id, PlacedAt(0x353, id, real));
    __try { ((void (*)(uint64_t, uint32_t, uint32_t, float*, float*, uint8_t))GrFn(0x7D39E8))(rec, id, mis, pos, mat, 1); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("GATE (%s): GadgetCreateFromRecord 7D39E8 faulted %08lX", why, GetExceptionCode()); TbGone(); return 0; }
    // While the one of an earlier round still stands the game makes no second one and says nothing (placed_object.h): ours is where that one is (the user, 12-24)
    if (PlacedAt(0x353, id, real) && (TgFlat(real, pos) > 1.0f || fabsf(real[1] - pos[1]) > 1.0f)) {
        Log("GATE: it still stands from before at %.0f %.0f %.0f, %.0f u from the new place: used there", real[0], real[1], real[2], TgFlat(real, pos));
        memcpy(pos, real, 3 * sizeof(float));
    }
    g_tg.up = 1; g_tg.id = id; memcpy(g_tg.pos, pos, sizeof g_tg.pos); g_tg.left = 0; g_tg.tIn = 0;
    g_tg_stand.world = CurWorld(); g_tg_stand.away = 0; g_tg_stand.id = id; memcpy(g_tg_stand.pos, pos, sizeof g_tg_stand.pos);
    Log("GATE (%s): clear gadget id %u spawned for %s at %.0f %.0f %.0f (mission 0x%X, record %p): interact%s", why, id, q->owner, pos[0], pos[1], pos[2], mis, (void*)rec,
        q->flags & N3GATE_F_CLOSE ? "" : " (or stand on it)");
    return 1;
}

// ---- when it may appear
// A held object for the last arena trip waits until the fight's end was shown: Training's session says so (the defeat's fade, the clear's card).
// Without Training: a few seconds after the run ended, the tool's own boss is cleared away and the player still stands in that arena.
static int TgEndReady(DWORD now) {
    if (g_th_on) return TH(EndReady) ? g_th.EndReady() : 0;
    if (!g_tg_ended || now - (DWORD)g_tg_ended < TG_END_SHOW_MS || g_rf.ended || TpRunning()) return 0;
    const float d = g_tg_arena.valid ? TgDist(g_tg_arena.at) : -1.0f;
    return d >= 0.0f && d < 15000.0f;
}
static int TgLanded(DWORD now, const float* pose) { float pp[4]; return PlayerPos(pp) && GgLanded(&g_tg.land, now, GgOnPose(pp[0], pp[1], pp[2], pose)); }
static void TgSessionEnd(const char* why) {
    if (g_tg.masked) TgMask(0, 0);
    Log("GATE: %s lets go of the Return object (%s)%s", g_tg.owner, why, g_tg.up ? "; it stands here until a load or an enemy, and is a way home" : "");
    memset(&g_tg, 0, sizeof g_tg);
}

// ---- the button at it
static int TgButtons(void) {  // every answering pad's buttons OR'd, as the hand holds it (the menu's mask does not hide them from us)
    static SmPadPoll p; static int init; static uint32_t tick; if (!init) { init = 1; SmPadPollInit(&p); }
    if (g_tgc.pad_fast) N3PadTick(&p, ++tick); else N3PadRead(&p, N3IN_PAD_NOW);
    { const char* w = N3InputWhy(); if (w) Log("GATE: %s", w); }
    uint16_t b; uint8_t lt, rt; SmPadOr(&p, &b, &lt, &rt); return b;
}
static int TgNativeModal(DWORD now) { return g_tg_native && now - g_tg_native < 500; }  // a box of the game that was let through (trips_gate_box.h)
static void TgZoneTick(const N3GateReq* q, DWORD now) {
    float p[4]; const int posOk = PlayerPos(p); float d = -1.0f, dy = 0.0f;
    if (posOk) { d = TgFlat(p, g_tg.pos); dy = fabsf(p[1] - g_tg.pos[1]); }
    const int page = TgMenuOpen(), nat = TgNativeModal(now), force = (q->flags & N3GATE_F_PUT_BACK) != 0;
    if (g_tgc.zone) {  // ONE zone for every mode (trips_gate_zone.h)
        static int nativeLogged;
        const int inZ = posOk ? (d < (float)g_tgc.mask_r && dy < 400.0f) : g_tg.masked;  // position unreadable: keep the last state
        // After a Boss Rush the player is put down 220 u from the object and presses A to close the result card: only an A right at the object opens.
        const int at = !(q->flags & N3GATE_F_CLOSE) || (posOk && d < GZ_RUSH_OPEN_U);
        const int r = GzStep(&g_tg.gz, now, inZ || (force && !nat), at, page, nat, g_tgc.open_a && (TgButtons() & g_tgc.open_btn) != 0, g_tgc.mask_hold);
        const int m = (r & GZ_MASK) != 0;
        if (m) TgMask(g_tgc.mask_btn, 300);
        if (m != g_tg.masked) { g_tg.masked = m; if (!m) TgMask(0, 0);
            Log(m ? "GATE zone: player at the Return object (%.0f u, dy %.0f, page %d): face buttons hidden from the game, a press opens our page"
                  : "GATE zone: player left the Return object (%.0f u, dy %.0f, page %d): game buttons back", d, dy, page); }
        if (r & GZ_NATIVE) { TgMask(0, 0); g_tg.masked = 0;
            if (nativeLogged++ < 50) Log("GATE zone: a native modal is open: mask off, our page %s - the player answers the game's box", page ? "closed" : "not opened");
            if (page) TgMenuClose("native box at the Return object"); }
        if (r & GZ_OPEN) { g_tg.tIn = 0; g_tg.left = 0; const int u = TgUse(q); Log("GATE zone: press at the Return object (%.0f u) -> the page of %s (%d)", d, q->owner, u); }
        return;
    }
    // ReturnGateZone 0, the old way: hidden and opened near it
    static DWORD tNear, tOpen; static int aWas;
    const int inR = posOk && d < (float)g_tgc.mask_r && dy < 400.0f;
    if (g_tgc.mask_r > 0 && (inR || page || (!posOk && g_tg.masked))) tNear = now;
    const int m = g_tgc.mask_r > 0 && (inR || page || (!posOk && g_tg.masked) || (tNear && now - tNear < (DWORD)g_tgc.mask_hold) || force);
    if (m) TgMask(g_tgc.mask_btn, 300);
    if (m != g_tg.masked) { g_tg.masked = m; if (!m) TgMask(0, 0); Log("GATE: player %s the gate (%.0f u, dy %.0f, page %d)", m ? "near" : "away from", d, dy, page); }
    const int a = g_tgc.open_a && (TgButtons() & 0x1000) != 0;
    if (m && a && !aWas && (!tOpen || now - tOpen > TG_REOPEN_MS) && !page) { tOpen = now; g_tg.tIn = 0; g_tg.left = 0; const int r = TgUse(q); Log("GATE: pad A near the return gate -> the page of %s (%d)", q->owner, r); }
    aWas = a;
}
static void TgTouchTick(const N3GateReq* q, DWORD now) {  // standing on it ReturnGateTouchMs, after having left it once
    float p[4];
    if (g_tgc.touch <= 0 || (q->flags & N3GATE_F_CLOSE) || !PlayerPos(p)) return;
    if (TgFlat(p, g_tg.pos) >= (float)g_tgc.radius || fabsf(p[1] - g_tg.pos[1]) >= 250.0f) { g_tg.left = 1; g_tg.tIn = 0; return; }
    if (TgMenuOpen()) { g_tg.tIn = 0; return; }  // a menu is up: the stand timer restarts after it closes
    if (!g_tg.left || TgNativeModal(now)) return;
    if (!g_tg.tIn) g_tg.tIn = now;
    if (now - g_tg.tIn >= (DWORD)g_tgc.touch) { g_tg.tIn = 0; g_tg.left = 0; const int r = TgUse(q); Log("GATE: player stood on the return gate %d ms -> %d", g_tgc.touch, r); }
}

// ---- an enemy is there: the object goes, at once and with its page. 1 = nothing is in its way (for TG_CLEAR_MS at least)
static int TgFoeTick(const N3GateReq* q, DWORD now) {  // q: who holds it, 0 = nobody
    float at[4], from[4]; static int may; static const char* why;
    if (g_tg_page && !TgMenuOpen() && !TgOpening(now)) g_tg_page = 0;
    if (!q && !g_tg_stand.world) { InterlockedExchange(&g_tg_again, 0); return 0; }
    if (g_tg_stand.world) memcpy(at, g_tg_stand.pos, sizeof at);
    else if (!TgSpot(q, at, from) && !PlayerPos(at)) return 0;
    TgFoeIn in; in.live = TgFoes(at, &in.dying); in.fight = (q && (q->flags & N3GATE_F_FIGHT)) || Session(N3TRIPS_SESSION_RUSH); in.again = InterlockedExchange(&g_tg_again, 0) != 0;
    const int was = may; may = TgFoeStep(&g_tg_foe, &in, g_tg_clock);
    const char* w = in.live > 0 ? "an enemy is there" : in.fight ? "a fight runs, its boss is hidden or between two forms" : in.again ? "Fight again" : why;
    if (was && !may) Log("GATE: no Return object now: %s", w); else if (!was && may) Log("GATE: no enemy left near the Return object's place%s", in.live < 0 ? " that we know of (the list cannot be read)" : "");
    if (in.live > 0 && (was || why != w)) Log("GATE: enemies %d, the nearest: handle %08X, team %d, health %llu, %.0f u away", in.live, g_tg_foeSeen.handle, g_tg_foeSeen.team, (unsigned long long)g_tg_foeSeen.hp, g_tg_foeSeen.d);
    why = w;
    if (may || !g_tg_stand.world || g_tg_stand.world != CurWorld()) return may;
    if (!g_tg_stand.away) {
        g_tg_stand.away = TgStamp(now);
        if (g_tg.masked) TgMask(0, 0);
        if (g_tg_page) { TgTell(g_tg.owner, 0); if (TgMenuOpen()) TgMenuClose("the Return object is gone: an enemy is there"); g_tg_page = 0; }
        g_tg.up = g_tg.tried = g_tg.masked = g_tg.left = 0; g_tg.tTry = g_tg.tIn = 0; memset(&g_tg.gz, 0, sizeof g_tg.gz); g_tg_tUse = 0;
        Log("GATE: the Return object goes away (%s)", w);
    }
    const int there = TgGone(g_tg_stand.id);
    if (!there) { Log("GATE: the Return object is out of the world after %lu ms", now - g_tg_stand.away); g_tg_stand.world = 0; g_tg_stand.away = 0; TbGone(); }
    else { static DWORD said; if (said != g_tg_stand.away && now - g_tg_stand.away > 2000) { said = g_tg_stand.away; Log("GATE: the Return object is still drawn (%s): it does nothing", there < 0 ? "not on this game version" : "the game did not take it out"); } }
    return 0;
}

// ---- one press at it, no holding (trips_gate_press.h)
#include "trips_gate_press.h"
static TgPressState g_tg_pressState;
static void TgPressTick(DWORD now) {
    const uint8_t* st = GameState(); N3GateReq q; TgPressIn in; memset(&in, 0, sizeof in); memset(&q, 0, sizeof q);
    in.off = !g_tgc.block || !g_tgc.script;
    in.stands = g_tg_stand.world && g_tg_stand.world == CurWorld(); in.gone = in.stands && (g_tg_stand.away || Session(N3TRIPS_SESSION_RUSH));
    in.mission = !in.stands && TgMission(&q) && !(q.flags & N3GATE_F_KEEP_SCRIPT);
    in.held = in.stands && TgHolderOf(N3GATE_F_OBJECT, &q); in.fight = in.held && TgFightOn(&q); in.home = g_home.valid;
    in.busy = !st || st[2] || TgRunning() || g_xw.active || g_fd.pend; in.page = TgMenuOpen() || TgOpening(now) || TgNativeModal(now);
    TgPressSet(TgPressStep(&g_tg_pressState, &in, g_tg_press[3]), g_tg_stand.id, !in.stands);
}

// ---- game thread, every tick, with and without Training
static void TgTick(void) {
    const DWORD now = GetTickCount(); const uint8_t* st = GameState(); N3GateReq q;
    TgClockTick(now); TbTick();
    if (g_tg_stand.world && st && st[2]) { Log("GATE: Return object gone (load)"); TbGone(); g_tg_stand.world = 0; g_tg_stand.away = 0; g_tg_goneTold = 0; }
    TgTrailTick(now); TgPressTick(now); TgMenuSay(now);
    const int held = TgHolderOf(N3GATE_F_OBJECT, &q), may = st && !st[2] && PlayerChar() ? TgFoeTick(held ? &q : 0, now) : 0;
    if (!st || st[2]) memset(&g_tg_foe, 0, sizeof g_tg_foe);
    if (!held) { if (g_tg.session) TgSessionEnd("nobody holds it"); return; }
    float at[4], from[4]; const float* pose = TgSpot(&q, at, from) ? at : 0;
    if (!g_tg.session) { memset(&g_tg, 0, sizeof g_tg); g_tg.session = 1; if (pose) memcpy(g_tg.at, pose, sizeof g_tg.at); }
    if (strcmp(g_tg.owner, q.owner)) {
        if (g_tg.owner[0]) Log("GATE: %s has the Return object now (was %s)%s", q.owner, g_tg.owner, g_tg.up ? ", the one that stands" : "");
        snprintf(g_tg.owner, sizeof g_tg.owner, "%s", q.owner);
    }
    if (pose && TgFlat(pose, g_tg.at) > TG_OTHER_ARENA_U) {  // the next session is in another arena: the object stands in the last one
        Log("GATE: the Return object stayed in the last arena, this one gets its own");
        memset(&g_tg, 0, sizeof g_tg); g_tg.session = 1; memcpy(g_tg.at, pose, sizeof g_tg.at); snprintf(g_tg.owner, sizeof g_tg.owner, "%s", q.owner);
    }
    if (TgRunning() || g_xw.active || g_fd.pend) return;
    if (!st || st[2] || !PlayerChar() || StageState() != 5) return;
    const int most = q.flags & N3GATE_F_CLOSE ? 1 : 3;
    if (!g_tg.up && (q.flags & N3GATE_F_PLACE) && g_home.valid && g_tg.tried < most && (!g_tg.tTry || now - g_tg.tTry > 3000) &&
        (!(q.flags & N3GATE_F_LAST_ARENA) || TgEndReady(now)) && TgLanded(now, pose) && may) {
        g_tg.tTry = now; ++g_tg.tried;
        TgSpawn(&q, pose, from, q.flags & N3GATE_F_LAST_ARENA ? "the run is over" : g_tg.tried > 1 ? "retry" : "arena session");
    }
    if (!g_tg.up) return;
    TgZoneTick(&q, now);
    TgTouchTick(&q, now);
}
