// tick_thread_test.c - no search of the game code, and no disk call, on the game's thread. One real mod is built in: -DMOD_C="\"../../x/x.c\"".
// Its own DllMain and Nioh3Mod_Init run against a fake game image (packed at first) and a fake Core; this thread is the game's thread and
// calls the ticks the mod added. Every whole-code search and every file call is counted by the thread that makes it.
//   exe        AddressesAhead as shipped: none on this thread, before, during and after the lookup; also not when the code changes later
//   exe off    AddressesAhead = 0: the searches are on this thread again, which shows that the count works
// -DNO_DISK: no file call in a tick either, and a changed ini still arrives.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#ifndef DISK_OK
#define DISK_OK 0  // Extra Weapons: its one report line (shared/pattern_skip.h) that this game version lacks its code, as the fake one does
#endif
static DWORD g_gameThread;
static volatile LONG g_inTick, g_searches, g_disk;
static const char* g_diskWhat = "";
static void Disk(const char* what) { if (g_inTick && GetCurrentThreadId() == g_gameThread) { ++g_disk; g_diskWhat = what; } }
static void* T_memchr(const void* p, int c, size_t n) { if (n > 0x40000 && g_inTick && GetCurrentThreadId() == g_gameThread) ++g_searches; return (void*)memchr(p, c, n); }
static UINT T_ProfInt(LPCSTR s, LPCSTR k, INT d, LPCSTR f) { Disk("GetPrivateProfileInt"); return GetPrivateProfileIntA(s, k, d, f); }
static DWORD T_ProfStr(LPCSTR s, LPCSTR k, LPCSTR d, LPSTR o, DWORD n, LPCSTR f) { Disk("GetPrivateProfileString"); return GetPrivateProfileStringA(s, k, d, o, n, f); }
static DWORD T_ProfSec(LPCSTR s, LPSTR o, DWORD n, LPCSTR f) { Disk("GetPrivateProfileSection"); return GetPrivateProfileSectionA(s, o, n, f); }
static BOOL T_Attr(LPCSTR f, GET_FILEEX_INFO_LEVELS l, LPVOID o) { Disk("GetFileAttributesEx"); return GetFileAttributesExA(f, l, o); }
static HANDLE T_Create(LPCSTR f, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES q, DWORD c, DWORD fl, HANDLE t) { Disk("CreateFile"); return CreateFileA(f, a, s, q, c, fl, t); }
static BOOL T_Write(HANDLE h, LPCVOID b, DWORD n, LPDWORD w, LPOVERLAPPED o) { Disk("WriteFile"); return WriteFile(h, b, n, w, o); }
static BOOL T_Move(LPCSTR a, LPCSTR b) { Disk("MoveFile"); return MoveFileA(a, b); }
static BOOL T_Delete(LPCSTR a) { Disk("DeleteFile"); return DeleteFileA(a); }
static FILE* T_fopen(const char* p, const char* m) { Disk("fopen"); return fopen(p, m); }
static int T_fflush(FILE* f) { Disk("fflush"); return fflush(f); }
#undef GetPrivateProfileInt
#define memchr T_memchr
#define GetPrivateProfileIntA T_ProfInt
#define GetPrivateProfileStringA T_ProfStr
#define GetPrivateProfileSectionA T_ProfSec
#define GetFileAttributesExA T_Attr
#define CreateFileA T_Create
#define WriteFile T_Write
#define MoveFileA T_Move
#define DeleteFileA T_Delete
#define fopen T_fopen
#define fflush T_fflush
#include MOD_C
#ifdef CF_HUD_STANDIN  // Combat Flow's weapon picture (cf_hud.cpp) is not part of this build
void CfHudShow(const CfHudLinks* l, const EwHudModel* m, int corner, int changed) { (void)l; (void)m; (void)corner; (void)changed; }
void CfHudDrop(void) {}
#endif
#undef fopen
#undef fflush

#define STEP 7
#define COUNT GR_COUNT
#define LOOKUP(r) Grva(r)
#define VERIFY() (void)GrVerify()
#define SCANS() g_gr_scans
#define RESET(b) GrInit(b, Log)
#define IS_CODE(i) (k_grdefs[i].kind == GRV_CODE)
#define PATTERN(i) k_grdefs[i].pattern
#define OFFSET(i) k_grdefs[i].offset
#define RVA(i) k_grdefs[i].rva
#include "../shared/tests/early_lookup_body.h"

