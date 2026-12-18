// thrsched_rtp.cpp - RTP render-thread priority (rewrite M5 F10: was thrsched.cpp; see thrsched.h).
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

namespace thrsched {
namespace detail {
namespace {

// ======================================================================================================================
// RTP render-thread priority
// ======================================================================================================================
volatile uint32_t g_rtpSwitch = 0;
bool g_rtpInstalled = false;
int g_rtpLevel = THREAD_PRIORITY_ABOVE_NORMAL;
struct Boost {
    DWORD tid = 0;
    HANDLE h = nullptr;
    int role = kOther;
    int orig = THREAD_PRIORITY_NORMAL;
    bool boosted = false;
    bool gone = false;
};
std::vector<Boost> g_boost;
SRWLOCK g_boostLock = SRWLOCK_INIT;
volatile LONG g_rtpResets = 0, g_rtpSets = 0, g_rtpRestores = 0;
std::unordered_map<DWORD, int> g_rtpRole;  // tid -> role (cache; unnamed threads re-queried a few times)
std::unordered_map<DWORD, int> g_rtpTries;

// RtpDiscover part: the thread already has a live tracking entry
static __forceinline bool RtpTracked(const DWORD tid) {
    bool have = false;
    for (const Boost& b : g_boost)
        if (b.tid == tid && !b.gone) have = true;
    return have;
}

// RtpDiscover part: threads no longer alive are marked gone and their handle closed
static __forceinline void RtpDropGone(std::vector<DWORD>& alive) {
    for (Boost& b : g_boost)
        if (!b.gone && std::find(alive.begin(), alive.end(), b.tid) == alive.end()) {
            b.gone = true;
            CloseHandle(b.h);
            b.h = nullptr;
        }
}

void RtpDiscover() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    const DWORD pid = GetCurrentProcessId();
    const DWORD ptid = g_presentTid ? (DWORD)g_presentTid() : 0;
    std::vector<DWORD> alive;
    THREADENTRY32 te{};
    te.dwSize = sizeof(te);
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid) continue;
        const DWORD tid = te.th32ThreadID;
        alive.push_back(tid);
        int role;
        auto it = g_rtpRole.find(tid);
        if (it != g_rtpRole.end() && (it->second != kOther || g_rtpTries[tid] >= 5)) role = it->second;
        else {
            char nm[64];
            uintptr_t st;
            QueryThread(tid, nm, sizeof nm, &st, &role);
            g_rtpRole[tid] = role;
            ++g_rtpTries[tid];
        }
        if (ptid && tid == ptid && role == kOther) role = kPresent;
        if (role != kGame && role != kDispatch && role != kEcl && role != kPresent) continue;
        if (RtpTracked(tid)) continue;
        HANDLE h = OpenThread(THREAD_SET_LIMITED_INFORMATION | THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
        if (!h) continue;
        Boost b;
        b.tid = tid;
        b.h = h;
        b.role = role;
        b.orig = GetThreadPriority(h);
        g_boost.push_back(b);
        TLOG("RTP: render thread %s tid %lu found (priority %d)", kRoleName[role], (unsigned long)tid, b.orig);
    }
    CloseHandle(snap);
    RtpDropGone(alive);
}

void RtpApply(bool on) {
    for (Boost& b : g_boost) {
        if (b.gone || !b.h) continue;
        const int cur = GetThreadPriority(b.h);
        if (cur == THREAD_PRIORITY_ERROR_RETURN) continue;
        if (on) {
            if (!b.boosted) b.orig = cur;
            const int want = std::max(b.orig, g_rtpLevel);  // never lower a thread the engine already raised
            if (cur >= want) continue;                       // already there (or raised further by someone else)
            if (b.boosted) InterlockedIncrement(&g_rtpResets);  // it was ours and got lowered again (the engine)
            if (SetThreadPriority(b.h, want)) {
                b.boosted = true;
                InterlockedIncrement(&g_rtpSets);
            }
        } else if (b.boosted) {
            if (SetThreadPriority(b.h, b.orig)) InterlockedIncrement(&g_rtpRestores);
            b.boosted = false;
        }
    }
}

DWORD WINAPI RtpThread(LPVOID) {
    LARGE_INTEGER f, now;
    QueryPerformanceFrequency(&f);
    LONGLONG lastFind = 0, lastApply = 0;
    uint32_t last = 2;  // force a first apply
    for (;;) {
        QueryPerformanceCounter(&now);
        const uint32_t sw = g_rtpSwitch ? 1u : 0u;
        const bool find = now.QuadPart - lastFind > f.QuadPart * 2;
        if (find || sw != last || now.QuadPart - lastApply > f.QuadPart) {
            AcquireSRWLockExclusive(&g_boostLock);
            if (find) {
                RtpDiscover();
                lastFind = now.QuadPart;
            }
            RtpApply(sw != 0);
            ReleaseSRWLockExclusive(&g_boostLock);
            if (sw != last && last != 2) TLOG("RTP: switch %s", sw ? "ON" : "off");
            last = sw;
            lastApply = now.QuadPart;
        }
        Sleep(50);
    }
}

}  // namespace

void StartRtp(const wchar_t* iniPath) {
    auto I = [&](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, iniPath); };
    const int rtp = I(L"Patches", L"RTP", 0);
    if (rtp == 1 || rtp == 2) {
        const int lvl = std::clamp(I(L"Tuning", L"RTP_Level", 1), 1, 2);
        g_rtpLevel = lvl == 2 ? THREAD_PRIORITY_HIGHEST : THREAD_PRIORITY_ABOVE_NORMAL;
        if (!g_getDesc) TLOG("RTP: GetThreadDescription not available - off");
        else if (HANDLE h = CreateThread(nullptr, 0, RtpThread, nullptr, 0, nullptr)) {
            CloseHandle(h);
            g_rtpSwitch = rtp == 1 ? 1u : 0u;
            g_rtpInstalled = true;
            TLOG("RTP: installed, switch %s, level %s ([App]Game, SynergisticDispatcherTask, the Present thread, a named ECL thread)",
                 rtp == 1 ? "ON" : "off", lvl == 2 ? "HIGHEST" : "ABOVE_NORMAL");
        }
    }
}

}  // namespace detail

using namespace detail;

volatile uint32_t* RtpSwitch() { return g_rtpInstalled ? &g_rtpSwitch : nullptr; }

void RtpStatusLine(char* buf, unsigned n) {
    buf[0] = 0;
    if (!g_rtpInstalled || !n) return;
    int o = snprintf(buf, n, "RTP: switch %s, level %s | sets %ld, restores %ld, re-applied after an outside change %ld | threads:",
                     g_rtpSwitch ? "ON" : "off", g_rtpLevel == THREAD_PRIORITY_HIGHEST ? "HIGHEST" : "ABOVE_NORMAL", g_rtpSets, g_rtpRestores,
                     g_rtpResets);
    AcquireSRWLockShared(&g_boostLock);
    for (const Boost& b : g_boost) {
        if (b.gone || o >= (int)n - 64) continue;
        o += snprintf(buf + o, n - o, " %s %lu (prio %d, was %d)", kRoleName[b.role], (unsigned long)b.tid, b.h ? GetThreadPriority(b.h) : 0, b.orig);
    }
    ReleaseSRWLockShared(&g_boostLock);
    if (o > 0 && o < (int)n && buf[o - 1] == ':') snprintf(buf + o, n - o, " none found yet");
}
}  // namespace thrsched
