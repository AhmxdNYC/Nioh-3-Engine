// diag_site.h - EngineFix's call sites for a profiler: the Probe tool's sink (shared/abi/probe_abi.h), which Nioh3Diagnostics.dll
// sets when it is there. EngineFix never looks that DLL up and runs the same without it: every call here is then one test.
// Bind from Nioh3Mod_Init (the loader starts Diagnostics before EngineFix, so the sink is there by then), and before a question on
// another thread that may be ahead of it (ef_early.cpp). Every call finds the same sink.
#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>

#include "../n3engine/src/core_api.h"
#include "../shared/abi/probe_abi.h"

namespace diag {

inline const N3ProbeSink kNone = {N3_SVC_HDR(N3ProbeSink, N3_PROBE_SINK_VERSION)};
inline const N3ProbeSink* g_sink = &kNone;  // never null
inline const N3ProbeSink& Sink() { return *g_sink; }

// The hot call sites below test only the flag, so a sink whose flag comes without its callback is not used.
inline bool Usable(const N3ProbeSink& s) {
    return (!s.list_heads || (s.on_list_head && s.on_ecl && s.on_ecl_done)) && (!s.barriers || s.on_barrier) &&
           (!s.capture_lists || (s.capture_list_call && s.on_barrier)) && (!s.capture_queues || s.on_ecl) &&
           (!s.waits_on || s.wait_note) && (!s.wants_hooks || (s.hooks_ready && s.on_list_call));
}
inline const N3ProbeApi* Bind(const Nioh3CoreApi* core) {  // the tool, for the feed; null = not loaded
    const auto* t = static_cast<const N3ProbeApi*>(N3SvcGet(core, N3_PROBE_SVC, N3_PROBE_VERSION));
    const N3ProbeSink* s = t ? t->sink() : nullptr;
    if (s && Usable(*s)) g_sink = s;
    return t;
}
inline bool Set(volatile long* flag) { return flag && *flag != 0; }

// ---- GPU profiler, inside the command-list and queue hooks ----
inline bool WantsHooks() { return Sink().wants_hooks != 0; }
inline bool PsoMap() { return Sink().pso_map != 0; }
inline bool ListHeads() { return Set(Sink().list_heads); }
inline bool Barriers() { return Set(Sink().barriers); }
inline bool CaptureLists() { return Set(Sink().capture_lists); }
inline bool CaptureQueues() { return Set(Sink().capture_queues); }
inline bool WantsFrameStamps() {  // sink v3: PadLatency needs the TS probes
    const N3ProbeSink& s = Sink();
    return N3_SVC_HAS(&s, N3ProbeSink, frame_stamps) && s.frame_stamps != 0;
}
// true: slotValue is the profiler's thunk in front of `want`, so the slot still reaches it
inline bool SlotForwards(const void* slotValue, const void* want) {
    return Sink().slot_forwards && Sink().slot_forwards(slotValue, want) != 0;
}
inline const char* GpuStatus(char* buf, size_t n) {
    if (buf && n) buf[0] = 0;
    return Sink().gpu_status ? Sink().gpu_status(buf, n) : buf;
}

// ---- freezes and reports ----
inline bool WaitsOn() { return Set(Sink().waits_on); }
inline int64_t Now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
inline void NoteWait(int site, int64_t t0, int64_t t1) {  // N3PB_W3 ..
    if (WaitsOn()) Sink().wait_note(site, t0, t1);
}
inline bool LastFrame(float& ms, int& ageMs) {
    int32_t a = 0;
    if (!Sink().last_frame || !Sink().last_frame(&ms, &a)) return false;
    ageMs = a;
    return true;
}

// ---- benchmark runs (Tour) and live control ----
inline bool LiveControl() { return Sink().live_control != 0; }
inline int ForcedUpload() { return Sink().forced_upload; }
inline bool Tuning(const char* key, const char* val, char* reply, size_t n) {
    return Sink().tuning && Sink().tuning(key, val, reply, n) != 0;
}
inline void WindowMode(bool on) {
    if (Sink().window_mode) Sink().window_mode(on);
}
inline void WindowBegin() {
    if (Sink().window_begin) Sink().window_begin();
}
inline void WindowEnd(const char* tag) {
    if (Sink().window_end) Sink().window_end(tag);
}
inline void WindowLog(const char* tag) {  // worker thread; nullptr: drop what the GPU profiler gathered between two windows
    if (Sink().window_log) Sink().window_log(tag);
}
inline bool Vram(double* localUsed, double* localBudget, double* nonLocalUsed, double* nonLocalBudget) {
    return Sink().vram && Sink().vram(localUsed, localBudget, nonLocalUsed, nonLocalBudget) != 0;
}

}  // namespace diag
