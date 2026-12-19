// dsubcount_harness.cpp - offline test of the DSC classifier (src/dsubcount.cpp StreamClass) and the default-off start.
// Built and run by tests/run_dsubcount_harness.py. Prints ALL OK on success.
#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../../perf/dsubcount.h"
#include "../../shared/gamerva.h"

static int g_fail = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            printf("FAIL line %d: %s\n", __LINE__, #c);             \
            ++g_fail;                                               \
        }                                                           \
    } while (0)

static void Tok3C(uint8_t* p, uint32_t slot, uint32_t stride, uint64_t buf) {
    const uint32_t w = ((slot & 0x7F) << 16) | 0x3Cu;
    memcpy(p, &w, 4);
    memcpy(p + 4, &stride, 4);
    memcpy(p + 8, &buf, 8);
}

static int g_logs = 0;
static char g_last[256] = "";
static void Log(const char* f, ...) {
    ++g_logs;
    va_list a;
    va_start(a, f);
    vsnprintf(g_last, sizeof g_last, f, a);
    va_end(a);
}
static int MissingOne(const char* file, uint32_t* first) {  // #anybuild: one of dsubcount.cpp's addresses not found
    if (strcmp(file, "dsubcount.cpp") != 0) return 0;
    if (first) *first = 0x1D2F60;
    return 1;
}

int main() {
    alignas(16) uint8_t s[256] = {};
    using dsubcount::StreamClass;
    CHECK(StreamClass(s, s) == 0);                    // nothing written
    Tok3C(s, 0, 32, 0x1234);
    CHECK(StreamClass(s, s + 16) == 1);               // one VB token
    Tok3C(s + 16, 1, 16, 0x5678);
    CHECK(StreamClass(s, s + 32) == 1);               // two VB tokens
    CHECK(StreamClass(s, s + 24) == 2);               // a partial token is not "VB only"
    const uint32_t blend = (1u << 16) | 0x14u;        // 0x14 blend token after the VB tokens
    memcpy(s + 32, &blend, 4);
    CHECK(StreamClass(s, s + 40) == 2);
    const uint32_t root = 0x3Du;                      // 0x3D root table token first
    memcpy(s + 64, &root, 4);
    CHECK(StreamClass(s + 64, s + 76) == 2);
    Tok3C(s + 128, 5, 0, 0);                          // slot 5 cleared (null buffer) is still a 0x3C token
    CHECK(StreamClass(s + 128, s + 144) == 1);
    const uint32_t notvb = 0x0001003Du;               // low 16 bits decide, not the slot field
    memcpy(s + 160, &notvb, 4);
    CHECK(StreamClass(s + 160, s + 176) == 2);

    // default off: no key -> not installed, nothing logged, nothing patched
    wchar_t ini[MAX_PATH];
    GetTempPathW(MAX_PATH, ini);
    wcscat_s(ini, L"dsubcount_harness.ini");
    WritePrivateProfileStringW(L"Profiler", L"DrawSubmitCount", L"0", ini);
    alignas(16) static uint8_t fakeImage[0x200000] = {};
    dsubcount::StartInfo si;
    si.log = &Log;
    si.iniPath = ini;
    si.base = (uintptr_t)fakeImage;
    si.knownBuild = true;
    CHECK(!dsubcount::Start(si));
    CHECK(!dsubcount::Active());
    CHECK(g_logs == 0);
    // key on, bytes differ (zeroed fake image) -> refused with one log line, not installed
    WritePrivateProfileStringW(L"Profiler", L"DrawSubmitCount", L"1", ini);
    CHECK(!dsubcount::Start(si));
    CHECK(!dsubcount::Active());
    CHECK(g_logs == 1);
    CHECK(strstr(g_last, "differ") != nullptr);
    // pre-DLC2 exe (not 3.00.02, not the DLC2 layout) -> refused by the any-build gate
    si.knownBuild = false;
    gamerva::g_isDlc2 = false;
    CHECK(!dsubcount::Start(si));
    CHECK(g_logs == 2);
    CHECK(strstr(g_last, "not installed on this game build") != nullptr && strstr(g_last, "older than 3.00.01") != nullptr);
    // #anybuild: another DLC2 build (3.00.01) -> past the gate to the byte check (the zeroed fake image then refuses it)
    gamerva::g_isDlc2 = true;
    CHECK(!dsubcount::Start(si));
    CHECK(g_logs == 4);  // "other game build" + "differ"
    CHECK(strstr(g_last, "differ") != nullptr);
    // #anybuild: another DLC2 build where an address of dsubcount.cpp is not found by pattern -> skipped with the reason
    gamerva::g_sitesMissing = &MissingOne;
    CHECK(!dsubcount::Start(si));
    CHECK(g_logs == 5);
    CHECK(strstr(g_last, "not installed on this game build") != nullptr && strstr(g_last, "1D2F60") != nullptr);
    // the known build ignores IsDlc2 but still checks the per-file table
    si.knownBuild = true;
    gamerva::g_isDlc2 = false;
    CHECK(!dsubcount::Start(si));
    CHECK(g_logs == 6 && strstr(g_last, "1D2F60") != nullptr);
    gamerva::g_sitesMissing = nullptr;
    DeleteFileW(ini);
    dsubcount::LogLine();  // not installed: no-op
    CHECK(g_logs == 6);

    if (g_fail) {
        printf("%d FAILED\n", g_fail);
        return 1;
    }
    printf("ALL OK\n");
    return 0;
}
