// readprobe.cpp - RP read probe ([Profiler] ReadProbe, measurement only) + EP event pool ([Patches] EP). See readprobe.h and
// notes\loading-ally-fixed.md 8. Every hook calls the original import with the original arguments and returns its result,
// except EP's two event hooks (pool hit / pool return), which are exact by construction (readprobe.h).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include <tlhelp32.h>
#include "../shared/gamerva.h"
#include "../Nioh3EngineFix/src/hookpatch.h"
#include <intrin.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>

#include "loadstats.h"
#include "loadwin.h"
#include "readhook.h"
#include "readprobe.h"
#include "read_sites.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace readprobe {
namespace {

// ---- v2.02 addresses (RVAs). Sources: notes\loading-ally-fixed.md 8.1, re\symbols\incoming\read-renames.tsv ----
using loadwin::kGm58A;
using loadwin::kGmFrames;
using readsites::kIatReadFile;
using readsites::kIatReadFileEx;
constexpr uint32_t kIatCreateEventA = 0x38E25C8;
constexpr uint32_t kIatCloseHandle = 0x38E2390, kIatWfmo = 0x38E25D0;
constexpr uint32_t kEvCreate = 0x311EE1;  // FileReqAlloc 311E50: CreateEventA(NULL, TRUE, FALSE, NULL) per OVERLAPPED
constexpr uint32_t kEvClose = 0x311F89;   // FileReqFree 311F58: CloseHandle(event[i]) after FileReqWaitAll
constexpr uint32_t kWfmo = 0x3127A1;      // FileReqWaitAll 312754: WaitForMultipleObjects(n, events, TRUE, INFINITE)
constexpr uint32_t kCacheCall = 0x198357C, kCacheFn = 0x2F77A6C;  // E8 -> FsReadCacheLookup (5 args, eax > 0 = hit)
// EP preconditions: the CreateEventA argument setup (r9d = 0 name, r8d = 0 not signalled, ecx = 0 no SA, edx = 1 manual)
// and FileReqFree's call of FileReqWaitAll before its CloseHandle loop.
constexpr uint32_t kEvArgs = 0x311ED5;
constexpr uint8_t kEvArgBytes[12] = {0x45, 0x33, 0xC9, 0x45, 0x33, 0xC0, 0x33, 0xC9, 0x41, 0x8D, 0x51, 0x01};
constexpr uint32_t kFreeWaitCall = 0x311F6F, kWaitAll = 0x312754;

constexpr int kNSites = readsites::kN;  // 13 ReadFile + ReadFileEx (last); index = site number in logs and traces
constexpr const readsites::Site* kRS = readsites::kSites;

// ---- counters: monotonic since start; a window = the difference of two snapshots ----
constexpr int kCls = 24, kSz = 4, kDur = 5, kLoc = 5;
enum Loc { kReread, kSeq, kNear, kInblk, kFar };
enum SF { fCalls, fBytes, fTicks, fOvl, fPend, fErr, fFp, fSyncH, fSz0, fDur0 = fSz0 + kSz, fLoc0 = fDur0 + kDur, fNoLoc = fLoc0 + kLoc,
          fInflG, fInflH, fCls0, fN = fCls0 + kCls };
enum GF { gCr, gCrT, gCl, gClT, gWf, gWfT, gEpHit, gEpPut, gEpClose, gUntracked, gClsRd0, gClsRdT0 = gClsRd0 + kCls,
          gClsWf0 = gClsRdT0 + kCls, gClsWfT0 = gClsWf0 + kCls, gN = gClsWfT0 + kCls };
std::atomic<uint64_t> g_sv[kNSites][fN];
std::atomic<uint64_t> g_gv[gN];
std::atomic<uint32_t> g_inflMax[kNSites];
std::atomic<uint32_t> g_inflight{0};
volatile uint64_t* g_cacheCalls = nullptr;  // in the R3 thunk (asm lock inc)
volatile uint64_t* g_cacheHits = nullptr;

inline void Add(std::atomic<uint64_t>& a, uint64_t v = 1) { a.fetch_add(v, std::memory_order_relaxed); }

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;
int g_mode = 0;          // ReadProbe 0/1/2/3 (3 = 2 + 60 s play windows outside 58A, #148899)
DWORD g_mainTid = 0;     // earliest-created thread of the process = the game main thread (tagged "MAIN")
bool g_rp = false;       // probe hooks live
bool g_ep = false;       // EP live
double g_usPerTick = 0;  // microseconds per QPC tick
uint64_t g_qpcFreq = 0;
wchar_t g_iniDir[MAX_PATH] = {0};

using loadwin::Qpc;

// ---- thread pool of the calling thread (GetThreadDescription "KIDSTS[s%d:<pool>]"), cached in a TLS slot ----
using GetThrDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
GetThrDescFn g_getDesc = nullptr;
DWORD g_tls = TLS_OUT_OF_INDEXES;
SRWLOCK g_clLock = SRWLOCK_INIT;
char g_clName[kCls][24] = {"other"};
std::atomic<int> g_nCl{1};
std::atomic<uint32_t> g_clThreads[kCls];

int ThreadClass() {  // may change the last-error value: callers restore it
    if (g_tls == TLS_OUT_OF_INDEXES) return 0;
    if (void* v = TlsGetValue(g_tls)) return (int)(uintptr_t)v - 1;
    char nm[24] = "unnamed";
    PWSTR d = nullptr;
    if (g_mainTid && GetCurrentThreadId() == g_mainTid) strcpy_s(nm, "MAIN");
    else if (g_getDesc && SUCCEEDED(g_getDesc(GetCurrentThread(), &d)) && d) {
        const wchar_t* s = d;
        const wchar_t* b = wcschr(d, L'[');
        const wchar_t* c = b ? wcschr(b, L':') : nullptr;
        if (c) s = c + 1;
        size_t j = 0;
        for (; s[j] && s[j] != L']' && j < sizeof(nm) - 1; ++j) nm[j] = s[j] < 128 && s[j] > 32 ? (char)s[j] : '_';
        nm[j] = 0;
        if (!j) strcpy_s(nm, "unnamed");
        LocalFree(d);
    }
    int idx = 0;
    AcquireSRWLockExclusive(&g_clLock);
    const int n = g_nCl.load(std::memory_order_relaxed);
    for (int i = 1; i < n; ++i)
        if (!strcmp(g_clName[i], nm)) { idx = i; break; }
    if (!idx && n < kCls) {
        strcpy_s(g_clName[n], nm);
        idx = n;
        g_nCl.store(n + 1, std::memory_order_release);
    }
    ReleaseSRWLockExclusive(&g_clLock);
    g_clThreads[idx].fetch_add(1, std::memory_order_relaxed);
    TlsSetValue(g_tls, (void*)(uintptr_t)(idx + 1));
    return idx;
}

// ---- per-handle table (4096 slots, open addressing, never shrinks; path re-read on first use in every window) ----
constexpr int kHBits = 12, kHSlots = 1 << kHBits;
struct HEnt {
    std::atomic<uintptr_t> h;
    std::atomic<uint32_t> win;       // window id the path/size/mode were read for
    std::atomic<uint32_t> inflight;  // threads inside a read on this handle
    std::atomic<uint32_t> siteMask;  // sites that read it in the current window
    std::atomic<long> lk;            // guards the fields below
    char name[56];
    uint64_t size;
    uint8_t sync;  // 1 synchronous handle, 0 overlapped, 2 unknown
    uint64_t lastEnd;
    uint64_t rrOff[8];
    uint32_t rrN[8];
    uint32_t blk[8];
    uint8_t bpos, rpos;
    std::atomic<uint64_t> wCalls, wBytes, wTicks;
};
HEnt g_h[kHSlots];
std::atomic<uint32_t> g_winId{1};

using NtQifFn = LONG(NTAPI*)(HANDLE, void*, void*, ULONG, int);
using NtResetFn = LONG(NTAPI*)(HANDLE, LONG*);
NtQifFn g_ntQif = nullptr;
NtResetFn g_ntReset = nullptr;

SRWLOCK g_bigLock = SRWLOCK_INIT;
wchar_t g_bigPath[520] = {0};  // biggest file read so far (calibration target)
uint64_t g_bigSize = 0;

void Lock(HEnt& e) {
    while (e.lk.exchange(1, std::memory_order_acquire)) _mm_pause();
}
void Unlock(HEnt& e) { e.lk.store(0, std::memory_order_release); }

void QueryHandle(HEnt& e, HANDLE h) {
    wchar_t p[520];
    char nm[56] = "?";
    const DWORD n = GetFinalPathNameByHandleW(h, p, 520, 0);
    if (n && n < 520) {
        const wchar_t* t = p + n;
        for (int sl = 0; t > p; --t)
            if (t[-1] == L'\\' && ++sl == 2) break;  // "<dir>\<file>"
        WideCharToMultiByte(CP_UTF8, 0, t, -1, nm, (int)sizeof(nm), nullptr, nullptr);
        nm[sizeof(nm) - 1] = 0;
    }
    FILE_STANDARD_INFO fsi{};
    const uint64_t size = GetFileInformationByHandleEx(h, FileStandardInfo, &fsi, sizeof(fsi)) ? (uint64_t)fsi.EndOfFile.QuadPart : 0;
    uint8_t sync = 2;
    ULONG mode = 0;
    struct { void* st; ULONG_PTR info; } iosb{};
    if (g_ntQif && g_ntQif(h, &iosb, &mode, sizeof(mode), 16 /* FileModeInformation */) >= 0)
        sync = (mode & 0x30) ? 1 : 0;  // FILE_SYNCHRONOUS_IO_ALERT | _NONALERT
    Lock(e);
    memcpy(e.name, nm, sizeof(nm));
    e.size = size;
    e.sync = sync;
    e.lastEnd = ~0ull;
    for (int i = 0; i < 8; ++i) { e.rrOff[i] = ~0ull; e.rrN[i] = 0; e.blk[i] = ~0u; }
    e.bpos = e.rpos = 0;
    Unlock(e);
    if (n && n < 520 && size > g_bigSize) {
        AcquireSRWLockExclusive(&g_bigLock);
        if (size > g_bigSize) {
            g_bigSize = size;
            wcscpy_s(g_bigPath, p);
        }
        ReleaseSRWLockExclusive(&g_bigLock);
    }
}

int HandleSlot(HANDLE h) {
    const uintptr_t k = (uintptr_t)h;
    if (!k || h == INVALID_HANDLE_VALUE) return -1;
    uint32_t i = (uint32_t)(((uint64_t)(k >> 2) * 0x9E3779B97F4A7C15ull) >> (64 - kHBits));
    for (int probe = 0; probe < 64; ++probe, i = (i + 1) & (kHSlots - 1)) {
        HEnt& e = g_h[i];
        uintptr_t cur = e.h.load(std::memory_order_acquire);
        if (!cur && e.h.compare_exchange_strong(cur, k)) cur = k;
        if (cur != k) continue;
        const uint32_t w = g_winId.load(std::memory_order_relaxed);
        uint32_t ew = e.win.load(std::memory_order_relaxed);
        if (ew != w && e.win.compare_exchange_strong(ew, w)) QueryHandle(e, h);
        return (int)i;
    }
    Add(g_gv[gUntracked]);
    return -1;
}

// reread (same offset + size among the last 8) > seq (offset = last end) > near (< 64 KiB away) > inblk (its 64 KiB block is
// one of the last 8) > far.
int Classify(HEnt& e, uint64_t off, uint32_t n) {
    Lock(e);
    int c = kFar;
    bool rr = false;
    for (int i = 0; i < 8; ++i) rr |= e.rrOff[i] == off && e.rrN[i] == n;
    const uint32_t b = (uint32_t)(off >> 16);
    if (rr) c = kReread;
    else if (off == e.lastEnd) c = kSeq;
    else if (e.lastEnd != ~0ull && (off > e.lastEnd ? off - e.lastEnd : e.lastEnd - off) < 0x10000) c = kNear;
    else
        for (int i = 0; i < 8; ++i)
            if (e.blk[i] == b) { c = kInblk; break; }
    e.lastEnd = off + n;
    const uint32_t b1 = (uint32_t)((off + (n ? n - 1 : 0)) >> 16);
    for (uint32_t x = b; x <= b1 && x - b < 8; ++x) {
        if (e.blk[(e.bpos + 7) & 7] == x) continue;
        e.blk[e.bpos] = x;
        e.bpos = (uint8_t)((e.bpos + 1) & 7);
    }
    e.rrOff[e.rpos] = off;
    e.rrN[e.rpos] = n;
    e.rpos = (uint8_t)((e.rpos + 1) & 7);
    Unlock(e);
    return c;
}

// ---- RP=2 trace: 32-byte records in a 32 MB ring ----
#pragma pack(push, 1)
struct Rec {
    uint64_t t0, off;
    uint32_t n, us;
    uint16_t slot;
    uint8_t site, flags, cls, inflG, inflH, loc;
};
#pragma pack(pop)
static_assert(sizeof(Rec) == 32, "trace record");
constexpr uint64_t kTrN = 1u << 20;
Rec* g_tr = nullptr;
std::atomic<uint64_t> g_trIdx{0};

// ---- probe half of the read hooks (the hooks themselves: readhook.cpp) ----
using Pre = ReadPre;

void Begin(HANDLE h, LPOVERLAPPED ov, Pre& p) {
    p.cls = ThreadClass();
    p.slot = HandleSlot(h);
    p.fp = !ov;
    if (ov) {
        p.off = (uint64_t)ov->Offset | (uint64_t)ov->OffsetHigh << 32;
    } else {  // synchronous read at the file pointer (save data, small readers)
        LARGE_INTEGER z{}, c{};
        p.off = SetFilePointerEx(h, z, &c, FILE_CURRENT) ? (uint64_t)c.QuadPart : ~0ull;
    }
    p.inflG = g_inflight.fetch_add(1, std::memory_order_relaxed);
    p.inflH = p.slot >= 0 ? g_h[p.slot].inflight.fetch_add(1, std::memory_order_relaxed) : 0;
}

// End part: overlapped / file-pointer / failed or pending read -> site counters + trace flags
__forceinline void RpEndFlags(std::atomic<uint64_t>* v, const Pre& p, bool ov, BOOL r, DWORD le, uint8_t& fl) {
    if (ov) { Add(v[fOvl]); fl |= 1; }
    if (p.fp) { Add(v[fFp]); fl |= 8; }
    if (!r) {
        const bool pend = le == ERROR_IO_PENDING;
        Add(v[pend ? fPend : fErr]);
        fl |= pend ? 2 : 4;
    }
}

// End part: per-handle counters, the read's location class and the handle's in-flight count
__forceinline void RpEndHandle(std::atomic<uint64_t>* v, int s, const Pre& p, DWORD n, const uint64_t dt, uint8_t& fl, int& loc) {
    if (p.slot >= 0) {
        HEnt& e = g_h[p.slot];
        if (e.sync == 1) { Add(v[fSyncH]); fl |= 16; }
        if (p.off != ~0ull) loc = Classify(e, p.off, n);
        Add(e.wCalls);
        Add(e.wBytes, n);
        Add(e.wTicks, dt);
        e.siteMask.fetch_or(1u << s, std::memory_order_relaxed);
        e.inflight.fetch_sub(1, std::memory_order_relaxed);
    }
}

// End part: one trace record in the ring (when tracing is on)
__forceinline void RpEndTrace(int s, const Pre& p, DWORD n, uint64_t t0, const double us, const uint8_t fl, const int loc) {
    if (g_tr) {
        Rec& rc = g_tr[g_trIdx.fetch_add(1, std::memory_order_relaxed) & (kTrN - 1)];
        rc.t0 = t0;
        rc.off = p.off;
        rc.n = n;
        rc.us = us > 4e9 ? 0xFFFFFFFFu : (uint32_t)us;
        rc.slot = (uint16_t)(p.slot < 0 ? 0xFFFF : p.slot);
        rc.site = (uint8_t)s;
        rc.flags = fl;
        rc.cls = (uint8_t)p.cls;
        rc.inflG = (uint8_t)(p.inflG > 255 ? 255 : p.inflG);
        rc.inflH = (uint8_t)(p.inflH > 255 ? 255 : p.inflH);
        rc.loc = (uint8_t)loc;
    }
}

void End(int s, const Pre& p, DWORD n, bool ov, BOOL r, DWORD le, uint64_t t0, uint64_t t1) {
    std::atomic<uint64_t>* v = g_sv[s];
    const uint64_t dt = t1 - t0;
    const double us = (double)dt * g_usPerTick;
    Add(v[fCalls]);
    Add(v[fBytes], n);
    Add(v[fTicks], dt);
    uint8_t fl = 0;
    RpEndFlags(v, p, ov, r, le, fl);
    Add(v[fSz0 + (n <= 1024 ? 0 : n <= 4096 ? 1 : n <= 65536 ? 2 : 3)]);
    Add(v[fDur0 + (us < 8 ? 0 : us < 32 ? 1 : us < 128 ? 2 : us < 512 ? 3 : 4)]);
    int loc = 255;
    RpEndHandle(v, s, p, n, dt, fl, loc);
    Add(v[loc == 255 ? fNoLoc : fLoc0 + loc]);
    Add(v[fInflG], p.inflG);
    Add(v[fInflH], p.inflH);
    const uint32_t ig = p.inflG + 1;
    uint32_t m = g_inflMax[s].load(std::memory_order_relaxed);
    while (ig > m && !g_inflMax[s].compare_exchange_weak(m, ig, std::memory_order_relaxed)) {}
    Add(v[fCls0 + p.cls], dt);
    Add(g_gv[gClsRd0 + p.cls]);
    Add(g_gv[gClsRdT0 + p.cls], dt);
    g_inflight.fetch_sub(1, std::memory_order_relaxed);
    RpEndTrace(s, p, n, t0, us, fl, loc);
}

}  // namespace

