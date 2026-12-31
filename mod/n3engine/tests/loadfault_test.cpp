// Which faults of a loading module become a report (src/loadfault_calc.h). The same on real DLLs: loader_smoke "faults".
#include <initializer_list>
#include <stdio.h>
#include "../src/loadfault_calc.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void LoadFaults() {
    using namespace loadfault;
    CHECK(IsFault(0xC0000005) && IsFault(0xC0000409) && IsFault(kStackOverflow) && IsFault(kCppThrow));
    for (uint32_t c : {0x80000003u, 0x80000004u, 0x80000001u, 0x40010006u, 0x4001000Au, 0x406D1388u, 0xE0434352u, 0u}) CHECK(!IsFault(c));
    Watch w;
    CHECK(!w.FirstChance(7, 0xC0000005, 1) && !w.End(false).report);  // nothing is being loaded
    // a module that probes memory under its own __try and loads fine: no report
    w.Begin(Phase::DllMain, 7);
    CHECK(w.FirstChance(7, 0xC0000005, 0x10));
    CHECK(!w.End(true).report && !w.Active());
    // it faults for real: the load fails and the newest fault of that thread is the reason
    w.Begin(Phase::DllMain, 7);
    CHECK(w.FirstChance(7, 0xC0000005, 0x10) && !w.FirstChance(8, 0xC000001D, 0x99) && !w.FirstChance(7, 0x40010006, 0x98));
    CHECK(w.FirstChance(7, 0xC0000094, 0x20));
    Verdict v = w.End(false);
    CHECK(v.report && !v.upload && v.phase == Phase::DllMain && v.what.code == 0xC0000094 && v.what.address == 0x20);
    CHECK(!w.End(false).report);  // once
    // no exception (missing import, DllMain returned FALSE): the one from the module before does not count
    w.Begin(Phase::DllMain, 7);
    CHECK(!w.End(false).report);
    // Init: the loader's own __except caught it. First-chance exceptions do not matter there.
    w.Begin(Phase::Init, 7);
    CHECK(!w.FirstChance(7, 0xC0000005, 1));
    v = w.Fault(0x80000003, 0x30);
    CHECK(v.report && !v.upload && v.phase == Phase::Init && v.what.address == 0x30 && !w.Active());
    w.Begin(Phase::Init, 7);
    CHECK(!w.End(true).report);
    int n = 2;
    for (int i = 0; i < 40; ++i) { w.Begin(Phase::Init, 7); n += w.Fault(0xC0000005, 1).report; }
    CHECK(n == kMaxReports);
}

int main() {
    LoadFaults();
    if (!fails) puts("loadfault_test OK");
    return fails != 0;
}
