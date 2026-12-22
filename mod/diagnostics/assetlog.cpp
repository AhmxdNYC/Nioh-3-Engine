// assetlog.cpp - LOADTIME + ASSETS (assetlog.h). Measurement only: same arguments in, same result out at every hooked call.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winioctl.h>
#include <intrin.h>

#include "../common/engine_paths.h"  // our own files: engine root / Mods folder in either layout
#include "assetlog.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "assetlog_core.h"
#include "assetlog_world_calc.h"
#include "../shared/gamerva.h"
#include "../shared/hookpatch.h"
#include "dg_scan.h"

namespace assetlog {
namespace {

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;
std::atomic<int> g_mode{0};  // [Debug] AssetLog now (the menu row changes it live; see SetMode)
std::atomic<int> g_want{-1};  // menu request, applied by the poller between loads (-1 = none)
std::atomic<bool> g_pollerOn{false};
std::atomic<bool> g_loadsSeen{false};  // the poller reads the level-load flag (its address was found on this game version)
bool g_hookTried = false;     // InstallHooks ran (Start or the poller thread only; never twice)
std::wstring g_dir;           // game folder (Mod Forge outfit list)
double g_qpcUs = 0;  // us per QPC tick
constexpr uint32_t kSlowMs = 250;

Ring<kRing> g_ring;
Counters g_c;
HookState g_hs;
Spin g_slowLock, g_bookLock, g_rateLock;
Slowest g_slow;
LoadBook g_book;
Rate g_rate;
ModMap g_mods;
char g_drive[96] = "unknown";

// current load (0 = none) and its live counters (reset at 58A set, copied into the record at clear)
std::atomic<uint32_t> g_curLoad{0};
std::atomic<uint64_t> g_curLoadQ0{0};  // QPC when the current load began (GH #299: heartbeat's long-load STALL rounds)
struct LiveLoad {
    std::atomic<uint32_t> creates{0}, fails{0}, errs{0}, inflErrs{0}, misses{0}, slow{0}, modded{0}, maxMs{0}, maxHash{0};
} g_live;

// GH #297: create wall time vs on-CPU time, per bucket (0 = inside a loading screen, 1 = in the world). Filled by every hooked
// create once the TSC is calibrated (the poller, first 250 ms); before that creates are not split.
struct AtomicAcc {
    std::atomic<uint64_t> n{0}, wallUs{0}, runUs{0}, ge20{0}, waited{0};
    std::atomic<uint32_t> maxWallMs{0};
};
AtomicAcc g_cw[2];
std::atomic<double> g_cyclesPerUs{0.0};
// process time / reads / CPU per bucket (poller thread writes, report reads under g_procLock) + the world's 10 s snapshots (60 s window)
struct WorldSnap {
    CreateAcc c;
    ProcAcc p;
};
ProcAcc g_proc[2];
SnapRing<WorldSnap, 6> g_wring;
Spin g_procLock;

// resource tables Create has seen (mgr + 218h): a Lookup miss counts only on these
constexpr int kTables = 4;
std::atomic<uintptr_t> g_tables[kTables];

using CreateFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                              uint64_t, uint64_t, uint64_t, uint64_t);
using HashOfFn = uint32_t (*)(uintptr_t table, uintptr_t req);
CreateFn g_create = nullptr;
HashOfFn g_hashOf = nullptr;

uint64_t Qpc() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (uint64_t)q.QuadPart;
}
uint32_t DayMs() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return ((t.wHour * 60u + t.wMinute) * 60u + t.wSecond) * 1000u + t.wMilliseconds;
}

