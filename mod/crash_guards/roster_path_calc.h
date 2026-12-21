// roster_path_calc.h - where a shipped mod (mod_roster row) keeps its ini and log, for the Report box and crash reports (GH #293).
// Layout 2 loads Mods\<Name>\Nioh3<Name>.dll and keeps <its folder>\Nioh3<Name>.ini / .log (a not-yet-moved ini stays in the game
// root); layout 1 keeps everything in the game root. The report code read every sibling file from EngineFix's own folder
// (Performance\EngineFix\), so a layout-2 report showed "(missing)" for the Boss Rematch / Training settings, carried no Boss
// Rematch / Training log lines and no sha list - report #293 (soul core form hides the player) had no Boss Rematch evidence at all.
// Pure: no Win32 calls, no allocation (the module-load callback runs under the loader lock). Test: tests/roster_path_test.cpp.
#pragma once
#include <cstddef>
#include <cstring>
#include <cwchar>

namespace roster_path {

inline bool IsSep(wchar_t c) { return c == L'\\' || c == L'/'; }
inline wchar_t Lower(wchar_t c) { return c >= L'A' && c <= L'Z' ? (wchar_t)(c - L'A' + L'a') : c; }

// Folder part of `full` (first len chars), trailing separator kept. 0 = no separator, or it does not fit in cap (with the NUL).
inline size_t FolderOf(const wchar_t* full, size_t len, wchar_t* out, size_t cap) {
    if (!full || !out || !cap) return 0;
    size_t n = len;
    while (n && !IsSep(full[n - 1])) --n;
    if (!n || n + 1 > cap) { out[0] = 0; return 0; }
    memmove(out, full, n * sizeof(wchar_t));  // out may be full (in-place trim)
    out[n] = 0;
    return n;
}

// Case-insensitive (ASCII) equality of base[0..len) and the NUL-terminated `want`.
inline bool SameName(const wchar_t* base, size_t len, const wchar_t* want) {
    if (!base || !want) return false;
    size_t i = 0;
    for (; i < len && want[i]; ++i)
        if (Lower(base[i]) != Lower(want[i])) return false;
    return i == len && !want[i];
}

// `base` (len chars, a module file name) is roster file `asi` ("Nioh3X.asi") or its layout-2 module "Nioh3X.dll".
inline bool IsRowModule(const wchar_t* base, size_t len, const wchar_t* asi) {
    if (!base || !asi) return false;
    if (SameName(base, len, asi)) return true;
    const size_t a = wcslen(asi);
    if (a < 4 || len != a) return false;
    for (size_t i = 0; i + 4 < a; ++i)
        if (Lower(base[i]) != Lower(asi[i])) return false;
    return SameName(base + a - 4, 4, L".dll");
}

// out = dir + name. false (out = "") when either is missing or it does not fit.
inline bool Join(const wchar_t* dir, const wchar_t* name, wchar_t* out, size_t cap) {
    if (!out || !cap) return false;
    out[0] = 0;
    if (!dir || !dir[0] || !name || !name[0]) return false;
    const size_t d = wcslen(dir), n = wcslen(name);
    if (d + n + 1 > cap) return false;
    memcpy(out, dir, d * sizeof(wchar_t));
    memcpy(out + d, name, (n + 1) * sizeof(wchar_t));
    return true;
}

// The file `name` of a roster mod: the first of dirs[0..n) (empty / null entries skipped) where exists(dir + name) holds; none =
// the first usable candidate, so the caller still prints a "(missing)" with the place it looked. Order the callers use: the row's
// loaded module folder, the game root (layout 2 before the installer moved the file), the caller's own folder (layout 1).
// Returns the index used, -1 when no candidate fits.
inline int Pick(const wchar_t* const* dirs, int n, const wchar_t* name, bool (*exists)(const wchar_t* path), wchar_t* out, size_t cap) {
    int first = -1;
    for (int i = 0; i < n; ++i) {
        if (!Join(dirs[i], name, out, cap)) continue;
        if (first < 0) first = i;
        if (exists && exists(out)) return i;
    }
    if (first >= 0 && Join(dirs[first], name, out, cap)) return first;
    if (out && cap) out[0] = 0;
    return -1;
}

}  // namespace roster_path
