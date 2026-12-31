// code_settle.h - "may the game code still be encrypted?" for the pattern lookups (gamerva_impl.h, common/gamerva.h). C and C++.
// The Steam wrapper decrypts .text in place before the game's own entry point runs. A lookup made before that finds nothing, and
// that must not be remembered as "this build does not have it". 256 blocks of 16 bytes spread over the code section (first and
// last block included) answer two questions in a few microseconds, without a whole-exe scan:
//   encrypted  the bytes are spread evenly over all 256 values. Real code never is: 00, 48, CC, FF... stand out many times over.
//   id         a hash of the blocks. A miss is worth scanning for again only when the id has changed since.
// No build number and no address is involved.
#pragma once
#include <windows.h>
#include <stddef.h>
#include <stdint.h>

#define N3CS_BLOCKS 256u
#define N3CS_BLOCK 16u
// Readable code that has not changed for this long is not being decrypted any more: from then on it is sampled at most once per
// clock tick (~16 ms), so a lookup that misses every frame costs next to nothing. Before that every lookup of a miss samples
// (microseconds): the last try right after a decrypt wait must see the code as it is now, not as it was a moment ago.
#define N3CS_STABLE_MS 2000u

typedef struct N3CodeSample {
    uint32_t id;    // never 0
    int encrypted;  // 1 = nothing can be found yet
} N3CodeSample;

// unreadable code counts as encrypted: nothing can be found in it now
static __declspec(noinline) N3CodeSample n3cs_sample(const uint8_t* p, size_t n) {
    N3CodeSample s = {1u, 0};
    uint32_t count[256] = {0};
    uint32_t h = 0x811C9DC5u, total = 0, most = 0;
    if (!p || n < N3CS_BLOCK) return s;
    __try {
        for (uint32_t k = 0; k < N3CS_BLOCKS; ++k) {
            const uint8_t* b = p + (size_t)(((uint64_t)(n - N3CS_BLOCK) * k) / (N3CS_BLOCKS - 1u));
            for (uint32_t j = 0; j < N3CS_BLOCK; ++j) {
                h = (h ^ b[j]) * 0x01000193u;
                ++count[b[j]];
                ++total;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s.encrypted = 1;
        return s;
    }
    for (int v = 0; v < 256; ++v)
        if (count[v] > most) most = count[v];
    s.id = h ? h : 1u;
    // even spread = total / 256 (16) of each value, about 30 for the most common one; code has hundreds of 00
    s.encrypted = n >= 0x10000u && most < 4u * total / 256u;
    return s;
}
