// still.h - [GroupAI] StillMs: nobody in a fight just stands there (user 2026-12-28 22:55: "some spear ronin that just kinda froze in place").
// The game lets an enemy who may attack stand for seconds when his behaviour tree finds nothing that fits (the Rogues of an ambush: 14 to 32 % of the time busy, others 45 to 60 %), and [Flank] does not
// steer him because he holds an attack turn. Whoever knows you are there, is free and has not moved STL_CM for StillMs attacks: a move of his own that reaches you from where he stands, else his dash towards you.
// Not: bosses with a bar, mages, shooters and support, somebody whose turn it is not, a moment in which nothing can hit you. The log line says what the game thought he was doing.
// While nothing can hit you (an Izuna Drop: 2.3 s, iframe.h held back 47 starts) nobody attacks, but the clock goes on: STL_AFTER ms after you can be hit again the first one comes, the others one by one.
// Pure part tested by tests/ai/still_test.c.
#pragma once
#include <stdint.h>
enum { STL_N = 48, STL_CM = 45, STL_AGAIN = 900, STL_AFTER = 400, STL_APART = 450 };
typedef struct { uint64_t c, since, next; float x, z; } StlE;
// one look, some 10 times a second. free_ = he could act now. Returns for how long he has stood (ms)
static int StlStep(StlE* e, uint64_t c, float x, float z, int free_, uint64_t now) {
    const float dx = x - e->x, dz = z - e->z;
    if (e->c != c || !free_ || !e->since || dx * dx + dz * dz > (float)(STL_CM * STL_CM)) { if (e->c != c) e->next = 0; e->c = c; e->x = x; e->z = z; e->since = free_ ? now : 0; return 0; }
    return (int)(now - e->since); }
// safeT: when you could last not be hit, wokeT: when the last one was woken
static int StlDue(const StlE* e, int ms, int limit, uint64_t safeT, uint64_t wokeT, uint64_t now) { return limit > 0 && ms >= limit && now >= e->next && now >= safeT + STL_AFTER && now >= wokeT + STL_APART; }
#ifndef RX_PURE_ONLY
static int g_stl_ms = 2000; static StlE g_stl[STL_N]; static LONG g_stl_n, g_stl_none, g_stl_no;
static void StlLoadIni(const char* ini) { g_stl_ms = (int)GetPrivateProfileIntA("GroupAI", "StillMs", 2000, ini); if (g_stl_ms < 0) g_stl_ms = 0; if (g_stl_ms && g_stl_ms < 800) g_stl_ms = 800; if (g_stl_ms) Log("STILL on: an enemy who stands for %d ms although he may attack attacks", g_stl_ms); else Log("STILL off ([GroupAI] StillMs 0)"); }
static StlE* StlOf(uint64_t c) { int fr = 0; for (int i = 0; i < STL_N; ++i) { if (g_stl[i].c == c) return &g_stl[i]; if (g_stl[i].since < g_stl[fr].since) fr = i; } return &g_stl[fr]; }
static __attribute__((noinline)) void StlTick(void) {
    static uint64_t last, told, safeT, wokeT; static LONG n0; const uint64_t now = GetTickCount64(), me = PlayerChar(); if (!g_stl_ms || !g_ga_enable || !g_ga_ready || !g_rx_ready || !me || now - last < 90) return; const int gap = now - last > 1000; last = now; if (g_if_safe) safeT = now; if (gap) memset(g_stl, 0, sizeof g_stl);
    const DWORD now32 = (DWORD)now; uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, 1500);
    for (int i = 0; i < n; ++i) { const uint64_t c = l[i]; if (!RxAliveEnemy(c, me) || RxSkip(c, now32) || RxHasBossBar(c) || SwBusy(c)) continue; const uint64_t ct = RxCtrl(c), row = RxRow(ct), br = RxBrain(c); const int f = row ? RxFileOf(c, row, now32) : -1, d = RxDist(c, me); uint32_t key = 0; float x = 0, z = 0;
        if (f < 0 || f >= RX_NFILES || d < 0 || !RxRd32(c, &key) || !RxRdF(c + 0x110, &x) || !RxRdF(c + 0x118, &z)) continue; if (RxHandsOffFile(f) || StNever(kRxFileKey[f]) || GaShoots(f, d) || StClassOf(StRoleOf(c, f, key >> 4)) == ST_C_NATIVE) continue;
        uint16_t mo0 = 0; RxRd16(row + 0x20, &mo0);   // who aims, draws or stows a bow or a gun is busy: 421 times a day he was torn out of it (log of 2027-01-01)
        const int free_ = !(HmGun(f) && SlHands(mo0)) && RxAware(c, now32) && GaAtYou(c, me) && RxStateOf(c, now32) == RX_ST_FREE && !RxHandsOff(c) && !GaHeld(br, now); StlE* e = StlOf(c); const int ms = StlStep(e, c, x, z, free_, now); if (!StlDue(e, ms, g_stl_ms, safeT, wokeT, now)) continue; e->next = now + STL_AGAIN;
        const uint32_t act = ActIdOf(ct); uint32_t id = SqChooseLearned(&g_rx_lt, f, d, g_rx_tol, &g_sq_rng); int why = 0; if (!id) id = RxChooseMove(&g_rx_lt, f, d, g_rx_reach, g_rx_tol, &g_sq_rng, &why);
        if (id) { const int m = RpnOwnMotion(c, id); if (id == act || m <= 0 || RxEngineMotion(m) || RxIsReact(m) || BoGrab(f, id) || BuNow(ct, f, id)) id = 0; }
        const char* how = "attacks"; if (!id) { id = BoDash(c, f, act); how = "dashes at you"; }
        const int ok = id && RxForce(c, id, "still", 0); if (ok) { FrcClaim(c, FRC_PRI_SQUAD, now32); ++g_stl_n; e->since = wokeT = now; } else if (id) ++g_stl_no; else ++g_stl_none;
        static int nl; if (nl < 400) { ++nl; float fr = 0; uint32_t mode = 0, code = 0, pause = 0, lod = 0; uint16_t mo = 0; RxRdF(ct + 0x78, &fr); RxRd16(row + 0x20, &mo); if (g_st_o[ST_O_MODE]) { RxRd32(br + g_st_o[ST_O_MODE], &mode); RxRd32(br + g_st_o[ST_O_CODE], &code); RxRd32(c + g_st_o[ST_O_PAUSE], &pause); RxRd32(c + g_st_o[ST_O_PAUSE] + 0x30, &lod); }
            Log("STILL enemy %p (character %u, file %08X) stood for %d ms, %d cm from you (act 0x%X motion %u frame %.0f, mode %u, code 0x%X, skipped %u, level %u%s) -> %s 0x%X%s", (void*)c, key >> 4, kRxFileKey[f], ms, d, act, mo, fr, mode, code, pause, lod, GaIsCalled(c) ? ", called" : "", id ? how : "no move of his reaches you", id, !id || ok ? "" : ", not his turn"); } }
    if (g_stl_n + g_stl_none + g_stl_no != n0 && now - told > 30000) { told = now; n0 = g_stl_n + g_stl_none + g_stl_no; Log("STILL so far: %ld woken, %ld with no move that fits, %ld whose turn it was not", g_stl_n, g_stl_none, g_stl_no); } }
#endif
