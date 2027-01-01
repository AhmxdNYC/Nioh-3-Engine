// Repeat move / sequence repeat pick logic (part of move_toggle.h, rewrite M8).
#pragma once
// bridge 12953: Repeat move (SF6-style). Per boss character one repeated action: every time that boss's AI picks its next catalogued
// move, the pick becomes the repeated one (overrides Idle stance and OFF switches for that one id). RepeatGapMs (ini [Training]) > 0 lets
// the AI's own pick through until that many ms passed since the last repeat. Only ordinary catalogued attacks (id >= 0x4E20)
// plus the idle pick (0x2) are replaced, so reactions, Ki break and status actions still play natively.
#define MV_REP_MAX 8
static volatile LONG g_rep_chr[MV_REP_MAX], g_rep_id[MV_REP_MAX], g_rep_count[MV_REP_MAX], g_rep_bmgen[MV_REP_MAX]; static DWORD g_rep_last[MV_REP_MAX], g_rep_end[MV_REP_MAX];
static volatile LONG g_rep_gaps, g_rep_lowlog; static uint64_t g_rep_st[MV_REP_MAX];
static DWORD g_rep_gap_logged[MV_REP_MAX];
static int MvGapLog(int i, uint32_t pick) {
    // Idle -> idle changes nothing. Log at most one actual veto per gap.
    if (pick == 2 || g_rep_gap_logged[i] == g_rep_end[i]) return 0;
    g_rep_gap_logged[i] = g_rep_end[i];
    return InterlockedIncrement(&g_rep_gaps) <= 500;
}
// bridge 12958: delay between repeats (Training menu slider on the move page, [Training] RepeatGapMs, default 2000; user 2026-12-25, was 1000). Measured from the end of the
// repeated move (the boss's first new pick after it); until it has passed the boss is given its idle (0x2) instead of the AI's own attack.
static volatile int g_cfg_rep_gap = 1000;  // until MvLoadPrefs reads [Training] RepeatGapMs (default 2000 there; offline tests assume 1000 here)
#define MV_REP_GAP_MAX 10000
// human #122193: 'Between moves' for Repeat last 2 / 3: 1 = Flow (the next captured move starts where the boss chains attacks itself,
// #122170), 0 = Pause (each move plays out to idle first, the old behaviour). Global, [Training] RepeatFlow, default 1.
static volatile int g_cfg_rep_flow = 1;
// human 2026-12-10 [Debug] RepeatProbe 1 (default 0, log only): REPPROBE lines for every boss with a repeat on: each action change with how long
// the previous action ran, idle time between moves, every AI pick and what the repeat made of it, and why Stand still Flow did not hand over.
static int g_cfg_rp; static volatile LONG g_rp_lines;
static int RpOk(void) { return g_cfg_rp && InterlockedIncrement(&g_rp_lines) <= 20000; }
// human #122193: Stand still has the AI off, so no AI pick marks the hand-over point. Learned instead, per boss character and attack: how
// long the attack ran before the boss itself went straight into another attack (no rest / step / reaction between). Fed by the move
// recorder (MlNote, the boss's own fights) and by Fight-normally hand-overs (MvRepeatPick). The drill forces the next member at that time.
#define MV_HAND_MAX 128
static struct { uint32_t chr, id; DWORD ms; } g_hand[MV_HAND_MAX]; static int g_hand_next;
static DWORD MvHandGet(uint32_t chr, uint32_t id) { for (int k = 0; chr && k < MV_HAND_MAX; ++k) if (g_hand[k].chr == chr && g_hand[k].id == id) return g_hand[k].ms; return 0; }
static void MvHandPut(uint32_t chr, uint32_t id, DWORD ms) {
    if (!chr || !id || ms < 300 || ms > 15000) return;  // a start-of-move pick (< MV_HAND_MIN_MS) or a stalled move is not a hand-over
    int f = -1;
    for (int k = 0; k < MV_HAND_MAX && f < 0; ++k) if (g_hand[k].chr == chr && g_hand[k].id == id) f = k;
    if (f < 0) { f = g_hand_next; g_hand_next = (g_hand_next + 1) % MV_HAND_MAX; g_hand[f].chr = chr; g_hand[f].id = id; g_hand[f].ms = ms; }
    else if (ms < g_hand[f].ms) g_hand[f].ms = ms;  // earliest seen chain point
    else return;
    Log("HANDOVER chr %u 0x%X: the boss chains into its next attack %lu ms in (learned, used by Stand still Flow)", chr, id, ms);
}
// user #14309 / #14336: 'Gap between repeats' is per boss (Boss X page). Per character id (the repeat table is per character too); a boss with
// no entry uses RepeatGapMs. Saved as [Moves.<chr>] RepeatGapMs, loaded with the move switches (MvLoadPrefs).
#define MV_GAP_MAX 32
static volatile LONG g_gap_chr[MV_GAP_MAX], g_gap_ms[MV_GAP_MAX];
static int MvGapFor(uint32_t chr) {
    for (int i = 0; chr && i < MV_GAP_MAX; ++i) if ((uint32_t)g_gap_chr[i] == chr) return (int)g_gap_ms[i];
    return g_cfg_rep_gap;
}
static int MvGapPut(uint32_t chr, int ms) {
    int f = -1;
    for (int i = 0; i < MV_GAP_MAX; ++i) { if ((uint32_t)g_gap_chr[i] == chr) { f = i; break; } if (f < 0 && !g_gap_chr[i]) f = i; }
    if (f < 0 || !chr) return 0;
    InterlockedExchange(&g_gap_ms[f], ms); InterlockedExchange(&g_gap_chr[f], (LONG)chr);
    return 1;
}
// user #13787 'Boss aggro on me' (aggro.h): AI states of bosses that are farther from the player than AggroRangeCm while aggro is ON.
// Their own AI picks pass (the boss walks / closes in natively) and no repeat is forced from range; the drill resumes once close.
#ifndef MV_CHASE_MAX
#define MV_CHASE_MAX 3  // training.c: one per Training boss (N3T_SLOTS + 1)
#endif
static volatile uint64_t g_mv_chase[MV_CHASE_MAX];
static int MvChasing(uint64_t st) { for (int i = 0; st && i < MV_CHASE_MAX; ++i) if (g_mv_chase[i] == st) return 1; return 0; }
static int MvRepFind(uint32_t chr) { for (int i = 0; i < MV_REP_MAX; ++i) if (chr && (uint32_t)g_rep_chr[i] == chr) return i; return -1; }
static int MvRepLive(int i) { return !MvBossMatch() || g_rep_bmgen[i] == g_bm_gen; }  // #59523: in a Boss Match only a repeat armed during it
static uint32_t MvRepeatId(uint32_t chr) { int i = MvRepFind(chr); return i >= 0 && MvRepLive(i) ? (uint32_t)g_rep_id[i] : 0; }
// human #68578 (Discord request) 'Repeat last move': a repeat armed from the boss's own last 2 / 3 attacks plays them in the order the boss did
// them (A, B, C, A, B, C ...). g_rep_id is the member playing now; each round start (select hook pick, MvRepTick force, drill force) takes the
// next one. Between members of one cycle there is no gap, the boss's gap comes after the last member. nlist < 2 = an ordinary single repeat.
#define ML_KEEP 3
#define MV_CHAIN_MAX 6  // user 2026-12-25: Shift + 2 arms the boss's whole last chain (up to 6 attacks, move_chain_hist.h)
static uint32_t g_rep_list[MV_REP_MAX][MV_CHAIN_MAX]; static int g_rep_nlist[MV_REP_MAX], g_rep_li[MV_REP_MAX];
static volatile LONG g_rep_lastn[MV_REP_MAX];  // 1..3 = armed by 'Repeat last move' (menu shows that mode), 0 = armed by a move row
// user 2026-12-25 (Rodrigo 478923, live 13:59: own 0x55F0 > 0x55F1 > 0x55F2 = 6 hits, repeat played 0x55F0 alone or 0x55F0 > 0x55F2):
// 'Repeat last move' (one move) also records the pieces the boss chained straight after that move in its own fight (move_last.h MlNote)
// and how long each piece ran there. A forced head has no AI plan behind it, so the game's own pick at a piece's end is idle 0x2 or a
// later piece; MvFollow then gives the next recorded piece instead (only once the piece has run as long as in the boss's own combo).
#define MV_PC_MAX 6
#define MV_PC_SLACK_MS 50
#define MV_PC_EARLY_MS 300  // a next-piece pick this much sooner than in the boss's own combo waits
static uint32_t g_rep_pc[MV_REP_MAX][MV_PC_MAX]; static DWORD g_rep_pcms[MV_REP_MAX][MV_PC_MAX]; static int g_rep_npc[MV_REP_MAX];
static int MvPcIndex(int i, uint32_t act) { for (int k = 0; k < g_rep_npc[i]; ++k) if (g_rep_pc[i][k] == act) return k; return -1; }
// user 2026-12-25 14:3x v2 ("it should ONLY do exactly what happened during regular gameplay"): combo mode, see move_combo.h.
// Rodrigo's boss AI script (plan table /9A/DF58.., move file /C8/4046..) shows two kinds of combo:
//  - automatic: the move file chains the pieces itself (transition input 0xFFFF): 0x5604 > 0x5605 (> 0x5605 again while condition 108) >
//    0x5606, 0x5607 > 0x5608 > 0x5609, 0x61A8 > 0x1911 (condition 19). The game plays them by itself once the head plays.
//  - AI follow-ups: the head is a fresh plan (tree 0, e.g. plan 20 = 0x55F0) and each next piece is the AI's follow-up plan (tree 2: plan 21
//    0x55F1, plan 22 0x55F2, group 6), started through the move file's input transition of the running piece (0x55F0 input 0x43 -> 0x55F1).
//    The follow-up tree only answers when the AI itself is running the head's plan: live 13:59 his own 0x55F0 logged AIDEC plan 20 then
//    plan 21 50 ms before 0x55F1 (hand-over at 1891 ms); every repeat that FORCED 0x55F0 logged no plan 20 / 21 and the head ran 4172 ms
//    into idle. So combo mode never forces a head the AI can pick itself: at the AI's own pick it asks the AI again (the existing MOVETOG
//    reroll: o_mvsel once more, its own weighted choice) until the AI itself chooses the head, and inside a piece it only lets the AI's
//    own script choices through (the next piece, a piece's own loop); a different follow-up is asked again the same way. Nothing is timed,
//    blended or forced mid-move. A head the AI never picks fresh (0x5607: tree 2 only) is forced from rest like a normal repeat (its
//    pieces are automatic, so the game still plays them itself).
#define MV_CMB_MAX 6
#define MV_CMB_PLAYED 8
#include "move_plan_hold.h"  // user 2026-12-25 16:2x: the head starts as his own plan (other attack plans held), see that file
typedef struct {
    volatile LONG on;
    int n, force;                       // pieces; 1 = force the head from rest (the AI never picks it fresh)
    uint32_t ids[MV_CMB_MAX]; DWORD own[MV_CMB_MAX]; uint8_t hits[MV_CMB_MAX];
    char name[48];
    int phase;                          // 0 = waiting for the head, 1 = playing, 2 = gap after it
    DWORD tWant, tEnd, t0;              // phase 0 since / phase 2 since / current action since
    uint32_t cur; uint64_t st;          // last action read / the boss's AI state (from its picks)
    uint32_t played[MV_CMB_PLAYED]; DWORD pms[MV_CMB_PLAYED]; int np;
    int headNative, rerolls, logn;      // this round: head chosen by the AI itself; AI re-asks used this round
    int heldSaid, npass;                // user 2026-12-25: Stand still hold said once; picks passed by the stall guard
    int lift, lifted;                   // user 2026-12-25 16:0x: slot + 1 whose Stand still hold this combo lifted (his own AI plays it); lifted once per arm
    int ss;                             // user 2026-12-25 17:0x: Stand still round mode: AI on for each round only, Stand still in the gap (move_combo.h MvCmbSsTick)
    LONG round;
    // user 2026-12-25 16:2x: plan-level start (move_plan_hold.h)
    int headPlan, planOk, planSaid, relN; // head's plan (-1 = not known), 1 = plan hold works for this boss, log counters
    DWORD tHold, tRel; int relPlan;      // waiting with the hold since / one free decision since (and the plan then)
    uint64_t algo; float* rec;           // his AI controller and its recast timers (the hold writes there)
    MvPlanHold hold;
} MvCombo;
static MvCombo g_cmb[MV_REP_MAX];
static void (*g_mv_say)(const char* fmt, ...);  // boss_hotkeys_game.h sets it to BhkSay (on-screen line); 0 in the offline harnesses
// #69187: captured attacks are not necessarily safe to force out of context.
// pc2 #247: Yoritomo's leap/landing family led to native 4E3B death picks in Fight.
// Quarantine this family for Repeat-last; native AI and explicit sequence drills
// retain their existing handling. Do not add these to N3MoveUnsafe: that would
// reject the native landing continuation while a naturally chosen leap plays.
static int MvLastUnsafe(uint32_t chr, uint32_t id) {
    return N3MoveUnsafe(chr, id) || (chr == 16102u &&
        (id == 0x4E7Bu || id == 0x4EA6u || id == 0x4EA7u || id == 0x4E7Cu));
}
static int MvRepArm(uint32_t chr, uint32_t id, int on, int seq);
static uint32_t MvRepNext(int i) {
    const int n = g_rep_nlist[i];
    if (n < 2) return (uint32_t)g_rep_id[i];
    const uint32_t id = g_rep_list[i][g_rep_li[i] % n];
    g_rep_li[i] = (g_rep_li[i] + 1) % n;
    InterlockedExchange(&g_rep_id[i], (LONG)id);
    return id;
}
static int MvGapFor(uint32_t chr);
static int MvGapEff(int i, uint32_t chr) { return i >= 0 && g_rep_nlist[i] >= 2 && g_rep_li[i] != 0 ? 0 : MvGapFor(chr); }
static inline uint32_t MvRepNextChr(uint32_t chr, uint32_t id) { const int i = MvRepFind(chr); return i >= 0 && MvRepLive(i) && g_rep_id[i] ? MvRepNext(i) : id; }
static inline int MvGapEffChr(uint32_t chr) { return MvGapEff(MvRepFind(chr), chr); }
// user #14423: 'Sequences' repeat (Boss moves > Sequences). The old path repeated only the chain's first move: the select hook runs at the
// boss's decision points (end of each action, many calls per frame in idle), so 'first pick after a repeat = the move finished' turned the
// pick at the end of the head into the gap's idle 0x2 (live 22:17:46-22:18:33: 0x4E7B -> 0x2 instead of its link 0x4EA7) and once the gap
// passed every AI pick (0x4E30, 0x4E55, 0x4E6E ...) became the head again, about every 0.5 s. Sequence mode forces ONLY the head, then
// follows the real action (ActIdOf) and never overrides a pick while the chain advances: while the action is a chain member (head + its
// +0xE0 next-action links, mod/common/boss_sequences.h) or the boss carries on with its own follow-up (0x4EA7 > 0x4E7C > 0x18D1), the game's
// own pick passes. The sequence counts as ended when the boss is back in idle 0x2; the gap starts then, and only after it is the head
// picked / forced again (MvRepTick).
#include "../../common/boss_sequences.h"
#define MV_SEQ_MAX 8
static volatile LONG g_rep_seq[MV_REP_MAX];          // 1 = repeat the whole chain from g_rep_id
static uint32_t g_rep_chain[MV_REP_MAX][MV_SEQ_MAX]; static int g_rep_nchain[MV_REP_MAX];
static int g_rep_phase[MV_REP_MAX];                  // sequence mode: 0 ended / gap, 1 head requested, 2 chain playing, 3 own follow-up
static uint32_t g_rep_cur[MV_REP_MAX];               // last action seen while the sequence runs (log once per action)
#ifndef MV_FORCE
#define MV_FORCE(st, id) ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))((st), (uint64_t)(id), 0, 0.0f)
#endif
// user #14546: runs right before the sequence head is forced (training.c: aggro.h AgSeqFace, a Stand-still boss with aggro ON turns to the player)
#ifndef MV_PREFORCE
#define MV_PREFORCE(st) ((void)0)
#endif
static const N3Next* MvSeqLink(uint32_t chr, uint32_t id) { for (int i = 0; i < N3_NEXT_COUNT; ++i) if (kN3Next[i].chr == chr && kN3Next[i].id == id) return &kN3Next[i]; return 0; }
// head, next, ... like the menu's SeqChain (training_bosses_menu.h): stops at a repeat, after a looping part, or at idle / init
static int MvSeqBuild(uint32_t chr, uint32_t head, uint32_t* ids, int cap) {
    int n = 0;
    for (uint32_t c = head; n < cap && c && !N3MoveProtected(c);) {
        ids[n++] = c;
        const N3Next* l = MvSeqLink(chr, c); if (!l) break;
        int seen = 0; for (int k = 0; k < n; ++k) seen |= ids[k] == l->next;
        if (seen) break;
        c = l->next;
        if (l->loop) { if (n < cap && !N3MoveProtected(c)) ids[n++] = c; break; }
    }
    return n;
}
static int MvSeqIndex(int i, uint32_t act) { for (int k = 0; k < g_rep_nchain[i]; ++k) if (g_rep_chain[i][k] == act) return k; return -1; }
// user #14462 (live 22:39, Yoritomo 0x4E21 > 0x4E22): right after the head was picked / forced ActIdOf already reads 0x4E21 (the request), the
// old code took that as 'the head started', the AI's next pick (0x4E30, or the veto idle for a part switched OFF) replaced it within a frame,
// the action read idle 0x2 again and the sequence 'ended' 0-32 ms after the start, gap, head again: every 500 ms, the chain never played.
// Now: the head counts as started only after it was read for SEQ_CONFIRM_MS, or the boss moved on to another action >= 0x4E20 (its branch,
// live 0x4E21 -> 0x4E23) that is not the action it was still playing when the head was asked for (#14712, live 23:48:38 / 00:15:47: the
// old 0x4E7D / 0x4E5C read as 'the head branched' 0 ms after the request); until then every AI pick is answered with the head. Not started
// within SEQ_START_MS: gap, then again (no re-force every 500 ms). While the chain plays: MvFollow (game's own next piece passes, another
// attack is refused); back in idle by itself = ended, then the gap.
#define SEQ_CONFIRM_MS 100
#define SEQ_START_MS 1500
static int g_rep_kmax[MV_REP_MAX];                  // highest chain part seen playing this round (-1 none)
// human 2026-12-10 Fight normally Flow: the AI state that last received a cycle member, and when / which member was first read playing
static uint64_t g_rep_fst[MV_REP_MAX]; static DWORD g_rep_ft0[MV_REP_MAX]; static uint32_t g_rep_fid[MV_REP_MAX];
static DWORD g_rep_seen[MV_REP_MAX];                // phase 1: first read of the head (0 = not read yet); single move: the move was read playing
static volatile LONG g_rep_subs;                    // log cap for follow-up pick decisions
// user #14702 / #14710 / #14712 (live 00:37-00:38, Yoritomo 0x4E78 > 0x4E7A, repeats 39-42): the select hook is also the game's own 'next
// piece' decision inside an attack (it fires with the AI off too). Every listed sequence lost its real pieces: the native 0x4E79 at the end
// of 0x4E78 became the listed 0x4E7A, then the native 0x4E8D ~400 ms into 0x4E7A became idle, so part two lasted 375-422 ms and the whole
// round ~1.5 s. Same for 0x4E22 > 0x4E23 (loop exit -> loop again), 0x4E60 > 0x4E62, 0x4E77 > 0x4E78, 0x4EA7 > 0x4E7C. The decoded
// records show these are pieces of ONE attack: same motion family (motion / 10: 0x4E76..0x4E7A = 1100..1104, 0x4E8D = 1104, 0x4E5C /
// 0x4E60 / 0x4E62 = 1020 / 1021 / 1022, 0x4E21 / 0x4E22 / 0x4E23 = 10 / 11 / 12, 0x4E7B / 0x4EA7 / 0x4E7C = 1060 / 1062 / 1062). A pick of
// ANOTHER family is the AI starting a new attack (live 22:36: 0x4E21 > 0x4E23 > 0x4E5C > 0x4E60 > 0x4E62 > 0x4E68 = 'random stuff',
// user #14462). So while a repeated move / sequence plays: the game's pick passes when it is the running action's own next piece (its
// +0xE0 link, the same motion family, a looping part going on, a later listed part, or the game's own idle 0x2); any other pick is
// refused (MV_KEEP: the commit refuses 0xFFFF before any write, the running action plays to its end, recovery included). The round ends
// when the boss is back in idle by itself (ActIdOf 0x2), never at a listed-part count; the gap starts then.
#include "../../common/move_motion.h"
#define MV_KEEP 0xFFFFu            // select result: no new action now (the running one plays on)
#define MV_STUCK_MS 5000           // an action that did not change for this long takes the game's pick anyway (no endless loop part)
#define MV_PASS_MAX 8
#define MV_SAMEPICK_MS 150         // user 2026-12-25: a pick of the running piece this soon after it started is the game confirming it
#define MV_HAND_MIN_MS 300        // human #122170: Last 2/3 hand-over picks only after this much of the running move (start-of-move picks are not one)
static uint32_t g_rep_pass[MV_REP_MAX][MV_PASS_MAX]; static int g_rep_npass[MV_REP_MAX];  // follow-up picks passed this round (commit veto bypass)
static DWORD g_rep_curt[MV_REP_MAX];                  // when g_rep_cur last changed
static uint32_t g_rep_from[MV_REP_MAX];               // the action read when the head was requested (still playing = not the head yet)
static uint64_t g_rep_logk[MV_REP_MAX];               // last (action, pick) logged by MvFollow
#ifdef N3CAT_MOTION_FIND
static unsigned MvMotion(uint32_t chr, uint32_t id) { const int i = N3CatMotionFind(chr, id); return i >= 0 ? kN3Motion[i].motion : 0; }  // GitHub #126 index
#else
static unsigned MvMotion(uint32_t chr, uint32_t id) { for (int i = 0; i < N3_MOTION_COUNT; ++i) if (kN3Motion[i].chr == chr && kN3Motion[i].id == id) return kN3Motion[i].motion; return 0; }
#endif
// GitHub #126 (live #119387): rest is not always 0x2. Giant Toad 210803 rests in 0xBB8 (kind I, motion 0; every Toad action hands back to
// it) and its 0x2 row is another action (kind A, motion 2). Data rule, no boss list (#87625): 0x2, or a catalogued kind 'I' row with motion
// 0 (not the init row 0x0). Yoritomo / Nobuharu / Shingen: only 0x2 (their 0x3F1 / Toad 0x11 idles carry a motion and are not rest).
#ifndef MV_ZERO_REST
#define MV_ZERO_REST(chr) 0  // offline harnesses: no native slots
#endif
static int MvRest(uint32_t chr, uint32_t a) {
    if (a == 2) return 1;
    if (!a) return MV_ZERO_REST(chr);  // 2026-12-19: a Carnage (record-less) boss rests in 0x0 (training_actors.h)
    if (a == 0xFFFF || a == 0xFFFFFFFFu) return 0;
    const int k = N3MoveFind(chr, a);
    return k >= 0 && kN3Moves[k].kind == 'I' && MvMotion(chr, a) == 0;
}
static int MlAttack(uint32_t chr, uint32_t a);  // below: >= 0x4E20, or a low-id attack by move_last_rule.h (GitHub #126)
// attack test of the repeat state machine for slot i: ids >= 0x4E20 as before; a low-id attack only when the repeated list itself holds a
// low-id move (a boss that attacks with low ids, Toad). A boss repeating its 0x4E20+ attacks keeps the old timing: its low-id native
// follow-ups (Yoritomo 0x18D1 after 0x4E7C, #69187) are not another attack to refuse.
static int MvRepAtk(int i, uint32_t chr, uint32_t a) {
    if (a == 0xFFFF || a == 0xFFFFFFFFu) return 0;
    if (MvRest(chr, a)) return 0;  // review #119420: a data rest >= 0x4E20 (Kunimatsu 0x4E22) is not an attack
    if (a >= 0x4E20) return 1;
    int low = (uint32_t)g_rep_id[i] < 0x4E20;
    for (int k = 0; k < g_rep_nlist[i] && k < MV_CHAIN_MAX && !low; ++k) low = g_rep_list[i][k] < 0x4E20;
    return low && MlAttack(chr, a);
}
// the rest action to hold a boss in during the gap: 0x2 when it is rest for this boss, else its first data rest row, 0 = none
#ifndef N3CAT_GEN
#define N3CAT_GEN 0  // static tables only (no move_catalog.h): rows never change
#endif
static uint32_t MvIdleId(uint32_t chr) {
    static uint32_t s_chr, s_idle; static long s_gen;
    if (chr && chr == s_chr && s_gen == N3CAT_GEN) return s_idle;  // GitHub #94: a form's own rows re-read the rest
    uint32_t idle = 0; const int k2 = N3MoveFind(chr, 2);
    if (k2 >= 0 && (kN3Moves[k2].kind == 'I' || kN3Moves[k2].kind == 0)) idle = 2;
    else for (int i = 0; i < N3_MOVE_COUNT && !idle; ++i) if (kN3Moves[i].chr == chr && kN3Moves[i].id && MvRest(chr, kN3Moves[i].id)) idle = kN3Moves[i].id;
    if (!idle && k2 >= 0) idle = 2;  // old behaviour when the data has no rest row
    if (idle) { s_idle = idle; s_chr = chr; s_gen = N3CAT_GEN; }  // not cached before the boss's rows are merged
    return idle;
}
// GitHub #126 (live #119454): a round boundary for Repeat last. Rest, as before; and, only for a boss whose rest is a data rest row (not
// 0x2: Giant Toad 0xBB8), a short non-attack move of its own (step / turn / walk: no attack motion, not a reaction). The Toad never picks
// an attack from 0xBB8: it picks a step there and its attack while that step plays (0xC67 during 0xC56, 3 windows, 0 repeats). 0x2 bosses
// (Yoritomo / Nobuharu / Shingen) keep rest-only boundaries (#69187: their low-id landing recovery is not a boundary).
// 1 = the boss rests in a real data rest row (not 0x2, and not 'no rest found' = 0: regression #119495, Ippon-Datara 352684 etc.)
static int MvDataRest(uint32_t chr) { const uint32_t r = MvIdleId(chr); return r && r != 2; }
static int MvCalm(uint32_t chr, uint32_t act) {
    if (MvRest(chr, act)) return 1;
    if (act >= 0x4E20 || !act || act == 0xFFFF || act == 0xFFFFFFFFu || !MvDataRest(chr)) return 0;
    return N3MoveFind(chr, act) >= 0 && !MlAttack(chr, act) && !N3MoveUnsafe(chr, act) && !N3MoveProtected(act);
}
// GitHub #94 (live #119705): Nuribotoke's dark form (CE_NURIBOTOKE_01) rests in 0x2 by data but never goes there in a fight: it walks
// between attacks (0x3FD / 0x4E6A / 0x4E71, kind M, motion 80-83) and picks its next attack during the walk. Repeat last armed and made 0 picks
// in 23 s. Data rule, no boss list: once the boss has not been in rest for MV_REST_STARVE_MS (since the arm or its last rest), its own
// locomotion row (kind M, motion 1..999: no attack family, no reaction 30000+) is a round boundary too. A boss that rests in between
// (Yoritomo / Nobuharu / Shingen, #69187) keeps the rest-only rule; attacks (Yoritomo's landing 0x18D1 is kind A) never count.
#ifndef MV_REST_STARVE_MS
#define MV_REST_STARVE_MS 5000
#endif
static DWORD g_rep_restt[MV_REP_MAX];  // last time the repeat boss was read in rest (the arm time until then)
// 1 = the row is one of his own steps / walks by its data: kind M with a locomotion motion, no attack, no reaction
static int MvStepRow(uint32_t chr, uint32_t act) {
    if (!act || act == 0xFFFF || act == 0xFFFFFFFFu) return 0;
    const int k = N3MoveFind(chr, act); const unsigned mo = MvMotion(chr, act);
    // MlAttack counts every id >= 0x4E20; here the row's own data decides (kind M, a locomotion motion), low ids also by the attack rule
    return k >= 0 && kN3Moves[k].kind == 'M' && mo > 0 && mo < 1000 && (act >= 0x4E20 || !MlAttack(chr, act)) && !N3MoveUnsafe(chr, act) && !N3MoveProtected(act);
}
static int MvCalmAt(int i, uint32_t chr, uint32_t act, DWORD now) {
    if (MvCalm(chr, act)) return 1;
    if (MvDataRest(chr) || !g_rep_restt[i] || now - g_rep_restt[i] < MV_REST_STARVE_MS) return 0;
    return MvStepRow(chr, act);
}
// 1 = pick is the running action cur's own next piece (see above). Boss-killing moves never are.
// 1 = id is a looping part (a link into it carries the loop flag: 0x4E21 > 0x4E22 loops until the game picks the exit 0x4E23)
static int MvLoops(uint32_t chr, uint32_t id) { for (int i = 0; i < N3_NEXT_COUNT; ++i) if (kN3Next[i].chr == chr && kN3Next[i].next == id && kN3Next[i].loop) return 1; return 0; }
static int MvContinues(uint32_t chr, uint32_t cur, uint32_t pick) {
    if (N3MoveUnsafe(chr, pick) || N3MoveProtected(pick) || N3MoveProtected(cur)) return 0;
    const N3Next* l = MvSeqLink(chr, cur);
    const int hands = l || MvLoops(chr, cur);      // cur does not end in idle by itself: it hands over to a next action
    if (pick == cur) return (l && l->next == cur) || MvLoops(chr, cur);  // only a looping part goes on with itself (no restart)
    if (l && l->next == pick) return 1;            // its own next-action link
    // Packed transition rows 288/290: Yoritomo's native continuation can
    // decrease motion 1103 -> 1102. Admit only a pick already made by the
    // game; never synthesize a chain or override its conditions/frame gates.
    if (chr == 16102u && ((cur == 0x4E79 && pick == 0x4E8C) ||
                         (cur == 0x4E67 && pick == 0x4E70))) return 1;
    const unsigned mc = MvMotion(chr, cur), mp = MvMotion(chr, pick);
    if (mc && mp) return mc / 10 == mp / 10 && mp >= mc;  // decoded records: same attack family, forward (no restart of an earlier piece)
    return hands;                                  // no motion data (other bosses): a part that hands over by itself takes the game's pick
}
// The user, 12-31 (Rodrigo 478923, live 18:37): he steps (0x3FB) right after a repeated move. That step is no rest, so the round stayed open, his
// next attack came through (28 times in 63 repeats) and the 2 s pause became about 6 s. A low-id step straight after the played move ends the round
// and starts the pause; until he attacks or reacts by himself his rest and his steps count as the boundary (g_rep_aft). Not a landing recovery
// (Yoritomo 0x18D1 is kind A, his 0x6B has no step motion, #69187), not a step the move itself leads into (its next-action link).
static DWORD g_rep_pseen[MV_REP_MAX];  // g_rep_last value of the round in which the repeated move was read playing (pump)
static int g_rep_aft[MV_REP_MAX];      // 1 = the repeated move has ended and he has not attacked / reacted since
static int MvStepAfter(uint32_t chr, uint32_t rep, uint32_t act) {
    const N3Next* l = MvSeqLink(chr, rep);
    return act < 0x4E20 && MvMotion(chr, act) / 10 == 8 && !(l && l->next == act) && MvStepRow(chr, act);  // motion 80..89 = step / turn / walk in every boss's file
}
static void MvAftNote(int i, uint32_t chr, uint32_t act) {  // he does something else than rest / a step: the boundary is gone
    if (act != 0xFFFF && act != 0xFFFFFFFFu && !MvRest(chr, act) && !MvStepAfter(chr, (uint32_t)g_rep_id[i], act)) g_rep_aft[i] = 0;
}
// The same day: an older chain of Shift + 2 never started (0 repeats in 22 s): this boss went from attack to attack without rest or walk. Once he
// has not rested for MV_REST_STARVE_MS, the point where he himself hands one ordinary attack into the next is a boundary too. Never a low-id
// landing, a leap of the quarantined family, a reaction, the next piece of the running attack or a pick at the start of a move.
static DWORD MlRan(uint32_t chr, uint32_t act, DWORD now);  // move_last.h: ms the recorder has seen him in act
static int MvStarvedHand(int i, uint32_t chr, uint32_t act, uint32_t id, DWORD now) {
    if (MvDataRest(chr) || !g_rep_restt[i] || now - g_rep_restt[i] < MV_REST_STARVE_MS || id == act) return 0;
    if (act == 0xFFFF || act == 0xFFFFFFFFu || act < 0x4E20 || id < 0x4E20) return 0;
    const int a = N3MoveFind(chr, act), b = N3MoveFind(chr, id);
    if (a < 0 || b < 0 || N3MoveTwitch(&kN3Moves[a]) || N3MoveTwitch(&kN3Moves[b]) || MvRest(chr, act) || MvRest(chr, id)) return 0;
    if (MvLastUnsafe(chr, act) || MvLastUnsafe(chr, id) || N3MoveProtected(act) || N3MoveProtected(id) || MvContinues(chr, act, id)) return 0;
    const DWORD ran = MlRan(chr, act, now), learned = MvHandGet(chr, act);
    return ran >= MV_HAND_MIN_MS && ran + 17 >= learned;
}
static int MvPassed(int i, uint32_t id) { for (int k = 0; k < g_rep_npass[i]; ++k) if (g_rep_pass[i][k] == id) return 1; return 0; }
static void MvRoundReset(int i) { g_rep_npass[i] = 0; g_rep_cur[i] = 0; g_rep_curt[i] = 0; g_rep_seen[i] = 0; g_rep_logk[i] = 0; }
// a repeated move / sequence is playing and the game picked id while the boss runs act: id (pass) or MV_KEEP (refused, act plays on)
static uint32_t MvFollow(int i, uint32_t chr, uint32_t act, uint32_t id, DWORD now) {
    const uint32_t cur = act == 0xFFFF || act == 0xFFFFFFFFu ? g_rep_cur[i] : act;  // transition frame: the last action read
    const int kc = MvSeqIndex(i, cur), kp = MvSeqIndex(i, id);
    const DWORD ran = g_rep_curt[i] ? now - g_rep_curt[i] : 0;
    // user 2026-12-25 combo (see g_rep_pc): at the game's own pick at the end of a recorded piece, the boss's own next piece plays
    if (!g_rep_seq[i] && g_rep_npc[i] > 1) {
        const int kc2 = MvPcIndex(i, cur);
        if (kc2 >= 0 && kc2 + 1 < g_rep_npc[i]) {
            const uint32_t nx = g_rep_pc[i][kc2 + 1]; const int kp2 = MvPcIndex(i, id);
            // the next recorded piece picked much sooner than in the boss's own combo (live 0x5605 cut at ~750 ms of ~1500): the piece
            // plays on (MV_KEEP); at its end the game's idle pick gives the next piece (below), so no hit of the piece is lost
            if (id == nx && g_rep_pcms[i][kc2] && ran + MV_PC_EARLY_MS < g_rep_pcms[i][kc2]) {
                const uint64_t key = ((uint64_t)cur << 32) | id | 0x80000000u;
                if (g_rep_logk[i] != key && InterlockedIncrement(&g_rep_subs) <= 400)
                    Log("REPEAT chr %u combo: game pick 0x%X during 0x%X only %lu ms in (own combo %lu ms): the piece plays on", chr, id, cur, ran, g_rep_pcms[i][kc2]);
                g_rep_logk[i] = key;
                return MV_KEEP;
            }
            if (id != nx && (MvRest(chr, id) || kp2 > kc2 + 1) && ran + MV_PC_SLACK_MS >= g_rep_pcms[i][kc2] && !MvLastUnsafe(chr, nx) && !N3MoveProtected(nx)) {
                if (InterlockedIncrement(&g_rep_subs) <= 400)
                    Log("REPEAT chr %u combo: game pick 0x%X during 0x%X (%lu ms in, own combo %lu ms) -> 0x%X = piece %d of %d (the boss's own next piece)",
                        chr, id, cur, ran, g_rep_pcms[i][kc2], nx, kc2 + 2, g_rep_npc[i]);
                if (!MvPassed(i, nx) && g_rep_npass[i] < MV_PASS_MAX) g_rep_pass[i][g_rep_npass[i]++] = nx;
                g_rep_logk[i] = 0;
                return nx;
            }
        }
    }
    const char* why = 0;
    if (MvRest(chr, id)) why = "the game's own idle";
    // user 2026-12-25 (live 11:55-12:04, Rodrigo 0x5604 > 0x5605 > 0x5606): right as a piece starts, the game picks that same piece again in
    // the same frame. Refusing it (MV_KEEP) left the AI without its decision and it picked the next piece ~750 ms in, so 0x5605 ran 703-907
    // ms instead of its own 1438-1703 ms and lost its hits (6-hit combo -> 4). Passing it = what the game does by itself.
    else if (id == cur && g_rep_curt[i] && ran <= MV_SAMEPICK_MS && MvRepAtk(i, chr, id) && !N3MoveUnsafe(chr, id)) why = "the game confirms the piece it just started";
    else if (kp >= 0 && kc >= 0 && kp > kc && !N3MoveUnsafe(chr, id)) why = "a later listed part";  // after the running listed part
    else if (cur && MvContinues(chr, cur, id)) why = "the next piece of the running attack";
    else if (cur && g_rep_curt[i] && now - g_rep_curt[i] >= MV_STUCK_MS && !N3MoveUnsafe(chr, id)) why = "the running action did not end by itself";
    const uint64_t key = ((uint64_t)cur << 32) | id;
    if (g_rep_logk[i] != key) {
        g_rep_logk[i] = key;
        if (InterlockedIncrement(&g_rep_subs) <= 400) Log("REPEAT chr %u %s: game pick 0x%X during 0x%X %s (%s, %lu ms after the start)", chr, g_rep_seq[i] ? "sequence" : "move", id, cur,
                                                          why ? "passes" : "refused", why ? why : "another attack: the running action plays to its end", now - g_rep_last[i]);
    }
    if (!why) return MV_KEEP;
    if (!MvRest(chr, id) && !MvPassed(i, id) && g_rep_npass[i] < MV_PASS_MAX) g_rep_pass[i][g_rep_npass[i]++] = id;
    return id;
}
// user #14546: 1 = this character's sequence repeat is between its head request and its end (aggro.h: no walk-up starts mid-sequence)
static int MvSeqBusy(uint32_t chr) { const int i = MvRepFind(chr); return i >= 0 && g_rep_id[i] && g_rep_seq[i] && g_rep_phase[i] != 0; }
static void MvSeqEnd(int i, uint32_t chr, uint32_t act, DWORD now, const char* why) {
    Log("REPEAT chr %u sequence ended (%s, now 0x%X, last 0x%X, %lu ms after the start), gap %d ms", chr, why, act, g_rep_cur[i], now - g_rep_last[i], MvGapFor(chr));
    g_rep_phase[i] = 0; g_rep_end[i] = now ? now : 1; MvRoundReset(i);
}
// from = the boss's action when the head is asked for (#14712: while it still reads, the head has not started)
static void MvSeqRequest(int i, DWORD now, uint32_t from) { g_rep_phase[i] = 1; g_rep_last[i] = now ? now : 1; MvRoundReset(i); g_rep_kmax[i] = -1; g_rep_from[i] = from; }
// sequence mode, game thread (select hook + pump): follow the boss's real action. 1 = the sequence is running (phase 2 / 3).
static int MvSeqTrack(int i, uint32_t chr, uint32_t act, DWORD now) {
    const int ph = g_rep_phase[i];
    if (act == 0xFFFFFFFFu || act == 0xFFFF) return ph >= 2;  // unreadable / in transition: keep the state
    const int k = MvSeqIndex(i, act);
    if (ph == 1) {
        int started = 0;
        if (k == 0) {  // the head reads as the action: a request until it holds SEQ_CONFIRM_MS (the forced id can be replaced within a frame)
            if (!g_rep_seen[i]) g_rep_seen[i] = now ? now : 1;
            started = now - g_rep_seen[i] >= SEQ_CONFIRM_MS;
        } else if (MvRepAtk(i, chr, act) && act != g_rep_from[i]) started = 1;  // another move: the head's branch / next piece (not the old action)
        else g_rep_seen[i] = 0;  // idle again, a reaction / step, or the action from before the request: the head was not taken yet
        if (!started) {
            if (now - g_rep_last[i] >= SEQ_START_MS) { MvSeqEnd(i, chr, act, now, "the head did not start"); }
            return 0;
        }
        g_rep_phase[i] = 2; g_rep_cur[i] = 0; if (g_rep_kmax[i] < 0) g_rep_kmax[i] = 0;  // the head played (or branched)
    }
    if (g_rep_phase[i] < 2) return 0;
    if (MvRest(chr, act)) { MvSeqEnd(i, chr, act, now, "back in idle by itself"); return 0; }
    if (now - g_rep_last[i] > 30000) { MvSeqEnd(i, chr, act, now, "still busy after 30 s"); return 0; }
    if (k > g_rep_kmax[i]) g_rep_kmax[i] = k;
    if (g_rep_cur[i] != act) {
        g_rep_cur[i] = act; g_rep_curt[i] = now ? now : 1;
        if (g_rep_count[i] <= 500) {
            if (k >= 0) Log("REPEAT chr %u sequence: part %d of %d 0x%X plays (%lu ms after the start)", chr, k + 1, g_rep_nchain[i], act, now - g_rep_last[i]);
            else Log("REPEAT chr %u sequence: 0x%X plays (the game's own next piece / reaction, %lu ms after the start)", chr, act, now - g_rep_last[i]);
        }
    }
    g_rep_phase[i] = k >= 0 ? 2 : 3;
    return 1;
}
static uint32_t MvIdleOr0(uint32_t chr, uint32_t id) { const uint32_t r = MvIdleId(chr); return MvRest(chr, id) || !r ? 0 : r; }
// user #14462: aggro ON and the boss far (g_mv_chase): only locomotion passes (kind 'M', idle), an attack pick becomes idle 0x2, as the
// Stand-still walk-up does (idle_hold.h IhSelect, #14267). Before, every AI pick passed, so a repeat boss fought its way in (live 22:23).
static uint32_t MvChaseFilter(uint32_t chr, uint32_t id) {
    const int k = N3MoveFind(chr, id);
    if (MvRest(chr, id) || (k >= 0 && kN3Moves[k].kind == 'M')) return 0;
    LONG n = InterlockedIncrement(&g_rep_gaps);
    if (n <= 500) Log("REPEAT chr %u aggro walk-up: AI pick 0x%X -> idle (locomotion only while it closes in)", chr, id);
    return MvIdleOr0(chr, id);
}
static uint32_t MvSeqPick(int i, uint64_t st, uint32_t chr, uint32_t id) {
    DWORD now = GetTickCount(); int gap = MvGapFor(chr);
    g_rep_st[i] = st;
    const uint32_t act = ActIdOf(st);
    // user #14702 / #14710: the chain plays: the game's own next piece passes (also when switched OFF), another attack waits (MV_KEEP);
    // no listed-part substitution and no idle after the last listed part (that cut 0x4E7A after ~400 ms)
    if (MvSeqTrack(i, chr, act, now)) return MvFollow(i, chr, act, id, now);
    if (g_rep_phase[i] == 1) return (uint32_t)g_rep_id[i];  // head requested, not started yet: keep asking for it
    // A captured cycle can advance only from confirmed native idle. Reactions,
    // unreadable frames and low-ID landing recovery are not round boundaries.
    if (g_rep_lastn[i] && !MvCalmAt(i, chr, act, now)) return 0;  // #119466: a data-rest boss steps before it attacks (MvCalm)
    if (MvChasing(st)) return MvChaseFilter(chr, id);  // user #13787 / #14462: aggro ON and the boss is far: it walks up, no attacks
    if (gap > 0 && g_rep_end[i] && now - g_rep_end[i] < (DWORD)gap) {
        if (MvGapLog(i, id)) Log("REPEAT chr %u sequence gap hold pick 0x%X -> idle (%lu/%d ms since the sequence ended)", chr, id, now - g_rep_end[i], gap);
        return MvIdleOr0(chr, id);
    }
    LONG n = InterlockedIncrement(&g_rep_count[i]);
    if (n <= 500) Log("REPEAT chr %u sequence pick 0x%X -> head 0x%X (#%ld, %d parts, gap %d ms, %lu ms since prev end, action 0x%X)", chr, id, (uint32_t)g_rep_id[i], n,
                      g_rep_nchain[i], gap, g_rep_end[i] ? now - g_rep_end[i] : 0UL, act);
    MvSeqRequest(i, now, act);
    return (uint32_t)g_rep_id[i];
}
static inline __attribute__((always_inline, nodebug)) uint32_t MvLastStop(const uint64_t st, const uint32_t chr, const uint32_t id) {
    Log("LASTMOVE chr %u stopped: native death/reaction pick 0x%X, action 0x%X; no forced move or HP write", chr, id, ActIdOf(st));
    MvRepArm(chr, 0, 0, 0);
    return id;
}
static inline __attribute__((always_inline, nodebug)) uint32_t MvGapHold(const int i, const uint64_t st, const uint32_t chr, const uint32_t id, const DWORD now, const int gap) {
    if (MvGapLog(i, id)) Log("REPEAT chr %u gap hold pick 0x%X -> idle (%lu/%d ms since end)", chr, id, now - g_rep_end[i], gap);
    g_rep_st[i] = st;  // MvRepTick ends the idle once the gap has passed (the native idle lasts ~6 s, live 19:35)
    return MvIdleOr0(chr, id);
}
static inline __attribute__((always_inline)) uint32_t MvRepStep(const int i, const uint64_t st, const uint32_t chr, const uint32_t id, uint32_t rep, const DWORD now, const int gap) {
    rep = MvRepNext(i);  // human #68578: 'Last 2 / 3 moves' plays the next captured move
    LONG n = InterlockedIncrement(&g_rep_count[i]);
    if (n <= 500) Log("REPEAT chr %u pick 0x%X -> 0x%X (#%ld, gap %d ms, %lu ms since prev end, state %p)", chr, id, rep, n, gap,
                      g_rep_end[i] ? now - g_rep_end[i] : 0UL, (void*)st);
    g_rep_last[i] = now ? now : 1; g_rep_end[i] = 0; MvRoundReset(i);
    return rep;
}
static uint32_t MvRepeatPick(uint64_t st, uint32_t id) {
    // idle picks too: a calm / out-of-range boss only re-picks idle (live 19:10, every 6 s). GitHub #126: low-id attacks (Giant Toad
    // 0xC61..) and a data rest row (Toad 0xBB8) count as well; low-id steps / turns / guards / reactions still play natively.
    if (id == 0xFFFF || id == 0xFFFFFFFFu) return 0;
    uint32_t chr = MvBossChr(st); int i = MvRepFind(chr); if (i < 0 || !MvRepLive(i)) return 0;
    if (MvRest(chr, ActIdOf(st))) { const DWORD t = GetTickCount(); g_rep_restt[i] = t ? t : 1; }  // GitHub #94: MvCalmAt
    // #119454: from rest the Toad picks a step, not an attack: that pick is the repeat's chance too (data-rest bosses only, MvCalm)
    if (id < 0x4E20 && !MvRest(chr, id) && !MvRepAtk(i, chr, id) && !(MvRest(chr, ActIdOf(st)) && MvDataRest(chr))) return 0;
    if (id < 0x4E20 && id != 2 && InterlockedIncrement(&g_rep_lowlog) <= 40) Log("REPEAT chr %u low-id pick 0x%X (%s), action 0x%X", chr, id, MvRest(chr, id) ? "rest" : "attack", ActIdOf(st));
    uint32_t rep = (uint32_t)g_rep_id[i]; if (!rep || N3MoveFind(chr, id) < 0) return 0;
    // A native death/reaction pick is not another attack to replace. The log
    // showed Last 3 cycling twice in the same millisecond on native 4E3B.
    if (g_rep_lastn[i] && (N3MoveUnsafe(chr, id) || N3MoveUnsafe(chr, ActIdOf(st)))) {
        return MvLastStop(st, chr, id);
    }
    if (g_rep_seq[i]) return MvSeqPick(i, st, chr, id);  // user #14423: chain repeat (also lets a started chain finish while chasing)
    DWORD now = GetTickCount(); int gap = MvGapEff(i, chr); int chain_now = 0;
    const uint32_t act = ActIdOf(st);
    const int attack = MvRepAtk(i, chr, act);
    // user #14710: the move plays (the drill or the pump forced it, or the boss picked it itself): followed like a sequence round
    if (act == rep && (!g_rep_last[i] || g_rep_end[i])) { g_rep_last[i] = now ? now : 1; g_rep_end[i] = 0; MvRoundReset(i); }
    if (g_rep_last[i] && !g_rep_end[i]) {
        if (act == rep && !g_rep_seen[i]) g_rep_seen[i] = now ? now : 1;
        if (attack && g_rep_cur[i] != act) { g_rep_cur[i] = act; g_rep_curt[i] = now ? now : 1; }
        // the move or its own next piece plays: the game's follow-up passes, another attack waits; the move ends back in idle by itself
        // (was: the first pick after the repeat = 'finished' -> gap idle, live 22:17:24 0x4EE8 > 0x4EE9 and 0x4E7B > 0x4EA7 > 0x4E7C cut short)
        // GitHub #91: Last 2/3 at delay 0. A same-family follow-up is another branch of
        // this move (live 4E7C -> 4E58 for 3 to 17 s). The next captured move starts
        // there. A different attack still waits (MV_KEEP) so the animation can finish.
        // One move, and any positive gap, still follow that branch into idle action 2.
        const int chain91 = gap == 0 && g_rep_nlist[i] > 1 && g_rep_lastn[i] > 1 && g_rep_seen[i]
            && now - g_rep_last[i] < 30000 && MvRepAtk(i, chr, id) && id != rep;
        const uint32_t curp = act == rep ? act : (g_rep_cur[i] ? g_rep_cur[i] : rep);
        // human #122170: Last 2/3 inside a cycle (or delay 0) went A -> idle -> ~1 s -> B. The boss's own AI picks its next attack inside A's
        // recovery (live 00:43:49 0x4E4E / 0x4E7B / 0x4E5C during 0x4E64 at 1641-1719 ms, then idle 0x2 at 1750): that pick is where the game
        // itself hands one attack into the next, so the next captured move takes it (fluid A -> B like the boss's own combo). Picks in A's
        // first MV_HAND_MIN_MS are the start-of-move decision (live '0 ms after the start'), not a hand-over; those still wait (MV_KEEP).
        // human 2026-12-10 (RepeatProbe, Takeda 0x4E41): a reactive AI pick 688 ms in cut the move and was learned as its chain point (the
        // boss's own chain is 2765 ms), so every later cycle cancelled there. A pick now hands over only once the move has reached the chain
        // point learned from the boss's OWN fights (MlNote); a move with no learned point keeps the #122170 rule (its recovery pick hands over).
        // Repeat-time picks are no longer learned.
        const DWORD learned = MvHandGet(chr, rep);
        const int hand = g_cfg_rep_flow && chain91 && !MvContinues(chr, curp, id) && now - g_rep_seen[i] >= MV_HAND_MIN_MS && (!learned || now - g_rep_seen[i] + 17 >= learned)
            && !MvLastUnsafe(chr, id) && !N3MoveUnsafe(chr, curp) && !N3MoveProtected(curp);
        if (g_cfg_rep_flow && chain91 && !hand && !MvContinues(chr, curp, id) && RpOk())
            Log("REPPROBE chr %u AI pick 0x%X during 0x%X %lu ms in: no hand-over (%s %lu ms)", chr, id, curp, now - g_rep_seen[i], now - g_rep_seen[i] < MV_HAND_MIN_MS ? "start-of-move pick" : "before the learned chain point", learned);
        if (hand && InterlockedIncrement(&g_rep_subs) <= 400)
            Log("REPEAT chr %u cycle: game pick 0x%X during 0x%X %lu ms in = hand-over point (learned %lu ms), next captured move starts now (#122170)", chr, id, curp, now - g_rep_seen[i], learned);
        if (chain91 && (hand || MvContinues(chr, curp, id))) { g_rep_end[i] = now ? now : 1; MvRoundReset(i); chain_now = 1; }
        else if (g_rep_seen[i] && attack && now - g_rep_last[i] < 30000 && (gap > 0 || !MvRest(chr, id)))
            return MvFollow(i, chr, act, id, now);
        else if (!g_rep_seen[i] && attack && gap == 0 && g_rep_nlist[i] > 1 && g_rep_lastn[i] > 1 && now - g_rep_last[i] < 30000)
            return rep;  // #91: the previous move is still the action. Keep this request. Do not step the list again.
        else if (!g_rep_seen[i] && (MvCalmAt(i, chr, act, now) || attack) && now - g_rep_last[i] < SEQ_START_MS) return rep;  // asked for, not playing yet: keep asking
        else { g_rep_aft[i] = g_rep_seen[i] || g_rep_pseen[i] == g_rep_last[i]; g_rep_end[i] = now ? now : 1; MvRoundReset(i); }  // back in idle / a reaction / never started: the move has ended, the gap starts now
    }
    // GitHub #91: delay 0 does not wait until the action is idle 2. A positive gap,
    // and any pick that is not that idle, still refuses a cycle step (#69187:
    // unreadable frames and low-id landing recovery are not round boundaries).
    // Last 2/3 at gap 0: an idle pick while the previous attack is still playing
    // is the game queueing a next piece, not a round boundary (live 06:51, the
    // list stepped every call and 4E7C lasted 47 ms).
    if (!chain_now && gap == 0 && g_rep_nlist[i] > 1 && g_rep_lastn[i] > 1 && !g_rep_seen[i] && attack && act != rep && g_rep_last[i] && now - g_rep_last[i] < 30000)
        return rep;
    MvAftNote(i, chr, act);
    const int after = g_rep_end[i] && g_rep_aft[i] && MvStepAfter(chr, rep, act);
    if (!chain_now && g_rep_lastn[i] && !after && !MvCalmAt(i, chr, act, now) && !MvStarvedHand(i, chr, act, id, now) && (gap > 0 || !MvRest(chr, id))) return 0;
    if (MvChasing(st)) return MvChaseFilter(chr, id);  // user #13787 / #14462: aggro ON and the boss is far: it walks up (no attacks), the repeat waits
    if (gap > 0 && g_rep_end[i] && now - g_rep_end[i] < (DWORD)gap) {
        return MvGapHold(i, st, chr, id, now, gap);
    }
    return MvRepStep(i, st, chr, id, rep, now, gap);
}
