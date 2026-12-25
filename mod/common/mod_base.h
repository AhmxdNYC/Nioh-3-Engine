// mod_base.h - Training mod base layer shared by every feature folder: module base B, mod folder g_dir, Log, the ini path,
// inline hook install (HOOK_SET / HOOK_IF / HookChainIf) and the guarded Rd64 read. Moved verbatim out of training.c
// (TASK #186060 folder split); training.c includes it at the same place, so the compiled code is unchanged.

#include "engine_paths.h"  // our own files: engine root / Mods folder in either layout
static uintptr_t B;
static char g_dir[MAX_PATH];
static char g_game_dir[MAX_PATH];  // game exe folder (package/data scans, root fallback)
static CRITICAL_SECTION g_logcs;

// #184508: Log() used to CreateFile+WriteFile+CloseHandle on the CALLING thread. Game threads log (STYLE ACT/MOVE on every
// player action), and with a ~100 MB log one NTFS write held the game's logic thread (KIDSTaskScheduler0) 0.55 s = a 654 ms
// field freeze on Main PC. Now callers only copy the line into a memory queue; LogWriter (own thread) appends it to the
// file in batches every <=50 ms with the same open/append/close, so an external delete or truncate still works.
// Log over 64 MB is renamed to <N3_LOG_NAME>.old.log (one generation). Queue full = line dropped and counted.
#define LOGQ_CAP (1u << 20)
#define LOG_ROTATE_BYTES (64ull << 20)
static char g_logq[LOGQ_CAP], g_logw[LOGQ_CAP];
static DWORD g_logqn;
static volatile LONG g_logdrop, g_logthr;
static HANDLE g_logev;
// 2.0.28: every side mod names its own log (#define N3_LOG_NAME "Nioh3Jumpscare" before this include); default = Training's own
// Nioh3Training. mod/common/tests/log_names_test.py checks each includer has its DLL's name.
#ifndef N3_LOG_NAME
#define N3_LOG_NAME "Nioh3Training"
#endif
static void LogAppendFile(const char* data, DWORD n) {
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\" N3_LOG_NAME ".log", g_dir);
    HANDLE h = CreateFileA(p, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_ALWAYS, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER sz; int rot = GetFileSizeEx(h, &sz) && (unsigned long long)sz.QuadPart > LOG_ROTATE_BYTES;
    DWORD w; WriteFile(h, data, n, &w, 0); CloseHandle(h);
    if (rot) { char o[MAX_PATH]; snprintf(o, sizeof o, "%s\\" N3_LOG_NAME ".old.log", g_dir); MoveFileExA(p, o, MOVEFILE_REPLACE_EXISTING); }
}
static DWORD LogTake(void) {  // caller holds g_logcs
    DWORD n = g_logqn; memcpy(g_logw, g_logq, n); g_logqn = 0; return n;
}
// A mod's other slow work (writing a file of its own, looking at its settings) on the same thread, after each batch: LogAlso(fn), once.
// Its tick calls LogAlsoHere(), which does it only when there is no such thread, as Log() does.
static void (*volatile g_logalso)(void);
static __attribute__((unused)) void LogAlso(void (*fn)(void)) { g_logalso = fn; }
static __attribute__((unused)) void LogAlsoHere(void) { if (!g_logthr && g_logalso) g_logalso(); }
static DWORD WINAPI LogWriter(LPVOID x) {
    (void)x;
    for (;;) {
        WaitForSingleObject(g_logev, 50);
        EnterCriticalSection(&g_logcs); DWORD n = LogTake(); LeaveCriticalSection(&g_logcs);
        LONG d = InterlockedExchange(&g_logdrop, 0);
        if (d) { char m[96]; int k = snprintf(m, sizeof m, "[log] %ld lines dropped (queue full)\n", d); if (n + k <= LOGQ_CAP) { memcpy(g_logw + n, m, k); n += k; } }
        if (n) LogAppendFile(g_logw, n);
        if (g_logalso) g_logalso();
    }
}
// 2.0.28 log tags: "[HH:MM:SS.mmm] [mod][level][area] msg" (n3logtag.h; mod = N3_LOG_NAME without "Nioh3", lower case)
// default area = ReportArea= in the manifest.ini beside this DLL; none (a DLL copied without its manifest) = core
#include "n3logtag.h"
static int LogOwnArea(void) {
    char p[MAX_PATH]; int area = -1; DWORD n = 0;
    snprintf(p, sizeof p, "%s\\manifest.ini", g_dir);
    HANDLE h = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    if (h != INVALID_HANDLE_VALUE) {
        char* t = (char*)HeapAlloc(GetProcessHeap(), 0, 16384);  // n3m::kMaxText: the loader takes no larger manifest
        if (t && ReadFile(h, t, 16384, &n, 0)) area = n3lt_manifest_area(t, (int)n);
        if (t) HeapFree(GetProcessHeap(), 0, t);
        CloseHandle(h);
    }
    return area;
}
static void Log(const char* fmt, ...) {
    static char s_mod[32]; static volatile LONG s_area = -1;
    if (s_area < 0) { n3lt_mod_name(N3_LOG_NAME, s_mod, sizeof s_mod); const int own = LogOwnArea(); InterlockedExchange(&s_area, own >= 0 ? own : n3lt_mod_area(s_mod)); }
    char m[1024], buf[1100];
    va_list a; va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a);
    const char* msg = m; char tag[64]; n3lt_prefix(tag, sizeof tag, s_mod, (int)s_area, N3L_KEYWORD, &msg, 0);
    SYSTEMTIME t; GetLocalTime(&t);
    int n = snprintf(buf, sizeof buf, "[%02d:%02d:%02d.%03d] %s%s", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, tag, msg);
    if (n < 0) n = 0;
    if (n > (int)sizeof buf - 2) n = sizeof buf - 2;
    buf[n++] = '\n';
    EnterCriticalSection(&g_logcs);
    if (!g_logthr) { LogAppendFile(buf, n); LeaveCriticalSection(&g_logcs); return; }  // no writer thread: old synchronous path
    if (g_logqn + n <= LOGQ_CAP) { memcpy(g_logq + g_logqn, buf, n); g_logqn += n; } else InterlockedIncrement(&g_logdrop);
    LeaveCriticalSection(&g_logcs);
    if (n > 0 && g_logqn > LOGQ_CAP / 2) SetEvent(g_logev);
}
static void LogStart(void) {  // DllMain attach, after g_dir
    g_logev = CreateEventA(0, FALSE, FALSE, 0);
    if (g_logev && CreateThread(0, 0, LogWriter, 0, 0, 0)) InterlockedExchange(&g_logthr, 1);
}
static void LogFlushAtDetach(void) {  // other threads may be gone mid-lock at process exit: never block
    if (!g_logthr || !TryEnterCriticalSection(&g_logcs)) return;
    DWORD n = LogTake(); LeaveCriticalSection(&g_logcs);
    if (n) LogAppendFile(g_logw, n);
}
// Layout-2 aware data/settings file lookup (Red Flag #5): prefers g_dir\<name> (Mods\Training\<name> in Layout 2,
// game root in Layout 1); if missing there and present in the game exe root, falls back to the root copy.
static void TrFilePath(char out[MAX_PATH], const char* name) {
    snprintf(out, MAX_PATH, "%s\\%s", g_dir, name);
    if (GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES) return;
    char root[MAX_PATH];
    DWORD n = N3P_EngineExeA(root, sizeof root);
    if (n && n < sizeof root) {
        char* s = strrchr(root, '\\');
        if (s) {
            *s = 0;
            if (_stricmp(root, g_dir) != 0) {
                char alt[MAX_PATH];
                snprintf(alt, sizeof alt, "%s\\%s", root, name);
                if (GetFileAttributesA(alt) != INVALID_FILE_ATTRIBUTES) {
                    snprintf(out, MAX_PATH, "%s", alt);
                    return;
                }
            }
        }
    }
}
// The settings file next to the module (self-contained: extracted verbatim by boss_match_persistence_test.py).
// Layout 2: Mods\Training\Nioh3Training.ini preferred, with backwards-compatible fallback to game root if only root exists.
static void TrIniPath(char ini[MAX_PATH]) {
    snprintf(ini, MAX_PATH, "%s\\Nioh3Training.ini", g_dir);
    if (GetFileAttributesA(ini) != INVALID_FILE_ATTRIBUTES) return;
    char root[MAX_PATH];
    DWORD n = N3P_EngineExeA(root, sizeof root);
    if (n && n < sizeof root) {
        char* s = strrchr(root, '\\');
        if (s) {
            *s = 0;
            if (_stricmp(root, g_dir) != 0) {
                char alt[MAX_PATH];
                snprintf(alt, sizeof alt, "%s\\Nioh3Training.ini", root);
                if (GetFileAttributesA(alt) != INVALID_FILE_ATTRIBUTES) {
                    snprintf(ini, MAX_PATH, "%s", alt);
                    return;
                }
            }
        }
    }
}

