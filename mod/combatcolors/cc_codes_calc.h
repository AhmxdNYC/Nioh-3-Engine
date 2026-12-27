// cc_codes_calc.h - a look of Combat Colors: all its rows, as a share code (N3CC1-..., the Menu tool's service "codes": shared/abi/codes_abi.h) and as a line of
// Nioh3CombatColors_looks.txt, which is the same code. Not in it: the combo with Style Meter. Pure C; tests/cc_codes_test.c.
// CODES ARE OUT THERE: rows are known by their place in k_ccs, so NEW ONES ONLY AT THE END (tests/manifest_test.py holds the list and manifest.ini together), and k_ccs_prime
// and CcsWalk stay as they are; else the kind's version goes up and CcsWalk still reads version 1.
#ifndef N3_CC_CODES_CALC_H
#define N3_CC_CODES_CALC_H
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../common/color_calc.h"
#include "../shared/abi/codes_abi.h"
enum { CCS_TOGGLE, CCS_SLIDER, CCS_LIST, CCS_COLOR };
// section, key, label, kind, front = choices of the mod's own before the shared colours, Default=, Min=, Max=, Step= (a colour: Hue=), Items=
static const struct { const char *section, *key, *label; int kind, front, def, lo, hi, step; const char* items; } k_ccs[] = {
    {"KiColor", "Use", "Arts: my look", CCS_TOGGLE, 0, 1, 0, 1, 1, ""},
    {"KiColor", "Preset", "Arts colour", CCS_COLOR, 1, 0, 0, 0, 200, "Off (game's own)"},
    {"KiColor", "Size", "Arts size", CCS_SLIDER, 0, 100, 50, 200, 10, ""},
    {"KiColor", "Outline", "Arts outline", CCS_SLIDER, 0, 0, 0, 100, 5, ""},
    {"KiColor", "OutlineColor", "Arts outline colour", CCS_COLOR, 1, 0, 0, 0, 200, "White"},
    {"KiColor", "OutlineStrength", "Arts outline strength", CCS_SLIDER, 0, 100, 10, 100, 10, ""},
    {"KiPulse", "Use", "Ki Pulse: my look", CCS_TOGGLE, 0, 1, 0, 1, 1, ""},
    {"KiPulse", "Preset", "Ki Pulse colour", CCS_COLOR, 1, 0, 0, 0, 200, "Off (game's own)"},
    {"KiPulse", "Lasts", "Ki Pulse lasts", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"KiPulse", "Size", "Ki Pulse size", CCS_SLIDER, 0, 100, 50, 200, 10, ""},
    {"KiPulse", "Outline", "Ki Pulse outline", CCS_SLIDER, 0, 0, 0, 100, 5, ""},
    {"KiPulse", "OutlineColor", "Ki Pulse outline colour", CCS_COLOR, 1, 0, 0, 0, 200, "White"},
    {"KiPulse", "OutlineStrength", "Ki Pulse outline strength", CCS_SLIDER, 0, 100, 10, 100, 10, ""},
    {"PerfectKiPulse", "Use", "Perfect Ki Pulse: my look", CCS_TOGGLE, 0, 1, 0, 1, 1, ""},
    {"PerfectKiPulse", "Color", "Perfect Ki Pulse colour", CCS_COLOR, 2, 0, 0, 0, 45, "Same as Ki Pulse,Off (game's own)"},
    {"PerfectKiPulse", "Lasts", "Perfect Ki Pulse lasts", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"PerfectKiPulse", "Size", "Perfect Ki Pulse size", CCS_SLIDER, 0, 100, 50, 200, 10, ""},
    {"Shockwave", "Use", "Shockwave: my look", CCS_TOGGLE, 0, 1, 0, 1, 1, ""},
    {"Shockwave", "Preset", "Shockwave colour", CCS_COLOR, 1, 0, 0, 0, 200, "Off (game's own)"},
    {"Shockwave", "Lasts", "Shockwave lasts", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"Shockwave", "Size", "Shockwave size", CCS_SLIDER, 0, 100, 50, 200, 10, ""},
    {"Shockwave", "Outline", "Shockwave outline", CCS_SLIDER, 0, 0, 0, 100, 5, ""},
    {"Shockwave", "OutlineColor", "Shockwave outline colour", CCS_COLOR, 1, 0, 0, 0, 200, "White"},
    {"Shockwave", "OutlineStrength", "Shockwave outline strength", CCS_SLIDER, 0, 100, 10, 100, 10, ""},
    {"Slash", "Use", "Slash: my look", CCS_TOGGLE, 0, 1, 0, 1, 1, ""},
    {"SlashSamurai", "Preset", "Slash colour: Samurai", CCS_COLOR, 1, 0, 0, 0, 200, "Off (game's own)"},
    {"SlashSamurai", "Lasts", "Slash lasts: Samurai", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"SlashSamurai", "Thickness", "Slash thickness: Samurai", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"SlashSamurai", "Size", "Slash sparks and flashes: Samurai", CCS_SLIDER, 0, 100, 50, 200, 10, ""},
    {"SlashNinja", "Preset", "Slash colour: Ninja", CCS_COLOR, 1, 0, 0, 0, 200, "Off (game's own)"},
    {"SlashNinja", "Lasts", "Slash lasts: Ninja", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"SlashNinja", "Thickness", "Slash thickness: Ninja", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"SlashNinja", "Size", "Slash sparks and flashes: Ninja", CCS_SLIDER, 0, 100, 50, 200, 10, ""},
    {"Slash", "Outline", "Slash outline", CCS_SLIDER, 0, 0, 0, 100, 5, ""},
    {"Slash", "OutlineColor", "Slash outline colour", CCS_COLOR, 1, 0, 0, 0, 200, "White"},
    {"Slash", "OutlineStrength", "Slash outline strength", CCS_SLIDER, 0, 100, 10, 100, 10, ""},
    {"MartialArts", "Use", "Martial Arts: my look", CCS_TOGGLE, 0, 1, 0, 1, 1, ""},
    {"MartialArts", "Preset", "Martial Arts colour", CCS_COLOR, 1, 0, 0, 0, 200, "Off (game's own)"},
    {"MartialArts", "Lasts", "Martial Arts last", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"MartialArts", "Size", "Martial Arts size", CCS_SLIDER, 0, 100, 50, 200, 10, ""},
    {"MartialArts", "Thickness", "Martial Arts thickness", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"MartialArts", "Outline", "Martial Arts outline", CCS_SLIDER, 0, 0, 0, 100, 5, ""},
    {"MartialArts", "OutlineColor", "Martial Arts outline colour", CCS_COLOR, 1, 0, 0, 0, 200, "White"},
    {"MartialArts", "OutlineStrength", "Martial Arts outline strength", CCS_SLIDER, 0, 100, 10, 100, 10, ""},
    {"AfterImage", "Use", "After image: my look", CCS_TOGGLE, 0, 1, 0, 1, 1, ""},
    {"AfterImageSamurai", "Preset", "After image colour: Samurai", CCS_COLOR, 1, 0, 0, 0, 200, "Off (game's own)"},
    {"AfterImageSamurai", "Lasts", "After image lasts: Samurai", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"AfterImageNinja", "Preset", "After image colour: Ninja", CCS_COLOR, 1, 0, 0, 0, 200, "Off (game's own)"},
    {"AfterImageNinja", "Lasts", "After image lasts: Ninja", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"AfterImage", "Outline", "After image: only the outline", CCS_SLIDER, 0, 0, 0, 100, 10, ""},
    {"HandGlow", "Hand", "Hand glow", CCS_LIST, 0, 0, 0, 3, 1, "Off,Right hand,Left hand,Both hands"},
    {"HandGlow", "Preset", "Hand glow colour", CCS_COLOR, 1, 0, 0, 0, 200, "The game's own"},
    {"HandGlow", "Size", "Hand glow size", CCS_SLIDER, 0, 100, 50, 200, 10, ""},
    {"HandGlow", "Outline", "Hand glow outline", CCS_SLIDER, 0, 0, 0, 100, 5, ""},
    {"HandGlow", "OutlineColor", "Hand glow outline colour", CCS_COLOR, 1, 0, 0, 0, 200, "White"},
    {"HandGlow", "OutlineStrength", "Hand glow outline strength", CCS_SLIDER, 0, 100, 10, 100, 10, ""},
    {"Body", "Outline", "Edge light on", CCS_LIST, 0, 0, 0, 5, 1, "Off,Your weapon,You and your weapon,The boss,Your weapon and the boss,You and the boss"},
    {"Body", "Thickness", "Edge light thickness", CCS_SLIDER, 0, 50, 10, 100, 10, ""},
    {"Body", "YourColor", "Edge light colour: you", CCS_COLOR, 1, 0, 0, 0, 200, "White"},
    {"Body", "BossColor", "Edge light colour: the boss", CCS_COLOR, 1, 0, 0, 0, 200, "White"},
    {"GuardianSpirit", "Use", "Guardian Spirit attack: my look", CCS_TOGGLE, 0, 1, 0, 1, 1, ""},
    {"GuardianSpirit", "Preset", "Guardian Spirit attack colour", CCS_COLOR, 1, 0, 0, 0, 200, "Off (game's own)"},
    {"GuardianSpirit", "Lasts", "Guardian Spirit attack lasts", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"GuardianSpirit", "Size", "Guardian Spirit attack size", CCS_SLIDER, 0, 100, 50, 200, 10, ""},
    {"GuardianSpirit", "Thickness", "Guardian Spirit attack thickness", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"GuardianSpirit", "Outline", "Guardian Spirit attack outline", CCS_SLIDER, 0, 0, 0, 100, 5, ""},
    {"GuardianSpirit", "OutlineColor", "Guardian Spirit attack outline colour", CCS_COLOR, 1, 0, 0, 0, 200, "White"},
    {"GuardianSpirit", "OutlineStrength", "Guardian Spirit attack outline strength", CCS_SLIDER, 0, 100, 10, 100, 10, ""},
    {"Talisman", "Use", "Talisman: my look", CCS_TOGGLE, 0, 1, 0, 1, 1, ""},
    {"Talisman", "Preset", "Talisman colour", CCS_COLOR, 1, 0, 0, 0, 200, "Off (game's own)"},
    {"Talisman", "Size", "Talisman size", CCS_SLIDER, 0, 100, 50, 200, 10, ""},
    {"Talisman", "Thickness", "Talisman thickness", CCS_SLIDER, 0, 100, 50, 300, 10, ""},
    {"Talisman", "Outline", "Talisman outline", CCS_SLIDER, 0, 0, 0, 100, 5, ""},
    {"Talisman", "OutlineColor", "Talisman outline colour", CCS_COLOR, 1, 0, 0, 0, 200, "White"},
    {"Talisman", "OutlineStrength", "Talisman outline strength", CCS_SLIDER, 0, 100, 10, 100, 10, ""},
};
#define CCS_N ((int)(sizeof k_ccs / sizeof k_ccs[0]))
#define CCS_NAME 25   // with its end
#define CCS_LOOKS 32  // saved ones
typedef struct { char name[CCS_NAME]; int16_t v[sizeof k_ccs / sizeof k_ccs[0]], hue[sizeof k_ccs / sizeof k_ccs[0]], sat[sizeof k_ccs / sizeof k_ccs[0]], bri[sizeof k_ccs / sizeof k_ccs[0]]; int unknown; } CcsLook;
static const char k_ccs_prime[] = "My look\0Red and gold\0Blue fire\0White\0Purple night\0Samurai\0Ninja\0My look 2\0";
static const N3CodeKind kCcsKind = {(uint32_t)sizeof(N3CodeKind), 1, "CC", "Combat Colors", "Combat Colors > My looks and codes", k_ccs_prime, NULL};

