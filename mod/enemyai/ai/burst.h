// burst.h - [GroupAI] OneBurst: one burst attack at a time (user 2026-12-28 21:30: "too many enemies use the burst counter attack too much simultaneously. 1 at most should be the concurrent burst attack max. It's basically
// free damage for the player since they burst break into staggering enemy"). A burst attack = a red one, read out of the attack itself while you play (BuNow, BuHere), so whatever [Spawns] NewRedAttacks (red_moves.h) makes red is held to this and what it makes normal is not
// (user 2026-12-29: "any move still burst counterable (after his changes) needs to abide by our burst rules"). burst_acts_gen.h = what the game ships, only for an attack that is not found in his table.
// While one enemy is in one, and BurstGapMs (2500) after it, nobody else around you begins one: he does another attack of his that reaches you from where he stands (what REACT learned), or he waits when he knows none.
// Nobody is held back from attacking and the attack that runs is never touched. A boss with his bar and whoever the overhaul leaves alone (mages, alchemists) always may; theirs counts for the others.
// Pure part tested by tests/ai/burst_test.c.
#pragma once
#include "burst_acts_gen.h"
static int BuIs(int file, uint32_t act) { if (file < 0 || act > 0xFFFFu) return 0; const uint32_t k = (uint32_t)file << 16 | act; int a = 0, b = BU_N - 1; while (a <= b) { const int m = (a + b) / 2; if (kBuAct[m] == k) return 1; if (kBuAct[m] < k) a = m + 1; else b = m - 1; } return 0; }
// who has the one burst: he is seen in it every frame, so he has it until BU_SEEN ms after the last time. Then nobody for gap ms
enum { BU_SEEN = 400 };
typedef struct { volatile LONG64 who, until, next; } BuState;
static int BuMay(BuState* s, uint64_t me, uint64_t now, int always) {   // asked when he begins one, on any thread. 1 = he has it now
    for (int i = 0; i < 4; ++i) { const uint64_t w = (uint64_t)s->who; if (w == me) { InterlockedExchange64(&s->until, (LONG64)(now + BU_SEEN)); return 1; } if (always) { if (w && now < (uint64_t)s->until) return 1; }
        else if ((w && now < (uint64_t)s->until) || now < (uint64_t)s->next) return 0;
        if ((uint64_t)InterlockedCompareExchange64(&s->who, (LONG64)me, (LONG64)w) == w) { InterlockedExchange64(&s->until, (LONG64)(now + BU_SEEN)); return 1; } }
    return always; }
static void BuSee(BuState* s, uint64_t who, uint64_t now, int gap) {   // every frame: who is in one now, 0 = nobody. The one who has it is reported while he is
    if (who) { InterlockedExchange64(&s->who, (LONG64)who); InterlockedExchange64(&s->until, (LONG64)(now + BU_SEEN)); return; }
    const uint64_t w = (uint64_t)s->who; if (!w || now < (uint64_t)s->until) return; InterlockedExchange64(&s->next, s->until - BU_SEEN + gap); InterlockedCompareExchange64(&s->who, 0, (LONG64)w); }
