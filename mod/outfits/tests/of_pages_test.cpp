// of_pages_test.cpp - both pages through the pages service, as a menu host uses them (attach, open, move, press, snapshots v2 / v3 /
// v4): long lists scroll and never lose the selected row, values stay whole, help and status fit without losing text, a busy or
// turned-off page answers at once. No game, no Engine Fix.
#define _CRT_SECURE_NO_WARNINGS
#include <set>
#include <string>
#include <vector>
#include "../../common/tests/reset_fake.h"
#include "../of_pages.h"
#include "rows_scenarios.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

struct Line {
    std::string text;
    uint32_t color = 0, vcolor = 0;
    bool sel = false;
};
struct Host {
    const N3PageProvider* p = nullptr;
    uint64_t session = 0, gen = 0;
    N3PageSnapshotV4 s{};
    std::vector<Line> l;
    int Snap(int v = 4) {
        s = N3PageSnapshotV4{};
        const uint32_t size = v == 4 ? (uint32_t)sizeof s : v == 3 ? (uint32_t)sizeof s.v3 : (uint32_t)sizeof s.v3.v2;
        s.v3.v2.size = size;
        s.v3.v2.version = v == 4 ? N3PAGES_SNAPSHOT_VERSION_TALL : v == 3 ? N3PAGES_SNAPSHOT_VERSION_VC : N3PAGES_SNAPSHOT_VERSION;
        const int r = p->copy_snapshot(session, &s.v3.v2, size);
        if (r != N3PG_OK) return r;
        gen = s.v3.v2.generation;
        l.clear();
        const uint32_t n = v == 4 ? s.row_count : s.v3.v2.row_count;
        for (uint32_t i = 0; i < n; ++i) {
            const N3PageRow& r2 = i < N3PAGES_MAX_ROWS ? s.v3.v2.rows[i] : s.more_rows[i - N3PAGES_MAX_ROWS];
            l.push_back({r2.text, r2.color, i < N3PAGES_MAX_ROWS ? s.v3.value_color[i] : s.more_value_color[i - N3PAGES_MAX_ROWS], r2.selected != 0});
        }
        return r;
    }
    int Do(uint32_t a) {
        const int r = p->post(session, gen, a);
        if (r == N3PG_OK) Snap();
        return r;
    }
    std::string Sel() const {
        for (const Line& x : l) if (x.sel) return x.text;
        return "";
    }
    bool Has(const char* t) const {
        for (const Line& x : l) if (x.text == t) return true;
        return false;
    }
    std::string Footer() const { return s.v3.v2.footer; }
    std::string Toast() const { return s.v3.v2.toast; }
};
static bool g_isOn = true;
static int g_wakes = 0;

static Host Open(int page) {
    Host h;
    h.p = &ofpages::g_provider[page];
    CHECK(h.p->attach(77, &h.session) == N3PG_OK && h.session);
    CHECK(h.Snap() == N3PG_OK && h.Do(N3PG_OPEN) == N3PG_OK && h.l.size() >= 2);  // this folder has no files: the empty page
    return h;
}

