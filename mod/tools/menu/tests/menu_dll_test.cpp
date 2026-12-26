// menu_dll_test.cpp - the built Nioh3Menu.dll under a made-up Core and with no other module, one process per case; no game.
//   menu_dll_test <Nioh3Menu.dll> alone|refused|refused2|oldcore|start|off|hooks
// refused, refused2: another module has "overlay" / "menustate" already.
// alone, refused, refused2, oldcore: the made-up loader never gets done, so the DLL starts nothing: this is its state while mods load.
// start, off: the loader is done and the Present tool is missing. What the DLL starts then, with every switch on and with the menu, the FPS
// counter, the popup and the controller features off in Nioh3Menu.ini. The update check is off and the "Present is missing" box is only counted.
// hooks: the loader is done, the Present tool says its hooks are in and the Reports tool is there: the DLL hooks this exe's XInputGetState,
// and what a report gets as input is what was pressed on the pad.
#include <windows.h>
#include <xinput.h>
#include <share.h>
#include <tlhelp32.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/abi/codes_abi.h"
#include "../../../shared/abi/menustate_abi.h"
#include "../../../shared/abi/n3svc.h"
#include "../../../shared/abi/overlay_abi.h"
#include "../../../shared/abi/present_abi.h"
#include "../../../shared/abi/reports_abi.h"
#include "../../../shared/abi/reset_abi.h"
#include "../../../shared/abi/efstatus_abi.h"
#include "../../../shared/ef_ctx_keys.h"
#include "../../../shared/loader_ctx.h"
#include "../../../shared/menu_ini.h"

static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::string g_refuse;
static int g_out;  // services the DLL has published
static const N3MenuStateApi* g_ms;
static const N3OverlayApi* g_ov;
static const N3CodesApi* g_codes;
static const N3ResetApi* g_reset;
static std::map<std::string, int64_t> g_ctx;

static void FLog(const char*, int, const char*, ...) {}
static int FPublish(const char* name, uint32_t v, const void* t, uint32_t size, const char* owner) {
    const auto* h = static_cast<const N3SvcHeader*>(t);
    if (strcmp(owner, "Menu") || h->size != size || g_refuse == name) return 0;
    ++g_out;
    if (!strcmp(name, N3_MENUSTATE_SVC) && v == N3_MENUSTATE_VERSION && size == sizeof(N3MenuStateApi)) g_ms = static_cast<const N3MenuStateApi*>(t);
    if (!strcmp(name, N3_OVERLAY_SVC) && v == N3_OVERLAY_VERSION && size == sizeof(N3OverlayApi)) g_ov = static_cast<const N3OverlayApi*>(t);
    if (!strcmp(name, N3_RESET_SVC) && v == N3_RESET_VERSION && size == sizeof(N3ResetApi)) g_reset = static_cast<const N3ResetApi*>(t);
    if (!strcmp(name, N3_CODES_SVC) && v == N3_CODES_VERSION && size == sizeof(N3CodesApi)) g_codes = static_cast<const N3CodesApi*>(t);
    return 1;
}
static N3PresentApi g_present;
static N3ReportsApi g_reports;
static bool g_tools;  // the two stand-ins are there
static const void* FGet(const char* name, uint32_t, uint32_t* size) {
    static const N3SvcHeader other = {sizeof other, 1};  // the table of the module that has the name already
    const void* t = nullptr;
    if (g_refuse == name) t = &other;
    else if (g_tools && !strcmp(name, N3_PRESENT_SVC)) t = &g_present;
    else if (g_tools && !strcmp(name, N3_REPORTS_SVC)) t = &g_reports;
    if (size) *size = t ? static_cast<const N3SvcHeader*>(t)->size : 0;
    return t;
}
static int FAcquire(const char*, const char*) { return 0; }
static void FSet(const char* k, int64_t v) { g_ctx[k] = v; }
static int64_t FCtx(const char* k, int64_t def) { const auto i = g_ctx.find(k); return i == g_ctx.end() ? def : i->second; }
static bool g_done;  // the loader is done, and the game's code is unpacked
static uintptr_t FScan(const char*) { return g_done ? 1 : 0; }
static int FTick(int, void (*)(void*), void*, volatile long*, const char*) { return 1; }

