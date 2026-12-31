// B4 save discipline (audit M1), the real menu translation unit: Mod Forge edits key X in Nioh3Menu.ini while the
// game runs, the player then changes key Y in the in-game menu and closes it. The save must write Y and keep X.
// Offline only (synthetic memory, temp ini). Built and run by tests/run_save_discipline.py, linked like
// settings_preservation_harness.cpp (build.bat's DLL objects minus menu.obj).
#include "menu.cpp"
#include <filesystem>
#include <fstream>
#include <sstream>
namespace menu {
#include "menu_our_pages.h"
}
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
// Another program has the file open and lets nobody else in: for ms, or until Release().
struct Hold {
    HANDLE f, t = nullptr;
    explicit Hold(const wchar_t* path, DWORD ms = 0) : f(CreateFileW(path, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr)) {
        if (ms) t = CreateThread(nullptr, 0, [](void* p) -> DWORD { Hold* h = static_cast<Hold*>(p); Sleep(h->ms_); CloseHandle(h->f); return 0; }, (ms_ = ms, this), 0, nullptr);
    }
    void Release() {
        if (t) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
        else CloseHandle(f);
        t = nullptr;
    }
    bool Held() const { return f != INVALID_HANDLE_VALUE; }
    DWORD ms_ = 0;
};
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
    const std::wstring ini = (root / L"Nioh3EngineFix.ini").wstring(), menuIni = (root / L"Nioh3Menu.ini").wstring();
    SetEnvironmentVariableW(L"LOCALAPPDATA", root.c_str());
    Put(menuIni, L"Menu", L"PanelHeight", L"60");
    Put(menuIni, L"Overlay", L"FpsCounter", L"0");
    Put(menuIni, L"Overlay", L"FrameTime", L"0");
    std::vector<uint8_t> memory(0x5300000, 0);
    menu::Host host;
    host.menuIniPath = menuIni.c_str();
    host.base = memory.data();
    host.knownBuild = true;
    menu::Configure(host);
    Require(padviz::g_opacity100 == 45, "ControllerDisplayOpacity missing from the ini = 0.45, as before the split");

    // The Present thread takes the baseline while the menu is idle and clean.
    menu::SaveBaseTick();
    Require(menu::g_saveBaseValid, "baseline taken while the menu is closed and clean");

    // --- 1. A key read once at the start (PanelHeight): Forge 60 -> 80 while the game runs; the player toggles the FPS counter.
    Put(menuIni, L"Menu", L"PanelHeight", L"80");  // Mod Forge (no live signal)
    const bool fpsBefore = osd::Overlay().fpsCounter != 0;
    menu::Change(menu::kFps, 0);
    Require(menu::g_dirty, "a menu change marks the menu dirty");
    menu::StartSave();
    Require(WaitSave(), "save 1 completed");
    Require(Get(menuIni, L"Menu", L"PanelHeight") == L"80", "X (PanelHeight) keeps the Mod Forge edit");
    Require(Get(menuIni, L"Overlay", L"FpsCounter") == (fpsBefore ? L"0" : L"1"), "Y (FpsCounter) saved");
    Require(Get(menuIni, L"Menu", L"PanelWidth") == L"<none>", "an untouched key is not written");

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
        Require(Get(menuIni, xs.c_str(), xk.c_str()) == savedX, "catalog row X saved after its in-game edit");
        const std::wstring forgeX = savedX == L"1" ? L"0" : L"1";
        Put(menuIni, xs.c_str(), xk.c_str(), forgeX.c_str());  // Mod Forge, NextLaunch row: no signal
        menu::ChangeConfig(ry, 0);
        const std::wstring wantY = setting_ui::Wide(menu::g_configValues.values[(size_t)ry].text.c_str());
        menu::StartSave();
        Require(WaitSave(), "save 2b completed");
        Require(Get(menuIni, xs.c_str(), xk.c_str()) == forgeX, "catalog X keeps the Mod Forge edit (store flag cleared)");
        Require(Get(menuIni, ys.c_str(), yk.c_str()) == wantY, "catalog Y saved");
    }

    // --- 3. Live reload: Forge turns FrameTime on with the signal. The reload applies it in memory; the next save (the
    //        player changes PanelHeight) must not write FrameTime back, and must write PanelHeight.
    menu::SaveBaseTick();  // closed + clean: refreshed (tick throttle: force it)
    menu::SaveBaseCapture();
    Put(menuIni, L"Overlay", L"FrameTime", L"1");
    menu::ShrineSnapshot snap;
    menu::ShrineReadSnapshot(menuIni, snap);
    Require(snap.valid, "snapshot read");
    menu::g_shrineStaged = snap;
    InterlockedExchange(&menu::g_shrinePending, 1);
    menu::ProcessShrineReload();
    Require(osd::Overlay().frameTime != 0, "live reload applied FrameTime");
    Put(menuIni, L"Overlay", L"FrameTime", L"0");  // a later hand edit (no signal yet)
    menu::g_cfg.panelHeightPct = 70;  // the player's change
    menu::g_dirty = true;
    menu::StartSave();
    Require(WaitSave(), "save 3 completed");
    Require(Get(menuIni, L"Overlay", L"FrameTime") == L"0", "a key the reload absorbed is not written back");
    Require(Get(menuIni, L"Menu", L"PanelHeight") == L"70", "the player's change saved");

    // --- 4. A save with no change writes nothing (the file is not touched).
    Put(menuIni, L"Menu", L"PanelHeight", L"90");
    menu::g_dirty = true;
    menu::StartSave();
    Require(WaitSave(), "save 4 completed");
    Require(Get(menuIni, L"Menu", L"PanelHeight") == L"90", "no change: Forge's later value kept");

    // --- 5. The menu saves its own settings in Nioh3Menu.ini and nothing anywhere else. A row of another mod is not the menu's: a
    //        press on its place changes and writes nothing (its owner's section takes presses, ef_rows_test).
    auto row = [](const char* s, const char* k) {
        for (int i = 0; i < menu::kConfigN; ++i)
            if (!strcmp(menu::kConfigSettings[i].section, s) && !strcmp(menu::kConfigSettings[i].key, k)) return i;
        return -1;
    };
    const int hud = row("Menu", "InputDisplay"), ctl = row("General", "ControllerFeatures");
    Require(hud >= 0 && ctl >= 0 && row("General", "ReBarNotice") < 0, "the rows exist, each with its owner");
    Put(ini, L"General", L"ReBarNotice", L"1");  // the player has Engine Fix too
    const auto before = std::filesystem::file_size(ini);
    menu::SaveBaseCapture();
    for (int i : {hud, ctl}) menu::ChangeConfig(i, 0);
    menu::Change(menu::kAssetLogRow, 0);
    menu::g_cfg.panelCols = 90;
    menu::g_dirty = true;
    menu::StartSave();
    Require(WaitSave(), "save 5 completed");
    const struct { const wchar_t *s, *k; } kWhere[] = {{L"Menu", L"PanelWidth"}, {L"Menu", L"InputDisplay"}, {L"General", L"ControllerFeatures"}};
    for (const auto& w : kWhere) Require(Get(menuIni, w.s, w.k) != L"<none>", "a changed setting is in Nioh3Menu.ini");
    Require(Get(menuIni, L"General", L"ReBarNotice") == L"<none>", "another mod's setting is not written");
    Require(std::filesystem::file_size(ini) == before, "Nioh3EngineFix.ini is not touched");
    Require(Get(menuIni, L"Menu", L"PanelWidth") == L"90", "the value is the player's");

    // --- 6. A value for a menu setting left in Nioh3EngineFix.ini is not read, at start and at a live reload.
    Put(ini, L"Menu", L"PanelWidth", L"60");
    Put(ini, L"Overlay", L"FpsCounter", L"7");
    menu::Configure(host);
    menu::ShrineReadSnapshot(menuIni, snap);
    Require(menu::g_cfg.panelCols == 90, "PanelWidth comes from Nioh3Menu.ini");
    Require(snap.cfg[(size_t)row("Overlay", "FpsCounter")] != "7", "the reload reads FpsCounter from Nioh3Menu.ini");

    // --- 5. Another program holds the ini while the menu saves: the save waits for it.
    {
        const std::wstring was = Get(menuIni, L"Overlay", L"FpsCounter"), other = was == L"1" ? L"0" : L"1";
        menu::Change(menu::kFps, 0);
        Hold h(menuIni.c_str(), 600);
        Require(h.Held(), "the test holds the ini");
        menu::StartSave();
        Require(WaitSave(), "save 5 waited until the ini was free");
        h.Release();
        Require(Get(menuIni, L"Overlay", L"FpsCounter") == other, "the change made while the ini was held is saved");

        // --- 6. Held longer than a save tries: it fails, stays unsaved, and the next close writes it with no new press.
        menu::Change(menu::kFps, 0);
        Hold h2(menuIni.c_str());
        menu::StartSave();
        Require(h2.Held() && !WaitSave() && menu::g_saveState == 3, "save 6 fails while the ini stays held");
        h2.Release();
        menu::SaveBaseTick();  // every frame with the menu closed
        Require(menu::g_dirty, "a failed save stays unsaved");
        menu::StartSave();
        Require(WaitSave(), "save 7 completed");
        Require(Get(menuIni, L"Overlay", L"FpsCounter") == was, "the change of the failed save is written by the next one");
        Require(menu::g_saveLeft.empty() && !menu::g_dirty, "nothing left over");
    }

    // --- 7. Closing the menu asks the other mods' sections to save, whatever inis there are: no menu ini, Engine Fix not installed.
    menu::g_menuIni.clear();
    menu::SaveBaseCapture();
    for (auto& c : menu::secs::g_commit) c.due = false;
    menu::g_dirty = true;
    InterlockedExchange(&menu::g_open, 1);
    menu::Close("test");
    int asked = 0;
    for (const auto& c : menu::secs::g_commit) asked += c.due;
    int streaming = 0;
    while (streaming < menu::secs::g_slots && menu::secs::g_secSlot[streaming].mod != "Streaming") ++streaming;
    Require(asked >= 6 && menu::secs::g_commit[(size_t)streaming].due, "every section is asked to save");
    Require(WaitSave(), "nothing of the menu's own to write is no failed save");

    // --- 8. A fresh install without the folder and the ini: the first save makes both.
    const std::wstring fresh = (root / L"Mods" / L"Tools" / L"Menu" / L"Nioh3Menu.ini").wstring();
    menu::g_menuIni = fresh;
    menu::SaveBaseCapture();
    menu::g_cfg.panelCols = 77;
    menu::g_dirty = true;
    menu::StartSave();
    Require(WaitSave(), "save 8 completed");
    Require(Get(fresh, L"Menu", L"PanelWidth") == L"77", "a missing folder is made, and the setting is in it");
    menu::SaveFailTick();
    Require(!menu::g_coverNotice[0], "a save that worked says nothing on the game view");

    // --- 9. A save that cannot be written (the ini's place is a folder) is told on the game view once the menu is closed, one time.
    menu::g_menuIni = (root / L"Mods" / L"Tools").wstring();
    menu::SaveBaseCapture();
    menu::g_cfg.panelCols = 78;
    menu::g_dirty = true;
    menu::StartSave();
    Require(!WaitSave() && menu::g_saveState == 3, "save 9 failed");
    menu::SaveFailTick();
    Require(strstr(menu::g_coverNotice, "could not be saved") != nullptr, "the player is told");
    menu::SetCoverNotice("");
    menu::SaveFailTick();
    Require(!menu::g_coverNotice[0], "and only once");

    if (g_fail) { fprintf(stderr, "save_discipline_harness: %d failure(s)\n", g_fail); return 1; }
    printf("PASS save_discipline_harness: boot-snapshot, catalog and live-reload keys keep Mod Forge edits; only the menu's own settings are saved, in its own ini\n");
    return 0;
}
