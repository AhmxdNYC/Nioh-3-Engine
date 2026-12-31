// cbvupload.cpp - CBU: CBS streaming CB copy (F3), CBN no-op upload skip (F1), CBT CBV table reuse (F4), CbvStats,
// CbvRecord. See cbvupload.h and notes\renderer\cbv-upload.md.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "../shared/gamerva.h"
#include <tlhelp32.h>
#include "../shared/codepatch.h"
#include "../shared/codehash_calc.h"
#include <emmintrin.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "cbvupload.h"
#include "cbvstage.h"
#include "srt_driver_check.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace cbvupload {
namespace {

// ---- v2.02 sites (patches.json group CBU) ----
constexpr uint32_t kTblSite = 0x118E19;   // SynFlushCbvTables: call SynUploadCbvTable 118E28
constexpr uint32_t kUpload = 0x118E28;
constexpr uint32_t kGfxCopy = 0x118F4D;   // SynUploadCbvTable: call Memcpy B94250 (ring <- shadow, declared size)
constexpr uint32_t kCsCopy = 0x495AF2;    // CmdListUploadComputeCbvTable 4959EC: same call
constexpr uint32_t kMemcpy = 0xB94250;
using codehash::Region;
// whole functions whose behaviour the wrapper depends on (call sites included, checked before any write; both v2.02 and DLC2)
constexpr Region kFlushFn = {0x118DA8, 0x80, 0xEDA9C1E1, {0x72}};  // SynFlushCbvTables (v2.02 118DA8, DLC2 118528)
constexpr Region kUploadFnV202 = {0x118E28, 0x297, 0xDF86F462, {0x1C, 0xC1, 0xDF, 0xEB, 0xF3, 0x126, 0x1AE, 0x1CE, 0x1DA, 0x1E2, 0x204, 0x27F}};  // SynUploadCbvTable
// the same on DLC2 (1185B0; inlines desc-ring alloc + submit/wait)
constexpr Region kUploadFnDlc2 = {0x118E28, 0x685, 0xE5BC12CD, {0x17, 0xD9, 0x11F, 0x12A, 0x141, 0x171, 0x17C, 0x193, 0x1F4,
                                                                0x28F, 0x3FE, 0x409, 0x420, 0x44B, 0x456, 0x46D, 0x4C8, 0x66D}};
// CmdListUploadComputeCbvTable (v2.02 4959EC, DLC2 65445C)
constexpr Region kCsFn = {0x4959EC, 0x26D, 0x7DC7677B, {0x1F, 0xAB, 0xC9, 0xD5, 0xDD, 0x107, 0x18C, 0x1AC, 0x1B8, 0x1C0, 0x1E3, 0x24E}};
constexpr Region kDescFn = {0x1192B0, 0xB4, 0x2542B674};         // ShaderVisibleDescRingAlloc (v2.02 1192B0 / DLC2 118E20; identical bytes)

// ---- SynCtx layout (S, notes\renderer\01b-replay-handlers.md 0.1, 06-resources.md 1.3) ----
constexpr size_t kList = 0x580;       // open ID3D12GraphicsCommandList*
constexpr size_t kTag = 0x6D0;        // u64 fence value the open list signals (ring tag)
constexpr size_t kStagInc = 0x938;    // u32 CPU staging descriptor increment
constexpr size_t kStagBase = 0x940;   // u64 CPU staging heap start (CBV slot stage*14+slot)
constexpr size_t kRing = 0x980;       // DescRing: +30h u64 stamps*, +38h base, +3Ch cap, +40h max request, +44h cursor, +4Ch wraps
constexpr size_t kRingInc = 0x998;    // = kRing + 18h
constexpr size_t kRingGpu = 0x9A8;    // = kRing + 28h
constexpr size_t kMask = 0xB70;       // u32[8] CbvDirtyMask
constexpr size_t kTblN = 0xB90;       // u32[8] CBV table size last copied
constexpr size_t kShadow = 0xBB0;     // u8*[8*14] CPU shadow per slot
constexpr size_t kSizes = 0xF30;      // u32[8*14] size of the last upload per slot
constexpr int kStages = 7, kSlots = 14, kIdx = kStages * kSlots;

template <class T>
inline T& At(uint8_t* c, size_t off) {
    return *reinterpret_cast<T*>(c + off);
}

using UploadFn = void (*)(uint8_t* c, int* rootIdx, int stage, uint8_t* layout, uint64_t* fenceCache);

void (*g_log)(const char*, ...) = nullptr;
UploadFn g_orig = nullptr;
volatile uint32_t g_cbs = 0, g_cbn = 0, g_cbt = 0, g_stats = 0;
volatile uint32_t g_cbsFence = 1;  // [Tuning] CBS_Fence (live): 0 = no sfence (the driver's next serialising instruction drains, as for the stock memcpy)
bool g_instCbs = false, g_instTbl = false, g_instCbn = false, g_instCbt = false;
int g_statsSec = 10;

struct Rec {  // last upload of one slot
    uint8_t* bytes = nullptr;
    uint32_t cap = 0, size = 0;
    uint64_t epoch = 0, tag = 0, list = 0, stag = 0;
    uint32_t miss = 0, rest = 0;  // CBN: uploads in a row that repeated nothing; uploads still to go without looking
};
// A slot whose bytes are new nearly every time (an object's own matrices) costs a compare and a copy per draw for nothing. After
// kMisses uploads without a repeat it is uploaded as in the stock game for kRest uploads, then a few are looked at again.
constexpr uint32_t kMisses = 32, kRest = 64, kLookAgain = 4;
struct Tbl {  // last CBV table copy of one stage
    uint64_t epoch = 0, tag = 0, list = 0, stag = 0, handle = 0;
    uint32_t n = 0;
    int root = 0;
};
struct Counts {
    uint64_t calls = 0, uploads = 0, bytes = 0, noopAny = 0, noopSame = 0, noopSameBytes = 0, skipped = 0, skippedBytes = 0, tblCand = 0, tblHit = 0,
             cuts = 0, cutRedo = 0, rested = 0;
};
struct Ctx {
    uint8_t* c = nullptr;
    uint64_t epoch = 1;  // records / tables from an older epoch are invalid
    bool tracking = false;
    Rec rec[kIdx];
    Tbl tbl[kStages];
    Counts n;
};
constexpr int kMaxCtx = 8;
Ctx* volatile g_ctx[kMaxCtx] = {};
SRWLOCK g_ctxLock = SRWLOCK_INIT;
volatile LONG64 g_copies = 0, g_copyBytes = 0;  // CBS copies (any thread)

Ctx* Find(uint8_t* c) {
    for (int i = 0; i < kMaxCtx; ++i) {
        Ctx* x = g_ctx[i];
        if (!x) break;
        if (x->c == c) return x;
    }
    AcquireSRWLockExclusive(&g_ctxLock);
    Ctx* r = nullptr;
    for (int i = 0; i < kMaxCtx; ++i) {
        Ctx* x = g_ctx[i];
        if (x && x->c == c) { r = x; break; }
        if (!x) {
            x = new (std::nothrow) Ctx;
            if (x) {
                x->c = c;
                MemoryBarrier();
                g_ctx[i] = x;
            }
            r = x;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_ctxLock);
    return r;
}

// ---- CbvRecord ----
// file: "CBUTRACE" u32 version 1, then per call: u32 'CALL', u32 stage, u32 mask, u32 count, u32 n, u32 rootIdx,
// u64 ctx, u64 tag, u64 list, count x {u32 size, u32 slot}, then for each entry whose slot bit is in mask: size bytes.
int g_recWant = 0, g_recDelay = 60;
volatile LONG g_recState = 0;  // 0 off / waiting, 1 recording, 2 writing / done
ULONGLONG g_recStart = 0;
uint8_t* g_recBuf = nullptr;
size_t g_recCap = 0, g_recLen = 0;
int g_recCalls = 0;
wchar_t g_recPath[MAX_PATH] = {};

DWORD WINAPI RecWriter(LPVOID) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, g_recPath, L"wb") == 0 && f) {
        fwrite(g_recBuf, 1, g_recLen, f);
        fclose(f);
        if (g_log) g_log("CBU: CbvRecord wrote %d calls (%.1f MB) to the trace file", g_recCalls, g_recLen / 1048576.0);
    } else if (g_log) {
        g_log("CBU: CbvRecord could not write the trace file");
    }
    return 0;
}

