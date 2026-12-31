// trips_ahead.h - loads another place of the world the player is in before he goes there, and swaps to it under a short cover. Used by
// trips_run_move.h (a mode changes arenas) and by the test commands "arenas" and "swap" of trips_run_game.h.
// The game's cell loader (17FEEC) looks at every cell of the world in every frame: in reach of the PLAYER = asked for, out of reach = let go. The
// stream centre (stage + 10B0) only picks the main cell, and a cell asked for by hand is let go again in the next frame. So the two calls of its radius
// test (180644: rcx = ball {x, y, z, 0, radius}, rdx = box) get a second look: a box out of the player's reach may be in reach of g_ah's point.
// The pieces of a cell (ground, buildings, props) are loaded by how far they are from the position the game's cell update is given. A cell that is nowhere
// near the player gets the point ahead there (AhCell), so that its pieces are loaded too and not only the empty cell.
// The radius is the game's own for that cell. Found by pattern; not found, found twice or another shape = no loading ahead, the swap still works.
// Nothing is patched before a mode loads its next arena ahead (or the run test switch, Nioh3Trips.ini [RunHold] Test=1), and the second look answers only while a point is set.
#pragma once
#include "trips_ahead_calc.h"

typedef uint8_t (*AhTouchFn)(const float* ball, const void* box);
static AhTouchFn o_ah_touch[2];
static struct { volatile LONG on; volatile LONG asked, cells, paced, go, waitAt, nOpen; volatile LONG64 open[64]; float p[3]; } g_ah;  // the point ahead; asked = boxes only it reached, cells = cell updates it was used for.
// paced: a cell's pieces begin only when AhPaceTick says go; open = the cells that have begun, waitAt = when one last had to wait
static volatile LONG g_ah_hook;  // 0 not tried, 1 on, -1 not possible
static uint8_t AhTouch(int i, const float* ball, const void* box) {
    const uint8_t r = o_ah_touch[i](ball, box);
    if (r || !g_ah.on) return r;
    __attribute__((aligned(16))) float b[8]; memcpy(b, ball, sizeof b);
    b[0] = g_ah.p[0]; b[1] = g_ah.p[1]; b[2] = g_ah.p[2];
    const uint8_t a = o_ah_touch[i](b, box);
    if (a) InterlockedIncrement(&g_ah.asked);
    return a;
}
static uint8_t h_ah_touch0(const float* ball, const void* box) { return AhTouch(0, ball, box); }
static uint8_t h_ah_touch1(const float* ball, const void* box) { return AhTouch(1, ball, box); }
// ---- the pieces
typedef void (*AhCellFn)(uint64_t o, uint64_t job, float a, float b, const float* from, const float* was);
static AhCellFn o_ah_cell; static volatile LONG g_ah_cellHook; static volatile LONG64 g_ah_seen[256];  // o, when it was looked at, the answer: one word
static int AhCellSide(uint64_t o, const float* from, const float* p) {  // several threads, each cell in one of them
    volatile LONG64* s = &g_ah_seen[(o >> 8) & 255]; const uint64_t t = (GetTickCount() >> 9) & 0xFFFF, key = (o >> 4) << 20, was = (uint64_t)*s;  // looked at again every half second
    if ((was & ~0xFFFFFull) == key && ((was >> 1) & 0xFFFF) == t) return (int)(was & 1);
    const int a = ArCellAhead(o, from, p); *s = (LONG64)(key | (t << 1) | (uint64_t)a); return a;
}
static int AhSeen(uint64_t o) { const uint64_t was = (uint64_t)g_ah_seen[(o >> 8) & 255]; return (was & ~0xFFFFFull) == (o >> 4) << 20 && (was & 1); }
static int AhOpen(uint64_t o) {  // may this cell's pieces begin
    if (!g_ah.paced) return 1;
    const LONG n = g_ah.nOpen < 64 ? g_ah.nOpen : 64;
    for (LONG i = 0; i < n; ++i) if ((uint64_t)g_ah.open[i] == o) return 1;
    if (n < 64 && InterlockedExchange(&g_ah.go, 0)) { InterlockedExchange64(&g_ah.open[n], (LONG64)o); InterlockedExchange(&g_ah.nOpen, n + 1); return 1; }  // one go at a time: only one thread gets here
    InterlockedExchange(&g_ah.waitAt, (LONG)(GetTickCount() | 1u)); return 0;
}
static void AhPaceTick(uint32_t now) {  // game thread, every frame while a place is loaded ahead (trips_run_move.h)
    static AhPace pace; static LARGE_INTEGER last; static uint32_t tGo; static LONG nWas; LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f);
    if (!g_ah.paced) { memset(&pace, 0, sizeof pace); last.QuadPart = 0; tGo = now; nWas = 0; InterlockedExchange(&g_ah.paced, 1); return; }
    if (last.QuadPart) AhPaceFrame(&pace, now, (double)(t.QuadPart - last.QuadPart) * 1000.0 / (double)f.QuadPart);
    last = t;
    if (g_ah.go || !AhPaceOk(&pace, now)) return;
    const LONG n = g_ah.nOpen; if (n != nWas) { nWas = n; tGo = now; }  // tGo: when the last one began
    if (now - tGo < AH_NEXT_MS) return;
    if (n > 0 && n <= 64 && now - tGo < AH_BUSY_MS) { int32_t c = 0; __try { c = *(int32_t*)((uint64_t)g_ah.open[n - 1] + 0x1EC); } __except (EXCEPTION_EXECUTE_HANDLER) { c = 0; } if (c > 0) return; }
    if (n < 64) InterlockedExchange(&g_ah.go, 1);
}
static void h_ah_cell(uint64_t o, uint64_t job, float a, float b, const float* from, const float* was) {
    if (g_ah.on && o && from) {
        __attribute__((aligned(16))) float p[4] = {g_ah.p[0], g_ah.p[1], g_ah.p[2], from[3]};
        if (AhCellSide(o, from, p) && AhOpen(o)) { InterlockedIncrement(&g_ah.cells); o_ah_cell(o, job, a, b, p, p); return; }
    }
    o_ah_cell(o, job, a, b, from, was);
}
static void AhCellHook(uint8_t* stub) {  // without it only the empty cells come ahead
    GrPat p; const uint8_t* hit = 0; uintptr_t prev = 0; void* const fn = (void*)h_ah_cell; const int n = GrParse(kAhCellPat, &p) ? GrScan(&p, &hit) : 0;
    stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &fn, 8); FlushInstructionCache(GetCurrentProcess(), stub, 14);
    const int ok = n == 1 && HcChainCall((uint8_t*)hit + AH_CELL_CALL, (uintptr_t)stub, ShPublish, &o_ah_cell, &prev) == HC_OK;
    InterlockedExchange(&g_ah_cellHook, ok ? 1 : -1);
    if (ok) Log("AHEAD: the pieces of a cell are loaded ahead too (+%llX)", (unsigned long long)((uintptr_t)hit + AH_CELL_CALL - B)); else Log("AHEAD: only empty cells are loaded ahead (%s)", n == 1 ? "the hook could not be written" : n ? "the place is there twice" : "the place was not found");
}
static int AhFind(uint8_t* at[2], const char** why) {
    GrPat p; const uint8_t* hit = 0; const int n = GrParse(kAhPat, &p) ? GrScan(&p, &hit) : 0;
    if (n != 1) { *why = n > 1 ? "the place is there twice" : "the place was not found"; return 0; }
    at[1] = (uint8_t*)hit + AH_SECOND;
    const int d = AhFirstCall(at[1], AH_BACK);
    if (!d) { *why = "the first test was not recognised"; return 0; }
    at[0] = at[1] - d;
    return 1;
}
static int AhHook(void) {  // worker or watch thread, once
    uint8_t* at[2]; const char* why = ""; static uint8_t* page; uintptr_t prev = 0;
    void* const fn[2] = {(void*)h_ah_touch0, (void*)h_ah_touch1};
    if (g_ah_hook) return g_ah_hook == 1;
    if (!AhFind(at, &why)) goto no;
    if (!(page = HcNearPage(at[0], 0x1000))) { why = "no memory near the game code"; goto no; }
    for (int i = 0; i < 2; ++i) {
        uint8_t* s = page + i * 16;
        s[0] = 0xFF; s[1] = 0x25; memset(s + 2, 0, 4); memcpy(s + 6, &fn[i], 8);  // jmp [rip+0]
        FlushInstructionCache(GetCurrentProcess(), s, 14);
        if (HcChainCall(at[i], (uintptr_t)s, ShPublish, &o_ah_touch[i], &prev) != HC_OK) { why = "the hook could not be written"; goto no; }  // one of two alone only passes on
    }
    AhCellHook(page + 32);
    InterlockedExchange(&g_ah_hook, 1);
    Log("AHEAD: loading ahead is possible (radius tests at +%llX and +%llX)", (unsigned long long)(at[0] - (uint8_t*)B), (unsigned long long)(at[1] - (uint8_t*)B));
    return 1;
no: InterlockedExchange(&g_ah_hook, -1); Log("AHEAD: OFF, %s: arenas are swapped without loading ahead", why); return 0;
}
static void AhPoint(const float* p) {  // game thread; null = none
    InterlockedExchange(&g_ah.on, 0); g_ah.paced = g_ah.go = g_ah.waitAt = g_ah.nOpen = 0;
    for (int i = 0; i < 256; ++i) g_ah_seen[i] = 0;
    if (!p) return;
    memcpy(g_ah.p, p, sizeof g_ah.p); InterlockedExchange(&g_ah.asked, 0); InterlockedExchange(&g_ah.cells, 0);
    if (g_ah_hook == 1) InterlockedExchange(&g_ah.on, 1);
}

