// pso_ptcl_calc.h - the pure rules of the GPU particle kernel twins (pso_ptcl.cpp). No Windows calls (tests/pso_ptcl_calc_test.cpp).
#pragma once
#include <cstdint>

namespace ptclcalc {

// Armed at launch (PSO creation observed for the kernels) only when a level is below 100 or [ExtraPerf] ParticleLive = 1, so a
// player who never uses the rows keeps the stock boot path (regression #194439).
inline bool Arm(int live, int bootVis, int bootSize) { return live != 0 || bootVis < 100 || bootSize < 100; }

// The levels the kernels get: EngineFix's live rows (visibility stays 100 while the effect colour hook is not installed),
// clamped (vis 1..100, size 10..100).
inline void Levels(bool rcoInstalled, int pvisPct, int psizePct, int* vis, int* size) {
    *vis = !rcoInstalled ? 100 : pvisPct < 1 ? 1 : pvisPct > 100 ? 100 : pvisPct;
    *size = psizePct < 10 ? 10 : psizePct > 100 ? 100 : psizePct;
}

// Twins are bound while either level is below 100; 100 / 100 = the game's own kernels.
inline bool On(int vis, int size) { return vis < 100 || size < 100; }

// One twin per (visibility, size) pair, reused when the slider comes back.
inline int32_t Key(int vis, int size) { return (int32_t)(vis << 8 | size); }

// index of the twin built for key, -1 = none yet
inline int FindTwin(const int32_t* keys, int n, int32_t key) {
    for (int i = 0; i < n; ++i)
        if (keys[i] == key) return i;
    return -1;
}

}  // namespace ptclcalc
