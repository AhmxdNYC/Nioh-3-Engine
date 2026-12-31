// vrs_capture.h - VRS per-PSO metadata at pipeline-state creation (rewrite M5 F6). The Pso tool owns the PSO-creation
// hooks; pso_client.cpp calls OnPsoCreated after each create / library load when [Perf] Vrs* asks for metadata (psocfg VrsCapture);
// the VRS ceiling (vrs_ceiling.cpp) reads the metadata back from the PSO (vrsselect::kMeta private data) at bind time.
#pragma once
#include <d3d12.h>
#include <cstddef>
#include <cstdint>

namespace vrscap {

// A shader container key as psokey (common/pso_key_calc.h) computes it (digest a/b, or FNV-1a-64 in a with fnv != 0) + its kind.
struct ShaderKey {
    uint64_t a = 0, b = 0;
    uint32_t fnv = 0;
    bool dxil = false;
    bool operator==(const ShaderKey& o) const { return a == o.a && b == o.b && fnv == o.fnv; }
};
// pso_client's fault-contained readers of game memory (SafeCopy, SafeReadBlob -> key).
struct PsoReader {
    bool (*copy)(void* dst, const void* src, size_t n);
    bool (*key)(const void* bytecode, SIZE_T len, ShaderKey* out);
};

// d = the game's graphics desc, nullptr for compute / stream / library loads without one (metadata stays Unknown).
// replaced = the PSO was created from the rewriter's desc (ShaderSwap), so the desc is not authoritative.
void OnPsoCreated(HRESULT hr, void** pp, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* d, bool replaced, const PsoReader& r);

}  // namespace vrscap
