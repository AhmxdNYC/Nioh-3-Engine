// ---- v2.0.31 -> v3.0.0 transition modal ("Major Update - Fresh Reinstall Required") --------------------------------------
// Shown automatically once per game launch shortly after rendering starts (never colliding with g_promptOn or the open menu).
// Input: PadFeed / KeyFeed deliver N_* edges into g_v3ModalPressed while g_v3ModalOn is 1, and V3NoticeTick also polls the
// mouse over the two action pills so controller, keyboard, and mouse all work smoothly.
// Links always open via LaunchV3ReleasePage() -> updatecheck::OpenV3ReleasePage() -> shellopen::Open (clean env, no SteamAppId).
bool g_v3ModalDone = false;
ULONGLONG g_v3FirstPresentAt = 0;
ULONGLONG g_v3ShownAt = 0;
int g_v3Sel = 0;  // 0 = Open Download Page, 1 = Dismiss
unsigned g_v3RenderW = 0, g_v3RenderH = 0;
float g_v3BtnX[2] = {}, g_v3BtnY[2] = {}, g_v3BtnW[2] = {}, g_v3BtnH[2] = {};
float g_v3MouseX = -1.f, g_v3MouseY = -1.f;
bool g_v3MouseVisible = false;
bool g_v3MouseDown = false;
int g_v3MouseHover = -1;

constexpr ULONGLONG kV3ShowDelayMs = 3000;
constexpr ULONGLONG kV3InputGuardMs = 350;

void V3NoticeRelease(bool latch = true) {
    if (!InterlockedExchange(&g_v3ModalOn, 0)) return;
    if (latch) {
        for (PadSlot& s : g_pad) s.latch = true;
        InterlockedOr(&g_keyLatch, (LONG)((uint32_t)g_keyHeld & K_NAV));
    }
    InterlockedExchange(&g_v3ModalPressed, 0);
    g_v3MouseHover = -1;
    g_v3MouseVisible = false;
    g_v3MouseDown = false;
}

bool V3NoticeHitButton(float mx, float my, int idx) {
    if (idx < 0 || idx > 1 || g_v3BtnW[idx] <= 0.f || g_v3BtnH[idx] <= 0.f) return false;
    return mx >= g_v3BtnX[idx] && mx < g_v3BtnX[idx] + g_v3BtnW[idx] &&
           my >= g_v3BtnY[idx] && my < g_v3BtnY[idx] + g_v3BtnH[idx];
}

void V3NoticeActivate(int choice) {
    if (choice == 0) {
        MLOG("v3.0.0 notice: Open Download Page selected");
        LaunchV3ReleasePage();
    } else {
        MLOG("v3.0.0 notice: Dismissed");
    }
    g_v3ModalDone = true;
    V3NoticeRelease(true);
}

bool V3NoticeHandleMouse(float mx, float my, bool lClick, bool moved, ULONGLONG t) {
    if (!g_v3ModalOn) return false;
    if (moved) g_v3MouseVisible = true;
    g_v3MouseX = mx;
    g_v3MouseY = my;
    int hov = -1;
    for (int i = 0; i < 2; ++i) {
        if (V3NoticeHitButton(mx, my, i)) { hov = i; break; }
    }
    g_v3MouseHover = hov;
    if (hov >= 0 && moved) g_v3Sel = hov;
    if (lClick && hov >= 0 && t - g_v3ShownAt >= kV3InputGuardMs) {
        g_v3Sel = hov;
        V3NoticeActivate(hov);
        return true;
    }
    return false;
}

void V3NoticePollMouse(ULONGLONG t) {
    if (!g_v3ModalOn || !g_v3RenderW || !g_v3RenderH) return;
    HWND win = GetForegroundWindow();
    DWORD pid = 0;
    if (!win || !GetWindowThreadProcessId(win, &pid) || pid != GetCurrentProcessId()) {
        g_v3MouseDown = false;
        g_v3MouseHover = -1;
        return;
    }
    POINT pt{};
    RECT rc{};
    if (!GetCursorPos(&pt) || !ScreenToClient(win, &pt) || !GetClientRect(win, &rc) || rc.right <= 0 || rc.bottom <= 0) return;
    const float mx = (float)pt.x * (float)g_v3RenderW / (float)rc.right;
    const float my = (float)pt.y * (float)g_v3RenderH / (float)rc.bottom;
    const bool moved = g_v3MouseX >= 0.f && (std::fabs(mx - g_v3MouseX) > 1.5f || std::fabs(my - g_v3MouseY) > 1.5f);
    const bool lDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool lClick = lDown && !g_v3MouseDown;
    g_v3MouseDown = lDown;
    V3NoticeHandleMouse(mx, my, lClick, moved, t);
}

