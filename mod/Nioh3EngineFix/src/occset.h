// occset.h - OccCensus (#921): per-request set of node-box keys (open addressing, cleared by a generation bump).
// Add() = 1 first sight in this request, 0 repeat, 2 table full (counted as new by the caller: undercounts repeats).
#pragma once
#include <cstdint>
#include <cstring>

namespace occset {

struct Set {
    uint32_t gen = 0;
    uint32_t stamp[256] = {};
    uint64_t key[256] = {};
    void NewRequest() {
        if (++gen == 0) {
            memset(stamp, 0, sizeof stamp);
            gen = 1;
        }
    }
    int Add(uint64_t k) {
        k |= 1;
        uint32_t h = (uint32_t)(k >> 40) & 255;
        for (int i = 0; i < 256; ++i, h = (h + 1) & 255) {
            if (stamp[h] != gen) {
                stamp[h] = gen;
                key[h] = k;
                return 1;
            }
            if (key[h] == k) return 0;
        }
        return 2;
    }
};

inline uint64_t BoxKey(uint32_t fx, uint32_t fy, uint32_t fz) {
    return ((uint64_t)fx * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)fy * 0xC2B2AE3D27D4EB4Full) ^ ((uint64_t)fz * 0x165667B19E3779F9ull);
}

}  // namespace occset
