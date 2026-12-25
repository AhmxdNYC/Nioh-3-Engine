// ct_rec_calc.h - the recorder: button presses and the moves the game made of them -> the steps of a trial (pure; tests/ct_calc_test.cpp).
// A step is a move that counts plus the press that caused it (CtRecCause): a second button is often pressed before the first one's move has begun, and then waits for its own. A move often runs over several actions (a start, a charge, the slash): an action
// without a new press goes on with the last step, and the step takes the best name among them.
#pragma once
#include "ct_trial_calc.h"

// How long a press may wait for its move. The game has no single buffer time: it keeps the last 16 changes of its inputs, and every follow-up move carries its own
// "pressed within the last N/60 seconds" in the game's data. This is the recorder's limit; the log says how long each press really waited.
#define CT_PRESS_MS 1000.0
#define CT_WAITING 4        // presses that wait for their moves
#define CT_REPEAT_MS 250.0  // a new press within this time of the same skill's last action is a press too many, not a new step
#define CT_IDLE_MS 4000.0   // no new step for this long = the combo is over
#define CT_EMPTY_MS 30000.0 // nothing at all: give up

// one action of the player, as the game started it
typedef struct { uint32_t act, skill; int row, weapon, stance, kind; const char* name; double t0; uint8_t cmd[3]; int ncmd; } CtMove;  // skill 0 = none; row = 16-bit row id; kind = AO_L_*; cmd = the inputs the game took for it, as far as they are known

enum { CT_RANK_NONE, CT_RANK_UNKNOWN, CT_RANK_COMMON, CT_RANK_BASIC, CT_RANK_SKILL, CT_RANK_ART };
static inline int CtHas(const char* lo, const char* const* k, int n) { for (int i = 0; i < n; ++i) if (strstr(lo, k[i])) return 1; return 0; }
// How much a move counts; CT_RANK_NONE = no step of its own (standing, running, guarding, being hit).
static inline int CtRank(const CtMove* m) {
    static const char* const step[] = {"dodge", "evade", "roll", "backstep", "back step", "sidestep", "side step", "stance change", "ki pulse", "parry", "deflect", "grapple",
                                       "burst counter", "style shift", "style switch", "styler switch", "flux", "mist", "jump, takeoff", "perfect"};
    static const char* const none[] = {"walk", "idle", "guard", "sheathe", "winded", "camera", "item", "gesture", "draw weapon", "lower weapon", "dissap", "recovery", "landing",
                                       "falling", "bend down", "no weapon", "not holding", "block", "wep dis", "move start", "move stop", "run stop", "turn while", "stutter", "hit turn"};
    char lo[AO_NAME]; size_t i = 0;
    for (; m->name[i] && i + 1 < sizeof lo; ++i) lo[i] = (char)(m->name[i] >= 'A' && m->name[i] <= 'Z' ? m->name[i] + 32 : m->name[i]);
    lo[i] = 0;
    if (const AoSkillName* k = m->skill ? AoSkill(m->skill) : 0) return k->kind == AO_K_SKILL ? CT_RANK_SKILL : CT_RANK_ART;  // a Flux that turns into Frost Moon is a Frost Moon
    if (m->kind == AO_L_UNKNOWN) return m->row >= 0x6000 ? CT_RANK_UNKNOWN : CT_RANK_NONE;
    if (m->kind == AO_L_BASIC || m->kind == AO_L_MERGE) {
        if (AoIsStrike(m->name)) return CT_RANK_BASIC;
        if (!strncmp(lo, "running", 7) && (!lo[7] || lo[7] == ' ') && (!lo[7] || lo[8] == '(')) return CT_RANK_NONE;
        if (!strcmp(lo, "turn") || !strncmp(lo, "turn toward", 11)) return CT_RANK_NONE;
        if (CtHas(lo, step, (int)(sizeof step / sizeof *step))) return CT_RANK_COMMON;
        return CtHas(lo, none, (int)(sizeof none / sizeof *none)) ? CT_RANK_NONE : CT_RANK_BASIC;
    }
    if (m->row == (int)AO_BURST_CTR || CtHas(lo, step, (int)(sizeof step / sizeof *step))) return CT_RANK_COMMON;  // AO_L_SKILL without a skill id: what every weapon can do
    return CT_RANK_NONE;
}

