// drawprep_unknown_build_test.cpp - #194914: drawprep::Start on a game build other than v2.02 never writes over the PE header
// and never points a cave at it. Grva() returns 0 when an rvas.json pattern is missing; base + 0 is the PE header. Before the
// fix the P1E7 site (1E72C6) and resume (1E72D1) were their own lookups, never checked: a found loop head (1E72C0) with a
// missing site lookup wrote the E9 jump over the header. Now both come from the byte-checked loop head (+6 / +11h).
// Fake image (VirtualAlloc, PE header + kPfLoop bytes), fake resolver (gamerva::g_known = false). Linked with the real caves
// (build\drawprep_caves.obj). Run by build.bat.
#define _CRT_SECURE_NO_WARNINGS
#include "../../perf/drawprep.cpp"

#include <cstdarg>
#include <cstdio>
#include <string>

static int g_fail = 0;
#define CHECK(c)                                                  \
    do {                                                          \
        if (!(c)) {                                               \
            printf("FAIL line %d: %s\n", __LINE__, #c);           \
            ++g_fail;                                             \
        }                                                         \
    } while (0)

static std::string g_logText;
static void TestLog(const char* fmt, ...) {
    char b[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    g_logText += b;
    g_logText += "\n";
}

// fake unknown-build lookup: rva -> mapped rva (0 = pattern not found)
static uint32_t g_mapFrom[8], g_mapTo[8];
static int g_mapN = 0;
static uint32_t FakeResolve(uint32_t rva) {
    for (int i = 0; i < g_mapN; ++i)
        if (g_mapFrom[i] == rva) return g_mapTo[i];
    return 0;
}

constexpr size_t kImage = 0x200000;
constexpr uint32_t kShift = 0x1000;

static void WriteIni(const wchar_t* ini, int dq, int pf, int w1b, int rpa) {
    wchar_t v[16];
    swprintf(v, 16, L"%d", dq), WritePrivateProfileStringW(L"Patches", L"DQ", v, ini);
    swprintf(v, 16, L"%d", pf), WritePrivateProfileStringW(L"Patches", L"P1E7", v, ini);
    swprintf(v, 16, L"%d", w1b), WritePrivateProfileStringW(L"Patches", L"W1B", v, ini);
    swprintf(v, 16, L"%d", rpa), WritePrivateProfileStringW(L"Patches", L"RPA", v, ini);
}

int main() {
    using namespace drawprep;
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, kImage, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!img) { printf("FAIL: no image buffer\n"); return 1; }
    memset(img, 0xA5, 0x1000);
    auto* dos = (IMAGE_DOS_HEADER*)img;
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto* nt = (IMAGE_NT_HEADERS64*)(img + 0x80);
    nt->OptionalHeader.SizeOfImage = (DWORD)kImage;
    static uint8_t header[0x1000];
    memcpy(header, img, sizeof header);
    auto headerSame = [&]() { return memcmp(img, header, sizeof header) == 0; };

    wchar_t tmp[MAX_PATH], ini[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    swprintf(ini, MAX_PATH, L"%sdp_unknown_%lu.ini", tmp, GetCurrentProcessId());
    wchar_t skipped[MAX_PATH];
    swprintf(skipped, MAX_PATH, L"%sdp_unknown_%lu.skipped.txt", tmp, GetCurrentProcessId());
    PSkip_SetPathForTest(skipped);
    StartInfo si;
    si.log = &TestLog;
    si.iniPath = ini;
    si.base = (uintptr_t)img;

    // 0. GrvaRel (gamerva.h): identity on v2.02; both found + same distance on another build
    gamerva::g_known = true;
    CHECK(GrvaRel(kPfResume, kPfLoopRva));
    gamerva::g_known = false;
    gamerva::g_resolve = &FakeResolve;
    g_mapN = 0;
    g_mapFrom[g_mapN] = kPfLoopRva, g_mapTo[g_mapN++] = kPfLoopRva + kShift;
    CHECK(!GrvaRel(kPfResume, kPfLoopRva));  // resume missing
    g_mapFrom[g_mapN] = kPfResume, g_mapTo[g_mapN++] = kPfResume + 2 * kShift;
    CHECK(!GrvaRel(kPfResume, kPfLoopRva));  // found, other distance
    g_mapTo[1] = kPfResume + kShift;
    CHECK(GrvaRel(kPfResume, kPfLoopRva));

    // 1. unknown build, nothing found: all four groups asked for, none installed, header untouched
    g_mapN = 0;
    WriteIni(ini, 1, 1, 1, 1);
    g_logText.clear();
    Start(si);
    CHECK(headerSame());
    CHECK(!DqSwitch() && !P1e7Switch() && !W1bSwitch() && !RpaSwitch());
    CHECK(g_logText.find("P1E7:") != std::string::npos && g_logText.find("skipped") != std::string::npos);
    CHECK(g_logText.find("RPA:") != std::string::npos && g_logText.find("DQ:") != std::string::npos);
    CHECK(dp_p1e7_resume == 0 && dp_rpa_resume == 0 && dp_w1b_resume == 0 && dp_dq_loop == 0);

    // 2. unknown build, loop head found 1000h further on, the site / resume lookups miss (0): installs at the loop's +6
    //    and resumes at +11h; the header stays untouched (old code: E9 written at base + 0, resume = base + 0)
    memcpy(img + kPfLoopRva + kShift, kPfLoop, sizeof kPfLoop);
    g_mapN = 0;
    g_mapFrom[g_mapN] = kPfLoopRva, g_mapTo[g_mapN++] = kPfLoopRva + kShift;
    WriteIni(ini, 0, 1, 0, 0);
    g_logText.clear();
    Start(si);
    CHECK(headerSame());
    CHECK(P1e7Switch() != nullptr);
    CHECK(img[kPfSite + kShift] == 0xE9);
    CHECK(dp_p1e7_resume == (uint64_t)(uintptr_t)(img + kPfResume + kShift));
    CHECK(img[kPfLoopRva + kShift] == kPfLoop[0] && img[kPfResume + kShift] == kPfLoop[kPfResume - kPfLoopRva]);  // head + resume bytes kept

    // 3. v2.02 (identity): the same addresses as before the fix, b + 1E72C6 / b + 1E72D1
    gamerva::g_known = true;
    memcpy(img + kPfLoopRva, kPfLoop, sizeof kPfLoop);
    g_logText.clear();
    Start(si);
    CHECK(headerSame());
    CHECK(img[kPfSite] == 0xE9);
    CHECK(dp_p1e7_resume == (uint64_t)(uintptr_t)(img + kPfResume));

    DeleteFileW(ini);
    DeleteFileW(skipped);
    if (g_fail) {
        printf("%s", g_logText.c_str());
        printf("drawprep_unknown_build_test: %d FAILED\n", g_fail);
        return 1;
    }
    printf("drawprep_unknown_build_test: ALL PASSED\n");
    return 0;
}
