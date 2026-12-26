// hm_calc.h - the arithmetic of Heavier Movement. No Windows, no game: tests/hm_calc_test.c runs it.
#ifndef HM_CALC_H
#define HM_CALC_H
#include "hm_unproven.h"

static inline int HmClamp(int v, int max) { return v < 0 ? 0 : v > max ? max : v; }
static inline int HmAnimClamp(int v) { return v < HM_ANIM_MIN ? HM_ANIM_MIN : v > HM_ANIM_MAX ? HM_ANIM_MAX : v; }
// The time step the game's gravity step gets. Its result is speed + gravity * step, so more step = more gravity, and everything the game
// put into the step (state factors, frame time, a pause = 0) stays in it. Rising and standing: untouched, so the jump height is the game's.
static inline float HmStep(float step, float v, int fallPct) {
    return fallPct > 0 && step > 0.f && HmFalling(v) ? step * (1.f + (float)fallPct / 100.f) : step;
}
// The vertical speed after the game's gravity step. v0 before it, v1 what the game made of it, step the time step it got, g the gravity,
// cap the game's limit (below 0), dbl = this action may fall at twice the limit. Only a speed that the game has just held at its limit is
// changed; never past twice the plain limit.
static inline float HmSpeed(float v0, float v1, float step, float g, float cap, int dbl, int topPct) {
    const float limit = dbl ? cap * 2.f : cap, own = cap * (1.f + (float)topPct / 100.f), want = v0 + g * step;
    if (topPct <= 0 || !(step > 0.f) || !HmFalling(v0) || v1 != limit || !(want < limit) || !(own < limit)) return v1;
    return want > own ? want : own;
}

// One jump: from the first step of a jump action to the next action. The sliders are taken at its start, so a jump never changes its mind.
typedef struct { uint64_t row; unsigned id; int rise, fall, down, steps, apart; float first, low, top, last, bone, early[HM_EARLY]; } HmJump;  // bone = the last height that counted
// h = the height the game has stored at that moment. It is from before this action, so it only tells when a new one is there.
static inline void HmJumpStart(HmJump* j, uint64_t row, unsigned id, int risePct, int fallPct, float h) {
    const HmJump n = {row, id, risePct, fallPct, 0, 0, 0, h, h, h, h, h, {0}};
    *j = n;
}
// The stored height, asked as often as you like. 1 = with this one the way down begins.
// The game stores two things there in turn: the height of the ground he left or lands on, and that of the bone, one standing height (about
// 88 cm) above it. The logs: ground and bone by turns at the takeoff, the ground again as the last one. A jump moves a few cm per step, so
// a change of HM_RISE or more at once is a change between the two: up = count from the bone from now on, down = the ground, not counted.
static inline int HmJumpHeight(HmJump* j, float h) {
    if (h == j->last) return 0;
    if (j->steps < HM_EARLY) j->early[j->steps] = h;
    j->last = h;
    if (!j->steps++) { j->first = j->low = j->top = j->bone = h; return 0; }
    if (!(j->bone - h < HM_RISE) && ++j->apart < 4) return 0;  // four in a row down there: then that is where he is
    if (!j->down && (j->apart >= 4 || h - j->bone >= HM_RISE)) j->low = j->top = h;
    j->bone = h; j->apart = 0;
    if (!j->down && h < j->low) j->low = j->top = h;  // not up yet: a dip after the takeoff, or a second jump that starts while falling
    if (h > j->top) j->top = h;
    if (j->down || !(j->top - j->low >= HM_RISE) || !(h < j->top - HM_DROP)) return 0;
    return j->down = 1;
}
static inline float HmJumpFactor(const HmJump* j) { return j->row ? 1.f + (float)(j->down ? j->fall : j->rise) / 100.f : 1.f; }

// Hit stop. Who stands still and for how long, as the game's hit function works it out: first from the attack's row, then from the hit
// itself (the later one wins). who: 0 = the one who is hit, 1 = the attacker, 2 = both. -1 = the game sets nothing.
typedef struct { float a, b; } HmFreeze;
static inline HmFreeze HmFreezeOf(uint8_t rowWho, uint16_t rowTime, uint32_t ownWho, float ownTime) {
    HmFreeze f = {-1.f, -1.f};
    if (rowWho <= 2 && rowTime != 0xFFFF) { if (rowWho) f.a = (float)rowTime; if (rowWho != 1) f.b = (float)rowTime; }
    if (ownWho <= 2 && ownTime >= 0.f) { if (ownWho) f.a = ownTime; if (ownWho != 1) f.b = ownTime; }
    return f;
}
// The timer after the game has set it: scaled if it holds what the game was to set, else left alone. 0 = over at once, as when it has run out.
static inline float HmFreezeTime(float now, float set, int pct) { return set > 0.f && now == set ? now * (float)pct / 100.f : now; }

