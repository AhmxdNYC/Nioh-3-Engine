// sp.cpp - in-process sampling profiler (see sp.h). Measurement only.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <vector>

#include "../shared/codepatch.h"  // FreezeGuard
#include "sp.h"

namespace sp {
namespace {

void (*g_log)(const char*, ...) = nullptr;
#define SLOG(...) \
    do {                           \
        if (g_log) g_log(__VA_ARGS__); \
    } while (0)

struct Cfg {
    int intervalUs = 1000, workers = 1, reportSec = 30, topN = 25, stackBytes = 2048, startDelaySec = 20;
    int focus = 0;  // 1.7.57: 1 = KIDSTaskScheduler0 (logic) gets its own group and, with the dispatcher, is sampled every tick
    int light = 0;    // #169553: SP = 0 with ReportTop = 1: [App]Game only, no log lines, feeds only the report's top-5 ring
    int topMs = 100;  // #169553 [Profiler] ReportTopMs: one ring sample per topMs (10 Hz), ring = the last kTopWindowS seconds
    int hitchMs = 0;  // #148425: > 0 = also keep a hitch-only profile (every-tick threads, only the samples taken inside frames
                      // whose Present-to-Present interval is >= hitchMs); needs the Present clock (StartInfo::presentQpc)
} g_cfg;
int64_t (*g_presentQpc)() = nullptr;

// 1.7.36 Tour: windows follow the tour's dwells (sampling only inside a dwell, one report per dwell)
volatile LONG g_ext = 0, g_sampling = 0, g_reqReset = 0, g_reqReport = 0;
char g_winTag[64] = {};

// ---- Nioh3.exe image ------------------------------------------------------------------------------------------------
uintptr_t g_base = 0, g_end = 0;
struct Range {
    uintptr_t lo, hi;
};
std::vector<Range> g_exec;                  // executable sections of Nioh3.exe
const RUNTIME_FUNCTION* g_pdata = nullptr;  // sorted by BeginAddress
size_t g_pdataN = 0;

bool InExec(uintptr_t a) {
    for (const Range& r : g_exec)
        if (a >= r.lo && a < r.hi) return true;
    return false;
}

void InitImage(uintptr_t base) {
    g_base = base;
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    g_end = base + nt->OptionalHeader.SizeOfImage;
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if (s[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)
            g_exec.push_back({base + s[i].VirtualAddress, base + s[i].VirtualAddress + std::max(s[i].Misc.VirtualSize, s[i].SizeOfRawData)});
    const IMAGE_DATA_DIRECTORY& ex = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (ex.VirtualAddress && ex.Size) {
        g_pdata = reinterpret_cast<const RUNTIME_FUNCTION*>(base + ex.VirtualAddress);
        g_pdataN = ex.Size / sizeof(RUNTIME_FUNCTION);
    }
}

// start RVA of the .pdata entry containing rva (a function or a chained fragment of one); rva itself when none
uint32_t FuncStart(uint32_t rva) {
    size_t lo = 0, hi = g_pdataN;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (g_pdata[mid].BeginAddress <= rva) lo = mid + 1;
        else hi = mid;
    }
    if (lo == 0) return rva;
    const RUNTIME_FUNCTION& f = g_pdata[lo - 1];
    return rva < f.EndAddress ? f.BeginAddress : rva;
}

// does a call instruction end right before ret (a return address into Nioh3.exe code)?
bool IsReturnAddress(uintptr_t ret) {
    if (!InExec(ret) || !InExec(ret - 7)) return false;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(ret);
    if (p[-5] == 0xE8) return true;                                // call rel32
    if (p[-6] == 0xFF && (p[-5] & 0x38) == 0x10) return true;      // call [mem] modrm+disp32 (incl. FF 15 rip)
    if (p[-2] == 0xFF && (p[-1] & 0xF8) == 0xD0) return true;      // call reg
    if (p[-3] == 0x41 && p[-2] == 0xFF && (p[-1] & 0xF8) == 0xD0) return true;  // call r8-r15
    if (p[-3] == 0xFF && (p[-2] & 0xF8) == 0x50) return true;      // call [reg+disp8]
    if (p[-7] == 0xFF && (p[-6] & 0xF8) == 0x90) return true;      // call [reg+disp32] (after a REX byte)
    return false;
}

// ---- modules (for RIP outside Nioh3.exe) ----------------------------------------------------------------------------
struct Mod {
    uintptr_t lo, hi;
    char name[48];
};
std::vector<Mod> g_mods;  // append-only, so indices stay stable for the counts
using EnumModsFn = BOOL(WINAPI*)(HANDLE, HMODULE*, DWORD, LPDWORD);
using ModInfoFn = BOOL(WINAPI*)(HANDLE, HMODULE, void*, DWORD);
EnumModsFn g_enumMods = nullptr;
ModInfoFn g_modInfo = nullptr;
struct ModInfo {
    LPVOID base;
    DWORD size;
    LPVOID entry;
};

void RefreshModules() {
    if (!g_enumMods || !g_modInfo) return;
    HMODULE mods[1024];
    DWORD need = 0;
    if (!g_enumMods(GetCurrentProcess(), mods, sizeof(mods), &need)) return;
    const DWORD n = std::min<DWORD>(need / sizeof(HMODULE), 1024);
    for (DWORD i = 0; i < n && g_mods.size() < 1000; ++i) {
        ModInfo mi{};
        if (!g_modInfo(GetCurrentProcess(), mods[i], &mi, sizeof(mi))) continue;
        const uintptr_t lo = reinterpret_cast<uintptr_t>(mi.base);
        bool known = false;
        for (const Mod& m : g_mods)
            if (m.lo == lo) known = true;
        if (known) continue;
        Mod m{lo, lo + mi.size, {}};
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(mods[i], path, MAX_PATH);
        const wchar_t* leaf = wcsrchr(path, L'\\');
        leaf = leaf ? leaf + 1 : path;
        WideCharToMultiByte(CP_UTF8, 0, leaf, -1, m.name, sizeof(m.name) - 1, nullptr, nullptr);
        g_mods.push_back(m);
    }
}

constexpr uint32_t kNoMod = 0xFFFF;
uint32_t ModIndex(uintptr_t a) {
    for (size_t i = 0; i < g_mods.size(); ++i)
        if (a >= g_mods[i].lo && a < g_mods[i].hi) return (uint32_t)i;
    return kNoMod;
}

// ---- threads ----------------------------------------------------------------------------------------------------------
enum Group : int { kMain = 0, kKidsTS, kKidsTs2, kDispatch, kAppOther, kLogic, kEcl, kNumGroups };
const char* kGroupName[kNumGroups] = {"main [App]Game", "KIDSTaskScheduler", "KIDSTS", "SynergisticDispatcher", "[App] other",
                                      "logic KIDSTaskScheduler0", "ExecuteCommandListsThread"};
const char* kGroupShort[kNumGroups] = {"main", "kidsTS", "kidsts", "dispatch", "app", "logic", "ecl"};
// groups sampled every tick (Focus = 1: main + logic + dispatcher; else main only)
bool EveryTick(int g) { return g == kMain || (g_cfg.focus && (g == kLogic || g == kDispatch || g == kEcl)); }

struct Thr {
    DWORD tid;
    HANDLE h;
    int group;
};
std::vector<Thr> g_thr;
using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
GetDescFn g_getDesc = nullptr;

int Classify(const wchar_t* d) {
    if (!wcscmp(d, L"[App]Game")) return kMain;
    if (g_cfg.focus && !wcscmp(d, L"KIDSTaskScheduler0")) return kLogic;
    if (!wcsncmp(d, L"KIDSTaskSchedul", 15)) return kKidsTS;
    if (!wcsncmp(d, L"KIDSTS", 6)) return kKidsTs2;
    if (!wcsncmp(d, L"Synergistic", 11)) return kDispatch;
    if (g_cfg.focus && wcsstr(d, L"ExecuteCommandList")) return kEcl;   // #148829: the ECL submit thread (2F144B4), every tick with Focus
    if (!wcsncmp(d, L"[App]", 5)) return kAppOther;
    return -1;
}

void RefreshThreads() {
    // drop exited threads
    for (size_t i = 0; i < g_thr.size();) {
        DWORD code = 0;
        if (!GetExitCodeThread(g_thr[i].h, &code) || code != STILL_ACTIVE) {
            CloseHandle(g_thr[i].h);
            g_thr.erase(g_thr.begin() + (ptrdiff_t)i);
        } else {
            ++i;
        }
    }
    if (!g_getDesc) return;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 te{};
    te.dwSize = sizeof(te);
    const DWORD pid = GetCurrentProcessId(), self = GetCurrentThreadId();
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == self) continue;
        bool known = false;
        for (const Thr& t : g_thr)
            if (t.tid == te.th32ThreadID) known = true;
        if (known) continue;
        HANDLE q = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
        if (!q) continue;
        int grp = -1;
        PWSTR d = nullptr;
        if (SUCCEEDED(g_getDesc(q, &d)) && d) {
            grp = Classify(d);
            LocalFree(d);
        }
        CloseHandle(q);
        if (grp < 0 || (!EveryTick(grp) && !g_cfg.workers)) continue;
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
        if (h) g_thr.push_back({te.th32ThreadID, h, grp});
    }
    CloseHandle(snap);
}

