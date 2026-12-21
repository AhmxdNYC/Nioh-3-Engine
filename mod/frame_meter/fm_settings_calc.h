// fm_settings_calc.h - the Frame Meter's own settings: ids, ini keys, defaults, ranges, and the one-time move out of Training's
// [Practice] (pure; tests: framemeter/tests/fm_settings_test.c). The Frame Meter keeps them in its own file, Mods\FrameMeter\
// Nioh3FrameMeter.ini [FrameMeter] (user rules 2 / 3: its settings are its own, not Training's).
// Ids keep the numbers they had as Training PracticeStat ids (EngineFix's Frame meter rows and Boss Rematch's Negative Ki row call
// Nioh3FrameMeter_SettingGet / SettingSet with them; append-only), so the enum names stay PS_* for the meter code.
// Key names, defaults and ranges are the ones [Practice] had (practice/practice_stats.h kPstSpec, practice_keys.h).
#ifndef N3_FM_SETTINGS_CALC_H
#define N3_FM_SETTINGS_CALC_H
#include <string.h>

enum {
    PS_FRAME_METER = 7,  // the master: [Mods] FrameMeter decides (session latch); kept in the file only as the migration stamp's inner key
    PS_PLAYER_METER = 10, PS_NEG_KI_METER = 17, PS_FRAME_LEGEND = 18, PS_FRAME_READOUT = 19, PS_FRAME_KI = 20, PS_KI_WINDOW = 21,
    PS_FRAME_IFR = 22, PS_FRAME_PROW = 23, PS_KEY_STARTUP = 24, PS_KEY_ACTIVE = 25, PS_KEY_RECOVERY = 26, PS_KEY_UNBLOCK = 27,
    PS_KEY_GRAB = 28, PS_KEY_OTHER = 29, PS_KEY_TIMING = 30, PS_KEY_KI = 31, PS_KEY_IFR = 32, PS_FRAME_STYLE = 33, PS_FRAME_SIZE = 34,
    PS_FRAME_SCALE = 38, PS_FRAME_X = 39, PS_FRAME_Y = 40,
    FMS_N = 43  // array size (ids not listed above are not Frame Meter settings: Get/Set answer -1)
};
typedef struct { int v[FMS_N]; } PstCfg;  // the meter code reads g_pst.v[PS_*]

typedef struct { int id; const char* key; int def, lo, hi, toggle; } FmsSpec;
static const FmsSpec kFmsSpec[] = {
    {PS_FRAME_METER, "FrameMeter", 0, 0, 1, 1},
    {PS_PLAYER_METER, "PlayerFrameMeter", 0, 0, 1, 1},
    {PS_NEG_KI_METER, "NegKiMeter", 0, 0, 1, 1},
    {PS_FRAME_LEGEND, "FrameMeterLegend", 1, 0, 1, 1},
    {PS_FRAME_READOUT, "FrameMeterReadout", 1, 0, 1, 1},
    {PS_FRAME_KI, "FrameMeterKi", 1, 0, 1, 1},
    {PS_KI_WINDOW, "KiWindow", 0, 0, 1, 1},
    {PS_FRAME_IFR, "FrameMeterIFrames", 1, 0, 1, 1},
    {PS_FRAME_PROW, "FrameMeterPlayerRow", 1, 0, 1, 1},
    {PS_KEY_STARTUP, "FrameMeterKeyStartup", 1, 0, 1, 1},
    {PS_KEY_ACTIVE, "FrameMeterKeyActive", 1, 0, 1, 1},
    {PS_KEY_RECOVERY, "FrameMeterKeyRecovery", 1, 0, 1, 1},
    {PS_KEY_UNBLOCK, "FrameMeterKeyUnblockable", 1, 0, 1, 1},
    {PS_KEY_GRAB, "FrameMeterKeyGrab", 1, 0, 1, 1},
    {PS_KEY_OTHER, "FrameMeterKeyOther", 1, 0, 1, 1},
    {PS_KEY_TIMING, "FrameMeterKeyTiming", 1, 0, 1, 1},
    {PS_KEY_KI, "FrameMeterKeyKi", 1, 0, 1, 1},
    {PS_KEY_IFR, "FrameMeterKeyIFrames", 1, 0, 1, 1},
    {PS_FRAME_STYLE, "FrameMeterStyle", 0, 0, 1, 1},
    {PS_FRAME_SIZE, "FrameMeterRingSize", 0, 0, 2, 0},
    {PS_FRAME_SCALE, "FrameMeterScale", 100, 50, 150, 0},
    {PS_FRAME_X, "FrameMeterX", -1, -1, 100, 0},
    {PS_FRAME_Y, "FrameMeterY", -1, -1, 90, 0},
};
#define FMS_KEYS ((int)(sizeof kFmsSpec / sizeof kFmsSpec[0]))
static inline const FmsSpec* FmsSpecOf(int id) { for (int i = 0; i < FMS_KEYS; ++i) if (kFmsSpec[i].id == id) return &kFmsSpec[i]; return 0; }
static inline int FmsIsKey(int id) { return FmsSpecOf(id) != 0; }
static inline int FmsClamp(int id, int v) { const FmsSpec* s = FmsSpecOf(id); if (!s) return v; return v < s->lo ? s->lo : v > s->hi ? s->hi : v; }
static inline void FmsDefaults(PstCfg* c) { memset(c, 0, sizeof *c); for (int i = 0; i < FMS_KEYS; ++i) c->v[kFmsSpec[i].id] = kFmsSpec[i].def; }
// One Set: the new value (toggle with value < 0 flips). The master hides the whole meter (human #45946): FrameMeter also sets
// PlayerFrameMeter and the I-FR lane, and off turns KiWindow off. touched[] gets the ids changed (-1 = unused); returns the value.
static inline int FmsApply(PstCfg* c, int id, int value, int touched[4]) {
    touched[0] = id; touched[1] = touched[2] = touched[3] = -1;
    const FmsSpec* s = FmsSpecOf(id);
    if (!s) return -1;
    if (s->toggle && value < 0) value = !c->v[id];
    const int v = c->v[id] = FmsClamp(id, value);
    if (id == PS_FRAME_METER) {
        c->v[PS_PLAYER_METER] = v; c->v[PS_FRAME_IFR] = v; touched[1] = PS_PLAYER_METER; touched[2] = PS_FRAME_IFR;
        if (!v) { c->v[PS_KI_WINDOW] = 0; touched[3] = PS_KI_WINDOW; }
    }
    return v;
}

