// player_log_write.h - Nioh3PlayerLog.txt, written by the mod's log thread (common/mod_base.h, LogAlso). A game tick only copies its lines
// into memory: one write to a busy disk held the game for 654 ms before Log() got its own thread (#184508), and this file did the same.
// On disk once a second, as before. The start of a file (the .txt becomes .txt.old, a fresh .txt opens) is a mark in the same queue, so
// each line lands in the part it belongs to. Needs g_dir, Log. Test: tests/player_log_write_test.c.
#ifndef N3_PLAYER_LOG_WRITE_H
#define N3_PLAYER_LOG_WRITE_H
#define PLW_CAP (256u * 1024u)
#define PLW_NEWFILE '\x01'  // no line holds it: PlwPut takes text only
#define PLW_EVERY_MS 1000u
static SRWLOCK g_plw_lock = SRWLOCK_INIT;  // the queue, never held over a disk call
static char g_plw_q[PLW_CAP], g_plw_w[PLW_CAP];
static DWORD g_plw_n, g_plw_last;
static volatile LONG g_plw_drop, g_plw_now, g_plw_off;  // lines lost (queue full) / write at once / the file cannot be opened
static HANDLE g_plw_f = INVALID_HANDLE_VALUE;  // the writer's

static int PlwPut(const char* s, DWORD n) {  // any thread; 0 = no room
    AcquireSRWLockExclusive(&g_plw_lock);
    const int ok = g_plw_n + n <= PLW_CAP;
    if (ok) { memcpy(g_plw_q + g_plw_n, s, n); g_plw_n += n; }
    const DWORD have = g_plw_n;
    ReleaseSRWLockExclusive(&g_plw_lock);
    if (have > PLW_CAP / 2) InterlockedExchange(&g_plw_now, 1);
    return ok;
}
static int PlwNewFile(void) { const char c = PLW_NEWFILE; return PlwPut(&c, 1); }  // 0 = no room: ask again
static void PlwLine(const char* s, DWORD n) { if (!PlwPut(s, n)) InterlockedIncrement(&g_plw_drop); }
static void PlwFlush(void) { InterlockedExchange(&g_plw_now, 1); }

static void PlwOpen(void) {
    char p[MAX_PATH], o[MAX_PATH + 8];
    snprintf(p, sizeof p, "%s\\Nioh3PlayerLog.txt", g_dir); snprintf(o, sizeof o, "%s.old", p);
    if (g_plw_f != INVALID_HANDLE_VALUE) CloseHandle(g_plw_f);
    DeleteFileA(o); MoveFileA(p, o);
    g_plw_f = CreateFileA(p, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (g_plw_f == INVALID_HANDLE_VALUE && !InterlockedExchange(&g_plw_off, 1)) Log("PLAYERLOG: cannot open %s - off", p);
}
static void PlwBytes(const char* s, DWORD n) { DWORD w; if (n && g_plw_f != INVALID_HANDLE_VALUE) WriteFile(g_plw_f, s, n, &w, 0); }
static void PlwOut(const char* s, DWORD n) {
    for (DWORD i = 0, from = 0; i <= n; ++i)
        if (i == n || s[i] == PLW_NEWFILE) { PlwBytes(s + from, i - from); from = i + 1; if (i < n) PlwOpen(); }
}
static void PlwWork(void) {  // the log thread; one caller
    const DWORD now = GetTickCount();
    if (!InterlockedExchange(&g_plw_now, 0) && now - g_plw_last < PLW_EVERY_MS) return;
    g_plw_last = now;
    AcquireSRWLockExclusive(&g_plw_lock);
    const DWORD n = g_plw_n; memcpy(g_plw_w, g_plw_q, n); g_plw_n = 0;
    ReleaseSRWLockExclusive(&g_plw_lock);
    PlwOut(g_plw_w, n);
    const LONG d = InterlockedExchange(&g_plw_drop, 0);
    if (d) { char m[96]; const int k = snprintf(m, sizeof m, "[log] %ld lines dropped (queue full)\r\n", d); PlwBytes(m, (DWORD)k); }
}
static void PlwAtDetach(void) {  // the log thread is gone, perhaps in the middle of a copy: never wait
    if (!TryAcquireSRWLockExclusive(&g_plw_lock)) return;
    PlwOut(g_plw_q, g_plw_n); g_plw_n = 0;
    ReleaseSRWLockExclusive(&g_plw_lock);
}
#endif
