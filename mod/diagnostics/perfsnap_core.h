// perfsnap_core.h - pure math of the performance snapshot (perfsnap.cpp; human #97631/#97632). No Windows, no heap, no globals:
// unit-tested by tests/perfsnap_test.cpp.
//
// Summarize: the frames of the last `windowMs` (newest last) -> average fps, 1% low (fps of the mean of the slowest 1% of frame
// times, at least one frame), mean / p99 / max frame time.
// Classify: what holds the fps back, from the share of the window the graphics card worked for the game (common/gpu_busy_calc.h):
//   from 93 % "gpu", up to 87 % "cpu", between the two "unclear".
//   It is "unclear" as well when the card has time left but a frame limiter or a wait for the display takes part of the frame, and
//   when the card's time could not be read - unless the game waits for the card a quarter of the frame, which proves it ("gpu").
//   A short wait proves nothing: it used to be called "cpu", also with the card at 100 %.
//   A game fps cap (REN_FPS) that the average reaches within 5 % wins over all: "capped".
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../common/gpu_busy_calc.h"

namespace perfsnap {

struct FrameStats {
    int frames = 0;
    double spanMs = 0;              // sum of the frame times used
    double avgFps = 0, low1Fps = 0; // low1: 1000 / mean of the slowest ceil(1 %) frame times
    double avgMs = 0, p99Ms = 0, maxMs = 0;
};

// ms[0..n) chronological (newest last). Uses the newest frames until their sum reaches windowMs. scratch: n floats.
inline FrameStats Summarize(const float* ms, int n, double windowMs, float* scratch) {
    FrameStats s;
    if (!ms || n <= 0 || !scratch) return s;
    int k = 0;
    double sum = 0;
    for (int i = n - 1; i >= 0 && sum < windowMs; --i) {
        const float v = ms[i];
        if (!(v > 0.f) || v > 10000.f) continue;  // a hole or a load stall far outside a frame
        scratch[k++] = v;
        sum += v;
    }
    if (!k) return s;
    // insertion sort, descending (n <= a few thousand; no heap on the crash path)
    for (int i = 1; i < k; ++i) {
        const float v = scratch[i];
        int j = i - 1;
        while (j >= 0 && scratch[j] < v) { scratch[j + 1] = scratch[j]; --j; }
        scratch[j + 1] = v;
    }
    s.frames = k;
    s.spanMs = sum;
    s.avgMs = sum / k;
    s.avgFps = s.avgMs > 0 ? 1000.0 / s.avgMs : 0;
    s.maxMs = scratch[0];
    const int worst = (k + 99) / 100;  // ceil(1 %)
    double ws = 0;
    for (int i = 0; i < worst; ++i) ws += scratch[i];
    s.low1Fps = ws > 0 ? 1000.0 * worst / ws : 0;
    s.p99Ms = scratch[worst - 1];  // the fastest of the slowest 1 %
    return s;
}

// deltas of the mod's existing counters over the window (all per frame unless named otherwise)
struct WindowCost {
    double spanS = 0;              // wall seconds between the two samples
    double frames = 0;             // game presents in that span
    double gameThreadMs = 0;       // CPU time of the presenting thread per frame (GetThreadTimes)
    double procCores = 0;          // whole-process CPU time / wall time (cores in use)
    double gpuBusy = -1;           // share of the time the card worked for the game, 0..1 (-1 = not read)
    double gpuFenceMs = 0;         // GF: game waited on a GPU fence
    double presentWaitMs = 0;      // W6: waitable-swapchain present wait
    double dsRetryMs = 0;          // DS: retry-spin sleep
    double limiterPerFrame = 0;    // L1 limiter sleeps per frame
    bool bk = false;               // engine back-end waits known
    double bkMs[4] = {};           // ECL ring full, submit idle spin, list recycle fence wait, tok 0x95 cache upload
};

enum Bound : int { kUnknown = 0, kCpu = 1, kGpu = 2, kCapped = 3, kUnclear = 4 };
inline const char* BoundName(int b) {
    switch (b) {
        case kCpu: return "cpu";
        case kGpu: return "gpu";
        case kCapped: return "capped";
        case kUnclear: return "unclear";
        default: return "unknown";
    }
}

// fpsCap: the game's REN_FPS target (0 = unknown). why: one short reason line.
// busyName/busyPct (optional): the busiest game thread over the last 30 s, % of one core - named next to the presenting thread's
// CPU share so the two different measures are never both called "game thread busy" (#97775).
inline int Classify(const FrameStats& f, const WindowCost& w, int fpsCap, char* why, size_t cap, const char* busyName = nullptr,
                    double busyPct = -1) {
    auto say = [&](const char* fmt, double a, double b) {
        if (why && cap) snprintf(why, cap, fmt, a, b);
    };
    if (f.frames < 30 || f.spanMs < 2000 || w.frames < 1 || w.spanS < 1.0) {
        say("only %.0f frames in %.1f s (menu, loading or just started)", (double)f.frames, f.spanMs / 1000.0);
        return kUnknown;
    }
    const double waits = f.avgMs > 0 ? (w.gpuFenceMs + w.presentWaitMs) / f.avgMs : 0;
    char card[48];
    if (w.gpuBusy >= 0) snprintf(card, sizeof card, "graphics card busy %.0f%% of the time", w.gpuBusy * 100);
    else snprintf(card, sizeof card, "graphics card's busy time not read");
    auto with = [&](const char* more) { if (why && cap) snprintf(why, cap, "%s; %s", card, more); };
    auto threads = [&] {
        char t[128];
        const double pres = f.avgMs > 0 ? 100.0 * w.gameThreadMs / f.avgMs : 0;
        if (busyName && busyPct >= 0)
            snprintf(t, sizeof t, "present thread CPU %.0f%% of a frame; busiest thread %s %.0f%% of a core", pres, busyName, busyPct);
        else
            snprintf(t, sizeof t, "present thread CPU %.0f%% of a frame", pres);
        with(t);
    };
    if (fpsCap > 0 && f.avgFps >= 0.95 * fpsCap) {
        if (why && cap) snprintf(why, cap, "at the %d fps cap; %s", fpsCap, card);
        return kCapped;
    }
    char t[64];
    switch (gpubusy::Judge(w.gpuBusy)) {
        case gpubusy::Limit::Card:
            if (why && cap) snprintf(why, cap, "%s", card);
            return kGpu;
        case gpubusy::Limit::Unknown:
            snprintf(t, sizeof t, "the game waits for it %.0f%% of the frame", waits * 100);
            with(t);
            return waits >= gpubusy::kWaits ? kGpu : kUnclear;
        case gpubusy::Limit::NotCard:
            if (w.limiterPerFrame >= 0.5) { with("a frame limiter is at work"); return kUnclear; }
            if (waits >= gpubusy::kFewWaits) {
                snprintf(t, sizeof t, "waits for the display or the card %.0f%% of the frame", waits * 100);
                with(t);
                return kUnclear;
            }
            threads();
            return kCpu;
        case gpubusy::Limit::Unclear: break;
    }
    threads();
    return kUnclear;
}

// ---- per-thread CPU (human #97659, TASK #97673) ----
// One game thread over the rolling window: CPU time / wall time, in % of one core (100 = one core busy all the time).
struct ThreadUse {
    uint32_t tid = 0;
    double pct = 0;
    char name[48] = "";
};
inline double CorePct(uint64_t cpu100ns, double wallS) { return wallS > 0 ? (double)cpu100ns / 1e7 / wallS * 100.0 : 0; }
// CPU time gained between the sample `window` ticks ago (or the slot's first one) and this tick. t[]/ok[] are rings of `hist`
// entries indexed tick % hist. A tick whose GetThreadTimes failed is ok = false and never enters a delta: neither as the newest
// sample nor as the old one (a stale ring entry would be 32 ticks old and inflate the %). false = no valid pair; oldTick = old.
inline bool WindowDelta(const uint64_t* t, const bool* ok, int hist, int tick, int first, int window, int& oldTick, uint64_t& d) {
    if (!t || !ok || hist <= 0 || tick < 0 || first < 0 || window <= 0 || window >= hist) return false;
    int old = tick - window;
    if (old < first) old = first;
    if (old >= tick || !ok[tick % hist] || !ok[old % hist]) return false;
    const uint64_t a = t[old % hist], b = t[tick % hist];
    if (b < a) return false;
    oldTick = old, d = b - a;
    return true;
}
// Top k of in[0..n) by pct, descending (ties: lower tid first). Returns how many were written (<= k).
inline int RankThreads(const ThreadUse* in, int n, ThreadUse* top, int k) {
    if (!in || !top || n <= 0 || k <= 0) return 0;
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const ThreadUse& c = in[i];
        if (!(c.pct >= 0)) continue;
        int pos = m;
        while (pos > 0 && (top[pos - 1].pct < c.pct || (top[pos - 1].pct == c.pct && top[pos - 1].tid > c.tid))) --pos;
        if (pos >= k) continue;
        for (int j = (m < k ? m : k - 1); j > pos; --j) top[j] = top[j - 1];
        top[pos] = c;
        if (m < k) ++m;
    }
    return m;
}

