// rush_event.h - Boss Rush: the boss's own speed comes in long events, like the parts of a song (pure, no game access; tests/rush_event_test.c).
// "He moving faster, he moving slower, he moving a lot faster, events that extend some time" (25 December). Glue: combat_rush.h RushEvent.
// What he does is his own: his mind and his strings choose, nothing is asked for. Everything he does runs at the event's speed: attacks, steps, walking, recoveries.
// Slower, faster, a lot faster: 8 to 12 s each, now and then 3 to 5 s of his normal speed between. The speed stands still inside an event and changes only between
// two attacks, always by a clear step. Mostly it builds up and then drops. Now and then he slows down to almost nothing between two blows of one attack and comes smoothly back to his speed
// (N3EV_GAP_MIDDLE), by the same rules in every difficulty. The older rules, a pause after an attack's last blow, stay in the code, not used: N3EV_GAP_END, N3EV_GAP_ANYWHERE 0.
#ifndef N3_RUSH_EVENT_H
#define N3_RUSH_EVENT_H
#include "rush_song.h"
#include <stddef.h>
#include <stdlib.h>

// ---- what an action of his is, by its motion number (row +0x20), the same for every boss: under 1000 standing, walking, steps; 1000 .. 5999 his attacks; from 6000 on getting up, changes of
// form, being held; 30000 .. 39999 hit reactions: small staggers first, from 30100 on Ki breaks, burst counters, grapples, finishers. What the player did to him or what the fight does with him is
// never refused (25 December: t11 refused his Ki break reaction in the middle of a swing, so he fought on through it).
enum { N3MO_UNKNOWN = -1, N3MO_MOVE = 0, N3MO_ATTACK, N3MO_OTHER, N3MO_STAGGER, N3MO_BREAK };
static inline int N3MotionKind(int m) { return m < 0 ? N3MO_UNKNOWN : m < 1000 ? N3MO_MOVE : m < 6000 ? N3MO_ATTACK : m < 30000 || m >= 40000 ? N3MO_OTHER : m < 30100 ? N3MO_STAGGER : N3MO_BREAK; }
#define N3MO_ASKED 10           /* a move that is not known as an attack, asked for so many times in a row, is let through */
static inline int N3MotionMayRefuse(int motion, int asked) { const int k = N3MotionKind(motion); return k == N3MO_ATTACK || (k == N3MO_MOVE && asked < N3MO_ASKED); }
// ---- the cancel lock from the t13 feel on: counted from the cancel that really came, never two attacks in a row in it (a string is one attack), harder tiers now and then two, never three. About one in 8 to 10 s of his attacking comes out of it
// (t12 on Yoritomo: one in 22 s; he was locked for whole strings after the wait was over, and ordinary ends of his attacks counted as cancels)
// The wait is the difficulty's own "lockout after a cancel" (cancelCdMs: 3.5 s in t13) and up to N3CX_SPREAD more; its chance is rolled once for each attack (100 % in the tiers).
#define N3CX_SPREAD 1500
#define N3CX_MIN 1500            /* never less, whatever Custom says */
typedef struct N3Cancels { uint64_t till; int last, no, twice; uint64_t full; } N3Cancels;   // no = this attack lost its roll
// Two in a row (25 December: "bit more cancelling multi bit on higher difficulties"): with `twice` % the very next attack may be left early as well, never a third. If it is not, or after it, the whole wait runs.
static inline void N3CancelEnd(N3Cancels* g, int cancelled, int string, int waitMs, int twice, uint32_t rnd, uint64_t now) {   // string: he went on with his own string. From Demon on every move of it counts as an attack, the caller says 0
    if (cancelled) {
        g->full = now + (waitMs < N3CX_MIN ? N3CX_MIN : waitMs) + rnd % (N3CX_SPREAD + 1); g->twice = !g->twice && (int)(rnd / 7919u % 100u) < twice; g->last = !g->twice; g->till = g->twice ? now : g->full;
    } else if (!string) { if (g->twice) { g->twice = 0; g->till = g->full; } g->last = 0; }
}
static inline int N3CancelMay(N3Cancels* g, int chance, uint32_t rnd, uint64_t now) { g->no = (int)(rnd % 100u) >= chance; return !g->last && !g->no && now >= g->till; }
// The wait ran out in the middle of a locked attack: from then on he may leave it early, but only while its last blow is still to come. Later the green mark counts his whole recovery already.
static inline int N3CancelLate(const N3Cancels* g, int locked, double frame, int end, uint64_t now) { return locked && end > 0 && frame < end && !g->last && !g->no && now >= g->till; }
// Did he really leave it early by his choice? Only out of an attack the lock let go, into something the lock would have refused: an attack or a step. Standing, turning, a change of form are his ordinary end.
static inline int N3CancelReal(int locked, int to) { return !locked && (to >= 0x4E20 || (to >= 0x3FB && to <= 0x3FD)); }
enum { N3EV_NORMAL = 0, N3EV_SLOW, N3EV_FAST, N3EV_VERY, N3EV_N };
// While his Ki is broken he is out of the rhythm, whatever he does: normal speed, no event, no gap, nothing refused, as in the plain game. Between two staggers he may stand up and begin an attack
// (24 December, before any choice of his was refused: 16:12:13, 19:31, 19:36, 19:38; also 25 December 01:30:29); his Ki comes back with the change of form that ends it. Only then the rhythm goes on.
static inline int N3EvWild(const N3RushCfg* c) { return c->fastPct >= 130; }   // the t13 feel and everything harder: hard to learn. What lies below it keeps the regular gaps and lengths
// ---- harder than the t13 feel (25 December: "good spot in terms of me expressing myself just not difficulty"): the difficulty's pressure value (chancePct) says how far, 60 = t13 to the letter,
// 70 = one tier up, 85 = two tiers up, in between it is in between. More of the highest speed, less slower. The pauses are the same in all of them ("the gap stuff shouldn't change as difficulty goes up"). Under 40 % health (enrageHpPct) the enrage value above t13's 25 adds to it.
#define N3EV_P0 60
#define N3EV_P1 70
#define N3EV_P2 85
static inline int N3EvBy(const N3RushCfg* c, int a, int b, int d) {
    const int p = N3RushClampI(c->chancePct, N3EV_P0, N3EV_P2); return p <= N3EV_P1 ? a + (b - a) * (p - N3EV_P0) / (N3EV_P1 - N3EV_P0) : b + (d - b) * (p - N3EV_P1) / (N3EV_P2 - N3EV_P1);
}
static inline int N3EvRage(const N3RushCfg* c, int hp) { return N3EvWild(c) && hp >= 0 && hp < c->enrageHpPct ? N3RushClampI(c->enrageAddPct - 25, 0, 25) : 0; }   // 0 .. 25
// 27 December ("too easy like no song to it", "a dummy nearly rather than a dance to a song"): what makes him press grows with the difficulty: Veteran plays as before, Nightmare all of it, Demon
// about half. In the two fights of 02:40 he played the long recovery out after nearly every string (1 to 3 s each, 22 blows' worth of attacks in 58 s), one event lasted 8 to 14 s, and a string
// could never be left. Now: a set opening after his last blow instead of the whole recovery, short events that begin fast, pauses between the moves of a string as well, cancels inside it.
// Later that night ("I'm like toying with him", "gotta be obvious rhythms to it and difficult to adapt to", "might be too random or no"): from Demon on there are three grooves, each tied to its speed, and
// an opening comes every 3.8 / 3.2 / 2.8 s, on Demon 5.0 / 4.0 / 3.6 (N3EvKnobs), the first soon after the groove begins. By time, not by his blows: in the first real fight (03:41) blows missed, were broken
// off or did not exist in a move, and the count drifted. When one is due it begins in his wind-up as soon as there is room, or in his recovery. A gap is no pause there any more ("gotta look like slow motion to normal motion", "winding up a attack or mid multi attack during
// winding up of one of them, not like right before hitbox", "end of attack chance is cool too"): N3EvDip. A groove holds for two bars at least, three on Demon; they build up, then drop. He breaks an attack off only as the
// sign of the next groove. Harder through the fight by quicker changes only: the openings never shrink ("we struggling to take advantage of openings already"). What he does stays his own choice.
// The opening after the last blow of an attack he does not go on from by himself, ms; 0 = his whole recovery. Never longer than his own recovery.
// Every number of it is here, by difficulty; a run that brings its own values sets them here and nowhere else.
typedef struct N3EvTune {
    int gapChance, linkChance;    // % for a pause after a blow with another one behind it; between two moves of a string
    int gapAfter, dueLo, dueHi;   // ms of attacking before the chance counts at all; after so many the next place has one for certain
    int often;                    // the player's own word on how often, %: the clock of the pauses runs so much faster, 0 = none at all
    int gapLen;                   // length of a pause, % of its usual one
    int part, late, section;      // length of a speed event, % of kN3EvPart, 0 = Veteran's lengths and order; ms a string may run past its end; the player's own word on the length, %
    int openLo, openHi;           // the opening after his last blow, ms, 0 = his whole recovery; three quarters of it at the highest speed
    int press, pace;              // Demon 50, Nightmare 100: he may leave his recovery in the slower event too, no waits of his own between two attacks; the player's own word on that, %
    int twice, inside;            // % for a second cancel right after the first; % of the attacks he may leave that he may leave inside his string too
} N3EvTune;
static inline N3EvTune N3EvTuneOf(const N3RushCfg* c) {
    N3EvTune t; memset(&t, 0, sizeof t); t.gapChance = 60; t.gapAfter = 1000; t.dueLo = 1200; t.dueHi = 3200; t.late = 2500;
    if (N3EvWild(c) && c->chancePct > N3EV_P0) {
    t.gapChance = N3EvBy(c, 60, 70, 85); t.linkChance = N3EvBy(c, 0, 40, 75); t.gapAfter = N3EvBy(c, 1000, 800, 500); t.dueLo = N3EvBy(c, 1200, 900, 600); t.dueHi = N3EvBy(c, 3200, 2300, 1400);
    t.part = 100; t.late = N3EvBy(c, 2500, 1500, 500); t.openLo = N3EvBy(c, 1600, 850, 450); t.openHi = N3EvBy(c, 2200, 1300, 800);  t.inside = N3EvBy(c, 0, 50, 100); t.press = N3EvBy(c, 0, 50, 100); }
    // the player's own values (combat_abi.h gapOften .. cancelInside), 0 = not set
    t.often = N3RushFeel(c->gapOften, 100); t.gapLen = N3RushFeel(c->gapLen, 100); t.section = N3RushFeel(c->sectionLen, 100); t.pace = N3RushFeel(c->attackPace, 100); if (t.pace < 1) t.pace = 1;
    t.gapChance = N3RushClampI(t.gapChance * t.often / 100, 0, 100); t.linkChance = N3RushClampI(t.linkChance * t.often / 100, 0, 100);
    t.openLo = t.openLo * 100 / t.pace; t.openHi = t.openHi * 100 / t.pace; t.twice = N3RushFeel(c->cancelTwice, t.twice); t.inside = N3RushFeel(c->cancelInside, t.inside); return t;
}
// All numbers of the grooves, [0] Demon, [1] Nightmare, by groove: flow (normal speed), slow (Nightmare only), fast, super (a lot faster). Nioh3Combat_tune.txt next to the DLL may lay its own over them (combat_tune.h).
// The player's hits of 27 December: 530 ms until the first one, 300 to 620 to the next; so two fit in the shortest opening. 1680 / 1080: he set the first lengths to 120 % himself. A groove holds 7 to 10 s on Nightmare
// ("not hard to adapt to enough for nightmare", "would like more gaps"), towards the fight's end shorter.
typedef struct N3EvKnobs {
    int speed[2][4], period[2][4], length[2][4], low[2][4], multi[2][4], back[2][4], up[2][4];   // % of his normal speed, 0 = what the difficulty says; ms from one opening's start to the next one's; ms of slow motion, down and up again included; his speed at the lowest point, % of what he has then; an attack of several blows: its speed, his own clock counted in, and the one he comes back to after slow motion in it, % of his normal speed, 0 = the groove's; the way up there, % of its usual time, as far as there is room
    int first[2], holdMin[2], holdMax[2], shrink[2], bars[2], wait[2], blows[2], cancel[2], place[2], jump[2], variety[2], combo[2], press[2], feint[2];   // ms to a groove's first opening; its time from .. to; % less of it at the fight's end; openings in it at least, waited for so long at the most; blows between two openings unless it is late; % of the switches he shows with a cancel; 0 = the player's setting says where, 1 = after a last blow only, 2 = after any; % of the changes that are no usual step of the order; how much of it varies, 0 = nothing (N3EvVary); 1 = a combo of three blows or more may have more than one opening; rush_press.h: how much he presses, 0 = as his own mind has it; % of his red attacks that are feints
    int lead, reward, step, stepWait, late, early, less, way, fitLo, fitHi, tailEvery, tailFrames, clock, clockMost, apart, strApart, comboLeast;   // ms at full speed between slow motion and the next hit frame; % damage and Ki of the hits in an opening; % speed of a move without a blow; so long after an opening he takes none, ms; on time up to; may begin early by; % of its length a late one may have; an opening and the rest of its wind-up at the most, ms; % his speed may give way for the beat; at least every so many-th opening may lie after a last blow, 0 = any; so many frames after it in slow motion at the most, then his recovery at normal speed is the rest of the opening, 0 = all of it slow; attacks of several blows with a speed of their own (multi): the own clock that counts as normal, %, and how much of it counts at the most (the short pieces of a string run at up to 190 % by themselves, that is how they are made); two blows never closer than this, ms, where the move has them further apart; the same for the pieces of a string; the shortest of the extra openings of a combo, ms
} N3EvKnobs;
#define N3EV_KNOBS {{{0}, {114, 0, 148, 0}}, {{5000, 5000, 4000, 3600}, {3800, 3800, 3200, 2800}}, {{1680, 1680, 1080, 1200}, {1680, 1680, 1080, 1200}}, {{48, 48, 48, 48}, {48, 48, 48, 48}}, {{0, 0, 0, 130}, {0, 0, 0, 145}}, {{0, 0, 0, 125}, {0, 0, 0, 140}}, {{100, 100, 100, 130}, {100, 100, 100, 130}}, \
    {2200, 2200}, {10000, 4500}, {14000, 7000}, {35, 18}, {3, 2}, {6000, 1200}, {2, 2}, {100, 100}, {0, 0}, {30, 40}, {50, 100}, {0, 1}, {40, 100}, {15, 35}, 260, 150, 178, 4500, 700, 1600, 60, 2300, 82, 110, 0, 0, 100, 120, 250, 420, 700}
