// present_calc_test.c - tools/present/present_calc.h (filter table and run order). Offline.
#include <stdio.h>
#include "../present_calc.h"
#include "../../../shared/abi/present_abi.h"
static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void) {
    PrTable t = {0};
    int32_t o[PR_FILTERS];
    CHECK(PrRunOrder(&t, o) == 0);
    CHECK(PrAdd(&t, 50) == 1);
    CHECK(PrAdd(&t, 10) == 2);
    CHECK(PrAdd(&t, 50) == 3);
    CHECK(PrAdd(&t, 20) == 4);
    CHECK(PrRunOrder(&t, o) == 4 && o[0] == 2 && o[1] == 4 && o[2] == 1 && o[3] == 3);  // 10, 20, then the two 50s in add order
    for (int i = 4; i < PR_FILTERS; ++i) CHECK(PrAdd(&t, 0) == i + 1);
    CHECK(PrAdd(&t, 0) == 0);  // full
    CHECK(PrRunOrder(&t, o) == PR_FILTERS && o[0] == 5 && o[3] == 8);  // the four 0s first, in add order
    CHECK(PrAdd(0, 1) == 0 && PrRunOrder(0, o) == 0);
    printf("present_calc_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
