// field_map.h - [Spawns] BossMarkers: marks on the game's own map for the bosses of field_boss.h (yellow) and the places of boss_swap.h (blue), so you know where to go (user 2026-12-28). 0 (default) = none.
// In a mission its own map shows those of this mission, under the same proof as below (never seen in the game yet, 2026-12-29; one line in the log says it when that map is of a kind we do not draw on).
// Only a picture: drawn by the shared overlay (layer 9, as pulse.h) over the map screen. The game's own icons, stamps, map progress, save and buttons are not touched, nothing of the game is written or called.
// Where: the map screen is menu 70 (3.1.1: menus [48FFFC0], slot +230). It turns a place into a spot on the screen with one function (34EABC); its fields are read out of that function's code (FM_PAT) and the sum is done here.
// Proof at runtime: every icon the game shows there keeps its place (+70) and its spot (+90). When ours does not come out where the game put its own, no mark is drawn at all.
// A mark is grey once he is beaten. The overlay tool's switch "hide overlays in game menus" hides these too: said once. Part of elite.h's world (after field_boss.h). Pure part: tests/ai/field_map_test.c.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
typedef struct { float sx, sz, kx, ky, ox, oy; int mx, mz; } FmView;
typedef struct { float x, z, u, v; } FmIcon;   // an icon of the game: its place and its spot
// spot: units of a picture 1080 high, the middle = 0 0, y up
static int FmSane(const FmView* w) { return w->sx > 1000 && w->sx < 1e7f && w->sz > 1000 && w->sz < 1e7f && w->kx > 50 && w->kx < 1e5f && w->ky > 50 && w->ky < 1e5f && fabsf(w->ox) < 1e5f && fabsf(w->oy) < 1e5f; }
static void FmSpot(const FmView* w, float x, float z, float* u, float* v) { const float a = ((float)(int)(x < 0 ? 0 : x) - (float)w->mx) / w->sx, b = 1.0f - ((float)(int)(z < 0 ? 0 : z) - (float)w->mz) / w->sz; *u = w->kx * (a - 0.5f) + w->ox; *v = w->ky * (b - 0.5f) + w->oy; }
static int FmProven(const FmView* w, const FmIcon* l, int n) {   // two of the game's own at least, and nine of ten of them
    int ok = 0; for (int i = 0; i < n; ++i) { float u, v; FmSpot(w, l[i].x, l[i].z, &u, &v); ok += fabsf(u - l[i].u) < 3.0f && fabsf(v - l[i].v) < 3.0f; } return ok >= 2 && ok * 10 >= n * 9; }
static void FmPixel(float u, float v, int W, int H, float* x, float* y) { const float s = (float)H / 1080.0f; *x = (float)W * 0.5f + u * s; *y = (float)H * 0.5f - v * s; }
enum { FM_NEW = 0xFFFFD21E, FM_SWAP = 0xFF3FB4FF, FM_GONE = 0xFF8C8C8C };
static void FmPut(uint32_t* p, uint32_t rgb, int a) {   // premultiplied, over what is there
    const int d = 255 - a; const uint32_t o = *p; uint32_t r = (uint32_t)(a + (int)(o >> 24) * d / 255) << 24;
    for (int s = 0; s <= 16; s += 8) r |= (uint32_t)((int)(rgb >> s & 255) * a / 255 + (int)(o >> s & 255) * d / 255) << s; *p = r; }
static void FmDiamond(uint32_t* px, int W, int H, float cx, float cy, float r, uint32_t rgb) {   // dark rim, white line, colour
    const int x0 = (int)(cx - r - 2), x1 = (int)(cx + r + 3), y0 = (int)(cy - r - 2), y1 = (int)(cy + r + 3);
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < H; ++y) for (int x = x0 < 0 ? 0 : x0; x < x1 && x < W; ++x) { const float d = r - fabsf((float)x + 0.5f - cx) - fabsf((float)y + 0.5f - cy); if (d <= 0) continue;
        FmPut(&px[y * W + x], d < r * 0.16f ? 0 : d < r * 0.36f ? 0xFFFFFF : rgb, d < 1 ? (int)(d * 255) : 255); } }
