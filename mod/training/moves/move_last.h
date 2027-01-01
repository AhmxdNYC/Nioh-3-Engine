// 'Repeat last move' recorder (part of move_toggle.h, rewrite M8).
#pragma once
// human #68578 'Repeat last move' recorder (game thread, MvRepTick): per boss character the last ML_KEEP attacks it STARTED by itself. An
// attack start = the boss's current action (ActIdOf, native 358528) changes to a catalogued action >= 0x4E20 (or a low-id attack by move_last_rule.h, GitHub #126) that is not idle / init, not a
// twitch / link / movement (boss_moves.h kind T / L / M), not a boss-killing move and not the next piece of the attack that was playing
// (MvContinues: same chain link / motion family). Hit reactions, Ki break and status actions are < 0x4E20 and never recorded. While a
// repeat is armed for that boss nothing is recorded (the captured moves stay what the player saw).
#define ML_MAX 8
#include "move_chain_hist.h"
// pc/pcms/npc/tpc/pco: the combo of the last captured move (ids[0], its own next pieces straight after it, ms each ran)
static struct { uint32_t chr, act; DWORD tact; uint32_t ids[ML_KEEP]; int n; DWORD t; uint32_t atk; DWORD tatk; int brk;  // atk/tatk/brk: #122193 hand-over learning
                uint32_t pc[MV_PC_MAX]; DWORD pcms[MV_PC_MAX]; int npc; DWORD tpc; int pco;
                MchHist ch; } g_ml[ML_MAX];  // ch: the boss's last chains (move_chain_hist.h)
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
static DWORD MlRan(uint32_t chr, uint32_t act, DWORD now) {  // game thread, like MlNote
    for (int k = 0; chr && k < ML_MAX; ++k) if (g_ml[k].chr == chr) return g_ml[k].act == act && g_ml[k].tact ? now - g_ml[k].tact : 0;
    return 0;
}
static void MlNote(uint32_t chr, uint32_t act, DWORD now) {
    if (!chr || act == 0xFFFF || act == 0xFFFFFFFFu) return;  // unreadable / transition frame
    int s = -1, old = 0;
    for (int k = 0; k < ML_MAX; ++k) { if (g_ml[k].chr == chr) { s = k; break; } if (now - g_ml[k].t > now - g_ml[old].t) old = k; }
    AcquireSRWLockExclusive(&g_ml_lock);
    if (s < 0) { for (int k = 0; k < ML_MAX && s < 0; ++k) if (!g_ml[k].chr) s = k; if (s < 0) s = old; memset(&g_ml[s], 0, sizeof g_ml[s]); g_ml[s].chr = chr; }
    const uint32_t prev = g_ml[s].act; g_ml[s].t = now ? now : 1;
    if (prev == act) { ReleaseSRWLockExclusive(&g_ml_lock); return; }
    g_ml[s].act = act; g_ml[s].tact = now ? now : 1;
    const int r = MvRepFind(chr), mi = MlAttack(chr, act) ? N3MoveFind(chr, act) : -1;
    int take = mi >= 0 && !(r >= 0 && g_rep_id[r]) && !N3MoveProtected(act) && !N3MoveUnsafe(chr, act) && !N3MoveTwitch(&kN3Moves[mi]);
    if (take && MvLastUnsafe(chr, act)) {
        Log("LASTMOVE chr %u skip capture 0x%X: unsafe leap/landing replay (#69187); native move unchanged", chr, act);
        take = 0;
    }
    const int piece = take && MlAttack(chr, prev) && MvContinues(chr, prev, act);
    if (piece) take = 0;  // the running attack's next piece, not a new move
    // user 2026-12-25: the captured move's own pieces (combo) and how long each ran in the boss's own fight
    if (g_ml[s].pco && g_ml[s].npc > 0) {
        if (g_ml[s].pc[g_ml[s].npc - 1] == prev) g_ml[s].pcms[g_ml[s].npc - 1] = now - g_ml[s].tpc;
        if (piece && g_ml[s].pc[g_ml[s].npc - 1] == prev && g_ml[s].npc < MV_PC_MAX) { g_ml[s].pc[g_ml[s].npc++] = act; g_ml[s].tpc = now ? now : 1; }
        else g_ml[s].pco = 0;  // rest / step / reaction / another attack: the combo is complete
    }
    // human #122193: the boss went from its last attack straight into this one (nothing but that attack's own pieces between): learn when
    const int nat = !(r >= 0 && g_rep_id[r]);
    uint32_t hid = 0; DWORD hms = 0;
    if (!MlAttack(chr, act)) { g_ml[s].brk = 1; if (nat) MchBreak(&g_ml[s].ch); }  // rest / step / reaction: not a direct chain
    else if (take || (nat && mi >= 0 && !(MlAttack(chr, prev) && MvContinues(chr, prev, act)))) {
        if (nat && g_ml[s].atk && !g_ml[s].brk) { hid = g_ml[s].atk; hms = now - g_ml[s].tatk; }
        g_ml[s].atk = act; g_ml[s].tatk = now ? now : 1; g_ml[s].brk = 0;
    }
    if (take) {
        {   // user 2026-12-25: keep the finished attack's pieces with its chain, then add this attack to the boss's chain history
            uint32_t ms32[MV_PC_MAX]; for (int k = 0; k < g_ml[s].npc && k < MV_PC_MAX; ++k) ms32[k] = (uint32_t)g_ml[s].pcms[k];
            MchPieces(&g_ml[s].ch, g_ml[s].pc, ms32, g_ml[s].npc);
            MchHead(&g_ml[s].ch, act, (uint32_t)now);
        }
        for (int k = ML_KEEP - 1; k > 0; --k) g_ml[s].ids[k] = g_ml[s].ids[k - 1];
        g_ml[s].ids[0] = act; if (g_ml[s].n < ML_KEEP) ++g_ml[s].n;
        g_ml[s].pc[0] = act; g_ml[s].pcms[0] = 0; g_ml[s].npc = 1; g_ml[s].tpc = now ? now : 1; g_ml[s].pco = 1;
    }
    ReleaseSRWLockExclusive(&g_ml_lock);
    if (hid) MvHandPut(chr, hid, hms);
    if (take) Log("LASTMOVE chr %u captured 0x%X \"%s\" (after 0x%X; last %d: 0x%X 0x%X 0x%X)", chr, act, kN3Moves[mi].label ? kN3Moves[mi].label : "", prev, g_ml[s].n,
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
// user 2026-12-25: the pieces the boss chained straight after head (head first) and the ms each ran; 0 = no combo recorded for it
static int MlCombo(uint32_t chr, uint32_t head, uint32_t* ids, DWORD* ms, int cap) {
    int n = 0;
    AcquireSRWLockShared(&g_ml_lock);
    for (int k = 0; chr && k < ML_MAX; ++k) if (g_ml[k].chr == chr) {
        if (g_ml[k].npc > 1 && g_ml[k].pc[0] == head && g_ml[k].ids[0] == head) {
            n = g_ml[k].npc < cap ? g_ml[k].npc : cap;
            for (int j = 0; j < n; ++j) { ids[j] = g_ml[k].pc[j]; ms[j] = g_ml[k].pcms[j]; }
        }
        break;
    }
    ReleaseSRWLockShared(&g_ml_lock);
    return n > 1 ? n : 0;
}
// user 2026-12-25: arm combo mode for one attack's recorded pieces (pc[0] = the head). Returns the pieces armed (0 / 1 = no combo).
static int MlArmPieces(int i, uint32_t chr, uint32_t* pc, DWORD* ms, int np, char* name, int ncap) {
    for (int k = 1; k < np; ++k) if (MvLastUnsafe(chr, pc[k]) || N3MoveProtected(pc[k])) { np = k; break; }
    if (np <= 1) return np;
    char c[96]; size_t q = 0; c[0] = 0;
    for (int k = 0; k < np && q < sizeof c; ++k) q += (size_t)snprintf(c + q, sizeof c - q, "%s0x%X (%lu ms)", k ? " > " : "", pc[k], ms[k]);
    Log("LASTMOVE chr %u repeat ON: whole combo %s (%d pieces, as the boss chained them)", chr, c, np);
    // user 2026-12-25 v2: combo mode (his own AI picks only, move_combo.h); a known combo gets its name / hits / force flag
    const BossCombo* bc = BossComboMatch(chr, pc, np);
    uint8_t hits[MV_PC_MAX]; for (int k = 0; k < MV_PC_MAX; ++k) hits[k] = bc && k < bc->n ? bc->hits[k] : 0xFF;
    MvComboArm(i, pc, ms, hits, np, bc ? BossComboForce(bc) : 0, bc ? bc->name : "captured combo");
    if (name && ncap > 0) snprintf(name, (size_t)ncap, "%s", bc ? bc->name : "his combo");
    return np;
}
// 1..3 = this boss repeats its last 1 / 2 / 3 captured moves, 0 = not armed by 'Repeat last move'
// (a chain of more than 3 attacks armed by Shift + 2 reads 3 here: the menu row only knows Off / Last move / Last 2 / Last 3)
N3T_API int Nioh3Training_GetRepeatLast(uint32_t chr) {
    const int i = MvRepFind(chr); const int v = i >= 0 && MvRepLive(i) && g_rep_id[i] ? (int)g_rep_lastn[i] : 0;
    return v > ML_KEEP ? ML_KEEP : v;
}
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
            Log("LASTMOVE chr %u skip 0x%X: unsafe captured replay (#69187)", chr, ids[k]);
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
    if (n == 1) {  // user 2026-12-25: one move = the whole combo the boss did with it
        uint32_t pc[MV_PC_MAX]; DWORD ms[MV_PC_MAX]; const int np = MlCombo(chr, list[0], pc, ms, MV_PC_MAX);
        MlArmPieces(i, chr, pc, ms, np, 0, 0);
    }
    char t[48]; size_t o = 0; t[0] = 0;
    for (int k = 0; k < n && o < sizeof t; ++k) o += (size_t)snprintf(t + o, sizeof t - o, "%s0x%X", k ? " > " : "", list[k]);
    Log("LASTMOVE chr %u repeat ON: last %d move(s) %s (in the boss's order, then the %d ms gap)", chr, n, t, MvGapFor(chr));
    return n;
}

// user 2026-12-25 (Rodrigo live 17:39, see move_chain_hist.h): Shift + 2 arms the boss's whole last CHAIN (the attacks he started back
// to back by himself: one attack = that attack with its own pieces = combo mode; several = played in his order, then the gap). back 0 =
// the newest chain, 1 = the one before it (Shift + 2 pressed again within 2 s), ... Returns the attacks armed, 0 = none recorded / refused.
// desc gets what was armed (a known combo's name or the ids), ago the ms from the chain's start to now.
static int Nioh3Training_SetRepeatChain(uint32_t chr, int back, char* desc, int dcap, DWORD* ago) {
    if (desc && dcap > 0) desc[0] = 0;
    if (ago) *ago = 0;
    MchChain c; int have = 0; uint32_t lpc[MV_PC_MAX]; DWORD lms[MV_PC_MAX]; int lnp = 0;
    AcquireSRWLockShared(&g_ml_lock);
    for (int k = 0; chr && k < ML_MAX; ++k) if (g_ml[k].chr == chr) {
        const MchChain* p = MchGet(&g_ml[k].ch, back);
        if (p) { c = *p; have = 1; }
        break;
    }
    ReleaseSRWLockShared(&g_ml_lock);
    if (!have) { Log("LASTMOVE chr %u chain %d refused: not recorded (%s)", chr, back, back ? "no older chain" : "let the boss attack first"); return 0; }
    if (c.nh == 1 && back == 0) lnp = MlCombo(chr, c.head[0], lpc, lms, MV_PC_MAX);  // the newest attack's pieces, still growing
    if (!lnp && c.nh == 1 && c.npc > 1) { lnp = c.npc < MV_PC_MAX ? c.npc : MV_PC_MAX; for (int k = 0; k < lnp; ++k) { lpc[k] = c.pc[k]; lms[k] = c.pcms[k]; } }
    uint32_t list[MV_CHAIN_MAX]; int n = 0;
    for (int k = 0; k < c.nh && n < MV_CHAIN_MAX; ++k) {
        if (MvLastUnsafe(chr, c.head[k])) { Log("LASTMOVE chr %u chain skip 0x%X: unsafe captured replay (#69187)", chr, c.head[k]); continue; }
        list[n++] = c.head[k];
    }
    if (!n) { Log("LASTMOVE chr %u chain %d refused: no safe attack in it", chr, back); return 0; }
    if (Nioh3Training_GetRepeatLast(chr)) MvRepArm(chr, 0, 0, 0);  // re-arm (Shift + 2 again = the chain before): the old repeat and combo end first
    if (!MvRepArm(chr, list[0], 1, 0)) { Log("LASTMOVE chr %u chain refused by the repeat table (first move 0x%X)", chr, list[0]); return 0; }
    const int i = MvRepFind(chr); if (i < 0) return 0;
    for (int k = 0; k < n; ++k) g_rep_list[i][k] = list[k];
    g_rep_li[i] = 0; g_rep_nlist[i] = n; InterlockedExchange(&g_rep_lastn[i], n);
    char name[48]; name[0] = 0;
    const int np = n == 1 ? MlArmPieces(i, chr, lpc, lms, lnp, name, sizeof name) : 0;
    char t[96]; size_t o = 0; t[0] = 0;
    if (np > 1) for (int k = 0; k < np && o < sizeof t; ++k) o += (size_t)snprintf(t + o, sizeof t - o, "%s0x%X", k ? " > " : "", lpc[k]);
    else for (int k = 0; k < n && o < sizeof t; ++k) o += (size_t)snprintf(t + o, sizeof t - o, "%s0x%X", k ? " > " : "", list[k]);
    const DWORD now = GetTickCount(), dt = now - (DWORD)c.t0;
    SYSTEMTIME st; GetLocalTime(&st);
    const long sec = (long)st.wHour * 3600 + st.wMinute * 60 + st.wSecond - (long)(dt / 1000); const long s0 = (sec % 86400 + 86400) % 86400;
    Log("LASTMOVE: chr %u armed %s (his %s chain at %02ld:%02ld:%02ld, %lu ms before the press; %d attack(s)%s%s)", chr, t, back ? "earlier" : "last",
        s0 / 3600, s0 / 60 % 60, s0 % 60, dt, n, np > 1 ? ", combo " : "", np > 1 ? name : "");
    if (desc && dcap > 0) {
        if (np > 1) snprintf(desc, (size_t)dcap, "%s (%s)", name, t);
        else if (n == 1) snprintf(desc, (size_t)dcap, "0x%X", list[0]);
        else snprintf(desc, (size_t)dcap, "%d attacks: %s", n, t);
    }
    if (ago) *ago = dt;
    return n;
}
