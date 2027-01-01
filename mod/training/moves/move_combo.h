// user 2026-12-25 14:3x v2: combo mode of Repeat move (why, and the script facts: move_repeat.h at MvCombo). Part of move_toggle.h,
// included by move_hooks.h before h_mvsel. Fight normally only (Stand still holds the AI, so there are no AI picks to follow).
//   MvComboArm    arm / clear the pieces for the boss whose repeat (g_rep_*) already has the head
//   MvComboPick   h_mvsel: the AI's own pick for that boss, before the ordinary repeat logic (1 = handled, *out = the answer)
//   MvComboTick   game-thread pump: follows what really plays, one summary line + on-screen check per round, the gap
#pragma once
#include "boss_combos.h"  // BossComboVerdict
static inline int MvRepStanding(uint32_t chr);  // drill.h: 1 = Stand still holds this boss
static inline int MvCmbAiHeld(uint32_t chr);    // move_combo_hold.h: 1 = the slot hold (Stand still / Training idle) keeps this boss's AI off
static inline int MvCmbTakeHold(uint32_t chr);  // training_ki_break.h: the session boss goes from the Idle hold to that slot hold (stands still all the time), 1 = done
static inline int MvCmbLiftHold(uint32_t chr);  // move_combo_hold.h: lifts that slot hold (his own AI runs), returns slot + 1, 0 = none
static inline void MvCmbRestoreHold(int slot1); // move_combo_hold.h: Stand still again for that slot (slot + 1)
// user 2026-12-25 16:01 ("I did the repeat on the 6 hit combo but only the 4 hit last part occurred"): Stand still (Shift + 1 at 16:01:02)
// held his AI, so the hand-over above forced the head 0x5604 as an ordinary repeat. Rodrigo's move file chains 0x5604 > 0x5605 by itself,
// but 0x5605 runs a second time only while transition condition 0x6C holds (t242 0x5605 > 0x5605 [0x6C], else t243 > 0x5606). Today's
// logs: all 31 of his own 0x5605 ran 1437-1750 ms (the loop), all 43 repeated ones 703-907 ms (one pass, 0x5606 picked ~730 ms in), so
// the middle piece lost its second pass and its hits. 0x6C is not set by a forced head: in his own play the head is plan 24 (act input
// 0x44, tree 0 weights 20/10), and 0x6C sits on many hold-to-continue transitions (players' too), so it is most likely 'the starting
// input is still held' - his AI holds it while plan 24 runs (inferred, not proven). A forced head can never give his own combo. So a
// combo under Stand still now lifts the hold while the combo repeats (his own AI picks plan 24 and plays every piece itself), keeps
// every other attack in rest (no MV_CMB_PASS release: he stays 'standing still' except for the combo), and gives the hold back when
// the repeat stops. Pressing Shift + 1 again while it runs is the user's choice: no second lift, the old head-only hand-over.
// user 2026-12-25 15:17 ("using the repeat after the 6 hit combo happened naturally and now he's doing nothing"): Shift + 1 Stand still at
// 15:17:09 held his AI (SUMPASSIVE ... AI held), Shift + 2 at 15:17:11 armed combo mode, which only follows his own AI picks: with the AI
// held there are none ('0 AI re-asks so far' for 45 s, no MOVE line after 0x2). Combo mode now never waits on a held AI (the ordinary
// repeat plays the head, see MvRepTick) and never holds him in rest longer than MV_CMB_PASS: his own pick then passes (he keeps fighting)
// and the combo is tried again at his next pick.
#define MV_CMB_PASS 3000        // ms waiting for the head before his other picks pass again
#define MV_CMB_REROLL 16        // AI re-asks per pick (MOVETOG reroll uses 8; a fresh plan of weight 300 among ~30 needs more)
#define MV_CMB_WAIT_SAY 8000    // ms waiting for his own start before the on-screen hint
#define MV_CMB_STUCK 20000      // ms a round may play before it is closed anyway
#define MV_CMB_SS_WAIT 5000     // Stand still round mode, AI-plan combos: ms his AI may run without starting the head before Stand still again
#define MV_CMB_SS_FORCE 250     // Stand still round mode, forced heads: ms with his AI on before the head is forced (the hold must be off first)
static int MvCmbIdx(const MvCombo* c, uint32_t a) { for (int k = 0; k < c->n; ++k) if (c->ids[k] == a) return k; return -1; }
static int MvCmbAtk(int i, uint32_t chr, uint32_t a) { return MvCmbIdx(&g_cmb[i], a) >= 0 || MvRepAtk(i, chr, a); }
// ---- user 2026-12-25 16:2x: plan-level start (move_plan_hold.h has the why) ----
#define MV_CMB_PLAN_WAIT 4000   // ms the other attack plans stay held while he has not started the head
#define MV_CMB_PLAN_FREE 2000   // then one free decision of his own (ends at his next plan change, at most this long), then held again
// the boss actor whose AI state is st (same ownership rules as MvBossChr), 0 = none
static uint64_t MvCmbActorOf(uint64_t st) {
    if (!st) return 0;
    const uint64_t me = PlayerChar();
    for (int i = 0; i < g_nsp; ++i) { const uint64_t a = g_sp_actor[i]; if (a && a != me && g_sp_chr[i] && ActorCtrl(a) == st) return a; }
    for (int s = 0; s < N3T_SLOTS; ++s) if (g_slot_native[s] && SlotAlive(s) && ActorCtrl(g_slot_act[s]) == st) return g_slot_act[s];
    if (g_tr.active && g_bm.active) { const uint64_t a = g_bm.actor ? g_bm.actor : ActorByHandle(g_bm.id); if (a && a != me && ActorCtrl(a) == st) return a; }
    return 0;
}
// his AI controller algo = [[actor+0x3B0]+0x50] (ai_decision_log.h / AiDecRead), 0 = unreadable
static uint64_t MvCmbAlgoOfActor(uint64_t a) {
    uint64_t ai = 0, algo = 0;
    if (!a || !Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 0x50, &algo)) return 0;
    return algo > 0x10000 && !(algo & 7) ? algo : 0;
}
static uint64_t MvCmbAlgo(uint64_t st) { return MvCmbAlgoOfActor(MvCmbActorOf(st)); }
// the per-plan recast floats and their count (ai_offsets.h AiOffPlans), 0 = none
static int MvCmbRecast(uint64_t algo, float** rec) {
    *rec = 0; int n = 0; const AiPlanOff* o = AiOffPlans();
    if (!o) return 0;  // not proven on this version: no plan is held, his picks are asked again
    __try {
        const uint64_t p = *(volatile uint64_t*)(algo + o->wait);
        n = *(volatile unsigned char*)(algo + o->count);
        if (!p || (p & 3) || p < 0x10000) n = 0; else *rec = (float*)(uintptr_t)p;
    } __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; *rec = 0; }
    return n;
}
static int MvCmbPlanNow(uint64_t algo) {
    int p = -1; const AiPlanOff* o = AiOffPlans();
    if (!o) return -1;
    __try { p = *(volatile short*)(algo + o->plan); } __except (EXCEPTION_EXECUTE_HANDLER) { p = -1; }
    return p;
}
// an attack plan for the hold: named fire attacks + combo pieces (some are kind 'M' in game data), else catalogue kind 'A' >= 0x4E20
static int MvCmbHoldAtk(uint32_t chr, uint32_t a) {
    for (int k = 0;; ++k) { const BossCombo* c = BossComboAt(chr, k); if (!c) break; for (int q = 0; q < c->n; ++q) if (c->ids[q] == a) return 1; }
    if (a < 0x4E20 || MvRest(chr, a)) return 0;
    const int k = N3MoveFind(chr, a);
    return k < 0 || kN3Moves[k].kind == 'A';
}
static void MvCmbPlanRelease(MvCombo* c, DWORD now) {
    if (!MvPhAny(&c->hold)) return;
    // only into the same, still live controller
    float* rec = 0; const uint64_t algo = c->st ? MvCmbAlgo(c->st) : 0;
    const int n = algo && algo == c->algo ? MvCmbRecast(algo, &rec) : 0;
    __try { MvPhReleaseAll(&c->hold, n > 0 && rec == c->rec ? rec : 0, now); } __except (EXCEPTION_EXECUTE_HANDLER) { memset(c->hold.held, 0, sizeof c->hold.held); }
}
// learn plan -> action from his own decisions: ActLogTick calls this for every boss every 40 ms (prevId != id = an action started)
static struct { uint64_t a; int plan; DWORD t; } g_pseen[16]; static int g_pseen_next;
static void MvPlanSeen(uint64_t a, uint32_t chr, uint64_t ai, uint32_t id, int started, DWORD now) {
    uint64_t algo = 0;
    if (!a || !chr || !ai || !Rd64(ai + 0x50, &algo) || algo < 0x10000 || (algo & 7)) return;
    const int plan = MvCmbPlanNow(algo);
    int i = 0; for (; i < 16 && g_pseen[i].a != a; ++i) {}
    if (i == 16) { i = g_pseen_next; g_pseen_next = (g_pseen_next + 1) % 16; g_pseen[i].a = a; g_pseen[i].plan = plan; g_pseen[i].t = 0; }
    if (plan != g_pseen[i].plan) { g_pseen[i].plan = plan; g_pseen[i].t = now ? now : 1; }
    if (started && plan >= 0 && plan < MV_PLAN_N && g_pseen[i].t && now - g_pseen[i].t <= MV_PLAN_LEARN_MS && id && id < 0xFFFF)
        MvPmLearn(MvPmFor(chr, 1), plan, id);
}
// every pump tick of a combo boss: hold the other attack plans while he has not started the head (phase 0) and every attack plan in
// the gap (phase 2); free while a round plays (his follow-up plans 21 / 22 must stay pickable)
static void MvCmbPlanTick(int i, MvCombo* c, uint32_t chr, DWORD now) {
    (void)i;
    if (c->force) return;
    const uint64_t algo = MvCmbAlgo(c->st);
    float* rec = 0; const int n = algo ? MvCmbRecast(algo, &rec) : 0;
    if (n <= 0 || !rec) { if (c->planOk) { c->planOk = 0; Log("COMBO chr %u %s: his AI plan timers are not readable now: head picks are asked again (old way)", chr, c->name); } return; }
    if (algo != c->algo || rec != c->rec) { memset(&c->hold, 0, sizeof c->hold); c->algo = algo; c->rec = rec; }  // a new boss life: nothing held there
    MvPlanMap* m = MvPmFor(chr, 1);
    if (c->headPlan < 0) {
        c->headPlan = MvPmPlanOf(m, c->ids[0]);
        if (c->headPlan >= 0) Log("COMBO chr %u %s: head 0x%X = his plan %d: while he has not started it, his other attack plans wait (their own recast timer held), so his own planner starts the head", chr, c->name, c->ids[0], c->headPlan);
        else if (!c->planSaid++) Log("COMBO chr %u %s: head 0x%X has no known plan yet (learned from his own picks): head picks are asked again (old way) until it is learned", chr, c->name, c->ids[0]);
    }
    if (c->headPlan < 0 || c->headPlan >= n) { c->planOk = 0; return; }
    c->planOk = 1;
    int want = 0, keep = -1;
    if (c->phase == 0) {
        if (!c->tHold) c->tHold = now ? now : 1;
        if (c->tRel) {
            const int p = MvCmbPlanNow(algo);
            if (now - c->tRel >= MV_CMB_PLAN_FREE || (p != c->relPlan && now - c->tRel > 100)) { c->tRel = 0; c->tHold = now ? now : 1; }
        } else if (now - c->tHold >= MV_CMB_PLAN_WAIT) {
            c->tRel = now ? now : 1; c->relPlan = MvCmbPlanNow(algo);
            if (c->relN++ < 20) Log("COMBO chr %u %s: no head plan %d after %d ms: one free decision of his own (he fights normally), then his other attack plans wait again", chr, c->name, c->headPlan, MV_CMB_PLAN_WAIT);
            if (c->relN == 1 && g_mv_say) g_mv_say("Combo: waiting for him to start it (he keeps fighting meanwhile)");
        }
        if (!c->tRel) { want = 1; keep = c->headPlan; }
    } else if (c->phase == 2) { want = 1; keep = -1; }
    uint8_t mask[MV_PLAN_N];
    __try {
        if (want) { MvPhMask(m, n, keep, 1, MvCmbHoldAtk, mask); MvPhApply(&c->hold, rec, n, mask, now); }
        else MvPhReleaseAll(&c->hold, rec, now);
    } __except (EXCEPTION_EXECUTE_HANDLER) { memset(c->hold.held, 0, sizeof c->hold.held); c->planOk = 0; }
}
static void MvComboClear(int i) {
    if (i < 0 || i >= MV_REP_MAX) return;
    InterlockedExchange(&g_cmb[i].on, 0);
    MvCmbPlanRelease(&g_cmb[i], GetTickCount());  // his held plan timers back to their own values
    g_cmb[i].n = 0; g_cmb[i].phase = 0; g_cmb[i].np = 0; g_cmb[i].planOk = 0;
    if (g_cmb[i].lift) { const int s1 = g_cmb[i].lift; g_cmb[i].lift = 0; MvCmbRestoreHold(s1); }  // Stand still comes back with the repeat off
    g_cmb[i].lifted = 0; g_cmb[i].ss = 0;
}
// pieces ids[0..n) (ids[0] = the head already armed in slot i), own = how long each ran in his own combos (0 = unknown), hits 0xFF = unknown
static int MvComboArm(int i, const uint32_t* ids, const DWORD* own, const uint8_t* hits, int n, int force, const char* name) {
    if (i < 0 || i >= MV_REP_MAX || n < 2 || (uint32_t)g_rep_id[i] != ids[0]) return 0;
    MvCombo* c = &g_cmb[i];
    InterlockedExchange(&c->on, 0);
    MvCmbPlanRelease(c, GetTickCount());  // a held hold of the previous combo ends first
    memset(&c->hold, 0, sizeof c->hold); c->headPlan = -1; c->planOk = 0; c->planSaid = 0; c->relN = 0; c->tHold = 0; c->tRel = 0; c->algo = 0; c->rec = 0;
    if (n > MV_CMB_MAX) n = MV_CMB_MAX;
    c->n = n; c->force = force;
    for (int k = 0; k < n; ++k) { c->ids[k] = ids[k]; c->own[k] = own ? own[k] : 0; c->hits[k] = hits ? hits[k] : 0xFF; }
    snprintf(c->name, sizeof c->name, "%s", name && name[0] ? name : "combo");
    const DWORD t = GetTickCount();
    c->phase = 0; c->tWant = t ? t : 1; c->tEnd = 0; c->t0 = 0; c->cur = 0; c->np = 0; c->headNative = 0; c->rerolls = 0; c->logn = 0; c->round = 0; c->heldSaid = 0; c->npass = 0;
    if (c->lift) { const int s1 = c->lift; c->lift = 0; MvCmbRestoreHold(s1); }  // a new combo: the old lift ends first
    c->lifted = 0; c->ss = 0;
    g_rep_npc[i] = 0;  // the older pick-substitution path (MvFollow) stays out of combo mode
    InterlockedExchange(&c->on, 1);
    char s[128]; size_t o = 0; s[0] = 0;
    for (int k = 0; k < n && o < sizeof s; ++k) o += (size_t)snprintf(s + o, sizeof s - o, "%s0x%X", k ? " > " : "", ids[k]);
    Log("COMBO chr %u ON: %s = %s (%d pieces). Head: %s; pieces: only the boss's own script choices pass, nothing forced mid-move; gap %d ms after",
        (uint32_t)g_rep_chr[i], c->name, s, n, force ? "forced from rest with his AI on (the move file plays every piece and its loops itself)" : "his own plan (his other attack plans wait until he starts it)", MvGapEff(i, (uint32_t)g_rep_chr[i]));
    return n;
}
static void MvComboReport(int i, uint32_t chr) {
    MvCombo* c = &g_cmb[i];
    if (!c->np) return;
    const LONG r = InterlockedIncrement(&c->round);
    char line[320]; size_t o = 0;
    o += (size_t)snprintf(line, sizeof line, "COMBO REPEAT chr %u #%ld %s: played", chr, r, c->name);
    for (int k = 0; k < c->np && o < sizeof line; ++k) o += (size_t)snprintf(line + o, sizeof line - o, "%s 0x%X (%lu ms)", k ? " >" : "", c->played[k], c->pms[k]);
    char verdict[64]; BossComboVerdict(c->ids, c->n, c->played, c->np, verdict, sizeof verdict);
    int hits = 0, unk = 0;
    for (int k = 0; k < c->np; ++k) { const int j = MvCmbIdx(c, c->played[k]); if (j < 0) continue; if (c->hits[j] == 0xFF) unk = 1; else hits += c->hits[j]; }
    // durations vs his own combos (the last piece: own = until he leaves it)
    int off = 0; char own[96]; size_t oo = 0; own[0] = 0;
    for (int k = 0; k < c->np; ++k) {
        const int j = MvCmbIdx(c, c->played[k]); const DWORD w = j >= 0 ? c->own[j] : 0;
        if (oo < sizeof own) oo += (size_t)snprintf(own + oo, sizeof own - oo, "%s%lu", k ? "/" : "", w);
        if (w && j < c->n - 1 && (c->pms[k] + w / 4 < w || c->pms[k] > w + w / 4)) off = 1;  // > 25 % off on a piece that hands over
    }
    if (o < sizeof line)
        snprintf(line + o, sizeof line - o, " = %s pieces, planned hits %d%s; his own combo ran %s ms%s; head %s, %d AI re-asks",
                 verdict, hits, unk ? "+" : "", own, off ? " (DIFFERS > 25 %)" : "", c->headNative ? "his own AI pick" : "forced from rest", c->rerolls);
    Log("%s", line);
    if (g_mv_say) g_mv_say("Combo %s%s", verdict, off ? " (timing differs)" : "");
    c->np = 0;
}
// the AI state of the boss's last pick is read every pump tick: what plays, the round end, the gap
static void MvComboTick(int i, DWORD now) {
    MvCombo* c = &g_cmb[i];
    if (!c->on || !c->st) return;
    const uint32_t chr = (uint32_t)g_rep_chr[i];
    if (!chr || MvBossChr(c->st) != chr) { c->st = 0; return; }
    const uint32_t cur = ActIdOf(c->st);
    if (cur == 0xFFFFFFFFu) return;
    if (c->phase == 2 && c->tEnd && now - c->tEnd >= (DWORD)MvGapEff(i, chr)) { c->phase = 0; c->tWant = now ? now : 1; c->rerolls = 0; c->headNative = 0; c->tHold = 0; c->tRel = 0; }
    MvCmbPlanTick(i, c, chr, now);  // user 2026-12-25 16:2x: plan-level start
    if (c->phase == 0 && c->tWant && now - c->tWant >= MV_CMB_WAIT_SAY && c->logn < 3) {
        ++c->logn; c->tWant = now ? now : 1;
        Log("COMBO chr %u %s: still waiting for his own start of 0x%X (%s; %d AI re-asks so far)", chr, c->name, c->ids[0], c->planOk ? "his other attack plans wait, he moves / picks it himself" : "no plan hold: head picks asked again", c->rerolls);
        if (g_mv_say) g_mv_say("Combo: waiting for him to start it himself (stay in range)");
    }
    // a head his AI never picks fresh (Rodrigo 0x5607: follow-up tree only): forced from rest like an ordinary repeat; its pieces are the
    // move file's automatic chain, so the game plays them by itself
    // Stand still round mode: never forced while his AI is still held (a held head cuts the middle piece); MvCmbSsTick lifts first
    if (c->ss && !c->lift) { /* the gap / not lifted yet */ }
    else if (c->force && c->phase == 0 && MvRest(chr, cur) && c->tWant && now - c->tWant >= (c->ss ? MV_CMB_SS_FORCE : 300) && !MvChasing(c->st)) {
        int ok = 1; __try { MV_FORCE(c->st, c->ids[0]); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
        c->headNative = 0; c->tWant = now ? now : 1;
        Log("COMBO chr %u %s: head 0x%X forced from rest (%s)", chr, c->name, c->ids[0], ok ? "ok" : "FAULTED");
    }
    if (cur == c->cur) {
        if (c->phase == 1 && c->t0 && now - c->t0 > MV_CMB_STUCK) { MvComboReport(i, chr); c->phase = 2; c->tEnd = now ? now : 1; }
        return;
    }
    if (c->np && c->played[c->np - 1] == c->cur && c->t0) c->pms[c->np - 1] = now - c->t0;  // the piece just left
    const int j = MvCmbIdx(c, cur);
    if (c->phase != 1 && j == 0) { c->phase = 1; c->np = 0; }
    if (c->phase == 1) {
        if (j >= 0 && c->np < MV_CMB_PLAYED) { c->played[c->np] = cur; c->pms[c->np] = 0; ++c->np; }
        else if (j < 0) { MvComboReport(i, chr); c->phase = 2; c->tEnd = now ? now : 1; }  // rest, a step, a reaction or another move: the round is over
    }
    c->cur = cur; c->t0 = now ? now : 1;
}
// user 2026-12-25 17:0x (option 2, 'we still need Stand still applied ... Stand still makes it more reliable'): Stand still round mode.
// Each round: at rest after the gap, his Stand still hold is lifted (his AI on), then the head starts (forced from rest for a combo the
// move file chains itself, his own plan for an AI-plan combo), every piece plays as his own; when the round ends (MvComboTick phase 2)
// Stand still is back for the gap, so he never walks / backs off between rounds. Shift + 1 by the user wins: Fight normally while held
// leaves this mode; Stand still while lifted takes the hold back for this round.
static uint64_t MvCmbStOf(uint32_t chr) {
    for (int s = 0; s < N3T_SLOTS; ++s) if (g_slot_chr[s] == chr && g_slot_act[s] && SlotAlive(s)) { const uint64_t st = ActorCtrl(g_slot_act[s]); if (st) return st; }
    return 0;
}
static void MvCmbSsTick(int i, DWORD now) {
    MvCombo* c = &g_cmb[i];
    const uint32_t chr = (uint32_t)g_rep_chr[i];
    if (!c->on || !c->ss || !chr) return;
    const int held = MvCmbAiHeld(chr);
    if (c->lift && held) {  // Stand still set again (Shift + 1) during a round: the hold is the user's, this round ends, the next one after the gap
        c->lift = 0; c->phase = 2; c->tEnd = now ? now : 1;
        Log("COMBO chr %u %s: Stand still set again by Shift + 1 during a round: the hold is yours, this round ends (next round after the gap)", chr, c->name);
        return;
    } else if (!c->lift && !held) {  // Shift + 1 to Fight normally in the gap: the ordinary combo mode from now on
        c->ss = 0; Log("COMBO chr %u %s: Fight normally set by Shift + 1: Stand still round mode ends (combo mode as in Fight normally)", chr, c->name);
        if (g_mv_say) g_mv_say("Combo: Fight normally (Stand still round mode off)");
        return;
    }
    if (!c->st || MvBossChr(c->st) != chr) { const uint64_t s = MvCmbStOf(chr); if (s) c->st = s; }
    if (!c->st) return;
    const uint32_t cur = ActIdOf(c->st);
    if (c->lift && c->phase == 2) {  // the round is over: Stand still for the gap
        const int s1 = c->lift; c->lift = 0; MvCmbRestoreHold(s1);
        if (c->logn++ < 40) Log("COMBO chr %u %s: round over: Stand still for the %d ms gap", chr, c->name, MvGapEff(i, chr));
        return;
    }
    if (c->lift && c->phase == 0 && !c->force && c->tWant && now - c->tWant >= MV_CMB_SS_WAIT) {  // AI-plan combo: he did not start it
        const int s1 = c->lift; c->lift = 0; MvCmbRestoreHold(s1);
        c->phase = 2; c->tEnd = now ? now : 1;
        if (c->logn++ < 40) Log("COMBO chr %u %s: no head 0x%X in %d ms with his AI on: Stand still again, tried again after the gap", chr, c->name, c->ids[0], MV_CMB_SS_WAIT);
        if (g_mv_say) g_mv_say("Combo: he did not start it, trying again");
        return;
    }
    if (!c->lift && held && c->phase == 0 && (cur == 2 || MvRest(chr, cur)) && !MvChasing(c->st)) {
        const int s1 = MvCmbLiftHold(chr);
        if (!s1) return;
        c->lift = s1; c->tWant = now ? now : 1; c->tHold = 0; c->tRel = 0; c->rerolls = 0; c->headNative = 0;
        if (c->logn++ < 40) Log("COMBO chr %u %s: round %ld: Stand still lifted for this round (slot %c, his AI on), head %s", chr, c->name, c->round + 1, 'A' + s1 - 1,
                                c->force ? "forced from rest in a moment" : "his own plan");
    }
}
static uint32_t MvCmbIdle(uint32_t chr, uint32_t raw) { (void)raw; const uint32_t r = MvIdleId(chr); return r ? r : 2; }  // his rest (0x2 when the catalogue has no row)
// h_mvsel: 1 = combo mode answered this pick (*out), 0 = not a combo boss (the ordinary repeat logic runs)
static int MvComboPick(uint64_t st, uint64_t tr, uint32_t raw, uint32_t* out) {
    if (raw == 0xFFFF || raw == 0xFFFFFFFFu) return 0;
    const uint32_t chr = MvBossChr(st); const int i = MvRepFind(chr);
    if (i < 0 || !g_cmb[i].on || !g_rep_id[i] || !MvRepLive(i) || MvRepStanding(chr)) return 0;
    MvCombo* c = &g_cmb[i];
    if (MvCmbAiHeld(chr)) {
        if (!c->ss) return 0;
        // Stand still round mode, held (the gap): his rest / steps pass, no attack (the ordinary repeat must not force the head into a held AI)
        c->st = st; g_rep_fst[i] = st;
        *out = MvCmbAtk(i, chr, raw) ? MvCmbIdle(chr, raw) : raw;
        return 1;
    }
    c->st = st; g_rep_fst[i] = st;
    if (N3MoveUnsafe(chr, raw) || N3MoveUnsafe(chr, ActIdOf(st))) return 0;  // death / reactions: always the game's own
    const uint32_t act = ActIdOf(st);
    const int ja = MvCmbIdx(c, act);
    *out = raw;
    if (c->phase == 1 && ja >= 0) {  // a piece plays: only his own script choices
        const uint32_t want = ja + 1 < c->n ? c->ids[ja + 1] : 0;
        if (raw == act || (want && raw == want)) return 1;  // the next piece, or the piece's own loop (0x5605 > 0x5605 while condition 108)
        if (!MvCmbAtk(i, chr, raw)) return 1;               // rest / a step: the piece ends by itself (the tick closes the round)
        if (!want) { *out = MvCmbIdle(chr, raw); return 1; }  // after the last piece: the gap, no new attack
        for (int k = 0; k < MV_CMB_REROLL; ++k) {           // a different follow-up: his AI is asked again (its own weighted choice)
            const uint32_t r = o_mvsel(st, tr); ++c->rerolls;
            if (r == want) { if (c->logn++ < 40) Log("COMBO chr %u %s: his follow-up pick 0x%X during 0x%X, asked again: 0x%X (his own choice, %d re-asks)", chr, c->name, raw, act, r, k + 1); *out = r; return 1; }
        }
        if (c->logn++ < 40) Log("COMBO chr %u %s: during 0x%X his AI only gave 0x%X, not 0x%X: the piece plays to its end (round may be short)", chr, c->name, act, raw, want);
        *out = MV_KEEP; return 1;
    }
    if (c->phase == 2) { if (MvCmbAtk(i, chr, raw)) *out = MvCmbIdle(chr, raw); return 1; }  // the gap: no attack, steps / turns pass
    // phase 0: waiting for the head
    if (raw == c->ids[0]) { c->headNative = 1; return 1; }
    if (c->planOk && !c->force) {  // user 2026-12-25 16:2x: the plan hold keeps his other attacks out at the plan level: every pick of his passes
        if (MvCmbAtk(i, chr, raw) && c->npass++ < 20)
            Log("COMBO chr %u %s: his own pick 0x%X passes while waiting for the head (%s)", chr, c->name, raw, c->tRel ? "his free decision" : "a plan not held yet: learned from now on");
        return 1;
    }
    if (!MvCmbAtk(i, chr, raw)) {
        if (c->force && MvRest(chr, act)) { c->headNative = 0; *out = c->ids[0]; return 1; }  // his AI never picks it fresh: forced from rest
        return 1;  // a step / walk: he moves into range on his own
    }
    if (!c->force)
        for (int k = 0; k < MV_CMB_REROLL; ++k) {
            const uint32_t r = o_mvsel(st, tr); ++c->rerolls;
            if (r == c->ids[0]) { c->headNative = 1; *out = r; if (c->logn++ < 40) Log("COMBO chr %u %s: his AI chose the head 0x%X itself (%d re-asks)", chr, c->name, r, k + 1); return 1; }
        }
    if (c->force && MvRest(chr, act)) { c->headNative = 0; *out = c->ids[0]; return 1; }
    if (c->lift) { *out = MvCmbIdle(chr, raw); return 1; }  // Stand still lifted for the combo: other attacks stay in rest (no stall release)
    {   // user 2026-12-25: never a stall: held in rest at most MV_CMB_PASS, then his own pick passes and the combo waits for his next pick
        const DWORD now = GetTickCount();
        if (!c->tWant) c->tWant = now ? now : 1;
        if (now - c->tWant >= MV_CMB_PASS) {
            if (c->npass++ < 20) Log("COMBO chr %u %s: no head 0x%X after %lu ms (%d AI re-asks): his own pick 0x%X passes, the combo is tried again at his next pick",
                chr, c->name, c->ids[0], (unsigned long)(now - c->tWant), c->rerolls, raw);
            *out = raw; return 1;
        }
    }
    *out = MvCmbIdle(chr, raw);  // another attack: held in rest until his AI picks the head (at most MV_CMB_PASS)
    return 1;
}
