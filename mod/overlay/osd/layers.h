// ---- text layout ----------------------------------------------------------------------------------------------------
struct Inst {
    float x, y, w, h;
    uint32_t glyph, color;
    float u0, v0, u1, v1;
};
static_assert(sizeof(Inst) == kInstBytes, "instance layout");
Inst g_inst[kMaxInst];
int g_n = 0;
int g_cap = kMaxInst;      // AddQuad limit: kMaxInst - kMenuReserve while the groups before the menu are built
int g_nMain = 0;          // quads [0, g_nMain) use the counter scale, [g_nMain, g_n) the menu scale
float g_menuScale = 0;    // text scale of the menu quads (0 = none this frame)
int g_nPad = 0;           // padviz.h controller display: quads [g_nMain, g_nPad) use g_padScale; then the Boss Rush HUD (g_nRush), then the menu
float g_padScale = 0;

// ---- external image layers (C API at the end of this file): finished premultiplied BGRA bitmaps from Nioh3Training (style
// meter, boss fight result card), drawn into the game's own frame so OBS Game Capture / screenshots record them (a separate
// topmost window is not part of the game's swapchain). One textured quad each, under the FPS counter and the mod menu.
constexpr int kLayers = 12;  // 11 = Combat Flow's weapon slots, 10 = the Roguelike's moves, 9 = Enemy AI pulse, 8 = Roguelike, 7 = Combo Trials, 6 = Attack Names, 5 = the mod menu's picture (menu_layer.h), 0 style meter, 1 result card, 2 Beyond Infinity trainer (2026-12-15), 3 Ki pulse trainer, 4 Boss Rush HUD (osd/rushhud.h)
constexpr int kMenuLayer = 5;     // drawn last, under the menu's own quads; not settable through the C API below
constexpr int kLayerMax = 4096;   // largest side accepted
constexpr int kLayerStaleMs = 1000;  // a layer the caller stopped refreshing (thread stuck, module gone) is hidden
struct ExtLayer {
    uint8_t* px = nullptr;  // w * h * 4 (caller's image, rows packed); guarded by g_layerLock
    int w = 0, h = 0, cap = 0;
    int x = 0, y = 0, refW = 1, refH = 1;  // top-left in the caller's game-window client pixels, and that client size
    float alpha = 0;
    uint64_t gen = 0, stampMs = 0;
    // menu picture only: lines [dirty0, dirty1) are all that changed after generation dirtyBase (dirty1 = 0: not known, whole image)
    int dirty0 = 0, dirty1 = 0;
    uint64_t dirtyBase = 0;
    mutable volatile uint64_t dirtySeen = 0;  // generation the GPU copy was made of
    bool on = false;
};
SRWLOCK g_layerLock = SRWLOCK_INIT;
ExtLayer g_layer[kLayers];
int g_layerInst[kLayers];  // instance index of each layer's quad this frame (-1 = not drawn)
bool LayerFailed(int id);  // its GPU resources could not be created (layer_tex.h): the caller keeps its own window

