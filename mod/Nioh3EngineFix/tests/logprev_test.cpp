// logprev_test.cpp - #292: previous-session log path + report section header (logprev_calc.h). No game, no files.
#include "../../common/logprev_calc.h"
#include <cstdio>

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main() {
    using logprev::PrevPath;
    CHECK(PrevPath(L"F:\\Games\\Nioh_3\\Performance\\EngineFix\\Nioh3EngineFix.log") ==
          L"F:\\Games\\Nioh_3\\Performance\\EngineFix\\Nioh3EngineFix-prev.log");
    CHECK(PrevPath(L"Nioh3EngineFix.log") == L"Nioh3EngineFix-prev.log");
    CHECK(PrevPath(L"C:\\a.b\\Nioh3EngineFix") == L"C:\\a.b\\Nioh3EngineFix-prev");  // dot in a folder, none in the name
    CHECK(PrevPath(L"/home/deck/x/Nioh3EngineFix.log") == L"/home/deck/x/Nioh3EngineFix-prev.log");
    CHECK(PrevPath(L"C:\\x\\.log") == L"C:\\x\\.log-prev");  // dot-file: no extension to keep
    // the -prev name still matches Mod Forge's Nioh3*.log bundle glob and is not the current log's name
    const std::wstring p = PrevPath(L"D:\\g\\Nioh3EngineFix.log");
    CHECK(p.compare(p.size() - 4, 4, L".log") == 0 && p.find(L"\\Nioh3") != std::wstring::npos && p != L"D:\\g\\Nioh3EngineFix.log");
    CHECK(logprev::SectionHeader("Nioh3EngineFix-prev.log, last written 2026-12-19 18:40:02").find("Nioh3EngineFix-prev.log, last written 2026-12-19 18:40:02") != std::string::npos);
    CHECK(logprev::SectionHeader("Nioh3EngineFix-prev.log").find("(Nioh3EngineFix-prev.log; STALL") != std::string::npos);
    CHECK(logprev::SectionHeader("x").rfind("\r\n-- previous session key log lines", 0) == 0);
    printf("logprev_test: ALL PASSED\n");
    return 0;
}
