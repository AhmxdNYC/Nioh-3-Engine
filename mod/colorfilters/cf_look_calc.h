// cf_look_calc.h - pure rules of the color filter's drawer (cf_look.cpp): when the PSO hook is armed, the grade a look patches in,
// twin reuse per grade, and the walk over a pipeline-state stream (which subobjects the drawer can copy). Moved with the drawer
// out of the Shader Optimizer's psoswap_look.inc (audit crossmod #1 / #3). No Windows calls: tests/cf_look_test.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "../common/colorgrade_calc.h"
#include "../common/dxbcpatch.h"
#include "../common/d3dpso.h"

namespace cflook {

// Armed (PSO creation observed for the composite) when [Look] Live = 1 or the look is on at launch. Live = 0 and the filter off:
// nothing is registered with the Pso tool for the filter (regression #194439: the stock boot path).
inline bool ShouldArm(int live, const colorgrade::Settings& effective) { return live != 0 || colorgrade::Active(effective); }

// The grade the composite's pixel shader is patched with (dxbcpatch::Patch). on = false: the game's own PSO is bound.
inline dxbcpatch::Grade PatchGrade(const colorgrade::Settings& in, bool* on) {
    const colorgrade::Settings s = colorgrade::Sanitize(in);
    if (on) *on = colorgrade::Active(s);
    const colorgrade::Grade cg = colorgrade::Resolve(s);
    dxbcpatch::Grade g;
    g.sat = cg.sat; g.contrast = cg.contrast; g.bright = cg.bright; g.warm = cg.warm; g.black = cg.black;
    for (int i = 0; i < 3; ++i) { g.shadow[i] = cg.shadow[i]; g.highlight[i] = cg.highlight[i]; }
    g.sharp = s.sharpen / 100.0f;
    return g;
}

// A grade built before (slider back and forth) reuses its twin: index into grades[0..n), -1 = new.
inline int FindTwin(const dxbcpatch::Grade* grades, int n, const dxbcpatch::Grade& g) {
    for (int i = 0; i < n; ++i)
        if (!std::memcmp(&grades[i], &g, sizeof g)) return i;
    return -1;
}

// Stream subobject types (D3D12_PIPELINE_STATE_SUBOBJECT_TYPE values).
enum : uint32_t {
    kSubRootSig = 0, kSubPs = 2, kSubStreamOutput = 7, kSubInputLayout = 12, kSubCachedPso = 19, kSubViewInstancing = 23,
    kSubSerializedRootSig = 29
};
inline bool IsShaderSub(uint32_t type) { return (type >= 1 && type <= 6) || type == 24 || type == 25; }

// Walks the subobjects of a stream copy: f(type, innerOffset) for each, in order; f returns false to stop (the walk then returns
// false). false also for an unknown subobject or one that runs past size (the drawer leaves such a PSO stock).
template <class F>
inline bool WalkStream(const uint8_t* b, size_t size, F f) {
    size_t pos = 0;
    while (pos + 4 <= size) {
        uint32_t type;
        std::memcpy(&type, b + pos, 4);
        size_t isz, ial;
        if (!d3dpso::InnerLayout(type, isz, ial, true)) return false;
        const size_t inner = (pos + 4 + ial - 1) & ~(ial - 1);
        const size_t next = (inner + isz + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
        if (inner + isz > size) return false;
        if (!f(type, inner)) return false;
        pos = next;
    }
    return true;
}

// The stream's PS subobject offset, SIZE_MAX when it has none (or the walk failed).
inline size_t FindPs(const uint8_t* b, size_t size) {
    size_t ps = SIZE_MAX;
    if (!WalkStream(b, size, [&](uint32_t type, size_t inner) {
            if (type == kSubPs) ps = inner;
            return true;
        }))
        return SIZE_MAX;
    return ps;
}

}  // namespace cflook
