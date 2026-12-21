// Included by training.c after the training-session and boss ownership helpers.
#include "../../boss_moves.h"
#include "../../shared/pattern_skip.h"  /* #163749: PSkip_Off on a pattern miss (also when a test includes this header alone) */

// log gate (user 2026-12-07): the same (chr, act, kind) line is written at most once per 5 s - LASTMOVE skip / stop lines repeated every tick
static int MvLogGate(uint32_t chr, uint32_t act, int kind) {
    static struct { uint32_t c, a; int k; unsigned long long t; } g[32]; static int n; const unsigned long long now = GetTickCount64(); int f = -1;
    for (int i = 0; i < 32; ++i) { if (g[i].c == chr && g[i].a == act && g[i].k == kind && g[i].t) { if (now - g[i].t < 5000ull) return 0; g[i].t = now; return 1; } if (f < 0 && !g[i].t) f = i; }
    if (f < 0) f = (n++) & 31; g[f].c = chr; g[f].a = act; g[f].k = kind; g[f].t = now; return 1;
}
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
        uint64_t actor = g_sp_actor[i], ai = 0, ctrl = 0;
        if (!actor || actor == me || !g_sp_chr[i]) continue;
        if (Rd64(actor + 0x3B0, &ai) && ai && Rd64(ai + 8, &ctrl) && ctrl == st) return g_sp_chr[i];
    }
    for (int s = 0; s < N3T_SLOTS; ++s) {
        uint64_t ai = 0, ctrl = 0;
        if (g_slot_native[s] && SlotAlive(s) && Rd64(g_slot_act[s] + 0x3B0, &ai) && ai &&
            Rd64(ai + 8, &ctrl) && ctrl == st) return g_slot_chr[s];
    }
    if (!g_tr.active || !g_bm.active) return 0;
    uint64_t actor = g_bm.actor ? g_bm.actor : ActorByHandle(g_bm.id), ai = 0, ctrl = 0;
    if (!actor || actor == me || !Rd64(actor + 0x3B0, &ai) || !ai ||
        !Rd64(ai + 8, &ctrl) || ctrl != st) return 0;
    return g_tr.chr;
}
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
// bridge 12958: delay between repeats (Training menu slider on the move page, [Training] RepeatGapMs, default 1000). Measured from the end of the
// repeated move (the boss's first new pick after it); until it has passed the boss is given its idle (0x2) instead of the AI's own attack.
static volatile int g_cfg_rep_gap = 1000;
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
static uint32_t g_rep_list[MV_REP_MAX][ML_KEEP]; static int g_rep_nlist[MV_REP_MAX], g_rep_li[MV_REP_MAX];
static volatile LONG g_rep_lastn[MV_REP_MAX];  // 1..3 = armed by 'Repeat last move' (menu shows that mode), 0 = armed by a move row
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
// +0xE0 next-action links, mod/boss_sequences.h) or the boss carries on with its own follow-up (0x4EA7 > 0x4E7C > 0x18D1), the game's
// own pick passes. The sequence counts as ended when the boss is back in idle 0x2; the gap starts then, and only after it is the head
// picked / forced again (MvRepTick).
#include "../../boss_sequences.h"
#define MV_SEQ_MAX 8
static volatile LONG g_rep_seq[MV_REP_MAX];          // 1 = repeat the whole chain from g_rep_id
static uint32_t g_rep_chain[MV_REP_MAX][MV_SEQ_MAX]; static int g_rep_nchain[MV_REP_MAX];
static int g_rep_phase[MV_REP_MAX];                  // sequence mode: 0 ended / gap, 1 head requested, 2 chain playing, 3 own follow-up
static uint32_t g_rep_cur[MV_REP_MAX];               // last action seen while the sequence runs (log once per action)
#ifndef MV_FORCE
// d118 FORCEAUDIT (user 2026-12-18 13:08: a ninja threw a bomb and a kunai appeared at once with no throw animation; enemies cancel animations): every forced move is logged with the action it
// interrupts, how far into it the enemy was (frame counter ctrl+78) and the source line that forced it, so the next log names the system that cuts a move short.
static int (*g_mv_veto)(uint64_t st, uint32_t id);
// d132 FORCEBLEND (offline RE 2026-12-18, game 6B223E95): SetActionID 70D0F0(st, id, mode, float) stores mode at st+0x33C and the float at st+0x340 and clears
// st+0x260 (the transition record that caused the change). The action starter 18A8A4 blends from the record (+44 = blend frames, +45 = curve, mapped by
// A64B00: 0->2 1->1 2->3 3->4 5->5, 4 / >5 = none) and calls 690118 (blended start); a forced request uses (mode, float) instead, but only when mode != 0 and
// the float > 0 (A52AE4 / 1C4871A). Mode 0 and 0.0 (what MV_FORCE passed until d131) take the else branch 68ED30 = the new move starts with NO blend: the pose
// snaps to frame 0 (the jerky / instant transitions of every forced move: ported ninja moves, punishes, reactions). The game's own forced calls pass mode 2
// (5F858D: mode 2, 3.0). Native enemy transitions use curve 0 (mode 2) with 4..12 frames. [ForceBlend] Frames (default 8, 0 = old snap), Mode (default 2).
static float g_mv_blendF = 8.0f; static int g_mv_blendMode = 2;   // d119 WEAPONCHECK: ninjaclip.h sets it; non-zero = do not force this row now (a ninja with its gun out)
static __attribute__((noinline)) void MvForceNative(uint64_t st, uint64_t id, const char* fn, int ln) {
    if (g_mv_veto && g_mv_veto(st, (uint32_t)id)) return;
    static int n; if (n < 3000) { ++n; uint32_t cur = ActIdOf(st); float fr = -1; __try { fr = *(volatile float*)(st + 0x78); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        Log("FORCEAUDIT ctrl %p act 0x%X (frame %.0f) -> 0x%X from %s:%d (blend mode %d, %.0f frames)", (void*)st, cur, fr, (unsigned)id, fn, ln, g_mv_blendMode, g_mv_blendF); }
    if (g_mv_blendF > 0.0f && g_mv_blendMode > 0) ((void (*)(uint64_t, uint64_t, uint64_t, float))(B + Grva(0x66C4A8)))(st, id, (uint64_t)g_mv_blendMode, g_mv_blendF);
    else ((void (*)(uint64_t, uint64_t, uint64_t, float))(B + Grva(0x66C4A8)))(st, id, 0, 0.0f);
}
#define MV_FORCE(st, id) MvForceNative((st), (uint64_t)(id), __FILE__, __LINE__)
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
#include "move_motion.h"
#define MV_KEEP 0xFFFFu            // select result: no new action now (the running one plays on)
#define MV_STUCK_MS 5000           // an action that did not change for this long takes the game's pick anyway (no endless loop part)
#define MV_PASS_MAX 8
#define MV_HAND_MIN_MS 300         // human #122170: Last 2/3 hand-over picks only after this much of the running move (start-of-move picks are not one)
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
static int MvRest(uint32_t chr, uint32_t a) {
    if (a == 2) return 1;
    if (!a || a == 0xFFFF || a == 0xFFFFFFFFu) return 0;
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
    for (int k = 0; k < g_rep_nlist[i] && k < ML_KEEP && !low; ++k) low = g_rep_list[i][k] < 0x4E20;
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
static int MvCalmAt(int i, uint32_t chr, uint32_t act, DWORD now) {
    if (MvCalm(chr, act)) return 1;
    if (MvDataRest(chr) || !g_rep_restt[i] || now - g_rep_restt[i] < MV_REST_STARVE_MS) return 0;
    if (!act || act == 0xFFFF || act == 0xFFFFFFFFu) return 0;
    const int k = N3MoveFind(chr, act); const unsigned mo = MvMotion(chr, act);
    // MlAttack counts every id >= 0x4E20; here the row's own data decides (kind M, a locomotion motion), low ids also by the attack rule
    return k >= 0 && kN3Moves[k].kind == 'M' && mo > 0 && mo < 1000 && (act >= 0x4E20 || !MlAttack(chr, act)) && !N3MoveUnsafe(chr, act) && !N3MoveProtected(act);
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
static int MvPassed(int i, uint32_t id) { for (int k = 0; k < g_rep_npass[i]; ++k) if (g_rep_pass[i][k] == id) return 1; return 0; }
static void MvRoundReset(int i) { g_rep_npass[i] = 0; g_rep_cur[i] = 0; g_rep_curt[i] = 0; g_rep_seen[i] = 0; g_rep_logk[i] = 0; }
// a repeated move / sequence is playing and the game picked id while the boss runs act: id (pass) or MV_KEEP (refused, act plays on)
static uint32_t MvFollow(int i, uint32_t chr, uint32_t act, uint32_t id, DWORD now) {
    const uint32_t cur = act == 0xFFFF || act == 0xFFFFFFFFu ? g_rep_cur[i] : act;  // transition frame: the last action read
    const int kc = MvSeqIndex(i, cur), kp = MvSeqIndex(i, id);
    const char* why = 0;
    if (MvRest(chr, id)) why = "the game's own idle";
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
        if (MvLogGate(chr, id, 1)) Log("LASTMOVE chr %u stopped: native death/reaction pick 0x%X, action 0x%X; no forced move or HP write", chr, id, ActIdOf(st));
        MvRepArm(chr, 0, 0, 0);
        return id;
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
        else { g_rep_end[i] = now ? now : 1; MvRoundReset(i); }  // back in idle / a reaction / never started: the move has ended, the gap starts now
    }
    // GitHub #91: delay 0 does not wait until the action is idle 2. A positive gap,
    // and any pick that is not that idle, still refuses a cycle step (#69187:
    // unreadable frames and low-id landing recovery are not round boundaries).
    // Last 2/3 at gap 0: an idle pick while the previous attack is still playing
    // is the game queueing a next piece, not a round boundary (live 06:51, the
    // list stepped every call and 4E7C lasted 47 ms).
    if (!chain_now && gap == 0 && g_rep_nlist[i] > 1 && g_rep_lastn[i] > 1 && !g_rep_seen[i] && attack && act != rep && g_rep_last[i] && now - g_rep_last[i] < 30000)
        return rep;
    if (!chain_now && g_rep_lastn[i] && !MvCalmAt(i, chr, act, now) && (gap > 0 || !MvRest(chr, id))) return 0;
    if (MvChasing(st)) return MvChaseFilter(chr, id);  // user #13787 / #14462: aggro ON and the boss is far: it walks up (no attacks), the repeat waits
    if (gap > 0 && g_rep_end[i] && now - g_rep_end[i] < (DWORD)gap) {
        if (MvGapLog(i, id)) Log("REPEAT chr %u gap hold pick 0x%X -> idle (%lu/%d ms since end)", chr, id, now - g_rep_end[i], gap);
        g_rep_st[i] = st;  // MvRepTick ends the idle once the gap has passed (the native idle lasts ~6 s, live 19:35)
        return MvIdleOr0(chr, id);
    }
    rep = MvRepNext(i);  // human #68578: 'Last 2 / 3 moves' plays the next captured move
    LONG n = InterlockedIncrement(&g_rep_count[i]);
    if (n <= 500) Log("REPEAT chr %u pick 0x%X -> 0x%X (#%ld, gap %d ms, %lu ms since prev end, state %p)", chr, id, rep, n, gap,
                      g_rep_end[i] ? now - g_rep_end[i] : 0UL, (void*)st);
    g_rep_last[i] = now ? now : 1; g_rep_end[i] = 0; MvRoundReset(i);
    return rep;
}
// the repeated move, (sequence repeat, user #14423) any part of the repeated chain, or a follow-up piece MvFollow passed this round: never
// vetoed at commit even when switched OFF
static int MvRepAllows(uint32_t chr, uint32_t id) {
    int i = MvRepFind(chr); if (i < 0 || !g_rep_id[i]) return 0;
    return (uint32_t)g_rep_id[i] == id || (g_rep_seq[i] && MvSeqIndex(i, id) >= 0) || MvPassed(i, id);  // + the game's own next pieces (#14710)
}
static uint32_t h_mvsel(uint64_t st, uint64_t tr) {
    uint32_t raw = o_mvsel(st, tr);
    uint32_t rep = MvRepeatPick(st, raw);
    if (g_cfg_rp && raw != 0xFFFF && raw != 0xFFFFFFFFu) {  // human 2026-12-10 RepeatProbe: every AI pick of a repeated boss
        const uint32_t pc = MvBossChr(st); const int pi = MvRepFind(pc);
        if (pi >= 0 && g_rep_id[pi] && RpOk()) Log("REPPROBE chr %u AI pick 0x%X during 0x%X -> %s 0x%X | member 0x%X li %d/%d gap %d seen %lu ms end %lu ms",
            pc, raw, ActIdOf(st), rep ? "repeat gives" : "native", rep ? rep : raw, (uint32_t)g_rep_id[pi], g_rep_li[pi], g_rep_nlist[pi], MvGapEff(pi, pc),
            g_rep_seen[pi] ? GetTickCount() - g_rep_seen[pi] : 0UL, g_rep_end[pi] ? GetTickCount() - g_rep_end[pi] : 0UL);
    }
    if (rep) { const int k = MvRepFind(MvBossChr(st)); if (k >= 0) g_rep_fst[k] = st; return rep; }  // human 2026-12-10: MvFlowTick follows this state
    uint32_t id = IhSelect(st, raw);
    uint32_t chr = MvBossChr(st);
    if (!chr || !MvBlocked(chr, id)) return id;
    for (int i = 0; i < 8; ++i) {
        uint32_t r = o_mvsel(st, tr);
        if (!MvBlocked(chr, r)) {
            InterlockedIncrement(&g_mv_rerolls);
            if (g_mv_rerolls < 200) Log("MOVETOG reroll chr %u 0x%X -> 0x%X (state %p)", chr, id, r, (void*)st);
            return r;
        }
    }
    InterlockedIncrement(&g_mv_vetoes);
    if (g_mv_vetoes < 200) Log("MOVETOG select veto chr %u 0x%X -> 0x%X (state %p)", chr, id, g_mv_fallback, (void*)st);
    // 0xFFFF made Shingen retry forever; idle lets his AI pick again (#10001).
    return g_mv_fallback;
}
static uint64_t h_mvcom(uint64_t st, uint32_t id, uint64_t tbl, int layer, uint64_t slot) {
    uint32_t vchr = MvBossChr(st);
    if (vchr && MvBlocked(vchr, id) && !MvRepAllows(vchr, id)) {
        InterlockedIncrement(&g_mv_vetoes);
        if (g_mv_vetoes < 200) Log("MOVETOG commit veto chr %u 0x%X (state %p)", vchr, id, (void*)st);
        id = 0xFFFF; // native refuses before any write
    }
    return o_mvcom(st, id, tbl, layer, slot);
}
static void MvInstall(void) {
    if (g_mv_hooked) return;
    static const uint8_t selp[15] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x30};
    static const uint8_t comp[15] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20};
    if (memcmp((void*)(B + Grva(0x35EF04)), selp, 15) || memcmp((void*)(B + Grva(0x35BC68)), comp, 15)) {
        Log("MoveToggle: prologue mismatch (35EF04/35BC68), not installed"); PSkip_Off("Training", "MoveToggle", NULL);  /* #163749 */ InterlockedExchange(&g_mv_hooked, -1); return;
    }
    HOOK_SET(o_mvsel, Grva(0x35EF04), 15, (void*)h_mvsel);
    HOOK_SET(o_mvcom, Grva(0x35BC68), 15, (void*)h_mvcom);
    InterlockedExchange(&g_mv_hooked, o_mvsel && o_mvcom ? 1 : -1);
    Log("MoveToggle hooks %s (35EF04 select, 35BC68 commit)", g_mv_hooked == 1 ? "installed" : "FAILED");
}
static void MvSet(const uint32_t* ids, int n) {
    AcquireSRWLockExclusive(&g_mv_legacy_lock);
    g_mv_nblock = 0;
    for (int i = 0; i < n && i < 64; ++i) g_mv_block[i] = ids[i];
    g_mv_nblock = n > 64 ? 64 : n;
    ReleaseSRWLockExclusive(&g_mv_legacy_lock);
    if (n > 0) MvInstall();
    Log("MoveToggle: %d legacy blocked id(s)%s", g_mv_nblock, g_mv_hooked == 1 ? "" : " (hooks NOT installed)");
    for (int i = 0; i < g_mv_nblock; ++i) Log("  block 0x%X", g_mv_block[i]);
}
static void MvIniKey(uint32_t chr, uint32_t id, char* section, size_t cap, char* key, size_t kcap) {
    snprintf(section, cap, "Moves.%u", chr); snprintf(key, kcap, "0x%X", id);
}
static volatile LONG g_mv_view_slot = -1;  // bridge 12666: the move page shows this slot's boss (-1 = current boss)
N3T_API void Nioh3Training_SetMoveSlot(int slot) { InterlockedExchange(&g_mv_view_slot, slot); }
N3T_API uint32_t Nioh3Training_GetMoveBoss(void) {
    LONG vs = g_mv_view_slot; if (vs >= 0) { uint32_t c = Nioh3Training_SlotChr((int)vs); if (c) return c; }
    return (uint32_t)InterlockedCompareExchange(&g_mv_current_chr, 0, 0);
}
N3T_API int Nioh3Training_GetMoveHookStatus(void) {
    return (int)InterlockedCompareExchange(&g_mv_hooked, 0, 0);
}
N3T_API int Nioh3Training_GetMoveAllowed(uint32_t chr, uint32_t id) {
    if (N3MoveFind(chr, id) < 0) return -1;
    return !MvBlocked(chr, id);
}
N3T_API int Nioh3Training_SetMoveAllowed(uint32_t chr, uint32_t id, int allowed, int persist) {
    int index = N3MoveFind(chr, id);
    if (index < 0 || N3MoveProtected(id) || id == g_mv_fallback) return 0;
    InterlockedExchange(&g_mv_pref[index], allowed ? 1 : 2);
    if (MvBossMatch()) { InterlockedExchange(&g_mv_bmpref[index], allowed ? 1 : 2); InterlockedExchange(&g_mv_bmgen[index], g_bm_gen); }  // #59523
    if (!allowed) InterlockedExchange(&g_mv_install_pending, 1);
    if (persist) {
        char ini[MAX_PATH], section[40], key[24];
        snprintf(ini, sizeof ini, "%s\\Nioh3Training.ini", g_dir);
        MvIniKey(chr, id, section, sizeof section, key, sizeof key);
        if (!WritePrivateProfileStringA(section, key, allowed ? "1" : "0", ini)) {
            Log("MOVEMENU save FAILED chr %u action 0x%X error %lu", chr, id, GetLastError());
            return -1; // applied in memory, persistence failed
        }
    }
    Log("MOVEMENU chr %u action 0x%X %s%s", chr, id, allowed ? "ON" : "OFF", persist ? " saved" : "");
    return 1;
}
static inline int MvRepStanding(uint32_t chr);  // drill.h / training.c: 1 = Stand still holds this boss (the drill plays the repeat)
// bridge 12953: on = 1 repeats (chr, id), on = 0 stops that boss's repeat. 1 = done, 0 = unknown move / table full.
static int MvRepArm(uint32_t chr, uint32_t id, int on, int seq);
N3T_API int Nioh3Training_SetMoveRepeat(uint32_t chr, uint32_t id, int on) { return MvRepArm(chr, id, on, 0); }
// user #14423: repeat the whole sequence that starts with id (Boss moves > Sequences). on = 0 stops that boss's repeat (move or sequence).
N3T_API int Nioh3Training_SetMoveRepeatSeq(uint32_t chr, uint32_t id, int on) { return MvRepArm(chr, id, on, 1); }
// 1 = this boss repeats a whole sequence, 0 = a single move / nothing
N3T_API int Nioh3Training_GetMoveRepeatSeq(uint32_t chr) { int i = MvRepFind(chr); return i >= 0 && MvRepLive(i) && g_rep_id[i] && g_rep_seq[i]; }
static int MvRepArm(uint32_t chr, uint32_t id, int on, int seq) {
    int i = MvRepFind(chr);
    if (!on) {
        if (i >= 0) { Log("REPEAT chr %u 0x%X%s stopped after %ld repeat(s)", chr, (uint32_t)g_rep_id[i], g_rep_seq[i] ? " sequence" : "", g_rep_count[i]); InterlockedExchange(&g_rep_id[i], 0); InterlockedExchange(&g_rep_seq[i], 0); InterlockedExchange(&g_rep_chr[i], 0); g_rep_st[i] = 0; g_rep_phase[i] = 0; g_rep_nlist[i] = 0; g_rep_li[i] = 0; InterlockedExchange(&g_rep_lastn[i], 0); }
        else Log("REPEAT chr %u stop: nothing was repeating", chr);
        return 1;
    }
    // user #13618: every refusal is logged with its reason (the live log had no trace of a failed or missing arm)
    if (N3MoveFind(chr, id) < 0) { Log("REPEAT chr %u 0x%X refused: not in this boss's recorded move list", chr, id); return 0; }
    if (N3MoveProtected(id)) { Log("REPEAT chr %u 0x%X refused: idle / initialization cannot be repeated", chr, id); return 0; }
    if (N3MoveUnsafe(chr, id)) { Log("REPEAT chr %u 0x%X refused: this move kills the boss (#14655)", chr, id); return 0; }
    if (seq) { uint32_t ch[MV_SEQ_MAX]; const int n = MvSeqBuild(chr, id, ch, MV_SEQ_MAX); for (int k = 0; k < n; ++k) if (N3MoveUnsafe(chr, ch[k])) { Log("REPEAT chr %u 0x%X refused: sequence part 0x%X kills the boss (#14655)", chr, id, ch[k]); return 0; } }
    if (i < 0) for (int k = 0; k < MV_REP_MAX; ++k) if (!g_rep_chr[k]) { i = k; break; }
    if (i < 0) { Log("REPEAT chr %u 0x%X refused: %d bosses already repeat a move (stop one first)", chr, id, MV_REP_MAX); return 0; }
    g_rep_nchain[i] = seq ? MvSeqBuild(chr, id, g_rep_chain[i], MV_SEQ_MAX) : 0;
    g_rep_phase[i] = 0; g_rep_st[i] = 0; g_rep_kmax[i] = -1; MvRoundReset(i);
    g_rep_nlist[i] = 0; g_rep_li[i] = 0; InterlockedExchange(&g_rep_lastn[i], 0);  // a move / sequence row replaces a 'Repeat last move'
    InterlockedExchange(&g_rep_seq[i], seq ? 1 : 0);
    InterlockedExchange(&g_rep_bmgen[i], MvBossMatch() ? g_bm_gen : 0); InterlockedExchange(&g_rep_id[i], (LONG)id); InterlockedExchange(&g_rep_count[i], 0); g_rep_last[i] = 0; g_rep_end[i] = 0; { const DWORD t = GetTickCount(); g_rep_restt[i] = t ? t : 1; } InterlockedExchange(&g_rep_chr[i], (LONG)chr);
    InterlockedExchange(&g_mv_install_pending, 1);
    for (int k = 0; k < g_nsp; ++k) { uint64_t a = g_sp_actor[k], ai = 0, ctrl = 0; if (a && g_sp_chr[k] == chr && Rd64(a + 0x3B0, &ai) && ai) Rd64(ai + 8, &ctrl); if (a && g_sp_chr[k] == chr) Log("REPEAT chr %u actor %p ai %p ctrl %p", chr, (void*)a, (void*)ai, (void*)ctrl); }
    if (seq) {
        char t[96]; size_t o = 0; t[0] = 0;
        for (int k = 0; k < g_rep_nchain[i] && o < sizeof t; ++k) o += (size_t)snprintf(t + o, sizeof t - o, "%s0x%X", k ? " > " : "", g_rep_chain[i][k]);
        Log("REPEAT chr %u sequence %s ON (%d parts; the game's links play the rest, the gap starts when the last part ends)", chr, t, g_rep_nchain[i]);
    }
    Log("REPEAT chr %u 0x%X ON (gap %d ms, %s, move %s, hooks %ld)", chr, id, MvGapFor(chr),
        MvRepStanding(chr) ? (seq ? "Stand still: the head is forced after every gap" : "Stand still: drill forces it every gap") : "Fight normally: used at each AI pick",
        MvBlocked(chr, id) ? "OFF (repeat still allowed)" : "ON", (long)g_mv_hooked);
    return 1;
}
N3T_API uint32_t Nioh3Training_GetMoveRepeat(uint32_t chr) { return MvRepeatId(chr); }
// human #68578 'Repeat last move' recorder (game thread, MvRepTick): per boss character the last ML_KEEP attacks it STARTED by itself. An
// attack start = the boss's current action (ActIdOf, native 358528) changes to a catalogued action >= 0x4E20 (or a low-id attack by move_last_rule.h, GitHub #126) that is not idle / init, not a
// twitch / link / movement (boss_moves.h kind T / L / M), not a boss-killing move and not the next piece of the attack that was playing
// (MvContinues: same chain link / motion family). Hit reactions, Ki break and status actions are < 0x4E20 and never recorded. While a
// repeat is armed for that boss nothing is recorded (the captured moves stay what the player saw).
#define ML_MAX 8
static struct { uint32_t chr, act, ids[ML_KEEP]; int n; DWORD t; uint32_t atk; DWORD tatk; int brk; } g_ml[ML_MAX];  // atk/tatk/brk: #122193 hand-over learning
static SRWLOCK g_ml_lock = SRWLOCK_INIT;
#include "../../move_last_rule.h"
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
    uint64_t ai = 0, ctrl = 0;
    if (!a || a == me || !chr || !Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 8, &ctrl) || !ctrl) return;
    MlNote(chr, ActIdOf(ctrl), now);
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
// user #14462 (live 22:23:12): a boss summoned / respawned while its character still has a repeat armed inherited the old boss's state (same
// AI state address, sequence phase, last start), so it was handled as 'busy' and its own AI fought. Game thread (spawn watch): the repeat
// state starts over for the new boss and the first repeat waits one full gap (the boss stands still first). 1 = this character repeats.
static int MvRepFresh(uint32_t chr) {
    const int i = MvRepFind(chr); if (i < 0 || !g_rep_id[i]) return 0;
    const DWORD now = GetTickCount();
    g_rep_st[i] = 0; g_rep_phase[i] = 0; g_rep_kmax[i] = -1; MvRoundReset(i);
    g_rep_last[i] = now ? now : 1; g_rep_end[i] = now ? now : 1; g_rep_li[i] = 0;  // human #68578: a 'Last 2 / 3' cycle starts over
    Log("REPEAT chr %u 0x%X%s: new boss, repeat state reset, first repeat after the %d ms gap", chr, (uint32_t)g_rep_id[i], g_rep_seq[i] ? " sequence" : "", MvGapFor(chr));
    return 1;
}
static DWORD WINAPI MvRepGapSaveThread(LPVOID p) {
    (void)p; char ini[MAX_PATH], v[16]; snprintf(ini, sizeof ini, "%s\\Nioh3Training.ini", g_dir);
    snprintf(v, sizeof v, "%d", g_cfg_rep_gap); WritePrivateProfileStringA("Training", "RepeatGapMs", v, ini);
    WritePrivateProfileStringA(0, 0, 0, ini); return 0;
}
// bridge 12958: Training menu 'Repeat delay' slider. Clamped 0..10000 ms, applies to the next pick, persist = save [Training] RepeatGapMs.
N3T_API int Nioh3Training_GetRepeatGap(void) { return g_cfg_rep_gap; }
static DWORD WINAPI MvRepFlowSaveThread(LPVOID p) {
    (void)p; char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\Nioh3Training.ini", g_dir);
    WritePrivateProfileStringA("Training", "RepeatFlow", g_cfg_rep_flow ? "1" : "0", ini); WritePrivateProfileStringA(0, 0, 0, ini); return 0;
}
// human #122193: 1 = Flow, 0 = Pause between the moves of a Repeat last 2 / 3 cycle
N3T_API int Nioh3Training_GetRepeatFlow(void) { return g_cfg_rep_flow; }
N3T_API int Nioh3Training_SetRepeatFlow(int on, int persist) {
    g_cfg_rep_flow = on ? 1 : 0;
    Log("REPEAT between moves: %s%s", on ? "Flow" : "Pause", persist ? " (saved to ini)" : "");
    if (persist) { HANDLE t = CreateThread(0, 0, MvRepFlowSaveThread, 0, 0, 0); if (t) CloseHandle(t); }
    return g_cfg_rep_flow;
}
// human #122193: Stand still Flow: ms into the running member at which the drill starts the next one (0 = wait for idle as before). Only
// inside a Last 2 / 3 cycle (no gap before the next member), only while an attack (not a reaction / rest) runs, only once learned.
static DWORD MvHandFlowWhy(uint32_t chr, uint32_t id, uint32_t cur, const char** why) {
    const int i = MvRepFind(chr);
    if (!g_cfg_rep_flow) { *why = "Between moves = Pause"; return 0; }
    if (i < 0 || !MvRepLive(i)) { *why = "no live repeat"; return 0; }
    if (g_rep_nlist[i] < 2 || g_rep_lastn[i] < 2) { *why = "not a Repeat last 2 / 3 cycle"; return 0; }
    if (MvGapEff(i, chr) != 0) { *why = "last member of the cycle (the gap comes next)"; return 0; }
    if (!MvRepAtk(i, chr, cur)) { *why = "current action is not an attack"; return 0; }
    if (N3MoveUnsafe(chr, cur) || N3MoveProtected(cur)) { *why = "current action unsafe / protected"; return 0; }
    const DWORD ms = MvHandGet(chr, id);
    *why = ms ? "learned" : "no chain point learned for this move yet";
    return ms;
}
static DWORD MvHandFlow(uint32_t chr, uint32_t id, uint32_t cur) {
    const char* why = ""; const DWORD ms = MvHandFlowWhy(chr, id, cur, &why);
    if (g_cfg_rp) {  // log once per (move, current action, reason)
        static uint32_t lid, lcur; static const char* lwhy;
        if ((id != lid || cur != lcur || why != lwhy) && RpOk()) Log("REPPROBE chr %u flow check: member 0x%X during 0x%X -> %lu ms (%s)", chr, id, cur, ms, why);
        lid = id; lcur = cur; lwhy = why;
    }
    return ms;
}
N3T_API int Nioh3Training_SetRepeatGap(int ms, int persist) {
    if (ms < 0) ms = 0; if (ms > MV_REP_GAP_MAX) ms = MV_REP_GAP_MAX;
    g_cfg_rep_gap = ms;
    Log("REPEAT gap %d ms%s", ms, persist ? " (saved to ini)" : "");
    if (persist) { HANDLE t = CreateThread(0, 0, MvRepGapSaveThread, 0, 0, 0); if (t) CloseHandle(t); }
    return ms;
}
struct MvGapSave { uint32_t chr; int ms; };
static DWORD WINAPI MvGapChrSaveThread(LPVOID p) {
    struct MvGapSave* g = (struct MvGapSave*)p; char ini[MAX_PATH], sec[40], v[16]; snprintf(ini, sizeof ini, "%s\\Nioh3Training.ini", g_dir);
    snprintf(sec, sizeof sec, "Moves.%u", g->chr); snprintf(v, sizeof v, "%d", g->ms); WritePrivateProfileStringA(sec, "RepeatGapMs", v, ini);
    WritePrivateProfileStringA(0, 0, 0, ini); HeapFree(GetProcessHeap(), 0, g); return 0;
}
// user #14309: per-boss gap (Boss X page). Clamped 0..10000 ms; persist = save [Moves.<chr>] RepeatGapMs. Returns the new value, -1 = table full / no boss.
N3T_API int Nioh3Training_GetRepeatGapChr(uint32_t chr) { return MvGapFor(chr); }
N3T_API int Nioh3Training_SetRepeatGapChr(uint32_t chr, int ms, int persist) {
    if (ms < 0) ms = 0; if (ms > MV_REP_GAP_MAX) ms = MV_REP_GAP_MAX;
    if (!MvGapPut(chr, ms)) return -1;
    Log("REPEAT chr %u gap %d ms%s", chr, ms, persist ? " (saved to ini)" : "");
    if (persist) {
        struct MvGapSave* g = (struct MvGapSave*)HeapAlloc(GetProcessHeap(), 0, sizeof *g);
        if (g) { g->chr = chr; g->ms = ms; HANDLE t = CreateThread(0, 0, MvGapChrSaveThread, g, 0, 0); if (t) CloseHandle(t); else HeapFree(GetProcessHeap(), 0, g); }
    }
    return ms;
}
// bridge 12958: game thread (pump). The native idle the boss gets during the gap runs ~6 s before the AI picks again (live 19:35: 1000 ms set,
// 6.0 s measured), so when the gap has passed and the boss is still in idle 0x2 the repeated move is started with SetActionID's forced
// transition 66C4A8(ctrl, id, 0, 0.0) (the KiBreakActFix path).
// human 2026-12-10 (RepeatProbe: Takeda Last 2 in Fight normally, 0x4E41 ran 4703 ms to its end before 0x4E44, the boss's own chain is at 2765 ms):
// in Fight normally the hand-over (#122170) needs an AI pick inside the move's recovery, and Takeda's AI makes none until the move has
// ended, so the whole recovery plays as a pause. With Between moves = Flow, inside a Last 2 / 3 cycle (no gap before the next member) the
// next member now starts at the learned chain point (MvHandGet, the same HANDOVER times the Stand still drill uses), counted from the
// first frame the member is read playing. The gap after the last member is unchanged. Not in Stand still (the drill does it there).
static void MvFlowTick(int i, DWORD now) {
    const uint32_t chr = (uint32_t)g_rep_chr[i], rep = (uint32_t)g_rep_id[i]; const uint64_t st = g_rep_fst[i];
    if (!chr || !rep || !st || g_rep_seq[i] || !g_cfg_rep_flow || g_rep_lastn[i] < 2 || g_rep_nlist[i] < 2 || MvRepStanding(chr)) { g_rep_ft0[i] = 0; return; }
    if (MvBossChr(st) != chr) { g_rep_fst[i] = 0; g_rep_ft0[i] = 0; return; }
    const uint32_t cur = ActIdOf(st);
    if (g_rep_fid[i] != rep) { g_rep_fid[i] = rep; g_rep_ft0[i] = 0; }
    if (cur == rep && !g_rep_ft0[i]) g_rep_ft0[i] = now ? now : 1;
    if (!g_rep_ft0[i]) return;  // not playing yet
    if (MvGapEff(i, chr) != 0) {  // the last member: when it is back at rest the round ends NOW, so the gap is the pause (was: ~6 s until the AI's next pick)
        if ((cur == 2 || MvRest(chr, cur)) && !g_rep_end[i]) {
            g_rep_end[i] = now ? now : 1; g_rep_st[i] = st; MvRoundReset(i); g_rep_ft0[i] = 0;
            if (RpOk()) Log("REPPROBE chr %u cycle end: 0x%X back at rest (0x%X), gap %d ms starts now", chr, rep, cur, MvGapEff(i, chr));
        }
        return;
    }
    const DWORD hm = MvHandGet(chr, rep), ran = now - g_rep_ft0[i];
    if (!hm || ran < hm) return;
    g_rep_ft0[i] = 0;  // one decision per member
    const uint32_t nx = g_rep_list[i][g_rep_li[i] % g_rep_nlist[i]];
    const char* why = cur == 0xFFFFFFFFu || cur == 2 || MvRest(chr, cur) ? "already back at rest" : !MvRepAtk(i, chr, cur) ? "not in an attack (reaction / step)"
                    : N3MoveUnsafe(chr, cur) || N3MoveProtected(cur) ? "current action unsafe / protected" : MvLastUnsafe(chr, nx) ? "next member unsafe" : MvChasing(st) ? "chasing" : 0;
    if (why) { if (RpOk()) Log("REPPROBE chr %u flow (Fight normally): no hand-over from 0x%X at %lu ms (learned %lu): %s, action 0x%X", chr, rep, ran, hm, why, cur); return; }
    MV_PREFORCE(st);
    const uint32_t id = MvRepNext(i);
    int ok = 1;
    __try { MV_FORCE(st, id); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    g_rep_last[i] = now ? now : 1; g_rep_end[i] = 0; MvRoundReset(i);
    LONG n = InterlockedIncrement(&g_rep_count[i]);
    if (n <= 500) Log("REPEAT chr %u flow: 0x%X -> 0x%X %lu ms in (the boss's own chain point, Fight normally)%s, action now 0x%X", chr, rep, id, ran, ok ? "" : " FAULTED", ActIdOf(st));
}
static __attribute__((noinline)) void MvRepTick(void) {
    __try { MvLastTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // human #68578 recorder (read only)
    DWORD now = GetTickCount();
    for (int i = 0; i < MV_REP_MAX; ++i) {
        if (!MvRepLive(i)) continue;  // Boss Match: only a repeat armed during the match (#59523)
        __try { MvFlowTick(i, now); } __except (EXCEPTION_EXECUTE_HANDLER) { g_rep_fst[i] = 0; }  // human 2026-12-10 Fight normally Flow
        uint32_t chr = (uint32_t)g_rep_chr[i], rep = (uint32_t)g_rep_id[i]; uint64_t st = g_rep_st[i];
        if (chr && rep && st && g_rep_seq[i]) {  // user #14423: sequence mode follows the real action every frame
            if (MvBossChr(st) != chr) { g_rep_st[i] = 0; g_rep_phase[i] = 0; continue; }
            const uint32_t cur = ActIdOf(st);
            if (MvSeqTrack(i, chr, cur, now) || !MvRest(chr, cur)) continue;  // the chain advances, or not back in idle yet: never forced
            // user #14462: forced only from the gap (phase 0), never again while a request is pending (phase 1 waits SEQ_START_MS, then the gap)
            const DWORD since = g_rep_end[i] ? now - g_rep_end[i] : 0;
            if (g_rep_phase[i] != 0 || !g_rep_end[i] || since < (DWORD)MvGapFor(chr)) continue;
            if (MvChasing(st)) continue;
            MV_PREFORCE(st);
            int ok = 1;
            __try { MV_FORCE(st, rep); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
            LONG n = InterlockedIncrement(&g_rep_count[i]);
            if (n <= 500) Log("REPEAT chr %u sequence forced head 0x%X after %lu ms idle (#%ld, gap %d ms)%s, now 0x%X", chr, rep, since, n, MvGapFor(chr), ok ? "" : " FAULTED", ActIdOf(st));
            MvSeqRequest(i, now, cur);  // forced from idle
            continue;
        }
        if (!chr || !rep || !st || !g_rep_end[i] || now - g_rep_end[i] < (DWORD)MvGapEff(i, chr)) continue;
        if (MvBossChr(st) != chr) { g_rep_st[i] = 0; continue; }
        if (MvChasing(st)) continue;  // user #13787: no repeat forced from range while aggro ON brings the boss closer
        uint32_t cur = ActIdOf(st);
        if (!MvRest(chr, cur)) { if (cur != 0xFFFFFFFFu) g_rep_st[i] = 0; continue; }
        rep = MvRepNext(i);  // human #68578
        int ok = 1;
        __try { MV_FORCE(st, rep); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
        LONG n = InterlockedIncrement(&g_rep_count[i]);
        if (n <= 500) Log("REPEAT chr %u forced 0x%X after %lu ms idle (#%ld, gap %d ms)%s, now 0x%X", chr, rep, now - g_rep_end[i], n, MvGapFor(chr), ok ? "" : " FAULTED", ActIdOf(st));
        g_rep_last[i] = now ? now : 1; g_rep_end[i] = 0; g_rep_st[i] = 0; MvRoundReset(i);
    }
}
static void MvLoadPrefs(const char* ini) {
    g_cfg_rep_flow = GetPrivateProfileIntA("Training", "RepeatFlow", 1, ini) ? 1 : 0;  // human #122193
    { int gap = (int)GetPrivateProfileIntA("Training", "RepeatGapMs", 1000, ini); g_cfg_rep_gap = gap < 0 ? 0 : gap > MV_REP_GAP_MAX ? MV_REP_GAP_MAX : gap; }
    for (int i = 0; i < N3_MOVE_COUNT; ++i) {
        char section[40], key[24];
        if (i == 0 || kN3Moves[i].chr != kN3Moves[i - 1].chr) {  // user #14309: per-boss gap, once per character
            snprintf(section, sizeof section, "Moves.%u", kN3Moves[i].chr);
            const int gap = (int)GetPrivateProfileIntA(section, "RepeatGapMs", -1, ini);
            if (gap >= 0) MvGapPut(kN3Moves[i].chr, gap > MV_REP_GAP_MAX ? MV_REP_GAP_MAX : gap);
        }
        MvIniKey(kN3Moves[i].chr, kN3Moves[i].id, section, sizeof section, key, sizeof key);
        int value = (int)GetPrivateProfileIntA(section, key, -1, ini);
        if (value == 0 || value == 1) {
            InterlockedExchange(&g_mv_pref[i], value ? 1 : 2);
            if (!value && !N3MoveProtected(kN3Moves[i].id)) InterlockedExchange(&g_mv_install_pending, 1);
        }
    }
}
static void MvTick(void) {
    LONG cur = g_tr.active ? (LONG)g_tr.chr : 0;
    if (!cur) for (int i = g_nsp - 1; i >= 0; --i) if (g_sp_actor[i] && g_sp_chr[i]) { cur = (LONG)g_sp_chr[i]; break; }  // bridge 12666: summoned (no session) boss
    InterlockedExchange(&g_mv_current_chr, cur);
    if (InterlockedExchange(&g_mv_install_pending, 0)) MvInstall();
}
