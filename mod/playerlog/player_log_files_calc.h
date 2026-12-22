// The Player Log header's "files" lines: which build of each mod this install has. The rows come from Core's "modules" service
// (shared/abi/modules_abi.h): no mod is named here and no other mod's file is opened. Only our own modules are listed (this file can go
// into a player report, which says nothing but the name and version of anybody else's mod). Test: tests/player_log_files_test.c.
#ifndef N3_PLAYER_LOG_FILES_CALC_H
#define N3_PLAYER_LOG_FILES_CALC_H
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../shared/abi/modules_abi.h"

// One row: "  Mods\X\X.dll 1234 B 2026-12-21 10:20" (local time) or "  Mods\X\X.dll none". Returns the length.
static int PlFileText(const N3ModuleInfo* r, char* out, int cap) {
    FILETIME ut, lt; SYSTEMTIME st;
    int n;
    ut.dwLowDateTime = (DWORD)r->file_time; ut.dwHighDateTime = (DWORD)(r->file_time >> 32);
    if (!r->file_size && !r->file_time) n = snprintf(out, (size_t)cap, "  %s none", r->file);
    else if (!FileTimeToLocalFileTime(&ut, &lt) || !FileTimeToSystemTime(&lt, &st)) n = snprintf(out, (size_t)cap, "  %s %llu B", r->file, (unsigned long long)r->file_size);
    else n = snprintf(out, (size_t)cap, "  %s %llu B %04u-%02u-%02u %02u:%02u", r->file, (unsigned long long)r->file_size, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    return n < 0 ? 0 : n >= cap ? cap - 1 : n;
}
// The next line, whole rows only; *next is the first row not written yet (start at 0). 1 = a line is in out, 0 = no more.
// No service (Core missing or older) gives one line that says so.
static int PlFilesLine(const N3ModulesApi* api, int* next, char* out, int cap) {
    const int total = api ? (int)api->count() : 0;
    int n = snprintf(out, (size_t)cap, "files");
    if (total <= 0) {
        if (*next) return 0;
        *next = 1;
        snprintf(out + n, (size_t)(cap - n), "  %s", api ? "none" : "unknown (no mod list from Core)");
        return 1;
    }
    int any = 0;
    while (*next < total) {
        const N3ModuleInfo* const r = api->get(*next, (uint32_t)sizeof *r);
        char t[256];
        if (r && N3ModMayRead(r)) {
            const int m = PlFileText(r, t, sizeof t);
            if (n + m >= cap) break;
            memcpy(out + n, t, (size_t)m + 1);
            n += m;
            any = 1;
        }
        ++*next;
    }
    return any;
}
#endif
