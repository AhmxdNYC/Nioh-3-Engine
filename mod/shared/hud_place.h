// hud_place.h - Style Meter's on-screen place and size rule, shared (2.0.16-test11, user 02:28: the Boss Rush HUD movable "by
// inheritance", the same system as the Style Meter display). Moved here, not copied, from:
//   - Style Meter's placement (style_meter/style_meter_game.h, the meter's draw loop: rx = W * StyleMeterX / 1000, cy = H * StyleMeterY
//     / 1000, -1 = the default place) -> N3PlaceAnchor;
//   - the Boss Rematch menu rows 'Style meter left/right' / 'up/down' (practice/practice_stats_menu.h StyStep / StyValueText kind 4:
//     per-mille, 1 % steps, 0 .. 1000, shown as "12.3 %") -> N3PlaceStep / N3PlaceText;
//   - the 'Style meter size' row's steps and their stepping (StyStep's list case) -> N3_SIZE_STEPS / N3StepList.
// Pure C: Nioh3BossRematch/tests/boss_rush_test.cpp and Nioh3EngineFix/tests/rushhud_test.cpp check it.
#ifndef N3_HUD_PLACE_H
#define N3_HUD_PLACE_H
#include <stdio.h>

#define N3_SIZE_STEPS {50, 60, 75, 85, 100, 115, 130, 150, 175, 200, -1}  // 'Style meter size' (and the Boss Rush HUD size), %
// a per-mille place one 1 % step on (dir -1 / +1), rounded to whole percent, 0 .. 1000
static inline int N3PlaceStep(int v, int dir) { const int w = (v + 5) / 10 * 10 + dir * 10; return w < 0 ? 0 : w > 1000 ? 1000 : w; }
static inline void N3PlaceText(int v, char* b, size_t n) { snprintf(b, n, "%d.%d %%", v / 10, v % 10); }
// the pixel of a per-mille place along an extent; permille < 0 = the default place (defPx)
static inline int N3PlaceAnchor(int extent, int permille, int defPx) { return permille >= 0 ? (int)((long long)extent * permille / 1000) : defPx; }
// a value list (ending in -1, at most 12) one step on (dir -1 / +1); a value between steps goes to the next one in that direction
static inline int N3StepList(const int* st, int v, int dir) {
    int cnt = 0; while (cnt < 12 && st[cnt] >= 0) ++cnt;
    if (!cnt) return v;
    if (dir > 0) { for (int i = 0; i < cnt; ++i) if (st[i] > v) return st[i]; return st[cnt - 1]; }
    if (dir < 0) { for (int i = cnt - 1; i >= 0; --i) if (st[i] < v) return st[i]; return st[0]; }
    return v;
}
#endif
