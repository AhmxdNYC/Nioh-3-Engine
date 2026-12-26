// psojournal.cpp - PJ: PSO journal + title-screen prewarm. Design and safety argument: psojournal.h, notes\stutter.md 3.1.
//
// File format (little-endian; one file per device class, <ini folder>\Nioh3EngineFix_pj\pj_<os>_<gpu>_sm<NN>.bin):
//   header 48 B: 'N3PJ', version, Nioh3.exe TimeDateStamp, SizeOfImage, device-class string (32 B). A different exe build
//                is kept (PJ_KeepOverUpdate = 0: starts a new journal); another device class or format always starts a new one.
//   chunks:      {u32 tag, u32 len, u64 sum = Hash128(payload).a} + payload, appended in first-seen order.
//     'SHDR'  key(16) + shader container (one per distinct shader)
//     'RSIG'  key(16) + node mask(4) + pad(4) + serialized root signature (one per distinct blob)
//     'PSO1'  record (below); its key = Hash128(record), one per distinct desc
//   A chunk whose header or record checksum fails ends the journal there (the tail is cut: a crash mid-append costs only
//   the last chunk). A shader / root-signature chunk is verified when the prewarm reads it.
//   record: u8 kind (1 graphics desc, 2 compute desc, 3 stream), u8 version 1, u8 shader count, u8 has input layout,
//           u32 fixed length, u32 root-signature offset (~0 = none), u32 0, key(16) root signature,
//           fixed bytes (the desc / stream with every pointer zeroed and every padding byte zero),
//           shader count x {u32 offset, u32 length, key(16)},
//           [input layout: u32 offset, u32 n, n x {6 x u32 element fields, u8 name length, name}]
//
// PL (1.7.46, notes\boot-shader-compile.md): a persistent ID3D12PipelineLibrary for the BOOT PSO list (the ~17,000 PSOs
// the game creates before the title in every launch; the gate is the game's own list returning: psojournal_gate_calc.h).
// Every engine create before the boot gate is first looked up in the
// library (LoadGraphics/Compute/Pipeline with the engine's own desc; the D3D12 runtime refuses a desc that differs from the
// stored one); a miss runs the engine's own call and stores the result. At the gate the library is serialized (only when
// something new was stored) and released. File: <ini folder>\Nioh3EngineFix_pj\pl_<os>_<gpu>_sm<NN>.bin = 128-byte header
// (exe build, device class, adapter ids, UMD driver version, blob size + Hash128) + the D3D12 blob. The blob is mapped
// read-only for the whole session (file-backed pages, no commit charge); a rewrite while it is mapped goes to .new and is
// promoted at the next launch. Any mismatch (exe, driver, adapter, size, checksum) or a D3D12 refusal starts a new library;
// any load error falls back to the engine's own call. After the gate nothing changes: runtime creates belong to PJ / PJH.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "../shared/gamerva.h"
#include "../shared/freeze_guard.h"
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "psojournal.h"
#include "../common/d3dpso.h"
#include "psocfg.h"
#include "diag_site.h"
#include "psojournal_test.h"
#include "psojournal_internal.h"