void RecPut(const void* p, size_t n) {
    if (g_recLen + n > g_recCap) return;
    memcpy(g_recBuf + g_recLen, p, n);
    g_recLen += n;
}

void Record(uint8_t* c, int* rootIdx, int stage, uint8_t* layout) {
    if (g_recState == 0) {
        if (!g_recStart) g_recStart = GetTickCount64();
        if (GetTickCount64() - g_recStart < (ULONGLONG)g_recDelay * 1000) return;
        g_recState = 1;
        if (g_log) g_log("CBU: CbvRecord started (%d calls)", g_recWant);
    }
    if (g_recState != 1) return;
    const uint32_t mask = At<uint32_t>(c, kMask + stage * 4), count = At<uint32_t>(layout, 0x40), n = At<uint32_t>(layout, 0x44);
    const uint32_t* ent = At<uint32_t*>(layout, 0x38);
    size_t need = 9 * 4 + 3 * 8 + count * 8;
    for (uint32_t i = 0; i < count; ++i)
        if (mask >> (ent[2 * i + 1] & 31) & 1) need += ent[2 * i];
    if (g_recLen + need > g_recCap) {
        g_recWant = g_recCalls;  // full: stop here
    } else {
        const uint32_t h[6] = {0x4C4C4143u, (uint32_t)stage, mask, count, n, (uint32_t)*rootIdx};
        RecPut(h, sizeof h);
        const uint64_t q[3] = {(uint64_t)(uintptr_t)c, At<uint64_t>(c, kTag), At<uint64_t>(c, kList)};
        RecPut(q, sizeof q);
        RecPut(ent, count * 8);
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t slot = ent[2 * i + 1];
            if (mask >> (slot & 31) & 1) RecPut(At<uint8_t*>(c, kShadow + (stage * kSlots + slot) * 8), ent[2 * i]);
        }
        ++g_recCalls;
    }
    if (g_recCalls >= g_recWant) {
        g_recState = 2;
        if (HANDLE t = CreateThread(nullptr, 0, RecWriter, nullptr, 0, nullptr)) CloseHandle(t);
    }
}

bool Store(Rec& r, const uint8_t* src, uint32_t size) {
    if (r.cap < size) {
        const uint32_t cap = (size + 255) & ~255u;
        uint8_t* p = static_cast<uint8_t*>(realloc(r.bytes, cap));
        if (!p) return false;
        r.bytes = p;
        r.cap = cap;
    }
    memcpy(r.bytes, src, size);
    r.size = size;
    return true;
}

}  // namespace
}  // namespace cbvupload

using namespace cbvupload;

namespace {
thread_local bool t_fence = false;  // CbuStreamCopy streamed since the last sfence (graphics site: CbuTableCall fences)

// F3: forward non-temporal copy. dst is a ring block (256-aligned in practice); src is the shadow (any alignment).
// Only [dst, dst + n) is written. No fence here: tests/cbs_bench.cpp on the RX 9070 measured an sfence after every copy at
// ~+400 ns per upload (it waits for the write-combining buffers to reach the BAR); the graphics site fences once per table
// (CbuTableCall, after SynUploadCbvTable returns: before the table can be used by a closed / submitted list), the compute
// site after each copy (CbuStreamCopyCs). A ring-full cut inside SynUploadCbvTable submits through the driver
// (ExecuteCommandLists: serialising), the same ordering the original's regular write-combined memcpy stores rely on.
inline bool StreamBody(void* dst, const void* src, size_t n) {
    if (!g_cbs || ((uintptr_t)dst & 15) != 0) return false;
    uint8_t* d = static_cast<uint8_t*>(dst);
    const uint8_t* s = static_cast<const uint8_t*>(src);
    size_t left = n;
    while (((uintptr_t)d & 63) && left >= 16) {  // up to the first full line
        _mm_stream_si128((__m128i*)d, _mm_loadu_si128((const __m128i*)s));
        d += 16, s += 16, left -= 16;
    }
    while (left >= 64) {  // whole lines, in order: one full write-combining buffer each
        const __m128i a = _mm_loadu_si128((const __m128i*)s), b = _mm_loadu_si128((const __m128i*)(s + 16));
        const __m128i e = _mm_loadu_si128((const __m128i*)(s + 32)), f = _mm_loadu_si128((const __m128i*)(s + 48));
        _mm_stream_si128((__m128i*)d, a);
        _mm_stream_si128((__m128i*)(d + 16), b);
        _mm_stream_si128((__m128i*)(d + 32), e);
        _mm_stream_si128((__m128i*)(d + 48), f);
        d += 64, s += 64, left -= 64;
    }
    while (left >= 16) {
        _mm_stream_si128((__m128i*)d, _mm_loadu_si128((const __m128i*)s));
        d += 16, s += 16, left -= 16;
    }
    for (; left; --left) *d++ = *s++;  // cbuffer sizes are multiples of 16: never in practice
    if (g_stats) {
        InterlockedIncrement64(&g_copies);
        InterlockedAdd64(&g_copyBytes, (LONG64)n);
    }
    return true;
}

inline void CallOrig(uint8_t* c, int* rootIdx, int stage, uint8_t* layout, uint64_t* fenceCache) {
    g_orig(c, rootIdx, stage, layout, fenceCache);
    if (t_fence) {
        if (g_cbsFence) _mm_sfence();
        t_fence = false;
    }
}
}  // namespace

extern "C" void* CbuStreamCopy(void* dst, const void* src, size_t n) {
    if (!StreamBody(dst, src, n)) memcpy(dst, src, n);
    else t_fence = true;
    cbvstage::NoteWrite(dst, n);  // CBF: ranges written into the staging ring (no-op otherwise)
    return dst;
}
extern "C" void* CbuStreamCopyCs(void* dst, const void* src, size_t n) {
    if (!StreamBody(dst, src, n)) memcpy(dst, src, n);
    else if (g_cbsFence) _mm_sfence();
    cbvstage::NoteWrite(dst, n);
    return dst;
}

