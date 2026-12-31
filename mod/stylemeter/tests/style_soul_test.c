// style_soul_test.c - one soul core used = one bonus (style_meter/style_soul.h), whichever signs of the use are seen.
#include <stdio.h>
#include <string.h>
#include "../../style_meter/style_soul.h"
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static SmSoul S; static uint32_t T, F;
static void New(void) { memset(&S, 0, sizeof S); T = 100000; F = 0; }
// ms of one action at 60 fps. dropAt / formAt: ms into it (-1 = none)
static int Run(uint32_t act, int ms, int dropAt, int formAt) {
    int n = 0;
    for (int t = 0; t < ms; t += 16, T += 16) {
        if (formAt >= 0 && t <= formAt && formAt < t + 16) F = T;
        n += SmSoulStep(&S, T, act, dropAt >= 0 && t <= dropAt && dropAt < t + 16, F);
    }
    return n;
}
static int Throw(int dropAt, int formAt) { return Run(0x28FD, 500, dropAt, -1) + Run(0x28FB, 100, -1, -1) + Run(0x28AF, 300, -1, formAt) + Run(1, 1000, -1, -1); }
int main(void) {
    // the plain game: throw and drop; Training puts the count back first (no drop seen); with a form; with both
    New(); Run(1, 100, -1, -1); CHECK(Throw(300, -1) == 1);
    New(); Run(1, 100, -1, -1); CHECK(Throw(-1, -1) == 1);
    New(); Run(1, 100, -1, -1); CHECK(Throw(-1, 100) == 1);
    New(); Run(1, 100, -1, -1); CHECK(Throw(300, 100) == 1);
    // the drop is seen late, or the form comes after a cold load: still the same use
    New(); CHECK(Throw(-1, -1) + Run(1, 300, 100, -1) == 1);
    New(); CHECK(Throw(300, -1) + Run(1, 5000, -1, 4500) == 1);
    // three uses in a row, any mix of signs
    New(); CHECK(Throw(300, 100) + Throw(-1, 100) + Throw(-1, -1) == 3);
    // a core that throws with 0x28FB only; a running throw; a core that calls a human
    New(); Run(1, 100, -1, -1); CHECK(Run(0x28FB, 300, -1, -1) + Run(1, 900, 100, -1) == 1);
    CHECK(Run(0x28FB, 300, -1, -1) + Run(1, 900, -1, -1) == 1);
    New(); CHECK(Run(0x28B2, 1000, 500, -1) + Run(1, 500, -1, -1) == 1);
    New(); CHECK(Run(0x28B6, 1000, -1, -1) + Run(1, 500, 200, -1) == 1);
    New(); CHECK(Run(0x28B2, 1000, -1, 900) + Run(1, 500, -1, -1) == 1);
    // crouched: the throw lasts one frame, no 0x28FB. The drop or the form tells
    New(); Run(0x82A, 100, -1, -1); CHECK(Run(0x28FD, 16, -1, -1) + Run(0x82A, 900, 200, -1) == 1);
    New(); Run(0x829, 100, -1, -1); CHECK(Run(0x28FD, 16, -1, -1) + Run(0x82A, 900, -1, 500) == 1);
    New(); Run(0x829, 100, -1, -1); CHECK(Run(0x28FD, 16, -1, -1) + Run(0x82A, 900, 100, 500) == 1);
    // forms with no throw action and no item: one each; a throw action seen a moment later is the same use
    New(); CHECK(Run(1, 1000, -1, 100) == 1); CHECK(Run(1, 3000, -1, 2000) == 1);
    New(); CHECK(Run(1, 100, -1, 90) + Throw(300, -1) == 1);
    // the tick of an old form (Soul Cores switched on again) is no new form
    New(); F = T - 60000; CHECK(Run(1, 500, -1, -1) == 0);
    // crouch cancel: no use, also when Soul Cores hid the player for it, or another item follows
    New(); Run(1, 100, -1, -1); CHECK(Run(0x28FD, 16, -1, -1) + Run(0x830, 900, 600, -1) == 0);
    New(); Run(1, 100, -1, -1); CHECK(Run(0x28FD, 32, -1, 0) + Run(0x830, 900, -1, -1) == 0);
    New(); Run(1, 100, -1, -1); CHECK(Run(0x28FD, 32, -1, -1) + Run(0x830, 900, -1, 200) == 0);
    // hit out of the throw: the item was gone already / the yokai still came
    New(); Run(1, 100, -1, -1); CHECK(Run(0x28FD, 200, -1, -1) + Run(0x271F, 900, 30, -1) == 1);
    New(); Run(1, 100, -1, -1); CHECK(Run(0x28FD, 200, -1, 150) + Run(0x271F, 2000, -1, 1500) == 1);
    // an elixir right after a use, or later: no second use
    New(); CHECK(Throw(300, -1) == 1); CHECK(Run(5, 800, 100, -1) == 0); CHECK(Run(5, 5000, 4000, -1) == 0);
    // sold, dropped, offered, shot: no throw, no use. The player's own transformation: no sign at all
    New(); CHECK(Run(1, 5000, 1000, -1) == 0); CHECK(Run(0x7777, 5000, -1, -1) == 0);
    // counts are read every frame only while a throw is undecided
    New(); CHECK(!SmSoulWatch(&S, T)); Run(0x28FD, 32, -1, -1); CHECK(SmSoulWatch(&S, T)); Run(0x28FB, 32, -1, -1); CHECK(!SmSoulWatch(&S, T));
    // the standing throw of game 3.00.02 (0x28B4): the same answers
    New(); CHECK(Run(0x28B4, 500, 300, -1) + Run(0x28FB, 100, -1, -1) + Run(0x28AF, 300, -1, 100) + Run(1, 1000, -1, -1) == 1);
    New(); Run(0x82A, 100, -1, -1); CHECK(Run(0x28B4, 16, -1, -1) + Run(0x82A, 900, 200, -1) == 1);
    New(); Run(1, 100, -1, -1); CHECK(Run(0x28B4, 16, -1, -1) + Run(0x830, 900, 600, -1) == 0);
    New(); Run(1, 100, -1, -1); CHECK(Run(0x28B4, 32, -1, 0) + Run(0x830, 900, -1, -1) == 0);
    // GetTickCount wraps
    New(); T = 0xFFFFFF00u; CHECK(Throw(300, 100) == 1);
    printf("style_soul_test: %d of %d checks passed\n", g_checks - g_fail, g_checks);
    return g_fail != 0;
}
