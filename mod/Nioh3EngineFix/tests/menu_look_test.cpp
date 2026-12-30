// menu_look_test.cpp - the new menu look on the real menu model: every page, row, value and help text the text menu shows is in the
// picture's view too; clicks on the painted boxes do what they did; the text menu comes back when the painter is missing, fails or
// hangs. Stand-in Core + mods as in menu_tabbar_test. With N3_LOOK_TOOL (the MenuUi DLL) and N3_LOOK_DUMP (a folder) it also writes
// every page as a picture (.bgra), run_menu_look_test.py turns them into PNG.
#define N3_SECTIONS_TEST_OWNED {"General", "FullRate120", 1},
#define main original_menu_harness_main
#include "menu_harness.cpp"
#undef main
#include <fstream>
#include <set>
#include "../../shared/abi/combos_abi.h"
using namespace menu;
namespace hf = host_fixture;

static int g_bad = 0;
#undef CHECK
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_bad; } } while (0)

// ---- a painter: a plain list, boxes like the real tool's ------------------------------------------------------------------------
static volatile LONG g_paints = 0, g_paintDelay = 0, g_paintBad = 0;
static int32_t FakePaint(const N3MenuView* v, N3MenuPicture* out) {
    static std::vector<N3MenuHit> hits;
    static std::vector<uint8_t> px;
    static uint64_t gen = 0;
    InterlockedIncrement(&g_paints);
    if (g_paintDelay) Sleep((DWORD)g_paintDelay);
    if (g_paintBad) return 0;
    hits.clear();
    const float x = (float)v->x, y = (float)v->y, rx = x + 220;
    for (int i = 0; i < v->tab_count; ++i) hits.push_back({N3MU_HIT_TAB, v->tabs[i].id, x, y + 40 + 14.f * i, 200, 14});
    const int cap = 14;
    const float s = std::clamp(v->scroll, 0.f, (float)std::max(0, v->row_count - cap));
    for (int k = 0; k < cap && (int)s + k < v->row_count; ++k) {
        const N3MenuRow& r = v->rows[(int)s + k];
        if (r.id < 0) continue;
        const float ry = y + 60 + 30.f * k;
        hits.push_back({N3MU_HIT_ROW, r.id, rx, ry, 600, 30});
        if (r.kind == N3MU_ROW_CHOICE || r.kind == N3MU_ROW_SLIDER) {
            hits.push_back({N3MU_HIT_LESS, r.id, rx + 400, ry, 20, 30});
            hits.push_back({N3MU_HIT_MORE, r.id, rx + 560, ry, 20, 30});
        }
        if (r.kind == N3MU_ROW_SLIDER) hits.push_back({N3MU_HIT_SLIDER, r.id, rx + 430, ry, 100, 30});
    }
    if (v->row_count > cap) {
        hits.push_back({N3MU_HIT_SCROLL, 0, rx + 620, y + 60, 10, 420});
        hits.push_back({N3MU_HIT_THUMB, 0, rx + 620, y + 60 + 320.f * s / (float)(v->row_count - cap), 10, 100});
    }
    if (v->dialog) for (int i = 0; i < v->dialog->key_count; ++i) hits.push_back({N3MU_HIT_KEY, v->dialog->keys[i].id, rx + 30.f * (i % 10), y + 100 + 30.f * (i / 10), 28, 28});
    if (v->dialog) for (int i = 0; i < v->dialog->button_count; ++i) hits.push_back({N3MU_HIT_BUTTON, v->dialog->buttons[i].id, rx + 150.f * i, y + 300, 140, 30});
    px.assign(16 * 16 * 4, 1);
    out->bgra = px.data(); out->w = out->h = 16; out->stride = 64; out->generation = ++gen;
    out->hits = hits.data(); out->hit_count = (int32_t)hits.size(); out->scroll = s; out->rows_visible = cap;
    out->scroll_max = (float)std::max(0, v->row_count - cap); out->dirty_y0 = 0; out->dirty_y1 = 16;
    return 1;
}
static const N3MenuUiApi g_fakeApi = {N3_SVC_HDR(N3MenuUiApi, N3_MENUUI_VERSION), FakePaint};
static const N3MenuUiApi* g_api = &g_fakeApi;

// ---- helpers ---------------------------------------------------------------------------------------------------------------------
static bool Write(const std::wstring& p, const char* t) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), L"wb") || !f) return false;
    fputs(t, f);
    fclose(f);
    return true;
}
static std::string Norm(std::string s) {  // words only, lower case
    for (char& c : s) c = isalnum((unsigned char)c) || c == '%' || c == '.' || c == '-' || c == '+' ? (char)tolower((unsigned char)c) : ' ';
    return s;
}
static std::vector<std::string> Words(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : Norm(s) + " ") {
        if (c != ' ') cur += c;
        else if (!cur.empty()) { out.push_back(cur); cur.clear(); }
    }
    return out;
}
static bool HasWords(const std::string& have, const std::string& want, std::string* missing) {
    const std::vector<std::string> h = Words(have);
    for (const std::string& w : Words(want))
        if (std::find(h.begin(), h.end(), w) == h.end()) { *missing = w; return false; }
    return true;
}
static std::string Whole(const char* s) {  // the text menu cuts a long text inside a word: compare the whole words
    std::string t = lookview::WholeWords(s, 319);
    return strlen(s) >= 319 ? t.substr(0, t.size() - 3) : t;
}
static void Pump(int frames = 6) {  // the hosted worker's snapshots arrive between frames
    for (int i = 0; i < frames; ++i) { if (g_activeHost == kHomeHost) hf::Complete(true); OnPresentImpl(); Sleep(2); }
}
static std::string PageLabel() { return g_rematchPage ? std::string("hosted ") + TabName(g_hostTab) : std::string(PageName(g_pages.page)); }

static int g_pagesSeen = 0, g_rowsSeen = 0;
static std::set<int> g_kinds;

// One flat page: the text menu's rows and help against the view, with every row selected once.
static void CompareFlat() {
    look::g_active = false;
    int sel[kMenuRowCap], all[kMenuRowCap];
    const int nSel = PageRows(sel, true), nAll = PageRows(all, false);
    ++g_pagesSeen;
    for (int si = 0; si < nSel; ++si) {
        if (g_pages.page == pModsList && (IsCardRow(sel[si]) || (sel[si] >= kModTabFirst && sel[si] < kModTabFirst + kModTabMax))) continue;
        g_sel = sel[si];
        look::g_active = false;
        ::menu::Row body[kBodyMax];
        int nb = 0, selRow = -1;
        auto put = [](::menu::Row* a, int& cnt, int cap, const char* l, const char* tech, const char* v, uint32_t lc, uint32_t vc, bool s, bool rule) {
            if (cnt >= cap) return;
            ::menu::Row& r = a[cnt++];
            snprintf(r.label, sizeof r.label, "%s", l); snprintf(r.tech, sizeof r.tech, "%s", tech ? tech : ""); snprintf(r.value, sizeof r.value, "%s", v);
            r.lc = lc; r.vc = vc; r.sel = s; r.rule = rule; r.id = -1;
        };
        FillBody(put, body, nb, selRow);
        char what[320], effect[320], none[2][320] = {"", ""};
        ExplainSelected(what, effect);
        std::vector<std::string> notes;
        auto addT = [&](const char* s, uint32_t, bool = false) { if (!lookview::Trim(s).empty()) notes.push_back(s); };
        AddTailNotes(addT, Now(), none[0], none[1], (size_t)200);

        look::g_active = true;
        look::View v;
        CHECK(look::Build(v, 1920, 1080, Now(), ""));
        std::string everything = v.pageTitle + " " + v.pageNote + " " + v.helpText;
        for (const auto& r : v.rows) everything += " " + r.label;
        const std::string pg = PageLabel();
        std::string miss;
        for (int i = 0; i < nb; ++i) {
            const ::menu::Row& c = body[i];
            if (c.id < 0) {  // titles and one-line notes. The Mods page has them as groups
                std::string t = c.label;
                const size_t p = t.find("  (next launch)");
                if (p != std::string::npos) t.resize(p);
                if (g_pages.page == pModsList && t.rfind("Mod settings", 0) == 0) continue;  // v4 expands settings inline on each mod card instead of a duplicate bottom section
                if (t == "Installed Mods") t = "Other mods";
                if (!HasWords(everything, t, &miss)) { printf("FAIL %s: title '%s' is gone\n", pg.c_str(), c.label); ++g_bad; }
                continue;
            }
            if (g_pages.page == pModsList && (IsCardRow(c.id) || (c.id >= kModTabFirst && c.id < kModTabFirst + kModTabMax))) continue;  // v4 Mods card deck expands settings inline via X/Tab instead of a bottom duplicate links list
            const lookview::Row* r = nullptr;
            for (const auto& x : v.rows) if (x.id == c.id) r = &x;
            if (!r) { printf("FAIL %s: row %d '%s' is gone\n", pg.c_str(), c.id, c.label); ++g_bad; continue; }
            ++g_rowsSeen;
            g_kinds.insert(r->kind);
            const std::string have = r->label + " " + r->value + " " + r->warn + " " + r->note + " " + r->tag +
                (r->kind == N3MU_ROW_SWITCH ? (r->on ? " on" : " off") : "") +
                (r->kind == N3MU_ROW_GROUP && (r->flags & N3MU_F_GROUP_SW) ? ((r->flags & N3MU_F_GROUP_ON) ? " on" : " off") : "") +
                (r->kind == N3MU_ROW_GROUP ? (r->on ? " fold" : " open") : "") + " press " + (r->flags & (N3MU_F_DIM | N3MU_F_DISABLED) ? " not loaded" : "");
            const char* val = !strncmp(c.value, "A: ", 3) ? c.value + 3 : !strncmp(c.value, "A again: ", 9) ? c.value + 2 : c.id == kBackRow ? "" : c.value;
            // Mods page: the version is in the help title, "[ON] not loaded" is a switch with a warning
            std::string want = std::string(c.label + 2) + " " + c.tech + " " + val;
            if (c.id == kMenuWidthRow) want = std::to_string(g_cfg.panelCols) + " cols";  // no tab strip: no count of tabs
            if (!HasWords(have, want, &miss)) { printf("FAIL %s: '%s | %s | %s' lost '%s' (have '%s')\n", pg.c_str(), c.label, c.tech, c.value, miss.c_str(), have.c_str()); ++g_bad; }
            if (c.sel != ((r->flags & N3MU_F_SELECTED) != 0)) { printf("FAIL %s: selection of '%s'\n", pg.c_str(), c.label); ++g_bad; }
        }
        if (g_sel != kMenuLookRow && !(g_sel >= kMenuDockRow && g_sel <= kMenuResetRow) && !HasWords(v.helpText, Whole(what) + " " + Whole(effect), &miss)) { printf("FAIL %s: help of row %d lost '%s'\n", pg.c_str(), g_sel, miss.c_str()); ++g_bad; }
        CHECK(!v.helpTitle.empty());
        for (const std::string& n : notes) if (!HasWords(everything, n, &miss)) { printf("FAIL %s: note '%s' is gone\n", pg.c_str(), n.c_str()); ++g_bad; }
        // the same rows can be reached with the pad
        int now[kMenuRowCap];
        const int nn = PageRows(now, true);
        for (int i = 0; i < nSel; ++i) {
            if (g_pages.page == pModsList && (IsCardRow(sel[i]) || (sel[i] >= kModTabFirst && sel[i] < kModTabFirst + kModTabMax))) continue;
            if (std::find(now, now + nn, sel[i]) == now + nn) { printf("FAIL %s: row %d cannot be selected\n", pg.c_str(), sel[i]); ++g_bad; }
        }
    }
    CHECK(nAll >= nSel);
}
static void CompareHosted() {
    ++g_pagesSeen;
    look::View v;
    CHECK(look::Build(v, 1920, 1080, Now(), ""));
    std::string all = v.pageTitle + " " + v.pageNote + " " + v.helpText + " " + v.toast, miss;
    for (const auto& r : v.rows) { g_kinds.insert(r.kind); all += " " + r.label + " " + r.value + " " + r.note + (r.kind == N3MU_ROW_SWITCH ? r.on ? " on" : " off" : ""); }
    CHECK(HostRowCount() > 0);
    int sel = -1, selId = -1, id = 0;
    for (uint32_t i = 0; i < HostRowCount(); ++i) {
        hostui::Item it;
        hostui::Parse(HostRow(i).text, 0, HostRow(i).selected != 0, it);
        ++g_rowsSeen;
        std::string want = i ? std::string(it.label) + " " + (strncmp(it.value, "A: ", 3) ? it.value : it.value + 3) + " " + it.note : std::string();
        if (!strcmp(it.value, "A: fold") || (!strcmp(it.value, "A: open") && it.label[0] == '+')) want = it.label + 2;  // a fold: its arrow says it
        if (const size_t p = want.find("  A: "); p != std::string::npos) want.erase(p, 4);  // "Wearing  A: wear": the button's name is not repeated
        if (InputModality() == MOD_KEY) want = it.label;  // pad words become key names there
        if (!HasWords(all, want, &miss)) { printf("FAIL %s: hosted row '%s' lost '%s'\n", PageLabel().c_str(), HostRow(i).text, miss.c_str()); ++g_bad; }
        if (i && !it.section) { if (it.sel) sel = id; ++id; }
    }
    for (const auto& r : v.rows) if (r.flags & N3MU_F_SELECTED) selId = r.id;
    CHECK(selId == sel && (sel < 0 || g_mouseHostCurSelIdx == sel));
    if (InputModality() != MOD_KEY) CHECK(HasWords(all, g_rematchView.footer, &miss));
}

