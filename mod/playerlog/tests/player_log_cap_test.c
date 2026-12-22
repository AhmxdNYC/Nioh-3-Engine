// player_log_cap_test.c - the Player Log size cap / pad pick (player_log_cap_calc.h) and a write-path cost measure.
// The measure writes typical PAD / ACT / CLK lines through the same stdio path the DLL uses (64 KB full buffering, fflush once a
// second) and prints the cost per line and per busy frame, so the always-on log stays far under a frame's budget.
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include "../player_log_cap_calc.h"
#include "../../common/pad_poll.h"

static int g_calls, g_present[4];
static DWORD WINAPI FakeXgs(DWORD i, void* st) { ++g_calls; if (!g_present[i]) return 1167; ((BYTE*)st)[4] = 0x10; return 0; }

int main(void) {
    int checks = 0;
    assert(!PlRollDue(0, PL_CAP_BYTES)); ++checks;
    assert(!PlRollDue(PL_CAP_BYTES - 1, PL_CAP_BYTES)); ++checks;
    assert(PlRollDue(PL_CAP_BYTES, PL_CAP_BYTES)); ++checks;
    assert(PlRollDue(PL_CAP_BYTES + 900, PL_CAP_BYTES)); ++checks;
    assert(!PlRollDue(1ull << 40, 0)); ++checks;  // cap 0 = none
    assert(PlAddBytes(10, 5) == 15 && PlAddBytes(10, -1) == 10 && PlAddBytes(10, 0) == 10); ++checks;
    { int ok[4] = {0, 0, 0, 0}; assert(PlPadFirst(ok) == -1); ok[2] = 1; assert(PlPadFirst(ok) == 2); ok[1] = 1; assert(PlPadFirst(ok) == 1); ++checks; }
    assert(PL_CAP_BYTES == 20u * 1024u * 1024u); ++checks;

    // No pad: the shared snapshot asks XInput 4 times, then not again for SM_PAD_REPROBE_MS (the old loop asked 4 times every frame).
    {
        SmPadPoll p; SmPadPollInit(&p); g_calls = 0;
        for (uint32_t f = 0; f < 120; ++f) SmPadPollTick(&p, f, 1000 + f * 16, FakeXgs);  // ~2 s of frames at 60 fps
        assert(g_calls == 4); ++checks;
        g_present[1] = 1; SmPadPollTick(&p, 999, 1000 + 2000, FakeXgs);
        assert(PlPadFirst(p.ok) == 1 && (p.st[1][4] & 0x10)); ++checks;
        int c0 = g_calls; SmPadPollTick(&p, 1000, 3016, FakeXgs);
        assert(g_calls - c0 == 1); ++checks;  // only the live pad is read each frame; the 3 empty slots wait 2 s for their next probe
    }

    // Write path cost: N lines in the DLL's format into a temp file, 64 KB buffer, flush every 60 lines (~1 s of a busy log).
    {
        char tmp[MAX_PATH], path[MAX_PATH]; GetTempPathA(MAX_PATH, tmp); snprintf(path, sizeof path, "%splayer_log_cap_bench.txt", tmp);
        FILE* f = fopen(path, "w"); assert(f); setvbuf(f, NULL, _IOFBF, 64 * 1024);
        LARGE_INTEGER fq, a, b; QueryPerformanceFrequency(&fq);
        const int N = 200000; uint64_t bytes = 0;
        QueryPerformanceCounter(&a);
        for (int i = 0; i < N; ++i) {
            bytes = PlAddBytes(bytes, fprintf(f, "%02u:%02u:%02u.%03u  +%-7lu %s  ", 12u, 34u, 56u, (unsigned)(i % 1000), (unsigned long)i * 16, (i & 1) ? "ACT" : "PAD"));
            bytes = PlAddBytes(bytes, (i & 1) ? fprintf(f, "0x%X -> 0x%X (prev ran %lu ms)", 0x271Fu + i, 0x2A31u, 412ul) : fprintf(f, "down %s", "A"));
            bytes = PlAddBytes(bytes, fprintf(f, "  | %d fps %.1f ms", 61, 16.4));
            bytes = PlAddBytes(bytes, fputc('\n', f) == EOF ? -1 : 1);
            if (i % 60 == 59) fflush(f);
        }
        fflush(f); QueryPerformanceCounter(&b);
        const long sz = ftell(f); fclose(f); DeleteFileA(path);
        assert((uint64_t)sz == bytes + N); ++checks;  // text mode writes '\n' as CRLF: the DLL counts +1 per line for the cap
        const double ns = (double)(b.QuadPart - a.QuadPart) * 1e9 / (double)fq.QuadPart / N;
        const double perLine = (double)sz / N;
        printf("player_log_cap_test: write path %.0f ns/line (%.0f B/line, flush every 60 lines); a busy frame (~4 lines) ~%.1f us;"
               " 20 MB cap = %.0f k lines\n", ns, perLine, ns * 4 / 1000.0, PL_CAP_BYTES / perLine / 1000.0);
        assert(ns < 20000.0); ++checks;  // sanity: far under a frame (16.6 ms) even on a slow disk
    }
    printf("player_log_cap_test: PASS (%d checks)\n", checks);
    return 0;
}