void ReadBegin(void* h, void* ov, ReadPre& p) { Begin((HANDLE)h, (LPOVERLAPPED)ov, p); }
void ReadEnd(int site, const ReadPre& p, unsigned long n, bool ov, int r, unsigned long le, uint64_t t0, uint64_t t1) {
    End(site, p, n, ov, r, le, t0, t1);
}

namespace {

// ---- EP event pool + R2 event hooks ----
constexpr int kEpCap = 4096;
HANDLE g_epPool[kEpCap];
int g_epN = 0;
SRWLOCK g_epLock = SRWLOCK_INIT;

HANDLE EpGet() {
    HANDLE h = nullptr;
    AcquireSRWLockExclusive(&g_epLock);
    if (g_epN) h = g_epPool[--g_epN];
    ReleaseSRWLockExclusive(&g_epLock);
    return h;
}

// Takes the event into the pool only if it was signalled (=> no read pending on it) and is now reset; else false (the
// caller closes it for real, as stock). NtResetEvent leaves the Win32 last-error value alone.
bool EpPut(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE || !g_ntReset) return false;
    LONG prev = 0;
    if (g_ntReset(h, &prev) < 0 || prev != 1) return false;
    AcquireSRWLockExclusive(&g_epLock);
    const bool ok = g_epN < kEpCap;
    if (ok) g_epPool[g_epN++] = h;
    ReleaseSRWLockExclusive(&g_epLock);
    return ok;
}