// the layer C API's bodies (osd.cpp LayerSet / LayerHide call these; osd/rushhud.h uses them directly)
int LayerSetImpl(int id, int x, int y, int w, int h, int refW, int refH, const void* px, int stride, float alpha) {
    if (id < 0 || id >= kLayers || id == kMenuLayer || w <= 0 || h <= 0 || w > kLayerMax || h > kLayerMax || refW <= 0 || refH <= 0) return 0;
    if (px && stride < w * 4) return 0;
    AcquireSRWLockExclusive(&g_layerLock);
    ExtLayer& L = g_layer[id];
    int ok = 1;
    if (px) {
        const int need = w * h * 4;
        if (need > L.cap) {
            uint8_t* n = (uint8_t*)realloc(L.px, (size_t)need);
            if (n) { L.px = n; L.cap = need; }
            else ok = 0;
        }
        if (ok) {
            for (int r = 0; r < h; ++r) memcpy(L.px + (size_t)r * w * 4, (const uint8_t*)px + (size_t)r * stride, (size_t)w * 4);
            L.w = w;
            L.h = h;
            ++L.gen;
        }
    } else if (!L.px || L.w != w || L.h != h) {
        ok = 0;  // no image of that size yet
    }
    if (ok) {
        L.x = x;
        L.y = y;
        L.refW = refW;
        L.refH = refH;
        L.alpha = alpha < 0 ? 0.0f : alpha > 1 ? 1.0f : alpha;
        L.stampMs = GetTickCount64();
        L.on = true;
    }
    ReleaseSRWLockExclusive(&g_layerLock);
    return ok;  // also while the layer has no texture (LayerLive says so): it shows when the next try works
}
void LayerHideImpl(int id) {
    if (id < 0 || id >= kLayers || id == kMenuLayer) return;
    AcquireSRWLockExclusive(&g_layerLock);
    g_layer[id].on = false;
    ReleaseSRWLockExclusive(&g_layerLock);
}
// Where the Input Display [0] and the controller display [1] were drawn last (render thread writes, any thread reads): x, y, w, h.
struct Panel { volatile LONG64 at = 0; volatile LONG64 screen = 0; volatile LONG64 stampMs = 0; } g_panel[2];
void PanelDrawn(int k, float x, float y, float w, float h, UINT W, UINT H) {
    auto s = [](float v) { return (LONG64)(uint16_t)(int16_t)std::clamp(v, -30000.0f, 30000.0f); };
    InterlockedExchange64(&g_panel[k].at, s(x) | s(y) << 16 | s(w) << 32 | s(h) << 48);
    InterlockedExchange64(&g_panel[k].screen, (LONG64)W | (LONG64)H << 32);
    InterlockedExchange64(&g_panel[k].stampMs, (LONG64)GetTickCount64());
}
int PanelAtImpl(int i, int r[6]) {
    if (!r || i < 0 || i > N3OV_PANEL_ROGUE) return -1;
    if (i == N3OV_PANEL_INPUTS || i == N3OV_PANEL_PAD) {
        const Panel& p = g_panel[i - N3OV_PANEL_INPUTS];
        const LONG64 at = p.at, scr = p.screen, t = p.stampMs;
        if (!t || (LONG64)GetTickCount64() - t > 500) return 0;
        for (int k = 0; k < 4; ++k) r[k] = (int16_t)(at >> (16 * k));
        r[4] = (int)(scr & 0xFFFFFFFF); r[5] = (int)(scr >> 32);
        return 1;
    }
    if (i == N3OV_PANEL_ROGUE) i = N3OV_LAYER_ROGUE;
    if (i == kMenuLayer) return 0;
    AcquireSRWLockShared(&g_layerLock);
    const ExtLayer& L = g_layer[i];
    const int on = L.on && L.alpha > 0 && GetTickCount64() - L.stampMs < (uint64_t)kLayerStaleMs;
    if (on) { r[0] = L.x; r[1] = L.y; r[2] = L.w; r[3] = L.h; r[4] = L.refW; r[5] = L.refH; }
    ReleaseSRWLockShared(&g_layerLock);
    return on;
}
#include "menu_layer.h"

constexpr uint32_t kWhite = 0xFFDEE9EF, kGray = 0xFF98A3AA, kGreen = 0xFFB0D98A, kYellow = 0xFF67B5E5,
                   kOrange = 0xFF9491F2, kCyan = 0xFFB8C4CE, kRed = 0xFF7070E8, kPanel = 0xE0131516;

uint32_t Fade(uint32_t c, float a) {
    uint32_t al = (uint32_t)std::clamp((float)(c >> 24) * a, 0.0f, 255.0f);
    return (c & 0x00FFFFFFu) | (al << 24);
}

struct Seg {
    char t[112];
    uint32_t c;
};
struct Line {
    Seg s[6];
    int n = 0;
    void add(uint32_t c, const char* fmt, ...) {
        if (n >= 6) return;
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(s[n].t, sizeof(s[n].t), fmt, ap);
        va_end(ap);
        s[n++].c = c;
    }
    size_t chars() const {
        size_t k = 0;
        for (int i = 0; i < n; ++i) k += strlen(s[i].t);
        return k;
    }
};

void AddQuad(float x, float y, float w, float h, uint32_t glyph, uint32_t color, float u0 = 0, float v0 = 0, float u1 = 0,
             float v1 = 0) {
    if (g_n >= g_cap) return;
    g_inst[g_n++] = {x, y, w, h, glyph, color, u0, v0, u1, v1};
}

// ---- controller-display atlases (padviz.h): PNG -> premultiplied RGBA + box-filtered mip chain, decoded once per skin on a
// worker thread the first time the display is on with that skin; kept for swapchain rebuilds. ------------------------------
struct PadAtlas {
    padviz_png::Atlas a;
    volatile LONG state = 0;  // 0 not started, 1 decoding, 2 ready, 3 failed
};
PadAtlas g_padAtlas[2];  // [0] Xbox, [1] DualSense (= padviz style)
int g_padSkin = -1;      // skin whose quads are in this frame's pad group (-1 none)

