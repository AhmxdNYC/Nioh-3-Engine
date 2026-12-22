// pattern_skip_test.cpp - #159253: a feature turned off because its pattern was not found writes one
// "skipped, pattern not found: <feature> (<ini key>)" line that the Report box puts at the top of the report text.
// Forces real misses: gamerva (unknown build) is pointed at this test exe, where no game pattern exists, and Verify() runs.
// Build + run: tests/run_pattern_skip_test.py.
#define _CRT_SECURE_NO_WARNINGS
#define REPORTSEND_NO_CRASHREPORT
#include "../src/reportsend.cpp"
#include "fake_modules.h"
#include <cstdint>
// A module's address table, as tools/gen_rvas.py writes it: 60 code patterns that are nowhere.
namespace gamerva::rvas {
constexpr uint32_t kBuildTimestamp = 0x6AA7C106, kBuildSizeOfImage = 0x52FB000;
enum Kind : uint8_t { kCode, kGlobal, kIat, kNone };
struct Def { uint32_t rva; Kind kind; const char* pattern; int16_t offset; uint32_t anchor; uint8_t dispOff, insnLen; int32_t addend; const char* iat; };
#define D1(a, b) {0x1000u + 0x##a##b##0u, kCode, "0F 0B D6 17 93 E4 " #a #b " 0F 0B 5A C3 71 " #a #b, 0, 0, 0, 0, 0, ""}
#define D10(a) D1(a, 0), D1(a, 1), D1(a, 2), D1(a, 3), D1(a, 4), D1(a, 5), D1(a, 6), D1(a, 7), D1(a, 8), D1(a, 9)
constexpr Def kDefs[] = {D10(1), D10(2), D10(3), D10(4), D10(5), D10(6)};
constexpr int kCount = (int)(sizeof(kDefs) / sizeof(kDefs[0]));
}
#define GAMERVA_MOD_NAME "EngineFix"
#include "../../../shared/gamerva_impl.h"
#include <cstdio>
#include <cstdlib>
// crashupload.cpp reads module versions through crashreport::ReportCtxVersion (2.0.28 layers audit); crashreport.cpp is not
// linked here: no fresh ctx value = an empty version (same stub as crashupload_test.cpp).
namespace crashreport {
bool ReportCtxVersion(const char*, bool, char* out, size_t cap) { if (out && cap) out[0] = 0; return false; }
}

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vprintf(fmt, a);
    va_end(a);
    printf("\n");
}
static int CountLines(const std::string& s, const char* prefix) {
    int n = 0;
    for (size_t p = s.find(prefix); p != std::string::npos; p = s.find(prefix, p + 1)) ++n;
    return n;
}

