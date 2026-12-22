// 2.0.28: the modules of this install (side mods, performance modules, hidden tools, other people's mods) and the logs a report may
// read: our loaded modules' own Nioh3<Mod>.log, beside the DLL or in the engine root (module_logs_calc.h). Directory listing: Report
// box and the crash uploader's background threads only, never the crash path itself.
#pragma once
#include <windows.h>
#include <winver.h>
#include <algorithm>
#include <string>
#include <vector>
#include "module_logs_calc.h"
#include "module_table.h"  // which modules are ours
#include "roster.h"
#include "side_logs_calc.h"
#include "../../../common/engine_paths.h"
#include "../../../shared/n3manifest.h"

namespace side_logs {

struct Roots { std::wstring game, engine, mods; };  // each with a trailing backslash, "" = not known

// rootDir: null/empty = this install (tests pass their temp dir, which is then all three).
inline Roots RootsOf(const wchar_t* rootDir) {
    Roots r;
    if (rootDir && *rootDir) {
        r.game = r.engine = rootDir;
        r.mods = r.engine + L"Mods\\";
        return r;
    }
    auto folder = [](const wchar_t* p, DWORD n) {
        while (n && p[n - 1] != L'\\' && p[n - 1] != L'/') --n;
        return std::wstring(p, n);
    };
    wchar_t p[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, p, MAX_PATH * 2);
    if (n && n < MAX_PATH * 2) r.game = folder(p, n);
    n = N3P_EngineExeW(p, MAX_PATH * 2);
    if (n && n < MAX_PATH * 2) r.engine = folder(p, n);
    if (N3P_ModsDirW(p, MAX_PATH * 2)) r.mods = p;
    return r;
}

template <class F>
void ForEachFile(const std::wstring& pattern, bool folders, F&& fn) {
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(pattern.c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) != folders || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (folders && fd.cFileName[0] == L'.') continue;
        fn(fd);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
}

// The folders modules keep their files in: the engine root, Mods\<Mod>\, Performance\<Mod>\ and, with tools, Mods\Tools\<Tool>\.
inline std::vector<std::wstring> Folders(const Roots& r, bool tools) {
    std::vector<std::wstring> out;
    if (r.engine.empty()) return out;
    out.push_back(r.engine);
    for (const std::wstring& top : {r.mods, r.engine + L"Performance\\", tools && !r.mods.empty() ? r.mods + L"Tools\\" : std::wstring()})
        if (!top.empty()) ForEachFile(top + L"*", true, [&](const WIN32_FIND_DATAW& fd) { out.push_back(top + fd.cFileName + L"\\"); });
    return out;
}
inline std::vector<std::wstring> Folders(const wchar_t* rootDir, bool tools) { return Folders(RootsOf(rootDir), tools); }

struct Module {
    std::string name;           // "Weather"; a module without a readable manifest: from its file name
    std::string version;        // "" = it does not say
    std::wstring folder, file;  // "...\Mods\Weather\", "Nioh3Weather.dll"
    bool loaded = false, ours = false, tool = false;
};

// Company and file version of a loaded module, from its version resource in memory. Either stays "" when there is none.
inline void VersionResource(HMODULE h, std::string& company, std::string& version) {
    HRSRC res = FindResourceW(h, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16) /* RT_VERSION */);
    HGLOBAL g = res ? LoadResource(h, res) : nullptr;
    const void* p = g ? LockResource(g) : nullptr;
    const DWORD n = res ? SizeofResource(h, res) : 0;
    if (!p || !n) return;
    std::vector<unsigned char> b((const unsigned char*)p, (const unsigned char*)p + n);
    b.resize(b.size() * 2 + 16);  // VerQueryValue wants a block of its own
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT len = 0;
    if (VerQueryValueW(b.data(), L"\\", (void**)&fi, &len) && fi && len >= sizeof *fi && (fi->dwFileVersionMS || fi->dwFileVersionLS))
        version = std::to_string(HIWORD(fi->dwFileVersionMS)) + "." + std::to_string(LOWORD(fi->dwFileVersionMS)) + "." +
                  std::to_string(HIWORD(fi->dwFileVersionLS)) + "." + std::to_string(LOWORD(fi->dwFileVersionLS));
    const WORD* tr = nullptr;
    wchar_t key[64] = L"\\StringFileInfo\\040904b0\\CompanyName";
    if (VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", (void**)&tr, &len) && tr && len >= 4)
        swprintf(key, 64, L"\\StringFileInfo\\%04x%04x\\CompanyName", tr[0], tr[1]);
    const wchar_t* v = nullptr;
    if (!VerQueryValueW(b.data(), key, (void**)&v, &len) || !v) return;
    for (; *v; ++v) company += *v < 128 ? (char)*v : '?';
}

// The loaded module of exactly this file, with a reference (FreeLibrary it), or null. The loader may have used the short (8.3) path.
inline HMODULE Loaded(const std::wstring& folder, const wchar_t* file) {
    HMODULE h = nullptr;
    const std::wstring path = folder + file;
    if (GetModuleHandleExW(0, path.c_str(), &h) && h) return h;
    if (!GetModuleHandleExW(0, file, &h) || !h) return nullptr;
    wchar_t at[MAX_PATH * 2], a[MAX_PATH * 2], b[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(h, at, MAX_PATH * 2);
    if (n && n < MAX_PATH * 2 && GetLongPathNameW(at, a, MAX_PATH * 2) && GetLongPathNameW(path.c_str(), b, MAX_PATH * 2) && !_wcsicmp(a, b)) return h;
    FreeLibrary(h);
    return nullptr;
}

// Every module below the roots, loaded or not: our mods first, then other people's, then our tools. A DLL that is neither loaded nor
// ours is left out (it may be anything). texts = false: only what decides which logs are read (no manifest is opened).
inline std::vector<Module> Modules(const Roots& r, bool texts = true) {
    std::vector<Module> out;
    auto add = [&](const std::wstring& dir, const wchar_t* ext) {
        ForEachFile(dir + L"*" + ext, false, [&](const WIN32_FIND_DATAW& fd) {
            const std::wstring file = fd.cFileName;
            if (file.size() < 5 || _wcsicmp(file.c_str() + file.size() - 4, ext) != 0) return;  // *.dll also finds x.dll.off by its 8.3 name
            const std::wstring base = module_logs::BaseOf(file);
            Module m;
            m.folder = dir;
            m.file = file;
            std::string company, fileVersion;
            if (HMODULE h = Loaded(dir, file.c_str())) {
                m.loaded = true;
                VersionResource(h, company, fileVersion);
                FreeLibrary(h);
            }
            m.ours = module_table::Ours(dir, file);
            if (!m.loaded && !m.ours) return;
            m.tool = m.ours && !r.mods.empty() && _wcsnicmp(dir.c_str(), (r.mods + L"Tools\\").c_str(), r.mods.size() + 6) == 0;
            if (texts) {
                std::string text(n3m::kMaxText + 1, 0), err;
                DWORD got = 0;
                HANDLE f = CreateFileW((dir + L"manifest.ini").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
                if (f != INVALID_HANDLE_VALUE) {
                    if (!ReadFile(f, &text[0], (DWORD)text.size(), &got, nullptr)) got = 0;
                    CloseHandle(f);
                }
                text.resize(got);
                n3m::Manifest mf;
                if (got && n3m::Parse(text, mf, err) && module_logs::Same(std::wstring(mf.dll.begin(), mf.dll.end()), file.c_str())) {
                    m.name = mf.name;
                    m.version = mf.version;
                }
                if (m.name.empty())
                    for (wchar_t c : m.ours && base.size() > 5 && !_wcsnicmp(base.c_str(), L"Nioh3", 5) ? base.substr(5) : m.ours ? base : file)
                        m.name += c >= 32 && c < 127 ? (char)c : '?';
                if (m.version.empty()) m.version = fileVersion;
            }
            out.push_back(std::move(m));
        });
    };
    if (!r.engine.empty()) add(r.engine + L"Common\\", L".dll");
    for (const std::wstring& dir : Folders(r, true)) add(dir, L".dll");
    if (!r.game.empty()) {
        add(r.game, L".asi");
        add(r.game + L"scripts\\", L".asi");
        add(r.game + L"plugins\\", L".asi");
        add(r.game + L"plugins\\", L".dll");
    }
    auto rank = [](const Module& m) { return !m.ours ? 1 : m.tool ? 2 : 0; };
    std::stable_sort(out.begin(), out.end(), [&](const Module& a, const Module& b) { return rank(a) < rank(b); });
    return out;
}

// The log of one module, "" = it has none (or is not ours, or is not running: an old log says nothing about this session). Core's table
// says which file it is; only a module without a row is asked for by its name.
inline Found LogOf(const Module& m, const Roots& r) {
    Found best{};
    if (!m.loaded) return best;
    const N3ModuleInfo* row = m.ours ? module_table::RowOf(m.folder, m.file) : nullptr;
    std::vector<std::wstring> paths;
    if (!row) paths = module_logs::LogPaths(m.ours, module_logs::BaseOf(m.file), m.folder, r.engine);
    else if (row->log[0]) paths.push_back(row->log);
    const bool shared = row && module_table::OnCoreLog(*row);
    for (const std::wstring& p : paths) {
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) continue;
        const unsigned long long t = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
        if (best.path.empty() || t > best.mtime) best = {p, p.substr(p.find_last_of(L'\\') + 1), t, shared ? std::string(row->name) : m.name, shared};
    }
    return best;
}

// The log files of our modules that run in this session, in table order, without the loader's (and so without the modules that write into it). asked = ReportLogLines of its manifest, 0 = none.
// ownDir: where to look for a log that is not at its place (roster::Find).
struct OurLog { std::wstring path; std::string mod; int asked; };
inline std::vector<OurLog> OurLogs(const wchar_t* ownDir) {
    roster::Seed();
    std::vector<OurLog> out;
    for (int32_t i = 0, n = roster::Count(); i < n; ++i) {
        const roster::Entry e = roster::At(i);
        wchar_t p[MAX_PATH * 2];
        if (!roster::Runs(e) || e.m->kind == N3MOD_KIND_CORE || module_table::OnCoreLog(*e.files) || !roster::Find(e.files->log, ownDir, p, MAX_PATH * 2) || !roster::FileThere(p)) continue;
        bool twice = false;
        for (const OurLog& l : out) twice = twice || !_wcsicmp(l.path.c_str(), p);
        if (!twice) out.push_back({p, e.m->name, (int)e.m->log_lines});
    }
    return out;
}
// The maxN logs written last, of the modules that did not ask for a number of lines (the others have a part of their own).
inline std::vector<Found> Scan(size_t maxN, const wchar_t* ownDir) {
    std::vector<Found> all;
    for (const OurLog& l : OurLogs(ownDir)) {
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (l.asked || !GetFileAttributesExW(l.path.c_str(), GetFileExInfoStandard, &fa)) continue;
        all.push_back({l.path, roster::NameOf(l.path.c_str()), ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime, l.mod});
    }
    return PickNewest(all, maxN);
}

}  // namespace side_logs