static const N3EvKnobs kN3EvKnobs = N3EV_KNOBS; static N3EvKnobs g_n3evK = N3EV_KNOBS;
typedef struct N3EvKey { const char* name; int per, at, lo, hi; } N3EvKey;   // per: 2 = difficulty.groove.name, 1 = difficulty.name, 0 = name
#define N3EV_AT(f) (int)(offsetof(N3EvKnobs, f) / sizeof(int))
static const N3EvKey kN3EvKeys[] = {{"speed", 2, N3EV_AT(speed), 40, 190}, {"period", 2, N3EV_AT(period), 1500, 10000}, {"length", 2, N3EV_AT(length), 300, 3000}, {"low", 2, N3EV_AT(low), 10, 80},
    {"multi", 2, N3EV_AT(multi), 0, 190}, {"multi_back", 2, N3EV_AT(back), 0, 190}, {"multi_up", 2, N3EV_AT(up), 100, 300},
    {"first", 1, N3EV_AT(first), 500, 8000}, {"hold_min", 1, N3EV_AT(holdMin), 3000, 60000}, {"hold_max", 1, N3EV_AT(holdMax), 3000, 60000}, {"shrink", 1, N3EV_AT(shrink), 0, 60}, {"bars", 1, N3EV_AT(bars), 1, 8}, {"bars_wait", 1, N3EV_AT(wait), 0, 15000}, {"blows", 1, N3EV_AT(blows), 0, 6}, {"cancel", 1, N3EV_AT(cancel), 0, 100}, {"cancel_place", 1, N3EV_AT(place), 0, 2}, {"jump", 1, N3EV_AT(jump), 0, 100}, {"variety", 1, N3EV_AT(variety), 0, 200}, {"combo_gaps", 1, N3EV_AT(combo), 0, 1}, {"press", 1, N3EV_AT(press), 0, 100}, {"red_feint", 1, N3EV_AT(feint), 0, 100},
    {"lead", 0, N3EV_AT(lead), 200, 600}, {"reward", 0, N3EV_AT(reward), 100, 300}, {"step_speed", 0, N3EV_AT(step), 100, 178}, {"step_wait", 0, N3EV_AT(stepWait), 0, 5000}, {"late", 0, N3EV_AT(late), 0, 3000}, {"early", 0, N3EV_AT(early), 0, 2000}, {"shorter", 0, N3EV_AT(less), 50, 100}, {"way", 0, N3EV_AT(way), 1000, 6000}, {"beat_slower", 0, N3EV_AT(fitLo), 70, 100}, {"beat_faster", 0, N3EV_AT(fitHi), 100, 130}, {"tail_every", 0, N3EV_AT(tailEvery), 0, 9}, {"tail_frames", 0, N3EV_AT(tailFrames), 0, 200}, {"multi_clock", 0, N3EV_AT(clock), 80, 130}, {"multi_clock_most", 0, N3EV_AT(clockMost), 100, 200}, {"multi_apart", 0, N3EV_AT(apart), 0, 600}, {"string_apart", 0, N3EV_AT(strApart), 0, 1000}, {"combo_shortest", 0, N3EV_AT(comboLeast), 300, 900}};
// One line of the file: 1 = set, 2 = set to the nearest one allowed, 0 = no such key, -1 = not a whole number. *slot = which number it was.
static inline int N3EvKnobSet(N3EvKnobs* k, const char* key, const char* value, int* slot) {
    static const char* const tier[2] = {"demon", "nightmare"}, * const groove[4] = {"flow", "slow", "fast", "super"}; int t = -1, g = -1; const char* p = key;
    for (int i = 0; i < 2; ++i) { const size_t n = strlen(tier[i]); if (!strncmp(p, tier[i], n) && p[n] == '.') { t = i; p += n + 1; break; } }
    if (t >= 0) for (int i = 0; i < 4; ++i) { const size_t n = strlen(groove[i]); if (!strncmp(p, groove[i], n) && p[n] == '.') { g = i; p += n + 1; break; } }
    const N3EvKey* q = 0; for (int i = 0; i < (int)(sizeof kN3EvKeys / sizeof *kN3EvKeys) && !q; ++i) if (!strcmp(p, kN3EvKeys[i].name) && kN3EvKeys[i].per == (t >= 0) + (g >= 0)) q = &kN3EvKeys[i];
    if (!q) return 0; char* end = 0; const long v = strtol(value, &end, 10); while (end && (*end == ' ' || *end == '\t')) ++end; if (!end || end == value || *end) return -1;
    const int own = q->at == N3EV_AT(speed) && !v, x = own ? 0 : v < q->lo ? q->lo : v > q->hi ? q->hi : (int)v; *slot = q->at + (q->per == 2 ? t * 4 + g : q->per == 1 ? t : 0); ((int*)k)[*slot] = x; return x == v ? 1 : 2; }
// What does not fit together: the longest time of a groove is never under its shortest, an opening never longer than three quarters of its bar.
static inline void N3EvKnobsFit(N3EvKnobs* k) { for (int t = 0; t < 2; ++t) { if (k->holdMax[t] < k->holdMin[t]) k->holdMax[t] = k->holdMin[t]; for (int g = 0; g < 4; ++g) if (k->length[t][g] > k->period[t][g] * 3 / 4) k->length[t][g] = k->period[t][g] * 3 / 4; } }
static const int kN3EvBeat[4] = {480, 480, 320, 280};  // the groove's beat, ms: his blows land on it as far as g_n3evK.fitLo .. HI, % of the section's speed, lets them, held for a whole wind-up
#define N3EV_EXTRA 820           /* the second and third opening of a combo, ms; not under g_n3evK.comboLeast */
#define N3EV_TAIL_MIN 300        /* a shorter slow part is none, ms */
#define N3EV_DIP_DOWN 0.22      /* the way down, part of the whole; the rest is the way up */
static inline int N3EvOpenMs(const N3RushCfg* c, int kind, uint32_t rnd) {
    const N3EvTune t = N3EvTuneOf(c); if (c->recoveryPct >= 100 || t.openHi <= 0) return 0; const int ms = t.openLo + (int)(rnd % (uint32_t)(t.openHi - t.openLo + 1)); return kind == N3EV_VERY ? ms * 3 / 4 : ms; }
