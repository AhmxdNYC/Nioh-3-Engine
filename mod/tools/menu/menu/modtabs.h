// manifest-driven menu tabs.
// 'Mods' tab: one on/off row per mod (the 16 built-ins + manifest mods), written to [Mods] in Nioh3Engine.ini; applies at
// the next start (the loader reads it once). One more tab per Mods/<Folder>/manifest.ini that has rows: its rows read
// and write that mod's ini. Tab title = the manifest's Tab, or [MenuNames] <Name>=<title> in Nioh3Engine.ini (launcher).
// Files are read once when the menu first needs them (a handful of small files, no memory scans) and the values of a tab
// are read when the tab opens, so drawing never touches the disk.
#pragma once
#include <string>
#include <vector>
#include "../../../common/engine_paths.h"  // our own files: engine root / Mods folder in either layout
#include "../../../shared/n3manifest.h"
#include "../../../shared/n3modlist.h"
#include "../../../shared/n3requires.h"  // report #304: Requires= between mods
#include "../../../shared/n3autocfg.h"  // tabs from other people's ini/yaml
#include "modstate_calc.h"
#include "other_mods.h"                 // what is known of mods without a manifest
#include "page_data_calc.h"             // headings, tabs and pages: all from the manifests
#include "reset_rows.h"                 // reset to defaults: the manifest rows of every mod
#include "modcharts.h"                  // Auto PNG reference chart viewer for community mods

