// psojournal_plskip_calc.h - PL (boot pipeline library) skip reasons for the boot log (GH #291). Pure, no D3D: tests/plskip_test.cpp.
//
// Report #291 (2.0.18 on 3.00.01, RTX 4060, DLSS + FSR frame gen): every launch logs "PL: new library (no library file yet)"
// and then "PL = 1: 0 loaded from the library, 0 not in it, 0 stored, 0 before the library was ready, 0 load / 0 store errors"
// after 17286 boot creates. With the library open (phase 1) a boot create can still be passed over silently:
//   prep    - its desc was not serialized (Prepare failed: no stable name to store it under)
//   hr      - the engine's own create failed
//   phase   - the library was not open when the create returned (closed by the boot gate)
//   lib1    - a stream-desc PSO and the runtime has no ID3D12PipelineLibrary1
//   qi      - the created object is not an ID3D12PipelineState
//   owner   - the PSO's GetDevice is not the library's device: the creating device is a wrapper (DLSS / frame-gen / overlay
//             proxy) whose PSOs belong to the device it wraps, or a second device
//   newlib  - lookups skipped because the library is new (nothing to load yet: expected on the first launch only)
//   dev     - lookups skipped because the creating device is neither the library device nor its Device2
//   noload  - lookups skipped because the library does not live on the device owning the game's PSOs (#296,
//             psojournal_pldev_calc.h: a wrapper that could not be resolved, or a PSO of another device seen this session)
// Only "newlib" is expected (once). The line names every non-zero reason; Verdict picks the one that explains 0 stored.
#pragma once
#include <cstdint>
#include <cstdio>

namespace pj {
namespace plskip {

struct Counts {
    uint64_t prep = 0, hr = 0, phase = 0, lib1 = 0, qi = 0, owner = 0, newlib = 0, dev = 0, noload = 0;
};

// "PL: boot creates passed over: ..." ; 0 = nothing passed over (no line)
inline int Text(char* out, size_t cap, const Counts& c) {
    if (!out || !cap) return 0;
    out[0] = 0;
    const struct {
        uint64_t n;
        const char* what;
    } r[] = {{c.owner, "PSO of another device than the library's (owner check)"},
             {c.dev, "lookup from another device"},
             {c.noload, "lookup skipped: library not on the PSO owner device"},
             {c.prep, "desc not serialized"},
             {c.qi, "not a pipeline state"},
             {c.lib1, "stream desc without PipelineLibrary1"},
             {c.phase, "library already closed"},
             {c.hr, "engine create failed"},
             {c.newlib, "lookup skipped: new library"}};
    int k = snprintf(out, cap, "PL: boot creates passed over:");
    bool any = false;
    for (const auto& e : r) {
        if (!e.n || k < 0 || (size_t)k >= cap) continue;
        k += snprintf(out + k, cap - (size_t)k, "%s %llu %s", any ? "," : "", (unsigned long long)e.n, e.what);
        any = true;
    }
    if (!any) {
        out[0] = 0;
        return 0;
    }
    return k;
}

// Why nothing was stored, given the boot creates seen and the stored count; nullptr = stored something / no idea.
inline const char* Verdict(uint64_t creates, uint64_t stored, const Counts& c) {
    if (stored || !creates) return nullptr;
    if (c.owner * 2 >= creates) return "the PSOs belong to another device than the library's - a device wrapper (DLSS / frame "
                                       "generation / overlay proxy) sits between the game and D3D12";
    if (c.prep * 2 >= creates) return "the boot PSO descs could not be serialized";
    if (c.phase * 2 >= creates) return "the library closed before the boot creates";
    if (c.qi * 2 >= creates) return "the created objects are not ID3D12PipelineState";
    if (c.hr * 2 >= creates) return "the engine's creates failed";
    return "mixed reasons (see the counts)";
}

}  // namespace plskip
}  // namespace pj
