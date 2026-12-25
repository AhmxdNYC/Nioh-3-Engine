// view_calc_test.cpp - the new menu look, pure part (mod/tools/menu/menu/look/view_calc.h) and its paint thread (src/menu/look/view_worker.h) with a
// fake painter. Not a game test.
#include <algorithm>
#include <cstdio>
#include "menu/modstate_calc.h"
#include "menu/closereq_calc.h"
#include "menu/look/view_worker.h"
#include "menu/look/drag_calc.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
using namespace lookview;

static Row R(const char* value, bool step = false, const char* tech = "", bool tag = false) {
    In in;
    in.id = 5; in.label = "> Name"; in.value = value; in.step = step; in.tech = tech; in.techIsTag = tag;
    return FromText(in);
}
static void Rows_() {
    Row r = R("ON");
    CHECK(r.kind == N3MU_ROW_SWITCH && r.on == 1 && r.value.empty() && r.label == "Name" && r.note.empty());
    r = R("[OFF]"); CHECK(r.kind == N3MU_ROW_SWITCH && !r.on);
    r = R("OFF  * restart to apply"); CHECK(r.kind == N3MU_ROW_SWITCH && !r.on && (r.flags & N3MU_F_CHANGED) && r.note == "Restart to apply");
    r = R("ON  * restart  (auto)"); CHECK(r.on == 1 && r.note.find("Restart") == 0 && r.note.find("auto") != std::string::npos);
    r = R("ON (FSR Frame Gen)"); CHECK(r.on == 1 && r.note == "FSR Frame Gen");
    r = R("OFF (default)"); CHECK(r.kind == N3MU_ROW_SWITCH && r.note == "Default");
    r = R("ONLY"); CHECK(r.kind == N3MU_ROW_ACTION && r.value == "ONLY");
    r = R("< Right >"); CHECK(r.kind == N3MU_ROW_CHOICE && r.value == "Right" && r.step);
    r = R("< 1x2 > next launch"); CHECK(r.kind == N3MU_ROW_CHOICE && r.value == "1x2" && r.note == "Next launch");
    r = R("OFF", true); CHECK(r.kind == N3MU_ROW_CHOICE && r.value == "OFF");
    r = R("  shown >", true); CHECK(r.kind == N3MU_ROW_CHOICE && r.value == "shown");
    r = R("open >"); CHECK(r.kind == N3MU_ROW_ACTION && r.value == "Open");
    r = R("A: open"); CHECK(r.kind == N3MU_ROW_ACTION && r.value == "Open");
    r = R("A again: confirm"); CHECK(r.value == "Press again to confirm");
    r = R("0.5  (ini only)"); CHECK(r.value == "0.5" && r.note == "Ini only");
    r = R("ON", false, "VRR", true); CHECK(r.tag == "VRR" && r.note.empty());
    r = R("ON", false, "(W3)", true); CHECK(r.tag == "W3");  // the help title adds its own brackets
    CHECK(WholeWords("short text", 20) == "short text" && WholeWords("cut in the mid", 14) == "cut in the ..." && WholeWords("abcdef", 6) == "abc...");
    {   // dragging: any row that can only be stepped goes to the place nearest to the mouse and rests there
        for (int n : {1, 3, 10, 57})
            for (float target : {0.f, 0.07f, 0.5f, 0.81f, 1.f}) {
                lookdrag::Stepper s;
                s.Aim(-1); s.Aim(target);
                int v = n / 2, steps = 0;
                for (; steps < 200; ++steps) { const int d = s.Next((float)v / n); if (!d) break; v += d; v = v < 0 ? 0 : v > n ? n : v; }
                CHECK(steps < 200 && std::fabs((float)v / n - target) <= 0.5f / n + 1e-4f);
                for (int i = 0; i < 20; ++i) CHECK(s.Next((float)v / n) == 0);  // it does not tremble
            }
        lookdrag::Stepper s;  // the range ends before the mouse does
        s.Aim(1.f);
        CHECK(s.Next(0.9f) == 1 && s.Next(0.9f) == 0 && s.Next(0.9f) == 0);
        s.Aim(0.2f);
        CHECK(s.Next(0.9f) == -1);
        auto raw = [](double lo, double hi, double step, float at) { char b[64]; lookdrag::RawAt(lo, hi, step, at, b, sizeof b); return std::string(b); };
        CHECK(raw(0, 2, 0.05, 0.5f) == "1.00" && raw(0, 2, 0.05, 0.51f) == "1.00" && raw(0, 2, 0.05, 0) == "0.00" && raw(0, 2, 0.05, 1) == "2.00");
        CHECK(raw(0, 16, 1, 0.5f) == "8" && raw(-100, 100, 1, 0.5f) == "0" && raw(-1, 1, 0.25, 0.5f) == "0.00" && raw(0, 10, 4, 1) == "10");
        CHECK(raw(0.5, 3, 1, 0) == "0.5" && raw(0.5, 3, 1, 0.5f) == "1.5" && raw(1, 3, 0, 0.5f) == "2.000");
        CHECK(lookdrag::Along(5, 10, 100) == 0 && lookdrag::Along(60, 10, 100) == 0.5f && lookdrag::Along(500, 10, 100) == 1);
        CHECK(lookdrag::ThumbScroll(2, 100, 300, 100, 10) == 7 && lookdrag::ThumbScroll(2, -900, 300, 100, 10) == 0 && lookdrag::ThumbScroll(2, 900, 300, 100, 10) == 10 &&
              lookdrag::ThumbScroll(2, 9, 100, 100, 10) == 2);
        std::vector<Row> rows(10);
        for (int i = 0; i < 10; ++i) rows[i].id = 100 + i;
        N3MenuHit h[4];
        for (int i = 0; i < 4; ++i) h[i] = {N3MU_HIT_ROW, 104 + i, 0, 0, 1, 1};
        rows[0].flags = N3MU_F_SELECTED;
        CHECK(lookdrag::Reselect(rows, h, 4) == 105);
        rows[0].flags = 0; rows[9].flags = N3MU_F_SELECTED;
        CHECK(lookdrag::Reselect(rows, h, 4) == 106);
        rows[9].flags = 0; rows[5].flags = N3MU_F_SELECTED;
        CHECK(lookdrag::Reselect(rows, h, 4) == -1 && lookdrag::Reselect(rows, h, 0) == -1);
    }
    {   // a page of another mod: its texts for left / right and A
        Row h; h.value = "< 0 (default) >"; HostValue(h); CHECK(h.step && h.kind == N3MU_ROW_CHOICE && h.value == "0 (default)");
        h = Row{}; h.value = "A: start"; HostValue(h); CHECK(!h.step && h.kind == N3MU_ROW_ACTION && h.value == "Start");
        h = Row{}; h.value = "Attack  [ON]"; h.note = "x"; HostValue(h); CHECK(h.kind == N3MU_ROW_SWITCH && h.on && h.note == "Attack - x" && h.value.empty());
        h = Row{}; h.value = "OFF"; HostValue(h); CHECK(h.kind == N3MU_ROW_SWITCH && !h.on && h.value.empty());
        h = Row{}; h.value = "Off"; h.step = true; HostValue(h); CHECK(h.kind == N3MU_ROW_SWITCH);
        h = Row{}; h.label = "+ Head (3)"; h.value = "A: open"; HostValue(h); CHECK(h.kind == N3MU_ROW_GROUP && !h.on && h.label == "Head (3)" && h.value.empty());
        h = Row{}; h.label = "- Head (3)"; h.value = "A: fold"; HostValue(h); CHECK(h.kind == N3MU_ROW_GROUP && h.on && h.label == "Head (3)");
        h = Row{}; h.label = "Moves"; h.value = "A: open"; HostValue(h); CHECK(h.kind == N3MU_ROW_ACTION && h.value == "Open" && h.label == "Moves");
        h = Row{}; h.value = "Wearing  A: wear"; HostValue(h); CHECK(h.kind == N3MU_ROW_ACTION && h.note == "Wearing" && h.value == "Wear");
        {   // what is drawn inside an open fold
            std::vector<Row> f(8);
            f[1].kind = f[3].kind = N3MU_ROW_GROUP; f[3].on = true; f[6].label = "Reset all to mod default";
            NestFolds(f);
            for (int i = 0; i < 8; ++i) CHECK(((f[(size_t)i].flags & N3MU_F_CHILD) != 0) == (i == 4 || i == 5));
        }
        h = Row{}; h.value = "3 of 5"; HostValue(h); CHECK(h.kind == N3MU_ROW_ACTION && h.value == "3 of 5");
    }
    r = R("A: wear", false, "Wearing"); CHECK(r.note == "Wearing");
    r = R("F7", false, "(conflict)"); CHECK(r.warn == "Conflict");
    In in;
    in.id = 1; in.label = "  Size"; in.value = "< 50 >"; in.range = {true, 50, 0, 100};
    r = FromText(in); CHECK(r.kind == N3MU_ROW_SLIDER && r.frac == 0.5f && r.origin == 0 && r.value == "50");
    in.range = {true, 0, -100, 100}; r = FromText(in); CHECK(r.frac == 0.5f && r.origin == 0.5f);
    in.range = {true, 900, 0, 100}; r = FromText(in); CHECK(r.frac == 1.f);
    in.key = true; in.value = "< F7 >"; r = FromText(in); CHECK(r.kind == N3MU_ROW_KEY && r.value == "F7" && r.step);
    in = In{}; in.label = "Section"; in.heading = true; r = FromText(in); CHECK(r.kind == N3MU_ROW_HEADER && r.id == -1);
    in.heading = false; r = FromText(in); CHECK(r.kind == N3MU_ROW_INFO);
}
static void Small() {
    CHECK(SideRank("Mods") < SideRank("Optimize") && SideRank("Combat & Gameplay") < SideRank("Bosses") && SideRank("Bosses") < SideRank("Training") && SideRank("Training") < SideRank("My Pack") && SideRank("My Pack") < SideRank("Hotkeys"));
    CHECK(SystemTab("Menu") && SystemTab("Saves") && !SystemTab("Outfits") && SideLabel("Report/Notes") == "Report & Notes");
    CHECK(!strcmp(PadName("A", 0), "A") && !strcmp(PadName("A", 1), "Cross") && !strcmp(PadName("LB / RB", 1), "L1 / R1") && !strcmp(PadName("B", 2), "A"));
    std::vector<Row> rows(20);
    for (int i = 0; i < 20; ++i) rows[(size_t)i].id = 100 + i;
    auto fix = [&](int sel, int lo, int hi, float used) {
        for (auto& r : rows) r.flags = 0;
        rows[(size_t)sel].flags = N3MU_F_SELECTED;
        std::vector<N3MenuHit> h;
        for (int i = lo; i <= hi; ++i) h.push_back({N3MU_HIT_ROW, 100 + i, 0, 0, 1, 1});
        return ScrollFix(rows, h.data(), (int)h.size(), used);
    };
    CHECK(fix(3, 0, 9, 0) < 0 && fix(0, 0, 9, 0) < 0 && fix(19, 10, 19, 10) < 0);
    CHECK(fix(9, 0, 9, 0) == 1.f && fix(15, 0, 9, 0) == 7.f && fix(19, 0, 9, 0) == 10.f);
    CHECK(fix(5, 5, 14, 5) == 3.f && fix(0, 5, 14, 5) == 0.f);
}

