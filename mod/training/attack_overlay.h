// human 2026-12-20: "Attack names" overlay - pure logic (no game reads; tests/attack_overlay_test.c). Game side: attack_overlay_game.h.
// A live list on the right of the screen of the player's attacks as they happen, for viewers. One line per move:
//   - a move whose action row carries a skill word (martial art, Transformed Art, Deflect, Flux, Ninjutsu, stance switch skills ...) is listed
//     when it starts, under the game's own name (k_ao_skills, generated from the game files);
//   - any other move is listed the moment it opens a hit window (an attack, a whiff counts too), under the label of its row in the
//     weapon's move table (Bonhomme's labels, k_ao_lab_*), else "<weapon> move 0xID" - never blank.
// A martial art that runs over several action rows with the same name (Frost Moon: Earth = 0x63AC then 0x63E2) is one line.
// human 2026-12-20 (Switch Glaive Mid light showed "Switchglaive move 0x61CC"): Bonhomme labels the row where a press STARTS a move
// (0x61CB "Mid Quick 1", no hit window, ~100 ms), the overlay lists the row that opens the hit window (0x61CC). Some sheets label both,
// some only the first. A basic row with no label of its own is therefore named from its context (AoCtx, kept by AoRunNote):
//   1. lead-in: the action just before it (same weapon, no hit window, started <= AO_LEAD_MS earlier) has a Quick / Strong label -> that;
//   2. next step: the last listed basic move of the same weapon is row - 1, <= AO_STEP_MS earlier, labelled "<X> Quick|Strong N" ->
//      "<X> Quick|Strong N+1" (0x61CD after Mid Quick 1 = Mid Quick 2; 0x623A after Low Quick 1 = Low Quick 2);
//   3. follow-up: the action just before it was the last listed basic move (no idle in between, <= AO_FOLLOW_MS) -> the same move goes
//      on (plunge 0x0468 Aerial Strong -> 0x6271 -> 0x6273): no new line (AO_L_MERGE);
//   4. else "<weapon> move 0xID" as before.
#ifndef N3_ATTACK_OVERLAY_H
#define N3_ATTACK_OVERLAY_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "attack_overlay_names_gen.h"

#define AO_MAX 12           // lines kept (the panel shows [AttackOverlay] Lines of them, 4..12)
#define AO_NAME 44
#define AO_TAG 24
#define AO_MERGE_MS 900.0   // the same skill name again within this long of the last line = the same move
#define AO_ACT_NONE 0xFFFFFFFFu

#define AO_LEAD_MS 600.0
#define AO_STEP_MS 2500.0
#define AO_FOLLOW_MS 1500.0
enum { AO_L_BASIC = 0, AO_L_MA = AO_K_MA, AO_L_TA = AO_K_TA, AO_L_SKILL = AO_K_SKILL, AO_L_UNKNOWN = 9, AO_L_MERGE = 10 };
// one action run as the overlay saw it: row id (AO_ACT_NONE unread), weapon (-1 unknown) / own table, start (game ms), hit windows
typedef struct { uint32_t act, row; int w, inTable, hits, valid; double t0; } AoRun;
// naming context: the run before the current one, and the last listed basic move (its row, weapon, start and the name it got)
typedef struct { AoRun prev, cur; int lbValid, lbW; uint32_t lbRow, lbAct; double lbT0; char lbName[AO_NAME]; } AoCtx;
static inline void AoCtxReset(AoCtx* c) { memset(c, 0, sizeof *c); c->prev.act = c->cur.act = AO_ACT_NONE; c->prev.row = c->cur.row = AO_ACT_NONE; }
// Every tick: the current run's facts (a new act / start moves cur to prev). row = AO_ACT_NONE while not read yet.
static inline void AoRunNote(AoCtx* c, uint32_t act, double t0, uint32_t row, int w, int inTable, int hits) {
    if (!c->cur.valid || act != c->cur.act || t0 != c->cur.t0) {
        c->prev = c->cur;
        memset(&c->cur, 0, sizeof c->cur); c->cur.valid = 1; c->cur.act = act; c->cur.t0 = t0; c->cur.row = AO_ACT_NONE; c->cur.w = -1;
    }
    if (row != AO_ACT_NONE) { c->cur.row = row; c->cur.w = w; c->cur.inTable = inTable; }
    if (hits > c->cur.hits) c->cur.hits = hits;
}

