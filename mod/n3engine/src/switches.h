// switches.h - the on / off switches of Nioh3Engine.ini ([Mods], [Plugins]), read by Core and the loader in one go. Windows part of
// liveflag_calc.h (Switches): one call per read, so all keys are from the same moment.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <vector>
#include "liveflag_calc.h"

inline Switches ReadSwitches(const std::wstring& ini, const wchar_t* section) {
    Switches s;
    if (ini.empty()) return s;
    std::vector<wchar_t> b(16 * 1024);
    for (;;) {
        b[0] = b[1] = 0;
        const DWORD n = GetPrivateProfileSectionW(section, b.data(), (DWORD)b.size(), ini.c_str());
        if (n + 2 < b.size() || b.size() >= 1024 * 1024) break;
        b.resize(b.size() * 4);
    }
    b[b.size() - 1] = b[b.size() - 2] = 0;
    s.Parse(b.data());
    return s;
}
// The first read of a start, where nothing is known yet: waits up to 2 s for a file another program holds, 250 ms for one that is not
// there (being replaced). *readable = false: it could not be read at all.
inline Switches ReadSwitchesAtStart(const std::wstring& ini, const wchar_t* section, bool* readable) {
    *readable = true;
    for (int i = 0; i < 40; ++i) {
        Switches s = ReadSwitches(ini, section);
        if (!s.empty()) return s;
        HANDLE f = CreateFileW(ini.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        const DWORD e = f == INVALID_HANDLE_VALUE ? GetLastError() : 0;
        const bool some = f != INVALID_HANDLE_VALUE && GetFileSize(f, nullptr) != 0;
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        if (some) return ReadSwitches(ini, section);  // it opens: the section is empty, or was locked a moment ago
        if ((!e || e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) && i >= 4) return s;  // no ini, or an empty one: every default
        Sleep(50);
    }
    *readable = false;
    return Switches();
}
