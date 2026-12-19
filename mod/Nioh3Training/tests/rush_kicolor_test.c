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
    CHECK(N3RkVisual(N3R_TEMPO, 0) == N3RK_TEMPO && N3RkVisual(N3R_TEMPO, 1) == N3RK_TEMPO);  // test11: one colour for the whole shift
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
    CHECK(N3RkWant(1, 1, 1, 1, N3R_TEMPO, 1, 0) == N3RK_TEMPO);                                   // why may be NULL
    // render side: fresh only, Ki-break gold first, bad values stock
    CHECK(N3RkPaint(N3RK_OD, 1000, 1000, 0) == N3RK_OD && N3RkPaint(N3RK_OD, 1000, 1000 + N3RK_STALE_MS, 0) == N3RK_OD);
    CHECK(N3RkPaint(N3RK_OD, 1000, 1001 + N3RK_STALE_MS, 0) == N3RK_STOCK);  // the tick stopped: stock
    CHECK(N3RK_STALE_MS >= 1000 && N3RkPaint(N3RK_FAST, 1000, 1000 + 900, 0) == N3RK_FAST);  // test11: a 0.5-0.9 s pump hitch keeps the colour
    CHECK(N3RkPaint(N3RK_FAST, 1000, 1010, 1) == N3RK_STOCK);               // the Ki-break gold owns the bar
    CHECK(N3RkPaint(N3RK_FAST, 0, 10, 0) == N3RK_STOCK && N3RkPaint(7, 1000, 1000, 0) == N3RK_STOCK && N3RkPaint(N3RK_TEMPO, 1000, 1000, 0) == N3RK_TEMPO && N3RkPaint(N3RK_STOCK, 1000, 1000, 0) == N3RK_STOCK);
    CHECK(N3RkPaint(N3RK_SLOW, 0xFFFFFF00u, 0x40u, 0) == N3RK_SLOW);         // GetTickCount wrap
    // colours: distinct, readable (no channel set too dark to show), overdrive pulses inside its range
    const N3RkRgb fa = N3RkColor(N3RK_FAST, 0), sl = N3RkColor(N3RK_SLOW, 0), od = N3RkColor(N3RK_OD, 0), tp = N3RkColor(N3RK_TEMPO, 0), st = N3RkColor(N3RK_STOCK, 0);
    CHECK(Dist(tp, fa) > 120 && Dist(tp, sl) > 120 && Dist(tp, od) > 120 && Dist(tp, st) > 120);
    CHECK(Dist(fa, sl) > 200 && Dist(fa, od) > 120 && Dist(sl, od) > 200 && Dist(fa, st) > 120 && Dist(sl, st) > 120 && Dist(od, st) > 120);
    CHECK(fa.r > fa.g && fa.g > fa.b);  // orange
    {   // test11 (user 02:03 'one yellow'): faster is a clear orange, far from the gold (GoldKiRGB 255,200,50) and from yellow
        const N3RkRgb gold = {255, 200, 50}, yellow = {255, 255, 0};
        CHECK(fa.r == 255 && fa.g <= 100 && fa.b <= 20 && Dist(fa, gold) >= 140 && Dist(fa, yellow) >= 160);
        // the yellow seen was GoldKiBar's learner on icon-shaped HUD elements: those never qualify now; the boss Ki bar (881 x 12) does
        CHECK(!N3GoldBarShape(547.0f, 85.0f) && !N3GoldBarShape(699.0f, 20.0f) && !N3GoldBarShape(881.0f, 93.0f) && !N3GoldBarShape(440.0f, 32.0f)
              && !N3GoldBarShape(275.0f, 61.0f) && !N3GoldBarShape(440.0f, 48.0f) && N3GoldBarShape(881.0f, 12.0f) && !N3GoldBarShape(881.0f, 0.0f));
        CHECK(!N3GoldLearnOn(1) && N3GoldLearnOn(0));  // a live rush owns the bar: GoldKiBar neither learns nor paints
    }
    CHECK(sl.b > sl.g && sl.g > sl.r);  // blue
    CHECK(od.r == 230 && od.g < 40 && od.b < 60);  // crimson at full brightness
    {   // test11: steady - every colour is the same at every millisecond (the overdrive pulse is gone)
        int steady = 1;
        for (int v = N3RK_FAST; v <= N3RK_LAST; ++v) for (uint32_t t = 0; t < 5000; t += 7) steady &= Same(N3RkColor(v, t), N3RkColor(v, 0));
        CHECK(steady);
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
        int seen[5] = {0, 0, 0, 0, 0}, ok = 1, changes = 0, prevV = 0; uint64_t prevKindStart = 0; int prevKind = -1, kindChangesInEvent = 0;
        for (uint64_t t = 0; t < 600000; t += 50) {
            const int pct = N3RushStep(&c, &s, t, 80);
            const int v = N3RkWant(1, 1, 1, 100, s.kind, t >= s.tempoAt, 0);
            seen[v] = 1;
            if (s.kind == N3R_NONE) ok &= v == N3RK_STOCK && pct == 105;
            else if (s.kind == N3R_TEMPO) ok &= v == N3RK_TEMPO;
            else ok &= v == N3RkVisual(s.kind, 0);
            if (s.kind != prevKind) { prevKind = s.kind; prevKindStart = t; } else if (v != prevV) ++kindChangesInEvent;  // the colour never changes inside one event
            if (v != prevV) ++changes;
            prevV = v; (void)prevKindStart;
            ok &= N3RkWant(1, 0, 1, 100, s.kind, 0, 0) == N3RK_STOCK && N3RkWant(1, 1, 1, 0, s.kind, 0, 0) == N3RK_STOCK;
        }
        CHECK(ok && seen[N3RK_STOCK] && seen[N3RK_FAST] && seen[N3RK_SLOW] && seen[N3RK_OD] && seen[N3RK_TEMPO] && changes > 50 && kindChangesInEvent == 0);
    }
    printf("rush_kicolor_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
