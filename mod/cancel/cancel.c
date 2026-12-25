// Nioh3Cancel.dll - Cancel: break off an attack at any time with a dodge, Mist or a block. Each has its own switch.
//
// The game itself decides when a move may turn into another one (cn_sites.h says how). For the player, and only for the actions that are
// switched on, the mod says "now" where the game says "not yet". The dodge, the Mist and the block are the game's own: same Ki, same
// i-frames, same speed. No code of the game is changed: two entries of the controllers' function table lead through the two hooks below.
//
// Another Cancel mod (cancel.asi) changes the code of the key scan. When it is there, or when those bytes are not the game's own, this mod
// does nothing and says so on its tab.
//
// Threads: a worker finds the places once the game's code is unpacked and ends. The Core tick (game thread, every frame) reads the ini and
// the hotkey and decides who the player is and whether the mod may act. The hooks only read that decision.
// No other mod is needed. Settings: its own Nioh3Cancel.ini next to the DLL.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "../common/gamerva.h"
#include "../common/code_wait.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3Cancel"
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/own_ini.h"
#include "../common/mod_tick.h"
#include "../common/input_link.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/page_kit.h"
#include "../shared/pattern_skip.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "cn_calc.h"
#include "cn_sites.h"

#define CN_MOD "Cancel"
typedef uint8_t (*CnCondFn)(uint64_t ctrl, const uint16_t* key);
typedef int (*CnKeepFn)(uint64_t ctrl, const uint16_t* key, uint8_t slot);

// found by the worker, written before g_cn_places
static const uint8_t* g_cn_scan;        // the first of the two places in the key scan
static uint64_t* g_cn_table;            // the controllers' function table
static volatile LONG g_cn_places;       // 0 searching, 1 found, -1 not found
static volatile LONG g_cn_module;       // 1 = cancel.asi is loaded

static CnCondFn g_cn_cond;              // the game's own two, set before the table is changed
static CnKeepFn g_cn_keep;
static int g_cn_hook;                   // tick only: 0 not yet, 1 in, -1 refused
static char g_cn_ini[MAX_PATH];

// what the hooks go by; written by the tick only
static volatile LONG g_cn_act;          // the actions let through right now (CnMask), 0 = none
static volatile uint64_t g_cn_player;
static volatile LONG g_cn_count[CN_KINDS];  // how often a "not yet" became a "now", for the log
static LONG g_cn_mask;                  // the switches
static int g_cn_paused;
static volatile LONG g_cn_state = CNS_WAIT;

static inline int CnMine(uint64_t ctrl, const uint16_t* key, const void* from, unsigned ret) {
    const LONG act = g_cn_act;
    return act && from == (const void*)(g_cn_scan + ret) && CnWants(*key, (unsigned)act) && g_cn_player && *(volatile uint64_t*)(ctrl + CN_CHR) == g_cn_player && MtModOn();
}
// The game's own answer comes first: it has read from ctrl and key by then.
static __attribute__((noinline)) uint8_t CnCondHook(uint64_t ctrl, const uint16_t* key) {
    const void* const from = __builtin_return_address(0);
    const uint8_t r = g_cn_cond(ctrl, key);
    if (r || !CnMine(ctrl, key, from, CN_RET1)) return r;
    InterlockedIncrement(&g_cn_count[CnKind(*key)]);
    return 1;
}
// Only Mist: its key waits for the end of the attack otherwise. A dodge or block that the game keeps for later stays that way.
static __attribute__((noinline)) int CnKeepHook(uint64_t ctrl, const uint16_t* key, uint8_t slot) {
    if (*key == CN_ACT_MIST && CnMine(ctrl, key, __builtin_return_address(0), CN_RET2)) return 1;
    return g_cn_keep(ctrl, key, slot);
}

