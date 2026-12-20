// carnage_calc_test.cpp - Carnage Select's pure rules (carnage_calc.h): DLC refusal (fail-closed), rows shown, row steps, the packed
// pick, the request block, the free queue slot, the seed mix and the Depths layout search. Built and run by ../build.bat.
#include <stdio.h>
#include <string.h>
#include "../carnage_calc.h"

static int g_n = 0, g_bad = 0;
#define CHECK(c, what) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL %s (line %d)\n", what, __LINE__); } } while (0)

int main() {
    using namespace carn;
    // 2026-12-19: fail-closed on DLC ownership (moved from the Boss Rematch harness with the feature)
    CHECK(DlcRefusal(1, 1, 1) == nullptr && DlcRefusal(100, 1, 1) == nullptr, "both DLCs owned starts any floor");
    CHECK(DlcRefusal(4, 0, 1) == nullptr && DlcRefusal(4, -1, 1) == nullptr, "floors 1-4 need DLC2 only");
    CHECK(DlcRefusal(1, 1, 0) != nullptr && DlcRefusal(20, 1, 0) != nullptr, "no DLC2 refuses");
    CHECK(DlcRefusal(1, 1, -1) != nullptr && strstr(DlcRefusal(1, 1, -1), "can't confirm DLC2"), "unreadable DLC2 check (-1) refuses");
    CHECK(DlcRefusal(5, 0, 1) != nullptr && DlcRefusal(5, -1, 1) != nullptr, "floor 5+: no / unreadable DLC1 refuses");
    CHECK(RowsShown(1) && !RowsShown(0) && !RowsShown(-1), "rows only with DLC2 confirmed");
    // row steps (wrap) and the ini clamps
    CHECK(FloorStep(1, -1) == 100 && FloorStep(100, 1) == 1 && FloorStep(95, 0) == 5 && FloorStep(1, 0) == 11, "floor step wraps, A = +10");
    CHECK(LayoutStep(0, -1) == 20 && LayoutStep(20, 1) == 0 && TargetStep(6, 1) == 0 && TargetStep(0, -1) == 6, "layout / target wrap");
    CHECK(ClampFloor(0) == 1 && ClampFloor(101) == 1 && ClampFloor(57) == 57 && ClampLayout(21) == 0 && ClampTarget(-1) == 6 && ClampTarget(3) == 3, "ini clamps");
    // packed pick: the layout only counts above floor 20
    { const Pick p = UnpackPick(PackPick(57, 12, 3)); CHECK(p.floor == 57 && p.layout == 12 && p.target == 3 && PickOk(p), "pack / unpack Depths"); }
    { const Pick p = UnpackPick(PackPick(7, 12, 6)); CHECK(p.floor == 7 && p.layout == 0 && p.target == 6, "floors 1-20 drop the layout"); }
    CHECK(PackPick(1, 0, 0) != 0, "a pick is never 0 (0 = none)");
    CHECK(!PickOk(Pick{0, 0, 0}) && !PickOk(Pick{101, 0, 0}) && !PickOk(Pick{5, 0, 7}), "bad picks refused");
    // request block
    { uint8_t b[16]; memset(b, 0xCC, sizeof b); BuildBlock(b, 0x0ABCDEF1u, 30, 3, 40);
      uint32_t s; memcpy(&s, b, 4);
      CHECK(s == 0x0ABCDEF1u && b[4] == 30 && b[5] == 2 && b[6] == 3 && b[7] == 0 && b[8] == 1 && b[15] == 0, "Commander block, reached"); }
    { uint8_t b[16]; BuildBlock(b, 1, 5, 0, 4); CHECK(b[5] == 1 && b[6] == 0 && b[8] == 0, "field start above the reached floor"); }
    { uint8_t b[16]; BuildBlock(b, 1, 5, 6, -1); CHECK(b[5] == 3 && b[6] == 0 && b[8] == 0, "Floor Boss, reached unreadable"); }
    // mission queue
    { uint8_t q[3 * 0x68] = {}; q[4] = 0x58; q[0x68 + 8] = 1;
      CHECK(FreeSlot(q, 0x68) == 2, "first free slot (id and +8 both 0)");
      q[2 * 0x68 + 5] = 0x7B; CHECK(FreeSlot(q, 0x68) == -1, "full queue");
      CHECK(QueuedId(q, 0x68, 2) == 0x7B00u && QueuedId(q, 0x68, 3) == 0, "queued id"); }
    { uint8_t q[3 * 0x58] = {}; q[4] = 1; CHECK(FreeSlot(q, 0x58) == 1, "pre-DLC2 slot size"); }
    // seed mix: 28 bits, low 16 never 0, changes state
    { uint64_t st = 0; bool ok = true; uint32_t last = 0;
      for (uint64_t t = 0; t < 20000; ++t) { const uint32_t s = SeedMix(st, t * 977); ok = ok && s <= 0x0FFFFFFFu && (s & 0xFFFF) != 0 && s != last; last = s; }
      CHECK(ok, "seed range"); }
    // layout search
    { int calls = 0; uint32_t next = 100;
      auto ns = [&]() { return next++; };
      auto tpl = [&](uint32_t seed, int) { ++calls; return (int)(seed % 20) + 1; };
      SeedPick r = PickSeed(7, 5, ns, tpl);
      CHECK(r.tpl == 7 && r.found && !r.fault && calls == 0, "floors 1-20 never call the game's template");
      r = PickSeed(55, 0, ns, tpl);
      CHECK(r.found && r.tries == 1 && calls == 1, "random Depths layout: one call");
      r = PickSeed(55, 13, ns, tpl);
      CHECK(r.found && r.tpl == 13 && r.seed % 20 + 1 == 13, "wanted Depths layout found");
      r = PickSeed(55, 13, ns, [](uint32_t, int) { return 4; }, 50);
      CHECK(!r.found && !r.fault && r.tries == 50, "layout never returned: not found after maxTries");
      r = PickSeed(55, 13, ns, [](uint32_t, int) { return -1; });
      CHECK(r.fault && !r.found, "template fault"); }
    printf("carnage_calc_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
