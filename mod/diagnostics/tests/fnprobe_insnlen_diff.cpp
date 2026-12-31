// fnprobe_insnlen_diff.cpp - differential driver for the fnprobe_core.h InsnLen split (ops #160518). Not a game test.
// Build it once per tree (/I that tree's src) and diff the outputs:
//   cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /I C:/tree/mod/Nioh3EngineFix/src fnprobe_insnlen_diff.cpp
// Every 4-byte instruction head (2^32) with 3 different 12-byte tails (zeros, 0xFF, a mixed pattern) goes through
// InsnLen and PrologueLen; the output is a histogram of results plus an FNV-1a hash over every result in order,
// and the first 4000 heads whose result is not -1 (head bytes + length).
#include <cstdio>
#include <cstdint>
#include "fnprobe_core.h"

int main() {
    static const uint8_t tails[3][12] = {
        {0},
        {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},
        {0x24, 0x05, 0x48, 0x89, 0x5C, 0x24, 0x08, 0x0F, 0x10, 0x44, 0x24, 0x40},
    };
    for (int t = 0; t < 3; ++t) {
        uint8_t b[64] = {};
        for (int k = 0; k < 12; ++k) b[4 + k] = tails[t][k];
        for (int k = 16; k < 64; ++k) b[k] = 0x50 + (uint8_t)(k & 7);  // push r: lets PrologueLen walk on
        uint64_t h = 1469598103934665603ull, hp = h;
        long long hist[40] = {}, histP[40] = {};
        int shown = 0;
        for (uint64_t x = 0; x < (1ull << 32); ++x) {
            b[0] = (uint8_t)x, b[1] = (uint8_t)(x >> 8), b[2] = (uint8_t)(x >> 16), b[3] = (uint8_t)(x >> 24);
            const int r = fnprobe::InsnLen(b);
            h = (h ^ (uint8_t)(r + 1)) * 1099511628211ull;
            ++hist[r + 1 < 0 ? 0 : r + 1 > 39 ? 39 : r + 1];
            if (((uint32_t)x * 2654435761u >> 24) == 0x37) {  // PrologueLen on 1 in 256 heads (it calls InsnLen in a loop)
                const int p = fnprobe::PrologueLen(b);
                hp = (hp ^ (uint8_t)(p + 1)) * 1099511628211ull;
                ++histP[p + 1 < 0 ? 0 : p + 1 > 39 ? 39 : p + 1];
            }
            if (r != -1 && shown < 4000 && (x % 1009) == 0) {
                printf("t%d %02X %02X %02X %02X -> %d\n", t, b[0], b[1], b[2], b[3], r);
                ++shown;
            }
        }
        printf("tail %d InsnLen fnv %016llx PrologueLen fnv %016llx\n", t, (unsigned long long)h, (unsigned long long)hp);
        for (int k = 0; k < 40; ++k)
            if (hist[k] || histP[k]) printf("  len %d: %lld  prologue %lld\n", k - 1, hist[k], histP[k]);
    }
    return 0;
}
