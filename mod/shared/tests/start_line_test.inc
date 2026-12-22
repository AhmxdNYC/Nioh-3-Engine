// start_line.h, built once as C and once as C++ (run_start_line.py). The manifest.ini is the one beside this program.
#include "../start_line.h"
#include <stdarg.h>

static char g_got[4][300];
static int g_n;
static void Put(const char* tag, const char* fmt, va_list a) {
    char m[200];
    vsnprintf(m, sizeof m, fmt, a);
    if (g_n < 4) snprintf(g_got[g_n++], sizeof g_got[0], "%s%s", tag, m);
}
static void Log(const char* fmt, ...) { va_list a; va_start(a, fmt); Put("own|", fmt, a); va_end(a); }
static void CoreLog(const char* tag, int level, const char* fmt, ...) {
    char t[80];
    va_list a;
    snprintf(t, sizeof t, "%s|%d|", tag, level);
    va_start(a, fmt); Put(t, fmt, a); va_end(a);
}
static volatile long g_flag = 1;
static volatile long* Flag(const char* name) { return strcmp(name, "DropIn") ? NULL : &g_flag; }
static int Dead(const Nioh3CoreApi* api) { return N3_CANNOT_WORK(api, "no such game"); }

static int g_bad;
static void Want(const char* what, const char* line) {
    if (g_n != 1 || strcmp(g_got[0], line)) { printf("FAIL %s: %d lines, '%s', want '%s'\n", what, g_n, g_n ? g_got[0] : "", line); ++g_bad; }
    g_n = 0;
}
static void Manifest(const char* text) {
    wchar_t p[MAX_PATH];
    FILE* f;
    GetModuleFileNameW(NULL, p, MAX_PATH);
    wcscpy(wcsrchr(p, L'\\') + 1, L"manifest.ini");
    DeleteFileW(p);
    if (text && (f = _wfopen(p, L"wb")) != NULL) { fputs(text, f); fclose(f); }
}

int main(void) {
    Nioh3CoreApi v3, v2;
    memset(&v3, 0, sizeof v3);
    v3.version = 3; v3.size = (uint32_t)NIOH3_CORE_API_V3_SIZE; v3.log = CoreLog; v3.mod_flag = Flag;
    memset(&v2, 0, sizeof v2);
    v2.version = 2; v2.size = (uint32_t)NIOH3_CORE_API_V2_SIZE; v2.log = CoreLog;
    Manifest("; a mod\n[Mod]\nName=DropIn\nVersion=1.2.3\nDll=x.dll\n[Row]\nName=other\n");
    N3_START_LOG(Log, &v3); Want("own log, on", "own|DropIn 1.2.3 started, on");
    N3_START_CORE(&v3); Want("Core's log, on", "DropIn|2|DropIn 1.2.3 started, on");
    g_flag = 0;
    N3_START_LOG(Log, &v3); Want("own log, off", "own|DropIn 1.2.3 started, off (switched off on the Mods page)");
    N3_START_CORE(&v3); Want("Core's log, off", "DropIn|2|DropIn 1.2.3 started, off (switched off on the Mods page)");
    N3_START_LOG(Log, &v2); Want("an old Core has no switch", "own|DropIn 1.2.3 started, on");
    N3_START_LOG(Log, NULL); Want("no Core", "own|DropIn 1.2.3 started, on");
    N3_START_CORE(NULL);
    if (g_n) { puts("FAIL a line without Core"); ++g_bad; }
    if (Dead(&v3)) ++g_bad;
    Want("cannot work", "DropIn|1|DropIn cannot work: no such game");
    if (Dead(NULL) || g_n) ++g_bad;
    Manifest(NULL);
    N3_START_LOG(Log, &v3); Want("no manifest", "own|start_line_test (no version: manifest.ini missing) started, on");
    puts(g_bad ? "start_line: FAILED" : "start_line: OK");
    return g_bad != 0;
}
