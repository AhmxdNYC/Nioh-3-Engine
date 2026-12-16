// padguard.cpp - PadListGuard ([General] PadListGuard = 1 by default; GitHub #79 / #55). See padguard.h / padguard_cave.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "gamerva.h"
#include <tlhelp32.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "padguard.h"
#include "padguard_cave.h"
#include "../../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace padguard {
namespace {

using padguard_cave::kNumSites;
using padguard_cave::kWalks;

void (*g_log)(const char*, ...) = nullptr;
uint8_t* g_page = nullptr;
uintptr_t g_base = 0;
uint32_t g_installed = 0;  // bit k = kWalks[k] guarded
uintptr_t g_siteAt[kNumSites] = {};
bool g_mapOn[2] = {};  // map-miss cave installed: [0] = #96 at() 431690, [1] = #115 at() 431E6C
const padguard_cave::MapLayout* const kMapAt[2] = {&padguard_cave::kMap1, &padguard_cave::kMap2};
const char* const kMapTag[2] = {"#96", "#115"};
bool g_nullOn[2] = {};  // null-node guard inside at(): [0] = 4316E2 (#96 map), [1] = 431EBE (#115 map, PC2 #167794)
const padguard_cave::NullLayout* const kNullAt[2] = {&padguard_cave::kNull1, &padguard_cave::kNull2};
uintptr_t g_nullSite[2] = {};

volatile long* MapCounter(int m) { return (volatile long*)(g_page + kMapAt[m]->counter); }
volatile long* NullCounter(int m) { return (volatile long*)(g_page + kNullAt[m]->counter); }

uint8_t* AllocIn(uintptr_t from, uintptr_t to, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + g - 1) & ~(g - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + g - 1) & ~(g - 1);
            if (c >= from && c + size <= re && c + size <= to)
                if (void* p = VirtualAlloc((void*)c, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}
uint8_t* AllocNear(uintptr_t lo, uintptr_t hi, size_t size) {
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    if (uint8_t* p = AllocIn(hi, hi + reach, size)) return p;
    return AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo, size);
}

struct Write {
    uint8_t* at;
    uint8_t bytes[16];
    unsigned len;
};
constexpr int kMaxWrites = kNumSites + 4;  // + the #96 and #115 map-miss sites + their two null-node sites

// Same scheme as asyncslots.cpp / drawprep.cpp FrozenWrite: all other threads suspended, none stopped strictly inside a site
// (a thread at a site's first byte is at an instruction boundary in both encodings; the replaced cmp / je contain no call, so
// no return address points inside one). No heap / CRT use while threads are suspended.
bool FrozenWrite(Write* w, int n) {
    if (n < 0 || n > kMaxWrites) return false;
    DWORD oldProt[kMaxWrites] = {};
    for (int i = 0; i < n; ++i)
        if (!VirtualProtect(w[i].at, w[i].len, PAGE_EXECUTE_READWRITE, &oldProt[i])) {
            for (int j = 0; j < i; ++j) { DWORD t; VirtualProtect(w[j].at, w[j].len, oldProt[j], &t); }
            return false;
        }
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    constexpr int kMaxT = 1024;
    static DWORD tids[kMaxT];
    static HANDLE hs[kMaxT];
    static bool sus[kMaxT];
    bool written = false;
    for (int attempt = 0; attempt < 200 && !written; ++attempt) {
        int nt = 0;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap != INVALID_HANDLE_VALUE) {
            THREADENTRY32 te{};
            te.dwSize = sizeof(te);
            for (BOOL ok = Thread32First(snap, &te); ok && nt < kMaxT; ok = Thread32Next(snap, &te))
                if (te.th32OwnerProcessID == pid && te.th32ThreadID != self) tids[nt++] = te.th32ThreadID;
            CloseHandle(snap);
        }
        int nh = 0;
        for (int i = 0; i < nt; ++i)
            if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tids[i])) hs[nh++] = h;
        // ---- frozen section ----
        for (int i = 0; i < nh; ++i) sus[i] = SuspendThread(hs[i]) != (DWORD)-1;
        bool clash = false;
        for (int i = 0; i < nh && !clash; ++i) {
            if (!sus[i]) continue;
            CONTEXT ctx{};
            ctx.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(hs[i], &ctx)) continue;
            for (int k = 0; k < n; ++k)
                if (ctx.Rip > (uintptr_t)w[k].at && ctx.Rip < (uintptr_t)w[k].at + w[k].len) { clash = true; break; }
        }
        if (!clash) {
            for (int k = 0; k < n; ++k) memcpy(w[k].at, w[k].bytes, w[k].len);
            FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
            written = true;
        }
        for (int i = 0; i < nh; ++i)
            if (sus[i]) ResumeThread(hs[i]);
        // ---- end frozen section ----
        for (int i = 0; i < nh; ++i) CloseHandle(hs[i]);
        if (!written) Sleep(1 + attempt % 4);
    }
    for (int i = 0; i < n; ++i) { DWORD t; VirtualProtect(w[i].at, w[i].len, oldProt[i], &t); }
    if (!written) return false;
    for (int i = 0; i < n; ++i)
        if (memcmp(w[i].at, w[i].bytes, w[i].len) != 0) return false;
    return true;
}

