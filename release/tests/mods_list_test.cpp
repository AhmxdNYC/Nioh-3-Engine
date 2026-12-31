// The in-game Mods page's own list (mod/tools/menu/menu/modtabs.h, compiled as it is) with made-up mods dropped into a game folder:
// each is a row with its manifest's name, version and group, its [Row] blocks are a settings tab, and no source file names it.
// A folder that goes away takes its row with it. Built and run by test_mods_list.py.
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

static void Quiet(const char*, ...) {}
#define MLOG(...) Quiet(__VA_ARGS__)
namespace reversemods { inline std::wstring GameDir() { return L""; } }  // the test always sets modtabs::g_dirOverride
constexpr int kModsOnMax = 40, kModTabMax = 48, kModItemMax = 160, kCfgGroupMax = 32;  // as in menu_pages.h
namespace modtabs { inline void PlacePages() {} }  // no pages here
#include "../../mod/n3engine/src/core_api.h"
#include "../../mod/shared/abi/modules_abi.h"
// A stand-in Core (menu.cpp takes the real one from menu/coremod.h and menu_rematch_host.h): the module table and the live [Mods] flags.
static const Nioh3CoreApi* g_fakeCore = nullptr;
static N3ModuleInfo g_rows[4];
static int g_rowN = 0;
static volatile long g_dropFlag = 0;
static const N3ModulesApi kTable = {N3_SVC_HDR(N3ModulesApi, N3_MODULES_VERSION), []() -> int32_t { return g_rowN; },
                                    [](int32_t i, uint32_t need) -> const N3ModuleInfo* { return i >= 0 && i < g_rowN && need <= sizeof g_rows[0] ? &g_rows[i] : nullptr; }};
static const void* FakeSvc(const char* name, uint32_t minVersion, uint32_t* size) {
    if (strcmp(name, N3_MODULES_SVC) || minVersion > N3_MODULES_VERSION) return nullptr;
    *size = sizeof kTable;
    return &kTable;
}
static volatile long* FakeFlag(const char* mod) { return strcmp(mod, "DropMod") ? nullptr : &g_dropFlag; }
static const Nioh3CoreApi* CoreApi() { return g_fakeCore; }
static int CoreFlag(const char* mod) {
    volatile long* f = g_fakeCore ? g_fakeCore->mod_flag(mod) : nullptr;
    return f ? (*f ? 1 : 0) : -1;
}
static void Entry(int i, int kind, int state, uint32_t flags, bool image) {
    g_rows[i] = {};
    g_rows[i].size = sizeof g_rows[i];
    g_rows[i].kind = kind; g_rows[i].state = state; g_rows[i].flags = flags;
    g_rows[i].image = image ? GetModuleHandleW(nullptr) : nullptr;
    g_rows[i].name = "DropMod";
}
#include "menu.h"  // the table of the overlay drawing; empty here, nothing is drawn
#include "menu/modtabs.h"

static int g_fail = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++g_fail; } } while (0)

static bool Put(const std::wstring& path, const char* text) {
    for (size_t i = path.find(L'\\', 3); i != std::wstring::npos; i = path.find(L'\\', i + 1)) CreateDirectoryW(path.substr(0, i).c_str(), nullptr);
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"wb") || !f) return false;
    fputs(text, f);
    return fclose(f) == 0;
}
static int Row(const char* name) {
    for (size_t i = 0; i < modtabs::g_names.size(); ++i) if (modtabs::g_names[i] == name) return (int)i;
    return -1;
}

