// trips_scroll_game.h - starting a Picture Scroll with the game's own request (service version 12). MOVED from Boss Rematch (rm_scroll.cpp,
// rm_calls.cpp): the scroll table, the seed that draws the picked record, the temporary scroll map, the request itself. Two users:
//   Boss Matches: scroll_prepare + scroll_request; it runs its own trip, waves, save guards and way home, as before.
//   Training: scroll_arena = the whole trip into the EMPTY arena: no waves (their one script call is skipped), no boss, the player on the arena's
//   spot. The save never records the trip: the game saves before it starts, its mission-clear call is skipped, and its save writers wait until the
//   player is out. What the character gains or loses inside (items, XP, Amrita) is the character's and is in the first save at home; the menu says so.
// Included after trips_native.h. Game thread, but for TpScrollArena / TpScrollArenaState (any thread: they queue and read).
#pragma once
#include "../../common/scene_read.h"
#include "../../common/resume_hold_calc.h"
#include "../../shared/session_ctx.h"
#include "trips_scroll_map.h"

static uint32_t SgChOff(uint32_t v202) { return v202 + (TrIsDlc2() ? 0x20u : 0u); }
static int SgInScroll(uint8_t* keyByte) {  // 1 / 0, -1 = not readable
    uint64_t cm = CharMgr(), ch = 0; uint8_t e = 0;
    if (!cm || !Rd64(cm, &ch) || !ch || !SgCopy(&e, (const void*)(uintptr_t)(ch + SgChOff(0x2C18)), 1)) return -1;
    if (keyByte && !SgCopy(keyByte, (const void*)(uintptr_t)(ch + SgChOff(0x2BEF)), 1)) return -1;
    return e != 0;
}

// ---- the scroll table: records {start +0C, gadget +10, box +14, place +1C} and the map key byte -> record
typedef struct { uint64_t recs, map; uint32_t count; int n; uint8_t emptyKey; } SgTab;
static int SgTable(SgTab* t) {
    uint64_t d = 0, T = 0, M = 0, vb = 0, ve = 0;
    memset(t, 0, sizeof *t);
    if (!GrRd64(Grva(0x45B9E30), &d) || !d || !Rd64(d + (TrIsDlc2() ? 0xAD8u : 0xA88u), &T) || !T || !Rd64(T, &t->recs) || !t->recs || !Rd64(T + 0x20, &M) || !M) return 0;
    if (!SgCopy(&t->count, (const void*)(uintptr_t)(t->recs + 4), 4) || !t->count || t->count > 255) return 0;
    if (!SgCopy(&t->emptyKey, (const void*)(uintptr_t)(M + 4), 1) || !Rd64(M + 8, &vb) || !Rd64(M + 0x10, &ve) || ve <= vb || (ve - vb) / 8 > TM_MAX) return 0;
    t->map = vb; t->n = (int)((ve - vb) / 8);
    return 1;
}
static int SgEntry(const SgTab* t, int i, uint8_t* key, uint32_t* rec) {
    uint8_t e[8];
    if (!SgCopy(e, (const void*)(uintptr_t)(t->map + (uint64_t)i * 8), 8) || e[0] == t->emptyKey) return 0;
    *key = e[0]; memcpy(rec, e + 4, 4);
    return 1;
}
static int SgKeyOf(const SgTab* t, uint32_t record) {  // the key byte of a record, -1 = none
    uint8_t k; uint32_t r;
    for (int i = 0; i < t->n; ++i) if (SgEntry(t, i, &k, &r) && r == record) return k;
    return -1;
}
static int TpScrollRecord(int keyByte, N3ScrollRecord* out) {  // 1 = filled
    SgTab t; uint8_t k; uint32_t r;
    if (!out || out->size < sizeof *out || !SgTable(&t)) return 0;
    for (int i = 0; i < t.n; ++i) {
        if (!SgEntry(&t, i, &k, &r) || k != (uint8_t)keyByte) continue;
        out->record = (int32_t)r; out->start = out->gadget = out->box = 0; memset(out->place, 0, sizeof out->place);
        if (r >= t.count) return 1;
        const uint64_t R = t.recs + 8 + (uint64_t)r * (TrIsDlc2() ? 0x2Cu : 0x34u) - (TrIsDlc2() ? 4u : 0u);
        return SgCopy(&out->start, (const void*)(uintptr_t)(R + 0x0C), 4) && SgCopy(&out->gadget, (const void*)(uintptr_t)(R + 0x10), 4) &&
               SgCopy(&out->box, (const void*)(uintptr_t)(R + 0x14), 4) && SgCopy(out->place, (const void*)(uintptr_t)(R + 0x1C), 16);
    }
    return 0;
}

