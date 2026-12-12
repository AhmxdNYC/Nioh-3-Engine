#pragma once
// TASK #146370 (human #146362): keep the previous run's log on every launch.
// The .old rename can fail when a reader (an agent's `tail -f`) holds .old or the log open without delete sharing.
// Truncating then wiped the previous session. Order: .old, else a dated .old, else a dated copy, else append.
#include <windows.h>
#include <cwchar>

// Returns the CreateFileW disposition for the new log (CREATE_ALWAYS, or OPEN_ALWAYS = append to the previous run).
// note gets a line for the log when the plain .old rename failed (empty otherwise).
inline DWORD LogKeepPrevious(const wchar_t* logPath, wchar_t* note, size_t cap) {
    if (cap) note[0] = 0;
    if (GetFileAttributesW(logPath) == INVALID_FILE_ATTRIBUTES) return CREATE_ALWAYS;
    wchar_t prev[MAX_PATH];
    swprintf_s(prev, MAX_PATH, L"%s.old", logPath);
    if (MoveFileExW(logPath, prev, MOVEFILE_REPLACE_EXISTING)) return CREATE_ALWAYS;
    const DWORD e1 = GetLastError();
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t dated[MAX_PATH];
    swprintf_s(dated, MAX_PATH, L"%s.%04u%02u%02u-%02u%02u%02u.old", logPath, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    const wchar_t* base = wcsrchr(dated, (wchar_t)0x5C);  // last path separator
    base = base ? base + 1 : dated;
    if (MoveFileExW(logPath, dated, 0)) {
        swprintf_s(note, cap, L".old busy (error %lu): previous run kept as %s", e1, base);
        return CREATE_ALWAYS;
    }
    const DWORD e2 = GetLastError();
    if (CopyFileW(logPath, dated, TRUE)) {
        swprintf_s(note, cap, L"log busy (error %lu/%lu): previous run copied to %s", e1, e2, base);
        return CREATE_ALWAYS;
    }
    swprintf_s(note, cap, L"rotation failed (error %lu/%lu/%lu): appending to the previous run", e1, e2, GetLastError());
    return OPEN_ALWAYS;
}
