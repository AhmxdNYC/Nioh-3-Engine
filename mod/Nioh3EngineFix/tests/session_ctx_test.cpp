// session_ctx_test.cpp - shared/session_ctx.h: stamp freshness, Training session read, the menu's mode pick.
#include <cstdio>
#include "../../shared/session_ctx.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    CHECK(N3SessStampLive(1000, 1100, N3SESS_MENU_PAUSE_MS) && !N3SessStampLive(1000, 1250, N3SESS_MENU_PAUSE_MS));
    CHECK(!N3SessStampLive(0, 10, 500) && !N3SessStampLive(-5, 10, 500) && !N3SessStampLive(90000, 100, 500));
    int m = 9, a = 9;
    N3SessRead(0, 2, 3, 5000, &m, &a); CHECK(m == -1 && a == -1);  // no Training beat
    N3SessRead(4000, 2, 3, 5000, &m, &a); CHECK(m == 2 && a == 3);
    N3SessRead(4000, 2, 3, 4000 + N3SESS_FRESH_MS, &m, &a); CHECK(m == -1 && a == -1);  // stalled / off
    CHECK(N3SessMenuMode(1, 0) == 1 && N3SessMenuMode(2, 1) == 2 && N3SessMenuMode(0, 2) == 2 && N3SessMenuMode(0, 1) == 0);
    CHECK(N3SessMenuMode(-1, -1) == 0 && N3SessMenuMode(0, 0) == 0);
    if (fails) { fprintf(stderr, "%d FAILED\n", fails); return 1; }
    puts("session_ctx_test: ALL PASSED");
    return 0;
}
