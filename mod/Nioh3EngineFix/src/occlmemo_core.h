// occlmemo_core.h - direct-mapped memo for the occluder raycast query. No Windows, no game.
// Key is (start xyz, end xyz, two flag qwords, the float, the mode byte). A slot stores the last
// hit-count and the hit bytes. Same key + same bytes = repeat. Same key + different bytes = mismatch.
#pragma once
#include <cstdint>
#include <cstring>

namespace occlmemo {

constexpr unsigned kMaxHits = 16;
constexpr unsigned kRec = 16;
constexpr unsigned kSlots = 1024;

struct Key {
    float start[3];
    float end[3];
    uint64_t flags0;
    uint64_t flags1;
    float param;
    uint8_t mode;
    uint8_t pad[3];
};

struct Finger {
    uint32_t count;
    uint64_t ptrs[kMaxHits];
    uint8_t a[kMaxHits][kRec];
    uint8_t b[kMaxHits][kRec];
};

struct Slot {
    Key key;
    Finger fin;
    uint8_t valid;
};

struct Stats {
    uint64_t calls;
    uint64_t repeat;
    uint64_t miss;
    uint64_t mismatch;
    uint64_t skip;
    uint64_t bad;
    uint64_t collide;
};

inline bool KeyEq(const Key& a, const Key& b) { return memcmp(&a, &b, sizeof(Key)) == 0; }

inline bool FinEq(const Finger& a, const Finger& b) {
    if (a.count != b.count || a.count > kMaxHits) return false;
    if (a.count == 0) return true;
    if (memcmp(a.ptrs, b.ptrs, a.count * sizeof(uint64_t)) != 0) return false;
    if (memcmp(a.a, b.a, a.count * kRec) != 0) return false;
    return memcmp(a.b, b.b, a.count * kRec) == 0;
}

inline uint32_t Hash(const Key& k) {
    uint32_t h = 2166136261u;
    const auto* p = reinterpret_cast<const uint8_t*>(&k);
    for (size_t i = 0; i < sizeof(Key); ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h & (kSlots - 1);
}

// verify == 0 and a stored copy of this key: caller writes *out and skips the raycast.
inline bool LookupSkip(const Slot* slots, const Key& key, int verify, Finger* out) {
    if (verify != 0) return false;
    const Slot& s = slots[Hash(key)];
    if (!s.valid || !KeyEq(s.key, key) || s.fin.count > kMaxHits) return false;
    *out = s.fin;
    return true;
}

enum class Note { Repeat, Mismatch, Miss, Bad };

// Stores the newest fingerprint. A different key already in the slot is a collision (counted, then replaced).
inline Note Store(Slot* slots, Stats& st, const Key& key, const Finger& fin) {
    if (fin.count > kMaxHits) {
        st.bad++;
        return Note::Bad;
    }
    Slot& s = slots[Hash(key)];
    if (!s.valid || !KeyEq(s.key, key)) {
        if (s.valid) st.collide++;
        s.key = key;
        s.fin = fin;
        s.valid = 1;
        st.miss++;
        return Note::Miss;
    }
    if (FinEq(s.fin, fin)) {
        st.repeat++;
        return Note::Repeat;
    }
    s.fin = fin;
    st.mismatch++;
    return Note::Mismatch;
}

}  // namespace occlmemo
