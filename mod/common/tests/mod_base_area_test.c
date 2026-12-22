// mod_base_area_test.c - a mod built on mod/common/mod_base.h takes its log area from the manifest.ini beside its DLL: a mod nobody
// here knows gets its own area, one without a manifest (or with an area that does not exist) logs as core. Run: Nioh3Training/build.bat.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "../gamerva.h"
#include "../../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3DropArea"
#include "../mod_base.h"

int main(int argc, char** argv) {
    // one case per process: the area is read once. argv[1] = the manifest text after [Mod] ("-" = no manifest), argv[2] = the area wanted
    if (argc != 3) return 2;
    char tmp[MAX_PATH], p[MAX_PATH + 32], got[256] = "", want[64];
    GetTempPathA(sizeof tmp, tmp);
    snprintf(g_dir, sizeof g_dir, "%sn3-area-%lu", tmp, GetCurrentProcessId());
    CreateDirectoryA(g_dir, 0);
    InitializeCriticalSection(&g_logcs);
    snprintf(p, sizeof p, "%s\\manifest.ini", g_dir);
    if (strcmp(argv[1], "-") != 0) { FILE* f = fopen(p, "wb"); if (!f) return 3; fprintf(f, "[Mod]\r\nName=DropArea\r\n%s\r\n", argv[1]); fclose(f); }
    Log("hello");
    DeleteFileA(p);
    snprintf(p, sizeof p, "%s\\Nioh3DropArea.log", g_dir);
    FILE* f = fopen(p, "rb");
    if (f) { if (!fgets(got, sizeof got, f)) got[0] = 0; fclose(f); }
    DeleteFileA(p);
    RemoveDirectoryA(g_dir);
    snprintf(want, sizeof want, "[droparea][info][%s] hello", argv[2]);
    const int ok = strstr(got, want) != 0;
    printf("mod_base_area_test %s: %s%s", argv[1], ok ? "ok " : "FAIL ", got);
    return !ok;
}
