// logic.h - pure math and decoding with no game reads; the offline test (tests/probe_test.cpp) runs these.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

inline int Fin(float x) { return x == x && x < 1.0e6f && x > -1.0e6f; }
inline int Fin3(const float* v) { return Fin(v[0]) && Fin(v[1]) && Fin(v[2]); }

inline float Dist3(const float* a, const float* b) {
    float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

// 1 pos copy, 2 height above/below the player, 3 nearby point, 0 ignore.
inline int KindOf(const float* v, const float* p, float* dist) {
    if (!Fin3(v) || !Fin3(p)) return 0;
    float dx = v[0] - p[0], dy = v[1] - p[1], dz = v[2] - p[2];
    float xz = sqrtf(dx * dx + dz * dz);
    *dist = sqrtf(dx * dx + dy * dy + dz * dz);
    if (xz < 0.25f && dy > -0.15f && dy < 0.15f) return 1;
    if (xz < 0.35f && ((dy >= 0.25f && dy <= 4.0f) || (dy <= -0.25f && dy >= -4.0f))) return 2;
    if (*dist >= 0.8f && *dist <= 12.0f) return 3;
    return 0;
}

inline int IsUnit(const float* v) {
    if (!Fin3(v)) return 0;
    float L = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    return L > 0.81f && L < 1.21f;
}

inline void Basis(const float* m, int colMajor, int axis, float* o) {
    if (colMajor) {
        o[0] = m[axis];
        o[1] = m[4 + axis];
        o[2] = m[8 + axis];
    } else {
        o[0] = m[axis * 4];
        o[1] = m[axis * 4 + 1];
        o[2] = m[axis * 4 + 2];
    }
}

inline int Ortho(const float* m, int colMajor) {
    float c[3][3];
    int i, k;
    for (i = 0; i < 3; i++) Basis(m, colMajor, i, c[i]);
    for (i = 0; i < 3; i++) {
        float len = sqrtf(c[i][0] * c[i][0] + c[i][1] * c[i][1] + c[i][2] * c[i][2]);
        if (len < 0.85f || len > 1.15f) return 0;
    }
    for (i = 0; i < 3; i++) {
        float d;
        k = (i + 1) % 3;
        d = c[i][0] * c[k][0] + c[i][1] * c[k][1] + c[i][2] * c[k][2];
        if (d > 0.2f || d < -0.2f) return 0;
    }
    return 1;
}

// Writes the translation that sits a camera-like distance from the player. 0 if not a matrix.
inline int MatTrans(const float* m, float* out, const float* player, float* distOut) {
    float t[2][3];
    int mode;
    if (!Fin(m[15]) || fabsf(m[15] - 1.0f) > 0.05f) return 0;
    t[0][0] = m[12]; t[0][1] = m[13]; t[0][2] = m[14];
    t[1][0] = m[3]; t[1][1] = m[7]; t[1][2] = m[11];
    for (mode = 0; mode < 2; mode++) {
        float d;
        if (!Fin3(t[mode]) || !Ortho(m, mode)) continue;
        d = Dist3(t[mode], player);
        if (d >= 0.4f && d <= 15.0f) {
            out[0] = t[mode][0];
            out[1] = t[mode][1];
            out[2] = t[mode][2];
            *distOut = d;
            return 1;
        }
    }
    return 0;
}

/* Menu objects (base ctor 22beb6c): +0x10 id, +0x18 state (vfunc 0x100: state == 2), +0x2C (vfunc 0x48: != 0). Both true = on screen,
   the same two tests the pause-screen getter 5A37D4 makes on [mgr+0x170]. */
inline int MenuShown(uint32_t state, uint32_t v2c) { return state == 2 && v2c != 0; }
/* the shrine factory/ctor bytes:
   - v2.02 inlined factory (1125DB0): 48 8B 35 (rsi) at +0x13, 4C 8B 35 (r14 = manager) at +0x1C, 0F 84 at +0x5A, BA <id> at +0x60.
   - DLC2 standalone ctor (1F9E3B4): prologue + BA <id> at +0x0F, 41 B8 01 00 00 00 at +0x14, 48 8B F9 E8 at +0x1A (*mgrGlobal = 0).
   0 = not recognised. */
inline int ShrineIdFromCode(const uint8_t* b, uint64_t at, uint64_t* mgrGlobal, uint32_t* id) {
    int32_t disp = 0;
    if (b[0x13] == 0x48 && b[0x14] == 0x8B && b[0x15] == 0x35 &&
        b[0x1C] == 0x4C && b[0x1D] == 0x8B && b[0x1E] == 0x35 &&
        b[0x5A] == 0x0F && b[0x5B] == 0x84 && b[0x60] == 0xBA) {
        memcpy(&disp, b + 0x1F, 4);
        *mgrGlobal = at + 0x23 + (int64_t)disp;
        memcpy(id, b + 0x61, 4);
        return *id > 0 && *id < 0x100;
    }
    static const uint8_t kCtorProlog[15] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20};
    static const uint8_t kCtorMid[10] = {0x41, 0xB8, 0x01, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xF9, 0xE8};
    if (memcmp(b, kCtorProlog, sizeof kCtorProlog) == 0 && b[0x0F] == 0xBA &&
        memcmp(b + 0x14, kCtorMid, sizeof kCtorMid) == 0) {
        *mgrGlobal = 0;
        memcpy(id, b + 0x10, 4);
        return *id > 0 && *id < 0x100;
    }
    return 0;
}

