// ---- first-launch "keep the top-right shortcuts?" popup + [Menu] OverlayKey (Present thread) ---------------------------------
// The decisions live in overlayprompt_calc.h (pure, tested by tests/overlayprompt_test.cpp). This part feeds it the menu's own
// signals, turns the answer into the setting and writes the ini. Input: PadFeed / KeyFeed collect N_* edges into g_promptPressed
// while g_promptOn is 1 (and hide those buttons from the game, like an open menu). Drawing: menu/draw.h DrawOverlayPrompt.
overlayprompt::State g_op;
titlegate::Gate g_opTitleGate;
ULONGLONG g_opTitlePolled = 0;
bool g_opTitleIdle = false;
volatile LONG g_opSaveState = 0;  // 0 idle, 1 running, 2 written, 3 failed (tests wait on it)

// Idle title screen (the same read-only title gate as TITLEGATE / Save files; known build only), polled every 100 ms.
bool PromptTitleIdle(ULONGLONG t) {
    if (!g_host.knownBuild || !g_host.base) return false;
    if (g_opTitlePolled && t - g_opTitlePolled < 100) return g_opTitleIdle;
    g_opTitlePolled = t;
    g_opTitleGate.admitPressAny = true;  // the title's own PRESS ANY BUTTON counts as the title
    titlegate::GuardedRead rd;
    const titlegate::Sample s = titlegate::Read((uintptr_t)g_host.base, rd);
    g_opTitleIdle = g_opTitleGate.Update(s, t) == titlegate::Candidate;
    return g_opTitleIdle;
}

// [Menu] keys written by the popup / overlay key. Only these keys: never the player's other unsaved menu edits.
struct PromptSaveJob {
    std::wstring ini;
    int pauseHint;  // < 0 = leave PauseHint alone
};
DWORD WINAPI PromptSaveThread(LPVOID p) {
    PromptSaveJob* job = static_cast<PromptSaveJob*>(p);
    bool ok = WritePrivateProfileStringW(L"Menu", L"OverlayPromptShown", L"1", job->ini.c_str()) != 0;
    if (job->pauseHint >= 0)
        ok = WritePrivateProfileStringW(L"Menu", L"PauseHint", std::to_wstring(job->pauseHint).c_str(), job->ini.c_str()) != 0 && ok;
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, job->ini.c_str());  // flush the profile cache
    MLOG("overlay prompt: ini %s (OverlayPromptShown = 1%s%d)", ok ? "written" : "write FAILED", job->pauseHint >= 0 ? ", PauseHint = " : "",
         job->pauseHint >= 0 ? job->pauseHint : 1);
    InterlockedExchange(&g_opSaveState, ok ? 2 : 3);
    delete job;
    return 0;
}
void PromptSave(int pauseHint) {
    g_cfg.promptShown = 1;
    if (g_ini.empty()) return;  // no ini path (offline harness without one): an empty name would mean WIN.INI
    PromptSaveJob* job = new (std::nothrow) PromptSaveJob{g_ini, pauseHint};
    if (!job) return;
    InterlockedExchange(&g_opSaveState, 1);
    if (HANDLE h = CreateThread(nullptr, 0, PromptSaveThread, job, 0, nullptr)) {
        CloseHandle(h);
        InterlockedExchange(&g_shrineResyncBaseline, 1);  // our own write is not a Mod Forge edit to echo back
    } else {
        MLOG("overlay prompt: CreateThread failed (%lu) - the answer applies to this session only", GetLastError());
        InterlockedExchange(&g_opSaveState, 3);
        delete job;
    }
}

// the popup goes away: the buttons held right now stay hidden from the game until released (an A / Enter that answered it
// must not reach the game as a fresh press)
void PromptRelease() {
    if (!InterlockedExchange(&g_promptOn, 0)) return;
    for (PadSlot& s : g_pad) s.latch = true;
    InterlockedOr(&g_keyLatch, (LONG)((uint32_t)g_keyHeld & K_NAV));
    InterlockedExchange(&g_promptPressed, 0);
}

