// dg_sink.h - what Diagnostics hands to the shared tools (dg_sink.cpp): the profiler callbacks (Probe tool) and the Present tool's
// observers and call trace. Set in Nioh3Mod_Init, so the module that owns the hooks knows early which ones are wanted.
#pragma once
#include <cstddef>
#include <cstdint>

namespace dg {

void Connect(const wchar_t* ini, volatile long* gate);  // gate: Core's [Mods] Diagnostics switch
void FramesResume();  // Diagnostics was switched off or on: the time without frames is no frame time and no freeze
void SnapReady();                                       // perfsnap::Start is done: reports may carry its section
// A "Tuning.<key>" value of live control that Diagnostics owns: true = ours (the sink's `tuning`).
bool OwnTuning(const char* key, const char* value, char* reply, size_t n);
int64_t LastPresent();                                  // QPC of the newest Present (0 = none yet)

}  // namespace dg
