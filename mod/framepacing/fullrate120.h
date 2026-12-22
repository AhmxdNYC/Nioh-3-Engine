// fullrate120.h - FullRate120 ([General] FullRate120, default 0, human #177828; TASK #166345, human #166343).
// One switch for every timer of the game's 120 fps "half-rate" mode, instead of one patch per timer.
//
// Cause (static, v2.02, notes/frame-counted-timers-166345.md): at the 120 fps cap the per-frame dt setup 5AD5F8 calls
// SetFrameMode 1334980 with the tier 120, which sets [[475A148]+1Dh] = 1 ("120 mode"). In that mode the frame parity
// +1Ch flips every frame and 26 game functions take a separate half-rate path: the AI step of every character with
// [[char+3B0h]+50h]+1574h == 1 runs only every 2nd frame (gate 27EC74), status records with def flag bit 51 end one frame
// later (13484C), action-event windows of those characters use a doubled window (48154C -> 2368480), action transitions
// wait for the character's parity (35CF28), and more (list in the note). Each timer inside those paths has to compensate
// for the skipped frame by itself; the ones that do not run long at 120 (AiTimer120: 6 AI cooldowns, GroupTimer120:
// group-AI counters, GH #193 Ki refill: not yet found). At 30 / 60 caps none of this runs.
//
// Fix: SetFrameMode writes the 60-tier flags (+1Dh = 0) for the 120 tier too. The frame cap, the tier fps G+614h and
// EngineFix VRR are untouched: every character then updates every frame with the game's own full-rate code path and
// 1/fps steps (the same path EngineFix's VRR floor already selects at low fps), so every half-rate timer counts real time
// by construction. Cost: half-rate characters' AI runs every frame at the 120 cap (CPU; measured in the live A/B).
// Byte-verified (whole 36-byte function) before the 1-byte write; any mismatch = not installed.
// Log: "FULLRATE120: installed ..." / "FULLRATE120: off ...".
// AI cadence (#186675, fullrate120_cadence.h): full rate makes the AI step 60/fps = 0.5 units at 120 fps, which ~15 integer
// AI counters truncate to 0 (Hino-enma stood in its spawn action, 0 attacks). Above 60 fps each AI character's AI step
// runs on every 2nd pass with whole 1/60 s units (the stock cadence of every mode); everything else stays full rate.
// Log: "FULLRATE120: AI cadence installed ..." / "... armed ..." at the first step.
#pragma once
#include <cstdint>

namespace fullrate120 {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [General] FullRate120 (default 0, human #177828)
    uintptr_t base = 0;                // Nioh3.exe image base
    bool knownBuild = false;           // v2.02 or pattern-resolved
};

// The function bytes and the patch, shared with the unit test.
constexpr uint32_t kSetFrameMode = 0x1334980;  // void SetFrameMode(mode*, int tierFps)
constexpr uint32_t kImm120 = 0x13;             // offset of the imm16 low byte of `mov word [rcx+1Dh], 1` (tier 120)
inline constexpr uint8_t kSetFrameModeBytes[36] = {
    0x83, 0xFA, 0x1E, 0x74, 0x18,                    // cmp edx,30 ; je t30
    0x83, 0xFA, 0x3C, 0x74, 0x0C,                    // cmp edx,60 ; je t60
    0x83, 0xFA, 0x78, 0x75, 0x14,                    // cmp edx,120 ; jne out
    0x66, 0xC7, 0x41, 0x1D, 0x01, 0x00, 0xC3,        // mov word [rcx+1Dh],0001h (120 mode on, 30 off) ; ret
    0x66, 0xC7, 0x41, 0x1D, 0x00, 0x00, 0xC3,        // t60: mov word [rcx+1Dh],0 ; ret
    0x66, 0xC7, 0x41, 0x1D, 0x00, 0x01, 0xC3};       // t30: mov word [rcx+1Dh],0100h ; ret (jne out lands on this ret)
// Pure: returns true and patches buf (a copy of the function) when it matches; false (buf untouched) otherwise.
inline bool Apply(uint8_t* buf) {
    for (int i = 0; i < 36; ++i)
        if (buf[i] != kSetFrameModeBytes[i]) return false;
    buf[kImm120] = 0x00;
    return true;
}

void Start(const StartInfo& info);
bool Installed();
// True while the AI cadence runs (FullRate120 on, no 120-mode flag, fps > 60): GroupTimer120 treats it as 2-frame steps.
bool AiCadenceOn();

}  // namespace fullrate120
