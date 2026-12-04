// drawtoken_harness.cpp - offline "same draw token stream" regression test for draw-walk cuts (#169543). Not a game test.
// Built and run by tests/run_drawtoken_harness.py. Must end "ALL PASSED: drawtoken".
//
// Every registered Cut replays the same generated frames as the reference walk (drawtoken_model.h) from the same start
// state. Per frame the harness diffs: token stream bytes, flush offsets, draw/index counters, meshlet pointer +
// refcounts, final state shadow, every material stamp, the CPU constant shadows and the global stamps/generation.
//   expectSame = true  -> 0 differences over all seeds x frames, or FAIL.
//   expectSame = false -> negative control: the harness MUST report a difference, or FAIL (proves it can see that kind
//                         of breakage).
// To review a new cut: model its change as a Cut below (mirror the cave/C++ logic exactly, keep its own caches in
// `state`), add it to kCuts with expectSame = true, run. A real cave also needs its register/exit test against the
// original bytes (drawprep_harness style); this test proves the logic keeps the stream.
#include "drawtoken_model.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>

using namespace dt;

// ---------------------------------------------------------------- workload generator
static Frame MakeFrame(std::mt19937_64& r, int frameNo) {
    auto U = [&](uint32_t n) { return (uint32_t)(r() % n); };
    Frame f{};
    int shape = frameNo % 17;
    int nb = shape == 0 ? 0 : 25;  // empty frame once in a while; otherwise 25 buckets (39E20 call sites)
    f.buckets.resize(nb);
    std::vector<Group> casterPass;  // shadow cascades (buckets 20-24) redraw the same casters
    for (int b = 0; b < nb; ++b) {
        if (b >= 20 && !casterPass.empty()) {
            f.buckets[b].groups = casterPass;
            for (Group& g : f.buckets[b].groups) g.paramMask = (uint8_t)U(4);
            continue;
        }
        int ng = shape == 5 && b == 3 ? 1 : (int)U(14);
        for (int gi = 0; gi < ng; ++gi) {
            Group g{};
            g.mat = (uint16_t)U(kMats);
            g.tech = U(6) + b * 8;
            g.paramMask = (uint8_t)U(1u << kParamNames);
            int nd = shape == 5 && b == 3 ? 1000 : 1 + (int)U(30);
            Draw base{};
            base.mat = g.mat;
            base.pso = 100 + U(5);
            base.vb = U(40);
            base.ib = U(40);
            for (auto& t : base.tex) t = U(200);
            for (auto& c : base.cb) c = U(16);
            base.stencil = (uint8_t)U(3);
            base.blob = (uint8_t)U(kBlobs);
            base.meshlet = U(3) ? U(4096) : 0;
            base.indexCount = 3 * (1 + U(4000));
            for (int di = 0; di < nd; ++di) {
                Draw d = base;
                uint32_t k = U(10);
                if (k < 3) {  // exact repeat of the previous draw (instanced/split meshes): state unchanged
                } else if (k < 7) {  // partial state change
                    d.vb = U(40);
                    d.ib = U(40);
                    d.tex[U(kTex)] = U(200);
                    if (U(4) == 0) d.pso = 100 + U(5);
                    if (U(5) == 0) d.mat = (uint16_t)U(kMats);
                    d.meshlet = U(3) ? U(4096) : 0;
                    d.indexCount = 3 * (1 + U(4000));
                } else {  // unrelated draw
                    d.pso = 100 + U(5);
                    d.vb = U(40);
                    d.ib = U(40);
                    for (auto& t : d.tex) t = U(200);
                    d.cb[U(kCb)] = U(16);
                    d.stencil = (uint8_t)U(3);
                    d.blob = (uint8_t)U(kBlobs);
                    d.meshlet = U(3) ? U(4096) : 0;
                }
                d.blobMutate = U(10) < 3 ? (uint8_t)(1 + U(250)) : 0;
                g.draws.push_back(d);
                base = d;
            }
            if (b >= 16 && b < 20) casterPass.push_back(g);
            f.buckets[b].groups.push_back(std::move(g));
        }
    }
    f.rebuildParams = U(5) == 0;
    f.rebuildMat = (uint16_t)U(kMats);
    return f;
}

