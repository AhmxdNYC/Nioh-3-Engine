// drawprep_p1e7_test.cpp - P1E7 (texture-loop prefetch) installs itself on a real game image, whatever its addresses are, and
// refuses changed code with a true log line. Loads one decrypted dump (file offset == address), finds the place by pattern like
// the mod and runs the real drawprep::Start with the real caves. One dump per process. Not a game test.
#include "../../perf/drawprep.cpp"
#include "../src/gamerva.cpp"

#include <cstdarg>
#include <string>

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    if (!ok) ++g_fail;
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}
static std::string g_text;
static void Log(const char* f, ...) {
    char b[1024];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_text += std::string(b) + "\n";
}

int main(int argc, char** argv) {
    using namespace drawprep;
    FILE* f = nullptr;
    if (argc != 2 || fopen_s(&f, argv[1], "rb") || !f) return printf("FAIL: no dump\n"), 1;
    fseek(f, 0, SEEK_END);
    const size_t n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    auto* img = (uint8_t*)VirtualAlloc(nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!img || fread(img, 1, n, f) != n) return printf("FAIL: dump not loaded\n"), 1;
    fclose(f);
    printf("%s\n", argv[1]);
    const uintptr_t b = (uintptr_t)img;
    gamerva::Init(b, false, &Log);  // false: every address by pattern
    wchar_t dir[MAX_PATH], ini[MAX_PATH], skip[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    swprintf(ini, MAX_PATH, L"%sp1e7_%lu.ini", dir, GetCurrentProcessId());
    swprintf(skip, MAX_PATH, L"%sp1e7_%lu.txt", dir, GetCurrentProcessId());
    PSkip_SetPathForTest(skip);
    for (const wchar_t* k : {L"DQ", L"W1B", L"RPA"}) WritePrivateProfileStringW(L"Patches", k, L"0", ini);
    WritePrivateProfileStringW(L"Patches", L"P1E7", L"1", ini);

    g_log = &Log;
    uint8_t* loop = img + Grva(kPfLoopRva);
    Check(loop != img && CheckPf(b), "the untouched game code is accepted");
    bool right = true, texts = true;
    for (size_t i = 0; i < sizeof kPfLoop; ++i) {
        loop[i] ^= 0x10;
        g_text.clear();
        const bool moves = (i >= 27 && i < 31) || (i >= 53 && i < 57) || (i >= 77 && i < 81);
        right &= CheckPf(b) == moves;
        if (!moves) texts &= g_text == "P1E7: the game code here (texture loop) is not what I know - skipped\n";
        loop[i] ^= 0x10;
    }
    Check(right, "any changed byte is refused, but for the address and the two call distances");
    Check(loop[24] == 0x4C && loop[25] == 0x8B && loop[26] == 0x05 && loop[52] == 0xE8 && loop[76] == 0xE8, "those 12 bytes belong to these three instructions");
    Check(texts, "the log says what is true");

    uint8_t before[sizeof kPfLoop];
    memcpy(before, loop, sizeof before);
    g_text.clear();
    StartInfo si;
    si.log = &Log;
    si.iniPath = ini;
    si.base = b;
    Start(si);
    uint8_t* site = loop + 6;
    int32_t d;
    memcpy(&d, site + 1, 4);
    const uint8_t* tramp = site + 5 + d;
    Check(P1e7Switch() && *P1e7Switch() == 1 && g_text.find("P1E7: texture-loop prefetch") != std::string::npos, "installed and on");
    Check(site[0] == 0xE9 && site[5] == 0x66 && site[6] == 0x90 && tramp == g_page + 0x10, "the site jumps to its trampoline");
    void* to;
    memcpy(&to, g_page + 0x16, 8);
    Check(to == (void*)&caveP1e7 && dp_p1e7_resume == (uint64_t)(uintptr_t)(site + 7), "which goes to the cave, which goes back behind the site");
    memcpy(loop + 6, before + 6, 7);
    Check(memcmp(loop, before, sizeof before) == 0, "nothing else in the loop is changed");
    DeleteFileW(ini);
    DeleteFileW(skip);
    printf(g_fail ? "FAILED: %d\n" : "ALL PASSED\n", g_fail);
    return g_fail != 0;
}
