// ct_one_calc.h - "One by one": which presses the game gets while a trial is played step by step, and when it stands still (pure; tests/ct_one_test.cpp).
// A wrong press never reaches the game: the character would be in the wrong move already, and nothing could follow. It is said at once; the game stands still when the
// step is due (at once if it is due already), so that the right press comes at the right time. When nothing has come shortly after that, it stands still, too,
// while the game still takes the move: the recording's own time counts, plus CT_ONE_LATE_MS, less for quick steps, and never past the end of the game's window (ct_one.h
// reads it). Measured with Dual Swords, ms after the press before: Low Quick 1 ends at frame 35 = 583 ms, a press at 571 made Low Quick 2, one at 635 did not;
// Low Quick 2 ends at frame 33 = 550 ms, a press at 543 made Low Quick 3, one at 556 made nothing and then Low Quick 1.
// While it stands still the game's input does not run (seen in its logs: the press that ended a standstill came one running frame later), so the mod's thread looks at
// the hand itself (CtOneHand), lets time run, and the first look of the game at the buttons decides (CtOneFilter).
#pragma once
#include "ct_look_calc.h"

#ifndef CT_ONE_MS            // a test does not wait that long
#define CT_ONE_MS 10000      // it stands still this long at most for one step, in real time
#endif
#define CT_ONE_GIVE_MS 50.0  // a right press that was let go before time ran again is down this long
#define CT_ONE_LATE_MS 33.0  // so much later than recorded, a tenth of the step's time at most; the press itself comes one or two frames after it
#define CT_ONE_WIN_MS 4.0    // and this long before the window ends the press must be there
enum { CTO1_FREE, CTO1_WRONG, CTO1_HELD, CTO1_GO };  // WRONG = said, stands still when the step is due; GO = time runs again, the next look at the buttons decides
typedef struct {
    int state, step, given;               // step = the one the rest is about; given = its right press came after a standstill: from here the move decides
    int verdict;                          // CTV_*: what is said about it
    double until;                         // of give, game time
    double seen;                          // the last frame's game time
    uint64_t was[4], block[4], give[4];   // down at the last look / kept from the game until they are let go / the inputs of the button that ended the standstill
    uint64_t redo[4];                     // these count as pressed anew, also when they were down all the time as far as the game knows
    uint64_t heldAt;                      // real time, 0 = it has not stood still for this step
    CtPress bad; int hasBad;              // the press that was kept back, for the strip
    int helped;                           // how often it stood still
} CtOne;

static inline int CtOneActs(int id) { return CtActs(id) || id == 3 || id == 23; }  // and the Ki Pulse, which is not on the game's list
// The step a button is wanted for (one that comes by itself is no such step), and when: -1 = none is left.
static inline int CtOneStep(const CtPlay* p, double* due) {
    double at = p->last;
    for (int k = p->step; k < p->t->n; ++k) { at += p->t->s[k].wait; if (!CtOptional(&p->t->s[k])) { *due = at; return k; } }
    return -1;
}
static inline int CtOnePending(const CtPlay* p, int k) { return p->right || (k > p->step && p->hasP && p->p.t > p->last && CtShare(&p->p, &p->t->s[k].press)); }
static inline double CtOneUntil(const CtPlay* p, int k, double due) {  // it stands still then, at the latest; < 0 = not at all
    const double tenth = (due - p->last) / 10, late = tenth < CT_ONE_LATE_MS ? tenth : CT_ONE_LATE_MS;
    if (!CtOnePending(p, k)) return due + late;
    // Pressed already. On time: its move comes, or it is a mistake as in Full; a standstill after that would be too late for another press. Early: the game may have
    // thrown it away, and that is certain when the move has not come by the time it came in the recording.
    if ((p->right ? p->again : p->p.t) - due >= -CT_SAME_MS || p->doubt) return -1;
    const double came = p->t->s[k].delay + 10;
    return due + (came > late ? came : late);
}
static inline void CtOneClear(CtOne* o) { o->state = CTO1_FREE; o->given = o->hasBad = 0; o->heldAt = 0; o->until = 0; memset(o->give, 0, sizeof o->give); memset(o->redo, 0, sizeof o->redo); }  // what is kept back stays so until it is let go
static inline void CtOneSee(CtOne* o, const CtPlay* p) { if (p->phase != CTP_RUN || o->step != p->step) { CtOneClear(o); o->step = p->step; } }  // another step: nothing is left of the last one

