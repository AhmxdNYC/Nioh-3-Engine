// roster_dirs.h - folders of our loaded mod modules, cached for the report / crash paths (GH #293). One copy per DLL (C++17 inline
// variables): crashreport.cpp's module-load callback and Start fill it, crashreport / crashupload / reportsend read it.
// Note() is loader-lock safe (no allocation, no locks, no Win32 calls); Seed() and FilePath() call Win32 and are never used
// before Start. A crash reads only what was cached (FilePath's GetFileAttributesW is the same call the old open did).
#pragma once
#include <windows.h>
#include "roster_path_calc.h"
#include "../Nioh3EngineFix/src/mod_roster.h"

namespace roster_dirs {

constexpr size_t kCap = MAX_PATH * 2;
inline wchar_t g_modDir[mod_roster::kModN][kCap];   // folder of the row's loaded module (trailing backslash), "" = not seen
inline wchar_t g_modFile[mod_roster::kModN][kCap];  // that module's full path (for the sha list)
inline volatile LONG g_ready[mod_roster::kModN];    // 1 = both strings above are complete
inline wchar_t g_root[kCap];                        // game folder (Nioh3.exe), trailing backslash
inline volatile LONG g_rootReady = 0;

// A module loaded (full path, base file name; counted strings, not NUL-terminated). Rows already noted keep their first folder.
inline void Note(const wchar_t* full, size_t fullLen, const wchar_t* base, size_t baseLen) {
    if (!full || !base) return;
    for (int r = 0; r < mod_roster::kModN; ++r) {
        if (!roster_path::IsRowModule(base, baseLen, mod_roster::kMods[r].asi)) continue;
        if (g_ready[r] || fullLen + 1 > kCap) return;
        if (!roster_path::FolderOf(full, fullLen, g_modDir[r], kCap)) return;
        memcpy(g_modFile[r], full, fullLen * sizeof(wchar_t));
        g_modFile[r][fullLen] = 0;
        InterlockedExchange(&g_ready[r], 1);
        return;
    }
}

// Rows already loaded (Start, and the Report box before it reads), plus the game folder. Not for the crash path.
inline void Seed() {
    if (!g_rootReady) {
        const DWORD n = GetModuleFileNameW(nullptr, g_root, (DWORD)kCap);
        if (n && n < kCap && roster_path::FolderOf(g_root, n, g_root, kCap)) InterlockedExchange(&g_rootReady, 1);
        else g_root[0] = 0;
    }
    for (int r = 0; r < mod_roster::kModN; ++r) {
        if (g_ready[r]) continue;
        const HMODULE h = mod_roster::Handle(mod_roster::kMods[r]);
        if (!h) continue;
        wchar_t full[kCap];
        const DWORD n = GetModuleFileNameW(h, full, (DWORD)kCap);
        if (!n || n >= kCap) continue;
        size_t b = n;
        while (b && !roster_path::IsSep(full[b - 1])) --b;
        Note(full, n, full + b, n - b);
    }
}

inline const wchar_t* ModDir(const mod_roster::Mod& m) {
    const int r = (int)(&m - mod_roster::kMods);
    return r >= 0 && r < mod_roster::kModN && g_ready[r] ? g_modDir[r] : nullptr;
}
inline const wchar_t* ModFile(const mod_roster::Mod& m) {
    const int r = (int)(&m - mod_roster::kMods);
    return r >= 0 && r < mod_roster::kModN && g_ready[r] ? g_modFile[r] : nullptr;
}

inline bool FileThere(const wchar_t* p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

// Roster mod m's file `name` (its ini / log): its module folder, else the game root, else ownDir (the caller's folder, layout 1).
inline bool FilePath(const mod_roster::Mod& m, const wchar_t* name, const wchar_t* ownDir, wchar_t* out, size_t cap) {
    const wchar_t* dirs[3] = {ModDir(m), g_rootReady ? g_root : nullptr, ownDir};
    return roster_path::Pick(dirs, 3, name, FileThere, out, cap) >= 0;
}

}  // namespace roster_dirs
