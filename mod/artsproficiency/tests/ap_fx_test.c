// ap_fx_test.c - the Arts Proficiency ki colour math (ap_fx_calc.h).  build.bat runs it.
#include "../ap_fx_calc.h"
#include <stdio.h>
#include <string.h>
static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int Max3(const uint8_t* p) { int m = p[0]; if (p[1] > m) m = p[1]; if (p[2] > m) m = p[2]; return m; }
int main(void) {
    CHECK((ApFxPack(0, 100, 100) & 0xFFFFFF) == 0xFF0000);
    CHECK((ApFxPack(60, 100, 100) & 0xFFFFFF) == 0xFFFF00);
    CHECK((ApFxPack(120, 100, 100) & 0xFFFFFF) == 0x00FF00);
    CHECK((ApFxPack(180, 100, 100) & 0xFFFFFF) == 0x00FFFF);
    CHECK((ApFxPack(240, 100, 100) & 0xFFFFFF) == 0x0000FF);
    CHECK((ApFxPack(300, 100, 100) & 0xFFFFFF) == 0xFF00FF);
    CHECK(ApFxPack(360, 100, 100) == ApFxPack(0, 100, 100) && ApFxPack(-60, 100, 100) == ApFxPack(300, 100, 100));
    CHECK((ApFxPack(77, 0, 100) & 0xFFFFFF) == 0xFFFFFF);
    CHECK(ApFxChoice(0, 3, 10, 10, 10) == 0);
    CHECK(ApFxChoice(1, 0, 200, 80, 60) == ApFxPack(200, 80, 60) && ApFxChoice(1, 99, 200, 80, 60) == ApFxPack(200, 80, 60));
    for (int p = 1; p < APFX_PRESETS; ++p) CHECK(ApFxChoice(1, p, 1, 2, 3) & APFX_ON);
    // every hue: the brightest tint channel is 255, brightness order stays, a second pass changes nothing, alpha stays
    for (int h = 0; h < 360; ++h) for (int s = 0; s <= 100; s += 20) for (int v = 0; v <= 100; v += 25) {
        const uint32_t c = ApFxPack(h, s, v); const uint8_t t[3] = {(uint8_t)c, (uint8_t)(c >> 8), (uint8_t)(c >> 16)};
        CHECK(Max3(t) == 255);
        int last = -1;
        for (int m = 0; m < 256; m += 5) {
            uint8_t a[4] = {(uint8_t)(m / 3), (uint8_t)m, (uint8_t)(m / 2), 77}, b[4];
            ApFxBytes(c, a); memcpy(b, a, 4); ApFxBytes(c, b);
            CHECK(!memcmp(a, b, 4) && a[3] == 77 && Max3(a) >= last && Max3(a) <= (v * 255 + 50) / 100);
            if (v == 100) CHECK(Max3(a) == m);
            last = Max3(a);
        }
    }
    float r = 2.f, g = 1.f, b = .5f;
    ApFxFloats(ApFxPack(240, 100, 100), &r, &g, &b); CHECK(r == 0.f && g == 0.f && b == 2.f);
    ApFxFloats(ApFxPack(240, 100, 50), &r, &g, &b); CHECK(b == .5f);
    ApFxFloats(ApFxPack(240, 100, 50), 0, &g, 0); CHECK(g == 0.f);
    {   // what is no number stays as the game wrote it
        volatile float zero = 0.f; const float inf = 1.f / zero; float x = inf, y = 1.f, z = 2.f;
        ApFxFloats(ApFxPack(240, 100, 100), &x, &y, &z); CHECK(x == inf && y == 1.f && z == 2.f);
        x = zero / zero; ApFxFloats(ApFxPack(240, 100, 100), &y, &x, &z); CHECK(x != x && y == 1.f && z == 2.f);
    }
    uint32_t id[4];
    CHECK(ApFxIds("10500, 10510;x 7", id, 4) == 3 && id[0] == 10500 && id[1] == 10510 && id[2] == 7);
    CHECK(ApFxIds("", id, 4) == 0 && ApFxIds("0,-,abc", id, 4) == 0 && ApFxIds("1 2 3 4 5", id, 4) == 4);
    CHECK(ApFxHas(id, 4, 3) && !ApFxHas(id, 4, 5) && !ApFxHas(id, 0, 1));
    static ApFxStats t; int lines = 0;
    for (int i = 0; i < 100; ++i) lines += ApFxCount(&t, 5, i & 1, 1);
    CHECK(lines == 100 && t.n == 1 && t.s[0].on == 50 && t.s[0].off == 50 && t.s[0].mine == 50);
    lines = 0; for (int i = 0; i < 100; ++i) lines += ApFxCount(&t, 6, 0, 0);
    CHECK(lines == APFX_STAT_LINES && t.n == 2);
    for (uint32_t i = 0; i < 1000; ++i) ApFxCount(&t, 100 + i, 0, 0);
    CHECK(t.n == APFX_STAT_IDS && t.lost == 1000 - (APFX_STAT_IDS - 2));
    printf(g_bad ? "ap_fx_test: %d FAILED\n" : "ap_fx_test: PASS\n", g_bad);
    return g_bad != 0;
}
