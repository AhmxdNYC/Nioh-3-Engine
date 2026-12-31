// ktgl_calc_test.c - tools/ktgl/ktgl_calc.h (wrapper order). Offline.
#include <stdio.h>
#include "../ktgl_calc.h"
#include "../../../shared/abi/ktgl_abi.h"
static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void) {
    int32_t cur = N3KTGL_WRAP_NONE, nx = -1;
    CHECK(KtglStep(cur, N3KTGL_WRAP_FO, &nx) == 1 && nx == N3KTGL_WRAP_FO);   // FO first: in order
    cur = nx;
    CHECK(KtglStep(cur, N3KTGL_WRAP_FO, &nx) == 1 && nx == N3KTGL_WRAP_FO);   // FO again: fine
    CHECK(KtglStep(cur, N3KTGL_WRAP_RPF, &nx) == 1 && nx == N3KTGL_WRAP_RPF); // then RPF
    cur = nx;
    CHECK(KtglStep(cur, N3KTGL_WRAP_FO, &nx) == 0 && nx == N3KTGL_WRAP_RPF);  // FO after RPF: refused, RPF stays latest
    CHECK(KtglStep(N3KTGL_WRAP_NONE, N3KTGL_WRAP_RPF, &nx) == 1 && nx == N3KTGL_WRAP_RPF);  // RPF alone
    CHECK(KtglStep(N3KTGL_WRAP_NONE, 0, &nx) == 0 && nx == N3KTGL_WRAP_NONE);  // bad wrapper
    CHECK(KtglStep(N3KTGL_WRAP_NONE, -3, 0) == 0);
    printf("ktgl_calc_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
