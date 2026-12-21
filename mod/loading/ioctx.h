// ioctx.h - one context for the IO module Starts (M3 I-F17; io notes F17 / N9, dllmain notes D-F7 for these modules).
// readprobe, readhook, readfix, prefetch, loadstats, zinflate and bootio take this instead of four copies of
// StartInfo {log, iniPath, base, knownBuild} and their own reads of the shared keys, IsWine and QueryPerformanceFrequency.
// dllmain builds it once (ioctx_make.h: Make before the decrypt wait, where bootio needs it; ReadIni at the IO start block,
// where the modules read those keys before). Each module still reads its own keys (RCMB, PFThreads, Inflate, TSY,
// LoadGates, EP ...) through iniPath; per-caller extras stay explicit parameters (loaderCap, readsByProbe, loadStatsOn,
// the inflate timer, wcCap / logicalCpus).
#pragma once
#include <cstdint>

namespace ioctx {

// The keys two or more IO modules decide on, as (int)GetPrivateProfileIntW / (int)PatchIniInt returned them (each reader
// keeps its own compare / clamp). No iniPath: all 0 (readfix::SrMode then reads SR 0, as before).
struct Ini {
    int loadStats = 0;  // [Profiler] LoadStats: loadstats (mode, Wants), readhook (WantsReads, StartLoadStats)
    int readProbe = 0;  // [Profiler] ReadProbe: readprobe (mode), readhook (WantsReads)
    int rc = 0;         // [Patches] RC (shipped value when missing, else 2): readfix Wants + Start
    int aq = 0;         // [Patches] AQ: readfix Wants + Start
    int sr = 0;         // [Patches] SR (-1 auto when missing): readfix SrMode (readhook's SR line, Wants, Start)
    int pf = 0;         // [Patches] PF: prefetch Wants + Start
};

struct Ctx {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uintptr_t base = 0;       // Nioh3.exe image base
    bool knownBuild = false;  // game 3.00.02; other DLC2 builds: each module's gamerva::SitesOk gate (#anybuild)
    bool otherBuildRc = false;  // #330: ReadFix (RC) also on another build (its sites by Grva pattern, each hook byte-checked)
    bool wine = false;        // platform::IsWine()
    int64_t qpf = 0;          // QueryPerformanceFrequency, ticks per second
    Ini ini;
};

}  // namespace ioctx