// ---- counts -----------------------------------------------------------------------------------------------------------
// key: group (8 bits) | kind (8) | module index (16) | function RVA (32)
//   kind 0: RIP in Nioh3.exe, fn = its .pdata start
//   kind 1: RIP in another module (or none), fn = first game caller found on the stack
//   kind 2: RIP elsewhere and no game caller on the copied stack
constexpr size_t kSlots = 1 << 15;
struct Slot {
    uint64_t key;
    uint32_t n;
};
Slot* g_tab = nullptr;
uint64_t g_total[kNumGroups] = {}, g_inGame[kNumGroups] = {}, g_failed = 0;

void Count(uint64_t key) {
    size_t i = (size_t)((key * 0x9E3779B97F4A7C15ull) >> 49) & (kSlots - 1);
    for (size_t probe = 0; probe < kSlots; ++probe, i = (i + 1) & (kSlots - 1)) {
        if (g_tab[i].n == 0) {
            g_tab[i].key = key;
            g_tab[i].n = 1;
            return;
        }
        if (g_tab[i].key == key) {
            ++g_tab[i].n;
            return;
        }
    }
}

uint64_t Key(int group, int kind, uint32_t mod, uint32_t rva) {
    return ((uint64_t)group << 56) | ((uint64_t)kind << 48) | ((uint64_t)(mod & 0xFFFF) << 32) | rva;
}

