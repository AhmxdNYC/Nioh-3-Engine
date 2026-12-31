// of_scan.h - Outfits' byte-pattern lookup in the game's executable sections ("48 8B ?? C3" form, ?? = any byte).
// Pure reads of mapped memory, no game call.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdlib>

namespace ofscan {

struct Pattern {
    uint8_t b[160], m[160];
    int n = 0;
};
inline bool Parse(const char* s, Pattern& p) {
    p.n = 0;
    while (*s) {
        if (*s == ' ') { ++s; continue; }
        if (p.n >= 160) return false;
        if (s[0] == '?') {
            p.b[p.n] = 0;
            p.m[p.n++] = 0;
            s += s[1] == '?' ? 2 : 1;
        } else {
            const char h[3] = {s[0], s[1], 0};
            if (!s[1]) return false;
            p.b[p.n] = (uint8_t)strtoul(h, nullptr, 16);
            p.m[p.n++] = 1;
            s += 2;
        }
    }
    return p.n > 0 && p.m[0];
}
inline int InRange(const Pattern& p, const uint8_t* d, size_t len, int hits, uint8_t** first) {
    __try {
        for (size_t k = 0; k + (size_t)p.n <= len && hits < 2; ++k) {
            if (d[k] != p.b[0]) continue;
            int j = 1;
            while (j < p.n && (!p.m[j] || d[k + j] == p.b[j])) ++j;
            if (j < p.n) continue;
            if (!hits) *first = const_cast<uint8_t*>(d + k);
            ++hits;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return hits;
}
// matches of a signature in the game's code (2 = two or more); *first = the first one
inline int Count(uintptr_t base, const char* sig, uint8_t** first) {
    *first = nullptr;
    Pattern p;
    if (!base || !Parse(sig, p)) return 0;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    int hits = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections && hits < 2; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || (sec->Characteristics & IMAGE_SCN_MEM_DISCARDABLE)) continue;
        hits = InRange(p, reinterpret_cast<const uint8_t*>(base + sec->VirtualAddress), sec->Misc.VirtualSize, hits, first);
    }
    return hits;
}

}  // namespace ofscan
