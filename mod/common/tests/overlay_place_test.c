// overlay_place_test.c - overlay_place_calc.h / overlay_place.h: values out of the ini, steps, words, the place at many window sizes, and reading / saving a real ini.
#undef NDEBUG
#include <assert.h>
#include "../overlay_place.h"
#include "../../shared/gdi_stroke_text.h"
static const N3OvpSpec k_a = N3OVP_TEXT_PANEL("Mod", "", "Size", "X", 830, "Y", 220, "Opacity");
static const N3OvpSpec k_b = {"Two", "Boss numbers", {N3OVP_SIZE_PX("Px", 26, N3OVP_SNAP), N3OVP_AT("BX", 672), N3OVP_AT("BY", 66), N3OVP_SEE("BO", 100)}};
static int W30(int px) { return N3StrokeWidth(px) * 30; }
static const int k_wh[][2] = {{1280, 720}, {1280, 800}, {1920, 1080}, {1920, 1200}, {2560, 1440}, {2560, 1600}, {3440, 1440}, {5120, 1440}, {3840, 2160}, {7680, 4320}, {1024, 768}, {400, 300}};
#define SIZES (int)(sizeof k_wh / sizeof *k_wh)
static void Values(void) {
    const N3OvpVal *sz = &k_a.v[N3OVP_SIZE], *x = &k_a.v[N3OVP_X], *op = &k_a.v[N3OVP_OPACITY];
    assert(N3OvpTake(sz, 9999) == 300 && N3OvpTake(sz, -5) == 50 && N3OvpTake(sz, 137) == 137);
    assert(N3OvpTake(x, -1) == 830 && N3OvpTake(x, 951) == 830 && N3OvpTake(x, 950) == 950 && N3OvpTake(x, 0) == 0);
    assert(N3OvpTake(&k_b.v[N3OVP_SIZE], 27) == 26 && N3OvpTake(&k_b.v[N3OVP_SIZE], 99) == 36 && N3OvpTake(&k_b.v[N3OVP_SIZE], 5) == 16);
    assert(N3OvpTake(op, 0) == 20 && N3OvpTake(op, 101) == 100);
    assert(N3OvpStep(sz, 100, 1) == 110 && N3OvpStep(sz, 100, -1) == 90 && N3OvpStep(sz, 170, 0) == 100 && N3OvpStep(sz, 295, 1) == 300);
    assert(N3OvpStep(op, 92, 1) == 100 && N3OvpStep(op, 25, -1) == 20 && N3OvpStep(x, 5, -1) == 0);
    assert(N3OvpAlphaOf(92) == 235 && N3OvpAlphaOf(100) == 255 && N3OvpAlphaOf(20) == 51 && N3OvpAlphaOf(-3) == 0 && N3OvpAlphaOf(200) == 255);
}
static void Words(void) {
    char t[4096];
    N3OvpLabel(&k_a, N3OVP_X, t, sizeof t); assert(!strcmp(t, "Left-right"));
    N3OvpLabel(&k_b, N3OVP_OPACITY, t, sizeof t); assert(!strcmp(t, "Boss numbers: opacity"));
    N3OvpText(&k_a, N3OVP_X, 835, t, sizeof t); assert(!strcmp(t, "83.5 %"));
    N3OvpText(&k_a, N3OVP_SIZE, 110, t, sizeof t); assert(!strcmp(t, "110 %"));
    N3OvpText(&k_b, N3OVP_SIZE, 26, t, sizeof t); assert(!strcmp(t, "26"));
    N3OvpHelp(&k_a, N3OVP_OPACITY, t, sizeof t); assert(!strcmp(t, "How solid it is, in %. 100 = nothing shines through, 92 = as usual."));
    N3OvpHelp(&k_b, N3OVP_OPACITY, t, sizeof t); assert(!strcmp(t, "How solid it is, in %. 100 = nothing shines through."));
    N3OvpHelp(&k_a, N3OVP_X, t, sizeof t); assert(!strcmp(t, "Where it is from left to right, in 0.1 % of the picture. 830 = its usual place."));
    for (int json = 0; json < 2; ++json) {
        const int n = N3OvpRows(&k_b, json, t, sizeof t);
        assert(n > 0 && n < (int)sizeof t && n == (int)strlen(t));
        const char* at = t;
        static const char* const key[] = {"Px", "BX", "BY", "BO"};
        for (int i = 0; i < 4; ++i) { at = strstr(at, key[i]); assert(at); }  // size, left-right, up-down, opacity
    }
}
static void Places(void) {
    for (int i = 0; i < SIZES; ++i) for (int x = 0; x <= 950; x += 50) for (int y = 0; y <= 950; y += 50) {
        const int W = k_wh[i][0], H = k_wh[i][1];
        const BnGeo was = BnGeom(W, H, x, y);
        for (int size = 50; size <= 300; size += 10) {
            N3Ovp o = {&k_a};
            o.ver = 1; o.v[N3OVP_SIZE] = size; o.v[N3OVP_X] = x; o.v[N3OVP_Y] = y;
            const BnGeo g = N3OvpPanel(&o, W, H, W30, 6);
            if (size == 100) { assert(!memcmp(&g, &was, sizeof g)); continue; }  // the picture of before, pixel for pixel
            const int right = was.x + W30(was.fontPx) > W ? was.x + W30(was.fontPx) : W, low = was.top + was.pitch * 6 > H ? was.top + was.pitch * 6 : H;
            assert(g.fontPx >= 10 && g.pitch == g.fontPx + 2);
            assert(g.x <= was.x && g.top <= was.top && g.x >= 0 && g.top >= 0);
            if (g.x) assert(g.x + W30(g.fontPx) <= right);   // no further out than it was
            if (g.top) assert(g.top + g.pitch * 6 <= low);
            if (size < 100) assert(g.x == was.x && g.top == was.top && g.fontPx <= was.fontPx);
        }
    }
    assert(N3OvpKeep(1800, 400, 330, 1920) == 1730 && N3OvpKeep(1500, 330, 330, 1920) == 1500 && N3OvpKeep(10, 3000, 330, 1920) == 0);
    assert(N3OvpGeom(3440, 1440, 0, 0, 100).x == 440 && N3OvpGeom(3840, 2160, 500, 500, 200).fontPx == 88);
}
static void Ini(void) {
    char dir[MAX_PATH], f[MAX_PATH], t[16];
    GetTempPathA(sizeof dir, dir); GetTempFileNameA(dir, "ovp", 0, f);
    N3Ovp o = {&k_a};
    LONG seen = 0;
    assert(N3OvpGet(&o, N3OVP_X) == 830 && N3OvpAlpha(&o) == 235 && !N3OvpNew(&o, &seen));  // before the first read: the defaults
    assert(N3OvpLoad(&o, f) && N3OvpNew(&o, &seen) && !N3OvpNew(&o, &seen));                 // an empty file: the defaults
    for (int i = 0; i < N3OVP_N; ++i) assert(N3OvpGet(&o, i) == k_a.v[i].def);
    assert(!N3OvpLoad(&o, f) && !N3OvpNew(&o, &seen));                                       // nothing changed: nothing is painted again
    WritePrivateProfileStringA("Mod", "X", "400", f); WritePrivateProfileStringA("Mod", "Opacity", "5", f); WritePrivateProfileStringA("Mod", "Y", "7000", f);
    assert(N3OvpLoad(&o, o.ini) && N3OvpNew(&o, &seen) && N3OvpGet(&o, N3OVP_X) == 400 && N3OvpGet(&o, N3OVP_OPACITY) == 20 && N3OvpGet(&o, N3OVP_Y) == 220);
    assert(N3OvpSet(&o, N3OVP_SIZE, 1000) == 300 && N3OvpNew(&o, &seen) && GetPrivateProfileIntA("Mod", "Size", 0, f) == 300);
    GetPrivateProfileStringA("Mod", "Y", "", t, sizeof t, f); assert(!strcmp(t, "7000"));    // only the row that was changed is written
    N3Ovp n = {&k_a};
    assert(N3OvpSet(&n, N3OVP_X, 10) == 10 && N3OvpGet(&n, N3OVP_Y) == 220 && N3OvpGet(&n, N3OVP_OPACITY) == 92);  // set before a load
    DeleteFileA(f);
}
int main(void) { Values(); Words(); Places(); Ini(); printf("overlay_place_test: PASS\n"); return 0; }