// F1 / F4 / stats / record: replaces the call SynFlushCbvTables -> SynUploadCbvTable (118E19).
extern "C" void CbuTableCall(uint8_t* c, int* rootIdx, int stage, uint8_t* layout, uint64_t* fenceCache) {
    if (g_recWant > 0 && g_recState != 2) Record(c, rootIdx, stage, layout);
    cbvstage::OnTable(c);  // CBF: learns the list, creates the rings, swaps / restores the ring bases (no-op unless installed)
    const uint32_t cbn = g_cbn, cbt = g_cbt, st = g_stats;
    Ctx* x = (cbn || cbt || st) && stage >= 0 && stage < kStages ? Find(c) : nullptr;
    if (!x) {
        // tracking off: forget everything seen so far (the next tracked call starts a new epoch)
        for (int i = 0; i < kMaxCtx; ++i) {
            Ctx* z = g_ctx[i];
            if (!z) break;
            if (z->c == c) z->tracking = false;
        }
        CallOrig(c, rootIdx, stage, layout, fenceCache);
        return;
    }
    if (!x->tracking) {
        ++x->epoch;
        x->tracking = true;
    }
    Counts& k = x->n;
    ++k.calls;
    const uint64_t tag = At<uint64_t>(c, kTag), list = At<uint64_t>(c, kList), stag = At<uint64_t>(c, kStagBase);
    uint32_t* maskp = &At<uint32_t>(c, kMask + stage * 4);
    const uint32_t mask0 = *maskp, count = At<uint32_t>(layout, 0x40), n = At<uint32_t>(layout, 0x44);
    const uint32_t* ent = At<uint32_t*>(layout, 0x38);
    uint32_t mask = mask0, maskWould = mask0;  // maskWould: as if CBN were on (CBT candidates in the census)
    uint32_t resting = 0;                      // slots uploaded without looking (Rec::rest); the census looks at every one
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t size = ent[2 * i], slot = ent[2 * i + 1];
        if (!(mask0 >> (slot & 31) & 1) || slot >= (uint32_t)kSlots) continue;
        const int idx = stage * kSlots + (int)slot;
        Rec& r = x->rec[idx];
        ++k.uploads;
        k.bytes += size;
        if (st) r.rest = 0;
        if (r.rest) {
            --r.rest;
            ++k.rested;
            r.epoch = 0;  // what it remembers is no longer its last upload
            resting |= 1u << slot;
            continue;
        }
        if (++r.miss >= kMisses && !st) {
            r.miss = kMisses - kLookAgain;
            r.rest = kRest;
        }
        const uint8_t* sh = At<uint8_t*>(c, kShadow + idx * 8);
        const bool eq = r.epoch == x->epoch && r.size == size && sh && memcmp(r.bytes, sh, size) == 0;
        if (!eq) continue;
        ++k.noopAny;
        if (r.tag != tag || r.list != list || r.stag != stag || At<uint32_t>(c, kSizes + idx * 4) != size) continue;
        ++k.noopSame;
        r.miss = r.rest = 0;
        k.noopSameBytes += size;
        maskWould &= ~(1u << (slot & 31));
        if (cbn) {
            mask &= ~(1u << (slot & 31));
            ++k.skipped;
            k.skippedBytes += size;
        }
    }
    // F4: nothing to upload any more -> reuse the stage's last table copy (same list, same content)
    Tbl& t = x->tbl[stage];
    const int root = *rootIdx;
    if ((maskWould & 0x7FFFFFFFu) == 0 && n && t.epoch == x->epoch && t.tag == tag && t.list == list && t.stag == stag && t.n == n &&
        t.root == root) {
        ++k.tblCand;
        if (cbt && (mask & 0x7FFFFFFFu) == 0) {
            ++k.tblHit;
            void* l = reinterpret_cast<void*>(list);
            using SetTbl = void(__stdcall*)(void*, uint32_t, uint64_t);
            (*reinterpret_cast<SetTbl**>(l))[0x100 / 8](l, (uint32_t)(root + stage), t.handle);
            At<uint32_t>(c, kTblN + stage * 4) = n;
            *maskp = mask;  // the caller zeroes it next
            return;
        }
    }
    *maskp = mask;
    uint8_t* ring = c + kRing;
    const uint32_t cur0 = At<uint32_t>(ring, 0x44), wraps0 = At<uint32_t>(ring, 0x4C);
    CallOrig(c, rootIdx, stage, layout, fenceCache);
    const uint64_t tag2 = At<uint64_t>(c, kTag), list2 = At<uint64_t>(c, kList);
    if (tag2 != tag || list2 != list) {
        // the list was cut inside (ring full): blocks made before the cut belong to the old list -> forget this stage.
        // A slot CBN skipped still points at its block of the OLD list, which the cut has just retired, while the table
        // bound in the new list reads it (stock would have uploaded it again, after the cut for every slot behind the cut
        // point). Upload exactly the skipped slots once more in the new list and bind the table again (the second bind
        // replaces the first before any draw): afterwards every skipped slot is on a block of the new list.
        ++k.cuts;
        for (int s = 0; s < kSlots; ++s) x->rec[stage * kSlots + s].epoch = 0;
        t.epoch = 0;
        const uint32_t redo = mask0 & ~mask & 0x7FFFFFFFu;
        if (redo) {
            ++k.cutRedo;
            *maskp = redo;
            CallOrig(c, rootIdx, stage, layout, fenceCache);
        }
        return;
    }
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t size = ent[2 * i], slot = ent[2 * i + 1];
        if (!(mask >> (slot & 31) & 1) || slot >= (uint32_t)kSlots || resting >> slot & 1) continue;
        const int idx = stage * kSlots + (int)slot;
        Rec& r = x->rec[idx];
        if (r.rest) {  // it goes to rest with this upload
            r.epoch = 0;
            continue;
        }
        const uint8_t* sh = At<uint8_t*>(c, kShadow + idx * 8);
        if (sh && Store(r, sh, size)) {
            r.epoch = x->epoch;
            r.tag = tag;
            r.list = list;
            r.stag = stag;
        } else {
            r.epoch = 0;
        }
    }
    // the table the original just copied: ShaderVisibleDescRingAlloc returns base + cursor (the early wrap only resets
    // the cursor after the allocation); verify through the cursor and the per-descriptor fence stamps
    const uint32_t cur1 = At<uint32_t>(ring, 0x44), wraps1 = At<uint32_t>(ring, 0x4C);
    const uint64_t* stamps = At<uint64_t*>(ring, 0x30);
    bool ok = n != 0 && (cur1 == cur0 + n || (cur1 == 0 && wraps1 == wraps0 + 1));
    for (uint32_t i = 0; ok && i < n; ++i) ok = stamps[cur0 + i] == tag;
    if (ok) {
        const uint32_t idxT = At<uint32_t>(ring, 0x38) + cur0;
        t.handle = (uint64_t)(uint32_t)(idxT * At<uint32_t>(c, kRingInc)) + At<uint64_t>(c, kRingGpu);
        t.epoch = x->epoch;
        t.tag = tag;
        t.list = list;
        t.stag = stag;
        t.n = n;
        t.root = root;
    } else {
        t.epoch = 0;
    }
}

