// Mod manifests (TASK #197309, human #197307): each Mods/<Folder>/manifest.ini describes one mod for the loader and
// the in-game menu. Pure C++17 (no Windows calls) so tests/manifest_test.cpp checks it offline.
//
// Format (one [Mod] block, then any number of [Row] blocks, in menu order; ';' or '#' starts a comment line):
//   [Mod]
//   Name=StyleMeter            required. Letters, digits, '_' (max 32). Also the [Mods] / [MenuNames] key in Nioh3Engine.ini.
//   Version=1.0                optional, shown on the Mods tab
//   Dll=Nioh3StyleMeter.dll    required. A file name in the same folder (no path, ends in .dll)
//   DisplayName=Style Meter    optional name people see (Mods tab row, notes; max 32, default = Tab, else Name; TASK #197409)
//   Tab=Style Meter            optional menu tab title (default = Name). The user can rename it: [MenuNames] Name=Title
//   Ini=Nioh3Training.ini      optional settings file the rows read and write (default = <Name>.ini)
//   IniIn=root                 'root' = Ini is in the game folder, 'mod' (default) = in this mod's folder
//   Requires=Training          optional, comma list of other mods' Names this mod needs loaded (it does nothing without them).
//                              The one place a dependency is declared (report #304): the loader warns, Mod Forge and the
//                              in-game Mods page turn the required mod on with it. Mods without a manifest: n3requires.h.
//   [Row]
//   Type=toggle|slider|list|key
//   Label=Show meter           required, max 48 characters
//   Section=StyleMeter         required ini section
//   Key=ShowMeter              required ini key
//   Default=1                  required, inside the row's range
//   Min=0 / Max=100 / Step=5   slider only (Step default 1)
//   Items=Off,Small,Large      list only: 2..16 names, the stored value is the index
//   Help=One line of help      optional
// A bad manifest is reported with a reason and skipped by the caller; nothing here throws on bad input.
#pragma once
#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

namespace n3m {

enum RowType { kToggle = 0, kSlider = 1, kList = 2, kKey = 3 };

struct Row {
    RowType type = kToggle;
    std::string label, section, key, help;
    int def = 0, lo = 0, hi = 1, step = 1;
    std::vector<std::string> items;  // list rows
};

struct Feature {
    std::string id, display, desc, pack, subpack, section, key, ini;
    std::string onValue = "1", offValue = "0";
    bool iniRoot = false;
    bool def = false;
    bool live = false;
};

struct Manifest {
    std::string name, display, desc, version, dll, tab, ini, pack, subpack;
    bool iniRoot = false;
    bool internal = false;  // Mod Forge internal helper flag (hidden from main Mods list)
    std::vector<std::string> needs;  // Requires= names (report #304), validated, no duplicates
    std::vector<Row> rows;
    std::vector<Feature> features;  // Built-in toggleable features hosted inside this module
    std::string folder;  // set by the caller: the Mods/<Folder> it came from
};

constexpr size_t kMaxRows = 48;
constexpr size_t kMaxFeatures = 48;
constexpr size_t kMaxText = 16384;  // bytes per manifest file read by callers
constexpr size_t kMaxLabel = 48;
constexpr size_t kMaxName = 32;
constexpr size_t kMaxItems = 16;

inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}
inline std::string Lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
inline bool ParseInt(const std::string& s, int& out) {
    if (s.empty() || s.size() > 11) return false;
    char* e = nullptr;
    const long v = std::strtol(s.c_str(), &e, 10);
    if (!e || *e || v < -1000000000L || v > 1000000000L) return false;
    out = (int)v;
    return true;
}
inline bool ValidName(const std::string& s) {
    if (s.empty() || s.size() > kMaxName) return false;
    for (char c : s)
        if (!std::isalnum((unsigned char)c) && c != '_') return false;
    return true;
}
inline bool ValidFile(const std::string& s, const char* ext) {  // a plain file name: no folders, no '..', given extension
    if (s.empty() || s.size() > 64 || s.find_first_of("\\/:*?\"<>|") != std::string::npos || s.find("..") != std::string::npos) return false;
    const std::string e = ext;
    return s.size() > e.size() && Lower(s.substr(s.size() - e.size())) == e;
}
inline bool PrintableLine(const std::string& s) {
    for (char c : s)
        if ((unsigned char)c < ' ') return false;
    return true;
}
inline std::vector<std::string> SplitItems(const std::string& s) {
    std::vector<std::string> v;
    size_t a = 0;
    for (;;) {
        const size_t c = s.find(',', a);
        v.push_back(Trim(s.substr(a, c == std::string::npos ? std::string::npos : c - a)));
        if (c == std::string::npos) break;
        a = c + 1;
    }
    return v;
}

