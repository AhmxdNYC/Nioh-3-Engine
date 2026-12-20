// pso_calc.h - the Pso tool's pure parts (no Windows, no D3D12): pointer tables, shader-set hashes, the observer order and the
// route bookkeeping. Tested by tests/pso_calc_test.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace psocalc {

// Both pointer tables (PSO -> bind entry, PSO -> shader-set id) are open-addressing: Fibonacci hash of p >> 4, linear probing,
// at most kProbes slots looked at (the hash and step perf/psoswap.cpp used since rewrite M5 F8).
constexpr int kProbes = 64;
template <uint32_t kTab>
inline uint32_t PtrPos(uintptr_t p) { return (uint32_t)(((p >> 4) * 0x9E3779B97F4A7C15ull) >> 40) & (kTab - 1); }
template <uint32_t kTab>
inline uint32_t PtrNext(uint32_t pos) { return (pos + 1) & (kTab - 1); }

// Slot of p in tab (key read through key(i)): the slot holding p, else the first empty slot on its probe path, else -1 (full).
// found = the slot holds p.
template <uint32_t kTab, class KeyAt>
inline int PtrFind(uintptr_t p, KeyAt key, bool& found) {
    found = false;
    uint32_t pos = PtrPos<kTab>(p);
    for (int probe = 0; probe < kProbes; ++probe, pos = PtrNext<kTab>(pos)) {
        const uintptr_t q = key(pos);
        if (q == p) { found = true; return (int)pos; }
        if (!q) return (int)pos;
    }
    return -1;
}

// FNV-1a over a shader set (stage + key of every stage, in desc order): the set's identity.
inline uint64_t SetHash(int n, const uint8_t* stages, const uint64_t (*keys)[3]) {
    uint64_t h = 0xCBF29CE484222325ull;
    auto mix = [&](uint64_t v) { h = (h ^ v) * 0x100000001B3ull; };
    for (int i = 0; i < n; ++i) {
        mix(stages[i]);
        mix(keys[i][0]);
        mix(keys[i][1]);
        mix(keys[i][2]);
    }
    return h;
}

// Observer order: insertion index for a new entry with `order` among n entries sorted by order (ties: registration order).
template <class OrderAt>
inline int InsertAt(int n, int order, OrderAt at) {
    int i = n;
    while (i > 0 && at(i - 1) > order) --i;
    return i;
}

// Routes: one on/off per owner (case-insensitive, <= 15 chars); the hook binds twins while any route is on.
constexpr int kRouteMax = 8;
struct Routes {
    char name[kRouteMax][16] = {};
    bool on[kRouteMax] = {};
    int n = 0;
};
inline bool SameName(const char* a, const char* b) {
    for (; *a && *b; ++a, ++b) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return false;
    }
    return *a == *b;
}
// Returns how many routes are on after the change; -1 = refused (no owner, or the table is full).
inline int RouteSet(Routes& r, const char* owner, bool on) {
    if (!owner || !*owner) return -1;
    int i = 0;
    while (i < r.n && !SameName(r.name[i], owner)) ++i;
    if (i == r.n) {
        if (r.n >= kRouteMax) return -1;
        size_t k = 0;
        for (; owner[k] && k < sizeof r.name[0] - 1; ++k) r.name[i][k] = owner[k];
        r.name[i][k] = 0;
        ++r.n;
    }
    r.on[i] = on;
    int c = 0;
    for (int j = 0; j < r.n; ++j) c += r.on[j] ? 1 : 0;
    return c;
}

// The twin a bind entry selects: alt while (gate != 0) == pol and alt is set, else base.
inline uintptr_t Pick(uintptr_t base, uintptr_t alt, long gate, int pol) {
    return (alt && ((gate != 0) == (pol != 0))) ? alt : base;
}

}  // namespace psocalc