// ---- the temporary map (only asked for with N3SCROLL_F_REDIRECT, a developer switch: a normal start writes nothing)
static TmPatch g_sg_map; static TmWatch g_sg_watch;
static int TpScrollRestore(const char* why) {  // 1 = the game's own map stands (also when it was never changed)
    SgTab t;
    if (!g_sg_map.active) return 1;
    if (g_sg_map.conflict || !SgTable(&t)) return 0;  // unreadable is not permission to forget ownership
    if (t.map != (uint64_t)(uintptr_t)g_sg_map.entries || t.n != g_sg_map.n) { g_sg_map.conflict = 1; return 0; }
    const int r = TmRestore(&g_sg_map, SgCopy, SgCopy);
    Log("SCROLL map put back (%s): %s", why ? why : "?", r == 0 ? "original bytes verified" : "NOT verified, no new scroll starts");
    return r == 0;
}
static int TpScrollMap(void) { return !g_sg_map.active ? N3SCROLL_MAP_OWN : g_sg_map.conflict ? N3SCROLL_MAP_CONFLICT : N3SCROLL_MAP_REDIRECTED; }

// ---- a seed for every key byte, one scan per kind and table (the game's own draw, no patch involved)
static int32_t g_sg_seedOf[256]; static int g_sg_seedFor = -1;
static __attribute__((noinline)) int SgDraw(uint32_t seed, uint8_t kind, uint8_t table) {  // kind and table = the key's bytes 7 and 6, as the game's request passes them
    const uint32_t tier = Grva(0x102BB60), draw = Grva(0x102B840); uint8_t head[40]; static int noted;
    const int args = tier && draw && SgCopy(head, (const void*)(B + draw), sizeof head) ? TmDrawArgs(head, sizeof head) : 0;
    if (!args) { if (!noted) { noted = 1; PSkip_Off("Trips", "Picture Scroll seed draw (not found, or its arguments are not known)", NULL); } return -2; }
    __try {
        const uint8_t tr = ((uint8_t (*)(uint64_t, uint32_t))(B + tier))(table, seed);
        return args == 4 ? ((uint8_t (*)(uint64_t, uint64_t, uint32_t, uint32_t))(B + draw))(kind, table, seed, tr) : ((uint8_t (*)(uint64_t, uint32_t, uint32_t))(B + draw))(0, seed, tr);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static void SgSeedScan(uint8_t kind, uint8_t table) {
    const int f = kind << 8 | table; int hits = 0, bad = 0; const DWORD t0 = GetTickCount();
    if (g_sg_seedFor == f) return;
    g_sg_seedFor = f; memset(g_sg_seedOf, 0xFF, sizeof g_sg_seedOf);
    for (uint32_t seed = 1; seed <= 20000 && GetTickCount() - t0 < 1500; ++seed) {
        const int b = SgDraw(seed, kind, table);
        if (b < 0) { ++bad; break; }
        if (g_sg_seedOf[b] < 0) { g_sg_seedOf[b] = (int32_t)seed; ++hits; }
    }
    Log("SCROLL seed scan (kind %u, table %u): %d different key bytes, %d failed, %lu ms", kind, table, hits, bad, GetTickCount() - t0);
}

// ---- the start, for both users
static int SgResolved(void) { return Grva(0x10DBED0) && Grva(0x102BB60) && Grva(0x102B840) && Grva(0x45B9E30) && Grva(0x45BC420) && Grva(0x47514D0); }
static int TpScrollPrepare(N3ScrollKey* k, char* why, int n) {
    SgTab t; char none[4];
    if (!why || n <= 0) { why = none; n = sizeof none; }
    if (!k || k->size < sizeof *k) { snprintf(why, (size_t)n, "bad request"); return 0; }
    k->start = 0;
    if (!TpScrollRestore("before a scroll request")) { snprintf(why, (size_t)n, "scroll-map recovery unresolved; no new entry admitted"); return 0; }
    if (!SgTable(&t)) { snprintf(why, (size_t)n, "Picture Scroll table not readable"); return 0; }
    if (k->record < 0) return 1;  // the game's own pick
    if ((uint32_t)k->record >= t.count) { snprintf(why, (size_t)n, "record index out of range"); return 0; }
    if (k->flags & N3SCROLL_F_REDIRECT) {
        const uint64_t R = t.recs + 8 + (uint64_t)k->record * (TrIsDlc2() ? 0x2Cu : 0x34u) - (TrIsDlc2() ? 4u : 0u);
        if (!SgCopy(&k->start, (const void*)(uintptr_t)(R + 0x0C), 4) || !k->start) { k->start = 0; snprintf(why, (size_t)n, "this scroll record has no start point"); return 0; }
        const int ok = TmRedirect(&g_sg_map, (uint8_t*)(uintptr_t)t.map, t.n, t.emptyKey, (uint32_t)k->record, t.count, SgCopy, SgCopy);
        memset(&g_sg_watch, 0, sizeof g_sg_watch); g_sg_watch.t0 = GetTickCount();
        if (!ok) { TpScrollRestore("the map could not be written"); snprintf(why, (size_t)n, "could not redirect the scroll map"); return 0; }
        Log("SCROLL map: %d entries -> record %d start %u until the scroll is over", t.n, k->record, k->start);
        return 1;
    }
    SgSeedScan(k->key[7], k->key[6]);
    const int key = SgKeyOf(&t, (uint32_t)k->record);
    if (key < 0 || g_sg_seedOf[key] < 0) { Log("SCROLL record %d key %d has no seed", k->record, key); snprintf(why, (size_t)n, "no key seed reaches this scroll record"); return 0; }
    memcpy(k->key, &g_sg_seedOf[key], 4);
    Log("SCROLL record %d: key %02X seed %d", k->record, key, g_sg_seedOf[key]);
    return 1;
}
// start 0 lets the game's request use the record it resolved. 0 = the call came back, 1 = it did not (or is not on this game version).
static __attribute__((noinline)) int TpScrollRequest(const N3ScrollKey* k) {
    __attribute__((aligned(16))) uint32_t p[8] = {0x101, 0x1000000, 0x10100, 0, 0, 0, 0, 0};  // movaps [params] (10DC0CD): 16-byte aligned
    __attribute__((aligned(16))) uint8_t key[16] = {0};
    if (!k || k->size < sizeof *k || !Grva(0x10DBED0)) return 1;
    memcpy(key, k->key, 12);
    __try { ((void (*)(uint64_t, const uint8_t*, uint32_t, const uint32_t*))GrFn(0x10DBED0))(k->ref, key, k->start, p); return 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
}

// ---- the empty arena
static SaState g_sa; static struct { uint32_t mission, record; float off[3]; char name[96]; } g_sar;
static volatile LONG g_sa_st;        // g_sa.st for other threads (the script thread's guards, the callers)
static volatile LONG g_sa_leave, g_sa_wave, g_sa_clear;
static int g_sa_back, g_sa_net;      // this trip's one return was asked for / the player went online in it
static int g_sg_uncover;             // the loading screen is still to be taken off, on the game's thread
static volatile LONG g_sa_mission;   // the trip's mission; 0 = none
static int RmAway(void); static int RnStands(void);  // trips_run_move.h, trips_run_game.h
// The game's world switch asks for the other map with mission 0, and that is what the game says from then on. In a run it is our own switch: the trip still runs
static int SgRunning(uint32_t* mission) {
    uint8_t j; uint32_t mode;
    if (!MsRead(mission, &j, &mode)) return 0;
    if (!*mission && g_sa_mission && RmAway() && RnStands()) *mission = (uint32_t)g_sa_mission;
    return 1;
}
static int SgLive(void) { uint32_t m = 0; return !g_sa_mission || !SgRunning(&m) ? SL_UNKNOWN : m == (uint32_t)g_sa_mission ? SL_TRIP : SL_OTHER; }
static int SgTripRuns(void) { uint32_t m = 0; return g_sa_mission && SgRunning(&m) && m == (uint32_t)g_sa_mission; }

// -- the script calls that are skipped: the wave request, then CG_CALLS (clear_guard.h); only while the trip's own mission runs (hooks as the gear guards': trips_guard.h, chained with any other mod's)
#define SG_NAT(n) {n, 0, 0, 0, 0, 0, 0},
enum { SG_NATS = 1 + CG_NCALLS };
static GdNative g_sg_nat[SG_NATS] = {SG_NAT("Emaki::RequestWaveBattle") CG_CALLS(SG_NAT)};
static volatile LONG g_sg_testWaves;  // Nioh3Trips.ini [Test] ScrollWaves=1 (tests only, in no menu): the arena keeps the scroll's waves; the save stays held all the same
static __attribute__((noinline)) uint64_t SgNative(int i, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    if (!SgTripRuns()) return i && TcSkips(g_sg_nat[i].name) ? GdSkipNative(&g_sg_nat[i], a) : ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t))g_sg_nat[i].orig)(a, b, c, d);  // trips_clear.h
    if (!i && g_sg_testWaves) { Log("SCROLL arena: TEST, the scroll's own waves start"); return ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t))g_sg_nat[0].orig)(a, b, c, d); }
    if (InterlockedIncrement(i ? &g_sa_clear : &g_sa_wave) <= 8) Log("SCROLL arena: %s skipped (%s)", g_sg_nat[i].name, i ? "your save keeps its own progress" : "the arena stays empty");
    return GdSkipNative(&g_sg_nat[i], a);
}
static uint64_t h_sg_wave(uint64_t a, uint64_t b, uint64_t c, uint64_t d) { return SgNative(0, a, b, c, d); }
#define SG_DET(i) static uint64_t h_sg_##i(uint64_t a, uint64_t b, uint64_t c, uint64_t d) { return SgNative(i, a, b, c, d); }
SG_DET(1) SG_DET(2) SG_DET(3) SG_DET(4) SG_DET(5) SG_DET(6)
static int SgHooks(int which, int* bad, const char** why) {  // which: bit 0 the waves, bit 1 the clear and the story. 1 = all of them are on, else *bad is the one that is not
    static SRWLOCK mx = SRWLOCK_INIT; static void* const det[SG_NATS] = {(void*)h_sg_wave, (void*)h_sg_1, (void*)h_sg_2, (void*)h_sg_3, (void*)h_sg_4, (void*)h_sg_5, (void*)h_sg_6}; int all = 1;
    AcquireSRWLockExclusive(&mx);  // a scroll arena and a Boss Rush may ask at once
    for (int i = 0; i < SG_NATS && all; ++i) {
        if (!(which >> (i != 0) & 1) || g_sg_nat[i].on) continue;
        *why = "not found on this game version"; *bad = i;
        if (!g_sg_nat[i].fn && !GdFindNatives(&g_sg_nat[i], 1)) all = 0;
        else if (!GdHookTo(&g_sg_nat[i], det[i], i + GD_N, why)) all = 0;
    }
    ReleaseSRWLockExclusive(&mx);
    return all;
}
static int SgClearHook(char* why, int n) { const char* w = ""; int bad; const int on = SgHooks(2, &bad, &w); if (!on) snprintf(why, (size_t)n, "%s", w); return on; }  // trips_clear.h

