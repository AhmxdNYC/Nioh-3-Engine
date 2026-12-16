// force_lock.h - FrcClaim: one shared per-enemy "who currently owns this enemy's forced move" claim, used by every
// system that forces a move on an enemy (deflect_ai.h, reactions.h = punish, squad_rules.h, pressure.h, flank.h) so a
// lower-priority system can no longer silently force the SAME enemy a tick or two after a higher-priority system already
// claimed it. Built 2026-12-07 after FINDINGS "2026-12-05 21:53" (TB1-9): "only SQUAD rules ever fire a forced move even
// with REACT/PRESSURE/DEFLECT on - most likely a race with no shared lock, not those systems failing to trigger". Reading
// the five force paths confirms the race: reactions.h and squad_rules.h already shared a per-character cooldown table
// (g_rx_chr[].lastFire, via RxSlot/RxFire/SqForce), but deflect_ai.h, pressure.h and flank.h each call MV_FORCE directly
// with no knowledge of that table at all - so a lower-priority system can force an enemy a punish/squad rule just claimed,
// and nothing stops two systems from both wanting the same enemy in the same tick. This lock does not replace any
// system's own trigger conditions, cooldowns or target-picking - it only adds one more gate, checked right before the
// MV_FORCE call: "does a higher-or-equal priority system already own this enemy, and is that claim still active?".
//
// User-specified priority order (NEXT_SESSION_PROMPT 2026-12-07): deflect > punish (reactions) > squad > pressure > flank.
// Lower FRC_PRI_* number = higher priority. A system may still force an enemy that ONLY a lower-priority system (or nobody)
// currently owns; forcing always re-claims the enemy at the forcer's own priority for ClaimMs. Equal-priority systems
// (e.g. two squad rules in the same tick) are serialised by the claim exactly like SqForce's existing single-force-at-a-
// time rule, so no behaviour changes there - this generalises that rule across all five systems instead of just squad.
//
// Pure logic at the top (tests/force_lock_test.c, gcc -DRX_PURE_ONLY); game-side wrappers below RX_PURE_ONLY.
#pragma once
#include <stdint.h>

enum { FRC_PRI_DEFLECT = 0, FRC_PRI_PUNISH = 1, FRC_PRI_SQUAD = 2, FRC_PRI_PRESSURE = 3, FRC_PRI_FLANK = 4, FRC_PRI_N = 5 };
enum { FRC_LIST_N = 48 };
static const char* const kFrcPriName[FRC_PRI_N] = { "deflect", "punish", "squad", "pressure", "flank" };

// ---- pure logic ---------------------------------------------------------------------------------------------------------
typedef struct { uint64_t c; int pri; uint64_t until; } FrcEntry;
typedef struct { FrcEntry e[FRC_LIST_N]; int n; } FrcTable;

// find this character's slot, or claim a free one (pri FRC_PRI_N / until 0 = "nobody owns this yet")
static int FrcSlotPure(FrcTable* t, uint64_t c) {
    for (int i = 0; i < t->n; ++i) if (t->e[i].c == c) return i;
    if (t->n < FRC_LIST_N) { t->e[t->n].c = c; t->e[t->n].pri = FRC_PRI_N; t->e[t->n].until = 0; return t->n++; }
    int old = 0; for (int i = 1; i < t->n; ++i) if (t->e[i].until < t->e[old].until) old = i;   // table full (very crowded fight): evict the stalest claim
    t->e[old].c = c; t->e[old].pri = FRC_PRI_N; t->e[old].until = 0; return old;
}
// true if a higher-or-equal priority system currently owns this enemy and its claim has not expired yet
static int FrcOwnedPure(FrcTable* t, uint64_t c, int pri, uint64_t now) {
    const int s = FrcSlotPure(t, c);
    return t->e[s].until && now < t->e[s].until && t->e[s].pri <= pri;
}
// call once, right after a successful force, to claim the enemy for claimMs at this priority (always overwrites: a
// higher-priority claim always wins the slot; an equal-or-lower priority claim renewing itself also just overwrites)
static void FrcClaimPure(FrcTable* t, uint64_t c, int pri, uint64_t now, uint64_t claimMs) {
    const int s = FrcSlotPure(t, c); t->e[s].pri = pri; t->e[s].until = now + claimMs;
}

#ifndef RX_PURE_ONLY
// ---- RX_GAME_SIDE --------------------------------------------------------------------------------------------------------
#include "encounter_cfg.h"   // EcClamp

static int g_frc_claim_ms = 600;   // [ForceLock] ClaimMs: how long a successful force keeps "owning" the enemy against lower-or-equal priority systems
static volatile LONG g_frc_blocked[FRC_PRI_N];   // per-priority count of attempts refused because a higher-or-equal priority system already owns the enemy
static FrcTable g_frc_t;

static int (*g_frc_commit)(uint64_t c);   // 2026-12-13 [ForceLock] GrabCommit: set by readpunish.h; true while the enemy is inside a grab act (initiator / throw): NO system may force another move on it
static int FrcOwned(uint64_t c, int pri, DWORD now) {
    if (g_frc_commit && g_frc_commit(c)) { InterlockedIncrement(&g_frc_blocked[pri]); return 1; }
    if (FrcOwnedPure(&g_frc_t, c, pri, (uint64_t)now)) { InterlockedIncrement(&g_frc_blocked[pri]); return 1; }
    return 0;
}
static void FrcClaim(uint64_t c, int pri, DWORD now) { FrcClaimPure(&g_frc_t, c, pri, (uint64_t)now, (uint64_t)g_frc_claim_ms); }
static void FrcLoadIni(const char* ini) {
    g_frc_claim_ms = EcClamp((int)GetPrivateProfileIntA("ForceLock", "ClaimMs", 600, ini), 50, 5000);
    Log("FORCELOCK ini: ClaimMs %d (priority deflect > punish > squad > pressure > flank)", g_frc_claim_ms);
}
#endif  // RX_PURE_ONLY
