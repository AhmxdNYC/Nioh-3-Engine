// match_carry.h - once: what the old Boss Match mod (Mods\BossRematch, its own DLL until 2.0.28) kept for the player moves into Boss Rush's folder.
//   Nioh3BossRematch.ini            every key goes into Nioh3BossRush.ini (Boss Rush's own section [BossRush] was never in it)
//   Nioh3BossRematch_arenas.tsv     captured arena points and ...
//   Nioh3BossRematch_verified.tsv   ... checked fights: copied, unless Boss Rush's folder has its own already
// Then the old files, as they were, go to "Old Boss Match" in Boss Rush's folder: the backup. Nothing is deleted but an empty folder. A step that fails
// (a file somebody holds open) leaves the old files alone and is tried again at the next start. Looks in Boss Rush's folder, the old mod folder
// beside it and the game folder (2.0.27 and older), in this order: the first ini counts. Pure Windows files, no game: tests/match_carry_test.cpp.
#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace matchcarry {

constexpr const wchar_t* kIni = L"Nioh3BossRematch.ini";
constexpr const wchar_t* kData[] = {L"Nioh3BossRematch_arenas.tsv", L"Nioh3BossRematch_verified.tsv"};
constexpr const wchar_t* kBackup = L"Old Boss Match\\";

inline bool There(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

// Every "section / key = value" of an ini, as Windows reads it.
inline std::vector<std::wstring> Names(const wchar_t* sec, const std::wstring& ini) {
    std::vector<wchar_t> b(4096);
    DWORD n;
    while ((n = GetPrivateProfileStringW(sec, nullptr, L"", b.data(), (DWORD)b.size(), ini.c_str())) >= b.size() - 2 && b.size() < (1u << 20)) b.resize(b.size() * 2);
    std::vector<std::wstring> out;
    for (const wchar_t* p = b.data(); n && *p; p += wcslen(p) + 1) out.push_back(p);
    return out;
}
// How many values were written, -1 = one could not be.
inline int CopyIni(const std::wstring& from, const std::wstring& to) {
    int n = 0;
    for (const std::wstring& sec : Names(nullptr, from)) {
        if (!_wcsicmp(sec.c_str(), L"BossRush")) continue;  // Boss Rush's own
        for (const std::wstring& key : Names(sec.c_str(), from)) {
            std::vector<wchar_t> v(8192);
            GetPrivateProfileStringW(sec.c_str(), key.c_str(), L"", v.data(), (DWORD)v.size(), from.c_str());
            if (!WritePrivateProfileStringW(sec.c_str(), key.c_str(), v.data(), to.c_str())) return -1;
            ++n;
        }
    }
    return n;
}
struct Result {
    bool done = false;    // nothing is left to do (also: there was nothing)
    bool found = false;
    int keys = 0, files = 0, kept = 0;  // values, data files, old files now in the backup
    std::wstring from;
};
// own = Boss Rush's folder, root = the game folder, both with a trailing backslash. ini = Boss Rush's.
inline Result Run(const std::wstring& own, const std::wstring& root, const std::wstring& ini) {
    Result r;
    std::wstring up = own.substr(0, own.size() - 1);
    up = up.substr(0, up.rfind(L'\\') + 1);
    const std::wstring dirs[] = {own, up + L"BossRematch\\", root};
    for (const std::wstring& d : dirs)
        if (There(d + kIni)) {
            const int n = CopyIni(d + kIni, ini);
            if (n < 0) return r;
            r.found = true; r.keys = n; r.from = d;
            break;
        }
    for (const wchar_t* f : kData)
        for (const std::wstring& d : dirs) {
            if (!There(d + f)) continue;
            r.found = true;
            if (d == own) break;
            if (!CopyFileW((d + f).c_str(), (own + f).c_str(), TRUE)) return r;
            ++r.files;
            break;
        }
    // the backup: only the old mod's files, never the DLL (the installer takes that away) and never a file already kept
    const std::wstring back = own + kBackup;
    bool all = true;
    for (const std::wstring& d : dirs)
        for (const wchar_t* f : {kIni, kData[0], kData[1]}) {
            if (!There(d + f) || (d == own && f != kIni)) continue;
            CreateDirectoryW(back.c_str(), nullptr);
            std::wstring to = back + f;
            for (int i = 2; There(to) && i < 100; ++i) to = back + std::to_wstring(i) + L" " + f;
            if (MoveFileExW((d + f).c_str(), to.c_str(), MOVEFILE_COPY_ALLOWED)) ++r.kept; else all = false;
        }
    RemoveDirectoryW((up + L"BossRematch").c_str());  // only when it is empty
    r.done = all;
    return r;
}
}  // namespace matchcarry
