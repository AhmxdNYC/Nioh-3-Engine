#define main original_menu_harness_main
#include "menu_harness.cpp"
#undef main
// #anybuild: the mod menu's own game-address check (menu.cpp AnyBuildCheck -> g_anyb, menu/config.h) on the real menu code: the
// Frame Gen rows (frame generation / state / upscaler), the menu freeze (FreezeGame), pause detection (and with it the Outfits
// tab's safety signals) and the overlay prompt's mode-stack sample run on 3.00.02 and on any other DLC2-layout build whose
// addresses were found by pattern; a missing address turns only that feature off (logged + reported). Built and run by build.bat.
int main() {
    using namespace menu;
    {   // #anybuild: the menu's own address check (AnyBuildCheck, g_anyb). 3.00.02 and any other DLC2-layout build whose addresses
        // were found by pattern turn the Frame Gen rows, the menu freeze, pause detection (outfit signals) and the prompt sample on;
        // a missing address turns only that feature off; a pre-DLC2 exe or no game image turns everything off. Never a crash.
        alignas(16) static uint8_t fakeG[0x700] = {};
        static uint64_t gSlot = 0; gSlot = (uint64_t)(uintptr_t)fakeG;
        const auto savedBase = g_host.base; const auto savedKnown = g_host.knownBuild; const AnyBuildOk savedAnyb = g_anyb;
        const bool savedDlc2 = gamerva::g_isDlc2; const auto savedMissing = gamerva::g_sitesMissing;
        const bool savedCtlOk = g_ctlSigOk, savedMenuOk = g_menuSigOk; const auto savedAllowed = g_menuPauseAllowed;
        const int savedFreeze = g_cfg.freezeGame; const LONG savedOpen = g_open, savedDisabled = g_disabled;
        wchar_t skipPath[MAX_PATH]; GetTempPathW(MAX_PATH, skipPath); wcscat_s(skipPath, L"n3_menu_anybuild.skipped.txt");
        DeleteFileW(skipPath); PSkip_SetPathForTest(skipPath);
        g_host.base = reinterpret_cast<decltype(g_host.base)>(reinterpret_cast<uint8_t*>(&gSlot) - kRvaFrameMgrPtr);
        auto allOn = [] { return g_anyb.engineSlots && g_anyb.freeze && g_anyb.pause && g_anyb.prompt && g_anyb.xinputIat; };
        auto allOff = [] { return !g_anyb.engineSlots && !g_anyb.freeze && !g_anyb.pause && !g_anyb.prompt && !g_anyb.xinputIat; };
        auto fgRows = [] { return Visible(kFg) && Visible(kFgState) && Visible(kUpscaler) && Available(kFg); };
        gamerva::g_isDlc2 = false; gamerva::g_sitesMissing = nullptr;
        AnyBuildCheck(true, true);  CHECK(allOn() && fgRows());                       // 3.00.02
        AnyBuildCheck(false, true); CHECK(allOff() && !fgRows() && !Visible(kFgState));  // pre-DLC2 exe
        AnyBuildCheck(true, false); CHECK(allOff());                                  // no game image
        gamerva::g_isDlc2 = true;
        AnyBuildCheck(false, true); CHECK(allOn() && fgRows());                       // 3.00.01 / another DLC2 build, all found
        CHECK(strcmp(NaText(kFg), "frame generation is changed in the game's Options") == 0);
        // one file's address missing: only the feature that uses it is off
        static const char* s_missFile = nullptr;
        gamerva::g_sitesMissing = [](const char* f, uint32_t* first) -> int {
            if (s_missFile && !strcmp(f, s_missFile)) { *first = 0x4759910; return 1; }
            return 0;
        };
        s_missFile = "addresses.h"; AnyBuildCheck(false, true);
        CHECK(!g_anyb.engineSlots && g_anyb.freeze && g_anyb.pause && g_anyb.prompt && g_anyb.xinputIat && !fgRows());
        CHECK(strcmp(NaText(kFg), "not read on this game version - see the log") == 0);
        s_missFile = "freeze.h"; AnyBuildCheck(false, true);
        CHECK(g_anyb.engineSlots && !g_anyb.freeze && g_anyb.pause && g_anyb.prompt && g_anyb.xinputIat);
        s_missFile = "present.h"; AnyBuildCheck(false, true);
        CHECK(g_anyb.engineSlots && g_anyb.freeze && !g_anyb.pause && g_anyb.prompt && g_anyb.xinputIat);
        s_missFile = "titlegate_core.h"; AnyBuildCheck(false, true);
        CHECK(g_anyb.engineSlots && g_anyb.freeze && g_anyb.pause && !g_anyb.prompt && g_anyb.xinputIat);
        s_missFile = "hooks.h"; AnyBuildCheck(false, true);
        CHECK(g_anyb.engineSlots && g_anyb.freeze && g_anyb.pause && g_anyb.prompt && !g_anyb.xinputIat);
        {   // the skipped player-facing features are reported in the skipped-features file (the Report box reads it)
            std::string text; FILE* f = nullptr;
            if (!_wfopen_s(&f, skipPath, L"rb") && f) { char b[4096]; size_t n = fread(b, 1, sizeof b, f); text.assign(b, n); fclose(f); }
            CHECK(text.find("EngineFix menu freeze") != std::string::npos);
            CHECK(text.find("EngineFix game pause / menu detection") != std::string::npos);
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
        // pause detection off: a raised stop flag is not read, and the outfit signals stay off even with a verified control-off code
        g_ctlSigOk = true; g_menuSigOk = false;
        ULONGLONG t = 2000000; uint32_t fc = 1;
        auto tick = [&](uint8_t flags) {
            for (int i = 0; i < 6; ++i) fakeG[kOffStopFlags + i] = (uint8_t)((flags >> i) & 1);
            memcpy(fakeG + kOffFrameCounter, &fc, 4); ++fc; t += 16; PauseDetect(t);
        };
        s_missFile = "present.h"; AnyBuildCheck(false, true);
        g_stopPaused = false; g_pauseCandSince = 0;
        for (int i = 0; i < 25; ++i) tick(0x08);
        CHECK(!g_stopPaused && !OutfitsSignals());
        s_missFile = nullptr; AnyBuildCheck(false, true);
        for (int i = 0; i < 25; ++i) tick(0x08);
        CHECK(g_stopPaused && OutfitsSignals());   // the same flags are read on another DLC2 build once the addresses are found
        tick(0); tick(0);
        // prompt sample: off -> empty (no title / loading signal from the game)
        s_missFile = "titlegate.h"; AnyBuildCheck(false, true);
        g_opSample.readable = true; g_opSample.title = true; g_opPolled = 0;
        PromptPoll(3000000); CHECK(!g_opSample.readable && !g_opSample.title);
        PSkip_SetPathForTest(nullptr); DeleteFileW(skipPath);
        memset(fakeG, 0, sizeof fakeG);
        g_host.base = savedBase; g_host.knownBuild = savedKnown; g_anyb = savedAnyb; gamerva::g_isDlc2 = savedDlc2; gamerva::g_sitesMissing = savedMissing;
        g_ctlSigOk = savedCtlOk; g_menuSigOk = savedMenuOk; g_menuPauseAllowed = savedAllowed; g_cfg.freezeGame = savedFreeze;
        g_open = savedOpen; g_disabled = savedDisabled; g_freezeCounter = 0; g_stopPaused = false; g_gameMenuOpen = 0; g_ovMenuGate = 0;
        g_pauseCandSince = 0; g_opPolled = 0; g_opSample = {};
    }
    puts("ALL PASSED: menu any-build check - Frame Gen rows, freeze, pause detection / outfit signals, prompt sample, XInput slot");
    return 0;
}
