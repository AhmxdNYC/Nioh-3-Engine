// thrsched_flp.cpp - FLP file-loader priority (rewrite M5 F10: was thrsched.cpp; see thrsched.h).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include <tlhelp32.h>
#include "../shared/codepatch.h"
#include <intrin.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <unordered_map>
#include <vector>

#include "thrsched.h"
#include "../shared/gamerva.h"
#include "thrsched_internal.h"
#include "../common/ownthreads.h"

namespace thrsched {
namespace detail {
namespace {

// ======================================================================================================================
// FLP file-loader priority (#102935): on a few-CPU process (affinity <= FileLoadPrio_MaxCpus) the two KTGLGraph.Cache
// file loader threads (FileLoad + FileLoad.Poll, a yield/poll loop) take ~1.2 of 4 cores in walk hitches while the
// disk reads < 18 MB/s and [App]Game waits for a core (notes/walk-hitch-102842.md). BELOW_NORMAL lets the main and
// render threads run first; the loaders still get every idle cycle. Re-checked every second (affinity can change).
// #103349: lowered during a level load, 6 normal workers on 4 CPUs starved the loaders and Continue never finished.
// So the loaders are lowered ONLY in the field: while the engine level-load window G+58Ah is set (the same byte
// loadstats / loadonly / prefetch read) or unreadable, they keep their original priority; a load seen while they are
// lowered restores them on the next 250 ms tick. Every lower / restore is logged with its reason.
// #85: G+58Ah stays 0 through boot and the title screen (no level load yet), so FLP lowered the loaders 1 s after
// start while the game was still streaming its boot data (crash #85 hit 14 s in, 4 CPUs). Nothing to fix there (no walk
// hitch before a level is loaded): the loaders are lowered only after the first level load has been seen (G+58Ah = 1).
// ======================================================================================================================
constexpr uint32_t kFlpGameMainPtr = 0x4759910, kFlpGm58A = 0x592;
int g_flpMaxCpus = 8;
// #148792 FileLoadPrio_Stream ([Tuning], default 1 since #150427): also lower the streaming workers that fill a 4c/8t CPU in the field
// (i7-6700 GH reports: KIDSTS[sN:TrySync], KIDSTS[sN:RequestLoad], [App]MuscleLoadManager, [App]TrySyncManager,
// KTGLGraph.Cache.UpdateTile, 33-80 % of a core each, notes/weakcpu-148792.md). Same gate as the loaders: field only,
// original priority during a level load, only while the affinity has <= FileLoadPrio_MaxCpus CPUs.
int g_flpStream = 0;
// 0 = not ours, 1 = FileLoad, 2 = FileLoad.Poll, 3 = streaming worker (FileLoadPrio_Stream)
int FlpKind(PCWSTR d) {
    if (!wcscmp(d, L"KTGLGraph.Cache.FileLoad")) return 1;
    if (!wcscmp(d, L"KTGLGraph.Cache.FileLoad.Poll")) return 2;
    if (!g_flpStream) return 0;
    if (!wcsncmp(d, L"KIDSTS[", 7) && (wcsstr(d, L":TrySync]") || wcsstr(d, L":RequestLoad]"))) return 3;
    if (!wcscmp(d, L"[App]MuscleLoadManager") || !wcscmp(d, L"[App]TrySyncManager") || !wcscmp(d, L"KTGLGraph.Cache.UpdateTile")) return 3;
    return 0;
}
volatile LONG g_flpSets = 0, g_flpRestores = 0, g_flpThreads = 0;
volatile LONG g_flpWalks = 0;  // #180644: own-thread walks (stays 0 while the affinity is above the cap)
volatile LONG g_flpActive = 0;
struct Lowered {
    DWORD tid = 0;
    HANDLE h = nullptr;
    int orig = THREAD_PRIORITY_NORMAL;
    bool lowered = false;
    bool poll = false;  // KTGLGraph.Cache.FileLoad.Poll (else FileLoad)
    wchar_t name[64] = {};  // thread description (log label)
};

bool FlpSafeRead(uintptr_t a, void* out, size_t n) {
    if (a < 0x10000) return false;
    __try {
        memcpy(out, (const void*)a, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// 1 = level load in progress, 0 = not loading, -1 = unreadable (treated as loading: never lower blind).
int FlpLoading() {
    const uint32_t r = Grva(kFlpGameMainPtr);
    if (!g_base || !r) return -1;
    uintptr_t gm = 0;
    uint8_t f = 1;
    if (!FlpSafeRead(g_base + r, &gm, sizeof(gm)) || gm < 0x10000 || !FlpSafeRead(gm + kFlpGm58A, &f, 1)) return -1;
    return f ? 1 : 0;
}

// #180644 / #913: shared own-process thread walker (mod/common/ownthreads.h).
template <class F>
bool ForEachOwnThread(F&& f) { return ownthreads::ForEach(f); }

DWORD WINAPI FlpThread(LPVOID) {
    std::vector<Lowered> lw;
    std::unordered_map<DWORD, int> tries;  // tid -> name queries (threads get their name shortly after creation)
    int lastCpus = -1, lastLoad = -2;
    bool seenLoad = false;  // #85: boot / title (no level load yet) is not the field
    for (unsigned tick = 0;; ++tick) {
        const int cpus = AffinityCpus();
        const bool few = cpus <= g_flpMaxCpus;
        if (cpus != lastCpus) TLOG("FLP: process affinity %d CPUs -> file loader priority %s", cpus, few ? "BELOW_NORMAL in the field" : "unchanged");
        lastCpus = cpus;
        const int load = FlpLoading();
        if (load == 1) seenLoad = true;
        if (load != lastLoad)
            TLOG("FLP: level load %s", load == 1 ? "in progress" : load < 0 ? "flag unreadable" : seenLoad ? "done (field)" : "none yet (boot / title, loaders unchanged)");
        lastLoad = load;
        const bool on = few && load == 0 && seenLoad;
        const char* why = !few ? "affinity above cap" : load == 1 ? "level load in progress" : load < 0 ? "load flag unreadable" : !seenLoad ? "boot / title" : "field";
        // Thread discovery once a second; the priority decision below runs every 250 ms tick.
        if (tick % 4 != 0) {
            for (Lowered& l : lw)
                if (!on && l.lowered) {
                    if (SetThreadPriority(l.h, l.orig)) InterlockedIncrement(&g_flpRestores);
                    TLOG("FLP: restore %ls tid %lu to %d (%s)", l.name, (unsigned long)l.tid, l.orig, why);
                    l.lowered = false;
                }
            g_flpActive = on ? 1 : 0;
            Sleep(250);
            continue;
        }
        // Both loaders found: no more thread walks; only check that they still live (GetExitCodeThread).
        // FileLoadPrio_Stream: the KIDSTS pools and streaming managers can start later, so keep the 1 s walk.
        // #180644: no walk at all while the affinity is above FileLoadPrio_MaxCpus. FLP never lowers a thread there
        // (Main PC 12, PC2 12, Ally 16 CPUs); threads already found stay in lw for the restore path.
        bool haveLoad = false, havePoll = false;
        for (size_t i = 0; i < lw.size();) {
            DWORD ec = 0;
            if (GetExitCodeThread(lw[i].h, &ec) && ec != STILL_ACTIVE) {
                CloseHandle(lw[i].h);
                lw.erase(lw.begin() + i);
                continue;
            }
            (lw[i].poll ? havePoll : haveLoad) = true;
            ++i;
        }
        std::vector<DWORD> alive;
        const bool walk = few && !(haveLoad && havePoll && !g_flpStream);
        if (walk) InterlockedIncrement(&g_flpWalks);
        if (walk && ForEachOwnThread([&](DWORD tid, HANDLE h) {
                alive.push_back(tid);
                bool have = false;
                for (const Lowered& l : lw) have |= l.tid == tid;
                if (have) return;
                int& t = tries[tid];
                if (t >= 5) return;
                ++t;
                HANDLE q = h ? h : OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
                if (!q) return;
                PWSTR d = nullptr;
                bool match = false, poll = false;
                wchar_t nm[64] = {};
                if (SUCCEEDED(g_getDesc(q, &d)) && d) {
                    if (*d) t = 5;  // named: decided
                    const int kind = FlpKind(d);
                    poll = kind == 2;
                    match = kind != 0;
                    if (match) {
                        wcsncpy_s(nm, d, _TRUNCATE);
                        TLOG("FLP: %s thread %ls tid %lu found (priority %d)", kind == 3 ? "streaming" : "file loader", d, (unsigned long)tid, GetThreadPriority(q));
                    }
                    LocalFree(d);
                }
                if (!h) CloseHandle(q);
                if (!match) return;
                Lowered l;
                l.tid = tid;
                l.h = OpenThread(THREAD_SET_LIMITED_INFORMATION | THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
                if (!l.h) return;
                l.orig = GetThreadPriority(l.h);
                l.poll = poll;
                wcsncpy_s(l.name, nm, _TRUNCATE);
                lw.push_back(l);
            })) {
            for (size_t i = 0; i < lw.size();) {
                if (std::find(alive.begin(), alive.end(), lw[i].tid) == alive.end()) {
                    CloseHandle(lw[i].h);
                    lw.erase(lw.begin() + i);
                } else ++i;
            }
            for (auto it = tries.begin(); it != tries.end();)
                it = std::find(alive.begin(), alive.end(), it->first) == alive.end() ? tries.erase(it) : std::next(it);
        }
        int attemptedLower = 0;
        int succeededLower = 0;
        for (Lowered& l : lw) {
            const int cur = GetThreadPriority(l.h);
            if (cur == THREAD_PRIORITY_ERROR_RETURN) continue;
            if (on) {
                if (!l.lowered) l.orig = cur;
                const int want = std::min(l.orig, (int)THREAD_PRIORITY_BELOW_NORMAL);  // never raise a thread
                if (cur != want) {
                    ++attemptedLower;
                    if (SetThreadPriority(l.h, want) && GetThreadPriority(l.h) == want) {
                        ++succeededLower;
                        InterlockedIncrement(&g_flpSets);
                        TLOG("FLP: lower %ls tid %lu %d -> %d (%s)", l.name, (unsigned long)l.tid, cur, want, why);
                        l.lowered = true;
                    }
                } else {
                    l.lowered = true;
                }
            } else if (l.lowered) {
                if (SetThreadPriority(l.h, l.orig)) InterlockedIncrement(&g_flpRestores);
                TLOG("FLP: restore %ls tid %lu to %d (%s)", l.name, (unsigned long)l.tid, l.orig, why);
                l.lowered = false;
            }
        }
        // GH #258: if SetThreadPriority is a kernel/Wine no-op (attempts fail twice in a row with 0 total sets),
        // stop the 1 Hz thread-walk loop cleanly instead of burning CPU enumerating ~300 threads forever.
        static int s_noopPasses = 0;
        if (on && attemptedLower > 0 && succeededLower == 0 && g_flpSets == 0) {
            if (++s_noopPasses >= 2) {
                TLOG("FLP: SetThreadPriority had no effect (lowered=0) - disabling to stop thread walks");
                for (Lowered& l : lw) CloseHandle(l.h);
                lw.clear();
                g_flpThreads = 0;
                g_flpActive = 0;
                return 0;
            }
        } else if (succeededLower > 0) {
            s_noopPasses = 0;
        }
        g_flpThreads = (LONG)lw.size();
        g_flpActive = on ? 1 : 0;
        Sleep(250);
    }
}

}  // namespace

void StartFlp(const wchar_t* iniPath, bool isWine) {
    auto I = [&](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, iniPath); };
    // FLP ([Patches] FileLoadPrio = 0 | 1, default 1, [Tuning] FileLoadPrio_MaxCpus = 8): see FlpThread
    if (I(L"Patches", L"FileLoadPrio", 1) == 1) {  // default 1 since v1.8.19 (WalkFixDefaultV, dllmain)
        g_flpMaxCpus = std::clamp(I(L"Tuning", L"FileLoadPrio_MaxCpus", 8), 1, 64);
        g_flpStream = I(L"Tuning", L"FileLoadPrio_Stream", 1) == 1 ? 1 : 0;
        if (isWine) {
            TLOG("FLP: skipped under Wine/Proton (SetThreadPriority is a no-op; avoids 1 Hz thread walks)");
        } else if (!g_getDesc) TLOG("FLP: GetThreadDescription not available - off");
        else if (HANDLE h = CreateThread(nullptr, 0, FlpThread, nullptr, 0, nullptr)) {
            CloseHandle(h);
            TLOG("FLP: installed (KTGLGraph.Cache.FileLoad + .Poll%s BELOW_NORMAL in the field only, not during a level load, while the process affinity has <= %d CPUs)", g_flpStream ? " + streaming workers (FileLoadPrio_Stream)" : "", g_flpMaxCpus);
        }
    }
}

int FlpStatus(char* buf, unsigned n) {
    int o = 0;
    if (g_flpThreads || g_flpSets) o = snprintf(buf, n, "FLP: %s | loader threads %ld, lowered %ld, restored %ld, thread walks %ld", g_flpActive ? "active" : "idle", g_flpThreads, g_flpSets, g_flpRestores, g_flpWalks);
    return o;
}

}  // namespace detail
}  // namespace thrsched
