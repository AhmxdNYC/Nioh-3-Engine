// flank_test.c - pure part of ai/flank.h: angles, points, the leg round the player
#define RX_PURE_ONLY
#include <stdio.h>
#include <string.h>
#include "../../ai/flank.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    CK(fabsf(FkNorm(-10) - 350) < 0.01f && fabsf(FkNorm(370) - 10) < 0.01f);
    { const float big = 1e20f, tiny = -1e-9f, inf = 1e38f * 10.0f, x = FkNorm(big), y = FkNorm(tiny), z = FkNorm(inf); CK(x >= 0 && x < 360 && y >= 0 && y < 360 && z != z); }   // rubbish in never hangs the game (a loop until 2026-12-25)
    CK(FkDiff(350, 10) == 20 && FkDiff(0, 180) == 180 && FkDiff(90, 90) == 0);
    CK(fabsf(FkAngle(0, 0, 0, 100) - 0) < 0.01f && fabsf(FkAngle(0, 0, 100, 0) - 90) < 0.01f && fabsf(FkAngle(0, 0, 0, -100) - 180) < 0.01f);
    { float x, z; FkPoint(100, 100, 90, 300, &x, &z); CK(fabsf(x - 400) < 0.5f && fabsf(z - 100) < 0.5f); }
    // a leg round the player (user 2026-12-07: never cross past the player): enemy at 40 deg, spot at 300 -> the SHORT way, at most 50 deg, and well clear of the player
    { float oa[1] = {40}; int od[1] = {450}; float ang, r; FkArcStep(40, 300, 450, 350, 50, oa, od, 1, 0, &ang, &r); CK(fabsf(FkSigned(40, ang)) <= 50.01f && FkSigned(40, ang) < 0 && r >= 350); CK(cosf(fabsf(FkSigned(40, ang)) * 0.5f * 0.01745329f) > 0.85f); }
    // an enemy on the arc at similar radius: go OUTSIDE it
    { float oa[2] = {40, 10}; int od[2] = {450, 400}; float ang, r; FkArcStep(40, 300, 450, 350, 50, oa, od, 2, 0, &ang, &r); CK(r >= 570.0f); }
    // near spot: one leg reaches it
    { float oa[1] = {0}; int od[1] = {400}; float ang, r; FkArcStep(0, 30, 400, 350, 50, oa, od, 1, 0, &ang, &r); CK(fabsf(ang - 30.0f) < 0.01f); }
    printf(fails ? "flank_test: %d FAILED\n" : "flank_test: all ok\n", fails);
    return fails != 0;
}
