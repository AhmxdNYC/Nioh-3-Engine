#define main original_menu_harness_main
#include "menu_harness.cpp"
#undef main
// #anybuild: the mod menu's own game-address check (menu.cpp AnyBuildCheck -> g_anyb, menu/config.h) on the real menu code: the
// menu freeze (FreezeGame) and the overlay prompt's mode-stack sample run on 3.00.02 and on any other DLC2-layout build whose
// addresses were found by pattern; a missing address turns only that feature off (logged + reported). Built and run by build.bat.
int main() {
    using namespace menu;
    {   // #anybuild: the menu's own address check (AnyBuildCheck, g_anyb). 3.00.02 and any other DLC2-layout build whose addresses
        // were found by pattern turn the menu freeze and the prompt sample on;
        // a missing address turns only that feature off; a pre-DLC2 exe or no game image turns everything off. Never a crash.
        alignas(16) static uint8_t fakeG[0x700] = {};
        static uint64_t gSlot = 0; gSlot = (uint64_t)(uintptr_t)fakeG;
        const auto savedBase = g_host.base; const auto savedKnown = g_host.knownBuild; const AnyBuildOk savedAnyb = g_anyb;
        const bool savedDlc2 = gamerva::g_isDlc2; const auto savedMissing = gamerva::g_sitesMissing;
        const auto savedAllowed = g_menuPauseAllowed;
        const int savedFreeze = g_cfg.freezeGame; const LONG savedOpen = g_open, savedDisabled = g_disabled;
        wchar_t skipPath[MAX_PATH]; GetTempPathW(MAX_PATH, skipPath); wcscat_s(skipPath, L"n3_menu_anybuild.skipped.txt");
        DeleteFileW(skipPath); PSkip_SetPathForTest(skipPath);
        g_host.base = reinterpret_cast<decltype(g_host.base)>(reinterpret_cast<uint8_t*>(&gSlot) - kRvaFrameMgrPtr);
        auto allOn = [] { return g_anyb.freeze && g_anyb.prompt && g_anyb.xinputIat; };
        auto allOff = [] { return !g_anyb.freeze && !g_anyb.prompt && !g_anyb.xinputIat; };
        gamerva::g_isDlc2 = false; gamerva::g_sitesMissing = nullptr;
        AnyBuildCheck(true, true);  CHECK(allOn());   // 3.00.02
        AnyBuildCheck(false, true); CHECK(allOff());  // pre-DLC2 exe
        AnyBuildCheck(true, false); CHECK(allOff());                                  // no game image
        gamerva::g_isDlc2 = true;
        AnyBuildCheck(false, true); CHECK(allOn());   // 3.00.01 / another DLC2 build, all found
        // one file's address missing: only the feature that uses it is off
        static const char* s_missFile = nullptr;
        gamerva::g_sitesMissing = [](const char* f, uint32_t* first) -> int {
            if (s_missFile && !strcmp(f, s_missFile)) { *first = 0x4759910; return 1; }
            return 0;
        };
        s_missFile = "freeze.h"; AnyBuildCheck(false, true);
        CHECK(!g_anyb.freeze && g_anyb.prompt && g_anyb.xinputIat);
        s_missFile = "titlegate_core.h"; AnyBuildCheck(false, true);
        CHECK(g_anyb.freeze && !g_anyb.prompt && g_anyb.xinputIat);
        s_missFile = "hooks.h"; AnyBuildCheck(false, true);
        CHECK(g_anyb.freeze && g_anyb.prompt && !g_anyb.xinputIat);
        {   // the skipped player-facing features are reported in the skipped-features file (the Report box reads it)
            std::string text; FILE* f = nullptr;
            if (!_wfopen_s(&f, skipPath, L"rb") && f) { char b[4096]; size_t n = fread(b, 1, sizeof b, f); text.assign(b, n); fclose(f); }
            CHECK(text.find("EngineFix menu freeze") != std::string::npos);
        }
        // freeze: off -> the stop-request counter is never touched; on -> +1 while open, given back on close
        g_menuPauseAllowed = [] { return 1; };
        g_cfg.freezeGame = 1; g_open = 1; g_disabled = 0;
        volatile LONG* counter = reinterpret_cast<volatile LONG*>(fakeG + OffFreezeCounter());
        *counter = 2; g_freezeCounter = 0;
        s_missFile = "freeze.h"; AnyBuildCheck(false, true);
        SyncFreeze(); CHECK(*counter == 2 && !g_freezeCounter);
        s_missFile = nullptr; AnyBuildCheck(false, true);
        SyncFreeze(); CHECK(*counter == 3 && g_freezeCounter);
        g_open = 0; SyncFreeze(); CHECK(*counter == 2 && !g_freezeCounter);
        // the overlay or the menu crashed with the menu open: nothing calls the menu after Disable, so Disable gives game time back,
        // also when another thread is at the counter just then
        const bool savedConf = g_configured, savedOn = g_cfg.enabled;
        g_configured = true; g_cfg.enabled = true;
        g_open = 1; SyncFreeze(); CHECK(*counter == 3 && g_freezeCounter);
        Disable("test"); CHECK(*counter == 2 && !g_freezeCounter && !g_open && g_disabled);
        g_disabled = 0; g_open = 1; SyncFreeze(); CHECK(*counter == 3);
        g_freezeBusy = 1;
        CloseHandle(CreateThread(nullptr, 0, [](void*) -> DWORD { Sleep(20); InterlockedExchange(&g_freezeBusy, 0); return 0; }, nullptr, 0, nullptr));
        Disable("test"); CHECK(*counter == 2 && !g_freezeCounter && !g_freezeBusy);
        g_disabled = 0; g_open = 0; g_configured = savedConf; g_cfg.enabled = savedOn;
        // prompt sample: off -> empty (no title / loading signal from the game)
        s_missFile = "titlegate.h"; AnyBuildCheck(false, true);
        g_opSample.readable = true; g_opSample.title = true; g_opPolled = 0;
        PromptPoll(3000000); CHECK(!g_opSample.readable && !g_opSample.title);
        PSkip_SetPathForTest(nullptr); DeleteFileW(skipPath);
        memset(fakeG, 0, sizeof fakeG);
        g_host.base = savedBase; g_host.knownBuild = savedKnown; g_anyb = savedAnyb; gamerva::g_isDlc2 = savedDlc2; gamerva::g_sitesMissing = savedMissing;
        g_menuPauseAllowed = savedAllowed; g_cfg.freezeGame = savedFreeze;
        g_open = savedOpen; g_disabled = savedDisabled; g_freezeCounter = 0;
        g_opPolled = 0; g_opSample = {};
    }
    puts("ALL PASSED: menu any-build check - freeze, prompt sample, XInput slot");
    return 0;
}
