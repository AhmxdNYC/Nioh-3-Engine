// overlay_list_calc.h - the list of game files a mod replaces through the ASI loader's virtual paths. Pure C++17, no Win32.
// Any mod can use it: Overlay=1 in its manifest.ini and <its folder>\overlay\overlay.txt beside the files. Nothing here knows
// which mod it is or what the files are. Tests: mod/n3engine/tests/overlay_list_test.cpp.
//
//   N3OVERLAY<TAB>1
//   group<TAB>name                                     the lines below belong together: all of its files are served, or none
//   base<TAB>package\root.rdb<TAB>size<TAB>filetime<TAB>crc32   a real game file this group was built from. Another size, or another
//                                                      time and another crc32 (8 hex digits, "-" = not known) = the group is stale
//   count<TAB>archive\*.bin<TAB>45                     how many real files matched when it was built; another number = stale
//   file<TAB>package\root.rdb<TAB>size                 served from <overlay folder>\package\root.rdb; need not exist in the game folder
//   end                                                the last line; a list without it was cut short and is not used
// Paths are relative to the game folder. Lines end in \n or \r\n.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string>
#include <vector>

namespace n3ovl {

struct Base { std::string rel; uint64_t size = 0, time = 0; bool hasCrc = false; uint32_t crc = 0; };
struct Count { std::string pattern; uint32_t n = 0; };
struct File { std::string rel; uint64_t size = 0; };
struct Group { std::string name; std::vector<Base> bases; std::vector<Count> counts; std::vector<File> files; };

constexpr size_t kMaxText = 4u << 20;
constexpr size_t kMaxFiles = 20000;

inline std::string LowerAscii(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return s;
}
// A data file below the game folder, plain ASCII, no way out of it and nothing Windows would run.
inline bool SafeRel(const std::string& r, bool pattern = false) {
    if (r.empty() || r.size() > 160 || r.front() == '\\' || r.back() == '\\' || r.back() == '.' || r.back() == ' ') return false;
    for (char c : r)
        if ((unsigned char)c < 0x21 || (unsigned char)c > 0x7E || c == ':' || c == '/' || c == '"' || c == '<' || c == '>' || c == '|' || c == '?' || (c == '*' && !pattern)) return false;
    if (r.find("..") != std::string::npos || r.find("\\\\") != std::string::npos || r.find(".\\") != std::string::npos) return false;
    if (r.find('\\') == std::string::npos) return false;  // never a file of the game folder itself (the exe, loaders, settings)
    if (pattern) return r.find('*') == std::string::npos || r.find('*') > r.rfind('\\');
    const std::string l = LowerAscii(r);
    const size_t dot = l.rfind('.');
    const std::string ext = dot == std::string::npos || dot < l.rfind('\\') ? std::string() : l.substr(dot);
    for (const char* bad : {".exe", ".dll", ".asi", ".com", ".bat", ".cmd", ".ini", ".sys", ".cxx"}) if (ext == bad) return false;
    return true;
}
inline bool ParseU64(const std::string& s, uint64_t& v) {
    if (s.empty() || s.size() > 19) return false;
    v = 0;
    for (char c : s) { if (c < '0' || c > '9') return false; v = v * 10 + (uint64_t)(c - '0'); }
    return true;
}
inline bool ParseHex8(const std::string& s, uint32_t& v) {
    if (s.size() != 8) return false;
    v = 0;
    for (char c : s) {
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        v = v * 16 + (uint32_t)d;
    }
    return true;
}
// false = the whole list is unusable; err says why.
inline bool Parse(const std::string& text, std::vector<Group>& out, std::string& err) {
    out.clear();
    auto fail = [&](size_t line, const char* what) { err = "line " + std::to_string(line) + ": " + what; out.clear(); return false; };
    size_t a = 0, line = 0, files = 0;
    bool head = false, end = false;
    while (a < text.size()) {
        size_t e = text.find('\n', a);
        if (e == std::string::npos) e = text.size();
        std::string ln = text.substr(a, e - a);
        a = e + 1;
        ++line;
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        if (ln.empty()) continue;
        if (end) return fail(line, "text after the end line");
        std::vector<std::string> f;
        for (size_t p = 0;;) {
            const size_t t = ln.find('\t', p);
            f.push_back(ln.substr(p, t == std::string::npos ? std::string::npos : t - p));
            if (t == std::string::npos) break;
            p = t + 1;
        }
        if (!head) {
            if (f.size() != 2 || f[0] != "N3OVERLAY") return fail(line, "not an overlay list");
            if (f[1] != "1") return fail(line, "made for a newer version");
            head = true;
        } else if (f[0] == "end" && f.size() == 1) {
            end = true;
        } else if (f[0] == "group" && f.size() == 2 && !f[1].empty() && f[1].size() <= 32) {
            for (const Group& g : out) if (g.name == f[1]) return fail(line, "a group twice");
            out.push_back({});
            out.back().name = f[1];
        } else if (out.empty()) {
            return fail(line, "no group yet");
        } else if (f[0] == "base" && f.size() == 5) {
            Base b;
            b.rel = f[1];
            if (!SafeRel(b.rel) || !ParseU64(f[2], b.size) || !ParseU64(f[3], b.time)) return fail(line, "bad base line");
            if (f[4] != "-") { if (!ParseHex8(f[4], b.crc)) return fail(line, "bad crc32"); b.hasCrc = true; }
            out.back().bases.push_back(b);
        } else if (f[0] == "count" && f.size() == 3) {
            Count c;
            uint64_t n = 0;
            c.pattern = f[1];
            if (!SafeRel(c.pattern, true) || !ParseU64(f[2], n) || n > 100000) return fail(line, "bad count line");
            c.n = (uint32_t)n;
            out.back().counts.push_back(c);
        } else if (f[0] == "file" && f.size() == 3) {
            File x;
            x.rel = f[1];
            if (!SafeRel(x.rel) || !ParseU64(f[2], x.size)) return fail(line, "bad file line");
            if (++files > kMaxFiles) return fail(line, "too many files");
            out.back().files.push_back(x);
        } else {
            return fail(line, "unknown line");
        }
    }
    if (!head) return fail(line, "empty list");
    if (!end) return fail(line, "the end line is missing");
    return true;
}
// Is a real file still the one the group was built from? 1 yes, 0 no, -1 only its content can tell (read it, compare the crc32).
inline int SameBase(const Base& b, bool exists, uint64_t size, uint64_t time) {
    if (!exists || size != b.size) return 0;
    if (time == b.time) return 1;
    return b.hasCrc ? -1 : 0;
}
inline const uint32_t* CrcTable() {
    static uint32_t t[256];
    static bool made = false;
    if (!made) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
            t[i] = c;
        }
        made = true;
    }
    return t;
}
// zlib's crc32: start with 0, feed the parts in order
inline uint32_t Crc32(uint32_t crc, const void* data, size_t n) {
    const uint32_t* t = CrcTable();
    const uint8_t* p = (const uint8_t*)data;
    crc = ~crc;
    while (n--) crc = (crc >> 8) ^ t[(crc ^ *p++) & 0xFF];
    return ~crc;
}
}  // namespace n3ovl
