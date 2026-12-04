// #169145: R1 / L1OnWine / FGOnWine became -1 = auto (on under Wine/Proton, the old 0 on Windows). Proves Windows resolves all
// three to the old shipped value 0 for a fresh install, an upgraded old ini and a re-run, Wine resolves them to 1, explicit
// user values win, and the one-time migration (SpinCutDefaultV) flips only stale 0s and keeps a later manual 0.
// Uses the real Win32 profile API on temp copies (fixture = the Main PC's old installed ini from #155410: all three = 0).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../src/patch_defaults.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static std::string Read(const std::wstring& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static std::wstring Dir() { wchar_t b[MAX_PATH]; GetModuleFileNameW(nullptr, b, MAX_PATH); std::wstring s = b; return s.substr(0, s.find_last_of(L"\\/") + 1); }
static std::wstring Temp(const wchar_t* name) { wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); return std::wstring(t) + name; }
static int Raw(const wchar_t* k, const std::wstring& ini) { return (int)GetPrivateProfileIntW(L"Patches", k, -99999, ini.c_str()); }
// what LoadConfig gets: the profile read through the shipped table, then -1 resolved by OS
static int Eff(const wchar_t* k, const std::wstring& ini, bool wine) { return patchdef::SpinCutResolve(k, (int)patchdef::PatchIniInt(k, 0, ini.c_str()), wine); }
static const wchar_t* const kKeys[] = {L"R1", L"L1OnWine", L"FGOnWine"};

