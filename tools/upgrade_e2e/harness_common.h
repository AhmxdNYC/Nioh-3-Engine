// harness_common.h - the offline stand-in for "a module DLL loaded by the game" that test_upgrade_e2e.py builds each mod's
// one-time ini migration against (the migration functions are taken verbatim from the mod sources at test time).
// It answers the few process questions those functions ask: the game exe path (GetModuleFileName(0) = <game>\Nioh3.exe),
// this DLL's own path (GetModuleHandleEx FROM_ADDRESS + GetModuleFileName(self)) and which sibling modules are loaded
// (GetModuleHandle("Nioh3EngineFix.dll") ...). Everything else (the profile API, files) is the real Win32 API on real files.
// argv: <game folder> <this DLL's full path> [<loaded sibling module full path> ...]
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <wchar.h>

static char HG_GAME[MAX_PATH];
static char HG_SELF[MAX_PATH];
static char HG_LOADED[16][MAX_PATH];
static int HG_NLOADED;
#define HG_SELF_HANDLE ((HMODULE)(uintptr_t)0x1000)

static DWORD HgPutA(const char* s, char* out, DWORD cap) {
    size_t n = strlen(s);
    if (!cap) return 0;
    if (n >= cap) n = cap - 1;
    memcpy(out, s, n);
    out[n] = 0;
    return (DWORD)n;
}
static int HgPathOf(HMODULE h, char p[MAX_PATH]) {
    if (!h) { snprintf(p, MAX_PATH, "%s\\Nioh3.exe", HG_GAME); return 1; }
    if (h == HG_SELF_HANDLE) { snprintf(p, MAX_PATH, "%s", HG_SELF); return 1; }
    const int i = (int)((uintptr_t)h - 0x2000);
    if (i < 0 || i >= HG_NLOADED) return 0;
    snprintf(p, MAX_PATH, "%s", HG_LOADED[i]);
    return 1;
}
static DWORD WINAPI Hg_GetModuleFileNameA(HMODULE h, LPSTR out, DWORD cap) {
    char p[MAX_PATH];
    return HgPathOf(h, p) ? HgPutA(p, out, cap) : 0;
}
static DWORD WINAPI Hg_GetModuleFileNameW(HMODULE h, LPWSTR out, DWORD cap) {
    char p[MAX_PATH];
    if (!HgPathOf(h, p) || !cap) return 0;
    const int n = MultiByteToWideChar(CP_ACP, 0, p, -1, out, (int)cap);
    if (n <= 0) { out[0] = 0; return 0; }
    return (DWORD)(n - 1);
}
static BOOL WINAPI Hg_GetModuleHandleExA(DWORD f, LPCSTR a, HMODULE* h) { (void)f; (void)a; *h = HG_SELF_HANDLE; return TRUE; }
static BOOL WINAPI Hg_GetModuleHandleExW(DWORD f, LPCWSTR a, HMODULE* h) { (void)f; (void)a; *h = HG_SELF_HANDLE; return TRUE; }
static HMODULE HgByName(const char* name) {
    for (int i = 0; i < HG_NLOADED; ++i) {
        const char* b = strrchr(HG_LOADED[i], '\\');
        b = b ? b + 1 : HG_LOADED[i];
        if (!_stricmp(b, name)) return (HMODULE)(uintptr_t)(0x2000 + i);
    }
    return NULL;
}
static HMODULE WINAPI Hg_GetModuleHandleA(LPCSTR n) { return n ? HgByName(n) : (HMODULE)0; }
static HMODULE WINAPI Hg_GetModuleHandleW(LPCWSTR n) {
    char a[MAX_PATH];
    if (!n) return (HMODULE)0;
    WideCharToMultiByte(CP_ACP, 0, n, -1, a, MAX_PATH, NULL, NULL);
    return HgByName(a);
}
#define GetModuleFileNameA Hg_GetModuleFileNameA
#define GetModuleFileNameW Hg_GetModuleFileNameW
#define GetModuleHandleExA Hg_GetModuleHandleExA
#define GetModuleHandleExW Hg_GetModuleHandleExW
#define GetModuleHandleA Hg_GetModuleHandleA
#define GetModuleHandleW Hg_GetModuleHandleW

static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    printf("LOG: ");
    vprintf(fmt, a);
    printf("\n");
    va_end(a);
}

// <game folder> <self dll> [loaded modules...]; returns 0 when the arguments are wrong.
static int HgArgs(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: harness <game> <self dll> [loaded module ...]\n"); return 0; }
    snprintf(HG_GAME, MAX_PATH, "%s", argv[1]);
    snprintf(HG_SELF, MAX_PATH, "%s", argv[2]);
    for (int i = 3; i < argc && HG_NLOADED < 16; ++i) snprintf(HG_LOADED[HG_NLOADED++], MAX_PATH, "%s", argv[i]);
    return 1;
}
// this DLL's folder: no trailing backslash (slash = 0) or with one (slash = 1)
static void HgSelfDirA(char out[MAX_PATH], int slash) {
    snprintf(out, MAX_PATH, "%s", HG_SELF);
    char* s = strrchr(out, '\\');
    if (s) s[slash ? 1 : 0] = 0;
}
static void HgSelfDirW(wchar_t out[MAX_PATH], int slash) {
    char a[MAX_PATH];
    HgSelfDirA(a, slash);
    MultiByteToWideChar(CP_ACP, 0, a, -1, out, MAX_PATH);
}
