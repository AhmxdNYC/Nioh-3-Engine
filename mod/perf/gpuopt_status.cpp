// gpuopt_status.cpp - GpuOpt: the counters as numbers and as the one-line status text.
#include "gpuopt_internal.h"

namespace gpuopt {

void GetStats(Stats& o) {
    o.frames = (uint64_t)g_c.frames;
    o.calls = (uint64_t)g_c.calls;
    o.barriers = (uint64_t)g_c.barriers;
    o.deferred = (uint64_t)g_c.deferred;
    o.passthrough = (uint64_t)g_c.passthrough;
    o.passthroughCalls = (uint64_t)g_c.passCalls;
    o.emitCalls = (uint64_t)g_c.emitCalls;
    o.emitBarriers = (uint64_t)g_c.emitBarriers;
    o.dupUavDropped = (uint64_t)g_c.dupUav;
    o.undoPairsSeen = (uint64_t)g_c.undoSeen;
    o.undoPairsDropped = (uint64_t)g_c.undoDropped;
    o.conflictSplits = (uint64_t)g_c.conflictSplits;
    o.fullSplits = (uint64_t)g_c.fullSplits;
    o.foreignFlushes = (uint64_t)g_c.foreignFlushes;
    o.r2a = (uint64_t)g_c.r2a;
    o.r2b = (uint64_t)g_c.r2b;
    o.r1Dropped = (uint64_t)g_c.r1;
    o.keptTexture = (uint64_t)g_c.keptTex;
    o.keptUav = (uint64_t)g_c.keptUav;
    o.keptUnknown = (uint64_t)g_c.keptUnknown;
    o.keptForeign = (uint64_t)g_c.keptForeign;
    o.maxBatch = (uint32_t)g_c.maxBatch;
    for (int i = 0; i < kSlots; ++i) o.flushBySlot[i] = (uint64_t)g_c.bySlot[i];
}

// StatusLine helpers (split #162165)
// R2a / R2b / R1 drop counters and kept-barrier kinds, appended when any of them is on or non-zero
static void StatusR2(char* buf, size_t n, const Stats& s, const Stats& prev, double div, const char* unit) {
    if (g_r2a | g_r2b | g_r1 | (LONG)(s.r2a | s.r2b | s.r1Dropped | s.keptTexture | s.keptUav | s.keptUnknown | s.keptForeign)) {
        const size_t len = strlen(buf);
        _snprintf_s(buf + len, n - len, _TRUNCATE,
                    "; R2a %s %.1f/%s, R2b %s %.1f/%s, R1 %s %.1f/%s dropped; kept tex %.1f uav %.1f unknown %.1f foreign %.1f",
                    g_r2a ? "ON" : "off", (s.r2a - prev.r2a) / div, unit, g_r2b ? "ON" : "off", (s.r2b - prev.r2b) / div, unit,
                    g_r1 ? "ON" : "off", (s.r1Dropped - prev.r1Dropped) / div, unit, (s.keptTexture - prev.keptTexture) / div,
                    (s.keptUav - prev.keptUav) / div, (s.keptUnknown - prev.keptUnknown) / div,
                    (s.keptForeign - prev.keptForeign) / div);
    }
}

const char* StatusLine(char* buf, size_t n) {
    static SRWLOCK l = SRWLOCK_INIT;
    static Stats prev;
    static LARGE_INTEGER prevT;
    if (!buf || !n) return buf;
    const State st = GetState();
    if (st != State::Active && st != State::Paused) {
        _snprintf_s(buf, n, _TRUNCATE, "%s", StateName(st));
        return buf;
    }
    Stats s;
    GetStats(s);
    LARGE_INTEGER now, f;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&f);
    AcquireSRWLockExclusive(&l);
    const double secs = prevT.QuadPart ? (now.QuadPart - prevT.QuadPart) / (double)f.QuadPart : 0;
    const uint64_t fr = s.frames - prev.frames;
    const double div = fr ? (double)fr : (secs > 0 ? secs : 1);
    const char* unit = fr ? "frame" : "s";
    const double calls = (s.calls - prev.calls) / div, bars = (s.barriers - prev.barriers) / div;
    // ResourceBarrier calls that reach the driver: pass-through calls + gpuopt's batch emits
    const double out = ((s.passthroughCalls - prev.passthroughCalls) + (s.emitCalls - prev.emitCalls)) / div;
    const double drop = ((s.dupUavDropped - prev.dupUavDropped) + (s.undoPairsDropped - prev.undoPairsDropped)) / div;
    _snprintf_s(buf, n, _TRUNCATE,
                "%s: %.0f barriers/%s in %.0f calls -> %.0f calls (%+.0f %%), dropped %.1f/%s, undo pairs %.1f/%s, max "
                "batch %u",
                st == State::Active ? "on" : "off", bars, unit, calls, out, calls > 0 ? (out - calls) * 100.0 / calls : 0.0,
                drop, unit, (s.undoPairsSeen - prev.undoPairsSeen) / div, unit, s.maxBatch);
    StatusR2(buf, n, s, prev, div, unit);
    prev = s;
    prevT = now;
    ReleaseSRWLockExclusive(&l);
    return buf;
}

}  // namespace gpuopt
