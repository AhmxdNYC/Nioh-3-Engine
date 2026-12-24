// user 2026-12-23 boss move list panel (Shift + M, [Practice] KeyMoveList; [Practice] MoveListPanel, default 0 = off). Pure logic,
// no game reads: the offline test (tests/move_list_panel_test.c) runs the very same code.
// Data:
//  - Nioh3Training_boss_moves.tsv (mod/shared/move_states.h, Pick a move to repeat): names, script column (1 = an attack the boss AI
//    starts, 2 = only in its later phase, 9 = never started -> not listed), seen counts per state, phase-change rows.
//  - Nioh3Training_boss_plans.tsv (optional, tools/re/boss_ai_scripts.py --plans, from the boss AI plan tables): per boss + move hits,
//    damage %, red (unblockable warning flag 0x2000), AI weight, recast (frames, /60 = s), distance min / max (game units, cm; -1 = none:
//    most plans have none), script state, boss name.
// Pages = the three boss states (Regular / Dark Realm / Low HP). A move's page: script 2 -> Low HP; seen moves go where MsOnly puts them
// (a move seen mostly in Dark Realm -> Dark Realm); else Regular. Rows sorted by AI weight (most picked first), then times seen, then id.
#pragma once
#include "move_states.h"

enum { MLP_PLAN_CAP = 4096, MLP_BOSS_CAP = 128, MLP_BOSSN = 40, MLP_ITEMS = 512, MLP_LINE = 160 };
typedef struct {
    uint32_t chr, id;
    uint16_t hits, dmg, weight, recast;
    int16_t dmin, dmax;
    uint8_t red, script;
} MlpPlan;
typedef struct { uint32_t chr; char name[MLP_BOSSN]; } MlpBoss;
typedef struct { int n, nb; MlpPlan p[MLP_PLAN_CAP]; MlpBoss b[MLP_BOSS_CAP]; } MlpPlans;
typedef struct { uint32_t id; int state; const MsRow* ms; const MlpPlan* pl; } MlpItem;
// view: page = state shown, top = first row shown, follow = page / scroll follow the boss (until a paging key is pressed)
typedef struct { int page, top, follow; } MlpView;