// The one function table with both functions at their places, in the parts of the image that hold data.
static __attribute__((noinline)) uint64_t* CnTable(uint64_t cond, uint64_t keep, int* n) {
    const IMAGE_NT_HEADERS64* nt = GrNt();
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    uint64_t* hit = 0;
    *n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const DWORD c = s[i].Characteristics;
        if (c & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_DISCARDABLE) || !(c & IMAGE_SCN_MEM_READ)) continue;
        const uint8_t* const at = (const uint8_t*)(B + s[i].VirtualAddress);
        const size_t size = s[i].Misc.VirtualSize;
        __try {
            for (size_t o = CN_SLOT_COND; o + 8 <= size; o += 8)
                if (*(const uint64_t*)(at + o) == cond && *(const uint64_t*)(at + o - CN_SLOT_COND + CN_SLOT_KEEP) == keep) { hit = (uint64_t*)(at + o - CN_SLOT_COND); ++*n; }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    return hit;
}
static const uint8_t* CnOne(const char* pat) {
    GrPat p; const uint8_t* at = 0;
    return GrParse(pat, &p) && GrScan(&p, &at) == 1 ? at : 0;
}
static int CnFind(const char** bad) {
    const uint8_t *const scan = CnOne(CN_SCAN), *const cond = CnOne(CN_COND), *const keep = CnOne(CN_KEEP);
    if (!scan) { *bad = "key scan"; return 0; }
    if (!cond) { *bad = "key conditions"; return 0; }
    if (!keep) { *bad = "key kept for later"; return 0; }
    int n;
    uint64_t* const t = CnTable((uint64_t)(uintptr_t)cond, (uint64_t)(uintptr_t)keep, &n);
    if (n != 1) { *bad = "controller table"; return 0; }
    g_cn_scan = scan - CN_SCAN_AT; g_cn_table = t;
    return 1;
}
static DWORD WINAPI CnWorker(LPVOID p) {
    (void)p;
    GrWaitCode(CN_MOD);  // an address looked up while the game's code is still packed stays lost
    GrVerify();
    if (GetModuleHandleW(L"cancel.asi")) InterlockedExchange(&g_cn_module, 1);
    const char* bad = "";
    const int ok = CnFind(&bad);
    if (ok) Log("found: key scan +%llX, controller table +%llX", (unsigned long long)((uintptr_t)g_cn_scan - B), (unsigned long long)((uintptr_t)g_cn_table - B));
    else { Log("not found on this game version: %s. The mod does nothing", bad); PSkip_Off(CN_MOD, bad, NULL); }
    InterlockedExchange(&g_cn_places, ok ? 1 : -1);
    return 0;
}

static int CnSwapSlot(unsigned slot, void* hook) {
    uint64_t* const at = g_cn_table + slot / 8;
    const uint64_t old = *at, to = (uint64_t)(uintptr_t)hook;
    return HcSwap((uint8_t*)at, (const uint8_t*)&old, (const uint8_t*)&to, 8) == HC_OK;  // one aligned write: the game sees the old or the new one
}
// Both entries or none. They stay in: with nothing switched on they hand every question on to the game.
static int CnHook(void) {
    uint64_t* const c = g_cn_table + CN_SLOT_COND / 8;
    uint64_t* const k = g_cn_table + CN_SLOT_KEEP / 8;
    if (g_mt_core->hook_claim && (!g_mt_core->hook_claim((uintptr_t)c, 8, CN_MOD) || !g_mt_core->hook_claim((uintptr_t)k, 8, CN_MOD))) { Log("another mod owns the controller table: nothing changed, the mod does nothing"); return -1; }
    g_cn_cond = (CnCondFn)(uintptr_t)*c;
    g_cn_keep = (CnKeepFn)(uintptr_t)*k;
    MemoryBarrier();
    if (!CnSwapSlot(CN_SLOT_KEEP, (void*)CnKeepHook)) { Log("the controller table could not be changed: the mod does nothing"); return -1; }
    if (!CnSwapSlot(CN_SLOT_COND, (void*)CnCondHook)) {
        CnSwapSlot(CN_SLOT_KEEP, (void*)(uintptr_t)g_cn_keep);
        Log("the controller table could not be changed: the mod does nothing");
        return -1;
    }
    Log("hooked");
    return 1;
}

static void CnLoadIni(void) {
    static int said;
    const LONG m = (LONG)CnMask(GetPrivateProfileIntA(CN_MOD, "Dodge", 1, g_cn_ini) != 0, GetPrivateProfileIntA(CN_MOD, "Mist", 1, g_cn_ini) != 0, GetPrivateProfileIntA(CN_MOD, "Block", 0, g_cn_ini) != 0);
    if (said && m == g_cn_mask) return;
    said = 1; g_cn_mask = m;
    Log("settings: Dodge %s, Mist %s, Block %s", m >> CN_DODGE & 1 ? "on" : "off", m >> CN_MIST & 1 ? "on" : "off", m >> CN_BLOCK & 1 ? "on" : "off");
}
// The menu and Mod Forge write the ini: it is read when its time changed. The time is taken first, so a write in between is seen next time.
static void CnIniTick(void) {
    static int read; static FILETIME seen;
    WIN32_FILE_ATTRIBUTE_DATA a; FILETIME w = {0, 0};
    if (GetFileAttributesExA(g_cn_ini, GetFileExInfoStandard, &a)) w = a.ftLastWriteTime;
    if (read && !memcmp(&w, &seen, sizeof w)) return;
    read = 1; seen = w; CnLoadIni();
}
static void CnSay(const char* text) {  // a short line on the game picture
    const N3OverlayApi* ov = (const N3OverlayApi*)MtSvc(N3_OVERLAY_SVC, 1);
    if (ov && N3_SVC_HAS(ov, N3OverlayApi, toast) && ov->toast) ov->toast(text, RGB(0xFF, 0xD2, 0x7A), 2000);
    Log("%s", text);
}