// ---- the swap
enum { PW_OFF = 0, PW_LOAD, PW_COVER, PW_LAND, PW_HOME };
enum { PW_LOAD_MAX = 20000, PW_LAND_MAX = 15000, PW_AGAIN_MS = 250, PW_AFTER_MS = 5000, PW_SETTLE_MS = 300 };
enum { PW_LOST = 0, PW_THERE, PW_BACK };
static int g_pw_res;  // how the last one ended: nowhere, there, where he was
static struct {
    int st, early, world, puts, inAt, wasActors, noBack; char id[24]; float p[4], from[4];
    uint32_t t0, tPh, tCover, tWarp, tPut, tDone, tStage; AhLand land; AhIn in; ArWait ar; int floor, how; float at[4]; uint32_t tFloor;
    LARGE_INTEGER last; uint32_t frames, slow; double worst, sum;
} g_pw;
static float g_pw_back[4]; static int g_pw_backWorld = -1;  // where the first swap left from
static volatile LONG g_pw_ask; static struct { char id[24]; int early; } g_pw_req;  // watch thread -> game thread

static int PwCells(uint32_t* cells, uint32_t* loading, int* blocking, int* pending) {
    uint64_t n = 0, r = 0, l = 0, q = 0, m = 0; *cells = *loading = 0; *blocking = -1; *pending = 0;
    if (!CellStats(&n, &r, &l, &q, &m) || !AreaObjPending(blocking, pending)) { *blocking = -1; return 0; }
    *cells = (uint32_t)n; *loading = (uint32_t)l; return 1;
}
static void PwLog(const char* what) {
    uint32_t c, l; int b, p; uint64_t cur[1024]; const uint32_t now = GetTickCount();
    PwCells(&c, &l, &b, &p);
    Log("SWAP %s: %s, +%lu ms (cover +%ld ms): %u cells, %u loading, %d blocking, %d placeable loads, %d characters (%d before)", g_pw.id, what, (unsigned long)(now - g_pw.t0),
        g_pw.tCover ? (long)(now - g_pw.tCover) : -1L, c, l, b, p, Actors(cur, 1024), g_pw.wasActors);
}
static void PwFrames(const char* what) {  // the frames since the last call
    if (g_pw.frames) Log("SWAP %s: %s: %u frames, %.1f ms on average, the longest %.1f ms, %u over 33 ms", g_pw.id, what, g_pw.frames, g_pw.sum / g_pw.frames, g_pw.worst, g_pw.slow);
    g_pw.frames = g_pw.slow = 0; g_pw.worst = g_pw.sum = 0;
}
static void PwFrame(void) {
    LARGE_INTEGER n, f; QueryPerformanceCounter(&n); QueryPerformanceFrequency(&f);
    if (g_pw.last.QuadPart) { const double ms = (double)(n.QuadPart - g_pw.last.QuadPart) * 1000.0 / (double)f.QuadPart; ++g_pw.frames; g_pw.sum += ms; if (ms > g_pw.worst) g_pw.worst = ms; g_pw.slow += ms > 33.0; }
    g_pw.last = n;
}
static uint32_t PwDark(void) { return g_pw.st && g_pw.tCover ? GetTickCount() - g_pw.tCover : 0; }
static void PwEnd(const char* why) {
    PwFrames("under the cover"); PwLog(why);
    AhPoint(0); FadeWant(0, "swap over");
    g_pw.tDone = GetTickCount(); g_pw.st = PW_OFF;
}
static void PwPut(const float* p);
static void PwLandAt(const char* id, const float* p) {  // he was brought here (another world) under a cover that is up: put him on the spot and see him land. No way back from here
    uint64_t cur[1024];
    memset(&g_pw, 0, sizeof g_pw); g_pw_res = PW_LOST;
    snprintf(g_pw.id, sizeof g_pw.id, "%s", id); memcpy(g_pw.p, p, sizeof g_pw.p); g_pw.early = AH_NOLOAD; g_pw.noBack = 1; g_pw.world = CurWorld(); g_pw.wasActors = Actors(cur, 1024);
    g_pw.t0 = g_pw.tPh = g_pw.tCover = g_pw.tWarp = GetTickCount(); g_pw.st = PW_LAND; PwPut(g_pw.p);
}
static void PwPut(const float* p) { ++g_pw.puts; g_pw.tPut = GetTickCount(); PcWarp(p[0], p[1], p[2], p[3]); AhLandStart(&g_pw.land); }
// p = {x, y, z, yaw in degrees}. early: AH_NOLOAD, AH_UNTIL_IN, or ms between "load" and the cover. Game thread. 1 = under way
static int PwStart(const char* id, const float* p, int early, const char** why) {
    const uint8_t* gs = GameState(); uint64_t cur[1024];
    *why = g_pw.st ? "a swap is under way" : !PlayerChar() || !gs || gs[2] ? "loading" : gs[3] || gs[4] ? "paused" : StageState() != 5 ? "the stage is not ready" :
        N3PlayerRides(N3PlayerNow()) == 1 ? "not while riding" : early != AH_NOLOAD && early != AH_CUT && g_ah_hook != 1 ? "no loading ahead on this game version, use off" : 0;
    if (*why) return 0;
    memset(&g_pw, 0, sizeof g_pw); g_pw_res = PW_LOST;
    snprintf(g_pw.id, sizeof g_pw.id, "%s", id); memcpy(g_pw.p, p, sizeof g_pw.p); PlayerPos(g_pw.from); g_pw.from[3] = N3PlayerYaw(N3PlayerNow());
    if (g_pw_backWorld != CurWorld()) { memcpy(g_pw_back, g_pw.from, sizeof g_pw_back); g_pw_backWorld = CurWorld(); }
    g_pw.early = early; g_pw.world = CurWorld(); g_pw.t0 = g_pw.tPh = GetTickCount(); g_pw.wasActors = Actors(cur, 1024);
    const float dx = p[0] - g_pw.from[0], dz = p[2] - g_pw.from[2];
    Log("SWAP %s: world 0x%02X, %.0f m away, %s (%d)", id, g_pw.world, sqrtf(dx * dx + dz * dz) / 100.0f, early == AH_NOLOAD ? "nothing loaded ahead" : early == AH_CUT ? "loaded already" : early == AH_UNTIL_IN ? "loading ahead until it is in" : "loading ahead for a fixed time", early);
    StageLog("SWAP before");
    g_pw.inAt = early == AH_CUT;
    if (early != AH_NOLOAD && early != AH_CUT) { AhPoint(p); g_pw.st = PW_LOAD; return 1; }
    g_pw.st = PW_COVER; g_pw.tCover = GetTickCount(); FadeWant(1, "swap");
    return 1;
}
static int AhMissing(const ArNow* n) { return !n->read || n->unset || n->near_ || (g_ah_cellHook == 1 && !n->there) || (g_ah.waitAt && (int32_t)(GetTickCount() - (uint32_t)g_ah.waitAt) < 1000); }  // a cell without its pieces, or one that has to wait, is not "in"
static void PwTickLoad(uint32_t now) {
    uint32_t c, l; int b, p; PwCells(&c, &l, &b, &p); const ArNow n = ArReadEx(g_pw.p, AhSeen); const int in = AhInStep(&g_pw.in, now, g_ah.asked > 0, c, AhMissing(&n));
    if (now - g_pw.tStage >= 500) { g_pw.tStage = now; PwLog("loading ahead"); }
    if (in && !g_pw.inAt) { g_pw.inAt = 1; PwLog("the cells ahead are in"); StageLog("SWAP ahead"); }
    if (g_pw.early == AH_UNTIL_IN ? !in && now - g_pw.t0 < PW_LOAD_MAX : now - g_pw.t0 < (uint32_t)g_pw.early) return;
    if (!g_pw.inAt) PwLog("the cells ahead are NOT in yet");
    PwFrames("while loading ahead");
    g_pw.st = PW_COVER; g_pw.tCover = now; FadeWant(1, "swap");
}
static void PwSettle(uint32_t now, const float* to, const float* at) {  // on the floor, still dark: he stays there until what is around him is there
    ArNow n; const int r = ArTick(&g_pw.ar, now, to, &n); const float dx = at[0] - g_pw.at[0], dz = at[2] - g_pw.at[2];
    if ((dx * dx + dz * dz > 150.0f * 150.0f || g_pw.at[1] - at[1] > 300.0f) && now - g_pw.tPut >= PW_AGAIN_MS) { PwPut(to); return; }  // he walked in the dark
    if (!r || (now - g_pw.tPut < PW_SETTLE_MS && r != AR_LATE)) return;
    if (PcBusy()) return;  // the camera is not with him yet
    g_pw.how = r;
    Log("SWAP %s: SURROUNDINGS %s after %lu ms on the floor; still missing: %d pieces nearby, %d in all, %d cells not set up; waited %lu ms for cells, %lu ms for pieces nearby, %lu ms for loads that still became more, %lu ms for the pieces to be known; %d known nearby, %d loaded, %d cells without a record", g_pw.id, ArWord(r), (unsigned long)(now - g_pw.tFloor), n.near_, n.all, n.unset,
        (unsigned long)g_pw.ar.msCells, (unsigned long)g_pw.ar.msNear, (unsigned long)g_pw.ar.msMore, (unsigned long)g_pw.ar.msBare, n.known, n.loaded, n.coming);
    StageLog("SWAP after"); ArLook("at the lift", to); PwEnd("cover lifts");
}
static void PwTickLand(uint32_t now) {
    float at[4]; const float* to = g_pw.st == PW_HOME ? g_pw.from : g_pw.p;
    if (!PlayerPos(at)) return;
    if (g_pw.floor) { PwSettle(now, to, at); return; }
    if (fabsf(at[0] - to[0]) > 1000.0f || fabsf(at[2] - to[2]) > 1000.0f) {  // the put has not reached him yet, or something else moved him
        if (now - g_pw.tPut >= PW_AGAIN_MS) PwPut(to);
        if (now - g_pw.tPh < PW_LAND_MAX) return;
        at[1] = to[1] - 2.0f * AH_FELL;
    }
    const ArNow n = ArRead(to); const int r = AhLandStep(&g_pw.land, now, to[1], at[1], n.read && !n.unset && !n.near_);
    if (r == AH_LANDED || r == AH_STANDS) {
        g_pw_res = g_pw.st == PW_HOME ? PW_BACK : PW_THERE; if (!g_pw.tCover) g_pw.tCover = g_pw.tWarp;
        PwLog(g_pw.st == PW_HOME ? "BACK, no floor there" : r == AH_LANDED ? "ON THE FLOOR (landed)" : "ON THE FLOOR (stands on the pose)");
        Log("SWAP %s: RESULT loaded ahead %s, cover to black %lu ms, black to floor %lu ms, cover to floor %lu ms, put %d times, y %.0f -> %.0f", g_pw.id, g_pw.early == AH_NOLOAD ? "no" : g_pw.inAt ? "yes" : "partly",
            (unsigned long)(g_pw.tWarp - g_pw.tCover), (unsigned long)(now - g_pw.tWarp), (unsigned long)(now - g_pw.tCover), g_pw.puts, to[1], at[1]);
        g_pw.floor = 1; g_pw.tFloor = now; memcpy(g_pw.at, at, sizeof g_pw.at); ArStart(&g_pw.ar, now); return;
    }
    if (r == AH_FALLS && now - g_pw.tPut >= PW_AGAIN_MS) { if (g_pw.puts < 4) PwLog("no floor yet, put back"); PwPut(to); return; }
    if (now - g_pw.tPh < PW_LAND_MAX) return;
    if (g_pw.noBack) { PwEnd("NO FLOOR in time"); return; }
    if (g_pw.st == PW_HOME) { PwEnd("NO FLOOR at the old place either, cover lifts"); return; }
    PwLog("NO FLOOR in time, back to the old place"); g_pw.st = PW_HOME; g_pw.tPh = now; AhPoint(0); PwPut(g_pw.from);
}
static void PwRequest(void) {  // the test command, on the game's thread
    float p[4]; const char* why = 0; char* const id = g_pw_req.id; unsigned m = 0;
    if (!strcmp(id, "back")) { if (g_pw_backWorld != CurWorld()) { Log("SWAP REFUSED: nothing to go back to"); return; } memcpy(p, g_pw_back, sizeof p); }
    else {
        const ArenaRow* r = 0;
        for (int i = 0; i < g_nrows && !r; ++i) if (!_stricmp(g_rows[i].id, id)) r = &g_rows[i];
        if (!r && sscanf(id, "%x", &m) == 1) r = TpFindRowOwn(m);
        if (!r || r->world != CurWorld()) { Log("SWAP %s REFUSED: %s", id, r ? "it is in another world" : "no such place"); return; }
        memcpy(p, r->p, sizeof p);
    }
    if (!PwStart(id, p, g_pw_req.early, &why)) Log("SWAP %s REFUSED: %s", id, why);
}
static int PwList(void) {  // the places of this world, into the log
    int n = 0; float at[4] = {0}; PlayerPos(at);
    for (int i = 0; i < g_nrows; ++i) { const ArenaRow* r = &g_rows[i]; const float dx = r->p[0] - at[0], dz = r->p[2] - at[2];
        if (r->world == CurWorld()) { ++n; Log("SWAP place %s (%s) %.0f %.0f %.0f, %.0f m away: %s", r->id, r->kind, r->p[0], r->p[1], r->p[2], sqrtf(dx * dx + dz * dz) / 100.0f, r->name); } }
    return n;
}
static void PwTick1(int allowed) {
    const uint32_t now = GetTickCount(); const uint8_t* gs = GameState();
    if (InterlockedExchange(&g_pw_ask, 0)) { if (allowed) PwRequest(); else Log("SWAP REFUSED: only inside a run (its hold keeps the save as it is)"); }
    if (!g_pw.st) {
        if (!g_pw.tDone) return;
        PwFrame(); if (now - g_pw.tDone < PW_AFTER_MS) return;
        PwFrames("in the 5 s after the cover"); PwLog("5 s later"); StageLog("SWAP settled"); ArLook("5 s later", g_pw.p); g_pw.tDone = 0; return;
    }
    if (!allowed || !PlayerChar() || !gs || gs[2] || CurWorld() != g_pw.world) { PwEnd("given up: the run, the world or the player is gone"); g_pw.tDone = 0; return; }
    if (gs[3] || gs[4]) { g_pw.last.QuadPart = 0; return; }
    PwFrame();
    if (g_pw.st == PW_LOAD) PwTickLoad(now);
    else if (g_pw.st == PW_COVER) {
        if (g_cfg_fade && g_fd_ok && FdAlpha() < 255 && now - g_pw.tCover < (uint32_t)g_cfg_fade_out + 400u) return;
        g_pw.tWarp = g_pw.tPh = now; g_pw.st = PW_LAND; PwPut(g_pw.p); PwLog("black, put there");
    } else PwTickLand(now);
}
static void PwTick(int allowed) {
    if (!g_pw.st && !g_pw.tDone && !g_pw_ask) return;
    __try { PwTick1(allowed); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SWAP tick exception %08lX", GetExceptionCode()); AhPoint(0); FadeWant(0, "swap exception"); g_pw.st = 0; g_pw.tDone = 0; }
}
