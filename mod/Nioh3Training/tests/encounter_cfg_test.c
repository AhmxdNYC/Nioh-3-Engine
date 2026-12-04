// encounter_cfg_test.c: gcc -O0 -w -Isrc tests/encounter_cfg_test.c -o /tmp/ect && /tmp/ect
#include <stdio.h>
#include <stdint.h>
#define RX_PURE_ONLY 1
#include "encounter_cfg.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    CK(EcLeanFor(1) == 0 && EcLeanFor(2) == 35 && EcLeanFor(3) == 70 && EcLeanFor(4) == 70 && EcLeanFor(5) == 100 && EcLeanFor(9) == 100);
    CK(EcShareFor(1) == 0 && EcShareFor(2) == 0 && EcShareFor(5) == 0);   // switch off
    g_ec_adds = 1;
    CK(EcShareFor(1) == 25 && EcShareFor(2) == 33 && EcShareFor(3) == 50 && EcShareFor(7) == 50);
    CK(EcAddMaxFor(1) == 3 && EcAddMaxFor(2) == 3 && EcAddMaxFor(4) == 2);
    // solo / pair weights 3,2,1 over 1..3 (total 6): r 0-49 -> 1, 50-83 -> 2, 84-99 -> 3
    CK(EcAddCount(1, 0) == 1 && EcAddCount(1, 49) == 1 && EcAddCount(1, 50) == 2 && EcAddCount(1, 83) == 2 && EcAddCount(1, 84) == 3 && EcAddCount(1, 99) == 3);
    // group max 2, weights 3,2 (total 5): r 0-59 -> 1, 60-99 -> 2
    CK(EcAddCount(3, 0) == 1 && EcAddCount(3, 59) == 1 && EcAddCount(3, 60) == 2 && EcAddCount(3, 99) == 2);
    int cnt[4] = {0}; for (int r = 0; r < 100; ++r) cnt[EcAddCount(1, r)]++;
    CK(cnt[1] == 50 && cnt[2] == 34 && cnt[3] == 16);
    g_ec_addmax[0] = 0; CK(EcAddCount(1, 10) == 0); g_ec_addmax[0] = 3;
    // camp growth: 40 % of the live set, min 1, max 6; off -> 0
    CK(EcCampAdds(1) == 1 && EcCampAdds(5) == 2 && EcCampAdds(9) == 4 && EcCampAdds(13) == 6 && EcCampAdds(15) == 6 && EcCampAdds(0) == 0);
    g_ec_camp = 0; CK(EcCampAdds(9) == 0);
    CK(EcClamp(5, 0, 3) == 3 && EcClamp(-1, 0, 3) == 0);
    // ---- live fight membership (TODO 3.19): engage 1500 cm, link 1100 cm, hold 5000 ms
    {   // A 5 m (engaged), B 20 m but 8 m from A (linked), C 20 m and 14 m from A (out), D 40 m but 5 m from B (B is only linked: no chain), E unreadable
        int d[5] = {500, 2000, 2000, 4000, -1};
        float x[5] = {500, 1300, 500, 2000, 0}, z[5] = {0, 0, 1900, 0, 0};   // player at the origin; A-B 800 cm, A-C 1900 cm, B-D 700 cm, A-D 1500 cm
        uint64_t t[5] = {0}; uint8_t in[5];
        CK(EcFight(5, d, x, z, 0, t, 10000, in) == 2);
        CK(in[0] == 1 && in[1] == 2 && in[2] == 0 && in[3] == 0 && in[4] == 0);
        CK(t[0] == 10000 && t[1] == 10000 && t[2] == 0);
        // A walks away to 18 m: nobody engaged; A and B are held for 5 s, then drop
        d[0] = 1800;
        CK(EcFight(5, d, x, z, 0, t, 12000, in) == 2 && in[0] == 3 && in[1] == 3);
        CK(EcFight(5, d, x, z, 0, t, 14999, in) == 2);
        CK(EcFight(5, d, x, z, 0, t, 15000, in) == 0 && !in[0] && !in[1]);
        // hold 0: no hysteresis
        g_ec_hold_ms = 0; d[0] = 500; EcFight(5, d, x, z, 0, t, 20000, in); d[0] = 1800; CK(EcFight(5, d, x, z, 0, t, 20001, in) == 0); g_ec_hold_ms = 5000;
        // link 0: only engaged count
        g_ec_link_cm = 0; d[0] = 500; CK(EcFight(5, d, x, z, 0, t, 30000, in) == 1 && in[0] == 1 && in[1] == 0); g_ec_link_cm = 1100;
        CK(EcFight(0, d, x, z, 0, t, 30000, in) == 0);
        // aware of the player: engaged at any distance (C at 20 m), and its neighbours within LinkM get linked; unreadable stays out
        { uint8_t aw[5] = {0, 0, 1, 0, 1}; uint64_t t2[5] = {0};
          CK(EcFight(5, d, x, z, aw, t2, 40000, in) == 3 && in[0] == 1 && in[1] == 2 && in[2] == 1 && in[3] == 0 && in[4] == 0); }
    }
    // ---- role lean roll (TODO 3.18): 0 never, 100 always, 35 -> 35 of 100 rolls
    { int yes = 0; for (uint32_t r = 0; r < 100; ++r) yes += EcHonour(35, r);
      CK(yes == 35); CK(!EcHonour(0, 0) && !EcHonour(0, 99)); CK(EcHonour(100, 99) && EcHonour(100, 12345));
      CK(EcLeanFor(EcFight(0, 0, 0, 0, 0, 0, 0, 0)) == 0); }
    printf(fails ? "encounter_cfg_test: %d FAILED\n" : "encounter_cfg_test: all ok\n", fails);
    return fails != 0;
}
