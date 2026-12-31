// rush_beat.h - Boss Rush pressure on the boss's own attacks (pure, no game access, seedable; tests/rush_beat_test.c). Game glue: combat_rush.h.
// 2026-12-24: "pressure changing throughout the fight and I adapt to get my combos in", "rhythm with some randomness", "I'm adapting to the boss, he
// shouldn't adapt to me". The boss leads with his own rhythm; nothing here looks at the player.
//   the tempo has four clear steps: steady (normal), fast, very fast, and slow for the heavy attack. Never a change of speed inside an attack.
//   the waves always go the same way, so they can be read: steady attacks with a wait between them, fast ones, very fast ones without gaps, then the slow
//   heavy one and an opening. Only the first wave starts calm: every wave and every bit of health he loses makes the next ones hotter. Which shape comes, and whether a second rush follows is drawn anew each time.
//   nobody stands still for the rhythm ("idk about artificial waiting on the boss"): it comes from the order of his attacks and their speeds only.
//   the beat: straight, one length for the whole wave; an attack's speed is chosen within its step so that its first hit lands near it. When a blow really lands is learned from the blows (N3BeatMoves): his attacks carry speed changes of their own.
//   every wave is harder than the last (N3BeatWave rise): faster attacks, a shorter beat, shorter slow time, more surprises in its rush.
//   the surprises, about one attack in five: a slower one and then a very fast one, one a step faster or slower than its place, one more, a second
//   rush, or the heavy one too soon. Never two in a row, never the same one twice running.
//   slow time: after the heavy attack, always and never faked: its own follow-through at the slow speed (N3BeatSlow), then he comes straight back. Only an attack
//   whose recovery is at least a second long is the heavy one; others in its place play very fast. Only if none comes is he kept back until the second is full. If his string runs on
//   from the heavy attack all the same, that attack belongs to the wave, at its tempo, and the next one is the heavy one.
//   the last stand: at N3BT_LAST_PCT of his health the wave breaks off, one slower attack, then rush after rush until the end.
//   a Ki break is one opening, whatever he tries while it lasts. He comes back building up at least, and cannot be broken again in his first attacks.
//   the player's own doing always wins: a stagger plays as the game has it, then the wave goes on where it was at once; no rush is longer than a few attacks. No answer is asked for on the beat: it is the boss's, not the player's.
//   the openings: they start when the heavy attack can no longer hit, mostly 1 - 2 s, now and then longer. Only a heavy attack or a Ki break ends a wave. An attack
//   that comes in an opening ends it: every attack belongs to a wave, at the wave's tempo.
// A boss whose attacks cannot be read keeps the timed phases (rush_speed.h N3RushStep).
#ifndef N3_RUSH_BEAT_H
#define N3_RUSH_BEAT_H
#include <string.h>
#include "rush_speed.h"

#define N3BT_WARN_MS 600        /* the Ki bar's warning */
#define N3BT_WIND_MS 180        /* a sped-up attack he begins with keeps at least this much time before its first hit; inside a string the wave's speed counts */
#define N3BT_SPREAD_PCT 4       /* so far an attack's speed may be from the wave's, for the beat */
#define N3BT_BLIND_MS 3000      /* no action readable this long = the timed phases */
#define N3BT_QUIET_MS 25000     /* no attack seen this long = the timed phases */
#define N3BT_PULSE_MS 500       /* the pulse before his attacks are measured, and where it is looked for */
#define N3BT_PULSE_MIN 450
#define N3BT_PULSE_MAX 540
#define N3BT_BEAT_MIN 360       /* a beat of a quick wave and of a slow one */
#define N3BT_BEAT_MAX 640
#define N3BT_LEARN 8            /* so many of his hit spacings set the pulse, then it stays */
#define N3BT_ON_MS 70           /* a hit this close to the pulse is on it */
#define N3BT_WAVE_MS 9000      /* a wave this old goes to its heavy attack (the desperate rush: 2 s more) */
#define N3BT_OPEN_MIN 1300      /* slow time at least; his restart and the next wind-up come on top */
#define N3BT_SKIPS 0            /* so many attacks with a shorter recovery are passed over for the heavy one: he begins nothing in slow time anyway */
#define N3BT_HELD_PCT 6         /* his speed while an attack is held at its start */
#define N3BT_HELD_MAX 150         /* ms an attack is held at its start at most for the beat */
#define N3BT_DOWN_MS 600        /* he is down or staggered: the opening runs at least so much longer; it ends when he is up */
#define N3BT_LATE_MS 900        /* he has not come for this long outside an opening: his steps hurry */
#define N3BT_SEQ 24
#define N3BT_LAST_PCT 30        /* the last stand; a wave in its second half is played out first, slow time and all */
#define N3BT_RISE_PCT 22        /* so much faster his attacks are at the end of the fight than at its start (Nightmare) */
#define N3BT_GETUP_MS 1000      /* the attack he gets up from a Ki break with: free this long after its last hit */
#define N3BT_TAIL_MS 1000       /* his string ran on from the heavy attack before the slow time was this long: the wave is not over yet */
#define N3BT_GUARD_MS 8000      /* he cannot be Ki broken in his first attacks after a break or in the last stand, at most this long */

enum { N3BL_CALM = 0, N3BL_PROBE, N3BL_BUILD, N3BL_RUSH, N3BL_HEAVY, N3BL_OPEN, N3BL_N };  // how hard he presses
enum { N3BE_WAVE = 0, N3BE_BREAK, N3BE_STAGGER, N3BE_LAST };                               // what an opening came from; LAST: the last stand cut the wave off
enum { N3BS_NONE = 0, N3BS_EARLY, N3BS_LATE, N3BS_EXTRA, N3BS_SHORT, N3BS_DRAG, N3BS_AGAIN };                     // the surprises
enum { N3CD_FREE = 0, N3CD_HOLD, N3CD_DUE };                                               // the boss's attack countdown: leave it, keep it up, attack now
static inline const char* N3BeatLevelName(int l) { static const char* const k[N3BL_N] = {"calm", "probing", "building", "rush", "heavy", "open"}; return l >= 0 && l < N3BL_N ? k[l] : "?"; }
static inline const char* N3BeatEndName(int e) { return e == N3BE_LAST ? "his last stand" : e == N3BE_BREAK ? "Ki break" : e == N3BE_STAGGER ? "he is staggered" : "after his heavy attack"; }
static inline const char* N3BeatOffName(int s) { static const char* const k[7] = {"on the beat", "early", "late", "one more", "heavy too soon", "a slower one, then a quick one", "a second rush"}; return k[s >= 0 && s < 7 ? s : 0]; }

