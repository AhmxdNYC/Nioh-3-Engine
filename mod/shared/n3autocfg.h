// TASK #197722 (human #197717, rule #197699): automatic Mods-menu tabs for other people's mods.
// A mod that is not ours and has no manifest.ini gets a tab built from its own settings file, untouched:
// ini sections / yaml maps -> group headers, keys -> rows, comments -> help. Edits change only the value bytes of
// that one key; every other byte of their file (comments, order, spacing, line ends, BOM) stays as it was.
// Pure (no Win32): the menu side (menu/modtabs.h) does the file reads/writes; tests: mod/shared/tests/autocfg_test.cpp.
#pragma once
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace n3ac {

enum Kind { kHeader = 0, kBool = 1, kInt = 2, kFloat = 3, kEnum = 4, kText = 5 };

struct Item {
    Kind kind = kText;
    std::string group;  // ini section, or yaml parent path "a > b"
    std::string key;    // key as written in the file
    std::string label;  // shown row text
    std::string help;   // comment text near the key
    std::string value;  // value bytes as written (no inline comment, no trailing spaces)
    std::vector<std::string> options;  // kEnum: the words its comment lists
    std::vector<std::string> optionLabels;  // optional display names parallel to options (e.g. hex skill catalog)
    size_t vpos = 0, vlen = 0;          // value bytes in the file text
    int nth = 0;                        // nth item with the same group+key (duplicate keys stay apart)
};

constexpr size_t kMaxItems = 512;
constexpr size_t kMaxLabel = 44;
constexpr size_t kMaxHelp = 300;

namespace detail {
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
inline bool StartsI(const std::string& s, const char* p) {
    const std::string l = Lower(s);
    return l.rfind(p, 0) == 0;
}
inline bool EndsI(const std::string& s, const char* p) {
    const std::string l = Lower(s);
    const size_t n = std::char_traits<char>::length(p);
    return l.size() >= n && l.compare(l.size() - n, n, p) == 0;
}
// "EnableSuperArmor" -> "Enable Super Armor", "spirit_hold" -> "Spirit hold"
inline std::string Humanize(const std::string& key) {
    std::string out;
    for (size_t i = 0; i < key.size(); ++i) {
        char c = key[i];
        if (c == '_' || c == '-' || c == '.') { if (!out.empty() && out.back() != ' ') out.push_back(' '); continue; }
        const bool up = std::isupper((unsigned char)c) != 0;
        if (up && i > 0 && !out.empty() && out.back() != ' ') {
            const char p = key[i - 1];
            const bool nextLow = i + 1 < key.size() && std::islower((unsigned char)key[i + 1]);
            if (std::islower((unsigned char)p) || std::isdigit((unsigned char)p) || (std::isupper((unsigned char)p) && nextLow)) out.push_back(' ');
        }
        out.push_back(c);
    }
    if (!out.empty()) out[0] = (char)std::toupper((unsigned char)out[0]);
    if (out.size() > kMaxLabel) out.resize(kMaxLabel);
    return out;
}
inline bool IsIdentStart(char c) { return std::isalpha((unsigned char)c) || c == '_'; }
inline bool IsIdent(char c) { return std::isalnum((unsigned char)c) || c == '_' || c == '.'; }
// words written as "Word = text" in a comment (enum choices)
inline std::vector<std::string> Choices(const std::string& help) {
    std::vector<std::string> out;
    for (size_t i = 0; i < help.size(); ++i) {
        if (!IsIdentStart(help[i]) || (i > 0 && IsIdent(help[i - 1]))) continue;
        size_t j = i;
        while (j < help.size() && IsIdent(help[j])) ++j;
        size_t k = j;
        while (k < help.size() && help[k] == ' ') ++k;
        if (k > j && k < help.size() && help[k] == '=' && k + 1 < help.size() && help[k + 1] == ' ') {
            const std::string w = help.substr(i, j - i);
            bool dup = false;
            for (auto& o : out) dup = dup || o == w;
            if (!dup) out.push_back(w);
        }
        i = j;
    }
    return out;
}
inline bool IsInt(const std::string& v) {
    size_t i = (v.size() && (v[0] == '-' || v[0] == '+')) ? 1 : 0;
    if (i >= v.size() || v.size() > 10) return false;
    for (; i < v.size(); ++i) if (!std::isdigit((unsigned char)v[i])) return false;
    return true;
}
inline bool IsFloat(const std::string& v) {
    size_t i = (v.size() && (v[0] == '-' || v[0] == '+')) ? 1 : 0;
    int digits = 0, dots = 0;
    for (; i < v.size(); ++i) {
        if (std::isdigit((unsigned char)v[i])) ++digits;
        else if (v[i] == '.') ++dots;
        else if ((v[i] == 'f' || v[i] == 'F') && i + 1 == v.size()) {}
        else return false;
    }
    return digits > 0 && dots == 1;
}
inline bool BoolWord(const std::string& v) {
    const std::string l = Lower(v);
    return l == "true" || l == "false" || l == "on" || l == "off" || l == "yes" || l == "no";
}
inline bool BoolKey(const std::string& key, const std::string& help) {
    // a word of the key (camelCase / snake_case split) that names an on/off switch
    static const char* const words[] = {"enable", "enabled", "disable", "disabled", "use", "show", "hide", "allow", "skip",
                                        "force", "only", "bypass", "toggle", "is", "has", "no"};
    std::string w;
    const std::string h = Humanize(key) + " ";
    for (char c : h) {
        if (c != ' ') { w.push_back((char)std::tolower((unsigned char)c)); continue; }
        for (auto x : words) if (w == x) return true;
        w.clear();
    }
    const std::string l = Lower(help);
    return (l.find("1 = ") != std::string::npos && l.find("0 = ") != std::string::npos) ||
           l.find("0 to disable") != std::string::npos || l.find("1 to enable") != std::string::npos;
}
// The comment as the row name when the key is a cut-down slug of it ("living_weapon_on_mid_s" + "CT 342 Living Weapon
// on mid L2+S" -> "Living Weapon on mid L2+S"): the key's letters appear, in order and adjacent, in the comment.
inline std::string LabelFromComment(const std::string& key, const std::string& comment) {
    std::string k, c;
    std::vector<size_t> at;
    for (char ch : key) if (std::isalnum((unsigned char)ch)) k.push_back((char)std::tolower((unsigned char)ch));
    for (size_t i = 0; i < comment.size(); ++i)
        if (std::isalnum((unsigned char)comment[i])) { c.push_back((char)std::tolower((unsigned char)comment[i])); at.push_back(i); }
    if (k.size() < 6) return "";
    const size_t f = c.find(k);
    if (f == std::string::npos) return "";
    std::string out = Trim(comment.substr(at[f]));
    if (out.size() > kMaxLabel) out.resize(kMaxLabel);
    return out;
}
inline void Classify(Item& it) {
    const std::string& v = it.value;
    it.options = Choices(it.help);
    bool inOpts = false;
    for (auto& o : it.options) inOpts = inOpts || o == v;
    if (BoolWord(v)) it.kind = kBool;
    else if ((v == "0" || v == "1") && BoolKey(it.key, it.help)) it.kind = kBool;
    else if (IsInt(v)) it.kind = kInt;
    else if (IsFloat(v)) it.kind = kFloat;
    else if (inOpts && it.options.size() >= 2) it.kind = kEnum;
    else it.kind = kText;
    if (it.kind != kEnum) it.options.clear();
}
inline bool IsHex4(const std::string& v) {
    if (v.size() != 4) return false;
    for (char c : v) if (!std::isxdigit((unsigned char)c)) return false;
    return true;
}
inline std::string ReplaceUtf8Arrows(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (size_t i = 0; i < s.size();) {
        if (i + 2 < s.size() && (unsigned char)s[i] == 0xE2 && (unsigned char)s[i + 1] == 0x86) {
            const unsigned char b2 = (unsigned char)s[i + 2];
            if (b2 == 0x91) { out += "Up+"; i += 3; continue; }
            if (b2 == 0x93) { out += "Down+"; i += 3; continue; }
            if (b2 == 0x90) { out += "Left+"; i += 3; continue; }
            if (b2 == 0x92) { out += "Right+"; i += 3; continue; }
            if (b2 == 0x94) { out += "Side+"; i += 3; continue; }
        }
        out.push_back(s[i++]);
    }
    return out;
}
// Parses a commented catalog line like "62BE  Sword Ki   anim 139C  G+J, L2" -> ("62BE", "Sword Ki")
inline bool ParseCatalogLine(const std::string& comment, std::string& idOut, std::string& nameOut) {
    const std::string c = Trim(comment);
    if (c.size() < 7 || !IsHex4(c.substr(0, 4)) || c[4] != ' ' || c[5] != ' ') return false;
    size_t a = 4;
    while (a < c.size() && c[a] == ' ') ++a;
    if (a >= c.size()) return false;
    size_t end = c.find("  ", a);
    if (end == std::string::npos) end = c.size();
    std::string nm = Trim(c.substr(a, end - a));
    if (nm.empty()) return false;
    if (nm == "?") nm = "Move " + c.substr(0, 4);
    idOut = c.substr(0, 4);
    nameOut = nm;
    return true;
}
// Extracts "default: <HEX4> <Name>" and "also: <HEX4> <Name>" pairs from an inline YAML comment.
inline void ParseInlineHexPairs(const std::string& comment, std::vector<std::pair<std::string, std::string>>& out) {
    const std::string l = Lower(comment);
    for (const char* tag : {"default:", "also:"}) {
        const size_t tlen = std::char_traits<char>::length(tag);
        size_t p = 0;
        while ((p = l.find(tag, p)) != std::string::npos) {
            size_t a = p + tlen;
            while (a < comment.size() && comment[a] == ' ') ++a;
            if (a + 4 <= comment.size() && IsHex4(comment.substr(a, 4)) &&
                (a + 4 == comment.size() || comment[a + 4] == ' ')) {
                const std::string id = comment.substr(a, 4);
                size_t na = a + 4;
                while (na < comment.size() && comment[na] == ' ') ++na;
                size_t ne = comment.size();
                for (const char* stop : {"   ", "  also:", "  default:", " [L2_RENAME"}) {
                    const size_t sp = comment.find(stop, na);
                    if (sp != std::string::npos && sp < ne) ne = sp;
                }
                std::string nm = Trim(comment.substr(na, ne - na));
                // Strip trailing parenthetical tag like "(Hayabusa item)" to keep labels crisp in value column
                const size_t par = nm.find(" (");
                if (par != std::string::npos && par >= 3) nm = Trim(nm.substr(0, par));
                if (!nm.empty()) out.push_back({id, nm});
            }
            p = a;
        }
    }
}
// Extracts the leading slot label before "default:", "also:", or "[L2_RENAME" from a catalog-style inline comment.
inline std::string SlotLabelFromComment(const std::string& comment) {
    if (comment.empty()) return "";
    size_t cut = comment.size();
    for (const char* stop : {"   ", " default:", " also:", " [L2_RENAME"}) {
        const size_t sp = comment.find(stop);
        if (sp != std::string::npos && sp < cut) cut = sp;
    }
    std::string s = Trim(ReplaceUtf8Arrows(comment.substr(0, cut)));
    if (s.size() > kMaxLabel) s.resize(kMaxLabel);
    return s;
}
inline bool TryClassifyHexCatalog(Item& it, const std::string& inl,
                                  const std::vector<std::pair<std::string, std::string>>& groupCatalog) {
    if (!(it.value == "0" || IsHex4(it.value))) return false;
    std::vector<std::pair<std::string, std::string>> inlPairs;
    ParseInlineHexPairs(inl, inlPairs);
    if (groupCatalog.empty() && inlPairs.empty()) return false;
    auto addOpt = [&](const std::string& id, const std::string& label) {
        const std::string lid = Lower(id);
        for (size_t i = 0; i < it.options.size(); ++i) {
            if (Lower(it.options[i]) == lid) {
                if (it.optionLabels[i] == it.options[i] && !label.empty()) it.optionLabels[i] = label;
                return;
            }
        }
        it.options.push_back(id);
        it.optionLabels.push_back(label.empty() ? id : label);
    };
    addOpt("0", "Off");
    for (const auto& p : inlPairs) addOpt(p.first, p.second);
    for (const auto& p : groupCatalog) addOpt(p.first, p.second);
    if (it.value != "0") addOpt(it.value, it.value);
    if (it.options.size() < 2) { it.options.clear(); it.optionLabels.clear(); return false; }
    it.kind = kEnum;
    const std::string sl = SlotLabelFromComment(inl);
    if (!sl.empty()) it.label = sl;
    return true;
}
inline void AddHelp(std::string& block, const std::string& line) {
    if (block.size() >= kMaxHelp) return;
    if (!block.empty()) block.push_back(' ');
    block += line;
    if (block.size() > kMaxHelp) block.resize(kMaxHelp);
}
inline void Finish(std::vector<Item>& out) {
    for (size_t i = 0; i < out.size(); ++i) {
        int n = 0;
        for (size_t j = 0; j < i; ++j) n += out[j].kind != kHeader && out[j].group == out[i].group && out[j].key == out[i].key;
        out[i].nth = n;
    }
    // Enrich hex-catalog optionLabels across sibling items in the same group (e.g. L2Q_mid: 6610 named on Q_up_mid's default:)
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i].kind != kEnum || out[i].optionLabels.size() != out[i].options.size()) continue;
        for (size_t oi = 0; oi < out[i].options.size(); ++oi) {
            if (out[i].optionLabels[oi] != out[i].options[oi]) continue;
            const std::string lid = Lower(out[i].options[oi]);
            for (size_t j = 0; j < out.size(); ++j) {
                if (out[j].group != out[i].group || out[j].kind != kEnum || out[j].optionLabels.size() != out[j].options.size()) continue;
                bool found = false;
                for (size_t oj = 0; oj < out[j].options.size(); ++oj) {
                    if (Lower(out[j].options[oj]) == lid && out[j].optionLabels[oj] != out[j].options[oj]) {
                        out[i].optionLabels[oi] = out[j].optionLabels[oj];
                        found = true;
                        break;
                    }
                }
                if (found) break;
            }
        }
    }
}
// value end: before an inline comment (whitespace then ';' or '#') and trailing spaces
inline size_t ValueEnd(const std::string& t, size_t a, size_t e, bool yaml, std::string& comment) {
    bool q = false;
    char qc = 0;
    for (size_t i = a; i < e; ++i) {
        const char c = t[i];
        if (yaml && (c == '"' || c == '\'') && (i == a || q)) { if (!q) { q = true; qc = c; } else if (c == qc) q = false; continue; }
        if (q) continue;
        if ((c == '#' || (!yaml && c == ';')) && i > a && (t[i - 1] == ' ' || t[i - 1] == '\t')) {
            comment = Trim(t.substr(i + 1, e - i - 1));
            e = i;
            break;
        }
    }
    while (e > a && (t[e - 1] == ' ' || t[e - 1] == '\t')) --e;
    return e;
}
// "; Type: number" tells Mod Forge what a setting is (launcher/forge-core/SettingKinds.cs): no help text.
inline bool TypeNote(const std::string& comment) {
    const std::string l = Lower(comment);
    if (l.rfind("type:", 0) != 0) return false;
    const std::string v = Trim(l.substr(5));
    return v == "number" || v == "switch" || v == "text";
}
}  // namespace detail

