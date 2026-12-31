// reset_test.cpp - the "reset" service (shared/reset_svc.h) and its rules (shared/reset_calc.h): counting, the question, the refusal, who is asked. No menu.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "../../../common/tests/reset_fake.h"
#include "../../../common/reset_client.h"

static int g_bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); ++g_bad; } } while (0)

static int g_a[2] = {5, 1}, g_b = 1, g_rows = 2, g_menu = 3, g_calls;  // 5 is the default of a[0], 1 of a[1], 0 of the rest
static const char* g_busy;
static int32_t ADiffer(int32_t p) { return p == 0 ? (g_a[0] != 5) + (g_a[1] != 1) : p == 1 ? g_a[0] != 5 : p == 2 ? g_a[1] != 1 : -1; }
static int32_t AReset(int32_t p) { ++g_calls; if (p != 2) g_a[0] = 5; if (p != 1) g_a[1] = 1; return 0; }
static int32_t BDiffer(int32_t p) { return p ? -1 : g_b != 0; }
static int32_t BReset(int32_t) { ++g_calls; return 1; }  // cannot save
static const char* ABusy() { return g_busy; }
static const N3ResetOwner kA = {sizeof kA, 0, "Alpha", "Alpha Mod", "Your scores stay.", ADiffer, AReset, ABusy};
static const N3ResetOwner kB = {sizeof kB, N3RESET_F_HARMLESS, "Beta", "Beta", nullptr, BDiffer, BReset, nullptr};

