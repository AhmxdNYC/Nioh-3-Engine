// install_check_calc.h - GH #298: a 2.0 EngineFix running WITHOUT the layout-2 loader. Pure logic (tests/install_check_test.cpp);
// dllmain.cpp gathers the facts (file / folder checks, loaded modules) and shows the notice.
//
// Old 1.x updaters read the schema-1 manifest, which can only carry the four root .asi files (Nioh3EngineFix / Training /
// BossRematch / CamKiProbe). Such an install runs 2.0 code with no Nioh3Engine.asi and no Mods\ folder: the Frame / Style / DPS
// meters, Enemy AI, Boss Insert, Tokoyami watch and every Performance\ module never load, silently.
//
// Fires ONLY when all of these hold (any one false = a layout-2 install, or one we can't judge: stay quiet):
//   - this EngineFix file is a .asi (layout 2 ships it as Performance\EngineFix\Nioh3EngineFix.dll, loaded by Nioh3Engine.asi),
//   - no Nioh3Engine.asi in the game folder or the ASI loader's other folders (scripts\, plugins\, update\),
//   - no module named Nioh3Engine.asi is loaded,
//   - no Mods\ folder in the game folder.
#pragma once
#include <cwchar>
#include <string>

namespace installcheck {

struct Facts {
    bool selfAsi = false;        // GetModuleFileName(self) ends in .asi
    bool loaderFile = false;     // Nioh3Engine.asi exists in <game>, <game>\scripts, \plugins or \update
    bool loaderLoaded = false;   // GetModuleHandle(L"Nioh3Engine.asi") != null
    bool modsDir = false;        // <game>\Mods is a folder
};

inline bool Incomplete(const Facts& f) { return f.selfAsi && !f.loaderFile && !f.loaderLoaded && !f.modsDir; }

inline bool EndsWithI(const std::wstring& s, const wchar_t* tail) {
    const size_t n = wcslen(tail);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i) {
        wchar_t a = s[s.size() - n + i], b = tail[i];
        if (a >= L'A' && a <= L'Z') a = (wchar_t)(a - L'A' + L'a');
        if (b >= L'A' && b <= L'Z') b = (wchar_t)(b - L'A' + L'a');
        if (a != b) return false;
    }
    return true;
}
// "C:\Games\Nioh3\Nioh3.exe" -> "C:\Games\Nioh3\" (with the separator); no separator -> ""
inline std::wstring DirOf(const std::wstring& path) {
    const size_t k = path.find_last_of(L"\\/");
    return k == std::wstring::npos ? std::wstring() : path.substr(0, k + 1);
}
// Where an ASI loader (Ultimate ASI Loader) picks up .asi files; Nioh3Engine.asi in any of them counts as the loader present.
constexpr int kLoaderDirs = 4;
inline std::wstring LoaderCandidate(const std::wstring& gameDir, int i) {
    static const wchar_t* const sub[kLoaderDirs] = {L"", L"scripts\\", L"plugins\\", L"update\\"};
    return gameDir + (i >= 0 && i < kLoaderDirs ? sub[i] : L"") + L"Nioh3Engine.asi";
}

// The facts from probes: fileExists(path) / dirExists(path) / loaderLoaded(). selfPath = this module's file, exePath = Nioh3.exe.
template <class FileFn, class DirFn>
inline Facts Gather(const std::wstring& selfPath, const std::wstring& exePath, bool loaderLoaded, FileFn fileExists, DirFn dirExists) {
    Facts f;
    f.selfAsi = EndsWithI(selfPath, L".asi");
    const std::wstring game = DirOf(exePath);
    for (int i = 0; i < kLoaderDirs && !game.empty(); ++i)
        if (fileExists(LoaderCandidate(game, i))) f.loaderFile = true;
    f.loaderLoaded = loaderLoaded;
    f.modsDir = !game.empty() && dirExists(game + L"Mods");
    if (game.empty()) f.loaderFile = true;  // no game folder: can't judge -> never fire
    return f;
}

// The in-game notice (osd::ShowNotice: first line orange, second white) and the one log line.
constexpr const char* kNotice1 = "Mod install incomplete: meters and most mods can't load.";
constexpr const char* kNotice2 = "Run Nioh3-Setup.exe or use Mod Forge to reinstall.";
constexpr const char* kLogLine =
    "INSTALL: incomplete - Nioh3EngineFix runs as a root .asi with no Nioh3Engine.asi loader and no Mods\\ folder (an old 1.x "
    "updater install, GH #298): the Frame / Style / DPS meters and most mods can't load. Notice: \"Mod install incomplete: meters "
    "and most mods can't load. Run Nioh3-Setup.exe or use Mod Forge to reinstall.\"";

// The report header value ("install:   ..."): one short phrase, so the reports can be grepped for it.
inline const char* ReportValue(const Facts& f) {
    if (Incomplete(f)) return "INCOMPLETE (root .asi, no Nioh3Engine.asi loader, no Mods\\ folder; GH #298)";
    if (!f.selfAsi) return "layout 2 (EngineFix .dll)";
    return f.loaderFile || f.loaderLoaded ? "root .asi EngineFix with Nioh3Engine.asi present" : "root .asi EngineFix, Mods\\ folder present";
}

}  // namespace installcheck
