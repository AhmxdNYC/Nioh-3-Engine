// sc_dlc_calc_test.cpp - sc_dlc_calc.h (S25). Build: py -m ziglang c++ -std=c++17 sc_dlc_calc_test.cpp -o t.exe
#include <cstdio>
#include "../sc_dlc_calc.h"
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
int main() {
    CHECK(sc_dlc_lock_item(true, 0, false, -1) != nullptr);
    CHECK(sc_dlc_lock_item(true, 1, false, -1) == nullptr);
    CHECK(sc_dlc_lock_item(true, -1, false, -1) == nullptr);  // unreadable: no lock
    CHECK(sc_dlc_lock_item(false, 0, true, 0) != nullptr);
    CHECK(sc_dlc_lock_item(false, 0, false, 0) == nullptr);
    const int dlc1[] = {8, 8}, mixed[] = {8, 3}, both[] = {8, 9}, bad[] = {-1};
    CHECK(sc_dlc_lock_core(dlc1, 2, 0, -1) != nullptr);
    CHECK(sc_dlc_lock_core(dlc1, 2, 1, -1) == nullptr);
    CHECK(sc_dlc_lock_core(mixed, 2, 0, 0) == nullptr);  // a base-game mission hosts it
    CHECK(sc_dlc_lock_core(both, 2, 0, 1) == nullptr);   // owns one hosting DLC
    CHECK(sc_dlc_lock_core(both, 2, 0, 0) != nullptr);
    CHECK(sc_dlc_lock_core(bad, 1, 0, 0) == nullptr);
    CHECK(sc_dlc_lock_core(nullptr, 3, 0, 0) == nullptr);
    CHECK(sc_dlc_lock_core(dlc1, 0, 0, 0) == nullptr);
    std::printf("%s sc_dlc_calc_test\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
