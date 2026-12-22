// pages_abi_test.c - layout locks and N3PagesSvcName (shared/abi/pages_abi.h). Builds as C and as C++ (pages_abi_test.cpp includes it).
#include <stdio.h>
#include <string.h>
#include "../pages_abi.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
#ifdef __cplusplus
#define LAYOUT(c) static_assert(c, #c)
#else
#define LAYOUT(c) _Static_assert(c, #c)
#endif

int main(void) {
    char b[32];
    CHECK(N3PagesSvcName("Training", b, sizeof b) == 1 && strcmp(b, "page.Training") == 0);
    CHECK(N3PagesSvcName("SoulCores", b, sizeof b) == 1 && strcmp(b, "page.SoulCores") == 0);
    CHECK(N3PagesSvcName("", b, sizeof b) == 0);
    CHECK(N3PagesSvcName(NULL, b, sizeof b) == 0);
    CHECK(N3PagesSvcName("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", b, sizeof b) == 0 && strlen(b) == sizeof b - 1);  // cut = refused, still terminated
    CHECK(N3PagesSvcName("x", b, 6) == 0);  // "page." fits, "x" does not
    // append rule: a v1 table carries present_cover; a size that stops before it does not
    {
        N3PageProvider v1 = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "Training", "Training", N3PAGES_REQUIRED_CAPS, 0, 0, 0, 0, 0, 0, 0};
        N3PageProvider old = v1;
        old.hdr.size = (uint32_t)offsetof(N3PageProvider, present_cover);  // a provider built before present_cover
        CHECK(v1.hdr.size == sizeof(N3PageProvider) && v1.hdr.version == N3PAGES_VERSION);
        CHECK(N3PAGES_HAS(&v1, present_cover));
        CHECK(!N3PAGES_HAS(&old, present_cover));
        CHECK(N3PAGES_HAS(&old, copy_snapshot));
        old.hdr.size = (uint32_t)offsetof(N3PageProvider, copy_lines);  // a provider built before pages v4 (80 bytes)
        CHECK(N3PAGES_HAS(&v1, copy_lines) && !v1.copy_lines && !N3PAGES_HAS(&old, copy_lines) && N3PAGES_HAS(&old, goto_tab));
    }
    CHECK(N3PagesSvcNameTab("Training", "Player", b, sizeof b) == 1 && strcmp(b, "page.Training.Player") == 0);
    CHECK(N3PagesSvcNameTab("Training", "", b, sizeof b) == 0);
    CHECK(N3PagesSvcNameTab("Training", "Player", b, 14) == 0);  // "page.Training" fills it
    CHECK(N3PagesSvcNameTab("Training", "Player", b, 16) == 0);  // cut tab = refused
    LAYOUT(N3PG_F_GOTO == 64);
    LAYOUT(N3PG_ACTION_LAST == 10 && N3PAGES_MAX_ROWS == 24);
    printf(g_fail ? "pages_abi_test: %d FAILED\n" : "pages_abi_test: ok\n", g_fail);
    return g_fail != 0;
}
