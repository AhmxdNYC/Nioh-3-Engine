// modules_abi_test.c - layout locks (x64) of modules_abi.h and the privacy gate. Builds as C and as C++ (modules_abi_test.cpp includes it).
#include <stdio.h>
#include "../modules_abi.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
#ifdef __cplusplus
#define LAYOUT(c) static_assert(c, #c)
#else
#define LAYOUT(c) _Static_assert(c, #c)
#endif
#define AT(T, f, n) LAYOUT(offsetof(T, f) == (n))

int main(void) {
    N3ModulesApi md = {N3_SVC_HDR(N3ModulesApi, N3_MODULES_VERSION), 0, 0};
    N3ModuleInfo mi = {sizeof(N3ModuleInfo), N3MOD_KIND_MOD, 0, N3MOD_WAITING, 0, 0, 0, "", "", L"", L"", L"", L"", L"", 0, 0, "", 0, 0};
    AT(N3ModuleInfo, state, 12); AT(N3ModuleInfo, image, 24); AT(N3ModuleInfo, name, 32); AT(N3ModuleInfo, version, 40);
    AT(N3ModuleInfo, folder, 48); AT(N3ModuleInfo, dll, 56); AT(N3ModuleInfo, ini, 64); AT(N3ModuleInfo, log, 72);
    AT(N3ModuleInfo, report_file, 80); AT(N3ModuleInfo, log_lines, 88); AT(N3ModuleInfo, file, 96); AT(N3ModuleInfo, file_size, 104);
    AT(N3ModuleInfo, file_time, 112); LAYOUT(sizeof(N3ModuleInfo) == 120);
    AT(N3ModulesApi, count, 8); AT(N3ModulesApi, get, 16); LAYOUT(sizeof(N3ModulesApi) == 24);
    CHECK(N3_SVC_HAS(&md, N3ModulesApi, get) && !N3_SVC_HAS((const N3ModulesApi*)0, N3ModulesApi, get));
    // someone else's module, and no module: name and version only, whatever it asks for
    CHECK(!N3ModMayRead(&mi) && !N3ModMayRead(0));
    mi.flags = N3MOD_F_MANIFEST | N3MOD_F_REPORT_INI | N3MOD_F_OLD_COPY;
    CHECK(!N3ModMayRead(&mi));
    mi.flags |= N3MOD_F_OURS;
    CHECK(N3ModMayRead(&mi));
    printf(g_fail ? "modules_abi_test: %d FAILED\n" : "modules_abi_test: ok\n", g_fail);
    return g_fail != 0;
}
