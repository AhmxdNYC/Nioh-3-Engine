// groupthink120.h - GroupTimer120 ([General] GroupTimer120 = 1 by default; FPS1 follow-up, TASK #152425, RE
// universal-optimizer fleet-v2 docs/dev/gxl-pc2-re-fps120-readers.md 1).
// Enemy group-AI timers (attack / defense / follow-up / interrupt waits of enemies that act as a group) run ~2.2x long at
// the 120 fps cap when the real fps is lower (e.g. 55).
//
// Cause (static, v2.02): the group-AI scripts keep their own timer counters and add Groupthink::
// GetNumberToBeAddedToTimerByFPS (23D8178) per tick; they compare them with durations in 60 Hz frames ([[chara+3B0h]+50h]
// +FA0h.., 0xB4 = 3 s). The native returns 2 in 30 fps mode and 1 otherwise and never reads the real fps (G+614, which
// EngineFix VRR keeps at the measured fps), so the timers follow the frame count, not the time: in 120 mode the script ticks in
// the half-rate AI step, 1 count per 2 frames, which is 60 counts/s only at a true 120 fps (27.5/s at 55 fps).
//
// Fix: the native's `call 20E8F8` (Is30FpsMode) at 23D81A3 goes to a thunk that returns al = 0 and ecx = the real-time value
// (groupthink120_calc.h: 60 * frames / fps per tick with carry, one carry per frame parity in 120 mode). With VRR off it is
// the stock 2/1/1. Nothing per enemy. Bytes 23D819E..23D81B0 and the 20E8F8 body are checked first (v2.02 only).
// Log: "GROUPTHINK120: installed ..." at start; then once a minute while the native runs, "GROUPTHINK120: 60 s: N calls ..."
// with the calls per second and per game tick (the 60-vs-120 cap A/B: about half the calls per tick at 120 = gated tick).
#pragma once
#include <cstdint>

namespace groupthink120 {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [General] GroupTimer120 (default 1)
    uintptr_t base = 0;                // Nioh3.exe image base
    bool knownBuild = false;           // v2.02 only
};

void Start(const StartInfo& info);
bool Installed();
long Calls();  // native calls since start

}  // namespace groupthink120