// a row of another mod's page is followed by what it is while the page scrolls under it
static rowmark::List Window(int first, int n, const char* const* names = nullptr) {
    rowmark::List l;
    for (int i = 0; i < n; ++i) {
        rowmark::Mark m;
        m.id = i;
        m.name = names ? rowmark::Hash(names[(first + i) % 7]) : (uint32_t)(first + i) * 77u + 5u;
        m.value = (uint32_t)(first + i);
        l.push_back(m);
    }
    return l;
}
static void Follow_() {
    using rowmark::Follow;
    for (int d : {-20, -8, -1, 0, 1, 5, 20}) for (int at : {0, 7, 23, 46}) {
        const int want = at - d;
        CHECK(Follow(Window(100, 47), at, Window(100 + d, 47)) == (want >= 0 && want < 47 ? want : -1));
    }
    CHECK(Follow(Window(0, 47), 5, Window(400, 47)) == -1);                        // another list
    CHECK(Follow(Window(0, 47), -1, Window(0, 47)) == -1 && Follow({}, 0, Window(0, 4)) == -1 && Follow(Window(0, 4), 1, {}) == -1);
    rowmark::List a = Window(0, 12), b = Window(3, 12);
    a[6].name = b[8].name = 1;                                                     // names that show live numbers
    CHECK(Follow(a, 5, b) == 2 && Follow(a, 6, b) == -1);                          // ... but never a row whose own name is another one now
    static const char* const same[] = {"Empty", "Empty", "Empty", "Empty", "Empty", "Empty", "Empty"};
    CHECK(Follow(Window(0, 9, same), 4, Window(0, 9, same)) == 4 && Follow(Window(0, 9, same), 4, Window(1, 9, same)) == -1);  // cannot be told apart
    static const char* const some[] = {"Start", "Run", "Empty", "Empty", "Boss", "Empty", "Empty"};
    CHECK(Follow(Window(0, 7, some), 3, Window(0, 7, some)) == 3);
    a = Window(0, 5); a[2].id = -1;
    CHECK(Follow(a, 2, a) == -1 && Follow(a, 3, a) == 3 && rowmark::IndexOf(a, 4) == 4 && rowmark::IndexOf(a, -1) == -1);
    // texts cut by a buffer: no half character at the end
    auto cut = [](const std::string& s, size_t cap) { char b_[128]; snprintf(b_, cap, "%s", s.c_str()); CutTail(b_); return std::string(b_); };
    const std::string jp = "\xE9\x8D\xB5\xE9\x8E\xA7";                             // two characters
    CHECK(cut(jp, 7) == jp && cut(jp, 6) == jp.substr(0, 3) && cut(jp, 5) == jp.substr(0, 3));
    for (size_t cap = 41; cap < 46; ++cap) { const std::string c = cut(std::string(40, 'a') + jp, cap); CHECK(c.size() == 40 || c.size() == 43); }
    CHECK(cut("Caf\xE9", 60) == "Caf\xE9" && cut("\xE9t\xE9", 60) == "\xE9t\xE9" && cut("plain", 60) == "plain" && cut("", 60).empty());  // old code page
}

