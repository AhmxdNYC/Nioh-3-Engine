// human 2026-12-20: offline preview of the Attack names overlay: the real AoRender drawing code (attack_overlay_draw.h) fed with a
// sample fight, composited over a dark "game" backdrop, written as BMP files (1080p sizes: base font 22 px, like BnGeom at 1920x1080).
// Frames: the panel at rest (4 lines: gold martial art, purple Transformed Art, blue skill, cream basic; the oldest fading), a new line
// mid slide-in, and a single first attack.
//   py -m ziglang cc -target x86_64-windows-gnu tools/ao_preview.c -lgdi32 -lmsimg32 -o build/ao_preview.exe && build\ao_preview.exe <outdir>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../../training/attack_overlay_draw.h"
#include "../../boss_numbers/boss_numbers.h"
static void Save(const char* path, const unsigned* px, int w, int h) {
    BITMAPFILEHEADER f = {0}; BITMAPINFOHEADER i = {0};
    i.biSize = sizeof i; i.biWidth = w; i.biHeight = -h; i.biPlanes = 1; i.biBitCount = 32;
    f.bfType = 0x4D42; f.bfOffBits = sizeof f + sizeof i; f.bfSize = f.bfOffBits + w * h * 4;
    FILE* o = fopen(path, "wb"); fwrite(&f, sizeof f, 1, o); fwrite(&i, sizeof i, 1, o); fwrite(px, 4, (size_t)w * h, o); fclose(o);
}
static void Shot(const char* dir, const char* name, const AoList* a, double now) {
    const int fontPx = 22, pad = 28, lines = AO_LINES_DEF;
    const AoLook k = AoLookFor(fontPx, lines); const int w = k.w, h = k.h;
    static uint32_t px[1200 * 400]; AoRender(px, w, h, a, now, lines, 8000.0, fontPx);
    const int W = w + 2 * pad, H = h + 2 * pad; static unsigned out[1400 * 600];
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {  // a "game" backdrop: dark at the top, a brighter patch lower right
        const int r = 46 + 60 * x / W * y / H, g = 40 + 50 * x / W * y / H, b = 36 + 30 * y / H;
        unsigned d = (unsigned)(r << 16 | g << 8 | b);
        const int sx = x - pad, sy = y - pad;
        if (sx >= 0 && sy >= 0 && sx < w && sy < h) {  // premultiplied over
            const uint32_t s = px[sy * w + sx]; const unsigned al = s >> 24; unsigned o = 0;
            for (int sh = 0; sh <= 16; sh += 8) { const unsigned sc = (s >> sh) & 255, dc2 = (d >> sh) & 255; o |= ((sc + dc2 * (255 - al) / 255) & 255) << sh; }
            d = o;
        }
        out[y * W + x] = d | 0xff000000;
    }
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\%s.bmp", dir, name); Save(p, out, W, H);
}
// reference strip: the Style Meter's own pop-up font (style_text.h SmPopFont, Georgia heavy italic) at the same size, to compare weights
static void MeterRef(const char* dir) {
    const AoLook k = AoLookFor(22, 1); const int w = k.w, h = k.h, pad = 28; static uint32_t px[1200 * 200]; memset(px, 0, sizeof px);
    HDC scr = GetDC(0), mdc = CreateCompatibleDC(scr); void* mv = 0; BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -(k.textPx * 3 / 2 + 2); bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    HBITMAP mb = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &mv, 0, 0); SelectObject(mdc, mb); HFONT f = SmPopFont(k.textPx);
    const int nw = AoMask(mdc, (uint32_t*)mv, w, k.textPx * 3 / 2 + 2, f, "Frost Moon: Earth", 17); (void)nw;
    SmPopOver(px, w, h, (const uint32_t*)mv, w, k.textPx * 3 / 2 + 2, k.padX, k.padY, 2, SM_POP_GOLD, 0, 1.f);
    const int W = w + 2 * pad, H = h + 2 * pad; static unsigned out[1400 * 300];
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const int r = 46 + 60 * x / W * y / H, g = 40 + 50 * x / W * y / H, b = 36 + 30 * y / H; unsigned d = (unsigned)(r << 16 | g << 8 | b);
        const int sx = x - pad, sy = y - pad;
        if (sx >= 0 && sy >= 0 && sx < w && sy < h) { const uint32_t s = px[sy * w + sx]; const unsigned al = s >> 24; unsigned o = 0;
            for (int sh = 0; sh <= 16; sh += 8) { const unsigned sc = (s >> sh) & 255, dc2 = (d >> sh) & 255; o |= ((sc + dc2 * (255 - al) / 255) & 255) << sh; } d = o; }
        out[y * W + x] = d | 0xff000000;
    }
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\ao_ref_meter_font.bmp", dir); Save(p, out, W, H);
    DeleteObject(f); DeleteObject(mb); DeleteDC(mdc); ReleaseDC(0, scr);
}
// v5: a full-width strip of a W x H game frame (1:1 pixels), the panel placed by AoPlace at the given X / Y like in game
static void Strip(const char* dir, const char* name, const AoList* a, double now, int GW, int GH, int xPm, int yPm) {
    const BnGeo g = BnGeom(GW, GH, xPm, yPm); const int lines = AO_LINES_DEF;
    const AoLook k = AoLookFor(g.fontPx, lines); int sx, sy; AoPlace(GW, GH, xPm, yPm, g.fontPx, lines, &sx, &sy);
    static uint32_t px[2600 * 900]; AoRender(px, k.w, k.h, a, now, lines, 8000.0, g.fontPx);
    const int pad = 20, H = k.h + 2 * pad, W = GW; static unsigned out[3840 * 900];
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const int r = 46 + 60 * x / W * y / H, gg = 40 + 50 * x / W * y / H, b = 36 + 30 * y / H; unsigned d = (unsigned)(r << 16 | gg << 8 | b);
        if (x >= W - 3) d = 0xC04040;  // the screen's right edge, marked red
        const int qx = x - sx, qy = y - pad;
        if (qx >= 0 && qy >= 0 && qx < k.w && qy < k.h) { const uint32_t s = px[qy * k.w + qx]; const unsigned al = s >> 24; unsigned o = 0;
            for (int sh = 0; sh <= 16; sh += 8) { const unsigned sc = (s >> sh) & 255, dc2 = (d >> sh) & 255; o |= ((sc + dc2 * (255 - al) / 255) & 255) << sh; } d = o; }
        out[y * W + x] = d | 0xff000000;
    }
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\%s.bmp", dir, name); Save(p, out, W, H);
}
int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : ".";
    AoList a; AoReset(&a);
    AoPush(&a, "Mid Quick 1", "Sword", AO_L_BASIC, 1000, 0);
    AoPush(&a, "Switch Stance: Blade", "", AO_L_MA, 2600, 0);  // human 2026-12-20: universal skills (Deflect ...) are not listed any more
    AoPush(&a, "Sword Ki: Wind", "Transformed", AO_L_TA, 4100, 0);
    AoPush(&a, "Frost Moon: Earth", "Martial Art", AO_L_MA, 5200, 0);
    Shot(dir, "ao_new_1_four_lines", &a, 6800.0);  // the oldest (age 5.8 s) is fading out
    AoPush(&a, "Mid Quick 2", "Switch Glaive", AO_L_BASIC, 7000, 0);
    Shot(dir, "ao_new_2_slide_in", &a, 7070.0);   // the new line 70 ms in: sliding / fading in, the rest gliding down
    { AoList b; AoReset(&b); AoPush(&b, "Mountain Breaker: Lightning", "Transformed", AO_L_TA, 1000, 0); Shot(dir, "ao_new_3_first_attack", &b, 1400.0); }
    {   // v5: the long name that went off screen, at the right edge of 1920 x 1080 and the user's 2560 x 1600 (X / Y = 790 / 200)
        AoList c; AoReset(&c);
        AoPush(&c, "Mid Quick 1", "", AO_L_BASIC, 1000, 0);
        AoPush(&c, "Frost Moon: Earth", "", AO_L_MA, 2000, 0);
        AoPush(&c, "Mountain Breaker: Lightning", "", AO_L_TA, 3000, 0);
        AoPush(&c, "Switch Stance: Retribution", "", AO_L_MA, 4000, 0);
        Strip(dir, "ao_v5_strip_1920", &c, 4600.0, 1920, 1080, 790, 200);
        Strip(dir, "ao_v5_strip_2560", &c, 4600.0, 2560, 1600, 790, 200);
    }
    {   // v6: Switch Stance: Edge straight into the Mid light (0x61CC now "Mid Quick 1", then Mid Quick 2), 21 px at 1080p
        AoList d; AoReset(&d);
        AoPush(&d, "Low Quick 1", "", AO_L_BASIC, 1000, 0);
        AoPush(&d, "Switch Stance: Edge", "", AO_L_MA, 1200, 0);
        AoPush(&d, "Mid Quick 1", "", AO_L_BASIC, 2100, 0);
        AoPush(&d, "Mid Quick 2", "", AO_L_BASIC, 2500, 0);
        Strip(dir, "ao_v6_strip_1920", &d, 2900.0, 1920, 1080, 790, 200);
        Strip(dir, "ao_v6_strip_2560", &d, 2900.0, 2560, 1600, 790, 200);
        AoPush(&d, "Switch Stance: Retribution", "", AO_L_MA, 2700, 0);
        Strip(dir, "ao_v6_strip_2560_long", &d, 3100.0, 2560, 1600, 790, 200);
    }
    {   // v7: the size row's range ends and the new default (26 px at 1080p) at the user's 2560 x 1600
        AoList e; AoReset(&e);
        AoPush(&e, "Mid Quick 1", "", AO_L_BASIC, 1000, 0);
        AoPush(&e, "Frost Moon: Earth", "", AO_L_MA, 2000, 0);
        AoPush(&e, "Mountain Breaker: Lightning", "", AO_L_TA, 3000, 0);
        AoPush(&e, "Switch Stance: Retribution", "", AO_L_MA, 4000, 0);
        g_ao_size = AO_SIZE_MIN; Strip(dir, "ao_v7_strip_2560_min", &e, 4600.0, 2560, 1600, 790, 200);
        g_ao_size = AO_SIZE_DEF; Strip(dir, "ao_v7_strip_2560_default", &e, 4600.0, 2560, 1600, 790, 200);
        g_ao_size = AO_SIZE_MAX; Strip(dir, "ao_v7_strip_2560_max", &e, 4600.0, 2560, 1600, 790, 200);
        g_ao_size = AO_SIZE_DEF;
    }
    MeterRef(dir);
    printf("preview written to %s\n", dir);
    return 0;
}
