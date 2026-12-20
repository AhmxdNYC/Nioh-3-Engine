// particle_ctx_keys.h - live Particle visibility / Particle size levels (Core v4 ctx_set / ctx_get, n3engine/src/core_api.h).
// EngineFix owns the two rows ([ExtraPerf] ParticleVisibility / ParticleSize) and writes the live levels here; Nioh3FpsShaders.dll
// (psoswap_ptcl.inc, the GPU particle kernel twins) reads them. Data only, no exports: without EngineFix (or without Core v4) the
// keys are absent and FpsShaders keeps the levels it read from the ini at start (user rules 3 / 13; audit crossmod #2).
//   perf.ptcl_vis    1..100: the visibility the kernels get (100 while EngineFix's effect colour hook is not installed)
//   perf.ptcl_size   10..100: the particle quad size
// Pure: N3PtclPick has no Windows calls (shared/tests/particle_ctx_test.c). C and C++.
#ifndef N3_PARTICLE_CTX_KEYS_H
#define N3_PARTICLE_CTX_KEYS_H
#include <stdint.h>
#define N3CTX_PTCL_VIS "perf.ptcl_vis"
#define N3CTX_PTCL_SIZE "perf.ptcl_size"
#define N3CTX_PTCL_ABSENT (-1)  // the ctx_get default the reader passes: key never written

static inline int N3PtclClamp(int64_t v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : (int)v; }
// The levels the kernels use: a published key wins, else the boot ini value; then clamped (vis 1..100, size 10..100).
static inline void N3PtclPick(int64_t ctxVis, int64_t ctxSize, int bootVis, int bootSize, int* vis, int* size) {
    const int64_t v = ctxVis >= 0 ? ctxVis : bootVis;
    const int64_t s = ctxSize >= 0 ? ctxSize : bootSize;
    if (vis) *vis = N3PtclClamp(v, 1, 100);
    if (size) *size = N3PtclClamp(s, 10, 100);
}
#endif
