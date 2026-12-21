#include "../../perf/cover_present.h"
// menu.h - in-game mod menu of Nioh3EngineFix (F10 / Escape x3 / Start x3, configurable), drawn by the OSD (osd.cpp).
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

namespace menu {

enum class FixState : uint8_t { Installed, NotInstalled, WineSkipped };

// experimental CPU-power patches (ini default 0), in menu order
enum ExpId : int { kExpW6, kExpB, kExpPP, kExpFPC, kExpAABB, kExpM1, kExpX1, kExpE1, kExpM2, kExpJ1, kExpS1,
                   kExpIK, kExpTS,  // input latency (1.2.0)
                   kExpWS, kExpED,  // worker wakes (1.3.0)
                   kExpGF,          // GPU-fence waits (1.4.0)
                   kExpWL,          // waitable-handle leak fix (1.5.0)
                   kExpWG, kExpTG, kExpDS,          // wake gate, tick governor, retry-spin sleep (1.6.0)
                   kExpLK, kExpCP, kExpSPF,         // worker jobs: locked loads, collision / stage prefetch (1.6.0)
                   kExpMQ, kExpPT1, kExpDL,         // matrix build SSE, texture pool lock, dead collision lookup (1.7.12)
                   kExpDQ, kExpP1E7,                // main-loop retry quantum, texture-loop prefetch (1.7.32 caves; rows 1.7.39)
                   kExpMA,                          // main-thread locked atomic loads -> plain loads (1.7.39, code bytes)
                   kExpBPO,                         // BoundsFromPartObbs quaternion memo / ready loads / copy (1.7.40, live)
                   kExpW1B, kExpRPA,                // glyph padding clear stores, RenderParamsAssign range copy (1.7.42, live)
                   kExpAS,                          // engine async-compute slots (1.7.44, boot slots + live producer switch)
                   kExpPJH,                         // PSO hand-over from the PJ prewarm (2026-10-09, live switch; psojournal.h)
                   kExpTR,                          // timer resolution held once (1.7.45, IAT hooks + live switch)
                   kExpVSMA, kExpLPVR, kExpSKYR, kExpFOGT, kExpCLDR,  // same-look package (1.7.49, samelook.cpp, live switches)
                   kExpRTP,                         // render threads at a higher scheduling priority (1.7.58, thrsched_rtp.cpp, live)
                   kExpPCM,                         // graphics-PSO lookup memo on the replay thread (1.7.58, psomemo.cpp, live)
                   kNumExp };
struct ExpFix {
    volatile uint32_t* enable = nullptr;  // live switch; nullptr = not installed this session or code-only (next launch)
    int ini = 0;                          // ini value at launch
    bool applied = false;                 // written this session
};

struct Host {
    const char* version = "";
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;             // copied
    bool (*tuning)(const char* key, const char* value, char* reply, size_t n) = nullptr;  // existing LiveTuning setter
    uint8_t* base = nullptr;                      // Nioh3.exe
    bool knownBuild = false;                      // v2.02: engine reads (pause flags) only then
    bool wine = false;
    // live switches (nullptr = the fix is not installed this session)
    volatile uint32_t* vrrEnable = nullptr;       // caves.asm vrr_enable (runtime active; 0 while online-suspended)
    volatile uint32_t* vrrUserEnable = nullptr;   // user's saved VRR preference (never clobbered by VRROnline suspension)
    volatile long* vrrOnlineState = nullptr;      // 1 while VRROnline has suspended VRR for an online session
    volatile uint32_t* hitStopOn = nullptr;       // caves.asm vrr_hsOn (GH #159 HitStopFix; null = P11 not installed)
    volatile long* w3Enable = nullptr;            // g_w3Enable
    volatile long* w3UseSleep = nullptr;          // g_w3UseSleep (Wine sleep mode)
    volatile uint32_t* r1Timeout = nullptr;       // near page r1Timeout (ms, 0 = stock poll)
    uint32_t r1Default = 2;                       // [Tuning] R1_TimeoutMs at launch
    volatile long* l1Enable = nullptr;            // g_l1Enable
    volatile long* fgEnable = nullptr;            // g_fgEnable
    volatile uint32_t* wkEnable = nullptr;        // caves.asm wk_enable
    FixState l1 = FixState::NotInstalled, f1 = FixState::NotInstalled;
    // counters (stats line)
    volatile long* w3Count = nullptr;
    volatile long* l1Count = nullptr;
    volatile long* fgCount = nullptr;
    volatile uint32_t* wkKept = nullptr;
    volatile uint32_t* wkSkipped = nullptr;
    // boot-time values the game was launched with ("applies next launch" items)
    int workerCap = 0, p12 = 0, l1OnWine = 0, fgOnWine = 0, fwp = 0, fgQueue = 0;
    // experimental patches + their counters (stats line)
    ExpFix exp[kNumExp];
    volatile uint32_t *ppRan = nullptr, *ppSkipped = nullptr, *m1Refresh = nullptr, *x1Skip = nullptr;
    volatile uint64_t *fpcHits = nullptr, *fpcMisses = nullptr, *e1Upd = nullptr, *e1Skip = nullptr;
    volatile long *w6Waits = nullptr, *w6Sleeps = nullptr;
    volatile long long* w6Ticks = nullptr;
    volatile long* tsInDispUs = nullptr;  // TS: input -> display median (us), -1 = no data yet
    const char* (*gpuStatus)(char* buf, size_t n) = nullptr;  // cached gpuopt status line (dllmain refreshes it)
    volatile long *gfWaits = nullptr, *gfFallbacks = nullptr;  // GF counters
    volatile long long* gfTicks = nullptr;
    volatile long long* wgSkipped = nullptr;      // WG skipped wakes
    volatile uint32_t* tgCap = nullptr;           // TG limiter cap (0 = stock)
    volatile long* tgState = nullptr;             // TG state (0 off, 1 governing, 2 refused: L1, 3 VRR not armed, 4 idle)
    volatile long* dsWaits = nullptr;             // DS timer sleeps
    const char* (*gpStatus)(char* buf, size_t n) = nullptr;  // GP profiler: frame ms + top 5 passes (empty = off)
    volatile uint8_t* autoContinue = nullptr;     // autocont.cpp live switch (1 = skip the post-load tip page's press); nullptr = not installed
    long (*autoContinueCount)() = nullptr;        // times the tip page's confirm check was answered by the switch
    // Outfits tab (menu/outfits.h)
    bool (*onlineNow)() = nullptr;                // online / co-op session now (VRR online guard's detector; fault = true)
    int (*playerNow)() = nullptr;                 // 1 local player loaded, 0 none, -1 can't tell
    int (*findSig)(const char* sig, uint8_t** first) = nullptr;  // matches of a signature in Nioh3.exe code (2 = 2+)
    bool (*gameTick)(void (*fn)()) = nullptr;     // run fn once per game frame on the game thread (installs on first call; gametick.h)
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
// human #156704 [Menu] HideOverlaysInGameMenus (default 1): true while a game menu is open (the GameMenuRepeatGate bit 0 signal:
// menu getters, time stop or player control off) and the mod menu is closed; the mod's overlays (FPS, controller, input display,
// Training frame / style / negative-Ki meters, Boss Rematch soul core HUD) hide then. Export Nioh3EngineFix_OverlayHide.
bool OverlaysHiddenForGameMenu();
int GameMenuRepeatGate();  // bit0 hold-repeat gate on, bit1 game control-off reason active (#137478), bit2 left stick centred for the game (#140978)
// Raw right-stick axes (-32768..32767) and timestamp (GetTickCount64 ms) from the last pad poll (lock-free, read-only).
void LastRightStick(int* rx, int* ry, uint64_t* atMs);
void ReleaseFreeze();  // gives back the menu's game-time stop request (DLL unload)
// "F10 / Esc x3 / Start x3": all ways to open the menu (startup popup, pause hint)
const char* OpenHint();

// ---- remote control (vpad.cpp pipe thread, 1.7.37): get (set = 0) or set one item by key, executed on the Present thread
// exactly like a menu press (same 'MENU: <label> -> <value>' log line). Keys: the item's tech id without parentheses / spaces
// (GF W6 MQ PP B VRR W3 R1 L1 F1 WK GPU R2a AutoContinueLoad PauseHint WorkerCap ...), the [Patches] ini key of an experimental
// item (WakeStats), or FPS / FrameTime / Speed. Bool items take 0/1, R1 0-16, maxlatency 0-3, PauseHint 0-2. Frame generation
// and Save are not remote. Returns 0 ok (reply = "<label> = <value>"), < 0 error (reply says why).
int Remote(const char* key, int set, int value, char* reply, size_t n, unsigned timeoutMs);
// Raw HUD widget mask on Present thread: comma-separated 0..255, "none" to clear, nullptr to query.
int RemoteHudIds(const char* ids, char* reply, size_t n, unsigned timeoutMs);
// vpad.cpp: filter for the game's 256-byte DirectInput keyboard reads, called before the menu looks at them (true = report
// success to the game). Set before osd::Start.
void SetKeyFilter(bool (*filter)(uint8_t* keys, bool readOk));
// UO #14 vpad.cpp: true when the game's last read of that device carried virtual input (dev 0 = pad slot idx, 1 = keyboard);
// such reads still drive the menu but never switch the input modality. Set before osd::Start.
void SetInputVirtual(bool (*query)(int dev, unsigned idx));
// UO #14: 0 = pad, 1 = keyboard - the device of the player's last trusted press (menu.cpp ModalityToKey / ModalityToPad)
int InputModality();

// ---- W3 hookPeek (game's message thread): swallow the menu key (keeps Windows from entering the F10 system-menu
// mode) and, while the menu is open, the navigation keys. Only WM_KEY*/WM_SYSKEY* are looked at.
bool SwallowMessage(const tagMSG* m);

// HV log (#165609): vendor / product ids of the connected HID joysticks / gamepads (raw input), at most cap; returns the count.
int ConnectedPads(uint16_t* vid, uint16_t* pid, int cap);

}  // namespace menu
