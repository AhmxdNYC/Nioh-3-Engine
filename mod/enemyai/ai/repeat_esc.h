// repeat_esc.h - [Repeat] REPETITION ESCALATION (2026-12-12, user TODO D1). Aggression only ever goes UP:
// the more the player repeats himself (the same attack 3+ times in a window, or the same 2-6 move loop twice), the faster EVERY engaged enemy
// attacks, by PctPerLevel per level (max MaxLevel), until HoldMs after the last repetition (then it falls one level per HoldMs).
// It rides on the combo-pressure attack-speed hook (pressure.h PrAggFor, so it needs [Pressure] Enable = 1) and never touches the attacker cap.
// Evidence = the same pure pattern read the boss deflect uses (deflect_read.h). Pure part: tests/repeat_esc_test.c. Default OFF.
#ifndef REPEAT_ESC_H
#define REPEAT_ESC_H
#include <stdint.h>
#include "deflect_read.h"
typedef struct { int winMs, rotWinMs, minReps, maxCycle, perLevelPct, maxLevel, holdMs; } ReCfg;
typedef struct { DrHist h; int lvl; uint32_t lastT; } ReState;
static inline void ReClear(ReState* s) { DrClear(&s->h); s->lvl = 0; s->lastT = 0; }
// current level at 'now' (falls one level per holdMs after the last repetition)
static inline int ReLevel(const ReState* s, const ReCfg* c, uint32_t now) {
    if (s->lvl <= 0 || c->holdMs <= 0) return 0;
    const uint32_t dt = now - s->lastT; const int drop = (int)(dt / (uint32_t)c->holdMs);
    const int l = s->lvl - drop; return l < 0 ? 0 : l;
}
// the player starts an attack 'act' at 't'. Returns 1 when this start is a repetition (level went up or stayed).
static inline int ReNote(ReState* s, const ReCfg* c, uint32_t act, uint32_t t) {
    DrCfg dc; dc.repeatMin = c->minReps > 1 ? c->minReps - 1 : 1; dc.repeatWinMs = c->winMs; dc.rotWinMs = c->rotWinMs; dc.maxCycle = c->maxCycle;
    const DrRead r = DrCheck(&s->h, act, t, &dc); DrPush(&s->h, act, t);
    if (!r.kind) return 0;
    if (c->maxLevel <= 0) return 0;
    int l = ReLevel(s, c, t) + 1; if (l > c->maxLevel) l = c->maxLevel;
    s->lvl = l; s->lastT = t; return 1;
}
// one level more without an attack that repeats (cancel_punish.h). Returns the level
static inline int ReAdd(ReState* s, const ReCfg* c, uint32_t t) { if (c->maxLevel <= 0) return 0; int l = ReLevel(s, c, t) + 1; if (l > c->maxLevel) l = c->maxLevel; s->lvl = l; s->lastT = t; return l; }
static inline int ReAggPlus(const ReState* s, const ReCfg* c, uint32_t now) { return ReLevel(s, c, now) * c->perLevelPct; }
#ifndef RX_PURE_ONLY
static int g_re_on; static ReCfg g_re_c = {7000, 10000, 3, 5, 20, 3, 4000}; static ReState g_re; static uint32_t g_re_act = 0xFFFFFFFFu; static volatile LONG g_re_nlog, g_re_nup;
static int ReAggNow(void) { return g_re_on ? ReAggPlus(&g_re, &g_re_c, (uint32_t)GetTickCount()) : 0; }
static void ReLoadIni(const char* ini) {
    g_re_on = GetPrivateProfileIntA("Repeat", "Enable", 0, ini) != 0;
    g_re_c.winMs = GetPrivateProfileIntA("Repeat", "WindowMs", 7000, ini); g_re_c.rotWinMs = GetPrivateProfileIntA("Repeat", "RotationWindowMs", 10000, ini);
    g_re_c.minReps = GetPrivateProfileIntA("Repeat", "MinReps", 3, ini); g_re_c.maxCycle = GetPrivateProfileIntA("Repeat", "MaxCycle", 5, ini);
    g_re_c.perLevelPct = GetPrivateProfileIntA("Repeat", "PctPerLevel", 20, ini); g_re_c.maxLevel = GetPrivateProfileIntA("Repeat", "MaxLevel", 3, ini);
    g_re_c.holdMs = GetPrivateProfileIntA("Repeat", "HoldMs", 4000, ini);
    if (g_re_c.winMs < 1000) g_re_c.winMs = 1000; if (g_re_c.minReps < 2) g_re_c.minReps = 2; if (g_re_c.maxLevel < 0) g_re_c.maxLevel = 0; if (g_re_c.maxLevel > 6) g_re_c.maxLevel = 6;
    if (g_re_c.perLevelPct < 0) g_re_c.perLevelPct = 0; if (g_re_c.perLevelPct > 100) g_re_c.perLevelPct = 100; if (g_re_c.holdMs < 500) g_re_c.holdMs = 500; if (g_re_c.maxCycle > 6) g_re_c.maxCycle = 6;
    ReClear(&g_re);
    Log("REPEAT ini: Enable %d (needs [Pressure] Enable 1), the same attack %d times in %d ms or a loop of <= %d moves twice in %d ms -> +%d%% attack speed per level, max level %d, held %d ms",
        g_re_on, g_re_c.minReps, g_re_c.winMs, g_re_c.maxCycle, g_re_c.rotWinMs, g_re_c.perLevelPct, g_re_c.maxLevel, g_re_c.holdMs);
}
// game thread, every frame (after DaTick's helpers exist): a new player act that is an attack feeds the evidence
static __attribute__((noinline)) void ReTick(void) {
    if (!g_re_on) return;
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (now - last < 15) return; last = now;
    const uint64_t me = PlayerChar(); if (!me) return; const uint64_t pc = RxCtrl(me); if (!pc) return;
    const uint32_t a = ActIdOf(pc); if (a == 0xFFFFFFFFu || a == g_re_act) return; g_re_act = a;
    const DWORD now32 = (DWORD)now; const uint64_t prow = RxRow(pc); if (!prow) return;
    uint16_t mo = 0; RxRd16(prow + 0x20, &mo); const int f = RxFileOf(me, prow, now32);
    const uint32_t file = f >= 0 ? kRxFileKey[f] : 0;
    const int attack = (file && DaFirstHitM(file, a, mo) >= 0) || DaPlayerSwing(mo);   // same test the boss deflect / evade use for "a player attack"
    if (!attack) return;
    const int before = ReLevel(&g_re, &g_re_c, now32);
    if (ReNote(&g_re, &g_re_c, a, now32)) { const int after = ReLevel(&g_re, &g_re_c, now32);
        if (after > before) InterlockedIncrement(&g_re_nup);
        if (InterlockedIncrement(&g_re_nlog) <= 60) Log("REPEAT: player act 0x%X (motion %u) repeated -> level %d (+%d%% attack speed for %d ms)", a, (unsigned)mo, after, after * g_re_c.perLevelPct, g_re_c.holdMs); }
}
#endif
#endif
