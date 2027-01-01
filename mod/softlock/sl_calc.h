// sl_calc.h - the rules of the soft lock: who a swing goes to, how fast he turns, how far he is carried. No Windows, no game: tests/sl_calc_test.c runs it.
//
// The model is Ninja Gaiden 1 to 3 (user 2026-12-27: "4 has way too much magnetism") with one look at Sifu:
//   the stick is pushed   = the enemy it points at. Nobody there = no target, the swing goes where the stick points, as without the mod.
//   the stick is let go   = the enemy this string is already on; none = the closest one, a little sooner the one in front.
//   the stick is held     = as it was when he chose that enemy: still him, whoever stands beside or behind him (user 2026-12-28: "if 2 enemies are in a line in front, we go from one to the other without direction input").
// So a flick between two hits takes the next hit to somebody else, and nobody ever takes the string over by himself.
// Angles are the game's: atan2(x, z) in radians. Distances in cm, between the middles of the two.
#ifndef SL_CALC_H
#define SL_CALC_H
#include <math.h>
#include <stdint.h>

#define SL_PI 3.14159265f
#define SL_DEG 57.2957795f
#define SL_FOES 24
typedef struct { uint64_t c; uint32_t id; float x, y, z; int wall, air; } SlFoe;  // id = his handle: an address alone can be somebody new. wall = something solid is between. air = no ground under his feet: he flies, hovers or jumps
typedef struct { float range, pull; int turn; int hold; int still; int blade; int cast; } SlCfg;    // blade: the swing has to reach him (not thrown, not cast). still: SlStill, only while the string runs. range: farthest target. pull: the most he is carried in one swing. turn: 1/60 s until he faces the target. hold: SL_KEEP_CONE counts (a swing, not an input)

#define SL_HIGH 260.f        // more above or below him than this: not his to hit with a weapon, unless
#define SL_HIGH_AIR 450.f    // he is in the air: he comes down, or the swing goes up to him (user 2026-12-30: "A lot of enemies are airborne so airborne softlock should still happen but ONLY if we're using a melee weapon/attack.
#define SL_HIGH_CAST 900.f   // A lot of ninjutsu is ranged so ranged options should still softlock on airborne targets"). What is thrown or cast gets there: in the air, on a ledge, on a roof
#define SL_LEVEL 80.f        // so much height costs a weapon nothing
#define SL_CONE_NEAR 50.f    // how far beside the stick somebody may stand: close ones are hit with a rough flick,
#define SL_CONE_FAR 25.f     // far ones only when he means them
#define SL_NEAR 200.f
#define SL_CM_AS_DEG .06f    // 100 cm farther away counts like 6 degrees farther off the stick
#define SL_KEEP_DEG 25.f     // the one he is on, with the stick between two: another one must be this much nearer to where it points (10 until 2026-12-28)
#define SL_STILL_DEG 25.f    // the stick moved less than this since he chose: no new direction
#define SL_STILL_CONE 100.f  // with it he stays his up to so far beside the stick: he walks round him while he holds it
#define SL_STRING_MS 2000.f  // a string is over so long after its last attack step: a Ki Pulse, a Flux, a dodge or a guard in between does not end it (500 until 2026-12-28)
#define SL_HOT_MS 700.f      // so long a held stick means "go on"; after that it may have walked him somewhere
#define SL_KEEP_CONE 75.f    // and nobody else in the cone: a stick this far beside him still means him while he is
#define SL_CLEAR_DEG 15.f     // the stick points at him and at nobody else
#define SL_BESIDE_DEG 30.f   // see SlPick, "out of reach"
#define SL_CLOSE 150.f
#define SL_REACH 185.f       // from middle to middle: from here a swing reaches him without help
#define SL_KEEP_NEAR 250.f   // this close. In his fights the thumb wanders by more than the cone from hit to hit (2026-12-27: held at -55, lost at -60 degrees)
#define SL_FREE_RANGE 450.f  // stick let go: how close somebody must be, and
#define SL_KEEP_RANGE 1.35f  // how much farther the one he is on may get
#define SL_FREE_DEG 1.2f     // cm per degree off his front: straight behind counts like 216 cm

