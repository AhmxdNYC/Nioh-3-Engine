// ---- first-launch "keep the top-right shortcuts?" popup + [Menu] OverlayKey (Present thread) ---------------------------------
// The decisions live in overlayprompt_calc.h (pure, tested by tests/overlayprompt_test.cpp). This part feeds it the menu's own
// signals, turns the answer into the setting and writes the ini. Input: PadFeed / KeyFeed collect N_* edges into g_promptPressed
// while g_promptOn is 1 (and hide those buttons from the game, like an open menu). Drawing: menu/draw.h DrawOverlayPrompt.
overlayprompt::State g_op;
overlayprompt::ShareState g_shareQ; // the popup after it: may crashes and reports be sent
overlayprompt::TipState g_tip;     // the last one: how to report
titlegate::Gate g_opTitleGate;     // only for the live-reset title object (the boot title is another object: see overlayprompt_calc.h)
ULONGLONG g_opPolled = 0;
titlegate::Sample g_opSample;      // the game's mode stack, polled every 100 ms (read-only, guarded reads)
// 1 = the local player is loaded, 0 = not, -1 = can't tell
int LocalPlayerNow() {
    const uint32_t r = Grva(0x4745348);  // player table pointer
    if (!r || !g_host.base) return -1;
    __try {
        const uintptr_t t = *reinterpret_cast<const uintptr_t*>(g_host.base + r);
        if (!t) return 0;
        return *reinterpret_cast<const uintptr_t*>(t + gamerva::g_playerSlot0Off) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
int (*g_opPlayerNow)() = &LocalPlayerNow;  // the offline tests put their own here
int g_opPlayer = -1;               // g_opPlayerNow()
bool g_opWasLoading = false;
ULONGLONG g_opLoadEndAt = 0, g_opPlayerSince = 0, g_opWaitLogAt = 0;
int g_opWaitLogs = 0;
bool g_opArmedLogged = false;
volatile LONG g_opSaveState = 0;  // 0 idle, 1 running, 2 written, 3 failed (tests wait on it)

// The game's mode stack (the same read-only sample as TITLEGATE / Save files) and the local player, every 100 ms. #anybuild: on any
// build whose mode-stack addresses were found (g_anyb.prompt); otherwise the sample stays empty (no title / loading signal).
void PromptPoll(ULONGLONG t) {
    if (g_opPolled && t - g_opPolled < 100) return;
    g_opPolled = t;
    g_opPlayer = g_opPlayerNow();
    if (!g_anyb.prompt || !g_host.base) { g_opSample = {}; return; }
    titlegate::GuardedRead rd;
    g_opSample = titlegate::Read((uintptr_t)g_host.base, rd);
}

// [Menu] keys written by the popup / overlay key. Only these keys: never the player's other unsaved menu edits.
// v2.0.16 review: one writer. Rapid F11 / View+Down toggles used to start one thread each, and the threads could land in any
// order (the ini could end on an older value than the session). Now each request only replaces the pending value; a single
// writer thread runs while there is one and always writes the newest (PauseHint < 0 = leave it alone).
SRWLOCK g_opSaveLock = SRWLOCK_INIT;
std::wstring g_opSaveIni;
int g_opSaveWant = 0;
bool g_opSaveTip = false;          // also write ReportTipShown = 1
bool g_opSavePending = false, g_opSaveRunning = false, g_opSaveOk = true;
DWORD WINAPI PromptSaveThread(LPVOID) {
    for (;;) {
        AcquireSRWLockExclusive(&g_opSaveLock);
        if (!g_opSavePending) {  // nothing newer: done (state 2 / 3 only now, so a waiter sees the final write)
            g_opSaveRunning = false;
            const bool ok = g_opSaveOk;
            g_opSaveOk = true;
            InterlockedExchange(&g_opSaveState, ok ? 2 : 3);
            ReleaseSRWLockExclusive(&g_opSaveLock);
            return 0;
        }
        g_opSavePending = false;
        const std::wstring ini = g_opSaveIni;
        const int pauseHint = g_opSaveWant;
        const bool tip = g_opSaveTip;
        ReleaseSRWLockExclusive(&g_opSaveLock);
        N3Menu_MakeFolder(ini.c_str());
        bool ok = WritePrivateProfileStringW(L"Menu", L"OverlayPromptShown", L"1", ini.c_str()) != 0;
        if (tip) ok = WritePrivateProfileStringW(L"Menu", L"ReportTipShown", L"1", ini.c_str()) != 0 && ok;
        if (pauseHint >= 0)
            ok = WritePrivateProfileStringW(L"Menu", L"PauseHint", std::to_wstring(pauseHint).c_str(), ini.c_str()) != 0 && ok;
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini.c_str());  // flush the profile cache
        MLOG("overlay prompt: ini %s (OverlayPromptShown = 1%s, PauseHint %d%s)", ok ? "written" : "write FAILED",
             tip ? ", ReportTipShown = 1" : "", pauseHint, pauseHint >= 0 ? "" : " = not touched");
        AcquireSRWLockExclusive(&g_opSaveLock);
        g_opSaveOk = g_opSaveOk && ok;
        ReleaseSRWLockExclusive(&g_opSaveLock);
    }
}
void PromptSave(int pauseHint) {
    g_cfg.promptShown = 1;
    if (g_menuIni.empty()) return;  // no ini path (offline harness without one): an empty name would mean WIN.INI
    AcquireSRWLockExclusive(&g_opSaveLock);
    g_opSaveIni = g_menuIni;
    if (pauseHint >= 0 || !g_opSavePending) g_opSaveWant = pauseHint;  // "leave it alone" never drops a value still to be written
    g_opSaveTip = g_cfg.tipShown != 0;
    g_opSavePending = true;
    InterlockedExchange(&g_opSaveState, 1);
    bool start = !g_opSaveRunning;
    if (start) g_opSaveRunning = true;
    ReleaseSRWLockExclusive(&g_opSaveLock);
    InterlockedExchange(&g_shrineResyncBaseline, 1);  // our own write is not a Mod Forge edit to echo back
    if (!start) return;  // the running writer picks the newest value up
    if (HANDLE h = CreateThread(nullptr, 0, PromptSaveThread, nullptr, 0, nullptr)) {
        CloseHandle(h);
    } else {
        MLOG("overlay prompt: CreateThread failed (%lu) - the answer applies to this session only", GetLastError());
        AcquireSRWLockExclusive(&g_opSaveLock);
        g_opSaveRunning = false;
        g_opSavePending = false;
        ReleaseSRWLockExclusive(&g_opSaveLock);
        InterlockedExchange(&g_opSaveState, 3);
    }
}

// the popup goes away. answered: the buttons held right now stay hidden from the game until released (an A / Enter that
// answered it must not reach the game as a fresh press). Hidden without an answer (the game unpaused / left the title, a load,
// the mod menu): no latch, so nothing the player holds in gameplay is eaten (v2.0.16 review).
void PromptRelease(bool latch = true) {
    if (!InterlockedExchange(&g_promptOn, 0)) return;
    if (latch) {
        for (PadSlot& s : g_pad) s.latch = true;
        InterlockedOr(&g_keyLatch, (LONG)((uint32_t)g_keyHeld & K_NAV));
    }
    InterlockedExchange(&g_promptPressed, 0);
}

// what is on screen now, for both popups
overlayprompt::Inputs PromptInputs(ULONGLONG t) {
    overlayprompt::Inputs in;
    in.shown = false;
    in.pauseHint = g_cfg.pauseHint;
    PromptPoll(t);
    const titlegate::Sample& smp = g_opSample;
    in.loading = g_pauseReason == 3 || g_lsOn != 0 || (smp.readable && smp.loading);
    if (g_opWasLoading && !in.loading) g_opLoadEndAt = t;
    g_opWasLoading = in.loading;
    // title screen: no local player, the mode stack is up with no mode change queued, not loading (boot title and return
    // to title alike; the title gate's own title object only covers the return, see overlayprompt_calc.h)
    in.titleScreen = g_opPlayer == 0 && smp.readable && smp.queueEmpty && !smp.loading;
    in.timeStopped = g_stopPaused;  // the pause menu (58B / 58C); never live gameplay (v2.0.16 review: no Field moment)
    in.busy = g_open || g_disabled || g_rbOn || g_coverToken.load() || t < g_coverNoticeUntil || g_holdSince;
    return in;
}
overlayprompt::Press PromptPress() {
    const uint32_t pr = (uint32_t)InterlockedExchange(&g_promptPressed, 0);
    overlayprompt::Press p;
    p.left = (pr & N_LEFT) != 0; p.right = (pr & N_RIGHT) != 0; p.up = (pr & N_UP) != 0; p.down = (pr & N_DOWN) != 0;
    p.ok = (pr & N_OK) != 0; p.back = (pr & N_BACK) != 0;
    return p;
}

// The top tab that holds the Report page, as the menu shows it; "" = the player hid it.
std::string ReportTabLabel() {
    PackTab tabs[kMaxPacks];
    const int n = BuildPackTabs(tabs, kMaxPacks);
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < tabs[i].subCount; ++k)
            if (tabs[i].subs[k] == kReportTabRow) return tabs[i].label;
    return {};
}
void PromptShortcutLines(char* menuLine, size_t mn, char* noteLine, size_t nn);
bool ReportTipReady() {
    if (!reports::Ready()) return false;
    if (g_shareQ.phase == overlayprompt::Phase::Done && !reports::ShareData()) return false;  // the player said no to the data question
    char menuLine[160] = "", noteLine[160] = "";
    PromptShortcutLines(menuLine, sizeof menuLine, noteLine, sizeof noteLine);
    return menuLine[0] && !ReportTabLabel().empty();
}
bool ReportTipOn() { return g_promptOn && g_tip.phase == overlayprompt::Phase::Showing; }

