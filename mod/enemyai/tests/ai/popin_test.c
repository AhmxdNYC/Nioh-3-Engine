// popin_test.c - popin.h: never before your eyes, never at a shrine. gcc -O2 -I. tests/ai/popin_test.c -lm
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#define RX_PURE_ONLY 1
#include "../../ai/popin.h"
static int fails;
#define CK(c) do { if (!(c)) { if (fails < 20) printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static float D(const float* a, const float* b) { return hypotf(a[0] - b[0], a[2] - b[2]); }
int main(void) {
    CK(PpMay(5000, 0, 0) && !PpMay(4900, 0, 0) && PpMay(4100, 90, 0) && PpMay(4100, -170, 0) && !PpMay(4100, 60, 0) && !PpMay(3900, 180, 0) && PpMay(3100, 0, 1) && !PpMay(2900, 180, 1));   // his log: 12 m behind him, 18 m in front = never
    srand(3); int far_ = 0, hid = 0, none = 0;
    for (int i = 0; i < 200000; ++i) { const float pl[3] = {(float)(rand() % 100000), 0, (float)(rand() % 100000)}, a = (float)(rand() % 6283) / 1000.0f, r = (float)(rand() % 9000), o[3] = {pl[0] + sinf(a) * r, 5, pl[2] + cosf(a) * r}; float p[3]; const int t = rand() % 6, m = PpPlan(o, pl, t, p); const float mv = D(o, p);
        CK(p[1] == 5 && (!m || mv <= PP_PUSH + 5)); if (m == 1) { ++far_; CK(D(p, pl) >= PP_FAR + 190); } else if (m == 2) { ++hid; CK(D(p, pl) >= PP_HID - 5 && (r < 3002.0f || (t & 1))); } else { ++none; CK(r < 1910); }
        if (r >= PP_FAR + 210) CK(m == 1 && mv < 1); if (m == 1 && r > 100) CK(fabsf(remainderf(atan2f(p[0] - pl[0], p[2] - pl[2]) - a, 6.2831853f)) < 0.01f); }   // moved straight away from you: the far side of his group
    printf("plans: %d far, %d hidden only, %d not from here\n", far_, hid, none);
    float s[2]; int n = 0; for (int i = 0; i < AB_NKEEP; ++i) { if (kAbKeep[i].r != 35) continue; ++n; const float x = kAbKeep[i].x * 10.0f, z = kAbKeep[i].z * 10.0f; CK(PpShrine(kAbKeep[i].map, x + 2400, z, PP_SHRINE, s) && !PpShrine(0x7777, x, z, PP_SHRINE, s)); float p[3] = {x + 1000, 0, z + 500}; const float c[2] = {x, z}; PpAway(p, c, PP_SHRINE); CK(fabsf(hypotf(p[0] - x, p[2] - z) - PP_SHRINE) < 5); }
    CK(n == 297); { const float c[2] = {5, 5}; float p[3] = {5, 0, 5}; CK(PpAway(p, c, 100) == 100 && p[0] == 105); }
    CK(PpShrine(0xB1, 250231, 237743, 500, 0) && PpShrine(0x96, 283740, 239702, 500, 0));   // two he rested at
    // a place of his own: 50 m always; 25 m while a load has just ended; after 2 s 20 m outside of the picture, 15 m hidden; never in the picture, never nearer
    CK(PpMayHome(5000, 0, 0, 0, 0) && PpMayHome(2600, 0, 0, 1, 0) && !PpMayHome(2400, 0, 0, 1, 0) && !PpMayHome(2600, 0, 0, 0, 60000) && !PpMayHome(2100, 90, 0, 0, 1000) && PpMayHome(2100, -90, 0, 0, 2000) && !PpMayHome(1900, 90, 0, 0, 2000) && PpMayHome(1600, 0, 1, 0, 2000) && !PpMayHome(1400, 180, 1, 0, 9000) && !PpMayHome(4900, 60, 0, 0, 9000));
    { float v[2], w[2]; const int m = kAbKeep[0].map; int k = 0; while (kAbKeep[k].r != 35 || kAbKeep[k].map != m) ++k; const float x = kAbKeep[k].x * 10.0f, z = kAbKeep[k].z * 10.0f; PpView(m, 7, x + 9000, z, v); PpView(m, 7, x + 9000, z, w); CK(v[0] == w[0] && v[1] == w[1] && fabsf(hypotf(v[0] - x - 9000, v[1] - z) - 6000) < 5);
      PpView(0x7777, 7, 0, 0, v); PpView(0x7777, 8, 0, 0, w); CK(fabsf(hypotf(v[0], v[1]) - 6000) < 5 && hypotf(v[0] - w[0], v[1] - w[1]) > 100); }
    printf(fails ? "popin_test: %d FAILED\n" : "popin_test: OK\n", fails); return fails != 0; }
