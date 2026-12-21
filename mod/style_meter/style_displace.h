// human 2026-11-25 (prototype, live-tuned 2026-11-25 round 2): "Displacement!" = a move that carries the player out of a boss
// attack and into a counter in one motion (Switch Glaive Just Reprisal, Sword Swift Step Heavy, teleports behind the boss). Pure state
// machine (tests/style_displace_test.c), fed once per FRAMEPROBE tick by the game glue with:
//   run / use / act  the player's action run key, its use key (SmChainStep: lead-in + follow-up segments of one skill = one use), act id
//   elig             1 = this run may be a displacement move: a skill row (SmSkillRow, not the universal deflect) or an act in DisplaceActs
//   pl / plOk        player position, horizontal plane (actor+0x110 x and z, cm)
//   win              a boss hit window is open this tick (SmCapture's g_sm_enemy)
//   boss / bossOk    position (x, z, cm) of the boss whose window is open (nearest one if several; while no window: the nearest boss slot)
//   took             the player lost HP this tick
//   hits             the player's hits that took HP off a boss this tick (the follow-up)
//   avoid            SM_AV_* that SmDodgeStepEx returned this tick (Dodge! / Counter! / Deflect! of the same window)
//   move             this run is a move: it opened an attack window, or is a skill row / guardian spirit / ninjutsu (not a transition run)
// Rule. A span = a use that is a move plus the non-move runs after it for up to tailMs (the transition runs of a cancel: live, Swift Step
// Heavy cancelled = 25563 > 10493 > 2096 > 1775 > 2066 > 2069 > 2070 > Y attack, 1-8 frames each). An eligible span that was in range of
// the boss (distance <= threatCm when its hit window opened) and saw the window close without damage (and no damage within graceMs before
// the use: knockdown / get-up i-frames are not an evade) becomes a candidate; so does one whose window is still open when the next move
// starts (then that move is its first follow-up). Its first landed hit on a boss within followMs of the window close, in the same use or
// at most followRuns MOVES later (transition runs do not count), decides it: the player got >= minCm from where the use started (farthest
// point until the hit: a step through the boss ends close to where it started) AND the bearing of the player seen from the boss turned by
// >= angDeg from the use's start to the hit (a straight lunge or a roll away does not turn it) -> SM_DP_AWARD. A DisplaceActs move (known
// to reposition) uses listMinCm / listAngDeg instead. Anything else (damage, timeout, too many moves, too little motion) -> SM_DP_MISS.
// The window's own avoid (if any) is held while the candidate is open (o->ate): on an award it is replaced by Displacement (not paid), on
// a miss it is always released (o->release) - as a Dodge! when it was a Counter! of a move that displaced (Counter! is for parry skills).
// A hit that lands before the window closes (fast counters) is remembered and decides the candidate at the close.
#ifndef STYLE_DISPLACE_H
#define STYLE_DISPLACE_H
#include <stdint.h>
#include <math.h>
#include "style_meter.h"
#define SM_VAR_DISPLACE 0xFFFFFF05u  // variety pseudo id (next to SM_VAR_KI)
#define SM_LOOP_DISPLACE 0xFFFFFF05u // loop sequence pseudo id (next to SM_LOOP_COUNTER)

#define SM_DP_PTS 120         // [StyleMeter] DisplacePts: replaces the window's Dodge! / Counter! (45) (human 2026-12-01: 120, hard to pull off; was 100, 80, 65)
#define SM_DP_TRI_N 3          // [StyleMeter] DisplaceStreakN: every this many displacements landed with no repetition penalty ... (human 2026-11-26)
#define SM_DP_TRI_PTS 200      // ... DisplaceStreakPts: ... this flat bonus the first time (human 2026-12-01: 200, was 150, 80)
#define SM_DP_TRI_STEP 50      // ... DisplaceStreakStepPts: each later streak bonus of the run pays this much more (human 2026-12-01: 3rd 200, 6th 250, 9th 300, ..)
#define SM_DP_FOLLOW_MS 1500  // DisplaceFollowMs: the counter hit must land this soon after the boss's hit window closed (live 2026-11-25:
                              // Swift Step Heavy's slash lands ~850 ms into it, 0.93 / 0.98 s after a window that closed early in the step;
                              // a cancel's Y attack 0.9 .. 1.25 s after; 900 ms missed 2 of 7 clean uses)
