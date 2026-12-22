// sonypad_install_test.cpp - the real sonypad.cpp on a decrypted game image, address by byte pattern: which bytes it writes, and that it
// writes nothing when the bytes are not the game's. No game code runs. sonypad_install_test <dump> <site rva hex> | <dump> none
#include <windows.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../../../shared/gamerva.h"
#include "../sonypad.h"

static std::string g_log;
static void Log(const char* f, ...) {
    char b[1024];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_log += b;
    g_log += '\n';
}
static int Fail(const char* why) { std::printf("FAIL: %s\n%s", why, g_log.c_str()); return 1; }

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const bool none = !strcmp(argv[2], "none");  // a version whose pad code is another one: hands off
    const uint32_t site = none ? 0 : strtoul(argv[2], nullptr, 16);
    FILE* f = nullptr;
    if (fopen_s(&f, argv[1], "rb") || !f) return Fail("no dump");
    _fseeki64(f, 0, SEEK_END);
    const size_t n = (size_t)_ftelli64(f);
    _fseeki64(f, 0, SEEK_SET);
    auto* img = static_cast<uint8_t*>(VirtualAlloc(nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!img || fread(img, 1, n, f) != n) return Fail("the dump cannot be read");
    fclose(f);
    DWORD old;
    VirtualProtect(img, n, PAGE_EXECUTE_READ, &old);
    std::vector<uint8_t> was(img, img + n);
    gamerva::Init((uintptr_t)img, false, &Log);  // as on a version nobody has seen: every address by its pattern
    gamerva::Verify();
    sonypad::StartInfo si;
    si.log = &Log;
    si.base = (uintptr_t)img;
    si.menuOpen = [] { return false; };
    si.owner = "Menu";
    auto changed = [&] { std::vector<size_t> at; for (size_t i = 0; i < n; ++i) if (img[i] != was[i]) at.push_back(i); return at; };
    if (none) return sonypad::Start(si) || !changed().empty() ? Fail("it must leave this version alone") : (std::puts("left alone"), 0);

    // one byte after the call is not the game's: another patch or version
    VirtualProtect(img, n, PAGE_READWRITE, &old);
    img[site + 5] ^= 0xFF;
    was[site + 5] ^= 0xFF;
    VirtualProtect(img, n, PAGE_EXECUTE_READ, &old);
    if (sonypad::Start(si) || !changed().empty() || g_log.find("SonyPad: not installed") == std::string::npos) return Fail("it wrote over changed code");
    VirtualProtect(img, n, PAGE_READWRITE, &old);
    img[site + 5] ^= 0xFF;
    was[site + 5] ^= 0xFF;
    VirtualProtect(img, n, PAGE_EXECUTE_READ, &old);

    if (!sonypad::Start(si)) return Fail("not installed");
    const auto at = changed();
    if (at.empty() || at.front() < site + 1 || at.back() > site + 4) return Fail("bytes outside the call's target changed");
    if (img[site] != 0xE8) return Fail("the call is gone");
    int32_t rel;
    memcpy(&rel, img + site + 1, 4);
    const uint8_t* stub = img + site + 5 + rel;
    uint64_t target;
    memcpy(&target, stub + 6, 8);
    static const uint8_t kJmp[] = {0xFF, 0x25, 0, 0, 0, 0};
    HMODULE mod = nullptr;
    if (memcmp(stub, kJmp, 6) || !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)target, &mod) ||
        mod != GetModuleHandleA(nullptr)) return Fail("the call does not end in our own function");
    MEMORY_BASIC_INFORMATION mb{};
    VirtualQuery(img + site, &mb, sizeof mb);
    if (mb.Protect != PAGE_EXECUTE_READ) return Fail("the page's protection was not put back");
    if (g_log.find("SonyPad: installed") == std::string::npos) return Fail("no log line");
    if (sonypad::Start(si)) return Fail("installed twice");
    std::printf("only the call at %X changed, it ends in our function\n", site);
    return 0;
}
