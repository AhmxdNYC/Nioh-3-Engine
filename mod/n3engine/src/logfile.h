// logfile.h - Nioh3Engine.log as Core writes it: Put() copies a line into memory and returns, a thread of its own writes it. So a slow
// disk, a virus scanner or a program that holds the file never holds a game thread. The lines leave in the order they came.
// They still reach the file when the game ends: a crash waits for the writer (CrashVeh), a normal exit writes the rest (AtExit), and
// whoever ends the process with TerminateProcess asks for it first (Nioh3Core_LogSync). Until the writer runs - while Windows is still
// loading a DLL, no new thread starts - the caller writes, with one try.
// The memory is a fixed ring: at exit Windows has stopped every other thread at any point, and only plain memory is sure to be whole then.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

class LogFile {
public:
    static constexpr size_t kCap = 256 * 1024;
    // DllMain
    void Init(const wchar_t* path) {
        wcscpy_s(path_, path);
        ending_ = (BOOLEAN(NTAPI*)())(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlDllShutdownInProgress");
        self_ = this;
        if (path_[0]) AddVectoredExceptionHandler(1, CrashVeh);
    }
    void Put(const char* s, size_t n) {
        if (!path_[0]) return;
        const bool end = Ending();  // the thread that held the lock may be gone
        if (!end) AcquireSRWLockExclusive(&lock_);
        NoteLost();
        if (lost_ || !Room(n)) ++lost_;
        else Copy(s, n);
        if (!end) ReleaseSRWLockExclusive(&lock_);
        if (!end) Start();
        if (end || !running_) Write();
        if (wake_) SetEvent(wake_);
    }
    // Waits until all lines of before this call are in the file. false = they are not: `ms` went by without the writer getting on.
    bool Sync(DWORD ms) {
        const LONG64 want = Tail();
        LONG64 at = Head();
        for (ULONGLONG t = GetTickCount64(); at < want;) {
            if (Ending() || !running_) Write();
            else { SetEvent(wake_); Sleep(1); }
            const LONG64 now = Head();
            if (now != at) { at = now; t = GetTickCount64(); }
            else if (GetTickCount64() - t >= ms) return false;
        }
        return true;
    }
    void AtExit() { Sync(100); }  // DllMain, process exit: this is the only thread left

private:
    LONG64 Head() { return InterlockedCompareExchange64(&head_, 0, 0); }
    LONG64 Tail() { return InterlockedCompareExchange64(&tail_, 0, 0); }
    bool Ending() const { return ending_ && ending_(); }
    bool Room(size_t n) { return (size_t)(Tail() - Head()) + n <= kCap; }
    void Copy(const char* s, size_t n) {
        const LONG64 t = Tail();
        const size_t at = (size_t)(t % (LONG64)kCap), first = n < kCap - at ? n : kCap - at;
        memcpy(ring_ + at, s, first);
        memcpy(ring_, s + first, n - first);
        InterlockedExchange64(&tail_, t + (LONG64)n);
    }
    // where lines are missing, the log says how many
    void NoteLost() {
        if (!lost_) return;
        char s[96];
        const int n = _snprintf_s(s, sizeof s, _TRUNCATE, "[core][warn][core] Core: %u lines lost here, the log file was busy for too long\r\n", lost_);
        if (n <= 0 || !Room((size_t)n + 4096)) return;  // with space for the lines after it
        Copy(s, (size_t)n);
        lost_ = 0;
    }
    // One try to bring what is there into the file. One thread at a time.
    bool Write() {
        const bool end = Ending();
        if (InterlockedExchange(&writing_, 1) && !end) return false;
        const LONG64 h = Head(), t = Tail();
        if (h < t) {
            HANDLE f = CreateFileW(path_, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                for (LONG64 at = h; at < t;) {
                    const size_t from = (size_t)(at % (LONG64)kCap), left = (size_t)(t - at);
                    DWORD n = 0;
                    if (!WriteFile(f, ring_ + from, (DWORD)(left < kCap - from ? left : kCap - from), &n, nullptr) || !n) break;
                    at += n;
                    InterlockedExchange64(&head_, at);
                }
                CloseHandle(f);
            }
        }
        const bool all = Head() == t;
        InterlockedExchange(&writing_, 0);
        return all;
    }
    void Start() {
        if (started_ || InterlockedExchange(&started_, 1)) return;
        HMODULE self;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)(void*)&CrashVeh, &self);  // its code must stay
        wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HANDLE t = wake_ ? CreateThread(nullptr, 0, Writer, this, 0, nullptr) : nullptr;
        if (t) CloseHandle(t);  // else every caller writes its own lines
    }
    static DWORD WINAPI Writer(LPVOID p) {
        LogFile& me = *(LogFile*)p;
        InterlockedExchange(&me.running_, 1);
        for (unsigned failed = 0;;) {
            if (me.Write()) {
                failed = 0;
                AcquireSRWLockExclusive(&me.lock_);
                me.NoteLost();
                ReleaseSRWLockExclusive(&me.lock_);
                if (me.Head() == me.Tail()) WaitForSingleObject(me.wake_, INFINITE);
            } else {
                Sleep(++failed < 50 ? 2 : 100);  // a scanner or a reader holds it: soon again
            }
        }
    }
    // Something crashes. Often a mod only tries a pointer and catches it, so this waits only when lines are due, and not again for a file
    // that is stuck. The writer does the work: this thread may have no stack left and may hold any lock.
    static LONG CALLBACK CrashVeh(EXCEPTION_POINTERS* e) {
        const DWORD c = e->ExceptionRecord->ExceptionCode;
        LogFile& me = *self_;
        if ((c == EXCEPTION_ACCESS_VIOLATION || c == EXCEPTION_STACK_OVERFLOW || c == EXCEPTION_ILLEGAL_INSTRUCTION || c == EXCEPTION_PRIV_INSTRUCTION ||
             c == EXCEPTION_IN_PAGE_ERROR || c == EXCEPTION_INT_DIVIDE_BY_ZERO || c == 0xC0000374 /* heap */) && me.running_) {
            const LONG64 h = me.Head();
            if (h != me.Tail() && h != me.stuck_ && !me.Sync(100)) InterlockedExchange64(&me.stuck_, me.Head());
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }

    static inline LogFile* self_ = nullptr;
    wchar_t path_[MAX_PATH] = L"";
    BOOLEAN(NTAPI* ending_)() = nullptr;
    SRWLOCK lock_ = SRWLOCK_INIT;  // tail_, lost_; never held while the file is touched
    unsigned lost_ = 0;            // lines that found the ring full
    HANDLE wake_ = nullptr;
    volatile LONG started_ = 0, running_ = 0, writing_ = 0;
    volatile LONG64 head_ = 0, tail_ = 0;  // bytes written to the file / put in, since the start
    volatile LONG64 stuck_ = -1;
    char ring_[kCap] = {};
};