void PromptTick(ULONGLONG t) {
    if (g_op.phase == overlayprompt::Phase::Done) {
        PromptRelease();
        return;
    }
    overlayprompt::Inputs in;
    in.shown = g_cfg.promptShown != 0;
    in.pauseHint = g_cfg.pauseHint;
    in.hintPaused = g_paused;
    in.timeStopped = g_stopPaused;
    in.loading = g_pauseReason == 3 || g_lsOn != 0;
    in.busy = g_open || g_disabled || g_rbOn || g_coverToken.load() || t < g_coverNoticeUntil || g_holdSince;
    // the title read only when it can matter (the cheap signals already allow it)
    if (!in.shown && overlayprompt::HintVisible(in.pauseHint, in.hintPaused) && !in.busy && !in.loading && !in.timeStopped)
        in.titleIdle = PromptTitleIdle(t);
    const uint32_t pr = (uint32_t)InterlockedExchange(&g_promptPressed, 0);
    overlayprompt::Press p;
    p.left = (pr & N_LEFT) != 0; p.right = (pr & N_RIGHT) != 0; p.up = (pr & N_UP) != 0; p.down = (pr & N_DOWN) != 0;
    p.ok = (pr & N_OK) != 0; p.back = (pr & N_BACK) != 0;
    const overlayprompt::Phase before = g_op.phase;
    const overlayprompt::Answer a = overlayprompt::Step(g_op, in, p, t);
    if (g_op.phase == overlayprompt::Phase::Showing) {
        if (before != overlayprompt::Phase::Showing) {
            MLOG("overlay prompt: shown (%s, PauseHint %d, showing #%d)", in.titleIdle ? "title screen" : "game paused", in.pauseHint, g_op.shows);
            InterlockedExchange(&g_promptPressed, 0);
            InterlockedExchange(&g_promptOn, 1);
        }
        return;
    }
    if (before == overlayprompt::Phase::Showing && a == overlayprompt::Answer::None && g_op.phase == overlayprompt::Phase::Pending)
        MLOG("overlay prompt: hidden without an answer (%s) - asks again at the next safe moment",
             in.busy ? "mod menu / cover" : in.loading ? "loading" : "game running again");
    PromptRelease();
    if (a == overlayprompt::Answer::Keep) {
        MLOG("overlay prompt: Keep - the top-right reminder stays (PauseHint %d)", g_cfg.pauseHint);
        PromptSave(-1);
    } else if (a == overlayprompt::Answer::Hide) {
        if (g_cfg.pauseHint > 0) g_cfg.pauseHintOn = g_cfg.pauseHint;
        g_cfg.pauseHint = 0;  // = the menu row's OFF
        MLOG("overlay prompt: Hide - PauseHint 0 (menu row 'Mod menu reminder (top-right)' OFF)");
        PromptSave(0);
    }
}

// [Menu] OverlayKey: flips the reminder between off and its last on value (Always by default) and saves it. A short corner note
// says what happened (the note itself is the reminder's place, so 'shown' is visible at once anyway).
void OverlayKeyTick(ULONGLONG t) {
    if (!InterlockedExchange(&g_ovKeyReq, 0)) return;
    if (g_cfg.pauseHint > 0) {
        g_cfg.pauseHintOn = g_cfg.pauseHint;
        g_cfg.pauseHint = 0;
    } else {
        g_cfg.pauseHint = std::clamp(g_cfg.pauseHintOn, 1, 2);
    }
    MLOG("overlay key %s: top-right reminder %s (PauseHint %d)", g_cfg.ovKeyName, g_cfg.pauseHint ? "shown" : "hidden", g_cfg.pauseHint);
    if (!g_open) {
        snprintf(g_coverNotice, sizeof g_coverNotice, g_cfg.pauseHint ? "Shortcuts shown (%s hides them)" : "Shortcuts hidden (%s shows them)",
                 g_cfg.ovKeyName);
        g_coverNoticeUntil = t + 2500;
    }
    PromptSave(g_cfg.pauseHint);  // the player found the switch: the first-launch popup is not needed any more
}

