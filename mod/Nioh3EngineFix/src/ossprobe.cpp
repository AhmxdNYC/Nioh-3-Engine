// ossprobe.cpp - see ossprobe.h. Measurement only (#152382 Octree split, #152387 stream-in pump, #152396 save snapshot,
// #152446 stage-unit collision bind flush, #152416 dirty-set commit 0x4C2FB8).
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <intrin.h>

#include "ossprobe.h"
#include "gamerva.h"
#include "gridplan.h"
#include "occset.h"
#include "../../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

extern "C" {
extern uint64_t oss_callee[14];
extern uint64_t oss_ret[14];
void oss_thunk0();
void oss_thunk1();
void oss_thunk2();
void oss_thunk3();
void oss_wrap4();
void oss_wrap5();
void oss_thunk6();
void oss_thunk7();
void oss_thunk8();
void oss_thunk9();
void oss_thunk10();
void oss_thunk11();
void oss_thunk12();
void oss_thunk13();
void ossprobe_Enter(uint32_t id, uint64_t* regs, uint64_t* retSlot);
void ossprobe_Exit(uint32_t id);
}

namespace ossprobe {
namespace {

enum : uint32_t { kOct = 0, kPump = 1, kSave = 2, kBind = 3, kSet = 4, kPrep = 5,
       // #921 OccCensus (cpu-recheck row 10): sound-occluder ray request 71C280, step candidates, cast arrivals, refine, handoff
       kOccReq = 6, kOccBox = 7, kOccCast = 8, kOccRef = 9, kOccPost1 = 10, kOccPost2 = 11, kOccWait1 = 12, kOccWait2 = 13, kN = 14 };

struct Site {
    const char* key;
    uint32_t site;    // E8 call
    uint32_t callee;  // expected target
    bool vslot;       // site = RVA of a vtable qword holding callee (entry wrapper) instead of an E8 call
};
constexpr Site kSites[kN] = {
    {"OctreeProbe", 0xED062, 0xED08C},      // Octree element pass 0xECF24 -> JobDispatchSplitWork
    {"StreamPumpProbe", 0x7251E5, 0x37025C}, // pump 0x725194 -> stream-in slicer, one call per unit in pump+0x248
    {"SaveSnapProbe", 0x5B7857, 0x5B8AAC},   // 0x5B76DC -> 9 MB save snapshot
    {"BindFlushProbe", 0x31F87E, 0x1FC3BB8}, // 0x31F764 -> stage-unit collision bind batch (<= 160 gadgets, unit+0xF4 cursor)
    {"DirtyCommitProbe", 0x3903248, 0x4C2FB8, true},  // vtable 0x3903200 slot +0x48 -> dirty-set commit (only ref)
    {"PostPrepProbe", 0x40EC650, 0x346D49C, true},    // vtable 0x40EC608 slot 9 -> post-effect node Prepare (#152610)
    {"OccCensus", 0x71C24B, 0x71C280},   // worker lambda: one ray request (step loop 71C4F3..71C728)
    {"OccCensus", 0x198C28, 0x167B30},   // 1989F0: node box min (xmm1..3) after the step-box test passed = one candidate
    {"OccCensus", 0x198D0E, 0x199A40},   // 1989F0: ray build right before the type raycast = cast arrival
    {"OccCensus", 0xFFFBFA, 0xB79F8},    // refine call (R2)
    {"OccCensus", 0x3D7285, 0x3D7A70},   // sound thread: post the request (ray 1)
    {"OccCensus", 0x3D7737, 0x3D7A70},   // sound thread: post the request (ray 2)
    {"OccCensus", 0x3D7298, 0x3D7CC8},   // sound thread: wait for the worker (ray 1)
    {"OccCensus", 0x3D774A, 0x3D7CC8},   // sound thread: wait for the worker (ray 2)
};

// OccCensus on a build the EF does not know (PC2's v2.02 exe differs): the sites are read at their raw v2.02 RVA and every one must
// match these 20 bytes (site-5 .. site+15, incl. the rel32) or the whole census stays off. Count only, so a wrong site can only mean
// no census, never a changed game.
constexpr uint8_t kOccBytes[8][20] = {
    {0x4E, 0x20, 0x48, 0x8B, 0xD3, 0xE8, 0x30, 0x00, 0x00, 0x00, 0xF3, 0x0F, 0x7F, 0x33, 0x39, 0x7B, 0x38, 0x7E, 0x10, 0x48},
    {0x42, 0x0F, 0x10, 0x0C, 0x2F, 0xE8, 0x03, 0xEF, 0xFC, 0xFF, 0xF3, 0x42, 0x0F, 0x10, 0x5C, 0x2F, 0x14, 0x48, 0x8D, 0x4D},
    {0x68, 0x49, 0x83, 0xC0, 0x10, 0xE8, 0x2D, 0x0D, 0x00, 0x00, 0x49, 0x8B, 0x47, 0x58, 0x4C, 0x8D, 0x4C, 0x24, 0x40, 0x45},
    {0x9C, 0x00, 0x00, 0x00, 0x00, 0xE8, 0xF9, 0x7D, 0x0B, 0xFF, 0x84, 0xC0, 0x74, 0x3F, 0x49, 0x8B, 0x46, 0x08, 0xF3, 0x0F},
    {0x8B, 0xD0, 0x48, 0x8B, 0xCB, 0xE8, 0xE6, 0x07, 0x00, 0x00, 0x49, 0x8B, 0x8E, 0xD8, 0x00, 0x00, 0x00, 0x48, 0x81, 0xC1},
    {0x8B, 0xD0, 0x48, 0x8B, 0xCB, 0xE8, 0x34, 0x03, 0x00, 0x00, 0x48, 0x8B, 0x8E, 0xD8, 0x00, 0x00, 0x00, 0x48, 0x81, 0xC1},
    {0xC1, 0xA8, 0x00, 0x00, 0x00, 0xE8, 0x2B, 0x0A, 0x00, 0x00, 0x49, 0x8B, 0xCF, 0xE8, 0xB7, 0x06, 0x00, 0x00, 0x48, 0x8B},
    {0xC1, 0xA8, 0x00, 0x00, 0x00, 0xE8, 0x79, 0x05, 0x00, 0x00, 0x49, 0x8B, 0xCF, 0xE8, 0x05, 0x02, 0x00, 0x00, 0x49, 0x8B},
};
bool OccRawOk(uintptr_t base) {
    for (int i = 0; i < 8; ++i) {
        const uint8_t* p = (const uint8_t*)(base + kSites[kOccReq + i].site) - 5;
        __try {
            if (memcmp(p, kOccBytes[i], 20) != 0) return false;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }
    return true;
}
bool g_occRaw = false;  // unknown build, census sites byte-matched at their raw RVAs
uint32_t SiteRva(uint32_t rva) { return g_occRaw ? rva : Grva(rva); }

void (*g_log)(const char*, ...) = nullptr;
long long (*g_frames)() = nullptr;
uintptr_t g_base = 0;
LARGE_INTEGER g_freq{};
bool g_on[kN] = {};

int64_t Qpc() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
double Ms(int64_t ticks) { return (double)ticks * 1000.0 / (double)g_freq.QuadPart; }

int64_t g_qpc0 = 0;
int64_t Frame() {
    if (g_frames) {
        const long long f = g_frames();
        if (f > 0) return f;
    }
    return (Qpc() - g_qpc0) * 60 / g_freq.QuadPart;  // no Present counter yet: 60 Hz clock
}

// ---- per thread ----
struct Tls {
    int depth[kN];
    int64_t t0[kN];
    uintptr_t bindUnit;
    int32_t bindCur0;
    bool setDirty;
    uint32_t octN;
    bool octSame;
    uintptr_t unit;
    int32_t cur0;
    // pump frame bucket (pump runs on one thread)
    int64_t pumpFrame;
    int64_t pumpTicks;
    uint32_t pumpUnits;
    uint32_t pumpRecs;
    // OccCensus: node boxes seen in the current request (open addressing, cleared at each request start)
    occset::Set occ;
};
thread_local Tls t_tls{};

// ---- Octree: last owner matrix per octree ----
constexpr int kMapN = 2048;
struct MatSlot {
    uintptr_t key;
    uint8_t m[48];
};
MatSlot g_map[kMapN];
SRWLOCK g_mapLock = SRWLOCK_INIT;
std::atomic<uint32_t> g_mapFull{0};

// true = same 48 bytes as the previous call for this octree (first sight = changed)
bool MatrixSame(uintptr_t oct, const uint8_t* m) {
    uint32_t h = (uint32_t)((oct >> 4) * 2654435761u) & (kMapN - 1);
    AcquireSRWLockExclusive(&g_mapLock);
    for (int i = 0; i < kMapN; ++i, h = (h + 1) & (kMapN - 1)) {
        MatSlot& s = g_map[h];
        if (s.key == oct) {
            const bool same = memcmp(s.m, m, 48) == 0;
            if (!same) memcpy(s.m, m, 48);
            ReleaseSRWLockExclusive(&g_mapLock);
            return same;
        }
        if (s.key == 0) {
            s.key = oct;
            memcpy(s.m, m, 48);
            ReleaseSRWLockExclusive(&g_mapLock);
            return false;
        }
    }
    ReleaseSRWLockExclusive(&g_mapLock);
    g_mapFull.fetch_add(1, std::memory_order_relaxed);
    return false;
}

struct OctAcc {
    std::atomic<uint64_t> calls{0}, n{0}, ticks{0}, same{0}, sameTicks{0}, sameN{0}, maxTicks{0}, zeroN{0};
};
OctAcc g_oct;

struct PumpAcc {
    std::atomic<uint64_t> frames{0}, ticks{0}, units{0}, recs{0}, over05{0}, over2{0}, worstTicks{0}, worstUnits{0}, worstRecs{0};
    std::atomic<int64_t> worstFrame{0};
};
PumpAcc g_pump;
std::atomic<uint32_t> g_pumpLines{0};  // per summary window cap

std::atomic<uint64_t> g_saveCalls{0}, g_saveTicks{0}, g_saveTotal{0};

// bind flush: per call ms + gadgets (cursor delta); every call logged (capped), summary per 600 frames
struct BindAcc {
    std::atomic<uint64_t> calls{0}, ticks{0}, gadgets{0}, maxTicks{0}, maxGadgets{0}, over1{0};
};
BindAcc g_bind;
std::atomic<uint32_t> g_bindLines{0};  // whole session cap

// dirty-set commit 0x4C2FB8: entries, dirty branch ((+0x56 & 0x3FF) != 0 -> 0x4C30B0), ticks
struct SetAcc {
    std::atomic<uint64_t> calls{0}, dirty{0}, ticks{0}, dirtyTicks{0}, maxTicks{0};
};
SetAcc g_set;

// OccCensus counters (all threads; the worker is the only writer of req/box/cast/ref, the sound thread of post/wait)
struct OccAcc {
    std::atomic<uint64_t> req{0}, reqTicks{0}, box{0}, boxUniq{0}, boxFull{0}, cast{0}, ref{0}, refTicks{0}, post{0}, postTicks{0},
        wait{0}, waitTicks{0}, maxReq{0};
};
OccAcc g_occ;
int64_t g_occT0 = 0;

std::atomic<uint64_t> g_prepCalls{0}, g_prepTotal{0}, g_prepTicks{0};
std::atomic<uint32_t> g_prepCallers{0};  // first distinct callers logged (cap 8)
uint64_t g_prepSeen[8];

void AtomicMax(std::atomic<uint64_t>& a, uint64_t v);

// ---- GridProbe (#642, open.md 20): call 0x4A2E00 -> 0x12AA5C (grid broadcast, chain 0x4A2DC8 <- 0x4A39FC). The hook is an exact
// C copy of 0x12AA5C (rows x cols of 64-byte cells, type-2 cells with an object get vfunc +0xA8(msg, cell+0x18), stop at first
// true) plus counters. Measurement only.
struct GridAcc {
    std::atomic<uint64_t> calls{0}, cells{0}, type2{0}, vcalls{0}, trues{0}, ticks{0}, vticks{0}, maxCells{0};
};
GridAcc g_grid;
bool g_gridOn = false;
uint8_t g_fastMode = 0;            // [Debug] GridFast 0 off, 1 on, 2 alternate per report window
std::atomic<uint8_t> g_fastNow{0};  // mode of the current window
std::atomic<uint64_t> g_gridSkips{0};
uintptr_t g_vf12AB0C = 0;
bool (*g_origGrid)(uint8_t*, void*) = nullptr;
constexpr int kVt = 16;
std::atomic<uint64_t> g_vtKey[kVt], g_vtN[kVt];
constexpr int kGr = 64;
std::atomic<uint64_t> g_grKey[kGr];
std::atomic<uint32_t> g_grDistinct{0};
void NoteVt(uint64_t vt) {
    for (int i = 0; i < kVt; ++i) {
        uint64_t k = g_vtKey[i].load(std::memory_order_relaxed);
        if (k == vt) { g_vtN[i].fetch_add(1, std::memory_order_relaxed); return; }
        if (k == 0) {
            uint64_t z = 0;
            if (g_vtKey[i].compare_exchange_strong(z, vt) || z == vt) { g_vtN[i].fetch_add(1, std::memory_order_relaxed); return; }
        }
    }
}
void NoteGrid(uint64_t g) {
    for (int i = 0; i < kGr; ++i) {
        uint64_t k = g_grKey[i].load(std::memory_order_relaxed);
        if (k == g) return;
        if (k == 0) {
            uint64_t z = 0;
            if (g_grKey[i].compare_exchange_strong(z, g)) { g_grDistinct.fetch_add(1); return; }
            if (z == g) return;
        }
    }
}
using VFn = bool (*)(void* self, void* msg, void* cellArg);

void AtomicMax(std::atomic<uint64_t>& a, uint64_t v) {
    uint64_t c = a.load(std::memory_order_relaxed);
    while (v > c && !a.compare_exchange_weak(c, v, std::memory_order_relaxed)) {
    }
}

bool ReadI32(uintptr_t p, int32_t* out) {
    __try {
        *out = *(const volatile int32_t*)p;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool ReadOct(uintptr_t oct, const uint8_t* mat, uint32_t* n, uint8_t* m48) {
    __try {
        *n = *(const volatile uint32_t*)(oct + 0x16C);
        if (mat) memcpy(m48, mat, 48);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void FlushPumpFrame(Tls& t) {
    if (!t.pumpFrame || !t.pumpUnits) return;
    g_pump.frames.fetch_add(1, std::memory_order_relaxed);
    g_pump.ticks.fetch_add((uint64_t)t.pumpTicks, std::memory_order_relaxed);
    g_pump.units.fetch_add(t.pumpUnits, std::memory_order_relaxed);
    g_pump.recs.fetch_add(t.pumpRecs, std::memory_order_relaxed);
    const double ms = Ms(t.pumpTicks);
    if (ms >= 0.5) g_pump.over05.fetch_add(1, std::memory_order_relaxed);
    if (ms >= 2.0) g_pump.over2.fetch_add(1, std::memory_order_relaxed);
    if ((uint64_t)t.pumpTicks > g_pump.worstTicks.load(std::memory_order_relaxed)) {
        g_pump.worstTicks.store((uint64_t)t.pumpTicks, std::memory_order_relaxed);
        g_pump.worstUnits.store(t.pumpUnits, std::memory_order_relaxed);
        g_pump.worstRecs.store(t.pumpRecs, std::memory_order_relaxed);
        g_pump.worstFrame.store(t.pumpFrame, std::memory_order_relaxed);
    }
    if (ms >= 0.5 && g_pumpLines.fetch_add(1, std::memory_order_relaxed) < 60)
        g_log("OSS pump frame %lld: %.3f ms units %u records %u", (long long)t.pumpFrame, ms, t.pumpUnits, t.pumpRecs);
    t.pumpTicks = 0;
    t.pumpUnits = 0;
    t.pumpRecs = 0;
}

template <class T>
uint64_t Take(std::atomic<T>& a) {
    return (uint64_t)a.exchange(0, std::memory_order_relaxed);
}

DWORD WINAPI Reporter(void*) {
    int64_t f0 = Frame(), s0 = Qpc();
    for (;;) {
        Sleep(250);
        const int64_t f = Frame();
        if (f - f0 >= 600) {
            const double fr = (double)(f - f0);
            if (g_gridOn) {
                const uint64_t c = Take(g_grid.calls), ce = Take(g_grid.cells), t2 = Take(g_grid.type2), vc = Take(g_grid.vcalls),
                               tr = Take(g_grid.trues), tk = Take(g_grid.ticks), vt = Take(g_grid.vticks), mc = Take(g_grid.maxCells);
                g_log("OSS grid[%s]: %.0f frames, calls/f %.2f, cells/f %.0f, type2/f %.0f, vcalls/f %.0f, true %llu, ms/f %.4f (vfunc %.4f), "
                      "us/vcall %.3f, max cells/call %llu, grids seen %u, inline skips/f %.0f",
                      g_fastNow.load() ? "FAST" : (g_fastMode ? "PLAIN" : "PROBE"), fr, c / fr, ce / fr, t2 / fr, vc / fr, (unsigned long long)tr, Ms((int64_t)tk) / fr, Ms((int64_t)vt) / fr,
                      vc ? 1000.0 * Ms((int64_t)vt) / vc : 0.0, (unsigned long long)mc, g_grDistinct.load(), Take(g_gridSkips) / fr);
                if (g_fastMode == 2) g_fastNow.store(g_fastNow.load() ? 0 : 1);
                char b[512]; int n = 0;
                for (int i = 0; i < kVt && n < 480; ++i) {
                    const uint64_t k = g_vtKey[i].load(); if (!k) break;
                    n += wsprintfA(b + n, " %X:%u", (unsigned)(k - g_base), (unsigned)g_vtN[i].exchange(0));
                }
                b[n] = 0;
                g_log("OSS grid vtables (rva:calls):%s", b);
            }
            if (g_on[kOccReq]) {
                const int64_t nw = Qpc();
                const double wall = (double)(nw - g_occT0) / (double)g_freq.QuadPart;
                g_occT0 = nw;
                const uint64_t rq = Take(g_occ.req), rt = Take(g_occ.reqTicks), bx = Take(g_occ.box), bu = Take(g_occ.boxUniq),
                               bf = Take(g_occ.boxFull), ca = Take(g_occ.cast), rf = Take(g_occ.ref), rft = Take(g_occ.refTicks),
                               po = Take(g_occ.post), pt = Take(g_occ.postTicks), wa = Take(g_occ.wait), wt = Take(g_occ.waitTicks),
                               mx = Take(g_occ.maxReq);
                const double hand = Ms((int64_t)pt) + Ms((int64_t)wt) - Ms((int64_t)rt);  // sound-thread post+wait minus worker run time
                g_log("OCC census: %.2f s, %.0f frames, req/f %.2f, req core %.4f (%.1f us/req, max %.3f ms), cand/req %.1f, "
                      "cand repeat share %.1f%% (uniq %llu of %llu, set full %llu), cast arrivals %llu (%.1f%% of cand), "
                      "refine/f %.2f (%.4f core), posts %llu (%.1f us each), waits %llu (%.1f us each), handoff = post+wait-run %.3f ms/s "
                      "(%.1f us/req)",
                      wall, fr, rq / fr, wall > 0 ? Ms((int64_t)rt) / 1000.0 / wall : 0.0, rq ? 1000.0 * Ms((int64_t)rt) / rq : 0.0,
                      Ms((int64_t)mx), rq ? (double)bx / rq : 0.0, bx ? 100.0 * (bx - bu) / bx : 0.0, (unsigned long long)bu,
                      (unsigned long long)bx, (unsigned long long)bf, (unsigned long long)ca, bx ? 100.0 * ca / bx : 0.0, rf / fr,
                      wall > 0 ? Ms((int64_t)rft) / 1000.0 / wall : 0.0, (unsigned long long)po, po ? 1000.0 * Ms((int64_t)pt) / po : 0.0,
                      (unsigned long long)wa, wa ? 1000.0 * Ms((int64_t)wt) / wa : 0.0, wall > 0 ? hand / wall : 0.0,
                      rq ? 1000.0 * hand / rq : 0.0);
            }
            if (g_on[kBind]) {
                const uint64_t c = Take(g_bind.calls), tk = Take(g_bind.ticks), g = Take(g_bind.gadgets), mx = Take(g_bind.maxTicks),
                               mg = Take(g_bind.maxGadgets), o1 = Take(g_bind.over1);
                g_log("OSS bind: %.0f frames, calls %llu, gadgets %llu, ms/f %.4f, ms/call %.4f max %.3f, max gadgets %llu, calls >=1ms %llu",
                      fr, (unsigned long long)c, (unsigned long long)g, Ms((int64_t)tk) / fr, c ? Ms((int64_t)tk) / c : 0.0,
                      Ms((int64_t)mx), (unsigned long long)mg, (unsigned long long)o1);
            }
            if (g_on[kSet]) {
                const uint64_t c = Take(g_set.calls), d = Take(g_set.dirty), tk = Take(g_set.ticks), dt = Take(g_set.dirtyTicks),
                               mx = Take(g_set.maxTicks);
                g_log("OSS commit: %.0f frames, entries/f %.1f, dirty/f %.1f (%.1f%%), ms/f %.4f (dirty %.4f), us/call %.3f max %.3f ms",
                      fr, c / fr, d / fr, c ? 100.0 * d / c : 0.0, Ms((int64_t)tk) / fr, Ms((int64_t)dt) / fr,
                      c ? 1000.0 * Ms((int64_t)tk) / c : 0.0, Ms((int64_t)mx));
            }
            if (g_on[kOct]) {
                const uint64_t c = Take(g_oct.calls), n = Take(g_oct.n), tk = Take(g_oct.ticks), sm = Take(g_oct.same),
                               st = Take(g_oct.sameTicks), sn = Take(g_oct.sameN), mx = Take(g_oct.maxTicks), z = Take(g_oct.zeroN);
                g_log("OSS oct: %.0f frames, calls/f %.2f (n=0 %llu), n/f %.1f, ms/f %.4f, ms/call %.4f max %.3f, unchanged matrix "
                      "%.1f%% of calls (%.1f%% of n), unchanged ms/f %.4f%s",
                      fr, c / fr, (unsigned long long)z, n / fr, Ms((int64_t)tk) / fr, c ? Ms((int64_t)tk) / c : 0.0,
                      Ms((int64_t)mx), c ? 100.0 * sm / c : 0.0, n ? 100.0 * sn / n : 0.0, Ms((int64_t)st) / fr,
                      g_mapFull.load() ? " (map full)" : "");
            }
            if (g_on[kPump]) {
                const uint64_t pf = Take(g_pump.frames), tk = Take(g_pump.ticks), u = Take(g_pump.units), r = Take(g_pump.recs),
                               o5 = Take(g_pump.over05), o2 = Take(g_pump.over2), wt = Take(g_pump.worstTicks),
                               wu = Take(g_pump.worstUnits), wr = Take(g_pump.worstRecs);
                const int64_t wf = g_pump.worstFrame.exchange(0);
                g_log("OSS pump: %.0f frames, %llu with units, ms/f %.4f, units %llu, records %llu, frames >=0.5ms %llu >=2ms %llu, "
                      "worst %.3f ms (frame %lld, units %llu, records %llu)",
                      fr, (unsigned long long)pf, Ms((int64_t)tk) / fr, (unsigned long long)u, (unsigned long long)r,
                      (unsigned long long)o5, (unsigned long long)o2, Ms((int64_t)wt), (long long)wf, (unsigned long long)wu,
                      (unsigned long long)wr);
                g_pumpLines.store(0);
            }
            f0 = f;
        }
        const int64_t now = Qpc();
        if ((g_on[kSave] || g_on[kPrep]) && now - s0 >= g_freq.QuadPart * 60) {
            const uint64_t c = Take(g_saveCalls), tk = Take(g_saveTicks);
            if (g_on[kPrep]) {
                const uint64_t c = Take(g_prepCalls), tk = Take(g_prepTicks);
                g_log("OSS prep/min: %llu calls, %.3f ms total (all-time %llu)", (unsigned long long)c, Ms((int64_t)tk),
                      (unsigned long long)g_prepTotal.load());
            }
            g_log("OSS save/min: %llu snapshots, %.3f ms total (all-time %llu)", (unsigned long long)c, Ms((int64_t)tk),
                  (unsigned long long)g_saveTotal.load());
            s0 = now;
        }
    }
}

// ---- patching (same scheme as loadstats.cpp) ----
uint8_t* AllocIn(uintptr_t from, uintptr_t to) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + g - 1) & ~(g - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + g - 1) & ~(g - 1);
            if (c >= from && c + 4096 <= re && c + 4096 <= to)
                if (void* p = VirtualAlloc((void*)c, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}
uint8_t* AllocNear(uintptr_t lo, uintptr_t hi) {
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    if (uint8_t* p = AllocIn(hi, hi + reach)) return p;
    return AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo);
}

bool PatchAtomic(uint8_t* p, const uint8_t* bytes, size_t len) {
    const uintptr_t a = (uintptr_t)p, w8 = a & ~uintptr_t(7), w16 = a & ~uintptr_t(15);
    const bool fit8 = a + len <= w8 + 8, fit16 = a + len <= w16 + 16;
    if (!fit8 && !fit16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    DWORD old = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok;
    if (fit8) {
        volatile LONG64* q = (volatile LONG64*)w8;
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy((uint8_t*)&nw + (a - w8), bytes, len);
        ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    } else {
        volatile LONG64* q = (volatile LONG64*)w16;
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy((uint8_t*)nw + (a - w16), bytes, len);
        ok = _InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0;
    }
    VirtualProtect(win, wlen, old, &old);
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}


bool PatchSpin(uint8_t* p, const uint8_t* bytes, size_t len) {
    static const uint8_t spin[2] = {0xEB, 0xFE};
    uint8_t orig[2] = {p[0], p[1]};
    if (len < 3 || !PatchAtomic(p, spin, 2)) return false;
    DWORD old = 0;
    if (!VirtualProtect(p + 2, len - 2, PAGE_EXECUTE_READWRITE, &old)) {
        PatchAtomic(p, orig, 2);
        return false;
    }
    memcpy(p + 2, bytes + 2, len - 2);
    VirtualProtect(p + 2, len - 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return PatchAtomic(p, bytes, 2);
}

bool Patch(uint8_t* p, const uint8_t* bytes, size_t len) { return PatchAtomic(p, bytes, len) || PatchSpin(p, bytes, len); }
// row by row like the game with a prefetch of the cell 16 ahead and of the objects 8 ahead; for objects whose vfunc +0xA8 is 0x12AB0C run that
// function's side-effect-free early-out (obj+0x90, the frame-age test against obj+0x188, obj+0x1B8/0x1C0, obj+0x1C2, obj+0x10)
// inline and call it only when all pass. The early-out path writes nothing, so skipping the call is the same behaviour.

inline bool AgeOk(const uint8_t* obj, const uint8_t* ctx) {
    if (!*(const uint64_t*)(obj + 0x90)) return false;
    const uint32_t r9 = *(const uint32_t*)(ctx + 0x7560);
    const uint64_t now = *(const uint64_t*)(ctx + 0x6EB0);
    float k = 4.0f;
    if (r9) {
        const uint32_t ecx = *(const uint32_t*)(ctx + 0x7590) + *(const uint32_t*)(ctx + 0x6A90);
        const uint32_t edx = r9 > ecx ? ecx : r9;
        k = (float)(int64_t)(uint64_t)(r9 - edx);
        k = k * 3.0f;
        k = k / (float)(int64_t)(uint64_t)r9;
        k = k + 1.0f;
    }
    uint32_t a = *(const uint32_t*)(ctx + 0x7534);
    const uint32_t b = *(const uint32_t*)(ctx + 0x7538);
    if (a < b) a = b;
    const float x = (float)(int64_t)(uint64_t)a * k;
    const uint16_t ax = (uint16_t)((uint16_t)(int64_t)x + *(const uint16_t*)(ctx + 0x75AC));
    if (!(now > (uint64_t)ax + *(const uint64_t*)(obj + 0x188))) return false;
    if ((uint64_t)*(const uint16_t*)(obj + 0x1C0) + *(const uint64_t*)(obj + 0x1B8) >= now) return false;
    if (!obj[0x1C2]) return false;
    return *(const uint64_t*)(obj + 0x10) != 0;
}

bool GridFast(uint8_t* g, void* msg, uint64_t& cells, uint64_t& t2, uint64_t& vc, uint64_t& skips) {
    const uint32_t rows = *(uint32_t*)g, cols = *(uint32_t*)(g + 4);
    if (!*(uint32_t*)(g + 8) || !cols || !rows) return false;  // 0x12AA78: [g+8] == 0 -> false first
    const uint8_t* ctx = (const uint8_t*)msg;
    // like 0x12AA94: rows and the inner column count are taken once, but the row base ([g+0x10] + [g+4]*r*64) is re-read per
    // row, so a callback that reallocates the cell array behaves exactly as in the game.
    for (uint32_t r = 0; r < rows; ++r) {
        uint8_t* row = *(uint8_t**)(g + 0x10) + (((uint64_t)*(uint32_t*)(g + 4) * r) << 6);
        for (uint32_t c = 0; c < cols; ++c) {
            // prefetch runs ahead in the contiguous rows*cols array (a prefetch never faults)
            _mm_prefetch((const char*)(row + ((uint64_t)(c + 16) << 6)), _MM_HINT_T0);
            if ((uint64_t)r * cols + c + 8 < (uint64_t)rows * cols) {
                const uint8_t* pc = row + ((uint64_t)(c + 8) << 6);
                if (*(const int32_t*)(pc + 4) == 2) {
                    const uint8_t* po = *(const uint8_t* const*)(pc + 0x38);
                    if (po) {
                        _mm_prefetch((const char*)(po + 0x80), _MM_HINT_T0);
                        _mm_prefetch((const char*)(po + 0x180), _MM_HINT_T0);
                        _mm_prefetch((const char*)(po + 0x1C0), _MM_HINT_T0);
                    }
                }
            }
            uint8_t* cell = row + ((uint64_t)c << 6);
            ++cells;
            if (*(int32_t*)(cell + 4) != 2) continue;
            ++t2;
            uint8_t* obj = *(uint8_t**)(cell + 0x38);
            if (!obj) continue;
            const VFn f = *(VFn*)(*(uint64_t*)obj + 0xA8);
            if ((uintptr_t)f == g_vf12AB0C && !AgeOk(obj, ctx)) { ++skips; continue; }
            ++vc;
            if (f(obj, msg, cell + 0x18)) return true;
        }
    }
    return false;
}

// GridFast = 1 without GridProbe (#160086): the same GridFast walk, no timing, counters or report thread.
bool GridFastHook(uint8_t* g, void* msg) {
    uint64_t cells = 0, t2 = 0, vc = 0, sk = 0;
    return GridFast(g, msg, cells, t2, vc, sk);
}

bool GridHook(uint8_t* g, void* msg) {
    const int64_t t0 = Qpc();
    int64_t vt = 0;
    uint64_t cells = 0, t2 = 0, vc = 0, sk = 0;
    bool res = false;
    const uint32_t rows = *(uint32_t*)g, cols = *(uint32_t*)(g + 4);
    if (g_fastNow.load(std::memory_order_relaxed)) {
        res = GridFast(g, msg, cells, t2, vc, sk);
        if (res) g_grid.trues.fetch_add(1, std::memory_order_relaxed);
        g_gridSkips.fetch_add(sk, std::memory_order_relaxed);
    } else if (g_fastMode) {  // PLAIN window of the A/B: the game's own 0x12AA5C, timed only
        res = g_origGrid(g, msg);
        if (res) g_grid.trues.fetch_add(1, std::memory_order_relaxed);
    } else if (*(uint32_t*)(g + 8) && cols && rows) {
        for (uint32_t r = 0; r < rows && !res; ++r) {
            uint8_t* row = *(uint8_t**)(g + 0x10) + ((uint64_t)(*(uint32_t*)(g + 4)) * r << 6);
            for (uint32_t c = 0; c < cols; ++c) {
                uint8_t* cell = row + ((uint64_t)c << 6);
                ++cells;
                if (*(int32_t*)(cell + 4) != 2) continue;
                ++t2;
                void* obj = *(void**)(cell + 0x38);
                if (!obj) continue;
                const uint64_t vtab = *(uint64_t*)obj;
                NoteVt(vtab);
                const VFn f = *(VFn*)(vtab + 0xA8);
                ++vc;
                const int64_t a = Qpc();
                const bool r1 = f(obj, msg, cell + 0x18);
                vt += Qpc() - a;
                if (r1) { res = true; break; }
            }
        }
        if (res) g_grid.trues.fetch_add(1, std::memory_order_relaxed);
    }
    if (!g_fastMode) NoteGrid((uint64_t)g);
    g_grid.calls.fetch_add(1, std::memory_order_relaxed);
    g_grid.cells.fetch_add(cells, std::memory_order_relaxed);
    g_grid.type2.fetch_add(t2, std::memory_order_relaxed);
    g_grid.vcalls.fetch_add(vc, std::memory_order_relaxed);
    g_grid.vticks.fetch_add((uint64_t)vt, std::memory_order_relaxed);
    g_grid.ticks.fetch_add((uint64_t)(Qpc() - t0), std::memory_order_relaxed);
    AtomicMax(g_grid.maxCells, (uint64_t)rows * cols);
    return res;
}

}  // namespace

bool Start(const StartInfo& info) {
    g_log = info.log;
    g_base = info.base;
    g_frames = info.gameFrames;
    if (!g_log || !g_base || !info.iniPath) return false;
    bool any = false;
    for (int i = 0; i < kN; ++i) {
        wchar_t k[64];
        MultiByteToWideChar(CP_ACP, 0, kSites[i].key, -1, k, 64);
        g_on[i] = GetPrivateProfileIntW(L"Debug", k, 0, info.iniPath) != 0;
        any |= g_on[i];
    }
    const gridplan::Plan gp = gridplan::Resolve((int)GetPrivateProfileIntW(L"Debug", L"GridProbe", 0, info.iniPath),
                                                (int)GetPrivateProfileIntW(L"Debug", L"GridFast", 0, info.iniPath));
    g_gridOn = gp.hook == gridplan::Hook::Probe;
    g_fastMode = gp.fastMode;
    if (gp.fastModeDropped) g_log("OSS probe GridFast = 2 needs GridProbe = 1 (A/B per report window) - GridFast off");
    g_fastNow.store(g_fastMode == 1);
    g_vf12AB0C = info.base + Grva(0x12AB0C);
    g_origGrid = (bool (*)(uint8_t*, void*))(info.base + Grva(0x12AA5C));
    const bool gridHook = gp.hook != gridplan::Hook::None && info.knownBuild;  // GridFast = 1 hooks 0x4A2E00 on its own (#160086)
    any |= gridHook;
    if (!any) return false;
    if (!info.knownBuild && g_on[kOccReq] && OccRawOk(g_base)) {
        g_occRaw = true;  // keep only the census, everything else here needs a known build
        for (int i = 0; i < kOccReq; ++i) g_on[i] = false;
        g_gridOn = false;
        g_fastMode = 0;
        g_log("OSS probe: unknown build, OccCensus only (all 8 sites byte-match v2.02)");
    } else if (!info.knownBuild) {
        g_log("OSS probe: refused (unknown build; RVAs are v2.02)");
        PSkip_UnknownBuild("EngineFix", "OSS probe", gridHook ? "GridProbe" : nullptr);  // #169438
        return false;
    }
    QueryPerformanceFrequency(&g_freq);
    g_qpc0 = Qpc();
    g_occT0 = g_qpc0;
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    uint8_t* page = AllocNear(g_base, g_base + nt->OptionalHeader.SizeOfImage);
    if (!page) {
        g_log("OSS probe: no executable page within 2 GB - off");
        return false;
    }
    void (*thunks[kN])() = {oss_thunk0, oss_thunk1, oss_thunk2, oss_thunk3, oss_wrap4, oss_wrap5, oss_thunk6, oss_thunk7, oss_thunk8,
                            oss_thunk9, oss_thunk10, oss_thunk11, oss_thunk12, oss_thunk13};
    for (int i = 0; i < kN; ++i) {
        if (!g_on[i]) continue;
        if (kSites[i].vslot) {
            const uint32_t sRva = Grva(kSites[i].site), cRva = Grva(kSites[i].callee);
            uint64_t* slot = (uint64_t*)(g_base + sRva);
            if (!sRva || !cRva || *slot != g_base + cRva) {
                g_log("OSS probe %s: vtable slot %X != %X - skipped", kSites[i].key, kSites[i].site, kSites[i].callee);
                char f[64];  // #163749
                snprintf(f, sizeof f, "OSS probe %s", kSites[i].key);
                PSkip_Off("EngineFix", f, kSites[i].key);
                g_on[i] = false;
                continue;
            }
            oss_callee[i] = *slot;
            DWORD old = 0;
            bool ok = VirtualProtect(slot, 8, PAGE_READWRITE, &old) != 0;
            if (ok) {
                ok = InterlockedCompareExchange64((volatile LONG64*)slot, (LONG64)(uintptr_t)thunks[i], (LONG64)oss_callee[i]) ==
                     (LONG64)oss_callee[i];
                VirtualProtect(slot, 8, old, &old);
            }
            if (!ok) g_on[i] = false;
            g_log("OSS probe %s: vtable slot %X -> %X %s", kSites[i].key, sRva, cRva, ok ? "wrapped" : "PATCH FAILED");
            continue;
        }
        const uint32_t sRva = SiteRva(kSites[i].site), cRva = SiteRva(kSites[i].callee);
        uint8_t* p = (uint8_t*)(g_base + sRva);
        const int32_t rel = sRva ? *(const int32_t*)(p + 1) : 0;
        const uintptr_t tgt = (uintptr_t)p + 5 + rel;
        if (!sRva || !cRva || p[0] != 0xE8 || tgt != g_base + cRva) {
            g_log("OSS probe %s: site %X not 'call %X' - skipped", kSites[i].key, kSites[i].site, kSites[i].callee);
            char f[64];  // #163749
            snprintf(f, sizeof f, "OSS probe %s", kSites[i].key);
            PSkip_Off("EngineFix", f, kSites[i].key);
            g_on[i] = false;
            continue;
        }
        oss_callee[i] = tgt;
        oss_ret[i] = (uintptr_t)p + 5;
        uint8_t* stub = page + i * 16;  // jmp qword [rip+0]; dq thunk
        static const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
        memcpy(stub, jmp, 6);
        const uint64_t th = (uint64_t)thunks[i];
        memcpy(stub + 6, &th, 8);
        FlushInstructionCache(GetCurrentProcess(), stub, 16);
        uint8_t nb[5] = {0xE8};
        const int32_t nr = (int32_t)((intptr_t)stub - ((intptr_t)p + 5));
        memcpy(nb + 1, &nr, 4);
        const bool ok = Patch(p, nb, 5);
        if (!ok) g_on[i] = false;
        g_log("OSS probe %s: site %X -> %X %s", kSites[i].key, sRva, cRva, ok ? "hooked" : "PATCH FAILED");
    }
    if (gridHook) {
        const uint32_t gSiteRva = Grva(0x4A2E00), gCalleeRva = Grva(0x12AA5C);
        uint8_t* p = (uint8_t*)(g_base + gSiteRva);
        const uintptr_t tgt = (uintptr_t)p + 5 + (gSiteRva ? *(const int32_t*)(p + 1) : 0);
        bool ok = gSiteRva && gCalleeRva && p[0] == 0xE8 && tgt == g_base + gCalleeRva;
        if (!ok) PSkip_Off("EngineFix", "OSS probe GridProbe", g_gridOn ? "GridProbe" : "GridFast");  // #163749: bytes differ
        if (ok) {
            uint8_t* stub = page + kN * 16;
            static const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
            memcpy(stub, jmp, 6);
            const uint64_t th = g_gridOn ? (uint64_t)&GridHook : (uint64_t)&GridFastHook;
            memcpy(stub + 6, &th, 8);
            FlushInstructionCache(GetCurrentProcess(), stub, 16);
            uint8_t nb[5] = {0xE8};
            const int32_t nr = (int32_t)((intptr_t)stub - ((intptr_t)p + 5));
            memcpy(nb + 1, &nr, 4);
            ok = Patch(p, nb, 5);
        }
        if (!ok) {
            g_gridOn = false;
            g_fastMode = 0;
            g_fastNow.store(0);
        }
        g_log("OSS probe %s: site 4A2E00 -> 12AA5C %s", g_gridOn || !ok ? "GridProbe" : "GridFast (no probe)",
              ok ? "hooked" : "PATCH FAILED / bytes differ");
    }
    bool hooked = g_gridOn;
    for (int i = 0; i < kN; ++i) hooked |= g_on[i];
    if (hooked) {
        HANDLE h = CreateThread(nullptr, 0, Reporter, nullptr, 0, nullptr);
        if (h) CloseHandle(h);
    }
    return true;
}

}  // namespace ossprobe

using namespace ossprobe;

extern "C" void ossprobe_Enter(uint32_t id, uint64_t* regs, uint64_t* retSlot) {
    Tls& t = t_tls;
    if (t.depth[id]++ != 0) return;  // outermost call per thread only
    if (id == kOccReq) {
        t.occ.NewRequest();  // new request: forget the node boxes of the previous one
    } else if (id == kOccBox) {
        // box min = xmm1..xmm3 low floats (call 167B30(rcx, xmm1, xmm2, xmm3)); regs: rcx rdx r8 r9 r10 r11 xmm0..3 (16 B each)
        uint32_t f[3];
        memcpy(&f[0], &regs[8], 4);
        memcpy(&f[1], &regs[10], 4);
        memcpy(&f[2], &regs[12], 4);
        const int r = t.occ.Add(occset::BoxKey(f[0], f[1], f[2]));
        const bool uniq = r != 0, full = r == 2;
        g_occ.box.fetch_add(1, std::memory_order_relaxed);
        if (full) g_occ.boxFull.fetch_add(1, std::memory_order_relaxed);  // table full: counted as new (undercounts repeats)
        if (uniq || full) g_occ.boxUniq.fetch_add(1, std::memory_order_relaxed);
    } else if (id == kOccCast) {
        g_occ.cast.fetch_add(1, std::memory_order_relaxed);
    }
    if (id == kOct) {
        uint8_t m[48];
        const uint8_t* mat = (const uint8_t*)retSlot[6];  // arg6 = &owner world matrix (48 B)
        uint32_t n = 0;
        const bool okr = ReadOct((uintptr_t)regs[0], mat, &n, m);
        t.octN = okr ? n : 0;
        t.octSame = okr && mat && MatrixSame((uintptr_t)regs[0], m);
    } else if (id == kPump) {
        t.unit = (uintptr_t)regs[0];
        if (!ReadI32(t.unit + 0xF4, &t.cur0)) t.unit = 0;
    } else if (id == kBind) {
        t.bindUnit = (uintptr_t)regs[0];
        if (!ReadI32(t.bindUnit + 0xF4, &t.bindCur0)) t.bindUnit = 0;
    } else if (id == kSet) {
        int32_t w = 0;  // reads +0x54..+0x57; mask word = high half
        t.setDirty = ReadI32((uintptr_t)regs[0] + 0x54, &w) && (((uint32_t)w >> 16) & 0x3FF) != 0;
    } else if (id == kPrep) {
        const uint64_t ra = retSlot[0];
        bool seen = false;
        const uint32_t n = g_prepCallers.load(std::memory_order_relaxed);
        for (uint32_t i = 0; i < n && i < 8; ++i) seen |= g_prepSeen[i] == ra;
        if (!seen && n < 8) {
            const uint32_t k = g_prepCallers.fetch_add(1);
            if (k < 8) {
                g_prepSeen[k] = ra;
                g_log("OSS prep caller #%u: ret %llX (rva %llX) frame %lld tid %lu", k + 1, (unsigned long long)ra,
                      (unsigned long long)(ra - g_base), (long long)Frame(), GetCurrentThreadId());
            }
        }
    }
    t.t0[id] = Qpc();
}

extern "C" void ossprobe_Exit(uint32_t id) {
    const int64_t t1 = Qpc();
    Tls& t = t_tls;
    if (--t.depth[id] != 0) return;
    const int64_t dt = t1 - t.t0[id];
    if (id >= kOccReq) {
        if (id == kOccReq) {
            g_occ.req.fetch_add(1, std::memory_order_relaxed);
            g_occ.reqTicks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
            AtomicMax(g_occ.maxReq, (uint64_t)dt);
        } else if (id == kOccRef) {
            g_occ.ref.fetch_add(1, std::memory_order_relaxed);
            g_occ.refTicks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
        } else if (id == kOccPost1 || id == kOccPost2) {
            g_occ.post.fetch_add(1, std::memory_order_relaxed);
            g_occ.postTicks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
        } else if (id == kOccWait1 || id == kOccWait2) {
            g_occ.wait.fetch_add(1, std::memory_order_relaxed);
            g_occ.waitTicks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
        }
        return;
    }
    if (id == kOct) {
        g_oct.calls.fetch_add(1, std::memory_order_relaxed);
        g_oct.n.fetch_add(t.octN, std::memory_order_relaxed);
        if (!t.octN) g_oct.zeroN.fetch_add(1, std::memory_order_relaxed);
        g_oct.ticks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
        AtomicMax(g_oct.maxTicks, (uint64_t)dt);
        if (t.octSame) {
            g_oct.same.fetch_add(1, std::memory_order_relaxed);
            g_oct.sameN.fetch_add(t.octN, std::memory_order_relaxed);
            g_oct.sameTicks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
        }
    } else if (id == kPump) {
        const int64_t f = Frame();
        if (f != t.pumpFrame) {
            FlushPumpFrame(t);
            t.pumpFrame = f;
        }
        int32_t c1 = 0;
        if (t.unit && ReadI32(t.unit + 0xF4, &c1) && c1 > t.cur0) t.pumpRecs += (uint32_t)(c1 - t.cur0);
        t.pumpTicks += dt;
        t.pumpUnits += 1;
    } else if (id == kBind) {
        int32_t c1 = 0;
        uint32_t g = 0;
        if (t.bindUnit && ReadI32(t.bindUnit + 0xF4, &c1) && c1 > t.bindCur0) g = (uint32_t)(c1 - t.bindCur0);
        g_bind.calls.fetch_add(1, std::memory_order_relaxed);
        g_bind.ticks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
        g_bind.gadgets.fetch_add(g, std::memory_order_relaxed);
        AtomicMax(g_bind.maxTicks, (uint64_t)dt);
        AtomicMax(g_bind.maxGadgets, g);
        const double ms = Ms(dt);
        if (ms >= 1.0) g_bind.over1.fetch_add(1, std::memory_order_relaxed);
        if (g_bindLines.fetch_add(1, std::memory_order_relaxed) < 3000)
            g_log("OSS bind call frame %lld: %.3f ms gadgets %u (cursor %d -> %d)", (long long)Frame(), ms, g, t.bindCur0, c1);
    } else if (id == kPrep) {
        g_prepCalls.fetch_add(1, std::memory_order_relaxed);
        g_prepTotal.fetch_add(1, std::memory_order_relaxed);
        g_prepTicks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
    } else if (id == kSet) {
        g_set.calls.fetch_add(1, std::memory_order_relaxed);
        g_set.ticks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
        AtomicMax(g_set.maxTicks, (uint64_t)dt);
        if (t.setDirty) {
            g_set.dirty.fetch_add(1, std::memory_order_relaxed);
            g_set.dirtyTicks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
        }
    } else {
        const uint64_t k = g_saveTotal.fetch_add(1) + 1;
        g_saveCalls.fetch_add(1, std::memory_order_relaxed);
        g_saveTicks.fetch_add((uint64_t)dt, std::memory_order_relaxed);
        g_log("OSS save #%llu: %.3f ms (tid %lu)", (unsigned long long)k, Ms(dt), GetCurrentThreadId());
    }
}