// ---- SRT (F4 for SRV tables): reuse an identical SRV descriptor table of the same open list ----
// SynFlushSrvTables 118C10(c, layouts, fenceCache), called at 118648 / 118798 (SynFlushPsoAndBindings 118604): for every
// stage s < c+AF0h with bit s of c+10F0h and n = layouts[s]->+48h > 0 it allocates n descriptors in the shader-visible SRV
// ring c+9D0h (1192B0; on failure: submit / wait / refresh = list cut, then alloc again), CopyDescriptorsSimple(n, ring slot,
// staging c+940h + (70h + s*30h) * inc(c+938h)), SetGraphicsRootDescriptorTable([c+AF8h] + s, ring GPU handle) on the open list
// c+580h, c+10F4h[s] = n, clears bit s. The table content is rebuilt from scratch at every dirty stage although the same set
// of textures is bound again and again (pc2 RPF1: whole-table CopyDescriptorsSimple 2350/f at 675 ns inside 6A).
// SRT keeps, per open list (fence tag c+6D0h + list c+580h + staging heap c+940h), the staging bytes of every table the
// original copied and the ring handle it got. A dirty stage whose n staging descriptors are byte-identical to such a table
// is bound to that earlier copy (same descriptors, same list, so its ring block is fenced by the same stamp and cannot be
// reused before this list completes): SetGraphicsRootDescriptorTable + c+10F4h[s] = n + clear bit s, no ring alloc, no copy.
// Every other stage goes through the original alone (the other dirty bits hidden and put back after), in stage order, so a
// list cut happens at the same point as in stock. A cut (tag / list change) forgets everything.
namespace {
constexpr uint32_t kSrvSite1 = 0x118648, kSrvSite2 = 0x118798, kSrvFn = 0x118C10;
constexpr size_t kSrvStages = 0xAF0, kSrvRoot = 0xAF8, kSrvDirty = 0x10F0, kSrvN = 0x10F4, kSrvRing = 0x9D0;
constexpr uint32_t kSrvMaxN = 0x30;     // staging stride per stage
constexpr uint32_t kSrtSlots = 4096;    // per-list index (power of two), entries valid only for the list's generation
constexpr uint32_t kSrtArena = 1u << 20;  // staging byte copies per list; full = no more inserts until the next list

using SrvFn = void (*)(uint8_t* c, uint8_t** layouts, uint64_t* fenceCache);
SrvFn g_origSrv = nullptr;
volatile uint32_t g_srt = 0, g_srtStats = 0;
bool g_instSrt = false;
bool g_srtWine = false;  // vkd3d-proton: CPU descriptor handles are tagged (SrtDescBytes)
int g_srtSec = 10;

struct SrtEnt {
    uint64_t key = 0, handle = 0;
    uint32_t gen = 0, n = 0, off = 0, len = 0;
};
struct SrtCounts {
    uint64_t calls = 0, tables = 0, descs = 0, hits = 0, hitDescs = 0, cuts = 0, full = 0, unread = 0, noHandle = 0, cycles = 0;
};
struct SrtCtx {
    uint8_t* c = nullptr;
    uint64_t tag = 0, list = 0, stag = 0;
    const uint8_t* bytes = nullptr;  // staging descriptor 0's bytes for stag (SrtDescBytes); nullptr = not comparable
    uint32_t gen = 1, arenaUsed = 0, used = 0;
    SrtEnt ent[kSrtSlots];
    uint8_t arena[kSrtArena];
    SrtCounts n;
};
constexpr int kMaxSrt = 8;
SrtCtx* volatile g_srtCtx[kMaxSrt] = {};
SRWLOCK g_srtLock = SRWLOCK_INIT;

SrtCtx* SrtFind(uint8_t* c) {
    for (int i = 0; i < kMaxSrt; ++i) {
        SrtCtx* x = g_srtCtx[i];
        if (!x) break;
        if (x->c == c) return x;
    }
    AcquireSRWLockExclusive(&g_srtLock);
    SrtCtx* r = nullptr;
    for (int i = 0; i < kMaxSrt; ++i) {
        SrtCtx* x = g_srtCtx[i];
        if (x && x->c == c) { r = x; break; }
        if (!x) {
            x = static_cast<SrtCtx*>(VirtualAlloc(nullptr, sizeof(SrtCtx), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));  // zeroed
            if (x) {
                x->c = c;
                x->gen = 1;
                MemoryBarrier();
                g_srtCtx[i] = x;
            }
            r = x;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_srtLock);
    return r;
}

// 4-lane 64-bit hash of len bytes (multiple of 8). false = unreadable (CPU descriptor memory is the driver's; never seen,
// but SRT must not be able to crash the game: the stage then goes to the original).
bool SrtHash(const uint8_t* p, uint32_t len, uint64_t* out) {
    __try {
        uint64_t a = 0x9E3779B97F4A7C15ull ^ len, b = 0xC2B2AE3D27D4EB4Full, d = 0x165667B19E3779F9ull, e = 0x27D4EB2F165667C5ull;
        uint32_t i = 0;
        for (; i + 32 <= len; i += 32) {
            uint64_t w[4];
            memcpy(w, p + i, 32);
            a = (a ^ w[0]) * 0xFF51AFD7ED558CCDull;
            b = (b ^ w[1]) * 0xC4CEB9FE1A85EC53ull;
            d = (d ^ w[2]) * 0xFF51AFD7ED558CCDull;
            e = (e ^ w[3]) * 0xC4CEB9FE1A85EC53ull;
        }
        for (; i + 8 <= len; i += 8) {
            uint64_t w;
            memcpy(&w, p + i, 8);
            a = (a ^ w) * 0xFF51AFD7ED558CCDull;
        }
        uint64_t h = a ^ (b >> 1) ^ (d << 1) ^ (e >> 3) ^ ((b ^ e) << 7);
        h ^= h >> 33;
        h *= 0xC4CEB9FE1A85EC53ull;
        h ^= h >> 29;
        *out = h ? h : 1;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Address of the bytes of staging descriptor 0 (CPU handle stag), or nullptr when the memory at the handle does not hold the
// descriptors, so equal bytes would not mean equal tables.
// Native D3D12: the CPU handle is the address of the descriptor. vkd3d-proton (Proton) tags it (libs/vkd3d/resource.c
// d3d12_descriptor_heap_create; vkd3d_private.h d3d12_desc_decode_embedded_resource_va, d3d12_desc_decode_va):
//  - embedded mutable descriptors (RADV with descriptor buffers, e.g. Ally): handle = payload | log2(heap bytes) (planar
//    metadata, a non-shader-visible CBV_SRV_UAV heap) or payload | 1 (packed metadata). The payload (the GPU descriptor
//    CopyDescriptorsSimple moves to the shader-visible heap) is at handle & ~31, stride = increment. Reading at the raw
//    handle skips the first 1..31 bytes of the table (RADV image descriptor dword 0 = texture address >> 8), so two tables
//    that differ only in their first texture's address would compare equal.
//  - without them (no descriptor buffers / descriptor QA): handle = heap object | index << 5 | log2(count); the bytes there
//    are the d3d12_descriptor_heap object and its metadata, not the descriptors. Detected by the ID3D12DescriptorHeap vtable
//    at object + 18h (after void *fast_pointer_bank[3]) pointing into a loaded module: SRT then leaves every table to stock.
const uint8_t* SrtDescBytes(uint64_t stag, uint32_t inc) {
    if (!g_srtWine) return reinterpret_cast<const uint8_t*>(stag);
    if (!stag || inc % 32) return nullptr;
    const uintptr_t p = (uintptr_t)stag & ~(uintptr_t)31;
    const void* vt = nullptr;
    __try {
        vt = *reinterpret_cast<const void* const*>(p + 0x18);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
    HMODULE m = nullptr;
    if (vt && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)vt, &m) && m)
        return nullptr;
    return reinterpret_cast<const uint8_t*>(p);
}

// Once, on the thread that sends the draws, with the game's device: may the bytes of descriptors be compared at all?
volatile LONG g_srtDriver = 0;  // 0 not asked, 1 yes, 2 no
bool SrtDriverOk(uint64_t list) {
    if (!g_srtDriver) {
        const char* why = "no device";
        ID3D12Device* dev = nullptr;
        if (list && SUCCEEDED(reinterpret_cast<ID3D12GraphicsCommandList*>(list)->GetDevice(IID_PPV_ARGS(&dev))) && dev) {
            why = srtcheck::Ask(dev, &SrtDescBytes);
            dev->Release();
        }
        g_srtDriver = why ? 2 : 1;
        if (g_log) g_log("SRT: %s%s", why ? "off, this graphics driver's texture tables cannot be compared: " : "this graphics driver's texture tables can be compared", why ? why : "");
    }
    return g_srtDriver == 1;
}

void SrtNewList(SrtCtx* x, uint64_t tag, uint64_t list, uint64_t stag, uint32_t inc) {
    if (stag != x->stag || !x->tag) {
        x->bytes = SrtDescBytes(stag, inc);
        if (x->bytes && (inc > 256 || !srtcheck::FastToRead(x->bytes + (size_t)0x70 * inc))) x->bytes = nullptr;
    }
    x->tag = tag, x->list = list, x->stag = stag;
    x->arenaUsed = 0;
    x->used = 0;
    if (++x->gen == 0) {  // wrapped: clear the index once every 2^32 lists
        memset(x->ent, 0, sizeof x->ent);
        x->gen = 1;
    }
}

SrtEnt* SrtLookup(SrtCtx* x, uint64_t key, uint32_t n, const uint8_t* bytes, uint32_t len, SrtEnt** freeSlot) {
    *freeSlot = nullptr;
    uint32_t i = (uint32_t)(key >> 20) & (kSrtSlots - 1);
    for (uint32_t probe = 0; probe < 64; ++probe, i = (i + 1) & (kSrtSlots - 1)) {
        SrtEnt& e = x->ent[i];
        if (e.gen != x->gen) {
            *freeSlot = &e;
            return nullptr;
        }
        if (e.key == key && e.n == n && e.len == len && memcmp(x->arena + e.off, bytes, len) == 0) return &e;
    }
    return nullptr;
}

void SrtSetTable(uint8_t* c, uint32_t root, uint64_t handle) {
    void* l = At<void*>(c, kList);
    using SetTbl = void(__stdcall*)(void*, uint32_t, uint64_t);
    (*reinterpret_cast<SetTbl**>(l))[0x100 / 8](l, root, handle);
}
}  // namespace

extern "C" void SrtCall(uint8_t* c, uint8_t** layouts, uint64_t* fenceCache) {
    const uint32_t on = g_srt, st = g_srtStats;
    const uint32_t nst = At<uint32_t>(c, kSrvStages);
    uint32_t* dirtyp = &At<uint32_t>(c, kSrvDirty);
    if ((!on && !st) || nst == 0 || nst > 8 || !(*dirtyp & ((1u << nst) - 1))) {
        g_origSrv(c, layouts, fenceCache);
        return;
    }
    SrtCtx* x = g_srtDriver != 2 && SrtDriverOk(At<uint64_t>(c, kList)) ? SrtFind(c) : nullptr;
    if (!x) {
        g_origSrv(c, layouts, fenceCache);
        return;
    }
    const uint64_t t0 = st ? __rdtsc() : 0;
    SrtCounts& k = x->n;
    ++k.calls;
    {
        const uint64_t tag = At<uint64_t>(c, kTag), list = At<uint64_t>(c, kList), stag = At<uint64_t>(c, kStagBase);
        if (tag != x->tag || list != x->list || stag != x->stag) SrtNewList(x, tag, list, stag, At<uint32_t>(c, kStagInc));
    }
    const uint32_t inc = At<uint32_t>(c, kStagInc);
    uint8_t* ring = c + kSrvRing;
    for (uint32_t s = 0; s < At<uint32_t>(c, kSrvStages) && s < 8; ++s) {
        const uint32_t bit = 1u << s;
        if (!(*dirtyp & bit) || !layouts[s]) continue;
        const uint32_t n = At<uint32_t>(layouts[s], 0x48);
        if (!n) continue;  // stock leaves the bit set
        const uint8_t* stg = x->bytes ? x->bytes + (size_t)(0x70 + s * kSrvMaxN) * inc : nullptr;
        const uint32_t len = n * inc;
        uint64_t key = 0;
        SrtEnt* slot = nullptr;
        SrtEnt* hit = nullptr;
        const bool readable = stg && n <= kSrvMaxN && inc && !(inc & 7) && SrtHash(stg, len, &key);
        ++k.tables;
        k.descs += n;
        if (!readable) ++k.unread;
        else hit = SrtLookup(x, key, n, stg, len, &slot);
        if (hit && on) {
            ++k.hits;
            k.hitDescs += n;
            SrtSetTable(c, At<uint32_t>(c, kSrvRoot) + s, hit->handle);
            At<uint32_t>(c, kSrvN + s * 4) = n;
            *dirtyp &= ~bit;
            continue;
        }
        if (hit) {  // stats only: count what SRT would have reused, stock copy below
            ++k.hits;
            k.hitDescs += n;
        }
        // the original for this stage alone: hide the other dirty bits, put them back after (a cut may set more: kept)
        const uint32_t others = *dirtyp & ~bit;
        const uint32_t cur0 = At<uint32_t>(ring, 0x44), wraps0 = At<uint32_t>(ring, 0x4C);
        const uint64_t tag = x->tag, list = x->list;
        // c+10F4h of every hidden stage above s gets a marker (118C10 only writes it, = n when it binds the stage)
        uint32_t saved10F4[8];
        for (uint32_t t = s + 1; t < 8; ++t)
            if (others >> t & 1) saved10F4[t] = At<uint32_t>(c, kSrvN + t * 4), At<uint32_t>(c, kSrvN + t * 4) = 0xFFFFFFFFu;
        *dirtyp = bit;
        g_origSrv(c, layouts, fenceCache);
        uint32_t boundAfterCut = 0;
        for (uint32_t t = s + 1; t < 8; ++t) {
            if (!(others >> t & 1)) continue;
            if (At<uint32_t>(c, kSrvN + t * 4) != 0xFFFFFFFFu) boundAfterCut |= 1u << t;
            else At<uint32_t>(c, kSrvN + t * 4) = saved10F4[t];
        }
        const uint64_t tag2 = At<uint64_t>(c, kTag), list2 = At<uint64_t>(c, kList), stag2 = At<uint64_t>(c, kStagBase);
        if (tag2 != tag || list2 != list || stag2 != x->stag) {  // cut inside: every earlier table belongs to the old list
            // If the cut re-dirtied stages, the original's own loop went on past s in the new list (as stock does): a hidden
            // stage it bound there is done (its bit is clear and c+10F4h was written). Put back only the hidden bits of stages
            // the original did not bind after the cut, so nothing is bound twice and nothing pending is lost.
            ++k.cuts;
            SrtNewList(x, tag2, list2, stag2, inc);
            *dirtyp |= others & ~boundAfterCut;
            continue;
        }
        *dirtyp |= others;
        if (!readable || hit) continue;
        // the table the original just copied (as CBT: base + cursor, every stamp = this list's tag)
        const uint32_t cur1 = At<uint32_t>(ring, 0x44), wraps1 = At<uint32_t>(ring, 0x4C);
        const uint64_t* stamps = At<uint64_t*>(ring, 0x30);
        bool ok = (cur1 == cur0 + n || (cur1 == 0 && wraps1 == wraps0 + 1)) && stamps;
        for (uint32_t i = 0; ok && i < n; ++i) ok = stamps[cur0 + i] == tag;
        if (!ok) {
            ++k.noHandle;
            continue;
        }
        if (!slot) continue;  // probe window full
        if (x->arenaUsed + len > kSrtArena || x->used >= kSrtSlots / 2) {
            ++k.full;
            continue;
        }
        const uint32_t idxT = At<uint32_t>(ring, 0x38) + cur0;
        memcpy(x->arena + x->arenaUsed, stg, len);  // staging is unchanged by the original (it only reads it)
        slot->key = key;
        slot->n = n;
        slot->len = len;
        slot->off = x->arenaUsed;
        slot->handle = (uint64_t)(uint32_t)(idxT * At<uint32_t>(ring, 0x18)) + At<uint64_t>(ring, 0x28);
        slot->gen = x->gen;
        x->arenaUsed += (len + 15) & ~15u;
        ++x->used;
    }
    if (st) k.cycles += __rdtsc() - t0;
}

namespace cbvupload {
namespace {

SrtCounts SrtSum() {
    SrtCounts s;
    for (int i = 0; i < kMaxSrt; ++i) {
        SrtCtx* x = g_srtCtx[i];
        if (!x) break;
        const SrtCounts& k = x->n;
        s.calls += k.calls, s.tables += k.tables, s.descs += k.descs, s.hits += k.hits, s.hitDescs += k.hitDescs, s.cuts += k.cuts;
        s.full += k.full, s.unread += k.unread, s.noHandle += k.noHandle, s.cycles += k.cycles;
    }
    return s;
}

DWORD WINAPI SrtStatsThread(LPVOID) {
    SrtCounts p = SrtSum();
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    for (;;) {
        Sleep((DWORD)g_srtSec * 1000);
        QueryPerformanceCounter(&t1);
        const double s = (double)(t1.QuadPart - t0.QuadPart) / (double)f.QuadPart;
        t0 = t1;
        const SrtCounts c = SrtSum();
        const double tb = (double)(c.tables - p.tables), ds = (double)(c.descs - p.descs);
        if (g_srtStats && tb > 0 && g_log) {
            auto pct = [](double a, double b) { return b > 0 ? 100.0 * a / b : 0.0; };
            g_log("SRT: %.1f s | switch %s | SRV tables %.0f/s (avg %.1f descriptors) | identical to an earlier table of the same list %.1f %% "
                  "(%.1f %% of descriptors)%s | cuts %.0f, index full %.0f, unreadable %.0f, no handle %.0f | cost %.0f cycles/table",
                  s, g_srt ? "ON" : "off", tb / s, ds / tb, pct((double)(c.hits - p.hits), tb), pct((double)(c.hitDescs - p.hitDescs), ds),
                  g_srt ? " = reused" : " = would reuse", (double)(c.cuts - p.cuts), (double)(c.full - p.full), (double)(c.unread - p.unread),
                  (double)(c.noHandle - p.noHandle), (double)(c.cycles - p.cycles) / tb);
        }
        p = c;
    }
}

}  // namespace
}  // namespace cbvupload

namespace cbvupload {
namespace {

// AllocNear / FrozenWriteBytes: mod/shared/codepatch.h (rewrite M5 F1).

// #194914: through Grva like every other game address; not found on this build (0) = not the known code
bool Known(uintptr_t base, const Region& r) {
    return Grva(r.rva) && codehash::Is((const uint8_t*)(base + Grva(r.rva)), r);
}

// target of the E8 rel32 at `site`, 0 when the site is not found on this build or is not an E8 call (#194914)
uintptr_t CallTarget(uintptr_t base, uint32_t site) {
    if (!Grva(site)) return 0;
    const uint8_t* p = (const uint8_t*)(base + Grva(site));
    if (p[0] != 0xE8) return 0;
    int32_t rel;
    memcpy(&rel, p + 1, 4);
    return (uintptr_t)(p + 5 + (intptr_t)rel);
}

// E8 rel32 at `site` that targets `callee`? Both through Grva (#194914: the callee was a raw v2.02 RVA); either not found = no.
bool CallsTo(uintptr_t base, uint32_t site, uint32_t callee) {
    const uintptr_t t = CallTarget(base, site);
    return t && Grva(callee) && t == base + Grva(callee);
}

// relay `mov rax, imm64; jmp rax` at `at` (rax: no argument, return value only), then E8 rel32 site -> relay
bool Retarget(uintptr_t base, uint32_t site, uint8_t* at, const void* fn) {
    at[0] = 0x48;
    at[1] = 0xB8;
    const uint64_t f = (uint64_t)(uintptr_t)fn;
    memcpy(at + 2, &f, 8);
    at[10] = 0xFF;
    at[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), at, 16);
    uint8_t* s = (uint8_t*)(base + Grva(site));
    const intptr_t d = (intptr_t)at - (intptr_t)(s + 5);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
    const int32_t r = (int32_t)d;
    memcpy(nb + 1, &r, 4);
    return codepatch::FrozenWriteBytes(s, nb, 5);
}

Counts Sum() {
    Counts s;
    for (int i = 0; i < kMaxCtx; ++i) {
        Ctx* x = g_ctx[i];
        if (!x) break;
        s.calls += x->n.calls, s.uploads += x->n.uploads, s.bytes += x->n.bytes, s.noopAny += x->n.noopAny;
        s.noopSame += x->n.noopSame, s.noopSameBytes += x->n.noopSameBytes, s.skipped += x->n.skipped, s.skippedBytes += x->n.skippedBytes;
        s.tblCand += x->n.tblCand, s.tblHit += x->n.tblHit, s.cuts += x->n.cuts, s.cutRedo += x->n.cutRedo, s.rested += x->n.rested;
    }
    return s;
}

DWORD WINAPI StatsThread(LPVOID) {
    Counts p = Sum();
    LONG64 pc = g_copies, pb = g_copyBytes;
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    for (;;) {
        Sleep((DWORD)g_statsSec * 1000);
        QueryPerformanceCounter(&t1);
        const double s = (double)(t1.QuadPart - t0.QuadPart) / (double)f.QuadPart;
        t0 = t1;
        const Counts c = Sum();
        const LONG64 cc = g_copies, cb = g_copyBytes;
        if (cbvstage::Installed() && g_log) {
            char fb[384];
            cbvstage::StatsLine(fb, sizeof fb, s);
            if (fb[0]) g_log("CBU %s", fb);
        }
        if (!g_stats) {
            p = c, pc = cc, pb = cb;
            continue;
        }
        const double up = (double)(c.uploads - p.uploads), by = (double)(c.bytes - p.bytes);
        const double tb = (double)(c.calls - p.calls);
        auto pct = [](double a, double b) { return b > 0 ? 100.0 * a / b : 0.0; };
        if (g_log)
            g_log("CBU: %.1f s | switches CBS %u CBN %u CBT %u fence %u | tables %.0f/s, uploads %.0f/s (%.2f MB/s, avg %.0f B) | no-op uploads: "
                  "any list %.1f %%, same list %.1f %% (%.2f MB/s) | skipped %.0f/s (%.2f MB/s) | table reuse candidates %.1f %% of "
                  "tables, hits %.0f/s | list cuts in a table %.0f (re-uploaded %.0f) | CBS copies %.0f/s (%.2f MB/s)",
                  s, g_cbs, g_cbn, g_cbt, g_cbsFence, tb / s, up / s, by / s / 1048576.0, up > 0 ? by / up : 0.0, pct((double)(c.noopAny - p.noopAny), up),
                  pct((double)(c.noopSame - p.noopSame), up), (double)(c.noopSameBytes - p.noopSameBytes) / s / 1048576.0,
                  (double)(c.skipped - p.skipped) / s, (double)(c.skippedBytes - p.skippedBytes) / s / 1048576.0,
                  pct((double)(c.tblCand - p.tblCand), tb), (double)(c.tblHit - p.tblHit) / s, (double)(c.cuts - p.cuts), (double)(c.cutRedo - p.cutRedo),
                  (double)(cc - pc) / s, (double)(cb - pb) / s / 1048576.0);
        p = c, pc = cc, pb = cb;
    }
}

int Key(const wchar_t* sec, const wchar_t* k, int def, const wchar_t* ini) { return (int)patchdef::SecIniInt(sec, k, def, ini); }

// [Patches] SRT = 0 / 1 / 2 and [Profiler] SrtStats = 0 / 1: both SynFlushSrvTables call sites -> SrtCall. Independent of CBS / CBN / CBT.
void StartSrt(const StartInfo& info, int srt, int stats) {
    const uintptr_t b = info.base;
    constexpr Region kSrvRegion = {0x118C10, 0x198, 0x8BECB27B, {0x93, 0xB5, 0xC2, 0xCA, 0xED}};  // SynFlushSrvTables (DLC2 118390)
    if (!Known(b, kSrvRegion) || !Known(b, kDescFn) || !CallsTo(b, kSrvSite1, kSrvFn) ||
        !CallsTo(b, kSrvSite2, kSrvFn)) {
        g_log("SRT: SynFlushSrvTables 118C10 / its call sites 118648 + 118798 / 1192B0 are not the game code I know - not installed");
        PSkip_Off("EngineFix", "SRT", srt ? "SRT" : "SrtStats");  // #163749
        return;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    uint8_t* page = codepatch::AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!page) {
        g_log("SRT: no executable page within 2 GB of the image - not installed");
        return;
    }
    g_origSrv = (SrvFn)CallTarget(b, kSrvSite1);  // #194914: the checked call's own target (CallsTo above) = 118C10
    {
        const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        g_srtWine = ntdll && GetProcAddress(ntdll, "wine_get_version") != nullptr;
    }
    g_srtSec = Key(L"Profiler", L"SrtStatsSec", 10, info.iniPath) < 2 ? 2 : Key(L"Profiler", L"SrtStatsSec", 10, info.iniPath);
    g_srt = srt == 1 ? 1u : 0u;
    g_srtStats = stats ? 1u : 0u;
    if (Retarget(b, kSrvSite1, page, (const void*)&SrtCall) && Retarget(b, kSrvSite2, page + 0x20, (const void*)&SrtCall)) {
        g_instSrt = true;
        g_log("SRT: SRV table reuse installed at 118648 + 118798 (switch %s, stats %s every %d s%s)", g_srt ? "ON" : "off", g_srtStats ? "ON" : "off", g_srtSec,
              g_srtWine ? ", vkd3d-proton handle decode; 'unreadable' = no embedded descriptors, every table stock" : "");
        if (HANDLE t = CreateThread(nullptr, 0, SrtStatsThread, nullptr, 0, nullptr)) CloseHandle(t);
    } else {
        g_srt = g_srtStats = 0;
        g_log("SRT: call-site write failed - not installed (a half-written pair is harmless: both relays go to SrtCall, which calls the original when off)");
    }
}

}  // namespace

#ifdef CBU_HARNESS
void TestReset() {  // forget every context (each harness run uses fresh mock SynCtx objects)
    for (int i = 0; i < kMaxCtx; ++i) {
        if (Ctx* x = g_ctx[i]) {
            for (Rec& r : x->rec) free(r.bytes);
            delete x;
        }
        g_ctx[i] = nullptr;
    }
}
void TestSetup(UploadFn orig, int cbs, int cbn, int cbt, int stats) {
    g_orig = orig;
    g_cbs = (uint32_t)cbs, g_cbn = (uint32_t)cbn, g_cbt = (uint32_t)cbt, g_stats = (uint32_t)stats;
    g_instCbs = g_instTbl = g_instCbn = g_instCbt = true;
}
TestCounts TestGet() {
    const Counts c = Sum();
    return TestCounts{c.calls, c.uploads, c.bytes, c.noopAny, c.noopSame, c.skipped, c.skippedBytes, c.tblCand, c.tblHit,
                      (uint64_t)g_copies, (uint64_t)g_copyBytes, c.rested};
}
#endif

// SetTuning's CBMODE key: one value sets every switch (1 CBS, 2 CBN, 4 CBT, 8 CBS without sfence, 16 stats, 32 CBF,
// 64 CBF queue)
static __forceinline bool CbMode(const char* val, char* reply, size_t n) {
    const int v = atoi(val);
    if (v < 0 || v > 127) {
        snprintf(reply, n, "CBMODE must be 0..127 (got %s)", val);
        return true;
    }
    InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_cbsFence), (v & 8) ? 0 : 1);
    if (g_instCbs) InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_cbs), (v & 9) ? 1 : 0);
    if (g_instCbn) InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_cbn), (v & 2) ? 1 : 0);
    if (g_instCbt) InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_cbt), (v & 4) ? 1 : 0);
    if (g_instTbl) InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_stats), (v & 16) ? 1 : 0);
    if (volatile uint32_t* f = cbvstage::Switch()) InterlockedExchange(reinterpret_cast<volatile LONG*>(f), (v & 32) ? 1 : 0);
    if (volatile uint32_t* f = cbvstage::QueueSwitch()) InterlockedExchange(reinterpret_cast<volatile LONG*>(f), (v & 64) ? 1 : 0);
    snprintf(reply, n, "CBMODE = %d", v);
    if (g_log)
        g_log("LIVE tuning: %s (CBS %u fence %u, CBN %u, CBT %u, stats %u, CBF %u queue %u)", reply, g_cbs, g_cbsFence, g_cbn, g_cbt, g_stats,
              cbvstage::Switch() ? *cbvstage::Switch() : 0u, cbvstage::QueueSwitch() ? *cbvstage::QueueSwitch() : 0u);
    return true;
}

