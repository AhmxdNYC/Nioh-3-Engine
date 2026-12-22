// dg_scan.h - Diagnostics' byte-pattern lookup in the game's executable sections ("48 8B ?? C3" form, ?? = any byte). Pure scan
// over mapped memory, no game call. Used for the decrypt wait, the marker / job-timing sites (dg_sites.cpp) and the asset log.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace dgscan {

constexpr int kMaxBytes = 320;

// bytes parsed; 0 = malformed or too long (never a silently cut pattern)
inline int Parse(const char* s, uint8_t* b, uint8_t* m) {
    int n = 0;
    for (;;) {
        while (*s == ' ') ++s;
        if (!*s) return n;
        if (n == kMaxBytes || !s[1]) return 0;
        if (s[0] == '?') {
            b[n] = 0;
            m[n++] = 0;
        } else {
            const char h[3] = {s[0], s[1], 0};
            char* end = nullptr;
            b[n] = (uint8_t)strtoul(h, &end, 16);
            if (end != h + 2) return 0;
            m[n++] = 1;
        }
        s += 2;
    }
}

// The address of the one match in [lo, lo + len); hits counts up to 2.
inline uintptr_t FindIn(const uint8_t* lo, size_t len, const uint8_t* b, const uint8_t* m, int n, int& hits, uintptr_t first) {
    for (size_t k = 0; k + (size_t)n <= len && hits < 2; ++k) {
        if (m[0] && lo[k] != b[0]) continue;
        int j = 1;
        while (j < n && (!m[j] || lo[k + j] == b[j])) ++j;
        if (j < n) continue;
        if (!hits++) first = (uintptr_t)(lo + k);
    }
    return first;
}

struct Range {
    uint8_t* p;
    size_t n;
};
// The exe's code, only what can be read now.
inline std::vector<Range> ExecRanges(uintptr_t base) {
    std::vector<Range> out;
    const auto* nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    constexpr DWORD kReadable = PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY | PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || (sec->Characteristics & IMAGE_SCN_MEM_DISCARDABLE)) continue;
        uint8_t* p = (uint8_t*)(base + sec->VirtualAddress);
        uint8_t* const end = p + sec->Misc.VirtualSize;
        MEMORY_BASIC_INFORMATION m{};
        while (p < end && VirtualQuery(p, &m, sizeof m)) {
            uint8_t* const stop = (uint8_t*)m.BaseAddress + m.RegionSize < end ? (uint8_t*)m.BaseAddress + m.RegionSize : end;
            if (m.State == MEM_COMMIT && (m.Protect & kReadable) && !(m.Protect & PAGE_GUARD)) {
                if (!out.empty() && out.back().p + out.back().n == p) out.back().n += (size_t)(stop - p);
                else out.push_back({p, (size_t)(stop - p)});
            }
            p = stop;
        }
    }
    return out;
}

// The address of the one match in the exe's code, 0 when there is none or more than one.
inline uintptr_t Unique(uintptr_t base, const char* pattern) {
    uint8_t b[kMaxBytes], m[kMaxBytes];
    const int n = Parse(pattern, b, m);
    if (!base || n <= 0) return 0;
    const auto* nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    uintptr_t first = 0;
    int hits = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections && hits < 2; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || (sec->Characteristics & IMAGE_SCN_MEM_DISCARDABLE)) continue;
        __try {
            first = FindIn((const uint8_t*)(base + sec->VirtualAddress), sec->Misc.VirtualSize, b, m, n, hits, first);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return hits == 1 ? first : 0;
}

}  // namespace dgscan
