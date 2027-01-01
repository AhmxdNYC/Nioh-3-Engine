// slots.h - [GroupAI] attack slots: how many enemies may swing at you at once, and who is next (user 2026-12-23: 3, the others get ready while they wait).
// A slot is taken from the moment an enemy may attack (he still walks in) until his last hit is over; being hit, dying or not getting there gives it back at once.
// Whoever is refused stays READY. As soon as a slot is free the best ready enemy is CALLED (his countdown is set to 0, he wants to attack in the same frame), so the
// next wind-up starts while the last attacker recovers. Two attacks never ARRIVE within GapMs of each other (the walk in is counted). Whoever wants to attack without a slot -
// his ran out because he could not reach you, or he was let go far away and is near now - has to ask again. Shots from range and one grab come on top.
// Pure (tests/ai/slots_test.c); the game side is group_ai.h (the two hooks) and slots_tick.h (measuring, calling, the log).
#pragma once
// Bow (motions 20xxx), musket (21xxx), hand cannon and the like (22xxx, 23xxx): the soldiers of one file share all of it, whatever they carry. A shot belongs only to somebody whose hands hold the
// thing already (2026-12-26 22:07: "a bandit did a musket fire animation but no musket in his hand": act 4F0A, a grab catch with motion 21021, played by a swordsman)
static int SlGun(int motion) { return motion >= 20000 && motion < 24000; }
// And the other way round (user 2027-01-01, 15:18: a skeleton "not putting away the cannon and swinging it around like a weapon", 14:16 and 15:14: "fell over as if stunned .. when switching weapons"): whoever holds a bow or a gun,
// or is drawing or stowing one (motion 14, a step of its own), starts nothing else than a move with that same thing. The game puts it away itself, with its animation, and only then his sword is in his hands
#define SL_STOW 14
static int SlHands(int motionNow) { return SlGun(motionNow) || motionNow == SL_STOW; }   // his hands are full
static int SlNoGun(int motionNow, int motionNew) { return motionNow == SL_STOW || ((SlGun(motionNew) || SlGun(motionNow)) && motionNow / 1000 != motionNew / 1000); }
#include <math.h>
#include <stdint.h>
#include <string.h>

enum { SL_N = 64 };
static uint64_t SlSince(uint64_t now, uint64_t t) { return now > t ? now - t : 0; }   // two threads, two clocks read a moment apart: never below zero
enum { SL_ALLOW = 0, SL_FULL = 1, SL_GAP = 2, SL_FAR = 3 };
enum { SL_ST_FREE = 0, SL_ST_SWING = 1, SL_ST_TAIL = 2, SL_ST_HIT = 3 };   // nothing / his attack is live / recovery / being hit
typedef struct {
    int cap, bigN, bigCap;         // slots; in a fight of bigN or more: bigCap
    int gapMs;                     // two attacks start at least this far apart
    int nearCm;                    // farther away than this he may not take the last free slot
    int approachMs, approachFarMs; // how long a slot waits for him to start swinging (near / far)
    int linkMs;                    // the slot stays his this long after a hit: his own combo goes on
    int pressMs, pressN;           // fewer than SlFloor attackers for pressMs in a fight of pressN+ = somebody is called although nobody asked
} SlCfg;
typedef struct {
    uint64_t c, seenT, grantT, swingT, wantT, callT;   // character; last measured; allowed at; last live swing; refused since; called at
    uint64_t etaT, bestT, lateT;                       // he gets to you about then; last time he came closer; his slot ran out
    int grantD, bestD;                                 // distance when allowed, the nearest since
    float ang; int d;                                  // bearing around the player (deg), distance (cm)
    uint8_t st, shot, flank, boss, aware, able, chase, blk; // SL_ST_*; shoots from here; stands on your flank; a human boss; in the fight; may be called; you run and he is only behind you; others stand between him and you in a narrow place (lane.h)
} SlE;
typedef struct { SlE e[SL_N]; uint64_t lastT, lastC, startT, startC, lowT; int live; } SlTab;   // last permission, last attack that started