static inline const MlpPlan* MlpPlanFind(const MlpPlans* P, uint32_t chr, uint32_t id) {
    if (!P) return 0;
    for (int i = 0; i < P->n; ++i) if (P->p[i].chr == chr && P->p[i].id == id) return &P->p[i];
    return 0;
}
static inline const char* MlpBossName(const MlpPlans* P, uint32_t chr) {
    if (!P) return 0;
    for (int i = 0; i < P->nb; ++i) if (P->b[i].chr == chr) return P->b[i].name;
    return 0;
}
// one plans line (0 = header / bad line)
static inline int MlpParseLine(const char* s, MlpPlan* r, char* boss, size_t bossN) {
    memset(r, 0, sizeof *r);
    if (boss && bossN) boss[0] = 0;
    if (!s || !*s || *s == '#' || !strncmp(s, "chr", 3)) return 0;
    long v[10] = {0};
    const char* p = s; char* e = 0;
    for (int k = 0; k < 10; ++k) {
        v[k] = strtol(p, &e, 0);
        if (e == p) return 0;
        p = e;
        if (*p == '\t') ++p; else if (k < 9) return 0;
    }
    if (v[0] <= 0 || v[1] <= 0 || v[1] > 0xFFFF) return 0;
    r->chr = (uint32_t)v[0]; r->id = (uint32_t)v[1];
    r->hits = (uint16_t)(v[2] < 0 || v[2] > 999 ? 0 : v[2]); r->dmg = (uint16_t)(v[3] < 0 || v[3] > 60000 ? 0 : v[3]);
    r->red = v[4] ? 1 : 0;
    r->weight = (uint16_t)(v[5] < 0 || v[5] > 60000 ? 0 : v[5]); r->recast = (uint16_t)(v[6] < 0 || v[6] > 60000 ? 0 : v[6]);
    r->dmin = (int16_t)(v[7] < -1 || v[7] > 30000 ? -1 : v[7]); r->dmax = (int16_t)(v[8] < -1 || v[8] > 30000 ? -1 : v[8]);
    r->script = (uint8_t)(v[9] == MS_SCRIPT_LOW ? MS_SCRIPT_LOW : MS_SCRIPT_REG);
    if (boss && bossN && *p) {
        size_t i = 0;
        for (const char* q = p; *q && *q != '\r' && *q != '\n' && i + 1 < bossN; ++q) boss[i++] = *q == '\t' ? ' ' : *q;
        boss[i] = 0;
    }
    return 1;
}
static inline int MlpLoadText(MlpPlans* P, const char* text) {
    int n = 0;
    const char* p = text;
    while (p && *p) {
        const char* e = strchr(p, '\n');
        char line[512];
        size_t L = e ? (size_t)(e - p) : strlen(p);
        if (L >= sizeof line) L = sizeof line - 1;
        memcpy(line, p, L); line[L] = 0;
        MlpPlan r; char boss[MLP_BOSSN];
        if (MlpParseLine(line, &r, boss, sizeof boss) && P->n < MLP_PLAN_CAP && !MlpPlanFind(P, r.chr, r.id)) {
            P->p[P->n++] = r; ++n;
            if (boss[0] && !MlpBossName(P, r.chr) && P->nb < MLP_BOSS_CAP) { P->b[P->nb].chr = r.chr; snprintf(P->b[P->nb].name, MLP_BOSSN, "%s", boss); P->nb++; }
        }
        p = e ? e + 1 : 0;
    }
    return n;
}
// the page a move is listed on
static inline int MlpItemState(const MsRow* r, const MlpPlan* pl) {
    const int script = r && r->script ? r->script : pl ? pl->script : 0;
    if (script == MS_SCRIPT_LOW) return MS_LOW;
    if (r) { const int o = MsOnly(r); if (o == MS_DARK || o == MS_LOW) return o; }
    return MS_REG;
}
// is this move listed at all: never the moves the AI never starts (script 9) nor extra layers (phase 2); a boss with script data lists
// only scripted moves (+ its phase-change rows); a boss without lists every move seen
static inline int MlpListed(const MsRow* r, const MlpPlan* pl, int hasScript) {
    if (r && (r->script == MS_SCRIPT_UNUSED || r->phase == 2)) return 0;
    if (pl) return 1;
    if (!r) return 0;
    if (hasScript) return r->script == MS_SCRIPT_REG || r->script == MS_SCRIPT_LOW || r->phase == 1;
    return MsTotal(r) > 0;
}
static inline int MlpWeight(const MlpItem* a) { return a->pl ? a->pl->weight : 0; }
static inline uint32_t MlpSeen(const MlpItem* a) { return a->ms ? MsTotal(a->ms) : 0; }
static inline int MlpCmp(const MlpItem* a, const MlpItem* b) {
    if (MlpWeight(a) != MlpWeight(b)) return MlpWeight(a) > MlpWeight(b) ? -1 : 1;
    if (MlpSeen(a) != MlpSeen(b)) return MlpSeen(a) > MlpSeen(b) ? -1 : 1;
    return a->id < b->id ? -1 : a->id > b->id ? 1 : 0;
}
// the moves of boss chr on page `state` (any state < 0 = every page, in page order), sorted; returns the count
static inline int MlpBuild(const MsTable* t, const MlpPlans* P, uint32_t chr, int state, MlpItem* out, int cap) {
    int n = 0;
    int hasScript = (t && MsHasScript(t, chr)) || (P && MlpBossName(P, chr));
    if (!hasScript && P) for (int i = 0; i < P->n; ++i) if (P->p[i].chr == chr) { hasScript = 1; break; }
    if (t) for (int i = 0; i < t->n && n < cap; ++i) {
        const MsRow* r = &t->r[i];
        if (r->chr != chr) continue;
        const MlpPlan* pl = MlpPlanFind(P, chr, r->id);
        if (!MlpListed(r, pl, hasScript)) continue;
        const int s = MlpItemState(r, pl);
        if (state >= 0 && s != state) continue;
        out[n].id = r->id; out[n].state = s; out[n].ms = r; out[n].pl = pl; ++n;
    }
    if (P) for (int i = 0; i < P->n && n < cap; ++i) {  // plan rows the moves file does not hold yet
        const MlpPlan* pl = &P->p[i];
        if (pl->chr != chr || (t && MsFind(t, chr, pl->id) >= 0)) continue;
        const int s = MlpItemState(0, pl);
        if (state >= 0 && s != state) continue;
        out[n].id = pl->id; out[n].state = s; out[n].ms = 0; out[n].pl = pl; ++n;
    }
    for (int i = 1; i < n; ++i) {  // insertion sort (a few hundred rows at most); every page in page order when state < 0
        MlpItem x = out[i]; int j = i - 1;
        while (j >= 0 && (state < 0 && out[j].state != x.state ? out[j].state > x.state : MlpCmp(&out[j], &x) > 0)) { out[j + 1] = out[j]; --j; }
        out[j + 1] = x;
    }
    return n;
}
static inline int MlpCount(const MsTable* t, const MlpPlans* P, uint32_t chr, int state) {
    static MlpItem tmp[MLP_ITEMS];
    return MlpBuild(t, P, chr, state, tmp, MLP_ITEMS);
}
// the next page with moves after `page` (dir +1), wrapping; `page` itself when no other one has any
static inline int MlpNextPage(const int counts[MS_N], int page) {
    for (int k = 1; k <= MS_N; ++k) { const int p = (page + k) % MS_N; if (counts[p] > 0) return p; }
    return page;
}
// keep the current move (index cur, -1 = none) on screen while following; clamp top in every case
static inline void MlpClamp(MlpView* v, int n, int rows, int cur) {
    if (rows < 1) rows = 1;
    if (v->follow && cur >= 0) {
        if (cur < v->top) v->top = cur;
        if (cur >= v->top + rows) v->top = cur - rows + 1;
    }
    if (v->top > n - rows) v->top = n - rows;
    if (v->top < 0) v->top = 0;
}
static inline void MlpScroll(MlpView* v, int n, int rows, int dir) {
    v->follow = 0;
    v->top += dir * (rows > 1 ? rows - 1 : 1);
    MlpClamp(v, n, rows, -1);
}
static inline int MlpFind(const MlpItem* it, int n, uint32_t id) { for (int i = 0; i < n; ++i) if (it[i].id == id) return i; return -1; }
// the name to show: the file's name, else the plan facts ('3 hits'), else 'Move 0x....'
static inline void MlpName(const MlpItem* a, char* b, size_t n) {
    if (!n) return;
    if (a->ms && a->ms->name[0]) snprintf(b, n, "%s", a->ms->name);
    else if (a->pl && a->pl->hits) snprintf(b, n, "%u-hit attack", a->pl->hits);
    else snprintf(b, n, "Move 0x%04X", a->id);
}
// the facts column: "5 hits  RED  wt 450  cd 5.0 s  <6 m  seen 348" (parts left out when unknown)
static inline void MlpFacts(const MlpItem* a, char* b, size_t n) {
    if (!n) return;
    size_t o = 0; b[0] = 0;
#define MLP_ADD(...) do { if (o < n) { const int w_ = snprintf(b + o, n - o, __VA_ARGS__); if (w_ > 0) o += (size_t)w_; } } while (0)
    const MlpPlan* p = a->pl;
    if (p && p->hits) MLP_ADD("%s%u hit%s", o ? "  " : "", p->hits, p->hits == 1 ? "" : "s");
    if (p && p->red) MLP_ADD("%sRED", o ? "  " : "");
    if (p && p->weight) MLP_ADD("%swt %u", o ? "  " : "", p->weight);
    if (p && p->recast) MLP_ADD("%scd %.1f s", o ? "  " : "", p->recast / 60.0);
    if (p && (p->dmin >= 0 || p->dmax >= 0)) {
        if (p->dmin >= 0 && p->dmax >= 0) MLP_ADD("%s%.1f-%.1f m", o ? "  " : "", p->dmin / 100.0, p->dmax / 100.0);
        else if (p->dmax >= 0) MLP_ADD("%s<%.1f m", o ? "  " : "", p->dmax / 100.0);
        else MLP_ADD("%s>%.1f m", o ? "  " : "", p->dmin / 100.0);
    }
    if (a->ms && a->ms->phase == 1) MLP_ADD("%sphase change", o ? "  " : "");
    const uint32_t seen = MlpSeen(a);
    if (seen) MLP_ADD("%sseen %u", o ? "  " : "", seen);
#undef MLP_ADD
}