// The mod's own page: why it is on or off. The row that opens it says it in short, so its title changes with the state.
static void CnRows(N3Pk* k, int page, N3PkSink* s) {
    (void)k; (void)page;
    const int st = (int)g_cn_state;
    n3pk_title(s, "%s", CnTitle(st));
    for (int i = 0; i < 2; ++i) if (CnWhy(st, i)[0]) n3pk_note(s, 0x00DEE9EF, "%s", CnWhy(st, i));
}
static void CnActRow(N3Pk* k, int page, int id, uint32_t a) { (void)k; (void)page; (void)id; (void)a; }
static const N3PkDef kCnDef = {CnRows, CnActRow, 0, 0};
static N3Pk g_cn_kit;
N3PK_PROVIDER(CnPages, g_cn_kit, CN_MOD, "Status")
static N3PageProvider g_cn_page;

static void CnCounts(DWORD now) {
    static LONG said; static DWORD at; static int lines;
    const LONG all = g_cn_count[CN_DODGE] + g_cn_count[CN_MIST] + g_cn_count[CN_BLOCK];
    if (all == said || now - at < 5000 || lines >= 200) return;
    said = all; at = now; ++lines;
    Log("let through so far: dodge %ld, mist %ld, block %ld", g_cn_count[CN_DODGE], g_cn_count[CN_MIST], g_cn_count[CN_BLOCK]);
}
static void CnTick(void* ctx) {  // every frame, also while the Mods page has the mod off
    static DWORD tIni, tLook; static int state = -1, other = -1; static N3Key key;
    (void)ctx;
    const DWORD now = GetTickCount();
    const int pressed = N3KeyPressed(&key, CN_MOD, CN_MOD, "Hotkey") != 0;  // asked while off too: an old press must not count later
    { const char* why = N3InputWhy(); if (why) Log("%s", why); }  // the cancels work without the Input tool, only the hotkey does not
    if (!MtModOn()) { InterlockedExchange(&g_cn_act, 0); return; }
    if (!tIni || now - tIni >= 500) { tIni = now | 1; CnIniTick(); }
    CnIn in = {(unsigned)g_cn_mask, 0, (int)g_cn_places, 0, g_cn_hook, 0};
    if (in.places == 1 && (other < 0 || now - tLook >= 500)) { tLook = now; other = !CnStock(g_cn_scan); }  // the other mod may come later than this one
    in.other = g_cn_module || other == 1;
    if (in.places == 1 && !in.other && in.mask && !g_cn_hook) in.hook = g_cn_hook = CnHook();
    if (pressed && !MtMenuOpen() && in.mask && g_cn_hook == 1 && !in.other) { g_cn_paused = !g_cn_paused; CnSay(g_cn_paused ? "Cancel: paused" : "Cancel: on"); }
    in.paused = g_cn_paused;
    const uint64_t me = in.places == 1 ? PlayerChar() : 0;
    if (me != g_cn_player) { InterlockedExchange(&g_cn_act, 0); g_cn_player = me; }
    in.player = me != 0;
    const int s = CnState(&in);
    InterlockedExchange(&g_cn_act, s == CNS_ON ? (LONG)in.mask : 0);
    if (s != state) {
        static int lines;
        state = s;
        InterlockedExchange(&g_cn_state, s);
        InterlockedExchangePointer((void* volatile*)&g_cn_page.title, (void*)CnTitle(s));
        if (lines++ < 200) Log("%s. %s", CnTitle(s), CnWhy(s, 0));
    }
    CnCounts(now);
}

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, CN_MOD, Log);
    OwnIniPath((const void*)&CnTick, "Nioh3Cancel.ini", g_cn_ini);
    if (!MtStart(api, CN_MOD, 425, CnTick, 0)) return 7;
    n3pk_init(&g_cn_kit, &kCnDef);
    g_cn_page = CnPages_provider;
    g_cn_page.title = CnTitle(CNS_WAIT);
    if (g_mt_core->svc_publish) g_mt_core->svc_publish("page.Cancel", N3PAGES_VERSION, &g_cn_page, (uint32_t)sizeof g_cn_page, CN_MOD);
    HANDLE t = CreateThread(0, 0, CnWorker, 0, 0, 0);
    if (t) CloseHandle(t); else { Log("could not start (thread, error %lu): the mod does nothing", GetLastError()); InterlockedExchange(&g_cn_places, -1); }
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, Log);
        g_gr_mod = CN_MOD;
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
