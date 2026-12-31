// an_name_calc.h - what a move is called and whether it is listed (pure; mod/attacknames/tests/an_calc_test.c). Rules by Zack7214 (public v2.0.28).
// A move whose row carries a skill word has the game's own name. Any other move is named by its row's label in the weapon's move table.
// The labels often sit on the row where a press STARTS a move, while the list shows the row that opens the hit window, so a basic row
// with no label of its own takes its name from what came before it (AoNameMoveCtx):
//   1. lead-in: the action just before it (same weapon, no hit window, started <= AO_LEAD_MS earlier) has a strike label -> that label;
//   2. next step: the last listed basic move of the weapon is row - 1, <= AO_STEP_MS earlier, "<X> Quick|Strong N" -> "... N+1";
//   3. follow-up: the action just before it was the last listed basic move, <= AO_FOLLOW_MS -> the same move goes on, no new line;
//   4. else "<weapon> move 0xID", never blank.
// Not listed: what every weapon can do (dodge, guard, parry, grapple, burst counter, Ki Pulse, walking, items, common skills).
#ifndef N3_AN_NAME_CALC_H
#define N3_AN_NAME_CALC_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "an_names_gen.h"

#define AO_NAME 44
#define AO_ACT_NONE 0xFFFFFFFFu
#define AO_LEAD_MS 600.0
#define AO_STEP_MS 2500.0
#define AO_FOLLOW_MS 1500.0
enum { AO_L_BASIC = 0, AO_L_MA = AO_K_MA, AO_L_TA = AO_K_TA, AO_L_SKILL = AO_K_SKILL, AO_L_UNKNOWN = 9, AO_L_MERGE = 10 };

// one action as the overlay saw it: action id, row id (AO_ACT_NONE = not read), weapon (-1 unknown), start (game ms), hit windows
typedef struct { uint32_t act, row; int w, inTable, hits, valid; double t0; } AoRun;
// the action before the current one, and the last listed basic move
typedef struct { AoRun prev, cur; int lbValid, lbW; uint32_t lbRow, lbAct; double lbT0; char lbName[AO_NAME]; } AoCtx;
static inline void AoCtxReset(AoCtx* c) { memset(c, 0, sizeof *c); c->prev.act = c->cur.act = AO_ACT_NONE; c->prev.row = c->cur.row = AO_ACT_NONE; }
// Every frame: the current action's facts. A new id or start moves cur to prev.
static inline void AoRunNote(AoCtx* c, uint32_t act, double t0, uint32_t row, int w, int inTable, int hits) {
    if (!c->cur.valid || act != c->cur.act || t0 != c->cur.t0) {
        c->prev = c->cur;
        memset(&c->cur, 0, sizeof c->cur); c->cur.valid = 1; c->cur.act = act; c->cur.t0 = t0; c->cur.row = AO_ACT_NONE; c->cur.w = -1;
    }
    if (row != AO_ACT_NONE) { c->cur.row = row; c->cur.w = w; c->cur.inTable = inTable; }
    if (hits > c->cur.hits) c->cur.hits = hits;
}

static inline const AoSkillName* AoSkill(uint32_t word) {
    if (word >> 31) return 0;
    const uint16_t id = (uint16_t)word;
    int lo = 0, hi = AO_SKILLS_N - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2; if (k_ao_skills[m].id == id) return &k_ao_skills[m]; if (k_ao_skills[m].id < id) lo = m + 1; else hi = m - 1; }
    return 0;
}
static inline const char* AoLabelIn(const AoLabel* t, int n, uint16_t id) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2; if (t[m].id == id) return t[m].name; if (t[m].id < id) lo = m + 1; else hi = m - 1; }
    return 0;
}
// The label of row id for weapon w (-1 unknown). inTable = the row is in that weapon's own table; else the shared tables come first.
// Ids below 0x6000 are the rows every weapon has.
static inline const char* AoBasicLabel(int w, int inTable, uint16_t id) {
    const int ok = w >= 0 && w < AO_WEAPONS_N;
    const char* s = ok && inTable ? AoLabelIn(k_ao_weapons[w].lab, k_ao_weapons[w].n, id) : 0;
    for (int g = 0; !s && g < AO_GENERAL_N; ++g) s = AoLabelIn(k_ao_general[g].lab, k_ao_general[g].n, id);
    if (!s && ok && !inTable) s = AoLabelIn(k_ao_weapons[w].lab, k_ao_weapons[w].n, id);
    if (!s && id < 0x6000) s = AoLabelIn(k_ao_shared, AO_SHARED_N, id);
    return s;
}
static inline const char* AoWeaponName(int w) { return w >= 0 && w < AO_WEAPONS_N ? k_ao_weapons[w].name : ""; }
static inline uint16_t AoIdOf(uint32_t act, uint32_t rowId) { return (uint16_t)(rowId != AO_ACT_NONE ? rowId : act); }

