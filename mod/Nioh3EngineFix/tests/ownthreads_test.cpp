// ownthreads_test.cpp - #913: ownthreads::ForEach (NtGetNextThread own-process walk) sees exactly the thread set a
// Toolhelp snapshot filtered to this process sees, hands back a usable query handle, and notices exits. No game needed.
#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "../../common/ownthreads.h"

static int g_fail = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } \
    } while (0)

static std::vector<DWORD> ToolhelpOwn() {
    std::vector<DWORD> v;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return v;
    THREADENTRY32 te{};
    te.dwSize = sizeof te;
    for (BOOL ok = Thread32First(snap, &te); ok; te.dwSize = sizeof te, ok = Thread32Next(snap, &te))
        if (te.th32OwnerProcessID == GetCurrentProcessId()) v.push_back(te.th32ThreadID);
    CloseHandle(snap);
    std::sort(v.begin(), v.end());
    return v;
}

static HANDLE g_stop;
static DWORD WINAPI Parked(LPVOID) { WaitForSingleObject(g_stop, INFINITE); return 0; }

int main() {
    CHECK(ownthreads::NextThreadFn() != nullptr);  // every Windows 10/11 ntdll exports it
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::vector<HANDLE> th;
    for (int i = 0; i < 40; ++i) th.push_back(CreateThread(nullptr, 0, Parked, nullptr, 0, nullptr));

    std::vector<DWORD> walk;
    int handles = 0, timesOk = 0;
    const bool complete = ownthreads::ForEach([&](DWORD tid, HANDLE h) {
        walk.push_back(tid);
        if (h) {
            ++handles;
            FILETIME c, e, k, u;
            if (GetThreadTimes(h, &c, &e, &k, &u) && GetThreadId(h) == tid) ++timesOk;
        }
    });
    std::sort(walk.begin(), walk.end());
    const std::vector<DWORD> th32 = ToolhelpOwn();
    CHECK(complete);
    CHECK(walk.size() >= 41);
    CHECK(walk == th32);
    CHECK(std::adjacent_find(walk.begin(), walk.end()) == walk.end());  // no thread twice
    CHECK(handles == (int)walk.size());
    CHECK(timesOk == handles);
    std::printf("walk %zu threads, toolhelp %zu, handles %d\n", walk.size(), th32.size(), handles);

    // exits are noticed: after the 40 parked threads end, the walk drops them
    SetEvent(g_stop);
    WaitForMultipleObjects((DWORD)th.size(), th.data(), TRUE, 10000);
    std::vector<DWORD> ids;
    for (HANDLE h : th) ids.push_back(GetThreadId(h)), CloseHandle(h);
    Sleep(50);
    std::vector<DWORD> after;
    CHECK(ownthreads::ForEach([&](DWORD tid, HANDLE) { after.push_back(tid); }));
    int stale = 0;
    for (DWORD id : ids) stale += std::count(after.begin(), after.end(), id) ? 1 : 0;
    CHECK(stale == 0);
    CHECK(after.size() + 40 <= walk.size());
    std::printf("after exit %zu threads, stale %d\n", after.size(), stale);

    // #203132: callers (perfsnap, heartbeat, FLP) keep a handle per thread. An exited thread whose handle is still
    // open must not come back from the walk, or the cached handle keeps it listed forever (PC2 live: 291 vs 263).
    HANDLE held[8];
    for (HANDLE& h : held) h = CreateThread(nullptr, 0, [](LPVOID) -> DWORD { return 0; }, nullptr, 0, nullptr);
    WaitForMultipleObjects(8, held, TRUE, 10000);
    std::vector<DWORD> heldIds;
    for (HANDLE h : held) heldIds.push_back(GetThreadId(h));  // handles stay OPEN for the walk
    std::vector<DWORD> withHeld;
    CHECK(ownthreads::ForEach([&](DWORD tid, HANDLE) { withHeld.push_back(tid); }));
    int heldStale = 0;
    for (DWORD id : heldIds) heldStale += std::count(withHeld.begin(), withHeld.end(), id) ? 1 : 0;
    CHECK(heldStale == 0);
    std::sort(withHeld.begin(), withHeld.end());
    CHECK(withHeld == ToolhelpOwn());
    for (HANDLE h : held) CloseHandle(h);
    std::printf("exited but handle held: walk %zu threads, stale %d\n", withHeld.size(), heldStale);

    // timing: own walk vs a system-wide snapshot (the cost the swap removes)
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&a);
    for (int i = 0; i < 50; ++i) ownthreads::ForEach([](DWORD, HANDLE) {});
    QueryPerformanceCounter(&b);
    const double own = (double)(b.QuadPart - a.QuadPart) * 1e6 / (double)f.QuadPart / 50;
    QueryPerformanceCounter(&a);
    for (int i = 0; i < 50; ++i) ToolhelpOwn();
    QueryPerformanceCounter(&b);
    const double sys = (double)(b.QuadPart - a.QuadPart) * 1e6 / (double)f.QuadPart / 50;
    std::printf("per walk: own %.1f us, toolhelp %.1f us\n", own, sys);

    if (g_fail) std::printf("ownthreads_test: %d FAIL\n", g_fail);
    else std::printf("ownthreads_test: PASS\n");
    return g_fail ? 1 : 0;
}
