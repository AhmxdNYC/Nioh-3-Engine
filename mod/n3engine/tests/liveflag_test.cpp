// liveflag_test (v3 live on/off): pure rules in src/liveflag_calc.h. Mutation check: flip any rule and a line below fails.
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../src/liveflag_calc.h"

int main() {
    // dormant allowlist: the three meters only, case-insensitive
    assert(LiveDormantName(L"StyleMeter") && LiveDormantName(L"dpsmeter") && LiveDormantName(L"FRAMEMETER"));
    assert(!LiveDormantName(L"Training") && !LiveDormantName(L"Weather") && !LiveDormantName(L"") && !LiveDormantName(nullptr));
    assert(!LiveDormantName(L"StyleMeterX") && !LiveDormantName(L"Style"));
    // Core table choice: 0 refused, 1 and 2 get the v2 table, 3 the full one, above the Core's version refused
    assert(CoreTableFor(0, 3) == 0 && CoreTableFor(1, 3) == 2 && CoreTableFor(2, 3) == 2 && CoreTableFor(3, 3) == 3 && CoreTableFor(4, 3) == 0);
    // v4 Core: 4 gets the full table, 3 still the v3 table (an older module sees version 3), 5 refused
    assert(CoreTableFor(4, 4) == 4 && CoreTableFor(3, 4) == 3 && CoreTableFor(2, 4) == 2 && CoreTableFor(1, 4) == 2 && CoreTableFor(5, 4) == 0);
    // loader accepts v3 (full size), a v2 Core (mixed install), refuses short tables and v1
    assert(LoaderCoreVersion(3, 120, 80, 104) == 3 && LoaderCoreVersion(3, 104, 80, 104) == 3);
    assert(LoaderCoreVersion(3, 90, 80, 104) == 0);  // claims v3 but too short: refused
    assert(LoaderCoreVersion(2, 80, 80, 104) == 2 && LoaderCoreVersion(2, 79, 80, 104) == 0 && LoaderCoreVersion(1, 200, 80, 104) == 0);
    // [Mods] value -> flag
    assert(LiveFlagFromIni(0) == 0 && LiveFlagFromIni(1) == 1 && LiveFlagFromIni(5) == 1 && LiveFlagFromIni(-1) == 1);
    // load kind: on = normal; off = skip, except an allowlisted module with a v3 Core = dormant
    assert(LoaderLoadKind(true, L"Training", false) == 1 && LoaderLoadKind(true, L"StyleMeter", true) == 1);
    assert(LoaderLoadKind(false, L"StyleMeter", true) == 2 && LoaderLoadKind(false, L"StyleMeter", false) == 0);
    assert(LoaderLoadKind(false, L"Training", true) == 0 && LoaderLoadKind(false, L"Weather", true) == 0);
    puts("liveflag_test OK");
    return 0;
}