static inline int N3EvInside(const N3RushCfg* c) { return N3EvTuneOf(c).inside; }
static inline int N3EvEach(const N3RushCfg* c) { const N3EvTune t = N3EvTuneOf(c); return t.press || t.inside; }   // every move of a string counts as an attack for the cancels
static inline int N3EvLock(const N3RushCfg* c) { return N3EvWild(c) || c->cancelTwice || c->cancelInside; }        // the lock of N3Cancels; else the older one (ea_gate_calc.h)
#define N3EV_CUT 14             /* frames after a blow in which he may leave: later the next wind-up runs */
// The blow after which he may leave this attack: 1 .. nw, by chance, at least one frame ahead of his clock and with N3EV_CUT_ROOM to the next one; 0 = none.
#define N3EV_CUT_ROOM 6
static inline int N3EvCut(const N3BeatAct* a, double clock, uint32_t rnd) {
    int n = 0, at[8]; for (int k = 0; k < a->nw && n < 8; ++k) if (a->we[k] > clock + 1 && (k + 1 == a->nw || a->ws[k + 1] - a->we[k] >= N3EV_CUT_ROOM)) at[n++] = k + 1; return n ? at[rnd % (uint32_t)n] : 0; }
static inline int N3EvCutTo(const N3BeatAct* a, int k) { const int to = a->we[k - 1] + N3EV_CUT; return k < a->nw && to > a->ws[k] - 3 ? a->ws[k] - 3 : to; }
static inline int N3EvTwice(const N3RushCfg* c) { return N3EvTuneOf(c).twice; }   // two cancels in a row, in %: never / 10 / 20
#define N3EV_HEAVY 65           /* a heavy attack: its first blow this late or later */
typedef struct N3RushEvent {
    int inited, kind, was, song, at, pct; const char* plan; uint64_t since, until, last; // the event; its place in the song
    uint64_t gapTill; int blows, first, rested, gapMs;                      // the running attack or string: its blows, the first blow's frame, its last blow is over
    uint32_t lastId; int sameN;                                             // the attack begun last, how often in a row
    int began, wasMs, wasPct, wasAtt, wasGaps, wasBusy, attacks, gaps; double busy;                          // this tick: an event began; the one before in numbers
    double acc; int next, armed, after, linkOk;                             // ms of attacking since the last pause, the next one is due at; it comes after this attack's last blow; just over; his string may go on now
    uint64_t restAt, openAt; int gapSum, openSum, openN, wasGapMs, wasOpen, gapAll, cls, clsN, broke, wild; uint64_t floorAt;   // the pause's class and how often in a row; a big reaction runs until he is up; his next blow lands no earlier.   since when he can no longer hit; the pauses and the time from the last blow to his next attack, summed up
    int mid, midWas, midLast, seen, struck, mids, midMs, midBlow; uint64_t midFrom, midTill; double midClock, midMoved, midNext;   // the pause inside an attack: runs; the blows of this attack that are over, his blows since the last pause
    int midIn, midOut, midUp; double midX, midRate, midWant, clkWas, clkFr, clkMs, tail, lastEnd;   // ms down and up, on the way up and how far; his clock: its rate, the frames this pause should take; in this attack so far
    int hard, sign, low, blows2, len, kept, off, tails, wasLen, wasKept, wasOff, wasTails, sect; uint64_t due, dipTo; double openMs;   // the groove: 1 = Nightmare; its end is shown with a cancel; the lowest speed of its openings, %; blows since the last opening; its length, ms; openings on time, later, and how many of all in his recovery; when the next one is due; when the last one was over, 0 = a blow came since; the opening after his last blow, ms
    int extra, wasExtra, leap, form, formNow, cutLate, jit, lenPct, inCombo, openCombo;   // the last jump of the order; the groove's pattern and this bar's (N3EvForm); its cancel comes after a last blow only; this bar begins so many ms off the clock, with so much of its length, %; blows and openings of the running combo
    int strung, hurt, nwWas; uint64_t blowAt;   // this string had a blow before this piece; a reaction since the attack began; the last attack had a blow; when his last blow came
    int winds, still, multi; double top, dipDown, dipTop;   // openings in a wind-up since the last one after a last blow; the slow part is over, the opening is not; an attack of several blows with a speed of its own; his speed in this attack, 1 = the groove's; the running curve: its way down, up to, 1 = the speed before it
    int dip, dipLen, tailOn, dipBlow; double dipX;   // the slow motion: its length, this attack has one at its end (2 = it began); the blow it leads to; how far
    uint64_t opened; int fell; double fit; uint64_t beat0, beatAt;   // when the last opening began; his speed for the beat, 1 = the section's own; the groove's first blow; when the next one lands
    uint32_t rateId[32]; float rateOf[32]; int rateAt; uint32_t idNow;     // how fast his clock ran in the attacks so far
    int cans, wasCans, cansN, moves, movesN, wasMoves, narrow, leaps, between; double free, wasFree, heldMs, wasHeld, heldAll;   // for the log: attacks with a blow, every move of a string counted; the time he was free to act, the time in reactions; places left out
    double all, ms[N3EV_N]; int n[N3EV_N], att[N3EV_N], gapN;               // the fight
} N3RushEvent;
static inline const char* N3EvName(int k) { static const char* const n[N3EV_N] = {"normal", "slower", "faster", "a lot faster"}; return n[k & 3]; }
// t13: 100, 88, 128, 158 (slower was 80 until t11: "how slow reduced a bit") (72 / 137 / 180 were too far apart: "the highest and lows in speed are too high a bit", 25 December). The tiers above it: 90 / 132 / 163 and 92 / 136 / 168, never more. Below it they lie closer to his normal speed; a mode without one of them plays normal speed there.
static inline int N3EvHard(const N3RushCfg* c) { return N3EvWild(c) && N3EvBy(c, 0, 50, 100) >= 100; }   // Nightmare
static inline int N3EvSet(const N3RushCfg* c, int k) {   // the difficulty's own
    // the grooves need clear steps: 80 / 100 / 145 / 185 on Nightmare (it was 92 / 100 / 136 / 168), 100 / 133 / 165 on Demon
    const int w = N3EvWild(c), p = w ? N3EvBy(c, 0, 50, 100) : 0, fast = w ? N3EvBy(c, 800, 845, 1000) : 800, od = w ? N3EvBy(c, 970, 1010, 1200) : 970;
    { const int own = p ? g_n3evK.speed[p >= 100][k & 3] : 0; if (own) return own; }
    return k == N3EV_SLOW ? N3RushClampI(100 - (100 - c->slowPct) * (40 + p * 3 / 5) / 100, 40, 100) : k == N3EV_FAST ? 100 + (c->fastPct - 100) * fast / 1000 : k == N3EV_VERY ? N3RushClampI(100 + (c->odPct - 100) * od / 1000, 100, 190) : 100;
}
// On top of it what the run adds (basePct: 100, the cards, a little for each later boss), in % of the event's speed. Up to a limit for each event, so that they stay apart and the highest
// speed is never more than 10 points over the 168 % of the hardest difficulty. A difficulty that is above a limit by itself (Custom) keeps its own speed.
static inline int N3EvPct(const N3RushCfg* c, int k) {
    static const int most[N3EV_N] = {125, 110, 155, 178}; const int own = N3EvSet(c, k), v = N3RushClampSpeed((own * c->basePct + 50) / 100), top = own > most[k & 3] ? own : most[k & 3]; return v < top ? v : top;
}
static inline int N3EvHas(const N3RushCfg* c, int k) { return k == N3EV_SLOW ? c->slowW > 0 : k == N3EV_FAST ? c->fastW > 0 : k == N3EV_VERY ? c->odW > 0 : 1; }
// How far the fight is, 0 .. 100: by his health or, with endless health, by three minutes of time.
static inline int N3EvLater(const N3RushEvent* e, int hp) { const int h = hp >= 0 && hp < 100 ? 100 - hp : 0, t = e->all < 180000 ? (int)(e->all / 1800) : 100; return h > t ? h : t; }
// A groove is over: its time and its bars are done (its bars are waited for so long at the most).
static inline int N3EvOver(const N3RushEvent* e, uint64_t now) { return now >= e->until && (!e->len || e->kept + e->off >= g_n3evK.bars[e->hard] || now - e->until > (uint64_t)g_n3evK.wait[e->hard]); }
// The pattern of a groove, for the openings in his combos: 0 = in the first wind-up with room, and in each later one of the combo that has it; 1 = not before the combo's first blow if a later one has room; 2 = as 0, but two blows between two of
// them. Each groove has its own; now and then (other = %) it begins with another one.
static inline int N3EvForm(N3RushBeat* b, int kind, int other) { static const int own[N3EV_N] = {0, 1, 2, 0}; const int f = own[kind & 3]; return N3BeatRoll(b, 0, 99) < other ? (f + N3BeatRoll(b, 1, 2)) % 3 : f; }
// The next bar: mostly the groove's pattern, its opening a little off the clock and a little longer or shorter ("we do like slight randomness, orders, patterns", 27 December).
static inline void N3EvVary(N3RushBeat* b, N3RushEvent* e, int nm) {
    const int v = g_n3evK.variety[nm]; e->formNow = N3BeatRoll(b, 0, 99) < 20 * v / 100 ? (e->form + N3BeatRoll(b, 1, 2)) % 3 : e->form; e->jit = 0; e->lenPct = 100; if (!v) return;
    e->jit = N3BeatRoll(b, -300, 300) * v / 100; e->lenPct = 100 + N3BeatRoll(b, -10, 10) * v / 100; }