// The name without context. Returns the line kind.
static inline int AoNameMove(uint32_t act, uint32_t word, uint32_t rowId, int w, int inTable, char* name, size_t nn) {
    const AoSkillName* s = AoSkill(word);
    if (s) { snprintf(name, nn, "%s", s->name); return s->kind; }
    const uint16_t id = AoIdOf(act, rowId);
    const char* b = AoBasicLabel(w, inTable, id);
    if (b) { snprintf(name, nn, "%s", b); return AO_L_BASIC; }
    if (AoWeaponName(w)[0]) snprintf(name, nn, "%s move 0x%04X", AoWeaponName(w), id);
    else snprintf(name, nn, "Move 0x%04X", id);
    return AO_L_UNKNOWN;
}
// "<X> Quick N" / "<X> Strong N" -> the text up to N, and N. 0 = not such a label.
static inline int AoStepLabel(const char* s, char* pre, size_t np, int* n) {
    const char* q = strstr(s, "Quick "); const char* k = q ? q : strstr(s, "Strong ");
    if (!k) return 0;
    const char* d = k + (q ? 6 : 7);
    if (*d < '1' || *d > '9') return 0;
    char* e; const long v = strtol(d, &e, 10); if (*e || v > 20) return 0;
    snprintf(pre, np, "%.*s", (int)(d - s), s); *n = (int)v; return 1;
}
static inline int AoIsStrike(const char* s) { return s && (strstr(s, "Quick") || strstr(s, "Strong") || strstr(s, "Aerial")); }

// A label for something every weapon can do. A dodge word is checked first ("Aerial dodge"), but an attack out of a dodge keeps its name
// ("Roll atk"); then any strike is an attack; then the other universal words.
static inline int AoAnyWord(const char* lo, const char* const* k, int n) { for (int i = 0; i < n; ++i) if (strstr(lo, k[i])) return 1; return 0; }
static inline int AoUniversalLabel(const char* s) {
    static const char* const dodge[] = {"dodge", "evade", "roll", "backstep", "back step", "sidestep", "side step", "stance change",
                                        "no weapon", "not holding", "wep dis"};
    static const char* const attack[] = {"atk", "attack", "slash", "heel", "quick", "strong", "flash", "mist"};
    static const char* const other[] = {"ki pulse", "parry", "grapple", "guard", "gesture", "burst counter", "block counter", "sheathe",
                                        "walk", "idle", "recovery", "style shift", "style switch", "styler switch", "flux", "item", "winded",
                                        "camera", "hit turn", "unsheathe", "draw weapon"};
    char lo[AO_NAME]; size_t i = 0;
    if (!s) return 0;
    for (; s[i] && i + 1 < sizeof lo; ++i) lo[i] = (char)(s[i] >= 'A' && s[i] <= 'Z' ? s[i] + 32 : s[i]);
    lo[i] = 0;
    if (AoAnyWord(lo, dodge, (int)(sizeof dodge / sizeof *dodge)) && !AoAnyWord(lo, attack, (int)(sizeof attack / sizeof *attack))) return 1;
    return !AoIsStrike(s) && AoAnyWord(lo, other, (int)(sizeof other / sizeof *other));
}
#define AO_BURST_CTR 0x0447u
#define AO_AERIAL_STRONG 0x0468u  // the one attack among the rows every weapon has
static inline int AoUniversalRow(uint16_t id) { return id < 0x6000 && id != AO_AERIAL_STRONG; }

