// ap_fx_source_test.c - the colour sources (common/effect_source.h) on made-up groups: what the game's create and update shaders would compute from the
// block afterwards is our colour, alpha and everything else stay, and a group we do not fully know is left as it is.  build.bat runs it.
#include "../ap_fx_calc.h"
#include "../../common/effect_source.h"
#include <stdio.h>
static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint8_t m[0x4000], was[0x4000];
static ApSrcBlock b = {m, m + sizeof m};
static uint8_t *g = m + 0x100, *sample = m + 0x400, *fac = m + 0x500;
static void Rel(uint8_t* s, uint8_t* to) { ApSrcSetI(s, (int32_t)(to - s)); }
static uint8_t* Mod(int ch) { return m + 0x600 + 0x40 * ch; }
static uint8_t* Op(int i) { return m + 0x800 + 0x100 * i; }
static void Group(int type, int ops) {
    const int light = type == 10; memset(m, 0, sizeof m); ApSrcSetI(m, sizeof m);
    ApSrcSetI(g + 4, type); ApSrcSetI(g + 8, 0x372); Rel(g + 0x14, sample); ApSrcSetI(m + 0xC, 1); Rel(m + 0x1C, m + 0x80); Rel(m + 0x80, fac);
    for (int i = 0; i < 4; ++i) { Rel(fac + 92 + 4 * i, Mod(i)); ApSrcSetF(Mod(i) + 16, 1.f); }
    const int at = light ? 0x204 : 0x208; ApSrcSetI(g + at, ops); Rel(g + at + 4, m + 0x700); for (int i = 0; i < ops; ++i) Rel(m + 0x700 + 4 * i, Op(i));
}
static void Curve(int i, int light, int kind, int to, int src, int shape, float a, float x, float z, float w) {
    uint8_t* o = Op(i); const int p = light ? 48 : 64; ApSrcSetI(o + 4, kind); ApSrcSetI(o + 8, to); if (!light) ApSrcSetI(o + 20, src);
    ApSrcSetI(o + (light ? 16 : 32), 0x9C); ApSrcSetI(o + (light ? 36 : 52), shape); ApSrcSetF(o + p, a); ApSrcSetF(o + p + 4, x); ApSrcSetF(o + p + 8, z); ApSrcSetF(o + p + 12, w);
}
// the shaders: colour channel at age t, 0 R 1 G 2 B 3 A (create: sample x factor, update: the curves over it)
static float Shader(int ch, float t) {
    const int light = ApSrcI(g + 4) == 10, at = light ? 0x204 : 0x208, p = light ? 48 : 64;
    float v = light ? ApSrcF(sample + 48 + 4 * ch) : sample[0x30 + (ch == 3 ? 3 : 2 - ch)] / 255.f;
    if (!light || ch < 3) v *= ApSrcF(Mod(ch) + 16);
    for (int i = 0; i < ApSrcI(g + at); ++i) {
        const uint8_t* o = Op(i); if (ApSrcI(o + 8) != (light ? 48 + 4 * ch : ch == 3 ? 51 : 50 - ch)) continue;
        if (ApSrcI(o + (light ? 36 : 52))) return -1.f;  // no straight curve: not in this test's shader
        float x = t * ApSrcF(o + p + 4) + ApSrcF(o + p); x = x < 0.f ? 0.f : x > 1.f ? 1.f : x; v = x * ApSrcF(o + p + 12) + ApSrcF(o + p + 8);
    }
    return v;
}
static int Is(float t, float r, float gr, float bl) { const float d[3] = {Shader(0, t) - r, Shader(1, t) - gr, Shader(2, t) - bl}; for (int i = 0; i < 3; ++i) if (d[i] > .005f || d[i] < -.005f) { printf("  %f %f %f\n", Shader(0, t), Shader(1, t), Shader(2, t)); return 0; } return 1; }
int main(void) {
    const uint32_t red = ColorPack(0, 100, 100), white50 = ColorPack(0, 0, 50); uint32_t w = 0;
    static const int types[] = {0, 1, 2, 7};
    for (int k = 0; k < 4; ++k) {
        Group(types[k], 0); sample[0x30] = 255; sample[0x31] = 128; sample[0x32] = 64; sample[0x33] = 77; memcpy(was, m, sizeof m);
        CHECK(ApSrcCard(0, g, &b, &w) && w == 0x4080FF && !memcmp(m, was, sizeof m));   // only looked
        CHECK(ApSrcCard(red, g, &b, 0) && Is(0, 1, 0, 0) && sample[0x33] == 77);
        CHECK(ApSrcCard(white50, g, &b, 0) && Is(0, .5f, .5f, .5f));
    }
    // the colour sits in the factors and the sample is white; one factor is random around its value
    Group(0, 0); memset(sample + 0x30, 255, 4); ApSrcSetF(Mod(0) + 16, 0.f); ApSrcSetF(Mod(1) + 16, .5f); ApSrcSetF(Mod(2) + 16, .8f); ApSrcSetI(Mod(2) + 12, 2); ApSrcSetF(Mod(3) + 16, .3f);
    CHECK(ApSrcCard(red, g, &b, &w) && w == 0xFFFFFF); ApSrcFactories(&b); CHECK(Is(0, .8f, 0, 0) && ApSrcI(Mod(2) + 12) == 0 && ApSrcF(Mod(3) + 16) == .3f);
    Group(0, 0); for (int i = 0; i < 3; ++i) { ApSrcSetI(Mod(i) + 12, 13); ApSrcSetF(Mod(i) + 16, 0.f); } memcpy(was, m, sizeof m); ApSrcFactories(&b); CHECK(!memcmp(m, was, sizeof m));  // the pulse's own: no hue
    ApSrcSetI(Mod(1) + 16, 1); ApSrcFactories(&b); CHECK(ApSrcI(Mod(0) + 12) == 0 && ApSrcF(Mod(1) + 16) == 1.f && ApSrcF(Mod(2) + 16) == 1.f);  // from the source: ours
    // straight curves for all three channels: the way from bright to dark stays, alpha has its own
    Group(0, 4); memset(sample + 0x30, 255, 4);
    Curve(0, 0, 7, 48, 0, 0, 0, 2, .9f, -.8f); Curve(1, 0, 8, 49, 0, 0, 0, 2, .5f, -.4f); Curve(2, 0, 7, 50, 0, 0, 0, 2, .2f, 0); Curve(3, 0, 7, 51, 0, 0, 0, 1, 1, -1);
    CHECK(ApSrcCard(red, g, &b, 0) && Is(0, .9f, 0, 0) && Is(.5f, .2f, 0, 0) && Shader(3, .25f) == .75f);
    // other curves: our colour all the time
    Group(7, 3); memset(sample + 0x30, 255, 4); Curve(0, 0, 7, 48, 30, 11, 1, 2, 3, 4); Curve(1, 0, 7, 49, 0, 5, 1, 2, 3, 4); Curve(2, 0, 8, 50, 2, 0, 0, 1, 0, 1);
    CHECK(ApSrcCard(red, g, &b, 0) && Is(0, 1, 0, 0) && Is(.7f, 1, 0, 0) && ApSrcI(Op(0) + 20) == 0);
    Group(0, 2); memset(sample + 0x30, 255, 4); Curve(0, 0, 0, 48, 0, 0, 0, 1, 0, 1); Curve(1, 0, 7, 48, 0, 0, 0, 1, 1, -1); memcpy(was, Op(0), 0x60);
    CHECK(ApSrcCard(red, g, &b, 0) && !memcmp(was, Op(0), 0x60) && ApSrcF(Op(1) + 72) == 0.f && ApSrcF(Op(1) + 76) == 0.f);   // kind 0 writes no byte: not touched
    // the light: floats R, G, B, brighter than 1 stays so
    Group(10, 0); ApSrcSetF(sample + 48, 1.f); ApSrcSetF(sample + 52, 2.f); ApSrcSetF(sample + 56, 4.f); ApSrcSetF(sample + 60, 9.f);
    CHECK(ApSrcCard(red, g, &b, 0) && Is(0, 4, 0, 0) && ApSrcF(sample + 60) == 9.f);
    Group(10, 3); Curve(0, 1, 0, 48, 0, 0, 0, 1, 3, -3); Curve(1, 1, 0, 52, 0, 0, 0, 1, 1, -1); Curve(2, 1, 0, 56, 0, 0, 0, 1, 6, -6);
    CHECK(ApSrcCard(red, g, &b, 0) && Is(0, 6, 0, 0) && Is(.5f, 3, 0, 0));
    // the pulse's light: kind 3 x a copy of the created colour. The curves stay, the sample is ours; without the copy the curves become ours
    #define LIGHT3() do { Group(10, 3); for (int i = 0; i < 3; ++i) { ApSrcSetF(sample + 48 + 4 * i, 2.f); Curve(i, 1, 3, 48 + 4 * i, 0, 3, 0, 5, -.25f, 1.25f); ApSrcSetI(Op(i) + 24, 76 + 4 * i); \
        ApSrcSetI(g + 0x20 + 4 * (36 + i), 48 + 4 * i); ApSrcSetI(g + 0x20 + 4 * (51 + i), 76 + 4 * i); ApSrcSetI(m + 0x3000 + 4 + 4 * i, 15 | (51 + i) << 16); } Rel(g + 0x1C, m + 0x3000); ApSrcSetI(m + 0x3000, 3); } while (0)
    LIGHT3(); memcpy(was, Op(0), 0x300); CHECK(ApSrcCard(red, g, &b, 0) && !memcmp(was, Op(0), 0x300) && ApSrcF(sample + 48) == 2.f && ApSrcF(sample + 52) == 0.f && ApSrcF(sample + 56) == 0.f);
    LIGHT3(); ApSrcSetI(m + 0x3000, 2); CHECK(ApSrcCard(red, g, &b, 0) && ApSrcI(Op(0) + 4) == 0 && Is(.5f, 2, 0, 0));
    // not known: nothing is changed
    Group(11, 0); memcpy(was, m, sizeof m); CHECK(!ApSrcCard(red, g, &b, 0) && !memcmp(m, was, sizeof m));
    Group(10, 1); Curve(0, 1, 8, 48, 0, 0, 0, 1, 1, 0); memcpy(was, m, sizeof m); CHECK(!ApSrcCard(red, g, &b, 0) && !memcmp(m, was, sizeof m));
    Group(0, 1); Rel(m + 0x700, m + sizeof m - 8); memcpy(was, m, sizeof m); CHECK(!ApSrcCard(red, g, &b, 0) && !memcmp(m, was, sizeof m));
    Group(0, 1); ApSrcSetI(g + 0x208, 5000); CHECK(!ApSrcCard(red, g, &b, 0));
    Group(0, 0); ApSrcSetI(g + 0x14, 0x100000); CHECK(!ApSrcCard(red, g, &b, 0));
    printf(g_bad ? "ap_fx_source_test: %d FAILED\n" : "ap_fx_source_test: PASS\n", g_bad);
    return g_bad != 0;
}
