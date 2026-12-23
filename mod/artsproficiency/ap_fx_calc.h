// ap_fx_calc.h - Arts Proficiency ki colour: the colour math, the effect id list and the counts of the effect log. Pure C, no game, no
// Windows (tests/ap_fx_test.c).
// A particle's colour becomes "the picked hue and saturation at the particle's own brightness": its brightest channel stays, so the light
// and dark parts of the effect stay where the game drew them. The result put in again gives itself, so a particle whose colour the game
// does not write anew every frame does not drift. Brightness is an upper limit for the same reason.
#ifndef N3_AP_FX_CALC_H
#define N3_AP_FX_CALC_H
#include <stdint.h>
#include <stdlib.h>
// Packed colour (one 32-bit word, so the game's effect threads always read a whole one): bits 0..23 = B, G, R of the tint (brightest
// channel 255), 24..30 = brightness limit in percent, 31 = on. 0 = off.
#define APFX_ON 0x80000000u
enum { APFX_PRESETS = 10 };  // manifest.ini Items= of the Preset row, same order; 0 = the three sliders
static const struct { int16_t hue; uint8_t sat, bri; } k_apfx_preset[APFX_PRESETS] = {
    {0, 0, 0}, {0, 100, 100}, {25, 100, 100}, {45, 90, 100}, {120, 85, 100}, {185, 90, 100}, {220, 90, 100}, {275, 85, 100}, {325, 70, 100}, {0, 0, 100}};
static inline int ApFxClamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline uint32_t ApFxPack(int hue, int sat, int bri) {
    const int h = ((hue % 360) + 360) % 360, s = ApFxClamp(sat, 0, 100), v = ApFxClamp(bri, 0, 100);
    const int f = h % 60, lo = 255 - (255 * s + 50) / 100;                  // the darkest channel
    const int up = lo + ((255 - lo) * f + 30) / 60, down = lo + ((255 - lo) * (60 - f) + 30) / 60;
    int r = 255, g = lo, b = lo;
    switch (h / 60) {
        case 0: g = up; break;
        case 1: r = down; g = 255; break;
        case 2: r = lo; g = 255; b = up; break;
        case 3: r = lo; g = down; b = 255; break;
        case 4: r = up; b = 255; break;
        default: b = down; break;
    }
    return APFX_ON | (uint32_t)v << 24 | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}
static inline uint32_t ApFxChoice(int on, int preset, int hue, int sat, int bri) {
    if (!on) return 0;
    if (preset > 0 && preset < APFX_PRESETS) return ApFxPack(k_apfx_preset[preset].hue, k_apfx_preset[preset].sat, k_apfx_preset[preset].bri);
    return ApFxPack(hue, sat, bri);
}
// bgra: the particle's colour bytes in the game's order (B, G, R, A). Alpha stays.
static inline void ApFxBytes(uint32_t c, uint8_t* bgra) {
    int m = bgra[0] > bgra[1] ? bgra[0] : bgra[1];
    const int top = ((int)(c >> 24 & 127) * 255 + 50) / 100;
    if (bgra[2] > m) m = bgra[2];
    if (m > top) m = top;
    for (int i = 0; i < 3; ++i) bgra[i] = (uint8_t)(((int)(c >> (8 * i) & 255) * m + 127) / 255);
}
static inline int ApFxSane(const float* f) { return !f || (*f > -1e6f && *f < 1e6f); }  // false for NaN and infinity too
// The same for the effect's own float colour fields (0 = this effect has no such field). 100 percent = no limit: they may be above 1.
static inline void ApFxFloats(uint32_t c, float* r, float* g, float* b) {
    float m = 0.f; const int pct = (int)(c >> 24 & 127);
    if (!ApFxSane(r) || !ApFxSane(g) || !ApFxSane(b)) return;  // inf * 0 would hand the graphics card a NaN
    if (r && *r > m) m = *r;
    if (g && *g > m) m = *g;
    if (b && *b > m) m = *b;
    if (pct < 100 && m > (float)pct / 100.f) m = (float)pct / 100.f;
    if (r) *r = m * (float)(c >> 16 & 255) / 255.f;
    if (g) *g = m * (float)(c >> 8 & 255) / 255.f;
    if (b) *b = m * (float)(c & 255) / 255.f;
}
// "10500, 10510" -> ids; what is no number above 0 is skipped.
static inline int ApFxIds(const char* s, uint32_t* out, int max) {
    int n = 0;
    while (*s && n < max) {
        char* e; const unsigned long v = strtoul(s, &e, 10);
        if (e == s) { ++s; continue; }
        if (v && v < 0xFFFFFFFFul) out[n++] = (uint32_t)v;
        s = e;
    }
    return n;
}
static inline int ApFxHas(const uint32_t* ids, int n, uint32_t id) { for (int i = 0; i < n; ++i) if (ids[i] == id) return 1; return 0; }
// Effect log: how often each effect id started with AP on and off. Every start is counted, the first few of each kind get a line.
enum { APFX_STAT_IDS = 768, APFX_STAT_LINES = 8, APFX_STAT_OWN = 64 };  // more lines for the player's own effects
typedef struct { uint32_t id, on, off, mine; } ApFxStat;  // mine = starts with AP on whose owner is the player
typedef struct { ApFxStat s[APFX_STAT_IDS]; int n; uint32_t lost; } ApFxStats;
static inline int ApFxCount(ApFxStats* t, uint32_t id, int ap, int mine) {  // 1 = give this start its own log line
    int i = 0;
    while (i < t->n && t->s[i].id != id) ++i;
    if (i == t->n) {
        if (t->n == APFX_STAT_IDS) { ++t->lost; return 0; }
        t->s[t->n].id = id; t->s[t->n].on = t->s[t->n].off = t->s[t->n].mine = 0; ++t->n;
    }
    if (ap && mine) ++t->s[i].mine;
    return (ap ? ++t->s[i].on : ++t->s[i].off) <= (uint32_t)(mine ? APFX_STAT_OWN : APFX_STAT_LINES);
}
#endif