std::vector<uint8_t> g_stack;

// ---- hitch-only profile (#148425). Every-tick samples wait in g_pend with their QPC; when the Present clock moves, the
// ones taken up to that Present belong to the frame that just ended: kept in g_htab if the frame was a hitch, else dropped.
struct Pend {
    int64_t qpc;
    uint64_t key;
};
std::vector<Pend> g_pend;
Slot* g_htab = nullptr;
uint64_t g_hTotal[kNumGroups] = {}, g_hFrames = 0, g_frames = 0, g_hPendDrop = 0;
double g_hMs = 0, g_hMaxMs = 0;
int64_t g_lastPresent = 0, g_qpf = 1;
bool g_pendOn = false;  // true only while the every-tick threads are sampled

void CountIn(Slot* tab, uint64_t key) {
    size_t i = (size_t)((key * 0x9E3779B97F4A7C15ull) >> 49) & (kSlots - 1);
    for (size_t probe = 0; probe < kSlots; ++probe, i = (i + 1) & (kSlots - 1)) {
        if (tab[i].n == 0) {
            tab[i].key = key;
            tab[i].n = 1;
            return;
        }
        if (tab[i].key == key) {
            ++tab[i].n;
            return;
        }
    }
}

void Tally(uint64_t key) {
    Count(key);
    if (!g_pendOn) return;
    if (g_pend.size() >= 262144) {
        ++g_hPendDrop;
        return;
    }
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    g_pend.push_back({q.QuadPart, key});
}

