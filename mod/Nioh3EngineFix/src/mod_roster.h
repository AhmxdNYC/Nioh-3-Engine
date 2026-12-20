// mod_roster.h - our shipped mods, one row each (rewrite M3 step 6, I-F9). The crash path reads every per-mod list from
// here: crashblame's "ours" names, crashreport's sha list / settings sections / state probes, crashupload's mods[] versions,
// settings capture and log tails. Positions that are wire or text order (report sections, record tails, "last" sources)
// are columns, so each output keeps its exact order. Header-only (offline test exes need no new source).
#pragma once
#include <windows.h>
#include <cstring>
#include <cwchar>
#include "../../shared/n3modules.h"  // N3ModW: module .dll first, then the layout-1 root .asi

namespace mod_roster {

enum class VerExport { None, Self, CtxInt, CtxDotted };  // Self = EngineFix's own g_ver; Ctx*: the owner's report ctx key (verKey), no export

struct Mod {
    const char* key;            // record / report name: "EngineFix", "BossRematch", ...
    const wchar_t* asi;         // file in the game folder
    const char* asiA;           // same, narrow (crashblame compares module names as UTF-8)
    const wchar_t* ini;         // settings file (nullptr: none)
    const char* settingsTitle;  // crashreport section title (nullptr: not copied)
    const wchar_t* log;         // log file whose tail goes into the upload record (nullptr: none / own ring)
    const char* verKey;         // report ctx key of the version (shared/report_ctx.h; 2.0.28 layers audit: no version export)
    VerExport ver;
    int iniOrder;               // crashreport sha list + settings sections, crashupload settings capture (-1: not listed)
    int tailSlot;               // crashupload g_other[] slot = record "log" order after EngineFix (-1: not tailed)
};

// Row order = crashblame's kOurNames order and the record's tail order.
inline constexpr Mod kMods[] = {
    {"EngineFix", L"Nioh3EngineFix.asi", "Nioh3EngineFix.asi", L"Nioh3EngineFix.ini", "mod settings (Nioh3EngineFix.ini)", nullptr,
     nullptr, VerExport::Self, 0, -1},
    {"BossRematch", L"Nioh3BossRematch.asi", "Nioh3BossRematch.asi", L"Nioh3BossRematch.ini", "Boss Rematch settings (Nioh3BossRematch.ini)",
     L"Nioh3BossRematch.log", "report.br.version", VerExport::CtxDotted, 2, 0},
    {"Training", L"Nioh3Training.asi", "Nioh3Training.asi", L"Nioh3Training.ini", "Training settings (Nioh3Training.ini)",
     L"Nioh3Training.log", "report.tr.version", VerExport::CtxInt, 1, 1},
    {"CamKiProbe", L"Nioh3CamKiProbe.asi", "Nioh3CamKiProbe.asi", nullptr, nullptr, L"Nioh3CamKiProbe.log", nullptr, VerExport::None, -1, 2},
};
constexpr int kModN = sizeof kMods / sizeof kMods[0];
constexpr int kIniN = 3;   // rows with iniOrder >= 0
constexpr int kTailN = 3;  // rows with tailSlot >= 0

constexpr const Mod& EngineFix() { return kMods[0]; }
constexpr const Mod& BossRematch() { return kMods[1]; }
constexpr const Mod& Training() { return kMods[2]; }

constexpr const Mod* ByIniOrder(int i) {
    for (const Mod& m : kMods) if (m.iniOrder == i) return &m;
    return nullptr;
}
constexpr const Mod* ByTailSlot(int i) {
    for (const Mod& m : kMods) if (m.tailSlot == i) return &m;
    return nullptr;
}
// Row file name without ".asi" (layout 2 loads Mods\<Name>\<base>.dll, layout 1 the root <base>.asi; TASK #197278).
inline size_t BaseLen(const wchar_t* asi) { size_t n = wcslen(asi); return n > 4 ? n - 4 : n; }
inline size_t BaseLenA(const char* asi) { size_t n = strlen(asi); return n > 4 ? n - 4 : n; }
// This row's loaded module in either layout (nullptr: not loaded).
inline HMODULE Handle(const Mod& m) {
    wchar_t b[64];
    const size_t n = BaseLen(m.asi);
    if (n + 1 > 64) return nullptr;
    wmemcpy(b, m.asi, n); b[n] = 0;
    return N3ModW(b);
}
inline const Mod* ByAsi(const wchar_t* file) {
    if (!file) return nullptr;
    for (const Mod& m : kMods) if (_wcsicmp(file, m.asi) == 0) return &m;
    // Layout 2: <base>.dll (Mods\Training\Nioh3Training.dll, Mods\CamKi\Nioh3CamKiProbe.dll; TASK #195988, #197278).
    for (const Mod& m : kMods) {
        const size_t n = BaseLen(m.asi);
        if (_wcsnicmp(file, m.asi, n) == 0 && _wcsicmp(file + n, L".dll") == 0) return &m;
    }
    return nullptr;
}
inline bool IsOurName(const char* n) {
    if (!n) return false;
    for (const Mod& m : kMods) {
        if (_stricmp(n, m.asiA) == 0) return true;
        const size_t k = BaseLenA(m.asiA);
        if (_strnicmp(n, m.asiA, k) == 0 && _stricmp(n + k, ".dll") == 0) return true;
    }
    return false;
}

}  // namespace mod_roster
