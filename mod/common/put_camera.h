// put_camera.h - a long move of the player and his camera. One copy: Trips (every move of it), Training (field teleport, mission entry).
// The game's own way of putting the player somewhere (564655) builds a new camera behind him right after it (Camera::Reset). Without that the old one follows
// him at 50 units a frame at most (8B4598), and only jumps when something stands between it and him: 1000 m took it more than 20 s.
// Not reset: a camera that is near him already, one that belongs to an event scene (the reset throws every camera away), and during a load (the game does it
// then). While it is far away PcBusy says so, for PC_MS of game time at most; Trips keeps its covers and the boss back that long. Warp alone stays the bare
// put. Game thread; PcTick once per tick. Each module has its own state. Needs Warp, PlayerPos, PlayerChar, GameState, GrRd64, Grva, Log.
// Tests: tools/trips/tests/trips_move_test.c, trips_ahead_test.c; Nioh3Training/tests/native_entry_test.py, field_camera_test.py.
#pragma once
#include "player_put.h"
#include "scene_read.h"
enum { PC_NEAR = 3000, PC_MS = 3000, PC_AGAIN = 500, PC_STEP = 100 };  // 30 m; the wait; ms between two resets; the most one tick counts
static struct { int busy, n, res, scene; uint32_t ms, since, tLast; } g_pc;
static __attribute__((unused)) int PcBusy(void) { return g_pc.busy; }
static float PcFar(void) {  // from the player to the camera's eye; -1 = not readable, then nobody waits for it
    const uintptr_t g = Grva(0x4751490); uint64_t m = 0; float e[3], at[4];
    if (!g || !GrRd64(g, &m) || m < 0x10000 || !PlayerPos(at)) return -1.0f;
    __try { memcpy(e, (const void*)(m + 0x40), sizeof e); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1.0f; }
    if (e[0] == 0.0f && e[2] == 0.0f) return -1.0f;
    const float x = e[0] - at[0], y = e[1] - at[1], z = e[2] - at[2], d = sqrtf(x * x + y * y + z * z);
    return isfinite(d) ? d : -1.0f;
}
static void PcReset(void) {
    g_pc.since = 0;
    if (N3EventSceneCheck() == 1 && N3EventScene()) { g_pc.scene = 1; return; }
    ++g_pc.n; g_pc.res = N3CameraReset();
}
static void PcEnd(const char* what, float d) {
    g_pc.busy = 0;
    Log("CAMERA %s, %.1f m from the player, after %lu ms, reset %d times (the last: %s)%s", what, d < 0.0f ? -1.0f : d / 100.0f, (unsigned long)g_pc.ms, g_pc.n, !g_pc.n ? "none" : g_pc.res > 0 ? "done" : g_pc.res < 0 ? "other bytes" : "not there", g_pc.scene ? ", an event scene had it" : "");
}
static int PcWarp(float x, float y, float z, float yaw) {
    const int w = Warp(x, y, z, yaw, 1);
    if (w <= 0) return w;
    memset(&g_pc, 0, sizeof g_pc); g_pc.tLast = GetTickCount();
    const float d = PcFar();
    if (d >= 0.0f && d <= PC_NEAR) return w;
    PcReset();
    if (d < 0.0f) PcEnd("not readable", d); else g_pc.busy = 1;
    return w;
}
static void PcTick(void) {  // every tick, before the moves look
    if (!g_pc.busy) return;
    const uint32_t now = GetTickCount(), dt = now - g_pc.tLast; const uint8_t* gs = GameState(); g_pc.tLast = now;
    if (!gs || gs[2] || !PlayerChar()) { PcEnd("left to the game (a load)", -1.0f); return; }
    if (gs[3] || gs[4]) return;  // paused
    const uint32_t s = dt > PC_STEP ? PC_STEP : dt; g_pc.ms += s; g_pc.since += s;
    const float d = PcFar();
    if (d < 0.0f) PcEnd("not readable", d);
    else if (d <= PC_NEAR) PcEnd("with him", d);
    else if (g_pc.ms >= PC_MS) PcEnd("STILL FAR AWAY, time is over", d);
    else if (g_pc.since >= PC_AGAIN) PcReset();
}