void HitchPoll() {
    if (!g_htab || !g_presentQpc) return;
    const int64_t p = g_presentQpc();
    if (p <= 0 || p == g_lastPresent) return;
    if (g_lastPresent == 0 || p < g_lastPresent) {  // first Present seen (or clock reset): start clean
        g_lastPresent = p;
        g_pend.clear();
        return;
    }
    const double ms = 1000.0 * (double)(p - g_lastPresent) / (double)g_qpf;
    const bool hitch = ms >= g_cfg.hitchMs;
    ++g_frames;
    if (hitch) {
        ++g_hFrames;
        g_hMs += ms;
        g_hMaxMs = std::max(g_hMaxMs, ms);
    }
    size_t keep = 0;
    for (size_t i = 0; i < g_pend.size(); ++i) {
        if (g_pend[i].qpc > p) {
            g_pend[keep++] = g_pend[i];  // taken after this Present: belongs to the next frame
        } else if (hitch) {
            CountIn(g_htab, g_pend[i].key);
            ++g_hTotal[(int)(g_pend[i].key >> 56)];
        }
    }
    g_pend.resize(keep);
    g_lastPresent = p;
}

void HitchReset() {
    if (!g_htab) return;
    memset(g_htab, 0, sizeof(Slot) * kSlots);
    memset(g_hTotal, 0, sizeof(g_hTotal));
    g_hFrames = g_frames = g_hPendDrop = 0;
    g_hMs = g_hMaxMs = 0;
}

// light mode (SP = 0) has no hash table: Report / Tally never run there
// ---- #169553 report top 5: ring of [App]Game sample keys, the last kTopWindowS seconds at ~1 sample per topMs -------------
constexpr int kTopWindowS = 60, kRingMax = 4096;
uint64_t g_ring[kRingMax];
int g_ringN = 0, g_ringHead = 0, g_ringCap = 600, g_ringStride = 1, g_ringSkip = 0;
char g_topBuf[2][320];
volatile LONG g_topIdx = -1;  // -1 = nothing published yet

void RingPush(uint64_t key) {
    if (++g_ringSkip < g_ringStride) return;
    g_ringSkip = 0;
    g_ring[g_ringHead] = key;
    g_ringHead = (g_ringHead + 1) % g_ringCap;
    if (g_ringN < g_ringCap) ++g_ringN;
}

// one sample of t: true + key (group | kind | module | fn), false = failed. Only kernel calls while t is suspended.
// suspend window (SuspendThread call .. ResumeThread return): the most the sampled thread can be stopped per sample
volatile LONG64 g_suspTicks = 0, g_suspMax = 0, g_suspN = 0;

bool SampleKey(const Thr& t, uint64_t& key) {
    alignas(16) CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_CONTROL;
    SIZE_T got = 0;
    LARGE_INTEGER q0, q1;
    BOOL okCtx;
    {
        const codepatch::FreezeGuard freeze(250);  // the sampled thread may be a patch writer that has us suspended
        QueryPerformanceCounter(&q0);
        if (!freeze || SuspendThread(t.h) == (DWORD)-1) {
            ++g_failed;
            return false;
        }
        // only kernel calls between Suspend and Resume: no heap, no loader lock
        okCtx = GetThreadContext(t.h, &ctx);
        if (okCtx) {
            SIZE_T want = g_stack.size();
            for (int tries = 0; tries < 3 && want >= 64; ++tries, want /= 4)
                if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(ctx.Rsp), g_stack.data(), want, &got)) break;
                else got = 0;
        }
        ResumeThread(t.h);
        QueryPerformanceCounter(&q1);
    }
    const LONG64 w = q1.QuadPart - q0.QuadPart;
    g_suspTicks += w;
    if (w > g_suspMax) g_suspMax = w;
    ++g_suspN;
    if (!okCtx) {
        ++g_failed;
        return false;
    }
    ++g_total[t.group];
    const uintptr_t rip = ctx.Rip;
    if (rip >= g_base && rip < g_end) {
        ++g_inGame[t.group];
        key = Key(t.group, 0, 0, FuncStart((uint32_t)(rip - g_base)));
        return true;
    }
    const uint32_t mod = ModIndex(rip);
    for (SIZE_T off = 0; off + 8 <= got; off += 8) {
        uintptr_t v;
        memcpy(&v, g_stack.data() + off, 8);
        if (v >= g_base && v < g_end && IsReturnAddress(v)) {
            key = Key(t.group, 1, mod, FuncStart((uint32_t)(v - g_base)));
            return true;
        }
    }
    key = Key(t.group, 2, mod, 0);
    return true;
}

