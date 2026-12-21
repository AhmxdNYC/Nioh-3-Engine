// fhlinger_off_test.cpp - #299: FileLinger is opt-in ([Patches] FileLinger = 1). With it off (0, missing, anything but 1):
//  A. fhlinger::Start (the real perf/fhlinger.cpp) makes no game-address lookup, reads / writes no game byte, swaps no vtable
//     slot, writes no log line and no skipped.txt line - also on a build where every pattern is missing.
//  B. gamerva::Verify on a build where every rvas.json pattern is missing: the 7 fhlinger.cpp entries (incl. the new vt+8
//     RefRelease 0x493024) are quiet (dllmain calls QuietFile("fhlinger.cpp") when FileLinger != 1): no Report line, not in
//     the "missing" count; every other entry is still counted and noted. Entries shared with another file never go quiet.
// With FileLinger = 1 the same fake build gives "not installed" + a skipped line (the harness sees what it should).
// Fake image (VirtualAlloc, PE header + one executable section of filler). Run by build.bat.
#define _CRT_SECURE_NO_WARNINGS
#include "../src/rvas_gen.h"
#define GAMERVA_MOD_NAME "EngineFix"
#include "../../shared/gamerva_impl.h"
#include "../../perf/fhlinger.cpp"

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
    char b[1024];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    g_logText += b;
    g_logText += "\n";
}

static int g_lookups = 0;
static uint32_t MissResolve(uint32_t) {  // an unknown build where no pattern is found
    ++g_lookups;
    return 0;
}

static std::string ReadAll(const wchar_t* path) {
    std::string s;
    if (FILE* f = _wfopen(path, L"rb")) {
        char b[4096];
        size_t n;
        while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
        fclose(f);
    }
    return s;
}

constexpr size_t kImage = 0x40000;