static void InitWorld(World& w, uint64_t seed) {
    std::mt19937_64 r(seed ^ 0x9E3779B97F4A7C15ull);
    for (auto& m : w.mats)
        for (auto& p : m.params) p = (int32_t)r();
    for (auto& b : w.blobs)
        for (auto& x : b) x = (uint8_t)r();
}

// ---------------------------------------------------------------- cuts (expectSame = true: candidate patterns)
static void CutIdentity(Ctx& c, World& w, const Frame& f, void*) { RefWalk(c, w, f); }

// Same-state fast path: one 64-byte compare against the previous draw replaces the per-field shadow compares.
static bool SameState(const Draw& a, const Draw& b) {
    return a.pso == b.pso && a.vb == b.vb && a.ib == b.ib && !memcmp(a.tex, b.tex, sizeof a.tex) &&
           !memcmp(a.cb, b.cb, sizeof a.cb) && a.stencil == b.stencil;
}
static void EmitTail(Ctx& c, World& w, const Draw& d) {  // everything after the state tokens, as RefEmit
    Put(c, w, T_CONST, w.blobs[d.blob], kBlob);
    w.mats[d.mat].stamp = w.frameStamp;
    if (c.meshletPtr != d.meshlet) {
        if (d.meshlet) ++c.meshletRefs[d.meshlet & 4095];
        if (c.meshletPtr) --c.meshletRefs[c.meshletPtr & 4095];
        c.meshletPtr = d.meshlet;
    }
    uint32_t dv[2] = {d.indexCount, d.mat};
    Put(c, w, T_DRAW, dv, 8);
    ++c.draws;
    c.indices += d.indexCount;
    if (++c.sinceFlush == c.flushLimit) {
        c.sinceFlush = 0;
        c.flushAt.push_back((uint32_t)c.stream.size());
        Put(c, w, T_FLUSH, nullptr, 0);
    }
}
static void Mutate(World& w, const Draw& d) {
    if (d.blobMutate)
        for (int i = 0; i < kBlob; ++i) w.blobs[d.blob][i] = (uint8_t)(w.blobs[d.blob][i] * 31 + d.blobMutate + i);
}
static void CutSameStateFast(Ctx& c, World& w, const Frame& f, void*) {
    BeginFrame(c, w, f);
    for (const Bucket& b : f.buckets)
        for (const Group& g : b.groups) {
            if (c.tech != g.tech) Put32(c, w, T_TECH, c.tech = g.tech);
            for (int n = 0; n < kParamNames; ++n)
                if (g.paramMask >> n & 1) {
                    int32_t v[2] = {n, FindParam(w, g.mat, n)};
                    Put(c, w, T_PARAM, v, 8);
                }
            const Draw* prev = nullptr;
            for (const Draw& d : g.draws) {
                if (prev && SameState(*prev, d)) {  // shadow already equals d: no state token can be due
                    Mutate(w, d);
                    EmitTail(c, w, d);
                } else {
                    RefEmit(c, w, d);
                }
                prev = &d;
            }
        }
    EndFrame(c, w);
}

// FindParam per-frame cache, FPC-style key: (material, name, first link, own epoch bumped on generation change).
struct FpcState {
    struct E { uint64_t epoch, link; uint16_t mat; int8_t name; int32_t v; } t[512];
    uint64_t epoch, lastGen;
};
static void CutFindParamCache(Ctx& c, World& w, const Frame& f, void* sp) {
    FpcState& s = *(FpcState*)sp;
    BeginFrame(c, w, f);
    for (const Bucket& b : f.buckets)
        for (const Group& g : b.groups) {
            if (c.tech != g.tech) Put32(c, w, T_TECH, c.tech = g.tech);
            for (int n = 0; n < kParamNames; ++n)
                if (g.paramMask >> n & 1) {
                    if (w.generation != s.lastGen) s.lastGen = w.generation, ++s.epoch;
                    auto& e = s.t[(g.mat * 7 + n) & 511];
                    uint64_t link = w.mats[g.mat].firstLink;
                    if (!(e.epoch == s.epoch && e.mat == g.mat && e.name == n && e.link == link))
                        e = {s.epoch, link, g.mat, (int8_t)n, FindParam(w, g.mat, n)};
                    int32_t v[2] = {n, e.v};
                    Put(c, w, T_PARAM, v, 8);
                }
            for (const Draw& d : g.draws) RefEmit(c, w, d);
        }
    EndFrame(c, w);
}