void SampleOne(const Thr& t) {
    uint64_t key = 0;
    if (!SampleKey(t, key)) return;
    if (t.group == kMain) RingPush(key);
    if (!g_cfg.light) Tally(key);
}

// #169553: top 5 of the ring as one short line, published to the report (double buffer: the reader copies the newest whole one)
void PublishTop() {
    static uint64_t keys[kRingMax];
    const int n = g_ringN;
    if (n < 20) return;  // under 2 s of samples: nothing worth a line
    memcpy(keys, g_ring, sizeof(uint64_t) * (size_t)n);
    std::sort(keys, keys + n);
    struct Run { uint64_t key; int c; } top[5] = {};
    for (int i = 0; i < n;) {
        int j = i;
        while (j < n && keys[j] == keys[i]) ++j;
        const Run r{keys[i], j - i};
        for (int k = 0; k < 5; ++k)
            if (r.c > top[k].c) {
                for (int m = 4; m > k; --m) top[m] = top[m - 1];
                top[k] = r;
                break;
            }
        i = j;
    }
    const int nxt = g_topIdx == 0 ? 1 : 0;
    char* b = g_topBuf[nxt];
    const size_t cap = sizeof g_topBuf[0];
    int w = snprintf(b, cap, "%d samples / %d s:", n, (int)((double)n * g_cfg.topMs / 1000.0 + 0.5));
    for (int k = 0; k < 5 && top[k].c && w > 0 && (size_t)w < cap; ++k) {
        const int kind = (int)((top[k].key >> 48) & 0xFF);
        const uint32_t mod = (uint32_t)((top[k].key >> 32) & 0xFFFF), rva = (uint32_t)top[k].key;
        const char* mn = mod < g_mods.size() ? g_mods[mod].name : "other";
        const double pct = 100.0 * top[k].c / n;
        if (kind == 0) w += snprintf(b + w, cap - (size_t)w, " fn 0x%X %.1f%%;", rva, pct);
        else if (kind == 1) w += snprintf(b + w, cap - (size_t)w, " [%s]<-0x%X %.1f%%;", mn, rva, pct);
        else w += snprintf(b + w, cap - (size_t)w, " [%s] %.1f%%;", mn, pct);
    }
    InterlockedExchange(&g_topIdx, nxt);
}

void PrintTop(const Slot* tab, const uint64_t* total, int g, const char* prefix) {
    std::vector<Slot> all;
    for (size_t i = 0; i < kSlots; ++i)
        if (tab[i].n && (int)(tab[i].key >> 56) == g) all.push_back(tab[i]);
    std::sort(all.begin(), all.end(), [](const Slot& a, const Slot& b) { return a.n > b.n; });
    int shown = 0;
    for (const Slot& s : all) {
        if (shown++ >= g_cfg.topN) break;
        const int kind = (int)((s.key >> 48) & 0xFF);
        const uint32_t mod = (uint32_t)((s.key >> 32) & 0xFFFF), rva = (uint32_t)s.key;
        const double pct = 100.0 * s.n / total[g];
        const char* mn = mod < g_mods.size() ? g_mods[mod].name : "unix/other";
        if (kind == 0) SLOG("%s %-8s %5.1f %%  fn 0x%X", prefix, kGroupShort[g], pct, rva);
        else if (kind == 1) SLOG("%s %-8s %5.1f %%  [%s] <- fn 0x%X", prefix, kGroupShort[g], pct, mn, rva);
        else SLOG("%s %-8s %5.1f %%  [%s] (no game caller found)", prefix, kGroupShort[g], pct, mn);
    }
}

