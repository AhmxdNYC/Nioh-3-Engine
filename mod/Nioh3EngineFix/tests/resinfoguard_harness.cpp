// resinfoguard_harness.cpp - ResInfoGuard offline test (src/resinfoguard.cpp, GitHub #145). Not a game test.
// Finds the header check (v2.02 2E0384) by pattern in a copy of a whole game dump and checks the branch rewrite.
// resinfoguard_harness.exe <Nioh3.dump.exe> prints ALL OK, exit 0.
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "../../crash_guards/resinfoguard.h"
#include "../../shared/tests/dump_image.h"

namespace {

int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            ++g_fail;                                  \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

char g_logBuf[8192];
size_t g_logLen = 0;
void Log(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    printf("  log: %s\n", line);
    const size_t n = strlen(line);
    if (g_logLen + n + 2 < sizeof g_logBuf) {
        memcpy(g_logBuf + g_logLen, line, n);
        g_logLen += n;
        g_logBuf[g_logLen++] = '\n';
        g_logBuf[g_logLen] = 0;
    }
}
bool LogHas(const char* s) { return strstr(g_logBuf, s) != nullptr; }

uint8_t* g_img = nullptr;

std::wstring WriteIni(const wchar_t* name, const char* body) {
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    std::wstring p = std::wstring(dir) + name;
    FILE* fp = _wfopen(p.c_str(), L"wb");
    if (!fp) return L"";
    fputs(body, fp);
    fclose(fp);
    return p;
}

int32_t Rel(const uint8_t* site) {
    int32_t r = 0;
    memcpy(&r, site + 2, 4);
    return r;
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    const char* dump = argc > 1 ? argv[1] : "re\\Nioh3.dump.exe";
    g_img = dumpimg::Load(dump);
    if (!g_img) return 2;
    const uint32_t jne = Grva(resinfoguard::kJne);
    CHECK(jne != 0, "header check not found");
    if (!jne) return 1;

    uint8_t* site = g_img + jne;
    const int32_t stock = Rel(site);
    const uint8_t* cold = site + 6 + stock;
    CHECK(site[0] == 0x0F && site[1] == 0x85 && site[6] == 0xB0 && site[7] == 0x01, "stock jne shape");
    CHECK(cold[0x1C] == 0x32 && cold[0x1D] == 0xC0, "false return is xor al, al");

    const std::wstring off = WriteIni(L"rig_off.ini", "[General]\r\nResInfoGuard = 0\r\n");
    resinfoguard::StartInfo si{};
    si.log = &Log;
    si.iniPath = off.c_str();
    si.base = reinterpret_cast<uintptr_t>(g_img);
    si.knownBuild = false;
    resinfoguard::Start(si);
    CHECK(!resinfoguard::Installed(), "ini 0 installed");
    CHECK(Rel(site) == stock, "ini 0 changed the branch");
    CHECK(LogHas("RESINFOGUARD: off"), "missing off log");

    site[0] = 0x90;
    g_logLen = 0;
    g_logBuf[0] = 0;
    const std::wstring on = WriteIni(L"rig_on.ini", "[General]\r\nResInfoGuard = 1\r\n");
    si.iniPath = on.c_str();
    resinfoguard::Start(si);
    CHECK(!resinfoguard::Installed(), "installed over changed bytes");
    CHECK(LogHas("bytes differ"), "missing refuse log");
    site[0] = 0x0F;

    g_logLen = 0;
    g_logBuf[0] = 0;
    resinfoguard::Start(si);
    CHECK(resinfoguard::Installed(), "default not installed");
    CHECK(LogHas("RESINFOGUARD: installed"), "missing install log");
    const int32_t neu = Rel(site);
    CHECK(neu == stock + 0x1C, "rel %d want stock+0x1C", neu);
    const uint8_t* landed = site + 6 + neu;
    CHECK(landed[0] == 0x32 && landed[1] == 0xC0 && landed[2] == 0xE9, "lands on xor al, al; jmp");
    CHECK(site[6] == 0xB0 && site[7] == 0x01, "success path mov al, 1 moved");
    CHECK(cold[23] == 0xE8, "assert call removed");

    resinfoguard::Start(si);
    CHECK(Rel(site) == neu, "second start patched again");

    if (g_fail) {
        printf("%d FAILED\n", g_fail);
        return 1;
    }
    printf("ALL OK\n");
    return 0;
}
