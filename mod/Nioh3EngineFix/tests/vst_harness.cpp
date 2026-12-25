// vst_harness.cpp - VST (vsmtiles_calc.h + caveVst) against the game's own VsmClipmapUpdateLevels, run from a local dump. Not a game test.
//   vst_harness.exe DUMP imageBase function site next plane       (hex; built and run by run_vst_harness.py)
// The whole function runs twice on the same made-up page manager and view, on the same prepared stack: stock and with the cave. Every
// byte of the manager and the tiles must be equal. The old stack content matters (the first tile's box is moved from it): it is filled
// with the same random values for both runs, sometimes with NaN / infinity.
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../perf/vsmtiles_calc.h"

extern "C" {
void caveVst();
extern uint32_t vst_enable;
extern uint64_t vst_resume, vst_next;
void VstLevel(uint8_t* mgr, uint32_t level, const float (*corner)[4], float* box, float size);
}
static vsmtiles::PlaneFn g_plane;
static uint64_t g_levels;
void VstLevel(uint8_t* mgr, uint32_t level, const float (*corner)[4], float* box, float size) {
    ++g_levels;
    vsmtiles::Level(mgr, level, corner, box, size, g_plane);
}
using Fn = void (*)(void* mgr, void* view);
static std::mt19937 g_r(12345);
static float R(float a, float b) { return a + (b - a) * (float)(g_r() / 4294967296.0); }
static uint32_t N(uint32_t n) { return g_r() % n; }

__declspec(noinline) static void Dirty(const uint32_t* v) {  // leaves v on the stack below the caller
    volatile uint32_t s[1024];
    for (int i = 0; i < 1024; ++i) s[i] = v[i];
}
__declspec(noinline) static void Run(Fn fn, void* mgr, void* view, const uint32_t* junk) {
    Dirty(junk);
    fn(mgr, view);
}
static bool Same(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) { return !memcmp(a.data(), b.data(), a.size()); }

static void Mat(float* m, bool persp) {  // a turned view, looking down or ahead, times a projection
    const float a = R(-3.2f, 3.2f), p = R(-1.5f, 1.5f), ca = cosf(a), sa = sinf(a), cp = cosf(p), sp = sinf(p), f = R(0.7f, 3.0f), as = R(1.0f, 2.4f);
    const float x = R(-900, 900), y = R(-60, 60), z = R(-900, 900), n = 0.1f, q = persp ? R(0.0f, 0.001f) : 0.0f;
    const float v[4][4] = {{ca, sa * sp, sa * cp, 0}, {0, cp, -sp, 0}, {-sa, ca * sp, ca * cp, 0}, {-(x * ca - z * sa), -(x * sa * sp + y * cp + z * ca * sp), -(x * sa * cp - y * sp + z * ca * cp), 1}};
    const float k[4][4] = {{f / as, 0, 0, 0}, {0, f, 0, 0}, {0, 0, q, 1}, {0, 0, n, 0}};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            m[i * 4 + j] = 0;
            for (int c = 0; c < 4; ++c) m[i * 4 + j] += v[i][c] * k[c][j];
        }
}

