// an_list_calc.h - the list of moves on screen: when a move gets its line, how long it stays (pure; tests/an_calc_test.c).
// A move with a skill name is listed when it starts, any other move when it opens a hit window (a miss counts too). A martial art that
// runs over several actions with the same name is one line.
#ifndef N3_AN_LIST_CALC_H
#define N3_AN_LIST_CALC_H
#include "../common/move_names/an_name_calc.h"

#define AO_MAX 12            // lines kept
#define AO_MERGE_MS 900.0    // the same skill name again within this long = the same move
typedef struct { char name[AO_NAME]; double t; int kind, count; uint32_t act; } AoLine;
typedef struct { AoLine l[AO_MAX]; int n; uint32_t runAct; double runT0; int runShown; } AoList;  // l[0] = the newest

static inline void AoReset(AoList* a) { memset(a, 0, sizeof *a); a->runAct = AO_ACT_NONE; a->runT0 = -1.0; }
static inline void AoPush(AoList* a, const char* name, int kind, double t, uint32_t act) {
    if (a->n > 0 && kind != AO_L_BASIC && kind != AO_L_UNKNOWN && a->l[0].kind == kind && !strcmp(a->l[0].name, name) && t - a->l[0].t < AO_MERGE_MS) {
        a->l[0].t = t; a->l[0].act = act;
        return;
    }
    memmove(&a->l[1], &a->l[0], sizeof(AoLine) * (AO_MAX - 1));
    AoLine* l = &a->l[0];
    memset(l, 0, sizeof *l);
    snprintf(l->name, sizeof l->name, "%s", name);
    l->t = t; l->kind = kind; l->count = 1; l->act = act;
    if (a->n < AO_MAX) ++a->n;
}
// AO_L_MERGE: the line stays, its time moves on
static inline void AoPushMerge(AoList* a, double t, uint32_t act) { if (a->n > 0) { a->l[0].t = t; a->l[0].act = act; ++a->l[0].count; } }
// One frame: the current action, its start, the hit windows it opened, named = it has a skill name. 1 = list it now (once per action).
static inline int AoStep(AoList* a, uint32_t act, double t0, int hits, int named) {
    if (act == AO_ACT_NONE || act == 0xFFFF) return 0;
    if (act != a->runAct || t0 != a->runT0) { a->runAct = act; a->runT0 = t0; a->runShown = 0; }
    if (a->runShown || !(named || hits > 0)) return 0;
    return a->runShown = 1;
}
// 255 for the first half of a line's life, then down to 0
static inline int AoFade(double age, double lifeMs) {
    if (age < 0) age = 0;
    if (age >= lifeMs) return 0;
    return (int)((age < lifeMs * 0.5 ? 1.0 : 1.0 - (age - lifeMs * 0.5) / (lifeMs * 0.5)) * 255.0 + 0.5);
}
static inline int AoAlive(const AoList* a, double now, int lines, double lifeMs) {
    int n = 0;
    for (int i = 0; i < a->n && i < lines; ++i) n += AoFade(now - a->l[i].t, lifeMs) > 0;
    return n;
}
#define AO_IN_MS 180.0  // slide-in of a new line
static inline int AoAnimating(const AoList* a, double now) { return a->n && now - a->l[0].t >= 0 && now - a->l[0].t < AO_IN_MS + 40.0; }
#endif
