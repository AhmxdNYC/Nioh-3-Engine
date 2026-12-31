#define main original_menu_harness_main
#include "menu_harness.cpp"
#undef main
// First-launch "keep the top-right shortcuts?" popup + [Menu] OverlayKey on the real menu code (menu/overlayprompt.h): when it shows,
// what it draws, that it takes the menu buttons from the game only while up, Keep / Hide / B, the ini keys it writes, and the key.
// N3_MENU_DUMP=file dumps the drawn popup for tests/menu_preview.py (fade 1).
static bool Has(const char* t) { for (auto& s : osd::drawnTexts) if (s == t) return true; return false; }
static bool HasPrefix(const char* t) { for (auto& s : osd::drawnTexts) if (s.rfind(t, 0) == 0) return true; return false; }
static void Clear() { osd::drawnRects.clear(); osd::drawnTexts.clear(); osd::drawnTextColor.clear(); osd::drawnTextX.clear(); osd::drawnTextY.clear(); osd::drawnTextScale.clear(); }
static float DrawP(unsigned W = 1920, unsigned H = 1080) { Clear(); return menu::DrawImpl(W, H); }
static void Dump(const char* tag, float sc) {
    char* dump = nullptr; size_t n = 0;
    if (_dupenv_s(&dump, &n, "N3_MENU_DUMP") || !dump) return;
    std::string path = std::string(dump) + "." + tag + ".txt";
    free(dump);
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "w") || !f) return;
    fprintf(f, "S %g %d %d\n", sc, osd::kGlyphW, osd::kGlyphH);
    for (const auto& r : osd::drawnRects) fprintf(f, "R %g %g %g %g %08X\n", r.x, r.y, r.w, r.h, r.color);
    for (size_t i = 0; i < osd::drawnTexts.size(); ++i)
        fprintf(f, "T %g %g %g %08X %s\n", osd::drawnTextX[i], osd::drawnTextY[i], osd::drawnTextScale[i], osd::drawnTextColor[i], osd::drawnTexts[i].c_str());
    fclose(f);
}
static std::wstring IniGet(const std::wstring& ini, const wchar_t* key) {
    wchar_t b[64] = {};
    GetPrivateProfileStringW(L"Menu", key, L"?", b, 64, ini.c_str());
    return b;
}
static bool WaitSave() {
    for (int i = 0; i < 400 && menu::g_opSaveState == 1; ++i) Sleep(5);
    return menu::g_opSaveState == 2;
}
static void KeyRead(std::initializer_list<uint8_t> down, uint8_t* out = nullptr) {  // one DirectInput read by the game
    uint8_t keys[256] = {};
    for (uint8_t d : down) keys[d] = 0x80;
    menu::g_lastPresent = (LONG64)menu::Now();
    menu::KeyFeed(keys, false);
    if (out) memcpy(out, keys, 256);
}
static WORD PadRead(WORD buttons) {  // one XInputGetState by the game; returns what the game sees
    XINPUT_STATE st{};
    st.Gamepad.wButtons = buttons;
    menu::g_lastPresent = (LONG64)menu::Now();
    menu::PadFeed(0, &st, false);
    return st.Gamepad.wButtons;
}
// a fresh session: not asked yet, reminder Always, game paused (time stopped), ini at `ini`
static void Session(const std::wstring& ini, int pauseHint = 2) {
    using namespace menu;
    g_op = {}; g_tip = {}; g_shareQ = {}; reports::g_asked = true; reports::g_askOk = true; g_sharePoll = []() -> int { return overlayprompt::kSelNone; }; g_opSaveTip = false; g_cfg.tipShown = 1;
    g_opPolled = 0; g_opPlayer = -1; g_opWasLoading = false; g_opLoadEndAt = 0; g_opPlayerSince = 0; g_opPadInputAt = 0;
    g_opPlayerNow = [] { return -1; }; g_gameMenuOpen = 0; g_ctlOff = 0; g_ovKeySrc = 0;
    g_promptOn = 0; g_promptPressed = 0; g_keyLatch = 0; g_keyPrev = 0; g_ovKeyReq = 0; g_ovKeyPrev = false;
    for (auto& s : g_pad) s = {};
    g_open = 0; g_disabled = 0; g_rbOn = 0; g_coverNoticeUntil = 0; g_holdSince = 0; g_lsOn = 0; g_pauseReason = 2;
    g_cfg.promptShown = 0; g_cfg.pauseHint = pauseHint; g_cfg.pauseHintOn = pauseHint ? pauseHint : 2;
    g_cfg.ovVk = VK_F11; g_cfg.ovDik = 0x57; snprintf(g_cfg.ovKeyName, sizeof g_cfg.ovKeyName, "F11"); g_cfg.ovPad = 1;
    g_paused = true; g_stopPaused = true;
    g_menuIni = ini;  // g_ini stays empty: nothing here belongs in Nioh3EngineFix.ini
    DeleteFileW(ini.c_str());
    WritePrivateProfileStringW(L"Menu", L"PauseHint", std::to_wstring(pauseHint).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"Menu", L"OverlayPromptShown", L"0", ini.c_str());
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini.c_str());
    g_opSaveState = 0;
}
static ULONGLONG Show(ULONGLONG t) {  // ticks until it shows; returns the time it showed
    for (ULONGLONG e = t + 4000; t < e; t += 16) {
        menu::PromptTick(t);
        if (menu::g_promptOn) return t;
    }
    return 0;
}