// ---- inline hooks: HookTr / HookPatch / HOOK_SET (hook_install.h; refuses an rva not found on this build, TASK #194914)
#include "hook_install.h"
// HOOK_SET takes the RVA on THIS build. HOOK_IF takes the v2.02 RVA, maps it once with Grva, and hooks only when the first
// nbytes there equal `bytes`, so the check and the patch always hit the same address. 1 = hooked, 0 = bytes differ (nothing written).
static int HookIfBytes(void** slot, uint32_t rva, const void* bytes, int nbytes, int ncopy, void* detour) {
    uintptr_t at = Grva(rva);
    if (at < HOOK_MIN_RVA || memcmp((void*)(B + at), bytes, nbytes)) return 0;
    *slot = HookTr(at, ncopy); __sync_synchronize(); if (!*slot) return 0;
    if (!HookPatch(at, ncopy, detour)) { *slot = 0; return 0; }
    return 1;
}
#define HOOK_IF(slot, rva, bytes, nbytes, ncopy, detour) HookIfBytes((void**)&(slot), (rva), (bytes), (nbytes), (ncopy), (void*)(detour))
// TASK #163188 (overlap 4, audit #163165): an entry hook that shares its head with other mods (BossRematch hooks the same function).
// E9 rel32 over the first nhead bytes (whole instructions, no rip-relative) to a near stub `jmp [detour]`; the trampoline (*slot)
// runs the relocated stock head then jumps to site+nhead, or, when another mod's E9 hook is already there, jumps to that hook.
// shared/hookchain.h HcChainHead exchanges the head against exactly the bytes read, so either mod may hook first or in between.
// The bytes after the head must still be stock (stock[nhead..nstock)). 1 = hooked (*chained = onto another mod), 0 = not.
typedef struct { uint8_t* site; uint8_t* tramp; int nhead; void** slot; } HookChainCtx;
static void HookChainBack(void* ctx, const uint8_t* head, int chained, uintptr_t prev) {
    const HookChainCtx* c = (const HookChainCtx*)ctx;
    uint8_t* w = c->tramp;
    const uint64_t to = chained ? (uint64_t)prev : (uint64_t)(c->site + c->nhead);
    if (!chained) { memcpy(w, head, c->nhead); w += c->nhead; }
    w[0] = 0xFF; w[1] = 0x25; *(uint32_t*)(w + 2) = 0; memcpy(w + 6, &to, 8);  // jmp [rip+0]
    FlushInstructionCache(GetCurrentProcess(), c->tramp, 32);
    *c->slot = c->tramp;  // published before the head is exchanged: the detour may run right after
    __sync_synchronize();
}
static int HookChainIf(void** slot, uint32_t rva, const uint8_t* stock, int nstock, int nhead, void* detour, int* chained, int* rc) {
    const uint32_t at = Grva(rva);
    uint8_t* site = (uint8_t*)(B + at);
    uint8_t* stub;
    uintptr_t prev = 0;
    HookChainCtx ctx;
    *chained = 0; *rc = HC_FOREIGN;
    if (at < HOOK_MIN_RVA || nhead < 5 || nhead > 16 || nstock < nhead) return 0;
    {   // TASK #197728: a foreign entry hook (any HcForeignJump form) may cover the head; the bytes past it must still be stock
        uintptr_t fd = 0;
        const int stockHead = !memcmp(site, stock, nhead);
        const unsigned jl = stockHead ? 0 : HcForeignJump(site, site, &fd);
        const int tail = (int)jl > nhead ? (int)jl : nhead;
        if (!stockHead && !jl) return 0;
        if (tail < nstock && memcmp(site + tail, stock + tail, nstock - tail)) return 0;
    }
    if (!(stub = HcNearPage(site, 0x1000))) { *rc = HC_RANGE; return 0; }
    stub[0] = 0xFF; stub[1] = 0x25; *(uint32_t*)(stub + 2) = 0; *(uint64_t*)(stub + 6) = (uint64_t)detour;  // jmp [rip+0] -> detour
    ctx.site = site; ctx.tramp = stub + 32; ctx.nhead = nhead; ctx.slot = slot;
    *rc = HcChainHead(site, stock, (unsigned)nhead, (uintptr_t)stub, HookChainBack, &ctx, chained, &prev);
    if (*rc != HC_OK) { *slot = 0; VirtualFree(stub, 0, MEM_RELEASE); return 0; }
    return 1;
}