static inline float SlWrap(float a) {
    if (!(a > -1000.f && a < 1000.f)) return 0.f;
    while (a > SL_PI) a -= 2.f * SL_PI;
    while (a < -SL_PI) a += 2.f * SL_PI;
    return a;
}
static inline float SlOff(float from, float to) { const float a = SlWrap(to - from); return a < 0.f ? -a : a; }  // radians, never below 0
static inline float SlDist(const SlFoe* f, const float me[3]) { const float x = f->x - me[0], z = f->z - me[2]; return sqrtf(x * x + z * z); }
static inline float SlDir(const SlFoe* f, const float me[3]) { return atan2f(f->x - me[0], f->z - me[2]); }
static inline int SlTooHigh(const SlFoe* f, const float me[3], const SlCfg* cfg) { return !(fabsf(f->y - me[1]) <= (cfg->cast ? SL_HIGH_CAST : f->air ? SL_HIGH_AIR : SL_HIGH)); }
// how far a weapon has to get: somebody 3 m over his head is not close. Thrown and cast: the way along the ground, as ever
static inline float SlWay(const SlFoe* f, const float me[3], const SlCfg* cfg) { const float d = SlDist(f, me), h = fabsf(f->y - me[1]) - SL_LEVEL; return cfg->blade && f->air && h > 0.f ? sqrtf(d * d + h * h) : d; }
static inline int SlPushed(float stick) { return stick >= -6.2f && stick <= 6.2f; }  // the game's "let go" is a full turn
static inline float SlCone(float d, float range) {
    if (d <= SL_NEAR || range <= SL_NEAR) return SL_CONE_NEAR;
    const float t = (d - SL_NEAR) / (range - SL_NEAR);
    return SL_CONE_NEAR + (SL_CONE_FAR - SL_CONE_NEAR) * (t > 1.f ? 1.f : t);
}
static inline int SlHas(const SlFoe* f, int n, uint64_t c, uint32_t id) { for (int i = 0; c && i < n; ++i) if (f[i].c == c && f[i].id == id) return i; return -1; }

