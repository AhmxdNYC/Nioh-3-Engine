// psojournal_gate_calc.h - PJ / PL boot gate: the pure part (no Windows, no game memory). Used by psojournal_bootlist.cpp
// (runtime), psojournal_prewarm.cpp (gate decision), psojournal_file.cpp (journal migration) and
// tests/psojournal_gate_test.cpp (unit checks + the 3.00.01 / 3.00.02 dump checks).
//
// Why (2026-12-18, RX 9070, game 3.00.02): the old gate ("no engine PSO create for PJ_QuietMs") fired after only ~52
// engine creates: the game creates a few built-in PSOs, then loads the boot list's shader groups SERIALLY (seconds, no
// creates), and only then creates the ~17,300 boot-list PSOs. So PL closed its library after 52 pipelines, the journal
// filled with the boot list (64 MB / 15,190 records) and dropped the runtime PSOs it exists for, and the prewarm rebuilt
// the boot list in parallel with the game.
//
// The real end: the game's own boot-list request. Game::Mode::PreloadPSOMode queues a PreloadPSOLoadRequest; its
// Execute (vtable slot 1) opens resource 0x17A4 and calls PsoListLoad (list = request+58h), which loads the shader groups
// and creates every graphics and compute PSO of the list (worker jobs, joined before it returns), then sets the done byte
// request+98h. Execute returning = every boot-list PSO exists. Found by byte pattern (kExecPattern: unique on 3.00.01
// and 3.00.02, wildcards only on displacements), hooked through its vtable slot (a data pointer, as PJ's D3D12 hooks).
// research/renderer/materials.md 4.4, notes/boot-shader-compile.md 2.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace pj {
namespace gate {

// ---- the game's boot-list request (PreloadPSOLoadRequest) ------------------------------------------------------------------
// Execute (3.00.02 RVA 11B5D70, 3.00.01 11B5690): prologue, the state checks (+8, +58h), the two allocator pointers stored
// at +58h / +60h, "mov ecx, 17A4h" (the boot-list resource) and the call that opens it.
inline constexpr char kExecPattern[] =
    "48 8B C4 55 56 48 83 EC 58 83 79 08 00 48 8B F2 48 8B E9 0F 85 ?? ?? ?? ?? 48 83 79 58 00 48 89 78 18 0F 85 ?? ?? ?? ?? "
    "48 89 58 10 4C 89 70 20 48 8B 05 ?? ?? ?? ?? 48 85 C0 74 10 48 8B 88 ?? ?? ?? ?? 48 8B 90 ?? ?? ?? ?? EB 04 33 C9 33 D2 "
    "48 89 55 58 48 89 4D 60 B9 A4 17 00 00 E8";
inline constexpr size_t kExecAnchor = 0x58;   // "B9 A4 17 00 00" (mov ecx, 17A4h): rare first byte, the memchr anchor
inline constexpr size_t kExecDoneSet = 0x1A0;  // "C6 85 98 00 00 00 01" mov byte [rbp+98h], 1 (rbp = request)
// request layout (constructor 11B3740 zeroes +78h..+98h; PsoListLoad 379FF70 writes the list fields with xchg)
inline constexpr size_t kReqList = 0x58;       // the PSO list (PsoListLoad's first argument)
inline constexpr size_t kListGfx = 0x28;       // graphics records in the list
inline constexpr size_t kListCs = 0x2C;        // compute records
inline constexpr size_t kListGfxDone = 0x38;   // graphics records created so far (the on-screen N of "N/17,639")
inline constexpr size_t kListCsDone = 0x3C;    // compute records created so far
inline constexpr size_t kReqDone = 0x98;       // done byte (set by Execute just before it returns)

inline unsigned Hex(char c) { return c <= '9' ? (unsigned)(c - '0') : (unsigned)((c | 0x20) - 'a' + 10); }
inline size_t PatLen(const char* pat) { return (strlen(pat) + 1) / 3; }
// pattern byte i: -1 = wildcard
inline int PatByte(const char* pat, size_t i) {
    const char* t = pat + i * 3;
    return t[0] == '?' ? -1 : (int)(Hex(t[0]) * 16 + Hex(t[1]));
}
inline bool Match(const uint8_t* p, const char* pat) {
    const size_t n = PatLen(pat);
    for (size_t i = 0; i < n; ++i) {
        const int b = PatByte(pat, i);
        if (b >= 0 && p[i] != (uint8_t)b) return false;
    }
    return true;
}
// matches of pat in [p, p+size) (count stops at 2); returns the first. anchor = index of a fixed byte used for memchr.
inline const uint8_t* Find(const uint8_t* p, size_t size, const char* pat, size_t anchor, unsigned& count) {
    const size_t n = PatLen(pat);
    const int a = PatByte(pat, anchor);
    const uint8_t* first = nullptr;
    if (!n || size < n || anchor >= n || a < 0) return nullptr;
    const uint8_t* q = p + anchor;
    const uint8_t* end = p + (size - n) + anchor + 1;  // last anchor position + 1
    while (q < end) {
        q = static_cast<const uint8_t*>(memchr(q, a, (size_t)(end - q)));
        if (!q) break;
        if (Match(q - anchor, pat)) {
            if (!first) first = q - anchor;
            if (++count > 1) break;
        }
        ++q;
    }
    return first;
}
// 8-aligned qwords equal to value in [p, p+size) (count stops at 2); returns the first (vtable slot of Execute)
inline const uint8_t* FindQword(const uint8_t* p, size_t size, uint64_t value, unsigned& count) {
    const uint8_t* first = nullptr;
    const uintptr_t mis = (uintptr_t)p & 7;
    size_t i = mis ? 8 - mis : 0;
    for (; i + 8 <= size; i += 8) {
        uint64_t q;
        memcpy(&q, p + i, 8);
        if (q != value) continue;
        if (!first) first = p + i;
        if (++count > 1) break;
    }
    return first;
}

// ---- gate decision (polled every 100 ms by the gate thread) ----------------------------------------------------------------
enum Reason : int {
    kNone = 0,
    kListDone,             // the game's boot-list request returned (and the title is idle)
    kListDoneTitleTimeout,  // returned, the title-idle check stayed false for titleWaitMs (gate anyway)
    kQuietCount,           // fallback: quiet for quietMs after >= minCreates engine creates
    kLongQuiet,            // fallback: quiet for longQuietMs whatever the count (a game build without the list)
    kListTimeout,          // the request ran longer than listMaxMs and the creates went quiet (should never happen)
};
inline const char* ReasonName(int r) {
    switch (r) {
        case kListDone: return "game boot list done (PreloadPSOLoadRequest returned)";
        case kListDoneTitleTimeout: return "game boot list done, title-idle check timed out";
        case kQuietCount: return "fallback: quiet + minimum creates";
        case kLongQuiet: return "fallback: long quiet";
        case kListTimeout: return "game boot list still running past the time limit";
        default: return "none";
    }
}
struct Cfg {
    int quietMs = 3000;        // PJ_QuietMs
    uint64_t minCreates = 4000;  // fallback: the boot list is ~17,300 creates; the pre-list built-ins ~50
    int longQuietMs = 60000;   // fallback without the count (the serial shader-group load is seconds, not a minute)
    int titleWaitMs = 30000;   // after the list: how long the title-idle check may hold the gate
    int listMaxMs = 900000;    // a list running longer than this is not waited for (once quiet)
};
struct In {
    int listPhase = 0;         // 0 not seen (or no hook), 1 running, 2 returned
    double quietMs = -1;       // since the last engine PSO create; < 0 = none yet
    uint64_t creates = 0;      // engine PSO creates so far
    bool titleIdle = true;     // no level load (G+58Ah clear; true when unknown)
    double sinceListStartMs = 0;  // phase >= 1
    double sinceListEndMs = 0;    // phase 2
};
inline int Decide(const In& in, const Cfg& c) {
    if (in.listPhase == 2) {
        if (in.titleIdle) return kListDone;
        return in.sinceListEndMs >= c.titleWaitMs ? kListDoneTitleTimeout : kNone;
    }
    if (in.listPhase == 1)  // the list is running: its serial shader-group load is quiet, never a gate
        return in.sinceListStartMs >= c.listMaxMs && in.quietMs >= c.quietMs ? kListTimeout : kNone;
    if (in.quietMs < 0 || !in.titleIdle) return kNone;
    if (in.quietMs >= c.quietMs && in.creates >= c.minCreates) return kQuietCount;
    if (in.quietMs >= c.longQuietMs) return kLongQuiet;
    return kNone;
}

// ---- journal migration: drop boot-list records (made in every launch) and the shaders only they used --------------------
inline constexpr uint32_t kTagShader = 0x52444853;  // "SHDR"
inline constexpr uint32_t kTagRootSig = 0x47495352;  // "RSIG"
inline constexpr uint32_t kTagPso = 0x314F5350;      // "PSO1"
struct K {
    uint64_t a = 0, b = 0;
    bool operator==(const K& o) const { return a == o.a && b == o.b; }
    bool operator<(const K& o) const { return a != o.a ? a < o.a : b < o.b; }
};
// a PSO1 record's shader keys (record format: psojournal.cpp header); false = malformed
inline bool RecordShaders(const uint8_t* p, size_t n, std::vector<K>& sh) {
    sh.clear();
    if (n < 32) return false;
    const uint8_t ver = p[1], nSh = p[2];
    uint32_t flen;
    memcpy(&flen, p + 4, 4);
    if (ver != 1 || nSh > 8 || flen % 8 || 32 + (size_t)flen + (size_t)nSh * 24 > n) return false;
    size_t pos = 32 + flen;
    for (int i = 0; i < nSh; ++i, pos += 24) {
        K k;
        memcpy(&k.a, p + pos + 8, 8);
        memcpy(&k.b, p + pos + 16, 8);
        sh.push_back(k);
    }
    return true;
}
struct Chunk {
    uint32_t tag = 0;
    K key;                // SHDR / RSIG: blob key; PSO1: record key
    bool drop = false;    // in: PSO1 that is a boot-list desc; out: also SHDR used only by dropped records
    std::vector<K> sh;    // PSO1: its shader keys
};
// Marks every SHDR chunk that no kept PSO1 record uses. RSIG chunks are kept (a few, small). Returns the dropped PSO1 count.
inline size_t PlanCompact(std::vector<Chunk>& c) {
    std::vector<K> used;
    size_t dropped = 0;
    for (const Chunk& x : c) {
        if (x.tag != kTagPso) continue;
        if (x.drop) ++dropped;
        else used.insert(used.end(), x.sh.begin(), x.sh.end());
    }
    std::sort(used.begin(), used.end());
    for (Chunk& x : c)
        if (x.tag == kTagShader) x.drop = !std::binary_search(used.begin(), used.end(), x.key);
        else if (x.tag != kTagPso) x.drop = false;
    return dropped;
}

}  // namespace gate
}  // namespace pj
