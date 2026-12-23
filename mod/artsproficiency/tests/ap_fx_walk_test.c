// ap_fx_walk_test.c - the game side of the ki colour (ap_fx_game.h) on a made-up effect with the game's layout: only the effect with our id
// gets our painter, every particle group of it is found, off gives the game's own bytes, on tints, the log sees the start.  build.bat runs it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uintptr_t B;
static int g_lines, g_mod_on = 1, g_bad;
static void Log(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); ++g_lines; }
static uint32_t Grva(uint32_t r) { (void)r; return 0; }
static uint64_t ApNone(uint64_t c, uint32_t i) { (void)c; (void)i; return 0; }
#define GrFn(r) ((uintptr_t)ApNone)
static int Rd64(uintptr_t a, uint64_t* o) { *o = *(uint64_t*)a; return 1; }
static int HookChainIf(void** s, uint32_t r, const uint8_t* st, int n, int h, void* d, int* c, int* rc) { (void)s; (void)r; (void)st; (void)n; (void)h; (void)d; (void)c; (void)rc; return 0; }
static uint64_t g_me;
static uint64_t PlayerChar(void) { return g_me; }
static int MtModOn(void) { return g_mod_on; }
static int ApCodeOk(void) { return 1; }
static char g_ap_ini[MAX_PATH];
static uint32_t g_preview;
static void ApFxPreviewShow(uint32_t c) { g_preview = c; }
#include "../ap_fx_game.h"
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint8_t g_mem[0x20000] __attribute__((aligned(16)));
static uint32_t g_at;
static uint8_t* New(uint32_t n) { uint8_t* p = g_mem + g_at; g_at += (n + 15) & ~15u; return p; }
static void P(uint8_t* at, const void* v) { memcpy(at, &v, 8); }
static void I(uint8_t* at, int32_t v) { memcpy(at, &v, 4); }
static void Rel(uint8_t* table, int i, uint8_t* to) { uint8_t* s = table + *(int32_t*)table + 4 * i; I(s, (int32_t)(to - s)); }
static uint8_t* g_leaf[3];
static uint8_t* g_list;
static void GameFade(uint8_t* g, uint8_t* p) { (void)g; p[0x33] = 9; }
static uint8_t* GameColour(uint8_t* g, uint8_t* p) { (void)g; return p + 0x30; }
static uint8_t* GameNoColour(uint8_t* g, uint8_t* p) { (void)g; (void)p; return 0; }
static void GameSetup(uint8_t* r) { (void)r; for (int i = 0; i < 3; ++i) P(g_leaf[i] + 0x180, (void*)GameFade); P(g_leaf[1] + 0x180, 0); }
static uint8_t* Record(uint32_t id) {  // list(leaf 0, list(leaf 2), leaf 1): leaf 1 is a kind the game gives no fade
    uint8_t *r = New(0x240), *a = New(0x40), *b = New(0x100), *e = New(0x400), *items = New(16), *it = New(0x100), *set = New(0x40), *list = New(0x260), *sub = New(0x260);
    P(r, a); P(a + 0x28, b); P(b + 0xA0, e); I(r + 0x60, (int32_t)id); I(r + 0x64, 77); *(float*)(r + 0x88) = 30.f;
    I(e + 0xC8, 1); P(e + 0x148, items); I(e + 0x150, 1); P(items, it); I(it + 0x80, 1); P(it + 0x90, set);
    I(set + 0x10, 1); I(set + 0x20, 4); Rel(set + 0x20, 0, list);
    for (int i = 0; i < 3; ++i) { g_leaf[i] = New(0x240); I(g_leaf[i] + 0xB0, -1); I(g_leaf[i] + 0xB4, -1); I(g_leaf[i] + 0xB8, -1); }
    I(g_leaf[2] + 4, 13); I(g_leaf[2] + 0xB0, 0x60);
    I(list + 4, 3); I(list + 0x220, 3); I(list + 0x230, 4); Rel(list + 0x230, 0, g_leaf[0]); Rel(list + 0x230, 1, sub); Rel(list + 0x230, 2, g_leaf[1]);
    I(sub + 4, 8); I(sub + 0x220, 1); I(sub + 0x230, 4); Rel(sub + 0x230, 0, g_leaf[2]);
    g_list = list;
    return r;
}
static void* Cb(int i) { return *(void**)(g_leaf[i] + 0x180); }
int main(void) {
    static uint8_t types[APFX_TYPES * 0x170];
    for (int i = 0; i < APFX_TYPES; ++i) P(types + 0x170 * i, i == 13 ? (void*)GameNoColour : (void*)GameColour);
    g_fx_fade = GameFade; g_fx_setup = GameSetup; g_fx_types = types; g_fx_ids[0] = 500; g_fx_nids = 1;
    ApFxSetup(Record(501));
    CHECK(Cb(0) == (void*)GameFade && Cb(2) == (void*)GameFade && !Cb(1) && !g_fx_painted && g_fx_head == 0);
    ApFxSetup(Record(500));
    CHECK(Cb(0) == (void*)ApFxPaint && Cb(2) == (void*)ApFxPaint && !Cb(1) && !g_fx_painted);
    uint8_t p[0x80], q[0x80]; memset(p, 0, sizeof p); p[0x30] = 200; p[0x31] = 100; p[0x32] = 50; memcpy(q, p, sizeof p); q[0x33] = 9;
    ApFxPaint(g_leaf[0], p); CHECK(!memcmp(p, q, sizeof p));  // off: only what the game wrote
    g_fx_color = (LONG)ApFxPack(0, 100, 100); g_mod_on = 0;
    ApFxPaint(g_leaf[0], p); CHECK(!memcmp(p, q, sizeof p));  // mod off
    ApFxTick(1); CHECK(!g_fx_painted && g_lines == 0);  // no colour set: nothing is said
    g_mod_on = 1; ApFxPaint(g_leaf[0], p); q[0x30] = q[0x31] = 0; q[0x32] = 200; CHECK(!memcmp(p, q, sizeof p) && g_fx_painted == 1);
    ApFxTick(2); CHECK(g_fx_painted == 2 && g_lines == 1);
    ApFxPaint(g_leaf[0], p); CHECK(!memcmp(p, q, sizeof p));
    ApFxSetup(Record(500)); ApFxTick(3); CHECK(g_fx_painted == 2 && g_lines == 1);  // said once
    *(float*)(p + 0x60) = .5f; memcpy(q, p, sizeof p); ApFxPaint(g_leaf[2], p); CHECK(!memcmp(p, q, sizeof p));  // no colour bytes, a red field
    g_fx_log = 1; { uint8_t* r = Record(501); uint64_t vt = 0; g_me = (uint64_t)&vt; memcpy(r + 8, &g_me, 8); ApFxSetup(r); }
    CHECK(Cb(0) == (void*)GameFade && g_fx_head == 1 && g_fx_ring[0].seq == 1 && g_fx_ring[0].id == 501 && g_fx_ring[0].handle == 77);
    CHECK(g_fx_ring[0].groups == 4 && g_fx_ring[0].hooked == 2 && g_fx_ring[0].owner == g_me);
    { uint8_t me[0x400] = {0}; g_me = (uint64_t)me; ApFxLogTick(5000); }
    CHECK(g_fx_read == 1 && g_fx_stats.n == 1 && g_fx_stats.s[0].off == 1 && g_lines > 2);
    { uint8_t* r = Record(500); *(float*)(r + 0x88) = 0.f; ApFxSetup(r); }
    CHECK(g_fx_head == 2 && g_fx_ring[1].groups == 0);
    printf(g_bad ? "ap_fx_walk_test: %d FAILED\n" : "ap_fx_walk_test: PASS\n", g_bad);
    return g_bad != 0;
}
