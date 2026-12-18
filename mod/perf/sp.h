// sp.h - in-process sampling profiler for Nioh3EngineFix ([Profiler] SP = 1). Measurement only: never changes the game.
//
// Why: the ROG Ally (Proton) has no perf, and /proc sampling only shows "running" or "in ioctl" without telling WHICH game
// code is hot. SP samples the game's own threads from inside the process and writes the hottest Nioh3.exe functions to
// the log every ReportSec seconds:
//   - [App]Game (the main/logic thread) every IntervalUs (default 1000 us);
//   - with Workers = 1, one engine worker per tick, round-robin (KIDS* job workers, SynergisticDispatcherTask, other
//     [App]* threads), so the total stays at ~2 suspends per tick.
// Each sample: SuspendThread -> GetThreadContext -> copy StackBytes of its stack with ReadProcessMemory -> ResumeThread.
// Nothing that could take a user-mode lock (heap, loader) runs while the target is suspended. The analysis runs after
// ResumeThread: RIP inside Nioh3.exe is attributed to its .pdata function (fragment) start; RIP anywhere else (ntdll,
// win32u, kernelbase, a driver, Wine's unix side) is attributed to the first return address on the copied stack that
// points into Nioh3.exe's code right after a call instruction, i.e. the game function that called into the system.
// So a Sleep(0)/SwitchToThread/WaitFor* spin shows up as "[ntdll.dll] <- fn 0x7D9E90".
#pragma once
#include <cstdint>

namespace sp {

// #169553 report top 5 ([Profiler] ReportTop, default kReportTopDefault; ReportTopMs = 100): with SP = 0 a light sampler takes
// one [App]Game sample every ReportTopMs (no other thread, 1 KB stack copy, no log lines) into a ring of the last 60 s; with
// SP = 1 the full profiler feeds the same ring at the same rate. Every 5 s the top 5 functions of the ring are published as
// one line for perfsnap (player report + crash report): "600 samples / 60 s: fn 0x418F40 12.3%; [ntdll.dll]<-0x7D9E90 8.1%; ..."
// Cost (tests/sp_top_test.cpp, suspend window measured on a busy thread): see kReportTopDefault.
// -1 = auto by OS (#169704): on for native Windows, off under Wine/Proton (each SuspendThread/GetThreadContext is a
// wineserver round trip there; unmeasured on the Ally). 1 = on everywhere, 0 = off.
constexpr int kReportTopDefault = -1;
// newest published line ("" + 0 = none yet). Static buffers only: safe from the crash writer.
size_t MainTopText(char* out, size_t cap);
// tests: summed / longest SuspendThread..ResumeThread window of all samples so far, and their count
void SuspendStatsForTest(double& totalUs, double& maxUs, long long& n);

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [Profiler] SP, IntervalUs, Workers, ReportSec, TopN, StackBytes, StartDelaySec
    uintptr_t base = 0;                // Nioh3.exe image base
    int64_t (*presentQpc)() = nullptr; // #148425 [Profiler] SPHitchMs: QPC of the newest Present (osd::LastPresentQpc)
};

// [Profiler] SPHitchMs = N (0 = off): each report also prints "SPH" lines = the every-tick threads' profile over only
// the frames whose Present-to-Present interval was >= N ms (what the main thread does during hitches).
// Reads [Profiler]; with SP = 0 returns at once and does nothing. Otherwise starts the sampler thread.
void Start(const StartInfo& info);
// 1.7.36 Tour (tour.cpp): with SetExternalWindows(true) the sampler only samples between BeginWindow() and EndWindow(tag)
// and writes one report per window ("SP window <tag>" + the usual lines) instead of every ReportSec. No-ops when SP = 0.
void SetExternalWindows(bool on);
void BeginWindow();
void EndWindow(const char* tag);

}  // namespace sp
