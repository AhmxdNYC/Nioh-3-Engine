// logprev_calc.h - #292: keep the previous session's EngineFix log. The log was opened with "w", so a hang followed by
// Alt+F4 lost every line of that session at the next launch (and with it the STALL lines that explain the hang). At start
// the old file becomes <name>-prev.log, the way the heartbeat keeps Nioh3EngineFix-heartbeat-prev.txt. Pure (no Win32), so
// tests/logprev_test.cpp runs it without the game. The report (crash_guards/reportsend.cpp) adds the -prev file's key and
// STALL lines; Mod Forge's logs bundle picks it up through its Nioh3*.log glob.
#pragma once
#include <string>

namespace logprev {

// "...\Nioh3EngineFix.log" -> "...\Nioh3EngineFix-prev.log"; no extension -> "<path>-prev". The extension is the last '.'
// after the last path separator (a dotted folder name is not an extension).
inline std::wstring PrevPath(const std::wstring& log) {
    const size_t sep = log.find_last_of(L"\\/");
    const size_t dot = log.rfind(L'.');
    if (dot == std::wstring::npos || (sep != std::wstring::npos && dot < sep) || dot == (sep == std::wstring::npos ? 0 : sep + 1))
        return log + L"-prev";
    return log.substr(0, dot) + L"-prev" + log.substr(dot);
}

// The report section header for the previous session's lines; fileTime = its last write ("2026-12-19 18:40:02") or "".
inline std::string SectionHeader(const std::string& fileTime) {
    return "\r\n-- previous session key log lines (Nioh3EngineFix-prev.log" + (fileTime.empty() ? std::string() : ", last written " + fileTime) +
           "; STALL lines say where a hang sat; #292) --\r\n";
}

}  // namespace logprev
