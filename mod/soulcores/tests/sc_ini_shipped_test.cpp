// sc_ini_shipped_test.cpp - a fresh install gets exactly the shipped Nioh3SoulCores.ini; an existing one is never overwritten.
#include <cstdio>
#include <cstring>
#include <cwchar>
#include "../sc_ini_shipped_io.h"
#include "../sc_ini_shipped.h"
#include "../sc_ini_defaults.h"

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
    // an ini from before the crouch cancel window left: its keys are let be, and the defaults of the others still arrive
    static const wchar_t* const kOld[][3] = {{L"Spirit", L"FormCrouchCancel", L"350"}, {L"Spirit", L"FormCrouchCancelKeepCore", L"0"},
        {L"SealHitsA5", L"5B402", L"4"}, {L"SealHelperLastA5", L"78A8D", L"1"}, {L"Spirit", L"SealExitEndPct", L"80"}};  // and what old versions learned
    for (const auto& k : kOld) WritePrivateProfileStringW(k[0], k[1], k[2], sc);
    WritePrivateProfileStringW(L"Spirit", L"SealSpeed", nullptr, sc);
    CHECK(sizeof kScIniDefaults / sizeof *kScIniDefaults == SC_INI_DEFAULTS_N);
    CHECK(IniDefaultsApply(sc, kScIniDefaults, SC_INI_DEFAULTS_N, SC_INI_DEFAULTS_REV, nullptr) == 1);
    GetPrivateProfileStringW(L"Spirit", L"SealSpeed", L"<none>", v, 64, sc);
    CHECK(!wcscmp(v, L"1.6"));
    for (const auto& k : kOld) { GetPrivateProfileStringW(k[0], k[1], L"<none>", v, 64, sc); CHECK(!wcscmp(v, k[2])); }
    DeleteFileW(sc);
    std::printf("%s sc_ini_shipped_test\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