int main() {
    using namespace menu;
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring ini = std::wstring(tmp) + L"n3_overlayprompt_test.ini";
    SavesTab(false); g_rematchSession = 0; g_rematchPage = false; g_modality = MOD_PAD;

    // ---- shows at a safe moment, draws the reminder, highlight and the popup
    Session(ini);
    ULONGLONG t = 100000;
    const ULONGLONG at = Show(t);
    CHECK(at >= t + overlayprompt::kSettleMs && g_promptOn == 1);
    {
        const float sc = DrawP();
        CHECK(sc > 0);
        CHECK(HasPrefix("Mod menu: "));  // the reminder it points at
        CHECK(Has(overlayprompt::kLine1) && Has(overlayprompt::kLine2) && Has("Keep") && Has("Hide"));
        CHECK(Has(overlayprompt::kWhere) && Has("Show/hide this note: F11 (keyboard) | hold View + D-pad Down (controller)") && HasPrefix("Open the mod menu: "));
        CHECK(Has("Choose") && Has("Select") && Has("A") && Has("B"));  // pad prompts
        CHECK(!osd::drawnRects.empty() && osd::drawnRects[0].w == 1920 && osd::drawnRects[0].h == 1080);  // dim backdrop first
        CHECK(g_cornerW > 0 && g_cornerX + g_cornerW <= 1920 && g_cornerY < 100);  // top-right note rect recorded
        Dump("pad", sc);
        g_modality = MOD_KEY;
        DrawP(1280, 720);
        CHECK(Has("Enter") && Has("Esc") && Has("Arrows") && !Has("A") && Has(overlayprompt::kWhere));
        {   // both devices listed whatever the device in use, from the configured keys; everything fits a 1280x720 screen
            const Cfg keep = g_cfg;
            g_cfg.vk = VK_F10; snprintf(g_cfg.keyName, sizeof g_cfg.keyName, "F10"); g_cfg.escDik = 0x01;
            g_cfg.holdMask = XINPUT_GAMEPAD_START; snprintf(g_cfg.holdName, sizeof g_cfg.holdName, "Start"); g_cfg.gesture = 1;
            DrawP(1280, 720);
            CHECK(Has("Open the mod menu: F10 or Esc x3 (keyboard) | Start x3 (controller)"));
            CHECK(Has("Show/hide this note: F11 (keyboard) | hold View + D-pad Down (controller)"));
            for (size_t i = 0; i < osd::drawnTexts.size(); ++i)
                CHECK(osd::drawnTextX[i] >= 0 && osd::drawnTextX[i] + osd::drawnTexts[i].size() * osd::kGlyphW * osd::drawnTextScale[i] <= 1280.f &&
                      osd::drawnTextY[i] >= 0 && osd::drawnTextY[i] < 720.f);
            g_cfg.gesture = 0; g_cfg.holdMs = 1500; g_cfg.escDik = 0;  // hold gesture, no Esc x3
            DrawP(1280, 720);
            CHECK(Has("Open the mod menu: F10 (keyboard) | hold Start 1.5s (controller)"));
            g_cfg = keep;
        }
        Dump("key720", 1);
        g_modality = MOD_PAD;
    }
    // ---- the popup holds the menu keys from the game; Right + Enter = Hide: PauseHint 0 + OverlayPromptShown 1 in the ini
    {
        uint8_t seen[256];
        t = at + overlayprompt::kGraceMs;
        KeyRead({0xCD}, seen); CHECK(seen[0xCD] == 0);  // Right: hidden from the game
        KeyRead({});
        PromptTick(t); CHECK(g_op.sel == 1 && g_promptOn);
        DrawP(); Dump("hide", 1);
        KeyRead({0x1C}, seen); CHECK(seen[0x1C] == 0);  // Enter
        PromptTick(t + 16);
        CHECK(!g_promptOn && g_cfg.pauseHint == 0 && g_cfg.promptShown == 1);
        CHECK(WaitSave());
        CHECK(IniGet(ini, L"PauseHint") == L"0" && IniGet(ini, L"OverlayPromptShown") == L"1");
        KeyRead({0x1C}, seen); CHECK(seen[0x1C] == 0);  // the Enter that answered stays hidden until released
        KeyRead({});
        KeyRead({0x1C}, seen); CHECK(seen[0x1C] == 0x80);  // a new press reaches the game again
        KeyRead({});
        DrawP(); CHECK(!HasPrefix("Mod menu: ") && !Has("Keep"));  // reminder gone, no popup
        for (ULONGLONG e = t + 5000; t < e; t += 16) PromptTick(t);
        CHECK(!g_promptOn);  // never again this session
    }
    // ---- controller: A on the default (Keep) keeps the reminder; pad blanked for the game only while up
    {
        Session(ini);
        CHECK(PadRead(XINPUT_GAMEPAD_A) == XINPUT_GAMEPAD_A); PadRead(0);  // before it shows: the game gets A
        const ULONGLONG s = Show(200000);
        CHECK(s != 0);
        CHECK(PadRead(XINPUT_GAMEPAD_A) == 0);  // A taken by the popup
        PromptTick(s + overlayprompt::kGraceMs);
        CHECK(!g_promptOn && g_cfg.pauseHint == 2 && g_cfg.promptShown == 1);
        CHECK(WaitSave() && IniGet(ini, L"PauseHint") == L"2" && IniGet(ini, L"OverlayPromptShown") == L"1");
        CHECK(PadRead(XINPUT_GAMEPAD_A) == 0);  // still held: latched until released
        PadRead(0);
        CHECK(PadRead(XINPUT_GAMEPAD_A) == XINPUT_GAMEPAD_A);
        PadRead(0);
    }
    // ---- B (with Hide selected) = Keep
    {
        Session(ini);
        const ULONGLONG s = Show(300000);
        PadRead(XINPUT_GAMEPAD_DPAD_RIGHT); PadRead(0);
        PromptTick(s + overlayprompt::kGraceMs); CHECK(g_op.sel == 1);
        PadRead(XINPUT_GAMEPAD_B); PadRead(0);
        PromptTick(s + overlayprompt::kGraceMs + 16);
        CHECK(!g_promptOn && g_cfg.pauseHint == 2 && WaitSave() && IniGet(ini, L"PauseHint") == L"2");
    }
    // ---- unsafe moment: the game unpauses while it is up -> hidden at once, pad passes through, nothing written
    {
        Session(ini);
        const ULONGLONG s = Show(400000);
        CHECK(g_promptOn);
        g_stopPaused = false; g_paused = false;
        PromptTick(s + 500);
        CHECK(!g_promptOn && g_op.phase == overlayprompt::Phase::Pending && g_opSaveState == 0);
        PadRead(0);
        CHECK(PadRead(XINPUT_GAMEPAD_A) == XINPUT_GAMEPAD_A); PadRead(0);
        DrawP(); CHECK(!Has("Keep"));
        // a game menu that keeps time running (inventory, shrine) is not safe either
        g_paused = true; g_gameMenuOpen = 1;
        for (ULONGLONG u = s + 600; u < s + 5000; u += 16) PromptTick(u);
        CHECK(!g_promptOn);
        // the mod menu open is not a moment for it
        g_stopPaused = true; g_open = 1;
        for (ULONGLONG u = s + 6000; u < s + 9000; u += 16) PromptTick(u);
        CHECK(!g_promptOn);
        g_open = 0; g_gameMenuOpen = 0;
        CHECK(Show(s + 10000) != 0);  // back at the next safe moment
        PromptRelease(); g_op.phase = overlayprompt::Phase::Done;
    }
    // ---- v2.0.16: the reminder already off (ini PauseHint 0, not asked yet) is asked anyway; Keep saves the reminder ON
    {
        Session(ini, 0);
        const ULONGLONG s = Show(500000);
        CHECK(s != 0 && g_promptOn);
        DrawP(); CHECK(HasPrefix("Mod menu: ") && Has("Keep"));  // the popup draws the reminder it asks about
        PadRead(XINPUT_GAMEPAD_A); PadRead(0);
        PromptTick(s + overlayprompt::kGraceMs);
        CHECK(!g_promptOn && g_cfg.pauseHint == 2 && g_cfg.promptShown == 1);
        CHECK(WaitSave() && IniGet(ini, L"PauseHint") == L"2" && IniGet(ini, L"OverlayPromptShown") == L"1");
        // the same, answered Hide: off again, and answered
        Session(ini, 0);
        const ULONGLONG s2 = Show(550000);
        CHECK(s2 != 0);
        PadRead(XINPUT_GAMEPAD_DPAD_RIGHT); PadRead(0); PromptTick(s2 + overlayprompt::kGraceMs);
        PadRead(XINPUT_GAMEPAD_A); PadRead(0); PromptTick(s2 + overlayprompt::kGraceMs + 16);
        CHECK(!g_promptOn && g_cfg.pauseHint == 0 && WaitSave() && IniGet(ini, L"PauseHint") == L"0" && IniGet(ini, L"OverlayPromptShown") == L"1");
        Session(ini); g_cfg.promptShown = 1;  // answered in an earlier session
        CHECK(Show(600000) == 0);
    }
    // ---- [Menu] OverlayKey: F11 flips the reminder off / back on, saves it, the game never sees F11
    {
        Session(ini);
        g_op.phase = overlayprompt::Phase::Done;
        uint8_t seen[256];
        KeyRead({0x57}, seen); CHECK(seen[0x57] == 0 && g_ovKeyReq == 1);
        KeyRead({0x57}); KeyRead({});  // held, then released: one toggle
        OverlayKeyTick(Now());  // real clock: the corner note is timed against it
        CHECK(g_cfg.pauseHint == 0 && WaitSave() && IniGet(ini, L"PauseHint") == L"0" && IniGet(ini, L"OverlayPromptShown") == L"1");
        DrawP(); CHECK(Has("Shortcuts hidden (F11 or View+Down shows them)"));
        g_coverNoticeUntil = 0;
        KeyRead({0x57}); KeyRead({});
        OverlayKeyTick(700100);
        CHECK(g_cfg.pauseHint == 2 && WaitSave() && IniGet(ini, L"PauseHint") == L"2");
        // "In game menus" (1) comes back as 1
        g_cfg.pauseHint = 1;
        KeyRead({0x57}); KeyRead({}); OverlayKeyTick(700200); CHECK(g_cfg.pauseHint == 0); WaitSave();
        KeyRead({0x57}); KeyRead({}); OverlayKeyTick(700300); CHECK(g_cfg.pauseHint == 1); WaitSave();
        // the hotkey during the popup hides the reminder and ends the popup for good
        Session(ini);
        const ULONGLONG s = Show(800000);
        CHECK(g_promptOn);
        KeyRead({0x57}); KeyRead({});
        OverlayKeyTick(s + 20); PromptTick(s + 20);
        CHECK(g_cfg.pauseHint == 0 && !g_promptOn && g_op.phase == overlayprompt::Phase::Done);
        WaitSave();
        // OverlayKey None: F11 is the game's
        g_cfg.ovVk = 0; g_cfg.ovDik = 0;
        KeyRead({0x57}, seen); CHECK(seen[0x57] == 0x80 && g_ovKeyReq == 0); KeyRead({});
    }
    // ---- [Menu] OverlayPad: hold View + press D-pad Down = the overlay key; the chord's D-pad Down never reaches the game
    {
        Session(ini);
        g_op.phase = overlayprompt::Phase::Done;
        g_coverNoticeUntil = 0;
        CHECK(PadRead(XINPUT_GAMEPAD_DPAD_DOWN) == XINPUT_GAMEPAD_DPAD_DOWN && g_ovKeyReq == 0); PadRead(0);  // a bare D-Down is the game's
        CHECK(PadRead(XINPUT_GAMEPAD_BACK) == XINPUT_GAMEPAD_BACK);  // View alone passes
        CHECK(PadRead(XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_DPAD_DOWN) == XINPUT_GAMEPAD_BACK && g_ovKeyReq == 1 && g_ovKeySrc == 2);
        CHECK(PadRead(XINPUT_GAMEPAD_DPAD_DOWN) == 0);  // View let go first: D-Down stays hidden until released
        PadRead(0);
        OverlayKeyTick(Now());
        CHECK(g_cfg.pauseHint == 0 && WaitSave() && IniGet(ini, L"PauseHint") == L"0" && IniGet(ini, L"OverlayPromptShown") == L"1");
        DrawP(); CHECK(Has("Shortcuts hidden (F11 or View+Down shows them)"));
        g_coverNoticeUntil = 0;
        PadRead(XINPUT_GAMEPAD_BACK); PadRead(XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_DPAD_DOWN); PadRead(0);
        OverlayKeyTick(Now());
        CHECK(g_cfg.pauseHint == 2 && WaitSave() && IniGet(ini, L"PauseHint") == L"2");
        g_coverNoticeUntil = 0;
        // OverlayPad = 0: the chord is the game's
        g_cfg.ovPad = 0;
        PadRead(XINPUT_GAMEPAD_BACK);
        CHECK(PadRead(XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_DPAD_DOWN) == (XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_DPAD_DOWN) && g_ovKeyReq == 0);
        PadRead(0);
        g_cfg.ovPad = 1;
        // with only the pad chord (OverlayKey None) the popup names it alone
        Session(ini); g_cfg.ovVk = 0; g_cfg.ovDik = 0;
        CHECK(Show(900000) != 0);
        DrawP(); CHECK(Has("Show/hide this note: hold View + D-pad Down (controller)"));
        PromptRelease(); g_op.phase = overlayprompt::Phase::Done;
    }
    // ---- v2.0.16 review: in the field (player loaded, in control, time running) it never shows, idle or not, and the game
    // keeps every button and key; it shows at the first pause instead
    {
        Session(ini); g_stopPaused = false; g_paused = false; g_pauseReason = 0;
        g_opPlayerNow = [] { return 1; };
        for (ULONGLONG u = 950000; u < 960000; u += 16) PromptTick(u);  // 10 s idle in the field (a boss waiting)
        CHECK(!g_promptOn && g_op.phase == overlayprompt::Phase::Pending && g_opPlayer == 1);
        CHECK(PadRead(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_DPAD_DOWN) == (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_DPAD_DOWN)); PadRead(0);
        uint8_t seen[256];
        KeyRead({0x11, 0x1C, 0xC8}, seen); CHECK(seen[0x11] == 0x80 && seen[0x1C] == 0x80 && seen[0xC8] == 0x80); KeyRead({});  // W, Enter, Up
        g_stopPaused = true; g_paused = true;  // the player pauses
        const ULONGLONG s = Show(961000);
        CHECK(s != 0 && g_op.ctx == overlayprompt::Ctx::Paused);
        // unpaused while the player holds A: hidden without an answer, and the held A is NOT latched away from the game
        PadRead(XINPUT_GAMEPAD_A);
        g_stopPaused = false; g_paused = false;
        PromptTick(s + 400);
        CHECK(!g_promptOn && g_op.phase == overlayprompt::Phase::Pending);
        CHECK(PadRead(XINPUT_GAMEPAD_A) == XINPUT_GAMEPAD_A); PadRead(0);
        g_opPlayerNow = [] { return -1; };
        PromptRelease(); g_op.phase = overlayprompt::Phase::Done;
    }
    // ---- v2.0.16 review: the overlay stalls while it is up (ForceCloseIfDead drops g_promptOn): back to Pending, shows again
    {
        Session(ini);
        const ULONGLONG s = Show(970000);
        CHECK(s != 0 && g_op.phase == overlayprompt::Phase::Showing);
        g_promptOn = 0;  // what ForceCloseIfDead does after 1.5 s without a Present
        PromptTick(s + 2000);
        CHECK(g_op.phase == overlayprompt::Phase::Pending && !g_promptOn);
        const ULONGLONG s2 = Show(s + 2016);
        CHECK(s2 != 0 && g_promptOn && g_op.shows == 2);
        PromptRelease(); g_op.phase = overlayprompt::Phase::Done;
    }
    // ---- v2.0.16 review: rapid F11 toggles: one writer, the ini ends on the session's final value
    {
        Session(ini);
        g_op.phase = overlayprompt::Phase::Done;
        for (int i = 0; i < 25; ++i) { g_ovKeyReq = 1; OverlayKeyTick(Now()); }  // 25 flips: 2 -> 0 -> 2 ... ends 0
        CHECK(g_cfg.pauseHint == 0);
        CHECK(WaitSave() && IniGet(ini, L"PauseHint") == L"0" && IniGet(ini, L"OverlayPromptShown") == L"1");
        g_ovKeyReq = 1; OverlayKeyTick(Now());
        CHECK(g_cfg.pauseHint == 2 && WaitSave() && IniGet(ini, L"PauseHint") == L"2");
        g_coverNoticeUntil = 0;
    }
    // ---- the second popup: how to report, right after the first one and only then
    {
        namespace op = overlayprompt;
        auto first = [&](ULONGLONG at0) { Session(ini); g_cfg.tipShown = 0; reports::g_ready = true; reports::g_share = reports::g_asked = false; return Show(at0); };
        const auto fits = [](float W, float H) {
            for (size_t i = 0; i < osd::drawnTexts.size(); ++i)
                CHECK(osd::drawnTextX[i] >= 0 && osd::drawnTextX[i] + osd::drawnTexts[i].size() * osd::kGlyphW * osd::drawnTextScale[i] <= W &&
                      osd::drawnTextY[i] >= 0 && osd::drawnTextY[i] + osd::kGlyphH * osd::drawnTextScale[i] <= H);
        };
        for (int keys = 0; keys < 2; ++keys) {
            const ULONGLONG s = first(1000000);
            const Cfg keep = g_cfg;
            g_modality = keys ? MOD_KEY : MOD_PAD;
            DrawP(); CHECK(Has("Keep") && !Has(op::kTip1) && !ReportTipOn());  // never both
            if (keys) KeyRead({0x1C}); else PadRead(XINPUT_GAMEPAD_A);
            PromptTick(s + op::kGraceMs);
            CHECK(g_promptOn && ReportTipOn() && g_cfg.promptShown == 1 && g_cfg.tipShown == 0);
            g_cfg.vk = VK_F10; snprintf(g_cfg.keyName, sizeof g_cfg.keyName, "F10"); g_cfg.escDik = 0x01;
            g_cfg.holdMask = XINPUT_GAMEPAD_START; snprintf(g_cfg.holdName, sizeof g_cfg.holdName, "Start"); g_cfg.gesture = 1;
            DrawP();
            CHECK(Has(op::kTip1) && Has(op::kTip2) && Has(op::kTipSend) && Has("OK") && !Has("Keep") && !Has(op::kLine1));
            CHECK(Has("1. Open the mod menu: F10 or Esc x3 (keyboard) | Start x3 (controller)"));
            const std::string tab = ReportTabLabel();
            CHECK(!tab.empty() && Has(("2. Go to " + tab + " > Report and turn on 'Share data'.").c_str()) && Has(op::kTipWhy) && Has(op::kTipSent));
            CHECK(Has(keys ? "Enter" : "A") && Has("Close"));
            fits(1920, 1080); Dump(keys ? "tip_key" : "tip_pad", 1);
            for (auto wh : {std::pair<unsigned, unsigned>{1280, 800}, {1280, 720}, {3840, 2160}}) { DrawP(wh.first, wh.second); CHECK(Has(op::kTip1)); fits((float)wh.first, (float)wh.second); if (wh.second == 800) Dump("tip800", 1); }
            reports::g_share = true;  // Share data is on: nothing to turn on
            DrawP(); CHECK(Has(("2. Go to " + tab + " > Report.").c_str()) && !Has(op::kTipWhy) && !Has(op::kTipSent));
            snprintf(g_cfg.keyName, sizeof g_cfg.keyName, "F4"); g_cfg.escDik = 0; g_cfg.holdMask = 0;  // the player's own keys
            DrawP(); CHECK(Has("1. Open the mod menu: F4 (keyboard)"));
            g_cfg = keep; g_cfg.promptShown = 1;
            uint8_t seen[256];
            if (keys) { KeyRead({0x1C}, seen); CHECK(seen[0x1C] == 0); KeyRead({}); } else { CHECK(PadRead(XINPUT_GAMEPAD_A) == 0); PadRead(0); }
            PromptTick(s + 2 * op::kGraceMs); CHECK(ReportTipOn());  // the press that closed the first one does not close it
            if (keys) { KeyRead({0x01}, seen); CHECK(seen[0x01] == 0); } else CHECK(PadRead(XINPUT_GAMEPAD_B) == 0);  // Esc / B, hidden from the game
            PromptTick(s + 2 * op::kGraceMs + 16);
            CHECK(!g_promptOn && !ReportTipOn() && g_cfg.tipShown == 1);
            CHECK(WaitSave() && IniGet(ini, L"ReportTipShown") == L"1" && IniGet(ini, L"OverlayPromptShown") == L"1" && IniGet(ini, L"PauseHint") == L"2");
            if (keys) KeyRead({}); else { CHECK(PadRead(XINPUT_GAMEPAD_B) == 0); PadRead(0); }
            DrawP(); CHECK(!Has(op::kTip1));
            CHECK(Show(s + 5000) == 0);
            g_op = {}; g_tip = {};  // the next start reads the ini
            g_cfg.promptShown = IniGet(ini, L"OverlayPromptShown") == L"1"; g_cfg.tipShown = IniGet(ini, L"ReportTipShown") == L"1";
            CHECK(Show(s + 20000) == 0);
        }
        // answered the first one in an earlier session: alone, once. The reminder stays off when it was turned off.
        Session(ini, 0); g_cfg.promptShown = 1; g_cfg.tipShown = 0; g_modality = MOD_PAD; reports::g_share = true;
        const ULONGLONG a = Show(1100000);
        CHECK(a != 0 && ReportTipOn());
        DrawP(); CHECK(Has(op::kTip1) && !Has(op::kLine1) && !HasPrefix("Mod menu: "));
        PadRead(XINPUT_GAMEPAD_A); PadRead(0); PromptTick(a + op::kGraceMs);
        CHECK(!g_promptOn && WaitSave() && IniGet(ini, L"ReportTipShown") == L"1" && IniGet(ini, L"PauseHint") == L"0");
        // it waits: in the field, while loading, in the mod menu
        for (int k = 0; k < 3; ++k) {
            Session(ini); g_cfg.promptShown = 1; g_cfg.tipShown = 0;
            if (k == 0) { g_stopPaused = false; g_paused = false; } else if (k == 1) g_pauseReason = 3; else g_open = 1;
            CHECK(Show(1200000) == 0 && g_cfg.tipShown == 0);
        }
        // nothing to report with: no Reports tool, no key for the menu, or the player hid the tab
        for (int k = 0; k < 3; ++k) {
            const ULONGLONG s = first(1300000);
            const Cfg keep = g_cfg;
            if (k == 0) reports::g_ready = false;
            else if (k == 1) { g_cfg.vk = 0; g_cfg.escDik = 0; g_cfg.holdMask = 0; }
            else g_cfg.tabHidden = "Report & Notes";
            PadRead(XINPUT_GAMEPAD_A); PadRead(0); PromptTick(s + op::kGraceMs);
            CHECK(!g_promptOn && Show(s + 1000) == 0 && g_cfg.tipShown == 0);
            WaitSave(); CHECK(IniGet(ini, L"ReportTipShown") == L"?");
            g_cfg = keep; reports::g_ready = true;
        }
        Session(ini); g_op.phase = op::Phase::Done;
    }
    // ---- the question about data: at the title, between the two; asked once; only a chosen yes shares
    {
        namespace op = overlayprompt;
        static bool title;
        const auto fresh = [&] {  // both other popups done, the question never asked
            Session(ini); g_cfg.promptShown = 1; g_cfg.tipShown = 1;
            reports::g_ready = true; reports::g_share = false; reports::g_asked = false; reports::g_asks = reports::g_shareSets = reports::g_listOpens = 0;
            title = true;
        };
        const auto tick = [&](ULONGLONG t) { bool closed = false; const bool r = ShareTick(t, false, closed); return std::pair<bool, bool>(r, closed); };
        // the real sample needs the game's mode stack: hold the poll and hand the title in
        const auto hold = [&](ULONGLONG t) { g_opPolled = t; g_opPlayer = title ? 0 : 1; g_opSample = {}; g_opSample.readable = g_opSample.queueEmpty = true; g_opSample.loading = false; g_stopPaused = false; g_paused = false; g_pauseReason = 0; };
        const auto show = [&](ULONGLONG t) -> ULONGLONG { for (ULONGLONG e = t + 3000; t < e; t += 16) { hold(t); tick(t); if (ShareQuestionOn()) return t; } return (ULONGLONG)0; };
        for (int k = 0; k < 6; ++k) {
            fresh();
            const ULONGLONG s = show(2000000);
            CHECK(s != 0 && reports::g_asks == 1 && reports::g_asked && reports::g_shareSets == 0 && !reports::g_share);  // noted as asked before any answer
            g_modality = k & 1 ? MOD_KEY : MOD_PAD;
            DrawP();
            CHECK(Has(op::kShareTitle) && Has(op::kShareWhy) && Has(reports::kPublicList) && Has("Share crash and bug data") && Has("No thanks") && !Has(op::kTip1) && !Has(op::kLine1));
            for (const auto& l : op::kShareLines) CHECK(Has(l.text) && (!l.head[0] || Has(l.head)));
            CHECK(Has(("Any time: " + ReportTabLabel() + " > Share data here, or Tools in Mod Forge.").c_str()));
            CHECK(g_shareHit[0].w == g_shareHit[1].w && g_shareHit[0].h == g_shareHit[1].h && g_shareHit[0].y == g_shareHit[1].y);  // equal buttons
            if (k == 0) Dump("share", 1);
            for (auto wh : {std::pair<unsigned, unsigned>{1280, 800}, {1280, 720}, {3840, 2160}, {3440, 1440}, {1024, 768}}) {
                DrawP(wh.first, wh.second);
                for (size_t i = 0; i < osd::drawnTexts.size(); ++i)
                    CHECK(osd::drawnTextX[i] >= 0 && osd::drawnTextX[i] + osd::drawnTexts[i].size() * osd::kGlyphW * osd::drawnTextScale[i] <= (float)wh.first &&
                          osd::drawnTextY[i] >= 0 && osd::drawnTextY[i] + osd::kGlyphH * osd::drawnTextScale[i] <= (float)wh.second);
                if (wh.second == 800) Dump("share800", 1);
            }
            DrawP();
            const ULONGLONG tq = s + op::kGraceMs;
            bool leak = false;
            const auto press = [&](WORD b, ULONGLONG at) { leak |= PadRead(b) != 0; PadRead(0); hold(at); return tick(at); };  // the game never sees it
            bool yes = false, closed = false;
            if (k == 0) { press(XINPUT_GAMEPAD_A, tq); CHECK(ShareQuestionOn() && reports::g_shareSets == 0); closed = press(XINPUT_GAMEPAD_B, tq + 16).second; }
            if (k == 1) { press(XINPUT_GAMEPAD_DPAD_LEFT, tq); DrawP(); Dump("share_yes", 1); closed = press(XINPUT_GAMEPAD_A, tq + 16).second; yes = true; }
            if (k == 2) { press(XINPUT_GAMEPAD_DPAD_RIGHT, tq); closed = press(XINPUT_GAMEPAD_A, tq + 16).second; }
            if (k == 3) { press(XINPUT_GAMEPAD_DPAD_UP, tq); press(XINPUT_GAMEPAD_A, tq + 16); CHECK(reports::g_listOpens == 1 && ShareQuestionOn()); uint8_t seen[256]; KeyRead({0x01}, seen); CHECK(seen[0x01] == 0); hold(tq + 32); closed = tick(tq + 32).second; }
            if (k >= 4) {  // the mouse, by the drawn places: down and up on the same button
                static float mx, my; static bool left;
                g_sharePoll = [] { return ShareMouse(mx, my, left); };
                const PromptRect y0 = g_shareHit[op::kSelYes], n0 = g_shareHit[op::kSelNo];
                left = false; mx = 5; my = 5; hold(tq); tick(tq);
                left = true; hold(tq + 16); tick(tq + 16); left = false; hold(tq + 32); tick(tq + 32); CHECK(ShareQuestionOn());  // beside it: nothing
                mx = n0.x + 5; my = n0.y + 5; left = true; hold(tq + 48); tick(tq + 48); mx = y0.x + 5; left = false; hold(tq + 64); tick(tq + 64); CHECK(ShareQuestionOn());  // let go elsewhere
                mx = (k == 4 ? y0 : n0).x + 9; left = true; hold(tq + 80); tick(tq + 80); CHECK(ShareQuestionOn()); left = false; hold(tq + 96); closed = tick(tq + 96).second; yes = k == 4;
            }
            CHECK(!leak);
            CHECK(closed && !g_promptOn && reports::g_shareSets == 1 && reports::g_share == yes);
            CHECK(show(s + 9000) == 0);
            g_shareQ = {}; CHECK(show(s + 20000) == 0 && reports::g_asks == 1);  // the next start: never again
        }
        fresh(); reports::g_ready = false; CHECK(show(2100000) == 0 && g_shareQ.phase == op::Phase::Pending);  // no Reports tool
        fresh(); reports::g_asked = true; CHECK(show(2110000) == 0 && g_shareQ.phase == op::Phase::Done);   // Mod Forge asked
        fresh(); reports::g_share = true; CHECK(show(2120000) == 0);                                         // a yes from before
        fresh(); reports::g_askOk = false; CHECK(show(2130000) == 0 && !g_promptOn && reports::g_shareSets == 0);  // it could not be kept that we asked
        fresh(); title = false; CHECK(show(2140000) == 0);
        {   // hidden by a load: nothing is set, back at the title without a second note; the row in the menu answers it too
            fresh(); ULONGLONG s = show(2150000); title = false; hold(s + 400); tick(s + 400);
            CHECK(!g_promptOn && reports::g_shareSets == 0 && !reports::g_share);
            title = true; s = show(s + 1000); CHECK(s != 0 && reports::g_asks == 1);
            title = false; hold(s + 400); tick(s + 400); title = true; ShareAnsweredByRow(); CHECK(show(s + 1000) == 0);
        }
        {   // the order at the title: shortcuts, data, how to report
            fresh(); g_cfg.promptShown = 0; g_cfg.tipShown = 0;
            ULONGLONG tt = 2200000; const auto go = [&](WORD b) { PadRead(b); PadRead(0); tt += 400; hold(tt); PromptTick(tt); };
            for (int i = 0; i < 200 && !g_promptOn; ++i) { tt += 16; hold(tt); PromptTick(tt); }
            CHECK(g_promptOn && !ShareQuestionOn() && !ReportTipOn());
            go(XINPUT_GAMEPAD_A); CHECK(ShareQuestionOn() && !ReportTipOn());
            go(XINPUT_GAMEPAD_DPAD_LEFT); go(XINPUT_GAMEPAD_A); CHECK(!ShareQuestionOn() && ReportTipOn() && reports::g_share);  // yes: the tip follows
            DrawP(); CHECK(Has(op::kTip1) && !Has(op::kTipWhy));
            go(XINPUT_GAMEPAD_A); CHECK(!g_promptOn && g_cfg.tipShown == 1);
            WaitSave();
        }
        for (int k = 0; k < 3; ++k) {  // a no, just now, in an earlier start or in Mod Forge: no tip that says to turn it on, at the title or in a pause
            fresh(); g_cfg.tipShown = 0; reports::g_asked = k != 0;
            ULONGLONG tt = 2300000; const auto run = [&](int n) { for (int i = 0; i < n; ++i) { tt += 16; hold(tt); if (k == 2) { g_stopPaused = true; g_paused = true; } PromptTick(tt); if (ReportTipOn()) return false; } return true; };
            if (k == 2) title = false;
            CHECK(run(200) && ShareQuestionOn() == (k == 0));
            if (k == 0) { tt += 400; PadRead(XINPUT_GAMEPAD_B); PadRead(0); hold(tt); PromptTick(tt); CHECK(!g_promptOn && !reports::g_share && run(200)); }
            CHECK(!g_promptOn && g_cfg.tipShown == 0);
        }
        Session(ini); g_op.phase = op::Phase::Done; reports::g_share = false;
    }
    // ---- the Active Hotkeys tab lists the key
    {
        g_cfg.ovVk = VK_F11; g_cfg.ovDik = 0x57;
        hotkeys::Refresh();
        bool listed = false;
        bool padListed = false;
        for (auto& e : hotkeys::g_entries) {
            listed |= e.action == "Show / hide top-right shortcuts" && e.key == "F11";
            padListed |= e.action == "Show / hide top-right shortcuts (controller)" && e.key == "Back + D-Down";
        }
        CHECK(listed && padListed);
    }
    DeleteFileW(ini.c_str());
    puts("PASS: overlay prompt (safe-moment show, reminder + popup drawn, Right+Enter = Hide saved, A = Keep, B = Keep, input only while up + release latch, hides when unsafe, never re-asks, then the question about data (title only, asked once, nothing chosen, equal buttons, pad, keys, mouse, link), then how to report: once, after it or at the next start, never without Reports, OverlayKey F11 + OverlayPad View+Down toggle + save, field waits for an idle player, hotkeys tab)");
    return 0;
}
