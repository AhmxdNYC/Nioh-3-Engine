// seen_tick.h - seen.h in the game: who sees which martial art. Part of readpunish.h (it needs RpnEligible); runs before everybody who asks.
#pragma once
#include "seen.h"
static SeMan g_se_m[SE_N]; static SeUse g_se;
static SeMan* SeMine(uint64_t c, uint64_t now, int make) { uint32_t h = 0; return RxRd32(c + 4, &h) && h ? SeOf(g_se_m, c, h, now, make) : 0; }
static int SePrior(uint64_t c, uint32_t key, uint32_t use, uint64_t now, int win) { return SeCount(SeMine(c, now, 0), key, use, now, win); }
static void SeClear(void) { const uint32_t u = g_se.use; memset(g_se_m, 0, sizeof g_se_m); memset(&g_se, 0, sizeof g_se); g_se.use = u; }
// the martial art he is in, 0 = none. An added move has no line in our table: where it hits is read from the running game (the state's list of hit rows: +40 the pointers, +48 the first one and how many; row +8 the frame, +10 the damage)
static const GcAct* SeArt(uint64_t pc, uint64_t row, uint32_t act) {
    uint32_t sk = 0; if (!row) return 0; const GcAct* const a = RxRd32(row + 0xDC, &sk) && (sk & 0xFFFF) ? GcFind(sk, act) : 0; if (a || !SeAdded(act)) return a;
    static GcAct x; static uint64_t was; if (was != row || x.act != act) { was = row; memset(&x, 0, sizeof x); x.act = (uint16_t)act; x.skill = (uint16_t)sk; x.first = GC_NOHIT; x.area = SE_ADDED;
        uint64_t st = 0, l = 0, r = 0; uint32_t w = 0; if (Rd64(pc + 0xE8, &st) && st && Rd64(st + 0x40, &l) && l && RxRd32(st + 0x48, &w) && (w >> 16) <= 64) for (uint32_t i = 0; i < w >> 16; ++i) { uint16_t f = 0, d = 0;
            if (Rd64(l + 8ull * ((w & 0xFFFF) + i), &r) && r && RxRd16(r + 8, &f) && RxRd16(r + 0x10, &d) && d && f < 250) { if (f < x.first) x.first = (uint8_t)f; if (f + 3 > x.last) x.last = (uint8_t)(f + 3); } }
        static uint16_t said[64]; static int ns; int k = 0; while (k < ns && said[k] != act) ++k; if (k == ns && ns < 64) { said[ns++] = (uint16_t)act; Log("SEEN act 0x%X is not one of the game's own moves: %s (first hit frame %d)", act, x.first == GC_NOHIT ? "it does not hurt" : "counts as a martial art", x.first == GC_NOHIT ? -1 : x.first); } }
    return x.first == GC_NOHIT ? 0 : &x; }
static void SeOver(uint32_t use, const SeUse* u, uint64_t now) { if (SeStopped(u)) SeDrop(g_se_m, use); else SeEnd(g_se_m, use, now); }
static __attribute__((noinline)) void SeTick(void) {
    const uint64_t me = PlayerChar(), pc = me ? RxCtrl(me) : 0, row = pc ? RxRow(pc) : 0; const ULONGLONG now = GetTickCount64(); if (!g_am_state || !me || AiLoading()) { SeClear(); return; }
    const uint32_t act = row ? ActIdOf(pc) : 0; const GcAct* a = SeArt(pc, row, act); const uint32_t key = a ? SeKey(a) : 0;
    if (!key) { if (g_se.on && now - g_se.seen > SE_GAP) { SeOver(g_se.use, &g_se, now); g_se.on = 0; } return; }
    float fr = 0; RxRdF(pc + 0x78, &fr); const SeUse was = g_se; const int neu = SeNext(&g_se, key, act, fr, now); SeHit(&g_se, a, fr); if (!neu) return; if (was.on) SeOver(was.use, &was, now);
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, g_rpn_obs); for (int i = 0; i < n; ++i) { if (!RxAliveEnemy(l[i], me)) continue; g_se.crowd += RxAwareRead(l[i]) == 1; if (!RpnEligible(l[i], (DWORD)now, 0)) continue; SeMan* m = SeMine(l[i], now, 1); if (m) SeNote(m, key, g_se.use, now); } }