// INI: [Section] -> header item, key=value -> row. Lines starting ';' or '#' are comments (help for the next key).
inline std::vector<Item> ParseIni(const std::string& t) {
    using namespace detail;
    std::vector<Item> out;
    std::string section, block;
    size_t pos = (t.size() >= 3 && (unsigned char)t[0] == 0xEF && (unsigned char)t[1] == 0xBB && (unsigned char)t[2] == 0xBF) ? 3 : 0;
    while (pos < t.size() && out.size() < kMaxItems) {
        size_t eol = t.find('\n', pos);
        if (eol == std::string::npos) eol = t.size();
        size_t e = eol;
        if (e > pos && t[e - 1] == '\r') --e;
        size_t a = pos;
        while (a < e && (t[a] == ' ' || t[a] == '\t')) ++a;
        if (a == e) block.clear();
        else if (t[a] == ';' || t[a] == '#') {
            std::string c = Trim(t.substr(a + 1, e - a - 1));
            const bool rule = c.find_first_not_of("=-*#;~ ") == std::string::npos;
            if (!rule && !TypeNote(c)) AddHelp(block, c);
        } else if (t[a] == '[') {
            const size_t rb = t.find(']', a);
            if (rb != std::string::npos && rb < e) {
                section = Trim(t.substr(a + 1, rb - a - 1));
                Item h;
                h.kind = kHeader;
                h.group = section;
                h.label = "-- " + section + " --";
                h.help = block;
                out.push_back(h);
            }
            block.clear();
        } else {
            const size_t eq = t.find('=', a);
            if (eq != std::string::npos && eq < e) {
                Item it;
                it.group = section;
                it.key = Trim(t.substr(a, eq - a));
                size_t va = eq + 1;
                while (va < e && (t[va] == ' ' || t[va] == '\t')) ++va;
                std::string inl;
                const size_t ve = ValueEnd(t, va, e, false, inl);
                it.vpos = va;
                it.vlen = ve - va;
                it.value = t.substr(va, ve - va);
                it.help = inl.empty() ? block : block.empty() ? inl : block + " " + inl;
                if (it.help.size() > kMaxHelp) it.help.resize(kMaxHelp);
                it.label = Humanize(it.key);
                if (!it.key.empty()) { Classify(it); out.push_back(it); }
            }
            block.clear();
        }
        pos = eol + 1;
    }
    Finish(out);
    return out;
}

