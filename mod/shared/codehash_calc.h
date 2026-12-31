// codehash_calc.h - is this piece of game code the one we know, on every game version? FNV-1a over the code, where every 4-byte distance to
// something outside the piece (call / jump rel32, rip operand) is read as zero: those move with each game build while the code stays the
// same. Where a call has to go to a known place, the caller checks that itself.
// tests/test_code_compare_any_build.py checks every Region against the game dumps: the hash, and that `moves` names every such distance.
#pragma once
#include <cstddef>
#include <cstdint>

namespace codehash {

struct Region {
    uint32_t rva, len, fnv;
    uint16_t moves[20];  // offsets of the distances, ascending, ended by 0
};

inline uint32_t Hash(const uint8_t* p, const Region& r) {
    uint32_t h = 0x811C9DC5u;
    size_t k = 0;
    for (uint32_t i = 0; i < r.len; ++i) {
        while (k < 20 && r.moves[k] && i >= r.moves[k] + 4u) ++k;
        const bool skip = k < 20 && r.moves[k] && i >= r.moves[k];
        h = (h ^ (skip ? 0u : p[i])) * 0x01000193u;
    }
    return h;
}
inline bool Is(const uint8_t* p, const Region& r) { return Hash(p, r) == r.fnv; }

}  // namespace codehash
