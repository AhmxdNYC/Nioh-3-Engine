// effect_tint.h - our colour on one particle of an effect. Pure C, no game, no Windows (combatcolors/tests/ap_fx_test.c).
// A particle's colour becomes "the picked hue and saturation at the particle's own brightness": its brightest channel stays, so the light
// and dark parts of the effect stay where the game drew them. The result put in again gives itself, so a particle whose colour the game
// does not write anew every frame does not drift. Brightness is an upper limit for the same reason.
#ifndef N3_EFFECT_TINT_H
#define N3_EFFECT_TINT_H
#include <stdint.h>
// c in the functions below: a colour word (common/color_calc.h). 0 = off.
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
#endif
