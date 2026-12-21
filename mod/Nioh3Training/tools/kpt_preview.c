// human 2026-12-15: offline preview of the Ki Pulse trainer panel: the real KptPaintAt drawing code (ki_pulse_draw.h) fed with sample
// states, composited over a dark background, written as BMP files (1080p sizes: font 22 px, pitch 24, like BnGeom at 1920x1080).
//   py -m ziglang cc -target x86_64-windows-gnu tools/kpt_preview.c -lgdi32 -o build/kpt_preview.exe && build\kpt_preview.exe <outdir>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../../shared/gdi_stroke_text.h"
#include "../../training/ki_pulse_draw.h"
static void Save(const char* path, const unsigned* px, int w, int h) {
    BITMAPFILEHEADER f = {0}; BITMAPINFOHEADER i = {0};
    i.biSize = sizeof i; i.biWidth = w; i.biHeight = -h; i.biPlanes = 1; i.biBitCount = 32;
    f.bfType = 0x4D42; f.bfOffBits = sizeof f + sizeof i; f.bfSize = f.bfOffBits + w * h * 4;
    FILE* o = fopen(path, "wb"); fwrite(&f, sizeof f, 1, o); fwrite(&i, sizeof i, 1, o); fwrite(px, 4, (size_t)w * h, o); fclose(o);
}
static void Shot(const char* dir, const char* name, const KptTrain* k) {
    const int fontPx = 22, pitch = 24, pad = 24;
    const int w = N3StrokeWidth(fontPx) * KPT_TOTAL_COLS, h = pitch * KPT_LINES;
    HDC scr = GetDC(0), dc = CreateCompatibleDC(scr); BITMAPINFO bi; memset(&bi, 0, sizeof bi); unsigned* bits = 0;
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, 0, 0); SelectObject(dc, bm);
    n3_stroke_layered = 1; KptPaintAt(dc, w, h, k, fontPx, pitch); n3_stroke_layered = 0; GdiFlush();
    for (int i = 0; i < w * h; ++i) if (!(bits[i] >> 24)) bits[i] = (bits[i] & 0xffffff) == 0xff00ff ? 0 : bits[i] | 0xff000000;
    const int W = w + 2 * pad, H = h + 2 * pad; static unsigned out[2000 * 600];
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {  // a dim warm "game" backdrop
        const int r = 40 + 30 * x / W, g = 34 + 20 * y / H, b = 30;
        unsigned d = (unsigned)(r << 16 | g << 8 | b);
        const int sx = x - pad, sy = y - pad;
        if (sx >= 0 && sy >= 0 && sx < w && sy < h) {
            const unsigned s = bits[sy * w + sx], a = (s >> 24) * 235 / 255;  // premultiplied source, 235 panel opacity
            unsigned o = 0;
            for (int sh = 0; sh <= 16; sh += 8) { const unsigned sc = ((s >> sh) & 255) * 235 / 255, dc2 = (d >> sh) & 255; o |= ((sc + dc2 * (255 - a) / 255) & 255) << sh; }
            d = o;
        }
        out[y * W + x] = d | 0xff000000;
    }
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\%s.bmp", dir, name); Save(p, out, W, H);
    DeleteObject(bm); DeleteDC(dc); ReleaseDC(0, scr);
}
static void Hist(KptTrain* k, const float* t, const int* g, int n) {
    for (int i = n - 1; i >= 0; --i) { KptShot s = {t[i], g[i], g[i] == KPT_G_EARLY ? (t[i] - 5.f) / 0.06f : 0.f}; KptPush(k, s);
        k->pulses += g[i] != KPT_G_MISSED; k->perfects += g[i] == KPT_G_PERFECT; k->early += g[i] == KPT_G_EARLY; k->missed += g[i] == KPT_G_MISSED; k->windows++; }
}
int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : ".";
    const float t[10] = {3.f, 2.f, 9.f, 4.f, 14.f, 0.f, 3.5f, 6.f, 1.f, 20.f};
    const int g[10] = {KPT_G_PERFECT, KPT_G_PERFECT, KPT_G_EARLY, KPT_G_PERFECT, KPT_G_EARLY, KPT_G_MISSED, KPT_G_PERFECT, KPT_G_EARLY, KPT_G_PERFECT, KPT_G_EARLY};
    KptTrain k; KptReset(&k); Hist(&k, t, g, 10); k.streak = 2; k.bestStreak = 3; k.rate = 0.06f;
    k.liveT74 = 17.f; Shot(dir, "kpt_1_window_running", &k);
    k.liveT74 = 3.f;  Shot(dir, "kpt_2_line_in_green", &k);
    { KptTrain e = k; KptShot s = {12.f, KPT_G_EARLY, (12.f - 5.f) / 0.06f}; KptPush(&e, s); e.pulses++; e.early++; e.streak = 0; e.liveT74 = -1.f; Shot(dir, "kpt_3_early", &e); }
    { KptTrain p = k; KptShot s = {2.5f, KPT_G_PERFECT, 0.f}; KptPush(&p, s); p.pulses++; p.perfects++; p.streak = 3; p.liveT74 = -1.f; Shot(dir, "kpt_4_perfect", &p); }
    { KptTrain z; KptReset(&z); Shot(dir, "kpt_0_fresh", &z); }
    printf("preview written to %s\n", dir);
    return 0;
}
