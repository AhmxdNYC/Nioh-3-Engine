// openfiles_calc.h - the game's cap on open archive files: the replacement of its check, the room test for a higher cap, the numbers
// of the 30 s line. No Windows, no game code (tests/openfiles_test.cpp).
//
// The game (3.00.01 / 3.00.02): the archive owner has a cap of 64 at +84h and the open count at +88h. Before each archive open a small
// function (5CAAF8) does ++open and refuses when that is over the cap; the page request is then dropped and asked for again in a
// later frame. The file layer below has two slot tables of equal size, one slot of each per open file, and everything else the
// game opens uses them too. A cap over 64 is only safe while those tables have the room, and that is read at run time.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace openfiles {

constexpr uint32_t kStockCap = 64;
constexpr int kMargin = 32;       // table slots always left for whatever else the game opens
constexpr int kMaxSlots = 8192;   // a larger table size than this was misread
constexpr int kSettleTicks = 40;  // table reads (4 per second) before the first decision

// [Patches] OpenFileLimit: up to 64 (or nonsense) = the game's own cap
inline uint32_t WantedLimit(int ini) { return ini <= (int)kStockCap ? 0u : ini > 256 ? 256u : (uint32_t)ini; }

struct Tables {
    bool ok = false;  // the file layer is up and both sizes make sense
    int files = 0, handles = 0;
    int filesUsed = 0, handlesUsed = 0;
};
inline bool SizesSane(int files, int handles) { return files > 0 && handles > 0 && files <= kMaxSlots && handles <= kMaxSlots; }
inline int Size(const Tables& t) { return t.files < t.handles ? t.files : t.handles; }
inline int Used(const Tables& t) { return t.filesUsed > t.handlesUsed ? t.filesUsed : t.handlesUsed; }
// slots in use that are not the archives the cap counts
inline int Others(const Tables& t, int open) {
    const int n = Used(t) - (open > 0 ? open : 0);
    return n > 0 ? n : 0;
}

enum class Verdict { kWait, kStay, kOn, kKeep, kLower, kBack };

// The highest limit up to `want` that the tables hold beside the most others seen and the margin; 0 = not even one more than the game's 64.
inline uint32_t Fit(uint32_t want, const Tables& t, int othersPeak) {
    const int room = t.ok ? Size(t) - othersPeak - kMargin : 0;
    const uint32_t n = room <= 0 ? 0u : (uint32_t)room < want ? (uint32_t)room : want;
    return n > kStockCap ? n : 0u;
}

// The higher limit goes in once, as high as fits. As soon as fewer than half the margin is free it goes down to what still fits beside the
// others now, and back to 64 for the rest of the session when nothing above 64 does. Unreadable tables = no room.
struct Gate {
    uint32_t want = 0;  // WantedLimit; 0 = never
    uint32_t limit = 0;  // in force while on
    int ticks = 0, othersPeak = 0;
    bool on = false, done = false;
    Verdict Tick(const Tables& t, int open) {
        if (!want || done) return Verdict::kStay;
        if (t.ok) {
            const int o = Others(t, open);
            if (o > othersPeak) othersPeak = o;
        }
        if (on) {
            if (t.ok && Size(t) - Used(t) >= kMargin / 2) return Verdict::kKeep;
            const uint32_t n = Fit(limit - 1, t, othersPeak);
            if (n) {
                limit = n;
                return Verdict::kLower;
            }
            on = false;
            done = true;
            return Verdict::kBack;
        }
        if (!t.ok && ticks < kSettleTicks * 15) {  // the file layer is not up yet: up to 150 s
            ++ticks;
            return Verdict::kWait;
        }
        if (t.ok && ++ticks < kSettleTicks) return Verdict::kWait;
        if ((limit = Fit(want, t, othersPeak)) != 0) {
            on = true;
            return Verdict::kOn;
        }
        done = true;
        return Verdict::kStay;
    }
};