// SetTuning's CBALL key: every installed CBU switch at once (CBS + CBN + CBT)
static __forceinline bool CbAll(const char* val, char* reply, size_t n) {
    const int v = atoi(val);
    if (v != 0 && v != 1) {
        snprintf(reply, n, "CBALL must be 0 or 1 (got %s)", val);
        return true;
    }
    if (g_instCbs) InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_cbs), v);
    if (g_instCbn) InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_cbn), v);
    if (g_instCbt) InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_cbt), v);
    snprintf(reply, n, "CBALL = %d", v);
    if (g_log) g_log("LIVE tuning: %s (CBS %u, CBN %u, CBT %u)", reply, g_cbs, g_cbn, g_cbt);
    return true;
}
#ifdef CBU_HARNESS
void TestSetupSrt(void (*orig)(uint8_t* c, uint8_t** layouts, uint64_t* fenceCache), int on, int stats) {
    g_origSrv = orig;
    g_srt = (uint32_t)on, g_srtStats = (uint32_t)stats;
    g_instSrt = true;
    g_srtWine = false;
    g_srtDriver = 1;  // the harness has no driver
}
void TestSetSrtWine(int on) { g_srtWine = on != 0; }
void TestResetSrt() {
    for (int i = 0; i < kMaxSrt; ++i) {
        if (g_srtCtx[i]) VirtualFree(g_srtCtx[i], 0, MEM_RELEASE);
        g_srtCtx[i] = nullptr;
    }
}
SrtTestCounts TestGetSrt() {
    const SrtCounts c = SrtSum();
    return SrtTestCounts{c.tables, c.hits, c.cuts, c.full, c.noHandle};
}
#endif

