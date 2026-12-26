// color_calc.h - one colour of a mod, the same everywhere: the presets, an own colour (hue, saturation, brightness). Pure C and
// C++, no Windows. The menu row is Type=color (shared/n3manifest.h), reading it is color_live.h. How to add a colour: COLORS.md next to this file.
#ifndef N3_COLOR_CALC_H
#define N3_COLOR_CALC_H
#include <stdint.h>
#include <string.h>
// A colour word (one 32-bit value, so another thread always reads a whole one): bits 0..23 = B, G, R of the tint (brightest channel 255),
// 24..30 = brightness in percent (127 = RGB: ColorNow makes the colour of this moment from it), 31 = on. Without bit 31 it is the number of one of the mod's own choices, 0 = the first.
#define COLOR_ON 0x80000000u
enum { COLOR_TURN_MS = 6000, COLOR_HUE = 200, COLOR_SAT = 80, COLOR_BRI = 100 };  // one turn of the wheel; what the three sliders are at first
enum { COLOR_FIXED = 0, COLOR_OWN = 1, COLOR_RGB = 2 };  // RGB: runs through all colours all the time
// The one list every colour row offers. A place in it is the number saved in the players' settings: NEW ONES ONLY AT THE END, never move or
// remove one. A line added here is in every colour row, in the game and in Mod Forge (tools/gen_colors.py writes Mod Forge's copies).
static const struct { const char* name; int16_t hue; uint8_t sat, bri, kind; } k_color[] = {
    {"Red", 0, 100, 100, COLOR_FIXED},
    {"Orange", 25, 100, 100, COLOR_FIXED},
    {"Gold", 45, 90, 100, COLOR_FIXED},
    {"Green", 120, 85, 100, COLOR_FIXED},
    {"Cyan", 185, 90, 100, COLOR_FIXED},
    {"Blue", 220, 90, 100, COLOR_FIXED},
    {"Purple", 275, 85, 100, COLOR_FIXED},
    {"Pink", 325, 70, 100, COLOR_FIXED},
    {"White", 0, 0, 100, COLOR_FIXED},
    {"My own colour", 0, 0, 0, COLOR_OWN},
    {"RGB", 0, 0, 0, COLOR_RGB},
};
enum { COLOR_COUNT = (int)(sizeof k_color / sizeof k_color[0]) };
static inline int ColorClamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline uint32_t ColorPack(int hue, int sat, int bri) {
    const int h = ((hue % 360) + 360) % 360, s = ColorClamp(sat, 0, 100), v = ColorClamp(bri, 0, 100);
    const int f = h % 60, lo = 255 - (255 * s + 50) / 100;                  // the darkest channel
    const int up = lo + ((255 - lo) * f + 30) / 60, down = lo + ((255 - lo) * (60 - f) + 30) / 60;
    int r = 255, g = lo, b = lo;
    switch (h / 60) {
        case 0: g = up; break;
        case 1: r = down; g = 255; break;
        case 2: r = lo; g = 255; b = up; break;
        case 3: r = lo; g = down; b = 255; break;
        case 4: r = up; b = 255; break;
        default: b = down; break;
    }
    return COLOR_ON | (uint32_t)v << 24 | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}
// The number in the ini, for a row with `front` choices of the mod's own (Items=, 1 or more): those first, then the list above.
static inline int ColorKind(int front, int pick) { return pick >= front && pick - front < COLOR_COUNT ? k_color[pick - front].kind : -1; }  // -1 = one of the mod's own, or no choice
static inline const char* ColorName(int front, int pick) { return ColorKind(front, pick) < 0 ? "" : k_color[pick - front].name; }
static inline int ColorOwnPick(int front) { int i = 0; while (k_color[i].kind != COLOR_OWN) ++i; return front + i; }  // the number of "My own colour"
// RGB as a word: no pick has brightness 127. The real brightness is in the low byte, bit 8 = half a turn ahead (an outline, so it never has the colour of what it is around).
enum { COLOR_HALF = 0x100 };
static inline uint32_t ColorTurnWord(int percent, int half) { return COLOR_ON | 127u << 24 | (half ? COLOR_HALF : 0) | (uint32_t)percent; }
static inline int ColorIsTurn(uint32_t word) { return (word & COLOR_ON) && (word >> 24 & 127) == 127; }
static inline uint32_t ColorTurn(uint32_t ms) { return ColorPack((int)((ms % COLOR_TURN_MS) * 360u / COLOR_TURN_MS), 100, 100); }  // the colour of RGB at this moment
static inline uint32_t ColorNow(uint32_t word, uint32_t ms) { return ColorIsTurn(word) ? (ColorTurn(ms + (word & COLOR_HALF ? COLOR_TURN_MS / 2 : 0)) & 0x80FFFFFFu) | (word & 0x7F) << 24 : word; }
static inline uint32_t ColorWord(int front, int pick, int hue, int sat, int bri) {
    const int kind = ColorKind(front, pick);
    if (kind < 0) return pick > 0 && pick < front ? (uint32_t)pick : 0;
    if (kind == COLOR_RGB) return ColorTurnWord(100, 0);
    return kind == COLOR_OWN ? ColorPack(hue, sat, bri) : ColorPack(k_color[pick - front].hue, k_color[pick - front].sat, k_color[pick - front].bri);
}
// For drawing. usual = what the mod draws without a pick, 0xAARRGGBB; its first byte stays.
static inline uint32_t ColorRgb(uint32_t word, uint32_t usual) {
    if (!(word & COLOR_ON)) return usual;
    const uint32_t v = word >> 24 & 127;
    return (usual & 0xFF000000u) | ((word >> 16 & 255) * v + 50) / 100 << 16 | ((word >> 8 & 255) * v + 50) / 100 << 8 | ((word & 255) * v + 50) / 100;
}
static inline uint32_t ColorFlip(uint32_t c) { return (c & 0xFF00FF00u) | (c & 255) << 16 | (c >> 16 & 255); }  // RRGGBB <-> BBGGRR (COLORREF, the overlay)
// The three slider keys of a colour row: the pick's key and Hue / Saturation / Brightness behind it ("TextColor" -> "TextColorHue"). A
// section with only one colour may call the pick Preset or Color: then they are just Hue, Saturation, Brightness.
static inline const char* ColorKeyStem(const char* key) { return !strcmp(key, "Preset") || !strcmp(key, "Color") ? "" : key; }
#endif
