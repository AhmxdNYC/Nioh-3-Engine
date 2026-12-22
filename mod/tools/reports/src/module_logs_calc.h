// module_logs_calc.h - which files of a loaded module a report may read. Each module keeps its files beside its DLL and names them
// after it: Nioh3Weather.dll -> Nioh3Weather.log, Nioh3Weather.skipped.txt. A few write to the engine root, so that is asked too.
// Of a module that is not ours: nothing, only its name and version are reported.
// Pure. Test: tools/reports/tests/reports_core_test.cpp.
#pragma once
#include <cwchar>
#include <string>
#include <vector>

namespace module_logs {

inline std::wstring BaseOf(const std::wstring& file) {  // "Nioh3Weather.dll" -> "Nioh3Weather"
    const size_t dot = file.find_last_of(L'.');
    return dot == std::wstring::npos ? file : file.substr(0, dot);
}
inline bool Same(const std::wstring& a, const wchar_t* b) { return _wcsicmp(a.c_str(), b) == 0; }

// Core and the loader share the loader's log.
inline std::wstring LogName(const std::wstring& base) { return (Same(base, L"Core") ? std::wstring(L"Nioh3Engine") : base) + L".log"; }

// Full paths to ask, in order (folders with a trailing backslash). The one written last wins; a tie goes to the first.
inline std::vector<std::wstring> LogPaths(bool ours, const std::wstring& base, const std::wstring& folder, const std::wstring& root) {
    if (!ours) return {};
    std::vector<std::wstring> out{folder + LogName(base)};
    if (!Same(folder, root.c_str())) out.push_back(root + LogName(base));
    return out;
}

// The newest lines of every module share one budget: as many lines each (at most maxLines) as fit, so no module is left out because
// another one is chatty. size[i][k] = bytes of module i's k-th newest line.
inline int LinesEach(const std::vector<std::vector<size_t>>& size, int maxLines, size_t budget) {
    size_t sum = 0;
    for (int n = 0; n < maxLines; ++n) {
        for (const auto& m : size)
            if ((size_t)n < m.size()) sum += m[(size_t)n];
        if (sum > budget) return n;
    }
    return maxLines;
}

}  // namespace module_logs
