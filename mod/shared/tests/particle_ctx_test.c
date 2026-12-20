// particle_ctx_test.c - N3PtclPick (shared/particle_ctx_keys.h): ctx value first, boot ini fallback, clamps.
#include <stdio.h>
#include "../particle_ctx_keys.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { ++fails; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    int v = 0, s = 0;
    N3PtclPick(N3CTX_PTCL_ABSENT, N3CTX_PTCL_ABSENT, 60, 80, &v, &s);
    CHECK(v == 60 && s == 80, "absent keys use the boot values: %d %d", v, s);
    N3PtclPick(35, 40, 60, 80, &v, &s);
    CHECK(v == 35 && s == 40, "published keys win: %d %d", v, s);
    N3PtclPick(100, N3CTX_PTCL_ABSENT, 5, 25, &v, &s);
    CHECK(v == 100 && s == 25, "one key published: %d %d", v, s);
    N3PtclPick(0, 5, 100, 100, &v, &s);
    CHECK(v == 1 && s == 10, "low clamp: %d %d", v, s);
    N3PtclPick(500, 900, 100, 100, &v, &s);
    CHECK(v == 100 && s == 100, "high clamp: %d %d", v, s);
    N3PtclPick(N3CTX_PTCL_ABSENT, N3CTX_PTCL_ABSENT, -7, 3, &v, &s);
    CHECK(v == 1 && s == 10, "bad boot values clamp: %d %d", v, s);
    N3PtclPick(50, 50, 100, 100, 0, 0);  // null outs: no crash
    printf("particle_ctx_test: %s\n", fails ? "FAIL" : "OK");
    return fails ? 1 : 0;
}