static SlE* SlFind(SlTab* t, uint64_t c) { for (int i = 0; i < SL_N; ++i) if (t->e[i].c == c) return &t->e[i]; return 0; }
static SlE* SlGet(SlTab* t, uint64_t c, uint64_t now) {   // his entry; a new one takes a free place, else the one not seen for longest
    if (!c) return 0;
    SlE* e = SlFind(t, c); if (e) return e;
    int k = -1; for (int i = 0; i < SL_N; ++i) { if (!t->e[i].c) { k = i; break; } if (!t->e[i].grantT && t->e[i].st != SL_ST_SWING && (k < 0 || t->e[i].seenT < t->e[k].seenT)) k = i; }
    if (k < 0) return 0;   // everybody in it has a turn: he waits
    e = &t->e[k]; memset(e, 0, sizeof *e); e->c = c; e->seenT = now; return e;
}
static int SlCap(const SlCfg* g, int live) { return g->bigN > 0 && live >= g->bigN && g->bigCap > g->cap ? g->bigCap : g->cap; }
// how long a slot waits for him: approachMs from 3 m, approachFarMs from nearCm on, between them in between; a slow one who still comes closer may take 8 s
static int SlWaitMs(const SlE* e, const SlCfg* g) { const int a = e->grantD - 300, b = g->nearCm - 300; return a <= 0 ? g->approachMs : a >= b ? g->approachFarMs : g->approachMs + (g->approachFarMs - g->approachMs) * a / b; }
static int SlOnHisWay(const SlE* e, const SlCfg* g, uint64_t now) {
    if (!e->grantT || (e->chase && SlSince(now, e->bestT) > 400)) return 0;
    const uint64_t w = (uint64_t)SlWaitMs(e, g), t = SlSince(now, e->grantT); return t < w || (t < 8000 && SlSince(now, e->bestT) < 400);
}
static int SlHolds(const SlE* e, const SlCfg* g, uint64_t now) {
    if (!e->c || e->shot) return 0;
    if (e->st == SL_ST_SWING || SlOnHisWay(e, g, now)) return 1;
    return e->swingT && SlSince(now, e->swingT) < (uint64_t)g->linkMs;
}
static uint64_t SlEta(int d, uint64_t now) { return now + (uint64_t)(d > 300 ? (d - 300) * 10 / 43 * 10 : 0); }   // he runs about 4.3 m/s and strikes from about 3 m
static int SlTaken(const SlTab* t, const SlCfg* g, uint64_t now, uint64_t notC) { int n = 0; for (int i = 0; i < SL_N; ++i) n += t->e[i].c != notC && SlHolds(&t->e[i], g, now); return n; }
static int SlCalled(const SlE* e, uint64_t now) { return e->callT && SlSince(now, e->callT) < 250; }
static int SlClash(const SlTab* t, const SlCfg* g, uint64_t c, int d, int gapMs, uint64_t now) {   // would he strike within gapMs of somebody else?
    const uint64_t at = SlEta(d, now); if (t->startT && t->startC != c && at - t->startT < (uint64_t)gapMs) return 1;
    for (int i = 0; i < SL_N; ++i) { const SlE* e = &t->e[i]; if (!e->c || e->c == c || e->st == SL_ST_SWING || !SlOnHisWay(e, g, now)) continue; const uint64_t o = e->etaT; if ((at > o ? at - o : o - at) < (uint64_t)gapMs) return 1; }
    return 0;
}
static void SlGrant(SlTab* t, SlE* e, int d, uint64_t now) { e->grantT = e->bestT = now; e->grantD = e->bestD = d; e->etaT = SlEta(d, now); e->wantT = e->callT = e->lateT = 0; t->lastT = now; t->lastC = e->c; }

// what one enemy does right now (every tick). A swing uses up the permission, being hit gives the slot back
static void SlMeasure(SlTab* t, uint64_t c, int st, int shot, int d, float ang, uint64_t now) {
    SlE* e = SlGet(t, c, now); if (!e) return;
    e->seenT = now; e->d = d; e->ang = ang; e->shot = (uint8_t)(shot != 0);
    if (e->grantT && d < e->bestD - 12) { e->bestD = d; e->bestT = now; }
    if (st == SL_ST_SWING && e->st != SL_ST_SWING && !shot) { t->startT = now; t->startC = c; }
    if (st == SL_ST_SWING) { e->grantT = 0; e->swingT = now; e->wantT = 0; e->callT = 0; }
    else if (st == SL_ST_HIT) { e->grantT = 0; e->swingT = 0; e->callT = 0; }
    e->st = (uint8_t)st;
}
static void SlForget(SlTab* t, uint64_t now, int staleMs) { for (int i = 0; i < SL_N; ++i) if (t->e[i].c && SlSince(now, t->e[i].seenT) > (uint64_t)staleMs) memset(&t->e[i], 0, sizeof t->e[i]); }

