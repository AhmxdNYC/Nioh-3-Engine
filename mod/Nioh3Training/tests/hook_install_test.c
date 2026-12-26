// TASK #194914: the shared hook installers (mod/common/hook_install.h) refuse an rva not found on this build (Grva() == 0 -> B + 0 = PE header).
//   py -m ziglang cc -target x86_64-windows-gnu -O0 -fno-sanitize=alignment tests/hook_install_test.c -o build/hook_install_test.exe && build/hook_install_test.exe
//   (-fno-sanitize=alignment: the trampoline / site writes are unaligned stores by design, like the game-side code they copy)
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../shared/pattern_skip.h"

static uintptr_t B;
static int g_logs;
static void Log(const char* fmt, ...) { (void)fmt; ++g_logs; }
#include "../../common/hook_install.h"

static uint32_t g_found = 1;                                              // 1 = "this build has it"
static uint32_t Grva(uint32_t rva) { return g_found ? rva : 0; }          // the Training resolver's contract: 0 = not found
static __attribute__((aligned(4096))) uint8_t g_img[0x4000];              // fake image: B = g_img, code at rva 0x2000
static uint64_t (*o_slot)(uint64_t);
static uint64_t Detour(uint64_t x) { return x; }

static int SkipFileHas(const wchar_t* path, const char* needle) {
    char buf[4096] = {0}; DWORD n = 0;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    ReadFile(h, buf, sizeof buf - 1, &n, 0); CloseHandle(h);
    return strstr(buf, needle) != 0;
}

int main(void) {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp); swprintf(path, MAX_PATH, L"%lshook_install_test_%lu.skipped.txt", tmp, GetCurrentProcessId());
    PSkip_SetPathForTest(path);
    B = (uintptr_t)g_img;
    memcpy(g_img, "MZ\x90\x00\x03\x00\x00\x00", 8);
    static const uint8_t code[16] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x55, 0x56, 0x57, 0x41, 0x54, 0x90, 0x90, 0x90, 0x90};
    memcpy(g_img + 0x2000, code, sizeof code);
    uint8_t hdr[0x1000]; memcpy(hdr, g_img, sizeof hdr);

    // 1) not on this build: HookTr gives 0, HookPatch writes nothing, the PE header is untouched, one address Report line (v2.02 rva)
    g_found = 0;
    assert(HookTr(Grva(0x2B4A3C), 12) == 0);
    assert(g_logs == 1);
    assert(HookPatch(Grva(0x2B4A3C), 12, (void*)Detour) == 0);
    HOOK_SET(o_slot, Grva(0x2B4A3C), 12, Detour);
    assert(o_slot == 0);
    HOOK_SET(o_slot, Grva(0xA13878) + 8, 12, Detour);  // Grva(x) + small offset is below the first section page too
    assert(o_slot == 0);
    assert(!memcmp(hdr, g_img, sizeof hdr));
    assert(SkipFileHas(path, PSKIP_PREFIX "Training" PSKIP_ADDR_TAG "2B4A3C (rvas.json)"));
    assert(SkipFileHas(path, PSKIP_ADDR_TAG "A13878 (rvas.json)"));
    assert(!memcmp(g_img + 0x2000, code, sizeof code));

    // 2) found: trampoline = the copied bytes + jmp [rip] back to site + n, site = movabs rax, detour / jmp rax + nop fill
    g_found = 1;
    HOOK_SET(o_slot, Grva(0x2000), 13, Detour);
    const uint8_t* tr = (const uint8_t*)o_slot;
    assert(tr && !memcmp(tr, code, 13) && tr[13] == 0xFF && tr[14] == 0x25 && *(const uint32_t*)(tr + 15) == 0);
    assert(*(const uint64_t*)(tr + 19) == (uint64_t)(B + 0x2000 + 13));
    assert(g_img[0x2000] == 0x48 && g_img[0x2001] == 0xB8 && *(uint64_t*)(g_img + 0x2002) == (uint64_t)(void*)Detour);
    assert(g_img[0x200A] == 0xFF && g_img[0x200B] == 0xE0 && g_img[0x200C] == 0x90 && g_img[0x200D] == 0x90);
    assert(!memcmp(hdr, g_img, sizeof hdr));
    DeleteFileW(path);
    puts("hook_install_test: PASS");
    return 0;
}