// Key rows: the keys a row can step through (Windows virtual-key codes). 0 = off.
struct KeyName { int vk; const char* name; };
inline const KeyName* Keys(int* n) {
    static const KeyName k[] = {
        {0, "Off"}, {0x70, "F1"}, {0x71, "F2"}, {0x72, "F3"}, {0x73, "F4"}, {0x74, "F5"}, {0x75, "F6"}, {0x76, "F7"}, {0x77, "F8"},
        {0x78, "F9"}, {0x79, "F10"}, {0x7A, "F11"}, {0x7B, "F12"}, {0x30, "0"}, {0x31, "1"}, {0x32, "2"}, {0x33, "3"}, {0x34, "4"},
        {0x35, "5"}, {0x36, "6"}, {0x37, "7"}, {0x38, "8"}, {0x39, "9"}, {0x2D, "Insert"}, {0x2E, "Delete"}, {0x24, "Home"},
        {0x23, "End"}, {0x21, "Page Up"}, {0x22, "Page Down"}};
    *n = (int)(sizeof k / sizeof k[0]);
    return k;
}
inline int KeyIndex(int vk) {
    int n = 0; const KeyName* k = Keys(&n);
    for (int i = 0; i < n; ++i) if (k[i].vk == vk) return i;
    return -1;
}
inline const char* KeyLabel(int vk) {
    int n = 0; const KeyName* k = Keys(&n);
    const int i = KeyIndex(vk);
    return i >= 0 ? k[i].name : "?";
}

// One step of a row's value: dir -1 / +1 = Left / Right, 0 = A. Toggle: A flips, Right = 1, Left = 0. Slider: +-Step clamped,
// A = default. List: +-1 wrapping, A = default. Key: next / previous key in Keys(), A = default.
inline int Step(const Row& r, int v, int dir) {
    switch (r.type) {
        case kToggle: return dir > 0 ? 1 : dir < 0 ? 0 : (v ? 0 : 1);
        case kSlider: {
            if (!dir) return r.def;
            long nv = (long)v + (long)dir * r.step;
            return nv < r.lo ? r.lo : nv > r.hi ? r.hi : (int)nv;
        }
        case kList: {
            if (!dir) return r.def;
            const int n = (int)r.items.size();
            return n ? ((v + dir) % n + n) % n : 0;
        }
        case kKey: {
            if (!dir) return r.def;
            int n = 0; Keys(&n);
            int i = KeyIndex(v);
            if (i < 0) i = 0;
            i = ((i + dir) % n + n) % n;
            return Keys(&n)[i].vk;
        }
    }
    return v;
}
// A value read from the ini, forced into the row's range (a hand-edited ini never shows an impossible value).
inline int Clamp(const Row& r, int v) {
    switch (r.type) {
        case kToggle: return v ? 1 : 0;
        case kSlider: return v < r.lo ? r.lo : v > r.hi ? r.hi : v;
        case kList: return v >= 0 && v < (int)r.items.size() ? v : r.def;
        case kKey: return KeyIndex(v) >= 0 ? v : r.def;
    }
    return v;
}

