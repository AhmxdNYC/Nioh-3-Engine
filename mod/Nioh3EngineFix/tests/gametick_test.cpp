// gametick_test.cpp - the game-thread tick thunk (src/gametick.h): it runs the callback, keeps every argument register
// (rcx rdx r8 r9, xmm0-3) and the return value of what the call site called before, and stays 16-byte aligned.
#include "../src/gametick.h"

#include <cmath>
#include <cstdlib>
#include <cstdio>

static int g_fail = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            ++g_fail;                                               \
        }                                                           \
    } while (0)

static volatile int g_ticks = 0;
static volatile double g_sink = 0;
static void __declspec(noinline) Tick() {
    ++g_ticks;
    char b[64];
    snprintf(b, sizeof b, "%f %d", std::sqrt(2.0 + g_ticks), g_ticks);  // clobbers volatile GPRs and xmm
    g_sink = std::atof(b);
    alignas(16) volatile double probe[2] = {1, 2};  // aligned locals: a misaligned stack shows up in movaps under /O2
    g_sink += probe[0];
}
static uint64_t __declspec(noinline) TargetInt(uint64_t a, uint64_t b, uint64_t c, uint64_t d) { return a + b * 3 + c * 5 + d * 7; }
static double __declspec(noinline) TargetFp(double a, double b, double c, double d) { return a + b * 3 + c * 5 + d * 7; }

int main() {
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    CHECK(page != nullptr);
    uint8_t* lit = nullptr;
    const size_t n = gametick::BuildThunk(page, &Tick, &lit);
    CHECK(n > 0 && n < 256 && lit == page + n - 8);
    uint64_t t = (uint64_t)(uintptr_t)&TargetInt;
    memcpy(lit, &t, 8);
    auto fi = reinterpret_cast<uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t)>(page);
    CHECK(fi(1, 10, 100, 1000) == TargetInt(1, 10, 100, 1000) && g_ticks == 1);
    uint8_t* page2 = page + 4096;
    gametick::BuildThunk(page2, &Tick, &lit);
    t = (uint64_t)(uintptr_t)&TargetFp;
    memcpy(lit, &t, 8);
    auto ff = reinterpret_cast<double (*)(double, double, double, double)>(page2);
    CHECK(ff(0.5, 1.25, 2.5, 3.75) == TargetFp(0.5, 1.25, 2.5, 3.75) && g_ticks == 2);
    for (int i = 0; i < 1000; ++i) fi(i, i, i, i);
    CHECK(g_ticks == 1002);
    // Dispatch runs g_fn only when set
    gametick::g_fn = nullptr;
    gametick::Dispatch();
    CHECK(g_ticks == 1002);
    gametick::g_fn = &Tick;
    gametick::Dispatch();
    CHECK(g_ticks == 1003 && gametick::g_calls == 2);
    std::printf("gametick_test: %s\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