void V3NoticeTick(ULONGLONG t) {
    if (g_v3ModalDone) {
        V3NoticeRelease(false);
        return;
    }
    if (g_disabled) {
        V3NoticeRelease(false);
        return;
    }
    const bool blocked = g_open || g_promptOn || g_rbOn || g_lsOn || g_coverToken.load() || t < g_coverNoticeUntil || g_holdSince;
    if (g_v3ModalOn) {
        if (g_open) {
            g_v3ModalDone = true;
            V3NoticeRelease(false);
            return;
        }
        if (blocked) {
            V3NoticeRelease(false);
            return;
        }
        const uint32_t pr = (uint32_t)InterlockedExchange(&g_v3ModalPressed, 0);
        if (pr) g_v3MouseVisible = false;
        if (pr & (N_LEFT | N_RIGHT | N_UP | N_DOWN)) g_v3Sel = 1 - g_v3Sel;
        if (t - g_v3ShownAt >= kV3InputGuardMs) {
            if (pr & N_OK) {
                V3NoticeActivate(g_v3Sel);
                return;
            }
            if (pr & N_BACK) {
                V3NoticeActivate(1);
                return;
            }
        }
        V3NoticePollMouse(t);
        return;
    }
    if (!g_v3FirstPresentAt) g_v3FirstPresentAt = t;
    if (blocked) return;
    if (t - g_v3FirstPresentAt < kV3ShowDelayMs) return;
    g_v3Sel = 0;
    g_v3ShownAt = t;
    g_v3MouseHover = -1;
    g_v3MouseX = -1.f;
    g_v3MouseY = -1.f;
    g_v3MouseVisible = false;
    g_v3MouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    InterlockedExchange(&g_v3ModalPressed, 0);
    InterlockedExchange(&g_v3ModalOn, 1);
    MLOG("v3.0.0 major update notice shown");
}