/* 1 = write the player's distance/lens. screenOpen means a game menu, the equipment appearance screen, or photo mode:
   the game's own camera stays in charge until that screen closes. */
inline int CamApply(int iniOn, int screenOpen) { return iniOn && !screenOpen; }
inline float OffWant(float set, int screenOpen) { return screenOpen ? 0.f : set; }

/* #123844: always-on camera history for player reports. No key and no memory search (GitHub #98): one record a
   second from the camera manager (eye +0x40, target +0x50) and the orbit camera the hooks already hold. */
struct CamRec {
    uint32_t tick;
    uint8_t player, orbit, sameCam, released, wallHit, snap, framing, pad;
    int32_t lock;
    float eye[3], tgt[3], pos[3];
    float dist, distSet, fovDeg, wallLen, lockBlend;
};

/* One readable line, ages counted back from now. y is up. Returns chars written (0 on a bad buffer). */
inline int CamRecLine(const CamRec* r, uint32_t now, char* out, int cap) {
    float dx = r->tgt[0] - r->eye[0], dy = r->tgt[1] - r->eye[1], dz = r->tgt[2] - r->eye[2];
    float horiz = sqrtf(dx * dx + dz * dz);
    float yaw = (horiz > 1e-3f) ? atan2f(dx, dz) * 57.29578f : 0.f;
    float pitch = (horiz > 1e-3f || fabsf(dy) > 1e-3f) ? atan2f(dy, horiz) * 57.29578f : 0.f;
    float ex = r->eye[0] - r->pos[0], ey = r->eye[1] - r->pos[1], ez = r->eye[2] - r->pos[2];
    float toPlayer = sqrtf(ex * ex + ey * ey + ez * ez);
    float age = (float)(uint32_t)(now - r->tick) / 1000.f;
    int n;
    if (!out || cap < 32) return 0;
    if (!r->player) {
        n = snprintf(out, (size_t)cap, "CAM -%.0fs no player (loading, menu or title)%s", age, r->released ? " | released" : "");
        return n < 0 ? 0 : (n >= cap ? cap - 1 : n);
    }
    n = snprintf(out, (size_t)cap,
        "CAM -%.0fs eye %.0f %.0f %.0f | look yaw %.0f pitch %.0f | to player %.0f | dist %.0f%s | fov %.1f | wall %s %.0f | lock %d %.2f | %s%s%s%s | player %.0f %.0f %.0f",
        age, r->eye[0], r->eye[1], r->eye[2], yaw, pitch, toPlayer,
        r->orbit ? r->dist : 0.f, r->distSet > 0.f ? " (mod)" : "", r->orbit ? r->fovDeg : 0.f,
        r->wallHit ? "hit" : "clear", r->wallLen, r->lock, r->lockBlend,
        r->orbit ? (r->sameCam ? "orbit cam" : "other cam (cutscene/special)") : "no orbit cam",
        r->framing ? " framing" : "", r->snap ? " snap" : "", r->released ? " | released" : "",
        r->pos[0], r->pos[1], r->pos[2]);
    return n < 0 ? 0 : (n >= cap ? cap - 1 : n);
}

/* GH #242 camera offset through the floor. The game keeps its own eye clear of geometry (2acdc4: one ray cast
   pivot -> eye + dir*15, eye pulled back to hit - 15). CamOffsetRight/Up move the eye AFTER that check, so the offset
   gets the same check: one ray (19bb08, camera mask 0x6000) from the game's eye along the offset d, 15 units past it.
   OffsetRayEnd: end point of that ray (margin m past eye+d). OffsetHitK: the part of d (0..1) that keeps m units from
   the hit (hitDist = |hit - eye|). OffsetKStep: shorten at once (never show the inside of the floor for a frame),
   grow back gently (20 % a frame, like the game's 0.2 floor blend) so the camera does not pop on stairs. */
inline void OffsetRayEnd(const float* eye, const float* d, float dl, float m, float* end) {
    float s = 1.f + m / dl;
    end[0] = eye[0] + d[0] * s; end[1] = eye[1] + d[1] * s; end[2] = eye[2] + d[2] * s; end[3] = 1.f;
}
inline float OffsetHitK(float hitDist, float dl, float m) {
    float k;
    if (!(dl > 0.f) || !Fin(hitDist)) return 0.f;
    k = (hitDist - m) / dl;
    return k < 0.f ? 0.f : (k > 1.f ? 1.f : k);
}
/* TASK #194554: CamFloorMargin from the ini. Missing / not a number = 15 (the game's margin, v1.9.13); else 0..100. */
inline float OffsetMargin(int saw, float v) {
    if (!saw || !Fin(v)) return 15.f;
    return v < 0.f ? 0.f : (v > 100.f ? 100.f : v);
}
inline float OffsetKStep(float prevK, float wantK) {
    if (wantK <= prevK) return wantK;
    prevK += (wantK - prevK) * 0.2f;
    return wantK - prevK < 0.01f ? wantK : prevK;
}
