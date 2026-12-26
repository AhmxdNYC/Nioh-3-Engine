// clip.h - who is below the ground? Pure part of clip_tick.h, tested by tests/ai/clip_test.c
#pragma once
#include "scatter.h"
#define CT_FRESH 15000u   // ms after he came
enum { CT_OK = 0, CT_BELOW, CT_IN, CT_LOWER };
// is there ground for him anywhere below, 3 to 40 m?
static int CtDeep(ScRay ray, const float p[3]) { const float a[3] = {p[0], p[1] - 290.0f, p[2]}, b[3] = {p[0], p[1] - 4000.0f, p[2]}; float h[3], n[3]; return ray(a, b, 0, h, n) && n[1] > 0.3f; }
static int CtState(ScRay ray, const float p[3], const float* place, int fresh, int aware) {
    const int b = ScBelow(ray, p); if (b == 2) return fresh || !CtDeep(ray, p) ? CT_BELOW : CT_OK; if (b == 1) return CT_IN;
    return place && fresh && !aware && p[1] < place[1] - 200.0f && ScUnder(ray, p) && !ScUnder(ray, place) ? CT_LOWER : CT_OK; }
static int CtNeed(int st, int fresh) { return st == CT_IN ? fresh ? 8 : 20 : fresh ? 4 : 12; }   // looks in a row