static void Outfits() {
    CHECK(!strcmp(ofpages::g_provider[0].mod, "Outfits") && !strcmp(ofpages::g_provider[0].title, "Outfits"));
    CHECK(!strcmp(ofpages::g_provider[1].mod, "Outfits") && !strcmp(ofpages::g_provider[1].title, "Outfit Body"));
    CHECK((ofpages::g_provider[0].caps & N3PAGES_REQUIRED_CAPS) == N3PAGES_REQUIRED_CAPS);
    Host h = Open(0);
    CHECK(h.l[0].text == "Outfits" && h.Sel() == "No outfits - turn one on in Mod Forge\tA: refresh");
    CHECK(ofpages::g_opened == 1 && g_wakes > 0);
    for (bool c : outfits::g_collapsed) CHECK(c);  // every section starts closed
    scen::List(scen::kThree);
    for (bool& c : outfits::g_collapsed) c = true;
    h.Snap();
    CHECK(h.Has("+ Full sets (2)\tA: open") && h.Has("+ Legs (1)\tA: open") && !h.Has("Alice - Head\tOff") && h.Has("Reset this page\tA: reset"));
    for (bool& c : outfits::g_collapsed) c = false;
    snprintf(outfits::g_saved.piece[1], sizeof outfits::g_saved.piece[1], "yorha");
    h.Snap();
    CHECK(h.Sel() == "Show on any armor\tOff" && h.Do(N3PG_DOWN) == N3PG_OK);  // the switch is the first row
    CHECK(h.Sel() == "- Full sets (2)\tA: fold" && h.Has("Alice (2 pieces)\tOff") && h.Has("- Body (2): YoRHa\tA: fold"));
    CHECK(h.Has("YoRHa - Body\tOn") && h.Has("YoRHa (2 pieces)\tOff") && h.Has("Alice - Head\tOff") && h.Has("Old\tnot available"));
    for (const Line& x : h.l) if (x.text.find("\tOn") != std::string::npos) CHECK(x.vcolor == ofpage::kGreen);
    // one step wraps, Left / Right / A on a section, the same rows in the shorter snapshots
    CHECK(h.Do(N3PG_UP) == N3PG_OK && h.Do(N3PG_UP) == N3PG_OK && h.Sel() == "Reset this page\tA: reset" && h.Do(N3PG_DOWN) == N3PG_OK && h.Do(N3PG_DOWN) == N3PG_OK && h.Sel() == "- Full sets (2)\tA: fold");
    CHECK(h.Do(N3PG_LEFT) == N3PG_OK && h.Sel() == "+ Full sets (2)\tA: open" && !h.Has("Alice (2 pieces)\tOff"));
    CHECK(h.Do(N3PG_RIGHT) == N3PG_OK && h.Do(N3PG_ACCEPT) == N3PG_OK && h.Sel()[0] == '+' && h.Do(N3PG_ACCEPT) == N3PG_OK && h.Sel()[0] == '-');
    for (int v : {2, 3}) CHECK(h.Snap(v) == N3PG_OK && h.l.size() == 18 && h.Sel() == "- Full sets (2)\tA: fold");
    // a pick that can't be checked yet says why and queues nothing; turning one off needs no check
    ofpages::g_notReady = []() -> const char* { return "not ready"; };
    h.Do(N3PG_DOWN);
    CHECK(h.Do(N3PG_ACCEPT) == N3PG_OK && !strcmp(outfits::g_status, "not ready") && !outfits::g_pending && h.Toast() == "not ready");
    auto go = [&](const char* t) { for (int i = 0; i < 40 && h.Sel().compare(0, strlen(t), t); ++i) h.Do(N3PG_DOWN); };
    outfits::g_status[0] = 0;
    go("Alice - Body");
    CHECK(h.Footer().find("Turns off YoRHa (Body), it uses the same slot.") == 0);
    go("YoRHa - Body");
    CHECK(h.Do(N3PG_RIGHT) == N3PG_OK && h.Sel() == "YoRHa - Body\tOn" && !outfits::g_pending);  // on already
    CHECK(h.Do(N3PG_ACCEPT) == N3PG_OK && outfits::g_pending == 1 && h.Sel() == "YoRHa - Body\tOff" && h.Toast() == "YoRHa: off");  // shows at once
    ofpages::g_notReady = nullptr;
    outfits::Drop("");
    CHECK(h.Snap() == N3PG_OK && h.Sel() == "YoRHa - Body\tOn");  // given up: the row says what is so
    // a press while the change waits: the newest one wins, and the other outfit's row goes off with it
    outfits::Step st = outfits::WearStep(outfits::g_list[0], {0x101, outfits::kArmorKeys[1]});
    outfits::Enqueue(&st, 1);
    h.Snap();
    CHECK(h.Has("Alice - Body\tOn") && h.Sel() == "YoRHa - Body\tOff" && h.Has("- Body (2): Alice\tA: fold"));
    outfits::Drop("");
    // a full set is on when all its pieces are, also without a piece the game's tables refuse
    snprintf(outfits::g_saved.piece[0], sizeof outfits::g_saved.piece[0], "alice");
    h.Snap();
    CHECK(h.Has("Alice (2 pieces)\tOff"));
    outfits::g_lackKnown[0] = true, outfits::g_lack[0] = 2;
    h.Snap();
    CHECK(h.Has("Alice (2 pieces)\tOn"));
    outfits::g_lackKnown[0] = false, outfits::g_lack[0] = 0;
    go("Reset this page");
    CHECK(h.Do(N3PG_ACCEPT) == N3PG_OK && outfits::g_pending == 1 && h.Has("YoRHa - Body\tOff") && h.Has("Alice - Head\tOff"));
    outfits::Drop("");
    // B leaves; coming back is on the same row
    CHECK(h.Do(N3PG_BACK) == N3PG_OK && !(h.s.v3.v2.flags & N3PG_F_OPEN));
    CHECK(h.Do(N3PG_RESUME) == N3PG_OK && (h.s.v3.v2.flags & N3PG_F_OPEN));
}

