// color_test.c - the shared colours (color_calc.h, color_live.h). mod/combatcolors/build.bat runs it.
#include "../color_live.h"
static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
// Combat Colors as it was before the colours were shared (ap_fx_calc.h, 12-23): what the players' settings meant then
static int OldClamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static uint32_t OldPack(int hue, int sat, int bri) {
    const int h = ((hue % 360) + 360) % 360, s = OldClamp(sat, 0, 100), v = OldClamp(bri, 0, 100);
    const int f = h % 60, lo = 255 - (255 * s + 50) / 100;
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
    return 0x80000000u | (uint32_t)v << 24 | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}
static uint32_t OldChoice(int preset, int hue, int sat, int bri) {
    static const struct { int16_t hue; uint8_t sat, bri; } k[10] = {{0, 0, 0}, {0, 100, 100}, {25, 100, 100}, {45, 90, 100}, {120, 85, 100}, {185, 90, 100}, {220, 90, 100}, {275, 85, 100}, {325, 70, 100}, {0, 0, 100}};
    if (preset > 0 && preset < 10) return OldPack(k[preset].hue, k[preset].sat, k[preset].bri);
    return preset == 10 ? OldPack(hue, sat, bri) : 0;
}
static void Put(const char* ini, const char* k, const char* v) { CHECK(WritePrivateProfileStringA("S", k, v, ini)); }
int main(void) {
    for (int h = -400; h <= 760; ++h) for (int s = -5; s <= 105; ++s) for (int v = -5; v <= 105; v += 5) if (ColorPack(h, s, v) != OldPack(h, s, v)) { CHECK(!"pack"); return 1; }
    for (int p = -2; p <= 10; ++p) for (int h = 0; h < 360; h += 5) {
        CHECK(ColorWord(1, p, h, 80, 60) == OldChoice(p, h, 80, 60));                                 // every row but the perfect Ki Pulse
        const uint32_t w = ColorWord(2, p + 1, h, 80, 60); CHECK((w & COLOR_ON ? w : 0) == OldChoice(p, h, 80, 60));  // its row had one more in front
    }
    // the numbers in the players' settings: these places never change, new colours come behind them
    static const char* const k_names[10] = {"Red", "Orange", "Gold", "Green", "Cyan", "Blue", "Purple", "Pink", "White", "My own colour"};
    CHECK(COLOR_COUNT >= 10 && ColorOwnPick(1) == 10 && ColorOwnPick(2) == 11);
    for (int i = 0; i < 10; ++i) CHECK(!strcmp(ColorName(1, i + 1), k_names[i]) && !strcmp(ColorName(4, i + 4), k_names[i]));
    for (int i = 0; i < COLOR_COUNT; ++i) for (int j = 0; j < i; ++j) CHECK(strcmp(k_color[i].name, k_color[j].name));
    // the mod's own choices are their number, what is no choice is the first
    CHECK(ColorWord(3, 0, 1, 2, 3) == 0 && ColorWord(3, 2, 1, 2, 3) == 2 && ColorWord(3, -1, 1, 2, 3) == 0 && ColorWord(3, 3 + COLOR_COUNT, 1, 2, 3) == 0 && !*ColorName(3, 2));
    // RGB stands behind the ten, for good: a word that is no colour, ColorNow makes one of it. Red, green, blue in one turn, always full
    CHECK(!strcmp(ColorName(1, 11), "RGB") && ColorKind(2, 12) == COLOR_RGB && ColorIsTurn(ColorWord(1, 11, 9, 9, 9)) && ColorWord(1, 11, 9, 9, 9) == ColorTurnWord(100, 0) && !ColorIsTurn(0) && !ColorIsTurn(2));
    CHECK(ColorNow(ColorWord(1, 11, 0, 0, 0), 2000) == ColorPack(120, 100, 100) && ColorNow(ColorTurnWord(40, 1), 0) == ColorPack(180, 100, 40) && ColorNow(ColorPack(9, 9, 9), 77) == ColorPack(9, 9, 9) && ColorNow(0, 77) == 0);
    CHECK(ColorTurn(0) == ColorPack(0, 100, 100) && ColorTurn(2000) == ColorPack(120, 100, 100) && ColorTurn(4000) == ColorPack(240, 100, 100) && ColorTurn(6000) == ColorTurn(0));
    // drawing: no pick = as it is, to the bit; brightness counts; the first byte stays
    CHECK(ColorRgb(0, 0x12345678) == 0x12345678 && ColorRgb(2, 0xFFABCDEF) == 0xFFABCDEF);
    CHECK(ColorRgb(ColorPack(0, 100, 100), 0xD8000001) == 0xD8FF0000 && ColorRgb(ColorPack(0, 0, 50), 0) == 0x808080 && ColorRgb(ColorPack(0, 100, 0), 0xFFFFFFFF) == 0xFF000000);
    CHECK(ColorFlip(0x11223344) == 0x11443322);
    CHECK(!*ColorKeyStem("Preset") && !*ColorKeyStem("Color") && !strcmp(ColorKeyStem("TextColor"), "TextColor"));
    // from an ini, live
    char dir[MAX_PATH], ini[MAX_PATH]; GetTempPathA(sizeof dir, dir); GetTempFileNameA(dir, "col", 0, ini);
    ColorSlot a = COLOR_SLOT("S", "Preset", 1, 0), b = COLOR_SLOT_HUE("S", "TextColor", 2, 3, 45);
    CHECK(ColorLive(&a, "") == 0 && ColorRead(&a, ini) == 0 && ColorRead(&b, ini) == ColorPack(25, 100, 100));  // no file, no key: the default
    Put(ini, "Preset", "10"); CHECK(ColorRead(&a, ini) == ColorPack(200, 80, 100));  // the sliders as they start
    Put(ini, "Hue", "90"); Put(ini, "Saturation", "40"); Put(ini, "Brightness", "30"); CHECK(ColorRead(&a, ini) == ColorPack(90, 40, 30));
    Put(ini, "TextColor", "11"); CHECK(ColorRead(&b, ini) == ColorPack(45, 80, 100)); Put(ini, "TextColorHue", "100"); CHECK(ColorRead(&b, ini) == ColorPack(100, 80, 100));  // its own three keys
    a.asked = 0; CHECK(ColorLive(&a, ini) == ColorPack(90, 40, 30));
    Put(ini, "Preset", "1"); CHECK(ColorLive(&a, ini) == ColorPack(90, 40, 30)); Sleep(300); CHECK(ColorLive(&a, ini) == ColorPack(0, 100, 100));  // a change is there within a quarter of a second
    Put(ini, "Preset", "11"); Sleep(300); const uint32_t r1 = ColorLive(&a, ini); Sleep(200); const uint32_t r2 = ColorLive(&a, ini); CHECK(!ColorIsTurn(r1) && r1 & COLOR_ON && r1 != r2);  // RGB moves without a change of the file
    DeleteFileA(ini);
    printf(g_bad ? "color_test: %d FAILED\n" : "color_test: PASS\n", g_bad);
    return g_bad != 0;
}
