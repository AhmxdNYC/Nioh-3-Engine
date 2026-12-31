// osd.h - the in-game overlay: FPS counter (real engine fps vs presented fps incl. frame generation,
// frame time, VRR game-speed factor) and a startup status popup. Drawn into the game's own frame as a client of the
// Present tool (mod/tools/present, osd/client.h), which hooks the bottom-most IDXGISwapChain::Present / Present1
// (system dxgi.dll; DXVK's dxgi under Proton), so it shows under
// gamescope, on every presented frame (generated ones too), with no external files. See notes\osd-design.md.
// The mod menu (menu_host.h) is drawn from the same frames with the primitives at the bottom of this header.
// Nothing here includes or needs another mod: Engine Fix (shared/abi/efstatus_abi.h, shared/ef_ctx_keys.h) and the menu may be missing.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

struct Nioh3CoreApi;
struct N3RushHud;
struct N3EfStatus;

namespace osd {

struct MenuHost;  // menu_host.h

// #anybuild: the source files whose game addresses (rvas.json used_in) the overlay's engine readouts use. osd::Start gates the
// readouts on gamerva::SitesOk(knownBuild, kAnyBuildOsd); the mod menu's Frame Gen rows (frame generation / state / upscaler)
// show those readouts and use the same list.
inline const char* const kAnyBuildOsd[] = {"osd.cpp", "addresses.h", "helpers.h", "stats.h", "fade.h", nullptr};

struct StartupInfo {
    const Nioh3CoreApi* core = nullptr;           // Core v4: the Present tool and what other mods publish. Null = nothing is drawn
    const MenuHost* menu = nullptr;               // valid for the session; null = no mod menu
    const char* owner = nullptr;                  // the module this is built into, for log and report lines (a literal)
    void (*log)(const char* fmt, ...) = nullptr;  // any thread
    const wchar_t* iniPath = nullptr;             // [Overlay], [General] StartupPopup*; null = the defaults
    uint8_t* base = nullptr;                      // Nioh3.exe image base
    bool knownBuild = false;                      // 3.00.02; engine readouts (G, config slots) also on another DLC2 build whose addresses are found by pattern
};

// Copies the info, reads the ini and asks the Present tool for the game's frames.
// Returns immediately; never throws. Does nothing when FpsCounter, StartupPopup and the mod menu are all off.
void Start(const StartupInfo& info);

// 1.7.56 one-time notice toast (rebar.cpp, GH #298 install check in dllmain.cpp): up to 4 lines (first orange, second white,
// rest grey), shown once the startup popup is gone, for `seconds`. Any thread. false = refused: another notice is pending or on
// screen (wait for NoticeDone(), then call again). A finished notice does not block the next one. NoticeDone(): the newest
// notice was on screen for its full time, or the mod menu was opened while it showed (= dismissed).
bool ShowNotice(const char* const* lines, int n, float seconds);
bool NoticeDone();

// ---- what other mods draw, the bodies of the "overlay" service (shared/abi/overlay_abi.h says what each does). Any thread. --------------
int Fade(int on, int ms);  // continues from the current alpha; 1
int FadeAlpha();           // what the last frame drew, 0..255; -1 = not drawing
int RushHud(const N3RushHud* hud);  // 1 = accepted (LayerLive tells whether it is drawn)
int LayerSet(int id, int x, int y, int w, int h, int refW, int refH, const void* px, int stride, float alpha);
void LayerHide(int id);
int PanelAt(int i, int r[6]);
int SetEfStatus(const N3EfStatus* st);  // kept, not copied; null = none; 1
const N3EfStatus* EfStatus();           // null = Engine Fix is off, missing or not done yet
int LayerLive();  // 1 = a frame was presented in the last 0.5 s and the layer textures work; 0 = use your own window

// ---- shared with the mod menu (menu.cpp); valid only on the thread the Present tool draws on (under the overlay lock) ----------
struct OverlaySettings {
    int fpsCounter = 1, frameTime = 1, speed = 1, popup = 1;
    int pos = 0;  // 0 TopLeft, 1 TopRight, 2 BottomLeft, 3 BottomRight
    // distance from that corner's screen edges, in pixels at 1080p (scaled by height/1080). offUser = [Overlay] OffsetX/OffsetY
    // (or the menu) set it; otherwise the corner default applies (TopLeft sits below the game's own HUD bars).
    int offX = 0, offY = 0;
    bool offUser = false;
    float scale = 1.0f, popupSeconds = 8.0f, popupDelay = 3.0f, brightness = 1.0f;
};
OverlaySettings& Overlay();
const char* PositionName(int pos);
// effective overlay offsets (pixels at 1080p): the user's, or the default of the current corner
int OffsetX();
int OffsetY();
constexpr float kCornerPx = 2.0f;  // gap between the FPS counter / mod-menu hint and the screen edge
int DefaultOffsetY(int pos);  // TopLeft 160 (below the game's health / ki HUD, ~15 % of 1080), others 0
// FPS-counter text scale for a back buffer of height H: [Overlay] Scale times height/1080
float CounterScale(unsigned H);

// the mod menu's picture (osd/menu_layer.h): swap from the paint thread, show / hide from the Present thread
bool MenuPictureSwap(std::vector<uint8_t>& px, int w, int h, int y0, int y1);
void MenuPictureShow(int x, int y, unsigned W, unsigned H, float alpha);
bool MenuPictureHide();
bool MenuPictureWorks();

constexpr int kGlyphW = 8, kGlyphH = 16;  // font cell in texels
// append a solid rectangle / a text run (pixels, top-left origin; colours 0xAABBGGRR) to this frame's quads
void DrawRect(float x, float y, float w, float h, uint32_t abgr);
bool DrawCoverRect(float w,float h); // true only if opaque quad was appended
float DrawText(float x, float y, const char* text, uint32_t abgr, float scale);  // returns the end x
// textured quad from the controller display's sprite atlas (padviz.h; only inside padviz::Draw - the atlas of the current
// skin is bound for that quad group). uv 0..1 (u0 > u1 mirrors); abgr tints/fades (0xFFFFFFFF = as drawn)
void DrawSprite(float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t abgr);

// ---- rounded panels (#38505): one helper set for the mod menu panels, input display, FPS / info blocks and corner notes
// (not the controller overlay). Built from DrawRect: corner rows are 1 px slices, the straight part is one rect, rows never overlap.
inline float PanelRadius(float s) { const float r = std::floor(5.0f * s + 0.5f); return r < 4.0f ? 4.0f : r; }  // 1080p menu (s 1.5) = 8 px
// x inset of row i of a box h rows tall with corner radius R (integers); 0 on the straight part
inline float RoundInset(int R, int H, int i) {
    const int k = i < R ? i : H - 1 - i < R ? H - 1 - i : -1;
    if (k < 0) return 0.0f;
    const float dy = (float)R - ((float)k + 0.5f);
    return std::floor((float)R - std::sqrt(std::fmax(0.0f, (float)(R * R) - dy * dy)) + 0.5f);
}
// rows [row0, row0 + rows) of the rounded box (x, y, w, h, r), each row also inset at least `side` px from both edges
inline void DrawRoundBand(float x, float y, float w, float h, float r, float row0, float rows, uint32_t abgr, float side = 0.0f) {
    x = std::floor(x + 0.5f); y = std::floor(y + 0.5f); w = std::floor(w + 0.5f); h = std::floor(h + 0.5f);
    if (w <= 0 || h <= 0) return;
    const int H = (int)h, R = (int)std::fmin(r, std::fmin(w, h) * 0.5f);
    int i = std::max(0, (int)std::floor(row0 + 0.5f));
    const int end = std::min(H, (int)std::floor(row0 + rows + 0.5f));
    side = std::floor(side + 0.5f);
    while (i < end) {
        if (i >= R && i < H - R) {  // straight part: one rect
            const int e = std::min(end, H - R);
            if (w > 2.0f * side) DrawRect(x + side, y + (float)i, w - 2.0f * side, (float)(e - i), abgr);
            i = e;
            continue;
        }
        const float in = std::fmax(RoundInset(R, H, i), side);
        if (w > 2.0f * in) DrawRect(x + in, y + (float)i, w - 2.0f * in, 1.0f, abgr);
        ++i;
    }
}
inline void DrawRoundRect(float x, float y, float w, float h, float r, uint32_t abgr) { DrawRoundBand(x, y, w, h, r, 0.0f, h, abgr); }
// outline of thickness t following the rounded edge
inline void DrawRoundFrame(float x, float y, float w, float h, float r, float t, uint32_t abgr) {
    x = std::floor(x + 0.5f); y = std::floor(y + 0.5f); w = std::floor(w + 0.5f); h = std::floor(h + 0.5f);
    const int H = (int)h, T = std::max(1, (int)std::floor(t + 0.5f)), R = (int)std::fmin(r, std::fmin(w, h) * 0.5f);
    if (w <= 2.0f * T || H <= 2 * T) { DrawRect(x, y, w, h, abgr); return; }
    const float tf = (float)T;
    if (R <= T) {
        DrawRect(x, y, w, tf, abgr); DrawRect(x, y + h - tf, w, tf, abgr);
        DrawRect(x, y + tf, tf, h - 2.0f * tf, abgr); DrawRect(x + w - tf, y + tf, tf, h - 2.0f * tf, abgr);
        return;
    }
    const int R2 = R - T, H2 = H - 2 * T;
    for (int i = 0; i < H; ++i) {
        if (i == R && H - R > R) {  // straight sides: one rect each
            DrawRect(x, y + (float)R, tf, (float)(H - 2 * R), abgr); DrawRect(x + w - tf, y + (float)R, tf, (float)(H - 2 * R), abgr);
            i = H - R - 1;
            continue;
        }
        const float o = RoundInset(R, H, i);
        if (i < T || i >= H - T) { DrawRect(x + o, y + (float)i, w - 2.0f * o, 1.0f, abgr); continue; }
        const float in = tf + RoundInset(R2, H2, i - T), seg = std::fmax(1.0f, in - o);
        DrawRect(x + o, y + (float)i, seg, 1.0f, abgr); DrawRect(x + w - o - seg, y + (float)i, seg, 1.0f, abgr);
    }
}
// left accent stripe t px wide that follows the rounded left edge of the box (x, y, w, h, r)
inline void DrawRoundEdge(float x, float y, float w, float h, float r, float t, uint32_t abgr) {
    x = std::floor(x + 0.5f); y = std::floor(y + 0.5f); w = std::floor(w + 0.5f); h = std::floor(h + 0.5f);
    if (w <= 0 || h <= 0) return;
    const int H = (int)h, R = (int)std::fmin(r, std::fmin(w, h) * 0.5f);
    for (int i = 0; i < H; ++i) {
        if (i == R && H - R > R) { DrawRect(x, y + (float)R, t, (float)(H - 2 * R), abgr); i = H - R - 1; continue; }
        DrawRect(x + RoundInset(R, H, i), y + (float)i, t, 1.0f, abgr);
    }
}

}  // namespace osd
