// freeze_guard.h - one code patcher at a time in the process, whichever module it is in. C and C++. Include after <windows.h>.
//
// Every module compiles its own copy of the patch helpers, so the lock is a named kernel mutex (one per process id) and not a variable.
// Two kinds of work take it:
//   - whoever suspends other threads, for as long as any of them is suspended. Two freezers without it can suspend each other, and then
//     nothing resumes either of them;
//   - whoever unlocks a page of the game (code, import table, vtable), from before the first VirtualProtect until the old protection is
//     back. Protection belongs to the whole 4 KB page: without the lock another module's writer saves our "unlocked" as the old state, or
//     puts "read-only" back between our unlock and our write (access violation; Frame Pacing, Engine Fix and Crash Guards share +13E9000).
//
// Why waiting for it cannot deadlock:
//   - a waiter may be suspended by the holder: the holder resumes everything before it releases, so the wait just goes on;
//   - the holder is never suspended by another freezer, because that one is still waiting;
//   - it is the innermost lock. A caller may hold its own lock, the loader lock (CamKi patches in DllMain) or sit in a hook on the render
//     thread. So a holder must not take any of those: between open and close only VirtualProtect, the stores and the freeze. No
//     GetModuleHandle, LoadLibrary, CreateThread or call into the game there; log after the close (a log line takes only its file lock,
//     and nobody patches while holding that one);
//   - it is recursive on one thread: a frozen write inside an open page is fine;
//   - a holder that died leaves the mutex abandoned: the next one gets it. A holder that hangs costs each waiter N3_FREEZE_WAIT_MS, then
//     that patch is refused like a failed VirtualProtect. Not held = suspend nothing, write nothing.
// tools/fastrel/tests/test_rules.py freeze checks both kinds in all shipped code.
#pragma once
#include <windows.h>

#define N3_FREEZE_WAIT_MS 60000

// The guard's handle; 0 = not held (no mutex, or the time is up). Give it back with N3FreezeLeave on the same thread.
static inline HANDLE N3FreezeEnter(DWORD waitMs) {
    wchar_t name[] = L"Local\\Nioh3.CodePatch.Freeze.00000000";
    wchar_t* d = name + sizeof(name) / sizeof(name[0]) - 2;
    DWORD pid, w;
    HANDLE m;
    for (pid = GetCurrentProcessId(); pid; pid >>= 4) *d-- = (wchar_t)((pid & 15) < 10 ? L'0' + (pid & 15) : L'A' + (pid & 15) - 10);
    m = CreateMutexW(NULL, FALSE, name);
    if (!m) return NULL;
    w = WaitForSingleObject(m, waitMs);
    if (w == WAIT_OBJECT_0 || w == WAIT_ABANDONED) return m;
    CloseHandle(m);
    SetLastError(ERROR_TIMEOUT);
    return NULL;
}
static inline void N3FreezeLeave(HANDLE m) {
    if (!m) return;
    ReleaseMutex(m);
    CloseHandle(m);
}

// One unlocked range, for C code (C++: codepatch::PageUnlock below). Close it on every path, a fault handler too; a second close does nothing.
//   N3Page pg;
//   if (!N3PageOpen(&pg, site, 5, PAGE_EXECUTE_READWRITE)) { Log(...); return 0; }
//   ...stores...
//   N3PageClose(&pg);
typedef struct N3Page {
    void* at;
    SIZE_T n;
    DWORD old;
    HANDLE guard;
} N3Page;

static inline int N3PageOpen(N3Page* p, void* at, SIZE_T n, DWORD prot) {  // 1 = writable; 0 = refused (GetLastError), nothing held
    HANDLE guard = N3FreezeEnter(N3_FREEZE_WAIT_MS);
    p->guard = NULL;
    if (!guard) return 0;
    p->at = at;
    p->n = n;
    p->old = 0;
    if (!VirtualProtect(at, n, prot, &p->old)) {
        const DWORD e = GetLastError();
        N3FreezeLeave(guard);
        SetLastError(e);
        return 0;
    }
    p->guard = guard;
    return 1;
}
static inline void N3PageClose(N3Page* p) {  // the old protection back, then the guard
    DWORD t;
    if (!p->guard) return;
    VirtualProtect(p->at, p->n, p->old, &t);
    N3FreezeLeave(p->guard);
    p->guard = NULL;
}

#ifdef __cplusplus
namespace codepatch {
namespace {

// The lock alone, for a scope. A helper that suspends takes a `const FreezeGuard&`, so it cannot be called without one.
class FreezeGuard {
public:
    explicit FreezeGuard(DWORD waitMs = N3_FREEZE_WAIT_MS) : m_(N3FreezeEnter(waitMs)) {}
    ~FreezeGuard() { N3FreezeLeave(m_); }
    FreezeGuard(const FreezeGuard&) = delete;
    FreezeGuard& operator=(const FreezeGuard&) = delete;
    explicit operator bool() const { return m_ != nullptr; }

private:
    HANDLE m_;
};

// Guard + unlocked range. Close() right after the stores: it puts the protection back and lets the next patcher in; the destructor
// does it on an early return. false = refused, write nothing.
class PageUnlock {
public:
    PageUnlock(void* at, size_t n, DWORD prot = PAGE_EXECUTE_READWRITE) { N3PageOpen(&p_, at, n, prot); }
    ~PageUnlock() { Close(); }
    PageUnlock(const PageUnlock&) = delete;
    PageUnlock& operator=(const PageUnlock&) = delete;
    explicit operator bool() const { return p_.guard != nullptr; }
    void Close() { N3PageClose(&p_); }

private:
    N3Page p_ = {};
};

}  // namespace
}  // namespace codepatch
#endif
