#include "../../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
// ---- drawing --------------------------------------------------------------------------------------------------------------
struct Row {
    char label[128];
    char tech[24];
    char value[48];
    uint32_t lc, vc;
    bool sel, rule;
    int id = -1;
};

// Crisp white pointer with 1 px dark outline so KB/M users always see their cursor even when Nioh 3 hides the hardware cursor.
static void DrawMouseCursor(float x, float y, float sc, float a) {
    if (x < 0.f || y < 0.f) return;
    const float u = std::max(1.f, std::round(sc * 0.75f));
    static const int kW[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 6, 7, 4, 4, 3, 2};
    static const int kX[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 5, 6, 7, 8};
    const uint32_t edge = menu_style::Fade(0xF0080A0Fu, a);
    const uint32_t fill = menu_style::Fade(0xFFFDFDFDu, a);
    for (int i = 0; i < 16; ++i)
        osd::DrawRect(x + (float)kX[i] * u - u, y + (float)i * u - u, (float)(kW[i] + 2) * u, 3.f * u, edge);
    for (int i = 0; i < 16; ++i)
        osd::DrawRect(x + (float)kX[i] * u, y + (float)i * u, (float)kW[i] * u, u, fill);
}

static bool IsFlatStepper(int id) {
    if (id < 0) return false;
    if (id == kR1 || id == kLat || id == kOffX || id == kOffY || id == kScale || id == kWorkerCap ||
        id == kEpPre || IsEp(id) || id == kVrs || id == kRd || id == kPam || id == kPvis || id == kPsize || id == kSharp || id == kHint || id == kPos)
        return true;
    if (id >= kMenuDockRow && id <= kMenuPosYRow) return true;
    if (id >= kCamRowFirst && id < kCamRowFirst + kCamReset) return true;
    if (id == kLockOnCamRow || id == kCamMarginRow || id == kCamYawRow || id == kCamPitchRow) return true;
    if (id >= kLookRowFirst && id < kLookRowFirst + kLookRowN) return true;
    if (id == kTimeOfDayRow || id == kWeatherRow || id == kBossKiDrainRow) return true;
    if (id == kFrameMeterStyleRow || id == kFrameMeterSizeRow || FrameMeterPlaceWhat(id) >= 0) return true;
    if (id >= kVrsRowFirst && id < kVrsRowFirst + vrsmenu::kRowN &&
        id != kVrsRowFirst + vrsmenu::kRowAdvanced && id != kVrsRowFirst + vrsmenu::kRowReset) return true;
    if (id >= kSettingRow && id < kSettingRow + kConfigN) {
        const auto& d = kConfigSettings[id - kSettingRow];
        if (d.kind == setting_ui::Kind::Number) return true;
        return d.kind == setting_ui::Kind::Choice && !(d.choices && !strcmp(d.choices, "0|1"));
    }
    if (id >= kModItemFirst && id < kModItemFirst + kModItemMax) {
        const int r = id - kModItemFirst;
        if (g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size()) {
            const auto& t = modtabs::g_tabs[g_modTab];
            if (t.autoTab || t.chartTab) return modtabs::IsAutoStepper(g_modTab, r);
            if (r < (int)t.m.rows.size()) {
                return t.m.rows[r].type == n3m::kSlider || t.m.rows[r].type == n3m::kList;
            }
        }
    }
    return false;
}

std::string GestureText() {
    std::string s;
    if (g_cfg.vk) s = g_cfg.keyName;
    if (g_cfg.escDik) {
        if (!s.empty()) s += " / ";
        s += "Esc x3";
    }
    if (g_cfg.holdMask) {
        if (!s.empty()) s += " / ";
        char b[96];
        if (g_cfg.gesture == 1) snprintf(b, sizeof(b), "%s x3", g_cfg.holdName);
        else if (g_cfg.holdMs > 0) snprintf(b, sizeof(b), "Hold %s %gs", g_cfg.holdName, g_cfg.holdMs / 1000.0);
        else snprintf(b, sizeof(b), "%s", g_cfg.holdName);
        s += b;
    }
    return s;
}

float AutoScale(unsigned H) {
    if (g_cfg.scale > 0) return g_cfg.scale;
    return std::max(1.0f, std::round((float)H / 540.0f * 2.0f) / 2.0f);  // 800p 1.5, 1080p 2, 1440p 2.5, 4K 4
}

bool g_updateMouseDown = false, g_updateMouseEdge = false;
bool TryUpdateHintClick(bool edge, bool focused, float px, float py, float x, float y, float w, float h) {
    if (!edge || !focused || px < x || py < y || px >= x+w || py >= y+h) return false;
    LaunchUpdatePage();
    return true;
}
// Hit test in render pixels, mapped from the foreground game window's client area.
void PollUpdateHint(unsigned W, unsigned H, float x, float y, float w, float h, bool v3Link = false) {
    HWND window = GetForegroundWindow(); DWORD pid = 0;
    if (!window || !GetWindowThreadProcessId(window, &pid) || pid != GetCurrentProcessId()) return;
    POINT p{}; RECT client{};
    if (!GetCursorPos(&p) || !ScreenToClient(window, &p) || !GetClientRect(window, &client) ||
        client.right <= 0 || client.bottom <= 0) return;
    const float px = p.x * (float)W / client.right;
    const float py = p.y * (float)H / client.bottom;
    if (v3Link) {
        if (g_updateMouseEdge && px >= x && py >= y && px < x + w && py < y + h) LaunchV3ReleasePage();
        return;
    }
    TryUpdateHintClick(g_updateMouseEdge, true, px, py, x, y, w, h);
}
// last corner note drawn (render pixels): the overlay prompt's highlight points at it
float g_cornerX = 0, g_cornerY = 0, g_cornerW = 0, g_cornerH = 0, g_cornerSc = 1;
void DrawOverlayPrompt(unsigned W, unsigned H, ULONGLONG t);  // menu/overlayprompt.h
float DrawV3Notice(unsigned W, unsigned H, ULONGLONG t);      // menu/v3notice.h
// Top-right reminder with a single clickable, controller-friendly menu instruction.
float DrawCornerNote(unsigned W, unsigned H, const char* text, uint32_t color) {
    char update[2048]{};
    bool hasUpdate = updatecheck::CopyNotice(update, sizeof(update));
    bool v3CornerLink = false;
    if (!hasUpdate) {
        snprintf(update, sizeof(update), "v3.0.0 Major Update - Reinstall Required (click)");
        hasUpdate = true;
        v3CornerLink = true;
    } else if (strncmp(update, "Update 3.", 9) == 0) {
        snprintf(update, sizeof(update), "v3.0.0 Major Update - Reinstall Required (click)");
        v3CornerLink = true;
    }
    const size_t chars = hasUpdate ? std::max(strlen(text), strlen(update)) : strlen(text);
    const float normalScale = std::max(1.0f, std::round(AutoScale(H) * 0.75f * 2.0f) / 2.0f);
    const float sc = std::min(normalScale, std::max(0.25f, ((float)W - 2 * osd::kCornerPx) / ((float)chars * osd::kGlyphW + 8.f)));
    const float pad = 4 * sc, lineH = (osd::kGlyphH + 2) * sc, margin = osd::kCornerPx;
    const float w = (float)chars * osd::kGlyphW * sc + 2 * pad, h = (hasUpdate ? 2 : 1) * lineH + 2 * pad - 4 * sc;
    float y = margin;
    const osd::OverlaySettings& o = osd::Overlay();
    if (o.pos == 1 && o.fpsCounter) {
        const float csc = osd::CounterScale(H);
        y += (float)osd::OffsetY() * (float)H / 1080.0f + (osd::kGlyphH + 2) * csc + 8 * csc - 4 * csc + 4 * csc;
    }
    const float x = (float)W - margin - w;
    menu_style::Panel(x, y, w, h, sc, menu_style::kPanelBgSide, 1.0f, false);  // rounded, no gold edge (#38505)
    g_cornerX = x; g_cornerY = y; g_cornerW = w; g_cornerH = h; g_cornerSc = sc;
    osd::DrawText(x + pad, y + pad, text, color, sc);
    if (hasUpdate) {
        osd::DrawText(x + pad, y + pad + lineH, update, cGold, sc);
        if (!g_v3ModalOn && strncmp(update, "Game folder:", 12) != 0 && strncmp(update, "Nioh 3 is", 9) != 0)  // #330: the game-version note is not a link
            PollUpdateHint(W, H, x, y + pad + lineH, w, lineH, v3CornerLink);
    }
    return sc;
}

// bridge 12773 (user #12772, #13257): the Rematch / Practice / Training page is a compact semi-transparent side panel docked right
// (58 columns, was 44; at most ~66% of the screen height), so the boss and the arena stay visible while toggling moves / summoning.
// The worker sends plain text rows; this only re-lays them out for display (no menu logic here): a title bar (page + status), rows
// with a selection bar, values right-aligned in one column (ON / OFF / RPT pills, slider bars for the known timed values, '>' for
// submenus), wrapped notes, then the selected row's explanation, the toast and a button-prompt line. Long pages scroll (scroll bar).
namespace hostui {
struct Item {
    char label[112], value[112], note[224];
    uint32_t c;
    bool sel, sub, adj, section;
    int indent;
    float slider;  // 0..1, < 0 = none
};
void Trim(char* s) {
    size_t n = strlen(s);
    while (n && s[n - 1] == ' ') s[--n] = 0;
    size_t k = 0;
    while (s[k] == ' ') ++k;
    if (k) memmove(s, s + k, n - k + 1);
}
void Squeeze(char* s) {  // runs of spaces -> two spaces (table columns stay apart, no wide gaps)
    char* o = s;
    int run = 0;
    for (const char* p = s; *p; ++p) {
        run = *p == ' ' ? run + 1 : 0;
        if (run <= 2) *o++ = *p;
    }
    *o = 0;
}
bool Cut(char* s, const char* what) {  // removes one occurrence of `what` that ends the text or is followed by a space
    for (char* p = strstr(s, what); p; p = strstr(p + 1, what)) {
        const size_t n = strlen(what);
        if (!p[n] || p[n] == ' ') { memmove(p, p + n, strlen(p + n) + 1); return true; }
    }
    return false;
}
static void ParseSection(const char* text, Item& o) {  // user #13279: section header row (not selectable)
    snprintf(o.label, sizeof o.label, "%s", text + 3);
    const size_t n = strlen(o.label);
    if (n >= 3 && !strcmp(o.label + n - 3, " --")) o.label[n - 3] = 0;
    o.section = true;
}
static void CutHints(char* b, Item& o) {
    // control hints move to the prompt line; they only set flags here
    static const char* const kAdj[] = {"   A / Left fight / Right stand still", "   A / Left CPU / Right Idle", "   A / Left / Right", "   Left / Right", "  Left / Right"};
    static const char* const kSub[] = {"   A / Enter opens", "   A: open"};
    for (const char* h : kAdj) if (Cut(b, h)) { o.adj = true; break; }
    for (const char* h : kSub) if (Cut(b, h)) { o.sub = true; break; }
    Cut(b, "   B / Esc / Backspace");
}
static void ParseTabbed(char* b, char* tab, Item& o) {
    *tab = 0;
    snprintf(o.label, sizeof o.label, "%s", b);
    snprintf(o.value, sizeof o.value, "%s", tab + 1);
    Trim(o.label);
    Trim(o.value);
}
static void ParseMoveSwitch(const char* b, Item& o) {  // move switch rows: "0x1234  ON   label"
    char st[8] = {};
    int i = 6;
    while (b[i] == ' ') ++i;
    int k = 0;
    while (b[i] && b[i] != ' ' && k < 7) st[k++] = b[i++];
    snprintf(o.value, sizeof o.value, "%s", menu_style::PillText(st));
    snprintf(o.label, sizeof o.label, "%s", b + i);
    Trim(o.label);
    snprintf(o.note, sizeof o.note, "%.6s", b);
}
static void ParseLabelValue(const char* b, Item& o) {
    const char* colon = o.sub ? nullptr : strstr(b, ": ");
    const char* gap = strstr(b, "   ");
    if (colon && (!gap || gap > colon) && !memchr(b, '(', (size_t)(colon - b)) && colon - b <= 40 && strncmp(b, "Arena: ", 7)) {
        snprintf(o.label, sizeof o.label, "%.*s", (int)(colon - b), b);
        char rest[112];
        snprintf(rest, sizeof rest, "%s", colon + 1);
        Trim(rest);
        const char* g2 = strstr(rest, "   ");
        snprintf(o.value, sizeof o.value, "%.*s", g2 ? (int)(g2 - rest) : (int)strlen(rest), rest);
        Trim(o.value);
        if (strcmp(menu_style::PillText(o.value), o.value)) { char v[8]; snprintf(v, sizeof v, "%s", menu_style::PillText(o.value)); snprintf(o.value, sizeof o.value, "%s", v); }
        if (g2) { snprintf(o.note, sizeof o.note, "%s", g2); Trim(o.note); }
    } else {
        const char* body = strncmp(b, "Arena: ", 7) ? b : b + 7;
        const char* g = strstr(body, "   ");
        snprintf(o.label, sizeof o.label, "%.*s", g ? (int)(g - body) : (int)strlen(body), body);
        Trim(o.label);
        if (g) {
            snprintf(o.note, sizeof o.note, "%s", g);
            Trim(o.note);
            if (o.note[0] == '-' && o.note[1] == ' ') memmove(o.note, o.note + 2, strlen(o.note + 2) + 1);
        }
    }
}
static void SetSlider(Item& o) {
    // display-only ranges of the worker's timed sliders (rematch.cpp TuneStep / RepGapStep / SumPassiveStep)
    static const struct { const char* label; float lo, hi; } kRange[] = {
        {"Wait before attacking", 0.f, 30.f}, {"Gap between repeats", 0.f, 10.f}, {"Passive time", 0.f, 30.f}, {"Repeat delay", 0.f, 10.f}, {"Finisher kill window", 0.5f, 30.f}, {"HP-0 combo window", 0.2f, 5.f}};
    for (const auto& r : kRange)
        if (!strcmp(o.label, r.label) && o.value[0] >= '0' && o.value[0] <= '9') o.slider = ((float)atof(o.value) - r.lo) / (r.hi - r.lo);
}
void Parse(const char* text, uint32_t color, bool sel, Item& o) {
    memset(&o, 0, sizeof o);
    o.c = color; o.sel = sel; o.slider = -1;
    if (!strncmp(text, "-- ", 3)) {  // user #13279: section header row (not selectable)
        ParseSection(text, o);
        return;
    }
    const char* s = text;
    if (*s == '>' || *s == ' ') ++s;
    if (*s == ' ') ++s;
    int sp = 0;
    while (s[sp] == ' ') ++sp;
    o.indent = sp >= 2;
    char b[112];
    snprintf(b, sizeof b, "%s", s + sp);
    CutHints(b, o);
    // human #44361: "left<TAB>right" = an explicit right column (Boss Rematch move rows: '1 : Anim 1.0s  1Hit3<TAB>Attack  [ON]')
    if (char* tab = strchr(b, '	')) {
        ParseTabbed(b, tab, o);
        return;
    }
    if (b[0] == '0' && b[1] == 'x' && strlen(b) > 8 && b[6] == ' ') {
        ParseMoveSwitch(b, o);
        return;
    }
    ParseLabelValue(b, o);
    Squeeze(o.note);
    SetSlider(o);
}
}  // namespace hostui

