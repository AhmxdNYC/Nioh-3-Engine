// savespage.cpp - see savespage.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "../shared/page_kit.h"
#ifndef SAVES_FAKE_SAVEFILES  // tests/page_test.cpp brings made-up answers
#include "savefiles.h"
#endif
#include "savespage.h"

namespace savespage {
namespace {

enum : int { kFiles = 1, kSelected = 2 };  // pages: "Save files", "Selected save"
enum : int { kCancel = 1, kBackup, kRefresh, kOpen, kSwitch, kLive, kBack, kSlotFirst = 100 };
constexpr uint32_t kWhite = 0x00DEE9EFu, kCyan = 0x00B8C4CEu, kGreen = 0x00B0D98Au, kGray = 0x0098A3AAu;  // the menu's text colors
constexpr uint64_t kConfirmMs = 5000;  // the second press must come within this time

SRWLOCK g_lock = SRWLOCK_INIT;
volatile long* g_on = nullptr;
uint64_t (*g_clock)() = nullptr;
N3Pk g_kit;
std::string g_name;      // the save picked on the first page
int g_confirm = 0;       // row id waiting for its second press
uint64_t g_confirmAt = 0;
bool g_away = false;     // the page was shown away from the title: the list is read again when the title is there

struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};
uint64_t Now() { return g_clock ? g_clock() : GetTickCount64(); }
bool On() { return !g_on || *g_on != 0; }
bool Armed(int id) { return g_confirm == id && Now() - g_confirmAt < kConfirmMs; }
void Arm(int id) { g_confirm = id; g_confirmAt = Now(); }

// Nothing can be done now: no row, one line, no help.
bool Away() { return !savefiles::Pending() && !savefiles::Allowed(); }

// ---- help: what the row does, then how it applies
struct Help { char what[240], effect[112]; };
Help HelpFor(int id) {
    Help h{};
    if (id == kBack) {
        snprintf(h.what, sizeof h.what, "Return to the parent menu.");
        snprintf(h.effect, sizeof h.effect, "Settings keep their current values when you change pages.");
        return h;
    }
    if (Away()) return h;
    snprintf(h.what, sizeof h.what, "%s", savefiles::Pending() ? "Cancel stops the pending save operation." : savefiles::Note());
    snprintf(h.effect, sizeof h.effect, "%s", g_confirm && Now() - g_confirmAt < kConfirmMs
             ? "Press again to confirm. Then close this menu and Quit the game normally."
             : "Live import refreshes the title now. Switch after Quit waits for normal exit.");
    return h;
}
// The footer is "what\nhow it applies" (pages v5).
constexpr size_t kFooterCap = sizeof(N3PageSnapshot::footer);
bool FitsFooter(const Help& h) { return strlen(h.what) + 1 + strlen(h.effect) < kFooterCap; }

// ---- rows. A line ends with a tab so the host never splits it at a ": " of its own.
void Line(N3PkSink* s, uint32_t color, const char* text) { n3pk_note(s, color, "%.110s\t", text); }
constexpr size_t kNoteCols = 84;  // the normal width of the menu
void Row(N3PkSink* s, int id, const char* label, const char* hint) { n3pk_row_vc(s, id, kWhite, label, hint, kCyan); }

// A running operation: what it does and how far it is. On this page, and on every page of the menu itself (menu_notes).
struct NoteList { N3PageLine line[N3PAGES_MAX_NOTES]; uint32_t n; };
void Running(NoteList& o) {
    auto add = [&](uint32_t color, const char* text) {
        N3PageLine& l = o.line[o.n++];
        snprintf(l.row.text, sizeof l.row.text, "%.110s", text);
        l.row.color = color;
    };
    char st[96];
    const int pr = savefiles::Progress(st, sizeof st);
    if (pr >= 0) {
        char bar[21], ln[128];
        for (int i = 0; i < 20; ++i) bar[i] = i < pr * 20 / 100 ? '#' : '-';
        bar[20] = 0;
        snprintf(ln, sizeof ln, "Switching save: [%s] %d%%", bar, pr);
        add(kGreen, ln);
        add(kCyan, st);
    }
    if (savefiles::Pending()) {
        add(kCyan, savefiles::Note());
        add(kWhite, savefiles::LivePending() ? "Applies live: the title reloads on its own, no quit needed."
                    : savefiles::Native() ? "Runs now at the title; no quit needed." : "Applies after you quit the game.");
    }
}
SRWLOCK g_noteLock = SRWLOCK_INIT;  // held for a copy only, so the menu always gets an answer
NoteList g_notes{};

// The notes under the list. They start after the " " line (N3PG_CAP_NOTES).
void Tail(N3Pk* k, int page, N3PkSink* s) {
    Line(s, kWhite, " ");
    if (page == kFiles && !Away()) Line(s, kCyan, "Choose save data  ([x] = in use)");
    if (page == kSelected && !g_name.empty()) Line(s, kCyan, g_name.c_str());
    NoteList run{};
    Running(run);
    for (uint32_t i = 0; i < run.n; ++i) Line(s, run.line[i].row.color, run.line[i].row.text);
    const bool onBack = k->depth > 0 && k->sel[k->depth - 1] == kBack;
    const Help h = HelpFor(onBack ? kBack : kCancel);
    if (!FitsFooter(h))  // a long result: its own lines, and the footer keeps the second sentence
        for (const char* t = h.what; *t;) {
            size_t n = strlen(t);
            if (n > kNoteCols) for (n = kNoteCols; n > 1 && t[n] != ' ';) --n;
            n3pk_note(s, kWhite, "%.*s\t", (int)n, t);
            for (t += n; *t == ' ';) ++t;
        }
}

void Rows(N3Pk* k, int page, N3PkSink* s) {
    Guard g;
    n3pk_title(s, "%s", page == kSelected ? "Selected save" : "Save files");
    if (Away()) { g_away = true; g_confirm = 0; }  // a first press does not wait for the next title
    else if (g_away && !savefiles::Pending()) { g_away = false; savefiles::RefreshSlots(); }
    if (savefiles::Pending()) {
        Row(s, kCancel, "Cancel queued save", "A: select");
    } else if (savefiles::Allowed()) {
        if (page == kFiles) {
            for (int i = 0; i < savefiles::SlotCount(); ++i) {
                char t[96];
                const bool used = savefiles::IsActive(i);
                snprintf(t, sizeof t, "%s%s%s", used ? "[x] " : "[ ] ", savefiles::SlotName(i), used ? " in use" : "");
                Row(s, kSlotFirst + i, t, "A: switch to this save");
            }
            Row(s, kBackup, "Back up current save", "A: select");
            Row(s, kRefresh, "Refresh saved slots", "A: select");
            Row(s, kOpen, "Open saves folder", "A: select");
        } else if (!g_name.empty()) {
            Row(s, kSwitch, "Switch after Quit", "A: select");
            if (savefiles::LiveAvailable()) Row(s, kLive, "Import now, refresh title", "A: select");
        }
    } else {
        const char* why = savefiles::Blocked();
        Line(s, kWhite, why ? why : "Go back to the title screen to manage your saves.");
    }
    if (page == kSelected) {
        const bool here = k->depth > 0 && k->sel[k->depth - 1] == kBack;
        n3pk_row_vc(s, kBack, here ? kWhite : kGray, "Back", "B", kCyan);
    }
    Tail(k, page, s);
}

const char* Footer(N3Pk*, int, int id) {
    static char out[kFooterCap];  // under the kit's lock
    Guard g;
    const Help h = HelpFor(id);
    snprintf(out, sizeof out, "%s\n%s", FitsFooter(h) ? h.what : "", h.effect);
    return out;
}

// ---- presses. Left / Right never act; on the two-press rows they take the first press back.
void PickSlot(N3Pk* k, int id) {
    if (savefiles::Pending() || !savefiles::ActionAllowed("select-named-save")) return;
    const int i = id - kSlotFirst;
    const char* name = savefiles::SlotName(i);
    if (!*name || savefiles::IsActive(i)) return;
    if (!Armed(id)) { Arm(id); return; }
    g_name = name;
    g_confirm = 0;
    if (savefiles::LiveAvailable()) savefiles::QueueLive(name);
    else n3pk_push(k, kSelected);
}
void BackupOrSwitch(int id, bool press) {
    if (!press || savefiles::Pending() || !savefiles::ActionAllowed(id == kBackup ? "confirm-backup" : "confirm-switch")) { g_confirm = 0; return; }
    if (!Armed(id)) { Arm(id); return; }
    if (id == kBackup) savefiles::QueueNewBackup();
    else if (!g_name.empty()) savefiles::QueueNamed(g_name.c_str(), false);
    g_confirm = 0;
}
void Act(N3Pk* k, int, int id, uint32_t action) {
    Guard g;
    const bool press = action == N3PG_ACCEPT;
    if (id == kBack) { if (press) n3pk_pop(k); return; }
    if (id >= kSlotFirst) { if (press) PickSlot(k, id); return; }
    switch (id) {
        case kCancel: if (press) { savefiles::CancelPending(); g_confirm = 0; } break;
        case kLive: if (press && !savefiles::Pending() && !g_name.empty()) savefiles::QueueLive(g_name.c_str()); g_confirm = 0; break;
        case kOpen: if (press) savefiles::OpenFolder(); break;
        case kRefresh: if (press && !savefiles::Pending()) { savefiles::RefreshSlots(); g_confirm = 0; } break;
        case kBackup:
        case kSwitch: BackupOrSwitch(id, press); break;
        default: break;
    }
}
void Entered() {
    Guard g;
    if (!savefiles::Pending() && !savefiles::ActionAllowed("open-menu")) return;
    g_confirm = 0;
    g_name.clear();
    if (!savefiles::Pending()) { g_away = false; savefiles::RefreshSlots(); }
}

// ---- the provider: page_kit.h, plus "off = unavailable" and the slot list read again each time the tab is entered
const N3PkDef kDef = {Rows, Act, Footer, kFiles};
int PAttach(uint64_t host, uint64_t* session) { return On() ? n3pk_attach(&g_kit, host, session) : N3PG_UNAVAILABLE; }
int PDetach(uint64_t session) { return n3pk_detach(&g_kit, session); }
int PPost(uint64_t session, uint64_t generation, uint32_t action) {
    if (!On() && action != N3PG_CLOSE) return N3PG_UNAVAILABLE;
    const bool enter = action == N3PG_OPEN || action == N3PG_RESUME;
    // the tab always opens on its first page (RESUME = the menu was closed here: the row is kept)
    if (action == N3PG_RESUME && g_kit.depth > 1) action = N3PG_OPEN;
    const int r = n3pk_post(&g_kit, session, generation, action);
    if (enter && r == N3PG_OK) Entered();
    return r;
}
int PCopy(uint64_t session, N3PageSnapshot* out, uint32_t bytes) { return On() ? n3pk_copy(&g_kit, session, out, bytes) : N3PG_UNAVAILABLE; }
int PLines(uint64_t session, uint64_t generation, uint32_t first, uint32_t count, N3PageLine* out, uint32_t bytes, uint32_t* total) {
    return On() ? n3pk_lines(&g_kit, session, generation, first, count, out, bytes, total) : N3PG_UNAVAILABLE;
}
int PNotes(N3PageLine* out, uint32_t cap, uint32_t bytes, uint32_t* n) {
    if (!out || !n || bytes < (uint32_t)sizeof(N3PageLine)) return N3PG_BAD_ARG;
    *n = 0;
    if (!On()) return N3PG_UNAVAILABLE;
    AcquireSRWLockShared(&g_noteLock);
    for (uint32_t i = 0; i < g_notes.n && i < cap; ++i) memcpy(reinterpret_cast<char*>(out) + (size_t)i * bytes, &g_notes.line[(*n)++], sizeof(N3PageLine));
    ReleaseSRWLockShared(&g_noteLock);
    return N3PG_OK;
}
const N3PageProvider kProvider = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "Saves", "Saves",
                                  N3PAGES_REQUIRED_CAPS | N3PG_CAP_VALUE_COLOR | N3PG_CAP_TALL | N3PG_CAP_LIST | N3PG_CAP_NOTES, 0,
                                  PAttach, PDetach, PPost, PCopy, nullptr, nullptr, PLines, PNotes};

}  // namespace

