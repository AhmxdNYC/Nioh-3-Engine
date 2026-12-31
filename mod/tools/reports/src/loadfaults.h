// loadfaults.h - modules that faulted while they were loaded (load_fault of shared/abi/reports_abi.h). The game goes on without them,
// so this is no crash: the loader hands the fault over and does not wait; a thread of ours writes the file later, and the player's own
// report lists them. Keep(): any thread, no lock, no allocation. Test: tests/reports_dll_test.cpp.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include "../../../shared/abi/reports_abi.h"

namespace loadfaults {

constexpr int kKeep = 8, kFrames = 32;
struct Fault {
    volatile LONG state;  // 0 free, 1 being filled, 2 to be written, 3 written
    char module[64];
    int phase;
    DWORD code, tid, tick;
    bool haveRecord, haveContext;
    EXCEPTION_RECORD er;
    CONTEXT ctx;
    DWORD64 frames[kFrames];
    int nFrames;
};
inline Fault g_fault[kKeep];
inline HANDLE g_event = nullptr;

// unwind(context, frames, cap): only for a fault inside Init, whose stack is still there. DllMain's is gone when the loader calls.
template <class Unwind>
bool Keep(const N3ReportFault* f, Unwind&& unwind) {
    if (!f || f->size < sizeof(N3ReportFault) || !f->module) return false;
    for (Fault& d : g_fault) {
        if (InterlockedCompareExchange(&d.state, 1, 0) != 0) continue;
        snprintf(d.module, sizeof d.module, "%s", f->module);
        d.phase = f->phase;
        d.code = f->code;
        d.tid = GetCurrentThreadId();
        d.tick = GetTickCount();
        d.haveRecord = f->record != nullptr;
        d.haveContext = f->context != nullptr;
        if (f->record) {
            d.er = *static_cast<const EXCEPTION_RECORD*>(f->record);
            d.er.ExceptionRecord = nullptr;
        }
        d.nFrames = 0;
        if (f->context) {
            d.ctx = *static_cast<const CONTEXT*>(f->context);
            if (f->phase == N3RP_PHASE_INIT) d.nFrames = unwind(d.ctx, d.frames, kFrames);
            else { d.frames[0] = d.ctx.Rip; d.nFrames = 1; }
        }
        InterlockedExchange(&d.state, 2);
        if (g_event) SetEvent(g_event);
        return true;
    }
    return false;
}
inline const char* PhaseName(int phase) { return phase == N3RP_PHASE_DLLMAIN ? "DllMain" : phase == N3RP_PHASE_INIT ? "Init" : "its start"; }

}  // namespace loadfaults
