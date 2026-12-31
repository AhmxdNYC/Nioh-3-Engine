// vsmtiles_calc.h - VST: which virtual shadow map tiles does the camera see? The tile loop of VsmClipmapUpdateLevels
// (3.00.02: 1474AC, 2.02: 77AB0), once per shadow level on the main thread. No game access of its own (tests/run_vst_harness.py runs
// it against the game's code).
// The game moves one box from tile to tile and tests it against the four triangles camera / two neighbouring view corners with a
// general triangle-box test (147B50): each triangle and its plane built again for every tile, one after the other, all scalar.
// Here the four triangles are built once per level and tested together. Every float operation is the game's, in the game's order:
//  - the box is moved, not placed, so its rounding depends on the tiles before it; it is even the old stack content on the first tile
//    of the first level. So the box stays where the game keeps it (box[0..3] = max, box[4..7] = min) and is moved the same way.
//  - tests that end the game's search early only decide whether the answer is already "no", so their order does not matter.
//  - NaN: "comiss a,b / ja" is a > b, "jb" is !(a >= b); minss / maxss return the second operand like minps / maxps.
#pragma once
#include <emmintrin.h>
#include <stdint.h>

namespace vsmtiles {

using PlaneFn = void* (*)(void* out, const void* p0, const void* p1, const void* p2);  // the game's 148388

struct Tris {  // one lane per triangle
    __m128 px[3], py[3];        // corners: camera, view corner i, view corner i + 1 (z = 0)
    __m128 nx, ny, nz, nw;      // plane
    __m128 pos[3], neg[3];      // per axis: the far / the near corner of the box is its max side
};

inline Tris Build(const float cam[2], const float (*corner)[4], PlaneFn plane) {
    alignas(16) float p[4][4], n[4][4];
    alignas(16) float x[3][4], y[3][4];
    for (int i = 0; i < 4; ++i) {
        const float* a = corner[i];
        const float* b = corner[(i + 1) & 3];
        const float t[3][4] = {{cam[0], cam[1], 0, 0}, {a[0], a[1], 0, 0}, {b[0], b[1], 0, 0}};
        for (int k = 0; k < 3; ++k) {
            for (int c = 0; c < 4; ++c) p[k][c] = t[k][c];
            x[k][i] = t[k][0];
            y[k][i] = t[k][1];
        }
        plane(n[i], p[0], p[1], p[2]);
    }
    Tris t;
    for (int k = 0; k < 3; ++k) t.px[k] = _mm_load_ps(x[k]), t.py[k] = _mm_load_ps(y[k]);
    t.nx = _mm_load_ps(n[0]), t.ny = _mm_load_ps(n[1]), t.nz = _mm_load_ps(n[2]), t.nw = _mm_load_ps(n[3]);
    _MM_TRANSPOSE4_PS(t.nx, t.ny, t.nz, t.nw);
    const __m128 zero = _mm_setzero_ps(), sign = _mm_set1_ps(-0.0f), axis[3] = {t.nx, t.ny, t.nz};
    for (int k = 0; k < 3; ++k) {
        t.pos[k] = _mm_cmpgt_ps(axis[k], zero);
        t.neg[k] = _mm_cmpnge_ps(zero, _mm_xor_ps(axis[k], sign));
    }
    return t;
}

inline __m128 Sel(__m128 m, __m128 a, __m128 b) { return _mm_or_ps(_mm_and_ps(m, a), _mm_andnot_ps(m, b)); }

// lanes where the projections u, v (and their negated radius r) are apart
inline __m128 Apart(__m128 u, __m128 v, __m128 r) {
    return _mm_or_ps(_mm_cmpgt_ps(_mm_min_ps(u, v), r), _mm_cmpnge_ps(_mm_max_ps(u, v), _mm_xor_ps(r, _mm_set1_ps(-0.0f))));
}
inline __m128 Apart3(__m128 b, __m128 a, __m128 c, __m128 h) {
    return _mm_or_ps(_mm_cmpgt_ps(_mm_min_ps(_mm_min_ps(b, a), c), h),
                     _mm_cmpnge_ps(_mm_max_ps(_mm_max_ps(b, a), c), _mm_xor_ps(h, _mm_set1_ps(-0.0f))));
}

// 1 = the box touches one of the triangles
inline bool Touches(const Tris& t, __m128 mx, __m128 mn) {
    const __m128 mid = _mm_mul_ps(_mm_add_ps(mx, mn), _mm_set1_ps(0.5f)), half = _mm_sub_ps(mx, mid);
    const auto lane = [](__m128 v, int i) { return i == 0 ? _mm_shuffle_ps(v, v, 0x00) : i == 1 ? _mm_shuffle_ps(v, v, 0x55) : _mm_shuffle_ps(v, v, 0xAA); };
    const __m128 cx = lane(mid, 0), cy = lane(mid, 1), cz = lane(mid, 2), hx = lane(half, 0), hy = lane(half, 1), hz = lane(half, 2);
    const __m128 ax = _mm_sub_ps(t.px[0], cx), bx = _mm_sub_ps(t.px[1], cx), qx = _mm_sub_ps(t.px[2], cx);
    const __m128 ay = _mm_sub_ps(t.py[0], cy), by = _mm_sub_ps(t.py[1], cy), qy = _mm_sub_ps(t.py[2], cy);
    __m128 out = _mm_or_ps(Apart3(bx, ax, qx, hx), Apart3(by, ay, qy, hy));
    if (_mm_movemask_ps(out) == 15) return false;
    const __m128 az = _mm_sub_ps(_mm_setzero_ps(), cz), bz = az, qz = az;
    const __m128 noSign = _mm_castsi128_ps(_mm_set1_epi32(0x7FFFFFFF));
#define VST_ABS(v) _mm_and_ps(v, noSign)
#define VST_CROSS(a, b, c, d) _mm_sub_ps(_mm_mul_ps(a, b), _mm_mul_ps(c, d))
#define VST_RADIUS(a, b, c, d) _mm_add_ps(_mm_mul_ps(a, b), _mm_mul_ps(c, d))
    const __m128 e0x = _mm_sub_ps(bx, ax), e0y = _mm_sub_ps(by, ay), e0z = _mm_sub_ps(bz, az);
    const __m128 e1x = _mm_sub_ps(qx, bx), e1y = _mm_sub_ps(qy, by), e1z = _mm_sub_ps(qz, bz);
    const __m128 e2x = _mm_sub_ps(ax, qx), e2y = _mm_sub_ps(ay, qy), e2z = _mm_sub_ps(az, qz);
    const __m128 f0x = VST_ABS(e0x), f0y = VST_ABS(e0y), f0z = VST_ABS(e0z);
    const __m128 f1x = VST_ABS(e1x), f1y = VST_ABS(e1y), f1z = VST_ABS(e1z);
    const __m128 f2x = VST_ABS(e2x), f2y = VST_ABS(e2y), f2z = VST_ABS(e2z);
    // edges x the box's z axis: the ones that decide here
    out = _mm_or_ps(out, Apart(VST_CROSS(qx, e0y, e0x, qy), VST_CROSS(bx, e0y, e0x, by), VST_RADIUS(hx, f0y, hy, f0x)));
    out = _mm_or_ps(out, Apart(VST_CROSS(e1y, bx, e1x, by), VST_CROSS(e1y, ax, e1x, ay), VST_RADIUS(hx, f1y, hy, f1x)));
    out = _mm_or_ps(out, Apart(VST_CROSS(e2y, qx, e2x, qy), VST_CROSS(e2y, bx, e2x, by), VST_RADIUS(hx, f2y, hy, f2x)));
    if (_mm_movemask_ps(out) == 15) return false;
    // x axis
    out = _mm_or_ps(out, Apart(VST_CROSS(qy, e0z, qz, e0y), VST_CROSS(ay, e0z, az, e0y), VST_RADIUS(hy, f0z, hz, f0y)));
    out = _mm_or_ps(out, Apart(VST_CROSS(e1z, qy, e1y, qz), VST_CROSS(e1z, ay, e1y, az), VST_RADIUS(hy, f1z, hz, f1y)));
    out = _mm_or_ps(out, Apart(VST_CROSS(e2z, by, bz, e2y), VST_CROSS(e2z, ay, e2y, az), VST_RADIUS(hy, f2z, hz, f2y)));
    // y axis
    out = _mm_or_ps(out, Apart(VST_CROSS(e0x, qz, qx, e0z), VST_CROSS(e0x, az, ax, e0z), VST_RADIUS(hx, f0z, hz, f0x)));
    out = _mm_or_ps(out, Apart(VST_CROSS(e1x, qz, e1z, qx), VST_CROSS(e1x, az, e1z, ax), VST_RADIUS(hx, f1z, hz, f1x)));
    out = _mm_or_ps(out, Apart(VST_CROSS(bz, e2x, e2z, bx), VST_CROSS(e2x, az, e2z, ax), VST_RADIUS(hx, f2z, hz, f2x)));
    out = _mm_or_ps(out, Apart3(bz, az, qz, hz));
#undef VST_ABS
#undef VST_CROSS
#undef VST_RADIUS
    // the plane: both box corners along its normal on the same side
    const auto dist = [&](const __m128* far_) {
        const __m128 x = Sel(far_[0], lane(mx, 0), lane(mn, 0)), y = Sel(far_[1], lane(mx, 1), lane(mn, 1)), z = Sel(far_[2], lane(mx, 2), lane(mn, 2));
        return _mm_add_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(t.ny, y), _mm_mul_ps(t.nx, x)), _mm_mul_ps(t.nz, z)), t.nw);
    };
    out = _mm_or_ps(out, _mm_cmpgt_ps(_mm_mul_ps(dist(t.neg), dist(t.pos)), _mm_setzero_ps()));
    return _mm_movemask_ps(out) != 15;
}

