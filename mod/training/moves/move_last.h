// 'Repeat last move' recorder (part of move_toggle.h, rewrite M8).
#pragma once
// human #68578 'Repeat last move' recorder (game thread, MvRepTick): per boss character the last ML_KEEP attacks it STARTED by itself. An
// attack start = the boss's current action (ActIdOf, native 358528) changes to a catalogued action >= 0x4E20 (or a low-id attack by move_last_rule.h, GitHub #126) that is not idle / init, not a
// twitch / link / movement (boss_moves.h kind T / L / M), not a boss-killing move and not the next piece of the attack that was playing
// (MvContinues: same chain link / motion family). Hit reactions, Ki break and status actions are < 0x4E20 and never recorded. While a
// repeat is armed for that boss nothing is recorded (the captured moves stay what the player saw).
#define ML_MAX 8
static struct { uint32_t chr, act, ids[ML_KEEP]; int n; DWORD t; uint32_t atk; DWORD tatk; int brk; } g_ml[ML_MAX];  // atk/tatk/brk: #122193 hand-over learning
static SRWLOCK g_ml_lock = SRWLOCK_INIT;
#include "../../common/move_last_rule.h"
// GitHub #126: ids below 0x4E20 count only by the data rule of move_last_rule.h (attack motion + attack facts): low-id attacks of bosses like
// Giant Toad 210803 are recorded, low-id steps / turns / guards / hit reactions are not.
static int MlAttack(uint32_t chr, uint32_t a) {
    if (a == 0xFFFF || a == 0xFFFFFFFFu) return 0;
    if (a >= 0x4E20) return 1;
    const int i = N3MoveFind(chr, a);
    return i >= 0 && N3LowIdAttack(kN3Moves[i].kind, MvMotion(chr, a), N3MoveFactFind(chr, a));
}
static void MlNote(uint32_t chr, uint32_t act, DWORD now) {
    if (!chr || act == 0xFFFF || act == 0xFFFFFFFFu) return;  // unreadable / transition frame
    int s = -1, old = 0;
    for (int k = 0; k < ML_MAX; ++k) { if (g_ml[k].chr == chr) { s = k; break; } if (now - g_ml[k].t > now - g_ml[old].t) old = k; }
    AcquireSRWLockExclusive(&g_ml_lock);
    if (s < 0) { for (int k = 0; k < ML_MAX && s < 0; ++k) if (!g_ml[k].chr) s = k; if (s < 0) s = old; memset(&g_ml[s], 0, sizeof g_ml[s]); g_ml[s].chr = chr; }
    const uint32_t prev = g_ml[s].act; g_ml[s].t = now ? now : 1;
    if (prev == act) { ReleaseSRWLockExclusive(&g_ml_lock); return; }
    g_ml[s].act = act;
    const int r = MvRepFind(chr), mi = MlAttack(chr, act) ? N3MoveFind(chr, act) : -1;
    int take = mi >= 0 && !(r >= 0 && g_rep_id[r]) && !N3MoveProtected(act) && !N3MoveUnsafe(chr, act) && !N3MoveTwitch(&kN3Moves[mi]);
    if (take && MvLastUnsafe(chr, act)) {
        if (MvLogGate(chr, act, 2)) Log("LASTMOVE chr %u skip capture 0x%X: unsafe leap/landing replay (#69187); native move unchanged", chr, act);
        take = 0;
    }
    if (take && MlAttack(chr, prev) && MvContinues(chr, prev, act)) take = 0;  // the running attack's next piece, not a new move
    // human #122193: the boss went from its last attack straight into this one (nothing but that attack's own pieces between): learn when
    const int nat = !(r >= 0 && g_rep_id[r]);
    uint32_t hid = 0; DWORD hms = 0;
    if (!MlAttack(chr, act)) g_ml[s].brk = 1;  // rest / step / reaction: not a direct chain
    else if (take || (nat && mi >= 0 && !(MlAttack(chr, prev) && MvContinues(chr, prev, act)))) {
        if (nat && g_ml[s].atk && !g_ml[s].brk) { hid = g_ml[s].atk; hms = now - g_ml[s].tatk; }
        g_ml[s].atk = act; g_ml[s].tatk = now ? now : 1; g_ml[s].brk = 0;
    }
    if (take) {
        for (int k = ML_KEEP - 1; k > 0; --k) g_ml[s].ids[k] = g_ml[s].ids[k - 1];
        g_ml[s].ids[0] = act; if (g_ml[s].n < ML_KEEP) ++g_ml[s].n;
    }
    ReleaseSRWLockExclusive(&g_ml_lock);
    if (hid) MvHandPut(chr, hid, hms);
    if (take && MvLogGate(chr, act, 4)) Log("LASTMOVE chr %u captured 0x%X \"%s\" (after 0x%X; last %d: 0x%X 0x%X 0x%X)", chr, act, kN3Moves[mi].label ? kN3Moves[mi].label : "", prev, g_ml[s].n,
                  g_ml[s].ids[0], g_ml[s].ids[1], g_ml[s].ids[2]);
}
static void MlActor(uint64_t a, uint32_t chr, uint64_t me, DWORD now) {
    if (!a || a == me || !chr) return;
    const uint64_t ctrl = ActorCtrl(a);
    if (ctrl) MlNote(chr, ActIdOf(ctrl), now);
}
static DWORD g_ml_tick;
static __attribute__((noinline)) void MvLastTick(void) {
    const DWORD now = GetTickCount(); if (now - g_ml_tick < 15) return; g_ml_tick = now;
    const uint64_t me = PlayerChar();
    for (int k = 0; k < g_nsp; ++k) MlActor(g_sp_actor[k], g_sp_chr[k], me, now);
    if (g_tr.active && g_bm.active) MlActor(g_bm.actor ? g_bm.actor : ActorByHandle(g_bm.id), g_tr.chr, me, now);
    // GitHub #92: a direct teleport's mission boss is a native slot, not a Training
    // summon and not the Boss Match actor. Record that boss too (skip one already watched).
    for (int s = 0; s < N3T_SLOTS; ++s) {
        if (!g_slot_act[s] || !g_slot_chr[s]) continue;
        int owned = 0;
        for (int k = 0; k < g_nsp; ++k) if (g_sp_actor[k] == g_slot_act[s]) owned = 1;
        if (!owned) MlActor(g_slot_act[s], g_slot_chr[s], me, now);
    }
}
// newest first: ids[0] = the last attack the boss started. Returns how many were captured (0..3).
N3T_API int Nioh3Training_GetLastMoves(uint32_t chr, uint32_t* ids, int cap) {
    int n = 0;
    AcquireSRWLockShared(&g_ml_lock);
    for (int k = 0; chr && k < ML_MAX; ++k) if (g_ml[k].chr == chr) { n = g_ml[k].n; for (int j = 0; ids && j < n && j < cap; ++j) ids[j] = g_ml[k].ids[j]; break; }
    ReleaseSRWLockShared(&g_ml_lock);
    return n < cap ? n : cap;
}
// 1..3 = this boss repeats its last 1 / 2 / 3 captured moves, 0 = not armed by 'Repeat last move'
N3T_API int Nioh3Training_GetRepeatLast(uint32_t chr) { const int i = MvRepFind(chr); return i >= 0 && MvRepLive(i) && g_rep_id[i] ? (int)g_rep_lastn[i] : 0; }
// n = 0 stops it; 1..3 arms a repeat of the last n captured attacks (fewer when fewer were captured). Returns the number armed, 0 = nothing
// captured yet / refused (stays off), -1 = stopped.
N3T_API int Nioh3Training_SetRepeatLast(uint32_t chr, int n) {
    if (n <= 0) {
        const int was = Nioh3Training_GetRepeatLast(chr);
        Log("LASTMOVE chr %u repeat OFF (was last %d)", chr, was);
        if (was) MvRepArm(chr, 0, 0, 0);
        return -1;
    }
    uint32_t ids[ML_KEEP] = {0}; const int have = Nioh3Training_GetLastMoves(chr, ids, ML_KEEP);
    if (n > ML_KEEP) n = ML_KEEP;
    if (n > have) n = have;
    if (n <= 0) { Log("LASTMOVE chr %u repeat refused: no attack captured yet (let the boss attack first)", chr); return 0; }
    uint32_t list[ML_KEEP]; int safe = 0;
    for (int k = n - 1; k >= 0; --k) {
        if (MvLastUnsafe(chr, ids[k])) {
            if (MvLogGate(chr, ids[k], 3)) Log("LASTMOVE chr %u skip 0x%X: unsafe captured replay (#69187)", chr, ids[k]);
            continue;
        }
        list[safe++] = ids[k];  // retain chronological order after skipping unsafe entries
    }
    if (!safe) { MvRepArm(chr, 0, 0, 0); Log("LASTMOVE chr %u repeat OFF: no safe captured move", chr); return 0; }
    n = safe;
    if (!MvRepArm(chr, list[0], 1, 0)) { Log("LASTMOVE chr %u repeat refused by the repeat table (first move 0x%X)", chr, list[0]); return 0; }
    const int i = MvRepFind(chr); if (i < 0) return 0;
    for (int k = 0; k < n; ++k) g_rep_list[i][k] = list[k];
    g_rep_li[i] = 0; g_rep_nlist[i] = n; InterlockedExchange(&g_rep_lastn[i], n);
    char t[48]; size_t o = 0; t[0] = 0;
    for (int k = 0; k < n && o < sizeof t; ++k) o += (size_t)snprintf(t + o, sizeof t - o, "%s0x%X", k ? " > " : "", list[k]);
    Log("LASTMOVE chr %u repeat ON: last %d move(s) %s (in the boss's order, then the %d ms gap)", chr, n, t, MvGapFor(chr));
    return n;
}