// -- the save hold of the empty arena (the hooks: trips_writers.h)
static struct { int entered, left; DWORD tArm, tHome; } g_sh;  // left: the player was in the scroll and is out
static volatile LONG g_sh_armed; static volatile uint32_t g_sh_trip, g_sh_source; static volatile LONG g_sh_skip;
static int ShBlocks(void) {  // the game's save thread
    uint32_t live = 0;
    if (!g_sh_armed) return 0;
    const int ok = SgRunning(&live);
    if (!N3ResumeBlocks(1, g_sh_trip, g_sh_source, live, ok, 0)) return 0;
    InterlockedIncrement(&g_sh_skip);
    return 1;
}
// 1 = every guard of the empty arena is on; tried once more each time it is asked for
static int SgGuards(char* why, int n) {
    static int on; const char* w = "";
    if (on) return 1;
    if (!SgResolved() || !Grva(0x22396D8) || !Grva(0x5B635C)) { snprintf(why, (size_t)n, "not on this game version"); return 0; }
    int bad = 0;
    if (!SgHooks(3, &bad, &w)) { snprintf(why, (size_t)n, "%s cannot be held (%s)", bad ? "the mission clear and the story" : "the scroll's waves", w); return 0; }
    if (!WrGuards(why, n)) return 0;
    on = 1; Log("SCROLL arena guards on: waves, mission clear, the game's save writers");
    return 1;
}
static void ShArm(uint32_t trip, uint32_t source) {
    g_sh_trip = trip; g_sh_source = source; g_sh.entered = g_sh.left = 0; g_sh.tHome = 0; g_sh.tArm = GetTickCount(); g_sh_skip = 0; MemoryBarrier();
    InterlockedExchange(&g_sh_armed, 1);
    Log("SCROLL arena: saves wait while mission 0x%X runs (home mission 0x%X)", trip, source);
}
// -- the trip
// -- the game's own save, asked for and then seen through (common/trip_save.h SwStep): before a trip starts, and at home after it
static const char* RnHolds(void); static int RnEnd(const char* owner, const char* why);  // trips_run_game.h: a run with another character has its own hold and its own way out
static int SvHeld(void);  // trips_saves.h: the player is on a trip from one of our arenas: its hold goes on, and it saved before and will save after
static SwState g_sw; static int g_sh_home;  // g_sh_home: the save at home is not on the disk yet
static void ShOff(const char* why) { if (InterlockedExchange(&g_sh_armed, 0)) Log("SCROLL arena: saves run again, %s", why); }
static void ShTick(int loading, int paused, int player) {
    uint32_t live = 0; const DWORD now = GetTickCount();
    if (g_sh_home && player && !loading && !paused) {
        const int r = SwRun(&g_sw);
        if (r == SW_DONE) { g_sh_home = 0; Log("SCROLL arena: the save at home is written (try %d)", g_sw.tries); }
        if (r == SW_FAILED) { g_sh_home = 0; Log("SCROLL arena: the save at home FAILED after %d tries", g_sw.tries); SgNote("The game did not save after the Picture Scroll arena. Pray at a shrine to save."); }
    }
    if (!g_sh_armed) return;
    // out of ours and in a scroll again: the player's own (a save that resumes in one). Its saves are not ours to hold.
    if (g_sh.left && g_sa.st == SA_OFF && !loading && SgInScroll(0) == 1) { ShOff("this is the player's own scroll"); return; }
    const int ok = SgRunning(&live), act = N3ResumeHold(1, g_sh_trip, g_sh_source, live, ok, loading, 0, g_sh.entered || g_sh_skip);
    if (act == 1) { g_sh.entered = 1; g_sh.tHome = 0; return; }
    if (g_sa.st != SA_OFF) { g_sh.tHome = 0; return; }  // the trip can still begin: the hold ends after it, never before
    if (act == 0) { if (now - g_sh.tArm > 20000u) ShOff("the scroll never began"); return; }
    if (!player || paused) return;
    if (!g_sh.tHome) { g_sh.tHome = now ? now : 1u; return; }
    if (now - g_sh.tHome < 1000u) return;
    Log("SCROLL arena: home (mission 0x%X), %ld save(s) had waited; the game saves now", live, g_sh_skip);
    ShOff("the player is home"); if (SvHeld() || RnHeld()) return;
    SwBegin(&g_sw); g_sw.t0 -= SW_QUIET_MS; g_sh_home = 1;
}

