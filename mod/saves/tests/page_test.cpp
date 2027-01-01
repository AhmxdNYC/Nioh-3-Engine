// page_test.cpp - the Saves page against the record of Engine Fix's old one (page_before.txt), then the rules the record cannot
// show: the second press runs out after 5 seconds, off = no page, a closing menu, more slots than one snapshot holds.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "page_script.h"
#define SAVES_FAKE_SAVEFILES
#include "../savespage.cpp"
#include <fstream>
#include <sstream>

static int g_checks = 0, g_bad = 0;
#define CHECK(x) do { ++g_checks; if (!(x)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static uint64_t g_now = 100000;
static uint64_t Clock() { return g_now; }

// Reads the page the way Engine Fix's host does (snapshot v4) and writes it in the record's form.
struct Host {
    const N3PageProvider* p = savespage::Provider();
    uint64_t session = 0;
    N3PageSnapshotV4 s{};
    std::string out;
    int Copy() {
        memset(&s, 0, sizeof s);
        auto* v2 = reinterpret_cast<N3PageSnapshot*>(&s);
        v2->size = sizeof s;
        v2->version = N3PAGES_SNAPSHOT_VERSION_TALL;
        return p->copy_snapshot(session, v2, sizeof s);
    }
    const N3PageSnapshot& V2() const { return reinterpret_cast<const N3PageSnapshot&>(s); }
    int Post(uint32_t a) { Copy(); return p->post(session, V2().generation, a); }
    void Open() { Post(N3PG_OPEN); }
    void Key(int d) { Post(d == 0 ? N3PG_ACCEPT : d < 0 ? N3PG_LEFT : N3PG_RIGHT); }
    void Down(int n) { while (n-- > 0) Post(N3PG_DOWN); }
    const N3PageRow& Line(uint32_t i) const { return i < N3PAGES_MAX_ROWS ? V2().rows[i] : s.more_rows[i - N3PAGES_MAX_ROWS]; }
    uint32_t ValueColor(uint32_t i) const {
        return i < N3PAGES_MAX_ROWS ? reinterpret_cast<const N3PageSnapshotV3&>(s).value_color[i] : s.more_value_color[i - N3PAGES_MAX_ROWS];
    }
    void Show(const char* title) {
        Copy();
        char b[512];
        uint32_t notes = s.row_count;  // where the notes start (N3PG_CAP_NOTES)
        for (uint32_t i = 1; i < s.row_count; ++i) if (!strcmp(Line(i).text, " \t")) notes = i;
        std::string help;
        const bool longHelp = V2().footer[0] == '\n';
        out += std::string("# ") + title + "\ntitle: " + Line(0).text + "\n";
        for (uint32_t i = 1; i < s.row_count; ++i) {
            const std::string t = Line(i).text;
            const size_t tab = t.find('\t');
            const uint32_t c = Line(i).color & 0xFFFFFF;
            if (tab != std::string::npos && tab + 1 < t.size())
                snprintf(b, sizeof b, "row: %s%s | %s | %06X %06X\n", Line(i).selected ? "> " : "  ", t.substr(0, tab).c_str(), t.c_str() + tab + 1, c, ValueColor(i) & 0xFFFFFF);
            else if (i == notes) continue;                                              // the gap above the notes
            else if (longHelp && i > notes && c == 0xDEE9EF) { help += (help.empty() ? "" : " ") + t.substr(0, tab); continue; }  // too long for the footer
            else snprintf(b, sizeof b, "note: %s | %06X\n", t.substr(0, tab).c_str(), c);
            out += b;
        }
        out += std::string("help: ") + help + V2().footer + "\n";
        for (const auto& c : savefiles::fCalls) out += "call: " + c + "\n";
        savefiles::fCalls.clear();
    }
};

static std::string Before(const char* path) {  // the record; its " | " between the two help sentences is a line break here
    std::ifstream f(path);
    std::string line, all;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == ';') continue;
        if (!line.compare(0, 6, "help: ")) { const size_t at = line.find(" | "); if (at != std::string::npos) line.replace(at, 3, "\n"); }
        all += line + "\n";
    }
    return all;
}

