// clothsolve.cpp - CLS: the cloth / soft body solver four numbers at a time. See ../shared/ef/clothsolve.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <emmintrin.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../shared/ef/clothsolve.h"
#ifndef CLS_TEST
#include "../Nioh3EngineFix/src/patcher.h"
#endif

extern "C" {
extern uint32_t cls_enable;
extern uint64_t cls_distResume, cls_distExit, cls_bendResume, cls_bendExit, cls_boxResume, cls_boxExit;
}

namespace {

template <class T> T At(const void* p, size_t off) { T v; memcpy(&v, (const uint8_t*)p + off, sizeof v); return v; }
inline __m128 Splat(__m128 v) { return _mm_shuffle_ps(v, v, 0); }
// y*y + x*x + z*z, added in the game's order (the fourth number of a point is no coordinate)
inline __m128 LengthSq(__m128 d) {
    const __m128 q = _mm_mul_ps(d, d);
    return _mm_add_ss(_mm_add_ss(_mm_shuffle_ps(q, q, 0x55), q), _mm_movehl_ps(q, q));
}
struct Distance { uint16_t a, b; float moveA, moveB, rest; uint16_t flags; int16_t kind; };                 // 20 bytes
struct Bend { uint16_t a, b, c, flags; float moveA, moveB, moveC, rest; };                                 // 24 bytes
static_assert(sizeof(Distance) == 20 && sizeof(Bend) == 24, "the game's records");

}  // namespace

// The loop of the distance pass (44D22..44F05). used / stiff: per kind of constraint. Points are moved one constraint after the other,
// like the game does: a later one reads what an earlier one wrote.
extern "C" void ClsDistance(const uint8_t* body, float* points, const uint8_t* used, const float* stiff) {
    const uint32_t n = At<uint32_t>(body, 0x1B8);
    const Distance* c = At<const Distance*>(body, 0x4B0);
    const uint32_t* const movable = At<const uint32_t*>(body, 0x528);
    const __m128 one = _mm_set_ss(1.0f);
    const float tiny = 1.1920929e-05f;
    for (const Distance* const end = c + n; c != end; ++c) {
        if (!used[c->kind]) continue;
        float* const pa = points + 4 * (size_t)c->a;
        float* const pb = points + 4 * (size_t)c->b;
        const __m128 d = _mm_sub_ps(_mm_loadu_ps(pa), _mm_loadu_ps(pb));
        __m128 l2 = LengthSq(d), len, dir;
        if ((_mm_cvtsi128_si32(_mm_castps_si128(l2)) & 0x7FFFFFFF) >= 0x7F800000) l2 = _mm_setzero_ps();  // infinite or not a number
        if (_mm_comigt_ss(l2, _mm_set_ss(tiny))) {
            len = _mm_sqrt_ss(l2);
            dir = _mm_mul_ps(d, Splat(_mm_div_ss(one, len)));
        } else {  // so close together that the game takes the x axis as direction and 0 as length
            len = _mm_setzero_ps();
            dir = one;
        }
        const __m128 s = _mm_mul_ss(_mm_sub_ss(len, _mm_load_ss(&c->rest)), _mm_load_ss(stiff + c->kind));
        if ((c->flags & 1) && movable[c->a])
            _mm_storeu_ps(pa, _mm_add_ps(_mm_mul_ps(dir, Splat(_mm_mul_ss(s, _mm_load_ss(&c->moveA)))), _mm_loadu_ps(pa)));
        if ((c->flags & 2) && movable[c->b])
            _mm_storeu_ps(pb, _mm_add_ps(_mm_mul_ps(dir, Splat(_mm_mul_ss(s, _mm_load_ss(&c->moveB)))), _mm_loadu_ps(pb)));
    }
}