// What the press is called, from the game's own name of the move it made.
static inline int CtWordOf(const CtMove* m) {
    static const struct { const char* in; int w; } k[] = {{"ki pulse", CTW_PULSE}, {"flux", CTW_PULSE}, {"stance change", CTW_STANCE}, {"style shift", CTW_STYLE}, {"style switch", CTW_STYLE}, {"styler switch", CTW_STYLE},
        {"dodge", CTW_DODGE}, {"evade", CTW_DODGE}, {"roll", CTW_DODGE}, {"backstep", CTW_DODGE}, {"back step", CTW_DODGE}, {"sidestep", CTW_DODGE}, {"side step", CTW_DODGE},
        {"deflect", CTW_BLOCK}, {"parry", CTW_BLOCK}, {"jump, takeoff", CTW_JUMP}, {"quick", CTW_LIGHT}, {"strong", CTW_HEAVY}};
    char lo[AO_NAME]; size_t i = 0;
    if (m->skill || (m->kind != AO_L_BASIC && m->kind != AO_L_MERGE && m->kind != AO_L_SKILL)) return CTW_NONE;  // a skill's name says nothing about its button
    for (; m->name[i] && i + 1 < sizeof lo; ++i) lo[i] = (char)(m->name[i] >= 'A' && m->name[i] <= 'Z' ? m->name[i] + 32 : m->name[i]);
    lo[i] = 0;
    for (const auto& e : k) if (strstr(lo, e.in)) return e.w;
    return CTW_NONE;
}

typedef struct {
    CtTrial t;
    uint8_t word[256];      // what each input is called, as far as the moves said it
    CtPress p; int hasP;    // the newest press no move has used
    CtPress q[CT_WAITING]; uint8_t left[CT_WAITING]; int nq;  // all of them, the oldest first; left = pressed before the last step's move began, and not its button
    int missed, rest;       // a first move whose press was not seen: how often / nothing counts until he stands again
    int open, rank;         // the last step can still go on; how good its name is
    uint32_t skill;         // of the last action
    double lastPress, lastAct, lastT, began;  // press of the last step, start of the last action of it, the last thing that happened
    int down;               // the last step's button is still held
    int unused;             // presses no move came from
} CtRec;
enum { CTR_IGNORED, CTR_STEP, CTR_MORE, CTR_FULL, CTR_MISSED };