#define SM_DP_FOLLOW_RUNS 1   // DisplaceFollowRuns: ... in the same use or this many MOVES after it (a cancel into another move). Only a run
                              // that is a move counts (attack window / skill row / hit): the cancel's transition runs (10493 2096 1775 2066
                              // 2069 2070, 1-8 frames each, no attack window) are not moves
#define SM_DP_MIN_CM 150      // DisplaceMinCm: farthest from the use's start until the hit (was 250: Swift Step that went behind the boss
                              // from 1.4-1.7 m away measured 2.04 / 2.25 m; was 200: human 2026-11-26 Fists defensive drop 25383 > 25384
                              // around Ibaraki Doji (94 / 98 deg, follow-up landed) travels 1.85 m. A deflect is not eligible; the
                              // bearing test still rejects a straight lunge / backstep)
#define SM_DP_ANG_DEG 60      // DisplaceAngleDeg: turn around the boss (bearing change) from the use's start to the hit
#define SM_DP_LIST_MIN_CM 100 // DisplaceListMinCm / DisplaceListAngleDeg: the same test for a DisplaceActs move (known to reposition: a short
#define SM_DP_LIST_ANG_DEG 0  //   or point-blank step through the boss still counts; the bearing is noise that close to the boss's centre)
#define SM_DP_THREAT_CM 500   // DisplaceThreatCm: the player was this close to the attacking boss when its hit window opened
#define SM_DP_GRACE_MS 1500   // no damage this long before the use (knockdown i-frames)
#define SM_DP_TAIL_MS 800     // DisplaceTailMs: non-move runs this long after the displacement use still belong to it (a boss window that
                              // opens or closes during a cancel's transition runs is the displacement's)
#define SM_DP_EVADE_LIST_MS 150  // human 2026-11-26: a plain dodge (i-frame run that is not a move, outside the displacement use) ends the
                              // span / the candidate. After a DisplaceActs move only an i-frame run longer than this does (Swift Step
                              // Heavy's cancel runs 10493 2096 1775 2066 .. have i-frames but last 1-8 frames each; a roll ~20 frames)
#define SM_DP_ACTS 16
// DisplaceActs defaults (human 2026-11-25 live test, Sword vs Demon of Pride): Swift Step Heavy = 25563 (0x63DB, the step, 117-250 ms,
// 1.2-4.6 m, skill word 0xCCF6) -> 25564 (0x63DC, the slash, its hits ~850 ms in). Both are one use (same skill word, SmChainStep).
#define SM_DP_DEFAULT_ACTS "25563,25564"
enum { SM_DP_NONE = 0, SM_DP_AWARD = 1, SM_DP_MISS = 2 };
enum { SM_DPM_DAMAGE = 1, SM_DPM_LATE = 2, SM_DPM_RUNS = 3, SM_DPM_MOTION = 4, SM_DPM_ANGLE = 5, SM_DPM_OFF = 6, SM_DPM_EVADE = 7, SM_DPM_COUNTER = 8 };