// Time with the count at the limit, from samples `ms` apart
struct Window {
    uint32_t ms = 0, atCapMs = 0;
    int peakOpen = 0, peakUsed = 0;
    void Sample(int open, uint32_t cap, uint32_t dt) {
        ms += dt;
        if (open > peakOpen) peakOpen = open;
        if (cap && open >= (int)cap) atCapMs += dt;
    }
};
inline double PerSecond(uint64_t n, uint32_t ms) { return ms ? (double)n * 1000.0 / ms : 0.0; }

// ---- the check itself ---------------------------------------------------------------------------------------------------------
// The original, 44 bytes. Its callers rely on every register but rax and rdx surviving, so the replacement is code of our own that
// touches only these two (a C function may not be called from here).
constexpr uint8_t kCapCheck[44] = {0x33, 0xD2, 0x33, 0xC0, 0xF0, 0x0F, 0xB1, 0x91, 0x84, 0, 0, 0, 0xBA, 1, 0, 0, 0, 0xF0, 0x0F, 0xC1, 0x91, 0x88,
                                   0, 0, 0, 0xFF, 0xC2, 0x3B, 0xD0, 0x7E, 0x0A, 0xF0, 0xFF, 0x89, 0x88, 0, 0, 0, 0x32, 0xC0, 0xC3, 0xB0, 0x01, 0xC3};
struct Shared {  // written / read by the code below, within rel32 reach of it
    volatile int64_t opens;    // allowed
    volatile int64_t refused;
    volatile uint64_t owner;   // the last archive owner seen
    volatile uint32_t limit;   // takes the place of the game's own 64, and only of 64
    uint32_t pad;
};

// Writes the replacement for address `at`; returns its length, 0 when `s` is out of reach or `cap` too small.
inline size_t EmitCapCheck(uint8_t* out, size_t cap, uint64_t at, uint64_t s) {
    if (cap < 96) return 0;
    size_t n = 0;
    bool reach = true;
    const auto put = [&](std::initializer_list<int> b) {
        for (const int v : b) out[n++] = (uint8_t)v;
    };
    const auto rel = [&](size_t field) {
        const int64_t d = (int64_t)(s + field) - (int64_t)(at + n + 4);
        if (d < INT32_MIN || d > INT32_MAX) reach = false;
        const int32_t d32 = (int32_t)d;
        memcpy(out + n, &d32, 4);
        n += 4;
    };
    put({0x48, 0x89, 0x0D}); rel(offsetof(Shared, owner));        // mov [owner],rcx
    put({0x8B, 0x81, 0x84, 0, 0, 0});                             // mov eax,[rcx+84h]
    put({0x83, 0xF8, (int)kStockCap});                            // cmp eax,64
    put({0x75, 0x06});                                            // jne +6
    put({0x8B, 0x05}); rel(offsetof(Shared, limit));              // mov eax,[limit]
    put({0xBA, 1, 0, 0, 0});                                      // mov edx,1
    put({0xF0, 0x0F, 0xC1, 0x91, 0x88, 0, 0, 0});                 // lock xadd [rcx+88h],edx
    put({0xFF, 0xC2, 0x3B, 0xD0});                                // inc edx ; cmp edx,eax
    put({0x7E, 0x12});                                            // jle ok
    put({0xF0, 0xFF, 0x89, 0x88, 0, 0, 0});                       // lock dec [rcx+88h]
    put({0xF0, 0x48, 0xFF, 0x05}); rel(offsetof(Shared, refused));  // lock inc [refused]
    put({0x32, 0xC0, 0xC3});                                      // xor al,al ; ret
    put({0xF0, 0x48, 0xFF, 0x05}); rel(offsetof(Shared, opens));  // ok: lock inc [opens]
    put({0xB0, 0x01, 0xC3});                                      // mov al,1 ; ret
    return reach ? n : 0;
}

}  // namespace openfiles
