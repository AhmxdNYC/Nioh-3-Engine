// drawtoken_model.h - offline model of the KTGL draw-recording contract (#169543, swarm #169529). Not a game test.
//
// The main-thread draw walk (SceneRenderView 535188 -> DrawListWalk 39E20 -> DrawEmit 1E80B0) writes ONE ordered token
// stream through *(ctx+3C40h) (notes/parallel-drawprep.md section 4). A "draw-walk cut" (cheaper per draw, fewer lookups,
// skipped redundant work) is only same-picture if, for every frame, it leaves:
//   1. the token stream byte-identical (same tokens, same order, same constant payloads);
//   2. the flush boundaries identical (stream handed to the dispatcher ring every CmdFlushLimit draws, +3C70h);
//   3. the side effects outside the stream identical: material frame stamps (mat+20h = g+6EB0h), draw counters
//      (+3C74h/+3C78h), the meshlet pointer refcounts (+1A80h), and the final state shadow
//      (+2550h/2558h/25B8h/25BCh/26ABh/29A3h/2604h and the commit-family slot tables).
//
// This header holds the REFERENCE walk (the original behaviour as documented) and the Cut interface. A cut author
// writes their change as a Cut (same inputs, may keep private caches across frames) and registers it in
// drawtoken_harness.cpp; the harness replays thousands of generated frames through both and diffs 1-3.
//
// Model assumptions (from notes/parallel-drawprep.md section 4 and 5.2; flag a cut that relies on anything else):
//   - A state token is emitted only when the value differs from the shadow; the shadow is reset at frame begin.
//   - Constant blobs are copied from MUTABLE CPU shadows at emit time (242EB8/242FC4/1D7340): the walk rewrites them
//     between draws, so their bytes must be read per draw.
//   - FindParam (3C768C) is pure in (material param list, name) within a frame; a list may be rebuilt between frames,
//     even at the same address (FPC keys on the first link + an epoch for that reason).
//   - The stream wraps (1910CAF) and bumps the stream generation (g+3C60h); frame end bumps it too.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

