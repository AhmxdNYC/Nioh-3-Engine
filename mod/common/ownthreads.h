// ownthreads.h - walk only this process's threads (#180644, #913).
// CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD) copies every thread on the SYSTEM and Thread32Next maps + unmaps the
// snapshot section once per entry: FLP's 1 s discovery cost 0.061 core on Main PC (capture 169578, 95 % kernel).
// NtGetNextThread visits only our ~300 threads and hands back a query handle directly. Calls f(tid, h); h is
// THREAD_QUERY_LIMITED_INFORMATION | SYNCHRONIZE and is closed after f returns; exited threads are skipped. Toolhelp stays as the fallback when ntdll has no
// NtGetNextThread or the first call fails (then h is nullptr and f opens what it needs).
// Returns true only for a complete walk; false = partial or failed list, so callers must not prune "gone" threads.
#pragma once
#include <windows.h>
#include <tlhelp32.h>

namespace ownthreads {
using NtGetNextThreadFn = LONG(NTAPI*)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE);

inline NtGetNextThreadFn NextThreadFn() {
    static const NtGetNextThreadFn next = [] {
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        return nt ? reinterpret_cast<NtGetNextThreadFn>(GetProcAddress(nt, "NtGetNextThread")) : nullptr;
    }();
    return next;
}

template <class F>
bool ForEach(F&& f) {
    if (const NtGetNextThreadFn next = NextThreadFn()) {
        HANDLE prev = nullptr, cur = nullptr;
        constexpr LONG kNoMoreEntries = static_cast<LONG>(0x8000001AL);  // STATUS_NO_MORE_ENTRIES = normal end of walk
        unsigned n = 0;
        LONG st = 0;
        // #203132 (PC2 live): NtGetNextThread also returns threads that have EXITED but whose object is still alive
        // because someone holds a handle - and perfsnap/heartbeat/FLP cache one per thread, so a dead thread kept
        // its own handle alive and was never pruned (heartbeat thr 291 vs OS 263). Toolhelp lists only live threads:
        // skip signalled (terminated) thread objects to keep the same set. SYNCHRONIZE is needed for the wait.
        for (; n < 65536 && (st = next(GetCurrentProcess(), prev, THREAD_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, 0, 0, &cur)) >= 0; ++n) {
            if (prev) CloseHandle(prev);
            prev = cur;
            if (WaitForSingleObject(cur, 0) == WAIT_OBJECT_0) continue;  // exited thread, object kept alive by a handle
            if (const DWORD tid = GetThreadId(cur)) f(tid, cur);
        }
        if (prev) CloseHandle(prev);
        // gx-ops #193577: the calling thread is always ours, so 0 threads = the first call failed: fall through to
        // Toolhelp. regression #193645: a failure mid-walk (n > 0) returns false; f already saw those threads, so a
        // Toolhelp re-walk would visit them twice.
        if (n >= 65536 || st == kNoMoreEntries) return true;
        if (n) return false;
    }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    const DWORD pid = GetCurrentProcessId();
    THREADENTRY32 te{};
    te.dwSize = sizeof(te);
    for (BOOL ok = Thread32First(snap, &te); ok; te.dwSize = sizeof te, ok = Thread32Next(snap, &te))
        if (te.th32OwnerProcessID == pid) f(te.th32ThreadID, (HANDLE) nullptr);
    CloseHandle(snap);
    return true;
}
}  // namespace ownthreads