using CreateEvAFn = HANDLE(WINAPI*)(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCSTR);
using CloseFn = BOOL(WINAPI*)(HANDLE);
using WfmoFn = DWORD(WINAPI*)(DWORD, const HANDLE*, BOOL, DWORD);

HANDLE WINAPI HkCreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, LPCSTR name) {
    const uint64_t t0 = g_rp ? Qpc() : 0;
    HANDLE h = g_ep ? EpGet() : nullptr;
    if (h) {
        Add(g_gv[gEpHit]);
        SetLastError(ERROR_SUCCESS);
    } else {
        h = (*reinterpret_cast<CreateEvAFn*>(g_base + Grva(kIatCreateEventA)))(sa, manual, initial, name);
    }
    if (g_rp) {
        const uint64_t t1 = Qpc();
        Add(g_gv[gCr]);
        Add(g_gv[gCrT], t1 - t0);
    }
    return h;
}

BOOL WINAPI HkCloseEvent(HANDLE h) {
    const uint64_t t0 = g_rp ? Qpc() : 0;
    BOOL r;
    if (g_ep && EpPut(h)) {
        r = TRUE;
        Add(g_gv[gEpPut]);
    } else {
        r = (*reinterpret_cast<CloseFn*>(g_base + Grva(kIatCloseHandle)))(h);
        if (g_ep) Add(g_gv[gEpClose]);
    }
    if (g_rp) {
        const uint64_t t1 = Qpc();
        Add(g_gv[gCl]);
        Add(g_gv[gClT], t1 - t0);
    }
    return r;
}

