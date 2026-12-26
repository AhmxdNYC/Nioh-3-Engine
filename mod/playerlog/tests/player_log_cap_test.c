// player_log_cap_test.c - the Player Log size cap / pad pick / line cutting (player_log_cap_calc.h). Writing: player_log_write_test.c.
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
    assert(PlTextEnd(10, 100, 5) == 15 && PlTextEnd(10, 100, -1) == 10 && PlTextEnd(10, 100, 0) == 10); ++checks;
    assert(PlTextEnd(10, 100, 89) == 99 && PlTextEnd(10, 100, 90) == 99 && PlTextEnd(99, 100, 500) == 99); ++checks;  // cut, never past the buffer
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

    printf("player_log_cap_test: PASS (%d checks)\n", checks);
    return 0;
}