static void FmText(uint32_t* px, int W, int H, int x, int y, const uint8_t* m, int mw, int mh, uint32_t rgb) {   // a mask 0..255 with a dark edge of two pixels round it
    for (int k = 0; k < 2; ++k) for (int b = -2; b < mh + 2; ++b) for (int a = -2; a < mw + 2; ++a) { const int X = x + a, Y = y + b; if (X < 0 || Y < 0 || X >= W || Y >= H) continue; int c = 0;
        if (k) c = a >= 0 && b >= 0 && a < mw && b < mh ? m[b * mw + a] : 0; else for (int j = -2; j <= 2; ++j) for (int i = -2; i <= 2; ++i) { const int A = a + i, B2 = b + j; if (A >= 0 && B2 >= 0 && A < mw && B2 < mh && m[B2 * mw + A] > c) c = m[B2 * mw + A]; }
        if (c) FmPut(&px[Y * W + X], k ? rgb : 0, c); } }
#ifndef RX_PURE_ONLY
#include "../../shared/abi/menustate_abi.h"
#define FM_PAT "F3 0F 10 81 ?? ?? 00 00 0F 57 D2 0F 2F C2 4C 8B D1 0F 57 DB 76 4A F3 0F 10 89 ?? ?? 00 00 0F 2F CA 76 3D 8B 81 ?? ?? 00 00"
#define FM_MENU 70
#define FM_ICONS 0x22E8     // the list of its icons: from, to
#define FM_N (FB_ALL + FB_NSWAP + MB_NSWAP)
static int g_fm_on; static uint32_t g_fm_f[8];   // sx sz mx mz kx ky ox oy
typedef struct { const char* name; float x, z; uint32_t rgb; uint8_t map, w, on; int mw, mh; uint8_t* mask; } FmMark;   // on: 1 there, 2 beaten
static FmMark g_fm[FM_N];
static void FmInstall(void) {
    AiPat P[1] = {{FM_PAT}}; AiFind(P, 1); const uint8_t* c = (const uint8_t*)P[0].at; static const uint8_t at[8] = {0x04, 0x1A, 0x25, 0x3D, 0x65, 0x8C, 0x95, 0xB5}; int ok = P[0].hits == 1 && Grva(0x45C84A8);
    for (int i = 0; ok && i < 8; ++i) { memcpy(&g_fm_f[i], c + at[i], 4); ok = g_fm_f[i] >= 0x1000 && g_fm_f[i] < 0x2300 && !(g_fm_f[i] & 3); }
    if (!ok) g_fm_f[0] = 0; Log("BOSS MARKERS: the game's map %s", ok ? "found" : "is not as known on this version: no marks"); }
static uint64_t FmMap(void) {   // the map screen while it is open and shows a region, else 0
    uint64_t mg = 0, w = 0; uint32_t id = 0, st = 0; uint8_t view = 0; if (!g_fm_f[0] || !GrRd64(Grva(0x45C84A8), &mg) || !mg || !Rd64(mg + 0x230, &w) || !w || !RxRd32(w + 0x10, &id) || id != FM_MENU || !RxRd32(w + 0x2C, &st) || !st || st == 3) return 0;
    uint32_t b = 0; if (!RxRd32(w + 0x20B8, &b)) return 0; view = (uint8_t)(b >> 8); if (view != 1 && (view < 4 || view > 7)) return w;   // as the game asks it itself (vt +58)
    static uint8_t told[8]; if (!told[view & 7]++) Log("BOSS MARKERS: the map screen is of kind %d (mission 0x%X): no marks there", view, (uint32_t)g_ps_place); return 0; }
static int FmRead(uint64_t w, FmView* v, int* region) {
    uint32_t b = 0; float* const f[8] = {&v->sx, &v->sz, 0, 0, &v->kx, &v->ky, &v->ox, &v->oy}; for (int i = 0; i < 8; ++i) if (f[i] ? !RxRdF(w + g_fm_f[i], f[i]) : !RxRd32(w + g_fm_f[i], (uint32_t*)(i == 2 ? &v->mx : &v->mz))) return 0;
    if (!RxRd32(w + 0x20B8, &b) || !FmSane(v)) return 0; *region = (int)(b >> 24); return 1; }
