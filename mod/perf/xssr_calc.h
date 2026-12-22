// xssr_calc.h - #67772 XSSR: the RLR table offset read from ApplySsrQuality's own lookup bytes. Pure, no game access:
// tests/extraperf_harness.cpp checks it with the site bytes of the v2.02 / 3.00.01 / 3.00.02 dumps.
#pragma once
#include <cstdint>
#include <cstring>

namespace extraperf {

// `site` (20 bytes): 48 8B 0D g32 (mov rcx,[rip+g]) / BA 9D 84 3D EF (mov edx,EF3D849D) / 48 8B 89 d32 (mov rcx,[rcx+d32]) /
// E8 (call lookup). Returns d32 (v2.02 530h; 3.00.01 / 3.00.02 538h), or 0 when the bytes differ or d32 is not a plausible
// field offset (8-aligned, 8..0xFFF8).
inline uint32_t SsrTableOffset(const uint8_t* s) {
    static const uint8_t kKey[] = {0xBA, 0x9D, 0x84, 0x3D, 0xEF, 0x48, 0x8B, 0x89};
    if (!s || memcmp(s, "\x48\x8B\x0D", 3) != 0 || memcmp(s + 7, kKey, sizeof kKey) != 0 || s[19] != 0xE8) return 0;
    uint32_t d;
    memcpy(&d, s + 15, 4);
    return (d >= 8 && d <= 0xFFF8 && (d & 7) == 0) ? d : 0;
}

}  // namespace extraperf
