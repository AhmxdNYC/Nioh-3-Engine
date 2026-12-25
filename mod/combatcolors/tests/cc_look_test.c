// cc_look_test.c - lasts, size and thickness in a made-up effect block (cc_look.h).  build.bat runs it.
// With the name of a block file (effect data of the game, not in the repo) it says what would change in it and that 100 percent changes nothing.
#include <stdio.h>
#include <stdlib.h>
#include "../cc_look.h"
static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint8_t m[0x8000], was[0x8000]; static uint32_t at;
static uint8_t* New(uint32_t n) { uint8_t* p = m + at; at += (n + 15) & ~15u; return p; }
static void To(uint8_t* slot, uint8_t* t) { ApSrcSetI(slot, (int32_t)(t - slot)); }
static uint8_t* List(uint8_t* count, uint8_t* table, int n) { uint8_t* l = New(4 * (uint32_t)n); ApSrcSetI(count, n); To(table, l); return l; }
static uint8_t* g_smp[8]; static int g_n;
static uint8_t* Group(int type, int w, int h) {  // w, h = where the particle has its size, -1 = nowhere
    uint8_t *g = New(0x240), *s = g_smp[g_n++] = New(0x100); ApSrcSetI(g + 4, type); To(g + 0x14, s);
    for (int f = 0; f < 76; ++f) ApSrcSetI(g + 0x20 + 4 * f, -1);
    ApSrcSetI(g + 0x20 + 16, 324); ApSrcSetI(g + 0x20 + 4 * 33, w); ApSrcSetI(g + 0x20 + 4 * 34, h);
    if (w > 0) ApSrcSetF(s + w, 10.f);
    if (h > 0) ApSrcSetF(s + h, 20.f);
    return g;
}
static uint8_t* Factory(uint8_t* g) { uint8_t *q = New(0x50), *e = New(0x30); To(q + 0x20, g); To(q + 0x44, e); return q; }
static uint8_t* Expr(uint8_t* q) { return q + 0x44 + ApSrcI(q + 0x44) + 0xC; }
static void Num(uint8_t* e, int kind, float a, float b) { ApSrcSetI(e, kind); ApSrcSetF(e + 4, a); ApSrcSetF(e + 8, b); }
static void Times(uint8_t* e, int field, float a) { ApSrcSetI(e, 13); ApSrcSetI(e + 4, 1); ApSrcSetI(e + 8, field); Num(e + 12, 0, a, 0.f); }
static uint8_t *set, *f[6], *band, *trail;
static void Make(int bandInList) {  // flash, light, list(sparks: own life, smoke: half of the list's), band (in a list of its own or not)
    memset(m, 0, sizeof m); at = 0; g_n = 0; set = New(0x40);
    uint8_t *flash = Group(0, 0x34, 0x34), *light = Group(10, 0x44, -1), *list = Group(3, 0x34, -1), *a = Group(7, 0x34, 0x38), *b = Group(7, 0x34, -1);
    band = Group(6, 0x90, 0x8C); ApSrcSetI(band + 0x230, 11 << 16); ApSrcSetF(band + 0x234, .02f); trail = Group(3, 0x34, -1);
    uint8_t* const own[4] = {flash, light, list, bandInList ? trail : band};
    uint8_t* l = List(set + 0x10, set + 0x20, 4); for (int i = 0; i < 4; ++i) To(l + 4 * i, own[i]);
    l = List(set + 0xC, set + 0x1C, 4); for (int i = 0; i < 4; ++i) { f[i] = Factory(own[i]); To(l + 4 * i, f[i]); Num(Expr(f[i]), 0, 1.f, 0.f); }
    Num(Expr(f[0]), 2, .5f, .1f); Num(Expr(f[1]), 0, 1e6f, 0.f);  // the light stays until it is ended
    l = List(list + 0x220, list + 0x230, 2); To(l, a); To(l + 4, b);
    l = List(list + 0x21C, list + 0x22C, 2); f[4] = Factory(a); f[5] = Factory(b); To(l, f[4]); To(l + 4, f[5]); Num(Expr(f[4]), 0, .4f, 0.f); Times(Expr(f[5]), 324, .5f);
    if (bandInList) {  // next to the band a part with half of the list's life
        l = List(trail + 0x220, trail + 0x230, 2); To(l, band); To(l + 4, b); ApSrcSetI(list + 0x220, 1);
        l = List(trail + 0x21C, trail + 0x22C, 1); To(l, f[5]); ApSrcSetI(list + 0x21C, 1);
    }
    ApSrcSetI(set, (int)at); memcpy(was, m, sizeof m);
}
static int Near(const uint8_t* p, float v) { const float x = ApSrcF(p); return x > v * .999f && x < v * 1.001f; }
static CcLookSeen seen[CCLK_SEEN]; static uint32_t next; static CcLookRun r;
static int Run(int life, int size, int thick) { const CcLook k = {life, size, thick}; const ApSrcBlock b = {set, set + ApSrcI(set)}; return CcLookBlock(&k, &b, seen, &next, &r); }
static int File(const char* name) {
    FILE* h = fopen(name, "rb"); if (!h) return 2;
    static uint8_t d[8 << 20], o[8 << 20]; const size_t n = fread(d, 1, sizeof d, h); fclose(h); int blocks = 0, life = 0, size = 0, bands = 0, moved = 0;
    for (size_t a = 0; a + 0x40 < n; a += 4) {
        const int32_t s = ApSrcI(d + a), c = ApSrcI(d + a + 0x10), t = ApSrcI(d + a + 0x20); if (s <= 0x100 || (size_t)s > n - a || c <= 0 || c > 64 || t <= 0 || t >= 0x400) continue;
        const ApSrcBlock b = {d + a, d + a + s}; int ok = 1;
        for (int i = 0; i < c && ok; ++i) { uint8_t* g = CcLookItem(&b, d + a + 0x10, d + a + 0x20, (uint32_t)i, 0x1F0); ok = g && ApSrcI(g + 4) >= 0 && ApSrcI(g + 4) < 27 && g + 0x18 + ApSrcI(g + 0x18) == d + a; }
        if (!ok) continue;
        set = d + a; memcpy(o, d, n); ++blocks; memset(seen, 0, sizeof seen); if (Run(100, 100, 100) || memcmp(o, d, n)) ++g_bad;
        Run(200, 150, 180); life += r.life; size += r.size; bands += r.band; for (size_t i = 0; i < n; i += 4) moved += memcmp(o + i, d + i, 4) != 0;
        if (memcmp(o, d, a) || memcmp(o + a + s, d + a + s, n - a - (size_t)s)) ++g_bad;  // nothing outside of the block
        a += (size_t)s - 4;
    }
    printf("%s: %d blocks, %d lives, %d sizes, %d widths, %d numbers changed\n", name, blocks, life, size, bands, moved); return g_bad != 0;
}
int main(int argc, char** argv) {
    if (argc > 1) return File(argv[1]);
    for (int k = 0; k < 2; ++k) { Make(k); CHECK(!Run(100, 100, 100) && !memcmp(m, was, sizeof m)); }
    Make(0); CHECK(Run(200, 150, 300));
    CHECK(Near(Expr(f[0]) + 4, 1.f) && Near(Expr(f[0]) + 8, .2f) && Near(Expr(f[1]) + 4, 1e6f) && Near(Expr(f[2]) + 4, 2.f) && Near(Expr(f[4]) + 4, .8f));
    CHECK(Near(Expr(f[5]) + 16, .5f));                          // half of the list's life, which is longer already
    CHECK(Near(Expr(f[3]) + 4, 1.f) && Near(band + 0x234, .04f) && ApSrcI(band + 0x230) >> 16 == 11);  // the band: the way it shows, not its life
    CHECK(Near(g_smp[0] + 0x34, 30.f) && Near(g_smp[1] + 0x44, 15.f) && Near(g_smp[2] + 0x34, 10.f) && Near(g_smp[3] + 0x34, 15.f) && Near(g_smp[3] + 0x38, 30.f) && Near(g_smp[4] + 0x34, 15.f));
    CHECK(Near(g_smp[5] + 0x8C, 60.f) && Near(g_smp[5] + 0x90, 10.f));
    memcpy(was, m, sizeof m); CHECK(!Run(200, 150, 300) && !memcmp(m, was, sizeof m));  // set up once more: not twice as much
    ApSrcSetF(Expr(f[0]) + 4, .5f); CHECK(Run(200, 100, 100) && Near(Expr(f[0]) + 4, 1.f));  // a fresh block at the same place
    Make(1); memset(seen, 0, sizeof seen); CHECK(Run(200, 100, 100));
    CHECK(Near(Expr(f[3]) + 4, 1.f) && Near(Expr(f[5]) + 16, 1.f) && Near(band + 0x234, .04f));  // a list with a band keeps its life, the other parts in it get theirs
    CHECK(Near(g_smp[5] + 0x8C, 20.f) && Near(g_smp[0] + 0x34, 20.f));
    Make(0); memset(seen, 0, sizeof seen); CHECK(Run(100, 100, 50) && Near(g_smp[5] + 0x8C, 10.f)); memcpy(g_smp[5] + 0x8C, was + (g_smp[5] + 0x8C - m), 4); CHECK(!memcmp(m, was, sizeof m));  // only the width
    // damaged blocks: never outside, never without end
    srand(7); static uint8_t whole[sizeof m]; Make(1); memcpy(whole, m, sizeof m); const uint32_t end = at;
    for (int n = 0; n < 200000; ++n) {
        memcpy(m, whole, sizeof m); memset(seen, 0, sizeof seen); set = m;
        for (int i = 0; i < 4; ++i) ApSrcSetI(m + 4 + 4 * (rand() % (int)(end / 4 - 1)), rand() % 3 ? rand() % 0x900 - 0x400 : (int)((unsigned)rand() << 17 ^ (unsigned)rand()));
        Run(300, 200, 300); for (uint32_t i = end; i < sizeof m; ++i) if (m[i]) { ++g_bad; printf("FAIL: wrote outside in round %d\n", n); n = 200000; break; }
    }
    uint32_t until[CCLK_LONG] = {0}; int n = 0;
    for (int i = 0; i < 40; ++i) n += CcLookRoom(until, 300, 1000);
    CHECK(n == CCLK_LONG && CcLookRoom(until, 100, 1000) && !CcLookRoom(until, 200, 2700) && CcLookRoom(until, 200, 2900));
    CHECK(CcLookCopies(.5f, .1f, 100) == .5f && CcLookCopies(.4f, .1f, 200) == .8f && CcLookCopies(.5f, .1f, 300) > 1.19f && CcLookCopies(.5f, .1f, 300) < 1.21f && CcLookCopies(2.f, .1f, 300) == 2.f && CcLookCopies(.5f, 0.f, 300) == 1.5f && CcLookCopies(.5f, .1f, 50) == .25f);
    printf("cc_look_test: %s\n", g_bad ? "FAILED" : "all good"); return g_bad != 0;
}
