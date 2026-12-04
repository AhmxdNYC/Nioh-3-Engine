// fullrate120_test.cpp - FullRate120 byte patch (no game).
#include <cstdio>
#include <cstring>
#include "../src/fullrate120.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// Run the patched function's semantics: returns the word written to +1Dh for a tier, or -1 for no write.
static int Run(const uint8_t* f, int tier) {
    // decode the fixed shape: three cmp/jcc then three word stores
    const int t30 = 0x1D, t60 = 0x16, t120 = 0x0F;
    int at;
    if (tier == f[2]) at = t30; else if (tier == f[7]) at = t60; else if (tier == f[12]) at = t120; else return -1;
    return f[at + 4] | (f[at + 5] << 8);
}

int main() {
    uint8_t buf[36];
    std::memcpy(buf, fullrate120::kSetFrameModeBytes, 36);
    CHECK(Run(buf, 120) == 0x0001);  // stock: 120 mode
    CHECK(Run(buf, 60) == 0x0000);
    CHECK(Run(buf, 30) == 0x0100);
    CHECK(fullrate120::Apply(buf));
    CHECK(Run(buf, 120) == 0x0000);  // patched: 120 tier = 60-tier flags
    CHECK(Run(buf, 60) == 0x0000);
    CHECK(Run(buf, 30) == 0x0100);   // 30 cap unchanged
    CHECK(Run(buf, 90) == -1);
    CHECK(std::memcmp(buf, fullrate120::kSetFrameModeBytes, 36) != 0);
    CHECK(!fullrate120::Apply(buf));  // already patched = mismatch, no second write
    uint8_t other[36];
    std::memcpy(other, fullrate120::kSetFrameModeBytes, 36);
    other[0x10] = 0x90;
    uint8_t keep[36];
    std::memcpy(keep, other, 36);
    CHECK(!fullrate120::Apply(other));
    CHECK(std::memcmp(other, keep, 36) == 0);
    std::printf(g_fail ? "fullrate120_test: %d FAIL\n" : "fullrate120_test: PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
