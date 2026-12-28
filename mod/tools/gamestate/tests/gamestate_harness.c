// gamestate_harness.c - the real Nioh3GameState.dll with a fake Core and fake game memory. No game.
//   gamestate_harness <Nioh3GameState.dll> [<game dump>...]      runs every scenario in its own process (the DLL keeps one state)
// The fake image is a small PE: the code sites of gamestate_sites.h are written into .text (the two menu getters are real code and
// really run), the globals they load sit in .data and point at objects of this program. A dump is mapped the way the game is loaded.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/abi/n3svc.h"
#include "../../../shared/abi/gamestate_abi.h"
#include "../../../shared/abi/sections_abi.h"
#include "../../../shared/code_ready.h"
#include "../gamestate_sites.h"
#include "../../../common/tests/dump_file.h"

static int pass, fail;
#define CHECK(c) do { if (c) ++pass; else { ++fail; printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// ---- fake Core ----
static uint8_t* g_img;
static char g_log[65536];
static const N3GameStateApi* g_svc;
static const N3SectionProvider* g_row;
static void (*g_watch)(void*, int); static void* g_watchCtx;
static void (*g_tick)(void*); static void* g_tickCtx; static volatile long* g_tickGate; static int g_ticks;
static CRITICAL_SECTION g_cs;
static void FLog(const char* tag, int lvl, const char* fmt, ...) {
    char m[600]; va_list a; (void)lvl;
    va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a);
    EnterCriticalSection(&g_cs);
    const size_t l = strlen(g_log); snprintf(g_log + l, sizeof g_log - l, "%s: %s\n", tag, m);
    LeaveCriticalSection(&g_cs);
}
static int Logged(const char* s) { EnterCriticalSection(&g_cs); const int r = strstr(g_log, s) != NULL; LeaveCriticalSection(&g_cs); return r; }
static uintptr_t FBase(void) { return (uintptr_t)g_img; }
static int FPublish(const char* name, uint32_t v, const void* t, uint32_t size, const char* owner) {
    (void)owner;
    if (!strcmp(name, "section.EngineFix.Game.GameState")) { g_row = (const N3SectionProvider*)t; return size == sizeof *g_row; }
    if (strcmp(name, N3_GAMESTATE_SVC) || v != N3_GAMESTATE_VERSION || size != sizeof(N3GameStateApi)) return 0;
    g_svc = (const N3GameStateApi*)t; return 1;
}
static int FWatch(const char* name, void (*cb)(void*, int), void* ctx, const char* owner) { (void)name; (void)owner; g_watch = cb; g_watchCtx = ctx; cb(ctx, 0); return 1; }
static int FTickAdd(int order, void (*fn)(void*), void* ctx, volatile long* gate, const char* owner) { (void)order; (void)owner; ++g_ticks; g_tick = fn; g_tickCtx = ctx; g_tickGate = gate; return 1; }
static void Refs(int n) { g_watch(g_watchCtx, n); }
static void Frame(void) { if (g_tick && *g_tickGate) g_tick(g_tickCtx); }

static const Nioh3CoreApi kCore = {.version = NIOH3_CORE_API_VERSION, .size = sizeof(Nioh3CoreApi), .log = FLog, .game_base = FBase,
                                   .svc_publish = FPublish, .svc_watch = FWatch, .tick_add = FTickAdd};

// ---- fake image ----
enum { TEXT = 0x1000, TEXT_N = 0x4000, DATA = 0x5000, DATA_N = 0x1000, IMG_N = 0x6000 };
enum { G_MAIN = DATA + 0x100, G_SCREEN = DATA + 0x110, G_MENUB = DATA + 0x120, G_CTL = DATA + 0x130, G_INPUT = DATA + 0x140 };
static const uint32_t kAt[GSS_N] = {0x1100, 0x1200, 0x1300, 0x1400, 0x1500, 0x1600, 0x1700, 0x1800, 0x1900, 0x1A00, 0x1B00};
static uint8_t g_main[0x800], g_ctl[0x40], g_input[0x600];
static uint8_t g_reasons[4] = {0x0C, 1, 0x48, 0};
static uint32_t g_blk[8] = {0x2E, 3, 0x42, 6};
static volatile int g_openA, g_openB, g_callsA, g_callsB;
static unsigned char VStateA(void* o) { (void)o; ++g_callsA; return (unsigned char)g_openA; }
static unsigned char VVisibleA(void* o) { (void)o; return 1; }
static unsigned char VOpenB(void* o) { (void)o; ++g_callsB; return (unsigned char)g_openB; }
static void* g_vtA[0x21]; static void* g_vtB[2];
static struct { void** vt; } g_objA = {g_vtA}, g_objB = {g_vtB};
static struct { uint8_t pad[0x190]; void* obj; } g_screen;