// Does he hold the stick as he did when he chose the one he is on? then, now: the two directions, let go = no
static inline int SlStill(float then, float now, float sinceMs) { return sinceMs < SL_HOT_MS && SlPushed(then) && SlPushed(now) && SlOff(then, now) * SL_DEG < SL_STILL_DEG; }
// Who the swing goes to: the number in f, -1 = nobody. face = where he looks, keep / keepId = who this string is on (0 = a new string).
static inline int SlPick(const SlFoe* f, int n, const float me[3], float face, float stick, uint64_t keep, uint32_t keepId, const SlCfg* cfg) {
    int best = -1; float score = 1e9f;
    const int on = SlHas(f, n, keep, keepId), pushed = SlPushed(stick);
    const float free_ = cfg->range < SL_FREE_RANGE ? cfg->range : SL_FREE_RANGE;
    if (!pushed && on >= 0 && !f[on].wall && !SlTooHigh(&f[on], me, cfg) && SlDist(&f[on], me) <= free_ * SL_KEEP_RANGE) return on;
    if (pushed && cfg->hold && cfg->still && on >= 0 && !f[on].wall && !SlTooHigh(&f[on], me, cfg) && SlDist(&f[on], me) <= free_ * SL_KEEP_RANGE && SlOff(stick, SlDir(&f[on], me)) * SL_DEG <= SL_STILL_CONE) return on;
    for (int i = 0; i < n; ++i) {
        const float d = SlDist(&f[i], me);
        if (f[i].wall || !(d >= 1.f) || SlTooHigh(&f[i], me, cfg) || !(d <= (pushed ? cfg->range : free_))) continue;
        const float off = SlOff(pushed ? stick : face, SlDir(&f[i], me)) * SL_DEG;
        float s;
        if (pushed) {
            const float cone = SlCone(d, cfg->range);
            if (off > cone && !(cfg->hold && i == on && d <= SL_KEEP_NEAR && off <= SL_KEEP_CONE)) continue;
            s = off + SlWay(&f[i], me, cfg) * SL_CM_AS_DEG - (i == on ? SL_KEEP_DEG : 0.f);
            if (off > cone) s += 1000.f;  // only if nobody else is there
        }
        else s = SlWay(&f[i], me, cfg) + off * SL_FREE_DEG;
        if (s < score) { score = s; best = i; }
    }
    // Out of reach (user 2026-12-28 23:12, three swings of one fight went to somebody 2.5 to 5 m away with another one right beside him): when no swing gets to the one he points at, the close one he points at roughly is meant,
    // unless the stick is clearly on the far one and clearly beside the close one. And the one his string is on, an arm's length away, is not given up for somebody 2 m or more away without a clear flick.
    if (pushed && cfg->blade && best >= 0) {
        const float d = SlWay(&f[best], me, cfg), off = SlOff(stick, SlDir(&f[best], me)) * SL_DEG; int near_ = -1; score = 1e9f;
        if (d > SL_REACH) for (int i = 0; i < n; ++i) {
            const float e = SlWay(&f[i], me, cfg), o = SlOff(stick, SlDir(&f[i], me)) * SL_DEG;
            if (i == best || f[i].wall || !(e >= 1.f) || SlTooHigh(&f[i], me, cfg)) continue;
            if (d > SL_REACH + cfg->pull ? e <= SL_KEEP_NEAR && (o <= SL_BESIDE_DEG || (off > SL_CLEAR_DEG && o <= SL_KEEP_CONE)) : cfg->hold && i == on && e <= SL_CLOSE && off > SL_CLEAR_DEG && o <= SL_KEEP_CONE)
                if (o + e * SL_CM_AS_DEG < score) { score = o + e * SL_CM_AS_DEG; near_ = i; }
        }
        if (near_ >= 0) best = near_;
    }
    return best;
}

// Is the first thing a line from him to somebody meets a wall? `hit` = how far away it is. Right next to him or at the other one = no; `other` = somebody stands there: no.
static inline int SlWall(float hit, float dist, int other) { return !other && hit > 35.f && hit < dist - 60.f; }

// ---- the turn. The game turns him by at most `own` (radians per 1/60 s) times his own time step dt (1 at 60 steps a second, .5 at 120), until it stops the turn near
// the hit. In the first `frames` / 60 s of a swing he started himself the limit is high enough to be there in time, but never lower than the game's own. t = how long
// the swing has run, in 1/60 s: the same at any frame rate.
#define SL_FLICK 4.f         // 1/60 s: a flick that comes this long after the button still counts, however short the turn is set
#define SL_TURN_MOST 1.05f   // 60 degrees in 1/60 s
// at 60 degrees a frame somebody behind him takes three, so with less set the rest is done in the frames up to the third. 0 stays 0: the game's own
#define SL_LEAST 3
static inline int SlFrames(int set, float t) { return set > 0 && set < SL_LEAST && t >= (float)set ? SL_LEAST : set; }
static inline float SlTurn(float own, float left, float t, int frames, float dt) {
    if (!(t < (float)frames) || !(dt > .01f)) return own;
    if (left < 0.f) left = -left;
    const float rest = (float)frames - t;
    float need = left / (rest > dt ? rest : dt);
    if (need > SL_TURN_MOST) need = SL_TURN_MOST;
    return need > own ? need : own;
}

