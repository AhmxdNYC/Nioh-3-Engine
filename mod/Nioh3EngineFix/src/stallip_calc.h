// stallip_calc.h - #292: where the busiest thread spins during a STALL. Pure logic (no Windows calls); tests/stallip_test.cpp
// runs it, heartbeat.cpp feeds it.
//
// Report #292: KIDSTaskScheduler0 sat at ~100% of a core for 169 s+ while no frame came; the STALL lines (GH #291) named the
// thread but not WHERE it spun. Each STALL round now samples that thread's instruction pointer kSamples times (SuspendThread
// + GetThreadContext + a copy of the top of its stack, then ResumeThread - only kernel calls in between, a few microseconds)
// and logs one more line:
//   STALL: #n spin KIDSTaskScheduler0(4242) 99%: Nioh3+1A2B3C (fn +1A2B00) x4, ntdll+9D0E4 <- Nioh3+55AA x1
// Same place every sample = a tight spin there; scattered = a busy loop over many functions.
// Which thread: the busiest tracked thread at kMinPct+ of a core, never the heartbeat thread itself nor one of the mod's own
// threads (a name starting with "Nioh3") - only game / engine / driver threads, which hold no lock the heartbeat needs.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "stall_calc.h"

namespace stallip {

constexpr int kSamples = 5;        // per STALL round
constexpr int kGapMs = 20;         // between samples
constexpr float kMinPct = 50.0f;   // % of one core: below this nothing is spinning
constexpr size_t kStackCopy = 512; // bytes of the stack read while suspended (return-address scan)

// the thread to sample: busiest at kMinPct+, not selfTid, not one of the mod's own threads; -1 = none
inline int PickTarget(const stall::Thr* t, int n, unsigned long selfTid) {
    int best = -1;
    for (int i = 0; i < n; ++i) {
        if (t[i].tid == 0 || t[i].tid == selfTid || t[i].pct < kMinPct) continue;
        if (strncmp(t[i].name, "Nioh3", 5) == 0) continue;  // Nioh3EngineFix heartbeat / the mods' own workers
        if (best < 0 || t[i].pct > t[best].pct) best = i;
    }
    return best;
}

// b = the 6 bytes before a candidate return address v (b[5] = byte at v-1): true when they end in a call instruction
// (E8 rel32; FF /2 forms: FF 15 disp32, FF D0..D7 / 41 FF D0..D7, FF 50..57 disp8, FF 90..97 disp32)
inline bool EndsInCall(const uint8_t b[6]) {
    if (b[1] == 0xE8) return true;                                  // call rel32 (5 bytes)
    if (b[0] == 0xFF && b[1] == 0x15) return true;                  // call [rip+disp32] (6 bytes)
    if (b[4] == 0xFF && (b[5] & 0xF8) == 0xD0) return true;          // call reg (2 bytes)
    if (b[3] == 0xFF && (b[4] & 0xF8) == 0x50) return true;          // call [reg+disp8] (3 bytes)
    if (b[0] == 0xFF && (b[1] & 0xF8) == 0x90) return true;          // call [reg+disp32] (6 bytes)
    return false;
}

// one resolved sample
struct Hit {
    char mod[24] = {};       // module base name without ".exe"/".dll" ("Nioh3", "ntdll"); "?" = not in a module
    uint32_t off = 0;        // ip - module base
    uint32_t fn = 0;         // function start RVA (.pdata) when known, else 0
    uint32_t caller = 0;     // first Nioh3 return address on the stack (RVA) when the ip is outside Nioh3, else 0
};

// "Nioh3.exe" / "C:\x\ntdll.dll" -> "Nioh3" / "ntdll" (cap incl. NUL)
inline void BaseName(const char* path, char* out, size_t cap) {
    if (!out || !cap) return;
    const char* b = path ? path : "?";
    for (const char* p = b; *p; ++p)
        if (*p == '\\' || *p == '/') b = p + 1;
    size_t n = strlen(b);
    const char* dot = strrchr(b, '.');
    if (dot && (!strcmp(dot, ".exe") || !strcmp(dot, ".dll") || !strcmp(dot, ".EXE") || !strcmp(dot, ".DLL"))) n = (size_t)(dot - b);
    if (n >= cap) n = cap - 1;
    memcpy(out, b, n);
    out[n] = 0;
    if (!out[0]) snprintf(out, cap, "?");
}

// "Nioh3+1A2B3C (fn +1A2B00)" / "ntdll+9D0E4 <- Nioh3+55AA" / "?+0"
inline int Label(const Hit& h, char* out, size_t cap) {
    if (!out || !cap) return 0;
    int k = snprintf(out, cap, "%s+%X", h.mod[0] ? h.mod : "?", (unsigned)h.off);
    if (k > 0 && (size_t)k < cap && h.fn && h.fn != h.off) k += snprintf(out + k, cap - (size_t)k, " (fn +%X)", (unsigned)h.fn);
    if (k > 0 && (size_t)k < cap && h.caller) k += snprintf(out + k, cap - (size_t)k, " <- Nioh3+%X", (unsigned)h.caller);
    return k;
}

// The STALL line body: "spin NAME(tid) 99%: label xN, label xM, ... (k/n samples)" - identical labels grouped, most
// frequent first; failed samples counted. Stays under cap (the report keeps 300 chars per key line).
inline int Line(char* out, size_t cap, const stall::Thr& t, const Hit* hits, int nHits, int nTried) {
    if (!out || !cap) return 0;
    char lab[kSamples * 2][96];
    int cnt[kSamples * 2] = {};
    int nl = 0;
    for (int i = 0; i < nHits && i < kSamples * 2; ++i) {
        char l[96];
        Label(hits[i], l, sizeof l);
        int j = 0;
        while (j < nl && strcmp(lab[j], l) != 0) ++j;
        if (j == nl) {
            memcpy(lab[nl], l, sizeof l);
            ++nl;
        }
        ++cnt[j];
    }
    int k = snprintf(out, cap, "spin %s(%lu) %.0f%%:", t.name[0] ? t.name : "?", t.tid, t.pct);
    bool any = false;
    for (int shown = 0; shown < nl; ++shown) {
        int best = -1;
        for (int j = 0; j < nl; ++j)
            if (cnt[j] && (best < 0 || cnt[j] > cnt[best])) best = j;
        if (best < 0 || k < 0 || (size_t)k >= cap) break;
        char one[120];
        const int m = snprintf(one, sizeof one, "%s %s x%d", any ? "," : "", lab[best], cnt[best]);
        if (m < 0 || (size_t)(k + m) + 24 >= cap) break;  // keep room for the sample count
        memcpy(out + k, one, (size_t)m + 1);
        k += m;
        cnt[best] = 0;
        any = true;
    }
    if (!any && k > 0 && (size_t)k < cap) k += snprintf(out + k, cap - (size_t)k, " no sample");
    if (k > 0 && (size_t)k < cap && nTried != nHits)
        k += snprintf(out + k, cap - (size_t)k, " (%d/%d samples)", nHits, nTried);
    return k;
}

}  // namespace stallip
