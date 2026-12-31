// Offline only: exercise the real menu translation unit with synthetic memory/files.
// Link the normal build objects except menu.obj; DllMain is never called for attach.
#include "menu.cpp"
#include <filesystem>
#include <fstream>
#include <sstream>
namespace menu {
#include "menu_our_pages.h"
}
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID);

static std::string ReadFileBytes(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) std::abort();
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

static void Require(bool ok, const char* why) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", why); std::exit(1); }
}

int wmain(int argc, wchar_t** argv) {
    Require(argc == 5, "arguments: fixture-dir wine fg mode");
    const std::filesystem::path root = argv[1];
    const auto ini = (root / L"Nioh3EngineFix.ini").wstring(), menuIni = (root / L"Nioh3Menu.ini").wstring();
    const auto config = root / L"KoeiTecmo" / L"NIOH3" / L"config.xml";
    const std::string before = ReadFileBytes(config);
    // Any legacy path fallback is confined to the disposable fixture.
    Require(SetEnvironmentVariableW(L"LOCALAPPDATA", root.c_str()) != 0, "fixture environment");
    std::vector<uint8_t> memory(0x5300000, 0);
    *reinterpret_cast<int*>(memory.data() + 0x45BB008) = _wtoi(argv[3]);
    const auto snapshot = memory;
    // test8: [Menu] TabOrder / TabHidden load (a hand-written "Menu" in TabHidden is dropped: it can never be hidden)
    WritePrivateProfileStringW(L"Menu", L"TabOrder", L" Outfits | Mods |Outfits|HUD & Meters|Training|Combat & Practice|Bosses", menuIni.c_str());
    WritePrivateProfileStringW(L"Menu", L"TabHidden", L"Hotkeys|Menu|Report/Notes|Bosses", menuIni.c_str());
    menu::Host host;
    host.menuIniPath = menuIni.c_str();
    host.base = memory.data();
    host.knownBuild = true;
    menu::Configure(host);
    Require(ReadFileBytes(config) == before, "startup preserved exact config bytes");
    Require(menu::g_cfg.tabOrder == "Outfits|Mods|Overlays|Modes|Combat & Gameplay" && menu::g_cfg.tabHidden == "Hotkeys|Report & Notes",
            "tab order / hidden tabs loaded from the INI, saved by a version with the old names");
    menu::g_cfg.tabOrder = "Saves|QoL & Visuals|Mods";
    menu::g_cfg.tabHidden = "Report & Notes|Optimize";
    Require(menu::secs::PlaceOf(menu::kFg) != nullptr, "FG row is a section's readout");
    for (int dir : {-1, 0, 1}) menu::Change(menu::kFg, dir);
    Require(memory == snapshot, "FG input preserved game settings and dirty byte");
    Require(ReadFileBytes(config) == before, "FG input preserved exact config bytes");

    // Simulate a newer user edit after startup; exit/save must keep this version.
    const std::string edited = ReadFileBytes(root / L"edited.xml");
    { std::ofstream f(config, std::ios::binary | std::ios::trunc); f << edited;
      Require(bool(f), "write simulated user edit"); }
    menu::g_cfg.panelHeightPct = 77;
    menu::StartSave();
    const ULONGLONG deadline = GetTickCount64() + 10000;
    while (menu::g_saveState == 1 && GetTickCount64() < deadline) Sleep(1);
    Require(menu::g_saveState == 2, "own-INI save completed");
    Require(GetPrivateProfileIntW(L"Menu", L"PanelHeight", 0, menuIni.c_str()) == 77,
            "own-INI choice persisted");
    Require(GetPrivateProfileIntW(L"Menu", L"PanelHeight", -1, ini.c_str()) == -1, "menu choice not written to Nioh3EngineFix.ini");
    {
        wchar_t tb[256];
        GetPrivateProfileStringW(L"Menu", L"TabOrder", L"", tb, 256, menuIni.c_str());
        Require(!wcscmp(tb, L"Saves|QoL & Visuals|Mods"), "tab order saved to the INI");
        GetPrivateProfileStringW(L"Menu", L"TabHidden", L"", tb, 256, menuIni.c_str());
        Require(!wcscmp(tb, L"Report & Notes|Optimize"), "hidden tabs saved to the INI");
    }
    Require(ReadFileBytes(config) == edited, "save preserved newer config bytes");
    Require(memory == snapshot, "save preserved game settings and dirty byte");
    Require(DllMain(nullptr, DLL_PROCESS_DETACH, reinterpret_cast<void*>(1)) != FALSE,
            "process exit detach");
    Require(ReadFileBytes(config) == edited, "exit preserved newer config bytes");
    Require(memory == snapshot, "exit preserved game settings and dirty byte");
    printf("PASS mode=%d wine=%d fg=%d: startup/input/save/exit + own INI\n",
           _wtoi(argv[4]), _wtoi(argv[2]), _wtoi(argv[3]));
    return 0;
}
