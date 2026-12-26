// ct_play_calc.h - playing a trial: is the step right, too early, too late or the wrong move (pure; tests/ct_play_test.cpp).
// A mistake is said the moment it is certain:
//   the right button much too soon (CtTol.early)       -> Too early, at the press
//   the other attack button                            -> Wrong move, at the press
//   no button until the time is over                   -> Too late, right then
// Near the right time the move the GAME makes decides: the right move = the step is done, however the press was timed (only Strict also looks at the press).
// When another move comes, or none, the time of the press says why. A button that may do nothing (Ki Pulse, guard, dodge) is judged by its move, too.
// After a mistake and after a finished trial it always starts over at the first step.
// All times are game time in ms, counted from the press of the step before, as in the trial's "wait".
#pragma once
#include "ct_rec_calc.h"

// A press near the right time that nothing came of: how much longer than in the recording the move may take. Seen in the game: 121 to 209 ms for the same move.
#define CT_SLACK_MS 120.0
#define CT_SAME_MS 60.0      // this close to the recorded time a press is neither early nor late
#define CT_DONE_MS 2500.0    // the finished list stays this long, or until the first move is made again
#define CT_TELL_MS 4000.0    // after a mistake the strip says this much longer what went wrong, while the trial is ready again; the next right step ends it
#define CT_RED_MS 1200.0     // without the freeze the failed step stays red this long after the reset
#define CT_LONG_MS 250.0     // a move of a kind that says little (an unknown one, a dodge started by the same button) may still turn into the right one

enum { CT_EASY, CT_NORMAL, CT_STRICT };
typedef struct { double late, early, press; } CtTol;  // late = how long after its time a step may still come; early = sooner than this is too early at once; press = how late the press itself may be, 0 = any
static inline CtTol CtTolFor(int strict) {
    static const CtTol k[3] = {{1200, 500, 0}, {600, 300, 0}, {250, 120, 120}};
    return k[strict < 0 || strict > 2 ? CT_NORMAL : strict];
}

enum { CTV_NONE, CTV_EARLY, CTV_LATE, CTV_WRONG, CTV_HIT };
static const char* const k_ct_verdict[] = {"", "Too early", "Too late", "Wrong move", "Got hit"};
enum { CTP_READY, CTP_RUN, CTP_FAIL, CTP_DONE };  // READY = waits for the first move
typedef struct {
    const CtTrial* t; CtTol tol;
    int phase, step;            // step = the next one to do
    int told; double tellT, redT;  // the step that went wrong last + 1 and until when it is said, 0 = nothing to say; until then it is red, too
    int other;                  // READY: another attack came; CT_ST_* + 2 = in this stance, not the trial's, 1 = just another one, 0 = none
    uint32_t skill;             // of the last move: what it still does after a reset is not the first step
    int verdict, ms, dir;       // of the last mistake; dir = the trial's stick direction, when the player's was another one
    char got[AO_NAME];          // the move that came instead
    double last, since;         // the press of the step before; since when this phase
    CtPress p; int hasP;        // the newest press no step has used
    CtPress nx; int hasNx;      // the next step's button, pressed before the move of this one has begun
    double first, again; int right;  // the first and the last press of the right button for this step
    double doubt;               // a move that may still turn into the right one came then, 0 = none
    CtPress you[CT_STEPS]; int youMs[CT_STEPS]; uint8_t youIs[CT_STEPS];  // what the player pressed for each step (youIs 1) and the time since the step before, as the trial's "wait"
    CtPress cur; int hasCur;    // the newest press since the last step: shown there until the step is done
    int row;                    // times the whole trial was right without a mistake in between
    int tries, done;            // how often it went wrong / how often the whole trial was right
} CtPlay;

