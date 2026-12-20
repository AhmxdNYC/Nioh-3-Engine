// fp_scan.h - Frame Pacing's byte-pattern lookup in the game's executable sections ("48 8B ?? C3" form, ?? = any byte).
// Unique: the address of the one match, 0 when there is none or more than one. Used for the PM probe sites and the
// decrypt wait (pure scan over mapped memory, no game call).
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdlib>

namespace fpscan {

inline int Parse(const char* s, uint8_t* b, uint8_t* m, int cap) {
    int n = 0;
    while (*s && n < cap) {
        while (*s == ' ') ++s;
        if (!*s) break;
        if (s[0] == '?') {
            b[n] = 0;
            m[n++] = 0;
            s += s[1] == '?' ? 2 : 1;
        } else {
            char h[3] = {s[0], s[1], 0};
            b[n] = (uint8_t)strtoul(h, nullptr, 16);
            m[n++] = 1;
            s += 2;
        }
    }
    return n;
}

// count = matches seen (stops at 2); returns the first match
inline uintptr_t Find(uintptr_t base, const char* pattern, int* count) {
    uint8_t b[160], m[160];
    const int n = Parse(pattern, b, m, 160);
    if (count) *count = 0;
    if (!base || n <= 0) return 0;
    auto dos = (const IMAGE_DOS_HEADER*)base;
    auto nt = (const IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    uintptr_t first = 0;
    int hits = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections && hits < 2; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || (sec->Characteristics & IMAGE_SCN_MEM_DISCARDABLE)) continue;
        const uint8_t* p = (const uint8_t*)(base + sec->VirtualAddress);
        const size_t len = sec->Misc.VirtualSize;
        __try {
            for (size_t k = 0; k + (size_t)n <= len && hits < 2; ++k) {
                if (m[0] && p[k] != b[0]) continue;
                int j = 1;
                while (j < n && (!m[j] || p[k + j] == b[j])) ++j;
                if (j == n) {
                    if (!hits) first = (uintptr_t)(p + k);
                    ++hits;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    if (count) *count = hits;
    return first;
}

inline uintptr_t Unique(uintptr_t base, const char* pattern) {
    int c = 0;
    const uintptr_t a = Find(base, pattern, &c);
    return c == 1 ? a : 0;
}

}  // namespace fpscan
