// grfn_test.c - #anybuild: GrFn (common/gamerva.h) never hands out B + 0. A game function whose rvas.json pattern is not found on this
// build (Grva() == 0) gives GrNoFn: the call returns 0 in rax and 0.0 in xmm0 for any signature, and one log line per address is written.
// A found function gives B + its rva. Built and run by build.bat.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include "../../common/gamerva.h"
static uintptr_t B;
static int g_lines, g_fail;
static void TLog(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); ++g_lines; }
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL %s\n", msg); ++g_fail; } } while (0)
static uint64_t Real(uint64_t a, uint64_t b) { return a + b; }
int main(void) {
    B = 0x140000000ull;
    g_gr_log = TLog;
    g_gr_known = 0;                                   // another build: Grva() reads the lookup cache
    const int miss = 0, hit = GR_COUNT > 1 ? 1 : 0;   // two rvas.json entries: one not found, one found at a fake rva
    g_gr_cache[miss] = 1;                             // tried, not found -> Grva() == 0
    g_gr_cache[hit] = (LONG)(0x123450 + 1);
    const uint32_t vMiss = k_grdefs[miss].rva, vHit = k_grdefs[hit].rva;
    CHECK(Grva(vMiss) == 0, "missing entry reads 0");
    CHECK(GrFn(vMiss) == (uintptr_t)&GrNoFn, "missing function -> GrNoFn, never B + 0");
    CHECK(((uint64_t (*)(uint64_t, uint64_t))GrFn(vMiss))(7, 8) == 0, "GrNoFn returns 0 (rax)");
    CHECK(((float (*)(float))GrFn(vMiss))(3.5f) == 0.0f, "GrNoFn returns 0.0 (xmm0)");
    CHECK(((double (*)(double, double))GrFn(vMiss))(1.0, 2.0) == 0.0, "GrNoFn returns 0.0 (double)");
    CHECK(g_lines == 1, "one log line per missing address");
    CHECK(GrFn(0x7FFFFFF0u) == (uintptr_t)&GrNoFn, "an rva not in rvas.json -> GrNoFn");
    if (hit != miss) CHECK(GrFn(vHit) == B + 0x123450, "found function -> B + its rva on this build");
    g_gr_known = 1;                                   // v2.02: identity
    CHECK(GrFn(vMiss) == B + vMiss, "known build: B + the v2.02 rva");
    B = 0;
    CHECK(((uint64_t (*)(uint64_t, uint64_t))(uintptr_t)Real)(2, 3) == 5, "sanity");
    printf("grfn_test: %s\n", g_fail ? "FAILED" : "ALL PASS");
    return g_fail ? 1 : 0;
}
