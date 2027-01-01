// startwatch.cpp - see startwatch.h; the search and the stubs are in startwatch_calc.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <d3d12.h>

#include "startwatch.h"
#include "startwatch_calc.h"
#include "../common/reports_client.h"
#include "../shared/codepatch.h"

namespace startwatch {
namespace {

constexpr double kMB = 1024.0 * 1024.0;
constexpr DWORD kWatchMs = 180000;  // a start that has not failed by then did not fail here
volatile LONG g_begun = 0, g_failed = 0;
ULONGLONG g_deviceAt = 0;  // tick of the device
Notes* g_notes = nullptr;
int g_stepsAll = 0;

void Say(LogFn log, const char* key, const char* text) {
    if (log) log("START: %s", text);
    reports::SetState(key, text);
}
LogFn g_log = nullptr;

unsigned CommitFreeMB() {
    MEMORYSTATUSEX m{sizeof m};
    return GlobalMemoryStatusEx(&m) ? (unsigned)(m.ullAvailPageFile / (1024 * 1024)) : 0;
}

bool TextRange(const uint8_t* base, uint32_t& lo, uint32_t& hi) {
    const auto* d = (const IMAGE_DOS_HEADER*)base;
    if (d->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto* n = (const IMAGE_NT_HEADERS64*)(base + d->e_lfanew);
    if (n->Signature != IMAGE_NT_SIGNATURE) return false;
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(n);
    for (int i = 0; i < n->FileHeader.NumberOfSections; ++i)
        if (memcmp(s[i].Name, ".text", 6) == 0) {
            lo = s[i].VirtualAddress;
            hi = lo + s[i].Misc.VirtualSize;
            return true;
        }
    return false;
}

// Runs inside the game's D3D12CreateDevice, on the thread that runs the start: no thread stands on a changed instruction.
bool Place(uint8_t* base, Sites& s) {
    uint32_t lo = 0, hi = 0;
    if (!TextRange(base, lo, hi) || !Find(base, lo, hi, s)) return false;
    uint8_t* page = codepatch::AllocNear((uintptr_t)base + lo, (uintptr_t)base + hi, 8192);  // code, then the notes on their own page
    if (!page) return false;
    auto* const notes = (Notes*)(page + 4096);
    uint8_t* p = page;
    static_assert(kMaxExits * kExitStub + kMaxSteps * kStepStubMax <= 4096, "the stubs fit on one page");
    for (int i = 0; i < s.exits; ++i) {
        uint8_t b[6];
        memcpy(b, base + s.exit[i].at, 6);
        Writer w{b + 2};
        w.D((uint32_t)((intptr_t)p - (intptr_t)(base + s.exit[i].at + 6)));
        p = ExitStub(p, notes, base, s.exit[i]);
        FlushInstructionCache(GetCurrentProcess(), page, 4096);
        codepatch::Patch(base + s.exit[i].at, b, 6);
    }
    for (int i = 0; i < s.steps; ++i) {
        uint8_t b[11];
        memset(b, 0x90, sizeof b);
        b[0] = 0xE9;
        const int32_t rel = (int32_t)((intptr_t)p - (intptr_t)(base + s.step[i].at + 5));
        memcpy(b + 1, &rel, 4);
        p = StepStub(p, notes, base, s.step[i], (uint32_t)i + 1);
        FlushInstructionCache(GetCurrentProcess(), page, 4096);
        codepatch::Patch(base + s.step[i].at, b, 4u + s.step[i].follow);
    }
    g_notes = notes;
    g_stepsAll = s.stepsAll;
    return true;
}

// A stub cannot log: this thread turns its notes into lines, before the Reports tool looks at the box (once a second).
DWORD WINAPI Watch(LPVOID) {
    const Notes& n = *g_notes;
    for (const ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < kWatchMs; Sleep(50)) {
        if (!n.exitAt && !n.stepFailed) continue;
        Sleep(20);  // the exit comes a moment before the step
        char t[96];
        if (n.exitAt) {
            snprintf(t, sizeof t, "graphics start gave up at Nioh3.exe+0x%X, code 0x%08X, %u ms after the device", n.exitAt, n.exitCode,
                     (unsigned)(GetTickCount64() - g_deviceAt));
            Say(g_log, "start_exit", t);
        }
        if (n.stepFailed) {
            snprintf(t, sizeof t, "step %u of %d failed (last one passed since the device: %u)", n.stepFailed, g_stepsAll, n.stepsPassed);
            Say(g_log, "start_step", t);
        }
        if (n.stepFailed) break;
    }
    return 0;
}

}  // namespace

void DeviceCreated(uint8_t* base, long hr, LogFn log) {
    g_log = log;
    char t[96];
    if (FAILED(hr)) {
        snprintf(t, sizeof t, "D3D12CreateDevice failed, code 0x%08lX", hr);
        Say(log, "start_device", t);
        return;
    }
    if (!base || InterlockedExchange(&g_begun, 1)) return;
    g_deviceAt = GetTickCount64();
    snprintf(t, sizeof t, "D3D12 device made, %u MB of system memory free to commit", CommitFreeMB());
    Say(log, "start_device", t);
    static Sites s;
    if (!Place(base, s)) {
        if (log) log("START: the start code is not the known one (exit %d, steps %d): a failed start is reported without its step", s.exitHits, s.chainHits);
        return;
    }
    if (log) log("START: watching %d exits of the graphics start and %d of %d start steps (%u ms)", s.exits, s.steps, s.stepsAll, (unsigned)(GetTickCount64() - g_deviceAt));
    if (HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h);
}

void AllocFailed(ID3D12Device* dev, const char* what, const char* as, uint64_t bytes, int heapType, unsigned flags, long hr) {
    const LONG n = InterlockedIncrement(&g_failed);
    if (n > 8) return;
    char t[96];
    snprintf(t, sizeof t, "%s %.1f MB t%d f%X %s: 0x%08lX, removed 0x%08lX, commit free %u MB", what, (double)bytes / kMB, heapType, flags, as,
             (unsigned long)hr, (unsigned long)(dev ? dev->GetDeviceRemovedReason() : S_OK), CommitFreeMB());
    if (g_log) g_log("START: request %ld failed: %s", n, t);
    if (n <= 2) reports::SetState(n == 1 ? "alloc_fail" : "alloc_fail2", t);  // the first is the cause, the second is its retry
}

void BigMove(uint64_t bytes, uint64_t budget, uint64_t usedBefore, uint64_t usedAfter) {
    char t[96];
    snprintf(t, sizeof t, "%.0f MB moved to the card: used %.0f -> %.0f of %.0f MB, commit free %u MB", (double)bytes / kMB, (double)usedBefore / kMB,
             (double)usedAfter / kMB, (double)budget / kMB, CommitFreeMB());
    Say(g_log, "start_memory", t);
}

}  // namespace startwatch
