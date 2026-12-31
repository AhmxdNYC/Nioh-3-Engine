// seen_tick.h - seen.h in the game: who sees which martial art. Part of readpunish.h (it needs RpnEligible); runs before everybody who asks.
#pragma once
#include "seen.h"
static SeMan g_se_m[SE_N]; static SeUse g_se;
static SeMan* SeMine(uint64_t c, uint64_t now, int make) { uint32_t h = 0; return RxRd32(c + 4, &h) && h ? SeOf(g_se_m, c, h, now, make) : 0; }
static int SePrior(uint64_t c, uint32_t key, uint32_t use, uint64_t now, int win) { return SeCount(SeMine(c, now, 0), key, use, now, win); }
static void SeClear(void) { const uint32_t u = g_se.use; memset(g_se_m, 0, sizeof g_se_m); memset(&g_se, 0, sizeof g_se); g_se.use = u; }
static __attribute__((noinline)) void SeTick(void) {
    const uint64_t me = PlayerChar(), pc = me ? RxCtrl(me) : 0, row = pc ? RxRow(pc) : 0; const ULONGLONG now = GetTickCount64(); if (!g_am_state || !me || AiLoading()) { SeClear(); return; }
    uint32_t sk = 0; const uint32_t act = row ? ActIdOf(pc) : 0; const GcAct* a = row && RxRd32(row + 0xDC, &sk) && (sk & 0xFFFF) ? GcFind(sk, act) : 0; const uint32_t key = a ? SeKey(a) : 0;
    if (!key) { if (g_se.on && now - g_se.seen > SE_GAP) { SeEnd(g_se_m, g_se.use, now); g_se.on = 0; } return; }
    float fr = 0; RxRdF(pc + 0x78, &fr); const uint32_t was = g_se.use; const int on = g_se.on; if (!SeNext(&g_se, key, act, fr, now)) return; if (on) SeEnd(g_se_m, was, now);
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, g_rpn_obs); for (int i = 0; i < n; ++i) { if (!RxAliveEnemy(l[i], me)) continue; g_se.crowd += RxAwareRead(l[i]) == 1; if (!RpnEligible(l[i], (DWORD)now, 0)) continue; SeMan* m = SeMine(l[i], now, 1); if (m) SeNote(m, key, g_se.use, now); } }
// repeat_esc.h: the third use he has seen, and every one after it, makes him faster
static int ReAggFor(uint64_t c) { if (!g_re_on) return 0; const ULONGLONG now = GetTickCount64(); const SeMan* m = SeMine(c, now, 0); return m ? ReLevel(m->lvl, m->lvlT, &g_re_c, (uint32_t)now) * g_re_c.perLevelPct : 0; }
static __attribute__((noinline)) void ReTick(void) {
    if (!g_re_on || !g_se.on || g_re_use == g_se.use) return; g_re_use = g_se.use; const ULONGLONG now = GetTickCount64(); int k = 0, top = 0;
    for (int i = 0; i < SE_N; ++i) { SeMan* m = &g_se_m[i]; if (!m->c || !SeSaw(m, g_se.use) || SeCount(m, g_se.key, g_se.use, now, g_re_c.winMs) < g_re_c.minReps - 1) continue; m->lvl = ReBump(m->lvl, m->lvlT, &g_re_c, (uint32_t)now); m->lvlT = (uint32_t)now; ++k; if (m->lvl > top) top = m->lvl; }
    if (k && InterlockedIncrement(&g_re_nlog) <= 200) Log("REPEAT: the same martial art again (act 0x%X): %d enemies who have seen it attack up to %d%% faster for %d ms", g_se.act, k, top * g_re_c.perLevelPct, g_re_c.holdMs); }