int main(int argc, char** argv) {
    if (argc != 7) return 2;
    const auto hx = [&](int i) { return strtoull(argv[i], nullptr, 16); };
    std::vector<uint8_t> dump;
    if (FILE* f = fopen(argv[1], "rb")) {
        fseek(f, 0, SEEK_END);
        dump.resize((size_t)ftell(f));
        rewind(f);
        if (fread(dump.data(), 1, dump.size(), f) != dump.size()) dump.clear();
        fclose(f);
    }
    if (dump.empty()) return 2;
    uint8_t* img = (uint8_t*)VirtualAlloc((void*)(uintptr_t)hx(2), dump.size(), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!img) { printf("SKIP: the dump's address is taken\n"); return 3; }
    memcpy(img, dump.data(), dump.size());
    const Fn fn = (Fn)(img + hx(3));
    uint8_t* const site = img + hx(4);
    vst_resume = (uint64_t)(uintptr_t)(site + 6);
    vst_next = (uint64_t)(uintptr_t)(img + hx(5));
    g_plane = (vsmtiles::PlaneFn)(img + hx(6));
    // the site jumps to a stub near it (the start of the image, unused here) and on to the cave
    img[0x100] = 0xFF, img[0x101] = 0x25, *(uint32_t*)(img + 0x102) = 0, *(uint64_t*)(img + 0x106) = (uint64_t)(uintptr_t)&caveVst;
    uint8_t stock[6], jmp[6] = {0xE9, 0, 0, 0, 0, 0x90};
    memcpy(stock, site, 6);
    *(int32_t*)(jmp + 1) = (int32_t)(img + 0x100 - (site + 5));
    const auto patch = [&](bool on) { memcpy(site, on ? jmp : stock, 6); FlushInstructionCache(GetCurrentProcess(), site, 6); };

    constexpr size_t kMgr = 0x42000;
    LARGE_INTEGER qf;
    QueryPerformanceFrequency(&qf);
    uint64_t set = 0, clear = 0, odd = 0;
    double tStock = 0, tNew = 0;
    alignas(16) static uint8_t view[0x400];
    std::vector<uint8_t> mgr0(kMgr), mgr1, mgr2;
    std::vector<uint32_t> junk(1024);
    const int cases = 20000;
    for (int it = 0; it < cases; ++it) {
        for (auto& b : mgr0) b = 0;
        for (auto& b : view) b = (uint8_t)N(256);
        uint32_t w = 16, h = 16, levels = 1 + N(8);
        if (!N(4)) w = 1 + N(40), h = 1 + N(40);
        if (!N(200)) (N(2) ? w : h) = 0;
        const uint32_t from = N(3) ? 0 : N(levels + 1);
        uint8_t* const m = mgr0.data();
        *(uint32_t*)(m + 0x400D8) = levels;
        *(uint32_t*)(m + 0x400F8) = N(3) ? levels : N(10);
        *(uint32_t*)(m + 0x40100) = from;
        *(uint32_t*)(m + 0x400FC) = N(6);
        *(uint32_t*)(m + 0x400E4) = w;
        *(uint32_t*)(m + 0x400E8) = h;
        const float cam[4] = {R(-900, 900), R(-60, 60), R(-900, 900), 1};
        for (uint32_t l = 0; l < 10; ++l) {
            float* s = (float*)(m + 0x401C0 + l * 0x140);
            s[0] = N(5) ? R(0, 1) : R(-3, 3), s[1] = N(5) ? R(0, 1) : R(-3, 3);
            float* t = (float*)(m + 0x40210 + l * 0x140);  // world -> level plane: turned, moved so that the camera is near the middle
            const float a = R(-3.2f, 3.2f), k = N(4) ? 1.0f : R(0.2f, 3);
            const float r[3][3] = {{cosf(a) * k, 0.3f * k, 0.1f}, {0.2f, sinf(a) * k, k}, {-sinf(a) * k, 0.1f, cosf(a) * k}};
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 4; ++j) t[i * 4 + j] = j < 3 ? r[i][j] : 0;
            for (int j = 0; j < 3; ++j) t[12 + j] = -(cam[0] * r[0][j] + cam[1] * r[1][j] + cam[2] * r[2][j]) + (N(3) ? 0 : R(-20, 20));
            t[15] = 1;
        }
        memcpy(view + 0x10, cam, 16);
        *(uint32_t*)(view + 0x158) = N(4);
        *(float*)(view + 0x144) = N(4) ? 1.0f : R(0.1f, 4);
        Mat((float*)(view + 0x100), N(8) != 0);
        for (auto& v : junk) {
            const float f = N(3) ? R(-2000, 2000) : 0.0f;
            memcpy(&v, &f, 4);
        }
        if (!N(20)) { ++odd; for (auto& v : junk) if (!N(8)) v = N(2) ? 0x7FC00000u : N(2) ? 0x7F800000u : g_r(); }
        if (!N(50)) ((float*)(view + 0x100))[N(16)] = N(2) ? NAN : INFINITY;
        if (!N(50)) ((float*)(m + 0x40210 + N(levels) * 0x140))[N(16)] = N(2) ? NAN : 1e30f;
        std::vector<uint32_t> tiles0((size_t)10 * 41 * 41 + 64), tiles1;
        const uint32_t skip = N(3) ? 9 : 2;
        for (auto& v : tiles0) v = (g_r() & ~0x20000u) | (N(skip) ? 0 : 0x20000u);
        mgr1 = mgr0, mgr2 = mgr0, tiles1 = tiles0;
        const std::vector<uint32_t> before = tiles0;
        *(void**)(mgr1.data() + 0x41720) = tiles0.data();
        *(void**)(mgr2.data() + 0x41720) = tiles1.data();
        LARGE_INTEGER a, b, c;
        const auto run = [&](bool on, std::vector<uint8_t>& mm) { patch(on); vst_enable = 1; Run(fn, mm.data(), view, junk.data()); };
        // both once unmeasured on copies: caches warm
        QueryPerformanceCounter(&a);
        run(false, mgr1);
        QueryPerformanceCounter(&b);
        run(true, mgr2);
        QueryPerformanceCounter(&c);
        tStock += (double)(b.QuadPart - a.QuadPart), tNew += (double)(c.QuadPart - b.QuadPart);
        *(void**)(mgr1.data() + 0x41720) = nullptr;
        *(void**)(mgr2.data() + 0x41720) = nullptr;
        if (tiles0 != tiles1 || !Same(mgr1, mgr2)) {
            size_t i = 0;
            while (i < tiles0.size() && tiles0[i] == tiles1[i]) ++i;
            printf("FAIL case %d: %ux%u, %u levels from %u, tile %zu: %08X, the game %08X\n", it, w, h, levels, from, i, i < tiles1.size() ? tiles1[i] : 0, i < tiles0.size() ? tiles0[i] : 0);
            return 1;
        }
        for (size_t i = 0; i < tiles0.size(); ++i)
            if ((tiles0[i] ^ before[i]) & 0x40000) ((tiles0[i] & 0x40000) ? set : clear)++;
    }
    // switched off: the cave hands over to the game's own loop
    {
        const uint64_t was = g_levels;
        std::vector<uint32_t> t(64 * 1024, 0);
        mgr1 = mgr0;
        *(void**)(mgr1.data() + 0x41720) = t.data();
        patch(true);
        vst_enable = 0;
        Run(fn, mgr1.data(), view, junk.data());
        if (g_levels != was) { printf("FAIL: switched off, still used\n"); return 1; }
    }
    if (!g_levels || set < 100000 || clear < 100000) { printf("FAIL: the test tested nothing (%llu levels, %llu set, %llu cleared)\n", g_levels, set, clear); return 1; }
    printf("%d cases (%llu with NaN / infinity on the stack), %llu levels: identical; bit set on %llu tiles, cleared on %llu\n", cases, odd, g_levels, set, clear);
    printf("time per call: the game %.1f us, VST %.1f us\n", tStock * 1e6 / qf.QuadPart / cases, tNew * 1e6 / qf.QuadPart / cases);
    return 0;
}
