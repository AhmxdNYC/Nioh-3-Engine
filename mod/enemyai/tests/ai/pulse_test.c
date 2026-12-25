// pulse_test: the screen-edge pulse's fade and picture (pulse.h, pure part). No game, no overlay.
#define RX_PURE_ONLY 1
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include "../../ai/pulse.h"
static int bad;
#define CK(c) do { if (!(c)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    static uint32_t px[PU_W * PU_H]; float top = 0;
    for (uint32_t t = 0; t < 1300; ++t) { const float a = PuEnv(t, 1100); CK(a >= 0 && a <= 1); if (t >= 1100) CK(a == 0); if (a > top) top = a; }
    CK(PuEnv(0, 1100) == 0 && top > 0.6f);
    CK(PuEnv(0xFFFFFFFFu, 1100) == 0);
    PuPicture(px, 0.62f, 0.16f, 0.95f);
    for (int i = 0; i < PU_W * PU_H; ++i) { const uint32_t p = px[i], a = p >> 24; CK((p >> 16 & 255) <= a && (p >> 8 & 255) <= a && (p & 255) <= a); }   // premultiplied
    CK(px[PU_H / 2 * PU_W + PU_W / 2] == 0);                                        // the middle of the screen stays clear
    CK((px[0] >> 24) > 180 && px[0] >> 24 == px[PU_W * PU_H - 1] >> 24);            // corners strong and even
    printf("pulse_test: %s\n", bad ? "FAILED" : "PASS"); return bad != 0;
}