#define HM_ATTACK_BITS 0x1FF0020000000ull  // an attack: any of these in the action's first flags. The number in "turnattack" (hm_sites.h)
// The percentage for the action he is in: a steered move, an attack, or none. The game asks in the same order.
static inline int HmTurnPct(uint64_t flags, int move, int attack) { return HmTurnMove(flags) ? move : flags & HM_ATTACK_BITS ? attack : 0; }
static inline float HmTurnSpeed(float own, int pct) { return own * (1.f + (float)pct / 100.f); }
// One turn, for the log: the steps in a row in which he turned, in one action. Angles in radians, ms = real time, play = the game's own time
// steps (1/60 s, with the play speed in it).
typedef struct { unsigned id; int pct, steps; float turned, ms, play, base; int attack; float peak; } HmTurn;  // peak: the most in one of his time steps
static inline float HmTurnBy(float from, float to) {  // the short way round, always positive
    float d = to - from;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    return d < 0.f ? -d : d;
}
// 1 = the turn in *t is over and worth a line; the caller takes it and clears it. by = this step's turn.
static inline int HmTurnStep(HmTurn* t, unsigned id, int pct, float by, float ms, float play, float base) {
    const int on = by > 0.0002f && ms > 0.f && ms < 100.f;
    if (t->steps && (!on || t->id != id || t->pct != pct)) return t->turned >= 0.5f ? 1 : (t->steps = 0);
    if (!on) return 0;
    if (!t->steps) { const HmTurn n = {id, pct, 0, 0.f, 0.f, 0.f, base, 0, 0.f}; *t = n; }
    ++t->steps; t->turned += by; t->ms += ms; t->play += play;
    if (play > 0.f && by / play > t->peak) t->peak = by / play;
    return 0;
}
static inline float HmTurnRate(const HmTurn* t) { return t->ms > 0.f ? t->turned * 57.29578f / t->ms * 1000.f : 0.f; }             // degrees per second
// degrees per second at the fastest. By his own time steps, like HmTurnLimit: the length of a single real step jumps about too much.
static inline float HmTurnPeak(const HmTurn* t) { return t->ms > 0.f ? t->peak * t->play * 57.29578f / t->ms * 1000.f : 0.f; }
static inline float HmTurnLimit(const HmTurn* t) { return t->ms > 0.f ? t->base * t->play * 57.29578f / t->ms * 1000.f : 0.f; }     // the most without the slider

// why the mod leaves the game alone right now
enum { HM_ON, HM_ZERO, HM_WAIT, HM_NOPLACE, HM_NOPLAYER, HM_ONLINE, HM_ONLINE_UNKNOWN, HM_VALUES, HM_REFUSED };
// drop = jump fall speed; anim: percent, 100 = normal; places: 0 searching, 1 found, -1 not found. Then the four hooks, each for its own
// sliders (gravity: fall, top; rate: rise, drop, anim; turns: turn; hits: stop, percent, 100 = normal): 1 = in, 0 = its place was not found, -1 = found, but it could not go in.
typedef struct { int fall, top, rise, drop, anim, turn, stop, places, gravity, rate, turns, hits, player, online, values; } HmIn;
static inline int HmState(const HmIn* i) {
    const int fall = i->fall || i->top, play = i->rise || i->drop || i->anim != 100, stop = i->stop != 100;
    if (!fall && !play && !i->turn && !stop) return HM_ZERO;
    if (!i->places) return HM_WAIT;
    if (i->places < 0) return HM_NOPLACE;
    const int other = (play && i->rate > 0) || (i->turn && i->turns > 0) || (stop && i->hits > 0);  // one slider that can work is enough
    if (!other && !(fall && i->gravity > 0)) return (fall && i->gravity < 0) || (play && i->rate < 0) || (i->turn && i->turns < 0) || (stop && i->hits < 0) ? HM_REFUSED : HM_NOPLACE;
    if (!i->player) return HM_NOPLAYER;
    if (i->online) return i->online > 0 ? HM_ONLINE : HM_ONLINE_UNKNOWN;
    return other || i->values ? HM_ON : HM_VALUES;  // only the fall sliders need the gravity values
}
static inline const char* HmStateText(int s) {
    static const char* const t[] = {"on", "all sliders at normal: the game's own movement", "waiting for the game's code", "not on this game version: the game's own movement",
        "no character loaded", "online or co-op: the game's own movement", "cannot tell if this is online: the game's own movement", "the game's gravity values are not as expected: the game's own movement",
        "the game's code was found but could not be hooked (the lines above say why): the game's own movement"};
    return s >= 0 && s < (int)(sizeof t / sizeof *t) ? t[s] : "?";
}
#endif