// The game looks at its buttons: real = what is down. out = what it gets. 1 = a press was kept back that the strip and the sound tell about.
static inline int CtOneFilter(CtOne* o, const CtPlay* p, const uint64_t real[4], double now, uint64_t out[4]) {
    uint64_t in[4], neu[4];
    int tell = 0;
    double due = 0;
    CtOneSee(o, p);
    if (o->state == CTO1_GO) {
        o->state = CTO1_FREE; o->until = now + CT_ONE_GIVE_MS;
        for (int w = 0; w < 4; ++w) { o->was[w] &= ~o->redo[w]; o->block[w] &= ~o->redo[w]; o->redo[w] = 0; }
    }
    for (int w = 0; w < 4; ++w) {
        if (now >= o->until) o->give[w] = 0;
        in[w] = real[w] | o->give[w];
        o->block[w] &= in[w]; neu[w] = in[w] & ~o->was[w]; o->was[w] = in[w];
    }
    const int k = p->phase == CTP_RUN ? CtOneStep(p, &due) : -1;
    CtPress q; memset(&q, 0, sizeof q); q.t = now;
    for (int id = 0; id < 256 && q.nin < CT_IDS; ++id) if (CtBit(neu, id) && CtOneActs(id)) q.in[q.nin++] = (uint8_t)id;
    if (k >= 0 && q.nin) {
        const CtStep* s = &p->t->s[k];
        const double off = now - due;
        int chord = 0, with = !s->press.nheld;
        for (int i = 0; i < s->press.nheld; ++i) { chord |= CtHasId(q.in, q.nin, s->press.held[i]); with |= CtBit(in, s->press.held[i]); }
        const int right = with && CtShare(&q, &s->press), before = p->step && now - p->last < CT_REPEAT_MS && off < -p->tol.early && CtShare(&q, &p->t->s[p->step - 1].press);
        if (o->state == CTO1_HELD) { for (int w = 0; w < 4; ++w) o->block[w] |= neu[w]; }  // time does not run: the mod's thread decides
        else if (CtPlayNext(p, &q)) {}  // the next step's button, a little before this one's move: the game keeps it
        else if (right && (off >= -p->tol.early || before)) { if (o->heldAt) o->given = 1; }
        else if (right || !chord) {
            for (int id = 0; id < 256; ++id) if (CtBit(neu, id) && !CtWalks(id)) o->block[id >> 6] |= 1ull << (id & 63);
            if (!before) { tell = 1; o->bad = q; o->hasBad = 1; o->verdict = right ? CTV_EARLY : CTV_WRONG; o->state = CTO1_WRONG; }  // the last button hammered: not worth a word
        }
    }
    for (int w = 0; w < 4; ++w) out[w] = in[w] & ~o->block[w];
    return tell;
}
// When the window of the move that runs since t0 ends, in game time: it is at this frame now and takes the next one until frame end. 0 = not known.
static inline double CtOneEnd(double now, double t0, double frame, int end) {
    const double ran = now - t0, rate = ran > 0 ? frame / ran : 0;  // faster with some effects
    return end > 0 && ran >= 50 && rate > .02 && rate < .2 ? now + (end - frame) / rate : 0;
}
// Every frame. end = CtOneEnd. 1 = stand still now.
static inline int CtOneTime(CtOne* o, const CtPlay* p, double now, double end = 0) {
    double due = 0, frame = now - o->seen;
    o->seen = now;
    if (frame < 0 || frame > 34) frame = 0;
    CtOneSee(o, p);
    const int k = p->phase == CTP_RUN ? CtOneStep(p, &due) : -1;
    if (k < 0 || o->given || o->state == CTO1_HELD || o->state == CTO1_GO) return 0;
    const int pend = CtOnePending(p, k);
    const double until = o->state == CTO1_WRONG && !pend ? due : CtOneUntil(p, k, due);
    if (until < 0) return 0;
    // The press is there one frame after the standstill. A frame before the recorded time at the earliest; a window that ended before that is not the one this step needs.
    const double tick = frame > 0 ? frame : 17;
    const int last = end >= due && now >= due - tick - 1 && now + 2 * tick + CT_ONE_WIN_MS >= end;
    if (!last && (now < due || (now < until && now + frame <= until))) return 0;  // the next frame would be too late
    if (o->state != CTO1_WRONG) o->verdict = !pend ? CTV_LATE : p->first - due < -CT_SAME_MS ? CTV_EARLY : CTV_LATE;
    o->state = CTO1_HELD; ++o->helped;
    return 1;
}
// It stands still and the hand pressed this button: 1 = the right one, 0 = not, -1 = it is not known what the button does. down(code) = is this button down.
template <class F> static inline int CtOneHand(const CtPlay* p, const CtMap* m, uint16_t code, F down) {
    double due;
    const int k = CtOneStep(p, &due);
    if (k < 0) return -1;
    const CtPress* s = &p->t->s[k].press;
    int known = 0, hit = 0, ids = 0, with = !s->nheld;
    for (int i = 0; i < 256; ++i) ids |= m->votes[i] && m->code[i] == code;
    for (int i = 0; i < s->nin; ++i) if (m->votes[s->in[i]]) { known = 1; hit |= m->code[s->in[i]] == code; }
    for (int i = 0; i < s->nheld; ++i) with |= !m->votes[s->held[i]] || down(m->code[s->held[i]]);
    return hit ? with : ids && known ? 0 : -1;
}
static inline void CtOneGo(CtOne* o, const CtPlay* p, const CtMap* m, uint16_t code) {  // time is about to run again
    double due;
    const int k = CtOneStep(p, &due);
    int known = 0;
    for (int i = 0; i < 256; ++i) if (m->votes[i] && m->code[i] == code) { o->give[i >> 6] |= 1ull << (i & 63); known = 1; }
    memcpy(o->redo, o->give, sizeof o->redo);
    if (!known && k >= 0) for (int i = 0; i < p->t->s[k].press.nin; ++i) o->redo[p->t->s[k].press.in[i] >> 6] |= 1ull << (p->t->s[k].press.in[i] & 63);
    o->state = CTO1_GO;
}
static inline int CtOneLeft(const CtOne* o, uint64_t tick) { const uint64_t d = tick - o->heldAt; return !o->heldAt || d >= CT_ONE_MS ? 0 : (int)((CT_ONE_MS - d + 999) / 1000); }  // seconds
static inline void CtOneView(CtView* v, const CtOne* o, const CtPlay* p, const CtMap* map, uint64_t tick) {
    if (p->phase != CTP_RUN || o->step != p->step || (o->state != CTO1_WRONG && o->state != CTO1_HELD)) return;
    double due;
    const int k = CtOneStep(p, &due), i = k - v->first;
    if (k < 0) return;
    v->bad = 1; v->gold = 0; v->ms[0] = 0;
    snprintf(v->big, sizeof v->big, "%s", k_ct_verdict[o->verdict]);
    if (o->state == CTO1_HELD) {
        snprintf(v->sub, sizeof v->sub, "Now: %s", p->t->s[k].name);
        snprintf(v->ms, sizeof v->ms, "%d s", CtOneLeft(o, tick));
    }
    if (i < 0 || i > v->n) return;
    CtRow* r = &v->r[i];
    if (o->state == CTO1_HELD) r->mark = CTM_HOLD;
    if (o->hasBad) { r->has = 1; r->you = CtKeysFrom(&o->bad, map); r->youMs = CtClampMs(o->bad.t - p->last); }
}
