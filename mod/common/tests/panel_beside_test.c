// panel_beside_test.c - common/panel_beside.h: the panels that are windows stand beside the open mod menu and are back at their place when it closes.
// Offline: the service table is filled by hand. The shapes are those of the DPS Meter, the Boss numbers and the Arts Proficiency panel.
#include <stdio.h>
#include "../panel_beside.h"
#undef NDEBUG
#include <assert.h>
static int g_open;
static int PanelAt(int i, int r[6]) {
    static const int menu[6] = {1190, 24, 700, 1030, 1920, 1080};
    if (i != N3OV_PANEL_MENU) return -1;
    if (!g_open) return 0;
    memcpy(r, menu, sizeof menu);
    return 1;
}
int main(void) {
    static const struct { int xPm, yPm, chars, lines; } panel[] = {{830, 220, 30, 7}, {672, 66, 40, 2}, {838, 400, 24, 6}};  // as the game starts them: all under a menu on the right
    N3EfFns* f = (N3EfFns*)N3Ef();
    for (int i = 0; i < 3; ++i) {
        const BnGeo g = BnGeom(1920, 1080, panel[i].xPm, panel[i].yPm);
        const int own = N3StrokeWidth(g.fontPx) * panel[i].chars, h = g.pitch * panel[i].lines;
        int w = own, aside = 7;
        f->panel_at = NULL; g_open = 1;  // an older menu cannot tell: the panel stays
        assert(N3PanelBeside(g.x, g.top, &w, h, 1920, 1080, g.fontPx, &aside) == g.x && !aside && w == own);
        f->panel_at = PanelAt;
        const int x = N3PanelBeside(g.x, g.top, &w, h, 1920, 1080, g.fontPx, &aside);
        assert(aside == 1 && x >= 0 && x + w <= 1190 && w >= own && w >= N3StrokeWidth(g.fontPx) * (int)strlen(N3_BESIDE_NOTE));  // beside it, the note fits
        w = own; g_open = 0;  // closed: back
        assert(N3PanelBeside(g.x, g.top, &w, h, 1920, 1080, g.fontPx, &aside) == g.x && !aside && w == own);
        g_open = 1; w = own;  // a place the menu does not cover: stays
        assert(N3PanelBeside(100, g.top, &w, h, 1920, 1080, g.fontPx, &aside) == 100 && !aside && w == own);
    }
    puts("panel_beside_test: PASS");
    return 0;
}
