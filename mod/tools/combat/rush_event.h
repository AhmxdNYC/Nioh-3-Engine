// rush_event.h - Boss Rush: the boss's own speed comes in long events, like the parts of a song (pure, no game access; tests/rush_event_test.c).
// "He moving faster, he moving slower, he moving a lot faster, events that extend some time" (25 December). Glue: combat_rush.h RushEvent.
// What he does is his own: his mind and his strings choose, nothing is asked for. Everything he does runs at the event's speed: attacks, steps, walking, recoveries.
// Slower, faster, a lot faster: 8 to 12 s each, now and then 3 to 5 s of his normal speed between. The speed stands still inside an event and changes only between
// two attacks, always by a clear step. Mostly it builds up and then drops. Every few seconds of his attacking he pauses for a moment after a blow, any blow:
// a single attack, in the middle of a string, at its end ("gap anywhere"). The rule before, after long strings and heavy attacks, is N3EV_GAP_ANYWHERE 0.
#ifndef N3_RUSH_EVENT_H
#define N3_RUSH_EVENT_H
#include "rush_song.h"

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
static inline void N3CancelEnd(N3Cancels* g, int cancelled, int string, int waitMs, int twice, uint32_t rnd, uint64_t now) {
    if (cancelled) {
        g->full = now + (waitMs < N3CX_MIN ? N3CX_MIN : waitMs) + rnd % (N3CX_SPREAD + 1); g->twice = !g->twice && (int)(rnd / 7919u % 100u) < twice; g->last = !g->twice; g->till = g->twice ? now : g->full;
    } else if (!string) { if (g->twice) { g->twice = 0; g->till = g->full; } g->last = 0; }
}
static inline int N3CancelMay(N3Cancels* g, int chance, uint32_t rnd, uint64_t now) { g->no = (int)(rnd % 100u) >= chance; return !g->last && !g->no && now >= g->till; }
// The wait ran out in the middle of a locked attack: from then on he may leave it early, but only while its last blow is still to come. Later the green mark counts his whole recovery already.
static inline int N3CancelLate(const N3Cancels* g, int locked, double frame, int end, uint64_t now) { return locked && end > 0 && frame < end && !g->last && !g->no && now >= g->till; }
// Did he really leave it early by his choice? Only out of an attack the lock let go, into something the lock would have refused: an attack or a step. Standing, turning, a change of form are his ordinary end.
static inline int N3CancelReal(int locked, int to) { return !locked && (to >= 0x4E20 || (to >= 0x3FB && to <= 0x3FD)); }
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
static inline int N3EvTwice(const N3RushCfg* c) { return N3EvWild(c) ? N3EvBy(c, 0, 10, 20) : 0; }   // two cancels in a row, in %: never / 10 / 20
enum { N3EV_NORMAL = 0, N3EV_SLOW, N3EV_FAST, N3EV_VERY, N3EV_N };
#define N3EV_LATE_MS 2500       /* a string so long over the event's end: the change comes between two of its attacks */
#define N3EV_HEAVY 65           /* a heavy attack: its first blow this late or later */
typedef struct N3RushEvent {
    int inited, kind, was, song, at, pct; const char* plan; uint64_t since, until, last; // the event; its place in the song
    uint64_t gapTill; int blows, first, rested, gapMs;                      // the running attack or string: its blows, the first blow's frame, its last blow is over
    uint32_t lastId; int sameN;                                             // the attack begun last, how often in a row
    int began, wasMs, wasPct, wasAtt, wasGaps, wasBusy, attacks, gaps; double busy;                          // this tick: an event began; the one before in numbers
    double acc; int next, armed, after, linkOk;                             // ms of attacking since the last pause, the next one is due at; it comes after this attack's last blow; just over; his string may go on now
    uint64_t restAt, openAt; int gapSum, openSum, openN, wasGapMs, wasOpen, gapAll, cls, clsN, broke, wild; uint64_t floorAt;   // the pause's class and how often in a row; a big reaction runs until he is up; his next blow lands no earlier.   since when he can no longer hit; the pauses and the time from the last blow to his next attack, summed up
    int mid, midWas, midLast, seen, struck, mids, midMs, midBlow; uint64_t midFrom, midTill; double midClock, midMoved, midNext;   // the pause inside an attack: runs; the blows of this attack that are over, his blows since the last pause
    double all, ms[N3EV_N]; int n[N3EV_N], att[N3EV_N], gapN;               // the fight
} N3RushEvent;
static inline const char* N3EvName(int k) { static const char* const n[N3EV_N] = {"normal", "slower", "faster", "a lot faster"}; return n[k & 3]; }
// t13: 100, 88, 128, 158 (slower was 80 until t11: "how slow reduced a bit") (72 / 137 / 180 were too far apart: "the highest and lows in speed are too high a bit", 25 December). The tiers above it: 90 / 132 / 163 and 92 / 136 / 168, never more. Below it they lie closer to his normal speed; a mode without one of them plays normal speed there.
static inline int N3EvSet(const N3RushCfg* c, int k) {   // the difficulty's own
    return k == N3EV_SLOW ? N3RushClampI(100 - (100 - c->slowPct) * 2 / 5, 40, 100) : k == N3EV_FAST ? 100 + (c->fastPct - 100) * 4 / 5 : k == N3EV_VERY ? N3RushClampI(100 + (c->odPct - 100) * 97 / 100, 100, 190) : 100;
}
// On top of it what the run adds (basePct: 100, the cards, a little for each later boss), in % of the event's speed. Up to a limit for each event, so that they stay apart and the highest
// speed is never more than 10 points over the 168 % of the hardest difficulty. A difficulty that is above a limit by itself (Custom) keeps its own speed.
static inline int N3EvPct(const N3RushCfg* c, int k) {
    static const int most[N3EV_N] = {125, 110, 155, 178}; const int own = N3EvSet(c, k), v = N3RushClampSpeed((own * c->basePct + 50) / 100), top = own > most[k & 3] ? own : most[k & 3]; return v < top ? v : top;
}
static inline int N3EvHas(const N3RushCfg* c, int k) { return k == N3EV_SLOW ? c->slowW > 0 : k == N3EV_FAST ? c->fastW > 0 : k == N3EV_VERY ? c->odW > 0 : 1; }
// n = normal, s = slower, f = faster, v = a lot faster. Slower never stands next to normal: too small a step to feel.
static inline void N3EvNext(const N3RushCfg* c, N3RushBeat* b, N3RushEvent* e, int hp, uint64_t now) {
    static const char* const f[5] = {"nfvs", "fvs", "fnvs", "fnfvs", "vfs"}; const int was = e->kind, rage = N3EvRage(c, hp), slowW = N3EvBy(c, 100, 80, 45) - rage, veryW = N3EvBy(c, 100, 150, 230) + rage * 6;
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
}
#define N3EV_GAP_ANYWHERE 1     /* 1 = after any blow, by time; 0 = after strings of two blows and more and after heavy attacks (N3EvGap) */
// The pause in the middle (25 December: "I don't want gap at end stuff I want chance of gap in middle of stuff"): between two blows of one attack he goes nearly still right after the first one's
// hit frames, then finishes at the same speed as before. The clock's pause comes after the next blow that has another one behind it; on top of it every such blow has a chance of its own, so
// a quick attack of many blows has one too. Attacks with a single blow keep the pause after it. 0 = the rule before: only after an attack's last blow.
#define N3EV_GAP_MIDDLE 1
#define N3EV_MID_CHANCE 60      /* % for each blow with another one behind it. 22 gave 17 % more gaps than t15, 60 about 25 % ("maybe 25", 25 December) */
#define N3EV_MID_ROOM 10        /* frames to the next blow at least: the pause itself moves him by about 6 */
#define N3EV_MID_LATE 6         /* so many frames after the hit frames the place is gone: never in the next wind-up */
#define N3EV_MID_PCT 3          /* his speed in it */
#define N3EV_MID_IN 48          /* ms down to it, ms back up */
#define N3EV_MID_OUT 60
#define N3EV_DUE_LO 2600        /* so much attacking until the next pause is due, ms; it then waits for the end of the blow: 3 to 5 s in all */
#define N3EV_DUE_HI 4400
#define N3EV_WILD_LO 1200       /* the same from the t13 feel on, in every tier: t13 .. t15 1600 .. 4200, "a bit more gap chance" (25 December) */
#define N3EV_WILD_HI 3200
#define N3EV_FLOOR 1000         /* the real opening: from its start to the first moment his next blow can land, in every speed event (the player's quick attack hits within 0.4 s, his strong one after 0.77 s) */
#define N3EV_GAP_FAST 600       /* the longest one at the highest speed */
#define N3EV_GAP_MIN 450
#define N3EV_GAP_MAX 900
// How long the next pause is. From the t13 feel on: about 60 % short, 30 % middle, 10 % long, never the same three times in a row; at the highest speed no long one. Else as in t11.
static inline int N3EvPause(const N3RushCfg* c, N3RushBeat* b, N3RushEvent* e) {
    static const int lo[3] = {600, 800, 1100}, hi[3] = {800, 1100, 1500}; const int fast = e->kind == N3EV_VERY;
    if (!N3EvWild(c)) return N3BeatRoll(b, N3EV_GAP_MIN, fast ? N3EV_GAP_FAST : N3EV_GAP_MAX);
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
// His speed in the pause: eased in and out, 0 = it is over.
static inline int N3EvMidPct(const N3RushEvent* e, uint64_t now) {
    if (now < e->midFrom + N3EV_MID_IN) { const double x = (double)(now - e->midFrom) / N3EV_MID_IN; return (int)(e->pct + (N3EV_MID_PCT - e->pct) * x * (2 - x)); }
    if (now < e->midTill) return N3EV_MID_PCT;
    if (now < e->midTill + N3EV_MID_OUT) { const double x = (double)(now - e->midTill) / N3EV_MID_OUT; return (int)(N3EV_MID_PCT + (e->pct - N3EV_MID_PCT) * x * x) + 1; }
    return 0;
}
static inline void N3EvMidEnd(N3RushEvent* e, const N3BeatAct* a, uint64_t now) { if (!e->mid) return; e->mid = 0; e->midLast = (int)(now - e->midFrom); if (a && a->clock > e->midClock) e->midMoved = a->clock - e->midClock; }
// Each tick, in the place of N3BeatStep. mv = the running attack as learned (0 = none); piece = the attack that begins now goes on with the string before. Returns his speed in %.
static inline int N3EvStep(const N3RushCfg* c, N3RushBeat* b, N3RushEvent* e, const N3BeatMove* mv, const N3BeatAct* a, int piece, int hp, uint64_t now) {
    e->began = 0; b->changed = b->newWave = b->openBegan = b->ranOn = b->keep = b->hole = 0; b->useTimed = 0; b->heldTill = 0; b->from = 0;
    if (!N3BeatOn(c)) { b->evOn = 0; b->lead = -1; b->cd = N3CD_FREE; b->kind = b->shown = N3R_NONE; b->press = 0; b->row = a->row; return b->pct = b->tempo = b->target = N3RushScaled(c, 100); }
    if (!e->inited) { N3EvNext(c, b, e, hp, now); e->inited = 1; e->last = now; b->inited = 1; b->was = now; }
    const int big = a->down || a->broke; if (big && !e->broke) { e->broke = 1; e->floorAt = 0; }     // a Ki break, a burst counter: the event is over, normal speed until he is up again
    const int dt = (int)(now - e->last), out = big || a->react || hp == 0 || (e->broke && a->rising); if (e->broke && !out) { e->broke = 0; e->until = now; e->acc = 0; e->next = 0; } e->last = now; b->was = now;
    if (out) { e->until += (uint64_t)dt; e->since += (uint64_t)dt; }        // staggered or down: no part of the event
    else { e->ms[e->kind] += dt; e->all += dt; if (b->attacking) e->busy += dt; }
    const int begun = a->ok && a->attack && !a->down && a->row != b->row, was = b->attacking;
    if (was) b->frames += (double)dt * b->pct * 0.0006;
    const int other = a->ok && a->row != b->row; if (a->ok) b->row = a->row;
    b->attacking = a->ok && a->attack && !a->down; e->midWas = 0;
    if (e->mid && (other || out || !b->attacking)) { N3EvMidEnd(e, 0, now); if (!begun) { e->gapTill = 0; e->gapMs = 0; } }   // he was hit out of it, or he went on by himself
    // the change: between two attacks
    if (now >= e->until && !out && (b->attacking ? begun && (!piece || now - e->until > N3EV_LATE_MS) : 1)) {
        e->wasMs = (int)(now - e->since); e->wasPct = e->pct; e->wasAtt = e->attacks; e->wasGaps = e->gaps; e->wasGapMs = e->gaps ? e->gapSum / e->gaps : 0; e->wasOpen = e->openN ? e->openSum / e->openN : 0; e->gapSum = e->openSum = e->openN = 0; e->wasBusy = (int)e->busy; e->attacks = e->gaps = 0; e->busy = 0; N3EvNext(c, b, e, hp, now); e->began = 1;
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
        if (!e->next) e->next = N3EvWild(c) ? N3BeatRoll(b, N3EV_WILD_LO, N3EV_WILD_HI) : N3BeatRoll(b, N3EV_DUE_LO, N3EV_DUE_HI);
        if (b->attacking && !e->gapTill) e->acc += dt;
        // due: this attack, if it has a blow and that is still to come. Until the pause is over his string does not go on by a choice; what goes on by itself does, then the next blow has it
        const int middle = N3EV_GAP_MIDDLE && N3EvWild(c);
        if (!e->armed && !e->gapTill && !e->mid && e->acc >= e->next && b->attacking && b->hit > 0 && !past && !a->link && !(middle && N3EvMidPlace(a))) e->armed = 1;
        if (middle && b->attacking && a->nw > 0 && a->clock > 0 && !e->mid) {
            int over = 0; while (over < a->nw && a->clock > a->we[over]) ++over;
            if (over > e->seen) { e->struck += over - e->seen; e->seen = over;
                if (over < a->nw && !e->gapTill && !a->noMid && a->clock <= a->we[over - 1] + N3EV_MID_LATE && a->ws[over] - a->clock >= N3EV_MID_ROOM && (e->acc >= e->next || ((e->struck >= 2 || e->acc >= 1000) && N3BeatRoll(b, 0, 99) < N3EV_MID_CHANCE))) {
                    // as long as any pause, and long enough that a second passes from its start to his next blow (his clock may run twice as fast as his speed says)
                    const double rest = (a->ws[over] - a->clock - N3EV_MID_ROOM / 2) / (e->pct * 0.0012); int ms = N3EvPause(c, b, e); if (ms < N3EV_FLOOR - rest) ms = (int)(N3EV_FLOOR - rest) + 1;
                    e->mid = 1; e->midBlow = over; e->midFrom = now; e->midTill = now + (uint64_t)ms; e->midClock = a->clock; e->midNext = a->ws[over]; ++e->mids; e->rested = 1; e->gapMs = ms; e->gapTill = e->midTill; e->armed = 0; e->acc = 0; e->next = 0; e->struck = 0;
                    ++e->gaps; ++e->gapN; e->gapSum += ms; e->gapAll += ms; }
            }
        }
        if (e->armed && (!b->attacking || past)) {
            e->armed = 0; e->rested = 1; e->gapMs = N3EvPause(c, b, e); e->floorAt = now + N3EV_FLOOR; e->gapTill = now + (uint64_t)e->gapMs; e->openAt = now; e->acc = 0; e->next = 0; e->struck = 0;
            ++e->gaps; ++e->gapN; e->gapSum += e->gapMs; e->gapAll += e->gapMs; }
        if (e->mid && a->clock >= e->midNext - 2) { N3EvMidEnd(e, a, now); e->gapTill = 0; e->gapMs = 0; e->midWas = -1; }   // the game moved him on all the same: no green that is not true
        if (e->gapTill && now >= e->gapTill && !e->mid) e->after = 1;                  // over: he goes on or begins something new, without the wait he would have by himself
        e->linkOk = !e->armed && !(e->gapTill && now < e->gapTill);
    }
    else if (!e->rested && e->blows && done) { e->rested = 1; e->restAt = now; e->gapMs = N3EvGap(e->kind, e->blows, e->first); if (e->gapMs) e->gapMs = N3RushClampI(e->gapMs * N3BeatRoll(b, 90, 110) / 100, N3EV_GAP_MIN, N3EV_GAP_MAX); }
    if (!N3EV_GAP_ANYWHERE && e->gapMs && !e->gapTill && (!b->attacking || (b->rec > 0 ? b->frames >= b->rec : b->frames >= b->end + N3SG_BLIND))) { e->gapTill = now + (uint64_t)e->gapMs; e->openAt = e->restAt; ++e->gaps; ++e->gapN; e->gapSum += e->gapMs; e->gapAll += e->gapMs; }   // his recovery first, then the pause
    const int gap = !out && e->rested && e->gapMs && (!e->gapTill || now < e->gapTill);
    b->hole = b->keep = gap; if (!gap && e->gapTill) { e->gapTill = 0; e->gapMs = 0; }
    b->lead = !a->locked && !gap && !e->armed && !e->broke && e->kind != N3EV_SLOW;                   // the cancel lock says which recoveries he may leave early
    b->cd = gap ? N3CD_HOLD : e->broke ? N3CD_FREE : (e->kind >= N3EV_FAST || e->after) && !b->attacking ? N3CD_DUE : N3CD_FREE;                                    // in the fast events his waits between two attacks are short, else they are his own
    b->open = 0; b->lvl = e->kind == N3EV_VERY ? N3BL_RUSH : e->kind == N3EV_FAST ? N3BL_BUILD : N3BL_CALM;
    b->kind = b->shown = e->kind == N3EV_SLOW ? N3R_SLOW : e->kind == N3EV_FAST ? N3R_FAST : e->kind == N3EV_VERY ? N3R_OD : N3R_NONE;
    if (begun) ++b->st.attacks[b->kind & 3];
    { static const float p[N3EV_N] = {0.15f, 0.1f, 0.6f, 1.0f}; b->press = a->down ? 0 : p[e->kind]; }
    const double len = (double)(e->until - e->since), left = now < e->until ? (double)(e->until - now) : 0;
    b->evOn = 1; b->evKind = a->down || e->broke ? N3EV_NORMAL : e->kind; b->evLeft = len > 0 ? (float)(left / len) : 0;
    if (!a->down && hp) { b->st.all += dt; b->st.lv[b->lvl] += dt; if (!b->attacking) b->st.idle += dt; if (gap) b->st.hole += dt; }
    b->tempo = b->target = e->broke || (out && e->pct > 100) ? 100 : e->pct;
    if (e->mid) { const int p = N3EvMidPct(e, now); if (p) return b->pct = p; N3EvMidEnd(e, a, now); e->midWas = 1; }   // finished: on at the speed from before, nothing is caught up
    return b->pct = b->tempo;
}
#endif