typedef struct { char name[AO_NAME]; char tag[AO_TAG]; double t; int kind, count; uint32_t act; } AoLine;
typedef struct {
    AoLine l[AO_MAX]; int n;      // l[0] = the newest
    uint32_t runAct; double runT0; int runShown;
    uint32_t pushes;
} AoList;

static inline void AoReset(AoList* a) { memset(a, 0, sizeof *a); a->runAct = AO_ACT_NONE; a->runT0 = -1.0; }

static inline const AoSkillName* AoSkill(uint32_t word) {
    if (word == AO_ACT_NONE || (word >> 31)) return 0;
    const uint16_t id = (uint16_t)(word & 0xFFFFu);
    int lo = 0, hi = AO_SKILLS_N - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2; if (k_ao_skills[m].id == id) return &k_ao_skills[m]; if (k_ao_skills[m].id < id) lo = m + 1; else hi = m - 1; }
    return 0;
}
static inline const char* AoLabelIn(const AoLabel* t, int n, uint16_t id) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2; if (t[m].id == id) return t[m].name; if (t[m].id < id) lo = m + 1; else hi = m - 1; }
    return 0;
}
static inline int AoWeaponOfHash(uint32_t h) { for (int i = 0; i < AO_WEAPONS_N; ++i) if (k_ao_weapons[i].hash == h) return i; return -1; }
// The label of row id in weapon w's table (w = -1 unknown). inTable = the current row is in that weapon's own table; else the shared
// tables (sheathed, moving, seals) are looked at first; ids below 0x6000 are shared rows, the same in every table (Bonhomme's rule).
static inline const char* AoBasicLabel(int w, int inTable, uint16_t id) {
    const char* s = 0;
    if (w >= 0 && w < AO_WEAPONS_N && inTable) s = AoLabelIn(k_ao_weapons[w].lab, k_ao_weapons[w].n, id);
    for (int g = 0; !s && g < AO_GENERAL_N; ++g) s = AoLabelIn(k_ao_general[g].lab, k_ao_general[g].n, id);
    if (!s && w >= 0 && w < AO_WEAPONS_N && !inTable) s = AoLabelIn(k_ao_weapons[w].lab, k_ao_weapons[w].n, id);
    if (!s && id < 0x6000) s = AoLabelIn(k_ao_shared, AO_SHARED_N, id);  // was: any sheet's label (they disagree: 0x0468)
    return s;
}
static inline const char* AoWeaponName(int w) { return w >= 0 && w < AO_WEAPONS_N ? k_ao_weapons[w].name : ""; }