// ctrOnly ([StyleMeter] DisplaceCounterOnly, human 2026-11-27, Just Reprisal): 1 = a counter move (its avoid is a Counter!: a skill with
// i-frames in the boss's window) that is not a DisplaceActs move pays its Counter! only, never a Displacement!; 0 = the old rule
typedef struct { int on; float pts; int triN; float triPts; int followMs, followRuns, minCm, angDeg, listMinCm, listAngDeg, threatCm, graceMs, tailMs, triStep; uint32_t acts[SM_DP_ACTS]; int nActs; int ctrOnly; } SmDispCfg;
// move: this tick's run is a move (an attack window opened / a skill row / a guardian spirit / ninjutsu), not a transition run
// ifr: the player has i-frames this tick (a dodge run that is not part of the displacement use ends it)
// skw: the use's skill word (SmSkillWord), 0 = none / unknown. human 2026-12-01: one action id can belong to two skills (Samurai 25376 =
// the counter skill 0xF53B's stance AND Flowing Shadow 0x17FA on the other weapon), so a learned counter move is (act, skw), not act alone.
typedef struct { uint64_t run, use; uint32_t act, skw; int elig, move, ifr; int plOk; float pl[2]; int win; int bossOk; float boss[2]; int took, hits, avoid; uint64_t noUse; } SmDispIn;
// conv: this tick's avoid (not held) is a Counter! of a DisplaceActs move: the glue pays it as a Dodge! (Counter! is for parry skills)
// asDodge: the released held Counter! was turned into a Dodge! (a displacement move that only missed the follow-up)
// ctr (human 2026-11-27, Just Reprisal): a Counter! of a move that is not a DisplaceActs move ended / never opened a candidate: a counter
// move that repositions is paid its Counter! only, never a Displacement! on top
typedef struct { uint32_t act; int why, runs, release, ate, replaced, conv, asDodge, listed, ctr; double ago; float moved, ang, dist0; } SmDispOut;
typedef struct {
    uint64_t run, use; uint32_t act; int runOn; double lastDmg;
    int evOn; uint64_t evRun; double evT0;    // the current run is an evade run (i-frames, not a move) since evT0
    double uT0; int uOn, uP0ok; float uP0[2], uB0[2]; int uMove;      // the use in progress: start, and whether it showed itself a move
    uint64_t sUse; uint32_t sAct, sSkw; int sLive, sElig, sListed; double sT0, sLast;  // the span: a move and the transition runs after it
    int p0ok; float p0[2], b0[2], sMax;      // player / boss at the span start, farthest the player got from that start
    int winSeen, winOk, dmg; float dist0;     // the span saw a boss window open / it was in range then / damage since the span started
    int pre; float preP[2], preB[2];          // a hit landed while the window was still open (geometry at that hit)
    int pend, runsAfter, held, pListed; double tClose; uint32_t pAct, pSkw; uint64_t pUse; float pP0[2], pB0[2], pDist0, pMax, pAng;
    int pWinOpen; double tAvClose;         // human 2026-12-06: the candidate's own boss window is still open / closed at (its avoid may still come)
    uint64_t noUse[2]; int noN;               // human 2026-12-06: uses that guarded a hit / were the Block Counter! (never a candidate)
    uint32_t ctrActs[32], ctrSkw[32]; int ctrN;  // ctrOnly: moves (act + skill word) seen with a Counter! avoid (learned; a later use of the SAME skill out of reach is still a counter move)
} SmDisp;