static volatile long g_boxes;
static int WINAPI Box(HWND, LPCWSTR, LPCWSTR, UINT) { InterlockedIncrement(&g_boxes); return IDOK; }
// every message box of the DLL is counted, none is shown
static bool CatchBoxes(HMODULE dll) {
    auto* b = reinterpret_cast<uint8_t*>(dll);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b + reinterpret_cast<const IMAGE_DOS_HEADER*>(b)->e_lfanew);
    const void* real = reinterpret_cast<const void*>(GetProcAddress(GetModuleHandleA("user32.dll"), "MessageBoxW"));
    int n = 0;
    for (auto* d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(b + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress); d->Name; ++d)
        for (auto* t = reinterpret_cast<void**>(b + d->FirstThunk); *t; ++t) {
            DWORD old;
            if (*t != real || !VirtualProtect(t, sizeof *t, PAGE_READWRITE, &old)) continue;
            *t = reinterpret_cast<void*>(&Box);
            VirtualProtect(t, sizeof *t, old, &old);
            ++n;
        }
    return n > 0;
}
static int Threads() {
    int n = 0;
    THREADENTRY32 e{sizeof e};
    const HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    for (BOOL ok = Thread32First(s, &e); ok; ok = Thread32Next(s, &e)) n += e.th32OwnerProcessID == GetCurrentProcessId();
    CloseHandle(s);
    return n;
}
static std::string ReadLog(const std::string& path) {
    std::string t(20000, 0);
    size_t n = 0;
    if (FILE* f = _fsopen(path.c_str(), "rb", _SH_DENYNO)) { n = fread(t.data(), 1, t.size(), f); fclose(f); }
    t.resize(n);
    return t;
}
// The menu's ini is where the game reads it: Mods\Tools\Menu below the folder of this exe.
static bool PutIni(const char* text) {
    wchar_t p[MAX_PATH * 2];
    if (!N3Menu_IniW(p, MAX_PATH * 2)) return false;
    DeleteFileW(p);
    if (!text) return true;
    N3Menu_MakeFolder(p);
    FILE* f = nullptr;
    if (_wfopen_s(&f, p, L"wb") || !f) return false;
    fputs(text, f);
    return fclose(f) == 0;
}
// What Engine Fix's install goldens held while the menu was part of it: the log lines, the threads, the hand-over of Engine Fix's status.
static void Started(const std::string& log, bool on, int threadsBefore) {
    std::string t;
    auto has = [&](const char* s) { return t.find(s) != std::string::npos; };
    for (int i = 0; i < 300; ++i, Sleep(100))
        if (t = ReadLog(log); has("Present tool missing") && (!on || has("SonyPad:"))) break;
    Sleep(300);
    t = ReadLog(log);
    CHECK(has("Present tool missing (Mods\\Tools\\Present) - no menu and no overlay this session"));
    CHECK(has(on ? "FpsCounter=1 FrameTime=1 SpeedFactor=1 StartupPopup=1 Position=0" : "FpsCounter=0 FrameTime=1 SpeedFactor=1 StartupPopup=0 Position=0"));
    CHECK(has("enabled - key F10, controller triple-tap Start") == on && has("off in ini ([Menu] Enabled=0)") == !on);
    CHECK(has("Shrine live-reload bridge active") == on);
    CHECK(has("SonyPad:") == on);  // no controller features: the pad read is not even looked for
    CHECK(Threads() > threadsBefore);
    CHECK(g_boxes == (on ? 1 : 0));  // the player is told once that the Present tool is missing, and only if they want something of it
    static N3EfStatus st = {N3_SVC_HDR(N3EfStatus, N3_EFSTATUS_VERSION)};
    CHECK(g_ov->ef_status(&st) == 1);
}

