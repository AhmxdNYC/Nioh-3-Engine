// fake_training_kit.cpp - a mod with two tabs, "page.Training" and "page.Training.Player", for the walk over all pages in
// menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). It runs on the page runtime Training itself links in (common/page_kit.h, with
// its worker thread): ONE session for both tabs. fake_training_pages.c has a session per tab, which hid that the Player tab never opened.
#include <cstdio>
#include "../../common/page_kit.h"
namespace {
enum { kTraining = 1, kPlayer = 2, kBack = -5 };
int Items(int* out, int cap) {
    if (cap < 2) return 0;
    out[0] = pk::Page() == kPlayer ? 20 : 10; out[1] = kBack;
    return 2;
}
void Row(pk::Add& add, const int* it, int i, bool sel, const char* mark) {
    add(sel ? pk::cWhite : pk::cGray, sel, "%s %s", mark, it[i] == kBack ? "Back" : it[i] == 20 ? "Kit player row" : "Kit training row");
}
void Title(char* b, size_t n) { snprintf(b, n, "%s", pk::Page() == kPlayer ? "Kit player page" : "Kit training page"); }
void Change(int, int) {}
bool Act(int item) { return item == kBack && !pk::Trail().Back(pk::Sel()); }
const pk::Pages kPages = {"Training", 2, {{nullptr, "Training", kTraining}, {"Player", "Player", kPlayer}}, kBack, Items, Row, Title,
                          nullptr, nullptr, Change, Act, nullptr, nullptr, nullptr, nullptr, nullptr};
}  // namespace
// 1 = the page thread is busy (it holds the kit's lock) until 0; both from the test's own thread
extern "C" __declspec(dllexport) void fake_kit_busy(int on) {
    if (on) AcquireSRWLockExclusive(&pk::detail::S().lock); else ReleaseSRWLockExclusive(&pk::detail::S().lock);
}
extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) { return pk::Start(&kPages, core, nullptr) == 2; }