// ---- the question about data -----------------------------------------------------------------------------------------------------
struct PromptRect { float x = 0, y = 0, w = 0, h = 0; };
PromptRect g_shareHit[3];          // where the two buttons and the link were drawn (render pixels), by ShareSel
unsigned g_shareW = 0, g_shareH = 0;
float g_shareMx = -1, g_shareMy = -1;
bool g_shareMouse = false;         // the mouse moved: draw the pointer (the game hides its own)
bool g_shareLeft = false;
int g_shareDownOn = overlayprompt::kSelNone;
bool ShareQuestionOn() { return g_promptOn && g_shareQ.phase == overlayprompt::Phase::Showing; }

void ShareAnsweredByRow() { g_shareQ.phase = overlayprompt::Phase::Done; }  // the menu's Share data row: that was the answer

int ShareHit(float x, float y) {
    for (int i = 0; i < 3; ++i) {
        const PromptRect& r = g_shareHit[i];
        if (r.w > 0 && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
    }
    return overlayprompt::kSelNone;
}
// The mouse at x, y. Returns what was clicked: pressed and let go on the same thing, so no half click is left for the game.
int ShareMouse(float x, float y, bool left) {
    namespace op = overlayprompt;
    const bool moved = g_shareMx >= 0 && (std::fabs(x - g_shareMx) > 1.5f || std::fabs(y - g_shareMy) > 1.5f);
    const int on = ShareHit(x, y);
    if (moved || g_shareMx < 0) { g_shareMx = x; g_shareMy = y; }
    if (moved) {
        g_shareMouse = true;
        if (on != op::kSelNone) g_shareQ.sel = on;
    }
    int click = op::kSelNone;
    if (left && !g_shareLeft) g_shareDownOn = on;
    if (!left && g_shareLeft) {
        if (on == g_shareDownOn) click = on;
        g_shareDownOn = op::kSelNone;
    }
    g_shareLeft = left;
    return click;
}
int SharePollMouse() {
    const HWND win = GetForegroundWindow();
    DWORD pid = 0;
    POINT p{};
    RECT rc{};
    if (!g_shareW || !win || !GetWindowThreadProcessId(win, &pid) || pid != GetCurrentProcessId() || !GetCursorPos(&p) ||
        !ScreenToClient(win, &p) || !GetClientRect(win, &rc) || rc.right <= 0 || rc.bottom <= 0) {
        g_shareLeft = false;
        g_shareDownOn = overlayprompt::kSelNone;
        return overlayprompt::kSelNone;
    }
    return ShareMouse((float)p.x * (float)g_shareW / (float)rc.right, (float)p.y * (float)g_shareH / (float)rc.bottom,
                      (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0);
}
int (*g_sharePoll)() = &SharePollMouse;  // the offline tests put their own here

// after: the first popup was closed in this tick. true = the question is up, or will be in a moment: nothing else opens now.
bool ShareTick(ULONGLONG t, bool after, bool& closed) {
    namespace op = overlayprompt;
    closed = false;
    if (g_shareQ.phase == op::Phase::Done || !reports::Ready()) return false;
    if (g_shareQ.phase == op::Phase::Showing && !g_promptOn) {  // the overlay stalled, as below
        g_shareQ.phase = op::Phase::Pending;
        g_shareQ.safeSince = 0;
    }
    const op::Phase before = g_shareQ.phase;
    const op::Inputs in = PromptInputs(t);
    const bool up = before == op::Phase::Showing;
    if (!up && !g_shareQ.safeSince && (op::ShareMayOpen(in) || !g_shareQ.looked) && !g_shareQ.noted) {
        g_shareQ.looked = true;
        if (reports::ShareAsked()) {
            g_shareQ.phase = op::Phase::Done;
            return false;
        }
    }
    const op::Press p = up ? PromptPress() : op::Press{};
    if (p.Any()) g_shareMouse = false;
    const op::ShareAnswer a = op::StepShare(g_shareQ, in, after, p, up ? g_sharePoll() : op::kSelNone, t);
    if (a == op::ShareAnswer::Link) {
        MLOG("share question: opens the public list of reports");
        reports::OpenReports();
        return true;
    }
    if (g_shareQ.phase == op::Phase::Showing) {
        if (up) return true;
        if (!g_shareQ.noted && !reports::AskShare()) {  // Mod Forge was first, or it could not be kept that we asked
            g_shareQ.phase = op::Phase::Done;
            return false;
        }
        g_shareQ.noted = true;
        g_shareMx = g_shareMy = -1;
        g_shareMouse = false;
        g_shareLeft = false;
        g_shareDownOn = op::kSelNone;
        g_shareW = g_shareH = 0;
        MLOG("share question: shown%s", after ? ", after the shortcuts popup" : "");
        InterlockedExchange(&g_promptPressed, 0);
        InterlockedExchange(&g_promptOn, 1);
        return true;
    }
    if (up) {
        MLOG("share question: %s", a == op::ShareAnswer::Yes ? "yes" : a == op::ShareAnswer::No ? "no" : "hidden without an answer, nothing is sent");
        PromptRelease(a != op::ShareAnswer::None);
        if (a != op::ShareAnswer::None) reports::SetShareData(a == op::ShareAnswer::Yes);
        closed = a != op::ShareAnswer::None;
        return false;
    }
    return g_shareQ.safeSince != 0;  // about to open
}

// The last popup (how to report). after: the first one was closed in this tick, so it follows at once.
void ReportTipTick(ULONGLONG t, bool after) {
    namespace op = overlayprompt;
    if (g_cfg.tipShown) g_tip.phase = op::Phase::Done;
    if (g_tip.phase == op::Phase::Done) {
        PromptRelease();
        return;
    }
    const op::Inputs in = PromptInputs(t);
    const op::Press p = PromptPress();
    if (g_tip.phase == op::Phase::Showing && !g_promptOn) {  // the overlay stalled, as below
        g_tip.phase = op::Phase::Pending;
        g_tip.safeSince = 0;
    }
    const op::Phase before = g_tip.phase;
    const bool closed = op::StepTip(g_tip, in, (in.titleScreen || (in.timeStopped && (after || before == op::Phase::Showing || !g_tip.titleSeen))) && ReportTipReady(), after, p, t);
    if (g_tip.phase == op::Phase::Showing) {
        if (before == op::Phase::Showing) return;
        MLOG("report tip: shown (%s%s)", op::CtxName(g_tip.ctx), after ? ", after the shortcuts popup" : "");
        InterlockedExchange(&g_promptPressed, 0);
        InterlockedExchange(&g_promptOn, 1);
        return;
    }
    if (before == op::Phase::Showing) {
        MLOG("report tip: %s", closed ? "closed" : "hidden, comes back at the next safe moment");
        PromptRelease(closed);
    }
    if (!closed) return;
    g_cfg.tipShown = 1;
    PromptSave(-1);
}

void AfterPrompt(ULONGLONG t, bool after) {
    bool closed = false;
    if (!ShareTick(t, after, closed)) ReportTipTick(t, after || closed);
}

void PromptTick(ULONGLONG t) {
    if (g_op.phase == overlayprompt::Phase::Done) {
        AfterPrompt(t, false);
        return;
    }
    namespace op = overlayprompt;
    op::Inputs in;
    in.shown = g_cfg.promptShown != 0;
    if (!in.shown) {
        in = PromptInputs(t);
        if (!g_opArmedLogged) {
            g_opArmedLogged = true;
            MLOG("overlay prompt: armed (OverlayPromptShown 0, PauseHint %d) - shows at the title screen, else at the first pause",
                 in.pauseHint);
        }
    }
    const op::Press p = PromptPress();
    if (g_op.phase == op::Phase::Showing && !g_promptOn) {  // v2.0.16 review: ForceCloseIfDead dropped it (overlay stalled)
        g_op.phase = op::Phase::Pending;                       // -> not up; asks again at the next safe moment
        g_op.safeSince = 0;
        MLOG("overlay prompt: input released while the overlay stalled - asks again at the next safe moment");
    }
    const op::Phase before = g_op.phase;
    const op::Answer a = op::Step(g_op, in, p, t);
    if (g_op.phase == op::Phase::Showing) {
        if (before != op::Phase::Showing) {
            MLOG("overlay prompt: shown (%s, PauseHint %d, showing #%d; player %d, mode stack %s top %p state %u, loading %d)",
                 op::CtxName(g_op.ctx), in.pauseHint, g_op.shows, g_opPlayer, g_opSample.readable ? "up" : "not readable",
                 (void*)g_opSample.top, g_opSample.state, in.loading ? 1 : 0);
            InterlockedExchange(&g_promptPressed, 0);
            InterlockedExchange(&g_promptOn, 1);
        }
        return;
    }
    if (g_op.phase == op::Phase::Pending && t - g_opWaitLogAt >= 10000 && g_opWaitLogs < 60) {  // why it waits, every 10 s
        g_opWaitLogAt = t;
        ++g_opWaitLogs;
        char why[200];
        op::WaitReason(in, why, sizeof why);
        MLOG("overlay prompt: waiting - %s [player %d, mode stack %s queue %s, loading %d, menu signal %d, control-off %d, time stop %d]%s",
             why, g_opPlayer, g_opSample.readable ? "up" : "not readable", g_opSample.queueEmpty ? "empty" : "busy", in.loading ? 1 : 0,
             g_menuShown ? 1 : 0, g_ctlOff ? 1 : 0, g_stopPaused ? 1 : 0, g_opWaitLogs == 60 ? " (no further waiting lines)" : "");
    }
    if (before == op::Phase::Showing && a == op::Answer::None && g_op.phase == op::Phase::Pending)
        MLOG("overlay prompt: hidden without an answer (%s) - asks again at the next safe moment",
             in.busy ? "mod menu / cover" : in.loading ? "loading" : "the game left the title / unpaused");
    PromptRelease(a != op::Answer::None);  // latch only the answering press (v2.0.16 review)
    if (a == op::Answer::Keep) {
        if (g_cfg.pauseHint <= 0) g_cfg.pauseHint = std::clamp(g_cfg.pauseHintOn, 1, 2);  // Keep = show them (it was off)
        MLOG("overlay prompt: Keep - the top-right reminder stays (PauseHint %d)", g_cfg.pauseHint);
        PromptSave(g_cfg.pauseHint);  // also saves a migrated PauseHint (v2.0.16: the ini may still say 0)
    } else if (a == op::Answer::Hide) {
        if (g_cfg.pauseHint > 0) g_cfg.pauseHintOn = g_cfg.pauseHint;
        g_cfg.pauseHint = 0;  // = the menu row's OFF
        MLOG("overlay prompt: Hide - PauseHint 0 (menu row 'Mod menu reminder (top-right)' OFF)");
        PromptSave(0);
    }
    if (a != op::Answer::None) AfterPrompt(t, true);
}

// the toggle's name for notes / the popup: "F11 or View+Down", "F11", "View+Down" (empty = no toggle)
void OverlayToggleName(char* out, size_t n) {
    if (g_cfg.ovVk && g_cfg.ovPad) snprintf(out, n, "%s or %s", g_cfg.ovKeyName, overlayprompt::kPadChord);
    else if (g_cfg.ovVk) snprintf(out, n, "%s", g_cfg.ovKeyName);
    else if (g_cfg.ovPad) snprintf(out, n, "%s", overlayprompt::kPadChord);
    else if (n) out[0] = 0;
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
    const LONG src = InterlockedExchange(&g_ovKeySrc, 0);
    MLOG("overlay %s %s: top-right reminder %s (PauseHint %d)", src == 2 ? "pad chord" : "key", src == 2 ? overlayprompt::kPadChord : g_cfg.ovKeyName,
         g_cfg.pauseHint ? "shown" : "hidden", g_cfg.pauseHint);
    if (!g_open) {
        char nm[48];
        OverlayToggleName(nm, sizeof nm);
        snprintf(g_coverNotice, sizeof g_coverNotice, g_cfg.pauseHint ? "Shortcuts shown (%s hides them)" : "Shortcuts hidden (%s shows them)", nm);
        g_coverNoticeUntil = t + 2500; g_coverNoticeColor = 0;
    }
    PromptSave(g_cfg.pauseHint);  // the player found the switch: the first-launch popup is not needed any more
}

// The popup's two shortcut lines, built from the configured keys ([Menu] Key, KeyTripleTap, HoldButton / PadGesture, OverlayKey,
// OverlayPad), both devices always listed (the font is ASCII: " | " separates them). A side with nothing bound is left out;
// a line with nothing bound at all is empty.
//   "Open the mod menu: F10 or Esc x3 (keyboard) | Start x3 (controller)"
//   "Show/hide this note: F11 (keyboard) | hold View + D-pad Down (controller)"
void PromptShortcutLines(char* menuLine, size_t mn, char* noteLine, size_t nn) {
    std::string kb, pad;
    if (g_cfg.vk) kb = g_cfg.keyName;
    if (g_cfg.escDik) kb += kb.empty() ? "Esc x3" : " or Esc x3";
    if (g_cfg.holdMask && g_cfg.holdName[0]) {
        char b[96];
        if (g_cfg.gesture == 1) snprintf(b, sizeof b, "%s x3", g_cfg.holdName);
        else if (g_cfg.holdMs > 0) snprintf(b, sizeof b, "hold %s %gs", g_cfg.holdName, g_cfg.holdMs / 1000.0);
        else snprintf(b, sizeof b, "%s", g_cfg.holdName);
        pad = b;
    }
    auto join = [](const char* head, const std::string& k, const std::string& p, char* out, size_t n) {
        if (k.empty() && p.empty()) { if (n) out[0] = 0; return; }
        std::string s = head;
        if (!k.empty()) s += k + " (keyboard)";
        if (!k.empty() && !p.empty()) s += " | ";
        if (!p.empty()) s += p + " (controller)";
        snprintf(out, n, "%s", s.c_str());
    };
    join("Open the mod menu: ", kb, pad, menuLine, mn);
    join("Show/hide this note: ", g_cfg.ovVk ? std::string(g_cfg.ovKeyName) : std::string(),
         g_cfg.ovPad ? std::string("hold View + D-pad Down") : std::string(), noteLine, nn);
}

// The popup: centred panel (question, Keep / Hide, the overlay key, where the setting lives, button prompts) and a pulsing amber
// outline + arrow on the top-right reminder (DrawCornerNote ran just before and left its rectangle in g_corner*).
void DrawOverlayPrompt(unsigned W, unsigned H, ULONGLONG t) {
    namespace ms = menu_style;
    namespace op = overlayprompt;
    // both shortcuts, keyboard AND controller, whatever device is in use (from the configured keys)
    char menuLine[160] = "", noteLine[160] = "";
    PromptShortcutLines(menuLine, sizeof menuLine, noteLine, sizeof noteLine);
    const char* lines[] = {op::kLine1, op::kLine2, menuLine, noteLine, op::kWhere};
    size_t cols = 0;
    for (const char* l : lines) cols = std::max(cols, strlen(l));
    cols += 4;
    float sc = AutoScale(H);
    sc = std::max(0.5f, std::min(sc, (float)W * 0.92f / ((float)cols * osd::kGlyphW)));
    const float cw = osd::kGlyphW * sc, lineH = (osd::kGlyphH + 4.f) * sc, pad = 2.f * cw;
    const float w = std::floor((float)cols * cw), btnH = lineH + 6.f * sc;
    const float h = std::floor(pad + lineH * 2.f + lineH * 0.6f + btnH + lineH * 0.6f + (menuLine[0] ? lineH : 0.f) + (noteLine[0] ? lineH : 0.f) + lineH * 1.4f + lineH * 1.6f + pad * 0.5f);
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
    if (menuLine[0]) { centred(menuLine, y, ms::kTextMuted); y += lineH; }
    if (noteLine[0]) { centred(noteLine, y, ms::kTextMuted); y += lineH; }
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

// The question about data: the same panel, two equal buttons and the link; nothing is chosen until the player chooses.
float DrawShareQuestion(unsigned W, unsigned H) {
    namespace ms = menu_style;
    namespace op = overlayprompt;
    const std::string tab = ReportTabLabel();
    const std::string off = "Any time: " + (tab.empty() ? std::string("Share data in the mod menu") : tab + " > Share data here") + ", or Tools in Mod Forge.";
    size_t cols = strlen(op::kShareWhy);
    for (const auto& l : op::kShareLines) cols = std::max(cols, strlen(l.text) + 8);
    cols = std::max(cols, off.size() + 8) + 5;
    constexpr int kHeads = 4;  // When, What, Removed, Public: each starts a paragraph
    float sc = AutoScale(H);
    const float rowsH = 1.f + 0.45f + 1.f + (float)std::size(op::kShareLines) + kHeads * 0.45f + 1.9f + 0.45f + 1.f + 0.45f + 1.3f + 0.6f + 1.f + 1.6f;
    sc = std::max(0.5f, std::min({sc, (float)W * 0.94f / ((float)cols * osd::kGlyphW), (float)H * 0.94f / (rowsH * (osd::kGlyphH + 4.f))}));
    const float cw = osd::kGlyphW * sc, lineH = (osd::kGlyphH + 4.f) * sc;
    const float w = std::floor((float)cols * cw), h = std::floor(rowsH * lineH);
    const float x0 = std::floor(((float)W - w) * 0.5f), y0 = std::floor(((float)H - h) * 0.5f);
    const float headX = std::floor(x0 + 2.5f * cw), textX = std::floor(headX + 8.f * cw), line = std::max(1.f, std::floor(sc * 0.75f));
    g_shareW = W;
    g_shareH = H;
    ms::Panel(x0, y0, w, h, sc, ms::kPanelBg, 1.0f);
    osd::DrawRect(x0 + 2.f * cw, y0 + std::floor(sc), w - 4.f * cw, std::max(1.f, std::floor(sc)), ms::kAccent);
    auto centred = [&](const char* s, float y, uint32_t c) { osd::DrawText(std::floor(x0 + (w - (float)strlen(s) * cw) * 0.5f), y, s, c, sc); };
    auto button = [&](int id, float x, float y, float bw, const char* text, uint32_t color) {
        const float bh = std::floor(lineH * 1.3f), r = std::fmax(3.f, std::floor(3.f * sc));
        const bool sel = g_shareQ.sel == id;
        g_shareHit[id] = {x, y, bw, bh};
        osd::DrawRoundRect(x, y, bw, bh, r, sel ? ms::kAccent : ms::kChipBg);
        osd::DrawRoundFrame(x, y, bw, bh, r, line, sel ? 0xFFFFFFFFu : ms::kChipBorder);
        osd::DrawText(std::floor(x + (bw - (float)strlen(text) * cw) * 0.5f), std::floor(y + (bh - osd::kGlyphH * sc) * 0.5f), text, sel ? ms::kCapText : color, sc);
    };
    float y = y0 + lineH * 0.8f;
    centred(op::kShareTitle, y, ms::kTitleText);
    y += lineH * 1.45f;
    centred(op::kShareWhy, y, ms::kText);
    y += lineH;
    for (const auto& l : op::kShareLines) {
        if (l.head[0]) {
            y += lineH * 0.45f;
            osd::DrawText(headX, y, l.head, cGold, sc);
        }
        osd::DrawText(textX, y, l.text, ms::kTextMuted, sc);
        y += lineH;
    }
    y += lineH * 0.3f;
    button(op::kSelLink, textX, y, std::floor(((float)strlen(reports::kPublicList) + 4.f) * cw), reports::kPublicList, cGold);
    y += lineH * (1.6f + 0.45f);
    osd::DrawText(headX, y, "Off", cGold, sc);
    osd::DrawText(textX, y, off.c_str(), ms::kTextMuted, sc);
    y += lineH * 1.45f;
    const float bw = std::floor(30.f * cw), gap = std::floor(3.f * cw), bx = std::floor(x0 + (w - 2.f * bw - gap) * 0.5f);
    button(op::kSelYes, bx, y, bw, op::kShareYes, ms::kText);
    button(op::kSelNo, bx + bw + gap, y, bw, op::kShareNo, ms::kText);
    y += lineH * 1.9f;
    const bool keys = InputModality() == MOD_KEY;
    const ms::HintItem items[3] = {{keys ? "Arrows" : "D-pad", "Choose"}, {keys ? "Enter" : "A", "Select"}, {keys ? "Esc" : "B", op::kShareNo}};
    float hw = -std::floor(cw * 2.f + 0.5f);
    for (const auto& it : items) hw += ms::HintW(it.keys, it.label, cw, sc);
    float hx = std::floor(x0 + (w - hw) * 0.5f);
    for (const auto& it : items) hx = ms::Hint(hx, y, it.keys, it.label, cw, lineH, sc, 1.0f);
    if (g_shareMouse) DrawMouseCursor(g_shareMx, g_shareMy, sc, 1.0f);
    return sc;
}

// The report popup: the same panel without the arrow and the outline (it is not about the top-right note), one button.
float DrawReportTip(unsigned W, unsigned H) {
    namespace ms = menu_style;
    namespace op = overlayprompt;
    char menuLine[160] = "", noteLine[160] = "", where[160];
    PromptShortcutLines(menuLine, sizeof menuLine, noteLine, sizeof noteLine);
    const bool share = reports::ShareData();
    snprintf(where, sizeof where, share ? "2. Go to %s > Report." : "2. Go to %s > Report and turn on 'Share data'.", ReportTabLabel().c_str());
    const std::string open = std::string("1. ") + menuLine;
    std::vector<const char*> lines = {op::kTip1, op::kTip2, open.c_str(), where};  // two centred lines, then the steps from the left
    if (!share) { lines.push_back(op::kTipWhy); lines.push_back(op::kTipSent); }
    lines.push_back(op::kTipSend);
    const auto why = [](const char* l) { return l == op::kTipWhy || l == op::kTipSent; };
    size_t cols = 0;
    for (const char* l : lines) cols = std::max(cols, strlen(l) + (why(l) ? 3 : 0));
    cols += 4;
    float sc = AutoScale(H);
    sc = std::max(0.5f, std::min(sc, (float)W * 0.92f / ((float)cols * osd::kGlyphW)));
    const float cw = osd::kGlyphW * sc, lineH = (osd::kGlyphH + 4.f) * sc, pad = 2.f * cw;
    const float w = std::floor((float)cols * cw), btnH = lineH + 6.f * sc, bw = std::floor(10.f * cw);
    const float h = std::floor(pad + lineH * ((float)lines.size() + 0.6f) + lineH * 0.6f + btnH + lineH * 0.6f + lineH + pad);
    const float x0 = std::floor(((float)W - w) * 0.5f), y0 = std::floor(((float)H - h) * 0.5f);
    ms::Panel(x0, y0, w, h, sc, ms::kPanelBg, 1.0f);
    osd::DrawRect(x0 + pad, y0 + std::floor(sc), w - 2.f * pad, std::max(1.f, std::floor(sc)), ms::kAccent);
    float y = y0 + pad;
    for (size_t i = 0; i < lines.size(); ++i) {
        osd::DrawText(std::floor(i < 2 ? x0 + (w - (float)strlen(lines[i]) * cw) * 0.5f : x0 + pad + (why(lines[i]) ? 3.f * cw : 0.f)), y, lines[i], i == 0 ? ms::kTitleText : i == 1 ? cGold : ms::kText, sc);
        y += i == 1 ? lineH * 1.6f : lineH;
    }
    y += lineH * 0.6f;
    const float bx = std::floor(x0 + (w - bw) * 0.5f), r = std::fmax(3.f, std::floor(3.f * sc));
    osd::DrawRoundRect(bx, y, bw, btnH, r, ms::kAccent);
    osd::DrawRoundFrame(bx, y, bw, btnH, r, std::max(1.f, std::floor(sc * 0.75f)), 0xFFFFFFFFu);
    osd::DrawText(std::floor(bx + (bw - (float)strlen(op::kTipOk) * cw) * 0.5f), std::floor(y + (btnH - osd::kGlyphH * sc) * 0.5f), op::kTipOk, ms::kCapText, sc);
    y += btnH + lineH * 0.6f;
    const char* key = InputModality() == MOD_KEY ? "Enter" : "A";
    ms::Hint(std::floor(x0 + (w - ms::HintW(key, "Close", cw, sc) + std::floor(cw * 2.f + 0.5f)) * 0.5f), y, key, "Close", cw, lineH, sc, 1.0f);
    return sc;
}
