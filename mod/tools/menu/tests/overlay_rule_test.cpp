// overlay_rule_test.cpp - when a mod's overlay hides (menu/overlay_rule.h): game menu x mod menu x both switches x "the menu shows that
// mod's own page". No game.   py -I mod/tools/menu/tests/run_overlay_rule.py (also in build.bat)
#include <cstdio>

#include "../menu/overlay_rule.h"

static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    using ovrule::Hide;
    for (int bits = 0; bits < 32; ++bits) {
        const bool game = bits & 1, inGame = bits & 2, menu = bits & 4, inMod = bits & 8, own = bits & 16;
        const bool want = menu ? (inMod ? !own : false) : (game ? inGame : false);
        CHECK(Hide({game, inGame, menu, inMod}, own) == want);
    }
    // the cases by name
    CHECK(!Hide({false, true, false, true}, false));  // playing
    CHECK(Hide({true, true, false, true}, false) && !Hide({true, false, false, true}, false));   // game menu, switch on / off
    CHECK(Hide({false, true, true, true}, false) && !Hide({false, true, true, false}, false));   // mod menu, switch on / off
    CHECK(!Hide({false, true, true, true}, true) && !Hide({true, true, true, true}, true));      // the mod's own page: the player places it
    CHECK(Hide({true, true, false, true}, true));     // the page counts only while the menu is open

    // who asks is known by its code: this program and a DLL
    const void* here = (const void*)&main;
    const void* there = (const void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetTickCount64");
    CHECK(there && ovrule::ModuleOf(here) == GetModuleHandleW(nullptr) && ovrule::ModuleOf(there) == GetModuleHandleW(L"kernel32.dll"));
    CHECK(!ovrule::OnPageOf(here) && !ovrule::OnPageOf(nullptr));  // no page
    ovrule::g_pageModule = GetModuleHandleW(nullptr);
    CHECK(ovrule::OnPageOf(here) && !ovrule::OnPageOf(there) && !ovrule::OnPageOf(nullptr));

    CHECK(!ovrule::LayerFrom(0));  // nobody sent it: the menu's own picture
    ovrule::LayerFrom(0, here);
    ovrule::LayerFrom(-1, here);
    ovrule::LayerFrom(ovrule::kLayerMax, here);
    CHECK(ovrule::LayerFrom(0) == here && !ovrule::LayerFrom(1) && !ovrule::LayerFrom(-1) && !ovrule::LayerFrom(ovrule::kLayerMax));
    printf("overlay_rule_test: %s\n", g_bad ? "FAILED" : "PASS");
    return g_bad != 0;
}