// The popup: centred panel (question, Keep / Hide, the overlay key, where the setting lives, button prompts) and a pulsing amber
// outline + arrow on the top-right reminder (DrawCornerNote ran just before and left its rectangle in g_corner*).
void DrawOverlayPrompt(unsigned W, unsigned H, ULONGLONG t) {
    namespace ms = menu_style;
    namespace op = overlayprompt;
    char keyLine[96] = "";
    if (g_cfg.ovVk) snprintf(keyLine, sizeof keyLine, "%s shows / hides them anytime.", g_cfg.ovKeyName);
    const char* lines[] = {op::kLine1, op::kLine2, keyLine, op::kWhere};
    size_t cols = 0;
    for (const char* l : lines) cols = std::max(cols, strlen(l));
    cols += 4;
    float sc = AutoScale(H);
    sc = std::max(0.5f, std::min(sc, (float)W * 0.92f / ((float)cols * osd::kGlyphW)));
    const float cw = osd::kGlyphW * sc, lineH = (osd::kGlyphH + 4.f) * sc, pad = 2.f * cw;
    const float w = std::floor((float)cols * cw), btnH = lineH + 6.f * sc;
    const float h = std::floor(pad + lineH * 2.f + lineH * 0.6f + btnH + lineH * 0.6f + (keyLine[0] ? lineH : 0.f) + lineH * 1.4f + lineH * 1.6f + pad * 0.5f);
    const float x0 = std::floor(((float)W - w) * 0.5f), y0 = std::floor(((float)H - h) * 0.5f);
    const float p = op::Pulse(t - g_op.shownAt);
    // highlight on the reminder: pulsing outline that breathes outwards + an arrow from below-left pointing at it
    if (g_cornerW > 0) {
        const float s = g_cornerSc, gap = std::floor((2.f + 4.f * p) * s), th = std::max(2.f, std::floor(1.5f * s + 0.5f));
        const float ox = g_cornerX - gap, oy = std::max(0.f, g_cornerY - gap);
        const float ow = std::min((float)W - ox, g_cornerW + 2.f * gap), oh = g_cornerY + g_cornerH + gap - oy;
        const uint32_t col = ((uint32_t)(0x70 + 0x8F * p) << 24) | (ms::kAccent & 0x00FFFFFFu);
        osd::DrawRoundFrame(ox, oy, ow, oh, osd::PanelRadius(s), th, col);
        const float size = std::floor(std::max(32.f, 20.f * sc)), bob = std::floor(5.f * sc * p);
        hint_shapes::Arrow(2, std::floor(g_cornerX - size * 0.85f + bob), std::floor(g_cornerY + g_cornerH + size * 0.05f - bob), size,
                           0xFF000000u | (ms::kAccent & 0x00FFFFFFu));
    }
    ms::Panel(x0, y0, w, h, sc, ms::kPanelBg, 1.0f);
    osd::DrawRect(x0 + pad, y0 + std::floor(sc), w - 2.f * pad, std::max(1.f, std::floor(sc)), ms::kAccent);  // amber top line
    auto centred = [&](const char* s, float y, uint32_t c) { osd::DrawText(std::floor(x0 + (w - (float)strlen(s) * cw) * 0.5f), y, s, c, sc); };
    float y = y0 + pad;
    centred(op::kLine1, y, ms::kTitleText);
    y += lineH;
    centred(op::kLine2, y, cGold);
    y += lineH * 1.6f;
    // Keep / Hide: the selected one is an amber pill, the other a quiet key cap
    const float bw = std::floor(10.f * cw), gapB = std::floor(4.f * cw), bx = std::floor(x0 + (w - 2.f * bw - gapB) * 0.5f);
    for (int i = 0; i < 2; ++i) {
        const float x = bx + (float)i * (bw + gapB);
        const bool sel = g_op.sel == i;
        const float r = std::fmax(3.f, std::floor(3.f * sc));
        osd::DrawRoundRect(x, y, bw, btnH, r, sel ? ms::kAccent : ms::kChipBg);
        osd::DrawRoundFrame(x, y, bw, btnH, r, std::max(1.f, std::floor(sc * 0.75f)), sel ? 0xFFFFFFFFu : ms::kChipBorder);
        const char* lab = i ? op::kHide : op::kKeep;
        osd::DrawText(std::floor(x + (bw - (float)strlen(lab) * cw) * 0.5f), std::floor(y + (btnH - osd::kGlyphH * sc) * 0.5f), lab,
                      sel ? ms::kCapText : ms::kText, sc);
    }
    y += btnH + lineH * 0.6f;
    if (keyLine[0]) { centred(keyLine, y, ms::kTextMuted); y += lineH; }
    y += lineH * 0.4f;
    centred(op::kWhere, y, ms::kTextDim);
    y += lineH * 1.4f;
    // button prompts follow the device in use (A / B badges or Enter / Esc caps)
    const bool keys = InputModality() == MOD_KEY;
    const ms::HintItem items[3] = {{keys ? "Arrows" : "LR", "Choose"}, {keys ? "Enter" : "A", "Select"}, {keys ? "Esc" : "B", "Keep"}};
    float hw = 0;
    for (const auto& it : items) hw += ms::HintW(it.keys, it.label, cw, sc);
    hw -= std::floor(cw * 2.f + 0.5f);
    float hx = std::floor(x0 + (w - hw) * 0.5f);
    for (const auto& it : items) hx = ms::Hint(hx, y, it.keys, it.label, cw, lineH, sc, 1.0f);
}
