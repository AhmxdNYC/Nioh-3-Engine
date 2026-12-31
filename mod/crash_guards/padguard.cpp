// padguard.cpp - PadListGuard ([General] PadListGuard = 1 by default; GitHub #79 / #55). See padguard.h / padguard_cave.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../shared/gamerva.h"
#include "../shared/codepatch.h"
#include <tlhelp32.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "padguard.h"
#include "padguard_cave.h"
#include "padguard_inline.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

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
padguard_cave::InlineSite g_inline;  // the ninth caller's own copy of the #96 lookup (padguard_inline.h); head = 0: not guarded

volatile long* MapCounter(int m) { return (volatile long*)(g_page + kMapAt[m]->counter); }
// AllocIn / AllocNear / FrozenWrite: mod/shared/codepatch.h (rewrite M6 F1).
volatile long* NullCounter(int m) { return (volatile long*)(g_page + kNullAt[m]->counter); }
volatile long* InlineCounter(int m) {  // 0 = pad not in the map, 1 = null node
    return (volatile long*)(g_page + (m ? padguard_cave::kInline.nullCounter : padguard_cave::kInline.missCounter));
}

struct Write {
    uint8_t* at;
    uint8_t bytes[16];
    unsigned len;
};
constexpr int kMaxWrites = kNumSites + 6;  // + the #96 and #115 map-miss sites + their two null-node sites + the inlined lookup's two

// Same scheme as asyncslots.cpp / drawprep.cpp FrozenWrite: all other threads suspended, none stopped strictly inside a site
// (a thread at a site's first byte is at an instruction boundary in both encodings; the replaced cmp / je contain no call, so
// no return address points inside one). No heap / CRT use while threads are suspended.

volatile long* Counter(int k) { return (volatile long*)(g_page + padguard_cave::kCounters + 4 * k); }

