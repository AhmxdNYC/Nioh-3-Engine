// mail_scrub_calc.h - finds e-mail addresses for the two report scrubbers (crashupload.cpp, reportsend.cpp), which put "<mail>" in
// their place. Pure, no allocation (crash path). Test: tools/reports/tests/reports_core_test.cpp.
#pragma once
#include <cstddef>

namespace mail_scrub {

inline bool Alnum(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline bool Local(char c) {  // before the @ (any UTF-8 byte counts)
    if (Alnum(c) || (unsigned char)c >= 0x80) return true;
    for (const char* k = "._%+-'"; *k; ++k)
        if (*k == c) return true;
    return false;
}
inline bool Hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

// How many characters at s[i] belong to a JSON escape ("\n", "\u00e9") whose backslash is s[i - 1]: they stay, so that the text
// around the address is still valid JSON.
inline size_t EscapeTail(const char* s, size_t i) {
    size_t slashes = 0;
    while (slashes < i && s[i - 1 - slashes] == '\\') ++slashes;
    if (!(slashes & 1)) return 0;
    if (s[i] == 'u' && Hex(s[i + 1]) && Hex(s[i + 2]) && Hex(s[i + 3]) && Hex(s[i + 4])) return 5;
    for (const char* k = "nrtbf"; *k; ++k)
        if (*k == s[i]) return 1;
    return 0;
}

// The address that starts at s[i] of the NUL-terminated s: its length, 0 = none. *keep = characters before it to copy as they are.
inline size_t At(const char* s, size_t i, size_t* keep) {
    *keep = 0;
    if (!Local(s[i]) || (i && Local(s[i - 1]))) return 0;  // only at the start of a word: each word is looked at once
    size_t e = i;
    while (Local(s[e])) ++e;
    if (s[e] != '@') return 0;
    size_t a = i + EscapeTail(s, i);
    if (a >= e) return 0;
    size_t p = e + 1, dot = 0, end = 0;  // the domain: labels, a dot, a last label of two letters or more
    if (s[p] == '.' || s[p] == '-') return 0;
    bool letters = true;
    for (; Alnum(s[p]) || s[p] == '-' || s[p] == '.' || (unsigned char)s[p] >= 0x80; ++p) {
        if (s[p] == '.') { dot = p; letters = true; continue; }
        if ((s[p] >= '0' && s[p] <= '9') || s[p] == '-') letters = false;
        if (dot && letters && p - dot >= 2) end = p + 1;
    }
    if (!end) return 0;
    *keep = a - i;
    return end - a;
}

}  // namespace mail_scrub