int main() {
    using namespace resetsvc;
    const N3ResetApi* api = fakereset::Api();
    char s[320];
    CHECK(api->hdr.version == N3_RESET_VERSION && api->hdr.size == sizeof *api);
    N3ResetOwner bad = kA;
    bad.reset = nullptr;
    CHECK(!api->add(nullptr) && !api->add(&bad));
    const int a = api->add(&kA), b = api->add(&kB);
    CHECK(a == 1 && b == 2 && api->add(&kA) == a);  // again: replaced, not a second one
    N3Reset c = {api, a, &kA};
    CHECK(N3ResetHas(&c, 0) && N3ResetHas(&c, 1) && !N3ResetHas(&c, 7));
    CHECK(!strcmp(N3ResetLabel(&c, 0), "Reset this mod") && !strcmp(N3ResetLabel(&c, 1), "Reset this page") && !strcmp(N3ResetValue(&c, 1), "A: reset"));
    CHECK(strstr(N3ResetHelp(&c, 0), "Hotkeys are separate") && strstr(api->text(N3RESET_ALL, N3RESET_HELP), "Saves, scores, trials, codes and outfits stay") && !api->text(9, 0)[0]);
    N3Reset none = {nullptr, 0, &kA};
    CHECK(!N3ResetHas(&none, 0) && !N3ResetLabel(&none, 0)[0] && N3ResetPress(&none, 0, s, sizeof s) == N3RESET_REFUSED);

    // a page: at once, only that page
    CHECK(api->press(a, 1, s, sizeof s) == N3RESET_SAME && strstr(s, "default already") && !g_calls);
    g_a[0] = 9; g_a[1] = 9;
    CHECK(api->press(a, 1, s, sizeof s) == N3RESET_DONE && g_a[0] == 5 && g_a[1] == 9 && strstr(s, "1 setting reset"));
    // the whole mod: asks, and only the second press does it. No manifest rows in this fake
    CHECK(api->press(a, 0, s, sizeof s) == N3RESET_ASK && g_a[1] == 9 && !strcmp(s, "Alpha Mod: 1 setting to reset. Press A again. Hotkeys stay. Your scores stay."));
    CHECK(api->press(a, 0, s, sizeof s) == N3RESET_DONE && g_a[1] == 1);
    CHECK(api->press(a, 0, s, sizeof s) == N3RESET_SAME);
    // another mod's press in between: asked again
    g_a[0] = 9;
    CHECK(api->press(a, 0, s, sizeof s) == N3RESET_ASK && api->press(b, 0, s, sizeof s) == N3RESET_ASK && api->press(a, 0, s, sizeof s) == N3RESET_ASK && g_a[0] == 9);
    // too late
    { resetcalc::Ask q; CHECK(!q.Press("x", 100) && !q.Press("x", 100 + resetcalc::kAskMs) && q.Press("x", 101 + resetcalc::kAskMs)); }

    // the menu's part
    g_host.differ = [](const char* m) { return !m ? g_rows : !strcmp(m, "Alpha") ? 1 : 0; };
    g_host.reset = [](const char* m) { if (!m) g_rows = 0; return 0; };
    g_host.menuDiffer = [] { return g_menu; };
    g_host.menuReset = [] { g_menu = 0; return 0; };
    DropAsk();
    CHECK(PressMod("ALPHA", nullptr, s, sizeof s) == N3RESET_ASK);  // no rows by that spelling: the menu's list decides, the owner is found
    DropAsk();
    CHECK(PressMod("Alpha", nullptr, s, sizeof s) == N3RESET_ASK && strstr(s, "Alpha Mod: 2 settings to reset"));
    CHECK(PressMod("Gamma", "Gamma Mod", s, sizeof s) == N3RESET_SAME);

    // everything: rows 2, the menu 3, Alpha 1, Beta 1 (which cannot save)
    CHECK(PressAll(s, sizeof s) == N3RESET_ASK && strstr(s, "7 settings of your mods to reset") && g_rows == 2);
    CHECK(PressAll(s, sizeof s) == N3RESET_PART && !strcmp(s, "6 reset, 1 could not be saved. Try again.") && !g_rows && !g_menu && g_a[0] == 5);

    // refused: a run is on. A harmless owner's own page and mod still work
    g_a[0] = 9; g_rows = 2; g_calls = 0;
    fakereset::g_run = true;
    CHECK(api->press(a, 1, s, sizeof s) == N3RESET_REFUSED && !strcmp(s, resetcalc::kBlocked) && api->press(a, 0, s, sizeof s) == N3RESET_REFUSED && PressAll(s, sizeof s) == N3RESET_REFUSED && !g_calls && g_rows == 2);
    CHECK(PressMod("Gamma", nullptr, s, sizeof s) == N3RESET_REFUSED && api->press(b, 0, s, sizeof s) == N3RESET_ASK);
    // asked before the run, pressed again in it: refused, and after the run it asks once more
    fakereset::g_run = false;
    CHECK(api->press(a, 0, s, sizeof s) == N3RESET_ASK);
    fakereset::g_run = true;
    CHECK(api->press(a, 0, s, sizeof s) == N3RESET_REFUSED);
    fakereset::g_run = false;
    CHECK(api->press(a, 0, s, sizeof s) == N3RESET_ASK && g_a[0] == 9);
    // an owner's own reason stops its page and "all"
    g_busy = "Not now: a boss fight is on.";
    CHECK(api->press(a, 1, s, sizeof s) == N3RESET_REFUSED && !strcmp(s, g_busy) && PressAll(s, sizeof s) == N3RESET_REFUSED && !strcmp(s, g_busy) && g_rows == 2);
    CHECK(api->press(99, 0, s, sizeof s) == N3RESET_REFUSED && api->press(a, 1, nullptr, 0) == N3RESET_REFUSED);
    // every text fits a page's message line (160) and is plain ASCII
    g_busy = nullptr;
    char q[400];
    resetcalc::SayAsk(q, sizeof q, 999, "A mod with a rather long name 123", nullptr);
    CHECK(strlen(q) < 160);
    resetcalc::SayAsk(q, sizeof q, 999, "Roguelike", "Your run code, records, Embers, upgrades and the Fight options stay.");  // the longest one
    CHECK(strlen(q) < 160);
    for (int r = 0; r < 3; ++r) for (int p = 0; p < 3; ++p) for (const char* t = resetcalc::Text(r, p); *t; ++t) CHECK(*t >= 32 && *t < 127);
    // the book is full: refused, nothing written past it
    { static resetcalc::Book k; static char names[64][8]; int ok = 0; N3ResetOwner o = kB; for (int i = 0; i < 64; ++i) { snprintf(names[i], 8, "m%d", i); o.mod = names[i]; ok += resetcalc::Add(k, &o) > 0; } CHECK(ok == resetcalc::kOwners && k.n == ok); }
    printf(g_bad ? "reset_test: %d FAILED\n" : "reset_test: ok\n", g_bad);
    return g_bad != 0;
}
