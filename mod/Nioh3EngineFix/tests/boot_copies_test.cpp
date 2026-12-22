// boot_copies_test.cpp - two copies of Engine Fix in one process (src/ef_boot_calc.h) against the rule Streaming really starts by. Pure;
// built and run by mod/tests/contracts/run_contract_tests.py.
#include <cstdio>

#include "../src/ef_boot_calc.h"
#include "../../shared/tests/contract_seams.h"

static int g_checks = 0, g_bad = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_bad; } } while (0)

// Two copies in one process, every order of their steps (load, claim or stop, end). Each is on or off in its own ini. While a copy
// that claimed the game still patches, Streaming must wait; when both are through, it must not.
struct Copy { bool on; int step; bool claimed, second; };
static int g_orders = 0;
static void Orders(Copy a, Copy b, int64_t boot, bool owner) {
    if (a.step == 3 && b.step == 3) {
        ++g_orders;
        CHECK(StreamingHooksMayStart(boot));
        return;
    }
    for (int i = 0; i < 2; ++i) {
        Copy x[2] = {a, b};
        Copy& c = x[i];
        int64_t now = boot;
        bool held = owner;
        if (c.step == 3) continue;
        if (c.step == 0) {
            if (efboot::SayStarting(now)) now = N3EF_BOOT_STARTING;
        } else if (c.step == 1) {
            if (c.on && held) c.second = true;
            else if (c.on) c.claimed = held = true, now = N3EF_BOOT_STARTING;
        } else {
            const efboot::End e = c.claimed ? efboot::End::kRan : c.second ? efboot::End::kSecondCopy : efboot::End::kDisabled;
            if (efboot::SayDone(e, held)) now = N3EF_BOOT_DONE;
        }
        ++c.step;
        for (const Copy& p : x)
            if (p.claimed && p.step == 2) CHECK(!StreamingHooksMayStart(now));
        Orders(x[0], x[1], now, held);
    }
}

int main() {
    for (int k = 0; k < 4; ++k) Orders({(k & 1) != 0, 0, false, false}, {(k & 2) != 0, 0, false, false}, N3EF_BOOT_NONE, false);
    CHECK(g_orders == 4 * 20);
    printf("orders: %d\n", g_orders);
    printf("boot_copies: %d checks, %d failed\n", g_checks, g_bad);
    return g_bad != 0;
}
