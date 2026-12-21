// autocont::Start base vs split behaviour driver (M6 P5c, cx-pc2 #160219). Build twice, once per tree:
//   cl /EHsc /std:c++17 /O2 /DAC_SRC=\"<tree>/mod/Nioh3EngineFix/src/autocont.cpp\" autocont_start_diff.cpp kernel32.lib user32.lib
// run each exe with case 0,1,2,... until it prints END (exit 3); diff the two outputs. One case per process (Start installs once).
// Fake image = C:/nioh3-re/Nioh3.mem.bin (flat v2.02, RVA = offset). argv: case index.
#include AC_SRC
#include <cstdio>
#include <cstdarg>
#include <string>
static void Log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
static bool Cover() { return true; }
struct R { uint32_t rva, len; };
static const R kR[] = {{0x1CECAED, 5}, {0x1CECAE4, 54}, {0x1CECB24, 16}};
int main(int argc, char** argv) {
    (void)argc;
    int c = atoi(argv[1]);
    FILE* f = fopen("C:/nioh3-re/Nioh3.mem.bin", "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    fread(img, 1, n, f); fclose(f);
    memcpy(img + 0x1CECAED, "\xE8\x5E\x6E\x59\xFE", 5);   // dump was taken with AutoContinue installed: stock call back
    const uintptr_t b = (uintptr_t)img;
    autocont::StartInfo si; si.log = Log; si.base = b; si.knownBuild = true; si.coverPermission = Cover;
    wchar_t cwd[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, cwd);
    std::wstring ini = std::wstring(cwd) + L"\\ac_ini" + std::to_wstring(GetCurrentProcessId()) + L".ini";
    DeleteFileW(ini.c_str());
    si.iniPath = ini.c_str();
    const char* what = "good";
    WritePrivateProfileStringW(L"General", L"AutoContinueLoad", L"1", ini.c_str());
    int k = c - 9;
    if (c == 0) { WritePrivateProfileStringW(L"General", L"AutoContinueLoad", L"0", ini.c_str()); what = "ini0"; }
    else if (c == 1) { WritePrivateProfileStringW(L"General", L"AutoContinueLoad", L"7", ini.c_str()); what = "ini7"; }
    else if (c == 2) { DeleteFileW(ini.c_str()); what = "noinifile"; }
    else if (c == 3) { si.base = 0; what = "base0"; }
    else if (c == 4) { si.log = nullptr; what = "nolog"; }
    else if (c == 5) { si.iniPath = nullptr; what = "noini"; }
    else if (c == 6) { si.coverPermission = nullptr; what = "nocover"; }
    else if (c == 7) { what = "good"; }
    else if (c == 8) { si.knownBuild = false; what = "unknownflag"; }
    else {
        int x = k / 2, flip = (k & 1) ? 0xFF : 0x01; bool done = false;
        for (const R& r : kR) { if (x < (int)r.len) { img[r.rva + x] ^= flip; printf("flip %X+%d ^%02X\n", r.rva, x, flip); done = true; break; } x -= r.len; }
        if (!done) { printf("END\n"); return 3; }
        what = "flip";
    }
    printf("case %d %s\n", c, what);
    volatile uint8_t* sw = autocont::Start(si);
    uint8_t* pg = autocont::g_page;
    printf("ret=%s switch=%s count=%ld\n", !sw ? "null" : (pg && (uint8_t*)sw == pg + autocont_thunk::kSwitch) ? "page+kSwitch" : "other",
           autocont::g_switch ? (autocont::g_switch == sw ? "=ret" : "other") : "null", autocont::Count());
    if (sw) printf("*switch=%u\n", *sw);
    printf("cover()=%d\n", autocont::CoverPermission() ? 1 : 0);
    const uint8_t* p = img + 0x1CECAED; printf("site: %02X", p[0]);
    int32_t rel; memcpy(&rel, p + 1, 4); uintptr_t t = b + 0x1CECAED + 5 + (intptr_t)rel;
    if (pg && t >= (uintptr_t)pg && t < (uintptr_t)pg + 4096) printf(" -> page+%llX\n", (unsigned long long)(t - (uintptr_t)pg));
    else printf(" -> img+%llX\n", (unsigned long long)(t - b));
    printf("fn %lX %lX %lX\n", autocont::g_thunkFunction.BeginAddress, autocont::g_thunkFunction.EndAddress, autocont::g_thunkFunction.UnwindData);
    if (pg) {
        if (DWORD64 ib = 0; RUNTIME_FUNCTION* rf = RtlLookupFunctionEntry((DWORD64)pg + 4, &ib, nullptr))
            printf("lookup: base=%s fn=%lX..%lX\n", ib == (DWORD64)pg ? "page" : "other", rf->BeginAddress, rf->EndAddress);
        else printf("lookup: none\n");
        const uintptr_t known[] = {(uintptr_t)(pg + autocont_thunk::kSwitch), b + 0x283950, (uintptr_t)&autocont::CoverPermission,
                                   (uintptr_t)(pg + autocont_thunk::kCount)};
        const char* kn[] = {"SWITCH", "CALLEE", "COVERFN", "COUNT"};
        for (size_t i = 0; i < 0x390;) {
            uint64_t v = 0; memcpy(&v, pg + i, 8); int hit = -1;
            for (int j = 0; j < 4; ++j) if (v == known[j]) hit = j;
            if (hit >= 0) { printf("<%s>", kn[hit]); i += 8; } else { printf("%02X", pg[i]); ++i; }
            if (i % 32 < (hit >= 0 ? 8u : 1u)) printf("\n");
        }
        printf("\n");
    } else printf("no page\n");
    fflush(stdout);
    DeleteFileW(ini.c_str());
    ExitProcess(0);
}
