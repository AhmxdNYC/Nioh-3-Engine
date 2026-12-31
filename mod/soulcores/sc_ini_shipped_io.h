// sc_ini_shipped_io.h - writes the shipped Nioh3SoulCores.ini when the player has none (never over a file that is there).
// Used by sc_base.cpp ScIniInit. Test: tests/sc_ini_shipped_test.cpp.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

inline bool FileThere(const wchar_t* p) { return p && p[0] && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
inline bool WriteShipped(const wchar_t* sc, const char* text, DWORD len) {
    HANDLE f = CreateFileW(sc, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    const BOOL ok = WriteFile(f, text, len, &w, nullptr);
    CloseHandle(f);
    return ok && w == len;
}