float DrawV3Notice(unsigned W, unsigned H, ULONGLONG t) {
    namespace ms = menu_style;
    static const char* const kTitle = "Nioh 3 Engine Fix v3.0.0 - Major Update";
    static const char* const kBadge = "FRESH REINSTALL REQUIRED";
    static const char* const kBody1 = "v3.0.0 is our biggest update yet: brand-new redesigned in-game";
    static const char* const kBody2 = "Mod Menu, new mods, Modpacks & single-mod installs, and major";
    static const char* const kBody3 = "performance & stability upgrades.";
    static const char* const kBody4 = "v3.0.0 is a complete rewrite, so v2.0.x cannot update itself";
    static const char* const kBody5 = "to it. When v3.0.0 is out, download its installer below and";
    static const char* const kBody6 = "run it. It clears out the old version by itself. Your other";
    static const char* const kBody7 = "mods and your saves stay.";
    static const char* const kLink = "github.com/AhmxdNYC/Nioh-3-Engine/releases/latest";
    static const char* const kSite = "Website: nioh3-mod-feedback.vercel.app";
    static const char* const kBtnOpen = "Open Download Page";
    static const char* const kBtnDismiss = "Dismiss";

    const char* const allLines[] = {kTitle, kBadge, kBody1, kBody2, kBody3, kBody4, kBody5, kBody6, kBody7, kLink, kSite};
    size_t cols = 0;
    for (const char* l : allLines) cols = std::max(cols, strlen(l));
    cols += 6;
    float sc = AutoScale(H);
    sc = std::max(0.5f, std::min(sc, (float)W * 0.90f / ((float)cols * osd::kGlyphW)));
    const float cw = osd::kGlyphW * sc;
    const float lineH = (osd::kGlyphH + 4.f) * sc;
    const float pad = 2.5f * cw;
    const float w = std::floor((float)cols * cw);
    const float badgeH = lineH + 2.f * sc;
    const float linkBoxH = lineH * 2.f + 10.f * sc;
    const float btnH = lineH + 8.f * sc;
    const float h = std::floor(
        pad + lineH * 1.15f + badgeH + lineH * 0.7f +
        lineH * 3.f + lineH * 0.55f +
        lineH * 4.f + lineH * 0.7f +
        linkBoxH + lineH * 0.85f +
        btnH + lineH * 0.95f +
        lineH + pad * 0.85f);
    const float x0 = std::floor(((float)W - w) * 0.5f);
    const float y0 = std::floor(((float)H - h) * 0.5f);

    g_v3RenderW = W;
    g_v3RenderH = H;

    // Dimmed full-screen backdrop
    osd::DrawRect(0.f, 0.f, (float)W, (float)H, 0x9E000000u);
    ms::Panel(x0, y0, w, h, sc, ms::kPanelBg, 1.0f);
    // Gold/amber top accent bar
    const float accentH = std::max(2.f, std::floor(2.f * sc));
    osd::DrawRect(x0 + pad, y0 + std::floor(sc), w - 2.f * pad, accentH, ms::kAccent);

    auto centred = [&](const char* s, float y, uint32_t c) {
        osd::DrawText(std::floor(x0 + (w - (float)strlen(s) * cw) * 0.5f), y, s, c, sc);
    };

    float y = y0 + pad;
    centred(kTitle, y, ms::kTitleText);
    y += lineH * 1.15f;

    // Subtitle badge pill
    const float badgeW = std::floor(((float)strlen(kBadge) + 4.f) * cw);
    const float badgeX = std::floor(x0 + (w - badgeW) * 0.5f);
    const float badgeR = std::fmax(3.f, std::floor(3.f * sc));
    osd::DrawRoundRect(badgeX, y, badgeW, badgeH, badgeR, 0xE6101E2Bu);
    osd::DrawRoundFrame(badgeX, y, badgeW, badgeH, badgeR, std::max(1.f, std::floor(sc * 0.75f)), ms::kAccent);
    osd::DrawText(std::floor(badgeX + (badgeW - (float)strlen(kBadge) * cw) * 0.5f),
                  std::floor(y + (badgeH - osd::kGlyphH * sc) * 0.5f), kBadge, cGold, sc);
    y += badgeH + lineH * 0.7f;

    // Body copy
    centred(kBody1, y, ms::kText); y += lineH;
    centred(kBody2, y, ms::kText); y += lineH;
    centred(kBody3, y, ms::kText); y += lineH * 1.55f;

    centred(kBody4, y, ms::kTextMuted); y += lineH;
    centred(kBody5, y, ms::kTextMuted); y += lineH;
    centred(kBody6, y, ms::kTextMuted); y += lineH;
    centred(kBody7, y, ms::kTextMuted); y += lineH * 1.7f;

    // Visible link card
    const float boxX = x0 + pad;
    const float boxW = w - 2.f * pad;
    const float boxR = std::fmax(3.f, std::floor(3.f * sc));
    osd::DrawRoundRect(boxX, y, boxW, linkBoxH, boxR, ms::kChipBg);
    osd::DrawRoundFrame(boxX, y, boxW, linkBoxH, boxR, std::max(1.f, std::floor(sc * 0.75f)), ms::kChipBorder);
    centred(kLink, std::floor(y + 5.f * sc), cGold);
    centred(kSite, std::floor(y + 5.f * sc + lineH), ms::kTextDim);
    y += linkBoxH + lineH * 0.85f;

    // Two interactive pill buttons (Primary: Open Download Page | Secondary: Dismiss)
    const float bw0 = std::floor(((float)strlen(kBtnOpen) + 4.f) * cw);
    const float bw1 = std::floor(((float)strlen(kBtnDismiss) + 6.f) * cw);
    const float gapB = std::floor(3.f * cw);
    const float bx0 = std::floor(x0 + (w - (bw0 + bw1 + gapB)) * 0.5f);
    const float bx1 = bx0 + bw0 + gapB;
    const float btnX[2] = {bx0, bx1};
    const float btnW[2] = {bw0, bw1};
    const char* const btnLab[2] = {kBtnOpen, kBtnDismiss};
    for (int i = 0; i < 2; ++i) {
        g_v3BtnX[i] = btnX[i];
        g_v3BtnY[i] = y;
        g_v3BtnW[i] = btnW[i];
        g_v3BtnH[i] = btnH;
        const bool sel = (g_v3Sel == i) || (g_v3MouseHover == i);
        const float r = std::fmax(3.f, std::floor(3.f * sc));
        osd::DrawRoundRect(btnX[i], y, btnW[i], btnH, r, sel ? ms::kAccent : ms::kChipBg);
        osd::DrawRoundFrame(btnX[i], y, btnW[i], btnH, r, std::max(1.f, std::floor(sc * 0.75f)), sel ? 0xFFFFFFFFu : ms::kChipBorder);
        osd::DrawText(std::floor(btnX[i] + (btnW[i] - (float)strlen(btnLab[i]) * cw) * 0.5f),
                      std::floor(y + (btnH - osd::kGlyphH * sc) * 0.5f), btnLab[i],
                      sel ? ms::kCapText : ms::kText, sc);
    }
    y += btnH + lineH * 0.95f;

    // Button prompts matching active device
    const bool keys = InputModality() == MOD_KEY;
    const ms::HintItem items[3] = {
        {keys ? "Arrows" : "LR", "Choose"},
        {keys ? "Enter / Click" : "A", "Select"},
        {keys ? "Esc" : "B", "Dismiss"}
    };
    float hw = 0.f;
    for (const auto& it : items) hw += ms::HintW(it.keys, it.label, cw, sc);
    hw -= std::floor(cw * 2.f + 0.5f);
    float hx = std::floor(x0 + (w - hw) * 0.5f);
    for (const auto& it : items) hx = ms::Hint(hx, y, it.keys, it.label, cw, lineH, sc, 1.0f);

    if (g_v3MouseVisible && g_v3MouseX >= 0.f && g_v3MouseY >= 0.f) {
        DrawMouseCursor(g_v3MouseX, g_v3MouseY, sc, 1.0f);
    }
    (void)t;
    return sc;
}
