// hidpoll_harness.cpp - HidPollOnChange offline test (src/hidpoll.cpp, board #747). Not a game test.
// Run via tests/run_hidpoll_harness.py [dump]. Must end ALL PASSED.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <thread>

#include "../../input/hidpoll.h"

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_fail;
}
static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    printf("    log: ");
    vprintf(fmt, a);
    printf("\n");
    va_end(a);
}
static ULONGLONG TimeWait() {
    const ULONGLONG t = GetTickCount64();
    hidpoll::Wait(500);
    return GetTickCount64() - t;
}

int main(int argc, char** argv) {
    // --plugwait: real CM registration; report how long after start each HID arrival/removal woke Wait() (pair with a
    // ViGEm DS4 plug/unplug from tools/hidpoll747/vds4_plug.py). Safety timer 60 s so only device events end a wait.
    if (argc > 1 && strcmp(argv[1], "--plugwait") == 0) {
        alignas(16) static uint8_t slots[8 * 0x2018];
        static volatile uint8_t ex = 1;
        hidpoll::Sites fs;
        fs.exitFlag = &ex;
        fs.slots = slots;
        fs.slotsEnd = slots + sizeof(slots);
        fs.stride = 0x2018;
        fs.pendingOff = 0x2014;
        hidpoll::SetSafetyMsForTest(60000);
        hidpoll::ArmForTest(fs, 1, &Log, true);
        const int n = argc > 2 ? atoi(argv[2]) : 2;
        LARGE_INTEGER fq, t0, t1;
        QueryPerformanceFrequency(&fq);
        QueryPerformanceCounter(&t0);
        for (int i = 0; i < n; ++i) {
            const auto before = hidpoll::Get();
            hidpoll::Wait(500);
            QueryPerformanceCounter(&t1);
            const auto after = hidpoll::Get();
            SYSTEMTIME st;
            GetLocalTime(&st);
            printf("WAKE %d at %02d:%02d:%02d.%03d (+%.3f s): device %llu safety %llu plain %llu cm %d\n", i, st.wHour, st.wMinute,
                   st.wSecond, st.wMilliseconds, (double)(t1.QuadPart - t0.QuadPart) / fq.QuadPart,
                   (unsigned long long)(after.wakeDevice - before.wakeDevice), (unsigned long long)(after.wakeSafety - before.wakeSafety),
                   (unsigned long long)(after.plainSleeps - before.plainSleeps), (int)hidpoll::CmActiveForTest());
            fflush(stdout);
        }
        return 0;
    }
    // ---- 1. signatures on the real game image (re/Nioh3.dump.exe: file offset == RVA) ----
    const char* dumpPath = argc > 1 ? argv[1] : "re\\Nioh3.dump.exe";
    HANDLE f = CreateFileA(dumpPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        printf("FAIL  cannot open %s\n", dumpPath);
        return 1;
    }
    LARGE_INTEGER sz;
    GetFileSizeEx(f, &sz);
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, (size_t)sz.QuadPart + 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    DWORD rd = 0;
    for (LONGLONG off = 0; off < sz.QuadPart;) {
        const LONGLONG left = sz.QuadPart - off;
        const DWORD chunk = (DWORD)(left < (1 << 26) ? left : (1 << 26));
        if (!ReadFile(f, img + off, chunk, &rd, nullptr) || !rd) break;
        off += rd;
    }
    CloseHandle(f);
    const uintptr_t base = (uintptr_t)img;
    hidpoll::Sites s;
    const char* why = hidpoll::Resolve(base, s);
    printf("      Resolve: %s\n", why ? why : "ok");
    Check(!why, "all signatures unique, in one function, calls go through the Sleep/CreateFileW/SetupDi imports");
    if (!why) {
        auto rva = [&](const volatile void* p) { return (unsigned long long)((uintptr_t)p - base); };
        printf("      sleep %llX cf %llX setupdi %llX exit %llX slots %llX..%llX stride %X pend %X\n", rva(s.sleepCall), rva(s.cfCall),
               rva(s.setupDiCall), rva(s.exitFlag), rva(s.slots), rva(s.slotsEnd), s.stride, s.pendingOff);
        Check(rva(s.sleepCall) == 0xAF4A20, "Sleep call = v2.02 AF4A20 (RE notes/hidpoll-747.md)");
        Check(rva(s.cfCall) == 0xAF37DC, "unknown-path CreateFileW = AF37DC");
        Check(rva(s.setupDiCall) == 0xAF2C7B, "SetupDiGetClassDevsW call = AF2C7B");
        Check(rva(s.exitFlag) == 0x45856C8, "exit flag = 45856C8");
        Check(rva(s.slots) == 0x45A6FB0 && rva(s.slotsEnd) == 0x45B7070, "8-slot table 45A6FB0..45B7070");
        Check(s.stride == 0x2018 && s.pendingOff == 0x2014, "stride 2018h, pending flag +2014h");
    }
    // A broken image must be refused, never half-patched.
    {
        uint8_t* bad = (uint8_t*)VirtualAlloc(nullptr, (size_t)sz.QuadPart + 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        memcpy(bad, img, (size_t)sz.QuadPart);
        if (!why) bad[(s.sleepCall - img) - 5] = 0xBA;  // mov ecx,1F4h -> mov edx,...
        hidpoll::Sites s2;
        Check(hidpoll::Resolve((uintptr_t)bad, s2) != nullptr, "changed Sleep signature -> refused");
        VirtualFree(bad, 0, MEM_RELEASE);
    }

    // ---- 2. path filter ----
    Check(hidpoll::IsSonyHidPath(L"\\\\?\\HID#VID_054C&PID_0CE6&MI_03#7&1&0&0000#{4d1e55b2-f16f-11cf-88cb-001111000030}"),
          "USB DualSense path is Sony");
    Check(hidpoll::IsSonyHidPath(L"\\\\?\\hid#{00001124-0000-1000-8000-00805f9b34fb}_vid&0002054c_pid&09cc#9&2&0&0000#{4d1e55b2-f16f-11cf-88cb-001111000030}"),
          "Bluetooth DS4 path is Sony");
    Check(!hidpoll::IsSonyHidPath(L"\\\\?\\HID#VID_046D&PID_C08B&MI_00#8&1&0&0000#{4d1e55b2-f16f-11cf-88cb-001111000030}"),
          "Logitech mouse path is not Sony");
    Check(!hidpoll::IsSonyHidPath(L"\\\\?\\HID#VID_37D7&PID_2401#x"), "the Main PC pad (37D7) is not Sony");

    // ---- 3. wait logic on fake game state ----
    alignas(16) static uint8_t fakeSlots[8 * 0x2018];
    static volatile uint8_t fakeExit = 1;
    hidpoll::Sites fs;
    fs.exitFlag = &fakeExit;
    fs.slots = fakeSlots;
    fs.slotsEnd = fakeSlots + sizeof(fakeSlots);
    fs.stride = 0x2018;
    fs.pendingOff = 0x2014;
    hidpoll::SetSafetyMsForTest(2000);
    Check(hidpoll::ArmForTest(fs, 1, &Log, false), "armed on fake state (mode 1)");

    ULONGLONG t = TimeWait();  // first wait: nothing changes -> safety (2 s since start)
    printf("      idle wait %llu ms\n", t);
    Check(t >= 1900 && t <= 2700 && hidpoll::Get().wakeSafety == 1, "no device change: no rescan until the safety timer");

    // Deterministic (no timer threads: a busy PC delayed them 0.5-1.5 s and flaked the checks).
    hidpoll::SignalForTest();  // the CM callback ran right after the last pass -> wait out the rest of 500 ms
    t = TimeWait();
    printf("      plug wait %llu ms\n", t);
    Check(t >= 450 && t <= 650 && hidpoll::Get().wakeDevice == 1 && hidpoll::Get().wakeFloor == 1,
          "HID arrival/removal right after a pass -> rescan 500 ms after it (never faster than stock)");
    for (int i = 0; i < 3; ++i) hidpoll::SignalForTest();  // a flapping device: still one pass per 500 ms
    t = TimeWait();
    printf("      flap wait %llu ms\n", t);
    Check(t >= 450 && t <= 650 && hidpoll::Get().wakeDevice == 2, "flapping device -> passes stay >= 500 ms apart");
    {  // plug long after the last pass -> wakes right away (no extra floor). Loose bounds: timer threads lag on a busy PC.
        hidpoll::SetSafetyMsForTest(6000);
        std::thread([] {
            Sleep(1200);
            hidpoll::SignalForTest();
        }).detach();
        const auto fb = hidpoll::Get().wakeFloor;
        t = TimeWait();
        printf("      late plug wait %llu ms\n", t);
        Check(t >= 1150 && t <= 4000 && hidpoll::Get().wakeDevice == 3 && hidpoll::Get().wakeFloor == fb &&
                  hidpoll::Get().wakeSafety == 1,
              "plug 1.2 s after the last pass -> rescan at once, no floor");
        hidpoll::SetSafetyMsForTest(2000);
    }

    fakeExit = 0;  // the game cleared its loop flag -> back after one slice
    t = TimeWait();
    printf("      exit wait %llu ms\n", t);
    Check(t <= 700 && hidpoll::Get().wakeExit == 1, "game exit flag -> back within one 500 ms slice");
    fakeExit = 1;
    hidpoll::ArmForTest(fs, 1, &Log, false);  // the exit dropped the (fake) registration; keep testing without real CM

    fakeSlots[2 * 0x2018] = 1;                                  // slot 2 used
    *(uint64_t*)(fakeSlots + 2 * 0x2018 + 8) = 0x1234;          // has a path
    fakeSlots[2 * 0x2018 + 0x2014] = 1;                         // feature report pending
    t = TimeWait();
    printf("      pending wait %llu ms\n", t);
    Check(t <= 650 && hidpoll::Get().wakePending == 1, "pending slot work -> pass after one slice (stock latency)");
    fakeSlots[2 * 0x2018 + 0x2014] = 0;

    // Sony path the game cannot open -> stock cadence; a non-Sony failure does not.
    HANDLE h = (HANDLE)hidpoll::OpenHook(L"\\\\?\\HID#VID_046D&PID_C08B#nonexistent", GENERIC_READ | GENERIC_WRITE, 3, nullptr,
                                         OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    Check(h == INVALID_HANDLE_VALUE && GetLastError() != 0, "failed open returns the game's own result + last error");
    Check(hidpoll::Get().sonyFails == 0, "mouse failure is not a Sony failure");
    hidpoll::OpenHook(L"\\\\?\\HID#VID_054C&PID_0CE6#nonexistent", GENERIC_READ | GENERIC_WRITE, 3, nullptr, OPEN_EXISTING,
                      FILE_FLAG_OVERLAPPED, nullptr);
    t = TimeWait();
    printf("      sony-fail wait %llu ms\n", t);
    Check(hidpoll::Get().sonyFails == 1 && hidpoll::Get().wakeSonyFail == 1 && t >= 450 && t <= 650,
          "Sony path not opened -> stock 500 ms rescan");
    t = TimeWait();  // it 'opened' (no failure this pass) -> back to on-change
    Check(hidpoll::Get().wakeSonyFail == 1 && hidpoll::Get().wakeDevice == 3 && t >= 1400, "Sony path opened next pass -> on-change again");

    // Successful open passes through.
    wchar_t tmp[MAX_PATH], tf[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    GetTempFileNameW(tmp, L"hpl", 0, tf);
    h = (HANDLE)hidpoll::OpenHook(tf, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    Check(h != INVALID_HANDLE_VALUE, "successful open returns a real handle");
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    DeleteFileW(tf);

    // Count-only mode = stock timing.
    hidpoll::ArmForTest(fs, 2, &Log, false);
    const auto pb = hidpoll::Get().plainSleeps;
    t = TimeWait();
    Check(t >= 450 && t <= 650 && hidpoll::Get().plainSleeps == pb + 1, "mode 2 count-only keeps Sleep(500)");

    // ---- 4. real CM registration on this machine (no device plugged: registration + exit unregister only) ----
    hidpoll::ArmForTest(fs, 1, &Log, true);
    static volatile bool sawCm = false;
    std::thread([] {
        Sleep(300);
        sawCm = hidpoll::CmActiveForTest();
        fakeExit = 0;
    }).detach();
    const auto wd = hidpoll::Get().plainSleeps;
    t = TimeWait();
    Check(sawCm && hidpoll::Get().plainSleeps == wd, "real CM_Register_Notification(HID) registers on this PC (no fallback)");
    Check(!hidpoll::CmActiveForTest(), "exit flag unregisters on the pad thread");
    fakeExit = 1;

    // ---- 4b. FreeLibrary path: Stop(false) only disarms; the live registration is left (no CM call under loader lock) ----
    {
        hidpoll::ArmForTest(fs, 1, &Log, true);
        hidpoll::SignalForTest();  // wake the first wait after its 500 ms floor
        TimeWait();                // registers CM on this (pad) thread
        const bool before = hidpoll::CmActiveForTest();
        hidpoll::Stop(false);
        Check(before && hidpoll::CmActiveForTest(), "Stop(false) keeps the CM registration (no unregister inside DllMain)");
        t = TimeWait();
        Check(t >= 450 && t <= 650, "after Stop(false) Wait is plain Sleep(500)");
    }
    {  // the callback CM really calls: SetEvent(ctx) stub on a never-freed page, returns ERROR_SUCCESS
        hidpoll::ArmForTest(fs, 1, &Log, false);
        hidpoll::SetSafetyMsForTest(6000);
        const auto wdev = hidpoll::Get().wakeDevice;
        const bool ret = hidpoll::FireCmStubForTest();
        t = TimeWait();
        Check(ret && hidpoll::Get().wakeDevice == wdev + 1 && t <= 650, "CM callback stub sets the event and returns 0");
        hidpoll::SetSafetyMsForTest(2000);
    }

    // ---- 5. Start() patches the dump copy's Sleep call to a near stub -> Wait ----
    if (!why) {
        wchar_t ini[MAX_PATH];
        GetTempFileNameW(tmp, L"hpi", 0, ini);
        WritePrivateProfileStringW(L"Perf", L"HidPollOnChange", L"1", ini);
        hidpoll::StartInfo si;
        si.log = &Log;
        si.iniPath = ini;
        si.base = base;
        hidpoll::Start(si);
        uint8_t* site = img + 0xAF4A20;
        bool ok = site[0] == 0xE8 && site[5] == 0x90;
        if (ok) {
            int32_t rel;
            memcpy(&rel, site + 1, 4);
            uint8_t* stub = site + 5 + rel;
            void* tgt = nullptr;
            memcpy(&tgt, stub + 6, 8);
            ok = stub[0] == 0xFF && stub[1] == 0x25 && tgt == (void*)&hidpoll::Wait;
        }
        Check(ok, "Start: Sleep site = call near stub -> hidpoll::Wait (E8 + NOP, 6 bytes)");
        Check(img[0xAF37DC] == 0xFF && img[0xAF37DD] == 0x15, "Start: CreateFileW site untouched until the pad thread's first Wait");
        DeleteFileW(ini);
    }

    printf(g_fail ? "%d FAILED\n" : "ALL PASSED\n", g_fail);
    return g_fail ? 1 : 0;
}