// ---- hooks ----
static intptr_t Nothing() { return 0; }
template <class T>
static void FillTable(T* t, uint32_t version) {  // every function there and doing nothing
    for (size_t at = sizeof(N3SvcHeader); at + sizeof(void*) <= sizeof(T); at += sizeof(void*)) *reinterpret_cast<intptr_t (**)()>(reinterpret_cast<uint8_t*>(t) + at) = &Nothing;
    t->hdr = {(uint32_t)sizeof(T), version};
}
static int32_t FrameAdd(const N3PrFrameClient* c, const char*) {
    N3PrFrame f{};
    f.size = sizeof f;
    f.stage = N3PR_ST_INSTALLED;
    f.result = 1;
    c->fn(c->ctx, &f);
    return 1;
}
static uint32_t Delivered(void) { return 0xFFFFFFFFu; }
static N3RpWriteFn volatile g_input;
static int32_t SourceSet(int32_t source, N3RpWriteFn write, void*) { if (source == N3RP_SOURCE_INPUT) g_input = write; return 1; }
static WORD g_buttons;
static DWORD WINAPI FakePad(DWORD i, XINPUT_STATE* st) {
    if (i) return ERROR_DEVICE_NOT_CONNECTED;
    *st = {};
    st->Gamepad.wButtons = g_buttons;
    return ERROR_SUCCESS;
}
static bool PatchPad() {  // XINPUT1_4's own function answers with the made-up pad; the import of this exe stays as it is
    auto* p = reinterpret_cast<uint8_t*>(GetProcAddress(GetModuleHandleA("XINPUT1_4.dll"), "XInputGetState"));
    DWORD old;
    if (!p || !VirtualProtect(p, 12, PAGE_EXECUTE_READWRITE, &old)) return false;
    const void* to = reinterpret_cast<const void*>(&FakePad);
    p[0] = 0x48; p[1] = 0xB8; memcpy(p + 2, &to, 8); p[10] = 0xFF; p[11] = 0xE0;  // mov rax, to / jmp rax
    return VirtualProtect(p, 12, old, &old) != 0;
}
static std::string Input(uint32_t flags) {
    static char b[65536];
    return std::string(b, g_input(nullptr, b, sizeof b, flags));
}
static void Hooked(const std::string& log) {
    for (int i = 0; i < 300 && (!g_input || ReadLog(log).find("ready - open with") == std::string::npos); ++i) Sleep(100);
    CHECK(ReadLog(log).find("hooked the game's XInputGetState") != std::string::npos);
    CHECK(g_input);
    if (!g_input) return;
    XINPUT_STATE st;
    CHECK(XInputGetState(0, &st) == ERROR_SUCCESS);
    CHECK(Input(0).empty() && Input(N3RP_WRITE_CRASH).empty());
    for (const WORD b : {WORD(XINPUT_GAMEPAD_X), WORD(0)}) { g_buttons = b; CHECK(XInputGetState(0, &st) == ERROR_SUCCESS && st.Gamepad.wButtons == b); }
    static char ring[65536];
    CHECK(g_ms->input_tail(ring, sizeof ring, 100, nullptr) > 0 && strstr(ring, "\"pad\"") && strstr(ring, "\"down\"") && strstr(ring, "\"up\""));
    CHECK(Input(0) == ring);  // a report the player sends
    CHECK(Input(N3RP_WRITE_CRASH) == ring);  // a crash report
}

