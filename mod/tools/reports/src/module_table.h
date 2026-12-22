// module_table.h - which modules are ours, asked from Core's "modules" table (shared/abi/modules_abi.h): the loader decides it, a report
// has no list of names. No Core, or an older one without the table: nothing is ours, so a report has names and versions only.
// Background threads and the Report box only, never the crash path itself.
#pragma once
#include <windows.h>
#include <cwchar>
#include <string>
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/abi/modules_abi.h"

namespace module_table {

inline const N3ModulesApi* g_forTest = nullptr;  // tests: this table instead of Core's

inline const N3ModulesApi* Api() {
    if (g_forTest) return g_forTest;
    const HMODULE core = GetModuleHandleW(L"Core.dll");
    const auto get = core ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(core, "Nioh3Core_GetApi")) : nullptr;
    return get ? static_cast<const N3ModulesApi*>(N3SvcGet(get(NIOH3_CORE_API_VERSION), N3_MODULES_SVC, 1)) : nullptr;
}

template <class F>
bool AnyOfOurs(F&& is) {
    const N3ModulesApi* t = Api();
    for (int32_t i = 0, n = t ? t->count() : 0; i < n; ++i) {
        const N3ModuleInfo* m = t->get(i, sizeof *m);
        if (N3ModMayRead(m) && is(*m)) return true;
    }
    return false;
}

inline std::wstring LongPath(const std::wstring& p) {  // the loader may have used the short (8.3) path
    wchar_t b[MAX_PATH * 2];
    const DWORD n = GetLongPathNameW(p.c_str(), b, MAX_PATH * 2);
    return n && n < MAX_PATH * 2 ? std::wstring(b, n) : p;
}

// The row of the DLL "folder + file", null = not one of our modules. folder ends in a backslash.
inline const N3ModuleInfo* RowOf(const std::wstring& folder, const std::wstring& file) {
    const N3ModuleInfo* row = nullptr;
    AnyOfOurs([&](const N3ModuleInfo& m) {
        if (_wcsicmp(m.dll, file.c_str()) || _wcsicmp(LongPath(std::wstring(m.folder) + m.dll).c_str(), LongPath(folder + file).c_str())) return false;
        row = &m;
        return true;
    });
    return row;
}
inline bool Ours(const std::wstring& folder, const std::wstring& file) { return RowOf(folder, file) != nullptr; }

// This module has no log file of its own: it writes into Core's, tagged with its name (Log=Nioh3Engine.log in its manifest).
inline bool OnCoreLog(const N3ModuleInfo& m) {
    return m.kind != N3MOD_KIND_CORE && m.log[0] &&
           AnyOfOurs([&](const N3ModuleInfo& c) { return c.kind == N3MOD_KIND_CORE && !_wcsicmp(c.log, m.log); });
}

// "Nioh3Weather.skipped.txt": a note named after one of our DLLs
inline bool OurSkipFile(const std::wstring& name) {
    static const std::wstring tail = L".skipped.txt";
    if (name.size() <= tail.size() || _wcsicmp(name.c_str() + name.size() - tail.size(), tail.c_str())) return false;
    const size_t stem = name.size() - tail.size();
    return AnyOfOurs([&](const N3ModuleInfo& m) {
        const wchar_t* dot = wcsrchr(m.dll, L'.');
        return dot && (size_t)(dot - m.dll) == stem && !_wcsnicmp(m.dll, name.c_str(), stem);
    });
}

}  // namespace module_table