// DrawRematchHost pieces (cx-pc2 #161620 split; proof tests/split_proof_drawrematchhost.py)
namespace hostdraw {
namespace ms = menu_style;

// title row "<page> (<version>) - <status>" from row 0 (then first = 1); returns the status colour
uint32_t TitleStatus(char (&title)[112], char (&status)[112], uint32_t& first, int kCols) {
    if (g_rematchView.rowCount && !g_rematchView.rows[0].selected) {
        const char* t = g_rematchView.rows[0].text;
        const char* ver = strstr(t, " (");
        const char* dash = strstr(t, ") - ");
        if (ver && dash && dash > ver) {
            snprintf(title, sizeof title, "%.*s", (int)(ver - t), t);
            snprintf(status, sizeof status, "%s", dash + 4);
        } else snprintf(title, sizeof title, "%s", t);
        first = 1;
    }
    if (strlen(title) > (size_t)kCols) memcpy(title + kCols - 3, "...", 4);
    if (strlen(status) > (size_t)kCols) memcpy(status + kCols - 3, "...", 4);
    uint32_t statusC = cGray;
    if (!strcmp(status, "ready")) statusC = cGreen;
    else if (!strncmp(status, "active:", 7)) statusC = cYellow;
    return statusC;
}

// every row after the title -> parsed items + wrapped display lines (Ln is DrawRematchHost's local line type)
template <class Push, class Wrap, class RightCols, class Ln>
void Rows(Push& push, Wrap& wrap, RightCols& rightCols, Ln* lines, hostui::Item* items, uint32_t first, int& n, int& nItems,
          int& selFirst, int& selLast, bool keyText, const char* toggleKey, int kCols) {
    for (uint32_t i = first; i < g_rematchView.rowCount && nItems < (int)rmb::kMaxRows; ++i) {
        const auto& row = g_rematchView.rows[i];
        hostui::Item& it = items[nItems];
        hostui::Parse(row.text, row.color | 0xFF000000u, row.selected != 0, it);
        if (keyText) {  // after Parse: its own hint cuts ("A: open", "A / Left / Right") still see the pad words
            char kb[sizeof it.note + 32];
            if (ms::KeyText(it.label, kb, sizeof kb, toggleKey)) snprintf(it.label, sizeof it.label, "%s", kb);
            if (ms::KeyText(it.value, kb, sizeof kb, toggleKey)) snprintf(it.value, sizeof it.value, "%s", kb);
            if (ms::KeyText(it.note, kb, sizeof kb, toggleKey)) snprintf(it.note, sizeof it.note, "%s", kb);
        }
        if (strlen(it.value) > (size_t)kCols - 8 && it.slider < 0) {  // a value that long reads better as a wrapped note line
            char nb[224];
            snprintf(nb, sizeof nb, "%s%s%s", it.value, it.note[0] ? "  " : "", it.note);
            memcpy(it.note, nb, sizeof nb);
            it.value[0] = 0;
        }
        if (it.section) {  // a blank gap above every header but the first, then a quiet warm-secondary section header
            if (n > 0 && n < 160) { push("", 0, 0, cDim, nItems); }
            push(it.label, strlen(it.label), 0, ms::kTextMuted, nItems);
            ++nItems;
            continue;
        }
        const int col = it.indent * 2, rc = rightCols(it), full = kCols - col;
        int labelCols = full - (rc ? rc + 2 : 0);
        const bool ownLine = rc && labelCols < 14;  // value too wide next to the label: it gets its own line below
        if (ownLine) labelCols = full;
        const int start = n;
        wrap(it.label[0] ? it.label : " ", col, full, labelCols, it.c, nItems);
        if (ownLine) { push("", 0, col, it.c, nItems); lines[n - 1].right = true; }
        else if (rc && start < n) lines[start].right = true;
        if (it.note[0] && n > start) {
            const Ln& last = lines[n - 1];
            const int used = last.col + (int)strlen(last.t), room = kCols - used - 2 - (last.right ? rc + 2 : 0);
            if ((int)strlen(it.note) <= room) { push(it.note, strlen(it.note), used + 2, cDim, nItems); lines[n - 1].inl = true; }
            else wrap(it.note, col + 2, full - 2, full - 2, cDim, nItems);
        }
        if (it.sel) { selFirst = start; selLast = n - 1; }
        ++nItems;
    }
}

// panel + title band: page name left, worker status right (or below when both do not fit), tab bar, divider
void TitleBar(float x, float y0, float width, float h, float titleH, float tx, float pad, float line, float cw, float scale, float a,
              const char* title, const char* status, uint32_t statusC, bool statusOwnLine, bool tabHints, int kCols) {
    ms::Panel(x, y0, width, h, scale, ms::kPanelBgSide, a);
    // title bar: page name left, worker status right (or below when both do not fit)
    ms::PanelBand(x, y0, width, h, scale, scale, titleH - scale, scale, ms::Fade(ms::kTitleBg, a));
    osd::DrawText(tx, y0 + pad, title, ms::Fade(ms::kTitleText, a), scale);
    if (status[0]) {
        if (statusOwnLine) osd::DrawText(tx, y0 + pad + line, status, ms::Fade(statusC, a), scale);
        else osd::DrawText(x + width - pad - (float)strlen(status) * cw, y0 + pad, status, ms::Fade(statusC, a), scale);
    }
    if (tabHints) {
        const float tabY = y0 + pad + line * (statusOwnLine ? 2.f : 1.f);
        DrawTabBar(tx, tabY, kCols, cw, line, scale, a);
        if (HasSubTabs()) DrawSubTabBar(tx, tabY + line, kCols, cw, line, scale, a);
    }
    ms::Divider(x + scale, y0 + titleH, width - 2.f * scale, scale, a);
}

// an item's value column: slider, state pill, text + pill, plain value (< > when adjustable) or the submenu arrow
void Value(const hostui::Item& it, float rx, float ly, float cw, float line, float scale, float a) {
    const uint32_t vc = it.sel ? cWhite : it.c;
    const float vw = (float)strlen(it.value) * cw;
    if (it.slider >= 0) {
        osd::DrawText(rx - vw, ly, it.value, ms::Fade(vc, a), scale);
        ms::Slider(rx - vw - cw * 11.f, ly, cw * 10.f, line, it.slider, scale, a);
    } else if (it.value[0]) {
        uint32_t bg, fg;
        const float vx = rx - vw - (it.sel && it.adj ? cw * 2.f : cw * 0.5f);
        const char* mark = strrchr(it.value, ' ');  // human #44361: "Attack  [ON]" = text + a trailing state pill
        if (ms::PillColors(it.value, bg, fg)) ms::Pill(vx, ly, it.value, bg, it.c == cDim ? cDim : fg, cw, line, scale, a);
        else if (mark && mark[1] == '[' && ms::PillColors(mark + 1, bg, fg)) {
            const int pre = (int)(mark - it.value);
            char head[112];
            snprintf(head, sizeof head, "%.*s", pre, it.value);
            hostui::Trim(head);
            osd::DrawText(vx, ly, head, ms::Fade(vc, a), scale);
            ms::Pill(vx + (float)(pre + 1) * cw, ly, mark + 1, bg, it.c == cDim ? cDim : fg, cw, line, scale, a);
        } else osd::DrawText(vx, ly, it.value, ms::Fade(it.sel ? cYellow : vc, a), scale);
        if (it.sel && it.adj) {
            osd::DrawText(vx - cw * 1.5f, ly, "<", ms::Fade(ms::kAccent, a), scale);
            osd::DrawText(vx + vw + cw * 0.5f, ly, ">", ms::Fade(ms::kAccent, a), scale);
        }
    } else if (it.sub) osd::DrawText(rx - cw, ly, ">", ms::Fade(it.sel ? ms::kAccent : cDim, a), scale);
}

// the visible window of body lines: select bar, hover tint, hit rect, text, header rule, value column
template <class Ln>
void Body(const Ln* lines, const hostui::Item* items, int nItems, int bodyN, int firstV, int shownV, float bodyTop, float rx, float x, float width,
          float tx, float pad, float line, float cw, float scale, float a) {
    int selIdxOf[rmb::kMaxRows] = {};
    int selCount = 0;
    g_mouseHostCurSelIdx = 0;
    for (int j = 0; j < nItems && j < (int)rmb::kMaxRows; ++j) {
        if (items[j].section) { selIdxOf[j] = -1; continue; }
        selIdxOf[j] = selCount;
        if (items[j].sel) g_mouseHostCurSelIdx = selCount;
        ++selCount;
    }
    for (int i = 0, v = -1; i < bodyN; ++i) {
        const Ln& l = lines[i];
        if (!l.inl) ++v;
        if (v < firstV || v >= firstV + shownV) continue;
        const float ly = bodyTop + line * (float)(v - firstV) + 2.f * scale;
        const hostui::Item& it = items[l.item];
        bool hov = false;
        if (!it.section && !l.inl && l.item >= 0 && l.item < (int)rmb::kMaxRows && selIdxOf[l.item] >= 0) {
            const bool isStep = it.adj || it.slider >= 0;
            const float valW = it.slider >= 0 ? 16.f * cw : std::max(8.f * cw, ((float)strlen(it.value) + 4.f) * cw);
            const float valX = rx - valW;
            const float valMidX = valX + valW * 0.5f;
            hov = AddHit(kHitHostRow, selIdxOf[l.item], x + scale, ly - 2.f * scale, width - 2.f * scale, line, isStep, valX, valMidX, it.sel) && !it.sel;
        }
        if (it.sel && !l.inl) ms::SelectBar(x + scale, ly - 2.f * scale, width - 2.f * scale, line, scale, a);
        else if (hov) osd::DrawRect(x + scale, ly - 2.f * scale, width - 2.f * scale, line, ms::Fade(ms::kHoverBg, a));
        osd::DrawText(tx + (float)l.col * cw, ly, l.t, ms::Fade((it.sel || hov) && l.c != cDim ? cWhite : l.c, a), scale);
        if (it.section && l.t[0]) {  // header: a thin gold rule after the name
            const float hx = tx + (float)strlen(l.t) * cw + cw;
            if (hx < x + width - pad) ms::Divider(hx, ly + line * 0.5f - 2.f * scale, x + width - pad - hx, scale, a);
            continue;
        }
        if (!l.right) continue;
        hostdraw::Value(it, rx, ly, cw, line, scale, a);
    }
}

// the selected row's explanation, then the toast (with a coloured marker)
template <class Ln>
void Tail(const Ln* lines, int bodyN, int n, int toastStart, float y, float x, float width, float tx, float pad, float line, float cw,
          float scale, float a) {
    ms::Divider(x + pad, y, width - 2.f * pad, scale, a);
    y += pad * 0.5f;
    for (int i = bodyN; i < n; ++i, y += line) {
        if (i == toastStart) osd::DrawRect(tx, y, 2.f * scale, line - 2.f * scale, ms::Fade(lines[i].c, a));
        osd::DrawText(tx + (float)lines[i].col * cw, y + 2.f * scale, lines[i].t, ms::Fade(lines[i].c, a), scale);
    }
}

// button prompts in the darker footer band (key caps under the keyboard, pad badges otherwise)
void Hints(float y, float x, float y0, float width, float h, float hintH, float tx, float pad, float line, float cw, float scale, float a,
           bool tabHints) {
    ms::PanelBand(x, y0, width, h, scale, h - hintH, hintH - scale, scale, ms::Fade(ms::kFooterBg, a));
    const float hy = y + std::floor((hintH - scale - ms::BadgeH(scale) - (tabHints ? line : 0.f)) * 0.5f);  // badges centred in the band (#13537)
    if (InputModality() == MOD_KEY) {  // UO #9: keyboard modality, key caps instead of pad badges (same rows)
        ms::HintItem keys[5];
        int k = ms::KeyPrompts(0, nullptr, keys);
        ms::HintRow(tx, hy, x + width - pad, keys, k, cw, line, scale, a);
        if (tabHints) {
            k = ms::KeyPrompts(1, g_cfg.vk ? g_cfg.keyName : nullptr, keys);
            if (k < 5) keys[k++] = {"Q E", "Tabs"};
            if (HasSubTabs() && k < 5) keys[k++] = {"[ ]", "Sub-tab"};
            ms::HintRow(tx, hy + line, x + width - pad, keys, k, cw, line, scale, a);
        }
        return;
    }
    static const ms::HintItem kPad[] = {{"A", "Select"}, {"B", "Back"}, {"Y", "Close"}, {"LR", "Change"}, {"UD", "Move"}};
    ms::HintRow(tx, hy, x + width - pad, kPad, 5, cw, line, scale, a);
    if (tabHints) {  // #44232: second prompt line, LB / RB pack tabs + LT / RT sub-tabs + View first page
        const bool hasSub = HasSubTabs();
        const ms::HintItem kTabs[] = {{"LB RB", "Switch tab"}, {"LT RT", "Sub-tab"}, {ms::PadWord("View", "Create", "Minus"), "First page"}};
        const ms::HintItem kTabsNoSub[] = {{"LB RB", "Switch tab"}, {ms::PadWord("View", "Create", "Minus"), "First page"}};
        ms::HintRow(tx, hy + line, x + width - pad, hasSub ? kTabs : kTabsNoSub, hasSub ? 3 : 2, cw, line, scale, a);
    }
}

// Seamless full-frame placeholder while a hosted tab's worker posts its fresh snapshot (<33ms):
// draws the EXACT same panel frame, title bar, tab bar, divider, and footer so LB/RB tab switches never collapse or flash.
void Waiting(float x, float y0, float width, float h, float line, float pad, float cw, float scale, float a, float tx,
             const char* title, bool tabHints, int kCols, bool showStallNote) {
    const bool subBar = tabHints && HasSubTabs();
    const float tabBarH = tabHints ? line * (subBar ? 2.f : 1.f) : 0.f;
    const float titleH = line + pad * 1.5f + tabBarH;
    const float hintH = line * (tabHints ? 2.f : 1.f) + pad;
    TitleBar(x, y0, width, h, titleH, tx, pad, line, cw, scale, a, title, "", cGray, false, tabHints, kCols);
    if (showStallNote) {
        const float bodyTop = y0 + titleH + pad * 0.5f;
        osd::DrawText(tx, bodyTop + 2.f * scale,
                      InputModality() == MOD_KEY ? "Waiting for the menu worker. Esc: back." : "Waiting for the menu worker. B: back.",
                      ms::Fade(cGray, a), scale);
    }
    Hints(y0 + h - hintH, x, y0, width, h, hintH, tx, pad, line, cw, scale, a, tabHints);
}
}  // namespace hostdraw

// Shared panel frame layout used by BOTH DrawImpl (flat/per-mod pages) and DrawRematchHost (hosted pages).
// Supports live adjustable width (columns / tabs visible), height %, left/center/right docking, and X/Y nudging.
struct PanelLayout {
    int cols;
    float sc, cw, pad, w, h, x0, y0, tx;
};
static PanelLayout ComputePanelLayout(unsigned W, unsigned H) {
    PanelLayout L{};
    L.cols = std::clamp(g_cfg.panelCols, 58, 104);
    L.sc = PanelScale(W, H);
    L.cw = (float)osd::kGlyphW * L.sc;
    L.pad = 8.f * L.sc;
    L.w = std::min((float)W - 24.f, (float)L.cols * L.cw + L.pad * 2.f + L.cw);
    L.h = std::min((float)H - 24.f, ((float)std::clamp(g_cfg.panelHeightPct, 50, 90) / 100.f) * (float)H);
    const float minX = 12.f, maxX = std::max(12.f, (float)W - L.w - 12.f), spanX = maxX - minX;
    const float baseX = g_cfg.panelDock == 1 ? minX : g_cfg.panelDock == 2 ? minX + spanX * 0.5f : maxX;
    L.x0 = std::floor(std::clamp(baseX + spanX * ((float)std::clamp(g_cfg.panelPosX, -100, 100) / 100.f), minX, maxX));
    const float minY = 12.f, maxY = std::max(12.f, (float)H - L.h - 12.f), spanY = maxY - minY;
    L.y0 = std::floor(minY + spanY * ((float)std::clamp(g_cfg.panelPosY, 0, 100) / 100.f));
    L.tx = L.x0 + L.pad + 3.f * L.sc;
    return L;
}

float DrawRematchHost(unsigned W, unsigned H) {
    namespace ms = menu_style;
    const PanelLayout lay = ComputePanelLayout(W, H);
    const int kCols = lay.cols;
    const float scale = lay.sc;
    const float cw = lay.cw, line = (osd::kGlyphH + 4.f) * scale, pad = lay.pad, a = ms::OpenFade(Now());
    const float width = lay.w;
    const float x = lay.x0, y0 = lay.y0, tx = lay.tx;
    const float maxH = lay.h;
    ResetHits();
    g_panelX = x; g_panelY = y0; g_panelW = width; g_panelH = maxH; g_panelRenderW = W; g_panelRenderH = H;
    if (!g_rematchFreshAt || Now() - g_rematchFreshAt >= 1500 || !(g_rematchView.flags & rmb::Open)) {
        const bool tabHints = !g_rematchFromAddon;
        const bool stalled = !g_hostSwitchAt || Now() - g_hostSwitchAt >= 300;
        const char* waitTitle = g_hostTab ? TabName(g_hostTab) : "Mod menu";
        hostdraw::Waiting(x, y0, width, maxH, line, pad, cw, scale, a, tx, waitTitle, tabHints, kCols, stalled);
        if (g_mouseVisible && !rbox::g_on) DrawMouseCursor(g_mouseX, g_mouseY, scale, a);
        return scale;
    }
    // #106005: under the keyboard the add-on's help text (row hints, footer, toast) names keys, not pad buttons
    const bool keyText = InputModality() == MOD_KEY;
    const char* const toggleKey = g_cfg.vk ? g_cfg.keyName : nullptr;
    static char footKey[sizeof(g_rematchView.footer) + 32], toastKey[sizeof(g_rematchView.toast) + 32];
    auto keyed = [&](const char* t, char* buf, size_t bn) -> const char* { return keyText && ms::KeyText(t, buf, bn, toggleKey) ? buf : t; };
    // ---- title row "<page> (<version>) - <status>"
    char title[112] = "Mod menu", status[112] = "";
    uint32_t first = 0;
    uint32_t statusC = hostdraw::TitleStatus(title, status, first, kCols);
    // ---- display lines. right = this line carries the item's value column; inl = note drawn on the previous line (no advance)
    struct Ln { char t[120]; int col; uint32_t c; int item; bool right, inl; };
    static hostui::Item items[rmb::kMaxRows];
    static Ln lines[160];
    int nItems = 0, n = 0, selFirst = -1, selLast = -1;
    auto push = [&](const char* t, size_t len, int col, uint32_t c, int item) {
        if (n >= 160) return;
        Ln& l = lines[n++];
        const int rem = std::max(0, std::min(kCols, (int)sizeof(l.t) - 1) - col);
        snprintf(l.t, sizeof l.t, "%.*s", (int)std::min(len, (size_t)rem), t);
        l.col = col; l.c = c; l.item = item; l.right = l.inl = false;
    };
    // word wrap into lines of `cols` columns at column `col`; the first line may be shorter (`firstCols`)
    auto wrap = [&](const char* t, int col, int cols, int firstCols, uint32_t c, int item) {
        int lim = firstCols;
        do {
            size_t k = std::min(strlen(t), (size_t)std::max(1, lim));
            if (t[k] && k > 1) { size_t s = k; while (s && t[s] != ' ') --s; if (s) k = s; }
            push(t, k, col, c, item);
            t += k;
            while (*t == ' ') ++t;
            lim = cols;
        } while (*t && n < 160);
    };
    auto rightCols = [](const hostui::Item& it) {
        if (it.slider >= 0) return 12 + (int)strlen(it.value);
        if (it.value[0]) return (int)strlen(it.value) + (it.sel && it.adj ? 4 : 1);
        return it.sub ? 2 : 0;
    };
    hostdraw::Rows(push, wrap, rightCols, lines, items, first, n, nItems, selFirst, selLast, keyText, toggleKey, kCols);
    auto visual = [&](int from, int to) { int v = 0; for (int i = from; i < to; ++i) v += !lines[i].inl; return v; };
    const int bodyN = n, bodyV = visual(0, n);
    if (g_rematchView.footer[0]) wrap(keyed(g_rematchView.footer, footKey, sizeof footKey), 0, kCols, kCols, cGray, -1);
    const int toastStart = n;
    if (g_rematchView.toast[0]) wrap(keyed(g_rematchView.toast, toastKey, sizeof toastKey), 1, kCols - 1, kCols - 1, g_rematchView.toastColor | 0xFF000000u, -1);
    const int tailV = n - bodyN;
    const bool statusOwnLine = status[0] && (int)(strlen(title) + strlen(status)) + 3 > kCols;
    const bool tabHints = !g_rematchFromAddon;  // #44232
    const bool subBar = tabHints && HasSubTabs();
    const float tabBarH = tabHints ? line * (subBar ? 2.f : 1.f) : 0.f;  // #44353: pack tab bar (+ sub-tab bar when multi-mod pack)
    const float titleH = line * (statusOwnLine ? 2.f : 1.f) + pad * 1.5f + tabBarH, hintH = line * (tabHints ? 2.f : 1.f) + pad;
    const float tailH = tailV ? line * (float)tailV + pad : 0.f;
    const int room = std::max(4, (int)((maxH - titleH - pad - tailH - hintH) / line));
    // scroll window over the body (visual lines), the selected item kept in view with one line of context
    static int scroll = 0;
    int firstV = 0, shownV = bodyV;
    if (bodyV > room) {
        shownV = room;
        const int s0 = selFirst < 0 ? 0 : visual(0, selFirst), s1 = selLast < 0 ? 0 : visual(0, selLast + 1) - 1;
        if (s0 - 1 < scroll) scroll = std::max(0, s0 - 1);
        if (s1 + 2 > scroll + shownV) scroll = s1 + 2 - shownV;
        scroll = std::clamp(scroll, 0, bodyV - shownV);
        firstV = scroll;
    } else scroll = 0;
    const float bodyH = line * (float)shownV, h = maxH;  // #38102: fixed height, the panel does not resize while navigating
    hostdraw::TitleBar(x, y0, width, h, titleH, tx, pad, line, cw, scale, a, title, status, statusC, statusOwnLine, tabHints, kCols);
    // body
    const float bodyTop = y0 + titleH + pad * 0.5f, rx = x + width - pad - (bodyV > shownV ? cw * 0.5f : 0.f);  // rx: value right edge
    hostdraw::Body(lines, items, nItems, bodyN, firstV, shownV, bodyTop, rx, x, width, tx, pad, line, cw, scale, a);
    if (bodyV > shownV) {  // scroll bar on the right edge of the body
        const float sx = x + width - pad * 0.5f - scale, th = std::max(line, bodyH * (float)shownV / (float)bodyV);
        osd::DrawRect(sx, bodyTop, 2.f * scale, bodyH, ms::Fade(ms::kTrack, a));
        osd::DrawRect(sx, bodyTop + (bodyH - th) * (float)firstV / (float)(bodyV - shownV), 2.f * scale, th, ms::Fade(ms::kAccent, a));
    }
    // explanation of the selected row, then the toast (with a coloured marker)
    float y = bodyTop + bodyH + pad * 0.5f;
    if (tailV) {
        hostdraw::Tail(lines, bodyN, n, toastStart, y, x, width, tx, pad, line, cw, scale, a);
    }
    // button prompts in a darker footer band
    y = y0 + h - hintH;
    hostdraw::Hints(y, x, y0, width, h, hintH, tx, pad, line, cw, scale, a, tabHints);
    if (g_mouseVisible && !rbox::g_on) DrawMouseCursor(g_mouseX, g_mouseY, scale, a);
    return scale;
}