// nothing draws yet: every call answers, with the "no" the ABI headers define
static void NothingDrawn() {
    char p[4] = "xy", r[4] = "xy";
    const uint32_t px = 0;
    CHECK(g_ms->menu_open() == 0 && g_ms->game_menu_gate() == 0 && g_ms->overlay_hide() == 0);
    CHECK(g_ms->take_action(p, sizeof p, r, sizeof r) == 0);
    int x = 7, y = 7;
    uint64_t at = 7;
    g_ms->last_right_stick(&x, &y, &at);
    CHECK(x == 0 && y == 0 && at == 0);
    const char* const lines[] = {"a"};
    CHECK(g_ov->notice_show(lines, 1, 5.0f) == 0 || g_ov->notice_done() == 0);
    CHECK(g_ov->layer_set(0, 0, 0, 1, 1, 1, 1, &px, 4, 1.0f) == 0 || g_ov->layer_live() == 0);
    g_ov->layer_hide(0);
    { int box[6]; CHECK(g_ov->panel_at(N3OV_PANEL_MENU, box) == 0);  /* closed */ CHECK(g_ov->panel_at(N3OV_PANEL_INPUTS, box) <= 0 && g_ov->panel_at(N3OV_LAYER_ATTACKS, box) <= 0 && g_ov->panel_at(N3OV_PANEL_ROGUE + 1, box) == -1); }
    CHECK(g_ov->layer_live() == 0 && g_ov->fade_alpha() == -1);
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const std::string how = argv[2];
    static Nioh3CoreApi core{};
    core.version = NIOH3_CORE_API_VERSION;
    core.size = sizeof core;
    core.log = FLog;
    core.svc_publish = FPublish;
    core.svc_get = FGet;
    core.svc_acquire = FAcquire;
    core.ctx_set = FSet;
    core.ctx_get = FCtx;
    core.sig_scan = FScan;
    core.tick_add = FTick;
    core.module = [](const wchar_t*) -> void* { return nullptr; };
    if (how == "oldcore") { core.version = 3; core.size = NIOH3_CORE_API_V3_SIZE; }
    if (how == "refused") g_refuse = N3_OVERLAY_SVC;
    if (how == "refused2") g_refuse = N3_MENUSTATE_SVC;
    const bool start = how == "start", off = how == "off", hooks = how == "hooks";
    g_done = start || off || hooks;
    if (hooks) {
        FillTable(&g_present, N3_PRESENT_VERSION);
        g_present.delivered = Delivered;
        g_present.frame_add = FrameAdd;
        FillTable(&g_reports, N3_REPORTS_VERSION);
        g_reports.source_set = SourceSet;
        g_tools = true;
        std::string dir = argv[1];
        const HMODULE fake = LoadLibraryA((dir.substr(0, dir.find_last_of("\\/") + 1) + "t\\core\\Core.dll").c_str());
        const auto set = fake ? reinterpret_cast<void (*)(const Nioh3CoreApi*)>(GetProcAddress(fake, "FakeCore_Set")) : nullptr;
        if (!set || !PatchPad()) { std::printf("the stand-ins could not be set up\n"); return 1; }
        set(&core);
    }
    if (g_done) g_ctx[N3CTX_LOADER_DONE] = 1;
    CHECK(PutIni(start || hooks ? "[Update]\r\nCheck=0\r\nLaunchModForge=0\r\n"
                 : off ? "[Update]\r\nCheck=0\r\nLaunchModForge=0\r\n[Menu]\r\nEnabled=0\r\n[Overlay]\r\nFpsCounter=0\r\n[General]\r\nControllerFeatures=0\r\nStartupPopup=0\r\n" : nullptr));
    std::string log = argv[1];
    log.replace(log.size() - 4, 4, ".log");
    DeleteFileA(log.c_str());
    const HMODULE dll = LoadLibraryA(argv[1]);
    const auto init = dll ? reinterpret_cast<Nioh3Mod_Init_t>(GetProcAddress(dll, "Nioh3Mod_Init")) : nullptr;
    if (!init) { std::printf("%s did not load (%lu)\n", argv[1], GetLastError()); return 1; }
    CHECK(init(nullptr) == 0);
    if (!CatchBoxes(dll)) { std::printf("no message box import found\n"); return 1; }  // never show one on the desktop
    const int threads = Threads();
    const int r = init(&core);
    if (how == "oldcore") CHECK(r == 0 && !g_ms && !g_ov && g_ctx.empty());
    else if (how.rfind("refused", 0) == 0) CHECK(r == 0 && !g_out);  // half a menu is worse than none: the mods would believe it is there
    else {
        CHECK(r == 1 && g_ms && g_ov && g_codes && g_reset && FCtx(N3CTX_EF_CTLFEAT, -1) == (off ? 0 : 1));  // the mods read it in their Init
        if (g_ms && g_ov && !hooks) NothingDrawn();
        if (g_codes) {  // a mod adds its kind in its Init, before the menu runs (the clipboard is left alone)
            const N3CodeKind k = {sizeof k, 1, "ZZ", "Test", "Test", nullptr, nullptr};
            char why[200] = "";
            const int id = g_codes->add(&k);
            CHECK(id > 0 && !g_codes->read(id, L"N3ZZ1-", [](N3Coder*, void*) { return 1; }, nullptr, why, sizeof why) && strstr(why, "cut off"));
        }
        CHECK(ReadLog(log).find("started, on") != std::string::npos);
        if (hooks && g_ms) Hooked(log);
        if ((start || off) && g_ms && g_ov) Started(log, start, threads);
    }
    std::printf("menu_dll_test %s: %s\n", argv[2], g_bad ? "FAILED" : "ok");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_bad != 0);  // the DLL's threads are still waiting for the loader
    return 1;
}
