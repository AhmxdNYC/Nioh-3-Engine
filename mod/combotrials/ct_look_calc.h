// ct_look_calc.h - the settings' ranges, what the strip says, and how big it is for a window size (pure; tests/ct_calc_test.cpp).
#pragma once
#include "../common/overlay_place_calc.h"
#include "ct_cheer_calc.h"

typedef struct { const char* key; int def, lo, hi; } CtSpec;
enum { CTS_RECORD, CTS_SHIFT, CTS_STRICT, CTS_FREEZE, CTS_CHEER, CTS_SOUND, CTS_VOLUME, CTS_BACK, CTS_FILL, CTS_MODE, CTS_N };
static const CtSpec k_ct_spec[CTS_N] = {
    {"Record", 0, 0, 1},       // no menu row (Play a trial > Record a new trial, or the key): 1 in the ini starts one; the mod sets it back to 0 when it is over
    {"HotKeyShift", 1, 0, 1},
    {"Strict", CT_NORMAL, CT_EASY, CT_STRICT},
    {"Freeze", 1, 0, 1},       // the game stands still for a moment after a mistake
    {"Cheer", 1, 0, 1},        // a word of praise for each right step
    {"Sounds", 1, 0, 1},       // a tick for each right step, a low tone for a mistake, a tune for the whole trial
    {"SoundVolume", 35, 5, 100},
    {"BackToStart", 1, 0, 1},  // after a mistake: back to where the try began
    {"Refill", 1, 0, 1},       // Ki full and what was used up given back for each try
    {"Mode", 0, 0, 1},         // 0 = Full, 1 = One by one (ct_one_calc.h)
};
static inline int CtSetting(int i, int v) { return v < k_ct_spec[i].lo || v > k_ct_spec[i].hi ? k_ct_spec[i].def : v; }
// left edge and top of the list (common/OVERLAYS.md)
static const N3OvpSpec k_ct_place = {"ComboTrials", "", {N3OVP_SIZE_PX("Size", 22, N3OVP_BACK), N3OVP_AT("X", 20), N3OVP_AT("Y", 330), N3OVP_SEE("Opacity", 100)}};

#define CT_ROWS 8            // with these the strip ends above the item slots at the bottom left
#define CT_LINE 72
enum { CTM_NONE, CTM_NOW, CTM_DONE, CTM_FAIL, CTM_HOLD };        // the step to do now, done, went wrong, the game stands still for it
enum { CTN_NOTHING = -2, CTN_DASH = -1 };                        // instead of a time
typedef struct { CtBtn btn; int word, dir, press; } CtKeysOf;    // press 0 = no button belongs to it
typedef struct { CtKeysOf k, you; char name[AO_NAME]; int ms, youMs, mark, has; } CtRow;  // has: the player's side; 1 = his press, 2 = one that is no answer to this step (yet)
typedef struct { char head[CT_LINE], sub[CT_LINE], big[24], ms[16], mode[16]; int rec, play, bad, gold, n, first; double off; CtRow r[CT_ROWS + 1]; } CtView;
// head = the trial's name, sub = the line under it; big = praise or the mistake, ms = small behind it; mode = Full or One by one; rec = the red dot; play = with the player's side.
// first = number of r[0], which is off (0..1) of a row above the list's top; n = how many rows the list has room for.

// ---- the list glides: by time, and never more than one row behind
#define CT_GLIDE_MS 130.0
#define CT_BACK_MS 260.0
typedef struct { double pos, from, t0; int to, have; } CtScroll;
static inline int CtScrollTo(int step, int n, int rows) { const int hi = n > rows ? n - rows : 0, at = step - rows / 2; return at < 0 ? 0 : at > hi ? hi : at; }  // the step to do stays in the middle
static inline int CtScrollStep(CtScroll* s, int to, double now) {  // 1 = it has moved
    if (!s->have) { s->pos = s->to = to; s->have = 1; return 1; }
    if (to != s->to) { if (to > s->to && to - s->pos > 1) s->pos = to - 1; s->from = s->pos; s->to = to; s->t0 = now; }
    if (s->pos == s->to) return 0;
    const double u = (now - s->t0) / (s->to < s->from ? CT_BACK_MS : CT_GLIDE_MS);
    s->pos = u >= 1 ? s->to : u <= 0 ? s->from : s->from + (s->to - s->from) * u * (2 - u);
    return 1;
}

