// fake_modules.h - Core's "modules" table for the report tests, which run without Core: every DLL given here is one of ours.
#pragma once
#include <deque>
#include <string>
#include "../src/module_table.h"

namespace fake_modules {
struct Row { std::wstring folder, dll; N3ModuleInfo m; };
inline std::deque<Row> g_rows;
inline int32_t Count() { return (int32_t)g_rows.size(); }
inline const N3ModuleInfo* Get(int32_t i, uint32_t need) { return i >= 0 && i < Count() && need <= sizeof(N3ModuleInfo) ? &g_rows[(size_t)i].m : nullptr; }
inline const N3ModulesApi g_api = {N3_SVC_HDR(N3ModulesApi, N3_MODULES_VERSION), Count, Get};

inline void Add(const std::wstring& path, uint32_t flags = N3MOD_F_OURS) {
    const size_t cut = path.find_last_of(L'\\') + 1;
    g_rows.push_back({path.substr(0, cut), path.substr(cut), {}});
    Row& r = g_rows.back();
    r.m.size = sizeof r.m;
    r.m.kind = N3MOD_KIND_MOD;
    r.m.flags = flags;
    r.m.name = r.m.version = r.m.file = "";
    r.m.ini = r.m.log = r.m.report_file = L"";
    r.m.folder = r.folder.c_str();
    r.m.dll = r.dll.c_str();
    module_table::g_forTest = &g_api;
}
// A whole row, as Core fills it from a manifest: ini and log beside the DLL ("" = none).
struct Named { std::wstring ini, log; std::string name, version; };
inline std::deque<Named> g_named;
inline N3ModuleInfo& AddMod(const std::wstring& path, uint32_t flags, const char* name, const wchar_t* ini, const wchar_t* log,
                            int32_t state = N3MOD_LOADED, const char* version = "1.0") {
    Add(path, flags);
    Row& r = g_rows.back();
    g_named.push_back({*ini ? r.folder + ini : L"", *log ? r.folder + log : L"", name, version});
    const Named& n = g_named.back();
    r.m.ini = n.ini.c_str();
    r.m.log = n.log.c_str();
    r.m.name = n.name.c_str();
    r.m.version = n.version.c_str();
    r.m.state = state;
    return r.m;
}
// N3_TEST_OURS = paths below root, ';' between them (report_fixture.py); "path|log" when the manifest names the log
inline void AddFromEnv(const std::wstring& root) {
    wchar_t b[8192];
    const DWORD n = GetEnvironmentVariableW(L"N3_TEST_OURS", b, 8192);
    std::wstring all(b, n < 8192 ? n : 0);
    for (size_t a = 0; a < all.size();) {
        const size_t e = all.find(L';', a);
        std::wstring one = all.substr(a, e == std::wstring::npos ? e : e - a), log;
        if (const size_t bar = one.find(L'|'); bar != std::wstring::npos) log = one.substr(bar + 1), one.resize(bar);
        const std::wstring stem = one.substr(one.find_last_of(L'\\') + 1, one.size() - 5 - one.find_last_of(L'\\'));
        std::string name;
        for (wchar_t c : _wcsnicmp(stem.c_str(), L"Nioh3", 5) ? stem : stem.substr(5)) name += (char)c;
        N3ModuleInfo& m = AddMod(root + one, N3MOD_F_OURS | N3MOD_F_MANIFEST, name.c_str(), L"", (stem + L".log").c_str(),
                                 GetModuleHandleW((stem + L".dll").c_str()) ? N3MOD_LOADED : N3MOD_OFF);
        if (!log.empty()) m.log = (g_named.back().log = root + log).c_str();
        if (name == "Core") m.kind = N3MOD_KIND_CORE, m.state = N3MOD_LOADED;
        if (name == "PlayerLog") {  // this tool writes to the game folder
            g_named.back().log = root + L"Nioh3PlayerLog.log";
            g_named.back().ini = root + L"Nioh3PlayerLog.txt";
            m.log = g_named.back().log.c_str();
            m.report_file = g_named.back().ini.c_str();
            m.ini = L"";
        }
        if (e == std::wstring::npos) break;
        a = e + 1;
    }
}
}  // namespace fake_modules
