// Nioh3AttackNames.dll - Attack Names: a live list of your attacks by name on the game picture, for viewers and for learning a weapon.
// Idea, naming rules and look by Zack7214 (public v2.0.28, there a part of Training); here a mod of its own. It reads only: no game code
// is changed, no memory written, no button touched.
//  - the current move: the Frames tool's player entry (action, start, hit windows), handed over once per game frame;
//  - its row in the game's move table: the offsets come out of the game's own code, found by byte pattern (common/move_names);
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
#include "../common/addr_ahead.h"
#include "../common/own_ini.h"
#include "../common/frame_probe.h"
#include "../common/game_menu.h"
#include "../common/input_link.h"
#include "../common/overlay_wnd.h"
#include "../shared/livegate.h"
#include "../shared/fight_round.h"
#include "../shared/pattern_skip.h"
#include "../shared/abi/frames_abi.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "../common/move_names/an_read.h"
#include "an_draw.h"
#include "../common/pic_layer.h"
#include "../common/overlay_place.h"
#include "../shared/abi/hudparts_abi.h"
static const N3HudField k_hud[] = {  // the menu's HUD layout; the same keys and limits as in manifest.ini
    {"Show attack names", "On", N3HUD_ONOFF, 0, 1, 0, nullptr}, {"Size", "Size", N3HUD_NUMBER, 16, 36, 26, nullptr}, {"Left-right", "X", N3HUD_PLACE, 0, 950, 790, nullptr},
    {"Up-down", "Y", N3HUD_PLACE, 0, 950, 200, nullptr}, {"Opacity", "Opacity", N3HUD_PERCENT, 20, 100, 100, nullptr}};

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

