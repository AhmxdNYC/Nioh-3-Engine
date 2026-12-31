// The built Nioh3ModCombos.dll against a stand-in Core with made-up mods: its page, live switches, what it writes to the ini, the ini
// changed from outside, switched off and on. mc_dll_test.exe <Nioh3ModCombos.dll>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/combos_abi.h"
#include "../../shared/abi/pages_abi.h"
static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++bad; } } while (0)

static struct { const char *a, *b, *as, *bs, *text; int sa, sb; volatile long on; } g_c[] = {
    {"PairA", "PairB", "Pair A", "Pair B", "a made-up bonus", N3COMBO_ON, N3COMBO_ON, 1},
    {"PairZ", "PairA", "Pair Z", "Pair A", "another one", N3COMBO_ON, N3COMBO_OFF, 1},
    {"PairC", "PairA", "Pair C", "Pair A", "all glows", N3COMBO_ON, N3COMBO_ON, 1}};
static int32_t Count(void) { return 3; }
static int32_t Get(int32_t i, N3ComboInfo* o) {
    if (i < 0 || i > 2 || o->size < sizeof *o) return 0;
    o->on = g_c[i].on; o->mod_state = g_c[i].sa; o->partner_state = g_c[i].sb; o->mod = g_c[i].a; o->partner = g_c[i].b;
    o->mod_shown = g_c[i].as; o->partner_shown = g_c[i].bs; o->text = g_c[i].text;
    return 1;
}
static const volatile long* Flag(const char* a, const char* b) { for (int i = 0; i < 3; ++i) if (!strcmp(a, g_c[i].a) && !strcmp(b, g_c[i].b)) return &g_c[i].on; return 0; }
static int32_t Set(const char* a, const char* b, int32_t on) { volatile long* f = (volatile long*)Flag(a, b); if (f) *f = on; return f != 0; }
// PairC's combo with PairA has its own switch, off at first, and a slider and a list, all in PairC's ini
static wchar_t g_pairIni[MAX_PATH];
static const N3ComboSetting g_s[] = {
    {0, N3COMBO_SET_SWITCH, 0, 0, 1, 1, "PairC", "PairA", "Glow", "Its own words.", "Glow", "On", "", g_pairIni},
    {0, N3COMBO_SET_SLIDER, 40, 0, 200, 5, "PairC", "PairA", "Points", "Points help.", "Glow", "Points", "", g_pairIni},
    {0, N3COMBO_SET_LIST, 1, 0, 2, 1, "PairC", "PairA", "Size", "", "Glow", "Size", "Small,Medium,Large", g_pairIni}};
static int32_t SetCount(void) { return 3; }
static int32_t SetGet(int32_t i, N3ComboSetting* o) { if (i < 0 || i > 2 || o->size < sizeof *o) return 0; *o = g_s[i]; o->size = sizeof *o; return 1; }
static const N3CombosApi g_api = {N3_SVC_HDR(N3CombosApi, N3_COMBOS_VERSION), Count, Get, Flag, Set, SetCount, SetGet};

static const N3PageProvider* g_page;
static volatile long g_modOn = 1;
static int g_old;
static void Log(const char* t, int l, const char* f, ...) { (void)t; (void)l; (void)f; }
static volatile long* ModFlag(const char* n) { (void)n; return &g_modOn; }
static const void* SvcGet(const char* n, uint32_t v, uint32_t* s) { (void)v; if (g_old || strcmp(n, "combos")) return 0; if (s) *s = sizeof g_api; return &g_api; }
static int Publish(const char* n, uint32_t v, const void* t, uint32_t s, const char* o) { (void)v; (void)s; (void)o; if (!strcmp(n, "page.ModCombos")) g_page = (const N3PageProvider*)t; return 1; }