namespace detail {
struct RowDraft {
    std::string type, label, section, key, help, items, def, lo, hi, step;
    int line = 0;
};
inline bool Fail(std::string& err, int line, const std::string& what) {
    err = (line ? "line " + std::to_string(line) + ": " : std::string()) + what;
    return false;
}
inline bool BuildRow(const RowDraft& d, Row& r, std::string& err) {
    const std::string t = Lower(d.type);
    if (t == "toggle") r.type = kToggle;
    else if (t == "slider") r.type = kSlider;
    else if (t == "list") r.type = kList;
    else if (t == "key") r.type = kKey;
    else return Fail(err, d.line, "row Type must be toggle, slider, list or key");
    if (d.label.empty() || d.label.size() > kMaxLabel) return Fail(err, d.line, "row Label missing or longer than 48 characters");
    if (d.section.empty() || d.key.empty() || d.section.size() > 64 || d.key.size() > 64 ||
        d.section.find_first_of("[]=") != std::string::npos || d.key.find_first_of("[]=;") != std::string::npos)
        return Fail(err, d.line, "row Section and Key are required (no [ ] = ;)");
    r.label = d.label; r.section = d.section; r.key = d.key; r.help = d.help.substr(0, 200);
    if (!ParseInt(d.def, r.def)) return Fail(err, d.line, "row Default must be a whole number");
    switch (r.type) {
        case kToggle: r.lo = 0; r.hi = 1; break;
        case kSlider:
            if (!ParseInt(d.lo, r.lo) || !ParseInt(d.hi, r.hi) || r.lo >= r.hi) return Fail(err, d.line, "slider needs whole-number Min < Max");
            r.step = 1;
            if (!d.step.empty() && (!ParseInt(d.step, r.step) || r.step < 1 || r.step > r.hi - r.lo)) return Fail(err, d.line, "slider Step must be 1..(Max-Min)");
            break;
        case kList:
            r.items = SplitItems(d.items);
            if (d.items.empty() || r.items.size() < 2 || r.items.size() > kMaxItems) return Fail(err, d.line, "list needs 2..16 Items");
            for (auto& s : r.items) if (s.empty() || s.size() > 24) return Fail(err, d.line, "list item empty or longer than 24 characters");
            r.lo = 0; r.hi = (int)r.items.size() - 1;
            break;
        case kKey:
            if (KeyIndex(r.def) < 0) return Fail(err, d.line, "key Default must be a key code from the key list (0 = off)");
            r.lo = 0; r.hi = 255;
            return true;
    }
    if (r.def < r.lo || r.def > r.hi) return Fail(err, d.line, "row Default is outside the row's range");
    return true;
}
struct FeatureDraft {
    std::string id, display, desc, pack, subpack, section, key, def, live, ini, iniIn, onVal, offVal;
    int line = 0;
};
inline bool BuildFeature(const FeatureDraft& d, Feature& f, std::string& err) {
    if (!ValidName(d.id)) return Fail(err, d.line, "feature Id missing or invalid (letters/digits/_, max 32)");
    if (d.section.empty() || d.key.empty() || d.section.size() > 64 || d.key.size() > 64 ||
        d.section.find_first_of("[]=") != std::string::npos || d.key.find_first_of("[]=;") != std::string::npos)
        return Fail(err, d.line, "feature Section and Key are required (no [ ] = ;)");
    f.id = d.id;
    f.display = d.display.empty() ? d.id : d.display.substr(0, 64);
    f.desc = d.desc.substr(0, 200);
    f.pack = d.pack.substr(0, 48);
    f.subpack = d.subpack.substr(0, 48);
    f.section = d.section;
    f.key = d.key;
    if (!d.ini.empty()) {
        if (!ValidFile(d.ini, ".ini")) return Fail(err, d.line, "feature Ini must be a .ini file name (no folders)");
        f.ini = d.ini;
    }
    const std::string in = Lower(d.iniIn);
    if (!in.empty() && in != "mod" && in != "root") return Fail(err, d.line, "feature IniIn must be root or mod");
    f.iniRoot = (in == "root");
    f.onValue = d.onVal.empty() ? "1" : d.onVal.substr(0, 32);
    f.offValue = d.offVal.empty() ? "0" : d.offVal.substr(0, 32);
    f.def = (d.def == "1" || Lower(d.def) == "true" || (!d.onVal.empty() && d.def == f.onValue));
    f.live = (d.live == "1" || Lower(d.live) == "true");
    return true;
}
}  // namespace detail

