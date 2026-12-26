// #155425 stale-ini fix: missing [Patches] keys read as the shipped value; explicit stale 0s of the generated flip list
// (cpufix_flip_keys.h = keys an older packaged ini shipped as 0, rule #155562) flip once; keys that never shipped 0 keep the 0.
// Uses the real Win32 profile API on temp copies (fixture = the Main PC's old installed ini from #155410, AABB/J1/LK = 0, no DQ/BPO/MA).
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
// per-process names: parallel EngineFix builds (rewrite seats) share %TEMP% and must not clobber each other's fixtures
static std::wstring Temp(const wchar_t* name) { wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); return std::wstring(t) + std::to_wstring(GetCurrentProcessId()) + L"_" + name; }
static int Raw(const wchar_t* k, const std::wstring& ini) { return (int)GetPrivateProfileIntW(L"Patches", k, -99999, ini.c_str()); }
static int Eff(const wchar_t* k, const std::wstring& ini) { return (int)patchdef::PatchIniInt(k, 0, ini.c_str()); }

int main(int argc, char** argv) {
    // argv[1] = mod dir (contains Nioh3EngineFix.ini and tests\fixtures)
    std::wstring mod = argc > 1 ? std::wstring(argv[1], argv[1] + strlen(argv[1])) + L"\\" : Dir() + L"..\\";
    const std::wstring shipped = mod + L"Nioh3EngineFix.ini", old = mod + L"tests/fixtures/mainpc_old_ini_155410.ini";
    const wchar_t* six[] = {L"AABB", L"J1", L"LK", L"BPO", L"DQ", L"MA"};

    // table = shipped ini
    for (auto k : six) CHECK(patchdef::Shipped(k, 0) == (int)GetPrivateProfileIntW(L"Patches", k, -7, shipped.c_str()));
    for (auto k : six) CHECK(patchdef::Shipped(k, 0) == 1);
    CHECK(patchdef::Shipped(L"aabb", 0) == 1);           // case-insensitive like the profile API
    CHECK(patchdef::Shipped(L"W6", 0) == -1);            // auto stays auto
    CHECK(patchdef::Shipped(L"NoSuchKey", 5) == 5);
    CHECK(patchdef::Shipped(L"CpuFixDefaultV", 0) == 0); // stamp never comes from the table
    CHECK(patchdef::SecIniInt(L"Tuning", L"AABB", 4, L"Z:/nope.ini") == 4);  // other sections keep their def

    // 1) old Main PC ini: before, AABB/J1/LK explicit 0, BPO/DQ/MA missing
    const std::wstring a = Temp(L"stale_ini_155425_old.ini");
    CHECK(CopyFileW(old.c_str(), a.c_str(), FALSE));
    CHECK(Raw(L"AABB", a) == 0 && Raw(L"J1", a) == 0 && Raw(L"LK", a) == 0);
    CHECK(Raw(L"BPO", a) == -99999 && Raw(L"DQ", a) == -99999 && Raw(L"MA", a) == -99999);
    for (auto k : {L"BPO", L"DQ", L"MA"}) CHECK(Eff(k, a) == 1);  // half 1: missing -> shipped
    // expected note = every generated-list key that is an explicit 0 in the fixture, in list order
    std::string want;
    int listed0 = 0;
    for (const wchar_t* k : patchdef::kCpuFixMigrateKeys) {
        if (Raw(k, a) != 0) continue;
        char b[96];
        snprintf(b, sizeof(b), "ini migrate: %ls 0->%d\n", k, patchdef::Shipped(k, 0));
        want += b;
        ++listed0;
    }
    // user 0s for keys that never shipped 0 (rule #155562), or ship 0 again (E1), must survive the migration
    const wchar_t* keep0[] = {L"WorkerCap", L"AS0", L"M1", L"X1", L"TS", L"LC", L"SPR", L"E1"};
    for (auto k : keep0) CHECK(Raw(k, a) == 0);
    std::string note = patchdef::MigrateCpuFixDefaults(a.c_str());
    printf("old ini migrate (%d keys):\n%s", listed0, note.c_str());
    CHECK(note == want);
    CHECK(listed0 == 13);  // AABB J1 LK + FPC M2 S1 IK ED WG SPF RWb GL1 LW (#155560 / #155562)
    CHECK(note.find("ini migrate: AABB 0->1\n") != std::string::npos && note.find("ini migrate: GL1 0->1\n") != std::string::npos);
    for (auto k : keep0) CHECK(Raw(k, a) == 0);
    for (const wchar_t* k : patchdef::kCpuFixMigrateKeys) CHECK(Raw(k, a) != 0);
    for (auto k : six) CHECK(Eff(k, a) == 1);
    CHECK(Raw(L"CpuFixDefaultV", a) == 1);
    CHECK(Raw(L"DSDefaultV", a) == 1);  // other stamps untouched
    // second run flips nothing, file byte-identical
    const std::string once = Read(a);
    CHECK(patchdef::MigrateCpuFixDefaults(a.c_str()).empty());
    CHECK(Read(a) == once);
    // after the stamp a user's own 0 stays 0
    WritePrivateProfileStringW(L"Patches", L"LK", L"0", a.c_str());
    CHECK(patchdef::MigrateCpuFixDefaults(a.c_str()).empty());
    CHECK(Eff(L"LK", a) == 0);

    // 2) fresh shipped ini: no value changes; only the stamp is added
    const std::wstring b = Temp(L"stale_ini_155425_fresh.ini");
    CHECK(CopyFileW(shipped.c_str(), b.c_str(), FALSE));
    CHECK(patchdef::MigrateCpuFixDefaults(b.c_str()).empty());
    for (auto k : six) CHECK(Raw(k, b) == 1);
    {
        std::string s = Read(b), f = Read(shipped);
        const std::string stamp = "CpuFixDefaultV=1\r\n";
        const size_t at = s.find(stamp);
        CHECK(at != std::string::npos);
        if (at != std::string::npos) s.erase(at, stamp.size());
        CHECK(s == f);
    }
    const std::string fresh1 = Read(b);
    CHECK(patchdef::MigrateCpuFixDefaults(b.c_str()).empty());
    CHECK(Read(b) == fresh1);

    // 3) ini with an explicit nonzero value (e.g. BPO = 2 installed-off) is never touched
    const std::wstring c = Temp(L"stale_ini_155425_two.ini");
    CHECK(CopyFileW(old.c_str(), c.c_str(), FALSE));
    WritePrivateProfileStringW(L"Patches", L"BPO", L"2", c.c_str());
    patchdef::MigrateCpuFixDefaults(c.c_str());
    CHECK(Raw(L"BPO", c) == 2);

    // 4) #155817: keys an older one-time migration already flipped (its stamp present) keep a later manual 0
    for (const auto& o : patchdef::kOlderMigrationKeys)
        for (const wchar_t* k : patchdef::kCpuFixMigrateKeys) CHECK(_wcsicmp(o[0], k) != 0);  // never in both lists
    CHECK(sizeof(patchdef::kOlderMigrationKeys) / sizeof(patchdef::kOlderMigrationKeys[0]) >= 6);  // R1 L1OnWine FGOnWine DS RC KidstsCap ...
    const std::wstring d = Temp(L"stale_ini_155817_manual0.ini");
    CHECK(CopyFileW(old.c_str(), d.c_str(), FALSE));
    WritePrivateProfileStringW(L"Patches", L"CpuFixDefaultV", nullptr, d.c_str());
    for (const auto& o : patchdef::kOlderMigrationKeys) {
        WritePrivateProfileStringW(L"Patches", o[1], L"1", d.c_str());
        WritePrivateProfileStringW(L"Patches", o[0], L"0", d.c_str());
    }
    const std::string note4 = patchdef::MigrateCpuFixDefaults(d.c_str());
    for (const auto& o : patchdef::kOlderMigrationKeys) {
        CHECK(Raw(o[0], d) == 0);
        char pfx[64];
        snprintf(pfx, sizeof(pfx), "ini migrate: %ls 0->", o[0]);
        CHECK(note4.find(pfx) == std::string::npos);
    }
    CHECK(Raw(L"CpuFixDefaultV", d) == 1);

    // #174048: a read-only ini keeps its 0 and the log line says FAILED instead of claiming the flip.
    const std::wstring ro = Temp(L"nioh3_migrate_ro.ini");
    SetFileAttributesW(ro.c_str(), FILE_ATTRIBUTE_NORMAL);
    CHECK(WritePrivateProfileStringW(L"General", L"FullRate120", L"0", ro.c_str()));
    CHECK(SetFileAttributesW(ro.c_str(), FILE_ATTRIBUTE_READONLY));
    const std::string roNote = patchdef::MigrateWrite(L"General", L"FullRate120", L"1", ro.c_str());
    printf("read-only ini: %s", roNote.c_str());
    CHECK(roNote.rfind("ini migrate: FullRate120 0->1 FAILED", 0) == 0);
    CHECK((int)GetPrivateProfileIntW(L"General", L"FullRate120", -7, ro.c_str()) == 0);
    SetFileAttributesW(ro.c_str(), FILE_ATTRIBUTE_NORMAL);
    CHECK(patchdef::MigrateWrite(L"General", L"FullRate120", L"1", ro.c_str()) == "ini migrate: FullRate120 0->1\n");
    CHECK((int)GetPrivateProfileIntW(L"General", L"FullRate120", -7, ro.c_str()) == 1);
    DeleteFileW(ro.c_str());

    // human #188739 (v1.9.0): an old ini with TG = 1 gets TG = 0 once (GH #256); then a manual TG = 1 sticks.
    const std::wstring tgi = Temp(L"nioh3_tg_188739.ini");
    CHECK(CopyFileW(old.c_str(), tgi.c_str(), FALSE));
    WritePrivateProfileStringW(L"Patches", L"TGDefaultV", nullptr, tgi.c_str());
    CHECK(WritePrivateProfileStringW(L"Patches", L"TG", L"1", tgi.c_str()));
    CHECK(WritePrivateProfileStringW(L"Patches", L"AW", L"1", tgi.c_str()));
    const std::string tgNote = patchdef::MigrateTGOff(tgi.c_str());
    printf("TG migrate: %s", tgNote.c_str());
    CHECK(tgNote == "ini migrate: TG 1->0 (GH #256, human #188739)\n");
    CHECK(Raw(L"TG", tgi) == 0 && Raw(L"TGDefaultV", tgi) == 1);
    CHECK(Raw(L"AW", tgi) == 1);                                   // other keys untouched
    CHECK(WritePrivateProfileStringW(L"Patches", L"TG", L"1", tgi.c_str()));  // user turns it back on
    CHECK(patchdef::MigrateTGOff(tgi.c_str()).empty());
    CHECK(Raw(L"TG", tgi) == 1);                                   // manual 1 sticks
    WritePrivateProfileStringW(L"Patches", L"TGDefaultV", nullptr, tgi.c_str());
    CHECK(WritePrivateProfileStringW(L"Patches", L"TG", L"0", tgi.c_str()));
    CHECK(patchdef::MigrateTGOff(tgi.c_str()).empty());           // TG already 0: no flip, only the stamp
    CHECK(Raw(L"TG", tgi) == 0 && Raw(L"TGDefaultV", tgi) == 1);
    WritePrivateProfileStringW(L"Patches", L"TGDefaultV", nullptr, tgi.c_str());
    WritePrivateProfileStringW(L"Patches", L"TG", nullptr, tgi.c_str());
    CHECK(patchdef::MigrateTGOff(tgi.c_str()).empty());           // missing TG stays missing (reads as shipped 0)
    CHECK(Raw(L"TG", tgi) == -99999 && Raw(L"TGDefaultV", tgi) == 1);
    CHECK(patchdef::Shipped(L"TG", 7) == 0);                       // shipped default stays 0
    DeleteFileW(tgi.c_str());

    // Rewrite v2 one-time red-flag cleanup: risky experimental switches flipped off once; safe keys & later manual opt-ins stick.
    {
        const std::wstring rfi = Temp(L"nioh3_redflag_v2.ini");
        CHECK(CopyFileW(old.c_str(), rfi.c_str(), FALSE));
        WritePrivateProfileStringW(L"Patches", L"RedFlagCleanV", nullptr, rfi.c_str());
        for (const wchar_t* k : {L"PoolConsolidate", L"TG", L"LPVR", L"SKYR", L"FOGT", L"CLDR", L"NS", L"PFG", L"FWP"})
            CHECK(WritePrivateProfileStringW(L"Patches", k, L"1", rfi.c_str()));
        CHECK(WritePrivateProfileStringW(L"Patches", L"AS", L"1", rfi.c_str()));          // safe shipped-on key: stays 1
        CHECK(WritePrivateProfileStringW(L"GpuOpt", L"Barriers", L"1", rfi.c_str()));     // safe: stays 1
        CHECK(WritePrivateProfileStringW(L"GpuOpt", L"R2a", L"1", rfi.c_str()));          // safe Proton rewrite: stays 1
        CHECK(WritePrivateProfileStringW(L"GpuOpt", L"R2b", L"1", rfi.c_str()));          // risky: -> 0
        CHECK(WritePrivateProfileStringW(L"GpuOpt", L"R1", L"1", rfi.c_str()));           // risky: -> 0
        CHECK(WritePrivateProfileStringW(L"Latency", L"FrameWarp", L"1", rfi.c_str()));   // experimental: -> 0
        CHECK(WritePrivateProfileStringW(L"Latency", L"MaxFrameLatency", L"3", rfi.c_str()));  // +33ms lag: -> 0
        const std::string rfNote = patchdef::MigrateRedFlagOff(rfi.c_str());
        CHECK(!rfNote.empty() && rfNote.find("PoolConsolidate 1->0") != std::string::npos);
        CHECK(rfNote.find("R2b 1->0") != std::string::npos && rfNote.find("MaxFrameLatency 3->0") != std::string::npos);
        for (const wchar_t* k : {L"PoolConsolidate", L"TG", L"LPVR", L"SKYR", L"FOGT", L"CLDR", L"NS", L"PFG", L"FWP"})
            CHECK(Raw(k, rfi) == 0);
        CHECK(Raw(L"AS", rfi) == 1 && Raw(L"RedFlagCleanV", rfi) == 1);
        CHECK((int)GetPrivateProfileIntW(L"GpuOpt", L"Barriers", -9, rfi.c_str()) == 1);
        CHECK((int)GetPrivateProfileIntW(L"GpuOpt", L"R2a", -9, rfi.c_str()) == 1);
        CHECK((int)GetPrivateProfileIntW(L"GpuOpt", L"R2b", -9, rfi.c_str()) == 0);
        CHECK((int)GetPrivateProfileIntW(L"GpuOpt", L"R1", -9, rfi.c_str()) == 0);
        CHECK((int)GetPrivateProfileIntW(L"Latency", L"FrameWarp", -9, rfi.c_str()) == 0);
        CHECK((int)GetPrivateProfileIntW(L"Latency", L"MaxFrameLatency", -9, rfi.c_str()) == 0);
        // Once stamped, a manual opt-in sticks forever
        CHECK(WritePrivateProfileStringW(L"Latency", L"FrameWarp", L"1", rfi.c_str()));
        CHECK(WritePrivateProfileStringW(L"Latency", L"MaxFrameLatency", L"1", rfi.c_str()));
        CHECK(patchdef::MigrateRedFlagOff(rfi.c_str()).empty());
        CHECK((int)GetPrivateProfileIntW(L"Latency", L"FrameWarp", -9, rfi.c_str()) == 1);
        CHECK((int)GetPrivateProfileIntW(L"Latency", L"MaxFrameLatency", -9, rfi.c_str()) == 1);
        // MaxFrameLatency = 1 is NOT a red flag even on an unstamped INI
        WritePrivateProfileStringW(L"Patches", L"RedFlagCleanV", nullptr, rfi.c_str());
        CHECK(WritePrivateProfileStringW(L"Latency", L"FrameWarp", L"0", rfi.c_str()));
        CHECK(patchdef::MigrateRedFlagOff(rfi.c_str()).empty());
        CHECK((int)GetPrivateProfileIntW(L"Latency", L"MaxFrameLatency", -9, rfi.c_str()) == 1);
        DeleteFileW(rfi.c_str());
    }

    // v2.0.16: PL ships 1 (shipped ini + table); an upgraded ini already stamped CpuFixDefaultV = 1 with an explicit PL = 0
    // flips once (PLDefaultV), a later manual 0 sticks, a missing key reads 1, Proton / Wine is not flipped
    {
        CHECK(patchdef::Shipped(L"PL", 0) == 1 && (int)GetPrivateProfileIntW(L"Patches", L"PL", -7, shipped.c_str()) == 1);
        const std::wstring pl = Temp(L"pl_default_v.ini");
        DeleteFileW(pl.c_str());
        WritePrivateProfileStringW(L"Patches", L"CpuFixDefaultV", L"1", pl.c_str());
        WritePrivateProfileStringW(L"Patches", L"PL", L"0", pl.c_str());
        CHECK(patchdef::MigrateCpuFixDefaults(pl.c_str()).empty() && Raw(L"PL", pl) == 0);  // the pitfall: stamped, never re-runs
        CHECK(patchdef::MigratePLDefault(pl.c_str(), false) == "ini migrate: PL 0->1\n");
        CHECK(Raw(L"PL", pl) == 1 && Raw(L"PLDefaultV", pl) == 1);
        WritePrivateProfileStringW(L"Patches", L"PL", L"0", pl.c_str());  // the player's later choice
        CHECK(patchdef::MigratePLDefault(pl.c_str(), false).empty() && Raw(L"PL", pl) == 0);
        DeleteFileW(pl.c_str());
        WritePrivateProfileStringW(L"Patches", L"PL", L"0", pl.c_str());  // Proton: not flipped, stamped
        CHECK(patchdef::MigratePLDefault(pl.c_str(), true).empty() && Raw(L"PL", pl) == 0 && Raw(L"PLDefaultV", pl) == 1);
        DeleteFileW(pl.c_str());
        WritePrivateProfileStringW(L"Patches", L"Other", L"5", pl.c_str());  // no PL key: nothing written, reads the shipped 1
        CHECK(patchdef::MigratePLDefault(pl.c_str(), false).empty() && Raw(L"PL", pl) == -99999 && Eff(L"PL", pl) == 1);
        DeleteFileW(pl.c_str());
    }

    DeleteFileW(a.c_str()); DeleteFileW(b.c_str()); DeleteFileW(c.c_str()); DeleteFileW(d.c_str());
    printf(g_fail ? "stale_ini_migrate_test: %d FAIL\n" : "PASS stale_ini_migrate_test%.0d\n", g_fail);
    return g_fail ? 1 : 0;
}