static void LongList() {
    std::string big;
    for (int i = 0; i < outfits::kMaxOutfits; ++i)
        big += "outfit\ts" + std::to_string(i) + "\tS" + std::to_string(i) + "\tF\tr\t\t0df9:1,2b2f:2,07b7:3,403b:4,09a9:5\tlooks-checked\t\n";
    Host h = Open(0);
    scen::List(big);
    h.Snap();
    CHECK(h.l.size() <= N3PAGES_MAX_ROWS_TALL && h.l[0].text == "Outfits");
    // Down through the whole page: every row comes up once, the selected one is always on screen
    std::set<std::string> seen;
    int steps = 0;
    do {
        CHECK(!h.Sel().empty());
        seen.insert(h.Sel().substr(0, h.Sel().find('\t')));
        h.Do(N3PG_DOWN);
    } while (++steps < 400 && h.Sel().compare(0, 4, "Show"));
    CHECK(steps == 24 * 6 + 1 + 6 + 1 && (int)seen.size() >= steps - 6);  // sets, 5 x 24 pieces, Reset all, 6 headers (folded and open), the switch
    CHECK(seen.count("S23 (5 pieces)") && seen.count("S0 - Head") && seen.count("S23 - Legs") && seen.count("Reset this page"));
    // a page step is 10 rows and stops at the ends
    CHECK(h.Do(N3PG_DOWN) == N3PG_OK && h.Sel().compare(2, 9, "Full sets") == 0);
    CHECK(h.Do(N3PG_PAGE_DOWN) == N3PG_OK && h.Sel() == "S9 (5 pieces)\tOff");
    h.Do(N3PG_PAGE_DOWN);
    CHECK(h.Sel() == "S19 (5 pieces)\tOff" && h.Do(N3PG_PAGE_UP) == N3PG_OK && h.Sel() == "S9 (5 pieces)\tOff");
    for (int i = 0; i < 3; ++i) h.Do(N3PG_PAGE_UP);
    CHECK(h.Sel().compare(0, 4, "Show") == 0);
    CHECK(h.Snap(2) == N3PG_OK && h.l.size() == N3PAGES_MAX_ROWS && !h.Sel().empty());
    scen::List("");
}

static void Body() {
    Host h = Open(1);
    CHECK(h.l[0].text == "Outfit Body" && h.Sel() == "No outfit body parts - turn an outfit on in Mod Forge\tA: refresh");
    scen::LoadPlan(scen::kPlan);
    h.Snap();
    // steppers carry the "Left / Right" hint the host turns into its < > arrows
    CHECK(h.Sel() == "Outfit  changed\tAlice SB X Nikke  Left / Right" && h.Has("-- Torso --") && h.Has("Hands\tOff"));
    CHECK(h.Has("+ Advanced (other bits)\tA: open") && h.Has("Reset this page\tA: reset"));
    CHECK(h.Do(N3PG_LEFT) == N3PG_OK && h.Sel().find("Plain") != std::string::npos && h.Sel().find("no body rows") != std::string::npos);
    CHECK(h.Do(N3PG_RIGHT) == N3PG_OK && h.Do(N3PG_DOWN) == N3PG_OK && h.Sel().compare(0, 5, "Neck\t") == 0);  // group headers are skipped
    snprintf(outfitbody::g_status, sizeof outfitbody::g_status, "Neck Hide (saved; applying)");
    snprintf(outfits::g_status, sizeof outfits::g_status, "Body parts applied");
    h.Snap();
    CHECK(h.Toast() == "Neck Hide (saved; applying) Body parts applied" && h.Footer().compare(0, 5, "Neck ") == 0);
    scen::LoadPlan(nullptr);
}

static void Texts() {
    // the value stays whole, a long name is cut at a character
    ofpage::Row r;
    memset(r.label, 'x', 127);
    r.label[127] = 0;
    snprintf(r.value, sizeof r.value, "not available");
    char a[160], v[128];
    ofpages::Cells(r, a, sizeof a, v, sizeof v);
    CHECK(!strcmp(v, "not available") && strlen(a) + strlen(v) == sizeof(N3PkLine::text) - 2);
    for (int i = 0; i + 1 < 126; i += 2) r.label[i] = '\xC3', r.label[i + 1] = '\xA9';
    ofpages::Cells(r, a, sizeof a, v, sizeof v);
    CHECK(strlen(a) % 2 == 0);
    // every help text: footer + message line hold all of it (no status), nothing longer than its field, a status always whole
    auto all = [&](int page) {
        static ofpage::Rows rows;
        ofpage::Build(page, -1, rows);
        for (int i = 0; i < rows.n; ++i) {
            if (rows.r[i].id < 0) continue;
            ofpage::Help h;
            ofpage::Explain(rows.r[i].id, "", "", h);
            const ofpage::Lines l = ofpage::Compose(rows.r[i].id, "", "");
            CHECK(l.footer.size() <= ofpage::kFooterMax && l.message.size() <= ofpage::kMessageMax && !l.footer.empty());
            // only an outfit's long list of replaced armor may be shortened; every sentence after it stays
            const std::string got = ofpage::Join(l.footer, l.message), want = ofpage::Join(ofpage::Join(h.what, h.effect), "");
            if (h.cut > (int)ofpage::kFooterMax) CHECK(got.find("... Made for female") != std::string::npos || got.find("....") != std::string::npos);
            else CHECK(got == want.substr(0, want.find_last_not_of(' ') + 1));
            if (ofpage::In(rows.r[i].id, ofpage::kIdSet, 24) && !outfits::g_list[rows.r[i].id - ofpage::kIdSet].checked)
                CHECK(l.footer.find("Not checked yet: start Nioh 3 Mod Forge once.") != std::string::npos);
            const ofpage::Lines m = ofpage::Compose(rows.r[i].id, "Waiting: load your save first", "");
            if (rows.r[i].id != ofpage::kIdBodyEmpty) CHECK(m.message == "Waiting: load your save first" && m.footer == l.footer);
        }
    };
    all(0);
    scen::List(scen::kThree);
    all(0);
    scen::List(scen::ReadAll("tests/fixtures/outfits7.tsv"));
    all(0);
    all(1);
    scen::LoadPlan(scen::kPlan);
    outfitbody::g_adv = true;
    all(1);
    outfitbody::g_cur = 2;
    all(1);
    scen::LoadPlan(nullptr);
    scen::List("");
}