volatile long* Counter(int k) { return (volatile long*)(g_page + padguard_cave::kCounters + 4 * k); }

// One line per hit: every hit of a site is logged up to its 20th, then at most one line per site every 10 s (with the total).
DWORD WINAPI Watch(void*) {
    long seen[kNumSites] = {}, lines[kNumSites] = {};
    ULONGLONG lastLine[kNumSites] = {};
    long mapSeen[2] = {}, mapLines[2] = {}, nullSeen[2] = {}, nullLines[2] = {};
    ULONGLONG mapLast[2] = {}, nullLast[2] = {};
    for (;;) {
        Sleep(100);
        const ULONGLONG now = GetTickCount64();
        for (int m = 0; m < 2; ++m) {
            if (!g_mapOn[m] || *MapCounter(m) == mapSeen[m] || (mapLines[m] >= 20 && now - mapLast[m] < 10000)) continue;
            mapSeen[m] = *MapCounter(m);
            mapLast[m] = now;
            ++mapLines[m];
            g_log("PADGUARD: pad missing from the pad map (hit %ld) - read as no input this frame (%s)%s", mapSeen[m], kMapTag[m],
                  mapLines[m] == 20 ? " - further hits: one line per 10 s" : "");
        }
        for (int m = 0; m < 2; ++m) {
            if (!g_nullOn[m] || *NullCounter(m) == nullSeen[m] || (nullLines[m] >= 20 && now - nullLast[m] < 10000)) continue;
            nullSeen[m] = *NullCounter(m);
            nullLast[m] = now;
            ++nullLines[m];
            g_log("PADGUARD: null node in the pad map lookup at +%X (hit %ld) - read as no input this frame (%s, #167794)%s",
                  (unsigned)(g_nullSite[m] - g_base), nullSeen[m], kMapTag[m],
                  nullLines[m] == 20 ? " - further hits: one line per 10 s" : "");
        }
        for (int k = 0; k < kNumSites; ++k) {
            if (!(g_installed & (1u << k))) continue;
            const long c = *Counter(k);
            if (c == seen[k]) continue;
            if (lines[k] >= 20 && now - lastLine[k] < 10000) continue;
            seen[k] = c;
            lastLine[k] = now;
            ++lines[k];
            g_log("PADGUARD: null list link at +%X (hit %ld)%s", (unsigned)(g_siteAt[k] - g_base), c,
                  lines[k] == 20 ? " - further hits of this walk: one line per 10 s" : "");
        }
    }
}

}  // namespace

long MapHits() {
    if (!g_page) return 0;
    long n = 0;
    for (int m = 0; m < 2; ++m)
        if (g_mapOn[m]) n += *MapCounter(m);
    for (int m = 0; m < 2; ++m)
        if (g_nullOn[m]) n += *NullCounter(m);
    return n;
}

