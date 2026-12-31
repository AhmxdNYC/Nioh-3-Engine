// Nioh3GameState.dll - the GameState tool (service "gamestate", shared/abi/gamestate_abi.h; spec tools/README-tools.md).
// Hidden tool (Mods\Tools\GameState, Tool=1): no tab, no [Mods] switch, one setting ([Menu] PauseHintFlags in Nioh3GameState.ini
// beside the DLL, read once at start; its menu row: gs_row.h). It tells any module whether a game menu, a pause
// or a loading screen is up. It patches nothing and writes no game memory.
//  - Nobody using it: no thread, no scan, no tick. The first use starts one search thread (byte patterns, gamestate_sites.h) that
//    waits for the game code to be decrypted.
//  - The sampled state is driven by Core's per-frame tick while somebody holds svc_acquire("gamestate"), or by a host that calls
//    sample() itself (then the tick stands down for the session, so there is only one clock for the debounce).
//  - Rules: gamestate_calc.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../common/gamerva.h"
#include "../../common/code_wait.h"
#include "../../shared/pattern_skip.h"
#include "../../n3engine/src/core_api.h"
#include "../../shared/start_line.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/gamestate_abi.h"
#include "../../shared/session_ctx.h"
#include "gamestate_calc.h"
#include "gamestate_sites.h"
#include "gs_row.h"
#include "../../shared/n3abort.h"

static const Nioh3CoreApi* g_core;
static void Log(int lvl, const char* fmt, ...) {
    char m[400];
    va_list a;
    if (!g_core || !g_core->log) return;
    va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a);
    g_core->log("GameState", lvl, "%s", m);
}

// ---- what the search found (written once, before g_caps is published) ----
typedef unsigned char (*GsBoolFn)(void);
static struct {
    GsLayout lay;
    uintptr_t mainPtr;             // -> GameMain*
    uintptr_t menuA, menuB;        // the two getters
    uintptr_t menuPtr;             // -> the screen manager menuA reads without a null check
    uintptr_t ctlPtr, inputPtr;    // -> the control-off manager, -> the input manager
} g_at;
static volatile LONG g_caps;       // N3GS_CAP_*
static volatile LONG g_started;    // the search thread was started

static uint32_t Rva(uintptr_t a) { return (uint32_t)(a - g_gr_base); }
static uintptr_t Target(uintptr_t insn, int dispOff, int len) {  // rip-relative operand
    int32_t d;
    memcpy(&d, (const void*)(insn + dispOff), 4);
    return insn + len + (intptr_t)d;
}
static int InData(uintptr_t a) {  // a pointer slot in a writable, not executable section of the game image
    const IMAGE_NT_HEADERS64* nt = GrNt();
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k) {
        const uintptr_t lo = g_gr_base + s[k].VirtualAddress;
        if ((s[k].Characteristics & IMAGE_SCN_MEM_WRITE) && !(s[k].Characteristics & IMAGE_SCN_MEM_EXECUTE) && a >= lo &&
            a + 8 <= lo + s[k].Misc.VirtualSize)
            return 1;
    }
    return 0;
}
static int FindSite(int i, uintptr_t* at) {  // number of matches (2 = more than one), -1 = not readable
    GrPat p;
    const uint8_t* hit = 0;
    const int n = GrParse(kGsSites[i].pat, &p) ? GrScan(&p, &hit) : -1;
    *at = n == 1 ? (uintptr_t)hit : 0;
    return n;
}

