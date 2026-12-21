/* Find a sibling mod module by base name (rewrite step 1, #162900). C and C++.
   Layout 2: module dlls (Nioh3Training.dll in Mods/Training/...) loaded by Nioh3Engine.asi.
   Layout 1: the shipped 4-ASI release (Nioh3Training.asi in the game root). Both stay valid until layout 1 is removed
   (plan step 3), so every cross-module lookup goes through here instead of a hard-coded ".asi" name.
   N3ModDir* gives that module's folder with a trailing backslash, so a sibling's ini is <dir><Base>.ini in both layouts. */
#pragma once
#include <windows.h>
#include <string.h>
#include <wchar.h>

/* out = a + b (a of length la, b NUL-terminated); returns 0 when it does not fit in cap */
static inline int N3CatW(wchar_t* out, size_t cap, const wchar_t* a, size_t la, const wchar_t* b) {
    size_t lb = wcslen(b);
    if (la + lb + 1 > cap) return 0;
    if (la && out != a) memmove(out, a, la * sizeof(wchar_t));
    memcpy(out + la, b, (lb + 1) * sizeof(wchar_t));
    return 1;
}
static inline int N3CatA(char* out, size_t cap, const char* a, size_t la, const char* b) {
    size_t lb = strlen(b);
    if (la + lb + 1 > cap) return 0;
    if (la && out != a) memmove(out, a, la);
    memcpy(out + la, b, lb + 1);
    return 1;
}

static inline HMODULE N3ModW(const wchar_t* base) {
    wchar_t n[64];
    HMODULE h;
    if (!base || !N3CatW(n, 64, base, wcslen(base), L".dll")) return NULL;
    h = GetModuleHandleW(n);
    if (h) return h;
    N3CatW(n, 64, base, wcslen(base), L".asi");
    return GetModuleHandleW(n);
}

static inline HMODULE N3ModA(const char* base) {
    char n[64];
    HMODULE h;
    if (!base || !N3CatA(n, 64, base, strlen(base), ".dll")) return NULL;
    h = GetModuleHandleA(n);
    if (h) return h;
    N3CatA(n, 64, base, strlen(base), ".asi");
    return GetModuleHandleA(n);
}

/* Folder of module `base` (trailing backslash) into out; returns its length, 0 when that module is not loaded. */
static inline DWORD N3ModDirW(const wchar_t* base, wchar_t* out, DWORD cap) {
    HMODULE h = N3ModW(base);
    DWORD n;
    wchar_t* s;
    if (!h || !out || cap < 2) return 0;
    n = GetModuleFileNameW(h, out, cap);
    if (!n || n >= cap) { out[0] = 0; return 0; }
    s = wcsrchr(out, L'\\');
    if (!s) { out[0] = 0; return 0; }
    s[1] = 0;
    return (DWORD)(s + 1 - out);
}

static inline DWORD N3ModDirA(const char* base, char* out, DWORD cap) {
    HMODULE h = N3ModA(base);
    DWORD n;
    char* s;
    if (!h || !out || cap < 2) return 0;
    n = GetModuleFileNameA(h, out, cap);
    if (!n || n >= cap) { out[0] = 0; return 0; }
    s = strrchr(out, '\\');
    if (!s) { out[0] = 0; return 0; }
    s[1] = 0;
    return (DWORD)(s + 1 - out);
}

/* Path of sibling module `base`'s ini: <its folder><base>.ini when it is loaded, else <fallback_dir><base>.ini
   (fallback_dir = the caller's own folder: layout 1 keeps every ini in the game root). Returns 0 when it does not fit. */
static inline int N3ModIniW(const wchar_t* base, const wchar_t* fallback_dir, wchar_t* out, DWORD cap) {
    size_t n = N3ModDirW(base, out, cap);
    if (!n) {
        const wchar_t* d = fallback_dir ? fallback_dir : L"";
        n = wcslen(d);
        if (!N3CatW(out, cap, d, n, L"")) return 0;
        if (n && out[n - 1] != L'\\' && out[n - 1] != L'/') {
            if (!N3CatW(out, cap, out, n, L"\\")) return 0;
            ++n;
        }
    }
    if (!N3CatW(out, cap, out, n, base)) return 0;
    return N3CatW(out, cap, out, n + wcslen(base), L".ini");
}

static inline int N3ModIniA(const char* base, const char* fallback_dir, char* out, DWORD cap) {
    size_t n = N3ModDirA(base, out, cap);
    if (!n) {
        const char* d = fallback_dir ? fallback_dir : "";
        n = strlen(d);
        if (!N3CatA(out, cap, d, n, "")) return 0;
        if (n && out[n - 1] != '\\' && out[n - 1] != '/') {
            if (!N3CatA(out, cap, out, n, "\\")) return 0;
            ++n;
        }
    }
    if (!N3CatA(out, cap, out, n, base)) return 0;
    return N3CatA(out, cap, out, n + strlen(base), ".ini");
}

/* Path of a file that sibling module `base` keeps in its own folder (its log, player log): <its folder><name> when it is
   loaded, else <fallback_dir><name> (layout 1: everything in the game root). Returns 0 when it does not fit. #163438 */
static inline int N3ModFileW(const wchar_t* base, const wchar_t* name, const wchar_t* fallback_dir, wchar_t* out, DWORD cap) {
    size_t n = N3ModDirW(base, out, cap);
    if (!n) {
        const wchar_t* d = fallback_dir ? fallback_dir : L"";
        n = wcslen(d);
        if (!N3CatW(out, cap, d, n, L"")) return 0;
        if (n && out[n - 1] != L'\\' && out[n - 1] != L'/') {
            if (!N3CatW(out, cap, out, n, L"\\")) return 0;
            ++n;
        }
    }
    return N3CatW(out, cap, out, n, name);
}
