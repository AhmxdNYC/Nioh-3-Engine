// aitimer120.h - AiTimer120 ([General] AiTimer120 = 1 by default; FPS1, human #151912, notes/fps-fixed-step.md 0b).
// Boss / enemy AI cooldowns run at half speed with the in-game frame cap at 120.
//
// Cause (static, v2.02): in 120 mode ([[475A148]+1Dh], set from the cap) the per-character AI step 27EB18 asks the gate
// 27EC74 first; for a character whose AI controller C = [[char+3B0h]+50h] has [C+1574h] == 1 the gate passes only on every
// 2nd frame (phase [char+B51Ch] vs the frame parity [44B9788]). The step factor 27EC38 passed down already doubles for that
// (x * fps / 60), but six AI timers inside the step ignore it and subtract `k / GetFps()` per step:
//   2732B8: act-set recast (BA3c) at 27487D, [C+1554h]/[C+1930h]/[C+1938h] at 27463B
//   27CC04: [C+1558h] 27D057, [C+1568h] 27D0A7, [C+1DB8h] 27D0EE, [C+192Ch..] 27D5FC
// So at a true 120 fps those cooldowns last 2x as long in real time (30 / 60 caps: no gate, correct).
//
// Fix: the time since a character's last AI step is (frames between its steps) / fps. The game decides that interval
// per character, per step, at exactly two call sites in 27EB18, which both call 27EC38 right before the step runs:
//   27EB96 (gate passed): interval 2 frames when the gate took its half-rate path, else 1
//   27EC0F (step without the gate): interval 1
// Those two calls are retargeted to thunks that store the interval in a thread-local slot and jump on to 27EC38. The six
// timer sites' `call GetFps` are retargeted to a thunk that returns fps / interval, so each decrement is
// k * interval / fps = the real elapsed time of that character's step (fps = the measured fps while EngineFix VRR is
// armed). Nothing per boss: every character whose AI the game runs at half rate gets it; at 30 / 60 caps the interval is
// always 1 and every value is stock. See aitimer120_thunk.h for the code.
// All 9 call sites and the gate / 486BE0 / 27EC38 / GetFps bodies are byte-verified first (v2.02 only); any mismatch = not
// installed. Log: "AITIMER120: installed ..." at start, "AITIMER120: armed ..." at the first halved timer read.
#pragma once
#include <cstdint>

namespace aitimer120 {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [General] AiTimer120 (default 1)
    uintptr_t base = 0;                // Nioh3.exe image base
    bool knownBuild = false;           // v2.02 only
    // AiLog ([Report] AiLog, default 1, GH #256, ailog_calc.h): TG rates the log lines show (dllmain TgOnRates); may be null
    const volatile double* tgTicks = nullptr;
    const volatile double* tgRendered = nullptr;
    const volatile uint32_t* tgCap = nullptr;
    const volatile long* tgState = nullptr;
};

void Start(const StartInfo& info);
bool Installed();
// Timer reads that used the half-rate interval since start (0 when not installed or never in 120 mode).
long Halved();
// FullRate120 AI cadence (fullrate120_cadence.h, #186675): called on the AI thread right before an AI step that covers
// `frames` AI passes (1 or 2) with `whole` 1/60 s units. Sets this thread's interval slot (the six timer reads then count
// `frames` / fps) and, with AiStepReal, the step-int slot (the three truncation sites read `whole`) and the step-real slot
// (`real` = the 1/60 s units those passes covered: the approach-rate divide +273EBE uses it, GH #219). The step exit +27EC26
// clears all three. No-op when AiTimer120 is not installed.
void CadenceStep(int frames, int whole, float real);

}  // namespace aitimer120
