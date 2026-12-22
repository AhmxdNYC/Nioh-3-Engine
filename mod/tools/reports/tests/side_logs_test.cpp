// Build (MSVC): cl /nologo /EHsc /std:c++17 mod\tools\reports\tests\side_logs_test.cpp
#include "../src/side_logs_calc.h"
#include <cstdio>
static int fails = 0;
static void ok(bool c, const char* what) {
    if (!c) { ++fails; printf("FAIL %s\n", what); }
}
int main() {
    using namespace side_logs;
    std::vector<Found> all = {{L"a\\Nioh3Weather.log", L"Nioh3Weather.log", 5, "Weather"}, {L"Mods\\Weather\\Nioh3Weather.log", L"Nioh3Weather.log", 9, "Weather"},
                              {L"Nioh3Jumpscare.log", L"Nioh3Jumpscare.log", 7, "Jumpscare"}, {L"Nioh3DpsMeter.log", L"Nioh3DpsMeter.log", 1, "DpsMeter"}};
    std::vector<Found> p = PickNewest(all, 2);
    ok(p.size() == 2 && p[0].path == L"Mods\\Weather\\Nioh3Weather.log" && p[1].mod == "Jumpscare", "newest first, one per name, capped");
    printf(fails ? "side_logs_test: %d FAILED\n" : "side_logs_test: all OK\n", fails);
    return fails != 0;
}
