// fm_settings_test.c - frame_meter/fm_settings_calc.h: the Frame Meter's own settings table and Set rules. Offline.
#include <stdio.h>
#include "../../frame_meter/fm_settings_calc.h"
static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void) {
    // table: ids in range, unique ids and keys, default inside its range
    for (int i = 0; i < FMS_KEYS; ++i) {
        CHECK(kFmsSpec[i].id >= 0 && kFmsSpec[i].id < FMS_N);
        CHECK(kFmsSpec[i].def >= kFmsSpec[i].lo && kFmsSpec[i].def <= kFmsSpec[i].hi);
        for (int j = 0; j < i; ++j) CHECK(kFmsSpec[i].id != kFmsSpec[j].id && strcmp(kFmsSpec[i].key, kFmsSpec[j].key));
    }
    // the ids EngineFix's rows and Boss Rematch's Negative Ki row use (append-only ABI of the old Training PracticeStat ids)
    CHECK(PS_FRAME_METER == 7 && PS_PLAYER_METER == 10 && PS_NEG_KI_METER == 17 && PS_KI_WINDOW == 21 && PS_FRAME_STYLE == 33 &&
          PS_FRAME_SIZE == 34 && PS_FRAME_SCALE == 38 && PS_FRAME_X == 39 && PS_FRAME_Y == 40);
    CHECK(!FmsIsKey(0) && !FmsIsKey(1) && !FmsIsKey(41) && !FmsIsKey(42) && !FmsIsKey(-1) && !FmsIsKey(99));  // Training's own ids: not ours
    CHECK(!strcmp(FmsSpecOf(PS_FRAME_STYLE)->key, "FrameMeterStyle") && !strcmp(FmsSpecOf(PS_KI_WINDOW)->key, "KiWindow"));  // same names as [Practice]
    PstCfg c; FmsDefaults(&c);
    CHECK(c.v[PS_FRAME_SCALE] == 100 && c.v[PS_FRAME_X] == -1 && c.v[PS_FRAME_Y] == -1 && c.v[PS_FRAME_LEGEND] == 1 && c.v[PS_KI_WINDOW] == 0 && c.v[PS_NEG_KI_METER] == 0);
    CHECK(FmsClamp(PS_FRAME_SCALE, 10) == 50 && FmsClamp(PS_FRAME_SCALE, 999) == 150 && FmsClamp(PS_FRAME_Y, 95) == 90 && FmsClamp(PS_FRAME_SIZE, 3) == 2);
    int t[4];
    CHECK(FmsApply(&c, PS_FRAME_STYLE, -1, t) == 1 && t[0] == PS_FRAME_STYLE && t[1] == -1);  // toggle flip
    CHECK(FmsApply(&c, PS_FRAME_STYLE, -1, t) == 0);
    c.v[PS_KI_WINDOW] = 1;
    CHECK(FmsApply(&c, PS_FRAME_METER, 0, t) == 0 && c.v[PS_PLAYER_METER] == 0 && c.v[PS_FRAME_IFR] == 0 && c.v[PS_KI_WINDOW] == 0 && t[3] == PS_KI_WINDOW);  // master off hides all
    CHECK(FmsApply(&c, PS_FRAME_METER, 1, t) == 1 && c.v[PS_PLAYER_METER] == 1 && c.v[PS_FRAME_IFR] == 1 && t[3] == -1 && c.v[PS_KI_WINDOW] == 0);
    CHECK(FmsApply(&c, 1, 50, t) == -1 && FmsApply(&c, 41, 1, t) == -1);  // not a Frame Meter id: refused
    CHECK(FmsApply(&c, PS_FRAME_SCALE, 400, t) == 150);
    printf("fm_settings: %d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