// YAML (block maps only): "key:" alone opens a group, "key: value  # comment" is a row. Lists and flow maps are skipped.
inline std::vector<Item> ParseYaml(const std::string& t) {
    using namespace detail;
    std::vector<Item> out;
    std::vector<std::pair<size_t, std::string>> stack;  // indent, key
    std::vector<std::pair<std::string, std::string>> groupCatalog;  // per-group hex ID -> display name
    std::string block;
    size_t pos = (t.size() >= 3 && (unsigned char)t[0] == 0xEF && (unsigned char)t[1] == 0xBB && (unsigned char)t[2] == 0xBF) ? 3 : 0;
    auto path = [&]() {
        std::string p;
        for (auto& s : stack) { if (!p.empty()) p += " > "; p += s.second; }
        return p;
    };
    while (pos < t.size() && out.size() < kMaxItems) {
        size_t eol = t.find('\n', pos);
        if (eol == std::string::npos) eol = t.size();
        size_t e = eol;
        if (e > pos && t[e - 1] == '\r') --e;
        size_t a = pos;
        while (a < e && t[a] == ' ') ++a;
        const size_t ind = a - pos;
        pos = eol + 1;
        if (a == e) { block.clear(); continue; }
        if (t[a] == '#') {
            const std::string ctext = Trim(t.substr(a + 1, e - a - 1));
            std::string cid, cname;
            if (!stack.empty() && ParseCatalogLine(ctext, cid, cname)) {
                groupCatalog.push_back({cid, cname});
            } else {
                AddHelp(block, ctext);
            }
            continue;
        }
        if (t[a] == '-' || t[a] == '\t' || t[a] == '{' || t[a] == '[' || t[a] == '%') { block.clear(); continue; }
        // key: find ':' followed by space or line end, outside quotes
        size_t colon = std::string::npos;
        for (size_t i = a; i < e; ++i) {
            if (t[i] == '"' || t[i] == '\'') break;
            if (t[i] == ':' && (i + 1 == e || t[i + 1] == ' ')) { colon = i; break; }
        }
        if (colon == std::string::npos) { block.clear(); continue; }
        const size_t prevDepth = stack.size();
        while (!stack.empty() && stack.back().first >= ind) stack.pop_back();
        if (stack.size() < prevDepth && stack.empty()) groupCatalog.clear();
        const std::string key = Trim(t.substr(a, colon - a));
        size_t va = colon + 1;
        while (va < e && t[va] == ' ') ++va;
        std::string inl;
        const size_t ve = (va < e && t[va] == '#') ? va : ValueEnd(t, va, e, true, inl);
        if (va < e && t[va] == '#') inl = Trim(t.substr(va + 1, e - va - 1));
        if (ve == va) {  // a map: group header
            if (stack.empty()) groupCatalog.clear();
            stack.push_back({ind, key});
            Item h;
            h.kind = kHeader;
            h.group = path();
            h.key = key;
            h.label = "-- " + Humanize(key) + " --";
            h.help = inl.empty() ? block : inl;
            out.push_back(h);
            block.clear();
            continue;
        }
        Item it;
        it.group = path();
        it.key = key;
        it.vpos = va;
        it.vlen = ve - va;
        it.value = t.substr(va, ve - va);
        it.help = inl.empty() ? block : inl;
        if (it.help.size() > kMaxHelp) it.help.resize(kMaxHelp);
        const std::string named = LabelFromComment(key == "enabled" && !stack.empty() ? stack.back().second : key, inl);
        it.label = !named.empty() ? (key == "enabled" ? named.substr(0, kMaxLabel - 6) + " (all)" : named)
                                  : Humanize(key == "enabled" && !stack.empty() ? stack.back().second + " (all)" : key);
        if (it.value == "|" || it.value == ">" || it.value[0] == '&' || it.value[0] == '*' || it.value[0] == '{' || it.value[0] == '[') { block.clear(); continue; }
        if (!TryClassifyHexCatalog(it, inl, groupCatalog)) Classify(it);
        out.push_back(it);
        block.clear();
    }
    Finish(out);
    return out;
}

