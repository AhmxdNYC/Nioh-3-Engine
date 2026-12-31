// an_mod_test.cpp - Attack Names as a whole with a stand-in Core, Frames, overlay, menu state and GameState: a player who fights, the key,
// the ini, and every partner missing. Not a game test: the two places in the game's code are bytes in this program (the mod searches the
// program it runs in), the "game window" is a hidden window far off the screen, no key is pressed. Built and run by ../build.bat.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
static HWND g_front; static bool g_key, g_shift;
static HWND TestFront() { return g_front; }
static FARPROC WINAPI TestProc(HMODULE h, const char* n);
static HMODULE TestModule(const wchar_t* n) { return n && !wcscmp(n, L"Core.dll") ? (HMODULE)2 : ::GetModuleHandleW(n); }
#define GetForegroundWindow TestFront
#define GetModuleHandleW TestModule
#define GetProcAddress TestProc
#include "../attacknames.cpp"
#include <string>

static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
template <class F> static bool Within(int ms, F&& f) { for (int t = 0; t < ms; t += 10, Sleep(10)) if (f()) return true; return f(); }

// ---- the game's code (offsets as in the game: 0xE8 -> 0x20 -> skill 0xDC, id 0x0C)
__attribute__((section(".text"), used)) static const uint8_t k_skill[] = {
    0x48,0x8B,0x89,0xE8,0,0,0,0x33,0xD2,0x48,0x85,0xC9,0x74,0x11,0x48,0x8B,0x49,0x20,0x8B,0x81,0xDC,0,0,0,0xC1,0xE8,0x1F,0x84,0xC0,0x74,0x04,
    0x0F,0xB7,0xC2,0xC3,0x0F,0xB7,0x81,0xDC,0,0,0,0xC3};
__attribute__((section(".text"), used)) static const uint8_t k_rowid[] = {
    0x48,0x8B,0x80,0xE8,0,0,0,0x48,0x85,0xC0,0x74,0x10,0x48,0x83,0x78,0x20,0,0x74,0x09,0x48,0x8B,0x40,0x20,0x0F,0xB7,0x40,0x0C,0xC3,0x33,0xC0,0xC3};

// ---- the player: a controller, its current action, a sword move table
static uint8_t g_ctrl[0x200], g_act[0x40], g_tab[12 * AO_ROW];
static uint8_t* TRow(int i) { return g_tab + (size_t)i * AO_ROW; }
static void MakeTable() {
    memset(g_tab, 0x55, sizeof g_tab);
    for (int i = 2; i < 10; ++i) {
        for (int k = 0; k < AO_SIG_N; ++k) TRow(i)[k_ao_sig[k].off] = k_ao_sig[k].v;
        *(uint16_t*)(TRow(i) + AO_ROW_ANIM) = (uint16_t)i;
    }
    *(uint16_t*)(TRow(3) + AO_ROW_ANIM) = AO_ANIM_SAMURAI;
    *(uint32_t*)(TRow(3) + AO_ROW_WEAPON) = 0x987020A5;
    *(uint8_t**)(g_ctrl + 0xE8) = g_act;
}