// Bounded string builder (no heap). Overflow truncates; n never passes cap - 1.
// over = something did not fit: the text is cut, so a JSON user must not publish it.
struct Buf {
    char* b;
    size_t cap, n = 0;
    bool over = false;
    Buf(char* p, size_t c) : b(p), cap(c) { if (cap) b[0] = 0; else over = true; }
    void raw(const char* s) {
        if (!cap) return;
        while (*s && n + 1 < cap) b[n++] = *s++;
        if (*s) over = true;
        b[n] = 0;
    }
    template <typename... A>
    void f(const char* fmt, A... a) {
        if (!cap || n + 1 >= cap) { over = true; return; }
        int k = snprintf(b + n, cap - n, fmt, a...);
        if (k < 0 || (size_t)k >= cap - n) over = true;
        if (k > 0) n += (size_t)k < cap - n ? (size_t)k : cap - n - 1;
    }
    void str(const char* s, size_t maxLen = 200) {  // JSON string: quoted, escaped, ASCII only
        raw("\"");
        for (size_t i = 0; s && s[i] && i < maxLen; ++i) {
            const unsigned char c = (unsigned char)s[i];
            if (c == '"' || c == '\\') { char e[3] = {'\\', (char)c, 0}; raw(e); }
            else if (c < 0x20 || c >= 0x7F) { char e[8]; snprintf(e, sizeof e, "\\u%04x", c < 0x20 ? c : '?'); raw(c < 0x20 ? e : "?"); }
            else { char e[2] = {(char)c, 0}; raw(e); }
        }
        raw("\"");
    }
};