static inline void CtRecStart(CtRec* r, double now) { memset(r, 0, sizeof *r); r->t.weapon = -1; r->lastPress = -1e9; r->began = r->lastT = now; }
static inline void CtRecDrop(CtRec* r, int n) {  // the oldest n made no move
    for (int i = 0; i < n; ++i) if (i + 1 >= r->nq || r->q[i + 1].t - r->q[i].t > CT_CHORD_MS) ++r->unused;  // else: the same chord, one more button
    for (int i = n; i < r->nq; ++i) { r->q[i - n] = r->q[i]; r->left[i - n] = r->left[i]; }
    r->nq -= n; r->hasP = r->nq > 0;
}
static inline void CtRecUse(CtRec* r, int k) {  // q[k] has made its move: the older ones will not, the newer ones wait for theirs
    const CtPress u = r->q[k];
    CtRecDrop(r, k);
    --r->nq;
    for (int i = 0; i < r->nq; ++i) {
        CtPress* p = &r->q[i]; int n = 0;
        *p = r->q[i + 1]; r->left[i] = 1;
        for (int a = 0; a < p->nheld; ++a) if (!CtHasId(u.in, u.nin, p->held[a])) p->held[n++] = p->held[a];  // it was still down, but belongs to the move before
        p->nheld = n;
    }
    r->hasP = r->nq > 0;
    if (r->hasP) r->p = r->q[r->nq - 1];
}
static inline int CtSays(const CtRec* r, const CtPress* p) {  // CTW_*: what a press is called
    if (const int w = CtPressWord(p)) return w;
    for (int i = 0; i < p->nin; ++i) if (r->word[p->in[i]]) return r->word[p->in[i]];
    return CTW_NONE;
}
static inline int CtNot(const CtRec* r, const CtPress* p) {  // word = what the move is called: this cannot be its button
    if (CtOdd(p)) return 1;
    if ((p->word != CTW_LIGHT && p->word != CTW_HEAVY) || CtHasId(p->in, p->nin, p->word == CTW_HEAVY)) return 0;
    for (int i = 0; i < p->nin; ++i) if (r->word[p->in[i]] && r->word[p->in[i]] != p->word) return 1;
    return 0;
}
// Which of the waiting presses made this move, -1 = none. The move's name knows best (light or heavy, dodge ...), then the inputs the game says it took; else it is the
// newest one. One left over from the step before counts only with such a reason: the step before may just go on.
static inline int CtRecCause(const CtRec* r, const CtMove* m) {
    const int w = CtWordOf(m), was = r->t.n ? r->t.s[r->t.n - 1].press.word : 0;
    int odd = -1;
    if (w) for (int i = r->nq - 1; i >= 0; --i) if (m->t0 - r->q[i].t > -CT_CHORD_MS && CtSays(r, &r->q[i]) == w) return i;
    for (int i = r->nq - 1; i >= 0; --i) {
        CtPress p = r->q[i]; p.word = w;
        if (m->t0 - p.t <= -CT_CHORD_MS || CtNot(r, &p)) continue;
        for (int c = 0; c < m->ncmd; ++c) if (CtHasId(p.in, p.nin, m->cmd[c])) return i;
    }
    for (int i = r->nq - 1; i >= 0; --i) {
        CtPress p = r->q[i]; p.word = w;
        if (m->t0 - p.t <= -CT_CHORD_MS) continue;
        if (CtNot(r, &p)) { if (odd < 0 && !r->left[i] && CtOdd(&p)) odd = i; continue; }
        if (!r->left[i] || !r->open || (w && w != was && !CtSays(r, &p))) return i;
    }
    return r->open && w == was ? -1 : odd;  // a light attack, and only heavy was pressed: the light one before goes on; else it is a step CtStepsOk refuses
}
static inline void CtRecPress(CtRec* r, const CtPress* p) {
    if (r->nq == CT_WAITING) CtRecDrop(r, 1);
    r->q[r->nq] = *p; r->left[r->nq++] = 0;
    r->p = *p; r->hasP = 1;
}
static inline void CtRecHeld(CtRec* r, const CtAct* in, double now) {  // every frame: how long the last step's button stays down
    if (!r->down || !r->t.n) return;
    CtStep* s = &r->t.s[r->t.n - 1];
    for (int i = 0; i < s->press.nin; ++i) if (CtBit(in->cur, s->press.in[i]) && in->t[s->press.in[i]] <= s->press.t) return;
    s->hold = CtClampMs(now - s->press.t); r->down = 0;
}
static inline void CtTakeName(CtRec* r, CtStep* s, const CtMove* m, int rank) {
    s->act = m->act & 0xFFFF; s->skill = m->skill; snprintf(s->name, sizeof s->name, "%s", m->name); r->rank = rank;
    if (m->stance != CT_ST_NONE) s->stance = m->stance;
    if (!s->press.nin || s->press.word) return;
    if ((s->press.word = CtWordOf(m)) != 0 && !s->press.nheld) for (int i = 0; i < s->press.nin; ++i) if (s->press.in[i] > 1) r->word[s->press.in[i]] = (uint8_t)s->press.word;
}
static inline void CtAddAlso(CtStep* s, uint32_t act) {
    act &= 0xFFFF;
    if (act == s->act || s->nalso >= CT_ALSO) return;
    for (int i = 0; i < s->nalso; ++i) if (s->also[i] == act) return;
    s->also[s->nalso++] = (uint16_t)act;
}
static inline void CtDropAlso(CtStep* s, uint32_t act) {
    int k = 0;
    for (int i = 0; i < s->nalso; ++i) if (s->also[i] != act) s->also[k++] = s->also[i];
    s->nalso = k;
}
// The game started an action. Call it once per action, in order.
static inline int CtRecMove(CtRec* r, const CtMove* m) {
    const int rank = CtRank(m);
    CtStep* last = r->t.n ? &r->t.s[r->t.n - 1] : 0;
    int old = 0;
    while (old < r->nq && m->t0 - r->q[old].t > CT_PRESS_MS) ++old;
    if (old) CtRecDrop(r, old);
    if (rank == CT_RANK_NONE) { r->open = r->rest = 0; r->skill = 0; return CTR_IGNORED; }
    if (r->rest) return CTR_IGNORED;
    const int k = CtRecCause(r, m);
    int press = k >= 0;
    const CtPress by = press ? r->q[k] : CtPress();
    if (press && r->open && last && m->skill && m->skill == r->skill && (m->act & 0xFFFF) != last->act && by.t - r->lastAct < CT_REPEAT_MS) {
        int seen = 0;  // the same skill goes on while the button is hammered
        for (int i = 0; i < last->nalso; ++i) seen |= last->also[i] == (m->act & 0xFFFF);
        if (!seen) { press = 0; CtRecUse(r, k); }
    }
    if (!press && (r->open || rank < CT_RANK_BASIC)) {
        if (!r->open || !last) return CTR_IGNORED;
        if (rank > r->rank) {
            const uint32_t was = last->act;
            CtDropAlso(last, m->act & 0xFFFF);
            CtTakeName(r, last, m, rank);
            CtAddAlso(last, was);
        } else CtAddAlso(last, m->act);
        r->skill = m->skill; r->lastAct = r->lastT = m->t0;
        return CTR_MORE;
    }
    if (r->t.n >= CT_STEPS) return CTR_FULL;
    if (!last && !press) { ++r->missed; r->rest = 1; return CTR_MISSED; }  // a trial cannot begin without a button, nor in the middle of a combo
    CtStep* s = &r->t.s[r->t.n];
    memset(s, 0, sizeof *s);
    s->stance = CT_ST_NONE; s->weapon = m->weapon >= 0 ? m->weapon : r->t.weapon;
    if (press) { s->press = by; CtRecUse(r, k); } else s->press.t = m->t0;
    s->wait = r->t.n ? CtClampMs(s->press.t - r->lastPress) : 0;
    s->delay = press ? CtClampMs(m->t0 - by.t) : 0;
    CtTakeName(r, s, m, rank);
    if (r->t.weapon < 0) r->t.weapon = m->weapon;
    ++r->t.n;
    r->open = 1; r->down = press; r->skill = m->skill; r->lastPress = s->press.t; r->lastAct = r->lastT = m->t0;
    return CTR_STEP;
}
enum { CTE_NO, CTE_DONE, CTE_EMPTY };
static inline int CtRecOver(const CtRec* r, double now) {
    if (!r->t.n) return now - r->began > CT_EMPTY_MS ? CTE_EMPTY : CTE_NO;
    return !r->down && now - r->lastT > CT_IDLE_MS ? CTE_DONE : CTE_NO;
}
// The key that ends a recording can be a button of the game too (Shift + K, and Shift is the Ki Pulse on the keyboard): what it did is no step. t = its press.
static inline int CtRecDropKey(CtRec* r, double t) {
    if (!r->t.n || !r->t.s[r->t.n - 1].press.nin || r->t.s[r->t.n - 1].press.t != t) return 0;
    --r->t.n;
    return 1;
}
static inline void CtRecEnd(CtRec* r, const char* title) {
    for (int i = 0; i < r->t.n; ++i) if (r->t.s[i].weapon < 0) r->t.s[i].weapon = r->t.weapon;
    for (int i = 0; i < r->t.n; ++i)
        for (int k = 0; k < r->t.s[i].press.nin && !r->t.s[i].press.word; ++k) r->t.s[i].press.word = r->word[r->t.s[i].press.in[k]];
    for (int i = 0; i < r->t.n; ++i) r->t.s[i].press.word = CtPressWord(&r->t.s[i].press);
    snprintf(r->t.title, sizeof r->t.title, "%s", title);
}

