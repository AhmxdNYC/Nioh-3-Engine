// pageload_calc.h - how the game loads the 64 KB pages of its models and textures, the two changes to it, and the numbers of the "Pages:"
// line. No Windows, no game code (tests/pageload_test.cpp).
//
// Every page goes through one ring of the page pool (device +61A0h), whose counters only go up:
//   asked for (+0Ch) -> given memory (+10h: UpdateTileMappings) -> that is done on the GPU (+14h) -> read from its archive (+18h)
//   -> handed to the GPU as a copy (+1Ch) -> copied (+20h) -> usable (+24h)
// Its archive file stays open from "asked for" to "handed over". Two places let only a little through at a time:
//   1. memory: at most 128 mapping batches may be under way (one batch = pages of one texture in one heap), and finished ones are only
//      counted off once per frame. With more than that waiting nothing else is mapped until a later frame.
//   2. copy: ONE upload buffer of 64 KB, free again when the GPU has copied it, so every page waits for a round trip of its own.
// While pages wait there, their files stay open, the cap of 64 open files is reached and further requests are refused (openfiles_calc.h).
// Both numbers are only the sizes of lists that the game's own code already walks; the order of the pages and their bytes stay the same.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace pageload {

enum : int { kMapping = 1, kCopies = 2 };
// [Patches] PageLoad: 0 = the game's own, 1 = both, 2 = only the mapping batches, 3 = only the copies
inline int Parts(int ini) { return ini == 1 ? kMapping | kCopies : ini == 2 ? kMapping : ini == 3 ? kCopies : 0; }

constexpr uint32_t kStockBatches = 128, kBatches = 512;
constexpr uint32_t kStockCopies = 1, kCopiesWide = 8;  // 8 = as many as the game reads at the same time

// ---- 1. the list of mapping batches: the 20 bytes of its set-up that pick 128 entries inside the pool. They become a list of our own.
constexpr size_t kListAt = 6;  // from the start of the set-up function
constexpr uint8_t kListSetup[26] = {0x45, 0x33, 0xC0, 0x4C, 0x8B, 0xC9, 0x48, 0x85, 0xD2, 0x74, 0x08, 0x41, 0xB8,
                                    0x80, 0,    0,    0,    0xEB, 0x07, 0x4C, 0x89, 0x41, 0x08, 0x49, 0x8B, 0xD0};
constexpr size_t kListLen = sizeof kListSetup - kListAt;
inline void EmitList(uint8_t out[kListLen], uint64_t list, uint32_t entries) {
    size_t n = 0;
    const auto put = [&](std::initializer_list<int> b) {
        for (const int v : b) out[n++] = (uint8_t)v;
    };
    put({0x48, 0xBA});  // mov rdx,list
    memcpy(out + n, &list, 8);
    n += 8;
    put({0x41, 0xB8});  // mov r8d,entries
    memcpy(out + n, &entries, 4);
    n += 4;
    put({0x0F, 0x1F, 0x40, 0x00});  // nop
}

// ---- 2. the number of upload buffers: the renderer's settings are filled in once, 8 reads at a time at +378h. The number of upload
// buffers is the field at +384h, which keeps its default of 1. Layout, set-up and every user take it from there.
constexpr uint8_t kSettings[10] = {0xC7, 0x83, 0x78, 0x03, 0, 0, 0x08, 0, 0, 0};  // mov dword [rbx+378h],8
constexpr uint32_t kCopiesField = 0x384;
// Code for address `at`; `back` = the instruction after the replaced one. Only mov and jmp: flags and registers stay. 0 = out of reach.
inline size_t EmitSettings(uint8_t* out, size_t cap, uint64_t at, uint64_t back, uint32_t copies) {
    if (cap < 32) return 0;
    memcpy(out, kSettings, sizeof kSettings);
    size_t n = sizeof kSettings;
    out[n++] = 0xC7;
    out[n++] = 0x83;
    memcpy(out + n, &kCopiesField, 4);
    memcpy(out + n + 4, &copies, 4);
    n += 8;
    out[n++] = 0xE9;
    const int64_t d = (int64_t)back - (int64_t)(at + n + 4);
    if (d < INT32_MIN || d > INT32_MAX) return 0;
    const int32_t d32 = (int32_t)d;
    memcpy(out + n, &d32, 4);
    return n + 4;
}