long Hits() {
    if (!g_page) return 0;
    long n = 0;
    for (int k = 0; k < kNumSites; ++k)
        if (g_installed & (1u << k)) n += *Counter(k);
    return n;
}

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.base || !info.iniPath) return;
    g_base = info.base;
    const int want = (int)GetPrivateProfileIntW(L"General", L"PadListGuard", 1, info.iniPath);
    if (want == 0) {
        g_log("PADGUARD: off ([General] PadListGuard = 0) - the pad list walks are stock");
        return;
    }
    // verify every site: exact original bytes and the first instruction at its exit; each installs on its own
    uintptr_t site[kNumSites] = {}, exitAt[kNumSites] = {};
    uint32_t okMask = 0;
    char skipped[256] = "";
    size_t so = 0;
    for (int k = 0; k < kNumSites; ++k) {
        const padguard_cave::Site& s = kWalks[k];
        site[k] = info.base + Grva(kWalks[k].rva);  // 0 on another build when the pattern is missing / not unique
        bool ok = site[k] != info.base && padguard_cave::Shaped(s);
        if (ok) ok = memcmp((const void*)site[k], s.orig, s.len) == 0;
        if (ok) {
            exitAt[k] = padguard_cave::ExitOf(s, site[k]);
            ok = memcmp((const void*)exitAt[k], s.exitBytes, s.exitLen) == 0;
        }
        if (ok) okMask |= 1u << k;
        else if (so + 12 < sizeof skipped) so += (size_t)snprintf(skipped + so, sizeof skipped - so, " %X", kWalks[k].rva);
    }
    if (!okMask) {
        g_log("PADGUARD: not installed (pad manager code bytes differ at every site - another patch or build)");
        PSkip_Off("EngineFix", "PADGUARD", "PadListGuard");  // #163749
        return;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)info.base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(info.base + dos->e_lfanew);
    g_page = AllocNear(info.base, info.base + nt->OptionalHeader.SizeOfImage, 4096);
    if (!g_page) {
        g_log("PADGUARD: not installed (no executable page within 2 GB of the image)");
        return;
    }
    uint8_t* const p = g_page;
    memset(p, 0xCC, 4096);
    memset(p + padguard_cave::kCounters, 0, 4 * kNumSites);
    for (const padguard_cave::MapLayout* L : kMapAt) {
        memset(p + L->scratch, 0, padguard_cave::kMapScratchLen);
        memset(p + L->counter, 0, 4);
    }
    for (const padguard_cave::NullLayout* L : kNullAt) memset(p + L->counter, 0, 4);
    // caves + chained unwind info (host function's own RUNTIME_FUNCTION): a stack walk stopped inside a cave unwinds like the
    // host's loop. The cave's jumps carry a REX 40 prefix so RtlVirtualUnwind never mistakes them for an epilogue tail jump.
    const uintptr_t tableBase = (uintptr_t)p < info.base ? (uintptr_t)p : info.base;
    auto* rf = (RUNTIME_FUNCTION*)(p + padguard_cave::kTable);
    int nrf = 0;
    Write w[kMaxWrites];
    int nw = 0;
    for (int k = 0; k < kNumSites; ++k) {
        if (!(okMask & (1u << k))) continue;
        const padguard_cave::Site& s = kWalks[k];
        uint8_t* cave = p + padguard_cave::kBlock * k;
        const size_t len = padguard_cave::Build(cave, s, site[k] + s.len, exitAt[k], (uintptr_t)Counter(k));
        if (!len || !padguard_cave::SiteBytes(w[nw].bytes, s, site[k], (uintptr_t)cave)) {
            okMask &= ~(1u << k);
            continue;
        }
        DWORD64 hostBase = 0;
        if (const PRUNTIME_FUNCTION host = RtlLookupFunctionEntry(site[k], &hostBase, nullptr)) {
            uint8_t* uw = p + padguard_cave::kUnwind + 16 * k;
            padguard_cave::WriteChained(uw, tableBase, hostBase + host->BeginAddress, hostBase + host->EndAddress,
                                        hostBase + (host->UnwindData & ~1u), host->UnwindData & 1u);
            rf[nrf].BeginAddress = (DWORD)((uintptr_t)cave - tableBase);
            rf[nrf].EndAddress = (DWORD)((uintptr_t)cave + len - tableBase);
            rf[nrf].UnwindData = (DWORD)((uintptr_t)uw - tableBase);
            ++nrf;
        }
        w[nw].at = (uint8_t*)site[k];
        w[nw].len = s.len;
        ++nw;
    }
    // map misses (padguard_cave.h): an at()'s miss path returns a zeroed value to its pad callers instead of throwing.
    // m = 0: #96 at() 431690 (9 pad-walk calls); m = 1: #115 at() 431E6C (7 pad-state calls). Each installs on its own.
    {
        using namespace padguard_cave;
        // every address resolved here, through Grva (rvas.json), before the shared install loop below
        uintptr_t callAt[2][16] = {};
        for (int i = 0; i < kNumAtCalls; ++i) callAt[0][i] = info.base + Grva(kAtCalls[i]);
        for (int i = 0; i < kNumAt2Calls; ++i) callAt[1][i] = info.base + Grva(kAt2Calls[i]);
        struct MapSite {
            uintptr_t fn, miss;
            const uint8_t* orig;
            const uintptr_t* calls;
            int nCalls;
        };
        const MapSite maps[2] = {
            {info.base + Grva(kAtFn), info.base + Grva(kAtMiss), kAtMissOrig, callAt[0], kNumAtCalls},
            {info.base + Grva(kAt2Fn), info.base + Grva(kAt2Miss), kAt2MissOrig, callAt[1], kNumAt2Calls}};
        static_assert(kNumAtCalls <= 16 && kNumAt2Calls <= 16, "return tables hold 16");
        for (int m = 0; m < 2; ++m) {
            const MapSite& ms = maps[m];
            const MapLayout& L = *kMapAt[m];
            const uintptr_t miss = ms.miss, atFn = ms.fn;
            const uint8_t* mb = (const uint8_t*)miss;
            bool ok = miss != info.base && atFn != info.base && mb[0] == 0x48 && mb[1] == 0x8D && mb[2] == 0x0D && mb[7] == 0xE8;
            // the cave returns with `add rsp,28h ; ret`, so at() must open with exactly `sub rsp,28h` (no pushes) - regression #110682
            static const uint8_t kAtHead[4] = {0x48, 0x83, 0xEC, 0x28};
            if (ok) ok = memcmp((const void*)atFn, kAtHead, sizeof kAtHead) == 0;
            // v2.02: the whole miss path must be the exact original bytes (other builds: shape + string + calls below)
            if (ok && info.knownBuild) ok = memcmp(mb, ms.orig, kAtMissLen) == 0;
            uintptr_t msg = 0, thrower = 0, rets[16] = {};
            if (ok) {
                int32_t d;
                memcpy(&d, mb + 3, 4);
                msg = miss + 7 + (intptr_t)d;
                thrower = CallTarget(miss + 7);
                static const char kMsg[] = "invalid unordered_map<K, T> key";
                ok = memcmp((const void*)msg, kMsg, sizeof kMsg) == 0;
            }
            int nRets = 0;
            int nSkipped = 0;
            for (int i = 0; ok && i < ms.nCalls; ++i) {
                const uintptr_t c = ms.calls[i];
                if (c != info.base && *(const uint8_t*)c == 0xE8 && CallTarget(c) == atFn)
                    rets[nRets++] = c + 5;
                else
                    ++nSkipped;
            }
            if (ok && nRets > 0 && nSkipped > 0)
                g_log("PADGUARD: pad map guard %s: %d of %d call sites guarded (%d inlined/non-call on this build, skipped)",
                      kMapTag[m], nRets, ms.nCalls, nSkipped);
            const size_t len = (ok && nRets > 0) ? BuildMapMiss(p, rets, nRets, msg, thrower, L) : 0;
            const intptr_t jd = (intptr_t)(p + L.cave) - (intptr_t)(miss + 5);
            if (!len || jd < INT32_MIN || jd > INT32_MAX) {
                g_log("PADGUARD: pad map guard %s not installed (at() bytes or its pad calls differ - another patch or build)",
                      kMapTag[m]);
                PSkip_Off("EngineFix", m == 0 ? "PADGUARD pad map guard #96" : "PADGUARD pad map guard #115", "PadListGuard");  // #163749
                continue;
            }
            Write& mw = w[nw];
            const int32_t v = (int32_t)jd;
            mw.bytes[0] = 0xE9;
            memcpy(mw.bytes + 1, &v, 4);
            for (unsigned i = 5; i < kAtMissLen; ++i) mw.bytes[i] = 0xCC;  // the throw call never returns: never executed
            mw.at = (uint8_t*)miss;
            mw.len = kAtMissLen;
            DWORD64 hostBase = 0;
            if (const PRUNTIME_FUNCTION host = RtlLookupFunctionEntry(miss, &hostBase, nullptr)) {
                uint8_t* uw = p + L.unwind;
                WriteChained(uw, tableBase, hostBase + host->BeginAddress, hostBase + host->EndAddress,
                             hostBase + (host->UnwindData & ~1u), host->UnwindData & 1u);
                rf[nrf].BeginAddress = (DWORD)((uintptr_t)(p + L.cave) - tableBase);
                rf[nrf].EndAddress = (DWORD)((uintptr_t)(p + L.cave) + len - tableBase);
                rf[nrf].UnwindData = (DWORD)((uintptr_t)uw - tableBase);
                ++nrf;
            }
            ++nw;
            g_mapOn[m] = true;
        }
        // null node inside each at() (PC2 #167794): its own null check runs before the compare that reads [node+10h].
        // Only where that at()'s miss path is guarded, so a null node always ends as the zeroed "no input" value.
        for (int m = 0; m < 2; ++m) {
            if (!g_mapOn[m]) continue;
            const NullLayout& L = *kNullAt[m];
            const uintptr_t nsite = maps[m].miss - kNullOff;
            const uintptr_t cold = NullShaped((const uint8_t*)nsite) ? NullCold(nsite) : 0;
            const size_t len = cold ? BuildNull(p + L.cave, nsite + kNullLen, cold, maps[m].miss, (uintptr_t)(p + L.counter)) : 0;
            const intptr_t jd = (intptr_t)(p + L.cave) - (intptr_t)(nsite + 5);
            if (!len || jd < INT32_MIN || jd > INT32_MAX) {
                g_log("PADGUARD: null-node guard %s not installed (at() loop bytes differ - another patch or build)", kMapTag[m]);
                PSkip_Off("EngineFix", "PADGUARD null-node guard", "PadListGuard");  // #168694 fail-soft report
                continue;
            }
            Write& nwr = w[nw];
            const int32_t v = (int32_t)jd;
            nwr.bytes[0] = 0xE9;
            memcpy(nwr.bytes + 1, &v, 4);
            for (unsigned i = 5; i < kNullLen; ++i) nwr.bytes[i] = 0x90;
            nwr.at = (uint8_t*)nsite;
            nwr.len = kNullLen;
            DWORD64 hostBase = 0;
            if (const PRUNTIME_FUNCTION host = RtlLookupFunctionEntry(nsite, &hostBase, nullptr)) {
                uint8_t* uw = p + L.unwind;
                WriteChained(uw, tableBase, hostBase + host->BeginAddress, hostBase + host->EndAddress,
                             hostBase + (host->UnwindData & ~1u), host->UnwindData & 1u);
                rf[nrf].BeginAddress = (DWORD)((uintptr_t)(p + L.cave) - tableBase);
                rf[nrf].EndAddress = (DWORD)((uintptr_t)(p + L.cave) + len - tableBase);
                rf[nrf].UnwindData = (DWORD)((uintptr_t)uw - tableBase);
                ++nrf;
            }
            ++nw;
            g_nullSite[m] = nsite;
            g_nullOn[m] = true;
        }
    }
    FlushInstructionCache(GetCurrentProcess(), p, 4096);
    const bool unwound = nrf > 0 && RtlAddFunctionTable(rf, (DWORD)nrf, tableBase);
    if (!nw || !FrozenWrite(w, nw)) {
        if (unwound) RtlDeleteFunctionTable(rf);
        g_mapOn[0] = g_mapOn[1] = false;
        g_nullOn[0] = g_nullOn[1] = false;
        g_log("PADGUARD: not installed (site write failed)");
        return;
    }
    if (g_mapOn[0]) g_log("PADGUARD: pad map guard installed at +%X (#96: a pad missing from the pad map reads as no input for "
                          "that frame instead of crashing)", (unsigned)Grva(padguard_cave::kAtMiss));
    if (g_mapOn[1]) g_log("PADGUARD: pad map guard installed at +%X (#115: a pad missing from the pad state map reads as no "
                          "input for that frame instead of crashing)", (unsigned)Grva(padguard_cave::kAt2Miss));
    for (int m = 0; m < 2; ++m)
        if (g_nullOn[m]) g_log("PADGUARD: null-node guard installed at +%X (%s map lookup, #167794: a pad state map node freed by a "
                               "rehash on another thread reads as no input for that frame instead of crashing)",
                               (unsigned)(g_nullSite[m] - info.base), kMapTag[m]);
    for (int k = 0; k < kNumSites; ++k) g_siteAt[k] = site[k];
    g_installed = okMask;
    if (HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h);
    int nWalks = 0;  // walk sites written (nw also counts the map sites)
    for (int k = 0; k < kNumSites; ++k) nWalks += (int)((okMask >> k) & 1u);
    char list[256];
    size_t lo = 0;
    list[0] = 0;
    for (int k = 0; k < kNumSites; ++k)
        if ((okMask & (1u << k)) && lo + 12 < sizeof list) lo += (size_t)snprintf(list + lo, sizeof list - lo, " %X", (unsigned)(site[k] - info.base));
    g_log("PADGUARD: installed at %d of %d pad list walks (%s) -%s; unwind %s - [General] PadListGuard = %d (#79/#55: a null link "
          "ends that walk for the frame instead of crashing)",
          nWalks, kNumSites, info.knownBuild ? "v2.02" : "found by pattern", list, unwound ? "registered" : "NOT registered", want);
    if (skipped[0]) {
        g_log("PADGUARD: walks NOT guarded (bytes differ - another patch or build):%s", skipped);
        PSkip_Off("EngineFix", "PADGUARD pad list walks", "PadListGuard");  // #163749: some walks unguarded
    }
}

}  // namespace padguard
