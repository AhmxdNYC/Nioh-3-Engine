#include "../../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi
// ---- drawing --------------------------------------------------------------------------------------------------------------
constexpr int kBodyMax = 1024;  // lines of one page: every row a page can have (512 of other mods), and its titles
static_assert(kBodyMax >= secs::kBlockRowsMax + 384);
struct Row {
    char label[128];
    char tech[24];
    char value[96];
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
    if (secs::IsRow(id)) return secs::Stepper(id);
    if (id == kOffX || id == kOffY || id == kScale || id == kHint || id == kPos)
        return true;
    if (id >= kMenuDockRow && id <= kMenuPosYRow) return true;
    if (const setting_ui::Def* own = ConfigDef(id)) {
        const auto& d = *own;
        if (d.kind == setting_ui::Kind::Number) return true;
        return d.kind == setting_ui::Kind::Choice && !(d.choices && !strcmp(d.choices, "0|1"));
    }
    if (id >= kModItemFirst && id < kModItemFirst + kModItemMax) {
        const int r = id - kModItemFirst;
        if (g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size()) {
            const auto& t = modtabs::g_tabs[g_modTab];
            if (t.autoTab || t.chartTab) return modtabs::IsAutoStepper(g_modTab, r);
            if (r < (int)t.m.rows.size()) {
                return t.m.rows[r].type == n3m::kSlider || t.m.rows[r].type == n3m::kList || t.m.rows[r].type == n3m::kColor;
            }
        }
    }
    return false;
}