DWORD WINAPI HkWfmo(DWORD n, const HANDLE* hs, BOOL all, DWORD ms) {
    const uint64_t t0 = Qpc();
    const DWORD r = (*reinterpret_cast<WfmoFn*>(g_base + Grva(kIatWfmo)))(n, hs, all, ms);
    const uint64_t dt = Qpc() - t0;
    const DWORD le = GetLastError();
    const int c = ThreadClass();
    Add(g_gv[gWf]);
    Add(g_gv[gWfT], dt);
    Add(g_gv[gClsWf0 + c]);
    Add(g_gv[gClsWfT0 + c], dt);
    SetLastError(le);
    return r;
}

// ---- patching: the shared call-site unit (hookpatch.h, M3 I-F1); this page also carries readfix's open/close hooks ----
hookpatch::ThunkPage g_page;

// FF 15 [iat] -> E8 save-thunk + NOP. 0 ok, 1 bytes differ (other build / another hook owns it), 2 no room / not atomic.
int HookIatCall(uint32_t rva, uint32_t iat, const void* hook, int stackArgs = 1) {
    const uint32_t srva = Grva(rva), irva = Grva(iat);
    if (!srva || !irva) return 1;
    return hookpatch::HookIatCall(g_page, (uint8_t*)(g_base + srva), g_base + irva, hook, stackArgs);
}

// R3: E8 FsReadCacheLookup -> E8 counting thunk (g_cacheCalls / g_cacheHits live in its slot).
int HookCacheCall() {
    const uint32_t crva = Grva(kCacheCall), frva = Grva(kCacheFn);
    if (!crva || !frva) return 1;
    uint8_t* p = (uint8_t*)(g_base + crva);
    if (!hookpatch::IsCallTo(p, g_base + frva)) return 1;
    return hookpatch::CallSite(p, hookpatch::CountingCallThunk(g_page, (const void*)(g_base + frva), &g_cacheCalls, &g_cacheHits), 5);
}

// ---- sampler: 58A windows, calibration, logs ----
using loadwin::SafeCopy;
using loadwin::Rd;

struct Snap {
    uint64_t s[kNSites][fN];
    uint64_t g[gN];
    uint64_t cacheC, cacheH, qpc;
};
void TakeSnap(Snap& o) {
    for (int i = 0; i < kNSites; ++i)
        for (int f = 0; f < fN; ++f) o.s[i][f] = g_sv[i][f].load(std::memory_order_relaxed);
    for (int f = 0; f < gN; ++f) o.g[f] = g_gv[f].load(std::memory_order_relaxed);
    o.cacheC = g_cacheCalls ? *g_cacheCalls : 0;
    o.cacheH = g_cacheHits ? *g_cacheHits : 0;
    o.qpc = Qpc();
}

struct Mini {  // 1 s totals for the work-end split
    uint64_t qpc, calls, bytes, ticks, wfT, cr;
};
constexpr int kMini = 1800;
Mini g_mini[kMini];
int g_nMini = 0;
Mini TakeMini() {
    Mini m{Qpc(), 0, 0, 0, g_gv[gWfT].load(), g_gv[gCr].load()};
    for (int i = 0; i < kNSites; ++i) {
        m.calls += g_sv[i][fCalls].load();
        m.bytes += g_sv[i][fBytes].load();
        m.ticks += g_sv[i][fTicks].load();
    }
    return m;
}

Snap g_s0, g_s1;
bool g_open = false;
bool g_play = false;  // the open window is a play window (ReadProbe 3), not a 58A load window
int g_winN = 0;
uint64_t g_trOpen = 0;
constexpr double kMB = 1024.0 * 1024.0;

double Pct(uint64_t a, uint64_t b) { return b ? 100.0 * (double)a / (double)b : 0.0; }

void LogMiniSpan(const char* label, const Mini& a, const Mini& b) {
    const double sec = (double)(b.qpc - a.qpc) / (double)g_qpcFreq;
    g_log("ReadProbe #%d %s %.1f s: %llu calls, %.0f MB, in-call %.2f thread-s, WFMO %.2f thread-s, CreateEventA %llu", g_winN, label,
          sec, (unsigned long long)(b.calls - a.calls), (double)(b.bytes - a.bytes) / kMB,
          (double)(b.ticks - a.ticks) * g_usPerTick / 1e6, (double)(b.wfT - a.wfT) * g_usPerTick / 1e6,
          (unsigned long long)(b.cr - a.cr));
}

void OpenWindow(bool play = false) {
    g_open = true;
    g_play = play;
    ++g_winN;
    g_winId.fetch_add(1);
    for (HEnt& e : g_h) {
        if (!e.h.load(std::memory_order_relaxed)) continue;
        e.wCalls = 0;
        e.wBytes = 0;
        e.wTicks = 0;
        e.siteMask = 0;
    }
    for (auto& m : g_inflMax) m = 0;
    TakeSnap(g_s0);
    g_trOpen = g_trIdx.load();
    g_nMini = 0;
    g_mini[g_nMini++] = TakeMini();
}