// Material stamp written once per (material, frame) instead of per draw: the write is idempotent within a frame.
struct StampState { uint64_t last[kMats]; };
static void CutStampOnce(Ctx& c, World& w, const Frame& f, void* sp) {
    StampState& s = *(StampState*)sp;
    BeginFrame(c, w, f);
    for (const Bucket& b : f.buckets)
        for (const Group& g : b.groups) {
            if (c.tech != g.tech) Put32(c, w, T_TECH, c.tech = g.tech);
            for (int n = 0; n < kParamNames; ++n)
                if (g.paramMask >> n & 1) {
                    int32_t v[2] = {n, FindParam(w, g.mat, n)};
                    Put(c, w, T_PARAM, v, 8);
                }
            for (const Draw& d : g.draws) {
                uint64_t keep = w.mats[d.mat].stamp;
                bool skip = s.last[d.mat] == w.frameStamp;
                RefEmit(c, w, d);
                if (skip) w.mats[d.mat].stamp = keep;  // models "no store": value must already be equal
                s.last[d.mat] = w.frameStamp;
            }
        }
    EndFrame(c, w);
}

// ---------------------------------------------------------------- negative controls (expectSame = false)
static void WalkWith(Ctx& c, World& w, const Frame& f, void (*emit)(Ctx&, World&, const Draw&, const Draw*, void*),
                     void* sp) {
    BeginFrame(c, w, f);
    for (const Bucket& b : f.buckets)
        for (const Group& g : b.groups) {
            if (c.tech != g.tech) Put32(c, w, T_TECH, c.tech = g.tech);
            for (int n = 0; n < kParamNames; ++n)
                if (g.paramMask >> n & 1) {
                    int32_t v[2] = {n, FindParam(w, g.mat, n)};
                    Put(c, w, T_PARAM, v, 8);
                }
            const Draw* prev = nullptr;
            for (const Draw& d : g.draws) emit(c, w, d, prev, sp), prev = &d;
        }
    EndFrame(c, w);
}
// "Skip a draw that repeats the previous one" - drops a real draw.
static void EmDropDup(Ctx& c, World& w, const Draw& d, const Draw* p, void*) {
    if (p && SameState(*p, d) && p->blob == d.blob && !d.blobMutate && p->indexCount == d.indexCount && p->mat == d.mat)
        return;
    RefEmit(c, w, d);
}
static void CutDropDup(Ctx& c, World& w, const Frame& f, void* s) { WalkWith(c, w, f, EmDropDup, s); }
// "Copy constants once per group" - stale constant payloads after the walk rewrites the CPU shadow.
struct HoistState { uint8_t blob[kBlob]; const Draw* first; };
static void CutConstHoist(Ctx& c, World& w, const Frame& f, void* sp) {
    HoistState& s = *(HoistState*)sp;
    BeginFrame(c, w, f);
    for (const Bucket& b : f.buckets)
        for (const Group& g : b.groups) {
            if (c.tech != g.tech) Put32(c, w, T_TECH, c.tech = g.tech);
            for (int n = 0; n < kParamNames; ++n)
                if (g.paramMask >> n & 1) {
                    int32_t v[2] = {n, FindParam(w, g.mat, n)};
                    Put(c, w, T_PARAM, v, 8);
                }
            s.first = nullptr;
            for (const Draw& d : g.draws) {
                if (!s.first || s.first->blob != d.blob) {
                    RefEmit(c, w, d);
                    memcpy(s.blob, w.blobs[d.blob], kBlob);
                    s.first = &d;
                    continue;
                }
                Mutate(w, d);
                uint8_t live[kBlob];
                memcpy(live, w.blobs[d.blob], kBlob);
                memcpy(w.blobs[d.blob], s.blob, kBlob);  // emit the cached copy
                Draw q = d;
                q.blobMutate = 0;
                RefEmit(c, w, q);
                memcpy(w.blobs[d.blob], live, kBlob);
            }
        }
    EndFrame(c, w);
}
// FindParam cache with no epoch / first-link key - stale after a param list rebuild.
struct NoEpochState { bool have[kMats][kParamNames]; int32_t v[kMats][kParamNames]; };
static void CutFpcNoEpoch(Ctx& c, World& w, const Frame& f, void* sp) {
    NoEpochState& s = *(NoEpochState*)sp;
    BeginFrame(c, w, f);
    for (const Bucket& b : f.buckets)
        for (const Group& g : b.groups) {
            if (c.tech != g.tech) Put32(c, w, T_TECH, c.tech = g.tech);
            for (int n = 0; n < kParamNames; ++n)
                if (g.paramMask >> n & 1) {
                    if (!s.have[g.mat][n]) s.have[g.mat][n] = true, s.v[g.mat][n] = FindParam(w, g.mat, n);
                    int32_t v[2] = {n, s.v[g.mat][n]};
                    Put(c, w, T_PARAM, v, 8);
                }
            for (const Draw& d : g.draws) RefEmit(c, w, d);
        }
    EndFrame(c, w);
}
// Sort draws by PSO to cut state changes - same draws, different order.
static void CutSortPso(Ctx& c, World& w, const Frame& f, void*) {
    Frame g2 = f;
    for (Bucket& b : g2.buckets)
        for (Group& g : b.groups)
            std::stable_sort(g.draws.begin(), g.draws.end(), [](const Draw& a, const Draw& b) { return a.pso < b.pso; });
    RefWalk(c, w, g2);
}
// Skip the meshlet refcount swap - stream identical, side effect differs (proves the side-effect diff works).
static void EmNoRef(Ctx& c, World& w, const Draw& d, const Draw*, void*) {
    uint32_t keepPtr = c.meshletPtr;
    std::vector<int32_t> keep;
    bool swap = keepPtr != d.meshlet;
    if (swap) keep = c.meshletRefs;
    RefEmit(c, w, d);
    if (swap) c.meshletRefs = keep;
}
static void CutNoMeshletRef(Ctx& c, World& w, const Frame& f, void* s) { WalkWith(c, w, f, EmNoRef, s); }
// Flush at group ends instead of every CmdFlushLimit draws.
static void CutGroupFlush(Ctx& c, World& w, const Frame& f, void*) {
    BeginFrame(c, w, f);
    uint32_t keep = c.flushLimit;
    c.flushLimit = 0xFFFFFFFFu;
    for (const Bucket& b : f.buckets)
        for (const Group& g : b.groups) {
            RefGroup(c, w, g);
            c.flushAt.push_back((uint32_t)c.stream.size());
            Put(c, w, T_FLUSH, nullptr, 0);
        }
    c.flushLimit = keep;
    EndFrame(c, w);
}
// Stale state shadow: skip the frame-begin reset (first draws of the frame lose their state tokens).
static void CutNoShadowReset(Ctx& c, World& w, const Frame& f, void*) {
    Ctx keep = c;
    BeginFrame(c, w, f);
    c.pso = keep.pso, c.tech = keep.tech, c.vb = keep.vb, c.ib = keep.ib, c.stencil = keep.stencil;
    memcpy(c.tex, keep.tex, sizeof c.tex);
    memcpy(c.cb, keep.cb, sizeof c.cb);
    for (const Bucket& b : f.buckets)
        for (const Group& g : b.groups) RefGroup(c, w, g);
    EndFrame(c, w);
}