// ---- the line ------------------------------------------------------------------------------------------------------------------
struct Ring {
    uint32_t cap = 0;
    uint32_t c[7] = {};  // +0Ch .. +24h, in the order above
};
struct Pool {
    Ring ring;
    uint32_t queued = 0;                 // not in the ring yet
    uint64_t batches = 0, batchCap = 0;  // under way / allowed
    uint32_t reads = 0, copies = 0;      // read places, upload buffers
    uint64_t calls = 0;                  // mapping calls since the start, only goes up
};
inline bool Sane(const Pool& p) {
    if (p.ring.cap < 64 || p.ring.cap > (1u << 20) || (p.ring.cap & (p.ring.cap - 1)) || p.batchCap < 16 || p.batchCap > 4096 || p.batches > p.batchCap) return false;
    if (!p.reads || p.reads > 256 || !p.copies || p.copies > 256 || p.queued > (1u << 20)) return false;
    return p.ring.c[0] - p.ring.c[6] <= p.ring.cap;
}
// The counters are read one after another while the game moves them: a later stage can look ahead of an earlier one for a moment.
inline uint32_t Between(uint32_t ahead, uint32_t behind) { return (int32_t)(ahead - behind) > 0 ? ahead - behind : 0; }

// kNoMemory: each has its 64 KB of video memory already (a request that gets none is dropped, not kept: 492310); it waits for the call that
// maps it into its texture
enum Stage { kNoMemory, kMappingOnGpu, kReading, kReadOrCopy, kCopyOnGpu, kFinish, kStages };
struct Window {
    uint32_t ms = 0, mapFullMs = 0, mapWorkMs = 0,  // pages wait to be mapped: the batches are all taken / they are not, so the calls take the time
              copyFullMs = 0, peak = 0;
    uint64_t done = 0, queuedMs = 0, waitMs[kStages] = {};  // pages x ms
    uint64_t calls = 0, mapped = 0;                         // mapping calls and the pages they mapped
    bool callsOk = true;                                    // false = that field is something else in this version
    uint32_t last = 0, lastMapped = 0;
    uint64_t lastCalls = 0;
    bool have = false;
    void Sample(const Pool& p, uint32_t dt) {
        // all counters are taken back by a multiple of the ring's size now and then, so the progress is taken modulo that size
        if (have) {
            done += (p.ring.c[5] - last) % p.ring.cap;
            mapped += (p.ring.c[1] - lastMapped) % p.ring.cap;
            if (p.calls < lastCalls || p.calls - lastCalls > p.ring.cap)
                callsOk = false;
            else
                calls += p.calls - lastCalls;
        }
        last = p.ring.c[5];
        lastMapped = p.ring.c[1];
        lastCalls = p.calls;
        have = true;
        ms += dt;
        uint32_t all = p.queued;
        queuedMs += (uint64_t)p.queued * dt;
        for (int i = 0; i < kStages; ++i) {
            const uint32_t n = Between(p.ring.c[i], p.ring.c[i + 1]);
            waitMs[i] += (uint64_t)n * dt;
            if (i != kFinish) all += n;
        }
        if (all > peak) peak = all;
        if (Between(p.ring.c[0], p.ring.c[1])) (p.batches + 2 >= p.batchCap ? mapFullMs : mapWorkMs) += dt;
        if (Between(p.ring.c[3], p.ring.c[4]) && Between(p.ring.c[4], p.ring.c[5]) >= p.copies) copyFullMs += dt;
    }
    void Next() {
        const Window was = *this;
        *this = Window();
        last = was.last;
        lastMapped = was.lastMapped;
        lastCalls = was.lastCalls;
        have = was.have;
    }
    double Average(int stage) const { return ms ? (double)waitMs[stage] / ms : 0.0; }
    double Queued() const { return ms ? (double)queuedMs / ms : 0.0; }
    double PerSecond() const { return ms ? (double)done * 1000.0 / ms : 0.0; }
    // mean time of a page from asked for to copied (Little: pages on their way / pages finished per second)
    double Seconds() const {
        uint64_t w = queuedMs;
        for (int i = 0; i < kFinish; ++i) w += waitMs[i];
        return done ? (double)w / 1000.0 / (double)done : 0.0;
    }
    // "PageMaps:" - every page needs its place in the texture mapped by a call to the driver. Most ms one call can have taken: the time in
    // which pages waited and the batches were not all taken.
    bool HasCalls() const { return callsOk && calls && mapped >= calls / 2; }
    double PagesPerCall() const { return calls ? (double)mapped / (double)calls : 0.0; }
    double MsPerCall() const { return calls ? (double)mapWorkMs / (double)calls : 0.0; }
    bool Late() const { return Seconds() >= 0.5 || (!done && peak > 16); }
};

}  // namespace pageload