static uint64_t g_ses, g_gen;
static N3PageSnapshot g_snap;
static void Copy(void) {
    memset(&g_snap, 0, sizeof g_snap);
    g_snap.size = sizeof g_snap; g_snap.version = N3PAGES_SNAPSHOT_VERSION;
    for (int i = 0; i < 100 && g_page->copy_snapshot(g_ses, &g_snap, sizeof g_snap) != N3PG_OK; ++i) Sleep(1);
    g_gen = g_snap.generation;
}
static void Post(uint32_t a) { for (int i = 0; i < 100 && g_page->post(g_ses, g_gen, a) != N3PG_OK; ++i) { Sleep(1); Copy(); } Copy(); }
static int Has(const char* t) { for (uint32_t i = 0; i < g_snap.row_count; ++i) if (!strcmp(g_snap.rows[i].text, t)) return 1; return 0; }
static char g_ini[MAX_PATH];
static int Ini(const char* k) { return GetPrivateProfileIntA("Combos", k, -1, g_ini); }
static int PairIni(const char* k) { char p[MAX_PATH]; snprintf(p, sizeof p, "%ls", g_pairIni); return GetPrivateProfileIntA("Glow", k, -1, p); }
static int PairUntil(const char* k, int v) { for (int i = 0; i < 300; ++i) { if (PairIni(k) == v) return 1; Sleep(10); } return 0; }
static int RowOf(const char* t) { for (uint32_t i = 0; i < g_snap.row_count; ++i) if (!strcmp(g_snap.rows[i].text, t)) return (int)i; return -1; }
static int Until(const char* k, int v) { for (int i = 0; i < 300; ++i) { if (Ini(k) == v) return 1; Sleep(10); } return 0; }
static int Switch(int i, int v) { for (int n = 0; n < 300; ++n) { if (g_c[i].on == v) return 1; Sleep(10); } return 0; }