static void Refusals() {
    Host h = Open(0);
    g_isOn = false;  // turned off: no input is taken, closing still works
    CHECK(h.Do(N3PG_DOWN) == N3PG_UNAVAILABLE && h.Do(N3PG_OPEN) == N3PG_UNAVAILABLE && h.p->post(h.session, 0, N3PG_CLOSE) == N3PG_OK);
    g_isOn = true;
    h.Snap();
    AcquireSRWLockExclusive(&ofpages::g_ui);  // the worker is reading files: the host is never held up
    struct A { Host* h; int post, copy; } a{&h, -1, -1};
    HANDLE t = CreateThread(nullptr, 0, [](void* p) -> DWORD {
        A* x = static_cast<A*>(p);
        x->post = x->h->Do(N3PG_DOWN);
        x->copy = x->h->Snap();
        return 0;
    }, &a, 0, nullptr);
    CHECK(t && WaitForSingleObject(t, 5000) == WAIT_OBJECT_0);
    ReleaseSRWLockExclusive(&ofpages::g_ui);
    if (t) CloseHandle(t);
    CHECK(a.post == N3PG_BUSY && a.copy == N3PG_BUSY);
    CHECK(h.p->post(h.session, h.gen + 9, N3PG_DOWN) == N3PG_STALE_GEN && h.p->post(h.session + 1, h.gen, N3PG_DOWN) == N3PG_STALE_SESSION);
    N3PageSnapshot bad{};
    CHECK(h.p->copy_snapshot(h.session, &bad, sizeof bad) == N3PG_BAD_VERSION);
    CHECK(h.p->detach(h.session) == N3PG_OK && h.Snap() == N3PG_STALE_SESSION);
}

// The kit's whole-list copy is passed on under the page lock; without one the table has none.
static bool g_lineLocked;
static int KitLines(uint64_t, uint64_t, uint32_t, uint32_t, N3PageLine*, uint32_t, uint32_t* total) {
    g_lineLocked = !TryAcquireSRWLockExclusive(&ofpages::g_ui);
    if (!g_lineLocked) ReleaseSRWLockExclusive(&ofpages::g_ui);
    *total = 7;
    return N3PG_OK;
}
static void WholeList() {
    const N3PageProvider kept = ofpages::g_provider[1];
    auto* const keptLines = ofpages::g_kitLines[1];
    N3PageProvider kit = kept;
    kit.copy_lines = nullptr;
    ofpages::Wrap<1>(kit);
    CHECK(!ofpages::g_provider[1].copy_lines);
    kit.copy_lines = &KitLines;
    ofpages::Wrap<1>(kit);
    uint32_t total = 0;
    CHECK(ofpages::g_provider[1].copy_lines(1, 1, 0, 0, nullptr, sizeof(N3PageLine), &total) == N3PG_OK && total == 7 && g_lineLocked);
    total = 0;
    AcquireSRWLockExclusive(&ofpages::g_ui);
    CHECK(ofpages::g_provider[1].copy_lines(1, 1, 0, 0, nullptr, sizeof(N3PageLine), &total) == N3PG_BUSY && total == 0);
    ReleaseSRWLockExclusive(&ofpages::g_ui);
    ofpages::g_provider[1] = kept;
    ofpages::g_kitLines[1] = keptLines;
}

int main() {
    ofpages::g_on = [] { return g_isOn; };
    ofpages::g_wake = [] { ++g_wakes; };
    ofpages::Init();
    ofpage::g_reset = {fakereset::Api(), fakereset::Api()->add(&ofpages::kReset), &ofpages::kReset};
    Outfits();
    LongList();
    Body();
    Texts();
    Refusals();
    WholeList();
    printf("of_pages_test: %s\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