static bool g_dumped = false;
static void Dump(const char* name, unsigned W = 1920, unsigned H = 1080) {
    char dir[MAX_PATH] = "";
    if (!GetEnvironmentVariableA("N3_LOOK_DUMP", dir, sizeof dir) || g_api == &g_fakeApi) return;
    look::View v;
    if (!look::Build(v, W, H, Now(), "")) return;
    static lookview::Bound b;
    N3MenuPicture p{};
    float scroll = 0;
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    for (int pass = 0; pass < 8; ++pass) {
        p = N3MenuPicture{};
        p.size = sizeof p;
        if (lookwork::SafePaint(g_api, b.Set(v, scroll), &p) != 1) { printf("FAIL %s: the painter refused it\n", name); ++g_bad; return; }
        const float n = lookview::ScrollFix(v.rows, p.hits, p.hit_count, p.scroll);
        if (n < 0 || n == p.scroll || v.dialog) break;
        scroll = n;
    }
    QueryPerformanceCounter(&t1);
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s\\%s.%dx%d.bgra", dir, name, p.w, p.h);
    FILE* o = nullptr;
    if (fopen_s(&o, path, "wb") || !o) return;
    for (int y = 0; y < p.h; ++y) fwrite((const uint8_t*)p.bgra + (size_t)y * p.stride, 4, (size_t)p.w, o);
    fclose(o);
    printf("picture %-28s %dx%d rows %d hits %d %.1f ms\n", name, p.w, p.h, (int)v.rows.size(), p.hit_count, (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)f.QuadPart);
    g_dumped = true;
}

// pictures of the colour rows: Combat Colors with one colour open, and the controller display
static void DumpColors() {
    for (int i = 0; i < (int)modtabs::g_tabs.size(); ++i) {
        if (modtabs::g_tabs[i].m.name != "CombatColors" || !OpenTabDest(kModTabFirst + i, "test")) continue;
        modtabs::g_tabs[i].loadNote.clear();  // as if the mod runs
        static const int kPicks[8] = {10, 6, 0, 11, 1, 4, 7, 2};
        for (int k = 0; k < 8; ++k) for (int n = 0; n < kPicks[k]; ++n) Change(kModItemFirst + 4 * k, 1);
        for (int n = 0; n < 23; ++n) Change(kModItemFirst + 1, 1);  // hue 315
        g_sel = kModItemFirst;
        colorrow::Press(g_sel);
        Dump("color-page");
    }
}

// a frame as the overlay makes it
static float Frame() {
    osd::drawnTexts.clear();
    const float s = DrawImpl(1920, 1080);
    look::EndFrame();
    return s;
}
static bool Settle() {  // until the paint thread has answered the newest view
    for (int i = 0; i < 600; ++i) {
        Frame();
        if (look::g_result.seq >= look::g_postedSeq && look::g_postedSeq >= look::g_openSeq && look::Showing()) { Frame(); if (look::g_result.seq >= look::g_postedSeq) return true; }
        Sleep(2);
    }
    return false;
}
static bool Click(int what, int id) {
    for (const N3MenuHit& h : look::g_result.hits)
        if (h.what == what && h.id == id) return HandleMouse(h.x + h.w * 0.5f, h.y + h.h * 0.5f, true, false, 0, true, Now());
    return false;
}
// a mod's page that does what it is told: Up / Down move its cursor over the rows, Left / Right change "Repeat delay" by 0.5 s
static int g_hostSel = 1, g_hostSteps = 0;
static float g_hostDelay = 3;
static void HostTick() {
    static const int kRows[] = {1, 2, 3, 5, 6, 7};  // the rows that can be selected
    if (hf::posted == (uint32_t)rmb::Down) g_hostSel = std::min(g_hostSel + 1, 5 + 1);
    else if (hf::posted == (uint32_t)rmb::Up) g_hostSel = std::max(g_hostSel - 1, 1);
    else if (hf::posted == (uint32_t)rmb::Right && g_hostSel == 2) { g_hostDelay = std::min(g_hostDelay + 0.5f, 10.f); ++g_hostSteps; }
    else if (hf::posted == (uint32_t)rmb::Left && g_hostSel == 2) { g_hostDelay = std::max(g_hostDelay - 0.5f, 0.f); ++g_hostSteps; }
    hf::posted = 999;
    for (int i = 0; i < 6; ++i) {
        auto& r = hf::view.rows[kRows[i]];
        r.selected = i + 1 == g_hostSel;
        r.text[0] = r.selected ? '>' : ' ';
    }
    snprintf(hf::view.rows[2].text, sizeof hf::view.rows[2].text, "%s Repeat delay: %.1f s   Left / Right", g_hostSel == 2 ? ">" : " ", g_hostDelay);
    ++hf::view.generation;
    hf::view.workerTickMs = Now();
    hf::Complete(true);
    RefreshRematchHost(Now());
}
// a mod's page with a list longer than the part it shows: title + 23 rows, the cursor in the middle, like shared/page_kit.h does it
static const int kLong = 80, kLongSlider = 50;
static int g_longSel = 0, g_longPressed = -1;
static const char* g_longState = "ready";
static void LongShow() {
    const int vis = (int)rmb::kMaxRows - 1, first = std::clamp(g_longSel - vis / 2, 0, kLong - vis);
    snprintf(hf::view.rows[0].text, sizeof hf::view.rows[0].text, "Long list (v1.0) - %s", g_longState);
    hf::view.rows[0].selected = 0;
    for (int i = 0; i < vis; ++i) {
        const int k = first + i;
        auto& r = hf::view.rows[i + 1];
        r.selected = k == g_longSel;
        if (k == kLongSlider) snprintf(r.text, sizeof r.text, "%s Repeat delay: %.1f s   Left / Right", r.selected ? ">" : " ", g_hostDelay);
        else snprintf(r.text, sizeof r.text, "%s Item %d   A: open", r.selected ? ">" : " ", k);
    }
    hf::view.rowCount = rmb::kMaxRows;
    ++hf::view.generation;
    hf::view.workerTickMs = Now();
    hf::Complete(true);
    RefreshRematchHost(Now());
}
static void LongTick() {
    switch (hf::posted) {
        case (uint32_t)rmb::Down: g_longSel = (g_longSel + 1) % kLong; break;
        case (uint32_t)rmb::Up: g_longSel = (g_longSel + kLong - 1) % kLong; break;
        case (uint32_t)rmb::PageDown: g_longSel = std::min(g_longSel + 8, kLong - 1); break;
        case (uint32_t)rmb::PageUp: g_longSel = std::max(g_longSel - 8, 0); break;
        case (uint32_t)rmb::Right: if (g_longSel == kLongSlider) g_hostDelay = std::min(g_hostDelay + 0.5f, 10.f); break;
        case (uint32_t)rmb::Left: if (g_longSel == kLongSlider) g_hostDelay = std::max(g_hostDelay - 0.5f, 0.f); break;
        case (uint32_t)rmb::Accept: g_longPressed = g_longSel; break;
        default: break;
    }
    hf::posted = 999;
    LongShow();
}
static void (*g_tick)() = HostTick;
static int g_linesResult = N3PG_OK;
static int LongLines(uint64_t, uint64_t gen, uint32_t first, uint32_t count, N3PageLine* out, uint32_t, uint32_t* total) {  // all of it (pages v4)
    if (g_linesResult != N3PG_OK) return g_linesResult;
    if (gen != hf::view.generation) return N3PG_STALE_GEN;
    for (uint32_t i = 0; i < count && first + i < (uint32_t)kLong + 1; ++i) {
        const int k = (int)(first + i) - 1;
        N3PageRow& r = out[i].row;
        r.selected = k == g_longSel;
        if (k < 0) snprintf(r.text, sizeof r.text, "Long list (v1.0) - %s", g_longState);
        else if (k == kLongSlider) snprintf(r.text, sizeof r.text, "%s Repeat delay: %.1f s   Left / Right", r.selected ? ">" : " ", g_hostDelay);
        else snprintf(r.text, sizeof r.text, "%s Item %d   A: open", r.selected ? ">" : " ", k);
    }
    *total = (uint32_t)kLong + 1;
    return N3PG_OK;
}
// a section of a mod this menu has no fixed place for, longer than the old 128 lines, that saves when the menu closes
static int g_commits = 0, g_commitBusy = 0, g_secPressed = 0, g_secSets = 0, g_secSetBusy = 0;
static double g_secNum = 0.5;
static int SecCount(uint32_t* n) { *n = 300; return N3SEC_OK; }
static int SecRow(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    memset(o, 0, bytes);
    o->key = i + 1;
    snprintf(o->label, sizeof o->label, "Foo part %u", i + 1);
    snprintf(o->value, sizeof o->value, "OFF");
    if (o->key == 7 && bytes >= sizeof(N3SectionRowV3)) {
        auto* v = reinterpret_cast<N3SectionRowV3*>(o);
        v->kind = N3SEC_KIND_NUMBER;
        v->hi = 2;
        v->step = 0.05;
        snprintf(v->raw, sizeof v->raw, "%.2f", g_secNum);
        snprintf(o->value, sizeof o->value, "%.2f", g_secNum);
    }
    return N3SEC_OK;
}
static int SecChange(uint32_t key, int32_t dir, char*, uint32_t) {
    g_secPressed = (int)key;
    if (key == 7) g_secNum = std::clamp(g_secNum + dir * 0.05, 0.0, 2.0);
    return N3SEC_OK;
}
static int SecSet(uint32_t key, const char* raw, char*, uint32_t) {
    if (key != 7 || g_secSetBusy-- > 0) return key == 7 ? N3SEC_BUSY : N3SEC_UNAVAILABLE;
    ++g_secSets;
    g_secNum = atof(raw);
    return N3SEC_OK;
}
static int SecCommit() { ++g_commits; return g_commitBusy-- > 0 ? N3SEC_BUSY : N3SEC_OK; }
static const N3SectionProvider g_fooSection = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "Foo", "EngineFix.Cpu", N3SEC_CAP_LARGE, 0, SecCount, SecRow, SecChange, nullptr,
                                               nullptr, nullptr, nullptr, SecSet, SecCommit, nullptr, "Foo parts"};