// n = normal, s = slower, f = faster, v = a lot faster. Slower never stands next to normal: too small a step to feel.
static inline void N3EvNext(const N3RushCfg* c, N3RushBeat* b, N3RushEvent* e, int hp, uint64_t now) {
    static const char* const f[5] = {"nfvs", "fvs", "fnvs", "fnfvs", "vfs"}; const int hard = N3EvWild(c) ? N3EvBy(c, 0, 50, 100) : 0, was = e->kind, rage = N3EvRage(c, hp), slowW = N3EvBy(c, 100, 80, 45) - rage, veryW = N3EvBy(c, 100, 150, 230) + rage * 6;
    if (hard) {                                                             // the grooves: normal, faster, a lot faster, then the drop; now and then a step is left out or done again
        static const int step[N3EV_N] = {N3EV_FAST, N3EV_FAST, N3EV_VERY, N3EV_NORMAL}, leap[N3EV_N][N3EV_N] = {{0, 0, 0, 1}, {0, 0, 0, 1}, {1, 0, 0, 0}, {0, 3, 2, 0}};
        const int nm = N3EvHard(c), jump = N3RushClampI(g_n3evK.jump[nm] * g_n3evK.variety[nm] / 100, 0, 90); int w[N3EV_N], sum = 0, all = 0;   // the usual step, or a jump, but not the one he did last
        for (int k = 0; k < N3EV_N; ++k) all += leap[was][k] * (N3EvHas(c, k) && !(k == N3EV_SLOW && !nm) && e->leap != was * 4 + k + 1);
        for (int k = 0; k < N3EV_N; ++k) { w[k] = !e->inited ? k == N3EV_NORMAL ? 65 : k == N3EV_FAST ? 35 : 0 : k == step[was] ? all ? 100 - jump : 100 : all && !(k == N3EV_SLOW && !nm) && e->leap != was * 4 + k + 1 ? leap[was][k] * jump / all : 0; if (!N3EvHas(c, k)) w[k] = 0; sum += w[k]; }
        int r = sum ? N3BeatRoll(b, 1, sum) : 0, k = 0; while (sum && k < N3EV_N - 1 && r > w[k]) r -= w[k++]; if (!sum) k = was == N3EV_NORMAL && N3EvHas(c, N3EV_FAST) ? N3EV_FAST : N3EV_NORMAL;
        if (e->inited && k != step[was]) e->leap = was * 4 + k + 1; e->form = N3EvForm(b, k, 40 * g_n3evK.variety[nm] / 100); e->cutLate = N3BeatRoll(b, 0, 99) < 20 * g_n3evK.variety[nm] / 100; N3EvVary(b, e, nm);
        e->was = was; e->kind = k; e->pct = N3EvPct(c, k); e->since = now; ++e->n[k]; e->wild = 1; ++e->sect; e->len = g_n3evK.length[nm][k]; e->low = g_n3evK.low[nm][k]; e->sign = N3BeatRoll(b, 0, 99) < g_n3evK.cancel[nm]; e->beat0 = 0; { const uint64_t next = e->opened ? e->opened + (uint64_t)g_n3evK.period[nm][k] : 0; e->hard = nm; e->due = next > now + 1200 && next < now + (uint64_t)g_n3evK.first[nm] + 300 ? next : now + (uint64_t)(e->opened && next < now ? g_n3evK.first[nm] * 6 / 10 : g_n3evK.first[nm]); e->jit = 0; }
        e->until = now + (uint64_t)(N3BeatRoll(b, g_n3evK.holdMin[nm], g_n3evK.holdMax[nm]) * (100 - N3EvLater(e, hp) * g_n3evK.shrink[nm] / 100) / 100) * (uint64_t)N3EvTuneOf(c).section / 100; return; }
    for (int t = 0; t < 12; ++t) {
        if (N3EvWild(c) && e->plan && (e->wild || !e->plan[e->at])) {       // after the first round the order is chance: slower, faster, a lot faster equally often, now and then normal between two fast ones
            int k = N3BeatRoll(b, N3EV_SLOW, N3EV_VERY - 1); if (was == N3EV_NORMAL) k = e->song == N3EV_FAST ? N3EV_VERY : N3EV_FAST; else if (k >= was) ++k;
            if (was != N3EV_NORMAL && (slowW != 100 || veryW != 100)) { const int x = was == N3EV_SLOW ? N3EV_FAST : N3EV_SLOW, y = was == N3EV_VERY ? N3EV_FAST : N3EV_VERY, wx = x == N3EV_SLOW ? slowW : 100, wy = y == N3EV_VERY ? veryW : 100; k = N3BeatRoll(b, 1, wx + wy) <= wx ? x : y; }   // harder: by weight
            if (was != N3EV_NORMAL && was != N3EV_SLOW && k != N3EV_SLOW && N3BeatRoll(b, 0, 99) < 45 - rage * 7 / 5) { e->song = was; k = N3EV_NORMAL; }
            e->wild = 1; e->kind = N3EvHas(c, k) ? k : N3EV_NORMAL; if (e->kind != was) break; else continue;
        }
        if (!e->plan || !e->plan[e->at]) {
            int q = 0; if (e->plan) { q = hp >= 0 && hp <= 30 ? (N3BeatRoll(b, 0, 1) ? 1 : 4) : N3BeatRoll(b, 1, 4); if (q == e->song) q = q % 4 + 1; }
            e->song = q; e->plan = q || !N3EvWild(c) ? f[q] : "nfsv"; e->at = 0;   // the first round, the same in every tier from the t13 feel on: calm, the highest speed last ("open calmer", 25 December: on Nightmare the player was dead before the first slower event)
        }
        const char l = e->plan[e->at++]; e->kind = l == 's' ? N3EV_SLOW : l == 'f' ? N3EV_FAST : l == 'v' ? N3EV_VERY : N3EV_NORMAL;
        if (!N3EvHas(c, e->kind)) e->kind = N3EV_NORMAL;
        if (e->kind != was || !e->inited) break;
    }
    e->was = was; e->pct = N3EvPct(c, e->kind); e->since = now; ++e->n[e->kind];
    e->until = now + (uint64_t)(e->kind == N3EV_NORMAL ? N3BeatRoll(b, 3000 - rage * 40, 5000 - rage * 60) : e->kind == N3EV_SLOW && hp >= 0 && hp <= 30 ? N3BeatRoll(b, 7000, 9000) : N3EvWild(c) ? N3BeatRoll(b, 6000, 13000) : N3BeatRoll(b, 8000, 12000));
    e->until = now + (e->until - now) * (uint64_t)N3EvTuneOf(c).section / 100;
}
#define N3EV_GAP_ANYWHERE 1     /* 1 = after any blow, by time; 0 = after strings of two blows and more and after heavy attacks (N3EvGap) */
// The pause in the middle (25 December: "I don't want gap at end stuff I want chance of gap in middle of stuff"): between two blows of one attack, right after the first one's hit frames, he
// goes down to almost nothing and comes back to the same speed as before. The clock's pause comes after the next blow that has another one behind it; on top of it every such blow has a chance of
// its own, so a quick attack of many blows has one too. 27 December ("gaps are like too big n way gap closes is like lock on not like slow motion reverse it's like flick"): shorter, and the way back
// up is slow motion run backwards, a long smooth climb that is part of the pause. It ends before the next blow's hit frames; where the frames between the two blows are too few even for the shortest
// climb there is no pause. 0 = the rule before: only after an attack's last blow.
#define N3EV_GAP_MIDDLE 1
#define N3EV_GAP_END 0          /* 1 = an attack without room in the middle has a pause after its last blow. Off since 27 December: his own recovery is the opening there */
#define N3EV_MID_ROOM 10        /* frames to the next blow at least */
#define N3EV_MID_LATE 6         /* so many frames after the hit frames the place is gone: never in the next wind-up */
#define N3EV_MID_PCT 3          /* his speed at the lowest point */
#define N3EV_MID_IN 120         /* ms down to it, and the shortest where there is little room */
#define N3EV_MID_IN_MIN 90
#define N3EV_MID_OUT 450        /* ms back up to his speed, and the shortest */
#define N3EV_MID_OUT_MIN 250
#define N3EV_MID_STEP 34        /* a tick counts for so many ms at the most: a hitch of the game is no jump of his speed */
#define N3EV_NEXT 16            /* frames to a move's first blow at least for a pause between two moves of his string: at the start of the second one, right after the blow before */
#define N3EV_FLOOR 650          /* from the pause's start to his next blow at the least (1000 until 27 December) */
#define N3EV_GAP_MIN 450        /* the rule before that, N3EV_GAP_ANYWHERE 0 */
#define N3EV_GAP_MAX 900
// How long the next pause is, down and up again included: about 60 % short, 30 % middle, 10 % long, never the same three times in a row; at the highest speed no long one.
static inline int N3EvPause(N3RushBeat* b, N3RushEvent* e) {
    static const int lo[3] = {350, 500, 700}, hi[3] = {500, 700, 850}; const int fast = e->kind == N3EV_VERY;
    const int r = N3BeatRoll(b, 0, 99); int k = r < 70 ? 0 : r < 92 || fast ? 1 : 2; if (e->clsN >= 2 && k == e->cls) k = k ? 0 : fast || N3BeatRoll(b, 0, 99) < 78 ? 1 : 2;
    e->clsN = k == e->cls && e->clsN ? e->clsN + 1 : 1; e->cls = k; return N3BeatRoll(b, lo[k], hi[k]);
}
// Would a blow that lands `hit` frames after its start (0 = not known) come before the floor? left = ms until the floor; counted at the highest speed, so never too soon.
static inline double N3EvTopRate(const N3RushCfg* c) { const int v = N3EvPct(c, N3EV_VERY); return (v > 160 ? v : 160) * 0.0006; }   // frames in a ms
static inline int N3EvTooSoon(double left, int hit, double topRate) { return left > hit / topRate && left < 2000; }
static inline int N3EvBanned(const N3RushEvent* e, uint32_t id) { return id && e->sameN >= 2 && id == e->lastId; }
// The pause before his next attack after this one, 0 = none.
static inline int N3EvGap(int kind, int blows, int first) {
    const int heavy = first >= N3EV_HEAVY;
    if (kind == N3EV_VERY) return blows >= 5 ? 560 : heavy || blows >= 3 ? 490 : 0;
    return blows >= 5 ? 850 : blows >= 4 || (heavy && blows >= 3) ? 750 : heavy ? 680 : blows >= 3 ? 620 : blows >= 2 ? 500 : 0;
}
// The first blow of the running attack with room for a pause behind it, 0 = it has none: blow 1, 2 ..
static inline int N3EvMidPlace(const N3BeatAct* a) { if (a->noMid || a->nw < 2) return 0; for (int k = 0; k + 1 < a->nw; ++k) if (a->ws[k + 1] - a->we[k] >= N3EV_MID_ROOM + 1) return k + 1; return 0; }
// The curve of the pause: x = 0 .. 1 on the way, 0 = almost nothing, 1 = his speed; soft at both ends. N3EvMidWay = the frames he goes from x to 1 when the whole way takes ms.
static inline double N3EvSoft(double x) { return x <= 0 ? 0 : x >= 1 ? 1 : x * x * (3 - 2 * x); }
static inline double N3EvMidWay(const N3RushEvent* e, double x, double ms) { return ms * 0.0006 * e->midRate * (N3EV_MID_PCT * (1 - x) + (e->pct - N3EV_MID_PCT) * (0.5 - x * x * x * (1 - x / 2))); }
// How fast his own clock runs against what his speed says, in the running attack so far: 0.65 to 1.3 in the logs of the 25th to the 27th, some moves up to 2.
static inline double N3EvRate(const N3RushEvent* e) { const double r = e->clkMs > 40 ? e->clkFr / (e->clkMs * 0.06) : 1.15; return r < 0.6 ? 0.6 : r > 2.2 ? 2.2 : r; }   // clkMs: ms at his full 100 %
// The pause begins here, room = frames to the next blow: sets its length and both ways; 0 = too little room for a smooth one.
static inline int N3EvMidPlan(N3RushEvent* e, double room, int ms, int len) {   // len = how long it shall be, % of its usual length; never so short that the way up is no way any more
    ms = ms * len / 100; if (ms < N3EV_MID_IN_MIN + N3EV_MID_OUT_MIN) ms = N3EV_MID_IN_MIN + N3EV_MID_OUT_MIN; const int least = N3EV_FLOOR * (len < 100 ? len : 100) / 100;
    const double creep = N3EV_MID_PCT * 0.0006, need = room - 2; e->midRate = N3EvRate(e);
    double in = N3EV_MID_IN, out = N3EV_MID_OUT; if (ms < in + out) { in = ms * 0.22 < N3EV_MID_IN_MIN ? N3EV_MID_IN_MIN : ms * 0.22; out = ms - in; }
    const double one = N3EvMidWay(e, 0, 1), left = need - ms * creep * e->midRate; if (left < (N3EV_MID_IN_MIN + N3EV_MID_OUT_MIN) * one) return 0;
    if ((in + out) * one > left) { out = left / one - in; if (out < N3EV_MID_OUT_MIN) { out = N3EV_MID_OUT_MIN; in = left / one - out; } }
    const double next = ms + (need - (in + out) * one) / (e->pct * 0.0006 * e->midRate); if (next < least) ms += (int)(least - next) + 1;
    e->midIn = (int)in; e->midOut = (int)out; e->midX = 0; e->midUp = 0; return ms;
}
// His speed in the pause, each tick: down, almost still, back up; 0 = he has his speed again. The way up runs on its own progress: it starts and climbs a little sooner if the next blow is nearer
// than thought, but never faster than N3EV_MID_OUT_MIN allows.
static inline int N3EvMidPct(N3RushEvent* e, double clock, int dt, uint64_t now) {
    const double span = e->pct - N3EV_MID_PCT, room = e->midNext - 1 - clock, x = (double)(now - e->midFrom) / e->midIn; if (dt > N3EV_MID_STEP) dt = N3EV_MID_STEP;
    if (!e->midUp && x < 1) return (int)(e->pct - span * N3EvSoft(x) + 0.5);
    if (!e->midUp && now + (uint64_t)e->midOut < e->midTill && room > 0.9 * N3EvMidWay(e, 0, N3EV_MID_OUT_MIN)) return N3EV_MID_PCT;
    e->midUp = 1; { const double all = N3EvMidWay(e, e->midX, 1); double ms = all > 0 ? room / all : N3EV_MID_OUT_MIN; ms = ms > e->midOut ? e->midOut : ms < N3EV_MID_OUT_MIN ? N3EV_MID_OUT_MIN : ms; e->midX += dt / ms; }
    return e->midX >= 1 ? 0 : (int)(N3EV_MID_PCT + span * N3EvSoft(e->midX) + 0.5);
}
static inline void N3EvMidEnd(N3RushEvent* e, const N3BeatAct* a, uint64_t now) { if (!e->mid) return; if (e->dip) e->dipTo = now; e->mid = e->dip = 0; e->midLast = (int)(now - e->midFrom); if (a && a->clock > e->midClock) e->midMoved = a->clock - e->midClock; }
static inline void N3EvMidBegin(N3RushEvent* e, const N3BeatAct* a, int blow, double next, int ms, uint64_t now) {   // blow 0 = at the start of a string's next move
    e->mid = 1; e->midBlow = blow; e->midFrom = now; e->midTill = now + (uint64_t)ms; e->midClock = a->clock; e->midWant = 0; e->midNext = next; ++e->mids; e->between += !blow; e->rested = 1; e->gapMs = ms; e->gapTill = e->midTill; e->armed = 0; e->acc = 0; e->next = 0; e->struck = 0;
    ++e->gaps; ++e->gapN; e->gapSum += ms; e->gapAll += ms; }
