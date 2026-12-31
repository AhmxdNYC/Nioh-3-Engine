// archer_test: ArTimer (ai/archer.h) inside a copy of the game's bow behaviour (17F07C): the time from arrow to arrow at several AI steps and lengths of the animations. No game needed.
#define RX_PURE_ONLY 1
#include <stdio.h>
#include "../../ai/archer.h"
static int bad, checks;
#define CK(c) do { ++checks; if (!(c)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
typedef struct { double perArrow; int least; } Res;
// real = length of an AI step in units (1/60 s); the game takes the whole part off its pause. anim = units from the arrow until the bow is up again
static Res Run(int beh, double real, double anim, int pause, int pct, int rnd) {
    const int step = (int)real, rest = beh == AR_SHOOT ? AR_REST : AR_REST2, add = beh == AR_SHOOT ? 5 * step : 60 * step; int st = 0, t = 0, since = -1, n = 0; double now = 0, up = anim, first = 0, last = 0; Res q = {0, 1 << 30}; unsigned seed = 7;
    for (long k = 0; k < 4000000 && n < 201; ++k, now += real) { const int s0 = st;
        switch (st) {
        case 0: t = pause + add + (rnd ? (int)((seed = seed * 1103515245u + 12345u) >> 16) % 180 : 0); st = 1; break;
        case 1: if (now >= up) st = 2; break;
        case 2: if (t <= rest) { st = 3; if (!n++) first = now; last = now; up = now + anim; } else { t -= step; if (t < 0) t = 0; } break;
        case 3: t -= step; if (t <= 0) { t = 0; st = 0; } break; }
        if (since >= 0) since += step;
        if (s0 == 1 && st == 2) { t = ArTimer(t, rest, since, step, pct); if (t - rest < q.least) q.least = t - rest; }
        else if (s0 == 2 && st == 3) since = 0; }
    q.perArrow = (last - first) / (n - 1); return q; }
int main(void) {
    static const double kStep[] = {1.0, 2.0, 1.2, 1.5, 4.0}; static const int kAnim[] = {20, 60, 90, 120, 150};   // 60 fps (and 120, where the AI runs every other frame), 30, 50, 40, 15 AI steps a second
    for (int b = AR_SHOOT; b <= AR_SHOOT2; ++b) for (unsigned s = 0; s < 5; ++s) for (unsigned a = 0; a < 5; ++a) for (int r = 0; r < 2; ++r) {
        const Res g = Run(b, kStep[s], kAnim[a], 180, 100, r), m = Run(b, kStep[s], kAnim[a], 180, 150, r), x = Run(b, kStep[s], kAnim[a], 180, 120, r); const double slack = 2.5 * kStep[s];
        if (!r && s == 0) printf("  way %X, %3d units of animation: %.2f s -> %.2f s (x%.2f), pause at least %.2f s\n", b, kAnim[a], g.perArrow / 60, m.perArrow / 60, g.perArrow / m.perArrow, m.least / 60.0);
        CK(m.perArrow > g.perArrow / 1.5 - slack && m.perArrow < g.perArrow / 1.5 + slack); CK(x.perArrow > g.perArrow / 1.2 - slack && x.perArrow < g.perArrow / 1.2 + slack); CK(m.least >= 60); }
    CK(ArTimer(185, 5, -1, 1, 100) == 185); CK(ArTimer(185, 5, 90, 1, 100) == 185);                        // 100 = the game, to the unit
    CK(ArTimer(185, 5, -1, 1, 150) == 125);                                                                // the first arrow: 180 -> 120
    CK(ArTimer(185, 5, 300, 1, 150) == 65); CK(ArTimer(185, 5, 5000, 1, 150) == 125);                      // long without a line of fire: a third at the least; very long: like the first
    CK(ArTimer(5, 5, 50, 1, 150) == 5); CK(ArTimer(0, 5, 50, 1, 150) == 0); CK(ArTimer(-3, 60, 50, 1, 150) == -3); CK(ArTimer(1 << 30, 5, 50, 1, 150) == 1 << 30); CK(ArTimer(185, 5, 90, -1, 150) == 185);   // odd values stay
    for (int p = 1; p < 700; ++p) for (int since = -1; since < 900; since += 7) { const int t = ArTimer(p + 5, 5, since, 1, 150); CK(t >= 5 + p / 3 && t <= p + 5); }
    CK(ArDrawing(1, AR_SHOOT, 1, 0) && ArDrawing(1, AR_SHOOT2, 2, 299) && ArDrawing(1, AR_SHOOT, 3, 16));                                                                     // bow in hand: no turn needed
    CK(!ArDrawing(0, AR_SHOOT, 2, 0) && !ArDrawing(1, 0x71, 2, 0) && !ArDrawing(1, AR_SHOOT, 0, 0) && !ArDrawing(1, AR_SHOOT, 0x15, 0) && !ArDrawing(1, AR_SHOOT, 2, 300));   // not ours, another behaviour, before, done, long ago
    CK(ArClamp(0) == AR_LO && ArClamp(150) == 150 && ArClamp(9999) == AR_HI);
    CK(ArFile(0xF18404FBu) && ArFile(0x656A530Bu) && ArFile(0x46B51A4Cu) && !ArFile(0x37C26896u) && !ArFile(0xE5A03300u) && !ArFile(0x98F9DCE2u));
    printf("archer_test: %d checks, %s\n", checks, bad ? "FAILED" : "PASS"); return bad != 0;
}
