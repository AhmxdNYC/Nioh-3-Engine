// readhook.cpp - the read-site dispatcher (M3 I-F2). Contract in readhook.h; sites in read_sites.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../shared/gamerva.h"

#include <cstdint>
#include <cstdio>

#include "../Nioh3EngineFix/src/hookpatch.h"
#include "loadstats.h"
#include "loadwin.h"
#include "prefetch.h"
#include "read_sites.h"
#include "readfix.h"
#include "readhook.h"
#include "readprobe.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace readhook {
namespace {

using readsites::kIatReadFile;
using readsites::kIatReadFileEx;
using readsites::kSites;
using loadwin::Qpc;

uintptr_t g_base = 0;
bool g_probe = false;   // readprobe accounting
bool g_fix = false;     // readfix.cpp (RC / AQ / SR) serves the archive read sites
bool g_pf = false;      // 1.7.26 prefetch.cpp (PF) observes 31305A / 3130D6 / 631FD5 before the real call
bool g_lsFeed = false;  // feed LoadStats' read counters

using ReadFn = BOOL(WINAPI*)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
using ReadExFn = BOOL(WINAPI*)(HANDLE, LPVOID, DWORD, LPOVERLAPPED, LPOVERLAPPED_COMPLETION_ROUTINE);

// 1.7.24: the hooks also go live with ReadProbe = 0 when readfix (RC / AQ) is on; then only LoadStats is fed.
template <int S>
BOOL WINAPI HkRead(HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPOVERLAPPED ov) {
    if constexpr ((kSites[S].roles & readsites::kPrefetch) != 0) {
        if (g_pf) prefetch::Note(S, h, ov, n);  // observation only, keeps the last error
    }
    const DWORD le0 = GetLastError();
    readprobe::ReadPre p{};
    if (g_probe) readprobe::ReadBegin(h, ov, p);
    SetLastError(le0);
    const uint64_t t0 = Qpc();
    const BOOL r = g_fix ? (BOOL)readfix::Read(S, h, buf, n, got, ov) : (*reinterpret_cast<ReadFn*>(g_base + Grva(kIatReadFile)))(h, buf, n, got, ov);
    const uint64_t t1 = Qpc();
    const DWORD le = GetLastError();
    if (g_probe) readprobe::ReadEnd(S, p, n, ov != nullptr, r, le, t0, t1);
    if (g_lsFeed && kSites[S].ls >= 0) loadstats::NoteRead(kSites[S].ls, n, ov != nullptr, t1 - t0);
    SetLastError(le);
    return r;
}

BOOL WINAPI HkReadEx(HANDLE h, LPVOID buf, DWORD n, LPOVERLAPPED ov, LPOVERLAPPED_COMPLETION_ROUTINE cr) {
    if (g_pf) prefetch::Note(readsites::kEx, h, ov, n);  // observation only, keeps the last error
    if (!g_probe) return (*reinterpret_cast<ReadExFn*>(g_base + Grva(kIatReadFileEx)))(h, buf, n, ov, cr);
    const DWORD le0 = GetLastError();
    readprobe::ReadPre p;
    readprobe::ReadBegin(h, ov, p);
    SetLastError(le0);
    const ReadExFn real = *reinterpret_cast<ReadExFn*>(g_base + Grva(kIatReadFileEx));
    const uint64_t t0 = Qpc();
    const BOOL r = real(h, buf, n, ov, cr);
    const uint64_t t1 = Qpc();
    const DWORD le = GetLastError();
    readprobe::ReadEnd(readsites::kEx, p, n, true, r, r ? 0 : le, t0, t1);  // ReadFileEx: TRUE = queued (completion by APC)
    SetLastError(le);
    return r;
}

hookpatch::ThunkPage g_page;  // the 14 read sites' thunks (Start), or LoadStats' 7 (StartLoadStats)
int g_lsRes[readsites::kN] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};  // SiteResult per kSites entry

bool AllocPage(uintptr_t base) {
    const auto* dos = (const IMAGE_DOS_HEADER*)base;
    const auto* nth = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    return hookpatch::Alloc(g_page, base, base + nth->OptionalHeader.SizeOfImage);
}

