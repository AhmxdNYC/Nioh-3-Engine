// picture_geom.h - the 16:9 game picture inside the client and a text block anchored in it (pure, no game access).
// Moved out of boss_numbers/boss_numbers.h so other overlays (Arts Proficiency panel) use it without including a module's file
// (rule 12). Tests: Nioh3Training/tests/boss_numbers_test.c via boss_numbers.h.
#pragma once
#include <stdint.h>
typedef struct { int x, top, fontPx, pitch; } BnGeo;
// W x H = game client. The picture is the largest 16:9 rect centred in it (letterbox / pillarbox bars excluded).
static inline BnGeo BnGeom(int W, int H, int xPm, int yPm) {
    BnGeo g;
    if (W < 1) W = 1; if (H < 1) H = 1;
    if (xPm < 0) xPm = 0; if (xPm > 950) xPm = 950;
    if (yPm < 0) yPm = 0; if (yPm > 950) yPm = 950;
    int pw = W, ph = (int)((int64_t)W * 9 / 16);
    if (ph > H) { ph = H; pw = (int)((int64_t)H * 16 / 9); }
    const int ox = (W - pw) / 2, oy = (H - ph) / 2;
    g.fontPx = (int)((int64_t)ph * 22 / 1080); if (g.fontPx < 16) g.fontPx = 16;
    g.pitch = g.fontPx + 2;
    g.x = ox + (int)((int64_t)pw * xPm / 1000);
    g.top = oy + (int)((int64_t)ph * yPm / 1000);
    return g;
}
// Left edge for a panel (x, y, w, h) that would lie over the open mod menu (menu = x, y, w, h and the size of the picture they are measured in): the free side nearer to x, the height stays. No room on
// either side = the side with more of it, at the window's edge. *aside = it was moved. W x H = the window.
static inline int BnBesideMenu(int x, int y, int w, int h, const int menu[6], int W, int H, int gap, int* aside) {
    *aside = 0;
    if (menu[4] <= 0 || menu[5] <= 0) return x;
    const int mx = (int)((int64_t)menu[0] * W / menu[4]), mw = (int)((int64_t)menu[2] * W / menu[4]), my = (int)((int64_t)menu[1] * H / menu[5]), mh = (int)((int64_t)menu[3] * H / menu[5]);
    const int left = mx - gap - w, right = mx + mw + gap;
    *aside = x < mx + mw && x + w > mx && y < my + mh && y + h > my;
    if (!*aside) return x;
    if (left >= 0 && (right + w > W || x - left <= right - x)) return left;
    if (right + w <= W) return right;
    return mx >= W - mx - mw ? 0 : W - w > 0 ? W - w : 0;
}
