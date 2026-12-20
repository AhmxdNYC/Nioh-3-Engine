// B4 save discipline (audit M1), the real menu translation unit: Mod Forge edits key X in Nioh3EngineFix.ini while the
// game runs, the player then changes key Y in the in-game menu and closes it. The save must write Y and keep X.
// Offline only (synthetic memory, temp ini). Built and run by tests/run_save_discipline.py, linked like
// settings_preservation_harness.cpp (build.bat's DLL objects minus menu.obj).
#include "../src/menu.cpp"
#include <cstdlib>
#include <filesystem>

static int g_fail = 0;
static void Require(bool ok, const char* why) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", why); ++g_fail; }
}
static std::wstring Get(const std::wstring& ini, const wchar_t* s, const wchar_t* k) {
    wchar_t b[256];
    GetPrivateProfileStringW(s, k, L"<none>", b, 256, ini.c_str());
    return b;
}
static void Put(const std::wstring& ini, const wchar_t* s, const wchar_t* k, const wchar_t* v) {
    WritePrivateProfileStringW(s, k, v, ini.c_str());
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini.c_str());
}
static bool WaitSave() {
    const ULONGLONG deadline = GetTickCount64() + 10000;
    while (menu::g_saveState == 1 && GetTickCount64() < deadline) Sleep(1);
    return menu::g_saveState == 2;
}
// Two plain on/off catalog rows that only the store writes (no legacy id, so StartSave's own list never has them).
static int FindPlainRow(int after) {
    for (int i = after + 1; i < menu::kConfigN; ++i) {
        const auto& d = menu::kConfigSettings[i];
        if (d.kind == setting_ui::Kind::Choice && d.legacy < 0 && d.apply == setting_ui::Apply::NextLaunch && d.choices &&
            !strcmp(d.choices, "0|1") && strcmp(d.section, "Mods"))
            return i;
    }
    return -1;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) { fprintf(stderr, "arguments: fixture-dir\n"); return 2; }
    const std::filesystem::path root = argv[1];
    const std::wstring ini = (root / L"Nioh3EngineFix.ini").wstring();
    SetEnvironmentVariableW(L"LOCALAPPDATA", root.c_str());
    Put(ini, L"Patches", L"WorkerCap", L"4");
    Put(ini, L"Overlay", L"FpsCounter", L"0");
    Put(ini, L"Overlay", L"FrameTime", L"0");
    std::vector<uint8_t> memory(0x5300000, 0);
    menu::Host host;
    host.iniPath = ini.c_str();
    host.base = memory.data();
    host.knownBuild = true;
    host.wine = false;
    menu::Configure(host);
    menu::g_bootWorkerCap = 4;  // the boot-time value the old save wrote back every time

    // The Present thread takes the baseline while the menu is idle and clean.
    menu::SaveBaseTick();
    Require(menu::g_saveBaseValid, "baseline taken while the menu is closed and clean");

    // --- 1. Boot-snapshot key (WorkerCap): Forge 4 -> 8 while the game runs; the player toggles the FPS counter.
    Put(ini, L"Patches", L"WorkerCap", L"8");  // Mod Forge (no live signal for WorkerCap)
    const bool fpsBefore = osd::Overlay().fpsCounter != 0;
    menu::Change(menu::kFps, 0);
    Require(menu::g_dirty, "a menu change marks the menu dirty");
    menu::StartSave();
    Require(WaitSave(), "save 1 completed");
    Require(Get(ini, L"Patches", L"WorkerCap") == L"8", "X (WorkerCap) keeps the Mod Forge edit");
    Require(Get(ini, L"Overlay", L"FpsCounter") == (fpsBefore ? L"0" : L"1"), "Y (FpsCounter) saved");
    Require(Get(ini, L"Menu", L"PanelWidth") == L"<none>", "an untouched key is not written");

    // --- 2. Catalog store row: X edited in game and saved earlier, Forge edits X, player edits catalog row Y.
    const int rx = FindPlainRow(-1), ry = FindPlainRow(rx);
    Require(rx >= 0 && ry >= 0, "two plain catalog rows");
    if (rx >= 0 && ry >= 0) {
        const auto& dx = menu::kConfigSettings[rx];
        const auto& dy = menu::kConfigSettings[ry];
        const std::wstring xs = setting_ui::Wide(dx.section), xk = setting_ui::Wide(dx.key);
        const std::wstring ys = setting_ui::Wide(dy.section), yk = setting_ui::Wide(dy.key);
        menu::ChangeConfig(rx, 0);  // A = cycle
        menu::StartSave();
        Require(WaitSave(), "save 2a completed");
        const std::wstring savedX = setting_ui::Wide(menu::g_configValues.values[(size_t)rx].text.c_str());
        Require(Get(ini, xs.c_str(), xk.c_str()) == savedX, "catalog row X saved after its in-game edit");
        const std::wstring forgeX = savedX == L"1" ? L"0" : L"1";
        Put(ini, xs.c_str(), xk.c_str(), forgeX.c_str());  // Mod Forge, NextLaunch row: no signal
        menu::ChangeConfig(ry, 0);
        const std::wstring wantY = setting_ui::Wide(menu::g_configValues.values[(size_t)ry].text.c_str());
        menu::StartSave();
        Require(WaitSave(), "save 2b completed");
        Require(Get(ini, xs.c_str(), xk.c_str()) == forgeX, "catalog X keeps the Mod Forge edit (store flag cleared)");
        Require(Get(ini, ys.c_str(), yk.c_str()) == wantY, "catalog Y saved");
    }

    // --- 3. Live reload: Forge turns FrameTime on with the signal. The reload applies it in memory; the next save (the
    //        player changes WorkerCap) must not write FrameTime back, and must write WorkerCap.
    menu::SaveBaseTick();  // closed + clean: refreshed (tick throttle: force it)
    menu::SaveBaseCapture();
    Put(ini, L"Overlay", L"FrameTime", L"1");
    menu::ShrineSnapshot snap;
    menu::ShrineReadSnapshot(ini, snap);
    Require(snap.valid, "snapshot read");
    menu::g_shrineStaged = snap;
    InterlockedExchange(&menu::g_shrinePending, 1);
    menu::ProcessShrineReload();
    Require(osd::Overlay().frameTime != 0, "live reload applied FrameTime");
    Put(ini, L"Overlay", L"FrameTime", L"0");  // a later hand edit (no signal yet)
    menu::g_bootWorkerCap = 6;                   // the player's change (the WorkerCap row edits this boot value)
    menu::g_dirty = true;
    menu::StartSave();
    Require(WaitSave(), "save 3 completed");
    Require(Get(ini, L"Overlay", L"FrameTime") == L"0", "a key the reload absorbed is not written back");
    Require(Get(ini, L"Patches", L"WorkerCap") == L"6", "the player's change saved");

    // --- 4. A save with no change writes nothing (the file is not touched).
    Put(ini, L"Patches", L"WorkerCap", L"9");
    menu::g_dirty = true;
    menu::StartSave();
    Require(WaitSave(), "save 4 completed");
    Require(Get(ini, L"Patches", L"WorkerCap") == L"9", "no change: Forge's later value kept");

    if (g_fail) { fprintf(stderr, "save_discipline_harness: %d failure(s)\n", g_fail); return 1; }
    printf("PASS save_discipline_harness: boot-snapshot, catalog and live-reload keys keep Mod Forge edits\n");
    return 0;
}