static inline int SmDispParseActs(SmDispCfg* c, const char* q) {
    c->nActs = 0;
    while (*q && c->nActs < SM_DP_ACTS) {
        while (*q == ',' || *q == ' ') ++q;
        unsigned long v = 0; int any = 0; const int hex = q[0] == '0' && (q[1] == 'x' || q[1] == 'X'); if (hex) q += 2;
        for (;; ++q, any = 1) { const char ch = *q; int dv;
            if (ch >= '0' && ch <= '9') dv = ch - '0'; else if (hex && ch >= 'a' && ch <= 'f') dv = ch - 'a' + 10; else if (hex && ch >= 'A' && ch <= 'F') dv = ch - 'A' + 10; else break;
            v = v * (hex ? 16u : 10u) + (unsigned)dv; }
        if (!any) break;
        if (v) c->acts[c->nActs++] = (uint32_t)v;
    }
    return c->nActs;
}
static inline void SmDispCfgDefaults(SmDispCfg* c) {
    c->on = 1; c->pts = (float)SM_DP_PTS; c->triN = SM_DP_TRI_N; c->triPts = (float)SM_DP_TRI_PTS; c->followMs = SM_DP_FOLLOW_MS; c->followRuns = SM_DP_FOLLOW_RUNS; c->minCm = SM_DP_MIN_CM;
    c->angDeg = SM_DP_ANG_DEG; c->listMinCm = SM_DP_LIST_MIN_CM; c->listAngDeg = SM_DP_LIST_ANG_DEG; c->threatCm = SM_DP_THREAT_CM;
    c->graceMs = SM_DP_GRACE_MS; c->tailMs = SM_DP_TAIL_MS; c->triStep = SM_DP_TRI_STEP; SmDispParseActs(c, SM_DP_DEFAULT_ACTS); c->ctrOnly = 1;
}
static inline void SmDispCfgClamp(SmDispCfg* c) {
    if (c->pts < 0) c->pts = 0; if (c->triN < 0) c->triN = 0; if (c->triPts < 0) c->triPts = 0; if (c->triStep < 0) c->triStep = 0; if (c->followMs < 100) c->followMs = 100; if (c->followMs > 3000) c->followMs = 3000;
    if (c->followRuns < 0) c->followRuns = 0; if (c->followRuns > 4) c->followRuns = 4; if (c->minCm < 0) c->minCm = 0;
    if (c->angDeg < 0) c->angDeg = 0; if (c->angDeg > 180) c->angDeg = 180; if (c->listMinCm < 0) c->listMinCm = 0;
    if (c->listAngDeg < 0) c->listAngDeg = 0; if (c->listAngDeg > 180) c->listAngDeg = 180; if (c->threatCm < 100) c->threatCm = 100;
    if (c->graceMs < 0) c->graceMs = 0; if (c->tailMs < 0) c->tailMs = 0; if (c->tailMs > 2000) c->tailMs = 2000;
    if (c->nActs < 0) c->nActs = 0; if (c->nActs > SM_DP_ACTS) c->nActs = SM_DP_ACTS;
}
static inline void SmDispReset(SmDisp* d) { uint8_t* p = (uint8_t*)d; for (unsigned i = 0; i < sizeof *d; ++i) p[i] = 0; d->lastDmg = -1e18; }
// a DisplaceActs entry (curated ids of displacement moves: relaxed motion test; ids that are not skill rows become eligible)
static inline int SmDispListed(const SmDispCfg* c, uint32_t act) { for (int i = 0; i < c->nActs; ++i) if (c->acts[i] == act) return 1; return 0; }
static inline float SmDispDist(const float* a, const float* b) { const float dx = a[0] - b[0], dz = a[1] - b[1]; return sqrtf(dx * dx + dz * dz); }
// |bearing change| of the player around the boss, degrees 0..180: player p0 seen from boss b0, then p1 seen from b1
static inline float SmDispTurn(const float* p0, const float* b0, const float* p1, const float* b1) {
    const float a0 = atan2f(p0[0] - b0[0], p0[1] - b0[1]), a1 = atan2f(p1[0] - b1[0], p1[1] - b1[1]);
    float d = (a1 - a0) * 57.2957795f;
    while (d > 180.f) d -= 360.f; while (d < -180.f) d += 360.f;
    return d < 0 ? -d : d;
}
static inline int SmDispMotionOk(const SmDispCfg* c, int listed, float moved, float ang) {
    return moved >= (float)(listed ? c->listMinCm : c->minCm) && ang >= (float)(listed ? c->listAngDeg : c->angDeg);
}
// A candidate that did not become a Displacement. Its held avoid is ALWAYS released for the glue to pay (never dropped); a held Counter!
// of a move that did displace (a DisplaceActs move, or the motion test passed so far) is released as a Dodge!: Counter! is for parry skills.
static inline int SmDispEnd(SmDisp* d, const SmDispCfg* c, SmDispOut* o, int why, double t) {
    o->act = d->pAct; o->why = why; o->runs = d->runsAfter; o->ago = t - d->tClose; o->dist0 = d->pDist0; o->listed = d->pListed;
    if (!o->moved) { o->moved = d->pMax; o->ang = d->pAng; }
    o->release = d->held;
    if (d->held == SM_AV_COUNTER && (d->pListed || SmDispMotionOk(c, 0, d->pMax, d->pAng))) { o->release = SM_AV_DODGE; o->asDodge = 1; }
    d->held = 0; d->pend = 0;
    return SM_DP_MISS;
}
static inline int SmDispCtrKnown(const SmDisp* d, uint32_t act, uint32_t skw) { for (int i = 0; i < d->ctrN; ++i) if (d->ctrActs[i] == act && d->ctrSkw[i] == skw) return 1; return 0; }
static inline void SmDispCtrLearn(SmDisp* d, uint32_t act, uint32_t skw) {
    if (!act || SmDispCtrKnown(d, act, skw)) return;
    const int i = d->ctrN < 32 ? d->ctrN++ : (int)(act % 32); d->ctrActs[i] = act; d->ctrSkw[i] = skw;
}
static inline int SmDispJudge(SmDisp* d, const SmDispCfg* c, SmDispOut* o, double t, const float* p, const float* b) {
    if (c->ctrOnly && !d->pListed && SmDispCtrKnown(d, d->pAct, d->pSkw)) return SmDispEnd(d, c, o, SM_DPM_COUNTER, t);  // a counter move: no Displacement!
    const float m = SmDispDist(d->pP0, p);
    o->moved = m > d->pMax ? m : d->pMax; o->ang = SmDispTurn(d->pP0, d->pB0, p, b);
    if (o->moved < (float)(d->pListed ? c->listMinCm : c->minCm)) return SmDispEnd(d, c, o, SM_DPM_MOTION, t);
    if (o->ang < (float)(d->pListed ? c->listAngDeg : c->angDeg)) return SmDispEnd(d, c, o, SM_DPM_ANGLE, t);
    o->act = d->pAct; o->why = 0; o->runs = d->runsAfter; o->ago = t - d->tClose; o->dist0 = d->pDist0; o->listed = d->pListed;
    o->release = 0; o->replaced = d->held; d->held = 0; d->pend = 0;  // the held avoid becomes the Displacement
    return SM_DP_AWARD;
}
// the span's boss window closed clean (or a new move started while it was still open): the span's use is a candidate
static inline int SmDispCand(SmDisp* d, const SmDispCfg* c, SmDispOut* o, double t, int avoid) {
    d->pend = 1; d->runsAfter = 0; d->tClose = t; d->pAct = d->sAct; d->pSkw = d->sSkw; d->pUse = d->sUse; d->pDist0 = d->dist0; d->held = 0; d->pListed = d->sListed;
    d->pP0[0] = d->p0[0]; d->pP0[1] = d->p0[1]; d->pB0[0] = d->b0[0]; d->pB0[1] = d->b0[1]; d->pMax = d->sMax; d->pAng = 0.f;
    d->pWinOpen = 0; d->tAvClose = t;
    // human 2026-12-06: "if you deflect, that's a deflect on that attack": a deflected attack is never a displacement's attack; its
    // Deflect! is paid at once (never held), a displacement can only come from a later attack
    if (avoid == SM_AV_DEFLECT) { d->pend = 0; d->pre = 0; return SM_DP_NONE; }
    if (c->ctrOnly && avoid == SM_AV_COUNTER && !d->pListed) { SmDispCtrLearn(d, d->pAct, d->pSkw); d->pend = 0; d->pre = 0; o->ctr = 1; o->act = d->pAct; return SM_DP_NONE; }  // counter move: Counter! only
    if (avoid) { d->held = avoid; o->ate = 1; }
    if (d->pre) { d->pre = 0; return SmDispJudge(d, c, o, t, d->preP, d->preB); }
    return SM_DP_NONE;
}
// human 2026-12-06 (log 00:44:49: the guard that blocked a hit, 0xAC06, was a candidate and held the window's Deflect! 1.2 s while the
// meter drained): a use that guarded a hit or was the Block Counter! is not a displacement; a later move (a cancel) still can be.
static inline int SmDispNo(const SmDisp* d, uint64_t use) { return use && (d->noUse[0] == use || d->noUse[1] == use); }
static inline void SmDispSpan(SmDisp* d, const SmDispIn* in, double t) {
    d->sUse = in->use; d->sAct = in->act; d->sSkw = in->skw; d->sLive = 1; d->sElig = d->sListed = 0; d->sT0 = d->uT0; d->sLast = t;
    d->p0ok = d->uP0ok; d->p0[0] = d->uP0[0]; d->p0[1] = d->uP0[1]; d->b0[0] = d->uB0[0]; d->b0[1] = d->uB0[1]; d->sMax = 0.f;
    d->winSeen = d->winOk = d->pre = 0; d->dmg = in->took || d->lastDmg >= d->uT0;
}
static inline __attribute__((always_inline, nodebug)) void SmDispNewUse(SmDisp* d, const SmDispIn* in, const double t) {
    d->uOn = 1; d->use = in->use; d->uT0 = t; d->uMove = 0;
    d->uP0ok = in->plOk && in->bossOk; if (d->uP0ok) { d->uP0[0] = in->pl[0]; d->uP0[1] = in->pl[1]; d->uB0[0] = in->boss[0]; d->uB0[1] = in->boss[1]; }
}
static inline __attribute__((always_inline, nodebug)) void SmDispTrack(SmDisp* d, const SmDispIn* in) {
    if (d->sLive && d->p0ok && in->plOk) { const float m = SmDispDist(d->p0, in->pl); if (m > d->sMax) d->sMax = m; }
    if (d->pend && in->plOk) { const float m = SmDispDist(d->pP0, in->pl); if (m > d->pMax) d->pMax = m;
                               if (in->bossOk) d->pAng = SmDispTurn(d->pP0, d->pB0, in->pl, in->boss); }
}
static inline __attribute__((always_inline, nodebug)) void SmDispWinOpen(SmDisp* d, const SmDispCfg* c, const SmDispIn* in) {
    if (!d->winSeen) { d->winSeen = 1; d->winOk = d->p0ok && in->plOk && in->bossOk && SmDispDist(in->pl, in->boss) <= (float)c->threatCm;
                       d->dist0 = in->plOk && in->bossOk ? SmDispDist(in->pl, in->boss) : -1.f; }
    if (in->hits > 0 && d->winOk && !d->pre && in->plOk && in->bossOk) {  // a fast counter: the hit came before the window closed
        d->pre = 1; d->preP[0] = in->pl[0]; d->preP[1] = in->pl[1]; d->preB[0] = in->boss[0]; d->preB[1] = in->boss[1];
    }
}
static inline int SmDispStep(SmDisp* d, const SmDispCfg* c, double t, const SmDispIn* in, SmDispOut* o) {
    o->ate = o->release = o->replaced = o->conv = o->asDodge = o->listed = o->ctr = 0; o->why = 0; o->moved = o->ang = 0.f;
    if (!c->on) { const int r = d->pend ? SmDispEnd(d, c, o, SM_DPM_OFF, t) : SM_DP_NONE; SmDispReset(d); return r; }
    int r = SM_DP_NONE;
    if (in->took) {  // damage ends everything: a candidate pays its held avoid (it was a real avoid of the earlier window)
        d->lastDmg = t; d->dmg = 1;
        if (d->pend) return SmDispEnd(d, c, o, SM_DPM_DAMAGE, t);
    }
    if (in->noUse && !SmDispNo(d, in->noUse)) { d->noUse[d->noN & 1] = in->noUse; d->noN++; }
    if (!d->runOn || in->run != d->run) { d->runOn = 1; d->run = in->run; d->act = in->act; }
    if (!d->uOn || in->use != d->use) {  // a new use (a later segment of the same use keeps the use's start)
        SmDispNewUse(d, in, t);
    }
    const int mv = in->move || in->elig || in->hits > 0;
    // human 2026-11-26: a plain dodge outside the displacement use (Takeda: martial art, then a roll through the grab, then an attack was
    // paid as the martial art's Displacement with the roll's travel). The skill / attack itself must carry the player out: an evade run
    // ends a span (its window is not the skill's) and a candidate that waits for its hit (the hit is the roll's).
    if (in->ifr && !mv) { if (!d->evOn || d->evRun != in->run) { d->evOn = 1; d->evRun = in->run; d->evT0 = t; } } else d->evOn = 0;
    if (d->evOn) {
        const double ev = t - d->evT0;
        if (d->sLive && in->use != d->sUse && ev >= (d->sListed ? (double)SM_DP_EVADE_LIST_MS : 0.0)) { d->sLive = 0; d->winSeen = d->pre = 0; }
        if (d->pend && in->use != d->pUse && ev >= (d->pListed ? (double)SM_DP_EVADE_LIST_MS : 0.0)) return SmDispEnd(d, c, o, SM_DPM_EVADE, t);
    }
    if (d->sLive && in->use == d->sUse) { d->sLast = t; d->sAct = in->act; }
    else if (mv && !d->uMove) {  // this use shows itself a move: it is the follow-up of a candidate, and the start of a new span
        d->uMove = 1;
        if (d->pend && in->use != d->pUse && ++d->runsAfter > c->followRuns) r = SmDispEnd(d, c, o, SM_DPM_RUNS, t);
        int claimed = 0;
        if (d->sLive && d->winSeen && d->sElig && !SmDispNo(d, d->sUse) && d->winOk && !d->dmg && !d->pend && r == SM_DP_NONE) {
            // the displacement's boss window is still open while the follow-up starts: the candidate opens now (a hit of that window
            // still ends it as damage; its avoid, at the real close, is held below), this move is its first follow-up
            r = SmDispCand(d, c, o, t, 0); claimed = 1; if (d->pend) d->pWinOpen = 1;
            if (d->pend) { d->runsAfter = 1; if (d->runsAfter > c->followRuns) r = SmDispEnd(d, c, o, SM_DPM_RUNS, t); }
        }
        SmDispSpan(d, in, t);
        if (claimed) { d->winSeen = 1; d->winOk = 0; }  // that window is the old span's, not this move's
    }
    else if (d->sLive && t - d->sLast > (double)c->tailMs) { d->sLive = 0; d->winSeen = d->pre = 0; }  // not a cancel: the span ends
    if (d->sLive && in->use == d->sUse) {
        if (in->elig && d->sT0 - d->lastDmg > (double)c->graceMs) d->sElig = 1;  // any tick of the use (the row can be unreadable on its first tick)
        if (SmDispListed(c, in->act)) d->sListed = 1;
        if (in->skw && !d->sSkw) d->sSkw = in->skw;  // the skill row can be unreadable on the use's first tick
    }
    SmDispTrack(d, in);
    // a Counter! of a DisplaceActs move that is not held (no candidate: out of range, a window the span did not see open, ...) is a Dodge!
    if (in->avoid == SM_AV_COUNTER && d->sLive && d->sListed) o->conv = 1;
    if (c->ctrOnly && in->avoid == SM_AV_COUNTER && d->sLive && !d->sListed) SmDispCtrLearn(d, d->sAct, d->sSkw);
    if (r == SM_DP_MISS) return r;
    if (d->pend && t - d->tClose > (double)c->followMs) return SmDispEnd(d, c, o, SM_DPM_LATE, t);
    if (d->sLive && in->win) {
        SmDispWinOpen(d, c, in);
    } else if (d->sLive && d->winSeen) {  // the window closed this tick: a candidate when clean
        d->winSeen = 0;
        if (d->pend && d->pWinOpen) { d->pWinOpen = 0; d->tAvClose = t; }  // the claimed candidate's window closed: its avoid comes now
        if (!d->pend && d->sElig && !SmDispNo(d, d->sUse) && d->winOk && !d->dmg) { const int q = SmDispCand(d, c, o, t, in->avoid); if (q) return q; }
        d->pre = 0;
    }
    if (c->ctrOnly && d->pend && in->avoid == SM_AV_COUNTER && !o->ate && !d->held && !d->pListed) { SmDispCtrLearn(d, d->pAct, d->pSkw); d->pend = 0; o->ctr = 1; o->act = d->pAct; return r; }  // counter move: Counter! only
    if (d->pend && in->avoid == SM_AV_DEFLECT && !o->ate && !d->held && (d->pWinOpen || t - d->tAvClose <= 100.0)) { d->pend = 0; d->pre = 0; return r; }  // human 2026-12-06: its attack was deflected: no displacement, Deflect! paid
    if (d->pend && in->avoid && in->avoid != SM_AV_DEFLECT && !o->ate && !d->held) { d->held = in->avoid; o->ate = 1; o->conv = 0; }  // the avoid closed a tick later
    if (d->pend && in->hits > 0 && t > d->tClose) {
        if (!in->plOk || !in->bossOk) return SmDispEnd(d, c, o, SM_DPM_MOTION, t);
        return SmDispJudge(d, c, o, t, in->pl, in->boss);
    }
    return r;
}
// Pay an award: a step of the displacement move's own use in the loop sequence (like the avoid counter: Just Reprisal x3 in a row is
// looped, scores 0 and costs loopPts), then the points; a scored one is a distinct move for the variety count.
static inline float SmOnDisplace(SmState* s, const SmCfg* c, const SmDispCfg* dc, double t, uint32_t act, uint64_t use) {
    s->lastEvent = t;
    // same use as the counter hit: that hit already stepped the loop (SmLoopUse returns its verdict). A follow-up of another use stepped
    // the loop with its own key; SmLoopUse here would start a new use and reset its multi-hit count, so the displacement is one pseudo step.
    // tier (human 2026-11-25): S+ looped = 0, A = LoopHalfPct %, D..B / zero-Ki loop on a human boss = full
    const int tier = s->lpOn && s->lpRun == use ? s->lpPen : SmLoopEvent(s, c, SM_LOOP_DISPLACE);
    (void)act;
    if (dc->pts <= 0.f) return 0.f;
    // human 2026-11-26: every DisplaceStreakN (3) displacements landed, a DisplaceStreakPts (200) bonus on top, DisplaceStreakStepPts (50) more each later time in the run. A displacement the repetition
    // penalty applies to (looped at A or S+: half or none) neither counts nor pays it (same move repeated without a penalty, e.g. at D..B, counts).
    float tri = 0.f;
    if (dc->triN > 0 && tier == SM_LP_NONE && ++s->dispLanded % (uint32_t)dc->triN == 0 && dc->triPts > 0.f) {
        tri = SmAdd(s, c, dc->triPts + (float)dc->triStep * (float)s->dispStreaks, SM_PC_DISPLACE); s->dispStreaks++; s->dispStreakLast = tri; s->lastScore = t; }  // human 2026-12-01: the bonus grows each time
    const float p = SmLoopScale(s, c, tier, dc->pts);
    if (!(p > 0.f)) return tri;
    const float gain_ = SmAdd(s, c, p, SM_PC_DISPLACE) + tri; s->lastScore = t; s->displaces++;
    SmVarietyMove(s, c, t, SM_VAR_DISPLACE);
    return gain_;
}
#endif