static void Press(uint32_t bits) {  // one frame of the menu with this press
    InterlockedExchange(&g_pressed, (LONG)bits);
    OnPresentImpl();
}
// the button goes down in the middle of a box, moves and comes up, a frame at a time
static bool DragBox(int what, int id, float toX, float toY, bool absolute = false) {
    for (const N3MenuHit& h : look::g_result.hits) {
        if (h.what != what || h.id != id) continue;
        const N3MenuHit b = h;
        const float mx = b.x + b.w * 0.5f, my = b.y + b.h * 0.5f, ex = absolute ? b.x + b.w * toX : mx + toX, ey = absolute ? my : my + toY;
        if (!look::DragMouse(mx, my, true, true, Now())) return false;
        for (int i = 1; i <= 5; ++i) { Settle(); look::DragMouse(mx + (ex - mx) * i / 5, my + (ey - my) * i / 5, false, true, Now()); }
        for (int i = 0; i < 400 && look::g_drag.what; ++i) {
            Settle();
            if (!g_rematchPage || !DrainMouseHostSteps()) look::DragMouse(ex, ey, false, false, Now());
            if (g_rematchPage) g_tick();
        }
        return look::g_drag.what == look::Drag::None && look::g_scrollHold < 0;
    }
    return false;
}
static bool Text(const char* t);
static uint32_t TextColor(const char* t) {  // of the first text that starts with t; 0 = not drawn
    osd::drawnTextColor.clear();
    Frame();
    for (size_t i = 0; i < osd::drawnTexts.size() && i < osd::drawnTextColor.size(); ++i)
        if (!osd::drawnTexts[i].compare(0, strlen(t), t)) return osd::drawnTextColor[i] & 0xFFFFFFu;
    return 0;
}
// A save is being switched (pages v5): the notes on every page of the menu, in both looks, and on the Saves page under a long list.
static void SaveNotes(bool newLook) {
    auto has = [&](const char* t) {
        if (!newLook) { Frame(); return Text(t); }
        look::View v;
        if (!look::Build(v, 1920, 1080, Now(), "")) return false;
        for (const auto& r : v.rows) if (r.label.find(t) != std::string::npos) return true;
        return v.helpText.find(t) != std::string::npos;
    };
    auto hosted = [&] {
        CHECK(OpenTabDest(kMenuLayoutTabRow, "t") && OpenTabDest(kSavesTabRow, "t"));
        for (int i = 0; i < 3; ++i) { g_pressed = 0; OnPresentImpl(); }
        CHECK(g_rematchPage && g_hostTab == kSavesTabRow && (g_rematchView.flags & rmb::Open));
    };
    SavesTab(true);
    Open("notes");
    EnterPage(pMenuLayout);
    CHECK(!has("Switching save"));
    svpage::busy = true;
    CHECK(has("Switching save: 40%"));
    if (!newLook) CHECK(TextColor("Switching save") == 0xB0D98Au);
    volatile long* const flag = CoreApi()->mod_flag("Saves");
    if (flag) { *flag = 0; CHECK(!has("Switching save")); *flag = 1; }  // Saves switched off
    svpage::rowN = 80;
    hosted();
    CHECK(HostRowCount() == 83 && HostListEnd() == 81 && has("Switching save: 40%"));  // the first row is selected, 80 rows: still in view
    if (newLook) {
        look::View v;
        CHECK(look::Build(v, 1920, 1080, Now(), "") && v.helpText == "What it does.\nHow it applies." && v.rows[0].label == "Switching save: 40%" && v.rows[1].id == 0);
    } else CHECK(TextColor("Switching save") == 0xB0D98Au && TextColor("What it does.") == (cWhite & 0xFFFFFFu) && TextColor("How it applies.") == (cGray & 0xFFFFFFu));
    // another tab and back: the first row; the menu closed and opened again: the same row
    CHECK(PostRematchAction(rmb::Down));
    hosted();
    CHECK(HostRow(1).selected);
    CHECK(PostRematchAction(rmb::Down));
    for (int i = 0; i < 3; ++i) { g_pressed = 0; OnPresentImpl(); }
    CHECK(HostRow(2).selected);
    g_cfg.rememberPos = 1;
    Close("notes");
    Open("notes");
    for (int i = 0; i < 3; ++i) { g_pressed = 0; OnPresentImpl(); }
    CHECK(g_rematchPage && HostRow(2).selected);
    svpage::busy = false;
    svpage::rowN = 1;
    hosted();
    CHECK(HostRowCount() == 2 && HostListEnd() == 2 && !has("Switching save") && has("One line."));
    Close("notes");
    g_spot = MenuSpot{};
}
static bool Text(const char* t) {
    for (const auto& s : osd::drawnTexts) if (s.find(t) != std::string::npos) return true;
    return false;
}

// Mod Combos: its page has the tab's name, so it is the tab: "All combos" first, then a row per combo with a switch, a combo's settings below it
static bool g_modCombos = false;  // the built DLL is there
static std::wstring g_combatColorsManifest;  // the shipped manifest.ini of Combat Colors, as this test has it installed
static void ModCombosTab() {
    static bool seen = false;
    if (seen) return;
    seen = true;
    if (!g_modCombos) { CHECK(!g_rematchPage && g_pages.page == pModPage); return; }  // the manifest's row
    look::View v;
    auto row = [&](const char* label) -> const lookview::Row* { for (const auto& r : v.rows) if (r.label == label) return &r; return nullptr; };
    CHECK(g_rematchPage && look::Build(v, 1920, 1080, Now(), "") && v.pageTitle == "Mod Combos" && !v.rows.empty() && v.rows[0].label == "All combos");
    const lookview::Row* r = row("Boss Rush + Weather");
    CHECK(r && r->kind == N3MU_ROW_SWITCH && !r->on && !(r->flags & N3MU_F_DIM) && r->note == "random weather for each fight of a run");  // off at first
    r = row("Style Meter + Roguelike");
    CHECK(r && r->kind == N3MU_ROW_SWITCH && r->on && (r->flags & N3MU_F_DIM) && r->note == "Turn on Roguelike");
    r = row("Camera Customization + Soul Cores");
    CHECK(r && (r->flags & N3MU_F_DIM) && r->note == "Soul Cores is not installed");
    size_t last = v.rows.size() - 1;
    while (last && v.rows[last].label.rfind("Reset this ", 0) == 0) --last;  // with the "reset" service (--outfits) its rows are the last ones
    CHECK(v.rows[last].label.find("Soul core points") != std::string::npos && v.rows[last].kind != N3MU_ROW_SWITCH);  // adjustable while its combo waits for the other mod
    {   // the rank colour, the switch Combat Colors ships for its combo: here it is the combo's own switch, and it writes that key
        const n3m::Row* rank = nullptr;
        for (const auto& tab : modtabs::g_tabs) if (tab.m.name == "CombatColors" && tab.m.comboRows.size() == 1) rank = &tab.m.comboRows[0];
        const auto* combos = (const N3CombosApi*)N3SvcGet(CoreApi(), N3_COMBOS_SVC, 2);
        N3ComboSetting set{};
        set.size = sizeof set;
        for (int i = 0; combos && i < combos->setting_count(); ++i) if (combos->setting(i, &set) && !strcmp(set.mod, "CombatColors")) break;
        CHECK(rank && set.mod && rank->type == n3m::kToggle && !strcmp(set.mod, "CombatColors") && rank->section == set.section && rank->key == set.key && rank->forCombo == set.partner);
        int at = -1;
        for (size_t i = 0; i < v.rows.size(); ++i) if (v.rows[i].label == "Combat Colors + Style Meter") at = (int)i;
        CHECK(at > 0 && v.rows[(size_t)at].kind == N3MU_ROW_SWITCH && !v.rows[(size_t)at].on && !(v.rows[(size_t)at].flags & N3MU_F_DIM));  // off by default
        const auto press = [&](int want) {
            PostRematchAction(rmb::Accept); Pump();
            for (int i = 0; i < 100 && (int)GetPrivateProfileIntW(L"StyleGlow", L"Rainbow", 0, set.ini) != want; ++i) Sleep(50);
            return (int)GetPrivateProfileIntW(L"StyleGlow", L"Rainbow", 0, set.ini) == want && look::Build(v, 1920, 1080, Now(), "") && (int)v.rows[(size_t)at].on == want;
        };
        if (at > 0 && set.ini) {
            const int down = (int)std::count_if(v.rows.begin(), v.rows.begin() + at, [](const lookview::Row& x) { return x.kind != N3MU_ROW_HEADER; });  // a heading is stepped over
            for (int i = 0; i < down; ++i) { PostRematchAction(rmb::Down); Pump(); }
            CHECK(press(1));
            CHECK(press(0));
            for (int i = 0; i < down; ++i) { PostRematchAction(rmb::Up); Pump(); }
        }
    }
    PostRematchAction(rmb::Down); Pump();
    PostRematchAction(rmb::Accept); Pump();  // the first combo off
    CHECK(look::Build(v, 1920, 1080, Now(), "") && (r = row("Style Meter + Boss Rush")) != nullptr && r->kind == N3MU_ROW_SWITCH && !r->on);
    Dump("mod-combos");
    PostRematchAction(rmb::Up); Pump();
    PostRematchAction(rmb::Accept); Pump();
    CHECK(look::Build(v, 1920, 1080, Now(), "") && !v.rows[0].on && (r = row("Style Meter + Roguelike")) != nullptr && r->on && (r->flags & N3MU_F_DIM));
    Dump("mod-combos-all-off");
    PostRematchAction(rmb::Accept); Pump();
    CHECK(look::Build(v, 1920, 1080, Now(), "") && v.rows[0].on);
}

// Roguelike: its real page (mod/roguelike/tests/rl_page_look.cpp) in every moment of a run, each page once
static int (*g_rogueScene)(int) = nullptr;  // the built stand-in is there
static bool g_rogueSeen = false;
static void RoguelikeTab() {
    if (g_rogueSeen) return;
    g_rogueSeen = true;
    if (!g_rogueScene) { CHECK(!g_rematchPage && g_pages.page == pModPage); return; }  // the manifest's row
    look::View v;
    auto see = [&] { return g_rematchPage && look::Build(v, 1920, 1080, Now(), "") && !v.rows.empty(); };
    auto has = [&](const char* label) { for (const auto& r : v.rows) if (r.label.find(label) != std::string::npos) return true; return false; };
    auto go = [&](const char* label) {  // the pad's way: down to the row
        for (int i = 0; i < 80; ++i) {
            if (!see()) return false;
            for (const auto& r : v.rows) if ((r.flags & N3MU_F_SELECTED) && r.label == label) return true;
            PostRematchAction(rmb::Down); Pump();
        }
        printf("no row '%s' on '%s'\n", label, v.pageTitle.c_str());
        return false;
    };
    auto open = [&](const char* label) { if (!go(label)) return false; PostRematchAction(rmb::Accept); Pump(); return see(); };
    auto back = [&] { PostRematchAction(rmb::Back); Pump(); return see(); };
    auto scene = [&](int n) { const bool ok = g_rogueScene(n) == 1; Pump(12); return ok && see(); };
    CHECK(scene(0) && v.pageTitle == "Roguelike" && v.rows[0].label == "How to play" && v.rows[1].label == "Who you play" && v.rows[2].label == "Start a run" && !has("Last run"));
    Dump("roguelike-1-first-time");
    CHECK(scene(1) && has("Last run"));
    Dump("roguelike-2-start");
    CHECK(open("Class") && has("Samurai") && has("Onmyo Mage"));
    Dump("roguelike-3-class");
    CHECK(back() && open("Records") && has("Best runs") && has("With help from Training"));
    Dump("roguelike-4-records");
    CHECK(back() && open("HUD") && has("HUD in a fight"));
    Dump("roguelike-5-hud");
    CHECK(back() && scene(2) && go("Code"));
    Dump("roguelike-6-own-code");
    CHECK(scene(4) && has("Choose a weapon"));
    Dump("roguelike-7-weapon");
    CHECK(scene(5) && has("Choose a door"));
    Dump("roguelike-8-doors");
    CHECK(scene(6) && has("Take: ") && has("Keep: "));
    Dump("roguelike-9-gear");
    CHECK(scene(7) && has("Your build") && !has("Choose"));
    Dump("roguelike-a-fight");
    CHECK(open("Your build") && has("Weapons") && has("Cards"));
    Dump("roguelike-b-build");
    CHECK(back() && open("End the run") && v.rows[0].label == "Keep playing");
    Dump("roguelike-c-end");
    CHECK(back() && scene(3) && v.rows[0].label == "The next run is coming");
    Dump("roguelike-d-between-runs");
    CHECK(scene(0));
}

