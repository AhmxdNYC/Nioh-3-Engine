/* engine_paths.h - where this install keeps our own files (rules: engine_paths_calc.h). C and C++, kernel32 only, safe in DllMain.
   Game files (package\, shader_dx12\, archive\, dinput8.dll, scripts\, plugins\) stay under the exe's folder: use
   GetModuleFileName(NULL) for those. Everything that is ours goes through here:
     N3P_EngineExeW/A  a drop-in for GetModuleFileName(NULL, ...): "<engine root>\Nioh3.exe" (that file need not exist), so code
                       that cuts the name off and adds its own keeps working in both layouts. 0 = failed or does not fit.
     N3P_ModsDirW/A    the Mods folder, with a trailing backslash. */
#ifndef N3_ENGINE_PATHS_H
#define N3_ENGINE_PATHS_H
#include <windows.h>
#include "engine_paths_calc.h"

typedef struct { wchar_t engine[MAX_PATH * 2], mods[MAX_PATH * 2], exe[MAX_PATH]; int tidy; } N3P_Roots;

static __inline int N3P_IsFile(const wchar_t* p) {
    const DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
static __inline int N3P_Is(const wchar_t* dir, const wchar_t* rel) {
    wchar_t p[MAX_PATH * 2];
    const size_t a = wcslen(dir), b = wcslen(rel);
    if (a + b + 1 > MAX_PATH * 2) return 0;
    memcpy(p, dir, a * sizeof(wchar_t));
    memcpy(p + a, rel, (b + 1) * sizeof(wchar_t));
    return N3P_IsFile(p);
}
/* game = the game folder with a trailing backslash. 1 = filled in. */
static __inline int N3P_Resolve(const wchar_t* game, N3P_Roots* r) {
    const size_t g = wcslen(game);
    size_t e;
    if (!g || g + 64 > MAX_PATH * 2) return 0;
    memcpy(r->engine, game, (g + 1) * sizeof(wchar_t));
    r->tidy = N3P_IsTidy(N3P_Is(game, L"Common\\Core.dll"), N3P_Is(game, N3P_FOLDER L"Common\\Core.dll"), N3P_Is(game, N3P_FOLDER L"Nioh3Engine.ini"));
    if (r->tidy) lstrcpyW(r->engine + g, N3P_FOLDER);
    e = wcslen(r->engine);
    memcpy(r->mods, r->engine, e * sizeof(wchar_t));
    lstrcpyW(r->mods + e, L"Mods\\");
    if (r->tidy) {
        wchar_t ini[MAX_PATH * 2], raw[1024], dir[MAX_PATH];
        memcpy(ini, r->engine, e * sizeof(wchar_t));
        lstrcpyW(ini + e, L"Nioh3Engine.ini");
        if (GetPrivateProfileStringW(L"Paths", L"ModsFolder", L"", raw, 1024, ini) && N3P_ModsFolder(raw, dir, MAX_PATH)) {
            const DWORD a = GetFileAttributesW(dir);
            if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) lstrcpyW(r->mods, dir);
        }
    }
    return 1;
}
/* The running game's roots, found once per source file that uses them (the layout never changes while the game runs). NULL = no path. */
static __inline const N3P_Roots* N3P_Get(void) {
    static N3P_Roots roots;
    static volatile LONG state; /* 0 = not yet, 1 = one thread fills it, 2 = ready, 3 = failed */
    LONG s = InterlockedCompareExchange(&state, 1, 0);
    if (s == 0) {
        wchar_t p[MAX_PATH];
        const DWORD n = GetModuleFileNameW(NULL, p, MAX_PATH);
        wchar_t* k = n && n < MAX_PATH ? wcsrchr(p, L'\\') : NULL;
        int ok = 0;
        if (k) {
            lstrcpyW(roots.exe, k + 1);
            k[1] = 0;
            ok = N3P_Resolve(p, &roots);
        }
        InterlockedExchange(&state, s = ok ? 2 : 3);
    }
    while (s == 1) { Sleep(0); s = InterlockedCompareExchange(&state, 0, 0); }
    return s == 2 ? &roots : NULL;
}
static __inline DWORD N3P_Put(const wchar_t* dir, const wchar_t* name, wchar_t* out, DWORD cap) {
    const size_t a = wcslen(dir), b = wcslen(name);
    if (!out || !cap) return 0;
    out[0] = 0;
    if (a + b + 1 > cap) return 0;
    memcpy(out, dir, a * sizeof(wchar_t));
    memcpy(out + a, name, (b + 1) * sizeof(wchar_t));
    return (DWORD)(a + b);
}
/* ANSI copy of an existing folder + a name. A folder the ANSI code page cannot hold is given by its short (8.3) name when it has one. */
static __inline DWORD N3P_PutA(const wchar_t* dir, const wchar_t* name, char* out, DWORD cap) {
    wchar_t w[MAX_PATH * 2], sh[MAX_PATH * 2];
    BOOL lossy = FALSE;
    int n;
    if (!out || !cap) return 0;
    out[0] = 0;
    if (!N3P_Put(dir, name, w, MAX_PATH * 2)) return 0;
    n = WideCharToMultiByte(CP_ACP, 0, w, -1, out, (int)cap, NULL, GetACP() == CP_UTF8 ? NULL : &lossy);
    if (n && !lossy) return (DWORD)(n - 1);
    if (lossy) {
        const DWORD k = GetShortPathNameW(dir, sh, MAX_PATH * 2);
        if (k && k < MAX_PATH * 2 && N3P_Put(sh, name, w, MAX_PATH * 2)) n = WideCharToMultiByte(CP_ACP, 0, w, -1, out, (int)cap, NULL, NULL);
    }
    if (!n) out[0] = 0;
    return n ? (DWORD)(n - 1) : 0;
}
static __inline DWORD N3P_EngineExeW(wchar_t* out, DWORD cap) {
    const N3P_Roots* r = N3P_Get();
    if (!r) { if (out && cap) out[0] = 0; return 0; }
    return N3P_Put(r->engine, r->exe, out, cap);
}
static __inline DWORD N3P_EngineExeA(char* out, DWORD cap) {
    const N3P_Roots* r = N3P_Get();
    if (!r) { if (out && cap) out[0] = 0; return 0; }
    return N3P_PutA(r->engine, r->exe, out, cap);
}
static __inline DWORD N3P_ModsDirW(wchar_t* out, DWORD cap) {
    const N3P_Roots* r = N3P_Get();
    if (!r) { if (out && cap) out[0] = 0; return 0; }
    return N3P_Put(r->mods, L"", out, cap);
}
static __inline DWORD N3P_ModsDirA(char* out, DWORD cap) {
    const N3P_Roots* r = N3P_Get();
    if (!r) { if (out && cap) out[0] = 0; return 0; }
    return N3P_PutA(r->mods, L"", out, cap);
}
#endif
