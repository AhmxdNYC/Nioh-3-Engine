// carnage_calc_test.cpp - Carnage Select's pure rules (carnage_calc.h): rows shown, row steps, the packed pick. The start's
// own rules: mod/tools/trips/tests/trips_boss_test.c. Built and run by ../build.bat.
#include <stdio.h>
#include <string.h>
#include "../carnage_calc.h"

static int g_n = 0, g_bad = 0;
#define CHECK(c, what) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL %s (line %d)\n", what, __LINE__); } } while (0)

int main() {
    using namespace carn;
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
    printf("carnage_calc_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
