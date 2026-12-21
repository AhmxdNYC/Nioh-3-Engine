// charhelp.h - CharHelpWait ([Perf] CharHelpWait, default 0; TASK #170620, note notes/sched0-wait-rank-170510.md).
// Scheduler0 (GameModeUpdateMain) waits ~0.3-0.39 ms/frame at CharacterUpdateEventJoin 90CA90 for the character phase-6
// jobs (406D10 per bucket, kicked by 31A2C0 in 399C1C), which run only ~0.08 ms on an otherwise idle s3 worker: the wait is
// start/wake delay, not work.
//
// Static RE (v2.02): 399C1C runs phase 5 and joins it in 3963A8 with JobGroupWait 3E7CC(G, 0): Scheduler0 help-runs pool
// jobs (JobHelpStep 403A0(pool = [G+8], G, &flag, mode 0) = only jobs nested at least as deep as G, the engine's own rule)
// until G is done. Phase 6 is then kicked under the same group G (bucket jobs vtable 38EE858 at depth G+2, the signal job
// vtable 3A9CD28 at depth G+1 that sets CharMgr+1448h), and joined at 90CA90 with a plain event sleep (KtglEventWait 3D7CC8).
// 39EE34 passes the same G ([ctx+8]) to 90CA90 as 399C1C used.
//
// Fix: `call 90CA90` at 39EE4B goes to a thunk -> HelpThenJoin(mgr, G): while the phase-6 event is not set (its byte +99h),
// Scheduler0 calls the same JobHelpStep with the same pool, group and mode as the phase-5 join a moment earlier, so it can
// only run the job class it already runs there; then the stock 90CA90 (unchanged: its own wait, flag reset, phase reset).
// Bounded by [Perf] CharHelpWaitUs (default 400 us) so an empty pool never spins longer than the measured wait.
// Log: "CHARHELP: installed ..." at start; once a minute while on "CHARHELP: 60 s: N joins ..." (set-by-help %, steps/join,
// help us/join, timeouts).
#pragma once
#include <cstdint>

namespace charhelp {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [Perf] CharHelpWait (default 0), CharHelpWaitUs (default 400)
    uintptr_t base = 0;                // Nioh3.exe image base
    bool knownBuild = false;
};

void Start(const StartInfo& info);
bool Installed();

}  // namespace charhelp
