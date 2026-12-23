// Nioh3AttackNames.dll - Attack Names: a live list of your attacks by name on the game picture, for viewers and for learning a weapon.
// Idea, naming rules and look by Zack7214 (public v2.0.28, there a part of Training); here a mod of its own. It reads only: no game code
// is changed, no memory written, no button touched.
//  - the current move: the Frames tool's player entry (action, start, hit windows), handed over once per game frame;
//  - its row in the game's move table: the offsets come out of the game's own code, found by byte pattern (an_sites.h, an_row_calc.h);
//  - drawing: the overlay service's own layer, so recordings of the game show it; without it, a click-through window;
//  - settings: its own Nioh3AttackNames.ini, read again when it changes. The menu's rows come from manifest.ini.
// Off ([Mods] AttackNames = 0): no thread, no window, no layer, nobody's service held. On with the list hidden (On = 0): one thread
// that watches the key and the ini. Any tool can be missing: the log says what does not work then.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"  // mod_base.h's hook helpers need it (this mod hooks nothing)
#define N3_LOG_NAME "Nioh3AttackNames"
#include "../common/mod_base.h"
#include "../common/own_ini.h"
#include "../common/frame_probe.h"
#include "../common/game_menu.h"
#include "../common/input_link.h"
#include "../common/overlay_wnd.h"
#include "../shared/livegate.h"
#include "../shared/pattern_skip.h"
#include "../shared/abi/frames_abi.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "an_sites.h"
#include "an_row_calc.h"
#include "an_draw.h"