const void* const kReadHooks[readsites::kN] = {
    (const void*)&HkRead<0>,  (const void*)&HkRead<1>,  (const void*)&HkRead<2>,  (const void*)&HkRead<3>,
    (const void*)&HkRead<4>,  (const void*)&HkRead<5>,  (const void*)&HkRead<6>,  (const void*)&HkRead<7>,
    (const void*)&HkRead<8>,  (const void*)&HkRead<9>,  (const void*)&HkRead<10>, (const void*)&HkRead<11>,
    (const void*)&HkRead<12>, (const void*)&HkReadEx};
static_assert(readsites::kEx == 13 && readsites::kN == 14, "kReadHooks: 13 ReadFile hooks + HkReadEx last");

}  // namespace

void Set(uintptr_t base, const Consumers& c) {
    g_base = base;
    g_probe = c.probe;
    g_fix = c.fix;
    g_pf = c.prefetch;
    g_lsFeed = c.loadStats;
}

namespace {
bool LoadStatsWanted(const ioctx::Ctx& c) {  // = loadstats::Wants (same key + address gate; no link dependency for the harnesses)
    return c.iniPath && c.ini.loadStats > 0 && gamerva::SitesOk(c.knownBuild, "loadstats.cpp");
}
}  // namespace

bool WantsReads(const ioctx::Ctx& c) {
    return LoadStatsWanted(c) && (c.ini.readProbe > 0 || readfix::Wants(c) || prefetch::Wants(c));
}

bool StartLoadStats(const ioctx::Ctx& c) {
    if (!c.log || !c.base || !c.iniPath) return false;
    if (!LoadStatsWanted(c) || WantsReads(c)) return false;
    // #anybuild: LoadStatsWanted already passed loadstats.cpp's gate (a superset); the read sites themselves explicitly too.
    // loadstats::Start logs the refusal. Each site is byte-checked by HookIatCall before it is patched.
    if (!gamerva::SitesOk(c.knownBuild, "readhook.cpp")) return false;
    const bool page = AllocPage(c.base);
    Consumers lc;
    lc.loadStats = true;
    Set(c.base, lc);
    int n = 0;
    for (int s = 0; s < readsites::kN; ++s) {
        if (kSites[s].ls < 0) continue;
        const uint32_t srva = Grva(kSites[s].rva), irva = Grva(kSites[s].Iat());
        g_lsRes[s] = (!srva || !irva) ? 1 : (page ? hookpatch::HookIatCall(g_page, (uint8_t*)(c.base + srva), c.base + irva, kReadHooks[s], 1) : 2);
        n += g_lsRes[s] == 0;
    }
    return n > 0;
}

int SiteResult(uint32_t rva) {
    for (int s = 0; s < readsites::kN; ++s)
        if (kSites[s].rva == rva) return g_lsRes[s];
    return -1;
}

// Start: the read-site addresses found on this build and an executable page within 2 GB of the image; false = read sites off.
// #anybuild: the known build or any DLC2-layout exe whose 14 read sites + import slots are all found by byte pattern. #330:
// with RC wanted the DLC2 layout is not required (RC only touches import call sites; ReadProbe / PF keep their own DLC2 gates
// in readprobe::Start / prefetch::Start). Every site is byte-checked (hookpatch::HookIatCall) before it is patched.
static __forceinline bool StartGate(const ioctx::Ctx& c, void (*const log)(const char*, ...), const bool probe, const bool fixWanted,
                                    const bool pfWanted) {
    const bool layoutOk = c.knownBuild || (c.otherBuildRc && fixWanted);
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(layoutOk, "readhook.cpp", &miss, &nMiss)) {
        log("ReadFix: read sites not hooked on this game build - %s", gamerva::SitesWhy(layoutOk, miss, nMiss));
        // #169438: readfix / prefetch Start are only reached past this check, so every wanted feature gets its line here
        if (fixWanted) PSkip_UnknownBuild("EngineFix", "ReadFix", "RC");
        if (pfWanted) PSkip_UnknownBuild("EngineFix", "Prefetch", "PF");
        if (probe) {
            PSkip_UnknownBuild("EngineFix", "ReadProbe", "ReadProbe");
            readprobe::NoteReadSites(0, 0, " read sites (not found on this game build)");
        }
        return false;
    }
    if (!c.knownBuild) log("ReadFix: other game build - the read sites found by pattern");
    if (!AllocPage(c.base)) {
        log("ReadFix: no executable page within 2 GB of the image - read sites off");
        if (probe) readprobe::NoteReadSites(0, 0, "");
        return false;
    }
    return true;
}

