// hm_calc_test.c - the arithmetic of Heavier Movement (hm_calc.h). The gravity and limit used here are made up; the mod reads the game's.
#include <math.h>
#include <stdio.h>
#include "../hm_calc.h"
static int bad;
#define CHECK(c) do { if (!(c)) { ++bad; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static const float G = -0.5f, CAP = -20.f;

static float Game(float v, float step, int dbl) {  // the game's gravity step, as read in its code
    const float lim = dbl ? CAP * 2.f : CAP;
    if (!(step > 0.f)) return v;
    v = v + G * step;
    return v < lim ? lim : v;
}
static float Mod(float v, float step, int dbl, int fall, int top) {
    const float s = HmStep(step, v, fall);
    return HmSpeed(v, Game(v, s, dbl), s, G, CAP, dbl, top);
}
typedef struct { float peak, fastest; int up, down; } Jump;
static Jump Run(float v, float height, float step, int dbl, int fall, int top) {  // until 'height' below the start
    Jump j = {0, 0, 0, 0};
    float y = 0;
    while (y > -height || v > 0.f) {
        v = Mod(v, step, dbl, fall, top);
        y += v * step;
        if (y > j.peak) j.peak = y;
        if (v < j.fastest) j.fastest = v;
        if (v > 0.f) ++j.up; else ++j.down;
        if (j.up + j.down > 100000) { CHECK(!"never lands"); break; }
    }
    return j;
}
int main(void) {
    const float steps[] = {1.f, 0.5f, 0.25f, 2.f};  // 60, 120, 240 and 30 pictures a second
    for (int k = 0; k < 4; ++k) {
        const float s = steps[k];
        for (float v = -60.f; v < 20.f; v += 0.25f)  // both at 0: the game's own result, bit for bit
            for (int d = 0; d < 2; ++d) CHECK(Mod(v, s, d, 0, 0) == Game(v, s, d));
        const Jump stock = Run(10.f, 0.f, s, 0, 0, 0), heavy = Run(10.f, 0.f, s, 0, 100, 0);
        CHECK(stock.peak == heavy.peak && stock.up == heavy.up);  // the same height, the same way up
        CHECK(heavy.down < stock.down);
        const float want = stock.down / sqrtf(2.f);  // twice the gravity
        CHECK(fabsf(heavy.down - want) <= 2.f);
        const Jump far0 = Run(0.f, 5000.f, s, 0, 0, 0), farW = Run(0.f, 5000.f, s, 0, 100, 0), farT = Run(0.f, 5000.f, s, 0, 0, 50), farB = Run(0.f, 5000.f, s, 0, 100, 100);
        CHECK(far0.fastest == CAP && farW.fastest == CAP);  // fall weight alone keeps the game's limit
        CHECK(farT.fastest == CAP * 1.5f && farB.fastest == CAP * 2.f);
        CHECK(farT.down < far0.down && farB.down < farT.down && farW.down < far0.down);
        const Jump dbl0 = Run(0.f, 9000.f, s, 1, 0, 0), dblB = Run(0.f, 9000.f, s, 1, 100, 100);  // a move that may fall at twice the limit
        CHECK(dbl0.fastest == CAP * 2.f && dblB.fastest == CAP * 2.f);  // never more than the game knows
    }
    CHECK(HmStep(0.f, -5.f, 100) == 0.f && Mod(-5.f, 0.f, 0, 100, 100) == -5.f && Mod(-30.f, 0.f, 0, 100, 100) == -30.f);  // a pause, no gravity
    CHECK(HmStep(1.f, 5.f, 100) == 1.f && HmStep(1.f, 0.f, 100) == 1.f);
    CHECK(HmSpeed(-19.9f, 0.f, 1.f, G, CAP, 0, 100) == 0.f);     // landed in this step
    CHECK(HmSpeed(-30.f, -10.f, 1.f, G, CAP, 0, 100) == -10.f);  // the game set another speed
    CHECK(HmSpeed(-39.9f, CAP, 1.f, G, CAP, 0, 20) == CAP * 1.2f);  // slider moved back in mid-fall: down to the new limit
    CHECK(HmClamp(-3, 100) == 0 && HmClamp(101, 100) == 100 && HmClamp(55, 100) == 55);
    CHECK(HmValuesOk(-0.5f, -20.f) && !HmValuesOk(0.f, -20.f) && !HmValuesOk(-0.5f, 20.f) && !HmValuesOk(NAN, -20.f) && !HmValuesOk(-0.5f, NAN) && !HmValuesOk(-0.5f, -1e9f));
    CHECK(HmLeap(1ull << 0x2A) && HmLeap(1ull << 0x2B) && !HmLeap(~(3ull << 0x2A)));
    HmJump j = {0}; CHECK(HmJumpFactor(&j) == 1.f);
    HmJumpStart(&j, 9, 2102, 25, 50, 700.f); CHECK(HmJumpFactor(&j) == 1.25f && !HmJumpHeight(&j, 700.f) && !j.steps);  // the old height says nothing
    CHECK(!HmJumpHeight(&j, 100.f) && !HmJumpHeight(&j, 95.f) && !HmJumpHeight(&j, 120.f) && !HmJumpHeight(&j, 116.f));  // small dips on the way up
    for (float h = 140.f; h < 300.f; h += 20.f) CHECK(!HmJumpHeight(&j, h));
    CHECK(!HmJumpHeight(&j, 300.f) && !HmJumpHeight(&j, 300.f) && !HmJumpHeight(&j, 300.f - HM_DROP) && HmJumpFactor(&j) == 1.25f);
    CHECK(j.first == 100.f && j.low == 95.f && j.top == 300.f && j.steps == 14 && j.early[0] == 100.f && j.early[3] == 116.f);
    CHECK(HmJumpHeight(&j, 290.f) && j.down && HmJumpFactor(&j) == 1.5f && !HmJumpHeight(&j, 80.f) && !HmJumpHeight(&j, 400.f) && HmJumpFactor(&j) == 1.5f);  // once down, down
    HmJumpStart(&j, 9, 25408, 10, 100, 320.f);  // a second jump taken while already falling: still the way up
    CHECK(!HmJumpHeight(&j, 310.f) && !HmJumpHeight(&j, 290.f) && !HmJumpHeight(&j, 310.f) && !HmJumpHeight(&j, 330.f) && HmJumpFactor(&j) == 1.1f && HmJumpHeight(&j, 325.f) && HmJumpFactor(&j) == 2.f);
    HmJumpStart(&j, 9, 2109, 0, 100, 0.f); CHECK(HmJumpFactor(&j) == 1.f && !j.down && !HmJumpHeight(&j, NAN) && HmJumpFactor(&j) == 1.f);
    // The standing jump at rise 0 / fall 50 from the game's log. Known from it, in cm over the ground reading: the ground 0, then the standing
    // bone height 212.8 - 125.7, a dip of more than HM_DROP at 16 ms (how deep is not logged: a small one and one back to the ground are
    // tried), the top 212.8 after about 340 ms, 0 again at the landing. The steps between are filled in as an even arc.
    for (int deep = 0; deep < 2; ++deep) for (int fps = 30; fps <= 120; fps *= 2) for (int pct = 0; pct <= 100; pct += 50) {
        const float stand = 212.8f - 125.7f, dip = deep ? 0.f : stand - 3.f, ms = 1000.f / (float)fps * (1.f + (float)pct / 100.f);
        HmJumpStart(&j, 9, 2102, pct, 50, 55.f);
        CHECK(!HmJumpHeight(&j, 0.f) && !HmJumpHeight(&j, stand) && !HmJumpHeight(&j, dip));
        float t = ms, seen = -1.f;
        for (; t < 620.f; t += ms) {
            const float x = (t - 340.f) / 340.f;
            if (HmJumpHeight(&j, 212.8f - 125.7f * x * x) && seen < 0.f) seen = t;
        }
        CHECK(seen > 340.f && seen < 340.f + 45.f + 2.f * ms && j.down);
        CHECK(!HmJumpHeight(&j, 0.f) && j.top > 205.f && j.top <= 212.8f);
    }
    {   // three jumps' first heights as the game's log has them (ground and bone by turns), then the arc and the ground at the landing
        static const float early[3][6] = {{0.f, -88.3f, -1.8f, -88.3f, 5.1f, 12.8f}, {0.f, -87.5f, -3.f, -87.5f, 4.f, -87.5f}, {0.f, -87.5f, -3.f, -87.6f, 3.9f, -87.6f}};
        for (int k = 0; k < 3; ++k) {
            HmJumpStart(&j, 9, 25405, 0, 50, 300.f);
            for (int n = 0; n < 6; ++n) CHECK(!HmJumpHeight(&j, 300.f + early[k][n]) && !j.down);
            float t = 60.f;
            for (; t < 340.f; t += 8.f) { const float x = (t - 340.f) / 280.f; CHECK(!HmJumpHeight(&j, 425.f - 112.f * x * x)); if (t < 200.f) CHECK(!HmJumpHeight(&j, 212.f + t / 100.f)); }  // the ground in between, also past the first 30 cm
            CHECK(!j.down);
            for (; t < 660.f; t += 8.f) { const float x = (t - 340.f) / 340.f; HmJumpHeight(&j, 425.f - 125.f * x * x); }
            CHECK(j.down && !HmJumpHeight(&j, 212.f));
            CHECK(fabsf(j.top - j.low - 128.f) < 2.f && fabsf(j.top - j.bone - 109.f) < 4.f && j.last == 212.f);  // was "up 114, down 213"
        }
        HmJumpStart(&j, 9, 25405, 0, 50, 300.f); HmJumpHeight(&j, 900.f);  // a wrong first height does not blind it
        for (float h = 100.f; h < 200.f; h += 5.f) HmJumpHeight(&j, h);
        CHECK(!j.down && HmJumpHeight(&j, 190.f) && j.top == 195.f);
    }
    {   // turns
        CHECK(HmTurnMove(0x0008000000000001ull) && HmTurnMove(0x4008000000000009ull) && !HmTurnMove(0x0010000000000003ull) && !HmTurnMove(0x0008000000000103ull) && !HmTurnMove(0x0000010000000000ull));
        CHECK(HmTurnOk(0.0872665f) && !HmTurnOk(0.f) && !HmTurnOk(-1.f) && !HmTurnOk(NAN) && HmTurnSpeed(0.1f, 0) == 0.1f && fabsf(HmTurnSpeed(0.1f, 200) - 0.3f) < 1e-6f);
        CHECK(fabsf(HmTurnBy(3.1f, -3.1f) - 0.0831853f) < 1e-4f && fabsf(HmTurnBy(-0.1f, 0.1f) - 0.2f) < 1e-6f && HmTurnBy(1.f, 1.f) == 0.f);
        const uint64_t run = 1ull << 51, light = 1ull << 40, strong = 1ull << 41;  // the marks of the sword's run and its light and strong attacks
        CHECK(HmTurnPct(run, 10, 20) == 10 && HmTurnPct(light, 10, 20) == 20 && HmTurnPct(strong, 10, 20) == 20 && HmTurnPct(1ull << 29, 10, 20) == 20);
        CHECK(HmTurnPct(run | light, 10, 20) == 10 && HmTurnPct(run | 0x100, 10, 20) == 0 && HmTurnPct(1, 10, 20) == 0);
        HmTurn t = {0};
        for (int n = 0; n < 36; ++n) CHECK(!HmTurnStep(&t, 25133, 100, 0.0872665f, 1000.f / 120.f, 0.5f, 0.0872665f));  // 180 degrees at 120 steps a second
        CHECK(HmTurnStep(&t, 25133, 100, 0.f, 8.f, 0.5f, 0.0872665f) && t.steps == 36 && fabsf(HmTurnRate(&t) - 600.f) < 1.f && fabsf(HmTurnLimit(&t) - 300.f) < 1.f);  // (each step here is twice the game's most)
        CHECK(fabsf(HmTurnPeak(&t) - 600.f) < 1.f); t.steps = 0;
        for (int n = 0; n < 40; ++n) HmTurnStep(&t, 25133, 0, n < 10 ? 0.0436332f : 0.005f, n & 1 ? 4.f : 12.6666f, 0.5f, 0.0872665f);  // slow end, uneven steps
        CHECK(fabsf(HmTurnPeak(&t) - 300.f) < 1.f && HmTurnRate(&t) < 120.f);
        t.steps = 0; CHECK(!HmTurnStep(&t, 1, 100, 0.1f, 8.f, 0.5f, 0.1f) && !HmTurnStep(&t, 2, 100, 0.1f, 8.f, 0.5f, 0.1f) && !t.steps);  // too small for a line
        CHECK(!HmTurnStep(&t, 1, 100, 0.1f, 5000.f, 0.5f, 0.1f) && !t.steps);  // the first call after a pause has no length
    }
    CHECK(HmJumpAction(2102) && HmJumpAction(2109) && HmJumpAction(25405) && HmJumpAction(25408) && !HmJumpAction(25409) && !HmJumpAction(2101) && !HmJumpAction(2051) && !HmJumpAction(1063) && !HmJumpAction(0));
    for (int w = 0; w < 5; ++w) {
        HmFreeze z = HmFreezeOf((uint8_t)w, 8, 9, 3.f);
        CHECK(z.a == (w == 1 || w == 2 ? 8.f : -1.f) && z.b == (w == 0 || w == 2 ? 8.f : -1.f));
        z = HmFreezeOf((uint8_t)w, 0xFFFF, (uint32_t)w, 3.f); CHECK(z.a == (w == 1 || w == 2 ? 3.f : -1.f) && z.b == (w == 0 || w == 2 ? 3.f : -1.f));
    }
    { HmFreeze z = HmFreezeOf(2, 8, 1, 0.f); CHECK(z.a == 0.f && z.b == 8.f); z = HmFreezeOf(2, 8, 2, -1.f); CHECK(z.a == 8.f && z.b == 8.f); }
    CHECK(HmFreezeTime(8.f, 8.f, 200) == 16.f && HmFreezeTime(8.f, 8.f, 0) == 0.f && HmFreezeTime(8.f, 8.f, 50) == 4.f && HmFreezeTime(5.f, 8.f, 50) == 5.f && HmFreezeTime(0.f, 0.f, 200) == 0.f);
    HmIn i = {0, 0, 0, 0, 100, 0, 100, 1, 1, 1, 1, 1, 1, 0, 1};
    CHECK(HmState(&i) == HM_ZERO); i.stop = 0; CHECK(HmState(&i) == HM_ON); i.hits = -1; CHECK(HmState(&i) == HM_REFUSED); i.hits = 0; CHECK(HmState(&i) == HM_NOPLACE); i.anim = 50; CHECK(HmState(&i) == HM_ON); i.anim = i.stop = 100; i.turn = 10; CHECK(HmState(&i) == HM_ON); i.turn = 0; i.anim = 50; CHECK(HmState(&i) == HM_ON); i.anim = 100; i.top = 5; CHECK(HmState(&i) == HM_ON); i.fall = 5; i.top = 0; CHECK(HmState(&i) == HM_ON); i.fall = 0; i.rise = 5; CHECK(HmState(&i) == HM_ON); i.rise = 0; i.drop = 5; CHECK(HmState(&i) == HM_ON);
    {   // each slider goes by its own hook, and the reason is the true one
        HmIn k = {5, 0, 0, 0, 100, 0, 100, 1, -1, 1, 1, 1, 1, 0, 0};
        CHECK(HmState(&k) == HM_REFUSED); k.anim = 150; CHECK(HmState(&k) == HM_ON); k.rate = -1; CHECK(HmState(&k) == HM_REFUSED); k.turn = 10; CHECK(HmState(&k) == HM_ON);
        k.turns = 0; CHECK(HmState(&k) == HM_REFUSED); k.fall = 0; k.anim = 100; CHECK(HmState(&k) == HM_NOPLACE); k.rise = 5; k.rate = 1; CHECK(HmState(&k) == HM_ON);
        k.fall = 5; k.gravity = 1; CHECK(HmState(&k) == HM_ON); k.rise = k.turn = 0; CHECK(HmState(&k) == HM_VALUES); k.values = 1; CHECK(HmState(&k) == HM_ON);
    }
    i.drop = 0; i.top = 5; i.values = 0; CHECK(HmState(&i) == HM_VALUES); i.online = 1; CHECK(HmState(&i) == HM_ONLINE); i.online = -1; CHECK(HmState(&i) == HM_ONLINE_UNKNOWN);
    i.player = 0; CHECK(HmState(&i) == HM_NOPLAYER); i.gravity = 0; CHECK(HmState(&i) == HM_NOPLACE); i.places = 0; CHECK(HmState(&i) == HM_WAIT);
    for (int s = 0; s <= HM_REFUSED; ++s) CHECK(HmStateText(s)[0] && HmStateText(s)[0] != '?');
    printf("hm_calc_test: %s\n", bad ? "FAILED" : "PASS");
    return bad != 0;
}