// the answer for an enemy without a slot, nothing is booked
static int SlVerdict(const SlTab* t, const SlCfg* g, const SlE* e, int d, int gapMs, uint64_t now) {
    if (e->lateT && SlSince(now, e->lateT) < 700) return SL_FULL;   // he just lost a turn he could not use
    const int cap = SlCap(g, t->live), n = SlTaken(t, g, now, e->c); int others = 0;
    for (int i = 0; i < SL_N; ++i) others += t->e[i].c && t->e[i].c != e->c && SlCalled(&t->e[i], now);   // somebody was called for this slot
    if (n >= cap || (!SlCalled(e, now) && n + others >= cap)) return SL_FULL;
    if (e->chase || (cap > 1 && d > g->nearCm && n >= cap - 1) || (e->blk && n)) return SL_FAR;
    return SlClash(t, g, e->c, d, gapMs, now) ? SL_GAP : SL_ALLOW;
}
// may he start an attack? ALLOW takes the slot. shot = it will be a shot from range: never held back, takes no slot. wish 0 = his script only asks, he does not want to attack
// right now: the same answer, nothing booked
static int SlAsk(SlTab* t, const SlCfg* g, uint64_t c, int d, int shot, int wish, int gapMs, uint64_t now) {
    SlE* e = SlGet(t, c, now); if (!e) return SL_FULL;
    e->d = d; e->seenT = now;
    if (shot) { e->wantT = 0; e->callT = 0; return SL_ALLOW; }
    if (SlHolds(e, g, now)) return SL_ALLOW;   // his own combo, or he asks again on his way in
    const int v = SlVerdict(t, g, e, d, gapMs, now);
    if (!wish) return v;
    if (v) { if (!e->wantT || SlSince(now, e->wantT) > 6000) e->wantT = now; return v; }
    SlGrant(t, e, d, now); return SL_ALLOW;
}
// he wants to attack this very moment (every AI frame): 1 = go on, 0 = take the wish back, he has no slot. The last measuring must be fresh, else nothing is touched
static int SlWish(SlTab* t, const SlCfg* g, uint64_t c, int rangeCm, int gapMs, uint64_t now) {
    SlE* e = SlFind(t, c); if (!e || SlSince(now, e->seenT) > 100 || e->shot || e->st != SL_ST_FREE || !e->aware || e->d > rangeCm) return 1;
    if (SlHolds(e, g, now) || SlCalled(e, now)) return 1;
    if (e->grantT) { e->grantT = 0; e->lateT = now; e->wantT = 0; return 0; }   // he did not get there in time: somebody else's turn
    if (e->lateT && SlSince(now, e->lateT) < 700) return 0;
    return SlAsk(t, g, c, e->d, 0, 1, gapMs, now) == SL_ALLOW;
}
// a forced attack (punish, squad rule, poke): the same slots, no gap. 1 = he may, take = book it
static int SlMay(SlTab* t, const SlCfg* g, uint64_t c, uint64_t now, int take) {
    SlE* e = SlGet(t, c, now); if (!e) return 0;
    if (!SlHolds(e, g, now) && SlTaken(t, g, now, c) >= SlCap(g, t->live)) return 0;
    if (take) SlGrant(t, e, e->d, now);
    return 1;
}

static float SlDeg(float a, float b) { float d = a - b; d = remainderf(d, 360.0f); return d < 0 ? -d : d; }
// who is next: who waits longest, stands on your flank, comes from another side than the ones attacking, is near; a boss before the others
static int SlScore(const SlTab* t, const SlCfg* g, const SlE* e, int backTurned, uint64_t now) {
    int s = 0; const uint64_t w = e->wantT ? SlSince(now, e->wantT) : 0;
    s += e->wantT ? 200 + (int)(w > 3000 ? 300 : w / 10) : 0;
    s += e->flank ? 250 : 0; s += e->flank && backTurned ? 150 : 0; s += e->boss ? 120 : 0; s -= e->blk ? 400 : 0;
    s -= e->d > 300 ? (e->d - 300) / 4 : 0;
    float side = 180.0f; int any = 0; for (int i = 0; i < SL_N; ++i) if (t->e[i].c && t->e[i].c != e->c && SlHolds(&t->e[i], g, now)) { const float q = SlDeg(t->e[i].ang, e->ang); any = 1; if (q < side) side = q; }
    if (any) s += (int)(side > 120.0f ? 150.0f : side * 1.25f);
    return s;
}
static int SlFloor(int live, int cap) { const int f = live >= 6 ? 3 : live >= 4 ? 2 : 1; return f < cap ? f : cap; }   // so many attack at any time once it is a real fight
// the tick's decision: the character to call now, 0 = nobody
static uint64_t SlNext(SlTab* t, const SlCfg* g, int backTurned, int gapMs, uint64_t now) {
    const int cap = SlCap(g, t->live), n = SlTaken(t, g, now, 0); int called = 0;
    for (int i = 0; i < SL_N; ++i) called += t->e[i].c && SlCalled(&t->e[i], now);
    if (t->live < g->pressN || n >= SlFloor(t->live, cap)) t->lowT = 0; else if (!t->lowT) t->lowT = now;
    if (called || n >= cap) return 0;   // one at a time: he gets there first, then the next
    const int press = t->lowT && SlSince(now, t->lowT) >= (uint64_t)g->pressMs; int best = -1, bs = -100000;
    for (int i = 0; i < SL_N; ++i) { const SlE* e = &t->e[i];
        if (!e->c || !e->aware || !e->able || e->chase || e->seenT != now || e->st != SL_ST_FREE || e->shot || SlHolds(e, g, now) || (e->callT && SlSince(now, e->callT) < 600) || (e->lateT && SlSince(now, e->lateT) < 700)) continue;
        const int asks = e->wantT && SlSince(now, e->wantT) <= 8000;
        if (!asks && !press && !(e->flank && t->live >= g->pressN && (!e->swingT || SlSince(now, e->swingT) > 1500))) continue;   // he did not ask: only when too few attack, or a flanker in place who has not just struck
        if ((cap > 1 && e->d > g->nearCm && n >= cap - 1) || (e->blk && n)) continue;
        if (SlClash(t, g, e->c, e->d, gapMs, now)) continue;
        const int s = SlScore(t, g, e, backTurned, now); if (s > bs) { bs = s; best = i; } }
    if (best < 0) return 0;
    t->e[best].callT = now; return t->e[best].c;
}
