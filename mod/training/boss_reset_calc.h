// boss_reset_calc.h - the rules of 'Boss instant reset' (boss_reset.h), no game access. Test: Nioh3Training/tests/boss_reset_test.c.
#pragma once
#include <stdint.h>
// Is it on now? online: 1 online, 0 offline, -1 not known = as online. begun: the refill service knows what the player had when the fight began
static int BrsArmed(int on, int session, int boss, int online, int loading, int player, int begun) { return on && !session && boss && online == 0 && !loading && player && begun; }
// The hit as it lands (after the damage %) against the health before it: would it kill?
static int BrsLethal(uint64_t cur, int dmg) { return cur > 0 && dmg > 0 && (uint64_t)dmg >= cur; }
static float BrsDist2(const float* a, const float* b) { const float dx = a[0] - b[0], dz = a[2] - b[2]; return dx * dx + dz * dz; }
// How near the player must come before the boss begins again: three quarters of the distance at which the game began the fight, so that the start itself,
// where the player is put back, never wakes him (public v2.0.29's log: start 411 units away, radius 410, woke after 109 ms). start <= 0 = not known.
static float BrsWakeRadius(float start) { return start <= 0.0f ? 400.0f : start * 0.75f > 1200.0f ? 1200.0f : start * 0.75f; }
// An entrance of the boss's own. Lower ids (idle, walk) are shared by all characters and are never played again
static int BrsEntrance(uint32_t act) { return act >= 0x4E20 && act < 0xFFFF; }
