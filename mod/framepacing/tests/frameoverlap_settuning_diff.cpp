// frameoverlap_settuning_diff.cpp - differential driver for the frameoverlap SetTuning split (ops #160518). Not a game test.
// Build it once per tree (FOSRC = that tree's src/frameoverlap.cpp) and diff the outputs:
//   cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DFOSRC="\"C:/tree/mod/Nioh3EngineFix/src/frameoverlap.cpp\""
//      frameoverlap_settuning_diff.cpp /link kernel32.lib d3d12.lib dxgi.lib
// One xorshift stream picks key (every Tuning key FO handles, other case spellings, unknown keys), value (in / out of
// range, text, empty) and the FO state (g_ready, g_installed, g_disabled). Per call it prints the return value, the reply,
// the LIVE tuning log line and every global SetTuning can touch. Never reaches Install() (FO on while not installed is
// only drawn with g_disabled set), FO_Test 100 (self-test thread) or the FO_Test actions that restore patches / sleep
// (8, 9, 11); the FO_Test edge state ('last') carries over between calls as in the game.
#include FOSRC

#include <cstdarg>
#include <cstdio>

namespace {
uint64_t g_rs = 88172645463325252ull;
uint64_t Rnd() { g_rs ^= g_rs << 13; g_rs ^= g_rs >> 7; g_rs ^= g_rs << 17; return g_rs; }
int Ri(int lo, int hi) { return lo + (int)(Rnd() % (uint64_t)(hi - lo + 1)); }

void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    printf("  log: ");
    vprintf(fmt, a);
    printf("\n");
    va_end(a);
}
}  // namespace

int main(int argc, char** argv) {
    using namespace frameoverlap;
    const int calls = argc > 1 ? atoi(argv[1]) : 200000;
    static const char* const keys[] = {"FO_PPWait", "fo_ppwait", "FO_ReplayDelayUs", "fo_REPLAYDELAYUS", "FO", "fo", "FO_Pct",
                                       "fo_pct", "FO_Test", "FO_TEST", "FO_X", "FOO", "", "FO_Pct2", "PPWait"};
    static const char* const vals[] = {"0", "1", "2", "3", "-1", "-7", "45", "90", "91", "250", "49999", "50000", "50001",
                                       "-50000", "abc", "", "5x", " 12", "2147483647", "4", "5", "6", "7", "10", "12", "99"};
    static const int safeTest[] = {0, 1, 2, 3, 4, 5, 6, 7, 10, 12, 99, -1, -7, 45, 90, 91, 250};
    for (int i = 0; i < calls; ++i) {
        g_log = Ri(0, 9) ? Log : nullptr;
        g_ready = Ri(0, 7) != 0;
        g_installed = Ri(0, 1) != 0;
        g_disabled = Ri(0, 3) ? 0 : Ri(1, 13);
        const char* key = keys[Rnd() % (sizeof keys / sizeof *keys)];
        const char* val = vals[Rnd() % (sizeof vals / sizeof *vals)];
        const bool test = !_stricmp(key, "FO_Test"), fo = !_stricmp(key, "FO");
        if (test) {
            bool ok = false;
            for (int s : safeTest) ok |= s == atoi(val);
            if (!ok) val = "3";
        }
        if (fo && atoi(val) && !g_installed && !g_disabled.load()) g_disabled = Ri(1, 13);
        char reply[200];
        memset(reply, 0x5A, sizeof reply);
        reply[sizeof reply - 1] = 0;
        const size_t n = Ri(0, 9) ? sizeof reply : (size_t)Ri(1, 24);
        printf("call %d key '%s' val '%s' ready %d inst %d dis %d n %zu\n", i, key, val, g_ready, g_installed,
               g_disabled.load(), n);
        const bool r = SetTuning(key, val, reply, n);
        printf("  ret %d reply '%s' ppw %d rdl %d on %d pct %d tfo %d tmp %d tst %d st %d dis %d\n", r, reply,
               g_ppWaitTail.load(), g_replayDelayUs.load(), g_on.load(), g_pct.load(), g_tForceOff.load(),
               g_tMispredict.load(), g_tStall.load(), g_selftest.load(), g_disabled.load());
    }
    return 0;
}