// The loop of the bend pass (453C7..456A6): three points and their middle.
extern "C" void ClsBend(const uint8_t* body, float* points, float stiff, float stiff8, float tolerance) {
    const uint32_t n = At<uint32_t>(body, 0x1BC);
    const Bend* c = At<const Bend*>(body, 0x4B8);
    const uint32_t* const movable = At<const uint32_t*>(body, 0x528);
    const __m128 third = _mm_set1_ps(0.33333334f), one = _mm_set_ss(1.0f), tol = _mm_set_ss(tolerance);
    const __m128 lo = _mm_set_ss(-1.1920929e-05f), hi = _mm_set_ss(1.1920929e-05f);
    const __m128 noSign = _mm_castsi128_ps(_mm_set1_epi32(0x7FFFFFFF));
    const __m128 k[2] = {_mm_set_ss(stiff), _mm_set_ss(stiff8)};
    for (const Bend* const end = c + n; c != end; ++c) {
        float* const pa = points + 4 * (size_t)c->a;
        float* const pb = points + 4 * (size_t)c->b;
        float* const pc = points + 4 * (size_t)c->c;
        const __m128 a = _mm_loadu_ps(pa), p = _mm_loadu_ps(pc);
        const __m128 d = _mm_sub_ps(p, _mm_mul_ps(_mm_add_ps(_mm_add_ps(a, _mm_loadu_ps(pb)), p), third));
        const __m128 l2 = LengthSq(d);
        if (_mm_comige_ss(l2, lo) && _mm_comige_ss(hi, l2)) continue;
        const __m128 off = _mm_sub_ss(one, _mm_div_ss(_mm_load_ss(&c->rest), l2));
        if (!_mm_comigt_ss(_mm_and_ps(off, noSign), tol)) continue;
        const __m128 s = _mm_mul_ss(off, k[(c->flags >> 3) & 1]);
        if ((c->flags & 1) && movable[c->a])
            _mm_storeu_ps(pa, _mm_add_ps(_mm_mul_ps(d, Splat(_mm_mul_ss(s, _mm_load_ss(&c->moveA)))), a));
        if ((c->flags & 2) && movable[c->b])
            _mm_storeu_ps(pb, _mm_add_ps(_mm_mul_ps(d, Splat(_mm_mul_ss(s, _mm_load_ss(&c->moveB)))), _mm_loadu_ps(pb)));
        if ((c->flags & 4) && movable[c->c])
            _mm_storeu_ps(pc, _mm_add_ps(_mm_mul_ps(d, Splat(_mm_mul_ss(s, _mm_load_ss(&c->moveC)))), _mm_loadu_ps(pc)));
    }
}

#ifndef CLS_TEST
namespace clothsolve {

Settings set;

namespace {

void Load(const ef::LoadCtx& c) { set.cls = c.num(L"Patches", L"CLS", set.cls); }

void Install(const ef::InstallCtx& cx) {
    const bool ok = cx.on("CLS", [&] {
        const uint8_t *d = cx.item("CLS1")->addr, *b = cx.item("CLS2")->addr, *x = cx.item("CLS3")->addr;
        cls_distResume = (uint64_t)(uintptr_t)(d + 9);      // 44D2B: jbe to the code after the loop
        cls_distExit = (uint64_t)(uintptr_t)(d + 0x1E3);    // 44F05
        cls_bendResume = (uint64_t)(uintptr_t)(b + 6);      // 453CD
        cls_bendExit = (uint64_t)(uintptr_t)(b + 0x2DF);    // 456A6
        cls_boxResume = (uint64_t)(uintptr_t)(x + 6);       // 4030B0
        cls_boxExit = (uint64_t)(uintptr_t)(x + 0x55);      // 4030FF
        cls_enable = set.cls == 1;
        return true;
    });
    if (ok) cx.log("CLS: cloth solver, four numbers at a time (distance 44D22, bend 453C7, box 4030AA): %s (live: Tuning.CLS = 0 / 1)", cls_enable ? "on" : "installed, off");
}

bool Tune(const char* key, const char* val, char* reply, size_t n) {
    if (_stricmp(key, "CLS") != 0) return false;
    if (strcmp(val, "0") != 0 && strcmp(val, "1") != 0) {
        snprintf(reply, n, "CLS must be 0 or 1 (got %s)", val);
        return false;
    }
    if (!cls_distExit) {
        snprintf(reply, n, "CLS is not installed: set [Patches] CLS = 1 or 2 and start the game again");
        return false;
    }
    const long was = InterlockedExchange(reinterpret_cast<volatile LONG*>(&cls_enable), atoi(val));
    snprintf(reply, n, "CLS = %s (was %ld)", val, was);
    N3EngineFix_Log("LIVE tuning: %s", reply);
    return true;
}

}  // namespace

const ef::Feature kCLS = {"CLS", &Load, &Install, nullptr, nullptr, &Tune};

}  // namespace clothsolve
#endif