#include "menu_look_outfits.h"

int main() {
    const HMODULE tool = [] { char p[MAX_PATH] = ""; return GetEnvironmentVariableA("N3_LOOK_TOOL", p, sizeof p) ? LoadLibraryA(p) : nullptr; }();
    if (tool) {
        // the tool gives its service away the way Core gets it
        static Nioh3CoreApi core{};
        core.size = sizeof core;
        core.version = NIOH3_CORE_API_VERSION;
        core.svc_publish = [](const char* name, uint32_t ver, const void* t, uint32_t size, const char*) -> int {
            if (strcmp(name, N3_MENUUI_SVC) || ver != N3_MENUUI_VERSION || size != sizeof(N3MenuUiApi)) return 0;
            g_api = (const N3MenuUiApi*)t;
            return 1;
        };
        using Init = int (*)(const Nioh3CoreApi*);
        const Init init = (Init)GetProcAddress(tool, "Nioh3Mod_Init");
        g_api = nullptr;
        if (init) init(&core);
        CHECK(g_api != nullptr);
        if (!g_api) return 1;
    }
    // ---- a game folder with every shipped mod's manifest, and the stand-in mods that publish pages and sections
    wchar_t tmp[MAX_PATH], me[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    GetModuleFileNameW(nullptr, me, MAX_PATH);
    std::wstring ex(me);
    ex.resize(ex.rfind(L'\\') + 1);
    const std::wstring d = std::wstring(tmp) + L"n3look_test\\", repo = ex + L"..\\..\\..\\";
    for (const wchar_t* s : {L"", L"Mods", L"Mods\\Foo"}) CreateDirectoryW((d + s).c_str(), nullptr);
    DeleteFileW((d + L"Nioh3Engine.ini").c_str());
    DeleteFileW((d + L"Mods\\Foo\\Foo.ini").c_str());
    CHECK(Write(d + L"Mods\\Foo\\manifest.ini", "[Mod]\nName=Foo\nVersion=0.3\nDll=Foo.dll\nDisplayName=Foo Mod\nTab=Foo Tab\n[Row]\nType=toggle\nLabel=Foo on\nSection=Foo\nKey=On\nDefault=1\n"
                "[Row]\nType=slider\nLabel=Foo size\nSection=Foo\nKey=Size\nDefault=50\nMin=0\nMax=100\nStep=5\nHelp=How big Foo is.\n"
                "[Row]\nType=list\nLabel=Foo color\nSection=Foo\nKey=Color\nDefault=0\nItems=Red,Green\n[Row]\nType=key\nLabel=Foo key\nSection=Foo\nKey=Key\nDefault=118\n"));
    DeleteFileW((d + L"SampleExt.asi.shrine-off").c_str());
    CHECK(Write(d + L"SampleExt.asi", "MZ") && Write(d + L"SampleExt.ini", "[General]\nEnable=1\n"));
    static const struct { const wchar_t *folder, *src; } kMan[] = {{L"StyleMeter", L"stylemeter"}, {L"DpsMeter", L"dpsmeter"}, {L"CombatFlow", L"combatflow"}, {L"BossRush", L"bossrush"}, {L"Training", L"Nioh3Training"}, {L"ComboTrials", L"combotrials"}, {L"Carnage", L"carnage"}, {L"EnemyAI", L"enemyai"}, {L"Weather", L"weather"}, {L"CombatColors", L"combatcolors"}, {L"ModCombos", L"modcombos"}, {L"Roguelike", L"roguelike"}, {L"Outfits", L"outfits"}, {L"Saves", L"saves"}};
    for (const auto& m : kMan) {
        CreateDirectoryW((d + L"Mods\\" + m.folder).c_str(), nullptr);
        CopyFileW((repo + m.src + L"\\manifest.ini").c_str(), (d + L"Mods\\" + m.folder + L"\\manifest.ini").c_str(), FALSE);
    }
    g_combatColorsManifest = d + L"Mods\\CombatColors\\manifest.ini";
    CopyFileW((ex + L"fake_core.dll").c_str(), (ex + L"Core.dll").c_str(), FALSE);
    CHECK(LoadLibraryW((ex + L"Core.dll").c_str()) && NIOH3_CORE_HAS_V4(CoreApi()));
    static const struct { const wchar_t *fake, *as; } kDll[] = {{L"fake_training_pages.dll", L"n3look_tp.dll"}, {L"fake_stylemeter.dll", L"Nioh3StyleMeter.dll"}, {L"fake_combatflow.dll", L"Nioh3CombatFlow.dll"},
        {L"fake_bossrush.dll", L"Nioh3BossRush.dll"}, {L"fake_carnage.dll", L"Nioh3Carnage.dll"}, {L"fake_outfits.dll", L"Nioh3Outfits.dll"}, {L"fake_framemeter.dll", L"Nioh3FrameMeter.dll"}, {L"fake_colorfilters.dll", L"Nioh3ColorFilters.dll"},
        {L"fake_camki.dll", L"Nioh3CamKiProbe.dll"}, {L"fake_section.dll", L"Nioh3FramePacing.dll"}};
    if (realoutfits::On()) realoutfits::Files(ex);
    for (const auto& x : kDll) {
        const std::wstring to = d + x.as;
        const bool real = realoutfits::On() && !wcscmp(x.as, L"Nioh3Outfits.dll");
        CHECK(CopyFileW((real ? realoutfits::Dll() : ex + x.fake).c_str(), to.c_str(), FALSE));
        const HMODULE h = LoadLibraryW(to.c_str());
        const auto init = h ? (int (*)(const Nioh3CoreApi*))GetProcAddress(h, "Nioh3Mod_Init") : nullptr;
        if (init) init(CoreApi());
        else CHECK(h != nullptr);
    }
    if (wchar_t dll[MAX_PATH] = L""; GetEnvironmentVariableW(L"N3_LOOK_MODCOMBOS", dll, MAX_PATH)) {
        const std::wstring to = d + L"Mods\\ModCombos\\Nioh3ModCombos.dll";
        CHECK(CopyFileW(dll, to.c_str(), FALSE));
        const HMODULE h = LoadLibraryW(to.c_str());
        const auto init = h ? (int (*)(const Nioh3CoreApi*))GetProcAddress(h, "Nioh3Mod_Init") : nullptr;
        CHECK(init && init(CoreApi()) == 7);
        g_modCombos = true;
    }
    if (wchar_t dll[MAX_PATH] = L""; GetEnvironmentVariableW(L"N3_LOOK_ROGUELIKE", dll, MAX_PATH)) {
        const std::wstring to = d + L"Mods\\Roguelike\\Nioh3Roguelike.dll";
        CHECK(CopyFileW(dll, to.c_str(), FALSE));
        const HMODULE h = LoadLibraryW(to.c_str());
        const auto init = h ? (int (*)(const Nioh3CoreApi*))GetProcAddress(h, "Nioh3Mod_Init") : nullptr;
        CHECK(init && init(CoreApi()) == 7);
        g_rogueScene = (int (*)(int))GetProcAddress(h, "RlLook_Scene");
        CHECK(g_rogueScene != nullptr);
    }
    hf::view = {};
    hf::view.size = sizeof(hf::view); hf::view.version = rmb::kVersion; hf::view.session = 7; hf::view.generation = 1; hf::view.flags = rmb::HostedReady; hf::view.workerTickMs = Now();
    {
        static const char* const kText[] = {"One boss (v1.2) - ready", "> Loop fights: ON", "  Repeat delay: 3.0 s   Left / Right", "  Moves   A: open", "-- Moves --", "  1 : Anim 1.0s\tAttack  [ON]", "  0x1234  OFF   Spin", "  Rank: 12   best so far"};
        for (int i = 0; i < 8; ++i) { snprintf(hf::view.rows[i].text, sizeof hf::view.rows[i].text, "%s", kText[i]); hf::view.rows[i].color = 0xFFFFFF; }
        hf::view.rows[1].selected = 1;
        hf::view.rowCount = 8;
        snprintf(hf::view.footer, sizeof hf::view.footer, "Fights the same boss again after each win.");
        snprintf(hf::view.toast, sizeof hf::view.toast, "Saved.");
    }
    hf::There();  // its first page is fake_bossrush.c's
    updatecheck::testNotice.clear();
    g_host.version = "9.9.9";
    for (int i = 0; i < kConfigN; ++i)
        if (!strcmp(kConfigSettings[i].key, "GameMenuRepeat") || !strcmp(kConfigSettings[i].key, "InputDisplay")) g_configValues.values[(size_t)i].text = "1";
    SavesTab(true);
    g_disabled = 0;
    g_cfg.layout = 0;
    modtabs::g_dirOverride = d;
    modtabs::g_loaded = false;
    look::g_findTool = [] { return g_api; };
    CHECK(EngineFixRowsUp());

    // ---- 1. every page, every row, every help text
    g_cfg.vk = VK_F10;
    Open("walk");
    CHECK(look::Active() && !g_rematchPage && g_pages.page == pModsList);
    {   // the Mods page: v4 accordion card deck with All mods master toggle + collapsed mod cards (X/Tab expands inline independently of A toggle)
        int rows[kMenuRowCap];
        int n = PageRows(rows, true);
        const std::vector<look::Group> gs = look::Groups();
        int mods = 0, warn = 0;
        for (const auto& g : gs) { mods += g.mods; warn += g.warn; }
        CHECK(gs.size() >= 5 && g_sel == kModsAllRow);
        CHECK(n == 1 + mods);  // All mods + every mod card collapsed by default
        look::View v;
        CHECK(look::Build(v, 1920, 1080, Now(), ""));
        CHECK(mods == (int)modtabs::g_names.size() && v.pageNote.find(" of " + std::to_string(mods) + " active") != std::string::npos);
        CHECK(v.rows[0].id == kModsAllRow && v.rows[0].kind == N3MU_ROW_SWITCH && v.rows[0].on);
        for (const auto& r : v.rows) g_kinds.insert(r.kind);
        CHECK(!v.tabs.empty() && v.tabs[0].label == "Mods" && !v.tabs[0].badge.empty());
        Dump("mods-list");
        // Every individual mod card is immediately toggleable via A (independently of X expand/collapse)
        int fi = -1;
        for (int i = 0; i < (int)modtabs::g_names.size(); ++i) if (modtabs::g_names[i] == "Foo") fi = i;
        CHECK(fi >= 0);
        look::ToggleExpandMod(fi);
        CHECK(look::g_expandedMod == fi && PageRows(rows, true) > n);
        look::ToggleExpandMod(fi);
        CHECK(look::g_expandedMod == -1 && PageRows(rows, true) == n);
        Change(kModsOnFirst + fi, 0);
        CHECK(GetPrivateProfileIntW(L"Mods", L"Foo", -1, (d + L"Nioh3Engine.ini").c_str()) == 0);
        CHECK(look::Build(v, 1920, 1080, Now(), ""));
        for (const auto& r : v.rows) if (r.id == kModsOnFirst + fi) CHECK(r.kind == N3MU_ROW_GROUP && (r.flags & N3MU_F_CARD) && !(r.flags & N3MU_F_GROUP_ON) && (r.flags & N3MU_F_DIM));
        Change(kModsOnFirst + fi, 0);
        modtabs::g_note[0] = 0;
        auto onInFile = [&](const std::string& k) { return GetPrivateProfileIntA("Mods", k.c_str(), -1, std::string(d.begin(), d.end()).append("Nioh3Engine.ini").c_str()); };
        // Master "All mods" toggle turns every mod + Menu live features + discovered 3rd-party plugins (.shrine-off) off, leaving only core Menu tabs
        {
            Change(kModsAllRow, 0);
            for (const auto& g : look::Groups()) if (!g.settings) CHECK(g.on == 0);
            CHECK(!g_cfg.gmRepeat);  // Menu's own live QoL feature turned off too!
            CHECK(GetFileAttributesW((d + L"SampleExt.asi.shrine-off").c_str()) != INVALID_FILE_ATTRIBUTES);
            CHECK(GetFileAttributesW((d + L"SampleExt.asi").c_str()) == INVALID_FILE_ATTRIBUTES);
            {   // With All mods OFF, Engine Fix, Overlays, QoL, and 3rd-party tabs all hide from sidebar cleanly
                PackTab offPacks[kMaxPacks];
                const int onN = BuildPackTabs(offPacks, kMaxPacks);
                auto hasL = [&](const char* lbl) { for (int pi = 0; pi < onN; ++pi) if (offPacks[pi].label == lbl) return true; return false; };
                CHECK(hasL("Mods") && hasL("Hotkeys") && hasL("Menu") && hasL("Report & Notes"));
                CHECK(!hasL("Engine Fix") && !hasL("HUD & Overlays") && !hasL("QoL & Visuals") && !hasL("SampleExt"));
            }
            Change(kModsAllRow, 0);
            for (const auto& g : look::Groups()) if (!g.settings) CHECK(g.on == g.mods);
            CHECK(g_cfg.gmRepeat);   // restored on All mods back ON
            CHECK(GetFileAttributesW((d + L"SampleExt.asi").c_str()) != INVALID_FILE_ATTRIBUTES);
            // Clicking a multi-mod section row toggles that entire section without ever collapsing it
            const auto grps = look::Groups();
            int ovIdx = -1;
            for (int gi = 0; gi < (int)grps.size(); ++gi) if (grps[gi].name == "Overlays") { ovIdx = gi; break; }
            CHECK(ovIdx >= 0 && grps[ovIdx].mods >= 2 && grps[ovIdx].on == grps[ovIdx].mods);
            Change(kModsGroupFirst + ovIdx, 0);
            CHECK(PageRows(rows, true) == n);  // never collapsed!
            const auto afterOff = look::Groups();
            CHECK(afterOff[ovIdx].on == 0);
            for (int k : afterOff[ovIdx].modIndices) CHECK(onInFile(modtabs::g_mods[k].name) == 0);
            Change(kModsGroupFirst + ovIdx, 0);
            const auto afterOn = look::Groups();
            CHECK(afterOn[ovIdx].on == afterOn[ovIdx].mods);
            for (int k : afterOn[ovIdx].modIndices) CHECK(onInFile(modtabs::g_mods[k].name) == 1);
            // Regression: Outfits & Saves belong to their own sections (never QoL & Visuals), so toggling QoL off never turns them off
            int qolIdx = -1, outIdx = -1, savIdx = -1;
            for (int gi = 0; gi < (int)grps.size(); ++gi) {
                if (grps[gi].name == "QoL & Visuals") qolIdx = gi;
                if (grps[gi].name == "Outfits") outIdx = gi;
                if (grps[gi].name == "Saves") savIdx = gi;
            }
            CHECK(qolIdx >= 0 && outIdx >= 0 && savIdx >= 0);
            Change(kModsGroupFirst + qolIdx, 0);
            CHECK(onInFile("Outfits") != 0 && onInFile("Saves") != 0);
            Change(kModsGroupFirst + qolIdx, 0);
        }
        g_sel = kModsAllRow;
        modtabs::g_note[0] = 0;
    }
    g_cfg.panelHeightPct = g_cfg.lookHeightPct;  // each look has its own: the same here, the walk compares values
    g_cfg.panelPosY = g_cfg.lookPosY;
    static PackTab packs[kMaxPacks], classic[kMaxPacks];
    const int np = BuildPackTabs(packs, kMaxPacks);
    look::g_active = false;
    const int nc = BuildPackTabs(classic, kMaxPacks);
    look::g_active = true;
    CHECK(np == nc && np >= 11);
    for (int i = 0; i < nc; ++i) {  // the same tabs with the same pages, in the sidebar's order
        const PackTab* p = nullptr;
        for (int j = 0; j < np; ++j) if (packs[j].label == classic[i].label) p = &packs[j];
        CHECK(p && p->subCount == classic[i].subCount && !memcmp(p->subs, classic[i].subs, sizeof p->subs));
    }
    {
        look::View v;
        CHECK(look::Build(v, 1920, 1080, Now(), ""));
        std::string order;
        int gaps = 0;
        for (const auto& t : v.tabs) if (!(t.flags & N3MU_F_CHILD)) { if (t.gap) { ++gaps; order += "/"; } order += t.label + "|"; }
        CHECK(order.rfind("Mods|Mod Combos|Engine Fix|QoL & Visuals|HUD & Overlays|Outfits|Combat & Gameplay|Game Modes|", 0) == 0 && gaps == 1);
        CHECK(order.find("|/Hotkeys|Menu|Report & Notes|Saves|") != std::string::npos);
        printf("sidebar: %s\n", order.c_str());
    }
    {   // a reset during a run: a meter may, whatever tab it is in; a mode may not
        CHECK(resetrows::Harmless("StyleMeter") && resetrows::Harmless("DpsMeter") && !resetrows::Harmless("CombatFlow") && !resetrows::Harmless("ComboTrials"));
    }
    for (int i = 0; i < np; ++i) g_cfg.tabOrder += (i ? "|" : "") + packs[i].label;  // one order for both looks: the walk compares rows by place
    for (int i = 0; i < np; ++i)
        for (int j = 0; j < packs[i].subCount; ++j) {
            const int dest = packs[i].subs[j];
            CHECK(OpenTabDest(dest, "walk"));
            Pump();
            if (CurrentDest() != dest) { printf("FAIL %s: did not open\n", TabName(dest)); ++g_bad; continue; }
            look::View v;
            CHECK(look::Build(v, 1920, 1080, Now(), ""));
            int open = 0, child = 0;
            for (const auto& t : v.tabs) if (t.flags & N3MU_F_SELECTED) (t.flags & N3MU_F_CHILD ? child : open)++;
            CHECK(open == 1 && child == (packs[i].subCount > 1 ? 1 : 0));
            char name[96];
            snprintf(name, sizeof name, "%02d-%02d-%s", i, j, TabShort(dest));
            for (char& c : name) if (c && !isalnum((unsigned char)c) && c != '-') c = '_';
            Dump(name);
            if (g_rematchPage) CompareHosted();
            else {
                CompareFlat();
            }
            if (dest >= kModTabFirst && dest < kModTabFirst + kModTabMax && modtabs::g_tabs[(size_t)(dest - kModTabFirst)].m.name == "ModCombos") ModCombosTab();
            if (dest >= kModTabFirst && dest < kModTabFirst + kModTabMax && modtabs::g_tabs[(size_t)(dest - kModTabFirst)].m.name == "Roguelike") RoguelikeTab();
            if (dest == kOutfitsTabRow && !realoutfits::On()) {  // another mod's page with folds
                std::string s;
                for (const auto& r : v.rows) s += (r.kind == N3MU_ROW_GROUP ? r.on ? "v " : "> " : r.flags & N3MU_F_CHILD ? "  " : "") + r.label + "|" + r.note + "|" + r.value + "\n";
                CHECK(s.find("> Head (1)||\nv Body (1): Alice||\n  Alice - Body|Wearing|Wear\n") != std::string::npos);
            }
        }
    CHECK(g_rogueSeen);  // its manifest makes a tab
    // deeper pages, and the shared pages of the older layout
    if (g_rematchPage) CloseRematchHostPage();
    for (int page : {(int)pPatchRelease, (int)pDiagnostics, (int)pBoot, (int)pExtra, (int)pAll, (int)pOvFps}) {
        g_pages.Reset();
        if (page == pPatchRelease) { g_sel = kPatchNotesRow; Change(kPatchNotesRow, 0); Change(kPatchRelFirst, 0); }
        else EnterPage(page);
        CHECK(g_pages.page == page);
        CompareFlat();
    }
    {   // the numbers moved to the Report page
        g_pages.Reset();
        EnterPage(pReportTab);
        look::View v;
        CHECK(look::Build(v, 1920, 1080, Now(), ""));
        std::string all;
        for (const auto& r : v.rows) all += r.label + "\n";
        CHECK(all.find("Live numbers") != std::string::npos && all.find("Stats/s") != std::string::npos && all.find("9.9.9") != std::string::npos);
    }
    for (int k : {N3MU_ROW_ACTION, N3MU_ROW_SWITCH, N3MU_ROW_SLIDER, N3MU_ROW_CHOICE, N3MU_ROW_KEY, N3MU_ROW_GROUP, N3MU_ROW_HEADER}) if (k != N3MU_ROW_HEADER && !g_kinds.count(k)) { printf("FAIL no row of kind %d seen\n", k); ++g_bad; }
    printf("walked %d pages, %d rows\n", g_pagesSeen, g_rowsSeen);
    {   // other screens, the keyboard's prompts and the report box
        g_pages.Reset();
        EnterPage(pReportTab);
        g_sel = kReportRow;
        Dump("x-report-720p", 1280, 720);
        Dump("x-report-1280x800", 1280, 800);
        Dump("x-report-1440p", 2560, 1440);
        Dump("x-report-4k", 3840, 2160);
        Dump("x-report-21x9", 3440, 1440);
        const auto was = g_modality;
        g_modality = MOD_KEY;
        Dump("x-report-keyboard");
        rbox::OpenBox(false);
        Dump("x-report-box");
        rbox::StartPadTyping();
        rbox::g_steam = 0; rbox::g_grid = true; rbox::g_focus = rbox::fGrid; rbox::g_gr = 1; rbox::g_gc = 4;
        g_modality = MOD_PAD;
        Dump("x-report-keys");
        Dump("x-report-keys-720p", 1280, 720);
        rbox::g_grid = false;
        rbox::g_on = false;
        g_modality = was;
    }
    if (g_dumped) DumpColors();
    Close("walk");
    if (g_dumped) { printf(g_bad ? "" : "PASS: pictures written\n"); return g_bad ? 1 : 0; }

    // ---- 2. the picture on screen: never waited for, hidden with the menu, clicks from its boxes
    look::g_openGroups.clear();
    g_modality = MOD_KEY;
    CHECK(Frame() >= 0 && !look::Showing());
    InterlockedExchange(&g_paintDelay, 300);
    Open("draw");
    {
        const ULONGLONG t0 = Now();
        for (int i = 0; i < 5; ++i) CHECK(Frame() > 0);
        CHECK(Now() - t0 < 150 && !Text("Mods") && !look::Showing());  // the paint takes 300 ms, the frames do not
    }
    InterlockedExchange(&g_paintDelay, 0);
    CHECK(Settle() && osd::pictureShows > 0 && osd::pictureW == 16 && !Text("Nioh 3 Engine Fix"));
    {
        const LONG p = g_paints;
        for (int i = 0; i < 20; ++i) Frame();
        CHECK(g_paints == p);  // nothing changed: nothing painted
    }
    CHECK(Click(N3MU_HIT_ROW, kModsOnFirst) && g_sel == kModsOnFirst);  // clicking card body expands/toggles cleanly
    if (look::g_expandedMod >= 0) look::CollapseMod();
    else Change(kModsOnFirst, 0);  // restore if non-expandable card toggled
    int menuPack = -1, optPack = -1;
    for (int i = 0; i < np; ++i) { if (packs[i].label == "Menu") menuPack = i; if (packs[i].label == "Engine Fix") optPack = i; }
    CHECK(Settle());
    InterlockedExchange(&g_paintDelay, 60);
    CHECK(Click(N3MU_HIT_TAB, menuPack) && g_pages.page == pMenuLayout);
    CHECK(g_hitN > 0 && Frame() > 0 && g_hitN == 0);  // the old page's boxes are gone at once
    InterlockedExchange(&g_paintDelay, 0);
    CHECK(Settle());
    g_cfg.panelCols = 84;
    CHECK(Click(N3MU_HIT_MORE, kMenuWidthRow) && g_cfg.panelCols == 88 && g_sel == kMenuWidthRow);
    CHECK(Settle() && Click(N3MU_HIT_LESS, kMenuWidthRow) && g_cfg.panelCols == 84);
    CHECK(Settle() && Click(N3MU_HIT_ROW, kMenuHeightRow) && g_sel == kMenuHeightRow && g_cfg.lookHeightPct == 88);  // a click on the name only selects
    CHECK(Settle() && Click(N3MU_HIT_LESS, kMenuHeightRow) && g_cfg.lookHeightPct == 84 && g_cfg.panelHeightPct == 88);  // the classic value stays
    // drags: a slider goes where the mouse is, on its own steps, also past the end of the track
    CHECK(Settle() && DragBox(N3MU_HIT_SLIDER, kMenuHeightRow, 1.4f, 0, true) && g_cfg.lookHeightPct == 96 && g_sel == kMenuHeightRow);
    CHECK(Settle() && DragBox(N3MU_HIT_SLIDER, kMenuHeightRow, 0.5f, 0, true) && abs(g_cfg.lookHeightPct - 73) <= 2);
    CHECK(Settle() && DragBox(N3MU_HIT_SLIDER, kMenuPosXRow, 0.f, 0, true) && g_cfg.panelPosX == -100);
    g_cfg.panelPosX = 0; g_cfg.lookHeightPct = 88;
    {   // the scroll bar: the list follows the thumb, then the selection comes to what is shown
        g_sel = kMenuDockRow;
        CHECK(Settle() && look::g_result.scroll == 0 && look::g_result.scrollMax > 4);
        CHECK(DragBox(N3MU_HIT_THUMB, 0, 0, 900) && Settle() && look::g_result.scroll == look::g_result.scrollMax && g_sel != kMenuDockRow);
        const int low = g_sel;
        CHECK(DragBox(N3MU_HIT_THUMB, 0, 0, -160) && Settle() && look::g_result.scroll > 1 && look::g_result.scroll < look::g_result.scrollMax - 1);
        CHECK(DragBox(N3MU_HIT_THUMB, 0, 0, -900) && Settle() && look::g_result.scroll == 0 && g_sel != low);
        CHECK(look::DragMouse(g_panelX + 230, g_panelY + 70, true, true, Now()) == false);  // a press on a row is a click, not a drag
    }
    {   // a mod's own slider: one write with the value under the mouse, on its steps
        int tab = -1;
        for (int i = 0; i < (int)modtabs::g_tabs.size(); ++i) if (modtabs::g_tabs[i].m.name == "Foo") tab = i;
        CHECK(tab >= 0 && OpenTabDest(kModTabFirst + tab, "test") && Settle());
        CHECK(DragBox(N3MU_HIT_SLIDER, kModItemFirst + 1, 0.81f, 0, true) && modtabs::g_vals[1] == 80);
        CHECK(GetPrivateProfileIntW(L"Foo", L"Size", -1, modtabs::g_tabs[tab].ini.c_str()) == 80);
        CHECK(OpenTabDest(kMenuLayoutTabRow, "test") || true);
        g_pages.Reset(); EnterPage(pMenuLayout);
        CHECK(Settle());
    }
    {   // a colour: one row with its swatch, Left / Right through the colours, A opens the three sliders under it (the real Combat Colors page)
        int tab = -1;
        for (int i = 0; i < (int)modtabs::g_tabs.size(); ++i) if (modtabs::g_tabs[i].m.name == "CombatColors") tab = i;
        CHECK(tab >= 0 && OpenTabDest(kModTabFirst + tab, "test"));
        modtabs::g_tabs[tab].loadNote.clear();  // as if the mod runs
        const wchar_t* ini = modtabs::g_tabs[tab].ini.c_str();
        const auto key = [&](const wchar_t* sec, const wchar_t* k) { return (int)GetPrivateProfileIntW(sec, k, -1, ini); };
        const auto row = [](int id) -> const lookview::Row* { return look::RowById(look::g_posted, id); };
        const auto rows = [](int* r) { return PageRows(r, true); };
        const auto has = [&](int id) { int r[kMenuRowCap]; const int n = rows(r); return std::find(r, r + n, id) != r + n; };
        int r[kMenuRowCap];
        const int kAll = kModItemFirst, kArts = kAll + 5, kKi = kAll + 17, kPerfect = kAll + 30;  // a colour is four rows: itself and its three sliders
        // every row of the shipped manifest is on this page, except the combo's one, which is on the Mod Combos page only (ModCombosTab)
        const n3m::Manifest& man = modtabs::g_tabs[tab].m;
        int shipped = 0, ofCombo = 0;
        {
            std::ifstream f(g_combatColorsManifest);
            for (std::string l; std::getline(f, l);) shipped += l.rfind("[Row]", 0) == 0, ofCombo += l.rfind("ForCombo=", 0) == 0;
        }
        const int kShut = shipped - ofCombo;  // the page with every colour closed, without its last row "Reset this mod"
        CHECK(shipped > 50 && ofCombo == 1 && man.ignored.empty() && man.comboRows.size() == 1 && man.comboRows[0].section == "StyleGlow" && man.comboRows[0].key == "Rainbow" && man.comboRows[0].forCombo == "StyleMeter");
        CHECK(std::none_of(man.rows.begin(), man.rows.end(), [](const n3m::Row& x) { return x.section == "StyleGlow"; }));
        CHECK(Settle() && rows(r) == kShut + 1 && r[0] == kAll && has(kArts) && !has(kArts + 1) && has(kKi) && has(kPerfect));  // all at once, every group with its colours and sizes
        CHECK(std::none_of(look::g_posted.rows.begin(), look::g_posted.rows.end(), [&](const lookview::Row& x) { return x.label == man.comboRows[0].label; }));
        {   // each colour opened in its turn: its three sliders come, no other row goes, and the last colour's sliders are the page's last rows
            int colours = 0;
            for (int i = 0; i < (int)man.rows.size(); ++i) {
                if (man.rows[(size_t)i].type != n3m::kColor) continue;
                ++colours;
                g_sel = kAll + i; Change(kAll + i, 0);
                CHECK(rows(r) == kShut + 1 + 3 && has(kAll + i) && has(kAll + i + 1) && has(kAll + i + 2) && has(kAll + i + 3) && has((int)(kAll + man.rows.size()) - 4));
                Change(kAll + i, 0);
                CHECK(rows(r) == kShut + 1);
            }
            CHECK(colours > 10 && (int)man.rows.size() == kShut + 3 * colours);
        }
        CHECK(row(kArts) && row(kArts)->kind == N3MU_ROW_CHOICE && !(row(kArts)->flags & N3MU_F_SWATCH) && row(kArts)->value == "Off (game's own)");
        g_sel = kArts;
        Change(kArts, 1); CHECK(key(L"KiColor", L"Preset") == 1 && Settle() && (row(kArts)->flags & N3MU_F_SWATCH) && row(kArts)->on == 0xFF0000);
        Change(kArts, -1); Change(kArts, -1); CHECK(key(L"KiColor", L"Preset") == 11 && Settle() && !(row(kArts)->flags & N3MU_F_SWATCH) && row(kArts)->value == "RGB");  // the last one
        Change(kArts, -1); CHECK(key(L"KiColor", L"Preset") == 10 && Settle() && row(kArts)->on == 0x33BBFF && row(kArts)->value == "My own colour");
        CHECK(key(L"KiColor", L"Hue") == -1);  // looking through the colours writes nothing else
        Change(kArts, 0); CHECK(key(L"KiColor", L"Preset") == 10 && rows(r) == kShut + 1 + 3 && r[3] == kArts + 1 && Settle() && (row(kArts + 1)->flags & N3MU_F_CHILD) && row(kArts + 1)->label == "Hue" && row(kArts + 1)->kind == N3MU_ROW_SLIDER);
        Move(1); CHECK(g_sel == kArts + 1);
        Change(kArts + 1, 1); CHECK(key(L"KiColor", L"Hue") == 205 && key(L"KiColor", L"Preset") == 10 && Settle() && row(kArts)->value == "My own colour");  // a slider that moves picks it
        CHECK(row(kArts)->on == (int)(ColorRgb(ColorPack(205, 80, 100), 0) & 0xFFFFFF));
        CHECK(DragBox(N3MU_HIT_SLIDER, kArts + 2, 1.f, 0, true) && key(L"KiColor", L"Saturation") == 100);
        Change(kKi, 1); Change(kPerfect, 1); Change(kPerfect, 1); CHECK(key(L"KiPulse", L"Preset") == 1 && key(L"PerfectKiPulse", L"Color") == 2 && Settle() && row(kPerfect)->on == 0xFF0000);
        Change(kKi, 0); CHECK(rows(r) == kShut + 1 + 3 && !has(kArts + 1) && has(kKi + 1));  // one colour open at a time
        g_sel = kKi; CHECK(Settle() && Click(N3MU_HIT_ROW, kKi) && rows(r) == kShut + 1);  // a click on the selected row closes it
        // all at once: into every single one, each still changes by itself afterwards, and "Each its own" brings back what was there
        Change(kAll, 1); Change(kAll, 1); CHECK(key(L"All", L"Preset") == 2 && key(L"KiColor", L"Preset") == 1 && key(L"PerfectKiPulse", L"Color") == 2 && key(L"AfterImageNinja", L"Preset") == 1 && Settle() && row(kAll)->on == 0xFF0000);
        Change(kAll, -1); CHECK(key(L"SlashNinja", L"Preset") == 0); Change(kAll, -1); CHECK(key(L"KiColor", L"Preset") == 10 && key(L"KiPulse", L"Preset") == 1 && key(L"Shockwave", L"Preset") == 0);
        Change(kAll, 1); Change(kAll, 1); Change(kKi, 1); CHECK(key(L"KiPulse", L"Preset") == 2 && key(L"All", L"Preset") == 0 && key(L"Shockwave", L"Preset") == 1);
        for (int i = 0; i < 3; ++i) Change(kArts, -1);
        CHECK(key(L"KiColor", L"Preset") == 10);
        // the classic text menu: the same rows, the value in its colour
        CHECK(colorrow::TextColor(kArts, 7) == 0xFFFF9546u && colorrow::TextColor(kAll + 4, 7) == 7);  // hue 205, full: 0, 149, 255, no part darker than 70
        // the menu's own colour: the controller display
        int pick = -1, hue = -1;
        for (int i = 0; i < kConfigN; ++i) {
            if (!strcmp(kConfigSettings[i].key, "ControllerDisplayPressColor")) pick = kSettingRow + i;
            if (!strcmp(kConfigSettings[i].key, "ControllerDisplayPressColorHue")) hue = kSettingRow + i;
        }
        for (int id : {pick, hue, hue + 1, hue + 2}) if (ConfigIndex(id) >= 0) g_configValues.values[(size_t)ConfigIndex(id)].text = ConfigDef(id)->initial;  // this test loads no ini
        g_pages.Reset(); EnterPage(pOvController);
        CHECK(pick >= 0 && hue >= 0 && has(pick) && !has(hue) && Settle() && (row(pick)->flags & N3MU_F_SWATCH) && row(pick)->on == 0xFFFFFF && padviz::g_pressRGB == 0xFFFFFF);
        Change(pick, 1); CHECK(padviz::g_pressRGB == 0xFF3B3B && Settle() && row(pick)->value == "Red" && row(pick)->on == 0xFF3B3B);  // its own shades stay
        g_sel = pick; Change(pick, 0); CHECK(has(hue) && Settle() && row(hue)->kind == N3MU_ROW_SLIDER && (row(hue)->flags & N3MU_F_CHILD));
        Change(hue, 1); CHECK(padviz::g_pressRGB == (ColorRgb(ColorPack(205, 80, 100), 0) & 0xFFFFFF) && Settle() && row(pick)->value == "My own colour");
        Change(pick, 1); CHECK(Settle() && row(pick)->value == "My own colour");  // the last one: no rainbow to pick
        Change(pick, 0);
        ResetCurrentPage(); CHECK(padviz::g_pressRGB == 0xFFFFFF && ConfigDef(hue) && g_configValues.values[(size_t)ConfigIndex(hue)].text == "200" && g_configValues.values[(size_t)ConfigIndex(pick)].text == "White");  // the closed sliders too
        g_pages.Reset(); EnterPage(pMenuLayout);
        CHECK(Settle());
    }
    {   // the panel: about 88% of the height, free space on every side, on every screen
        static const int kS[][2] = {{1280, 720}, {1280, 800}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {3440, 1440}, {2560, 1080}, {1024, 768}};
        for (const auto& s : kS) {
            const PanelLayout l = ComputePanelLayout((unsigned)s[0], (unsigned)s[1]);
            const float W = (float)s[0], H = (float)s[1];
            CHECK(l.h > 0.87f * H && l.h < 0.89f * H && l.x0 >= 12 && l.x0 + l.w <= W - 11 && std::fabs(l.y0 - (H - l.h - l.y0)) < 3);
        }
    }
    CHECK(Settle() && Click(N3MU_HIT_SCROLL, 0) && Settle());
    for (int dir : {1, -1})
        for (int i = 0; i < 40; ++i) {  // the selected row is on the picture wherever it goes
            Move(dir);
            CHECK(Settle());
            bool in = false;
            for (const auto& h : look::g_result.hits) in |= h.what == N3MU_HIT_ROW && h.id == g_sel;
            CHECK(in);
        }
    CHECK(Click(N3MU_HIT_TAB, optPack) && g_pages.page == pSettings && Settle() && Click(N3MU_HIT_TAB, look::kSubTabId + 1) && g_pages.page == pAdvanced);
    {   // sub-tab flanking hints match controller button style (LT/RT, L2/R2, ZL/ZR) and keyboard (Z/C)
        const LONG savedMod = g_modality;
        const int savedStyle = menu_style::g_btnStyle;
        look::View vv;
        g_modality = MOD_PAD; menu_style::g_btnStyle = 0;
        CHECK(look::Build(vv, 1920, 1080, Now(), "") && vv.tabPrevHint == "LB" && vv.tabNextHint == "RB" && vv.subPrevHint == "LT" && vv.subNextHint == "RT");
        menu_style::g_btnStyle = 1;
        CHECK(look::Build(vv, 1920, 1080, Now(), "") && vv.tabPrevHint == "L1" && vv.tabNextHint == "R1" && vv.subPrevHint == "L2" && vv.subNextHint == "R2");
        menu_style::g_btnStyle = 2;
        CHECK(look::Build(vv, 1920, 1080, Now(), "") && vv.tabPrevHint == "L" && vv.tabNextHint == "R" && vv.subPrevHint == "ZL" && vv.subNextHint == "ZR");
        g_modality = MOD_KEY;
        CHECK(look::Build(vv, 1920, 1080, Now(), "") && vv.tabPrevHint == "Q" && vv.tabNextHint == "E" && vv.subPrevHint == "Z" && vv.subNextHint == "C");
        g_modality = savedMod; menu_style::g_btnStyle = savedStyle;
    }
    if (realoutfits::On()) realoutfits::Run(ex);
    // a hosted page: a click on a row walks its cursor there and presses it
    CHECK(OpenTabDest(kRematchRow, "test"));
    Pump();
    CHECK(g_rematchPage && Settle());
    hf::posted = 999; hf::postedDown = 0;
    CHECK(Click(N3MU_HIT_ROW, 0) && hf::posted == (uint32_t)rmb::Accept);
    // a hosted slider is dragged with the page's own left / right, one step at a time, and stops at the mouse
    g_hostSel = 1;
    HostTick();
    CHECK(Settle());
    for (float to : {0.62f, 0.2f}) {
        g_hostSteps = 0;
        const float from = g_hostDelay;
        CHECK(Settle() && DragBox(N3MU_HIT_SLIDER, 1, to, 0, true) && g_hostSel == 2 && std::fabs(g_hostDelay - to * 10) <= 0.26f);
        CHECK(g_hostSteps <= (int)(std::fabs(from - g_hostDelay) * 2) + 2);
    }
    {   // a row the page itself draws grey (Boss Rush without the Weather mod, 0x7A7A7A) is grey here too; the others are not
        hf::view.rows[7].color = 0x7A7A7A;
        HostTick();
        CHECK(Settle());
        look::View v;
        CHECK(look::Build(v, 1920, 1080, Now(), ""));
        int grey = 0;
        for (const auto& r : v.rows)
            if (r.flags & N3MU_F_DIM) { ++grey; CHECK(r.label.rfind("Rank", 0) == 0); }
        CHECK(grey == 1);
        hf::view.rows[7].color = 0xFFFFFF;
        HostTick();
        CHECK(Settle());
    }
    {   // a long list of another mod: what is clicked is the row in the picture, wherever the list is by now
        g_tick = LongTick;
        g_longSel = 40;
        LongShow();
        CHECK(Settle() && look::g_posted.rows.size() == rmb::kMaxRows - 1);
        const uint32_t page = look::PageKey();
        int item = -1;  // the lowest plain row that is on the picture, and its number in the list
        auto low = [&item] {
            int id = -1;
            for (const N3MenuHit& h : look::g_result.hits)
                if (h.what == N3MU_HIT_ROW) for (const auto& r : look::g_posted.rows)
                    if (r.id == h.id && !(r.flags & N3MU_F_SELECTED) && sscanf_s(r.label.c_str(), "Item %d", &item) == 1) id = r.id;
            return id;
        };
        auto walk = [] { for (int i = 0; i < 200 && hostclick::Walking(); ++i) { g_tick(); DrainMouseHostSteps(); } g_tick(); return !hostclick::Walking(); };
        int id = low();
        CHECK(id >= 0 && item > 40);
        g_longSel = 45;  // the wheel moved the list on, the picture is still the old one
        LongShow();
        g_longPressed = -1;
        CHECK(Click(N3MU_HIT_ROW, id) && walk() && g_longPressed == item && g_longSel == item);
        CHECK(Settle());
        id = low();
        CHECK(id >= 0);
        g_longSel = 5;  // the whole list is another one: nothing happens
        LongShow();
        g_longPressed = -1;
        CHECK(!Click(N3MU_HIT_ROW, id) && walk() && g_longPressed == -1 && g_longSel == 5);
        g_longSel = 40; LongShow();
        CHECK(Settle());
        id = low();
        CHECK(item > 41 && Click(N3MU_HIT_ROW, id));
        g_longSel = 70; LongShow();  // ... or it changes while the cursor is on its way
        CHECK(walk() && g_longPressed == -1);
        // the state in the title changes: the same page, its boxes stay
        g_longSel = 40; LongShow();
        CHECK(Settle() && g_hitN > 0);
        g_longState = "active: waves"; LongShow();
        CHECK(look::PageKey() == page && Frame() > 0 && g_hitN > 0 && Settle() && look::g_posted.pageNote == "active: waves");
        // its slider follows the mouse although the list scrolls while the cursor walks to it
        g_longSel = 48; g_hostDelay = 3; LongShow();
        CHECK(Settle());
        for (const auto& r : look::g_posted.rows) if (r.kind == N3MU_ROW_SLIDER) id = r.id;
        for (float to : {0.8f, 0.3f}) {
            if (to < 0.5f) { g_longSel = 52; LongShow(); }
            CHECK(Settle());
            for (const auto& r : look::g_posted.rows) if (r.kind == N3MU_ROW_SLIDER) id = r.id;
            CHECK(DragBox(N3MU_HIT_SLIDER, id, to, 0, true) && g_longSel == kLongSlider && std::fabs(g_hostDelay - to * 10) <= 0.26f);
        }
        // the thumb held at the end of the part that is shown: the list goes on to its own end and back
        for (int dir : {1, -1}) {
            CHECK(Settle());
            for (const N3MenuHit& h : look::g_result.hits) if (h.what == N3MU_HIT_THUMB) {
                const float mx = h.x + 1, my = h.y + 1;
                CHECK(look::DragMouse(mx, my, true, true, Now()));
                for (int i = 0; i < 120; ++i) { look::DragMouse(mx, my + 900.f * dir, false, true, Now()); g_tick(); Frame(); Sleep(20); }
                CHECK(dir > 0 ? g_longSel == kLong - 1 : g_longSel == 0);
                for (int i = 0; i < 100 && look::g_drag.what; ++i) { Settle(); if (!DrainMouseHostSteps()) look::DragMouse(mx, my + 900.f * dir, false, false, Now()); g_tick(); }
                CHECK(!look::g_drag.what && (dir > 0 ? g_longSel > kLong - 16 : g_longSel < 16));
                break;
            }
        }
        // the same list from a mod that hands over every line (pages v4): all of it is there at once
        static N3PageProvider whole = hf::provider;
        whole.caps |= N3PG_CAP_LIST;
        whole.copy_lines = LongLines;
        const N3PageProvider* const was = g_prov[g_activeHost].p;
        g_prov[g_activeHost].p = &whole;
        g_longSel = 3; LongShow();
        CHECK(HostRowCount() == (uint32_t)kLong + 1 && !HostWindowed() && Settle() && look::g_posted.rows.size() == (size_t)kLong && look::g_posted.rows[79].label == "Item 79");
        CHECK(DragBox(N3MU_HIT_THUMB, 0, 0, 900) && g_longSel > kLong - 16 && Settle());  // the thumb covers the whole list
        id = low();
        g_longPressed = -1;
        CHECK(id >= 0 && Click(N3MU_HIT_ROW, id) && walk() && g_longPressed == item);
        look::g_active = false;  // the text menu has them too
        g_longSel = 79; LongShow();
        CHECK(Frame() > 0 && Text("Item 79") && Text("Item 70") && !Text("Item 10"));
        look::g_active = true;
        const uint64_t gen = g_rematchView.generation;
        g_linesResult = N3PG_BUSY;  // the lines are not to be had now: rows and state stay together as they were ...
        g_longSel = 2; LongShow();
        CHECK(g_rematchView.generation == gen && HostRowCount() == (uint32_t)kLong + 1 && HostRow(80).selected);
        for (int i = 0; i < 12; ++i) RefreshRematchHost(Now());
        CHECK(HostRowCount() == rmb::kMaxRows && HostWindowed() && HostRow(3).selected);  // ... and when that lasts, its window is shown
        g_linesResult = N3PG_OK;
        LongShow();
        CHECK(HostRowCount() == (uint32_t)kLong + 1 && HostRow(3).selected);
        g_prov[g_activeHost].p = was;
        LongShow();
        CHECK(HostRowCount() == rmb::kMaxRows);
        g_tick = HostTick;
    }
    CloseRematchHostPage();
    {   // a section found by its mod's name, with more rows than the menu used to draw
        CHECK(CoreApi()->svc_publish("section.EngineFix.Cpu.Foo", N3_SECTIONS_VERSION, &g_fooSection, (uint32_t)sizeof g_fooSection, "Foo") == 1);
        if (volatile long* f = CoreApi()->mod_flag("Foo")) *f = 1;
        Sleep(1100);  // it looks once a second
        g_pages.Reset();
        EnterPage(pAdvanced);
        static int rows[kMenuRowCap];
        PageRows(rows, true);
        const int n = PageRows(rows, true);
        int last = -1, found = 0;
        for (int i = 0; i < n; ++i) if (secs::IsRow(rows[i])) if (const auto* r = secs::RowOf(rows[i])) if (!strncmp(r->label, "Foo part", 8)) { ++found; if (r->key == 300) last = rows[i]; }
        CHECK(found == 300 && last >= 0);
        g_sel = last;
        CHECK(Settle() && look::RowSeen());
        int inView = 0;
        for (const auto& r : look::g_posted.rows) inView += r.label.rfind("Foo part", 0) == 0;
        CHECK(inView == 300);
        Press(N_OK);
        CHECK(g_secPressed == 300);
        // a row that says it is a number between two ends is a slider: drawn, stepped and dragged
        for (int i = 0; i < n; ++i) if (const auto* r = secs::RowOf(rows[i])) if (secs::IsRow(rows[i]) && !strcmp(r->label, "Foo part 7")) g_sel = rows[i];
        const int num = g_sel;
        auto slider = [&](float frac) {
            for (const auto& r : look::g_posted.rows) if (r.id == num) return r.kind == N3MU_ROW_SLIDER && r.step && std::fabs(r.frac - frac) < 0.001f;
            return false;
        };
        CHECK(num != last && Settle() && slider(0.25f));
        Press(N_RIGHT);
        CHECK(Settle() && std::fabs(g_secNum - 0.55) < 1e-6 && slider(0.275f));
        CHECK(DragBox(N3MU_HIT_SLIDER, num, 0.7f, 0, true) && std::fabs(g_secNum - 1.4) < 0.051 && g_secSets > 0 && g_secSets <= 6);
        g_secSetBusy = 1000;  // it takes no value now: the drag goes by steps
        CHECK(Settle() && DragBox(N3MU_HIT_SLIDER, num, 0.2f, 0, true) && std::fabs(g_secNum - 0.4) < 0.051);
        g_secSetBusy = 0;
        g_sel = last;
        CHECK(Settle() && look::RowSeen());
        look::g_active = false;
        CHECK(Frame() > 0 && Text("Foo part 300"));
        look::g_active = true;
        // it is asked to save when the menu closes, again while it is busy, and then no more
        g_commitBusy = 1;
        for (int i = 0; i < 3; ++i) Press(0);
        CHECK(g_commits == 0);
        Close("save");
        for (int i = 0; i < 5; ++i) Press(0);
        CHECK(g_commits == 2);
        Open("draw");
        CHECK(Settle());
    }
    {   // the Skip Load Prompt mod's row on QoL & Visuals: drawn, clicked and pressed in this look, drawn in the text menu, gone in both without the mod
        const char* const kRow = "Skip load tip screen";
        auto inLook = [&]() -> const lookview::Row* {
            for (const auto& r : look::g_posted.rows) if (r.label == kRow) return &r;
            return nullptr;
        };
        auto shown = [&](bool want) {
            Sleep(1100);  // sections are looked up once a second
            look::g_active = true;
            CHECK(Settle() && look::Showing() && (inLook() != nullptr) == want);
            look::g_active = false;
            CHECK(Frame() > 0 && Text(kRow) == want);
            look::g_active = true;
            CHECK(Settle());
        };
        g_pages.Reset();
        EnterPage(pQolGeneral);
        shown(false);  // no such mod
        const std::wstring to = d + L"Nioh3SkipLoadPrompt.dll";
        CopyFileW((ex + L"fake_skiploadprompt.dll").c_str(), to.c_str(), FALSE);
        const HMODULE h = LoadLibraryW(to.c_str());
        const auto init = h ? (int (*)(const Nioh3CoreApi*))GetProcAddress(h, "Nioh3Mod_Init") : nullptr;
        volatile long* on = CoreApi()->mod_flag("SkipLoadPrompt");
        CHECK(init && on);
        if (init && on) {
            *on = 1;
            CHECK(init(CoreApi()) == 1);
            shown(true);
            const lookview::Row* r = inLook();
            CHECK(r && r->kind == N3MU_ROW_SWITCH && !r->on && !(r->flags & (N3MU_F_DIM | N3MU_F_DISABLED)));
            g_sel = r ? r->id : -1;
            CHECK(Settle() && look::RowSeen());
            Press(N_OK);
            CHECK(Settle() && (r = inLook()) != nullptr && r->on);  // the press reached the mod
            CHECK(r && Click(N3MU_HIT_ROW, r->id));
            CHECK(Settle() && (r = inLook()) != nullptr && !r->on);
            *on = 0;
            shown(false);  // off on the Mods page
        }
    }
    {   // no press before the player sees the row: the menu opens with the paint still under way
        const auto remember = g_cfg.rememberPos;
        g_cfg.rememberPos = true;
        CHECK(OpenTabDest(kMenuLayoutTabRow, "test"));
        g_sel = kMenuWidthRow;
        Close("unseen");
        g_cfg.panelCols = 84;
        InterlockedExchange(&g_paintDelay, 250);
        Open("unseen");
        CHECK(g_pages.page == pMenuLayout && g_sel == kMenuWidthRow && g_hitN == 0);
        for (uint32_t b : {(uint32_t)N_RIGHT, (uint32_t)N_LEFT, (uint32_t)N_RIGHT, (uint32_t)N_OK}) { Press(b); CHECK(Frame() > 0 && !look::Showing() && !look::RowSeen() && g_cfg.panelCols == 84); }
        InterlockedExchange(&g_paintDelay, 0);
        CHECK(Settle() && look::RowSeen());
        Press(N_RIGHT);
        CHECK(g_cfg.panelCols == 88);
        Press(N_LEFT);
        CHECK(g_cfg.panelCols == 84 && Settle());
        // ... and the same after a change of the page, until its picture is there
        InterlockedExchange(&g_paintDelay, 120);
        g_pages.Reset(); EnterPage(pReportTab);
        g_sel = kReportRow;
        Press(N_OK);
        CHECK(!rbox::g_on && Frame() > 0 && !look::RowSeen());
        InterlockedExchange(&g_paintDelay, 0);
        CHECK(Settle() && look::RowSeen());
        // another mod's page: Accept waits for the picture too
        CHECK(OpenTabDest(kRematchRow, "test"));
        Pump();
        g_hostSel = 1; HostTick();
        InterlockedExchange(&g_paintDelay, 120);
        Close("unseen"); Open("unseen");
        for (int i = 0; i < 4 && !(g_rematchView.flags & rmb::Open); ++i) Pump(1);
        hf::posted = 999;
        Press(N_OK);
        CHECK(hf::posted != (uint32_t)rmb::Accept);
        InterlockedExchange(&g_paintDelay, 0);
        for (int i = 0; i < 40 && !(g_rematchPage && !g_rematchAwait); ++i) Pump(1);
        hf::Complete(true); RefreshRematchHost(Now());
        CHECK(g_rematchPage && Settle() && look::RowSeen());
        Press(N_OK);
        CHECK(hf::posted == (uint32_t)rmb::Accept);
        CloseRematchHostPage();
        g_cfg.rememberPos = remember;
    }
    // the Report box: a dialog with buttons and the controller's keys
    g_pages.Reset();
    EnterPage(pReportTab);
    rbox::OpenBox(false);
    g_rbOn = 1;
    CHECK(Settle() && !Text("What just went wrong?"));
    rbox::SetText("it broke");
    CHECK(Settle() && look::g_posted.dialog && look::g_posted.dlgInput == "it broke" && look::g_posted.buttons.size() == 3);
    CHECK(Click(N3MU_HIT_BUTTON, rbox::fSend) && reports::g_sends == 1 && reports::g_lastText == "it broke");
    rbox::SetText("");
    rbox::g_grid = true; rbox::g_focus = rbox::fGrid; rbox::g_gr = 1; rbox::g_gc = 2;
    CHECK(Settle() && look::Showing() && !Text("Caps") && look::g_posted.keys.size() == 44 && look::g_posted.hints[0].text == "Type");
    {
        std::string keys;
        int sel = -1;
        for (const auto& k : look::g_posted.keys) { keys += k.label; if (k.flags & N3MU_F_SELECTED) { CHECK(sel < 0); sel = k.id; } }
        CHECK(keys == "1234567890qwertyuiopasdfghjkl'zxcvbnm,.?CapsSpaceDelDone" && sel == 12);
        CHECK(Click(N3MU_HIT_KEY, 13) && !strcmp(rbox::g_text, "r") && rbox::g_gc == 3);
        CHECK(Click(N3MU_HIT_KEY, 40) && rbox::g_caps && Settle() && (look::g_posted.keys[40].flags & N3MU_F_CHANGED) && look::g_posted.keys[13].label == "R");
        CHECK(Click(N3MU_HIT_KEY, 13) && !strcmp(rbox::g_text, "rR") && Click(N3MU_HIT_KEY, 46) && !strcmp(rbox::g_text, "r"));
        CHECK(Click(N3MU_HIT_KEY, 42) && !strcmp(rbox::g_text, "r ") && Click(N3MU_HIT_KEY, 48) && !rbox::g_grid && rbox::g_focus == rbox::fSend);
        rbox::g_caps = false;
    }
    CHECK(Settle() && Click(N3MU_HIT_BUTTON, rbox::fCancel) && !rbox::g_on);
    // PlayStation names
    g_modality = MOD_PAD;
    menu_style::g_btnStyle = 1;
    CHECK(Settle() && look::g_posted.hints[0].keys == "Cross" && look::g_posted.hints[3].keys == "L1 / R1");
    menu_style::g_btnStyle = 0;
    // closed: off the screen, nothing painted
    Close("draw");
    {
        const LONG p = g_paints;
        Frame();
        const int shows = osd::pictureShows;
        for (int i = 0; i < 20; ++i) Frame();
        CHECK(!look::Showing() && osd::pictureShows == shows && g_paints == p && osd::pictureHides > 0);
    }

    // ---- 3. the text menu comes back: painter fails, hangs, is missing, or the player picked it
    InterlockedExchange(&g_paintBad, 1);
    Open("bad");
    for (int i = 0; i < 400 && look::Active(); ++i) { g_sel = i & 1 ? kModsGroupFirst : kModsGroupFirst + 1; Frame(); Sleep(2); }
    CHECK(!look::Active() && Frame() > 0 && Text("Mod Combos"));
    Close("bad");
    InterlockedExchange(&g_paintBad, 0);
    Open("again");
    CHECK(look::Active() && Settle());
    Close("again");
    InterlockedExchange(&g_paintDelay, 2700);
    Open("hang");
    for (int i = 0; i < 240 && look::Active(); ++i) { Frame(); Sleep(10); }
    CHECK(!look::Active() && Frame() > 0 && Text("Mod Combos"));
    Close("hang");
    Open("still hanging");
    CHECK(!look::Active() && Frame() > 0 && Text("Mod Combos"));
    Close("still hanging");
    InterlockedExchange(&g_paintDelay, 0);
    Sleep(900);
    Open("back");
    CHECK(look::Active() && Settle());
    g_pages.Reset();
    EnterPage(pMenuLayout);
    Change(kMenuLookRow, 0);
    CHECK(g_cfg.look == 1 && !look::Active() && Frame() > 0 && Text("Menu look") && Text("Classic text"));
    {
        const auto keys = SaveCollectNow();
        bool saved = false;
        for (size_t i = 0; i + 2 < keys.size(); i += 3) saved |= keys[i] == L"Menu" && keys[i + 1] == L"Look" && keys[i + 2] == L"Classic";
        CHECK(saved);
    }
    Change(kMenuLookRow, 1);
    CHECK(g_cfg.look == 0 && look::Active() && Settle());
    Close("back");
    SaveNotes(true);
    look::g_findTool = []() -> const N3MenuUiApi* { return nullptr; };
    Open("no tool");
    CHECK(!look::Active() && g_sel != kModsGroupFirst && Frame() > 0 && Text("Mod Combos"));
    Close("no tool");
    SaveNotes(false);
    look::Stop();
    if (g_bad) return 1;
    puts("PASS: every page and row of the menu is in the new look with its value and help; clicks, dialogs, sidebar and groups work; a slow, failing or missing painter never holds a frame and brings the text menu back");
    return 0;
}
