/* fs_ctx_test.c - shared/fs_ctx_keys.h: the ShaderHot set key both sides build (EngineFix LiveCtl writes, FpsShaders reads). */
#include <stdio.h>
#include <string.h>
#include "../fs_ctx_keys.h"

static int g_fail = 0;
#define CHECK(c, ...)                   \
    do {                                \
        if (!(c)) {                     \
            printf("FAIL: " __VA_ARGS__); \
            printf("\n");               \
            ++g_fail;                   \
        }                               \
    } while (0)

int main(void) {
    char k[48], n[N3FS_HOT_NAME_MAX + 1];
    CHECK(N3FsHotKey("GHDM", k) && !strcmp(k, "fs.hot.ghdm"), "upper case folder -> lower key (%s)", k);
    CHECK(N3FsHotKey("my set", k) && !strcmp(k, "fs.hot.my_set"), "space -> '_' (Core refuses spaces) (%s)", k);
    CHECK(N3FsHotKey("caf\xE9", k) && !strcmp(k, "fs.hot.caf_"), "non-ASCII -> '_' (%s)", k);
    CHECK(!N3FsHotKey("", k) && !k[0], "empty name: no key");
    CHECK(!N3FsHotKey(NULL, k) && !k[0], "NULL name: no key");
    CHECK(N3FsHotName("abcdefghijklmnopqrstuvwxyz0123456789", n) == N3FS_HOT_NAME_MAX, "name cut to 31");
    CHECK(N3FsHotKey("abcdefghijklmnopqrstuvwxyz0123456789", k) && strlen(k) == 7 + 31 && strlen(k) <= 47,
          "long name: key within Core's 47 (%u)", (unsigned)strlen(k));
    CHECK(N3FsHotKey("Hot.GHDM", k) && !strcmp(k, "fs.hot.hot.ghdm"), "dots kept as given (%s)", k);
    if (g_fail) return 1;
    printf("fs_ctx_test: OK\n");
    return 0;
}