// Name one move. word = the action row's skill word (AO_ACT_NONE unreadable), rowId = its row id (u16 R+0x0C; AO_ACT_NONE unknown: the
// action id is used), w / inTable = the weapon table (see AoBasicLabel). Returns the line kind.
static inline int AoNameMove(uint32_t act, uint32_t word, uint32_t rowId, int w, int inTable, char* name, size_t nn, char* tag, size_t nt) {
    const AoSkillName* s = AoSkill(word);
    if (s) {
        snprintf(name, nn, "%s", s->name);
        snprintf(tag, nt, "%s", s->kind == AO_K_MA ? "Martial Art" : s->kind == AO_K_TA ? "Transformed" : "Skill");
        return s->kind;
    }
    const uint16_t id = (uint16_t)((rowId != AO_ACT_NONE ? rowId : act) & 0xFFFFu);
    const char* b = AoBasicLabel(w, inTable, id);
    snprintf(tag, nt, "%s", AoWeaponName(w));
    if (b) { snprintf(name, nn, "%s", b); return AO_L_BASIC; }
    if (w >= 0) snprintf(name, nn, "%s move 0x%04X", AoWeaponName(w), id);
    else snprintf(name, nn, "Move 0x%04X", id);
    return AO_L_UNKNOWN;
}
// "<X> Quick N" / "<X> Strong N" -> pieces (prefix up to and incl. Quick/Strong, N); 0 = not such a label
static inline int AoStepLabel(const char* s, char* pre, size_t np, int* n) {
    const char* q = strstr(s, "Quick "); const char* g = strstr(s, "Strong ");
    const char* k = q ? q : g; if (!k) return 0;
    const char* d = k + (q ? 6 : 7);
    if (*d < '1' || *d > '9') return 0;
    char* e; const long v = strtol(d, &e, 10); if (*e || v < 1 || v > 20) return 0;
    snprintf(pre, np, "%.*s", (int)(d - s), s); *n = (int)v; return 1;
}
static inline int AoIsStrike(const char* s) { return s && (strstr(s, "Quick") || strstr(s, "Strong") || strstr(s, "Aerial")); }
// AoNameMove plus the context rules (header comment). Returns AO_L_MERGE when the move continues the last line (no new line).
// human 2026-12-20 "when you land a burst counter, that should not show up at all, it's not a weapon specific move": universal actions
// that open a hit window are not listed either. Ids below 0x6000 are the rows every weapon shares (Bonhomme's rule): the burst counter
// (0x0447, the style meter's BurstCounterAct), grapples, parries, guard, dodge, style shift, gestures... - all universal; the one shared
// weapon attack kept is 0x0468 Aerial Strong. In a weapon's own table, a label naming a universal action (Ki Pulse, parry, grapple,
// guard, gesture, burst / block counter, sheathe, walk, idle, recovery, style shift / switch, flux, item) is dropped too unless it is
// a strike (Quick / Strong / Aerial). Moves with a skill name (martial arts, Fending Kick...) never come here: the game ties them to
// a weapon.
#define AO_BURST_CTR 0x0447u
static inline int AoUniversalLabel(const char* s) {
    static const char* const k[] = {"ki pulse", "parry", "grapple", "guard", "gesture", "burst counter", "block counter", "sheathe",
                                    "walk", "idle", "recovery", "style shift", "style switch", "styler switch", "flux", "item", "winded",
                                    "camera", "hit turn", "unsheathe", "draw weapon"};
    // human 2026-12-20 "why is it still showing dodges on the overlay for spear": a dodge / evade / roll / backstep / stance change /
    // weaponless row is never an attack, even when its label says Aerial ("aerial dodge") - checked before the strike rule. Spear's guard
    // dodges 0x6255..0x6258 (LB + A, after the guard-step rows 0x637C..0x637F) open a 0-frame window in the frame probe, so they passed
    // the hit-window gate. Attacks out of a roll / dodge keep their name ("roll atk", "back roll atk", "Toranosuke rolling heel").
    static const char* const nd[] = {"dodge", "evade", "roll", "backstep", "back step", "sidestep", "side step", "stance change",
                                     "no weapon", "not holding", "wep dis"};
    static const char* const ax[] = {"atk", "attack", "slash", "heel", "quick", "strong", "flash", "mist"};
    if (!s) return 0;
    char lo[AO_NAME]; size_t i = 0; for (; s[i] && i + 1 < sizeof lo; ++i) lo[i] = (char)((s[i] >= 'A' && s[i] <= 'Z') ? s[i] + 32 : s[i]); lo[i] = 0;
    for (size_t j = 0; j < sizeof nd / sizeof nd[0]; ++j) if (strstr(lo, nd[j])) {
        int keep = 0; for (size_t q = 0; q < sizeof ax / sizeof ax[0]; ++q) if (strstr(lo, ax[q])) keep = 1;
        if (!keep) return 1;
    }
    if (AoIsStrike(s)) return 0;
    for (size_t j = 0; j < sizeof k / sizeof k[0]; ++j) if (strstr(lo, k[j])) return 1;
    return 0;
}
static inline int AoUniversalRow(uint16_t id) { return id < 0x6000 && id != 0x0468; }
static inline int AoNameMoveCtx(const AoCtx* c, uint32_t act, uint32_t word, uint32_t rowId, int w, int inTable, double t0,
                                char* name, size_t nn, char* tag, size_t nt) {
    const int k = AoNameMove(act, word, rowId, w, inTable, name, nn, tag, nt);
    if (k == AO_L_BASIC || k == AO_L_UNKNOWN) {  // a universal action: not listed (kind AO_L_SKILL), and it ends a basic string
        const uint16_t uid = (uint16_t)((rowId != AO_ACT_NONE ? rowId : act) & 0xFFFFu);
        if (AoUniversalRow(uid) || (k == AO_L_BASIC && AoUniversalLabel(name))) {
            if (uid == AO_BURST_CTR) snprintf(name, nn, "Burst Counter");
            return AO_L_SKILL;
        }
    }
    if (k != AO_L_UNKNOWN || !c || w < 0) return k;
    const uint16_t id = (uint16_t)((rowId != AO_ACT_NONE ? rowId : act) & 0xFFFFu);
    const AoRun* p = &c->prev;
    if (p->valid && p->row != AO_ACT_NONE && p->w == w && p->hits == 0 && t0 - p->t0 >= 0 && t0 - p->t0 <= AO_LEAD_MS) {  // 1. lead-in
        const char* b = AoBasicLabel(p->w, p->inTable, (uint16_t)p->row);
        if (AoIsStrike(b)) { snprintf(name, nn, "%s", b); return AO_L_BASIC; }
    }
    if (c->lbValid && c->lbW == w && (uint16_t)(c->lbRow + 1) == id && t0 - c->lbT0 >= 0 && t0 - c->lbT0 <= AO_STEP_MS) {  // 2. next step
        char pre[AO_NAME]; int n;
        if (AoStepLabel(c->lbName, pre, sizeof pre, &n)) { snprintf(name, nn, "%s%d", pre, n + 1); return AO_L_BASIC; }
    }
    if (c->lbValid && p->valid && p->act == c->lbAct && p->t0 == c->lbT0 && t0 - c->lbT0 >= 0 && t0 - c->lbT0 <= AO_FOLLOW_MS)  // 3. follow-up
        { snprintf(name, nn, "%s", c->lbName); return AO_L_MERGE; }
    return k;
}
// human 2026-12-21 "it's still marking a High stance dodge with Spear (and maybe other weapons) as a displayed id move; universal Samurai
// dodges should not display anything": a dodge / guard-step opens its frame-probe window on its first frame (startup 0 f: Spear 0x6219
// 0x621A 0x621F 0x6255-0x6258 0x61DA, Axe 0x6260 0x6261 0x625E, 14 logged rows), while every weapon attack logged opens it 8 f or later
// (dash 8 f, Quick 1 ~10 f, dodge attacks 15-22 f). Martial arts / skills are never tested (their follow-up rows can open at frame 0).
// So a basic or unnamed NEW line whose first window opened within AO_DODGE_WIN_MS of the move start is a dodge: not listed, ends a
// basic string. A follow-up row of the last line (AO_L_MERGE: plunge landings) keeps merging.
#define AO_DODGE_WIN_MS 34.0  // two 60 fps frames
static inline int AoDodgeWindow(int kind, int hits, double firstWinMs) {
    return (kind == AO_L_BASIC || kind == AO_L_UNKNOWN) && hits > 0 && firstWinMs >= 0.0 && firstWinMs <= AO_DODGE_WIN_MS;
}
// human 2026-12-24 "for Spear, make sure dodge attacks do not show up in the attack overlay ... it happens with just their ids, only real
// spear attacks should show up": log 05:01-05:02 - Spear dodges (0x61D7 / 0x61E0 Mid, 0x6219 High, 0x6255 Low) were already hidden, but
// the attack out of each dodge was listed: 0x62AC "Dodge attack (Mid)" (Bonhomme label) and the bare ids 0x6321 (after a Mid or Low
// dodge, first window 18 f) and 0x63A4 (after a High dodge, 15 f). Two rules on the final name, any weapon:
//  - a basic line whose label names a dodge / evade / roll / backstep / sidestep is not listed, attack or not ("Dodge attack",
//    "Dodge Quick", "Roll atk", "Heaven Flash dodge"...); martial arts / skills are never tested (Vault Strike etc. stay).
//  - a move that only has a bare id ("Spear move 0x6321", "Move 0x...") is not listed: the overlay shows named weapon moves only.
// Hidden moves still end a basic string (AoNoteListed sees them as AO_L_SKILL) and are logged "[universal, not listed]".
static inline int AoDodgeLabel(const char* s) {
    static const char* const nd[] = {"dodge", "evade", "roll", "backstep", "back step", "sidestep", "side step"};
    if (!s) return 0;
    char lo[AO_NAME]; size_t i = 0; for (; s[i] && i + 1 < sizeof lo; ++i) lo[i] = (char)((s[i] >= 'A' && s[i] <= 'Z') ? s[i] + 32 : s[i]); lo[i] = 0;
    if (strstr(lo, "mumyo")) return 0;  // "Mumyo-ryu forward Quick = roll and slash": a weapon attack whose label mentions a roll
    for (size_t j = 0; j < sizeof nd / sizeof nd[0]; ++j) if (strstr(lo, nd[j])) return 1;
    return 0;
}
static inline int AoHiddenMove(int kind, const char* name) {
    return kind == AO_L_UNKNOWN || (kind == AO_L_BASIC && AoDodgeLabel(name));
}
// Remember a listed basic move (for rule 2 / 3). The follow-up rows of a merged move keep the move's first run as the anchor, but move the
// time and act on so a long plunge keeps merging.
static inline void AoNoteListed(AoCtx* c, int kind, uint32_t act, uint32_t row, int w, double t0, const char* name) {
    if (kind == AO_L_BASIC) { c->lbValid = 1; c->lbW = w; c->lbRow = row; c->lbAct = act; c->lbT0 = t0; snprintf(c->lbName, sizeof c->lbName, "%s", name); }
    else if (kind == AO_L_MERGE) { c->lbAct = act; c->lbT0 = t0; }
    else c->lbValid = 0;  // a martial art / skill / unknown move breaks a string
}
// human 2026-12-20 "this should be purely for normal weapon moves and martial arts": universal skills (Deflect, Flux, Ki Pulse,
// generic stance / Style Shift, Ninjutsu, Onmyo, soul cores: kind AO_L_SKILL after the generator's weapon-type split) are not listed;
// they still go through AoNoteListed, so they end a basic string like before. Transformed Arts are weapon martial arts and stay:
// set AO_SHOW_TA 0 to drop them too.
#define AO_SHOW_TA 1
static inline int AoListed(int kind) { return kind != AO_L_SKILL && (AO_SHOW_TA || kind != AO_L_TA); }
static inline void AoPush(AoList* a, const char* name, const char* tag, int kind, double t, uint32_t act) {
    if (a->n > 0 && kind != AO_L_BASIC && kind != AO_L_UNKNOWN && a->l[0].kind == kind && !strcmp(a->l[0].name, name) && t - a->l[0].t < AO_MERGE_MS) {
        a->l[0].t = t; a->l[0].act = act; return;  // the same martial art over its next action row
    }
    memmove(&a->l[1], &a->l[0], sizeof(AoLine) * (AO_MAX - 1));
    AoLine* l = &a->l[0];
    memset(l, 0, sizeof *l);
    snprintf(l->name, sizeof l->name, "%s", name); snprintf(l->tag, sizeof l->tag, "%s", tag);
    l->t = t; l->kind = kind; l->count = 1; l->act = act;
    if (a->n < AO_MAX) ++a->n;
    ++a->pushes;
}
// A follow-up row of the newest line (AO_L_MERGE): the line stays, its time moves on (it fades from the last row).
static inline void AoPushMerge(AoList* a, double t, uint32_t act) { if (a->n > 0) { a->l[0].t = t; a->l[0].act = act; ++a->l[0].count; } }
// One probe tick. act / t0 = the player's current action and its start (game ms), hits = hit windows it opened so far, t = game ms now.
// named = the move has a skill name (AoSkill(word) != 0), known when the run starts. Returns 1 when this tick should list the move
// (the caller names it with AoNameMove and calls AoPush); the run is then marked shown.
static inline int AoStep(AoList* a, uint32_t act, double t0, int hits, int named) {
    if (act == AO_ACT_NONE || act == 0xFFFF) return 0;
    if (act != a->runAct || t0 != a->runT0) { a->runAct = act; a->runT0 = t0; a->runShown = 0; }
    if (a->runShown) return 0;
    if (named || hits > 0) { a->runShown = 1; return 1; }
    return 0;
}
// Seconds a line stays; older lines fade (0..255 brightness factor for the panel).
static inline int AoFade(double age, double lifeMs) {
    if (age < 0) age = 0;
    if (age >= lifeMs) return 0;
    const double f = age < lifeMs * 0.5 ? 1.0 : 1.0 - (age - lifeMs * 0.5) / (lifeMs * 0.5);
    return (int)(f * 255.0 + 0.5);
}
#endif