static const Cut kCuts[] = {
    {"identity", true, CutIdentity, 0},
    {"samestate-fastpath", true, CutSameStateFast, 0},
    {"findparam-frame-cache", true, CutFindParamCache, sizeof(FpcState)},
    {"stamp-once-per-frame", true, CutStampOnce, sizeof(StampState)},
    {"CONTROL drop-dup-draw", false, CutDropDup, 0},
    {"CONTROL const-hoist-per-group", false, CutConstHoist, sizeof(HoistState)},
    {"CONTROL findparam-cache-no-epoch", false, CutFpcNoEpoch, sizeof(NoEpochState)},
    {"CONTROL sort-by-pso", false, CutSortPso, 0},
    {"CONTROL no-meshlet-refcount", false, CutNoMeshletRef, 0},
    {"CONTROL flush-at-group-end", false, CutGroupFlush, 0},
    {"CONTROL no-shadow-reset", false, CutNoShadowReset, 0},
};

// ---------------------------------------------------------------- compare
static bool Diff(const Ctx& a, const World& wa, const Ctx& b, const World& wb, char* why, size_t n) {
    if (a.stream != b.stream) {
        size_t i = 0, m = std::min(a.stream.size(), b.stream.size());
        while (i < m && a.stream[i] == b.stream[i]) ++i;
        snprintf(why, n, "token stream differs at byte %zu (ref %zu bytes, cut %zu bytes)", i, a.stream.size(),
                 b.stream.size());
        return true;
    }
    if (a.flushAt != b.flushAt) return snprintf(why, n, "flush offsets differ (%zu vs %zu)", a.flushAt.size(), b.flushAt.size()), true;
    if (a.draws != b.draws || a.indices != b.indices) return snprintf(why, n, "draw/index counters differ"), true;
    if (a.meshletPtr != b.meshletPtr || a.meshletRefs != b.meshletRefs) return snprintf(why, n, "meshlet ptr/refcounts differ"), true;
    if (a.pso != b.pso || a.tech != b.tech || a.vb != b.vb || a.ib != b.ib || a.stencil != b.stencil ||
        memcmp(a.tex, b.tex, sizeof a.tex) || memcmp(a.cb, b.cb, sizeof a.cb))
        return snprintf(why, n, "final state shadow differs"), true;
    for (int i = 0; i < kMats; ++i)
        if (wa.mats[i].stamp != wb.mats[i].stamp) return snprintf(why, n, "material %d stamp differs", i), true;
    if (memcmp(wa.blobs, wb.blobs, sizeof wa.blobs)) return snprintf(why, n, "CPU constant shadows differ"), true;
    if (wa.frameStamp != wb.frameStamp || wa.generation != wb.generation) return snprintf(why, n, "frame stamp / generation differ"), true;
    return false;
}

