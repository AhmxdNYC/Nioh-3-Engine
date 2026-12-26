// page_kit_long_test.cpp - every row of a long page can be reached and Back is always on it (common/page_kit.h), driven as the UI worker does: move, draw, accept.
// Build: py -m ziglang c++ -target x86_64-windows-gnu -std=c++17 mod/common/tests/page_kit_long_test.cpp -o page_kit_long_test.exe
#include "../page_kit.h"
#include "reset_fake.h"

static int g_fail = 0;
#define EXPECT(c) do { if (!(c)) { printf("FAIL line %d (%d rows, groups %d): %s\n", __LINE__, g_rows, g_groups, #c); ++g_fail; } } while (0)
constexpr int kBack = -5;
static int g_rows, g_groups, g_acted, g_changed, g_footer;

static int Items(int* out, int cap) {  // as the mods write it: what does not fit is dropped
    int n = 0;
    for (int i = 1; i <= g_rows; ++i) if (n < cap) out[n++] = i;
    pk::ResetRows([&](int id) { if (n < cap) out[n++] = id; }, 3);  // without an owner: no row
    pk::ResetRows([&](int id) { if (n < cap) out[n++] = id; }, 0);
    if (n < cap) out[n++] = kBack;
    return n;
}
static void Row(pk::Add& add, const int* it, int i, bool sel, const char* mk) { add(pk::cGray, sel, it[i] == kBack ? "%s Back" : "%s Row %d", mk, it[i]); }
static void Title(char* b, size_t n) { snprintf(b, n, "Long"); }
static void Footer(char* b, size_t n, const int* it, int) { g_footer = pk::Sel() >= 0 ? it[pk::Sel()] : 0; snprintf(b, n, "%d", g_footer); }
static const char* Group(int item) {  // g_groups headers, 3 rows under each, the rest under the last
    static const char* const names[] = {"One", "Two", "Three", "Four", "Five"};
    const int g = (item - 1) / 3;
    return !g_groups || item == kBack ? nullptr : names[g < g_groups ? g : g_groups - 1];
}
static void Change(int item, int) { g_changed = item; }
static bool Act(int item) { g_acted = item; return false; }
static const pk::Pages kPages = {"Test", 1, {{nullptr, "Test", 1}}, kBack, Items, Row, Title, Footer, Group, Change, Act};

// What the player sees and gets with the cursor where it is.
static void Here(int item) {
    N3PageRow rows[pk::kMaxRows]{}; char footer[240], want[32];
    const int n = pk::Fill(rows, pk::kMaxRows, footer, sizeof footer);
    int marked = 0, at = -1, back = 0;
    for (int i = 0; i < n; ++i) { if (rows[i].selected) { ++marked; at = i; } back += !strcmp(rows[i].text + 1, " Back") || !strncmp(rows[i].text + 1, " Back ", 6); }
    EXPECT(back == 1);  // the way out, wherever the cursor is
    for (int i = 0; i < n; ++i) EXPECT(!strstr(rows[i].text, "Mod menu") && !strstr(rows[i].text, " Close"));  // no such rows on any page
    snprintf(want, sizeof want, item == kBack ? "> Back" : "> Row %d", item);
    EXPECT(n <= pk::kMaxRows && marked == 1 && at >= 0 && !strncmp(rows[at].text, want, strlen(want)));
    EXPECT(g_footer == item);
    g_acted = g_changed = 0;
    pk::detail::Accept(); EXPECT(g_acted == item);
    pk::detail::Change(1); EXPECT(g_changed == item);
}
static void Page(int rows, int groups) {
    g_rows = rows; g_groups = groups;
    pk::detail::OpenTab(0, false);
    for (int i = 1; i <= rows; ++i) { Here(i); pk::detail::Move(1); }  // Down through all of it
    Here(kBack);
    pk::detail::Move(1); Here(1);                                    // and round again
    pk::detail::Move(-1); Here(kBack);                                 // Up from the top
    pk::detail::Move(-1); Here(rows);
    pk::Sel() = 0;
    for (int i = 0; i < rows / 10 + 1; ++i) pk::detail::Move(10);      // Page Down stops at the end
    Here(kBack);
}
// The reset rows (shared/abi/reset_abi.h): the kit draws, explains and runs them; the mod's own callbacks never see their ids.
static int g_off = 2;
static int32_t Differ(int32_t page) { return page == 0 || page == 3 ? g_off : -1; }
static int32_t Reset(int32_t) { g_off = 0; return 0; }
static void ResetRows() {
    static const N3ResetOwner owner = {sizeof owner, 0, "Test", "Long", nullptr, Differ, Reset, nullptr};
    N3Reset& r = pk::detail::S().reset;
    r.api = fakereset::Api(); r.id = r.api->add(&owner); r.owner = &owner;
    g_rows = 3; g_groups = 0;
    pk::detail::OpenTab(0, false);
    for (int i = 0; i < 3; ++i) pk::detail::Move(1);
    N3PageRow rows[pk::kMaxRows]{}; char footer[240];
    const auto shows = [&](const char* label) {
        const int n = pk::Fill(rows, pk::kMaxRows, footer, sizeof footer);
        for (int i = 0; i < n; ++i) if (rows[i].selected) return strstr(rows[i].text, label) != nullptr;
        return false;
    };
    g_acted = g_changed = 0;
    EXPECT(shows("Reset this page") && footer[0]);
    pk::detail::Change(1); EXPECT(g_off == 2);     // Left / Right do nothing
    fakereset::g_run = true; pk::detail::Accept(); EXPECT(g_off == 2);  // not during a run
    fakereset::g_run = false; pk::detail::Accept(); EXPECT(g_off == 0);
    g_off = 2; pk::detail::Move(1);
    EXPECT(shows("Reset this mod"));
    pk::detail::Accept(); EXPECT(g_off == 2);      // asks first
    pk::detail::Accept(); EXPECT(g_off == 0);
    pk::detail::Move(1); EXPECT(shows("Back"));
    EXPECT(!g_acted && !g_changed);
}
// around the edges: 23 lines are title, the headers, the rows and Back
static const int kSizes[] = {1, 8, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 27, 28, 60, 300};
int main(void) {
    pk::detail::S().pages = &kPages;
    for (int groups = 0; groups <= 5; ++groups) for (int rows : kSizes) Page(rows, groups);
    ResetRows();
    printf("page_kit_long_test: %s\n", g_fail ? "FAILED" : "PASS");
    return g_fail != 0;
}