static void SgRefuse(const char* why) { char b[200]; snprintf(b, sizeof b, "scroll arena: %s", why); TpRefuse(b); SgNote("Picture Scroll arena: %s.", why); }
static const char* SgOnline(void) {
    uint64_t net = 0; uint8_t guest = 0; const int o = N3OnlineRead();
    if (o) return o > 0 ? "not in online play" : "it is not known whether you are online";
    if (!GrRd64(Grva(0x45C84F8), &net) || !net || !SgCopy(&guest, (const void*)(uintptr_t)(net + 0x1DC), 1)) return "it is not known whether you are in a co-op session";
    return guest ? "not in a co-op session" : 0;
}
static int SgOnlineNow(void) {  // known to be online: "not known" ends no running trip
    uint64_t net = 0; uint8_t guest = 0;
    return N3OnlineRead() > 0 || (GrRd64(Grva(0x45C84F8), &net) && net && SgCopy(&guest, (const void*)(uintptr_t)(net + 0x1DC), 1) && guest);
}
static __attribute__((noinline)) int SgCallReturn(void) {  // the game's own way out of a mission
    __attribute__((aligned(16))) uint32_t p[8] = {0x101, 0x1000000, 0x10100, 0, 0, 0, 0, 0};
    __try { ((void (*)(const uint32_t*, uint8_t))GrFn(0x22396D8))(p, 1); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// -- the title screen ends the trip and every hold (common/trip_save.h StStep). The game's tick asks and, because it may not run there, a thread.
static SRWLOCK g_sg_mx = SRWLOCK_INIT;  // the trip's state: the game's tick or the thread
static StState g_sg_title; static volatile LONG g_sg_thread;
static void SgTitleNow(const char* what) {  // under g_sg_mx
    if (g_sa.st <= SA_WANTED && !g_sh_armed && !g_sh_home) return;
    Log("SCROLL arena: %s (trip state %d, %ld save(s) had waited)", what, g_sa.st, g_sh_skip);
    InterlockedExchange(&g_sa_mission, 0); InterlockedExchange(&g_sa_leave, 0); g_sa.st = SA_OFF; g_sh_home = 0; g_sg_uncover = 1;
    ShOff("the trip ended at the title"); InterlockedExchange(&g_sa_st, SA_OFF);
    memset(&g_sg_title, 0, sizeof g_sg_title);
}
static void SgTitleIs(const char* what) { AcquireSRWLockExclusive(&g_sg_mx); SgTitleNow(what); ReleaseSRWLockExclusive(&g_sg_mx); }  // the player's own save is loaded without the title (trips_own_load.h): the same end
static int SgTitle(void) {  // under g_sg_mx. 1 = the title, everything is off
    uint8_t st[5] = {0}; const uint8_t* gs = GameState(); const int gm = gs && SgCopy(st, gs, sizeof st);
    if (g_sa.st <= SA_WANTED && !g_sh_armed && !g_sh_home) return 0;
    if (!StStep(&g_sg_title, GetTickCount(), PlayerChar() != 0, gm && st[2], gm, g_sa.st == SA_SAVING || g_sa.st == SA_IN || g_sh.left)) return 0;
    SgTitleNow("the title screen");
    return 1;
}
static void SvTitle(void);  // trips_saves.h
static void ScWatch(void); static void RnWatch(void); static void RnTestPoll(void);  // trips_run_game.h
static DWORD WINAPI SgWatchThread(LPVOID p) {
    for (;; Sleep(250)) {
        __try { RnWatch(); RnTestPoll(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        __try { TcTitle(); SvTitle(); ScWatch(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        if (g_sa.st <= SA_WANTED && !g_sh_armed && !g_sh_home) continue;
        if (!TryAcquireSRWLockExclusive(&g_sg_mx)) continue;
        __try { SgTitle(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        ReleaseSRWLockExclusive(&g_sg_mx);
    }
    return (void)p, 0;
}
static void SgWatchStart(void) {
    if (InterlockedExchange(&g_sg_thread, 1)) return;
    HANDLE h = CreateThread(0, 0, SgWatchThread, 0, 0, 0);
    if (h) CloseHandle(h); else { InterlockedExchange(&g_sg_thread, 0); Log("SCROLL arena: no title watch thread, only the game's tick looks"); }
}

// One return per trip: the game takes a second one from the home mission too and would lead the player out of that.
static void SgBack(const char* why) {
    if (g_sa_back) { Log("SCROLL arena: %s: the return was asked for before", why); return; }
    g_sa_back = SgCallReturn();
    Log("SCROLL arena: %s, return asked for -> %d", why, g_sa_back);
}
// Another mod's match holds the saves in the same way and has its own way home: from its boss mission there is no trip (shared/session_ctx.h).
static int SgMatchHeld(void) { return NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_get && N3SessStampLive(g_core->ctx_get(N3CTX_MATCH_HELD, 0), GetTickCount64(), N3SESS_FRESH_MS); }
#define SG_MATCH "a boss fight is not over yet, leave it first (Return to where I was)"
static int SgQueue(uint8_t* q) { return SgCopy(q, (const void*)(B + Grva(0x45BC420)), 3 * (TrIsDlc2() ? 0x68u : 0x58u)); }
static int SgQueued(void) {  // the trip's mission waits in the game's queue. Not readable = it may
    uint8_t q[3 * 0x68]; uint32_t m = 0;
    if (!SgQueue(q)) return 1;
    for (int i = 0; i < 3; ++i) { memcpy(&m, q + (size_t)i * (TrIsDlc2() ? 0x68u : 0x58u) + 4, 4); if (g_sa_mission && m == (uint32_t)g_sa_mission) return 1; }
    return 0;
}
static void SgForget(void) { g_sa.st = SA_OFF; InterlockedExchange(&g_sa_mission, 0); InterlockedExchange(&g_sa_leave, 0); }
static void SgNo(const char* why) { SgForget(); SgRefuse(why); }
static int SgMay(char* why, int n, uint32_t* from) {  // asked before the save and again after it. from: the mission that runs, the trip's home
    const char* on = SgOnline();
    if (!SgGuards(why, n)) return 0;
    if (!TpCanStart(0, why, n)) return 0;
    if (on) { snprintf(why, (size_t)n, "%s", on); return 0; }
    if (SgMatchHeld()) { snprintf(why, (size_t)n, "%s", SG_MATCH); return 0; }
    if (g_sh_armed || g_sh_home) { snprintf(why, (size_t)n, "the last trip is still ending, try again in a moment"); return 0; }
    if (!SgRunning(from)) { snprintf(why, (size_t)n, "mission state not readable"); return 0; }
    if (SgInScroll(0) || *from == g_sar.mission) { snprintf(why, (size_t)n, "you are in a Picture Scroll already"); return 0; }
    return 1;
}
static void SgSaveFirst(void) {  // everything since the last save would be lost with a crash or a quit inside, where no save is written
    char why[160] = ""; uint32_t from = 0;
    if (!SgMay(why, sizeof why, &from)) { SgNo(why); return; }
    g_sh.left = 0; memset(&g_sg_title, 0, sizeof g_sg_title); SgWatchStart();
    SwBegin(&g_sw); if (!RnHeld() && !ScreenCan()) SgNote("Saving, then the Picture Scroll arena opens.");
}
static void SgStart(void);
static void SgSaving(int paused) {
    if (paused) { if (GetTickCount() - g_sa.t0 > 60000u) SgNo("the game stayed paused"); return; }
    char why[160] = "";
    if (!TpCanStart(0, why, sizeof why)) { SgNo(why); return; }  // a load, a death, the title
    const int r = SvHeld() || RnHeld() ? SW_DONE : SwRun(&g_sw);
    if (r == SW_FAILED) { Log("SCROLL arena: no save after %d tries", g_sw.tries); SgNo("the game could not save your progress first, so the trip did not start"); }
    if (r == SW_DONE) SgStart();
}
static void SgStart(void) {
    char why[160] = ""; uint32_t from = 0; const size_t qSz = TrIsDlc2() ? 0x68u : 0x58u; uint8_t q[3 * 0x68]; N3ScrollKey k;
    if (!SgMay(why, sizeof why, &from)) { SgNo(why); return; }
    if (!SgQueue(q)) { SgNo("mission queue not readable"); return; }
    const int fs = TpQueueFree(q, qSz);
    if (fs < 0) { SgNo("mission queue full"); return; }
    // No inventory item. Ref -1 is the game's own no-item path: the mission load then keeps the key itself, and the readers of the unique-enemy
    // flags skip the inventory. Any other ref is treated as an item.
    memset(&k, 0, sizeof k); k.size = sizeof k; k.ref = ~0ull; k.record = (int32_t)g_sar.record; k.key[0] = 1; k.key[7] = 1;
    if (!TpScrollPrepare(&k, why, sizeof why)) { SgNo(why); return; }
    g_sa_wave = g_sa_clear = 0; g_sa_back = g_sa_net = 0; InterlockedExchange(&g_sa_leave, 0); InterlockedExchange(&g_sa_mission, (LONG)g_sar.mission);
    ShArm(g_sar.mission, from);  // both before the call: it can queue the mission and still raise
    SaBegin(&g_sa, SA_LOADING, GetTickCount());
    const int rc = TpScrollRequest(&k); uint64_t ref = 0;
    const int ok = !rc && SgQueue(q) && TpQueueSlotOk(q + (size_t)fs * qSz, g_sar.mission, k.start) &&
        (memcpy(&ref, q + (size_t)fs * qSz + 0x30, 8), ref == k.ref) && !memcmp(q + (size_t)fs * qSz + 0x20, k.key, 12);
    if (!ok) { g_sa.st = SA_LATE; SgRefuse("the game did not take the scroll"); return; }  // the guards stay on until it is clear that it never began (SE_OVER)
    ReturnStop("Picture Scroll arena"); g_ar.active = 0; g_home.valid = 0;  // a finished session of the arena just left, and its way home
    TpScrollCover(g_sar.name, 1);
    Log("SCROLL arena: record %u (%s) queued in slot %d, mission 0x%X, no waves", g_sar.record, g_sar.name, fs, g_sar.mission);
}
static int RmMoved(void); static void RmForget(void);  // trips_run_move.h
static void SgWarp(void) {
    if (RnHeld() && RmMoved()) return;  // the run went on to another arena since: that one is his place, not the scroll's
    uint8_t key = 0; N3ScrollRecord r; memset(&r, 0, sizeof r); r.size = sizeof r;
    if (SgInScroll(&key) != 1 || !TpScrollRecord(key, &r)) { g_sa.warps = 0; return; }  // not there yet: asked again next tick
    if (g_sa.warps == 1 && r.record != (int32_t)g_sar.record) { Log("SCROLL arena: WARNING: the game opened record %d, asked for %u", r.record, g_sar.record); SgNote("The game opened a different Picture Scroll arena."); }
    if (r.place[0] == 0.f && r.place[2] == 0.f) return;
    const int w = PcWarp(r.place[0] + g_sar.off[0], r.place[1] + g_sar.off[1], r.place[2] + g_sar.off[2], r.place[3]);
    Log("SCROLL arena: put on the arena's spot %.0f %.0f %.0f, try %d -> %d", r.place[0] + g_sar.off[0], r.place[1] + g_sar.off[1], r.place[2] + g_sar.off[2], g_sa.warps, w);
}
static void SgLeave(int loading) {
    if (!g_sa_leave || g_sa.st != SA_IN || loading || !SgTripRuns() || SgInScroll(0) != 1) return;  // asked again next tick; the end of the trip drops it
    InterlockedExchange(&g_sa_leave, 0);
    ReturnStop("leaving the scroll arena"); g_home.valid = 0;
    SgBack("the player leaves");
}
static void SgEvents(int ev, int loading) {
    switch (ev) {
    case SE_SAVE: SgSaveFirst(); break;
    case SE_GIVE_UP: SgNo("the game stayed paused"); break;
    case SE_ENTERED: g_home.valid = 0; Log("SCROLL arena: in the scroll"); break;  // the way out is the game's own return
    case SE_WARP: SgWarp(); break;
    case SE_PLACED: TpScrollCover(0, 0); Log("SCROLL arena: the player has control, %ld wave call(s) skipped", g_sa_wave); break;
    case SE_NEVER:  // told, but not over: the request may still be in the game (SA_LATE)
        TpScrollCover(0, 0);
        if (loading && SgTripRuns()) SgBack("stuck load");
        SgRefuse("the scroll did not start"); break;
    case SE_OVER:
        SgForget();
        if (!g_sh.entered && !g_sh_skip) ShOff("the scroll never began");
        g_sh.left = 1; Log("SCROLL arena: the trip never began, its request is gone"); break;
    case SE_LEFT:
        TpScrollCover(0, 0); SgForget(); g_sh.left = 1;
        Log("SCROLL arena: left; %ld wave and %ld progress call(s) were skipped", g_sa_wave, g_sa_clear); break;
    default: break;
    }
}
static void SgTickIn(void) {
    uint8_t st[5] = {0}; const uint8_t* gs = GameState(); const int gm = gs && SgCopy(st, gs, sizeof st);
    if (g_sg_uncover) { g_sg_uncover = 0; TpScrollCover(0, 0); }
    if (g_sa.st == SA_OFF && g_sa_st == SA_WANTED) SaBegin(&g_sa, SA_WANTED, GetTickCount());
    if (g_sa.st == SA_OFF && !g_sh_armed && !g_sh_home && !g_sg_map.active) return;
    if (SgTitle()) return;
    const int in = SgInScroll(0), loading = !gm || st[2], paused = st[3] || st[4], player = PlayerChar() != 0;
    if (gm && in >= 0 && g_sg_map.active && TmWatchStep(&g_sg_watch, GetTickCount(), in, loading)) TpScrollRestore("nobody else did");
    const SaIn i = {GetTickCount(), in, loading, paused, player, SgLive(), g_sa.st == SA_LATE && SgQueued()};
    if (g_sa.st == SA_SAVING) SgSaving(paused); else SgEvents(SaStep(&g_sa, &i), loading);
    if (g_sa.st == SA_IN && !g_sa_net && !RnHeld() && SgOnlineNow()) {  // the game went online in there: out, and nothing is saved before
        g_sa_net = 1; InterlockedExchange(&g_sa_leave, 1); SgNote("You are online now: leaving the Picture Scroll arena.");
    }
    SgLeave(loading);
    ShTick(loading, paused, player);
}
static void SgTick(void) {
    if (g_sa_st == SA_OFF && !g_sh_armed && !g_sh_home && !g_sg_map.active && !g_sg_uncover) return;
    if (!TryAcquireSRWLockExclusive(&g_sg_mx)) return;  // the title watch looks right now: next tick
    const LONG was = g_sa_st;
    __try { SgTickIn(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SCROLL tick exception %08lX", GetExceptionCode()); }
    InterlockedCompareExchange(&g_sa_st, g_sa.st, was);  // a pick that came meanwhile stays
    ReleaseSRWLockExclusive(&g_sg_mx);
}
// ---- the service's two calls for the empty arena
static const char* SgHolds(void) {  // why no other trip starts now, 0 = nothing here is in the way
    return g_sa_st == SA_IN ? "you are in a Picture Scroll arena, leave it first (Return to where I was)" : g_sa_st != SA_OFF || g_sh_armed || g_sh_home ? "a Picture Scroll trip is still running" : 0;
}
static int TpScrollArena(const N3ScrollArenaReq* r) {
    char why[160] = ""; const uint8_t* st = GameState();
    if (!r || r->size < sizeof *r || !r->mission || r->record < 0) { TpRefuse("scroll_arena: bad request"); return 0; }
    if (N3ScrollDlcBlock(r->record)) { TpRefuse(N3BlockWhy(N3_BLOCK_NOT_OWNED)); return 0; }
    { const char* w = RnHolds(); if (!w) w = SgHolds(); if (w) { TpRefuse(w); return 0; } }
    if (SgMatchHeld()) { TpRefuse(SG_MATCH); return 0; }
    if (!(st && (st[3] || st[4]) && !st[2]) && !TpCanStart(0, why, sizeof why)) { TpRefuse(why); return 0; }  // a menu that holds the game is waited for
    if (!SgResolved()) { TpRefuse("Picture Scroll arenas are not on this game version"); return 0; }
    { const char* on = SgOnline(); if (on) { TpRefuse(on); return 0; } }
    if (SgInScroll(0)) { TpRefuse("you are in a Picture Scroll"); return 0; }
    g_sar.mission = r->mission; g_sar.record = (uint32_t)r->record; memcpy(g_sar.off, r->offset, sizeof g_sar.off);
    snprintf(g_sar.name, sizeof g_sar.name, "%s", r->name ? r->name : "Picture Scroll");
    { char ini[MAX_PATH]; TpIniPath(ini); InterlockedExchange(&g_sg_testWaves, GetPrivateProfileIntA("Test", "ScrollWaves", 0, ini) == 1); }
    MemoryBarrier();
    InterlockedExchange(&g_sa_st, SA_WANTED);
    return 1;
}
static int TpScrollArenaState(void) { const LONG s = g_sa_st; return !SgHolds() ? N3SCROLL_ARENA_NONE : s == SA_IN ? N3SCROLL_ARENA_IN : N3SCROLL_ARENA_COMING; }
static int SgLeaveAsk(void) { if (RnOn()) return RnEnd(0, "Return was chosen"); if (g_sa_st != SA_IN) return 0; InterlockedExchange(&g_sa_leave, 1); return 1; }  // 'Return to where I was' from inside
