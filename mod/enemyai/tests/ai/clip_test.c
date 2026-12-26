// who is below the ground (ai/clip.h): a hill with a room under it, a bridge, a low wall
#define RX_PURE_ONLY
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "../../ai/clip.h"
static int bad; static void OK(int c, const char* s) { printf("%s %s\n", c ? "ok  " : "FAIL", s); bad += !c; }
typedef struct { float x0, x1, y; } Flat;   // level ground from x0 to x1 at the height y
static const Flat kF[] = {{-5000, 5000, 1000}, {2000, 3000, 600}, {6000, 9000, 0}, {6000, 7000, 900}, {10000, 11000, 100}};
static int Ray(const float a[3], const float b[3], int wide, float h[3], float n[3]) { (void)wide; float by = -1e9f;   // straight down only
    for (int i = 0; i < 5; ++i) if (a[0] >= kF[i].x0 && a[0] <= kF[i].x1 && a[1] >= kF[i].y && b[1] <= kF[i].y && kF[i].y > by) by = kF[i].y; if (by < -1e8f) return 0; h[0] = a[0]; h[1] = by; h[2] = a[2]; n[0] = n[2] = 0; n[1] = 1; return 1; }
static int S(float x, float y, float px, float py, int fresh, int aware) { const float p[3] = {x, y, 0}, q[3] = {px, py, 0}; return CtState(Ray, p, q, fresh, aware); }
int main(void) {
    OK(S(0, 1000, 0, 1000, 1, 0) == CT_OK && S(0, 1000, 0, 1000, 0, 1) == CT_OK, "on the hill");
    OK(S(0, 500, 0, 1000, 1, 0) == CT_BELOW && S(0, 500, 0, 1000, 0, 0) == CT_BELOW, "5 m under the hill with nothing below him, at any time");
    OK(S(0, 890, 0, 1000, 1, 0) == CT_IN && S(0, 890, 0, 1000, 0, 1) == CT_IN, "1.1 m in the ground");
    OK(S(0, 960, 0, 1000, 1, 0) == CT_OK, "40 cm (a slope, a step) is nothing");
    OK(S(2500, 600, 2500, 1000, 1, 0) == CT_LOWER, "4 m under his place on something under the hill: fell through");
    OK(S(2500, 600, 2500, 600, 1, 0) == CT_OK, "his place is in there: he belongs there");
    OK(S(2500, 600, 2500, 1000, 1, 1) == CT_OK && S(2500, 600, 2500, 1000, 0, 0) == CT_OK, "he noticed you, or it is long ago: he walked down");
    OK(S(6500, 400, 6500, 0, 1, 0) == CT_BELOW && S(6500, 400, 6500, 0, 0, 0) == CT_OK, "in the air under a bridge: later on not below the world, there is ground 4 m down");
    OK(S(8000, 0, 6500, 900, 1, 0) == CT_OK, "beside the bridge under the open sky");
    OK(S(10500, 700, 10500, 100, 0, 0) == CT_OK, "in the air under the open sky");
    OK(CtNeed(CT_BELOW, 1) == 4 && CtNeed(CT_BELOW, 0) == 12 && CtNeed(CT_IN, 1) == 8 && CtNeed(CT_IN, 0) == 20 && CtNeed(CT_LOWER, 1) == 4, "how long it must last");
    printf("%s\n", bad ? "FAILED" : "all ok"); return bad != 0; }
