// perfsnap_hitchjson_diff.cpp - differential driver for the perfsnap HitchJson split (ops #160518). Not a game test.
// Build it once per tree (PSSRC = that tree's src/perfsnap.cpp) and diff the outputs:
//   cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DPSSRC="\"C:/tree/mod/Nioh3EngineFix/src/perfsnap.cpp\"" perfsnap_hitchjson_diff.cpp
//      /link kernel32.lib user32.lib
// Each case fills the freeze ring, totals and threshold from one xorshift stream (records with quotes, backslashes,
// control and high bytes in the thread text, pending / done, -1 loader fields), presets the report buffer (size,
// fill, already-over) and prints the JSON HitchJson appended, the Buf state and the busy flag after it.
#include PSSRC

#include <cstdio>

namespace perfsnap {
namespace {
uint64_t g_rs = 88172645463325252ull;
bool g_forceOn = false;  // threshold never 0 (the busy case)
uint64_t Rnd() { g_rs ^= g_rs << 13; g_rs ^= g_rs >> 7; g_rs ^= g_rs << 17; return g_rs; }
int Ri(int lo, int hi) { return lo + (int)(Rnd() % (uint64_t)(hi - lo + 1)); }
double Rd(double hi) { return (double)(Rnd() % 1000000) / 1000000.0 * hi; }

void FillText(char* t, size_t cap) {
    static const char al[] = "abcXYZ019 %;\"\\\x01\x1f\x7f\xc3\xe9-";
    const int len = Ri(0, (int)cap - 1);
    for (int i = 0; i < len; ++i) t[i] = al[Rnd() % (sizeof al - 1)];
    t[len] = 0;
}

void FillCase() {
    g_hThreshMs = Ri(0, 9) ? Ri(1, 500) : 0;
    if (g_forceOn && !g_hThreshMs) g_hThreshMs = 40;
    g_hSeq = Ri(0, 6) ? Ri(0, 300) : 0;
    g_hAll = {Ri(0, 100000), Rd(1e6), Rd(5000)};
    for (int c = 0; c < kHCauses; ++c) g_hCause[c] = Ri(0, 2) ? HitchTot{Ri(1, 5000), Rd(1e5), Rd(3000)} : HitchTot{};
    for (int k = 0; k < 3; ++k) g_hOver[k] = Ri(0, 50000);
    for (HitchRec& r : g_hr) {
        HitchIn& h = r.in;
        h.tS = Rd(1e5), h.gapMs = Ri(0, 9) ? Rd(4000) : 0, h.gtCpuMs = Rd(4000), h.procCores = Rd(16);
        h.rdMb = Rd(900), h.rdOps = Rnd() % 100000, h.pf = Rnd() % 1000000, h.gfMs = Rd(3000) - 1, h.w6Ms = Rd(3000) - 1;
        h.pso = Ri(-1, 400), h.ldAct = Ri(-1, 20), h.ldPend = Ri(-1, 50), h.infl = Ri(-1, 30), h.ramLoad = Ri(-1, 100);
        if (!Ri(0, 30)) h.gapMs = 1e300;  // over-long number: the per-record buffer overflows
        r.cause = Ri(-1, kHCauses + 1), r.seq = Ri(0, 100000), r.thrDone = Ri(0, 1) != 0;
        FillText(r.thr, sizeof r.thr);
    }
}

void RunCase(int id) {
    FillCase();
    static char big[12000];
    const size_t cap = Ri(0, 4) ? (size_t)Ri(200, 12000) : (size_t)Ri(0, 300);
    Buf j(big, cap);
    const int pre = cap ? Ri(0, (int)cap) : 0;
    for (int i = 0; i < pre; ++i) {
        const char c[2] = {"ab\"\\\x02x"[Rnd() % 6], 0};
        j.raw(c);
    }
    if (!Ri(0, 20)) j.over = true;
    const size_t n0 = j.n;
    const bool crash = Ri(0, 1) != 0;
    HitchJson(j, crash);
    printf("case %d cap %zu pre %zu crash %d n %zu over %d busy %ld: %s\n", id, cap, n0, crash, j.n, j.over, (long)g_busy,
           cap ? big + (n0 < cap ? n0 : 0) : "");
}
}  // namespace
}  // namespace perfsnap

int main(int argc, char** argv) {
    const int cases = argc > 1 ? atoi(argv[1]) : 20000;
    if (argc > 2) perfsnap::g_rs ^= (uint64_t)_strtoui64(argv[2], nullptr, 10) * 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < cases; ++i) perfsnap::RunCase(i);
    // busy held by someone else: 200 tries 1 ms apart, then "busy"
    perfsnap::g_busy = 1;
    perfsnap::g_forceOn = true;
    perfsnap::RunCase(-1);
    perfsnap::g_busy = 0;
    return 0;
}
