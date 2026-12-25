// trips_ahead_calc.h - a far swap inside one world: when the player's feet are on the floor, when the cells ahead are in, and what the test
// command asks for. Pure: tests/trips_ahead_test.c. The game side is trips_ahead.h.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// ---- the floor. No native raycast is used: the player is let go under the cover and has to land. Without the ground's collision the game leaves
// him hanging at the pose, or he falls through: both are told from a landing here.
enum { AH_REST_MS = 100, AH_STAND_MS = 500, AH_FELL = 400 };  // cm below the pose = no floor there (a pose stands ~1 m above it)
enum { AH_WAIT = 0, AH_LANDED, AH_STANDS, AH_FALLS };
typedef struct { float y; uint32_t tY, tClear; } AhLand;
static inline void AhLandStart(AhLand* s) { s->y = 1e30f; s->tY = 0; s->tClear = 0; }
// poseY = where he was put, y = where he is, clear = nothing around him is missing (needed only for a pose that is on the floor already)
static inline int AhLandStep(AhLand* s, uint32_t now, float poseY, float y, int clear) {
    if (poseY - y > (float)AH_FELL) return AH_FALLS;
    if (fabsf(y - s->y) >= 1.0f) { s->y = y; s->tY = now; }
    if (fabsf(poseY - y) > 2.0f) { s->tClear = 0; return now - s->tY >= AH_REST_MS ? AH_LANDED : AH_WAIT; }
    if (!clear) { s->tClear = 0; return AH_WAIT; }
    if (!s->tClear) s->tClear = now | 1u;
    return (int32_t)(now - s->tClear) >= AH_STAND_MS ? AH_STANDS : AH_WAIT;
}

// ---- the cells ahead. in = the game has looked at the place (at least one cell asked for because of it) and nothing around it is missing for
// AH_QUIET_MS with the same number of cells. (CellStats' "loading" is no sign for that: on the DLC versions it is always every cell.)
enum { AH_QUIET_MS = 300 };
typedef struct { uint32_t cells, t; } AhIn;
static inline int AhInStep(AhIn* s, uint32_t now, int asked, uint32_t cells, int missing) {
    if (!asked || !cells || missing) { s->t = 0; return 0; }
    if (!s->t || s->cells != cells) { s->cells = cells; s->t = now | 1u; }
    return (int32_t)(now - s->t) >= AH_QUIET_MS;
}

// ---- loading ahead while a fight is on: one more cell at a time, and none while the frames take longer than they did before
enum { AH_WINDOW = 30, AH_HOLD_MS = 2000, AH_NEXT_MS = 250, AH_BUSY_MS = 5000 };  // busy: a cell's loads are not waited for longer than this
typedef struct { double base, sum, worst; int n, holds; uint32_t tHold; } AhPace;  // base: the usual frame, in ms; 0 = not known yet
static inline void AhPaceFrame(AhPace* s, uint32_t now, double ms) {
    if (ms <= 0 || ms > 250) return;  // paused, or another window was in front
    s->sum += ms; ++s->n; if (ms > s->worst) s->worst = ms;
    if (s->n < AH_WINDOW) return;
    const double avg = s->sum / s->n;
    if (s->base > 0 && (avg > s->base * 1.2 + 0.5 || (s->worst > 33 && s->worst > s->base * 3))) { s->tHold = now | 1u; ++s->holds; }
    s->base = s->base <= 0 || avg < s->base ? avg : s->base * 1.01;  // a scene that stays heavier becomes the usual one, slowly
    s->sum = s->worst = 0; s->n = 0;
}
static inline int AhPaceOk(const AhPace* s, uint32_t now) { return s->base > 0 && (!s->tHold || (int32_t)(now - s->tHold) >= AH_HOLD_MS); }

// ---- the test command: "swap <row id | mission hex | back> <off | wait | milliseconds>"
enum { AH_NOLOAD = -1, AH_UNTIL_IN = -2, AH_CUT = -3 };  // AH_CUT: it is in already (trips_run_move.h). Dark all the same: only there can be seen whether all of it is
static inline int AhParse(const char* line, char id[24], int* early) {
    char mode[16] = "", more[4] = "";
    if (sscanf(line, " swap %23s %15s %3s", id, mode, more) != 2) return 0;
    if (!strcmp(mode, "off")) *early = AH_NOLOAD;
    else if (!strcmp(mode, "wait")) *early = AH_UNTIL_IN;
    else {
        int v = 0; const char* c = mode;
        for (; *c >= '0' && *c <= '9' && v <= 60000; ++c) v = v * 10 + (*c - '0');
        if (*c || v > 60000) return 0;
        *early = v;
    }
    return 1;
}

// ---- where the two radius tests of the cell loader are (17FEEC on 2.02). at = the second call, found by kAhPat; the first is up to `room` bytes
// before it: the same function called, then the same "mov r11d, [rsp+x]; test al, al; je". Returns how far before `at`, 0 = none or more than one.
static const char kAhPat[] = "41 8B D3 48 8B CB E8 ?? ?? ?? ?? 84 C0 75 ?? 48 8D 55 ?? 48 8D 4D ?? E8 ?? ?? ?? ?? 44 8B 5C 24 ?? 84 C0 41 0F 95 C2";
// Where a cell's pieces are updated (174D94 on 2.02): f(o, job, dt, dt, where from, where from before); the same bytes in every version. Last = the call.
static const char kAhCellPat[] = "45 8A 82 F0 10 00 00 0F 28 DE 48 8B 4B 30 41 8A C0 F6 D8 0F 28 D7 48 8B D7 4D 1B C9 41 83 E1 30 49 81 C1 E0 10 00 00 4D 03 CA 41 F6 D8 4C 89 4C 24 28 48 1B C0 49 81 C2 D0 10 00 00 83 E0 30 49 03 C2 48 89 44 24 20 E8";
enum { AH_CELL_CALL = 71 };
enum { AH_SECOND = 23, AH_BACK = 0x80 };
static inline int AhFirstCall(const uint8_t* at, int room) {
    int32_t r2, r1; int found = 0;
    memcpy(&r2, at + 1, 4);
    for (int d = 14; d <= room; ++d) {
        const uint8_t* p = at - d;
        if (p[0] != 0xE8 || memcmp(p + 5, at + 5, 7) || p[12] != 0x74) continue;  // the same stack slot in both
        memcpy(&r1, p + 1, 4);
        if (r1 - d != r2) continue;
        if (found) return 0;
        found = d;
    }
    return found;
}