DWORD WINAPI PadAtlasThread(void* arg) {
    const int skin = (int)(intptr_t)arg;
    PadAtlas& A = g_padAtlas[skin];
    const unsigned char* png = skin ? padviz::kAtlasPng_dualsense : padviz::kAtlasPng_xbox;
    const size_t n = skin ? sizeof(padviz::kAtlasPng_dualsense) : sizeof(padviz::kAtlasPng_xbox);
    const ULONGLONG t0 = GetTickCount64();
    LONG result = 3;
    try {
        if (padviz_png::DecodeAtlas(png, n, A.a)) result = 2;
    } catch (...) {
        result = 3;
    }
    OLOG("controller display: %s atlas %s (%dx%d, %d mips, %llu ms)", skin ? "DualSense" : "Xbox", result == 2 ? "decoded" : "FAILED",
         A.a.w, A.a.h, A.a.levels, (unsigned long long)(GetTickCount64() - t0));
    InterlockedExchange(&A.state, result);
    return 0;
}

// true when the atlas of `skin` can be drawn; starts its decode the first time
bool PadAtlasReady(int skin) {
    PadAtlas& A = g_padAtlas[skin];
    if (A.state == 2) return true;
    if (InterlockedCompareExchange(&A.state, 1, 0) == 0) {
        HANDLE t = CreateThread(nullptr, 0, PadAtlasThread, (void*)(intptr_t)skin, 0, nullptr);
        if (t) CloseHandle(t);
        else InterlockedExchange(&A.state, 3);
    }
    return false;
}

float AddText(float x, float y, const char* t, uint32_t color, float sc) {
    for (; *t; ++t) {
        unsigned ch = (unsigned char)*t;
        if (ch < (unsigned)osdfont::kFirst || ch > (unsigned)osdfont::kLast) ch = '?';
        if (ch != ' ')
            AddQuad(x - sc, y - sc, (osdfont::kW + 2) * sc, (osdfont::kH + 2) * sc, ch - osdfont::kFirst, color);
        x += osdfont::kW * sc;
    }
    return x;
}

// draws a block of lines inside a translucent panel; returns the block height
float DrawBlock(const Line* lines, int count, float x, float y, bool alignRight, float sc, float alpha) {
    if (count <= 0) return 0;
    const float pad = 4 * sc, lineH = (osdfont::kH + 2) * sc;
    size_t maxChars = 0;
    for (int i = 0; i < count; ++i) maxChars = std::max(maxChars, lines[i].chars());
    const float w = (float)maxChars * osdfont::kW * sc + 2 * pad, h = count * lineH + 2 * pad - 4 * sc;  // #39008: 2 sc trimmed off the bottom so the box does not cover the game minimap/menu
    if (alignRight) x -= w;
    // Warm Dark Graphite panel + 1 px hairline outline matching Nioh 3 Mod Forge & in-game mod menu (#38505)
    const float r = PanelRadius(sc);
    const float px = sc < 1.0f ? 1.0f : (float)(int)(sc * 0.75f + 0.5f);
    DrawRoundRect(x, y, w, h, r, Fade(0xE0131516u, alpha));
    DrawRoundFrame(x, y, w, h, r, px, Fade(0xE82B3034u, alpha));
    for (int i = 0; i < count; ++i) {
        float cx = x + pad;
        for (int k = 0; k < lines[i].n; ++k) cx = AddText(cx, y + pad + i * lineH, lines[i].s[k].t, Fade(lines[i].s[k].c, alpha), sc);
    }
    return h;
}

int64_t g_firstDraw = 0;

// 1.7.56 one-time notice toast (rebar.cpp). The strings are written before the state goes 0 -> 1 (interlocked = barrier).
std::string g_noticeText[4];
int g_noticeLines = 0;
float g_noticeSecs = 25.0f;
volatile LONG g_noticeState = 0;   // 0 none, 1 pending (waits for the startup popup), 2 on screen, 3 done, 4 text being written
int64_t g_noticeStart = 0;

float CounterScaleImpl(UINT /*W*/, UINT H) {
    // [Overlay] Scale is the size at 1080p (1.0 = 8x16). Multiply by height/1080 so 1.0 is
    // twice as big at 4K, and 1.5 / 2.0 stay different at 1080p. Not the menu panel scale.
    const float user = std::clamp(g_cfg.scale, 0.5f, 6.0f);
    return user * ((float)H / 1080.0f);
}