static inline CtKeysOf CtKeysFrom(const CtPress* p, const CtMap* map) { CtKeysOf k; k.btn = CtShow(map, p); k.word = CtPressWord(p); k.dir = p->dir; k.press = p->nin; return k; }
static inline void CtViewFrom(CtView* v, const CtTrial* t, const CtMap* map, double pos) {
    v->n = t->n < CT_ROWS ? t->n : CT_ROWS;
    const double hi = t->n - v->n;
    pos = pos < 0 ? 0 : pos > hi ? hi : pos;
    v->first = (int)pos; v->off = pos - v->first;
    for (int i = 0; i <= v->n && v->first + i < t->n; ++i) {
        const int k = v->first + i;
        CtRow* r = &v->r[i];
        r->k = CtKeysFrom(&t->s[k].press, map); r->mark = CTM_NONE; r->has = 0;
        r->ms = !k ? CTN_DASH : t->s[k].wait > 0 ? t->s[k].wait : CTN_NOTHING;  // a file without the time: nothing
        memcpy(r->name, t->s[k].name, sizeof r->name);
    }
}
static const char* const k_ct_stance_word[CT_ST_N] = {"Low", "Mid", "High", "Ninja"};
static inline int CtPlayRow(const CtPlay* p) { return p->phase == CTP_READY && p->told && p->redT ? p->told - 1 : p->step; }  // the row to look at
static inline void CtViewPlay(CtView* v, const CtPlay* p, const CtMap* map, int weapon, const char* cheer, double pos) {  // weapon = in hand, -1 = not known; cheer = the word of praise, null = none
    const CtTrial* t = p->t;
    memset(v, 0, sizeof *v);
    CtViewFrom(v, t, map, pos);
    const int bad = p->phase == CTP_FAIL ? p->step + 1 : p->told, red = p->phase == CTP_FAIL || p->redT ? bad : 0;  // the step that went wrong + 1
    for (int i = 0; i <= v->n && v->first + i < t->n; ++i) {
        const int k = v->first + i;
        CtRow* r = &v->r[i];
        r->mark = k + 1 == red ? CTM_FAIL : k < p->step ? CTM_DONE : k > p->step ? CTM_NONE : CTM_NOW;
        if ((r->mark == CTM_DONE || r->mark == CTM_FAIL) && p->youIs[k]) { r->has = 1; r->you = CtKeysFrom(&p->you[k], map); r->youMs = k ? p->youMs[k] : CTN_DASH; }
        if (r->mark == CTM_NOW && p->hasCur) {
            r->you = CtKeysFrom(&p->cur, map);
            r->has = CtShare(&p->cur, &t->s[k].press) ? 1 : 2;
            r->youMs = r->has == 2 ? CTN_NOTHING : k ? CtClampMs(p->cur.t - p->last) : CTN_DASH;
        }
    }
    v->play = 1;
    snprintf(v->head, sizeof v->head, "%s", t->title);
    const int st = t->s[0].stance;
    const char* const stance = st >= 0 && st < CT_ST_N ? k_ct_stance_word[st] : nullptr;
    if (p->phase == CTP_READY) {  // what keeps the player from starting stands there instead of the last mistake
        if (weapon >= 0 && weapon != t->s[0].weapon) { snprintf(v->sub, sizeof v->sub, "Take your weapon: %s", AoWeaponName(t->weapon)); return; }
        if (p->other >= 2 && stance) { snprintf(v->sub, sizeof v->sub, "You are in %s. Start in %s", k_ct_stance_word[p->other - 2], stance); return; }
        if (p->other) { snprintf(v->sub, sizeof v->sub, "Start with step 1: %s", t->s[0].name); return; }
    }
    if (p->phase == CTP_READY && !bad && stance) snprintf(v->sub, sizeof v->sub, "0 / %d, start in %s", t->n, stance);
    else if (p->phase == CTP_DONE && p->row > 1) snprintf(v->sub, sizeof v->sub, "%d / %d, %d in a row", t->n, t->n, p->row);
    else snprintf(v->sub, sizeof v->sub, "%d / %d", p->step, t->n);
    if (bad) {
        v->bad = 1;
        snprintf(v->big, sizeof v->big, "%s", k_ct_verdict[p->verdict]);
        if (p->ms && (p->verdict == CTV_EARLY || p->verdict == CTV_LATE)) snprintf(v->ms, sizeof v->ms, "%d ms", p->ms);
    } else if (p->phase == CTP_DONE) { v->gold = 1; snprintf(v->big, sizeof v->big, "%s", cheer ? cheer : "Done"); }
    else if (cheer) snprintf(v->big, sizeof v->big, "%s", cheer);
    if (!v->bad && v->big[0]) strcat(v->big, "!");
}

// How big everything is. The widths come from the trial itself (CtMeasure in ct_draw.h); until then w is the widest it can get.
typedef struct { int text, row, pad, icon, num, gh, top, cap, w, h, left; } CtLook;  // num = width of four digits, gh = their height, top = the header, cap = the line "ms Trial | You"; left = where the player's side begins
static inline CtLook CtLookFor(int fontPx, int size, int rows) {  // fontPx = BnGeom's, 22 at 1080p
    CtLook k;
    k.text = fontPx * size / 22 > 10 ? fontPx * size / 22 : 10;
    k.row = k.text * 3 / 2; k.pad = k.text * 4 / 10; k.icon = k.row * 8 / 10;  // the Input Display's sizes (common/button_shapes/input_row.h) at text 22 and 1080p
    k.gh = k.row * 45 / 100; k.num = k.gh * 4 * 83 / 100 + 1;
    k.top = k.text * 25 / 10; k.cap = k.text;
    k.w = k.left = k.text * 30;
    k.h = k.top + k.cap + k.row * rows;
    return k;
}
// ---- a free place, while the player has not chosen one: beside the panels that would cover the list. rect = x, y, w, h.
typedef struct { int x, y, w, h; } CtRect;
static inline int CtCovers(const CtRect* a, const CtRect* b) { return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h; }
static inline int CtHit(const CtRect* s, const CtRect* r, int n) { for (int i = 0; i < n; ++i) if (CtCovers(s, &r[i])) return i; return -1; }
static inline int CtFreeX(CtRect s, const CtRect* r, int n, int W, int gap) {  // s = the list at its usual place; the x to use. Right of what is there, in the left half at most; else as usual
    const int x = s.x;
    for (int k = 0, i; k <= n; ++k) {
        if ((i = CtHit(&s, r, n)) < 0) return s.x;
        s.x = r[i].x + r[i].w + gap;
        if (s.x + s.w > W * 6 / 10) break;
    }
    return x;
}
static inline void CtPlace(int W, int H, int xPm, int yPm, const CtLook* k, int* x, int* y) {  // stays inside the window
    const BnGeo g = BnGeom(W, H, xPm, yPm);
    *x = g.x + k->w > W ? (W - k->w > 0 ? W - k->w : 0) : g.x;
    *y = g.top + k->h > H ? (H - k->h > 0 ? H - k->h : 0) : g.top;
}