// The slow motion of a groove: one smooth curve, down to e->low % of his speed and up again, the way up three times as long and softer; never still, no flat bottom. x = 0 .. 1, 1 = his speed.
static inline double N3EvDipCurve(double low, double down, double top, double x) {
    if (x <= 0) return 1; if (x >= 1) return top; if (x < down) return 1 - (1 - low) * N3EvSoft(x / down);
    const double u = (x - down) / (1 - down); return low + (top - low) * N3EvSoft(u * (0.3 + 0.7 * u)); }
static inline double N3EvDipAt(double low, double x) { return N3EvDipCurve(low, N3EV_DIP_DOWN, 1, x); }
static inline double N3EvDipLeft(double low, double down, double top, double x) { double s = 0; const int n = 40; for (int i = 0; i < n; ++i) s += N3EvDipCurve(low, down, top, x + (1 - x) * (i + 0.5) / n); return s / n * (1 - x); }   // what is left of it from x on, as part of its length at full speed
static inline double N3EvDipRest(double low, double x) { return N3EvDipLeft(low, N3EV_DIP_DOWN, 1, x); }
static inline double N3EvDipRate(const N3RushEvent* e) { if (e->clkMs > 120) return N3EvRate(e); if (e->idNow) for (int i = 0; i < 32; ++i) if (e->rateId[i] == e->idNow) return e->rateOf[i]; return 1.15; }
static inline double N3EvNow(const N3RushEvent* e) { return e->top > 0 ? e->pct * e->top : e->pct; }   // his speed in this attack, %
static inline double N3EvDipFrames(const N3RushEvent* e, int ms, double rate) { return ms * N3EvNow(e) * 0.0006 * rate * N3EvDipRest(e->low / 100.0, 0); }
// After a last blow: how much of ms is slow, when he is `gone` frames past it already; what the whole opening takes, in frames.
static inline int N3EvTailSlow(const N3RushEvent* e, int ms, double gone) { if (!g_n3evK.tailFrames) return ms; const double one = N3EvDipFrames(e, 1000, N3EvDipRate(e)) / 1000; const int m = one > 0 ? (int)((g_n3evK.tailFrames - gone) / one) : 0; return m >= ms ? ms : m < N3EV_TAIL_MIN ? 0 : m; }
static inline double N3EvTailFrames(const N3RushEvent* e, int ms, double gone) { const int slow = N3EvTailSlow(e, ms, gone); return (slow ? N3EvDipFrames(e, slow, N3EvDipRate(e)) : 0) + (ms - slow) * N3EvNow(e) * 0.0006 * N3EvDipRate(e); }
static inline int N3EvTailMay(const N3RushEvent* e, double late, int period) { return !g_n3evK.tailEvery || e->winds + 1 >= g_n3evK.tailEvery || late > period; }   // far too late: before he has none at all
// Is there room for one of ms in a wind-up of so many frames, with g_n3evK.lead at full speed behind it?
static inline int N3EvDipFits(const N3RushEvent* e, double room, int ms) { const double r = N3EvDipRate(e); if (room / (N3EvNow(e) * 0.0006 * r) + (ms < e->len ? ms : e->len) * (1 - N3EvDipRest(e->low / 100.0, 0)) > g_n3evK.way) return 0; return room - 1 >= N3EvDipFrames(e, ms, r) + g_n3evK.lead * N3EvNow(e) * 0.0006 * r; }
// His hit frames as they are, for the grooves: the data has windows that are not his (4EA1's 97 lies behind its whole recovery, 4E95's says 72 and he hits at 43). The first blow as it was seen counts if it is clearly earlier.
static inline N3BeatAct N3EvWindows(const N3RushEvent* e, const N3BeatAct* a) {
    N3BeatAct w = *a; if (w.nw < 1 || w.hit <= 0) return w; const int seen = (int)(w.hit * N3EvDipRate(e)); if (seen >= w.ws[0] * 4 / 5 && !(w.rec > 0 && w.ws[0] > w.rec)) return w;
    if (w.nw == 1 && w.rec > 0 && w.ws[0] > w.rec) w.we[0] = (short)(seen + 12);
    w.ws[0] = (short)(seen < w.ws[0] ? seen : w.ws[0]); return w; }
