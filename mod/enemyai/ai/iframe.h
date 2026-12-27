// iframe.h - [GroupAI] RespectIFrames (user 2026-12-23: "enemies shouldn't be attacking us if we're in the middle of an iframe animation where we can't be hurt anyway").
// While you could not be hit for IFrameMs (250) without a break, nobody STARTS an attack on you: the turn is refused, a standing wish is taken back, no forced move, no call.
// A dodge is shorter than that, so punishing the end of a dodge stays possible. A swing that is already under way is never touched. Yokai bosses in their own fight keep their own AI.
// 2026-12-26 22:06 (an Onmyo mage and a ronin during a finishing move of 3.8 s): mages and alchemists wait as well (group_ai.h h_ga_veto; until then they were let through 564 times in ten seconds), a
// finishing move or a throw holds from its first moment (IfLong), and a human who is in the middle of a string ends it with a step back instead of the next blow (breakoff.h). "Could not be hit" is the game's own word for it: its hit handler and its damage test read the same fields.
// Pure part tested by tests/ai/iframe_test.c.
#pragma once
#include <stdint.h>
enum { IF_ACTOR = 1, IF_CTRL = 2, IF_NODMG = 4, IF_FN = 8, IF_HURT = 16, IF_CAP_MS = 8000, IF_HOLE_MS = 50 };   // which test said so. Longer than IF_CAP_MS: a wrong reading, ignored
typedef struct { uint64_t who, since, lastOn; uint32_t seenOff, bits; } IfState;
// one look. raw = the tests that say "safe" now. A test counts only after it has said "not safe" once for this character. Returns the ms he has been safe (holes up to IF_HOLE_MS are bridged)
static int IfStep(IfState* s, uint64_t who, uint32_t raw, uint64_t now) {
    if (s->who != who) { s->who = who; s->since = s->lastOn = 0; s->seenOff = s->bits = 0; }
    s->seenOff |= ~raw; const uint32_t on = raw & s->seenOff;
    if (on) { if (!s->since) { s->since = now ? now : 1; s->bits = 0; } s->bits |= on; s->lastOn = now; }
    else if (s->since && now - s->lastOn > IF_HOLE_MS) s->since = 0;
    return s->since ? (int)(now - s->since) : 0;
}
static int IfHolds(int ms, int minMs) { return minMs > 0 && ms >= minMs && ms < IF_CAP_MS; }
// Your finishing moves, grapples and throws (acts 1600-19FF): all 24 of them in the log of 2026-12-26 lasted 0.5 to 9 s, no dodge is among them
static int IfLong(uint32_t act) { return act >= 0x1600 && act < 0x1A00; }
static int IfMin(uint32_t act, int minMs) { return minMs > 0 && IfLong(act) ? 1 : minMs; }
static volatile long g_if_hold;   // as g_if_safe, but not for a stun (stun.h)
static int g_if_on = 1, g_if_min = 250; static volatile long g_if_safe, g_if_n, g_if_ms;   // g_if_safe: read by the game's AI threads (group_ai.h); g_if_n: attack starts refused