// ---- stand-in tools
static FmSlot g_slots[N3FR_SLOTS + 1];
static double g_gms = 1000; static uint32_t g_frame; static uint32_t g_need; static int g_feeds;
static N3FrFeedFn g_fn; static void* g_fnCtx; static volatile long* g_gate;
static uint32_t FrCaps() { return N3FR_CAP_PROBE; }
static uint32_t FrNeed(const char* who, uint32_t f) { CHECK(!strcmp(who, "AttackNames")); g_need = f; return FrCaps(); }
static int FrAdd(int, N3FrFeedFn fn, void* c, volatile long* gate, const char*) { g_fn = fn; g_fnCtx = c; g_gate = gate; ++g_feeds; return 7; }
static void FrDel(int h) { CHECK(h == 7); g_fn = nullptr; --g_feeds; }
static N3FramesApi g_frames = {};
static int g_sets, g_paints, g_live = 1, g_accept = 1; static bool g_layer; static std::string g_toast;
static int g_lx, g_ly, g_lw, g_lh; static unsigned g_ink; static float g_see = -1.f;
static int OvSet(int id, int x, int y, int w, int h, int W, int H, const void* px, int stride, float a) {
    CHECK(id == N3OV_LAYER_ATTACKS && W == 1920 && H == 1080 && stride == w * 4 && a > 0.f && a <= 1.f);
    g_see = a;
    if (!g_accept) return 0;
    ++g_sets; g_layer = true; g_lx = x; g_ly = y; g_lw = w; g_lh = h;
    if (px) { ++g_paints; unsigned n = 0; for (int i = 0; i < w * h; ++i) n += ((const uint32_t*)px)[i] >> 24 ? 1 : 0; g_ink = n; }
    return 1;
}
static void OvHide(int id) { CHECK(id == N3OV_LAYER_ATTACKS); g_layer = false; }
static int OvLive() { return g_live; }
static int OvToast(const char* t, uint32_t, int) { g_toast = t; return 1; }
static N3OverlayApi g_overlay = {};
static int g_hide, g_menu;
static int MsHide() { return g_hide; }
static int MsOpen() { return g_menu; }
static N3MenuStateApi g_mstate = {};
static uint32_t g_gsOn;
static int32_t GsGet(N3GameState* s) { s->known = 0xFF; s->on = g_gsOn; return 1; }
static N3GameStateApi g_gstate = {};
static int g_keyOff;  // the player set no key; what the settings file means is the Input tool's test
static int32_t InBind(const char* mod, const char* s, const char* k) { CHECK(!strcmp(mod, "AttackNames") && !strcmp(s, "AttackNames") && !strcmp(k, "HotKey")); return 5; }
static volatile long g_polls;  // how often the mod has asked for its key
static uint32_t InPressed(int32_t id) {  // Shift + O while the game is in front
    InterlockedIncrement(&g_polls);
    static bool was; static uint32_t n;
    const bool d = id == 5 && g_key && g_shift && g_front && !g_keyOff;
    if (d && !was) ++n;
    was = d;
    return n;
}
static uint32_t InState(int32_t) { return g_keyOff ? 0u : (uint32_t)'O' << 8; }
static const N3InputApi g_input = {N3_SVC_HDR(N3InputApi, N3_INPUT_VERSION), nullptr, InBind, InPressed, InState};

// ---- stand-in Core
static volatile long g_flag = 1;
static bool g_has[4] = {true, true, true, true}; static int g_refs[4];
static const char* const kSvc[4] = {N3_FRAMES_SVC, N3_OVERLAY_SVC, N3_MENUSTATE_SVC, N3_GAMESTATE_SVC};
static const void* const kTab[4] = {&g_frames, &g_overlay, &g_mstate, &g_gstate};
static const void* CGet(const char* n, uint32_t, uint32_t* size) {
    if (!strcmp(n, N3_INPUT_SVC)) { if (size) *size = sizeof g_input; return &g_input; }
    for (int i = 0; i < 4; ++i) if (g_has[i] && !strcmp(n, kSvc[i])) { if (size) *size = ((const N3SvcHeader*)kTab[i])->size; return kTab[i]; }
    return nullptr;
}
static int CRef(const char* n, int d) { for (int i = 0; i < 4; ++i) if (!strcmp(n, kSvc[i])) return g_refs[i] += d; CHECK(!"unknown service"); return 0; }
static int CAcq(const char* n, const char*) { return CRef(n, 1); }
static int CRel(const char* n, const char*) { return CRef(n, -1); }
static volatile long* CFlag(const char* n) { CHECK(!strcmp(n, "AttackNames") || !strcmp(n, "an_mod_test")); return &g_flag; }
static Nioh3CoreApi g_api = {};
static const Nioh3CoreApi* TestCore(uint32_t) { return &g_api; }
static FARPROC WINAPI TestProc(HMODULE h, const char* n) { return h == (HMODULE)2 ? !strcmp(n, "Nioh3Core_GetApi") ? (FARPROC)(void*)TestCore : nullptr : ::GetProcAddress(h, n); }

