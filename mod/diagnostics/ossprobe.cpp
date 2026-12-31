// ossprobe.cpp - see ossprobe.h. Measurement only (#152382 Octree split, #152387 stream-in pump, #152396 save snapshot,
// #152446 stage-unit collision bind flush, #152416 dirty-set commit 0x4C2FB8).
#include <windows.h>
#include <tlhelp32.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <intrin.h>

#include "ossprobe.h"
#include "../shared/codepatch.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off
#include "../shared/freeze_guard.h"

extern "C" {
extern uint64_t oss_callee[6];
extern uint64_t oss_ret[6];
void oss_thunk0();
void oss_thunk1();
void oss_thunk2();
void oss_thunk3();
void oss_wrap4();
void oss_wrap5();
void ossprobe_Enter(uint32_t id, uint64_t* regs, uint64_t* retSlot);
void ossprobe_Exit(uint32_t id);
}

namespace ossprobe {
namespace {

enum : uint32_t { kOct = 0, kPump = 1, kSave = 2, kBind = 3, kSet = 4, kPrep = 5, kN = 6 };

struct Site {
    const char* key;
    const wchar_t* ini;  // the same name
    uint32_t site;    // E8 call
    uint32_t callee;  // expected target
    bool vslot;       // site = RVA of a vtable qword holding callee (entry wrapper) instead of an E8 call
};
constexpr Site kSites[kN] = {
    {"OctreeProbe", L"OctreeProbe", 0xED062, 0xED08C},      // Octree element pass 0xECF24 -> JobDispatchSplitWork
    {"StreamPumpProbe", L"StreamPumpProbe", 0x7251E5, 0x37025C}, // pump 0x725194 -> stream-in slicer, one call per unit in pump+0x248
    {"SaveSnapProbe", L"SaveSnapProbe", 0x5B7857, 0x5B8AAC},   // 0x5B76DC -> 9 MB save snapshot
    {"BindFlushProbe", L"BindFlushProbe", 0x31F87E, 0x1FC3BB8}, // 0x31F764 -> stage-unit collision bind batch (<= 160 gadgets, unit+0xF4 cursor)
    {"DirtyCommitProbe", L"DirtyCommitProbe", 0x3903248, 0x4C2FB8, true},  // vtable 0x3903200 slot +0x48 -> dirty-set commit (only ref)
    {"PostPrepProbe", L"PostPrepProbe", 0x40EC650, 0x346D49C, true},    // vtable 0x40EC608 slot 9 -> post-effect node Prepare (#152610)
};

void (*g_log)(const char*, ...) = nullptr;
int64_t (*g_frames)() = nullptr;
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
        const int64_t f = g_frames();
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

std::atomic<uint64_t> g_prepCalls{0}, g_prepTotal{0}, g_prepTicks{0};
std::atomic<uint32_t> g_prepCallers{0};  // first distinct callers logged (cap 8)
uint64_t g_prepSeen[8];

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
                const uint64_t pc = Take(g_prepCalls), pt = Take(g_prepTicks);
                g_log("OSS prep/min: %llu calls, %.3f ms total (all-time %llu)", (unsigned long long)pc, Ms((int64_t)pt),
                      (unsigned long long)g_prepTotal.load());
            }
            g_log("OSS save/min: %llu snapshots, %.3f ms total (all-time %llu)", (unsigned long long)c, Ms((int64_t)tk),
                  (unsigned long long)g_saveTotal.load());
            s0 = now;
        }
    }
}

}  // namespace

bool Wanted(const wchar_t* iniPath) {
    bool any = false;
    for (int i = 0; i < kN; ++i) {
        g_on[i] = GetPrivateProfileIntW(L"Debug", kSites[i].ini, 0, iniPath) != 0;
        any |= g_on[i];
    }
    return any;
}

bool Start(const StartInfo& info) {
    g_log = info.log;
    g_base = info.base;
    g_frames = info.gameFrames;
    if (!g_log || !g_base || !info.iniPath) return false;
    if (!Wanted(info.iniPath)) return false;
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(info.knownBuild, "ossprobe.cpp", &miss, &nMiss)) {  // #anybuild
        g_log("OSS probe: not started on this game build - %s", gamerva::SitesWhy(info.knownBuild, miss, nMiss));
        PSkip_UnknownBuild("Diagnostics", "OSS probe", nullptr);  // #169438
        return false;
    }
    if (!info.knownBuild) g_log("OSS probe: other game build - call sites / vtable slots found by pattern, each checked before it is hooked");
    QueryPerformanceFrequency(&g_freq);
    g_qpc0 = Qpc();
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    uint8_t* page = codepatch::AllocNear(g_base, g_base + nt->OptionalHeader.SizeOfImage, 4096);
    if (!page) {
        g_log("OSS probe: no executable page within 2 GB - off");
        return false;
    }
    void (*thunks[kN])() = {oss_thunk0, oss_thunk1, oss_thunk2, oss_thunk3, oss_wrap4, oss_wrap5};
    for (int i = 0; i < kN; ++i) {
        if (!g_on[i]) continue;
        if (kSites[i].vslot) {
            const uint32_t sRva = Grva(kSites[i].site), cRva = Grva(kSites[i].callee);
            uint64_t* slot = (uint64_t*)(g_base + sRva);
            if (!sRva || !cRva || *slot != g_base + cRva) {
                g_log("OSS probe %s: vtable slot %X != %X - skipped", kSites[i].key, kSites[i].site, kSites[i].callee);
                char f[64];  // #163749
                snprintf(f, sizeof f, "OSS probe %s", kSites[i].key);
                PSkip_Off("Diagnostics", f, kSites[i].key);
                g_on[i] = false;
                continue;
            }
            oss_callee[i] = *slot;
            codepatch::PageUnlock slotPage(slot, 8, PAGE_READWRITE);
            bool ok = static_cast<bool>(slotPage);
            if (ok) {
                ok = InterlockedCompareExchange64((volatile LONG64*)slot, (LONG64)(uintptr_t)thunks[i], (LONG64)oss_callee[i]) ==
                     (LONG64)oss_callee[i];
                slotPage.Close();
            }
            if (!ok) g_on[i] = false;
            g_log("OSS probe %s: vtable slot %X -> %X %s", kSites[i].key, sRva, cRva, ok ? "wrapped" : "PATCH FAILED");
            continue;
        }
        const uint32_t sRva = Grva(kSites[i].site), cRva = Grva(kSites[i].callee);
        uint8_t* p = (uint8_t*)(g_base + sRva);
        const int32_t rel = sRva ? *(const int32_t*)(p + 1) : 0;
        const uintptr_t tgt = (uintptr_t)p + 5 + rel;
        if (!sRva || !cRva || p[0] != 0xE8 || tgt != g_base + cRva) {
            g_log("OSS probe %s: site %X not 'call %X' - skipped", kSites[i].key, kSites[i].site, kSites[i].callee);
            char f[64];  // #163749
            snprintf(f, sizeof f, "OSS probe %s", kSites[i].key);
            PSkip_Off("Diagnostics", f, kSites[i].key);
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
        const bool ok = codepatch::Patch(p, nb, 5);
        if (!ok) g_on[i] = false;
        g_log("OSS probe %s: site %X -> %X %s", kSites[i].key, sRva, cRva, ok ? "hooked" : "PATCH FAILED");
    }
    bool hooked = false;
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