namespace modtabs {
// Which heading a mod is under, and where that one stands: page_data_calc.h, filled in from the manifests (ReadManifests).
inline pagedata::Data g_data;
constexpr int kOwnGroupsLast = 1000;  // the place of a heading that no list has
struct Tab {
    n3m::Manifest m;
    std::wstring ini;   // full path of the settings file the rows use
    std::string title;  // tab title after [MenuNames]
    // (rule #197699): a mod that is not ours and has no manifest: rows come from its own settings file
    bool autoTab = false;
    bool chartTab = false;           // auto-discovered PNG reference charts viewer sub-tab
    bool pagedSections = false;      // large config (>80 items, >=2 headers): Row 0 filters by section
    int secIdx = 0;                  // active section index when pagedSections is true
    std::vector<int> secHeaders;     // indices into items[] of each section header
    std::vector<int> visMap;         // visible row -> items[] index (-1 for Row 0 section stepper)
    std::vector<std::wstring> chartPaths;
    std::vector<std::string> chartLabels;
    int chartIdx = 0;                // active PNG chart index when chartTab is true
    std::string subTitle;            // short sub-tab title when a mod has 2+ sub-tabs (e.g. "Options", "SkillConfig", "Charts")
    int groupRank = kOwnGroupsLast;
    std::string group;               // group label: the manifest's Category, or the player's own Mod Forge pack
    int order = n3m::kPageOrder;     // its place under that heading (Type=page without Key=)
    std::string file;                // that file's name (ini or yaml), for the parser and the notes
    std::string module;              // launcher list name ("Nioh3SkillMod.asi", "plugins/X.dll") for its nickname
    std::string loadNote;            // report #304 UX: "Not loaded: ..." when this mod (or a mod it Requires=) is not running
    std::vector<n3ac::Item> items;   // parsed rows, refreshed every time the tab opens
};
struct ModEntry {
    std::string name;      // [Mods] key in Nioh3Engine.ini (or stem for discovered 3rd-party plugins)
    std::string disp;      // human-friendly display name
    std::string desc;      // plain-English 1-line subtitle from manifest Description=
    std::string ver;       // optional version
    std::string group;     // the Category of its manifest; GroupOf has the header the Mods page shows
    std::string card;      // Card= of its manifest: shown as one mod with the others of that card
    std::string icon;      // optional manifest Icon= token
    int groupRank = kOwnGroupsLast;
    std::wstring extPath;  // non-empty = discovered 3rd-party binary (toggled via .shrine-off rename, matching Mod Forge)
};
inline std::vector<Tab> g_tabs;           // user-facing mod settings sub-pages (community first, then manifest mods)
inline std::vector<ModEntry> g_mods;      // Mods page enable/disable rows (grouped by category, internal helpers hidden)
inline std::vector<std::string> g_names;  // parallel key list (matches g_mods)
// 2.0.28 audit #8: every manifest's [Hotkey] blocks (built-in modules too), for the Hotkeys page. Built-ins in load order
// (shared/n3modlist.h), then the others by folder. title = the manifest's Tab (the Hotkeys page group), ini = its settings file.
struct HotkeyMod { std::string name, title, iniName; std::wstring ini, dllStem; std::vector<n3m::Hotkey> keys; };
inline std::vector<HotkeyMod> g_hotkeyMods;
inline std::vector<std::string> g_disp;   // parallel display list
inline std::vector<std::string> g_vers;   // parallel version list
inline std::vector<int> g_on;             // [Mods] value per g_mods, read when the Mods tab opens
inline std::vector<int> g_vals;           // values of the open mod settings sub-page
inline std::vector<std::string> g_texts;  // the same for its text and copy rows ("" for the others)
inline std::vector<n3req::Dep> g_deps;    // report #304: Requires= of every manifest + n3requires.h (read with the manifests)
inline std::vector<std::string> g_needOff;  // per g_names: a Requires= target set off in [Mods] ("" = none)
struct Fact { std::string name, dll; bool liveToggle = false, here = false; };  // here: its DLL file is installed
inline std::vector<Fact> g_facts;         // every mod's DLL file name and manifest switches (Load)
inline std::vector<std::string> g_offAtStart;  // lower case: [Mods] names that were 0 when the game started (NoteStart)
inline bool g_loaded = false;
inline const char* Disp(int i) { return i >= 0 && i < (int)g_disp.size() ? g_disp[i].c_str() : i >= 0 && i < (int)g_names.size() ? g_names[i].c_str() : "?"; }
// The mods of i's card, in list order; {} = it has none, or it is the only one installed of it.
inline std::vector<int> CardOf(int i) {
    std::vector<int> v;
    if (i < 0 || i >= (int)g_mods.size() || g_mods[i].card.empty()) return v;
    for (int k = 0; k < (int)g_mods.size(); ++k) if (!_stricmp(g_mods[k].card.c_str(), g_mods[i].card.c_str())) v.push_back(k);
    if (v.size() < 2) v.clear();
    return v;
}
inline bool CardOn(int i) { for (int k : CardOf(i)) if (k >= (int)g_on.size() || g_on[k]) return true; return false; }
struct FeatureKey { std::string mod, group, section, key; };
inline std::vector<FeatureKey> g_features;  // every [Feature]: the heading it belongs to and where its switch is
inline const char* GroupOf(int i) { return i >= 0 && i < (int)g_mods.size() ? g_mods[i].group.c_str() : ""; }
inline const char* DescOf(int i) { return i >= 0 && i < (int)g_mods.size() ? g_mods[i].desc.c_str() : ""; }
inline const char* IconOf(int i) { return i >= 0 && i < (int)g_mods.size() ? g_mods[i].icon.c_str() : ""; }
inline std::vector<int> TabsOfMod(const std::string& modName) {
    std::vector<int> out;
    if (modName.empty()) return out;
    for (int i = 0; i < (int)g_tabs.size() && i < kModTabMax; ++i)
        if (!_stricmp(g_tabs[i].m.name.c_str(), modName.c_str())) out.push_back(i);
    return out;
}
inline const char* TabGroupName(int i) { return i >= 0 && i < (int)g_tabs.size() && !g_tabs[i].group.empty() ? g_tabs[i].group.c_str() : pagedata::kLoose; }
// INI section pages under pConfig ("Configuration by ini section"): from manifest ConfigGroups=, fallback to Menu's own 3 sections.
inline const std::vector<pagedata::Group>& CfgGroups() {
    if (!g_data.cfgGroups.empty()) return g_data.cfgGroups;
    static const std::vector<pagedata::Group> kOwn = {{"General", "General"}, {"Overlay", "On-screen overlay"}, {"Menu", "Mod menu controls"}};
    return kOwn;
}
inline int CfgGroupCount() {
    const int n = (int)CfgGroups().size();
    return n < pagedata::kCfgGroupMax ? n : pagedata::kCfgGroupMax;
}
inline const char* CfgGroupName(int g) {
    const auto& v = CfgGroups();
    return g >= 0 && g < (int)v.size() ? v[(size_t)g].name.c_str() : "";
}
inline const char* CfgGroupLabel(int g) {
    const auto& v = CfgGroups();
    return g >= 0 && g < (int)v.size() ? v[(size_t)g].tab.c_str() : "";
}
inline const pagedata::Page* PageOfRow(int row) {  // a page the manifests name (a mod's or the menu's own), by its row id
    for (const auto& p : g_data.pages) if (p.row == row && row > 0) return &p;
    return nullptr;
}
inline const pagedata::Page* PageOfKey(const std::string& key) {
    for (const auto& p : g_data.pages) if (!key.empty() && p.p.svc == key) return &p;
    return nullptr;
}
inline bool IsAutoHeader(int tab, int row) {
    if (tab < 0 || tab >= (int)g_tabs.size()) return false;
    const Tab& t = g_tabs[tab];
    if (t.chartTab) return row == 4;  // divider header before direct chart list
    if (!t.autoTab) return false;
    if (t.pagedSections) {
        if (row <= 0 || row >= (int)t.visMap.size()) return false;
        const int ii = t.visMap[row];
        return ii >= 0 && ii < (int)t.items.size() && t.items[ii].kind == n3ac::kHeader;
    }
    return row >= 0 && row < (int)t.items.size() && t.items[row].kind == n3ac::kHeader;
}
inline bool IsChartTab(int tab) { return tab >= 0 && tab < (int)g_tabs.size() && g_tabs[tab].chartTab; }
inline std::wstring ActiveChartPath(int tab) {
    if (!IsChartTab(tab)) return L"";
    const Tab& t = g_tabs[tab];
    if (t.chartPaths.empty()) return L"";
    const int ci = std::clamp(t.chartIdx, 0, (int)t.chartPaths.size() - 1);
    return t.chartPaths[ci];
}
inline bool IsAutoStepper(int tab, int row) {
    if (tab < 0 || tab >= (int)g_tabs.size()) return false;
    const Tab& t = g_tabs[tab];
    if (t.chartTab) return row >= 0 && row <= 3;
    if (t.autoTab) {
        if (t.pagedSections && row == 0) return true;
        const int ii = t.pagedSections ? (row < (int)t.visMap.size() ? t.visMap[row] : -1) : row;
        if (ii >= 0 && ii < (int)t.items.size()) {
            const auto k = t.items[ii].kind;
            return k == n3ac::kInt || k == n3ac::kFloat || k == n3ac::kEnum;
        }
    }
    return false;
}
inline char g_note[200] = "";
inline std::wstring g_dirOverride;  // tests: a fake game folder

inline std::wstring Dir() { return g_dirOverride.empty() ? reversemods::GameDir() : g_dirOverride; }
// Our own files and the Mods folder (common/engine_paths.h). Dir() stays the game folder: other mods' .asi files and plugins\.
inline std::wstring EngineDir() {
    wchar_t p[MAX_PATH * 2];
    if (!g_dirOverride.empty() || !N3P_EngineExeW(p, MAX_PATH * 2)) return Dir();
    const std::wstring s = p;
    return s.substr(0, s.find_last_of(L'\\') + 1);
}
inline std::wstring ModsDir() {
    wchar_t p[MAX_PATH * 2];
    return g_dirOverride.empty() && N3P_ModsDirW(p, MAX_PATH * 2) ? std::wstring(p) : Dir() + L"Mods\\";
}
// "Mods\X\X.dll" / "Performance\X\X.dll" / "Nioh3X.ini" (ours) -> its full path in this install
inline std::wstring OurPath(const std::wstring& rel) { return _wcsnicmp(rel.c_str(), L"Mods\\", 5) == 0 ? ModsDir() + rel.substr(5) : EngineDir() + rel; }
inline std::wstring EngineIni() { return EngineDir() + L"Nioh3Engine.ini"; }
// Folder and file names between Windows and the manifest text (UTF-8), as the loader has them: any language works.
inline std::wstring W(const std::string& s) {
    for (const UINT cp : {(UINT)CP_UTF8, (UINT)CP_ACP}) {  // a manifest saved in the PC's own code page is not valid UTF-8
        const DWORD f = cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0;
        const int n = MultiByteToWideChar(cp, f, s.c_str(), (int)s.size(), nullptr, 0);
        if (n <= 0) continue;
        std::wstring w((size_t)n, L'\0');
        MultiByteToWideChar(cp, f, s.c_str(), (int)s.size(), &w[0], n);
        return w;
    }
    return std::wstring();
}
inline std::string N(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? (size_t)n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
// Once, while the game starts: a mod that only starts with the game runs as its switch was then, whatever it says now.
inline void NoteStart() {
    std::vector<wchar_t> b(32768);
    const DWORD n = GetPrivateProfileSectionW(L"Mods", b.data(), (DWORD)b.size(), EngineIni().c_str());
    g_offAtStart.clear();
    for (const wchar_t* p = b.data(); n && *p; p += wcslen(p) + 1)
        if (const wchar_t* eq = wcschr(p, L'='))
            if (eq[1] && _wtoi(eq + 1) == 0) g_offAtStart.push_back(n3m::Lower(n3m::Trim(N(std::wstring(p, eq)))));
}
inline std::string Ascii(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c >= ' ' && c < 127) o.push_back((char)c);
        else if (c >= 0xC0 && !o.empty() && o.back() != ' ') o.push_back(' ');
    }
    return n3m::Trim(o);
}
inline bool ReadSmall(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    char buf[n3m::kMaxText + 1];
    DWORD got = 0;
    const BOOL ok = ReadFile(f, buf, sizeof buf, &got, nullptr);
    CloseHandle(f);
    if (!ok) return false;
    out.assign(buf, got);
    return true;
}
// Launcher nickname (shrine-names.json) or custom pack assignment (.shrine-packs.json, key = launcher module name). "" = none.
inline std::string LookupJsonMap(const std::wstring& file, const std::string& module) {
    std::string j;
    if (module.empty() || !ReadSmall(EngineDir() + file, j)) return "";
    auto str = [&](size_t& i, std::string& out) {
        out.clear();
        if (i >= j.size() || j[i] != '"') return false;
        for (++i; i < j.size(); ++i) {
            if (j[i] == '\\' && i + 1 < j.size()) { out.push_back(j[++i] == 'n' ? ' ' : j[i]); continue; }
            if (j[i] == '"') { ++i; return true; }
            out.push_back(j[i]);
        }
        return false;
    };
    for (size_t i = 0; i < j.size(); ++i) {
        if (j[i] != '"') continue;
        std::string k, v;
        if (!str(i, k)) return "";
        while (i < j.size() && (j[i] == ' ' || j[i] == ':' || j[i] == '\t' || j[i] == '\r' || j[i] == '\n')) ++i;
        if (!str(i, v)) return "";
        if (n3m::Lower(k) == n3m::Lower(module)) return n3m::Trim(v);
        --i;
    }
    return "";
}
inline std::string Nickname(const std::string& module) { return LookupJsonMap(L"shrine-names.json", module); }
inline std::string CustomPackOf(const std::string& module) { return Ascii(LookupJsonMap(L".shrine-packs.json", module)).substr(0, 24); }
inline std::string Title(const n3m::Manifest& m, const std::string& module = "") {
    if (!module.empty()) {
        std::string nick = Nickname(module);
        std::string a;
        for (unsigned char c : nick) if (c >= ' ' && c < 127) a.push_back((char)c);
        if (a.size() > 24) a.resize(24);
        if (!a.empty()) return a;
    }
    wchar_t b[64] = {};
    GetPrivateProfileStringW(L"MenuNames", W(m.name).c_str(), L"", b, 64, EngineIni().c_str());
    std::string t = n3m::Trim(N(b));
    if (t.size() > 24) t.resize(24);
    return t.empty() ? m.tab : t;
}
// ---- automatic tabs for other people's mods (no manifest, their files untouched) ----
inline bool ReadAll(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart > 256 * 1024) { CloseHandle(f); return false; }
    out.resize((size_t)sz.QuadPart);
    DWORD got = 0;
    const BOOL ok = out.empty() || ReadFile(f, &out[0], (DWORD)out.size(), &got, nullptr);
    CloseHandle(f);
    if (!ok) return false;
    out.resize(got);
    return true;
}
// Whole-file replace through a temp file in the same folder: a crash mid-write never leaves their file half written.
inline bool WriteAll(const std::wstring& path, const std::string& text) {
    const std::wstring tmp = path + L".n3tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    const BOOL ok = text.empty() || WriteFile(f, text.data(), (DWORD)text.size(), &put, nullptr);
    FlushFileBuffers(f);
    CloseHandle(f);
    if (!ok || put != (DWORD)text.size() || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}
inline std::string StemOf(const std::wstring& file) {
    const size_t dot = file.rfind(L'.');
    return N(dot == std::wstring::npos ? file : file.substr(0, dot));
}
inline bool IsOurStem(const std::string& stem) {
    const std::string l = n3m::Lower(stem);
    // the retired ones too: an old copy that was left behind (install_mod.py RETIRED) is no mod of somebody else's
    for (const auto& f : othermods::All().old) if (n3m::Lower(f) == l) return true;
    for (auto& m : kMods) {
        const std::wstring rel = m.rel;
        const size_t bs = rel.rfind(L'\\');
        if (n3m::Lower(StemOf(bs == std::wstring::npos ? rel : rel.substr(bs + 1))) == l) return true;
    }
    return false;
}
inline bool HasExt(const std::wstring& name, const wchar_t* ext) {
    const size_t n = wcslen(ext);
    return name.size() > n && _wcsicmp(name.c_str() + name.size() - n, ext) == 0;
}
inline bool IsSettingsName(const std::wstring& name) {
    if (!(HasExt(name, L".ini") || HasExt(name, L".yaml") || HasExt(name, L".yml"))) return false;
    const std::string l = n3m::Lower(N(name));
    return l.find("default") == std::string::npos && l != "nioh3engine.ini" && l != "manifest.ini" && l.find("loadout") == std::string::npos;
}
inline std::string HumanizeChartName(const std::wstring& filename) {
    std::string s = StemOf(filename);
    // Strip leading version prefix like "v1.9_" or "v2.0.1-"
    if (s.size() > 3 && (s[0] == 'v' || s[0] == 'V') && std::isdigit((unsigned char)s[1])) {
        size_t p = 1;
        while (p < s.size() && (std::isdigit((unsigned char)s[p]) || s[p] == '.')) ++p;
        if (p < s.size() && (s[p] == '_' || s[p] == '-' || s[p] == ' ')) s = s.substr(p + 1);
    }
    for (char& c : s) if (c == '_' || c == '-') c = ' ';
    s = Ascii(s);
    if (s.size() > 32) s.resize(32);
    return s.empty() ? "Chart" : s;
}
inline std::string HumanizeConfigSubTab(const std::wstring& filename, bool isPrimary) {
    if (isPrimary) return "Options";
    std::string s = StemOf(filename);
    // Strip trailing "_v1.9" or "-v2.0" version suffix
    const size_t uv = s.rfind("_v");
    if (uv != std::string::npos && uv + 2 < s.size() && std::isdigit((unsigned char)s[uv + 2])) s.resize(uv);
    for (char& c : s) if (c == '_' || c == '-') c = ' ';
    s = Ascii(s);
    if (s.size() > 20) s.resize(20);
    return s.empty() ? "Config" : s;
}
// Discovers ALL settings files (primary first, then secondary configs) and ALL .png charts for a community mod.
inline void FindModAssets(const std::wstring& dir, const std::string& stem, const std::wstring& ownFolder,
                          std::vector<std::wstring>& configs, std::vector<std::wstring>& pngs) {
    configs.clear();
    pngs.clear();
    const std::wstring ws = W(stem);
    const std::string ms = n3m::Lower(stem);
    auto addUnique = [](std::vector<std::wstring>& vec, const std::wstring& p) {
        for (const auto& e : vec) if (_wcsicmp(e.c_str(), p.c_str()) == 0) return;
        vec.push_back(p);
    };
    if (GetFileAttributesW((dir + ws + L".ini").c_str()) != INVALID_FILE_ATTRIBUTES)
        addUnique(configs, dir + ws + L".ini");
    std::vector<std::wstring> related, extras;
    for (const std::wstring& sub : {dir + ws + L"\\", ownFolder}) {
        if (sub.empty()) continue;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((sub + L"*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (IsSettingsName(fd.cFileName)) {
                const std::string fs = n3m::Lower(StemOf(fd.cFileName));
                if (fs.size() >= 4 && (ms.find(fs) != std::string::npos || fs.find(ms) != std::string::npos))
                    addUnique(related, sub + fd.cFileName);
                else
                    addUnique(extras, sub + fd.cFileName);
            } else if (HasExt(fd.cFileName, L".png")) {
                addUnique(pngs, sub + fd.cFileName);
            }
        } while (FindNextFileW(h, &fd) && (related.size() + extras.size() < 32));
        FindClose(h);
    }
    auto sortCI = [](std::vector<std::wstring>& v) {
        std::sort(v.begin(), v.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    };
    sortCI(related);
    sortCI(extras);
    sortCI(pngs);
    // Prefer Samurai charts before Ninja when both exist, else alphabetical
    std::stable_sort(pngs.begin(), pngs.end(), [](const std::wstring& a, const std::wstring& b) {
        const bool sa = n3m::Lower(N(a)).find("samurai") != std::string::npos;
        const bool sb = n3m::Lower(N(b)).find("samurai") != std::string::npos;
        return sa && !sb;
    });
    for (const auto& p : related) addUnique(configs, p);
    for (const auto& p : extras) addUnique(configs, p);
}
inline std::string SectionCleanName(const std::string& label) {
    std::string s = Ascii(label);
    if (s.rfind("-- ", 0) == 0) s = s.substr(3);
    if (s.size() >= 3 && s.compare(s.size() - 3, 3, " --") == 0) s.resize(s.size() - 3);
    return n3m::Trim(s);
}
inline void RowsFromItems(Tab& t) {
    t.m.rows.clear();
    t.secHeaders.clear();
    t.visMap.clear();
    t.pagedSections = false;
    for (int i = 0; i < (int)t.items.size(); ++i) {
        if (t.items[i].kind == n3ac::kHeader) t.secHeaders.push_back(i);
    }
    if (t.items.size() > 105 && t.secHeaders.size() >= 2) {
        t.pagedSections = true;
        t.secIdx = std::clamp(t.secIdx, 0, (int)t.secHeaders.size() - 1);
        n3m::Row sel;
        sel.label = "Section";
        sel.help = "Left / Right to switch weapon or section in " + t.file + ".";
        t.m.rows.push_back(sel);
        t.visMap.push_back(-1);
        const int start = t.secHeaders[t.secIdx] + 1;
        const int end = (t.secIdx + 1 < (int)t.secHeaders.size()) ? t.secHeaders[t.secIdx + 1] : (int)t.items.size();
        for (int i = start; i < end && (int)t.m.rows.size() < kModItemMax; ++i) {
            const auto& it = t.items[i];
            n3m::Row r;
            r.label = Ascii(it.label);
            r.section = it.group;
            r.key = it.key;
            std::string help = Ascii(it.help);
            if (it.kind != n3ac::kHeader && !n3ac::Editable(it)) help = help.empty() ? "Read only here (text)." : "Read only here (text). " + help;
            r.help = !help.empty() ? help : Ascii(it.group.empty() ? it.key : it.group + "." + it.key);
            if (it.kind == n3ac::kHeader) r.help = Ascii(it.help);
            t.m.rows.push_back(r);
            t.visMap.push_back(i);
        }
        return;
    }
    for (int i = 0; i < (int)t.items.size() && (int)t.m.rows.size() < kModItemMax; ++i) {
        const auto& it = t.items[i];
        n3m::Row r;
        r.label = Ascii(it.label);
        r.section = it.group;
        r.key = it.key;
        std::string help = Ascii(it.help);
        if (it.kind != n3ac::kHeader && !n3ac::Editable(it)) help = help.empty() ? "Read only here (text)." : "Read only here (text). " + help;
        r.help = !help.empty() ? help : Ascii(it.group.empty() ? it.key : it.group + "." + it.key);
        if (it.kind == n3ac::kHeader) r.help = Ascii(it.help);
        t.m.rows.push_back(r);
        t.visMap.push_back(i);
    }
}
inline void RowsFromCharts(Tab& t) {
    t.m.rows.clear();
    t.chartIdx = t.chartPaths.empty() ? 0 : std::clamp(t.chartIdx, 0, (int)t.chartPaths.size() - 1);
    auto add = [&](const std::string& label, const std::string& help) {
        n3m::Row r;
        r.label = label;
        r.help = help;
        t.m.rows.push_back(r);
    };
    add("Chart", "Left / Right to cycle reference chart images in this mod's folder.");
    add("Zoom", "Fit keeps the full chart visible; 100%-150% zooms in (use Scroll Y to pan).");
    add("Scroll Y", "Vertical pan when zoomed larger than the screen height.");
    add("Placement", "Beside Menu keeps the menu uncovered; Center Large maximizes chart size.");
    add("Reference Charts", "");
    for (size_t i = 0; i < t.chartLabels.size() && (int)t.m.rows.size() < kModItemMax; ++i)
        add(t.chartLabels[i], "Press A / click to view " + t.chartLabels[i] + ".");
}
inline void AddAuto(const std::wstring& dir, const std::wstring& rel, const std::string& module, const std::wstring& ownFolder) {
    if ((int)g_tabs.size() >= kModTabMax) return;
    const size_t bs = rel.rfind(L'\\');
    const std::wstring file = bs == std::wstring::npos ? rel : rel.substr(bs + 1);
    const std::wstring head = bs == std::wstring::npos ? L"" : rel.substr(0, bs + 1);
    const bool inMods = _wcsnicmp(head.c_str(), L"Mods\\", 5) == 0;
    const std::wstring modDir = inMods ? OurPath(head) : dir + head;
    // shown path: "Mods\\X\\X.ini" wherever the Mods folder is
    auto shown = [&](const std::wstring& p) { return N(inMods ? L"Mods\\" + p.substr(ModsDir().size()) : p.substr(dir.size())); };
    const std::string stem = StemOf(file);
    std::vector<std::wstring> configs, pngs;
    FindModAssets(modDir, stem, ownFolder, configs, pngs);
    if (configs.empty() && pngs.empty()) {
        MLOG("mod tabs: %s has no settings file (ini/yaml) or charts (png), no tab", module.c_str());
        return;
    }

    std::vector<Tab> built;
    n3m::Manifest baseM;
    baseM.name = stem;
    baseM.tab = stem.size() > 24 ? stem.substr(0, 24) : stem;
    const std::string baseTitle = Title(baseM, module);
    const std::string cpack = CustomPackOf(module);

    for (size_t ci = 0; ci < configs.size() && built.size() < 6; ++ci) {
        const std::wstring& cfg = configs[ci];
        std::string text;
        if (!ReadAll(cfg, text)) continue;
        const size_t cs = cfg.rfind(L'\\');
        const std::string fname = N(cfg.substr(cs + 1));
        auto parsed = n3ac::Parse(text, fname);
        int edit = 0, heads = 0;
        for (const auto& it : parsed) {
            if (it.kind == n3ac::kHeader) ++heads;
            else edit += n3ac::Editable(it);
        }
        if (edit == 0) continue;
        // Secondary configs (after the primary settings file) must be substantial multi-section configs (e.g. SkillConfig_v1.9.yaml),
        // skipping tiny unrelated/internal YAML/INI files like Other.yaml.
        if (!built.empty() && (heads < 2 || edit < 4)) continue;
        Tab t;
        t.autoTab = true;
        t.ini = cfg;
        t.file = fname;
        t.module = module;
        t.m.name = stem;
        t.m.tab = baseM.tab;
        t.m.ini = shown(cfg);
        t.items = std::move(parsed);
        RowsFromItems(t);
        t.subTitle = HumanizeConfigSubTab(cfg.substr(cs + 1), built.empty());
        t.title = baseTitle;
        built.push_back(std::move(t));
    }

    if (!pngs.empty()) {
        Tab ct;
        ct.chartTab = true;
        ct.module = module;
        ct.m.name = stem;
        ct.m.tab = "Charts";
        ct.m.ini = shown(pngs[0]);
        ct.subTitle = "Charts";
        ct.title = "Charts";
        for (const auto& p : pngs) {
            const size_t ps = p.rfind(L'\\');
            ct.chartPaths.push_back(p);
            ct.chartLabels.push_back(HumanizeChartName(ps == std::wstring::npos ? p : p.substr(ps + 1)));
        }
        RowsFromCharts(ct);
        built.push_back(std::move(ct));
    }

    if (built.empty()) {
        MLOG("mod tabs: %s: no editable rows or charts found, no tab", module.c_str());
        return;
    }

    const bool multiSub = built.size() >= 2;
    for (auto& t : built) {
        if ((int)g_tabs.size() >= kModTabMax) break;
        t.group = !cpack.empty() ? g_data.Now(cpack) : (multiSub ? baseTitle : pagedata::kLoose);
        t.groupRank = g_data.Rank(t.group);
        if (multiSub) {
            t.title = t.subTitle;
        } else {
            t.subTitle.clear();
            t.title = t.chartTab ? (baseTitle + " Charts") : baseTitle;
            if (t.title.size() > 24) t.title.resize(24);
        }
        MLOG("mod tabs: automatic %s tab '%s' (group '%s') for %s (%d rows)",
             t.chartTab ? "charts" : "config", t.title.c_str(), t.group.c_str(), module.c_str(), (int)t.m.rows.size());
        g_tabs.push_back(std::move(t));
    }
}
// Not-ours mods: *.asi in the game folder and in the ASI loader's update\, scripts\ and plugins\ folders, plugins\*.dll
// (hosted by Nioh3Engine.asi), Mods\<Folder>\*.dll without a manifest. Parked files (.shrine-off) do not match: exact
// extensions only. GH #324: Nioh3SkillMod.asi installed in update\ (its settings in <game>\Nioh3SkillMod\) had no tab.
// Dynamically register a discovered 3rd-party plugin on the Mods page (active or parked .shrine-off; zero hardcoding).
inline void AddExtMod(const std::wstring& activePath, const std::string& module) {
    const size_t bs = activePath.rfind(L'\\');
    const std::string stem = StemOf(bs == std::wstring::npos ? activePath : activePath.substr(bs + 1));
    if (stem.empty() || IsOurStem(stem)) return;
    for (const auto& e : g_mods) if (n3m::Lower(e.name) == n3m::Lower(stem)) return;
    if ((int)g_mods.size() >= kModsOnMax) return;
    n3m::Manifest bm; bm.name = stem; bm.tab = stem;
    ModEntry e;
    e.name = stem;
    e.disp = Title(bm, module);
    const std::string cpack = CustomPackOf(module);
    e.group = !cpack.empty() ? g_data.Now(cpack) : pagedata::kLoose;
    e.groupRank = g_data.Rank(e.group);
    e.extPath = activePath;
    g_mods.push_back(std::move(e));
}
inline bool StripParked(std::wstring& fn, const wchar_t* ext) {
    static const std::wstring kOff = L".shrine-off";
    if (fn.size() <= kOff.size() || _wcsicmp(fn.c_str() + fn.size() - kOff.size(), kOff.c_str()) != 0) return false;
    std::wstring base = fn.substr(0, fn.size() - kOff.size());
    if (!HasExt(base.c_str(), ext)) return false;
    fn = std::move(base);
    return true;
}
inline void LoadAuto(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    std::vector<std::string> asiStems;  // one entry per mod even when the same .asi sits in two loader folders
    static const wchar_t* const kAsiDirs[] = {L"", L"update\\", L"scripts\\", L"plugins\\"};
    for (const wchar_t* sub : kAsiDirs) {
        for (const wchar_t* pat : {L"*.asi", L"*.asi.shrine-off"}) {
            HANDLE h = FindFirstFileW((dir + sub + pat).c_str(), &fd);
            if (h == INVALID_HANDLE_VALUE) continue;
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                std::wstring fn = fd.cFileName;
                const bool parked = StripParked(fn, L".asi");
                if (!parked && !HasExt(fn.c_str(), L".asi")) continue;
                if (IsOurStem(StemOf(fn))) continue;
                const std::string key = n3m::Lower(StemOf(fn));
                if (std::find(asiStems.begin(), asiStems.end(), key) != asiStems.end()) continue;
                asiStems.push_back(key);
                const std::string mod = !*sub ? N(fn) : N(std::wstring(sub, wcslen(sub) - 1)) + "/" + N(fn);
                AddExtMod(dir + sub + fn, mod);
                if (!parked) {
                    if (!*sub) AddAuto(dir, fn, mod, L"");
                    else AddAuto(dir, std::wstring(sub) + fn, mod, dir + W(StemOf(fn)) + L"\\");
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    HANDLE h;
    for (const wchar_t* pat : {L"plugins\\*.dll", L"plugins\\*.dll.shrine-off"}) {
        h = FindFirstFileW((dir + pat).c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::wstring fn = fd.cFileName;
            const bool parked = StripParked(fn, L".dll");
            if (!parked && !HasExt(fn.c_str(), L".dll")) continue;
            const std::string mod = "plugins/" + N(fn);
            AddExtMod(dir + L"plugins\\" + fn, mod);
            if (!parked) AddAuto(dir, std::wstring(L"plugins\\") + fn, mod, L"");
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    h = FindFirstFileW((ModsDir() + L"*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            const std::wstring folder = std::wstring(L"Mods\\") + fd.cFileName + L"\\";
            if (GetFileAttributesW((OurPath(folder) + L"manifest.ini").c_str()) != INVALID_FILE_ATTRIBUTES) continue;
            bool ours = false;
            for (auto& m : kMods) ours = ours || _wcsnicmp(m.rel, folder.c_str(), folder.size()) == 0;
            if (ours) continue;
            WIN32_FIND_DATAW d2;
            for (const wchar_t* pat : {L"*.dll", L"*.dll.shrine-off"}) {
                HANDLE h2 = FindFirstFileW((OurPath(folder) + pat).c_str(), &d2);
                if (h2 == INVALID_HANDLE_VALUE) continue;
                bool picked = false;
                do {
                    std::wstring fn = d2.cFileName;
                    const bool parked = StripParked(fn, L".dll");
                    if ((!parked && !HasExt(fn.c_str(), L".dll")) || IsOurStem(StemOf(fn))) continue;
                    const std::string mod = N(folder + fn);
                    AddExtMod(OurPath(folder) + fn, mod);
                    if (!parked) AddAuto(dir, folder + fn, mod, OurPath(folder));
                    picked = true;
                    break;
                } while (FindNextFileW(h2, &d2));
                FindClose(h2);
                if (picked) break;
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}
// Re-reads the file (the mod or a hand edit may have changed it) and rebuilds the rows.
inline bool RefreshAuto(Tab& t) {
    std::string text;
    if (!ReadAll(t.ini, text)) return false;
    t.items = n3ac::Parse(text, t.file);
    RowsFromItems(t);
    return true;
}
// Layout-2 aware manifest INI resolution (Red Flag #5):
// - IniIn=mod (default): <game>\Mods\<folder>\<Ini>
// - IniIn=root: when <Ini> belongs to a built-in module in kMods[] (e.g. Nioh3Training.ini -> Mods\Training\Nioh3Training.ini),
//   prefer the Layout-2 module folder copy if present, else fall back to <game>\<Ini> if present, else use the Layout-2 folder
//   when that module DLL is present on disk, else <game>\<Ini>.
inline std::wstring ResolveManifestIni(const std::wstring& dir, const n3m::Manifest& m) {
    // dir = Dir() (the running install, either layout), or a test's own folder
    const bool live = dir == Dir();
    auto at = [&](const std::wstring& rel) { return live ? OurPath(rel) : dir + rel; };
    if (!m.iniRoot) return at(L"Mods\\" + W(m.folder) + L"\\" + W(m.ini));
    const std::wstring rootPath = at(W(m.ini));
    const std::string iniStem = n3m::Lower(StemOf(W(m.ini)));
    for (auto& km : kMods) {
        const std::wstring rel = km.rel;
        const size_t bs = rel.rfind(L'\\');
        if (bs == std::wstring::npos) continue;
        const std::wstring file = rel.substr(bs + 1);
        if (n3m::Lower(StemOf(file)) != iniStem) continue;
        const std::wstring modPath = at(rel.substr(0, bs + 1) + W(m.ini));
        if (GetFileAttributesW(modPath.c_str()) != INVALID_FILE_ATTRIBUTES) return modPath;
        if (GetFileAttributesW(rootPath.c_str()) != INVALID_FILE_ATTRIBUTES) return rootPath;
        if (GetFileAttributesW(at(rel).c_str()) != INVALID_FILE_ATTRIBUTES) return modPath;
        return rootPath;
    }
    return dir + W(m.ini);  // another author's mod: its DLL looks next to Nioh3.exe in either layout
}
// The manifests come first and once, before any mod asks for its page; the rest (Load) waits until the menu needs it, so that a mod that
// writes its settings file at its first start has a tab too.
inline std::vector<n3m::Found> g_found;
inline std::vector<n3m::Manifest> g_all;  // these and the tools'
inline std::vector<n3m::Manifest> (*g_testManifests)() = nullptr;  // tests: the ones of the repository, for the pages and headings only
inline const n3m::Manifest* ManifestOf(const std::string& name) {
    for (const auto& m : g_all) if (!_stricmp(m.name.c_str(), name.c_str())) return &m;
    return nullptr;
}
inline bool g_read = false;
inline void PlacePages();  // page_place.h: the row ids of the pages
inline void ReadManifests() {
    g_read = true;
    std::vector<n3m::Found> found, tools;
    WIN32_FIND_DATAW fd;
    for (const wchar_t* base : {L"Mods\\Tools\\", L"Mods\\", L"Performance\\"}) {
        HANDLE h = FindFirstFileW((OurPath(base) + L"*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            std::string text, err;
            n3m::Found f;
            f.folder = N(fd.cFileName);
            if (!ReadSmall(OurPath(base) + fd.cFileName + L"\\manifest.ini", text)) continue;
            if (!n3m::Parse(text, f.m, err)) { MLOG("mod tabs: %ls%s\\manifest.ini skipped: %s", base, f.folder.c_str(), err.c_str()); continue; }
            for (const auto& ig : f.m.ignored)  // a key from a newer release: skipped, the tab stays
                MLOG("mod tabs: %ls%s\\manifest.ini: %s (ignored)", base, f.folder.c_str(), ig.c_str());
            f.m.folder = f.folder;
            f.base = N(base);
            (wcslen(base) == 11 ? tools : found).push_back(f);  // Tools: only for the pages and headings they say
        } while (FindNextFileW(h, &fd) && found.size() < 1000);
        FindClose(h);
    }
    {   // two folders with one mod name: only the one the loader takes counts (n3m::LoadOrder is the loader's own rule)
        std::vector<n3m::Known> known;
        for (auto& m : kMods) {
            const std::string rel = N(m.rel);
            known.push_back({N(m.name), rel.substr(0, rel.find_last_of('\\') + 1), GetFileAttributesW(OurPath(m.rel).c_str()) != INVALID_FILE_ATTRIBUTES});
        }
        std::vector<n3m::Found> kept;
        std::vector<bool> drop(found.size(), false);
        for (const auto& it : n3m::LoadOrder(found, known))
            if (it.found >= 0 && it.duplicate) drop[(size_t)it.found] = true;
        for (size_t i = 0; i < found.size(); ++i) {
            if (!drop[i]) kept.push_back(found[i]);
            else MLOG("mod tabs: %s%s\\manifest.ini skipped: the loader takes another folder for %s", found[i].base.c_str(), found[i].folder.c_str(), found[i].m.name.c_str());
        }
        found.swap(kept);
    }
    std::vector<n3m::Manifest>& all = g_all;
    all.clear();
    for (const auto* list : {&tools, &found}) for (const auto& f : *list) if (!f.m.internal) all.push_back(f.m);
    if (g_testManifests) for (const auto& m : g_testManifests()) if (!ManifestOf(m.name)) all.push_back(m);
    g_found.swap(found);
    g_data = pagedata::From(all);
    resetrows::SetKeeps(g_data.keeps);
    g_features.clear();
    for (const auto& m : all)
        for (const auto& f : m.features) g_features.push_back({m.name, f.category.empty() ? pagedata::GroupOfMod(g_data, m) : g_data.Now(f.category), f.section, f.key});
    PlacePages();
}
// Scans Mods/*/manifest.ini (and Performance/*/manifest.ini) the way the loader + Mod Forge do.
inline void Load() {
    g_loaded = true;
    g_tabs.clear(); g_mods.clear(); g_names.clear(); g_disp.clear(); g_vers.clear(); g_hotkeyMods.clear();
    if (!g_read) ReadManifests();
    g_read = false;  // the next Load looks again
    const std::wstring dir = Dir();
    const std::vector<n3m::Found>& found = g_found;
    g_deps = n3req::Table(found);
    g_facts.clear();
    auto there = [](const std::wstring& rel) { return GetFileAttributesW(OurPath(rel).c_str()) != INVALID_FILE_ATTRIBUTES; };
    for (auto& f : found) g_facts.push_back({f.m.name, f.m.dll, f.m.liveToggle, there(W(f.base + f.folder + "\\" + f.m.dll))});
    for (auto& m : kMods) {  // one without a readable manifest
        const std::string rel = N(m.rel);
        g_facts.push_back({N(m.name), rel.substr(rel.find_last_of("\\/") + 1), false, there(m.rel)});
    }
    std::vector<std::string> builtin;
    for (auto& m : kMods) {
        const std::string key = N(m.name);
        builtin.push_back(key);
        ModEntry e;
        const n3m::Manifest* mf = ManifestOf(key);
        e.name = key;
        e.disp = mf && !mf->display.empty() ? mf->display : key;
        if (mf) { e.desc = mf->desc; e.icon = mf->icon; }
        e.group = mf ? pagedata::GroupOfMod(g_data, *mf) : pagedata::kLoose;
        e.groupRank = g_data.Rank(e.group);
        g_mods.push_back(e);
    }
    std::vector<Tab> manifestSubTabs;
    resetrows::List resets;
    {   // [Hotkey] blocks: built-ins first in load order, then the rest in Plan (folder) order
        std::vector<std::pair<int, HotkeyMod>> hk;
        for (auto& p : n3m::Plan(found, builtin)) {
            if (p.second == n3m::kDuplicate) continue;
            const n3m::Manifest& m = found[p.first].m;
            if (m.hotkeys.empty()) continue;
            int order = (int)builtin.size() + (int)hk.size();
            for (size_t b = 0; b < builtin.size(); ++b) if (n3m::Lower(builtin[b]) == n3m::Lower(m.name)) order = (int)b;
            HotkeyMod h;
            h.name = m.name; h.title = m.tab; h.iniName = m.ini; h.ini = ResolveManifestIni(dir, m); h.keys = m.hotkeys;
            h.dllStem = W(m.dll.size() > 4 ? m.dll.substr(0, m.dll.size() - 4) : m.dll);
            hk.push_back({order, h});
        }
        for (size_t i = 1; i < hk.size(); ++i)
            for (size_t j = i; j > 0 && hk[j - 1].first > hk[j].first; --j) std::swap(hk[j], hk[j - 1]);
        for (auto& e : hk) g_hotkeyMods.push_back(std::move(e.second));
    }
    for (auto& p : n3m::Plan(found, builtin)) {
        if (p.second == n3m::kDuplicate) continue;
        const n3m::Manifest& m = found[p.first].m;
        if (m.internal) continue;
        const std::string group = pagedata::GroupOfMod(g_data, m);
        resets.push_back(resetrows::Of(m, ResolveManifestIni(dir, m), m.showsOnly, W));
        if (p.second == n3m::kLoad && (int)g_mods.size() < kModsOnMax) {
            ModEntry e;
            e.name = m.name;
            e.disp = m.display;
            e.desc = m.desc;
            e.ver = m.version;
            e.group = group;
            e.groupRank = g_data.Rank(e.group);
            e.card = m.card;
            e.icon = m.icon;
            g_mods.push_back(e);
        }
        if (p.second == n3m::kBuiltin) {
            for (auto& e : g_mods) {
                if (n3m::Lower(e.name) == n3m::Lower(m.name)) {
                    if (!m.version.empty()) e.ver = m.version;
                    if (!m.display.empty()) e.disp = m.display;
                    if (!m.desc.empty()) e.desc = m.desc;
                    if (!m.icon.empty()) e.icon = m.icon;
                    e.card = m.card;
                    e.group = group;
                    e.groupRank = g_data.Rank(e.group);
                }
            }
        }
        if (m.rows.empty() || (int)manifestSubTabs.size() >= kModTabMax) continue;
        Tab t;
        t.m = m;
        t.group = group;
        for (const n3m::Page& pg : m.pages)
            if (pg.svc.empty()) { t.order = pg.order; if (!pg.category.empty()) t.group = g_data.Now(pg.category); }
        t.groupRank = g_data.Rank(t.group);
        t.ini = ResolveManifestIni(dir, m);
        t.title = Title(m);
        manifestSubTabs.push_back(t);
    }
    resetrows::Fill(std::move(resets));
    // Collect community / auto-detected plugins + tabs before sorting g_mods so they appear cleanly on the Mods page too
    LoadAuto(dir);
    // Stable sort g_mods by category rank so Mods page groups match Mod Forge (Groups=)
    for (size_t i = 1; i < g_mods.size(); ++i) {
        ModEntry cur = g_mods[i];
        size_t j = i;
        while (j > 0 && (g_mods[j - 1].groupRank > cur.groupRank ||
               (g_mods[j - 1].groupRank == cur.groupRank && n3m::Lower(g_mods[j - 1].group) > n3m::Lower(cur.group)))) {
            g_mods[j] = g_mods[j - 1];
            --j;
        }
        g_mods[j] = cur;
    }
    for (const auto& e : g_mods) { g_names.push_back(e.name); g_disp.push_back(e.disp); g_vers.push_back(e.ver); }
    const int autoTabs = (int)g_tabs.size();
    for (auto& t : manifestSubTabs) {
        if ((int)g_tabs.size() >= kModTabMax) break;
        g_tabs.push_back(std::move(t));
    }
    for (size_t i = 1; i < g_tabs.size(); ++i) {
        Tab cur = std::move(g_tabs[i]);
        size_t j = i;
        while (j > 0 && (g_tabs[j - 1].groupRank > cur.groupRank ||
               (g_tabs[j - 1].groupRank == cur.groupRank && !(g_tabs[j - 1].autoTab || g_tabs[j - 1].chartTab) && (cur.autoTab || cur.chartTab)))) {
            g_tabs[j] = std::move(g_tabs[j - 1]);
            --j;
        }
        g_tabs[j] = std::move(cur);
    }
    MLOG("mod tabs: %d user mods on Mods page, %d live settings sub-menus (%d community, %d manifest)",
         (int)g_names.size(), (int)g_tabs.size(), autoTabs, (int)g_tabs.size() - autoTabs);
}
inline void Ensure() { if (!g_loaded) Load(); }
inline int TabCount() { Ensure(); return (int)g_tabs.size(); }

inline void ReadNeedOff() {
    g_needOff.assign(g_names.size(), std::string());
    for (size_t i = 0; i < g_names.size(); ++i)
        if (const auto* nd = n3req::NeedsOf(g_deps, g_names[i]))
            for (const auto& r : *nd)
                if (g_needOff[i].empty() && GetPrivateProfileIntW(L"Mods", W(r).c_str(), 1, EngineIni().c_str()) == 0) g_needOff[i] = r;
}
inline void ReadOn() {
    Ensure();
    g_on.assign(g_names.size(), 1);
    for (size_t i = 0; i < g_names.size(); ++i) {
        if (i < g_mods.size() && !g_mods[i].extPath.empty())
            g_on[i] = GetFileAttributesW(g_mods[i].extPath.c_str()) != INVALID_FILE_ATTRIBUTES ? 1 : 0;
        else
            g_on[i] = GetPrivateProfileIntW(L"Mods", W(g_names[i]).c_str(), 1, EngineIni().c_str()) != 0;
    }
    ReadNeedOff();
    for (auto& t : g_tabs) {
        if (!t.subTitle.empty()) t.title = t.subTitle;
        else if (!t.chartTab) t.title = Title(t.m, t.module);
    }
}
// What the manifest of mod i says about its switch on that tab's page (pagedata::SwitchOn); null = it is not there.
inline const pagedata::Page* GuestOn(int tab, int i) {
    if (tab < 0 || tab >= (int)g_tabs.size() || g_tabs[tab].autoTab || g_tabs[tab].chartTab || i < 0 || i >= (int)g_names.size()) return nullptr;
    for (const auto& p : g_data.pages) if (pagedata::SwitchOn(p, g_tabs[tab].m.name) && n3m::Lower(p.mod) == n3m::Lower(g_names[i])) return &p;
    return nullptr;
}
inline void WriteOn(const std::string& name, int v) {
    WritePrivateProfileStringW(L"Mods", W(name).c_str(), v ? L"1" : L"0", EngineIni().c_str());
    // 2.0.28 (rule 13): Training's switch moves no other mod; Enemy AI and Boss Insert have their own rows (matches Mod Forge).
    for (size_t j = 0; j < g_names.size() && j < g_on.size(); ++j)
        if (n3m::Lower(g_names[j]) == n3m::Lower(name)) g_on[j] = v;
}
inline const char* DispOf(const std::string& name) {
    for (size_t j = 0; j < g_names.size(); ++j)
        if (n3m::Lower(g_names[j]) == n3m::Lower(name)) return Disp((int)j);
    return name.c_str();
}
struct Toggled { std::vector<std::string> names; std::string extra; int on = 0; };  // names[0] = the row's mod, then what had to follow
inline Toggled ToggleOn(int i, int dir) {
    Toggled t;
    if (i < 0 || i >= (int)g_names.size()) return t;
    if (g_on.size() != g_names.size()) ReadOn();
    const int v = dir > 0 ? 1 : dir < 0 ? 0 : !g_on[i];
    if (v == g_on[i]) return t;
    const std::string name = g_names[i];
    // Discovered 3rd-party plugin: park/unpark via .shrine-off rename (same convention as Mod Forge, zero hardcoding)
    if (i < (int)g_mods.size() && !g_mods[i].extPath.empty()) {
        const std::wstring active = g_mods[i].extPath, parked = active + L".shrine-off";
        const BOOL ok = v ? MoveFileExW(parked.c_str(), active.c_str(), MOVEFILE_REPLACE_EXISTING)
                          : MoveFileExW(active.c_str(), parked.c_str(), MOVEFILE_REPLACE_EXISTING);
        if (ok || (v ? GetFileAttributesW(active.c_str()) != INVALID_FILE_ATTRIBUTES
                     : GetFileAttributesW(parked.c_str()) != INVALID_FILE_ATTRIBUTES)) {
            g_on[i] = v;
            t.on = v;
            t.names.push_back(name);
            MLOG("mod tabs: [3rdParty] %s=%d (shrine-off)", name.c_str(), v);
        } else {
            MLOG("mod tabs: [3rdParty] rename failed for %s (%lu)", name.c_str(), GetLastError());
        }
        return t;
    }
    WriteOn(name, v);
    // report #304, same rules as Mod Forge: on = what it Requires comes on too; off = what Requires it goes off too
    std::vector<std::string> known = g_names, on;
    for (auto& m : kMods) if (!n3req::Has(known, N(m.name))) known.push_back(N(m.name));
    for (auto& k : known)
        if (GetPrivateProfileIntW(L"Mods", W(k).c_str(), 1, EngineIni().c_str()) != 0) on.push_back(k);
    std::string& extra = t.extra;
    t.on = v;
    t.names.push_back(name);
    if (v) {
        for (auto& r : n3req::ToTurnOn(g_deps, name, on)) {
            if (!n3req::Has(known, r)) { extra += (extra.empty() ? "" : ", ") + std::string("needs ") + r + " (not installed)"; continue; }
            WriteOn(r, 1);
            t.names.push_back(r);
            extra += (extra.empty() ? "" : ", ") + std::string(DispOf(r)) + " on too (needed)";
        }
    } else {
        for (auto& d : n3req::ToTurnOff(g_deps, name, on)) {
            WriteOn(d, 0);
            t.names.push_back(d);
            extra += (extra.empty() ? "" : ", ") + std::string(DispOf(d)) + " off too (needs it)";
        }
    }
    ReadNeedOff();
    MLOG("mod tabs: [Mods] %s=%d%s%s", name.c_str(), v, extra.empty() ? "" : "; ", extra.c_str());
    return t;
}
// Report #304 UX: what is live in this game, so a tab never looks on while its mod (or a mod it Requires=) is not running. Loaded = the
// loader's module table says so (Core service "modules"); an older Core has none: the DLL, or its layout-1 root .asi, is in the process.
inline bool Loaded(const Fact& f) {
    const Nioh3CoreApi* c = CoreApi();
    const auto* t = NIOH3_CORE_HAS_V4(c) ? static_cast<const N3ModulesApi*>(N3SvcGet(c, N3_MODULES_SVC, N3_MODULES_VERSION)) : nullptr;
    bool listed = false;
    for (int32_t i = 0, n = t ? t->count() : 0; i < n; ++i) {
        const N3ModuleInfo* m = t->get(i, (uint32_t)sizeof(N3ModuleInfo));
        if (!m || m->kind == N3MOD_KIND_TOOL || n3m::Lower(m->name) != n3m::Lower(f.name)) continue;
        if (m->image && m->state != N3MOD_FAULTED) return true;
        listed = listed || !(m->flags & N3MOD_F_OLD_COPY);
    }
    if (GetModuleHandleW(W(StemOf(W(f.dll)) + ".asi").c_str())) return true;  // an old root copy the ASI loader took
    return !listed && GetModuleHandleW(W(f.dll).c_str()) != nullptr;
}
// The loaded DLL of a mod by its [Mod] Name, nullptr = not loaded.
inline const void* ImageOf(const char* name) {
    const Nioh3CoreApi* c = CoreApi();
    const auto* t = NIOH3_CORE_HAS_V4(c) ? static_cast<const N3ModulesApi*>(N3SvcGet(c, N3_MODULES_SVC, N3_MODULES_VERSION)) : nullptr;
    for (int32_t i = 0, n = t ? t->count() : 0; i < n; ++i) {
        const N3ModuleInfo* m = t->get(i, (uint32_t)sizeof(N3ModuleInfo));
        if (m && m->kind != N3MOD_KIND_TOOL && m->image && n3m::Lower(m->name) == n3m::Lower(name)) return m->image;
    }
    return nullptr;
}
inline modstate::Facts FactsOf(const std::string& name) {
    modstate::Facts s;
    for (const Fact& f : g_facts) {
        if (n3m::Lower(f.name) != n3m::Lower(name)) continue;
        s.loaded = Loaded(f);
        s.liveToggle = f.liveToggle;
        break;
    }
    for (const auto& o : g_offAtStart) s.offAtStart = s.offAtStart || o == n3m::Lower(name);
    s.flag = CoreFlag(name.c_str());
    return s;
}
inline modstate::Facts FactsOf(int i) { return i >= 0 && i < (int)g_names.size() ? FactsOf(g_names[i]) : modstate::Facts{}; }
inline bool Running(const std::string& name) { return modstate::Of(FactsOf(name)) == modstate::kRunning; }
inline bool InstalledHere(const char* name) {
    for (const Fact& f : g_facts) if (f.here && !_stricmp(f.name.c_str(), name)) return true;
    return false;
}
inline bool LiveToggle(int i) {  // its manifest says the switch works during the game
    for (const Fact& f : g_facts)
        if (i >= 0 && i < (int)g_names.size() && n3m::Lower(f.name) == n3m::Lower(g_names[i])) return f.liveToggle;
    return false;
}
// The line under the Mods page after a switch: what applies now, and what waits for a restart.
inline void ToggleNote(int i, const Toggled& t) {
    if (t.names.empty()) return;
    const char* extra = t.extra.empty() ? "" : "; ";
    const auto me = FactsOf(i);
    bool now = true;
    for (const auto& n : t.names) now = now && modstate::Applies(FactsOf(n), t.on != 0);
    if (LiveToggle(i) && !me.loaded)
        snprintf(g_note, sizeof g_note, "%s is not loaded this session. %s at the next start%s%s.", Disp(i), t.on ? "It loads" : "It stays off", extra, t.extra.c_str());
    else if (now)
        snprintf(g_note, sizeof g_note, "%s is %s now%s%s. Saved (same switch as Mod Forge).", Disp(i), t.on ? "on" : "off", extra, t.extra.c_str());
    else if (modstate::Live(me))
        snprintf(g_note, sizeof g_note, "%s is %s now%s%s. Restart the game to apply the rest.", Disp(i), t.on ? "on" : "off", extra, t.extra.c_str());
    else
        snprintf(g_note, sizeof g_note, "%s %s at the next game start%s%s. Restart the game to apply.", Disp(i), t.on ? "loads" : "stays off", extra, t.extra.c_str());
}
// A card's switch: all of its mods on, or all off. The line under the page names the ones that wait for a restart.
inline void ToggleCard(int i, int dir) {
    const std::vector<int> members = CardOf(i);
    if (members.empty()) return;
    if (g_on.size() != g_names.size()) ReadOn();
    const bool on = dir > 0 || (dir == 0 && !CardOn(i));
    std::string wait;
    for (int k : members) {
        ToggleOn(k, on ? 1 : -1);
        if (!modstate::Applies(FactsOf(k), on)) wait += (wait.empty() ? "" : ", ") + std::string(Disp(k));
    }
    const char* card = g_mods[i].card.c_str();
    if (wait.empty()) snprintf(g_note, sizeof g_note, "%s is %s now. Saved (same switch as Mod Forge).", card, on ? "on" : "off");
    else snprintf(g_note, sizeof g_note, "%s is switched %s. Restart the game to apply it to: %s.", card, on ? "on" : "off", wait.c_str());
}
inline std::string LoadNote(const Tab& t) {
    if (t.autoTab || t.chartTab || t.m.name.empty() || t.m.dll.empty()) return std::string();
    const std::string me = t.m.display.empty() ? t.m.name : t.m.display;
    const modstate::State st = modstate::Of(FactsOf(t.m.name));
    if (st == modstate::kIdle) return "Off: turn on " + me + " on the Mods page";
    if (st != modstate::kRunning) return "Not loaded: turn on " + me + " in Mod Forge (restart)";
    if (const auto* nd = n3req::NeedsOf(g_deps, t.m.name))
        for (const auto& r : *nd)
            if (!Running(r))
                return "Not working: " + me + " needs " + r + " - turn on " + r + (modstate::Live(FactsOf(r)) ? " on the Mods page" : " in Mod Forge (restart)");
    return std::string();
}
// Mods page: the first mod this one Requires= that is set off for the next start ("" = none), so an [ON] row that would do
// nothing says so (the rules above keep them together; this catches older states and hand edits). Cached: read when the
// Mods tab opens and after each switch, never while drawing.
inline std::string NeedOff(int i) { return i >= 0 && i < (int)g_needOff.size() ? g_needOff[i] : std::string(); }
// OffWhile= rows of the open tab: another setting of the same mod is on and this one has no effect (greyed out, shows its default).
inline std::vector<int> g_rowOff;       // 1 = off now
inline void ReadRowOff(const Tab& t) {  // after the values: a switch on the same page counts at once
    g_rowOff.assign(t.m.rows.size(), 0);
    for (size_t i = 0; i < t.m.rows.size() && i < g_vals.size(); ++i) {
        const n3m::Row& r = t.m.rows[i];
        if (r.offKey.empty()) continue;
        size_t j = 0;
        while (j < t.m.rows.size() && (n3m::Lower(t.m.rows[j].section) != n3m::Lower(r.offSection) || n3m::Lower(t.m.rows[j].key) != n3m::Lower(r.offKey))) ++j;
        g_rowOff[i] = (j < t.m.rows.size() ? g_vals[j] : (int)GetPrivateProfileIntW(W(r.offSection).c_str(), W(r.offKey).c_str(), 0, t.ini.c_str())) != 0;
    }
}
inline bool RowOff(int tab, int row) {
    return tab >= 0 && tab < (int)g_tabs.size() && !g_tabs[tab].chartTab && !g_tabs[tab].autoTab && row >= 0 && row < (int)g_rowOff.size() && g_rowOff[row];
}
inline std::string OffText(const Tab& t, const n3m::Row& r) {  // names the setting that turns this row off
    for (const auto& o : t.m.rows)
        if (n3m::Lower(o.section) == n3m::Lower(r.offSection) && n3m::Lower(o.key) == n3m::Lower(r.offKey)) return "Off while \"" + o.label + "\" is on.";
    return "Off while [" + r.offSection + "] " + r.offKey + " is on.";
}
inline std::vector<int> g_singles;  // n3m::Together: the single colours before the row for all of them was used
inline std::string ReadText(const Tab& t, const n3m::Row& r) {
    wchar_t b[n3m::kMaxTextValue + 1];
    GetPrivateProfileStringW(W(r.section).c_str(), W(r.key).c_str(), W(r.defText).c_str(), b, n3m::kMaxTextValue + 1, t.ini.c_str());
    std::string s;
    for (const wchar_t* p = b; *p; ++p) s += *p >= 32 && *p < 127 ? (char)*p : '?';  // the menu font is ASCII
    return s;
}
inline void ReadRows(const Tab& t) {
    g_vals.clear();
    g_texts.clear();
    for (const auto& r : t.m.rows) {
        g_vals.push_back(r.Texty() ? 0 : n3m::Clamp(r, (int)GetPrivateProfileIntW(W(r.section).c_str(), W(r.key).c_str(), r.def, t.ini.c_str())));
        g_texts.push_back(r.Texty() ? ReadText(t, r) : std::string());
    }
    ReadRowOff(t);
}
// A page with text or copy rows shows what the mod itself writes there (a result, a code): look at the file again when it changed.
inline void Follow(int tab, unsigned long long now) {
    static unsigned long long at = 0;
    static FILETIME seen = {};
    static int of = -1;
    if (tab < 0 || tab >= (int)g_tabs.size() || (tab == of && now - at < 400)) return;
    at = now;
    const Tab& t = g_tabs[tab];
    if (t.chartTab || t.autoTab || g_vals.size() != t.m.rows.size()) return;
    bool any = false;
    for (const auto& r : t.m.rows) any = any || r.Texty();
    if (!any) return;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(t.ini.c_str(), GetFileExInfoStandard, &fa) || (tab == of && !CompareFileTime(&fa.ftLastWriteTime, &seen))) return;
    of = tab;
    seen = fa.ftLastWriteTime;
    ReadRows(t);
}
inline void ReadVals(int tab) {
    g_vals.clear();
    g_singles.clear();
    g_texts.clear();
    g_rowOff.clear();
    if (tab < 0 || tab >= (int)g_tabs.size()) return;
    for (int i = 0; i < (int)g_names.size(); ++i) if (GuestOn(tab, i)) { ReadOn(); break; }
    Tab& t = g_tabs[tab];
    t.loadNote = LoadNote(t);
    if (t.chartTab) {
        RowsFromCharts(t);
        g_vals.assign(t.m.rows.size(), 0);
        g_note[0] = 0;
        return;
    }
    if (t.autoTab) {
        if (!RefreshAuto(t)) snprintf(g_note, sizeof g_note, "Cannot read %s.", t.m.ini.c_str());
        else g_note[0] = 0;
        g_vals.assign(t.m.rows.size(), 0);
        return;
    }
    ReadRows(t);
    g_note[0] = 0;
}
inline void ChangeChart(Tab& t, int row, int dir) {
    if (t.chartPaths.empty()) return;
    const int n = (int)t.chartPaths.size();
    if (row == 0) {
        t.chartIdx = (t.chartIdx + (dir < 0 ? n - 1 : 1)) % n;
        snprintf(g_note, sizeof g_note, "Viewing %s (%d/%d).", t.chartLabels[t.chartIdx].c_str(), t.chartIdx + 1, n);
    } else if (row == 1) {
        modcharts::StepZoom(dir);
        snprintf(g_note, sizeof g_note, "Chart zoom: %s.", modcharts::ZoomName(modcharts::g_st.zoomIdx));
    } else if (row == 2) {
        modcharts::StepScroll(dir);
        snprintf(g_note, sizeof g_note, "Chart vertical pan: %d%%.", modcharts::g_st.scrollPct);
    } else if (row == 3) {
        modcharts::StepPlace(dir);
        snprintf(g_note, sizeof g_note, "Chart placement: %s.", modcharts::PlaceName(modcharts::g_st.placeMode));
    } else if (row >= 5 && row - 5 < n) {
        t.chartIdx = row - 5;
        snprintf(g_note, sizeof g_note, "Viewing %s (%d/%d).", t.chartLabels[t.chartIdx].c_str(), t.chartIdx + 1, n);
    }
}
// One value of their file: re-read it, change only that value's bytes, write it back whole.
inline void ChangeAuto(Tab& t, int row, int dir) {
    if (row < 0 || row >= (int)t.m.rows.size()) return;
    if (t.pagedSections && row == 0) {
        if (!t.secHeaders.empty()) {
            const int n = (int)t.secHeaders.size();
            t.secIdx = (t.secIdx + (dir < 0 ? n - 1 : 1)) % n;
            RowsFromItems(t);
            const std::string sn = SectionCleanName(t.items[t.secHeaders[t.secIdx]].label);
            snprintf(g_note, sizeof g_note, "Section: %s (%d/%d).", sn.c_str(), t.secIdx + 1, n);
        }
        return;
    }
    const int ii = t.pagedSections ? (row < (int)t.visMap.size() ? t.visMap[row] : -1) : row;
    if (ii < 0 || ii >= (int)t.items.size()) return;
    const n3ac::Item want = t.items[ii];
    if (!n3ac::Editable(want)) {
        if (want.kind != n3ac::kHeader) snprintf(g_note, sizeof g_note, "%s is text; change it in %s.", want.key.c_str(), t.m.ini.c_str());
        return;
    }
    const std::string nv = n3ac::Next(want, dir);
    if (nv.empty()) return;
    std::string text;
    if (!ReadAll(t.ini, text)) { snprintf(g_note, sizeof g_note, "Cannot read %s.", t.m.ini.c_str()); return; }
    if (!n3ac::SetValue(text, t.file, want, nv)) { snprintf(g_note, sizeof g_note, "%s is no longer in %s.", want.key.c_str(), t.m.ini.c_str()); RefreshAuto(t); return; }
    if (!WriteAll(t.ini, text)) { snprintf(g_note, sizeof g_note, "Cannot write %s (read only or in use).", t.m.ini.c_str()); return; }
    RefreshAuto(t);
    snprintf(g_note, sizeof g_note, "Saved: %s %s=%s. The mod applies it when it re-reads its settings (often the next start).",
             t.m.ini.c_str(), want.key.c_str(), nv.c_str());
    MLOG("mod tabs: %s [%s] %s: %s -> %s", t.m.ini.c_str(), want.group.c_str(), want.key.c_str(), want.value.c_str(), nv.c_str());
}
inline void StoreRow(const Tab& t, int row, int v) {  // a manifest row's new value: live copy, the mod's ini, the note
    const n3m::Row& r = t.m.rows[row];
    if (row < (int)g_rowOff.size() && g_rowOff[row]) {
        g_note[0] = 0;  // the help under the list says why (draw.h)
        return;
    }
    if (v == g_vals[row]) return;
    std::vector<int> now = g_vals;
    now[row] = v;
    now = n3m::Together(t.m, row, g_vals, now, g_singles);
    for (int i = 0; i < (int)now.size(); ++i) {  // the row, and the colours that go with it
        if (now[i] == g_vals[i]) continue;
        g_vals[i] = now[i];
        WritePrivateProfileStringW(W(t.m.rows[i].section).c_str(), W(t.m.rows[i].key).c_str(), std::to_wstring(now[i]).c_str(), t.ini.c_str());
    }
    ReadRowOff(t);
    snprintf(g_note, sizeof g_note, "Saved: %s [%s] %s=%d. The mod applies it when it re-reads its settings.", t.m.ini.c_str(),
             r.section.c_str(), r.key.c_str(), v);
    MLOG("mod tabs: %s [%s] %s=%d", t.m.ini.c_str(), r.section.c_str(), r.key.c_str(), v);
}
inline const n3m::Row* TextyRow(int tab, int row) {  // a text or copy row of a manifest page, else null
    if (tab < 0 || tab >= (int)g_tabs.size() || g_tabs[tab].chartTab || g_tabs[tab].autoTab || row < 0 || row >= (int)g_tabs[tab].m.rows.size()) return nullptr;
    return g_tabs[tab].m.rows[row].Texty() ? &g_tabs[tab].m.rows[row] : nullptr;
}
inline std::string TextOf(int row) { return row >= 0 && row < (int)g_texts.size() ? g_texts[row] : std::string(); }
inline void StoreText(int tab, int row, const char* s) {
    const n3m::Row* r = TextyRow(tab, row);
    if (!r || RowOff(tab, row)) return;
    const Tab& t = g_tabs[tab];
    const bool ok = WritePrivateProfileStringW(W(r->section).c_str(), W(r->key).c_str(), W(s).c_str(), t.ini.c_str()) != 0;
    if (ok && row < (int)g_texts.size()) g_texts[row] = s;
    if (ok) snprintf(g_note, sizeof g_note, "Saved. The mod applies it when it re-reads its settings.");
    else snprintf(g_note, sizeof g_note, "Cannot write %s (read only or in use).", t.m.ini.c_str());
    MLOG("mod tabs: %s [%s] %s: %d characters%s", t.m.ini.c_str(), r->section.c_str(), r->key.c_str(), (int)strlen(s), ok ? "" : " NOT saved");
}
inline bool IsSliderRow(int tab, int row) {
    return tab >= 0 && tab < (int)g_tabs.size() && !g_tabs[tab].chartTab && !g_tabs[tab].autoTab && row >= 0 &&
           row < (int)g_tabs[tab].m.rows.size() && g_tabs[tab].m.rows[row].type == n3m::kSlider;
}
inline void SetSlider(int tab, int row, float frac) {  // 0..1 of the range (mouse drag), on the row's own steps
    if (!IsSliderRow(tab, row)) return;
    if (g_vals.size() != g_tabs[tab].m.rows.size()) ReadVals(tab);
    const n3m::Row& r = g_tabs[tab].m.rows[row];
    const int step = std::max(1, r.step), n = (int)std::lround(std::clamp(frac, 0.f, 1.f) * (float)(r.hi - r.lo) / (float)step);
    StoreRow(g_tabs[tab], row, frac >= 1.f ? r.hi : std::min(r.hi, r.lo + n * step));
}
inline void ChangeRow(int tab, int row, int dir) {
    if (tab < 0 || tab >= (int)g_tabs.size()) return;
    if (g_tabs[tab].chartTab) { ChangeChart(g_tabs[tab], row, dir); return; }
    if (g_tabs[tab].autoTab) { ChangeAuto(g_tabs[tab], row, dir); return; }
    const Tab& t = g_tabs[tab];
    if (row < 0 || row >= (int)t.m.rows.size() || t.m.rows[row].Texty()) return;  // text rows: actions.h
    if (g_vals.size() != t.m.rows.size()) ReadVals(tab);
    StoreRow(t, row, n3m::Step(t.m.rows[row], g_vals[row], dir));
}
// What this row needs to do anything (When=), "" = nothing. The values are those of the open page.
inline std::string Lacks(int tab, int row) {
    if (tab < 0 || tab >= (int)g_tabs.size() || g_tabs[tab].autoTab || g_tabs[tab].chartTab) return "";
    return n3m::Lacks(g_tabs[tab].m, row, g_vals);
}
// value text for a manifest row
inline void ValueText(int tab, int row, char* out, size_t cap) {
    out[0] = 0;
    if (tab < 0 || tab >= (int)g_tabs.size() || row < 0 || row >= (int)g_tabs[tab].m.rows.size()) return;
    const Tab& t = g_tabs[tab];
    if (t.chartTab) {
        const int n = (int)t.chartLabels.size();
        if (row == 0 && n > 0) {
            const int ci = std::clamp(t.chartIdx, 0, n - 1);
            snprintf(out, cap, "< %s (%d/%d) >", t.chartLabels[ci].c_str(), ci + 1, n);
        } else if (row == 1) snprintf(out, cap, "< %s >", modcharts::ZoomName(modcharts::g_st.zoomIdx));
        else if (row == 2) snprintf(out, cap, "< %d%% >", modcharts::g_st.scrollPct);
        else if (row == 3) snprintf(out, cap, "< %s >", modcharts::PlaceName(modcharts::g_st.placeMode));
        else if (row >= 5 && row - 5 < n) snprintf(out, cap, "%s", (row - 5 == t.chartIdx) ? "[VIEWING]" : "A: view");
        return;
    }
    if (t.autoTab) {
        if (t.pagedSections && row == 0) {
            if (!t.secHeaders.empty()) {
                const int si = std::clamp(t.secIdx, 0, (int)t.secHeaders.size() - 1);
                const std::string sn = SectionCleanName(t.items[t.secHeaders[si]].label);
                snprintf(out, cap, "< %s (%d/%d) >", sn.c_str(), si + 1, (int)t.secHeaders.size());
            }
            return;
        }
        const int ii = t.pagedSections ? (row < (int)t.visMap.size() ? t.visMap[row] : -1) : row;
        if (ii >= 0 && ii < (int)t.items.size()) snprintf(out, cap, "%s", Ascii(n3ac::Shown(t.items[ii])).c_str());
        return;
    }
    const n3m::Row& r = g_tabs[tab].m.rows[row];
    const int v = row < (int)g_vals.size() && !RowOff(tab, row) ? g_vals[row] : r.def;
    switch (r.type) {
        case n3m::kToggle: snprintf(out, cap, "%s", v ? "[ON]" : "[OFF]"); break;
        case n3m::kSlider: snprintf(out, cap, "< %d >", v); break;
        case n3m::kList:
        case n3m::kColor: snprintf(out, cap, "< %s >", v >= 0 && v < (int)r.items.size() ? r.items[v].c_str() : "?"); break;
        case n3m::kKey: snprintf(out, cap, "< %s >", n3m::KeyLabel(v)); break;
        case n3m::kText: case n3m::kCopy: {
            const std::string s = RowOff(tab, row) ? r.defText : TextOf(row);
            if (s.empty()) snprintf(out, cap, "%s", r.type == n3m::kText ? "(empty)" : "-");
            else if (s.size() < cap) snprintf(out, cap, "%s", s.c_str());
            else snprintf(out, cap, "%.*s...", (int)cap - 4, s.c_str());
            break;
        }
    }
}
}  // namespace modtabs

const char* ModTabTitle(int i) {
    return i >= 0 && i < (int)modtabs::g_tabs.size() ? modtabs::g_tabs[i].title.c_str() : "Mod";
}