// ---- one game frame / one move
static void Tick(double ms = 16.7) { g_gms += ms; ++g_frame; if (g_fn && *g_gate) g_fn(g_fnCtx, ms); }
static void Begin(uint32_t act, uint32_t word, int row) {
    FmSlot& p = g_slots[N3FR_PLAYER];
    p.valid = 1; p.ctrl = (uint64_t)g_ctrl;
    FpRunStart(&p.run, act, g_gms, g_frame);
    *(uint32_t*)g_act = act;
    *(uint8_t**)(g_act + 0x20) = TRow(row);
    *(uint32_t*)(TRow(row) + 0xDC) = word;
    *(uint16_t*)(TRow(row) + 0x0C) = (uint16_t)act;
    Tick();
}
static void Swing(double after) { g_gms += after; FpRunHit(&g_slots[N3FR_PLAYER].run, g_gms, 0); Tick(); }
static AoList List() { AcquireSRWLockShared(&g_lock); const AoList a = g_list; ReleaseSRWLockShared(&g_lock); return a; }
static bool Top(const char* s, int n) { const AoList a = List(); if (a.n == n && !strcmp(a.l[0].name, s)) return true; printf("  list: %d, '%s'\n", a.n, a.n ? a.l[0].name : ""); return false; }
static void SetIni(const char* key, const char* v) { Sleep(20); WritePrivateProfileStringA("AttackNames", key, v, g_set.ini); }
static bool Off() { return !g_feeds && !g_need && !g_refs[0] && !g_refs[1] && !g_refs[2] && !g_refs[3] && !g_layer && !g.pic.wnd && !g.pic.px && !g.on; }
static bool Ready() { return Within(3000, [] { return g_offsOk && g.on && g_gate && *g_gate; }); }
static void Polled() { const long n = g_polls; Within(3000, [&] { return g_polls >= n + 2; }); }  // asked again: what it saw before is done
static void Press(bool shift) { g_shift = shift; g_key = true; Polled(); g_key = false; Polled(); }  // not a fixed time: a busy PC missed it