// #8902/#9133 Nioh3EngineFix_LoadScreen: the same 'Loading boss rematch' look for Nioh3Training's own transitions (Return to where I was),
// title + stage text given by the caller. Independent of the Rematch cover state machine (no native request, no input capture).
SRWLOCK g_lsLock=SRWLOCK_INIT;volatile LONG g_lsOn=0;char g_lsTitle[64]="";char g_lsStage[96]="";
// DrawImpl helpers (#161620): the statements are DrawImpl's own, moved verbatim.
static float DrawLsCover(unsigned W, unsigned H) {
    char title[64],stage[96];
    AcquireSRWLockShared(&g_lsLock);memcpy(title,g_lsTitle,sizeof title);memcpy(stage,g_lsStage,sizeof stage);ReleaseSRWLockShared(&g_lsLock);
    if(!osd::DrawCoverRect((float)W,(float)H))return 0;
    const float scale=W<960?1.25f:2.0f;
    const float x=(float)W*0.06f,y=(float)H*0.43f;
    const float width=(float)W*0.72f<640.0f?(float)W*0.72f:640.0f;
    osd::DrawText(x,y,title,menu_style::kTitleText,scale);
    const float travel=width*0.78f;
    const float cycle=(float)(Now()%1800)/900.0f;
    const float offset=travel*(cycle<=1.0f?cycle:2.0f-cycle);
    osd::DrawRect(x,y+52.0f,width,6.0f,menu_style::kTrack);
    osd::DrawRect(x+offset,y+52.0f,width*0.22f,6.0f,menu_style::kAccent);
    // #65319: the font shader sizes every stroke with the one scale this function returns. A 1.0 line under a
    // 2.0 title draws the lower half of each glyph outside its quad, so descenders (g, y, p) are cut off.
    if(stage[0])osd::DrawText(x,y+64.0f,stage,cGray,scale);
    return scale;
}

static float DrawBossCover(unsigned W, unsigned H) {
    if(!osd::DrawCoverRect((float)W,(float)H))return 0;
    const float scale=W<960?1.25f:2.0f;
    const float x=(float)W*0.06f,y=(float)H*0.43f;
    const float width=(float)W*0.72f<640.0f?(float)W*0.72f:640.0f;
    osd::DrawText(x,y,"Loading boss match",menu_style::kTitleText,scale);  // user #13293: Rematch -> Boss Matches
    // Indeterminate activity, never a fabricated asset/time percentage.
    // Stage labels derive only from the coherent provider phase.
    const float travel=width*0.78f;
    const float cycle=(float)(Now()%1800)/900.0f;
    const float offset=travel*(cycle<=1.0f?cycle:2.0f-cycle);
    osd::DrawRect(x,y+52.0f,width,6.0f,menu_style::kTrack);
    osd::DrawRect(x+offset,y+52.0f,width*0.22f,6.0f,menu_style::kAccent);
    const char* stage=g_rematchView.coverPhase==1?"Preparing...":
        (g_rematchView.coverPhase==2?"Starting boss match...":"Entering boss arena...");
    osd::DrawText(x,y+64.0f,stage,cGray,scale);  // #65319: same scale as the title, or descenders are clipped
    osd::DrawText(x,(float)H-50.0f,"B / Escape: show game",cGray,1.0f);
    g_coverDrawnToken=g_coverToken.load();return scale;
}