void Init(volatile long* on, uint64_t (*clock)()) {
    g_on = on;
    g_clock = clock;
    n3pk_init(&g_kit, &kDef);
}
const N3PageProvider* Provider() { return &kProvider; }
void Lock() { AcquireSRWLockExclusive(&g_lock); }
bool TryLock() { return TryAcquireSRWLockExclusive(&g_lock) != 0; }
void Unlock() { ReleaseSRWLockExclusive(&g_lock); }
void UpdateNotes() {
    NoteList now{};
    if (On()) Running(now);
    AcquireSRWLockExclusive(&g_noteLock);
    g_notes = now;
    ReleaseSRWLockExclusive(&g_noteLock);
}
void CloseMenu() {
    AcquireSRWLockExclusive(&g_kit.lock);
    // also when the player went to another tab: the menu host closes the menu for a page that is not on screen, once per request
    n3pk_close_menu(&g_kit);
    ++g_kit.gen;
    ReleaseSRWLockExclusive(&g_kit.lock);
}
void Off() {
    AcquireSRWLockExclusive(&g_kit.lock);
    g_kit.open = 0;
    ++g_kit.gen;
    ReleaseSRWLockExclusive(&g_kit.lock);
    Guard g;
    g_confirm = 0;
    g_name.clear();
    UpdateNotes();
}

}  // namespace savespage
