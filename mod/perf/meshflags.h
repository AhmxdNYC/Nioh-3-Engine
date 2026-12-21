// meshflags.h - C419 ([Patches] C419 = 0, 1.8.72): MeshletUpdateEntryFlags 419A8 with one CAS per changed entry and no
// locked op on unchanged ones (meshflags_core.h). Same picture: the flag words end up exactly as the stock code leaves them.
// 0 = not installed, 1 = installed + on, 2 = installed + off (stock code through a relocated-prologue trampoline).
// Byte-checked: 419A8..41B95 must be the stock v2.02 bytes or the stock bytes with MA's 16 plain-load sites (FNV-1a),
// and 4A5768 stock. Log: "C419: ..." at install, "stats/s C419 ..." every 30 s.
#pragma once
#include <cstdint>

namespace meshflags {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uintptr_t base = 0;  // Nioh3.exe image base
};

void Start(const StartInfo& info);  // after the MA group was applied
volatile uint32_t* Switch();        // nullptr when not installed
void StatusLine(char* buf, unsigned n);  // "" when not installed

}  // namespace meshflags