void ReportHitch() {
    if (!g_htab) return;
    SLOG("SPH: %llu of %llu frames >= %d ms (%.2f %%), %.0f ms in them (max %.1f ms)%s", (unsigned long long)g_hFrames,
         (unsigned long long)g_frames, g_cfg.hitchMs, g_frames ? 100.0 * g_hFrames / g_frames : 0.0, g_hMs, g_hMaxMs,
         g_frames ? "" : " - no Present clock seen (needs the overlay/menu Present hook)");
    if (g_hPendDrop) SLOG("SPH: %llu samples dropped (pending buffer full: no Present for a long time)", (unsigned long long)g_hPendDrop);
    for (int g = 0; g < kNumGroups; ++g) {
        if (!g_hTotal[g]) continue;
        SLOG("SPH %s: %llu samples inside hitch frames", kGroupName[g], (unsigned long long)g_hTotal[g]);
        PrintTop(g_htab, g_hTotal, g, "SPH");
    }
    HitchReset();
}

// clears the main profile (the hitch profile has its own HitchReset)
void ClearMain() {
    memset(g_tab, 0, sizeof(Slot) * kSlots);
    memset(g_total, 0, sizeof(g_total));
    memset(g_inGame, 0, sizeof(g_inGame));
    g_failed = 0;
}

void Report(int seconds) {
    for (int g = 0; g < kNumGroups; ++g) {
        if (!g_total[g]) continue;
        int threads = 0;
        for (const Thr& t : g_thr) threads += t.group == g;
        SLOG("SP %s: %llu samples in %d s from %d thread(s), RIP in Nioh3.exe %.1f %% (the rest: system/driver code, "
             "attributed to the calling game function)",
             kGroupName[g], (unsigned long long)g_total[g], seconds, threads, 100.0 * g_inGame[g] / g_total[g]);
        PrintTop(g_tab, g_total, g, "SP");
    }
    ReportHitch();
    if (g_failed) SLOG("SP: %llu samples failed (thread gone or not suspendable)", (unsigned long long)g_failed);
    ClearMain();
}

// ---- sampler thread ---------------------------------------------------------------------------------------------------