std::string GestureText() {
    std::string s;
    if (g_cfg.vk) s = g_cfg.keyName;
    if (g_cfg.holdMask) {
        if (!s.empty()) s += " / ";
        char b[96];
        if (g_cfg.gesture == 1) snprintf(b, sizeof(b), "%s x3", g_cfg.holdName);
        else if (g_cfg.holdMs > 0) snprintf(b, sizeof(b), "Hold %s %gs", g_cfg.holdName, g_cfg.holdMs / 1000.0);
        else snprintf(b, sizeof(b), "%s", g_cfg.holdName);
        s += b;
    }
    if (g_cfg.escDik) {
        if (!s.empty()) s += " / ";
        s += "Esc x3";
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
void PollUpdateHint(unsigned W, unsigned H, float x, float y, float w, float h) {
    HWND window = GetForegroundWindow(); DWORD pid = 0;
    if (!window || !GetWindowThreadProcessId(window, &pid) || pid != GetCurrentProcessId()) return;
    POINT p{}; RECT client{};
    if (!GetCursorPos(&p) || !ScreenToClient(window, &p) || !GetClientRect(window, &client) ||
        client.right <= 0 || client.bottom <= 0) return;
    TryUpdateHintClick(g_updateMouseEdge, true, p.x * (float)W / client.right,
        p.y * (float)H / client.bottom, x, y, w, h);
}
// last corner note drawn (render pixels): the overlay prompt's highlight points at it
float g_cornerX = 0, g_cornerY = 0, g_cornerW = 0, g_cornerH = 0, g_cornerSc = 1;
void DrawOverlayPrompt(unsigned W, unsigned H, ULONGLONG t);  // menu/overlayprompt.h
bool ReportTipOn();
float DrawReportTip(unsigned W, unsigned H);
// Top-right reminder with a single clickable, controller-friendly menu instruction.
float DrawCornerNote(unsigned W, unsigned H, const char* text, uint32_t color) {
    char update[2048]{};
    const bool hasUpdate = updatecheck::CopyNotice(update, sizeof(update));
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
        if (strncmp(update, "Game folder:", 12) != 0 && strncmp(update, "Nioh 3 is", 9) != 0)  // #330: the game-version note is not a link
            PollUpdateHint(W, H, x, y + pad + lineH, w, lineH);
    }
    return sc;
}

// the Rematch / Practice / Training page is a compact semi-transparent side panel docked right
// (58 columns, was 44; at most ~66% of the screen height), so the boss and the arena stay visible while toggling moves / summoning.
// The worker sends plain text rows; this only re-lays them out for display (no menu logic here): a title bar (page + status), rows
// with a selection bar, values right-aligned in one column (ON / OFF / RPT pills, slider bars for the known timed values, '>' for
// submenus), wrapped notes, then the selected row's explanation, the toast and a button-prompt line. Long pages scroll (scroll bar).
namespace hostui {
struct Item {
    char label[112], value[112], note[224];
    uint32_t c;
    uint32_t vc;  // the value's own color (pages v2 value_color, alpha set), 0 = the row's color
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
static void ParseSection(const char* text, Item& o) {  // section header row (not selectable)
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
    if (!strncmp(text, "-- ", 3)) {  // section header row (not selectable)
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
    // "left<TAB>right" = an explicit right column (Boss Rematch move rows: '1 : Anim 1.0s  1Hit3<TAB>Attack  [ON]')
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

// DrawRematchHost pieces (split)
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
    const uint32_t rows = HostListEnd();
    for (uint32_t i = first; i < rows && nItems < kHostRowsMax; ++i) {
        const auto& row = HostRow(i);
        hostui::Item& it = items[nItems];
        hostui::Parse(row.text, row.color | 0xFF000000u, row.selected != 0, it);
        it.vc = HostValueColor(i) ? HostValueColor(i) | 0xFF000000u : 0;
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
            if (n > 0 && n < kHostLinesMax) { push("", 0, 0, cDim, nItems); }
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
    // a value with its own color keeps it on the selected row too (EF's own pages: ON stays green; the label goes white)
    const uint32_t vc = it.vc ? it.vc : it.sel ? cWhite : it.c;
    const float vw = (float)strlen(it.value) * cw;
    if (it.slider >= 0) {
        osd::DrawText(rx - vw, ly, it.value, ms::Fade(vc, a), scale);
        ms::Slider(rx - vw - cw * 11.f, ly, cw * 10.f, line, it.slider, scale, a);
    } else if (it.value[0]) {
        uint32_t bg, fg;
        const float vx = rx - vw - (it.sel && it.adj ? cw * 2.f : cw * 0.5f);
        const char* mark = strrchr(it.value, ' ');  // "Attack  [ON]" = text + a trailing state pill
        if (ms::PillColors(it.value, bg, fg)) ms::Pill(vx, ly, it.value, bg, it.c == cDim ? cDim : fg, cw, line, scale, a);
        else if (mark && mark[1] == '[' && ms::PillColors(mark + 1, bg, fg)) {
            const int pre = (int)(mark - it.value);
            char head[112];
            snprintf(head, sizeof head, "%.*s", pre, it.value);
            hostui::Trim(head);
            osd::DrawText(vx, ly, head, ms::Fade(vc, a), scale);
            ms::Pill(vx + (float)(pre + 1) * cw, ly, mark + 1, bg, it.c == cDim ? cDim : fg, cw, line, scale, a);
        } else osd::DrawText(vx, ly, it.value, ms::Fade(it.vc ? it.vc : it.sel ? cYellow : vc, a), scale);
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
    int selIdxOf[kHostRowsMax] = {};
    int selCount = 0;
    g_mouseHostCurSelIdx = 0;
    hostclick::Rows(hostclick::g_hitRows);  // what a click on these rows means (look/host_click.h)
    hostclick::g_hitPage = look::PageKey();
    for (int j = 0; j < nItems && j < kHostRowsMax; ++j) {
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
        if (!it.section && !l.inl && l.item >= 0 && l.item < kHostRowsMax && selIdxOf[l.item] >= 0) {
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

// the selected row's explanation, then the toast in its colour
template <class Ln>
void Tail(const Ln* lines, int bodyN, int n, float y, float x, float width, float tx, float pad, float line, float cw,
          float scale, float a) {
    ms::Divider(x + pad, y, width - 2.f * pad, scale, a);
    y += pad * 0.5f;
    for (int i = bodyN; i < n; ++i, y += line) {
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
    const look::Place hp = look::HeightPlace();
    const float edge = look::Active() ? std::max(12.f, std::floor(24.f * (float)H / 1080.f)) : 12.f;  // free space around the panel
    L.h = std::min((float)H - 2.f * edge, ((float)std::clamp(*hp.v, hp.lo, hp.hi) / 100.f) * (float)H);
    const float minX = edge, maxX = std::max(edge, (float)W - L.w - edge), spanX = maxX - minX;
    const float baseX = g_cfg.panelDock == 1 ? minX : g_cfg.panelDock == 2 ? minX + spanX * 0.5f : maxX;
    L.x0 = std::floor(std::clamp(baseX + spanX * ((float)std::clamp(g_cfg.panelPosX, -100, 100) / 100.f), minX, maxX));
    const float minY = edge, maxY = std::max(edge, (float)H - L.h - edge), spanY = maxY - minY;
    L.y0 = std::floor(minY + spanY * ((float)std::clamp(*look::PosYPlace().v, 0, 100) / 100.f));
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
    static hostui::Item items[kHostRowsMax];
    static Ln lines[kHostLinesMax];
    int nItems = 0, n = 0, selFirst = -1, selLast = -1;
    auto push = [&](const char* t, size_t len, int col, uint32_t c, int item) {
        if (n >= kHostLinesMax) return;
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
        } while (*t && n < kHostLinesMax);
    };
    auto rightCols = [](const hostui::Item& it) {
        if (it.slider >= 0) return 12 + (int)strlen(it.value);
        if (it.value[0]) return (int)strlen(it.value) + (it.sel && it.adj ? 4 : 1);
        return it.sub ? 2 : 0;
    };
    hostdraw::Rows(push, wrap, rightCols, lines, items, first, n, nItems, selFirst, selLast, keyText, toggleKey, kCols);
    auto visual = [&](int from, int to) { int v = 0; for (int i = from; i < to; ++i) v += !lines[i].inl; return v; };
    const int bodyN = n, bodyV = visual(0, n);
    for (uint32_t i = HostListEnd() + 1; i < HostRowCount(); ++i) {  // the page's notes stay in view under the list
        const auto& row = HostRow(i);
        push(row.text, strcspn(row.text, "\t"), 0, row.color | 0xFF000000u, -1);
    }
    if (g_rematchView.footer[0]) {
        char what[sizeof g_rematchView.footer];
        const char* applies = pagelines::FooterApplies(g_rematchView.footer, what, sizeof what);
        if (what[0]) wrap(keyed(what, footKey, sizeof footKey), 0, kCols, kCols, cWhite, -1);
        if (applies[0]) wrap(keyed(applies, footKey, sizeof footKey), 0, kCols, kCols, cGray, -1);
    }
    if (g_rematchView.toast[0]) wrap(keyed(g_rematchView.toast, toastKey, sizeof toastKey), 0, kCols, kCols, g_rematchView.toastColor | 0xFF000000u, -1);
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
    // explanation of the selected row, then the toast in its colour
    float y = bodyTop + bodyH + pad * 0.5f;
    if (tailV) {
        hostdraw::Tail(lines, bodyN, n, y, x, width, tx, pad, line, cw, scale, a);
    }
    // button prompts in a darker footer band
    y = y0 + h - hintH;
    hostdraw::Hints(y, x, y0, width, h, hintH, tx, pad, line, cw, scale, a, tabHints);
    if (g_mouseVisible && !rbox::g_on) DrawMouseCursor(g_mouseX, g_mouseY, scale, a);
    return scale;
}

// #8902/#9133 "overlay" load_screen: the same 'Loading boss rematch' look for Nioh3Training's own transitions (Return to where I was),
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
    osd::DrawText(x,y,"Loading the boss fight",menu_style::kTitleText,scale);
    // Indeterminate activity, never a fabricated asset/time percentage.
    // Stage labels derive only from the coherent provider phase.
    const float travel=width*0.78f;
    const float cycle=(float)(Now()%1800)/900.0f;
    const float offset=travel*(cycle<=1.0f?cycle:2.0f-cycle);
    osd::DrawRect(x,y+52.0f,width,6.0f,menu_style::kTrack);
    osd::DrawRect(x+offset,y+52.0f,width*0.22f,6.0f,menu_style::kAccent);
    const char* stage=g_rematchView.coverPhase==1?"Preparing...":
        (g_rematchView.coverPhase==2?"Starting the boss fight...":"Entering boss arena...");
    osd::DrawText(x,y+64.0f,stage,cGray,scale);  // #65319: same scale as the title, or descenders are clipped
    osd::DrawText(x,(float)H-34.0f-(float)osd::kGlyphH*scale,"B / Escape: show game",cGray,scale);  // the returned scale, as above
    g_coverDrawnToken=g_coverToken.load();return scale;
}

#include "look/look_put.h"
// PutNavRows helpers (split #162031)
template <class P>
static __forceinline void PutHostedRow(P& put, Row (&body)[kBodyMax], int& nb, const int id) {
    char lab[64];
    snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", TabName(id));
    put(body, nb, kBodyMax, lab, "", "A: open", cWhite, cCyan, id == g_sel, false);
}
template <class P>
static __forceinline void PutPatchReleaseRow(P& put, Row (&body)[kBodyMax], int& nb, const int id) {
    const patchnotes::Release& rel = patchnotes::kReleases[id - kPatchRelFirst];
    char lab[64], val[48];
    snprintf(lab, sizeof lab, "%s%s  %s", id == g_sel ? "> " : "  ", rel.tag, rel.date);
    patchnotes::RowValue(rel, g_patchOwn, val, sizeof val);
    const bool mine = patchnotes::OwnCount(rel, g_patchOwn) > 0;
    put(body, nb, kBodyMax, lab, "", val, id == g_sel ? cWhite : cGray, mine ? cGold : rel.nReports ? cGreen : cDim, id == g_sel, false);
}
template <class P>
static __forceinline void PutPatchLineRow(P& put, Row (&body)[kBodyMax], int& nb, const int id) {
    static std::vector<patchnotes::Line> lines;
    if (id == kPatchLineFirst) lines = PatchLines();  // rows come in order: one build per drawn page
    const size_t k = (size_t)(id - kPatchLineFirst);
    const patchnotes::Line ln = k < lines.size() ? lines[k] : patchnotes::Line{"", 1, false};
    char lab[128];
    snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", ln.text.c_str());
    const uint32_t c = ln.kind == 2 ? (ln.own ? cGold : cGreen) : ln.kind == 3 ? (ln.own ? cYellow : cCyan) : ln.kind == 0 ? cCyan : cWhite;
    put(body, nb, kBodyMax, lab, "", "", c, cWhite, id == g_sel, false);
}
template <class P>
static bool PutNavRows(P& put, Row (&body)[kBodyMax], int& nb, int& selRow, const int id) {
    if (look::Put(put, body, nb, selRow, id)) return true;
    if (const int which = ResetRowOf(id); which >= 0) {
        if (id == g_sel) selRow = nb;
        char lab[64];
        snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", resetcalc::Text(which, N3RESET_LABEL));
        put(body, nb, kBodyMax, lab, "", resetcalc::Text(which, N3RESET_VALUE), cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (IsHostedRow(id)) {
        if (id == g_sel) selRow = nb;
        PutHostedRow(put, body, nb, id);
        return true;
    }
    if (id == kModsTabRow) {
        if (id == g_sel) selRow = nb;
        char lab[64], note[32];
        const int subN = modtabs::TabCount();
        if (subN > 0) snprintf(note, sizeof note, "A: open (%d)", subN);
        else snprintf(note, sizeof note, "A: open");
        snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", TabName(id));
        put(body, nb, kBodyMax, lab, "", note, cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (id >= kModTabFirst && id < kModTabFirst + kModTabMax) {
        const int ti = id - kModTabFirst;
        if (g_pages.page == pModsList && ti == 0)
            put(body, nb, kBodyMax, "Mod settings (A: open live)", "", "", cCyan, cWhite, false, false);
        if (id == g_sel) selRow = nb;
        const bool okTi = ti >= 0 && ti < (int)modtabs::g_tabs.size();
        const bool isAuto = okTi && modtabs::g_tabs[ti].autoTab;
        const bool isChart = okTi && modtabs::g_tabs[ti].chartTab;
        char lab[64];
        if (okTi && !modtabs::g_tabs[ti].subTitle.empty() && !modtabs::g_tabs[ti].group.empty())
            snprintf(lab, sizeof lab, "%s%s - %s", id == g_sel ? "> " : "  ", modtabs::g_tabs[ti].group.c_str(), TabName(id));
        else
            snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", TabName(id));
        put(body, nb, kBodyMax, lab, isChart ? "(charts)" : isAuto ? "(installed mod)" : "", "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (IsCardRow(id)) {
        const int i = id - kModsCardFirst;
        if (!i || strcmp(modtabs::GroupOf(i), modtabs::GroupOf(i - 1))) put(body, nb, kBodyMax, modtabs::GroupOf(i), "", "", cCyan, cWhite, false, false);
        if (id == g_sel) selRow = nb;
        char lab[64];
        const bool on = modtabs::CardOn(i);
        snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", modtabs::g_mods[i].card.c_str());
        put(body, nb, kBodyMax, lab, "", on ? "[ON]" : "[OFF]", id == g_sel ? cWhite : cGray, on ? cGreen : cDim, id == g_sel, false);
        return true;
    }
    if (id >= kModsOnFirst && id < kModsOnFirst + kModsOnMax) {
        const int i = id - kModsOnFirst;
        const char* grp = modtabs::GroupOf(i);
        const char* prevGrp = i > 0 ? modtabs::GroupOf(i - 1) : nullptr;
        if (modtabs::CardOf(i).empty() && grp && grp[0] && (!prevGrp || strcmp(grp, prevGrp) != 0)) {
            char hdr[80];
            snprintf(hdr, sizeof hdr, "%s", grp);
            put(body, nb, kBodyMax, hdr, "", "", cCyan, cWhite, false, false);
        }
        if (id == g_sel) selRow = nb;
        const bool on = i < (int)modtabs::g_on.size() ? modtabs::g_on[i] != 0 : true;
        const bool notLoaded = LiveNotLoaded(i);  // a mod with a live switch that did not load this session
        char lab[64], val[48];
        snprintf(lab, sizeof lab, "%s%s%s", id == g_sel ? "> " : "  ", modtabs::CardOf(i).empty() ? "" : "  ", modtabs::Disp(i));
        const std::string needOff = on && !notLoaded ? modtabs::NeedOff(i) : std::string();  // report #304 UX
        if (notLoaded) snprintf(val, sizeof val, "%s", on ? "[ON] not loaded" : "not loaded");
        else if (!needOff.empty()) snprintf(val, sizeof val, "[ON] needs %s", needOff.c_str());
        else snprintf(val, sizeof val, "%s", on ? "[ON]" : "[OFF]");
        // 2.0.28: EngineFix's row shows the running build (MOD_VERSION), never its manifest.ini Version (was a stale 1.9.33)
        const bool selfRow = n3m::Lower(modtabs::g_names[i]) == "enginefix" && g_host.version && g_host.version[0];
        put(body, nb, kBodyMax, lab, selfRow ? g_host.version : i < (int)modtabs::g_vers.size() ? modtabs::g_vers[i].c_str() : "", val,
            id == g_sel ? cWhite : cGray, notLoaded ? cDim : !needOff.empty() ? cGold : on ? cGreen : cDim, id == g_sel, false);
        return true;
    }
    if (id >= kModItemFirst && id < kModItemFirst + kModItemMax) {
        const int r = id - kModItemFirst;
        const bool okTab = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() && r < (int)modtabs::g_tabs[g_modTab].m.rows.size();
        if (okTab && modtabs::IsAutoHeader(g_modTab, r)) {
            put(body, nb, kBodyMax, modtabs::g_tabs[g_modTab].m.rows[r].label.c_str(), "", "", cCyan, cWhite, false, false);
            return true;
        }
        // report #304 UX: the mod (or a mod it Requires=) is not running: say so once, and grey every row (no green [ON])
        const std::string& ln = okTab ? modtabs::g_tabs[g_modTab].loadNote : std::string();
        if (r == 0 && !ln.empty()) put(body, nb, kBodyMax, ln.c_str(), "", "", cGold, cGold, false, false);
        if (id == g_sel) selRow = nb;
        char lab[64], val[96];
        if (r == 0) modtabs::Follow(g_modTab, Now());
        snprintf(lab, sizeof lab, "%s%s%s", id == g_sel ? "> " : "  ", colorrow::IsSlider(id) ? "  " : "", okTab ? modtabs::g_tabs[g_modTab].m.rows[r].label.c_str() : "?");
        modtabs::ValueText(g_modTab, r, val, sizeof val);
        if (modtabs::TextyRow(g_modTab, r) && !look::Showing() && strlen(val) > 26) {  // the text menu has one narrow line: the code, or the start
            const char* gap = strstr(val, "  ");
            if (gap && gap - val <= 26) val[gap - val] = 0;
            else memcpy(val + 23, "...", 4);
        }
        const bool off = modtabs::RowOff(g_modTab, r);  // OffWhile=
        const std::string lacks = modtabs::Lacks(g_modTab, r);  // When=: it does nothing now
        const bool dim = !ln.empty() || off || !lacks.empty();
        const uint32_t vc = dim ? cDim : !strcmp(val, "[VIEWING]") ? cGold : !strcmp(val, "[ON]") ? cGreen : !strcmp(val, "[OFF]") ? cDim : cCyan;
        put(body, nb, kBodyMax, lab, !ln.empty() ? "(not loaded)" : lacks.empty() ? "" : "(not used)", val, dim ? cDim : cWhite, dim ? vc : colorrow::TextColor(id, vc), id == g_sel, false);
        return true;
    }
    if (id == kModPageRow) {  // the manifest tab's own page (its mod's Page Provider)
        const N3PageProvider* p = ModTabProvider(g_modTab);
        char lab[96];
        if (id == g_sel) selRow = nb;
        snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", p && p->title ? p->title : "More");
        put(body, nb, kBodyMax, lab, "", "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (const int m = modehome::IndexIn(id, kModeFirst); m >= 0) {
        if (id == g_sel) selRow = nb;
        char lab[64];
        const bool open = modehome::Of(m) == modehome::kOpen;
        snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", modehome::kModes[m].name);
        put(body, nb, kBodyMax, lab, "", modehome::ValueText(m), open ? cWhite : cDim, open ? cCyan : cDim, id == g_sel, false);
        return true;
    }
    if (const int m = modehome::IndexIn(id, kModeSwitchFirst); m >= 0) {
        if (g_modeSwitchHead) put(body, nb, kBodyMax, "Modes on or off", "", "", cCyan, cWhite, false, false);
        g_modeSwitchHead = false;
        if (id == g_sel) selRow = nb;
        char lab[64], val[48];
        const bool on = modehome::SwitchOn(m);
        snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", modehome::kModes[m].name);
        snprintf(val, sizeof val, "%s%s", on ? "[ON]" : "[OFF]", modehome::NeedsRestart(m) ? "  * restart the game to apply" : "");
        put(body, nb, kBodyMax, lab, "", val, id == g_sel ? cWhite : cGray, on ? cGreen : cDim, id == g_sel, false);
        return true;
    }
    if (id == kMenuLayoutTabRow) {
        if (id == g_sel) selRow = nb;
        put(body, nb, kBodyMax, id == g_sel ? "> Mod Menu" : "  Mod Menu", "", "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if ((id >= kTabOrderRowFirst && id < kTabOrderRowFirst + kTabOrderRowMax) || id == kTabOrderResetRow) {
        if (id == kTabOrderRowFirst) put(body, nb, kBodyMax, "Top tabs (order & visibility)", "", "", cCyan, cWhite, false, false);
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
        put(body, nb, kBodyMax, lab, "", val, id == g_sel ? cWhite : cGray, vc, id == g_sel, false);
        return true;
    }
    if (id >= kMenuDockRow && id <= kMenuResetRow) {
        if (id == kMenuDockRow) put(body, nb, kBodyMax, "Layout & Position", "", "", cCyan, cWhite, false, false);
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
            snprintf(val, sizeof val, "< %d%% >", *look::HeightPlace().v);
            vc = *look::HeightPlace().v == look::HeightPlace().def ? cGray : cYellow;
        } else if (id == kMenuPosXRow) {
            lab = "Move left / right";
            if (!g_cfg.panelPosX) snprintf(val, sizeof val, "< 0%% (docked) >");
            else snprintf(val, sizeof val, "< %+d%% >", g_cfg.panelPosX);
            vc = g_cfg.panelPosX == 0 ? cGray : cYellow;
        } else if (id == kMenuPosYRow) {
            lab = "Move up / down";
            const look::Place p = look::PosYPlace();
            if (!*p.v) snprintf(val, sizeof val, "< 0%% (top) >");
            else if (*p.v == 50) snprintf(val, sizeof val, "< 50%% (center) >");
            else if (*p.v == 100) snprintf(val, sizeof val, "< 100%% (bottom) >");
            else snprintf(val, sizeof val, "< %d%% >", *p.v);
            vc = *p.v == p.def ? cGray : cYellow;
        } else {
            lab = "Reset menu layout";
            snprintf(val, sizeof val, "A: reset");
            vc = cCyan;
        }
        char rowLab[64];
        snprintf(rowLab, sizeof rowLab, "%s%s", id == g_sel ? "> " : "  ", lab);
        put(body, nb, kBodyMax, rowLab, "", val, id == g_sel ? cWhite : cGray, vc, id == g_sel, false);
        return true;
    }
    if (id == kReportTabRow) {
        if (id == g_sel) selRow = nb;
        put(body, nb, kBodyMax, id == g_sel ? "> Report & Support" : "  Report & Support", "", "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (id == kHotkeysTabRow) {
        if (id == g_sel) selRow = nb;
        if (g_pages.page == pHotkeys)
            put(body, nb, kBodyMax, id == g_sel ? "> No active hotkeys found" : "  No active hotkeys found", "", "A: refresh", cGray, cDim, id == g_sel, false);
        else
            put(body, nb, kBodyMax, id == g_sel ? "> Active Hotkeys" : "  Active Hotkeys", "", "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (id >= kHotkeyRowFirst && id < kHotkeyRowFirst + kHotkeyRowMax) {
        const int idx = id - kHotkeyRowFirst;
        if (idx >= 0 && idx < hotkeys::Count()) {
            const auto& e = hotkeys::g_entries[idx];
            if (idx == 0 || hotkeys::g_entries[idx - 1].mod != e.mod)
                put(body, nb, kBodyMax, e.mod.c_str(), "", "", cCyan, cWhite, false, false);
            if (id == g_sel) selRow = nb;
            char lab[96];
            snprintf(lab, sizeof lab, "%s%s", id == g_sel ? "> " : "  ", e.action.c_str());
            put(body, nb, kBodyMax, lab, e.conflict ? "(conflict)" : "", e.key.c_str(),
                id == g_sel ? cWhite : cGray, e.conflict ? cOrange : cYellow, id == g_sel, false);
        }
        return true;
    }
    if (id == kPatchNotesRow) {
        if (id == g_sel) selRow = nb;
        put(body, nb, kBodyMax, id == g_sel ? "> Patch notes" : "  Patch notes", "", patchnotes::kReleaseN ? patchnotes::kReleases[0].tag : "",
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
static bool PutAppRows(P& put, Row (&body)[kBodyMax], int& nb, int& selRow, const int id) {
    if (id == kUpdatePageRow) {
        if (g_pages.page == pReportTab) put(body, nb, kBodyMax, "Updates & Maintenance", "", "", cCyan, cWhite, false, false);
        if (id == g_sel) selRow = nb;
        put(body, nb, kBodyMax, id == g_sel ? "> Update + Page" : "  Update + Page", "",
            "A: open", cWhite, cCyan, id == g_sel, false);
        return true;
    }
    if (id == kReverseModsRow) {
        if (id == g_sel) selRow = nb;
        const bool off = reversemods::IsOff(g_reverseDir.empty() ? reversemods::GameDir() : g_reverseDir);
        const bool armed = g_reverseConfirmAt && Now() - g_reverseConfirmAt <= 5000;
        put(body, nb, kBodyMax, id == g_sel ? "> Reverse Mods" : "  Reverse Mods", off ? "OFF next start" : "",
            armed ? "A again: confirm" : off ? "A: put back" : "A: turn off", cWhite, armed ? cYellow : cCyan, id == g_sel, false);
        return true;
    }
    if (id == kReportRow) {
        if (g_pages.page == pReportTab) put(body, nb, kBodyMax, "Feedback & Reports", "", "", cCyan, cWhite, false, false);
        if (id == g_sel) selRow = nb;
        const bool rep = g_pages.page == pReportTab;
        const char* lab = rep ? (id == g_sel ? "> Report a problem" : "  Report a problem")
            : (id == g_sel ? "> Report" : "  Report");
        put(body, nb, kBodyMax, lab, "",
            "A: report",
            id == g_sel ? cWhite : cGray, cCyan, id == g_sel, false);
        return true;
    }
    return false;
}

template <class P>
static bool PutPrefRows(P& put, Row (&body)[kBodyMax], int& nb, int& selRow, const int id) {
    if (id == kShareDataRow) {
        if (id == g_sel) selRow = nb;
        const bool on = reports::ShareData(), here = reports::Ready();
        put(body, nb, kBodyMax, id == g_sel ? "> Share data" : "  Share data", "", !here ? "needs Reports" : on ? "ON" : "OFF (default)",
            id == g_sel ? cWhite : cGray, on ? cGreen : cGray, id == g_sel, false);
        return true;
    }
    return false;
}

template <class P>
static bool PutToggleRows(P& put, Row (&body)[kBodyMax], int& nb, int& selRow, const int id) {
    if (PutAppRows(put, body, nb, selRow, id)) return true;
    return PutPrefRows(put, body, nb, selRow, id);
}

template <class P>
static bool PutConfigRows(P& put, Row (&body)[kBodyMax], int& nb, int& selRow, const int id) {
    if (const int index = ConfigIndex(id); index >= 0) {
        const auto& d = kConfigSettings[index];
        const auto& v = g_configValues.values[(size_t)index];
        char lab[128], text[128];
        snprintf(lab, sizeof(lab), "%s%s%s", id == g_sel ? "> " : "  ", colorrow::IsSlider(id) ? "  " : "", d.label);
        // #13296: value only (ON / OFF pill for switches); how it applies is in the explanation below the list
        // #106442: Auto button style shows what it resolved to, e.g. "Auto (Xbox)", so the player can tell Auto from a pinned Xbox
        char shown[64];
        if (!strcmp(d.key, "ButtonStyle") && !_stricmp(v.text.c_str(), "Auto"))
            snprintf(shown, sizeof(shown), "Auto (%s)", StyleName(menu_style::g_btnStyle));
        else snprintf(shown, sizeof(shown), "%.48s", setting_ui::Shown(d, v.text));
        snprintf(text, sizeof(text), "%s%s", shown, d.kind == setting_ui::Kind::Manual ? "  (ini only)"
            : v.changed ? (d.apply == setting_ui::Apply::NextLaunch ? "  * restart to apply" : "  * changed") : "");
        if (id == g_sel) selRow = nb;
        put(body, nb, kBodyMax, lab, "", text, id == g_sel ? cWhite : cGray,
            d.kind == setting_ui::Kind::Manual ? cDim : colorrow::TextColor(id, v.changed ? cYellow : cGray), id == g_sel, false);
        return true;
    }
    if (id >= kCount) {
        char lab[128];
        snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", id == kBackRow ? "Back" : PageName(id - kPageRow));
        if (id == g_sel) selRow = nb;
        put(body, nb, kBodyMax, lab, "", id == kBackRow ? "B" : "A: open", id == g_sel ? cWhite : cGray, cCyan, id == g_sel, false);
        return true;
    }
    return false;
}

template <class P>
static bool PutMeterSettingRows(P& put, Row (&body)[kBodyMax], int& nb, int& selRow, const int id) {
    return PutConfigRows(put, body, nb, selRow, id);
}

static const char* RootGroupHeader(int id) {
    if (id == kReportRow || id == kShareDataRow) return nullptr;
    if (id == kPageRow + pDisplay) return "Mod Menu";
    if (id == kPageRow + pSettings) return "Nioh 3 Engine Fix";
    if (id == kCamKiTabRow) return "QoL & Visuals";
    if (id == kRematchRow || id == kPracticeRow || id == kPlayerRow || id == kBossRushRow) return "Bosses & Training";
    if (id == kSoulCoresRow || id == kCarnageRow) return "Combat & Gameplay";
    if (id >= kModTabFirst && id < kModTabFirst + kModTabMax) return modtabs::TabGroupName(id - kModTabFirst);
    if (id == kModsTabRow || id == kSavesTabRow || id == kMenuLayoutTabRow || id == kReportTabRow || id == kHotkeysTabRow || id == kUpdatePageRow ||
        id == kPatchNotesRow || id == kReverseModsRow) return "Tools & Menu";
    return nullptr;
}

template <class P>
static void FillBody(P& put, Row (&body)[kBodyMax], int& nb, int& selRow) {
    const char* pending = nullptr;
    const char* prevRootGrp = nullptr;
    const char* prevHdr = nullptr;  // the last group header drawn (page sections reuse it: no repeat over their first row)
    int pageRows[kMenuRowCap];
    const int pageN = PageRows(pageRows, false);
    g_modeSwitchHead = true;
    // an anchored page-section row stands in for an EngineFix row: the kOrder group header logic sees that row (menu/sections.h)
    auto hostOf = [](int x) { const int h = secs::HostId(x); return h >= 0 ? h : x; };
    const bool listed = optpage::Of(g_pages.page).n != 0;  // a page with headings of its own (menu/optimize_rows.h)
    auto orderHeader = [&](int oi) {
        if (listed) return;
        if (!((!g_cfg.layout && g_pages.page != pRoot) || g_pages.page == pAll)) return;
        // Recover the preceding section even when its first row is hidden.
        pending = nullptr;
        for (int p = OrderPos(hostOf(pageRows[oi])); p >= 0; --p)
            if (kOrder[p].section) { pending = kOrder[p].section; break; }
        if (oi && hostOf(pageRows[oi - 1]) < kCount) {
            const char* prev = nullptr;
            for (int p = OrderPos(hostOf(pageRows[oi - 1])); p >= 0; --p)
                if (kOrder[p].section) { prev = kOrder[p].section; break; }
            if (prev == pending) pending = nullptr;
        }
    };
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
                put(body, nb, kBodyMax, grp, "", "", cCyan, cWhite, false, false);
                prevRootGrp = grp;
            }
        }
        if (const char* g = listed ? optpage::GroupOf(g_pages.page, hostOf(id)) : nullptr; g && g[0] && (!prevHdr || strcmp(prevHdr, g))) {
            put(body, nb, kBodyMax, g, "", "", cCyan, cWhite, false, false);
            prevHdr = g;
        }
        if (const N3SectionRow* sr = secs::RowOf(id)) {  // a page section's row (menu/sections.h): header + row, the owner's texts
            int slot = -1, idx = -1;
            seccalc::Decode(kSectionRowFirst, id, slot, idx);
            if (secs::HostId(id) >= 0) {  // anchored: the header of the EngineFix row it stands in for, exactly as before
                if (secs::HostId(id) < kCount) orderHeader(oi);  // a kOrder row had a group header; a catalog row never did
                if (pending) {
                    put(body, nb, kBodyMax, pending, "", "", cCyan, cWhite, false, false);
                    prevHdr = pending;
                    pending = nullptr;
                }
            } else if (seccalc::HeaderAbove(secs::g_cache[slot], (uint32_t)idx, idx ? nullptr : prevHdr)) {
                put(body, nb, kBodyMax, sr->header, "", "", cCyan, cWhite, false, false);
                prevHdr = sr->header;
            }
            char lab[96];
            snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", sr->label);
            if (id == g_sel) selRow = nb;
            const bool dim = (sr->flags & N3SEC_ROW_DIM) != 0;
            put(body, nb, kBodyMax, lab, sr->tech, sr->value, id == g_sel ? cWhite : sr->label_color ? 0xFF000000u | sr->label_color : dim ? cDim : cGray,
                sr->value_color ? 0xFF000000u | sr->value_color : dim ? cDim : cGray, id == g_sel, false);  // COLORREF + alpha
            tagId();
            continue;
        }
        if (PutNavRows(put, body, nb, selRow, id)) { tagId(); continue; }
        if (PutToggleRows(put, body, nb, selRow, id)) { tagId(); continue; }
        if (PutMeterSettingRows(put, body, nb, selRow, id)) { tagId(); continue; }
        orderHeader(oi);
        if (pending) {
            put(body, nb, kBodyMax, pending, "", "", cCyan, cWhite, false, false);
            prevHdr = pending;
            pending = nullptr;
        }
        char v[64];
        uint32_t vc;
        Value(id, v, sizeof(v), vc);
        char lab[96];
        const char* plain = kItems[id].plain;
        snprintf(lab, sizeof(lab), "%s%s", id == g_sel ? "> " : "  ", plain);
        if (id == g_sel) selRow = nb;
        const bool avail = Available(id) || id >= kSave;
        put(body, nb, kBodyMax, lab, kItems[id].tech, v, id == g_sel ? cWhite : (avail ? cGray : cDim), vc, id == g_sel, false);
        tagId();
    }
}

static bool ExplainNavRows(char (&what)[320], char (&effect)[320]) {
    if (look::Explain(g_sel, what, effect) || modehome::Explain(g_sel, what, effect)) return true;
    if (const int which = ResetRowOf(g_sel); which >= 0) {
        snprintf(what, sizeof(what), "%s", resetcalc::Text(which, N3RESET_HELP));
        snprintf(effect, sizeof(effect), "%s", DefaultsNote("A few settings work only after a restart."));
    } else if (g_sel == kRematchRow) {
        snprintf(what, sizeof(what), "One boss: fight a cleared boss in its own arena, or start at its shrine. Fight options are the same in every boss mode.");
        snprintf(effect, sizeof(effect), "Fights in the arena use your death and loot rules. A start at the shrine keeps normal rewards. Solo only.");
    } else if (g_sel == kPlayerRow) {
        snprintf(what, sizeof(what), "Player settings: infinite health, player stats, Beyond Infinity timing and controller features.");
        snprintf(effect, sizeof(effect), "Opens independently of Training. Each option states where it applies.");
    } else if (g_sel == kSoulCoresRow) {
        snprintf(what, sizeof(what), "Soul Cores: transformations ON/OFF, per-core switches, equip core, overlay & look, tuning and crouch cancel trainer.");
        snprintf(effect, sizeof(effect), "Applies live and saves automatically. Dedicated tab for Nioh3SoulCores.");
    } else if (g_sel == kHudLayoutTabRow) {
        snprintf(what, sizeof(what), "HUD layout: where every HUD part and meter is, how big, and on or off, as one code to copy. Or paste one, see what it changes, and undo it.");
        snprintf(effect, sizeof(effect), "Places are relative to the screen, so a layout fits another resolution. The game's own HUD is not in it.");
    } else if (g_sel == kFrameMeterTabRow) {
        snprintf(what, sizeof(what), "Frame meter: the meter, Ki window, player and i-frame lanes, readout and every colour-key group.");
        snprintf(effect, sizeof(effect), "Drawn by the Frame Meter mod. Saved in Nioh3FrameMeter.ini.");
    } else if (g_sel == kColorFiltersTabRow) {  // audit #7: the [Look] rows are Nioh3ColorFilters' own page
        snprintf(what, sizeof(what), "Color filter: preset looks, saturation, contrast, brightness, warmth and sharpening.");
        snprintf(effect, sizeof(effect), "Drawn by the Color Filters mod. Saved in Nioh3ColorFilters.ini.");
    } else if (g_sel == kCamKiTabRow) {  // audit #6: Camera Customization is CamKi's own page
        snprintf(what, sizeof(what), "Camera settings: position, distance, lens, lock-on strength, rotate, tilt, camera effects, and return to the native camera.");
        snprintf(effect, sizeof(effect), "Drawn by the Camera Customization mod. Saved in Nioh3CamKiProbe.ini.");
    } else if (g_sel == kCarnageRow) {
        snprintf(what, sizeof(what), "Carnage Select: start Battlefield of Carnage at any floor (Depths 21-100 too), at a Commander or at the Floor Boss. By Zack7214.");
        snprintf(effect, sizeof(effect), "Needs DLC2. Offline, outside fights. Drawn by the Carnage Select mod. Saved in Nioh3Carnage.ini.");
    } else if (g_sel == kSavesTabRow) {
        snprintf(what, sizeof(what), "Saves: named copies and backups of your save data, and switching between them.");
        snprintf(effect, sizeof(effect), "Only at the title screen. Drawn by the Saves mod.");
    } else if (g_sel == kBossRushRow) {
        snprintf(what, sizeof(what), "Boss Rush: fight one boss in its own arena, or a run of bosses back to back - Main story, DLC bosses, a short Gauntlet or your own list.");
        snprintf(effect, sizeof(effect), "One boss and A run each keep their own difficulty. Records and the HUD are for both. Solo only.");
    } else if (g_sel == kPracticeRow) {
        snprintf(what, sizeof(what), "Boss Practice: choose a location, add bosses, and control their moves. Shared player and boss stats also affect Boss Rush.");
        snprintf(effect, sizeof(effect), "Boss Practice retries in place when you die. Return to where I was ends the session. Frame meter: HUD & Meters. Saved games: the Saves tab at the title screen.");
    } else return false;
    return true;
}

static bool ExplainInfoRows(char (&what)[320], char (&effect)[320]) {
    if (g_sel == kMenuLayoutTabRow) {
        snprintf(what, sizeof(what), "Mod Menu: move the menu to the left, center, or right, adjust width (tabs shown), height, text size, and button icons.");
        snprintf(effect, sizeof(effect), "Applies live on every tab (including Bosses, Training, and installed mods). Saved when you close the menu.");
    } else if (g_sel == kMenuDockRow) {
        snprintf(what, sizeof(what), "Dock the mod menu to the Right, Left, or Center of the screen. Left/Right or A switches live.");
        snprintf(effect, sizeof(effect), "Applies immediately across all tabs. Resets manual horizontal nudge to 0%%. Saved on close.");
    } else if (g_sel == kMenuWidthRow) {
        snprintf(what, sizeof(what), "Adjust how wide the mod menu is (58 to 104 columns). %s", look::Active() ? "A wider panel has more room for names and values." : "Wider panels show more tabs at once on the top bar.");
        snprintf(effect, sizeof(effect), "Default 84 cols%s. Left/Right resizes live; A resets to 84 cols. Extends inward from the docked edge.", look::Active() ? "" : " (~8 tabs)");
    } else if (g_sel == kMenuHeightRow) {
        snprintf(what, sizeof(what), "Adjust the height of the mod menu panel as a percentage of screen height (50%% to %d%%).", look::HeightPlace().hi);
        snprintf(effect, sizeof(effect), "Default %d%%. Left/Right resizes live; A resets to %d%%. Saved on close.", look::HeightPlace().def, look::HeightPlace().def);
    } else if (g_sel == kMenuPosXRow) {
        snprintf(what, sizeof(what), "Slide the mod menu smoothly left or right anywhere across the screen (-100%% to +100%%).");
        snprintf(effect, sizeof(effect), "Applies live across all tabs. A returns to 0%% (docked edge). Clamped so it never goes off-screen.");
    } else if (g_sel == kMenuPosYRow) {
        snprintf(what, sizeof(what), "Slide the mod menu smoothly up or down from the top (0%%) to center (50%%) or bottom (100%%).");
        snprintf(effect, sizeof(effect), "Applies live across all tabs. A returns to %s. Saved on close.", look::Active() ? "50% (center)" : "0% (top)");
    } else if (g_sel == kMenuResetRow) {
        snprintf(what, sizeof(what), "Restore default mod menu layout: Right dock, 84 cols, %d%% height, %s, auto text size.", look::HeightPlace().def, look::Active() ? "centered" : "top edge");
        snprintf(effect, sizeof(effect), "Applies immediately. Saved when you close the menu.");
    } else if (g_sel >= kTabOrderRowFirst && g_sel < kTabOrderRowFirst + kTabOrderRowMax) {
        snprintf(what, sizeof(what), "Top tab order: Left / Right moves this tab earlier or later in the tab list. A hides or shows it (Menu always stays, it holds this setting).");
        snprintf(effect, sizeof(effect), "Applies live to the LB / RB order; hidden tabs are skipped. Saved when you close the menu ([Menu] TabOrder / TabHidden).");
    } else if (g_sel == kTabOrderResetRow) {
        snprintf(what, sizeof(what), "Restore the default top tab order and show every tab again.");
        snprintf(effect, sizeof(effect), "Applies immediately. Saved when you close the menu.");
    } else if (g_sel == kReportTabRow) {
        snprintf(what, sizeof(what), "Report & Support: send a bug report, toggle Share data, check for updates, or temporarily disable mods.");
        snprintf(effect, sizeof(effect), "A / Enter opens this page.");
    } else if (g_sel == kHotkeysTabRow) {
        snprintf(what, sizeof(what), "Active Hotkeys: view every currently enabled hotkey across your active mods and which mod owns it.");
        snprintf(effect, sizeof(effect), "Rebind, resolve conflicts, or disable hotkeys in Nioh 3 Mod Forge -> Keybinds.");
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
    } else if (g_sel == kModsTabRow) {
        snprintf(what, sizeof(what), "Turn each mod on or off. Mods with a manifest.ini in their Mods folder are listed too.");
        snprintf(effect, sizeof(effect), "Saved to [Mods] in Nioh3Engine.ini. Applies at the next game start.");
    } else if (g_sel >= kModTabFirst && g_sel < kModTabFirst + kModTabMax) {
        const int ti = g_sel - kModTabFirst;
        const bool okTi = ti < (int)modtabs::g_tabs.size();
        const bool au = okTi && modtabs::g_tabs[ti].autoTab;
        const bool ch = okTi && modtabs::g_tabs[ti].chartTab;
        if (ch) snprintf(what, sizeof(what), "Auto-discovered PNG reference charts from this mod's folder (%zu image%s).", modtabs::g_tabs[ti].chartPaths.size(), modtabs::g_tabs[ti].chartPaths.size() == 1 ? "" : "s");
        else if (au) snprintf(what, sizeof(what), "Settings read from this mod's own file %s (nothing of theirs is changed but the values you set).", modtabs::g_tabs[ti].m.ini.c_str());
        else snprintf(what, sizeof(what), "Settings from this mod's manifest.ini.");
        snprintf(effect, sizeof(effect), "%s", ch ? "Renders crisp PNG charts beside the menu with zoom and scroll." : "Rename the tab in the launcher ([MenuNames] in Nioh3Engine.ini).");
    } else if (IsCardRow(g_sel)) {
        const int mi = g_sel - kModsCardFirst;
        std::string all;
        for (int k : modtabs::CardOf(mi)) all += (all.empty() ? "" : ", ") + std::string(modtabs::Disp(k));
        snprintf(what, sizeof(what), "Turns all of %s on or off: %s. Each has its own switch below while this is on.", modtabs::g_mods[mi].card.c_str(), all.c_str());
        snprintf(effect, sizeof(effect), "%s", modtabs::g_note[0] ? modtabs::g_note : "Some of them need a game restart; the line here says which.");
    } else if (g_sel >= kModsOnFirst && g_sel < kModsOnFirst + kModsOnMax) {
        snprintf(what, sizeof(what), "A flips, Right = on, Left = off.");
        const int mi = g_sel - kModsOnFirst;
        snprintf(effect, sizeof(effect), "%s", modtabs::g_note[0] ? modtabs::g_note
            : LiveNotLoaded(mi) ? "Not loaded: turn it on in Mod Forge (or here) and restart the game."
            : LiveModRow(mi) ? "Applies now, no restart needed (same switch as Mod Forge)."
            : "Restart the game to load or unload a mod.");
    } else if (g_sel >= kModItemFirst && g_sel < kModItemFirst + kModItemMax) {
        const int r = g_sel - kModItemFirst;
        const bool ok = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() && r < (int)modtabs::g_tabs[g_modTab].m.rows.size();
        const std::string help = ok ? modtabs::g_tabs[g_modTab].m.rows[r].help : std::string();
        const bool au = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() && modtabs::g_tabs[g_modTab].autoTab;
        const bool ch = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() && modtabs::g_tabs[g_modTab].chartTab;
        snprintf(what, sizeof(what), "%s", help.empty() ? "Left / Right change it, A sets the default." : help.c_str());
        const std::string offWhy = modtabs::RowOff(g_modTab, r) ? modtabs::OffText(modtabs::g_tabs[g_modTab], modtabs::g_tabs[g_modTab].m.rows[r]) : std::string();
        const std::string& ln = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() ? modtabs::g_tabs[g_modTab].loadNote : std::string();
        const std::string lacks = modtabs::Lacks(g_modTab, r);
        const n3m::Row* const texty = modtabs::TextyRow(g_modTab, r);
        const std::string unused = lacks.empty() ? "" : "Not used now. It needs " + lacks + ".";
        snprintf(effect, sizeof(effect), "%s", !offWhy.empty() ? offWhy.c_str() : modtabs::g_note[0] ? modtabs::g_note : !ln.empty() ? ln.c_str() : !unused.empty() ? unused.c_str() : ch ? "Left / Right changes chart, zoom, scroll, or placement." : au ? "Left / Right change it, A flips a toggle. Saved into the mod's own file at once." : colorrow::IsColor(g_sel) ? colorrow::Open(g_sel) ? "Left / Right picks a colour, A closes the sliders. Saved at once." : "Left / Right picks a colour, A opens hue, saturation and brightness. Saved at once." : texty ? texty->type == n3m::kText ? "A opens a box to type in. Saved at once." : "A copies it." : "Left / Right change it, A sets the default. Saved at once.");
    } else if (g_sel == kModPageRow) {
        const N3PageProvider* p = ModTabProvider(g_modTab);
        snprintf(what, sizeof(what), "A: open %s. The mod draws this page itself.", p && p->title ? p->title : "this page");
        snprintf(effect, sizeof(effect), "%s", modtabs::g_note[0] ? modtabs::g_note : "Saved by the mod itself at once.");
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
        snprintf(what, sizeof(what), "%s", !reports::Ready() ? reports::kMissing : reports::ShareData() ? g_reportNote : "Sending needs 'Share data' ON (its row is on this page). It is off by default.");
        snprintf(effect, sizeof(effect), "A / Enter opens a text box (keyboard, controller key grid or Steam keyboard). A copy stays in Nioh3Reports beside the mod.");
    } else return false;
    return true;
}

static bool ExplainOverlayRows(char (&what)[320], char (&effect)[320]) {
    if (g_sel == kShareDataRow) {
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

static void ExplainPageRows(char (&what)[320], char (&effect)[320]) {
    if (!g_cfg.layout && g_sel >= kPageRow && g_sel < kBackRow) {
        const int pg = g_sel - kPageRow;
        const char* w = pg == pDisplay ? "Display: overlays, FPS, time of day, weather, color filter, HUD and loading-screen auto-click."
            : pg == pSettings ? "Optimize: frame generation, world shading, frame limit and the other choices most players need."
            : pg == pAdvanced ? "Everything else: looks, processor, graphics card, loading, and the experimental settings at the end."
            : pg == pOvController ? "Controller overlay: on/off, position, size, opacity, pressed colour, button style."
            : pg == pOvInput ? "Input display: the vertical input history, its side and row count."
            : pg == pOvHud ? "Game HUD: hide the whole gameplay HUD with the master row, or hide health / Ki, style crest, stance, shortcuts, guardian, amrita, money, boss bar, minimap, enemy health bars and lock-on one by one."
            : pg == pOvFps ? "FPS counter, frame time, game speed, position and size, timing diagnostics."
            : pg == pFrameGen ? "Frame generation and the game's display options." : "";
        snprintf(what, sizeof(what), "%s", w);
        snprintf(effect, sizeof(effect), "A / Enter opens this page.");
    } else if (const int index = ConfigIndex(g_sel); index >= 0) {
        const auto& d = kConfigSettings[index];
        snprintf(what, sizeof(what), "[%s] %s: %s", d.section, d.key, d.help);
        snprintf(effect, sizeof(effect), "%s", d.kind == setting_ui::Kind::Manual ? "Edit in Nioh 3 Mod Forge or INI file."
            : index == g_configReplyRow ? g_configReply : d.apply == setting_ui::Apply::NextLaunch ? "Applies at next launch. Edit, save to ini, then restart."
            : "Applies live when active.");
    }
}

static void ExplainSettingRows(char (&what)[320], char (&effect)[320]) {
    if (secs::Explain(g_sel, what, sizeof what, effect, sizeof effect)) {  // a page section's row: the owner's help
        const char* t = what[0] == '[' && optpage::Of(g_pages.page).n ? strstr(what, ": ") : nullptr;  // "[Section] Key: " of the ini: not on the pages in plain words
        if (t) memmove(what, t + 2, strlen(t + 2) + 1);
        return;
    }
    ExplainPageRows(what, effect);
}

template <class A>
static void AddTailNotes(A& addT, const ULONGLONG t, char (&what)[320], char (&effect)[320], size_t wrapCols) {
    addT("", cWhite, true);
    ForMenuNotes([&](const N3PageLine& l) { addT(l.row.text, l.row.color | 0xFF000000u); });
    {  // the help used to be one row each, cut at 58 columns ('..'); word-wrap it instead (what <= 4 rows,
       // effect <= 3 rows, '..' only when even that is too short). 25 rows at 800p and 1080p still leave >= 6 body rows.
        char hl[4][helpwrap::kLineCap];
        int hn = helpwrap::Wrap(what, wrapCols, 4, hl);
        for (int i = 0; i < hn; ++i) addT(hl[i], cWhite);
        if (!hn) addT(" ", cWhite);
        hn = helpwrap::Wrap(effect, wrapCols, 3, hl);
        for (int i = 0; i < hn; ++i) addT(hl[i], cGray);
        if (!hn) addT(" ", cGray);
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
        const N3GameStateApi* gs = N3GameStateGet("Menu");  // a form keeps the pad from the game; -1 = no GameState tool
        const int formBlock = N3_SVC_HAS(gs, N3GameStateApi, form_on) ? gs->form_on() : -1;
        char l1[96], l2[96];
        paddebug::Format(paddebug::Read(), t, formBlock, l1, sizeof(l1), l2, sizeof(l2));
        addT(l1, cCyan);
        addT(l2, cCyan);
    }
}

// The sections' live numbers (Engine Fix: what its fixes did in the last second, the GPU state).
template <class A>
static void AddTailStats(A& addT) {
    secs::StatusLines([&](const N3SectionLine& l) { addT(l.text, l.color ? 0xFF000000u | l.color : cGray); });
}

template <class A>
static void AddTailFooter(A& addT, const ULONGLONG t, char (&holdNote)[96], const bool keyMode) {
    const LONG ss = SaveState();
    if (ss >= 2 && !g_saveShownAt) g_saveShownAt = t;
    if (holdNote[0]) addT(holdNote, cGold);
    else if (ss == 1) addT("Saving your settings...", cYellow);
    else if (ss >= 2 && t - g_saveShownAt < 4000) {
        char b[96];
        if (ss == 2) snprintf(b, sizeof(b), "Settings saved");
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
    const char* pt = ms::PillText(tok);  // ON / OFF drawn as [ON] / [OFF]
    const uint32_t vcol = rw.vc == cGreen ? cGray : rw.vc;  // no green text for ON values (the [ON] pill says it)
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

// The help of the selected row: what it does, then picture / timing, when it applies and the measured effect.
static void ExplainSelected(char (&what)[320], char (&effect)[320]) {
    snprintf(what, sizeof(what), "%s", g_sel >= kCount ? (g_sel == kReportRow ? "Report a problem: type what went wrong, then Send. The mod report and recent logs go with it. Needs Share data ON." : g_sel == kBackRow ? "Return to the parent menu." : "A / Enter opens this settings group.") : kItems[g_sel].what);
    snprintf(effect, sizeof(effect), "%s", g_sel >= kCount ? "Settings keep their current values when you change pages." : kItems[g_sel].effect);
    if (!ExplainMenuRows(what, effect)) ExplainSettingRows(what, effect);
    if (g_sel < kCount && !Available(g_sel)) {
        snprintf(what, sizeof(what), "%s", NaText(g_sel));
        effect[0] = 0;
    }
}

#include "look/look_draw.h"  // the new look: the same rows as a picture (falls back to the text menu below)

float DrawImpl(unsigned W, unsigned H) {
    const bool mouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    g_updateMouseEdge = mouseDown && !g_updateMouseDown;
    g_updateMouseDown = mouseDown;
    g_coverDrawnToken=0;
    if(g_lsOn && !g_coverToken.load() && !g_open) return DrawLsCover(W, H);
    if(!g_coverToken.load() && Now()<g_coverNoticeUntil && !g_open) {
        return DrawCornerNote(W, H, g_coverNotice, g_coverNoticeColor ? g_coverNoticeColor : cWhite);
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
        const bool tip = ReportTipOn(), prompt = g_promptOn != 0 && !tip;  // first-launch popup: it always shows the reminder it asks about
        if (prompt || tip) osd::DrawRect(0, 0, (float)W, (float)H, 0x8C000000);  // dim the game behind it (the reminder stays bright)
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
            const float sc = DrawCornerNote(W, H, s.c_str(), cWhite);
            if (prompt) DrawOverlayPrompt(W, H, t);
            if (tip) DrawReportTip(W, H);
            return sc;
        }
        return tip ? DrawReportTip(W, H) : 0;
    }

    if (look::Active()) {
        const float ls = look::Draw(W, H, t, holdNote);
        if (ls > 0) return ls;  // else the text menu below
    }
    if (g_rematchPage) return DrawRematchHost(W, H);
    if (rbox::g_on) return DrawReportBox(W, H);  // #64882
    // ---- the menu panel: title, a scrolling body (section headers + items in kOrder), then the explanation of the selected
    // row, the diagnostics lines and the footer. Rows are filled by put(); kValueCol keeps the values in one column.
    Row head;
    static Row body[kBodyMax];  // render thread only; too large for its stack
    Row tail[28];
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
    // plain title (the page name), the version goes to the right edge of the title bar
    snprintf(title, sizeof(title), "%s", PageName(g_pages.page));
    {
        int c = 0;
        char ver[40];
        snprintf(ver, sizeof(ver), "Nioh 3 mods v%s", g_host.version);
        put(&head, c, 1, title, "", ver, cGold, cDim, false, true);
    }
    FillBody(put, body, nb, selRow);
    // explanation of the selected item: what it does, then picture / timing, when it applies and the measured effect
    char what[320], effect[320];  // #193290: room for 4 / 3 wrapped rows of 58 columns, so the wrap can tell when to add '..'
    ExplainSelected(what, effect);
    const PanelLayout lay = ComputePanelLayout(W, H);
    AddTailNotes(addT, t, what, effect, (size_t)lay.cols);
    const int pg = g_pages.page;
    if (pg == pSettings || pg == pAdvanced || pg == pFrameGen || pg == pDiagnostics || pg == pAll)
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
    CloseForGood();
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