static int CcsOwn(int i, int v) { return k_ccs[i].kind == CCS_COLOR && ColorKind(k_ccs[i].front, v) == COLOR_OWN; }  // it has the three sliders
static void CcsPlain(CcsLook* l) {  // all as it is without a pick
    memset(l, 0, sizeof *l);
    for (int i = 0; i < CCS_N; ++i) { l->v[i] = (int16_t)k_ccs[i].def; l->hue[i] = (int16_t)(k_ccs[i].kind == CCS_COLOR ? k_ccs[i].step : 0); l->sat[i] = COLOR_SAT; l->bri[i] = COLOR_BRI; }
}
static int CcsRowSame(const CcsLook* a, const CcsLook* b, int i) { return a->v[i] == b->v[i] && (!CcsOwn(i, a->v[i]) || (a->hue[i] == b->hue[i] && a->sat[i] == b->sat[i] && a->bri[i] == b->bri[i])); }
static int CcsDiff(const CcsLook* a, const CcsLook* b) { int n = 0; for (int i = 0; i < CCS_N; ++i) n += !CcsRowSame(a, b, i); return n; }
static int CcsOk(const CcsLook* l, int i) {
    const int v = l->v[i];
    if (k_ccs[i].kind != CCS_COLOR) return v >= k_ccs[i].lo && v <= k_ccs[i].hi;
    return v >= 0 && v < k_ccs[i].front + COLOR_COUNT && (!CcsOwn(i, v) || (l->hue[i] >= 0 && l->hue[i] <= 360 && l->sat[i] >= 0 && l->sat[i] <= 100 && l->bri[i] >= 0 && l->bri[i] <= 100));
}
enum { CCSF_N = 1, CCSF_HOW, CCSF_V, CCSF_HUE, CCSF_SAT, CCSF_BRI };
static int32_t CcsWalk(N3Coder* c, void* data) {
    CcsLook* l = (CcsLook*)data; CcsLook plain; int was = 0, last = 0;
    CcsPlain(&plain);
    if (c->reading) *l = plain;
    c->text(c, l->name, CCS_NAME);
    const int n = c->num(c, CCSF_N, CCS_N, 7, 0, 0);
    for (int i = 0; i < n && !c->bad; ++i) {  // the usual value, another one, another one with hue, saturation and brightness. A row of a newer version is read over
        const int known = i < CCS_N, how = c->num(c, CCSF_HOW, !known || CcsRowSame(l, &plain, i) ? 0 : CcsOwn(i, l->v[i]) ? 2 : 1, 2, (uint32_t)was, known ? (uint32_t)k_ccs[i].kind : 9u);
        was = how;
        if (!how) continue;
        if (how > 2) return 0;
        const int kind = known ? k_ccs[i].kind : 9, v = c->num(c, CCSF_V, known ? l->v[i] : 0, 10, (uint32_t)kind, (uint32_t)(kind == CCS_COLOR ? last : kind == CCS_SLIDER ? k_ccs[i].hi : i));
        int h = 0, s = 0, b = 0;
        if (kind == CCS_COLOR) last = v;
        if (how == 2) { h = c->num(c, CCSF_HUE, known ? l->hue[i] : 0, 9, 0, 0); s = c->num(c, CCSF_SAT, known ? l->sat[i] : 0, 7, 0, 0); b = c->num(c, CCSF_BRI, known ? l->bri[i] : 0, 7, 0, 0); }
        if (!c->reading) continue;
        if (!known || (kind == CCS_COLOR && v >= k_ccs[i].front + COLOR_COUNT)) { ++l->unknown; continue; }  // a row or a ready colour of a newer version: as it is without a pick
        l->v[i] = (int16_t)v;
        if (how == 2) { l->hue[i] = (int16_t)h; l->sat[i] = (int16_t)s; l->bri[i] = (int16_t)b; }
        if (!CcsOk(l, i) || (how == 2) != CcsOwn(i, v)) return 0;
    }
    return !c->bad;
}
// ---- for the page: "Red", "Off", "130 %", "Right hand"
static void CcsItem(const char* items, int i, char* out, size_t n) {
    const char* e; while (i-- > 0 && items) { items = strchr(items, ','); if (items) ++items; }
    e = items ? strchr(items, ',') : NULL; snprintf(out, n, "%.*s", items ? (int)(e ? e - items : (long long)strlen(items)) : 1, items ? items : "?");
}
static const char* CcsValue(const CcsLook* l, int i, char* out, size_t n) {
    const int v = l->v[i], kind = k_ccs[i].kind;
    if (kind == CCS_TOGGLE) snprintf(out, n, "%s", v ? "ON" : "OFF");
    else if (kind == CCS_SLIDER) snprintf(out, n, "%d %%", v);
    else if (kind == CCS_LIST || v < k_ccs[i].front) CcsItem(k_ccs[i].items, v, out, n);
    else if (CcsOwn(i, v)) snprintf(out, n, "Own %d / %d / %d", l->hue[i], l->sat[i], l->bri[i]);
    else snprintf(out, n, "%s", ColorName(k_ccs[i].front, v));
    return out;
}
static uint32_t CcsTint(const CcsLook* l, int i, uint32_t ms) {  // 0xBBGGRR to show the value in, bright enough to be read; 0 = no colour of its own
    if (k_ccs[i].kind != CCS_COLOR || l->v[i] < k_ccs[i].front) return 0;
    uint32_t w = ColorNow(ColorWord(k_ccs[i].front, l->v[i], l->hue[i], l->sat[i], l->bri[i] < 60 ? 60 : l->bri[i]), ms), c = ColorRgb(w, 0xFFFFFFFFu);
    return (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
}
// ---- the names: "My look", "My look (2)" ... The next free one among n
static int CcsTaken(const CcsLook* a, int n, const char* name, int but) { for (int i = 0; i < n; ++i) if (i != but && !_stricmp(a[i].name, name)) return 1; return 0; }
static void CcsName(const CcsLook* a, int n, int but, const char* want, char out[CCS_NAME]) {
    char s[CCS_NAME], t[CCS_NAME + 8]; size_t k;
    snprintf(s, sizeof s, "%s", want); k = strlen(s); while (k && s[k - 1] == ' ') s[--k] = 0;
    if (!k) snprintf(s, sizeof s, "My look");
    snprintf(out, CCS_NAME, "%s", s);
    for (int i = 2; CcsTaken(a, n, out, but); ++i) { const int m = snprintf(t, sizeof t, " (%d)", i); snprintf(out, CCS_NAME, "%.*s%s", CCS_NAME - 1 - m, s, t); }
}
#endif