namespace dt {

enum : uint8_t {
    T_PSO = 1, T_TECH, T_VB, T_IB, T_TEX, T_CB, T_STENCIL, T_CONST, T_PARAM, T_DRAW, T_FLUSH, T_WRAP
};
constexpr int kTex = 8, kCb = 4, kBlob = 64, kBlobs = 48, kMats = 96, kParamNames = 6;

struct Draw {
    uint16_t mat;          // material index (shared object, stamped per draw)
    uint32_t pso, vb, ib;  // pipeline / buffers
    uint32_t tex[kTex];
    uint32_t cb[kCb];
    uint8_t stencil;
    uint8_t blob;          // which CPU constant shadow this draw copies (mutable between draws)
    uint8_t blobMutate;    // walk rewrites blob[blob] before this draw (0 = no)
    uint32_t meshlet;      // 0 = no meshlet object; refcounted swap at ctx+1A80h
    uint32_t indexCount;
};
struct Group {             // one DrawListWalk group: material by pass, technique bind 3C77F4, FindParam filters
    uint16_t mat;
    uint32_t tech;
    uint8_t paramMask;     // which FindParam names this pass asks for (IndexedRim, LightMap, ...)
    std::vector<Draw> draws;
};
struct Bucket { std::vector<Group> groups; };  // one of the 25 39E20 call sites (bucket / stencil layer / cascade)
struct Frame {
    std::vector<Bucket> buckets;
    bool rebuildParams;    // a material param list was rebuilt (same address, new first link)
    uint16_t rebuildMat;
};

// The game-side world: materials, their param lists, CPU constant shadows, globals.
struct Material {
    uint64_t stamp = 0;                 // mat+20h
    uint64_t firstLink = 1;             // mat+1338h
    int32_t params[kParamNames] = {};   // FindParam result per name (pure function of the list)
};
struct World {
    Material mats[kMats];
    uint8_t blobs[kBlobs][kBlob] = {};
    uint64_t frameStamp = 1;  // g+6EB0h
    uint64_t generation = 1;  // g+3C60h
    uint64_t findParamCalls = 0;
};

// Recording context: stream + shadow + counters.
struct Ctx {
    std::vector<uint8_t> stream;        // all segments of the frame, wrap markers included
    std::vector<uint32_t> flushAt;      // stream offset at each dispatcher hand-off
    uint32_t flushLimit = 64, sinceFlush = 0;
    size_t capacity = 1 << 20, used = 0;  // ring space (+3C50h/+3C68h); wrap path 1910CAF
    uint64_t draws = 0, indices = 0;    // +3C74h / +3C78h
    uint32_t meshletPtr = 0;            // +1A80h
    std::vector<int32_t> meshletRefs = std::vector<int32_t>(4096, 0);
    // shadow
    uint32_t pso, tech, vb, ib, tex[kTex], cb[kCb];
    uint8_t stencil;
    void ResetShadow() {
        pso = tech = vb = ib = 0xFFFFFFFFu;
        for (auto& t : tex) t = 0xFFFFFFFFu;
        for (auto& c : cb) c = 0xFFFFFFFFu;
        stencil = 0xFF;
    }
};

// ---- primitives every walk (reference or cut) must go through for stream writes ----
inline void Put(Ctx& c, World& w, uint8_t op, const void* p, size_t n) {
    if (c.used + 1 + n > c.capacity) {  // wrap: marker + generation bump (1910CAF)
        c.stream.push_back(T_WRAP);
        c.used = 0;
        ++w.generation;
    }
    c.stream.push_back(op);
    const uint8_t* b = (const uint8_t*)p;
    c.stream.insert(c.stream.end(), b, b + n);
    c.used += 1 + n;
}
inline void Put32(Ctx& c, World& w, uint8_t op, uint32_t v) { Put(c, w, op, &v, 4); }

// FindParam 3C768C: pure lookup in the material's param list (counts calls so cuts can show the saving).
inline int32_t FindParam(World& w, uint16_t mat, int name) {
    ++w.findParamCalls;
    return w.mats[mat].params[name];
}

// Frame-begin / frame-end bookkeeping shared by every walk.
inline void BeginFrame(Ctx& c, World& w, const Frame& f) {
    c.stream.clear();
    c.flushAt.clear();
    c.sinceFlush = 0;
    c.ResetShadow();
    if (f.rebuildParams) {  // list rebuilt at the same address: new first link, new values
        Material& m = w.mats[f.rebuildMat];
        ++m.firstLink;
        for (int i = 0; i < kParamNames; ++i) m.params[i] = (int32_t)(m.params[i] * 1103515245u + 12345u + i);
    }
}
inline void EndFrame(Ctx& c, World& w) {
    c.flushAt.push_back((uint32_t)c.stream.size());
    ++w.frameStamp;
    ++w.generation;  // 418D3D
}

// ---- the reference (original) DrawEmit and walk ----
inline void RefEmit(Ctx& c, World& w, const Draw& d) {
    if (d.blobMutate)  // the walk rewrites the CPU constant shadow between draws
        for (int i = 0; i < kBlob; ++i) w.blobs[d.blob][i] = (uint8_t)(w.blobs[d.blob][i] * 31 + d.blobMutate + i);
    if (c.pso != d.pso) Put32(c, w, T_PSO, c.pso = d.pso);
    if (c.vb != d.vb) Put32(c, w, T_VB, c.vb = d.vb);
    if (c.ib != d.ib) Put32(c, w, T_IB, c.ib = d.ib);
    for (int i = 0; i < kTex; ++i)
        if (c.tex[i] != d.tex[i]) {
            uint32_t v[2] = {(uint32_t)i, c.tex[i] = d.tex[i]};
            Put(c, w, T_TEX, v, 8);
        }
    for (int i = 0; i < kCb; ++i)
        if (c.cb[i] != d.cb[i]) {
            uint32_t v[2] = {(uint32_t)i, c.cb[i] = d.cb[i]};
            Put(c, w, T_CB, v, 8);
        }
    if (c.stencil != d.stencil) Put(c, w, T_STENCIL, &(c.stencil = d.stencil), 1);
    Put(c, w, T_CONST, w.blobs[d.blob], kBlob);  // B94230/B94250 memcpy from the mutable shadow
    w.mats[d.mat].stamp = w.frameStamp;            // mat+20h = g+6EB0h
    if (c.meshletPtr != d.meshlet) {               // lock inc new / lock xadd old
        if (d.meshlet) ++c.meshletRefs[d.meshlet & 4095];
        if (c.meshletPtr) --c.meshletRefs[c.meshletPtr & 4095];
        c.meshletPtr = d.meshlet;
    }
    uint32_t dv[2] = {d.indexCount, d.mat};
    Put(c, w, T_DRAW, dv, 8);
    ++c.draws;
    c.indices += d.indexCount;
    if (++c.sinceFlush == c.flushLimit) {  // hand-off to the dispatcher ring, in order
        c.sinceFlush = 0;
        c.flushAt.push_back((uint32_t)c.stream.size());
        Put(c, w, T_FLUSH, nullptr, 0);
    }
}
inline void RefGroup(Ctx& c, World& w, const Group& g) {
    if (c.tech != g.tech) Put32(c, w, T_TECH, c.tech = g.tech);  // technique bind 3C77F4
    for (int n = 0; n < kParamNames; ++n)
        if (g.paramMask >> n & 1) {
            int32_t v[2] = {n, FindParam(w, g.mat, n)};
            Put(c, w, T_PARAM, v, 8);
        }
    for (const Draw& d : g.draws) RefEmit(c, w, d);
}
inline void RefWalk(Ctx& c, World& w, const Frame& f) {
    BeginFrame(c, w, f);
    for (const Bucket& b : f.buckets)
        for (const Group& g : b.groups) RefGroup(c, w, g);
    EndFrame(c, w);
}

// A cut: replaces the whole frame walk. `state` is the cut's own storage, kept across frames (caches, epochs).
struct Cut {
    const char* name;
    bool expectSame;  // false = negative control: the harness MUST find a difference
    void (*walk)(Ctx&, World&, const Frame&, void* state);
    size_t stateSize;
};

}  // namespace dt
