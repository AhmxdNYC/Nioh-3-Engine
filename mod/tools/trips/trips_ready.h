// trips_ready.h - what of the arena around a point is still on its way (trips_ready_calc.h says when that is enough). Used by trips_ahead.h (a run's
// change of arena) and trips_place.h (the Boss run's). Game reads only, guarded.
// The game's pieces (ground, buildings, props with their meshes and textures) are the placeables of a cell's area object o = [cell+0x30]: list o+0x180
// (16 bytes each, +8 = the piece), count o+0x188, o+0x1EC = loads in flight, o+0x1F0 = set up. A piece: +0x10D 3 = its load is in flight, centre +0x80,
// scale +0x70, extent +0x90 (trips_xstream.h has the places in the code; the same offsets in 2.02 and in the DLC versions).
#pragma once
#include "trips_ready_calc.h"
static float ArGap(uint64_t piece, const float* p) {  // from its edge to p
    const float *c = (const float*)(piece + 0x80), *s = (const float*)(piece + 0x70), *e = (const float*)(piece + 0x90);
    const float dx = c[0] - p[0], dy = c[1] - p[1], dz = c[2] - p[2], x = e[0] * s[0], y = e[1] * s[1], z = e[2] * s[2];
    const float d = __builtin_sqrtf(dx * dx + dy * dy + dz * dz) - 0.5f * __builtin_sqrtf(x * x + y * y + z * z);
    return d == d ? d : 0.0f;  // not a number: it counts
}
static __attribute__((noinline)) ArNow ArReadEx(const float* p, int (*counts)(uint64_t)) {  // counts(o): count what is loaded in this cell too
    ArNow r = {0}; uint64_t s = StageMgr(), n = 0;
    if (!s || !GrFn(0xD3B9C) || !Rd64(s + 0x560, &n) || !n) return r;
    __try {
        for (uint64_t i = 0; i < n && i < 256; ++i) {
            const uint64_t a = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(s + 0x540, i), o = a ? *(uint64_t*)(a + 0x30) : 0;
            if (!o) continue;
            if (!*(uint8_t*)(o + 0x1F0)) { ++r.unset; continue; }
            const int32_t c = *(int32_t*)(o + 0x1EC); const int count = counts && counts(o); if (c <= 0 && !count) continue;
            if (c > 0) r.all += c;
            const uint64_t list = *(uint64_t*)(o + 0x180), k = *(uint64_t*)(o + 0x188);
            if (!list || k > 200000) { if (c > 0) r.near_ += c; continue; }  // not readable as a list: all of it counts
            for (uint64_t j = 0; j < k; ++j) {
                const uint64_t piece = *(uint64_t*)(list + j * 16 + 8); const int st = piece ? *(uint8_t*)(piece + 0x10D) : 0;
                if ((st == 3 || (count && st == 5)) && ArGap(piece, p) < AR_NEAR) { if (st == 3) ++r.near_; else ++r.there; }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return r; }
    r.read = 1; return r;
}
static ArNow ArRead(const float* p) { return ArReadEx(p, 0); }
static __attribute__((noinline)) int ArCellAhead(uint64_t o, const float* player, const float* ahead) {  // o = a cell's area object
    float a = 1e30f, b = 1e30f;
    __try {
        const uint64_t list = *(uint64_t*)(o + 0x180), k = *(uint64_t*)(o + 0x188); if (!list || k > 200000) return 0;
        for (uint64_t j = 0; j < k; ++j) {
            const uint64_t piece = *(uint64_t*)(list + j * 16 + 8); if (!piece) continue;
            const float x = ArGap(piece, player), y = ArGap(piece, ahead); if (x < a) a = x; if (y < b) b = y;
            if (a <= AR_KEEP) return 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return ArAheadOnly(a, b);
}
