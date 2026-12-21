// inputhist_preview.cpp - renders the SF6-style input history panel (inputhist_draw.h) offline to a TGA preview sheet, both skins
#define _CRT_SECURE_NO_WARNINGS
// (Xbox left, PlayStation right), with rows that use every history icon incl. the L3 / R3 stick-click caps (#173208). No game.
// cl /nologo /O2 /EHsc /std:c++17 /I..\overlay tests/inputhist_preview.cpp   then: inputhist_preview.exe out.tga [screenH]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "osd.h"
#include "padviz_png.h"
#include "padviz_atlas_data.h"

struct Img { int w = 0, h = 0; std::vector<float> px; };  // straight RGBA 0..1
static Img g_img;
static const padviz_png::Atlas* g_atlas = nullptr;
static void Blend(int x, int y, const float c[3], float a) {
    if (x < 0 || y < 0 || x >= g_img.w || y >= g_img.h || a <= 0.0f) return;
    float* d = &g_img.px[((size_t)y * g_img.w + x) * 4];
    for (int i = 0; i < 3; ++i) d[i] = c[i] * a + d[i] * (1 - a);
    d[3] = a + d[3] * (1 - a);
}
static void Sample(const padviz_png::Atlas& A, int lvl, float u, float v, float out[4]) {
    const int w = std::max(1, A.w >> lvl), h = std::max(1, A.h >> lvl);
    const uint8_t* p = &A.px[A.off[lvl]];
    const float x = u * w - 0.5f, y = v * h - 0.5f;
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    const float fx = x - x0, fy = y - y0;
    for (int c = 0; c < 4; ++c) out[c] = 0;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            const int xx = std::clamp(x0 + i, 0, w - 1), yy = std::clamp(y0 + j, 0, h - 1);
            const float wt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            for (int c = 0; c < 4; ++c) out[c] += wt * p[((size_t)yy * w + xx) * 4 + c] / 255.0f;
        }
}
namespace osd {
void DrawRect(float x, float y, float w, float h, uint32_t abgr) {
    const float c[3] = {(abgr & 255) / 255.0f, ((abgr >> 8) & 255) / 255.0f, ((abgr >> 16) & 255) / 255.0f};
    const float a = (abgr >> 24) / 255.0f;
    for (int yy = (int)std::floor(y); yy < (int)std::ceil(y + h); ++yy)
        for (int xx = (int)std::floor(x); xx < (int)std::ceil(x + w); ++xx) {
            const float cx = xx + 0.5f, cy = yy + 0.5f;
            if (cx >= x && cy >= y && cx < x + w && cy < y + h) Blend(xx, yy, c, a);
        }
}
float DrawText(float x, float, const char*, uint32_t, float) { return x; }
void DrawSprite(float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t abgr) {
    if (!g_atlas) return;
    const padviz_png::Atlas& A = *g_atlas;
    const float texW = std::fabs(u1 - u0) * A.w, texH = std::fabs(v1 - v0) * A.h;
    const float ratio = std::max(texW / std::max(w, 0.01f), texH / std::max(h, 0.01f));
    const int lvl = std::clamp((int)std::floor(std::log2(std::max(ratio, 1.0f)) + 0.5f), 0, A.levels - 1);
    const float ca = (abgr >> 24) / 255.0f;
    for (int yy = (int)std::floor(y); yy < (int)std::ceil(y + h); ++yy)
        for (int xx = (int)std::floor(x); xx < (int)std::ceil(x + w); ++xx) {
            const float cx = xx + 0.5f, cy = yy + 0.5f;
            if (cx < x || cy < y || cx >= x + w || cy >= y + h) continue;
            float t[4];
            Sample(A, lvl, u0 + (u1 - u0) * (cx - x) / w, v0 + (v1 - v0) * (cy - y) / h, t);
            if (t[3] <= 0.002f) continue;
            const float c[3] = {t[0] / t[3], t[1] / t[3], t[2] / t[3]};
            Blend(xx, yy, c, t[3] * ca);
        }
}
}  // namespace osd
#include "inputhist_draw.h"