// ---- which stance is which number: the game's rows carry a stance number, their labels say High, Mid or Low. Counted over one weapon's whole table, so
// the answer comes from the game itself; no clear answer = the stance is left out of the file.
typedef struct { int n[3][3]; } CtVotes;  // [number][CT_ST_LOW..HIGH]
static inline int CtLabelStance(const char* s) {  // exactly one of the words, as a word
    static const char* const w[3] = {"Low", "Mid", "High"};
    int found = CT_ST_NONE;
    for (int i = 0; s && i < 3; ++i) { const char* p = strstr(s, w[i]); if (!p) continue; if (found != CT_ST_NONE) return CT_ST_NONE; found = i; }
    return found;
}
static inline void CtVote(CtVotes* v, int number, int stance) { if (number >= 0 && number < 3 && stance >= 0 && stance < 3) ++v->n[number][stance]; }
static inline int CtVoted(const CtVotes* v, int map[3]) {  // 1 = map[number] = CT_ST_*
    int used = 0;
    for (int a = 0; a < 3; ++a) {
        int best = 0, sum = 0;
        for (int s = 0; s < 3; ++s) { sum += v->n[a][s]; if (v->n[a][s] > v->n[a][best]) best = s; }
        if (v->n[a][best] < 5 || v->n[a][best] * 5 < sum * 4 || used >> best & 1) return 0;
        used |= 1 << best; map[a] = best;
    }
    return 1;
}