namespace pj {
namespace detail {

// ---- state (types: psojournal_internal.h) ---------------------------------------------------------------------------
Cfg g_cfg;
volatile uint32_t g_pjhSwitch = 0;  // PJH live switch (menu row): 1 = hand prewarmed PSOs to the engine's creates
void (*g_log)(const char*, ...) = nullptr;
Set g_set[kMaxSets];
volatile LONG g_setN = 0;
SRWLOCK g_installLock = SRWLOCK_INIT;
thread_local int t_depth = 0;  // raised around calls into the runtime (nested proxy hooks) and on the prewarm thread
void* volatile g_gameDev = nullptr;  // the device the engine creates its PSOs on (first one seen; no reference held)
volatile LONG64 g_lastCreate = 0;    // QPC of the engine's last PSO create
double g_qpcMs = 0;
// hook-side knowledge (g_lock): what is in the journal or queued, what the engine created in this session
SRWLOCK g_lock = SRWLOCK_INIT;
std::unordered_set<Key, KeyHash> g_shKnown, g_rsKnown;
std::unordered_map<const void*, Key> g_rsPtr;
std::unordered_map<Key, uint8_t, KeyHash> g_rec;
std::unordered_map<Key, IUnknown*, KeyHash> g_kept;  // PJH: prewarmed PSOs waiting for the engine's create (one reference each)
std::unordered_map<Key, IUnknown*, KeyHash> g_rsObj;  // PJH: the engine's root signatures by blob key (one reference held each)
std::atomic<bool> g_bootDone{false};  // the boot PSO list is done (title idle + quiet): from now on creates are journaled
void* volatile g_gameDev2 = nullptr;  // ID3D12Device2 interface of g_gameDev (the stream creates arrive on it)

// writer queue (g_qLock)
SRWLOCK g_qLock = SRWLOCK_INIT;
std::vector<Item> g_q;
size_t g_qBytes = 0;
HANDLE g_qEvent = nullptr, g_loadedEvent = nullptr;
std::atomic<uint64_t> g_enq{0}, g_done{0};
std::atomic<bool> g_full{false}, g_loaded{false};

// counters
std::atomic<uint64_t> g_seen{0}, g_skipped{0}, g_dropped{0}, g_bootCreates{0};
std::atomic<uint64_t> g_playN{0}, g_playTicks{0}, g_playMax{0}, g_playSlow{0};  // the game's creates after the boot list that were really built
std::atomic<uint64_t> g_handed{0}, g_handMiss{0}, g_keptN{0}, g_keepRefused{0};
std::atomic<uint32_t> g_fileRecs{0}, g_newRecs{0}, g_shaders{0}, g_rootSigs{0};
std::atomic<uint64_t> g_fileBytes{0};
std::atomic<int> g_pwState{0};
std::atomic<uint32_t> g_pwCand{0}, g_pwAlready{0}, g_pwOk{0}, g_pwFailed{0}, g_pwMissing{0};
double g_pwMs = 0, g_pwMaxMs = 0;
uint32_t g_skipWhy[4] = {};  // 0 read fault, 1 unknown root signature, 2 unsupported field, 3 alloc

// writer-owned journal index (only the writer thread writes it after load; the prewarm reads it after g_loadedEvent)
std::unordered_map<Key, Loc, KeyHash> g_fileSh, g_fileRs;
std::unordered_set<Key, KeyHash> g_fileRecIds;
std::vector<std::vector<uint8_t>> g_startRecs;  // records in the journal at start (prewarm list), freed after the prewarm
SRWLOCK g_idxLock = SRWLOCK_INIT;                // g_fileSh / g_fileRs (writer inserts, prewarm looks up)
std::wstring g_path;
HANDLE g_file = INVALID_HANDLE_VALUE;
uint64_t g_end = 0;


// ---- helpers -------------------------------------------------------------------------------------------------------------
bool SafeCopy(void* dst, const void* src, size_t n) {
    __try {
        memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// copies a NUL-terminated string of at most cap-1 chars; -1 on fault or when longer
int SafeStr(char* dst, const char* src, int cap) {
    __try {
        int i = 0;
        for (; i < cap - 1 && src[i]; ++i) dst[i] = src[i];
        dst[i] = 0;
        return src[i] ? -1 : i;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

uint64_t Rotl(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
uint64_t Fmix(uint64_t k) {
    k ^= k >> 33;
    k *= 0xFF51AFD7ED558CCDull;
    k ^= k >> 33;
    k *= 0xC4CEB9FE1A85EC53ull;
    k ^= k >> 33;
    return k;
}
Key Hash128(const void* p, size_t n) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    uint64_t h1 = 0x9E3779B97F4A7C15ull ^ n, h2 = 0xC2B2AE3D27D4EB4Full + n;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t w;
        memcpy(&w, b + i, 8);
        h1 ^= Rotl(w * 0x87C37B91114253D5ull, 31) * 0x4CF5AD432745937Full;
        h1 = Rotl(h1, 27) * 5 + 0x52DCE729;
        h2 += w ^ h1;
        h2 = Rotl(h2, 33) * 0x9E3779B97F4A7C15ull + 0x38495AB5;
    }
    uint64_t t = 0;
    memcpy(&t, b + i, n - i);
    h1 ^= Rotl(t * 0x87C37B91114253D5ull, 31) * 0x4CF5AD432745937Full;
    h2 += t ^ h1;
    h1 = Fmix(h1 + h2);
    h2 = Fmix(h2 + h1);
    return {h1, h2 ^ h1};
}

int64_t Qpc() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}
size_t Round8(size_t n) { return (n + 7) & ~size_t(7); }

// ---- writer queue --------------------------------------------------------------------------------------------------------
bool Enqueue(uint32_t tag, const Key& key, std::vector<uint8_t>&& data) {
    const size_t sz = data.size() + 16;
    AcquireSRWLockExclusive(&g_qLock);
    const bool fits = g_qBytes + sz <= kMaxQueueBytes;
    if (fits) {
        g_qBytes += sz;
        g_q.push_back(Item{tag, key, std::move(data)});
        g_enq.fetch_add(1);
    }
    ReleaseSRWLockExclusive(&g_qLock);
    if (!fits) {
        g_dropped.fetch_add(1);
        return false;
    }
    SetEvent(g_qEvent);
    return true;
}

// rec / id = Encode(s) and its key (computed by the hook before the engine's create). Before the boot PSO list is done the
// desc is only marked as created by the engine (the game creates its boot list in every launch: nothing to prewarm);
// after it, every new desc is journaled (the runtime first-use creates that hitch).
void RecordPso(const Ser& s, std::vector<uint8_t>&& rec, const Key& id) {
    const bool boot = !g_bootDone.load(std::memory_order_acquire);
    bool fresh;
    AcquireSRWLockExclusive(&g_lock);
    auto it = g_rec.find(id);
    if (it == g_rec.end() && g_rec.size() >= kMaxRecKeys) {
        fresh = false;  // bookkeeping full: neither journaled nor marked
    } else {
        uint8_t& f = g_rec[id];
        fresh = !boot && !(f & (kKnown | kBoot));  // a boot-list desc is never journaled, even when created again later
        f |= kCreated | kEngine | (boot ? kBoot : kKnown);
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (boot) g_bootCreates.fetch_add(1, std::memory_order_relaxed);
    if (!fresh) return;
    // full: dropped, unless the gate's migration (old journal full of boot-list records) is about to make room
    if (g_full.load(std::memory_order_relaxed) && g_migState.load(std::memory_order_relaxed) != 1) {
        g_dropped.fetch_add(1);
        return;
    }
    for (int i = 0; i < s.nSh; ++i) {
        const ShRef& r = s.sh[i];
        AcquireSRWLockExclusive(&g_lock);
        const bool need = g_shKnown.insert(r.key).second;
        ReleaseSRWLockExclusive(&g_lock);
        if (!need) continue;
        std::vector<uint8_t> blob(16 + r.len);
        memcpy(blob.data(), &r.key, 16);
        if (!SafeCopy(blob.data() + 16, r.ptr, r.len) || !Enqueue(kTagShader, r.key, std::move(blob))) {
            AcquireSRWLockExclusive(&g_lock);
            g_shKnown.erase(r.key);  // try again with the next PSO that uses it
            ReleaseSRWLockExclusive(&g_lock);
        }
    }
    Enqueue(kTagPso, id, std::move(rec));
}

void NoteCreate(ID3D12Device* self) {
    InterlockedCompareExchangePointer(&g_gameDev, self, nullptr);
    InterlockedExchange64(&g_lastCreate, Qpc());
    g_seen.fetch_add(1, std::memory_order_relaxed);
}

// Serializes an engine desc before its create: false = not journaled (reason counted)
bool Prepare(int kind, const void* desc, Ser& s, std::vector<uint8_t>& rec, Key& id) {
    try {
        bool ok = false;
        if (kind == 1) ok = SerGfx(static_cast<const D3D12_GRAPHICS_PIPELINE_STATE_DESC*>(desc), s);
        if (kind == 2) ok = SerCs(static_cast<const D3D12_COMPUTE_PIPELINE_STATE_DESC*>(desc), s);
        if (kind == 3) ok = SerStream(static_cast<const D3D12_PIPELINE_STATE_STREAM_DESC*>(desc), s);
        if (ok) {
            rec = Encode(s);
            if (rec.size() > kMaxRecord) {
                s.why = 2;
                return false;
            }
            id = Hash128(rec.data(), rec.size());
        }
        return ok;
    } catch (...) {
        s.why = 3;
        return false;
    }
}
void CountSkip(const Ser& s) {
    g_skipped.fetch_add(1);
    InterlockedIncrement(reinterpret_cast<volatile LONG*>(&g_skipWhy[s.why & 3]));
}

// PJH: the prewarmed PSO for this desc, if one is waiting (it leaves the map; the caller owns its reference). A miss
// marks the desc as created by the engine before the engine's create runs, so a prewarm racing with it does not keep a
// second copy.
IUnknown* TakeKept(const Key& id) {
    IUnknown* p = nullptr;
    AcquireSRWLockExclusive(&g_lock);
    auto it = g_kept.find(id);
    if (it != g_kept.end()) {
        p = it->second;
        g_kept.erase(it);
    }
    if (g_rec.size() < kMaxRecKeys || g_rec.count(id)) g_rec[id] |= kCreated | kEngine;
    ReleaseSRWLockExclusive(&g_lock);
    if (p) g_keptN.fetch_sub(1, std::memory_order_relaxed);
    return p;
}

void OnRootSig(const void* blob, size_t len, UINT node, void* obj) {
    try {
        if (!blob || !len || len > kMaxBlob) return;
        std::vector<uint8_t> data(24 + len);
        if (!SafeCopy(data.data() + 24, blob, len)) return;
        const Key k = Hash128(data.data() + 24, len);
        memcpy(data.data(), &k, 16);
        memcpy(data.data() + 16, &node, 4);
        void* rs = nullptr;
        if (FAILED(static_cast<IUnknown*>(obj)->QueryInterface(kIID_RootSig, &rs)) || !rs) return;
        // the pointer value is what the PSO descs carry; with PJH one reference to the first object per blob is kept so
        // the prewarm builds its PSOs on the engine's own root signature (a hand-over then carries the exact pointer
        // the engine would have passed)
        bool hold = false;
        AcquireSRWLockExclusive(&g_lock);
        if (g_rsPtr.size() < kMaxRsPtrs || g_rsPtr.count(rs)) g_rsPtr[rs] = k;
        const bool need = g_rsKnown.insert(k).second;
        if (g_cfg.handover && !g_rsObj.count(k) && g_rsObj.size() < kMaxRsObj) {
            g_rsObj[k] = static_cast<IUnknown*>(rs);
            hold = true;
        }
        ReleaseSRWLockExclusive(&g_lock);
        if (!hold) static_cast<IUnknown*>(rs)->Release();
        if (need && !Enqueue(kTagRootSig, k, std::move(data))) {
            AcquireSRWLockExclusive(&g_lock);
            g_rsKnown.erase(k);
            ReleaseSRWLockExclusive(&g_lock);
        }
    } catch (...) {
    }
}

// ---- boot PSO list timing (every engine create before the boot gate; PJ or PL on) -------------------------------------
std::atomic<uint64_t> g_bN{0}, g_bTicks{0}, g_bMax{0};
std::atomic<int64_t> g_bFirst{0}, g_bLast{0};
std::atomic<uint32_t> g_bThreads{0};
thread_local bool t_bootSeen = false;
int64_t g_qpcStart = 0;                // QPC at process creation (log times are "+s after process start")
std::atomic<int64_t> g_devQpc{0};      // QPC when the first device was reported
void BootNote(int64_t t0, int64_t t1) {
    const uint64_t dt = (uint64_t)(t1 - t0);
    g_bN.fetch_add(1, std::memory_order_relaxed);
    g_bTicks.fetch_add(dt, std::memory_order_relaxed);
    for (uint64_t m = g_bMax.load(std::memory_order_relaxed); dt > m && !g_bMax.compare_exchange_weak(m, dt);) {
    }
    int64_t z = 0;
    g_bFirst.compare_exchange_strong(z, t0);
    for (int64_t m = g_bLast.load(std::memory_order_relaxed); t1 > m && !g_bLast.compare_exchange_weak(m, t1);) {
    }
    if (!t_bootSeen) {
        t_bootSeen = true;
        g_bThreads.fetch_add(1, std::memory_order_relaxed);
    }
    if (g_blPhase.load(std::memory_order_relaxed) == 1) g_blCreates.fetch_add(1, std::memory_order_relaxed);
}

// EngineCreate: before the boot gate with PL = 1: load the PSO from the pipeline library once it is open (else count it early)
static __forceinline void EngineBootLoad(const int& kind, ID3D12Device* const& self, const void* const& d, const Key& id, REFIID riid, void** const& pp, const bool& plOn, const bool& ok, bool& loaded) {
    if (plOn && ok && pp) {
        if (g_plPhase.load(std::memory_order_acquire) == 1) loaded = PlTryLoad(kind, self, d, id, riid, pp);
        else if (g_plPhase.load(std::memory_order_relaxed) == 0) g_plEarly.fetch_add(1, std::memory_order_relaxed);
    } else if (plOn && pp && d && !ok) {
        g_plSkipPrep.fetch_add(1, std::memory_order_relaxed);  // GH #291: no serialized desc = no name to load / store under
    }
}

// EngineCreate: a boot create that succeeded: noted, stored in the pipeline library (PL) and/or recorded (PJ)
static __forceinline void EngineBootStore(const int& kind, ID3D12Device* const& self, const void* const& d, void** const& pp, Ser& s, std::vector<uint8_t>& rec, Key& id, const HRESULT& hr, const bool& plOn, const bool& ok, const bool& loaded) {
    if (plOn && ok && !loaded && hr != S_OK) g_plSkipHr.fetch_add(1, std::memory_order_relaxed);  // GH #291
    if (hr == S_OK && d && pp && *pp) {
        NoteCreate(self);
        if (plOn && ok && !loaded) PlStore(kind, self, id, static_cast<IUnknown*>(*pp));
        if (g_cfg.mode) {
            if (ok) RecordPso(s, std::move(rec), id);
            else CountSkip(s);
        }
    }
}

// EngineCreate: a create after the gate that succeeded: noted and recorded (PJ)
static __forceinline void EngineStore(ID3D12Device* const& self, const void* const& d, void** const& pp, Ser& s, std::vector<uint8_t>& rec, Key& id, const HRESULT& hr, const bool& ok) {
    if (hr == S_OK && d && pp && *pp) {
        NoteCreate(self);
        if (ok) RecordPso(s, std::move(rec), id);
        else CountSkip(s);
    }
}

// ---- device hooks --------------------------------------------------------------------------------------------------------
// One engine PSO create (graphics 1 / compute 2 / stream 3). The desc is serialized BEFORE the call: with PJH on, a
// prewarmed PSO for the same desc (same device method, same shaders, the engine's root signature) is handed back instead
// of a second compile, as a fresh reference of the requested interface; otherwise the engine's own call runs unchanged.
// Before the boot gate (the boot PSO list) every create is timed, and with PL = 1 it is first loaded from the pipeline
// library (the engine's own desc; the runtime refuses a desc that differs from the stored one) or stored after the call.
template <class Call>
HRESULT TimedInPlay(Call& call) {  // two clock reads for a create that takes 50 us at the least
    const int64_t t0 = Qpc();
    const HRESULT hr = call();
    const uint64_t dt = (uint64_t)(Qpc() - t0);
    g_playN.fetch_add(1, std::memory_order_relaxed);
    g_playTicks.fetch_add(dt, std::memory_order_relaxed);
    if ((double)dt * g_qpcMs >= kSlowCreateMs) g_playSlow.fetch_add(1, std::memory_order_relaxed);
    for (uint64_t m = g_playMax.load(std::memory_order_relaxed); dt > m && !g_playMax.compare_exchange_weak(m, dt);) {
    }
    return hr;
}
template <class Call>
HRESULT EngineCreate(int kind, ID3D12Device* self, const void* d, REFIID riid, void** pp, Call call) {
    Ser s;
    std::vector<uint8_t> rec;
    Key id;
    const bool boot = !g_bootDone.load(std::memory_order_acquire);
    const bool plOn = boot && g_cfg.pl == 1;
    const bool ok = d && (g_cfg.mode || plOn) && Prepare(kind, d, s, rec, id);
    if (boot) {
        const int64_t t0 = Qpc();
        bool loaded = false;
        HRESULT hr = E_FAIL;
        EngineBootLoad(kind, self, d, id, riid, pp, plOn, ok, loaded);
        if (loaded) hr = S_OK;
        else hr = call();
        BootNote(t0, Qpc());
        EngineBootStore(kind, self, d, pp, s, rec, id, hr, plOn, ok, loaded);
        return hr;
    }
    if (!g_cfg.mode) return TimedInPlay(call);  // PL only: after the gate every create is the engine's own, untouched
    if (ok && pp && g_pjhSwitch && (self == g_gameDev || self == g_gameDev2)) {
        if (IUnknown* k = TakeKept(id)) {
            void* out = nullptr;
            const HRESULT q = k->QueryInterface(riid, &out);
            k->Release();
            if (SUCCEEDED(q) && out) {
                *pp = out;
                NoteCreate(self);
                g_handed.fetch_add(1, std::memory_order_relaxed);
                return S_OK;
            }
        } else {
            g_handMiss.fetch_add(1, std::memory_order_relaxed);
        }
    }
    const HRESULT hr = TimedInPlay(call);
    EngineStore(self, d, pp, s, rec, id, hr, ok);
    return hr;
}
template <int S>
HRESULT STDMETHODCALLTYPE HkGfx(ID3D12Device* self, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* d, REFIID riid, void** pp) {
    if (t_depth) return g_set[S].gfx(self, d, riid, pp);
    Depth g;
    return EngineCreate(1, self, d, riid, pp, [&]() { return g_set[S].gfx(self, d, riid, pp); });
}
template <int S>
HRESULT STDMETHODCALLTYPE HkCs(ID3D12Device* self, const D3D12_COMPUTE_PIPELINE_STATE_DESC* d, REFIID riid, void** pp) {
    if (t_depth) return g_set[S].cs(self, d, riid, pp);
    Depth g;
    return EngineCreate(2, self, d, riid, pp, [&]() { return g_set[S].cs(self, d, riid, pp); });
}
template <int S>
HRESULT STDMETHODCALLTYPE HkStream(ID3D12Device* self, const D3D12_PIPELINE_STATE_STREAM_DESC* d, REFIID riid, void** pp) {
    if (t_depth) return g_set[S].stream(self, d, riid, pp);
    Depth g;
    return EngineCreate(3, self, d, riid, pp, [&]() { return g_set[S].stream(self, d, riid, pp); });
}
template <int S>
HRESULT STDMETHODCALLTYPE HkRs(ID3D12Device* self, UINT node, const void* blob, SIZE_T len, REFIID riid, void** pp) {
    if (t_depth) return g_set[S].rs(self, node, blob, len, riid, pp);
    Depth g;
    const HRESULT hr = g_set[S].rs(self, node, blob, len, riid, pp);
    if (SUCCEEDED(hr) && pp && *pp) OnRootSig(blob, len, node, *pp);
    return hr;
}

bool Patch(void** slot, void* hook, void** orig) {
    codepatch::PageUnlock page(slot, sizeof(void*), PAGE_READWRITE);
    if (!page) return false;
    *orig = *slot;  // published before the slot so the hook never sees a null original
    MemoryBarrier();
    InterlockedExchangePointer(slot, hook);
    page.Close();
    return true;
}
template <int S>
void PatchSet(void** vt, bool has2) {
    Set& s = g_set[S];
    s.vt = vt;
    Patch(&vt[kSlotCreateGraphics], (void*)&HkGfx<S>, (void**)&s.gfx);
    Patch(&vt[kSlotCreateCompute], (void*)&HkCs<S>, (void**)&s.cs);
    Patch(&vt[kSlotCreateRootSignature], (void*)&HkRs<S>, (void**)&s.rs);
    if (has2) Patch(&vt[kSlotCreatePipelineState], (void*)&HkStream<S>, (void**)&s.stream);
}
void HookVt(IUnknown* obj) {
    void** vt = *reinterpret_cast<void***>(obj);
    AcquireSRWLockExclusive(&g_installLock);
    bool known = false;
    for (LONG i = 0; i < g_setN; ++i) known |= g_set[i].vt == vt;
    if (!known && g_setN < kMaxSets) {
        const bool has2 = d3dpso::SameVt(obj, kIID_Device2, vt);
        d3dpso::WithSet<kMaxSets>(g_setN, [&](auto S) { PatchSet<S>(vt, has2); });
        InterlockedIncrement(&g_setN);
        LOG("hooked device vtable %p: CreateGraphics/ComputePipelineState, CreateRootSignature%s", (void*)vt,
            has2 ? ", CreatePipelineState (stream)" : "");
    }
    ReleaseSRWLockExclusive(&g_installLock);
}
void OnDeviceImpl(void* obj) {
    d3dpso::ForEachDeviceVt(static_cast<IUnknown*>(obj), [](IUnknown* d) { HookVt(d); });
}
const Set* SetOf(void* obj) {
    void** vt = *static_cast<void***>(obj);
    for (LONG i = 0; i < g_setN; ++i)
        if (g_set[i].vt == vt) return &g_set[i];
    return nullptr;
}

}  // namespace detail
using namespace detail;

// ---- API ---------------------------------------------------------------------------------------------------------------------
bool Wanted(const wchar_t* iniPath, bool wine) {
    // PJH alone never turns PJ on (#159687): with PJH = 1 the shipped default, PJ = 0 must still mean off.
    // v2.0.16: PL = 1 ships on, but stays off on Proton/Wine (Start below), so there it does not ask for the device hooks.
    if (!iniPath) return false;
    if (patchdef::PatchIniInt(L"PJ", 1, iniPath) != 0) return true;
    const int pl = (int)patchdef::PatchIniInt(L"PL", 1, iniPath);
    return wine ? pl == 2 : pl != 0;
}

void Start(const StartInfo& info) {
    g_log = info.log;
    const wchar_t* ini = info.iniPath ? info.iniPath : L"";
    int mode = (int)patchdef::PatchIniInt(L"PJ", 1, ini);
    if (mode < 0 || mode > 2) mode = 0;
    int pjh = (int)patchdef::PatchIniInt(L"PJH", 1, ini);
    if (pjh < 0 || pjh > 2) pjh = 0;
    // #159687: PJ decides. The hand-over hands over prewarmed PSOs, so it applies only on top of PJ = 1 (journal + prewarm);
    // PJ = 0 (off) or 2 (journal only) turns it off. It used to force PJ = 1, so with PJH = 1 shipped PJ = 0 did nothing.
    if (mode != 1) pjh = 0;
    g_cfg.mode = mode;
    g_cfg.handover = pjh;
    g_pjhSwitch = pjh == 1 ? 1u : 0u;
    int pl = (int)patchdef::PatchIniInt(L"PL", 1, ini);  // v2.0.16: on by default
    if (pl < 0 || pl > 2) pl = 0;
    const char* plWhy = nullptr;  // PL = 1 refused: another hook below would see different creates, or not Windows
    if (pl == 1) {
        if (info.wine) plWhy = "Proton/Wine (vkd3d-proton keeps its own pipeline cache)";  // v2.0.16: fully off, below
        else
            plWhy = psocfg::Read(ini).PlConflict(info.shaderSwap, diag::PsoMap());  // psocfg.h: the same keys pso_client tracks from (lists differ, B1)
        // v2.0.16 (PL = 1 shipped): on Proton/Wine PL stays fully off as before (no timing hooks, no file); elsewhere a
        // refused PL = 1 keeps the boot-list timing line (2)
        if (plWhy) pl = info.wine ? 0 : 2;
    }
    g_cfg.pl = pl;
    if (pl == 0 && plWhy && mode) LOG("PL = 1 off: %s", plWhy);
    int plMb = (int)patchdef::PatchIniInt(L"PL_MaxMB", 1024, ini);
    plMb = plMb < 16 ? 16 : plMb > 4000 ? 4000 : plMb;
    g_cfg.plMaxBytes = (uint64_t)plMb << 20;
    if (!mode && !pl) return;
    int keep = (int)patchdef::PatchIniInt(L"PJ_KeepMax", 4096, ini);
    g_cfg.keepMax = (uint32_t)(keep < 0 ? 0 : keep > 16384 ? 16384 : keep);
    g_cfg.keepOverUpdate = patchdef::PatchIniInt(L"PJ_KeepOverUpdate", 1, ini) == 1;
    int mb = (int)patchdef::PatchIniInt(L"PJ_MaxMB", 64, ini);
    mb = mb < 4 ? 4 : mb > 512 ? 512 : mb;
    g_cfg.maxBytes = (uint64_t)mb << 20;
    int q = (int)patchdef::PatchIniInt(L"PJ_QuietMs", 3000, ini);
    if (info.quietMs >= 0) q = info.quietMs;
    g_cfg.quietMs = q < 0 ? 0 : q > 60000 ? 60000 : q;
    g_cfg.gate.quietMs = g_cfg.quietMs;
    if (info.bootMin >= 0) g_cfg.gate.minCreates = (uint64_t)info.bootMin;
    if (info.bootLongQuietMs >= 0) g_cfg.gate.longQuietMs = info.bootLongQuietMs;
    g_cfg.base = info.base;
    g_cfg.known = info.knownBuild;
    g_cfg.wine = info.wine;
    if (info.folder) {
        g_cfg.folder = info.folder;
    } else {
        std::wstring f = ini;
        const size_t sep = f.find_last_of(L"\\/");
        g_cfg.folder = (sep == std::wstring::npos ? std::wstring(L".") : f.substr(0, sep)) + L"\\Nioh3EngineFix_pj";
    }
    LARGE_INTEGER fq;
    QueryPerformanceFrequency(&fq);
    g_qpcMs = 1000.0 / (double)fq.QuadPart;
    {  // process start on the QPC scale (the boot line reports seconds after process start)
        FILETIME c{}, e{}, k{}, u{}, now{};
        GetSystemTimePreciseAsFileTime(&now);
        const int64_t qNow = Qpc();
        int64_t ago = 0;
        if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) {
            const int64_t n100 = ((int64_t)now.dwHighDateTime << 32 | now.dwLowDateTime) - ((int64_t)c.dwHighDateTime << 32 | c.dwLowDateTime);
            if (n100 > 0 && n100 < 36000000000ll) ago = (int64_t)((double)n100 / 10000.0 / g_qpcMs);
        }
        g_qpcStart = qNow - ago;
    }
    if (mode) {
        g_qEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        g_loadedEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        g_migDoneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE w = CreateThread(nullptr, 0, WriterMain, nullptr, 0, nullptr);
        HANDLE p = CreateThread(nullptr, 0, PrewarmMain, nullptr, 0, nullptr);
        if (w) CloseHandle(w);
        if (p) CloseHandle(p);
        LOG("PJ = %d (%s), journal folder %ls, max %d MB / %u PSOs, quiet %d ms, title gate %s; PJH = %d (%s, keep <= %u)", mode,
            mode == 1 ? "journal + title-screen prewarm" : "journal only", g_cfg.folder.c_str(), mb, kMaxRecords, g_cfg.quietMs,
            g_cfg.known && g_cfg.base ? "G+58Ah" : gamerva::IsDlc2() && g_cfg.base ? "G+58Ah once the device exists (by pattern)" : "off (quiet time only)", pjh,
            pjh == 1 ? "hand-over ON" : pjh == 2 ? "installed, switch OFF" : "off", g_cfg.keepMax);
    } else {
        HANDLE g = CreateThread(nullptr, 0, GateMain, nullptr, 0, nullptr);
        if (g) CloseHandle(g);
    }
    if (pl)
        LOG("PL = %d (%s), folder %ls, max %d MB, boot gate = the game's boot list returned (fallback quiet %d ms after >= %llu "
            "creates) + %s", pl,
            pl == 1 ? "boot pipeline library" : plWhy ? plWhy : "installed + off: boot-list timing only", g_cfg.folder.c_str(), plMb,
            g_cfg.quietMs, (unsigned long long)g_cfg.gate.minCreates, g_cfg.known && g_cfg.base ? "G+58Ah clear" : gamerva::IsDlc2() && g_cfg.base ? "G+58Ah clear once the device exists (by pattern)" : "no title check");
}

void OnDevice(void* device) {
    if ((!g_cfg.mode && !g_cfg.pl) || !device) return;
    int64_t z = 0;
    g_devQpc.compare_exchange_strong(z, Qpc());
    __try {
        OnDeviceImpl(device);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LOG("exception 0x%08lX while hooking a device - this device is not journaled", GetExceptionCode());
        return;
    }
    BootListInstall();  // first device: the game queues its boot list later (synchronously here: the hook must be first)
    // PL: the first device reported gets the library (opened on its own thread: the engine's thread is not held)
    if (g_cfg.pl && !g_plInit.exchange(true)) {
        void* dev = nullptr;
        if (FAILED(static_cast<IUnknown*>(device)->QueryInterface(kIID_Device, &dev)) || !dev) return;
        HANDLE t = CreateThread(nullptr, 0, PlInitMain, dev, 0, nullptr);
        if (t) CloseHandle(t);
        else static_cast<IUnknown*>(dev)->Release();
    }
}

void GetStats(Stats& o) {
    o = Stats{};
    o.mode = g_cfg.mode;
    o.hooked = g_setN > 0;
    o.fileRecs = g_fileRecs;
    o.newRecs = g_newRecs;
    o.shaders = g_shaders;
    o.rootSigs = g_rootSigs;
    o.fileBytes = g_fileBytes;
    o.seen = g_seen;
    o.skipped = g_skipped;
    o.dropped = g_dropped;
    o.prewarmState = g_pwState;
    o.pwCandidates = g_pwCand;
    o.pwAlready = g_pwAlready;
    o.pwOk = g_pwOk;
    o.pwFailed = g_pwFailed;
    o.pwMissing = g_pwMissing;
    o.pwMs = g_pwMs;
    o.pwMaxMs = g_pwMaxMs;
    o.bootDone = g_bootDone;
    o.bootCreates = g_bootCreates;
    o.playN = g_playN;
    o.playSlow = g_playSlow;
    o.playMs = (double)g_playTicks * g_qpcMs;
    o.playMaxMs = (double)g_playMax * g_qpcMs;
    o.handover = g_cfg.handover;
    o.handed = g_handed;
    o.handMiss = g_handMiss;
    o.kept = g_keptN;
    o.keepRefused = g_keepRefused;
    o.pl = g_cfg.pl;
    o.plPhase = g_plPhase;
    o.plFromFile = g_pl.fromFile;
    o.plRebuilt = g_pl.rebuilt;
    o.plFileEntries = g_pl.fileEntries;
    o.plLoaded = g_plLoaded;
    o.plMiss = g_plMiss;
    o.plStored = g_plStored;
    o.plEarly = g_plEarly;
    o.plErrors = g_plLoadErr + g_plStoreErr;
    o.plDone = g_plDone != 0;
    o.bootN = g_bN;
    o.bootThreads = g_bThreads;
    o.gateReason = g_gateReason;
    o.gateSec = g_gateQpc ? (double)(g_gateQpc - g_qpcStart) * g_qpcMs / 1000.0 : 0.0;
    o.listHooked = g_blHooked;
    o.listPhase = g_blPhase;
    o.listCreates = g_blCreates;
    o.migRecs = g_migRecs;
    o.migShaders = g_migShaders;
    o.pwBoot = g_pwBoot;
}

bool WaitPlDoneForTest(unsigned long ms) {
    const ULONGLONG until = GetTickCount64() + ms;
    while (GetTickCount64() < until) {
        if (g_plDone) return true;
        Sleep(10);
    }
    return false;
}
bool WaitPlReadyForTest(unsigned long ms) {
    const ULONGLONG until = GetTickCount64() + ms;
    while (GetTickCount64() < until) {
        if (g_plPhase != 0) return true;
        Sleep(5);
    }
    return false;
}

bool BootListHookForTest(void** slot) { return BootListInstallAt(slot); }

volatile uint32_t* HandoverSwitch() { return g_cfg.mode && g_cfg.handover ? &g_pjhSwitch : nullptr; }

bool WaitBootForTest(unsigned long ms) {
    const ULONGLONG until = GetTickCount64() + ms;
    for (;;) {  // 0 = as it is now
        if (g_bootDone) return true;
        if (GetTickCount64() >= until) return false;
        Sleep(10);
    }
}

// How long the game waited for pipelines after the boot list. One handed over ready (PJH) is not among them.
static void PlayText(const Stats& s, char* buf, size_t n) {
    const size_t u = strlen(buf);
    if (s.playN && u + 1 < n)
        snprintf(buf + u, n - u, " | built in play %llu: %.0f ms, max %.1f, %llu of %.0f ms or more", (unsigned long long)s.playN, s.playMs,
                 s.playMaxMs, (unsigned long long)s.playSlow, kSlowCreateMs);
}

const char* StatusLine(char* buf, size_t n) {
    if (!buf || !n) return "";
    buf[0] = 0;
    Stats s;
    GetStats(s);
    if (!s.mode) {
        if (s.pl)
            snprintf(buf, n, "PL %d: boot creates %llu on %u thread(s), library %s, loaded %llu, not in it %llu, stored %llu, early %llu, errors %llu",
                     s.pl, (unsigned long long)s.bootN, s.bootThreads,
                     s.plPhase == 1 ? "open" : s.plPhase == 2 ? "closed" : s.plPhase < 0 ? "off" : "opening", (unsigned long long)s.plLoaded,
                     (unsigned long long)s.plMiss, (unsigned long long)s.plStored, (unsigned long long)s.plEarly,
                     (unsigned long long)s.plErrors);
        PlayText(s, buf, n);
        return buf;
    }
    const char* st = s.mode == 2 ? "off (PJ = 2)" : s.prewarmState == 0 ? "waiting for the title" : s.prewarmState == 1 ? "running" : "done";
    snprintf(buf, n,
             "journal %u PSOs (+%u new), %u shaders, %u root sigs, %.1f MB; engine creates %llu (boot %llu%s, game list %llu), gate %s "
             "+%.1f s, migrated out %u PSOs / %u shaders; not journaled %llu (rs %u, unsupported %u, fault %u) + dropped %llu | "
             "prewarm %s: %u/%u created, %u already (%u boot), %u refused, %u missing, %.0f ms (max %.1f)",
             s.fileRecs, s.newRecs, s.shaders, s.rootSigs, (double)s.fileBytes / 1048576.0, (unsigned long long)s.seen,
             (unsigned long long)s.bootCreates, s.bootDone ? "" : ", still running", (unsigned long long)s.listCreates,
             s.gateReason == gate::kListDone || s.gateReason == gate::kListDoneTitleTimeout ? "game list" : s.gateReason ? "fallback" : "-",
             s.gateSec, s.migRecs, s.migShaders, (unsigned long long)s.skipped, g_skipWhy[1], g_skipWhy[2], g_skipWhy[0] + g_skipWhy[3],
             (unsigned long long)s.dropped, st, s.pwOk, s.pwCandidates, s.pwAlready, s.pwBoot, s.pwFailed, s.pwMissing, s.pwMs, s.pwMaxMs);
    if (s.handover) {
        const size_t u = strlen(buf);
        if (u + 1 < n)
            snprintf(buf + u, n - u, " | PJH %s: handed %llu, runtime creates without one %llu, waiting %llu, not kept %llu",
                     g_pjhSwitch ? "on" : "off", (unsigned long long)s.handed, (unsigned long long)s.handMiss,
                     (unsigned long long)s.kept, (unsigned long long)s.keepRefused);
    }
    PlayText(s, buf, n);
    return buf;
}

void LogLine() {
    if (!g_log || (!g_cfg.mode && !g_playN)) return;  // PL logs its own boot lines (one at the gate)
    char b[1100];
    g_log("stats/s PJ: %s", StatusLine(b, sizeof b));
}

bool WaitIdleForTest(unsigned long ms) {
    const ULONGLONG until = GetTickCount64() + ms;
    while (GetTickCount64() < until) {
        if (g_loaded && g_enq.load() == g_done.load()) return true;
        Sleep(10);
    }
    return false;
}
bool WaitPrewarmForTest(unsigned long ms) {
    const ULONGLONG until = GetTickCount64() + ms;
    while (GetTickCount64() < until) {
        if (g_pwState == 2) return true;
        Sleep(10);
    }
    return false;
}

}  // namespace pj
