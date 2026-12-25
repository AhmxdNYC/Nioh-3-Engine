// late_wave.h - late arrivals (user 2026-12-23: "staggered spawns where certain spawns are only triggered by initial wave being killed e.g. late guest ... start to implement this wave idea").
// OFF for normal groups since 2026-12-23 16:11 (LateWavePct 0; user: waves belong to the ambushes only). What the ambushes and their tests (wave_show.h) use of it: the entrance and LW_HP.
// In LateWavePct % of the add events of the open field some of the added enemies do not stand there: they come when half of the fight is dead. The fight = the group's own enemies and
// the adds that stand with them. LateDelayMs after that death they appear, a third of a second apart. A yokai makes the game's own wave
// entrance (black pool, smoke, sound): start action 588, which the game gives its Demon scroll and lesser crucible waves, looked up in his own move file with the game's function
// 25E941C. He rises 6 to 7 m from you, on the side the rest of the group is (user
// 2026-12-23: "more natural ... than spawn into view on the edge of player vision. It's fine for these to appear very close"). Humans have none: they come running from 20 m behind you, out of sight. Who comes was rolled together with the event (spawn_plan.h PlLate), is remembered with the group (persist.h nl)
// and is part of a spawn code. One late arrival per group and visit. A rest, death or warp, or you leaving, cancels it. Never in a base (its conquest would wait for nobody).
// Pure part tested by tests/ai/late_wave_test.c.
#pragma once
#include <stdint.h>
enum { LW_N = 12, LW_M = 32, LW_ADDS = 3, LW_START = 588, LW_HP = -588 };   // LW_HP: marks a queued add as a late one (an add has no HP setting of its own)
enum { LW_FREE = 0, LW_WATCH = 1, LW_COMING = 2 };
typedef struct { uint64_t c, who; uint8_t st; } LwMan;   // st 1 alive, 2 dead
typedef struct { uint8_t st, n, nm; int owner; float x, y, z; uint64_t t, far_, place; uint32_t chr[LW_ADDS]; int ps[LW_ADDS]; LwMan m[LW_M]; } LwEnt;
static int LwDead(const LwEnt* w) { int k = 0; for (int i = 0; i < w->nm; ++i) k += w->m[i].st == 2; return k; }
static void LwJoin(LwEnt* w, uint64_t c, uint64_t who) { for (int i = 0; i < w->nm; ++i) if (w->m[i].c == c && w->m[i].who == who) return; if (w->nm < LW_M) { w->m[w->nm].c = c; w->m[w->nm].who = who; w->m[w->nm++].st = 1; } }
static void LwGone(LwEnt* w, int i) { w->m[i] = w->m[--w->nm]; }   // unloaded, not killed: he does not count any more
// half of them, and never while nobody has died. One enemy alone: his death
static int LwDue(int all, int dead) { return dead > 0 && dead * 2 >= all; }
// where they come from: angle to the rest of the group (or where you look), one after the other left and right of it
// humans: from behind
static float LwBehind(float base, int k) { static const float kB[LW_ADDS] = {180.0f, 145.0f, -145.0f}; return base + kB[k % LW_ADDS]; }
#define LW_NEAR 650.0f
#define LW_RUN 2000.0f
static float LwAngle(float base, int k) { static const float kA[LW_ADDS] = {0.0f, 35.0f, -35.0f}; return base + kA[k % LW_ADDS]; }