static int FmOwn(uint64_t w, FmIcon* l, int cap) {   // the icons the game shows
    uint64_t a = 0, e = 0; int n = 0; if (!Rd64(w + FM_ICONS, &a) || !Rd64(w + FM_ICONS + 8, &e) || !a || e <= a || e - a > 8 * 4096) return 0;
    for (; a < e && n < cap; a += 8) { uint64_t p = 0; uint32_t on = 0; if (!Rd64(a, &p) || !p || !RxRd32(p + 0xAC, &on) || on == 0xFFFFFFFFu) continue; if (RxRdF(p + 0x70, &l[n].x) && RxRdF(p + 0x78, &l[n].z) && RxRdF(p + 0x90, &l[n].u) && RxRdF(p + 0x94, &l[n].v)) ++n; } return n; }
static int FmHere(int region) {   // is that the map you are on? In a mission the game may name it by the region of the mission (state +11)
    uint64_t mm = 0, ms = 0; uint32_t v = 0; return region == CurWorld() || (GrRd64(Grva(0x47514D0), &mm) && mm && Rd64(mm + 8, &ms) && ms && RxRd32(ms + 0x10, &v) && region == (int)(v >> 8 & 255)); }
static void FmWho(int region) {   // names, colours, beaten or not: when the map opens and once a second
    int k = 0; const uint32_t owned = FbOwned(); const int here = CurWorld();
    const uint32_t mis = g_ps_known ? (uint32_t)g_ps_place : 0; const uint8_t mine = FmHere(region) ? (uint8_t)region : 0;   // in a mission: those of this mission and nobody of the open field
    for (int i = 0; i < FB_ALL; ++i, ++k) { FmMark* m = &g_fm[k]; const FbRow* r = FbR(i); const int who = r->mission == mis && (mis ? g_mb_on : g_fb_on) ? FbWhoOf(r) : -1; m->on = who < 0 ? 0 : g_fb[i].beaten ? 2 : 1; if (!m->on) continue;
        const char* nm = r->who[who].name; if (nm != m->name) { m->name = nm; m->mh = 0; } m->x = r->at[0][0]; m->z = r->at[0][2]; m->map = mis ? mine : r->map; m->rgb = m->on == 2 ? FM_GONE : FM_NEW; }
    for (int i = 0; i < FB_NSWAP + MB_NSWAP; ++i, ++k) { FmMark* m = &g_fm[k]; const MbSwap* q = i < FB_NSWAP ? 0 : &kMbSwap[i - FB_NSWAP]; const uint32_t pid = q ? q->pid : kFbSwap[i].pid; const float* at = q ? q->at : kFbSwap[i].at;
        const int b = BsFind(pid); int why; m->on = 0; if (!g_bs_on || b < 0 || (q ? q->mission : 0) != mis) continue; const uint32_t c = BsWant(&kBs[b], 1, owned, g_bs_has(kBs[b].now), g_bs_has(kBs[b].alt), &why); if (!c) continue;
        const char* nm = BsName(&kBs[b], c); if (nm != m->name) { m->name = nm; m->mh = 0; } m->on = 1; m->x = at[0]; m->z = at[2]; m->map = q ? mine : kFbSwap[i].map;
        if (q ? mine : m->map == here) { uint64_t cnt = 0, w = 0; const uint64_t arr = BsList(&cnt); const int nb = NbFind(pid); uint32_t id = 0, ch; for (uint64_t e = 0; arr && nb >= 0 && e < cnt; ++e) if (RxRd32(arr + e * 16, &id) && id == pid && Rd64(arr + e * 16 + 8, &w) && w) { if (!NbThere(w, nb, &ch)) m->on = 2; break; } }
        m->rgb = m->on == 2 ? FM_GONE : FM_SWAP; } }
