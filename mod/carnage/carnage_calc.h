// carnage_calc.h - Carnage Select's pure rules (Nioh3Carnage.dll; no Windows, no game memory). Tests: tests/carnage_calc_test.cpp.
// The row steps and the menu pick packed for the game thread. The start's own rules moved to mod/tools/trips/trips_carnage_calc.h.
// Original feature: Zack7214 (a62fc58e9 / 285313c8b, "Carnage start" rows on Training's Player tab, human 2026-12-18 / 2026-12-19).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace carn {

// Who may start it: N3CarnageDlcWhy (common/dlc_text.h).
// The Carnage rows are shown only when DLC2 is confirmed owned.
inline bool RowsShown(int owns9) { return owns9 == 1; }

// ---- the three rows (human 2026-12-18): floor 1-100 (Left / Right 1, A +10), Depths layout 0 random / 1-20, target 0-6 ----
inline int FloorStep(int floor, int dir) {
    const int d = dir == 0 ? 10 : dir < 0 ? -1 : 1;
    return ((floor - 1 + d) % 100 + 100) % 100 + 1;
}
inline int LayoutStep(int layout, int dir) { return ((layout + (dir < 0 ? -1 : 1)) % 21 + 21) % 21; }
inline int TargetStep(int target, int dir) { return ((target + (dir < 0 ? -1 : 1)) % 7 + 7) % 7; }
inline int ClampFloor(int v) { return v < 1 || v > 100 ? 1 : v; }
inline int ClampLayout(int v) { return v < 0 || v > 20 ? 0 : v; }
inline int ClampTarget(int v) { return v < 0 || v > 6 ? 6 : v; }

// The menu's pick for the game thread: floor << 8 | layout << 3 | target (target 0 field, 1-5 Commander, 6 Floor Boss; layout 0 =
// random, only for floors 21+). 0 = no pick.
inline int PackPick(int floor, int layout, int target) { return floor << 8 | (floor > 20 ? layout : 0) << 3 | target; }
struct Pick { int floor, layout, target; };
inline Pick UnpackPick(int arg) { return {arg >> 8, (arg >> 3) & 31, arg & 7}; }
inline bool PickOk(const Pick& p) { return p.floor >= 1 && p.floor <= 100 && p.target >= 0 && p.target <= 6 && p.layout >= 0 && p.layout <= 20; }

}  // namespace carn
