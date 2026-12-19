// Boss Rush boss Ki bar colours per speed event (src: training/rush_kicolor_calc.h). Pure, offline:
//   py -m ziglang cc -target x86_64-windows-gnu tests/rush_kicolor_test.c -o build/rush_kicolor_test.exe && build/rush_kicolor_test.exe
// Event -> colour group (tempo by its phase), the restore rules (off, not live, no player, dead, normal speed, stale, Ki-break gold
// first), 4 distinct colours, the overdrive pulse range and period, and a whole run driven by the real event timer (rush_speed.h).
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../training/rush_speed.h"
#include "../../training/rush_kicolor_calc.h"
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int Same(N3RkRgb a, N3RkRgb b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
static int Dist(N3RkRgb a, N3RkRgb b) { int d = 0, x; x = a.r - b.r; d += x < 0 ? -x : x; x = a.g - b.g; d += x < 0 ? -x : x; x = a.b - b.b; d += x < 0 ? -x : x; return d; }
int main(void) {
    // event -> colour group
    CHECK(N3RkVisual(N3R_NONE, 0) == N3RK_STOCK && N3RkVisual(N3R_NONE, 1) == N3RK_STOCK);
    CHECK(N3RkVisual(N3R_FAST, 0) == N3RK_FAST && N3RkVisual(N3R_SLOW, 1) == N3RK_SLOW && N3RkVisual(N3R_OD, 0) == N3RK_OD);
    CHECK(N3RkVisual(N3R_TEMPO, 0) == N3RK_SLOW && N3RkVisual(N3R_TEMPO, 1) == N3RK_FAST);  // tempo: blue dip, amber burst
    CHECK(N3RkVisual(99, 0) == N3RK_STOCK && N3RkVisual(-1, 0) == N3RK_STOCK);               // unknown kinds = stock
    // restore rules (and their order)
    int why = -1;
    CHECK(N3RkWant(1, 1, 1, 500, N3R_FAST, 0, &why) == N3RK_FAST && why == N3RK_WHY_EVENT);
    CHECK(N3RkWant(0, 1, 1, 500, N3R_FAST, 0, &why) == N3RK_STOCK && why == N3RK_WHY_OFF);
    CHECK(N3RkWant(1, 0, 1, 500, N3R_OD, 0, &why) == N3RK_STOCK && why == N3RK_WHY_NOT_LIVE);   // run over / between bosses / loading
    CHECK(N3RkWant(1, 1, 0, 500, N3R_OD, 0, &why) == N3RK_STOCK && why == N3RK_WHY_NO_PLAYER);  // left / no player
    CHECK(N3RkWant(1, 1, 1, 0, N3R_SLOW, 0, &why) == N3RK_STOCK && why == N3RK_WHY_DEAD);       // dead
    CHECK(N3RkWant(1, 1, 1, 500, N3R_NONE, 0, &why) == N3RK_STOCK && why == N3RK_WHY_NORMAL);   // event over
    CHECK(N3RkWant(0, 0, 0, 0, N3R_OD, 0, &why) == N3RK_STOCK && why == N3RK_WHY_OFF);          // off wins
    CHECK(N3RkWant(1, 1, 1, 1, N3R_TEMPO, 1, 0) == N3RK_FAST);                                   // why may be NULL
    // render side: fresh only, Ki-break gold first, bad values stock
    CHECK(N3RkPaint(N3RK_OD, 1000, 1000, 0) == N3RK_OD && N3RkPaint(N3RK_OD, 1000, 1000 + N3RK_STALE_MS, 0) == N3RK_OD);
    CHECK(N3RkPaint(N3RK_OD, 1000, 1001 + N3RK_STALE_MS, 0) == N3RK_STOCK);  // the tick stopped: stock
    CHECK(N3RkPaint(N3RK_FAST, 1000, 1010, 1) == N3RK_STOCK);               // the Ki-break gold owns the bar
    CHECK(N3RkPaint(N3RK_FAST, 0, 10, 0) == N3RK_STOCK && N3RkPaint(7, 1000, 1000, 0) == N3RK_STOCK && N3RkPaint(N3RK_STOCK, 1000, 1000, 0) == N3RK_STOCK);
    CHECK(N3RkPaint(N3RK_SLOW, 0xFFFFFF00u, 0x40u, 0) == N3RK_SLOW);         // GetTickCount wrap
    // colours: distinct, readable (no channel set too dark to show), overdrive pulses inside its range
    const N3RkRgb fa = N3RkColor(N3RK_FAST, 0), sl = N3RkColor(N3RK_SLOW, 0), od = N3RkColor(N3RK_OD, N3RK_PULSE_MS / 2), st = N3RkColor(N3RK_STOCK, 0);
    CHECK(Dist(fa, sl) > 200 && Dist(fa, od) > 120 && Dist(sl, od) > 200 && Dist(fa, st) > 120 && Dist(sl, st) > 120 && Dist(od, st) > 120);
    CHECK(fa.r > fa.g && fa.g > fa.b);  // amber
    CHECK(sl.b > sl.g && sl.g > sl.r);  // blue
    CHECK(od.r == 230 && od.g < 40 && od.b < 60);  // crimson at full brightness
    {
        int lo = 255, hi = 0, mono = 1, prev = -1;
        for (uint32_t t = 0; t < N3RK_PULSE_MS; t += 10) {
            const N3RkRgb c = N3RkColor(N3RK_OD, t);
            if (c.r < lo) lo = c.r; if (c.r > hi) hi = c.r;
            if (t <= N3RK_PULSE_MS / 2 && prev >= 0 && c.r < prev) mono = 0;  // rising half
            prev = c.r;
        }
        CHECK(lo >= 230 * N3RK_PULSE_LO / 100 - 1 && lo <= 230 * N3RK_PULSE_LO / 100 + 2 && hi == 230 && mono);
        CHECK(Same(N3RkColor(N3RK_OD, 123), N3RkColor(N3RK_OD, 123 + N3RK_PULSE_MS)));  // periodic
        CHECK(Same(N3RkColor(N3RK_FAST, 0), N3RkColor(N3RK_FAST, 777)));                // only overdrive pulses
    }
    CHECK(!strcmp(N3RkName(N3RK_STOCK), "stock") && strstr(N3RkName(N3RK_OD), "overdrive") && strstr(N3RkWhyName(N3RK_WHY_DEAD), "dead"));
    // a whole run on the real timer: the colour is exactly the event's group, stock whenever there is no event, at every step
    {
        N3RushCfg c; memset(&c, 0, sizeof c);
        c.size = (int)sizeof c; c.version = N3RUSH_VERSION; c.on = 1; c.basePct = 105; c.chancePct = 70; c.hpPct = 100; c.dmgPct = 100; c.recoveryPct = 100;
        c.fastW = 3; c.fastPct = 130; c.fastMinMs = 1500; c.fastMaxMs = 3000;
        c.slowW = 2; c.slowPct = 75; c.slowMinMs = 1500; c.slowMaxMs = 3000;
        c.odW = 1; c.odPct = 160; c.odMinMs = 4000; c.odMaxMs = 6000; c.odCoolMs = 20000;
        c.tempoW = 2; c.tempoSlowPct = 70; c.tempoSlowMs = 500; c.tempoFastPct = 150; c.tempoFastMs = 900;
        CHECK(N3RushSanitize(&c));
        N3RushState s; N3RushReset(&s, 1234);
        int seen[4] = {0, 0, 0, 0}, ok = 1;
        for (uint64_t t = 0; t < 600000; t += 50) {
            const int pct = N3RushStep(&c, &s, t, 80);
            const int v = N3RkWant(1, 1, 1, 100, s.kind, t >= s.tempoAt, 0);
            seen[v] = 1;
            if (s.kind == N3R_NONE) ok &= v == N3RK_STOCK && pct == 105;
            else if (s.kind == N3R_TEMPO) ok &= v == (pct == N3RushScaled(&c, 70) ? N3RK_SLOW : N3RK_FAST);
            else ok &= v == N3RkVisual(s.kind, 0);
            ok &= N3RkWant(1, 0, 1, 100, s.kind, 0, 0) == N3RK_STOCK && N3RkWant(1, 1, 1, 0, s.kind, 0, 0) == N3RK_STOCK;
        }
        CHECK(ok && seen[N3RK_STOCK] && seen[N3RK_FAST] && seen[N3RK_SLOW] && seen[N3RK_OD]);
    }
    printf("rush_kicolor_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