bool SetTuning(const char* key, const char* val, char* reply, size_t n) {
    volatile uint32_t* sw = nullptr;
    bool inst = false;
    const char* name = nullptr;
    if (!_stricmp(key, "CBS")) sw = &g_cbs, inst = g_instCbs, name = "CBS";
    else if (!_stricmp(key, "CBN")) sw = &g_cbn, inst = g_instCbn, name = "CBN";
    else if (!_stricmp(key, "CBT")) sw = &g_cbt, inst = g_instCbt, name = "CBT";
    else if (!_stricmp(key, "CBSTATS")) sw = &g_stats, inst = g_instTbl, name = "CBSTATS";
    else if (!_stricmp(key, "CBS_FENCE")) sw = &g_cbsFence, inst = g_instCbs, name = "CBS_FENCE";
    else if (!_stricmp(key, "SRT")) sw = &g_srt, inst = g_instSrt, name = "SRT";
    else if (!_stricmp(key, "SRTSTATS")) sw = &g_srtStats, inst = g_instSrt, name = "SRTSTATS";
    else if (!_stricmp(key, "CBF")) sw = cbvstage::Switch(), inst = sw != nullptr, name = "CBF";
    else if (!_stricmp(key, "CBF_QUEUE")) sw = cbvstage::QueueSwitch(), inst = sw != nullptr, name = "CBF_QUEUE";
    else if (!_stricmp(key, "CBMODE")) {  // one key for one-launch A/B of combinations: 1 CBS, 2 CBN, 4 CBT, 8 CBS without sfence, 16 stats
        return CbMode(val, reply, n);
    }
    else if (!_stricmp(key, "CBALL")) {  // every installed CBU switch at once (CBS + CBN + CBT)
        return CbAll(val, reply, n);
    }
    else return false;
    const int v = atoi(val);
    if (v != 0 && v != 1) {
        snprintf(reply, n, "%s must be 0 or 1 (got %s)", name, val);
        return true;
    }
    if (!inst || !sw) {
        snprintf(reply, n, "%s = 0 (not installed: [Patches] / [Profiler] key is 0 at boot, or the sites differ)", name);
        if (g_log) g_log("LIVE tuning: %s", reply);
        return true;
    }
    InterlockedExchange(reinterpret_cast<volatile LONG*>(sw), v);
    snprintf(reply, n, "%s = %d", name, v);
    if (g_log) g_log("LIVE tuning: %s", reply);
    return true;
}

