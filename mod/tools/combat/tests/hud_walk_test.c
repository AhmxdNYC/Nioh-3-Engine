// hud_walk_test.c - N3CB_WALK_HUD (combat_kibar.h) on a made-up UI object: a HUD painter gets the quads without a boss Ki bar, the boss Ki
// bar painters do not, and with nobody asking for the HUD the walk is as it was. Then the Boss Rush heat: what the mod adds to the UI's vertices
// and indices, and when it is drawn.  build.bat runs it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../combat_calc.h"
static uintptr_t B; static N3CbTable g_cb; static volatile LONG g_cb_caps;
#define Log(...) ((void)0)
#define PSkip_Off(a, b, c) ((void)0)
static uint32_t Grva(uint32_t r) { return r; }
static uint64_t NoWidget(uint64_t el) { (void)el; return 0; }
static uint8_t g_us[0x380]; static int g_draws; static uint32_t g_draw[5]; static uint64_t g_ctx;  // g_UiSettings; the last draw
static void DrawIndexed(uint64_t c, uint32_t kind, uint32_t a, uint32_t b, uint32_t start, uint32_t count) { ++g_draws; g_ctx = c; g_draw[0] = kind; g_draw[1] = a; g_draw[2] = b; g_draw[3] = start; g_draw[4] = count; }
#define GrFn(r) ((r) == 0x1D42D8 ? (uintptr_t)DrawIndexed : (uintptr_t)NoWidget)
static int GrRd64(uint32_t r, uint64_t* o) { *o = r == 0x4BD0AC0 ? (uint64_t)g_us : 0; return *o != 0; }
static int CbClaim(uintptr_t s, uint32_t n, const char* w) { (void)s; (void)n; (void)w; return 0; }
static uint8_t* g_near; static uint8_t* CbNear(void* s) { (void)s; return g_near; }
#include "../../../shared/freeze_guard.h"
#include "../combat_kibar.h"
static float g_press; static float CbRushHeat(void) { return g_press; }
static int g_bad, g_boss, g_hud; static uint32_t g_boss_want, g_hud_want; static uint64_t g_seen[8]; static uint8_t* g_at[8];
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint32_t WantBoss(void* c) { (void)c; return g_boss_want; }
static uint32_t WantHud(void* c) { (void)c; return g_hud_want; }
static int QuadBoss(void* c, uint8_t* q, uint64_t el, uint32_t f) { (void)c; (void)q; (void)el; (void)f; ++g_boss; return 0; }
static int QuadHud(void* c, uint8_t* q, uint64_t el, uint32_t f) { (void)c; (void)f; g_at[g_hud & 7] = q; g_seen[g_hud++ & 7] = el; return 0; }
static int Type(uint64_t el) { (void)el; return 0; }
static uint64_t Group(uint64_t o, uint32_t i) { (void)i; return o + 8; }
static uint32_t Groups(uint64_t o) { (void)o; return 1; }
// KiBarFastWalk must paint the same bytes: made-up UI pictures (boss bar rows on every strip and near its edges, other quads) through both walks.
static unsigned g_r = 7; static unsigned Rnd(unsigned n) { g_r = g_r * 1103515245u + 12345u; return (g_r >> 16) % n; }
static void MakeQuad(uint8_t* q) {
    static const float strip[] = {0.0f, 0.062f, 0.188f, 0.375f, 0.438f, 0.5f, 0.625f, 0.688f, 0.3651f, 0.3849f, 0.3649f, 0.3851f, -0.0099f, 0.0099f, 0.9f};
    static const float dv[] = {0.058f, 0.0625f, 0.0451f, 0.0699f, 0.0449f, 0.0701f, 1.0f}, hs[] = {12, 10.1f, 13.9f, 9.9f, 14.1f, 6, 24, 200};
    const float w = Rnd(4) ? 881.0f : (float)(20 + Rnd(900)), h = hs[Rnd(3) ? 0 : Rnd(8)], u = Rnd(2) ? 0.0f : 0.212f, v = strip[Rnd(15)], d = dv[Rnd(3) ? 0 : Rnd(7)];
    for (int k = 0; k < 4; ++k) {
        float* f = (float*)(q + k * 0x2C); memset(f, 0, 0x2C);
        f[0] = (k & 1) ? w / 2 : -w / 2; f[1] = (k & 2) ? -h / 2 : h / 2; f[3] = u + ((k & 1) ? 0.645f : 0); f[4] = v + ((k & 2) ? d : 0); *(uint32_t*)(f + 9) = Rnd(65536) * 65537u;
    }
}
// NfStrip reads the strip first; the answer must be the one of the old order (all six floats, then the test), for any bits.
static int OldStrip(const uint8_t* q, float want) {
    const float* f = (const float*)q; float y0 = f[1], y1 = f[22 + 1], v0 = f[4], v2 = f[22 + 4];
    float h = y0 > y1 ? y0 - y1 : y1 - y0, dv = v2 - v0, w = f[11] - f[0]; if (w < 0) w = -w;
    int shape = (h > 10.0f && h < 14.0f) || (h > 1.0f && w > 100.0f && w / h > 55.0f && w / h < 95.0f);
    return shape && dv > 0.045f && dv < 0.070f && v0 > want - 0.010f && v0 < want + 0.010f;
}
static void StripSame(void) {
    static const float want[] = {0.0f, 0.375f, 0.438f, 0.5f, 0.625f, 0.688f}; static const int at[] = {0, 1, 4, 11, 23, 26}; int yes = 0;
    for (int it = 0; it < 2000000; ++it) {
        uint8_t q[0xB0]; MakeQuad(q); float* f = (float*)q;
        if (!Rnd(4)) { const uint32_t odd[] = {0x7FC00000u, 0x7F800000u, 0xFF800000u, 0x80000000u, 1u, (Rnd(65536) << 16) | Rnd(65536)}; *(uint32_t*)&f[at[Rnd(6)]] = odd[Rnd(6)]; }
        if (!Rnd(4)) *(uint32_t*)&f[at[Rnd(6)]] += Rnd(3) - 1u;  // the neighbouring float
        for (int s = 0; s < 6; ++s) { const int o = OldStrip(q, want[s]), n = NfStrip(q, want[s]); yes += o; if (o != n) { ++g_bad; printf("FAIL NfStrip %g: %d, was %d\n", want[s], n, o); return; } }
    }
    CHECK(yes > 10000);
}
static int g_idle_calls; static uint32_t WantNothing(void* c) { (void)c; return 0; }
static int QuadIdle(void* c, uint8_t* q, uint64_t el, uint32_t f) { (void)c; (void)q; (void)el; (void)f; ++g_idle_calls; return 0; }
static void FastSame(uint8_t* obj, uint8_t* node0, void** el) {
    enum { N = 60 }; static uint8_t nodes[N][0x30], src[N * 0xB0], a[N * 0xB0], b[N * 0xB0]; int painted = 0, calls[2] = {0, 0};
    for (int i = 0; i < N; ++i) { *(uint64_t*)(nodes[i] + 8) = i + 1 < N ? (uint64_t)nodes[i + 1] : (uint64_t)obj + 0x60; *(uint64_t*)(nodes[i] + 0x10) = (uint64_t)el; *(uint32_t*)(nodes[i] + 0x24) = 4; }
    *(uint64_t*)(obj + 0x28) = (uint64_t)nodes[0]; *(uint32_t*)(obj + 0x10C) = N;
    const int h = N3CbAdd(&g_cb, N3CB_KIND_KIBAR, 0, 100, (void*)WantNothing, (void*)QuadIdle, 0, 0, "idle");
    for (int it = 0; it < 4000; ++it) {
        const DWORD now = GetTickCount(); LONG quads[2]; static struct KcBar bars[2][4]; int n[2];
        for (int i = 0; i < N; ++i) MakeQuad(src + i * 0xB0);
        for (int fast = 0; fast < 2; ++fast) {
            uint8_t* to = fast ? b : a; memcpy(to, src, sizeof src);
            g_kb_fast = fast; g_ki_seen = now ? now : 1; g_idle_calls = 0;
            g_rk_vis = N3RK_HEAT; g_rk_at = (LONG)now; g_rk_live = 1;
            memset(&g_kc, 0, sizeof g_kc); g_kc_drawOk = 0; GoldWalk(obj, to);  // no heat: nothing is remembered
            if (g_kc_n || memcmp(to, src, sizeof src)) ++g_bad;
            g_rk_walkVis = 1; g_kb_fastNow = fast; g_rk_diagNow = 0; InterlockedExchange(&g_rk_walkQuads, 0);
            GoldWalkQuads(obj, to);                            // and once with heat
            quads[fast] = g_rk_walkQuads; calls[fast] += g_idle_calls; n[fast] = g_kc_n; g_kc_n = 0; memset(bars[fast], 0, sizeof bars[fast]);
            for (int i = 0; i < n[fast]; ++i) { bars[fast][i] = g_kc_bar[i]; bars[fast][i].q = (uint8_t*)(g_kc_bar[i].q - to); }
        }
        painted += quads[0] > 0;
        if (memcmp(a, b, sizeof a) || memcmp(a, src, sizeof a) || quads[0] != quads[1] || n[0] != n[1] || memcmp(bars[0], bars[1], sizeof bars[0])) { ++g_bad; printf("FAIL fast walk differs in picture %d (%ld / %ld fills)\n", it, quads[0], quads[1]); break; }
    }
    CHECK(painted > 2000); CHECK(calls[0] > 0 && calls[1] == 0);  // it did paint; a painter that wants nothing is not called
    N3CbRemove(&g_cb, h); g_kb_fast = 0; *(uint64_t*)(obj + 0x28) = (uint64_t)node0; *(uint32_t*)(obj + 0x10C) = 2;
}
// ---- the heat: a made-up UI object with a white HP picture (12 indices), then one group: HP bar, Ki fill, frame. The game's buffers have room left.
static float Opacity(uint64_t el) { (void)el; return 0.5f; }
static uint8_t h_obj[0x400], h_nd[4][0x30], h_layer[0x60], h_vb[0x4000], h_vb0[0x4000]; static uint16_t h_ib[2048], h_ib0[2048];
static void *h_vt[9], *h_el[1] = {h_vt}, *h_skipVt[9], *h_skip[1] = {h_skipVt}, *h_gv[4];
static int Skipped(uint64_t el) { (void)el; return 1; }
#define U32(b, o) (*(uint32_t*)((b) + (o)))
#define U64(b, o) (*(uint64_t*)((b) + (o)))
static void Bar(uint8_t* q, float v0) {
    for (int v = 0; v < 4; ++v) { float f[11] = {v & 1 ? 440.5f : -440.5f, v & 2 ? -6.0f : 6.0f, 0, v & 1 ? 0.645f : 0.0f, v0 + (v & 2 ? 0.058f : 0), 0, 0, 0, 0, 0, 9}; const uint32_t c = 0xFF80C0FFu; memcpy(&f[9], &c, 4); memcpy(q + v * 0x2C, f, sizeof f); }
}
static void Fresh(void) {
    memset(h_obj, 0, sizeof h_obj); memset(h_vb, 0xEE, sizeof h_vb); memset(h_ib, 0xEE, sizeof h_ib);
    h_vt[1] = (void*)Type; h_vt[8] = (void*)Opacity; h_skipVt[1] = (void*)Skipped; h_gv[1] = (void*)Group; h_gv[3] = (void*)Groups;
    for (int i = 0; i < 4; ++i) { U64(h_nd[i], 8) = i < 3 ? (uint64_t)h_nd[i + 1] : (uint64_t)h_obj + 0x60; U64(h_nd[i], 0x10) = i ? (uint64_t)h_el : (uint64_t)h_skip; U32(h_nd[i], 0x24) = i ? 4 : 8; U32(h_nd[i], 0x28) = i ? 6 : 12; }
    U64(h_obj, 0x28) = (uint64_t)h_nd[0]; U64(h_obj, 0x100) = (uint64_t)h_gv; U32(h_obj, 0x10C) = 3;
    Bar(h_vb, 0.9f); Bar(h_vb + 0xB0, 0.9f); Bar(h_vb + 2 * 0xB0, 0.0625f); Bar(h_vb + 3 * 0xB0, 0.375f); Bar(h_vb + 4 * 0xB0, 0.5f);
    for (int q = 0; q < 5; ++q) { const uint16_t b = (uint16_t)(q * 4), ix[6] = {b, (uint16_t)(b + 1), (uint16_t)(b + 2), (uint16_t)(b + 1), (uint16_t)(b + 3), (uint16_t)(b + 2)}; memcpy(h_ib + q * 6, ix, sizeof ix); }
    U64(h_obj, 0x358) = (uint64_t)(h_vb + 5 * 0xB0); U64(h_obj, 0x360) = (uint64_t)(h_ib + 30); U32(h_obj, 0x394) = sizeof h_vb; U32(h_obj, 0x398) = sizeof h_ib; U32(h_obj, 0x39C) = 5 * 0xB0; U32(h_obj, 0x3A0) = 60;
    g_us[0x368] = 1; U32(g_us, 0x370) = 0x2C; g_kc_drawOk = 1; g_draws = 0; g_kc_nofit = g_kc_miss = 0;
    g_ki_seen = GetTickCount() | 1; g_rk_vis = N3RK_HEAT; g_rk_at = (LONG)(GetTickCount() | 1); g_rk_live = 1; memset(g_kc_row, 0, sizeof g_kc_row); g_kc_row[0].row = 1; g_kc_row[0].at = GetTickCount(); g_kc_row[0].part = 0.5f;
}
static void Hot(double p) { g_press = (float)p; g_kc.p = p; g_kc.len = 0.5; g_kc.at = KcNow(); g_kc.on = 1; memcpy(h_vb0, h_vb, sizeof h_vb); memcpy(h_ib0, h_ib, sizeof h_ib); }
static int Untouched(void) { return !memcmp(h_vb, h_vb0, sizeof h_vb) && !memcmp(h_ib, h_ib0, sizeof h_ib) && U32(h_obj, 0x39C) == 5 * 0xB0 && U32(h_obj, 0x3A0) == 60 && U64(h_obj, 0x358) == (uint64_t)(h_vb + 5 * 0xB0) && U64(h_obj, 0x360) == (uint64_t)(h_ib + 30); }
static void After(uint32_t end, uint32_t count) { U32(h_layer, 0x58) = end; U64(h_layer, 0x40) = 0x1234; KcAfterDraw(h_layer, count); }
static DWORD WINAPI OtherThread(void* p) { (void)p; After(30, 18); return 0; }
static void Heat(void) {
    for (int fast = 0; fast < 2; ++fast) for (int pi = 2; pi <= 10; ++pi) {
        const double p = pi / 10.0; g_kb_fast = fast; Fresh(); Hot(p); GoldWalk(h_obj, h_vb);
        N3KcStop s[N3KC_STOPS]; const int n = N3KcStops(g_kc.p, g_kc.len, s) - 1;
        CHECK(n >= 1 && g_kc_n == 1 && g_kc_ready && g_kc_nofit == 0);
        CHECK(!memcmp(h_vb, h_vb0, 5 * 0xB0) && !memcmp(h_ib, h_ib0, 60));                                   // the game's own quads: not one byte
        CHECK(U32(h_obj, 0x39C) == (uint32_t)(5 + n) * 0xB0 && U32(h_obj, 0x3A0) == 60u + (uint32_t)n * 12 && U64(h_obj, 0x358) == (uint64_t)h_vb + U32(h_obj, 0x39C) && U64(h_obj, 0x360) == (uint64_t)h_ib + U32(h_obj, 0x3A0));
        CHECK(!memcmp(h_vb + (5 + n) * 0xB0, h_vb0 + (5 + n) * 0xB0, sizeof h_vb - (size_t)(5 + n) * 0xB0) && !memcmp((uint8_t*)h_ib + 60 + n * 12, (uint8_t*)h_ib0 + 60 + n * 12, sizeof h_ib - 60 - (size_t)n * 12));  // nothing behind them
        uint8_t src[0xB0], want[0xB0]; memcpy(src, h_vb0 + 3 * 0xB0, sizeof src); if (g_nf_uv) NfGoldUv(src);
        for (int i = 0; i < n; ++i) {
            N3KcQuad(src, &s[i], &s[i + 1], 0.5f, 1, want); CHECK(!memcmp(h_vb + (5 + i) * 0xB0, want, sizeof want));  // quad 1 of its group, the element's opacity
            const uint16_t b = (uint16_t)(20 + i * 4), ix[6] = {b, (uint16_t)(b + 1), (uint16_t)(b + 2), (uint16_t)(b + 1), (uint16_t)(b + 3), (uint16_t)(b + 2)}; CHECK(!memcmp(h_ib + 30 + i * 6, ix, sizeof ix));
        }
        // drawn once, right behind the draw that has the fill (indices 18 .. 23), on this thread only
        After(12, 12); CHECK(g_draws == 0); After(18, 6); CHECK(g_draws == 0);
        HANDLE t = CreateThread(0, 0, OtherThread, 0, 0, 0); WaitForSingleObject(t, INFINITE); CloseHandle(t); CHECK(g_draws == 0);
        if (pi & 1) After(30, 18); else After(24, 6);
        CHECK(g_draws == 1 && g_ctx == 0x1234 && g_draw[0] == 3 && g_draw[1] == 30 && g_draw[2] == 30u + (uint32_t)n * 6 && g_draw[3] == 30 && g_draw[4] == (uint32_t)n * 6);
        After(30, 18); After(30, 6); CHECK(g_draws == 1);
        // the next frame without pressure information starts nothing by itself, and what was drawn is not counted as missing
        const LONG miss = g_kc_miss; g_ki_seen = 0; GoldWalk(h_obj, h_vb); CHECK(g_kc_miss == miss && !g_kc_ready && g_kc.p == 0); After(30, 18); CHECK(g_draws == 1);  // bar gone: reset
    }
    // prepared but never drawn: counted
    Fresh(); Hot(0.9); GoldWalk(h_obj, h_vb); Fresh(); GoldWalk(h_obj, h_vb); CHECK(g_kc_miss == 1);
    // anything that does not fit: the UI is as the game made it, and nothing is drawn
    for (int c = 0; c < 9; ++c) {
        Fresh();
        if (c == 0) U32(g_us, 0x370) = 0x30;                       // other vertices
        if (c == 1) g_us[0x368] = 0;                               // the UI drawn another way
        if (c == 2) U32(h_obj, 0x394) = 5 * 0xB0 + 40;             // no room for vertices
        if (c == 3) U32(h_obj, 0x398) = 64;                        // no room for indices
        if (c == 4) h_ib[18] = 99;                                 // the fill's indices are elsewhere
        if (c == 5) U64(h_obj, 0x358) += 0x2C;                     // the cursor and the count do not agree
        if (c == 6) U32(h_nd[1], 0x28) = 0xFFFF;                   // a wild index count
        if (c == 7) U64(h_obj, 0x360) = 0;
        if (c == 8) U64(h_obj, 0x360) = 0x1234560000;                      // a wild pointer: caught
        const uint64_t v = U64(h_obj, 0x358), x = U64(h_obj, 0x360); Hot(1); GoldWalk(h_obj, h_vb);
        CHECK(!memcmp(h_vb, h_vb0, sizeof h_vb) && !memcmp(h_ib, h_ib0, sizeof h_ib) && U64(h_obj, 0x358) == v && U64(h_obj, 0x360) == x && U32(h_obj, 0x39C) == 5 * 0xB0 && U32(h_obj, 0x3A0) == 60 && !g_kc_ready);
        After(30, 18); CHECK(g_draws == 0);
    }
    // stock at once: no heat, hooks not in, the Ki-break gold, no bar; and an old decision, a dead player or no fight let it go back, never up
    Fresh(); Hot(0); GoldWalk(h_obj, h_vb); CHECK(Untouched());
    Fresh(); Hot(1); g_kc_drawOk = 0; GoldWalk(h_obj, h_vb); CHECK(Untouched());
    Fresh(); Hot(1); g_boss_want = N3CB_WALK_WANT | N3CB_WALK_GOLD; GoldWalk(h_obj, h_vb); CHECK(Untouched() && g_kc.p == 0); g_boss_want = 0;
    Fresh(); Hot(1); g_ki_seen = 0; GoldWalk(h_obj, h_vb); CHECK(Untouched() && g_kc.p == 0);
    for (int c = 0; c < 3; ++c) {
        double last = 1; int n = 0; Fresh(); Hot(1);
        for (; n < 400; ++n) {
            g_ki_seen = GetTickCount() | 1; if (c == 0) g_rk_at = (LONG)(GetTickCount() - N3RK_STALE_MS - 50); else if (c == 1) g_rk_vis = N3RK_STOCK; else g_press = 0;
            Sleep(5); U64(h_obj, 0x358) = (uint64_t)(h_vb + 5 * 0xB0); U64(h_obj, 0x360) = (uint64_t)(h_ib + 30); U32(h_obj, 0x39C) = 5 * 0xB0; U32(h_obj, 0x3A0) = 60;
            GoldWalk(h_obj, h_vb); CHECK(g_kc.p <= last && last - g_kc.p <= N3KC_CLEAR_RATE * 0.05 + 1e-6); last = g_kc.p; if (!g_kc_n) break;
        }
        CHECK(n > 2 && n < 200);
    }
    // the length of the bar comes from the Ki row the game draws; two bosses: the shorter one; an old row does not count
    uint8_t row[0x40] = {0}; float* k = (float*)(row + 0x28); uint8_t row2[0x40] = {0}; float* k2 = (float*)(row2 + 0x28); int32_t cp[64] = {0};
    memset(g_kc_row, 0, sizeof g_kc_row); CHECK(KcPart(GetTickCount()) == -1); k[0] = 300; k[1] = 400; k2[0] = 100; k2[1] = 400;
    KiRowHook((uint64_t)cp, (uint64_t)row); CHECK(KcPart(GetTickCount()) == 0.75); KiRowHook((uint64_t)cp, (uint64_t)row2); CHECK(KcPart(GetTickCount()) == 0.25);
    CHECK(KcPart(GetTickCount() + 400) == -1); k2[1] = 0; g_kc_row[1].at -= 300; KiRowHook((uint64_t)cp, (uint64_t)row2); CHECK(KcPart(GetTickCount()) == 0.75);  // no max Ki: not taken
    k[0] = NAN; KiRowHook((uint64_t)cp, (uint64_t)row); KiRowHook((uint64_t)cp, 0); KiRowHook((uint64_t)cp, 0x10); CHECK(KcPart(GetTickCount()) == 0.75);
}
// The code put behind the game's draw: for the registers of every game version the layer and the count arrive, and the game goes on as before.
static int g_next; static uint64_t g_nextThis; static void StreamNext(uint64_t c) { ++g_next; g_nextThis = c; }
static void Stubs(void) {
    uint8_t* mem = VirtualAlloc(0, 0x3000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!mem) { ++g_bad; return; }
    static const uint8_t many[2][3] = {{0x01, 0x5F, 0x58}, {0x01, 0x73, 0x58}}, one[2][4] = {{0x83, 0x47, 0x58, 0x06}, {0x83, 0x46, 0x58, 0x06}};
    for (int c = 0; c < 4; ++c) {
        uint8_t* site = mem + 0x1000 + c * 0x40; memset(site, 0xCC, 16); site[0] = 0xFF; site[1] = c < 2 ? 0x92 : 0x90; *(uint32_t*)(site + 2) = 0xB8;
        g_near = mem + c * 0x100; CHECK(KcDrawSite(site, "test", c < 2 ? many[c] : one[c - 2]));
        CHECK(site[0] == 0xE8 && site + 5 + *(int32_t*)(site + 1) == g_near && site[5] == 0x90 && site[6] == 0xCC && site[7] == 0xCC);
        const int layer = (c < 2 ? many[c][1] : one[c - 2][1]) & 7, cnt = c < 2 ? many[c][1] >> 3 & 7 : -1;
        // caller: push rbx rsi rdi; sub rsp,20h; mov rcx, stream; mov <layer>, h_layer; mov <count>, 18; call site-code; add rsp,20h; pops; ret
        uint8_t* q = mem + 0x2000 + c * 0x80; uint8_t* f = q; static void* streamVt[0xC0 / 8]; static void* stream[1] = {streamVt}; streamVt[0xB8 / 8] = (void*)StreamNext;
        static const uint8_t in[] = {0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x20}, out[] = {0x48, 0x83, 0xC4, 0x20, 0x5F, 0x5E, 0x5B, 0xC3};
        memcpy(q, in, sizeof in); q += sizeof in; *q++ = 0x48; *q++ = 0xB9; *(uint64_t*)q = (uint64_t)stream; q += 8;
        *q++ = 0x48; *q++ = (uint8_t)(0xB8 | layer); *(uint64_t*)q = (uint64_t)h_layer; q += 8;
        if (cnt >= 0) { *q++ = (uint8_t)(0xB8 | cnt); *(uint32_t*)q = 18; q += 4; }
        *q++ = 0xE8; *(int32_t*)q = (int32_t)(g_near - (q + 4)); q += 4; memcpy(q, out, sizeof out);
        Fresh(); Hot(1); GoldWalk(h_obj, h_vb); U32(h_layer, 0x58) = c < 2 ? 30 : 24; U64(h_layer, 0x40) = 0x77; g_next = 0; g_nextThis = 0;
        ((void (*)(void))(uintptr_t)f)(); CHECK(g_draws == 1 && g_ctx == 0x77 && g_next == 1 && g_nextThis == (uint64_t)stream);
    }
    VirtualFree(mem, 0, MEM_RELEASE);
}
int main(void) {
    static uint8_t obj[0x140], n1[0x30], n2[0x30], quads[4 * 0xB0]; static void* elVt[2] = {0, (void*)Type}; static void* grVt[4] = {0, (void*)Group, 0, (void*)Groups};
    static void *e1[1] = {elVt}, *e2[1] = {elVt};
    #define P(b, o, v) (*(uint64_t*)((b) + (o)) = (uint64_t)(uintptr_t)(v))
    P(obj, 0x28, n1); P(obj, 0x100, grVt); *(uint32_t*)(obj + 0x10C) = 2;   // one group of two quads
    P(n1, 8, n2); P(n1, 0x10, e1); P(n2, 8, obj + 0x60); P(n2, 0x10, e2); *(uint32_t*)(n1 + 0x24) = *(uint32_t*)(n2 + 0x24) = 4;
    N3CbAdd(&g_cb, N3CB_KIND_KIBAR, 0, 300, (void*)WantBoss, (void*)QuadBoss, 0, 0, "boss");
    N3CbAdd(&g_cb, N3CB_KIND_KIBAR, 0, 400, (void*)WantHud, (void*)QuadHud, 0, 0, "hud");
    #define WALK() (g_boss = g_hud = 0, GoldWalk(obj, quads))
    // both walks. The one difference: with KiBarFastWalk (the default) a painter whose want() said 0 is not called on a boss Ki bar walk; without, it is.
    // Neither painter there is (Training, Combat Colors) does anything on such a call.
    CHECK(g_kb_fast == 1);
    for (int fast = 0; fast < 2; ++fast) {
    g_kb_fast = fast; g_ki_seen = 0; g_hud_want = 0; *(uint32_t*)(n1 + 0x24) = 4;
    g_boss_want = N3CB_WALK_WANT;
    WALK(); CHECK(!g_boss && !g_hud);                                   // no boss Ki bar, nobody asked: no walk
    g_hud_want = N3CB_WALK_HUD;
    WALK(); CHECK(!g_boss && g_hud == 2 && g_seen[0] == (uint64_t)n1 && g_seen[1] == (uint64_t)n2);
    g_ki_seen = GetTickCount(); if (!g_ki_seen) g_ki_seen = 1;
    WALK(); CHECK(g_boss == 2 && g_hud == 2);                           // a boss Ki bar: both
    g_boss_want = 0; WALK(); CHECK(!g_boss && g_hud == 2);              // the HUD alone never wakes the Ki bar painters
    g_boss_want = N3CB_WALK_WANT; g_hud_want = 0; WALK(); CHECK(g_boss == 2 && g_hud == (fast ? 0 : 2));
    {   // a painter without a want (0) gets every boss Ki bar walk, and none without the bar
        const int h = N3CbAdd(&g_cb, N3CB_KIND_KIBAR, 0, 350, 0, (void*)QuadBoss, 0, 0, "no want");
        g_boss_want = 0; CHECK(h > 0); WALK(); CHECK(g_boss == (fast ? 2 : 4));
        const DWORD seen = g_ki_seen; g_ki_seen = 0; WALK(); CHECK(!g_boss); g_ki_seen = seen; N3CbRemove(&g_cb, h);
    }
    // a picture cut in three: its entry has three quads, and the next entry starts after them (one quad per entry gave it the wrong ones)
    g_hud_want = N3CB_WALK_HUD; g_boss_want = 0; *(uint32_t*)(n1 + 0x24) = 12;
    WALK(); CHECK(g_hud == 4 && g_seen[2] == (uint64_t)n1 && g_at[2] == quads + 2 * 0xB0 && g_seen[3] == (uint64_t)n2 && g_at[3] == quads + 3 * 0xB0);
    *(uint32_t*)(n1 + 0x24) = 6; WALK(); CHECK(g_hud == 1 && g_seen[0] == (uint64_t)n2 && g_at[0] == quads + 6 * 0x2C);  // no quads: passed over
    }
    StripSame();
    g_hud_want = g_boss_want = 0; FastSame(obj, n1, (void**)e1); Heat(); Stubs();
    printf(g_bad ? "hud_walk_test: %d FAILED\n" : "hud_walk_test: PASS\n", g_bad);
    return g_bad != 0;
}
