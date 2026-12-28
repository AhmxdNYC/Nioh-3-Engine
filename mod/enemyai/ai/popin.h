// popin.h - nobody of ours appears before your eyes (user 2026-12-24 19:26: "enemies just rendering in some 10-20 metres away .. very jarring .. I want our adds to render into view similar to vanilla
// enemies in terms of distance"; "enemies immediately spawn after resting NEXT to the shrine"). His log of that session: the game puts its own enemies there at 48-60 m (some kinds 74 or 87 m), ours came
// from 12 m on, 23 of 132 closer than 30 m, many of them behind him on the ground he had just walked over: the old rule was 12 m, and 5 m when nothing else was free.
// Now a spawn of a group or a base needs one of: 50 m from you; 40 m and well outside of the picture; 30 m and hidden behind something. His plan is moved away from you, to the far side of the group, up to 22 m.
// Never within 25 m of a shrine, nor of the place where you rested or arrived. Nothing fits = he waits: until you are further off, or until his group is dead or fights you (then he does not come at all).
// In a mission or battle scroll 0.7 of all that (g_pp_k). The waves of an ambush are something else (wave_show.h): they stand in front of you. Pure part: tests/ai/popin_test.c
#pragma once
#include <math.h>
#include <string.h>
#include "ambush_zones_gen.h"
#define PP_FAR 5000.0f
#define PP_BACK 4000.0f
#define PP_BACKDEG 80.0f
#define PP_HID 3000.0f
#define PP_PUSH 2200.0f
#define PP_SHRINE 2500.0f   // 40 m until 2026-12-28: on the later maps shrines stand between the groups and up to half of a region got nothing
// in a mission or a battle scroll everybody stands closer together and is there from the start: 35 / 28 / 21 m
static float g_pp_k = 1.0f;
static int PpMay(float d, float off, int hidden) { d /= g_pp_k; return d >= PP_FAR || (d >= PP_BACK && fabsf(off) >= PP_BACKDEG) || (d >= PP_HID && hidden); }
static int PpShrine(int map, float x, float z, float r, float s[2]) {   // the nearest shrine within r
    int hit = 0; for (int i = 0; i < AB_NKEEP; ++i) { if (kAbKeep[i].map != map || kAbKeep[i].r != 35) continue; const float a = kAbKeep[i].x * 10.0f - x, b = kAbKeep[i].z * 10.0f - z, d = sqrtf(a * a + b * b); if (d < r) { r = d; hit = 1; if (s) { s[0] = kAbKeep[i].x * 10.0f; s[1] = kAbKeep[i].z * 10.0f; } } } return hit; }
// away from c until r away from it. Returns how far p was moved
static float PpAway(float p[3], const float c[2], float r) { const float x = p[0] - c[0], z = p[2] - c[1], d = sqrtf(x * x + z * z); if (d >= r) return 0; const float k = d > 1.0f ? r / d : 0; p[0] = c[0] + (d > 1.0f ? x * k : r); p[2] = c[1] + z * k; return r - d; }
// where he should stand, asked again for every try: o = the plan, pl = you. 1 = p is 50 m from you, 2 = only if he is hidden there, 0 = not from here
static int PpPlan(const float o[3], const float* pl, int tries, float p[3]) {
    memcpy(p, o, 12); const float c[2] = {pl[0], pl[2]}, d = sqrtf((o[0] - pl[0]) * (o[0] - pl[0]) + (o[2] - pl[2]) * (o[2] - pl[2])); if (d >= PP_FAR * g_pp_k + 200.0f) return 1;
    if (PP_FAR * g_pp_k + 200.0f - d <= PP_PUSH && !(tries & 1)) { PpAway(p, c, PP_FAR * g_pp_k + 200.0f); return 1; }
    if (d < PP_HID * g_pp_k) PpAway(p, c, PP_HID * g_pp_k + 300.0f); return PP_HID * g_pp_k - d <= PP_PUSH / 2 ? 2 : 0; }
#ifndef RX_PURE_ONLY
static float g_pp_home[2]; static int g_pp_hashome;   // where you rested or arrived
static int g_pp_tries, g_pp_mode;   // of the one who is placed now: 0 = another rule (ambush, test), 1 = far, 2 = hidden
static int PpHome(float x, float z, float r) { return g_pp_hashome && (x - g_pp_home[0]) * (x - g_pp_home[0]) + (z - g_pp_home[1]) * (z - g_pp_home[1]) < r * r; }
static float ElCamYaw(uint64_t me);
// can anything of a body at p be seen: from your head and from the camera behind you, two heights, both sides
static int PpHidden(const float* p, const float* pl, float yaw) {
    if (!g_sc_fn) return 0; const float a = yaw / 57.2957795f, e[2][3] = {{pl[0], pl[1] + 165.0f, pl[2]}, {pl[0] - sinf(a) * 500.0f, pl[1] + 230.0f, pl[2] - cosf(a) * 500.0f}}; const float dx = p[0] - pl[0], dz = p[2] - pl[2], d = sqrtf(dx * dx + dz * dz); if (d < 1.0f) return 0;
    for (int i = 0; i < 2; ++i) for (int s = -1; s <= 1; s += 2) for (int h = 0; h < 2; ++h) { const float w = 90.0f * (float)s; if (ScClear(ScGameRay, e[i][0], e[i][1], e[i][2], p[0] + dz / d * w, p[1] + (h ? 260.0f : 110.0f), p[2] - dx / d * w)) return 0; }
    return 1; }
static int PpOk(const float* p, uint64_t me, float* dist, const char** how) {   // may he appear at p now?
    float pl[3]; for (int k = 0; k < 3; ++k) if (!RxRdF(me + 0x110 + 4 * k, &pl[k])) return 0; const float d = sqrtf((p[0] - pl[0]) * (p[0] - pl[0]) + (p[2] - pl[2]) * (p[2] - pl[2])); *dist = d / 100.0f; *how = "far";
    if (PpHome(p[0], p[2], PP_SHRINE * g_pp_k) || PpShrine(CurWorld(), p[0], p[2], PP_SHRINE, 0)) return 0; if (d >= PP_FAR * g_pp_k) return 1; if (d < PP_HID * g_pp_k) return 0;
    const float yaw = ElCamYaw(me), off = remainderf(atan2f(p[0] - pl[0], p[2] - pl[2]) * 57.2957795f - yaw, 360.0f); if (PpMay(d, off, 0)) { *how = "outside of the picture"; return 1; } *how = "hidden"; return PpHidden(p, pl, yaw); }
#endif
