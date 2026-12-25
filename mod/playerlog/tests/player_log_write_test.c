// player_log_write_test.c - player_log_write.h: the game's tick never waits for the disk, each line lands in the part it belongs to,
// nothing is lost at the end, a full queue drops whole lines and says so, and a file that cannot be opened turns the log off once.
#undef NDEBUG
#include <assert.h>
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static DWORD g_tickThread; static volatile LONG g_slow, g_onTick, g_said;
static void Disk(void) { if (GetCurrentThreadId() == g_tickThread) ++g_onTick; if (g_slow) Sleep(400); }
static HANDLE T_Create(LPCSTR f, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES q, DWORD c, DWORD fl, HANDLE t) { Disk(); return CreateFileA(f, a, s, q, c, fl, t); }
static BOOL T_Write(HANDLE h, LPCVOID b, DWORD n, LPDWORD w, LPOVERLAPPED o) { Disk(); return WriteFile(h, b, n, w, o); }
#define CreateFileA T_Create
#define WriteFile T_Write
static char g_dir[MAX_PATH];
static void Log(const char* f, ...) { (void)f; ++g_said; }
#include "../player_log_write.h"
#undef CreateFileA
#undef WriteFile

static volatile LONG g_end;
static DWORD WINAPI Writer(LPVOID x) { (void)x; while (!g_end) { PlwWork(); Sleep(10); } return 0; }
static char* Slurp(const char* tail, long* n) {
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\Nioh3PlayerLog.txt%s", g_dir, tail);
    FILE* f = fopen(p, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f);
    char* b = (char*)calloc(1, (size_t)*n + 1); assert(fread(b, 1, (size_t)*n, f) == (size_t)*n); fclose(f); return b;
}
static void Line(int i) { char b[64]; PlwLine(b, (DWORD)snprintf(b, sizeof b, "line %d\r\n", i)); }

int main(void) {
    char tmp[MAX_PATH], p[MAX_PATH]; GetTempPathA(sizeof tmp, tmp);
    snprintf(g_dir, sizeof g_dir, "%splw-%lu", tmp, GetCurrentProcessId()); CreateDirectoryA(g_dir, 0);
    g_tickThread = GetCurrentThreadId();
    LARGE_INTEGER fq, a, b; QueryPerformanceFrequency(&fq);
    long n; double worst = 0;
    // a slow disk (0.4 s a call), two parts, 2000 lines from a "tick"
    g_slow = 1;
    HANDLE t = CreateThread(0, 0, Writer, 0, 0, 0);
    assert(PlwNewFile());
    for (int i = 0; i < 2000; ++i) {
        if (i == 1000) assert(PlwNewFile());
        QueryPerformanceCounter(&a); Line(i); QueryPerformanceCounter(&b);
        const double ms = (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)fq.QuadPart; if (ms > worst) worst = ms;
        if (i % 4 == 0) Sleep(1);
    }
    PlwFlush();
    Sleep(3000);
    assert(!g_onTick);
    assert(worst < 100.0);  // one disk call alone takes 400
    g_slow = 0; g_end = 1; WaitForSingleObject(t, INFINITE);
    // what is still queued when the game ends
    Line(2000); PlwAtDetach();
    char* old = Slurp(".old", &n); assert(old && !strncmp(old, "line 0\r\n", 8) && !strcmp(old + n - 10, "line 999\r\n") && !memchr(old, PLW_NEWFILE, (size_t)n));
    char* now = Slurp("", &n); assert(now && !strncmp(now, "line 1000\r\n", 11) && !strcmp(now + n - 11, "line 2000\r\n") && !memchr(now, PLW_NEWFILE, (size_t)n));
    char* q = now; for (int i = 1000; i <= 2000; ++i) { char w[32]; const int k = snprintf(w, sizeof w, "line %d\r\n", i); assert(!strncmp(q, w, (size_t)k)); q += k; }
    assert(!*q); free(old); free(now);
    // a full queue: whole lines go, the file says how many, a new part waits for room
    int sent = 0; while (!g_plw_drop) { Line(5000 + sent); ++sent; }
    while (PlwPut("x", 1)) {}
    assert(!PlwNewFile());
    PlwWork(); assert(PlwNewFile()); PlwFlush(); PlwWork();
    old = Slurp(".old", &n); assert(old && strstr(old, "[log] 1 lines dropped (queue full)\r\n")); free(old);
    // no place for the file: off, said once
    CloseHandle(g_plw_f); g_plw_f = INVALID_HANDLE_VALUE;
    snprintf(p, sizeof p, "%s\\Nioh3PlayerLog.txt", g_dir); DeleteFileA(p); snprintf(p, sizeof p, "%s\\Nioh3PlayerLog.txt.old", g_dir); DeleteFileA(p); RemoveDirectoryA(g_dir);
    strcat(g_dir, "\\gone");
    PlwNewFile(); PlwNewFile(); Line(1); PlwFlush(); PlwWork();
    assert(g_plw_off && g_said == 1);
    printf("player_log_write_test: PASS (longest line on the tick thread %.3f ms while each disk call took 400 ms)\n", worst);
    return 0;
}