static volatile LONG g_paints = 0, g_delay = 0, g_bad = 0, g_unfinished = 0;
static float g_lastScroll = 0;
static int32_t Paint(const N3MenuView* v, N3MenuPicture* out) {
    static std::vector<uint8_t> px;
    static std::vector<N3MenuHit> hits;
    static uint64_t gen = 0;
    InterlockedIncrement(&g_paints);
    if (g_delay) Sleep((DWORD)g_delay);
    if (g_bad == 1) return 0;
    if (g_bad == 2) *(volatile int*)nullptr = 1;
    const int cap = 10;
    float s = std::clamp(v->scroll, 0.f, (float)std::max(0, v->row_count - cap));
    hits.clear();
    for (int i = (int)s; i < v->row_count && i < (int)s + cap; ++i) hits.push_back({N3MU_HIT_ROW, v->rows[i].id, 0, (float)i, 10, 1});
    px.assign((size_t)(v->w * v->h * 4), (uint8_t)++gen);
    out->bgra = px.data(); out->w = v->w; out->h = v->h; out->stride = v->w * 4; out->generation = gen;
    out->hits = hits.data(); out->hit_count = (int32_t)hits.size(); out->scroll = s; out->rows_visible = cap;
    out->unfinished = g_unfinished > 0 && InterlockedDecrement(&g_unfinished) >= 0;
    g_lastScroll = s;
    return 1;
}
static const N3MenuUiApi kApi = {N3_SVC_HDR(N3MenuUiApi, N3_MENUUI_VERSION), Paint};
static volatile LONG g_swaps = 0;
static volatile LONG g_freed = 0;
static bool Publish(std::vector<uint8_t>& px, int w, int h, int y0, int y1) {
    if (!w) { InterlockedIncrement(&g_freed); return true; }
    CHECK(px.size() == (size_t)w * h * 4 && y0 >= 0 && y0 < y1 && y1 <= h); InterlockedIncrement(&g_swaps);
    return true;
}