// PutNavRows helpers (split #162031)
template <class P>
static __forceinline void PutHostedRow(P& put, Row (&body)[128], int& nb, const int id) {
    char lab[64];
    snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", TabName(id));
    put(body, nb, 128, lab, "", "A: open", cWhite, cCyan, id == g_sel, false);
}
template <class P>
static __forceinline void PutPatchReleaseRow(P& put, Row (&body)[128], int& nb, const int id) {
    const patchnotes::Release& rel = patchnotes::kReleases[id - kPatchRelFirst];
    char lab[64], val[48];
    snprintf(lab, sizeof lab, "%s%s  %s", id == g_sel ? "> " : "  ", rel.tag, rel.date);
    patchnotes::RowValue(rel, g_patchOwn, val, sizeof val);
    const bool mine = patchnotes::OwnCount(rel, g_patchOwn) > 0;
    put(body, nb, 128, lab, "", val, id == g_sel ? cWhite : cGray, mine ? cGold : rel.nReports ? cGreen : cDim, id == g_sel, false);
}
template <class P>
static __forceinline void PutPatchLineRow(P& put, Row (&body)[128], int& nb, const int id) {
    static std::vector<patchnotes::Line> lines;
    if (id == kPatchLineFirst) lines = PatchLines();  // rows come in order: one build per drawn page
    const size_t k = (size_t)(id - kPatchLineFirst);
    const patchnotes::Line ln = k < lines.size() ? lines[k] : patchnotes::Line{"", 1, false};
    char lab[128];
    snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", ln.text.c_str());
    const uint32_t c = ln.kind == 2 ? (ln.own ? cGold : cGreen) : ln.kind == 3 ? (ln.own ? cYellow : cCyan) : ln.kind == 0 ? cCyan : cWhite;
    put(body, nb, 128, lab, "", "", c, cWhite, id == g_sel, false);
}
template <class P>
static bool PutNavRows(P& put, Row (&body)[128], int& nb, int& selRow, const int id) {
    if (id == kResetPageRow) {
        if (id == g_sel) selRow = nb;
        put(body, nb, 128, id == g_sel ? "> Reset to defaults" : "  Reset to defaults", "", "A: reset page", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (IsHostedRow(id)) {
        if (id == g_sel) selRow = nb;
        PutHostedRow(put, body, nb, id);
        return true;
    }
    if(id>=kSaveNamedFirst&&id<kSaveNamedFirst+savefiles::kMaxSlots){
        if(id==g_sel)selRow=nb;
        char text[96];snprintf(text,sizeof text,"%s%s%s",id==g_sel?"> ":"  ",savefiles::IsActive(id-kSaveNamedFirst)?"[x] ":"[ ] ",savefiles::SlotName(id-kSaveNamedFirst));
        put(body,nb,128,text,savefiles::IsActive(id-kSaveNamedFirst)?"in use":"","A: switch to this save",cWhite,cCyan,id==g_sel,false);return true;
    }
    if(id>=kSaveFilesRow&&id<=kSaveOpenRow){
        if(id==g_sel)selRow=nb;
        const char* label=id==kSaveFilesRow?"Save files":id==kSaveSlotRow?"Copy slot":id==kSaveBackupRow?"Back up current save":id==kSaveCancelRow?"Cancel queued save":id==kSaveRefreshRow?"Refresh saved slots":id==kSaveLiveRow?"Import now, refresh title":id==kSaveOpenRow?"Open saves folder":"Switch after Quit";
        char text[96],value[32]{};snprintf(text,sizeof text,"%s%s",id==g_sel?"> ":"  ",label);

        put(body,nb,128,text,value,"A: select",cWhite,cCyan,id==g_sel,false);return true;
    }
    if (id == kModsTabRow) {
        if (id == g_sel) selRow = nb;
        char lab[64], note[32];
        const int subN = modtabs::TabCount();
        if (subN > 0) snprintf(note, sizeof note, "A: open (%d)", subN);
        else snprintf(note, sizeof note, "A: open");
        snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", TabName(id));
        put(body, nb, 128, lab, "", note, cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (id >= kModTabFirst && id < kModTabFirst + kModTabMax) {
        const int ti = id - kModTabFirst;
        if (g_pages.page == pModsList && ti == 0)
            put(body, nb, 128, "Mod settings (A: open live)", "", "", cCyan, cWhite, false, false);
        if (id == g_sel) selRow = nb;
        const bool okTi = ti >= 0 && ti < (int)modtabs::g_tabs.size();
        const bool isAuto = okTi && modtabs::g_tabs[ti].autoTab;
        const bool isChart = okTi && modtabs::g_tabs[ti].chartTab;
        char lab[64];
        if (okTi && !modtabs::g_tabs[ti].subTitle.empty() && !modtabs::g_tabs[ti].group.empty())
            snprintf(lab, sizeof lab, "%s%s - %s", id == g_sel ? "> " : "  ", modtabs::g_tabs[ti].group.c_str(), TabName(id));
        else
            snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", TabName(id));
        put(body, nb, 128, lab, isChart ? "(charts)" : isAuto ? "(installed mod)" : "", "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (id >= kModsOnFirst && id < kModsOnFirst + kModsOnMax) {
        const int i = id - kModsOnFirst;
        const char* grp = modtabs::GroupOf(i);
        const char* prevGrp = i > 0 ? modtabs::GroupOf(i - 1) : nullptr;
        if (grp && grp[0] && (!prevGrp || strcmp(grp, prevGrp) != 0)) {
            char hdr[80];
            snprintf(hdr, sizeof hdr, "%s  (next launch)", grp);
            put(body, nb, 128, hdr, "", "", cCyan, cWhite, false, false);
        }
        if (id == g_sel) selRow = nb;
        const bool on = i < (int)modtabs::g_on.size() ? modtabs::g_on[i] != 0 : true;
        const bool notLoaded = MeterModsRow(i) && !MeterLoaded(i);  // human 2026-12-19: a meter Mod Forge did not load this session
        char lab[64], val[48];
        snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", modtabs::Disp(i));
        const std::string needOff = on && !notLoaded ? modtabs::NeedOff(i) : std::string();  // report #304 UX
        if (notLoaded) snprintf(val, sizeof val, "%s", on ? "[ON] not loaded" : "not loaded");
        else if (!needOff.empty()) snprintf(val, sizeof val, "[ON] needs %s", needOff.c_str());
        else snprintf(val, sizeof val, "%s", on ? "[ON]" : "[OFF]");
        put(body, nb, 128, lab, i < (int)modtabs::g_vers.size() ? modtabs::g_vers[i].c_str() : "", val,
            id == g_sel ? cWhite : cGray, notLoaded ? cDim : !needOff.empty() ? cGold : on ? cGreen : cDim, id == g_sel, false);
        return true;
    }
    if (id >= kModItemFirst && id < kModItemFirst + kModItemMax) {
        const int r = id - kModItemFirst;
        const bool okTab = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() && r < (int)modtabs::g_tabs[g_modTab].m.rows.size();
        if (okTab && modtabs::IsAutoHeader(g_modTab, r)) {
            put(body, nb, 128, modtabs::g_tabs[g_modTab].m.rows[r].label.c_str(), "", "", cCyan, cWhite, false, false);
            return true;
        }
        // report #304 UX: the mod (or a mod it Requires=) is not running: say so once, and grey every row (no green [ON])
        const std::string& ln = okTab ? modtabs::g_tabs[g_modTab].loadNote : std::string();
        if (r == 0 && !ln.empty()) put(body, nb, 128, ln.c_str(), "", "", cGold, cGold, false, false);
        if (id == g_sel) selRow = nb;
        char lab[64], val[48];
        snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", okTab ? modtabs::g_tabs[g_modTab].m.rows[r].label.c_str() : "?");
        modtabs::ValueText(g_modTab, r, val, sizeof val);
        const uint32_t vc = !ln.empty() ? cDim : !strcmp(val, "[VIEWING]") ? cGold : !strcmp(val, "[ON]") ? cGreen : !strcmp(val, "[OFF]") ? cDim : cCyan;
        put(body, nb, 128, lab, ln.empty() ? "" : "(not loaded)", val, ln.empty() ? cWhite : cDim, vc, id == g_sel, false);
        return true;
    }
    if (id == kMenuLayoutTabRow) {
        if (id == g_sel) selRow = nb;
        put(body, nb, 128, id == g_sel ? "> Mod Menu" : "  Mod Menu", "", "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if ((id >= kTabOrderRowFirst && id < kTabOrderRowFirst + kTabOrderRowMax) || id == kTabOrderResetRow) {
        if (id == kTabOrderRowFirst) put(body, nb, 128, "Top tabs (order & visibility)", "", "", cCyan, cWhite, false, false);
        if (id == g_sel) selRow = nb;
        char lab[80], val[48];
        uint32_t vc = cGray;
        if (id == kTabOrderResetRow) {
            snprintf(lab, sizeof lab, "%sReset tab order", id == g_sel ? "> " : "  ");
            snprintf(val, sizeof val, "A: reset");
            vc = cCyan;
        } else {
            PackTab all[kMaxPacks];
            const int n = BuildAllPackTabs(all, kMaxPacks);
            const int i = id - kTabOrderRowFirst;
            const std::string label = i < n ? all[i].label : std::string("?");
            const bool hidden = taborder::Hidden(g_cfg.tabHidden, label);
            snprintf(lab, sizeof lab, "%s%d. %s", id == g_sel ? "> " : "  ", i + 1, label.c_str());
            snprintf(val, sizeof val, "%s%s%s", i > 0 ? "< " : "  ", taborder::Same(label, taborder::kLocked) ? "always shown" : hidden ? "hidden" : "shown",
                     i + 1 < n ? " >" : "  ");
            vc = hidden ? cDim : cGreen;
        }
        put(body, nb, 128, lab, "", val, id == g_sel ? cWhite : cGray, vc, id == g_sel, false);
        return true;
    }
    if (id >= kMenuDockRow && id <= kMenuResetRow) {
        if (id == kMenuDockRow) put(body, nb, 128, "Layout & Position", "", "", cCyan, cWhite, false, false);
        if (id == g_sel) selRow = nb;
        char val[48] = "";
        const char* lab = "";
        uint32_t vc = cYellow;
        if (id == kMenuDockRow) {
            lab = "Menu side / dock";
            snprintf(val, sizeof val, "< %s >", g_cfg.panelDock == 1 ? "Left" : g_cfg.panelDock == 2 ? "Center" : "Right");
            vc = g_cfg.panelDock == 0 ? cGray : cYellow;
        } else if (id == kMenuWidthRow) {
            lab = "Menu width (tabs shown)";
            const int approxTabs = std::max(5, g_cfg.panelCols / 10);
            snprintf(val, sizeof val, "< %d cols (~%d tabs) >", g_cfg.panelCols, approxTabs);
            vc = g_cfg.panelCols == 84 ? cGray : cYellow;
        } else if (id == kMenuHeightRow) {
            lab = "Menu height";
            snprintf(val, sizeof val, "< %d%% >", g_cfg.panelHeightPct);
            vc = g_cfg.panelHeightPct == 66 ? cGray : cYellow;
        } else if (id == kMenuPosXRow) {
            lab = "Move left / right";
            if (!g_cfg.panelPosX) snprintf(val, sizeof val, "< 0%% (docked) >");
            else snprintf(val, sizeof val, "< %+d%% >", g_cfg.panelPosX);
            vc = g_cfg.panelPosX == 0 ? cGray : cYellow;
        } else if (id == kMenuPosYRow) {
            lab = "Move up / down";
            if (!g_cfg.panelPosY) snprintf(val, sizeof val, "< 0%% (top) >");
            else if (g_cfg.panelPosY == 50) snprintf(val, sizeof val, "< 50%% (center) >");
            else if (g_cfg.panelPosY == 100) snprintf(val, sizeof val, "< 100%% (bottom) >");
            else snprintf(val, sizeof val, "< %d%% >", g_cfg.panelPosY);
            vc = g_cfg.panelPosY == 0 ? cGray : cYellow;
        } else {
            lab = "Reset menu layout";
            snprintf(val, sizeof val, "A: reset");
            vc = cCyan;
        }
        char rowLab[64];
        snprintf(rowLab, sizeof rowLab, "%s%s", id == g_sel ? "> " : "  ", lab);
        put(body, nb, 128, rowLab, "", val, id == g_sel ? cWhite : cGray, vc, id == g_sel, false);
        return true;
    }
    if (id == kReportTabRow) {
        if (id == g_sel) selRow = nb;
        put(body, nb, 128, id == g_sel ? "> Report & Support" : "  Report & Support", "", "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (id == kHotkeysTabRow) {
        if (id == g_sel) selRow = nb;
        if (g_pages.page == pHotkeys)
            put(body, nb, 128, id == g_sel ? "> No active hotkeys found" : "  No active hotkeys found", "", "A: refresh", cGray, cDim, id == g_sel, false);
        else
            put(body, nb, 128, id == g_sel ? "> Active Hotkeys" : "  Active Hotkeys", "", "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (id == kOutfitsTabRow) {
        if (id == g_sel) selRow = nb;
        if (g_pages.page == pOutfits)
            put(body, nb, 128, id == g_sel ? "> No outfits - turn one on in Mod Forge" : "  No outfits - turn one on in Mod Forge", "", "A: refresh", cGray, cDim, id == g_sel, false);
        else
            put(body, nb, 128, id == g_sel ? "> Outfits" : "  Outfits", "", "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (OutfitSection(id) >= 0) {  // Outfits tab: section header / full set / piece / Original rows
        using namespace outfits;
        const bool sel = id == g_sel;
        const char* mark = sel ? "> " : "  ";
        const Saved& sv = g_saved;
        bool anyPiece = false;
        for (const auto& p : sv.piece) anyPiece |= p[0] != 0;
        char lab[128], val[48] = "";
        const char* state = "";
        bool can = true;
        if (id >= kOutfitSecFirst && id < kOutfitSecFirst + kOutfitSecMax) {
            const int sec = id - kOutfitSecFirst;
            int cnt = 0;
            for (int i = 0; i < g_count && i < kOutfitRowMax; ++i) {
                const unsigned m = PieceMask(g_list[i]);
                cnt += sec == kSecSets ? m != 0 : sec == kSecOther ? m == 0 : (int)(m >> (sec - 1) & 1);
            }
            const char* wearing = sec >= 1 && sec <= 5 ? sv.piece[sec - 1] : "";
            const char* wname = wearing;
            for (int i = 0; i < g_count; ++i)
                if (wearing[0] && !strcmp(g_list[i].slug, wearing)) wname = g_list[i].name;
            snprintf(lab, sizeof lab, "%s%s %s (%d)%s%s", mark, g_collapsed[sec] ? "+" : "-", SectionName(sec), cnt, wname[0] ? ": " : "", wname);
            if (sel) selRow = nb;
            put(body, nb, 128, lab, "", g_collapsed[sec] ? "A: open" : "A: fold", sel ? cWhite : cCyan, cDim, sel, false);
            return true;
        }
        if (id == kOutfitOrigRow) {
            snprintf(lab, sizeof lab, "%sOriginal look (every piece)", mark);
            state = !anyPiece && !sv.worn[0] ? "Wearing" : "";
            snprintf(val, sizeof val, "A: wear");
        } else if (id >= kOutfitSlotOrigFirst && id < kOutfitSlotOrigFirst + 5) {
            const int g = id - kOutfitSlotOrigFirst;
            snprintf(lab, sizeof lab, "%sOriginal %s", mark, SectionName(1 + g));
            state = !sv.piece[g][0] && !(sv.worn[0] && !anyPiece) ? "Wearing" : "";
            snprintf(val, sizeof val, "A: wear");
        } else if (id >= kOutfitRowFirst && id < kOutfitRowFirst + kOutfitRowMax) {
            const int i = id - kOutfitRowFirst;
            if (i >= g_count) return true;
            const Outfit& o = g_list[i];
            const unsigned m = PieceMask(o);
            bool all = m != 0;
            for (int g = 0; g < 5; ++g)
                if (m >> g & 1) all &= !strcmp(sv.piece[g], o.slug);
            if (!anyPiece) all = sv.worn[0] && !strcmp(sv.worn, o.slug);  // record from 2.0.11-test8: one outfit, no pieces
            int pieces = 0;
            for (int g = 0; g < 5; ++g) pieces += m >> g & 1;
            snprintf(lab, sizeof lab, "%s%s (%d piece%s)", mark, o.name, pieces, pieces == 1 ? "" : "s");
            state = all ? "Wearing" : "";
            can = o.checked && o.nl > 0;
            snprintf(val, sizeof val, "%s", can ? "A: wear all" : "not available");
        } else {  // a piece (group 0..4) or an Other row (group 5)
            const int rel = id - kOutfitPieceFirst, g = rel / kOutfitRowMax, i = rel % kOutfitRowMax;
            if (i >= g_count) return true;
            const Outfit& o = g_list[i];
            if (g < 5) {
                snprintf(lab, sizeof lab, "%s%s - %s", mark, o.name, SectionName(1 + g));
                state = !strcmp(sv.piece[g], o.slug) || (!anyPiece && !strcmp(sv.worn, o.slug)) ? "Wearing" : "";
                can = PieceWearable(o, g);
            } else {
                snprintf(lab, sizeof lab, "%s%s", mark, o.name);
                can = false;
            }
            snprintf(val, sizeof val, "%s", can ? "A: wear" : "not available");
        }
        if (sel) selRow = nb;
        put(body, nb, 128, lab, state, val, sel ? cWhite : cGray, state[0] ? cGreen : cDim, sel, false);
        return true;
    }
    if (id >= kHotkeyRowFirst && id < kHotkeyRowFirst + kHotkeyRowMax) {
        const int idx = id - kHotkeyRowFirst;
        if (idx >= 0 && idx < hotkeys::Count()) {
            const auto& e = hotkeys::g_entries[idx];
            if (idx == 0 || hotkeys::g_entries[idx - 1].mod != e.mod)
                put(body, nb, 128, e.mod.c_str(), "", "", cCyan, cWhite, false, false);
            if (id == g_sel) selRow = nb;
            char lab[96];
            snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", e.action.c_str());
            put(body, nb, 128, lab, e.conflict ? "(conflict)" : "", e.key.c_str(),
                id == g_sel ? cWhite : cGray, e.conflict ? cOrange : cYellow, id == g_sel, false);
        }
        return true;
    }
    if (id == kPatchNotesRow) {
        if (id == g_sel) selRow = nb;
        put(body, nb, 128, id == g_sel ? "> Patch notes" : "  Patch notes", "", patchnotes::kReleaseN ? patchnotes::kReleases[0].tag : "",
            cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (id >= kPatchRelFirst && id < kPatchRelFirst + patchnotes::kReleaseN) {
        if (id == g_sel) selRow = nb;
        PutPatchReleaseRow(put, body, nb, id);
        return true;
    }
    if (id >= kPatchLineFirst && id < kPatchLineFirst + kPatchLineMax) {
        if (id == g_sel) selRow = nb;
        PutPatchLineRow(put, body, nb, id);
        return true;
    }
    return false;
}

template <class P>
static bool PutAppRows(P& put, Row (&body)[128], int& nb, int& selRow, const int id) {
    if (id == kUpdatePageRow) {
        if (g_pages.page == pReportTab) put(body, nb, 128, "Updates & Maintenance", "", "", cCyan, cWhite, false, false);
        if (id == g_sel) selRow = nb;
        put(body, nb, 128, id == g_sel ? "> Update + Page" : "  Update + Page", "",
            "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (id == kReverseModsRow) {
        if (id == g_sel) selRow = nb;
        const bool off = reversemods::IsOff(g_reverseDir.empty() ? reversemods::GameDir() : g_reverseDir);
        const bool armed = g_reverseConfirmAt && Now() - g_reverseConfirmAt <= 5000;
        put(body, nb, 128, id == g_sel ? "> Reverse Mods" : "  Reverse Mods", off ? "OFF next start" : "",
            armed ? "A again: confirm" : off ? "A: put back" : "A: turn off", cWhite, armed ? cYellow : cCyan, id == g_sel, false);
        return true;
    }
    if (id == kModMenuRow || id == kCloseTopRow || id == kReportRow) {
        if (g_pages.page == pReportTab && id == kReportRow) put(body, nb, 128, "Feedback & Reports", "", "", cCyan, cWhite, false, false);
        if (id == g_sel) selRow = nb;
        const bool mod = id == kModMenuRow;
        const bool rep = id == kReportRow && g_pages.page == pReportTab;
        const char* lab = mod ? (id == g_sel ? "> Mod menu" : "  Mod menu")
            : id == kCloseTopRow ? (id == g_sel ? "> Close menu" : "  Close menu")
            : rep ? (id == g_sel ? "> Report a problem" : "  Report a problem")
            : (id == g_sel ? "> Report" : "  Report");
        put(body, nb, 128, lab, "",
            mod ? "A: top page" : id == kCloseTopRow ? "A: close" : "A: report",
            id == g_sel ? cWhite : cGray, cCyan, id == g_sel, false);
        return true;
    }
    return false;
}

template <class P>
static bool PutPsRows(P& put, Row (&body)[128], int& nb, int& selRow, const int id) {
    if (id >= kPsRowFirst && id < kPsRowFirst + kPsToggleN) {
        if (id == g_sel) selRow = nb;
        const PsToggle& pt = kPsToggles[id - kPsRowFirst];
        const int v = PsGet(pt.what);
        char lab[96], text[32];
        snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", pt.label);
        snprintf(text, sizeof(text), "%s", v < 0 ? "needs Training" : v ? "ON" : "OFF");
        put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, v > 0 ? cGreen : cGray, id == g_sel, false);
        return true;
    }
    if (id == kPsAllRowsRow || id == kPsAllKeysRow) {
        if (id == g_sel) selRow = nb;
        const int st = PsMasterState(id == kPsAllKeysRow);
        char lab[96];
        snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", id == kPsAllKeysRow ? "All key indicators" : "All frame rows");
        put(body, nb, 128, lab, "", st < 0 ? "needs Training" : st == 2 ? "MIXED" : st ? "ON" : "OFF", id == g_sel ? cWhite : cGray,
            st == 1 ? cGreen : st == 2 ? cYellow : cGray, id == g_sel, false);
        return true;
    }
    return false;
}

template <class P>
static bool PutPrefRows(P& put, Row (&body)[128], int& nb, int& selRow, const int id) {
    if (id == kShareDataRow) {
        if (id == g_sel) selRow = nb;
        const bool on = crashupload::ShareData();
        put(body, nb, 128, id == g_sel ? "> Share data" : "  Share data", "", on ? "ON" : "OFF (default)",
            id == g_sel ? cWhite : cGray, on ? cGreen : cGray, id == g_sel, false);
        return true;
    }
    if (id == kPlayerLogRow) {  // human #128100
        if (id == g_sel) selRow = nb;
        const int v = PlayerLogGet();
        put(body, nb, 128, id == g_sel ? "> Player log" : "  Player log", "", v < 0 ? "needs Training" : v == 2 ? "MIXED" : v ? "ON" : "OFF",
            id == g_sel ? cWhite : cGray, v == 1 ? cGreen : v == 2 ? cYellow : cGray, id == g_sel, false);
        return true;
        }
        if (id == kBossKiDrainRow || id == kHoldKiBreakRow) {  // #177741: same Game page as Boss Ki fix and Full 120 fps
            if (id == g_sel) selRow = nb;
            const bool drain = id == kBossKiDrainRow;
            const int v = PsGet(drain ? kBossKiDrainWhat : kHoldKiBreakWhat);
            char text[40];
            if (drain) {
                if (v < 0) snprintf(text, sizeof(text), "needs Training");
                else if (!v) snprintf(text, sizeof(text), "OFF");
                else snprintf(text, sizeof(text), "< %d Ki / s >", v);
            } else snprintf(text, sizeof(text), "%s", v < 0 ? "needs Training" : v ? "ON" : "OFF");
            put(body, nb, 128, drain ? (id == g_sel ? "> Boss Ki drain" : "  Boss Ki drain") : (id == g_sel ? "> Hold Ki break" : "  Hold Ki break"),
                "", text, id == g_sel ? cWhite : cGray, v > 0 ? cGreen : cGray, id == g_sel, false);
            return true;
        }
        if (id == kTimeOfDayRow || id == kWeatherRow) {
        if (id == g_sel) selRow = nb;
        const int value = SkyGet(id == kTimeOfDayRow ? kTimeOfDayWhat : kWeatherWhat);
        char lab[96], text[32];
        snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", id == kTimeOfDayRow ? "Time of day" : "Weather");
        SkyValueText(id, value, text, sizeof(text));
        put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, value > 0 ? cYellow : cGray, id == g_sel, false);
        return true;
    }
        if (id >= kLookRowFirst && id < kLookRowFirst + kLookRowN) {  // #194017
            if (id == g_sel) selRow = nb;
            static const char* const kLookLabels[kLookRowN] = {"Color filter", "Filter saturation", "Filter contrast", "Filter brightness", "Filter warmth", "Sharpening"};
            const colorgrade::Settings& st = LookCached();
            const int k = id - kLookRowFirst, v = LookValue(st, k);
            char lab[96], text[40];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", kLookLabels[k]);
            // regression nit #194439: Off + a nonzero slider runs as Custom, so say Custom
            if (k == kLookFilter) snprintf(text, sizeof(text), "< %s >", colorgrade::kFilterNames[!v && colorgrade::Active(st) ? colorgrade::kCustom : v]);
            else if (!v) snprintf(text, sizeof(text), k == kLookSharp ? "< 0 (off) >" : "< 0 >");
            else if (k == kLookSharp) snprintf(text, sizeof(text), "< %d%% >", v);
            else snprintf(text, sizeof(text), "< %+d >", v);
            put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, v ? cYellow : cGray, id == g_sel, false);
            return true;
        }
    if (id == kVrsPageRow) {
        if (id == g_sel) selRow = nb;
        const bool ok = gpuopt::VrsSupport() >= 0;
        put(body, nb, 128, id == g_sel ? "> Variable rate shading values" : "  Variable rate shading values", "", ok ? "open >" : "not supported",
            id == g_sel ? cWhite : cGray, ok ? cGray : cDim, id == g_sel, false);
        return true;
    }
    return false;
}

template <class P>
static bool PutToggleRows(P& put, Row (&body)[128], int& nb, int& selRow, const int id) {
    if (PutAppRows(put, body, nb, selRow, id)) return true;
    if (PutPsRows(put, body, nb, selRow, id)) return true;
    return PutPrefRows(put, body, nb, selRow, id);
}

template <class P>
static bool PutVrsCamRows(P& put, Row (&body)[128], int& nb, int& selRow, const int id) {
        if (id >= kVrsRowFirst && id < kVrsRowFirst + vrsmenu::kRowN) {
            if (id == g_sel) selRow = nb;
            static const char* const kVrsLabels[vrsmenu::kRowN] = {"VRS strength (Off, 1-6)", "Performance level", "Advanced options", "Shading mode", "Surface layouts", "Coarse rate", "Skip skinned models", "Keep characters sharp", "Glitter guard", "Reset to defaults"};
            const int k = id - kVrsRowFirst;
            char lab[96], text[64];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", kVrsLabels[k]);
            const vrsmenu::Effect fx = vrsmenu::RowEffect(k, g_vrsVals, gpuopt::VrsBootMode(), gpuopt::VrsBootTracking());
            const char* note = fx == vrsmenu::kLive ? "live" : fx == vrsmenu::kNextLaunch ? "next launch" : "Selective only";
            const char* value = k == vrsmenu::kRowStrength ? vrsmenu::StrengthName(vrsmenu::StrengthOf(g_vrsVals), gpuopt::Vrs4x4() != 0) : k == vrsmenu::kRowLevel ? vrsmenu::LevelName(vrsmenu::LevelOf(g_vrsVals)) : k == vrsmenu::kRowAdvanced ? (g_vrsAdvanced ? "Shown" : "Hidden") : k == vrsmenu::kRowMode ? vrsmenu::ModeName(g_vrsVals.mode) : k == vrsmenu::kRowLayouts ? vrsmenu::LayoutsName(g_vrsVals.layouts) :
                k == vrsmenu::kRowRate ? vrsmenu::RateName(g_vrsVals.rate) : k == vrsmenu::kRowSkip ? (g_vrsVals.skip ? "On" : "Off") : k == vrsmenu::kRowWide ? vrsmenu::WideName(g_vrsVals.wide) : g_vrsVals.keep ? "On" : "Off";
            if (k == vrsmenu::kRowReset) snprintf(text, sizeof(text), "A: reset (%s)", note);
        else if (k == vrsmenu::kRowAdvanced) snprintf(text, sizeof(text), "A: %s", value);
        else snprintf(text, sizeof(text), "< %s > %s", value, note);
        put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, fx == vrsmenu::kLive ? cGreen : fx == vrsmenu::kNextLaunch ? cYellow : cDim, id == g_sel, false);
        return true;
    }
    if (id >= kCamRowFirst && id < kCamRowFirst + kCamRowN) {
        CamReadIni();
        if (id == g_sel) selRow = nb;
        static const char* const kCamLabels[kCamRowN] = {"Camera left / right", "Camera down / up", "Distance (closer / farther)", "Lens (narrower / wider)", "Return to default camera"};
        char lab[96], text[40];
        const int k = id - kCamRowFirst;
        snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", kCamLabels[k]);
        if (k != kCamReset && !CamProbeLoaded()) {
            snprintf(text, sizeof(text), "CamKiProbe.asi not loaded");
            put(body, nb, 128, lab, "", text, cDim, cDim, id == g_sel, false);
            return true;
        }
        if (k != kCamReset && CamProbeProtonOff()) {
            snprintf(text, sizeof(text), "starts in the world (Linux)");
            put(body, nb, 128, lab, "", text, cDim, cDim, id == g_sel, false);
            return true;
        }
        bool on = false;
        if (k != kCamReset) {
            const float value = CamValue(k);
            on = k == kCamDistance ? g_camDist > 0.f : k == kCamLens ? g_camFov > 0.f : value != 0.f;
            if (on) snprintf(text, sizeof(text), k == kCamLens ? "< %+.1f >" : "< %+.0f >", value);
            else snprintf(text, sizeof(text), "< 0 (default) >");
        } else { on = CamAny(); snprintf(text, sizeof(text), "%s", on ? "A: reset" : "default"); }
        put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray, on ? cYellow : cGray, id == g_sel, false);
        return true;
    }
    if (id == kLockOnCamRow) {  // #178504
        CamReadIni();
        if (id == g_sel) selRow = nb;
        char text[48];
        if (!CamProbeLoaded()) snprintf(text, sizeof(text), "CamKiProbe.asi not loaded");
        else if (CamProbeProtonOff()) snprintf(text, sizeof(text), "starts in the world (Linux)");
        else snprintf(text, sizeof(text), "< %d%% >", g_lockOn);
        const bool dim = !CamProbeLoaded() || CamProbeProtonOff();
        put(body, nb, 128, id == g_sel ? "> Lock-on camera" : "  Lock-on camera", "", text,
            id == g_sel ? cWhite : dim ? cDim : cGray, dim ? cDim : g_lockOn == 100 ? cGray : cYellow, id == g_sel, false);
        return true;
    }
    if (id == kCamMarginRow) {  // TASK #194554
        CamReadIni();
        if (id == g_sel) selRow = nb;
        char text[48];
        if (!CamProbeLoaded()) snprintf(text, sizeof(text), "CamKiProbe.asi not loaded");
        else if (g_camMargin == kCamMarginDefault) snprintf(text, sizeof(text), "< 15 (default) >");
        else snprintf(text, sizeof(text), "< %.0f >", g_camMargin);
        const bool dim = !CamProbeLoaded();
        put(body, nb, 128, id == g_sel ? "> Camera floor gap" : "  Camera floor gap", "", text, id == g_sel ? cWhite : dim ? cDim : cGray,
            dim ? cDim : g_camMargin == kCamMarginDefault ? cGray : cYellow, id == g_sel, false);
        return true;
    }
    if (id == kCamYawRow || id == kCamPitchRow) {  // #178512
        CamReadIni();
        if (id == g_sel) selRow = nb;
        const float value = id == kCamYawRow ? g_camYaw : g_camPitch;
        char text[48];
        if (!CamProbeLoaded()) snprintf(text, sizeof(text), "CamKiProbe.asi not loaded");
        else if (CamProbeProtonOff()) snprintf(text, sizeof(text), "starts in the world (Linux)");
        else if (value == 0.f) snprintf(text, sizeof(text), "< 0 (default) >");
        else snprintf(text, sizeof(text), "< %+.0f deg >", value);
        const bool dim = !CamProbeLoaded() || CamProbeProtonOff();
        const char* lab = id == kCamYawRow ? "Rotate camera" : "Tilt camera";
        char shown[64];
        snprintf(shown, sizeof(shown), "%s%s", id == g_sel ? "> " : "  ", lab);
        put(body, nb, 128, shown, "", text, id == g_sel ? cWhite : dim ? cDim : cGray,
            dim ? cDim : value == 0.f ? cGray : cYellow, id == g_sel, false);
        return true;
    }
    return false;
}

template <class P>
static bool PutMeterLookRows(P& put, Row (&body)[128], int& nb, int& selRow, const int id) {
    if (id == kFrameMeterSizeRow) {
        if(id==g_sel)selRow=nb;
        const int v=PsGet(kFrameMeterSizeWhat);
        put(body,nb,128,id==g_sel?"> Ring size":"  Ring size","",
            v<0?"needs newer Training":v==0?"< Small >":v==1?"< Medium >":"< Large >",
            id==g_sel?cWhite:cGray,cGray,id==g_sel,false);
        return true;
    }
    if (FrameMeterPlaceWhat(id) >= 0) {
        if (id == g_sel) selRow = nb;
        char fmTxt[32]; FrameMeterPlaceText(id, PsGet(FrameMeterPlaceWhat(id)), fmTxt, sizeof fmTxt);
        const char* lab = id == kFrameMeterScaleRow ? (id == g_sel ? "> Meter size" : "  Meter size") : id == kFrameMeterXRow ? (id == g_sel ? "> Position X" : "  Position X") : (id == g_sel ? "> Position Y" : "  Position Y");
        put(body, nb, 128, lab, "", fmTxt, id == g_sel ? cWhite : cGray, cGray, id == g_sel, false);
        return true;
    }
    if (id == kFrameMeterStyleRow) {
        if (id == g_sel) selRow = nb;
        const int v = PsGet(kFrameMeterStyleWhat);
        put(body, nb, 128, id == g_sel ? "> Frame meter style" : "  Frame meter style", "",
            v < 0 ? "needs newer Training" : v ? "< Ring >" : "< Row >",
            id == g_sel ? cWhite : cGray, cGray, id == g_sel, false);
        return true;
    }
    return false;
}

template <class P>
static bool PutMeterSwitchRows(P& put, Row (&body)[128], int& nb, int& selRow, const int id) {
    if (id == kFrameMeterRow) {
        if (id == g_sel) selRow = nb;
        char text[48];
        const int v = FrameMeterGet();
        if (v < 0) snprintf(text, sizeof(text), "needs Training");
        else snprintf(text, sizeof(text), "%s", v ? "ON" : "OFF");
        put(body, nb, 128, id == g_sel ? "> Frame meter" : "  Frame meter", "", text, id == g_sel ? cWhite : cGray,
            v > 0 ? cGreen : cGray, id == g_sel, false);
        return true;
    }
    if (id == kKiWindowRow) {
        if (id == g_sel) selRow = nb;
        char text[48];
        const int v = KiWindowGet();
        if (v < 0) snprintf(text, sizeof(text), "needs Training");
        else snprintf(text, sizeof(text), "%s", v ? "ON" : "OFF");
        put(body, nb, 128, id == g_sel ? "> Ki window" : "  Ki window", "", text, id == g_sel ? cWhite : cGray,
            v > 0 ? cGreen : cGray, id == g_sel, false);
        return true;
    }
    return false;
}

template <class P>
static bool PutConfigRows(P& put, Row (&body)[128], int& nb, int& selRow, const int id) {
    if (id >= kSettingRow && id < kSettingRow + kConfigN) {
        const int index = id - kSettingRow;
        const auto& d = kConfigSettings[index];
        const auto& v = g_configValues.values[(size_t)index];
        char lab[128], text[128];
        snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", d.label);
        // #13296: value only (ON / OFF pill for switches); how it applies is in the explanation below the list
        // #106442: Auto button style shows what it resolved to, e.g. "Auto (Xbox)", so the player can tell Auto from a pinned Xbox
        char shown[64];
        const bool assetLog = IsAssetLogDef(d);
        if (!strcmp(d.key, "ButtonStyle") && !_stricmp(v.text.c_str(), "Auto"))
            snprintf(shown, sizeof(shown), "Auto (%s)", StyleName(menu_style::g_btnStyle));
        else if (assetLog)  // [Debug] AssetLog 0 / 1 / 2
            snprintf(shown, sizeof(shown), "%s", v.text == "1" ? "Basic" : v.text == "2" ? "Verbose" : v.text == "0" ? "Off" : setting_ui::Shown(d, v.text));
        else snprintf(shown, sizeof(shown), "%.48s", setting_ui::Shown(d, v.text));
        snprintf(text, sizeof(text), "%s%s", shown, d.kind == setting_ui::Kind::Manual ? "  (ini only)"
            : assetLog && g_assetLogRestart && v.changed ? "  (takes effect after restart)"
            : v.changed ? (d.apply == setting_ui::Apply::NextLaunch ? "  * restart to apply" : "  * changed") : "");
        if (id == g_sel) selRow = nb;
        put(body, nb, 128, lab, "", text, id == g_sel ? cWhite : cGray,
            d.kind == setting_ui::Kind::Manual ? cDim : v.changed ? cYellow : cGray, id == g_sel, false);
        return true;
    }
    if (id >= kCount) {
        char lab[128];
        snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", id == kBackRow ? "Back" : PageName(id - kPageRow));
        if (id == g_sel) selRow = nb;
        put(body, nb, 128, lab, "", id == kBackRow ? "B" : "A: open", id == g_sel ? cWhite : cGray, cCyan, id == g_sel, false);
        return true;
    }
    return false;
}

template <class P>
static bool PutMeterSettingRows(P& put, Row (&body)[128], int& nb, int& selRow, const int id) {
    if (PutMeterLookRows(put, body, nb, selRow, id)) return true;
    if (PutMeterSwitchRows(put, body, nb, selRow, id)) return true;
    return PutConfigRows(put, body, nb, selRow, id);
}

static const char* RootGroupHeader(int id) {
    if (id == kModMenuRow || id == kCloseTopRow || id == kReportRow || id == kShareDataRow) return nullptr;
    if (id == kPageRow + pSettings || id == kPageRow + pDisplay) return "Nioh 3 Engine Fix";
    if (id == kPageRow + pCamera) return "QoL & Visuals";
    if (id == kStyleRow) return "HUD & Meters";
    if (id == kRematchRow || id == kPracticeRow || id == kPlayerRow || id == kSoulCoresRow || id == kWeaponsRow || id == kBossRushRow) return "Combat & Gameplay";
    if (id >= kModTabFirst && id < kModTabFirst + kModTabMax) return modtabs::TabGroupName(id - kModTabFirst);
    if (id == kModsTabRow || id == kSaveFilesRow || id == kMenuLayoutTabRow || id == kReportTabRow || id == kHotkeysTabRow || id == kUpdatePageRow ||
        id == kPatchNotesRow || id == kReverseModsRow || id == kClose) return "Tools & Menu";
    return nullptr;
}

template <class P>
static void FillBody(P& put, Row (&body)[128], int& nb, int& selRow) {
    const char* pending = nullptr;
    const char* prevRootGrp = nullptr;
    int pageRows[kMenuRowCap];
    const int pageN = PageRows(pageRows, false);
    for (int oi = 0; oi < pageN; ++oi) {
        const int id = pageRows[oi];
        const int before = nb;
        auto tagId = [&]() {
            if (nb > before) {
                Row& last = body[nb - 1];
                if ((last.label[0] == '>' || last.label[0] == ' ') && last.label[1] == ' ') last.id = id;
            }
        };
        if (!g_cfg.layout && g_pages.page == pRoot) {
            const char* grp = RootGroupHeader(id);
            if (grp && (!prevRootGrp || strcmp(grp, prevRootGrp) != 0)) {
                put(body, nb, 128, grp, "", "", cCyan, cWhite, false, false);
                prevRootGrp = grp;
            }
        }
        if (PutNavRows(put, body, nb, selRow, id)) { tagId(); continue; }
        if (PutToggleRows(put, body, nb, selRow, id)) { tagId(); continue; }
        if (PutVrsCamRows(put, body, nb, selRow, id)) { tagId(); continue; }
        if (PutMeterSettingRows(put, body, nb, selRow, id)) { tagId(); continue; }
        if ((!g_cfg.layout && g_pages.page != pRoot) || g_pages.page == pAll) {
            // Recover the preceding section even when its first row is hidden.
            pending = nullptr;
            for (int p = OrderPos(id); p >= 0; --p)
                if (kOrder[p].section) { pending = kOrder[p].section; break; }
            if (oi && pageRows[oi - 1] < kCount) {
                const char* prev = nullptr;
                for (int p = OrderPos(pageRows[oi - 1]); p >= 0; --p)
                    if (kOrder[p].section) { prev = kOrder[p].section; break; }
                if (prev == pending) pending = nullptr;
            }
        }
        if (pending) {
            put(body, nb, 128, pending, "", "", cCyan, cWhite, false, false);
            pending = nullptr;
        }
        char v[64];
        uint32_t vc;
        Value(id, v, sizeof(v), vc);
        char lab[96];
        const char* plain = kItems[id].plain;
        snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", plain);
        if (id == g_sel) selRow = nb;
        const bool avail = Available(id) || id >= kSave || id == kPerfNote;
        put(body, nb, 128, lab, kItems[id].tech, v, id == g_sel ? cWhite : (avail ? cGray : cDim), vc, id == g_sel, false);
        tagId();
    }
}

static bool ExplainNavRows(char (&what)[320], char (&effect)[320]) {
    if (g_sel == kResetPageRow) {
        snprintf(what, sizeof(what), "Restore this page's editable settings to the values shipped with the mod.");
        snprintf(effect, sizeof(effect), "%s", g_defaultsNote);
    } else if (g_sel == kRematchRow) {
        snprintf(what, sizeof(what), "Boss Matches: replay cleared bosses in their arena or from their shrine. Death and loot rules are shared with Training.");
        snprintf(effect, sizeof(effect), "Arena matches use your death and loot rules. Mission replays keep normal rewards. Solo and cleared-boss checks still apply.");
    } else if (g_sel == kPlayerRow) {
        snprintf(what, sizeof(what), "Player settings: infinite health, player stats, Beyond Infinity timing and controller features.");
        snprintf(effect, sizeof(effect), "Opens independently of Training. Each option states where it applies.");
    } else if (g_sel == kStyleRow) {
        snprintf(what, sizeof(what), "Style Meter: live combat rank (D to SSS), Best scores, size, position, pop-ups, animations, drain and move points.");
        snprintf(effect, sizeof(effect), "Applies live and saves automatically. Dedicated tab for Nioh3StyleMeter.");
    } else if (g_sel == kSoulCoresRow) {
        snprintf(what, sizeof(what), "Soul Cores: transformations ON/OFF, per-core switches, equip core, overlay & look, tuning and crouch cancel trainer.");
        snprintf(effect, sizeof(effect), "Applies live and saves automatically. Dedicated tab for Nioh3SoulCores.");
    } else if (g_sel == kBossRushRow) {
        snprintf(what, sizeof(what), "Boss Rush: fight a run of beaten bosses back to back - Main story, DLC bosses, a short Gauntlet or your own custom run.");
        snprintf(effect, sizeof(effect), "Each boss starts with Boss Matches' Fight now; a kill moves on. Shows k/N, the run timer and each boss's split. Solo only.");
    } else if (g_sel == kWeaponsRow) {
        snprintf(what, sizeof(what), "Extra Weapons: enable a third weapon per style, swap control (cycle or RB+Up) and pick Samurai/Ninja extra weapons.");
        snprintf(effect, sizeof(effect), "Applies live and saves automatically. Dedicated tab for Nioh3ExtraWeapons.");
    } else if (g_sel == kPracticeRow) {
        snprintf(what, sizeof(what), "Training: choose a location, add bosses, and control their moves. Shared player and boss stats also affect spawned Boss Matches.");
        snprintf(effect, sizeof(effect), "Training retries in place when you die. Return to where I was ends the session. Frame meter: Display Overlays. Save manager: Mod menu at title.");
    } else if(g_sel>=kSaveFilesRow&&g_sel<kSaveNamedFirst+savefiles::kMaxSlots){
        snprintf(what,sizeof what,"%s",savefiles::Pending()?"Cancel stops the pending save operation.":!savefiles::Allowed()?"Return to the title screen to manage saves; no game restart needed.":savefiles::Note());
        snprintf(effect,sizeof effect,"%s",g_saveConfirm&&Now()-g_saveConfirmAt<5000?"Press again to confirm. Then close this menu and Quit the game normally.":"Live import refreshes the title now. Switch after Quit waits for normal exit.");
    } else return false;
    return true;
}

static bool ExplainInfoRows(char (&what)[320], char (&effect)[320]) {
    if (g_sel == kMenuLayoutTabRow) {
        snprintf(what, sizeof(what), "Mod Menu: move the menu to the left, center, or right, adjust width (tabs shown), height, text size, and button icons.");
        snprintf(effect, sizeof(effect), "Applies live on every tab (including Boss Matches, Training, and installed mods). Saved when you close the menu.");
    } else if (g_sel == kMenuDockRow) {
        snprintf(what, sizeof(what), "Dock the mod menu to the Right, Left, or Center of the screen. Left/Right or A switches live.");
        snprintf(effect, sizeof(effect), "Applies immediately across all tabs. Resets manual horizontal nudge to 0%%. Saved on close.");
    } else if (g_sel == kMenuWidthRow) {
        snprintf(what, sizeof(what), "Adjust how wide the mod menu is (58 to 104 columns). Wider panels show more tabs at once on the top bar.");
        snprintf(effect, sizeof(effect), "Default 84 cols (~8 tabs). Left/Right resizes live; A resets to 84 cols. Extends inward from the docked edge.");
    } else if (g_sel == kMenuHeightRow) {
        snprintf(what, sizeof(what), "Adjust the height of the mod menu panel as a percentage of screen height (50%% to 90%%).");
        snprintf(effect, sizeof(effect), "Default 66%%. Left/Right resizes live; A resets to 66%%. Saved on close.");
    } else if (g_sel == kMenuPosXRow) {
        snprintf(what, sizeof(what), "Slide the mod menu smoothly left or right anywhere across the screen (-100%% to +100%%).");
        snprintf(effect, sizeof(effect), "Applies live across all tabs. A returns to 0%% (docked edge). Clamped so it never goes off-screen.");
    } else if (g_sel == kMenuPosYRow) {
        snprintf(what, sizeof(what), "Slide the mod menu smoothly up or down from the top (0%%) to center (50%%) or bottom (100%%).");
        snprintf(effect, sizeof(effect), "Applies live across all tabs. A returns to 0%% (top). Saved on close.");
    } else if (g_sel == kMenuResetRow) {
        snprintf(what, sizeof(what), "Restore default mod menu layout: Right dock, 84 cols (~8 tabs), 66%% height, top edge, auto text size.");
        snprintf(effect, sizeof(effect), "Applies immediately. Saved when you close the menu.");
    } else if (g_sel >= kTabOrderRowFirst && g_sel < kTabOrderRowFirst + kTabOrderRowMax) {
        snprintf(what, sizeof(what), "Top tab order: Left / Right moves this tab earlier or later on the top strip. A hides or shows it (Menu always stays, it holds this setting).");
        snprintf(effect, sizeof(effect), "Applies live to the LB / RB strip; hidden tabs are skipped. Saved when you close the menu ([Menu] TabOrder / TabHidden).");
    } else if (g_sel == kTabOrderResetRow) {
        snprintf(what, sizeof(what), "Restore the default top tab order and show every tab again.");
        snprintf(effect, sizeof(effect), "Applies immediately. Saved when you close the menu.");
    } else if (g_sel == kReportTabRow) {
        snprintf(what, sizeof(what), "Report & Support: send a bug report, toggle Share data, check for updates, or temporarily disable mods.");
        snprintf(effect, sizeof(effect), "A / Enter opens this page.");
    } else if (g_sel == kHotkeysTabRow) {
        snprintf(what, sizeof(what), "Active Hotkeys: view every currently enabled hotkey across your active mods and which mod owns it.");
        snprintf(effect, sizeof(effect), "Rebind, resolve conflicts, or disable hotkeys in Nioh 3 Mod Forge -> Keybinds.");
    } else if (g_sel == kOutfitsTabRow) {
        snprintf(what, sizeof(what), "Outfits: wear an outfit mod you turned on in Mod Forge, right now, without equipping its armor. %s",
                 outfits::g_status);
        snprintf(effect, sizeof(effect), "Turn outfits on in Nioh 3 Mod Forge -> Outfits, then A / Enter here to refresh the list.");
    } else if (g_sel == kOutfitOrigRow) {
        snprintf(what, sizeof(what), "Original look: every piece back to your equipped armor (what you had before picking here). %s", outfits::g_status);
        snprintf(effect, sizeof(effect), "Outfits on in Mod Forge replace their armor's look, so that armor still shows its outfit here. "
                 "For the armor's own look, turn the outfit off in Mod Forge.");
    } else if (g_sel >= kOutfitSecFirst && g_sel < kOutfitSecFirst + kOutfitSecMax) {
        const int sec = g_sel - kOutfitSecFirst;
        snprintf(what, sizeof(what), "%s", sec == outfits::kSecSets ? "Full sets: one row per outfit mod. A wears every piece it provides, one piece after the other."
                 : sec == outfits::kSecOther ? "Other: outfits whose pieces Mod Forge did not list (start Mod Forge once to check them)."
                 : "This slot's pieces from every outfit. Pick one per slot to mix outfits; 'Original' puts your own armor back here.");
        snprintf(effect, sizeof(effect), "A / Enter folds or opens this section (Left folds, Right opens). %s", outfits::g_status);
    } else if (g_sel >= kOutfitSlotOrigFirst && g_sel < kOutfitSlotOrigFirst + 5) {
        snprintf(what, sizeof(what), "Original %s: show your equipped armor's %s again; other pieces stay. %s", outfits::SectionName(1 + g_sel - kOutfitSlotOrigFirst),
                 outfits::SectionName(1 + g_sel - kOutfitSlotOrigFirst), outfits::g_status);
        snprintf(effect, sizeof(effect), "Applies once you are in control in the field.");
    } else if (g_sel >= kOutfitPieceFirst && g_sel < kOutfitPieceFirst + kOutfitPieceMax &&
               (g_sel - kOutfitPieceFirst) % kOutfitRowMax < outfits::g_count) {
        const int g = (g_sel - kOutfitPieceFirst) / kOutfitRowMax;
        const auto& o = outfits::g_list[(g_sel - kOutfitPieceFirst) % kOutfitRowMax];
        if (g < 5)
            snprintf(what, sizeof(what), "%s - %s only; your other pieces stay as they are. %s%s%s", o.name, outfits::SectionName(1 + g),
                     o.female && !o.male ? "Made for female characters (others keep their own look). " : "",
                     !o.checked ? "Not checked yet: start Nioh 3 Mod Forge once. " : !outfits::PieceWearable(o, g) ? "Not offered: " : "",
                     o.checked && !outfits::PieceWearable(o, g) ? o.note : "");
        else
            snprintf(what, sizeof(what), "%s: %s", o.name, !o.checked ? "not checked yet - start Nioh 3 Mod Forge once." : o.note[0] ? o.note : "no piece Mod Forge could offer.");
        snprintf(effect, sizeof(effect), "%s%sShows it over what you wear (the game's appearance change, saved with your save). "
                 "Applies once you are in control in the field.", outfits::g_status, outfits::g_status[0] ? " " : "");
    } else if (g_sel >= kOutfitRowFirst && g_sel < kOutfitRowFirst + kOutfitRowMax && g_sel - kOutfitRowFirst < outfits::g_count) {
        const auto& o = outfits::g_list[g_sel - kOutfitRowFirst];
        snprintf(what, sizeof(what), "%s%s%s. %s%s%s", o.name, o.replaces[0] ? " - replaces " : "", o.replaces,
                 o.female && !o.male ? "Made for female characters (others keep their own look). " : "",
                 !o.checked ? "Not checked yet: start Nioh 3 Mod Forge once. " : o.note[0] ? "Not offered: " : "", o.checked ? o.note : "");
        snprintf(effect, sizeof(effect), "%s%sWears every piece it provides, one after another (other slots stay). "
                 "Applies once you are in control in the field.", outfits::g_status, outfits::g_status[0] ? " " : "");
    } else if (g_sel >= kHotkeyRowFirst && g_sel < kHotkeyRowFirst + kHotkeyRowMax) {
        const int idx = g_sel - kHotkeyRowFirst;
        if (idx >= 0 && idx < hotkeys::Count()) {
            const auto& e = hotkeys::g_entries[idx];
            snprintf(what, sizeof(what), "[%s] %s (%s). %s", e.mod.c_str(), e.action.c_str(), e.key.c_str(), e.help.c_str());
            snprintf(effect, sizeof(effect), "%sSource: %s. Change or unbind in Nioh 3 Mod Forge -> Keybinds.",
                     e.conflict ? "CONFLICT: another active mod uses this same key. " : "", e.source.c_str());
        } else {
            snprintf(what, sizeof(what), "Active hotkeys across all enabled mods.");
            snprintf(effect, sizeof(effect), "A / Enter refreshes the list.");
        }
    } else if (g_sel == kModsTabRow) {  // TASK #197309
        snprintf(what, sizeof(what), "Turn each mod on or off. Mods with a manifest.ini in their Mods folder are listed too.");
        snprintf(effect, sizeof(effect), "Saved to [Mods] in Nioh3Engine.ini. Applies at the next game start.");
    } else if (g_sel >= kModTabFirst && g_sel < kModTabFirst + kModTabMax) {
        const int ti = g_sel - kModTabFirst;
        const bool okTi = ti < (int)modtabs::g_tabs.size();
        const bool au = okTi && modtabs::g_tabs[ti].autoTab;  // TASK #197722
        const bool ch = okTi && modtabs::g_tabs[ti].chartTab;
        if (ch) snprintf(what, sizeof(what), "Auto-discovered PNG reference charts from this mod's folder (%zu image%s).", modtabs::g_tabs[ti].chartPaths.size(), modtabs::g_tabs[ti].chartPaths.size() == 1 ? "" : "s");
        else if (au) snprintf(what, sizeof(what), "Settings read from this mod's own file %s (nothing of theirs is changed but the values you set).", modtabs::g_tabs[ti].m.ini.c_str());
        else snprintf(what, sizeof(what), "Settings from this mod's manifest.ini.");
        snprintf(effect, sizeof(effect), "%s", ch ? "Renders crisp PNG charts beside the menu with zoom and scroll." : "Rename the tab in the launcher ([MenuNames] in Nioh3Engine.ini).");
    } else if (g_sel >= kModsOnFirst && g_sel < kModsOnFirst + kModsOnMax) {
        snprintf(what, sizeof(what), "A flips, Right = on, Left = off.");
        const int mi = g_sel - kModsOnFirst;
        snprintf(effect, sizeof(effect), "%s", modtabs::g_note[0] ? modtabs::g_note
            : MeterModsRow(mi) && !MeterLoaded(mi) ? "Not loaded: turn it on in Mod Forge (or here) and restart the game."
            : MeterModsRow(mi) ? "The only on/off of this meter. Applies now and at the next start (same setting as Mod Forge)."
            : "Restart the game to load or unload a mod.");
    } else if (g_sel >= kModItemFirst && g_sel < kModItemFirst + kModItemMax) {
        const int r = g_sel - kModItemFirst;
        const bool ok = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() && r < (int)modtabs::g_tabs[g_modTab].m.rows.size();
        const std::string help = ok ? modtabs::g_tabs[g_modTab].m.rows[r].help : std::string();
        const bool au = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() && modtabs::g_tabs[g_modTab].autoTab;  // TASK #197722
        const bool ch = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() && modtabs::g_tabs[g_modTab].chartTab;
        snprintf(what, sizeof(what), "%s", help.empty() ? "Left / Right change it, A sets the default." : help.c_str());
        const std::string& ln = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() ? modtabs::g_tabs[g_modTab].loadNote : std::string();
        snprintf(effect, sizeof(effect), "%s", modtabs::g_note[0] ? modtabs::g_note : !ln.empty() ? ln.c_str() : ch ? "Left / Right changes chart, zoom, scroll, or placement." : au ? "Left / Right change it, A flips a toggle. Saved into the mod's own file at once." : "Left / Right change it, A sets the default. Saved at once.");
    } else if (g_sel == kPatchNotesRow) {
        snprintf(what, sizeof(what), "What changed in each update, in short bullets.");
        snprintf(effect, sizeof(effect), "Reports you sent that an update fixed are marked YOUR report.");
    } else if (g_sel >= kPatchRelFirst && g_sel < kPatchRelFirst + patchnotes::kReleaseN) {
        const patchnotes::Release& rel = patchnotes::kReleases[g_sel - kPatchRelFirst];
        snprintf(what, sizeof(what), "%s", rel.summary);
        snprintf(effect, sizeof(effect), "A: read. Green = a player report it fixed, gold = yours.");
    } else if (g_sel >= kPatchLineFirst && g_sel < kPatchLineFirst + kPatchLineMax) {
        snprintf(what, sizeof(what), "Green * = a player report this update fixed or logs more.");
        snprintf(effect, sizeof(effect), "Gold = a report you sent from this PC. B: back to the list.");
    } else if (g_sel == kUpdatePageRow) {
        snprintf(what, sizeof(what), "Open website and show Nioh3Updater.exe in the game folder.");
        snprintf(effect, sizeof(effect), "Or use the Nioh3 Mod Website shortcut in the game folder.");
    } else if (g_sel == kReverseModsRow) {
        snprintf(what, sizeof(what), "%s", g_reverseNote);
        snprintf(effect, sizeof(effect), "Same as 'Restore Vanilla Game'. Mod stays on until you quit.");
    } else if (g_sel == kReportRow) {
        snprintf(what, sizeof(what), "%s", crashupload::ShareData() ? g_reportNote : "Sending needs 'Share data' ON (top of the first mod menu page). It is off by default.");
        snprintf(effect, sizeof(effect), "A / Enter opens a text box (keyboard, controller key grid or Steam keyboard). A copy stays in Nioh3Reports beside the mod.");
    } else return false;
    return true;
}

static bool ExplainOverlayRows(char (&what)[320], char (&effect)[320]) {
    if (g_sel >= kPsRowFirst && g_sel < kPsRowFirst + kPsToggleN) {
        snprintf(what, sizeof(what), "%s", g_psNote[0] ? g_psNote : kPsToggles[g_sel - kPsRowFirst].note);
        snprintf(effect, sizeof(effect), "Frame meter switch; needs Nioh3Training. Training saves it.");
    } else if (g_sel == kPsAllRowsRow || g_sel == kPsAllKeysRow) {
        snprintf(what, sizeof(what), "%s", g_psNote[0] ? g_psNote : g_sel == kPsAllKeysRow ? "Turns the KEY under the meter and all of its entries ON or OFF together. The Key rows below switch single entries."
            : "Turns the frame-meter rows (boss, player, i-frames) ON or OFF together. The rows below keep only some.");
        snprintf(effect, sizeof(effect), "A flips; Left = all OFF, Right = all ON. Needs Nioh3Training. Training saves it.");
    } else if (g_sel == kFrameMeterScaleRow) {
        snprintf(what, sizeof what, "Size of the whole frame meter (Row or Ring): bars, text, rings and key together. 100%% = the normal size.");
        snprintf(effect, sizeof effect, "Left / Right: 50%% .. 150%%. A: back to 100%%. Live. Saved in Training. %s", g_psNote);
    } else if (g_sel == kFrameMeterXRow) {
        snprintf(what, sizeof what, "Where the frame meter sits left to right (centre of the meter, %% of the screen width). Auto = centred.");
        snprintf(effect, sizeof effect, "Left / Right: 5%% steps. A: back to Auto. Live. Saved in Training. %s", g_psNote);
    } else if (g_sel == kFrameMeterYRow) {
        snprintf(what, sizeof what, "Where the frame meter sits top to bottom (top of the meter, %% of the screen height). Auto = just above your health bars.");
        snprintf(effect, sizeof effect, "Left / Right: 5%% steps (0 top .. 90). A: back to Auto. Live. Saved in Training. %s", g_psNote);
    } else if (g_sel == kFrameMeterSizeRow) {
        snprintf(what,sizeof what,"Size of the circular frame meter: Small, Medium or Large.");
        snprintf(effect,sizeof effect,"Small is the compact default. Row layout is unchanged. Saved in Training.");
    } else if (g_sel == kFrameMeterStyleRow) {
        snprintf(what, sizeof(what), "Row bars or separate PLAYER and BOSS rings. Same lanes, colours, Ki marks and legend.");
        snprintf(effect, sizeof(effect), "Left: Row. Right: Ring. A / Enter switches. Saved in Training. %s", g_psNote);
    } else if (g_sel == kFrameMeterRow) {
        snprintf(what, sizeof(what), "%s", g_frameMeterNote);
        snprintf(effect, sizeof(effect), "Frame meter settings live only here (Display Overlays). Training saves it.");
    } else if (g_sel == kShareDataRow) {
        snprintf(what, sizeof(what), "Off by default: nothing is sent. On: crash reports go to the mod's feedback site automatically, and the Report box can send.");
        snprintf(effect, sizeof(effect), "Sends: crash details, game/mod versions and settings, PC specs (CPU, GPU, RAM, OS), fps, recent mod logs and button presses, a random ID. No names, paths or Steam ID.");
    } else return false;
    return true;
}

static bool ExplainMenuRows(char (&what)[320], char (&effect)[320]) {
    if (ExplainNavRows(what, effect)) return true;
    if (ExplainInfoRows(what, effect)) return true;
    return ExplainOverlayRows(what, effect);
}

static bool ExplainLookRows(char (&what)[320], char (&effect)[320]) {
    if (g_sel == kPlayerLogRow) {  // human #128100
        snprintf(what, sizeof(what), "%s", g_plogNote[0] ? g_plogNote : "Writes Nioh3PlayerLog.txt in the game folder: your button presses, moves, fps on every line, and a once-a-second game clock line that shows slow motion.");
        snprintf(effect, sizeof(effect), "A switches; Right = ON, Left = OFF. Starts and stops at once. Off by default. Send the file with a report.");
    } else if (g_sel == kBossKiDrainRow) {  // #177741 #177749: Game page, not a Training switch
        snprintf(what, sizeof(what), "%s", g_bossKiNote[0] ? g_bossKiNote : "Training bosses lose this much Ki per second. OFF is stock. Applies in Training now. A Boss Match leaves this off.");
        snprintf(effect, sizeof(effect), "Left / Right steps the rate. A leaves it. Saved in Training.");
    } else if (g_sel == kHoldKiBreakRow) {  // #177741 #177749
        snprintf(what, sizeof(what), "%s", g_holdKiNote[0] ? g_holdKiNote : "A Ki-broken Training boss stays broken until this is off. Applies in Training now. A Boss Match leaves this off.");
        snprintf(effect, sizeof(effect), "A switches; Right = ON, Left = OFF. Saved in Training.");
    } else if (g_sel >= kLookRowFirst && g_sel < kLookRowFirst + kLookRowN) {  // #194017
        snprintf(what, sizeof(what), "%s", g_sel == kLookRowFirst + kLookSharp
            ? "Sharpens the game picture (contrast adaptive, like AMD CAS). 0% = off, the game's own picture. The HUD is not sharpened."
            : g_sel == kLookRowFirst
            ? "Color look for the game picture: Vivid, Cinematic, Warm, Cold, or Custom (sliders only). Off is the game's own colors. The HUD is not tinted."
            : "Fine-tunes the chosen filter (or Custom). 0 = the filter as made. Any slider moved with the filter Off turns it on as Custom.");
        snprintf(effect, sizeof(effect), "%s", g_lookNote[0] ? g_lookNote : psoswap::LookArmed() ? "Left / Right changes; A / Enter returns to Off / 0. Saved. Applies in about a second." : "Left / Right changes; A / Enter returns to Off / 0. Saved. The first time it applies after one game restart.");
    } else if (g_sel == kTimeOfDayRow || g_sel == kWeatherRow) {
        snprintf(what, sizeof(what), "%s", g_skyNote[0] ? g_skyNote : g_sel == kTimeOfDayRow
            ? "Set the sky time in 30-minute steps. Stock follows the area's own time."
            : "Choose the sky weather. Stock follows the area's own weather; indoor changes may be subtle.");
        snprintf(effect, sizeof(effect), "Left / Right changes; A / Enter restores Stock. Applies during gameplay, outside loads and cutscenes. Saved.");
    } else if (g_sel == kVrsPageRow) {
        snprintf(what, sizeof(what), "Adjust each Variable Rate Shading value. Each row says if it works now or at the next launch.");
        snprintf(effect, sizeof(effect), "%s", gpuopt::VrsSupport() < 0 ? "This graphics card or driver has no hardware VRS." : "Changes the look. Off by default.");
    } else if (g_sel >= kVrsRowFirst && g_sel < kVrsRowFirst + vrsmenu::kRowN) {
        static const char* const kVrsWhat[vrsmenu::kRowN] = {
            "Off, then 1 (weakest) to 6 (most fps, softest). 1-2 Selective: world surfaces only. 3 whole frame 2x2, characters and effects sharp. 4 the tested World shading. 5 2x2 on everything (Handheld preset). 6 4x4 on everything.",
            "Higher = more fps, softer picture. Medium: world surfaces coarse, characters sharp. High: most fps, characters soften too.",
            "The raw values behind the level. Most players never need these. Changing one can show the level as Custom.",
            "Off, the whole frame coarse (also menus and effects), or Selective: only safe world surfaces.",
            "Selective: which surface shapes may go coarse, by render target count.",
            "Selective: how coarse. 2x2 saves the most. 1x2 and 2x1 keep one direction sharp.",
            "Selective: full rate for models that declare skinning in their vertex data.",
            "Selective: only known world shaders may go coarse. Off lets characters go coarse too.",
            "Whole frame 2x2 or 4x4 keeps see-through draws and screen overlays at full detail (rain, fog, the HUD). On is the tested setting. Off is plain whole-frame shading, which glitters. Selective ignores this.",
            "Off, all surfaces, 2x2, both protections on. Saved when the menu closes."};
        snprintf(what, sizeof(what), "%s", kVrsWhat[g_sel - kVrsRowFirst]);
        if (g_sel == kVrsRowFirst + vrsmenu::kRowStrength) {
            snprintf(effect, sizeof(effect), "%s", vrsmenu::RowEffect(vrsmenu::kRowStrength, g_vrsVals, gpuopt::VrsBootMode(), gpuopt::VrsBootTracking()) == vrsmenu::kLive
                ? "Applies on the next draw, no restart. Saved when the menu closes."
                : "Saved now. Needs one restart (the game started with VRS off or without the glitter guard); after that every step is live.");
        } else
        if (g_sel == kVrsRowFirst + vrsmenu::kRowWide) {
            snprintf(effect, sizeof(effect), "%s", vrsmenu::RowEffect(vrsmenu::kRowWide, g_vrsVals, gpuopt::VrsBootMode(), gpuopt::VrsBootTracking()) == vrsmenu::kLive
                ? "Applies on the next draw. Saved when the menu closes. Needs Shading mode Whole frame 2x2 or 4x4."
                : "Saved now. Needs one restart with Shading mode Whole frame, so the draw classes are learned at startup.");
        } else
        snprintf(effect, sizeof(effect), "%s", !gpuopt::VrsBootMode()
            ? "The game started with this off: it is saved now and needs one restart. After that all rows work live."
            : gpuopt::VrsBootTracking() ? "Applies on the next draw, no restart. Saved when the menu closes."
            : "The game started in Whole frame: Selective and its rows need one restart. Off and Whole frame work live.");
    } else return false;
    return true;
}

static bool ExplainCamKiRows(char (&what)[320], char (&effect)[320]) {
    if (g_sel == kLockOnCamRow) {
        if (!CamProbeLoaded()) {
            snprintf(what, sizeof(what), "Nioh3CamKiProbe.asi is not loaded, so this camera row cannot move the camera.");
            snprintf(effect, sizeof(effect), "The mod package should include Nioh3CamKiProbe.asi next to Nioh3.exe.");
        } else {
            snprintf(what, sizeof(what), "How much lock-on moves the camera. 100%% is the game. 0%% leaves the camera where it is. A returns to 100%%.");
            snprintf(effect, sizeof(effect), "%s", g_camNote[0] ? g_camNote : "Steps of 10. Saved. The running game picks it up within 2 s.");
        }
    } else if (g_sel == kCamMarginRow) {  // TASK #194554
        snprintf(what, sizeof(what), "How close the moved camera (Right / Up offset) may get to floors and walls. Lower = closer, 0 = right up to them. 15 is the default.");
        snprintf(effect, sizeof(effect), "%s", g_camNote[0] ? g_camNote : "Steps of 5. A returns to 15. Saved. The running game picks it up within 2 s.");
    } else if (g_sel == kCamYawRow || g_sel == kCamPitchRow) {
        if (!CamProbeLoaded()) {
            snprintf(what, sizeof(what), "Nioh3CamKiProbe.asi is not loaded, so this camera row cannot move the camera.");
            snprintf(effect, sizeof(effect), "The mod package should include Nioh3CamKiProbe.asi next to Nioh3.exe.");
        } else {
            snprintf(what, sizeof(what), "Turns the camera around what you look at. 0 degrees is today's camera. A returns to 0.");
            snprintf(effect, sizeof(effect), "%s", g_camNote[0] ? g_camNote : "Steps of 5 degrees. Saved. The running game picks it up within 2 s.");
        }
    } else if (g_sel >= kCamRowFirst && g_sel < kCamRowFirst + kCamRowN) {
        if (g_sel != kCamRowFirst + kCamReset && !CamProbeLoaded()) {
            snprintf(what, sizeof(what), "Nioh3CamKiProbe.asi is not loaded, so this camera row cannot move the camera.");
            snprintf(effect, sizeof(effect), "The mod package should include Nioh3CamKiProbe.asi next to Nioh3.exe.");
        } else {
            snprintf(what, sizeof(what), "Left / Right adjusts the selected axis; A / Enter resets it. Zero uses the game camera. Return to default resets the camera rows.");
            snprintf(effect, sizeof(effect), "%s", g_camNote[0] ? g_camNote : "Steps: position 20, distance 60, lens 5 degrees. Left = closer / narrower; right = farther / wider.");
        }
    } else if (g_sel == kKiWindowRow) {
        snprintf(what, sizeof(what), "%s", g_kiWindowNote);
        snprintf(effect, sizeof(effect), "Off by default: only the perfect Ki Pulse frames (teal) show. On adds the rest of the window in dark blue. Training saves it.");
    } else return false;
    return true;
}

static void ExplainPageRows(char (&what)[320], char (&effect)[320]) {
    if (!g_cfg.layout && g_sel >= kPageRow && g_sel < kBackRow) {
        const int pg = g_sel - kPageRow;
        const char* w = pg == pDisplay ? "Display: overlays, FPS, time of day, weather, color filter, HUD and loading-screen auto-click."
            : pg == pCamera ? "Camera settings: position, distance, lens, lock-on strength, rotate, tilt, and return to the native camera."
            : pg == pSettings ? "Optimizations: a preset at the top, then CPU, GPU, Game and Frame Gen."
            : pg == pOvController ? "Controller overlay: on/off, position, size, opacity, pressed colour, button style."
            : pg == pOvFrameMeter ? "Frame meter: the meter, Ki window, player and i-frame lanes, readout and every colour-key group."
            : pg == pOvInput ? "Input display: the vertical input history, its side and row count."
            : pg == pOvLook ? "Color filter: preset looks, saturation, contrast, brightness, warmth and sharpening."
            : pg == pOvHud ? "Game HUD: hide the whole gameplay HUD with the master row, or hide health / Ki, style crest, stance, shortcuts, guardian, amrita, money, boss bar, minimap, enemy health bars and lock-on one by one."
            : pg == pOvFps ? "FPS counter, frame time, game speed, position and size, timing diagnostics."
            : pg == pSCpu ? "CPU fixes and experiments, thread scheduling." : pg == pSGpu ? "GPU fixes, experiments and the look-changing Extra performance rows."
            : pg == pSGame ? "Frame pacing, latency, job-thread limits and other next-launch game settings." : pg == pFrameGen ? "Frame-gen presenter fixes." : "";
        snprintf(what, sizeof(what), "%s", w);
        snprintf(effect, sizeof(effect), "A / Enter opens this page.");
    } else if (g_sel >= kSettingRow && g_sel < kSettingRow + kConfigN) {
        const int index = g_sel - kSettingRow;
        const auto& d = kConfigSettings[index];
        snprintf(what, sizeof(what), "[%s] %s: %s", d.section, d.key, d.help);
        snprintf(effect, sizeof(effect), "%s", d.kind == setting_ui::Kind::Manual ? "Edit in Nioh 3 Mod Forge or INI file."
            : index == g_configReplyRow ? g_configReply : d.apply == setting_ui::Apply::NextLaunch ? "Applies at next launch. Edit, save to ini, then restart."
            : IsAssetLogDef(d) ? "Applies now (waits for any load to finish); saved when the menu closes. Load times are always in the Report."
            : "Applies live when active.");
    }
}

static void ExplainSettingRows(char (&what)[320], char (&effect)[320]) {
    if (ExplainLookRows(what, effect)) return;
    if (ExplainCamKiRows(what, effect)) return;
    ExplainPageRows(what, effect);
}

template <class A>
static void AddTailNotes(A& addT, const ULONGLONG t, char (&what)[320], char (&effect)[320], size_t wrapCols) {
    addT("", cWhite, true);
    if(g_pages.page==pSaveFiles)addT("Choose save data  ([x] = in use)",cCyan);
    if(g_pages.page==pSaveActions&&!g_saveName.empty())addT(g_saveName.c_str(),cCyan);
    {char st[96];const int pr=savefiles::Progress(st,sizeof st);if(pr>=0){char bar[48];int f=pr*20/100;for(int i=0;i<20;++i)bar[i]=i<f?'#':'-';bar[20]=0;char ln[128];snprintf(ln,sizeof ln,"Switching save: [%s] %d%%",bar,pr);addT(ln,cGreen);addT(st,cCyan);}}
    if(savefiles::Pending()){addT(savefiles::Note(),cCyan);addT(savefiles::LivePending()?"Applies live: the title reloads on its own, no quit needed.":savefiles::Native()?"Runs now at the title; no quit needed.":"Applies after you quit the game.",cWhite);}
    {  // TASK #193290: the help used to be one row each, cut at 58 columns ('..'); word-wrap it instead (what <= 4 rows,
       // effect <= 3 rows, '..' only when even that is too short). 25 rows at 800p and 1080p still leave >= 6 body rows.
        char hl[4][helpwrap::kLineCap];
        int hn = helpwrap::Wrap(what, wrapCols, 4, hl);
        for (int i = 0; i < hn; ++i) addT(hl[i], cWhite);
        if (!hn) addT(" ", cWhite);
        hn = helpwrap::Wrap(effect, wrapCols, 3, hl);
        for (int i = 0; i < hn; ++i) addT(hl[i], cGray);
        if (!hn) addT(" ", cGray);
    }
    if (g_sel == kFg) {  // the row stays while FG is selected, so the panel does not jump when the reason changes
        const char* why = osd::FgReason(osd::FrameGen());
        addT(why ? why : " ", cOrange);
    }
    if (g_pages.page == pOvController) {  // UO #8: controller status card (which pad, does the game get XInput, stick drift)
        static padcard::Card card;
        static ULONGLONG nextEnum = 0;
        if (t >= nextEnum) { nextEnum = t + 2000; card.nHid = EnumPads(card.hid, 8); }
        padcard::Step(card, t);
        char c1[112], c2[112];
        padcard::Format(card, t, menu_style::g_btnStyle, c1, sizeof c1, c2, sizeof c2);
        addT(c1, cCyan);
        addT(c2, strstr(c2, "drift") && !strstr(c2, "no drift") ? cOrange : cCyan);
    }
    if (paddebug::g_on && (g_pages.page == pOvInput || g_sel == PadDebugSettingRow())) {  // #98294: pDiagnostics had no route; Input display page (layout 0) or the selected row (any layout). #97485: raw pad as the mod sees it + who hides it from the game
        static int (*formBlock)() = nullptr;
        static ULONGLONG nextLook = 0;
        if (!formBlock && t >= nextLook) {
            nextLook = t + 2000;
            if (HMODULE m = N3ModW(L"Nioh3BossRematch"))
                formBlock = reinterpret_cast<int (*)()>(GetProcAddress(m, "Nioh3BossRematch_PadBlockActive"));
        }
        char l1[96], l2[96];
        paddebug::Format(paddebug::Read(), t, formBlock ? formBlock() : -1, l1, sizeof(l1), l2, sizeof(l2));
        addT(l1, cCyan);
        addT(l2, cCyan);
    }
}

template <class A>
static void AddTailStats(A& addT) {
    char stats[200];
    const Rates& r = g_rates;
    if (r.rW3 < 0) snprintf(stats, sizeof(stats), "Stats/s: measuring...");
    else
        snprintf(stats, sizeof(stats), "Stats/s: W3 %.0f  L1 %.0f  F1 %.0f  WK kept %.0f skipped %.0f", r.rW3, r.rL1, r.rFg,
                 r.rKk, r.rKs);
    addT(stats, cGray);
    bool anyExp = false;
    for (const ExpFix& x : g_host.exp) anyExp |= x.applied;
    if (anyExp && r.rW3 >= 0) {
        char fpc[16];
        if (r.fpcPct >= 0) snprintf(fpc, sizeof(fpc), "%.0f%%", r.fpcPct);
        else snprintf(fpc, sizeof(fpc), "-");
        snprintf(stats, sizeof(stats), "Exp/s: W6 %.0f x %.0fus  GF %.0f x %.0fus  PP skip %.0f  FPC hit %s  M1 %.0f  X1 %.0f  E1 %.0f  WG skip %.0f  DS %.0f",
                 r.rW6, r.w6Us, r.rGf, r.gfUs, r.rPps, fpc, r.rM1, r.rX1, r.rE1, r.rWg, r.rDs);
        addT(stats, cGray);
    }
    if (gpuopt::GetState() != gpuopt::State::Off && g_host.gpuStatus) {
        char gs[120];
        g_host.gpuStatus(gs, sizeof(gs));
        char line[160];
        snprintf(line, sizeof(line), "GPU: %s", gs);
        addT(line, cGray);
    }
    if (g_host.gpStatus) {  // GP profiler (1.7.0): GPU frame time and the top 5 passes
        char gs[200];
        g_host.gpStatus(gs, sizeof(gs));
        if (gs[0]) {
            char line[240];
            snprintf(line, sizeof(line), "GP: %s", gs);
            addT(line, cCyan);
        }
    }
}

template <class A>
static void AddTailFooter(A& addT, const ULONGLONG t, char (&holdNote)[96], const bool keyMode) {
    const LONG ss = g_saveState;
    if (ss >= 2 && !g_saveShownAt) g_saveShownAt = t;
    if (holdNote[0]) addT(holdNote, cGold);
    else if (ss == 1) addT("Saving to Nioh3EngineFix.ini...", cYellow);
    else if (ss >= 2 && t - g_saveShownAt < 4000) {
        char b[96];
        if (ss == 2) snprintf(b, sizeof(b), "Saved to Nioh3EngineFix.ini");
        else snprintf(b, sizeof(b), "Save FAILED (error %ld) - see the log", (long)g_saveErr);
        addT(b, ss == 2 ? cGreen : cOrange);
    } else if (keyMode) {
        addT("\x01K", cDim);  // UO #9 key caps: Arrows / Enter / Esc
    } else {
        addT(g_cfg.layout && g_pages.depth ? "\x01P" : "\x01p", cDim);  // #13537: drawn as button badges (drawRow)
    }
}

static void ScrollWindow(const int nb, const int avail, const int selRow, int& first, int& shown, Row& head) {
    char scrollNote[40] = "";
    if (nb > avail) {  // scroll window: keep the selected row visible with one row of context above and below
        static int scroll = 0;
        shown = avail;
        const int row = selRow < 0 ? 0 : selRow;
        if (row - 1 < scroll) scroll = std::max(0, row - 1);
        if (row + 2 > scroll + shown) scroll = row + 2 - shown;
        scroll = std::clamp(scroll, 0, nb - shown);
        first = scroll;
        snprintf(scrollNote, sizeof(scrollNote), "rows %d-%d of %d", first + 1, first + shown, nb);
    }
    if (scrollNote[0] || g_dirty) {
        char tv[64];
        snprintf(tv, sizeof(tv), "%s%s%s", g_dirty ? "unsaved changes" : "", g_dirty && scrollNote[0] ? "  " : "", scrollNote);
        snprintf(head.value, sizeof(head.value), "%s", tv);
    }
}

// DrawMenuRow helpers (split #162031)
static __forceinline void DrawRowPrompts(const Row& rw, const float tx, const float y, const float right, const float lineH, const float cw,
                                       const float sc, const float fa) {
    namespace ms = menu_style;
    if (rw.label[1] == 'K' || rw.label[1] == 'k') {  // UO #9: keyboard modality, key caps instead of pad badges
        ms::HintItem keys[5];
        int k = ms::KeyPrompts(rw.label[1] == 'K' ? 0 : 1, g_cfg.vk ? g_cfg.keyName : nullptr, keys);
        if (rw.label[1] == 'k' && k < 5) keys[k++] = {"Q E", "Tabs"};
        if (rw.label[1] == 'k' && HasSubTabs() && k < 5) keys[k++] = {"[ ]", "Sub-tab"};
        ms::HintRow(tx, y, right, keys, k, cw, lineH, sc, fa);
    } else if (rw.label[1] == 'T') {  // #44232: shoulder caps follow ButtonStyle (LB RB / L1 R1, LT RT / L2 R2)
        const bool hasSub = HasSubTabs();
        const ms::HintItem kTabs[] = {{"LB RB", "Switch tab"}, {"LT RT", "Sub-tab"}, {ms::PadWord("View", "Create", "Minus"), "First page"}};
        const ms::HintItem kTabsNoSub[] = {{"LB RB", "Switch tab"}, {ms::PadWord("View", "Create", "Minus"), "First page"}};
        ms::HintRow(tx, y, right, hasSub ? kTabs : kTabsNoSub, hasSub ? 3 : 2, cw, lineH, sc, fa);
    } else {
        const ms::HintItem kPad[] = {{"A", "Select"}, {"B", rw.label[1] == 'P' ? "Back" : "Close"}, {"Y", "Close"}, {"LR", "Change"}, {"UD", "Move"}};
        ms::HintRow(tx, y, right, kPad, 5, cw, lineH, sc, fa);
    }
}
template <class V>
static __forceinline void DrawRowValue(const Row& rw, bool isHead, const float x0, const float tx, const float y, const float w, const float pad, const float lineH,
                                     const float cw, const float sc, const float fa, const bool keyMode, V& valueStart) {
    namespace ms = menu_style;
    const float vx = isHead ? x0 + w - pad - (float)strlen(rw.value) * cw : tx + (float)valueStart(rw) * cw;
    uint32_t bg, fg;
    char tok[8] = {};
    const size_t tl = strcspn(rw.value, " ");
    if (tl < sizeof tok) memcpy(tok, rw.value, tl);
    const char* pt = ms::PillText(tok);  // human #44361: ON / OFF drawn as [ON] / [OFF]
    const uint32_t vcol = rw.vc == cGreen ? cGray : rw.vc;  // human #44361: no green text for ON values (the [ON] pill says it)
    if (!isHead && rw.id >= kHotkeyRowFirst && rw.id < kHotkeyRowFirst + kHotkeyRowMax && rw.value[0]) {
        ms::Keycap(vx, y, rw.value, rw.vc == cOrange, cw, lineH, sc, fa);
    } else if (!isHead && tok[0] && ms::PillColors(pt, bg, fg)) {  // "ON", "OFF  * restart", "ON  (ini)": pill + the rest as text
        ms::Pill(vx, y, pt, bg, rw.lc == cDim ? cDim : fg, cw, lineH, sc, fa);
        const size_t ptLen = strlen(pt);
        const size_t drawnLen = (ptLen >= 3 && pt[0] == '[' && pt[ptLen - 1] == ']') ? ptLen - 2 : ptLen;
        if (rw.value[tl]) osd::DrawText(vx + (float)(drawnLen + 1) * cw, y, rw.value + tl + 1, ms::Fade(vcol, fa), sc);
    } else if (!isHead && rw.value[0] && strchr("ABXY", rw.value[0]) &&
               (!rw.value[1] || (rw.value[1] == ':' && rw.value[2] == ' '))) {
        // Use the existing active-controller badge, including PlayStation symbols.
        char key[2] = {rw.value[0], 0};
        const char* text = rw.value[1] ? rw.value + 3 : "";
        // UO #9 / #105956: under the keyboard every face-button hint is a key cap (A Enter, B Esc, Y menu key); X has none
        const char* cap = keyMode ? ms::RowKeyCap(key[0], g_cfg.vk ? g_cfg.keyName : nullptr) : key;
        if (cap) ms::Hint(vx, y, cap, text, cw, lineH, sc, fa);
        else if (text[0]) osd::DrawText(vx, y, text, ms::Fade(vcol, fa), sc);
    } else osd::DrawText(vx, y, rw.value, ms::Fade(vcol, fa), sc);
}
template <class V>
static void DrawMenuRow(const Row& rw, bool isHead, int& line, const float x0, const float tx, const float originY, const float w, const float pad,
                        const float lineH, const float cw, const float sc, const float fa, const bool keyMode, V& valueStart) {
    namespace ms = menu_style;
    const float y = originY + line * lineH;
    if (rw.label[0] == '\x01') {  // #13537 control prompts: pad (P = back, p = close) or keyboard (K), badges + labels
        DrawRowPrompts(rw, tx, y, x0 + w - pad, lineH, cw, sc, fa);
        ++line;
        return;
    }
    bool hov = false;
    if (!isHead && rw.id >= 0) {
        const bool isStep = rw.value[0] == '<' || IsFlatStepper(rw.id);
        const float valX = rw.value[0] ? tx + (float)valueStart(rw) * cw : x0 + w;
        const float valW = (float)strlen(rw.value) * cw;
        const float valMidX = valX + std::max(valW * 0.5f, 3.f * cw);
        hov = AddHit(kHitFlatRow, rw.id, x0 + sc, y - sc, w - 2 * sc, lineH, isStep, valX, valMidX, rw.sel) && !rw.sel;
    }
    if (rw.sel) ms::SelectBar(x0 + sc, y - sc, w - 2 * sc, lineH, sc, fa);
    else if (hov) osd::DrawRect(x0 + sc, y - sc, w - 2 * sc, lineH, ms::Fade(ms::kHoverBg, fa));
    if (rw.rule) ms::Divider(x0 + pad, y + lineH / 2, w - 2 * pad, sc, fa);
    const bool section = !isHead && !rw.value[0] && !rw.tech[0] && rw.lc == cCyan && rw.label[0] && rw.label[0] != ' ' && rw.label[0] != '>';
    const bool marked = !isHead && (rw.label[0] == '>' || rw.label[0] == ' ') && rw.label[1] == ' ';  // "> " / "  " row marker
    const char* label = marked ? rw.label + 2 : rw.label;
    float lx = tx;
    if (label[0]) osd::DrawText(lx, y, label, ms::Fade(isHead ? ms::kTitleText : section ? ms::kTextMuted : hov ? cWhite : rw.lc, fa), sc);
    lx += (float)strlen(label) * cw;
    if (section) ms::Divider(lx + cw, y + lineH / 2 - sc, x0 + w - pad - lx - cw, sc, fa);
    if (rw.tech[0]) osd::DrawText(lx + cw, y, rw.tech, ms::Fade(rw.sel ? cGray : cDim, fa), sc);
    if (rw.value[0]) {
        DrawRowValue(rw, isHead, x0, tx, y, w, pad, lineH, cw, sc, fa, keyMode, valueStart);
    }
    ++line;
}

float DrawImpl(unsigned W, unsigned H) {
    const bool mouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    g_updateMouseEdge = mouseDown && !g_updateMouseDown;
    g_updateMouseDown = mouseDown;
    g_coverDrawnToken=0;
    if(g_lsOn && !g_coverToken.load() && !g_open) return DrawLsCover(W, H);
    if(!g_coverToken.load() && Now()<g_coverNoticeUntil && !g_open) {
        return DrawCornerNote(W, H, g_coverNotice, cWhite);
    }
    if(g_coverToken.load() && !g_coverCancel.load() && g_coverEnabled.load()) return DrawBossCover(W, H);

    const ULONGLONG t = Now();
    // hold progress of the controller gesture (opening: corner note; closing: menu footer). All quads of this module
    // share one text scale, so the two are never drawn together.
    const ULONGLONG since = (ULONGLONG)g_holdSince;
    char holdNote[96] = "";
    if (since && g_cfg.holdMs > 0 && t - (ULONGLONG)g_holdSeen < 300 && t - since >= 1000 && t - since < (ULONGLONG)g_cfg.holdMs) {
        const int left = (int)std::ceil((double)(g_cfg.holdMs - (t - since)) / 1000.0);
        snprintf(holdNote, sizeof(holdNote), g_open ? "Hold %s to close... %ds" : "Hold %s for mod menu... %ds", g_cfg.holdName, left);
        if (!g_open) return DrawCornerNote(W, H, holdNote, cGold);
    }
    if (!g_open) {
        const bool prompt = g_promptOn != 0;  // first-launch popup: it always shows the reminder it asks about
        const bool v3Modal = !prompt && g_v3ModalOn != 0;
        if (prompt) osd::DrawRect(0, 0, (float)W, (float)H, 0x8C000000);  // dim the game behind it (the reminder stays bright)
        float sc = 0.f;
        if (g_cfg.pauseHint == 2 || (g_cfg.pauseHint && g_paused) || prompt) {
            std::string s = "Mod menu: ";
            if (InputModality() == MOD_KEY && g_cfg.vk) s += g_cfg.keyName;
            else if (InputModality() != MOD_KEY && g_cfg.holdMask) {
                char b[96];
                if (g_cfg.gesture == 1) snprintf(b, sizeof(b), "%s x3", g_cfg.holdName);
                else if (g_cfg.holdMs > 0) snprintf(b, sizeof(b), "Hold %s %gs", g_cfg.holdName, g_cfg.holdMs / 1000.0);
                else snprintf(b, sizeof(b), "%s", g_cfg.holdName);
                s += b;
            } else s += GestureText();
            sc = DrawCornerNote(W, H, s.c_str(), cWhite);
            if (prompt) { DrawOverlayPrompt(W, H, t); return sc; }
        }
        if (v3Modal) return DrawV3Notice(W, H, t);
        return sc;
    }

    if (g_rematchPage) return DrawRematchHost(W, H);
    if (rbox::g_on) return DrawReportBox(W, H);  // #64882
    // ---- the menu panel: title, a scrolling body (section headers + items in kOrder), then the explanation of the selected
    // row, the diagnostics lines and the footer. Rows are filled by put(); kValueCol keeps the values in one column.
    Row head;
    Row body[128], tail[28];
    int nb = 0, nt = 0, selRow = -1;
    auto put = [&](Row* a, int& cnt, int cap, const char* label, const char* tech, const char* value, uint32_t lc, uint32_t vc, bool sel,
                   bool rule) {
        if (cnt >= cap) return;
        Row& r = a[cnt++];
        snprintf(r.label, sizeof(r.label), "%s", label);
        snprintf(r.tech, sizeof(r.tech), "%s", tech ? tech : "");
        snprintf(r.value, sizeof(r.value), "%s", value);
        r.lc = lc;
        r.vc = vc;
        r.sel = sel;
        r.rule = rule;
        r.id = -1;
    };
    auto addT = [&](const char* label, uint32_t lc, bool rule = false) { put(tail, nt, 28, label, "", "", lc, cWhite, false, rule); };
    char title[96];
    // user #13279/#13296: plain title (the page name), the version goes to the right edge of the title bar
    snprintf(title, sizeof(title), "%s", PageName(g_pages.page));
    {
        int c = 0;
        char ver[40];
        snprintf(ver, sizeof(ver), "EngineFix v%s", g_host.version);
        put(&head, c, 1, title, "", ver, cGold, cDim, false, true);
    }
    FillBody(put, body, nb, selRow);
    // explanation of the selected item: what it does, then picture / timing, when it applies and the measured effect
    char what[320], effect[320];  // #193290: room for 4 / 3 wrapped rows of 58 columns, so the wrap can tell when to add '..'
    snprintf(what, sizeof(what), "%s", g_sel >= kCount ? (g_sel == kModMenuRow ? "Jump to the first page of the mod menu." : g_sel == kCloseTopRow ? "Close the mod menu." : g_sel == kReportRow ? "Report a problem: type what went wrong, then Send. The mod report and recent logs go with it. Needs Share data ON." : g_sel == kBackRow ? "Return to the parent menu." : "A / Enter opens this settings group.") : kItems[g_sel].what);
    snprintf(effect, sizeof(effect), "%s", g_sel >= kCount ? (g_sel >= kPsRowFirst && g_sel < kPsRowFirst + kPsToggleN ? "Training saves it. A / Left / Right flips it." : "Settings keep their current values when you change pages.") : kItems[g_sel].effect);
    if (!ExplainMenuRows(what, effect)) ExplainSettingRows(what, effect);
    if (g_sel < kCount && !Available(g_sel)) {
        if ((g_sel == kL1 && g_host.l1 == FixState::WineSkipped) || (g_sel == kF1 && g_host.f1 == FixState::WineSkipped))
            snprintf(what, sizeof(what), "Off on Linux/Proton. Turn on '%s on Proton' below, save, and restart.", g_sel == kL1 ? "L1" : "F1");
        else
            snprintf(what, sizeof(what), "%s", NaText(g_sel));
        effect[0] = 0;
    }
    const PanelLayout lay = ComputePanelLayout(W, H);
    AddTailNotes(addT, t, what, effect, (size_t)lay.cols);
    const int pg = g_pages.page;
    if (pg == pSettings || pg == pSCpu || pg == pSGpu || pg == pSGame || pg == pFrameGen || pg == pDiagnostics || pg == pAll)
        AddTailStats(addT);
    // footer / save status; UO #9: the two prompt rows are pad badges or key caps, by InputModality() (no toggle)
    const bool keyMode = InputModality() == MOD_KEY;
    AddTailFooter(addT, t, holdNote, keyMode);
    addT(keyMode ? "\x01k" : "\x01T", cDim);  // #44232: LB / RB tabs + View first page, every page (keyboard: PgUp PgDn + menu key)

    // #38102/#38134: every flat page shares ComputePanelLayout with hosted pages (default 72 cols = ~7 tabs, adjustable)
    const size_t cols = (size_t)lay.cols, valueCol = cols > 24 ? cols - 24 : 34;
    // #155516: a value longer than the value column starts left of it when the label leaves room, so a short label
    // ("Preset (XPRE)") keeps 'Restart needed: Handheld max fps' whole; clip and drawRow share this start column.
    auto valueStart = [&](const Row& rw) -> size_t {
        const size_t lc = strlen(rw.label) + (rw.tech[0] ? 1 + strlen(rw.tech) : 0), vl = strlen(rw.value);
        return std::max(lc + 2, std::min(valueCol, vl < cols ? cols - vl : (size_t)0));
    };
    auto clip = [&](Row& rw, bool isHead) {
        if (rw.label[0] == '') return;
        auto cut = [](char* sx, size_t lim) { if (strlen(sx) > lim) { if (lim >= 3) memcpy(sx + lim - 2, "..", 3); else sx[lim] = 0; } };
        const size_t tl = rw.tech[0] ? 1 + strlen(rw.tech) : 0;
        if (!isHead && rw.value[0]) {
            cut(rw.label, valueCol > tl + 4 ? valueCol - 2 - tl : 4);
            const size_t vs = valueStart(rw);
            cut(rw.value, vs < cols ? cols - vs : 0);
        } else cut(rw.label, cols - tl);
    };
    for (int i = 0; i < nb; ++i) clip(body[i], false);
    for (int i = 0; i < nt; ++i) clip(tail[i], false);
    // Unified panel + header + tab-bar + footer geometry matching DrawRematchHost pixel-for-pixel so LB/RB tab
    // switching never jumps width, height, padding, title band, tab bar position, divider, or footer styling.
    const float sc = lay.sc;
    const float cw = lay.cw, lineH = (osd::kGlyphH + 4.f) * sc, hdrLine = (osd::kGlyphH + 4.f) * sc, pad = lay.pad;
    const float w = lay.w, h = lay.h;
    const float x0 = lay.x0, y0 = lay.y0, tx = lay.tx;
    const bool subBar = HasSubTabs();
    const float titleH = hdrLine * (subBar ? 3.f : 2.f) + pad * 1.5f, hintH = hdrLine * 2.f + pad;
    const float bodyTop = y0 + titleH + pad * 0.5f, footerY = y0 + h - hintH;
    const int tailBodyN = nt >= 2 ? nt - 2 : nt;
    const int contentRows = std::max(6, (int)std::floor((footerY - bodyTop) / lineH));
    const int avail = std::max(3, contentRows - tailBodyN);
    int first = 0, shown = nb;
    ScrollWindow(nb, avail, selRow, first, shown, head);
    namespace ms = menu_style;
    const float fa = ms::OpenFade(t);
    ResetHits();
    g_panelX = x0; g_panelY = y0; g_panelW = w; g_panelH = h; g_panelRenderW = W; g_panelRenderH = H;
    if (g_pages.page == pModPage && modtabs::IsChartTab(g_modTab))
        modcharts::TickPresent(modtabs::ActiveChartPath(g_modTab), x0, w, (float)W, (float)H, fa);
    else
        modcharts::Hide(false);
    ms::Panel(x0, y0, w, h, sc, ms::kPanelBg, fa);
    ms::PanelBand(x0, y0, w, h, sc, sc, titleH - sc, sc, ms::Fade(ms::kTitleBg, fa));
    osd::DrawText(tx, y0 + pad, head.label, ms::Fade(ms::kTitleText, fa), sc);
    if (head.value[0]) osd::DrawText(x0 + w - pad - (float)strlen(head.value) * cw, y0 + pad, head.value, ms::Fade(head.vc, fa), sc);
    DrawTabBar(tx, y0 + pad + hdrLine, (int)cols, cw, hdrLine, sc, fa);
    if (subBar) DrawSubTabBar(tx, y0 + pad + hdrLine * 2.f, (int)cols, cw, hdrLine, sc, fa);
    ms::Divider(x0 + sc, y0 + titleH, w - 2.f * sc, sc, fa);
    int line = 0;
    auto drawRow = [&](const Row& rw, bool isHead) {
        DrawMenuRow(rw, isHead, line, x0, tx, bodyTop, w, pad, lineH, cw, sc, fa, keyMode, valueStart);
    };
    for (int i = 0; i < shown; ++i) drawRow(body[first + i], false);
    if (nb > shown) {  // matching 2 px scroll bar on right edge of body (mirrors DrawRematchHost)
        const float bodyH = lineH * (float)shown;
        const float sx = x0 + w - pad * 0.5f - sc;
        const float th = std::max(lineH, bodyH * (float)shown / (float)nb);
        osd::DrawRect(sx, bodyTop, 2.f * sc, bodyH, ms::Fade(ms::kTrack, fa));
        osd::DrawRect(sx, bodyTop + (bodyH - th) * (float)first / (float)(nb - shown), 2.f * sc, th, ms::Fade(ms::kAccent, fa));
    }
    line = std::max(shown, contentRows - tailBodyN);
    for (int i = 0; i < tailBodyN; ++i) drawRow(tail[i], false);
    if (nt >= 2) {  // darker footer band matching hostdraw::Hints (same height, vertical centring, and prompt order)
        ms::PanelBand(x0, y0, w, h, sc, h - hintH, hintH - sc, sc, ms::Fade(ms::kFooterBg, fa));
        const float hy = footerY + std::floor((hintH - sc - ms::BadgeH(sc) - hdrLine) * 0.5f);
        for (int i = 0; i < 2; ++i) {
            const Row& rw = tail[nt - 2 + i];
            const float fy = hy + (float)i * hdrLine;
            if (rw.label[0] == '\x01') DrawRowPrompts(rw, tx, fy, x0 + w - pad, hdrLine, cw, sc, fa);
            else if (rw.label[0]) osd::DrawText(tx, fy, rw.label, ms::Fade(rw.lc, fa), sc);
        }
    }
    if (g_mouseVisible && !rbox::g_on) DrawMouseCursor(g_mouseX, g_mouseY, sc, fa);
    return sc;
}

void Fail(const char* where, DWORD code) {
    InterlockedExchange(&g_disabled, 1);
    InterlockedExchange(&g_open, 0);
    SyncFreeze();
    MLOG("exception %08lX in %s - mod menu disabled for this session (the game and the fixes are unaffected)", code, where);
}

bool ParseHold(const wchar_t* s, uint32_t& mask, char* name, size_t nameLen) {
    mask = 0;
    name[0] = 0;
    if (!_wcsicmp(s, L"None") || !s[0]) return true;
    std::wstring all(s);
    size_t p = 0;
    while (p <= all.size()) {
        size_t e = all.find(L'+', p);
        if (e == std::wstring::npos) e = all.size();
        std::wstring tok = all.substr(p, e - p);
        while (!tok.empty() && tok.front() == L' ') tok.erase(tok.begin());
        while (!tok.empty() && tok.back() == L' ') tok.pop_back();
        struct B {
            const wchar_t* n;
            uint16_t bit;
            const char* show;
        };
        static const B kB[] = {{L"Start", XINPUT_GAMEPAD_START, "Start"}, {L"Menu", XINPUT_GAMEPAD_START, "Start"},
                               {L"Options", XINPUT_GAMEPAD_START, "Start"}, {L"Back", XINPUT_GAMEPAD_BACK, "View"},
                               {L"View", XINPUT_GAMEPAD_BACK, "View"},     {L"Select", XINPUT_GAMEPAD_BACK, "View"},
                               {L"L3", XINPUT_GAMEPAD_LEFT_THUMB, "L3"},   {L"R3", XINPUT_GAMEPAD_RIGHT_THUMB, "R3"},
                               {L"LB", XINPUT_GAMEPAD_LEFT_SHOULDER, "LB"}, {L"RB", XINPUT_GAMEPAD_RIGHT_SHOULDER, "RB"}};
        bool found = false;
        for (const B& b : kB)
            if (!_wcsicmp(tok.c_str(), b.n)) {
                if (!(mask & b.bit)) {
                    if (name[0]) strncat_s(name, nameLen, "+", _TRUNCATE);
                    strncat_s(name, nameLen, b.show, _TRUNCATE);
                }
                mask |= b.bit;
                found = true;
            }
        if (!found) return false;
        p = e + 1;
    }
    return mask != 0;
}