// The name with the rules above. AO_L_MERGE = the move goes on with the last line; AO_L_SKILL = universal, not listed.
static inline int AoNameMoveCtx(const AoCtx* c, uint32_t act, uint32_t word, uint32_t rowId, int w, int inTable, double t0, char* name, size_t nn) {
    const int k = AoNameMove(act, word, rowId, w, inTable, name, nn);
    const uint16_t id = AoIdOf(act, rowId);
    if ((k == AO_L_BASIC || k == AO_L_UNKNOWN) && (AoUniversalRow(id) || (k == AO_L_BASIC && AoUniversalLabel(name)))) {
        if (id == AO_BURST_CTR) snprintf(name, nn, "Burst Counter");
        return AO_L_SKILL;
    }
    if (k != AO_L_UNKNOWN || !c || w < 0) return k;
    const AoRun* p = &c->prev;
    if (p->valid && p->row != AO_ACT_NONE && p->w == w && p->hits == 0 && t0 - p->t0 >= 0 && t0 - p->t0 <= AO_LEAD_MS) {
        const char* b = AoBasicLabel(p->w, p->inTable, (uint16_t)p->row);
        if (AoIsStrike(b)) { snprintf(name, nn, "%s", b); return AO_L_BASIC; }
    }
    const double since = t0 - c->lbT0;
    if (c->lbValid && c->lbW == w && (uint16_t)(c->lbRow + 1) == id && since >= 0 && since <= AO_STEP_MS) {
        char pre[AO_NAME]; int n;
        if (AoStepLabel(c->lbName, pre, sizeof pre, &n)) { snprintf(name, nn, "%s%d", pre, n + 1); return AO_L_BASIC; }
    }
    if (c->lbValid && p->valid && p->act == c->lbAct && p->t0 == c->lbT0 && since >= 0 && since <= AO_FOLLOW_MS) {
        snprintf(name, nn, "%s", c->lbName);
        return AO_L_MERGE;
    }
    return k;
}
// A dodge opens its window on its first frame, every weapon attack 8 frames in or later: a basic or unnamed move whose first window opens
// within two 60 fps frames is a dodge the labels do not know. Never asked for martial arts: their follow-up rows can open at frame 0.
#define AO_DODGE_WIN_MS 34.0
static inline int AoDodgeWindow(int kind, int hits, double firstWinMs) {
    return (kind == AO_L_BASIC || kind == AO_L_UNKNOWN) && hits > 0 && firstWinMs >= 0.0 && firstWinMs <= AO_DODGE_WIN_MS;
}
// Remember a named move for rules 2 and 3. A follow-up moves the time on, so a long plunge keeps going; anything else ends a string.
static inline void AoNoteListed(AoCtx* c, int kind, uint32_t act, uint32_t row, int w, double t0, const char* name) {
    if (kind == AO_L_BASIC) { c->lbValid = 1; c->lbW = w; c->lbRow = row; c->lbAct = act; c->lbT0 = t0; snprintf(c->lbName, sizeof c->lbName, "%s", name); }
    else if (kind == AO_L_MERGE) { c->lbAct = act; c->lbT0 = t0; }
    else c->lbValid = 0;
}
// Attack Names lists real weapon attacks by name: no attack out of a dodge, no move without a name (Zack7214, public v2.0.29; with the spear every
// dodge attack showed up as a line). Skills are never asked: their own names may hold such a word. Combo Trials keeps these moves.
static inline int AoHiddenMove(int kind, const char* name) {
    static const char* const dodge[] = {"dodge", "evade", "roll", "backstep", "back step", "sidestep", "side step"};
    char lo[AO_NAME]; size_t i = 0;
    if (kind != AO_L_BASIC || !name) return kind == AO_L_UNKNOWN;
    for (; name[i] && i + 1 < sizeof lo; ++i) lo[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]);
    lo[i] = 0;
    return !strstr(lo, "mumyo") && AoAnyWord(lo, dodge, (int)(sizeof dodge / sizeof *dodge));  // "Mumyo-ryu ... = roll and slash" is a sword attack
}
static inline int AoListed(int kind) { return kind != AO_L_SKILL; }
#endif