int main(int argc, char** argv) {
    std::wstring mod = argc > 1 ? std::wstring(argv[1], argv[1] + strlen(argv[1])) + L"\\" : Dir() + L"..\\";
    const std::wstring shipped = mod + L"Nioh3EngineFix.ini", old = mod + L"tests/fixtures/mainpc_old_ini_155410.ini";

    // table: shipped ini says -1 for all three; Windows auto = 0 (old value), Wine auto = 1
    CHECK(sizeof(patchdef::kSpinCutKeys) / sizeof(patchdef::kSpinCutKeys[0]) == 3);
    for (auto k : kKeys) {
        CHECK((int)GetPrivateProfileIntW(L"Patches", k, -7, shipped.c_str()) == -1);
        CHECK(patchdef::Shipped(k, 0) == -1);
        CHECK(patchdef::SpinCutAuto(k, false) == 0);
        CHECK(patchdef::SpinCutAuto(k, true) == 1);
        CHECK(patchdef::SpinCutResolve(k, 0, true) == 0 && patchdef::SpinCutResolve(k, 1, false) == 1);  // explicit wins
    }
    CHECK(patchdef::SpinCutAuto(L"r1", false) == 0 && patchdef::SpinCutAuto(L"fgonwine", true) == 1);  // case-insensitive
    CHECK(patchdef::SpinCutAuto(L"GF", true) == 0);  // not in the table
    // the stamp's keys are left to this migration, never to MigrateCpuFixDefaults (#155817)
    for (auto k : kKeys) {
        bool older = false;
        for (const auto& o : patchdef::kOlderMigrationKeys) older |= !_wcsicmp(o[0], k) && !wcscmp(o[1], L"SpinCutDefaultV");
        CHECK(older);
        for (const wchar_t* c : patchdef::kCpuFixMigrateKeys) CHECK(_wcsicmp(c, k) != 0);
    }

    // 1) fresh shipped ini: Windows = 0, Wine = 1; migration only adds the stamp
    const std::wstring a = Temp(L"spincut_169145_fresh.ini");
    CHECK(CopyFileW(shipped.c_str(), a.c_str(), FALSE));
    CHECK(patchdef::MigrateSpinCutDefaults(a.c_str()).empty());
    CHECK(Raw(L"SpinCutDefaultV", a) == 1);
    for (auto k : kKeys) CHECK(Raw(k, a) == -1 && Eff(k, a, false) == 0 && Eff(k, a, true) == 1);
    {
        std::string s = Read(a), f = Read(shipped);
        const std::string stamp = "SpinCutDefaultV=1\r\n";
        const size_t at = s.find(stamp);
        CHECK(at != std::string::npos);
        if (at != std::string::npos) s.erase(at, stamp.size());
        CHECK(s == f);
    }

    // 2) old ini (explicit 0s from an older packaged ini): flipped to -1 once; Windows still 0, Wine now 1
    const std::wstring b = Temp(L"spincut_169145_old.ini");
    CHECK(CopyFileW(old.c_str(), b.c_str(), FALSE));
    for (auto k : {L"L1OnWine", L"FGOnWine"}) CHECK(Raw(k, b) == 0);
    CHECK(Raw(L"R1", b) == 1);  // this ini dates from when R1 shipped 1: an explicit 1 is kept (on both OSes, as before)
    WritePrivateProfileStringW(L"Patches", L"R1", L"0", b.c_str());  // later packaged inis shipped R1 = 0 (ce6bd0ec)
    for (auto k : kKeys) CHECK(Eff(k, b, false) == 0 && Eff(k, b, true) == 0);  // before: the old behaviour on both
    const std::string note = patchdef::MigrateSpinCutDefaults(b.c_str());
    printf("old ini migrate:\n%s", note.c_str());
    CHECK(note == "ini migrate: R1 0->-1\nini migrate: L1OnWine 0->-1\nini migrate: FGOnWine 0->-1\n");
    for (auto k : kKeys) CHECK(Raw(k, b) == -1 && Eff(k, b, false) == 0 && Eff(k, b, true) == 1);
    CHECK(Raw(L"SpinCutDefaultV", b) == 1);
    const std::string once = Read(b);
    CHECK(patchdef::MigrateSpinCutDefaults(b.c_str()).empty());  // second run: byte-identical
    CHECK(Read(b) == once);
    // CpuFix migration (runs right after in LoadConfig) leaves them alone
    patchdef::MigrateCpuFixDefaults(b.c_str());
    for (auto k : kKeys) CHECK(Raw(k, b) == -1);
    // after the stamp a user's manual 0 sticks, and so does a manual 1 on Windows
    WritePrivateProfileStringW(L"Patches", L"FGOnWine", L"0", b.c_str());
    WritePrivateProfileStringW(L"Patches", L"R1", L"1", b.c_str());
    CHECK(patchdef::MigrateSpinCutDefaults(b.c_str()).empty());
    CHECK(Eff(L"FGOnWine", b, true) == 0 && Eff(L"R1", b, false) == 1);

    // 3) explicit 1s and missing keys are never touched by the migration
    const std::wstring c = Temp(L"spincut_169145_user.ini");
    CHECK(CopyFileW(old.c_str(), c.c_str(), FALSE));
    CHECK(Raw(L"R1", c) == 1);  // explicit 1 from the era R1 shipped 1: kept
    WritePrivateProfileStringW(L"Patches", L"L1OnWine", L"1", c.c_str());
    WritePrivateProfileStringW(L"Patches", L"FGOnWine", nullptr, c.c_str());
    CHECK(patchdef::MigrateSpinCutDefaults(c.c_str()).empty());
    CHECK(Raw(L"L1OnWine", c) == 1 && Raw(L"FGOnWine", c) == -99999 && Raw(L"R1", c) == 1);
    CHECK(Eff(L"FGOnWine", c, false) == 0 && Eff(L"FGOnWine", c, true) == 1 && Eff(L"R1", c, false) == 1);

    DeleteFileW(a.c_str()); DeleteFileW(b.c_str()); DeleteFileW(c.c_str());
    printf(g_fail ? "spincut_auto_test: %d FAIL\n" : "PASS spincut_auto_test%.0d\n", g_fail);
    return g_fail ? 1 : 0;
}