// ---- the pull: the last few cm that a swing falls short, not a flight. Only for somebody just out of reach, only while the swing winds up, and it stops in front of him.
#define SL_PULL_FRAMES 14.f  // 1/60 s
#define SL_PULL_SPEED 13.f   // cm per 1/60 s
#define SL_PULL_OFF .7f      // radians: he must look at him first
#define SL_PULL_HIGH 80.f     // on the ground. In the air above him: the step brings him under the enemy, up to
#define SL_PULL_AIR 260.f
static inline float SlPull(float dist, float high, int air, float off, float pulled, float t, float dt, const SlCfg* cfg) {  // cm toward the target in this step
    const float gap = dist - SL_REACH, left = cfg->pull - pulled;
    if (t >= SL_PULL_FRAMES || !(dt > .01f) || off > SL_PULL_OFF || high > (air ? SL_PULL_AIR : SL_PULL_HIGH) || high < -SL_PULL_HIGH) return 0.f;
    if (!(gap > 4.f) || !(left > .5f) || gap > cfg->pull * 2.f - pulled) return 0.f;  // farther than twice the pull: the swing would miss anyway, so he does not slide
    float s = gap * .35f * dt;
    if (s > SL_PULL_SPEED * dt) s = SL_PULL_SPEED * dt;
    if (s > left) s = left;
    return s > gap ? gap : s;
}

// ---- "forward + button". The game asks for the stick as an angle against his front (front = body yaw + an own one). For a move that has a direction and an
// attack button in it the front is the target while he points at it: forward is toward the enemy, as when he is locked on.
static inline int SlIsDir(unsigned id) { return (id >= 0x1F && id <= 0x22) || (id >= 0x29 && id <= 0x2C) || id == 0x6A || id == 0x6B; }
static inline int SlIsAttack(unsigned id) { return id == 0x00 || id == 0x01 || id == 0xD1 || id == 0xD2; }  // quick, strong, and the two martial arts with an input of their own
static inline int SlAsks(const uint16_t id[3]) {
    int dir = 0, hit = 0;
    for (int i = 0; i < 3 && id[i] <= 0xFF; ++i) { dir |= SlIsDir(id[i]); hit |= SlIsAttack(id[i]); }  // the game stops at the first empty one, too
    return dir && hit;
}
static inline int SlByButton(const uint16_t id[3]) { return id[0] <= 0xFF && !(id[0] >= 0x1F && id[0] <= 0x2C && id[1] > 0xFF); }  // he pressed something for it: not a move that follows by itself
// The first attack of a string often comes in through a short move in between, and then its key names no button. Nothing but an attack right before it makes an attack
// that follows by itself: sinceMs = since the last step of an attack.
#define SL_FOLLOWS_MS 60.f
static inline int SlOwn(int button, float sinceMs) { return button || !(sinceMs < SL_FOLLOWS_MS); }

#define SL_ATTACK_BITS 0x1FF0020000000ull  // the action's first flags: an attack (the game's own test in its turn step)
#define SL_LEAP_BITS 0x0C0000000000ull     // the state bits at controller+1060: a leap at a target, with an arc of its own
// Finishing moves, grapples and throws have the numbers 1600 to 19FF: they stand toward their victim by themselves, so they stay the game's own.
// Bow, rifle and cannon (6D00 to 6DFF, 1F36 to 1F38) are aimed with the camera: the game marks them as attacks, too, but does not turn them toward the stick.
static inline int SlGun(unsigned act) { return (act >= 0x6D00 && act < 0x6E00) || (act >= 0x1F36 && act <= 0x1F38); }
static inline int SlAttack(uint64_t flags, unsigned act) { return (flags & SL_ATTACK_BITS) != 0 && !(act >= 0x1600 && act < 0x1A00) && !SlGun(act); }

// Aimed like the rest, but never carried: Guardian Spirit skills (4268 to 43xx, they have a way of their own), items and talismans (26xx to 29xx) and
// ninjutsu (84xx, 85xx). They are attacks to the game, but he throws and casts them from where he stands.
static inline int SlStays(unsigned act) { return (act >= 0x4200 && act < 0x4500) || (act >= 0x2600 && act < 0x2A00) || (act >= 0x8400 && act < 0x8600); }

// what kind of attack it is, for SlChoose: 1 = thrown or cast, it flies; 2 = a weapon; 3 = a Guardian Spirit skill: has its own way, but strikes from close
static inline int SlKind(unsigned act) { return !SlStays(act) ? 2 : act >= 0x4200 && act < 0x4500 ? 3 : 1; }

