// hitchwho.h - [Debug] HitchWho (off by default, measurement only): WHO holds a freeze up. The HITCH line comes after the freeze and
// has only totals; the STALL lines of the Reports tool start after 30 s. This one is taken while no frame comes for 250 ms: one line
// with the CPU of the busiest threads and the place where the main thread and the game's logic threads stand.
// Why: docs/stutter-ideas.md, the freezes of 11 December 2026 (graphics card idle, main thread waiting for the logic threads).
#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace hitchwho {

void Start(void (*log)(const char*, ...), const wchar_t* iniPath);
void OnFrame(int64_t qpc, DWORD tid);  // every game present; qpc 0 = start over
// the line for right now; false = nothing to say (used by the watch thread and the test)
bool Take(char* out, size_t cap, DWORD mainTid, double gapMs, int pause);

}  // namespace hitchwho
