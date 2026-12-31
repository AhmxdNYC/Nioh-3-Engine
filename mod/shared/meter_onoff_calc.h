// meter_onoff_calc.h - "the Mods page is the source of the mods being on" (human 2026-12-19).
// Style Meter, DPS Meter and Frame Meter have no inner on/off any more: a meter whose DLL is loaded is ON. The only switch is
// [Mods] StyleMeter / DpsMeter / FrameMeter in Nioh3Engine.ini (in-game Mods page = Mod Forge, same key, same file).
// No ini key is read or written for it: a fresh install that turns a meter on in Mod Forge gets it on at the first start.
// The first decision is latched for the session (sess); a live Mods-page toggle changes the latch (MeterOnLive).
#ifndef N3_METER_ONOFF_CALC_H
#define N3_METER_ONOFF_CALC_H

// Session latch: *sess < 0 = not decided yet, then loaded = on. Later calls keep the latched / live-toggled state.
static inline int MeterOnLoad(int* sess) { if (*sess < 0) *sess = 1; return *sess > 0 ? 1 : 0; }

// Live Mods-page toggle while the DLL is loaded. want: 1 on, 0 off, -1 flip, -2 query (no change). Returns the new state.
static inline int MeterOnLive(int* sess, int want) {
    const int cur = *sess > 0 ? 1 : 0;
    if (want == -2) return cur;
    *sess = want == -1 ? !cur : want ? 1 : 0;
    return *sess;
}

#endif