#define N3BT_WINS 12
typedef struct N3BeatAct {      // what the boss does now
    int ok;                     // its action could be read
    int attack;                 // it is an attack
    uint64_t row;               // which action (changes = a new action)
    int hit;                    // first hit frame of the attack, 0 = not known
    int down;                   // Ki broken
    int end;                    // last hit frame, 0 = not known
    int react;                  // a hit reaction: the player staggered him. Never faster, never cut short, no attack asked for
    int link;                   // his string goes on by itself after this attack: it cannot be the heavy one. 1 = his data says so, 2 = seen in the fight
    double frame;               // the game's own action frame now, 0 = not known: b->frames is used
    int rec;                    // the frame his own recovery is over at if nothing cuts it, 0 = not known
    double rate;                // how fast `frame` runs against b->frames, 0 = as fast
    int busy;                   // no attack, but a move he is not sent on from (a leap, a turn of his own)
    int past;                   // by his own clock and data his last blow is over: 1 = yes, -1 = not yet, 0 = not known (b->frames is used)
    int shared;                 // a move all bosses share: a change of form, getting up, a stagger. Nothing is asked for while it runs
    int locked;                 // the cancel lock: this attack plays its own recovery out, only his strings go on by themselves
    int piece;                  // the attack that begins now is a part of the string before it: never the heavy one
    int nw, noMid; short ws[N3BT_WINS], we[N3BT_WINS]; double clock;   // the attack's blows by its own data, on his own clock: from .. until frame, those that touch are one; his clock now, 0 = not known; no pause inside this attack (a grab, in the air, a leap)
    int broke, rising;          // a big reaction runs (a Ki break, a burst counter, a grapple, a finisher); he is getting up or changes his form
    int from, cut;              // the frame from which he may choose anew (0 = as his attack has it); the blow after which he may leave it inside his string
} N3BeatAct;
typedef struct N3BeatStats {    // the fight in numbers
    double lv[N3BL_N], all, idle, held; int heldN;  // held: ms he was kept back with no move of his own running, in so many openings
    int gap[51], gapN, gapMax;  // ms per level, ms without an attack; gaps between attacks in a wave by 100 ms
    int waves, attacks[4], off, open[3]; int openN; double openSum, openMin, openMax, hole;  // hole: ms of the holes inside the waves
} N3BeatStats;
typedef struct N3RushBeat {
    N3RushState timed;          // fallback: the timed phases (also holds the random numbers)
    int inited, useTimed;
    char seq[N3BT_SEQ]; int pos, shape, last;  // the wave: c p b r = the levels, H = the heavy attack; its shape
    uint64_t waveAt; int again, desperate;     // since when; 1 = a second rush follows; 1 = the desperate rush runs, 2 = it is over
    double rise;                // how much harder this wave is, 0 = as the fight began .. 1
    int keep, hole, waveMax;    // he begins no attack of his own now; the player's time inside the wave (rush_bar.h); a wave this old goes to its heavy attack, 0 = N3BT_WAVE_MS
    int song, secOn; uint64_t aim;  // rush_song.h leads: one speed a section, no surprises; the section heard now + 1; when the asked attack's first blow shall land
    int mark; float markLeft, markRate; double markAt;  // rush_mark.h: 1 = the gap (green), 2 = a cancel (purple); how much is left, 1 .. 0, how fast it goes (a ms), when that was (RushMs)
    int evOn, evKind; float evLeft;  // rush_event.h leads: which speed event runs, how much of it is left, 1 .. 0 (for the painter)
    int storm;                  // this wave began at full speed right out of the slow time
    double press;               // how hard he presses, 0 .. 1, moving smoothly (N3BeatPressure: for the painter)
    int lvl, off, wasOff;       // the running attack's level, its surprise (N3BS_*), whether the last attack was one
    int sudden;                 // after a slower one: the next attack comes very fast
    int wave, waveX;            // the wave's one speed in %, and its tempo x (N3BeatTempo)
    uint64_t beatAt; int beatLen;  // a beat of the grid, how long a beat is in this wave: the faster he is, the shorter
    uint64_t heldTill; int heldMs;  // the running attack is held until then
    int rec, skips, keptBack;   // the running attack's own recovery is over at this frame; attacks passed over for the heavy one; this opening he was kept back
    int ranOn; uint64_t ranFrom;  // this tick: his string ran on from the heavy attack; from which action, 0 = with a step between
    int since, offWas;          // attacks since the last surprise, which one it was
    int tail, getup;            // his string ran on from the heavy attack so many times; the attack he gets up from a Ki break with runs
    int guard; uint64_t guardAt;  // so many attacks without a Ki break, since when
    char prev[N3BT_SEQ], played[N3BT_SEQ * 2]; int prevWhy, staggers, prevStaggers; char prevPlayed[N3BT_SEQ * 2];  // the wave before: planned, played, N3BE_*, staggers in it; what is played now
    int fromKeep, from;         // he is let go at this action frame of the running attack (0 = lead says it): the game only looks when the frame passes, so it is told ahead
    int open, openMs, openLeft, why; double openFree;  // the opening: its length, ms left, N3BE_*, ms really free
    int pulse, nlen, len[N3BT_LEARN];          // his pulse, from the frames between his hits
    uint64_t hitAt; int hitSeen;               // his last hit; 1 = there was one, 2 = this attack's first, 3 = its last
    double sinceHit;            // action frames since his last hit
    int kind;                   // N3R_* nearest to the speed (N3R_NONE = about the base speed)
    int tempo, pct, target;     // the attack's speed; the speed now
    int shown;                  // the Ki bar's kind
    int warn; uint64_t warnAt;  // the kind the bar moves towards (N3R_*, -1 = none) and since when
    int lead, cd;               // early follow-ups: -1 = not led, 0 = no, 1 = yes; N3CD_*
    uint64_t row, was, seenAt, attackAt; int attacking, hit, end;
    double frames;              // action frames of the running attack so far
    int changed, newWave, openBegan;  // this tick: an attack with its speed / a wave / an opening began
    N3BeatStats st;
} N3RushBeat;

