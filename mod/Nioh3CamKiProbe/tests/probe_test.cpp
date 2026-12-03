// probe_test.cpp - offline checks of the pure helpers (src/logic.h) and the soul-core camera spring. Built and run by build.bat.
#include <stdio.h>

#include "../../shared/soul_camera_vertical.h"
#include "../src/logic.h"

int main(void) {
    float p[3] = {10.f, 20.f, 30.f};
    float eye[3] = {10.f, 22.f, 30.f};
    float self[3] = {10.f, 20.f, 30.f};
    float farp[3] = {10.f, 20.f, 36.f};
    float d = 0.f, dist = 0.f, tr[3];
    float ident[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 12,22,30,1};
    if (KindOf(eye, p, &d) != 2) return 1;
    if (KindOf(self, p, &d) != 1) return 2;
    if (KindOf(farp, p, &d) != 3) return 3;
    if (!MatTrans(ident, tr, p, &dist)) return 4;
    ident[0] = 5.f;
    if (MatTrans(ident, tr, p, &dist)) return 5;
    eye[0] = 0.f; eye[1] = 1.f; eye[2] = 0.f;
    if (!IsUnit(eye)) return 6;
    if (CamApply(1, 0) != 1 || CamApply(1, 1) != 0 || CamApply(0, 0) != 0 || CamApply(0, 1) != 0) return 7;
    if (OffWant(120.f, 0) != 120.f || OffWant(-40.f, 1) != 0.f) return 8;
    if (!MenuShown(2, 1) || MenuShown(1, 1) || MenuShown(2, 0)) return 9;
    {
        static const uint8_t fac[0x66] = {0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x35,0x7e,0xa5,0xa2,0x03,0x33,0xed,
            0x4c,0x8b,0x35,0xd5,0x26,0x4a,0x03,0x48,0x85,0xf6,0x74,0x09,0x48,0x8b,0xb6,0x40,0x5d,0x3f,0x00,0xeb,0x03,0x48,0x8b,0xf5,0x48,0x8b,0x06,0x4c,0x8d,0x44,0x24,0x20,
            0xba,0x80,0x04,0x00,0x00,0xc7,0x44,0x24,0x20,0x35,0x00,0x00,0x00,0x48,0x8b,0xce,0x48,0x89,0x6c,0x24,0x28,0xff,0x50,0x28,0x48,0x8b,0xf8,0x48,0x85,0xc0,0x0f,0x84,
            0xd7,0x01,0x00,0x00,0xba,0x86,0x00,0x00,0x00};
        uint64_t g = 0;
        uint32_t id = 0;
        uint8_t bad[0x66];
        /* v2.02 dump: factory at 1125DB0 -> manager global 45C84A8, shrine menu id 0x86 */
        if (!ShrineIdFromCode(fac, 0x1125DB0, &g, &id) || g != 0x45C84A8 || id != 0x86) return 10;
        memcpy(bad, fac, sizeof bad);
        bad[0x60] = 0xB9;
        if (ShrineIdFromCode(bad, 0x1125DB0, &g, &id)) return 11;
    }
    {
        soulcamera::Spring rise;
        float peak = 0.f;
        for (int i = 0; i < 18; ++i) { // 0.30 s at 120, 60 Hz
            const float y = rise.Step(120.f, 1.f / 60.f, true, 1);
            if (y > peak) peak = y;
        }
        if (peak < 84.f) return 12; // a short jump must reach 70% of the seal height
        soulcamera::Spring spike;
        spike.Step(0.f, 1.f / 60.f, true, 2);
        const float s1 = spike.Step(200.f, 1.f / 60.f, true, 2);
        const float s2 = spike.Step(0.f, 1.f / 60.f, true, 2);
        if (s1 > 20.f || s2 > 20.f || s1 < -20.f || s2 < -20.f) return 13;
        for (int i = 0; i < 30; ++i) rise.Step(0.f, 1.f / 60.f, false, 0);
        if (rise.y > 1.f || rise.y < -1.f) return 14;
    }
    printf("probe_test ok\n");
    return 0;
}