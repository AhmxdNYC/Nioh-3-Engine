// Build (MSVC): cl /nologo /EHsc /std:c++17 mod\crash_guards\tests\side_logs_test.cpp
#include "../side_logs_calc.h"
#include <cstdio>
static int fails = 0;
static void ok(bool c, const char* what) {
    if (!c) { ++fails; printf("FAIL %s\n", what); }
}
int main() {
    using namespace side_logs;
    ok(IsSideLogName(L"Nioh3Jumpscare.log"), "Jumpscare log is a side log");
    ok(!IsSideLogName(L"Nioh3weather.log"), "needs the Nioh3<Upper> shape");
    ok(IsSideLogName(L"Nioh3DarkRealm.log"), "DarkRealm");
    ok(!IsSideLogName(L"Nioh3Jumpscare.old.log"), "rotated copy skipped");
    ok(!IsSideLogName(L"Nioh3EngineFix-prev.log"), "-prev skipped");
    ok(!IsSideLogName(L"Nioh3Training.log"), "roster log read by name already");
    ok(!IsSideLogName(L"Nioh3Engine.log"), "loader log");
    ok(!IsSideLogName(L"nioh3fps.log"), "third-party lower-case log");
    ok(!IsSideLogName(L"Nioh3Jumpscare.txt"), "not a .log");
    ok(SideLogMod(L"Nioh3StyleMeter.log") == "StyleMeter", "mod name");
    std::vector<Found> all = {{L"a\\Nioh3Weather.log", L"Nioh3Weather.log", 5}, {L"Mods\\Weather\\Nioh3Weather.log", L"Nioh3Weather.log", 9},
                              {L"Nioh3Jumpscare.log", L"Nioh3Jumpscare.log", 7}, {L"Nioh3DpsMeter.log", L"Nioh3DpsMeter.log", 1}};
    std::vector<Found> p = PickNewest(all, 2);
    ok(p.size() == 2 && p[0].path == L"Mods\\Weather\\Nioh3Weather.log" && p[1].name == L"Nioh3Jumpscare.log", "newest first, one per name, capped");
    printf(fails ? "side_logs_test: %d FAILED\n" : "side_logs_test: all OK\n", fails);
    return fails != 0;
}