void FlushTrace(uint64_t trEnd) {
    uint64_t from = g_trOpen;
    const uint64_t dropped = trEnd - from > kTrN ? trEnd - from - kTrN : 0;
    from += dropped;
    wchar_t path[MAX_PATH + 64];
    swprintf_s(path, L"%sNioh3EngineFix_reads_%d.bin", g_iniDir, g_winN);
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        g_log("ReadProbe #%d trace: cannot write %ls (error %lu)", g_winN, path, GetLastError());
        return;
    }
    struct {
        char magic[8];
        uint64_t qpcFreq, qpcOpen, count, dropped;
        uint32_t recSize, window;
    } hdr = {{'R', 'P', 'T', 'R', 'A', 'C', 'E', '1'}, g_qpcFreq, g_s0.qpc, trEnd - from, dropped, (uint32_t)sizeof(Rec), (uint32_t)g_winN};
    DWORD w = 0;
    WriteFile(f, &hdr, sizeof(hdr), &w, nullptr);
    for (uint64_t i = from; i < trEnd;) {  // contiguous runs of the ring
        const uint64_t at = i & (kTrN - 1), run = (trEnd - i) < (kTrN - at) ? (trEnd - i) : (kTrN - at);
        const uint64_t chunk = run > 65536 ? 65536 : run;
        WriteFile(f, &g_tr[at], (DWORD)(chunk * sizeof(Rec)), &w, nullptr);
        i += chunk;
    }
    CloseHandle(f);
    swprintf_s(path, L"%sNioh3EngineFix_reads_%d.txt", g_iniDir, g_winN);
    FILE* t = nullptr;
    if (_wfopen_s(&t, path, L"w") == 0 && t) {
        fprintf(t, "# ReadProbe trace #%d: header {char[8] 'RPTRACE1', u64 qpcFreq, u64 qpcOpen, u64 count, u64 dropped, u32 recSize, u32 "
                   "window} then count x 32-byte records {u64 qpc, u64 offset (~0 unknown), u32 size, u32 us, u16 handle slot (FFFF none), "
                   "u8 site, u8 flags (1 OVERLAPPED arg, 2 pending, 4 error, 8 file-pointer offset, 16 synchronous handle), u8 pool, "
                   "u8 in-flight global, u8 in-flight same handle, u8 locality (0 reread 1 seq 2 near 3 inblk 4 far 255 none)}\n", g_winN);
        for (int i = 0; i < kNSites; ++i) fprintf(t, "site\t%d\t%X%s\n", i, kRS[i].rva, i == kNSites - 1 ? "\tReadFileEx" : "");
        for (int i = 0; i < g_nCl.load(); ++i) fprintf(t, "pool\t%d\t%s\n", i, g_clName[i]);
        for (int i = 0; i < kHSlots; ++i)
            if (g_h[i].h.load()) fprintf(t, "handle\t%d\t%d\t%llu\t%s\n", i, g_h[i].sync, (unsigned long long)g_h[i].size, g_h[i].name);
        fclose(t);
    }
    g_log("ReadProbe #%d trace: %llu records (%llu dropped) -> %ls", g_winN, (unsigned long long)(trEnd - from),
          (unsigned long long)dropped, path);
}

// CloseWindow helpers (split #161740)
template <class DS>
void CwLogSite(const DS& dS, int s, uint64_t c, int nCl) {
    char thr[160] = {0};
    size_t tl = 0;
    bool used[kCls] = {};
    for (int r = 0; r < 3; ++r) {  // top 3 pools by in-call time
        int best = -1;
        for (int ci = 0; ci < nCl; ++ci)
            if (!used[ci] && dS(s, fCls0 + ci) && (best < 0 || dS(s, fCls0 + ci) > dS(s, fCls0 + best))) best = ci;
        if (best < 0) break;
        used[best] = true;
        tl += (size_t)snprintf(thr + tl, sizeof(thr) - tl, "%s%s %.0f %%", tl ? " " : "", g_clName[best],
                               Pct(dS(s, fCls0 + best), dS(s, fTicks)));
    }
    int handles = 0;
    for (const HEnt& e : g_h)
        if (e.siteMask.load(std::memory_order_relaxed) & (1u << s)) ++handles;
    const uint64_t locN = c - dS(s, fNoLoc);
    g_log("ReadProbe #%d site %X%s: %llu calls, %.0f MB, in-call %.2f s (avg %.0f us) | thr %s | handles %d, sync-handle %.0f %% | "
          "ovl-api %.0f %% pending %.0f %% err %llu fp-offset %.0f %% | size <=1K %.0f %% 1-4K %.0f %% 4-64K %.0f %% >64K %.0f %% | "
          "us <8 %.0f %% 8-32 %.0f %% 32-128 %.0f %% 128-512 %.0f %% >512 %.0f %% | seq %.0f %% near %.0f %% inblk %.0f %% "
          "reread %.0f %% far %.0f %% | inflight global avg %.1f max %u, same-handle avg %.1f",
          g_winN, kRS[s].rva, s == kNSites - 1 ? " (ReadFileEx)" : "", (unsigned long long)c, (double)dS(s, fBytes) / kMB,
          (double)dS(s, fTicks) * g_usPerTick / 1e6, (double)dS(s, fTicks) * g_usPerTick / (double)c, thr[0] ? thr : "-", handles,
          Pct(dS(s, fSyncH), c), Pct(dS(s, fOvl), c), Pct(dS(s, fPend), c), (unsigned long long)dS(s, fErr), Pct(dS(s, fFp), c),
          Pct(dS(s, fSz0), c), Pct(dS(s, fSz0 + 1), c), Pct(dS(s, fSz0 + 2), c), Pct(dS(s, fSz0 + 3), c), Pct(dS(s, fDur0), c),
          Pct(dS(s, fDur0 + 1), c), Pct(dS(s, fDur0 + 2), c), Pct(dS(s, fDur0 + 3), c), Pct(dS(s, fDur0 + 4), c),
          Pct(dS(s, fLoc0 + kSeq), locN), Pct(dS(s, fLoc0 + kNear), locN), Pct(dS(s, fLoc0 + kInblk), locN),
          Pct(dS(s, fLoc0 + kReread), locN), Pct(dS(s, fLoc0 + kFar), locN), (double)dS(s, fInflG) / (double)c,
          g_inflMax[s].load(), (double)dS(s, fInflH) / (double)c);
}
void CwLogFiles() {
    int top[8];
    int nTop = 0;
    for (int i = 0; i < kHSlots; ++i) {
        const uint64_t t = g_h[i].wTicks.load(std::memory_order_relaxed);
        if (!t) continue;
        int at = nTop < 8 ? nTop++ : 8;
        while (at > 0 && g_h[top[at - 1]].wTicks.load(std::memory_order_relaxed) < t) {
            if (at < 8) top[at] = top[at - 1];
            --at;
        }
        if (at < 8) top[at] = i;
    }
    char files[1024] = {0};
    size_t fl = 0;
    for (int k = 0; k < nTop && fl < sizeof(files) - 128; ++k) {
        const HEnt& e = g_h[top[k]];
        fl += (size_t)snprintf(files + fl, sizeof(files) - fl, "%s%s %s %.2f s %llu calls %.0f MB", k ? " | " : "", e.name,
                               e.sync == 1 ? "sync" : e.sync == 0 ? "ovl" : "?", (double)e.wTicks.load() * g_usPerTick / 1e6,
                               (unsigned long long)e.wCalls.load(), (double)e.wBytes.load() / kMB);
    }
    if (nTop) g_log("ReadProbe #%d files (top %d by in-call s): %s", g_winN, nTop, files);
}
template <class DG>
void CwLogThreads(const DG& dG, int nCl, double sec) {
    char thr[1024] = {0};
    size_t tl = 0;
    for (int ci = 0; ci < nCl && tl < sizeof(thr) - 96; ++ci) {
        const uint64_t rt = dG(gClsRdT0 + ci), wt = dG(gClsWfT0 + ci);
        if (!rt && !wt) continue;
        const uint32_t nt = g_clThreads[ci].load();
        const double denom = (double)(nt ? nt : 1) * sec * 1e6;
        tl += (size_t)snprintf(thr + tl, sizeof(thr) - tl, "%s%s x%u ReadFile %.0f %% (%llu) + WFMO %.0f %% (%llu)", tl ? " | " : "",
                               g_clName[ci], nt, 100.0 * (double)rt * g_usPerTick / denom, (unsigned long long)dG(gClsRd0 + ci),
                               100.0 * (double)wt * g_usPerTick / denom, (unsigned long long)dG(gClsWf0 + ci));
    }
    if (tl) g_log("ReadProbe #%d threads (share of each pool's thread-time in the window): %s", g_winN, thr);
}
void CwLogSplit(const Snap& a, const Snap& b) {
    const uint64_t we = loadstats::LastFailEvalQpc();
    if (we > a.qpc && we < b.qpc && g_nMini > 0) {
        int k = 0;
        while (k + 1 < g_nMini && g_mini[k + 1].qpc <= we) ++k;
        Mini end = TakeMini();
        end.qpc = b.qpc;
        char lab[64];
        snprintf(lab, sizeof(lab), "split [set->work end %+.1f s]", (double)(we - a.qpc) / (double)g_qpcFreq);
        LogMiniSpan(lab, g_mini[0], g_mini[k]);
        LogMiniSpan("split [work end->clear]", g_mini[k], end);
    }
}
void CloseWindow() {
    g_open = false;
    if (g_play) g_log("ReadProbe #%d is a PLAY window (58A clear, ReadProbe 3)", g_winN);
    TakeSnap(g_s1);
    const uint64_t trEnd = g_trIdx.load();
    const Snap& a = g_s0;
    const Snap& b = g_s1;
    const double sec = (double)(b.qpc - a.qpc) / (double)g_qpcFreq;
    const int nCl = g_nCl.load();
    // sites, by in-call time
    int order[kNSites];
    for (int i = 0; i < kNSites; ++i) order[i] = i;
    auto dS = [&](int s, int f) { return b.s[s][f] - a.s[s][f]; };
    for (int i = 0; i < kNSites; ++i)
        for (int j = i + 1; j < kNSites; ++j)
            if (dS(order[j], fTicks) > dS(order[i], fTicks)) { const int x = order[i]; order[i] = order[j]; order[j] = x; }
    uint64_t totC = 0, totB = 0, totT = 0;
    for (int k = 0; k < kNSites; ++k) {
        const int s = order[k];
        const uint64_t c = dS(s, fCalls);
        totC += c;
        totB += dS(s, fBytes);
        totT += dS(s, fTicks);
        if (!c) continue;
        CwLogSite(dS, s, c, nCl);
    }
    // top 8 files by in-call time
    CwLogFiles();
    auto dG = [&](int f) { return b.g[f] - a.g[f]; };
    auto avgUs = [&](int t, int n) { return dG(n) ? (double)dG(t) * g_usPerTick / (double)dG(n) : 0.0; };
    g_log("ReadProbe #%d events: CreateEventA %llu (avg %.1f us), CloseHandle %llu (avg %.1f us), WFMO %llu (avg %.0f us, %.2f "
          "thread-s) | EP %s: pool hits %llu, returned %llu, really closed %llu | game cache calls %llu hits %llu",
          g_winN, (unsigned long long)dG(gCr), avgUs(gCrT, gCr), (unsigned long long)dG(gCl), avgUs(gClT, gCl),
          (unsigned long long)dG(gWf), avgUs(gWfT, gWf), (double)dG(gWfT) * g_usPerTick / 1e6, g_ep ? "on" : "off",
          (unsigned long long)dG(gEpHit), (unsigned long long)dG(gEpPut), (unsigned long long)dG(gEpClose),
          (unsigned long long)(b.cacheC - a.cacheC), (unsigned long long)(b.cacheH - a.cacheH));
    CwLogThreads(dG, nCl, sec);
    g_log("ReadProbe #%d total %.1f s: %llu calls, %.0f MB, in-call %.2f thread-s, untracked handles %llu", g_winN, sec,
          (unsigned long long)totC, (double)totB / kMB, (double)totT * g_usPerTick / 1e6, (unsigned long long)dG(gUntracked));
    // split at the work end (LoadGates' last failing evaluation), 1 s resolution
    CwLogSplit(a, b);
    if (g_tr) FlushTrace(trEnd);
}

