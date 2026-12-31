// mu_text.h - fonts of the MenuUi painter: Selawik inside the DLL, system fonts for characters it does not have, glyph cache.
#ifndef MU_TEXT_H
#define MU_TEXT_H
#include "mu_calc.h"

enum { MU_REG = 0, MU_SEMI = 1, MU_BOLD = 2 };
enum {
    MU_IC_BOX = 0, MU_IC_WARN, MU_IC_LEFT, MU_IC_RIGHT, MU_IC_UP, MU_IC_DOWN,
    MU_IC_CH_LEFT, MU_IC_CH_RIGHT, MU_IC_CH_DOWN, MU_IC_CHECK,
    MU_IC_CUBE, MU_IC_SWORDS, MU_IC_GRID, MU_IC_PEN, MU_IC_BOOT, MU_IC_ONI,
    MU_IC_BARS, MU_IC_SLIDERS, MU_IC_EYE, MU_IC_KEY, MU_IC_GEAR, MU_IC_SHIELD,
    MU_IC_SEARCH, MU_IC_FILTER, MU_IC_SORT, MU_IC_INFO, MU_IC_MENU, MU_IC_EMBLEM,
    MU_IC_SPARK, MU_IC_CAMERA,
    MU_IC_COUNT
};  // drawn shapes (no font needed)
#define MU_FONT_ICONS 255
float MuIconAdv(int icon);  // advance width in ems for MU_IC_*

typedef struct MuGlyphRef { uint16_t gid; uint8_t font, pad; float adv; } MuGlyphRef;  // adv for size 1
typedef struct MuBitmap { const uint8_t* px; int w, h, x, y; } MuBitmap;              // x, y from the pen position

int MuTextInit(const void* res_module);                      // 1 = the three built-in fonts are ready
MuGlyphRef MuGlyph(int weight, uint32_t cp);                 // never fails: a missing character is a small box
MuBitmap MuGlyphBitmap(int font, int gid, float size, int sub);  // sub = quarter pixels to the right, 0..3; valid until the next call
void MuTextForget(void);                                     // after a fault: empty the glyph cache
const void* MuResource(int id, int* size);
void MuTextFrame(void);                                      // a paint starts: it may look through font files for g_muScanMs again
extern int g_muScanMs;                                       // time one paint may spend on that
extern int g_muUnfinished;                                   // this paint shows boxes for characters that are still being looked for
extern int g_muNoSysFonts;                                   // tests: 1 = act as if there were no system fonts
#endif
