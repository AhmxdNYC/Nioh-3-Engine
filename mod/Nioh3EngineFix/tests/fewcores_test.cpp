// #185936 few-cores gate for AX / PD / LW2 (+ AW at FC = 2).
#include "../../perf/fewcores.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    using fewcores::Keys;
    {  // FC = 0: untouched at any CPU count
        Keys k{1, 1, 1, 2};
        auto r = fewcores::Apply(0, 4, 12, k);
        CHECK(!r.gated && k.aw == 1 && k.ax == 1 && k.pd == 1 && k.lw == 2);
    }
    {  // FC = 1, few CPUs: untouched
        Keys k{1, 1, 1, 2};
        auto r = fewcores::Apply(1, 4, 4, k);
        CHECK(!r.gated && k.ax == 1 && k.pd == 1 && k.lw == 2);
    }
    {  // FC = 1, many CPUs: AX/PD off, LW 2 -> 1, AW kept
        Keys k{1, 1, 1, 2};
        auto r = fewcores::Apply(1, 4, 12, k);
        CHECK(r.gated && k.aw == 1 && k.ax == 0 && k.pd == 0 && k.lw == 1);
        CHECK(r.before.ax == 1 && r.before.lw == 2);
    }
    {  // FC = 2, many CPUs: AW off too
        Keys k{2, 1, 1, 2};
        auto r = fewcores::Apply(2, 4, 12, k);
        CHECK(r.gated && k.aw == 0 && k.ax == 0 && k.pd == 0 && k.lw == 1);
    }
    {  // LW 0/1 never changed; nothing on -> not gated
        Keys k{0, 0, 0, 1};
        auto r = fewcores::Apply(2, 4, 12, k);
        CHECK(!r.gated && k.lw == 1);
        Keys k0{0, 0, 0, 0};
        fewcores::Apply(2, 4, 12, k0);
        CHECK(k0.lw == 0);
    }
    {  // boundary: cpus == cap is "few"
        Keys k{1, 1, 1, 2};
        auto r = fewcores::Apply(1, 6, 6, k);
        CHECK(!r.gated && k.pd == 1);
    }
    CHECK(fewcores::CountBits(0x55) == 4 && fewcores::CountBits(0xFFF) == 12 && fewcores::CountBits(0) == 0);

    // GH #258: physical core counting (4C/8T i7-6700 / i3-12100 / Steam Deck vs 6C/12T)
    {
        const unsigned long long c4t8[] = {0x03, 0x0C, 0x30, 0xC0};
        CHECK(fewcores::CountPhysicalCores(c4t8, 4, 0xFF) == 4);  // 4C/8T full affinity -> 4 phys cores -> ungated!
        Keys k{1, 1, 1, 2};
        auto r = fewcores::Apply(1, 4, fewcores::CountPhysicalCores(c4t8, 4, 0xFF), k);
        CHECK(!r.gated && k.ax == 1 && k.pd == 1 && k.lw == 2);

        const unsigned long long c6t12[] = {0x003, 0x00C, 0x030, 0x0C0, 0x300, 0xC00};
        CHECK(fewcores::CountPhysicalCores(c6t12, 6, 0xFFF) == 6);  // 6C/12T full affinity -> 6 phys -> gated
        CHECK(fewcores::CountPhysicalCores(c6t12, 6, 0x055) == 4);  // 6C/12T pinned to 4C/4T -> 4 phys -> ungated
        CHECK(fewcores::CountPhysicalCores(c6t12, 6, 0x0FF) == 4);  // 6C/12T pinned to 4C/8T -> 4 phys -> ungated
        CHECK(fewcores::CountPhysicalCores(c4t8, 4, 0x00F) == 2);   // 2C/4T -> 2 phys
    }
    // ResolveAuto (-1 = auto on <= 4 phys cores, 0 = force off, 1 = force on)
    CHECK(fewcores::ResolveAuto(-1, 4, 4) == 1);
    CHECK(fewcores::ResolveAuto(-1, 6, 4) == 0);
    CHECK(fewcores::ResolveAuto(0, 4, 4) == 0);
    CHECK(fewcores::ResolveAuto(1, 6, 4) == 1);

    // EffectiveTgRatioPct + TgTarget (4-core clamp 125 -> 105 so TG governs at 35-55 fps on 60 cap)
    CHECK(fewcores::EffectiveTgRatioPct(125, 4, 4) == 105);
    CHECK(fewcores::EffectiveTgRatioPct(125, 6, 4) == 125);
    CHECK(fewcores::EffectiveTgRatioPct(100, 4, 4) == 100);
    CHECK(fewcores::TgTarget(50.0, 105, 1, 30) == 54);  // governs (<60) instead of idle (65>=60)
    CHECK(fewcores::TgTarget(35.0, 105, 1, 30) == 38);  // vs 46 at 125%+2
    CHECK(fewcores::TgTarget(20.0, 105, 1, 30) == 30);  // respects floor

#ifdef _WIN32
    {
        int logical = 0;
        const int phys = fewcores::PhysicalCoresForProcess(&logical);
        CHECK(phys >= 1 && logical >= phys);
    }
#endif
    std::printf(fails ? "fewcores_test: %d FAIL\n" : "fewcores_test: PASS\n", fails);
    return fails ? 1 : 0;
}