int main(int argc, char** argv) {
    const int seeds = argc > 1 ? atoi(argv[1]) : 8, frames = argc > 2 ? atoi(argv[2]) : 120;
    int fails = 0;
    uint64_t totalDraws = 0, wraps = 0;
    for (const Cut& cut : kCuts) {
        bool differed = false;
        char why[160] = "";
        int atSeed = -1, atFrame = -1;
        uint64_t fpRef = 0, fpCut = 0;
        for (int s = 0; s < seeds && !differed; ++s) {
            uint64_t seed = 20261203ull + s * 7919ull;
            auto* wa = new World();
            auto* wb = new World();
            InitWorld(*wa, seed);
            InitWorld(*wb, seed);
            Ctx ca, cb;
            ca.flushLimit = cb.flushLimit = 16u << (s % 4);         // 16..128 draws per hand-off
            ca.capacity = cb.capacity = (s & 1) ? (48u << 10) : (1u << 22);  // small ring wraps several times a frame
            ca.ResetShadow();
            cb.ResetShadow();
            std::vector<uint8_t> state(cut.stateSize + 1, 0);
            std::mt19937_64 r(seed);
            for (int fr = 0; fr < frames; ++fr) {
                Frame f = MakeFrame(r, fr);
                RefWalk(ca, *wa, f);
                cut.walk(cb, *wb, f, state.data());
                if (Diff(ca, *wa, cb, *wb, why, sizeof why)) {
                    differed = true, atSeed = s, atFrame = fr;
                    break;
                }
            }
            if (&cut == kCuts) totalDraws += ca.draws, wraps += wa->generation - 1 - (uint64_t)frames;
            fpRef += wa->findParamCalls, fpCut += wb->findParamCalls;
            delete wa;
            delete wb;
        }
        bool ok = differed != cut.expectSame;
        if (!ok) ++fails;
        if (cut.expectSame)
            printf("%s %-34s %s  findparam calls %llu -> %llu\n", ok ? "PASS" : "FAIL", cut.name,
                   ok ? "same stream + side effects" : why, (unsigned long long)fpRef, (unsigned long long)fpCut);
        else
            printf("%s %-34s %s%s (seed %d frame %d)\n", ok ? "PASS" : "FAIL", cut.name,
                   ok ? "caught: " : "NOT caught", ok ? why : "", atSeed, atFrame);
    }
    printf("workload: %d seeds x %d frames, %llu reference draws, %llu stream wraps\n", seeds, frames,
           (unsigned long long)totalDraws, (unsigned long long)wraps);
    if (fails) {
        printf("FAILED: drawtoken (%d)\n", fails);
        return 1;
    }
    printf("ALL PASSED: drawtoken\n");
    return 0;
}