// Start: the SR (load-window read cache mode) line
static __forceinline void StartSrLog(const ioctx::Ctx& c, void (*const log)(const char*, ...)) {
    // 1.7.28: SR = -1 auto (default): 1 = load windows under Wine/Proton (Ally R2: 47.25 -> 38.45 s), off on native Windows
    int srIni = 0;
    bool srWine = false;
    const int sr = readfix::SrMode(c, &srIni, &srWine);
    log("SR: ini %d (%s) on %s -> %s", srIni, srIni < 0 ? "auto" : srIni ? "forced on" : "forced off", srWine ? "Wine/Proton" : "native Windows",
        sr == 0 ? "OFF" : srWine ? (sr == 1 ? "ON (load windows)" : "ON (always)") : "refused (Wine/Proton only)");
}

bool Start(const ioctx::Ctx& c, bool loadStatsOn) {
    void (*const log)(const char*, ...) = c.log;
    if (!log || !c.base || !c.iniPath) return false;
    StartSrLog(c, log);
    const bool probe = readprobe::ProbeOn();
    const bool fixWanted = readfix::Wants(c);
    const bool pfWanted = prefetch::Wants(c);
    // LoadStats left its 7 read sites here (WantsReads) - also when ReadProbe was the other consumer and then refused
    const bool lsLeft = loadStatsOn && WantsReads(c);
    if (!probe && !fixWanted && !pfWanted && !lsLeft) return false;
    if (!StartGate(c, log, probe, fixWanted, pfWanted)) return false;
    bool fixOn = false, pfOn = false;
    if (fixWanted) fixOn = readfix::Start(c);  // readfix: its own page for the open/close hooks, live before the read sites
    if (pfWanted) pfOn = prefetch::Start(c);   // 1.7.26 PF: observes the reads, so it must be live before the read sites are hooked
    Consumers rc;
    rc.probe = probe;
    rc.fix = fixOn;
    rc.prefetch = pfOn;
    rc.loadStats = probe || lsLeft;
    Set(c.base, rc);
    // #161252: LoadStats left its 7 read sites here (WantsReads, because PF / RC were wanted), so they are patched even when
    // prefetch refused and nothing else is on (before, its read counters then stayed 0 for the whole session)
    if (!probe && !fixWanted && !pfOn && !rc.loadStats) return false;
    char bad[400] = {0};
    size_t bl = 0;
    // #163749: the ini key of the feature that wanted the hooked sites (ReadProbe / ReadFix / Prefetch)
    const char* const readIni = probe ? "ReadProbe" : fixWanted ? "RC" : pfWanted ? "PF" : "LoadStats";
    int nRead = 0, nLs = 0;
    for (int s = 0; s < readsites::kN; ++s) {
        const uint32_t srva = Grva(kSites[s].rva), irva = Grva(kSites[s].Iat());
        const int r = (!srva || !irva) ? 1 : hookpatch::HookIatCall(g_page, (uint8_t*)(c.base + srva), c.base + irva, kReadHooks[s], 1);
        if (r && bl < sizeof(bad) - 40) bl += (size_t)snprintf(bad + bl, sizeof(bad) - bl, " %s %X(%s)", "read", kSites[s].rva, r == 1 ? "bytes" : "atomic");
        if (r == 1) {  // #163749: bytes differ -> that site stays stock
            char f[64];
            snprintf(f, sizeof f, "ReadProbe site %s %X", "read", kSites[s].rva);
            PSkip_Off("EngineFix", f, readIni);
        }
        nRead += r == 0;
        nLs += r == 0 && kSites[s].ls >= 0;
    }
    if (probe) readprobe::NoteReadSites(nRead, nLs, bad);
    else
        log("ReadFix: %d/%d read sites hooked (%d/7 LoadStats sites; fixes %s, prefetch %s)%s%s", nRead, readsites::kN, nLs,
            fixOn ? "on" : "OFF", pfOn ? "on" : "OFF", bl ? " - skipped:" : "", bad);
    return true;
}

}  // namespace readhook
