// card_filter_test.cpp - unit tests for pure search/filter/sort/icon/prefix/range logic (menu/look/card_filter_calc.h).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "menu/look/card_filter_calc.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
using namespace cardfilter;

static void TestPrefix() {
    CHECK(StripIniPrefix("[Menu] Scale: Text size override.") == "Text size override.");
    CHECK(StripIniPrefix("[Overlay] Brightness:   Dim or brighten overlays.") == "Dim or brighten overlays.");
    CHECK(StripIniPrefix("[General] KeyOnly:") == "General.KeyOnly");
    CHECK(StripIniPrefix("[General] KeyOnly:   ") == "General.KeyOnly");
    CHECK(StripIniPrefix("Plain help text.") == "Plain help text.");
    CHECK(StripIniPrefix("[Not a section] plain text") == "[Not a section] plain text");
    CHECK(StripIniPrefix("") == "");
}

static void TestSearchFilterSort() {
    const std::vector<CardItem> items = {
        {0, false, 1, "Zeta Tool", "Adjusts movement inertia.", "Gameplay", "Cancel window|Dodge speed"},
        {1, true,  0, "Alpha Meter", "Shows live hit counter.", "Overlays", "Scale|Opacity"},
        {2, true,  2, "Beta Sky", "Overrides weather lighting.", "Visuals", "Time of day|Fog density"},
        {3, false, 0, "Gamma Lens", "Offsets follow view.", "Visuals", "FOV offset|Floor margin"},
    };
    CHECK(ContainsCI("Alpha Meter", "meter") && ContainsCI("Alpha Meter", "ALPHA") && !ContainsCI("Alpha", "beta"));
    CHECK(CompareCI("alpha", "Beta") < 0 && CompareCI("Beta", "beta") == 0);

    auto bySetting = FilterAndSort(items, "fov", kFilterAll, kSortDefault);
    CHECK(bySetting.size() == 1 && bySetting[0] == 3);
    auto bySetting2 = FilterAndSort(items, "cancel", kFilterAll, kSortDefault);
    CHECK(bySetting2.size() == 1 && bySetting2[0] == 0);

    auto all = FilterAndSort(items, "", kFilterAll, kSortDefault);
    CHECK(all.size() == 4 && all[0] == 0 && all[3] == 3);

    auto act = FilterAndSort(items, "", kFilterActive, kSortDefault);
    CHECK(act.size() == 2 && act[0] == 1 && act[1] == 2);

    auto inact = FilterAndSort(items, "", kFilterInactive, kSortDefault);
    CHECK(inact.size() == 2 && inact[0] == 0 && inact[1] == 3);

    auto bySub = FilterAndSort(items, "WEATHER", kFilterAll, kSortDefault);
    CHECK(bySub.size() == 1 && bySub[0] == 2);

    auto byCat = FilterAndSort(items, "", kFilterAll, kSortDefault, "visuals");
    CHECK(byCat.size() == 2 && byCat[0] == 2 && byCat[1] == 3);

    auto alpha = FilterAndSort(items, "", kFilterAll, kSortAlpha);
    CHECK(alpha.size() == 4 && alpha[0] == 1 && alpha[1] == 2 && alpha[2] == 3 && alpha[3] == 0);

    auto actFirst = FilterAndSort(items, "", kFilterAll, kSortActiveFirst);
    CHECK(actFirst.size() == 4 && actFirst[0] == 1 && actFirst[1] == 2 && actFirst[2] == 0 && actFirst[3] == 3);

    CHECK(NextSortMode(kSortDefault) == kSortAlpha && NextSortMode(kSortAlpha) == kSortActiveFirst && NextSortMode(kSortActiveFirst) == kSortDefault);
    CHECK(!std::strcmp(SortLabel(kSortAlpha), "A-Z") && !std::strcmp(FilterLabel(kFilterActive), "Active"));
}

static void TestIcons() {
    CHECK(IconByName("cube") == N3MU_IC_CUBE);
    CHECK(IconByName("SWORDS") == N3MU_IC_SWORDS);
    CHECK(IconByName("oni") == N3MU_IC_ONI);
    CHECK(IconByName("camera") == N3MU_IC_CAMERA);
    CHECK(IconByName("CAMERA") == N3MU_IC_CAMERA);
    CHECK(IconByName("lens") == N3MU_IC_CAMERA);
    CHECK(IconByName("unknown_icon") == N3MU_IC_NONE);
    CHECK(IconByName("") == N3MU_IC_NONE);

    // Explicit Icon= wins over structural fallback
    ModTraits mt;
    mt.hasSession = true;
    CHECK(ModIcon("", mt) == N3MU_IC_ONI);
    CHECK(ModIcon("shield", mt) == N3MU_IC_SHIELD);

    mt = ModTraits{}; mt.hasColors = true;
    CHECK(ModIcon("", mt) == N3MU_IC_PEN);
    mt = ModTraits{}; mt.isShowsOnly = true; mt.hasSliders = true;
    CHECK(ModIcon("", mt) == N3MU_IC_BARS);
    mt = ModTraits{}; mt.isShowsOnly = true;
    CHECK(ModIcon("", mt) == N3MU_IC_EYE);
    mt = ModTraits{}; mt.isPerfGroup = true;
    CHECK(ModIcon("", mt) == N3MU_IC_SLIDERS);
    mt = ModTraits{}; mt.isExternal = true;
    CHECK(ModIcon("", mt) == N3MU_IC_CUBE);

    TabTraits tt;
    tt.isModsHub = true;
    CHECK(TabIcon("", tt) == N3MU_IC_CUBE);
    CHECK(TabIcon("grid", tt) == N3MU_IC_GRID);
    tt = TabTraits{}; tt.isHotkeys = true;
    CHECK(TabIcon("", tt) == N3MU_IC_KEY);
    tt = TabTraits{}; tt.isMenuLayout = true;
    CHECK(TabIcon("", tt) == N3MU_IC_GEAR);
    tt = TabTraits{}; tt.hasFrontPage = true;
    CHECK(TabIcon("", tt) == N3MU_IC_GRID);
}

static void TestRanges() {
    double lo = 0, hi = 0;
    CHECK(InferNumRange(50, false, "Chance (0..100)", lo, hi) && lo == 0 && hi == 100);
    CHECK(InferNumRange(1.5, true, "Scale: 0.5 - 3.0", lo, hi) && lo == 0.5 && hi == 3.0);
    CHECK(InferNumRange(4, false, "Level from 1 to 10", lo, hi) && lo == 1 && hi == 10);
    CHECK(InferNumRange(0.75, true, "Opacity", lo, hi) && lo == 0.0 && hi == 1.0);
    CHECK(InferNumRange(1.5, true, "Multiplier", lo, hi) && lo == 0.0 && hi == 2.0);
    CHECK(!InferNumRange(2500, false, "Hex id", lo, hi));
}

int main() {
    TestPrefix();
    TestSearchFilterSort();
    TestIcons();
    TestRanges();
    if (g_fail) return 1;
    std::puts("PASS: card_filter_calc (prefix strip, search/filter/sort, manifest/fallback icons, numeric ranges)");
    return 0;
}
