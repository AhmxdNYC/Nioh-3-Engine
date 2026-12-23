// mask_lease_test.cpp - shared/mask_lease_calc.h: callers that hide pad buttons from the game do not end each other's lease. No game.
#include <cstdio>
#include "../../../shared/mask_lease_calc.h"
using namespace masklease;
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main() {
    const uint16_t A = 0x1000, X = 0x4000, PAD = 0x000F;
    Leases l;
    CHECK(Active(l, 0) == 0 && Active(l, 1000) == 0);
    CHECK(Set(l, "card", A | PAD, 300, 1000) && Active(l, 1000) == (A | PAD) && Active(l, 1299) == (A | PAD) && Active(l, 1300) == 0);
    // two callers: together while both run, and one that ends leaves the other alone
    CHECK(Set(l, "card", A | PAD, 300, 2000) && Set(l, "gate", A | X, 100, 2000) && Active(l, 2050) == (A | PAD | X));
    CHECK(Active(l, 2100) == (A | PAD));
    CHECK(Set(l, "gate", 0, 0, 2110) && Active(l, 2110) == (A | PAD));
    CHECK(Set(l, "gate", A, 500, 2120) && Set(l, "card", 0, 0, 2130) && Active(l, 2130) == A);
    CHECK(Set(l, "gate", A, 0, 2140) && Active(l, 2140) == 0);
    CHECK(Set(l, "gate", 0x7FF0000 | A, 100, 3000) && Active(l, 3000) == A && Active(l, 3100) == 0);  // only the 16 button bits
    CHECK(Set(l, "gate", A, 100, 0x123456789AULL) && Active(l, 0x123456789AULL + 99) == A && Active(l, 0x123456789AULL + 100) == 0);
    CHECK(Set(l, "gate", 0, 0, 5000));
    // no name, a long name, no slot left
    CHECK(!Set(l, nullptr, A, 100, 0) && !Set(l, "", A, 100, 0));
    CHECK(Set(l, "a name that is longer than one slot keeps", A, 100, 5000) && Set(l, "a name that is longer than one slot keeps", 0, 0, 5000) && Active(l, 5000) == 0);
    char n[4] = "n0";
    for (int i = 3; i < kMax; ++i) { n[1] = (char)('0' + i); CHECK(Set(l, n, 1, 100, 6000)); }
    CHECK(!Set(l, "one too many", X, 100, 6000) && Active(l, 6000) == 1 && Set(l, "card", PAD, 100, 6000) && Active(l, 6000) == PAD);
    // a button that is down when its lease ends stays hidden until it is let go, also while another lease runs
    uint16_t held = 0;
    CHECK(Hide(A, A | X, held) == A && Hide(0, A | X, held) == A && Hide(0, X, held) == 0 && Hide(0, A, held) == 0);
    CHECK(Hide(A | PAD, A, held) == A && Hide(X, A | X, held) == (A | X) && Hide(X, A, held) == A && Hide(X, 0, held) == 0 && Hide(X, A, held) == 0);
    printf("mask lease: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