namespace {

constexpr char kMod[] = "AttackNames", kSec[] = "AttackNames";
constexpr wchar_t kWndClass[] = L"Nioh3AttackNames";
const Nioh3CoreApi* g_core;

// ---- shared by the game thread (the feed) and the mod's own thread ----
SRWLOCK g_lock = SRWLOCK_INIT;      // g_list
AoList g_list;
volatile long g_show;               // the feed's gate: the list is on
volatile LONG g_reset;              // turned on: forget the last session's moves
volatile LONG g_ver;                // a line came or went on
volatile LONG g_player;             // the player is there
volatile ULONGLONG g_fedAt;         // the last feed
AoOffs g_offs; volatile LONG g_offsOk;  // written once, before g_offsOk

// ---- the current move (game thread) ----
struct Move { uint32_t act = AO_ACT_NONE, word = AO_ACT_NONE, row = AO_ACT_NONE; double t0 = -2.0; int read = 0, tries = 0, w = -1, own = 0; };
Move g_mv;
AoCtx g_ctx;
AoTables g_tabs;

__attribute__((noinline)) bool ReadRow(uint64_t ctrl, uint32_t act, uint32_t* word, uint32_t* id, uintptr_t* row) {
    __try {
        const uint8_t* p = *(uint8_t* volatile*)(ctrl + g_offs.act);
        if ((uintptr_t)p < 0x10000 || *(const volatile uint32_t*)p != act) return false;  // the row of another action is never read
        const uint8_t* r = *(uint8_t* volatile*)(p + g_offs.row);
        if ((uintptr_t)r < 0x10000) return false;
        *word = *(const volatile uint32_t*)(r + g_offs.skill);
        *id = *(const volatile uint16_t*)(r + g_offs.id);
        *row = (uintptr_t)r;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
__attribute__((noinline)) bool FindTable(uintptr_t row, AoTable* t) {
    __try { return AoTableOf(row, t) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void FindWeapon(uintptr_t row) {
    const AoTable* t = AoTableKnown(&g_tabs, row);
    AoTable n;
    if (!t && FindTable(row, &n)) {
        t = AoTableAdd(&g_tabs, &n);
        static int lines;
        if (lines++ < 100) Log("move table with %llu rows: %s", (unsigned long long)((n.e - n.s) / AO_ROW + 1), n.w >= 0 ? AoWeaponName(n.w) : "shared by all weapons, or a weapon this mod does not know");
    }
    g_mv.w = AoWeaponIn(&g_tabs, t, &g_mv.own);
}
void ListMove(const FmSlot& p, double now) {
    char name[AO_NAME];
    Move& m = g_mv;
    int kind = AoNameMoveCtx(&g_ctx, m.act, m.word, m.row, m.w, m.own, m.t0, name, sizeof name);
    if (AoDodgeWindow(kind, p.run.hits, p.run.hits > 0 ? p.run.hit[0] : -1.0)) kind = AO_L_SKILL;
    AoNoteListed(&g_ctx, kind, m.act, m.row != AO_ACT_NONE ? m.row : m.act, m.w, m.t0, name);
    static int lines;
    if (lines++ < 3000)
        Log("move 0x%X row 0x%X skill 0x%X %s -> %s%s", m.act, m.row & 0xFFFF, m.word, AoWeaponName(m.w), name,
            !AoListed(kind) ? " (not listed: no weapon attack)" : kind == AO_L_MERGE ? " (goes on)" : kind == AO_L_UNKNOWN ? " (no name known)" : "");
    if (!AoListed(kind)) return;
    AcquireSRWLockExclusive(&g_lock);
    if (kind == AO_L_MERGE) AoPushMerge(&g_list, now, m.act); else AoPush(&g_list, name, kind, now, m.act);
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedIncrement(&g_ver);
}
void Feed(void* ctx, double) {  // Frames tool: game thread, once per game frame, its lock held
    const auto* fr = static_cast<const N3FramesApi*>(ctx);
    const FmSlot& p = static_cast<const FmSlot*>(fr->fp)[N3FR_PLAYER];
    g_fedAt = GetTickCount64();
    g_player = p.valid != 0;
    if (InterlockedExchange(&g_reset, 0)) { g_mv = Move(); AoCtxReset(&g_ctx); AoTablesReset(&g_tabs); }
    if (!g_offsOk || !p.valid || p.run.act == AO_ACT_NONE) return;
    Move& m = g_mv;
    if (p.run.act != m.act || p.run.t0 != m.t0) { const int w = m.w; m = Move(); m.act = p.run.act; m.t0 = p.run.t0; m.w = w; }
    if (!m.read && m.tries < 3) {
        uintptr_t row = 0;
        ++m.tries;
        if ((m.read = ReadRow(p.ctrl, m.act, &m.word, &m.row, &row)) != 0) FindWeapon(row);
    }
    AoRunNote(&g_ctx, m.act, m.t0, m.row, m.w, m.own, p.run.hits);
    AcquireSRWLockExclusive(&g_lock);
    const int go = AoStep(&g_list, m.act, m.t0, p.run.hits, AoSkill(m.word) != 0);
    ReleaseSRWLockExclusive(&g_lock);
    if (go) ListMove(p, *fr->gms);
}

// ---- everything below: the mod's own thread only ----
struct {
    char ini[MAX_PATH];
    ULONGLONG stamp;
    int v[AOS_N];
} g_set;

ULONGLONG IniStamp() {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(g_set.ini, GetFileExInfoStandard, &d)) return 0;
    return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
void LoadIni() {
    g_set.stamp = IniStamp();
    for (int i = 0; i < AOS_N; ++i) g_set.v[i] = AoSetting(i, (int)GetPrivateProfileIntA(kSec, k_ao_spec[i].key, k_ao_spec[i].def, g_set.ini));
    InterlockedIncrement(&g_ver);
    Log("settings: list %s, size %d, at %d / %d of 1000, %d lines for %d ms", g_set.v[AOS_ON] ? "on" : "off", g_set.v[AOS_SIZE], g_set.v[AOS_X], g_set.v[AOS_Y],
        g_set.v[AOS_LINES], g_set.v[AOS_LIFE]);
}

struct {
    bool on;
    const N3FramesApi* fr;
    const N3OverlayApi* ov;
    const N3MenuStateApi* ms;
    const N3GameStateApi* gs;
    int feed;
    ULONGLONG onAt, boundAt, siteAt, siteFirst;
    bool said, siteOff, probeSaid;
    int lay;       // our layer is up
    bool layNo;    // this overlay does not know our layer
    HWND wnd; bool wndUp; RECT at;
    LONG ver; DWORD drawn;
    uint32_t* px; size_t cap;
} g;

template <class T> const T* Get(const char* name) { return static_cast<const T*>(N3SvcGet(g_core, name, 1)); }
void Hold(const char* svc, bool on) {
    if (on) g_core->svc_acquire(svc, kMod); else g_core->svc_release(svc, kMod);
}
void Bind() {  // tools load before the mods, so this is one round; a late one is found within a second
    const ULONGLONG now = GetTickCount64();
    if (g.boundAt && now - g.boundAt < 1000) return;
    g.boundAt = now;
    if (!NIOH3_CORE_HAS_V4(g_core)) { if (!g.said) Log("Core.dll is older than this mod: the list stays empty"); g.said = true; return; }
    if (!g.ov) g.ov = Get<N3OverlayApi>(N3_OVERLAY_SVC);
    if (!g.ms) g.ms = Get<N3MenuStateApi>(N3_MENUSTATE_SVC);
    if (!g.gs && (g.gs = Get<N3GameStateApi>(N3_GAMESTATE_SVC)) != nullptr) Hold(N3_GAMESTATE_SVC, true);
    if (!g.fr) {
        const auto* f = Get<N3FramesApi>(N3_FRAMES_SVC);
        if (f && f->fp_stride == sizeof(FmSlot) && (g.feed = f->feed_add(60, Feed, (void*)f, &g_show, kMod)) != 0) {
            g.fr = f;
            Hold(N3_FRAMES_SVC, true);
            f->need(kMod, N3FR_NEED_PLAYER);
        } else if (!g.said) Log(f ? "the Frames tool is of another version (or full): the list stays empty" : "the Frames tool (Mods\\Tools\\Frames) is missing: the list stays empty");
    }
    if (!g.said) Log("drawing: %s; game menus and loads: %s", g.ov ? "in the game picture" : "in a window of its own (no overlay tool)", g.ms || g.gs ? "the list hides" : "not known (no Menu or GameState tool)");
    g.said = true;
}
void FindSites() {
    const ULONGLONG now = GetTickCount64();
    if (g_offsOk || g.siteOff || (g.siteAt && now - g.siteAt < 500)) return;
    g.siteAt = now;
    if (!g.siteFirst) g.siteFirst = now;
    const uint8_t* at[ANS_N] = {};
    int n[ANS_N], ok = 1;
    for (int i = 0; i < ANS_N; ++i) { GrPat p; n[i] = GrParse(kAnSites[i].pat, &p) ? GrScan(&p, &at[i]) : -1; ok &= n[i] == 1; }
    AoOffs o;
    if (ok && AoOffsets(at[ANS_SKILL], at[ANS_ROWID], &o)) {
        g_offs = o;
        InterlockedExchange(&g_offsOk, 1);
        Log("the current move is at +0x%X, its row +0x%X, skill +0x%X, id +0x%X (read out of the game's code)", o.act, o.row, o.skill, o.id);
    } else if (now - g.siteFirst > 120000) {  // the game's code is unpacked long before that
        g.siteOff = true;
        Log("the code that names the current move was not found (%d / %d matches): the list stays empty, not on this game version", n[ANS_SKILL], n[ANS_ROWID]);
        PSkip_Off(kMod, "current move", nullptr);
    }
}

void HideLayer() { if (g.lay) { g.ov->layer_hide(N3OV_LAYER_ATTACKS); g.lay = 0; } }
void HideWindow() { if (g.wndUp) { ShowWindow(g.wnd, SW_HIDE); g.wndUp = false; } }
void DropWindow() {
    if (!g.wnd) return;
    DestroyWindow(g.wnd);
    g.wnd = nullptr; g.wndUp = false;
    UnregisterClassW(kWndClass, GetModuleHandleW(nullptr));
}
void Start() {
    AcquireSRWLockExclusive(&g_lock); AoReset(&g_list); ReleaseSRWLockExclusive(&g_lock);
    g.on = true; g.onAt = GetTickCount64(); g.boundAt = 0; g.said = false; g.layNo = false; g.siteAt = 0;
    InterlockedExchange(&g_reset, 1);
    InterlockedExchange(&g_player, 0);
    InterlockedExchange(&g_show, 1);
}
void Stop() {
    if (!g.on) return;
    InterlockedExchange(&g_show, 0);
    if (g.fr) { g.fr->feed_remove(g.feed); g.fr->need(kMod, 0); Hold(N3_FRAMES_SVC, false); g.fr = nullptr; }
    if (g.gs) { Hold(N3_GAMESTATE_SVC, false); g.gs = nullptr; }
    HideLayer();
    DropWindow();
    free(g.px); g.px = nullptr; g.cap = 0;
    g.ov = nullptr; g.ms = nullptr; g.on = false;
}

HWND GameWindow() {  // the game's window while it is in front, else null
    const HWND h = GetForegroundWindow();
    DWORD pid = 0;
    RECT r;
    if (!h || !GetWindowThreadProcessId(h, &pid) || pid != GetCurrentProcessId() || IsIconic(h) || (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return nullptr;
    return GetClientRect(h, &r) && r.right >= 400 && r.bottom >= 300 ? h : nullptr;
}
bool Hidden() {  // a load, or a game menu (the mod menu's "hide overlays" switch decides when there is one)
    N3GameState s = {};
    s.size = sizeof s;
    const int have = g.gs ? g.gs->get(&s) : 0;
    if (have && (s.on & N3GS_LOADING)) return true;
    return g.ms && g.ms->overlay_hide ? g.ms->overlay_hide() != 0 : N3GmOf(&s, have, N3GS_GATE_OVERLAY) > 0;
}
bool ToLayer(const AoLook& k, int x, int y, const RECT& c, bool paint, const AoList& a, double now) {
    if (paint) AoRender(g.px, &k, &a, now, g_set.v[AOS_LINES], g_set.v[AOS_LIFE]);
    const int ok = g.ov->layer_set(N3OV_LAYER_ATTACKS, x, y, k.w, k.h, c.right, c.bottom, paint ? g.px : nullptr, k.w * 4, 1.f);
    if (ok) { g.lay = 1; return true; }
    g.lay = 0;
    if (paint) { g.layNo = true; Log("the overlay tool refused the layer (an older version?): drawing in a window of its own"); }
    return false;
}
void ToWindow(const AoLook& k, const RECT& at, bool paint, const AoList& a, double now) {
    if (!g.wnd && !(g.wnd = N3OverlayCreate(kWndClass))) return;
    if (!g.wndUp || memcmp(&at, &g.at, sizeof at)) {
        SetWindowPos(g.wnd, HWND_TOPMOST, at.left, at.top, k.w, k.h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        g.at = at; g.wndUp = true; paint = true;
    }
    if (!paint) return;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bm = dc ? N3Dib32(dc, k.w, k.h, &bits) : nullptr;
    if (bm && bits) {
        const HGDIOBJ old = SelectObject(dc, bm);
        AoRender((uint32_t*)bits, &k, &a, now, g_set.v[AOS_LINES], g_set.v[AOS_LIFE]);
        GdiFlush();
        POINT o = {0, 0}; SIZE sz = {k.w, k.h}; BLENDFUNCTION b = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(g.wnd, nullptr, nullptr, &sz, dc, &o, 0, &b, ULW_ALPHA);
        SelectObject(dc, old);
    }
    if (bm) DeleteObject(bm);
    if (dc) DeleteDC(dc);
}
void Draw() {
    AoList a;
    AcquireSRWLockShared(&g_lock); a = g_list; ReleaseSRWLockShared(&g_lock);
    const double now = g.fr ? *g.fr->gms : 0.0;
    const HWND game = g.fr && g_player && GetTickCount64() - g_fedAt < 2000 && AoAlive(&a, now, g_set.v[AOS_LINES], g_set.v[AOS_LIFE]) ? GameWindow() : nullptr;
    if (!game || Hidden()) { HideLayer(); HideWindow(); return; }
    RECT c; POINT o = {0, 0};
    GetClientRect(game, &c); ClientToScreen(game, &o);
    const AoLook k = AoLookFor(BnGeom(c.right, c.bottom, 0, 0).fontPx, g_set.v[AOS_LINES], g_set.v[AOS_SIZE]);
    int x, y;
    AoPlace(c.right, c.bottom, g_set.v[AOS_X], g_set.v[AOS_Y], &k, &x, &y);
    const LONG ver = g_ver; const DWORD t = GetTickCount();
    const size_t need = (size_t)k.w * k.h * 4;
    if (need > g.cap) { free(g.px); g.px = (uint32_t*)malloc(need); g.cap = g.px ? need : 0; g.lay = 0; if (!g.px) return; }
    const bool live = g.ov && !g.layNo && g.ov->layer_live && g.ov->layer_live();
    const bool paint = ver != g.ver || t - g.drawn >= (AoAnimating(&a, now) ? 15u : 250u) || !(live ? g.lay != 0 : g.wndUp);  // the fade: 4 times a second
    if (paint) { g.ver = ver; g.drawn = t; }
    if (live && (ToLayer(k, x, y, c, paint, a, now) || (!paint && ToLayer(k, x, y, c, true, a, now)))) { HideWindow(); return; }
    HideLayer();
    const RECT at = {o.x + x, o.y + y, o.x + x + k.w, o.y + y + k.h};
    ToWindow(k, at, paint, a, now);
}

void Say(const char* text) {  // a short line on the game picture
    const N3OverlayApi* ov = NIOH3_CORE_HAS_V4(g_core) ? Get<N3OverlayApi>(N3_OVERLAY_SVC) : nullptr;
    if (ov && ov->toast) ov->toast(text, RGB(0xFF, 0xD2, 0x7A), 2000);
    Log("%s", text);
}
N3Key g_hotkey;  // Shift + O ([Hotkey] in manifest.ini); the Input tool reads it
void KeyPoll() {
    const bool pressed = N3KeyPressed(&g_hotkey, kMod, kSec, "HotKey") != 0;
    if (const char* why = N3InputWhy()) Log("%s", why);
    if (!pressed || !GameWindow()) return;
    const N3MenuStateApi* ms = NIOH3_CORE_HAS_V4(g_core) ? Get<N3MenuStateApi>(N3_MENUSTATE_SVC) : nullptr;
    if (ms && ms->menu_open && ms->menu_open()) return;  // typed in the mod menu
    g_set.v[AOS_ON] = !g_set.v[AOS_ON];
    if (!WritePrivateProfileStringA(kSec, k_ao_spec[AOS_ON].key, g_set.v[AOS_ON] ? "1" : "0", g_set.ini)) Log("could not save it in %s (error %lu)", g_set.ini, GetLastError());
    g_set.stamp = IniStamp();
    const char* why = g.siteOff ? ", but not on this game version" : !Get<N3FramesApi>(N3_FRAMES_SVC) ? ", but the Frames tool is missing" : "";
    char m[96];
    snprintf(m, sizeof m, "Attack names %s%s", g_set.v[AOS_ON] ? "ON" : "OFF", g_set.v[AOS_ON] ? why : "");
    Say(m);
}

SRWLOCK g_runLock = SRWLOCK_INIT;
bool g_running;  // the thread is there
bool LeaveIfOff() {
    if (lg_on()) return false;
    Stop();
    AcquireSRWLockExclusive(&g_runLock);
    const bool off = !lg_on();  // turned on again meanwhile: stay
    if (off) g_running = false;
    ReleaseSRWLockExclusive(&g_runLock);
    return off;
}
DWORD WINAPI Worker(void*) {
    LoadIni();
    ULONGLONG iniAt = GetTickCount64();
    while (!LeaveIfOff()) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        const ULONGLONG now = GetTickCount64();
        if (now - iniAt >= 500) { iniAt = now; const ULONGLONG s = IniStamp(); if (s && s != g_set.stamp) LoadIni(); }
        KeyPoll();
        if (g_set.v[AOS_ON] && !g.on) Start();
        if (!g_set.v[AOS_ON]) Stop();
        if (g.on) {
            Bind();
            FindSites();
            if (g.fr && !g.probeSaid && now - g.onAt > 30000 && *g.fr->frame > 600) {
                g.probeSaid = true;
                if (!(g.fr->caps_now() & N3FR_CAP_PROBE)) Log("the Frames tool sees no hits on this game version: only martial arts and weapon skills are listed");
            }
            Draw();
        }
        Sleep(g.on ? 15 : N3KeyState(&g_hotkey) >> 8 ? 30 : 250);  // no key set: only the ini is watched
    }
    return 0;
}
void Run() {  // the thread, while the mod is on
    AcquireSRWLockExclusive(&g_runLock);
    if (!g_running && lg_on()) {
        HANDLE t = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
        g_running = t != nullptr;
        if (t) CloseHandle(t); else Log("could not start (thread, error %lu)", GetLastError());
    }
    ReleaseSRWLockExclusive(&g_runLock);
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, kMod, Log);
    g_core = api;
    lg_bind(api, "AttackNames");
    OwnIniPath((const void*)&Run, "Nioh3AttackNames.ini", g_set.ini);
    Run();
    return 7;
}
// The Mods page's switch, live. Core has set the flag before this call; turned off, the thread puts everything away and ends.
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("turned %s", on ? "on" : "off");
    Run();
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(nullptr);
        N3P_EngineExeA(g_dir, sizeof g_dir);
        if (char* s = strrchr(g_dir, '\\')) *s = 0;
        LogStart();
        GrInit(B, Log);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
