// Move veto (part of move_toggle.h, rewrite M8): per-boss OFF list and which boss owns an AI state.
#pragma once
static uint32_t g_mv_block[64];
static volatile int g_mv_nblock;
static volatile LONG g_mv_vetoes, g_mv_rerolls;
static volatile LONG g_mv_hooked;
static SRWLOCK g_mv_legacy_lock = SRWLOCK_INIT;
static uint32_t g_mv_fallback = 2;
// 0 inherits legacy MoveBlock; 1 explicitly allows; 2 explicitly blocks.
#ifndef N3CAT_CAP
#define N3CAT_CAP N3_MOVE_COUNT  // tests: the generated table; training.c: the live catalogue capacity (move_catalog.h)
#endif
static volatile LONG g_mv_pref[N3CAT_CAP], g_mv_current_chr, g_mv_install_pending;
// ally #59523: a Boss Match ignores the saved Training vetoes / repeats / stance timer (1dbbaeb5), but a change made from the menu DURING the
// match applies to it. g_bm_gen counts Boss Match starts (BossMatchDefaults); a block / repeat / timer stamped with the current generation is live.
static volatile LONG g_bm_gen, g_mv_bmpref[N3CAT_CAP], g_mv_bmgen[N3CAT_CAP];
static int MvBossMatch(void) { return g_tr.active ? !g_tr.practice : NativeSlotsActive(); }
typedef uint32_t (*MvSelFn)(uint64_t, uint64_t);
typedef uint64_t (*MvComFn)(uint64_t, uint32_t, uint64_t, int, uint64_t);
static MvSelFn o_mvsel;
static MvComFn o_mvcom;
static uint32_t IhSelect(uint64_t st, uint32_t id);

static int MvBlocked(uint32_t chr, uint32_t id) {
    if (N3MoveProtected(id) || id == g_mv_fallback) return 0;
    int index = N3MoveFind(chr, id);
    if (MvBossMatch())  // saved Training vetoes do not alter Boss Matches; a block set during this match does (#59523)
        return index >= 0 && g_mv_bmgen[index] == g_bm_gen && g_mv_bmpref[index] == 2;
    if (index >= 0) {
        LONG pref = InterlockedCompareExchange(&g_mv_pref[index], 0, 0);
        if (pref) return pref == 2;
    }
    int blocked = 0;
    AcquireSRWLockShared(&g_mv_legacy_lock);
    for (int i = 0; i < g_mv_nblock; ++i) if (g_mv_block[i] == id) { blocked = 1; break; }
    ReleaseSRWLockShared(&g_mv_legacy_lock);
    return blocked;
}
static uint32_t MvBossChr(uint64_t st) {
    // Positive ownership check, not merely "not the player". Unknown ownership passes through.
    // bridge 12666: every spawned boss is matched by its own AI controller, so two bosses each use their own move list
    if (!st) return 0;
    uint64_t me = PlayerChar();
    for (int i = 0; i < g_nsp; ++i) {
        const uint64_t actor = g_sp_actor[i];
        if (!actor || actor == me || !g_sp_chr[i]) continue;
        if (ActorCtrl(actor) == st) return g_sp_chr[i];
    }
    for (int s = 0; s < N3T_SLOTS; ++s) {
        if (g_slot_native[s] && SlotAlive(s) && ActorCtrl(g_slot_act[s]) == st) return g_slot_chr[s];
    }
    if (!g_tr.active || !g_bm.active) return 0;
    const uint64_t actor = g_bm.actor ? g_bm.actor : ActorByHandle(g_bm.id);
    if (!actor || actor == me || ActorCtrl(actor) != st) return 0;
    return g_tr.chr;
}