static void Fight() {
    CHECK(Ready());
    CHECK(g_need == N3FR_NEED_PLAYER && g_feeds == 1 && g_refs[0] == 1);
    Begin(0x61CC, 0xFFFFFFFFu, 5); CHECK(List().n == 0);         // started: not yet
    Swing(150); CHECK(Top("Mid Quick 1", 1));                     // the hit window opens
    Swing(100); CHECK(List().n == 1);
    Begin(0x63AC, 0x4A8E, 6); CHECK(Top("Frost Moon: Earth", 2));  // a martial art: at its start
    Begin(0x63E2, 0x4A8E, 7); CHECK(Top("Frost Moon: Earth", 2));  // its next action: the same line
    Begin(0x6001, 0xFFFFFFFFu, 8); Swing(0); CHECK(List().n == 2);  // a hit window on the first frame: a dodge
    Begin(0x0447, 0xFFFFFFFFu, 8); Swing(200); CHECK(List().n == 2);  // burst counter
    *(uint32_t*)g_act = 0x1234;                                    // the game is already in another action: that row is not this move's
    g_slots[N3FR_PLAYER].run.act = 0x61CC; g_slots[N3FR_PLAYER].run.t0 = g_gms; g_slots[N3FR_PLAYER].run.hits = 0;
    Tick(); CHECK(g_mv.word == AO_ACT_NONE && !g_mv.read);
}
static void Layer() {
    CHECK(Within(2000, [] { Tick(1); return g_layer && g_paints > 0 && g_ink > 200; }));
    CHECK(!g.pic.wnd && g_lx > 1000 && g_lx + g_lw <= 1920 && g_ly == 216);
    const int s = g_sets; CHECK(Within(1000, [&] { Tick(0); return g_sets > s + 5; }));  // kept alive
    g_hide = 1; CHECK(Within(1000, [] { Tick(0); return !g_layer; })); g_hide = 0;
    CHECK(Within(1000, [] { Tick(0); return g_layer; }));
    g_gsOn = N3GS_LOADING; CHECK(Within(1000, [] { Tick(0); return !g_layer; })); g_gsOn = 0;
    CHECK(Within(1000, [] { Tick(0); return g_layer; }));
    const HWND w = g_front; g_front = nullptr; CHECK(Within(1000, [] { Tick(0); return !g_layer; })); g_front = w;
    CHECK(Within(1000, [] { Tick(0); return g_layer; }));
    CHECK(g_see == 1.f); SetIni("Opacity", "50"); CHECK(Within(2000, [] { Tick(0); return g_see == .5f; }));
    const int h = g_lh; SetIni("Size", "36"); CHECK(Within(2000, [&] { Tick(0); return g_lh > h; }));
    g_live = 0; CHECK(Within(1000, [] { Tick(0); return g.pic.wnd && g.pic.wndUp && !g_layer; })); g_live = 1;  // the overlay stops: own window
    CHECK(Within(1000, [] { Tick(0); return g_layer && !g.pic.wndUp; }));
    CHECK(Within(3500, [] { return !g_layer; }));                  // no game frames any more (title screen)
    Tick(9000); CHECK(!Within(300, [] { Tick(0); return g_layer; }));  // every line is old
}
static void Switches() {
    Press(false); CHECK(g_set.v[AOS_ON]);                          // O alone is not the key
    g_menu = 1; Press(true); CHECK(g_set.v[AOS_ON]); g_menu = 0;   // typed in the menu
    const HWND w = g_front; g_front = nullptr; Press(true); CHECK(g_set.v[AOS_ON]); g_front = w;
    Press(true); CHECK(Within(1000, Off) && g_toast == "Attack names OFF" && !GetPrivateProfileIntA("AttackNames", "On", 9, g_set.ini));
    Press(true); CHECK(Ready() && g_toast == "Attack names ON" && List().n == 0 && GetPrivateProfileIntA("AttackNames", "On", 9, g_set.ini) == 1);
    g_keyOff = 1; Press(true); CHECK(g_set.v[AOS_ON]);
    SetIni("On", "0"); CHECK(Within(2000, Off));                   // the menu's row
    SetIni("On", "1"); CHECK(Ready());
    g_flag = 0; Nioh3Mod_SetEnabled(0); CHECK(Within(1000, [] { return Off() && !g_running; }));  // the Mods page: the thread is gone too
    g_flag = 1; Nioh3Mod_SetEnabled(1); CHECK(Ready());
    g_flag = 0; Nioh3Mod_SetEnabled(0); g_flag = 1; Nioh3Mod_SetEnabled(1); Sleep(300); CHECK(g_running && Ready());  // off and on at once
    g_flag = 0; Nioh3Mod_SetEnabled(0); CHECK(Within(1000, [] { return Off() && !g_running; }));
}