// Calibrate helpers (split #161740)
void CalibPath(wchar_t (&path)[520]) {
    AcquireSRWLockShared(&g_bigLock);
    wcscpy_s(path, g_bigPath);
    ReleaseSRWLockShared(&g_bigLock);
    if (!path[0]) {
        GetModuleFileNameW(nullptr, path, 400);
        if (wchar_t* sl = wcsrchr(path, L'\\')) wcscpy_s(sl + 1, 520 - (size_t)(sl + 1 - path), L"package\\root.rdb");
    }
}
template <class Stop, class RdS>
void CalibFirstTouch(const Stop& stop, const RdS& rdS, uint64_t size, double (&unc)[3], const DWORD (&usz)[3], bool& uncDone) {
    if (!stop() && size >= (64ull << 20)) {  // 32 first-touch offsets per size, 1 MiB-aligned, spread over the file
        uint64_t x = Qpc() | 1;
        for (int k = 0; k < 3; ++k) {
            double v[32];
            for (int i = 0; i < 32; ++i) {
                x ^= x << 13; x ^= x >> 7; x ^= x << 17;
                const uint64_t off = ((x % (size - (1ull << 20))) & ~0xFFFFFull) + 4096ull * (uint64_t)k;
                v[i] = rdS(off, usz[k]);
            }
            for (int i = 0; i < 32; ++i)  // median
                for (int j = i + 1; j < 32; ++j)
                    if (v[j] < v[i]) { const double t = v[i]; v[i] = v[j]; v[j] = t; }
            unc[k] = (v[15] + v[16]) / 2;
        }
        uncDone = true;
    }
}
void CalibEventPair(double& evp) {
    for (int i = 0; i < 200; ++i) {
        const uint64_t t0 = Qpc();
        HANDLE e = CreateEventA(nullptr, TRUE, FALSE, nullptr);
        if (e) CloseHandle(e);
        evp += (double)(Qpc() - t0) * g_usPerTick;
    }
}
void CalibLog(const wchar_t (&path)[520], uint64_t size, double c4s, double c4o, double c1s, double c1o, const double (&unc)[3], bool uncDone, double evp) {
    char pn[96] = {0};
    const wchar_t* t = wcsrchr(path, L'\\');
    WideCharToMultiByte(CP_UTF8, 0, t ? t + 1 : path, -1, pn, (int)sizeof(pn), nullptr, nullptr);
    if (uncDone)
        g_log("ReadProbe calib (%s, %.0f MB): cached 4K sync %.1f us ovl %.1f us, 1B sync %.1f us ovl %.1f us | first-touch median "
              "4K %.0f us 64K %.0f us 256K %.0f us | CreateEventA+CloseHandle %.1f us",
              pn, (double)size / kMB, c4s, c4o, c1s, c1o, unc[0], unc[1], unc[2], evp / 200.0);
    else
        g_log("ReadProbe calib (%s, %.0f MB): cached 4K sync %.1f us ovl %.1f us, 1B sync %.1f us ovl %.1f us | first-touch skipped "
              "(%s) | CreateEventA+CloseHandle %.1f us",
              pn, (double)size / kMB, c4s, c4o, c1s, c1o, size < (64ull << 20) ? "file < 64 MB" : "load started", evp / 200.0);
}
// Calibration (once, at the title, 58A clear): cached-read cost per handle type, first-touch random reads, event pair.
void Calibrate(uintptr_t gm) {
    wchar_t path[520] = {0};
    CalibPath(path);
    HANDLE hs = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE ho = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    uint8_t* buf = (uint8_t*)VirtualAlloc(nullptr, 1 << 18, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    auto stop = [&]() {
        uint8_t f = 0;
        return Rd(gm + kGm58A, f) && f;
    };
    if (hs == INVALID_HANDLE_VALUE || ho == INVALID_HANDLE_VALUE || !ev || !buf) {
        g_log("ReadProbe calib: cannot open %ls (error %lu) - skipped", path, GetLastError());
    } else {
        LARGE_INTEGER fsz{};
        GetFileSizeEx(hs, &fsz);
        const uint64_t size = (uint64_t)fsz.QuadPart;
        auto rdS = [&](uint64_t off, DWORD n) {
            OVERLAPPED o{};
            o.Offset = (DWORD)off;
            o.OffsetHigh = (DWORD)(off >> 32);
            DWORD got = 0;
            const uint64_t t0 = Qpc();
            ReadFile(hs, buf, n, &got, &o);
            return (double)(Qpc() - t0) * g_usPerTick;
        };
        auto rdO = [&](uint64_t off, DWORD n) {
            OVERLAPPED o{};
            o.Offset = (DWORD)off;
            o.OffsetHigh = (DWORD)(off >> 32);
            o.hEvent = ev;
            DWORD got = 0;
            const uint64_t t0 = Qpc();
            if (!ReadFile(ho, buf, n, &got, &o) && GetLastError() == ERROR_IO_PENDING) GetOverlappedResult(ho, &o, &got, TRUE);
            return (double)(Qpc() - t0) * g_usPerTick;
        };
        auto avg = [&](auto fn, DWORD n) {
            double s = 0;
            for (int i = 0; i < 1000; ++i) s += fn(0, n);
            return s / 1000.0;
        };
        rdS(0, 4096);
        rdO(0, 4096);
        const double c4s = avg(rdS, 4096), c4o = avg(rdO, 4096), c1s = avg(rdS, 1), c1o = avg(rdO, 1);
        double unc[3] = {0, 0, 0};
        const DWORD usz[3] = {4096, 65536, 262144};
        bool uncDone = false;
        CalibFirstTouch(stop, rdS, size, unc, usz, uncDone);
        double evp = 0;
        CalibEventPair(evp);
        CalibLog(path, size, c4s, c4o, c1s, c1o, unc, uncDone, evp);
    }
    if (buf) VirtualFree(buf, 0, MEM_RELEASE);
    if (ev) CloseHandle(ev);
    if (hs != INVALID_HANDLE_VALUE) CloseHandle(hs);
    if (ho != INVALID_HANDLE_VALUE) CloseHandle(ho);
}

// loadwin subscriber (10 ms). An unreadable GameMain / 58A byte skips the tick (window state unchanged).
struct SamplerState {
    uint64_t q0 = 0;  // QPC at subscription
    int frame0 = -1;
    bool calDone = false;
    unsigned tick = 0;  // every 10 ms sample, skipped ones included
};
SamplerState g_smp;
void SamplerTick(const loadwin::Sample& smp) {
    SamplerState& st = g_smp;
    const unsigned tick = st.tick++;
    if (!smp.gmRead || !smp.gm) return;
    const uintptr_t gm = smp.gm;
    if (!smp.flagRead) return;
    const uint8_t f = smp.f;
    if (g_open && g_play) {  // play window: close on 58A set (a load starts) or after 60 s
        if (!f) {
            if ((double)(Qpc() - g_s0.qpc) / (double)g_qpcFreq >= 60.0) {
                CloseWindow();
                OpenWindow(true);
            } else if (tick % 100 == 0 && g_nMini < kMini) g_mini[g_nMini++] = TakeMini();
            return;
        }
        CloseWindow();  // 58A set: end the play window, the load window opens below
    }
    if (!g_open) {
        if (f) {
            OpenWindow();
            return;
        }
        if (g_mode >= 3 && st.calDone) {
            OpenWindow(true);
            return;
        }
        int fr = 0;
        if (!st.calDone && Rd(gm + kGmFrames, fr)) {
            if (st.frame0 < 0) st.frame0 = fr;
            if (fr - st.frame0 >= 120 && (double)(Qpc() - st.q0) / (double)g_qpcFreq > 2.0) {
                st.calDone = true;
                Calibrate(gm);
            }
        }
        return;
    }
    if (!f) {
        CloseWindow();
        return;
    }
    if (tick % 100 == 0 && g_nMini < kMini) g_mini[g_nMini++] = TakeMini();
}

}  // namespace