static inline int CtOptional(const CtStep* s) { return !s->press.nin; }  // it came by itself when it was recorded: nice to have
static inline int CtIsStep(const CtStep* s, const CtMove* m) {
    const uint32_t act = m->act & 0xFFFF;
    if (act == s->act || (s->skill && m->skill == s->skill)) return 1;
    for (int i = 0; i < s->nalso; ++i) if (s->also[i] == act) return 1;
    return 0;
}
static inline void CtPlayStart(CtPlay* p, const CtTrial* t, int strict, double now) { memset(p, 0, sizeof *p); p->t = t; p->tol = CtTolFor(strict); p->since = now; }
static inline void CtPlayAgain(CtPlay* p, double now, int seen) {  // from the start. seen = the player has had time to look at the mistake (the freeze)
    if (p->phase == CTP_FAIL) { p->told = p->step + 1; p->tellT = now + CT_TELL_MS; p->redT = seen ? now : now + CT_RED_MS; }
    p->phase = CTP_READY; p->step = 0; p->since = now; p->hasP = p->hasNx = p->right = p->other = p->hasCur = 0; p->doubt = 0;
}
static inline int CtFail(CtPlay* p, int verdict, double ms, const char* got, double now) {
    const CtStep* s = &p->t->s[p->step];
    p->told = p->row = 0; p->verdict = verdict; p->ms = CtClampMs(ms < 0 ? -ms : ms); p->phase = CTP_FAIL; p->since = now; ++p->tries;
    p->dir = p->hasP && verdict == CTV_WRONG && s->press.dir && p->p.dir != s->press.dir && CtShare(&p->p, &s->press) ? s->press.dir : 0;
    snprintf(p->got, sizeof p->got, "%s", got);
    if (p->hasCur) { p->you[p->step] = p->cur; p->youMs[p->step] = CtClampMs(p->cur.t - p->last); p->youIs[p->step] = 1; } else p->youIs[p->step] = 0;
    return 1;
}
static inline int CtFailPress(CtPlay* p, double press, const char* got, double now) {  // the right button, not the right move
    const double off = press - p->last - p->t->s[p->step].wait;
    return CtFail(p, off < -CT_SAME_MS ? CTV_EARLY : off > CT_SAME_MS ? CTV_LATE : CTV_WRONG, off, got, now);
}
// This step's button is down already and its move has not begun: is q the next step's button, in its time? A fast combo is pressed like that, and the game keeps both.
static inline int CtPlayNext(const CtPlay* p, const CtPress* q) {
    if ((p->phase != CTP_RUN && p->phase != CTP_READY) || !p->hasP || q->t - p->p.t > CT_PRESS_MS || !CtShare(&p->p, &p->t->s[p->step].press) || CtShare(q, &p->t->s[p->step].press)) return 0;
    if (p->phase == CTP_RUN && !p->right) return 0;
    double due = p->p.t;
    for (int k = p->step + 1; k < p->t->n; ++k) { due += p->t->s[k].wait; if (!CtOptional(&p->t->s[k])) return CtShare(q, &p->t->s[k].press) && q->t >= due - p->tol.early; }
    return 0;
}
// The player pressed a button. 1 = something to show has changed.
static inline int CtPlayPress(CtPlay* p, const CtPress* q) {
    if (CtPlayNext(p, q)) { p->nx = *q; p->hasNx = 1; return 0; }  // CtPlayMove looks at it when this step is done
    p->hasNx = 0;
    p->p = *q; p->hasP = 1;
    if (p->phase == CTP_FAIL || p->phase == CTP_DONE) return 0;
    p->cur = *q; p->hasCur = 1;
    const CtStep* s = &p->t->s[p->step];
    if (p->phase != CTP_RUN || CtOptional(s)) return 1;
    const double off = q->t - p->last - s->wait;
    // the button of the step before, hammered: no answer to this step yet
    if (p->step && q->t - p->last < CT_REPEAT_MS && off < -p->tol.early && CtShare(q, &p->t->s[p->step - 1].press)) return 1;
    if (CtShare(q, &s->press)) {
        if (!p->right) p->first = q->t;
        p->again = q->t; p->right = 1;
        if (off < -p->tol.early) return CtFail(p, CTV_EARLY, off, "", q->t);
        return p->tol.press && off > p->tol.press ? CtFail(p, CTV_LATE, off, "", q->t) : 1;
    }
    const int attack = CtHasId(q->in, q->nin, 0) || CtHasId(q->in, q->nin, 1);  // light, heavy: always a move
    if (!attack || (p->step && q->t - p->last < CT_REPEAT_MS && CtShare(q, &p->t->s[p->step - 1].press))) return 1;
    for (int i = 0; i < q->nin; ++i) if (CtHasId(s->press.held, s->press.nheld, q->in[i])) return 1;  // the first of two buttons
    return CtFail(p, CTV_WRONG, off, "", q->t);
}
static inline void CtPass(CtPlay* p, int k, double t0, double now) {
    for (int i = p->step; i < k; ++i) p->youIs[i] = 0;
    if ((p->youIs[k] = p->hasP != 0) != 0) { p->you[k] = p->p; p->youMs[k] = CtClampMs(p->p.t - p->last); }
    p->hasCur = 0;
    p->last = p->hasP ? p->p.t : t0;
    p->step = k + 1; p->hasP = p->right = 0; p->doubt = 0;
    p->phase = p->step >= p->t->n ? CTP_DONE : CTP_RUN; p->since = now;
    if (p->told && now >= p->redT) p->told = 0;
    if (p->phase == CTP_DONE) { ++p->done; ++p->row; p->told = 0; }
    const int next = p->hasNx && p->phase == CTP_RUN && now - p->nx.t <= CT_PRESS_MS;
    p->hasNx = 0;
    if (next) { const CtPress q = p->nx; CtPlayPress(p, &q); }
}
// The game started an action. 1 = something to show has changed.
static inline int CtPlayMove(CtPlay* p, const CtMove* m) {
    const int rank = CtRank(m);
    const uint32_t before = p->skill;
    p->skill = m->skill;
    if (p->hasP && m->t0 - p->p.t > CT_PRESS_MS) p->hasP = 0;
    if (rank == CT_RANK_NONE || p->phase == CTP_FAIL) return 0;
    if (p->phase != CTP_RUN) {  // READY, or DONE: the next round may begin at once
        const int free = CtOptional(&p->t->s[0]);
        int k = 0;
        // Only a move of a button pressed since then: not what the last try still does, or what the game had kept of it.
        if ((!p->hasP && !free) || (m->skill && m->skill == before && m->t0 - p->since < CT_REPEAT_MS)) return 0;
        while (k < p->t->n - 1 && CtOptional(&p->t->s[k]) && !CtIsStep(&p->t->s[k], m)) ++k;
        if (!CtIsStep(&p->t->s[k], m)) {
            const int st = p->t->s[0].stance, was = p->told ? -1 : p->other;
            if (p->phase == CTP_DONE || rank < CT_RANK_BASIC) return 0;
            p->told = 0;
            p->other = st != CT_ST_NONE && m->stance != CT_ST_NONE && m->stance != st ? m->stance + 2 : 1;
            return p->other != was;
        }
        p->other = 0;
        CtPass(p, k, m->t0, m->t0);
        return 1;
    }
    int k = p->step;
    while (k < p->t->n - 1 && CtOptional(&p->t->s[k]) && !CtIsStep(&p->t->s[k], m)) ++k;
    const CtStep* s = &p->t->s[k];
    const double off = p->hasP ? p->p.t - p->last - s->wait : 0;
    if (CtIsStep(s, m)) {
        if (!p->hasP && !CtOptional(s) && k && CtIsStep(&p->t->s[k - 1], m)) return 0;  // the step before goes on with the same action
        if (p->tol.press && p->hasP && k == p->step && (off > p->tol.press || off < -p->tol.press)) return CtFail(p, off < 0 ? CTV_EARLY : CTV_LATE, off, m->name, m->t0);
        CtPass(p, k, m->t0, m->t0);
        return 1;
    }
    if (!p->hasP || p->p.t <= p->last) return 0;                       // no button: the move before goes on, or a hit
    if (k && CtIsStep(&p->t->s[k - 1], m) && p->p.t - p->last < CT_REPEAT_MS) { p->hasP = 0; return 0; }  // the button hammered: still the step before
    if (rank < CT_RANK_BASIC && p->right) { if (!p->doubt) p->doubt = m->t0; return 0; }
    return p->right && CtShare(&p->p, &s->press) ? CtFailPress(p, p->p.t, m->name, m->t0) : CtFail(p, CTV_WRONG, off, m->name, m->t0);
}
// Every frame. 1 = something to show has changed.
static inline int CtPlayTime(CtPlay* p, double now) {
    if (p->phase == CTP_DONE && now - p->since > CT_DONE_MS) { CtPlayAgain(p, now, 1); return 1; }
    if (p->told && p->phase != CTP_FAIL && now > p->tellT) { p->told = 0; return 1; }
    if (p->told && p->redT && now >= p->redT) { p->redT = 0; return 1; }  // the row is normal again
    if (p->phase != CTP_RUN) return 0;
    const CtStep* s = &p->t->s[p->step];
    const double due = p->last + s->wait;
    if (CtOptional(s)) {
        if (now <= due + p->tol.late) return 0;
        CtPass(p, p->step, due, now); p->last = due;
        return 1;
    }
    if (p->right) {  // pressed, and nothing came of it yet
        double until = (p->again > due ? p->again : due) + s->delay + CT_SLACK_MS;
        if (p->doubt && p->doubt + CT_LONG_MS > until) until = p->doubt + CT_LONG_MS;
        return now > until ? CtFailPress(p, p->first, "", now) : 0;
    }
    return now > due + p->tol.late ? CtFail(p, CTV_LATE, now - due, "", now) : 0;
}