int main(int argc, char** argv) {
    if (argc < 2) {  // each case is a process of its own: the mod starts once
        int bad = 0;
        for (const char* c : {"normal", "nooverlay", "refused", "late", "noframes", "otherframes", "hidden", "off", "nocore"}) {
            const std::string cmd = std::string("\"\"") + argv[0] + "\" " + c + "\"";
            bad += system(cmd.c_str()) != 0;
        }
        Sleep(200);
        char log[MAX_PATH]; GetModuleFileNameA(nullptr, log, sizeof log); snprintf(strrchr(log, (char)92), 30, "\\Nioh3AttackNames.log"); if (!bad) DeleteFileA(log);
        printf("an_mod_test: %s\n", bad ? "FAILED" : "all cases passed");
        return bad != 0;
    }
    const std::string c = argv[1];
    DllMain(GetModuleHandleA(nullptr), DLL_PROCESS_ATTACH, nullptr);
    char ini[MAX_PATH]; OwnIniPath((const void*)&Run, "Nioh3AttackNames.ini", ini);
    DeleteFileA(ini);
    if (c != "hidden") WritePrivateProfileStringA("AttackNames", "On", "1", ini);
    MakeTable();
    WNDCLASSW wc = {}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"AnTestGame"; RegisterClassW(&wc);
    g_front = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP, -9000, -9000, 1920, 1080, nullptr, nullptr, wc.hInstance, nullptr);
    g_frames.hdr = N3SvcHeader{sizeof g_frames, N3_FRAMES_VERSION}; g_frames.fp_stride = sizeof(FmSlot); g_frames.caps_now = FrCaps; g_frames.need = FrNeed;
    g_frames.feed_add = FrAdd; g_frames.feed_remove = FrDel; g_frames.fp = g_slots; g_frames.gms = &g_gms; g_frames.frame = &g_frame;
    g_overlay.hdr = N3SvcHeader{sizeof g_overlay, N3_OVERLAY_VERSION}; g_overlay.layer_set = OvSet; g_overlay.layer_hide = OvHide; g_overlay.layer_live = OvLive; g_overlay.toast = OvToast;
    g_mstate.hdr = N3SvcHeader{sizeof g_mstate, N3_MENUSTATE_VERSION}; g_mstate.overlay_hide = MsHide; g_mstate.menu_open = MsOpen;
    g_gstate.hdr = N3SvcHeader{sizeof g_gstate, N3_GAMESTATE_VERSION}; g_gstate.get = GsGet;
    g_api.version = NIOH3_CORE_API_VERSION; g_api.size = sizeof g_api; g_api.svc_get = CGet; g_api.svc_acquire = CAcq; g_api.svc_release = CRel; g_api.mod_flag = CFlag;

    if (c == "nooverlay") g_has[1] = g_has[2] = g_has[3] = false;
    if (c == "refused") g_accept = 0;  // an overlay from before this mod
    if (c == "noframes" || c == "late") g_has[0] = false;
    if (c == "otherframes") g_frames.fp_stride = sizeof(FmSlot) + 8;
    if (c == "off") g_flag = 0;
    CHECK(Nioh3Mod_Init(c == "nocore" ? nullptr : &g_api) == 7);
    if (c == "normal") { Fight(); Layer(); Switches(); }
    if (c == "nooverlay" || c == "refused") {
        Fight();
        CHECK(Within(2000, [] { Tick(1); return g.pic.wnd && g.pic.wndUp; }) && !g_layer);
        if (c == "nooverlay") Press(true); else SetIni("On", "0");
        CHECK(Within(2000, Off));
    }
    if (c == "late") {
        CHECK(Within(2000, [] { return g_offsOk != 0; }) && !g_feeds);
        g_has[0] = true;
        CHECK(Within(3000, [] { return g_feeds == 1; }));
        Fight();
    }
    if (c == "noframes" || c == "otherframes") {
        Sleep(400); CHECK(!g_feeds && !g_layer && !g.pic.wnd && !g_need);
        Press(true); Press(true); CHECK(c != "noframes" || g_toast == "Attack names ON, but the Frames tool is missing");
        Press(true); CHECK(Within(1000, Off));
    }
    if (c == "hidden") {  // as shipped: nothing runs until the key
        Sleep(400); CHECK(Off() && g_running && !g_offsOk);
        Press(true); CHECK(Ready());
    }
    if (c == "off") { Sleep(200); CHECK(Off() && !g_running); }
    if (c == "nocore") { Sleep(400); CHECK(!g.fr && !g_layer && !g.pic.wnd); }
    DeleteFileA(ini);
    printf("%s: %d checks, %d failed\n", c.c_str(), g_checks, g_fail);
    return g_fail != 0;
}
