// rush_ki_rgb.h - Boss Rush: the boss Ki bar colour of each speed phase (N3RK_*), shared by Training (training/rush_kicolor_calc.h, which
// paints it) and Boss Rematch (menu/boss_rush_menu.h: the colour named and drawn next to each speed row, test12 user 02:47). Pure C.
#ifndef N3_RUSH_KI_RGB_H
#define N3_RUSH_KI_RGB_H
#include <stdint.h>
enum { N3RK_STOCK = 0, N3RK_FAST = 1, N3RK_SLOW = 2, N3RK_OD = 3, N3RK_TEMPO = 4, N3RK_LAST = N3RK_TEMPO };
typedef struct N3RkRgb { uint8_t r, g, b; } N3RkRgb;
// The tint colour (multiplied by the quad's own brightness by KiTintPaint). Steady: the same colour at every time ms (test11: no pulse).
static inline N3RkRgb N3RkColor(int vis, uint32_t ms) {
    N3RkRgb c = {255, 255, 255};
    (void)ms;
    if (vis == N3RK_FAST) { c.r = 255; c.g = 90; c.b = 0; }          // orange (test11)
    else if (vis == N3RK_SLOW) { c.r = 60; c.g = 170; c.b = 255; }   // cool blue
    else if (vis == N3RK_OD) { c.r = 230; c.g = 20; c.b = 40; }      // crimson
    else if (vis == N3RK_TEMPO) { c.r = 190; c.g = 90; c.b = 255; }  // violet
    return c;
}
static inline const char* N3RkName(int vis) {
    return vis == N3RK_FAST ? "orange (faster)" : vis == N3RK_SLOW ? "blue (slower)" : vis == N3RK_OD ? "crimson (overdrive)" : vis == N3RK_TEMPO ? "violet (tempo shift)" : "stock";
}
#endif