void FindWeapon(uintptr_t row) {
    const AoTable* fresh;
    g_mv.w = AoWeaponOfRow(&g_tabs, row, &g_mv.own, &fresh);
    static int lines;
    if (fresh && lines++ < 100) Log("move table with %llu rows: %s", (unsigned long long)((fresh->e - fresh->s) / AO_ROW + 1), fresh->w >= 0 ? AoWeaponName(fresh->w) : "shared by all weapons, or a weapon this mod does not know");
}
void ListMove(const FmSlot& p, double now) {
    char name[AO_NAME];
    Move& m = g_mv;
    int kind = AoNameMoveCtx(&g_ctx, m.act, m.word, m.row, m.w, m.own, m.t0, name, sizeof name);
    if (AoDodgeWindow(kind, p.run.hits, p.run.hits > 0 ? p.run.hit[0] : -1.0) || AoHiddenMove(kind, name)) kind = AO_L_SKILL;
    AoNoteListed(&g_ctx, kind, m.act, m.row != AO_ACT_NONE ? m.row : m.act, m.w, m.t0, name);
    static int lines;
    if (lines++ < 3000)
        Log("move 0x%X row 0x%X skill 0x%X %s -> %s%s", m.act, m.row & 0xFFFF, m.word, AoWeaponName(m.w), name,
            !AoListed(kind) ? " (not listed)" : kind == AO_L_MERGE ? " (goes on)" : "");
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
    static int64_t round;
    if (N3FightRoundEdge(g_core, &round)) {  // the same boss fight starts again (Boss instant reset): an empty list
        AcquireSRWLockExclusive(&g_lock); g_list = AoList(); ReleaseSRWLockExclusive(&g_lock);
        InterlockedIncrement(&g_ver); InterlockedExchange(&g_reset, 1);
    }
    if (InterlockedExchange(&g_reset, 0)) { g_mv = Move(); AoCtxReset(&g_ctx); AoTablesReset(&g_tabs); }
    if (!g_offsOk || !p.valid || p.run.act == AO_ACT_NONE) return;
    Move& m = g_mv;
    if (p.run.act != m.act || p.run.t0 != m.t0) { const int w = m.w; m = Move(); m.act = p.run.act; m.t0 = p.run.t0; m.w = w; }
    if (!m.read && m.tries < 3) {
        uintptr_t row = 0;
        ++m.tries;
        if ((m.read = AoReadRow(&g_offs, p.ctrl, m.act, &m.word, &m.row, &row)) != 0) FindWeapon(row);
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
N3Ovp g_place = {&k_ao_place};

ULONGLONG IniStamp() {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(g_set.ini, GetFileExInfoStandard, &d)) return 0;
    return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
void LoadIni() {
    g_set.stamp = IniStamp();
    for (int i = 0; i < AOS_N; ++i) g_set.v[i] = AoSetting(i, (int)GetPrivateProfileIntA(kSec, k_ao_spec[i].key, k_ao_spec[i].def, g_set.ini));
    N3OvpLoad(&g_place, g_set.ini);
    InterlockedIncrement(&g_ver);
    Log("settings: list %s, size %d, at %d / %d of 1000, opacity %d %%, %d lines for %d ms", g_set.v[AOS_ON] ? "on" : "off", N3OvpGet(&g_place, N3OVP_SIZE), N3OvpGet(&g_place, N3OVP_X),
        N3OvpGet(&g_place, N3OVP_Y), N3OvpGet(&g_place, N3OVP_OPACITY), g_set.v[AOS_LINES], g_set.v[AOS_LIFE]);
}

struct {
    bool on;
    const N3FramesApi* fr;
    int feed;
    ULONGLONG onAt, boundAt, siteAt, siteFirst;
    bool said, siteOff, probeSaid;
    N3PicLayer pic;
    LONG ver; DWORD drawn;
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
    if (!g.pic.ov) g.pic.ov = Get<N3OverlayApi>(N3_OVERLAY_SVC);
    if (!g.pic.ms) g.pic.ms = Get<N3MenuStateApi>(N3_MENUSTATE_SVC);
    if (!g.pic.gs && (g.pic.gs = Get<N3GameStateApi>(N3_GAMESTATE_SVC)) != nullptr) Hold(N3_GAMESTATE_SVC, true);
    if (!g.fr) {
        const auto* f = Get<N3FramesApi>(N3_FRAMES_SVC);
        if (f && f->fp_stride == sizeof(FmSlot) && (g.feed = f->feed_add(60, Feed, (void*)f, &g_show, kMod)) != 0) {
            g.fr = f;
            Hold(N3_FRAMES_SVC, true);
            f->need(kMod, N3FR_NEED_PLAYER);
        } else if (!g.said) Log(f ? "the Frames tool is of another version (or full): the list stays empty" : "the Frames tool (Mods\\Tools\\Frames) is missing: the list stays empty");
    }
    if (!g.said) Log("drawing: %s; game menus and loads: %s", g.pic.ov ? "in the game picture" : "in a window of its own (no overlay tool)", g.pic.ms || g.pic.gs ? "the list hides" : "not known (no Menu or GameState tool)");
    g.said = true;
}
void FindSites() {
    const ULONGLONG now = GetTickCount64();
    if (g_offsOk || g.siteOff || (g.siteAt && now - g.siteAt < 500)) return;
    g.siteAt = now;
    if (!g.siteFirst) g.siteFirst = now;
    int n[ANS_N];
    AoOffs o;
    if (AoFindOffsets(&o, n)) {
        g_offs = o;
        InterlockedExchange(&g_offsOk, 1);
        Log("the current move is at +0x%X, its row +0x%X, skill +0x%X, id +0x%X (read out of the game's code)", o.act, o.row, o.skill, o.id);
    } else if (now - g.siteFirst > 120000) {  // the game's code is unpacked long before that
        g.siteOff = true;
        Log("the code that names the current move was not found (%d / %d matches): the list stays empty, not on this game version", n[ANS_SKILL], n[ANS_ROWID]);
        PSkip_Off(kMod, "current move", nullptr);
    }
}

void Start() {
    AcquireSRWLockExclusive(&g_lock); AoReset(&g_list); ReleaseSRWLockExclusive(&g_lock);
    g.on = true; g.onAt = GetTickCount64(); g.boundAt = 0; g.said = false; g.siteAt = 0;
    g.pic.layNo = false; g.pic.id = N3OV_LAYER_ATTACKS; g.pic.cls = kWndClass; g.pic.log = Log;
    InterlockedExchange(&g_reset, 1);
    InterlockedExchange(&g_player, 0);
    InterlockedExchange(&g_show, 1);
}
void Stop() {
    if (!g.on) return;
    InterlockedExchange(&g_show, 0);
    if (g.fr) { g.fr->feed_remove(g.feed); g.fr->need(kMod, 0); Hold(N3_FRAMES_SVC, false); g.fr = nullptr; }
    if (g.pic.gs) { Hold(N3_GAMESTATE_SVC, false); g.pic.gs = nullptr; }
    N3PicDrop(&g.pic);
    g.on = false;
}

struct Picture { const AoLook* k; const AoList* a; double now; };
void Paint(uint32_t* px, int, int, void* ctx) {
    const auto* p = static_cast<const Picture*>(ctx);
    AoRender(px, p->k, p->a, p->now, g_set.v[AOS_LINES], g_set.v[AOS_LIFE]);
}
void Draw() {
    AoList a;
    AcquireSRWLockShared(&g_lock); a = g_list; ReleaseSRWLockShared(&g_lock);
    const double now = g.fr ? *g.fr->gms : 0.0;
    const HWND game = g.fr && g_player && GetTickCount64() - g_fedAt < 2000 && AoAlive(&a, now, g_set.v[AOS_LINES], g_set.v[AOS_LIFE]) ? N3PicGameWindow() : nullptr;
    if (!game) { N3PicHide(&g.pic); return; }
    RECT c;
    GetClientRect(game, &c);
    const AoLook k = AoLookFor(BnGeom(c.right, c.bottom, 0, 0).fontPx, g_set.v[AOS_LINES], N3OvpGet(&g_place, N3OVP_SIZE));
    int x, y;
    AoPlace(c.right, c.bottom, N3OvpGet(&g_place, N3OVP_X), N3OvpGet(&g_place, N3OVP_Y), &k, &x, &y);
    const LONG ver = g_ver; const DWORD t = GetTickCount();
    const bool paint = ver != g.ver || t - g.drawn >= (AoAnimating(&a, now) ? 15u : 250u) || !N3PicUp(&g.pic);  // the fade: 4 times a second
    if (paint) { g.ver = ver; g.drawn = t; }
    Picture pic = {&k, &a, now};
    g.pic.see = N3OvpGet(&g_place, N3OVP_OPACITY);
    N3PicShow(&g.pic, game, x, y, k.w, k.h, paint, Paint, &pic);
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
    if (!pressed || !N3PicGameWindow()) return;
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
    GrAheadStart("AttackNames");  // no game code search on a game thread later
    g_core = api;
    lg_bind(api, "AttackNames");
    OwnIniPath((const void*)&Run, "Nioh3AttackNames.ini", g_set.ini);
    if (!N3HudPartAdd((const N3HudPartsApi*)N3SvcGet(api, N3_HUDPARTS_SVC, 1), N3HUD_P_ATTACKS, "Attack names", g_set.ini, "AttackNames", k_hud, (int)(sizeof k_hud / sizeof *k_hud)))
        Log("HUD layout: the Menu tool is missing or older (Mods\\Tools\\Menu, service 'hudparts'): the Attack names are not in it");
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
