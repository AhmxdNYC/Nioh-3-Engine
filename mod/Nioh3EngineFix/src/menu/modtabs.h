// TASK #197309 (human #197307): manifest-driven menu tabs.
// 'Mods' tab: one on/off row per mod (the 16 built-ins + manifest mods), written to [Mods] in Nioh3Engine.ini; applies at
// the next start (the loader reads it once). One more tab per Mods/<Folder>/manifest.ini that has rows: its rows read
// and write that mod's ini. Tab title = the manifest's Tab, or [MenuNames] <Name>=<title> in Nioh3Engine.ini (launcher).
// Files are read once when the menu first needs them (a handful of small files, no memory scans) and the values of a tab
// are read when the tab opens, so drawing never touches the disk.
#pragma once
#include <string>
#include <vector>
#include "../../../shared/n3manifest.h"
#include "../../../shared/n3modlist.h"
#include "../../../shared/n3autocfg.h"  // TASK #197722: tabs from other people's ini/yaml

namespace modtabs {
struct Tab {
    n3m::Manifest m;
    std::wstring ini;   // full path of the settings file the rows use
    std::string title;  // tab title after [MenuNames]
    // TASK #197722 (rule #197699): a mod that is not ours and has no manifest: rows come from its own settings file
    bool autoTab = false;
    int groupRank = 4;               // 0=EngineFix, 1=QoL & Visuals, 2=HUD & Meters, 3=Combat & Practice, 4=Installed Mods
    std::string group;               // group label matching Mod Forge pack/sub-pack
    std::string file;                // that file's name (ini or yaml), for the parser and the notes
    std::string module;              // launcher list name ("Nioh3SkillMod.asi", "plugins/X.dll") for its nickname
    std::vector<n3ac::Item> items;   // parsed rows, refreshed every time the tab opens
};
struct ModEntry {
    std::string name;      // [Mods] key in Nioh3Engine.ini
    std::string disp;      // human-friendly display name
    std::string ver;       // optional version
    std::string group;     // section header in Mods page ("QoL & Visuals", "HUD & Meters", "Combat & Practice", "Nioh 3 Engine Fix", or custom SubPack/Pack)
    int groupRank = 4;     // 0=QoL, 1=HUD, 2=Combat, 3=EngineFix, 4=Community/Custom
};
inline std::vector<Tab> g_tabs;           // user-facing mod settings sub-pages (community first, then manifest mods)
inline std::vector<ModEntry> g_mods;      // Mods page enable/disable rows (grouped by pack/sub-pack, internal helpers hidden)
inline std::vector<std::string> g_names;  // parallel key list (matches g_mods)
inline std::vector<std::string> g_disp;   // parallel display list
inline std::vector<std::string> g_vers;   // parallel version list
inline std::vector<int> g_on;             // [Mods] value per g_mods, read when the Mods tab opens
inline std::vector<int> g_vals;           // values of the open mod settings sub-page
inline bool g_loaded = false;
inline const char* Disp(int i) { return i >= 0 && i < (int)g_disp.size() ? g_disp[i].c_str() : i >= 0 && i < (int)g_names.size() ? g_names[i].c_str() : "?"; }
inline const char* GroupOf(int i) { return i >= 0 && i < (int)g_mods.size() ? g_mods[i].group.c_str() : ""; }
inline bool IsInternalHelper(const std::string& name) {
    const std::string l = n3m::Lower(name);
    return l == "darkrealm" || l == "bossinsert" || l == "enemyai" || l == "tokoyamiwatch" || l == "artsproficiency" || l == "playerlog";
}
inline const char* BuiltinDisplayName(const std::string& name) {
    const std::string l = n3m::Lower(name);
    if (l == "enginefix") return "Nioh 3 Engine Fix";
    if (l == "framepacing") return "Frame Pacing & 120 FPS";
    if (l == "streaming") return "Fast Loading & Asset Streaming";
    if (l == "fpsshaders") return "Shader Optimizer & VRS";
    if (l == "diagnostics") return "Performance & Freeze Diagnostics";
    if (l == "weather") return "Weather & Time of Day";
    if (l == "colorfilters") return "Color Filters & Look";
    if (l == "camki") return "Camera Customization";
    if (l == "stylemeter") return "Style Meter";
    if (l == "dpsmeter") return "DPS Meter";
    if (l == "framemeter") return "Frame Meter";
    if (l == "bossrematch") return "Boss Rematch";
    if (l == "training") return "Training & Practice Suite";
    if (l == "soulcores") return "Soul Core Forms & Crouch Cancel";
    if (l == "extraweapons") return "Extra Weapons";
    return nullptr;
}
inline int GroupRankOf(const std::string& group) {
    const std::string l = n3m::Lower(group);
    if (l == "nioh 3 engine fix") return 0;
    if (l == "qol & visuals") return 1;
    if (l == "hud & meters") return 2;
    if (l == "combat & practice") return 3;
    return 4;
}
inline std::string BuiltinGroup(const std::string& name) {
    const std::string l = n3m::Lower(name);
    if (l == "enginefix" || l == "framepacing" || l == "streaming" || l == "fpsshaders" || l == "diagnostics") return "Nioh 3 Engine Fix";
    if (l == "weather" || l == "colorfilters" || l == "camki") return "QoL & Visuals";
    if (l == "stylemeter" || l == "dpsmeter" || l == "framemeter") return "HUD & Meters";
    if (l == "bossrematch" || l == "training" || l == "soulcores" || l == "extraweapons") return "Combat & Practice";
    return "Installed Mods";
}
inline int TabGroupRank(int i) { return i >= 0 && i < (int)g_tabs.size() ? g_tabs[i].groupRank : 4; }
inline const char* TabGroupName(int i) { return i >= 0 && i < (int)g_tabs.size() && !g_tabs[i].group.empty() ? g_tabs[i].group.c_str() : "Installed Mods"; }
inline bool IsAutoHeader(int tab, int row) {
    return tab >= 0 && tab < (int)g_tabs.size() && g_tabs[tab].autoTab
        && row >= 0 && row < (int)g_tabs[tab].items.size()
        && g_tabs[tab].items[row].kind == n3ac::kHeader;
}
inline char g_note[200] = "";
inline std::wstring g_dirOverride;  // tests: a fake game folder

inline std::wstring Dir() { return g_dirOverride.empty() ? reversemods::GameDir() : g_dirOverride; }
inline std::wstring EngineIni() { return Dir() + L"Nioh3Engine.ini"; }
inline std::wstring W(const std::string& s) { return std::wstring(s.begin(), s.end()); }
inline std::string N(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s.push_back(c > 0 && c < 128 ? (char)c : '?');
    return s;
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
    if (module.empty() || !ReadSmall(Dir() + file, j)) return "";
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
// ---- TASK #197722: automatic tabs for other people's mods (no manifest, their files untouched) ----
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
    if (l == "nioh3engine") return true;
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
// The mod's settings file: <dir>\<stem>.ini, else in <dir>\<stem>\ (or its own Mods folder) the one ini/yaml whose name is
// part of the mod's name (Nioh3SkillMod -> SkillMod.yaml), else the only one there. Templates (*default*) never count.
inline std::wstring FindSettings(const std::wstring& dir, const std::string& stem, const std::wstring& ownFolder) {
    const std::wstring ws = W(stem);
    if (GetFileAttributesW((dir + ws + L".ini").c_str()) != INVALID_FILE_ATTRIBUTES) return dir + ws + L".ini";
    for (const std::wstring& sub : {dir + ws + L"\\", ownFolder}) {
        if (sub.empty()) continue;
        std::vector<std::wstring> all, related;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((sub + L"*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !IsSettingsName(fd.cFileName)) continue;
            all.push_back(sub + fd.cFileName);
            const std::string fs = n3m::Lower(StemOf(fd.cFileName)), ms = n3m::Lower(stem);
            if (fs.size() >= 4 && (ms.find(fs) != std::string::npos || fs.find(ms) != std::string::npos)) related.push_back(sub + fd.cFileName);
        } while (FindNextFileW(h, &fd) && all.size() < 32);
        FindClose(h);
        if (related.size() == 1) return related[0];
        if (all.size() == 1) return all[0];
    }
    return L"";
}
inline void RowsFromItems(Tab& t) {
    t.m.rows.clear();
    for (const auto& it : t.items) {
        if ((int)t.m.rows.size() >= kModItemMax) break;
        n3m::Row r;
        r.label = Ascii(it.label);
        r.section = it.group;
        r.key = it.key;
        std::string help = it.help;
        if (it.kind != n3ac::kHeader && !n3ac::Editable(it)) help = "Read only here (text). " + help;
        r.help = Ascii("[" + it.group + "] " + it.key + (help.empty() ? "" : ": " + help));
        if (it.kind == n3ac::kHeader) r.help = Ascii(it.help);
        t.m.rows.push_back(r);
    }
}
inline void AddAuto(const std::wstring& dir, const std::wstring& rel, const std::string& module, const std::wstring& ownFolder) {
    if ((int)g_tabs.size() >= kModTabMax) return;
    const size_t bs = rel.rfind(L'\\');
    const std::wstring file = bs == std::wstring::npos ? rel : rel.substr(bs + 1);
    const std::wstring modDir = dir + (bs == std::wstring::npos ? L"" : rel.substr(0, bs + 1));
    const std::string stem = StemOf(file);
    const std::wstring cfg = FindSettings(modDir, stem, ownFolder);
    if (cfg.empty()) { MLOG("mod tabs: %s has no settings file (ini/yaml), no tab", module.c_str()); return; }
    Tab t;
    t.autoTab = true;
    const std::string cpack = CustomPackOf(module);
    t.group = cpack.empty() ? "Installed Mods" : cpack;
    t.groupRank = cpack.empty() ? 4 : GroupRankOf(cpack);
    t.ini = cfg;
    const size_t cs = cfg.rfind(L'\\');
    t.file = N(cfg.substr(cs + 1));
    t.module = module;
    t.m.name = stem;
    t.m.tab = stem.size() > 24 ? stem.substr(0, 24) : stem;
    t.m.ini = N(cfg.substr(dir.size()));
    std::string text;
    if (!ReadAll(cfg, text)) { MLOG("mod tabs: %s: cannot read %s", module.c_str(), t.m.ini.c_str()); return; }
    t.items = n3ac::Parse(text, t.file);
    int edit = 0;
    for (auto& it : t.items) edit += n3ac::Editable(it);
    if (edit == 0) { MLOG("mod tabs: %s: %s has no rows we can change, no tab", module.c_str(), t.m.ini.c_str()); return; }
    RowsFromItems(t);
    t.title = Title(t.m, module);
    MLOG("mod tabs: automatic tab '%s' for %s from %s (%d rows, %d changeable)", t.title.c_str(), module.c_str(), t.m.ini.c_str(),
         (int)t.m.rows.size(), edit);
    g_tabs.push_back(t);
}
// Not-ours mods: root *.asi, plugins\*.dll (hosted by Nioh3Engine.asi), Mods\<Folder>\*.dll without a manifest.
// Parked files (.shrine-off) do not match: exact extensions only.
inline void LoadAuto(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*.asi").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !HasExt(fd.cFileName, L".asi") || IsOurStem(StemOf(fd.cFileName))) continue;
            AddAuto(dir, fd.cFileName, N(fd.cFileName), L"");
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    h = FindFirstFileW((dir + L"plugins\\*.dll").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !HasExt(fd.cFileName, L".dll")) continue;
            AddAuto(dir, std::wstring(L"plugins\\") + fd.cFileName, "plugins/" + N(fd.cFileName), L"");
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    h = FindFirstFileW((dir + L"Mods\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            const std::wstring folder = std::wstring(L"Mods\\") + fd.cFileName + L"\\";
            if (GetFileAttributesW((dir + folder + L"manifest.ini").c_str()) != INVALID_FILE_ATTRIBUTES) continue;
            bool ours = false;
            for (auto& m : kMods) ours = ours || _wcsnicmp(m.rel, folder.c_str(), folder.size()) == 0;
            if (ours) continue;
            WIN32_FIND_DATAW d2;
            HANDLE h2 = FindFirstFileW((dir + folder + L"*.dll").c_str(), &d2);
            if (h2 == INVALID_HANDLE_VALUE) continue;
            do {
                if (!HasExt(d2.cFileName, L".dll") || IsOurStem(StemOf(d2.cFileName))) continue;
                AddAuto(dir, folder + d2.cFileName, N(folder + d2.cFileName), dir + folder);
                break;  // one tab per folder
            } while (FindNextFileW(h2, &d2));
            FindClose(h2);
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
    if (!m.iniRoot) return dir + L"Mods\\" + W(m.folder) + L"\\" + W(m.ini);
    const std::wstring rootPath = dir + W(m.ini);
    const std::string iniStem = n3m::Lower(StemOf(W(m.ini)));
    for (auto& km : kMods) {
        const std::wstring rel = km.rel;
        const size_t bs = rel.rfind(L'\\');
        if (bs == std::wstring::npos) continue;
        const std::wstring file = rel.substr(bs + 1);
        if (n3m::Lower(StemOf(file)) != iniStem) continue;
        const std::wstring modPath = dir + rel.substr(0, bs + 1) + W(m.ini);
        if (GetFileAttributesW(modPath.c_str()) != INVALID_FILE_ATTRIBUTES) return modPath;
        if (GetFileAttributesW(rootPath.c_str()) != INVALID_FILE_ATTRIBUTES) return rootPath;
        if (GetFileAttributesW((dir + rel).c_str()) != INVALID_FILE_ATTRIBUTES) return modPath;
        return rootPath;
    }
    return rootPath;
}
// Scans Mods/*/manifest.ini (and Performance/*/manifest.ini) the way the loader + Mod Forge do.
inline void Load() {
    g_loaded = true;
    g_tabs.clear(); g_mods.clear(); g_names.clear(); g_disp.clear(); g_vers.clear();
    std::vector<n3m::Found> found;
    WIN32_FIND_DATAW fd;
    const std::wstring dir = Dir();
    for (const wchar_t* base : {L"Mods\\", L"Performance\\"}) {
        HANDLE h = FindFirstFileW((dir + base + L"*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            std::string text, err;
            n3m::Found f;
            f.folder = N(fd.cFileName);
            if (!ReadSmall(dir + base + fd.cFileName + L"\\manifest.ini", text)) continue;
            if (!n3m::Parse(text, f.m, err)) { MLOG("mod tabs: %ls%s\\manifest.ini skipped: %s", base, f.folder.c_str(), err.c_str()); continue; }
            f.m.folder = f.folder;
            found.push_back(f);
        } while (FindNextFileW(h, &fd) && found.size() < 64);
        FindClose(h);
    }
    std::vector<std::string> builtin;
    for (auto& m : kMods) {
        const std::string key = N(m.name);
        builtin.push_back(key);
        if (IsInternalHelper(key)) continue;
        ModEntry e;
        e.name = key;
        const char* dn = BuiltinDisplayName(key);
        e.disp = dn ? dn : key;
        e.group = BuiltinGroup(key);
        e.groupRank = GroupRankOf(e.group);
        g_mods.push_back(e);
    }
    std::vector<Tab> manifestSubTabs;
    for (auto& p : n3m::Plan(found, builtin)) {
        if (p.second == n3m::kDuplicate) continue;
        const n3m::Manifest& m = found[p.first].m;
        if (m.internal || IsInternalHelper(m.name)) continue;
        if (p.second == n3m::kLoad && (int)g_mods.size() < kModsOnMax) {
            ModEntry e;
            e.name = m.name;
            e.disp = m.display;
            e.ver = m.version;
            e.group = !m.subpack.empty() ? m.subpack : (!m.pack.empty() ? m.pack : "Installed Mods");
            e.groupRank = GroupRankOf(e.group);
            g_mods.push_back(e);
        }
        if (p.second == n3m::kBuiltin) {
            for (auto& e : g_mods) {
                if (n3m::Lower(e.name) == n3m::Lower(m.name)) {
                    if (!m.version.empty()) e.ver = m.version;
                    if (!m.display.empty()) e.disp = m.display;
                    if (!m.subpack.empty()) { e.group = m.subpack; e.groupRank = GroupRankOf(e.group); }
                }
            }
        }
        if (m.rows.empty() || (int)manifestSubTabs.size() >= kModTabMax) continue;
        Tab t;
        t.m = m;
        t.group = !m.subpack.empty() ? m.subpack : BuiltinGroup(m.name);
        if (t.group == "Installed Mods" && !m.pack.empty() && n3m::Lower(m.pack) != "engine fix side mods") t.group = m.pack;
        t.groupRank = GroupRankOf(t.group);
        t.ini = ResolveManifestIni(dir, m);
        t.title = Title(m);
        manifestSubTabs.push_back(t);
    }
    // Stable sort g_mods by Pack/SubPack rank so Mods page groups match Mod Forge (EngineFix -> QoL -> HUD -> Combat -> Installed)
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
    // Collect community / auto-detected tabs (rank 4) + manifest tabs (ranked by Mod Forge pack/sub-pack),
    // then stable-sort by groupRank (0=EngineFix, 1=QoL, 2=HUD, 3=Combat, 4=Installed: community first then custom manifests).
    LoadAuto(dir);
    const int autoTabs = (int)g_tabs.size();
    for (auto& t : manifestSubTabs) {
        if ((int)g_tabs.size() >= kModTabMax) break;
        g_tabs.push_back(std::move(t));
    }
    for (size_t i = 1; i < g_tabs.size(); ++i) {
        Tab cur = std::move(g_tabs[i]);
        size_t j = i;
        while (j > 0 && (g_tabs[j - 1].groupRank > cur.groupRank ||
               (g_tabs[j - 1].groupRank == cur.groupRank && !g_tabs[j - 1].autoTab && cur.autoTab))) {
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

inline void ReadOn() {
    Ensure();
    g_on.assign(g_names.size(), 1);
    for (size_t i = 0; i < g_names.size(); ++i) g_on[i] = GetPrivateProfileIntW(L"Mods", W(g_names[i]).c_str(), 1, EngineIni().c_str()) != 0;
    for (auto& t : g_tabs) t.title = Title(t.m, t.module);  // a launcher rename shows up the next time the Mods tab opens
}
inline void ToggleOn(int i, int dir) {
    if (i < 0 || i >= (int)g_names.size()) return;
    if (g_on.size() != g_names.size()) ReadOn();
    const int v = dir > 0 ? 1 : dir < 0 ? 0 : !g_on[i];
    if (v == g_on[i]) return;
    g_on[i] = v;
    WritePrivateProfileStringW(L"Mods", W(g_names[i]).c_str(), v ? L"1" : L"0", EngineIni().c_str());
    if (n3m::Lower(g_names[i]) == "training") {
        // Keep internal Training helper modules automatically synced with Training (matches Mod Forge)
        for (const wchar_t* hlp : {L"DarkRealm", L"BossInsert", L"EnemyAI", L"TokoyamiWatch", L"ArtsProficiency", L"PlayerLog"})
            WritePrivateProfileStringW(L"Mods", hlp, v ? L"1" : L"0", EngineIni().c_str());
    }
    snprintf(g_note, sizeof g_note, "%s %s at the next game start ([Mods] %s=%d). Restart the game to apply.", Disp(i),
             v ? "loads" : "stays off", g_names[i].c_str(), v);
    MLOG("mod tabs: [Mods] %s=%d", g_names[i].c_str(), v);
}
inline void ReadVals(int tab) {
    g_vals.clear();
    if (tab < 0 || tab >= (int)g_tabs.size()) return;
    Tab& t = g_tabs[tab];
    if (t.autoTab) {
        if (!RefreshAuto(t)) snprintf(g_note, sizeof g_note, "Cannot read %s.", t.m.ini.c_str());
        else g_note[0] = 0;
        g_vals.assign(t.m.rows.size(), 0);
        return;
    }
    for (const auto& r : t.m.rows)
        g_vals.push_back(n3m::Clamp(r, (int)GetPrivateProfileIntW(W(r.section).c_str(), W(r.key).c_str(), r.def, t.ini.c_str())));
    g_note[0] = 0;
}
// One value of their file: re-read it, change only that value's bytes, write it back whole.
inline void ChangeAuto(Tab& t, int row, int dir) {
    if (row < 0 || row >= (int)t.items.size() || row >= (int)t.m.rows.size()) return;
    const n3ac::Item want = t.items[row];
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
inline void ChangeRow(int tab, int row, int dir) {
    if (tab < 0 || tab >= (int)g_tabs.size()) return;
    if (g_tabs[tab].autoTab) { ChangeAuto(g_tabs[tab], row, dir); return; }
    const Tab& t = g_tabs[tab];
    if (row < 0 || row >= (int)t.m.rows.size()) return;
    if (g_vals.size() != t.m.rows.size()) ReadVals(tab);
    const n3m::Row& r = t.m.rows[row];
    const int v = n3m::Step(r, g_vals[row], dir);
    if (v == g_vals[row]) return;
    g_vals[row] = v;
    wchar_t b[16];
    swprintf(b, 16, L"%d", v);
    WritePrivateProfileStringW(W(r.section).c_str(), W(r.key).c_str(), b, t.ini.c_str());
    snprintf(g_note, sizeof g_note, "Saved: %s [%s] %s=%d. The mod applies it when it re-reads its settings.", t.m.ini.c_str(),
             r.section.c_str(), r.key.c_str(), v);
    MLOG("mod tabs: %s [%s] %s=%d", t.m.ini.c_str(), r.section.c_str(), r.key.c_str(), v);
}
// value text for a manifest row
inline void ValueText(int tab, int row, char* out, size_t cap) {
    out[0] = 0;
    if (tab < 0 || tab >= (int)g_tabs.size() || row < 0 || row >= (int)g_tabs[tab].m.rows.size()) return;
    if (g_tabs[tab].autoTab) {
        if (row < (int)g_tabs[tab].items.size()) snprintf(out, cap, "%s", Ascii(n3ac::Shown(g_tabs[tab].items[row])).c_str());
        return;
    }
    const n3m::Row& r = g_tabs[tab].m.rows[row];
    const int v = row < (int)g_vals.size() ? g_vals[row] : r.def;
    switch (r.type) {
        case n3m::kToggle: snprintf(out, cap, "%s", v ? "[ON]" : "[OFF]"); break;
        case n3m::kSlider: snprintf(out, cap, "< %d >", v); break;
        case n3m::kList: snprintf(out, cap, "< %s >", v >= 0 && v < (int)r.items.size() ? r.items[v].c_str() : "?"); break;
        case n3m::kKey: snprintf(out, cap, "< %s >", n3m::KeyLabel(v)); break;
    }
}
}  // namespace modtabs

const char* ModTabTitle(int i) {
    return i >= 0 && i < (int)modtabs::g_tabs.size() ? modtabs::g_tabs[i].title.c_str() : "Mod";
}
