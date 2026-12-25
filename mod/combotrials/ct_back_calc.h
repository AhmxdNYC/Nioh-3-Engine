// ct_back_calc.h - back to the start of a try: where he stood, whether he may be put there, and what he used up (pure; tests/ct_play_test.cpp).
// Lengths are the game's units, 100 = 1 m; times game time in ms.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

// ---- a place he stood on. No way to ask the game for the floor is known, so standing proves it: for CT_FLOOR_MS his height did not change by more than
// CT_FLOOR_DY. (The top of a jump: 125 ms before and after it he is 7.7 below, with the Earth's gravity; the game's is stronger.)
#define CT_FLOOR_MS 250.0
#define CT_FLOOR_DY 6.0f
#define CT_FLOOR_OLD 1500.0   // the first move is a jump, or starts out of a run on a slope: the last such place, if it is that new ..
#define CT_FLOOR_FAR 300.0f   // .. and that near
typedef struct { float x, y, z, yaw; } CtPose;
typedef struct { float lo, hi; double since; CtPose at; double atT; int have, ok; } CtFloor;
static inline int CtPoseOk(const CtPose* p) { return isfinite(p->x) && isfinite(p->y) && isfinite(p->z) && isfinite(p->yaw); }
static inline void CtFloorStep(CtFloor* f, const CtPose* p, double now) {  // every frame
    if (!CtPoseOk(p)) { f->have = 0; return; }
    const float lo = p->y < f->lo ? p->y : f->lo, hi = p->y > f->hi ? p->y : f->hi;
    if (!f->have || hi - lo > CT_FLOOR_DY || now < f->since) { f->lo = f->hi = p->y; f->since = now; f->have = 1; return; }
    f->lo = lo; f->hi = hi;
    if (now - f->since < CT_FLOOR_MS) return;
    f->at = *p; f->atT = now; f->ok = 1;
    if (now - f->since > CT_FLOOR_MS * 2) { f->lo = f->hi = p->y; f->since = now - CT_FLOOR_MS; }  // a gentle slope must not add up
}
static inline int CtFloorHome(const CtFloor* f, const CtPose* p, double now, CtPose* home) {  // the first move is made at p: where he is put back. 0 = nowhere
    const float dx = f->at.x - p->x, dy = f->at.y - p->y, dz = f->at.z - p->z;
    if (!CtPoseOk(p) || !f->ok || now - f->atT > CT_FLOOR_OLD || dx * dx + dy * dy + dz * dz > CT_FLOOR_FAR * CT_FLOOR_FAR) return 0;
    *home = f->at; home->yaw = p->yaw;
    return 1;
}

// ---- may he be put there. A combo moves a few metres; farther means something else moved him (a fall, a grab, a warp). Higher or lower than one storey: the same.
#define CT_BACK_FAR 2000.0f
#define CT_BACK_HIGH 300.0f
enum { CTB_OK, CTB_NOHOME, CTB_ONLINE, CTB_OTHER, CTB_DEAD, CTB_RIDES, CTB_SCENE, CTB_FAR, CTB_HIGH, CTB_NOGAME, CTB_N };
static const char* const k_ct_back[CTB_N] = {"", "no firm ground was seen under the first move", "online, or it is not known", "another character", "not alive", "riding, or attached to something",
    "a load or a scene", "too far away", "too high or too low", "not possible on this game version"};
static inline int CtBackFits(const CtPose* home, const CtPose* now) {
    const float dx = home->x - now->x, dz = home->z - now->z;
    return !CtPoseOk(home) || !CtPoseOk(now) ? CTB_NOHOME : dx * dx + dz * dz > CT_BACK_FAR * CT_BACK_FAR ? CTB_FAR : fabsf(home->y - now->y) > CT_BACK_HIGH ? CTB_HIGH : CTB_OK;
}