// sample tables + stack buffer (+ the hitch profile when SPHitchMs and the Present clock are set); false = out of memory.
// #169553 light mode (SP = 0, ReportTop): no hash table, only the top-5 ring
bool AllocTables() {
    if (!g_cfg.light) g_tab = static_cast<Slot*>(VirtualAlloc(nullptr, sizeof(Slot) * kSlots, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!g_tab && !g_cfg.light) {
        SLOG("SP: out of memory - profiler off");
        return false;
    }
    g_stack.resize((size_t)g_cfg.stackBytes);
    if (g_cfg.hitchMs > 0 && g_presentQpc && !g_cfg.light) {
        g_htab = static_cast<Slot*>(VirtualAlloc(nullptr, sizeof(Slot) * kSlots, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        g_pend.reserve(16384);
        LARGE_INTEGER qf;
        QueryPerformanceFrequency(&qf);
        g_qpf = qf.QuadPart;
        SLOG("SPH: hitch-only profile %s (frames >= %d ms by the Present clock, every-tick threads)", g_htab ? "on" : "off (no memory)",
             g_cfg.hitchMs);
    }
    return true;
}

HANDLE OpenTickTimer() {
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
    if (!g_cfg.light) SLOG("SP: sampling every %d us (%s timer), workers %s, report every %d s, %zu .pdata entries%s",
         g_cfg.intervalUs, timer ? "high-resolution" : "Sleep", g_cfg.workers ? "on (round-robin)" : "off",
         g_cfg.reportSec, g_pdataN, g_cfg.focus ? ", Focus: [App]Game + KIDSTaskScheduler0 + dispatcher every tick" : "");
    return timer;
}

// Tour windows (g_ext): serves a pending report/reset request; false = outside a dwell, nothing to sample this tick
bool ServeTourWindow(const LARGE_INTEGER& now, const LARGE_INTEGER& f, LARGE_INTEGER& t0) {
    if (InterlockedExchange(&g_reqReport, 0)) {
        SLOG("SP window %s", g_winTag);
        Report((int)((double)(now.QuadPart - t0.QuadPart) / (double)f.QuadPart + 0.5));
        t0 = now;
    }
    if (InterlockedExchange(&g_reqReset, 0)) {
        ClearMain();
        HitchReset();
        g_pend.clear();
        g_lastPresent = 0;
        t0 = now;
    }
    if (!g_sampling) {
        Sleep(5);
        return false;
    }
    return true;
}

void LogThreadsFound(bool& loggedThreads) {
    if (loggedThreads || g_thr.empty()) return;
    int c[kNumGroups] = {};
    for (const Thr& t : g_thr) ++c[t.group];
    SLOG("SP: threads found - main %d, KIDSTaskScheduler %d, KIDSTS %d, dispatcher %d, other [App] %d, logic (Focus) %d, ECL (Focus) %d", c[kMain],
         c[kKidsTS], c[kKidsTs2], c[kDispatch], c[kAppOther], c[kLogic], c[kEcl]);
    loggedThreads = c[kMain] > 0;
}

// thread + module lists every 10 s
void RefreshIfDue(const LARGE_INTEGER& now, const LARGE_INTEGER& f, LONGLONG& lastRefresh, bool& loggedThreads) {
    if (lastRefresh != 0 && now.QuadPart - lastRefresh <= f.QuadPart * 10) return;
    RefreshThreads();
    RefreshModules();
    lastRefresh = now.QuadPart;
    LogThreadsFound(loggedThreads);
}

// the main thread (+ logic + dispatcher with Focus) every tick, plus one other thread round-robin
void SampleTick(size_t& rr) {
    g_pendOn = g_htab != nullptr;
    for (const Thr& t : g_thr)
        if (EveryTick(t.group)) SampleOne(t);
    g_pendOn = false;
    HitchPoll();
    if (g_thr.size() <= 1 || g_cfg.light) return;
    for (size_t k = 0; k < g_thr.size(); ++k) {
        const Thr& t = g_thr[(rr + k) % g_thr.size()];
        if (!EveryTick(t.group)) {
            SampleOne(t);
            rr = (rr + k + 1) % g_thr.size();
            break;
        }
    }
}

void WaitInterval(HANDLE timer) {
    if (timer) {
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)g_cfg.intervalUs * 10;  // light: intervalUs = topMs * 1000
        if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, (DWORD)(g_cfg.intervalUs / 1000 + 100));  // #169704: cap above the period (ReportTopMs up to 1000)
        else Sleep(1);
    } else {
        Sleep(std::max(1, g_cfg.intervalUs / 1000));
    }
}

DWORD WINAPI SamplerThread(LPVOID) {
    Sleep((DWORD)g_cfg.startDelaySec * 1000);
    if (!AllocTables()) return 0;
    HANDLE timer = OpenTickTimer();
    LARGE_INTEGER f, t0, now;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    LONGLONG lastRefresh = 0;
    size_t rr = 0;
    LONGLONG lastPublish = 0;
    bool loggedThreads = !!g_cfg.light;  // light mode writes no log lines
    for (;;) {
        QueryPerformanceCounter(&now);
        if (g_ext && !g_cfg.light && !ServeTourWindow(now, f, t0)) continue;  // Tour windows (full SP only; light mode keeps its rolling ring)
        RefreshIfDue(now, f, lastRefresh, loggedThreads);
        if (!lastPublish || now.QuadPart - lastPublish > f.QuadPart * 5) {
            PublishTop();
            lastPublish = now.QuadPart;
        }
        SampleTick(rr);
        const double el = (double)(now.QuadPart - t0.QuadPart) / (double)f.QuadPart;
        if (!g_ext && !g_cfg.light && el >= g_cfg.reportSec) {
            Report((int)el);
            QueryPerformanceCounter(&t0);
        }
        WaitInterval(timer);
    }
}

}  // namespace

void SuspendStatsForTest(double& totalUs, double& maxUs, long long& n) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    totalUs = 1e6 * (double)g_suspTicks / (double)f.QuadPart;
    maxUs = 1e6 * (double)g_suspMax / (double)f.QuadPart;
    n = g_suspN;
}

size_t MainTopText(char* out, size_t cap) {
    if (!out || !cap) return 0;
    const LONG i = g_topIdx;
    if (i < 0) { out[0] = 0; return 0; }
    return (size_t)snprintf(out, cap, "%s", g_topBuf[i]);
}

