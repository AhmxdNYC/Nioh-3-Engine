#include "../common/engine_paths.h"  // our own files: engine root / Mods folder in either layout
#include "../common/gdi_dib.h"
// Style meter fight result card: drawn by the style meter's draw thread in its own click-through layered window, centred near the top of the
// game window when a boss fight ends (style_result.h). Also used by tests/style_result_demo.c to render the card offline.
// Needs before it: style_meter_draw.h (atlas, SmMaskOver, SmLetterCtx, SmRankUpDraw), style_result.h.
#ifndef STYLE_RESULT_DRAW_H
#define STYLE_RESULT_DRAW_H

#define SR_CARD_W 640           // 1080p design size (scaled by the client height and StyleMeterScale)
#define SR_STAT_ROWS 13  // human 2026-12-04 +1: Last-Second Dodges and Perfect Evades rows (Realms Purified moved to the left column); human 2026-11-29 +1 for Gap Closers; stats rows (2 columns): human 2026-11-26 +1 row for Displacements, +1 for Flux 1 / Flux 2; 2026-11-28 +1 for Block counters
#define SR_AP_H 92               // human 2026-12-07: "Arts Proficiency" section under the stats (header + Longest Chain / Total Time rows)
#define SR_CARD_H (692 + (SR_STAT_ROWS - 8) * 28 + SR_AP_H)  // human 2026-11-25: +28 for the APM / Inputs row
#include "../shared/result_card.h"  // 2.0.16-test11: the timing and dismiss rule, shared with Boss Rush's end card
#define SR_FADE_IN_MS N3CARD_FADE_IN_MS
#define SR_FADE_OUT_MS N3CARD_FADE_OUT_MS
#define SR_ARM_MS N3CARD_ARM_MS  // a confirm press counts only after the card has been up this long (button mashing at the kill)
#define SR_GOLD 0xC9B37Eu
#define SR_LABEL 0xB9BEC6u
#define SR_VALUE 0xF2E6C8u
#define SR_SOP_RGB 0xC8A27Cu   // human 2026-12-18: Stone of Penance label (muted amber)
#define SR_NIOH_LINE 0xF0CF6Au  // human 2026-11-28: the Nioh rank's line under the score: gold (a positive colour), not red
// Time-at-rank bar colours, D .. SSS: dull to hot, all distinct (the meter's own bar colours repeat at the top ranks).
static const uint32_t sr_rank_rgb_classic[SM_RANKS] = {0x7E7A73u, 0xB0703Cu, 0x9CA5B0u, 0xE0AE2Eu, 0xB8D4F0u, 0xE6C8EAu, 0xE8559Cu};  // the meter's rank colours, a little darker for the bar
static const uint32_t sr_rank_rgb_nioh[SM_RANKS] = {0x6A6660u, 0xC8C6C0u, 0xD8B840u, 0x4890E0u, 0x9C64E6u, 0x4CBC58u, 0xE85430u};      // human 2026-12-04: same for the Nioh gear colours
#define sr_rank_rgb (g_sm_rank_classic_on ? sr_rank_rgb_classic : sr_rank_rgb_nioh)