// A move without a blow does not fit now: an opening is due, or one is over and no blow came since.
static inline int N3EvWantsBlow(const N3RushEvent* e, uint64_t now) { return e->inited && !e->mid && !e->broke && e->len && (now + 600 >= e->due || (e->dipTo && now < e->dipTo + (uint64_t)g_n3evK.stepWait)); }
// The player's own length may be longer than there is room for: the longest one that fits, never under `least`. tail = no blow behind it, so no way at full speed; gone = frames since the last blow.
static inline int N3EvDipFit(const N3RushEvent* e, double room, int ms, int least, int tail, double gone) { for (int m = ms; ; m = m - 100 > least ? m - 100 : least) { if (tail ? room > N3EvTailFrames(e, m, gone) + 6 : N3EvDipFits(e, room, m)) return m; if (m <= least) return 0; } }
static inline int N3EvDipPct(N3RushEvent* e, double clock, int dt) {
    if (dt > N3EV_MID_STEP) dt = N3EV_MID_STEP; double r = e->midRate, step = (double)dt / e->dipLen; const double moved = clock - e->midClock; if (e->midWant > 5 && moved > 0) { r = r * moved / e->midWant; r = r < 0.6 ? 0.6 : r > 2.2 ? 2.2 : r; }
    if (e->midNext > 0) { const double v = N3EvNow(e) * 0.0006 * r, spare = e->midNext - clock - (g_n3evK.lead - 20) * v, rest = N3EvDipLeft(e->low / 100.0, e->dipDown, e->dipTop, e->dipX) * e->dipLen * v; if (rest > spare) step *= spare * 1.8 > rest ? rest / spare : 1.8; }
    e->dipX += step; return e->dipX >= 1 ? 0 : (int)(N3EvNow(e) * N3EvDipCurve(e->low / 100.0, e->dipDown, e->dipTop, e->dipX) + 0.5); }
// The speed an attack of several blows shall have, % (own = the wanted one, 0 = the groove's): his own clock in it counted in, never over the groove's, and slow enough that two blows lie g_n3evK.apart ms apart if they do at normal speed.
static inline double N3EvGoal(const N3RushEvent* e, const N3BeatAct* a, int own) {
    if (!own) return e->pct; const double r = N3EvDipRate(e), m = r * 100 > g_n3evK.clockMost ? g_n3evK.clockMost / 100.0 : r, x = m * 100 / g_n3evK.clock; double p = x > 1 ? own / x : own;
    for (int k = 0; k + 1 < a->nw; ++k) { const double fr = a->ws[k + 1] - a->ws[k], most = g_n3evK.apart > 0 ? fr / (g_n3evK.apart * 0.0006 * r) : 1e9; if (fr > 0 && most >= 100 && most < p) p = most; }
    return p < e->pct ? p : e->pct; }
// Which attacks lead into another blow of the same string: counted over the session. For the player such pieces are one attack of several blows (4E5C, 4E60, 4E62: one blow each).
typedef struct N3EvLead { uint32_t id; int blow, none, empty; float most, wind; int next; } N3EvLead;   // went on with a blow, not at all, with a move without one; the speed at which its blow and the next one lie far enough apart, 0 = any; frames to the next blow; how many blows that piece had
static N3EvLead g_n3evLead[512];
static inline N3EvLead* N3EvLeadOf(uint32_t id, int add) { if (!id) return 0; for (uint32_t i = 0, k = id * 2654435761u >> 23; i < 512; ++i, k = (k + 1) & 511) { if (g_n3evLead[k].id == id) return &g_n3evLead[k]; if (!g_n3evLead[k].id) { if (!add) return 0; g_n3evLead[k].id = id; return &g_n3evLead[k]; } } return 0; }
static inline void N3EvLeadSaw(uint32_t id, int piece, int blow, int wind, int blows) { N3EvLead* const l = N3EvLeadOf(id, 1); if (l) { ++*(!piece ? &l->none : blow ? &l->blow : &l->empty); if (piece && blow) { l->wind = (float)wind; l->next = blows; } } }
static inline int N3EvLeads(uint32_t id, int link) { const N3EvLead* const l = N3EvLeadOf(id, 0); const int n = l ? l->blow + l->none + l->empty : 0; return n >= (link ? 1 : 2) ? l->blow * 2 >= n : link; }   // seen: at least every other time; else what his data says
// The attack that begins: its speed, 1 = the groove's. A piece of a string takes over the speed of the one before, only slower if the blows would lie too close.
static inline double N3EvTopOf(const N3RushEvent* e, uint32_t before, const N3BeatAct* a, int own, double was, uint64_t now) {
    double p = N3EvGoal(e, a, own); if (was > 0 && was < p) p = was; { const N3EvLead* const l = N3EvLeadOf(e->idNow, 0); if (l && l->most > 0 && l->most < p) p = l->most; }
    if (e->strung && e->blowAt && a->nw && g_n3evK.strApart > 0) { const double left = g_n3evK.strApart - (double)(now - e->blowAt); double most = left > 0 ? a->ws[0] / (left * 0.0006 * N3EvDipRate(e)) : 1e9; if (most < 100) most = 100; if (most < p) { p = most;
        N3EvLead* const l = was > 0 ? N3EvLeadOf(before, 1) : 0; double even = ((double)(now - e->blowAt) * was + a->ws[0] / (0.0006 * N3EvDipRate(e))) / g_n3evK.strApart; if (even < 100) even = 100; if (l && (!(l->most > 0) || even < l->most)) l->most = (float)even; } }   // next time the whole string has one speed
    return p / e->pct; }
static inline void N3EvDipBegin(N3RushEvent* e, const N3BeatAct* a, int blow, double next, int ms, double gone, uint64_t now) {
    e->opened = now; e->blows2 = 0; if (next > 0) ++e->openCombo; e->dip = 1; e->dipX = 0; e->dipBlow = blow; e->midRate = N3EvDipRate(e); int in = (int)(ms * N3EV_DIP_DOWN), slow = ms; const double low = e->low / 100.0, v = N3EvNow(e) * 0.0006 * e->midRate;
    e->still = 0; e->dipTop = 1; e->winds = next > 0 ? e->winds + 1 : a->nw ? 0 : e->winds;
    if (next > 0 && (a->nw > 1 || e->multi)) {                                                // an attack of several blows: how fast he goes on, and how gently he gets there
        const int nm = e->hard & 1, k = e->kind & 3, own = g_n3evK.back[nm][k]; const double to = N3EvGoal(e, a, own); if (own && to < N3EvNow(e)) e->dipTop = to / N3EvNow(e) > low ? to / N3EvNow(e) : low;
        const int most = (ms - in) * (g_n3evK.up[nm][k] - 100) / 100;
        for (int more = most; more > 0; more -= 50) { const int all = ms + more; if (next - a->clock - 1 >= N3EvDipLeft(low, (double)in / all, e->dipTop, 0) * all * v + g_n3evK.lead * v) { ms = slow = all; break; } } }
    else if (!(next > 0) && a->nw) { slow = N3EvTailSlow(e, ms, gone); if (slow < ms) in = (int)(slow * N3EV_DIP_DOWN); if (!slow) e->still = 1; }
    e->dipLen = slow; e->dipDown = in == (int)(slow * N3EV_DIP_DOWN) ? N3EV_DIP_DOWN : (double)in / slow; e->midIn = in; e->midOut = slow - in; N3EvMidBegin(e, a, blow, next, ms, now); }
// The beat: when shall the next blow land, after `ms` more at the section's speed? On the line of the beat that needs the least change; 0 = none within reach.
static inline uint64_t N3EvBeatAt(const N3RushEvent* e, double ms, uint64_t now) {
    if (!e->beat0 || ms < 60) return 0; const double t = kN3EvBeat[e->kind & 3], at = (double)(now - e->beat0) + ms; const double k = (double)(int64_t)(at / t); double best = 0, off = 1e9;
    for (int i = 0; i < 2; ++i) { const double d = (k + i) * t - (double)(now - e->beat0); if (d * g_n3evK.fitHi < ms * 100 || d * g_n3evK.fitLo > ms * 100) continue; const double x = d > ms ? d - ms : ms - d; if (x < off) { off = x; best = d; } }
    return best > 0 ? now + (uint64_t)best : 0; }
// New numbers for the running groove (the file changed): its speed, length and lowest speed, nothing starts again.
static inline void N3EvRetune(const N3RushCfg* c, N3RushEvent* e) { if (!e->inited || !e->len || e->mid) return; const int nm = N3EvHard(c); e->hard = nm; e->pct = N3EvPct(c, e->kind); e->len = g_n3evK.length[nm][e->kind & 3]; e->low = g_n3evK.low[nm][e->kind & 3]; }
// After which blow of the running attack may he leave it now (1 .. nw, 0 = none)? At a groove's end any, the sign of the next one; the player may ask for a second right after it. Not while slow motion runs, and never the last
// blow of an attack that has slow motion there.
static inline int N3EvGrooveCut(const N3RushCfg* c, const N3RushEvent* e, const N3BeatAct* a, int second, uint64_t now) {
    (void)c; if (e->mid || a->nw < 1) return 0; int k = 0; while (k < a->nw && a->clock > a->we[k] - 1) ++k; if (k >= a->nw || (k + 1 == a->nw && e->tailOn)) return 0;
    const double v = N3EvNow(e) * 0.0006 * N3EvDipRate(e), to = v > 0 && a->we[k] > a->clock ? (a->we[k] - a->clock) / v : 0;     // over by the time that blow is through
    if (!second && e->cutLate && k + 1 < a->nw) return 0;
    if (!(second || (e->sign && N3EvOver(e, now + (uint64_t)(to < 4000 ? to : 4000))))) return 0; return k + 1 == a->nw || a->ws[k + 1] - a->we[k] >= N3EV_CUT_ROOM ? k + 1 : 0; }
// The opening after the attack's last blow, ms at the section's speed: short; with slow motion there, as long as that takes, so he comes out of it into his next attack.
static inline int N3EvGrooveOpen(const N3RushCfg* c, const N3RushEvent* e) {
    const N3EvTune t = N3EvTuneOf(c); if (c->recoveryPct >= 100 || !t.press) return 0; if (e->tailOn) return (int)e->openMs; return (600 - t.press * 11 / 2) * 100 / t.pace; }