static void FmLetters(FmMark* m, int h) {   // the name as a mask, with Windows' own font drawing (taken at runtime: nothing to link)
    typedef HDC (WINAPI *Cdc)(HDC); typedef HBITMAP (WINAPI *Dib)(HDC, const BITMAPINFO*, UINT, void**, HANDLE, DWORD); typedef HGDIOBJ (WINAPI *Sel)(HDC, HGDIOBJ); typedef BOOL (WINAPI *Del)(HGDIOBJ); typedef BOOL (WINAPI *Ddc)(HDC);
    typedef HFONT (WINAPI *Fnt)(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPCWSTR); typedef BOOL (WINAPI *Out)(HDC, int, int, LPCSTR, int); typedef BOOL (WINAPI *Ext)(HDC, LPCSTR, int, LPSIZE); typedef COLORREF (WINAPI *Col)(HDC, COLORREF); typedef BOOL (WINAPI *Flu)(void);
    static int have; static Cdc cdc; static Dib dib; static Sel sel; static Del del; static Ddc ddc; static Fnt fnt; static Out out; static Ext ext; static Col tcol, bcol; static Flu flu;
    if (!have) { const HMODULE g = LoadLibraryW(L"gdi32.dll"); have = -1; if (g) { cdc = (Cdc)(void*)GetProcAddress(g, "CreateCompatibleDC"); dib = (Dib)(void*)GetProcAddress(g, "CreateDIBSection"); sel = (Sel)(void*)GetProcAddress(g, "SelectObject"); del = (Del)(void*)GetProcAddress(g, "DeleteObject"); ddc = (Ddc)(void*)GetProcAddress(g, "DeleteDC"); fnt = (Fnt)(void*)GetProcAddress(g, "CreateFontW"); out = (Out)(void*)GetProcAddress(g, "TextOutA"); ext = (Ext)(void*)GetProcAddress(g, "GetTextExtentPoint32A"); tcol = (Col)(void*)GetProcAddress(g, "SetTextColor"); bcol = (Col)(void*)GetProcAddress(g, "SetBkColor"); flu = (Flu)(void*)GetProcAddress(g, "GdiFlush"); if (cdc && dib && sel && del && ddc && fnt && out && ext && tcol && bcol && flu) have = 1; } }
    free(m->mask); m->mask = 0; m->mw = 0; m->mh = h; if (have != 1) return; const int len = (int)strlen(m->name); const HDC dc = cdc(0); if (!dc) return;
    const HFONT f = fnt(-h, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); const HGDIOBJ of = f ? sel(dc, f) : 0; SIZE z = {0, 0};
    if (f && ext(dc, m->name, len, &z) && z.cx > 0 && z.cx < 1000 && z.cy > 0 && z.cy < 200) { BITMAPINFO bi; memset(&bi, 0, sizeof bi); bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = z.cx; bi.bmiHeader.biHeight = -z.cy; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; void* bits = 0;
        const HBITMAP bm = dib(dc, &bi, DIB_RGB_COLORS, &bits, 0, 0); if (bm && bits && (m->mask = (uint8_t*)malloc((size_t)(z.cx * z.cy)))) { const HGDIOBJ ob = sel(dc, bm); tcol(dc, 0xFFFFFF); bcol(dc, 0); out(dc, 0, 0, m->name, len); flu(); for (int i = 0; i < z.cx * z.cy; ++i) m->mask[i] = (uint8_t)(((const uint32_t*)bits)[i] >> 8); m->mw = z.cx; m->mh = z.cy; sel(dc, ob); } if (bm) del(bm); }
    if (of) sel(dc, of); if (f) del(f); ddc(dc); }