int wmain(int argc, wchar_t** argv) {
    wchar_t full[MAX_PATH];
    if (argc < 2 || !GetFullPathNameW(argv[1], MAX_PATH, full, nullptr)) return 2;
    const std::wstring root = std::wstring(full) + L"\\";
    modtabs::g_dirOverride = root;
    CHECK(Put(root + L"Nioh3Engine.ini", "[Mods]\r\nDropMod=0\r\n"));
    modtabs::Load();
    const size_t ours = modtabs::g_names.size();  // the shipped mods, no manifest there
    CHECK(ours == sizeof kMods / sizeof *kMods && Row("DropMod") < 0 && Row("DropPerf") < 0);

    CHECK(Put(root + L"Mods\\DropMod\\manifest.ini",
              "[Mod]\r\nName=DropMod\r\nVersion=1.2\r\nDll=DropMod.dll\r\nDisplayName=Dropped Mod\r\nTab=Dropped\r\n"
              "Category=HUD & Meters\r\nOrder=145\r\nLiveToggle=1\r\nReportArea=meters\r\nIniPollMs=500\r\nIni=DropMod.ini\r\n"
              "[Row]\r\nType=toggle\r\nLabel=Glow\r\nSection=Drop\r\nKey=Glow\r\nDefault=1\r\n"));
    CHECK(Put(root + L"Performance\\DropPerf\\manifest.ini",
              "[Mod]\r\nName=DropPerf\r\nDll=DropPerf.dll\r\nDisplayName=Dropped Speedup\r\nPack=Old Pack\r\nSubPack=Old Part\r\nOrder=65\r\n"));
    CHECK(Put(root + L"Mods\\Broken\\manifest.ini", "[Mod]\r\nName=\r\n"));
    modtabs::Load();
    modtabs::ReadOn();
    CHECK(modtabs::g_names.size() == ours + 2 && Row("Broken") < 0);
    const int a = Row("DropMod"), b = Row("DropPerf");
    CHECK(a >= 0 && b >= 0);
    if (a >= 0 && b >= 0) {
        CHECK(modtabs::g_disp[a] == "Dropped Mod" && modtabs::g_vers[a] == "1.2" && modtabs::g_mods[a].group == "HUD & Meters");
        CHECK(modtabs::g_disp[b] == "Dropped Speedup" && modtabs::g_mods[b].group == "Installed Mods");  // Pack= is nothing to the menu
        CHECK(modtabs::g_on[a] == 0 && modtabs::g_on[b] == 1);
    }
    const auto tab = std::find_if(modtabs::g_tabs.begin(), modtabs::g_tabs.end(), [](const modtabs::Tab& t) { return t.m.name == "DropMod"; });
    CHECK(tab != modtabs::g_tabs.end() && tab->m.rows.size() == 1 && tab->group == "HUD & Meters");

    // is it running: the loader's table decides; without one, whether its DLL is in the process
    CHECK(!modtabs::Running("DropMod") && modtabs::FactsOf("DropMod").liveToggle && modtabs::FactsOf("DropMod").flag == -1);
    static Nioh3CoreApi core = {};
    core.version = NIOH3_CORE_API_VERSION; core.size = sizeof core; core.svc_get = FakeSvc; core.mod_flag = FakeFlag;
    g_fakeCore = &core;
    CHECK(!modtabs::Running("DropMod"));  // not in the table
    g_rowN = 2; g_dropFlag = 1;
    Entry(0, N3MOD_KIND_TOOL, N3MOD_LOADED, 0, true);  // a tool of that name is not the mod
    Entry(1, N3MOD_KIND_MOD, N3MOD_OFF, 0, false);
    CHECK(!modtabs::Running("DropMod"));
    Entry(1, N3MOD_KIND_MOD, N3MOD_LOADED, 0, true);
    CHECK(modtabs::Running("DropMod") && modtabs::FactsOf("DropMod").flag == 1);
    g_dropFlag = 0;
    CHECK(!modtabs::Running("DropMod") && modtabs::FactsOf("DropMod").loaded);  // switched off live, still loaded
    g_dropFlag = 1;
    Entry(1, N3MOD_KIND_MOD, N3MOD_FAULTED, 0, true);
    CHECK(!modtabs::Running("DropMod"));
    g_fakeCore = nullptr;

    CHECK(DeleteFileW((root + L"Mods\\DropMod\\manifest.ini").c_str()));
    modtabs::Load();
    CHECK(modtabs::g_names.size() == ours + 1 && Row("DropMod") < 0 && Row("DropPerf") >= 0);
    // a folder name in any language; more than 64 mods
    const std::wstring odd = root + L"Mods\\\x30B5\x30E0 \x00E9\x043C\\";
    CHECK(Put(odd + L"manifest.ini", "[Mod]\r\nName=Samurai\r\nDll=Samurai.dll\r\nIni=Samurai.ini\r\nTab=Samurai\r\n[Row]\r\nType=toggle\r\nLabel=Glow\r\nSection=S\r\nKey=Glow\r\nDefault=1\r\n"));
    modtabs::Load();
    const auto st = std::find_if(modtabs::g_tabs.begin(), modtabs::g_tabs.end(), [](const modtabs::Tab& t) { return t.m.name == "Samurai"; });
    CHECK(st != modtabs::g_tabs.end() && modtabs::ResolveManifestIni(root, st->m) == odd + L"Samurai.ini");
    for (int i = 0; i < 70; ++i) {
        const std::string n = "Many" + std::to_string(i);
        CHECK(Put(root + L"Mods\\" + std::wstring(n.begin(), n.end()) + L"\\manifest.ini", ("[Mod]\r\nName=" + n + "\r\nDll=" + n + ".dll\r\n").c_str()));
    }
    modtabs::Load();
    CHECK(modtabs::g_names.size() == kModsOnMax && std::any_of(modtabs::g_facts.begin(), modtabs::g_facts.end(), [](const modtabs::Fact& f) { return f.name == "Many69"; }));  // the page draws 40 rows; the menu knows every mod
    printf("mods_list_test: %s\n", g_fail ? "FAIL" : "OK");
    return g_fail != 0;
}
