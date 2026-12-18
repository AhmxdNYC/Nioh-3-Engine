// human 2026-12-03: Boss HP / Ki numbers (pure geometry + text, no game access; tests/boss_numbers_test.c). Game side: boss_numbers_game.h.
// The native boss bars sit centred in the 16:9 game picture: HP bar x 0.333..0.666 of the picture width, y about 0.077 of its height
// (capture 2560 x 1600 window, 2560 x 1440 picture letterboxed, 2026-12-03). The numbers are drawn just right of the bar's end:
// HP on the bar's line, Ki under it, one block per live boss stacked downward. [Practice] BossNumbersX / BossNumbersY move the block
// (1/1000 of the picture width / height; defaults 672 / 66).
#pragma once
#include <stdint.h>
#include <stdio.h>
typedef struct { int x, top, fontPx, pitch; } BnGeo;
// W x H = game client. The picture is the largest 16:9 rect centred in it (letterbox / pillarbox bars excluded).
static inline BnGeo BnGeom(int W, int H, int xPm, int yPm) {
    BnGeo g;
    if (W < 1) W = 1; if (H < 1) H = 1;
    if (xPm < 0) xPm = 0; if (xPm > 950) xPm = 950;
    if (yPm < 0) yPm = 0; if (yPm > 950) yPm = 950;
    int pw = W, ph = (int)((int64_t)W * 9 / 16);
    if (ph > H) { ph = H; pw = (int)((int64_t)H * 16 / 9); }
    const int ox = (W - pw) / 2, oy = (H - ph) / 2;
    g.fontPx = (int)((int64_t)ph * 22 / 1080); if (g.fontPx < 16) g.fontPx = 16;
    g.pitch = g.fontPx + 2;
    g.x = ox + (int)((int64_t)pw * xPm / 1000);
    g.top = oy + (int)((int64_t)ph * yPm / 1000);
    return g;
}
// 1234567 -> "1,234,567"
static inline void BnGroup(uint64_t v, char* out, size_t n) {
    char t[32]; int k = snprintf(t, sizeof t, "%llu", (unsigned long long)v), o = 0;
    for (int i = 0; i < k && o + 1 < (int)n; ++i) { if (i && (k - i) % 3 == 0 && o + 2 < (int)n) out[o++] = ','; out[o++] = t[i]; }
    out[o < (int)n ? o : (int)n - 1] = 0;
}
// human 2026-12-18: a HUD boss read straight from its actor is shown only when the numbers look like real HP / Ki (a wrong
// object after a game update read pointers as HP: 140697264607888 / 1570895874336 in the 3.0.2 log). Max HP 1 .. 100 million,
// HP 0 .. max, max Ki 1 .. 1 million, Ki between -max and +2 x max (negative Ki exists).
static inline int BnSane(uint64_t hc, uint64_t hm, float kc, float km) {
    if (!hm || hm > 100000000ull || hc > hm) return 0;
    if (!(km == km) || km < 1.0f || km > 1e6f || !(kc == kc) || kc < -km || kc > 2.0f * km) return 0;
    return 1;
}
// The two lines of one boss. who = 'A'.. or 0 (only one boss: no letter).
static inline void BnLines(char who, uint64_t hc, uint64_t hm, float kc, float km, char* l1, size_t n1, char* l2, size_t n2) {
    char a[32], b[32]; BnGroup(hc, a, sizeof a); BnGroup(hm, b, sizeof b);
    const int pct = hm ? (int)(hc * 100 / hm) : 0;
    if (who) snprintf(l1, n1, "%c HP %s / %s (%d%%)", who, a, b, pct); else snprintf(l1, n1, "HP %s / %s (%d%%)", a, b, pct);
    const float k = kc == kc && kc > -1e6f && kc < 1e6f ? kc : 0.0f, m = km == km && km > 0.0f && km < 1e6f ? km : 0.0f;
    snprintf(l2, n2, "%sKi %.0f / %.0f", who ? "  " : "", k, m);
}
