// Ally offline smoke (zig c++ -target x86_64-windows-gnu -mcx16 -fms-extensions, run under Proton wine); not in build.bat.
// vo_harness.cpp - FGVO (#168806) install + call smoke on a fake image laid out like v2.02 (wrapper 6D7A68 bytes copied
// from the real dump, a fake VideoOut with the real head that returns rcx+rdx+r8+r9+arg5).
#include "../../perf/fgstamp.cpp"
namespace psoswap { uint32_t PsoSetId(const void*) { return 0; } int DescribeSet(uint32_t, char* b, size_t n) { if (n) b[0] = 0; return 0; } bool Tracking() { return false; } }
#include <cstdarg>
static char g_last[512];
static bool g_inst = false, g_win = false;
static void L(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_last, sizeof g_last, f, a); va_end(a); printf("LOG %s\n", g_last); if (strstr(g_last, "FGVO: installed")) g_inst = true; if (strstr(g_last, "FGVO: window") && strstr(g_last, "100 calls, 2.00 per Present")) g_win = true; }
int main() {
    const size_t size = 0x4800000;
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    auto* dos = (IMAGE_DOS_HEADER*)img; dos->e_magic = 0x5A4D; dos->e_lfanew = 0x80;
    auto* nt = (IMAGE_NT_HEADERS64*)(img + 0x80); nt->OptionalHeader.SizeOfImage = (DWORD)size;
    const uint8_t wrap[] = {0x48,0x83,0xEC,0x38,0x48,0x8B,0x0D,0x25,0x10,0x08,0x04,0x33,0xC0,0x48,0x85,0xC9,0x74,0x0D,0x4C,0x8B,0xC2,
                            0x4C,0x89,0x4C,0x24,0x20,0xE8,0x59,0x9D,0xA1,0x00,0x48,0x83,0xC4,0x38,0xC3};
    memcpy(img + 0x6D7A68, wrap, sizeof wrap);
    *(uint64_t*)(img + 0x6D7A73 + 0x4081025) = 1000;  // the wrapper's global (rcx)
    const uint8_t fn[] = {0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xEC,0x70,
                          0x48,0x8B,0x84,0x24,0xC0,0x00,0x00,0x00,  // mov rax,[rsp+C0h] (arg5)
                          0x48,0x01,0xC8, 0x48,0x01,0xD0, 0x4C,0x01,0xC0, 0x4C,0x01,0xC8,  // add rax,rcx/rdx/r8/r9
                          0x48,0x83,0xC4,0x70,0x41,0x5E,0x5F,0x5E,0x5D,0x5B,0xC3};
    memcpy(img + 0x10F17E0, fn, sizeof fn);
    FlushInstructionCache(GetCurrentProcess(), img, size);
    using W = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
    W w = (W)(img + 0x6D7A68);
    const uint64_t before = w(0, 7, 0, 3);   // 1000 + 7 + 7 + 3 + 3
    WritePrivateProfileStringW(L"Profiler", L"FgStamp", L"1", L".\\vo.ini");
    wchar_t ini[MAX_PATH]; GetFullPathNameW(L"vo.ini", MAX_PATH, ini, nullptr);
    fgstamp::Start(&L, ini, img);
    int fail = 0;
    if (img[0x6D7A82] != 0xE8 || !g_inst) { printf("FAIL install\n"); ++fail; }
    uint64_t after = 0;
    for (int i = 0; i < 100; ++i) after = w(0, 7, 0, 3);
    for (int i = 0; i < 50; ++i) fgstamp::OnFrame();
    if (before != 1020 || after != 1020) { printf("FAIL value before %llu after %llu\n", (unsigned long long)before, (unsigned long long)after); ++fail; }
    Sleep(1100);
    fgstamp::LogLine();
    printf("last: %s\n", g_last);
    if (!g_win) { printf("FAIL window line\n"); ++fail; }
    printf(fail ? "vo_harness: FAILED\n" : "vo_harness: ALL PASS\n");
    return fail;
}