#ifndef RX_PURE_ONLY
#define BU_MAX 48
static int g_bu_on = 1, g_bu_gap = 2500; static BuState g_bu; static volatile LONG g_bu_n, g_bu_nsub;
static int RmRedAct(uint64_t ctrl, uint32_t act);   // red_moves.h: out of the row, 1 / 0, -1 = not in his table
static int BuNow(uint64_t ct, int f, uint32_t act) { const int r = act < 0xFFFFu ? RmRedAct(ct, act) : 0; return r >= 0 ? r : BuIs(f, act); }   // is this attack of his red now? Looks through his whole table: when one begins or is chosen, not in every frame
static __attribute__((noinline)) int BuHere(uint64_t row) {   // the one he is in: bit 0x2000, or the event 10545 (22 attacks of the game have only that)
    __try { if (*(volatile uint16_t*)(row + 4) & 0x2000) return 1; for (int s = 0; s < 16; ++s) if (*(volatile uint16_t*)(row + 0x40 + 6 * s) == 10545) return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { } return 0; }
static struct { volatile uint64_t ct; int f, always; uint32_t sub; } g_bu_e[BU_MAX]; static volatile LONG g_bu_en;   // by controller: his move file, and what he does instead from where he stands. Written by the tick
static volatile uint64_t g_bu_no[8], g_bu_t; static volatile LONG g_bu_now;   // g_bu_t: the last tick; switched off = nobody ticks   // who was refused with nothing to do instead: his wish is taken back by the tick
static uint64_t (*o_bu_go)(uint64_t ct, uint32_t id, uint64_t tbl, int layer, uint64_t slot);
// Every move of every character begins here (5F7F78, called by the one function that commits it). Its answer to an id above 0xFFFE is "no", before anything is written
static uint64_t h_bu_go(uint64_t ct, uint32_t id, uint64_t tbl, int layer, uint64_t slot) {
    if (g_bu_on && id - 0x100u < 0xFE00u && !(uint8_t)slot && ct && GetTickCount64() - g_bu_t < 500) { const LONG n = g_bu_en; for (LONG i = 0; i < n && i < BU_MAX; ++i) { if (g_bu_e[i].ct != ct) continue; const int f = g_bu_e[i].f, al = g_bu_e[i].always; const uint32_t sub = g_bu_e[i].sub; if (g_bu_e[i].ct != ct || !BuNow(ct, f, id)) break;
            if (BuMay(&g_bu, ct, GetTickCount64(), al)) break; InterlockedIncrement(&g_bu_n);
            if (sub && !BuNow(ct, f, sub)) { InterlockedIncrement(&g_bu_nsub); return o_bu_go(ct, sub, 0, -1, slot); }   // as the game's own forced start calls it (70DA50): his whole table, from the first frame
            g_bu_no[InterlockedIncrement(&g_bu_now) & 7] = ct; return o_bu_go(ct, 0xFFFFu, tbl, layer, slot); } }
    return o_bu_go(ct, id, tbl, layer, slot); }
static void BuLoadIni(const char* ini) { g_bu_on = GetPrivateProfileIntA("GroupAI", "OneBurst", 1, ini) != 0; g_bu_gap = GaClampI((int)GetPrivateProfileIntA("GroupAI", "BurstGapMs", 2500, ini), 0, 30000); }
static void BuInstall(void) { if (!g_bu_on) { Log("BURST off ([GroupAI] OneBurst 0)"); return; }
    AiPat P[1] = {{"44 88 74 24 20 E8 ?? ?? ?? ?? 33 DB 44 8A E8 45 84 F6 74"}}; AiFind(P, 1); if (P[0].hits != 1 || !AiHookCall((void**)&o_bu_go, (uint8_t*)P[0].at + 5, (void*)h_bu_go, "BURST a move begins")) { g_bu_on = 0; Log("BURST off: the place where moves begin was found %d time(s)", P[0].hits); return; }
    Log("BURST on: one enemy at a time in a burst attack, the next %d ms after it; which attacks are red is read from the game (%d as shipped)", g_bu_gap, BU_N); }
static void BuTick(void) {
    static ULONGLONG told, look; static LONG n0; const ULONGLONG now = GetTickCount64(); const uint64_t me = PlayerChar(); if (!g_bu_on || !g_ga_enable || !me) { g_bu_en = 0; return; } g_bu_t = now;
    uint64_t l[RX_LIST_GUARD], in = 0; const int n = RxNear(l, RX_LIST_GUARD, me, 4500); const DWORD now32 = (DWORD)now; int k = 0; const int pick = now - look > 200; if (pick) look = now;
    for (int i = 0; i < n && k < BU_MAX; ++i) { if (!RxAliveEnemy(l[i], me)) continue; const uint64_t ct = RxCtrl(l[i]), row = RxRow(ct); if (!row) continue; const int f = RxFileOf(l[i], row, now32);   // -1 = a move file none of our tables knows: held to it as well, he has nothing to do instead
        const int al = RxHasBossBar(l[i]) || (f >= 0 && (RxHandsOffFile(f) || RxExcl(f) == RX_EX_NEVER)), fresh = g_bu_e[k].ct != ct; if (fresh) { g_bu_e[k].ct = 0; MemoryBarrier(); g_bu_e[k].sub = 0; } g_bu_e[k].f = f; g_bu_e[k].always = al;
        if ((pick || fresh) && !al && f >= 0) { const int d = RxDist(l[i], me); int how = 0; const uint32_t id = d < 0 ? 0 : RxChooseMove(&g_rx_lt, f, d, g_rx_reach, g_rx_tol, &g_rx_rng, &how); g_bu_e[k].sub = id && !BuNow(ct, f, id) ? id : 0; }
        MemoryBarrier(); g_bu_e[k].ct = ct; ++k; if (BuHere(row) && (!in || ct == (uint64_t)g_bu.who)) in = ct; }
    g_bu_en = k; BuSee(&g_bu, in, now, g_bu_gap);
    for (int i = 0; i < 8; ++i) { const uint64_t ct = g_bu_no[i]; if (!ct) continue; g_bu_no[i] = 0; for (int j = 0; j < n; ++j) if (RxCtrl(l[j]) == ct) { const uint64_t b = RxBrain(l[j]); if (b) GaCancelWant(b); break; } }
    if (g_bu_n != n0 && now - told > 10000) { told = now; Log("BURST: %ld burst attack(s) not begun because another enemy was in one, %ld of them became another attack", g_bu_n, g_bu_nsub); n0 = g_bu_n; } }
#endif
