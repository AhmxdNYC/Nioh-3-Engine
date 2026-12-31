// user 2026-12-25 16:2x ("still not working: 6 hit combo on repeat, nothing happening, it just keeps waiting and says stay close").
// Why the strict 'wait for his own head pick' combo mode failed in game (live 16:23-16:24, Rodrigo fire phase active since 0x4E35 at
// 16:22:31): his AI decides at the PLAN level first (AIDEC plan 20 at 16:23:16.580, then 72, 13, 8 - one plan every ~5 s) and only then
// asks the move select for that plan's action. Combo mode refused every action that was not the head (37840 / 75920 / 114320 re-asks of
// the move select in 8 / 16 / 24 s) and answered his rest, so each refused plan ran out doing nothing: he stood idle. The head plan itself
// (plan 20 = 0x55F0: 4 of ~300 own plan picks in today's logs) almost never came up while every other plan was being refused.
// Plan-level start (this file): while combo mode waits for the head, every OTHER attack plan of the boss gets its recast timer held above
// zero (the same per-plan timer the game's own weighted pick 920D40 skips while it is > 0, [algo+0x1520] floats, count u8 [algo+0x2080]
// on the DLC2 layout; AttackCooldownPct / boss_ai_cd.h scales the same timers). His own planner then picks among the plans left: the
// combo's head plan or movement. The head therefore starts as his own plan (its own input, its own follow-up conditions such as 0x6C,
// the follow-up tree's next plans), nothing is forced and no running action is changed. The held timers go back to the value they would
// have had (saved value minus the time held, floor 0) as soon as the head starts or the repeat stops.
// Plan -> action: learned from his own picks (the action that starts <= 200 ms after a plan change, majority vote per plan) plus a seed
// for Rodrigo mined from the 2026-12-25 logs (Nioh3Training.old.log + Nioh3Training.log, AIDEC plan -> ACTLOG action <= 120 ms).
// Pure part (map, mask, hold / release math) is unit tested in tests/plan_hold_test.c; the game glue is in move_combo.h.
#pragma once
#include <stdint.h>
#include <string.h>
#ifndef MV_PLAN_N
#define MV_PLAN_N 256
#endif
#define MV_PLAN_HOLD_S 0.6f     // held recast (s): rewritten every pump tick, so it never reaches 0 while held
#define MV_PLAN_LEARN_MS 200    // an action that starts this soon after a plan change belongs to that plan
#define MV_PLAN_MAPS 8
typedef struct { uint32_t chr; uint16_t act[MV_PLAN_N]; uint8_t cnt[MV_PLAN_N]; } MvPlanMap;
typedef struct { float sv[MV_PLAN_N]; DWORD t[MV_PLAN_N]; uint8_t held[MV_PLAN_N]; int n; } MvPlanHold;
typedef struct { uint32_t chr; uint8_t plan; uint16_t act; } MvPlanSeed;
// Rodrigo & Cerberus (chr 478923), majority plan per action in today's own picks (n/total): 0x3FB 8 (118/118), 0x5208 13 (27/29),
// 0x521C 17 (24/27), 0x52EE 40 (40/41), 0x52DA 38 (32/36), 0x5DC0 72 (22/25), 0x55F0 20 (4/4), 0x55F1 21 (4/4), 0x5604 24 (9/9) ...
static const MvPlanSeed kMvPlanSeed[] = {
    {478923, 2, 0x4E20}, {478923, 3, 0x4E23}, {478923, 6, 0x4E31}, {478923, 8, 0x3FB}, {478923, 9, 0x3FD}, {478923, 10, 0x3FC},
    {478923, 11, 0x4E34}, {478923, 12, 0x4E35}, {478923, 13, 0x5208}, {478923, 14, 0x5209}, {478923, 15, 0x520A}, {478923, 16, 0x5212},
    {478923, 17, 0x521C}, {478923, 18, 0x5226}, {478923, 19, 0x5230}, {478923, 20, 0x55F0}, {478923, 21, 0x55F1}, {478923, 22, 0x55F2},
    {478923, 23, 0x55FA}, {478923, 24, 0x5604}, {478923, 25, 0x560E}, {478923, 26, 0x5618}, {478923, 27, 0x5607}, {478923, 28, 0x59D8},
    {478923, 29, 0x59D9}, {478923, 32, 0x59DC}, {478923, 33, 0x61A8}, {478923, 36, 0x52D1}, {478923, 38, 0x52DA}, {478923, 40, 0x52EE},
    {478923, 42, 0x5302}, {478923, 48, 0x56E0}, {478923, 64, 0x533E}, {478923, 67, 0x535C}, {478923, 69, 0x571D}, {478923, 71, 0x5726},
    {478923, 72, 0x5DC0}, {478923, 74, 0x4E56}, {478923, 75, 0x5DC3}, {478923, 77, 0x4E58}, {478923, 78, 0x4E59}, {478923, 79, 0x4E5A},
    {478923, 80, 0x4E5B},
};
static MvPlanMap g_pmap[MV_PLAN_MAPS]; static int g_pmap_n;
static MvPlanMap* MvPmFor(uint32_t chr, int make) {
    if (!chr) return 0;
    for (int i = 0; i < g_pmap_n; ++i) if (g_pmap[i].chr == chr) return &g_pmap[i];
    if (!make) return 0;
    MvPlanMap* m = &g_pmap[g_pmap_n < MV_PLAN_MAPS ? g_pmap_n++ : MV_PLAN_MAPS - 1];
    memset(m, 0, sizeof *m); m->chr = chr;
    for (unsigned k = 0; k < sizeof kMvPlanSeed / sizeof kMvPlanSeed[0]; ++k)
        if (kMvPlanSeed[k].chr == chr) { m->act[kMvPlanSeed[k].plan] = kMvPlanSeed[k].act; m->cnt[kMvPlanSeed[k].plan] = 3; }
    return m;
}
// majority vote per plan (a forced or misread pair is outvoted by the boss's own picks)
static void MvPmLearn(MvPlanMap* m, int plan, uint32_t act) {
    if (!m || plan < 0 || plan >= MV_PLAN_N || !act || act > 0xFFFE) return;
    if (m->act[plan] == act) { if (m->cnt[plan] < 250) ++m->cnt[plan]; return; }
    if (!m->cnt[plan]) { m->act[plan] = (uint16_t)act; m->cnt[plan] = 1; return; }
    --m->cnt[plan];
}
// the plan whose action is act (most votes), -1 = not known yet
static int MvPmPlanOf(const MvPlanMap* m, uint32_t act) {
    int best = -1, bc = 0;
    for (int p = 0; m && p < MV_PLAN_N; ++p) if (m->act[p] == act && m->cnt[p] > bc) { bc = m->cnt[p]; best = p; }
    return best;
}
// hold mask: 1 = keep this plan out of his pick. keepPlan = the head plan (-1 = hold every attack plan: the gap after a round).
// isAtk(act) decides what is an attack; a plan with no learned action is held too when holdUnknown (movement plans are learned/seeded).
static int MvPhMask(const MvPlanMap* m, int n, int keepPlan, int holdUnknown, int (*isAtk)(uint32_t chr, uint32_t act), uint8_t* mask) {
    int k = 0;
    if (n > MV_PLAN_N) n = MV_PLAN_N;
    for (int p = 0; p < n; ++p) {
        const uint32_t a = m ? m->act[p] : 0;
        mask[p] = 0;
        if (p == keepPlan) continue;
        if (a ? (isAtk && isAtk(m->chr, a)) : holdUnknown) { mask[p] = 1; ++k; }
    }
    return k;
}
// raise every masked recast to at least MV_PLAN_HOLD_S (the first time: save its value); release the ones no longer masked
static void MvPhRelease1(MvPlanHold* h, float* rec, int p, DWORD now);
static int MvPhApply(MvPlanHold* h, float* rec, int n, const uint8_t* mask, DWORD now) {
    int k = 0;
    if (n > MV_PLAN_N) n = MV_PLAN_N;
    h->n = n;
    for (int p = 0; p < n; ++p) {
        if (!mask[p]) { if (h->held[p]) MvPhRelease1(h, rec, p, now); continue; }
        if (!h->held[p]) { h->held[p] = 1; h->sv[p] = rec[p] > 0.f ? rec[p] : 0.f; h->t[p] = now; }
        if (!(rec[p] >= MV_PLAN_HOLD_S)) rec[p] = MV_PLAN_HOLD_S;
        ++k;
    }
    return k;
}
// back to what the native timer would show now: saved minus the time held, floor 0 (never higher than the current value)
static void MvPhRelease1(MvPlanHold* h, float* rec, int p, DWORD now) {
    float nat = h->sv[p] - (float)(now - h->t[p]) / 1000.f;
    if (nat < 0.f) nat = 0.f;
    if (rec && rec[p] > nat) rec[p] = nat;
    h->held[p] = 0;
}
static int MvPhReleaseAll(MvPlanHold* h, float* rec, DWORD now) {
    int k = 0;
    for (int p = 0; p < h->n && p < MV_PLAN_N; ++p) if (h->held[p]) { MvPhRelease1(h, rec, p, now); ++k; }
    return k;
}
static int MvPhAny(const MvPlanHold* h) { for (int p = 0; p < h->n && p < MV_PLAN_N; ++p) if (h->held[p]) return 1; return 0; }
