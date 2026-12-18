// Pattern parse + scan over a byte range (pure, testable). "48 8B ?? 05" ; '?' or '??' = wildcard.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <vector>
#include <string>

inline bool sig_parse(const char* s, std::vector<int>& out) {
    out.clear();
    if (!s) return false;
    while (*s) {
        if (*s == ' ') { ++s; continue; }
        if (*s == '?') { out.push_back(-1); ++s; if (*s == '?') ++s; continue; }
        auto hx = [](char c) -> int { if (c >= '0' && c <= '9') return c - '0'; c |= 0x20;
                                      return (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1; };
        int a = hx(s[0]); if (a < 0) return false;
        int b = hx(s[1]); if (b < 0) return false;
        out.push_back(a * 16 + b); s += 2;
    }
    return !out.empty() && out[0] >= 0;
}

inline const uint8_t* sig_find(const uint8_t* p, size_t n, const std::vector<int>& pat) {
    size_t m = pat.size();
    if (!p || m == 0 || n < m) return nullptr;
    for (size_t i = 0; i + m <= n; ++i) {
        if (p[i] != (uint8_t)pat[0]) continue;
        size_t j = 1;
        for (; j < m; ++j) if (pat[j] >= 0 && p[i + j] != (uint8_t)pat[j]) break;
        if (j == m) return p + i;
    }
    return nullptr;
}