void SetExternalWindows(bool on) { InterlockedExchange(&g_ext, on ? 1 : 0); }
void BeginWindow() {
    InterlockedExchange(&g_reqReset, 1);
    InterlockedExchange(&g_sampling, 1);
}
void EndWindow(const char* tag) {
    InterlockedExchange(&g_sampling, 0);
    snprintf(g_winTag, sizeof(g_winTag), "%s", tag ? tag : "");
    InterlockedExchange(&g_reqReport, 1);
}

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!info.iniPath || !info.base) return;
    auto I = [&](const wchar_t* key, int def) { return (int)GetPrivateProfileIntW(L"Profiler", key, def, info.iniPath); };
    const bool full = I(L"SP", 0) != 0;
    int topRaw = I(L"ReportTop", kReportTopDefault);  // #169553: [App]Game top 5 in every player / crash report
    if (topRaw < 0) {  // #169704: -1 = auto, Windows only (Wine: suspend + context reads are wineserver calls)
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        topRaw = (nt && GetProcAddress(nt, "wine_get_version")) ? 0 : 1;
        if (!topRaw && !full) SLOG("SP: report top-5 sampler off under Wine/Proton (ReportTop = -1 auto; 1 forces it on)");
    }
    const bool top = topRaw != 0;
    if (!full && !top) return;
    g_cfg.topMs = std::clamp(I(L"ReportTopMs", g_cfg.topMs), 20, 1000);
    g_cfg.intervalUs = std::clamp(I(L"IntervalUs", g_cfg.intervalUs), 200, 100000);
    g_cfg.workers = I(L"Workers", g_cfg.workers);
    g_cfg.reportSec = std::clamp(I(L"ReportSec", g_cfg.reportSec), 5, 600);
    g_cfg.topN = std::clamp(I(L"TopN", g_cfg.topN), 5, 200);
    g_cfg.stackBytes = std::clamp(I(L"StackBytes", g_cfg.stackBytes), 256, 16384) & ~7;
    g_cfg.startDelaySec = std::clamp(I(L"StartDelaySec", g_cfg.startDelaySec), 0, 600);
    g_cfg.focus = I(L"Focus", 0) == 1 ? 1 : 0;
    g_cfg.hitchMs = std::clamp(I(L"SPHitchMs", 0), 0, 5000);
    g_presentQpc = info.presentQpc;
    if (!full) {  // light: [App]Game only, one sample per topMs, short stack copy, no hitch profile, no log lines
        g_cfg.light = 1;
        g_cfg.intervalUs = g_cfg.topMs * 1000;
        g_cfg.workers = 0;
        g_cfg.focus = 0;
        g_cfg.hitchMs = 0;
        g_cfg.stackBytes = 1024;
        g_cfg.startDelaySec = std::clamp(I(L"StartDelaySec", 20), 0, 600);
    }
    g_ringStride = std::max(1, g_cfg.topMs * 1000 / g_cfg.intervalUs);
    g_ringCap = std::clamp(kTopWindowS * 1000 / g_cfg.topMs, 20, kRingMax);
    InitImage(info.base);
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
    g_enumMods = reinterpret_cast<EnumModsFn>(GetProcAddress(k32, "K32EnumProcessModules"));
    g_modInfo = reinterpret_cast<ModInfoFn>(GetProcAddress(k32, "K32GetModuleInformation"));
    g_getDesc = reinterpret_cast<GetDescFn>(GetProcAddress(kb ? kb : k32, "GetThreadDescription"));
    if (!g_getDesc) g_getDesc = reinterpret_cast<GetDescFn>(GetProcAddress(k32, "GetThreadDescription"));
    if (!g_getDesc) {
        SLOG("SP: GetThreadDescription not available - can't find the game's threads, profiler off");
        return;
    }
    if (HANDLE h = CreateThread(nullptr, 0, SamplerThread, nullptr, 0, nullptr)) {
        SetThreadPriority(h, THREAD_PRIORITY_ABOVE_NORMAL);  // so a busy CPU doesn't skew the sampling interval
        CloseHandle(h);
        if (g_cfg.light) SLOG("SP: report top-5 sampler armed ([App]Game every %d ms, last %d s; ReportTop = 0 turns it off)", g_cfg.topMs, kTopWindowS);
        else SLOG("SP: profiler armed (starts after %d s)", g_cfg.startDelaySec);
    }
}

}  // namespace sp
