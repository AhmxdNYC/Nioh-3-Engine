// gate_start_calc.h - 'Start before the boss gate' ([Rematch] GateStart, off by default): "Shrine before the boss" goes on with a warp of the player to a point
// 3 m outside the boss's trigger box, on the way from the mission's start point. He walks in (or opens the door) and the game starts the fight itself.
// Only the player is moved, by the warp Fight now uses. The point comes from the boss catalogue; `why` says why a boss has none.
// First made by Zack7214 in public v2.0.30. Test: tests/gate_start_test.cpp.
#pragma once
#include <math.h>
#include "rematch_core.h"
namespace rcore {
struct GatePoint { bool ok = false; float at[4] = {}; float fromStart = 0; const char* why = ""; };  // x y z yaw (towards the arena), metres from the start point
// The straight line from a point in the box (the arena point, else the box's centre) to the start point leaves the box; 3 m further is the place, its height on the line
// (+50: the game puts him on the ground). None when the mission starts inside, the way climbs or drops over 4 m, or it is over 60 m (walls are likely between).
inline bool GateInBox2D(const float* box, float x, float z, float margin = 0.0f) {
    const float dx = x - box[0], dz = z - box[2], a = box[3] * 0.01745329252f;
    const float lx = dx * cosf(a) - dz * sinf(a), lz = dx * sinf(a) + dz * cosf(a);
    return fabsf(lx) <= box[4] / 2 + margin && fabsf(lz) <= box[6] / 2 + margin;
}
inline GatePoint GatePointOf(const Row& r) {
    GatePoint g;
    if (!r.boxOk) { g.why = "no trigger box data"; return g; }
    if (!r.fightStart || (r.warp[0] == 0 && r.warp[2] == 0)) { g.why = "no mission start point next to this boss"; return g; }
    if (r.atFight || GateInBox2D(r.box, r.warp[0], r.warp[2])) { g.why = "the mission starts inside the boss area"; return g; }
    float in[3] = {r.box[0], r.warp[1], r.box[2]};
    if (r.arenaOk && GateInBox2D(r.box, r.arena[0], r.arena[2])) { in[0] = r.arena[0]; in[1] = r.arena[1]; in[2] = r.arena[2]; }
    const float dx = r.warp[0] - in[0], dy = r.warp[1] - in[1], dz = r.warp[2] - in[2];
    const float len = sqrtf(dx * dx + dz * dz);
    if (len < 1.0f) { g.why = "the start point is at the arena"; return g; }
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 40; ++i) {
        const float m = (lo + hi) * 0.5f;
        if (GateInBox2D(r.box, in[0] + dx * m, in[2] + dz * m)) lo = m; else hi = m;
    }
    const float u = hi + 300.0f / len;  // may pass the start point by up to 3 m when it stands right at the box edge
    const float gx = in[0] + dx * u, gz = in[2] + dz * u, gy = in[1] + dy * u + 50.0f;
    const float fx = r.warp[0] - gx, fz = r.warp[2] - gz;
    const float from = sqrtf(fx * fx + fz * fz) / 100.0f;
    if (fabsf(dy) > 400.0f) { g.why = "the way from the shrine climbs or drops too much for a safe point"; return g; }
    if (from > 60.0f) { g.why = "the gate is far from the shrine (no safe straight path)"; return g; }
    const bool startAtGate = from < 3.0f && !GateInBox2D(r.box, r.warp[0], r.warp[2], 150.0f);
    if (startAtGate) {  // the start point already stands at the gate (Rodrigo's shrine): use it, it is the game's own ground
        g.at[0] = r.warp[0]; g.at[1] = r.warp[1]; g.at[2] = r.warp[2];
    } else {
        g.at[0] = gx; g.at[1] = gy; g.at[2] = gz;
    }
    g.at[3] = atan2f(in[0] - g.at[0], in[2] - g.at[2]) * 57.2957795f;
    g.fromStart = startAtGate ? 0.0f : from;
    g.ok = true;
    g.why = "";
    return g;
}
}  // namespace rcore
