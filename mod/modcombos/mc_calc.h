// mc_calc.h - the rules of Mod Combos: which switch a combo gets, what its row says, its key in the ini. No Windows calls, no Core.
// Test: tests/mc_calc_test.c.
#ifndef MC_CALC_H
#define MC_CALC_H
#include <stdio.h>
#include <string.h>
#include "../shared/abi/combos_abi.h"

enum { MC_KEY = 68, MC_ROW = 112 };  // two names of 32 letters and the plus; a line of a page (pages_abi.h)

static inline int McLow(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static inline int McCmp(const char* a, const char* b) {
    while (*a && McLow(*a) == McLow(*b)) { ++a; ++b; }
    return McLow(*a) - McLow(*b);
}
// The key of a pair in the ini, the same whichever of the two mods declares the combo: "BossRush+Weather"
static inline void McKey(const char* a, const char* b, char out[MC_KEY]) {
    const int swap = McCmp(a, b) > 0;
    snprintf(out, MC_KEY, "%.32s+%.32s", swap ? b : a, swap ? a : b);
}
// What Core gets for one combo. This mod switched off is the same as not installed: every combo works.
static inline int McWant(int modOn, int all, int own) { return !modOn || (all && own); }

// A value read from an ini, forced into its range
static inline int McFit(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int McReady(const N3ComboInfo* c) { return c->mod_state == N3COMBO_ON && c->partner_state == N3COMBO_ON; }
static inline void McTell(int state, const char* name, char* out, int cap) {
    if (state == N3COMBO_MISSING) snprintf(out, (size_t)cap, "%s is not installed", name);
    else if (state == N3COMBO_OFF) snprintf(out, (size_t)cap, "Turn on %s", name);
    else if (state == N3COMBO_RESTART) snprintf(out, (size_t)cap, "%s starts with the next game start", name);
    else if (state == N3COMBO_BROKEN) snprintf(out, (size_t)cap, "%s did not start", name);
    else out[0] = 0;
}
// Why the combo cannot work now, "" = it can
static inline void McWhy(const N3ComboInfo* c, char* out, int cap) {
    if (c->mod_state == N3COMBO_OFF && c->partner_state == N3COMBO_OFF) { snprintf(out, (size_t)cap, "Turn on %s and %s", c->mod_shown, c->partner_shown); return; }
    McTell(c->mod_state, c->mod_shown, out, cap);
    // a mod that is not here comes first: turning the other one on would not help
    if (!out[0] || (c->mod_state != N3COMBO_MISSING && c->partner_state == N3COMBO_MISSING)) McTell(c->partner_state, c->partner_shown, out, cap);
}
// One line of the page: "Boss Rush + Weather <tab> random weather for each fight of a run  [ON]". With "All combos" off it says that instead, so no row looks active. A text that is too long loses its end, never the switch.
static inline void McRowText(const N3ComboInfo* c, int own, int all, char out[MC_ROW]) {
    const char* const sw = own ? "  [ON]" : "  [OFF]";
    char why[96];
    int n, room;
    McWhy(c, why, (int)sizeof why);
    n = snprintf(out, MC_ROW, "%.40s + %.40s\t", c->mod_shown, c->partner_shown);
    room = MC_ROW - 1 - n - (int)strlen(sw);
    snprintf(out + n, (size_t)(MC_ROW - n), "%.*s%s", room, why[0] ? why : all ? c->text : "All combos is off", sw);
}
// The value of a setting: "< 40 >", "< Small >"
static inline void McSettingText(const N3ComboSetting* s, int v, char* out, int cap) {
    if (s->kind == N3COMBO_SET_LIST) {
        const char* p = s->items;
        for (int i = 0; i < v; ++i) { p = strchr(p, ','); if (!p) break; ++p; }
        if (p) { const char* e = strchr(p, ','); snprintf(out, (size_t)cap, "< %.*s >", (int)(e ? e - p : (int)strlen(p)), p); return; }
    }
    snprintf(out, (size_t)cap, "< %d >", v);
}
// Left / Right (dir -1 / 1): a slider stops at its ends, a list goes round. A (0): the default. As every slider and list of the mod menu.
static inline int McSettingStep(const N3ComboSetting* s, int v, int dir) {
    if (!dir) return s->def;
    if (s->kind == N3COMBO_SET_LIST) return (v + dir + s->hi + 1) % (s->hi + 1);
    v += dir * s->step;
    return v < s->lo ? s->lo : v > s->hi ? s->hi : v;
}
#endif