static void Put32(uint32_t rva, uint32_t v) { memcpy(g_img + rva, &v, 4); }
static void Rel(uint32_t rva, int disp, int len, uint32_t target) { Put32(rva + disp, target - (rva + len)); }
static void PutPtr(uint32_t rva, const void* p) { memcpy(g_img + rva, &p, 8); }
static void PutPat(uint32_t rva, const char* c) {
    uint8_t* at = g_img + rva;
    while (*c) { if (*c == ' ') { ++c; continue; } *at++ = *c == '?' ? 0x11 : (uint8_t)strtoul((char[]){c[0], c[1], 0}, 0, 16); c += 2; }
}
static void Site(int i) {
    PutPat(kAt[i], kGsSites[i].pat);
    const uint32_t s = kAt[i];
    switch (i) {
        case GSS_MAIN: Rel(s, 3, 7, G_MAIN); break;
        case GSS_STOP: Put32(s + 2, 0x594); Put32(s + 11, 0x62C); Put32(s + 21, 0x593); Put32(s + 30, 0x62C); break;
        case GSS_FRAME: Put32(s + 3, 0x618); break;
        case GSS_MENU_A: Rel(s, 9, 13, G_SCREEN); Put32(s + 16, 0x190); break;
        case GSS_MENU_B: Rel(s, 3, 7, G_MENUB); break;
        case GSS_CTL: Rel(s, 3, 7, G_CTL); break;
        case GSS_CTL2: Rel(s, 3, 7, G_CTL); break;
        case GSS_BLK_SET: Rel(s, 8, 12, G_INPUT); Rel(s, 22, 26, kAt[GSS_BLK_ADD]); break;
        default: break;
    }
}
static void Section(IMAGE_SECTION_HEADER* s, const char* name, uint32_t va, uint32_t n, uint32_t ch) {
    memcpy(s->Name, name, strlen(name)); s->VirtualAddress = va; s->Misc.VirtualSize = n; s->Characteristics = ch;
}
static void FakeImage(void) {
    g_img = (uint8_t*)VirtualAlloc(0, IMG_N, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    IMAGE_DOS_HEADER* d = (IMAGE_DOS_HEADER*)g_img; d->e_magic = IMAGE_DOS_SIGNATURE; d->e_lfanew = 0x80;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(g_img + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE; nt->FileHeader.NumberOfSections = 2; nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC; nt->OptionalHeader.SizeOfImage = IMG_N;
    Section(IMAGE_FIRST_SECTION(nt), ".text", TEXT, TEXT_N, IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ);
    Section(IMAGE_FIRST_SECTION(nt) + 1, ".data", DATA, DATA_N, IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_READ);
    memset(g_img + TEXT, 0xE1, TEXT_N);  // "encrypted"
    g_vtA[0x20] = (void*)VStateA; g_vtA[9] = (void*)VVisibleA; g_vtB[1] = (void*)VOpenB;
    g_screen.obj = &g_objA;
    *(uint8_t**)(g_ctl + 0x18) = g_reasons; *(uint64_t*)(g_ctl + 0x20) = 2;
}
static void Unwind(void) {  // getter A pushes rbx and takes 0x20 of stack: the fault test needs its unwind data, as in the game
    static const uint8_t ui[] = {1, 6, 2, 0, 6, 0x32, 2, 0x30};
    memcpy(g_img + 0x4800, ui, sizeof ui);
    RUNTIME_FUNCTION* f = (RUNTIME_FUNCTION*)(g_img + 0x4810);
    f->BeginAddress = kAt[GSS_MENU_A]; f->EndAddress = kAt[GSS_MENU_A] + 66; f->UnwindData = 0x4800;
    CHECK(RtlAddFunctionTable(f, 1, (DWORD64)g_img));
}
static void AllSites(int except) {  // the code is unpacked: the sites and the check spots of shared/code_ready.h
    for (int i = 0; i < GSS_N; ++i) if (i != except && i != GSS_BLK_GATE2) Site(i);
    for (int i = 0; i < N3CR_SPOTS; ++i) PutPat(0x2000 + 0x100 * (uint32_t)i, n3cr_spots[i]);
}
static void Objects(void) { PutPtr(G_MAIN, g_main); PutPtr(G_SCREEN, &g_screen); PutPtr(G_MENUB, &g_objB); PutPtr(G_CTL, g_ctl); PutPtr(G_INPUT, g_input); }
static void Blocks(int n) { *(uint32_t**)(g_input + 0x5D0) = g_blk; *(uint32_t**)(g_input + 0x5D8) = g_blk + 2 * n; }

static int Load(const char* dll) {
    HMODULE h = LoadLibraryA(dll);
    int (*init)(const Nioh3CoreApi*) = h ? (int (*)(const Nioh3CoreApi*))GetProcAddress(h, "Nioh3Mod_Init") : NULL;
    if (!init) { printf("  FAIL: %s does not load (%lu)\n", dll, GetLastError()); ++fail; return 0; }
    CHECK(init(&kCore) == 7 && g_svc);
    return g_svc != NULL;
}
static int WaitSearched(int ms) { for (int i = 0; i < ms / 10; ++i) { if (g_svc->caps() & N3GS_CAP_SEARCHED) return 1; Sleep(10); } return 0; }
static N3GameState Get(int* ok) { N3GameState s; memset(&s, 0xEE, sizeof s); s.size = sizeof s; const int r = g_svc->get(&s); if (ok) *ok = r; return s; }
static void Run(int ms, int byHost) {  // frames at about 100 per second
    for (const uint64_t e = GetTickCount64() + (uint64_t)ms; GetTickCount64() < e;) { ++*(uint32_t*)(g_main + 0x618); if (byHost) g_svc->sample(); else Frame(); Sleep(10); }
}
static int Threads(void) { DWORD n = 0; GetProcessHandleCount(GetCurrentProcess(), &n); return (int)n; }
enum { ALL_CAPS = 0x1F };

static void ScenarioMain(const char* dll) {
    FakeImage(); AllSites(-1); Unwind(); int ok;
    if (!Load(dll)) return;
    Refs(1);
    CHECK(WaitSearched(5000) && g_svc->caps() == ALL_CAPS);
    CHECK(Logged("main +5100, stop bytes at 590, frames at 618"));
    // the game has not made its objects yet: unknown, never "off"; getter A is not called on a null manager
    Frame(); N3GameState s = Get(&ok);
    CHECK(ok && s.size == sizeof s && s.reason == N3GS_REASON_UNKNOWN && s.stop_flags == -1 && s.input_blocks == -1 && !(s.known & N3GS_LOADING));
    CHECK(g_svc->stop_flags() == -1 && g_callsA == 0 && g_svc->menu_now() == 0);
    Objects(); Blocks(0); Run(60, 0); s = Get(&ok);
    CHECK(s.reason == N3GS_REASON_NONE && s.on == 0 && s.stop_flags == 0 && s.input_blocks == 0 && g_callsA > 0 && g_callsB > 0 && s.known == 0x7F && s.age_ms < 1000);
    // game menu: 120 ms in, 150 ms out
    g_openA = 1; Run(50, 0); s = Get(0); CHECK((s.on & N3GS_MENU_NOW) && !(s.on & N3GS_MENU) && s.reason == N3GS_REASON_NONE && g_svc->menu_now() == 1);
    Run(150, 0); s = Get(0); CHECK((s.on & N3GS_MENU) && s.reason == N3GS_REASON_MENU);
    g_openA = 0; g_openB = 1; Run(300, 0); s = Get(0); CHECK((s.on & N3GS_MENU) && g_svc->menu_now() == 2);
    g_openB = 0; Run(40, 0); s = Get(0); CHECK((s.on & N3GS_MENU) && !(s.on & N3GS_MENU_NOW));
    Run(250, 0); s = Get(0); CHECK(!(s.on & N3GS_MENU) && s.reason == N3GS_REASON_NONE);
    // pause, then a load on top
    g_main[0x593] = 1; CHECK(g_svc->stop_flags() == 8); Run(400, 0); s = Get(0);
    CHECK((s.on & N3GS_PAUSED) && s.reason == N3GS_REASON_PAUSED && !(s.on & N3GS_GATE_OVERLAY));
    g_main[0x592] = 1; Run(30, 0); s = Get(0); CHECK(s.reason == N3GS_REASON_LOADING && s.stop_flags == 0xC && (g_svc->stop_flags() & N3GS_STOP_LOADING));
    g_main[0x592] = g_main[0x593] = 0; Run(30, 0); s = Get(0); CHECK(s.reason == N3GS_REASON_NONE);
    // control-off, input blocks (screen 42 type 6 = the map)
    *(uint32_t*)(g_ctl + 0x34) = 0x2905; Blocks(2); Run(300, 0); s = Get(0);
    CHECK((s.on & N3GS_CONTROL_OFF) && s.control_mask == 0x2905 && s.input_blocks == 2 && (s.on & N3GS_STICK_SCREEN) && Logged("reasons: 0C") && Logged("input blocks 2: 2E/3 42/6"));
    *(uint32_t*)(g_ctl + 0x34) = 0; Blocks(0);
    // a caller's own pause mask, and back to the setting (no ini here: the default)
    CHECK(g_svc->pause_mask(0x20) == 0x20); g_main[0x595] = 1; Run(400, 0); s = Get(0); CHECK(s.on & N3GS_PAUSED);
    CHECK(g_svc->pause_mask(0) == 0x18); Run(30, 0); s = Get(0); CHECK(!(s.on & N3GS_PAUSED)); g_main[0x595] = 0;
    {   // the cost of a poll
        LARGE_INTEGER f, a, b, c; int i; N3GameState o; o.size = sizeof o; volatile int32_t sink = 0;
        QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
        for (i = 0; i < 200000; ++i) sink += g_svc->get(&o);
        QueryPerformanceCounter(&b);
        for (i = 0; i < 200000; ++i) sink += g_svc->stop_flags();
        QueryPerformanceCounter(&c);
        const double g = (double)(b.QuadPart - a.QuadPart) * 1e9 / (double)f.QuadPart / 200000, s2 = (double)(c.QuadPart - b.QuadPart) * 1e9 / (double)f.QuadPart / 200000;
        printf("  get %.0f ns, stop_flags %.0f ns\n", g, s2);
        CHECK(g < 5000 && s2 < 5000);
    }
    // an older caller with a shorter struct
    { N3GameState o; memset(&o, 0xEE, sizeof o); o.size = 16; CHECK(g_svc->get(&o) == 1 && o.size == 16 && o.reason == 0 && (uint32_t)o.stop_flags == 0xEEEEEEEEu); }
    CHECK(g_svc->get(NULL) == 0);
    // nobody holds it: the tick idles, the last sample stays and ages
    Refs(0); const uint32_t n = Get(0).samples; Run(80, 0); s = Get(0); CHECK(s.samples == n && s.age_ms >= 60);
    Refs(1); Run(30, 0); CHECK(Get(0).samples > n);
    // a host drives: the tick stands down for good
    CHECK(g_svc->sample() == 1); const uint32_t n2 = Get(0).samples; Run(60, 0); CHECK(Get(0).samples == n2);
    g_openA = 1; Run(200, 1); CHECK(Get(0).on & N3GS_MENU);
    // the game frees its objects under us: no crash, unknown
    g_screen.obj = (void*)(uintptr_t)0x123450; PutPtr(G_MAIN, (void*)(uintptr_t)0x123450); PutPtr(G_CTL, (void*)(uintptr_t)0x123450);
    *(uint32_t**)(g_input + 0x5D0) = (uint32_t*)(uintptr_t)0x123450; *(uint32_t**)(g_input + 0x5D8) = (uint32_t*)(uintptr_t)0x123460;
    CHECK(g_svc->menu_now() == -1); Run(250, 1); s = Get(0);
    CHECK(s.known == 0 && s.on == 0 && s.reason == N3GS_REASON_UNKNOWN && g_svc->stop_flags() == -1);
    CHECK(Logged("the game menu signal faulted") && g_ticks == 1);
}
static void ScenarioSetting(const char* dll) {  // Nioh3GameState.ini beside the DLL: 58D instead of 58B 58C
    FakeImage(); AllSites(-1); Objects(); Blocks(0);
    if (!Load(dll)) return;
    CHECK(Logged("PauseHintFlags = 58D") && g_svc->pause_mask(0) == 0x20);
    {   // its menu row: the player's text, edited in the ini only; an old host's smaller row is not written past its end
        N3SectionRowV3 r;
        uint32_t n = 0;
        CHECK(g_row && g_row->count(&n) == N3SEC_OK && n == 1 && g_row->row(0, &r.v2, sizeof r) == N3SEC_OK);
        CHECK(!strcmp(r.v2.value, "58D  (ini only)") && !strcmp(r.v2.anchor, "Menu.PauseHintFlags") && r.kind == N3SEC_KIND_MANUAL);
        memset(&r, 0x5A, sizeof r);
        CHECK(g_row->row(0, &r.v2, N3SECTIONS_ROW_V1_SIZE) == N3SEC_OK && r.v2.anchor[0] == 0x5A);
        CHECK(g_row->row(1, &r.v2, sizeof r) == N3SEC_NO_ROW && g_row->change(1, 1, NULL, 0) == N3SEC_OK);
    }
    Refs(1); CHECK(WaitSearched(5000));
    g_main[0x593] = 1; Run(400, 0); CHECK(!(Get(0).on & N3GS_PAUSED));  // 58B no longer counts
    g_main[0x593] = 0; g_main[0x595] = 1; Run(400, 0); CHECK((Get(0).on & N3GS_PAUSED) && Get(0).reason == N3GS_REASON_PAUSED);
    CHECK(g_svc->pause_mask(0x18) == 0x18 && g_svc->pause_mask(0) == 0x20);
}
static void ScenarioIdle(const char* dll) {  // loaded, nobody uses it
    FakeImage(); AllSites(-1); Objects();
    if (!Load(dll)) return;
    const int h = Threads(); Sleep(400);
    CHECK(g_ticks == 0 && g_callsA == 0 && g_callsB == 0 && !Logged("searched") && Threads() <= h);
    Refs(0); CHECK(g_ticks == 0);
    CHECK(!g_svc->form_on());
    g_svc->form_set(1); CHECK(g_svc->form_on());
    g_svc->form_set(0); CHECK(!g_svc->form_on());
    g_svc->form_set(1); Sleep(N3GS_FORM_MS + 60); CHECK(!g_svc->form_on());  // nobody renewed it
    // version 3: shared fight-session broker (no search / no acquire needed)
    {
        int32_t m = 99, a = 99;
        CHECK(!g_svc->session_get(&m, &a) && m == -1 && a == -1);
        CHECK(!g_svc->fight_held_on() && !g_svc->match_held_on());
        g_svc->session_set(2, 3, 1);
        CHECK(g_svc->session_get(&m, &a) && m == 2 && a == 3 && g_svc->fight_held_on());
        g_svc->session_set(0, 0, 0);
        CHECK(g_svc->session_get(&m, &a) && m == 0 && a == 0 && !g_svc->fight_held_on());
        g_svc->match_held_set(1); CHECK(g_svc->match_held_on());
        g_svc->match_held_set(0); CHECK(!g_svc->match_held_on());
    }
    CHECK(g_ticks == 0 && !Logged("searched"));                               // and nothing was started for it
}
static void ScenarioLate(const char* dll) {  // used while the code is still encrypted; it appears in two parts
    FakeImage(); Objects(); Blocks(0); int ok;
    if (!Load(dll)) return;
    Refs(1); Run(600, 0); N3GameState s = Get(&ok);
    CHECK(!ok && s.reason == N3GS_REASON_UNKNOWN && !s.samples && s.known == 0 && g_svc->caps() == 0);
    CHECK(g_svc->stop_flags() == -1 && g_svc->menu_now() == -1 && g_svc->sample() == 0 && !Logged("not on this game version"));
    AllSites(-1);
    CHECK(WaitSearched(6000) && g_svc->caps() == ALL_CAPS);
    CHECK(g_svc->sample() == 1); Get(&ok); CHECK(ok);
}
static void ScenarioMissing(const char* dll) {  // another game version: one site gone, one no longer unique, one old form
    FakeImage(); AllSites(GSS_MENU_B); Site(GSS_BLK_GATE2); memset(g_img + kAt[GSS_BLK_GATE], 0xE1, 32);
    memcpy(g_img + 0x3000, g_img + kAt[GSS_CTL], 20); Objects(); Blocks(1);
    if (!Load(dll)) return;
    Refs(1); CHECK(WaitSearched(6000));
    CHECK(g_svc->caps() == (N3GS_CAP_SEARCHED | N3GS_CAP_FLAGS | N3GS_CAP_BLOCKS));
    CHECK(Logged("game menu signal: not on this game version") && Logged("menu_b (no match)") && Logged("control (more than one match)"));
    Run(200, 0); N3GameState s = Get(0);
    CHECK(s.reason == N3GS_REASON_UNKNOWN && g_svc->menu_now() == -1 && !(s.known & (N3GS_MENU | N3GS_CONTROL_OFF)) && s.input_blocks == 1 && s.stop_flags == 0);
    g_main[0x592] = 1; Run(30, 0); CHECK(Get(0).reason == N3GS_REASON_LOADING);
    CHECK(g_callsA == 0 && g_callsB == 0);
}
static void ScenarioDump(const char* dll, const char* path) {  // the real game code (raw offset == RVA), its heap is gone
    FILE* f = DumpOpen(path); if (!f) return;
    fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
    g_img = (uint8_t*)VirtualAlloc(0, (SIZE_T)n + 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    const int read = g_img && fread(g_img, 1, (size_t)n, f) == (size_t)n; fclose(f);
    CHECK(read); if (!read || !Load(dll)) return;
    Refs(1); CHECK(WaitSearched(20000) && g_svc->caps() == ALL_CAPS && Logged("sites not found: none"));
    for (int i = 0; i < 20; ++i) Frame();
    CHECK(Get(0).samples > 0);
    printf("%s", g_log);
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc >= 4 && !strcmp(argv[1], "--run")) {
        InitializeCriticalSection(&g_cs);
        const char *what = argv[2], *dll = argv[3];
        if (!strcmp(what, "main")) ScenarioMain(dll);
        else if (!strcmp(what, "setting")) ScenarioSetting(dll);
        else if (!strcmp(what, "idle")) ScenarioIdle(dll);
        else if (!strcmp(what, "late")) ScenarioLate(dll);
        else if (!strcmp(what, "missing")) ScenarioMissing(dll);
        else ScenarioDump(dll, what);
        if (fail) printf("%s", g_log);
        printf("  %d passed, %d failed\n", pass, fail);
        return fail != 0;
    }
    if (argc < 2) { puts("usage: gamestate_harness <dll> [<dump>...]"); return 2; }
    int bad = 0; const char* k[16] = {"main", "idle", "late", "missing", "setting"}; int n = 5;
    char full[MAX_PATH], ini[MAX_PATH]; GetFullPathNameA(argv[1], sizeof full, full, NULL);
    snprintf(ini, sizeof ini, "%s", full); { char* dot = strrchr(ini, '.'); if (dot) strcpy(dot, ".ini"); }
    DeleteFileA(ini);
    for (int i = 2; i < argc && n < 16; ++i) k[n++] = argv[i];
    for (int i = 0; i < n; ++i) {
        char q[MAX_PATH + 8]; snprintf(q, sizeof q, "\"%s\"", argv[1]);
        printf("gamestate_harness %s\n", k[i]);
        const int own = !strcmp(k[i], "setting");
        if (own && !WritePrivateProfileStringA("Menu", "PauseHintFlags", "58D", ini)) { puts("  cannot write the ini"); ++bad; }
        const intptr_t r = _spawnl(_P_WAIT, argv[0], "gamestate_harness", "--run", k[i], q, NULL);
        if (own) DeleteFileA(ini);
        if (r) { printf("  scenario ended with %lld\n", (long long)r); ++bad; }
    }
    printf("gamestate_harness: %s\n", bad ? "FAILED" : "all scenarios passed");
    return bad != 0;
}