inline bool IsYamlName(const std::string& file) { return detail::EndsI(file, ".yaml") || detail::EndsI(file, ".yml"); }
inline std::vector<Item> Parse(const std::string& text, const std::string& fileName) {
    return IsYamlName(fileName) ? ParseYaml(text) : ParseIni(text);
}

inline bool Editable(const Item& it) { return it.kind == kBool || it.kind == kInt || it.kind == kFloat || it.kind == kEnum; }

// The next value for Left (dir < 0), Right (dir > 0) or A (dir == 0: flips a toggle). "" = no change.
inline std::string Next(const Item& it, int dir) {
    using namespace detail;
    const std::string& v = it.value;
    switch (it.kind) {
        case kBool: {
            static const char* const pairs[][2] = {{"0", "1"}, {"false", "true"}, {"off", "on"}, {"no", "yes"}};
            const std::string l = Lower(v);
            for (auto& p : pairs) {
                const bool isOn = l == p[1];
                if (l != p[0] && !isOn) continue;
                const bool want = dir > 0 ? true : dir < 0 ? false : !isOn;
                if (want == isOn) return "";
                std::string r = want ? p[1] : p[0];
                if (!v.empty() && std::isupper((unsigned char)v[0])) {
                    const bool all = v.size() > 1 && std::isupper((unsigned char)v[1]);
                    for (size_t i = 0; i < r.size(); ++i) if (i == 0 || all) r[i] = (char)std::toupper((unsigned char)r[i]);
                }
                return r;
            }
            return "";
        }
        case kInt: {
            if (dir == 0) return "";
            const long long x = std::atoll(v.c_str());
            const long long ax = x < 0 ? -x : x;
            long long step = 1;
            if (ax >= 100) { step = 1; for (long long m = ax; m >= 100; m /= 10) step *= 10; }
            char b[32];
            snprintf(b, sizeof b, "%lld", x + (dir > 0 ? step : -step));
            return (v[0] == '+' && b[0] != '-') ? std::string("+") + b : std::string(b);
        }
        case kFloat: {
            if (dir == 0) return "";
            const size_t dot = v.find('.');
            size_t dec = 0;
            for (size_t i = dot + 1; i < v.size() && std::isdigit((unsigned char)v[i]); ++i) ++dec;
            const bool suf = !v.empty() && (v.back() == 'f' || v.back() == 'F');
            const double x = std::atof(v.c_str());
            double step = std::pow(10.0, -(double)(dec < 2 ? dec : 2));
            if (dec == 0) step = 1;
            const double ax = std::fabs(x);
            if (ax >= 10) { const double big = std::pow(10.0, std::floor(std::log10(ax)) - 1); if (big > step) step = big; }
            double nx = x + (dir > 0 ? step : -step);
            if (std::fabs(nx) < step / 2) nx = 0;
            char b[48];
            snprintf(b, sizeof b, "%.*f", (int)dec, nx);
            std::string r = b;
            if (suf) r.push_back(v.back());
            return r;
        }
        case kEnum: {
            if (it.options.empty()) return "";
            size_t i = 0;
            const std::string lv = Lower(v);
            while (i < it.options.size() && Lower(it.options[i]) != lv) ++i;
            const size_t n = it.options.size();
            const size_t ni = i >= n ? 0 : dir < 0 ? (i + n - 1) % n : (i + 1) % n;
            return it.options[ni] == v ? "" : it.options[ni];
        }
        default: return "";
    }
}