void StatusLine(char* buf, unsigned n) {
    if (!n) return;
    buf[0] = 0;
    if (!g_instCbs && !g_instTbl) return;
    snprintf(buf, n, "CBU: CBS %s, CBN %s, CBT %s, stats %s", !g_instCbs ? "-" : g_cbs ? "ON" : "off", !g_instCbn ? "-" : g_cbn ? "ON" : "off",
             !g_instCbt ? "-" : g_cbt ? "ON" : "off", !g_instTbl ? "-" : g_stats ? "ON" : "off");
}

// Start: CBF off (logged) when the compute upload differs or [GpuOpt] CbvMirror is on
static __forceinline void StartCbfGate(int& cbf, const bool& csOk, const wchar_t* const& ini) {
    if (cbf && !csOk) {
        g_log("CBU: CBF not installed: CmdListUploadComputeCbvTable 4959EC differs (its ring writes could not be noted)");
        PSkip_Off("EngineFix", "CBU CBF", "CBF");  // #163749
        cbf = 0;
    }
    if (cbf && Key(L"GpuOpt", L"CbvMirror", 0, ini) != 0) {
        g_log("CBU: CBF not installed: [GpuOpt] CbvMirror != 0");
        cbf = 0;
    }
}

// Start: CbvRecord > 0: the 256 MB trace buffer and Nioh3EngineFix_cbvtrace.bin next to the ini
static __forceinline void StartRec(const int& rec, const wchar_t* const& ini) {
    if (rec > 0) {
        g_recWant = rec;
        g_recDelay = Key(L"Profiler", L"CbvRecordDelaySec", 60, ini);
        g_recCap = (size_t)256 << 20;
        g_recBuf = static_cast<uint8_t*>(VirtualAlloc(nullptr, g_recCap, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        wcsncpy_s(g_recPath, ini, _TRUNCATE);
        if (wchar_t* sl = wcsrchr(g_recPath, L'\\')) wcscpy_s(sl + 1, MAX_PATH - (sl + 1 - g_recPath), L"Nioh3EngineFix_cbvtrace.bin");
        if (!g_recBuf) g_recWant = 0;
    }
}

// Start: the live switches (1 = on, 2 = installed but off); CBN / CBT off when not wanted
static __forceinline void StartSwitches(const int& cbs, const int& cbn, const int& cbt, const int& stats, const bool& wantCbn, const bool& wantCbt) {
    g_cbs = cbs == 1 ? 1u : 0u;
    g_cbn = cbn == 1 ? 1u : 0u;
    g_cbt = cbt == 1 ? 1u : 0u;
    g_stats = stats ? 1u : 0u;
    if (!wantCbn) g_cbn = 0;
    if (!wantCbt) g_cbt = 0;
}

// Start: the table wrapper at 118E19 (CBN / CBT / stats); its failure turns them off (logged)
static __forceinline void StartTbl(const uintptr_t& b, uint8_t* const& page, const bool& wantTbl, const bool& wantCbn, const bool& wantCbt) {
    if (wantTbl) {
        if (Retarget(b, kTblSite, page, (const void*)&CbuTableCall)) {
            g_instTbl = true;
            g_instCbn = wantCbn;
            g_instCbt = wantCbt;
        } else {
            g_log("CBU: 118E19 write failed - CBN / CBT / stats not installed");
            g_cbn = g_cbt = g_stats = 0;
            g_recWant = 0;
        }
    }
}

// Start: CBF staging ring configured + logged, then the table wrapper's line
static __forceinline void StartLog(const int& cbf, const wchar_t* const& ini, const bool& wantCbf, const bool& relays) {
    if (wantCbf && relays) {
        cbvstage::Configure(g_log, cbf, Key(L"Tuning", L"CBF_Queue", 0, ini));
        g_log("CBU: CBF staging ring installed (switch %s, %s); rings are made at the first table call after the game queue is known",
              cbf == 1 ? "ON" : "off", Key(L"Tuning", L"CBF_Queue", 0, ini) ? "COPY queue + wait" : "DIRECT prologue");
    }
    if (g_instTbl)
        g_log("CBU: table wrapper at 118E19: CBN %s, CBT %s, stats %s (every %d s), record %d calls after %d s", !g_instCbn ? "-" : g_cbn ? "ON" : "off",
              !g_instCbt ? "-" : g_cbt ? "ON" : "off", g_stats ? "ON" : "off", g_statsSec, g_recWant, g_recDelay);
}

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.iniPath || !info.base) return;
    const wchar_t* ini = info.iniPath;
    {
        const int srt = Key(L"Patches", L"SRT", 0, ini), srtStats = Key(L"Profiler", L"SrtStats", 0, ini);
        if (srt == 1 || srt == 2 || srtStats) StartSrt(info, srt, srtStats);
    }
    const int cbs = Key(L"Patches", L"CBS", 0, ini), cbn = Key(L"Patches", L"CBN", 0, ini), cbt = Key(L"Patches", L"CBT", 0, ini);
    const int stats = Key(L"Profiler", L"CbvStats", 0, ini), rec = Key(L"Profiler", L"CbvRecord", 0, ini);
    if (!cbs && !cbn && !cbt && !stats && rec <= 0 && !Key(L"Patches", L"CBF", 0, ini)) return;
    const uintptr_t b = info.base;
    bool wantCbs = cbs == 1 || cbs == 2, wantCbn = cbn == 1 || cbn == 2, wantCbt = cbt == 1 || cbt == 2;
    const bool fnOk = Known(b, kFlushFn) && (Known(b, kUploadFnV202) || Known(b, kUploadFnDlc2)) && Known(b, kDescFn) &&
                      CallsTo(b, kTblSite, kUpload) && CallsTo(b, kGfxCopy, kMemcpy);
    const bool csOk = Known(b, kCsFn) && CallsTo(b, kCsCopy, kMemcpy);
    if (!fnOk) {
        g_log("CBU: SynFlushCbvTables / SynUploadCbvTable / ShaderVisibleDescRingAlloc are not the game code I know - not installed");
        PSkip_Off("EngineFix", "CBU", cbn ? "CBN" : cbt ? "CBT" : cbs ? "CBS" : Key(L"Patches", L"CBF", 0, ini) ? "CBF" : stats ? "CbvStats" : "CbvRecord");  // #163749
        return;
    }
    if ((wantCbn || wantCbt) && Key(L"GpuOpt", L"CbvMirror", 0, ini) != 0) {
        g_log("CBU: CBN / CBT not installed: [GpuOpt] CbvMirror != 0 (mirror CBVs have their own lifetime)");
        wantCbn = wantCbt = false;
    }
    int cbf = Key(L"Patches", L"CBF", 0, ini);
    if (cbf != 1 && cbf != 2) cbf = 0;
    StartCbfGate(cbf, csOk, ini);
    const bool wantCbf = cbf != 0;
    const bool wantTbl = wantCbs || wantCbf || wantCbn || wantCbt || stats != 0 || rec > 0;  // CBS: the wrapper issues the sfence
    if (!wantCbs && !wantTbl) return;  // (wantTbl covers CBF)
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    uint8_t* page = codepatch::AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!page) {
        g_log("CBU: no executable page within 2 GB of the image - not installed");
        return;
    }
    g_orig = (UploadFn)CallTarget(b, kTblSite);  // #194914: the checked call's own target (CallsTo above) = 118E28, never 0
    g_statsSec = Key(L"Profiler", L"CbvStatsSec", 10, ini) < 2 ? 2 : Key(L"Profiler", L"CbvStatsSec", 10, ini);
    g_cbsFence = Key(L"Tuning", L"CBS_Fence", 1, ini) ? 1u : 0u;
    StartRec(rec, ini);
    StartSwitches(cbs, cbn, cbt, stats, wantCbn, wantCbt);
    StartTbl(b, page, wantTbl, wantCbn, wantCbt);
    bool relays = false;
    if (wantCbs || wantCbf) {
        bool ok = Retarget(b, kGfxCopy, page + 0x20, (const void*)&CbuStreamCopy);
        if (ok && !g_instTbl) ok = false;  // the graphics copies need the wrapper's sfence / CBF its table hook
        const bool okGfx = ok;
        if (ok && csOk) ok = Retarget(b, kCsCopy, page + 0x40, (const void*)&CbuStreamCopyCs);
        relays = ok && csOk;
        g_instCbs = wantCbs && ok;
        if (!g_instCbs) g_cbs = 0;
        if (wantCbs)
            g_log("CBU: CBS streaming copy %s at 118F4D%s (switch %s)", g_instCbs ? "installed" : "NOT installed",
                  csOk ? " + 495AF2" : " (compute 4959EC differs: graphics only)", g_cbs ? "ON" : "off");
        if (wantCbf && !(okGfx && relays)) g_log("CBU: CBF not installed: copy relays not written");
        if (wantCbs && !csOk) PSkip_Off("EngineFix", "CBU CBS compute copy", "CBS");  // #163749: 4959EC differs, graphics only
    }
    StartLog(cbf, ini, wantCbf, relays);
    if (g_instTbl || g_instCbs) {
        if (HANDLE t = CreateThread(nullptr, 0, StatsThread, nullptr, 0, nullptr)) CloseHandle(t);
    }
}

bool WantsSubmits() { return cbvstage::WantsEclHook(); }
bool OnSubmit(ID3D12CommandQueue* q, unsigned n, ID3D12CommandList* const* lists, EclFn next) { return cbvstage::OnEcl(q, n, lists, next); }
void StopSubmits() { cbvstage::Stop(); }

}  // namespace cbvupload