static __attribute__((noinline)) int Rd64(uintptr_t a, uint64_t* out) { __try { *out = *(volatile uint64_t*)a; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
// TASK #194914: read a game global at rva = Grva(0x...). rva == 0 (rvas.json entry not on this build) gives 0 with *out = 0: B + 0 is the PE
// header, whose first 8 bytes (0x0000000300905A4D) would otherwise pass every "pointer != 0" check and be dereferenced / written through.
static int GrRd64(uint32_t rva, uint64_t* out) { *out = 0; return rva && Rd64(B + rva, out); }

#define TR_HAVE_IS_DLC2 1
// Report #326 / game 3.0.2: n3kb_classify knows one exact build; on any other exe every DLC2 offset fell back to v2.02 (wrong player
// slot, HP read as pointers, the style meter scoring nothing). Same rule as BossRematch main.cpp and EngineFix: any exe stamped at or
// after the first DLC2 build uses the DLC2 layout. Cached (B is fixed once set).
static int g_tr_dlc2 = -1;
static inline int TrIsDlc2(void) {
    if (g_tr_dlc2 < 0) {
        if (!B) return 0;
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)(uintptr_t)B; const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)((uintptr_t)B + dos->e_lfanew);
        g_tr_dlc2 = n3kb_classify((uintptr_t)B) != N3KB_UNKNOWN || nt->FileHeader.TimeDateStamp >= N3KB_DLC2_FIRST_STAMP;
    }
    return g_tr_dlc2 > 0;
}
static inline uint32_t TrBossHudOff(void) { return TrIsDlc2() ? 0xB0u : 0xA8u; }