// Writes nv as the value of the item matching want (group, key, nth) in text. Only those value bytes change.
// false when the key is gone from the file (the mod rewrote it) or nv is empty.
inline bool SetValue(std::string& text, const std::string& fileName, const Item& want, const std::string& nv) {
    if (nv.empty() || nv.find_first_of("\r\n") != std::string::npos) return false;
    for (const Item& it : Parse(text, fileName)) {
        if (it.kind == kHeader || it.group != want.group || it.key != want.key || it.nth != want.nth) continue;
        text.replace(it.vpos, it.vlen, nv);
        return true;
    }
    return false;
}

// Text shown in the value column.
inline std::string Shown(const Item& it) {
    switch (it.kind) {
        case kHeader: return "";
        case kBool: {
            const std::string l = detail::Lower(it.value);
            return (l == "1" || l == "true" || l == "on" || l == "yes") ? "[ON]" : "[OFF]";
        }
        case kInt: case kFloat: return "< " + it.value + " >";
        case kEnum: {
            std::string shown = it.value;
            if (it.optionLabels.size() == it.options.size()) {
                const std::string lv = detail::Lower(it.value);
                for (size_t i = 0; i < it.options.size(); ++i) {
                    if (detail::Lower(it.options[i]) == lv) { shown = it.optionLabels[i]; break; }
                }
            }
            if (shown.size() > 28) shown = shown.substr(0, 27) + "~";
            return "< " + shown + " >";
        }
        default: {
            std::string s = it.value;
            if (s.size() > 20) s = s.substr(0, 19) + "~";
            return s;
        }
    }
}

}  // namespace n3ac