static void Threaded() {
    static lookwork::Worker w;
    View v;
    v.page = 1; v.w = 8; v.h = 4; v.title = "t";
    for (int i = 0; i < 30; ++i) { Row r; r.id = i; r.label = "row " + std::to_string(i); v.rows.push_back(r); }
    v.rows[0].flags = N3MU_F_SELECTED;
    uint64_t seq = 0;
    CHECK(!w.Post(v, &seq));  // no thread yet
    CHECK(w.Start(&kApi, Publish) && w.Start(&kApi, Publish));
    lookwork::Result res;
    auto run = [&]() {
        while (!w.Post(v, &seq)) Sleep(1);
        for (int i = 0; i < 2000 && res.seq < seq; ++i) { w.Take(res); Sleep(1); }
        return res.seq == seq;
    };
    CHECK(run() && res.page == 1 && res.hits.size() == 10 && res.hits[0].id == 0 && g_swaps >= 1);
    // the selected row is always on the picture, with context, wherever the selection jumps
    for (int sel : {9, 10, 29, 20, 3, 0, 15}) {
        for (auto& r : v.rows) r.flags = 0;
        v.rows[(size_t)sel].flags = N3MU_F_SELECTED;
        CHECK(run());
        bool in = false, up = sel == 0, down = sel == 29;
        for (const auto& h : res.hits) { in |= h.id == sel; up |= h.id == sel - 1; down |= h.id == sel + 1; }
        CHECK(in && up && down);
    }
    v.page = 2; for (auto& r : v.rows) r.flags = 0;
    CHECK(run() && res.page == 2 && g_lastScroll == 0);  // another page starts at the top
    // a slow paint: posting and taking return at once, and only the newest view is painted after it
    InterlockedExchange(&g_delay, 150);
    v.title = "a"; w.Post(v, &seq); Sleep(20);
    const LONG before = g_paints;
    const ULONGLONG t0 = GetTickCount64();
    for (int i = 0; i < 50; ++i) { v.title = "b" + std::to_string(i); w.Post(v, &seq); w.Take(res); }
    CHECK(GetTickCount64() - t0 < 100);
    for (int i = 0; i < 2000 && res.seq < seq; ++i) { w.Take(res); Sleep(1); }
    CHECK(res.seq == seq && g_paints - before <= 2);
    InterlockedExchange(&g_delay, 0);
    const LONG idle = g_paints;
    Sleep(60);
    CHECK(g_paints == idle);  // nothing posted: nothing painted
    for (int bad : {1, 2}) {  // refused, then a crash inside the painter: counted, the thread lives on
        InterlockedExchange(&g_bad, bad);
        w.ForgetFails();
        v.title = "bad" + std::to_string(bad); w.Post(v, &seq);
        for (int i = 0; i < 1000 && !w.Fails(); ++i) Sleep(1);
        CHECK(w.Fails() == 1);
    }
    InterlockedExchange(&g_bad, 0);
    v.title = "good";
    CHECK(run() && w.Fails() == 0);
    {   // the menu closed: the buffers are given back; the next view is published again, changed or not
        w.Rest();
        for (int i = 0; i < 1000 && !g_freed; ++i) Sleep(1);
        const LONG sw = g_swaps;
        CHECK(g_freed == 1 && run() && g_swaps == sw + 1);
    }
    {   // closed and opened again while a paint runs: the new picture is not taken down
        InterlockedExchange(&g_freed, 0);
        InterlockedExchange(&g_delay, 80);
        v.title = "slow"; w.Post(v, &seq);
        for (int i = 0; i < 500 && !w.Busy(); ++i) Sleep(1);
        w.Rest();
        v.title = "reopened";
        CHECK(run());
        Sleep(120);
        CHECK(g_freed == 0);
        InterlockedExchange(&g_delay, 0);
    }
    {   // the painter still looks for a font: the same view is painted again by itself, then it is quiet
        InterlockedExchange(&g_unfinished, 3);
        const LONG p = g_paints;
        v.title = "rare";
        CHECK(run());
        Sleep(80);
        CHECK(g_paints == p + 4);
        CHECK(run() && res.rows.size() == 30 && res.rows[4].id == 4);  // the boxes come with their rows
    }
    w.Stop();
    CHECK(!w.Busy());
}
static void ModState() {  // Mods page: what runs, and which switch needs a restart
    using namespace modstate;
    Facts f;
    CHECK(Of(f) == kMissing && !Live(f) && !Applies(f, true) && Applies(f, false));
    f.liveToggle = true; f.flag = 0; f.offAtStart = true;
    CHECK(Of(f) == kMissing && !Applies(f, true));  // it should be here, and is not
    f.loaded = true;
    CHECK(Of(f) == kIdle && Live(f) && Applies(f, true) && Applies(f, false));
    f.flag = 1;
    CHECK(Of(f) == kRunning && Applies(f, true));
    f.flag = -1;
    CHECK(!Live(f) && Of(f) == kNextStart);  // an old Core has no live switches
    f = Facts{}; f.loaded = true; f.flag = 1;
    CHECK(Of(f) == kRunning && Applies(f, true) && !Applies(f, false));  // starts and stops with the game
    f.offAtStart = true;
    CHECK(Of(f) == kNextStart && !Applies(f, true) && Applies(f, false));  // loaded only to put its files back
}
static void CloseReq() {  // a page off screen asks for a closed menu
    closereq::Watch w;
    CHECK(!w.Hidden(false, false) && w.Hidden(true, false) && !w.Hidden(true, false) && !w.Hidden(true, false));  // once
    CHECK(!w.Hidden(false, false) && w.Hidden(true, false));                                                     // the next request
    w.MenuOpened();
    CHECK(!w.Hidden(true, false) && !w.Hidden(true, false));  // an old one does not close a menu that was just opened
    w = {}; w.Shown(false); w.Shown(true);
    CHECK(!w.Hidden(true, false));   // made on screen: the page host had it
    w = {}; w.Shown(false);
    CHECK(w.Hidden(true, false));    // made right after the player left the tab
    w = {}; w.Shown(false);
    CHECK(!w.Hidden(true, true) && !w.Hidden(true, false));  // a jump to another tab is no request to close
}
int main() {
    Rows_();
    Small();
    Follow_();
    Threaded();
    ModState();
    CloseReq();
    if (g_fail) return 1;
    std::puts("PASS: menu look rules (text rows to picture rows, scrolling to the selected row, sidebar order, pad names) and paint thread (newest view wins, never waits, failures counted)");
    return 0;
}
