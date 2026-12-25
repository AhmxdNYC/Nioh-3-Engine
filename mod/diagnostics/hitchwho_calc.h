// hitchwho_calc.h - [Debug] HitchWho: which threads the line names and how it is put together. No Windows calls (tests/hitchwho_test.cpp).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace hitchwho {

constexpr int kMaxThreads = 1024;  // the game has over 160; the capture of 1.8.80 stopped there and never showed the logic threads
constexpr int kMaxShown = 12;
constexpr int kOthers = 3;         // busiest threads besides the named ones
constexpr int kFrames = 5;
constexpr int kLinesMax = 60;      // per game start

struct Thr {
    unsigned long tid = 0;
    double cpuMs = 0;      // over the short window
    char name[40] = {};
    char stack[150] = {};  // filled for the shown ones
};

// the game's logic runs on these; the main thread waits for their packet (docs/subsystems/main-loop.md)
inline bool IsLogic(const char* name) { return !strncmp(name, "KIDSTaskScheduler", 17); }

// one line per freeze, once the last frame is old enough. last = 0: no frame yet, or the present hook was told to start over
inline bool Due(int64_t now, int64_t last, int64_t handled, int64_t minTicks, int lines) {
    return last && last != handled && now - last >= minTicks && lines < kLinesMax;
}

// the main thread, the logic threads, then the busiest others that used any CPU. Returns how many indices are in pick.
inline int Pick(const Thr* t, int n, unsigned long mainTid, int* pick) {
    int k = 0;
    for (int i = 0; i < n; ++i)
        if (t[i].tid == mainTid) pick[k++] = i;
    for (int i = 0; i < n && k < kMaxShown - kOthers; ++i)
        if (t[i].tid != mainTid && IsLogic(t[i].name)) pick[k++] = i;
    for (int o = 0; o < kOthers; ++o) {
        int best = -1;
        for (int i = 0; i < n; ++i) {
            bool have = false;
            for (int j = 0; j < k; ++j) have |= pick[j] == i;
            if (!have && t[i].cpuMs > 0 && (best < 0 || t[i].cpuMs > t[best].cpuMs)) best = i;
        }
        if (best < 0) break;
        pick[k++] = best;
    }
    return k;
}

// b = the 7 bytes before a candidate return address: do they end in a call instruction?
inline bool EndsInCall(const uint8_t b[7]) {
    return b[2] == 0xE8 || (b[1] == 0xFF && (b[2] & 0x38) == 0x10) || (b[5] == 0xFF && (b[6] & 0xF8) == 0xD0) ||
           (b[4] == 0xFF && (b[5] & 0xF8) == 0x50) || (b[0] == 0xFF && (b[1] & 0xF8) == 0x90);
}

// threads with the same stack share one entry; an entry that no longer fits is left out whole
inline int Line(char* out, size_t cap, const Thr* t, int n, const int* pick, int k, double gapMs, double windowMs, int pause) {
    int w = snprintf(out, cap, "HITCHWHO %.0f ms without a frame so far | pause %d | %d threads, cpu over %.0f ms", gapMs, pause, n, windowMs);
    if (w < 0 || (size_t)w >= cap) return 0;
    bool done[kMaxShown] = {};
    int shown = 0;
    for (int a = 0; a < k; ++a) {
        if (done[a]) continue;
        const Thr& x = t[pick[a]];
        double cpu = x.cpuMs;
        int same = 1;
        for (int b = a + 1; b < k; ++b)
            if (!done[b] && x.stack[0] && !strcmp(t[pick[b]].stack, x.stack) && IsLogic(t[pick[b]].name) == IsLogic(x.name))
                done[b] = true, ++same, cpu += t[pick[b]].cpuMs;
        char e[260], more[16] = "";
        if (same > 1) snprintf(more, sizeof more, " and %d more", same - 1);
        const int m = snprintf(e, sizeof e, " | %s (%lu)%s %.0f ms: %s", x.name[0] ? x.name : "?", x.tid, more, cpu, x.stack[0] ? x.stack : "not read");
        if (m < 0 || (size_t)(w + m) >= cap) continue;
        memcpy(out + w, e, (size_t)m + 1);
        w += m;
        ++shown;
    }
    return shown;
}

}  // namespace hitchwho
