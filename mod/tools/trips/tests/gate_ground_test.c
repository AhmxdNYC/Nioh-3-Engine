// The Return object stands on the floor (training/gate_ground_calc.h). Numbers from the session of 12-22, 23:16 - 23:25 (arena R7B35).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../trips_gate_ground.h"
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static const float P[3] = {218606, 13724, 270706};             // the stored pose
#define GX 218526.0f
#define GZ 270911.0f
int main(void) {
    const char* src = "";
    GgSample s[41]; int n = 0;
    for (int i = 0; i < 40; ++i) s[n++] = (GgSample){219600.0f + i, 13645, 269400, (uint32_t)i * 500};    // the whole fight far from the object
    s[n++] = (GgSample){P[0], P[1], P[2], 0};                   // 23:16:03 / 23:22:41: put back on the pose in the same tick
    CHECK(GgFloor(s, n, GX, GZ, 13724, P, &src) == 13645);      // it was 13724
    s[40] = (GgSample){P[0], 13624, P[2], 0};                   // landed
    CHECK(GgFloor(s, n, GX, GZ, 13724, P, &src) == 13624 && strstr(src, "near"));
    s[3] = (GgSample){GX + 80, 13627, GZ, 9000}; s[40] = (GgSample){P[0], P[1], P[2], 0};
    CHECK(GgFloor(s, n, GX, GZ, 13724, P, &src) == 13627);      // 23:20:00
    s[3] = (GgSample){GX + 80, 13900, GZ, 9000}; s[40].y = 13624; CHECK(GgFloor(s, n, GX, GZ, 13724, P, &src) == 13624);   // a jump
    // a win right after the start: the trail still has the frozen seconds on the pose, the player stands far away
    for (int i = 0; i < 20; ++i) s[i] = (GgSample){P[0], P[1], P[2], 15000};
    for (int i = 20; i < 41; ++i) s[i] = (GgSample){219600, 13630, 269400, 500};
    CHECK(GgFloor(s, 41, GX, GZ, 13724, P, &src) == 13630 && strstr(src, "median"));
    CHECK(GgFloor(s, 20, GX, GZ, 13724, P, &src) == 13724 && GgFloor(s, 0, GX, GZ, 13724, 0, &src) == 13724);
    s[0] = (GgSample){GX, 13000, GZ, 0}; s[1] = (GgSample){GX, 13624, GZ, 40000}; CHECK(GgFloor(s, 2, GX, GZ, 13724, P, &src) == 13724);  // another floor / too old
    // the wait: 16 ms ticks, 300 ms held by the warp, then falling
    { GgLand g = {0}; uint32_t t = 5000, at = 0; for (; !at && t < 20000; t += 16) if (GgLanded(&g, t, t < 5300)) at = t; CHECK(at >= 5300 + GG_FALL_MS && at < 5300 + GG_FALL_MS + 40); }
    { GgLand g = {0}; uint32_t t = 5000, at = 0; for (; !at && t < 20000; t += 16) if (GgLanded(&g, t, 1)) at = t; CHECK(at >= 5000 + GG_HELD_MAX_MS && at < 9040); }
    { GgLand g = {0}; CHECK(!GgLanded(&g, 1000, 0)); CHECK(!GgLanded(&g, 90000, 0)); CHECK(!GgLanded(&g, 90016, 1) && !GgLanded(&g, 90032, 0)); }  // an old wait does not count
    // The game's own end-mission box: Boss Matches hooks the same two functions first and its jump covers their first 7 bytes. A pattern that starts
    // there is not found any more, and the box came back (log 23:11:18 "2 missing: 12A1F80 23F8CC0").
    { FILE* f = fopen("../../Nioh3Training/rvas.json", "rb"); char* b = calloc(1, 4 << 20); CHECK(f && b);
      if (f && b) { fread(b, 1, (4 << 20) - 1, f); fclose(f);
        for (int i = 0; i < 2; ++i) { const char* a = strstr(b, i ? "\"0x23F8CC0\"" : "\"0x12A1F80\""); const char* o = a ? strstr(a, "\"offset\": ") : 0; CHECK(o && atoi(o + 10) == -7); } }
      free(b); }
    printf("gate_ground_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
