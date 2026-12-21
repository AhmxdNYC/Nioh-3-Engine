// sc_ini_migrate_test.cpp - the one-time Nioh3SoulCores.ini migration (tools plan S25): sc_ini_migrate_calc.h rules and
// sc_ini_migrate_io.h on temp files. Build: soulcores\build.bat (zig c++ / cl /EHsc /std:c++17).
#include <cstdio>
#include <cwchar>
#include "../sc_ini_migrate_io.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static void WriteText(const wchar_t* p, const char* s) {
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD w = 0;
    if (f != INVALID_HANDLE_VALUE) { WriteFile(f, s, (DWORD)strlen(s), &w, nullptr); CloseHandle(f); }
}
static bool Has(const wchar_t* ini, const wchar_t* sec, const wchar_t* key, const wchar_t* want) {
    wchar_t v[256] = L"";
    GetPrivateProfileStringW(sec, key, L"<none>", v, 256, ini);
    return wcscmp(v, want) == 0;
}

int main() {
    // rules
    CHECK(sc_mig_plan(1, 1) == SC_MIG_NONE);
    CHECK(sc_mig_plan(1, 0) == SC_MIG_NONE);
    CHECK(sc_mig_plan(0, 1) == SC_MIG_COPY);
    CHECK(sc_mig_plan(0, 0) == SC_MIG_DEFAULTS);
    CHECK(sc_mig_section_moves(L"Spirit") && sc_mig_section_moves(L"spirit") && sc_mig_section_moves(L"SoulCore"));
    CHECK(sc_mig_section_moves(L"SealHits") && sc_mig_section_moves(L"SealLastHitA") && sc_mig_section_moves(L"IniDefaults"));
    CHECK(!sc_mig_section_moves(L"Menu") && !sc_mig_section_moves(L"Rematch") && !sc_mig_section_moves(L"Debug") && !sc_mig_section_moves(L"Sea"));
    CHECK(!sc_mig_section_moves(L"SpiritX") && !sc_mig_section_moves(L""));
    CHECK(sc_mig_key_moves(L"Menu", L"SoulCoreOverlay") && sc_mig_key_moves(L"menu", L"SoulCoreOverlaySize"));
    CHECK(!sc_mig_key_moves(L"Menu", L"Hotkey") && !sc_mig_key_moves(L"Spirit", L"SoulCoreOverlay") && !sc_mig_key_moves(L"Menu", L"SoulCore"));
    CHECK(sc_mig_br_has(1) && !sc_mig_br_has(0));

    // files
    wchar_t dir[MAX_PATH], br[MAX_PATH], sc[MAX_PATH], sc2[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    swprintf(br, MAX_PATH, L"%lssc_mig_test_br_%lu.ini", dir, GetCurrentProcessId());
    swprintf(sc, MAX_PATH, L"%lssc_mig_test_sc_%lu.ini", dir, GetCurrentProcessId());
    swprintf(sc2, MAX_PATH, L"%lssc_mig_test_sc2_%lu.ini", dir, GetCurrentProcessId());
    DeleteFileW(sc); DeleteFileW(sc2);
    WriteText(br,
        "[Rematch]\r\nLevelSync = 1\r\n"
        "[Menu]\r\nHotkey = F7\r\nSoulCoreOverlay = 1\r\nSoulCoreOverlaySize = 120\r\n"
        "[Spirit]\r\n; comment\r\nSoulCoreForms = 0\r\nFormCoreCalls = 1A2B:1\r\n"
        "[SoulCore]\r\nCameraVertical = 1\r\n"
        "[SealHits]\r\n1234 = 3\r\n"
        "[IniDefaults]\r\nRev = 10899\r\n"
        "[Debug]\r\nInvLog = 0\r\n");
    CHECK(FileThere(br) && !FileThere(sc));
    CHECK(SectionKeyCount(L"Spirit", br) == 2);
    CHECK(SectionKeyCount(L"Nope", br) == 0);
    CHECK(sc_mig_plan(FileThere(sc), sc_mig_br_has(SectionKeyCount(L"Spirit", br))) == SC_MIG_COPY);
    const int moved = MigrateFromBr(br, sc);
    CHECK(moved == 6);  // 4 sections + 2 [Menu] keys
    CHECK(FileThere(sc));
    CHECK(Has(sc, L"Spirit", L"SoulCoreForms", L"0"));
    CHECK(Has(sc, L"Spirit", L"FormCoreCalls", L"1A2B:1"));
    CHECK(Has(sc, L"SoulCore", L"CameraVertical", L"1"));
    CHECK(Has(sc, L"SealHits", L"1234", L"3"));
    CHECK(Has(sc, L"IniDefaults", L"Rev", L"10899"));
    CHECK(Has(sc, L"Menu", L"SoulCoreOverlay", L"1"));
    CHECK(Has(sc, L"Menu", L"SoulCoreOverlaySize", L"120"));
    CHECK(Has(sc, L"Menu", L"Hotkey", L"<none>"));       // Boss Rematch's own keys stay out
    CHECK(Has(sc, L"Rematch", L"LevelSync", L"<none>"));
    CHECK(Has(sc, L"Debug", L"InvLog", L"<none>"));
    CHECK(Has(br, L"Spirit", L"SoulCoreForms", L"0"));     // the Boss Rematch ini is left as it was
    // second start: the file exists, nothing runs again
    CHECK(sc_mig_plan(FileThere(sc), 1) == SC_MIG_NONE);
    // no Boss Rematch soul core settings: the shipped text, written once (CREATE_NEW never overwrites)
    const char shipped[] = "[Spirit]\r\nSoulCoreForms = 1\r\n";
    CHECK(WriteShipped(sc2, shipped, (DWORD)(sizeof shipped - 1)));
    CHECK(Has(sc2, L"Spirit", L"SoulCoreForms", L"1"));
    CHECK(!WriteShipped(sc2, shipped, (DWORD)(sizeof shipped - 1)));
    // S25: the crouch cancel trainer's settings move once out of Nioh3Training.ini (its [CrouchCancel] + the [StyleMeter] ids)
    CHECK(sc_cc_mig_plan(1, 5) == SC_CC_MIG_NONE && sc_cc_mig_plan(0, 5) == SC_CC_MIG_COPY && sc_cc_mig_plan(0, 0) == SC_CC_MIG_MARK);
    CHECK(sc_cc_mig_key(L"CrouchCancel", L"On") && !wcscmp(sc_cc_mig_key(L"crouchcancel", L"timeoutms"), L"TimeoutMs"));
    CHECK(!wcscmp(sc_cc_mig_key(L"StyleMeter", L"TmtmThrowIds"), L"ThrowIds") && !wcscmp(sc_cc_mig_key(L"StyleMeter", L"TmtmMaxMs"), L"MaxMs"));
    CHECK(!sc_cc_mig_key(L"StyleMeter", L"TmtmNeedAttack") && !sc_cc_mig_key(L"CrouchCancel", L"Nope") && !sc_cc_mig_key(L"Spirit", L"On"));
    wchar_t tr[MAX_PATH];
    swprintf(tr, MAX_PATH, L"%lssc_mig_test_tr_%lu.ini", dir, GetCurrentProcessId());
    WriteText(tr,
        "[StyleMeter]\r\nTmtmThrowIds = 0x28FD,0x1234\r\nCrouchIds = \r\nTmtmMaxMs = 90\r\nTmtmNeedAttack = 1\r\n"
        "[CrouchCancel]\r\nOn = 1\r\nX = 700\r\nY = 500\r\n"
        "[BeyondInfinity]\r\nOn = 1\r\n");
    WriteText(sc2, "[CrouchCancel]\r\nOn = 0\r\nX = 830\r\nY = 560\r\nTimeoutMs = 1500\r\nCrouchIds = 0x830\r\n");  // the shipped defaults
    CHECK(CcTrainingKeyCount(tr) == 5);  // On, X, Y, TmtmThrowIds, TmtmMaxMs (empty CrouchIds and missing keys do not count)
    CHECK(!CcMigrated(sc2) && sc_cc_mig_plan(CcMigrated(sc2), CcTrainingKeyCount(tr)) == SC_CC_MIG_COPY);
    CHECK(MigrateCcFromTraining(tr, sc2) == 5);
    CHECK(Has(sc2, L"CrouchCancel", L"On", L"1") && Has(sc2, L"CrouchCancel", L"X", L"700") && Has(sc2, L"CrouchCancel", L"Y", L"500"));
    CHECK(Has(sc2, L"CrouchCancel", L"TimeoutMs", L"1500"));      // not in Training: the shipped default stays
    CHECK(Has(sc2, L"CrouchCancel", L"ThrowIds", L"0x28FD,0x1234") && Has(sc2, L"CrouchCancel", L"MaxMs", L"90"));
    CHECK(Has(sc2, L"CrouchCancel", L"CrouchIds", L"0x830"));     // empty in Training: the shipped default stays
    CHECK(Has(sc2, L"CrouchCancel", L"NeedAttack", L"<none>") && Has(sc2, L"BeyondInfinity", L"On", L"<none>"));  // only the trainer's keys
    CHECK(CcMigrated(sc2) && sc_cc_mig_plan(CcMigrated(sc2), CcTrainingKeyCount(tr)) == SC_CC_MIG_NONE);  // one-time
    CHECK(Has(tr, L"CrouchCancel", L"On", L"1"));                 // Training's ini is left as it was
    DeleteFileW(sc2);
    CHECK(MigrateCcFromTraining(nullptr, sc2) == 0 && CcMigrated(sc2));  // no Training ini: the marker only
    DeleteFileW(br); DeleteFileW(sc); DeleteFileW(sc2); DeleteFileW(tr);
    std::printf("%s sc_ini_migrate_test\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