int main() {
    using namespace reportsend;
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring dir = std::wstring(tmp) + L"pskip_test_" + std::to_wstring(GetCurrentProcessId()) + L"\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    for (const wchar_t* m : {L"EngineFix", L"BossRematch", L"Weather", L"FramePacing", L"Training", L"Streaming"})
        fake_modules::Add(dir + L"Nioh3" + m + L".dll");
    const std::wstring file = dir + L"Nioh3EngineFix.skipped.txt";
    DeleteFileW(file.c_str());

    // 1. format
    char line[320];
    PSkip_Format(line, sizeof line, "EngineFix VRR (site P3a)", "[Patches] VRR");
    CHECK(!strcmp(line, "skipped, pattern not found: EngineFix VRR (site P3a) ([Patches] VRR)"));
    PSkip_Format(line, sizeof line, "x", nullptr);
    CHECK(!strcmp(line, "skipped, pattern not found: x (no ini key)"));

    // 2. ini key from the mod's own ini (any section), no table
    const std::wstring ini = dir + L"t.ini";
    WritePrivateProfileStringW(L"Patches", L"W1", L"1", ini.c_str());
    WritePrivateProfileStringW(L"Spirit", L"AttackCancel", L"", ini.c_str());
    char key[96];
    CHECK(!strcmp(PSkip_IniKeyOfFile(ini.c_str(), "W1", key, sizeof key), "[Patches] W1"));
    CHECK(!strcmp(PSkip_IniKeyOfFile(ini.c_str(), "AttackCancel", key, sizeof key), "[Spirit] AttackCancel"));  // present, empty value
    CHECK(!strcmp(PSkip_IniKeyOfFile(ini.c_str(), "NOPE", key, sizeof key), ""));

    // 3. forced pattern miss through the real gamerva path: unknown build = this exe, where no game pattern exists
    PSkip_SetPathForTest(file.c_str());
    gamerva::Init((uintptr_t)GetModuleHandleW(nullptr), false, &Log);
    const int bad = gamerva::Verify();
    CHECK(bad > 0);
    std::string text;
    CHECK(ReadAll(file.c_str(), text, 1 << 20));
    char head[40];
    snprintf(head, sizeof head, "pid=%lu\r\n", GetCurrentProcessId());
    CHECK(text.rfind(head, 0) == 0);
    // the first code entry of the table is reported with its RVA
    int first = -1;
    for (int i = 0; i < gamerva::rvas::kCount && first < 0; ++i)
        if (gamerva::rvas::kDefs[i].kind == gamerva::rvas::kCode) first = i;
    CHECK(first >= 0);
    char want[160];
    snprintf(want, sizeof want, "skipped, pattern not found: EngineFix game address +%X (rvas.json) (no ini key)\r\n", gamerva::rvas::kDefs[first].rva);
    CHECK(text.find(want) != std::string::npos);
    const int lines = CountLines(text, PSKIP_PREFIX);
    CHECK(bad > PSKIP_MAX_ADDR);         // the forced miss overflows the address cap
    CHECK(lines == PSKIP_MAX_ADDR + 1);  // address cap + one "... more" line
    // #159466: named site lines (with an ini key) still get their full cap after the unnamed address lines overflowed
    char named[96], firstNamed[160] = "";
    int namedWritten = 0;
    for (int i = 0; i < PSKIP_MAX + 5; ++i) {
        snprintf(named, sizeof named, "EngineFix G%d (site S%d)", i, i);
        namedWritten += PSkip_Note(named, "[Patches] W1");
        if (!i) PSkip_Format(firstNamed, sizeof firstNamed, named, "[Patches] W1");
    }
    CHECK(namedWritten == PSKIP_MAX);
    CHECK(ReadAll(file.c_str(), text, 1 << 20));
    CHECK(text.find(firstNamed) != std::string::npos);
    CHECK(CountLines(text, PSKIP_PREFIX) == PSKIP_MAX_ADDR + 1 + PSKIP_MAX + 1);  // each kind capped, one "... more" each
    // same line again: written once
    CHECK(PSkip_Note("EngineFix G0 (site S0)", "[Patches] W1") == 0);
    // the reader takes one kind at a time: every named line before any address line, though the file has the address lines first
    {
        static char nb[64 * 1024], ab[64 * 1024];
        CHECK(PSkip_TakeLines(text.c_str(), GetCurrentProcessId(), nb, sizeof nb, PSKIP_NAMED) == PSKIP_MAX + 1);
        CHECK(PSkip_TakeLines(text.c_str(), GetCurrentProcessId(), ab, sizeof ab, PSKIP_ADDR) == PSKIP_MAX_ADDR + 1);
        CHECK(strstr(nb, PSKIP_ADDR_TAG) == nullptr && strstr(nb, firstNamed));
        CHECK(strstr(ab, want) && strstr(ab, firstNamed) == nullptr);
    }
    printf("forced miss: %d game addresses missing, %d address lines + %d named lines, first \"%.*s\"\n", bad, lines,
           CountLines(text, PSKIP_PREFIX) - lines, (int)strlen(want) - 2, want);

    // 4. one group miss below the cap: own file, written once per process
    const std::wstring file2 = dir + L"Nioh3BossRematch.skipped.txt";
    PSkip_SetPathForTest(file2.c_str());
    CHECK(PSkip_Note("BossRematch EMAKI (site fn:EmakiTier)", nullptr) == 1);
    CHECK(PSkip_Note("BossRematch EMAKI (site fn:EmakiTier)", nullptr) == 0);
    CHECK(ReadAll(file2.c_str(), text, 1 << 20) && CountLines(text, PSKIP_PREFIX) == 1);

    // 5. a file from an older game run (other pid) is ignored
    CHECK(WriteAll((dir + L"Nioh3Weather.skipped.txt").c_str(), "pid=1\r\nskipped, pattern not found: stale (x)\r\n", false));
    const std::string got = ReadPatternSkips({dir}, GetCurrentProcessId());
    CHECK(got.find(want) != std::string::npos);
    CHECK(got.find("BossRematch EMAKI (site fn:EmakiTier) (no ini key)") != std::string::npos);
    CHECK(got.find("stale") == std::string::npos);
    CHECK(got.find(firstNamed) < got.find(want));  // #159466: named lines first in the Report text
    CHECK(ReadPatternSkips({dir}, GetCurrentProcessId() + 1).empty());
    // 5a. somebody else's mod that uses the same file name pattern: its text never reaches a report
    {
        char other[120];
        snprintf(other, sizeof other, "pid=%lu\r\nskipped, pattern not found: FancyHud thing (x)\r\n", GetCurrentProcessId());
        CHECK(WriteAll((dir + L"Nioh3FancyHud.skipped.txt").c_str(), other, false));
        CHECK(ReadPatternSkips({dir}, GetCurrentProcessId()) == got);
        DeleteFileW((dir + L"Nioh3FancyHud.skipped.txt").c_str());
    }
    // 5b. a module's file in its own folder (Performance\FramePacing\) is read too; the same folder twice changes nothing
    {
        const std::wstring sub = dir + L"FramePacing\\", f5 = sub + L"Nioh3FramePacing.skipped.txt";
        CreateDirectoryW(sub.c_str(), nullptr);
        PSkip_SetPathForTest(f5.c_str());
        CHECK(PSkip_Off("FramePacing", "FULLRATE120", "") == 1);
        CHECK(got.find("FULLRATE120") == std::string::npos);
        const std::string g5 = ReadPatternSkips({dir, sub, sub, dir}, GetCurrentProcessId());
        const size_t at = g5.find("skipped, pattern not found: FramePacing FULLRATE120 (no ini key)\r\n");
        CHECK(at != std::string::npos && g5.find("FULLRATE120", at + 60) == std::string::npos);
        CHECK(CountLines(g5, PSKIP_PREFIX) == CountLines(got, PSKIP_PREFIX) + 1);
        DeleteFileW(f5.c_str());
        RemoveDirectoryW(sub.c_str());
    }

    // 6. into the report text: top section; nothing skipped = snapshot unchanged
    const std::string snap = "Nioh3EngineFix report\r\n-- mod settings (x) --\r\n";
    const std::string rep = AttachPatternSkips(snap, got);
    CHECK(rep.rfind("-- skipped features (pattern not found on this game build) --\r\nskipped, pattern not found: ", 0) == 0);
    CHECK(rep.find(snap) != std::string::npos && rep.find(want) < rep.find(snap));
    CHECK(AttachPatternSkips(snap, "") == snap);

    // 7. #163749 PSkip_Off, the one call every byte-guard miss makes: a planted miss writes one line with the module, the feature
    // and its ini key (the feature stays off); all guards hitting write nothing (no file at all).
    {
        static const uint8_t kHead[8] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83};
        uint8_t game[8];
        auto guard = [&](const char* feature, const char* iniName) -> bool {  // shape of every wired site: compare, on a miss note + off
            if (!memcmp(game, kHead, sizeof kHead)) return true;
            PSkip_Off("EngineFix", feature, iniName);
            return false;
        };
        const std::wstring file3 = dir + L"Nioh3Training.skipped.txt";
        DeleteFileW(file3.c_str());
        PSkip_SetPathForTest(file3.c_str());
        memcpy(game, kHead, sizeof game);
        CHECK(guard("AITIMER120", "AiTimer120") && guard("HOLDKEYGAP", nullptr));  // all hits
        CHECK(GetFileAttributesW(file3.c_str()) == INVALID_FILE_ATTRIBUTES);   // no line, no file
        game[3] ^= 0xFF;                                                          // planted miss
        WritePrivateProfileStringW(L"Fixes", L"AiTimer120", L"1", ini.c_str());
        PSkip_SetPathForTest(file3.c_str());
        CHECK(!guard("AITIMER120", nullptr));  // feature off
        CHECK(!guard("AITIMER120", nullptr));  // same miss again: still off, no second line
        CHECK(!guard("HOLDKEYGAP", ""));
        CHECK(ReadAll(file3.c_str(), text, 1 << 20));
        CHECK(CountLines(text, PSKIP_PREFIX) == 2);
        CHECK(text.find("skipped, pattern not found: EngineFix AITIMER120 (no ini key)\r\n") != std::string::npos);
        CHECK(text.find("skipped, pattern not found: EngineFix HOLDKEYGAP (no ini key)\r\n") != std::string::npos);
        // ini key resolved from the mod's ini by name (any section), through the same lookup PSkip_NoteGroup uses
        char k2[96];
        CHECK(!strcmp(PSkip_IniKeyOfFile(ini.c_str(), "AiTimer120", k2, sizeof k2), "[Fixes] AiTimer120"));
        char l2[320];
        PSkip_Format(l2, sizeof l2, "EngineFix AITIMER120", k2);
        CHECK(!strcmp(l2, "skipped, pattern not found: EngineFix AITIMER120 ([Fixes] AiTimer120)"));
        const std::string g2 = ReadPatternSkips({dir}, GetCurrentProcessId());
        CHECK(g2.find("EngineFix AITIMER120 (no ini key)") != std::string::npos);  // reaches the Report text
        printf("PSkip_Off: all hits -> 0 lines; planted miss -> %d lines, feature off\n", CountLines(text, PSKIP_PREFIX));
        DeleteFileW(file3.c_str());
    }

    // 8. #169438 PSkip_UnknownBuild: a feature on fixed v2.02 addresses refused on another game build writes the same Report line
    // with "(unknown game build)" and its ini key; a second refusal of the same feature adds nothing.
    {
        const std::wstring file4 = dir + L"Nioh3Streaming.skipped.txt";
        DeleteFileW(file4.c_str());
        PSkip_SetPathForTest(file4.c_str());
        WritePrivateProfileStringW(L"Debug", L"Tour", L"1", ini.c_str());
        CHECK(PSkip_IniKeyOfFile(ini.c_str(), "Tour", key, sizeof key)[0] != 0);
        char l4[320];
        PSkip_Format(l4, sizeof l4, "EngineFix Tour (unknown game build)", key);
        CHECK(!strcmp(l4, "skipped, pattern not found: EngineFix Tour (unknown game build) ([Debug] Tour)"));
        CHECK(PSkip_UnknownBuild("EngineFix", "Tour", nullptr) == 1);
        CHECK(PSkip_UnknownBuild("EngineFix", "Tour", nullptr) == 0);  // same feature again: one line
        CHECK(PSkip_UnknownBuild("EngineFix", "LoadOnlyCpuFixes", "") == 1);
        CHECK(ReadAll(file4.c_str(), text, 1 << 20));
        CHECK(CountLines(text, PSKIP_PREFIX) == 2);
        CHECK(text.find("skipped, pattern not found: EngineFix Tour (unknown game build) (no ini key)\r\n") != std::string::npos);
        CHECK(text.find(PSKIP_ADDR_TAG) == std::string::npos);  // a named line: never starved by address lines
        const std::string g4 = ReadPatternSkips({dir}, GetCurrentProcessId());
        CHECK(g4.find("EngineFix LoadOnlyCpuFixes (unknown game build) (no ini key)") != std::string::npos);
        printf("PSkip_UnknownBuild: 2 features refused -> %d lines\n", CountLines(text, PSKIP_PREFIX));
        DeleteFileW(file4.c_str());
    }

    for (const wchar_t* n : {L"Nioh3EngineFix.skipped.txt", L"Nioh3BossRematch.skipped.txt", L"Nioh3Weather.skipped.txt", L"t.ini"})
        DeleteFileW((dir + n).c_str());
    RemoveDirectoryW(dir.c_str());
    printf("ALL PASSED: pattern_skip\n");
    return 0;
}
