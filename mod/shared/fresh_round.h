// user 2026-12-22: Training [Summon] FreshRound. Training bumps Nioh3Training_FreshRoundSerial on every round reset while FreshRound is on;
// meters in other DLLs (style meter, DPS meter) poll it and start a fresh fight when it changes. No Training = always 0 = nothing happens.
#ifndef N3_FRESH_ROUND_H
#define N3_FRESH_ROUND_H
#include <windows.h>
static LONG N3FreshRoundSerial(void) {
    static LONG (*f)(void); static DWORD tried; static int once;
    const DWORD now = GetTickCount();
    if (!f && (!once || now - tried > 2000)) {
        once = 1; tried = now;
        HMODULE m = GetModuleHandleA("Nioh3Training.dll"); if (!m) m = GetModuleHandleA("Nioh3Training.asi");
        f = m ? (LONG (*)(void))(void*)GetProcAddress(m, "Nioh3Training_FreshRoundSerial") : 0;
    }
    return f ? f() : 0;
}
static int N3FreshRoundEdge(LONG* seen) { const LONG s = N3FreshRoundSerial(); if (s == *seen) return 0; *seen = s; return 1; }
#endif