int main(int argc, char** argv) {
    static Nioh3CoreApi core;
    char dir[MAX_PATH], dll[MAX_PATH];
    if (argc < 2) return 2;
    GetTempPathA(sizeof dir, dir);
    snprintf(dir + strlen(dir), sizeof dir - strlen(dir), "mc_test_%lu", GetCurrentProcessId());
    CreateDirectoryA(dir, 0);
    snprintf(dll, sizeof dll, "%s\\Nioh3ModCombos.dll", dir);
    snprintf(g_ini, sizeof g_ini, "%s\\Nioh3ModCombos.ini", dir);
    CHECK(CopyFileA(argv[1], dll, FALSE));
    WritePrivateProfileStringA("Combos", "PairA+PairB", "0", g_ini);
    // from before PairC's combo had a switch of its own: it was off here, and on in PairC's ini
    WritePrivateProfileStringA("Combos", "PairA+PairC", "0", g_ini);
    swprintf(g_pairIni, MAX_PATH, L"%hs\\PairC.ini", dir);
    WritePrivateProfileStringW(L"Glow", L"On", L"1", g_pairIni);
    WritePrivateProfileStringW(L"Glow", L"Points", L"55", g_pairIni);
    HMODULE h = LoadLibraryA(dll);
    int (*init)(const Nioh3CoreApi*) = h ? (int (*)(const Nioh3CoreApi*))(void*)GetProcAddress(h, "Nioh3Mod_Init") : 0;
    void (*enable)(int) = h ? (void (*)(int))(void*)GetProcAddress(h, "Nioh3Mod_SetEnabled") : 0;
    if (!init || !enable) { puts("FAIL: exports"); return 1; }
    core.version = 4; core.size = sizeof core; core.log = Log; core.mod_flag = ModFlag; core.svc_get = SvcGet; core.svc_publish = Publish;
    g_old = 1;  // a Core without the list
    enable(0);
    CHECK(init(&core) == 0 && !g_page);
    g_old = 0;
    CHECK(init(&core) == 7 && g_page);
    if (!g_page) return 1;
    CHECK(g_c[0].on == 0 && g_c[1].on == 1);  // the saved choice, before the first frame
    CHECK(g_page->attach(1, &g_ses) == N3PG_OK && !strcmp(g_page->title, "Mod Combos"));
    Copy(); Post(N3PG_OPEN);
    CHECK(!strcmp(g_snap.rows[0].text, "Mod Combos") && !strcmp(g_snap.rows[1].text, "All combos\t[ON]") && g_snap.rows[1].selected);
    CHECK(Has("Pair A + Pair B\ta made-up bonus  [OFF]") && Has("Pair Z + Pair A\tTurn on Pair A  [ON]"));
    CHECK(g_c[2].on == 0 && PairUntil("On", 0) && Until("PairA+PairC", -1) && PairIni("Points") == 55);  // carried over once
    {   const int at = RowOf("Pair C + Pair A\tall glows  [OFF]");  // its settings right below it, what cannot work now last
        CHECK(at > 0 && RowOf("  Points\t< 55 >") == at + 1 && RowOf("  Size\t< Medium >") == at + 2);
        CHECK(RowOf("-- Combos --") == 2 && RowOf("-- Needs another mod --") == at + 3 && RowOf("Pair Z + Pair A\tTurn on Pair A  [ON]") == at + 4); }
    // all off: at once, the choices stay
    Post(N3PG_ACCEPT);
    CHECK(g_c[0].on == 0 && g_c[1].on == 0 && Has("All combos\t[OFF]") && Has("Pair Z + Pair A\tTurn on Pair A  [ON]") && Has("Pair A + Pair B\tAll combos is off  [OFF]"));
    CHECK(Until("All", 0) && Ini("PairA+PairZ") == -1);  // only what was changed is written
    Post(N3PG_DOWN); Post(N3PG_RIGHT);                   // a choice made while all are off
    CHECK(g_c[0].on == 0 && Has("Pair A + Pair B\tAll combos is off  [ON]") && Until("PairA+PairB", 1));
    Post(N3PG_UP); Post(N3PG_LEFT);
    CHECK(g_c[0].on == 0);  // Left on something that is off changes nothing
    Post(N3PG_RIGHT);
    CHECK(g_c[0].on == 1 && g_c[1].on == 1 && Until("All", 1));
    // one alone
    for (int i = 0; i < 5; ++i) Post(N3PG_DOWN);
    Post(N3PG_ACCEPT);
    CHECK(g_c[0].on == 1 && g_c[1].on == 0 && Until("PairA+PairZ", 0));
    Post(N3PG_UP);  // (up from Pair Z: the settings of Pair C)
    CHECK(strstr(g_snap.rows[RowOf("  Size\t< Medium >")].text, "Size") && g_snap.rows[RowOf("  Size\t< Medium >")].selected);
    Post(N3PG_RIGHT); CHECK(Has("  Size\t< Large >") && PairUntil("Size", 2));
    Post(N3PG_ACCEPT); CHECK(Has("  Size\t< Medium >") && PairUntil("Size", 1));
    Post(N3PG_UP); Post(N3PG_RIGHT); CHECK(Has("  Points\t< 60 >") && PairUntil("Points", 60) && strstr(g_snap.footer, "Points help."));
    Post(N3PG_UP); CHECK(strstr(g_snap.footer, "Its own words."));
    Post(N3PG_ACCEPT); CHECK(g_c[2].on == 1 && PairUntil("On", 1) && Ini("PairA+PairC") == -1);
    Sleep(600);
    WritePrivateProfileStringW(L"Glow", L"On", L"0", g_pairIni);  // Mod Forge writes the same key
    WritePrivateProfileStringW(L"Glow", L"Points", L"999", g_pairIni);
    CHECK(Switch(2, 0));
    Copy(); CHECK(Has("  Points\t< 200 >"));
    Post(N3PG_DOWN); Post(N3PG_DOWN); Post(N3PG_DOWN);
    // Mod Forge or a text editor
    Sleep(600);
    WritePrivateProfileStringA("Combos", "PairA+PairB", "0", g_ini);
    CHECK(Switch(0, 0));
    // switched off on the Mods page: everything as without this mod; on again: the choices are back
    enable(0);
    CHECK(g_c[0].on == 1 && g_c[1].on == 1);
    enable(1);
    CHECK(g_c[0].on == 0 && g_c[1].on == 0);
    // the file is held by another program: the choice is live and gets there later
    { HANDLE f = CreateFileA(g_ini, GENERIC_READ, 0, 0, OPEN_EXISTING, 0, 0);
      Post(N3PG_RIGHT); CHECK(g_c[1].on == 1); Sleep(700); CHECK(g_c[1].on == 1);
      CloseHandle(f); CHECK(Until("PairA+PairZ", 1) && g_c[1].on == 1); }
    puts(bad ? "mc_dll_test FAILED" : "mc_dll_test: ok");
    fflush(stdout);
    // the DLL has a thread: it cannot be unloaded here
    DeleteFileA(g_ini); DeleteFileW(g_pairIni);
    TerminateProcess(GetCurrentProcess(), bad != 0);
    return 1;
}
