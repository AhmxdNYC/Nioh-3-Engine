// #185936 few-cores gate for AX / PD / LW2 (+ AW at FC = 2).
#include "../src/fewcores.h"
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
    {  // FC = 1, many CPUs: AX/PD off, LW 2 kept (#189733), AW kept
        Keys k{1, 1, 1, 2};
        auto r = fewcores::Apply(1, 4, 12, k);
        CHECK(r.gated && k.aw == 1 && k.ax == 0 && k.pd == 0 && k.lw == 2);
        CHECK(r.before.ax == 1 && r.before.lw == 2);
    }
    {  // FC = 2, many CPUs: AW off too
        Keys k{2, 1, 1, 2};
        auto r = fewcores::Apply(2, 4, 12, k);
        CHECK(r.gated && k.aw == 0 && k.ax == 0 && k.pd == 0 && k.lw == 2);
    }
    {  // LW 0/1 never changed; nothing on -> not gated
        Keys k{0, 0, 0, 1};
        auto r = fewcores::Apply(2, 4, 12, k);
        CHECK(!r.gated && k.lw == 1);
        Keys k0{0, 0, 0, 0};
        fewcores::Apply(2, 4, 12, k0);
        CHECK(k0.lw == 0);
    }
    {  // LW 2 alone on many CPUs: kept, not gated (#189733)
        Keys k{0, 0, 0, 2};
        auto r = fewcores::Apply(1, 4, 24, k);
        CHECK(!r.gated && k.lw == 2);
    }
    {  // boundary: cpus == cap is "few"
        Keys k{1, 1, 1, 2};
        auto r = fewcores::Apply(1, 6, 6, k);
        CHECK(!r.gated && k.pd == 1);
    }
    CHECK(fewcores::CountBits(0x55) == 4 && fewcores::CountBits(0xFFF) == 12 && fewcores::CountBits(0) == 0);
    std::printf(fails ? "fewcores_test: %d FAIL\n" : "fewcores_test: PASS\n", fails);
    return fails ? 1 : 0;
}
