// meter_onoff_calc.h - "the Mods page is the source of the mods being on" (human 2026-12-19).
// Style Meter, DPS Meter and Frame Meter have no inner on/off any more: a meter whose DLL is loaded is ON. The only switch is
// [Mods] StyleMeter / DpsMeter / FrameMeter in Nioh3Engine.ini (in-game Mods page = Mod Forge, same key, same file).
// One-time migration (pure decision here, the ini I/O in meter_onoff.h): before the stamp key exists the old inner key decides this
// session; when it was off, [Mods] <Name>=0 is written so the DLL stays unloaded from the next start (nobody sees a meter appear that
// they had turned off), then the stamp is written. With the stamp set the inner key is ignored: loaded = on.
// The first decision is latched for the session (sess); a live Mods-page toggle changes the latch (MeterOnLive).
#ifndef N3_METER_ONOFF_CALC_H
#define N3_METER_ONOFF_CALC_H

typedef struct {
    int on;            // this session
    int writeModsOff;  // write [Mods] <Name>=0 (Nioh3Engine.ini): not loaded from the next start
    int writeStamp;    // write the stamp key = 1 (and the inner key = 1 for older builds)
} MeterOnPlan;

// stamp: the stamp key's value (0 = missing). innerOn: the old inner on/off (any display part on, for the frame meter).
static inline MeterOnPlan MeterOnDecide(int stamp, int innerOn) {
    MeterOnPlan p;
    if (stamp > 0) { p.on = 1; p.writeModsOff = 0; p.writeStamp = 0; return p; }
    p.on = innerOn ? 1 : 0;
    p.writeModsOff = innerOn ? 0 : 1;
    p.writeStamp = 1;
    return p;
}

// Session latch: *sess < 0 = not decided yet (the caller then runs MeterOnDecide and stores plan.on). Returns the state to use.
static inline int MeterOnLatched(const int* sess) { return *sess < 0 ? -1 : *sess; }

// Live Mods-page toggle while the DLL is loaded. want: 1 on, 0 off, -1 flip, -2 query (no change). Returns the new state.
static inline int MeterOnLive(int* sess, int want) {
    const int cur = *sess > 0 ? 1 : 0;
    if (want == -2) return cur;
    *sess = want == -1 ? !cur : want ? 1 : 0;
    return *sess;
}

#endif