int main(int argc, char** argv) {
    volatile long on = 1;
    savespage::Init(&on, &Clock);
    Host h;
    CHECK(h.p->attach(7, &h.session) == N3PG_OK);
    PlayPageScript(h);
    const std::string want = argc > 1 ? Before(argv[1]) : "";
    CHECK(want.size() > 2000);
    if (h.out != want) {
        ++g_bad;
        std::istringstream a(want), b(h.out);
        std::string x, y;
        for (int n = 1; n < 1000; ++n) {
            const bool ax = !!std::getline(a, x), by = !!std::getline(b, y);
            if (!ax && !by) break;
            if (!ax) x.clear();
            if (!by) y.clear();
            if (x != y) printf("line %d\n  before: %s\n  now:    %s\n", n, x.c_str(), y.c_str());
        }
    }

    using namespace savefiles;
    // the second press runs out after 5 seconds
    fNote = "ok"; fActive = 1; fLiveOk = true; fCalls.clear();
    h.Open(); fCalls.clear();
    h.Key(0); g_now += 5000; h.Key(0);
    CHECK(fCalls.empty());
    g_now += 4999; h.Key(0);
    CHECK(fCalls.size() == 1 && fCalls[0] == "import Backup-20261221-101112-123");
    fCalls.clear();
    // leaving the tab forgets a first press
    h.Key(0); h.Post(N3PG_CLOSE); h.Post(N3PG_RESUME); fCalls.clear(); h.Key(0);
    CHECK(fCalls.empty());
    // no idle title (a character is loaded): one line, no help, nothing can be pressed
    fAllowed = false; h.Open(); fCalls.clear(); h.Copy();
    CHECK(!strcmp(h.Line(1).text, "Go back to the title screen to manage your saves.\t") && h.s.row_count == 3 && !strcmp(h.Line(2).text, " \t"));
    for (uint32_t i = 0; i < h.s.row_count; ++i) CHECK(!h.Line(i).selected);
    CHECK(!strcmp(h.V2().footer, "\n") || !h.V2().footer[0]);
    for (int i = 0; i < 9; ++i) { h.Key(0); h.Key(0); h.Key(1); h.Down(1); }
    CHECK(fCalls.empty());
    // the title comes while the page is open: the list is read again, once
    fAllowed = true; h.Copy(); h.Copy();
    CHECK(fCalls.size() == 1 && fCalls[0] == "refresh" && h.s.row_count > 5);
    // a first press at the title is no first press in the world
    fCalls.clear(); h.Key(0); fAllowed = false; h.Copy(); h.Key(0); CHECK(fCalls.empty());
    fAllowed = true; h.Copy(); fCalls.clear(); h.Key(0); CHECK(fCalls.empty()); fAllowed = false; h.Copy();
    // no title will ever do: why
    fBlocked = "Not possible"; h.Copy(); CHECK(!strcmp(h.Line(1).text, "Not possible\t")); fBlocked = nullptr;
    // an operation that runs keeps its Cancel
    fPending = true; h.Copy(); CHECK(!strncmp(h.Line(1).text, "Cancel queued save", 18) && h.Line(1).selected); fPending = false;
    fAllowed = true;
    // more saves than one snapshot holds: every one can be reached
    fSlots.clear();
    for (int i = 0; i < 64; ++i) fSlots.push_back("Save " + std::to_string(i));
    fActive = -1; h.Open(); h.Down(63); fCalls.clear(); h.Key(0); h.Key(0);
    CHECK(fCalls.size() == 1 && fCalls[0] == "import Save 63");
    h.Open(); h.Down(66); h.Copy();
    bool last = false;
    for (uint32_t i = 0; i < h.s.row_count; ++i) last |= h.Line(i).selected && !strncmp(h.Line(i).text, "Open saves folder", 17);
    CHECK(last);
    // the title reloads: the page asks the host to close the menu; the next visit is a fresh one
    savespage::CloseMenu(); h.Copy();
    CHECK((h.V2().flags & N3PG_F_CLOSE_REQ) && !(h.V2().flags & N3PG_F_OPEN));
    h.Open(); h.Copy();
    CHECK(!(h.V2().flags & N3PG_F_CLOSE_REQ) && (h.V2().flags & N3PG_F_OPEN));
    // the same while another tab is on screen (this page is closed)
    h.p->post(h.session, 0, N3PG_CLOSE); h.Copy();
    CHECK(!(h.V2().flags & (N3PG_F_CLOSE_REQ | N3PG_F_OPEN)));
    savespage::CloseMenu(); h.Copy();
    CHECK((h.V2().flags & N3PG_F_CLOSE_REQ) && !(h.V2().flags & N3PG_F_OPEN));
    h.Open(); h.Copy();
    CHECK(!(h.V2().flags & N3PG_F_CLOSE_REQ));
    // off: no page, no action; closing still works; on again it is back
    fCalls.clear(); on = 0; savespage::Off();
    uint64_t other = 0;
    CHECK(h.p->attach(7, &other) == N3PG_UNAVAILABLE);
    CHECK(h.Copy() == N3PG_UNAVAILABLE);
    CHECK(h.p->post(h.session, 0, N3PG_ACCEPT) == N3PG_UNAVAILABLE && h.p->post(h.session, 0, N3PG_CLOSE) == N3PG_OK);
    CHECK(fCalls.empty());
    on = 1; h.Open(); CHECK(h.Copy() == N3PG_OK && (h.V2().flags & N3PG_F_OPEN));
    // what the menu's other pages show while an operation runs
    N3PageLine l[N3PAGES_MAX_NOTES];
    uint32_t n = 9;
    auto Notes = [&] { memset(l, 0, sizeof l); savespage::UpdateNotes(); return h.p->menu_notes(l, N3PAGES_MAX_NOTES, sizeof l[0], &n); };
    fPending = false; fProgress = -1;
    CHECK(Notes() == N3PG_OK && n == 0);
    fPending = fLive = true; fProgress = 40; fStage = "Step 1/3: copying the save in (X)"; fNote = "Importing X at the title...";
    CHECK(Notes() == N3PG_OK && n == 4 && !strcmp(l[0].row.text, "Switching save: [########------------] 40%") && l[0].row.color == 0xB0D98A);
    CHECK(fStage == l[1].row.text && fNote == l[2].row.text && !strcmp(l[3].row.text, "Applies live: the title reloads on its own, no quit needed."));
    fLive = false; fProgress = -1;
    CHECK(Notes() == N3PG_OK && n == 2 && !strcmp(l[1].row.text, "Runs now at the title; no quit needed."));
    CHECK(h.p->menu_notes(l, 1, sizeof l[0], &n) == N3PG_OK && n == 1);
    CHECK(h.p->menu_notes(l, 4, 8, &n) == N3PG_BAD_ARG);
    on = 0; savespage::Off(); CHECK(h.p->menu_notes(l, 4, sizeof l[0], &n) == N3PG_UNAVAILABLE && n == 0);
    on = 1; fPending = false;
    CHECK(Notes() == N3PG_OK && n == 0);
    if (g_bad) { printf("FAILED: %d\n", g_bad); return 1; }
    printf("ALL PASSED: the page equals the record, %d more checks\n", g_checks);
    return 0;
}