typedef struct { int w, h; float k; } SrGeo;
static SrGeo SrGeom(int clientH, int scalePct) {
    SrGeo g; g.k = (float)clientH / 1080.f * (float)scalePct / 100.f;
    if (g.k < 0.3f) g.k = 0.3f;
    g.w = (int)(SR_CARD_W * g.k + 0.5f); g.h = (int)(SR_CARD_H * g.k + 0.5f); return g;
}
// premultiplied 'over' of a solid colour on a rect
static void SrFill(uint32_t* px, int W, int H, int x0, int y0, int rw, int rh, uint32_t rgb, unsigned a) {
    for (int y = y0 < 0 ? 0 : y0; y < y0 + rh && y < H; ++y) for (int x = x0 < 0 ? 0 : x0; x < x0 + rw && x < W; ++x)
        SmPxOver(&px[y * W + x], (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, a);
}
// One line of text (GDI coverage mask -> premultiplied over, with a soft shadow). align 0 left of x, 1 centred on x, 2 right of x.
static void SrText(HDC ref, uint32_t* px, int W, int H, const char* s, int x, int y, int fpx, int weight, int italic, int align, uint32_t col) {
    if (!s || !s[0] || fpx < 6) return;
    const int TH = (int)(fpx * 1.35f) + 2, TW = W;
    uint32_t* tpx = 0; HDC tdc = CreateCompatibleDC(ref);
    HBITMAP tb = tdc ? N3Dib32(tdc, TW, TH, (void**)&tpx) : 0;
    HFONT fn = CreateFontW(-fpx, 0, 0, 0, weight, italic, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Georgia");
    if (tb && tpx && fn) {
        HGDIOBJ ob = SelectObject(tdc, tb), of = SelectObject(tdc, fn);
        SetBkMode(tdc, TRANSPARENT); SetTextColor(tdc, RGB(255, 255, 255));
        SIZE sz = {0, 0}; GetTextExtentPoint32A(tdc, s, (int)strlen(s), &sz);
        const int ox = align == 1 ? x - (int)sz.cx / 2 : align == 2 ? x - (int)sz.cx : x;
        memset(tpx, 0, (size_t)TW * TH * 4);
        RECT r = {0, 0, TW, TH}; DrawTextA(tdc, s, -1, &r, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX); GdiFlush();
        const int sh = fpx / 14 + 1;
        SmMaskOver(px, W, H, tpx, TW, TH, ox + sh, y + sh, 0x000000, 0.8f);
        SmMaskOver(px, W, H, tpx, TW, TH, ox, y, col, 1.f);
        SelectObject(tdc, of); SelectObject(tdc, ob);
    }
    if (fn) DeleteObject(fn);
    if (tb) DeleteObject(tb);
    if (tdc) DeleteDC(tdc);
}
// human 2026-11-26: the font size (<= fpx) at which s fits in maxW px (a long boss pair name on the title).
static int SrFitPx(HDC ref, const char* s, int fpx, int weight, int maxW) {
    HDC dc = CreateCompatibleDC(ref); if (!dc) return fpx;
    for (; fpx > 8; --fpx) {
        HFONT fn = CreateFontW(-fpx, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Georgia"); if (!fn) break;
        HGDIOBJ of = SelectObject(dc, fn); SIZE sz = {0, 0}; GetTextExtentPoint32A(dc, s, (int)strlen(s), &sz); SelectObject(dc, of); DeleteObject(fn);
        if (sz.cx <= maxW) break;
    }
    DeleteDC(dc); return fpx;
}
static void SrClock(char* o, int n, double ms) { const int s = (int)(ms / 1000.0 + 0.5); snprintf(o, n, "%d:%02d", s / 60, s % 60); }
// human 2026-11-28: the hidden Nioh rank's letter, after the game's title look (not its art): "NIOH" in heavy brushed-silver capitals with a
// dark rim over a red glow, 仁王 in white under it (Yu Gothic, then MS Gothic; no Japanese font = the English word alone). Drawn once into
// the card's base (the card's own fade-in shows it).
// Renders s white-on-black into a W x TH mask; returns its text width (0 = no listed font has every glyph).
static int SrWideMask(HDC ref, uint32_t* tpx, HDC tdc, int TW, int TH, const wchar_t* s, const wchar_t* const* fonts, int nFonts, int charset, int weight, int spacing, int fpx) {
    const int len = (int)wcslen(s); int w = 0; (void)ref;
    for (int fi = 0; !w && fi < nFonts; ++fi) {
        HFONT fn = CreateFontW(-fpx, 0, 0, 0, weight, 0, 0, 0, charset, 0, 0, ANTIALIASED_QUALITY, 0, fonts[fi]);
        if (!fn) continue;
        HGDIOBJ of = SelectObject(tdc, fn); WORD gi[16]; int have = len <= 16 && GetGlyphIndicesW(tdc, s, len, gi, GGI_MARK_NONEXISTING_GLYPHS) == (DWORD)len;
        for (int i = 0; have && i < len; ++i) if (gi[i] == 0xFFFF) have = 0;
        if (have) {
            SetBkMode(tdc, TRANSPARENT); SetTextColor(tdc, RGB(255, 255, 255)); SetTextCharacterExtra(tdc, spacing);
            SIZE sz = {0, 0}; GetTextExtentPoint32W(tdc, s, len, &sz);
            memset(tpx, 0, (size_t)TW * TH * 4);
            RECT rc = {0, 0, TW, TH}; DrawTextW(tdc, s, len, &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX); GdiFlush();
            w = (int)sz.cx - spacing; if (w < 1) w = 1;
        }
        SelectObject(tdc, of); DeleteObject(fn);
    }
    return w;
}
// brushed metal: light top, dark band under the middle, lighter again, dark foot; fine horizontal streaks
static void SrMaskSilver(uint32_t* px, int W, int H, const uint32_t* tpx, int TW, int TH, int ox, int oy, int y0, int y1) {
    for (int y = 0; y < TH; ++y) {
        const int yy = oy + y; if (yy < 0 || yy >= H) continue;
        float t = y1 > y0 ? (float)(y - y0) / (float)(y1 - y0) : 0.5f; if (t < 0.f) t = 0.f; if (t > 1.f) t = 1.f;
        float v = t < 0.45f ? 236.f - 50.f * (t / 0.45f) : t < 0.6f ? 186.f + 40.f * ((t - 0.45f) / 0.15f) : 226.f - 96.f * ((t - 0.6f) / 0.4f);
        for (int x = 0; x < TW; ++x) {
            const unsigned cov = tpx[y * TW + x] & 0xFF; if (!cov) continue;
            const int xx = ox + x; if (xx < 0 || xx >= W) continue;
            unsigned hsh = (unsigned)(y * 2654435761u) ^ (unsigned)((x / 23) * 40503u); hsh ^= hsh >> 13; hsh *= 0x5bd1e995u; hsh ^= hsh >> 15;
            float c = v + (float)((int)(hsh & 31) - 16) * 0.9f; if (c < 0.f) c = 0.f; if (c > 255.f) c = 255.f;
            const unsigned cr = (unsigned)c, cg = (unsigned)(c * 0.99f), cb = (unsigned)(c * 1.02f > 255.f ? 255.f : c * 1.02f);
            SmPxOver(&px[yy * W + xx], cr, cg, cb, cov);  // style_meter_draw.h
        }
    }
}
// human 2026-11-28: the Nioh rank picture. 1.8.59: the logo cut-out (style/nioh_rank.png, NIOH + kanji, transparent) is built in;
// <game>\Nioh3Training_niohrank.png, when present, replaces it. A black background is keyed out (alpha = brightest channel), a
// transparent PNG is used as it is; dark borders are cropped. Loaded once. Both missing / undecodable: the drawn letters.
__asm__(".section .rdata,\"dr\"\n\t.p2align 4\n\t.globl g_sr_nioh_png\ng_sr_nioh_png:\n\t.incbin \"style/nioh_rank.png\"\n\t.globl g_sr_nioh_png_end\ng_sr_nioh_png_end:\n\t.byte 0\n\t.text\n");
extern const unsigned char g_sr_nioh_png[], g_sr_nioh_png_end[];
static char g_sr_logo_file[MAX_PATH];     // empty = the game folder's Nioh3Training_niohrank.png (the demo sets its own)
static uint32_t* g_sr_logo; static int g_sr_logo_w, g_sr_logo_h, g_sr_logo_tried;
static void SrLogoLoad(void) {
    if (g_sr_logo_tried) return; g_sr_logo_tried = 1;
    char path[MAX_PATH];
    if (g_sr_logo_file[0]) snprintf(path, sizeof path, "%s", g_sr_logo_file);
    else { N3P_EngineExeA(path, sizeof path); char* sl = strrchr(path, '\\'); if (sl) sl[1] = 0; strncat(path, "Nioh3Training_niohrank.png", sizeof path - strlen(path) - 1); }
    const int own = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;  // else the built-in logo
    if (!own) snprintf(path, sizeof path, "(built-in logo)");
    wchar_t wp[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, path, -1, wp, MAX_PATH);
    typedef HRESULT (WINAPI *CoInitFn)(LPVOID, DWORD);
    typedef HRESULT (WINAPI *CoCreateFn)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
    HMODULE ole = LoadLibraryW(L"ole32.dll");
    CoInitFn coInit = ole ? (CoInitFn)(void*)GetProcAddress(ole, "CoInitializeEx") : 0;
    CoCreateFn coCreate = ole ? (CoCreateFn)(void*)GetProcAddress(ole, "CoCreateInstance") : 0;
    if (!coInit || !coCreate) return;
    coInit(0, COINIT_MULTITHREADED);
    IWICImagingFactory* f = 0; IWICStream* st = 0; IWICBitmapDecoder* dec = 0; IWICBitmapFrameDecode* fr = 0; IWICFormatConverter* cv = 0; UINT w = 0, h = 0;
    HRESULT hr = coCreate(&SM_CLSID_WICImagingFactory, 0, CLSCTX_INPROC_SERVER, &SM_IID_IWICImagingFactory, (LPVOID*)&f);
    if (SUCCEEDED(hr) && own) hr = IWICImagingFactory_CreateDecoderFromFilename(f, wp, 0, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec);
    else if (SUCCEEDED(hr)) {
        hr = IWICImagingFactory_CreateStream(f, &st);
        if (SUCCEEDED(hr)) hr = IWICStream_InitializeFromMemory(st, (BYTE*)g_sr_nioh_png, (DWORD)(g_sr_nioh_png_end - g_sr_nioh_png));
        if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateDecoderFromStream(f, (IStream*)st, 0, WICDecodeMetadataCacheOnDemand, &dec);
    }
    if (SUCCEEDED(hr)) hr = IWICBitmapDecoder_GetFrame(dec, 0, &fr);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateFormatConverter(f, &cv);
    if (SUCCEEDED(hr)) hr = IWICFormatConverter_Initialize(cv, (IWICBitmapSource*)fr, &SM_GUID_PBGRA, WICBitmapDitherTypeNone, 0, 0.0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr)) hr = IWICFormatConverter_GetSize(cv, &w, &h);
    uint32_t* buf = 0;
    if (SUCCEEDED(hr) && w > 0 && h > 0 && w <= 4096 && h <= 4096 && (buf = (uint32_t*)malloc((size_t)w * h * 4)) != 0) {
        hr = IWICFormatConverter_CopyPixels(cv, 0, w * 4, w * 4 * h, (BYTE*)buf);
        if (FAILED(hr)) { free(buf); buf = 0; }
    }
    if (cv) IWICFormatConverter_Release(cv);
    if (fr) IWICBitmapFrameDecode_Release(fr);
    if (dec) IWICBitmapDecoder_Release(dec);
    if (st) IWICStream_Release(st);
    if (f) IWICImagingFactory_Release(f);
    if (!buf) { Log("STYLE RESULT: Nioh rank picture %s not decoded (hr %08lX): drawn letters instead", path, (unsigned long)hr); return; }
    int opaque = 1; for (size_t i = 0; i < (size_t)w * h && opaque; ++i) if ((buf[i] >> 24) < 250) opaque = 0;
    int x0 = (int)w, y0 = (int)h, x1 = -1, y1 = -1;
    for (int y = 0; y < (int)h; ++y) for (int x = 0; x < (int)w; ++x) {
        uint32_t* q = &buf[(size_t)y * w + x];
        if (opaque) { unsigned r = (*q >> 16) & 0xFF, g = (*q >> 8) & 0xFF, b = *q & 0xFF, m = r > g ? r : g; if (b > m) m = b;
                      m = m <= 12 ? 0 : (m - 12) * 255 / 243; *q = m << 24 | (r < m ? r : m) << 16 | (g < m ? g : m) << 8 | (b < m ? b : m); }
        if ((*q >> 24) > 24) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    }
    if (x1 < x0) { free(buf); return; }
    const int cw = x1 - x0 + 1, ch = y1 - y0 + 1; uint32_t* c = (uint32_t*)malloc((size_t)cw * ch * 4);
    if (c) for (int y = 0; y < ch; ++y) memcpy(c + (size_t)y * cw, buf + (size_t)(y + y0) * w + x0, (size_t)cw * 4);
    free(buf); if (!c) return;
    g_sr_logo = c; g_sr_logo_w = cw; g_sr_logo_h = ch;
    Log("STYLE RESULT: Nioh rank picture %s (%ux%u, %s, cropped to %dx%d)", path, w, h, opaque ? "black keyed out" : "own alpha", cw, ch);
}
// the picture scaled (box filter) to fit bw x bh, centred on cx, top at y; premultiplied over
static int SrLogoDraw(uint32_t* px, int W, int H, int cx, int y, int bw, int bh) {
    SrLogoLoad(); if (!g_sr_logo) return 0;
    float sc = (float)bw / g_sr_logo_w; if ((float)bh / g_sr_logo_h < sc) sc = (float)bh / g_sr_logo_h;
    const int ow = (int)(g_sr_logo_w * sc), oh = (int)(g_sr_logo_h * sc), ox = cx - ow / 2; if (ow < 1 || oh < 1) return 0;
    for (int j = 0; j < oh; ++j) {
        const int yy = y + j; if (yy < 0 || yy >= H) continue;
        const int sy0 = (int)(j / sc), sy1 = (int)((j + 1) / sc) > sy0 ? (int)((j + 1) / sc) : sy0 + 1;
        for (int i = 0; i < ow; ++i) {
            const int xx = ox + i; if (xx < 0 || xx >= W) continue;
            const int sx0 = (int)(i / sc), sx1 = (int)((i + 1) / sc) > sx0 ? (int)((i + 1) / sc) : sx0 + 1;
            unsigned a = 0, r = 0, g = 0, b = 0, n = 0;
            for (int sy = sy0; sy < sy1 && sy < g_sr_logo_h; ++sy) for (int sx = sx0; sx < sx1 && sx < g_sr_logo_w; ++sx) {
                const uint32_t q = g_sr_logo[(size_t)sy * g_sr_logo_w + sx]; a += q >> 24; r += (q >> 16) & 0xFF; g += (q >> 8) & 0xFF; b += q & 0xFF; ++n; }
            if (!n) continue; a /= n; r /= n; g /= n; b /= n; if (!a) continue;
            uint32_t* d = &px[yy * W + xx]; const uint32_t dv = *d; const unsigned inv = 255 - a;
            const unsigned rr = r + ((dv >> 16) & 0xFF) * inv / 255, gg = g + ((dv >> 8) & 0xFF) * inv / 255, bb = b + (dv & 0xFF) * inv / 255, al = a + (dv >> 24) * inv / 255;
            *d = (al > 255 ? 255u : al) << 24 | (rr > 255 ? 255u : rr) << 16 | (gg > 255 ? 255u : gg) << 8 | (bb > 255 ? 255u : bb);
        }
    }
    return 1;
}
static void SrNiohDraw(HDC ref, uint32_t* px, int W, int H, int cx, int top, float k) {
    if (SrLogoDraw(px, W, H, cx, top - (int)(8 * k), (int)(400 * k), (int)(196 * k))) return;  // the logo (built in, or the player's own picture)
    static const wchar_t* const kLatin[] = {L"Arial Black", L"Impact", L"Georgia"};
    static const wchar_t* const kJp[] = {L"Yu Gothic UI", L"Yu Gothic", L"MS Gothic"};
    static const wchar_t kNi[] = {0x4EC1, 0x738B, 0};  // 仁王
    const int fpx = (int)(92 * k), TH = (int)(fpx * 1.45f) + 2, TW = W;
    uint32_t* tpx = 0; HDC tdc = CreateCompatibleDC(ref);
    HBITMAP tb = tdc ? N3Dib32(tdc, TW, TH, (void**)&tpx) : 0;
    HGDIOBJ ob = tb ? SelectObject(tdc, tb) : 0;
    if (tb && tpx) {
        int w = SrWideMask(ref, tpx, tdc, TW, TH, L"NIOH", kLatin, 3, DEFAULT_CHARSET, FW_HEAVY, (int)(3 * k), fpx);
        if (w) {
            const int ox = cx - w / 2, o = fpx / 32 + 1;
            for (int r = 6; r >= 1; --r) for (int d = 0; d < 16; ++d) {  // red glow behind, hotter near the letters
                const float an = d * 0.3926991f, rr = r * 6.f * k;
                SmMaskOver(px, W, H, tpx, TW, TH, ox + (int)(rr * cosf(an)), top + (int)(rr * sinf(an)) - (int)(r * 2 * k), r <= 2 ? 0xF04A1Eu : r <= 4 ? 0xC0241Au : 0x7A100Cu, 0.075f);
            }
            for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) if (dx || dy) SmMaskOver(px, W, H, tpx, TW, TH, ox + dx * o, top + dy * o, 0x0A0806u, 0.8f);
            SrMaskSilver(px, W, H, tpx, TW, TH, ox, top, (int)(fpx * 0.28f), (int)(fpx * 1.05f));
        }
        const int kf = (int)(50 * k), ktop = top + (int)(100 * k);
        w = SrWideMask(ref, tpx, tdc, TW, TH, kNi, kJp, 3, SHIFTJIS_CHARSET, FW_HEAVY, (int)(12 * k), kf);
        if (w) {
            const int ox = cx - w / 2, o = kf / 22 + 1;
            for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) if (dx || dy) SmMaskOver(px, W, H, tpx, TW, TH, ox + dx * o, ktop + dy * o, 0x0A0806u, 0.8f);
            SmMaskOver(px, W, H, tpx, TW, TH, ox, ktop, 0xF6F3EEu, 1.f);
        }
    }
    if (ob) SelectObject(tdc, ob);
    if (tb) DeleteObject(tb);
    if (tdc) DeleteDC(tdc);
}
#define SRX(v) ((int)((v) * k + 0.5f))
static inline __attribute__((always_inline)) void SrComposeHead(HDC ref, uint32_t* px, const int W, const int H, const float k, const SrResult* r) {
    {   // human 2026-11-26: '<Boss name>: Results' (name unknown: the old title)
        char tt[128]; if (r->name[0]) snprintf(tt, sizeof tt, "%s: Results", r->name); else snprintf(tt, sizeof tt, "%s", r->bosses > 1 ? "BOSS FIGHT  STYLE RANK" : "BOSS STYLE RANK");
        const int fp = SrFitPx(ref, tt, SRX(23), FW_BOLD, W - SRX(48));
        SrText(ref, px, W, H, tt, W / 2, SRX(17) + (SRX(23) - fp) / 2, fp, FW_BOLD, 0, 1, SR_GOLD);
    }
    SrFill(px, W, H, SRX(40), SRX(58), W - SRX(80), 1, 0xA89A6Cu, 140);
    // human 2026-12-19: the Stone of Penance in use, as big as Final Points and mirroring it on the left (caption 16 px, value 34 px bold,
    // same rows). A value too wide for the left gap (border .. grade letter) goes on two lines: the kind (shrunk only as far as it must) over '+N'.
    // A label only, never scored. On the Nioh rank card the logo then draws smaller, between the two blocks.
    int sopOn = 0;
    {   char sl[40];
        if (SrSopLabel(r, sl, sizeof sl)) {
            sopOn = 1;
            const int cx = SRX(102), maxW = 2 * (SRX(102) - SRX(14));
            SrText(ref, px, W, H, "Stone of Penance", cx, SRX(112), SRX(16), FW_NORMAL, 0, 1, SR_LABEL);
            if (SrFitPx(ref, sl, SRX(34), FW_BOLD, maxW) >= SRX(34)) SrText(ref, px, W, H, sl, cx, SRX(134), SRX(34), FW_BOLD, 0, 1, SR_SOP_RGB);
            else {
                char kind[24]; const char* sp = strrchr(sl, ' '); const int n = sp ? (int)(sp - sl) : (int)strlen(sl);
                snprintf(kind, sizeof kind, "%.*s", n < (int)sizeof kind - 1 ? n : (int)sizeof kind - 1, sl);
                const int kp = SrFitPx(ref, kind, SRX(34), FW_BOLD, maxW);
                SrText(ref, px, W, H, kind, cx, SRX(134) + (SRX(34) - kp) / 2, kp, FW_BOLD, 0, 1, SR_SOP_RGB);
                if (sp) SrText(ref, px, W, H, sp + 1, cx, SRX(174), SRX(34), FW_BOLD, 0, 1, SR_SOP_RGB);
            }
        }
    }
    {   // human 2026-11-28: final points (earned - lost, as page 2) beside the letter
        char fp[32]; snprintf(fp, sizeof fp, "%.0f", SrFinalPts(r) > 0.f ? SrFinalPts(r) : 0.f);
        SrText(ref, px, W, H, "Final Points", W - SRX(102), SRX(112), SRX(16), FW_NORMAL, 0, 1, SR_LABEL);
        SrText(ref, px, W, H, fp, W - SRX(102), SRX(134), SRX(34), FW_BOLD, 0, 1, SR_VALUE);
    }
    if (SrNioh(r)) {  // human 2026-11-28: hidden Nioh rank
        if (sopOn) SrNiohDraw(ref, px, W, H, W / 2 + SRX(22), SRX(90), k * 0.8f);  // human 2026-12-19: smaller, between the Stone and Final Points blocks
        else SrNiohDraw(ref, px, W, H, W / 2 - SRX(20), SRX(70), k);
    }
}
static inline __attribute__((always_inline)) void SrComposeStats(HDC ref, uint32_t* px, const int W, const int H, const float k, const SrResult* r) {
    enum { SR_NSTAT = 2 * SR_STAT_ROWS };
    // column-major: left column 0..SR_STAT_ROWS-1, right column after it
    // human 2026-12-04: Burst Counters on their own row under Counters; Flux 1 / Flux 2 together under Ki Pulses
    // human 2026-12-04: I-Frame Dodges / Last-Second Dodges / Perfect Evades rows (were one Dodges row); Realms Purified to the left column
    enum { S_MOVES, S_MA, S_NIN, S_SOUL, S_GS, S_SWAP, S_STYLE, S_HITS, S_CTR, S_BURST, S_BCTR, S_GAP, S_PURIFY,
           S_DODGE = SR_STAT_ROWS, S_LASTSEC, S_EVADE, S_DEFL, S_DISP, S_KI, S_FLUX1, S_FLUX2, S_TAKEN, S_COMBO, S_TMTM, S_APM, S_INPUTS };
    char v[SR_NSTAT][40]; const char* lab[SR_NSTAT];
    for (int i = 0; i < SR_NSTAT; ++i) { v[i][0] = 0; lab[i] = ""; }
    lab[S_MOVES] = "Different Moves"; lab[S_MA] = "Martial Arts"; lab[S_NIN] = "Ninjutsu"; lab[S_SOUL] = "Soul Cores"; lab[S_GS] = "Guardian Spirit";
    lab[S_SWAP] = "Weapon Switches"; lab[S_STYLE] = "Style Switches"; lab[S_HITS] = "Hits Landed"; lab[S_CTR] = "Counters"; lab[S_BURST] = "Burst Counters"; lab[S_BCTR] = "Block Counters";
    lab[S_FLUX1] = "Flux 1"; lab[S_DODGE] = "I-Frame Dodges"; lab[S_LASTSEC] = "Last-Second Dodges"; lab[S_EVADE] = "Perfect Evades"; lab[S_DEFL] = "Deflects"; lab[S_DISP] = "Displacements"; lab[S_KI] = "Ki Pulses";
    lab[S_TAKEN] = "Hits Taken"; lab[S_COMBO] = "Best Combo"; lab[S_TMTM] = "Crouch Cancels"; lab[S_APM] = "APM"; lab[S_INPUTS] = "Inputs"; lab[S_FLUX2] = "Flux 2"; lab[S_PURIFY] = "Realms Purified"; lab[S_GAP] = "Gap Closers";
    snprintf(v[S_MOVES], 40, "%d", r->moves);
    if (r->n.maHits) snprintf(v[S_MA], 40, "%u (%d different)", r->n.maHits, r->maMoves); else snprintf(v[S_MA], 40, "0");
    snprintf(v[S_NIN], 40, "%u", r->n.nins); snprintf(v[S_SOUL], 40, "%u", r->n.souls); snprintf(v[S_GS], 40, "%u", r->n.gsHits); snprintf(v[S_SWAP], 40, "%u", r->n.swapHits);
    snprintf(v[S_STYLE], 40, "%u", r->n.styles);
    snprintf(v[S_HITS], 40, "%u", r->n.hits); snprintf(v[S_CTR], 40, "%u", r->n.counters + r->n.counterAvoids); snprintf(v[S_BURST], 40, "%u", r->n.bursts);  // human 2026-12-04: own row
    snprintf(v[S_BCTR], 40, "%u", r->n.blockCounters);  // human 2026-11-28
    snprintf(v[S_GAP], 40, "%u", r->n.gapClosers);  // human 2026-11-29
    snprintf(v[S_PURIFY], 40, "%u", r->n.purifies);  // human 2026-11-28: Yokai Realm pools purified by a Ki pulse
    snprintf(v[S_FLUX1], 40, "%u", r->n.flux1); snprintf(v[S_FLUX2], 40, "%u", r->n.flux2);  // human 2026-11-26: Flux 1 / Flux 2
    snprintf(v[S_DODGE], 40, "%u", r->n.dodges); snprintf(v[S_LASTSEC], 40, "%u", r->n.lastSecDodges); snprintf(v[S_EVADE], 40, "%u", r->n.perfectEvades); snprintf(v[S_DEFL], 40, "%u", r->n.deflects);
    snprintf(v[S_DISP], 40, "%u", r->n.displaces);  // human 2026-11-26
    if (r->n.kiPerfects) snprintf(v[S_KI], 40, "%u (%u perfect)", r->n.kis, r->n.kiPerfects); else snprintf(v[S_KI], 40, "%u", r->n.kis);
    snprintf(v[S_TAKEN], 40, "%u", r->n.damaged); snprintf(v[S_COMBO], 40, "%u hits", r->comboBest);
    snprintf(v[S_TMTM], 40, "%u", r->n.crouchCancels);  // human 2026-11-26: TMTM / crouch cancels
    snprintf(v[S_APM], 40, "%.0f", r->apm); snprintf(v[S_INPUTS], 40, "%u", r->inputs);  // human 2026-11-25: button presses per minute of fight
    const int SR_HITS_TAKEN = S_TAKEN;
    for (int i = 0; i < SR_NSTAT; ++i) {
        if (!lab[i][0]) continue;
        const int col = i / SR_STAT_ROWS, row = i % SR_STAT_ROWS, y = SRX(422 + row * 28);
        const int lx = SRX(col ? 334 : 40), rx = SRX(col ? 600 : 306);
        SrText(ref, px, W, H, lab[i], lx, y, SRX(18), FW_NORMAL, 0, 0, SR_LABEL);
        SrText(ref, px, W, H, v[i], rx, y, SRX(18), FW_BOLD, 0, 2, i == SR_HITS_TAKEN && r->n.damaged == 0 ? 0x9FD49Au : i == SR_HITS_TAKEN ? 0xE08A7Au : SR_VALUE);
    }
}
// The static part of the card (panel, texts, bar): everything but the grade letter.
static void SrComposeBase(HDC ref, uint32_t* px, const SrGeo* g, const SrResult* r) {
    const int W = g->w, H = g->h; const float k = g->k;
    memset(px, 0, (size_t)W * H * 4);
    // panel: dark see-through body, darker top band, gold rim
    SrFill(px, W, H, 0, 0, W, H, 0x0E0C0Bu, 222);
    SrFill(px, W, H, 0, 0, W, SRX(58), 0x000000u, 70);
    SrFill(px, W, H, 0, 0, W, SRX(2) > 1 ? SRX(2) : 1, 0xA89A6Cu, 255); SrFill(px, W, H, 0, H - (SRX(2) > 1 ? SRX(2) : 1), W, SRX(2) > 1 ? SRX(2) : 1, 0xA89A6Cu, 255);
    SrFill(px, W, H, 0, 0, SRX(2) > 1 ? SRX(2) : 1, H, 0xA89A6Cu, 255); SrFill(px, W, H, W - (SRX(2) > 1 ? SRX(2) : 1), 0, SRX(2) > 1 ? SRX(2) : 1, H, 0xA89A6Cu, 255);
    SrFill(px, W, H, SRX(8), SRX(8), W - SRX(16), 1, 0xA89A6Cu, 90); SrFill(px, W, H, SRX(8), H - SRX(8), W - SRX(16), 1, 0xA89A6Cu, 90);
    SrComposeHead(ref, px, W, H, k, r);
    // score line under the letter
    char b[160], t[24]; SrClock(t, sizeof t, r->ms);
    snprintf(b, sizeof b, "Score %.2f / 7     Peak %s     Fight %s%s%s", r->score, sm_rank_name[r->peak], t, r->note[0] ? "     " : "",
             r->note[0] ? r->note : r->place == 1 ? "     New Best!" : r->place == 2 ? "     2nd Best" : r->place == 3 ? "     3rd Best" : "");  // human 2026-11-26: the grade score, not the average; its place in the boss's best scores
    SrText(ref, px, W, H, b, W / 2, SRX(266), SrFitPx(ref, b, SRX(21), FW_NORMAL, W - SRX(40)), FW_NORMAL, 0, 1, SR_VALUE);
    if (r->n.damaged == 0) snprintf(b, sizeof b, "No hits taken: no penalty");
    else snprintf(b, sizeof b, "Style %.2f  \x96 %.2f for %u hit%s taken", r->rawScore, r->penalty, r->n.damaged, r->n.damaged == 1 ? "" : "s");
    SrText(ref, px, W, H, b, W / 2, SRX(296), SRX(17), FW_BOLD, 0, 1, r->n.damaged == 0 ? 0x9FD49Au : 0xE08A7Au);
    const int hitCost = r->hold > 0 && r->grade < r->byHold;  // the hits took the grade below the rank that was held
    const int nioh = SrNioh(r);  // human 2026-11-28: the hidden rank says how it was earned
    const int capped = !nioh && r->hold > 0 && SrHitCapped(r);  // human 2026-11-29: hits taken capped the grade
    const int sCapped = !nioh && SrSTimeCapped(r);  // human 2026-12-01: under ResultSMinSec at S or higher: A at most
    char st[24]; { const int sec = (int)(SrSTimeMs(r) / 1000.0); snprintf(st, sizeof st, sec == 1 ? "%d second" : "%d seconds", sec); }
    if (nioh) snprintf(b, sizeof b, "Nioh rank: %d%%+ at SSS, %d+ points, %d+ moves, no hits or repeats", SR_NIOH_PCT, SR_NIOH_PTS, SR_NIOH_MOVES);
    else if (sCapped && capped) snprintf(b, sizeof b, "Hit %u times and only %s at S or higher: S and up need %d+ seconds and 1 hit at most", r->n.damaged, st, g_sr_s_min_sec);
    else if (sCapped) snprintf(b, sizeof b, "Only %s at S or higher: S and up need %d+ seconds", st, g_sr_s_min_sec);
    else if (capped && r->grade == 3) snprintf(b, sizeof b, "Hit %u times: S and up allow 1 hit at most", r->n.damaged);
    else if (capped) snprintf(b, sizeof b, "Hit once: SSS needs a no-hit fight");
    else if (hitCost)
        snprintf(b, sizeof b, "Held %s for %d%%+ of the fight, but hits taken cost %d grade%s", sm_rank_name[r->byHold], SrHoldNeed(r->byHold, r->hold, r->holdMid, r->holdTop), r->byHold - r->grade, r->byHold - r->grade == 1 ? "" : "s");
    else if (r->grade < SM_RANKS - 1 && r->hold > 0)
        snprintf(b, sizeof b, "Next: %d%% of the fight at %s or higher (now %.0f%%)", SrHoldNeed(r->grade + 1, r->hold, r->holdMid, r->holdTop), sm_rank_name[r->grade + 1], r->nextPct);
    else if (r->grade < SM_RANKS - 1) snprintf(b, sizeof b, "Next: average %d.00", r->grade + 1);
    else if (r->score >= 6.995f) snprintf(b, sizeof b, "Heavenly");
    else snprintf(b, sizeof b, "SSS for %.0f%% of the fight", r->nextPct);
    SrText(ref, px, W, H, b, W / 2, SRX(320), SRX(16), nioh ? FW_BOLD : FW_NORMAL, 1, 1, nioh ? SR_NIOH_LINE : hitCost || capped || sCapped ? 0xE6A050u : SR_LABEL);
    // time at each rank: one bar split by share, then a legend row
    const int bx = SRX(40), bw = W - 2 * bx, by = SRX(352), bh = SRX(16) > 4 ? SRX(16) : 4;
    SrFill(px, W, H, bx - 1, by - 1, bw + 2, bh + 2, 0x000000u, 200);
    { float acc = 0.f; int x0 = bx;
      for (int i = 0; i < SM_RANKS; ++i) { acc += r->pctAt[i]; const int x1 = bx + (int)(bw * (acc > 100.f ? 100.f : acc) / 100.f + 0.5f);
          if (x1 > x0) { SrFill(px, W, H, x0, by, x1 - x0, bh, sr_rank_rgb[i], 255); SrFill(px, W, H, x0, by, x1 - x0, bh / 3, 0xFFFFFFu, 40); }
          x0 = x1; } }
    for (int i = 0; i < SM_RANKS; ++i) {
        const int cx = bx + bw * (2 * i + 1) / (2 * SM_RANKS);
        snprintf(b, sizeof b, "%s %.0f%%", sm_rank_name[i], r->pctAt[i]);
        SrText(ref, px, W, H, b, cx, by + bh + SRX(6), SRX(15), r->pctAt[i] >= 0.5f ? FW_BOLD : FW_NORMAL, 0, 1, r->pctAt[i] >= 0.5f ? g_sm_rank_rgb[i] : 0x6A6E74u);
    }
    SrFill(px, W, H, SRX(40), SRX(408), W - SRX(80), 1, 0xA89A6Cu, 140);
    // stats: two columns, label left / value right
    SrComposeStats(ref, px, W, H, k, r);
    SrFill(px, W, H, W / 2, SRX(424), 1, SRX(SR_STAT_ROWS * 28 - 8), 0xA89A6Cu, 70);
    {   // human 2026-12-07: Arts Proficiency section (style meter AP tracking, common/ap_track_calc.h): longest AP chain / all AP time in the fight
        const int y = SRX(424 + SR_STAT_ROWS * 28 + 4);
        SrFill(px, W, H, SRX(40), y, W - SRX(80), 1, 0xA89A6Cu, 90);
        SrText(ref, px, W, H, "Arts Proficiency", W / 2, y + SRX(8), SRX(17), FW_BOLD, 0, 1, SR_GOLD);
        char a[40], t[40]; snprintf(a, sizeof a, "%.1f s", r->n.apLongestMs / 1000.0); snprintf(t, sizeof t, "%.1f s", r->n.apTotalMs / 1000.0);
        const uint32_t ca = r->n.apLongestMs ? SR_VALUE : 0x6A6E74u, ct = r->n.apTotalMs ? SR_VALUE : 0x6A6E74u;
        SrText(ref, px, W, H, "Longest Arts Proficiency Chain", SRX(40), y + SRX(34), SRX(18), FW_NORMAL, 0, 0, SR_LABEL);
        SrText(ref, px, W, H, a, SRX(600), y + SRX(34), SRX(18), FW_BOLD, 0, 2, ca);
        SrText(ref, px, W, H, "Total Arts Proficiency Time", SRX(40), y + SRX(62), SRX(18), FW_NORMAL, 0, 0, SR_LABEL);
        SrText(ref, px, W, H, t, SRX(600), y + SRX(62), SRX(18), FW_BOLD, 0, 2, ct);
    }
    SrFill(px, W, H, SRX(40), SRX(650 + (SR_STAT_ROWS - 8) * 28 + SR_AP_H), W - SRX(80), 1, 0xA89A6Cu, 90);
    SrText(ref, px, W, H, "D-pad / arrows: points breakdown     A / Enter: close", W / 2, SRX(658 + (SR_STAT_ROWS - 8) * 28 + SR_AP_H), SRX(15), FW_NORMAL, 1, 1, 0x8A8F96u);
#undef SRX
}
// human 2026-11-26: page 2 of the card (D-pad left / right): every point earned in the fight by source, biggest first, and what was lost.
static void SrComposeBreakdown(HDC ref, uint32_t* px, const SrGeo* g, const SrResult* r) {
    const int W = g->w, H = g->h; const float k = g->k;
#define SRX(v) ((int)((v) * k + 0.5f))
    memset(px, 0, (size_t)W * H * 4);
    SrFill(px, W, H, 0, 0, W, H, 0x0E0C0Bu, 222);
    SrFill(px, W, H, 0, 0, W, SRX(58), 0x000000u, 70);
    { const int t = SRX(2) > 1 ? SRX(2) : 1;
      SrFill(px, W, H, 0, 0, W, t, 0xA89A6Cu, 255); SrFill(px, W, H, 0, H - t, W, t, 0xA89A6Cu, 255);
      SrFill(px, W, H, 0, 0, t, H, 0xA89A6Cu, 255); SrFill(px, W, H, W - t, 0, t, H, 0xA89A6Cu, 255); }
    SrFill(px, W, H, SRX(8), SRX(8), W - SRX(16), 1, 0xA89A6Cu, 90); SrFill(px, W, H, SRX(8), H - SRX(8), W - SRX(16), 1, 0xA89A6Cu, 90);
    SrText(ref, px, W, H, "POINTS BREAKDOWN", W / 2, SRX(16), SRX(25), FW_BOLD, 0, 1, SR_GOLD);
    SrFill(px, W, H, SRX(40), SRX(58), W - SRX(80), 1, 0xA89A6Cu, 140);
    char b[96];
    // human 2026-12-07: page 2 fills the card down to the footer (the card height follows page 1): bigger header, rows spread over the space
    const int foot = 650 + (SR_STAT_ROWS - 8) * 28 + SR_AP_H;
    // human 2026-11-26: earned vs lost, and the final score (earned - lost)
    const float fin = r->earnedTotal - r->lostTotal;
    const char* hl[3] = {"Earned", "Lost", "Final Score"}; const float hv[3] = {r->earnedTotal, r->lostTotal, fin};
    const uint32_t hc[3] = {0x9FD49Au, 0xE08A7Au, SR_VALUE};
    for (int i = 0; i < 3; ++i) {
        const int cx = W * (2 * i + 1) / 6;
        SrText(ref, px, W, H, hl[i], cx, SRX(68), SRX(20), FW_NORMAL, 0, 1, SR_LABEL);
        snprintf(b, sizeof b, i == 1 ? "-%.0f" : "%.0f", hv[i]);
        SrText(ref, px, W, H, b, cx, SRX(94), SRX(i == 2 ? 50 : 40), FW_BOLD, 0, 1, hc[i]);
    }
    SrFill(px, W, H, SRX(40), SRX(162), W - SRX(80), 1, 0xA89A6Cu, 140);
    // every source (0 = greyed), biggest first: name, bar, points, share of the points earned
    int ord[SM_PC_N]; const int n = SM_PC_N;
    for (int i = 0; i < n; ++i) ord[i] = i;
    for (int i = 1; i < n; ++i) { const int v = ord[i]; int j = i; while (j > 0 && r->n.earned[ord[j - 1]] < r->n.earned[v]) { ord[j] = ord[j - 1]; --j; } ord[j] = v; }
    const float top = r->n.earned[ord[0]] > 0.f ? r->n.earned[ord[0]] : 1.f, tot = r->earnedTotal > 0.f ? r->earnedTotal : 1.f;
    const int ly = foot - 80; const float y0 = 174.f, rh = (ly - 8 - y0) / (float)n;  // human 2026-12-07: rows share the space down to the losses
    const int lx = SRX(40), bx = SRX(268), bwMax = SRX(170), vx = SRX(600);
    for (int i = 0; i < n; ++i) {
        const int c = ord[i], y = SRX(y0 + i * rh + (rh - 22.f) * 0.5f); const float v = r->n.earned[c] > 0.f ? r->n.earned[c] : 0.f; const int on = v >= 0.5f;
        SrText(ref, px, W, H, sm_pc_name[c], lx, y, SRX(18), FW_NORMAL, 0, 0, on ? SR_LABEL : 0x6A6E74u);
        const int bw = (int)(bwMax * v / top + 0.5f);
        SrFill(px, W, H, bx, y + SRX(5), bwMax, SRX(14), 0x000000u, 120);
        if (on && bw > 0) { SrFill(px, W, H, bx, y + SRX(5), bw, SRX(14), 0xC9A85Cu, 230); SrFill(px, W, H, bx, y + SRX(5), bw, SRX(4), 0xFFFFFFu, 40); }
        if (on) snprintf(b, sizeof b, "%.0f  (%.0f%%)", v, v * 100.f / tot); else snprintf(b, sizeof b, "0");
        SrText(ref, px, W, H, b, vx, y, SRX(18), FW_BOLD, 0, 2, on ? SR_VALUE : 0x6A6E74u);
    }
    // losses by cause
    SrFill(px, W, H, SRX(40), SRX(ly), W - SRX(80), 1, 0xA89A6Cu, 140);
    SrText(ref, px, W, H, "Points Lost To", W / 2, SRX(ly + 10), SRX(19), FW_NORMAL, 1, 1, SR_LABEL);
    for (int i = 0; i < SM_PL_N; ++i) {
        const float v = r->n.lost[i] > 0.f ? r->n.lost[i] : 0.f;
        snprintf(b, sizeof b, "%s  -%.0f", sm_pl_name[i], v);
        SrText(ref, px, W, H, b, W * (2 * i + 1) / (2 * SM_PL_N), SRX(ly + 38), SRX(19), FW_BOLD, 0, 1, v >= 0.5f ? 0xE08A7Au : 0x6A6E74u);
    }
    SrFill(px, W, H, SRX(40), SRX(foot), W - SRX(80), 1, 0xA89A6Cu, 90);
    SrText(ref, px, W, H, "D-pad / arrows: back to the rank     A / Enter: close", W / 2, SRX(658 + (SR_STAT_ROWS - 8) * 28 + SR_AP_H), SRX(15), FW_NORMAL, 1, 1, 0x8A8F96u);
#undef SRX
}
// One card frame: the grade letter on its own transparent layer (the meter's rank-up motions tint / clear rects around the letter and
// assume nothing is under it), then that layer over the base. ageMs = ms since the card appeared: the meter's motion for the grade plays once.
static void SrComposeFrame(HDC mem, uint32_t* px, const uint32_t* base, const SrGeo* g, const SrResult* r, double ageMs) {
    const int n = g->w * g->h;
    memset(px, 0, (size_t)n * 4);
    if (SrNioh(r)) {}  // human 2026-11-28: the Nioh rank's letter is in the base (SrComposeBase)
    else if (!g_sm_atlas_dc) SrText(mem, px, g->w, g->h, sm_rank_name[r->grade], g->w / 2, (int)(80 * g->k), (int)(160 * g->k), FW_HEAVY, 1, 1, 0xE64430u);
    else {
        int mlw, mlh, mww, mwh; SmAtlasMax(&mlw, &mlh, &mww, &mwh);
        const float unit = g->k, kl = 180.f * g->k / (float)mlh, mid = g->w / 2.f, rowBottom = 72.f * g->k + mlh * kl;
        const SmLetterCtx lc = {mem, px, g->w, g->h, mid, rowBottom, kl, unit};
        const float dt = (float)(ageMs - SR_FADE_IN_MS * 0.6);
        if (!(r->grade >= 1 && SmRankUpDraw(&lc, r->grade - 1, r->grade, dt))) {
            const int* L = sm_atlas_letter[r->grade];
            const float cx = mid + g_sm_letter_dx[r->grade] * kl, cy = rowBottom - L[3] * kl / 2.f;
            SmBlitA(mem, (int)(cx - L[2] * kl / 2.f + 0.5f), (int)(cy - L[3] * kl / 2.f + 0.5f), L, L[2], kl, 255);
        }
    }
    GdiFlush();
    for (int i = 0; i < n; ++i) {  // premultiplied: out = letter + base x (1 - letter alpha)
        const uint32_t l = px[i], b = base[i]; const unsigned inv = 255 - (l >> 24);
        if (inv == 255) { px[i] = b; continue; }
        const unsigned a = (l >> 24) + (b >> 24) * inv / 255, rr = ((l >> 16) & 0xFF) + ((b >> 16) & 0xFF) * inv / 255,
                       gg = ((l >> 8) & 0xFF) + ((b >> 8) & 0xFF) * inv / 255, bb = (l & 0xFF) + (b & 0xFF) * inv / 255;
        px[i] = (a > 255 ? 255u : a) << 24 | (rr > 255 ? 255u : rr) << 16 | (gg > 255 ? 255u : gg) << 8 | (bb > 255 ? 255u : bb);
    }
}
// Card opacity / confirm edge: shared/result_card.h (the Boss Rush end card uses the same)
static float SrCardAlpha(double ageMs, int showMs, double closeMs) { return N3CardAlpha(ageMs, showMs, closeMs); }
#endif