// One level. box[0..1] is the camera on entry (the game keeps both in the same place), corner = the four view corners, size = half the
// level's edge. Sets or clears bit 18 of each tile that has bit 17 clear.
inline void Level(uint8_t* mgr, uint32_t level, const float (*corner)[4], float* box, float size, PlaneFn plane) {
    const uint32_t w = *(const uint32_t*)(mgr + 0x400E4), h = *(const uint32_t*)(mgr + 0x400E8);
    if (!w || !h) return;
    const Tris tris = Build(box, corner, plane);
    const float* scroll = (const float*)(mgr + 0x401C0 + (uint64_t)level * 0x140);
    const __m128 one = _mm_set_ss(1.0f), half = _mm_set_ss(0.5f), half4 = _mm_set1_ps(0.5f), sign = _mm_set_ss(-0.0f), s = _mm_set_ss(size);
    const __m128 fw = _mm_cvtsi64_ss(_mm_setzero_ps(), (int64_t)w), fh = _mm_cvtsi64_ss(_mm_setzero_ps(), (int64_t)h);
    const __m128 hx = _mm_div_ss(s, fw), hy = _mm_div_ss(s, fh), dx = _mm_add_ss(hx, hx), dy = _mm_add_ss(hy, hy);
    const __m128 ext = _mm_movelh_ps(_mm_unpacklo_ps(hx, hy), _mm_set_ss(0.1f));
    const uint32_t ox = (uint32_t)_mm_cvttss_si64(_mm_mul_ss(fw, _mm_sub_ss(one, _mm_load_ss(scroll))));
    const uint32_t oy = (uint32_t)_mm_cvttss_si64(_mm_mul_ss(fh, _mm_sub_ss(one, _mm_load_ss(scroll + 1))));
    const auto at = [&](uint32_t i, __m128 d) {
        return _mm_xor_ps(_mm_sub_ss(_mm_mul_ss(_mm_add_ss(_mm_cvtsi64_ss(_mm_setzero_ps(), (int64_t)i), half), d), s), sign);
    };
    const __m128 xyz = _mm_castsi128_ps(_mm_set_epi32(0, -1, -1, -1));
    __m128 mx = _mm_and_ps(_mm_loadu_ps(box), xyz), mn = _mm_and_ps(_mm_loadu_ps(box + 4), xyz);
    bool moved = false;
    uint32_t* const tiles = *(uint32_t**)(mgr + 0x41720);
    for (uint32_t row = 0; row < h; ++row) {
        const uint32_t first = (level * h + row) * w;
        const __m128 y = at((oy + row) % h, dy);
        uint32_t col = 0, x = 0;
        for (uint32_t i = 0; i < w; ++i) {
            const uint32_t v = ox + i;  // v % w without a division per tile
            col = i == 0 || v == 0 ? v % w : col + 1 == w ? 0 : col + 1;
            x = first + i;
            if (tiles[x] & 0x20000) continue;
            const __m128 to = _mm_unpacklo_ps(at(col, dx), y);  // x y 0 0
            const __m128 d = _mm_sub_ps(to, _mm_mul_ps(_mm_add_ps(mn, mx), half4));
            const __m128 a = _mm_add_ps(mn, d), b = _mm_add_ps(mx, d), mid = _mm_mul_ps(_mm_add_ps(a, b), half4);
            mn = _mm_sub_ps(mid, ext);
            mx = _mm_add_ps(ext, mid);
            moved = true;
            if (Touches(tris, mx, mn)) tiles[x] |= 0x40000u;
            else tiles[x] &= ~0x40000u;
        }
    }
    if (moved) _mm_storeu_ps(box, mx), _mm_storeu_ps(box + 4, mn);
}

}  // namespace vsmtiles
