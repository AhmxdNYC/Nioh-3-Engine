// ew_pages_calc.h - text rules of the Extra Weapons "Weapon slots" page (extraweapons/ew_pages.h, a Page Provider drawn in the
// Extra Weapons' own tab). Same texts as 2.0.27's Boss Rematch page and EngineFix's 2.0.28 modextras_calc.h they replace. Pure C.
// Tests: extraweapons/tests/ew_pages_test.c.
#ifndef N3_EW_PAGES_CALC_H
#define N3_EW_PAGES_CALC_H
#include <stdio.h>
#include <string.h>
#include "extra_weapons_calc.h"  // EwSnap, EW_ST_*, EwStyleName (the Extra Weapons snapshot ABI)

// The bag number is added when you own two of the same weapon ("Odachi #12")
static inline void EwpPickName(const EwSnap* s, int style, uint32_t idx, uint16_t id, const char* name, char* out, size_t n) {
    int same = 0, i;
    if (!id) { snprintf(out, n, "(empty)"); return; }
    snprintf(out, n, "%s", name && name[0] ? name : "");
    if (!out[0]) snprintf(out, n, "Weapon %X", (unsigned)id);
    if (idx == EW_NONE) return;
    for (i = 0; i < s->nown[style] && i < EW_MAXOWN; ++i) same += s->ownId[style][i] == id;
    if (same > 1) { const size_t l = strlen(out); snprintf(out + l, l < n ? n - l : 0, " #%u", (unsigned)idx); }
}
static inline uint16_t EwpOwnId(const EwSnap* s, int style, uint32_t idx) {
    int i;
    for (i = 0; i < s->nown[style] && i < EW_MAXOWN; ++i)
        if (s->own[style][i] == idx) return s->ownId[style][i];
    return 0;
}
// The style a page shows first: the one you play now (0 Samurai, 1 Ninja), else Samurai
static inline int EwpFirstStyle(const EwSnap* s) { return s->ok && (s->style == 0 || s->style == 1) ? s->style : 0; }
// State tag after a ring position's weapon
static inline void EwpTag(const EwSnap* s, int style, int p, char* out, size_t n) {
    const uint32_t idx = s->ringIdx[style][p];
    const uint8_t st = s->ringState[style][p];
    out[0] = 0;
    if (st == EW_ST_MISSING) snprintf(out, n, "  (not in your inventory)");
    else if (st == EW_ST_BAD) snprintf(out, n, "  (not a %s weapon)", EwStyleName(style));
    else if (st == EW_ST_SKIP) snprintf(out, n, "  (could not be equipped: pick again)");
    else if (st == EW_ST_OK && s->style == style && s->active >= 0 && s->active < 2 && s->nat[style][s->active] == idx) snprintf(out, n, "  (in your hands)");
    else if (st == EW_ST_OK && (s->nat[style][0] == idx || s->nat[style][1] == idx)) snprintf(out, n, "  (in a game slot)");
}
// The value column of a ring position row. name = that weapon's resolved name (EwpPickName).
static inline void EwpPosValue(const EwSnap* s, int style, int p, const char* name, char* out, size_t n) {
    char tag[48];
    const int empty = s->ringState[style][p] == EW_ST_EMPTY;
    EwpTag(s, style, p, tag, sizeof tag);
    snprintf(out, n, "%s%s", empty ? (p < 2 ? "(seen when ON)" : "(empty)") : name, tag);
}
#endif
