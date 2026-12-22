// flank_test.c - pure part of src/flank.h: gcc -O0 -Wall -Isrc tests/flank_test.c -o /tmp/fk -lm
#define RX_PURE_ONLY
#include <stdio.h>
#include <string.h>
#include "../../ai/flank.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    CK(fabsf(FkNorm(-10) - 350) < 0.01f && fabsf(FkNorm(370) - 10) < 0.01f);
    CK(FkDiff(350, 10) == 20 && FkDiff(0, 180) == 180 && FkDiff(90, 90) == 0);
    CK(fabsf(FkAngle(0, 0, 0, 100) - 0) < 0.01f && fabsf(FkAngle(0, 0, 100, 0) - 90) < 0.01f && fabsf(FkAngle(0, 0, 0, -100) - 180) < 0.01f);
    // three enemies bunched in front: one fights (not spare), two spare -> slots 120 deg apart
    { float a[3] = {0, 15, 340}; uint8_t sp[3] = {0, 1, 1}; float s[3]; FkPlan(a, sp, 3, s);
      CK(s[0] == a[0]);
      CK(FkDiff(s[1], 120) < 1 || FkDiff(s[1], 240) < 1); CK(FkDiff(s[2], 120) < 1 || FkDiff(s[2], 240) < 1); CK(FkDiff(s[1], s[2]) > 100); }
    // four, two fighting at 0 and 20: slots 0,90,180,270 (from the first fixed); the fixed enemies take 0 and 90 -> spares get 180 / 270 (even spread, no pile-up)
    { float a[4] = {0, 20, 10, 30}; uint8_t sp[4] = {0, 0, 1, 1}; float s[4]; FkPlan(a, sp, 4, s);
      CK(FkDiff(s[2], 180) < 1 || FkDiff(s[2], 270) < 1); CK(FkDiff(s[3], 180) < 1 || FkDiff(s[3], 270) < 1); CK(FkDiff(s[2], s[3]) > 80); }
    // already even: nobody wants to move
    { float a[3] = {0, 120, 240}; uint8_t sp[3] = {0, 1, 1}; float s[3]; FkPlan(a, sp, 3, s); CK(!FkWants(a[1], s[1], 500, 40, 250, 1500) && !FkWants(a[2], s[2], 500, 40, 250, 1500)); }
    // wants: needs error, distance window
    CK(FkWants(0, 100, 600, 40, 250, 1500) && !FkWants(0, 20, 600, 40, 250, 1500) && !FkWants(0, 100, 200, 40, 250, 1500) && !FkWants(0, 100, 2000, 40, 250, 1500));
    // one spare, nobody fixed: slot from a[0]
    { float a[2] = {10, 20}; uint8_t sp[2] = {1, 1}; float s[2]; FkPlan(a, sp, 2, s); CK(FkDiff(s[0], s[1]) > 170); }
    // point round the player
    { float x, z; FkPoint(100, 100, 90, 300, &x, &z); CK(fabsf(x - 400) < 0.5f && fabsf(z - 100) < 0.5f); }
    // more than FK_MAX is clamped, not overrun
    { float a[20]; uint8_t sp[20]; float s[20]; for (int i = 0; i < 20; ++i) { a[i] = (float)i; sp[i] = i != 0; } FkPlan(a, sp, 20, s); CK(1); }
    // ---- sector planner (front -> sides -> back) ----
    CK(FkSectorOf(0) == 0 && FkSectorOf(44) == 0 && FkSectorOf(316) == 0 && FkSectorOf(90) == 1 && FkSectorOf(270) == 2 && FkSectorOf(180) == 3 && FkSectorOf(-90) == 2);
    // one fights at 0; two spare, both bunched in front: one takes a side, the other the OTHER side (never behind while a side is free)
    { float a[3] = {0, 10, 350}; uint8_t sp[3] = {0, 1, 1}; float s[3]; FkPlanSectors(a, sp, 3, 0, s, 0, 0);
      CK(s[0] == 0); CK(FkSectorOf(s[1]) != 0 && FkSectorOf(s[2]) != 0 && FkSectorOf(s[1]) != FkSectorOf(s[2]) && FkSectorOf(s[1]) != 3 && FkSectorOf(s[2]) != 3); }
    // three spare + one fighting: front, both sides taken, the third spare goes BEHIND
    { float a[4] = {0, 20, 340, 60}; uint8_t sp[4] = {0, 1, 1, 1}; float s[4]; FkPlanSectors(a, sp, 4, 0, s, 0, 0);
      int cnt[4] = {0, 0, 0, 0}; for (int i = 0; i < 4; ++i) ++cnt[FkSectorOf(s[i])]; CK(cnt[0] == 1 && cnt[1] == 1 && cnt[2] == 1 && cnt[3] == 1); }
    // a spare enemy already behind while the front is taken stays behind (no walk): sides free -> it prefers a side, but it is the LAST served (farthest from the front)
    { float a[2] = {0, 180}; uint8_t sp[2] = {0, 1}; float s[2]; FkPlanSectors(a, sp, 2, 0, s, 0, 0); CK(FkSectorOf(s[1]) == 1 || FkSectorOf(s[1]) == 2); }
    // nobody fights, spare near the front takes the front itself (it IS the reference)
    { float a[2] = {5, 200}; uint8_t sp[2] = {1, 1}; float s[2]; FkPlanSectors(a, sp, 2, 5, s, 0, 0); CK(s[0] == 5 && FkSectorOf(s[1] - 5) != 0); }
    // 7 enemies: capacity repeats, nobody gets an invalid slot
    { float a[7]; uint8_t sp[7]; float s[7]; for (int i = 0; i < 7; ++i) { a[i] = (float)(i * 3); sp[i] = i != 0; } FkPlanSectors(a, sp, 7, 0, s, 0, 0);
      int cnt[4] = {0, 0, 0, 0}; for (int i = 0; i < 7; ++i) ++cnt[FkSectorOf(s[i])]; CK(cnt[0] >= 1 && cnt[1] >= 1 && cnt[2] >= 1 && cnt[3] >= 1 && cnt[0] <= 2); }
    // 2026-12-08 "slots not sticky" fix: two spare enemies bunched together (would flip which takes which side on a tiny jitter without a hint) -
    // tell the planner enemy 1 held side B (sector 2) and enemy 2 held side A (sector 1) last tick; it must keep those, not re-sort by current angle.
    { float a[3] = {0, 10, 12}; uint8_t sp[3] = {0, 1, 1}; float s[3]; int prev[3] = {-1, 2, 1}, out[3];
      FkPlanSectors(a, sp, 3, 0, s, prev, out); CK(out[1] == 2 && out[2] == 1); }
    // with no hint (prevSector NULL) the same bunched case falls back to the plain closest-first rule, unaffected
    { float a[3] = {0, 10, 12}; uint8_t sp[3] = {0, 1, 1}; float s[3]; int out[3];
      FkPlanSectors(a, sp, 3, 0, s, 0, out); CK(out[1] != out[2] && out[1] != 0 && out[2] != 0); }
    // ARC STEP (user 2026-12-07: never cross past the player): enemy at 40 deg (front-right), slot at 300 (back-left side) -> goes the SHORT way (via the front, decreasing angle), <= 50 deg per step, never straight
    { float oa[1] = {40}; int od[1] = {450}; float ang, r; FkArcStep(40, 300, 450, 350, 50, oa, od, 1, 0, &ang, &r); CK(fabsf(FkSigned(40, ang)) <= 50.01f); CK(FkSigned(40, 300) < 0 ? FkSigned(40, ang) < 0 : FkSigned(40, ang) > 0); CK(r >= 350.0f);
      // chord clearance from the player stays >= 0.85 r
      CK(cosf(fabsf(FkSigned(40, ang)) * 0.5f * 0.01745329f) > 0.85f); }
    // an enemy on the arc at similar radius: go OUTSIDE it
    { float oa[2] = {40, 10}; int od[2] = {450, 400}; float ang, r; FkArcStep(40, 300, 450, 350, 50, oa, od, 2, 0, &ang, &r); CK(r >= 570.0f); }
    // near slot: single step reaches it
    { float oa[1] = {0}; int od[1] = {400}; float ang, r; FkArcStep(0, 30, 400, 350, 50, oa, od, 1, 0, &ang, &r); CK(fabsf(ang - 30.0f) < 0.01f); }
    printf(fails ? "flank_test: %d FAILED\n" : "flank_test: all ok\n", fails);
    return fails != 0;
}
