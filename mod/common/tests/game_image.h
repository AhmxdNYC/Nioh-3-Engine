// game_image.h - a C test that runs a mod's own lookups (common/gamerva.h, the real address table) on a game dump: GiDump loads it, finds every
// address by pattern as on a version the mod does not know, and calls ask(version). A dump that is missing is skipped (dump_file.h). No game code runs.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "../gamerva.h"
#include "dump_file.h"
static uintptr_t B; static char g_said[4096]; static int g_n, g_f; static const char* g_ver = "";
static void Log(const char* f, ...) { const size_t n = strlen(g_said); va_list a; va_start(a, f); vsnprintf(g_said + n, sizeof g_said - n, f, a); va_end(a); }
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL line %d (%s): %s\n", __LINE__, g_ver, #c); } } while (0)
enum { GI_30101, GI_30002, GI_30001, GI_202, GI_N };
static const struct { uint32_t stamp; const char* name; } k_giVer[GI_N] = {{0x6B2D0427, "3.01.01"}, {0x6B223E95, "3.00.02"}, {0x6B1FC343, "3.00.01"}, {0x6AA7C106, "2.02"}};
static void GiDump(const char* path, void (*ask)(int ver)) {
    FILE* f = DumpOpen(path); if (!f) return;
    fseek(f, 0, SEEK_END); const size_t size = (size_t)ftell(f); rewind(f);
    uint8_t* img = (uint8_t*)VirtualAlloc(0, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img || fread(img, 1, size, f) != size) { printf("FAIL: %s could not be read\n", path); ++g_f; fclose(f); return; }
    fclose(f); B = (uintptr_t)img;
    const uint32_t stamp = ((const IMAGE_NT_HEADERS64*)(img + ((const IMAGE_DOS_HEADER*)img)->e_lfanew))->FileHeader.TimeDateStamp; int v = 0;
    while (v < GI_N && k_giVer[v].stamp != stamp) ++v;
    if (v == GI_N) { printf("FAIL: %s: version %08X is not in game_image.h\n", path, stamp); ++g_f; return; }
    g_ver = k_giVer[v].name; const int f0 = g_f;
    memset((void*)g_gr_cache, 0, sizeof g_gr_cache); GrInit(B, Log); g_gr_known = 0; g_gr_settled = 0; GrVerify(); g_gr_settled = 1;
    ask(v);
    printf("  %s: %s\n", g_ver, g_f == f0 ? "ok" : "FAILED"); g_ver = "";
    VirtualFree(img, 0, MEM_RELEASE);
}
static int GiMain(int argc, char** argv, const char* test, void (*ask)(int ver)) {
    wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH - 40, t); swprintf(t + wcslen(t), 40, L"game_image_%lu.txt", GetCurrentProcessId()); PSkip_SetPathForTest(t);
    for (int i = 1; i < argc; ++i) GiDump(argv[i], ask);
    DeleteFileW(t);
    printf("%s %s: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", test, g_n, g_f);
    return g_f != 0;
}
