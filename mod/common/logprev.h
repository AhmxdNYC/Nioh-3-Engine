// logprev.h - opens a module's own log for this session and keeps the one of the session before as <name>-prev.log, which reports read too
// (a hang ended with Alt+F4 is in there). For every module that starts a new file each session; the ones that append (mod_base.h, Core,
// CamKi) keep it in the same file. test_rules.py log refuses a log that is opened with CREATE_ALWAYS anywhere else.
// The rename fails when a reader (a log viewer) holds a file without delete sharing. Then: a copy to -prev, else (-prev is the busy one)
// <name>.log.<date>.old, else append to the same file: the previous session is never wiped (#146370). Test: tests/logprev_open_test.cpp.
#pragma once
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include "logprev_calc.h"

namespace logprev {

// How to open the new log: CREATE_ALWAYS, or OPEN_ALWAYS = append. note = a line for the log when the plain rename failed, else "".
inline DWORD Keep(const std::wstring& log, std::string& note) {
    note.clear();
    if (GetFileAttributesW(log.c_str()) == INVALID_FILE_ATTRIBUTES) return CREATE_ALWAYS;
    if (MoveFileExW(log.c_str(), PrevPath(log).c_str(), MOVEFILE_REPLACE_EXISTING)) return CREATE_ALWAYS;
    const DWORD err = GetLastError();
    char text[160];
    if (CopyFileW(log.c_str(), PrevPath(log).c_str(), FALSE)) {
        snprintf(text, sizeof text, "previous session's log copied to -prev (the old file was busy, error %lu)", err);
        note = text;
        return CREATE_ALWAYS;
    }
    SYSTEMTIME st;
    GetLocalTime(&st);
    char stamp[40];
    snprintf(stamp, sizeof stamp, ".%04u%02u%02u-%02u%02u%02u.old", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    const std::wstring dated = log + std::wstring(stamp, stamp + strlen(stamp));
    if (MoveFileExW(log.c_str(), dated.c_str(), 0) || CopyFileW(log.c_str(), dated.c_str(), TRUE)) {
        snprintf(text, sizeof text, "previous session's log kept as *.log%s (-prev was held, error %lu)", stamp, err);
        note = text;
        return CREATE_ALWAYS;
    }
    snprintf(text, sizeof text, "previous session's log could not be kept apart (error %lu): this session is added to it", err);
    note = text;
    return OPEN_ALWAYS;
}

inline HANDLE Open(const std::wstring& log, DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE) {
    std::string note;
    const DWORD how = Keep(log, note);
    const HANDLE h = CreateFileW(log.c_str(), GENERIC_WRITE, share, nullptr, how, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return h;
    if (how == OPEN_ALWAYS) SetFilePointer(h, 0, nullptr, FILE_END);
    if (!note.empty()) {
        note += "\r\n";
        DWORD n = 0;
        WriteFile(h, note.data(), (DWORD)note.size(), &n, nullptr);
    }
    return h;
}

}  // namespace logprev
