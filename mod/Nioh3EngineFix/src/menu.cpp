// menu.cpp - in-game mod menu of Nioh3EngineFix (see menu.h and notes\osd-design.md section 10).
//
// Input
//   * Controller: the game reads its pads through XInputGetState in its import table (XINPUT1_4 ordinal 2, IAT slot
//     0x38E2C50 on v2.02, called by the [App]InputUpdateWorker thread every logic frame - notes\input-thread.md).
//     We swap that IAT slot for HkXInputGetState, which calls the previous pointer (so the Steam overlay's inline hook
//     inside xinput stays in the chain), records button edges for the menu and detects the open gesture (default:
//     hold Start 5 s). While the menu is open, and afterwards until every button is released, the game gets a neutral
//     pad. A short Start press reaches the game untouched.
//   * Keyboard: the game reads it with IDirectInputDevice8::GetDeviceState(256). We patch slot 9 of the shared
//     DirectInput device vtables (A and W) of the system dinput8.dll: the menu key (default F10) is always hidden from
//     the game, the navigation keys only while the menu is open (and until released after closing). The W3 message
//     hook additionally drops WM_KEYDOWN/WM_SYSKEYDOWN of the menu key, so Windows never enters the F10 menu mode.
//   * Fallback: whatever could not be hooked is polled from the Present hook (xinput1_4 / 1_3 / 9_1_0 loaded
//     dynamically, GetAsyncKeyState); the game then also sees the presses (logged).
// Drawing and every state change run on the Present-hook thread (osd.cpp calls OnPresent + Draw under its lock).

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../../controller_features.h"
#include "patch_defaults.h"
#include "gamerva.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "extraperf.h"
#include "gpuopt.h"
#include "vrs_menu.h"
#include "extraperf_menu.h"
#include "inputlog.h"
#include "menu.h"
#include "menu_mode.h"
#include "updatecheck.h"
#include "savefiles.h"
#include "../../settings/store.h"
#include "../../menu_navigation.h"
#include "osd.h"
#include "crashreport.h"
#include "reportsend.h"
#include "crashupload.h"
#include "menu_style.h"
#include "help_wrap.h"
#include "menurepeat.h"
#include "pad_family.h"
#include "padcard.h"
#include "btnstyle_migrate.h"
#include "padviz.h"
static_assert(padcard::kDeadL == XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE && padcard::kDeadR == XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE,
              "padcard drift deadzones must match XInput");  // #106253
#include "paddebug.h"
#include "inputhist.h"
#include "hudhide.h"
#include "../../rematch_menu_bridge.h"
#include "../../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off
#include "psoswap.h"    // #194017 [Look] color filter
#include "colorgrade.h"
#include "fwarp.h"

namespace menu {
// Tests set this to 0 or 1. The game leaves it at -1, which asks whether Nioh3CamKiProbe.asi is loaded.
int g_camProbePresentForTest = -1;
namespace {
#include "menu_rematch_host.h"

using LogFn = void (*)(const char*, ...);
LogFn g_log = nullptr;
#define MLOG(...)                               \
    do {                                        \
        if (g_log) g_log("MENU: " __VA_ARGS__); \
    } while (0)

// ---- engine (v2.02 only): stop flags G+0x588..0x58D (FrameDtSetup zeroes game time when 0x58B or 0x58C is set) ----
constexpr uint32_t kRvaFrameMgrPtr = 0x4759910;  // G
constexpr uint32_t kOffStopFlags = 0x590;        // 6 latched bytes (DLC2 +8: 590..595)
constexpr uint32_t kOffFrameCounter = 0x618;
// "a game menu is open" (1.7.13): the two getters ApplyGraphicsSettings (0x39A39C) ORs into the FG pause flag S+0x2055.
// 0x5A37D4: [g_45C84A8+0x170] screen object, vfunc 0x100 && vfunc 0x48; 0xD63C0: tail-jumps to vfunc 8 of [0x4758BA0].
constexpr uint32_t kRvaMenuA = 0x5A37D4, kRvaMenuB = 0xD63C0;
// #137478: the game's player control-off manager (notes/fight-transition-control-read.md). Player::SetControlOff loads it at
// 0x23AB184 (`48 8B 0D rel32`, then `B2 48` = reason 0x48); manager+0x34 = OR of the masks of every active control-off reason
// (menus that take the pad from the player: shrine, blacksmith, ... set one even where game time keeps running).
constexpr uint32_t kRvaCtlMgrPtr = 0x45BBD58, kRvaCtlOffWrap = 0x23AB184;
constexpr uint32_t kOffCtlAggregate = 0x34, kOffCtlReason = 0x30, kOffCtlPrimary = 0x18, kOffCtlCount = 0x20;
const uint8_t kCtlOffWrap[] = {0x48, 0x8B, 0x0D, 0x0D, 0x1C, 0x2C, 0x02, 0xB2, 0x0C, 0x84, 0xC0};  // DLC2 known build (rel32 = 48ED858)
const uint8_t kMenuABytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x05, 0x5F, 0x32, 0x1E, 0x04, 0x48, 0x8B, 0x98, 0x90, 0x01,
                               0x00, 0x00, 0x48, 0x85, 0xDB, 0x74, 0x1D, 0x48, 0x8B, 0x03, 0x48, 0x8B, 0xCB, 0xFF, 0x90, 0x00, 0x01, 0x00,
                               0x00, 0x84, 0xC0, 0x74, 0x0D, 0x48, 0x8B, 0x03, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x48, 0x84, 0xC0, 0x75, 0x08,
                               0x32, 0xC0, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3, 0xB0, 0x01, 0xEB, 0xF6};
const uint8_t kMenuBBytes[] = {0x48, 0x8B, 0x0D, 0xA9, 0x33, 0xE5, 0x04, 0x48, 0x85, 0xC9, 0x74, 0x07,
                               0x48, 0x8B, 0x01, 0x48, 0xFF, 0x60, 0x08, 0x32, 0xC0, 0xC3};
constexpr uint32_t kRvaXInputIat = 0x38E2C50;    // XINPUT1_4 ordinal 2 (XInputGetState) on v2.02

// ---- configuration ([Menu]) ------------------------------------------------------------------------------------------
struct KeyDef {
    const char* name;
    UINT vk;
    uint8_t dik;
};
const KeyDef kKeys[] = {
    {"F1", VK_F1, 0x3B},  {"F2", VK_F2, 0x3C},   {"F3", VK_F3, 0x3D},         {"F4", VK_F4, 0x3E},
    {"F5", VK_F5, 0x3F},  {"F6", VK_F6, 0x40},   {"F7", VK_F7, 0x41},         {"F8", VK_F8, 0x42},
    {"F9", VK_F9, 0x43},  {"F10", VK_F10, 0x44}, {"F11", VK_F11, 0x57},       {"F12", VK_F12, 0x58},
    {"Insert", VK_INSERT, 0xD2}, {"Home", VK_HOME, 0xC7}, {"End", VK_END, 0xCF}, {"PageUp", VK_PRIOR, 0xC9},
    {"PageDown", VK_NEXT, 0xD1}, {"Pause", VK_PAUSE, 0xC5}, {"ScrollLock", VK_SCROLL, 0x46},
};

struct Cfg {
    int enabled = 1;
    int layout = 1;  // 1 grouped pages, 0 original flat layout (automation compatibility)
    UINT vk = VK_F10;
    uint8_t dik = 0x44;
    char keyName[16] = "F10";
    uint32_t holdMask = XINPUT_GAMEPAD_START;
    char holdName[48] = "Start";
    int holdMs = 5000;  // 0 = press the button combo (no hold)
    int gesture = 1;    // [Menu] Gesture: 1 TripleTap (default), 0 Hold
    int tapWindowMs = 900;
    int tapGapMs = 300;
    int swallowTaps = 1;
    float scale = 0;    // 0 = auto
    int pauseHint = 2;  // [Menu] PauseHint: 2 always, 1 while a game menu is open, 0 off
    uint8_t pauseMask = 0x18;  // bit i = G+0x588+i; default 58B + 58C (the two flags that stop game time)
    int pauseSrc = 2;          // [Menu] PauseHintSource: 0 Menu (the game's own "menu open" signal), 1 StopFlags (G+58B/58C), 2 Both
    int freezeGame = 1;        // [Menu] FreezeGame: request the 58B stop flag (game time stops) while the mod menu is open
    int gmRepeat = 1;          // [Menu] GameMenuRepeat: held D-pad / bumpers repeat, a held left stick pulses the D-pad (#138311; triggers untouched, #137566) in the game's own menus (#137069); the left stick is centred for the game while a time-running game menu is open (#140978)
    int ovMenuHide = 1;        // human #156704 [Menu] HideOverlaysInGameMenus: mod overlays hide while a game menu is open
    int gmRepeatSpeed = 1;     // [Menu] GameMenuRepeatSpeed: 0 Slow, 1 Normal (= mod menu 400 / 90 ms), 2 Fast
    uint8_t escDik = 0x01;     // [Menu] KeyTripleTap = Escape: press Escape 3x to open the menu (0 = off)
};
Cfg g_cfg;
Host g_host;
std::wstring g_ini;
bool g_configured = false;
volatile LONG g_disabled = 0;

// ---- shared input state (input thread <-> Present thread) -------------------------------------------------------------
enum : uint32_t { N_UP = 1, N_DOWN = 2, N_LEFT = 4, N_RIGHT = 8, N_OK = 16, N_BACK = 32, N_PAGEUP = 64, N_PAGEDOWN = 128, N_CLOSE = 256, N_HOME = 512,
                  N_TAB_PREV = 1024, N_TAB_NEXT = 2048, N_X = 4096 };  // N_X: pad X, only the Report box key grid reads it  // #44232: pad bumpers switch tabs; keyboard PgUp / PgDn still jump rows
// pad raw bits: wButtons | stick directions | triggers
constexpr uint32_t B_SU = 1u << 16, B_SD = 1u << 17, B_SL = 1u << 18, B_SR = 1u << 19, B_LT = 1u << 20,
                   B_RT = 1u << 21, B_STICKS = B_SU | B_SD | B_SL | B_SR;
// keyboard bits
enum : uint32_t { K_TOGGLE = 1, K_UP = 2, K_DOWN = 4, K_LEFT = 8, K_RIGHT = 16, K_ENTER = 32, K_NPENTER = 64, K_ESC = 128, K_BACKSP = 256, K_PAGEUP = 512, K_PAGEDOWN = 1024 };
constexpr uint32_t K_NAV = K_UP | K_DOWN | K_LEFT | K_RIGHT | K_ENTER | K_NPENTER | K_ESC | K_BACKSP | K_PAGEUP | K_PAGEDOWN;
struct NavKey {
    uint32_t bit;
    UINT vk;
    uint8_t dik;
};
const NavKey kNavKeys[] = {{K_UP, VK_UP, 0xC8},       {K_DOWN, VK_DOWN, 0xD0},     {K_LEFT, VK_LEFT, 0xCB},
                           {K_RIGHT, VK_RIGHT, 0xCD}, {K_ENTER, VK_RETURN, 0x1C},  {K_NPENTER, VK_RETURN, 0x9C},
                           {K_ESC, VK_ESCAPE, 0x01},  {K_BACKSP, VK_BACK, 0x0E},
                           {K_PAGEUP, VK_PRIOR, 0xC9}, {K_PAGEDOWN, VK_NEXT, 0xD1}};

volatile LONG g_open = 0;
volatile ULONGLONG g_openedTick = 0;  // GH #228: GetTickCount64 when Open() ran
// GH #238: the mod menu stops game time only while FreezeGame holds the 58B request (a Training fight, BossPauseAllowed); anywhere
// else the game keeps running with the menu open (report #238: menu open 438 s, 917 AI lines of a live fight after it). The
// Report box therefore dates its AI and perf windows from the moment game time last ran: the freeze start while it is held,
// else the moment the box opened.
volatile ULONGLONG g_stopTick = 0;          // GetTickCount64 when this menu's freeze took game time; 0 = game time running
volatile ULONGLONG g_reportAnchorTick = 0;  // GetTickCount64 the Report window ends at (set when the box opens); 0 = none yet
void SyncFreeze();  // holds / releases the 58B stop request so it follows g_open (defined with the engine reads)
volatile LONG g_pressed = 0;          // N_* edges collected while open, consumed by OnPresent
volatile LONG g_padPressed = 0;       // the controller part of g_pressed (Report box: pad -> key grid / Steam keyboard)
volatile LONG g_rbOn = 0;             // mirror of rbox::g_on for the input feeds (defined before the box code)
volatile LONG g_rbKeyMsg = 0;         // a key message reached SwallowMessage this session (keyboard text works)
// #106087: key-down edges seen by the game's message hook (SwallowMessage), latched until the next KeyFeed. A tap shorter than the
// gap between two keyboard reads (Ally: taps under ~100 ms) is up again at both reads and would be lost; KeyFeed counts a latched
// edge as a press only when the key is neither down now nor was down at the previous read (else the read's own edge counts it).
// Guard against a late-pumped message: a latched edge older than the last read that saw that key down was already counted there.
volatile LONG g_keyMsgEdge = 0;
volatile LONG g_keyMsgAt[16] = {};    // message time (GetTickCount ms) of the latest key-down per K_* bit
uint32_t g_keySeenDownAt[16] = {};    // KeyFeed: low 32 bits of the time of the last read with that key down (KeyFeed thread only)
inline int KeyBitIndex(uint32_t bit) { unsigned long i = 0; _BitScanForward(&i, bit); return (int)(i & 15); }
inline uint32_t KeyBitForVk(UINT vk, bool extended) {  // the K_* bit of a virtual key (0 = not a menu key)
    if (g_cfg.vk && vk == g_cfg.vk) return K_TOGGLE;
    if (vk == VK_RETURN) return extended ? K_NPENTER : K_ENTER;
    for (const NavKey& k : kNavKeys)
        if (k.vk == vk) return k.bit;
    return 0;
}
// UO #14 / #159254: injected keyboard input (SendInput / keybd_event: a harness, a macro tool, a remote desktop script) reaches
// DirectInput and GetAsyncKeyState exactly like the player's own keys. The low-level keyboard hook (InjectWatchThread, below)
// sees the LLKHF_INJECTED flag of every key-down and records it here per K_* bit: bit set = that key's latest key-down was
// injected. KeyFeed lets such a press drive the menu as before, but it never switches the input modality.
volatile LONG g_keyInjected = 0;
volatile LONG g_injLogged = 0;  // one 'injected keyboard input' log line per session
inline void NoteKeyDown(UINT vk, bool extended, bool injected) {
    const uint32_t bit = KeyBitForVk(vk, extended);
    if (!bit) return;
    if (injected) InterlockedOr(&g_keyInjected, (LONG)bit);
    else InterlockedAnd(&g_keyInjected, ~(LONG)bit);
}
inline void LatchKeyMsg(UINT msg, WPARAM wp, LPARAM lp, DWORD time) {
    if (msg != WM_KEYDOWN && msg != WM_SYSKEYDOWN) return;
    if (lp & (1LL << 30)) return;  // auto-repeat: the key was already down
    const uint32_t bit = KeyBitForVk((UINT)wp, (lp & (1LL << 24)) != 0);
    if (!bit) return;
    InterlockedExchange(&g_keyMsgAt[KeyBitIndex(bit)], (LONG)time);
    InterlockedOr(&g_keyMsgEdge, (LONG)bit);
}
bool g_okFromPad = false;             // the A / Enter being handled now came from a controller
volatile LONG g_toggleReq = 0;
volatile LONG64 g_toggleAt = 0;
volatile LONG g_toggleSrc = 0;        // 1 key, 2 pad
volatile LONG64 g_lastPresent = 0;    // last OnPresent (GetTickCount64): the overlay is alive
// #9324 Nioh3EngineFix_MaskGameButtons(mask, ms): these pad buttons are hidden from the GAME (not from our menus) until the lease ends.
// Nioh3Training renews it every frame while the player stands near its Return gate (the native clear gadget's interact would open
// the game's own "This will end the mission" prompt, whose Yes exits the game outside a real mission).
volatile LONG g_gameMask = 0; volatile LONG64 g_gameMaskUntil = 0;
volatile LONG g_extCloseReq = 0;      // #13796 Nioh3EngineFix_MenuClose: an add-on asks to close the menu (native box at the Return object)
volatile LONG64 g_lastPadFeed = 0;    // the game called XInputGetState (any slot)
volatile LONG64 g_lastKeyFeed = 0;    // the game read the keyboard successfully
volatile LONG g_padHeld[4] = {};
volatile LONG64 g_padHeldAt[4] = {};
volatile LONG g_keyHeld = 0;
volatile LONG64 g_keyHeldAt = 0;
volatile LONG g_keyLatch = 0;         // nav keys kept hidden from the game until released
volatile LONG g_pauseReason = 0;      // 0 none, 1 game menu open, 2 game paused (stop flags), 3 loading (58A)
volatile LONG64 g_holdSince = 0;      // the open gesture is being held since (0 = not)
volatile LONG64 g_holdSeen = 0;

struct PadSlot {
    uint32_t prev = 0;
    ULONGLONG holdStart = 0;
    bool holdFired = false;
    // triple-tap gesture
    int nTaps = 0;
    ULONGLONG tap0 = 0, lastTap = 0, synthUntil = 0;
    bool passHold = false;  // the press turned out to be a hold: the game sees it from now on
    volatile bool latch = false;  // keep the pad neutral for the game until every button is released
    WORD maskHeld = 0;            // #9909: buttons masked by MaskGameButtons that are still held: stay hidden after the lease until released
    uint32_t modalSnap = 0;       // UO #14: bits held when the input modality switched to keyboard; inert for the menu until released
};
PadSlot g_pad[4];
menurepeat::State g_mrep[4];       // #137071 hold-to-repeat in game menus (pad input thread only)
menurepeat::StickState g_mstk[4];  // #138311 left stick = D-pad in game menus (pad input thread only)
volatile LONG g_mstkLogged = 0;
volatile LONG g_ovMenuGate = 0;  // #156832: overlay hide gate = game menu signal or control-off bit 0 only (no stop flags: the Training Practice freeze stops game time too)
volatile LONG g_gameMenuOpen = 0;  // PauseDetect (Present thread): a game menu is open (menu signal or pause stop flags)
volatile LONG g_gameMenuLive = 0;   // #192 PauseDetect: a game menu still holds the pad at this poll (StickPulseGate): left stick D-pad pulses only then
volatile LONG g_gameMenuStick = 0;  // #140978 PauseDetect: the game menu signal is on and game time runs (the player could walk): centre the left stick
volatile LONG g_mstkBlockLogged = 0;
volatile LONG g_mrepLogged = 0;
// UO open #14: input modality = the device the player is using (pad / keyboard), for the menu and overlays (#9's glyph / keycap
// hints follow InputModality()). It switches only on TRUSTED input: a press edge from the player's own device, never VPad's
// scripted pad or keys (they ride on the game's reads; vpad.cpp InputVirtual tells which read carried them). They still drive
// the menu, they just never flip the modality. At the switch to keyboard every pad button / stick direction / trigger held right
// then is snapshotted into PadSlot::modalSnap, a release latch like PadSlot::latch: those bits give no menu press, repeat or
// held state until each one is released, so going back to the pad never fires a phantom A / Down from a button merely still held.
enum : LONG { MOD_PAD = 0, MOD_KEY = 1 };
volatile LONG g_modality = MOD_PAD;
volatile LONG g_modalitySwitches = 0;
bool (*volatile g_inputVirtual)(int dev, unsigned idx) = nullptr;  // vpad.cpp: dev 0 = pad slot idx, 1 = keyboard
volatile LONG g_virtLogged = 0;    // #105941: one 'VPad input: modality locked' line per session
volatile LONG g_modalityLogged = 0; // #105941: flip log lines written (capped; flips need a real device change, so they are rare)
bool InputTrusted(int dev, unsigned idx, bool own) {  // own polls read the hardware directly (VPad is only in the game's import)
    auto f = g_inputVirtual;
    if (own || !f || !f(dev, idx)) return true;
    if (!InterlockedExchange(&g_virtLogged, 1))
        MLOG("VPad input: modality locked - virtual %s%u drives the menu but never switches input modality", dev ? "keyboard" : "pad slot ", dev ? 0u : idx);
    return false;
}
const char* KeyBitName(uint32_t k) {  // first pressed menu key, for the modality log
    static const struct { uint32_t bit; const char* name; } kN[] = {{K_TOGGLE, "menu key"}, {K_ESC, "Esc"}, {K_UP, "Up"}, {K_DOWN, "Down"},
        {K_LEFT, "Left"}, {K_RIGHT, "Right"}, {K_ENTER, "Enter"}, {K_NPENTER, "Num Enter"}, {K_BACKSP, "Backspace"}, {K_PAGEUP, "PgUp"},
        {K_PAGEDOWN, "PgDn"}};
    for (const auto& n : kN)
        if (k & n.bit) return n.name;
    return "key";
}
bool ModalityLogSlot() {  // true while under the cap; the line at the cap says the rest are not logged
    const LONG n = InterlockedIncrement(&g_modalityLogged);
    if (n == 200) MLOG("input modality: 200 switches logged, further switches are not logged this session");
    return n < 200;
}
// #105887: KeyFeed (DirectInput thread / Present own poll) and PadFeed (XInput thread / Present own poll) may run on different
// threads. g_modalLock serialises the snapshot here against PadFeed's prev / modalSnap read-modify-write, so a release is never
// lost and the snapshot never reads a half-updated slot. Held for a few bit ops only; no calls, no C++ objects (PadFeed is __try).
SRWLOCK g_modalLock = SRWLOCK_INIT;
void ModalityToKey(uint32_t keys, bool own) {
    if (g_modality == MOD_KEY) return;
    AcquireSRWLockExclusive(&g_modalLock);
    const bool sw = g_modality != MOD_KEY;  // re-check under the lock: two key threads snapshot once
    if (sw) {
        for (PadSlot& s : g_pad) s.modalSnap = s.prev;  // snapshot once, at the switch; a later key press does not widen it
        InterlockedExchange(&g_modality, MOD_KEY);
    }
    ReleaseSRWLockExclusive(&g_modalLock);
    if (!sw) return;
    InterlockedIncrement(&g_modalitySwitches);
    if (ModalityLogSlot()) MLOG("input modality pad->key (%s, %s)", KeyBitName(keys), own ? "own keyboard poll" : "game keyboard read");
}
void ModalityToPad(DWORD idx, uint32_t bits, bool own) {
    if (InterlockedExchange(&g_modality, MOD_PAD) == MOD_PAD) return;  // exchange: two pad threads flip (and log) once
    InterlockedIncrement(&g_modalitySwitches);
    if (ModalityLogSlot()) MLOG("input modality key->pad (pad slot %lu, buttons %06X, %s)", idx, bits, own ? "own pad poll" : "game pad read");
}
uint32_t g_keyPrev = 0;
// Escape triple-tap (same logic as the pad's Start gesture; DirectInput keyboard state is the only path the game reads Escape through)
int g_escTaps = 0;
ULONGLONG g_escTap0 = 0, g_escLast = 0, g_escSynth = 0;
ULONGLONG g_escMuteUntil = 0;  // after Escape closed the menu: the rest of a triple tap stays with the mod (never reaches the game)
bool g_escPass = false, g_escPrevDown = false;

ULONGLONG Now() { return GetTickCount64(); }
bool Alive(ULONGLONG t, ULONGLONG ms) { return t - (ULONGLONG)g_lastPresent < ms; }

uint32_t PadNav(uint32_t raw) {
    uint32_t n = 0;
    if (raw & (XINPUT_GAMEPAD_DPAD_UP | B_SU)) n |= N_UP;
    if (raw & (XINPUT_GAMEPAD_DPAD_DOWN | B_SD)) n |= N_DOWN;
    if (raw & (XINPUT_GAMEPAD_DPAD_LEFT | B_SL)) n |= N_LEFT;
    if (raw & (XINPUT_GAMEPAD_DPAD_RIGHT | B_SR)) n |= N_RIGHT;
    if (raw & XINPUT_GAMEPAD_A) n |= N_OK;
    if (raw & XINPUT_GAMEPAD_B) n |= N_BACK;
    if (raw & XINPUT_GAMEPAD_Y) n |= N_CLOSE;
    if (raw & XINPUT_GAMEPAD_BACK) n |= N_HOME;  // user #44181: View / Create returns to the first page; Start no longer does
    if (raw & XINPUT_GAMEPAD_LEFT_SHOULDER) n |= N_TAB_PREV;
    if (raw & XINPUT_GAMEPAD_RIGHT_SHOULDER) n |= N_TAB_NEXT;
    if (raw & XINPUT_GAMEPAD_X) n |= N_X;
    return n;
}
uint32_t KeyNav(uint32_t k) {
    uint32_t n = 0;
    if (k & K_UP) n |= N_UP;
    if (k & K_DOWN) n |= N_DOWN;
    if (k & K_LEFT) n |= N_LEFT;
    if (k & K_RIGHT) n |= N_RIGHT;
    if (k & (K_ENTER | K_NPENTER)) n |= N_OK;
    if (k & (K_ESC | K_BACKSP)) n |= N_BACK;
    if (k & K_PAGEUP) n |= N_PAGEUP;
    if (k & K_PAGEDOWN) n |= N_PAGEDOWN;
    return n;
}

void Request(ULONGLONG t, LONG src) {
    for (PadSlot& s : g_pad) s.latch = true;
    g_toggleAt = (LONG64)t;
    g_toggleSrc = src;
    InterlockedExchange(&g_toggleReq, 1);
}

void ForceCloseIfDead(ULONGLONG t) {
    if (g_open && !Alive(t, 1500) && InterlockedExchange(&g_open, 0))
        MLOG("closed: the overlay stopped presenting for 1.5 s - game input passes through again");
    SyncFreeze();
}

// ---- pad feed (game input thread via the IAT hook; Present thread for own polling) ------------------------------------
// No C++ objects with destructors here: called inside __try.
volatile LONG g_lastStickRx = 0, g_lastStickRy = 0;
volatile LONG64 g_lastStickMs = 0;
void PadFeed(DWORD idx, XINPUT_STATE* st, bool own) {
    const ULONGLONG t = Now();
    PadSlot& s = g_pad[idx];
    XINPUT_GAMEPAD& g = st->Gamepad;
    InterlockedExchange(&g_lastStickRx, (LONG)g.sThumbRX);
    InterlockedExchange(&g_lastStickRy, (LONG)g.sThumbRY);
    InterlockedExchange64(&g_lastStickMs, (LONG64)t);
    padviz::Feed((int)idx, g.wButtons, g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY, g.bLeftTrigger, g.bRightTrigger, t);  // raw, before any masking
    padcard::Feed(idx, g.wButtons, g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY, t);  // UO #8 status card, raw, read-only
    paddebug::Record(idx, st->dwPacketNumber, g.wButtons, g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY, g.bLeftTrigger, g.bRightTrigger, own, t);  // #97485 raw, read-only
    inputlog::ObservePad((int)idx, g.wButtons, g.bLeftTrigger, g.bRightTrigger, g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY);
    const uint32_t prev = s.prev;
    uint32_t raw = g.wButtons;
    if (g.sThumbLY > ((prev & B_SU) ? 12000 : 20000)) raw |= B_SU;  // hysteresis: no edge flicker at the threshold
    if (g.sThumbLY < -((prev & B_SD) ? 12000 : 20000)) raw |= B_SD;
    if (g.sThumbLX < -((prev & B_SL) ? 12000 : 20000)) raw |= B_SL;
    if (g.sThumbLX > ((prev & B_SR) ? 12000 : 20000)) raw |= B_SR;
    if (g.bLeftTrigger > 30) raw |= B_LT;
    if (g.bRightTrigger > 30) raw |= B_RT;
    AcquireSRWLockExclusive(&g_modalLock);         // #105887: vs ModalityToKey on the keyboard thread
    s.prev = raw;
    s.modalSnap &= raw;                            // UO #14: a released snapshot bit is live again
    const uint32_t live = raw & ~s.modalSnap;      // what the menu may act on (gestures and the game side still see raw)
    ReleaseSRWLockExclusive(&g_modalLock);
    const uint32_t pressed = live & ~prev;
    g_padHeld[idx] = (LONG)live;
    if (pressed && InputTrusted(0, idx, own)) ModalityToPad(idx, pressed, own);
    g_padHeldAt[idx] = (LONG64)t;
    if(g_coverToken.load()) {
        if((pressed & XINPUT_GAMEPAD_B)!=0){CancelCoverInput();if(!own)g.wButtons&=~XINPUT_GAMEPAD_B;}
        const bool cov = !own && CoverCaptures(t); if (!own) paddebug::RecordBlock(cov ? paddebug::kMenuOpen : 0u);
        if(cov){memset(&g,0,sizeof(g));st->dwPacketNumber+=0x40000000u;}
        else if(!own && t<g_coverCancelUntil.load())g.wButtons&=~XINPUT_GAMEPAD_B;
        return; // cover cancellation/staleness must not leave normal menu latches capturing
    }

    if (g_disabled) { if (!own) paddebug::RecordBlock(0u); return; }  // #97559: a disabled menu hides nothing; clear stale bits
    ForceCloseIfDead(t);
    const bool alive = Alive(t, 1000);
    // open/close gesture
    const uint32_t hm = g_cfg.holdMask;
    bool tapModified = false;
    if (g_open && (hm & (XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_BACK))) {
        // While open, Start/Options does nothing: never the open gesture, and Home is View / Create now (#44181).
        s.nTaps = 0; s.tap0 = s.lastTap = s.synthUntil = 0;
        s.holdStart = 0; s.holdFired = false; s.passHold = false;
        g_holdSince = 0;
    } else if (hm && g_cfg.gesture == 1) {
        const bool down = (raw & hm) == hm, wasDown = (prev & hm) == hm;
        if (s.nTaps && t - s.lastTap >= (ULONGLONG)g_cfg.tapGapMs) {  // no further press in time: decide what the game sees
            if (down && wasDown && s.nTaps == 1) s.passHold = true;       // still held: a real hold, the game gets it now
            else if (!g_open && g_cfg.swallowTaps) s.synthUntil = t + 120;  // finished tap(s): replay one tap
            s.nTaps = 0;
        }
        if (!down) s.passHold = false;
        if (down && !wasDown) {
            if (s.nTaps && t - s.tap0 > (ULONGLONG)g_cfg.tapWindowMs) s.nTaps = 0;
            if (s.nTaps == 0) s.tap0 = t;
            ++s.nTaps;
            s.lastTap = t;
            s.synthUntil = 0;
            if (s.nTaps >= 3) {
                s.nTaps = 0;
                if (alive) Request(t, 2);
                else s.passHold = true;
            }
        }
        if (!own && g_cfg.swallowTaps && down && !s.passHold && s.nTaps) {
            g.wButtons &= (WORD)~hm;
            tapModified = true;
        } else if (!own && t < s.synthUntil && !down) {
            g.wButtons |= (WORD)hm;
            tapModified = true;
        }
    } else if (hm) {
        if ((raw & hm) == hm) {
            if (g_cfg.holdMs <= 0) {
                if ((pressed & hm) && alive) Request(t, 2);
            } else {
                if (!s.holdStart) {
                    s.holdStart = t;
                    s.holdFired = false;
                }
                if (!s.holdFired && alive) {
                    g_holdSince = (LONG64)s.holdStart;
                    g_holdSeen = (LONG64)t;
                    if (t - s.holdStart >= (ULONGLONG)g_cfg.holdMs) {
                        s.holdFired = true;
                        g_holdSince = 0;
                        Request(t, 2);
                    }
                }
            }
        } else {
            if (s.holdStart && !s.holdFired) g_holdSince = 0;
            s.holdStart = 0;
            s.holdFired = false;
        }
    }
    if(!own && t<g_coverCancelUntil.load())g.wButtons&=~XINPUT_GAMEPAD_B;
    if (g_open) { InterlockedOr(&g_pressed, (LONG)PadNav(pressed)); InterlockedOr(&g_padPressed, (LONG)PadNav(pressed)); }
    if (own) return;
    uint32_t dbgBlock = tapModified ? (uint32_t)paddebug::kTapSwallow : 0u;  // #97485
    if (tapModified) st->dwPacketNumber += 0x40000000u;
    {   // #9324 lease; #9909: a masked button held when the lease ends stays hidden until released (unmasking a held A = a fresh press for the game)
        WORD mk;
        if (g_gameMask && t < (ULONGLONG)g_gameMaskUntil) { mk = (WORD)g_gameMask; s.maskHeld = (WORD)(g.wButtons & mk); }
        else { s.maskHeld = (WORD)(s.maskHeld & g.wButtons); mk = s.maskHeld; }
        if (mk && (g.wButtons & mk)) { g.wButtons &= (WORD)~mk; st->dwPacketNumber += 0x40000000u; dbgBlock |= paddebug::kMaskLease; }
    }
    {   // #137071: hold-to-repeat in the game's own menus (menurepeat.h); never while the mod menu or a latch owns the pad
        const bool act = g_cfg.gmRepeat && g_gameMenuOpen && !g_open && !s.latch;
        const uint32_t rel = menurepeat::Step(g_mrep[idx], raw, act, t, g_cfg.gmRepeatSpeed);
        if (rel) {
            g.wButtons &= (WORD)~(rel & 0xFFFFu);
            if (rel & menurepeat::kLT) g.bLeftTrigger = 0;
            if (rel & menurepeat::kRT) g.bRightTrigger = 0;
            if (rel & (menurepeat::kSU | menurepeat::kSD)) g.sThumbLY = 0;
            if (rel & (menurepeat::kSL | menurepeat::kSR)) g.sThumbLX = 0;
            st->dwPacketNumber += 0x40000000u;
            if (g_mrep[idx].repeats == 1 && !InterlockedExchange(&g_mrepLogged, 1))
                MLOG("game menu hold-repeat: first repeat (pad %lu, bits %06X, speed %s)", idx, rel, menurepeat::SpeedName(g_cfg.gmRepeatSpeed));
        }
        // #138311: a held left stick direction pulses the matching D-pad button (the stick itself: #140978 below)
        // #192: only while a game menu still holds the pad at this poll (not in the gate's 150 ms tail, not after the game's
        // input-block list empties: the field reads the pad again then, ~0.5 s before the menu signal drops)
        const uint32_t dp = menurepeat::StickPulseGate(
            menurepeat::StickStep(g_mstk[idx], menurepeat::StickDominant(raw, g.sThumbLX, g.sThumbLY),
                                  raw & (menurepeat::kDUp | menurepeat::kDDown | menurepeat::kDLeft | menurepeat::kDRight), act, t, g_cfg.gmRepeatSpeed),
            g_gameMenuLive != 0);
        if (dp) {
            g.wButtons |= (WORD)dp;
            st->dwPacketNumber += 0x40000000u;
            if (g_mstk[idx].pulses == 1 && !InterlockedExchange(&g_mstkLogged, 1))
                MLOG("game menu left stick as D-pad: first pulse (pad %lu, bits %04X, speed %s)", idx, dp, menurepeat::SpeedName(g_cfg.gmRepeatSpeed));
        }
        // #140978: the game's menu keeps game time running and its player movement still reads the left stick, so a held stick
        // walked the character behind the menu. Centre it for the game; the menu still steps from the D-pad pulses above (the
        // StickStep input is the raw stick, read before this). Time-stopped / control-off-only screens keep the stick (menurepeat.h).
        if (act && alive && g_gameMenuStick && (g.sThumbLX || g.sThumbLY)) {  // alive: a stalled overlay never leaves the stick stuck
            if (!InterlockedExchange(&g_mstkBlockLogged, 1))
                MLOG("game menu open (game time running): left stick held back from the game so the character stays still; menu steps come from the stick D-pad pulses (pad %lu, stick %d,%d, #140978)",
                     idx, (int)g.sThumbLX, (int)g.sThumbLY);
            g.sThumbLX = 0; g.sThumbLY = 0;
            st->dwPacketNumber += 0x40000000u;
            dbgBlock |= paddebug::kGameMenuStick;
        }
    }
    bool blank = g_open != 0;
    if (blank) dbgBlock |= paddebug::kMenuOpen;
    if (s.latch) {
        if ((raw & ~B_STICKS) == 0) s.latch = false;
        else { blank = true; dbgBlock |= paddebug::kLatch; }
    }
    paddebug::RecordBlock(dbgBlock);
    if (blank) {
        st->dwPacketNumber += 0x40000000u;  // the neutral state gets its own packet numbers (games may cache by packet)
        const SHORT rx = g.sThumbRX, ry = g.sThumbRY;
        memset(&g, 0, sizeof(g));
        if (g_open && !s.latch) { g.sThumbRX = rx; g.sThumbRY = ry; }  // #38155: the right stick (camera) stays live in the menu; the menu only navigates with the left stick/D-pad
    }
}

void PadFeedSafe(DWORD idx, XINPUT_STATE* st, bool own) {
    __try {
        PadFeed(idx, st, own);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_disabled, 1);
        InterlockedExchange(&g_open, 0);
        SyncFreeze();
        MLOG("exception %08lX in the pad hook - mod menu disabled for this session (input passes through)", GetExceptionCode());
    }
}

// ---- keyboard feed (DirectInput hook / own polling). keys = 256-byte DIK state -----------------------------------------
void KeyFeed(uint8_t* keys, bool own) {
    const ULONGLONG t = Now();
    uint32_t raw = 0;
    if (g_cfg.dik && (keys[g_cfg.dik] & 0x80)) raw |= K_TOGGLE;
    for (const NavKey& k : kNavKeys)
        if (keys[k.dik] & 0x80) raw |= k.bit;
    // #106087: + taps that went down and up between two reads (message-hook edges, see LatchKeyMsg)
    uint32_t tapped = (uint32_t)InterlockedExchange(&g_keyMsgEdge, 0) & ~raw & ~g_keyPrev;
    for (uint32_t b = tapped; b; b &= b - 1) {
        const int i = KeyBitIndex(b & (0u - b));
        if ((int32_t)((uint32_t)g_keyMsgAt[i] - g_keySeenDownAt[i]) <= 0) tapped &= ~(1u << i);  // that press was seen by a read
    }
    for (uint32_t b = raw; b; b &= b - 1) g_keySeenDownAt[KeyBitIndex(b & (0u - b))] = (uint32_t)t;
    const uint32_t pressed = (raw & ~g_keyPrev) | tapped;
    const uint32_t released = g_keyPrev & ~raw;
    g_keyPrev = raw;
    // UO #14; the press itself still acts below (#105941). #159254: injected keys (SendInput) never switch the modality either;
    // the LL hook verdict applies to own polls too (GetAsyncKeyState sees injected keys like real ones).
    const uint32_t injected = pressed & (uint32_t)g_keyInjected;
    if (injected && !InterlockedExchange(&g_injLogged, 1))
        MLOG("injected keyboard input (%s, SendInput): drives the menu but never switches input modality", KeyBitName(injected));
    const uint32_t realPressed = pressed & ~injected;
    if (realPressed && InputTrusted(1, 0, own)) ModalityToKey(realPressed, own);
    {
        const bool nav = g_open != 0;
        struct Hk { uint32_t bit; const char* name; int allow; };
        const Hk hks[] = {
            {K_TOGGLE, g_cfg.keyName[0] ? g_cfg.keyName : "menu", 1},
            {K_ESC, "esc", 1},
            {K_UP, "up", nav}, {K_DOWN, "down", nav}, {K_LEFT, "left", nav}, {K_RIGHT, "right", nav},
            {K_ENTER, "enter", nav}, {K_NPENTER, "enter", nav}, {K_BACKSP, "back", nav},
        };
        for (const Hk& k : hks) {
            if (!k.allow) continue;
            if (pressed & k.bit) inputlog::ObserveKey(k.name, 1, 1);
            if (released & k.bit) inputlog::ObserveKey(k.name, 0, 1);
        }
    }
    g_keyHeld = (LONG)raw;
    g_keyHeldAt = (LONG64)t;
    if(g_coverToken.load()) {
        if((pressed & K_ESC)!=0){CancelCoverInput();if(!own)keys[DIK_ESCAPE]=0;}
        if(!own && CoverCaptures(t))memset(keys,0,256);
        else if(!own && t<g_coverCancelUntil.load())keys[DIK_ESCAPE]=0;
        return;
    }
    if(!own && t<g_coverCancelUntil.load())keys[DIK_ESCAPE]=0;
    if (g_disabled) return;
    ForceCloseIfDead(t);
    if ((pressed & K_TOGGLE) && Alive(t, 1000)) Request(t, 1);
    if (g_open) {
        // Report box: typed keys come as window messages (SwallowMessage). The DirectInput edges only drive the box when this
        // session never delivered a key message (fallback), and Backspace there is never "back".
        uint32_t kp = pressed;
        if (g_rbOn) kp = g_rbKeyMsg ? 0u : (kp & ~(uint32_t)K_BACKSP);
        InterlockedOr(&g_pressed, (LONG)KeyNav(kp));
    }
    InterlockedAnd(&g_keyLatch, (LONG)raw);  // released keys leave the latch
    // Escape x3 opens the menu. The first presses are held back from the game for TapGapMs; a lone press (or two) is replayed
    // to it afterwards as one short press; a press that is still held after the gap is a real hold and passes at once.
    bool escHide = false, escSynth = false;
    if (g_cfg.escDik) {
        const bool down = (keys[g_cfg.escDik] & 0x80) != 0, wasDown = g_escPrevDown;
        g_escPrevDown = down;
        if (g_open && down && !wasDown) g_escMuteUntil = t + (ULONGLONG)g_cfg.tapWindowMs;  // Esc x3 toggles: 1st closes
        if (g_open || (g_keyLatch & K_ESC) || t < g_escMuteUntil) {  // the open menu (or the press that just opened/closed it) owns Escape
            if (!g_open && down) escHide = true;
            g_escTaps = 0;
            g_escPass = false;
            g_escSynth = 0;
        } else {
            if (g_escTaps && t - g_escLast >= (ULONGLONG)g_cfg.tapGapMs) {
                if (down && wasDown && g_escTaps == 1) g_escPass = true;
                else if (g_cfg.swallowTaps) g_escSynth = t + 120;
                g_escTaps = 0;
            }
            if (!down) g_escPass = false;
            if (down && !wasDown) {
                if (g_escTaps && t - g_escTap0 > (ULONGLONG)g_cfg.tapWindowMs) g_escTaps = 0;
                if (g_escTaps == 0) g_escTap0 = t;
                ++g_escTaps;
                g_escLast = t;
                g_escSynth = 0;
                if (g_escTaps >= 3) {
                    g_escTaps = 0;
                    if (Alive(t, 1000)) {
                        Request(t, 3);
                        InterlockedOr(&g_keyLatch, (LONG)K_ESC);  // the third press stays hidden until released
                        escHide = true;
                    } else {
                        g_escPass = true;
                    }
                }
            }
            if (g_cfg.swallowTaps && down && !g_escPass && g_escTaps) escHide = true;
            else if (t < g_escSynth && !down) escSynth = true;
        }
    }
    if (own) return;
    if (escHide) keys[g_cfg.escDik] = 0;
    else if (escSynth) keys[g_cfg.escDik] = 0x80;
    if (g_cfg.dik) keys[g_cfg.dik] = 0;  // the menu key belongs to the mod
    if (g_open && g_rbOn) { memset(keys, 0, 256); return; }  // the Report box owns the whole keyboard while it is open
    const uint32_t hide = (g_open ? K_NAV : 0u) | (uint32_t)g_keyLatch;
    if (hide)
        for (const NavKey& k : kNavKeys)
            if (hide & k.bit) keys[k.dik] = 0;
}

void KeyFeedSafe(uint8_t* keys, bool own) {
    __try {
        KeyFeed(keys, own);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_disabled, 1);
        InterlockedExchange(&g_open, 0);
        SyncFreeze();
        MLOG("exception %08lX in the keyboard hook - mod menu disabled for this session (input passes through)", GetExceptionCode());
    }
}

// ---- hooks ---------------------------------------------------------------------------------------------------------
using XInputGetState_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
XInputGetState_t g_xiOrig = nullptr;  // the game's previous IAT target (xinput1_4, possibly Steam-overlay-hooked)
XInputGetState_t g_xiOwn = nullptr;   // dynamically loaded, for own polling
// #159254: low-level keyboard hook on its own thread (an LL hook runs on the installing thread's message loop, so this thread only
// pumps messages). It changes nothing: it records whether each menu key's latest key-down was injected (NoteKeyDown) and passes
// the event on. If the hook cannot be installed every key counts as the player's (the behaviour before #159254).
LRESULT CALLBACK InjectWatchProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)lp;
        NoteKeyDown(k->vkCode, (k->flags & LLKHF_EXTENDED) != 0, (k->flags & LLKHF_INJECTED) != 0);
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}
DWORD WINAPI InjectWatchThread(void*) {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&InjectWatchProc, &self);
    HHOOK h = SetWindowsHookExW(WH_KEYBOARD_LL, InjectWatchProc, self, 0);
    if (!h) {
        MLOG("keyboard: injected-key filter off (low-level hook failed, error %lu) - every key press may switch input modality", GetLastError());
        return 0;
    }
    MLOG("keyboard: injected-key filter on - SendInput keys drive the menu but never switch input modality");
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {}
    UnhookWindowsHookEx(h);
    return 0;
}
void StartInjectWatch() {
    if (HANDLE t = CreateThread(nullptr, 0, InjectWatchThread, nullptr, 0, nullptr)) CloseHandle(t);
    else MLOG("keyboard: injected-key filter off (CreateThread failed, error %lu)", GetLastError());
}

bool g_padHooked = false, g_keyHooked = false;

DWORD WINAPI HkXInputGetState(DWORD idx, XINPUT_STATE* st) {
    const DWORD r = g_xiOrig(idx, st);
    g_lastPadFeed = (LONG64)Now();
    if (r == ERROR_SUCCESS && st && idx < 4 && !g_disabled) PadFeedSafe(idx, st, false);
    return r;
}

using GetDeviceState_t = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*);
GetDeviceState_t g_gdsW = nullptr, g_gdsA = nullptr;
thread_local int t_diDepth = 0;
bool (*volatile g_keyFilter)(uint8_t*, bool) = nullptr;  // vpad.cpp (VirtualPad): virtual keys, real keys hidden while unfocused

// #118266: gameplay input for reports. keys = the state the game is about to read (after the mod's masking); mouse buttons
// are polled here once per keyboard read, only while a window of this process has focus. Nothing while the menu is open.
void GameInputLogSafe(const uint8_t* keys) {
    __try {
        const int menuOpen = (g_open || g_rbOn) ? 1 : 0;
        DWORD pid = 0;
        HWND fg = GetForegroundWindow();
        if (fg) GetWindowThreadProcessId(fg, &pid);
        const bool focused = pid == GetCurrentProcessId();
        // #118418: keys typed in other windows (passwords) never enter the report: unfocused = same as menu open.
        inputlog::ObserveKeyboard(keys, (menuOpen || !focused) ? 1 : 0);
        unsigned mb = 0;
        if (focused) {
            const int vks[5] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
            for (int i = 0; i < 5; ++i)
                if (GetAsyncKeyState(vks[i]) & 0x8000) mb |= 1u << i;
        }
        inputlog::ObserveMouse(mb, menuOpen);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// TASK #138323 (human #138321): held keyboard directions repeat in the game's own menus, like the pad (#137071). The game reads
// the keyboard with GetDeviceState and moves its cursor once per key press (live 11-26: arrows and S held 2 s = 1 row). Same
// gate, delay and rate as the pad (menurepeat::Step on the D-pad bits): arrows and W/A/S/D map to up/down/left/right, and a
// repeat clears those keys for one short window so the game sees a fresh press. Off outside game menus and while the mod menu
// is open; other keys (confirm, back, tabs) never repeat.
menurepeat::State g_krep;  // keyboard read thread only
volatile LONG g_krepLogged = 0;
void KeyMenuRepeat(uint8_t* keys) {
    struct K { uint8_t dik; uint32_t bit; };
    static const K map[] = {{0xC8, menurepeat::kDUp}, {0x11, menurepeat::kDUp}, {0xD0, menurepeat::kDDown}, {0x1F, menurepeat::kDDown},
                            {0xCB, menurepeat::kDLeft}, {0x1E, menurepeat::kDLeft}, {0xCD, menurepeat::kDRight}, {0x20, menurepeat::kDRight}};
    uint32_t raw = 0;
    for (const K& k : map) if (keys[k.dik] & 0x80) raw |= k.bit;
    const bool act = g_cfg.gmRepeat && g_gameMenuOpen && !g_open;
    const uint32_t rel = menurepeat::Step(g_krep, raw, act, Now(), g_cfg.gmRepeatSpeed);
    if (!rel) return;
    for (const K& k : map) if (rel & k.bit) keys[k.dik] = 0;
    if (g_krep.repeats == 1 && !InterlockedExchange(&g_krepLogged, 1))
        MLOG("game menu hold-repeat: first keyboard repeat (bits %06X, speed %s)", rel, menurepeat::SpeedName(g_cfg.gmRepeatSpeed));
}
HRESULT DiHooked(GetDeviceState_t orig, void* self, DWORD cb, void* data) {
    ++t_diDepth;  // Wine's A method calls the W one: only the outermost call looks at the data
    HRESULT hr = orig(self, cb, data);
    --t_diDepth;
    if (t_diDepth == 0 && cb == 256 && data)
        if (auto f = g_keyFilter)
            if (f(static_cast<uint8_t*>(data), SUCCEEDED(hr))) hr = DI_OK;
    if (t_diDepth == 0 && SUCCEEDED(hr) && cb == 256 && data && !g_disabled) {  // 256 bytes = keyboard state
        g_lastKeyFeed = (LONG64)Now();
        KeyFeedSafe(static_cast<uint8_t*>(data), false);
        KeyMenuRepeat(static_cast<uint8_t*>(data));
        GameInputLogSafe(static_cast<uint8_t*>(data));
    }
    return hr;
}
HRESULT STDMETHODCALLTYPE HkGdsW(void* self, DWORD cb, void* data) { return DiHooked(g_gdsW, self, cb, data); }
HRESULT STDMETHODCALLTYPE HkGdsA(void* self, DWORD cb, void* data) { return DiHooked(g_gdsA, self, cb, data); }

std::string ModuleOf(const void* p) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)p, &m))
        return "?";
    wchar_t w[MAX_PATH] = {};
    GetModuleFileNameW(m, w, MAX_PATH);
    const wchar_t* b = wcsrchr(w, L'\\');
    char a[MAX_PATH * 2] = {};
    WideCharToMultiByte(CP_UTF8, 0, b ? b + 1 : w, -1, a, (int)sizeof(a), nullptr, nullptr);
    char buf[MAX_PATH * 2 + 32];
    snprintf(buf, sizeof(buf), "%s+%llX", a, (unsigned long long)((const uint8_t*)p - (const uint8_t*)m));
    return buf;
}

bool SwapPointer(void** slot, void* hook, void** orig) {
    DWORD old;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    *orig = *slot;  // published before the slot so the hook never sees a null original
    MemoryBarrier();
    InterlockedExchangePointer(slot, hook);
    DWORD t;
    VirtualProtect(slot, sizeof(void*), old, &t);
    return true;
}

// the game's IAT slot for XInputGetState (by import name / ordinal 2 of xinput1_x; known-build RVA as a fallback)
void** FindXInputSlotRaw(uint8_t* base, bool known) {
    __try {
        auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        const IMAGE_DATA_DIRECTORY& dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (dd.VirtualAddress) {
            for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dd.VirtualAddress); d->Name; ++d) {
                const char* dll = reinterpret_cast<const char*>(base + d->Name);
                if (_strnicmp(dll, "xinput", 6) != 0 || !d->OriginalFirstThunk || !d->FirstThunk) continue;
                const bool ord2 = _strnicmp(dll, "xinput1_", 8) == 0;  // ordinal 2 = XInputGetState in xinput1_3/1_4
                auto names = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk);
                auto iat = reinterpret_cast<void**>(base + d->FirstThunk);
                for (int i = 0; names[i].u1.AddressOfData; ++i) {
                    const ULONGLONG e = names[i].u1.AddressOfData;
                    if (IMAGE_SNAP_BY_ORDINAL64(e)) {
                        if (ord2 && IMAGE_ORDINAL64(e) == 2) return &iat[i];
                    } else if (!strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + e)->Name, "XInputGetState")) {
                        return &iat[i];
                    }
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return known ? reinterpret_cast<void**>(base + Grva(kRvaXInputIat)) : nullptr;
}

bool InstallPadHook() {
    if (!ControllerFeaturesOn()) return false;
    if (!g_host.base) return false;
    void** slot = FindXInputSlotRaw(g_host.base, g_host.knownBuild);
    if (!slot) {
        MLOG("no XInputGetState import found in Nioh3.exe");
        return false;
    }
    void* cur = *slot;
    HMODULE m = nullptr;
    if (!cur || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                    (LPCWSTR)cur, &m) ||
        (uint8_t*)m == g_host.base) {
        MLOG("XInputGetState IAT slot %p holds %p, which is not inside a loaded DLL - not hooked", (void*)slot, cur);
        return false;
    }
    if (!SwapPointer(slot, (void*)&HkXInputGetState, (void**)&g_xiOrig)) {
        MLOG("VirtualProtect on the XInputGetState IAT slot failed (%lu)", GetLastError());
        return false;
    }
    MLOG("hooked the game's XInputGetState: IAT slot Nioh3.exe+%llX, chained to %s",
         (unsigned long long)((uint8_t*)slot - g_host.base), ModuleOf((void*)g_xiOrig).c_str());
    return true;
}

const GUID kIID_DI8W = {0xBF798031, 0x483A, 0x4DA2, {0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00}};
const GUID kIID_DI8A = {0xBF798030, 0x483A, 0x4DA2, {0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00}};
const GUID kGUID_SysKeyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};

// vtable of a keyboard device created through the given IDirectInput8 flavour (objects are released again)
void** KeyboardVtable(HMODULE di8, const GUID& iid) {
    using Create_t = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    auto create = reinterpret_cast<Create_t>(GetProcAddress(di8, "DirectInput8Create"));
    if (!create) return nullptr;
    IDirectInput8W* di = nullptr;  // the A interface has the same layout up to CreateDevice
    HRESULT hr = create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, iid, (void**)&di, nullptr);
    if (FAILED(hr) || !di) {
        MLOG("DirectInput8Create failed (hr %08lX)", (unsigned long)hr);
        return nullptr;
    }
    IDirectInputDevice8W* dev = nullptr;
    hr = di->CreateDevice(kGUID_SysKeyboard, &dev, nullptr);
    void** vt = nullptr;
    if (SUCCEEDED(hr) && dev) {
        vt = *reinterpret_cast<void***>(dev);
        dev->Release();
    } else {
        MLOG("CreateDevice(keyboard) failed (hr %08lX)", (unsigned long)hr);
    }
    di->Release();
    return vt;
}

bool InstallKeyHook() {
    wchar_t sys[MAX_PATH] = {};
    const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (!n || n > MAX_PATH - 16) return false;
    // the system dinput8.dll (an ASI loader's dinput8.dll proxy forwards the game's calls to the same module)
    HMODULE di8 = LoadLibraryW((std::wstring(sys) + L"\\dinput8.dll").c_str());
    if (!di8) {
        MLOG("loading the system dinput8.dll failed (%lu)", GetLastError());
        return false;
    }
    void** vtW = KeyboardVtable(di8, kIID_DI8W);
    void** vtA = KeyboardVtable(di8, kIID_DI8A);
    constexpr int kSlotGetDeviceState = 9;
    bool any = false;
    if (vtW && SwapPointer(&vtW[kSlotGetDeviceState], (void*)&HkGdsW, (void**)&g_gdsW)) {
        MLOG("hooked DirectInput GetDeviceState (W): vtable %s, original %s", ModuleOf(vtW).c_str(), ModuleOf((void*)g_gdsW).c_str());
        any = true;
    }
    if (vtA && vtA != vtW && SwapPointer(&vtA[kSlotGetDeviceState], (void*)&HkGdsA, (void**)&g_gdsA)) {
        MLOG("hooked DirectInput GetDeviceState (A): vtable %s, original %s", ModuleOf(vtA).c_str(), ModuleOf((void*)g_gdsA).c_str());
        any = true;
    }
    return any;
}

void LoadOwnXInput() {
    if (!ControllerFeaturesOn()) return;
    const wchar_t* names[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
    for (const wchar_t* nm : names) {
        HMODULE m = GetModuleHandleW(nm);
        if (!m) m = LoadLibraryW(nm);
        if (!m) continue;
        if (auto f = reinterpret_cast<XInputGetState_t>(GetProcAddress(m, "XInputGetState"))) {
            g_xiOwn = f;
            MLOG("own XInput for fallback polling: %s", ModuleOf((void*)f).c_str());
            return;
        }
    }
    MLOG("no XInput DLL could be loaded - controller fallback polling unavailable");
}

// ---- engine reads -------------------------------------------------------------------------------------------------------
template <class T>
bool Rd(const void* p, T& out) {
    if (!p) return false;
    __try {
        out = *static_cast<const volatile T*>(p);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- freeze while the menu is open --------------------------------------------------------------------------------------
// The game's own pause raises request counters in the latched stop-flag block (notes\osd-design.md 10.5): G+0x590+4*i feeds the byte
// G+0x588+i, and FrameDtSetup zeroes the game time scale for 58B (i=3, counter G+0x59C, the same dword 0x10FD6E0 inc/decs) and 58C.
// The mod adds one request to the 58B counter while g_open && FreezeGame and takes exactly that one back, so the count it held is
// returned even when the menu is closed from another thread, a hook faults, the overlay dies, or the DLL is unloaded.
inline uint32_t OffFreezeCounter() { return gamerva::IsDlc2() ? (0x598u + 4u * 3u) : (0x590u + 4u * 3u); }  // 0x59C v2.02, 0x5A4 DLC2
volatile LONG g_freezeBusy = 0;
uintptr_t g_freezeCounter = 0;  // address of the counter we incremented; 0 = nothing held (guarded by g_freezeBusy)

int (*g_menuPauseAllowed)() = nullptr;
bool BossPauseAllowed() {
    static ULONGLONG tried = 0;
    if (!g_menuPauseAllowed && (!tried || Now() - tried > 5000)) {
        tried = Now();
        if (HMODULE m = GetModuleHandleW(L"Nioh3Training.asi"))
            g_menuPauseAllowed = reinterpret_cast<int (*)()>(GetProcAddress(m, "Nioh3Training_MenuPauseAllowed"));
    }
    // Missing/old Training or a stale sample must never freeze an empty scene.
    return g_menuPauseAllowed && g_menuPauseAllowed() > 0;
}
void SyncFreezeLocked() {
    const bool want = g_open && !g_disabled && g_cfg.freezeGame && g_host.knownBuild && g_host.base && BossPauseAllowed();
    if (want == (g_freezeCounter != 0)) return;
    __try {
        if (want) {
            uint64_t gp = 0;
            if (!Rd(g_host.base + Grva(kRvaFrameMgrPtr), gp) || gp < 0x10000) return;
            volatile LONG* c = reinterpret_cast<volatile LONG*>((uintptr_t)gp + OffFreezeCounter());
            if (*c < 0 || *c > 1000) return;  // not a sane counter: leave the game alone
            InterlockedIncrement(c);
            g_freezeCounter = (uintptr_t)c;
            g_stopTick = GetTickCount64();  // GH #238
            MLOG("freeze: game time stopped (58B request +1 -> %ld)", (long)*c);
        } else {
            volatile LONG* c = reinterpret_cast<volatile LONG*>(g_freezeCounter);
            g_freezeCounter = 0;
            g_stopTick = 0;  // GH #238: game time runs again
            LONG cur = *c;
            while (cur > 0) {  // the game floors at 0 too; never go negative
                const LONG seen = InterlockedCompareExchange(c, cur - 1, cur);
                if (seen == cur) break;
                cur = seen;
            }
            MLOG("freeze: game time resumed (58B request -> %ld)", (long)*c);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_freezeCounter = 0;  // the block vanished: nothing left to give back
        g_stopTick = 0;
    }
}

void SyncFreeze() {
    if (InterlockedCompareExchange(&g_freezeBusy, 1, 0) != 0) return;  // another thread is syncing; the next call re-checks
    SyncFreezeLocked();
    InterlockedExchange(&g_freezeBusy, 0);
}

bool BytesAtOff(uint32_t rva, ptrdiff_t off, const uint8_t* b, size_t n) {
    const uint32_t r = Grva(rva);
    if (!r) return false;
    __try {
        return memcmp(g_host.base + r + off, b, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool BytesAt(uint32_t rva, const uint8_t* b, size_t n) { return BytesAtOff(rva, 0, b, n); }

// ---- items ----------------------------------------------------------------------------------------------------------
enum Id { kVrr, kHitStop, kW3, kW3Mode, kR1, kL1, kF1, kWk, kLat,
          kXW6, kXB, kXPP, kXFPC, kXAABB, kXM1, kXX1, kXE1, kXM2, kXJ1, kXS1, kXIK, kXTS, kXWS, kXED, kXGF, kXWL,  // order = menu::ExpId
          kXWG, kXTG, kXDS, kXLK, kXCP, kXSPF, kXMQ, kXPT1, kXDL, kXDQ, kXP1E7, kXMA, kXBPO, kXW1B, kXRPA, kXAS, kXPJH, kXTR,
          kXVSMA, kXLPVR, kXSKYR, kXFOGT, kXCLDR, kXRTP, kXPCM,
          kGpu, kGR2a, kGR2b, kGR1,
          kEpPre, kEp0, kEp1, kEp2, kEp3, kEp4, kEp5, kEp6, kEp7, kEp8, kEp9,  // 1.7.59 Extra performance (extraperf.h order)
          kEp10, kEp11,  // #67772 XFOGS / XSSR (extraperf kFogScale / kSsr)
          kRd,  // #67225 Render distance. Not an extraperf::Opt (presets must not move it).
          kPam,  // #151195 Particle amount. Not an extraperf::Opt either (separate from XPRT and the presets).
          kSharp,  // #67772 FSR sharpness (XSHARP). Not an extraperf::Opt either (Extreme + sharpen).
          kFps, kFrameTime, kSpeed, kPos, kScale, kFg, kFgState, kUpscaler, kOffX, kOffY, kPerfNote, kHint, kPage, kAutoCont,
          kWorkerCap, kP12, kFreeze, kL1Wine, kFgWine, kFwp, kFgQueue, kSave, kClose, kVrs, kFrameWarp, kCount };
#include "settings_catalog.h"
#include "menu_shipped_defaults.h"
#include "../../Nioh3Training/src/practice_stats.h"
#include "menu_pages.h"
#include "psoswap.h"
#include "colorgrade.h"
menu_nav::Trail<> g_pages;
ULONGLONG g_rep[4] = {};  // repeats never carry into a different page
static_assert(kXPCM - kXW6 + 1 == kNumExp, "experimental items must match menu::ExpId");
static_assert(kEp11 - kEp0 + 1 == extraperf::kNumOpts, "Extra performance rows must match extraperf::Opt");
bool IsExp(int id) { return id >= kXW6 && id <= kXPCM; }
bool IsEp(int id) { return id >= kEp0 && id <= kEp11; }  // one Extra performance option each (level row)
const wchar_t* const kExpIniKey[kNumExp] = {L"W6", L"B", L"PP", L"FPC", L"AABB", L"M1", L"X1", L"E1", L"M2", L"J1", L"S1", L"IK", L"TS", L"WakeStats", L"ED", L"GF", L"WL",
                                             L"WG", L"TG", L"DS", L"LK", L"CP", L"SPF", L"MQ", L"PT1", L"DL",
                                             L"DQ", L"P1E7", L"MA", L"BPO", L"W1B", L"RPA", L"AS", L"PJH", L"TR",
                                             L"VSMA", L"LPVR", L"SKYR", L"FOGT", L"CLDR", L"RTP", L"PCM"};
struct ItemDef {
    const char* plain;   // plain-language name
    const char* tech;    // technical id, drawn small and dim after the name ("" = none)
    const char* what;    // one line: what it does
    const char* effect;  // one line: picture / behaviour, when it applies, measured effect where known
};
#define E_CPU "Picture unchanged. Applies now. CPU only: no fps change on the Ally."
#define E_CPU_NEXT "Picture unchanged. Applies at the next launch (save to ini). CPU only: no fps change on the Ally."
const ItemDef kItems[] = {
    {"Smoother frame pacing", "(VRR)", "Game speed stays real below the fps cap instead of the whole game slowing down.", "Changes timing, not the picture. Applies now. Auto-suspended while an online session is detected (VRROnline)."},
    {"Fix hit slow-mo", "(HitStopFix)", "After a hit, the short freeze (hit-stop) lasts the game's normal time at any fps instead of longer below the cap.", "Only matters while Smoother frame pacing is on. Changes timing, not the picture. Applies now."},
    {"Message thread sleeps, not spins", "(W3)", "The window-message thread sleeps (<=1 ms) instead of spinning a CPU core.", E_CPU},
    {"Message wait style (Proton)", "(W3 mode)", "Proton only. Sleep 1 ms = few wake-ups; MsgWait = Windows wait (~24k wakes/s on Wine).", "Picture unchanged. Applies now."},
    {"Render wait timeout", "(R1)", "The game thread waits for the GPU with a timeout per round. 0 = stock busy poll.", "Picture unchanged. Applies now. CPU only: no fps change on the Ally."},
    {"Frame limiter sleeps, not spins", "(L1)", "The frame limiter sleeps on a high-resolution timer instead of spinning.", E_CPU},
    {"Frame-gen presenter sleeps", "(F1)", "The FSR frame-gen presenter sleeps instead of spinning (only matters with frame gen ON).", E_CPU},
    {"Fewer worker wake-ups", "(WK)", "Skips waking a job worker when no queue holds work.", E_CPU},
    {"Frames queued ahead", "(max latency)", "How many frames the game queues (game: 1). Fewer = lower input delay.", "Picture unchanged. Applies now (Proton: after a swapchain rebuild or restart)."},
    {"CPU waits sleep instead of spinning", "(W6)", "The main thread sleeps while Present blocks, instead of spinning a core.", E_CPU},
    {"Faster draw-list search", "(B)", "Draw-list group length found by galloping, not a full binary search.", "Picture unchanged. Applies now. About +5 % main-thread headroom on PC."},
    {"Page-pool sweep less often", "(PP)", "Streaming page-pool usage sweep runs every N-th frame (Tuning PP_Period, default 4).", E_CPU},
    {"Cache material lookups", "(FPC)", "Per-frame cache of material parameter lookups on the render thread.", E_CPU},
    {"Faster bounding boxes", "(AABB)", "Character bounding boxes computed in SSE, bit-identical results.", E_CPU},
    {"Meshlet pool sum cached", "(M1)", "Meshlet workers stop re-summing the page-pool capacity per chunk.", E_CPU},
    {"Skip empty pad slots", "(X1)", "The active-pad scan skips XInput slots the game knows are empty.", E_CPU},
    {"Hidden effects update less", "(E1)", "Effects nobody can see update every N-th pass with N x the time step (E1_N=2).", "Visible effects untouched. Applies now. CPU only: no fps change on the Ally."},
    {"Meshlet plain loads", "(M2)", "Meshlet workers read bitmaps with plain loads instead of locked ones.", E_CPU_NEXT},
    {"Job-queue plain loads", "(J1)", "Idle job workers poll queues with plain loads instead of locked ones.", E_CPU_NEXT},
    {"Pause in end-of-frame spin", "(S1)", "A PAUSE instruction in the main thread's end-of-frame spin.", E_CPU_NEXT},
    {"Read input earlier", "(IK)", "The pad is read at the start of the logic frame, not the end.", "Lower input delay (-4..9 ms), picture unchanged. Applies now: toggle while idle."},
    {"Input-to-screen timing", "(TS)", "Measures button press to frame shown (median; add half a refresh).", "Measurement only. Applies now."},
    {"Count worker wakes", "(WakeStats)", "Counts job-worker wakes and sleeps (log line every 30 s).", "Measurement only. Applies now."},
    {"Skip empty effect lists", "(ED)", "Effect workers with nothing to update are not woken.", "Same output. Applies now. CPU only: no fps change on the Ally."},
    {"GPU wait fix", "(GF)", "Main thread and workers sleep until the GPU fence fires instead of spinning.", E_CPU},
    {"Close leaked handles", "(WL)", "Closes the per-frame frame-latency handle the game leaks (Windows; no-op on Proton).", "Picture unchanged. Applies now. Prevents a slow handle leak."},
    {"Wake gate", "(WG)", "No second wake-one while a woken worker of the pool is still on its way.", E_CPU},
    {"Logic ticks follow render rate", "(TG)", "EXPERIMENT: logic ticks follow rendered fps (floor 30). Needs the frame-limiter fix (L1).", "Changes timing behaviour. Applies now. Judge by feel; Ally effect not proven."},
    {"Retry-spin sleeps", "(DS)", "The main loop's 1 ms no-new-frame spin sleeps on a timer. Needs L1.", E_CPU},
    {"Plain loads in workers", "(LK)", "18 locked 'atomic loads' in worker code become plain loads.", E_CPU_NEXT},
    {"Collision prefetch", "(CP)", "Collision workers prefetch the next colliders (same results, less memory stall).", E_CPU},
    {"Stage prefetch", "(SPF)", "The stage-update worker prefetches placeables 4 ahead (same results).", E_CPU},
    {"Faster matrix math", "(MQ)", "Skeleton matrix build in SSE, bit-identical (about 1 % of each scheduler thread).", E_CPU},
    {"Texture pool lock once", "(PT1)", "Texture tile requests take the pool lock once per texture (same state, fewer lock pairs).", E_CPU},
    {"Skip dead collision lookup", "(DL)", "Collision update skips a part-map search whose result is thrown away.", E_CPU},
    {"Shorter no-frame retry", "(DQ)", "The main loop re-checks for a new frame every 200 us instead of a blind 1 ms spin.", E_CPU},
    {"Texture-loop prefetch", "(P1E7)", "The main thread prefetches the next texture's streaming data (same results).", E_CPU},
    {"Plain loads in main thread", "(MA)", "25 locked 'atomic loads' in the main thread's meshlet bookkeeping become plain loads.", E_CPU_NEXT},
    {"Faster part bounds", "(BPO)", "Per-part bounds reuse each part's rotation instead of rebuilding it every frame (bit-identical).", E_CPU},
    {"Glyph clear plain stores", "(W1B)", "The text atlas padding clear writes its zeros with plain stores (same bytes, no rep stosd per row).", E_CPU},
    {"Range copy render params", "(RPA)", "RenderParamsAssign copies its 21 field ranges in 16-byte moves instead of 29.6 KB of code (same bytes).", E_CPU},
    {"Async compute slots", "(AS)", "EXPERIMENT. Effects / grass / tree wind compute run on the game's own async queues (same shaders, game's fences).",
     "Picture unchanged. Applies now. GPU-bound only: watch fps / GPU ms. Off = stock queues."},
    {"Pipelines ready before first use", "(PJH)", "Pipelines the game built in earlier sessions are built at the title screen and handed over when first drawn.",
     "Picture unchanged. Applies now. Fewer first-sight hitches from the 2nd launch on. Off = the game compiles them itself."},
    {"Steady timer resolution", "(TR)", "Holds the 1 ms Windows timer for the session instead of the pad-reader threads switching it ~250x/s.",
     "Picture unchanged. Applies now. Windows only (no effect on Proton). Steadier Sleep timing; the log shows the call rate."},
    {"Fewer shadow tile redraws", "(VSMA)", "Shadow-map tiles still waiting for their turn are redrawn on 1 visit in VSMA_K, not every visit.",
     "Same shadows (unmarked tiles are never shown). Applies now. Cuts shadow redraw bursts while moving."},
    {"LPV update rate", "(LPVR)", "EXPERIMENT. Writes LPVUpdateFrequency = LPVR_N into the frame's render config (game: 1).",
     "Judge with screenshots. Applies now."},
    {"Sky ambient update rate", "(SKYR)", "EXPERIMENT. Writes SkylightAmbientUpdateFreq = SKYR_V into the render config (game: 1).",
     "Judge with screenshots. Applies now."},
    {"Fog temporal factor", "(FOGT)", "EXPERIMENT. Writes VolumetricFogTemporalFactor = FOGT_V (game: 0 = no history blend).",
     "Judge with screenshots. Applies now. Fog lags moving lights."},
    {"Cloud reprojection weight", "(CLDR)", "EXPERIMENT. Writes VolumetricCloudReprojectionBlendWeightCurrentFrame = CLDR_V (game: 0).",
     "Judge with screenshots. Applies now."},
    {"Render threads first", "(RTP)", "Draw prep, D3D12 submit and Present threads get a higher Windows priority than the logic workers.",
     "Picture unchanged. Applies now. For CPUs that are fully busy (6 cores and less); the logic ticks on the CPU time left."},
    {"Faster pipeline lookup", "(PCM)", "The D3D12 submit thread remembers the last pipelines it found instead of searching the cache each draw.",
     "Picture unchanged (same pipelines). Applies now. CPU-bound PCs: shorter submit tail per frame."},
    {"Batch GPU barriers", "(GPU)", "Batches the game's D3D12 resource barriers into fewer calls.", "Picture unchanged. Applies now. About 0 on the Ally, 2-3 % on PC."},
    {"Cheaper barriers A (Proton)", "(R2a)", "Buffer COMMON barriers get their real read state (cheaper wait on RADV).", "Picture unchanged. Applies now. A/B against the GPU ms line."},
    {"Cheaper barriers B (Proton)", "(R2b)", "EXPERIMENT. Same for UAV buffers. May flicker or show stale data.", "Judge with screenshots. Applies now."},
    {"Drop read->read barriers", "(R1 gpu)", "EXPERIMENT. Drops read->read superset barriers. Needs an image compare.", "Judge with screenshots. Applies now."},
    // 1.7.59 Extra performance (changes the look): extraperf.h; gains = notes\extra-performance-settings.md (pc2 RX 6650 XT 1080p / Ally)
    {"Preset", "(XPRE)", "Off = game look. Effect visuals = cheaper clouds, GI and shadows. Optimized = also coarser fog, no AO or blur. Extreme = lower render size. Extreme HQ = full size, cheaper GI, fog, clouds and reflections.",
     "Handheld Balanced = sharp native res + VRS 70. Handheld Performance = 0.7x res + VRS 70. Handheld 60 = 0.6x res + RenderDistance 0.70 + VRS 70. Restart after a change."},
    {"Cloud quality", "(XCLD)", "Fewer ray-march steps for the volumetric clouds (game: up to 256 per pixel).",
     "Blockier / noisier cloud edges. Applies now. PC RX 9070 (GPU-bound): no gain; Ally: untested."},
    {"Volumetric fog detail", "(XFOG)", "Coarser fog light grid than the game's lowest (LIGHT = 80x32); 'off' = VOLUMETRIC LIGHTEST.",
     "Blurrier god rays and fog lighting; off = no volumetric fog. Applies now. PC +1.5 % (48x16) / +2.8 % (off: glow gone, big look change)."},
    {"Global illumination resolution", "(XGI)", "The bounce-light / reflection gathers run at this share of the GI setting's resolution.",
     "Softer, laggier indirect light and reflections. Applies now. PC +3.6 % (x0.35)."},
    {"Shadow distance", "(XSHD)", "Sun shadows fade out and stop drawing casters closer to the camera (game: 250-500 m).",
     "Distant objects lose their shadows. Applies now. PC: no gain at the spawn tested."},
    {"Shadow filtering", "(XSHF)", "Fewer soft-shadow filter taps (game: 4).",
     "Harder, more jagged shadow edges. Applies now. PC: no gain measured."},
    {"Geometry detail", "(XLOD)", "Meshes switch to their simpler versions sooner (game MESHLET_QUALITY LIGHT = x2).",
     "Visible pop-in and simpler distant models. Applies now. PC: GPU time unchanged (CPU-side)."},
    {"Terrain detail", "(XTER)", "Shorter terrain tessellation distance and rate than LANDSCAPE LIGHTEST.",
     "Flatter, blockier ground in the distance. Applies now. PC: not measured."},
    {"GPU particles", "(XPRT)", "Share of GPU particle groups simulated and drawn (the engine's own per-view fraction).",
     "Thinner sparks, embers, mist; off hides GPU particles (attack tells may be effects). Applies now. PC: no gain measured."},
    {"Ambient occlusion off", "(XAO)", "Same values as the game's AMBIENT_OCCLUSION OFF, here so presets and A/B can switch it.",
     "Flatter contact shadows. Applies now. PC +1.8 %."},
    {"Camera effects off", "(XPOST)", "1 = motion blur + depth of field off, 2 = also bloom off (the game's own OFF values).",
     "No blur / no glow around lights. Applies now. PC GPU -2.8 % (fps noisy)."},
    {"Volumetric fog grid scale", "(XFOGS)", "The fog light grid at 75 % / 50 % of the game's cells per axis (not used while XFOG is set).",
     "Slightly softer fog shafts and glow. Applies now. Part of Extreme HQ. Not measured yet."},
    {"Reflections at half size", "(XSSR)", "Screen-space reflections traced at half size (the game's SSR STANDARD path); 2 also halves the ray steps.",
     "Softer reflections on wet / shiny surfaces. Applies now. Part of Extreme HQ. Not measured yet."},
    {"Render distance", "(RenderDistance)", "How far entities and grass are drawn (1.00 = the game). Lower hides distant detail. Characters keep the game distance.",
     "Pop-in closer to the camera. Applies now. Separate from the presets. Estimate 0.3-1 ms on the Ally, not measured in game yet."},
    {"Particle amount", "(ParticleAmount)", "Share of particles each effect emits: 100 = the game, 75 or 50 = fewer sparks, embers, smoke and hit particles.",
     "Thinner effects, never removed: every fire, spark and hit effect still shows. Applies now. Separate from GPU particles (XPRT) and the presets."},
    {"Upscaler sharpening", "(XSHARP)", "FSR 3 sharpening strength (RCAS), overriding the game's FSR sharpness. Game = your FSR setting.",
     "Crisper image, more shimmer at high values. Applies now. Only with the game's FSR upscaler. Separate from the presets (use with Extreme)."},
    {"Show FPS counter", "", "Real fps (the game's frames) and, with frame gen, the displayed fps incl. generated frames.", "Overlay only. Applies now."},
    {"Show frame time", "", "Adds the real frame time (ms) to the counter.", "Overlay only. Applies now."},
    {"Show game speed", "", "Adds the game speed: 1.00x = real time, below 1 = the game runs slow.", "Overlay only. Applies now."},
    {"Move FPS counter", "(corner)", "Which screen corner the counter sits in. Top-left starts below the game's own health bars.", "Overlay only. Applies now. Save to ini keeps it."},
    {"FPS counter text size", "", "1.0 = 8x16 px letters (x2 at 4K). Whole numbers look sharpest.", "Overlay only. Applies now."},
    {"Frame generation (game setting)", "(FG)", "Shows the game's frame-generation setting. Change it in the game's Options.", "Status only."},
    {"Frame gen:", "", "Real fps (game thread) vs displayed fps (FSR presenter thread): running when displayed > 1.15x real.", "Status only."},
    {"Upscaler (game setting)", "", "The game's upscaler setting. FSR frame gen does not need the FSR upscaler.", "Status only."},
    {"Nudge counter right", "(offset X)", "Moves the counter away from its corner's left/right screen edge (pixels at 1080p).", "Overlay only. Applies now. A resets to 0."},
    {"Nudge counter down", "(offset Y)", "Moves the counter away from its corner's top/bottom edge (pixels at 1080p).", "Overlay only. Applies now. A resets to the corner default."},
    {"Game's own performance display", "", "Nioh 3's built-in fps overlay is compiled out of the retail game: no setting exists to toggle.", "Nothing to switch. The counter above is the mod's own."},
    {"Mod menu reminder (top-right)", "(PauseHint)", "The small 'Mod menu: F10 / Esc x3 / Start x3' note. Always, only while a game menu is open, or off.", "Overlay only. Applies now. Save to ini keeps it."},
    {"Optimizations page", "", "Page 1 keeps the picture the same. Page 2 can change how the game looks. Boss Matches, Training and Display Overlays are on the first screen. Left/Right or A switches.", "Menu only."},
    {"Skip load tip screen", "", "Presses Continue for you on the tip page when a load finishes. Tips still show while the game is loading.", "Off by default. Applies now; saved to the ini at once."},
    {"Job-thread limit (handhelds)", "(WorkerCap)", "Caps the job thread pools at N (try 10, then 8). Off on desktops.", "Picture unchanged. Applies at the next launch. Lowers CPU use on handhelds."},
    {"Keep 3 more pool threads", "(P12)", "Keeps 3 more pool threads on CPUs with <= 12 threads. Experimental.", "Picture unchanged. Applies at the next launch."},
    {"Freeze game while menu is open", "(FreezeGame)", "Stops game time while a mod menu page is open, only in a living boss fight (Boss Match, Training or an open-world boss with a health bar). With no boss alive the game keeps running.", "Picture unchanged. Applies now. Needs Nioh3Training.asi. Overlays keep drawing. Released on close, hide and unload."},
    {"Sleeping limiter on Proton", "(L1)", "Install L1 under Wine/Proton too (Wine may not honour the timer).", "Picture unchanged. Applies at the next launch."},
    {"Sleeping FG presenter on Proton", "(F1)", "Install F1 under Wine/Proton too (same timer caveat as L1).", "Picture unchanged. Applies at the next launch."},
    {"Frame wait parks instead of spinning", "(FWP)", "The render thread sleeps on a timer while it waits for the frame, instead of spinning a core. Experimental.", "Picture unchanged. Applies at the next launch. Lowers CPU use where the frame wait spins; fps gain unproven."},
    {"Queue 1 more real frame", "(FgQueue)", "With the game's FSR frame generation on, the next real frame starts one frame earlier.", "Same picture. On by default. Applies at the next launch. Ally boss test: input lag 109 ms to 68 ms."},
    {"Save to ini", "", "Saves mod choices to Nioh3EngineFix.ini.", "Applies at the next launch."},
    {"Close menu", "", "Also: B / Esc / the menu key / the open gesture.", ""},
    {"World shading strength", "(VRS)", "Left/Right: Off, then 1 (weakest) to 6 (most fps, softest). 1-2 world surfaces only, 3 whole frame 2x2 with characters sharp, 4 the tested World shading, 5 2x2 on everything, 6 4x4 on everything. A: Off / 4.", "Default 2 (integrated GPUs and handhelds: 4). Saved when the menu closes; applies at the next launch. Requires hardware variable-rate shading."},
    {"Frame warp", "(FrameWarp)", "Re-aims FSR Frame Generation frames to your latest camera move to cut FG input latency (HUD stays sharp).", "Off by default. Applies now. Active automatically while FSR Frame Gen is ON; idle when FG is off."},
};
static_assert(sizeof(kItems) / sizeof(kItems[0]) == kCount, "every menu id needs a kItems row, in enum order");

struct OrderEnt {
    int id;
    const char* section;  // header drawn before this item (nullptr = none)
};
const OrderEnt kOrder[] = {
    {kPage, "Menu"},
    {kFps, "Display & overlay"}, {kFrameTime, nullptr}, {kSpeed, nullptr}, {kPos, nullptr}, {kOffX, nullptr}, {kOffY, nullptr},
    {kScale, nullptr}, {kHint, nullptr}, {kPerfNote, nullptr},
    {kFgState, "Frame generation"}, {kFg, nullptr}, {kUpscaler, nullptr},
    {kAutoCont, "Gameplay"},
    {kVrs, "Extra performance (changes the look)"}, {kEpPre, nullptr}, {kEp0, nullptr}, {kEp1, nullptr}, {kEp2, nullptr}, {kEp3, nullptr},
    {kEp4, nullptr}, {kEp5, nullptr}, {kEp6, nullptr}, {kEp7, nullptr}, {kEp8, nullptr}, {kEp9, nullptr}, {kEp10, nullptr},
    {kEp11, nullptr}, {kRd, nullptr}, {kPam, nullptr}, {kSharp, nullptr},
    {kVrr, "Performance fixes (safe)"}, {kHitStop, nullptr}, {kW3, nullptr}, {kW3Mode, nullptr}, {kR1, nullptr}, {kL1, nullptr}, {kF1, nullptr}, {kWk, nullptr},
    {kLat, nullptr}, {kFrameWarp, nullptr}, {kFreeze, nullptr}, {kGpu, nullptr},
    {kXW6, "Experimental (CPU, A/B live)"}, {kXGF, nullptr}, {kXIK, nullptr}, {kXED, nullptr}, {kXWL, nullptr}, {kXB, nullptr}, {kXPP, nullptr}, {kXFPC, nullptr}, {kXAABB, nullptr}, {kXM1, nullptr},
    {kXX1, nullptr}, {kXE1, nullptr}, {kXM2, nullptr}, {kXJ1, nullptr}, {kXS1, nullptr}, {kXWG, nullptr}, {kXTG, nullptr},
    {kXDS, nullptr}, {kXLK, nullptr}, {kXCP, nullptr}, {kXSPF, nullptr}, {kXMQ, nullptr}, {kXPT1, nullptr}, {kXDL, nullptr},
    {kXDQ, nullptr}, {kXP1E7, nullptr}, {kXMA, nullptr}, {kXBPO, nullptr}, {kXW1B, nullptr}, {kXRPA, nullptr}, {kXTR, nullptr},
    {kXAS, "Experimental (GPU, A/B live)"}, {kXPJH, nullptr}, {kXVSMA, nullptr}, {kXLPVR, nullptr}, {kXSKYR, nullptr},
    {kXFOGT, nullptr}, {kXCLDR, nullptr}, {kXRTP, "Experimental (CPU scheduling, A/B live)"}, {kXPCM, nullptr},
    {kGR2a, "Experimental (GPU, Proton)"}, {kGR2b, nullptr}, {kGR1, nullptr},
    {kXTS, "Diagnostics / logging"}, {kXWS, nullptr},
    {kWorkerCap, "Next launch (saved to the ini)"}, {kP12, nullptr}, {kL1Wine, nullptr}, {kFgWine, nullptr}, {kFwp, nullptr}, {kFgQueue, nullptr},
    {kSave, "Save & exit"}, {kClose, nullptr},
};
constexpr int kOrderN = (int)(sizeof(kOrder) / sizeof(kOrder[0]));
static_assert(kOrderN == (int)kCount, "every menu item must be in kOrder exactly once");
int OrderPos(int id) {
    for (int i = 0; i < kOrderN; ++i)
        if (kOrder[i].id == id) return i;
    return 0;
}

int g_sel = kPage;  // two-page menu (Layout=0) opens on the page switcher; grouped opens reset this
int g_page = 0;       // 0 = same picture, 1 = may change the look
bool g_dirty = false;
bool g_bootVrs = false, g_vrsEdited = false;
bool g_vrsFromHandheld = false;  // #150788: World shading turned on by picking Handheld (not on at boot)
vrsmenu::Values g_vrsVals;   // #79098: what the page shows and Save writes
bool g_vrsAdvanced = false;  // #79382 the raw rows stay hidden unless asked for, or the saved values are not a level
bool g_vrsPresetOn = false;  // the ON row's preset is the last edit, so Save also writes its motion key
int g_selectedEpPreset = -1;  // Only explicit preset picks change the startup half-rate choice.
int g_bootWorkerCap = 0, g_bootP12 = 0, g_bootL1Wine = 0, g_bootFgWine = 0, g_bootFwp = 0, g_bootFgQueue = 0;
// #169145 R1 / L1OnWine / FGOnWine may be -1 (auto by OS): Save writes -1 back while the row still shows what auto resolved to
bool g_r1Auto = false, g_l1WineAuto = false, g_fgWineAuto = false;
int g_r1AutoOn = 0, g_l1WineAutoVal = 0, g_fgWineAutoVal = 0;
int g_expIni0[kNumExp] = {};  // value at launch
bool g_expAuto[kNumExp] = {};  // ini held -1 (auto by OS) at launch
int g_latBoot = 0;
int g_expIni[kNumExp] = {};  // what Save writes for each experimental patch (live state when installed)

bool Visible(int id) {
    switch (id) {
        case kPage: return !g_cfg.layout;  // the two-page switcher is the Layout=0 menu; grouped pages hide it
        case kW3Mode: return g_host.wine && g_host.w3Enable && g_host.w3UseSleep;
        case kL1Wine:
        case kFgWine: return g_host.wine;
        case kFwp: return false;  // #188110: no-gain switch (Nov 14 PC2 + Main PC), hidden; [Patches] FWP stays a dev-only ini key
        case kFg: case kFgState: case kUpscaler: return g_host.knownBuild && g_host.base;  // engine slots: v2.02 only
        case kGpu: return gpuopt::GetState() != gpuopt::State::Off;
        case kGR2a: case kGR2b: case kGR1: return g_host.wine && gpuopt::GetState() != gpuopt::State::Off;
        default: return true;
    }
}

// status rows: shown, never selected
bool ReadOnly(int id) { return id == kFg || id == kFgState || id == kUpscaler; }

// Page 2 is only the rows whose text says the picture can change. Everything else stays on page 1.
bool LookChanging(int id) {
    return id == kVrs || id == kEpPre || IsEp(id) || id == kRd || id == kPam || id == kSharp || id == kFg || id == kFgState || id == kUpscaler ||
           id == kXLPVR || id == kXSKYR || id == kXFOGT || id == kXCLDR || id == kGR2b || id == kGR1;
}
bool OnPage(int id) {
    return id == kPage || id == kSave || id == kClose || LookChanging(id) == (g_page == 1);
}
const char* FlatPageName() { return g_page ? "2/2 may change the look" : "1/2 same picture"; }

// #34265: these leave Settings and live on the Gameplay / Overlays page (Layout=0). Layout=1 still files them under pDisplay.
// #37433: every non-performance row leaves Settings: frame-gen and upscaler status readouts, the input-to-screen and
// worker-wake diagnostics, and the loading-screen auto-click (#37423). Settings keeps only the performance fixes and their switches.
bool OverlayRow(int id) {
    return id == kFps || id == kFrameTime || id == kSpeed || id == kPos || id == kOffX || id == kOffY || id == kScale ||
           id == kHint || id == kPerfNote || id == kAutoCont || id == kFgState || id == kUpscaler || id == kXTS || id == kXWS;
}

// PS_FRAME_METER is index 7 in Nioh3Training. Its only menu row is Display Overlays > Frame meter settings.
constexpr int kFrameMeterWhat = 7;
constexpr int kKiWindowWhat = 21;  // PS_KI_WINDOW in Nioh3Training (#34558)
constexpr int kBossKiDrainWhat = 3;   // PS_BOSS_KI_DRAIN (#177741)
constexpr int kHoldKiBreakWhat = 11;  // PS_HOLD_KI_BREAK (#177741)
char g_bossKiNote[240] = "";
char g_holdKiNote[240] = "";
int (*g_pstGet)(int) = nullptr;
int (*g_pstSet)(int, int, int) = nullptr;
char g_frameMeterNote[200] = "Boss frame meter. Needs Nioh3Training.";
char g_kiWindowNote[220] = "Whole Ki window in dark blue on the player frame meter. The perfect Ki Pulse part (teal) always shows. Needs Nioh3Training.";
void ResolveFrameMeter() {
    if (g_pstGet && g_pstSet) return;
    static ULONGLONG tried = 0;
    if (tried && Now() - tried < 5000) return;
    tried = Now();
    const HMODULE m = GetModuleHandleW(L"Nioh3Training.asi");
    if (!m) return;
    if (!g_pstGet) g_pstGet = reinterpret_cast<int (*)(int)>(GetProcAddress(m, "Nioh3Training_PracticeStatGet"));
    if (!g_pstSet) g_pstSet = reinterpret_cast<int (*)(int, int, int)>(GetProcAddress(m, "Nioh3Training_PracticeStatSet"));
}
int FrameMeterGet() {
    ResolveFrameMeter();
    return g_pstGet ? g_pstGet(kFrameMeterWhat) : -1;
}
void ChangeFrameMeter() {
    ResolveFrameMeter();
    if (!g_pstSet) {
        snprintf(g_frameMeterNote, sizeof(g_frameMeterNote), "Needs a Nioh3Training.asi with the frame meter.");
        return;
    }
    const int v = g_pstSet(kFrameMeterWhat, -1, 1);  // -1 flips; Training saves its own ini
    if (v < 0) snprintf(g_frameMeterNote, sizeof(g_frameMeterNote), "Needs a Nioh3Training.asi with the frame meter.");
    else snprintf(g_frameMeterNote, sizeof(g_frameMeterNote), v ? "Frame meter ON. Saved in Training." : "Frame meter OFF. Saved in Training.");
}
int KiWindowGet() {
    ResolveFrameMeter();
    return g_pstGet ? g_pstGet(kKiWindowWhat) : -1;
}
void ChangeKiWindow() {
    ResolveFrameMeter();
    if (!g_pstSet) {
        snprintf(g_kiWindowNote, sizeof(g_kiWindowNote), "Needs a Nioh3Training.asi with the Ki window.");
        return;
    }
    const int v = g_pstSet(kKiWindowWhat, -1, 1);
    if (v < 0) snprintf(g_kiWindowNote, sizeof(g_kiWindowNote), "Needs a Nioh3Training.asi with the Ki window.");
    else snprintf(g_kiWindowNote, sizeof(g_kiWindowNote), v ? "Ki window ON. Dark blue on the player frame meter. Saved in Training."
                                                             : "Ki window OFF. The dark blue is hidden. Saved in Training.");
}
// #38437: the rest of Training's frame-meter switches as rows of the "Frame meter settings" page (same PracticeStat flip as the
// Frame meter / Ki window rows; Training saves its own ini). kPsToggleN in menu_pages.h must match this table.
struct PsToggle { int what; const char* label; const char* note; };
const PsToggle kPsToggles[kPsToggleN] = {
    {10, "Player frame meter", "Second bar under the boss meter for your own attacks."},
    {22, "I-frame lane", "Own I-FR row under the PLAYER row showing only the i-frame cells in gold."},
    {23, "Player row", "Draw the PLAYER row. Off keeps the I-FR row."},
    {17, "Negative Ki meter", "Thin bar under a Training boss's Ki bar while its Ki is below 0. Off by default."},
    {18, "Colour key (legend)", "Show the KEY legend under the meter."},
    {19, "Readout line", "The top readout with the frame counts."},
    {20, "Ki lane", "Ki pulse / Ki debt lane on the meter."},
    {24, "Key: Startup", "Legend entry for startup frames."},
    {25, "Key: Active", "Legend entry for active frames."},
    {26, "Key: Recovery", "Legend entry for recovery frames."},
    {27, "Key: Unblockable", "Legend entry for unblockable moves."},
    {28, "Key: Grab", "Legend entry for grabs."},
    {29, "Key: Other", "Legend entries No hit / Pending / Empty."},
    {30, "Key: Timing", "Legend entries Action start / Total frames / Stun."},
    {31, "Key: Ki", "Legend entries Ki Pulse / Ki debt / Perfect."},
    {32, "Key: I-frames", "The four I-FR legend entries."},
};
char g_psNote[200] = "";
int PsGet(int what) {
    ResolveFrameMeter();
    return g_pstGet ? g_pstGet(what) : -1;
}
constexpr int kFrameMeterStyleWhat = 33; // append-only Training PracticeStat ABI
constexpr int kFrameMeterSizeWhat = 34;
void ChangeFrameMeterSize(int dir) {
    const int cur=PsGet(kFrameMeterSizeWhat);
    if(cur<0 || !g_pstSet){snprintf(g_psNote,sizeof g_psNote,"Needs Training with ring sizes.");return;}
    const int next=dir?std::clamp(cur+(dir>0?1:-1),0,2):(cur+1)%3;
    const int v=g_pstSet(kFrameMeterSizeWhat,next,1);
    snprintf(g_psNote,sizeof g_psNote,v<0?"Could not change ring size.":"Ring size saved in Training.");
}
// human #156704: whole-meter size and position (Training PracticeStat 38..40, same steps as Training's PstStep)
constexpr int kFrameMeterScaleWhat = 38, kFrameMeterXWhat = 39, kFrameMeterYWhat = 40;
int FrameMeterPlaceWhat(int id) { return id == kFrameMeterScaleRow ? kFrameMeterScaleWhat : id == kFrameMeterXRow ? kFrameMeterXWhat : id == kFrameMeterYRow ? kFrameMeterYWhat : -1; }
void ChangeFrameMeterPlace(int id, int dir) {
    const int what = FrameMeterPlaceWhat(id), cur = PsGet(what);
    if (what < 0 || !g_pstSet || PsGet(kFrameMeterScaleWhat) <= 0) {  // an older Training answers -1 for ids past its PS_N; scale is never <= 0
        snprintf(g_psNote, sizeof g_psNote, "Needs a newer Nioh3Training with frame meter size and position.");
        return;
    }
    const int v = g_pstSet(what, PstStep(what, cur, dir), 1);
    snprintf(g_psNote, sizeof g_psNote, v < -1 ? "Could not change the frame meter." : "Saved in Training.");
}
void FrameMeterPlaceText(int id, int v, char* out, size_t n) {
    if (id == kFrameMeterScaleRow) { if (v <= 0) snprintf(out, n, "needs newer Training"); else snprintf(out, n, "< %d%% >", v); return; }
    if (v < -1 || (v == -1 && PsGet(kFrameMeterScaleWhat) <= 0)) { snprintf(out, n, "needs newer Training"); return; }
    if (v < 0) snprintf(out, n, "< Auto >"); else snprintf(out, n, "< %d%% >", v);
}
void ChangeFrameMeterStyle(int dir) {
    const int cur = PsGet(kFrameMeterStyleWhat);
    if (cur < 0 || !g_pstSet) {
        snprintf(g_psNote, sizeof(g_psNote), "Needs Nioh3Training with Ring frame meter support.");
        return;
    }
    const int next = dir > 0 ? 1 : dir < 0 ? 0 : !cur;
    const int v = g_pstSet(kFrameMeterStyleWhat, next, 1);
    snprintf(g_psNote, sizeof(g_psNote), v < 0 ? "Could not change frame meter style." :
        v ? "Ring style. Saved in Training." : "Row style. Saved in Training.");
}
// Global Display sky settings share Training's existing persistent stat ABI (#38871).
constexpr int kTimeOfDayWhat = 12, kWeatherWhat = 13;
char g_skyNote[200] = "";
void SkyValueText(int id, int value, char* text, size_t cap) {
    if (value < 0) { snprintf(text, cap, "needs Training"); return; }
    if (!value) { snprintf(text, cap, "Stock"); return; }
    if (id == kTimeOfDayRow) {
        const int minutes = (std::min(value, 48) - 1) * 30;
        const int hour = minutes / 60;
        snprintf(text, cap, "%d:%02d %s", hour % 12 ? hour % 12 : 12, minutes % 60, hour < 12 ? "am" : "pm");
    } else {
        static const char* const names[] = {"Stock", "Clear", "Overcast", "Rain", "Storm", "Snow"};
        snprintf(text, cap, "%s", names[std::min(value, 5)]);
    }
}
void ChangeSky(int id, int dir) {
    const int what = id == kTimeOfDayRow ? kTimeOfDayWhat : kWeatherWhat;
    const int cur = PsGet(what);
    if (cur < 0 || !g_pstSet) { snprintf(g_skyNote, sizeof(g_skyNote), "Needs Nioh3Training with Display time and weather support."); return; }
    // Left/right select; A/Enter restores the area's own authored sky.
    const int next = dir ? std::clamp(cur + (dir > 0 ? 1 : -1), 0, id == kTimeOfDayRow ? 48 : 5) : 0;
    if (next == cur) return;
    const int value = g_pstSet(what, next, 1);
    if (value < 0) { snprintf(g_skyNote, sizeof(g_skyNote), "Could not change this sky setting."); return; }
    char text[32]; SkyValueText(id, value, text, sizeof(text));
    snprintf(g_skyNote, sizeof(g_skyNote), "%s: %s. Saved.", id == kTimeOfDayRow ? "Time of day" : "Weather", text);
}
// human #128100: 'Player log' row = Nioh3Training [Record] PlayerLog + PlayerClock together (Nioh3Training_PlayerLogGet / _PlayerLogSet).
char g_plogNote[200] = "";
int PlayerLogGet() {
    const HMODULE m = GetModuleHandleW(L"Nioh3Training.asi");
    const auto f = m ? reinterpret_cast<int (*)()>(GetProcAddress(m, "Nioh3Training_PlayerLogGet")) : nullptr;
    return f ? f() : -1;
}
void ChangeBossKiDrain(int dir) {  // #177741: same steps as Training's Boss Ki drain (PstStep). A leaves the rate.
    ResolveFrameMeter();
    const int cur = g_pstGet ? g_pstGet(kBossKiDrainWhat) : -1;
    if (cur < 0 || !g_pstSet) { snprintf(g_bossKiNote, sizeof(g_bossKiNote), "Needs Nioh3Training."); return; }
    const int next = PstStep(kBossKiDrainWhat, cur, dir);
    if (next == cur) return;
    const int v = g_pstSet(kBossKiDrainWhat, next, 1);
    if (v < 0) snprintf(g_bossKiNote, sizeof(g_bossKiNote), "Could not change Boss Ki drain.");
    else if (!v) snprintf(g_bossKiNote, sizeof(g_bossKiNote), "Boss Ki drain OFF. Saved. A Boss Match does not use it.");
    else snprintf(g_bossKiNote, sizeof(g_bossKiNote), "Boss Ki drain %d Ki / s. Saved. A Boss Match does not use it.", v);
}
void ChangeHoldKiBreak(int dir) {  // #177741: A flips, Right = ON, Left = OFF. Training PracticeStat 11.
    ResolveFrameMeter();
    if (!g_pstSet) { snprintf(g_holdKiNote, sizeof(g_holdKiNote), "Needs Nioh3Training."); return; }
    const int v = g_pstSet(kHoldKiBreakWhat, dir > 0 ? 1 : dir < 0 ? 0 : -1, 1);
    if (v < 0) snprintf(g_holdKiNote, sizeof(g_holdKiNote), "Needs Nioh3Training.");
    else snprintf(g_holdKiNote, sizeof(g_holdKiNote), v
        ? "Hold Ki break ON. A broken boss stays broken until this is off. Saved. A Boss Match does not use it."
        : "Hold Ki break OFF. A broken boss recovers again. Saved. A Boss Match does not use it.");
}
void ChangePlayerLog(int dir) {  // A flips, Right = ON, Left = OFF
    const HMODULE m = GetModuleHandleW(L"Nioh3Training.asi");
    const auto f = m ? reinterpret_cast<int (*)(int)>(GetProcAddress(m, "Nioh3Training_PlayerLogSet")) : nullptr;
    const int v = f ? f(dir > 0 ? 1 : dir < 0 ? 0 : -1) : -1;
    if (v < 0) snprintf(g_plogNote, sizeof(g_plogNote), "Needs Nioh3Training.asi v1.8.36 or newer, loaded into the game.");
    else snprintf(g_plogNote, sizeof(g_plogNote), v ? "Player log ON: writing Nioh3PlayerLog.txt in the game folder now. Saved." : "Player log OFF. Saved.");
    if (g_log) g_log("MENU: Player log -> %d (#128100)", v);
}
// AI Behaviour tab: Nioh3Training [GroupAI] (group attack turns) and [Reactions] (opening punishes). Training owns the values and
// saves its own ini. kAiRows index = menu row; mod 0 = GroupAI (Nioh3Training_GroupAiGet / _GroupAiSet), 1 = Reactions
// (Nioh3Training_ReactGet / _ReactSet); what = that module's index (-1 = Live, -2 = Reset counters, -3 = section header).
struct AiRow { int what; const char* label; int step, lo, hi; const char* unit; const char* what_txt; const char* effect_txt; int mod; };
// User 2026-12-07: the AI tab is ONE checkbox for the whole AI overhaul (Nioh3Training [AiMaster] Enable). mod 3 = that master switch.
// OFF = stock enemies and no extra spawns; ON = every signed-off feature runs. The per-feature slider rows are kept below in kAiRowsSliders (inside #if 0)
// so they can be re-added later: change kAiRowN back to 62 in menu_pages.h, rename kAiRowsSliders to kAiRows and remove the #if 0 / #endif pair.
const AiRow kAiRows[kAiRowN] = {
    {0, "Enemy AI overhaul", 0, 0, 1, "",
     "On: all enemy AI changes and extra spawns run (group attack turns, punishes, flanking, boss deflect, extra enemies, elite camps, Ki regen). Off: stock game, no extra spawns.",
     "A switches; Right = ON, Left = OFF. Applies at once; enemies already added stay until you reload or rest. Saved.", 3},
};
#if 0  // slider rows, kept for later (see above)
const AiRow kAiRowsSliders[62] = {
    {0, "Group attack turns", 0, 0, 1, "",
     "On: several enemies may attack you at once (up to the cap), one after another. Off: stock, one enemy at a time.",
     "A switches; Right = ON, Left = OFF. Applies at once. Saved."},
    {1, "Max melee attackers", 1, 1, 6, "",
     "How many enemies may be mid-attack on you at the same time. 1 = stock.",
     "Left / Right changes. Applies at once. Saved."},
    {2, "Melee ring", 50, 300, 2000, " cm",
     "Only attackers within this distance of you count toward the cap. Larger = lunging enemies count sooner.",
     "Left / Right in 50 cm steps. Applies at once. Saved."},
    {3, "Outer ring", 100, 400, 4000, " cm",
     "An enemy further away than this is never held back: archers and gunners fire on their own timers.",
     "Left / Right in 100 cm steps. Applies at once. Saved."},
    {4, "Stagger", 50, 0, 1500, " ms",
     "Shortest gap between two different enemies starting an attack, so hits arrive one after another. 0 = off.",
     "Left / Right in 50 ms steps. Applies at once. Saved."},
    {5, "Far enemies keep pace", 0, 0, 1, "",
     "On: enemies further back count down to their next attack as fast as the nearest one (the game slows them by distance).",
     "A switches. Applies at once. Saved."},
    {7, "Leave friendly yokai alone", 0, 0, 1, "",
     "On: Scampuss, Sudama, Kodama, Nurikabe and yokai field bosses in their own boss fight keep the game's turn rules.",
     "A switches. Applies at once. Saved."},
    {8, "Yasha aggression", 25, 25, 500, "%",
     "How fast Yasha counts down to her next attack. 100% = stock, 200% = twice as fast. Includes her side-mission boss version.",
     "Left / Right in 25% steps. Applies at once. Saved. Other types: Nioh3Training.ini [GroupAI] Aggression."},
    {6, "Log counters", 0, 0, 1, "",
     "Writes a GROUPAI counter line to Nioh3Training.log every 10 s while enemies fight you.",
     "A switches. Saved."},
    {-1, "Live", 0, 0, 0, "",
     "Since the last reset: attacks held back by the cap / by the stagger, and attacks let through that stock would have cancelled.",
     "Read only. Fight a group to see it move."},
    {-2, "Reset live counters", 0, 0, 0, "",
     "Sets the Live numbers back to 0.",
     "A resets."},
    // ---- Reactions (Nioh3Training [Reactions]); mod = 1
    {-3, "Reactions: punish openings", 0, 0, 0, "",
     "Enemies punish openings you give them: heal, talisman, items, ninjutsu, weapon switch, bow aim. One roll per opening.",
     "The rows below change it live. Range, tolerance and triggers: Nioh3Training.ini [Reactions].", 1},
    {0, "Punish openings", 0, 0, 1, "",
     "On: after an opening, one free nearby enemy may start one of its own quick attacks. Never cuts an enemy's own attack.",
     "A switches; Right = ON, Left = OFF. Applies at once. Saved.", 1},
    {1, "Chance, 1 enemy near", 5, 0, 100, "%",
     "Chance that an opening is punished when only one enemy is engaged with you.",
     "Left / Right in 5% steps. Applies at once. Saved.", 1},
    {2, "Chance, 2 enemies near", 5, 0, 100, "%",
     "Chance when two enemies are engaged (lower, because two enemies already press harder).",
     "Left / Right in 5% steps. Applies at once. Saved.", 1},
    {3, "Chance, 3+ enemies near", 5, 0, 100, "%",
     "Chance when three or more enemies are engaged.",
     "Left / Right in 5% steps. Applies at once. Saved.", 1},
    {4, "Reaction delay", 50, 0, 1000, " ms",
     "Time between your opening and the enemy starting its punish. Lower = sharper, higher = more forgiving.",
     "Left / Right in 50 ms steps. Applies at once. Saved.", 1},
    {5, "Punish range", 50, 300, 2000, " cm",
     "Only enemies this close may punish. A punish whose move cannot reach is never forced.",
     "Left / Right in 50 cm steps. Applies at once. Saved.", 1},
    {6, "Per-enemy cooldown", 500, 0, 30000, " ms",
     "Shortest time between two punishes by the same enemy.",
     "Left / Right in 500 ms steps. Applies at once. Saved.", 1},
    {7, "Group cooldown", 250, 0, 10000, " ms",
     "Shortest time between two punishes by anyone in the group.",
     "Left / Right in 250 ms steps. Applies at once. Saved.", 1},
    {8, "Busy enemies", 1, 0, 2, "",
     "Strict: only enemies doing nothing may punish. Relaxed: also enemies recovering after their last hit. Off: anyone.",
     "Left / Right changes. Applies at once. Saved.", 1},
    {9, "Wait for a free enemy", 50, 0, 2000, " ms",
     "If every nearby enemy is mid-attack, wait this long for one to be free, then let the opening go.",
     "Left / Right in 50 ms steps. Applies at once. Saved.", 1},
    {13, "Learn attack distances", 0, 0, 1, "",
     "On: records the distance each enemy type starts its attacks from, so punishes use moves that reach.",
     "A switches. Saved in Nioh3Training_reactions_learned.tsv.", 1},
    {17, "Bosses punish too", 0, 0, 1, "",
     "On: enemies with a boss health bar (e.g. side-mission boss versions of Yasha, Yoki) may punish too. Yokai field bosses never do.",
     "A switches. Applies at once. Saved.", 1},
    {14, "Log punishes", 0, 0, 1, "",
     "Writes one REACT line per punish (or why none happened) to Nioh3Training.log.",
     "A switches. Saved.", 1},
    {-1, "Live", 0, 0, 0, "",
     "Since the last reset: openings seen, punishes forced, and openings let go (roll, too far, everyone busy).",
     "Read only. Heal near a group to see it move.", 1},
    {-2, "Reset live counters", 0, 0, 0, "",
     "Sets the Reactions Live numbers back to 0.",
     "A resets.", 1},
    // ---- Squad rules (Nioh3Training [SquadRules], DESIGN 10.4); mod = 2. Chances / cooldowns: ini or the 'sq' command
    {-3, "Squad rules: teamwork", 0, 0, 0, "",
     "Tag-team rules: enemies cover each other, punish turtling, whiffs and kiting, respect a big ally's swing. Each rule has its own switch.",
     "Hold rules need Group attack turns ON. Chances and cooldowns: Nioh3Training.ini [SquadRules].", 2},
    {0, "Squad rules", 0, 0, 1, "", "Master switch for every rule below.", "A switches. Applies at once. Saved.", 2},
    {2, "Whiff punish (9)", 0, 0, 1, "", "Your heavy attack's recovery gets punished by the nearest free enemy.", "A switches. Applies at once. Saved.", 2},
    {3, "Bow spacing (10)", 0, 0, 1, "", "While you aim a bow or gun, everyone but the nearest enemy waits.", "A switches. Applies at once. Saved.", 2},
    {4, "Finisher (11)", 0, 0, 1, "", "When your Ki breaks or HP is critical, one enemy goes for you; the others wait a moment.", "A switches. Applies at once. Saved.", 2},
    {5, "Landing punish (12)", 0, 0, 1, "", "Landing from a jump next to an enemy can get punished.", "A switches. Applies at once. Saved.", 2},
    {6, "Read the roll (13)", 0, 0, 1, "", "Dodge the same way three times and an enemy uses a late-hitting attack.", "A switches. Applies at once. Saved.", 2},
    {7, "Anti-turtle (17)", 0, 0, 1, "", "Guard too long while pressed: a nearby enemy grabs, and one fewer enemy swings.", "A switches. Applies at once. Saved.", 2},
    {8, "Anti-kite (19)", 0, 0, 1, "", "Keep running at range: a shooter fires and one melee closes in.", "A switches. Applies at once. Saved.", 2},
    {9, "Block and grab (20)", 0, 0, 1, "", "Guard while one enemy attacks: a different enemy may grab.", "A switches. Applies at once. Saved.", 2},
    {10, "Cross-fire (21)", 0, 0, 1, "", "When a melee enemy swings, a free shooter fires too.", "A switches. Applies at once. Saved.", 2},
    {11, "Protect the archer (22)", 0, 0, 1, "", "Close on a ranged enemy and a nearby melee enemy steps in.", "A switches. Applies at once. Saved.", 2},
    {12, "Ally down (25)", 0, 0, 1, "", "When an enemy dies, the others hesitate briefly, or one rushes you.", "A switches. Applies at once. Saved.", 2},
    {13, "Give the big one room (32)", 0, 0, 1, "", "Human enemies hold back while a big yokai swings near them.", "A switches. Applies at once. Saved.", 2},
    {14, "Use the beast (33)", 0, 0, 1, "", "Dodge a big yokai's heavy and a human enemy punishes the dodge.", "A switches. Applies at once. Saved.", 2},
    {15, "Beast frenzy (38)", 0, 0, 1, "", "A dog or gaki near a fallen human enemy attacks at once.", "A switches. Applies at once. Saved.", 2},
    {16, "Tunnel-vision interrupt (39)", 0, 0, 1, "", "Keep hitting one enemy and another one interrupts you from the side.", "A switches. Applies at once. Saved.", 2},
    {17, "Chase lane (41)", 0, 0, 1, "", "Back away from the group and one enemy chases with its longest move.", "A switches. Applies at once. Saved.", 2},
    {18, "Mermaid heal grab (49)", 0, 0, 1, "", "A wounded Mermaid in reach goes for its healing grab.", "A switches. Applies at once. Saved.", 2},
    {19, "Flank fairness (42)", 0, 0, 1, "", "An enemy behind you waits while another one is on you.", "A switches. Applies at once. Saved.", 2},
    {100, "Heavy feint (15)", 0, 0, 1, "", "A heavy enemy in its wind-up cancels into a quiet move when you commit early.", "A switches. Applies at once. Saved.", 2},
    {101, "Poke to heavy (18)", 0, 0, 1, "", "Block three pokes in a row and the nearest enemy with a heavy move uses it.", "A switches. Applies at once. Saved.", 2},
    {102, "Feint and grab (24)", 0, 0, 1, "", "You guard while one enemy winds up: it cancels and another grabs.", "A switches. Applies at once. Saved.", 2},
    {103, "Hunting pack (34)", 0, 0, 1, "", "You attack a human enemy: a dog or gaki off your facing pokes you.", "A switches. Applies at once. Saved.", 2},
    {104, "Hold him down (35)", 0, 0, 1, "", "A big yokai starts a grab: nearby human enemies wait for it.", "A switches. Applies at once. Saved.", 2},
    {105, "Don't eat the charge (2)", 0, 0, 1, "", "You start a slow heavy: the nearest free enemy pokes before it lands.", "A switches. Applies at once. Saved.", 2},
    {106, "Break the loop (16)", 0, 0, 1, "", "Repeat the same attack three times and the nearest enemy steps out of it.", "A switches. Applies at once. Saved.", 2},
    {107, "Tag out (23)", 0, 0, 1, "", "An enemy that attacked twice backs off and a waiting one pokes shortly after.", "A switches. Applies at once. Saved.", 2},
    {108, "Wounded retreat (28)", 0, 0, 1, "", "A human enemy under 25% HP backs off and another covers.", "A switches. Applies at once. Saved.", 2},
    {109, "Mage behind the wall (36)", 0, 0, 1, "", "Within 5 m of a big yokai, a ranged enemy 6 m or more away fires.", "A switches. Applies at once. Saved.", 2},
    {110, "Off-angle (27)", 0, 0, 1, "", "Two enemies already press your front: a spare human enemy off your front darts in with a quick poke.", "A switches. Applies at once. Saved.", 2},
    {86, "Observe enemies", 0, 0, 1, "", "Logging only: per enemy move, distances, group make-up and state changes (Gaki growth, Imp to Oni) to Nioh3Training.log and Nioh3Training_observe.tsv.", "A switches. Applies at once. Saved. Changes nothing in the game.", 2},
    {1, "Log squad rules", 0, 0, 1, "", "Writes one SQUAD line per rule firing (or why not) to Nioh3Training.log.", "A switches. Saved.", 2},
    {-1, "Live", 0, 0, 0, "", "Since the last reset: rule firings (forced moves) and holds.", "Read only.", 2},
    {-2, "Reset live counters", 0, 0, 0, "", "Sets the squad Live numbers back to 0.", "A resets.", 2},
};
#endif  // slider rows
char g_aiNote[200] = "";
int (*g_aiGet)(int) = nullptr;
int (*g_aiSet)(int, int, int) = nullptr;
bool ResolveAi() {
    if (g_aiGet && g_aiSet) return true;
    const HMODULE m = GetModuleHandleW(L"Nioh3Training.asi");
    if (!m) return false;
    g_aiGet = reinterpret_cast<int (*)(int)>(GetProcAddress(m, "Nioh3Training_GroupAiGet"));
    g_aiSet = reinterpret_cast<int (*)(int, int, int)>(GetProcAddress(m, "Nioh3Training_GroupAiSet"));
    return g_aiGet && g_aiSet;
}
int AiGet(int what) { return ResolveAi() ? g_aiGet(what) : -1; }
int (*g_rxGet)(int) = nullptr;
int (*g_rxSet)(int, int, int) = nullptr;
bool ResolveRx() {
    if (g_rxGet && g_rxSet) return true;
    const HMODULE m = GetModuleHandleW(L"Nioh3Training.asi");
    if (!m) return false;
    g_rxGet = reinterpret_cast<int (*)(int)>(GetProcAddress(m, "Nioh3Training_ReactGet"));
    g_rxSet = reinterpret_cast<int (*)(int, int, int)>(GetProcAddress(m, "Nioh3Training_ReactSet"));
    return g_rxGet && g_rxSet;
}
int RxGet(int what) { return ResolveRx() ? g_rxGet(what) : -1; }
int (*g_sqGet)(int) = nullptr;
int (*g_sqSet)(int, int, int) = nullptr;
bool ResolveSq() {
    if (g_sqGet && g_sqSet) return true;
    const HMODULE m = GetModuleHandleW(L"Nioh3Training.asi");
    if (!m) return false;
    g_sqGet = reinterpret_cast<int (*)(int)>(GetProcAddress(m, "Nioh3Training_SquadGet"));
    g_sqSet = reinterpret_cast<int (*)(int, int, int)>(GetProcAddress(m, "Nioh3Training_SquadSet"));
    return g_sqGet && g_sqSet;
}
int SqGet(int what) { return ResolveSq() ? g_sqGet(what) : -1; }
int (*g_amGet)() = nullptr;
int (*g_amSet)(int, int) = nullptr;
bool ResolveAm() {  // Nioh3Training_AiMasterGet / _AiMasterSet: the one AI switch
    if (g_amGet && g_amSet) return true;
    const HMODULE m = GetModuleHandleW(L"Nioh3Training.asi");
    if (!m) return false;
    g_amGet = reinterpret_cast<int (*)()>(GetProcAddress(m, "Nioh3Training_AiMasterGet"));
    g_amSet = reinterpret_cast<int (*)(int, int)>(GetProcAddress(m, "Nioh3Training_AiMasterSet"));
    return g_amGet && g_amSet;
}
int AmGet() { return ResolveAm() ? g_amGet() : -1; }
int AiRowGet(const AiRow& r, int what) { return r.mod == 3 ? AmGet() : r.mod == 2 ? SqGet(what) : r.mod ? RxGet(what) : AiGet(what); }
void AiValueText(int index, char* text, size_t cap) {
    const AiRow& r = kAiRows[index];
    if (r.mod == 3) { const int v = AmGet(); snprintf(text, cap, v < 0 ? "needs a newer Training" : v ? "ON" : "OFF"); return; }
    if (r.what == -3) { text[0] = 0; return; }
    if (r.what == -2) { snprintf(text, cap, "A: reset"); return; }
    if (r.what == -1 && r.mod == 2) {
        if (SqGet(84) < 0) { snprintf(text, cap, "needs Training with squad rules"); return; }
        snprintf(text, cap, "rules on %d | forced %d | holds %d", SqGet(85), SqGet(81), SqGet(80));
        return;
    }
    if (r.what == -1 && r.mod) {
        if (RxGet(20) < 0) { snprintf(text, cap, "needs Training with Reactions"); return; }
        snprintf(text, cap, "openings %d | punished %d | let go %d", RxGet(21), RxGet(23), RxGet(22) + RxGet(26) + RxGet(27) + RxGet(29) + RxGet(30));
        return;
    }
    if (r.what == -1) {
        if (AiGet(20) < 0) { snprintf(text, cap, AiGet(0) < 0 ? "needs Training" : "hook refused (see log)"); return; }
        snprintf(text, cap, "held %d + %d | let through %d", AiGet(23), AiGet(24), AiGet(25));
        return;
    }
    const int v = AiRowGet(r, r.what);
    if (v < 0) { snprintf(text, cap, r.mod == 2 ? "needs Training with squad rules" : r.mod ? "needs Training with Reactions" : AiGet(0) >= 0 ? "needs a newer Training" : "needs Training"); return; }
    if (r.step == 0) { snprintf(text, cap, v ? "ON" : "OFF"); return; }
    if (r.mod == 1 && r.what == 8) { snprintf(text, cap, v == 0 ? "off" : v == 1 ? "strict" : "relaxed"); return; }
    if (!r.mod && r.what == 1 && v == 1) { snprintf(text, cap, "1 (stock)"); return; }
    if (!r.mod && r.what == 4 && v == 0) { snprintf(text, cap, "off"); return; }
    if (!r.mod && r.what == 8 && v == 100) { snprintf(text, cap, "100%% (stock)"); return; }
    snprintf(text, cap, "%d%s", v, r.unit);
}
void ChangeAi(int index, int dir) {  // switches: A flips, Right = ON, Left = OFF; numbers: Left / Right step
    const AiRow& r = kAiRows[index];
    if (r.mod == 3) {  // the one AI switch: A flips, Right = ON, Left = OFF
        if (!ResolveAm()) { snprintf(g_aiNote, sizeof(g_aiNote), "Needs a Nioh3Training.asi with the AI master switch, loaded into the game."); return; }
        const int v = g_amSet(dir > 0 ? 1 : dir < 0 ? 0 : -1, 1);
        snprintf(g_aiNote, sizeof(g_aiNote), v < 0 ? "Could not change the AI switch." : v ? "Enemy AI overhaul ON. Saved." : "Enemy AI overhaul OFF: stock enemies, no extra spawns. Saved.");
        if (g_log) g_log("MENU: Enemy AI overhaul -> %d", v);
        return;
    }
    if (r.what == -3) return;
    if (r.mod == 2 ? !ResolveSq() : r.mod ? !ResolveRx() : !ResolveAi()) {
        snprintf(g_aiNote, sizeof(g_aiNote), r.mod == 2 ? "Needs a Nioh3Training.asi with squad rules, loaded into the game." : r.mod ? "Needs a Nioh3Training.asi with Reactions, loaded into the game."
                                                   : "Needs a Nioh3Training.asi with group attack turns, loaded into the game.");
        return;
    }
    int (*get)(int) = r.mod == 2 ? g_sqGet : r.mod ? g_rxGet : g_aiGet;
    int (*set)(int, int, int) = r.mod == 2 ? g_sqSet : r.mod ? g_rxSet : g_aiSet;
    if (r.what == -1) return;
    if (r.what == -2) { if (dir == 0) { set(r.mod == 2 ? 80 : 21, 0, 0); snprintf(g_aiNote, sizeof(g_aiNote), "Live counters reset."); } return; }
    const int cur = get(r.what);
    int next;
    if (r.step == 0) next = dir > 0 ? 1 : dir < 0 ? 0 : -1;
    else {
        if (dir == 0) return;
        next = std::clamp(cur + (dir > 0 ? r.step : -r.step), r.lo, r.hi);
        if (next == cur) return;
    }
    const int v = set(r.what, next, 1);
    if (v < 0) { snprintf(g_aiNote, sizeof(g_aiNote), "Could not change this setting."); return; }
    char text[48]; AiValueText(index, text, sizeof(text));
    snprintf(g_aiNote, sizeof(g_aiNote), "%s: %s. Saved.", r.label, text);
    if (g_log) g_log("MENU: AI Behaviour %s -> %d", r.label, v);
}
void ChangePs(int index) {
    ResolveFrameMeter();
    const PsToggle& t = kPsToggles[index];
    const int v = g_pstSet ? g_pstSet(t.what, -1, 1) : -1;
    if (v < 0) snprintf(g_psNote, sizeof(g_psNote), "Needs a Nioh3Training.asi with this switch.");
    else snprintf(g_psNote, sizeof(g_psNote), "%s %s. Saved in Training.", t.label, v ? "ON" : "OFF");
}
// 'All frame rows' / 'All key indicators' masters (were Practice hub rows, human #38180): same Training settings
// as the Practice masters were. State 1 = all ON, 0 = all OFF, 2 = mixed, -1 = Training missing or too old.
constexpr int kPsRowSet[] = {7, 10, 23, 22};                       // boss meter, player meter, Player row, I-frame lane
constexpr int kPsKeySet[] = {18, 24, 25, 26, 27, 28, 29, 30, 31, 32};  // legend + every KEY entry group
int PsMasterState(bool keys) {
    const int* set = keys ? kPsKeySet : kPsRowSet;
    const int n = keys ? (int)(sizeof(kPsKeySet) / sizeof(*kPsKeySet)) : (int)(sizeof(kPsRowSet) / sizeof(*kPsRowSet));
    int on = 0, off = 0;
    for (int i = 0; i < n; ++i) { const int v = PsGet(set[i]); if (v < 0) return -1; (v ? on : off)++; }
    return !off ? 1 : !on ? 0 : 2;
}
void ChangePsMaster(bool keys, int dir) {
    const int st = PsMasterState(keys);
    if (st < 0 || !g_pstSet) { snprintf(g_psNote, sizeof(g_psNote), "Needs a newer Nioh3Training.asi."); return; }
    const int want = dir > 0 ? 1 : dir < 0 ? 0 : st == 1 ? 0 : 1;
    const int* set = keys ? kPsKeySet : kPsRowSet;
    const int n = keys ? (int)(sizeof(kPsKeySet) / sizeof(*kPsKeySet)) : (int)(sizeof(kPsRowSet) / sizeof(*kPsRowSet));
    for (int i = 0; i < n; ++i) g_pstSet(set[i], want, 1);
    snprintf(g_psNote, sizeof(g_psNote), keys ? "All key indicators %s (the KEY under the meter and every entry). Saved in Training."
                                              : "All frame rows %s (boss, player, i-frames). Saved in Training.", want ? "ON" : "OFF");
}

// #38437 / human #43461: snapshot, then open the report folder and the website.
char g_reportNote[300] = "A: save a snapshot, open its folder, and open the report website.";
void DoReport() {
    char path[520] = {};
    const bool ok = crashreport::Snapshot(path, sizeof(path));
    const bool clip = crashreport::CopyReportUrl();
    crashreport::OpenReportUrl();
    // Wine's Explorer covers the game. Same rule as the Update row: no folder window under Wine/Proton.
    const bool wine = updatecheck::RunningUnderWine();
    if (!wine) crashreport::OpenReportFolder(ok ? path : nullptr);
    if (ok && wine)
        snprintf(g_reportNote, sizeof(g_reportNote), "Saved %s. Opened %s. Folder skipped under Wine/Proton%s", path, crashreport::ReportUrl(), clip ? "." : " (clipboard failed).");
    else if (ok)
        snprintf(g_reportNote, sizeof(g_reportNote), "Saved %s. Opened the folder and %s%s", path, crashreport::ReportUrl(), clip ? "." : " (clipboard failed).");
    else if (wine)
        snprintf(g_reportNote, sizeof(g_reportNote), "Snapshot failed (crash reports off?). Opened %s. Folder skipped under Wine/Proton.", crashreport::ReportUrl());
    else
        snprintf(g_reportNote, sizeof(g_reportNote), "Snapshot failed (crash reports off?). Opened the folder and %s.", crashreport::ReportUrl());
    MLOG("Report row: %s", g_reportNote);
}

// human #45507: 'Reverse Mods' row = 'Restore Vanilla Game.cmd' from inside the game. Renames the loader and the .asi files
// to *.mod-off (saves and ini files stay), so the NEXT start is the normal game. Windows and Wine both allow renaming a
// loaded module; this session keeps the mod until the game closes. Pressing it again while the mod is off puts it back.
namespace reversemods {
const wchar_t* const kFiles[] = {L"dinput8.dll", L"Nioh3EngineFix.asi", L"Nioh3BossRematch.asi", L"Nioh3Training.asi", L"Nioh3CamKiProbe.asi"};
inline bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
inline std::wstring GameDir() {
    wchar_t exe[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe, n);
    const size_t slash = dir.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : dir.substr(0, slash + 1);
}
// The mod counts as off when the loader is parked and not present.
inline bool IsOff(const std::wstring& dir) { return !Exists(dir + kFiles[0]) && Exists(dir + kFiles[0] + L".mod-off"); }
// off=true parks every present file, off=false brings every parked file back. Returns files moved, or -1 after undoing a
// partial move (a target already there, or a rename refused), so the folder is never left half on / half off.
inline int Move(const std::wstring& dir, bool off) {
    int moved = 0; const wchar_t* done[sizeof(kFiles) / sizeof(kFiles[0])] = {};
    for (const wchar_t* f : kFiles) {
        const std::wstring on = dir + f, parked = on + L".mod-off";
        const std::wstring& from = off ? on : parked; const std::wstring& to = off ? parked : on;
        if (!Exists(from)) continue;
        if (Exists(to) || !MoveFileExW(from.c_str(), to.c_str(), 0)) {
            for (int i = moved - 1; i >= 0; --i) {
                const std::wstring a = dir + done[i], b = a + L".mod-off";
                MoveFileExW(off ? b.c_str() : a.c_str(), off ? a.c_str() : b.c_str(), 0);
            }
            return -1;
        }
        done[moved++] = f;
    }
    return moved;
}
}  // namespace reversemods
char g_reverseNote[200] = "A twice: mod OFF from the next start. Saves stay.";
uint64_t g_reverseConfirmAt = 0;
std::wstring g_reverseDir;  // tests point this at a temp folder; empty = the game folder
void DoReverseMods(uint64_t now) {
    const std::wstring dir = g_reverseDir.empty() ? reversemods::GameDir() : g_reverseDir;
    const bool off = !reversemods::IsOff(dir);
    if (!g_reverseConfirmAt || now - g_reverseConfirmAt > 5000) {
        g_reverseConfirmAt = now ? now : 1;
        snprintf(g_reverseNote, sizeof(g_reverseNote), "%s", off ? "Press A again: mod OFF from the next start."
                                                                 : "Press A again: mod back ON from the next start.");
        return;
    }
    g_reverseConfirmAt = 0;
    const int moved = reversemods::Move(dir, off);
    if (moved < 0) snprintf(g_reverseNote, sizeof(g_reverseNote), "Rename failed, nothing changed. Use '%s' instead.", off ? "Restore Vanilla Game" : "Put the mod back");
    else if (off) snprintf(g_reverseNote, sizeof(g_reverseNote), "%s", moved ? "Mod is OFF from the next start. A twice here: back ON."
                                                                           : "No mod files found to turn off.");
    else snprintf(g_reverseNote, sizeof(g_reverseNote), "%s", moved ? "Mod is back ON from the next start." : "No parked mod files found.");
    MLOG("Reverse Mods row: %s (%d files)", off ? "off" : "on", moved);
}

int HideHudSettingRow() {  // #44871: Display Overlays row for [Menu] HideGameHud
    for (int i = 0; i < kConfigN; ++i) if (!strcmp(kConfigSettings[i].key, "HideGameHud")) return kSettingRow + i;
    return -1;
}
bool IsInputDisplayKey(const char* key) { return key && (strncmp(key, "InputDisplay", 12) == 0 || strcmp(key, "PadDebug") == 0); }  // #98294 pad debug lives on Input display
int PadDebugSettingRow() {
    for (int i = 0; i < kConfigN; ++i) if (!strcmp(kConfigSettings[i].key, "PadDebug")) return kSettingRow + i;
    return -1;
}
bool IsControllerOnlyKey(const char* key) { return key && (strncmp(key, "ControllerDisplay", 17) == 0 || strcmp(key, "ButtonStyle") == 0); }
// #109970: the loading fixes (catalog rows, next launch) also live on Settings > CPU in layout 0, where catalog pages are not reachable
bool IsLoadFixKey(const char* key) {
    return key && (strcmp(key, "PollFix") == 0 || strcmp(key, "RC") == 0 || strcmp(key, "Inflate") == 0 || strcmp(key, "FileLinger") == 0 || strcmp(key, "LW") == 0 ||
                   strcmp(key, "MLM") == 0 || strcmp(key, "TSQ") == 0 || strcmp(key, "TSM") == 0 || strcmp(key, "UTM") == 0 ||
                   strcmp(key, "WF") == 0 || strcmp(key, "J2") == 0 || strcmp(key, "SFA") == 0 || strcmp(key, "SFB") == 0 ||
                   strcmp(key, "LRL") == 0 || strcmp(key, "OPF") == 0 || strcmp(key, "MeshletCap") == 0 || strcmp(key, "HybridPin") == 0);
}
bool IsGpuOptKey(const char* key) { return key && (strcmp(key, "DXB") == 0 || strcmp(key, "GpuUploadHeap") == 0); }
// #121260: the held attack fix row also lives on Settings > Game in layout 0, where the General catalog page is not reachable
bool IsGameFixKey(const char* section, const char* key) {
    if (!section || !key) return false;
    if (!strcmp(section, "Menu")) return !strcmp(key, "GameMenuRepeat") || !strcmp(key, "GameMenuRepeatSpeed");  // #137071
    return strcmp(section, "General") == 0 && (!strcmp(key, "HoldKeyGap") || !strcmp(key, "AiStepReal") || !strcmp(key, "AiApproachReal") || !strcmp(key, "FullRate120"));  // #177741 Game toggles; #196781 AiApproachReal
}
// Settings sub-page of a performance row (layout 0): CPU / GPU / Game / Frame Gen; -1 = not a Settings row
int SetGroup(int id) {
    if (id == kF1 || id == kFgWine || id == kFgQueue || id == kFg || id == kFgState || id == kUpscaler) return pFrameGen;  // #38461: frame-gen rows live only in Settings > Frame Gen
    if (id == kEpPre) return -1;  // #43269: preset is the first row of Optimizations, not a row inside GPU
    if (id == kRd || id == kPam || id == kSharp) return pSGpu;  // #67225 / #67772: with the other look rows, not on the camera page
    if (id == kVrr || id == kHitStop || id == kLat || id == kFrameWarp || id == kWorkerCap || id == kP12 || id == kFreeze) return pSGame;
    if (id == kEp9 || OverlayRow(id) || id == kPage || id == kSave || id == kClose || id == kL1Wine || id == kFwp) return (id == kL1Wine || id == kFwp) ? pSCpu : -1;
    const int sp = SettingsPage(id);
    if (id == kGpu || sp == pGpu || sp == pProton || sp == pExtra) return pSGpu;
    if (sp == pCpu || sp == pScheduling || sp == pSafe) return pSCpu;
    return -1;
}

std::string g_saveName;int g_saveConfirm=0;uint64_t g_saveConfirmAt=0;
// human #150388 / TASK #150390: Patch notes tab. The player's own report references (Nioh3Reports\reports.log beside the mod) are read
// when the tab opens, so a release that answers one of them says "YOUR report".
std::vector<std::string> g_patchOwn;
constexpr size_t kPatchCols = 54;  // panel is 58 columns; "> " prefix + 2 spare
void LoadPatchOwnRefs() {
    g_patchOwn = patchnotes::ParseOwnRefs(reportsend::ReadOwnLog());  // reportsend owns reports.log (#150889)
}
std::vector<patchnotes::Line> PatchLines() {
    if (g_patchRel < 0 || g_patchRel >= patchnotes::kReleaseN) return {};
    std::vector<patchnotes::Line> v = patchnotes::Lines(patchnotes::kReleases[g_patchRel], g_patchOwn, kPatchCols);
    if (v.size() > (size_t)kPatchLineMax) v.resize(kPatchLineMax);
    return v;
}
int PageRowsBody(int* out, bool selectable) {
    int n = 0;
    auto add = [&](int id) { out[n++] = id; };
    if (g_pages.page == pAiBehaviour) {
        for (int i = 0; i < kAiRowN; ++i) add(kAiRowFirst + i);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pPatchNotes) {
        for (int i = 0; i < patchnotes::kReleaseN; ++i) add(kPatchRelFirst + i);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pPatchRelease) {
        const int lines = (int)PatchLines().size();
        for (int i = 0; i < lines; ++i) add(kPatchLineFirst + i);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pVrsTune) {
        add(kVrsRowFirst + vrsmenu::kRowStrength);  // #150941 first: the one slider
        add(kVrsRowFirst + vrsmenu::kRowLevel);
        add(kVrsRowFirst + vrsmenu::kRowAdvanced);
        if (g_vrsAdvanced) for (int i = vrsmenu::kRowAdvanced + 1; i < vrsmenu::kRowReset; ++i) add(kVrsRowFirst + i);
        add(kVrsRowFirst + vrsmenu::kRowReset);
        add(kBackRow);
        return n;
    }
    if(g_pages.page==pSaveFiles||g_pages.page==pSaveActions){
        if(savefiles::Pending())add(kSaveCancelRow);
        else if(savefiles::Allowed()){
            if(g_pages.page==pSaveFiles){
                for(int i=0;i<savefiles::SlotCount();++i)add(kSaveNamedFirst+i);
                add(kSaveBackupRow);add(kSaveRefreshRow);add(kSaveOpenRow);
            }else if(!g_saveName.empty()){add(kSaveSwitchRow);if(savefiles::LiveAvailable())add(kSaveLiveRow);}
        }
        add(kBackRow);return n;
    }
    if (!g_cfg.layout) {
        // #38437 first screen: Boss Matches, Practice, Display Overlays, Camera settings, Settings, Close.
        const int pg = g_pages.page;
        if (pg == pSettings) {  // #43269: preset first, then the CPU / GPU / Game / Frame Gen groups
            if (Visible(kEpPre)) add(kEpPre);
            for (int p : {pSCpu, pSGpu, pSGame, pFrameGen}) add(kPageRow + p);
            add(kSave);
            add(kBackRow);
            return n;
        }
        if (pg == pSCpu || pg == pSGpu || pg == pSGame || pg == pFrameGen) {
            for (const auto& row : kOrder)
                if (SetGroup(row.id) == pg && Visible(row.id) && (!selectable || !ReadOnly(row.id))) {
                    add(row.id);
                    // #79450 no values page: the switch alone, On = All + 2x2 with characters and skinned models sharp
                }
            if (pg == pSCpu)
                for (int i = 0; i < kConfigN; ++i)
                    if (!strcmp(kConfigSettings[i].section, "Patches") && IsLoadFixKey(kConfigSettings[i].key)) add(kSettingRow + i);
            if (pg == pSGpu)
                for (int i = 0; i < kConfigN; ++i)
                    if (!strcmp(kConfigSettings[i].section, "Patches") && IsGpuOptKey(kConfigSettings[i].key)) add(kSettingRow + i);
            if (pg == pSGame)
                for (int i = 0; i < kConfigN; ++i)
                    if (IsGameFixKey(kConfigSettings[i].section, kConfigSettings[i].key)) add(kSettingRow + i);
            if (pg == pSGame) {  // #177741: same Game page as the Boss Ki fix and full 120 toggles
                add(kBossKiDrainRow);
                add(kHoldKiBreakRow);
                add(kPlayerLogRow);  // human #128100
            }
            add(kBackRow);
            return n;
        }
        if (pg == pDisplay) {
            for (int p : {pOvController, pOvFrameMeter, pOvInput, pOvFps}) add(kPageRow + p);
            add(kTimeOfDayRow); add(kWeatherRow);
            for (int i = 0; i < kLookRowN; ++i) add(kLookRowFirst + i);  // #194017 color filter
            if (HideHudSettingRow() >= 0) add(kPageRow + pOvHud);  // one 'Game HUD >' row; the master + per-part rows live on that page
            for (int i = 0; i < kConfigN; ++i) if (!strcmp(kConfigSettings[i].key, "HideOverlaysInGameMenus")) add(kSettingRow + i);  // human #156704
            if (Visible(kAutoCont)) add(kAutoCont);
            add(kBackRow);
            return n;
        }
        if (pg == pOvHud) {  // master 'Hide game HUD' on top, then the per-element rows (#44877, hudhide::kElems, catalog order)
            if (HideHudSettingRow() >= 0) add(HideHudSettingRow());
            for (int i = 0; i < kConfigN; ++i)
                if (hudhide::ElemIndex(kConfigSettings[i].key) >= 0) add(kSettingRow + i);
            add(kBackRow);
            return n;
        }
        if (pg == pOvFps) {
            for (const auto& row : kOrder) {
                if (!OverlayRow(row.id) || row.id == kAutoCont || SetGroup(row.id) == pFrameGen || !Visible(row.id)) continue;
                if (selectable && ReadOnly(row.id)) continue;
                add(row.id);
            }
            add(kBackRow);
            return n;
        }
        if (pg == pOvFrameMeter) {
            add(kFrameMeterRow);
            add(kFrameMeterStyleRow);
            add(kFrameMeterSizeRow);
            add(kFrameMeterScaleRow);
            add(kFrameMeterXRow);
            add(kFrameMeterYRow);
            add(kPsAllRowsRow);
            add(kKiWindowRow);
            for (int i = 0; i < kPsToggleN; ++i) {
                if (i == 7) add(kPsAllKeysRow);  // before 'Key: Startup' (kPsToggles[7])
                add(kPsRowFirst + i);
            }
            add(kBackRow);
            return n;
        }
        if (pg == pOvController || pg == pOvInput) {
            for (int i = 0; i < kConfigN; ++i)
                if (pg == pOvInput ? IsInputDisplayKey(kConfigSettings[i].key) : IsControllerOnlyKey(kConfigSettings[i].key)) add(kSettingRow + i);
            add(kBackRow);
            return n;
        }
        if (pg == pCamera) {  // the camera options the mod already has: motion blur / depth of field / bloom (XPOST)
            for (int i : {kCamRight, kCamUp, kCamDistance, kCamLens}) add(kCamRowFirst + i);
            add(kLockOnCamRow);  // #178504 lock-on strength. Not a Training switch.
            add(kCamYawRow);     // #178512 rotate. 0 = today's camera.
            add(kCamPitchRow);   // #178512 tilt. 0 = today's camera.
            add(kCamMarginRow);  // TASK #194554 floor/wall margin of the moved camera. 15 = default.
            add(kCamRowFirst + kCamReset);
            if (Visible(kEp9)) add(kEp9);
            add(kBackRow);
            return n;
        }
        if (g_rematchSession.load()) { add(kRematchRow); add(kPracticeRow); add(kPlayerRow); }
        add(kAiTabRow);
        add(kPageRow + pDisplay);
        add(kPageRow + pCamera);
        add(kPageRow + pSettings);
        add(kClose);
        return n;
    }
    const int page = g_pages.page;
    if (page == pRoot) {
        add(kPageRow + pSettings);  // user #13223: Settings / Boss Rematch / Practice (+ Close)
        if (g_rematchSession.load()) { add(kRematchRow); add(kPracticeRow); add(kPlayerRow); }
        add(kAiTabRow);
    }
    else if (page == pSettings) {
        for (int p : {pDisplay, pFrameGen, pGameplay, pSafe, pExtra, pExperimental, pDiagnostics, pBoot, pAll, pConfig}) {
            bool visible = p == pExperimental || p == pAll || p == pConfig;
            for (const auto& row : kOrder) visible |= PageContains(p, row.id) && Visible(row.id);
            if (visible) add(kPageRow + p);
        }
    } else if (page == pExperimental) {
        for (int p : {pCpu, pGpu, pScheduling, pProton}) {
            bool visible = false;
            for (const auto& row : kOrder) visible |= PageContains(p, row.id) && Visible(row.id);
            if (visible) add(kPageRow + p);
        }
    }
    if (page == pConfig) {
        for (int group = 0; group < kConfigGroupN; ++group) add(kPageRow + pCfgFirst + group);
    } else if (page >= pCfgFirst && page < pCount) {
        for (int i = 0; i < kConfigN; ++i)
            if (kConfigSettings[i].group == page - pCfgFirst) add(kSettingRow + i);
        add(kSave);
    }
    for (const auto& row : kOrder)
        if (PageContains(page, row.id) && Visible(row.id) && (!selectable || !ReadOnly(row.id))) {
            add(row.id);
            // #79450 the shading values page is no longer listed; its code stays for ini-tuned dev runs
        }
    if (page == pDisplay) { add(kTimeOfDayRow); add(kWeatherRow); for (int i = 0; i < kLookRowN; ++i) add(kLookRowFirst + i); }
    // All settings deliberately has exactly the original traversal order, so
    // keyed test sequences can enter it without acquiring an extra Back row.
    if (page != pRoot && page != pAll) add(kBackRow);
    return n;
}

// #38077/#38437: every page starts with 'Mod menu' (top-level page), 'Close' (close the menu) and 'Report', then its own rows.
bool ResettableRow(int id);
void ResetCurrentPage();
int PageRows(int* out, bool selectable) {
    out[0] = kModMenuRow;
    out[1] = kCloseTopRow;
    out[2] = kReportRow;  // #38437
    int top = 3;
    if (g_pages.page == pRoot) out[top++] = kShareDataRow;  // 1.8.41: data-sharing opt-in at the top of the first page
    int n = top + PageRowsBody(out + top, selectable);
    bool reset = false, ownReset = false;
    for (int i = top; i < n; ++i) {
        reset |= ResettableRow(out[i]);
        ownReset |= out[i] == kCamRowFirst + kCamReset || out[i] == kVrsRowFirst + vrsmenu::kRowReset;
    }
    if (g_pages.page != pRoot && reset && !ownReset) {
        const bool back = n > top && (out[n - 1] == kBackRow || out[n - 1] == kClose);
        if (back) out[n] = out[n - 1];
        out[back ? n - 1 : n] = kResetPageRow; ++n;
    }
    if (g_pages.page == pRoot) { out[n] = out[n-1]; out[n-1] = kSaveFilesRow; ++n; }
    if (g_pages.page == pRoot) { out[n] = out[n-1]; out[n-1] = kUpdatePageRow; ++n; }
    if (g_pages.page == pRoot) { out[n] = out[n-1]; out[n-1] = kPatchNotesRow; ++n; }  // human #150388
    if (g_pages.page == pRoot) { out[n] = out[n-1]; out[n-1] = kReverseModsRow; ++n; }
    return n;
}
int FirstOwnRow(const int* rows, int n) {  // never lands on 'Share data': opting in takes a deliberate move onto it
    const int i = n > 3 && rows[3] == kShareDataRow ? 4 : 3;
    return n > i ? rows[i] : n ? rows[0] : kBackRow;
}
int TopLevelSel() { return g_cfg.layout ? kPageRow + pSettings : (g_rematchSession.load() ? kRematchRow : kPageRow + pDisplay); }

void EnterPage(int page) {
    if (!g_pages.Enter(page, g_sel)) return;
    inputlog::NoteMenu("page", PageName(page), "", "", "");
    int rows[kMenuRowCap];
    const int n = PageRows(rows, true);
    g_sel = page == pAll ? kClose : FirstOwnRow(rows, n);
    for (auto& repeat : g_rep) repeat = 0;
}

bool Available(int id) {
    if (id == kVrs) return gpuopt::VrsSupport() == 1;
    switch (id) {
        case kVrr: return g_host.vrrEnable != nullptr;
        case kHitStop: return g_host.hitStopOn != nullptr;  // GH #159: P11 installed
        case kW3: return g_host.w3Enable != nullptr;
        case kW3Mode: return g_host.w3Enable && g_host.w3UseSleep;
        case kR1: return g_host.r1Timeout != nullptr;
        case kL1: return g_host.l1Enable != nullptr;
        case kF1: return g_host.fgEnable != nullptr;
        case kWk: return g_host.wkEnable != nullptr;
        case kAutoCont: return g_host.autoContinue != nullptr;
        case kEpPre: return extraperf::AnyAvailable();
        case kRd: return extraperf::RdAvailable();
        case kPam: return extraperf::PamAvailable();
        case kSharp: return extraperf::SharpAvailable();
        case kFg: return g_host.knownBuild && g_host.base;
        case kGpu:
        case kGR2a: case kGR2b: case kGR1:
            return gpuopt::GetState() == gpuopt::State::Active || gpuopt::GetState() == gpuopt::State::Paused;
        default:
            if (IsEp(id)) return extraperf::Available(id - kEp0);
            return true;
    }
}

constexpr uint32_t cWhite = 0xFFFFFFFF, cGray = 0xFFB4B4B4, cDim = 0xFF8C8C8C, cGreen = 0xFF6CFF6C, cYellow = 0xFF40E6FF,
                   cOrange = 0xFF3C8CFF, cCyan = 0xFFFFE08C, cGold = 0xFF5AC8F0, cPanel = 0xA0000000, cMenuPanel = 0xD8000000,
                   cHighlight = 0xE0703818, cRule = 0xC05AC8F0;

const char* NaText(int id) {
    if (id == kVrs) return gpuopt::VrsSupport() == 0 ? "unavailable: waiting for renderer" : "unavailable: hardware VRS unsupported";
    if ((id == kL1 && g_host.l1 == FixState::WineSkipped) || (id == kF1 && g_host.f1 == FixState::WineSkipped))
        return "off on Linux/Proton";
    if (id == kW3Mode && !g_host.wine) return "Windows uses the normal wait";
    if (id == kFg) return g_host.knownBuild ? "frame generation is changed in the game's Options" : "this game version is not supported";
    if (id == kGpu || id == kGR2a || id == kGR2b || id == kGR1) {
        if (!g_host.wine && id != kGpu) return "off on Windows";
        const gpuopt::State s = gpuopt::GetState();
        if (s == gpuopt::State::Waiting) return "waiting for the renderer";
        if (s == gpuopt::State::Failed) return "GPU hook failed - see the log";
        return "GPU hook is off in the settings file";
    }
    if (id == kRd) return "render-distance hook was not found - see the log";
    if (id == kPam) return "particle-spawn hook was not found - see the log";
    if (id == kEpPre || IsEp(id) || id == kSharp) return "extra-performance hook was not found - see the log";
    if (id == kAutoCont) return "tip-page hook was not found - see the log";
    if (id == kHitStop) return "hit-stop patch (P11) not installed: needs VRR - see the log";
    if (!g_host.knownBuild) return "this game version is not supported";
    return "hook was not found - see the log";
}

bool LiveBool(int id) {
    switch (id) {
        case kVrr: return *g_host.vrrEnable != 0;
        case kHitStop: return *g_host.hitStopOn != 0;
        case kW3: return *g_host.w3Enable != 0;
        case kW3Mode: return *g_host.w3UseSleep != 0;
        case kL1: return *g_host.l1Enable != 0;
        case kF1: return *g_host.fgEnable != 0;
        case kWk: return *g_host.wkEnable != 0;
        default:
            if (IsExp(id) && g_host.exp[id - kXW6].enable) return *g_host.exp[id - kXW6].enable != 0;
            return false;
    }
}

// experimental rows: ON/OFF live when installed with a switch, otherwise the ini value for the next launch
void ExpValue(int id, char* buf, size_t n, uint32_t& color, uint32_t cGreenC, uint32_t cGrayC, uint32_t cYellowC, uint32_t cDimC) {
    const int e = id - kXW6;
    const ExpFix& x = g_host.exp[e];
    if (x.enable) {
        const bool on = *x.enable != 0;
        if (e == kExpTS && on) {  // the measurement itself: median input -> display
            const long us = g_host.tsInDispUs ? *g_host.tsInDispUs : -1;
            if (us >= 0) snprintf(buf, n, "ON  %.1f ms", us / 1000.0);
            else snprintf(buf, n, "ON  measuring...");
            color = cGreenC;
            return;
        }
        if (e == kExpTG && on) {  // governor state: the cap it publishes, or why it does not engage
            const long st = g_host.tgState ? *g_host.tgState : 0;
            const uint32_t cap = g_host.tgCap ? *g_host.tgCap : 0;
            if (st == 1 && cap) snprintf(buf, n, "ON  ticks <= %u", cap);
            else if (st == 2) snprintf(buf, n, "ON  REFUSED: L1 off");
            else if (st == 3) snprintf(buf, n, "ON  (VRR not armed)");
            else snprintf(buf, n, "ON  (idle)");
            color = st == 2 ? cYellowC : cGreenC;
            return;
        }
        snprintf(buf, n, "%s", on ? "ON" : "OFF");
        color = on ? cGreenC : cGrayC;
        return;
    }
    const bool changed = g_expIni[e] != x.ini;
    if (x.ini && !x.applied && !changed) {
        snprintf(buf, n, "%s", g_host.knownBuild ? "failed - see the log" : "not in this update");
        color = cDimC;
        return;
    }
    snprintf(buf, n, "%s%s%s", g_expIni[e] ? "ON" : "OFF", changed ? "  * restart" : (x.applied ? "" : "  (ini)"),
             g_expAuto[e] && g_expIni[e] == g_expIni0[e] ? "  (auto)" : "");
    color = changed ? cYellowC : (g_expIni[e] ? cGreenC : cGrayC);
}

// frame-generation rows (status from osd::FrameGen; also shown when the switch itself is not available)
void FgValue(int id, char* buf, size_t n, uint32_t& color) {
    const osd::FgStatus s = osd::FrameGen();
    const char* name = osd::FgTypeName(s.setting);
    if (id == kUpscaler) {
        const char* u = osd::FgTypeName(s.upscaler);
        snprintf(buf, n, "%s", !u ? "?" : s.upscaler == 0 ? "OFF (native)" : u);
        color = u ? cWhite : cDim;
        return;
    }
    if (id == kFgState) {  // 'ON - running (R -> D fps)' green / 'ON - paused (...)' orange / 'OFF' grey
        static const uint32_t kCol[4] = {cGray, cGreen, cOrange, cYellow};
        const int cls = osd::FgStateText(s, buf, n);
        color = kCol[cls & 3];
        return;
    }
    // The setting is telemetry only, including when FG is OFF.
    snprintf(buf, n, "%s  (read-only)", name ? name : "?");
    color = !name ? cDim : s.setting == 0 ? cGray : s.active ? cGreen : cYellow;
}

void Value(int id, char* buf, size_t n, uint32_t& color) {
    buf[0] = 0;
    color = cWhite;
    if (id == kFg || id == kFgState || id == kUpscaler) {
        FgValue(id, buf, n, color);
        return;
    }
    if (IsExp(id)) {
        ExpValue(id, buf, n, color, cGreen, cGray, cYellow, cDim);
        return;
    }
    if (id == kGR2a || id == kGR2b || id == kGR1) {
        const bool on = gpuopt::Rewrite(id - kGR2a);
        snprintf(buf, n, "%s", on ? "ON" : "off");
        color = on ? (id == kGR2a ? cGreen : cYellow) : cGray;
        return;
    }
    if (id == kGpu) {
        const gpuopt::State s = gpuopt::GetState();
        snprintf(buf, n, "%s", s == gpuopt::State::Active ? "ON" : s == gpuopt::State::Paused ? "OFF (hooked)"
                                   : s == gpuopt::State::Waiting ? "waiting for the device" : "failed - see the log");
        color = s == gpuopt::State::Active ? cGreen : s == gpuopt::State::Paused ? cGray : cDim;
        return;
    }
    if (id == kLat) {
        const osd::LatencyStatus ls = osd::Latency();
        char game[16];
        if (ls.game > 0) snprintf(game, sizeof(game), "%d", ls.game);
        else snprintf(game, sizeof(game), "?");
        if (ls.state == 2) snprintf(buf, n, "%s (n/a: no waitable swapchain)", ls.want ? std::to_string(ls.want).c_str() : "game");
        else if (!ls.want) snprintf(buf, n, "game (%s)", game);
        else snprintf(buf, n, "%d (game %s)", ls.want, game);
        color = ls.state == 2 ? cDim : ls.want ? cGreen : cGray;
        return;
    }
    if (id == kFrameWarp) {
        const int m = fwarp::Mode();
        if (m == 0) { snprintf(buf, n, "OFF"); color = cGray; }
        else if (fwarp::Failed()) { snprintf(buf, n, "failed - see the log"); color = cDim; }
        else if (m == 2) { snprintf(buf, n, "ON (diagnostic)"); color = cYellow; }
        else if (fwarp::IsFgActive()) { snprintf(buf, n, "ON (FSR Frame Gen)"); color = cGreen; }
        else { snprintf(buf, n, "ON (waiting for FSR FG)"); color = cYellow; }
        return;
    }
    if (!Available(id)) {
        snprintf(buf, n, "%s", NaText(id));
        color = cDim;
        return;
    }
    if (id == kVrs) {
        // #151081: the Off + 1-6 strength slider lives on this row; the VRS page it was built on (#150941) is not linked from any page (#79450)
        snprintf(buf, n, "%s (%s)", vrsmenu::StrengthName(vrsmenu::StrengthOf(g_vrsVals), gpuopt::Vrs4x4() != 0), vrsmenu::RowEffect(vrsmenu::kRowStrength, g_vrsVals, gpuopt::VrsBootMode(), gpuopt::VrsBootTracking()) == vrsmenu::kLive ? "live" : "next launch");
        color = g_bootVrs ? cGreen : cGray;
        return;
    }
    if (IsEp(id)) {  // 1.7.59 Extra performance level rows
        const int e = id - kEp0, l = extraperf::Level(e);
        snprintf(buf, n, "%s", extraperf::LevelName(e, l));
        color = l ? cCyan : cGray;
        return;
    }
    if (id == kEpPre) {
        const int m = extraperf::MatchPreset();
        if (extraperf::ResRestartNeeded()) {
            // #155320: note first; the long preset name gets cut on 1080p, the note must stay visible.
            snprintf(buf, n, "Restart needed: %s", extraperf::PresetName(m));
            color = cYellow;
        } else {
            snprintf(buf, n, "%s", extraperf::PresetName(m));
            color = m == 0 ? cGray : m > 0 ? cGreen : cCyan;
        }
        return;
    }
    if (id == kRd) {
        snprintf(buf, n, "%.2f", extraperf::RdMul());
        color = extraperf::RdPct() >= 100 ? cGray : cCyan;
        return;
    }
    if (id == kPam) {
        const int p = extraperf::PamPct();
        snprintf(buf, n, p >= 100 ? "100%% (game)" : "%d%%", p);
        color = p >= 100 ? cGray : cCyan;
        return;
    }
    if (id == kSharp) {
        const int l = extraperf::SharpLevel();
        snprintf(buf, n, "%s", extraperf::SharpName(l));
        color = l ? cCyan : cGray;
        return;
    }
    osd::OverlaySettings& o = osd::Overlay();
    auto onoff = [&](bool v) {
        snprintf(buf, n, "%s", v ? "ON" : "OFF");
        color = v ? cGreen : cGray;
    };
    auto boot = [&](bool v, bool changed) {
        snprintf(buf, n, "%s%s", v ? "ON" : "OFF", changed ? "  * restart" : "");
        color = changed ? cYellow : (v ? cGreen : cGray);
    };
    switch (id) {
        case kVrr: case kHitStop: case kW3: case kL1: case kF1: case kWk: onoff(LiveBool(id)); break;
        case kW3Mode:
            snprintf(buf, n, "%s", *g_host.w3UseSleep ? "Sleep 1 ms" : "MsgWait");
            color = *g_host.w3UseSleep ? cGreen : cYellow;
            break;
        case kR1: {
            const uint32_t v = *g_host.r1Timeout;
            if (v) snprintf(buf, n, "%u ms", v);
            else snprintf(buf, n, "0 = stock poll");
            color = v ? cGreen : cGray;
            break;
        }
        case kFps: onoff(o.fpsCounter != 0); break;
        case kAutoCont: {
            const bool on = *g_host.autoContinue != 0;
            const long used = g_host.autoContinueCount ? g_host.autoContinueCount() : 0;
            if (on && used > 0) snprintf(buf, n, "ON  (used)");
            else snprintf(buf, n, "%s", on ? "ON" : "OFF");
            color = on ? cGreen : cGray;
            break;
        }
        case kHint:
            snprintf(buf, n, "%s", g_cfg.pauseHint == 2 ? "Always" : g_cfg.pauseHint ? "In game menus" : "OFF");
            color = g_cfg.pauseHint ? cGreen : cGray;
            break;
        case kPage:
            snprintf(buf, n, "%s", FlatPageName());
            color = g_page ? cOrange : cGreen;
            break;
        case kFrameTime: onoff(o.frameTime != 0); break;
        case kSpeed: onoff(o.speed != 0); break;
        case kPos: snprintf(buf, n, "%s", osd::PositionName(o.pos)); break;
        case kScale: snprintf(buf, n, "%.1f", o.scale); break;
        case kOffX: snprintf(buf, n, "%d px", osd::OffsetX()); break;
        case kOffY: snprintf(buf, n, "%d px%s", osd::OffsetY(), o.offUser ? "" : " (default)"); break;
        case kPerfNote: snprintf(buf, n, "not in this game build"); color = cDim; break;
        case kWorkerCap: {
            const bool ch = g_bootWorkerCap != g_host.workerCap;
            if (g_bootWorkerCap) snprintf(buf, n, "%d threads%s", g_bootWorkerCap, ch ? "  * restart" : "");
            else snprintf(buf, n, "off%s", ch ? "  * restart" : "");
            color = ch ? cYellow : (g_bootWorkerCap ? cGreen : cGray);
            break;
        }
        case kFreeze: onoff(g_cfg.freezeGame != 0); break;
        case kP12: boot(g_bootP12 != 0, g_bootP12 != g_host.p12); break;
        case kL1Wine: boot(g_bootL1Wine != 0, g_bootL1Wine != g_host.l1OnWine); break;
        case kFgWine: boot(g_bootFgWine != 0, g_bootFgWine != g_host.fgOnWine); break;
        case kFwp: boot(g_bootFwp != 0, g_bootFwp != g_host.fwp); break;
        case kFgQueue: boot(g_bootFgQueue != 0, g_bootFgQueue != g_host.fgQueue); break;
        default: break;
    }
}

// ---- save (background thread: WritePrivateProfileString rewrites the file per key) ------------------------------------
struct SaveJob {
    std::wstring ini;
    std::vector<std::wstring> entries;  // section, key, value triples
};
volatile LONG g_saveState = 0;  // 0 idle, 1 running, 2 ok, 3 failed
volatile LONG g_saveErr = 0;
ULONGLONG g_saveShownAt = 0;

DWORD WINAPI SaveThread(LPVOID p) {
    SaveJob* job = static_cast<SaveJob*>(p);
    DWORD err = 0;
    size_t ok = 0;
    for (size_t i = 0; i + 2 < job->entries.size(); i += 3) {
        if (WritePrivateProfileStringW(job->entries[i].c_str(), job->entries[i + 1].c_str(), job->entries[i + 2].c_str(),
                                       job->ini.c_str()))
            ++ok;
        else if (!err)
            err = GetLastError();
    }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, job->ini.c_str());  // flush the profile cache
    if (err) MLOG("save: %zu of %zu keys written, first error %lu", ok, job->entries.size() / 3, err);
    else MLOG("save: %zu keys written to the ini", ok);
    g_saveErr = (LONG)err;
    InterlockedExchange(&g_saveState, err ? 3 : 2);
    delete job;
    return 0;
}

void StartSave() {
    if (g_saveState == 1) return;
    SaveJob* job = new (std::nothrow) SaveJob;
    if (!job) return;
    job->ini = g_ini;
    auto add = [&](const wchar_t* sec, const wchar_t* key, const std::wstring& val) {
        job->entries.push_back(sec);
        job->entries.push_back(key);
        job->entries.push_back(val);
    };
    auto b = [](bool v) { return std::wstring(v ? L"1" : L"0"); };
    if (Available(kVrr)) add(L"Patches", L"VRR", b(LiveBool(kVrr)));
    if (Available(kHitStop)) add(L"VRR", L"HitStopFix", b(LiveBool(kHitStop)));  // GH #159
    if (Available(kW3)) add(L"Patches", L"W3", b(LiveBool(kW3)));
    if (Visible(kW3Mode) && Available(kW3Mode)) add(L"Patches", L"W3WineSleep", b(LiveBool(kW3Mode)));
    if (Available(kR1)) {
        add(L"Tuning", L"R1_TimeoutMs", std::to_wstring(*g_host.r1Timeout));
        const int on = *g_host.r1Timeout ? 1 : 0;  // 0 still installs the hook next launch
        add(L"Patches", L"R1", g_r1Auto && on == g_r1AutoOn ? std::wstring(L"-1") : b(on != 0));  // unchanged auto stays auto
    }
    if (Available(kL1)) add(L"Patches", L"L1", b(LiveBool(kL1)));
    if (Available(kF1)) add(L"Patches", L"FG", b(LiveBool(kF1)));
    if (Available(kWk)) add(L"Patches", L"WK", b(LiveBool(kWk)));
    for (int e = 0; e < kNumExp; ++e) {
        int v = g_expIni[e];
        // ED / WG / DS / CP / SPF installed with the switch off stay installed (2) so the live A/B keeps working next
        // launch (TG needs no install: its 0 already keeps the live switch)
        if ((e == kExpED || e == kExpWG || e == kExpDS || e == kExpCP || e == kExpSPF || e == kExpMQ || e == kExpPT1 || e == kExpDL ||
             e == kExpDQ || e == kExpP1E7 || e == kExpBPO || e == kExpAABB || e == kExpW1B || e == kExpRPA || e == kExpAS || e == kExpPJH || e == kExpTR ||
             e == kExpVSMA || e == kExpLPVR || e == kExpSKYR || e == kExpFOGT || e == kExpCLDR || e == kExpRTP || e == kExpPCM) && g_host.exp[e].enable &&
            !*g_host.exp[e].enable && v == 0)
            v = 2;
        add(L"Patches", kExpIniKey[e], g_expAuto[e] && v == g_expIni0[e] ? std::wstring(L"-1") : std::to_wstring(v));  // unchanged auto stays auto
    }
    if (extraperf::AnyAvailable() || extraperf::RdAvailable()) {  // 1.7.59 Extra performance: every level explicitly; Preset 0 so the levels are what loads
        if (extraperf::AnyAvailable()) {
            for (int e = 0; e < extraperf::kNumOpts; ++e) {
                wchar_t k[16];
                swprintf(k, 16, L"%hs", extraperf::Key(e));
                add(L"ExtraPerf", k, std::to_wstring(extraperf::Level(e)));
            }
            const int half = epmenu::HalfForSave(g_selectedEpPreset,
                (int)GetPrivateProfileIntW(L"ExtraPerf", L"XHALF", -1, g_ini.c_str()),
                (int)GetPrivateProfileIntW(L"ExtraPerf", L"Preset", 0, g_ini.c_str()),
                GetPrivateProfileIntW(L"ExtraPerf", L"Enabled", 1, g_ini.c_str()) == 1);
            add(L"ExtraPerf", L"XHALF", std::to_wstring(half));
            add(L"ExtraPerf", L"XRES", std::to_wstring(extraperf::PendingRes()));  // #80507: running scale stays; save the pick for next launch
            add(L"ExtraPerf", L"Preset", L"0");
        }
        wchar_t rd[16];
        swprintf(rd, 16, L"%.2f", (double)extraperf::RdMul());
        add(L"ExtraPerf", L"RenderDistance", rd);
        add(L"ExtraPerf", L"ParticleAmount", std::to_wstring(extraperf::PamPct()));  // #151195
        if (extraperf::AnyAvailable()) {
            add(L"ExtraPerf", L"XSHARP", std::to_wstring(extraperf::SharpLevel()));  // #67772
            add(L"ExtraPerf", L"SkipRenewFilter", std::to_wstring(extraperf::SkipRenewFilterLevel()));
        }
    }
    if (Available(kGpu))  // hooks installed only for the GP profiler (Barriers 0 at launch) stay 0 unless switched on here
        add(L"GpuOpt", L"Barriers", gpuopt::Batching() ? L"1" : gpuopt::BarriersIni() ? L"2" : L"0");
    if (Available(kGpu) && g_host.wine) {
        add(L"GpuOpt", L"R2a", gpuopt::Rewrite(0) ? L"1" : L"0");
        add(L"GpuOpt", L"R2b", gpuopt::Rewrite(1) ? L"1" : L"0");
        add(L"GpuOpt", L"R1", gpuopt::Rewrite(2) ? L"1" : L"0");
    }
    add(L"Latency", L"MaxFrameLatency", osd::Overlay().maxLatencyAuto && osd::Overlay().maxLatency == g_latBoot ? std::wstring(L"-1") : std::to_wstring(osd::Overlay().maxLatency));
    add(L"Latency", L"FrameWarp", std::to_wstring(fwarp::Mode()));
    if (g_vrsEdited) { if (g_vrsPresetOn) vrsmenu::Save(true, add); else vrsmenu::SaveValues(g_vrsVals, add); }
    add(L"Patches", L"WorkerCap", std::to_wstring(g_bootWorkerCap));
    add(L"Patches", L"P12", b(g_bootP12 != 0));
    if (g_bootFwp) add(L"Patches", L"FWP", std::to_wstring(g_bootFwp));  // #188110: dev-only key, never written as 0
    add(L"Patches", L"FgQueue", std::to_wstring(g_bootFgQueue));  // default 1 since 1.8.72 (#172592); keeps 2 unless toggled
    if (g_host.wine) {
        add(L"Patches", L"L1OnWine", g_l1WineAuto && g_bootL1Wine == g_l1WineAutoVal ? std::wstring(L"-1") : b(g_bootL1Wine != 0));
        add(L"Patches", L"FGOnWine", g_fgWineAuto && g_bootFgWine == g_fgWineAutoVal ? std::wstring(L"-1") : b(g_bootFgWine != 0));
    }
    osd::OverlaySettings& o = osd::Overlay();
    if (o.offUser) {
        add(L"Overlay", L"OffsetX", std::to_wstring(o.offX));
        add(L"Overlay", L"OffsetY", std::to_wstring(o.offY));
    }
    add(L"Overlay", L"FpsCounter", b(o.fpsCounter != 0));
    if (Available(kAutoCont)) add(L"General", L"AutoContinueLoad", b(*g_host.autoContinue != 0));
    add(L"Menu", L"PauseHint", std::to_wstring(g_cfg.pauseHint));
    add(L"Menu", L"FreezeGame", b(g_cfg.freezeGame != 0));
    add(L"Overlay", L"FrameTime", b(o.frameTime != 0));
    add(L"Overlay", L"SpeedFactor", b(o.speed != 0));
    {
        wchar_t w[32];
        swprintf(w, 32, L"%hs", osd::PositionName(o.pos));
        add(L"Overlay", L"Position", w);
        swprintf(w, 32, L"%.1f", o.scale);
        add(L"Overlay", L"Scale", w);
    }
    // Only explicitly edited catalog values override the existing live-control save.
    // Unchanged startup preferences, paths and comments are never rewritten here.
    g_configValues.Save(kConfigSettings, add);
    InterlockedExchange(&g_saveState, 1);
    g_saveShownAt = 0;
    MLOG("save: writing %zu keys", job->entries.size() / 3);
    if (HANDLE h = CreateThread(nullptr, 0, SaveThread, job, 0, nullptr)) {
        CloseHandle(h);
        g_dirty = false;
    } else {
        MLOG("save: CreateThread failed (%lu)", GetLastError());
        g_saveErr = (LONG)GetLastError();
        InterlockedExchange(&g_saveState, 3);
        delete job;
    }
}

// ---- UO #10: glyph set from the connected pad ---------------------------------------------------------------------------
// [Menu] ButtonStyle Auto (default) picks Xbox / PlayStation / Nintendo from the vendor id of the HID joysticks / gamepads
// (pad_family.h); Xbox / PlayStation / Nintendo in the ini is an override. Checked on the first frame and at every menu open
// (a few user32 calls, no memory scan), so a pad swapped while the menu is closed shows its glyphs at the next open.
int g_btnStyleIni = pad_family::kAuto;
volatile LONG g_btnStyleChecked = 0;
int (*g_enumPads)(padcard::PadId* out, int cap) = nullptr;  // tests: fake vendor / product ids
int EnumPads(padcard::PadId* out, int cap) {  // also feeds the UO #8 status card
    if (g_enumPads) return g_enumPads(out, cap);
    if (!ControllerFeaturesOn()) return 0;
    RAWINPUTDEVICELIST list[64];
    UINT n = 64;
    n = GetRawInputDeviceList(list, &n, sizeof(RAWINPUTDEVICELIST));
    if (n == (UINT)-1) return 0;
    int k = 0;
    for (UINT i = 0; i < n && k < cap; ++i) {
        if (list[i].dwType != RIM_TYPEHID) continue;
        RID_DEVICE_INFO info{};
        info.cbSize = sizeof(info);
        UINT sz = sizeof(info);
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info, &sz) == (UINT)-1) continue;
        if (info.hid.usUsagePage != 1 || (info.hid.usUsage != 4 && info.hid.usUsage != 5)) continue;  // generic desktop joystick / gamepad
        out[k].vid = (uint16_t)info.hid.dwVendorId;
        out[k++].pid = (uint16_t)info.hid.dwProductId;
    }
    return k;
}
const char* StyleName(int s) { return s == pad_family::kPlayStation ? "PlayStation" : s == pad_family::kNintendo ? "Nintendo" : "Xbox"; }
void RefreshButtonStyle() {
    padcard::PadId pads[16];
    uint16_t vids[16];
    const int n = g_btnStyleIni >= 0 ? 0 : EnumPads(pads, 16);
    for (int i = 0; i < n; ++i) vids[i] = pads[i].vid;
    const int s = pad_family::Effective(g_btnStyleIni, vids, n);
    const bool first = !InterlockedExchange(&g_btnStyleChecked, 1);
    if (first || s != menu_style::g_btnStyle) {
        if (g_btnStyleIni >= 0) MLOG("button style %s (ini override)", StyleName(s));
        else MLOG("button style %s (auto: %d pad(s)%s%04X)", StyleName(s), n, n ? ", first vid " : "", n ? vids[0] : 0);
    }
    menu_style::g_btnStyle = s;
}

// ---- open / close / change ---------------------------------------------------------------------------------------------
const char* SrcName(LONG src) { return src == 1 ? g_cfg.keyName : src == 2 ? "controller gesture" : src == 3 ? "Esc x3" : "?"; }

void Open(const char* how) {
    RefreshButtonStyle();  // UO #10
    InterlockedExchange(&g_pressed, 0);
    for (PadSlot& s : g_pad) s.latch = true;
    g_openedTick = GetTickCount64();
    g_reportAnchorTick = 0;  // GH #238: a new menu session; the Report box sets it when it opens
    InterlockedExchange(&g_open, 1);
    MessageBeep(MB_OK);  // audible confirmation of the hold gesture, even if the overlay can't draw
    g_pages.Reset();
    // Layout=1 harness and host open on Settings. Layout=0 opens on the first root row (Boss Matches when a session is up).
    g_sel = g_cfg.layout ? kPageRow + pSettings : (g_rematchSession.load() ? kRematchRow : kPageRow + pDisplay);
    for (auto& repeat : g_rep) repeat = 0;
    MLOG("opened (%s) - game pad%s input is held neutral while open", how, g_keyHooked ? " and navigation-key" : "");
    inputlog::NoteMenu("open", PageName(g_pages.page), "", "", "");
}

void CloseReportBoxOnMenuClose();
void Close(const char* how) {
    CloseRematchHostPage();
    for (PadSlot& s : g_pad) s.latch = true;
    InterlockedOr(&g_keyLatch, (LONG)K_NAV);
    InterlockedExchange(&g_open, 0);
    SyncFreeze();
    MessageBeep(MB_ICONASTERISK);
    const bool autoSave = g_dirty && !g_ini.empty();
    MLOG("closed (%s)%s", how, autoSave ? " - auto-saving the changed settings to the ini" : "");
    inputlog::NoteMenu("close", "", "", "", "");
    if (autoSave) StartSave();  // user #13197/#13223: no Save row on the first page; every change is kept when the menu closes
    CloseReportBoxOnMenuClose();
}

#include "menu_reportbox.h"
void CloseReportBoxOnMenuClose() { rbox::CloseBox("menu closed"); g_rbOn = 0; }

void LaunchUpdatePage() {
    if (updatecheck::RunningUnderWine()) {
        Close("showing update instructions on Wine");
        g_pressed=0; g_toggleReq=0;
        for (auto& repeat : g_rep) repeat=0;
        MLOG("update instructions: Wine uses in-game URL and path only; no external app launch");
    }
    updatecheck::OpenPage();
}

// user #13529: the open shortcut (Start x3, Esc x3, the menu key) opens the CURRENT mode's page: Practice / Training session (or summoned
// bosses) -> the Practice page, a Boss Match (Fight now) -> the Boss Matches page, otherwise the first page. Mode from Nioh3Training:
// Nioh3Training_SessionMode 1 Boss Match / 2 Practice, Nioh3Training_SessionActive bit 2 = summoned bosses alive. B on that page returns to the first page.
int TrainingMode() {
    static int (*mode)() = nullptr; static int (*active)() = nullptr; static ULONGLONG tried = 0;
    if (!mode && (!tried || Now() - tried > 5000)) {
        tried = Now();
        if (HMODULE m = GetModuleHandleW(L"Nioh3Training.asi")) {
            mode = reinterpret_cast<int (*)()>(GetProcAddress(m, "Nioh3Training_SessionMode"));
            active = reinterpret_cast<int (*)()>(GetProcAddress(m, "Nioh3Training_SessionActive"));
        }
    }
    int r = mode ? mode() : 0;
    if (!r && active && (active() & 2)) r = 2;
    return r;
}
menu_mode::Selection g_modeSelection;
int g_hostTab = 0;  // #44232: kRematchRow / kPracticeRow = the tab of the hosted page on screen (valid while g_rematchPage)
void OpenModePage(bool ready) {
    if (!ready || !g_rematchSession.load()) return;
    const int m = g_modeSelection.Reopen(TrainingMode());
    if (m != 1 && m != 2) return;
    if (PostRematchAction(m == 1 ? rmb::OpenRematch : rmb::OpenPractice) || PostRematchAction(rmb::OpenMenu)) {
        g_rematchPage = true; g_rematchOpened = false; g_hostTab = m == 1 ? kRematchRow : kPracticeRow;
        for (auto& repeat : g_rep) repeat = 0;
        MLOG("opened on the %s page (current mode, #13529)", m == 1 ? "Boss Matches" : "Practice");
    }
}

void CloseCover(const char* why) {
    g_coverTombstone=g_coverToken.load();g_coverTombstoneSession=g_coverSession.load();
    CloseRematchHostPage();
    for(PadSlot& p:g_pad)p.latch=false;
    g_keyLatch=0;g_pressed=0;g_toggleReq=0;for(auto& repeat:g_rep)repeat=0;g_open=0;g_coverEnabled=false;g_coverToken=0;g_coverPresented=0;
    snprintf(g_coverNotice,sizeof(g_coverNotice),"%s",why);g_coverNoticeUntil=Now()+8000;
    MLOG("transition cover closed: %s (native ownership unchanged)",why);
}
void Back() {
    if (!g_pages.Back(g_sel)) Close("B / Esc");
    for (auto& repeat : g_rep) repeat = 0;
}

// AutoContinueLoad: live switch + the one ini key written at once on a background thread (the rest waits for 'Save to ini')
DWORD WINAPI SaveAutoContinueThread(void* p) {
    const bool on = p != nullptr;
    if (!WritePrivateProfileStringW(L"General", L"AutoContinueLoad", on ? L"1" : L"0", g_ini.c_str()))
        MLOG("save: [General] AutoContinueLoad could not be written (%lu)", GetLastError());
    else
        MLOG("save: [General] AutoContinueLoad = %d written to the ini", on ? 1 : 0);
    return 0;
}
void SetAutoContinue(bool on) {
    *g_host.autoContinue = on ? 1 : 0;
    if (HANDLE h = CreateThread(nullptr, 0, SaveAutoContinueThread, on ? (void*)1 : nullptr, 0, nullptr)) CloseHandle(h);
}

void SetLiveBool(int id, bool v) {
    switch (id) {
        case kVrr: *g_host.vrrEnable = v ? 1u : 0u; break;
        case kHitStop: InterlockedExchange(reinterpret_cast<volatile LONG*>(g_host.hitStopOn), v ? 1 : 0); break;
        case kW3: InterlockedExchange(g_host.w3Enable, v ? 1 : 0); break;
        case kW3Mode: InterlockedExchange(g_host.w3UseSleep, v ? 1 : 0); break;
        case kL1: InterlockedExchange(g_host.l1Enable, v ? 1 : 0); break;
        case kF1: InterlockedExchange(g_host.fgEnable, v ? 1 : 0); break;
        case kWk: *g_host.wkEnable = v ? 1u : 0u; break;
        default: break;
    }
}

bool RemoteValue(int id, int& value);
void SyncConfigFromLive(int id) {
    std::string value;
    int number = 0;
    auto& o = osd::Overlay();
    if (id == kPos) value = osd::PositionName(o.pos);
    else if (id == kScale) value = std::to_string(o.scale);
    else if (id == kOffX || id == kOffY) value = std::to_string(id == kOffX ? o.offX : o.offY);
    else if (Available(id) && RemoteValue(id, number)) value = std::to_string(number);
    for (int i = 0; i < kConfigN; ++i) {
        if (kConfigSettings[i].legacy != id) continue;
        auto& preference = g_configValues.values[(size_t)i];
        preference.changed = false;
        if (!value.empty()) preference.text = value;
    }
}
char g_configReply[256] = "";
int g_configReplyRow = -1;
void LogItem(int id);
void ApplyConfigValue(int index) {
    if (index < 0 || index >= kConfigN) return;
    const auto& d = kConfigSettings[index];
    const auto& v = g_configValues.values[(size_t)index].text;
    g_configReplyRow = index;
    snprintf(g_configReply, sizeof(g_configReply), "Next launch: save to ini, then restart the game.");
    if (d.apply == setting_ui::Apply::OverlayLive) {
        auto& o = osd::Overlay();
        if (!strcmp(d.key, "Brightness")) o.brightness = (float)atof(v.c_str());
        else if (!strcmp(d.key, "StartupPopup")) o.popup = atoi(v.c_str());
        else if (!strcmp(d.key, "StartupPopupSeconds")) o.popupSeconds = (float)atof(v.c_str());
        else if (!strcmp(d.key, "StartupPopupDelay")) o.popupDelay = (float)atof(v.c_str());
        snprintf(g_configReply, sizeof(g_configReply), "Overlay value applies now; save to keep it.");
    } else if (d.apply == setting_ui::Apply::MenuLive) {
        if (!strcmp(d.key, "HitStopFix")) {  // GH #159: catalog row (and 'menu set HitStopFix') -> vrr_hsOn live
            if (Available(kHitStop)) {
                SetLiveBool(kHitStop, atoi(v.c_str()) != 0);
                LogItem(kHitStop);
                snprintf(g_configReply, sizeof(g_configReply), LiveBool(kHitStop) ? "Hit slow-mo fix on now. Save to keep it." : "Hit slow-mo fix off now. Save to keep it.");
            } else
                snprintf(g_configReply, sizeof(g_configReply), "Hit-stop patch (P11) is not installed this session; save for the next launch.");
        } else if (!strcmp(d.key, "FrameWarp")) {
            fwarp::SetMode(atoi(v.c_str()));
            LogItem(kFrameWarp);
            snprintf(g_configReply, sizeof(g_configReply), fwarp::Mode() ? "Frame warp on now (auto-supports FSR Frame Gen). Save to keep it." : "Frame warp off now. Save to keep it.");
        } else if (!strcmp(d.key, "ButtonStyle")) {
            g_btnStyleIni = pad_family::ParseStyle(v.c_str());  // UO #10: Auto or an override
            RefreshButtonStyle();
            snprintf(g_configReply, sizeof(g_configReply), "Button style applies now. Save to keep it.");
        } else if (!strcmp(d.key, "ControllerDisplay")) {
            padviz::g_on = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), padviz::g_on ? "Controller display on (top-left). Save to keep it." : "Controller display off. Save to keep it.");
        } else if (!strcmp(d.key, "ControllerDisplaySize")) {
            padviz::g_size100 = std::clamp((int)std::lround(atof(v.c_str()) * 100.0), 50, 400);
            snprintf(g_configReply, sizeof(g_configReply), "Controller display size applies now. Save to keep it.");
        } else if (!strcmp(d.key, "ControllerDisplayX") || !strcmp(d.key, "ControllerDisplayY")) {
            const int pv = std::clamp((int)std::lround(atof(v.c_str())), -100, 100);
            (d.key[17] == 'X' ? padviz::g_posX : padviz::g_posY) = pv;
            snprintf(g_configReply, sizeof(g_configReply), "Controller display position applies now. Save to keep it.");
        } else if (!strcmp(d.key, "ControllerDisplayPressColor")) {
            padviz::g_pressRGB = padviz::PressColor(v.c_str());
            snprintf(g_configReply, sizeof(g_configReply), "Pressed-button colour applies now. Save to keep it.");
        } else if (!strcmp(d.key, "InputDisplay")) {
            inputhist::g_on = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), inputhist::g_on ? "Input display on. Save to keep it." : "Input display off. Save to keep it.");
        } else if (!strcmp(d.key, "InputDisplaySide")) {
            inputhist::g_side = _stricmp(v.c_str(), "Right") == 0 ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), "Input display side applies now. Save to keep it.");
        } else if (!strcmp(d.key, "InputDisplayRows")) {
            inputhist::g_rows = std::clamp((int)std::lround(atof(v.c_str())), inputhist::kMinRows, inputhist::kMaxRows);
            snprintf(g_configReply, sizeof(g_configReply), "Input display rows apply now. Save to keep it.");
        } else if (!strcmp(d.key, "PadDebug")) {  // #97559 catalog row for the #97485 debug lines
            paddebug::g_store.blocked.store(0u, std::memory_order_relaxed);  // no stale reason from before the toggle
            paddebug::g_on = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), paddebug::g_on ? "Pad debug on (Input display page). Save to keep it." : "Pad debug off. Save to keep it.");
        } else if (!strcmp(d.key, "HideGameHud")) {
            hudhide::g_want = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), hudhide::g_bad ? "Hide game HUD is not available on this game version." : hudhide::g_want ? "Game HUD hidden. Save to keep it." : "Game HUD shown. Save to keep it.");
        } else if (hudhide::ElemIndex(d.key) >= 0) {  // #44877
            const int on = atoi(v.c_str()) ? 1 : 0;
            hudhide::g_elemOn[hudhide::ElemIndex(d.key)] = on;
            snprintf(g_configReply, sizeof(g_configReply), (hudhide::g_idsBad || !hudhide::ElementAvailable(hudhide::ElemIndex(d.key))) ? "Per-element HUD hide is not available on this game version." : on ? "%s hidden. Save to keep it." : "%s shown. Save to keep it.", d.label + (strncmp(d.label, "Hide ", 5) ? 0 : 5));
        } else if (!strcmp(d.key, "GameMenuRepeat")) {  // #137071
            g_cfg.gmRepeat = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), g_cfg.gmRepeat ? "Held buttons repeat in game menus now. Save to keep it." : "Game menu hold-repeat off. Save to keep it.");
        } else if (!strcmp(d.key, "HideOverlaysInGameMenus")) {  // human #156704
            g_cfg.ovMenuHide = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), g_cfg.ovMenuHide ? "Mod overlays hide while a game menu is open. Save to keep it." : "Mod overlays stay on in game menus. Save to keep it.");
        } else if (!strcmp(d.key, "GameMenuRepeatSpeed")) {
            g_cfg.gmRepeatSpeed = !_stricmp(v.c_str(), "Slow") ? 0 : !_stricmp(v.c_str(), "Fast") ? 2 : 1;
            snprintf(g_configReply, sizeof(g_configReply), "Game menu repeat speed %s applies now. Save to keep it.", menurepeat::SpeedName(g_cfg.gmRepeatSpeed));
        } else if (!strcmp(d.key, "ControllerDisplayOpacity")) {
            padviz::g_opacity100 = std::clamp((int)std::lround(atof(v.c_str()) * 100.0), 20, 100);
            snprintf(g_configReply, sizeof(g_configReply), "Controller display opacity applies now. Save to keep it.");
        } else {
            g_cfg.scale = (float)atof(v.c_str());
            snprintf(g_configReply, sizeof(g_configReply), "Menu text size applies now; 0 = auto. Save to keep it.");
        }
    } else if (d.apply == setting_ui::Apply::TuningLive && g_host.tuning) {
        // Install-with-switch-off (2) means OFF now, install OFF on the next launch.
        const char* live = !strcmp(d.section, "Patches") && v == "2" ? "0" : v.c_str();
        if (!g_host.tuning(d.liveKey, live, g_configReply, sizeof(g_configReply)))
            snprintf(g_configReply, sizeof(g_configReply), "Live setter unavailable; save for the next launch.");
    }
    g_dirty = true;
    MLOG("[%s] %s requested %s - %s", d.section, d.key, v.c_str(), g_configReply);
}

void ChangeConfig(int index, int dir) {
    if (index < 0 || index >= kConfigN || !g_configValues.Change(kConfigSettings, (size_t)index, dir)) return;
    ApplyConfigValue(index);
}

// Real camera offsets are applied by CamKiProbe 1.0.21; no stick simulation.
bool CamProbeLoaded() {
    if (g_camProbePresentForTest >= 0) return g_camProbePresentForTest != 0;
    return GetModuleHandleW(L"Nioh3CamKiProbe.asi") != nullptr;
}
// Linux/Proton: the add-on installs its hooks only once a player is in the world (1.8.4, pad-list crash at boot); 0 until then.
// Older add-ons have no export and count as on.
bool CamProbeProtonOff() {
    HMODULE m = GetModuleHandleW(L"Nioh3CamKiProbe.asi");
    auto active = m ? reinterpret_cast<int(__cdecl*)()>(GetProcAddress(m, "Nioh3CamKiProbeActive")) : nullptr;
    return active && active() == 0;
}
// Nonzero distance/lens settings use calibrated references, not live per-scene defaults.
// Zero always removes the key, releasing the camera to the native game calculation.
constexpr float kCamDistDefault = 585.f, kCamDistStep = 60.f, kCamDistMin = 50.f, kCamDistMax = 4000.f;
constexpr float kCamFovDefault = 47.5f, kCamFovStep = 5.f, kCamFovMin = 20.f, kCamFovMax = 90.f;
float g_camDist = 0.f, g_camFov = 0.f;
float g_camRight = 0.f, g_camUp = 0.f;
int g_lockOn = 100;  // #178504. 100 = the game's lock-on snap.
float g_camYaw = 0.f, g_camPitch = 0.f;  // #178512. Degrees. 0 = today's camera.
constexpr float kCamMarginDefault = 15.f;  // TASK #194554 CamFloorMargin (the game's own 15-unit margin)
float g_camMargin = kCamMarginDefault;
char g_camNote[160] = "";
// #194017 [Look] color filter (psoswap_look.inc): Display Overlays rows, saved to [Look], applied live
char g_lookNote[160] = "";
int LookIni(const wchar_t* k) { return (int)GetPrivateProfileIntW(L"Look", k, 0, g_ini.c_str()); }
colorgrade::Settings LookRead() {
    colorgrade::Settings st;
    st.filter = LookIni(L"Filter"); st.saturation = LookIni(L"Saturation"); st.contrast = LookIni(L"Contrast");
    st.brightness = LookIni(L"Brightness"); st.warmth = LookIni(L"Warmth"); st.sharpen = LookIni(L"Sharpen");
    return colorgrade::Sanitize(st);
}
// regression #194439: DrawImpl reads the cache, not the ini (25 ini reads per frame). Reloaded once per menu open
// (g_openedTick) and updated on every change.
colorgrade::Settings g_lookCache;
ULONGLONG g_lookCacheTick = ~0ull;
const colorgrade::Settings& LookCached() {
    if (g_lookCacheTick != g_openedTick) { g_lookCache = LookRead(); g_lookCacheTick = g_openedTick; }
    return g_lookCache;
}
int LookValue(const colorgrade::Settings& st, int k) {
    return k == kLookFilter ? st.filter : k == kLookSat ? st.saturation : k == kLookCon ? st.contrast : k == kLookBri ? st.brightness : k == kLookWarm ? st.warmth : st.sharpen;
}
void ChangeLook(int k, int dir) {
    colorgrade::Settings st = LookRead();
    int* v = k == kLookFilter ? &st.filter : k == kLookSat ? &st.saturation : k == kLookCon ? &st.contrast : k == kLookBri ? &st.brightness : k == kLookWarm ? &st.warmth : &st.sharpen;
    const int step = k == kLookSat ? 5 : k == kLookCon ? 3 : k == kLookSharp ? 10 : 1;
    if (dir == 0) *v = 0;
    else if (k == kLookFilter) *v = (*v + (dir > 0 ? 1 : colorgrade::kFilterCount - 1)) % colorgrade::kFilterCount;
    else *v += dir > 0 ? step : -step;
    st = colorgrade::Sanitize(st);
    static const wchar_t* const kLookKeys[kLookRowN] = {L"Filter", L"Saturation", L"Contrast", L"Brightness", L"Warmth", L"Sharpen"};
    wchar_t buf[16];
    swprintf(buf, 16, L"%d", LookValue(st, k));
    WritePrivateProfileStringW(L"Look", kLookKeys[k], buf, g_ini.c_str());
    g_lookCache = st; g_lookCacheTick = g_openedTick;
    if (!psoswap::LookArmed()) {
        snprintf(g_lookNote, sizeof(g_lookNote), "Saved. Applies after one game restart (the color pass is only watched when a filter is on at start, or [Look] Live = 1).");
    } else {
        psoswap::LookApply(st.filter, st.saturation, st.contrast, st.brightness, st.warmth, st.sharpen);
        snprintf(g_lookNote, sizeof(g_lookNote), "%s. Saved. Applies in about a second.",
                 colorgrade::Active(st) ? "Color filter on" : "Color filter off (the game's own picture)");
    }
    MLOG("Look row %d -> %d", k, LookValue(st, k));
}
std::wstring CamIniPath() {
    const size_t slash = g_ini.find_last_of(L"\\/");
    return (slash == std::wstring::npos ? L"" : g_ini.substr(0, slash + 1)) + L"Nioh3CamKiProbe.ini";
}
void CamReadIni() {
    if (g_ini.empty()) return;
    const auto p = CamIniPath();
    auto read = [&](const wchar_t* key, float lo, float hi) {
        wchar_t v[64]; GetPrivateProfileStringW(L"CamKiProbe", key, L"0", v, 64, p.c_str());
        float f = (float)_wtof(v);
        return std::isfinite(f) ? std::min(hi, std::max(lo, f)) : 0.f;
    };
    g_camRight = read(L"CamOffsetRight", -400.f, 400.f);
    g_camUp = read(L"CamOffsetUp", -400.f, 400.f);
    g_lockOn = (int)GetPrivateProfileIntW(L"CamKiProbe", L"LockOnStrength", 100, p.c_str());
    if (g_lockOn < 0) g_lockOn = 0;
    if (g_lockOn > 100) g_lockOn = 100;
    g_camYaw = read(L"CamYawDeg", -180.f, 180.f);
    g_camPitch = read(L"CamPitchDeg", -80.f, 80.f);
    {
        wchar_t v[64]; GetPrivateProfileStringW(L"CamKiProbe", L"CamFloorMargin", L"15", v, 64, p.c_str());
        const float f = (float)_wtof(v);
        g_camMargin = std::isfinite(f) ? std::min(100.f, std::max(0.f, f)) : kCamMarginDefault;
    }
    g_camDist = read(L"CamDist", 0.f, 4000.f);
    g_camFov = read(L"CamFovDeg", 0.f, 90.f);
}
bool CamAny() { return g_camDist > 0.f || g_camFov > 0.f || g_camRight != 0.f || g_camUp != 0.f || g_lockOn != 100 || g_camYaw != 0.f || g_camPitch != 0.f || g_camMargin != kCamMarginDefault; }
void CamWriteIni() {
    if (g_ini.empty()) return;
    const auto p = CamIniPath();
    wchar_t v[32];
    auto put = [&](const wchar_t* key, bool on, float val, const wchar_t* fmt) {
        swprintf(v, 32, fmt, val);
        WritePrivateProfileStringW(L"CamKiProbe", key, on ? v : nullptr, p.c_str());
    };
    put(L"CamDist", g_camDist > 0.f, g_camDist, L"%.0f");
    put(L"CamFovDeg", g_camFov > 0.f, g_camFov, L"%.1f");
    put(L"CamOffsetRight", g_camRight != 0.f, g_camRight, L"%.0f");
    put(L"CamOffsetUp", g_camUp != 0.f, g_camUp, L"%.0f");
    put(L"CamYawDeg", g_camYaw != 0.f, g_camYaw, L"%.0f");
    put(L"CamPitchDeg", g_camPitch != 0.f, g_camPitch, L"%.0f");
    put(L"CamFloorMargin", g_camMargin != kCamMarginDefault, g_camMargin, L"%.0f");
    swprintf(v, 32, L"%d", g_lockOn);
    WritePrivateProfileStringW(L"CamKiProbe", L"LockOnStrength", v, p.c_str());
}
// Always land on the unset center, including when coming from an old absolute
// INI value or an asymmetric clamped endpoint that is not a multiple of the step.
float CamStep(float value, int dir, float step, float lo, float hi) {
    if (!dir) return 0.f;
    if ((value < 0.f && dir > 0 && value >= -step) ||
        (value > 0.f && dir < 0 && value <= step)) return 0.f;
    return std::clamp(value + (dir < 0 ? -step : step), lo, hi);
}
float CamValue(int which) {
    if (which == kCamRight) return g_camRight;
    if (which == kCamUp) return g_camUp;
    if (which == kCamDistance) return g_camDist > 0.f ? g_camDist - kCamDistDefault : 0.f;
    return g_camFov > 0.f ? g_camFov - kCamFovDefault : 0.f;
}
void ChangeCamera(int which, int dir) {
    CamReadIni();
    if (which == kCamRight || which == kCamUp) {
        float& value = which == kCamRight ? g_camRight : g_camUp;
        value = CamStep(value, dir, 20.f, -400.f, 400.f);
    } else if (which == kCamDistance || which == kCamLens) {
        const bool distance = which == kCamDistance;
        const float ref = distance ? kCamDistDefault : kCamFovDefault;
        const float v = CamStep(CamValue(which), dir, distance ? kCamDistStep : kCamFovStep,
            (distance ? kCamDistMin : kCamFovMin) - ref, (distance ? kCamDistMax : kCamFovMax) - ref);
        (distance ? g_camDist : g_camFov) = v == 0.f ? 0.f : ref + v;
    } else if (which == kCamReset && dir == 0) {
        g_camDist = g_camFov = g_camRight = g_camUp = g_camYaw = g_camPitch = 0.f;
        g_camMargin = kCamMarginDefault;
        g_lockOn = 100;
    } else return;
    snprintf(g_camNote, sizeof(g_camNote), "Saved. Applies within 2 s. Zero releases the selected override to the game's own camera.");
    CamWriteIni();
}

// #79098: value writes only, safe on this thread. The file write waits for the menu's normal background save.
void VrsValuesChanged() {
    g_bootVrs = g_vrsVals.mode != 0;
    g_vrsEdited = true;
    g_dirty = true;
    gpuopt::VrsSetLive(g_vrsVals);
}
#include "menu_defaults_impl.h"

// dir: -1 left, +1 right, 0 = A / Enter
bool g_resumeHosted = false;  // #79226: set by SwitchTab while it opens a hosted tab
void Change(int id, int dir) {
    if (id == kResetPageRow || id == kCamRowFirst + kCamReset) { if (!dir) ResetCurrentPage(); return; }
    if(id==kSaveFilesRow){
        if(!dir&&(savefiles::Pending()||savefiles::ActionAllowed("open-menu"))){
            g_saveConfirm=0;g_saveName.clear();if(!savefiles::Pending())savefiles::RefreshSlots();EnterPage(pSaveFiles);
        }return;
    }
    if(id==kSaveCancelRow){if(!dir){savefiles::CancelPending();g_saveConfirm=0;}return;}
    if(id>=kSaveNamedFirst&&id<kSaveNamedFirst+savefiles::kMaxSlots){
        if(!dir&&!savefiles::Pending()&&savefiles::ActionAllowed("select-named-save")){
            const char* name=savefiles::SlotName(id-kSaveNamedFirst);
            if(*name&&!savefiles::IsActive(id-kSaveNamedFirst)){
                const auto now=Now();
                if(g_saveConfirm==id&&now-g_saveConfirmAt<5000){g_saveName=name;g_saveConfirm=0;if(savefiles::LiveAvailable())savefiles::QueueLive(name);else{g_saveConfirm=0;EnterPage(pSaveActions);}}
                else{g_saveConfirm=id;g_saveConfirmAt=now;}
            }
        }return;
    }
    if(id==kSaveLiveRow){if(!dir&&!savefiles::Pending()&&!g_saveName.empty())savefiles::QueueLive(g_saveName.c_str());g_saveConfirm=0;return;}
    if(id==kSaveOpenRow){if(!dir)savefiles::OpenFolder();return;}
    if(id==kSaveRefreshRow){if(!dir&&!savefiles::Pending()){savefiles::RefreshSlots();g_saveConfirm=0;}return;}
    if(id==kSaveBackupRow||id==kSaveSwitchRow){
        if(dir||savefiles::Pending()||!savefiles::ActionAllowed(id==kSaveBackupRow?"confirm-backup":"confirm-switch")){g_saveConfirm=0;return;}
        const auto now=Now();
        if(g_saveConfirm==id&&now-g_saveConfirmAt<5000){
            if(id==kSaveBackupRow)savefiles::QueueNewBackup();
            else if(!g_saveName.empty())savefiles::QueueNamed(g_saveName.c_str(),false);
            g_saveConfirm=0;
        }else{g_saveConfirm=id;g_saveConfirmAt=now;}
        return;
    }
    if (id == kRematchRow || id == kPracticeRow || id == kPlayerRow) {
        // user #13223: open the add-on directly on its Boss Rematch / Practice page; an older add-on refuses the action -> its own root
        if (dir == 0 && RefreshRematchHost(Now()) &&
            ((g_resumeHosted && PostRematchAction(id == kPlayerRow ? rmb::ResumePlayer : id == kRematchRow ? rmb::ResumeRematch : rmb::ResumePractice)) ||
             PostRematchAction(id == kPlayerRow ? rmb::OpenPlayer : id == kRematchRow ? rmb::OpenRematch : rmb::OpenPractice) || PostRematchAction(rmb::OpenMenu))) {
            g_rematchPage = true; g_rematchOpened = false; g_hostTab = id;
            if (id != kPlayerRow) g_modeSelection.Choose(id == kRematchRow ? 1 : 2, TrainingMode());
            for (auto& repeat : g_rep) repeat = 0;
        }
        return;
    }
    if (id == kModMenuRow) {  // #38077: back to the menu's top-level page (page trail reset, cursor on its first row)
        if (dir == 0) { g_pages.Reset(); g_sel = TopLevelSel(); for (auto& repeat : g_rep) repeat = 0; MLOG("Mod menu row: top-level page"); }
        return;
    }
    if (id == kCloseTopRow) { if (dir == 0) Close("Close row"); return; }
    if (id == kUpdatePageRow) { if (dir == 0) LaunchUpdatePage(); return; }
    if (id == kPatchNotesRow) { if (dir >= 0) { LoadPatchOwnRefs(); EnterPage(pPatchNotes); } return; }
    if (id == kAiTabRow) { if (dir >= 0) { g_aiNote[0] = 0; EnterPage(pAiBehaviour); } return; }
    if (id >= kAiRowFirst && id < kAiRowFirst + kAiRowN) { ChangeAi(id - kAiRowFirst, dir); return; }
    if (id >= kPatchRelFirst && id < kPatchRelFirst + patchnotes::kReleaseN) {
        if (dir >= 0) { g_patchRel = id - kPatchRelFirst; EnterPage(pPatchRelease); }
        return;
    }
    if (id >= kPatchLineFirst && id < kPatchLineFirst + kPatchLineMax) return;  // reading rows
    if (id == kReverseModsRow) { if (dir == 0) DoReverseMods(Now()); return; }
    if (id == kReportRow) { if (dir == 0) { MarkReportAnchor(); rbox::OpenBox(g_okFromPad); g_rbOn = 1; } return; }  // #64882: the text box; its last row is the old DoReport
    if (id >= kPsRowFirst && id < kPsRowFirst + kPsToggleN) { ChangePs(id - kPsRowFirst); return; }
    if (id == kPsAllRowsRow || id == kPsAllKeysRow) { ChangePsMaster(id == kPsAllKeysRow, dir); return; }
    if (id == kTimeOfDayRow || id == kWeatherRow) { ChangeSky(id, dir); return; }
    if (id >= kLookRowFirst && id < kLookRowFirst + kLookRowN) { ChangeLook(id - kLookRowFirst, dir); return; }
    if (id == kPlayerLogRow) { ChangePlayerLog(dir); return; }
    if (id == kBossKiDrainRow) { ChangeBossKiDrain(dir); return; }  // #177741
    if (id == kHoldKiBreakRow) { ChangeHoldKiBreak(dir); return; }  // #177741
    if (id == kShareDataRow) {  // A flips, Right = ON, Left = OFF
        const bool on = dir > 0 ? true : dir < 0 ? false : !crashupload::ShareData();
        if (on != crashupload::ShareData()) crashupload::SetShareData(on);
        MLOG("Share data row -> %d", on ? 1 : 0);
        return;
    }
    if (id == kVrsPageRow) { if (dir >= 0 && gpuopt::VrsSupport() >= 0) { g_vrsAdvanced = vrsmenu::LevelOf(g_vrsVals) == vrsmenu::kLevelCustom && vrsmenu::StrengthOf(g_vrsVals) < 0; EnterPage(pVrsTune); } return; }
    if (id >= kVrsRowFirst && id < kVrsRowFirst + vrsmenu::kRowN) {
        if (id == kVrsRowFirst + vrsmenu::kRowAdvanced) { g_vrsAdvanced = !g_vrsAdvanced; return; }
        if (vrsmenu::Step(g_vrsVals, id - kVrsRowFirst, dir)) { g_vrsPresetOn = false; VrsValuesChanged(); }
        return;
    }
    if (id >= kCamRowFirst && id < kCamRowFirst + kCamRowN) {
        if (id != kCamRowFirst + kCamReset && !CamProbeLoaded()) {
            snprintf(g_camNote, sizeof(g_camNote), "Needs the CamKiProbe add-on. Nioh3CamKiProbe.asi is not loaded, so this row does nothing.");
            return;
        }
        if (id != kCamRowFirst + kCamReset && CamProbeProtonOff()) {
            snprintf(g_camNote, sizeof(g_camNote), "Linux/Proton: the camera turns on once you are in the world (or OnProton=2 in Nioh3CamKiProbe.ini switched it off).");
            return;
        }
        ChangeCamera(id - kCamRowFirst, dir);
        return;
    }
    if (id == kLockOnCamRow) {  // #178504
        if (!CamProbeLoaded()) {
            snprintf(g_camNote, sizeof(g_camNote), "Needs the CamKiProbe add-on. Nioh3CamKiProbe.asi is not loaded, so this row does nothing.");
            return;
        }
        if (CamProbeProtonOff()) {
            snprintf(g_camNote, sizeof(g_camNote), "Linux/Proton: the camera turns on once you are in the world (or OnProton=2 in Nioh3CamKiProbe.ini switched it off).");
            return;
        }
        CamReadIni();
        if (dir == 0) g_lockOn = 100;
        else if (dir > 0) g_lockOn = (std::min)(100, (g_lockOn / 10 + 1) * 10);
        else g_lockOn = (std::max)(0, ((g_lockOn + 9) / 10 - 1) * 10);
        if (g_lockOn <= 0) snprintf(g_camNote, sizeof(g_camNote), "Lock-on no longer moves the camera. Saved. Applies within 2 s.");
        else if (g_lockOn >= 100) snprintf(g_camNote, sizeof(g_camNote), "Lock-on camera is the game's own snap. Saved. Applies within 2 s.");
        else snprintf(g_camNote, sizeof(g_camNote), "Lock-on moves the camera %d%% of the way. Saved. Applies within 2 s.", g_lockOn);
        CamWriteIni();
        return;
    }
    if (id == kCamMarginRow) {  // TASK #194554
        if (!CamProbeLoaded()) {
            snprintf(g_camNote, sizeof(g_camNote), "Needs the CamKiProbe add-on. Nioh3CamKiProbe.asi is not loaded, so this row does nothing.");
            return;
        }
        CamReadIni();
        g_camMargin = dir == 0 ? kCamMarginDefault : std::clamp(g_camMargin + (dir < 0 ? -5.f : 5.f), 0.f, 100.f);
        snprintf(g_camNote, sizeof(g_camNote), "Moved camera keeps %.0f units from floors and walls%s. Saved. Applies within 2 s.", g_camMargin,
                 g_camMargin == kCamMarginDefault ? " (default)" : "");
        CamWriteIni();
        return;
    }
    if (id == kCamYawRow || id == kCamPitchRow) {  // #178512
        if (!CamProbeLoaded()) {
            snprintf(g_camNote, sizeof(g_camNote), "Needs the CamKiProbe add-on. Nioh3CamKiProbe.asi is not loaded, so this row does nothing.");
            return;
        }
        if (CamProbeProtonOff()) {
            snprintf(g_camNote, sizeof(g_camNote), "Linux/Proton: the camera turns on once you are in the world (or OnProton=2 in Nioh3CamKiProbe.ini switched it off).");
            return;
        }
        CamReadIni();
        float& value = id == kCamYawRow ? g_camYaw : g_camPitch;
        const float lim = id == kCamYawRow ? 180.f : 80.f;
        value = CamStep(value, dir, 5.f, -lim, lim);
        if (value == 0.f) snprintf(g_camNote, sizeof(g_camNote), "%s is the game's own camera. Saved. Applies within 2 s.", id == kCamYawRow ? "Rotate" : "Tilt");
        else snprintf(g_camNote, sizeof(g_camNote), "%s %+.0f degrees. Saved. Applies within 2 s.", id == kCamYawRow ? "Rotate" : "Tilt", value);
        CamWriteIni();
        return;
    }
    if (id == kFrameMeterRow) { ChangeFrameMeter(); return; }
    if (id == kFrameMeterStyleRow) { ChangeFrameMeterStyle(dir); return; }
    if (id == kFrameMeterSizeRow) { ChangeFrameMeterSize(dir); return; }
    if (FrameMeterPlaceWhat(id) >= 0) { ChangeFrameMeterPlace(id, dir); return; }
    if (id == kKiWindowRow) { ChangeKiWindow(); return; }
    if (id >= kSettingRow && id < kSettingRow + kConfigN) { ChangeConfig(id - kSettingRow, dir); return; }
    if (id >= kCount) {
        if (dir != 0) return;
        if (id == kBackRow) Back();
        else if (id < kBackRow) EnterPage(id - kPageRow);
        return;
    }
    if (ReadOnly(id)) return;
    if (id == kSave) {
        if (dir == 0) StartSave();
        return;
    }
    if (id == kClose) {
        if (dir == 0) Close("Close menu item");
        return;
    }
    if (id == kPage) {
        g_page ^= 1;
        MLOG("settings page -> %s", FlatPageName());
        return;
    }
    if (!Available(id)) return;
    osd::OverlaySettings& o = osd::Overlay();
    if (IsExp(id)) {
        const int e = id - kXW6;
        if (volatile uint32_t* sw = g_host.exp[e].enable) {
            *sw = *sw ? 0u : 1u;
            g_expIni[e] = *sw ? 1 : 0;
        } else {
            g_expIni[e] = !g_expIni[e];
        }
    } else if (IsEp(id)) {  // 1.7.59: Left/Right step the level, A cycles (wraps to the game's value)
        const int e = id - kEp0, nl = extraperf::Levels(e), l = extraperf::Level(e);
        extraperf::SetLevel(e, dir == 0 ? (l + 1) % nl : std::clamp(l + dir, 0, nl - 1));
    } else if (id == kEpPre) {  // next / previous preset, applied at once (Handheld order: Balanced -> Performance -> 60)
        static const int kPreOrder[extraperf::kNumPresets] = {
            extraperf::kPresetGame, extraperf::kPresetPerformance, extraperf::kPresetPotato,
            extraperf::kPresetRisky, extraperf::kPresetExtreme, extraperf::kPresetExtremeHQ,
            extraperf::kPresetHandheldBalanced, extraperf::kPresetHandheld, extraperf::kPresetHandheld60};
        const int m = extraperf::MatchPreset();
        int idx = 0;
        for (int i = 0; i < extraperf::kNumPresets; ++i) if (kPreOrder[i] == m) { idx = i; break; }
        g_selectedEpPreset = kPreOrder[(idx + (dir < 0 ? extraperf::kNumPresets - 1 : 1)) % extraperf::kNumPresets];
        extraperf::ApplyPreset(g_selectedEpPreset);
        if (extraperf::PresetWantsWorldShading(g_selectedEpPreset) && !g_bootVrs) {  // #150301/#151155: Handheld presets include VRS 70 (glitter guard + chars sharp)
            g_vrsPresetOn = false; g_vrsVals = vrsmenu::Values{}; g_vrsVals.mode = 1; g_vrsVals.wide = extraperf::kHandheldVrsWide;
            VrsValuesChanged();
            g_vrsFromHandheld = true;
        } else if (!extraperf::PresetWantsWorldShading(g_selectedEpPreset) && g_vrsFromHandheld) {  // #150788 leaving Handheld undoes its VRS
            g_vrsPresetOn = false; g_vrsVals.mode = 0;
            VrsValuesChanged();
            g_vrsFromHandheld = false;
        }
    } else if (id == kVrs && dir != 0) {  // #151081 Left/Right = the Off + 1-6 strength slider (human #150939)
        g_vrsFromHandheld = false;
        if (vrsmenu::Step(g_vrsVals, vrsmenu::kRowStrength, dir)) { g_vrsPresetOn = false; VrsValuesChanged(); }
    } else if (id == kVrs) {
        g_vrsFromHandheld = false;  // manual World shading choice wins
        g_vrsPresetOn = !g_bootVrs;
        if (g_vrsPresetOn) { g_vrsVals = vrsmenu::Values{}; g_vrsVals.mode = 1; g_vrsVals.wide = vrsmenu::kWideSharpChars; }  // #151155 2x2 + glitter guard + sharp chars (70)
        else g_vrsVals.mode = 0;
        VrsValuesChanged();
    } else if (id == kRd) {  // left/right steps 0.05; A returns to 1.00. Falls through so the ini is marked dirty.
        extraperf::StepRd(dir);
    } else if (id == kPam) {  // #151195: Left/Right 100 / 75 / 50; A returns to 100. Falls through so the ini is marked dirty.
        extraperf::StepPam(dir);
    } else if (id == kSharp) {  // #67772: Left/Right step, A cycles (wraps to the game's value)
        const int l = extraperf::SharpLevel(), nl = extraperf::kSharpLevels;
        extraperf::SetSharpLevel(dir == 0 ? (l + 1) % nl : std::clamp(l + dir, 0, nl - 1));
    } else if (id == kGpu) {
        gpuopt::SetBatching(!gpuopt::Batching());
    } else if (id == kGR2a || id == kGR2b || id == kGR1) {
        gpuopt::SetRewrite(id - kGR2a, !gpuopt::Rewrite(id - kGR2a));
    } else
    switch (id) {
        case kLat: {
            int v = o.maxLatency;
            if (dir == 0) v = v ? 0 : 1;
            else v = (v + (dir > 0 ? 1 : 3)) % 4;
            o.maxLatency = v;
            break;
        }
        case kFrameWarp:
            fwarp::SetMode(fwarp::Mode() ? 0 : 1);
            break;
        case kVrr: case kHitStop: case kW3: case kW3Mode: case kL1: case kF1: case kWk: SetLiveBool(id, !LiveBool(id)); break;
        case kR1: {
            int v = (int)*g_host.r1Timeout;
            if (dir == 0) v = v ? 0 : (int)(g_host.r1Default ? g_host.r1Default : 2);
            else v = std::clamp(v + dir, 0, 16);
            *g_host.r1Timeout = (uint32_t)v;
            break;
        }
        case kFps: o.fpsCounter = !o.fpsCounter; break;
        case kAutoCont: SetAutoContinue(*g_host.autoContinue == 0); break;
        case kFreeze: g_cfg.freezeGame = !g_cfg.freezeGame; break;
        case kHint: g_cfg.pauseHint = (g_cfg.pauseHint + (dir < 0 ? 2 : 1)) % 3; break;  // Always -> Off -> In game menus
        case kFrameTime: o.frameTime = !o.frameTime; break;
        case kSpeed: o.speed = !o.speed; break;
        case kPos: o.pos = (o.pos + (dir < 0 ? 3 : 1)) & 3; break;
        case kOffX: case kOffY: {
            int& v = id == kOffX ? o.offX : o.offY;
            if (!o.offUser) {  // first nudge: take over the current effective values
                o.offX = osd::OffsetX();
                o.offY = osd::OffsetY();
                o.offUser = true;
            }
            if (dir == 0) v = id == kOffX ? 0 : osd::DefaultOffsetY(o.pos);
            else v = std::clamp(v + (dir < 0 ? -20 : 20), id == kOffX ? -1900 : -1060, id == kOffX ? 1900 : 1060);
            break;
        }
        case kPerfNote: return;
        case kScale: {
            float v = o.scale + (dir < 0 ? -0.5f : 0.5f);
            if (dir == 0 && v > 6.0f) v = 0.5f;
            o.scale = std::clamp(std::round(v * 2.0f) / 2.0f, 0.5f, 6.0f);
            break;
        }
        case kWorkerCap: {
            int v = g_bootWorkerCap;
            if (dir == 0) v = v ? 0 : 10;
            else if (dir > 0) v = v ? std::min(v + 1, 31) : 6;
            else v = v > 6 ? v - 1 : 0;
            g_bootWorkerCap = v;
            break;
        }
        case kP12: g_bootP12 = !g_bootP12; break;
        case kL1Wine: g_bootL1Wine = !g_bootL1Wine; break;
        case kFgWine: g_bootFgWine = !g_bootFgWine; break;
        case kFwp: g_bootFwp = g_bootFwp ? 0 : 1; break;
        case kFgQueue: g_bootFgQueue = g_bootFgQueue ? 0 : 1; break;
        default: return;
    }
    SyncConfigFromLive(id);
    g_dirty = true;
    char v[64];
    uint32_t c;
    Value(id, v, sizeof(v), c);
    MLOG("%s%s%s -> %s", kItems[id].plain, kItems[id].tech[0] ? " " : "", kItems[id].tech, v);
}

void Move(int dir) {
    int rows[kMenuRowCap];
    const int n = PageRows(rows, true);
    if (!n) return;
    int pos = 0;
    for (int i = 0; i < n; ++i) if (rows[i] == g_sel) pos = i;
    g_sel = rows[menu_nav::Wrap(pos, dir, n)];
}

void MovePage(int dir) {
    int rows[kMenuRowCap];
    const int n = PageRows(rows, true);
    if (!n) return;
    int pos = 0;
    for (int i = 0; i < n; ++i) if (rows[i] == g_sel) pos = i;
    g_sel = rows[menu_nav::PageStep(pos, dir * 10, n)];
}

// user #44232: while the menu is open LB / RB step through the first page's destinations ("tabs"), in the order that page lists
// them (Boss Matches, Practice, Display Overlays, Camera settings, Settings, Save files - whatever is shown this session). From the
// first page itself RB goes to the first tab and LB to the last; the ends wrap. View / Create returns to the first page (TryPadHome).
bool IsTabRow(int id) { return id == kAiTabRow || id == kRematchRow || id == kPracticeRow || id == kPlayerRow || id == kSaveFilesRow || id == kPatchNotesRow || (id >= kPageRow && id < kBackRow); }
int TabRows(int* out) {
    const int page = g_pages.page;
    g_pages.page = pRoot;  // PageRows describes the current page; borrow the first page's list (Present thread only)
    int rows[kMenuRowCap];
    const int n = PageRows(rows, true);
    g_pages.page = page;
    int k = 0;
    for (int i = 0; i < n; ++i)
        if (IsTabRow(rows[i]) && (rows[i] != kSaveFilesRow || savefiles::Pending() || savefiles::Allowed())) out[k++] = rows[i];  // #79548: Saves is on the strip only while its page can stay open (the page is closed again while save actions are locked: fight, home)
    return k;
}
// the tab the player is in: the hosted page's tab, else the first-page row the page trail started from (0 = on the first page)
int CurrentTab() {
    if (g_rematchPage) return g_hostTab;
    if (!g_pages.depth) return 0;
    const int top = g_pages.depth >= 2 ? g_pages.pages[1] : g_pages.page;
    if (top == pPatchNotes || top == pPatchRelease) return kPatchNotesRow;
    if (top == pAiBehaviour) return kAiTabRow;
    return top == pSaveFiles || top == pSaveActions ? kSaveFilesRow : kPageRow + top;
}
const char* TabName(int id) {
    return id == kAiTabRow ? "AI Behaviour" : id == kPatchNotesRow ? "Patch notes" : id == kRematchRow ? "Boss Matches" : id == kPracticeRow ? "Training" : id == kPlayerRow ? "Player" : id == kSaveFilesRow ? "Save files" : PageName(id - kPageRow);
}
// #44353: the tab bar row at the top of every page: Home (the first page) then the LB / RB order, short names
const char* TabShort(int id) {
    if (!id) return "Home";
    if (id == kRematchRow) return "Boss";
    if (id == kPlayerRow) return "Player";
    if (id == kPracticeRow) return "Training";  // the first page names this row Training
    if (id == kSaveFilesRow) return "Saves";
    if (id == kPatchNotesRow) return "Notes";
    if (id == kAiTabRow) return "AI";
    const int pg = id - kPageRow;
    return pg == pDisplay ? "Display" : pg == pCamera ? "Camera" : pg == pSettings ? "Optimize" : PageName(pg);
}
// draws the row at (x, y) within `cols` columns; the current tab is "[name]" in gold on the soft gold wash, the rest gray
void DrawTabBar(float x, float y, int cols, float cw, float lineH, float sc, float a) {
    namespace ms = menu_style;
    int tabs[kMenuRowCap + 1], lens[kMenuRowCap + 1];
    tabs[0] = 0;
    const int n = 1 + TabRows(tabs + 1), cur = CurrentTab();
    int ci = 0;
    for (int i = 0; i < n; ++i) {
        lens[i] = (int)strlen(TabShort(tabs[i]));
        if (tabs[i] == cur) ci = i;
    }
    menu_nav::TabSeg seg[kMenuRowCap + 1];
    bool moreL, moreR;
    const int k = menu_nav::TabBar(lens, n, ci, cols, seg, moreL, moreR);
    if (moreL) osd::DrawText(x, y, "<", ms::Fade(cDim, a), sc);
    for (int i = 0; i < k; ++i) {
        const bool on = seg[i].tab == ci;
        char b[64];
        snprintf(b, sizeof b, "%c%s%c", on ? '[' : ' ', TabShort(tabs[seg[i].tab]), on ? ']' : ' ');
        const float sx = x + (float)seg[i].col * cw;
        if (on) osd::DrawRect(sx, y - sc, (float)seg[i].len * cw, lineH, ms::Fade(ms::kAccentSoft, a));
        osd::DrawText(sx, y, b, ms::Fade(on ? ms::kAccent : cGray, a), sc);
    }
    if (moreR) osd::DrawText(x + (float)(cols - 1) * cw, y, ">", ms::Fade(cDim, a), sc);
}
// #79226: LB / RB walk one loop: Home, then the tab row's tabs, then Home again (LB the same loop backwards). A tab that cannot open
// right now (add-on busy, save files locked) is skipped in the same direction, so the tab lit is always the tab shown.
void SwitchTab(int dir) {
    int tabs[kMenuRowCap + 1];
    tabs[0] = 0;
    const int n = 1 + TabRows(tabs + 1);
    if (n <= 1) return;
    const int cur = CurrentTab();
    int pos = 0;
    for (int i = 0; i < n; ++i) if (tabs[i] == cur) pos = i;
    for (int step = 0; step < n - 1; ++step) {
        pos = menu_nav::Wrap(pos, dir, n);
        const int next = tabs[pos];
        if (next == CurrentTab()) return;
        const bool hosted = next == kRematchRow || next == kPracticeRow || next == kPlayerRow;
        if (hosted && g_rematchPage) {  // Boss Matches <-> Practice: the add-on switches its page in place (its OpenRematch / OpenPractice)
            const bool ok = PostRematchAction(next == kPlayerRow ? rmb::ResumePlayer : next == kRematchRow ? rmb::ResumeRematch : rmb::ResumePractice) ||
                            PostRematchAction(next == kPlayerRow ? rmb::OpenPlayer : next == kRematchRow ? rmb::OpenRematch : rmb::OpenPractice);
            if (!ok) continue;
            for (auto& repeat : g_rep) repeat = 0;
            g_rematchOpened = false; g_hostTab = next;
            if (next != kPlayerRow) g_modeSelection.Choose(next == kRematchRow ? 1 : 2, TrainingMode());
            MLOG("tab %s: %s", dir > 0 ? "RB" : "LB", TabName(next));
            return;
        }
        if (g_rematchPage) CloseRematchHostPage();
        g_pages.Reset();
        for (auto& repeat : g_rep) repeat = 0;
        if (!next) {
            g_sel = TopLevelSel();
            MLOG("tab %s: Home", dir > 0 ? "RB" : "LB");
            return;
        }
        g_sel = next;
        g_resumeHosted = true;  // returning to a hosted tab restores its page, row and filter
        Change(next, 0);
        g_resumeHosted = false;
        if (CurrentTab() != next) { g_sel = TopLevelSel(); continue; }  // did not open: try the next tab
        MLOG("tab %s: %s", dir > 0 ? "RB" : "LB", TabName(next));
        return;
    }
}

// ---- remote control (vpad pipe -> Present thread) ---------------------------------------------------------------------------
// One request at a time: the caller posts it (state 1), the Present thread takes it (2), runs it and marks it done (3).
struct RemoteReq {
    char key[48];
    char text[200];
    int set, value, rc;
    char reply[200];
};
RemoteReq g_rem;
SRWLOCK g_remLock = SRWLOCK_INIT;  // serialises Remote() callers
volatile LONG g_remState = 0;

void NormKey(const char* s, char* out, size_t n) {  // drop parentheses / spaces, upper case
    size_t k = 0;
    for (; *s && k + 1 < n; ++s)
        if (*s != '(' && *s != ')' && *s != ' ') out[k++] = (char)toupper((unsigned char)*s);
    out[k] = 0;
}
int FindItem(const char* key) {
    char want[48], have[48];
    NormKey(key, want, sizeof(want));
    if (!strcmp(want, "AUTOCONTINUELOAD")) return kAutoCont;
    if (!strcmp(want, "FPS")) return kFps;
    if (!strcmp(want, "FRAMETIME")) return kFrameTime;
    if (!strcmp(want, "SPEED")) return kSpeed;
    for (int id = 0; id < kCount; ++id) {  // enum order: kL1 / kF1 come before their Proton next-launch twins
        if (!kItems[id].tech[0]) continue;
        NormKey(kItems[id].tech, have, sizeof(have));
        if (!strcmp(want, have)) return id;
    }
    for (int e = 0; e < kNumExp; ++e) {
        char k[48];
        WideCharToMultiByte(CP_UTF8, 0, kExpIniKey[e], -1, k, (int)sizeof(k), nullptr, nullptr);
        NormKey(k, have, sizeof(have));
        if (!strcmp(want, have)) return kXW6 + e;
    }
    return -1;
}
// current value of a remotely settable item; false = not settable remotely
bool RemoteValue(int id, int& v) {
    osd::OverlaySettings& o = osd::Overlay();
    if (IsExp(id)) {
        const ExpFix& x = g_host.exp[id - kXW6];
        v = x.enable ? (*x.enable != 0) : (g_expIni[id - kXW6] != 0);
        return true;
    }
    if (IsEp(id)) {
        v = extraperf::Level(id - kEp0);
        return true;
    }
    if (id == kEpPre) {
        v = extraperf::MatchPreset();  // -1 = custom
        return true;
    }
    if (id == kRd) {
        v = extraperf::RdPct();  // 50..100; 50 is distance 0.50
        return true;
    }
    if (id == kPam) {
        v = extraperf::PamPct();  // 100 / 75 / 50
        return true;
    }
    if (id == kSharp) {
        v = extraperf::SharpLevel();  // 0 game, 1..5 = 0.0 .. 1.0
        return true;
    }
    switch (id) {
        case kVrr: case kW3: case kW3Mode: case kL1: case kF1: case kWk: v = LiveBool(id) ? 1 : 0; return true;
        case kHitStop: v = LiveBool(kHitStop) ? 1 : 0; return true;  // GH #159 live vrr_hsOn
        case kR1: v = (int)*g_host.r1Timeout; return true;
        case kLat: v = o.maxLatency; return true;
        case kFrameWarp: v = fwarp::Mode(); return true;
        case kGpu: v = gpuopt::Batching() ? 1 : 0; return true;
        case kGR2a: case kGR2b: case kGR1: v = gpuopt::Rewrite(id - kGR2a) ? 1 : 0; return true;
        case kFps: v = o.fpsCounter ? 1 : 0; return true;
        case kFrameTime: v = o.frameTime ? 1 : 0; return true;
        case kSpeed: v = o.speed ? 1 : 0; return true;
        case kAutoCont: v = *g_host.autoContinue ? 1 : 0; return true;
        case kHint: v = g_cfg.pauseHint; return true;
        case kFreeze: v = g_cfg.freezeGame; return true;
        case kVrs: v = g_bootVrs ? 1 : 0; return true;
        case kWorkerCap: v = g_bootWorkerCap; return true;
        case kP12: v = g_bootP12; return true;
        case kL1Wine: v = g_bootL1Wine; return true;
        case kFgWine: v = g_bootFgWine; return true;
        case kFwp: v = g_bootFwp; return true;
        case kFgQueue: v = g_bootFgQueue; return true;
        default: return false;
    }
}
void LogItem(int id) {
    char v[64];
    uint32_t c;
    Value(id, v, sizeof(v), c);
    MLOG("%s%s%s -> %s", kItems[id].plain, kItems[id].tech[0] ? " " : "", kItems[id].tech, v);
}
void RunRemote(RemoteReq& q) {
    q.rc = -1;
    if (!_stricmp(q.key, "HideHudIds")) {
        if (q.set) {
            char numeric[24];
            snprintf(numeric, sizeof(numeric), "%d", q.value);
            const char* ids = q.text[0] ? q.text : numeric;
            if (!hudhide::SetIdsLive(ids)) {
                snprintf(q.reply, sizeof(q.reply), "invalid HUD IDs: use comma-separated 0..255 or none; previous mask preserved");
                return;
            }
            hudhide::SyncIds(); // apply before acknowledging; this runs on Present
            if (g_log) g_log("HUD raw IDs -> %s (redirected=%d unavailable=%d)", ids,
                hudhide::g_redirected, hudhide::g_idsBad);
        }
        const auto* m = hudhide::g_extra;
        snprintf(q.reply, sizeof(q.reply), "HideHudIds mask=%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X (%s; named toggles unchanged)",
            m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7],
            hudhide::g_idsBad ? "unavailable" : hudhide::g_redirected ? "redirected" : "off");
        q.rc = hudhide::g_idsBad ? -1 : 0;
        return;
    }
    for (int i = 0; i < kConfigN; ++i) {  // catalog Choice rows live-applied by the menu (e.g. HideGameHud, HideHud*): 'menu set <key> 0|1'
        const auto& d = kConfigSettings[i];
        if (_stricmp(d.key, q.key) || d.apply != setting_ui::Apply::MenuLive || d.kind != setting_ui::Kind::Choice) continue;
        if (q.set && (atoi(g_configValues.values[(size_t)i].text.c_str()) != 0) != (q.value != 0)) ChangeConfig(i, 0);
        if (strcmp(d.key, "HideGameHud") && hudhide::ElemIndex(d.key) < 0)
            snprintf(q.reply, sizeof(q.reply), "%s = %s", d.key, g_configValues.values[(size_t)i].text.c_str());
        else  // #44877: HUD hide rows also report the widget-id redirect state
            snprintf(q.reply, sizeof(q.reply), "%s = %s (ids %s)", d.key, g_configValues.values[(size_t)i].text.c_str(),
                     hudhide::g_idsBad ? "unavailable" : hudhide::g_redirected ? "redirected" : "off");
        q.rc = 0;
        return;
    }
    const int id = FindItem(q.key);
    if (id < 0) {
        snprintf(q.reply, sizeof(q.reply), "no menu item '%s'", q.key);
        return;
    }
    int cur = 0;
    if (!Visible(id) || ReadOnly(id) || !Available(id) || !RemoteValue(id, cur)) {
        snprintf(q.reply, sizeof(q.reply), "'%s' (%s) is %s", q.key, kItems[id].plain,
                 !Available(id) ? NaText(id) : !Visible(id) ? "not shown this session" : "not settable remotely");
        return;
    }
    if (q.set) {
        osd::OverlaySettings& o = osd::Overlay();
        switch (id) {
            case kR1:
                *g_host.r1Timeout = (uint32_t)std::clamp(q.value, 0, 16);
                g_dirty = true;
                LogItem(id);
                break;
            case kLat:
                o.maxLatency = std::clamp(q.value, 0, 3);
                g_dirty = true;
                LogItem(id);
                break;
            case kFrameWarp:
                fwarp::SetMode(std::clamp(q.value, 0, 2));
                g_dirty = true;
                LogItem(id);
                break;
            case kFreeze:
                g_cfg.freezeGame = q.value ? 1 : 0;
                g_dirty = true;
                LogItem(id);
                break;
            case kHitStop:  // GH #159: 'menu set HitStopFix 0|1' writes vrr_hsOn live
                SetLiveBool(kHitStop, q.value != 0);
                g_dirty = true;
                LogItem(kHitStop);
                break;
            case kHint:
                g_cfg.pauseHint = std::clamp(q.value, 0, 2);
                g_dirty = true;
                LogItem(id);
                break;
            case kWorkerCap:
                g_bootWorkerCap = q.value <= 0 ? 0 : std::clamp(q.value, 6, 31);
                g_dirty = true;
                LogItem(id);
                break;
            case kEpPre:  // 1.7.59: 0 game, 1 Performance, 2 Potato, 3 Risky, 4 Extreme, 5 Extreme HQ (#67772)
                g_selectedEpPreset = std::clamp(q.value, 0, extraperf::kNumPresets - 1);
                extraperf::ApplyPreset(g_selectedEpPreset);
                g_dirty = true;
                LogItem(id);
                break;
            case kRd:  // 50..100 percent. 50 = half distance. Snapped to 5.
                extraperf::SetRdPct(q.value);
                g_dirty = true;
                LogItem(id);
                break;
            case kPam:  // #151195: 100 / 75 / 50 percent of the particles every effect emits
                extraperf::SetPamPct(q.value);
                g_dirty = true;
                LogItem(id);
                break;
            case kSharp:  // #67772: 0 game, 1..5 = FSR sharpness 0.0 / 0.25 / 0.5 / 0.75 / 1.0
                extraperf::SetSharpLevel(q.value);
                g_dirty = true;
                LogItem(id);
                break;
            default:
                if (IsEp(id)) {  // 1.7.59 Extra performance level (0 = game)
                    extraperf::SetLevel(id - kEp0, q.value);
                    g_dirty = true;
                    LogItem(id);
                    break;
                }
                // bool items: one menu press when the state differs (logs 'MENU: <label> -> <value>')
                if ((cur != 0) != (q.value != 0)) Change(id, 0);
                break;
        }
        SyncConfigFromLive(id);
        RemoteValue(id, cur);
    }
    char v[64];
    uint32_t c;
    Value(id, v, sizeof(v), c);
    snprintf(q.reply, sizeof(q.reply), "%s%s%s = %s (value %d)", kItems[id].plain, kItems[id].tech[0] ? " " : "", kItems[id].tech, v, cur);
    q.rc = 0;
}
void ProcessRemote() {
    if (InterlockedCompareExchange(&g_remState, 2, 1) != 1) return;
    RunRemote(g_rem);
    InterlockedExchange(&g_remState, 3);
}

// ---- per-present processing -----------------------------------------------------------------------------------------------
struct Rates {
    ULONGLONG t0 = 0;
    long w3 = 0, l1 = 0, fg = 0;
    uint32_t kk = 0, ks = 0;
    double rW3 = -1, rL1 = -1, rFg = -1, rKk = -1, rKs = -1;
    // experimental
    long w6 = 0, w6s = 0;
    long long w6t = 0;
    uint32_t pps = 0, m1r = 0, x1s = 0;
    uint64_t fh = 0, fm = 0, e1s = 0;
    double rW6 = 0, w6Us = 0, rPps = 0, fpcPct = -1, rM1 = 0, rX1 = 0, rE1 = 0;
    long gf = 0;
    long long gft = 0;
    double rGf = 0, gfUs = 0;
    long long wgs = 0;
    long ds = 0;
    double rWg = 0, rDs = 0;
};
Rates g_rates;
ULONGLONG g_lastOwnPad = 0, g_lastOwnPadScan = 0, g_lastOwnKey = 0;
bool g_ownConnected[4] = {};
bool g_loggedPadFallback = false, g_loggedKeyFallback = false;

// pause detection
uint8_t g_stopFlags = 0xFF;     // last logged value
int g_stopLogs = 0;
uint32_t g_lastFrame = 0;
ULONGLONG g_frameAdvAt = 0, g_pauseCandSince = 0;
bool g_paused = false;

template <class T>
T ReadPtr(volatile T* p) { return p ? *p : T(); }

void SampleRates(ULONGLONG t) {
    Rates& r = g_rates;
    const long w3 = ReadPtr(g_host.w3Count), l1 = ReadPtr(g_host.l1Count), fg = ReadPtr(g_host.fgCount);
    const uint32_t kk = ReadPtr(g_host.wkKept), ks = ReadPtr(g_host.wkSkipped);
    if (r.t0 && t - r.t0 >= 1000) {
        const double s = (double)(t - r.t0) / 1000.0;
        r.rW3 = (double)(w3 - r.w3) / s;
        r.rL1 = (double)(l1 - r.l1) / s;
        r.rFg = (double)(fg - r.fg) / s;
        r.rKk = (double)(uint32_t)(kk - r.kk) / s;
        r.rKs = (double)(uint32_t)(ks - r.ks) / s;
        const long w6 = ReadPtr(g_host.w6Waits);
        const long long w6t = ReadPtr(g_host.w6Ticks);
        static LARGE_INTEGER qf = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
        r.rW6 = (double)(w6 - r.w6) / s;
        r.w6Us = w6 > r.w6 ? (double)(w6t - r.w6t) * 1e6 / (double)qf.QuadPart / (double)(w6 - r.w6) : 0.0;
        r.rPps = (double)(uint32_t)(ReadPtr(g_host.ppSkipped) - r.pps) / s;
        const uint64_t fh = ReadPtr(g_host.fpcHits) - r.fh, fm = ReadPtr(g_host.fpcMisses) - r.fm;
        r.fpcPct = fh + fm ? 100.0 * (double)fh / (double)(fh + fm) : -1;
        r.rM1 = (double)(uint32_t)(ReadPtr(g_host.m1Refresh) - r.m1r) / s;
        r.rX1 = (double)(uint32_t)(ReadPtr(g_host.x1Skip) - r.x1s) / s;
        r.rE1 = (double)(ReadPtr(g_host.e1Skip) - r.e1s) / s;
        const long gfw = ReadPtr(g_host.gfWaits);
        r.rGf = (double)(gfw - r.gf) / s;
        r.gfUs = gfw > r.gf ? (double)(ReadPtr(g_host.gfTicks) - r.gft) * 1e6 / (double)qf.QuadPart / (double)(gfw - r.gf) : 0.0;
        r.rWg = (double)(ReadPtr(g_host.wgSkipped) - r.wgs) / s;
        r.rDs = (double)(ReadPtr(g_host.dsWaits) - r.ds) / s;
    } else if (r.t0) {
        return;
    }
    r.w6 = ReadPtr(g_host.w6Waits);
    r.w6t = ReadPtr(g_host.w6Ticks);
    r.pps = ReadPtr(g_host.ppSkipped);
    r.fh = ReadPtr(g_host.fpcHits);
    r.fm = ReadPtr(g_host.fpcMisses);
    r.m1r = ReadPtr(g_host.m1Refresh);
    r.x1s = ReadPtr(g_host.x1Skip);
    r.e1s = ReadPtr(g_host.e1Skip);
    r.gf = ReadPtr(g_host.gfWaits);
    r.gft = ReadPtr(g_host.gfTicks);
    r.wgs = ReadPtr(g_host.wgSkipped);
    r.ds = ReadPtr(g_host.dsWaits);
    r.t0 = t;
    r.w3 = w3;
    r.l1 = l1;
    r.fg = fg;
    r.kk = kk;
    r.ks = ks;
}

bool ForegroundIsGame() {
    HWND w = GetForegroundWindow();
    DWORD pid = 0;
    if (w) GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

void OwnPolling(ULONGLONG t) {
    // controller: only when the game's own XInputGetState calls are not reaching us
    // open menu: take over after 100 ms, not 500 - g_padHeld goes stale after 300 ms, before the 400 ms first repeat, so a held pad never repeated while the game was not polling
    if (g_xiOwn && t - (ULONGLONG)g_lastPadFeed > (g_open ? 100u : 500u) && t - g_lastOwnPad >= 16) {
        if (!g_loggedPadFallback) {
            g_loggedPadFallback = true;
            MLOG("controller: %s - polling XInput ourselves (the game will also see menu button presses)",
                 g_padHooked ? "the game has not polled its pad for 0.5 s" : "the game's XInputGetState is not hooked");
        }
        g_lastOwnPad = t;
        const bool scan = t - g_lastOwnPadScan >= 2000;  // empty slots are expensive on Windows: probe them every 2 s
        if (scan) g_lastOwnPadScan = t;
        for (DWORD i = 0; i < 4; ++i) {
            if (!g_ownConnected[i] && !scan) continue;
            XINPUT_STATE st{};
            g_ownConnected[i] = g_xiOwn(i, &st) == ERROR_SUCCESS;
            if (g_ownConnected[i]) PadFeedSafe(i, &st, true);
        }
    }
    // keyboard: only when the DirectInput hook has not seen a keyboard read for 0.5 s
    if (t - (ULONGLONG)g_lastKeyFeed > 500 && t - g_lastOwnKey >= 16) {
        if (!g_loggedKeyFallback) {
            g_loggedKeyFallback = true;
            MLOG("keyboard: %s - polling GetAsyncKeyState (the game will also see menu key presses)",
                 g_keyHooked ? "no DirectInput keyboard read for 0.5 s" : "DirectInput is not hooked");
        }
        g_lastOwnKey = t;
        uint8_t keys[256] = {};
        bool any = false;
        if (g_cfg.vk && (GetAsyncKeyState((int)g_cfg.vk) & 0x8000)) keys[g_cfg.dik] = 0x80, any = true;
        if (g_open)
            for (const NavKey& k : kNavKeys)
                if (k.dik != 0x9C && (GetAsyncKeyState((int)k.vk) & 0x8000)) keys[k.dik] = 0x80, any = true;
        if (any && !ForegroundIsGame()) memset(keys, 0, sizeof(keys));
        KeyFeedSafe(keys, true);
    }
}

bool g_menuSigOk = false;     // the two "menu open" getters verified (bytes) at Configure
bool g_menuShown = false, g_stopPaused = false;
ULONGLONG g_menuSince = 0, g_menuLastOpen = 0;
int g_menuLogged = -1, g_menuLogs = 0;

// the game's own getters, called on the Present thread inside SEH (tiny virtual-call wrappers that only read UI state)
bool CallGameBool(uint32_t rva) {
    __try {
        return reinterpret_cast<unsigned char (*)()>(g_host.base + Grva(rva))() != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_menuSigOk = false;
        return false;
    }
}

bool g_ctlSigOk = false;      // the control-off manager anchor verified at Configure (#137478)
menurepeat::Debounce g_ctlDeb;
uint32_t g_ctlLogged = 0xFFFFFFFFu;
int g_ctlLogs = 0;
volatile LONG g_ctlOff = 0;    // vpad state / tests: 1 = the game holds a control-off reason (debounced)

// #192: the game's input-block list. SetInputBlock 0x3AA368 -> 0x9EA884 adds {u32 screenId, u32 type} entries to
// [[4B5A7C8]+0x4E0]+0xF0..+0xF8 (type 0 removes an id); 0x438604 clears every gameplay key while that list is not empty, so the
// field takes the pad again the moment it empties. Live (#165444): it empties ~0.5 s BEFORE the menu signal 5A37D4 drops, and a
// held stick's D-pad pulse in that gap fired a soul core 32-75 ms later. Logged on change: count + the first 6 entries.
constexpr uint32_t kRvaSetInputBlock = 0x3AA368, kRvaInputBlockAdd = 0x9EA884, kRvaKeyGate = 0x438617;
const uint8_t kSetInputBlockHead[] = {0x8B, 0xC1, 0x44, 0x8B, 0xC2, 0x48, 0x8B, 0x0D};  // + rel32 to the input manager global
const uint8_t kSetInputBlockTail[] = {0x8B, 0xD0, 0x48, 0x81, 0xC1, 0xE0, 0x04, 0x00, 0x00, 0xE9};
const uint8_t kInputBlockAddBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x4C, 0x8D, 0x91, 0xF0, 0x00, 0x00, 0x00, 0x8B, 0xDA, 0x4C, 0x8B, 0xC9};
const uint8_t kKeyGateBytes[] = {0x48, 0x8B, 0x81, 0xF8, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xF9, 0x48, 0x39, 0x81, 0xF0, 0x00, 0x00, 0x00};
const uint8_t kKeyGateBytesDlc2[] = {0x48, 0x8B, 0x81, 0xF8, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0xC1, 0x48, 0x39, 0x81, 0xF0, 0x00, 0x00, 0x00};
bool g_blkProbeOk = false;
menurepeat::MenuBlockSeen g_blkSeen;  // #168467: the open menu has put an entry in the list (an empty list means closing only then)
bool g_blkStickType = false;  // #196 an entry of type 6 (map) is in the list: the left stick goes to the game
int g_blkStickLogs = 0;
long long g_blkCount = -1;  // entries in the list at the last poll; -1 = unreadable (the stick gate then falls back to the menu signal)
uint8_t** g_inputMgrGlobal = nullptr;
uint64_t g_blkLastSig = ~0ull;
int g_blkLogs = 0;

bool InitInputBlockProbe() {
    const bool keyGateOk = BytesAt(kRvaKeyGate, kKeyGateBytes, sizeof(kKeyGateBytes)) ||
                           BytesAt(kRvaKeyGate, kKeyGateBytesDlc2, sizeof(kKeyGateBytesDlc2));
    if (!BytesAt(kRvaSetInputBlock, kSetInputBlockHead, sizeof(kSetInputBlockHead)) ||
        !BytesAtOff(kRvaSetInputBlock, 12, kSetInputBlockTail, sizeof(kSetInputBlockTail)) ||
        !BytesAt(kRvaInputBlockAdd, kInputBlockAddBytes, sizeof(kInputBlockAddBytes)) || !keyGateOk)
        return false;
    const uint32_t r = Grva(kRvaSetInputBlock);
    if (!r) return false;
    __try {
        uint8_t* at = g_host.base + r;
        const int32_t rel = *reinterpret_cast<int32_t*>(at + 8);
        g_inputMgrGlobal = reinterpret_cast<uint8_t**>(at + 12 + rel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return g_inputMgrGlobal != nullptr;
}

void ReadInputBlocks() {
    g_blkCount = -1;
    if (!g_blkProbeOk) { g_blkStickType = false; return; }
    uint32_t e[12] = {};
    long long n = -1;
    bool stickType = false;
    __try {
        uint8_t* mgr = *g_inputMgrGlobal;
        if (mgr) {
            const uint8_t* b = *reinterpret_cast<uint8_t**>(mgr + 0x5D0);
            const uint8_t* en = *reinterpret_cast<uint8_t**>(mgr + 0x5D8);
            n = (b && en >= b) ? (en - b) / 8 : 0;
            for (long long i = 0; i < n && i < 6; ++i) memcpy(&e[i * 2], b + i * 8, 8);
            for (long long i = 0; i < n && i < 256 && !stickType; ++i) {  // #196 every entry, not only the 6 logged
                uint32_t pair[2];
                memcpy(pair, b + i * 8, 8);
                stickType = menurepeat::InputBlocksHaveType(pair, 1, menurepeat::kInputBlockStickType);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_blkProbeOk = false;
        g_blkStickType = false;
        MLOG("game input-block list unreadable (fault: off, stick D-pad gate falls back to the menu signal)");
        return;
    }
    g_blkCount = n;
    if (stickType != g_blkStickType) {
        g_blkStickType = stickType;
        if (g_blkStickLogs < 200) {
            if (stickType) {
                MLOG("left stick passed through (input block type %u)", menurepeat::kInputBlockStickType);
                MLOG("left stick D-pad pulses off (input block type %u)", menurepeat::kInputBlockStickType);
            }
            else MLOG("left stick pass-through ended (no input block type %u)", menurepeat::kInputBlockStickType);
        }
        ++g_blkStickLogs;
    }
    if (g_blkLogs >= 600) return;
    uint64_t sig = static_cast<uint64_t>(n) * 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < 12; ++i) sig = (sig ^ e[i]) * 0x100000001B3ull;
    if (sig == g_blkLastSig) return;
    g_blkLastSig = sig;
    ++g_blkLogs;
    char list[160] = {};
    size_t w = 0;
    for (long long i = 0; i < n && i < 6 && w < sizeof(list) - 24; ++i)
        w += static_cast<size_t>(snprintf(list + w, sizeof(list) - w, " %X/%u", e[i * 2], e[i * 2 + 1]));
    MLOG("game input blocks n=%lld%s%s%s", n, list, n > 6 ? " ..." : "", g_blkLogs == 600 ? " (no further block lines)" : "");
}

// manager+0x34 (aggregate) and the active primary reasons (for the log); false = unreadable (signal treated as off)
bool ReadControlOff(uint32_t& agg, uint8_t& r30, char* list, size_t n) {
    uint64_t m = 0, prim = 0, cnt = 0;
    agg = 0; r30 = 0;
    if (list && n) list[0] = 0;
    if (!Rd(g_host.base + Grva(kRvaCtlMgrPtr), m) || m < 0x10000) return false;
    const uint8_t* M = reinterpret_cast<const uint8_t*>((uintptr_t)m);
    if (!Rd(M + kOffCtlAggregate, agg) || !Rd(M + kOffCtlReason, r30)) return false;
    if (list && n && agg && Rd(M + kOffCtlPrimary, prim) && Rd(M + kOffCtlCount, cnt) && prim >= 0x10000 && cnt && cnt <= 256) {
        const uint8_t* P = reinterpret_cast<const uint8_t*>((uintptr_t)prim);
        for (uint64_t i = 0; i < cnt; ++i) {
            uint8_t k = 0, a = 0;
            if (!Rd(P + 2 * i, k) || !Rd(P + 2 * i + 1, a)) break;
            if (a) { char one[6]; snprintf(one, sizeof(one), " %02X", k); strncat_s(list, n, one, _TRUNCATE); }
        }
    }
    return true;
}

void PauseDetect(ULONGLONG t) {
    if (!g_host.knownBuild || !g_host.base) return;
    uint64_t gp = 0;
    uint8_t flags = 0;
    bool haveFlags = false;
    if (Rd(g_host.base + Grva(kRvaFrameMgrPtr), gp) && gp >= 0x10000) {
        const uint8_t* G = reinterpret_cast<const uint8_t*>((uintptr_t)gp);
        uint8_t b[6] = {};
        uint32_t fc = 0;
        haveFlags = true;
        for (int i = 0; i < 6; ++i)
            if (!Rd(G + kOffStopFlags + i, b[i])) haveFlags = false;
        if (haveFlags && !Rd(G + kOffFrameCounter, fc)) haveFlags = false;
        if (haveFlags) {
            for (int i = 0; i < 6; ++i)
                if (b[i]) flags |= (uint8_t)(1u << i);
            if (flags != g_stopFlags) {  // diagnostic: tells from the first log which byte the pause menu sets
                if (g_stopLogs < 200) {
                    char list[48] = "";
                    for (int i = 0; i < 6; ++i)
                        if (flags & (1u << i)) {
                            char one[8];
                            snprintf(one, sizeof(one), " %X", (unsigned)(kOffStopFlags + i));
                            strncat_s(list, one, _TRUNCATE);
                        }
                    MLOG("engine stop flags (G+588..58D) now:%s%s", flags ? list : " none", ++g_stopLogs == 200 ? " (no further stop-flag lines)" : "");
                }
                g_stopFlags = flags;
            }
            if (fc != g_lastFrame) {
                g_lastFrame = fc;
                g_frameAdvAt = t;
            }
        }
    }
    // stop-flag path (58B / 58C stop game time; kept as the fallback signal)
    constexpr uint8_t kHard = 0x23;  // 588, 589, 58D: shutdown / system stops - never show the hint for those
    const bool cand = haveFlags && (flags & g_cfg.pauseMask) && !(flags & kHard & ~g_cfg.pauseMask) && t - g_frameAdvAt < 300;
    if (!cand) {
        g_pauseCandSince = 0;
        g_stopPaused = false;
    } else {
        if (!g_pauseCandSince) g_pauseCandSince = t;
        if (!g_stopPaused && t - g_pauseCandSince >= 250) g_stopPaused = true;
    }
    // the game's own "a menu is open" signal (the one its frame generation uses to pause itself)
    bool menuNow = false;
    if (g_menuSigOk) {
        const bool a = CallGameBool(kRvaMenuA), bb = g_menuSigOk && CallGameBool(kRvaMenuB);
        menuNow = a || bb;
        const int code = (a ? 1 : 0) | (bb ? 2 : 0);
        if (code != g_menuLogged) {
            if (g_menuLogs < 200)
                MLOG("game menu signal now %s (5A37D4=%d D63C0=%d)%s", code ? "OPEN" : "closed", a ? 1 : 0, bb ? 1 : 0,
                     ++g_menuLogs == 200 ? " (no further lines)" : "");
            g_menuLogged = code;
        }
    }
    ReadInputBlocks();  // #192 the field's own pad gate (stick D-pad pulses)
    if (menuNow) {
        if (!g_menuSince) g_menuSince = t;
        g_menuLastOpen = t;
    } else {
        g_menuSince = 0;
    }
    g_menuShown = (g_menuSince && t - g_menuSince >= 120) || (g_menuShown && t - g_menuLastOpen < 150);
    g_pauseReason = g_menuShown ? 1 : g_stopPaused ? 2 : (haveFlags && (flags & 0x04)) ? 3 : 0;
    // #137478: menus that keep game time running (shrine, blacksmith) raise neither signal above, but they take control from the
    // player. #183: only the control-off bit the game's own getter reads (bit 0) counts; gameplay keeps other reasons on (menurepeat.h).
    bool ctlNow = false;
    uint32_t ctlAgg = 0;
    if (g_ctlSigOk) {
        uint8_t r30 = 0;
        char list[96];
        const bool ok = ReadControlOff(ctlAgg, r30, list, sizeof(list));
        ctlNow = menurepeat::ControlOff(ok, ctlAgg);
        if (ok) {
            if (ctlAgg != g_ctlLogged) {
                if (g_ctlLogs < 200)
                    MLOG("game control-off now %s (mask %X, reason30 %02X, active:%s) - menu gate %s%s", ctlAgg ? "ON" : "off", ctlAgg, r30,
                         list[0] ? list : " none", ctlNow ? "on (player control bit 0 set)" : ctlAgg ? "off (bit 0 clear: the player keeps control, #183)" : "off",
                         ++g_ctlLogs == 200 ? " (no further lines)" : "");
                g_ctlLogged = ctlAgg;
            }
        }
    }
    const bool ctlShown = g_ctlDeb.Update(ctlNow, t);
    g_ctlOff = ctlShown ? 1 : 0;
    g_gameMenuOpen = (g_menuShown || g_stopPaused || ctlShown) ? 1 : 0;
    g_gameMenuLive = menurepeat::StickPulseLive(menuNow, g_blkCount, g_blkSeen.Update(menuNow, g_blkCount), g_stopPaused, ctlNow, g_blkStickType) ? 1 : 0;  // #192 stick D-pad pulses stop the moment the field takes the pad
    g_ovMenuGate = (g_menuShown || ctlShown) ? 1 : 0;  // #156832: a stop flag alone is not a menu (Practice freeze F9 raises 58B too)  // #137071 hold-repeat gate (pad thread)
    g_gameMenuStick = menurepeat::StickHeldBack(g_menuShown, g_stopPaused, g_blkStickType) ? 1 : 0;  // #140978 / #196 left stick centred for the game (pad thread)
    {   // #183: the report snapshot shows which game signal holds the gate (the change lines above are capped at 200 per session)
        static int lastGate = -1;
        static uint32_t lastAgg = 0xFFFFFFFFu;
        const int gate = (g_menuShown ? 1 : 0) | (g_stopPaused ? 2 : 0) | (ctlShown ? 4 : 0) | (g_gameMenuStick ? 8 : 0);
        if (gate != lastGate || ctlAgg != lastAgg) {
            lastGate = gate; lastAgg = ctlAgg;
            crashreport::SetStateF("game menu gate", "%s (menu signal %d, time stop %d, control-off %d mask %X, stick held %d)",
                                   g_gameMenuOpen ? "ON" : "off", g_menuShown ? 1 : 0, g_stopPaused ? 1 : 0, ctlShown ? 1 : 0, ctlAgg,
                                   g_gameMenuStick ? 1 : 0);
        }
    }
    const bool useMenu = g_cfg.pauseSrc != 1 && g_menuSigOk, useStop = g_cfg.pauseSrc != 0 || !g_menuSigOk;
    g_paused = (useMenu && g_menuShown) || (useStop && g_stopPaused);
}

// Direct settings sliders have no modal edit session. While a value is being
// adjusted/accepted, consume Y without closing. Hosted modal editors advertise
// Editing; outstanding provider actions also retain input ownership.
bool TryPadHome(uint32_t pressed) {
    if (!g_open || !(pressed & N_HOME)) return false;
    CloseRematchHostPage();
    g_pages.Reset(); g_sel = TopLevelSel();
    for (auto& repeat : g_rep) repeat = 0;
    return true;
}

bool TryPadClose(uint32_t pressed, ULONGLONG now) {
    if(!g_open || !(pressed & N_CLOSE))return false;
    uint32_t editing=pressed & (N_LEFT|N_RIGHT|N_OK);
    for(int i=0;i<4;++i)
        if(now-(ULONGLONG)g_padHeldAt[i]<300)editing |= PadNav((uint32_t)g_padHeld[i]) & (N_LEFT|N_RIGHT|N_OK);
    if(now-(ULONGLONG)g_keyHeldAt<300)editing |= KeyNav((uint32_t)g_keyHeld) & (N_LEFT|N_RIGHT|N_OK);
    if(editing || (g_rematchPage && (g_rematchAwait || (g_rematchView.flags & rmb::Editing))))return true;
    Close("Y / Triangle");return true;
}

void RowLabel(int id, char* out, int cap) {
    if (!out || cap < 1) return;
    if (id >= 0 && id < kCount) snprintf(out, (size_t)cap, "%s", kItems[id].plain);
    else if (id == kBackRow) snprintf(out, (size_t)cap, "Back");
    else if (id == kModMenuRow) snprintf(out, (size_t)cap, "Mod menu");
    else if (id == kCloseTopRow) snprintf(out, (size_t)cap, "Close");
    else if (id == kReportRow) snprintf(out, (size_t)cap, "Report");
    else if (id == kRematchRow) snprintf(out, (size_t)cap, "Boss Matches");
    else if (id == kPracticeRow) snprintf(out, (size_t)cap, "Training");
    else if (id == kPlayerRow) snprintf(out, (size_t)cap, "Player");
    else if (id == kResetPageRow) snprintf(out, (size_t)cap, "Reset to defaults");
    else if (id == kPlayerLogRow) snprintf(out, (size_t)cap, "Player log");
    else if (id == kBossKiDrainRow) snprintf(out, (size_t)cap, "Boss Ki drain");
    else if (id == kHoldKiBreakRow) snprintf(out, (size_t)cap, "Hold Ki break");
    else if (id == kLockOnCamRow) snprintf(out, (size_t)cap, "Lock-on camera");
    else if (id == kCamYawRow) snprintf(out, (size_t)cap, "Rotate camera");
    else if (id == kCamPitchRow) snprintf(out, (size_t)cap, "Tilt camera");
    else if (id == kCamMarginRow) snprintf(out, (size_t)cap, "Camera floor gap");
    else if (id >= kLookRowFirst && id < kLookRowFirst + kLookRowN) {
        static const char* const kLookLabels[kLookRowN] = {"Color filter", "Filter saturation", "Filter contrast", "Filter brightness", "Filter warmth", "Sharpening"};
        snprintf(out, (size_t)cap, "%s", kLookLabels[id - kLookRowFirst]);
    }
    else if (id == kShareDataRow) snprintf(out, (size_t)cap, "Share data");
    else if (id == kPatchNotesRow) snprintf(out, (size_t)cap, "Patch notes");
    else if (id == kAiTabRow) snprintf(out, (size_t)cap, "AI Behaviour");
    else if (id >= kAiRowFirst && id < kAiRowFirst + kAiRowN) snprintf(out, (size_t)cap, "%s", kAiRows[id - kAiRowFirst].label);
    else if (id >= kPatchRelFirst && id < kPatchRelFirst + patchnotes::kReleaseN) snprintf(out, (size_t)cap, "%s", patchnotes::kReleases[id - kPatchRelFirst].tag);
    else if (id >= kPatchLineFirst && id < kPatchLineFirst + kPatchLineMax) snprintf(out, (size_t)cap, "line %d", id - kPatchLineFirst + 1);
    else if (id >= kPageRow && id < kPageRow + pCount) snprintf(out, (size_t)cap, "%s", PageName(id - kPageRow));
    else snprintf(out, (size_t)cap, "row");
}

void ChangeLogged(int id, int dir) {
    char oldv[48], newv[48], lab[64];
    uint32_t vc = 0;
    Value(id, oldv, sizeof oldv, vc);
    Change(id, dir);
    Value(id, newv, sizeof newv, vc);
    if (strcmp(oldv, newv) == 0) return;
    RowLabel(id, lab, (int)sizeof lab);
    inputlog::NoteMenu("value", PageName(g_pages.page), lab, oldv, newv);
}

void NoteSelection() {
    static int prev = -99999;
    static int host = 0;
    const int nowHost = g_rematchPage ? (g_hostTab == kPlayerRow ? 3 : g_hostTab == kPracticeRow ? 2 : 1) : 0;
    if (nowHost != host) {
        host = nowHost;
        if (nowHost) inputlog::NoteMenu("page", nowHost == 3 ? "Player" : nowHost == 2 ? "Training" : "Boss Matches", "", "", "");
    }
    if (!g_open) { prev = -99999; return; }
    if (g_sel == prev) return;
    prev = g_sel;
    char lab[64];
    RowLabel(g_sel, lab, (int)sizeof lab);
    inputlog::NoteMenu("row", PageName(g_pages.page), lab, "", "");
}

// Up/Down/Left/Right: the edge, then (held pad / key) the first repeat after 400 ms and every 90 ms. Shared by the mod menu and the
// hosted Boss Match pages. Returns the directions to act on now.
static const uint32_t kNavDirs[4] = {N_UP, N_DOWN, N_LEFT, N_RIGHT};
uint32_t NavRepeat(uint32_t pressed, ULONGLONG t) {
    uint32_t held = 0;
    for (int i = 0; i < 4; ++i)
        if (t - (ULONGLONG)g_padHeldAt[i] < 300) held |= PadNav((uint32_t)g_padHeld[i]);
    if (t - (ULONGLONG)g_keyHeldAt < 300) held |= KeyNav((uint32_t)g_keyHeld);
    // Scrolling owns the vertical axis for the whole hold, not just its repeat frames.
    // Staggered diagonal holds otherwise interleave Left/Right edits between Up/Down
    // repeats (e.g. marking every boss passed). Clear those repeat timers below too,
    // so releasing vertical does not turn the remaining horizontal hold into an edit.
    if ((pressed | held) & (N_UP | N_DOWN)) {
        pressed &= ~(N_LEFT | N_RIGHT);
        held &= ~(N_LEFT | N_RIGHT);
    }
    uint32_t acts = 0;
    for (int d = 0; d < 4; ++d) {
        if (pressed & kNavDirs[d]) {
            acts |= kNavDirs[d];
            g_rep[d] = t + 400;  // first repeat after 400 ms, then every 90 ms
        } else if ((held & kNavDirs[d]) && g_rep[d] && t >= g_rep[d]) {
            acts |= kNavDirs[d];
            g_rep[d] = t + 90;
        } else if (!(held & kNavDirs[d])) {
            g_rep[d] = 0;
        }
    }
    return acts;
}

static void CaptureRematchAction();
static void CloseRematchAction();

void OnPresentImpl() {
    if (!g_btnStyleChecked) RefreshButtonStyle();  // UO #10: first frame, pad glyphs for the overlays too
    hudhide::Sync();
    hudhide::SyncIds();
    static bool hudLogged = false;
    if (!hudLogged) {
        hudLogged = true;
        if (g_log) g_log("HUD patterns: master=%p call=%p target=%p weaponsId=%u weaponIconId=%u soulCoresId=%u",
            hudhide::g_master, hudhide::g_call, hudhide::g_target,
            (unsigned)hudhide::g_weaponsId, (unsigned)hudhide::g_weaponIconId, (unsigned)hudhide::g_soulCoresId);
    }
    savefiles::Poll();
    if(savefiles::TakeMenuCloseRequest()&&g_open)Close("live title reset");
    if((g_pages.page==pSaveFiles||g_pages.page==pSaveActions)&&!savefiles::Pending()&&!savefiles::Allowed()){g_pages.Reset();g_sel=kPageRow+pSettings;g_saveConfirm=0;}
    const ULONGLONG t = Now();
    g_rematchRendererTick.store(t); // resolver may attach only after an actual usable Present
    const bool rematchReady = RefreshRematchHost(t);
    if((g_rematchView.flags & rmb::CoverActive) &&
       !(g_rematchView.coverToken==g_coverTombstone.load() && g_rematchView.session==g_coverTombstoneSession.load())) {
        const bool captureHooks=(g_padHooked || !ControllerFeaturesOn()) && g_keyHooked && !g_disabled;
        if(g_coverToken.load()!=g_rematchView.coverToken) {
            g_coverPresented=0;g_coverCancel=false;g_coverToken=g_rematchView.coverToken;g_coverArmedAt=t;g_toggleReq=0;g_pressed=0;for(auto& repeat:g_rep)repeat=0;
        }
        g_coverSession=g_rematchView.session;g_coverWorker=g_rematchView.workerTickMs;
        g_coverDeadline=g_rematchView.coverDeadline;g_coverEnabled=captureHooks;
        if(!captureHooks || !rematchReady || !CoverCaptures(t)) {
            CloseCover("cancelled/stale/unavailable");
        } else {
            // Keep native simulation running; do not call PauseDetect/frame-advance.
            g_lastPresent=(LONG64)t;OwnPolling(t);return;
        }
    } else if(g_coverToken.load()) {
        MLOG("transition finished: %s",g_rematchView.coverReason);
        CloseCover(g_rematchView.coverReason);
    }

    g_lastPresent = (LONG64)t;
    OwnPolling(t);
    SampleRates(t);
    PauseDetect(t);  // also feeds the frame-generation status row (why FG is paused)
    ProcessRemote();  // vpad pipe: 'menu get / set' (1.7.37)
    // The add-on opened its own menu (arena Return gate page): the host draws and drives it, so open the host menu on the Rematch page.
    // Without this the add-on's menu state was 'open' but nothing was drawn and no input reached it (user: Return / Fight again did nothing).
    if (rematchReady && !g_disabled && !g_open && !g_rematchPage && !g_rematchClosePending && !g_rematchAwait && !g_coverToken.load() &&
        (g_rematchView.flags & rmb::Open) && t >= g_rematchNoAutoOpenUntil) {
        Open("Boss Rematch request");
        g_rematchPage = true; g_rematchOpened = true; g_rematchFromAddon = true;
        for (auto& repeat : g_rep) repeat = 0;
    }
    if (InterlockedExchange(&g_extCloseReq, 0) && g_open) Close("add-on request: a native box is open, the player answers it");  // #13796 safety net
    if (InterlockedExchange(&g_toggleReq, 0) && t - (ULONGLONG)g_toggleAt < 1000) {
        const LONG src = g_toggleSrc;
        if (g_open) Close(SrcName(src));
        else { Open(SrcName(src)); OpenModePage(rematchReady); }
    }
    if (!g_open) {
        NoteSelection();
        InterlockedExchange(&g_pressed, 0);
        InterlockedExchange(&g_padPressed, 0);
        g_rep[0] = g_rep[1] = g_rep[2] = g_rep[3] = 0;
        return;
    }
    const uint32_t pressed = (uint32_t)InterlockedExchange(&g_pressed, 0);
    const uint32_t padPressed = (uint32_t)InterlockedExchange(&g_padPressed, 0) & pressed;
    g_okFromPad = (padPressed & N_OK) != 0;
    if (rbox::g_on) {  // #64882 Report box: owns every edge while open (nothing typed goes to the input ring)
        uint32_t heldNow = 0;
        for (int i = 0; i < 4; ++i)
            if (t - (ULONGLONG)g_padHeldAt[i] < 300) heldNow |= PadNav((uint32_t)g_padHeld[i]);
        if (!g_rbKeyMsg && t - (ULONGLONG)g_keyHeldAt < 300) heldNow |= KeyNav((uint32_t)g_keyHeld);
        rbox::Handle(pressed, padPressed, heldNow, t);
        g_rbOn = rbox::g_on;
        return;
    }
    if (pressed) {  // menu navigation edges for the report input ring (design notes/auto-report.md "Input ring")
        static const struct { uint32_t bit; const char* name; } kNames[] = {{N_UP, "up"}, {N_DOWN, "down"}, {N_LEFT, "left"}, {N_RIGHT, "right"},
            {N_OK, "ok"}, {N_BACK, "back"}, {N_PAGEUP, "pgup"}, {N_PAGEDOWN, "pgdn"}, {N_CLOSE, "close"}, {N_HOME, "home"},
            {N_TAB_PREV, "tab_prev"}, {N_TAB_NEXT, "tab_next"}, {N_X, "x"}};
        for (const auto& k : kNames)
            if (pressed & k.bit) reportsend::NoteInput((padPressed & k.bit) ? "pad" : "key", k.name);
    }
    if (TryPadHome(pressed)) return;
    if (TryPadClose(pressed,t)) return;
    if (g_rematchPage) {
        if (!rematchReady) {
            Close("rematch worker stale/unavailable");
            return; // fail closed; ordinary neutral-release latches still apply
        }
        // #13796: a mode page opened by the shortcut (OpenModePage, g_rematchOpened false) that B closed at its base also leaves at once
        // (B = back one page = the host's first page), instead of waiting for a second B on a page that no longer draws anything.
        if ((g_rematchOpened || g_rematchLastAction == rmb::Back) && !(g_rematchView.flags & rmb::Open) && !g_rematchAwait) {
            // user #13796: a page the add-on opened by itself (the physical Return object) is the whole menu: B closes it, it never
            // falls back to the mod menu's first page (that second screen is where the player got stuck).
            const bool toHost = (g_rematchView.flags & rmb::HostMenu) != 0;  // #38077: hosted 'Mod menu' row
            const bool back = g_rematchLastAction == rmb::Back || toHost, fromAddon = g_rematchFromAddon && !toHost;
            CloseRematchHostPage();
            if (toHost) { g_pages.Reset(); g_sel = TopLevelSel(); }
            else if (!back) CloseRematchAction();
            else if (fromAddon) Close("B on the Return object page");
            return;
        }
        if (g_rematchAwait || !(g_rematchView.flags & rmb::Open)) {
            if (pressed & N_BACK) { const bool fromAddon = g_rematchFromAddon; CloseRematchHostPage(); if (fromAddon) Close("B on the Return object page"); }
            return;
        }
        // One normalized edge per frame; Back wins, then paging/navigation.
        // The addon worker rechecks the displayed generation before dispatch.
        // #44232: bumpers switch tabs, except inside a value editor and on the Return object's own page (that page is the whole menu).
        const uint32_t acts = NavRepeat(pressed, t);  // held pad/key repeats here too (400 ms, then 90 ms)
        const uint32_t tab = pressed & (N_TAB_PREV | N_TAB_NEXT);
        if (pressed & N_BACK) PostRematchAction(rmb::Back);
        else if (tab) { if (tab != (N_TAB_PREV | N_TAB_NEXT) && !g_rematchFromAddon && !(g_rematchView.flags & rmb::Editing)) SwitchTab(tab == N_TAB_NEXT ? 1 : -1); }
        else if (pressed & N_PAGEUP) PostRematchNav(rmb::PageUp);
        else if (pressed & N_PAGEDOWN) PostRematchNav(rmb::PageDown);
        else if (acts & N_UP) PostRematchNav(rmb::Up);
        else if (acts & N_DOWN) PostRematchNav(rmb::Down);
        else if (acts & N_LEFT) PostRematchNav(rmb::Left);
        else if (acts & N_RIGHT) PostRematchNav(rmb::Right);
        else if (pressed & N_OK) { CaptureRematchAction(); PostRematchNav(rmb::Accept); }
        else RetryRematchNav();
        return;
    }
    // Back owns a mixed input frame: cancelling a confirmation/page must never
    // activate the row being left, even if A arrives in the same Present.
    if (pressed & N_BACK) {
        Back();
        return;
    }
    if (const uint32_t tab = pressed & (N_TAB_PREV | N_TAB_NEXT)) {  // #44232: one bumper = one tab; both at once = nothing
        if (tab != (N_TAB_PREV | N_TAB_NEXT)) SwitchTab(tab == N_TAB_NEXT ? 1 : -1);
        return;
    }
    if (pressed & (N_PAGEUP | N_PAGEDOWN)) {
        if ((pressed & (N_PAGEUP | N_PAGEDOWN)) == N_PAGEUP) MovePage(-1);
        else if ((pressed & (N_PAGEUP | N_PAGEDOWN)) == N_PAGEDOWN) MovePage(1);
        return;
    }
    const uint32_t acts = NavRepeat(pressed, t);
    for (int d = 0; d < 4; ++d) {
        if (!(acts & kNavDirs[d])) continue;
        if (d == 0) Move(-1);
        else if (d == 1) Move(+1);
        else ChangeLogged(g_sel, d == 2 ? -1 : +1);
    }
    if (pressed & N_OK) ChangeLogged(g_sel, 0);
    NoteSelection();
}

// human #121835: 'MENU: closed (rematch action)' named no page and no row, so a real Boss Match
// could not be told from the Training row the player pressed. Captured on Accept, while the
// hosted snapshot still shows the page title and the selected row.
// After OnPresentImpl on purpose: nav_repeat_axis_offline and menu_pad_input_offline compile
// the slice from NavRepeat up to 'void OnPresentImpl()', and this block needs strlen, HMODULE,
// g_rematchView and std::min.
static char g_actPage[96];
static char g_actRow[112];

static void CopyMenuLabel(char* dst, size_t n, const char* s) {
    if (!dst || n < 2) return;
    size_t i = 0;
    if (!s) s = "";
    while (*s == ' ' || *s == '>') ++s;
    for (; *s && i + 1 < n; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c < 32 || c == '"' || c == '%') c = ' ';
        dst[i++] = (char)c;
    }
    dst[i] = 0;
    for (char* p = dst; *p; ++p) {
        if (*p == '\t' || (p[0] == ' ' && p[1] == ' ' && p[2] == ' ')) { *p = 0; break; }
    }
    size_t k = strlen(dst);
    while (k && dst[k - 1] == ' ') dst[--k] = 0;
}

static void TellTrainingMenuAction() {
    using Fn = void (*)(const char*, const char*);
    HMODULE m = GetModuleHandleW(L"Nioh3Training.asi");
    Fn fn = m ? (Fn)GetProcAddress(m, "Nioh3Training_SetMenuAction") : nullptr;
    if (fn) fn(g_actPage, g_actRow[0] ? g_actRow : "(no row)");
}

static void CaptureRematchAction() {
    g_actPage[0] = 0;
    g_actRow[0] = 0;
    if (g_rematchView.rowCount && !g_rematchView.rows[0].selected) {
        const char* t = g_rematchView.rows[0].text;
        const char* ver = strstr(t, " (");
        if (ver && ver > t) {
            char tmp[112];
            snprintf(tmp, sizeof tmp, "%.*s", (int)std::min((size_t)(ver - t), sizeof tmp - 1), t);
            CopyMenuLabel(g_actPage, sizeof g_actPage, tmp);
        } else {
            CopyMenuLabel(g_actPage, sizeof g_actPage, t);
        }
    }
    if (!g_actPage[0]) {
        const char* tab = TabName(g_hostTab);
        CopyMenuLabel(g_actPage, sizeof g_actPage, tab && tab[0] ? tab : "Boss Matches");
    }
    for (uint32_t i = 0; i < g_rematchView.rowCount; ++i) {
        if (!g_rematchView.rows[i].selected) continue;
        CopyMenuLabel(g_actRow, sizeof g_actRow, g_rematchView.rows[i].text);
        break;
    }
    if (!g_actRow[0]) snprintf(g_actRow, sizeof g_actRow, "(no row)");
    TellTrainingMenuAction();
}

static void CloseRematchAction() {
    if (!g_actPage[0]) CaptureRematchAction();
    char how[240];
    snprintf(how, sizeof how, "rematch action page \"%s\" row \"%s\"", g_actPage, g_actRow[0] ? g_actRow : "(no row)");
    g_actPage[0] = 0;
    g_actRow[0] = 0;
    Close(how);
}

// ---- drawing --------------------------------------------------------------------------------------------------------------
struct Row {
    char label[128];
    char tech[24];
    char value[48];
    uint32_t lc, vc;
    bool sel, rule;
};

std::string GestureText() {
    std::string s;
    if (g_cfg.vk) s = g_cfg.keyName;
    if (g_cfg.escDik) {
        if (!s.empty()) s += " / ";
        s += "Esc x3";
    }
    if (g_cfg.holdMask) {
        if (!s.empty()) s += " / ";
        char b[96];
        if (g_cfg.gesture == 1) snprintf(b, sizeof(b), "%s x3", g_cfg.holdName);
        else if (g_cfg.holdMs > 0) snprintf(b, sizeof(b), "Hold %s %gs", g_cfg.holdName, g_cfg.holdMs / 1000.0);
        else snprintf(b, sizeof(b), "%s", g_cfg.holdName);
        s += b;
    }
    return s;
}

float AutoScale(unsigned H) {
    if (g_cfg.scale > 0) return g_cfg.scale;
    return std::max(1.0f, std::round((float)H / 540.0f * 2.0f) / 2.0f);  // 800p 1.5, 1080p 2, 1440p 2.5, 4K 4
}

bool g_updateMouseDown = false, g_updateMouseEdge = false;
bool TryUpdateHintClick(bool edge, bool focused, float px, float py, float x, float y, float w, float h) {
    if (!edge || !focused || px < x || py < y || px >= x+w || py >= y+h) return false;
    LaunchUpdatePage();
    return true;
}
// Hit test in render pixels, mapped from the foreground game window's client area.
void PollUpdateHint(unsigned W, unsigned H, float x, float y, float w, float h) {
    HWND window = GetForegroundWindow(); DWORD pid = 0;
    if (!window || !GetWindowThreadProcessId(window, &pid) || pid != GetCurrentProcessId()) return;
    POINT p{}; RECT client{};
    if (!GetCursorPos(&p) || !ScreenToClient(window, &p) || !GetClientRect(window, &client) ||
        client.right <= 0 || client.bottom <= 0) return;
    TryUpdateHintClick(g_updateMouseEdge, true, p.x * (float)W / client.right,
        p.y * (float)H / client.bottom, x, y, w, h);
}
// Top-right reminder with a single clickable, controller-friendly menu instruction.
float DrawCornerNote(unsigned W, unsigned H, const char* text, uint32_t color) {
    char update[2048]{};
    const bool hasUpdate = updatecheck::CopyNotice(update, sizeof(update));
    const size_t chars = hasUpdate ? std::max(strlen(text), strlen(update)) : strlen(text);
    const float normalScale = std::max(1.0f, std::round(AutoScale(H) * 0.75f * 2.0f) / 2.0f);
    const float sc = std::min(normalScale, std::max(0.25f, ((float)W - 2 * osd::kCornerPx) / ((float)chars * osd::kGlyphW + 8.f)));
    const float pad = 4 * sc, lineH = (osd::kGlyphH + 2) * sc, margin = osd::kCornerPx;
    const float w = (float)chars * osd::kGlyphW * sc + 2 * pad, h = (hasUpdate ? 2 : 1) * lineH + 2 * pad - 4 * sc;
    float y = margin;
    const osd::OverlaySettings& o = osd::Overlay();
    if (o.pos == 1 && o.fpsCounter) {
        const float csc = osd::CounterScale(H);
        y += (float)osd::OffsetY() * (float)H / 1080.0f + (osd::kGlyphH + 2) * csc + 8 * csc - 4 * csc + 4 * csc;
    }
    const float x = (float)W - margin - w;
    menu_style::Panel(x, y, w, h, sc, menu_style::kPanelBgSide, 1.0f, false);  // rounded, no gold edge (#38505)
    osd::DrawText(x + pad, y + pad, text, color, sc);
    if (hasUpdate) {
        osd::DrawText(x + pad, y + pad + lineH, update, cGold, sc);
        if (strncmp(update, "Game folder:", 12) != 0)
            PollUpdateHint(W, H, x, y + pad + lineH, w, lineH);
    }
    return sc;
}

// bridge 12773 (user #12772, #13257): the Rematch / Practice / Training page is a compact semi-transparent side panel docked right
// (58 columns, was 44; at most ~66% of the screen height), so the boss and the arena stay visible while toggling moves / summoning.
// The worker sends plain text rows; this only re-lays them out for display (no menu logic here): a title bar (page + status), rows
// with a selection bar, values right-aligned in one column (ON / OFF / RPT pills, slider bars for the known timed values, '>' for
// submenus), wrapped notes, then the selected row's explanation, the toast and a button-prompt line. Long pages scroll (scroll bar).
namespace hostui {
struct Item {
    char label[112], value[112], note[224];
    uint32_t c;
    bool sel, sub, adj, section;
    int indent;
    float slider;  // 0..1, < 0 = none
};
void Trim(char* s) {
    size_t n = strlen(s);
    while (n && s[n - 1] == ' ') s[--n] = 0;
    size_t k = 0;
    while (s[k] == ' ') ++k;
    if (k) memmove(s, s + k, n - k + 1);
}
void Squeeze(char* s) {  // runs of spaces -> two spaces (table columns stay apart, no wide gaps)
    char* o = s;
    int run = 0;
    for (const char* p = s; *p; ++p) {
        run = *p == ' ' ? run + 1 : 0;
        if (run <= 2) *o++ = *p;
    }
    *o = 0;
}
bool Cut(char* s, const char* what) {  // removes one occurrence of `what` that ends the text or is followed by a space
    for (char* p = strstr(s, what); p; p = strstr(p + 1, what)) {
        const size_t n = strlen(what);
        if (!p[n] || p[n] == ' ') { memmove(p, p + n, strlen(p + n) + 1); return true; }
    }
    return false;
}
void Parse(const char* text, uint32_t color, bool sel, Item& o) {
    memset(&o, 0, sizeof o);
    o.c = color; o.sel = sel; o.slider = -1;
    if (!strncmp(text, "-- ", 3)) {  // user #13279: section header row (not selectable)
        snprintf(o.label, sizeof o.label, "%s", text + 3);
        const size_t n = strlen(o.label);
        if (n >= 3 && !strcmp(o.label + n - 3, " --")) o.label[n - 3] = 0;
        o.section = true;
        return;
    }
    const char* s = text;
    if (*s == '>' || *s == ' ') ++s;
    if (*s == ' ') ++s;
    int sp = 0;
    while (s[sp] == ' ') ++sp;
    o.indent = sp >= 2;
    char b[112];
    snprintf(b, sizeof b, "%s", s + sp);
    // control hints move to the prompt line; they only set flags here
    static const char* const kAdj[] = {"   A / Left fight / Right stand still", "   A / Left CPU / Right Idle", "   A / Left / Right", "   Left / Right", "  Left / Right"};
    static const char* const kSub[] = {"   A / Enter opens", "   A: open"};
    for (const char* h : kAdj) if (Cut(b, h)) { o.adj = true; break; }
    for (const char* h : kSub) if (Cut(b, h)) { o.sub = true; break; }
    Cut(b, "   B / Esc / Backspace");
    // human #44361: "left<TAB>right" = an explicit right column (Boss Rematch move rows: '1 : Anim 1.0s  1Hit3<TAB>Attack  [ON]')
    if (char* tab = strchr(b, '	')) {
        *tab = 0;
        snprintf(o.label, sizeof o.label, "%s", b);
        snprintf(o.value, sizeof o.value, "%s", tab + 1);
        Trim(o.label);
        Trim(o.value);
        return;
    }
    // move switch rows: "0x1234  ON   label"
    if (b[0] == '0' && b[1] == 'x' && strlen(b) > 8 && b[6] == ' ') {
        char st[8] = {};
        int i = 6;
        while (b[i] == ' ') ++i;
        int k = 0;
        while (b[i] && b[i] != ' ' && k < 7) st[k++] = b[i++];
        snprintf(o.value, sizeof o.value, "%s", menu_style::PillText(st));
        snprintf(o.label, sizeof o.label, "%s", b + i);
        Trim(o.label);
        snprintf(o.note, sizeof o.note, "%.6s", b);
        return;
    }
    const char* colon = o.sub ? nullptr : strstr(b, ": ");
    const char* gap = strstr(b, "   ");
    if (colon && (!gap || gap > colon) && !memchr(b, '(', (size_t)(colon - b)) && colon - b <= 40 && strncmp(b, "Arena: ", 7)) {
        snprintf(o.label, sizeof o.label, "%.*s", (int)(colon - b), b);
        char rest[112];
        snprintf(rest, sizeof rest, "%s", colon + 1);
        Trim(rest);
        const char* g2 = strstr(rest, "   ");
        snprintf(o.value, sizeof o.value, "%.*s", g2 ? (int)(g2 - rest) : (int)strlen(rest), rest);
        Trim(o.value);
        if (strcmp(menu_style::PillText(o.value), o.value)) { char v[8]; snprintf(v, sizeof v, "%s", menu_style::PillText(o.value)); snprintf(o.value, sizeof o.value, "%s", v); }
        if (g2) { snprintf(o.note, sizeof o.note, "%s", g2); Trim(o.note); }
    } else {
        const char* body = strncmp(b, "Arena: ", 7) ? b : b + 7;
        const char* g = strstr(body, "   ");
        snprintf(o.label, sizeof o.label, "%.*s", g ? (int)(g - body) : (int)strlen(body), body);
        Trim(o.label);
        if (g) {
            snprintf(o.note, sizeof o.note, "%s", g);
            Trim(o.note);
            if (o.note[0] == '-' && o.note[1] == ' ') memmove(o.note, o.note + 2, strlen(o.note + 2) + 1);
        }
    }
    Squeeze(o.note);
    // display-only ranges of the worker's timed sliders (rematch.cpp TuneStep / RepGapStep / SumPassiveStep)
    static const struct { const char* label; float lo, hi; } kRange[] = {
        {"Wait before attacking", 0.f, 30.f}, {"Gap between repeats", 0.f, 10.f}, {"Passive time", 0.f, 30.f}, {"Repeat delay", 0.f, 10.f}, {"Finisher kill window", 0.5f, 30.f}, {"HP-0 combo window", 0.2f, 5.f}};
    for (const auto& r : kRange)
        if (!strcmp(o.label, r.label) && o.value[0] >= '0' && o.value[0] <= '9') o.slider = ((float)atof(o.value) - r.lo) / (r.hi - r.lo);
}
}  // namespace hostui

float DrawRematchHost(unsigned W, unsigned H) {
    namespace ms = menu_style;
    constexpr int kCols = 58;
    const float scale = PanelScale(W, H);
    const float cw = osd::kGlyphW * scale, line = (osd::kGlyphH + 4.f) * scale, pad = 8.f * scale, a = ms::OpenFade(Now());
    const float width = std::min((float)W - 16.f, (float)kCols * cw + pad * 2.f + cw);
    const float x = std::floor((float)W - width - 12.f), y0 = 12.f, tx = x + pad + 3.f * scale;  // tx: text left (after the stripe)
    const float maxH = 0.66f * (float)H;
    if (!g_rematchFreshAt || Now() - g_rematchFreshAt >= 1500 || !(g_rematchView.flags & rmb::Open)) {
        ms::Panel(x, y0, width, line * 2.f + pad * 2.f, scale, ms::kPanelBgSide, a);
        osd::DrawText(tx, y0 + pad, "Mod menu", ms::Fade(ms::kTitleText, a), scale);
        osd::DrawText(tx, y0 + pad + line, InputModality() == MOD_KEY ? "Waiting for the menu worker. Esc: back." : "Waiting for the menu worker. B: back.",
                      ms::Fade(cGray, a), scale);
        return scale;
    }
    // #106005: under the keyboard the add-on's help text (row hints, footer, toast) names keys, not pad buttons
    const bool keyText = InputModality() == MOD_KEY;
    const char* const toggleKey = g_cfg.vk ? g_cfg.keyName : nullptr;
    static char footKey[sizeof(g_rematchView.footer) + 32], toastKey[sizeof(g_rematchView.toast) + 32];
    auto keyed = [&](const char* t, char* buf, size_t bn) -> const char* { return keyText && ms::KeyText(t, buf, bn, toggleKey) ? buf : t; };
    // ---- title row "<page> (<version>) - <status>"
    char title[112] = "Mod menu", status[112] = "";
    uint32_t first = 0;
    if (g_rematchView.rowCount && !g_rematchView.rows[0].selected) {
        const char* t = g_rematchView.rows[0].text;
        const char* ver = strstr(t, " (");
        const char* dash = strstr(t, ") - ");
        if (ver && dash && dash > ver) {
            snprintf(title, sizeof title, "%.*s", (int)(ver - t), t);
            snprintf(status, sizeof status, "%s", dash + 4);
        } else snprintf(title, sizeof title, "%s", t);
        first = 1;
    }
    if (strlen(title) > (size_t)kCols) memcpy(title + kCols - 3, "...", 4);
    if (strlen(status) > (size_t)kCols) memcpy(status + kCols - 3, "...", 4);
    uint32_t statusC = cGray;
    if (!strcmp(status, "ready")) statusC = cGreen;
    else if (!strncmp(status, "active:", 7)) statusC = cYellow;
    // ---- display lines. right = this line carries the item's value column; inl = note drawn on the previous line (no advance)
    struct Ln { char t[kCols + 1]; int col; uint32_t c; int item; bool right, inl; };
    static hostui::Item items[rmb::kMaxRows];
    static Ln lines[160];
    int nItems = 0, n = 0, selFirst = -1, selLast = -1;
    auto push = [&](const char* t, size_t len, int col, uint32_t c, int item) {
        if (n >= 160) return;
        Ln& l = lines[n++];
        snprintf(l.t, sizeof l.t, "%.*s", (int)std::min(len, (size_t)(kCols - col)), t);
        l.col = col; l.c = c; l.item = item; l.right = l.inl = false;
    };
    // word wrap into lines of `cols` columns at column `col`; the first line may be shorter (`firstCols`)
    auto wrap = [&](const char* t, int col, int cols, int firstCols, uint32_t c, int item) {
        int lim = firstCols;
        do {
            size_t k = std::min(strlen(t), (size_t)std::max(1, lim));
            if (t[k] && k > 1) { size_t s = k; while (s && t[s] != ' ') --s; if (s) k = s; }
            push(t, k, col, c, item);
            t += k;
            while (*t == ' ') ++t;
            lim = cols;
        } while (*t && n < 160);
    };
    auto rightCols = [](const hostui::Item& it) {
        if (it.slider >= 0) return 12 + (int)strlen(it.value);
        if (it.value[0]) return (int)strlen(it.value) + (it.sel && it.adj ? 4 : 1);
        return it.sub ? 2 : 0;
    };
    for (uint32_t i = first; i < g_rematchView.rowCount && nItems < (int)rmb::kMaxRows; ++i) {
        const auto& row = g_rematchView.rows[i];
        hostui::Item& it = items[nItems];
        hostui::Parse(row.text, row.color | 0xFF000000u, row.selected != 0, it);
        if (keyText) {  // after Parse: its own hint cuts ("A: open", "A / Left / Right") still see the pad words
            char kb[sizeof it.note + 32];
            if (ms::KeyText(it.label, kb, sizeof kb, toggleKey)) snprintf(it.label, sizeof it.label, "%s", kb);
            if (ms::KeyText(it.value, kb, sizeof kb, toggleKey)) snprintf(it.value, sizeof it.value, "%s", kb);
            if (ms::KeyText(it.note, kb, sizeof kb, toggleKey)) snprintf(it.note, sizeof it.note, "%s", kb);
        }
        if (strlen(it.value) > (size_t)kCols - 8 && it.slider < 0) {  // a value that long reads better as a wrapped note line
            char nb[224];
            snprintf(nb, sizeof nb, "%s%s%s", it.value, it.note[0] ? "  " : "", it.note);
            memcpy(it.note, nb, sizeof nb);
            it.value[0] = 0;
        }
        if (it.section) {  // a blank gap above every header but the first, then the gold header line
            if (n > 0 && n < 160) { push("", 0, 0, cDim, nItems); }
            push(it.label, strlen(it.label), 0, ms::kAccent, nItems);
            ++nItems;
            continue;
        }
        const int col = it.indent * 2, rc = rightCols(it), full = kCols - col;
        int labelCols = full - (rc ? rc + 2 : 0);
        const bool ownLine = rc && labelCols < 14;  // value too wide next to the label: it gets its own line below
        if (ownLine) labelCols = full;
        const int start = n;
        wrap(it.label[0] ? it.label : " ", col, full, labelCols, it.c, nItems);
        if (ownLine) { push("", 0, col, it.c, nItems); lines[n - 1].right = true; }
        else if (rc && start < n) lines[start].right = true;
        if (it.note[0] && n > start) {
            const Ln& last = lines[n - 1];
            const int used = last.col + (int)strlen(last.t), room = kCols - used - 2 - (last.right ? rc + 2 : 0);
            if ((int)strlen(it.note) <= room) { push(it.note, strlen(it.note), used + 2, cDim, nItems); lines[n - 1].inl = true; }
            else wrap(it.note, col + 2, full - 2, full - 2, cDim, nItems);
        }
        if (it.sel) { selFirst = start; selLast = n - 1; }
        ++nItems;
    }
    auto visual = [&](int from, int to) { int v = 0; for (int i = from; i < to; ++i) v += !lines[i].inl; return v; };
    const int bodyN = n, bodyV = visual(0, n);
    if (g_rematchView.footer[0]) wrap(keyed(g_rematchView.footer, footKey, sizeof footKey), 0, kCols, kCols, cGray, -1);
    const int toastStart = n;
    if (g_rematchView.toast[0]) wrap(keyed(g_rematchView.toast, toastKey, sizeof toastKey), 1, kCols - 1, kCols - 1, g_rematchView.toastColor | 0xFF000000u, -1);
    const int tailV = n - bodyN;
    const bool statusOwnLine = status[0] && (int)(strlen(title) + strlen(status)) + 3 > kCols;
    const bool tabHints = !g_rematchFromAddon;  // #44232
    const float tabBarH = tabHints ? line : 0.f;  // #44353: tab bar row inside the title band, under the page name
    const float titleH = line * (statusOwnLine ? 2.f : 1.f) + pad * 1.5f + tabBarH, hintH = line * (tabHints ? 2.f : 1.f) + pad;
    const float tailH = tailV ? line * (float)tailV + pad : 0.f;
    const int room = std::max(4, (int)((maxH - titleH - pad - tailH - hintH) / line));
    // scroll window over the body (visual lines), the selected item kept in view with one line of context
    static int scroll = 0;
    int firstV = 0, shownV = bodyV;
    if (bodyV > room) {
        shownV = room;
        const int s0 = selFirst < 0 ? 0 : visual(0, selFirst), s1 = selLast < 0 ? 0 : visual(0, selLast + 1) - 1;
        if (s0 - 1 < scroll) scroll = std::max(0, s0 - 1);
        if (s1 + 2 > scroll + shownV) scroll = s1 + 2 - shownV;
        scroll = std::clamp(scroll, 0, bodyV - shownV);
        firstV = scroll;
    } else scroll = 0;
    const float bodyH = line * (float)shownV, h = maxH;  // #38102: fixed height, the panel does not resize while navigating
    ms::Panel(x, y0, width, h, scale, ms::kPanelBgSide, a);
    // title bar: page name left, worker status right (or below when both do not fit)
    ms::PanelBand(x, y0, width, h, scale, 2.f * scale, titleH - 2.f * scale, scale, ms::Fade(ms::kTitleBg, a));
    osd::DrawText(tx, y0 + pad, title, ms::Fade(ms::kTitleText, a), scale);
    if (status[0]) {
        if (statusOwnLine) osd::DrawText(tx, y0 + pad + line, status, ms::Fade(statusC, a), scale);
        else osd::DrawText(x + width - pad - (float)strlen(status) * cw, y0 + pad, status, ms::Fade(statusC, a), scale);
    }
    if (tabHints) DrawTabBar(tx, y0 + pad + line * (statusOwnLine ? 2.f : 1.f), kCols, cw, line, scale, a);
    ms::Divider(x + scale, y0 + titleH, width - 2.f * scale, scale, a);
    // body
    const float bodyTop = y0 + titleH + pad * 0.5f, rx = x + width - pad - (bodyV > shownV ? cw * 0.5f : 0.f);  // rx: value right edge
    for (int i = 0, v = -1; i < bodyN; ++i) {
        const Ln& l = lines[i];
        if (!l.inl) ++v;
        if (v < firstV || v >= firstV + shownV) continue;
        const float ly = bodyTop + line * (float)(v - firstV) + 2.f * scale;
        const hostui::Item& it = items[l.item];
        if (it.sel && !l.inl) ms::SelectBar(x + scale, ly - 2.f * scale, width - 2.f * scale, line, scale, a);
        osd::DrawText(tx + (float)l.col * cw, ly, l.t, ms::Fade(it.sel && l.c != cDim ? cWhite : l.c, a), scale);
        if (it.section && l.t[0]) {  // header: a thin gold rule after the name
            const float hx = tx + (float)strlen(l.t) * cw + cw;
            if (hx < x + width - pad) ms::Divider(hx, ly + line * 0.5f - 2.f * scale, x + width - pad - hx, scale, a);
            continue;
        }
        if (!l.right) continue;
        const uint32_t vc = it.sel ? cWhite : it.c;
        const float vw = (float)strlen(it.value) * cw;
        if (it.slider >= 0) {
            osd::DrawText(rx - vw, ly, it.value, ms::Fade(vc, a), scale);
            ms::Slider(rx - vw - cw * 11.f, ly, cw * 10.f, line, it.slider, scale, a);
        } else if (it.value[0]) {
            uint32_t bg, fg;
            const float vx = rx - vw - (it.sel && it.adj ? cw * 2.f : cw * 0.5f);
            const char* mark = strrchr(it.value, ' ');  // human #44361: "Attack  [ON]" = text + a trailing state pill
            if (ms::PillColors(it.value, bg, fg)) ms::Pill(vx, ly, it.value, bg, it.c == cDim ? cDim : fg, cw, line, scale, a);
            else if (mark && mark[1] == '[' && ms::PillColors(mark + 1, bg, fg)) {
                const int pre = (int)(mark - it.value);
                char head[112];
                snprintf(head, sizeof head, "%.*s", pre, it.value);
                hostui::Trim(head);
                osd::DrawText(vx, ly, head, ms::Fade(vc, a), scale);
                ms::Pill(vx + (float)(pre + 1) * cw, ly, mark + 1, bg, it.c == cDim ? cDim : fg, cw, line, scale, a);
            } else osd::DrawText(vx, ly, it.value, ms::Fade(it.sel ? cYellow : vc, a), scale);
            if (it.sel && it.adj) {
                osd::DrawText(vx - cw * 1.5f, ly, "<", ms::Fade(ms::kAccent, a), scale);
                osd::DrawText(vx + vw + cw * 0.5f, ly, ">", ms::Fade(ms::kAccent, a), scale);
            }
        } else if (it.sub) osd::DrawText(rx - cw, ly, ">", ms::Fade(it.sel ? ms::kAccent : cDim, a), scale);
    }
    if (bodyV > shownV) {  // scroll bar on the right edge of the body
        const float sx = x + width - pad * 0.5f - scale, th = std::max(line, bodyH * (float)shownV / (float)bodyV);
        osd::DrawRect(sx, bodyTop, 2.f * scale, bodyH, ms::Fade(ms::kTrack, a));
        osd::DrawRect(sx, bodyTop + (bodyH - th) * (float)firstV / (float)(bodyV - shownV), 2.f * scale, th, ms::Fade(ms::kAccent, a));
    }
    // explanation of the selected row, then the toast (with a coloured marker)
    float y = bodyTop + bodyH + pad * 0.5f;
    if (tailV) {
        ms::Divider(x + pad, y, width - 2.f * pad, scale, a);
        y += pad * 0.5f;
        for (int i = bodyN; i < n; ++i, y += line) {
            if (i == toastStart) osd::DrawRect(tx, y, 2.f * scale, line - 2.f * scale, ms::Fade(lines[i].c, a));
            osd::DrawText(tx + (float)lines[i].col * cw, y + 2.f * scale, lines[i].t, ms::Fade(lines[i].c, a), scale);
        }
    }
    // button prompts in a darker footer band
    y = y0 + h - hintH;
    ms::PanelBand(x, y0, width, h, scale, h - hintH, hintH - scale, scale, ms::Fade(ms::kFooterBg, a));
    const float hy = y + std::floor((hintH - scale - ms::BadgeH(scale) - (tabHints ? line : 0.f)) * 0.5f);  // badges centred in the band (#13537)
    if (InputModality() == MOD_KEY) {  // UO #9: keyboard modality, key caps instead of pad badges (same rows)
        ms::HintItem keys[3];
        int k = ms::KeyPrompts(0, nullptr, keys);
        ms::HintRow(tx, hy, x + width - pad, keys, k, cw, line, scale, a);
        if (tabHints) {
            k = ms::KeyPrompts(1, g_cfg.vk ? g_cfg.keyName : nullptr, keys);
            ms::HintRow(tx, hy + line, x + width - pad, keys, k, cw, line, scale, a);
        }
        return scale;
    }
    static const ms::HintItem kPad[] = {{"A", "Select"}, {"B", "Back"}, {"Y", "Close"}, {"LR", "Change"}, {"UD", "Move"}};
    ms::HintRow(tx, hy, x + width - pad, kPad, 5, cw, line, scale, a);
    if (tabHints) {  // #44232: second prompt line, LB / RB tabs + View first page (not on the Return object's own page)
        const ms::HintItem kTabs[] = {{"LB RB", "Switch tab"}, {ms::PadWord("View", "Create", "Minus"), "First page"}};
        ms::HintRow(tx, hy + line, x + width - pad, kTabs, 2, cw, line, scale, a);
    }
    return scale;
}

// #8902/#9133 Nioh3EngineFix_LoadScreen: the same 'Loading boss rematch' look for Nioh3Training's own transitions (Return to where I was),
// title + stage text given by the caller. Independent of the Rematch cover state machine (no native request, no input capture).
SRWLOCK g_lsLock=SRWLOCK_INIT;volatile LONG g_lsOn=0;char g_lsTitle[64]="";char g_lsStage[96]="";
float DrawImpl(unsigned W, unsigned H) {
    const bool mouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    g_updateMouseEdge = mouseDown && !g_updateMouseDown;
    g_updateMouseDown = mouseDown;
    g_coverDrawnToken=0;
    if(g_lsOn && !g_coverToken.load() && !g_open) {
        char title[64],stage[96];
        AcquireSRWLockShared(&g_lsLock);memcpy(title,g_lsTitle,sizeof title);memcpy(stage,g_lsStage,sizeof stage);ReleaseSRWLockShared(&g_lsLock);
        if(!osd::DrawCoverRect((float)W,(float)H))return 0;
        const float scale=W<960?1.25f:2.0f;
        const float x=(float)W*0.06f,y=(float)H*0.43f;
        const float width=(float)W*0.72f<640.0f?(float)W*0.72f:640.0f;
        osd::DrawText(x,y,title,0xFFFFFFFF,scale);
        const float travel=width*0.78f;
        const float cycle=(float)(Now()%1800)/900.0f;
        const float offset=travel*(cycle<=1.0f?cycle:2.0f-cycle);
        osd::DrawRect(x,y+52.0f,width,8.0f,0xFF3A3A3A);
        osd::DrawRect(x+offset,y+52.0f,width*0.22f,8.0f,0xFFE6E6E6);
        // #65319: the font shader sizes every stroke with the one scale this function returns. A 1.0 line under a
        // 2.0 title draws the lower half of each glyph outside its quad, so descenders (g, y, p) are cut off.
        if(stage[0])osd::DrawText(x,y+64.0f,stage,0xFFBBBBBB,scale);
        return scale;
    }
    if(!g_coverToken.load() && Now()<g_coverNoticeUntil && !g_open) {
        osd::DrawText(30.0f,40.0f,g_coverNotice,0xFFFFFFFF,1.0f);return 1.0f;
    }
    if(g_coverToken.load() && !g_coverCancel.load() && g_coverEnabled.load()) {
        if(!osd::DrawCoverRect((float)W,(float)H))return 0;
        const float scale=W<960?1.25f:2.0f;
        const float x=(float)W*0.06f,y=(float)H*0.43f;
        const float width=(float)W*0.72f<640.0f?(float)W*0.72f:640.0f;
        osd::DrawText(x,y,"Loading boss match",0xFFFFFFFF,scale);  // user #13293: Rematch -> Boss Matches
        // Indeterminate activity, never a fabricated asset/time percentage.
        // Stage labels derive only from the coherent provider phase.
        const float travel=width*0.78f;
        const float cycle=(float)(Now()%1800)/900.0f;
        const float offset=travel*(cycle<=1.0f?cycle:2.0f-cycle);
        osd::DrawRect(x,y+52.0f,width,8.0f,0xFF3A3A3A);
        osd::DrawRect(x+offset,y+52.0f,width*0.22f,8.0f,0xFFE6E6E6);
        const char* stage=g_rematchView.coverPhase==1?"Preparing...":
            (g_rematchView.coverPhase==2?"Starting boss match...":"Entering boss arena...");
        osd::DrawText(x,y+64.0f,stage,0xFFBBBBBB,scale);  // #65319: same scale as the title, or descenders are clipped
        osd::DrawText(x,(float)H-50.0f,"B / Escape: show game",0xFFBBBBBB,1.0f);
        g_coverDrawnToken=g_coverToken.load();return scale;
    }

    const ULONGLONG t = Now();
    // hold progress of the controller gesture (opening: corner note; closing: menu footer). All quads of this module
    // share one text scale, so the two are never drawn together.
    const ULONGLONG since = (ULONGLONG)g_holdSince;
    char holdNote[96] = "";
    if (since && g_cfg.holdMs > 0 && t - (ULONGLONG)g_holdSeen < 300 && t - since >= 1000 && t - since < (ULONGLONG)g_cfg.holdMs) {
        const int left = (int)std::ceil((double)(g_cfg.holdMs - (t - since)) / 1000.0);
        snprintf(holdNote, sizeof(holdNote), g_open ? "Hold %s to close... %ds" : "Hold %s for mod menu... %ds", g_cfg.holdName, left);
        if (!g_open) return DrawCornerNote(W, H, holdNote, cGold);
    }
    if (!g_open) {
        if (g_cfg.pauseHint == 2 || (g_cfg.pauseHint && g_paused)) {
            const std::string s = "Mod menu: " + GestureText();  // drawn every frame (2 = always, 1 = while a game menu is open)
            return DrawCornerNote(W, H, s.c_str(), cWhite);
        }
        return 0;
    }

    if (g_rematchPage) return DrawRematchHost(W, H);
    if (rbox::g_on) return DrawReportBox(W, H);  // #64882
    // ---- the menu panel: title, a scrolling body (section headers + items in kOrder), then the explanation of the selected
    // row, the diagnostics lines and the footer. Rows are filled by put(); kValueCol keeps the values in one column.
    Row head;
    Row body[128], tail[28];
    int nb = 0, nt = 0, selRow = -1;
    auto put = [&](Row* a, int& cnt, int cap, const char* label, const char* tech, const char* value, uint32_t lc, uint32_t vc, bool sel,
                   bool rule) {
        if (cnt >= cap) return;
        Row& r = a[cnt++];
        snprintf(r.label, sizeof(r.label), "%s", label);
        snprintf(r.tech, sizeof(r.tech), "%s", tech ? tech : "");
        snprintf(r.value, sizeof(r.value), "%s", value);
        r.lc = lc;
        r.vc = vc;
        r.sel = sel;
        r.rule = rule;
    };
    auto addT = [&](const char* label, uint32_t lc, bool rule = false) { put(tail, nt, 28, label, "", "", lc, cWhite, false, rule); };
    char title[96];
    // user #13279/#13296: plain title (the page name), the version goes to the right edge of the title bar
    snprintf(title, sizeof(title), "%s", PageName(g_pages.page));
    {
        int c = 0;
        char ver[40];
        snprintf(ver, sizeof(ver), "EngineFix v%s", g_host.version);
        put(&head, c, 1, title, "", ver, cGold, cDim, false, true);
    }
    const char* pending = nullptr;
    int pageRows[kMenuRowCap];
    const int pageN = PageRows(pageRows, false);
    for (int oi = 0; oi < pageN; ++oi) {
        const int id = pageRows[oi];
        if (id == kResetPageRow) {
            if (id == g_sel) selRow = nb;
            put(body, nb, 128, id == g_sel ? "> Reset to defaults" : "  Reset to defaults", "", "A: reset page", cWhite, cCyan, id == g_sel, false);
            continue;
        }
        if (id == kRematchRow || id == kPracticeRow || id == kPlayerRow) {
            if (id == g_sel) selRow = nb;
            const char* label = id == kPlayerRow ? (id == g_sel ? "> Player" : "  Player") : id == kRematchRow ? (id == g_sel ? "> Boss Matches" : "  Boss Matches") : (id == g_sel ? "> Training" : "  Training");
            put(body, nb, 128, label, "", "A: open", cWhite, cCyan, id == g_sel, false);
            continue;
        }
        if(id>=kSaveNamedFirst&&id<kSaveNamedFirst+savefiles::kMaxSlots){
            if(id==g_sel)selRow=nb;
            char text[96];snprintf(text,sizeof text,"%s%s%s",id==g_sel?"> ":"  ",savefiles::IsActive(id-kSaveNamedFirst)?"[x] ":"[ ] ",savefiles::SlotName(id-kSaveNamedFirst));
            put(body,nb,128,text,savefiles::IsActive(id-kSaveNamedFirst)?"in use":"","A: switch to this save",cWhite,cCyan,id==g_sel,false);continue;
        }
        if(id>=kSaveFilesRow&&id<=kSaveOpenRow){
            if(id==g_sel)selRow=nb;
            const char* label=id==kSaveFilesRow?"Save files":id==kSaveSlotRow?"Copy slot":id==kSaveBackupRow?"Back up current save":id==kSaveCancelRow?"Cancel queued save":id==kSaveRefreshRow?"Refresh saved slots":id==kSaveLiveRow?"Import now, refresh title":id==kSaveOpenRow?"Open saves folder":"Switch after Quit";
            char text[96],value[32]{};snprintf(text,sizeof text,"%s%s",id==g_sel?"> ":"  ",label);

            put(body,nb,128,text,value,"A: select",cWhite,cCyan,id==g_sel,false);continue;
        }
        if (id == kAiTabRow) {
            if (id == g_sel) selRow = nb;
            const int on = AmGet();
            put(body, nb, 128, id == g_sel ? "> AI Behaviour" : "  AI Behaviour", "",
                on < 0 ? "needs Training" : on ? "overhaul ON" : "stock",
                cWhite, on > 0 ? cGreen : cCyan, id == g_sel, false);
            continue;
        }
        if (id >= kAiRowFirst && id < kAiRowFirst + kAiRowN) {
            if (id == g_sel) selRow = nb;
            const AiRow& r = kAiRows[id - kAiRowFirst];
            char lab[96], text[48];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", r.label);
            AiValueText(id - kAiRowFirst, text, sizeof(text));
            const int v = r.what >= 0 ? AiRowGet(r, r.what) : 0;
            const uint32_t vc = r.what == -1 ? cCyan : r.what < 0 ? cGray : v < 0 ? cDim : r.step == 0 ? (v ? cGreen : cGray) : cYellow;
            put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, vc, id == g_sel, false);
            continue;
        }
        if (id == kPatchNotesRow) {
            if (id == g_sel) selRow = nb;
            put(body, nb, 128, id == g_sel ? "> Patch notes" : "  Patch notes", "", patchnotes::kReleaseN ? patchnotes::kReleases[0].tag : "",
                cWhite, cCyan, id == g_sel, false);
            continue;
        }
        if (id >= kPatchRelFirst && id < kPatchRelFirst + patchnotes::kReleaseN) {
            if (id == g_sel) selRow = nb;
            const patchnotes::Release& rel = patchnotes::kReleases[id - kPatchRelFirst];
            char lab[64], val[48];
            snprintf(lab, sizeof lab, "%s%s  %s", id == g_sel ? "> " : "  ", rel.tag, rel.date);
            patchnotes::RowValue(rel, g_patchOwn, val, sizeof val);
            const bool mine = patchnotes::OwnCount(rel, g_patchOwn) > 0;
            put(body, nb, 128, lab, "", val, id == g_sel ? cWhite : cGray, mine ? cGold : rel.nReports ? cGreen : cDim, id == g_sel, false);
            continue;
        }
        if (id >= kPatchLineFirst && id < kPatchLineFirst + kPatchLineMax) {
            if (id == g_sel) selRow = nb;
            static std::vector<patchnotes::Line> lines;
            if (id == kPatchLineFirst) lines = PatchLines();  // rows come in order: one build per drawn page
            const size_t k = (size_t)(id - kPatchLineFirst);
            const patchnotes::Line ln = k < lines.size() ? lines[k] : patchnotes::Line{"", 1, false};
            char lab[128];
            snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", ln.text.c_str());
            const uint32_t c = ln.kind == 2 ? (ln.own ? cGold : cGreen) : ln.kind == 3 ? (ln.own ? cYellow : cCyan) : ln.kind == 0 ? cCyan : cWhite;
            put(body, nb, 128, lab, "", "", c, cWhite, id == g_sel, false);
            continue;
        }
        if (id == kUpdatePageRow) {
            if (id == g_sel) selRow = nb;
            put(body, nb, 128, id == g_sel ? "> Update + Page" : "  Update + Page", "",
                "A: open", cWhite, cCyan, id == g_sel, false);
            continue;
        }
        if (id == kReverseModsRow) {
            if (id == g_sel) selRow = nb;
            const bool off = reversemods::IsOff(g_reverseDir.empty() ? reversemods::GameDir() : g_reverseDir);
            const bool armed = g_reverseConfirmAt && Now() - g_reverseConfirmAt <= 5000;
            put(body, nb, 128, id == g_sel ? "> Reverse Mods" : "  Reverse Mods", off ? "OFF next start" : "",
                armed ? "A again: confirm" : off ? "A: put back" : "A: turn off", cWhite, armed ? cYellow : cCyan, id == g_sel, false);
            continue;
        }
        if (id == kModMenuRow || id == kCloseTopRow || id == kReportRow) {
            if (id == g_sel) selRow = nb;
            const bool mod = id == kModMenuRow;
            const char* lab = mod ? (id == g_sel ? "> Mod menu" : "  Mod menu") : id == kCloseTopRow ? (id == g_sel ? "> Close" : "  Close") : (id == g_sel ? "> Report" : "  Report");
            put(body, nb, 128, lab, "",
                mod ? "A: top page" : id == kCloseTopRow ? "A: close" : "A: report",
                id == g_sel ? cWhite : cGray, cCyan, id == g_sel, false);
            continue;
        }
        if (id >= kPsRowFirst && id < kPsRowFirst + kPsToggleN) {
            if (id == g_sel) selRow = nb;
            const PsToggle& pt = kPsToggles[id - kPsRowFirst];
            const int v = PsGet(pt.what);
            char lab[96], text[32];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", pt.label);
            snprintf(text, sizeof(text), "%s", v < 0 ? "needs Training" : v ? "ON" : "OFF");
            put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, v > 0 ? cGreen : cGray, id == g_sel, false);
            continue;
        }
        if (id == kPsAllRowsRow || id == kPsAllKeysRow) {
            if (id == g_sel) selRow = nb;
            const int st = PsMasterState(id == kPsAllKeysRow);
            char lab[96];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", id == kPsAllKeysRow ? "All key indicators" : "All frame rows");
            put(body, nb, 128, lab, "", st < 0 ? "needs Training" : st == 2 ? "MIXED" : st ? "ON" : "OFF", id == g_sel ? cWhite : cGray,
                st == 1 ? cGreen : st == 2 ? cYellow : cGray, id == g_sel, false);
            continue;
        }
        if (id == kShareDataRow) {
            if (id == g_sel) selRow = nb;
            const bool on = crashupload::ShareData();
            put(body, nb, 128, id == g_sel ? "> Share data" : "  Share data", "", on ? "ON" : "OFF (default)",
                id == g_sel ? cWhite : cGray, on ? cGreen : cGray, id == g_sel, false);
            continue;
        }
        if (id == kPlayerLogRow) {  // human #128100
            if (id == g_sel) selRow = nb;
            const int v = PlayerLogGet();
            put(body, nb, 128, id == g_sel ? "> Player log" : "  Player log", "", v < 0 ? "needs Training" : v == 2 ? "MIXED" : v ? "ON" : "OFF",
                id == g_sel ? cWhite : cGray, v == 1 ? cGreen : v == 2 ? cYellow : cGray, id == g_sel, false);
            continue;
        }
        if (id == kBossKiDrainRow || id == kHoldKiBreakRow) {  // #177741: same Game page as Boss Ki fix and Full 120 fps
            if (id == g_sel) selRow = nb;
            const bool drain = id == kBossKiDrainRow;
            const int v = PsGet(drain ? kBossKiDrainWhat : kHoldKiBreakWhat);
            char text[40];
            if (drain) {
                if (v < 0) snprintf(text, sizeof(text), "needs Training");
                else if (!v) snprintf(text, sizeof(text), "OFF");
                else snprintf(text, sizeof(text), "< %d Ki / s >", v);
            } else snprintf(text, sizeof(text), "%s", v < 0 ? "needs Training" : v ? "ON" : "OFF");
            put(body, nb, 128, drain ? (id == g_sel ? "> Boss Ki drain" : "  Boss Ki drain") : (id == g_sel ? "> Hold Ki break" : "  Hold Ki break"),
                "", text, id == g_sel ? cWhite : cGray, v > 0 ? cGreen : cGray, id == g_sel, false);
            continue;
        }
        if (id == kTimeOfDayRow || id == kWeatherRow) {
            if (id == g_sel) selRow = nb;
            const int value = PsGet(id == kTimeOfDayRow ? kTimeOfDayWhat : kWeatherWhat);
            char lab[96], text[32];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", id == kTimeOfDayRow ? "Time of day" : "Weather");
            SkyValueText(id, value, text, sizeof(text));
            put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, value > 0 ? cYellow : cGray, id == g_sel, false);
            continue;
        }
        if (id >= kLookRowFirst && id < kLookRowFirst + kLookRowN) {  // #194017
            if (id == g_sel) selRow = nb;
            static const char* const kLookLabels[kLookRowN] = {"Color filter", "Filter saturation", "Filter contrast", "Filter brightness", "Filter warmth", "Sharpening"};
            const colorgrade::Settings& st = LookCached();
            const int k = id - kLookRowFirst, v = LookValue(st, k);
            char lab[96], text[40];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", kLookLabels[k]);
            // regression nit #194439: Off + a nonzero slider runs as Custom, so say Custom
            if (k == kLookFilter) snprintf(text, sizeof(text), "< %s >", colorgrade::kFilterNames[!v && colorgrade::Active(st) ? colorgrade::kCustom : v]);
            else if (!v) snprintf(text, sizeof(text), k == kLookSharp ? "< 0 (off) >" : "< 0 >");
            else if (k == kLookSharp) snprintf(text, sizeof(text), "< %d%% >", v);
            else snprintf(text, sizeof(text), "< %+d >", v);
            put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, v ? cYellow : cGray, id == g_sel, false);
            continue;
        }
        if (id == kVrsPageRow) {
            if (id == g_sel) selRow = nb;
            const bool ok = gpuopt::VrsSupport() >= 0;
            put(body, nb, 128, id == g_sel ? "> Variable rate shading values" : "  Variable rate shading values", "", ok ? "open >" : "not supported",
                id == g_sel ? cWhite : cGray, ok ? cGray : cDim, id == g_sel, false);
            continue;
        }
        if (id >= kVrsRowFirst && id < kVrsRowFirst + vrsmenu::kRowN) {
            if (id == g_sel) selRow = nb;
            static const char* const kVrsLabels[vrsmenu::kRowN] = {"VRS strength (Off, 1-6)", "Performance level", "Advanced options", "Shading mode", "Surface layouts", "Coarse rate", "Skip skinned models", "Keep characters sharp", "Glitter guard", "Reset to defaults"};
            const int k = id - kVrsRowFirst;
            char lab[96], text[64];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", kVrsLabels[k]);
            const vrsmenu::Effect fx = vrsmenu::RowEffect(k, g_vrsVals, gpuopt::VrsBootMode(), gpuopt::VrsBootTracking());
            const char* note = fx == vrsmenu::kLive ? "live" : fx == vrsmenu::kNextLaunch ? "next launch" : "Selective only";
            const char* value = k == vrsmenu::kRowStrength ? vrsmenu::StrengthName(vrsmenu::StrengthOf(g_vrsVals), gpuopt::Vrs4x4() != 0) : k == vrsmenu::kRowLevel ? vrsmenu::LevelName(vrsmenu::LevelOf(g_vrsVals)) : k == vrsmenu::kRowAdvanced ? (g_vrsAdvanced ? "Shown" : "Hidden") : k == vrsmenu::kRowMode ? vrsmenu::ModeName(g_vrsVals.mode) : k == vrsmenu::kRowLayouts ? vrsmenu::LayoutsName(g_vrsVals.layouts) :
                k == vrsmenu::kRowRate ? vrsmenu::RateName(g_vrsVals.rate) : k == vrsmenu::kRowSkip ? (g_vrsVals.skip ? "On" : "Off") : k == vrsmenu::kRowWide ? vrsmenu::WideName(g_vrsVals.wide) : g_vrsVals.keep ? "On" : "Off";
            if (k == vrsmenu::kRowReset) snprintf(text, sizeof(text), "A: reset (%s)", note);
            else if (k == vrsmenu::kRowAdvanced) snprintf(text, sizeof(text), "A: %s", value);
            else snprintf(text, sizeof(text), "< %s > %s", value, note);
            put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, fx == vrsmenu::kLive ? cGreen : fx == vrsmenu::kNextLaunch ? cYellow : cDim, id == g_sel, false);
            continue;
        }
        if (id >= kCamRowFirst && id < kCamRowFirst + kCamRowN) {
            CamReadIni();
            if (id == g_sel) selRow = nb;
            static const char* const kCamLabels[kCamRowN] = {"Camera left / right", "Camera down / up", "Distance (closer / farther)", "Lens (narrower / wider)", "Return to default camera"};
            char lab[96], text[40];
            const int k = id - kCamRowFirst;
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", kCamLabels[k]);
            if (k != kCamReset && !CamProbeLoaded()) {
                snprintf(text, sizeof(text), "CamKiProbe.asi not loaded");
                put(body, nb, 128, lab, "", text, cDim, cDim, id == g_sel, false);
                continue;
            }
            if (k != kCamReset && CamProbeProtonOff()) {
                snprintf(text, sizeof(text), "starts in the world (Linux)");
                put(body, nb, 128, lab, "", text, cDim, cDim, id == g_sel, false);
                continue;
            }
            bool on = false;
            if (k != kCamReset) {
                const float value = CamValue(k);
                on = k == kCamDistance ? g_camDist > 0.f : k == kCamLens ? g_camFov > 0.f : value != 0.f;
                if (on) snprintf(text, sizeof(text), k == kCamLens ? "< %+.1f >" : "< %+.0f >", value);
                else snprintf(text, sizeof(text), "< 0 (default) >");
            } else { on = CamAny(); snprintf(text, sizeof(text), "%s", on ? "A: reset" : "default"); }
            put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, on ? cYellow : cGray, id == g_sel, false);
            continue;
        }
        if (id == kLockOnCamRow) {  // #178504
            CamReadIni();
            if (id == g_sel) selRow = nb;
            char text[48];
            if (!CamProbeLoaded()) snprintf(text, sizeof(text), "CamKiProbe.asi not loaded");
            else if (CamProbeProtonOff()) snprintf(text, sizeof(text), "starts in the world (Linux)");
            else snprintf(text, sizeof(text), "< %d%% >", g_lockOn);
            const bool dim = !CamProbeLoaded() || CamProbeProtonOff();
            put(body, nb, 128, id == g_sel ? "> Lock-on camera" : "  Lock-on camera", "", text,
                id == g_sel ? cWhite : dim ? cDim : cGray, dim ? cDim : g_lockOn == 100 ? cGray : cYellow, id == g_sel, false);
            continue;
        }
        if (id == kCamMarginRow) {  // TASK #194554
            CamReadIni();
            if (id == g_sel) selRow = nb;
            char text[48];
            if (!CamProbeLoaded()) snprintf(text, sizeof(text), "CamKiProbe.asi not loaded");
            else if (g_camMargin == kCamMarginDefault) snprintf(text, sizeof(text), "< 15 (default) >");
            else snprintf(text, sizeof(text), "< %.0f >", g_camMargin);
            const bool dim = !CamProbeLoaded();
            put(body, nb, 128, id == g_sel ? "> Camera floor gap" : "  Camera floor gap", "", text, id == g_sel ? cWhite : dim ? cDim : cGray,
                dim ? cDim : g_camMargin == kCamMarginDefault ? cGray : cYellow, id == g_sel, false);
            continue;
        }
        if (id == kCamYawRow || id == kCamPitchRow) {  // #178512
            CamReadIni();
            if (id == g_sel) selRow = nb;
            const float value = id == kCamYawRow ? g_camYaw : g_camPitch;
            char text[48];
            if (!CamProbeLoaded()) snprintf(text, sizeof(text), "CamKiProbe.asi not loaded");
            else if (CamProbeProtonOff()) snprintf(text, sizeof(text), "starts in the world (Linux)");
            else if (value == 0.f) snprintf(text, sizeof(text), "< 0 (default) >");
            else snprintf(text, sizeof(text), "< %+.0f deg >", value);
            const bool dim = !CamProbeLoaded() || CamProbeProtonOff();
            const char* lab = id == kCamYawRow ? "Rotate camera" : "Tilt camera";
            char shown[64];
            snprintf(shown, sizeof(shown), "%s%s", id == g_sel ? "> " : "  ", lab);
            put(body, nb, 128, shown, "", text, id == g_sel ? cWhite : dim ? cDim : cGray,
                dim ? cDim : value == 0.f ? cGray : cYellow, id == g_sel, false);
            continue;
        }
        if (id == kFrameMeterSizeRow) {
            if(id==g_sel)selRow=nb;
            const int v=PsGet(kFrameMeterSizeWhat);
            put(body,nb,128,id==g_sel?"> Ring size":"  Ring size","",
                v<0?"needs newer Training":v==0?"< Small >":v==1?"< Medium >":"< Large >",
                id==g_sel?cWhite:cGray,cGray,id==g_sel,false);
            continue;
        }
        if (FrameMeterPlaceWhat(id) >= 0) {
            if (id == g_sel) selRow = nb;
            char fmTxt[32]; FrameMeterPlaceText(id, PsGet(FrameMeterPlaceWhat(id)), fmTxt, sizeof fmTxt);
            const char* lab = id == kFrameMeterScaleRow ? (id == g_sel ? "> Meter size" : "  Meter size") : id == kFrameMeterXRow ? (id == g_sel ? "> Position X" : "  Position X") : (id == g_sel ? "> Position Y" : "  Position Y");
            put(body, nb, 128, lab, "", fmTxt, id == g_sel ? cWhite : cGray, cGray, id == g_sel, false);
            continue;
        }
        if (id == kFrameMeterStyleRow) {
            if (id == g_sel) selRow = nb;
            const int v = PsGet(kFrameMeterStyleWhat);
            put(body, nb, 128, id == g_sel ? "> Frame meter style" : "  Frame meter style", "",
                v < 0 ? "needs newer Training" : v ? "< Ring >" : "< Row >",
                id == g_sel ? cWhite : cGray, cGray, id == g_sel, false);
            continue;
        }
        if (id == kFrameMeterRow) {
            if (id == g_sel) selRow = nb;
            char text[48];
            const int v = FrameMeterGet();
            if (v < 0) snprintf(text, sizeof(text), "needs Training");
            else snprintf(text, sizeof(text), "%s", v ? "ON" : "OFF");
            put(body, nb, 128, id == g_sel ? "> Frame meter" : "  Frame meter", "", text, id == g_sel ? cWhite : cGray,
                v > 0 ? cGreen : cGray, id == g_sel, false);
            continue;
        }
        if (id == kKiWindowRow) {
            if (id == g_sel) selRow = nb;
            char text[48];
            const int v = KiWindowGet();
            if (v < 0) snprintf(text, sizeof(text), "needs Training");
            else snprintf(text, sizeof(text), "%s", v ? "ON" : "OFF");
            put(body, nb, 128, id == g_sel ? "> Ki window" : "  Ki window", "", text, id == g_sel ? cWhite : cGray,
                v > 0 ? cGreen : cGray, id == g_sel, false);
            continue;
        }
        if (id >= kSettingRow && id < kSettingRow + kConfigN) {
            const int index = id - kSettingRow;
            const auto& d = kConfigSettings[index];
            const auto& v = g_configValues.values[(size_t)index];
            char lab[128], text[128];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", d.label);
            // #13296: value only (ON / OFF pill for switches); how it applies is in the explanation below the list
            // #106442: Auto button style shows what it resolved to, e.g. "Auto (Xbox)", so the player can tell Auto from a pinned Xbox
            char shown[64];
            if (!strcmp(d.key, "ButtonStyle") && !_stricmp(v.text.c_str(), "Auto"))
                snprintf(shown, sizeof(shown), "Auto (%s)", StyleName(menu_style::g_btnStyle));
            else snprintf(shown, sizeof(shown), "%.48s", setting_ui::Shown(d, v.text));
            snprintf(text, sizeof(text), "%s%s", shown, d.kind == setting_ui::Kind::Manual ? "  (ini only)"
                : v.changed ? (d.apply == setting_ui::Apply::NextLaunch ? "  * restart to apply" : "  * changed") : "");
            if (id == g_sel) selRow = nb;
            put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray,
                d.kind == setting_ui::Kind::Manual ? cDim : v.changed ? cYellow : cGray, id == g_sel, false);
            continue;
        }
        if (id >= kCount) {
            char lab[128];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", id == kBackRow ? "Back" : PageName(id - kPageRow));
            if (id == g_sel) selRow = nb;
            put(body, nb, 128, lab, "", id == kBackRow ? "B" : "A: open", id == g_sel ? cWhite : cGray, cCyan, id == g_sel, false);
            continue;
        }
        if (!g_cfg.layout || g_pages.page == pAll) {
            // Recover the preceding section even when its first row is hidden.
            pending = nullptr;
            for (int p = OrderPos(id); p >= 0; --p)
                if (kOrder[p].section) { pending = kOrder[p].section; break; }
            if (oi && pageRows[oi - 1] < kCount) {
                const char* prev = nullptr;
                for (int p = OrderPos(pageRows[oi - 1]); p >= 0; --p)
                    if (kOrder[p].section) { prev = kOrder[p].section; break; }
                if (prev == pending) pending = nullptr;
            }
        }
        if (pending) {
            put(body, nb, 128, pending, "", "", cCyan, cWhite, false, false);
            pending = nullptr;
        }
        char v[64];
        uint32_t vc;
        Value(id, v, sizeof(v), vc);
        char lab[96];
        const char* plain = kItems[id].plain;
        snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", plain);
        if (id == g_sel) selRow = nb;
        const bool avail = Available(id) || id >= kSave || id == kPerfNote;
        put(body, nb, 128, lab, kItems[id].tech, v, id == g_sel ? cWhite : (avail ? cGray : cDim), vc, id == g_sel, false);
    }
    // explanation of the selected item: what it does, then picture / timing, when it applies and the measured effect
    char what[320], effect[320];  // #193290: room for 4 / 3 wrapped rows of 58 columns, so the wrap can tell when to add '..'
    snprintf(what, sizeof(what), "%s", g_sel >= kCount ? (g_sel == kModMenuRow ? "Jump to the first page of the mod menu." : g_sel == kCloseTopRow ? "Close the mod menu." : g_sel == kReportRow ? "Report a problem: type what went wrong, then Send. The mod report and recent logs go with it. Needs Share data ON." : g_sel == kBackRow ? "Return to the parent menu." : "A / Enter opens this settings group.") : kItems[g_sel].what);
    snprintf(effect, sizeof(effect), "%s", g_sel >= kCount ? (g_sel >= kPsRowFirst && g_sel < kPsRowFirst + kPsToggleN ? "Training saves it. A / Left / Right flips it." : "Settings keep their current values when you change pages.") : kItems[g_sel].effect);
    if (g_sel == kResetPageRow) {
        snprintf(what, sizeof(what), "Restore this page's editable settings to the values shipped with the mod.");
        snprintf(effect, sizeof(effect), "%s", g_defaultsNote);
    } else if (g_sel == kRematchRow) {
        snprintf(what, sizeof(what), "Boss Matches: replay cleared bosses in their arena or from their shrine. Death and loot rules are shared with Training.");
        snprintf(effect, sizeof(effect), "Arena matches use your death and loot rules. Mission replays keep normal rewards. Solo and cleared-boss checks still apply.");
    } else if (g_sel == kPlayerRow) {
        snprintf(what, sizeof(what), "Player settings: health, player stats and soul-core options.");
        snprintf(effect, sizeof(effect), "Opens independently of Training. Each option states where it applies.");
    } else if (g_sel == kPracticeRow) {
        snprintf(what, sizeof(what), "Training: choose a location, add bosses, and control their moves. Shared player and boss stats also affect spawned Boss Matches.");
        snprintf(effect, sizeof(effect), "Training retries in place when you die. Return to where I was ends the session. Frame meter: Display Overlays. Save manager: Mod menu at title.");
    } else if(g_sel>=kSaveFilesRow&&g_sel<kSaveNamedFirst+savefiles::kMaxSlots){
        snprintf(what,sizeof what,"%s",savefiles::Pending()?"Cancel stops the pending save operation.":!savefiles::Allowed()?"Return to the title screen to manage saves; no game restart needed.":savefiles::Note());
        snprintf(effect,sizeof effect,"%s",g_saveConfirm&&Now()-g_saveConfirmAt<5000?"Press again to confirm. Then close this menu and Quit the game normally.":"Live import refreshes the title now. Switch after Quit waits for normal exit.");
    } else if (g_sel == kAiTabRow) {
        snprintf(what, sizeof(what), "Enemy AI overhaul: one switch for all enemy AI changes and extra spawns.");
        snprintf(effect, sizeof(effect), "Saved in Nioh3Training.ini [AiMaster]. Offline play.");
    } else if (g_sel >= kAiRowFirst && g_sel < kAiRowFirst + kAiRowN) {
        const AiRow& r = kAiRows[g_sel - kAiRowFirst];
        snprintf(what, sizeof(what), "%s", g_aiNote[0] ? g_aiNote : r.what_txt);
        snprintf(effect, sizeof(effect), "%s", r.effect_txt);
    } else if (g_sel == kPatchNotesRow) {
        snprintf(what, sizeof(what), "What changed in each update, in short bullets.");
        snprintf(effect, sizeof(effect), "Reports you sent that an update fixed are marked YOUR report.");
    } else if (g_sel >= kPatchRelFirst && g_sel < kPatchRelFirst + patchnotes::kReleaseN) {
        const patchnotes::Release& rel = patchnotes::kReleases[g_sel - kPatchRelFirst];
        snprintf(what, sizeof(what), "%s", rel.summary);
        snprintf(effect, sizeof(effect), "A: read. Green = a player report it fixed, gold = yours.");
    } else if (g_sel >= kPatchLineFirst && g_sel < kPatchLineFirst + kPatchLineMax) {
        snprintf(what, sizeof(what), "Green * = a player report this update fixed or logs more.");
        snprintf(effect, sizeof(effect), "Gold = a report you sent from this PC. B: back to the list.");
    } else if (g_sel == kUpdatePageRow) {
        snprintf(what, sizeof(what), "Open website and show Nioh3Updater.exe in the game folder.");
        snprintf(effect, sizeof(effect), "Or use the Nioh3 Mod Website shortcut in the game folder.");
    } else if (g_sel == kReverseModsRow) {
        snprintf(what, sizeof(what), "%s", g_reverseNote);
        snprintf(effect, sizeof(effect), "Same as 'Restore Vanilla Game'. Mod stays on until you quit.");
    } else if (g_sel == kReportRow) {
        snprintf(what, sizeof(what), "%s", crashupload::ShareData() ? g_reportNote : "Sending needs 'Share data' ON (top of the first mod menu page). It is off by default.");
        snprintf(effect, sizeof(effect), "A / Enter opens a text box (keyboard, controller key grid or Steam keyboard). A copy stays in Nioh3Reports beside the mod.");
    } else if (g_sel >= kPsRowFirst && g_sel < kPsRowFirst + kPsToggleN) {
        snprintf(what, sizeof(what), "%s", g_psNote[0] ? g_psNote : kPsToggles[g_sel - kPsRowFirst].note);
        snprintf(effect, sizeof(effect), "Frame meter switch; needs Nioh3Training. Training saves it.");
    } else if (g_sel == kPsAllRowsRow || g_sel == kPsAllKeysRow) {
        snprintf(what, sizeof(what), "%s", g_psNote[0] ? g_psNote : g_sel == kPsAllKeysRow ? "Turns the KEY under the meter and all of its entries ON or OFF together. The Key rows below switch single entries."
            : "Turns the frame-meter rows (boss, player, i-frames) ON or OFF together. The rows below keep only some.");
        snprintf(effect, sizeof(effect), "A flips; Left = all OFF, Right = all ON. Needs Nioh3Training. Training saves it.");
    } else if (g_sel == kFrameMeterScaleRow) {
        snprintf(what, sizeof what, "Size of the whole frame meter (Row or Ring): bars, text, rings and key together. 100%% = the normal size.");
        snprintf(effect, sizeof effect, "Left / Right: 50%% .. 150%%. A: back to 100%%. Live. Saved in Training. %s", g_psNote);
    } else if (g_sel == kFrameMeterXRow) {
        snprintf(what, sizeof what, "Where the frame meter sits left to right (centre of the meter, %% of the screen width). Auto = centred.");
        snprintf(effect, sizeof effect, "Left / Right: 5%% steps. A: back to Auto. Live. Saved in Training. %s", g_psNote);
    } else if (g_sel == kFrameMeterYRow) {
        snprintf(what, sizeof what, "Where the frame meter sits top to bottom (top of the meter, %% of the screen height). Auto = just above your health bars.");
        snprintf(effect, sizeof effect, "Left / Right: 5%% steps (0 top .. 90). A: back to Auto. Live. Saved in Training. %s", g_psNote);
    } else if (g_sel == kFrameMeterSizeRow) {
        snprintf(what,sizeof what,"Size of the circular frame meter: Small, Medium or Large.");
        snprintf(effect,sizeof effect,"Small is the compact default. Row layout is unchanged. Saved in Training.");
    } else if (g_sel == kFrameMeterStyleRow) {
        snprintf(what, sizeof(what), "Row bars or separate PLAYER and BOSS rings. Same lanes, colours, Ki marks and legend.");
        snprintf(effect, sizeof(effect), "Left: Row. Right: Ring. A / Enter switches. Saved in Training. %s", g_psNote);
    } else if (g_sel == kFrameMeterRow) {
        snprintf(what, sizeof(what), "%s", g_frameMeterNote);
        snprintf(effect, sizeof(effect), "Frame meter settings live only here (Display Overlays). Training saves it.");
    } else if (g_sel == kShareDataRow) {
        snprintf(what, sizeof(what), "Off by default: nothing is sent. On: crash reports go to the mod's feedback site automatically, and the Report box can send.");
        snprintf(effect, sizeof(effect), "Sends: crash details, game/mod versions and settings, PC specs (CPU, GPU, RAM, OS), fps, recent mod logs and button presses, a random ID. No names, paths or Steam ID.");
    } else if (g_sel == kBossKiDrainRow) {  // #177741 #177749: Game page, not a Training switch
        snprintf(what, sizeof(what), "%s", g_bossKiNote[0] ? g_bossKiNote : "Training bosses lose this much Ki per second. OFF is stock. Applies in Training now. A Boss Match leaves this off.");
        snprintf(effect, sizeof(effect), "Left / Right steps the rate. A leaves it. Saved in Training.");
    } else if (g_sel == kHoldKiBreakRow) {  // #177741 #177749
        snprintf(what, sizeof(what), "%s", g_holdKiNote[0] ? g_holdKiNote : "A Ki-broken Training boss stays broken until this is off. Applies in Training now. A Boss Match leaves this off.");
        snprintf(effect, sizeof(effect), "A switches; Right = ON, Left = OFF. Saved in Training.");
    } else if (g_sel == kPlayerLogRow) {  // human #128100
        snprintf(what, sizeof(what), "%s", g_plogNote[0] ? g_plogNote : "Writes Nioh3PlayerLog.txt in the game folder: your button presses, moves, fps on every line, and a once-a-second game clock line that shows slow motion.");
        snprintf(effect, sizeof(effect), "A switches; Right = ON, Left = OFF. Starts and stops at once. Off by default. Send the file with a report.");
    } else if (g_sel >= kLookRowFirst && g_sel < kLookRowFirst + kLookRowN) {  // #194017
        snprintf(what, sizeof(what), "%s", g_sel == kLookRowFirst + kLookSharp
            ? "Sharpens the game picture (contrast adaptive, like AMD CAS). 0% = off, the game's own picture. The HUD is not sharpened."
            : g_sel == kLookRowFirst
            ? "Color look for the game picture: Vivid, Cinematic, Warm, Cold, or Custom (sliders only). Off is the game's own colors. The HUD is not tinted."
            : "Fine-tunes the chosen filter (or Custom). 0 = the filter as made. Any slider moved with the filter Off turns it on as Custom.");
        snprintf(effect, sizeof(effect), "%s", g_lookNote[0] ? g_lookNote : psoswap::LookArmed() ? "Left / Right changes; A / Enter returns to Off / 0. Saved. Applies in about a second." : "Left / Right changes; A / Enter returns to Off / 0. Saved. The first time it applies after one game restart.");
    } else if (g_sel == kTimeOfDayRow || g_sel == kWeatherRow) {
        snprintf(what, sizeof(what), "%s", g_skyNote[0] ? g_skyNote : g_sel == kTimeOfDayRow
            ? "Set the sky time in 30-minute steps. Stock follows the area's own time."
            : "Choose the sky weather. Stock follows the area's own weather; indoor changes may be subtle.");
        snprintf(effect, sizeof(effect), "Left / Right changes; A / Enter restores Stock. Applies during gameplay, outside loads and cutscenes. Saved.");
    } else if (g_sel == kVrsPageRow) {
        snprintf(what, sizeof(what), "Adjust each Variable Rate Shading value. Each row says if it works now or at the next launch.");
        snprintf(effect, sizeof(effect), "%s", gpuopt::VrsSupport() < 0 ? "This graphics card or driver has no hardware VRS." : "Changes the look. Off by default.");
    } else if (g_sel >= kVrsRowFirst && g_sel < kVrsRowFirst + vrsmenu::kRowN) {
        static const char* const kVrsWhat[vrsmenu::kRowN] = {
            "Off, then 1 (weakest) to 6 (most fps, softest). 1-2 Selective: world surfaces only. 3 whole frame 2x2, characters and effects sharp. 4 the tested World shading. 5 2x2 on everything (Handheld preset). 6 4x4 on everything.",
            "Higher = more fps, softer picture. Medium: world surfaces coarse, characters sharp. High: most fps, characters soften too.",
            "The raw values behind the level. Most players never need these. Changing one can show the level as Custom.",
            "Off, the whole frame coarse (also menus and effects), or Selective: only safe world surfaces.",
            "Selective: which surface shapes may go coarse, by render target count.",
            "Selective: how coarse. 2x2 saves the most. 1x2 and 2x1 keep one direction sharp.",
            "Selective: full rate for models that declare skinning in their vertex data.",
            "Selective: only known world shaders may go coarse. Off lets characters go coarse too.",
            "Whole frame 2x2 or 4x4 keeps see-through draws and screen overlays at full detail (rain, fog, the HUD). On is the tested setting. Off is plain whole-frame shading, which glitters. Selective ignores this.",
            "Off, all surfaces, 2x2, both protections on. Saved when the menu closes."};
        snprintf(what, sizeof(what), "%s", kVrsWhat[g_sel - kVrsRowFirst]);
        if (g_sel == kVrsRowFirst + vrsmenu::kRowStrength) {
            snprintf(effect, sizeof(effect), "%s", vrsmenu::RowEffect(vrsmenu::kRowStrength, g_vrsVals, gpuopt::VrsBootMode(), gpuopt::VrsBootTracking()) == vrsmenu::kLive
                ? "Applies on the next draw, no restart. Saved when the menu closes."
                : "Saved now. Needs one restart (the game started with VRS off or without the glitter guard); after that every step is live.");
        } else
        if (g_sel == kVrsRowFirst + vrsmenu::kRowWide) {
            snprintf(effect, sizeof(effect), "%s", vrsmenu::RowEffect(vrsmenu::kRowWide, g_vrsVals, gpuopt::VrsBootMode(), gpuopt::VrsBootTracking()) == vrsmenu::kLive
                ? "Applies on the next draw. Saved when the menu closes. Needs Shading mode Whole frame 2x2 or 4x4."
                : "Saved now. Needs one restart with Shading mode Whole frame, so the draw classes are learned at startup.");
        } else
        snprintf(effect, sizeof(effect), "%s", !gpuopt::VrsBootMode()
            ? "The game started with this off: it is saved now and needs one restart. After that all rows work live."
            : gpuopt::VrsBootTracking() ? "Applies on the next draw, no restart. Saved when the menu closes."
            : "The game started in Whole frame: Selective and its rows need one restart. Off and Whole frame work live.");
    } else if (g_sel == kLockOnCamRow) {
        if (!CamProbeLoaded()) {
            snprintf(what, sizeof(what), "Nioh3CamKiProbe.asi is not loaded, so this camera row cannot move the camera.");
            snprintf(effect, sizeof(effect), "The mod package should include Nioh3CamKiProbe.asi next to Nioh3.exe.");
        } else {
            snprintf(what, sizeof(what), "How much lock-on moves the camera. 100%% is the game. 0%% leaves the camera where it is. A returns to 100%%.");
            snprintf(effect, sizeof(effect), "%s", g_camNote[0] ? g_camNote : "Steps of 10. Saved. The running game picks it up within 2 s.");
        }
    } else if (g_sel == kCamMarginRow) {  // TASK #194554
        snprintf(what, sizeof(what), "How close the moved camera (Right / Up offset) may get to floors and walls. Lower = closer, 0 = right up to them. 15 is the default.");
        snprintf(effect, sizeof(effect), "%s", g_camNote[0] ? g_camNote : "Steps of 5. A returns to 15. Saved. The running game picks it up within 2 s.");
    } else if (g_sel == kCamYawRow || g_sel == kCamPitchRow) {
        if (!CamProbeLoaded()) {
            snprintf(what, sizeof(what), "Nioh3CamKiProbe.asi is not loaded, so this camera row cannot move the camera.");
            snprintf(effect, sizeof(effect), "The mod package should include Nioh3CamKiProbe.asi next to Nioh3.exe.");
        } else {
            snprintf(what, sizeof(what), "Turns the camera around what you look at. 0 degrees is today's camera. A returns to 0.");
            snprintf(effect, sizeof(effect), "%s", g_camNote[0] ? g_camNote : "Steps of 5 degrees. Saved. The running game picks it up within 2 s.");
        }
    } else if (g_sel >= kCamRowFirst && g_sel < kCamRowFirst + kCamRowN) {
        if (g_sel != kCamRowFirst + kCamReset && !CamProbeLoaded()) {
            snprintf(what, sizeof(what), "Nioh3CamKiProbe.asi is not loaded, so this camera row cannot move the camera.");
            snprintf(effect, sizeof(effect), "The mod package should include Nioh3CamKiProbe.asi next to Nioh3.exe.");
        } else {
            snprintf(what, sizeof(what), "Left / Right adjusts the selected axis; A / Enter resets it. Zero uses the game camera. Return to default resets the camera rows.");
            snprintf(effect, sizeof(effect), "%s", g_camNote[0] ? g_camNote : "Steps: position 20, distance 60, lens 5 degrees. Left = closer / narrower; right = farther / wider.");
        }
    } else if (g_sel == kKiWindowRow) {
        snprintf(what, sizeof(what), "%s", g_kiWindowNote);
        snprintf(effect, sizeof(effect), "Off by default: only the perfect Ki Pulse frames (teal) show. On adds the rest of the window in dark blue. Training saves it.");
    } else if (!g_cfg.layout && g_sel >= kPageRow && g_sel < kBackRow) {
        const int pg = g_sel - kPageRow;
        const char* w = pg == pDisplay ? "Display: overlays, FPS, time of day, weather and loading-screen auto-click."
            : pg == pCamera ? "Camera settings: position, distance, lens, lock-on strength, rotate, tilt, and return to the native camera."
            : pg == pSettings ? "Optimizations: a preset at the top, then CPU, GPU, Game and Frame Gen."
            : pg == pOvController ? "Controller overlay: on/off, position, size, opacity, pressed colour, button style."
            : pg == pOvFrameMeter ? "Frame meter: the meter, Ki window, player and i-frame lanes, readout and every colour-key group."
            : pg == pOvInput ? "Input display: the vertical input history, its side and row count."
            : pg == pOvHud ? "Game HUD: hide the whole gameplay HUD with the master row, or hide health / Ki, style crest, stance, shortcuts, guardian, amrita, money, boss bar, minimap, enemy health bars and lock-on one by one."
            : pg == pOvFps ? "FPS counter, frame time, game speed, position and size, timing diagnostics."
            : pg == pSCpu ? "CPU fixes and experiments, thread scheduling." : pg == pSGpu ? "GPU fixes, experiments and the look-changing Extra performance rows."
            : pg == pSGame ? "Frame pacing, latency, job-thread limits and other next-launch game settings." : pg == pFrameGen ? "Frame-gen presenter fixes." : "";
        snprintf(what, sizeof(what), "%s", w);
        snprintf(effect, sizeof(effect), "A / Enter opens this page.");
    } else if (g_sel >= kSettingRow && g_sel < kSettingRow + kConfigN) {
        const int index = g_sel - kSettingRow;
        const auto& d = kConfigSettings[index];
        snprintf(what, sizeof(what), "[%s] %s: %s", d.section, d.key, d.help);
        snprintf(effect, sizeof(effect), "%s", d.kind == setting_ui::Kind::Manual ? "Shown for coverage. No controller editor; this row cannot change it."
            : index == g_configReplyRow ? g_configReply : d.apply == setting_ui::Apply::NextLaunch ? "Startup preference only. A / Left / Right edits; Save to ini, then restart."
            : "Requested value; applies through the existing setter if installed. No enablement until you edit it.");
    }
    if (g_sel < kCount && !Available(g_sel)) {
        if ((g_sel == kL1 && g_host.l1 == FixState::WineSkipped) || (g_sel == kF1 && g_host.f1 == FixState::WineSkipped))
            snprintf(what, sizeof(what), "Off on Linux/Proton. Turn on '%s on Proton' below, save, and restart.", g_sel == kL1 ? "L1" : "F1");
        else
            snprintf(what, sizeof(what), "%s", NaText(g_sel));
        effect[0] = 0;
    }
    addT("", cWhite, true);
    if(g_pages.page==pSaveFiles)addT("Choose save data  ([x] = in use)",cCyan);
    if(g_pages.page==pSaveActions&&!g_saveName.empty())addT(g_saveName.c_str(),cCyan);
    {char st[96];const int pr=savefiles::Progress(st,sizeof st);if(pr>=0){char bar[48];int f=pr*20/100;for(int i=0;i<20;++i)bar[i]=i<f?'#':'-';bar[20]=0;char ln[128];snprintf(ln,sizeof ln,"Switching save: [%s] %d%%",bar,pr);addT(ln,cGreen);addT(st,cCyan);}}
    if(savefiles::Pending()){addT(savefiles::Note(),cCyan);addT(savefiles::LivePending()?"Applies live: the title reloads on its own, no quit needed.":savefiles::Native()?"Runs now at the title; no quit needed.":"Applies after you quit the game.",cWhite);}
    {  // TASK #193290: the help used to be one row each, cut at 58 columns ('..'); word-wrap it instead (what <= 4 rows,
       // effect <= 3 rows, '..' only when even that is too short). 25 rows at 800p and 1080p still leave >= 6 body rows.
        char hl[4][helpwrap::kLineCap];
        int hn = helpwrap::Wrap(what, 58, 4, hl);
        for (int i = 0; i < hn; ++i) addT(hl[i], cWhite);
        if (!hn) addT(" ", cWhite);
        hn = helpwrap::Wrap(effect, 58, 3, hl);
        for (int i = 0; i < hn; ++i) addT(hl[i], cGray);
        if (!hn) addT(" ", cGray);
    }
    if (g_sel == kFg) {  // the row stays while FG is selected, so the panel does not jump when the reason changes
        const char* why = osd::FgReason(osd::FrameGen());
        addT(why ? why : " ", cOrange);
    }
    if (g_pages.page == pOvController) {  // UO #8: controller status card (which pad, does the game get XInput, stick drift)
        static padcard::Card card;
        static ULONGLONG nextEnum = 0;
        if (t >= nextEnum) { nextEnum = t + 2000; card.nHid = EnumPads(card.hid, 8); }
        padcard::Step(card, t);
        char c1[112], c2[112];
        padcard::Format(card, t, menu_style::g_btnStyle, c1, sizeof c1, c2, sizeof c2);
        addT(c1, cCyan);
        addT(c2, strstr(c2, "drift") && !strstr(c2, "no drift") ? cOrange : cCyan);
    }
    if (paddebug::g_on && (g_pages.page == pOvInput || g_sel == PadDebugSettingRow())) {  // #98294: pDiagnostics had no route; Input display page (layout 0) or the selected row (any layout). #97485: raw pad as the mod sees it + who hides it from the game
        static int (*formBlock)() = nullptr;
        static ULONGLONG nextLook = 0;
        if (!formBlock && t >= nextLook) {
            nextLook = t + 2000;
            if (HMODULE m = GetModuleHandleW(L"Nioh3BossRematch.asi"))
                formBlock = reinterpret_cast<int (*)()>(GetProcAddress(m, "Nioh3BossRematch_PadBlockActive"));
        }
        char l1[96], l2[96];
        paddebug::Format(paddebug::Read(), t, formBlock ? formBlock() : -1, l1, sizeof(l1), l2, sizeof(l2));
        addT(l1, cCyan);
        addT(l2, cCyan);
    }
    char stats[200];
    const Rates& r = g_rates;
    if (r.rW3 < 0) snprintf(stats, sizeof(stats), "Stats/s: measuring...");
    else
        snprintf(stats, sizeof(stats), "Stats/s: W3 %.0f  L1 %.0f  F1 %.0f  WK kept %.0f skipped %.0f", r.rW3, r.rL1, r.rFg,
                 r.rKk, r.rKs);
    addT(stats, cGray);
    bool anyExp = false;
    for (const ExpFix& x : g_host.exp) anyExp |= x.applied;
    if (anyExp && r.rW3 >= 0) {
        char fpc[16];
        if (r.fpcPct >= 0) snprintf(fpc, sizeof(fpc), "%.0f%%", r.fpcPct);
        else snprintf(fpc, sizeof(fpc), "-");
        snprintf(stats, sizeof(stats), "Exp/s: W6 %.0f x %.0fus  GF %.0f x %.0fus  PP skip %.0f  FPC hit %s  M1 %.0f  X1 %.0f  E1 %.0f  WG skip %.0f  DS %.0f",
                 r.rW6, r.w6Us, r.rGf, r.gfUs, r.rPps, fpc, r.rM1, r.rX1, r.rE1, r.rWg, r.rDs);
        addT(stats, cGray);
    }
    if (gpuopt::GetState() != gpuopt::State::Off && g_host.gpuStatus) {
        char gs[120];
        g_host.gpuStatus(gs, sizeof(gs));
        char line[160];
        snprintf(line, sizeof(line), "GPU: %s", gs);
        addT(line, cGray);
    }
    if (g_host.gpStatus) {  // GP profiler (1.7.0): GPU frame time and the top 5 passes
        char gs[200];
        g_host.gpStatus(gs, sizeof(gs));
        if (gs[0]) {
            char line[240];
            snprintf(line, sizeof(line), "GP: %s", gs);
            addT(line, cCyan);
        }
    }
    // footer / save status; UO #9: the two prompt rows are pad badges or key caps, by InputModality() (no toggle)
    const bool keyMode = InputModality() == MOD_KEY;
    const LONG ss = g_saveState;
    if (ss >= 2 && !g_saveShownAt) g_saveShownAt = t;
    if (holdNote[0]) addT(holdNote, cGold);
    else if (ss == 1) addT("Saving to Nioh3EngineFix.ini...", cYellow);
    else if (ss >= 2 && t - g_saveShownAt < 4000) {
        char b[96];
        if (ss == 2) snprintf(b, sizeof(b), "Saved to Nioh3EngineFix.ini");
        else snprintf(b, sizeof(b), "Save FAILED (error %ld) - see the log", (long)g_saveErr);
        addT(b, ss == 2 ? cGreen : cOrange);
    } else if (keyMode) {
        addT("\x01K", cDim);  // UO #9 key caps: Arrows / Enter / Esc
    } else {
        addT(g_cfg.layout && g_pages.depth ? "\x01P" : "\x01p", cDim);  // #13537: drawn as button badges (drawRow)
    }
    addT(keyMode ? "\x01k" : "\x01T", cDim);  // #44232: LB / RB tabs + View first page, every page (keyboard: PgUp PgDn + menu key)

    // #38102/#38134: every flat page is the same fixed right-side panel as the hosted pages (58 columns, 0.66 H high); long rows are clipped
    constexpr size_t cols = 58, valueCol = 34;
    // #155516: a value longer than the value column starts left of it when the label leaves room, so a short label
    // ("Preset (XPRE)") keeps 'Restart needed: Handheld max fps' whole; clip and drawRow share this start column.
    auto valueStart = [&](const Row& rw) -> size_t {
        const size_t lc = strlen(rw.label) + (rw.tech[0] ? 1 + strlen(rw.tech) : 0), vl = strlen(rw.value);
        return std::max(lc + 2, std::min(valueCol, vl < cols ? cols - vl : (size_t)0));
    };
    auto clip = [&](Row& rw, bool isHead) {
        if (rw.label[0] == '') return;
        auto cut = [](char* sx, size_t lim) { if (strlen(sx) > lim) { if (lim >= 3) memcpy(sx + lim - 2, "..", 3); else sx[lim] = 0; } };
        const size_t tl = rw.tech[0] ? 1 + strlen(rw.tech) : 0;
        if (!isHead && rw.value[0]) {
            cut(rw.label, valueCol > tl + 4 ? valueCol - 2 - tl : 4);
            const size_t vs = valueStart(rw);
            cut(rw.value, vs < cols ? cols - vs : 0);
        } else cut(rw.label, cols - tl);
    };
    for (int i = 0; i < nb; ++i) clip(body[i], false);
    for (int i = 0; i < nt; ++i) clip(tail[i], false);
    const float sc = PanelScale(W, H);
    const int totalRows = std::max(8, (int)std::floor((0.66f * (float)H - 12 * sc) / ((osd::kGlyphH + 2) * sc)));
    const int avail = std::max(3, totalRows - 2 - nt);  // head + the #44353 tab bar row
    int first = 0, shown = nb;
    char scrollNote[40] = "";
    if (nb > avail) {  // scroll window: keep the selected row visible with one row of context above and below
        static int scroll = 0;
        shown = avail;
        const int row = selRow < 0 ? 0 : selRow;
        if (row - 1 < scroll) scroll = std::max(0, row - 1);
        if (row + 2 > scroll + shown) scroll = row + 2 - shown;
        scroll = std::clamp(scroll, 0, nb - shown);
        first = scroll;
        snprintf(scrollNote, sizeof(scrollNote), "rows %d-%d of %d", first + 1, first + shown, nb);
    }
    if (scrollNote[0] || g_dirty) {
        char tv[64];
        snprintf(tv, sizeof(tv), "%s%s%s", g_dirty ? "unsaved changes" : "", g_dirty && scrollNote[0] ? "  " : "", scrollNote);
        snprintf(head.value, sizeof(head.value), "%s", tv);
    }
    const int n = totalRows;
    const float lineH = (osd::kGlyphH + 2) * sc, pad = 6 * sc, cw = osd::kGlyphW * sc;
    const float w = (float)cols * cw + 2 * pad + cw, h = n * lineH + 2 * pad;
    const float x0 = std::floor((float)W - w - 12.0f), y0 = 12.0f;
    // #13257 look: shared menu_style panel (gold top line, outline), title bar, selection bar with stripe, gold section headers
    // with a rule, ON / OFF pills, dimmed footer band. Layout (columns, rows, scale) is unchanged.
    namespace ms = menu_style;
    const float fa = ms::OpenFade(t);
    ms::Panel(x0, y0, w, h, sc, ms::kPanelBg, fa);
    ms::PanelBand(x0, y0, w, h, sc, 2 * sc, pad + lineH - 2 * sc, sc, ms::Fade(ms::kTitleBg, fa));
    int line = 0;
    auto drawRow = [&](const Row& rw, bool isHead) {
        const float y = y0 + pad + line * lineH;
        if (rw.label[0] == '\x01') {  // #13537 control prompts: pad (P = back, p = close) or keyboard (K), badges + labels
            const float right = x0 + w - pad;
            if (rw.label[1] == 'K' || rw.label[1] == 'k') {  // UO #9: keyboard modality, key caps instead of pad badges
                ms::HintItem keys[3];
                const int k = ms::KeyPrompts(rw.label[1] == 'K' ? 0 : 1, g_cfg.vk ? g_cfg.keyName : nullptr, keys);
                ms::HintRow(x0 + pad, y, right, keys, k, cw, lineH, sc, fa);
            } else if (rw.label[1] == 'T') {  // #44232: shoulder caps follow ButtonStyle (LB RB / L1 R1)
                const ms::HintItem kTabs[] = {{"LB RB", "Switch tab"}, {ms::PadWord("View", "Create", "Minus"), "First page"}};
                ms::HintRow(x0 + pad, y, right, kTabs, 2, cw, lineH, sc, fa);
            } else {
                const ms::HintItem kPad[] = {{"A", "Select"}, {"B", rw.label[1] == 'P' ? "Back" : "Close"}, {"Y", "Close"}, {"UD", "Move"}, {"LR", "Change"}};
                ms::HintRow(x0 + pad, y, right, kPad, 5, cw, lineH, sc, fa);
            }
            ++line;
            return;
        }
        if (rw.sel) ms::SelectBar(x0 + sc, y - sc, w - 2 * sc, lineH, sc, fa);
        if (rw.rule && line > 0) ms::Divider(x0 + pad, y + lineH / 2, w - 2 * pad, sc, fa);
        const bool section = !isHead && !rw.value[0] && !rw.tech[0] && rw.lc == cCyan && rw.label[0] && rw.label[0] != ' ' && rw.label[0] != '>';
        const bool marked = !isHead && (rw.label[0] == '>' || rw.label[0] == ' ') && rw.label[1] == ' ';  // "> " / "  " row marker
        const char* label = marked ? rw.label + 2 : rw.label;
        float lx = x0 + pad + (marked ? 2 * cw : 0);
        if (label[0]) osd::DrawText(lx, y, label, ms::Fade(isHead ? ms::kTitleText : section ? ms::kAccent : rw.lc, fa), sc);
        lx += (float)strlen(label) * cw;
        if (section) ms::Divider(lx + cw, y + lineH / 2 - sc, x0 + w - pad - lx - cw, sc, fa);
        if (rw.tech[0]) osd::DrawText(lx + cw, y, rw.tech, ms::Fade(rw.sel ? cGray : cDim, fa), sc);
        if (rw.value[0]) {
            const float vx = isHead ? x0 + w - pad - (float)strlen(rw.value) * cw : x0 + pad + (float)valueStart(rw) * cw;
            uint32_t bg, fg;
            char tok[8] = {};
            const size_t tl = strcspn(rw.value, " ");
            if (tl < sizeof tok) memcpy(tok, rw.value, tl);
            const char* pt = ms::PillText(tok);  // human #44361: ON / OFF drawn as [ON] / [OFF]
            const uint32_t vcol = rw.vc == cGreen ? cGray : rw.vc;  // human #44361: no green text for ON values (the [ON] pill says it)
            if (!isHead && tok[0] && ms::PillColors(pt, bg, fg)) {  // "ON", "OFF  * restart", "ON  (ini)": pill + the rest as text
                ms::Pill(vx, y, pt, bg, rw.lc == cDim ? cDim : fg, cw, lineH, sc, fa);
                if (rw.value[tl]) osd::DrawText(vx + (float)(strlen(pt) + 1) * cw, y, rw.value + tl + 1, ms::Fade(vcol, fa), sc);
            } else if (!isHead && rw.value[0] && strchr("ABXY", rw.value[0]) &&
                       (!rw.value[1] || (rw.value[1] == ':' && rw.value[2] == ' '))) {
                // Use the existing active-controller badge, including PlayStation symbols.
                char key[2] = {rw.value[0], 0};
                const char* text = rw.value[1] ? rw.value + 3 : "";
                // UO #9 / #105956: under the keyboard every face-button hint is a key cap (A Enter, B Esc, Y menu key); X has none
                const char* cap = keyMode ? ms::RowKeyCap(key[0], g_cfg.vk ? g_cfg.keyName : nullptr) : key;
                if (cap) ms::Hint(vx, y, cap, text, cw, lineH, sc, fa);
                else if (text[0]) osd::DrawText(vx, y, text, ms::Fade(vcol, fa), sc);
            } else osd::DrawText(vx, y, rw.value, ms::Fade(vcol, fa), sc);
        }
        ++line;
    };
    if (nt >= 2) {  // the two control lines at the bottom (pad + tabs, or the UO #9 key caps) sit in a darker footer band
        const float fy = y0 + pad + (float)(n - 2) * lineH - 2 * sc;
        ms::PanelBand(x0, y0, w, h, sc, fy - y0, y0 + h - fy - sc, sc, ms::Fade(ms::kFooterBg, fa));
    }
    drawRow(head, true);
    DrawTabBar(x0 + pad, y0 + pad + (float)line * lineH, (int)cols, cw, lineH, sc, fa);  // #44353: tabs under the title, every page
    ++line;
    for (int i = 0; i < shown; ++i) drawRow(body[first + i], false);
    line = n - nt;
    for (int i = 0; i < nt; ++i) drawRow(tail[i], false);
    return sc;
}

void Fail(const char* where, DWORD code) {
    InterlockedExchange(&g_disabled, 1);
    InterlockedExchange(&g_open, 0);
    SyncFreeze();
    MLOG("exception %08lX in %s - mod menu disabled for this session (the game and the fixes are unaffected)", code, where);
}

bool ParseHold(const wchar_t* s, uint32_t& mask, char* name, size_t nameLen) {
    mask = 0;
    name[0] = 0;
    if (!_wcsicmp(s, L"None") || !s[0]) return true;
    std::wstring all(s);
    size_t p = 0;
    while (p <= all.size()) {
        size_t e = all.find(L'+', p);
        if (e == std::wstring::npos) e = all.size();
        std::wstring tok = all.substr(p, e - p);
        while (!tok.empty() && tok.front() == L' ') tok.erase(tok.begin());
        while (!tok.empty() && tok.back() == L' ') tok.pop_back();
        struct B {
            const wchar_t* n;
            uint16_t bit;
            const char* show;
        };
        static const B kB[] = {{L"Start", XINPUT_GAMEPAD_START, "Start"}, {L"Menu", XINPUT_GAMEPAD_START, "Start"},
                               {L"Options", XINPUT_GAMEPAD_START, "Start"}, {L"Back", XINPUT_GAMEPAD_BACK, "View"},
                               {L"View", XINPUT_GAMEPAD_BACK, "View"},     {L"Select", XINPUT_GAMEPAD_BACK, "View"},
                               {L"L3", XINPUT_GAMEPAD_LEFT_THUMB, "L3"},   {L"R3", XINPUT_GAMEPAD_RIGHT_THUMB, "R3"},
                               {L"LB", XINPUT_GAMEPAD_LEFT_SHOULDER, "LB"}, {L"RB", XINPUT_GAMEPAD_RIGHT_SHOULDER, "RB"}};
        bool found = false;
        for (const B& b : kB)
            if (!_wcsicmp(tok.c_str(), b.n)) {
                if (!(mask & b.bit)) {
                    if (name[0]) strncat_s(name, nameLen, "+", _TRUNCATE);
                    strncat_s(name, nameLen, b.show, _TRUNCATE);
                }
                mask |= b.bit;
                found = true;
            }
        if (!found) return false;
        p = e + 1;
    }
    return mask != 0;
}

}  // namespace

// HV log (#165609): the connected HID joysticks / gamepads, for the Worker's haptics stats line (same list as UO #10 / #8).
int ConnectedPads(uint16_t* vid, uint16_t* pid, int cap) {
    padcard::PadId pads[16];
    const int n = EnumPads(pads, std::min(cap, 16));
    for (int i = 0; i < n; ++i) { vid[i] = pads[i].vid; pid[i] = pads[i].pid; }
    return n;
}

// Menu panel scale. The FPS counter uses osd::CounterScale ([Overlay] Scale), not this.
float PanelScale(unsigned W, unsigned H) {
    return std::max(0.5f, std::min(AutoScale(H) * 0.75f, ((float)W * 0.46f - 16.f) / ((float)(58 + 3) * osd::kGlyphW)));
}

// ---- public ------------------------------------------------------------------------------------------------------------------
void Configure(const Host& h) {
    g_host = h;
    g_log = h.log;
    g_ini = h.iniPath ? h.iniPath : L"";
    savefiles::Configure(h.base,h.knownBuild,g_ini.c_str(),h.log);
    g_host.iniPath = nullptr;  // not kept (g_ini owns the copy)
    {
        vrsmenu::Values v;
        v.mode = (int)GetPrivateProfileIntW(L"Perf", L"VrsCeiling", 0, g_ini.c_str());
        v.layouts = (int)GetPrivateProfileIntW(L"Perf", L"VrsLayouts", 7, g_ini.c_str());
        v.rate = (int)GetPrivateProfileIntW(L"Perf", L"VrsRate", 0, g_ini.c_str());
        v.skip = GetPrivateProfileIntW(L"Perf", L"VrsSkipSkinned", 1, g_ini.c_str()) != 0;
        v.keep = GetPrivateProfileIntW(L"Perf", L"VrsKeepCharacters", 1, g_ini.c_str()) != 0;
        v.wide = (int)GetPrivateProfileIntW(L"Perf", L"VrsWideExclude", 0, g_ini.c_str());
        // #150301/#897: Handheld presets (6/7/8) turn World shading (VRS 70) on at boot (gpuopt.cpp); show and save the same state
        const bool fromPreset = v.mode == 0 &&
            extraperf::PresetWantsWorldShading((int)GetPrivateProfileIntW(L"ExtraPerf", L"Preset", 0, g_ini.c_str()));
        if (fromPreset) { v = vrsmenu::Values{}; v.mode = 1; v.wide = extraperf::kHandheldVrsWide; }
        g_vrsVals = vrsmenu::Clamped(v);
        g_vrsEdited = fromPreset;  // a menu save writes Preset = 0 + explicit keys, so World shading must be written too
        g_vrsPresetOn = false;  // #150469: SaveValues (not the glitter-guard On switch) so the every-draw mask is saved
    }
    g_bootVrs = g_vrsVals.mode != 0;
    g_selectedEpPreset = -1;
    g_bootWorkerCap = h.workerCap;
    g_bootP12 = h.p12;
    g_bootL1Wine = h.l1OnWine;
    g_bootFgWine = h.fgOnWine;
    g_bootFwp = h.fwp;
    g_bootFgQueue = h.fgQueue;
    for (int e = 0; e < kNumExp; ++e) g_expIni[e] = h.exp[e].enable ? (*h.exp[e].enable ? 1 : 0) : h.exp[e].ini;
    for (int e = 0; e < kNumExp; ++e) {
        g_expIni0[e] = g_expIni[e];
        g_expAuto[e] = patchdef::PatchIniInt(kExpIniKey[e], 0, g_ini.c_str()) < 0;
    }
    g_r1Auto = (int)patchdef::PatchIniInt(L"R1", 0, g_ini.c_str()) < 0;
    g_r1AutoOn = h.r1Timeout && *h.r1Timeout ? 1 : 0;
    g_l1WineAuto = (int)patchdef::PatchIniInt(L"L1OnWine", 0, g_ini.c_str()) < 0;
    g_l1WineAutoVal = h.l1OnWine;
    g_fgWineAuto = (int)patchdef::PatchIniInt(L"FGOnWine", 0, g_ini.c_str()) < 0;
    g_fgWineAutoVal = h.fgOnWine;
    g_latBoot = osd::Overlay().maxLatency;
    const wchar_t* f = g_ini.c_str();
    g_configValues.Load(kConfigSettings, f);
    g_cfg.enabled = (int)GetPrivateProfileIntW(L"Menu", L"Enabled", 1, f);
    if (g_cfg.enabled) StartRematchHostResolver();
    g_cfg.layout = GetPrivateProfileIntW(L"Menu", L"Layout", 0, f) != 0;  // 0 = Settings holds the two pages; 1 = older grouped folders
    wchar_t b[96] = {};
    GetPrivateProfileStringW(L"Menu", L"Key", L"F10", b, 96, f);
    g_cfg.vk = 0;
    g_cfg.dik = 0;
    snprintf(g_cfg.keyName, sizeof(g_cfg.keyName), "None");
    if (_wcsicmp(b, L"None") != 0) {
        bool ok = false;
        for (const KeyDef& k : kKeys) {
            wchar_t wn[16];
            swprintf(wn, 16, L"%hs", k.name);
            if (!_wcsicmp(b, wn)) {
                g_cfg.vk = k.vk;
                g_cfg.dik = k.dik;
                snprintf(g_cfg.keyName, sizeof(g_cfg.keyName), "%s", k.name);
                ok = true;
            }
        }
        if (!ok) {
            MLOG("[Menu] Key=%ls is not one of F1..F12, Insert, Home, End, PageUp, PageDown, Pause, ScrollLock, None - using F10", b);
            g_cfg.vk = VK_F10;
            g_cfg.dik = 0x44;
            snprintf(g_cfg.keyName, sizeof(g_cfg.keyName), "F10");
        }
    }
    GetPrivateProfileStringW(L"Menu", L"HoldButton", L"Start", b, 96, f);
    if (!ParseHold(b, g_cfg.holdMask, g_cfg.holdName, sizeof(g_cfg.holdName))) {
        MLOG("[Menu] HoldButton=%ls not understood (use Start, Back/View, L3, R3, LB, RB, combos like L3+R3, or None) - using Start", b);
        g_cfg.holdMask = XINPUT_GAMEPAD_START;
        snprintf(g_cfg.holdName, sizeof(g_cfg.holdName), "Start");
    }
    GetPrivateProfileStringW(L"Menu", L"Gesture", L"TripleTap", b, 96, f);
    g_cfg.gesture = (_wcsicmp(b, L"Hold") == 0) ? 0 : 1;
    g_cfg.tapWindowMs = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"TapWindowMs", 900, f), 300, 3000);
    g_cfg.tapGapMs = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"TapGapMs", 300, f), 100, 600);
    g_cfg.swallowTaps = (int)GetPrivateProfileIntW(L"Menu", L"SwallowTaps", 1, f);
    GetPrivateProfileStringW(L"Menu", L"HoldSeconds", L"5", b, 96, f);
    g_cfg.holdMs = (int)std::lround(std::clamp(_wtof(b), 0.0, 30.0) * 1000.0);
    if (g_cfg.holdMs > 0 && g_cfg.holdMs < 500) g_cfg.holdMs = 500;
    if (btnstyle_migrate::Run(f)) MLOG("[Menu] ButtonStyle Xbox -> Auto (one-time migration, ButtonStyleMigrated=1)");  // #106253
    GetPrivateProfileStringW(L"Menu", L"ButtonStyle", L"Auto", b, 96, f);
    {
        char a[16] = {};
        WideCharToMultiByte(CP_UTF8, 0, b, -1, a, sizeof a, nullptr, nullptr);
        a[sizeof a - 1] = 0;
        g_btnStyleIni = pad_family::ParseStyle(a);  // UO #10: Auto (detected on the first frame / menu open) or an override
        menu_style::g_btnStyle = g_btnStyleIni >= 0 ? g_btnStyleIni : 0;
        InterlockedExchange(&g_btnStyleChecked, 0);
    }
    padviz::g_on = GetPrivateProfileIntW(L"Menu", L"ControllerDisplay", 0, f) ? 1 : 0;
    GetPrivateProfileStringW(L"Menu", L"ControllerDisplaySize", L"1.0", b, 96, f);
    padviz::g_size100 = std::clamp((int)std::lround(_wtof(b) * 100.0), 50, 400);
    padviz::g_posX = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"ControllerDisplayX", 0, f), -100, 100);
    padviz::g_posY = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"ControllerDisplayY", 0, f), -100, 100);
    GetPrivateProfileStringW(L"Menu", L"ControllerDisplayPressColor", L"White", b, 96, f);
    { char nb[96]; WideCharToMultiByte(CP_UTF8, 0, b, -1, nb, sizeof(nb), nullptr, nullptr); padviz::g_pressRGB = padviz::PressColor(nb); }
    inputhist::g_on = GetPrivateProfileIntW(L"Menu", L"InputDisplay", 0, f) ? 1 : 0;
    inputhist::g_cache = GetPrivateProfileIntW(L"Perf", L"InputHistCache", 1, f) ? 1 : 0;  // #189943
    paddebug::g_on = GetPrivateProfileIntW(L"Menu", L"PadDebug", 0, f) ? 1 : 0;  // #97485 read-only pad debug row (Input display page)
    hudhide::g_want = GetPrivateProfileIntW(L"Menu", L"HideGameHud", 0, f) ? 1 : 0;
    for (int i = 0; i < hudhide::kElemN; ++i) {  // #44877 per-element HUD hide
        wchar_t wk[64]; MultiByteToWideChar(CP_UTF8, 0, hudhide::kElems[i].key, -1, wk, 64);
        hudhide::g_elemOn[i] = GetPrivateProfileIntW(L"Menu", wk, 0, f) ? 1 : 0;
    }
    GetPrivateProfileStringW(L"Menu", L"HideHudIds", L"", b, 96, f);
    { char nb[96]; WideCharToMultiByte(CP_UTF8, 0, b, -1, nb, sizeof(nb), nullptr, nullptr); hudhide::ParseIds(nb); }
    GetPrivateProfileStringW(L"Menu", L"InputDisplaySide", L"Left", b, 96, f);
    inputhist::g_side = !_wcsicmp(b, L"Right") ? 1 : 0;
    inputhist::g_rows = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"InputDisplayRows", 20, f), inputhist::kMinRows, inputhist::kMaxRows);
    GetPrivateProfileStringW(L"Menu", L"ControllerDisplayOpacity", L"0.45", b, 96, f);
    padviz::g_opacity100 = std::clamp((int)std::lround(_wtof(b) * 100.0), 20, 100);
    GetPrivateProfileStringW(L"Menu", L"Scale", L"0", b, 96, f);
    g_cfg.scale = (float)std::clamp(_wtof(b), 0.0, 8.0);
    if (g_cfg.scale > 0 && g_cfg.scale < 0.5f) g_cfg.scale = 0.5f;
    g_cfg.pauseHint = (int)GetPrivateProfileIntW(L"Menu", L"PauseHint", 2, f);
    g_cfg.freezeGame = GetPrivateProfileIntW(L"Menu", L"FreezeGame", 1, f) != 0;
    g_cfg.gmRepeat = GetPrivateProfileIntW(L"Menu", L"GameMenuRepeat", 1, f) ? 1 : 0;  // #137071
    g_cfg.ovMenuHide = GetPrivateProfileIntW(L"Menu", L"HideOverlaysInGameMenus", 1, f) ? 1 : 0;  // human #156704
    GetPrivateProfileStringW(L"Menu", L"GameMenuRepeatSpeed", L"Normal", b, 96, f);
    g_cfg.gmRepeatSpeed = !_wcsicmp(b, L"Slow") ? 0 : !_wcsicmp(b, L"Fast") ? 2 : 1;
    GetPrivateProfileStringW(L"Menu", L"PauseHintSource", L"Both", b, 96, f);
    g_cfg.pauseSrc = !_wcsicmp(b, L"Menu") ? 0 : !_wcsicmp(b, L"StopFlags") ? 1 : 2;
    GetPrivateProfileStringW(L"Menu", L"KeyTripleTap", L"Escape", b, 96, f);
    g_cfg.escDik = (!_wcsicmp(b, L"None") || !b[0]) ? 0 : 0x01;
    if (g_cfg.escDik && _wcsicmp(b, L"Escape") != 0 && _wcsicmp(b, L"Esc") != 0) {
        MLOG("[Menu] KeyTripleTap=%ls not understood (use Escape or None) - using Escape", b);
    }
    g_menuSigOk = g_host.knownBuild && g_host.base && BytesAt(kRvaMenuA, kMenuABytes, sizeof(kMenuABytes)) &&
                  BytesAt(kRvaMenuB, kMenuBBytes, sizeof(kMenuBBytes));
    g_ctlSigOk = g_host.knownBuild && g_host.base && BytesAt(kRvaCtlOffWrap, kCtlOffWrap, sizeof(kCtlOffWrap));
    g_blkProbeOk = g_host.knownBuild && g_host.base && InitInputBlockProbe();
    MLOG("game input-block list (3AA368 / 9EA884 / 438617): %s", g_blkProbeOk ? "bytes verified" : "not available");
    if (g_host.knownBuild && g_host.base) {  // #163749: the bytes differ (not an unknown build) -> that signal stays off
        if (!g_menuSigOk) PSkip_Off("EngineFix", "game menu signal", "PauseHintSource");
        if (!g_ctlSigOk) PSkip_Off("EngineFix", "game control-off signal", nullptr);
    }
    MLOG("game control-off signal (45BBD58 via 23AB184): %s", g_ctlSigOk ? "bytes verified" : "not available");
    MLOG("game menu signal (5A37D4 / D63C0): %s; pause hint source %s", g_menuSigOk ? "bytes verified" : "not available (stop flags only)",
         g_cfg.pauseSrc == 0 ? "Menu" : g_cfg.pauseSrc == 1 ? "StopFlags" : "Both");
    GetPrivateProfileStringW(L"Menu", L"PauseHintFlags", L"58B 58C", b, 96, f);
    {
        uint8_t m = 0;
        for (wchar_t* p = b; *p;) {
            wchar_t* e = nullptr;
            const unsigned long v = wcstoul(p, &e, 16);
            if (e == p) { ++p; continue; }
            if (v >= 0x588 && v <= 0x58D) m |= (uint8_t)(1u << (v - 0x588));
            else if (v >= 0x590 && v <= 0x595) m |= (uint8_t)(1u << (v - 0x590));
            p = e;
        }
        g_cfg.pauseMask = m ? m : 0x18;
    }
    if (g_cfg.gesture == 0 && g_cfg.holdMask && g_cfg.holdMask == XINPUT_GAMEPAD_START && g_cfg.holdMs == 0)
        MLOG("[Menu] HoldSeconds=0 with HoldButton=Start opens the menu on every Start press - consider a combo");
    MLOG("frame generation: status only; change it in the game's Options");
    g_configured = true;
    if (!g_cfg.enabled) {
        MLOG("off in ini ([Menu] Enabled=0)");
        return;
    }
    char hold[96];
    if (!g_cfg.holdMask) snprintf(hold, sizeof(hold), "none");
    else if (g_cfg.gesture == 1) snprintf(hold, sizeof(hold), "triple-tap %s (window %d ms, gap %d ms, swallow %d)", g_cfg.holdName, g_cfg.tapWindowMs, g_cfg.tapGapMs, g_cfg.swallowTaps);
    else if (g_cfg.holdMs > 0) snprintf(hold, sizeof(hold), "hold %s %.1f s", g_cfg.holdName, g_cfg.holdMs / 1000.0);
    else snprintf(hold, sizeof(hold), "press %s", g_cfg.holdName);
    MLOG("enabled - key %s, controller %s, scale %s, pause hint %s (flags mask %02X%s)", g_cfg.keyName, hold,
         g_cfg.scale > 0 ? "fixed" : "auto", g_cfg.pauseHint ? "on" : "off", g_cfg.pauseMask,
         g_host.knownBuild ? "" : ", unknown build: no pause detection");
}

bool Enabled() { return g_configured && g_cfg.enabled && !g_disabled; }

void Disable(const char* why) {
    if (!g_configured || !g_cfg.enabled) return;
    InterlockedExchange(&g_disabled, 1);
    MLOG("disabled: %s", why);
}

void InstallInputHooks() {
    if (!Enabled()) return;
    g_padHooked = InstallPadHook();
    g_keyHooked = InstallKeyHook();
    StartInjectWatch();  // #159254
    LoadOwnXInput();
    if (!ControllerFeaturesOn()) MLOG("controller: features OFF ([General] ControllerFeatures = 0) - pad not hooked or read; the menu is keyboard only");
    else if (!g_padHooked) MLOG("controller: game's XInputGetState NOT hooked - menu buttons are polled by the mod and ALSO reach the game");
    if (!g_keyHooked) MLOG("keyboard: DirectInput NOT hooked - the menu keys are polled with GetAsyncKeyState and ALSO reach the game");
    MLOG("ready - open with %s", GestureText().c_str());
}

void OnPresent() {
    if (!Enabled()) return;
    __try {
        OnPresentImpl();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Fail("OnPresent", GetExceptionCode());
    }
    SyncFreeze();  // after every path that may have closed the menu (Close, hooks, cover, add-on request)
}

float DrawFolderNotice(unsigned W, unsigned H, float scale, bool focused) {
    char notice[2048]{};
    static bool shown=false;
    if (!updatecheck::CopyFolderNotice(notice,sizeof(notice),focused)) { shown=false; return scale; }
    if (!shown) { MLOG("folder notice visible (20 seconds): %s",notice); shown=true; }
    const float sc=scale>0 ? scale : 1.0f;
    const float pad=4*sc, lineH=(osd::kGlyphH+2)*sc;
    const size_t cols=std::max<size_t>(1,static_cast<size_t>(std::max(1.0f,((float)W-32-2*pad)/(osd::kGlyphW*sc))));
    const size_t len=strlen(notice), lines=(len+cols-1)/cols;
    osd::DrawRect(8,8,(float)W-16,(float)lines*lineH+2*pad,0xF0202020);
    for(size_t i=0;i<lines;++i) {
        char row[2048]{}; const size_t n=std::min(cols,len-i*cols);
        memcpy(row,notice+i*cols,n);
        osd::DrawText(8+pad,8+pad+(float)i*lineH,row,cGold,sc);
    }
    (void)H;
    return sc;
}

float Draw(unsigned W, unsigned H) {
    if (!Enabled()) return 0;
    __try {
        const float scale=DrawImpl(W, H);
        return DrawFolderNotice(W,H,scale,ForegroundIsGame());
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Fail("Draw", GetExceptionCode());
        return 0;
    }
}

cover_present::Identity CoverDrawn(uint64_t swapchain,uint64_t generation) {
    return {g_coverDrawnToken,g_coverSession.load(),swapchain,generation};
}
void CoverPresented(const cover_present::Ticket& ticket,uint64_t generation,int32_t result) {
    cover_present::Identity current{g_coverToken.load(),g_coverSession.load(),ticket.id.swapchain,generation};
    if(!cover_present::Accept(ticket,current,result,g_coverCancel.load()||!g_coverEnabled.load()))return;
    const uint64_t now=GetTickCount64();
    if(!CoverCaptures(now))return; // a blocked Present cannot revive an expired worker/input lease
    g_coverPresented=now;
    PublishCoverTip(now);
    const auto present=g_rematchApi.PresentCover;
    if(present)present(ticket.id.session,ticket.id.token); // try-only; no native or worker UI call
}
volatile long g_entryTip = 0;
// The notice buffer lives in the anonymous namespace above. This setter is the one the export can call.
void SetCoverNotice(const char* text) {
    if (!text || !text[0]) { g_coverNotice[0] = 0; g_coverNoticeUntil = 0; return; }
    snprintf(g_coverNotice, sizeof g_coverNotice, "%s", text);
    g_coverNoticeUntil = GetTickCount64() + 8000;
}
bool CoverTipAllowed() {
    if (g_entryTip && Enabled()) return true; // Training's entry screen, not the saved AutoContinue switch
    if(!Enabled() || !TryAcquireSRWLockShared(&g_coverTipLock))return false;
    const auto lease=g_coverTipLease;
    ReleaseSRWLockShared(&g_coverTipLock);
    const uint64_t now=GetTickCount64();
    return cover_present::Captures(lease,now) && CoverCaptures(now) && g_coverEnabled.load() && !g_coverCancel.load() &&
        lease.token==g_coverToken.load() && lease.session==g_coverSession.load() &&
        lease.session==g_rematchSession.load();
}
bool IsOpen() { return g_open != 0 && !g_disabled; }
// GH #238: where the Report box's windows end. Game time stopped by the menu freeze -> its start (the fight the player stopped to
// report); game time running -> now (the box is opening). Kept until the menu closes and reopens, so typing time is not counted.
// No present-thread state here (pc #192103: presents move off the game thread under frame generation).
void MarkReportAnchor() {
    const ULONGLONG stop = g_stopTick;
    g_reportAnchorTick = stop ? stop : GetTickCount64();
}
// GH #228 / #238: ms between the Report window's end and now; 0 = game time ran until now (window ends now). Menu closed = 0.
unsigned long long ReportAnchorMs() {
    if (!g_open) return 0;
    ULONGLONG at = g_reportAnchorTick;
    if (!at) at = g_stopTick;  // a send without the box (none today): the freeze start if game time is stopped
    if (!at) return 0;
    const ULONGLONG now = GetTickCount64();
    return now > at ? now - at : 1;
}
// GH #238: perfsnap freezes its "last 10 s" while this is true: the menu stopped game time, or the Report box is open.
bool ReportWindowHeld() { return IsOpen() && (g_stopTick != 0 || g_rbOn != 0); }
int GamePauseReason() { return (int)g_pauseReason; }
bool OverlaysHiddenForGameMenu() { return g_cfg.ovMenuHide && g_ovMenuGate && !IsOpen(); }
int GameMenuRepeatGate() { return (g_gameMenuOpen ? 1 : 0) | (g_ctlOff ? 2 : 0) | (g_gameMenuStick ? 4 : 0); }  // #137478 vpad state; bit2 #140978
void LastRightStick(int* rx, int* ry, uint64_t* atMs) {
    if (rx) *rx = (int)InterlockedCompareExchange(&g_lastStickRx, 0, 0);
    if (ry) *ry = (int)InterlockedCompareExchange(&g_lastStickRy, 0, 0);
    if (atMs) *atMs = (uint64_t)InterlockedCompareExchange64(&g_lastStickMs, 0, 0);
}
void ReleaseFreeze() {  // DLL unload: give the stop request back whatever state the menu is in
    InterlockedExchange(&g_open, 0);
    for (int i = 0; i < 100 && InterlockedCompareExchange(&g_freezeBusy, 1, 0) != 0; ++i) Sleep(1);
    SyncFreezeLocked();
    InterlockedExchange(&g_freezeBusy, 0);
}

void SetKeyFilter(bool (*filter)(uint8_t* keys, bool readOk)) { g_keyFilter = filter; }
void SetInputVirtual(bool (*query)(int dev, unsigned idx)) { g_inputVirtual = query; }
int InputModality() { return (int)g_modality; }

int RemoteImpl(const char* key, int set, int value, const char* text, char* reply, size_t n, unsigned timeoutMs) {
    if (!Enabled()) {
        snprintf(reply, n, "mod menu off ([Menu] Enabled = 0 or disabled this session)");
        return -1;
    }
    if (text && strlen(text) >= sizeof(g_rem.text)) {
        snprintf(reply, n, "HUD ID list too long; previous mask preserved");
        return -1;
    }
    AcquireSRWLockExclusive(&g_remLock);
    snprintf(g_rem.text, sizeof(g_rem.text), "%s", text ? text : "");
    snprintf(g_rem.key, sizeof(g_rem.key), "%s", key ? key : "");
    g_rem.set = set;
    g_rem.value = value;
    g_rem.rc = -1;
    g_rem.reply[0] = 0;
    InterlockedExchange(&g_remState, 1);
    const ULONGLONG t0 = Now();
    while (g_remState == 1 && Now() - t0 < timeoutMs) Sleep(2);
    int rc;
    if (InterlockedCompareExchange(&g_remState, 0, 1) == 1) {  // never taken
        snprintf(reply, n, "timeout: the overlay did not present for %u ms (game minimised / not rendering?)", timeoutMs);
        rc = -2;
    } else {
        while (g_remState != 3 && Now() - t0 < timeoutMs + 2000) Sleep(1);  // taken: RunRemote is short
        if (g_remState == 3) {
            snprintf(reply, n, "%s", g_rem.reply);
            rc = g_rem.rc;
        } else {
            snprintf(reply, n, "the Present thread did not finish the request");
            rc = -3;
        }
        InterlockedExchange(&g_remState, 0);
    }
    ReleaseSRWLockExclusive(&g_remLock);
    return rc;
}
int Remote(const char* key, int set, int value, char* reply, size_t n, unsigned timeoutMs) {
    return RemoteImpl(key, set, value, nullptr, reply, n, timeoutMs);
}
int RemoteHudIds(const char* ids, char* reply, size_t n, unsigned timeoutMs) {
    return RemoteImpl("HideHudIds", ids != nullptr, 0, ids, reply, n, timeoutMs);
}
const char* OpenHint() {
    static char buf[96];
    snprintf(buf, sizeof(buf), "%s", GestureText().c_str());
    return buf;
}

bool SwallowMessage(const tagMSG* m) {
    if (!g_configured || !g_cfg.enabled || g_disabled || !m) return false;
    const UINT msg = m->message;
    if (msg >= WM_KEYDOWN && msg <= WM_SYSKEYUP) g_rbKeyMsg = 1;
    if (g_open && rbox::g_on && !g_coverToken.load() && !(g_cfg.vk && (UINT)m->wParam == g_cfg.vk && msg != WM_CHAR))
        return rbox::OnMessage(m);  // #64882: typed text for the Report box (WM_CHAR included); the game sees no key
    if (msg != WM_KEYDOWN && msg != WM_KEYUP && msg != WM_SYSKEYDOWN && msg != WM_SYSKEYUP) return false;
    LatchKeyMsg(msg, m->wParam, m->lParam, m->time);  // #106087: short taps between keyboard reads
    const UINT vk = (UINT)m->wParam;
    if(g_coverToken.load()) {
        if(vk==VK_ESCAPE && (msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN)){
            if(!g_coverCancel.load())CancelCoverInput();
            return Now()<g_coverCancelUntil.load();
        }
        return CoverCaptures(Now());
    }

    if (g_cfg.vk && vk == g_cfg.vk) return true;
    if (g_open || g_keyLatch)
        for (const NavKey& k : kNavKeys)
            if (k.vk == vk) return true;
    return false;
}

}  // namespace menu

// Nioh3EngineFix_LoadScreen(on, title, stage): full-screen loading screen (black, title, moving bar, stage line) drawn by the overlay until
// called with on = 0. title/stage may be null (kept). Any thread. Returns 1 when the menu overlay is enabled (it draws it), else 0.
extern "C" __declspec(dllexport) int Nioh3EngineFix_MaskGameButtons(int mask, int ms) {
    InterlockedExchange64(&menu::g_gameMaskUntil, (LONG64)(GetTickCount64() + (ms > 0 ? (ULONGLONG)ms : 0)));
    InterlockedExchange(&menu::g_gameMask, ms > 0 ? mask : 0);
    return menu::Enabled() ? 1 : 0;
}
// #9664/#9670 Nioh3EngineFix_MenuOpen(): 1 while the mod menu (host of the Boss Rematch pages) is open. Nioh3Training reads it so a pad A press
// near the Return gate opens the gate page only when no menu is up (the A that picks a menu row must not reopen the page).
extern "C" __declspec(dllexport) int Nioh3EngineFix_MenuOpen() { return menu::g_open ? 1 : 0; }
// pc2 #145252 (TASK #145294): Boss Rematch reads this game menu gate (#137071/#183: menu signal, time stop or control-off
// bit 0, debounced in PauseDetect) so a d-pad / stick-as-d-pad pulse inside a game menu is never taken as a soul core press.
// One gate for both mods: bit 0 = a game menu holds the pad, bit 1 = the mod menu is open.
// human #156704: 1 while the mod's overlays should hide for an open game menu (menu::OverlaysHiddenForGameMenu); Training and
// Boss Rematch ask it from their overlay threads. Absent in older EngineFix builds (callers then keep their overlays on).
extern "C" __declspec(dllexport) int Nioh3EngineFix_OverlayHide() { return menu::OverlaysHiddenForGameMenu() ? 1 : 0; }
extern "C" __declspec(dllexport) int Nioh3EngineFix_GameMenuGate() { return (menu::GameMenuRepeatGate() & 1) | (menu::IsOpen() ? 2 : 0); }
// #13796 safety net: Nioh3Training asks to close the mod menu when a native modal (the game's own Yes/No box) opened at the Return object,
// so our menu never masks the pad over a box the player must answer. Any thread; the close itself runs on the overlay's Present.
extern "C" __declspec(dllexport) int Nioh3EngineFix_MenuClose(const char* why) {
    if (why) { char b[96]; snprintf(b, sizeof b, "%s", why); if (menu::g_log) menu::g_log("MENU: close requested by an add-on: %s", b); }
    InterlockedExchange(&menu::g_extCloseReq, 1); return menu::g_open ? 1 : 0;
}
extern "C" __declspec(dllexport) int Nioh3EngineFix_EntryTip(int on) {
    InterlockedExchange(&menu::g_entryTip, on ? 1 : 0);
    return menu::Enabled() ? 1 : 0;
}
// One line on the game view, no black rectangle. Training calls this when a Fight now rescue gives up
// so the loading cover can come down and the player can still read what to do. Any thread. 8 seconds.
extern "C" __declspec(dllexport) int Nioh3EngineFix_Note(const char* text) {
    menu::SetCoverNotice(text);
    return menu::Enabled() ? 1 : 0;
}
extern "C" __declspec(dllexport) int Nioh3EngineFix_LoadScreen(int on, const char* title, const char* stage) {
    AcquireSRWLockExclusive(&menu::g_lsLock);
    if (title) snprintf(menu::g_lsTitle, sizeof(menu::g_lsTitle), "%s", title);
    if (stage) snprintf(menu::g_lsStage, sizeof(menu::g_lsStage), "%s", stage);
    ReleaseSRWLockExclusive(&menu::g_lsLock);
    InterlockedExchange(&menu::g_lsOn, on ? 1 : 0);
    return menu::Enabled() ? 1 : 0;
}
extern "C" __declspec(dllexport) uint32_t Nioh3EngineMenuHostVersion() {
    const uint64_t tick = menu::g_rematchRendererTick.load();
    return menu::Enabled() && tick && GetTickCount64() - tick < 1500 ? rematch_menu_bridge::kVersion : 0u;
}