static inline void N3BeatReset(N3RushBeat* b, uint32_t seed) {
    memset(b, 0, sizeof *b); N3RushReset(&b->timed, seed); b->pct = b->tempo = b->target = 100; b->warn = b->lead = -1; b->shape = -1; b->pulse = N3BT_PULSE_MS;
}
static inline int N3BeatOn(const N3RushCfg* c) { return N3RushChance(c, 0) > 0 && c->fastW + c->slowW + c->odW > 0; }
static inline int N3BeatDice(N3RushBeat* b, int pct) { return (int)((N3RushRand(&b->timed) >> 8) % 100u) < pct; }
static inline int N3BeatRoll(N3RushBeat* b, int lo, int hi) { return hi <= lo ? lo : lo + (int)((N3RushRand(&b->timed) >> 8) % (uint32_t)(hi - lo + 1)); }
// Tempo x (hundredths): -100 = the config's slow speed, 0 = normal, 100 = fast, 200 = overdrive. A weight of 0 takes that kind out.
static inline int N3BeatX(const N3RushCfg* c, int x) {
    if (x < 0) return c->slowW > 0 ? x < -100 ? -100 : x : 0;
    if (c->fastW <= 0) return c->odW > 0 && x >= 130 ? 200 : 0;
    return c->odW <= 0 && x > 100 ? 100 : x > 200 ? 200 : x;
}
static inline int N3BeatTempo(const N3RushCfg* c, int x) {
    x = N3BeatX(c, x);
    return N3RushScaled(c, x < 0 ? 100 + (100 - c->slowPct) * x / 100 : x <= 100 ? 100 + (c->fastPct - 100) * x / 100 : c->fastPct + (c->odPct - c->fastPct) * (x - 100) / 100);
}
// The four steps, each with the room it may give way in: 0 slow, 1 steady, 2 fast, 3 very fast.
static const int kN3BeatStep[4][3] = {{-100, -80, -50}, {-40, 0, 60}, {36, 84, 140}, {96, 168, 200}};
static inline int N3BeatKindOf(const N3RushCfg* c, int step) { const int x = N3BeatX(c, kN3BeatStep[step][1]); return x <= -40 ? N3R_SLOW : x < 40 ? N3R_NONE : x <= 115 ? N3R_FAST : N3R_OD; }
static inline int N3BeatLevelStep(int lvl) { return lvl == N3BL_HEAVY ? 1 : lvl == N3BL_RUSH ? 3 : lvl == N3BL_BUILD ? 2 : 1; }
static inline int N3BeatLetter(char l) { return l == 'c' ? N3BL_CALM : l == 'p' ? N3BL_PROBE : l == 'b' ? N3BL_BUILD : l == 'r' ? N3BL_RUSH : N3BL_HEAVY; }
static inline int N3BeatOff(int ms, int pulse) { const int e = ms % pulse; return e < pulse - e ? e : pulse - e; }  // how far from the pulse
// The speed of a place in a step (0 low end, 1 middle, 2 top) in this wave. The slow step never gets faster: the heavy attack stays readable.
static inline int N3BeatStepPct(const N3RushCfg* c, const N3RushBeat* b, int step, int at) {
    const int p = N3BeatTempo(c, kN3BeatStep[step][at]), most = c->chancePct >= 50 ? N3BT_RISE_PCT : c->chancePct >= 40 ? N3BT_RISE_PCT * 2 / 3 : N3BT_RISE_PCT / 3;
    return step ? N3RushClampSpeed(p + (int)(p * most * b->rise / 100 + 0.5)) : p;
}
// The wave's one speed: every attack in it has it, so the wind-ups look the same each time and only the time between the blows makes the rhythm. The next wave
// is clearly slower or faster; the later in the fight, the faster both.
static inline void N3BeatWaveTempo(const N3RushCfg* c, N3RushBeat* b, int heat) {
    static const int k[4][2] = {{20, 60}, {60, 125}, {80, 160}, {100, 190}};
    const int lo = k[heat][0], hi = k[heat][1], up = b->desperate == 1 || b->storm || (b->st.waves && b->waveX * 2 < lo + hi);   // slow and quick waves in turn, the last stand quick
    b->waveX = (up ? hi : lo) + N3BeatRoll(b, -8, 8); const int p = N3BeatTempo(c, b->waveX), most = c->chancePct >= 50 ? N3BT_RISE_PCT : c->chancePct >= 40 ? N3BT_RISE_PCT * 2 / 3 : N3BT_RISE_PCT / 3;
    b->wave = N3RushClampSpeed(p + (int)(p * most * b->rise / 100 + 0.5));
}
// ms until a blow `hit` frames into an attack begun at `at` would be on the next beat; 0 = it is, or nothing is known.
static inline int N3BeatWait(const N3RushBeat* b, int hit, uint64_t at) {
    if (hit <= 0 || !b->beatAt || b->beatLen <= 0 || b->wave <= 0 || at < b->beatAt) return 0;
    const int g = b->beatLen, w = g - (int)((at - b->beatAt + (uint64_t)(hit * 100 / (b->wave * 0.06))) % (uint64_t)g); return w == g ? 0 : w;
}
// The speed of an attack in a wave: the wave's, and a hold at its very start as long as its first blow needs to the beat.
static inline int N3BeatFitWave(const N3RushCfg* c, const N3RushBeat* b, int hit, int piece, uint64_t now, int* held) {
    const int base = N3RushScaled(c, 100), want = hit > 0 && !piece ? (int)(hit * 100 / (N3BT_WIND_MS * 0.06)) : N3RUSH_SPEED_MAX, most = want > base ? want : base;
    const int mid = N3RushClampI(b->wave, 0, most), d = mid * N3BT_SPREAD_PCT / 100, g = b->beatLen; int p = mid; double best = 1e9; *held = 0;
    if (hit <= 0 || !b->beatAt || g <= 0 || now < b->beatAt) return mid;
    for (int q = mid - d; q <= mid + d && q <= N3RUSH_SPEED_MAX; ++q) {
        const int at = (int)((now - b->beatAt) % (uint64_t)g) + (int)(hit * 100 / (q * 0.06)), e = N3BeatOff(at, g), w = g - at % g; const double dev = q > mid ? q - mid : mid - q;
        if (e * 1.5 + dev < best) { best = e * 1.5 + dev; p = q; *held = 0; }
        if (w <= N3BT_HELD_MAX && e > 20 && w * 0.15 + dev < best) { best = w * 0.15 + dev; p = q; *held = w; }
    }
    return p;
}
static inline int N3BeatLow(const N3RushCfg* c, int hp) { return hp >= 0 && hp < (c->enrageHpPct > 0 ? c->enrageHpPct : 40); }
static inline int N3BeatOffPct(const N3RushCfg* c, int lvl, int hp, int since, double rise) { (void)c; (void)lvl; (void)hp; (void)rise; return since > 6 ? 10 : 0; }   // a surprise now and then: the pattern is what he shall be read by
// How hot the fight is, 0 .. 3: the first wave is calm, then it only rises, with the waves and with the health he has lost.
static inline int N3BeatHeat(const N3RushCfg* c, const N3RushBeat* b, int hp) {
    const int w = b->st.waves, h = (w >= 1) + (w >= 4 || (hp >= 0 && hp <= 65)) + (N3BeatLow(c, hp) || w >= 8); return c->chancePct < 40 && h > 1 ? 1 : h;
}
// The next wave: a shape by the heat, never the last one again where there is a choice.
static inline void N3BeatWave(const N3RushCfg* c, N3RushBeat* b, int hp, uint64_t now) {
    static const char* const k[4][3] = {{"cbbbrrH", "cbbrrrH", "cbrrrrH"}, {"bbbrrrH", "bbrrrH", "brrrrH"}, {"bbrrrH", "brrrrH", "bbrrrrH"}, {"brrrrH", "bbrrrrH", "brrrH"}};
    const int h = N3BeatHeat(c, b, hp); int s = N3BeatRoll(b, 0, 2); const char* f;
    if (h * 3 + s == b->shape) s = (s + N3BeatRoll(b, 1, 2)) % 3;
    memcpy(b->prev, b->seq, sizeof b->prev); memcpy(b->prevPlayed, b->played, sizeof b->prevPlayed); b->prevWhy = b->why; b->prevStaggers = b->staggers; b->staggers = 0; b->played[0] = 0;
    b->tail = b->skips = 0; b->sudden = 0; b->guard = b->why == N3BE_BREAK ? 2 : 0; b->guardAt = now;
    { const double w = (b->st.waves > 10 ? 10 : b->st.waves) * 0.05, l = (hp >= 0 && hp <= 100 ? 100 - hp : 0) * 0.008, r = w + l > 1 ? 1 : w + l; if (r > b->rise) b->rise = r; }  // never easier again
    if (b->desperate == 1) b->desperate = 2;
    const int stormed = b->storm; b->storm = b->waveMax = 0;
    if (hp >= 0 && hp <= N3BT_LAST_PCT && !b->desperate) { b->desperate = 1; b->again = 0; b->guard = 4; f = "brrrrrH"; }
    else if (b->desperate) { static const char* const e[3] = {"brrrrH", "rrrrH", "brrrH"}; s = N3BeatRoll(b, 0, 2); if (s == b->shape - 20) s = (s + 1) % 3; b->shape = 20 + s; f = e[s]; b->again = 0; }
    else if (h >= 2 && !stormed && b->why == N3BE_WAVE && N3BeatDice(b, 25)) { f = "rrrrH"; b->storm = 1; b->shape = 30; b->again = 0; }   // no build-up: the rush is back at once
    else { f = k[h][s]; b->shape = h * 3 + s; b->again = h >= 1 && N3BeatDice(b, 10); }
    if (b->why == N3BE_BREAK) while (*f == 'c' || *f == 'p') ++f;              // out of a Ki break he comes building up at least
    strcpy(b->seq, f); b->pos = 0; b->waveAt = now; b->last = 0;
    if (b->song) { strcpy(b->seq, "rH"); b->again = 0; b->waveMax = 60000; return; }       // rush_song.h has the speed and the order
    N3BeatWaveTempo(c, b, h);
}
// How much of his own recovery is left, in ms at speed pct: from his last hit on, or from `frames` on if that is later. 0 = not known.
static inline int N3BeatRest(const N3RushBeat* b, int pct, double frames) { const double from = frames > b->end ? frames : b->end; return b->end > 0 && b->rec > from ? (int)((b->rec - from) / (pct * 0.0006)) : 0; }
// How long his slow time after a heavy attack shall be; a longer recovery of his is cut there, a shorter one is all there is. His restart and the next wind-up come on top. Calmer tiers give more, a higher cancel chance (Relentless) less.
static inline int N3BeatOpenMs(const N3RushCfg* c, N3RushBeat* b, int hp, int why) {
    const int r = N3BeatRoll(b, 0, 99), l = b->desperate ? 0 : (int)(20 * (1 - b->rise)); int ms;   // from 2 - 2.5 s at first to about 1.5 s at the end: always clearly longer than a hole in the wave
    if (why == N3BE_STAGGER) return N3BT_DOWN_MS;                           // on top of the stagger itself
    ms = r >= 100 - l ? N3BeatRoll(b, 2600, 2900) : N3BeatRoll(b, 2050 - (int)(400 * b->rise), 2500 - (int)(500 * b->rise));
    ms = ms * N3RushClampI(100 + (60 - N3RushChance(c, hp)) / 2, 80, 115) / 100;
    return ms < N3BT_OPEN_MIN ? N3BT_OPEN_MIN : ms;
}
static inline void N3BeatOpen(const N3RushCfg* c, N3RushBeat* b, int hp, int why) {
    int ms = N3BeatOpenMs(c, b, hp, why);
    b->openMs = b->openLeft = ms; b->keptBack = 0; b->open = b->openBegan = 1; b->openFree = 0; b->why = why; ++b->st.open[why];
}
// Another hit, `frames` after the last one: the pulse is the spacing that most of them are a multiple of, at the speeds he plays them.
static inline void N3BeatLearn(const N3RushCfg* c, N3RushBeat* b, int frames) {
    if (b->nlen >= N3BT_LEARN || frames < 15 || frames > 240) return;
    b->len[b->nlen++] = frames; if (b->nlen < N3BT_LEARN) return;
    const int sp[3] = {N3BeatTempo(c, 0), N3BeatTempo(c, 84), N3BeatTempo(c, 168)}; double best = 1e18;
    for (int t = N3BT_PULSE_MIN; t <= N3BT_PULSE_MAX; t += 10) {            // the beat his blows are nearest to, as a part of its length
        double wait = 0; for (int i = 0; i < b->nlen; ++i) for (int k = 0; k < 3; ++k) wait += (double)N3BeatOff((int)(b->len[i] * 100 / (sp[k] * 0.06)), t) / t;
        if (wait < best) { best = wait; b->pulse = t; }
    }
}
// the timed phases: what the timer does within the next N3BT_WARN_MS (the timer itself, on a copy), -1 = nothing
static inline int N3BeatTimedNext(const N3RushCfg* c, const N3RushState* s, uint64_t now, int hp) {
    if (s->kind != N3R_NONE) return N3RushShownKind(s, now) != N3R_NONE && now + (uint64_t)s->rampMs + N3BT_WARN_MS > s->until ? N3R_NONE : -1;
    if (!s->inited || now + N3BT_WARN_MS < s->next) return -1;
    N3RushState x = *s; N3RushStep(c, &x, s->next > now ? s->next : now, hp);
    return x.kind != N3R_NONE ? x.kind : -1;
}
// announce kind k from now on (-1 = nothing)
static inline void N3BeatWarn(N3RushBeat* b, int k, uint64_t now) { if (k != b->warn) { b->warn = k; b->warnAt = now; } }
// The Ki bar is on its way: something is announced and it is not the colour shown already.
static inline int N3BeatSoon(const N3RushBeat* b) { return b->warn >= 0 && b->warn != b->shown; }
// An attack of the wave starts: its level, its surprise, its speed.
static inline void N3BeatAttack(const N3RushCfg* c, N3RushBeat* b, uint64_t now, int hp, int link) {
    if (b->newWave || !b->beatLen) { b->beatAt = 0; b->beatLen = N3RushClampI(b->pulse * 135 / (b->wave > 0 ? b->wave : 100), N3BT_BEAT_MIN, N3BT_BEAT_MAX); }   // one beat for the whole wave, from its first blow on; it goes with the wave's speed
    const int heavyAt = (int)strlen(b->seq) - 1, old = now - b->waveAt > (uint64_t)(b->waveMax ? b->waveMax : N3BT_WAVE_MS) + (b->desperate == 1 ? 2000 : 0), sudden = b->sudden, shortRest = N3BeatRest(b, N3BeatStepPct(c, b, 0, 1), 0) < N3BT_OPEN_MIN; int off = 0, lvl, step;
    if (link == 2 && now - b->waveAt > (uint64_t)(b->waveMax ? b->waveMax : N3BT_WAVE_MS) + 4000) link = 0;             // what was seen once may be wrong: it gets another try
    if (old) b->pos = heavyAt;
    lvl = N3BeatLetter(b->seq[b->pos]); step = lvl == N3BL_HEAVY && c->fastW <= 0 ? 0 : N3BeatLevelStep(lvl);   // near his normal speed: a slow wind-up kills the beat; slow only where nothing is fast
    b->sudden = 0; if (b->since < 99) ++b->since;
    if (lvl == N3BL_HEAVY && (link || b->ranOn || (shortRest && b->skips < (old ? 1 : N3BT_SKIPS)))) { b->skips += !link && !b->ranOn; lvl = N3BL_RUSH; step = 3; }  // his string runs on, or no room after this one: the rush goes on until one with a real recovery comes
    else if (sudden) { if (lvl != N3BL_HEAVY) step = 3; }                         // the quick one after the slower one
    else if (lvl == N3BL_HEAVY && b->again && !b->wasOff && b->offWas != N3BS_AGAIN && !b->tail && !old) {                 // it seemed over: the rush starts once more, before any slow time
        b->again = 0; off = b->offWas = N3BS_AGAIN; b->seq[heavyAt] = 'r'; b->seq[heavyAt + 1] = 'r'; b->seq[heavyAt + 2] = 'H'; b->seq[heavyAt + 3] = 0; lvl = N3BL_RUSH; step = 3;
    }
    else if (!b->song && !b->wasOff && b->pos && !old && !b->tail && N3BeatDice(b, N3BeatOffPct(c, lvl, hp, b->since, b->rise))) {
        int o = N3BS_NONE;
        for (int i = 0; i < 4 && (o == N3BS_NONE || o == b->offWas); ++i) {
            const int q = N3BeatRoll(b, 0, 99);
            o = lvl == N3BL_HEAVY ? N3BS_EXTRA : lvl == N3BL_RUSH && !link && !shortRest && b->desperate != 1 && q < 45 ? N3BS_SHORT : q < 75 ? N3BS_EXTRA : N3BS_NONE;   // which attack and when the heavy one comes, never another speed
        }
        if (o != b->offWas) off = o;
        if (off) b->offWas = off;
        if (off == N3BS_EXTRA) { lvl = N3BeatLetter(b->seq[b->pos ? b->pos - 1 : 0]); step = N3BeatLevelStep(lvl); }
        else if (off == N3BS_SHORT) { b->pos = heavyAt; lvl = N3BL_HEAVY; step = c->fastW <= 0 ? 0 : N3BeatLevelStep(lvl); }
        else if (off == N3BS_DRAG) step = 1;
        else if (off == N3BS_LATE) --step;
        else if (off == N3BS_EARLY) ++step;
    }
    if (off) b->since = 0;
    int held = 0; if (!b->song) b->tempo = N3BeatFitWave(c, b, b->hit, link != 0, now, &held);
    else { b->tempo = b->wave; if (b->aim && !link) held = N3RushClampI((int)((int64_t)b->aim - (int64_t)now) - (int)(b->hit * 100 / (b->tempo * 0.06)), 0, N3BT_HELD_MAX); if (held < 12) held = 0; } b->heldMs = held; b->heldTill = held ? now + (uint64_t)(held * 100 / (100 - N3BT_HELD_PCT * 100 / b->tempo)) : 0; b->kind = N3BeatKindOf(c, step);
    b->lvl = lvl; b->off = off; b->wasOff = off != 0; b->st.off += off != 0; ++b->st.attacks[b->kind & 3]; b->last = lvl == N3BL_HEAVY;
    b->sudden = off == N3BS_DRAG;
    if (!b->song && off != N3BS_EXTRA && lvl != N3BL_HEAVY && b->pos < heavyAt) ++b->pos;
    if (b->guard && !b->newWave) --b->guard;
    { const size_t n = strlen(b->played); if (n + 1 < sizeof b->played) { b->played[n] = "cpbrH?"[lvl]; b->played[n + 1] = 0; } }
}
// One step (game thread, 20 Hz and at each new action). now = the event clock (stands still while paused), hp = boss HP % or -1. Returns the boss speed %.
static inline int N3BeatStep(const N3RushCfg* c, N3RushBeat* b, uint64_t now, int hp, const N3BeatAct* a) {
    const int base = N3RushScaled(c, 100);
    b->changed = b->newWave = b->openBegan = b->ranOn = b->keep = 0;
    if (!b->inited) { b->inited = 1; b->was = b->seenAt = b->attackAt = now; b->pct = b->tempo = b->target = base; N3BeatWave(c, b, hp, now); }
    const int dt = (int)(now - b->was); b->was = now; const uint64_t rowWas = b->row;
    if (!N3BeatOn(c)) { b->warn = b->lead = -1; b->cd = N3CD_FREE; b->open = 0; b->kind = b->shown = N3R_NONE; b->lvl = 0; return b->pct = b->tempo = b->target = base; }
    if (a->ok) b->seenAt = now;
    const int begun = a->ok && a->attack && a->row != b->row, start = begun && !a->down, was = b->attacking;  // what he tries while his Ki is broken is no wave
    b->sinceHit += (double)dt * b->pct * 0.0006;
    if (was) {
        b->frames += (double)dt * b->pct * 0.0006;                          // 60 action frames a second at 100 %
        for (int k = 2; k < 4; ++k) {                                       // his first hit, and the last if it comes well after it
            const int f = k == 2 ? b->hit : b->end > b->hit + 30 ? b->end : 0;
            if (f <= 0 || b->frames < f || b->hitSeen >= k) continue;
            const double late = b->frames - f; if (b->hitSeen) N3BeatLearn(c, b, (int)(b->sinceHit - late)); b->hitSeen = k; b->sinceHit = late; b->hitAt = now - (uint64_t)(late / (b->pct * 0.0006)); if (k == 2 && !b->beatAt && b->beatLen) b->beatAt = b->hitAt;
        }
    }
    b->attacking = a->ok && a->attack;
    if (was && a->ok && a->row == b->row && a->end > 0 && !a->down) { b->end = a->end; b->rec = a->rec; }   // learned while it runs
    if (a->ok && a->row != b->row) b->getup = 0;
    if (begun && a->down) { b->frames = 0; b->hit = a->hit; b->end = a->end; b->hitSeen = b->hitSeen != 0; b->last = 0; b->rec = 0; b->heldTill = 0; b->kind = N3R_NONE; b->tempo = base; b->fromKeep = a->end > 0 ? a->end + (int)(N3BT_GETUP_MS * 0.0006 * base) : 0; b->getup = a->end > 0; }
    b->row = a->ok ? a->row : b->row;
    if (b->useTimed && start && b->timed.kind == N3R_NONE) { b->useTimed = 0; b->open = 0; N3BeatWave(c, b, hp, now); }  // its attacks can be read after all
    if (!b->useTimed && (now - b->seenAt > N3BT_BLIND_MS || now - b->attackAt > N3BT_QUIET_MS)) { b->useTimed = 1; b->open = 0; b->cd = N3CD_FREE; b->lead = -1; }
    if (b->useTimed) {
        if (b->attacking) b->attackAt = now;
        const int k = b->timed.kind; const N3RushState* q = &b->timed;       // its event starts at its own time, not at this tick: what was announced comes
        const uint64_t at = q->inited && q->kind == N3R_NONE && now >= q->next && now - q->next < N3BT_WARN_MS ? q->next : now;
        b->pct = b->tempo = N3RushStep(c, &b->timed, at, hp);
        b->kind = b->timed.kind; b->target = b->timed.target; b->shown = N3RushShownKind(&b->timed, now); b->changed = b->kind != k;
        N3BeatWarn(b, N3BeatTimedNext(c, &b->timed, now, hp), now);
        return b->pct;
    }
    // ---- the opening ----
    const int spent = was && b->frames >= (b->end > 0 ? b->end : b->hit > 0 ? b->hit + 20 : 1e9);  // it can no longer hit
    if (a->down && (!b->open || b->why != N3BE_BREAK)) N3BeatOpen(c, b, hp, N3BE_BREAK);
    else if (!b->open && a->react) { N3BeatOpen(c, b, hp, N3BE_STAGGER); ++b->staggers; }
    else if (!b->open && b->last && !start && (spent || !b->attacking)) N3BeatOpen(c, b, hp, N3BE_WAVE);
    else if (b->open) {
        b->openFree += dt; b->openLeft -= dt; if (b->why == N3BE_STAGGER) b->waveAt += (uint64_t)dt;
        if (a->down || a->react) { if (b->openLeft < N3BT_DOWN_MS) b->openLeft = N3BT_DOWN_MS; }
        else if (!b->attacking) {                                           // no move of his own runs any more: he comes, unless the slow time was too short
            if (b->why != N3BE_WAVE) b->openLeft = 0;                       // after the heavy attack he recovers, steps and turns: the whole slow time is the player's
            else { b->st.held += dt; if (!b->keptBack) { b->keptBack = 1; ++b->st.heldN; } }
        }
    }
    if (start) {
        const int ranOn = b->last && b->tail < 2 && (!b->open || (b->why == N3BE_WAVE && b->openFree < N3BT_TAIL_MS));
        if (ranOn) { if (b->open) { b->open = 0; --b->st.open[N3BE_WAVE]; } ++b->tail; b->last = 0; b->ranOn = 1; b->ranFrom = was ? rowWas : 0; }  // the heavy one was not the end of his string: the next one is
        else if (b->open) {                                                      // whatever starts ends the opening and belongs to a wave
            N3BeatStats* s = &b->st; b->open = 0; ++s->openN; s->openSum += b->openFree; if (b->openFree > s->openMax) s->openMax = b->openFree; if (!s->openMin || b->openFree < s->openMin) s->openMin = b->openFree;
            if (b->why != N3BE_STAGGER || b->last) b->newWave = 1;          // after a stagger the same wave goes on, not below its build-up
            else while (b->seq[b->pos] == 'c' || b->seq[b->pos] == 'p') ++b->pos;
        } else if (b->last) { b->why = N3BE_WAVE; b->openFree = 0; b->newWave = 1; }          // no opening came after the heavy one: straight on
        if (!b->newWave && !b->song && b->st.waves && !b->desperate && hp >= 0 && hp <= N3BT_LAST_PCT && now - b->waveAt < N3BT_WAVE_MS / 2) { b->why = N3BE_LAST; b->openFree = 0; b->newWave = 1; }
        if (b->newWave) N3BeatWave(c, b, hp, now); else if (!b->st.waves) { b->newWave = 1; b->waveAt = now; }
        if (b->newWave) ++b->st.waves;
    }
    // ---- an attack starts: its one speed ----
    if (start) {
        const int gap = (int)(now - b->attackAt);
        if (b->st.attacks[0] + b->st.attacks[1] + b->st.attacks[2] + b->st.attacks[3] && !b->newWave) { ++b->st.gap[gap > 5000 ? 50 : gap / 100]; ++b->st.gapN; if (gap > b->st.gapMax) b->st.gapMax = gap; }
        b->frames = 0; b->hit = a->hit; b->end = a->end; b->rec = a->rec; b->heldTill = 0; b->changed = 1; b->hitSeen = b->hitSeen != 0;
        N3BeatAttack(c, b, now, hp, a->link ? a->link : a->piece);
    }
    if (b->attacking) b->attackAt = now;
    const int late = !b->open && !b->hole && !b->attacking && (int)(now - b->attackAt) > N3BT_LATE_MS, next = b->open ? N3BL_OPEN : N3BeatLetter(b->seq[b->pos]), nextStep = b->sudden && next != N3BL_HEAVY ? 3 : N3BeatLevelStep(next);
    if (!b->attacking) {                                                    // steps and turns: at the pace of what comes
        const int k = b->open ? b->openLeft > 0 || a->down ? 0 : 3 : b->hole ? 1 : late ? 3 : next == N3BL_HEAVY ? 3 : N3BeatLevelStep(next);
        b->tempo = a->react || a->down ? base < 100 ? base : 100 : k ? b->wave : N3BeatTempo(c, b->openFree > 1200 ? 0 : -100); b->kind = a->react || a->down ? N3R_NONE : N3BeatKindOf(c, k);
    }
    else if (b->open && b->why == N3BE_WAVE && b->openLeft <= 0 && !a->down) { b->tempo = b->wave; b->kind = N3BeatKindOf(c, 1); }   // the slow time is over and his own recovery is not: at the wave's speed
    else if (b->open && b->why == N3BE_WAVE && !a->down) { b->tempo = N3BeatTempo(c, -100); b->kind = N3BeatKindOf(c, 0); }   // the heavy attack's last blow is over: his follow-through is slow and the bar turns at once, so the slow time can be seen from its first moment
    b->shown = b->kind;
    N3BeatWarn(b, b->open ? b->openLeft <= N3BT_WARN_MS ? N3BeatKindOf(c, 1) : -1 : b->last ? N3R_NONE : N3BeatKindOf(c, nextStep), now);
    if (b->open) { const int done = b->openLeft <= 0 && !a->down; b->cd = done ? N3CD_DUE : N3CD_HOLD; b->lead = done && !a->locked; if (b->attacking && !a->down && b->openLeft < 150) b->cd = N3CD_DUE; }
    else if (!b->attacking) { b->cd = N3CD_DUE; b->lead = 1; }
    else { b->lead = !b->last && !a->locked; b->cd = b->last ? N3CD_HOLD : N3CD_DUE; }   // his recovery is skipped only where the cancel lock lets it
    if (!a->down && hp) { b->st.all += dt; b->st.lv[b->open ? N3BL_OPEN : b->attacking ? b->lvl : next] += dt; if (!b->attacking) b->st.idle += dt; if (b->hole) b->st.hole += dt; }
    b->keep = (b->open && b->why == N3BE_WAVE && b->openLeft > 100 && !a->down);   // his heavy attack ends the wave
    b->from = 0;                                                            // while he still recovers: the frame at which the opening is over
    if (b->attacking && b->open && b->openBegan) b->fromKeep = (int)(b->frames + b->openMs * 0.0006 * b->tempo); else if (start) b->fromKeep = 0;
    if (b->attacking && b->fromKeep > 0 && (!a->down || b->getup) && (!a->locked || b->getup)) {
        const double left = b->fromKeep - b->frames; b->from = a->frame > 0 ? (int)(a->frame + (left > 1 ? left : 1) * (a->rate > 0 ? a->rate : 1)) : b->fromKeep;   // his frames may run faster or slower than the clock
        if (b->from < 1) b->from = 1;
        if ((!b->open || b->getup) && left < 0.009 * b->tempo) b->cd = N3CD_DUE;
    }
    {   // the pressure is on its way to the next attack's level already while this one runs, so it can be seen before the attacks speed up; 0 at a Ki break.
        // Its floor rises over the fight: a quiet moment later on still shows that he is not done
        static const double k[N3BL_N] = {0.15, 0.35, 0.65, 0.95, 0.5, 0.0};
        const double floor = N3RushClampI(5 * b->st.waves + (hp >= 0 ? 100 - hp : 0) / 4, 0, 45) / 100.0;
        double want = b->open ? b->openLeft > 700 ? 0 : k[N3BL_PROBE] : b->hole ? 0.2 : b->attacking && b->sudden ? 1.0 : b->last ? 0.1 : k[next];
        if (want < floor) want = floor;
        static const double kSec[4] = {0.38, 0.38, 0.66, 1.0};              // the section he is in, from its first attack on; nothing = the player's turn: a gap, slow time, he is staggered or down
        if (b->song) want = b->open || b->hole || a->react ? 0 : kSec[b->secOn & 3];
        const double take = b->song ? 150.0 : 500.0; b->press = a->down ? 0 : b->press + (want - b->press) * (dt >= take ? 1.0 : dt / take);
    }
    if (b->heldTill && (now >= b->heldTill || !b->attacking || a->down)) b->heldTill = 0;
    b->target = b->tempo; return b->pct = b->heldTill ? N3BT_HELD_PCT : b->tempo;
}
// For whoever paints it: how hard he presses now (0 .. 1, smooth); the wave's state is lvl (N3BL_*) or open, its surprise off.
static inline double N3BeatPressure(const N3RushBeat* b) { return b->press; }
static inline int N3BeatLevel(const N3RushBeat* b) { return b->open ? N3BL_OPEN : b->lvl; }
// Slow time now: he is open and will not attack. 1 from the moment it is certain (his string did not run on), 0 again a little before he is let go.
static inline int N3BeatSlow(const N3RushBeat* b, int down) { return b->inited && !b->useTimed && b->open && (down || ((b->openFree >= 200 || !b->attacking) && b->openLeft > 200)); }
// His Ki cannot be broken now: his first attacks after a break, and those of the last stand.
static inline int N3BeatGuard(const N3RushBeat* b, uint64_t now) { return b->inited && !b->useTimed && b->guard > 0 && !b->open && now - b->guardAt < N3BT_GUARD_MS; }
// How far this fight is, 0 .. 1: his lost health and the waves so far. It never falls while the fight lasts.
static inline double N3BeatFar(const N3RushBeat* b, int hp) {
    const double w = (b->st.waves > 10 ? 10 : b->st.waves) * 0.03, h = (hp >= 0 && hp <= 100 ? 100 - hp : 0) * 0.007; return w + h > 1 ? 1 : w + h;
}
// ---- when his blows really land ----
// An attack's frames in the game's data run on his own clock, which his attacks speed up and slow down themselves (up to twice as fast), so they say little about the
// time. Kept per action (id), in frames at 100 % from its start: when its first blow lands, when its last one is over, when his recovery is. From blows that
// landed on the player, or from the moment his clock passes the frame; the clock counts only once the blows have shown that it is the right one.
typedef struct N3BeatMove {
    uint64_t row; uint32_t id; int hit, cross, end, rec, len;   // hit = by a blow, cross = by his clock; end / rec = last hit and recovery over; len = it ran this long, the longest seen (rows without a recovery frame)
    int runs, runAt, stays;                                     // his string went on from it although he should wait: how often, from which frame; and how often it ran clearly past that frame
    int odd, oddN;                                              // a landing that does not fit the known one, how often in a row
    uint32_t from; int own, part, cut, lo, hi, used, chose, top, low; uint32_t who; uint64_t seen;   // rush_bar.h: the attack it first followed on; 1 he chose it himself, 2 it came inside a string; his string goes on from it; the earliest frame he went on to another attack; how far the player was, in cm; told how often, chosen by himself how often; the highest and the lowest health % he chose it at; whose attack it is; when he last chose it
} N3BeatMove;
typedef struct N3BeatMoves { N3BeatMove m[512]; int n, good, bad; } N3BeatMoves;
static inline N3BeatMove* N3BeatMoveOf(N3BeatMoves* k, uint64_t row, uint32_t id) {
    for (int i = 0; i < k->n; ++i) if (k->m[i].id == id) { k->m[i].row = row; return &k->m[i]; }
    if (k->n >= 512) k->n = 0;
    N3BeatMove* m = &k->m[k->n++]; memset(m, 0, sizeof *m); m->row = row; m->id = id; return m;
}
static inline int N3BeatClockOk(const N3BeatMoves* k) { return k->good >= 2 && k->good > k->bad * 2; }
static inline int N3BeatMoveHit(const N3BeatMoves* k, const N3BeatMove* m, int data) { return m->hit > 0 ? m->hit : m->cross > 0 && N3BeatClockOk(k) ? m->cross : data; }
// His string mostly goes on from this attack whatever is asked.
static inline int N3BeatMoveRuns(const N3BeatMove* m) { return m->runs > m->stays; }
static inline void N3BeatMoveRan(N3BeatMove* m, int at) { ++m->runs; if (!m->runAt || at < m->runAt) m->runAt = at > 0 ? at : 1; }
// The frame his clock passed `mark` between two looks, 0 = it did not.
static inline int N3BeatCross(double clock0, double at0, double clock, double at, int mark) {
    return mark > 0 && clock0 > 0 && clock0 < mark && clock >= mark && clock > clock0 ? (int)(at - (at - at0) * (clock - mark) / (clock - clock0) + 0.5) : 0;
}
// A blow landed `at` frames (at 100 %) after the attack's start; data / end = its hit frames, clock = his action frame then (0 = not read).
// A clearly later one is mostly his second blow, the first was dodged. Three in a row that agree on another time are believed, two if
// only the data speaks against them.
static inline void N3BeatMoveLanded(N3BeatMoves* k, N3BeatMove* m, double at, int data, int end, double clock) {
    if (clock > 0 && data > 0) { if (clock >= data - 4 && clock <= (end > data ? end : data) + 12) ++k->good; else ++k->bad; }
    if (at < 12) return;                                                    // the attack before it still flew
    const int f = (int)(at + 0.5), fits = !(data > 0 && (at < data * 0.4 || at > data + 25));
    if (m->hit ? f >= m->hit - 12 && f <= m->hit + 6 : fits) { if (!m->hit) m->hit = f; else if (f < m->hit) m->hit -= (m->hit - f + 1) / 2; else if (f > m->hit + 1) ++m->hit; m->oddN = 0; return; }   // the middle of what is seen: his blows vary by a few frames
    m->oddN = m->oddN && f >= m->odd - 5 && f <= m->odd + 5 ? m->oddN + 1 : 1; m->odd = f;
    if (m->oddN >= (m->hit ? 3 : 2)) { m->hit = f; m->oddN = 0; }
}
static inline int N3BeatGapMid(const N3BeatStats* s) { int n = 0; for (int i = 0; i < 51; ++i) if ((n += s->gap[i]) * 2 >= s->gapN && n) return i * 100; return 0; }
#endif
