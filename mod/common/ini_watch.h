// ini_watch.h - a mod's own settings file, read again after a change without the game waiting for the disk. Static tool header, C and C++.
// The mod's log thread (common/mod_base.h, LogAlso) looks at the file's time and size and reads the keys only when one of them changed; the
// tick asks IniWatchNew, one compare. read() stores plain values (volatile LONG); the tick decides what a new value does.
//   static IniWatch g_w = {.read = XRead, .every = 250};   IniWatchFile(&g_w, ini);   LogAlso(XWork);   // XWork: IniWatchPoll(&g_w)
//   tick: LogAlsoHere(); static LONG seen; if (IniWatchNew(&g_w, &seen)) { ... }
#ifndef N3_INI_WATCH_H
#define N3_INI_WATCH_H
#include <windows.h>
#include <stdio.h>
typedef struct {
    void (*read)(const char* ini);  // the mod's log thread
    DWORD every;                    // ms between two looks
    char path[MAX_PATH];
    DWORD last;
    ULONGLONG time, size;           // of the file that was read last; no file = 0, 0: read() then gets the defaults
    volatile LONG on, known, ver;   // known 0 = read at the next look; ver = how often it was read
} IniWatch;
static __attribute__((unused)) void IniWatchFile(IniWatch* w, const char* ini) { snprintf(w->path, sizeof w->path, "%s", ini); InterlockedExchange(&w->on, 1); }
static __attribute__((unused)) void IniWatchPoll(IniWatch* w) {  // one thread only
    const DWORD now = GetTickCount();
    WIN32_FILE_ATTRIBUTE_DATA a;
    ULONGLONG t = 0, n = 0;
    if (!w->on || (w->ver && now - w->last < w->every)) return;
    w->last = now;
    if (GetFileAttributesExA(w->path, GetFileExInfoStandard, &a)) {
        t = ((ULONGLONG)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
        n = ((ULONGLONG)a.nFileSizeHigh << 32) | a.nFileSizeLow;
    }
    if (InterlockedExchange(&w->known, 1) && t == w->time && n == w->size) return;
    w->time = t; w->size = n;  // taken before the read: a write in between is seen at the next look
    w->read(w->path);
    InterlockedIncrement(&w->ver);
}
// 1 = the file was read since the last call with this `seen` (also once after the start).
static __attribute__((unused)) int IniWatchNew(const IniWatch* w, LONG* seen) { const LONG v = w->ver; if (v == *seen) return 0; *seen = v; return 1; }
static __attribute__((unused)) void IniWatchAgain(IniWatch* w) { InterlockedExchange(&w->known, 0); }  // take the file's values once more
#endif
