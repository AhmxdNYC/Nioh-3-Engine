// sc_ini_shipped_test.cpp - a fresh install gets exactly the shipped Nioh3SoulCores.ini; an existing one is never overwritten.
#include <cstdio>
#include <cstring>
#include <cwchar>
#include "../sc_ini_shipped_io.h"
#include "../sc_ini_shipped.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main() {
    wchar_t dir[MAX_PATH], sc[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    swprintf(sc, MAX_PATH, L"%lssc_shipped_test_%lu.ini", dir, GetCurrentProcessId());
    DeleteFileW(sc);
    CHECK(!FileThere(sc) && !FileThere(L"") && !FileThere(nullptr));
    CHECK(WriteShipped(sc, kScShippedIni, (DWORD)(sizeof kScShippedIni - 1)) && FileThere(sc));
    wchar_t v[64];
    GetPrivateProfileStringW(L"Spirit", L"SoulCoreForms", L"<none>", v, 64, sc);
    CHECK(!wcscmp(v, L"1"));
    WritePrivateProfileStringW(L"Spirit", L"SoulCoreForms", L"0", sc);  // the player's value
    CHECK(!WriteShipped(sc, kScShippedIni, (DWORD)(sizeof kScShippedIni - 1)));
    GetPrivateProfileStringW(L"Spirit", L"SoulCoreForms", L"<none>", v, 64, sc);
    CHECK(!wcscmp(v, L"0"));
    DeleteFileW(sc);
    std::printf("%s sc_ini_shipped_test\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