#define SL_SHOT_MS 1500.f     // what leaves his hand so long after the last step of the attack still belongs to it
// Thrown and cast things the game does not turn toward the stick (row flag bit 53): most ninjutsu and some items leave in the direction he looks, so for the length of the turn step the mark is taken off and he turns
// to his target like in an attack (user 2026-12-28: "ninjutsu doesn't have a softlock. These are mostly ranged skills").
#define SL_NOTURN_BIT 0x20000000000000ull
static inline int SlCast(uint64_t flags, unsigned act) { return (flags & SL_NOTURN_BIT) != 0 && SlStays(act) && !(act >= 0x4200 && act < 0x4500); }
// Martial arts with the same mark (a dash with a cut, a leap: 6334, 6309, 6216, 6254 of his weapon) go off the way he looks, so not one of them went to its target: of 36 begun more than 20 degrees beside him none ended within 15, 31 % hit
// against 71 % of the rest (session of 2026-12-29). He turns in their first frames (SlFrames), then the game's own holds the direction. Not the ones that are a step, a change of stance or of style: they have other marks as well, or the motion of a step.
// 2027-01-01 (user: "Heaven Flash and some other moves don't track with the soft lock on as well as hard lock"): all 7 of his Heaven Flashes of that day ended 58 to 176 degrees beside the enemy, because its first part has the motion of a step
// (1080). Whatever belongs to a skill (the row names it, +DC; FFFF = none) is a martial art whatever its motion and other marks: Heaven Flash, Flying Monkey, Leaping Strike, and those out of the air (Falcon Kick, Plummet, Soaring Fowl ..).
#define SL_NOSKILL 0xFFFFu
static inline int SlAimed(uint64_t flags, unsigned act, unsigned motion, unsigned skill) {
    if (skill != SL_NOSKILL && (flags & SL_NOTURN_BIT) && (flags & SL_ATTACK_BITS) && act >= 0x6000 && act < 0x6D00) return 1;
    return (flags & SL_NOTURN_BIT) != 0 && (flags & SL_ATTACK_BITS) != 0 && act >= 0x6000 && act < 0x6D00 && !(flags & 0x1000000000ull) && !((uint32_t)flags & ~(1u << 18 | 1u << 9)) && !(motion >= 1000 && motion < 1200);
}

// What has a way of its own is never carried on top of it: a dash, a leap, and above all a spin on the spot (user 2027-01-01, 19:40: "severing spin is a move in place, it should not be pushed towards enemy by softlock").
static inline int SlOwnWay(uint64_t flags) { return (flags & SL_NOTURN_BIT) != 0; }
// Haze II and Haze Strike: the blow that answers a parry. He cannot be hit in it and the parry has thrown the enemy off, or he has rolled away by then (user 2027-01-01, 14:36: "follow up animation played but the enemy was nowhere near").
// The game turns him by nothing at all in it, so he stays on the enemy until just before the blow, and is brought to him from up to SL_ANSWER_PULL + reach: the animation ends where the enemy is.
static inline int SlAnswer(unsigned skill) { return skill == 0x0CE7 || skill == 0x6CE4 || skill == 0x7F51; }
#define SL_ANSWER_FRAMES 16   // 1/60 s: the blow comes at the 19th
#define SL_ANSWER_PULL 420.f
#define SL_ANSWER_SPEED 45.f  // cm per 1/60 s
static inline float SlAnswerWay(float dist, float high, float off, float pulled, float t, float dt) {
    const float gap = dist - SL_REACH + 25.f, left = SL_ANSWER_PULL - pulled; if (t >= (float)SL_ANSWER_FRAMES || !(dt > .01f) || off > SL_PULL_OFF || fabsf(high) > SL_HIGH || !(gap > 4.f) || !(left > .5f) || gap > left + 60.f) return 0.f;
    float s = gap * .4f * dt; if (s > SL_ANSWER_SPEED * dt) s = SL_ANSWER_SPEED * dt; if (s > left) s = left; return s > gap ? gap : s; }
static inline int SlClamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
#endif
