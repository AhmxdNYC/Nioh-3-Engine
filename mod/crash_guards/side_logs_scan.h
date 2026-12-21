// 2.0.28: find the side mods' own logs (Nioh3<Mod>.log) in the game root, Mods\<Mod>\ and Performance\<Mod>\. Directory
// listing: Report box and the crash uploader's background refresh only, never the crash path itself.
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "side_logs_calc.h"

namespace side_logs {

// root: the game folder with a trailing backslash; null/empty = the folder of Nioh3.exe (tests pass their temp dir)
inline std::vector<Found> Scan(size_t maxN, const wchar_t* rootDir = nullptr) {
    std::vector<Found> all;
    wchar_t exe[MAX_PATH * 2];
    if (rootDir && *rootDir) {
        if (wcscpy_s(exe, rootDir)) return all;
    } else {
        DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH * 2);
        if (!n || n >= MAX_PATH * 2) return all;
        while (n && exe[n - 1] != L'\\' && exe[n - 1] != L'/') --n;
        exe[n] = 0;
    }
    const std::wstring root = exe;
    auto scan = [&all](const std::wstring& dir) {
        WIN32_FIND_DATAW fd;
        HANDLE f = FindFirstFileW((dir + L"Nioh3*.log").c_str(), &fd);
        if (f == INVALID_HANDLE_VALUE) return;
        do {
            if ((fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) || !IsSideLogName(fd.cFileName)) continue;
            all.push_back({dir + fd.cFileName, fd.cFileName,
                           ((unsigned long long)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime});
        } while (FindNextFileW(f, &fd) && all.size() < 256);
        FindClose(f);
    };
    scan(root);
    static const wchar_t* const kTops[] = {L"Mods\\", L"Performance\\"};
    for (const wchar_t* top : kTops) {
        WIN32_FIND_DATAW fd;
        HANDLE f = FindFirstFileW((root + top + L"*").c_str(), &fd);
        if (f == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || fd.cFileName[0] == L'.') continue;
            scan(root + top + fd.cFileName + L"\\");
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    return PickNewest(all, maxN);
}

}  // namespace side_logs