static bool WriteTga(const char* path) {
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    uint8_t hd[18] = {0, 0, 2};
    hd[12] = (uint8_t)(g_img.w & 255); hd[13] = (uint8_t)(g_img.w >> 8);
    hd[14] = (uint8_t)(g_img.h & 255); hd[15] = (uint8_t)(g_img.h >> 8);
    hd[16] = 32; hd[17] = 0x28;
    fwrite(hd, 1, 18, f);
    for (size_t i = 0; i < (size_t)g_img.w * g_img.h; ++i) {
        const float* p = &g_img.px[i * 4];
        const uint8_t b[4] = {(uint8_t)(std::clamp(p[2], 0.f, 1.f) * 255 + .5f), (uint8_t)(std::clamp(p[1], 0.f, 1.f) * 255 + .5f),
                              (uint8_t)(std::clamp(p[0], 0.f, 1.f) * 255 + .5f), 255};
        fwrite(b, 1, 4, f);
    }
    fclose(f);
    return true;
}

int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: inputhist_preview out.tga [screenH]\n"); return 2; }
    const unsigned H = argc > 2 ? (unsigned)atoi(argv[2]) : 2160;
    padviz_png::Atlas atl[2];
    if (!padviz_png::DecodeAtlas(padviz::kAtlasPng_xbox, sizeof(padviz::kAtlasPng_xbox), atl[0]) ||
        !padviz_png::DecodeAtlas(padviz::kAtlasPng_dualsense, sizeof(padviz::kAtlasPng_dualsense), atl[1])) { printf("atlas decode failed\n"); return 1; }
    // rows (oldest first; the panel shows newest on top): L3 alone, R3 alone, L3 + A, R3 + RB, both sticks, then the existing icons
    using namespace inputhist;
    struct S { uint32_t b; int lx, ly, lt, rt; } seq[] = {
        {0x1000, 0, 0, 0, 0}, {0x2000 | 0x4000, 0, 0, 0, 0}, {0x8000 | 0x0100, 0, 0, 0, 0}, {0x0200, 0, 0, 255, 255}, {0, 30000, 0, 0, 0},
        {0x0040, 0, 0, 0, 0}, {0x0080, 0, 0, 0, 0}, {0x0040 | 0x1000, 0, 0, 0, 0}, {0x0080 | 0x0200, 0, 0, 0, 0},
        {0x0040 | 0x0080, 0, 0, 0, 0}, {0x0080, 0, 30000, 0, 0}, {0x0040, -20000, -20000, 0, 0}, {0, 0, 0, 0, 0}};
    g_rows = 13;
    uint64_t t = 1000;
    for (const S& s : seq) { Push(s.b, s.lx, s.ly, s.lt, s.rt, t); t += 117; }
    const float ph = inputhist_draw::PanelHeight(H);
    const int gap = (int)(H / 1080.0f * 24);
    g_img.w = (int)(H / 1080.0f * 360) * 2 + 3 * gap;
    g_img.h = (int)ph + 2 * gap;
    g_img.px.assign((size_t)g_img.w * g_img.h * 4, 0);
    for (size_t i = 0; i < (size_t)g_img.w * g_img.h; ++i) { g_img.px[i * 4] = 0.11f; g_img.px[i * 4 + 1] = 0.12f; g_img.px[i * 4 + 2] = 0.15f; g_img.px[i * 4 + 3] = 1; }
    float x = (float)gap;
    for (int style = 0; style < 2; ++style) {
        g_atlas = &atl[style];
        inputhist_draw::Draw(H * 16 / 9, H, x, (float)gap, false, t, style);
        x = (float)(g_img.w / 2 + gap / 2);
    }
    if (!WriteTga(argv[1])) return 1;
    printf("preview %s %dx%d\n", argv[1], g_img.w, g_img.h);
    return 0;
}