static uint32_t UseSites(const uintptr_t* s) {  // matched sites -> addresses; returns the caps
    uint32_t caps = 0;
    if (s[GSS_MAIN] && s[GSS_STOP] && s[GSS_FRAME]) {
        g_at.mainPtr = Target(s[GSS_MAIN], 3, 7);
        if (InData(g_at.mainPtr) && GsLayoutFrom((const uint8_t*)s[GSS_STOP], (const uint8_t*)s[GSS_FRAME], &g_at.lay)) caps |= N3GS_CAP_FLAGS;
    }
    if (s[GSS_MENU_A] && s[GSS_MENU_B]) {
        g_at.menuA = s[GSS_MENU_A];
        g_at.menuB = s[GSS_MENU_B];
        g_at.menuPtr = Target(g_at.menuA, 9, 13);
        if (InData(g_at.menuPtr) && InData(Target(g_at.menuB, 3, 7))) caps |= N3GS_CAP_MENU;
    }
    if (s[GSS_CTL] && s[GSS_CTL2]) {
        g_at.ctlPtr = Target(s[GSS_CTL], 3, 7);
        if (InData(g_at.ctlPtr) && Target(s[GSS_CTL2], 3, 7) == g_at.ctlPtr) caps |= N3GS_CAP_CONTROL;
    }
    if (s[GSS_BLK_SET] && s[GSS_BLK_ADD] && (s[GSS_BLK_GATE] || s[GSS_BLK_GATE2])) {
        g_at.inputPtr = Target(s[GSS_BLK_SET], 8, 12);
        if (InData(g_at.inputPtr) && Target(s[GSS_BLK_SET], 22, 26) == s[GSS_BLK_ADD]) caps |= N3GS_CAP_BLOCKS;
    }
    return caps;
}
static void LogSearch(uint32_t caps, const int* n, unsigned ms, const char* why) {  // why: the code may still be packed (null = it is not)
    static const struct { uint32_t cap; const char* what; } kSig[] = {
        {N3GS_CAP_FLAGS, "pause and loading flags"}, {N3GS_CAP_MENU, "game menu signal"},
        {N3GS_CAP_CONTROL, "control-off signal"}, {N3GS_CAP_BLOCKS, "input-block list"}};
    char miss[200] = "";
    for (int i = 0; i < GSS_N; ++i)
        if (n[i] != 1) {
            if (i == GSS_BLK_GATE && n[GSS_BLK_GATE2] == 1) continue;
            if (i == GSS_BLK_GATE2 && n[GSS_BLK_GATE] == 1) continue;
            const size_t l = strlen(miss);
            snprintf(miss + l, sizeof miss - l, " %s (%s)", kGsSites[i].name, n[i] > 1 ? "more than one match" : "no match");
        }
    Log(miss[0] ? N3_LOG_WARN : N3_LOG_INFO, "GAMESTATE: game code searched in %u ms, sites not found:%s", ms, miss[0] ? miss : " none");
    for (int i = 0; i < 4; ++i) {
        if (caps & kSig[i].cap) continue;
        Log(N3_LOG_WARN, "GAMESTATE: %s: %s, reported as unknown", kSig[i].what, why ? why : "not on this game version");
        PSkip_Off("GameState", kSig[i].what, NULL);
    }
    if (caps & N3GS_CAP_FLAGS)
        Log(N3_LOG_INFO, "GAMESTATE: pause and loading flags found (main +%X, stop bytes at %X, frames at %X)", Rva(g_at.mainPtr), g_at.lay.stop, g_at.lay.frame);
    if (caps & N3GS_CAP_MENU) Log(N3_LOG_INFO, "GAMESTATE: game menu signal found (+%X, +%X)", Rva(g_at.menuA), Rva(g_at.menuB));
    if (caps & N3GS_CAP_CONTROL) Log(N3_LOG_INFO, "GAMESTATE: control-off signal found (+%X)", Rva(g_at.ctlPtr));
    if (caps & N3GS_CAP_BLOCKS) Log(N3_LOG_INFO, "GAMESTATE: input-block list found (+%X)", Rva(g_at.inputPtr));
}
static void GrLog(const char* fmt, ...) {
    char m[400];
    va_list a;
    va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a);
    Log(N3_LOG_INFO, "%s", m);
}
// waits for the game's code, then looks for every site once
static DWORD WINAPI SearchThread(LPVOID arg) {
    uintptr_t at[GSS_N] = {0};
    int n[GSS_N] = {0};
    (void)arg;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    const char* why = GrWaitCode("GAMESTATE");
    const DWORD t0 = GetTickCount();
    for (int i = 0; i < GSS_N; ++i) n[i] = FindSite(i, &at[i]);
    const uint32_t caps = UseSites(at);
    LogSearch(caps, n, (unsigned)(GetTickCount() - t0), why);
    InterlockedExchange(&g_caps, (LONG)(caps | N3GS_CAP_SEARCHED));
    return 0;
}
static uint32_t Caps(void) {
    if (!g_started && !InterlockedExchange(&g_started, 1)) {
        HANDLE t = CreateThread(NULL, 0, SearchThread, NULL, 0, NULL);
        if (t) CloseHandle(t);
        else { Log(N3_LOG_ERROR, "GAMESTATE: search thread failed (%lu), tried again on the next use", GetLastError()); InterlockedExchange(&g_started, 0); }
    }
    return (uint32_t)g_caps;
}