// ---- one-time move from Nioh3Training.ini to Nioh3FrameMeter.ini ----
// Every key the Frame Meter read from Training's file: [Practice] settings (incl. the loaded-is-on stamp FrameMeterOnFromModsV, which
// becomes [FrameMeter] OnFromModsV) and its [Debug] switches. A key missing in the old file is not written (the default stays).
typedef struct { const char* oldSec; const char* oldKey; const char* newSec; const char* newKey; } FmsMove;
static const FmsMove kFmsMove[] = {
    {"Practice", "FrameMeter", "FrameMeter", "FrameMeter"},
    {"Practice", "PlayerFrameMeter", "FrameMeter", "PlayerFrameMeter"},
    {"Practice", "NegKiMeter", "FrameMeter", "NegKiMeter"},
    {"Practice", "FrameMeterLegend", "FrameMeter", "FrameMeterLegend"},
    {"Practice", "FrameMeterReadout", "FrameMeter", "FrameMeterReadout"},
    {"Practice", "FrameMeterKi", "FrameMeter", "FrameMeterKi"},
    {"Practice", "KiWindow", "FrameMeter", "KiWindow"},
    {"Practice", "FrameMeterIFrames", "FrameMeter", "FrameMeterIFrames"},
    {"Practice", "FrameMeterPlayerRow", "FrameMeter", "FrameMeterPlayerRow"},
    {"Practice", "FrameMeterKeyStartup", "FrameMeter", "FrameMeterKeyStartup"},
    {"Practice", "FrameMeterKeyActive", "FrameMeter", "FrameMeterKeyActive"},
    {"Practice", "FrameMeterKeyRecovery", "FrameMeter", "FrameMeterKeyRecovery"},
    {"Practice", "FrameMeterKeyUnblockable", "FrameMeter", "FrameMeterKeyUnblockable"},
    {"Practice", "FrameMeterKeyGrab", "FrameMeter", "FrameMeterKeyGrab"},
    {"Practice", "FrameMeterKeyOther", "FrameMeter", "FrameMeterKeyOther"},
    {"Practice", "FrameMeterKeyTiming", "FrameMeter", "FrameMeterKeyTiming"},
    {"Practice", "FrameMeterKeyKi", "FrameMeter", "FrameMeterKeyKi"},
    {"Practice", "FrameMeterKeyIFrames", "FrameMeter", "FrameMeterKeyIFrames"},
    {"Practice", "FrameMeterStyle", "FrameMeter", "FrameMeterStyle"},
    {"Practice", "FrameMeterRingSize", "FrameMeter", "FrameMeterRingSize"},
    {"Practice", "FrameMeterScale", "FrameMeter", "FrameMeterScale"},
    {"Practice", "FrameMeterX", "FrameMeter", "FrameMeterX"},
    {"Practice", "FrameMeterY", "FrameMeter", "FrameMeterY"},
    {"Practice", "KiWindowPerfectOnly", "FrameMeter", "KiWindowPerfectOnly"},
    {"Practice", "NegKiMeterY", "FrameMeter", "NegKiMeterY"},
    {"Practice", "NegKiMeterW", "FrameMeter", "NegKiMeterW"},
    {"Practice", "FrameMeterOnFromModsV", "FrameMeter", "OnFromModsV"},
    {"Debug", "FrameProbe", "Debug", "FrameProbe"},
    {"Debug", "IFrameProbe", "Debug", "IFrameProbe"},
    {"Debug", "IFrameBytes", "Debug", "IFrameBytes"},
    {"Debug", "KiPressProbe", "Debug", "KiPressProbe"},
    {"Debug", "FrameMeterUnfocused", "Debug", "FrameMeterUnfocused"},
    {"Debug", "FrameMeterDrawCost", "Debug", "FrameMeterDrawCost"},
};
#define FMS_MOVES ((int)(sizeof kFmsMove / sizeof kFmsMove[0]))
#define FMS_STAMP_SEC "FrameMeter"
#define FMS_STAMP_KEY "MovedFromTrainingV"  // 1 = the move ran (never again, even when the user deletes keys later)
// stamp: the new file's stamp value. present[i] / val[i]: kFmsMove[i] in the old file. write[i] = 1: write val[i] to the new key.
// ---- the Frame Meter page's steps (fm_pages.h; were EngineFix's Frame Meter rows + Training's PstStep for these ids) ----
// dir: -1 Left, +1 Right, 0 A / Enter. Returns the value to set.
static inline int FmsStep(int id, int v, int dir) {
    if (id == PS_FRAME_STYLE) return dir > 0 ? 1 : dir < 0 ? 0 : !v;
    if (id == PS_FRAME_SIZE) { if (!dir) return (FmsClamp(id, v) + 1) % 3; return FmsClamp(id, v + (dir > 0 ? 1 : -1)); }
    if (id == PS_FRAME_X || id == PS_FRAME_Y) {  // human #156704: 5 % steps; A = back to automatic; leaving automatic starts near the automatic spot
        if (!dir) return -1;
        if (v < 0) return id == PS_FRAME_X ? (dir > 0 ? 55 : 45) : (dir > 0 ? 70 : 60);
        { const int nv = v + (dir > 0 ? 5 : -5); return FmsClamp(id, nv < 0 ? 0 : nv); }  // Left stops at 0 % (A goes back to Auto)
    }
    if (id == PS_FRAME_SCALE) {  // whole meter size in %, 50..150 in 10 % steps; A = back to 100
        static const int sc[] = {50, 60, 70, 80, 90, 100, 110, 120, 130, 140, 150};
        const int n = (int)(sizeof sc / sizeof sc[0]);
        v = FmsClamp(id, v);
        if (!dir) return 100;
        if (dir > 0) { for (int i = 0; i < n; ++i) if (sc[i] > v) return sc[i]; return sc[n - 1]; }
        for (int i = n - 1; i >= 0; --i) if (sc[i] < v) return sc[i];
        return sc[0];
    }
    return !v;  // the on / off rows: A / Left / Right flip
}
// 'All frame rows' / 'All key indicators': 1 all on, 0 all off, 2 mixed.
static const int kFmsRowSet[] = {PS_PLAYER_METER, PS_FRAME_PROW, PS_FRAME_IFR};  // not the boss meter (= the Mods page switch)
static const int kFmsKeySet[] = {PS_FRAME_LEGEND, PS_KEY_STARTUP, PS_KEY_ACTIVE, PS_KEY_RECOVERY, PS_KEY_UNBLOCK, PS_KEY_GRAB, PS_KEY_OTHER,
                                 PS_KEY_TIMING, PS_KEY_KI, PS_KEY_IFR};
static inline int FmsMasterState(const PstCfg* c, int keys) {
    const int* set = keys ? kFmsKeySet : kFmsRowSet;
    const int n = keys ? (int)(sizeof kFmsKeySet / sizeof *kFmsKeySet) : (int)(sizeof kFmsRowSet / sizeof *kFmsRowSet);
    int on = 0, off = 0;
    for (int i = 0; i < n; ++i) { if (c->v[set[i]]) ++on; else ++off; }
    return !off ? 1 : !on ? 0 : 2;
}
// The master's new value: Right all on, Left all off, A flips (mixed -> on).
static inline int FmsMasterWant(int state, int dir) { return dir > 0 ? 1 : dir < 0 ? 0 : state == 1 ? 0 : 1; }
// Returns 1 when the move runs now (the caller then writes the stamp too), 0 when it already ran.
static inline int FmsMovePlan(int stamp, const int* present, int* write) {
    if (stamp > 0) { for (int i = 0; i < FMS_MOVES; ++i) write[i] = 0; return 0; }
    for (int i = 0; i < FMS_MOVES; ++i) write[i] = present[i] ? 1 : 0;
    return 1;
}
#endif
