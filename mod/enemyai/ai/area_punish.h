// area_punish.h - [AreaPunish] a martial art that clears a whole group works once (user 2026-12-31 08:53, after 2026-12-30 23:41 about Twisting Spear: "for big aoe moves cut that logic down to them aggressively responding after
// seeing the player do it just once instead of 3 or so times like other moves. Player therefore still can do it but will need to weave in other combos .. shut down from spamming that move for that duration. Increase from 7 sec to 10 sec"; 09:29: "a bit too restrictive .. back to 7 sec").
// The first use is free. Whoever has seen it himself (seen.h: each enemy has his own memory) answers the same art within WindowMs of the end of the last one, every time anew. Only where three and more know about you: with one or two of them
// it is read like every other martial art, after three uses (user 09:57):
//   1. while you wind up, two of them hit you out of it (user 09:46: one stops it, one in reserve; four were too much). Few of these arts have armour, and where one has, they wait for the end of it (Twisting Spear: frames 20 to 50 of 143);
//   2. whoever stands in its way leaves it before it hits, to the side of one that goes straight ahead;
//   3. somebody with a shot shoots, as long as it lasts;
//   4. when the last hit is over they are back and hit you while you recover.
// Sharp, not psychic: nobody moves in the first 0.2 s of it.
// Whoever is stunned, on the floor, out of Ki or busy does nothing: against him the art is what it was. A chain without an end (Ground Sweeper) counts as repeated from its third swing on.
// Which arts: kGcMove (tools/gen_area_moves.py, by the game's own descriptions). Severing Spin, Tornado Edge, Mad Spinner and Windmill have their own answer (spin_punish.h, axe_loop.h). Every other martial art is read by readpunish.h like a
// weapon attack, after three. In the game: area_tick.h. Pure part: tests/ai/area_punish_test.c.
#pragma once
#include <stdint.h>
#include "area_moves_gen.h"
enum { GC_OWN = 255, GC_NOHIT = 255, GC_CHAIN = 3, GC_STABS = 2, GC_CROWD = 3, GC_REACT = 200 /* ms: nobody answers sooner than a man can see it */, GC_LAND = 6, GC_NEXT = 4 };
static const GcAct* GcFind(uint32_t skill, uint32_t act) { const uint32_t k = (skill & 0xFFFFu) << 16 | (act & 0xFFFFu); int lo = 0, hi = GC_ACTS - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2; const uint32_t v = (uint32_t)kGcAct[m].skill << 16 | kGcAct[m].act; if (v == k) return &kGcAct[m]; if (v < k) lo = m + 1; else hi = m - 1; } return 0; }
// the frame of the animation: the game's counter begins at the frame the act begins at, or at 0; what it shows first tells which
static float GcFrame(const GcAct* r, float first, float cnt) { return r->off && first < (float)r->off * 0.6f ? cnt + (float)r->off : cnt; }
static int GcEta(float fr, int x, int pct) { const float ms = ((float)x - fr) * 100000.0f / 60.0f / (float)(pct < 20 || pct > 400 ? 100 : pct); return ms < -9999 ? -9999 : (int)ms; }
static int GcArmour(const GcAct* r, float fr) { return r->a1 && fr >= (float)r->a0 && (r->a1 == 255 || fr < (float)r->a1); }
// a hit of his that needs fh frames, begun now: 1 = go, 0 = not yet (it would land in the armour, that ends), -1 = too late for this act
static int GcStab(const GcAct* r, float fr, int fh, int pct) { const float at = fr + (float)(fh * (pct < 20 || pct > 400 ? 100 : pct)) / 100.0f; if (r->first != GC_NOHIT && at > (float)r->first - 4.0f) return -1; return !GcArmour(r, at) && !GcArmour(r, at - 3.0f) ? 1 : r->a1 == 255 || (r->first != GC_NOHIT && r->a1 > r->first - 4) ? -1 : 0; }
static int GcRoom(const GcAct* r, float fr, int pct) { if (r->first == GC_NOHIT) return 45; const int f = GcEta(fr, r->first - 4, pct) * 60 / 1000; return f > 45 ? 45 : f; }   // frames such a hit may take at the most
// out of its way now? From 0.42 s before the first hit on, and out of a long one as long as it goes on
static int GcLeave(const GcAct* r, float fr, int pct) { if (r->first == GC_NOHIT) return 0; const int e = GcEta(fr, r->first, pct); return e > 420 ? 0 : e >= 50 ? 1 : GcEta(fr, r->last, pct) > 250; }
static int GcOver(const GcAct* r, float fr) { return r->first != GC_NOHIT && fr >= (float)r->last - 1.0f; }   // its last hit has passed
static int GcAnswer(const GcAct* r, float fr, int fh, int k, int pct) { return r->first != GC_NOHIT && GcEta(fr, r->last + GC_LAND + GC_NEXT * (k > 3 ? 3 : k), pct) <= fh * 1000 / 60; }   // the k-th answer after it: begun so that it lands when the last hit is over
static int GcOff(const char* list, const char* name) {   // is it on the list of names in the ini?
    for (const char* p = list; *p;) { while (*p == ' ' || *p == ',') ++p; const char* a = name; const char* q = p; while (*q && *q != ',' && *a && ((*q | 32) == (*a | 32))) ++q, ++a; while (*q == ' ') ++q; if (!*a && (!*q || *q == ',') && q > p) return 1; while (*p && *p != ',') ++p; } return 0; }