// ---- the fake Core ----
static struct { void (*fn)(void*); void* ctx; } g_tick[8];
static int g_ticks;
static int CTick(int order, void (*fn)(void*), void* ctx, volatile long* gate, const char* owner) { (void)order; (void)gate; (void)owner; g_tick[g_ticks].fn = fn; g_tick[g_ticks].ctx = ctx; return ++g_ticks; }
static const void* CGet(const char* n, uint32_t v, uint32_t* s) { (void)n; (void)v; if (s) *s = 0; return 0; }
static const void* g_pub;
static int CPub(const char* n, uint32_t v, const void* t, uint32_t s, const char* o) { (void)n; (void)v; (void)s; (void)o; g_pub = t; return 1; }
static int CUse(const char* n, const char* u) { (void)n; (void)u; return 1; }
static int CClaim(uintptr_t a, uint32_t n, const char* o) { (void)a; (void)n; (void)o; return 0; }
static int CState(void) { return 1; }
static void CSet(const char* k, int64_t v) { (void)k; (void)v; }
static int64_t CCtx(const char* k, int64_t d) { (void)k; return d; }
static void CLog(const char* t, int l, const char* f, ...) { (void)t; (void)l; (void)f; }
static volatile long g_on = 1;
static volatile long* CFlag(const char* n) { (void)n; return &g_on; }

static void Frames(DWORD ms) {  // this many ms of frames
    const DWORD t0 = GetTickCount();
    do { g_inTick = 1; for (int i = 0; i < g_ticks; ++i) g_tick[i].fn(g_tick[i].ctx); g_inTick = 0; Sleep(5); } while (GetTickCount() - t0 < ms);
}
int main(int argc, char** argv) {
    const int off = argc > 1 && !strcmp(argv[1], "off");
    char ini[MAX_PATH], p[MAX_PATH];
    Nioh3CoreApi core;
    memset(&core, 0, sizeof core);
    core.version = 4; core.size = sizeof core; core.log = CLog; core.mod_flag = CFlag; core.svc_publish = CPub; core.svc_get = CGet; core.svc_acquire = CUse;
    core.svc_release = CUse; core.hook_claim = CClaim; core.tick_add = CTick; core.tick_state = CState; core.ctx_set = CSet; core.ctx_get = CCtx;
    g_gameThread = GetCurrentThreadId();
    g_img = (uint8_t*)VirtualAlloc(0, kImg, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    g_plain = (uint8_t*)malloc(kTextLen);
    if (!g_img || !g_plain) return 2;
    for (uint32_t i = 0; i < kTextLen; ++i) g_plain[i] = (i & 1) ? 0x05 : (Rnd() & 0x300) ? 0x00 : (uint8_t)(Rnd() >> 9);
    for (int i = 0; i < N3CR_SPOTS; ++i) Plant(0x10000 + (uint32_t)i * 0x100000, n3cr_spots[i]);
    Headers();
    Encrypt();
    DllMain((HINSTANCE)GetModuleHandleA(0), DLL_PROCESS_ATTACH, 0);  // the log thread; its files are beside this exe
    B = (uintptr_t)g_img;
    GrInit(B, Log);
    OwnIniPath((const void*)&main, N3_LOG_NAME ".ini", ini);
    DeleteFileA(ini);
    if (off) WritePrivateProfileStringA("Speed", "AddressesAhead", "0", ini);
    Nioh3Mod_Init((const void*)&core);
#ifdef NEED_FRAMES
    ((const N3FramesApi*)g_pub)->need("test", N3FR_NEED_PLAYER | N3FR_NEED_KIFLAG);
#endif
#ifdef TURN_ON
    TURN_ON;
#endif
    OK(g_ticks > 0, "the mod added a tick");
    if (off) Decrypt(0, kTextLen);  // a lookup made once gives up on packed code: nothing to count then
    Frames(300);
    OK(off || !g_searches, "a search while the code is still packed");
    Decrypt(0, kTextLen);
    const DWORD t0 = GetTickCount();
    do Frames(1); while (g_gr_ahead_busy && GetTickCount() - t0 < 30000);
    OK(!g_gr_ahead_busy, "the lookup never ended");
    Frames(1500);
    if (off) {
        OK(g_searches > 0, "the switch is off and still nothing was searched on the game's thread: this test sees nothing");
    } else {
        OK(g_gr_settled, "a miss is final");
        g_img[kText] ^= 0xFF;  // a hook of some mod, on a byte the sample looks at
        Frames(200);
        OK(!g_searches, "a search of the game code on the game's thread");
        for (int i = 0; i < GR_COUNT; ++i) if (!g_gr_cache[i]) { OK(0, "an address is not in the table yet"); break; }
    }
#ifdef NO_DISK
    OK(g_disk <= DISK_OK, "a file call on the game's thread");
    WritePrivateProfileStringA(INI_SEC, INI_KEY, INI_NEW, ini);
    Frames(2500);
    OK(INI_CAME, "the changed setting did not arrive");
    OK(g_disk <= DISK_OK, "a file call on the game's thread after the change");
    if (g_disk > DISK_OK) printf("  the last one: %s\n", g_diskWhat);
#endif
    printf("tick_thread_test %s%s: %s (%ld search steps and %ld file calls in ticks)\n", N3_LOG_NAME, off ? " off" : "", g_bad ? "FAILED" : "PASS", (long)g_searches, (long)g_disk);
    fflush(stdout);
    DeleteFileA(ini);
    (void)p;
    TerminateProcess(GetCurrentProcess(), g_bad != 0);  // the mod's threads never end
    return g_bad != 0;
}