template <class T>
bool Rd(uintptr_t a, T& v) {
    __try {
        v = *reinterpret_cast<const T*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool ReadStr(const char* p, char* dst, size_t cap) {
    __try {
        size_t i = 0;
        for (; i + 1 < cap && p[i]; ++i) dst[i] = (p[i] >= 0x20 && p[i] < 0x7F) ? p[i] : '?';
        dst[i] = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
uint32_t SafeHashOf(uintptr_t table, uintptr_t req) {
    if (!g_hashOf) return 0;
    __try {
        const uint32_t h = g_hashOf(table, req);
        return h == 0xFFFFFFFFu ? 0 : h;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Rate-limited log line (10 per 10 s); dropped lines are counted into the next one.
void LogLimited(const char* fmt, const char* a, uint32_t now) {
    if (!g_log) return;
    int dropped = 0;
    if (!g_rateLock.TryLock(256)) return;
    const bool ok = g_rate.Allow(now, 10, 10000, &dropped);
    g_rateLock.Unlock();
    if (!ok) return;
    if (dropped) g_log("ASSETS: (%d lines suppressed by the rate limit)", dropped);
    g_log(fmt, a);
}

void Note(Event& e, bool logIt) {
    e.load = (uint16_t)g_curLoad.load(std::memory_order_relaxed);
    if (!e.tMs) e.tMs = DayMs();
    g_ring.Push(e);
    if (!logIt) return;
    char line[200];
    int n = snprintf(line, sizeof line, "%s", KindName(e.kind));
    if (e.hash) n += snprintf(line + n, sizeof line - n, " 0x%08X", e.hash);
    if (e.type != 0xFFFFFFFFu && e.kind != kGameErr && e.kind != kInflateErr) n += snprintf(line + n, sizeof line - n, " type 0x%X", e.type);
    if (e.ms) n += snprintf(line + n, sizeof line - n, " %u ms", e.ms);
    if (e.load) n += snprintf(line + n, sizeof line - n, " (load #%u)", (unsigned)e.load);
    if (e.text[0]) snprintf(line + n, sizeof line - n, e.kind == kGameErr || e.kind == kInflateErr ? " | %s" : " outfit \"%s\"", e.text);
    LogLimited("ASSETS: %s", line, e.tMs);
}

void NoteTable(uintptr_t t) {
    for (auto& s : g_tables) {
        uintptr_t cur = s.load(std::memory_order_relaxed);
        if (cur == t) return;
        if (!cur && s.compare_exchange_strong(cur, t)) return;
        if (cur == t) return;
    }
}
bool IsTable(uintptr_t t) {
    for (auto& s : g_tables)
        if (s.load(std::memory_order_relaxed) == t) return true;
    return false;
}

void AtomicMax(std::atomic<uint32_t>& a, uint32_t v) {
    uint32_t c = a.load(std::memory_order_relaxed);
    while (v > c && !a.compare_exchange_weak(c, v)) {
    }
}

void AddSplit(AtomicAcc& a, uint64_t wallUs, uint64_t runUs) {
    runUs = ClampRun(wallUs, runUs);
    a.n.fetch_add(1, std::memory_order_relaxed);
    a.wallUs.fetch_add(wallUs, std::memory_order_relaxed);
    a.runUs.fetch_add(runUs, std::memory_order_relaxed);
    if (wallUs >= (uint64_t)kWaitMinMs * 1000) {
        a.ge20.fetch_add(1, std::memory_order_relaxed);
        if (IsWaited(wallUs, runUs)) a.waited.fetch_add(1, std::memory_order_relaxed);
    }
    AtomicMax(a.maxWallMs, (uint32_t)(wallUs / 1000 > 0xFFFFFFFFull ? 0xFFFFFFFFu : wallUs / 1000));
}
CreateAcc GetSplit(const AtomicAcc& a) {
    CreateAcc c;
    c.n = a.n.load(std::memory_order_relaxed);
    c.wallUs = a.wallUs.load(std::memory_order_relaxed);
    c.runUs = a.runUs.load(std::memory_order_relaxed);
    c.ge20 = a.ge20.load(std::memory_order_relaxed);
    c.waited = a.waited.load(std::memory_order_relaxed);
    c.maxWallMs = a.maxWallMs.load(std::memory_order_relaxed);
    return c;
}

// cycles = this thread's cycle count across the game's call (0 = not measured: TSC not calibrated yet / call failed)
void OnCreate(uintptr_t mgr, uintptr_t req, bool ok, uint64_t ticks, uint64_t cycles) {
    if (g_mode.load(std::memory_order_relaxed) <= 0) return;  // turned off in the menu: the hooks only pass through
    const uint64_t us = (uint64_t)((double)ticks * g_qpcUs);
    const uint32_t ms = (uint32_t)(us / 1000);
    g_c.creates.fetch_add(1, std::memory_order_relaxed);
    g_c.createUs.fetch_add(us, std::memory_order_relaxed);
    const bool inLoad = g_curLoad.load(std::memory_order_relaxed) != 0;
    const double cpu = g_cyclesPerUs.load(std::memory_order_relaxed);
    if (cycles && cpu > 0.0) AddSplit(g_cw[inLoad ? 0 : 1], us, CyclesToUs(cycles, cpu));
    if (inLoad) g_live.creates.fetch_add(1, std::memory_order_relaxed);
    if (mgr) NoteTable(mgr + kTableOff);
    const bool slow = ms >= kSlowMs;
    const bool wantHash = !ok || slow || !g_mods.h.empty() || g_mode >= 2;
    if (!wantHash) return;
    const uint32_t hash = SafeHashOf(mgr + kTableOff, req);
    uint32_t type = 0xFFFFFFFFu;
    Rd(req + kReqTypeOff, type);
    const int mod = hash ? g_mods.Find(hash) : -1;
    Event e;
    e.hash = hash;
    e.type = type;
    e.ms = ms;
    if (mod >= 0) snprintf(e.text, sizeof e.text, "%s", g_mods.names[(size_t)mod].c_str());
    if (inLoad && ms > g_live.maxMs.load(std::memory_order_relaxed)) {
        AtomicMax(g_live.maxMs, ms);
        g_live.maxHash.store(hash, std::memory_order_relaxed);
    }
    if (ms >= 20 && g_slowLock.TryLock(256)) {
        Event s = e;
        s.load = (uint16_t)g_curLoad.load(std::memory_order_relaxed);
        g_slow.Offer(s);
        g_slowLock.Unlock();
    }
    if (!ok) {
        g_c.fails.fetch_add(1, std::memory_order_relaxed);
        if (inLoad) g_live.fails.fetch_add(1, std::memory_order_relaxed);
        Event f = e;
        f.kind = kFail;
        Note(f, true);
    }
    if (slow) {
        g_c.slow.fetch_add(1, std::memory_order_relaxed);
        if (inLoad) g_live.slow.fetch_add(1, std::memory_order_relaxed);
        Event s = e;
        s.kind = kSlow;
        Note(s, true);
    }
    if (mod >= 0) {
        const uint32_t k = g_c.modded.fetch_add(1, std::memory_order_relaxed);
        if (inLoad) g_live.modded.fetch_add(1, std::memory_order_relaxed);
        Event m = e;
        m.kind = kModded;
        Note(m, g_mode >= 2 || k < 40);  // first 40 modded loads logged, then ring + summary only
    } else if (g_mode >= 2 && ok && !slow && ms >= 50) {
        Event s = e;
        s.kind = kSlow;
        Note(s, true);
    }
}

// Create pass-through (14 arguments: the game's function reads [rbp+180h..1C8h] = arguments 5..14).
uint64_t HkCreate(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8, uint64_t a9,
                  uint64_t a10, uint64_t a11, uint64_t a12, uint64_t a13, uint64_t a14) {
    // GH #297: the thread's cycle count around the call (only while AssetLog is on and the TSC is calibrated): wall - on-CPU = waiting
    const bool split = g_mode.load(std::memory_order_relaxed) > 0 && g_cyclesPerUs.load(std::memory_order_relaxed) > 0.0;
    ULONG64 c0 = 0, c1 = 0;
    if (split && !QueryThreadCycleTime(GetCurrentThread(), &c0)) c0 = 0;
    const uint64_t t0 = Qpc();
    const uint64_t r = g_create(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14);
    const uint64_t dt = Qpc() - t0;
    if (c0 && !QueryThreadCycleTime(GetCurrentThread(), &c1)) c1 = 0;
    __try {
        OnCreate((uintptr_t)a3, (uintptr_t)a7, (r & 0xFF) != 0, dt, c0 && c1 > c0 ? (uint64_t)(c1 - c0) : 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return r;
}

// From the Lookup thunk, only on a miss (-1). rcx = table, edx = hash. Must not raise.
extern "C" void AssetlogOnMiss(uintptr_t table, uint32_t hash) {
    __try {
        if (g_mode.load(std::memory_order_relaxed) <= 0) return;
        g_c.lookups.fetch_add(1, std::memory_order_relaxed);
        if (!IsTable(table)) return;
        const uint32_t k = g_c.misses.fetch_add(1, std::memory_order_relaxed);
        if (g_curLoad.load(std::memory_order_relaxed)) g_live.misses.fetch_add(1, std::memory_order_relaxed);
        Event e;
        e.kind = kMiss;
        e.hash = hash;
        e.type = 0xFFFFFFFFu;
        const int mod = g_mods.Find(hash);
        if (mod >= 0) snprintf(e.text, sizeof e.text, "%s", g_mods.names[(size_t)mod].c_str());
        Note(e, g_mode >= 2 || k < 20 || mod >= 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// From the ErrLog thunk before the game's own printf runs (the line may precede a fatal exit: it is in the ring first).
extern "C" void AssetlogOnErr(const char* fmt, uint64_t a1, uint64_t a2, uint64_t a3) {
    __try {
        if (g_mode.load(std::memory_order_relaxed) <= 0) return;
        char f[160];
        if (!ReadStr(fmt, f, sizeof f)) return;
        const ErrClass c = ClassifyErr(f);
        const uint64_t args[3] = {a1, a2, a3};
        Event e;
        e.kind = (uint8_t)c.kind;
        e.type = 0xFFFFFFFFu;
        if (c.hashArg) e.hash = (uint32_t)args[c.hashArg - 1];
        GameFmt(e.text, sizeof e.text, f, args, 3, &ReadStr);
        g_c.errs.fetch_add(1, std::memory_order_relaxed);
        if (c.kind == kInflateErr) g_c.inflErrs.fetch_add(1, std::memory_order_relaxed);
        if (g_curLoad.load(std::memory_order_relaxed)) {
            g_live.errs.fetch_add(1, std::memory_order_relaxed);
            if (c.kind == kInflateErr) g_live.inflErrs.fetch_add(1, std::memory_order_relaxed);
        }
        Note(e, true);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// ---- thunks ----
hookpatch::ThunkPage g_page;
RUNTIME_FUNCTION g_lookupRf;

// Lookup thunk (one for all sites): push rcx; push rdx; sub rsp,28h; call [Lookup]; add rsp,28h; pop rdx; pop rcx;
// cmp eax,-1; je miss; ret.  miss: save xmm0-5 (Lookup never touches xmm, so its callers may keep values there), call
// AssetlogOnMiss(rcx, edx), restore, or eax,-1; ret. Only rax/rcx/rdx/r8-r11/flags change - all of which Lookup itself writes.
uint8_t* LookupThunk(uintptr_t lookup) {
    static const uint8_t code[108] = {
        0x51, 0x52, 0x48, 0x83, 0xEC, 0x28,                    // 0 push rcx; push rdx; sub rsp,28h
        0xFF, 0x15, 0x64, 0x00, 0x00, 0x00,                    // 6 call [rip+64h] -> +112
        0x48, 0x83, 0xC4, 0x28, 0x5A, 0x59,                    // 12 add rsp,28h; pop rdx; pop rcx
        0x83, 0xF8, 0xFF, 0x74, 0x01, 0xC3,                    // 18 cmp eax,-1; je +1; ret
        0x48, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00,              // 24 sub rsp,88h
        0x0F, 0x11, 0x44, 0x24, 0x20, 0x0F, 0x11, 0x4C, 0x24, 0x30, 0x0F, 0x11, 0x54, 0x24, 0x40,  // 31 movups [rsp+20h..40h], xmm0-2
        0x0F, 0x11, 0x5C, 0x24, 0x50, 0x0F, 0x11, 0x64, 0x24, 0x60, 0x0F, 0x11, 0x6C, 0x24, 0x70,  // 46 xmm3-5
        0xFF, 0x15, 0x35, 0x00, 0x00, 0x00,                    // 61 call [rip+35h] -> +120
        0x0F, 0x10, 0x44, 0x24, 0x20, 0x0F, 0x10, 0x4C, 0x24, 0x30, 0x0F, 0x10, 0x54, 0x24, 0x40,  // 67 movups xmm0-2, [...]
        0x0F, 0x10, 0x5C, 0x24, 0x50, 0x0F, 0x10, 0x64, 0x24, 0x60, 0x0F, 0x10, 0x6C, 0x24, 0x70,  // 82 xmm3-5
        0x48, 0x81, 0xC4, 0x88, 0x00, 0x00, 0x00,              // 97 add rsp,88h
        0x83, 0xC8, 0xFF, 0xC3};                               // 104 or eax,-1; ret
    constexpr size_t kSize = 144;
    if (g_page.used + kSize > hookpatch::kPageSize) return nullptr;
    uint8_t* t = g_page.base + g_page.used;
    memset(t, 0xCC, kSize);
    memcpy(t, code, sizeof code);
    const void* miss = (const void*)&AssetlogOnMiss;
    memcpy(t + 112, &lookup, 8);
    memcpy(t + 120, &miss, 8);
    // unwind data for [0, 24): an exception or stack walk inside Lookup still reaches the game's caller
    static const uint8_t uw[12] = {0x01, 6, 3, 0,     // version 1, prolog 6 bytes, 3 codes
                                   6, 0x42,           // @6 UWOP_ALLOC_SMALL (0x28)
                                   2, 0x20,           // @2 UWOP_PUSH_NONVOL rdx
                                   1, 0x10,           // @1 UWOP_PUSH_NONVOL rcx
                                   0, 0};
    memcpy(t + 128, uw, sizeof uw);
    g_page.used += kSize;
    g_lookupRf.BeginAddress = (DWORD)(t - g_page.base);
    g_lookupRf.EndAddress = g_lookupRf.BeginAddress + 24;
    g_lookupRf.UnwindData = g_lookupRf.BeginAddress + 128;
    RtlAddFunctionTable(&g_lookupRf, 1, (DWORD64)g_page.base);
    FlushInstructionCache(GetCurrentProcess(), t, kSize);
    return t;
}

// ErrLog thunk (one for all sites): spill rcx/rdx/r8/r9 to the home area, call AssetlogOnErr(fmt, a1, a2, a3), reload them and
// tail-jump to the game's printf with the caller's stack (varargs 4+) untouched.
uint8_t* ErrThunk(uintptr_t errlog) {
    static const uint8_t code[60] = {
        0x48, 0x89, 0x4C, 0x24, 0x08, 0x48, 0x89, 0x54, 0x24, 0x10, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x4C, 0x89, 0x4C, 0x24, 0x20,
        0x48, 0x83, 0xEC, 0x28,                                // 20 sub rsp,28h
        0xFF, 0x15, 0x22, 0x00, 0x00, 0x00,                    // 24 call [rip+22h] -> +64
        0x48, 0x83, 0xC4, 0x28,                                // 30 add rsp,28h
        0x48, 0x8B, 0x4C, 0x24, 0x08, 0x48, 0x8B, 0x54, 0x24, 0x10, 0x4C, 0x8B, 0x44, 0x24, 0x18, 0x4C, 0x8B, 0x4C, 0x24, 0x20,
        0xFF, 0x25, 0x0C, 0x00, 0x00, 0x00};                   // 54 jmp [rip+0Ch] -> +72
    constexpr size_t kSize = 80;
    if (g_page.used + kSize > hookpatch::kPageSize) return nullptr;
    uint8_t* t = g_page.base + g_page.used;
    memset(t, 0xCC, kSize);
    memcpy(t, code, sizeof code);
    const void* rec = (const void*)&AssetlogOnErr;
    memcpy(t + 64, &rec, 8);
    memcpy(t + 72, &errlog, 8);
    g_page.used += kSize;
    FlushInstructionCache(GetCurrentProcess(), t, kSize);
    return t;
}

// every "E8 rel32" in the executable ranges that calls target
std::vector<uint8_t*> CallersOf(const std::vector<dgscan::Range>& rs, uintptr_t target) {
    std::vector<uint8_t*> out;
    for (const dgscan::Range& r : rs) {
        if (r.n < 5) continue;
        const uint8_t* end = r.p + r.n - 4;
        for (uint8_t* p = r.p; p < end; ++p) {
            if (*p != 0xE8) continue;
            int32_t rel;
            memcpy(&rel, p + 1, 4);
            if ((uintptr_t)(p + 5) + (intptr_t)rel == target) out.push_back(p);
        }
    }
    return out;
}
uint8_t* Find1(const char* sig) { return reinterpret_cast<uint8_t*>(dgscan::Unique(g_base, sig)); }
uintptr_t Rel(const uint8_t* call) {
    int32_t rel;
    memcpy(&rel, call + 1, 4);
    return (uintptr_t)(call + 5) + (intptr_t)rel;
}
int PatchAll(const std::vector<uint8_t*>& sites, const uint8_t* thunk, uintptr_t callee) {
    int ok = 0;
    for (uint8_t* p : sites)
        if (hookpatch::IsCallTo(p, callee) && hookpatch::CallSite(p, thunk, 5) == 0) ++ok;
    return ok;
}

void InstallHooks() {
    const std::vector<dgscan::Range> rs = dgscan::ExecRanges(g_base);
    uint8_t* create = Find1(kCreateSig);
    uint8_t* typeAt = Find1(kCreateTypeSig);
    uint8_t* resAt = Find1(kCreateResultSig);
    uint8_t* hashAt = Find1(kHashOfSig);
    uint8_t* lookSite = Find1(kLookupSiteSig);
    uint8_t* err = Find1(kErrLogSig);
    const bool createOk = create && typeAt == create + kCreateTypeOff && resAt == create + kCreateResultOff && hashAt == create + kHashOfOff;
    if (!createOk && !lookSite && !err) {
        g_hs.why = gamerva::MissWhy("signatures not found on this game build");
        g_log("ASSETS: hooks off - signatures not found%s (create %p/%p/%p/%p, lookup %p, errlog %p)", gamerva::MissTail(), create, typeAt, resAt, hashAt, lookSite, err);
        return;
    }
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + ((const IMAGE_DOS_HEADER*)g_base)->e_lfanew);
    if (!hookpatch::Alloc(g_page, g_base, g_base + nt->OptionalHeader.SizeOfImage)) {
        g_hs.why = "no thunk page near the game image";
        g_log("ASSETS: hooks off - no executable page within 2 GB of the image");
        return;
    }
    if (createOk) {
        g_hashOf = reinterpret_cast<HashOfFn>(Rel(hashAt + kHashOfCall));
        g_create = reinterpret_cast<CreateFn>(create);
        const std::vector<uint8_t*> s = CallersOf(rs, (uintptr_t)create);
        if (s.size() <= (size_t)kWantCreateCallers + 4)
            g_hs.create = PatchAll(s, hookpatch::JmpThunk(g_page, nullptr, 0, (const void*)&HkCreate), (uintptr_t)create);
        g_log("ASSETS: create %p: %d of %zu call sites hooked (expected %d)", create, g_hs.create, s.size(), kWantCreateCallers);
    }
    if (lookSite) {
        const uintptr_t lookup = Rel(lookSite + kLookupCall);
        const std::vector<uint8_t*> s = CallersOf(rs, lookup);
        if (s.size() <= (size_t)kWantLookupCallers + 8) g_hs.lookup = PatchAll(s, LookupThunk(lookup), lookup);
        g_log("ASSETS: lookup %p: %d of %zu call sites hooked (expected %d)", (void*)lookup, g_hs.lookup, s.size(), kWantLookupCallers);
    }
    if (err) {
        const std::vector<uint8_t*> s = CallersOf(rs, (uintptr_t)err);
        if (s.size() <= (size_t)kWantErrCallers + 8) g_hs.errlog = PatchAll(s, ErrThunk((uintptr_t)err), (uintptr_t)err);
        g_log("ASSETS: game error lines %p: %d of %zu call sites hooked (expected %d)", err, g_hs.errlog, s.size(), kWantErrCallers);
    }
}

// ---- Mod Forge ----
bool ReadFileStr(const std::wstring& path, std::string& out, size_t cap) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    GetFileSizeEx(h, &sz);
    const size_t n = (size_t)(std::min)((LONGLONG)sz.QuadPart, (LONGLONG)cap);
    out.assign(n, 0);
    DWORD got = 0;
    const BOOL ok = n == 0 || ReadFile(h, &out[0], (DWORD)n, &got, nullptr);
    CloseHandle(h);
    out.resize(got);
    return ok != FALSE;
}
void LoadModForge(const std::wstring& gameDir) {
    wchar_t eng[MAX_PATH] = L"";
    N3P_EngineExeW(eng, MAX_PATH);
    std::wstring skins = eng;  // Mod Forge's outfit library is ours: engine root
    skins.resize(skins.find_last_of(L'\\') + 1);
    skins += L"shrine-skins\\";
    std::string st, on;
    wchar_t mods[MAX_PATH] = L"";
    N3P_ModsDirW(mods, MAX_PATH);
    const std::wstring ovl = std::wstring(mods) + L"Outfits\\overlay\\";
    std::vector<uint32_t> managed;
    if (ReadFileStr(ovl + L"overlay-status.txt", on, 1 << 16) && on.find("active\tpackage\t") != std::string::npos && ReadFileStr(ovl + L"overlay.txt", st, 4 << 20))
        managed = ParseOverlayFdatas(st);
    else if (ReadFileStr(gameDir + L"package\\shrine-rdb-state.json", st, 1 << 20)) managed = ParseManaged(st);
    else return;
    WIN32_FIND_DATAW fd{};
    HANDLE f = FindFirstFileW((skins + L"*").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    int seen = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        std::string j;
        if (!ReadFileStr(skins + fd.cFileName + L"\\skin.json", j, 4 << 20)) continue;
        Skin s;
        if (!ParseSkin(j, s)) continue;
        ++seen;
        if (managed.empty()) continue;  // Mod Forge has nothing in package/: no outfit is live
        g_mods.Add(s);
    } while (FindNextFileW(f, &fd) && seen < 512);
    FindClose(f);
    g_mods.Finish();
    g_hs.modHashes = (int)g_mods.h.size();
    g_hs.outfits = (int)g_mods.names.size();
    g_log("ASSETS: Mod Forge: %zu managed fdata, %d skins, %d enabled outfits with %d asset hashes", managed.size(), seen, g_hs.outfits,
          g_hs.modHashes);
}

// ---- game drive ----
void DescribeDrive(const std::wstring& exe) {
    wchar_t vol[MAX_PATH];
    if (!GetVolumePathNameW(exe.c_str(), vol, MAX_PATH)) return;
    char letter[8] = "?:";
    if (vol[0] && vol[1] == L':') letter[0] = (char)vol[0];
    const UINT dt = GetDriveTypeW(vol);
    std::string kind = dt == DRIVE_REMOTE ? "network" : dt == DRIVE_REMOVABLE ? "removable" : "";
    const char* bus = "";
    const char* media = "";
    wchar_t dev[16];
    swprintf(dev, 16, L"\\\\.\\%c:", vol[0]);
    HANDLE h = CreateFileW(dev, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        STORAGE_PROPERTY_QUERY q{};
        DWORD got = 0;
        q.PropertyId = StorageDeviceSeekPenaltyProperty;
        q.QueryType = PropertyStandardQuery;
        DEVICE_SEEK_PENALTY_DESCRIPTOR sp{};
        if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &sp, sizeof sp, &got, nullptr) && got >= sizeof sp)
            media = sp.IncursSeekPenalty ? "HDD" : "SSD";
        q.PropertyId = StorageDeviceProperty;
        alignas(8) uint8_t buf[1024] = {};
        if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, buf, sizeof buf, &got, nullptr) &&
            got >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
            switch (((STORAGE_DEVICE_DESCRIPTOR*)buf)->BusType) {
                case BusTypeNvme: bus = "NVMe"; break;
                case BusTypeSata: bus = "SATA"; break;
                case BusTypeAta: bus = "ATA"; break;
                case BusTypeUsb: bus = "USB"; break;
                case BusTypeScsi: bus = "SCSI"; break;
                case BusTypeRAID: bus = "RAID"; break;
                case BusTypeSd: bus = "SD"; break;
                case BusTypeVirtual: case BusTypeFileBackedVirtual: bus = "virtual"; break;
                case BusTypeSpaces: bus = "Storage Spaces"; break;
                default: bus = "other bus"; break;
            }
        }
        CloseHandle(h);
    }
    snprintf(g_drive, sizeof g_drive, "%s %s%s%s%s%s", letter, media[0] ? media : "type unknown", bus[0] ? " (" : "", bus, bus[0] ? ")" : "",
             kind.empty() ? "" : (" " + kind).c_str());
}

// ---- LOADTIME poller ----
uint64_t IoRead() {
    IO_COUNTERS io{};
    return GetProcessIoCounters(GetCurrentProcess(), &io) ? io.ReadTransferCount : 0;
}
uint64_t ProcCpu() {
    FILETIME c, e, k, u;
    if (!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) return 0;
    return ((uint64_t)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((uint64_t)u.dwHighDateTime << 32 | u.dwLowDateTime);
}

struct Open {
    uint64_t q0 = 0, qReady = 0, io0 = 0, cpu0 = 0;
    ReadyLatch ready;  // GH #297: the stage state must leave 3 during this load before a 3 counts as ready
} g_open;

void OpenLoad(uint32_t now) {
    g_bookLock.Lock();
    LoadRec& r = g_book.Open(now);
    g_bookLock.Unlock();
    g_live.creates = 0; g_live.fails = 0; g_live.errs = 0; g_live.inflErrs = 0; g_live.misses = 0; g_live.slow = 0; g_live.modded = 0;
    g_live.maxMs = 0; g_live.maxHash = 0;
    g_open = Open{};
    g_open.q0 = Qpc();
    g_curLoadQ0.store(g_open.q0, std::memory_order_relaxed);
    g_open.io0 = IoRead();
    g_open.cpu0 = ProcCpu();
    g_curLoad.store(r.n, std::memory_order_relaxed);
}
void CloseLoad() {
    const uint64_t q = Qpc();
    LoadRec x;
    g_bookLock.Lock();
    LoadRec* r = g_book.Cur();
    if (r) {
        r->totalS = (float)((double)(q - g_open.q0) * g_qpcUs / 1e6);
        r->readyS = g_open.qReady ? (float)((double)(g_open.qReady - g_open.q0) * g_qpcUs / 1e6) : -1.0f;
        r->mbRead = (float)((double)(IoRead() - g_open.io0) / (1024.0 * 1024.0));
        r->cpuS = (float)((double)(ProcCpu() - g_open.cpu0) / 1e7);
        r->inflErrs = g_live.inflErrs;  // inflate CPU time lives in Nioh3Streaming.dll (LoadStats); here: inflate failures
        r->creates = g_live.creates; r->fails = g_live.fails; r->errs = g_live.errs; r->misses = g_live.misses;
        r->slow = g_live.slow; r->modded = g_live.modded; r->maxMs = g_live.maxMs; r->maxHash = g_live.maxHash;
        r->open = false;
        x = *r;
    }
    g_bookLock.Unlock();
    g_curLoad.store(0, std::memory_order_relaxed);
    if (!r) return;
    char rd[16], rc[16];
    Num(rd, sizeof rd, x.readyS, "%.1f");
    Num(rc, sizeof rc, x.readyS >= 0 ? x.totalS - x.readyS : -1.0f, "%.1f");
    g_log("LOADTIME #%u: %.1f s (set->ready %s s, ready->clear %s s) | read %.0f MB | CPU %.1f s | creates %u, failed %u, "
          "game errors %u (inflate %u), lookup misses %u, slow %u, modded %u | slowest 0x%08X %u ms | drive %s",
          (unsigned)x.n, (double)x.totalS, rd, rc, (double)x.mbRead, (double)x.cpuS, x.creates, x.fails, x.errs, x.inflErrs, x.misses, x.slow,
          x.modded, x.maxHash, x.maxMs, g_drive);
}

struct Sum {
    uint64_t creates = 0, us = 0;
    uint32_t fails = 0, misses = 0, errs = 0, slow = 0, modded = 0;
} g_lastSum;
void Summary() {
    Sum s;
    s.creates = g_c.creates.load(); s.us = g_c.createUs.load(); s.fails = g_c.fails.load(); s.misses = g_c.misses.load();
    s.errs = g_c.errs.load(); s.slow = g_c.slow.load(); s.modded = g_c.modded.load();
    const Sum& a = g_lastSum;
    const uint64_t dc = s.creates - a.creates;
    if (!dc && s.fails == a.fails && s.misses == a.misses && s.errs == a.errs) return;
    g_log("ASSETS 30s: %llu creates (avg %.2f ms), failed %u, lookup misses %u, game errors %u, slow %u, modded %u | session %llu creates, "
          "%u failed, %u misses, %u errors",
          (unsigned long long)dc, dc ? (double)(s.us - a.us) / 1000.0 / (double)dc : 0.0, s.fails - a.fails, s.misses - a.misses,
          s.errs - a.errs, s.slow - a.slow, s.modded - a.modded, (unsigned long long)s.creates, s.fails, s.misses, s.errs);
    g_lastSum = s;
}

// Start, or the poller thread between loads (menu row): set the mode; the first time it is >= 1, read the Mod Forge outfit
// list and install the hooks. Same signatures and the same live-code patch (codepatch::Patch: one interlocked write, else
// the jmp-$ park) as at startup, which also runs while game threads are up. Off later = hooks pass through, nothing recorded.
void ApplyMode(int m) {
    m = m < 0 ? 0 : m > 2 ? 2 : m;
    g_mode = m;
    g_hs.mode = m;
    if (m >= 1 && !g_hookTried) {
        g_hookTried = true;
        g_hs.why = "";
        LoadModForge(g_dir);
        InstallHooks();
    } else if (m == 0) {
        g_hs.why = g_hookTried ? "turned off in the menu (hooks pass through until restart)" : "[Debug] AssetLog = 0";
    } else if (!strcmp(g_hs.why, "turned off in the menu (hooks pass through until restart)")) {
        g_hs.why = "";
    }
}

// GH #297: TSC cycles per us for the create on-CPU split (QueryThreadCycleTime counts TSC cycles). 250 ms at poller start.
void Calibrate() {
    LARGE_INTEGER f, q0, q1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&q0);
    const uint64_t t0 = __rdtsc();
    Sleep(250);
    QueryPerformanceCounter(&q1);
    const uint64_t t1 = __rdtsc();
    const double c = CalibrateCyclesPerUs(t0, t1, (uint64_t)q0.QuadPart, (uint64_t)q1.QuadPart, (uint64_t)f.QuadPart);
    g_cyclesPerUs.store(c);
    if (g_log) g_log("ASSETS: create on-CPU split %s (%.0f TSC cycles/us; GH #297: loading screens vs world, waiting vs working)",
                     c > 0.0 ? "on" : "off - TSC calibration failed", c);
}
// Every poller tick: the time, process reads and CPU since the last tick go to the bucket the game is in now; every 10 s a world
// snapshot for the 60 s window.
void ProcTick(bool inLoad) {
    static uint64_t q = 0, io = 0, cpu = 0, lastSnap = 0;
    const uint64_t qn = Qpc(), ion = IoRead(), cpun = ProcCpu();
    if (q) {
        g_procLock.Lock();
        ProcAcc& p = g_proc[inLoad ? 0 : 1];
        p.s += (double)(qn - q) * g_qpcUs / 1e6;
        if (ion >= io) p.readMb += (double)(ion - io) / (1024.0 * 1024.0);
        if (cpun >= cpu) p.cpuS += (double)(cpun - cpu) / 1e7;
        const uint64_t t = GetTickCount64();
        if (!lastSnap || t - lastSnap >= 10000) {
            lastSnap = t;
            g_wring.Push(WorldSnap{GetSplit(g_cw[1]), g_proc[1]});
        }
        g_procLock.Unlock();
    }
    q = qn;
    io = ion;
    cpu = cpun;
}

DWORD WINAPI Poller(LPVOID) {
    Calibrate();
    const uint32_t gmOff = gamerva::IsDlc2() ? 0x592u : 0x58Au;
    LateLookup gmAt, stAt;  // the level-load flag's object, the stage state's
    uint32_t gmPtr = 0, stPtr = 0;
    bool in = false;
    int closeTicks = 0;
    uint64_t lastSum = GetTickCount64();
    for (;;) {
        if (gmAt.Tick([] { return Grva(0x4759910); })) {
            gmPtr = gmAt.at;
            g_loadsSeen = gmPtr != 0;
            if (!gmPtr) g_log("LOADTIME: off - the level-load flag was not found%s", gamerva::g_missWhy ? gamerva::MissTail() : " on this game version");
            else if (gmAt.tries > 1) g_log("LOADTIME: the level-load flag was found at try %d - load times count from now on", gmAt.tries);
        }
        if (stAt.Tick([] { return Grva(0x45B9E58); })) stPtr = stAt.at;
        Sleep(50);
        uint8_t flag = 0;
        uintptr_t gm = 0, st = 0;
        const bool ok = gmPtr && Rd(g_base + gmPtr, gm) && gm && Rd(gm + gmOff, flag);
        if (ok && flag && !in) {
            in = true;
            closeTicks = 0;
            OpenLoad(DayMs());
        } else if (in && (!ok || !flag)) {
            if (++closeTicks >= 2) {  // 100 ms clear: one torn read does not end a load
                in = false;
                CloseLoad();
            }
        } else {
            closeTicks = 0;
        }
        if (!in && g_want.load(std::memory_order_relaxed) >= 0) {  // menu row: never while a level load is running
            const int w = g_want.exchange(-1);
            if (w >= 0 && w != g_mode.load()) {
                ApplyMode(w);
                g_log("ASSETS: AssetLog %d from the menu (hooks: create %d, lookup %d, errlog %d%s%s)", w, g_hs.create, g_hs.lookup,
                      g_hs.errlog, g_hs.why[0] ? " - " : "", g_hs.why);
            }
        }
        if (in && !g_open.qReady && stPtr) {
            int ss = 0;
            const bool rd = Rd(g_base + stPtr, st) && st && Rd(st + 0x760, ss);
            if (ReadyStep(g_open.ready, rd, ss)) g_open.qReady = Qpc();
        }
        ProcTick(in);
        const uint64_t t = GetTickCount64();
        if (g_mode >= 1 && t - lastSum >= 30000) {
            lastSum = t;
            Summary();
        }
    }
}

}  // namespace

void Start(const StartInfo& info) {
    g_log = info.log;
    g_base = info.base;
    if (!g_log || !g_base) return;
    const int mode = (int)GetPrivateProfileIntW(L"Debug", L"AssetLog", 0, info.iniPath);
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_qpcUs = 1e6 / (double)f.QuadPart;
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir = exe;
    dir.resize(dir.find_last_of(L"\\/") + 1);
    DescribeDrive(exe);
    g_dir = dir;
    ApplyMode(mode);
    HANDLE th = CreateThread(nullptr, 64 * 1024, &Poller, nullptr, 0, nullptr);
    if (th) {
        CloseHandle(th);
        g_pollerOn = true;
    }
    g_log("ASSETS: AssetLog %d, LOADTIME %s, game drive %s", g_mode.load(), th ? "on" : "off (no thread)", g_drive);
}

bool SetMode(int mode, char* reply, size_t n) {
    mode = mode < 0 ? 0 : mode > 2 ? 2 : mode;
    static const char* const kName[] = {"Off", "Basic", "Verbose"};
    if (!g_pollerOn.load()) {
        if (reply && n) snprintf(reply, n, "Asset loading log %s takes effect after restart.", kName[mode]);
        return false;
    }
    g_want = mode;
    if (reply && n) {
        if (mode == 0)
            snprintf(reply, n, "Asset loading log off now (load times stay in the Report).");
        else if (g_hookTried && !g_hs.create && !g_hs.lookup && !g_hs.errlog)
            snprintf(reply, n, "Asset loading log %s: asset hooks are not available (%s); load times still go in the Report.", kName[mode],
                     g_hs.why[0] ? g_hs.why : "not found on this game build");
        else
            snprintf(reply, n, "Asset loading log %s: on within a second (waits for any load to finish).", kName[mode]);
    }
    return true;
}

bool Running() { return g_pollerOn.load(); }

bool CurrentLoad(uint32_t* number, uint32_t* ageMs) {
    const uint32_t n = g_curLoad.load(std::memory_order_relaxed);
    const uint64_t q0 = g_curLoadQ0.load(std::memory_order_relaxed);
    if (number) *number = n;
    if (ageMs) *ageMs = 0;
    if (!g_loadsSeen.load(std::memory_order_relaxed)) return false;
    if (!n || !q0) return true;
    const uint64_t q = Qpc();
    const double ms = q > q0 ? (double)(q - q0) * g_qpcUs / 1000.0 : 0.0;
    if (ageMs) *ageMs = ms > 2e9 ? 2000000000u : (uint32_t)ms;
    return true;
}

// GH #297: "where create time went" - loading screens vs world, on-CPU vs waiting, the world's read rate and CPU, the last 60 s.
size_t WorldText(char* out, size_t cap, bool crash) {
    if (cap < 2) return 0;
    out[0] = 0;
    if (g_mode.load() <= 0 || !g_hs.create) return 0;  // no create hooks: nothing measured
    WorldInput in;
    in.cyclesPerUs = g_cyclesPerUs.load();
    in.load = GetSplit(g_cw[0]);
    in.world = GetSplit(g_cw[1]);
    const bool locked = g_procLock.TryLock(crash ? 1024 : 1 << 20);
    if (locked) {
        in.procLoad = g_proc[0];
        in.procWorld = g_proc[1];
        if (g_wring.Ready()) {
            const WorldSnap& a = g_wring.Base();
            const WorldSnap& b = g_wring.Newest();
            in.haveWin = true;
            in.winC = Minus(b.c, a.c);
            in.winP = ProcAcc{b.p.s - a.p.s, b.p.readMb - a.p.readMb, b.p.cpuS - a.p.cpuS};
        }
        g_procLock.Unlock();
    }
    in.haveProc = locked;
    return WorldSectionText(out, cap, in);
}

size_t LoadTimesText(char* out, size_t cap, bool crash) {
    LoadRec r[LoadBook::N];
    int n = 0, total = 0;
    const bool locked = g_bookLock.TryLock(crash ? 1024 : 1 << 20);
    n = g_book.Read(r, LoadBook::N);
    total = g_book.total;
    if (locked) g_bookLock.Unlock();
    Event s[Slowest::N];
    int ns = 0;
    const bool sl = g_slowLock.TryLock(crash ? 1024 : 1 << 20);
    ns = g_slow.n;
    for (int i = 0; i < ns; ++i) s[i] = g_slow.e[i];
    if (sl) g_slowLock.Unlock();
    const bool hooks = g_hs.create > 0;
    return assetlog::LoadTimesText(out, cap, r, n, total, g_drive, s, ns, hooks, DayMs(), g_mode.load(std::memory_order_relaxed));
}

size_t AssetText(char* out, size_t cap, bool crash) {
    static Event ev[kRing];
    const int n = g_ring.Read(ev, kRing);
    size_t k = WorldText(out, cap, crash);  // GH #297: first, so a long event list cannot push it out of the section budget
    return k + assetlog::AssetText(out + k, cap - k, g_hs, g_c, ev, n, g_ring.Total());
}

}  // namespace assetlog