// ---- #98471 (human #98443/#98445): the cause of EVERY freeze (each HITCH, hitchlog.cpp) -----------------------------------
// One freeze = one game-thread present gap over [Debug] HitchLogMs. Its measures over the gap -> one cause, first rule that fits:
//   menu_or_pause      the mod menu or a game menu was open, or game time stopped (not a gameplay freeze)
//   (the engine's loading flag -> loading)
//   gpu_wait           the game thread waited on the GPU fence (GF) for half the gap or more
//   present_wait       ... on the present / display (W6) for half the gap or more
//   shader_compile     the engine created a pipeline (PSO) during the gap, at most kShaderMsPerPso of gap per PSO
//   game_thread_cpu    the game thread itself ran (CPU) 60 % of the gap or more
//   loading            reads of 2 MB or more, or the loader had work queued / inflating (game thread waited on the disk)
//   memory_paging      25000+ page faults in the gap or RAM 95 % full
//   other_threads_cpu  the process used half the logical cores (or 2) while the game thread waited
//   unexplained_wait   none of these: the game thread slept (OS, driver, another program)
enum HitchCause : int { kHMenu = 0, kHGpu, kHPresent, kHShader, kHGameCpu, kHLoading, kHMemory, kHOtherCpu, kHStall, kHCauses };
inline const char* HitchCauseName(int c) {
    static const char* const n[kHCauses] = {"menu_or_pause", "gpu_wait", "present_wait", "shader_compile", "game_thread_cpu",
                                            "loading", "memory_paging", "other_threads_cpu", "unexplained_wait"};
    return c >= 0 && c < kHCauses ? n[c] : "unexplained_wait";
}
struct HitchIn {
    int64_t qpcStart = 0, qpcEnd = 0;  // the gap (QPC); the thread sampler names the busiest threads over it
    double tS = 0;                     // seconds since the mod started
    double gapMs = 0, gtCpuMs = 0, procCores = 0;
    double rdMb = 0, wrMb = 0;
    uint64_t rdOps = 0, pf = 0;
    double gfMs = 0, w6Ms = 0, dsMs = 0;  // waits summed over the gap (-1 = not counted)
    int pso = -1;                          // engine pipeline creates in the gap (-1 = PSO journal off)
    int ldAct = -1, ldPend = -1, infl = -1;  // loader queue A+B active / pending, inflates now (-1 = not known)
    bool menu = false;
    int pause = 0;                         // menu::GamePauseReason: 1 game menu, 2 time stopped, 3 loading
    int ramLoad = -1;  // % of RAM in use
};
// GH #333 report #284: a 28.8 s gap after a level load (4 GB read, game thread busy) held 2 PSO creates and was called
// shader_compile. No PSO compile takes seconds; a gap longer than this per PSO has another main cause.
constexpr double kShaderMsPerPso = 1000.0;
inline int ClassifyHitch(const HitchIn& h, int logicalCores) {
    const double g = h.gapMs > 0 ? h.gapMs : 1;
    if (h.menu || h.pause == 1 || h.pause == 2) return kHMenu;
    if (h.pause == 3) return kHLoading;  // the engine's own loading flag (menu::GamePauseReason 3)
    if (h.gfMs >= 0.5 * g) return kHGpu;
    if (h.w6Ms >= 0.5 * g) return kHPresent;
    if (h.pso > 0 && g <= h.pso * kShaderMsPerPso) return kHShader;
    if (h.gtCpuMs >= 0.6 * g) return kHGameCpu;
    if (h.rdMb >= 2.0 || h.ldAct > 0 || h.ldPend > 0 || h.infl > 0) return kHLoading;
    if (h.pf >= 25000 || h.ramLoad >= 95) return kHMemory;
    const double half = logicalCores > 3 ? logicalCores * 0.5 : 2.0;
    if (h.procCores >= half) return kHOtherCpu;
    return kHStall;
}
// JSON as the site sees it: Python's json.dumps adds a space after every ',' and ':'. Upper bound (also counts those in strings).
inline size_t DumpsSize(const char* s, size_t n) {
    size_t k = n;
    for (size_t i = 0; i < n; ++i) k += s[i] == ',' || s[i] == ':';
    return k;
}

}  // namespace perfsnap
