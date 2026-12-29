// field_map_test.c - ai/field_map.h, pure part: place -> spot on the map, the proof against the game's own icons, the picture.
#define RX_PURE_ONLY 1
#include <stdio.h>
#include <stdlib.h>
#include "../../ai/field_map.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    FmView w = {204800, 204800, 2000, 2000, 100, -50, 102400, 102400}; float u, v, x, y; CK(FmSane(&w));
    FmSpot(&w, 204800, 204800, &u, &v); CK(fabsf(u - 100) < 0.01f && fabsf(v + 50) < 0.01f);         // the middle of the region
    FmSpot(&w, 307200, 102400, &u, &v); CK(fabsf(u - 1100) < 0.01f && fabsf(v - 950) < 0.01f);        // east = right, north (-z) = up
    FmPixel(0, 0, 1920, 1080, &x, &y); CK(x == 960 && y == 540); FmPixel(100, 100, 3840, 2160, &x, &y); CK(x == 2120 && y == 880); FmPixel(100, 100, 3440, 1440, &x, &y); CK(fabsf(x - 1853.33f) < 0.1f && fabsf(y - 586.67f) < 0.1f);
    FmIcon l[10]; for (int i = 0; i < 10; ++i) { l[i].x = 110000.0f + 9000.0f * (float)i; l[i].z = 290000.0f - 7000.0f * (float)i; FmSpot(&w, l[i].x, l[i].z, &l[i].u, &l[i].v); }
    CK(FmProven(&w, l, 10) && !FmProven(&w, l, 1) && !FmProven(&w, l, 0)); l[3].u += 40; CK(FmProven(&w, l, 10)); l[4].v -= 40; CK(!FmProven(&w, l, 10)); FmView z = w; z.kx = 1500; CK(!FmProven(&z, l, 10)); z.sx = 0; CK(!FmSane(&z)); z = w; z.ox = NAN; CK(!FmSane(&z));
    static uint32_t px[64 * 48]; static const uint8_t m[4 * 3] = {255, 255, 255, 255, 0, 128, 0, 0, 255, 0, 0, 255};
    FmDiamond(px, 64, 48, 20, 20, 13, FM_NEW); CK((px[20 * 64 + 20] & 0xFFFFFF) == 0xFFD21E && px[20 * 64 + 20] >> 24 == 255 && !px[0]); FmDiamond(px, 64, 48, -5, -5, 13, FM_SWAP); FmDiamond(px, 64, 48, 63, 47, 13, FM_GONE);   // over the edge: cut
    FmText(px, 64, 48, 40, 10, m, 4, 3, 0xFFFFFF); CK(px[10 * 64 + 40] == 0xFFFFFFFF && px[9 * 64 + 40] == 0xFF000000); FmText(px, 64, 48, -2, -1, m, 4, 3, 0xFFFFFF); FmText(px, 64, 48, 62, 46, m, 4, 3, 0xFFFFFF);
    for (int i = 0; i < 64 * 48; ++i) { const uint32_t a = px[i] >> 24; CK((px[i] >> 16 & 255) <= a && (px[i] >> 8 & 255) <= a && (px[i] & 255) <= a); }   // premultiplied
    if (!fails) puts("field_map_test: ok"); return fails != 0;
}