static __attribute__((noinline)) void FmTick(void) {   // every frame, from the tick; costs three reads while the map is closed
    static int up, off, said, told, font; static uint32_t* px; static size_t cap; static ULONGLONG tw, tp; static uint32_t was[5]; static int box[4], VW, VH;
    const N3OverlayApi* o = 0; const uint64_t w = g_fm_on && !off && (g_fb_on || g_mb_on || g_bs_on) && g_am_state && !g_on.on && !g_pu_t0 ? FmMap() : 0; FmView v = {0}; int region = 0; static FmIcon ic[256]; const ULONGLONG now = GetTickCount64();
    if (w && FmRead(w, &v, &region)) o = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, "Nioh3Menu");
    if (o) { const int n = FmOwn(w, ic, 256); if (!FmProven(&v, ic, n)) { if (n >= 2 && said < 5) { ++said; Log("BOSS MARKERS: the marks would not be where the game puts its own %d icons (first %.1f %.1f): not drawn", n, ic[0].u, ic[0].v); } o = 0; } }
    RECT c; const HWND h = o ? GetForegroundWindow() : 0; DWORD pid = 0; if (o && (!h || !GetWindowThreadProcessId(h, &pid) || pid != GetCurrentProcessId() || !GetClientRect(h, &c) || c.right < 400 || c.bottom < 300)) o = 0;
    if (!o) { if (up) { up = 0; const N3OverlayApi* a = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, "Nioh3Menu"); if (a && !g_pu_t0) a->layer_hide(N3OV_LAYER_ENEMYAI); } return; }
    if (!up) { const N3MenuStateApi* ms = (const N3MenuStateApi*)N3ToolGet(N3_MENUSTATE_SVC, 1, "Nioh3Menu"); if (!told && N3_SVC_HAS(ms, N3MenuStateApi, overlay_hide) && ms->overlay_hide && ms->overlay_hide()) { told = 1; Log("BOSS MARKERS: the menu hides overlays while a menu of the game is open, the marks too"); if (o->toast) o->toast("Boss markers are hidden: turn off \"Auto-Hide Overlays in Menus\"", 0x60C0FF, 8000); } }
    int fresh = !up || now - tw >= 1000; if (fresh) { tw = now; FmWho(region); }
    const int vh = c.bottom > 1440 ? 1440 : c.bottom, vw = (int)((int64_t)c.right * vh / c.bottom), fh = vh * 19 / 1080; const float s = (float)vh / 1080.0f, r = 13.0f * s; if (fh != font) { font = fh; for (int i = 0; i < FM_N; ++i) g_fm[i].mh = 0; }
    float at[FM_N][2]; int x0 = vw, y0 = vh, x1 = 0, y1 = 0; uint32_t sig[5] = {(uint32_t)region, (uint32_t)vw, 0, 0, 0};
    for (int i = 0; i < FM_N; ++i) { FmMark* m = &g_fm[i]; at[i][0] = -1e6f; if (!m->on || m->map != region) continue; if (!m->mh) FmLetters(m, fh); float a, b; FmSpot(&v, m->x, m->z, &a, &b); FmPixel(a, b, vw, vh, &at[i][0], &at[i][1]); const float hw = (float)m->mw * 0.5f + 4 > r + 4 ? (float)m->mw * 0.5f + 4 : r + 4;
        const int l = (int)(at[i][0] - hw), t = (int)(at[i][1] - r - 4), q = (int)(at[i][0] + hw), d = (int)(at[i][1] + r + 8) + m->mh; if (q <= 0 || d <= 0 || l >= vw || t >= vh) { at[i][0] = -1e6f; continue; }
        if (l < x0) x0 = l; if (t < y0) y0 = t; if (q > x1) x1 = q; if (d > y1) y1 = d; const int fx = (int)(at[i][0] * 2), fy = (int)(at[i][1] * 2); sig[2] = sig[2] * 31u + (uint32_t)fx; sig[3] = sig[3] * 31u + (uint32_t)fy; sig[4] = sig[4] * 31u + m->rgb + (uint32_t)i; }
    x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > vw ? vw : x1; y1 = y1 > vh ? vh : y1; if (x1 <= x0 || y1 <= y0) { if (up) { up = 0; o->layer_hide(N3OV_LAYER_ENEMYAI); } return; }
    if (up && !memcmp(sig, was, sizeof sig) && o->layer_set(N3OV_LAYER_ENEMYAI, box[0], box[1], box[2], box[3], VW, VH, 0, 0, 1.0f)) return;   // nothing has moved: keep it alive
    if (up && now - tp < 15) return; const int W = x1 - x0, H = y1 - y0; const size_t need = (size_t)W * (size_t)H; if (need > cap) { uint32_t* p = (uint32_t*)realloc(px, need * 4); if (!p) return; px = p; cap = need; } memset(px, 0, need * 4);
    int nd = 0; for (int i = 0; i < FM_N; ++i) { const FmMark* m = &g_fm[i]; if (at[i][0] < -1e5f) continue; ++nd; const float X = at[i][0] - (float)x0, Y = at[i][1] - (float)y0; FmDiamond(px, W, H, X, Y, r, m->rgb); if (m->mask) FmText(px, W, H, (int)X - m->mw / 2, (int)(Y + r + 3), m->mask, m->mw, m->mh, m->on == 2 ? 0xB0B0B0 : 0xFFFFFF); }
    if (!o->layer_set(N3OV_LAYER_ENEMYAI, x0, y0, W, H, vw, vh, px, W * 4, 1.0f)) { off = 1; Log("BOSS MARKERS: the overlay refused layer %d: no marks", N3OV_LAYER_ENEMYAI); return; }
    if (!up) Log("BOSS MARKERS: the map is open, region %02X, %d marks in the picture (window %ldx%ld)", region, nd, c.right, c.bottom); up = 1; tp = now; memcpy(was, sig, sizeof was); box[0] = x0; box[1] = y0; box[2] = W; box[3] = H; VW = vw; VH = vh; }
#endif