int main() {
    wchar_t tmp[MAX_PATH], ini[MAX_PATH], skipped[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    swprintf(ini, MAX_PATH, L"%sfhlinger_off_test_%lu.ini", tmp, GetCurrentProcessId());
    swprintf(skipped, MAX_PATH, L"%sfhlinger_off_test_%lu.skipped.txt", tmp, GetCurrentProcessId());
    DeleteFileW(ini);
    DeleteFileW(skipped);
    PSkip_SetPathForTest(skipped);

    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, kImage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img) { printf("FAIL: no image buffer\n"); return 1; }
    memset(img, 0xA5, kImage);
    auto* dos = (IMAGE_DOS_HEADER*)img;
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto* nt = (IMAGE_NT_HEADERS64*)(img + 0x80);
    memset(nt, 0, sizeof *nt);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt->FileHeader.TimeDateStamp = 0x6B300000;  // a DLC2-era build newer than any known one
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = (DWORD)kImage;
    auto* sec = IMAGE_FIRST_SECTION(nt);
    memset(sec, 0, sizeof *sec);
    memcpy(sec->Name, ".text", 5);
    sec->VirtualAddress = 0x1000;
    sec->Misc.VirtualSize = (DWORD)(kImage - 0x1000);
    sec->Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ | IMAGE_SCN_CNT_CODE;
    const std::string before((const char*)img, kImage);

    // ---- A. fhlinger::Start with FileLinger off: nothing at all ----
    gamerva::g_known = false;
    gamerva::g_resolve = &MissResolve;
    const wchar_t* offValues[] = {nullptr, L"0", L"2", L"-1", L""};
    for (const wchar_t* v : offValues) {
        WritePrivateProfileStringW(L"Patches", L"FileLinger", v, ini);  // nullptr = key removed (the shipped default: 0)
        g_lookups = 0;
        g_logText.clear();
        fhlinger::StartInfo si;
        si.log = &TestLog;
        si.iniPath = ini;
        si.base = (uintptr_t)img;
        si.knownBuild = false;
        fhlinger::Start(si);
        CHECK(g_lookups == 0);  // no Grva() at all: no pattern lookup, so a missing pattern can't matter
        CHECK(g_logText.empty());
        CHECK(GetFileAttributesW(skipped) == INVALID_FILE_ATTRIBUTES);  // no skipped.txt line -> no Mod Forge WARN
        CHECK(memcmp(before.data(), img, kImage) == 0);  // no game byte touched
        CHECK(fhlinger::g_vt == 0 && fhlinger::g_refRel == 0 && fhlinger::g_unreg == nullptr);  // no hook state set
        si.knownBuild = true;  // v2.02: the same
        fhlinger::Start(si);
        CHECK(g_lookups == 0 && g_logText.empty() && memcmp(before.data(), img, kImage) == 0);
    }

    // ---- B. Verify with fhlinger.cpp quiet (dllmain, FileLinger != 1) on a build where every pattern is missing ----
    CHECK(!gamerva::QuietOnly(0x493024));  // nothing quiet yet
    gamerva::Init((uintptr_t)img, false, &TestLog);
    gamerva::QuietFile("fhlinger.cpp");
    const uint32_t flRvas[] = {0x491B30, 0x493024, 0x493050, 0x4930B0, 0x4930B5, 0x751784, 0x38F4E38};
    for (uint32_t r : flRvas) CHECK(gamerva::QuietOnly(r));
    CHECK(!gamerva::QuietOnly(0x490D97));  // dxb_pack.cpp's: never quiet
    CHECK(!gamerva::QuietOnly(0x12345));   // not in the table: never quiet
    int none = 0;
    for (int i = 0; i < gamerva::rvas::kCount; ++i) none += gamerva::rvas::kDefs[i].kind == gamerva::rvas::kNone;
    g_logText.clear();
    const int bad = gamerva::Verify();
    CHECK(bad == gamerva::rvas::kCount - none - 7);  // every other entry still counted missing
    CHECK(g_logText.find("game RVAs: 7 more not found, used only by features that are off") != std::string::npos);
    char missTxt[64];
    snprintf(missTxt, sizeof missTxt, "%d missing:", bad);
    CHECK(g_logText.find(missTxt) != std::string::npos);
    const std::string sk = ReadAll(skipped);
    CHECK(sk.find(PSKIP_ADDR_TAG) != std::string::npos);  // other entries are still noted
    for (uint32_t r : flRvas) {
        char t[48];
        snprintf(t, sizeof t, PSKIP_ADDR_TAG "%X ", r);
        CHECK(sk.find(t) == std::string::npos);
        snprintf(t, sizeof t, " %X ", r);
        CHECK(g_logText.find(t) == std::string::npos);
    }
    CHECK(g_pskip.count[0] == 0);  // no named feature line

    // ---- control: FileLinger = 1 on the same build -> it does look, refuses and says so ----
    DeleteFileW(skipped);
    PSkip_SetPathForTest(skipped);
    gamerva::g_resolve = &MissResolve;
    gamerva::g_sitesMissing = nullptr;
    WritePrivateProfileStringW(L"Patches", L"FileLinger", L"1", ini);
    g_lookups = 0;
    g_logText.clear();
    fhlinger::StartInfo on;
    on.log = &TestLog;
    on.iniPath = ini;
    on.base = (uintptr_t)img;
    on.knownBuild = false;
    fhlinger::Start(on);
    CHECK(g_lookups > 0);
    CHECK(g_logText.find("FileLinger: not installed (game bytes differ)") != std::string::npos);
    CHECK(ReadAll(skipped).find("FileLinger") != std::string::npos);
    CHECK(memcmp(before.data(), img, kImage) == 0);

    DeleteFileW(ini);
    DeleteFileW(skipped);
    VirtualFree(img, 0, MEM_RELEASE);
    if (g_fail) {
        printf("fhlinger_off_test: %d FAILED\n", g_fail);
        return 1;
    }
    printf("fhlinger_off_test: OK (FileLinger off: no lookup, no byte, no slot, no log, no Report line; Verify keeps its 7 "
           "entries quiet)\n");
    return 0;
}
