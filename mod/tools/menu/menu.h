#include "../../overlay/cover_present.h"
// menu.h - in-game mod menu of Nioh3Menu.dll (F10 / Escape x3 / Start x3, configurable), drawn by the OSD (osd.cpp).
// Two pages by default (Layout=0): page 1 keeps the picture, page 2 can change the look. Layout=1 is the older grouped pages.
//
// Threads:
//   * dllmain's Worker calls Configure() once, after the patches are applied.
//   * osd's install thread calls InstallInputHooks() once the Present hook is in place.
//   * the game's input thread runs our XInputGetState IAT hook and the DirectInput GetDeviceState hook: they only
//     record button edges, detect the open gesture and blank the game's view of the pad / navigation keys while the
//     menu is open (plus until the buttons are released after closing).
//   * the Present hook thread (osd.cpp, under the osd lock) runs OnPresent() + Draw(): all menu state changes and
//     every runtime switch write happen there.
//   * the optional boss/practice page posts bounded actions and copies snapshots;
//     its addon UI model and native request handling stay on their existing workers.
// Fail-safe: any exception in a hook disables the menu (the hooks keep passing through), and the input hooks
// stop blanking by themselves when the overlay has not presented for 1.5 s.
// See notes\osd-design.md section 10.
#pragma once
#include <cstddef>
#include <cstdint>

struct tagMSG;