// Parses one manifest. false = skip this mod; err says why (with the line number).
inline bool Parse(const std::string& text, Manifest& m, std::string& err) {
    m = Manifest{};
    if (text.size() > kMaxText) return detail::Fail(err, 0, "file larger than 16384 bytes");
    if (text.find('\0') != std::string::npos) return detail::Fail(err, 0, "binary file");
    enum { kNone, kModSec, kRowSec, kFeatSec } sec = kNone;
    bool sawMod = false;
    std::vector<detail::RowDraft> drafts;
    std::vector<detail::FeatureDraft> featDrafts;
    std::string iniIn;
    size_t a = 0;
    int line = 0;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) a = 3;  // UTF-8 BOM
    while (a <= text.size()) {
        size_t e = text.find('\n', a);
        if (e == std::string::npos) e = text.size();
        ++line;
        std::string ln = text.substr(a, e - a);
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        a = e + 1;
        ln = Trim(ln);
        if (ln.empty() || ln[0] == ';' || ln[0] == '#') { if (e == text.size()) break; continue; }
        if (!PrintableLine(ln)) return detail::Fail(err, line, "control character");
        if (ln[0] == '[') {
            const std::string s = Lower(ln);
            if (s == "[mod]") {
                if (sawMod) return detail::Fail(err, line, "second [Mod] block");
                sawMod = true; sec = kModSec;
            } else if (s == "[row]") {
                if (!sawMod) return detail::Fail(err, line, "[Row] before [Mod]");
                if (drafts.size() >= kMaxRows) return detail::Fail(err, line, "more than 48 rows");
                drafts.push_back({}); drafts.back().line = line; sec = kRowSec;
            } else if (s == "[feature]") {
                if (!sawMod) return detail::Fail(err, line, "[Feature] before [Mod]");
                if (featDrafts.size() >= kMaxFeatures) return detail::Fail(err, line, "more than 48 features");
                featDrafts.push_back({}); featDrafts.back().line = line; sec = kFeatSec;
            } else return detail::Fail(err, line, "unknown block " + ln);
            if (e == text.size()) break;
            continue;
        }
        const size_t eq = ln.find('=');
        if (eq == std::string::npos || sec == kNone) return detail::Fail(err, line, "expected key=value inside [Mod], [Row] or [Feature]");
        const std::string k = Lower(Trim(ln.substr(0, eq))), v = Trim(ln.substr(eq + 1));
        if (sec == kModSec) {
            if (k == "name") m.name = v;
            else if (k == "version") m.version = v.substr(0, 24);
            else if (k == "dll") m.dll = v;
            else if (k == "displayname") m.display = v.substr(0, 64);
            else if (k == "description") m.desc = v.substr(0, 200);
            else if (k == "tab") m.tab = v.substr(0, 24);
            else if (k == "ini") m.ini = v;
            else if (k == "iniin") iniIn = Lower(v);
            else if (k == "internal") m.internal = (v == "1" || Lower(v) == "true");
            else if (k == "pack") m.pack = v.substr(0, 48);
            else if (k == "subpack") m.subpack = v.substr(0, 48);
            else if (k == "requires") {
                for (const auto& n : v.empty() ? std::vector<std::string>() : SplitItems(v)) {
                    if (!ValidName(n)) return detail::Fail(err, line, "Requires must be a comma list of mod Names (letters/digits/_)");
                    bool dup = false;
                    for (const auto& h : m.needs) dup = dup || Lower(h) == Lower(n);
                    if (!dup) m.needs.push_back(n);
                }
                if (m.needs.size() > 8) return detail::Fail(err, line, "Requires lists more than 8 mods");
            }
            else return detail::Fail(err, line, "unknown [Mod] key " + k);
        } else if (sec == kRowSec) {
            auto& d = drafts.back();
            if (k == "type") d.type = v;
            else if (k == "label") d.label = v;
            else if (k == "section") d.section = v;
            else if (k == "key") d.key = v;
            else if (k == "default") d.def = v;
            else if (k == "min") d.lo = v;
            else if (k == "max") d.hi = v;
            else if (k == "step") d.step = v;
            else if (k == "items") d.items = v;
            else if (k == "help") d.help = v;
            else return detail::Fail(err, line, "unknown [Row] key " + k);
        } else {
            auto& d = featDrafts.back();
            if (k == "id") d.id = v;
            else if (k == "displayname") d.display = v;
            else if (k == "description") d.desc = v;
            else if (k == "pack") d.pack = v;
            else if (k == "subpack") d.subpack = v;
            else if (k == "section") d.section = v;
            else if (k == "key") d.key = v;
            else if (k == "default") d.def = v;
            else if (k == "onvalue") d.onVal = v;
            else if (k == "offvalue") d.offVal = v;
            else if (k == "live") d.live = v;
            else if (k == "ini") d.ini = v;
            else if (k == "iniin") d.iniIn = v;
            else return detail::Fail(err, line, "unknown [Feature] key " + k);
        }
        if (e == text.size()) break;
    }
    if (!sawMod) return detail::Fail(err, 0, "no [Mod] block");
    if (!ValidName(m.name)) return detail::Fail(err, 0, "Name missing or not letters/digits/_ (max 32)");
    if (!ValidFile(m.dll, ".dll")) return detail::Fail(err, 0, "Dll must be a .dll file name in the mod's folder");
    for (const auto& n : m.needs)
        if (Lower(n) == Lower(m.name)) return detail::Fail(err, 0, "Requires names the mod itself");
    if (m.ini.empty()) m.ini = m.name + ".ini";
    if (!ValidFile(m.ini, ".ini")) return detail::Fail(err, 0, "Ini must be a .ini file name (no folders)");
    if (iniIn.empty() || iniIn == "mod") m.iniRoot = false;
    else if (iniIn == "root") m.iniRoot = true;
    else return detail::Fail(err, 0, "IniIn must be root or mod");
    if (m.display.empty()) m.display = m.tab.empty() ? m.name : m.tab;
    if (m.tab.empty()) m.tab = m.name;
    for (const auto& d : drafts) {
        Row r;
        if (!detail::BuildRow(d, r, err)) return false;
        m.rows.push_back(r);
    }
    for (const auto& d : featDrafts) {
        Feature f;
        if (!detail::BuildFeature(d, f, err)) return false;
        if (f.ini.empty()) { f.ini = m.ini; f.iniRoot = m.iniRoot; }
        m.features.push_back(f);
    }
    return true;
}

// Load order for manifest mods (pure): folders sorted case-insensitively, a name the built-in list already has is left
// to the built-in entry (its manifest only adds menu rows), a repeated name loads once (first folder wins).
struct Found { std::string folder; Manifest m; };
enum Fate { kLoad, kBuiltin, kDuplicate };
inline std::vector<std::pair<size_t, Fate>> Plan(const std::vector<Found>& found, const std::vector<std::string>& builtin) {
    std::vector<size_t> idx(found.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
    for (size_t i = 1; i < idx.size(); ++i)  // insertion sort: a handful of folders, stable, no <algorithm> needed
        for (size_t j = i; j > 0 && Lower(found[idx[j]].folder) < Lower(found[idx[j - 1]].folder); --j) { size_t t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t; }
    std::vector<std::pair<size_t, Fate>> out;
    std::vector<std::string> seen;
    for (size_t i : idx) {
        const std::string n = Lower(found[i].m.name);
        bool b = false, d = false;
        for (auto& s : builtin) b = b || Lower(s) == n;
        for (auto& s : seen) d = d || s == n;
        out.push_back({i, b ? kBuiltin : d ? kDuplicate : kLoad});
        if (!b && !d) seen.push_back(n);
    }
    return out;
}

}  // namespace n3m
