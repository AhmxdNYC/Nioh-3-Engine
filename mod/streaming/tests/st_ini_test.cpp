// st_ini_test.cpp - Streaming's own settings (st_ini_calc.h) and its rows as a page section (common/catsec_calc.h, catsec.h over
// st_catalog_gen.h). Not a game test. Built and run by ../build.bat.
#include <cstdio>
#include <cstring>
#include <string>
#include "../../common/catsec.h"
#include "../st_catalog_gen.h"
#include "../st_ini_calc.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static const setting_ui::Def* Find(const char* sec, const char* key) {
    for (int i = 0; i < ownercat::kRowN; ++i)
        if (!strcmp(ownercat::kRows[i].section, sec) && !strcmp(ownercat::kRows[i].key, key)) return &ownercat::kRows[i];
    return nullptr;
}

int main() {
    // every catalog row Streaming owns is a key it migrates (nothing it draws stays in EngineFix's ini)
    CHECK(ownercat::kRowN == 26);
    for (int i = 0; i < ownercat::kRowN; ++i) {
        bool found = false;
        for (int k = 0; k < stini::kKeyN; ++k)
            found |= !strcmp(stini::kKeys[k].section, ownercat::kRows[i].section) && !strcmp(stini::kKeys[k].key, ownercat::kRows[i].key);
        CHECK(found);
    }
    CHECK(ownercat::kRowN <= (int)N3SECTIONS_MAX_ROWS);

    // old ini places
    char c[3][260];
    CHECK(stini::OldIniCandidates("C:\\G\\Mods\\Performance\\Streaming\\", "C:\\G\\", c) == 3);
    CHECK(!strcmp(c[0], "C:\\G\\Mods\\Performance\\Streaming\\..\\EngineFix\\Nioh3EngineFix.ini"));
    CHECK(!strcmp(c[1], "C:\\G\\Mods\\Performance\\Streaming\\Nioh3EngineFix.ini") && !strcmp(c[2], "C:\\G\\Nioh3EngineFix.ini"));
    CHECK(stini::OldIniCandidates("", "", c) == 0);
    // EngineFix's one-time RC 0 -> 2 (LoadFixDefaultV) travels with the move, only for an ini that never ran it
    CHECK(!strcmp(stini::CarryValue("Patches", "RC", "0", 0), "2") && !strcmp(stini::CarryValue("Patches", "RC", "0", 1), "0"));
    CHECK(!strcmp(stini::CarryValue("Patches", "RC", "1", 0), "1") && !strcmp(stini::CarryValue("Patches", "AQ", "0", 0), "0"));

    // the row text is EngineFix's catalog row text (menu/draw.h PutConfigRows / ExplainPageRows)
    const setting_ui::Def* rc = Find("Patches", "RC");
    const setting_ui::Def* lg = Find("Profiler", "LoadGates");
    const setting_ui::Def* lm = Find("Memory", "LM_PeriodMs");
    CHECK(rc && lg && lm && !strcmp(rc->label, "Repeat-read fix") && !strcmp(rc->initial, "2"));
    N3SectionRow r;
    catsec::Fill(*rc, 4, "2", false, &r, sizeof r);
    CHECK(r.key == 4 && !strcmp(r.label, "Repeat-read fix") && !strcmp(r.value, "2") && r.value_color == catsec::kGray);
    CHECK((r.flags & N3SEC_ROW_STEPPER) && (r.flags & N3SEC_ROW_RESET) && !strcmp(r.anchor, "Patches.RC") && r.header[0] == 0);
    CHECK(!strncmp(r.what, "[Patches] RC: Loading fix (experimental).", 41));
    CHECK(!strcmp(r.effect, "Applies at next launch. Edit, save to ini, then restart."));
    catsec::Fill(*lg, 1, "1", true, &r, sizeof r);
    CHECK(!strcmp(r.value, "ON  * restart to apply") && r.value_color == catsec::kYellow && !(r.flags & N3SEC_ROW_STEPPER));
    catsec::Fill(*lg, 1, "", false, &r, sizeof r);
    CHECK(!strcmp(r.value, "(empty)"));
    catsec::Fill(*lm, 1, "1000", false, &r, N3SECTIONS_ROW_V1_SIZE);  // a v1 host: no anchor written
    CHECK(!strcmp(r.value, "1000") && (r.flags & N3SEC_ROW_STEPPER));
    // steps: lists clamp, A wraps, numbers step and clamp, reset = shipped default
    std::string next;
    CHECK(catsec::Step(*rc, "2", 1, next) == false);  // already the last choice
    CHECK(catsec::Step(*rc, "2", -1, next) && next == "1");
    CHECK(catsec::Step(*rc, "2", 0, next) && next == "0");
    CHECK(catsec::Step(*lm, "1000", 1, next) && next == "1250");
    CHECK(catsec::Step(*lm, "60000", 1, next) == false);
    CHECK(catsec::Step(*rc, "0", N3SEC_DIR_RESET, next) && next == "2");
    CHECK(!catsec::Step(*rc, "2", N3SEC_DIR_RESET, next));

    // the section over a real ini file: shipped values when the file has none, a press writes at once, "changed" vs launch,
    // another program's write (Mod Forge) shows after the 500 ms re-check
    wchar_t tmp[MAX_PATH], ini[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    swprintf(ini, MAX_PATH, L"%lsst_ini_test_%lu.ini", tmp, GetCurrentProcessId());
    DeleteFileW(ini);
    WritePrivateProfileStringW(L"Patches", L"Inflate", L"1", ini);
    catsec::Section s;
    s.Init(ownercat::kRows, ownercat::kRowN, ini);
    uint32_t n = 0;
    CHECK(s.Count(&n) == N3SEC_OK && n == 26);
    int irc = -1, iin = -1;
    for (int i = 0; i < ownercat::kRowN; ++i) {
        if (!strcmp(ownercat::kRows[i].key, "RC")) irc = i;
        if (!strcmp(ownercat::kRows[i].key, "Inflate")) iin = i;
    }
    CHECK(irc >= 0 && iin >= 0 && s.Value("Patches", "RC") == "2" && s.Value("Patches", "Inflate") == "1");
    CHECK(s.Row((uint32_t)iin, &r, sizeof r) == N3SEC_OK && !strcmp(r.value, "1") && !strcmp(r.anchor, "Patches.Inflate"));
    char note[96];
    CHECK(s.Change((uint32_t)irc + 1, -1, note, sizeof note) == N3SEC_OK);
    CHECK(GetPrivateProfileIntW(L"Patches", L"RC", -9, ini) == 1);
    CHECK(s.Row((uint32_t)irc, &r, sizeof r) == N3SEC_OK && !strcmp(r.value, "1  * restart to apply") && r.value_color == catsec::kYellow);
    CHECK(s.Change(999, 1, note, sizeof note) == N3SEC_NO_ROW);
    WritePrivateProfileStringW(L"Patches", L"Inflate", L"2", ini);
    Sleep(600);
    CHECK(s.Count(&n) == N3SEC_OK);
    CHECK(s.Value("Patches", "Inflate") == "2");
    CHECK(s.Reset(note, sizeof note) == N3SEC_OK && GetPrivateProfileIntW(L"Patches", L"RC", -9, ini) == 2 &&
          GetPrivateProfileIntW(L"Patches", L"Inflate", -9, ini) == 0);
    DeleteFileW(ini);

    std::printf(g_fail ? "st_ini_test: %d FAILED\n" : "st_ini_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