namespace {
// Start's own sites, for the summary line NoteReadSites prints once the dispatcher patched the read sites
int g_nEv = 0;
bool g_cacheOk = false;
char g_bad[400] = {0};
size_t g_bl = 0;
}  // namespace

bool ProbeOn() { return g_rp; }

static DWORD EarliestThread() {  // the process's first thread (lowest creation time) = the game main thread
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (sn == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 te{sizeof(te)};
    DWORD best = 0;
    ULONGLONG bestT = ~0ull;
    const DWORD pid = GetCurrentProcessId();
    for (BOOL ok = Thread32First(sn, &te); ok; ok = Thread32Next(sn, &te)) {
        if (te.th32OwnerProcessID != pid) continue;
        HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
        if (!h) continue;
        FILETIME c, e, k, u;
        if (GetThreadTimes(h, &c, &e, &k, &u)) {
            const ULONGLONG t = ((ULONGLONG)c.dwHighDateTime << 32) | c.dwLowDateTime;
            if (t < bestT) { bestT = t; best = te.th32ThreadID; }
        }
        CloseHandle(h);
    }
    CloseHandle(sn);
    return best;
}

bool Start(const ioctx::Ctx& c, bool loadStatsOn) {
    g_log = c.log;
    g_base = c.base;
    if (!g_log || !g_base || !c.iniPath) return false;
    g_mode = c.ini.readProbe;
    // 1.7.24: EP = -1 auto (default): on under Wine/Proton, off on native Windows; 0 off; 1 on
    const int epIni = (int)patchdef::PatchIniInt(L"EP", -1, c.iniPath);
    const bool wineHost = c.wine;
    bool ep = epIni < 0 ? wineHost : epIni != 0;
    g_log("EP: ini %d (%s) on %s -> %s", epIni, epIni < 0 ? "auto" : epIni ? "forced on" : "forced off", wineHost ? "Wine/Proton" : "native Windows", ep ? "ON" : "OFF");
    bool rp = g_mode > 0;
    if (rp && !loadStatsOn) {
        g_log("ReadProbe: needs [Profiler] LoadStats >= 1 - off");
        rp = false;
    }
    if (!rp && !ep) return false;
    // #anybuild: any DLC2-layout exe whose ReadProbe / EP addresses (this file + read_sites.h + loadwin.h) are all found by
    // byte pattern; every hook below is byte-checked (HookIatCall / IsCallTo, EP's argument bytes + call target) first.
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(c.knownBuild, "readprobe.cpp", &miss, &nMiss)) {
        g_log("ReadProbe/EP: not started on this game build - %s", gamerva::SitesWhy(c.knownBuild, miss, nMiss));
        // #169438: every wanted feature gets its line (ReadFix / Prefetch: readhook::Start)
        if (rp) PSkip_UnknownBuild("EngineFix", "ReadProbe", "ReadProbe");
        if (ep) PSkip_UnknownBuild("EngineFix", "EP", "EP");
        return false;
    }
    if (!c.knownBuild) g_log("ReadProbe/EP: other game build - game addresses found by pattern");
    g_qpcFreq = (uint64_t)c.qpf;
    g_usPerTick = 1e6 / (double)c.qpf;
    wcsncpy_s(g_iniDir, c.iniPath, _TRUNCATE);
    if (wchar_t* sl = wcsrchr(g_iniDir, L'\\')) sl[1] = 0;
    else g_iniDir[0] = 0;
    if (HMODULE nt = GetModuleHandleW(L"ntdll.dll")) {
        g_ntQif = reinterpret_cast<NtQifFn>(GetProcAddress(nt, "NtQueryInformationFile"));
        g_ntReset = reinterpret_cast<NtResetFn>(GetProcAddress(nt, "NtResetEvent"));
    }
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
    if (!kb) kb = GetModuleHandleW(L"kernel32.dll");
    if (kb) g_getDesc = reinterpret_cast<GetThrDescFn>(GetProcAddress(kb, "GetThreadDescription"));
    g_mainTid = EarliestThread();
    if (ep) {
        const uint8_t* a = (const uint8_t*)(g_base + Grva(kEvArgs));
        const uint8_t* w = (const uint8_t*)(g_base + Grva(kFreeWaitCall));
        int32_t rel = 0;
        memcpy(&rel, w + 1, 4);
        const char* why = nullptr;
        if (memcmp(a, kEvArgBytes, sizeof(kEvArgBytes)) != 0) why = "CreateEventA arguments differ";
        else if (w[0] != 0xE8 || (uintptr_t)(w + 5 + rel) != g_base + Grva(kWaitAll)) why = "FileReqFree does not call FileReqWaitAll";
        else if (!g_ntReset) why = "no NtResetEvent";
        if (why) {
            g_log("EP: off (%s)", why);
            if (g_ntReset) PSkip_Off("EngineFix", "EP", "EP");  // #163749: the two byte checks only, not "no NtResetEvent"
            ep = false;
        }
    }
    if (!rp && !ep) return false;
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nth = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    if (!hookpatch::Alloc(g_page, g_base, g_base + nth->OptionalHeader.SizeOfImage)) {
        g_log("ReadProbe/EP: no executable page within 2 GB of the image - off");
        return false;
    }
    if (rp) {
        g_tls = TlsAlloc();
        if (g_mode >= 2) {
            g_tr = (Rec*)VirtualAlloc(nullptr, kTrN * sizeof(Rec), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!g_tr) g_log("ReadProbe: no 32 MB for the trace ring - mode 1");
        }
        g_rp = true;  // set before the first hook goes live
    }
    g_ep = ep;
    auto note = [&](const char* what, uint32_t rva, int r) {
        if (r && g_bl < sizeof(g_bad) - 40) g_bl += (size_t)snprintf(g_bad + g_bl, sizeof(g_bad) - g_bl, " %s %X(%s)", what, rva, r == 1 ? "bytes" : "atomic");
        if (r == 1) {  // #163749: bytes differ -> that site stays stock (the read sites: readhook::Start)
            char f[64];
            snprintf(f, sizeof f, "ReadProbe site %s %X", what, rva);
            const bool ev = !strcmp(what, "CreateEventA") || !strcmp(what, "CloseHandle");
            PSkip_Off("EngineFix", f, ev ? (rp ? "ReadProbe" : "EP") : "ReadProbe");
        }
        return r == 0;
    };
    int nEv = 0;
    bool cacheOk = false;
    if (rp) {
        nEv += note("WFMO", kWfmo, HookIatCall(kWfmo, kIatWfmo, (const void*)&HkWfmo));
        cacheOk = note("cache", kCacheCall, HookCacheCall());
    }
    bool crOk = false, clOk = false;
    if (rp || g_ep) {
        crOk = note("CreateEventA", kEvCreate, HookIatCall(kEvCreate, kIatCreateEventA, (const void*)&HkCreateEventA));
        clOk = note("CloseHandle", kEvClose, HookIatCall(kEvClose, kIatCloseHandle, (const void*)&HkCloseEvent));
    }
    nEv += crOk + clOk;
    if (g_ep && !(crOk && clOk)) {
        // one half alone is still exact (pool empty -> real create; nothing returned -> real close), but useless: say so
        g_log("EP: event hooks incomplete (create %d, close %d) - pool inactive", (int)crOk, (int)clOk);
    }
    if (g_ep) g_log("EP: event pool on (FileReqAlloc CreateEventA 311EE1 / FileReqFree CloseHandle 311F89, cap %d, signalled events only)", kEpCap);
    if (rp) {
        g_nEv = nEv;
        g_cacheOk = cacheOk;
        g_smp.q0 = Qpc();
        loadwin::Subscribe(g_base, &SamplerTick, true);
    } else if (g_bl && g_ep) {
        g_log("EP: skipped:%s", g_bad);
    }
    return true;
}

void NoteReadSites(int nRead, int nLs, const char* readBad) {
    if (!g_rp) return;
    // the dispatcher's skipped read sites first, then this module's (WFMO, cache, events), as when Start patched all of them
    char bad[800];
    snprintf(bad, sizeof(bad), "%s%s", readBad ? readBad : "", g_bad);
    g_log("ReadProbe: mode %d, %d/%d read sites (%d/7 LoadStats sites%s), events %d/3, game cache call %s%s%s", g_mode, nRead, kNSites,
          nLs, nLs < 7 ? " - LoadStats read counters incomplete" : "", g_nEv, g_cacheOk ? "hooked" : "not hooked",
          bad[0] ? " - skipped:" : "", bad);
    g_log("ReadProbe: main thread tid %lu (earliest-created, pool name MAIN)%s", g_mainTid,
          g_mode >= 3 ? "; play windows every 60 s while 58A is clear" : "");
}

}  // namespace readprobe
