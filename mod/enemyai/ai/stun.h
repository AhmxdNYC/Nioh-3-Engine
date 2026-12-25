// stun.h - in a run (Roguelike): while you are stunned or on the floor nobody STARTS an attack on you, so several enemies cannot keep you in a chain you cannot leave.
// The same way as iframe.h: the turn is refused, a standing wish taken back, no forced move, no call. A swing already under way finishes. Here also for those who keep their own
// AI otherwise (mages, alchemists, yokai with their own turns), because their hits hold you as well. A blocked hit is no stun: blocking does not stop them.
// By your action's motion number (row +0x20): 30000 .. 39999 are hit reactions, the floor and Ki breaks for every character; a blocked hit is 2063 .. 2069. Pure: tests/ai/stun_test.c.
#pragma once
#include <stdint.h>
enum { SU_CAP_MS = 8000 };   // longer than this: a wrong reading, ignored
static int SuMotion(int mo) { return mo >= 30000 && mo < 40000; }
typedef struct { uint64_t since; } SuState;
static int SuStep(SuState* s, int run, int motion, uint64_t now) {   // 1 = no new attack now
    if (!run || !SuMotion(motion)) { s->since = 0; return 0; }
    if (!s->since) s->since = now ? now : 1;
    return now - s->since < SU_CAP_MS;
}
static volatile long g_su_on, g_su_n;   // read by the game's AI threads (group_ai.h); attack starts refused