struct N3RushHud;
struct N3EfStatus;
namespace menu {

// The overlay, for the menu and the services (overlay/osd.h). menu_overlay.cpp fills it; the offline menu tests have none or their own.
struct Overlay {
    int (*layer_set)(int id, int x, int y, int w, int h, int refW, int refH, const void* px, int stride, float alpha);
    void (*layer_hide)(int id);
    int (*layer_live)(void);
    int (*fade)(int on, int ms);
    int (*fade_alpha)(void);
    int (*card)(const N3RushHud* hud);
    int (*notice_show)(const char* const* lines, int n, float seconds);
    int (*notice_done)(void);
    int (*ef_status)(const N3EfStatus* st);
    int (*panel_at)(int i, int r[6]);
};
inline const Overlay* volatile g_overlay = nullptr;

struct Host {
    const char* version = "";
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* menuIniPath = nullptr;         // copied: Nioh3Menu.ini, the menu's and overlay's own settings (shared/menu_ini.h)
    uint8_t* base = nullptr;                      // Nioh3.exe
    bool knownBuild = false;                      // v2.02: engine reads (pause flags) only then
};

// dllmain: copies the host description and reads [Menu]. Cheap; installs nothing.
void Configure(const Host& h);
// true when [Menu] Enabled=1 (the OSD then installs its Present hook even with the counter and popup off)
bool Enabled();
// osd install thread, after the Present hook is installed: hooks XInputGetState (game IAT) and DirectInput
// GetDeviceState (shared vtable); falls back to own polling for whatever could not be hooked.
void InstallInputHooks();
// osd: the overlay could not be installed - the menu stays off
void Disable(const char* why);

// ---- Present-hook thread only (under the osd lock) ----
// input processing, gesture handling, runtime switch writes; once per hooked Present that is about to draw
void OnPresent();
// appends the menu / pause hint / hold indicator quads through osd::DrawRect/DrawText. Returns the text scale the
// quads were laid out for (0 = nothing drawn); osd draws them with that scale.
float Draw(unsigned W, unsigned H);
float PanelScale(unsigned W, unsigned H);  // right-side menu panel only; the FPS counter uses osd::CounterScale
bool CoverTipAllowed(); // bounded covered-Fight-only tip confirmation, no preference change
extern volatile long g_entryTip; // Training entry cover: answer the post-load tip while that screen is up
bool IsOpen();
unsigned long long ReportAnchorMs();  // GH #228/#238: ms since the Report window ended (game time last ran), 0 = runs until now
bool ReportWindowHeld();             // GH #238: menu open and game time stopped by it, or the Report box open (perfsnap window)
void MarkReportAnchor();             // GH #238: the Report box is opening: fix where its AI/perf windows end
cover_present::Identity CoverDrawn(uint64_t swapchain,uint64_t contextGeneration);
void CoverPresented(const cover_present::Ticket& ticket,uint64_t currentGeneration,int32_t result);
// why the game is paused right now (any thread; set by the Present thread): 0 none, 1 a game menu is open (the engine's own
// "menu open" getters 0x5A37D4 / 0xD63C0), 2 game time stopped (stop flags 58B / 58C), 3 loading (58A)
int GamePauseReason();
// Mod overlays hide now (menu/overlay_rule.h): a game menu is open (menu signal or player control off; [Menu] HideOverlaysInGameMenus),
// or the mod menu is ([Menu] HideOverlaysInModMenu), except those of the mod whose page it shows. code = an address in
// the mod that asks, nullptr = the menu's own counter, controller and input display. Any thread. Service "menustate", overlay_hide.
bool OverlaysHidden(const void* code = nullptr);
int PanelRect(int r[6]);   // the open menu: x, y, w, h and the size of the picture they are measured in; 0 = closed. Any thread
bool LayerHidden(int id);  // the same for an image a mod sent through the "overlay" service; false for the menu's own
int GameMenuRepeatGate();  // bit0 hold-repeat gate on, bit1 game control-off reason active (#137478), bit2 left stick centred for the game (#140978)
// Raw right-stick axes (-32768..32767) and timestamp (GetTickCount64 ms) from the last pad poll (lock-free, read-only).
void LastRightStick(int* rx, int* ry, uint64_t* atMs);
void ReleaseFreeze();  // gives back the menu's game-time stop request (DLL unload)
void SetCoverNoticeEx(const char* text, uint32_t colorref, int ms);  // one line in the corner of the game view, menu closed too
// "F10 / Start x3 / Esc x3": all ways to open the menu (startup popup, pause hint)
const char* OpenHint();

// ---- remote control (menustate remote_get / remote_set, LiveCtl): get (set = 0) or set one item by key, executed on the Present thread
// exactly like a menu press (same 'MENU: <label> -> <value>' log line). Keys: the item's tech id without parentheses / spaces
// (GF W6 MQ PP B VRR W3 R1 L1 F1 WK GPU R2a PauseHint WorkerCap ...), the [Patches] ini key of an experimental
// item (WakeStats), or FPS / FrameTime / Speed. Bool items take 0/1, R1 0-16, maxlatency 0-3, PauseHint 0-2. Frame generation
// and Save are not remote. Returns 0 ok (reply = "<label> = <value>"), < 0 error (reply says why).
int Remote(const char* key, int set, int value, char* reply, size_t n, unsigned timeoutMs);
// Raw HUD widget mask on Present thread: comma-separated 0..255, "none" to clear, nullptr to query.
int RemoteHudIds(const char* ids, char* reply, size_t n, unsigned timeoutMs);
// menustate virtual_input: filter for the game's 256-byte DirectInput keyboard reads, called before the menu looks at them (true = report
// success to the game). Set before osd::Start.
void SetKeyFilter(bool (*filter)(uint8_t* keys, bool readOk));
// UO #14: true when the game's last read of that device carried virtual input (dev 0 = pad slot idx, 1 = keyboard);
// such reads still drive the menu but never switch the input modality. Set before osd::Start.
void SetInputVirtual(bool (*query)(int dev, unsigned idx));
// UO #14: 0 = pad, 1 = keyboard - the device of the player's last trusted press (menu.cpp ModalityToKey / ModalityToPad)
int InputModality();

// ---- the game's message thread (menu/hooks.h HkPeekMessageA): swallow the menu key (keeps Windows from entering the F10 system-menu
// mode) and, while the menu is open, the navigation keys. Only WM_KEY*/WM_SYSKEY* are looked at.
bool SwallowMessage(const tagMSG* m);

}  // namespace menu