// Each tick, in the place of N3BeatStep. mv = the running attack as learned (0 = none); piece = the attack that begins now goes on with the string before. Returns his speed in %.
static inline int N3EvStep(const N3RushCfg* c, N3RushBeat* b, N3RushEvent* e, const N3BeatMove* mv, const N3BeatAct* a, int piece, int hp, uint64_t now) {
    e->began = 0; b->changed = b->newWave = b->openBegan = b->ranOn = b->keep = b->hole = 0; b->useTimed = 0; b->heldTill = 0; b->from = 0;
    if (!N3BeatOn(c)) { b->evOn = 0; b->lead = -1; b->cd = N3CD_FREE; b->kind = b->shown = N3R_NONE; b->press = 0; b->row = a->row; return b->pct = b->tempo = b->target = N3RushScaled(c, 100); }
    const N3EvTune tune = N3EvTuneOf(c); if (!e->inited) { N3EvNext(c, b, e, hp, now); e->inited = 1; e->last = now; b->inited = 1; b->was = now; }
    const int big = a->down || a->broke; if (big && !e->broke) { e->broke = 1; e->floorAt = 0; }     // a Ki break, a burst counter: the event is over, normal speed until he is up again
    const int dt = (int)(now - e->last), out = big || a->react || hp == 0 || (e->broke && a->rising); if (e->broke && !out) { e->broke = 0; e->until = tune.press && now > 6001 ? now - 6001 : now; e->acc = 0; e->next = 0; } e->last = now; b->was = now;
    if (out) { e->until += (uint64_t)dt; e->since += (uint64_t)dt; e->due += (uint64_t)dt; }        // staggered or down: no part of the event
    else { e->ms[e->kind] += dt; e->all += dt; if (b->attacking) e->busy += dt; }
    const int begun = a->ok && a->attack && !a->down && a->row != b->row, was = b->attacking;
    if (was) b->frames += (double)dt * b->pct * 0.0006;
    if (begun && e->idNow && e->clkMs > 120) { int i = 0; while (i < 32 && e->rateId[i] != e->idNow) ++i; if (i == 32) { i = e->rateAt; e->rateAt = (i + 1) % 32; } e->rateId[i] = e->idNow; e->rateOf[i] = (float)N3EvRate(e); }
    if (out) e->hurt = 1; const int blow = a->nw > 0 || a->hit > 0; const uint32_t before = e->idNow;
    if (begun) { if (e->idNow && !e->hurt) N3EvLeadSaw(e->idNow, piece, blow, a->nw ? a->ws[0] : a->hit, a->nw > 0 ? a->nw : 1); e->strung = piece && (e->strung || e->nwWas); e->nwWas = blow; e->hurt = 0; if (!piece) { e->blowAt = 0; e->inCombo = e->openCombo = 0; } }
    if (begun) e->idNow = mv ? mv->id : 0; if (begun) { e->tail = was && e->lastEnd > 0 ? e->clkWas - e->lastEnd > 0 ? e->clkWas - e->lastEnd : 0 : -1; e->clkFr = e->clkMs = 0; } else if (was && !e->mid && a->clock > e->clkWas) { e->clkFr += a->clock - e->clkWas; e->clkMs += dt * b->pct * 0.01; }
    e->clkWas = a->clock; if (b->attacking) e->lastEnd = a->nw > 0 ? a->we[a->nw - 1] : a->end > 0 ? a->end : a->hit > 0 ? a->hit + 4 : 0; int midPct = 0;
    if (begun && (a->nw > 0 || a->hit > 0)) { ++e->moves; ++e->movesN; } if (!out) e->free += dt; else { e->heldMs += dt; e->heldAll += dt; }
    const int other = a->ok && a->row != b->row; if (a->ok) b->row = a->row;
    b->attacking = a->ok && a->attack && !a->down; e->midWas = 0;
    if (e->mid && (other || out || !b->attacking)) { N3EvMidEnd(e, 0, now); if (!begun) { e->gapTill = 0; e->gapMs = 0; } }   // he was hit out of it, or he went on by himself
    // the change: between two attacks
    if ((tune.press ? N3EvOver(e, now) : now >= e->until) && !out && (b->attacking ? begun && (!piece || tune.press || now - e->until > (uint64_t)tune.late) : 1)) {
        e->wasMs = (int)(now - e->since); e->wasPct = e->pct; e->wasAtt = e->attacks; e->wasGaps = e->gaps; e->wasGapMs = e->gaps ? e->gapSum / e->gaps : 0; e->wasOpen = e->openN ? e->openSum / e->openN : 0; e->gapSum = e->openSum = e->openN = 0; e->wasBusy = (int)e->busy; e->attacks = e->gaps = 0; e->wasLen = e->len; e->wasKept = e->kept; e->wasOff = e->off; e->wasTails = e->tails; e->wasExtra = e->extra; e->extra = 0; e->kept = e->off = e->tails = 0; e->wasMoves = e->moves; e->wasCans = e->cans; e->cans = 0; e->wasFree = e->free; e->wasHeld = e->heldMs; e->moves = 0; e->free = e->heldMs = 0; e->busy = 0; N3EvNext(c, b, e, hp, now); e->began = 1;
    }
    if (begun) {
        b->changed = 1; b->frames = 0; b->attackAt = now; if (e->openAt && (N3EV_GAP_ANYWHERE || !piece)) { e->openSum += (int)(now - e->openAt); ++e->openN; } e->openAt = 0;
        if (!piece) { e->blows = 0; e->first = a->hit; ++e->attacks; ++e->att[e->kind]; if (mv) { e->sameN = mv->id == e->lastId ? e->sameN + 1 : 1; e->lastId = mv->id; } }
        e->blows += N3SongBlows(mv); e->rested = 0; e->gapTill = 0; e->gapMs = 0;
    }
    if (b->attacking) { b->hit = a->hit; b->end = a->end; b->rec = a->rec; }
    // the player's turn
    const int past = a->past > 0 || (!a->past && b->frames >= (b->end > 0 ? b->end : b->hit + 10)), goes = a->link && b->frames < b->end + N3SG_STRING, done = !b->attacking || (past && !goes);
    e->linkOk = 1; if (begun) { e->after = e->armed = 0; e->floorAt = 0; e->seen = 0; }
    if (out) { e->rested = 1; e->gapTill = 0; e->gapMs = 0; e->openAt = 0; e->armed = 0; }
    else if (N3EV_GAP_ANYWHERE) {
        if (!e->next) e->next = N3BeatRoll(b, tune.dueLo, tune.dueHi);
        if (b->attacking && !e->gapTill) e->acc += dt;
        // due: this attack, if it has a blow and that is still to come. Until the pause is over his string does not go on by a choice; what goes on by itself does, then the next blow has it
        const int groove = tune.press > 0, middle = N3EV_GAP_MIDDLE && !groove;
        if (!groove) { e->top = 1; e->multi = 0; }
        if (groove) {
            const N3BeatAct w = N3EvWindows(e, a); const int whole = e->len * tune.gapLen / 100, ms = whole * (e->lenPct > 0 ? e->lenPct : 100) / 100, period = tune.often ? g_n3evK.period[e->hard][e->kind & 3] * 100 / tune.often : 0; if (begun) { const int own = a->nw > 1 || (blow && (e->strung || N3EvLeads(e->idNow, a->link))) ? g_n3evK.multi[e->hard][e->kind & 3] : 0; const double was = piece && e->multi && !e->began ? N3EvNow(e) : 0; e->multi = own > 0; e->top = own ? N3EvTopOf(e, before, &w, own, was, now) : 1; if (own) e->fit = 1; }   // steady: set once for the whole attack
            const double v = N3EvNow(e) * 0.0006 * N3EvDipRate(e); double late = (double)(int64_t)(now - e->due);
            int over = 0; while (over < a->nw && a->clock > a->we[over]) ++over; const int none = !a->nw && !a->hit, free = b->attacking && !e->mid && !a->react && !a->noMid && period && ms >= 150; if (begun) e->tailOn = 0;
            if (free && e->tailOn != 2) {                                                                  // is his recovery the place? Then he stays in it until it is over
                const int least = late > 250 || ms > e->len ? (whole < e->len ? whole : e->len) * g_n3evK.less / 100 : ms; const double end = a->nw ? a->we[a->nw - 1] : 0, to = a->clock > end ? 0 : (end - a->clock) / v, wait = late < 0 && -late > to ? -late - to : 0, from = a->clock > end ? a->clock : end, gone = from - end + wait * v;
                e->tailOn = a->nw && !a->link && !(e->sign && N3EvOver(e, now + (uint64_t)to)) && a->cut != a->nw && wait < 500 && late + to < period && -late < to + 500 && N3EvTailMay(e, late + to, period) && N3EvDipFit(e, a->rec - from - wait * v, ms, least, 1, gone) > 0; if (e->tailOn) e->openMs = (from - a->end + wait * v + N3EvTailFrames(e, ms, gone) + 3) / (N3EvNow(e) * 0.0006); }
            if (free && late >= -g_n3evK.early && e->opened + (uint64_t)(period / 2) < now && (e->blows2 >= g_n3evK.blows[e->hard] || late > 250 || !e->opened)) {               // it is due: at once if there is room
                const int least = late > 250 || ms > e->len ? (whole < e->len ? whole : e->len) * g_n3evK.less / 100 : ms, tail = over == a->nw, clear = over < a->nw ? a->clock < w.ws[over] && !(over && a->cut == over) : none ? late > 500 : !a->link && a->cut != a->nw && a->clock > a->we[a->nw - 1] && N3EvTailMay(e, late, period);
                const double room = tail ? a->rec - a->clock : w.ws[over] - a->clock, gone = tail && a->nw ? a->clock - a->we[a->nw - 1] : 0; int fits = clear ? N3EvDipFit(e, room, ms, least, tail, gone) : 0; if (clear && !fits && late >= 0) ++e->narrow;
                if (fits && e->formNow == 1 && !tail && !e->inCombo && !over && late < 1200) { const N3EvLead* const l = N3EvLeadOf(e->idNow, 0); if ((a->nw > 1 && N3EvDipFit(e, w.ws[1] - w.we[0], ms, least, 0, 0)) || (l && N3EvLeads(e->idNow, a->link) && N3EvDipFit(e, l->wind, ms, least, 0, 0))) fits = 0; }   // this bar's pattern: a later blow of the combo
                if (fits && late < 0 && (N3EvDipFit(e, room + late * v, ms, least, tail, gone) || (e->tailOn && !tail && (a->we[a->nw - 1] - a->clock) / v + late < -late))) fits = 0;   // later will do
                if (fits) { if (late <= g_n3evK.late) ++e->kept; else ++e->off; e->tails += tail; const uint64_t plan = e->due - (uint64_t)(int64_t)e->jit + (uint64_t)period, soon = now + (uint64_t)period * 3 / 4; N3EvVary(b, e, e->hard & 1); e->due = (plan > soon ? plan : soon) + (uint64_t)(int64_t)e->jit;
                    N3EvDipBegin(e, a, over, tail ? 0 : w.ws[over], fits, gone, now); e->tailOn = tail && !none ? 2 : 0; if (e->tailOn) e->openMs = (a->clock - a->end + N3EvTailFrames(e, fits, gone) + 3) / (N3EvNow(e) * 0.0006); } }
            if (free && !e->mid && g_n3evK.combo[e->hard & 1] && e->opened && over < a->nw && a->clock < w.ws[over] && !(over && a->cut == over) && e->blows2 >= (e->formNow == 2 ? 2 : 1)) {   // a combo of three blows or more: also off the clock, a short one
                const N3EvLead* const l = N3EvLeadOf(e->idNow, 0); const int on = a->nw && N3EvLeads(e->idNow, a->link), len = N3EV_EXTRA * e->lenPct / 100, n = e->inCombo - over + a->nw + (on ? l && l->next > 0 ? l->next : 1 : 0), more = on && l && N3EvDipFit(e, l->wind, len, g_n3evK.comboLeast, 0, 0);
                const int fits = n >= 3 && (e->inCombo || more) && e->openCombo < 2 + (n >= 5) ? N3EvDipFit(e, w.ws[over] - a->clock, len, g_n3evK.comboLeast, 0, 0) : 0;
                if (fits) { ++e->extra; N3EvVary(b, e, e->hard & 1); e->due = now + (uint64_t)(period + e->jit); N3EvDipBegin(e, a, over, w.ws[over], fits, 0, now); e->tailOn = 0; } }
            if (begun) e->beatAt = 0;
            if (b->attacking && !e->mid && !a->react && over < a->nw && a->ws[over] > a->clock) {             // the way to the next blow: on the beat
                const double left = (a->ws[over] - a->clock) / (N3EvNow(e) * 0.0006 * N3EvDipRate(e)); if (!e->beatAt || !e->fit) e->beatAt = N3EvBeatAt(e, left, now); if (!e->beatAt) e->beatAt = 1;
                double f = e->beatAt > now + 15 ? left / (double)(e->beatAt - now) : 1; if (e->beatAt > 1 && e->beatAt <= now + 15) f = e->fit; f = f < g_n3evK.fitLo / 100.0 ? g_n3evK.fitLo / 100.0 : f > g_n3evK.fitHi / 100.0 ? g_n3evK.fitHi / 100.0 : f; if (e->multi) f = e->fit = 1; if (!(e->fit > 0)) e->fit = 1; const double d = f - e->fit; e->fit += d > 0.03 ? 0.03 : d < -0.03 ? -0.03 : d; }
            else if (b->attacking && !e->mid && !a->react && !a->nw && !a->hit) { e->beatAt = 0; e->fit = g_n3evK.step / 100.0; }
            else if (e->mid || a->nw) { e->fit = 1; e->beatAt = 0; }
            int fell = 0; while (fell < a->nw && a->clock >= a->ws[fell]) ++fell; if (begun) e->fell = 0; if (b->attacking && fell > e->fell) { if (!e->beat0) e->beat0 = now; e->beatAt = 0; e->dipTo = 0; e->blows2 += fell - e->fell; e->inCombo += fell - e->fell; e->blowAt = now; } e->fell = fell;
        }
        if (N3EV_GAP_END && !e->armed && !e->gapTill && !e->mid && e->acc >= e->next && b->attacking && b->hit > 0 && !past && !a->link && !(middle && N3EvMidPlace(a))) e->armed = 1;
        // between two moves of his string: the one before was left right after its blow, so its recovery was no opening. Not in Veteran and below
        if (middle && begun && piece && !e->mid && !a->noMid && e->tail >= 0 && e->tail <= N3EV_CUT && tune.linkChance && e->acc * tune.often / 100 >= tune.gapAfter && N3BeatRoll(b, 0, 99) < tune.linkChance) {
            const double room = (a->nw > 0 ? a->ws[0] : a->hit * 0.85) - a->clock; const int ms = room >= N3EV_NEXT ? N3EvMidPlan(e, room, N3EvPause(b, e), tune.gapLen) : 0; if (ms) N3EvMidBegin(e, a, 0, a->clock + room, ms, now); else ++e->narrow; }
        if (middle && b->attacking && a->nw > 0 && a->clock > 0 && !e->mid) {
            int over = 0; while (over < a->nw && a->clock > a->we[over]) ++over;
            if (over > e->seen) { e->struck += over - e->seen; e->seen = over;
                if (over < a->nw && a->noMid) ++e->leaps;
                if (over < a->nw && !e->gapTill && !a->noMid && over != a->cut && a->clock <= a->we[over - 1] + N3EV_MID_LATE && a->ws[over] - a->clock >= N3EV_MID_ROOM && tune.often && (e->acc * tune.often / 100 >= e->next || ((e->struck >= 2 || e->acc * tune.often / 100 >= tune.gapAfter) && N3BeatRoll(b, 0, 99) < tune.gapChance))) {
                    const int ms = N3EvMidPlan(e, a->ws[over] - a->clock, N3EvPause(b, e), tune.gapLen);
                    if (ms) N3EvMidBegin(e, a, over, a->ws[over], ms, now); else ++e->narrow; }
            }
        }
        if (e->armed && (!b->attacking || past)) {
            e->armed = 0; e->rested = 1; e->gapMs = N3EvPause(b, e) * tune.gapLen / 100; e->floorAt = now + N3EV_FLOOR; e->gapTill = now + (uint64_t)e->gapMs; e->openAt = now; e->acc = 0; e->next = 0; e->struck = 0;
            ++e->gaps; ++e->gapN; e->gapSum += e->gapMs; e->gapAll += e->gapMs; }
        if (e->mid) {
            e->midWant += dt * b->pct * 0.0006 * e->midRate; midPct = e->still ? 0 : e->dip ? N3EvDipPct(e, a->clock, e->midFrom == now ? 0 : dt) : N3EvMidPct(e, a->clock, e->midFrom == now ? 0 : dt, now);
            if (!midPct && e->dip && e->midTill > now + 30 && e->dipLen < e->gapMs) { e->still = 1; midPct = (int)(N3EvNow(e) + 0.5); }   // the rest of the opening: his own recovery
            if (!midPct) { if (e->dip) e->top = N3EvNow(e) * e->dipTop / e->pct; N3EvMidEnd(e, a, now); e->gapTill = 0; e->gapMs = 0; e->midWas = 1; } }   // finished: on at the speed from before, nothing is caught up
        if (e->gapTill && now >= e->gapTill && !e->mid) e->after = 1;                  // over: he goes on or begins something new, without the wait he would have by himself
        e->linkOk = !e->armed && !e->mid && !(e->gapTill && now < e->gapTill);
    }
    else if (!e->rested && e->blows && done) { e->rested = 1; e->restAt = now; e->gapMs = N3EvGap(e->kind, e->blows, e->first); if (e->gapMs) e->gapMs = N3RushClampI(e->gapMs * N3BeatRoll(b, 90, 110) / 100, N3EV_GAP_MIN, N3EV_GAP_MAX); }
    if (!N3EV_GAP_ANYWHERE && e->gapMs && !e->gapTill && (!b->attacking || (b->rec > 0 ? b->frames >= b->rec : b->frames >= b->end + N3SG_BLIND))) { e->gapTill = now + (uint64_t)e->gapMs; e->openAt = e->restAt; ++e->gaps; ++e->gapN; e->gapSum += e->gapMs; e->gapAll += e->gapMs; }   // his recovery first, then the pause
    const int gap = !out && e->rested && e->gapMs && (!e->gapTill || e->mid || now < e->gapTill);
    b->hole = b->keep = gap; if (!gap && e->gapTill) { e->gapTill = 0; e->gapMs = 0; }
    b->lead = (!a->locked || a->from > 0) && !gap && !e->armed && !e->broke && (e->kind != N3EV_SLOW || tune.press || tune.inside); if (b->lead && a->from > 0) { b->from = a->from; if (a->cut) b->lead = 2; }                   // the cancel lock says which recoveries he may leave early
    b->cd = gap ? N3CD_HOLD : e->broke ? N3CD_FREE : (tune.pace > 100 || (tune.pace == 100 && (e->kind >= N3EV_FAST || tune.press)) || e->after) && !b->attacking ? N3CD_DUE : N3CD_FREE;                                    // in the fast events his waits between two attacks are short, else they are his own
    b->open = 0; b->lvl = e->kind == N3EV_VERY ? N3BL_RUSH : e->kind == N3EV_FAST ? N3BL_BUILD : N3BL_CALM;
    b->kind = b->shown = e->kind == N3EV_SLOW ? N3R_SLOW : e->kind == N3EV_FAST ? N3R_FAST : e->kind == N3EV_VERY ? N3R_OD : N3R_NONE;
    if (begun) ++b->st.attacks[b->kind & 3];
    { static const float p[N3EV_N] = {0.15f, 0.1f, 0.6f, 1.0f}; b->press = a->down ? 0 : p[e->kind]; }
    const double len = (double)(e->until - e->since), left = now < e->until ? (double)(e->until - now) : 0;
    b->evOn = 1; b->evKind = a->down || e->broke ? N3EV_NORMAL : e->kind; b->evLeft = len > 0 ? (float)(left / len) : 0;
    if (!a->down && hp) { b->st.all += dt; b->st.lv[b->lvl] += dt; if (!b->attacking) b->st.idle += dt; if (gap) b->st.hole += dt; }
    b->tempo = b->target = e->broke || (out && e->pct > 100) ? 100 : e->pct;
    if (e->mid) return b->pct = midPct;
    return b->pct = tune.press && !out && b->attacking && e->fit > 0 ? N3RushClampI((int)(b->tempo * e->fit * N3EvNow(e) / e->pct + 0.5), 40, b->tempo > 178 ? b->tempo : 178) : b->tempo;
}
#endif