// One line per hit: every hit of a site is logged up to its 20th, then at most one line per site every 10 s (with the total).
DWORD WINAPI Watch(void*) {
    long seen[kNumSites] = {}, lines[kNumSites] = {};
    ULONGLONG lastLine[kNumSites] = {};
    long mapSeen[2] = {}, mapLines[2] = {}, nullSeen[2] = {}, nullLines[2] = {};
    ULONGLONG mapLast[2] = {}, nullLast[2] = {};
    long inSeen[2] = {}, inLines[2] = {};
    ULONGLONG inLast[2] = {};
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
        for (int m = 0; m < 2; ++m) {
            const long c = g_inline.head ? *InlineCounter(m) : 0;
            if (c == inSeen[m] || (inLines[m] >= 20 && now - inLast[m] < 10000)) continue;
            inSeen[m] = c;
            inLast[m] = now;
            ++inLines[m];
            g_log("PADGUARD: %s at +%X (hit %ld) - this pad is passed over this frame (#96, inlined lookup)%s",
                  m ? "null node in the pad map lookup" : "pad missing from the pad map", (unsigned)(g_inline.head - g_base), c,
                  inLines[m] == 20 ? " - further hits: one line per 10 s" : "");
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

// Install state shared by Start's steps: the cave page, its RUNTIME_FUNCTION table and the pending site writes.
struct Install {
    uint8_t* p;
    uintptr_t tableBase;
    RUNTIME_FUNCTION* rf;
    int nrf;
    Write w[kMaxWrites];
    int nw;
};

// Every walk site: exact original bytes and the first instruction at its exit; each installs on its own. Bit k = kWalks[k]
// ok; the others are listed in skipped (" %X" per rva).
uint32_t VerifyWalks(uintptr_t base, const padguard_cave::Site** row, uintptr_t* site, uintptr_t* exitAt, char* skipped, size_t cap) {
    uint32_t okMask = 0;
    size_t so = 0;
    for (int k = 0; k < kNumSites; ++k) {
        site[k] = base + Grva(kWalks[k].rva);  // 0 on another build when the pattern is missing / not unique
        const padguard_cave::Site& s = site[k] != base ? padguard_cave::SiteAt(k, (const uint8_t*)site[k]) : kWalks[k];
        row[k] = &s;
        bool ok = site[k] != base && padguard_cave::Shaped(s);
        if (ok) ok = memcmp((const void*)site[k], s.orig, s.len) == 0;
        if (ok) {
            exitAt[k] = padguard_cave::ExitOf(s, site[k]);
            ok = memcmp((const void*)exitAt[k], s.exitBytes, s.exitLen) == 0;
        }
        if (ok) okMask |= 1u << k;
        else if (so + 12 < cap) so += (size_t)snprintf(skipped + so, cap - so, " %X", kWalks[k].rva);
    }
    return okMask;
}

// Chained unwind info for a cave at [cave, cave+len) hosted by the function containing `at` (no host: no entry added).
void AddUnwind(Install& in, uintptr_t at, uint8_t* uw, uint8_t* cave, size_t len) {
    DWORD64 hostBase = 0;
    if (const PRUNTIME_FUNCTION host = RtlLookupFunctionEntry(at, &hostBase, nullptr)) {
        padguard_cave::WriteChained(uw, in.tableBase, hostBase + host->BeginAddress, hostBase + host->EndAddress,
                                    hostBase + (host->UnwindData & ~1u), host->UnwindData & 1u);
        in.rf[in.nrf].BeginAddress = (DWORD)((uintptr_t)cave - in.tableBase);
        in.rf[in.nrf].EndAddress = (DWORD)((uintptr_t)cave + len - in.tableBase);
        in.rf[in.nrf].UnwindData = (DWORD)((uintptr_t)uw - in.tableBase);
        ++in.nrf;
    }
}

// Walk caves for the verified sites; a site whose cave or jump cannot be built drops out of okMask.
void BuildWalkCaves(Install& in, uint32_t& okMask, const padguard_cave::Site* const* row, const uintptr_t* site, const uintptr_t* exitAt) {
    for (int k = 0; k < kNumSites; ++k) {
        if (!(okMask & (1u << k))) continue;
        const padguard_cave::Site& s = *row[k];
        uint8_t* cave = in.p + padguard_cave::kBlock * k;
        const size_t len = padguard_cave::Build(cave, s, site[k] + s.len, exitAt[k], (uintptr_t)Counter(k));
        if (!len || !padguard_cave::SiteBytes(in.w[in.nw].bytes, s, site[k], (uintptr_t)cave)) {
            okMask &= ~(1u << k);
            continue;
        }
        AddUnwind(in, site[k], in.p + padguard_cave::kUnwind + 16 * k, cave, len);
        in.w[in.nw].at = (uint8_t*)site[k];
        in.w[in.nw].len = s.len;
        ++in.nw;
    }
}

// The ninth caller's own copy of the #96 lookup (3.00.x, padguard_inline.h). thrower = what at()'s miss path calls.
void InstallInline(Install& in, const StartInfo& info, uintptr_t thrower) {
    using namespace padguard_cave;
    const uintptr_t walk = info.base + Grva(kInlineFn.rva), head = info.base + Grva(kInlineHead);
    const InlineSite s = walk != info.base && head != info.base ? FindInline(walk, head, thrower) : InlineSite();
    uint8_t* const cave = in.p + kInline.cave;
    Write& miss = in.w[in.nw];
    Write& node = in.w[in.nw + 1];
    const size_t len = s.head ? BuildNull(cave, s.head + kInlineLen, s.cold, s.miss, (uintptr_t)(in.p + kInline.nullCounter), kInlineNode) : 0;
    const intptr_t jd = (intptr_t)cave - (intptr_t)(s.head + 5);
    if (!len || jd < INT32_MIN || jd > INT32_MAX || !InlineMissBytes(miss.bytes, s.miss, (uintptr_t)(in.p + kInline.missCounter), s.next)) {
        g_log("PADGUARD: the inlined pad map lookup is not the game code I know - not guarded (#96, one caller of nine)");
        PSkip_Off("EngineFix", "PADGUARD inlined pad map lookup #96", "PadListGuard");
        return;
    }
    miss.at = (uint8_t*)s.miss;
    miss.len = kAtMissLen;
    const int32_t v = (int32_t)jd;
    node.bytes[0] = 0xE9;
    memcpy(node.bytes + 1, &v, 4);
    for (unsigned i = 5; i < kInlineLen; ++i) node.bytes[i] = 0x90;
    node.at = (uint8_t*)s.head;
    node.len = kInlineLen;
    in.nw += 2;
    AddUnwind(in, s.head, in.p + kInline.unwind, cave, len);
    g_inline = s;
}

// map misses (padguard_cave.h): an at()'s miss path returns a zeroed value to its pad callers instead of throwing.
// m = 0: #96 at() 431690 (9 pad-walk calls); m = 1: #115 at() 431E6C (7 pad-state calls). Each installs on its own.
void InstallMapGuards(Install& in, const StartInfo& info) {
    using namespace padguard_cave;
    uint8_t* const p = in.p;
    // every address resolved here, through Grva (rvas.json), before the shared install loop below
    uintptr_t callAt[2][16] = {};
    for (int i = 0; i < kNumAtCalls; ++i) callAt[0][i] = info.base + Grva(kAtCalls[i]);
    for (int i = 0; i < kNumAt2Calls; ++i) callAt[1][i] = info.base + Grva(kAt2Calls[i]);
    struct MapSite {
        uintptr_t fn, miss;
        const uintptr_t* calls;
        int nCalls;
    };
    const MapSite maps[2] = {
        {info.base + Grva(kAtFn), info.base + Grva(kAtMiss), callAt[0], kNumAtCalls},
        {info.base + Grva(kAt2Fn), info.base + Grva(kAt2Miss), callAt[1], kNumAt2Calls}};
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
        // the rest of the miss path is two distances, different on every build: where they lead is checked instead (string, calls)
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
        const uintptr_t last = ms.calls[ms.nCalls - 1];
        if (m == 0 && ok && last != info.base && *(const uint8_t*)last != 0xE8) {
            InstallInline(in, info, thrower);
            if (g_inline.head) --nSkipped;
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
        Write& mw = in.w[in.nw];
        const int32_t v = (int32_t)jd;
        mw.bytes[0] = 0xE9;
        memcpy(mw.bytes + 1, &v, 4);
        for (unsigned i = 5; i < kAtMissLen; ++i) mw.bytes[i] = 0xCC;  // the throw call never returns: never executed
        mw.at = (uint8_t*)miss;
        mw.len = kAtMissLen;
        AddUnwind(in, miss, p + L.unwind, p + L.cave, len);
        ++in.nw;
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
        Write& nwr = in.w[in.nw];
        const int32_t v = (int32_t)jd;
        nwr.bytes[0] = 0xE9;
        memcpy(nwr.bytes + 1, &v, 4);
        for (unsigned i = 5; i < kNullLen; ++i) nwr.bytes[i] = 0x90;
        nwr.at = (uint8_t*)nsite;
        nwr.len = kNullLen;
        AddUnwind(in, nsite, p + L.unwind, p + L.cave, len);
        ++in.nw;
        g_nullSite[m] = nsite;
        g_nullOn[m] = true;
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
    if (g_inline.head) n += *InlineCounter(0) + *InlineCounter(1);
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
    uintptr_t site[kNumSites] = {}, exitAt[kNumSites] = {};
    char skipped[256] = "";
    const padguard_cave::Site* row[kNumSites] = {};
    uint32_t okMask = VerifyWalks(info.base, row, site, exitAt, skipped, sizeof skipped);
    if (!okMask) {
        g_log("PADGUARD: not installed (pad manager code bytes differ at every site - another patch or build)");
        PSkip_Off("EngineFix", "PADGUARD", "PadListGuard");  // #163749
        return;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)info.base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(info.base + dos->e_lfanew);
    g_page = codepatch::AllocNear(info.base, info.base + nt->OptionalHeader.SizeOfImage, 4096);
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
    *InlineCounter(0) = *InlineCounter(1) = 0;
    // caves + chained unwind info (host function's own RUNTIME_FUNCTION): a stack walk stopped inside a cave unwinds like the
    // host's loop. The cave's jumps carry a REX 40 prefix so RtlVirtualUnwind never mistakes them for an epilogue tail jump.
    Install in;
    in.p = p;
    in.tableBase = (uintptr_t)p < info.base ? (uintptr_t)p : info.base;
    in.rf = (RUNTIME_FUNCTION*)(p + padguard_cave::kTable);
    in.nrf = 0;
    in.nw = 0;
    BuildWalkCaves(in, okMask, row, site, exitAt);
    InstallMapGuards(in, info);
    FlushInstructionCache(GetCurrentProcess(), p, 4096);
    const bool unwound = in.nrf > 0 && RtlAddFunctionTable(in.rf, (DWORD)in.nrf, in.tableBase);
    if (!in.nw || !codepatch::FrozenWrite<kMaxWrites>(in.w, in.nw)) {
        if (unwound) RtlDeleteFunctionTable(in.rf);
        g_mapOn[0] = g_mapOn[1] = false;
        g_nullOn[0] = g_nullOn[1] = false;
        g_inline = {};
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
    if (g_inline.head) g_log("PADGUARD: inlined pad map lookup guarded at +%X (#96, ninth caller: a pad missing from the pad map or a null "
                             "node is passed over for that frame instead of crashing)", (unsigned)(g_inline.head - info.base));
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
