// st_boot_calc_test.cpp - when Streaming's patches may go in, with and without EngineFix (st_boot_calc.h). Not a game test.
#include <cstdio>
#include <initializer_list>
#include "../st_boot_calc.h"
#include "../../shared/st_ctx_keys.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main() {
    using namespace stboot;
    CHECK(!CodeReady(0, 3, 0) && !CodeReady(0, 3, 60000));  // nothing found: packed, however long
    CHECK(CodeReady(3, 3, 0));
    CHECK(!CodeReady(2, 3, 2999) && CodeReady(2, 3, 3000));  // one spot gone on another game version
    CHECK(MayLookUp(true, false) && MayLookUp(true, true));    // the address table was made from this build: try at once
    CHECK(!MayLookUp(false, false) && MayLookUp(false, true));  // any other build, known elsewhere or not: only in unpacked code

    // EngineFix present: wait for DONE, whatever [Mods] says now
    for (const int64_t b : {(int64_t)N3EF_BOOT_STARTING, (int64_t)N3EF_BOOT_POOLS}) {
        CHECK(HooksMayStart(b, true, 0) == Go::kWait && HooksMayStart(b, true, kMaxMs - 1) == Go::kWait);
        CHECK(HooksMayStart(b, true, kMaxMs) == Go::kTimeout);
    }
    CHECK(HooksMayStart(N3EF_BOOT_DONE, false, 0) == Go::kNow);
    // missing: known once the loader is done (a time limit covers a loader that never says so)
    CHECK(HooksMayStart(N3EF_BOOT_NONE, true, 0) == Go::kNoEngineFix);
    CHECK(HooksMayStart(N3EF_BOOT_NONE, false, kGraceMs - 1) == Go::kWait);
    CHECK(HooksMayStart(N3EF_BOOT_NONE, false, kGraceMs) == Go::kNoEngineFix);

    // the load counters as ctx values (EngineFix's stall lines read them back)
    CHECK(N3StLoadAct(N3StLoadPack(10, 1 << 25)) == 10 && N3StLoadPend(N3StLoadPack(10, 1 << 25)) == 1 << 25);
    CHECK(N3StLoadPack(0, 0) == 0 && N3StLoadPack(-1, 3) == N3ST_LOAD_NONE && N3StLoadAct(N3ST_LOAD_NONE) == -1 && N3StLoadPend(N3ST_LOAD_NONE) == -1);

    WorkerCap c;
    CHECK(!c.Update(N3EF_BOOT_NONE, 0) && c.cap == 0);       // no EngineFix: the game's own size, nothing to re-check
    CHECK(!c.Update(N3EF_BOOT_NONE, 10) && c.cap == 0);      // a cap without a running EngineFix does not count
    CHECK(c.Update(N3EF_BOOT_STARTING, 10) && c.cap == 10 && !c.final);
    CHECK(!c.Update(N3EF_BOOT_STARTING, 10));
    CHECK(c.Update(N3EF_BOOT_POOLS, 0) && c.cap == 0 && c.final);  // the patch did not land
    CHECK(!c.Update(N3EF_BOOT_DONE, 0));
    CHECK(c.Update(N3EF_BOOT_DONE, 8) && c.cap == 8);
    CHECK(c.Update(N3EF_BOOT_DONE, 100000) && c.cap == 0);  // nonsense = stock

    std::printf(g_fail ? "st_boot_calc_test: %d FAILED\n" : "st_boot_calc_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