// ---- guarded game reads ----
static __attribute__((noinline)) int ReadStop(uint8_t* flags, uint32_t* frame) {
    __try {
        const uint8_t* g = *(const uint8_t* volatile*)g_at.mainPtr;
        uint8_t f = 0;
        if ((uintptr_t)g < 0x10000) return 0;
        for (int i = 0; i < 6; ++i) if (((const volatile uint8_t*)g)[g_at.lay.stop + i]) f |= (uint8_t)(1u << i);
        *frame = *(const volatile uint32_t*)(g + g_at.lay.frame);
        *flags = f;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// bit 0 / bit 1 = getter A / B says open; -1 = the call faulted. A is only called once its screen manager exists.
static __attribute__((noinline)) int CallMenu(void) {
    __try {
        int r = 0;
        if (*(const uintptr_t volatile*)g_at.menuPtr >= 0x10000 && ((GsBoolFn)g_at.menuA)()) r |= 1;
        if (((GsBoolFn)g_at.menuB)()) r |= 2;
        return r;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// manager +0x34 = OR of the active reasons' masks; list = the active reason ids (+0x18 pairs, +0x20 count), for the log
static __attribute__((noinline)) int ReadControl(uint32_t* mask, char* list, size_t cap) {
    __try {
        const uint8_t* m = *(const uint8_t* volatile*)g_at.ctlPtr;
        if (list) list[0] = 0;
        if ((uintptr_t)m < 0x10000) return 0;
        *mask = *(const volatile uint32_t*)(m + 0x34);
        if (list && *mask) {
            const uint8_t* p = *(const uint8_t* const*)(m + 0x18);
            const uint64_t n = *(const uint64_t*)(m + 0x20);
            for (uint64_t i = 0; (uintptr_t)p >= 0x10000 && n <= 256 && i < n; ++i)
                if (p[2 * i + 1]) { const size_t l = strlen(list); snprintf(list + l, cap - l, " %02X", p[2 * i]); }
        }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// entries {u32 screen, u32 type} of the input-block list: count, -1 = no manager yet, -2 = faulted; e = the first 6
static __attribute__((noinline)) int ReadBlocks(uint32_t e[12], int* stick) {
    __try {
        const uint8_t* m = *(const uint8_t* volatile*)g_at.inputPtr;
        if (!m) return -1;
        const uint32_t* b = *(const uint32_t* const*)(m + 0x4E0 + 0xF0);
        const uint32_t* end = *(const uint32_t* const*)(m + 0x4E0 + 0xF8);
        const int64_t n = b && end >= b ? (int64_t)(end - b) / 2 : 0;
        for (int64_t i = 0; i < n && i < 256; ++i) {
            if (i < 6) { e[i * 2] = b[i * 2]; e[i * 2 + 1] = b[i * 2 + 1]; }
            if (b[i * 2 + 1] == GS_STICK_BLOCK) *stick = 1;
        }
        return n > 0x7FFFFFFF ? 0x7FFFFFFF : (int)n;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
}

// ---- the sampled state ----
static SRWLOCK g_lock = SRWLOCK_INIT;     // g_out, g_outAt: held for a copy only, never over a game call
static N3GameState g_out;
static uint64_t g_outAt;
static volatile LONG g_busy;              // one sampler at a time; everything below down to g_ownDriver belongs to it
static GsMem g_mem;
static int g_menuOff, g_blkOff;           // faulted: off for this session
static volatile LONG g_ownDriver;         // a host calls sample(): the Core tick stands down
static LONG g_setting = N3GS_STOP_PAUSED;  // the player's PauseHintFlags; written in Init, before the service is published
static volatile LONG g_mask = N3GS_STOP_PAUSED;

static void LogChanges(const GsIn* in, int menu, const N3GameState* o, const uint32_t* e, const char* reasons) {
    static int lFlags = -2, lMenu = -2, lWhy = -2, nFlags, nMenu, nCtl, nBlk, nWhy, ctlSeen;
    static uint32_t lCtl;
    static uint64_t lBlk;
    static const char* const kWhy[] = {"unknown", "none", "game menu", "paused", "loading"};
    if (in->flagsOk && in->flags != lFlags) {
        lFlags = in->flags;
        if (nFlags < 200) {  // by the names PauseHintFlags takes
            char l[32] = "";
            for (unsigned i = 0; i < 6; ++i) if (in->flags & (1u << i)) { const size_t k = strlen(l); snprintf(l + k, sizeof l - k, " %X", 0x588u + i); }
            Log(N3_LOG_INFO, "GAMESTATE: stop flags now:%s%s", l[0] ? l : " none", ++nFlags == 200 ? " (no further lines)" : "");
        }
    }
    if (in->menuOk && menu != lMenu) {
        lMenu = menu;
        if (nMenu < 200) Log(N3_LOG_INFO, "GAMESTATE: game menu signal now %s (%d)%s", menu ? "OPEN" : "closed", menu, ++nMenu == 200 ? " (no further lines)" : "");
    }
    if (in->ctlOk && (!ctlSeen || in->ctlMask != lCtl)) {
        ctlSeen = 1;
        lCtl = in->ctlMask;
        if (nCtl < 200) Log(N3_LOG_INFO, "GAMESTATE: control-off now %s (mask %X, reasons:%s)%s", (lCtl & 1u) ? "ON" : "off", lCtl, reasons[0] ? reasons : " none", ++nCtl == 200 ? " (no further lines)" : "");
    }
    if (in->blocks >= 0) {
        uint64_t h = (uint64_t)in->blocks * 0x9E3779B97F4A7C15ull + 1;
        for (int i = 0; i < 12; ++i) h = (h ^ e[i]) * 0x100000001B3ull;
        if (h != lBlk) {
            lBlk = h;
            if (nBlk < 600) {
                char l[160] = "";
                for (int i = 0; i < in->blocks && i < 6; ++i) { const size_t k = strlen(l); snprintf(l + k, sizeof l - k, " %X/%u", e[i * 2], e[i * 2 + 1]); }
                Log(N3_LOG_INFO, "GAMESTATE: input blocks %d:%s%s%s", in->blocks, l, in->blocks > 6 ? " ..." : "", ++nBlk == 600 ? " (no further lines)" : "");
            }
        }
    }
    if (o->reason != lWhy) {
        lWhy = o->reason;
        if (nWhy < 200) Log(N3_LOG_INFO, "GAMESTATE: state now %s%s", kWhy[o->reason + 1], ++nWhy == 200 ? " (no further lines)" : "");
    }
}
static int32_t TakeSample(void) {
    const uint32_t caps = Caps();
    static uint32_t lastCtl = 0;
    GsIn in = {0};
    N3GameState o = {0};
    uint32_t e[12] = {0};
    char reasons[96] = "";
    int menu = 0;
    if (!(caps & ~N3GS_CAP_SEARCHED)) return 0;
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return 0;
    const uint64_t t = GetTickCount64();
    if (caps & N3GS_CAP_FLAGS) in.flagsOk = ReadStop(&in.flags, &in.frame);
    if ((caps & N3GS_CAP_MENU) && !g_menuOff) {
        menu = CallMenu();
        if (menu < 0) { g_menuOff = 1; Log(N3_LOG_WARN, "GAMESTATE: the game menu signal faulted: unknown for this session"); }
        else { in.menuOk = 1; in.menuNow = menu != 0; }
    }
    if (caps & N3GS_CAP_CONTROL) {
        in.ctlOk = ReadControl(&in.ctlMask, NULL, 0);
        if (in.ctlOk && in.ctlMask != lastCtl) { lastCtl = in.ctlMask; ReadControl(&lastCtl, reasons, sizeof reasons); lastCtl = in.ctlMask; }
    }
    in.blocks = -1;
    if ((caps & N3GS_CAP_BLOCKS) && !g_blkOff) {
        in.blocks = ReadBlocks(e, &in.stickBlock);
        if (in.blocks == -2) { in.blocks = -1; in.stickBlock = 0; g_blkOff = 1; Log(N3_LOG_WARN, "GAMESTATE: the input-block list faulted: unknown for this session"); }
    }
    GsStep(&g_mem, &in, (uint32_t)g_mask, t, &o);
    LogChanges(&in, menu, &o, e, reasons);
    AcquireSRWLockExclusive(&g_lock);
    o.size = sizeof o;
    o.samples = g_out.samples + 1;
    g_out = o;
    g_outAt = t;
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedExchange(&g_busy, 0);
    return 1;
}

// ---- the table ----
static int32_t GsGet(N3GameState* out) {
    N3GameState s;
    uint64_t at;
    if (!out || out->size < 8) return 0;
    Caps();
    AcquireSRWLockShared(&g_lock);
    s = g_out;
    at = g_outAt;
    ReleaseSRWLockShared(&g_lock);
    if (!s.samples) GsUnknown(&s);
    else { const uint64_t d = GetTickCount64() - at; s.age_ms = d > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)d; }
    const uint32_t want = out->size;
    memcpy(out, &s, want < sizeof s ? want : sizeof s);
    out->size = want;
    return s.samples != 0;
}
static int32_t GsStopFlags(void) {
    uint8_t f = 0;
    uint32_t fr = 0;
    return (Caps() & N3GS_CAP_FLAGS) && ReadStop(&f, &fr) ? (int32_t)f : -1;
}
static int32_t GsMenuNow(void) {  // its own fault count: a caller on another thread never turns the sampled signal off
    static volatile LONG faults;
    if (!(Caps() & N3GS_CAP_MENU) || faults >= 40) return -1;
    const int r = CallMenu();
    if (r >= 0) { if (faults) InterlockedExchange(&faults, 0); }
    else if (InterlockedIncrement(&faults) == 40) Log(N3_LOG_WARN, "GAMESTATE: menu_now faulted 40 times in a row: unknown for this session");
    return r;
}
static int32_t GsSample(void) {
    if (!g_ownDriver && !InterlockedExchange(&g_ownDriver, 1)) Log(N3_LOG_INFO, "GAMESTATE: a host takes the samples from now on");
    return TakeSample();
}
static uint32_t GsPauseMask(uint32_t mask) {
    const LONG m = (mask & 0x3Fu) ? (LONG)(mask & 0x3Fu) : g_setting;
    if (InterlockedExchange(&g_mask, m) != m) Log(N3_LOG_INFO, "GAMESTATE: stop flags that count as paused: %02lX", m);
    return (uint32_t)m;
}
static volatile LONG64 g_formAt;  // GetTickCount64 of the last form_set(1), 0 = no form
static void GsFormSet(int32_t on) { InterlockedExchange64(&g_formAt, on ? (LONG64)GetTickCount64() : 0); }
static int32_t GsFormOn(void) {
    const LONG64 at = InterlockedCompareExchange64(&g_formAt, 0, 0);
    return at && (LONG64)GetTickCount64() - at < N3GS_FORM_MS;
}
// ---- version 3: shared fight-session broker (mirrors to Core ctx for Menu & Trips tools) ----
static SRWLOCK g_sessLock = SRWLOCK_INIT;
static int32_t g_sessMode, g_sessActive;
static uint64_t g_sessAt;
static volatile LONG64 g_fightHeldAt, g_matchHeldAt;
static void GsSessionSet(int32_t mode, int32_t active, int32_t fight_held) {
    const uint64_t now = GetTickCount64();
    AcquireSRWLockExclusive(&g_sessLock);
    g_sessMode = mode;
    g_sessActive = active;
    g_sessAt = now;
    ReleaseSRWLockExclusive(&g_sessLock);
    InterlockedExchange64(&g_fightHeldAt, fight_held ? (LONG64)now : 0);
    if (g_core && g_core->ctx_set) {
        g_core->ctx_set(N3CTX_SESSION_MODE, mode);
        g_core->ctx_set(N3CTX_TR_ACTIVE, active);
        g_core->ctx_set(N3CTX_FIGHT_HELD, fight_held ? (int64_t)now : 0);
        g_core->ctx_set(N3CTX_TR_BEAT, (int64_t)now);
    }
}
static int32_t GsSessionGet(int32_t* mode, int32_t* active) {
    int32_t m, a;
    uint64_t at;
    AcquireSRWLockShared(&g_sessLock);
    m = g_sessMode; a = g_sessActive; at = g_sessAt;
    ReleaseSRWLockShared(&g_sessLock);
    const int live = N3SessStampLive((int64_t)at, GetTickCount64(), N3GS_SESS_FRESH_MS);
    if (mode) *mode = live ? m : -1;
    if (active) *active = live ? a : -1;
    return live;
}
static int32_t GsFightHeldOn(void) {
    const LONG64 at = InterlockedCompareExchange64(&g_fightHeldAt, 0, 0);
    return N3SessStampLive(at, GetTickCount64(), N3GS_SESS_FRESH_MS);
}
static void GsMatchHeldSet(int32_t on) {
    const uint64_t now = GetTickCount64();
    InterlockedExchange64(&g_matchHeldAt, on ? (LONG64)now : 0);
    if (g_core && g_core->ctx_set) g_core->ctx_set(N3CTX_MATCH_HELD, on ? (int64_t)now : 0);
}
static int32_t GsMatchHeldOn(void) {
    const LONG64 at = InterlockedCompareExchange64(&g_matchHeldAt, 0, 0);
    return N3SessStampLive(at, GetTickCount64(), N3GS_SESS_FRESH_MS);
}
static const N3GameStateApi g_api = {N3_SVC_HDR(N3GameStateApi, N3_GAMESTATE_VERSION), Caps, GsGet, GsStopFlags, GsMenuNow, GsSample, GsPauseMask, GsFormSet, GsFormOn,
                                     GsSessionSet, GsSessionGet, GsFightHeldOn, GsMatchHeldSet, GsMatchHeldOn};

static volatile long g_gate;  // the tick runs while somebody holds the service
static void Tick(void* ctx) { (void)ctx; if (!g_ownDriver) TakeSample(); }
static void Refs(void* ctx, int refs) {
    static volatile LONG once;
    (void)ctx;
    InterlockedExchange(&g_gate, refs > 0);
    if (refs <= 0) return;
    Caps();
    if (!InterlockedExchange(&once, 1) && !g_core->tick_add(-200, Tick, NULL, &g_gate, "GameState"))
        Log(N3_LOG_WARN, "GAMESTATE: Core tick refused: the state is sampled only by a host");
}

static void ReadSetting(void) {
    HMODULE self = NULL;
    wchar_t ini[MAX_PATH];
    char v[96];
    wchar_t w[96];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(uintptr_t)&ReadSetting, &self)) return;
    const DWORD n = GetModuleFileNameW(self, ini, MAX_PATH);
    wchar_t* dot = n && n < MAX_PATH ? wcsrchr(ini, L'.') : NULL;
    if (!dot || dot + 5 > ini + MAX_PATH) return;
    memcpy(dot, L".ini", 5 * sizeof *dot);
    GetPrivateProfileStringW(L"Menu", L"PauseHintFlags", L"58B 58C", w, 96, ini);
    for (int i = 0; i < 96; ++i) { v[i] = w[i] < 128 ? (char)w[i] : '?'; if (!w[i]) break; }
    snprintf(g_gsRowValue, sizeof g_gsRowValue, "%.63s", v);
    g_setting = (LONG)GsPauseSetting(v);
    g_mask = g_setting;
    if (g_setting != N3GS_STOP_PAUSED) Log(N3_LOG_INFO, "GAMESTATE: PauseHintFlags = %s: stop flags that count as paused: %02lX", v, g_setting);
}

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_CORE(api);
    N3Abort_Install(api, "GameState", NULL);
    g_core = api;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish || !api->svc_watch || !api->tick_add || !api->game_base || !api->game_base()) return N3_CANNOT_WORK(api, "this Core.dll is too old for tools (version 4 needed)");
    GrInit(api->game_base(), GrLog);  // the executable sections, from the PE header only (the code may still be encrypted)
    GsUnknown(&g_out);
    ReadSetting();
    const int ok = api->svc_publish(N3_GAMESTATE_SVC, N3_GAMESTATE_VERSION, &g_api, (uint32_t)sizeof g_api, "GameState");
    Log(ok ? N3_LOG_INFO : N3_LOG_WARN, "GAMESTATE: service %s v%d %s", N3_GAMESTATE_SVC, N3_GAMESTATE_VERSION, ok ? "published" : "REFUSED (another owner holds the name)");
    if (!ok) return 0;
    if (!api->svc_publish(GS_ROW_SVC, N3_SECTIONS_VERSION, &g_gsRow, (uint32_t)sizeof g_gsRow, "GameState"))
        Log(N3_LOG_WARN, "GAMESTATE: the menu row was refused: PauseHintFlags is edited in the ini only");
    api->svc_watch(N3_GAMESTATE_SVC, Refs, NULL, "GameState");
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
